# shimu Quickstart & Task Router (AI + Human)

A fast, inverted index of the `shimu` repository: find the user's goal on the left, jump straight to the exact command, builtin, or file on the right.

---

## 1. Top Routes (First 30 Seconds)

- **Look up builtin signatures without reading the 208 KB `DOCS.md`:**
  Run `./shimu --spec --brief` (namespace index), `./shimu --spec <ns>` (e.g. `./shimu --spec gfx`), or `./shimu --spec --search <query>`. Live in code: `(sys/spec)` / `(sys/api)`.
- **Syntax-check or run a script fast:**
  `./shimu --check app.shimu`, `./shimu app.shimu`, `./shimu -p '(+ 1 2)'`, or `./shimu --json -e '...'`.
- **Understand the 3 runtimes & why `./shimu` might say "stale native binary":**
  `shimu.cmd` embeds a POSIX `sh` interpreter, C99 source, Windows `.ps1`/C#, and Browser JS (`src/web/01_engine.js`). Running `./shimu --install --yes` compiles `shimu-native` + `.id` once into `~/.local/bin/`. If `./build.sh` updates `shimu.cmd`, the build-id changes and `shimu` refuses silent slow `sh` fallback — choose `[1]` at the prompt (or re-run `./shimu --install --yes`) to recompile, or pass `--pure-sh`.
- **Check what works in Browser Studio vs native C/sh:**
  Launch with `shimu.cmd --web`. Browser JS (`src/web/01_engine.js`) has 100% parity on 16 pure-core/studio namespaces (`list/*`, `str/*`, `map/*`, `set/*`, `bit/*`, `rand/*`, `int/*`, `path/*`, `glob/*`, `utf8/*`, `bytes/*`, `gfx/*`, `b64/*`, `hex/*`, `jwt/*`, `fn/*`) plus the `audio/*` synthesizer and WAV codec, `uuid/*`, pure `math/*`, `json/*`, and `sys/*` core. `node src/tools/test_web_parity.mjs` tests this claim. It gives about 102,000 expressions to the native engine and to the JS engine, and compares each result and each error text (`--wasm` compares about 120,000 with `dist/shimu.wasm`, and `--full` compares more than 500,000). All engines have the same limits for recursion (150 functions and 650 forms inside each other). In the JS engine, `path/abs` starts from `/`. After `invalid regex: `, the text comes from the C library of the host, so it can be different in `shimu.wasm`. These builtins are only in the JS engine, so do not use them in a script that must also run natively: `dom/render`, `wasm/*`, `wasi/*`, `xml/emit`. Host/OS builtins (`proc/*`, `net/*`, `tty/*`, `git/*`, etc.) are native-only — see the exact Tier-1/Tier-2 manifest in `src/tools/sync_audit.js`. `cc/*` is not in this JS engine, but it is not native-only. `cc/compile` runs in the native C99 engine and also in `dist/shimu.wasm`, so a browser page can compile C with it (section 5).
- **Sandbox untrusted code & audit side effects:**
  `./shimu --allow "" script.shimu` (pure core only), `--allow fs-read,gui`, `--deny exec`, `--fs-root ./sandbox`, `--trace-effects -` (JSONL effect log to stderr).
- **Bundle a script + sandbox policy into one standalone executable:**
  `./shimu --allow core --bundle script.shimu ./out_bin` (add `--pure-sh` for a portable shell bundle).
- **Run executable Markdown or update output blocks in place:**
  `./shimu --md docs/LANGUAGE.md`, `./shimu --md --update report.md`.
- **Launch the universal file explorer / `run.json` plumber:**
  `shimu-run [dir]` (or `./shimu run.shimu --actions <file>` / `--which <file>` / `--list`).
- **Make something shiny right away (graphics + sound):**
  `./shimu examples/demos/retro_arcade.shimu`, `./shimu examples/apps/snake_game.shimu`, or `./shimu examples/apps/synth_studio.shimu`.
