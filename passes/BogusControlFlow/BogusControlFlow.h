// ═══════════════════════════════════════════════════════════════
// BogusControlFlow.h — Bogus Control Flow Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert fake conditional branches using mathematically
//          opaque predicates to confuse decompilers/disassemblers
// Algorithm: Opaque predicates (x²≥0, 7y²-1≠x², etc.) create
//            branches that always go one way but appear dynamic
// LLVM API Version: 16+ (New Pass Manager)
// Technique Reference: Collberg, Thomborson, Low — "A Taxonomy
//                      of Obfuscating Transformations"
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_BOGUS_CONTROL_FLOW_H
#define OBF_LLVM_BOGUS_CONTROL_FLOW_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class BogusControlFlowPass
    : public llvm::PassInfoMixin<BogusControlFlowPass> {
public:
    explicit BogusControlFlowPass(double prob = 0.75,
                                    int loops = 2,
                                    unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Function &F,
                                 llvm::FunctionAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    double InsertProbability;
    int LoopCount;
    std::mt19937 RNG;

    void insertBogusFlow(llvm::BasicBlock &BB, llvm::Function &F);
    llvm::Value *createOpaquePredicate(llvm::IRBuilder<> &Builder,
                                        llvm::Function &F, int type);
    llvm::BasicBlock *createBogusBlock(llvm::Function &F,
                                        llvm::BasicBlock &original);
    void obfuscateLoop(llvm::Loop *L, llvm::Function &F);
};

} // namespace obf

#endif // OBF_LLVM_BOGUS_CONTROL_FLOW_H
