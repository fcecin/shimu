# `ext/tools/cesh` — CES Shell Client

Builds the portable [`cesh`](https://github.com/fcecin/ces) CLI client from the pinned upstream commit (`-DCES_CLIENT_ONLY=ON`) into Shimu's managed extension data directory (`~/.shimu/ext/_data/cesh/`).

## Prerequisites

- `git`
- `cmake` 3.28+ (`ninja` optional, used automatically when present)
- C++20 compiler (via `ext/compilers/cxx`)
- Boost 1.83+ (`log`, `log_setup`):
  - **Debian/Ubuntu:** `sudo apt install libboost-log-dev`
  - **Alpine:** `apk add boost-dev`
  - **macOS:** `brew install boost`
  - **FreeBSD:** `pkg install boost-libs`
  - **Windows (MSYS2 UCRT64):** `pacman -S mingw-w64-ucrt-x86_64-boost`
  - **Windows (MSVC):** install Boost 1.83+ and set `BOOST_ROOT`

All other C++ dependencies (`cryptopp`, `secp256k1`, `CLI11`, `minx`) are fetched automatically by CMake.

## Quickstart

```sh
# Clone pinned fcecin/ces commit and build cesh for this platform
./shimu -x ext install cesh

# Inspect build status and version
./shimu -x ext info cesh

# Run cesh directly (inherits terminal, stdin, stdout, stderr)
./shimu -x ext run cesh --version
./shimu -x ext run cesh --help
./shimu -x ext run cesh --server ces.pubcom.org:53830 ping
```

The CLI forwards every argument after `cesh` directly to the built binary with `inherit_tty: true`. `cesh` retains control over its own wallet, proxy, server selection, and prompts.

To rebuild after bumping `CESH_REF` in `ext/tools/cesh/ext.shimu`, remove `~/.shimu/ext/_data/cesh/build/cesh` (or `~/.shimu/ext/_data/cesh/build/cesh.exe` on Windows) and re-run `./shimu -x ext install cesh` (keeps the cloned source and CMake dependency cache while fetching the pinned commit and rebuilding).

## From a script

```shimu
(load "ext/lib.shimu")
(def info (ext/invoke "cesh" "info"))
(def r (ext/invoke "cesh" "run" (list "--quiet" "--server" "ces.pubcom.org:53830" "ping")))
(when (!= (get r "code") 0) (error (get r "err")))
(println (get (json/parse (get r "out")) "serverPublicKey"))
```

`run` takes an argument list and an optional [`proc/run` options map](../../../docs/DOCS.md). It returns `{code, out, err}` by default; pass `(map "inherit_tty" true)` for an interactive session.
