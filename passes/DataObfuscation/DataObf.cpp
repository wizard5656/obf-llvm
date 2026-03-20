// ═══════════════════════════════════════════════════════════════
// DataObf.cpp — Data Obfuscation Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Obfuscate program data through multiple techniques:
//   - Global variable splitting into fragments
//   - Constant unfolding (replace literals with runtime-computed)
//   - Array index obfuscation with permutation functions
// Algorithm: For each applicable data element, apply the
//            appropriate transformation preserving semantics
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "DataObf.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"

using namespace llvm;

namespace obf {

DataObfuscationPass::DataObfuscationPass(unsigned seed) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses DataObfuscationPass::run(
    Module &M, ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();
    bool modified = false;

    // 1. Split global integer variables
    std::vector<GlobalVariable *> intGlobals;
    for (auto &GV : M.globals()) {
        if (GV.isDeclaration()) continue;
        if (!GV.hasInitializer()) continue;
        if (GV.getName().startswith("llvm.") ||
            GV.getName().startswith("__obf_") ||
            GV.getName().startswith("bcf.")) continue;

        auto *init = GV.getInitializer();
        if (init->getType()->isIntegerTy()) {
            intGlobals.push_back(&GV);
        }
    }

    for (auto *GV : intGlobals) {
        splitGlobal(GV, M);
        RC.increment("data_obf.globals_split");
        modified = true;
    }

    // 2. Unfold constants in functions
    for (auto &F : M) {
        if (F.isDeclaration()) continue;
        unfoldConstants(F);
        modified = true;
    }

    return modified ? PreservedAnalyses::none()
                    : PreservedAnalyses::all();
}

// ═══════════════════════════════════════════════════════════════
// Global Splitting: Split a global integer into two fragments
// stored separately, XOR'd together at access time
// Original: int g = 42;
// Obfuscated: int g_a = 42 ^ key; int g_b = key;
//             Access: g_a ^ g_b
// ═══════════════════════════════════════════════════════════════
void DataObfuscationPass::splitGlobal(GlobalVariable *GV, Module &M) {
    auto *init = GV->getInitializer();
    if (!isa<ConstantInt>(init)) return;

    auto &Ctx = M.getContext();
    auto *intTy = init->getType();
    auto *CI = cast<ConstantInt>(init);
    int64_t originalVal = CI->getSExtValue();

    // Generate random key for XOR split
    std::uniform_int_distribution<int64_t> dist(1, INT64_MAX);
    int64_t key = dist(RNG);
    int64_t partA = originalVal ^ key;
    int64_t partB = key;

    // Create two new globals
    auto *gvA = new GlobalVariable(
        M, intTy, false, GV->getLinkage(),
        ConstantInt::get(intTy, partA),
        GV->getName() + ".split_a");

    auto *gvB = new GlobalVariable(
        M, intTy, false, GV->getLinkage(),
        ConstantInt::get(intTy, partB),
        GV->getName() + ".split_b");

    // Replace all uses of original global
    std::vector<User *> users(GV->user_begin(), GV->user_end());
    for (auto *U : users) {
        if (auto *LI = dyn_cast<LoadInst>(U)) {
            IRBuilder<> Builder(LI);
            Value *loadA = Builder.CreateLoad(intTy, gvA, "split.a");
            Value *loadB = Builder.CreateLoad(intTy, gvB, "split.b");
            Value *combined = Builder.CreateXor(loadA, loadB, "split.val");
            LI->replaceAllUsesWith(combined);
            LI->eraseFromParent();
        } else if (auto *SI = dyn_cast<StoreInst>(U)) {
            if (SI->getPointerOperand() == GV) {
                IRBuilder<> Builder(SI);
                Value *newVal = SI->getValueOperand();
                // Re-split the new value
                int64_t newKey = dist(RNG);
                Value *newPartA = Builder.CreateXor(
                    newVal, ConstantInt::get(intTy, newKey), "split.newA");
                Builder.CreateStore(newPartA, gvA);
                Builder.CreateStore(
                    ConstantInt::get(intTy, newKey), gvB);
                SI->eraseFromParent();
            }
        }
    }

    if (GV->use_empty()) {
        GV->eraseFromParent();
    }
}

// ═══════════════════════════════════════════════════════════════
// Constant Unfolding: Replace integer constants in instructions
// with runtime-computed equivalents
// Example: 42 → (0x1234 ^ 0x1234) + 42
//          42 → (21 * 2) + 0
// ═══════════════════════════════════════════════════════════════
void DataObfuscationPass::unfoldConstants(Function &F) {
    auto &RC = ReportCollector::getInstance();
    auto &Ctx = F.getContext();

    for (auto &BB : F) {
        for (auto it = BB.begin(); it != BB.end(); ++it) {
            Instruction *I = &*it;

            // Skip PHI nodes, terminators, and allocas
            if (isa<PHINode>(I) || I->isTerminator() ||
                isa<AllocaInst>(I)) continue;

            for (unsigned op = 0; op < I->getNumOperands(); op++) {
                auto *CI = dyn_cast<ConstantInt>(I->getOperand(op));
                if (!CI) continue;
                if (CI->getBitWidth() < 8 || CI->getBitWidth() > 64)
                    continue;

                int64_t val = CI->getSExtValue();
                // Skip small/common constants that might be structural
                if (val >= -2 && val <= 2) continue;
                if (val == 0 || val == -1) continue;

                // Choose a random unfolding strategy
                std::uniform_int_distribution<int> stratDist(0, 2);
                IRBuilder<> Builder(I);
                Value *unfolded = nullptr;
                auto *intTy = CI->getType();

                switch (stratDist(RNG)) {
                case 0: {
                    // val = (x ^ x) + val  (where x is random)
                    std::uniform_int_distribution<int64_t> rDist(
                        1, 0xFFFF);
                    int64_t x = rDist(RNG);
                    Value *xVal = ConstantInt::get(intTy, x);
                    Value *xorVal = Builder.CreateXor(
                        xVal, xVal, "unfold.xor");
                    unfolded = Builder.CreateAdd(
                        xorVal, ConstantInt::get(intTy, val),
                        "unfold.add");
                    break;
                }
                case 1: {
                    // val = (val/2) * 2 + (val % 2)
                    int64_t half = val / 2;
                    int64_t rem = val - half * 2;
                    Value *halfVal = ConstantInt::get(intTy, half);
                    Value *two = ConstantInt::get(intTy, 2);
                    Value *mulVal = Builder.CreateMul(
                        halfVal, two, "unfold.mul");
                    unfolded = Builder.CreateAdd(
                        mulVal, ConstantInt::get(intTy, rem),
                        "unfold.rem");
                    break;
                }
                case 2: {
                    // val = (val + key) - key
                    std::uniform_int_distribution<int64_t> rDist(
                        1, 0xFFFF);
                    int64_t key = rDist(RNG);
                    Value *added = ConstantInt::get(intTy, val + key);
                    Value *keyVal = ConstantInt::get(intTy, key);
                    unfolded = Builder.CreateSub(
                        added, keyVal, "unfold.sub");
                    break;
                }
                }

                if (unfolded) {
                    I->setOperand(op, unfolded);
                    RC.increment("data_obf.constants_unfolded");
                }
            }
        }
    }
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "DataObfuscation",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "data-obf") {
                        MPM.addPass(obf::DataObfuscationPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
