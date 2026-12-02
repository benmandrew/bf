#ifndef OPTIMISE_H
#define OPTIMISE_H

#include <llvm-c/Core.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Run LLVM's `default<O2>` module pipeline over the module in place.
/// @param module LLVM module created by `generate`.
void optimise_module(LLVMModuleRef module);

#ifdef __cplusplus
}
#endif

#endif