- **Verify everything after editing `src/`:**
  `./build.sh` → `./shimu --install --yes` → `node src/tools/sync_audit.js` → `node src/tools/test_web_parity.mjs` → `./shimu src/tools/gendocs.shimu --check` → `./test_shimu.sh`.
- **Use no-signup P2P storage, wake-on-call Lua services, sandboxed browser apps, or federated blogging:**
  Read [**docs/CES.md**](CES.md) — covers `shimu -x ces`, `shimu -x lichen`, `shimu -x blog`, MCP tools, and `base/lib/{webapp,wui,jsonrpc,proc}/`.

---

## 2. CES Cloud, Lichen P2P, Local Webapps & Sandboxed Apps

- **End-to-end CES + Lichen + Sandboxed App playbook (read first for networking/cloud tasks):**
  [**docs/CES.md**](CES.md) — setup (`shimu -x ext install cesh`), spend caps, honest `0.x` rent-funded boundaries, and copy-pasteable recipes.
- **No-signup prepaid files, encrypted sharing, Lua services, transfers & health (`shimu -x ces`):**
  `shimu -x ces doctor`, `ces mine`, `ces share --dry-run` / `get`, `ces publish` / `rm`, `ces service create|list|upgrade|alias`, `ces call`, `ces key issue` (prepaid child keys for untrusted agents), `ces mcp` (20 JSON-RPC 2.0 MCP tools). Reference: `base/lib/ces/README.md`, `base/lib/ces/ARCHITECTURE.md`.
- **Zero-address P2P file swarms, rooms, queues, pipes & messages (`shimu -x lichen`):**
  `lichen share|get|inspect`, `lichen pipe|room|queue`, `lichen send|inbox`, `lichen archive`, `lichen sim`, `lichen mcp`. Reference: `base/lib/lichen/README.md`, `base/lib/lichen/ARCHITECTURE.md`.
- **Federated zero-JS blog & jailed Editorial Studio (`shimu -x blog`):**
  Install once via `shimu -x ces app install ./apps/blog/blog.shimu`, then `shimu -x blog` (detached Studio), `cat post.md | shimu -x blog post -`, `shimu -x blog ls|read|upkeep|export`. Reference: `apps/blog/README.md`, `apps/blog/src/`.
- **Build a local browser app (custom HTML/CSS/JS) vs declarative GUI (`wui`):**
  - Custom HTML/CSS/JS + `/shimu.js` JSON-RPC 2.0 SDK + uploads + detached launch: `(import "base/lib/webapp/webapp.shimu" "webapp")` (`base/lib/webapp/README.md`).
  - Pure-Shimu zero-HTML declarative widgets + headless `wui/driver`: `(import "base/lib/wui/wui.shimu" "wui")` (`base/lib/wui/README.md`).
  - Shared JSON-RPC 2.0 codec & IPC helper (used across `webapp` and jailed `--ipc-fds 3,4` `app/ipc`): `(import "base/lib/jsonrpc/jsonrpc.shimu" "jsonrpc")` (`base/lib/jsonrpc/README.md`).
  - Manage detached webapps, WUI windows & background scripts: `shimu -x ps`, `shimu -x bg <script>`, `shimu -x open <id>`, `shimu -x logs <id>`, `shimu -x stop <id>` (`base/lib/proc/README.md`).
- **Package, inspect & run sandboxed `shimu-ces-app/v1` app bundles:**
  `shimu -x ces app pack <src-dir> -o app.shimu`, `ces app inspect app.shimu` (zero-eval manifest/cap check), `ces app run app.shimu` (jailed `--allow core` + opaque sandboxed iframe), `ces app install app.shimu`.

---

## 3. Graphics, Games, Audio & GUI

- **Open a cross-platform pixel window (Wayland, X11, Cocoa, Win32, Web, TTY, Browser, Headless):**
  `(gfx/open w h (map "title" "App" "backend" "auto" "scale" 2 "titlebar_h" 18 "close_right_w" 20))` — use `"backend" "headless"` for deterministic CI/snapshots and `(gfx/to-bmp fb)` to dump frames.
