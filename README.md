```text
⠀⢀⣤⣶⣶⣶⣶⣶⣶⣦⣤⣀
⠀⣾⣿⣿⣿⣿⡿⠿⠛⠻⠿⣿⣿⣶⣤⡀⠀⠀⠀⠀⣀⣤⣴⣶⣿⠟⠁
⠀⡏⢿⣿⣿⣿⣷⣄⡀⠀⠀⠈⠻⣿⣿⣿⣷⣶⣶⣿⣿⣿⣿⠟⠁
⠀⠹⣄⠙⠻⢿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⡿⠃
⠀⠀⠙⣦⡀⠀⠈⠉⠙⠛⣿⣿⣿⢿⣿⣿⣿⣿⣿⣿⣿⡁
⠀⠀⠀⠈⢻⣦⣀⠀⠀⠀⠸⣿⣿⣷⣌⠛⢿⣿⣿⣿⣿⣿⣦
⠀⠀⠀⠀⢸⣿⣿⢷⣤⡀⠀⠙⣿⣿⣿⣧⠀⠻⣿⣿⣿⣿⣿⣧
⠀⠀⠀⠀⠈⢿⡟⠀⠙⠻⣷⣄⡈⠻⢿⣿⣇⠀⢹⣿⣿⣿⣿⣿⡄
⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠙⠿⣦⡀⠀⠀⠀⠀⢿⣿⣿⣿⣿⠇
⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠈⠻⣦⡀⠀⠀⢸⣿⣿⣿⣿⠀⠀⠀⣀⣤⠖
⢀⣀⡠⠤⠴⠶⠶⠶⠿⠿⠶⣶⣶⣦⣤⣼⣿⣿⣿⣿⣿⣿⣿⣿⠿⠛⠋
⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠉⠉⠉⠉⠉⠉
```

One plain-text file ([`shimu.cmd`](shimu.cmd)) that runs a Lisp-1 scripting language anywhere.

## Running it

Get the one file:

```sh
curl -LO https://raw.githubusercontent.com/fcecin/shimu/main/shimu.cmd
```

- **Linux / macOS / BSD / Alpine / BusyBox:**
  ```sh
  sh shimu.cmd script.shimu
  ```
  Linux doesn't care that the file ends in `.cmd`. Out of the box, `shimu.cmd` runs the full canonical `shimu.svm` bytecode image on its built-in [`shivm/`](shivm/) virtual machine (escalating automatically across compiled VM / zero-GCC ELF / `awk` / `node` / pure POSIX `sh`, even under `env -i PATH=""`). Add `--install` if a C compiler is on the box to compile the embedded C99 native binary (`shimu-native`) and install the `shimu` shebang launcher onto `PATH`:
  ```sh
  sh shimu.cmd --install
  ```
- **Windows (stock: no Git Bash, no WSL, no GCC):**
  ```bat
  shimu.cmd script.shimu
  ```
  Double-click `shimu.cmd` (or run `shimu.cmd --web`) to open the offline Browser Studio. On stock Windows without `shimu-native.exe` or `sh.exe` (or when forced via `--win-native`), `shimu.cmd` executes the exact same embedded `shimu.svm` bytecode image via its built-in PowerShell/`.NET` `shivm` carrier and Windows host bridge — full language parity instead of a stripped-down subset.
- **Browser (phone, Chromebook, or any environment without local install):**
  Rename `shimu.cmd` to `shimu.html` and open it. Runs offline by executing the exact same embedded `shimu.svm` bytecode image inside the inlined `shivm` JS runner, with full stdlib, Ed25519/SHA-256/512, `gfx/*` Canvas framebuffer, live SVG canvas, and drag-and-drop sandboxed files.

## What's in the box

One canonical C99 interpreter (`src/c/*.c`), compiled once into plain-text `shimu.svm` bytecode via Stage-2 (`--target shivm`) and packed into `shimu.cmd` alongside four thin execution carriers:

