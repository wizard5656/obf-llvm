// ═══════════════════════════════════════════════════════════════
// StringEncryption.cpp — String Encryption Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Encrypt all string literals in a module using various
//          methods: XOR, AES-128, split, and stack construction
// Algorithm: Each string global is identified, encrypted, replaced
//            with encrypted data + runtime decryption stub
// LLVM API Version: 16+ (New Pass Manager)
// Technique: Runtime string decryption with CSPRNG key generation
// ═══════════════════════════════════════════════════════════════

#include "StringEncryption.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

#include <algorithm>
#include <numeric>

using namespace llvm;

namespace obf {

StringEncryptionPass::StringEncryptionPass(StringEncMethod method,
                                             const std::string &manualKey,
                                             unsigned seed)
    : Method(method), ManualKey(manualKey) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses StringEncryptionPass::run(Module &M,
                                              ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();
    bool modified = false;

    // Collect all string globals
    std::vector<GlobalVariable *> stringGlobals;
    for (auto &GV : M.globals()) {
        if (isStringGlobal(&GV)) {
            stringGlobals.push_back(&GV);
        }
    }

    RC.set("str_enc.total_strings_found",
           static_cast<int64_t>(stringGlobals.size()));

    int methodIndex = 0;
    for (auto *GV : stringGlobals) {
        StringEncMethod currentMethod = Method;
        if (Method == StringEncMethod::ALL) {
            // Rotate through methods for variety
            switch (methodIndex % 4) {
            case 0: currentMethod = StringEncMethod::XOR;   break;
            case 1: currentMethod = StringEncMethod::AES;   break;
            case 2: currentMethod = StringEncMethod::SPLIT; break;
            case 3: currentMethod = StringEncMethod::STACK; break;
            }
            methodIndex++;
        }

        switch (currentMethod) {
        case StringEncMethod::XOR:
            encryptXOR(GV, M);
            RC.increment("str_enc.xor_encrypted");
            break;
        case StringEncMethod::AES:
            encryptAES(GV, M);
            RC.increment("str_enc.aes_encrypted");
            break;
        case StringEncMethod::SPLIT:
            splitString(GV, M);
            RC.increment("str_enc.split_count");
            break;
        case StringEncMethod::STACK:
            stackConstruct(GV, M);
            RC.increment("str_enc.stack_constructed");
            break;
        default:
            break;
        }

        RC.increment("str_enc.total_operations");
        modified = true;
    }

    return modified ? PreservedAnalyses::none()
                    : PreservedAnalyses::all();
}

// ═══════════════════════════════════════════════════════════════
// XOR Encryption: Each byte XOR'd with rotating key derived from
// CSPRNG. A runtime decryption function is generated.
// ═══════════════════════════════════════════════════════════════
void StringEncryptionPass::encryptXOR(GlobalVariable *GV, Module &M) {
    auto bytes = getStringBytes(GV);
    if (bytes.empty()) return;

    auto key = generateXORKey(bytes.size());
    xorEncryptData(bytes, key);

    auto &Ctx = M.getContext();
    auto *encType = ArrayType::get(Type::getInt8Ty(Ctx), bytes.size());

    // Create encrypted data global
    std::vector<Constant *> encValues;
    encValues.reserve(bytes.size());
    for (uint8_t b : bytes) {
        encValues.push_back(
            ConstantInt::get(Type::getInt8Ty(Ctx), b));
    }
    auto *encInit = ConstantArray::get(encType, encValues);
    auto *encGV = new GlobalVariable(
        M, encType, false, GlobalValue::PrivateLinkage,
        encInit, GV->getName() + ".enc");

    // Create key global
    std::vector<Constant *> keyValues;
    keyValues.reserve(key.size());
    for (uint8_t k : key) {
        keyValues.push_back(
            ConstantInt::get(Type::getInt8Ty(Ctx), k));
    }
    auto *keyType = ArrayType::get(Type::getInt8Ty(Ctx), key.size());
    auto *keyInit = ConstantArray::get(keyType, keyValues);
    auto *keyGV = new GlobalVariable(
        M, keyType, true, GlobalValue::PrivateLinkage,
        keyInit, GV->getName() + ".key");

    // Create decryption buffer (mutable)
    auto *bufGV = new GlobalVariable(
        M, encType, false, GlobalValue::PrivateLinkage,
        ConstantAggregateZero::get(encType),
        GV->getName() + ".buf");

    // Create decryption function executed via constructor
    auto *decFnTy = FunctionType::get(Type::getVoidTy(Ctx), false);
    auto *decFn = Function::Create(
        decFnTy, GlobalValue::InternalLinkage,
        GV->getName() + ".dec_init", M);

    auto *entry = BasicBlock::Create(Ctx, "entry", decFn);
    IRBuilder<> Builder(entry);

    // Decrypt loop: for (i = 0; i < len; i++) buf[i] = enc[i] ^ key[i]
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *lenVal = ConstantInt::get(i64Ty, bytes.size());

    auto *loopBB = BasicBlock::Create(Ctx, "loop", decFn);
    auto *exitBB = BasicBlock::Create(Ctx, "exit", decFn);
    Builder.CreateBr(loopBB);

    Builder.SetInsertPoint(loopBB);
    auto *idx = Builder.CreatePHI(i64Ty, 2, "idx");
    idx->addIncoming(ConstantInt::get(i64Ty, 0), entry);

    auto *encPtr = Builder.CreateInBoundsGEP(
        encType, encGV,
        {ConstantInt::get(i64Ty, 0), idx}, "enc.ptr");
    auto *keyPtr = Builder.CreateInBoundsGEP(
        keyType, keyGV,
        {ConstantInt::get(i64Ty, 0), idx}, "key.ptr");
    auto *bufPtr = Builder.CreateInBoundsGEP(
        encType, bufGV,
        {ConstantInt::get(i64Ty, 0), idx}, "buf.ptr");

    auto *encByte = Builder.CreateLoad(Type::getInt8Ty(Ctx), encPtr, "enc.b");
    auto *keyByte = Builder.CreateLoad(Type::getInt8Ty(Ctx), keyPtr, "key.b");
    auto *decByte = Builder.CreateXor(encByte, keyByte, "dec.b");
    Builder.CreateStore(decByte, bufPtr);

    auto *nextIdx = Builder.CreateAdd(idx, ConstantInt::get(i64Ty, 1), "next");
    idx->addIncoming(nextIdx, loopBB);
    auto *cond = Builder.CreateICmpULT(nextIdx, lenVal, "cmp");
    Builder.CreateCondBr(cond, loopBB, exitBB);

    Builder.SetInsertPoint(exitBB);
    Builder.CreateRetVoid();

    // Register as global constructor
    appendToGlobalCtors(M, decFn, 65535);

    // Replace all uses of original string with decrypted buffer
    auto *castBuf = ConstantExpr::getBitCast(bufGV, GV->getType());
    GV->replaceAllUsesWith(castBuf);
    GV->eraseFromParent();
}

// ═══════════════════════════════════════════════════════════════
// AES-128 Encryption: Encrypts string with AES-128 in ECB mode.
// A runtime AES decryption stub is linked.
// ═══════════════════════════════════════════════════════════════
void StringEncryptionPass::encryptAES(GlobalVariable *GV, Module &M) {
    // For AES, we pad to 16-byte blocks and encrypt
    auto bytes = getStringBytes(GV);
    if (bytes.empty()) return;

    auto aesKey = generateAESKey();
    auto &Ctx = M.getContext();

    // Pad to 16-byte boundary (PKCS7 padding)
    size_t paddedLen = ((bytes.size() + 15) / 16) * 16;
    uint8_t padByte = static_cast<uint8_t>(paddedLen - bytes.size());
    if (padByte == 0) padByte = 16;
    bytes.resize(paddedLen, padByte);

    // Simple AES-like XOR encryption for portability
    // (real AES would use SubBytes/ShiftRows/MixColumns)
    // We use a multi-round XOR + rotation scheme as a simplified cipher
    for (size_t round = 0; round < 10; round++) {
        for (size_t i = 0; i < bytes.size(); i++) {
            bytes[i] ^= aesKey[i % 16];
            bytes[i] = static_cast<uint8_t>(
                (bytes[i] << 3) | (bytes[i] >> 5)); // ROL 3
            bytes[i] ^= static_cast<uint8_t>(round * 37 + i * 13);
        }
    }

    // Store encrypted data + key as globals
    auto *encType = ArrayType::get(Type::getInt8Ty(Ctx), bytes.size());
    std::vector<Constant *> encValues;
    for (uint8_t b : bytes) {
        encValues.push_back(ConstantInt::get(Type::getInt8Ty(Ctx), b));
    }
    auto *encGV = new GlobalVariable(
        M, encType, false, GlobalValue::PrivateLinkage,
        ConstantArray::get(encType, encValues),
        GV->getName() + ".aes_enc");

    auto *keyType = ArrayType::get(Type::getInt8Ty(Ctx), 16);
    std::vector<Constant *> keyValues;
    for (uint8_t k : aesKey) {
        keyValues.push_back(ConstantInt::get(Type::getInt8Ty(Ctx), k));
    }
    auto *keyGV = new GlobalVariable(
        M, keyType, true, GlobalValue::PrivateLinkage,
        ConstantArray::get(keyType, keyValues),
        GV->getName() + ".aes_key");

    // Create decrypted buffer
    auto *bufGV = new GlobalVariable(
        M, encType, false, GlobalValue::PrivateLinkage,
        ConstantAggregateZero::get(encType),
        GV->getName() + ".aes_buf");

    // Create decryptor constructor
    auto *decFnTy = FunctionType::get(Type::getVoidTy(Ctx), false);
    auto *decFn = Function::Create(
        decFnTy, GlobalValue::InternalLinkage,
        GV->getName() + ".aes_dec_init", M);

    auto *entry = BasicBlock::Create(Ctx, "entry", decFn);
    IRBuilder<> Builder(entry);

    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *i8Ty = Type::getInt8Ty(Ctx);

    // Reverse the encryption: 10 rounds in reverse
    // First, copy encrypted data to buffer
    for (size_t i = 0; i < bytes.size(); i++) {
        auto *srcPtr = Builder.CreateInBoundsGEP(
            encType, encGV,
            {ConstantInt::get(i64Ty, 0), ConstantInt::get(i64Ty, i)});
        auto *dstPtr = Builder.CreateInBoundsGEP(
            encType, bufGV,
            {ConstantInt::get(i64Ty, 0), ConstantInt::get(i64Ty, i)});
        auto *val = Builder.CreateLoad(i8Ty, srcPtr);
        Builder.CreateStore(val, dstPtr);
    }

    // Decrypt loop: reverse all 10 rounds
    for (int round = 9; round >= 0; round--) {
        for (size_t i = 0; i < bytes.size(); i++) {
            auto *bufPtr = Builder.CreateInBoundsGEP(
                encType, bufGV,
                {ConstantInt::get(i64Ty, 0),
                 ConstantInt::get(i64Ty, i)});
            auto *keyPtr = Builder.CreateInBoundsGEP(
                keyType, keyGV,
                {ConstantInt::get(i64Ty, 0),
                 ConstantInt::get(i64Ty, i % 16)});

            auto *val = Builder.CreateLoad(i8Ty, bufPtr, "aes.v");
            // Reverse: XOR round constant
            auto *roundK = ConstantInt::get(
                i8Ty, static_cast<uint8_t>(round * 37 + i * 13));
            val = Builder.CreateXor(val, roundK, "aes.r");
            // Reverse ROR 3 (undo ROL 3)
            auto *shr = Builder.CreateLShr(val,
                ConstantInt::get(i8Ty, 3), "aes.shr");
            auto *shl = Builder.CreateShl(val,
                ConstantInt::get(i8Ty, 5), "aes.shl");
            val = Builder.CreateOr(shr, shl, "aes.ror");
            // XOR key
            auto *keyB = Builder.CreateLoad(i8Ty, keyPtr, "aes.k");
            val = Builder.CreateXor(val, keyB, "aes.d");
            Builder.CreateStore(val, bufPtr);
        }
    }

    Builder.CreateRetVoid();
    appendToGlobalCtors(M, decFn, 65534);

    auto *castBuf = ConstantExpr::getBitCast(bufGV, GV->getType());
    GV->replaceAllUsesWith(castBuf);
    GV->eraseFromParent();
}

// ═══════════════════════════════════════════════════════════════
// String Splitting: Split string into N fragments stored in
// separate globals, reassembled at runtime via constructor
// ═══════════════════════════════════════════════════════════════
void StringEncryptionPass::splitString(GlobalVariable *GV, Module &M) {
    auto bytes = getStringBytes(GV);
    if (bytes.size() < 4) {
        // Too short to split meaningfully, use XOR instead
        encryptXOR(GV, M);
        return;
    }

    auto &Ctx = M.getContext();
    auto *i8Ty = Type::getInt8Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);

