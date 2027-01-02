# `shivm` — Minimal Universal Seed VM & Genesis Ladder

`shivm` is a 30-opcode, zero-dependency, syntax-free virtual machine (`shivm/0`) designed to:

1. **Cold-boot anywhere with zero prerequisites:** from pure POSIX `/bin/sh` (`dash`/`bash`/`busybox ash`), POSIX `awk` (`mawk`/`gawk`/`busybox awk` — zero `chmod +x`, zero writable disk), Node.js, offline Browser ES Modules, stock Windows PowerShell/.NET, or C99 — all 100% bit-exact.
2. **Degrade gracefully OR accelerate violently:** auto-dispatches from zero-`cc` native static ELF (plus bare-metal `x86_64` AOT and WebAssembly 1.0 `.wasm` compilers) down to `c` → `awk` → `js` → pure POSIX `sh` under `noexec` or read-only filesystems.
3. **Eliminate the Translucent Floor:** a self-hosted 29-line PEG compiler-compiler (`peg2 == peg3`) generates **Shimu-Lisp**, **Lisp-Tcl** (4-syntax with embedded C0 and verbatim prose), **C0**, **C89** (compiling `shivm` in C89 to run inside `shivm`), and static toolchain manifest extractors as equal peer grammars above `shivm` with zero hardcoded parsers in the VM.

Zero CES bindings. Zero imports from `../src/`.

---

## 1. Stratified Layout

```text
shivm/
├── shivm                # Auto-degrading launcher (elf -> c -> awk -> js -> sh; plus --carrier=aot|wasm)
├── genesis.sh           # Full 9-stage sealed-box zero-cc genesis verification
├── core/                # SEALED & MINIMAL: reference shivm.sh, shivm.c (C99), shivm.js (Node)
├── carriers/            # Guaranteed noexec / Windows / WASM / Browser carriers
│                        #   (shivm.awk, shivm.ps1, shivm_wasm.js, shivm_browser.js)
├── boosters/            # Zero-cc native & WASM compilers written in shivm/0
│                        #   (gen_elf_x86_64.sva, gen_elf_arm64.sva, aot_x86_64.sva, gen_wasm32.sva)
├── seed/                # Self-hosted assembler (svasm.sva, svasm.sh), peephole optimizer (peephole.sva),
│                        #   and 29-line self-hosted PEG seed (peg.g, peg0.sva, runtime.sva)
├── langs/               # Peer grammars grown above seed (lisp.g, lisp_tcl.g, ltcl_manifest.g, c0.g, c89.g)
├── examples/            # Demo programs (fib.lisp, demo.ltcl, multisyntax.ltcl, fib.c0, shivm_in_c.c, browser_demo.html)
├── tests/               # Conformance, noexec, lang, audit regressions, ARM64 verifier, and differential fuzzers
└── pack/                # Single-file drop-anywhere bundle packager (bundle.sh -> build/shivm-one)
```

---

## 2. `shivm/0` Sealed Machine Model

- **Word size:** signed 32-bit two's complement (`i32`, `-2147483648..2147483647`), wrapping on `ADD`, `SUB`, `MUL`.
- **Division:** truncating toward zero; `INT32_MIN / -1 == INT32_MIN`, `INT32_MIN % -1 == 0`; division/modulo by `0` traps (`exit 2`).
- **Shifts:** shift amount masked `& 31`; `SHR` is logical (unsigned) right shift.
- **Bytecode image format (`.svm`):** `SHIV0 <count> <i32>...` separated by ASCII whitespace (`' '`, `\t`, `\r`, `\n`) and `#...\n` line comments. `<count>` is strict non-negative decimal (`0..CODE_MAX`, no wrapping); words wrap mod `2^32` into signed `i32`. Embedded NUL bytes, malformed tokens, truncated images, and trailing garbage trap (`exit 2`).
  - `CODE_MAX`: `4,194,304` words (`core/shivm.c`, `core/shivm.sh`, `core/shivm.js`, `carriers/shivm.awk`, `carriers/shivm.ps1`, `carriers/shivm_browser.js`, `boosters/gen_elf_x86_64.sva`, `boosters/gen_elf_arm64.sva`, `boosters/gen_wasm32.sva`), `262,144` words (`boosters/aot_x86_64.sva`), `131,072` words (`examples/shivm_in_c.c`).
