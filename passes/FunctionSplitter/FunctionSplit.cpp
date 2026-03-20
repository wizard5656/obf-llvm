// ═══════════════════════════════════════════════════════════════
// FunctionSplit.cpp — Function Splitter Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Split large functions into smaller sub-functions that
//          are called via function pointers stored in globals
// Algorithm:
//   1. Identify functions with >= MinBlocksToSplit basic blocks
//   2. Group blocks into segments
//   3. Extract each segment into a new function
//   4. Replace direct calls with indirect calls via global ptrs
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "FunctionSplit.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/Cloning.h"
#include "llvm/Transforms/Utils/CodeExtractor.h"

using namespace llvm;

namespace obf {

FunctionSplitPass::FunctionSplitPass(unsigned seed) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses FunctionSplitPass::run(
    Module &M, ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();
    int splitCount = 0;
    int functionsBeforeSplit = 0;

    // Collect functions to split (avoid iterator invalidation)
    std::vector<Function *> candidates;
    for (auto &F : M) {
        if (F.isDeclaration()) continue;
        if (F.getName() == "main") continue; // Don't split main
        if (static_cast<int>(F.size()) >= MinBlocksToSplit) {
            candidates.push_back(&F);
            functionsBeforeSplit++;
        }
    }

    for (auto *F : candidates) {
        if (splitFunction(*F, M)) {
            splitCount++;
        }
    }

    RC.set("func_split.functions_split", splitCount);
    RC.set("func_split.functions_before", functionsBeforeSplit);
    int totalFuncs = 0;
    for (auto &F : M) {
        if (!F.isDeclaration()) totalFuncs++;
    }
    RC.set("func_split.functions_after", totalFuncs);

    return (splitCount > 0) ? PreservedAnalyses::none()
                            : PreservedAnalyses::all();
}

bool FunctionSplitPass::splitFunction(Function &F, Module &M) {
    // Collect blocks eligible for extraction
    // Skip entry block and blocks with exception handling
    std::vector<BasicBlock *> allBlocks;
    for (auto &BB : F) {
        if (&BB == &F.getEntryBlock()) continue;
        if (BB.isEHPad()) continue;
        if (BB.isLandingPad()) continue;
        allBlocks.push_back(&BB);
    }

    if (allBlocks.size() < 2) return false;

    // Split into segments of ~half the function
    size_t mid = allBlocks.size() / 2;
    std::vector<BasicBlock *> extractBlocks(
        allBlocks.begin() + mid, allBlocks.end());

    if (extractBlocks.empty()) return false;

    // Use LLVM's CodeExtractor to extract blocks into a new function
    CodeExtractorAnalysisCache CEAC(F);
    CodeExtractor CE(extractBlocks, nullptr, false, nullptr, nullptr,
                      nullptr, false, false, nullptr, "obf_split");

    if (!CE.isEligible()) return false;

    Function *extracted = CE.extractCodeRegion(CEAC);
    if (!extracted) return false;

    // Rename the extracted function with obfuscated name
    std::uniform_int_distribution<int> dist(100000, 999999);
    extracted->setName("__obf_split_" + std::to_string(dist(RNG)));
    extracted->setLinkage(GlobalValue::InternalLinkage);

    // Create a global function pointer for indirection
    auto *fptrType = extracted->getType();
    auto *fptrGV = new GlobalVariable(
        M, fptrType, false, GlobalValue::PrivateLinkage,
        extracted, F.getName().str() + ".split_fptr");

    // Replace direct call in the original function with indirect
    for (auto &BB : F) {
        for (auto &I : BB) {
            if (auto *CI = dyn_cast<CallInst>(&I)) {
                if (CI->getCalledFunction() == extracted) {
                    IRBuilder<> Builder(CI);
                    Value *loadPtr = Builder.CreateLoad(
                        fptrType, fptrGV, "split.fptr");
                    // Create new indirect call
                    std::vector<Value *> args;
                    for (unsigned i = 0; i < CI->arg_size(); i++) {
                        args.push_back(CI->getArgOperand(i));
                    }
                    CallInst *indirectCall = Builder.CreateCall(
                        extracted->getFunctionType(), loadPtr, args);
                    CI->replaceAllUsesWith(indirectCall);
                    CI->eraseFromParent();
                    break; // Only one call site from extraction
                }
            }
        }
    }

    ReportCollector::getInstance().addToList(
        "func_split.split_functions",
        F.getName().str() + " → " + extracted->getName().str());

    return true;
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "FunctionSplitter",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "func-split") {
                        MPM.addPass(obf::FunctionSplitPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