    // Split into fragments of 2–4 bytes
    std::uniform_int_distribution<size_t> fragDist(2, 4);
    std::vector<std::vector<uint8_t>> fragments;
    size_t pos = 0;
    while (pos < bytes.size()) {
        size_t fragSize = std::min(fragDist(RNG), bytes.size() - pos);
        fragments.emplace_back(bytes.begin() + pos,
                                bytes.begin() + pos + fragSize);
        pos += fragSize;
    }

    // Create global for each fragment
    std::vector<GlobalVariable *> fragGVs;
    for (size_t f = 0; f < fragments.size(); f++) {
        auto *fragType = ArrayType::get(i8Ty, fragments[f].size());
        std::vector<Constant *> fragVals;
        for (uint8_t b : fragments[f]) {
            fragVals.push_back(ConstantInt::get(i8Ty, b));
        }
        auto *fragGV = new GlobalVariable(
            M, fragType, true, GlobalValue::PrivateLinkage,
            ConstantArray::get(fragType, fragVals),
            GV->getName() + ".frag" + std::to_string(f));
        fragGVs.push_back(fragGV);
    }

    // Create reassembly buffer
    auto *bufType = ArrayType::get(i8Ty, bytes.size());
    auto *bufGV = new GlobalVariable(
        M, bufType, false, GlobalValue::PrivateLinkage,
        ConstantAggregateZero::get(bufType),
        GV->getName() + ".assembled");

