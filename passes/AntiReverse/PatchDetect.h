// ═══════════════════════════════════════════════════════════════
// PatchDetect.h — Binary Patch Detection Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert runtime CRC32 self-check of .text section
// Technique: Compute CRC at load time, verify at runtime
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_PATCH_DETECT_H
#define OBF_LLVM_PATCH_DETECT_H

#include "llvm/IR/PassManager.h"

namespace obf {

class PatchDetectPass
    : public llvm::PassInfoMixin<PatchDetectPass> {
public:
    explicit PatchDetectPass(bool isWindows = false);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);
    static bool isRequired() { return true; }

private:
    bool IsWindows;

    void insertCRCCheck(llvm::Module &M);
    llvm::Function *createCRC32Function(llvm::Module &M);
};

} // namespace obf

#endif // OBF_LLVM_PATCH_DETECT_H
