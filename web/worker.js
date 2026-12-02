// Compile worker: runs the whole pipeline off the main thread.
//
// bfc, compiled to WebAssembly, turns bf into LLVM IR and into the
// control-flow graph as Graphviz dot; highlight.js themes the dot (a port of
// scripts/highlight.py); and the Graphviz wasm lays it out as SVG. Layout
// runs here so it never blocks typing. app.js sends at most one request at a
// time and replaces this worker if a request is slow, so nothing here queues.
//
// app.js loads this file as worker.js?v=<bundle hash>. The same version goes
// on every URL loaded from here, bfc.wasm included, so a deploy changes all of
// them together.
const VERSION = new URL(self.location.href).searchParams.get("v") || "";
const versioned = (path) =>
  VERSION ? `${path}?v=${encodeURIComponent(VERSION)}` : path;

// Graphviz layout time grows much faster than the graph. Measured with
// unoptimised programs: 98 blocks took 1.5 s, 142 blocks 3.2 s and 212
// blocks 50 s. Above this many blocks the graph is not laid out.
const MAX_CFG_NODES = 100;

// A dot-cfg node line: `\tNode0x5581d3a8 [shape=record,...`.
const NODE_LINE = /^\s*Node0x[0-9a-fA-F]+ \[/gm;

async function init() {
  const [{ default: createModule }, { Graphviz }, { highlightDot }] =
    await Promise.all([
      import(versioned("./wasm/bfc.mjs")),
      import(versioned("./vendor/hpcc-graphviz-1.26.0.js")),
      import(versioned("./highlight.js")),
    ]);
  const [mod, graphviz] = await Promise.all([
    createModule({
      locateFile: (path) => new URL(versioned(path), new URL("./wasm/", self.location.href)).href,
    }),
    Graphviz.load(),
  ]);
  return { mod, graphviz, highlightDot };
}

// Load as soon as the worker starts. A failed load is reported once; app.js
// then discards this worker and starts another on the next edit.
const ready = init();
ready.then(
  () => self.postMessage({ type: "ready" }),
  (err) => self.postMessage({ type: "fatal", error: String((err && err.message) || err) }),
);

// bf_compile_ir_and_cfg_dot returns the IR and the dot back to back in one
// allocation, each NUL-terminated.
function compile(mod, code, optimise) {
  // The graph always includes each block's instructions, and labels blocks
  // with their source spans only when optimisation is off: simplifycfg merges
  // and renames blocks, so the spans would be wrong when optimised.
  const opt = optimise ? 1 : 0;
  const ptr = mod.ccall(
    "bf_compile_ir_and_cfg_dot", "number",
    ["string", "number", "number", "number"], [code, opt, 1 - opt, 1]);
  try {
    const ir = mod.UTF8ToString(ptr);
    const dot = mod.UTF8ToString(ptr + mod.lengthBytesUTF8(ir) + 1);
    return { ir, dot };
  } finally {
    mod.ccall("bf_free", null, ["number"], [ptr]);
  }
}

self.onmessage = async (e) => {
  const { id, code, optimise } = e.data;
  let lib;
  try {
    lib = await ready;
  } catch (_) {
    return; // already reported as fatal
  }
  let ir, dot;
  try {
    ({ ir, dot } = compile(lib.mod, code, optimise));
  } catch (err) {
    // An Emscripten abort leaves the runtime unusable; ask for a new worker.
    self.postMessage({ id, error: String((err && err.message) || err), restart: true });
    return;
  }
  const nodes = (dot.match(NODE_LINE) || []).length;
  if (nodes > MAX_CFG_NODES) {
    self.postMessage({ id, ir, svg: null, nodes, limit: MAX_CFG_NODES, optimise });
    return;
  }
  try {
    const svg = lib.graphviz.dot(lib.highlightDot(dot, "dark"));
    self.postMessage({ id, ir, svg, nodes, optimise });
  } catch (err) {
    self.postMessage({ id, error: String((err && err.message) || err) });
  }
};
