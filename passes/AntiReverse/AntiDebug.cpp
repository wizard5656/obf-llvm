// ═══════════════════════════════════════════════════════════════
// AntiDebug.cpp — Anti-Debugging Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert platform-specific anti-debugging checks:
//   - Linux: ptrace(PTRACE_TRACEME) self-attach detection
//   - Windows: IsDebuggerPresent(), NtQueryInformationProcess()
//   - Both: RDTSC-based timing checks for single-stepping detection
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "AntiDebug.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"

using namespace llvm;

namespace obf {

AntiDebugPass::AntiDebugPass(bool isWindows, unsigned seed)
    : IsWindows(isWindows) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses AntiDebugPass::run(Module &M,
                                       ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();
    int checksInserted = 0;

    // Find entry point functions to protect
    std::vector<Function *> targets;
    for (auto &F : M) {
        if (F.isDeclaration()) continue;
        if (F.getName() == "main" || F.getName().startswith("_main") ||
            F.hasAttribute(Attribute::OptimizeNone)) {
            targets.push_back(&F);
        }
    }

    // If no main found, protect the first non-declaration function
    if (targets.empty()) {
        for (auto &F : M) {
            if (!F.isDeclaration()) {
                targets.push_back(&F);
                break;
            }
        }
    }

    for (auto *F : targets) {
        if (IsWindows) {
            insertIsDebuggerPresent(M, *F);
            RC.increment("anti_debug.is_debugger_present_checks");
            checksInserted++;

            insertNtQueryCheck(M, *F);
            RC.increment("anti_debug.nt_query_checks");
            checksInserted++;
        } else {
            insertPtraceCheck(M, *F);
            RC.increment("anti_debug.ptrace_checks");
            checksInserted++;
        }

        insertTimingCheck(M, *F);
        RC.increment("anti_debug.timing_checks");
        checksInserted++;
    }

    RC.set("anti_debug.total_checks", checksInserted);

    return (checksInserted > 0) ? PreservedAnalyses::none()
                                : PreservedAnalyses::all();
}

// ═══════════════════════════════════════════════════════════════
// Linux: ptrace(PTRACE_TRACEME, 0, 0, 0) — returns -1 if debugged
// ═══════════════════════════════════════════════════════════════
void AntiDebugPass::insertPtraceCheck(Module &M, Function &F) {
    auto &Ctx = M.getContext();
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Declare ptrace if not present
    auto *ptraceTy = FunctionType::get(i64Ty,
        {i32Ty, i64Ty, i64Ty, i64Ty}, false);
    auto ptrace = M.getOrInsertFunction("ptrace", ptraceTy);

    // Insert at the beginning of the function
    BasicBlock &entry = F.getEntryBlock();
    Instruction *firstInst = &*entry.getFirstInsertionPt();
    IRBuilder<> Builder(firstInst);

    // Split entry block
    BasicBlock *checkBB = entry.splitBasicBlock(firstInst, "anti_dbg.check");
    entry.getTerminator()->eraseFromParent();

    Builder.SetInsertPoint(&entry);

    // Call ptrace(PTRACE_TRACEME=0, 0, 0, 0)
    Value *result = Builder.CreateCall(ptrace,
        {ConstantInt::get(i32Ty, 0),   // PTRACE_TRACEME
         ConstantInt::get(i64Ty, 0),
         ConstantInt::get(i64Ty, 0),
         ConstantInt::get(i64Ty, 0)}, "ptrace.result");

    // If result == -1, debugger is attached → exit
    Value *isDebugged = Builder.CreateICmpEQ(
        result, ConstantInt::get(i64Ty, -1), "ptrace.cmp");

    BasicBlock *exitBB = BasicBlock::Create(Ctx, "anti_dbg.exit", &F);
    Builder.CreateCondBr(isDebugged, exitBB, checkBB);

    // Exit block: call exit(1)
    IRBuilder<> ExitBuilder(exitBB);
    auto *exitTy = FunctionType::get(
        Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction("exit", exitTy);
    ExitBuilder.CreateCall(exitFn, {ConstantInt::get(i32Ty, 1)});
    ExitBuilder.CreateUnreachable();
}

// ═══════════════════════════════════════════════════════════════
// Windows: IsDebuggerPresent() → returns non-zero if debugged
// ═══════════════════════════════════════════════════════════════
void AntiDebugPass::insertIsDebuggerPresent(Module &M, Function &F) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Declare IsDebuggerPresent (returns BOOL which is i32)
    auto *fnTy = FunctionType::get(i32Ty, false);
    auto isDbgPresent = M.getOrInsertFunction(
        "IsDebuggerPresent", fnTy);

    BasicBlock &entry = F.getEntryBlock();
    Instruction *firstInst = &*entry.getFirstInsertionPt();
    BasicBlock *restBB = entry.splitBasicBlock(
        firstInst, "anti_dbg.rest");
    entry.getTerminator()->eraseFromParent();

    IRBuilder<> Builder(&entry);
    Value *result = Builder.CreateCall(isDbgPresent, {}, "dbg.check");
    Value *isDebugged = Builder.CreateICmpNE(
        result, ConstantInt::get(i32Ty, 0), "dbg.cmp");

    BasicBlock *exitBB = BasicBlock::Create(
        Ctx, "anti_dbg.exit", &F);
    Builder.CreateCondBr(isDebugged, exitBB, restBB);

    IRBuilder<> ExitBuilder(exitBB);
    auto *exitTy = FunctionType::get(
        Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction("ExitProcess", exitTy);
    ExitBuilder.CreateCall(exitFn, {ConstantInt::get(i32Ty, 1)});
    ExitBuilder.CreateUnreachable();
}

// ═══════════════════════════════════════════════════════════════
// Timing check: RDTSC before/after critical section. If delta
// is too large, single-stepping is detected.
// ═══════════════════════════════════════════════════════════════
void AntiDebugPass::insertTimingCheck(Module &M, Function &F) {
    auto &Ctx = M.getContext();
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Declare __rdtsc or use inline asm
    auto *rdtscTy = FunctionType::get(i64Ty, false);

    // Use LLVM intrinsic for reading timestamp counter
    auto rdtsc = M.getOrInsertFunction("llvm.readcyclecounter", rdtscTy);

    BasicBlock &entry = F.getEntryBlock();
    Instruction *firstInst = &*entry.getFirstInsertionPt();

    // Find a point ~half through the function for the second check
    BasicBlock *midBlock = &entry;
    int blockCount = 0;
    int totalBlocks = static_cast<int>(F.size());
    for (auto &BB : F) {
        if (blockCount >= totalBlocks / 2) {
            midBlock = &BB;
            break;
        }
        blockCount++;
    }

    // Insert RDTSC at function entry
    IRBuilder<> EntryBuilder(firstInst);
    Value *tsc1 = EntryBuilder.CreateCall(rdtsc, {}, "tsc.start");

    // Insert RDTSC at midpoint and check delta
    Instruction *midFirst = &*midBlock->getFirstInsertionPt();
    if (isa<PHINode>(midFirst)) return; // Can't insert before PHIs

    IRBuilder<> MidBuilder(midFirst);
    Value *tsc2 = MidBuilder.CreateCall(rdtsc, {}, "tsc.end");
    Value *delta = MidBuilder.CreateSub(tsc2, tsc1, "tsc.delta");

    // Threshold: ~100M cycles is suspicious (single-stepping)
    Value *threshold = ConstantInt::get(i64Ty, 100000000);
    Value *isSlow = MidBuilder.CreateICmpUGT(
        delta, threshold, "tsc.slow");

    BasicBlock *restBB = midBlock->splitBasicBlock(
        midFirst, "tsc.rest");
    midBlock->getTerminator()->eraseFromParent();
    MidBuilder.SetInsertPoint(midBlock);

    // Re-create the comparison (the split invalidated our position)
    tsc2 = MidBuilder.CreateCall(rdtsc, {}, "tsc.end2");
    delta = MidBuilder.CreateSub(tsc2, tsc1, "tsc.delta2");
    isSlow = MidBuilder.CreateICmpUGT(delta, threshold, "tsc.slow2");

    BasicBlock *exitBB = BasicBlock::Create(
        Ctx, "tsc.exit", &F);
    MidBuilder.CreateCondBr(isSlow, exitBB, restBB);

    IRBuilder<> ExitBuilder(exitBB);
    std::string exitName = IsWindows ? "ExitProcess" : "exit";
    auto *exitTy = FunctionType::get(
        Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction(exitName, exitTy);
    ExitBuilder.CreateCall(exitFn, {ConstantInt::get(i32Ty, 1)});
    ExitBuilder.CreateUnreachable();
}

// ═══════════════════════════════════════════════════════════════
// Windows: NtQueryInformationProcess for ProcessDebugPort
// ═══════════════════════════════════════════════════════════════
void AntiDebugPass::insertNtQueryCheck(Module &M, Function &F) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *ptrTy = PointerType::get(Ctx, 0);

    // Declare NtQueryInformationProcess
    // NTSTATUS NtQueryInformationProcess(HANDLE, UINT, PVOID, ULONG, PULONG)
    auto *nqipTy = FunctionType::get(i32Ty,
        {ptrTy, i32Ty, ptrTy, i32Ty, ptrTy}, false);
    auto nqip = M.getOrInsertFunction(
        "NtQueryInformationProcess", nqipTy);

    // GetCurrentProcess
    auto *gcpTy = FunctionType::get(ptrTy, false);
    auto gcp = M.getOrInsertFunction("GetCurrentProcess", gcpTy);

    BasicBlock &entry = F.getEntryBlock();
    Instruction *firstInst = &*entry.getFirstInsertionPt();
    BasicBlock *restBB = entry.splitBasicBlock(
        firstInst, "nqip.rest");
    entry.getTerminator()->eraseFromParent();

    IRBuilder<> Builder(&entry);

    // Allocate space for the debug port value
    auto *debugPort = Builder.CreateAlloca(i64Ty, nullptr, "nqip.port");
    Builder.CreateStore(ConstantInt::get(i64Ty, 0), debugPort);

    // GetCurrentProcess()
    Value *hProcess = Builder.CreateCall(gcp, {}, "nqip.proc");

    // NtQueryInformationProcess(handle, ProcessDebugPort=7, &port, 8, NULL)
    auto *nullPtr = ConstantPointerNull::get(
        cast<PointerType>(ptrTy));
    Builder.CreateCall(nqip,
        {hProcess,
         ConstantInt::get(i32Ty, 7),  // ProcessDebugPort
         debugPort,
         ConstantInt::get(i32Ty, 8),
         nullPtr});

    Value *portVal = Builder.CreateLoad(i64Ty, debugPort, "nqip.val");
    Value *isDebugged = Builder.CreateICmpNE(
        portVal, ConstantInt::get(i64Ty, 0), "nqip.cmp");

    BasicBlock *exitBB = BasicBlock::Create(
        Ctx, "nqip.exit", &F);
    Builder.CreateCondBr(isDebugged, exitBB, restBB);

    IRBuilder<> ExitBuilder(exitBB);
    auto *exitTy = FunctionType::get(
        Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction("ExitProcess", exitTy);
    ExitBuilder.CreateCall(exitFn, {ConstantInt::get(i32Ty, 1)});
    ExitBuilder.CreateUnreachable();
}

FunctionCallee AntiDebugPass::getOrDeclareFunction(
    Module &M, const std::string &name, FunctionType *FT) {
    return M.getOrInsertFunction(name, FT);
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "AntiDebug",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "anti-debug") {
                        MPM.addPass(obf::AntiDebugPass());
                        return true;
                    }
                    if (Name == "anti-debug-win") {
                        MPM.addPass(obf::AntiDebugPass(true));
                        return true;
                    }
                    return false;
                });
        }
    };
}