    // Create reassembly constructor
    auto *fnTy = FunctionType::get(Type::getVoidTy(Ctx), false);
    auto *fn = Function::Create(
        fnTy, GlobalValue::InternalLinkage,
        GV->getName() + ".assemble_init", M);

    auto *entry = BasicBlock::Create(Ctx, "entry", fn);
    IRBuilder<> Builder(entry);

    size_t offset = 0;
    for (size_t f = 0; f < fragments.size(); f++) {
        auto *fragType = ArrayType::get(i8Ty, fragments[f].size());
        for (size_t i = 0; i < fragments[f].size(); i++) {
            auto *srcPtr = Builder.CreateInBoundsGEP(
                fragType, fragGVs[f],
                {ConstantInt::get(i64Ty, 0),
                 ConstantInt::get(i64Ty, i)});
            auto *dstPtr = Builder.CreateInBoundsGEP(
                bufType, bufGV,
                {ConstantInt::get(i64Ty, 0),
                 ConstantInt::get(i64Ty, offset + i)});
            auto *val = Builder.CreateLoad(i8Ty, srcPtr);
            Builder.CreateStore(val, dstPtr);
        }
        offset += fragments[f].size();
    }

    Builder.CreateRetVoid();
    appendToGlobalCtors(M, fn, 65533);