1. **Unified `shivm` bytecode image (`shimu.svm`):** 512/513 builtins across a sandboxed capability system (including `gfx/*` 2D pixel framebuffers, 8x8 bitmap font, BMP/PPM/ANSI, `audio/*` PCM synthesis/WAV, `cc/*` Stage-0/Stage-2 compilers, crypto, codecs, and archives). Runs identically across POSIX, Windows, and Browser via [`shivm/`](shivm/) (tiered C host VM, zero-GCC ELF64, `awk`, JS, and pure POSIX `sh` — even under `env -i PATH=""`).
2. **Embedded C99 native source (`src/c/`):** Tier-0 native binary (`shimu-native`, 513/513 builtins including `http/serve` and native Wayland/X11/Cocoa/Win32 windowing) compiled on demand via `--install`, `--compile`, or `(self/compile)`.
3. **C compiler chain:** the plain-text sources of three compilers, Stage-0 (C0), Stage-1 (C89) and Stage-2 (a C99 subset targeting `linux-x86_64`, `linux-arm64`, `macos-arm64`, `windows-x86_64`, `wasm32`, and `shivm`). Each one compiles the next, with no host compiler, assembler or linker. See [C compilers](#c-compilers).
4. **Windows & Browser Studio carriers:** stock Windows PowerShell/`.NET` (`src/carrier/shimu_win_entry.ps1` + `src/host/shimu_host_win.ps1`) and Offline HTML5 Studio (`src/web/02_studio.html` + `src/host/shimu_host_js.mjs`) both execute the single shared embedded `shimu.svm` image.

Inside the repo, [`./shimu`](shimu) simply `exec`s `/bin/sh` on `shimu.cmd` so `#!/usr/bin/env shimu` shebangs work on Unix.

### C compilers

- **Stage-0** compiles C0, a small subset of C, to `linux-x86_64` and `linux-arm64` ELF64, signed `macos-arm64` Mach-O, `windows-x86_64` PE32+ and `wasm32`. Both `shimu.svm` (`shivm`) and `shimu-native` contain it (`cc/compile`, `shimu-cc --stage0`).
- **Stage-1** ([`base/cc/stage1/`](base/cc/stage1/README.md)) compiles C89 to `linux-x86_64` ELF64.
- **Stage-2** ([`base/cc/stage2/`](base/cc/stage2/README.md)) is a clean-room compiler and linker for a C99 subset, targeting `linux-x86_64`, `linux-arm64`, `macos-arm64`, `windows-x86_64`, `wasm32`, and `shivm`. The subset has structs, unions, bitfields, `#pragma pack`, `float`, `double`, `long long`, function pointers, `va_arg`, `va_copy`, compound literals, designated initializers and `for (int i = 0; ...)`. It has no variable-length arrays, and a function cannot take or return a struct by value.

On Linux x86_64, `./shimu --bootstrap` runs the whole chain in six steps from the sources inside `shimu.cmd`:

1. Stage-0 compiles Stage-1.
2. Stage-1 compiles itself two times, and the two outputs are equal bit for bit.
3. Stage-1 compiles Stage-2.
4. Stage-2 compiles itself.
5. The new Stage-2 compiles itself again, and the two outputs are equal bit for bit.
6. Stage-2 compiles a C99 test program, and the program runs.

The command then installs `shimu-stage2` and a sysroot of 40 C99, POSIX and Win32 headers. On a different host it stops after step 1 and writes only the `linux-x86_64` Stage-1 compiler.

CI tests Stage-2 natively on four systems. On Linux arm64, macOS arm64 and Windows x86_64 the host `cc` compiles the first Stage-2, and Stage-2 then compiles itself two times (`gen2 == gen3`). On all four systems Stage-2 also compiles all of `shimu.c`, and the new binary runs. [`test_stage2.shimu`](base/cc/stage2/test_stage2.shimu) compiles Stage-2 to `stage2.wasm`, and this module compiles itself in Node to the same bytes again (`W1 == W2 == W3`).

The C99 twin also contains the `wasm32` backend of Stage-2. `(cc/compile src (map "target" "wasm32" "c99" true))` compiles C99 in the process, without LLVM, Zig or temporary files. The output is a WASI Preview 1 command. With `"preamble" false` (`--reactor` on the command line) the output is a library module with zero imports. In `<math.h>`, `fabs`, `ceil`, `floor`, `trunc` and `sqrt` are small C helpers, and each one contains a single hardware `f64` opcode. The compiler does not put them inline, so each use is a function call. `fmod`, `sin`, `cos`, `tan`, `atan` and `atan2` are software.

`dist/shimu.wasm` and `shimu.html` are two ways to run the same canonical C99 engine in a browser. `./build.sh --wasm` compiles `src/c/*.c` to `dist/shimu.wasm` with `zig cc` ([`src/web/03_wasm_host.js`](src/web/03_wasm_host.js) is its host, with an in-memory WASI filesystem up to `maxFilesMB`, default 64 MiB). `shimu.html` is the standalone zero-dependency Offline Studio embedded inside `shimu.cmd`, executing `shimu.svm` through `shivm_browser.js` + `shimu_host_js.mjs` (including in-process `cc/compile`!). [`src/tools/test_web_parity.mjs`](src/tools/test_web_parity.mjs) compares the native C99 engine against both `shivm` and `dist/shimu.wasm`.

### Dependency boundary

- **Core `shimu.cmd` (`v0.4.0`):** zero-dependency single file executing one canonical `shimu.svm` bytecode image across POSIX, stock Windows `.NET`, and any browser (plus optional Tier-0 `shimu-native` via `--install`).
- **Optional local web UI & CES ecosystem (`base/lib/`, `apps/`):**
  - `base/lib/websrv/`, `base/lib/webapp/`, `base/lib/wui/`, `base/lib/jsonrpc/`, and `base/lib/proc/` provide local-first loopback browser UIs (declarative zero-HTML `wui` or custom HTML/CSS/JS `webapp` over `/shimu.js` + JSON-RPC 2.0) with detached background process management (`shimu -x ps|open|stop|logs`), compiling `websrv.c` on demand with a local C compiler (`cc`/`gcc`/`clang`).
  - `base/lib/ces/`, `base/lib/lichen/`, and `apps/blog/` add a **no-signup prepaid P2P storage, messaging, wake-on-call Lua compute, MCP, and sandboxed-app layer** over [CES](https://github.com/fcecin/ces) (via `shimu -x ext install cesh`; CMake 3.28+, C++20, Boost 1.83+; early `0.x` source preview). See [**docs/CES.md**](docs/CES.md) for the end-to-end architecture and playbooks.

## Everyday commands

```sh
# Inspect host capabilities or query the built-in spec
./shimu --caps
./shimu --spec --brief

# Run a script sandboxed to fs-read and log effects to stderr
./shimu --allow fs-read --trace-effects - script.shimu

# Execute fenced shimu blocks in Markdown (--update rewrites shimu:out sections)
./shimu --allow core --md docs/LANGUAGE.md
./shimu --md --update report.md

# Pack a script and its sandbox policy into a standalone executable
./shimu --allow core --bundle script.shimu ./tool

# Compile C. A file with #include goes to the best host compiler (FTLC, GCC, Clang, ...), and a C0 file to Stage-0
shimu-cc hello.c -o hello
shimu-cc --stage2 --target wasm32 hello.c -o hello.wasm          # C99 subset -> WASI Preview 1 command, no host compiler
shimu-cc --stage2 --target wasm32 --reactor lib.c -o lib.wasm    # C99 subset -> library module with zero imports
shimu-ftlc hello.cpp -o hello        # Direct-exec FTLC C23/C++23 static compiler (`shimu -x ext install ftlc`)

# Bundled commands via `shimu -x` (extensions, process manager, CES, Lichen, fortune)
./shimu -x ext list
./shimu -x ext upgrade               # Force-refresh all installed extensions atomically with rollback
./shimu -x ps
./shimu -x fortune
./shimu -x ces --help
./shimu -x lichen --help
# Install the CES Blog app (`shimu -x blog`):
./shimu -x ces app install ./apps/blog/blog.shimu

# File explorer / magic-byte plumber
./shimu run.shimu

# Verify shimu.cmd checksum
./shimu --verify
```

## Repo layout

- [`shimu.cmd`](shimu.cmd): standalone polymorphic carrier (plus [`shimu`](shimu) launcher for `#!/usr/bin/env shimu`).
- [`run.shimu`](run.shimu): file explorer (`./shimu run.shimu [dir]`) and magic-byte plumber driven by local `run.json` / `.shimu-run.json` manifests.
- [`src/`](src/): canonical C99 engine (`c`), polymorphic carriers (`carrier`), platform `SYS 8` host bridges (`host`), Browser Studio (`web`), and build/audit tools (`src/tools/`) assembled by [`./build.sh`](build.sh).
- [`shivm/`](shivm/): standalone sealed 32-bit portable virtual machine (`shivm/0`) with POSIX `sh`, `awk`, JS/WASM, PowerShell/`.NET`, C99, and zero-GCC ELF64 carriers.
- [`base/`](base/README.md): bundled libraries ([`lib/`](base/lib/README.md)), commands ([`cmd/`](base/cmd/)), C compilers ([`cc/stage1/`](base/cc/stage1/README.md), [`cc/stage2/`](base/cc/stage2/README.md)), retro VMs ([`vm/`](base/vm/README.md)), and language runtimes ([`lang/`](base/lang/README.md)).
- [`apps/`](apps/blog/README.md): packaged CES apps (e.g. [`apps/blog/`](apps/blog/README.md), federated CES blog & Editorial Studio).
- [`ext/`](ext/README.md): external toolchain recipes ([`ext/ext.shimu`](ext/ext.shimu) + [`ext/shimu_ext.h`](ext/shimu_ext.h)) for compilers, languages, native libraries, and CLI tools.
- [`examples/`](examples/README.md): runnable `shimu` demos, standalone apps, and CLI tools.
- [`docs/`](docs/README.md): [`QUICKSTART.md`](docs/QUICKSTART.md) (AI & human task router), [`CES.md`](docs/CES.md) (CES, Lichen P2P, sandboxed webapps & Blog guide), [`LANGUAGE.md`](docs/LANGUAGE.md), [`DOCS.md`](docs/DOCS.md), [`WHY.md`](docs/WHY.md), and [`LICENSE`](docs/LICENSE).

## Live self-check block

Run `./shimu --md README.md` (or `./shimu --json --md README.md`) to execute this block:

```shimu
(let ((parsed (json/parse "{\"lang\":\"shimu\",\"nums\":[3,1,2]}"))
      (sorted (list/sort (get parsed "nums")))
      (total  (list/reduce + 0 sorted)))
  (def readme-check (map "lang" (get parsed "lang")
                         "sorted" sorted
                         "total" total
                         "runtime" (sys/runtime)))
  (println (json/encode readme-check))
  readme-check)
```

## Building from source

```sh
# Assemble ./shimu.cmd + ./shimu from src/ (--check verifies freshness)
./build.sh
./build.sh --check

# Verify doc coverage and docs/DOCS.md freshness
./shimu src/tools/gendocs.shimu --check

# Run the test suite
./test_shimu.sh

# Build dist/shimu.wasm and test it in Node (`./shimu -x powerup --install zig` gets the compiler)
./build.sh --wasm
node src/tools/test_wasm.mjs

# Compare the native engine against shivm and dist/shimu.wasm
node src/tools/test_web_parity.mjs
node src/tools/test_web_parity.mjs --wasm
```

## License

Public domain under [**The Unlicense**](docs/LICENSE).
