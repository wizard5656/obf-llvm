// ═══════════════════════════════════════════════════════════════
// Lifter.cpp — LLVM IR to MicroVM Bytecode Lifter (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Translate LLVM IR instructions to MicroVM bytecode
// Algorithm:
//   1. First pass: assign memory slots to all Values
//   2. Second pass: compute basic block byte offsets
//   3. Third pass: emit bytecode for each instruction
//   4. Encode final program
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "Lifter.h"
#include "llvm/IR/Constants.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace obf {

int64_t IRLifter::getSlot(const Value *V) {
    auto it = ValueSlots.find(V);
    if (it != ValueSlots.end()) return it->second;
    int64_t slot = NextSlot++;
    ValueSlots[V] = slot;
    return slot;
}

void IRLifter::emitPushValue(const Value *V, VMProgram &prog) {
    if (auto *CI = dyn_cast<ConstantInt>(V)) {
        // Push constant directly
        prog.instructions.emplace_back(
            VMOpcode::VM_PUSH, CI->getSExtValue(), "push_const");
    } else {
        // Load from memory slot
        int64_t slot = getSlot(V);
        prog.instructions.emplace_back(
            VMOpcode::VM_PUSH, slot, "push_slot_addr");
        prog.instructions.emplace_back(
            VMOpcode::VM_LOAD, 0, "load_from_slot");
    }
}

void IRLifter::emitPopToSlot(int64_t slot, VMProgram &prog) {
    // Store top of stack to memory slot
    prog.instructions.emplace_back(
        VMOpcode::VM_PUSH, slot, "push_dest_addr");
    prog.instructions.emplace_back(
        VMOpcode::VM_STORE, 0, "store_to_slot");
}

VMProgram IRLifter::liftFunction(Function &F) {
    VMProgram prog;
    prog.functionName = F.getName().str();
    ValueSlots.clear();
    NextSlot = 0;

    // Allocate slots for function arguments
    for (auto &arg : F.args()) {
        getSlot(&arg);
    }

    // First pass: assign slots to all values
    for (auto &BB : F) {
        for (auto &I : BB) {
            if (!I.getType()->isVoidTy()) {
                getSlot(&I);
            }
        }
    }

    prog.localMemorySize = static_cast<size_t>(NextSlot + 16) * 8;

    // Compute basic block offsets (approximate)
    std::map<BasicBlock *, size_t> blockOffsets;
    size_t currentOffset = 0;
    for (auto &BB : F) {
        blockOffsets[&BB] = currentOffset;
        for (auto &I : BB) {
            // Estimate instruction count per LLVM instruction
            if (isa<BinaryOperator>(&I)) currentOffset += 5;
            else if (isa<ReturnInst>(&I)) currentOffset += 2;
            else if (isa<BranchInst>(&I)) currentOffset += 3;
            else if (isa<ICmpInst>(&I)) currentOffset += 4;
            else if (isa<LoadInst>(&I)) currentOffset += 3;
            else if (isa<StoreInst>(&I)) currentOffset += 3;
            else if (isa<AllocaInst>(&I)) currentOffset += 1;
            else currentOffset += 2;
        }
    }

    // Second pass: emit bytecode
    for (auto &BB : F) {
        // Add a label comment for debugging
        for (auto &I : BB) {
            if (auto *BO = dyn_cast<BinaryOperator>(&I)) {
                liftBinaryOp(BO, prog);
            } else if (auto *LI = dyn_cast<LoadInst>(&I)) {
                liftLoad(LI, prog);
            } else if (auto *SI = dyn_cast<StoreInst>(&I)) {
                liftStore(SI, prog);
            } else if (auto *RI = dyn_cast<ReturnInst>(&I)) {
                liftReturn(RI, prog);
            } else if (auto *IC = dyn_cast<ICmpInst>(&I)) {
                liftICmp(IC, prog);
            } else if (auto *BI = dyn_cast<BranchInst>(&I)) {
                liftBranch(BI, prog, blockOffsets);
            } else if (auto *AI = dyn_cast<AllocaInst>(&I)) {
                liftAlloca(AI, prog);
            }
            // Other instructions are skipped (unsupported in VM)
        }
    }

    // Terminate with HALT
    prog.instructions.emplace_back(VMOpcode::VM_HALT);

    // Encode to binary
    prog.encode();

    return prog;
}

