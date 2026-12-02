#include "optimise.h"

#include <optional>

#include <llvm/IR/Module.h>
#include <llvm/Passes/PassBuilder.h>

// The same pipeline as LLVMRunPasses(module, "default<O2>", ...), built by
// calling the pipeline builder directly instead of parsing the string.
//
// Parsing a pipeline string goes through PassBuilder's registry, which names
// every pass LLVM has, so the linker keeps all of them. Calling
// buildPerModuleDefaultPipeline links only the passes O2 uses. In the
// WebAssembly build that takes bfc.wasm from 14.7 MB to 10.7 MB, with
// byte-identical IR for every test program.
//
// The two vectorisation options are what the "default<O2>" alias sets
// (setupOptionsForPipelineAlias in PassBuilder.cpp). LLVMRunPasses also
// registers StandardInstrumentations; those only add printing, bisection and
// optnone skipping, none of which bfc uses, so they are left out.
extern "C" void optimise_module(LLVMModuleRef module) {
        llvm::Module *m = llvm::unwrap(module);

        llvm::PipelineTuningOptions pto;
        pto.LoopVectorization = true;
        pto.SLPVectorization = true;
        llvm::PassBuilder pb(nullptr, pto, std::nullopt);

        llvm::LoopAnalysisManager lam;
        llvm::FunctionAnalysisManager fam;
        llvm::CGSCCAnalysisManager cgam;
        llvm::ModuleAnalysisManager mam;
        pb.registerLoopAnalyses(lam);
        pb.registerFunctionAnalyses(fam);
        pb.registerCGSCCAnalyses(cgam);
        pb.registerModuleAnalyses(mam);
        pb.crossRegisterProxies(lam, fam, cgam, mam);

        llvm::ModulePassManager mpm =
            pb.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);
        mpm.run(*m, mam);
}
