// ═══════════════════════════════════════════════════════════════
// DeadCode.h — Dead Code Injection Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Inject unreachable but syntactically valid functions
//          that appear live to static analyzers
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_DEAD_CODE_INJECTION_H
#define OBF_LLVM_DEAD_CODE_INJECTION_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class DeadCodeInjectionPass
    : public llvm::PassInfoMixin<DeadCodeInjectionPass> {
public:
    explicit DeadCodeInjectionPass(int count = 10, unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    int FakeCount;
    std::mt19937 RNG;

    llvm::Function *createFakeFunction(llvm::Module &M, int index);
    void populateFakeBody(llvm::Function *F);
    std::string generateObfuscatedName(int index);
};

} // namespace obf

#endif // OBF_LLVM_DEAD_CODE_INJECTION_H