- **Draw 2D primitives & bitmap fonts (`8x8`, `5x7`, `sans`, `8x16`):**
  `gfx/fb`, `gfx/clear`, `gfx/pixel`, `gfx/line`, `gfx/rect`, `gfx/circle`, `gfx/text`, `gfx/text-size`, `gfx/blit-rgb`, `gfx/present`, `gfx/poll-event`, `gfx/loop`, `gfx/close`. Reference: `examples/demos/gfx_demo.shimu`, `examples/demos/retro_arcade.shimu`, `examples/apps/life_sim.shimu`.
- **Synthesize sound effects, chiptunes & live WebAudio/ALSA/CoreAudio/WinMM:**
  `(audio/synth spec)`, `(audio/seq "C4:80 E4:80 G4:120" opts)` (supports `tempo` BPM or `duration_ms`), `(audio/mix tracks gain)`, `(audio/wav-encode pcm rate)`, `(audio/wav-decode bytes)`, streaming `(audio/open)` + `(audio/write)` + `(audio/close)`. Reference: `examples/apps/synth_studio.shimu`, `examples/demos/wav_inspect.shimu`.
- **Build a classic Motif/Tk desktop widget app:**
  `(import "base/lib/tk/tk.shimu")` — see `base/lib/tk/README.md` and `base/lib/tk/test_tk.shimu`.
- **Render 3D OpenGL-style scenes in software:**
  `(import "base/lib/opengl/gl.shimu")` — see `base/lib/opengl/README.md`.
- **Draw Borland BGI-style vector graphics:**
  `(import "base/lib/bgi/bgi.shimu")` — see `base/lib/bgi/README.md`.
- **Build a live browser-backed WebSocket UI (WUI):**
  `(import "base/lib/wui/wui.shimu")` — see `base/lib/wui/README.md`.
- **Generate SVG charts & PNGs in pure core:**
  `svg/render`, `examples/apps/svg_chart_studio.shimu`, `examples/demos/gen_png.shimu`.
- **Run Freedoom via `ext/`:**
  `ext/games/freedoom/ext.shimu` (`ext/games/freedoom/README.md`).

---

## 4. Terminal UIs, CLI Tools & File Plumbing

- **Build an interactive raw-mode TUI with guaranteed terminal restore:**
  `(tty/with-raw (map "alt_screen" true "hide_cursor" true "mouse" true) (fn () ...))`, `(tty/read-event ms)`, `(tty/read-key ms)`, `(tty/size)`, `ansi/*`, `(gfx/to-ansi fb (map "max_w" 80 "max_h" 24))`. Reference: `examples/apps/tui_kanban.shimu`, `examples/demos/status_dashboard.shimu`.
- **Build a declarative CLI parser with help/flags/subcommands:**
  `(import "base/lib/cli/cli.shimu")` — see `base/lib/cli/README.md`.
- **Prompt users cleanly on the terminal:**
  `tty/prompt`, `tty/prompt-secret`, `tty/confirm`, `tty/select`, `table/format`, `chart/bar`, `chart/sparkline`.
- **Browse directories or wire declarative `run.json` file-type handlers:**
  `run.shimu` (installed as `shimu-run`). Supports `templates`, `probe`, `steps`, `allow`/`deny`/`fs_root` sandboxing, and `--actions`/`--verb`/`--which`/`--list`. Reference: `examples/demos/run.json`, `src/tools/test_run.shimu`.
- **Ready-to-copy CLI tool templates:**
  `examples/tools/` — `cidr_planner.shimu`, `cron_next.shimu`, `csv2md.shimu`, `dotenv_lint.shimu`, `hash_tree.shimu`, `jwt_inspect.shimu`, `port_probe.shimu`, `proc_watch.shimu`, `seal_file.shimu`, `semver_bump.shimu`, `tar_gz_backup.shimu`, `task_runner.shimu`, `toml_query.shimu`, `tree_du.shimu`, `utf8_inspect.shimu`, `xml_fmt.shimu`, `zip_audit.shimu`.

