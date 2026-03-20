// ═══════════════════════════════════════════════════════════════
// InterpreterStub.cpp — Virtualizer Pass + Interpreter Embedding
// ═══════════════════════════════════════════════════════════════
// Purpose: LLVM pass that virtualizes selected functions by:
//   1. Lifting them to MicroVM bytecode via the Lifter
//   2. Embedding the bytecode as global constant data
//   3. Replacing the function body with a call to the interpreter
// LLVM API Version: 16+ (New Pass Manager)
// Technique: VM-based code protection
// ═══════════════════════════════════════════════════════════════

#include "Lifter.h"
#include "MicroVM.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

using namespace llvm;

namespace obf {

class VirtualizerPass
    : public PassInfoMixin<VirtualizerPass> {
public:
    explicit VirtualizerPass(
        const std::vector<std::string> &funcs = {},
        unsigned seed = 0)
        : TargetFunctions(funcs) {
        if (seed == 0) {
            std::random_device rd;
            RNG.seed(rd());
        } else {
            RNG.seed(seed);
        }
    }

    PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
    static bool isRequired() { return true; }

private:
    std::vector<std::string> TargetFunctions;
    std::mt19937 RNG;

    Function *createInterpreter(Module &M);
    void virtualizeFunction(Function &F, Module &M,
                             Function *interpreter);
};

// ═══════════════════════════════════════════════════════════════
// Create the MicroVM interpreter function in IR
// This function will be called with:
//   int64_t obf_vm_interpret(uint8_t *bytecode, int64_t bc_len,
//                             int64_t *args, int64_t num_args)
// ═══════════════════════════════════════════════════════════════
Function *VirtualizerPass::createInterpreter(Module &M) {
    auto &Ctx = M.getContext();
    auto *i8Ty = Type::getInt8Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto *ptrTy = PointerType::get(Ctx, 0);

    // Interpreter signature
    auto *fnTy = FunctionType::get(
        i64Ty, {ptrTy, i64Ty, ptrTy, i64Ty}, false);
    auto *interpFn = Function::Create(
        fnTy, GlobalValue::InternalLinkage,
        "__obf_vm_interpret", M);

    auto argIt = interpFn->arg_begin();
    Argument *bcArg = &*argIt++; bcArg->setName("bytecode");
    Argument *bcLen = &*argIt++; bcLen->setName("bc_len");
    Argument *argsArg = &*argIt++; argsArg->setName("args");
    Argument *numArgs = &*argIt; numArgs->setName("num_args");

    // Create the interpreter loop structure
    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", interpFn);
    BasicBlock *fetchBB = BasicBlock::Create(Ctx, "fetch", interpFn);
    BasicBlock *decodeBB = BasicBlock::Create(Ctx, "decode", interpFn);
    BasicBlock *haltBB = BasicBlock::Create(Ctx, "halt", interpFn);

    // Opcode dispatch blocks
    BasicBlock *pushBB = BasicBlock::Create(Ctx, "op.push", interpFn);
    BasicBlock *popBB = BasicBlock::Create(Ctx, "op.pop", interpFn);
    BasicBlock *addBB = BasicBlock::Create(Ctx, "op.add", interpFn);
    BasicBlock *subBB = BasicBlock::Create(Ctx, "op.sub", interpFn);
    BasicBlock *mulBB = BasicBlock::Create(Ctx, "op.mul", interpFn);
    BasicBlock *divBB = BasicBlock::Create(Ctx, "op.div", interpFn);
    BasicBlock *andBB = BasicBlock::Create(Ctx, "op.and", interpFn);
    BasicBlock *orBB = BasicBlock::Create(Ctx, "op.or", interpFn);
    BasicBlock *xorBB = BasicBlock::Create(Ctx, "op.xor", interpFn);
    BasicBlock *notBB = BasicBlock::Create(Ctx, "op.not", interpFn);
    BasicBlock *jmpBB = BasicBlock::Create(Ctx, "op.jmp", interpFn);
    BasicBlock *jzBB = BasicBlock::Create(Ctx, "op.jz", interpFn);
    BasicBlock *jnzBB = BasicBlock::Create(Ctx, "op.jnz", interpFn);
    BasicBlock *retBB = BasicBlock::Create(Ctx, "op.ret", interpFn);
    BasicBlock *loadBB = BasicBlock::Create(Ctx, "op.load", interpFn);
    BasicBlock *storeBB = BasicBlock::Create(Ctx, "op.store", interpFn);
    BasicBlock *cmpBB = BasicBlock::Create(Ctx, "op.cmp", interpFn);
    BasicBlock *defaultBB = BasicBlock::Create(Ctx, "op.default", interpFn);

    // Entry: allocate stack and memory
    IRBuilder<> B(entry);
    auto *stackType = ArrayType::get(i64Ty, 256);
    auto *memType = ArrayType::get(i64Ty, 256);
    Value *stack = B.CreateAlloca(stackType, nullptr, "vm.stack");
    Value *memory = B.CreateAlloca(memType, nullptr, "vm.mem");

    // Initialize arguments into memory
    // Loop: for (i = 0; i < numArgs; i++) mem[i] = args[i]
    auto *initLoopBB = BasicBlock::Create(Ctx, "init.loop", interpFn, fetchBB);
    auto *initEndBB = BasicBlock::Create(Ctx, "init.end", interpFn, fetchBB);
    B.CreateBr(initLoopBB);

    B.SetInsertPoint(initLoopBB);
    auto *initIdx = B.CreatePHI(i64Ty, 2, "init.idx");
    initIdx->addIncoming(ConstantInt::get(i64Ty, 0), entry);
    auto *initCmp = B.CreateICmpULT(initIdx, numArgs, "init.cmp");
    B.CreateCondBr(initCmp, initLoopBB, initEndBB);

    // Fix: the body needs to be in a separate block
    auto *initBodyBB = BasicBlock::Create(Ctx, "init.body", interpFn, initEndBB);

    // Re-create init loop with proper body
    initLoopBB->getTerminator()->eraseFromParent();
    B.SetInsertPoint(initLoopBB);
    B.CreateCondBr(initCmp, initBodyBB, initEndBB);

    B.SetInsertPoint(initBodyBB);
    auto *argPtr = B.CreateInBoundsGEP(i64Ty, argsArg, initIdx, "arg.ptr");
    auto *argVal = B.CreateLoad(i64Ty, argPtr, "arg.val");
    auto *memPtr = B.CreateInBoundsGEP(memType, memory,
        {ConstantInt::get(i64Ty, 0), initIdx}, "mem.ptr");
    B.CreateStore(argVal, memPtr);
    auto *initNext = B.CreateAdd(initIdx, ConstantInt::get(i64Ty, 1));
    initIdx->addIncoming(initNext, initBodyBB);
    B.CreateBr(initLoopBB);

    B.SetInsertPoint(initEndBB);
    B.CreateBr(fetchBB);

    // Fetch-decode-execute loop
    B.SetInsertPoint(fetchBB);
    auto *pc = B.CreatePHI(i64Ty, 8, "vm.pc"); // Many predecessors
    pc->addIncoming(ConstantInt::get(i64Ty, 0), initEndBB);
    auto *sp = B.CreatePHI(i64Ty, 8, "vm.sp");
    sp->addIncoming(ConstantInt::get(i64Ty, 0), initEndBB);

    // Bounds check
    auto *inBounds = B.CreateICmpULT(pc, bcLen, "pc.check");
    B.CreateCondBr(inBounds, decodeBB, haltBB);

    // Decode: read opcode
    B.SetInsertPoint(decodeBB);
    auto *opcodePtr = B.CreateInBoundsGEP(i8Ty, bcArg, pc, "bc.ptr");
    auto *opcode = B.CreateLoad(i8Ty, opcodePtr, "opcode");
    auto *opcodeExt = B.CreateZExt(opcode, i64Ty, "opcode64");

    // Switch dispatch
    auto *sw = B.CreateSwitch(opcode, defaultBB, 18);
    sw->addCase(ConstantInt::get(i8Ty, 0x01), pushBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x02), popBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x03), addBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x04), subBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x05), mulBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x06), divBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x07), andBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x08), orBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x09), xorBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x0A), notBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x0B), jmpBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x0C), jzBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x0D), jnzBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x0F), retBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x10), loadBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x11), storeBB);
    sw->addCase(ConstantInt::get(i8Ty, 0x12), cmpBB);
    sw->addCase(ConstantInt::get(i8Ty, 0xFF), haltBB);

    // Helper lambda: read 8-byte immediate at pc+1
    auto readImm = [&](IRBuilder<> &builder, Value *curPC) -> Value * {
        Value *result = ConstantInt::get(i64Ty, 0);
        for (int i = 0; i < 8; i++) {
            auto *byteOff = builder.CreateAdd(
                curPC, ConstantInt::get(i64Ty, 1 + i));
            auto *bptr = builder.CreateInBoundsGEP(
                i8Ty, bcArg, byteOff);
            auto *b = builder.CreateLoad(i8Ty, bptr);
            auto *bExt = builder.CreateZExt(b, i64Ty);
            auto *shifted = builder.CreateShl(
                bExt, ConstantInt::get(i64Ty, i * 8));
            result = builder.CreateOr(result, shifted);
        }
        return result;
    };

    // Helper: push to stack
    auto pushToStack = [&](IRBuilder<> &builder, Value *val,
                            Value *curSP) -> Value * {
        auto *sptr = builder.CreateInBoundsGEP(
            stackType, stack,
            {ConstantInt::get(i64Ty, 0), curSP});
        builder.CreateStore(val, sptr);
        return builder.CreateAdd(
            curSP, ConstantInt::get(i64Ty, 1), "sp.inc");
    };

    // Helper: pop from stack
    auto popFromStack = [&](IRBuilder<> &builder,
                             Value *curSP) -> std::pair<Value *, Value *> {
        auto *newSP = builder.CreateSub(
            curSP, ConstantInt::get(i64Ty, 1), "sp.dec");
        auto *sptr = builder.CreateInBoundsGEP(
            stackType, stack,
            {ConstantInt::get(i64Ty, 0), newSP});
        auto *val = builder.CreateLoad(i64Ty, sptr, "pop.val");
        return {val, newSP};
    };

    // ── PUSH: read immediate, push to stack ──
    {
        IRBuilder<> PB(pushBB);
        auto *imm = readImm(PB, pc);
        auto *newSP = pushToStack(PB, imm, sp);
        auto *newPC = PB.CreateAdd(pc, ConstantInt::get(i64Ty, 9));
        pc->addIncoming(newPC, pushBB);
        sp->addIncoming(newSP, pushBB);
        PB.CreateBr(fetchBB);
    }

    // ── POP: discard top ──
    {
        IRBuilder<> PB(popBB);
        auto *newSP = PB.CreateSub(sp, ConstantInt::get(i64Ty, 1));
        auto *newPC = PB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, popBB);
        sp->addIncoming(newSP, popBB);
        PB.CreateBr(fetchBB);
    }

    // ── Binary ops: ADD, SUB, MUL, DIV, AND, OR, XOR ──
    auto emitBinOp = [&](BasicBlock *bb, auto opFn) {
        IRBuilder<> OB(bb);
        auto [b, sp1] = popFromStack(OB, sp);
        auto [a, sp2] = popFromStack(OB, sp1);
        Value *result = opFn(OB, a, b);
        auto *newSP = pushToStack(OB, result, sp2);
        auto *newPC = OB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, bb);
        sp->addIncoming(newSP, bb);
        OB.CreateBr(fetchBB);
    };

    emitBinOp(addBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateAdd(a, b, "vm.add"); });
    emitBinOp(subBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateSub(a, b, "vm.sub"); });
    emitBinOp(mulBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateMul(a, b, "vm.mul"); });
    emitBinOp(divBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateSDiv(a, b, "vm.div"); });
    emitBinOp(andBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateAnd(a, b, "vm.and"); });
    emitBinOp(orBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateOr(a, b, "vm.or"); });
    emitBinOp(xorBB, [](IRBuilder<> &B, Value *a, Value *b) {
        return B.CreateXor(a, b, "vm.xor"); });

    // ── NOT ──
    {
        IRBuilder<> NB(notBB);
        auto [val, sp1] = popFromStack(NB, sp);
        auto *result = NB.CreateNot(val, "vm.not");
        auto *newSP = pushToStack(NB, result, sp1);
        auto *newPC = NB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, notBB);
        sp->addIncoming(newSP, notBB);
        NB.CreateBr(fetchBB);
    }

    // ── JMP: set PC to immediate ──
    {
        IRBuilder<> JB(jmpBB);
        auto *target = readImm(JB, pc);
        pc->addIncoming(target, jmpBB);
        sp->addIncoming(sp, jmpBB);
        JB.CreateBr(fetchBB);
    }

    // ── JZ: jump if top == 0 ──
    {
        IRBuilder<> JB(jzBB);
        auto [val, sp1] = popFromStack(JB, sp);
        auto *target = readImm(JB, pc);
        auto *isZero = JB.CreateICmpEQ(
            val, ConstantInt::get(i64Ty, 0), "jz.cmp");
        auto *fallthrough = JB.CreateAdd(
            pc, ConstantInt::get(i64Ty, 9));
        auto *newPC = JB.CreateSelect(isZero, target, fallthrough);
        pc->addIncoming(newPC, jzBB);
        sp->addIncoming(sp1, jzBB);
        JB.CreateBr(fetchBB);
    }

    // ── JNZ: jump if top != 0 ──
    {
        IRBuilder<> JB(jnzBB);
        auto [val, sp1] = popFromStack(JB, sp);
        auto *target = readImm(JB, pc);
        auto *isNonZero = JB.CreateICmpNE(
            val, ConstantInt::get(i64Ty, 0), "jnz.cmp");
        auto *fallthrough = JB.CreateAdd(
            pc, ConstantInt::get(i64Ty, 9));
        auto *newPC = JB.CreateSelect(isNonZero, target, fallthrough);
        pc->addIncoming(newPC, jnzBB);
        sp->addIncoming(sp1, jnzBB);
        JB.CreateBr(fetchBB);
    }

    // ── RET: return top of stack ──
    {
        IRBuilder<> RB(retBB);
        auto [val, sp1] = popFromStack(RB, sp);
        RB.CreateRet(val);
    }

    // ── LOAD: pop address, push mem[addr] ──
    {
        IRBuilder<> LB(loadBB);
        auto [addr, sp1] = popFromStack(LB, sp);
        auto *mptr = LB.CreateInBoundsGEP(
            memType, memory,
            {ConstantInt::get(i64Ty, 0), addr});
        auto *val = LB.CreateLoad(i64Ty, mptr, "vm.load");
        auto *newSP = pushToStack(LB, val, sp1);
        auto *newPC = LB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, loadBB);
        sp->addIncoming(newSP, loadBB);
        LB.CreateBr(fetchBB);
    }

    // ── STORE: pop value then addr, mem[addr] = value ──
    {
        IRBuilder<> SB(storeBB);
        auto [addr, sp1] = popFromStack(SB, sp);
        auto [val, sp2] = popFromStack(SB, sp1);
        auto *mptr = SB.CreateInBoundsGEP(
            memType, memory,
            {ConstantInt::get(i64Ty, 0), addr});
        SB.CreateStore(val, mptr);
        auto *newPC = SB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, storeBB);
        sp->addIncoming(sp2, storeBB);
        SB.CreateBr(fetchBB);
    }

    // ── CMP: pop two values, push comparison result ──
    {
        IRBuilder<> CB(cmpBB);
        auto [b, sp1] = popFromStack(CB, sp);
        auto [a, sp2] = popFromStack(CB, sp1);
        // Push: -1 if a < b, 0 if a == b, 1 if a > b
        auto *lt = CB.CreateICmpSLT(a, b, "cmp.lt");
        auto *eq = CB.CreateICmpEQ(a, b, "cmp.eq");
        auto *ltVal = CB.CreateSelect(
            lt, ConstantInt::get(i64Ty, -1),
            ConstantInt::get(i64Ty, 1));
        auto *result = CB.CreateSelect(
            eq, ConstantInt::get(i64Ty, 0), ltVal, "cmp.result");
        auto *newSP = pushToStack(CB, result, sp2);
        auto *newPC = CB.CreateAdd(pc, ConstantInt::get(i64Ty, 1));
        pc->addIncoming(newPC, cmpBB);
        sp->addIncoming(newSP, cmpBB);
        CB.CreateBr(fetchBB);
    }

    // ── DEFAULT / HALT ──
    {
        IRBuilder<> DB(defaultBB);
        DB.CreateBr(haltBB);
    }
    {
        IRBuilder<> HB(haltBB);
        // Return top of stack or 0
        auto *finalSP = HB.CreatePHI(i64Ty, 3, "halt.sp");
        finalSP->addIncoming(sp, fetchBB);
        finalSP->addIncoming(sp, defaultBB);

        auto *hasVal = HB.CreateICmpUGT(
            finalSP, ConstantInt::get(i64Ty, 0));
        auto *retSlot = HB.CreateSub(
            finalSP, ConstantInt::get(i64Ty, 1));
        auto *sptr = HB.CreateInBoundsGEP(
            stackType, stack,
            {ConstantInt::get(i64Ty, 0), retSlot});
        auto *retVal = HB.CreateLoad(i64Ty, sptr);
        auto *result = HB.CreateSelect(
            hasVal, retVal, ConstantInt::get(i64Ty, 0));
        HB.CreateRet(result);
    }

    return interpFn;
}