- **Linear memory (`MEM[]`):** **16 MiB** initial (`16777216` bytes, `256` × 64 KiB pages), **growable dynamically via `SYS 7: MEM_GROW`** up to **`0x7fff0000`** (`2,147,418,112` bytes ≈ **2 GiB**, `32,767` pages) — zero-initialized, byte-addressed (`LD8`/`ST8`), little-endian 32-bit words (`LD32`/`ST32`), backed by `realloc` (C99), Linux `mmap`+`mremap(MREMAP_MAYMOVE)` (x86_64/arm64 ELF & AOT), native WebAssembly `memory.grow` (WASM32), `Uint8Array`/`byte[]` (JS/Browser/PS1), and sparse variables (SH/AWK). *(Nested `examples/shivm_in_c.c` allocates 8 MiB inside its outer 16 MiB host and reports `8388608` via `SYS 6`.)*
- **Stacks:** data stack `S[]` (`4096` cells) and return stack `R[]` (`4096` cells) — underflow and overflow trap fail-closed (`exit 2`) on every carrier.
- **Paths (`SYS 3`/`4`):** max `1023` bytes (`PATH_MAX = 1024` including NUL); empty paths, embedded NUL bytes, OOB slices, directories, and I/O errors return `-1` without aborting the VM.
- **Determinism:** 100% deterministic pure function of `.svm` + stdin/args/files.
- **Sandbox CLI flags:**
  - `--no-fs`, `--ro-fs`, `--max-steps N` (strict unsigned decimal, `--` option terminator): enforced identically across `core/shivm.c`, `core/shivm.sh`, `core/shivm.js`, `carriers/shivm.awk`, `carriers/shivm.ps1`, `boosters/gen_elf_x86_64.sva`, `boosters/gen_elf_arm64.sva`, and `pack/bundle.sh`.
  - `--no-fs`, `--ro-fs`: enforced in `carriers/shivm_wasm.js` (`--max-steps` fails closed with `exit 2`).
  - `--carrier=aot` (`boosters/aot_x86_64.sva`): bare-metal standalone ELF without host sandbox wrapper — launcher fails closed (`exit 2`) if `--no-fs`, `--ro-fs`, or `--max-steps` are requested. Note also that AOT `JMP`/`JZ`/`CALL`/`ICALL`/`RET` targets must be instruction-head PCs.
- **Platform verification notes:** `x86_64` ELF, `x86_64` AOT, `WASM32`, C99 (ASan/UBSan), Node/Browser ESM, `mawk`/`busybox awk`, and `dash`/`bash`/`busybox sh` are all runtime-verified and differentially fuzzed on Linux `x86_64`. `boosters/gen_elf_arm64.sva` is statically verified via `readelf` + strict bit-level ARMv8-A decoding (`tests/verify_arm64_elf.js`), not yet executed on physical AArch64 hardware.

## 3. Instruction Set (`0..29`)

