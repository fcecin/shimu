# `base/cc/stage1` - Self-Hosted Stage-1 C89 Bootstrap Compiler

Our clean-room Stage-1 C89-to-Linux-x86_64 ELF64 compiler, written in C0 so
`shimu`'s built-in zero-GCC Stage-0 compiler (`shimu --cc --stage0`) compiles it
directly into a static W^X Linux x86_64 ELF64 binary with zero host `gcc`,
`clang`, `as`, `ld`, or `/usr/include`.

## Role in the Bootstrap Chain

```
shimu (Stage-0 built-in C0 compiler, zero host toolchain)
  └── compiles base/cc/stage1/stage1.c0
        └── stage1 (static W^X ELF64)
              + base/cc/stage1/sysroot/ (24 freestanding C89/POSIX headers)
              + base/cc/stage1/s1_libc.c (raw Linux x86_64 syscall C runtime)
              └── compiles full C89 programs with zero host GCC, for example
                  our Stage-2 C99-subset compiler (base/cc/stage2/) and
                  upstream TinyCC (ext/compilers/tcc/ext.shimu)
```

## Files

- [`stage1.c0`](stage1.c0): C89 preprocessor (object & function-like macros,
  `#` stringification, `##` token pasting, C89 Blue Paint hide sets, chained
  macro calls, `#if`/`#elif`/`#ifdef`/`#ifndef`/`#else`/`#endif`, `#include`),
  lexer, full C89 type system (structs, unions, anonymous nested aggregates,
  enums, typedefs, multi-dimensional arrays, function pointers), direct x86_64
  + SSE2 code generator, `_start`/`_s1_syscall`/`_s1_setjmp`/`_s1_longjmp`
  runtime stubs, and W^X static ELF64 linker/writer.
- [`s1_libc.c`](s1_libc.c): Clean-room freestanding Linux x86_64 C89/POSIX
  runtime over `_s1_syscall` (file I/O, buffered `FILE*`, `malloc`/`realloc`/
  `free` over `mmap`, `snprintf`/`vfprintf`, `strtod`/`strtoll`, `qsort`,
  `getenv`, `time`, `stat`, `dlfcn`/`glob` stubs).
- `sysroot/`: Freestanding C89/POSIX headers matching `s1_libc.c` and Stage-1's
  uniform 8-byte stack ABI (`stdarg.h`, `setjmp.h`, etc.).
- [`test_stage1.shimu`](test_stage1.shimu): Self-test verifying zero-GCC
  Stage-0 compilation of `stage1.c0` and full C89 + `s1_libc.c` execution.

## Usage

```sh
# 1. Build Stage-1 with shimu's built-in Stage-0 compiler (zero host GCC)
shimu --deny c-compiler --cc --stage0 base/cc/stage1/stage1.c0 -o /tmp/stage1

# 2. Compile a freestanding C89 program using Stage-1 + s1_libc.c
/tmp/stage1 -I base/cc/stage1/sysroot base/cc/stage1/s1_libc.c prog.c -o /tmp/prog

# 3. Run the Stage-1 test suite
shimu base/cc/stage1/test_stage1.shimu
```

## Boundaries

- `base/cc/stage1/` contains **only** our own clean-room code; no third-party
  compilers or libraries are vendored here.
- Our own Stage-2 compiler lives in [`base/cc/stage2/`](../stage2/README.md).
  `shimu --bootstrap` builds it with this Stage-1 compiler.
- Upstream TinyCC source fetching and the self-host build of TinyCC live strictly in
  [`ext/compilers/tcc/`](../../../ext/compilers/tcc/README.md) (`ext/ -> base/ -> core`).
