// ═══════════════════════════════════════════════════════════════
// AntiVM.h — Anti-VM Detection Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Detect virtual machine / sandbox environments
// Technique: CPUID hypervisor bit, VM artifacts, MAC prefixes
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_ANTI_VM_H
#define OBF_LLVM_ANTI_VM_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class AntiVMPass : public llvm::PassInfoMixin<AntiVMPass> {
public:
    explicit AntiVMPass(bool isWindows = false, unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);
    static bool isRequired() { return true; }

private:
    bool IsWindows;
    std::mt19937 RNG;

    void insertCPUIDCheck(llvm::Module &M, llvm::Function &F);
    void insertVMProcessCheck(llvm::Module &M, llvm::Function &F);
};

} // namespace obf

#endif // OBF_LLVM_ANTI_VM_H
