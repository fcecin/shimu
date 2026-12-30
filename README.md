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
  Linux doesn't care that the file ends in `.cmd`. Add `--install` if a C compiler is on the box to compile the embedded C99 twin (~1,000x faster) and install the thin `shimu` shebang launcher onto `PATH`:
  ```sh
  sh shimu.cmd --install
  ```
- **Windows (stock: no Git Bash, no WSL, no GCC):**
  ```bat
  shimu.cmd script.shimu
  ```
  Double-click `shimu.cmd` (or run `shimu.cmd --web`) to open the offline Browser Studio. On stock Windows without `shimu-native.exe` or `sh.exe` (or when forced via `--win-native`), `shimu.cmd` runs its embedded `.NET` C# subset (~70 core/fs/gfx/proc/hash builtins); for the full language on Windows, compile the C99 twin (`shimu-native.exe`) or use Git Bash/WSL.
- **Browser (phone, Chromebook, or any environment without local install):**
  Rename `shimu.cmd` to `shimu.html` and open it. Runs offline with a built-in JS `shimu` VM, Ed25519/SHA-256/512, live SVG canvas, and drag-and-drop sandboxed files.

## What's in the box

Five layers inside `shimu.cmd`:

1. **POSIX `sh` engine:** builtins across a sandboxed capability system (including `gfx/*` 2D pixel framebuffers, 8x8 bitmap font, BMP/PPM/ANSI, Wayland / X11 / Cocoa / Win32 / Web / TTY / Browser windowing & input, and streaming `audio/*` PCM across Linux, macOS CoreAudio, Windows `winmm.dll`, and Browser WebAudio). Runs even under `env -i PATH=""`.
2. **Embedded C99 twin:** native accelerator built on demand via `--install` or `(self/compile)`.
3. **C compiler chain:** the plain-text sources of three compilers, Stage-0 (C0), Stage-1 (C89) and Stage-2 (a C99 subset). Each one compiles the next, with no host compiler, assembler or linker. See [C compilers](#c-compilers).
4. **Windows stock bootstrap:** runs on stock Windows via built-in `.NET` (`Add-Type` C#), or delegates to `shimu-native.exe` / `sh.exe` if present.
5. **Offline HTML5 + JS Studio:** rename `shimu.cmd` to `shimu.html` and run scripts or `--md` runbooks in any browser. This engine is JavaScript and has no C compiler.

Inside the repo, [`./shimu`](shimu) simply `exec`s `/bin/sh` on `shimu.cmd` so `#!/usr/bin/env shimu` shebangs work on Unix.

### C compilers

- **Stage-0** compiles C0, a small subset of C, to `linux-x86_64` and `linux-arm64` ELF64, signed `macos-arm64` Mach-O, `windows-x86_64` PE32+ and `wasm32`. The `sh` engine and the C99 twin both contain it (`cc/compile`, `shimu-cc --stage0`).
- **Stage-1** ([`base/cc/stage1/`](base/cc/stage1/README.md)) compiles C89 to `linux-x86_64` ELF64.
- **Stage-2** ([`base/cc/stage2/`](base/cc/stage2/README.md)) is a clean-room compiler and linker for a C99 subset, with the same five targets as Stage-0. The subset has structs, unions, bitfields, `#pragma pack`, `float`, `double`, `long long`, function pointers, `va_arg`, `va_copy`, compound literals, designated initializers and `for (int i = 0; ...)`. It has no variable-length arrays, and a function cannot take or return a struct by value.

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

`dist/shimu.wasm` and `shimu.html` are two different engines for the browser. `./build.sh --wasm` compiles the C99 twin to `dist/shimu.wasm` with `zig cc`. This engine contains Stage-2, so a static page can compile C99 with it ([`src/web/03_wasm_host.js`](src/web/03_wasm_host.js) is its host). The files of this engine are in memory. The host gives them to the C code through the WASI calls, and all `fs/*` functions work on them. `fs/write` makes the parent folders that are missing. The limit for all files together is 64 MiB (option `maxFilesMB`). `shimu.html` is the JS Studio. [`src/tools/test_web_parity.mjs`](src/tools/test_web_parity.mjs) runs the same expressions in each browser engine and in the native engine, and compares each result and each error text.

### Dependency boundary

- **Core `shimu.cmd` (`v0.3.0`):** zero-dependency single file (runs on stock POSIX `sh`, stock Windows `.NET`, or any browser; optional C99 native twin via `--install`).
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
- [`src/`](src/): carrier sources (`sh`, `c`, `c0`, `win`, `web`) and build helpers (`src/tools/`) assembled by [`./build.sh`](build.sh).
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

# Compare the two browser engines with the native engine
node src/tools/test_web_parity.mjs
node src/tools/test_web_parity.mjs --wasm
```

## License

Public domain under [**The Unlicense**](docs/LICENSE).
