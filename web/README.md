# Web demo

The demo compiles bf to LLVM IR and to its control-flow graph entirely
in the browser. `bfc` is built to WebAssembly (wasm), so there is no backend:
the page is a bundle of static files that any static host can serve.

## Pipeline

Everything runs in a *Web Worker* (`worker.js`), off the main thread, so
Graphviz layout never blocks typing. One call, `bf_compile_ir_and_cfg_dot`,
parses and optimises once and returns both outputs:

```
source ─► bfc.wasm ─┬► LLVM IR                                    ─► shown, Prism-highlighted
                    └► CFG dot ─► highlight.js ─► graphviz.wasm ─► SVG ─► shown, pan/zoom
```

`highlight.js` is a port of `scripts/highlight.py`; the Graphviz wasm is
vendored under `vendor/`. `prism.css` colours the IR pane with the same palette
`highlight.js` uses for the graph.

`app.js` strips comments (every character that is not a bf command), checks
that loops balance and reports the line and column of the first bracket that
does not, and caps programs at 10,000 commands. Only then does the program go
to the worker.

Graphviz layout cannot be interrupted, and its time grows much faster than the
graph: unoptimised, 98 blocks took 1.5 s and 212 blocks took 50 s. Three rules
keep the page responsive:

- **One request at a time.** While one runs, newer edits replace each other,
  so only the latest is sent.
- **Restart when slow.** If an edit is waiting and the running request has
  taken more than 250 ms, `app.js` discards the worker and starts another. A
  restart costs about 90 ms with the wasm in the HTTP cache.
- **A size limit.** The worker does not lay out a graph of more than 100
  blocks; the IR still shows, and the graph pane says why it is empty.

## Files

| File | Role |
|---|---|
| `index.html`, `style.css` | Page shell and layout |
| `app.js` | UI: input checks, the worker queue, pane updates, pan/zoom, examples |
| `worker.js` | Module worker hosting `bfc.wasm`, Graphviz, and `highlight.js` |
| `highlight.js` | Themes the CFG dot, syntax-highlighting the IR |
| `vendor/` | Vendored `@hpcc-js/wasm-graphviz` (Apache 2.0) |
| `prism.js` | PrismJS 1.30.0 with its LLVM grammar, for the IR pane |
| `prism.css` | IR token colours, matching `highlight.js`'s dark theme |
| `favicon.svg`, `favicon.ico` | Icon; the 32 px `.ico` is for browsers without SVG icons |
| `stamp-version.cmake` | Writes the bundle's version into the staged `index.html` |
| `wasm/` | Built `bfc.{mjs,wasm}` — a build artefact, not committed |

The `site` target also copies six programs from `test/res` into `examples/`
for the page's Example menu.

## Building

The wasm module is built by `scripts/build-wasm.sh`, which needs
[Emscripten](https://emscripten.org/) (`emcc`/`emcmake`) and `ninja` — both
provided by the Nix devShell, so run it inside `nix develop`. It builds the LLVM
libraries once — slow — then links `bfc` into `wasm/`:

```bash
nix develop -c scripts/build-wasm.sh           # -> web/wasm/bfc.{mjs,wasm}
```

The `site` target then stages the whole bundle into `build/site`, ready to
deploy:

```bash
nix develop -c cmake -B build
nix develop -c cmake --build build --target site   # -> build/site/
```

The target empties `build/site` first, then copies the files in. Last, it
hashes every staged file and writes the first 12 hex digits into `index.html`
as each asset's `?v=` query. `app.js` and `worker.js` pass the same version on
to everything they load, `bfc.wasm` included. A deploy therefore changes every
asset URL at once, and a browser never pairs a cached `bfc.mjs` with a new
`bfc.wasm`.

CI publishes `build/site` as the `site` artifact on every run.

## Serving

The bundle is self-contained static files, but two MIME types **must** be set
correctly or the page fails to load:

| Extension | Content-Type | Why |
|---|---|---|
| `.mjs` | `text/javascript` | The module worker and its imports (including `bfc.mjs`) are rejected if not served as JavaScript. |
| `.wasm` | `application/wasm` | `WebAssembly.instantiateStreaming` requires it. |

Most static hosts, including GitHub Pages, set both already. For a local
preview, the devShell's Python maps them correctly:

```bash
cd build/site && nix develop -c python3 -m http.server 8080
```

An older `python3` (before 3.11) may not know `.wasm`; check with
`python3 -c 'import mimetypes; print(mimetypes.guess_type("x.wasm"))'` and use
a server that sets the two types above if it returns `None`.

Two more settings are optional but help:

- **Compression.** `bfc.wasm` is 10.7 MB as built, 4.1 MB with gzip (`-9`)
  and 3.0 MB with brotli (`-q 11`). Serve `.wasm`, `.mjs` and `.js` compressed.
- **Caching.** Serve `index.html` with `Cache-Control: no-cache`, so a
  browser always checks for a new version. Every other asset except the
  favicons is requested with a `?v=` version in its URL, so a long `max-age`
  on those is safe.

## Consuming the bundle

`build/site` is a complete, dependency-free static site — drop it behind any
host that honours the MIME types above. Nothing else is required: no backend,
no runtime services, no network calls beyond loading the assets themselves.