| Op | Name | Stack Effect | Semantics |
|---:|---|---|---|
| `0` | `HALT` | `( code -- )` | Terminate VM with status `code & 255` |
| `1` | `PUSH imm` | `( -- imm )` | Push `CODE[pc++]` |
| `2` | `DUP` | `( a -- a a )` | Duplicate TOS |
| `3` | `DROP` | `( a -- )` | Discard TOS |
| `4` | `SWAP` | `( a b -- b a )` | Swap top two cells |
| `5` | `OVER` | `( a b -- a b a )` | Copy second cell to top |
| `6` | `ADD` | `( a b -- a+b )` | 32-bit wrapping add |
| `7` | `SUB` | `( a b -- a-b )` | 32-bit wrapping subtract |
| `8` | `MUL` | `( a b -- a*b )` | 32-bit wrapping multiply |
| `9` | `DIV` | `( a b -- q )` | Signed 32-bit truncating quotient |
| `10` | `MOD` | `( a b -- r )` | Signed 32-bit remainder |
| `11` | `LT` | `( a b -- 0\|1 )` | Signed `a < b ? 1 : 0` |
| `12` | `EQ` | `( a b -- 0\|1 )` | `a == b ? 1 : 0` |
| `13` | `BAND` | `( a b -- a&b )` | Bitwise AND |
| `14` | `BOR` | `( a b -- a\|b )` | Bitwise OR |
| `15` | `BXOR` | `( a b -- a^b )` | Bitwise XOR |
| `16` | `SHL` | `( a b -- a<<(b&31) )` | Shift left |
| `17` | `SHR` | `( a b -- (u32)a>>(b&31) )` | Logical shift right |
| `18` | `LD8` | `( addr -- u8 )` | Load unsigned byte `MEM[addr]` (`0..255`) |
| `19` | `ST8` | `( addr val -- )` | Store `val & 255` into `MEM[addr]` |
| `20` | `LD32` | `( addr -- i32 )` | Load little-endian `i32` from `MEM[addr..+3]` |
| `21` | `ST32` | `( addr val -- )` | Store little-endian `i32` to `MEM[addr..+3]` |
| `22` | `JMP target` | `( -- )` | `pc = CODE[pc]` |
| `23` | `JZ target` | `( cond -- )` | `t = CODE[pc++]; if (cond == 0) pc = t` |
| `24` | `CALL target` | `( -- )` | `t = CODE[pc++]; R.push(pc); pc = t` |
| `25` | `RET` | `( -- )` | `pc = R.pop()` |
| `26` | `TOR` | `( a -- ) R:( -- a )` | Move TOS to return stack |
| `27` | `FROMR` | `( -- a ) R:( a -- )` | Move return-stack top to data stack |
| `28` | `ICALL` | `( target -- ) R:( -- pc )` | Indirect call to code address `target` |
| `29` | `SYS` | `( args... sysno -- res )` | Minimal host I/O |

## 4. Minimal Host I/O & Memory (`SYS 0..8`)

| `sysno` | Name | Stack Effect | Semantics |
|---:|---|---|---|
| `0` | `GETC` | `( 0 -- byte\|-1 )` | Read 1 byte from stdin (`-1` on EOF) |
| `1` | `PUTC` | `( byte 1 -- 0 )` | Write 1 raw byte (`0..255`) to stdout |
| `2` | `ERRC` | `( byte 2 -- 0 )` | Write 1 raw byte (`0..255`) to stderr |
| `3` | `READ_FILE` | `( path_p path_n dst_p max_n 3 -- n\|-1 )` | Read up to `max_n` bytes into `MEM[dst_p..]` (`-1` on dir/error/`--no-fs`) |
| `4` | `WRITE_FILE` | `( path_p path_n src_p src_n 4 -- n\|-1 )` | Write `MEM[src_p..+src_n]` to file (`-1` on dir/error/`--no-fs`/`--ro-fs`) |
| `5` | `ARG` | `( idx dst_p max_n 5 -- len\|-1 )` | Copy CLI arg `idx` (`0` = first arg after `.svm`) |
| `6` | `MEM_SIZE` | `( 6 -- cur_bytes )` | Query current linear memory size in bytes (`16777216` initial) |
| `7` | `MEM_GROW` | `( delta_pages 7 -- new_bytes\|-1 )` | Grow linear memory by `delta_pages * 65536` zeroed bytes (up to `0x7fff0000` ≈ 2 GiB); `0` queries size; `< 0`/cap/OOM returns `-1` |
| `8` | `HOST_OP` | `( op req_p req_n resp_p resp_max 8 -- resp_len\|-1 )` | Optional embedder host extension callback (zero env vars; defaults to `-1` in standalone `shivm/`) |
