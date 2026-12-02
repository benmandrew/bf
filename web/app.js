(function () {
  "use strict";

  const $ = (id) => document.getElementById(id);
  const bfEditor = $("bfEditor");
  const irView = $("irView");
  const cfgView = $("cfgView");
  const btnDownload = $("btnDownload");
  const optimiseEl = $("optimise");
  const exampleEl = $("example");
  const cfgWarnEl = $("cfgWarn");
  const statusEl = $("status");
  const cfgStatusEl = $("cfgStatus");
  const srcStatusEl = $("srcStatus");

  // The site target stamps a hash of the bundle into index.html as each
  // asset's ?v= query. Pass it on to everything fetched from here, so a deploy
  // changes every URL at once and a browser never pairs a cached bfc.mjs with
  // a new bfc.wasm. Unstaged (served straight from web/) it is the literal
  // placeholder, which is harmless.
  const VERSION =
    new URL(document.currentScript.src).searchParams.get("v") || "";
  const versioned = (path) =>
    VERSION ? `${path}?v=${encodeURIComponent(VERSION)}` : path;

  // Prism's LLVM grammar predates opaque pointers. Add `ptr` to its types, as
  // highlight.js does for the graph, so both panes colour the IR alike.
  if (window.Prism && Prism.languages.llvm) {
    Prism.languages.llvm.type.pattern =
      /\b(?:double|float|fp128|half|i[1-9]\d*|label|metadata|ppc_fp128|ptr|token|void|x86_fp80|x86_mmx)\b/;
  }

  const setStatus = (msg) => { statusEl.textContent = msg; };
  const setCfgStatus = (msg) => { cfgStatusEl.textContent = msg; };

  // ---------------------------------------------------------------- input

  const MAX_COMMANDS = 10000;
  const COMMANDS = new Set(["+", "-", ">", "<", ".", ",", "[", "]"]);

  // bf treats every other character as a comment, and bfc strips them too,
  // so they are counted and dropped here rather than rejected. Loops are
  // checked here, with a position, so an unbalanced program never reaches
  // the compiler.
  function sanitiseInput(input) {
    let code = "";
    let ignored = 0;
    const open = [];
    let line = 1;
    let col = 1;
    for (const ch of input) {
      if (COMMANDS.has(ch)) {
        if (ch === "[") {
          open.push({ line, col });
        } else if (ch === "]" && !open.pop()) {
          return { error: `unmatched ] at line ${line}, column ${col}` };
        }
        code += ch;
      } else if (!/\s/.test(ch)) {
        ignored++;
      }
      if (ch === "\n") {
        line++;
        col = 1;
      } else {
        col++;
      }
    }
    if (open.length) {
      const p = open[open.length - 1];
      return { error: `unclosed [ at line ${p.line}, column ${p.col}` };
    }
    if (code.length > MAX_COMMANDS) {
      return {
        error: `${code.length} commands is over the limit of ${MAX_COMMANDS}`,
      };
    }
    return { code, ignored };
  }

  function describeSource({ code, ignored }) {
    const n = code.length;
    let s = `${n} command${n === 1 ? "" : "s"}`;
    if (ignored) {
      s += `, ${ignored} comment character${ignored === 1 ? "" : "s"} ignored`;
    }
    return s;
  }

  // Defence in depth for inlining the SVG: Graphviz emits none of these for a
  // dot-cfg graph and highlight.js HTML-escapes the labels, but strip active
  // content anyway.
  function sanitiseSVG(svg) {
    return svg
      .replace(/<script[\s\S]*?<\/script\s*>/gi, "")
      .replace(/<foreignObject[\s\S]*?<\/foreignObject\s*>/gi, "")
      .replace(/\son[a-z]+\s*=\s*("[^"]*"|'[^']*')/gi, "");
  }

  // --------------------------------------------------------------- worker
  //
  // One module worker runs bfc and Graphviz. Graphviz layout is synchronous,
  // so the worker cannot see a newer request until the current one is done,
  // and a large unoptimised graph takes seconds. Hence:
  //
  //   - at most one request is in flight; while it runs, newer requests
  //     replace each other in `pending`, so only the latest is ever sent;
  //   - if a request is waiting and the running one has taken longer than
  //     RESTART_AFTER_MS, the worker is discarded and a fresh one started,
  //     because its result would be thrown away anyway;
  //   - if the worker reports that bfc aborted, it is replaced, since an
  //     aborted Emscripten runtime fails every later call.

  // A restart costs about 90 ms (re-instantiating bfc.wasm and Graphviz from the
  // HTTP cache), well under a slow layout, so give way early.
  const RESTART_AFTER_MS = 250;

  let worker = null;
  let ready = false;
  let inFlight = null; // { msg, started }; started is null until ready
  let pending = null;
  let restartTimer = 0;
  let nextId = 0;
  let shownId = 0;
  let currentIr = "";

  function spawn() {
    ready = false;
    worker = new Worker(versioned("worker.js"), { type: "module" });
    worker.onmessage = onWorkerMessage;
    worker.onerror = (e) => {
      if (e.preventDefault) e.preventDefault();
      giveUp("the compiler failed to load" + (e.message ? `: ${e.message}` : ""));
    };
  }

  // The worker cannot start: show why and drop it. The next edit tries again.
  function giveUp(msg) {
    clearTimeout(restartTimer);
    if (worker) worker.terminate();
    worker = null;
    inFlight = null;
    pending = null;
    showError(`Error: ${msg.replace(/\.+$/, "")}. Edit the program to try again.`);
  }

  function restart() {
    clearTimeout(restartTimer);
    worker.terminate();
    inFlight = null;
    spawn();
    pump();
  }

  function pump() {
    if (inFlight || !pending) return;
    inFlight = { msg: pending, started: ready ? performance.now() : null };
    pending = null;
    worker.postMessage(inFlight.msg);
  }

  // Never restart a worker that is still loading: the first load downloads
  // the wasm, and restarting it would start the download again.
  function armRestart() {
    clearTimeout(restartTimer);
    if (!pending || !inFlight || inFlight.started === null) return;
    const waited = performance.now() - inFlight.started;
    restartTimer = setTimeout(restart, Math.max(0, RESTART_AFTER_MS - waited));
  }

  function request(msg) {
    if (!worker) spawn();
    pending = msg;
    pump();
    armRestart();
  }

  function onWorkerMessage(e) {
    const m = e.data;
    if (m.type === "ready") {
      ready = true;
      if (inFlight) inFlight.started = performance.now();
      armRestart();
      return;
    }
    if (m.type === "fatal") {
      giveUp(m.error);
      return;
    }
    clearTimeout(restartTimer);
    inFlight = null;
    if (m.restart) {
      worker.terminate();
      spawn();
    }
    if (m.id > shownId) {
      shownId = m.id;
      show(m);
    }
    pump();
    armRestart();
  }

  // ---------------------------------------------------------------- panes

  function showError(msg) {
    currentIr = "";
    btnDownload.disabled = true;
    irView.textContent = msg;
    cfgView.replaceChildren();
    panZoom.detach();
    setStatus(msg);
    setCfgStatus("Error");
  }

  function show(m) {
    if (m.error) {
      showError(`Compiler error: ${m.error}`);
      return;
    }
    currentIr = m.ir;
    btnDownload.disabled = false;
    irView.textContent = m.ir;
    if (window.Prism) Prism.highlightElement(irView);
    const lines = m.ir.split("\n").length;
    setStatus(`OK: ${lines} lines`);

    if (m.svg === null) {
      cfgView.replaceChildren();
      panZoom.detach();
      setCfgStatus(
        `Not drawn: ${m.nodes} blocks is over the limit of ${m.limit}` +
          (m.optimise ? "." : ". Turn on Optimise to shrink the graph."));
      return;
    }
    const clean = sanitiseSVG(m.svg);
    const i = clean.indexOf("<svg");
    cfgView.innerHTML = i >= 0 ? clean.slice(i) : clean;
    panZoom.attach(cfgView.querySelector("svg"));
    setCfgStatus(`OK: ${m.nodes} block${m.nodes === 1 ? "" : "s"}`);
  }

  function compile() {
    const checked = sanitiseInput(bfEditor.value);
    if (checked.error) {
      // Results still on their way are older than this; ignore them.
      shownId = ++nextId;
      pending = null;
      clearTimeout(restartTimer);
      srcStatusEl.textContent = `Invalid input: ${checked.error}`;
      showError(`Invalid input: ${checked.error}`);
      return;
    }
    srcStatusEl.textContent = describeSource(checked);
    if (!checked.code) {
      shownId = ++nextId;
      pending = null;
      clearTimeout(restartTimer);
      currentIr = "";
      btnDownload.disabled = true;
      irView.textContent = "";
      cfgView.replaceChildren();
      panZoom.detach();
      setStatus("No input");
      setCfgStatus("No input");
      return;
    }
    const optimise = optimiseEl.checked;
    cfgWarnEl.hidden = !optimise;
    const busy = ready ? "Compiling…" : "Loading compiler…";
    setStatus(busy);
    setCfgStatus(busy);
    request({ id: ++nextId, code: checked.code, optimise });
  }

  // ------------------------------------------------------------- pan/zoom
  //
  // Pan and zoom drive the SVG's viewBox. With preserveAspectRatio "meet" the
  // viewBox is scaled uniformly by s user units per pixel and centred, so a
  // pixel position maps to user space through `metrics`.

  const panZoom = (function () {
    let svg = null;
    let home = [0, 0, 100, 100];
    let x = 0, y = 0, w = 100, h = 100;

    const apply = () => {
      if (svg) svg.setAttribute("viewBox", `${x} ${y} ${w} ${h}`);
    };

    function metrics() {
      const r = cfgView.getBoundingClientRect();
      const s = Math.max(w / r.width, h / r.height);
      return {
        r,
        s,
        left: x + (w - r.width * s) / 2,
        top: y + (h - r.height * s) / 2,
      };
    }

    function attach(el) {
      svg = el;
      if (!svg) return;
      svg.setAttribute("width", "100%");
      svg.setAttribute("height", "100%");
      svg.setAttribute("preserveAspectRatio", "xMidYMid meet");
      let vb = (svg.getAttribute("viewBox") || "").split(/[\s,]+/).map(Number);
      if (vb.length !== 4 || vb.some(Number.isNaN)) {
        try {
          const b = svg.getBBox();
          vb = [b.x, b.y, b.width, b.height];
        } catch (_) {
          vb = [0, 0, 100, 100];
        }
      }
      home = vb;
      reset();
    }

    function detach() { svg = null; }

    function reset() {
      [x, y, w, h] = home;
      apply();
    }

    // Zoom by `f` (below 1 zooms in) keeping the point at pixel (cx, cy) of
    // the view fixed.
    function zoomAt(f, cx, cy) {
      if (!svg) return;
      const nw = w * f;
      if (nw < home[2] / 50 || nw > home[2] * 50) return;
      const { r, s, left, top } = metrics();
      const ux = left + cx * s;
      const uy = top + cy * s;
      const nh = h * f;
      const ns = s * f;
      x = ux - cx * ns - (nw - r.width * ns) / 2;
      y = uy - cy * ns - (nh - r.height * ns) / 2;
      w = nw;
      h = nh;
      apply();
    }

    function zoomCentre(f) {
      const r = cfgView.getBoundingClientRect();
      zoomAt(f, r.width / 2, r.height / 2);
    }

    // Move the content by (dx, dy) pixels.
    function panBy(dx, dy) {
      if (!svg) return;
      const { s } = metrics();
      x -= dx * s;
      y -= dy * s;
      apply();
    }

    return { attach, detach, reset, zoomAt, zoomCentre, panBy };
  })();

  cfgView.addEventListener("wheel", (e) => {
    e.preventDefault();
    const r = cfgView.getBoundingClientRect();
    const lines = e.deltaMode === 1 ? 16 : 1;
    panZoom.zoomAt(Math.exp(e.deltaY * lines * 0.0015),
      e.clientX - r.left, e.clientY - r.top);
  }, { passive: false });

  // One pointer pans; two pinch-zoom about their midpoint and pan with it.
  const pointers = new Map();
  const midpoint = () => {
    const [a, b] = [...pointers.values()];
    return { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, d: Math.hypot(a.x - b.x, a.y - b.y) };
  };
  cfgView.addEventListener("pointerdown", (e) => {
    if (e.pointerType === "mouse" && e.button !== 0) return;
    cfgView.setPointerCapture(e.pointerId);
    pointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
  });
  cfgView.addEventListener("pointermove", (e) => {
    const prev = pointers.get(e.pointerId);
    if (!prev) return;
    if (pointers.size === 1) {
      panZoom.panBy(e.clientX - prev.x, e.clientY - prev.y);
      pointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
      return;
    }
    if (pointers.size !== 2) return;
    const before = midpoint();
    pointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
    const after = midpoint();
    const r = cfgView.getBoundingClientRect();
    panZoom.panBy(after.x - before.x, after.y - before.y);
    if (after.d > 0) {
      panZoom.zoomAt(before.d / after.d, after.x - r.left, after.y - r.top);
    }
  });
  const endPointer = (e) => {
    pointers.delete(e.pointerId);
    if (cfgView.hasPointerCapture(e.pointerId)) {
      cfgView.releasePointerCapture(e.pointerId);
    }
  };
  cfgView.addEventListener("pointerup", endPointer);
  cfgView.addEventListener("pointercancel", endPointer);
  cfgView.addEventListener("dblclick", () => panZoom.reset());

  const PAN_STEP = 40;
  const ZOOM_STEP = 1.25;
  cfgView.addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    switch (e.key) {
      case "ArrowLeft": panZoom.panBy(PAN_STEP, 0); break;
      case "ArrowRight": panZoom.panBy(-PAN_STEP, 0); break;
      case "ArrowUp": panZoom.panBy(0, PAN_STEP); break;
      case "ArrowDown": panZoom.panBy(0, -PAN_STEP); break;
      case "+": case "=": panZoom.zoomCentre(1 / ZOOM_STEP); break;
      case "-": case "_": panZoom.zoomCentre(ZOOM_STEP); break;
      case "0": panZoom.reset(); break;
      default: return;
    }
    e.preventDefault();
  });
  $("zoomIn").addEventListener("click", () => panZoom.zoomCentre(1 / ZOOM_STEP));
  $("zoomOut").addEventListener("click", () => panZoom.zoomCentre(ZOOM_STEP));
  $("zoomReset").addEventListener("click", () => panZoom.reset());

  // ------------------------------------------------------------- controls

  btnDownload.addEventListener("click", () => {
    if (!currentIr) return;
    const url = URL.createObjectURL(new Blob([currentIr], { type: "text/plain" }));
    const a = document.createElement("a");
    a.href = url;
    a.download = "main.ll";
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(url);
  });

  // The site target copies these from test/res into examples/.
  async function loadExample(name) {
    const res = await fetch(versioned(`examples/${name}`));
    if (!res.ok) throw new Error(`${res.status} ${res.statusText}`);
    bfEditor.value = await res.text();
    compile();
  }

  exampleEl.addEventListener("change", () => {
    const name = exampleEl.value;
    if (!name) return;
    loadExample(name).catch((err) => {
      srcStatusEl.textContent = `Could not load ${name}: ${err.message}`;
    });
  });

  bfEditor.addEventListener("input", () => {
    exampleEl.value = "";
    compile();
  });
  optimiseEl.addEventListener("change", compile);

  // Start loading the compiler now rather than on the first request.
  spawn();
  exampleEl.value = "helloworld.b";
  loadExample("helloworld.b").catch(() => {
    // Served without the examples (straight from web/): a small program.
    exampleEl.value = "";
    bfEditor.value = "+++[.-]";
    compile();
  });
})();
