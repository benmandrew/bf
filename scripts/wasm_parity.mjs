// Verify the WebAssembly build of bfc produces the same output as the native
// binary. For every test/res/*.b program it compares the exported entry
// points -- bf_compile_ir, bf_compile_cfg_dot and the combined
// bf_compile_ir_and_cfg_dot -- against the native bfc, which is the oracle. This is what pins the wasm build to the same LLVM the
// Nix devShell uses: if they ever diverge, this fails.
//
// Usage: node wasm_parity.mjs <native-bfc> <test-res-dir> <bfc.mjs>
import { readFileSync, readdirSync } from "node:fs";
import { execFileSync } from "node:child_process";

const [nativeBfc, resDir, modulePath] = process.argv.slice(2);
if (!nativeBfc || !resDir || !modulePath) {
  console.error("usage: node wasm_parity.mjs <native-bfc> <test-res-dir> <bfc.mjs>");
  process.exit(2);
}

const createModule = (await import(modulePath)).default;
const M = await createModule();
const wasmIr = (src, optimise) =>
  M.ccall("bf_compile_ir", "string", ["string", "number", "number"],
    [src, optimise, 0]);
const wasmCfg = (src, optimise) =>
  M.ccall("bf_compile_cfg_dot", "string",
    ["string", "number", "number", "number"], [src, optimise, 1, 0]);
// bf_compile_ir_and_cfg_dot returns the IR and the dot back to back in one
// allocation, each NUL-terminated; this is how web/worker.js reads it.
const wasmBoth = (src, optimise) => {
  const ptr = M.ccall("bf_compile_ir_and_cfg_dot", "number",
    ["string", "number", "number", "number"], [src, optimise, 1, 0]);
  const ir = M.UTF8ToString(ptr);
  const dot = M.UTF8ToString(ptr + M.lengthBytesUTF8(ir) + 1);
  M.ccall("bf_free", null, ["number"], [ptr]);
  return { ir, dot };
};
const nativeRun = (src, args = []) =>
  execFileSync(nativeBfc, args, { input: src }).toString();

// The optimisation pipeline runs by default and -U turns it off, so the wasm
// flag and the native flag are opposites. Both settings are checked: the two
// pipelines diverging in only one of them is exactly the kind of drift this
// gate exists to catch.
const MODES = [
  { name: "-U", optimise: 0, args: ["--unoptimised"] },
  { name: "-O", optimise: 1, args: [] },
];

// CFG dot node names embed heap addresses, which differ between two processes;
// normalise them before comparing so only the graph structure is checked.
const normalise = (s) => s.replace(/0x[0-9a-fA-F]+/g, "0xNODE");

let pass = 0;
let fail = 0;
for (const file of readdirSync(resDir).filter((f) => f.endsWith(".b")).sort()) {
  const src = readFileSync(`${resDir}/${file}`, "utf8");
  for (const mode of MODES) {
    const nativeIr = nativeRun(src, mode.args);
    const nativeCfg = normalise(
      nativeRun(src, [...mode.args, "--emit-cfg-dot", "--label-blocks"]));
    const both = wasmBoth(src, mode.optimise);
    const irOk = nativeIr === wasmIr(src, mode.optimise);
    const cfgOk = nativeCfg === normalise(wasmCfg(src, mode.optimise));
    const bothOk = nativeIr === both.ir && nativeCfg === normalise(both.dot);
    if (irOk && cfgOk && bothOk) {
      pass++;
    } else {
      fail++;
      const s = (ok) => (ok ? "ok" : "DIFF");
      console.log(
        `DIFF ${file} ${mode.name}: ir=${s(irOk)} cfg=${s(cfgOk)} both=${s(bothOk)}`);
    }
  }
}
console.log(`\nwasm parity: ${pass} pass, ${fail} fail`);
process.exit(fail ? 1 : 0);
