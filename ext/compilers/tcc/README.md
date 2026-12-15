# `ext/compilers/tcc` - Zero-GCC Source-Bootstrapped TinyCC C99 Compiler

Builds upstream **TinyCC 0.9.28rc** (pinned commit `6b8bc7fc03fc49d4bbf85bf675b17a3eba4ff634`,
verified by SHA-256) entirely from source on Linux x86_64 with **zero host `gcc`,
`clang`, `as`, `ld`, or `ar`** (requires host C headers/CRT such as `libc6-dev`/`musl-dev`
so the resulting Stage-2 `tcc` can compile and link C99 programs):

1. Compiles `base/cc/stage1/stage1.c0` in-process via `(cc/build (map "stage0" true ...))`.
2. Fetches and SHA-256-verifies the upstream TinyCC source tarball (or uses
   `SHIMU_TCC_TARBALL=/path/to/tarball` for offline installs, still SHA-256 verified).
3. Compiles `tcc-boot` with `stage1` + `base/cc/stage1/sysroot/` + `base/cc/stage1/s1_libc.c`
   (zero host `/usr/include` required for Stage-1).
4. Builds `libtcc1.a` via `tcc-boot -ar rcs`, self-hosts Stage-2 `tcc` directly into
   `<ext_home>/_data/tcc/bin/tcc` with compiled-in `CONFIG_TCCDIR` (zero symlinks, zero wrapper
   scripts), and verifies it with a live `#include <stdio.h>` smoke compile + execute.

Core `CAP_CC` and `shimu --cc` automatically discover `<ext_home>/_data/tcc/bin/tcc` on subsequent runs.

## Usage

```sh
# Bootstrap TinyCC from pinned upstream source (zero host GCC required)
shimu ext/ext.shimu install tcc

# Verify shimu --cc automatically sees the bootstrapped compiler
shimu --cc --diagnose
```

On macOS, Windows, ARM64, or headerless Linux containers without `/usr/include/stdio.h` + `crt1.o`,
use `shimu ext/ext.shimu install zig` for a SHA-256-pinned portable C99/C++17 toolchain with bundled sysroot.
