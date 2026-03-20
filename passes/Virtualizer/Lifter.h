// ═══════════════════════════════════════════════════════════════
// Lifter.h — LLVM IR to MicroVM Bytecode Lifter (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Translate selected LLVM IR functions to MicroVM bytecode
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_LIFTER_H
#define OBF_LLVM_LIFTER_H

#include "MicroVM.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include <map>

namespace obf {

class IRLifter {
public:
    /// Lift an LLVM IR function to MicroVM bytecode
    VMProgram liftFunction(llvm::Function &F);

private:
    // Maps LLVM values to VM local memory slots
    std::map<const llvm::Value *, int64_t> ValueSlots;
    int64_t NextSlot = 0;

    // Get or assign a memory slot for a value
    int64_t getSlot(const llvm::Value *V);

    // Lift individual instruction types
    void liftBinaryOp(llvm::BinaryOperator *BO, VMProgram &prog);
    void liftLoad(llvm::LoadInst *LI, VMProgram &prog);
    void liftStore(llvm::StoreInst *SI, VMProgram &prog);
    void liftReturn(llvm::ReturnInst *RI, VMProgram &prog);
    void liftICmp(llvm::ICmpInst *IC, VMProgram &prog);
    void liftBranch(llvm::BranchInst *BI, VMProgram &prog,
                     std::map<llvm::BasicBlock *, size_t> &blockOffsets);
    void liftAlloca(llvm::AllocaInst *AI, VMProgram &prog);

    // Emit code to push a value onto the VM stack
    void emitPushValue(const llvm::Value *V, VMProgram &prog);
    // Emit code to pop the VM stack into a memory slot
    void emitPopToSlot(int64_t slot, VMProgram &prog);
};

} // namespace obf

#endif // OBF_LLVM_LIFTER_H