---

## 5. Zero-GCC C Compilation, Stage-1/Stage-2 & WebAssembly

- **Compile & run C code via the unified compiler CLI:**
  `./shimu --cc file.c` (or `shimu-cc`), with `--diagnose`, `--cache`, `--ftlc`/`--no-ftlc`, and zero-GCC `--stage0` / `--stage1` / `--stage2`. Implementation: `src/tools/cc_expert.shimu`.
- **Compile/execute C or inspect toolchains from inside a `.shimu` script:**
  `cc/recon`, `cc/compile`, `cc/build`, `cc/exec`, `c/run`. Reference: `examples/demos/signed_c_runner.shimu`, `examples/demos/bootstrap_compiler.shimu`.
- **Bootstrap the zero-GCC Stage-1 C89 -> Stage-2 C99-subset self-hosting compiler chain:**
  `./shimu --bootstrap [out_path]` on Linux x86_64 (6-stage zero-GCC proof: Stage-0 -> Stage-1 C89 fixpoint -> Stage-2 fixpoint, with direct ELF64/Mach-O/PE32+/WASM32 linkers + live C99 smoke + 40-header cross-OS sysroot from `base/cc/stage1/` + `base/cc/stage2/`; also usable via `shimu --cc --stage2` / `--stage1`). A different host gets only the Linux x86_64 Stage-1 compiler. The C99 subset has no structs by value and no variable-length arrays (`base/cc/stage2/README.md`).
- **Compile C to WebAssembly without Emscripten:**
  `./shimu --cc --stage2 --target wasm32 prog.c -o prog.wasm` (WASI Preview 1 command) or add `--reactor` for a library module with zero imports. From a script in the native C or `dist/shimu.wasm` runtime: `(cc/compile src (map "target" "wasm32" "c99" true "preamble" false))` returns the bytes of a zero-import module.
- **Benchmark or target native C0 / WASM32:**
  `examples/apps/c0_native_bench.shimu`; WASM32/WASI execution in Browser Studio via `wasm/load`, `wasm/call`, `wasi/run-bytes` (`src/web/01_engine.js`).

---

## 6. Extensions (`ext/`) & External Toolchains

- **Understand the extension system & C ABI bridge:**
  Read `ext/README.md`, `ext/ext.shimu`, and `ext/shimu_ext.h`. Self-test: `ext/test_ext.shimu`.
- **Invoke external compilers & languages through `ext/`:**
  - Compilers: `ext/compilers/` (`cc`, `cxx`, `ftlc`, `tcc`, `zig`, `rust`, `go`, `fpc`, `nasm`)
  - Languages: `ext/lang/` (`python`, `node`, `lua`, `ruby`, `perl`)
  - Native libs: `ext/libs/` (`sqlite`, `raylib`, `sdl-bgi`, `tvision`)
  - CLI tools: `ext/tools/` (`cesh`, `ffmpeg`, `git`, `graphviz`, `imagemagick`, `jq`)
- **Multiplex AI CLIs (`agy`, `ces`, `claude`, `codex`):**
  `base/lib/ai/ai.shimu` (`base/lib/ai/README.md`) + `ext/ai/{agy,ces,claude,codex}/ext.shimu`.
- **Install or list external toolchains (`shimu -x ext`):**
  `shimu -x ext list`, `shimu -x ext install cesh`.

---

## 7. Retro VMs & Preserved Languages (`base/`)

- **Boot an MS-DOS `.COM` VM or assemble 8086 code:**
  `base/vm/dos/dos.shimu` + `base/vm/dos/asm86.shimu` (`base/vm/dos/README.md`).
- **Run CHIP-8 or Infocom Z-Machine games:**
  `base/vm/chip8/chip8.shimu`, `base/vm/zmachine/zmachine.shimu`.
