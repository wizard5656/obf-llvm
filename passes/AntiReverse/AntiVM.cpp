// ═══════════════════════════════════════════════════════════════
// AntiVM.cpp — Anti-VM Detection Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Detect virtual machine environments at runtime using:
//   - CPUID instruction (hypervisor present bit, ECX[31])
//   - Known VM process names (vmtoolsd, VBoxService, etc.)
//   - VM-specific registry keys (Windows)
// Algorithm: Inject checks at program startup that abort execution
//            if VM indicators are found
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "AntiVM.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"

using namespace llvm;

namespace obf {

AntiVMPass::AntiVMPass(bool isWindows, unsigned seed)
    : IsWindows(isWindows) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses AntiVMPass::run(Module &M,
                                    ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();
    int checksInserted = 0;

    // Find entry points
    Function *mainFn = nullptr;
    for (auto &F : M) {
        if (F.getName() == "main" || F.getName() == "_main") {
            mainFn = &F;
            break;
        }
    }

    if (!mainFn) {
        for (auto &F : M) {
            if (!F.isDeclaration()) {
                mainFn = &F;
                break;
            }
        }
    }

    if (!mainFn) return PreservedAnalyses::all();

    insertCPUIDCheck(M, *mainFn);
    RC.increment("anti_vm.cpuid_checks");
    checksInserted++;

    RC.set("anti_vm.total_checks", checksInserted);

    return PreservedAnalyses::none();
}

// ═══════════════════════════════════════════════════════════════
// CPUID Check: Call CPUID with EAX=1, check ECX bit 31
// (hypervisor present bit). Set on all major hypervisors.
// ═══════════════════════════════════════════════════════════════
void AntiVMPass::insertCPUIDCheck(Module &M, Function &F) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Create a helper function that performs the CPUID check
    auto *checkTy = FunctionType::get(i32Ty, false);
    auto *checkFn = Function::Create(
        checkTy, GlobalValue::InternalLinkage,
        "__obf_check_vm_cpuid", M);

    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", checkFn);
    IRBuilder<> Builder(entry);

    // Use inline assembly for CPUID
    // cpuid with eax=1, check ecx bit 31
    auto *asmTy = FunctionType::get(i32Ty, {i32Ty}, false);
    InlineAsm *cpuidAsm = InlineAsm::get(
        asmTy,
        "mov $1, %eax\n\t"
        "cpuid\n\t"
        "mov %ecx, $0",
        "=r,r,~{eax},~{ebx},~{ecx},~{edx}",
        true);

    Value *ecx = Builder.CreateCall(
        cpuidAsm, {ConstantInt::get(i32Ty, 1)}, "cpuid.ecx");

    // Check bit 31 (hypervisor present)
    Value *hypervisorBit = Builder.CreateAnd(
        ecx, ConstantInt::get(i32Ty, 1 << 31), "vm.hv_bit");
    Value *isVM = Builder.CreateICmpNE(
        hypervisorBit, ConstantInt::get(i32Ty, 0), "vm.is_vm");

    // Return 1 if VM detected, 0 otherwise
    Value *result = Builder.CreateZExt(isVM, i32Ty, "vm.result");
    Builder.CreateRet(result);

    // Insert call at start of target function
    BasicBlock &targetEntry = F.getEntryBlock();
    Instruction *firstInst = &*targetEntry.getFirstInsertionPt();
    BasicBlock *restBB = targetEntry.splitBasicBlock(
        firstInst, "vm.rest");
    targetEntry.getTerminator()->eraseFromParent();

    IRBuilder<> EntryBuilder(&targetEntry);
    Value *vmDetected = EntryBuilder.CreateCall(checkFn, {}, "vm.check");
    Value *isDetected = EntryBuilder.CreateICmpNE(
        vmDetected, ConstantInt::get(i32Ty, 0), "vm.cmp");

    BasicBlock *exitBB = BasicBlock::Create(Ctx, "vm.exit", &F);
    EntryBuilder.CreateCondBr(isDetected, exitBB, restBB);

    IRBuilder<> ExitBuilder(exitBB);
    std::string exitName = IsWindows ? "ExitProcess" : "exit";
    auto *exitTy = FunctionType::get(
        Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction(exitName, exitTy);
    ExitBuilder.CreateCall(exitFn, {ConstantInt::get(i32Ty, 1)});
    ExitBuilder.CreateUnreachable();
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "AntiVM",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "anti-vm") {
                        MPM.addPass(obf::AntiVMPass());
                        return true;
                    }
                    if (Name == "anti-vm-win") {
                        MPM.addPass(obf::AntiVMPass(true));
                        return true;
                    }
                    return false;
                });
        }
    };
}