void VirtualizerPass::virtualizeFunction(
    Function &F, Module &M, Function *interpreter) {
    auto &Ctx = M.getContext();
    auto *i8Ty = Type::getInt8Ty(Ctx);
    auto *i64Ty = Type::getInt64Ty(Ctx);
    auto &RC = ReportCollector::getInstance();

    // Lift function to bytecode
    IRLifter lifter;
    VMProgram prog = lifter.liftFunction(F);

    RC.addToList("virt.functions", F.getName().str());
    RC.setNested("virt.bytecode_insns", F.getName().str(),
                 static_cast<int64_t>(prog.instructions.size()));
    RC.increment("virt.total_bytecode_insns",
                 static_cast<int64_t>(prog.instructions.size()));

    // Embed bytecode as constant global
    auto *bcType = ArrayType::get(i8Ty, prog.encodedBytecode.size());
    std::vector<Constant *> bcValues;
    for (uint8_t b : prog.encodedBytecode) {
        bcValues.push_back(ConstantInt::get(i8Ty, b));
    }
    auto *bcGV = new GlobalVariable(
        M, bcType, true, GlobalValue::PrivateLinkage,
        ConstantArray::get(bcType, bcValues),
        F.getName().str() + ".vm_bytecode");

    RC.set("virt.interpreter_stub_size",
           static_cast<int64_t>(prog.encodedBytecode.size()));

    // Clear the original function body
    F.deleteBody();
    BasicBlock *entry = BasicBlock::Create(Ctx, "entry", &F);
    IRBuilder<> B(entry);

    // Pack arguments into array
    size_t numArgs = F.arg_size();
    auto *argsType = ArrayType::get(i64Ty, std::max(numArgs, (size_t)1));
    auto *argsAlloca = B.CreateAlloca(argsType, nullptr, "vm.args");

    size_t argIdx = 0;
    for (auto &arg : F.args()) {
        Value *argVal = &arg;
        if (argVal->getType() != i64Ty) {
            if (argVal->getType()->isIntegerTy()) {
                argVal = B.CreateSExtOrTrunc(argVal, i64Ty);
            } else if (argVal->getType()->isPointerTy()) {
                argVal = B.CreatePtrToInt(argVal, i64Ty);
            } else {
                argVal = B.CreateBitCast(argVal, i64Ty);
            }
        }
        auto *ptr = B.CreateInBoundsGEP(argsType, argsAlloca,
            {ConstantInt::get(i64Ty, 0),
             ConstantInt::get(i64Ty, argIdx)});
        B.CreateStore(argVal, ptr);
        argIdx++;
    }

    // Call interpreter
    auto *bcPtr = B.CreateBitCast(bcGV,
        PointerType::get(i8Ty, 0));
    auto *argsPtr = B.CreateBitCast(argsAlloca,
        PointerType::get(i64Ty, 0));

    Value *result = B.CreateCall(interpreter, {
        bcPtr,
        ConstantInt::get(i64Ty, prog.encodedBytecode.size()),
        argsPtr,
        ConstantInt::get(i64Ty, numArgs)
    }, "vm.result");

    // Return appropriately
    if (F.getReturnType()->isVoidTy()) {
        B.CreateRetVoid();
    } else if (F.getReturnType()->isIntegerTy()) {
        if (F.getReturnType() != i64Ty) {
            result = B.CreateTrunc(result, F.getReturnType());
        }
        B.CreateRet(result);
    } else if (F.getReturnType()->isPointerTy()) {
        auto *ptr = B.CreateIntToPtr(result, F.getReturnType());
        B.CreateRet(ptr);
    } else {
        B.CreateRet(result);
    }
}

PreservedAnalyses VirtualizerPass::run(Module &M,
                                         ModuleAnalysisManager &AM) {
    auto &RC = ReportCollector::getInstance();

    // Create the interpreter function once
    Function *interpreter = createInterpreter(M);

    int virtualized = 0;
    for (auto &F : M) {
        if (F.isDeclaration()) continue;
        if (&F == interpreter) continue;

        // Check if this function should be virtualized
        bool shouldVirtualize = TargetFunctions.empty();
        for (const auto &name : TargetFunctions) {
            if (F.getName() == name) {
                shouldVirtualize = true;
                break;
            }
        }

        if (!shouldVirtualize) continue;
        if (F.getName() == "main") continue; // Don't virtualize main

        virtualizeFunction(F, M, interpreter);
        virtualized++;
    }

    RC.set("virt.functions_virtualized", virtualized);

    return (virtualized > 0) ? PreservedAnalyses::none()
                             : PreservedAnalyses::all();
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "Virtualizer",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, ModulePassManager &MPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "virtualize") {
                        MPM.addPass(obf::VirtualizerPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