- **Run preserved classic languages directly on `shimu`:**
  - `base/lang/basic/basic.shimu` (BASIC)
  - `base/lang/arexx/rexx.shimu` (Amiga ARexx)
  - `base/lang/dcl/dcl.shimu` (VAX/VMS DCL)
  - `base/lang/hypertalk/hypertalk.shimu` (HyperTalk)
  - `base/lang/tcl/` (`tclsh`, `tcl85`, `tcl86`, `tcl90`, `wish`, `expect`)
  - `base/lang/js/` (`es3`, `es5`, `es6`, `node`, `npm`, `nvm`)

---

## 8. Data, Crypto, Logic, HTTP & MCP Servers

- **Expose a `.shimu` script as an MCP (JSON-RPC 2.0 stdio) server:**
  `./shimu --mcp examples/apps/mcp_dev_toolkit.shimu` or `examples/demos/mcp_agent_server.shimu` (`mcp/serve`).
- **Run an HTTP server or parallel HTTP client:**
  `http/serve`, `http/req`, `http/get`, `http/post`, `http/parallel`, `http/download`. Reference: `examples/apps/kv_http_server.shimu`.
- **Query data with Datalog, PEG grammars, or mini-SQL:**
  `datalog/query` (`examples/apps/access_reasoner.shimu`), `peg/parse` / `peg/match` (`examples/apps/peg_json5_calc.shimu`), `examples/apps/mini_sql.shimu`.
- **Encrypt, sign, hash, TOTP, JWT & secrets:**
  `crypto/aead-encrypt`/`decrypt`, `crypto/hkdf-sha256`, Ed25519 signing, `hash/sha256*`/`hmac-*`, `jwt/*`. Reference: `examples/apps/secret_vault.shimu`, `examples/demos/encrypted_vault.shimu`, `examples/demos/totp_2fa.shimu`.
- **Parse/emit structured formats & archives:**
  `json/*`, `jsonl/*`, `csv/*`, `ini/*`, `dotenv/*`, `toml/*`, `xml/parse`, `tar/*`, `zip/*`, `gzip/*`. Reference: `examples/demos/zip_toml_xml_demo.shimu`.

---

## 9. Developing `shimu` Itself

- **Source layout:**
  `src/sh/*.sh` (POSIX `sh` VM & builtins), `src/c/*.c` (C99 VM & builtins), `base/cc/stage1/` (embedded self-hosting Stage-1 C89 compiler + freestanding libc/sysroot), `base/cc/stage2/` (embedded Stage-2 C99-subset compiler + sysroot), `src/win/shimu_win.ps1` (Windows `.cmd`/C#), `src/web/{01_engine.js,02_studio.html}` (Browser Studio). **Never hand-edit `shimu.cmd`** — edit `src/` and run `./build.sh`.
- **Add or change a builtin:**
  1. Implement in both `src/c/` and `src/sh/` (and `src/web/01_engine.js` if in a Tier-1 namespace).
  2. Document identically in `src/c/10_caps.c` and `src/sh/30_caps.sh` (including all option-map keys!).
  3. Rebuild `./build.sh`, regenerate `./shimu src/tools/gendocs.shimu`, and verify with `node src/tools/sync_audit.js`, `node src/tools/test_web_parity.mjs`, `./shimu src/tools/gendocs.shimu --check`, and `./test_shimu.sh`.
- **No new `SHIMU_*` environment variables for runtime config:**
  Aside from the carrier's existing internal plumbing (`SHIMU_HOME`, `SHIMU_BIN`, `SHIMU_NATIVE_BIN`, `SHIMU_EXEC_NAME`, `SHIMU_RUNTIME`, `SHIMU_EXT_HOME`, `SHIMU_INSTALL_DIR`, `SHIMU_GC_STRESS`), do not add new `SHIMU_*` environment variables for runtime configuration or overriding paths/binaries. Pass runtime config explicitly (CLI flags, function arguments, or config files), and have extensions download/build artifacts into their managed data dir instead of assuming pre-installed host paths via env vars.
- **Refresh your local native binary after `./build.sh`:**
  `./shimu --install --yes` (or choose `[1]` when prompted on a stale build-id).
