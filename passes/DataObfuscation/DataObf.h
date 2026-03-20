// ═══════════════════════════════════════════════════════════════
// DataObf.h — Data Obfuscation Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Obfuscate data: global splitting, constant unfolding,
//          array index obfuscation, struct field reordering
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_DATA_OBFUSCATION_H
#define OBF_LLVM_DATA_OBFUSCATION_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class DataObfuscationPass
    : public llvm::PassInfoMixin<DataObfuscationPass> {
public:
    explicit DataObfuscationPass(unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);
    static bool isRequired() { return true; }

private:
    std::mt19937 RNG;

    void splitGlobal(llvm::GlobalVariable *GV, llvm::Module &M);
    void unfoldConstants(llvm::Function &F);
    void obfuscateArrayIndices(llvm::Function &F);
};

} // namespace obf

#endif // OBF_LLVM_DATA_OBFUSCATION_H
