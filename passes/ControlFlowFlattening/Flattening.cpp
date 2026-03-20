// ═══════════════════════════════════════════════════════════════
// Flattening.cpp — Control Flow Flattening Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Convert function CFG to flat switch-dispatch structure
// Algorithm:
//   1. Demote all PHI nodes to stack allocas
//   2. Create a dispatch block with: while(1) { switch(state) }
//   3. Each original BB becomes a case label
//   4. Transitions between BBs set the state variable
//   5. Result: decompilers see only a giant switch, not structure
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "Flattening.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/LowerSwitch.h"

#include <algorithm>
#include <random>

using namespace llvm;

namespace obf {

ControlFlowFlatteningPass::ControlFlowFlatteningPass(double splitProb,
                                                       unsigned seed)
    : SplitProbability(splitProb) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses ControlFlowFlatteningPass::run(
    Function &F, FunctionAnalysisManager &AM) {
    if (F.isDeclaration() || F.size() <= 1) {
        return PreservedAnalyses::all();
    }

    auto &RC = ReportCollector::getInstance();
    int bbsBefore = static_cast<int>(F.size());

    bool changed = flattenFunction(F);

    if (changed) {
        int bbsAfter = static_cast<int>(F.size());
        RC.increment("cff.functions_flattened");
        RC.increment("cff.bbs_converted_to_states", bbsBefore);
        RC.setNested("cff.per_function", F.getName().str(), bbsBefore);
        return PreservedAnalyses::none();
    }

    return PreservedAnalyses::all();
}

// ═══════════════════════════════════════════════════════════════
// Demote PHI nodes and allocas to enable flattening
// ═══════════════════════════════════════════════════════════════
void ControlFlowFlatteningPass::fixStack(Function &F) {
    // Demote PHI nodes to allocas
    std::vector<PHINode *> phiNodes;
    for (auto &BB : F) {
        for (auto &I : BB) {
            if (auto *phi = dyn_cast<PHINode>(&I)) {
                phiNodes.push_back(phi);
            }
        }
    }

    for (auto *phi : phiNodes) {
        DemotePHIToStack(phi, F.begin()->getTerminator());
    }

    // Demote registers that are used across basic blocks
    std::vector<Instruction *> toDemote;
    for (auto &BB : F) {
        for (auto &I : BB) {
            if (I.isUsedOutsideOfBlock(&BB) && !isa<AllocaInst>(&I)) {
                toDemote.push_back(&I);
            }
        }
    }

    for (auto *I : toDemote) {
        DemoteRegToStack(*I, false, F.begin()->getTerminator());
    }
}

bool ControlFlowFlatteningPass::flattenFunction(Function &F) {
    // Step 1: Fix PHI nodes and cross-BB register uses
    fixStack(F);

    // Step 2: Collect all basic blocks except entry
    BasicBlock *entryBB = &F.getEntryBlock();
    std::vector<BasicBlock *> origBlocks;
    for (auto &BB : F) {
        if (&BB != entryBB) {
            origBlocks.push_back(&BB);
        }
    }

    if (origBlocks.empty()) return false;

    // Step 3: If entry has a conditional branch, split it
    if (entryBB->getTerminator()->getNumSuccessors() > 1) {
        BasicBlock *newEntry = entryBB->splitBasicBlock(
            entryBB->getTerminator(), "entry.split");
        origBlocks.insert(origBlocks.begin(), newEntry);
    }

    // Remove entry's terminator (we'll replace it)
    entryBB->getTerminator()->eraseFromParent();

    auto &Ctx = F.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Step 4: Create state variable alloca in entry block
    IRBuilder<> EntryBuilder(entryBB);
    AllocaInst *stateVar = EntryBuilder.CreateAlloca(
        i32Ty, nullptr, "cff.state");

    // Assign random state IDs to each block
    std::vector<int> stateIDs;
    std::uniform_int_distribution<int> dist(100, 999999);
    for (size_t i = 0; i < origBlocks.size(); i++) {
        int id;
        do {
            id = dist(RNG);
        } while (std::find(stateIDs.begin(), stateIDs.end(), id) !=
                 stateIDs.end());
        stateIDs.push_back(id);
    }

    // Set initial state to first block's ID
    EntryBuilder.CreateStore(
        ConstantInt::get(i32Ty, stateIDs[0]), stateVar);

    // Step 5: Create dispatcher structure
    //   loopEntry: while(true)
    //   switchBB:    switch(state) { case ...: }
    //   defaultBB:   unreachable / break
    BasicBlock *loopEntry = BasicBlock::Create(
        Ctx, "cff.loop", &F, origBlocks[0]);
    BasicBlock *switchBB = BasicBlock::Create(
        Ctx, "cff.switch", &F, origBlocks[0]);
    BasicBlock *defaultBB = BasicBlock::Create(
        Ctx, "cff.default", &F, origBlocks[0]);

    // Entry → loopEntry
    EntryBuilder.CreateBr(loopEntry);

    // loopEntry → switchBB
    IRBuilder<> LoopBuilder(loopEntry);
    Value *loadState = LoopBuilder.CreateLoad(
        i32Ty, stateVar, "cff.load");
    LoopBuilder.CreateBr(switchBB);

    // switchBB: switch(state)
    IRBuilder<> SwitchBuilder(switchBB);
    loadState = SwitchBuilder.CreateLoad(i32Ty, stateVar, "cff.sval");
    SwitchInst *switchInst = SwitchBuilder.CreateSwitch(
        loadState, defaultBB,
        static_cast<unsigned>(origBlocks.size()));

    // defaultBB → loopEntry (infinite loop fallback)
    IRBuilder<> DefaultBuilder(defaultBB);
    DefaultBuilder.CreateBr(loopEntry);

    // Step 6: Wire each original block into the switch
    for (size_t i = 0; i < origBlocks.size(); i++) {
        BasicBlock *BB = origBlocks[i];
        ConstantInt *caseVal = ConstantInt::get(i32Ty, stateIDs[i]);
        switchInst->addCase(caseVal, BB);

        // Replace BB's terminator: instead of branching to the next
        // BB directly, set state variable and jump to loopEntry
        Instruction *term = BB->getTerminator();
        if (!term) continue;

        if (auto *br = dyn_cast<BranchInst>(term)) {
            if (br->isUnconditional()) {
                // Find the target's state ID
                BasicBlock *target = br->getSuccessor(0);
                int targetState = stateIDs[0]; // default
                for (size_t j = 0; j < origBlocks.size(); j++) {
                    if (origBlocks[j] == target) {
                        targetState = stateIDs[j];
                        break;
                    }
                }

                IRBuilder<> BBBuilder(br);
                BBBuilder.CreateStore(
                    ConstantInt::get(i32Ty, targetState), stateVar);
                BBBuilder.CreateBr(loopEntry);
                br->eraseFromParent();
            } else {
                // Conditional branch: if (cond) goto A else goto B
                BasicBlock *trueTarget = br->getSuccessor(0);
                BasicBlock *falseTarget = br->getSuccessor(1);
                Value *cond = br->getCondition();

                int trueState = stateIDs[0], falseState = stateIDs[0];
                for (size_t j = 0; j < origBlocks.size(); j++) {
                    if (origBlocks[j] == trueTarget)
                        trueState = stateIDs[j];
                    if (origBlocks[j] == falseTarget)
                        falseState = stateIDs[j];
                }

                IRBuilder<> BBBuilder(br);
                Value *selState = BBBuilder.CreateSelect(
                    cond,
                    ConstantInt::get(i32Ty, trueState),
                    ConstantInt::get(i32Ty, falseState),
                    "cff.sel");
                BBBuilder.CreateStore(selState, stateVar);
                BBBuilder.CreateBr(loopEntry);
                br->eraseFromParent();
            }
        } else if (auto *ret = dyn_cast<ReturnInst>(term)) {
            // Return instructions stay as-is
            (void)ret;
        } else if (auto *sw = dyn_cast<SwitchInst>(term)) {
            // Handle switch instructions similarly
            IRBuilder<> BBBuilder(sw);
            Value *swCond = sw->getCondition();

            // Replace with cascading selects
            Value *newState = ConstantInt::get(
                i32Ty, stateIDs[0]); // default
            BasicBlock *defaultDest = sw->getDefaultDest();
            for (size_t j = 0; j < origBlocks.size(); j++) {
                if (origBlocks[j] == defaultDest) {
                    newState = ConstantInt::get(i32Ty, stateIDs[j]);
                    break;
                }
            }

            for (auto &Case : sw->cases()) {
                BasicBlock *caseDest = Case.getCaseSuccessor();
                int caseState = stateIDs[0];
                for (size_t j = 0; j < origBlocks.size(); j++) {
                    if (origBlocks[j] == caseDest) {
                        caseState = stateIDs[j];
                        break;
                    }
                }

                Value *cmp = BBBuilder.CreateICmpEQ(
                    swCond, Case.getCaseValue(), "cff.swcmp");
                newState = BBBuilder.CreateSelect(
                    cmp, ConstantInt::get(i32Ty, caseState),
                    newState, "cff.swsel");
            }

            BBBuilder.CreateStore(newState, stateVar);
            BBBuilder.CreateBr(loopEntry);
            sw->eraseFromParent();
        }
    }

    return true;
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "ControlFlowFlattening",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, FunctionPassManager &FPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "cff") {
                        FPM.addPass(
                            obf::ControlFlowFlatteningPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
