// ═══════════════════════════════════════════════════════════════
// AntiDebug.h — Anti-Debugging Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert anti-debugging checks into functions to detect
//          debuggers and single-stepping at runtime
// LLVM API Version: 16+ (New Pass Manager)
// Technique: ptrace self-check (Linux), IsDebuggerPresent (Win),
//            timing checks (RDTSC)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_ANTI_DEBUG_H
#define OBF_LLVM_ANTI_DEBUG_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class AntiDebugPass
    : public llvm::PassInfoMixin<AntiDebugPass> {
public:
    explicit AntiDebugPass(bool isWindows = false, unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    bool IsWindows;
    std::mt19937 RNG;

    void insertPtraceCheck(llvm::Module &M, llvm::Function &F);
    void insertIsDebuggerPresent(llvm::Module &M, llvm::Function &F);
    void insertTimingCheck(llvm::Module &M, llvm::Function &F);
    void insertNtQueryCheck(llvm::Module &M, llvm::Function &F);

    llvm::FunctionCallee getOrDeclareFunction(
        llvm::Module &M, const std::string &name,
        llvm::FunctionType *FT);
};

} // namespace obf

#endif // OBF_LLVM_ANTI_DEBUG_H
