// ═══════════════════════════════════════════════════════════════
// StringEncryption.h — String Encryption Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Encrypt string literals using XOR, AES-128, split, or
//          stack construction methods. Runtime decryption stubs
//          are injected into the binary.
// LLVM API Version: 16+ (New Pass Manager)
// Technique: XOR with CSPRNG key derivation, AES-128 inline decrypt,
//            string splitting into global fragments, stack construction
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_STRING_ENCRYPTION_H
#define OBF_LLVM_STRING_ENCRYPTION_H

#include "llvm/IR/PassManager.h"
#include <random>
#include <string>
#include <vector>

namespace obf {

enum class StringEncMethod {
    XOR,
    AES,
    SPLIT,
    STACK,
    ALL
};

class StringEncryptionPass
    : public llvm::PassInfoMixin<StringEncryptionPass> {
public:
    explicit StringEncryptionPass(
        StringEncMethod method = StringEncMethod::ALL,
        const std::string &manualKey = "",
        unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Module &M,
                                 llvm::ModuleAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    StringEncMethod Method;
    std::string ManualKey;
    std::mt19937 RNG;

    // ── Encryption Methods ───────────────────────────────
    void encryptXOR(llvm::GlobalVariable *GV, llvm::Module &M);
    void encryptAES(llvm::GlobalVariable *GV, llvm::Module &M);
    void splitString(llvm::GlobalVariable *GV, llvm::Module &M);
    void stackConstruct(llvm::GlobalVariable *GV, llvm::Module &M);

    // ── Helpers ──────────────────────────────────────────
    std::vector<uint8_t> generateXORKey(size_t length);
    std::vector<uint8_t> generateAESKey();
    void xorEncryptData(std::vector<uint8_t> &data,
                         const std::vector<uint8_t> &key);
    llvm::Function *getOrCreateDecryptFunc(llvm::Module &M,
                                            const std::string &name);
    llvm::Function *getOrCreateAESDecryptFunc(llvm::Module &M);
    bool isStringGlobal(llvm::GlobalVariable *GV);
    std::vector<uint8_t> getStringBytes(llvm::GlobalVariable *GV);
};

} // namespace obf

#endif // OBF_LLVM_STRING_ENCRYPTION_H