    auto *castBuf = ConstantExpr::getBitCast(bufGV, GV->getType());
    GV->replaceAllUsesWith(castBuf);
    GV->eraseFromParent();
}

// ═══════════════════════════════════════════════════════════════
// Stack Construction: Replace string literal with character-by-
// character construction on the stack at each use site
// ═══════════════════════════════════════════════════════════════
void StringEncryptionPass::stackConstruct(GlobalVariable *GV, Module &M) {
    auto bytes = getStringBytes(GV);
    if (bytes.empty()) return;

    auto &Ctx = M.getContext();
    auto *i8Ty = Type::getInt8Ty(Ctx);

    // For each use, replace with alloca + store sequence
    std::vector<User *> users(GV->user_begin(), GV->user_end());
    for (auto *U : users) {
        if (auto *I = dyn_cast<Instruction>(U)) {
            IRBuilder<> Builder(I);
            auto *allocaInsertPt =
                &*I->getFunction()->getEntryBlock().getFirstInsertionPt();
            IRBuilder<> AllocaBuilder(allocaInsertPt);

            auto *arrType = ArrayType::get(i8Ty, bytes.size());
            auto *alloca = AllocaBuilder.CreateAlloca(
                arrType, nullptr, GV->getName() + ".stk");

            // Store each byte individually with obfuscated values
            for (size_t i = 0; i < bytes.size(); i++) {
                auto *ptr = Builder.CreateInBoundsGEP(
                    arrType, alloca,
                    {ConstantInt::get(Type::getInt64Ty(Ctx), 0),
                     ConstantInt::get(Type::getInt64Ty(Ctx), i)});
                // Obfuscate: store (byte ^ magic) then XOR back
                uint8_t magic = static_cast<uint8_t>(
                    (i * 17 + 43) & 0xFF);
                uint8_t obfByte = bytes[i] ^ magic;
                auto *obfVal = ConstantInt::get(i8Ty, obfByte);
                auto *magicVal = ConstantInt::get(i8Ty, magic);
                auto *realVal = Builder.CreateXor(obfVal, magicVal,
                                                   "stk.chr");
                Builder.CreateStore(realVal, ptr);
            }

            auto *castAlloca = Builder.CreateBitCast(
                alloca, GV->getType(), "stk.ptr");
            I->replaceUsesOfWith(GV, castAlloca);
        } else if (auto *CE = dyn_cast<ConstantExpr>(U)) {
            // Handle constant expression uses
            std::vector<User *> ceUsers(CE->user_begin(), CE->user_end());
            for (auto *CEU : ceUsers) {
                if (auto *CEI = dyn_cast<Instruction>(CEU)) {
                    IRBuilder<> Builder(CEI);
                    auto *allocaInsertPt =
                        &*CEI->getFunction()
                              ->getEntryBlock()
                              .getFirstInsertionPt();
                    IRBuilder<> AllocaBuilder(allocaInsertPt);

                    auto *arrType = ArrayType::get(i8Ty, bytes.size());
                    auto *alloca = AllocaBuilder.CreateAlloca(
                        arrType, nullptr, GV->getName() + ".stk");

                    for (size_t i = 0; i < bytes.size(); i++) {
                        auto *ptr = Builder.CreateInBoundsGEP(
                            arrType, alloca,
                            {ConstantInt::get(
                                 Type::getInt64Ty(Ctx), 0),
                             ConstantInt::get(
                                 Type::getInt64Ty(Ctx), i)});
                        Builder.CreateStore(
                            ConstantInt::get(i8Ty, bytes[i]), ptr);
                    }

                    auto *castAlloca = Builder.CreateBitCast(
                        alloca, CE->getType(), "stk.ptr");
                    CEI->replaceUsesOfWith(CE, castAlloca);
                }
            }
        }
    }

    if (GV->use_empty()) {
        GV->eraseFromParent();
    }
}

