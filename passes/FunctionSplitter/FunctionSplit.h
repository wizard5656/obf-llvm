// ═══════════════════════════════════════════════════════════════
// FunctionSplit.h — Function Splitter Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Split large functions into multiple smaller functions
//          connected via indirect calls through function pointers
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_FUNCTION_SPLITTER_H
#define OBF_LLVM_FUNCTION_SPLITTER_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class FunctionSplitPass
    : public llvm::PassInfoMixin<FunctionSplitPass> {
public:
    explicit FunctionSplitPass(unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    std::mt19937 RNG;
    int MinBlocksToSplit = 4; // Minimum BBs before splitting

    bool splitFunction(llvm::Function &F, llvm::Module &M);
    llvm::Function *extractBlocks(
        llvm::Function &F,
        llvm::Module &M,
        std::vector<llvm::BasicBlock *> &blocks,
        int splitIndex);
};

} // namespace obf

#endif // OBF_LLVM_FUNCTION_SPLITTER_H
