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
3. **Stage-0 -> Stage-1 C89 -> Stage-2 C99 self-hosting compiler chain:** Stage-0 compiles C0 directly to `linux-x86_64` ELF64, `linux-arm64` ELF64, signed `macos-arm64` Mach-O, standalone `windows-x86_64` PE32+ `.exe`, and `wasm32` WASI Preview 1 `.wasm` with zero host tools. `--bootstrap` runs the full 6-stage zero-GCC chain from embedded plain-text sources (`base/cc/stage1/` + `base/cc/stage2/`): compiles Stage-1 C89 (`s1_gen2 == s1_gen3` fixpoint) -> compiles Stage-2 C99 + direct ELF64/Mach-O/PE32+ linkers (`s2_gen2 == s2_gen3` bit-exact SHA-256 fixpoint) -> smoke-tests C99 (`for`-init, compound literals, bitfields, `va_copy`, `qsort`, `double`, `bswap32`) -> installs `shimu-stage2` + 40-header cross-OS ABI sysroot (also wired into `shimu --cc --stage2` / `--stage1` and sealed-box offline `shimu-native` compilation!).
4. **Windows stock bootstrap:** runs on stock Windows via built-in `.NET` (`Add-Type` C#), or delegates to `shimu-native.exe` / `sh.exe` if present.
5. **Offline HTML5 + JS Studio:** rename `shimu.cmd` to `shimu.html` and run scripts or `--md` runbooks in any browser.

Inside the repo, [`./shimu`](shimu) simply `exec`s `/bin/sh` on `shimu.cmd` so `#!/usr/bin/env shimu` shebangs work on Unix.

### Dependency boundary

- **Core `shimu.cmd` (`v0.2.2`):** zero-dependency single file (runs on stock POSIX `sh`, stock Windows `.NET`, or any browser; optional C99 native twin via `--install`).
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

# Compile C0 without a host C compiler (or full C via auto-FTLC fast path with transparent GCC/Clang fallback)
shimu-cc hello.c -o hello
shimu-cc --target wasm32 hello.c -o hello.wasm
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
- [`base/`](base/README.md): bundled libraries ([`lib/`](base/lib/README.md)), commands ([`cmd/`](base/cmd/)), retro VMs ([`vm/`](base/vm/README.md)), and language runtimes ([`lang/`](base/lang/README.md)).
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
```

## License

Public domain under [**The Unlicense**](docs/LICENSE).
