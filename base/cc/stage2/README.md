# `base/cc/stage2` — Clean-Room Self-Hosting Compiler for a C99 Subset

Stage-2 compiles a C99 subset and links the result itself, for four native
targets and for WebAssembly. Its own source is strict portable C89, so the
embedded Stage-1 C89 compiler of `shimu` can compile it with no host `gcc`,
`clang`, `as`, `ld`, `crt1.o`, `/usr/include` or internet.

## The C99 Subset

- **Types:** `_Bool`, `char` to `long long`, `float`, `double`, pointers,
  multi-dimensional arrays, function pointers, enums, typedefs, structs, unions,
  anonymous members, bitfields and `#pragma pack`.
- **Declarations:** declarations between statements and in `for (...)`, local
  `static`, compound literals, designated initializers (`.field`, `[index]`) and
  initializers without the inner braces.
- **Statements:** all statements of C99, with `goto` and nested `switch`.
- **Functions:** variadic functions with `va_start`, `va_arg`, `va_copy` and
  `va_end`.
- **Preprocessor:** `#include`, `#define` with parameters, `__VA_ARGS__`, `#`,
  `##` and `#if` with 64-bit arithmetic.

Stage-2 does not have:

- a function that takes or returns a struct or a union by value. Use a pointer.
  An assignment between two structs works.
- variable-length arrays and `_Complex`.
- a `long double` that is larger than `double`.
- float arithmetic or the address of an element or a member (`&a[3]`, `&s.f`) in
  a static initializer, and nested designators (`.a.b = 1`).
- the attributes `packed` and `aligned`. They are an error, so use `#pragma pack`.
  Each other `__attribute__` has no effect. This includes the ones that change
  the program, such as `mode`, `vector_size`, `cleanup` and `constructor`.
- wide string literals (`L"..."`), which are an error. A wide character (`L'a'`)
  works.
- `__func__`, `__DATE__` and `__TIME__`.
- `#pragma once`. It has no effect, so put an include guard in each header.
- the `#line` directive. The preprocessor ignores it, and also each unknown
  directive.

The compiler stops at the first error and prints the file, the line and a
message. It does not check the number of arguments in a call.

All declarations of one function must agree, also when they are in two files of
the program. If not, the compiler stops with `conflicting types for function`.
A call to a function that has no declaration uses `int` for the result, as in
C89. If a later declaration does not fit that call, the compiler also stops.
Include the header of each library function. Without `<stdlib.h>`, `malloc` on a
64-bit target gives only 32 bits of the pointer, and there is no error.

`long` has 64 bits on Linux and macOS, and 32 bits on Windows and `wasm32`. The
option `--long64` gives `wasm32` a 64-bit `long`.

## Bootstrap Chain

```text
shimu (Stage-0 C0 compiler, pure POSIX sh or C)
  -> Stage-1 C89 compiler (base/cc/stage1/, s1_gen2 == s1_gen3)
    -> Stage-2 (base/cc/stage2/, s2_gen2 == s2_gen3)
      -> native output: linux-x86_64, linux-arm64, macos-arm64, windows-x86_64
      -> wasm32 output: WASI Preview 1 command or zero-import reactor
```

`shimu --bootstrap` runs this chain on Linux x86_64 and installs `shimu-stage2`.
A host `cc` can also compile `stage2.c`. CI does that on Linux arm64, macOS arm64
and Windows x86_64, and there Stage-2 compiles itself two times to the same bytes.

[`test_stage2.shimu`](test_stage2.shimu) runs on Linux x86_64 and tests the
result:

- Stage-2 compiles all of `shimu.c`, and the new `shimu-native` runs.
- Stage-2 compiles itself to a module `W1`. In Node, `W1` compiles the same source
  to `W2`, and `W2` compiles it to `W3`. The three modules have the same bytes.

## WebAssembly

`--target wasm32` writes one of two kinds of module.

- **WASI Preview 1 command (default):** it exports `_start`, `memory` and the C
  functions that `main` can reach. It imports only the `wasi_snapshot_preview1`
  functions that it uses. The runtime has `printf`, files, `malloc` and `exit`.
- **Reactor (`--reactor`, or `"preamble" false` in `cc/compile`):** a library
  module with zero imports. It exports `memory` and all C functions. The runtime
  has the memory and string functions, `malloc`, `qsort`, `strtol` and
  `snprintf`, and no files.

In both kinds of module, a function that is `static` or variadic, has more than 8
parameters or has a name with a leading `_` is not in the exports.

An export uses `i64` for a 64-bit integer, `f32` for `float`, `f64` for `double`
and `i32` for each other type. In JavaScript an `i64` is a `BigInt`, as in
`add64(1n, 2n)`, and the result of a `void` function is 0. An integer result is
always signed. `v >>> 0` gives the value of an `unsigned int`, and
`BigInt.asUintN(64, v)` gives the value of an `unsigned long long`.

