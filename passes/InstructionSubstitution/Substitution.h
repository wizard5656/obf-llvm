// ═══════════════════════════════════════════════════════════════
// Substitution.h — Instruction Substitution Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Replace standard arithmetic/logical operations with
//          semantically equivalent but complex instruction sequences
// Algorithm: MBA (Mixed Boolean-Arithmetic) transformations with
//            configurable depth, plus standard substitution patterns
// LLVM API Version: 16+ (New Pass Manager)
// Technique Reference: Collberg et al., "Manufacturing Cheap,
//                      Resilient, and Stealthy Opaque Constructs"
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_INSTRUCTION_SUBSTITUTION_H
#define OBF_LLVM_INSTRUCTION_SUBSTITUTION_H

#include "llvm/IR/PassManager.h"
#include "llvm/Pass.h"
#include <random>

namespace obf {

class InstructionSubstitutionPass
    : public llvm::PassInfoMixin<InstructionSubstitutionPass> {
public:
    explicit InstructionSubstitutionPass(int depth = 2,
                                          unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Function &F,
                                 llvm::FunctionAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    int MBADepth;          // MBA transformation depth (1–5)
    std::mt19937 RNG;      // Mersenne Twister PRNG

    // ── Substitution dispatch ────────────────────────────
    bool substituteInstruction(llvm::BinaryOperator *BO);

    // ── Arithmetic substitutions ─────────────────────────
    void substituteAdd(llvm::BinaryOperator *BO);
    void substituteSub(llvm::BinaryOperator *BO);
    void substituteMul(llvm::BinaryOperator *BO);

    // ── Logical substitutions ────────────────────────────
    void substituteAnd(llvm::BinaryOperator *BO);
    void substituteOr(llvm::BinaryOperator *BO);
    void substituteXor(llvm::BinaryOperator *BO);

    // ── MBA transformations ──────────────────────────────
    llvm::Value *applyMBA(llvm::Value *A, llvm::Value *B,
                           llvm::IRBuilder<> &Builder, int depth);
    llvm::Value *generateMBAAdd(llvm::Value *A, llvm::Value *B,
                                 llvm::IRBuilder<> &Builder, int depth);
    llvm::Value *generateMBASub(llvm::Value *A, llvm::Value *B,
                                 llvm::IRBuilder<> &Builder, int depth);
    llvm::Value *generateMBAXor(llvm::Value *A, llvm::Value *B,
                                 llvm::IRBuilder<> &Builder, int depth);
};

} // namespace obf

#endif // OBF_LLVM_INSTRUCTION_SUBSTITUTION_H