void IRLifter::liftBinaryOp(BinaryOperator *BO, VMProgram &prog) {
    // Push operands
    emitPushValue(BO->getOperand(0), prog);
    emitPushValue(BO->getOperand(1), prog);

    // Emit operation
    switch (BO->getOpcode()) {
    case Instruction::Add:
        prog.instructions.emplace_back(VMOpcode::VM_ADD);
        break;
    case Instruction::Sub:
        prog.instructions.emplace_back(VMOpcode::VM_SUB);
        break;
    case Instruction::Mul:
        prog.instructions.emplace_back(VMOpcode::VM_MUL);
        break;
    case Instruction::SDiv:
    case Instruction::UDiv:
        prog.instructions.emplace_back(VMOpcode::VM_DIV);
        break;
    case Instruction::And:
        prog.instructions.emplace_back(VMOpcode::VM_AND);
        break;
    case Instruction::Or:
        prog.instructions.emplace_back(VMOpcode::VM_OR);
        break;
    case Instruction::Xor:
        prog.instructions.emplace_back(VMOpcode::VM_XOR);
        break;
    default:
        // Unsupported: emit as ADD 0 (identity)
        prog.instructions.emplace_back(VMOpcode::VM_ADD);
        break;
    }

    // Store result
    int64_t resultSlot = getSlot(BO);
    emitPopToSlot(resultSlot, prog);
}

void IRLifter::liftLoad(LoadInst *LI, VMProgram &prog) {
    emitPushValue(LI->getPointerOperand(), prog);
    prog.instructions.emplace_back(VMOpcode::VM_LOAD);
    int64_t slot = getSlot(LI);
    emitPopToSlot(slot, prog);
}

void IRLifter::liftStore(StoreInst *SI, VMProgram &prog) {
    emitPushValue(SI->getValueOperand(), prog);
    emitPushValue(SI->getPointerOperand(), prog);
    prog.instructions.emplace_back(VMOpcode::VM_STORE);
}

void IRLifter::liftReturn(ReturnInst *RI, VMProgram &prog) {
    if (RI->getReturnValue()) {
        emitPushValue(RI->getReturnValue(), prog);
    }
    prog.instructions.emplace_back(VMOpcode::VM_RET);
}

void IRLifter::liftICmp(ICmpInst *IC, VMProgram &prog) {
    emitPushValue(IC->getOperand(0), prog);
    emitPushValue(IC->getOperand(1), prog);
    prog.instructions.emplace_back(VMOpcode::VM_CMP);
    int64_t slot = getSlot(IC);
    emitPopToSlot(slot, prog);
}

void IRLifter::liftBranch(BranchInst *BI, VMProgram &prog,
                           std::map<BasicBlock *, size_t> &blockOffsets) {
    if (BI->isUnconditional()) {
        BasicBlock *target = BI->getSuccessor(0);
        auto it = blockOffsets.find(target);
        int64_t offset = (it != blockOffsets.end()) ? it->second : 0;
        prog.instructions.emplace_back(VMOpcode::VM_JMP, offset, "jmp");
    } else {
        Value *cond = BI->getCondition();
        emitPushValue(cond, prog);

        BasicBlock *trueBB = BI->getSuccessor(0);
        BasicBlock *falseBB = BI->getSuccessor(1);

        auto trueIt = blockOffsets.find(trueBB);
        auto falseIt = blockOffsets.find(falseBB);

        int64_t trueOff = (trueIt != blockOffsets.end()) ?
                           trueIt->second : 0;
        int64_t falseOff = (falseIt != blockOffsets.end()) ?
                            falseIt->second : 0;

        prog.instructions.emplace_back(VMOpcode::VM_JNZ, trueOff, "jnz");
        prog.instructions.emplace_back(VMOpcode::VM_JMP, falseOff, "jmp");
    }
}

void IRLifter::liftAlloca(AllocaInst *AI, VMProgram &prog) {
    // Just assign a slot — the memory is implicit
    getSlot(AI);
}

} // namespace obf