Both kinds of module have a stack of 256 KiB for the local variables. A program
that needs more stops with a trap. The static data and the stack of a reactor
must fit in 8 MiB, and its memory stops at 16 MiB. `malloc` can grow the memory,
so a JavaScript host must read `memory.buffer` again after a call.

In `printf` and `snprintf` of this runtime, `%e` and `%g` print the same text as
`%f`. A value of 1e18 or more prints with an exponent.

In `<math.h>`, `fabs`, `ceil`, `floor`, `trunc` and `sqrt` are small C helpers
around the hardware opcodes `f64.abs`, `f64.ceil`, `f64.floor`, `f64.trunc` and
`f64.sqrt`. The compiler does not put them inline, so each use is a function call.
`fmod`, `sin`, `cos`, `tan`, `atan` and `atan2` are software. The other functions
of `<math.h>`, such as `pow` and `exp`, have no `wasm32` version, and a call to
one is an error.

`build.sh` puts this backend into `shimu.c` too, so `shimu-native` and
`dist/shimu.wasm` compile C99 in the process:

```text
(cc/compile src (map "target" "wasm32" "c99" true))                     WASI command
(cc/compile src (map "target" "wasm32" "c99" true "preamble" false))    reactor
```

Here the compiler cannot open files. It has only its built-in headers, which are
`inttypes.h`, `limits.h`, `math.h`, `stdarg.h`, `stdbool.h`, `stddef.h`,
`stdint.h`, `stdio.h`, `stdlib.h` and `string.h`. The limits are 512 KiB of
source, 4 MiB of output and 64 MiB of memory for the compiler.

## Architecture

- **`s2.h`**: Shared types, tokens, symbols, 28-opcode target-independent
  stack-machine IR, relocations, and dynamic import table.
- **`s2_pp.c`**: C99 preprocessor (`#include`, `#define` object/function/variadic
  `__VA_ARGS__`, `#`, `##`, Blue Paint hide sets, `#if`/`#elif`, `#pragma pack`).
- **`s2_lex.c`**: C99 lexer + software IEEE-754 float/double literal parser.
- **`s2_type.c`**: C99 type system (structs, unions, anonymous nested aggregates,
  bitfields, `#pragma pack`, enums, typedefs, multi-dim arrays, function pointers,
  LP64 for Linux/macOS, LLP64 for Windows x64 and ILP32 for `wasm32`).
- **`s2_parse.c`**: Recursive-descent C99 parser -> stack-machine IR (`for (type ...)`,
  mixed decls, compound literals, designated `.field` and `[idx]` initializers,
  `switch`, `do/while`, `goto`, local `static`, `sizeof`, `offsetof`, variadics).
- **`s2_x64.c`**: x86_64 stack-machine backend (System V AMD64 + Microsoft x64 ABI).
- **`s2_arm64.c`**: AArch64 stack-machine backend (Linux AAPCS64 + Darwin AAPCS64).
- **`s2_elf.c`**: Direct Linux ELF64 emitter (`linux-x86_64` & `linux-arm64`):
  dynamic `PT_INTERP`/`PT_DYNAMIC`/`R_*_GLOB_DAT` (`libc.so.6`, zero `ld`/`as`/`crt1.o`)
  and `--static` W^X syscall ELF64.
- **`s2_macho.c`**: Direct Apple Silicon `macos-arm64` PIE Mach-O 64 emitter
  (`LC_LOAD_DYLIB /usr/lib/libSystem.B.dylib`, `LC_DYLD_INFO_ONLY` rebase+bind,
  `LC_MAIN`, pure-C SHA-256 ad-hoc `LC_CODE_SIGNATURE` — zero Xcode/ld64/codesign).
- **`s2_pe.c`**: Direct Windows `windows-x86_64` PE32+ `.exe` emitter with
  automatic multi-DLL Import Directory (`KERNEL32.dll`, `msvcrt.dll`, `USER32.dll`,
  `GDI32.dll`, `WS2_32.dll`, `ADVAPI32.dll` — zero MSVC/MinGW/link.exe).
- **`s2_wasm.c`**: `wasm32` backend and module writer. Each C function has the
  type `() -> (i64)` inside the module, with its arguments on a stack in linear
  memory. An exported function gets a wrapper with `i32`, `i64`, `f32` and `f64`.
- **`s2_wasi_rt.c`**: Built-in headers and C runtime for `wasm32`, as C source
  text. The core part has zero imports and serves both kinds of module. The WASI
  part (files, `printf`, start code) is only for a command.
- **`s2_main.c`**: Command line, memory limits, relocations, and the search for the
  functions that the program can reach.
- **`sysroot/`**: 40 compact, ABI-exact clean C99/POSIX/Win32 headers (zero GNU
  header extensions; lets Stage-2 compile `shimu.c` even without `/usr/include`).
- **`stage2.c`**: Unity entry point compiling in one shot under Stage-1, Stage-2, or `cc`.
