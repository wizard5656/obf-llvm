// ═══════════════════════════════════════════════════════════════
// BogusControlFlow.cpp — Bogus Control Flow Pass (Implementation)
// ═══════════════════════════════════════════════════════════════
// Purpose: Insert fake conditional branches that confuse static
//          analysis by using opaque predicates — expressions that
//          ALWAYS evaluate to true/false but appear complex
// Algorithm:
//   1. For each basic block (with probability P):
//      a. Clone the block to create a "bogus" copy
//      b. Create an opaque predicate (e.g., x²≥0, always true)
//      c. Insert conditional branch: if (opaque) goto original
//         else goto bogus (never taken)
//   2. The bogus block contains junk instructions and jumps back
// LLVM API Version: 16+ (New Pass Manager)
// ═══════════════════════════════════════════════════════════════

#include "BogusControlFlow.h"
#include "ReportCollector.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/Cloning.h"

#include <random>

using namespace llvm;

namespace obf {

BogusControlFlowPass::BogusControlFlowPass(double prob, int loops,
                                             unsigned seed)
    : InsertProbability(prob), LoopCount(loops) {
    if (seed == 0) {
        std::random_device rd;
        RNG.seed(rd());
    } else {
        RNG.seed(seed);
    }
}

PreservedAnalyses BogusControlFlowPass::run(
    Function &F, FunctionAnalysisManager &AM) {
    if (F.isDeclaration() || F.size() < 2) {
        return PreservedAnalyses::all();
    }

    auto &RC = ReportCollector::getInstance();
    int bogusInserted = 0;
    int predicatesUsed = 0;

    // Apply BCF multiple times (LoopCount rounds)
    for (int round = 0; round < LoopCount; round++) {
        // Collect BBs first (iterator invalidation prevention)
        std::vector<BasicBlock *> blocks;
        for (auto &BB : F) {
            blocks.push_back(&BB);
        }

        std::uniform_real_distribution<double> dist(0.0, 1.0);
        for (auto *BB : blocks) {
            if (BB->isEHPad()) continue;
            if (BB->getTerminator()->getNumSuccessors() == 0) continue;
            if (dist(RNG) > InsertProbability) continue;

            insertBogusFlow(*BB, F);
            bogusInserted++;
            predicatesUsed++;
        }
    }

    RC.increment("bcf.bogus_branches_inserted", bogusInserted);
    RC.increment("bcf.opaque_predicates_used", predicatesUsed);
    RC.increment("bcf.basic_blocks_after",
                 static_cast<int64_t>(F.size()));

    return (bogusInserted > 0) ? PreservedAnalyses::none()
                               : PreservedAnalyses::all();
}

void BogusControlFlowPass::insertBogusFlow(BasicBlock &BB,
                                             Function &F) {
    // Split the block at a random point
    auto splitIt = BB.begin();
    int numInst = static_cast<int>(BB.size());
    if (numInst <= 1) return;

    std::uniform_int_distribution<int> dist(1, numInst - 1);
    std::advance(splitIt, dist(RNG));

    // If the split point is at a PHI or the terminator, skip
    if (isa<PHINode>(&*splitIt) || splitIt == BB.end()) return;

    BasicBlock *tailBB = BB.splitBasicBlock(splitIt, "bcf.tail");

    // Create bogus block with junk instructions
    BasicBlock *bogusBB = createBogusBlock(F, *tailBB);

    // Remove the unconditional branch that splitBasicBlock created
    BB.getTerminator()->eraseFromParent();

    // Insert opaque predicate conditional branch
    IRBuilder<> Builder(&BB);
    std::uniform_int_distribution<int> predDist(0, 4);
    Value *predicate = createOpaquePredicate(Builder, F, predDist(RNG));

    // opaque predicate is always true → real path always taken
    Builder.CreateCondBr(predicate, tailBB, bogusBB);
}

// ═══════════════════════════════════════════════════════════════
// Opaque Predicates — Always TRUE but look dynamic
// Type 0: x*x >= 0           (always true for integers)
// Type 1: (x*(x+1)) % 2 == 0 (product of consecutive ints is even)
// Type 2: (x^2 + x) % 2 == 0 (same as above, different form)
// Type 3: 7*y*y - 1 != x*x   (Euler's theorem, always true for ints)
// Type 4: (x|1) != 0          (always true, bit 0 is set)
// ═══════════════════════════════════════════════════════════════
Value *BogusControlFlowPass::createOpaquePredicate(
    IRBuilder<> &Builder, Function &F, int type) {
    auto &Ctx = F.getContext();
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Use a global variable as the opaque input
    // (prevents compiler from constant-folding the predicate)
    auto *M = F.getParent();
    auto *opaqueGV = new GlobalVariable(
        *M, i32Ty, false, GlobalValue::PrivateLinkage,
        ConstantInt::get(i32Ty, 0), "bcf.opaque_var");

    Value *x = Builder.CreateLoad(i32Ty, opaqueGV, "bcf.x");

    auto &RC = ReportCollector::getInstance();

    switch (type) {
    case 0: {
        // x*x >= 0 (always TRUE)
        Value *sq = Builder.CreateMul(x, x, "bcf.sq");
        RC.increment("bcf.pred_type.x_sq_geq_0");
        return Builder.CreateICmpSGE(
            sq, ConstantInt::get(i32Ty, 0), "bcf.pred");
    }
    case 1: {
        // (x * (x + 1)) % 2 == 0 (always TRUE)
        Value *xp1 = Builder.CreateAdd(
            x, ConstantInt::get(i32Ty, 1), "bcf.xp1");
        Value *prod = Builder.CreateMul(x, xp1, "bcf.prod");
        Value *mod = Builder.CreateSRem(
            prod, ConstantInt::get(i32Ty, 2), "bcf.mod");
        RC.increment("bcf.pred_type.consecutive_product_even");
        return Builder.CreateICmpEQ(
            mod, ConstantInt::get(i32Ty, 0), "bcf.pred");
    }
    case 2: {
        // (x^2 + x) % 2 == 0 (always TRUE)
        Value *sq = Builder.CreateMul(x, x, "bcf.sq");
        Value *sum = Builder.CreateAdd(sq, x, "bcf.sum");
        Value *mod = Builder.CreateSRem(
            sum, ConstantInt::get(i32Ty, 2), "bcf.mod");
        RC.increment("bcf.pred_type.sq_plus_x_even");
        return Builder.CreateICmpEQ(
            mod, ConstantInt::get(i32Ty, 0), "bcf.pred");
    }
    case 3: {
        // 7*y*y - 1 != x*x (always TRUE for integers)
        Value *y = Builder.CreateLoad(i32Ty, opaqueGV, "bcf.y");
        Value *ysq = Builder.CreateMul(y, y, "bcf.ysq");
        Value *sevYsq = Builder.CreateMul(
            ConstantInt::get(i32Ty, 7), ysq, "bcf.7ysq");
        Value *lhs = Builder.CreateSub(
            sevYsq, ConstantInt::get(i32Ty, 1), "bcf.lhs");
        Value *xsq = Builder.CreateMul(x, x, "bcf.xsq");
        RC.increment("bcf.pred_type.euler_7ysq");
        return Builder.CreateICmpNE(lhs, xsq, "bcf.pred");
    }
    case 4:
    default: {
        // (x | 1) != 0 (always TRUE)
        Value *orVal = Builder.CreateOr(
            x, ConstantInt::get(i32Ty, 1), "bcf.or1");
        RC.increment("bcf.pred_type.or_one_nonzero");
        return Builder.CreateICmpNE(
            orVal, ConstantInt::get(i32Ty, 0), "bcf.pred");
    }
    }
}

// Create a bogus basic block with junk instructions that
// looks valid but is never actually executed
BasicBlock *BogusControlFlowPass::createBogusBlock(
    Function &F, BasicBlock &original) {
    auto &Ctx = F.getContext();
    BasicBlock *bogus = BasicBlock::Create(
        Ctx, "bcf.bogus", &F);

    IRBuilder<> Builder(bogus);
    auto *i32Ty = Type::getInt32Ty(Ctx);

    // Insert junk arithmetic
    std::uniform_int_distribution<int> dist(3, 8);
    int numJunk = dist(RNG);

    Value *acc = ConstantInt::get(i32Ty, 42);
    for (int i = 0; i < numJunk; i++) {
        std::uniform_int_distribution<int> opDist(0, 4);
        Value *rhs = ConstantInt::get(i32Ty, dist(RNG));
        switch (opDist(RNG)) {
        case 0: acc = Builder.CreateAdd(acc, rhs, "jnk.add"); break;
        case 1: acc = Builder.CreateSub(acc, rhs, "jnk.sub"); break;
        case 2: acc = Builder.CreateMul(acc, rhs, "jnk.mul"); break;
        case 3: acc = Builder.CreateXor(acc, rhs, "jnk.xor"); break;
        case 4: acc = Builder.CreateOr(acc, rhs, "jnk.or");   break;
        }
    }

    RC_BOGUS_JUNK:
    // Jump to the real block (this block is never reached anyway)
    Builder.CreateBr(&original);

    ReportCollector::getInstance().increment(
        "bcf.junk_instructions_inserted", numJunk);

    return bogus;
}

} // namespace obf

// ═══════════════════════════════════════════════════════════════
// Pass Plugin Registration
// ═══════════════════════════════════════════════════════════════
extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION,
        "BogusControlFlow",
        LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, FunctionPassManager &FPM,
                   ArrayRef<PassBuilder::PipelineElement>) {
                    if (Name == "bcf") {
                        FPM.addPass(obf::BogusControlFlowPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
