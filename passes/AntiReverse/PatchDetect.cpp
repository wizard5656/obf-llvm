// ═══════════════════════════════════════════════════════════════
// PatchDetect.cpp — Binary Patch Detection Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert runtime CRC32 integrity check of the .text
//          section to detect binary patching/tampering
// Algorithm:
//   1. Inject a CRC32 computation function into the binary
//   2. At startup (global constructor), compute CRC of .text
//   3. Store the expected CRC in a global
//   4. At runtime, re-compute and compare
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "PatchDetect.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

using namespace llvm;

namespace obf {

PatchDetectPass::PatchDetectPass(bool isWindows)
    : IsWindows(isWindows) {}

PreservedAnalyses PatchDetectPass::run(Module &M,
                                         ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();

    insertCRCCheck(M);
    RC.increment("patch_detect.crc_checks");

    return PreservedAnalyses::none();
}

// ═══════════════════════════════════════════════════════════════
// Create a CRC32 computation function using the standard
// polynomial 0xEDB88320 (reflected form)
// ═══════════════════════════════════════════════════════════════
Function *PatchDetectPass::createCRC32Function(Module &M) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);
    auto *i8Ty = Type::getInt8Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *ptrTy = PointerType::get(i8Ty, 0);

    // uint32_t obf_crc32(const uint8_t *data, uint64_t length)
    auto *fnTy = FunctionType::get(i32Ty, {ptrTy, i64Ty}, false);
    auto *fn = Function::Create(
        fnTy, GlobalValue::InternalLinkage, "__obf_crc32", M);

    auto argIt = fn->arg_begin();
    Argument *dataArg = &*argIt++;
    dataArg->setName("data");
    Argument *lenArg = &*argIt;
    lenArg->setName("length");

    // Implementation: byte-by-byte CRC32 with polynomial table
    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", fn);
    BasicBlock *loopHeader = BasicBlock::Create(Ctx, "loop.header", fn);
    BasicBlock *loopBody = BasicBlock::Create(Ctx, "loop.body", fn);
    BasicBlock *innerLoop = BasicBlock::Create(Ctx, "inner.loop", fn);
    BasicBlock *innerEnd = BasicBlock::Create(Ctx, "inner.end", fn);
    BasicBlock *loopEnd = BasicBlock::Create(Ctx, "loop.end", fn);
    BasicBlock *exit = BasicBlock::Create(Ctx, "exit", fn);

    IRBuilder<> B(entry);
    // crc = 0xFFFFFFFF
    auto *initCRC = ConstantInt::get(i32Ty, 0xFFFFFFFF);
    B.CreateBr(loopHeader);

    // Loop over each byte
    B.SetInsertPoint(loopHeader);
    PHINode *crcPhi = B.CreatePHI(i32Ty, 2, "crc");
    crcPhi->addIncoming(initCRC, entry);
    PHINode *idxPhi = B.CreatePHI(i64Ty, 2, "idx");
    idxPhi->addIncoming(ConstantInt::get(i64Ty, 0), entry);

    Value *cmpLen = B.CreateICmpULT(idxPhi, lenArg, "cmp.len");
    B.CreateCondBr(cmpLen, loopBody, exit);

    // Load byte, XOR with CRC
    B.SetInsertPoint(loopBody);
    Value *bytePtr = B.CreateInBoundsGEP(i8Ty, dataArg, idxPhi, "ptr");
    Value *byteVal = B.CreateLoad(i8Ty, bytePtr, "byte");
    Value *byteExt = B.CreateZExt(byteVal, i32Ty, "byte32");
    Value *crcXor = B.CreateXor(crcPhi, byteExt, "crc.xor");
    B.CreateBr(innerLoop);

    // Inner loop: 8 iterations for each bit
    B.SetInsertPoint(innerLoop);
    PHINode *innerCRC = B.CreatePHI(i32Ty, 2, "inner.crc");
    innerCRC->addIncoming(crcXor, loopBody);
    PHINode *bitIdx = B.CreatePHI(i32Ty, 2, "bit.idx");
    bitIdx->addIncoming(ConstantInt::get(i32Ty, 0), loopBody);

    // if (crc & 1) crc = (crc >> 1) ^ 0xEDB88320 else crc >>= 1
    Value *lsb = B.CreateAnd(innerCRC, ConstantInt::get(i32Ty, 1), "lsb");
    Value *isSet = B.CreateICmpNE(lsb, ConstantInt::get(i32Ty, 0), "set");
    Value *shifted = B.CreateLShr(innerCRC, ConstantInt::get(i32Ty, 1), "shr");
    Value *xored = B.CreateXor(shifted,
        ConstantInt::get(i32Ty, 0xEDB88320), "polynomial");
    Value *newCRC = B.CreateSelect(isSet, xored, shifted, "new.crc");

    Value *nextBit = B.CreateAdd(bitIdx, ConstantInt::get(i32Ty, 1), "next.bit");
    innerCRC->addIncoming(newCRC, innerLoop);
    bitIdx->addIncoming(nextBit, innerLoop);

    Value *bitDone = B.CreateICmpUGE(nextBit,
        ConstantInt::get(i32Ty, 8), "bit.done");
    B.CreateCondBr(bitDone, innerEnd, innerLoop);

    // End of inner loop
    B.SetInsertPoint(innerEnd);
    Value *nextIdx = B.CreateAdd(idxPhi, ConstantInt::get(i64Ty, 1), "next.idx");
    crcPhi->addIncoming(newCRC, innerEnd);
    idxPhi->addIncoming(nextIdx, innerEnd);
    B.CreateBr(loopHeader);

    // Return ~crc
    B.SetInsertPoint(exit);
    Value *finalCRC = B.CreateNot(crcPhi, "final.crc");
    B.CreateRet(finalCRC);

    return fn;
}