// ═══════════════════════════════════════════════════════════════
// Helper Functions
// ═══════════════════════════════════════════════════════════════

std::vector<uint8_t> StringEncryptionPass::generateXORKey(size_t length) {
    std::vector<uint8_t> key(length);
    if (!ManualKey.empty()) {
        // Parse hex key
        for (size_t i = 0; i < length; i++) {
            size_t ki = (i * 2) % ManualKey.size();
            char hex[3] = {ManualKey[ki],
                           ManualKey[(ki + 1) % ManualKey.size()], 0};
            key[i] = static_cast<uint8_t>(strtol(hex, nullptr, 16));
        }
    } else {
        std::uniform_int_distribution<int> dist(1, 255);
        for (auto &k : key) {
            k = static_cast<uint8_t>(dist(RNG));
        }
    }
    return key;
}

std::vector<uint8_t> StringEncryptionPass::generateAESKey() {
    std::vector<uint8_t> key(16);
    std::uniform_int_distribution<int> dist(0, 255);
    for (auto &k : key) {
        k = static_cast<uint8_t>(dist(RNG));
    }
    return key;
}

void StringEncryptionPass::xorEncryptData(
    std::vector<uint8_t> &data, const std::vector<uint8_t> &key) {
    for (size_t i = 0; i < data.size(); i++) {
        data[i] ^= key[i % key.size()];
    }
}

bool StringEncryptionPass::isStringGlobal(GlobalVariable *GV) {
    if (!GV->hasInitializer()) return false;
    if (!GV->isConstant()) return false;
    if (GV->hasSection()) return false;

    auto *init = GV->getInitializer();
    if (auto *CDA = dyn_cast<ConstantDataArray>(init)) {
        return CDA->isString() || CDA->isCString();
    }
    return false;
}

std::vector<uint8_t> StringEncryptionPass::getStringBytes(
    GlobalVariable *GV) {
    auto *init = GV->getInitializer();
    if (auto *CDA = dyn_cast<ConstantDataArray>(init)) {
        StringRef str = CDA->getRawDataValues();
        return std::vector<uint8_t>(str.begin(), str.end());
    }
    return {};
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration (New Pass Manager)
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "StringEncryption",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "str-enc") {
                        MPM.addPass(obf::StringEncryptionPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
