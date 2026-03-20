// ═══════════════════════════════════════════════════════════════
// Flattening.h — Control Flow Flattening Pass (Header)
// ═══════════════════════════════════════════════════════════════
// Purpose: Transform function control flow into a flat switch-
//          dispatcher state machine to defeat structural analysis
// Algorithm: Each basic block becomes a case in a while(true)
//            switch(state) dispatcher loop
// LLVM API Version: 16+ (New Pass Manager)
// Technique Reference: Wang et al., "Obfuscating Control Flow"
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_CONTROL_FLOW_FLATTENING_H
#define OBF_LLVM_CONTROL_FLOW_FLATTENING_H

#include "llvm/IR/PassManager.h"
#include <random>

namespace obf {

class ControlFlowFlatteningPass
    : public llvm::PassInfoMixin<ControlFlowFlatteningPass> {
public:
    explicit ControlFlowFlatteningPass(double splitProb = 1.0,
                                        unsigned seed = 0);

    llvm::PreservedAnalyses run(llvm::Function &F,
                                 llvm::FunctionAnalysisManager &AM);

    static bool isRequired() { return true; }

private:
    double SplitProbability;
    std::mt19937 RNG;

    bool flattenFunction(llvm::Function &F);
    void fixStack(llvm::Function &F);
};

} // namespace obf

#endif // OBF_LLVM_CONTROL_FLOW_FLATTENING_H
