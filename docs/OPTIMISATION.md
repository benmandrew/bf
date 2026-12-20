# Optimisation

`bfc` emits LLVM *intermediate representation* (IR) and optimises it in-process
before printing, unless `-U` turns that off. The generated code is deliberately
shaped so the optimiser can do its job: the frontend states facts about the
program that LLVM cannot otherwise recover. This document records those choices
and why each one matters.

## Why the frontend has to help

The documented workflow compiles the emitted IR with `clang main.ll -o main`,
which runs at `-O0`. Whatever `bfc` does not fold, nothing downstream folds
either. Piping the output through `opt -O3` does not rescue a weak frontend
because the missing facts — that a pointer never wraps, that an access stays in
bounds, that a call never touches the tape — are unrecoverable once the IR omits
them. The frontend is the only place they can be asserted.

So `bfc` runs the full `default<O2>` pipeline, the same one `clang -O2` uses,
rather than a hand-picked handful of passes. This brings *dead-store
elimination* (DSE), *loop-invariant code motion* (LICM), induction-variable
simplification, and *loop-idiom recognition* to bear.

`src/optimise.cpp` builds that pipeline with
`PassBuilder::buildPerModuleDefaultPipeline`, not by handing the string
`"default<O2>"` to `LLVMRunPasses`. Parsing a pipeline string goes through the
pass registry, which names every pass in LLVM, so the linker keeps them all.
The direct call keeps only the passes O2 runs. The IR is byte-identical, and
the WebAssembly build shrinks from 14.7 MB to 10.7 MB.

## The hints

**A sign-extension-free pointer.** The data pointer is an `i64` index, and every
tape access is an `inbounds getelementptr`. An `i32` index forced a `sext` to
`i64` on every access, which defeated induction-variable widening and pinned the
address computation inside the loop. With an `i64` index, a moving pointer
becomes a clean pointer recurrence that the loop passes can analyse.

**Pure I/O with respect to the tape.** `putchar` and `getchar` are declared
`memory(inaccessiblemem: readwrite)`. An undeclared external function must be
assumed to read and write `@data`, which forces a reload of the current cell
after every I/O call. The attribute tells LLVM the calls touch only state the
module cannot see — the standard streams — so cell values survive in registers
across them.

**A private tape.** The `@data` global has private linkage. While it is
externally visible, whole-module passes cannot reason about it as a unit. Once
private, *global optimisation* may rewrite it — for a program that touches a
handful of cells, the 65536-byte array shrinks to just those cells.

**A bounded input.** The `getchar` result carries `!range !{i32 -1, i32 256}`.
The wrapped range covers end-of-file (`-1`) and every byte value `0..255`, which
lets LLVM fold the truncation and any comparison that follows an input.

**Reused output.** Repeated `.` (for example `...`) loads and zero-extends the
current cell once and feeds the value to every `putchar` call, since the cell
cannot change between writes.

## Worked examples

A move that cannot leave the tape loses its bounds check. The program `>>>+.`
starts with one, and the optimiser can see that cell 3 is on the tape:

```bash
$ printf '>>>+.' | bfc -U | grep icmp
  %2 = icmp ult i64 %1, 65536
$ printf '>>>+.' | bfc | grep -c icmp
0
```

A pointer scan such as `[>]` has no fixed end, so its loop keeps the check.

The tape collapses to its footprint. The program `+.+.` uses one cell:

```bash
$ printf '+.+.' | bfc | grep 'global'
@data.0 = internal unnamed_addr global i8 0, align 1
```

The 65536-byte global has become a single `i8`, and the cell is no longer
reloaded between the two `putchar` calls.

## What the graph shows

`bfc --emit-cfg-dot` draws the module's *control flow graph* (CFG), which
`scripts/cfg.sh` renders, and the graph makes the effect of these passes visible
block by block. Optimisation is on by default. Every pointer move carries a
bounds check against the ends of the tape, so an unoptimised graph is mostly
check blocks — `fib.b` graphs as 18 of them rather than 4, and `helloworld.b` as
18 rather than 1. The pipeline folds away the ones it can prove redundant.

`-U` turns optimisation off and switches `--label-blocks` on, which is the
pairing worth having. `--label-blocks` appends the span of bf source each block
covers, and `simplifycfg` merges and renames blocks, degrading those labels until
the graph no longer mirrors the source. The trade is a graph that maps onto the
program against one small enough to read at a glance.

Loops that `optimise_program()` rewrites into `CMD_CLEAR` or `CMD_MULTIPLY` lower
to straight-line code and so contribute no blocks. They appear inside a label as
`[-]` and `[mul]` respectively. This rewriting is unconditional, which is why
`helloworld.b` graphs as a single block.

## The bounds check

The data pointer stays within `[0, 65536)`, because `bfc` checks every pointer
move. A move outside the tape branches to a shared block that returns 1, the exit
status `bfi` gives for the same program. One unsigned comparison covers both
ends, since a move left past zero wraps to a value near 2^64.

The tape accesses rely on this check. `inbounds` is sound because the pointer is
stored only once its new value is known to be in range. The moves themselves are
plain `add` and `sub` with no `nsw`/`nuw`, since the check reads their result and
so overflow must give a defined value.

Cell updates (`+`, `-`) are also wrapping `i8` operations with no `nsw`/`nuw`,
because bf cells wrap modulo 256 by definition.
