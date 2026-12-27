# `base/cc/stage2` — Clean-Room Multi-Target Self-Hosting C99 Compiler

Our clean-room Stage-2 C99 compiler and direct native executable linker, written
in strict portable C89 so `shimu`'s embedded Stage-1 C89 compiler compiles it
with zero host `gcc`, `clang`, `as`, `ld`, `crt1.o`, `/usr/include`, or internet.

## Bootstrap Chain

```text
shimu (Stage-0 C0 compiler, pure POSIX sh or C)
  -> Stage-1 C89 compiler (base/cc/stage1/, bit-exact SHA-256 fixpoint)
    -> Stage-2 C99 compiler (base/cc/stage2/, bit-exact SHA-256 fixpoint)
      -> compiles 34,680-line shimu.c -> native shimu-native (dynamic libc.so.6)
      -> cross-emits linux-x86_64, linux-arm64, macos-arm64, windows-x86_64
```

## Architecture

- **`s2.h`**: Shared types, tokens, symbols, 28-opcode target-independent
  stack-machine IR, relocations, and dynamic import table.
- **`s2_pp.c`**: C99 preprocessor (`#include`, `#define` object/function/variadic
  `__VA_ARGS__`, `#`, `##`, Blue Paint hide sets, `#if`/`#elif`, `#pragma pack`).
- **`s2_lex.c`**: C99 lexer + software IEEE-754 float/double literal parser.
- **`s2_type.c`**: C99 type system (structs, unions, anonymous nested aggregates,
  bitfields, `#pragma pack`, enums, typedefs, multi-dim arrays, function pointers,
  LP64 for Linux/macOS and LLP64 for Windows x64).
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
- **`sysroot/`**: Compact, ABI-exact clean C99/POSIX/Win32 headers (zero GNU
  header extensions; lets Stage-2 compile `shimu.c` even without `/usr/include`).
- **`stage2.c`**: Unity entry point compiling in one shot under Stage-1, Stage-2, or `cc`.
