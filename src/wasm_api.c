#include "wasm_api.h"

#include <stdlib.h>
#include <string.h>

#include <llvm-c/Core.h>

#include "cfg_dot.h"
#include "ir.h"
#include "llvm.h"
#include "read.h"

/// Clean, parse, and optimise raw source into a program ready to codegen.
/// The caller owns the returned program and must free its `cmds`.
static struct program source_to_program(const char *source) {
        char *buf = strdup(source);
        clean_whitespace(buf);
        struct program parsed = string_to_program(buf);
        free(buf);
        optimise_program(&parsed);
        return parsed;
}

char *bf_compile_ir(const char *source, bool optimise, bool label_blocks) {
        struct program parsed = source_to_program(source);
        LLVMModuleRef module = generate(&parsed, optimise, label_blocks);
        // LLVMPrintModuleToString returns memory owned by LLVM; copy it into
        // a plain malloc'd buffer so bf_free (which calls free) is correct.
        char *ir = LLVMPrintModuleToString(module);
        char *out = strdup(ir);
        LLVMDisposeMessage(ir);
        dispose_module(module);
        free(parsed.cmds);
        return out;
}

char *bf_compile_cfg_dot(const char *source, bool optimise, bool label_blocks,
                         bool include_instructions) {
        struct program parsed = source_to_program(source);
        LLVMModuleRef module = generate(&parsed, optimise, label_blocks);
        char *dot = emit_cfg_dot(module, include_instructions);
        dispose_module(module);
        free(parsed.cmds);
        return dot;
}

char *bf_compile_ir_and_cfg_dot(const char *source, bool optimise,
                                bool label_cfg_blocks,
                                bool include_instructions) {
        struct program parsed = source_to_program(source);
        LLVMModuleRef module = generate(&parsed, optimise, false);
        char *ir = LLVMPrintModuleToString(module);
        // Labelled blocks change the IR's block names and the IR half is
        // never labelled, so a labelled graph needs a module of its own. The
        // web demo labels only unoptimised graphs, where generating twice is
        // cheap; an optimised module, the slow case, is built once.
        if (label_cfg_blocks) {
                dispose_module(module);
                module = generate(&parsed, optimise, true);
        }
        char *dot = emit_cfg_dot(module, include_instructions);
        size_t ir_len = strlen(ir);
        size_t dot_len = strlen(dot);
        char *out = malloc(ir_len + 1 + dot_len + 1);
        memcpy(out, ir, ir_len + 1);
        memcpy(out + ir_len + 1, dot, dot_len + 1);
        LLVMDisposeMessage(ir);
        free(dot);
        dispose_module(module);
        free(parsed.cmds);
        return out;
}

void bf_free(char *ptr) { free(ptr); }