void PatchDetectPass::insertCRCCheck(Module &M) {
    auto &Ctx = M.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);
    auto *i8Ty = Type::getInt8Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);

    // Create CRC32 function
    Function *crc32Fn = createCRC32Function(M);

    // Create globals for section boundaries and expected CRC
    auto *expectedCRC = new GlobalVariable(
        M, i32Ty, false, GlobalValue::InternalLinkage,
        ConstantInt::get(i32Ty, 0), "__obf_expected_crc");

    // Declare linker-provided symbols for .text section bounds
    // On Linux: __executable_start, __etext
    // On Windows: use GetModuleHandle + PE parsing
    auto *textStart = new GlobalVariable(
        M, i8Ty, false, GlobalValue::ExternalLinkage,
        nullptr, IsWindows ? "__ImageBase" : "__executable_start");
    textStart->setExternallyInitialized(true);

    // Create initialization constructor
    auto *initTy = FunctionType::get(Type::getVoidTy(Ctx), false);
    auto *initFn = Function::Create(
        initTy, GlobalValue::InternalLinkage,
        "__obf_crc_init", M);

    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", initFn);
    IRBuilder<> B(entry);

    // Compute CRC of first 4096 bytes of .text (approximation)
    auto *ptrTy = PointerType::get(i8Ty, 0);
    auto *textPtr = B.CreateBitCast(textStart, ptrTy, "text.ptr");
    Value *crc = B.CreateCall(crc32Fn,
        {textPtr, ConstantInt::get(i64Ty, 4096)}, "init.crc");
    B.CreateStore(crc, expectedCRC);
    B.CreateRetVoid();

    appendToGlobalCtors(M, initFn, 65530);

    // Create verification function called at runtime
    auto *verifyFn = Function::Create(
        FunctionType::get(i32Ty, false),
        GlobalValue::InternalLinkage,
        "__obf_crc_verify", M);

    BasicBlock *ventry = BasicBlock::Create(Ctx, "entry", verifyFn);
    BasicBlock *okBB = BasicBlock::Create(Ctx, "ok", verifyFn);
    BasicBlock *failBB = BasicBlock::Create(Ctx, "fail", verifyFn);

    IRBuilder<> VB(ventry);
    auto *vtextPtr = VB.CreateBitCast(textStart, ptrTy, "v.text.ptr");
    Value *currentCRC = VB.CreateCall(crc32Fn,
        {vtextPtr, ConstantInt::get(i64Ty, 4096)}, "current.crc");
    Value *expected = VB.CreateLoad(i32Ty, expectedCRC, "expected.crc");
    Value *match = VB.CreateICmpEQ(currentCRC, expected, "crc.match");
    VB.CreateCondBr(match, okBB, failBB);

    IRBuilder<> OkB(okBB);
    OkB.CreateRet(ConstantInt::get(i32Ty, 0));

    IRBuilder<> FailB(failBB);
    // Call exit on tamper detection
    std::string exitName = IsWindows ? "ExitProcess" : "exit";
    auto *exitTy = FunctionType::get(Type::getVoidTy(Ctx), {i32Ty}, false);
    auto exitFn = M.getOrInsertFunction(exitName, exitTy);
    FailB.CreateCall(exitFn, {ConstantInt::get(i32Ty, -1)});
    FailB.CreateUnreachable();

    // Insert verification call into main
    for (auto &F : M) {
        if (F.getName() == "main" || F.getName() == "_main") {
            BasicBlock &mainEntry = F.getEntryBlock();
            Instruction *firstInst = &*mainEntry.getFirstInsertionPt();
            IRBuilder<> MB(firstInst);
            MB.CreateCall(verifyFn, {});
            break;
        }
    }
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "PatchDetect",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "patch-detect") {
                        MPM.addPass(obf::PatchDetectPass());
                        return true;
                    }
                    if (Name == "patch-detect-win") {
                        MPM.addPass(obf::PatchDetectPass(true));
                        return true;
                    }
                    return false;
                });
        }
    };
}
