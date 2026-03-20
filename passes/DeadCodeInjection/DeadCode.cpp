// ═══════════════════════════════════════════════════════════════
// DeadCode.cpp — Dead Code Injection Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Inject N fake functions with randomized bodies that
//          appear valid to static analyzers but are never called
// Algorithm:
//   1. Generate N functions with SHA256-prefix names
//   2. Each function has realistic-looking arithmetic/control flow
//   3. Functions are exported to prevent dead-code elimination
//   4. Add fake references from existing functions (via globals)
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "DeadCode.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Support/SHA256.h"

#include <sstream>
#include <iomanip>

using namespace llvm;

namespace obf {

DeadCodeInjectionPass::DeadCodeInjectionPass(int count, unsigned seed)
    : FakeCount(count) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses DeadCodeInjectionPass::run(
    Module &M, ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();

    std::vector<Function *> fakeFuncs;
    for (int i = 0; i < FakeCount; i++) {
        Function *F = createFakeFunction(M, i);
        populateFakeBody(F);
        fakeFuncs.push_back(F);
        RC.addToList("dead_code.injected_functions", F->getName().str());
    }

    // Create a global array of function pointers that references
    // all fake functions — prevents linker from stripping them
    auto &Ctx = M.getContext();
    auto *i8PtrTy = PointerType::get(Type::getInt8Ty(Ctx), 0);
    auto *arrType = ArrayType::get(i8PtrTy, fakeFuncs.size());

    std::vector<Constant *> ptrs;
    for (auto *F : fakeFuncs) {
        ptrs.push_back(ConstantExpr::getBitCast(F, i8PtrTy));
    }

    auto *funcTable = new GlobalVariable(
        M, arrType, true, GlobalValue::PrivateLinkage,
        ConstantArray::get(arrType, ptrs),
        "__obf_dead_func_table");
    funcTable->setSection(".obf_dead");

    RC.set("dead_code.fake_functions_injected", FakeCount);

    return PreservedAnalyses::none();
}

Function *DeadCodeInjectionPass::createFakeFunction(
    Module &M, int index) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Generate function signature: varies between 0-3 params
    std::uniform_int_distribution<int> paramDist(0, 3);
    int numParams = paramDist(RNG);

    std::vector<Type *> params;
    for (int i = 0; i < numParams; i++) {
        params.push_back(i32Ty);
    }

    std::uniform_int_distribution<int> retDist(0, 1);
    Type *retTy = (retDist(RNG) == 0) ? i32Ty
                                        : Type::getVoidTy(Ctx);

    auto *fnTy = FunctionType::get(retTy, params, false);
    std::string name = generateObfuscatedName(index);
    auto *fn = Function::Create(
        fnTy, GlobalValue::InternalLinkage, name, M);

    return fn;
}

void DeadCodeInjectionPass::populateFakeBody(Function *F) {
    auto &Ctx = F->getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Create entry block
    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", F);
    IRBuilder<> Builder(entry);

    // Generate a realistic-looking computational body
    std::uniform_int_distribution<int> instDist(5, 20);
    int numInst = instDist(RNG);

    Value *acc = ConstantInt::get(i32Ty, 0);

    // Use function parameters if available
    std::vector<Value *> params;
    for (auto &arg : F->args()) {
        params.push_back(&arg);
    }
    if (!params.empty()) {
        acc = params[0];
    }

    // Add some control flow
    std::uniform_int_distribution<int> cfDist(0, 3);
    if (cfDist(RNG) == 0 && !F->getReturnType()->isVoidTy()) {
        // Create a simple if-else
        BasicBlock *thenBB = BasicBlock::Create(Ctx, "then", F);
        BasicBlock *elseBB = BasicBlock::Create(Ctx, "else", F);
        BasicBlock *mergeBB = BasicBlock::Create(Ctx, "merge", F);

        Value *cond = Builder.CreateICmpSGT(
            acc, ConstantInt::get(i32Ty, 42), "cmp");
        Builder.CreateCondBr(cond, thenBB, elseBB);

        // Then block
        Builder.SetInsertPoint(thenBB);
        Value *thenVal = acc;
        for (int i = 0; i < numInst / 2; i++) {
            std::uniform_int_distribution<int> opDist(0, 3);
            int rhs = instDist(RNG);
            switch (opDist(RNG)) {
            case 0: thenVal = Builder.CreateAdd(
                        thenVal, ConstantInt::get(i32Ty, rhs)); break;
            case 1: thenVal = Builder.CreateSub(
                        thenVal, ConstantInt::get(i32Ty, rhs)); break;
            case 2: thenVal = Builder.CreateXor(
                        thenVal, ConstantInt::get(i32Ty, rhs)); break;
            case 3: thenVal = Builder.CreateMul(
                        thenVal, ConstantInt::get(i32Ty, rhs)); break;
            }
        }
        Builder.CreateBr(mergeBB);

        // Else block
        Builder.SetInsertPoint(elseBB);
        Value *elseVal = acc;
        for (int i = 0; i < numInst / 2; i++) {
            std::uniform_int_distribution<int> opDist(0, 3);
            int rhs = instDist(RNG);
            switch (opDist(RNG)) {
            case 0: elseVal = Builder.CreateAdd(
                        elseVal, ConstantInt::get(i32Ty, rhs)); break;
            case 1: elseVal = Builder.CreateSub(
                        elseVal, ConstantInt::get(i32Ty, rhs)); break;
            case 2: elseVal = Builder.CreateOr(
                        elseVal, ConstantInt::get(i32Ty, rhs)); break;
            case 3: elseVal = Builder.CreateAnd(
                        elseVal, ConstantInt::get(i32Ty, rhs)); break;
            }
        }
        Builder.CreateBr(mergeBB);

        // Merge block
        Builder.SetInsertPoint(mergeBB);
        PHINode *phi = Builder.CreatePHI(i32Ty, 2, "merge.v");
        phi->addIncoming(thenVal, thenBB);
        phi->addIncoming(elseVal, elseBB);
        Builder.CreateRet(phi);
    } else {
        // Linear body with junk arithmetic
        for (int i = 0; i < numInst; i++) {
            std::uniform_int_distribution<int> opDist(0, 5);
            int rhs = instDist(RNG) + 1;
            switch (opDist(RNG)) {
            case 0: acc = Builder.CreateAdd(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.add"); break;
            case 1: acc = Builder.CreateSub(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.sub"); break;
            case 2: acc = Builder.CreateXor(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.xor"); break;
            case 3: acc = Builder.CreateMul(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.mul"); break;
            case 4: acc = Builder.CreateOr(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.or"); break;
            case 5: acc = Builder.CreateAnd(
                        acc, ConstantInt::get(i32Ty, rhs), "dc.and"); break;
            }
        }

        if (F->getReturnType()->isVoidTy()) {
            Builder.CreateRetVoid();
        } else {
            Builder.CreateRet(acc);
        }
    }
}

std::string DeadCodeInjectionPass::generateObfuscatedName(int index) {
    // Generate SHA256-prefix based name
    std::string input = "obf_dead_" + std::to_string(index) +
                         "_" + std::to_string(RNG());
    auto hash = SHA256::hash(arrayRefFromStringRef(input));

    std::stringstream ss;
    ss << "__obf_";
    for (int i = 0; i < 8; i++) {
        ss << std::hex << std::setw(2) << std::setfill('0')
           << static_cast<int>(hash[i]);
    }
    ss << "_" << std::dec << index;
    return ss.str();
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "DeadCodeInjection",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "dead-code") {
                        MPM.addPass(obf::DeadCodeInjectionPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
