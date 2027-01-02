# `shivm`

A sealed, 30-opcode, zero-dependency, syntax-free virtual machine (`shivm/0`) with **growable 16 MiB → ~2 GiB linear memory** (`SYS 7: MEM_GROW`) that cold-boots from pure POSIX `/bin/sh`, degrades seamlessly on `noexec`/read-only systems (`awk`/`js`/`sh`), accelerates violently with zero-`cc` native x86_64 ELF / bare-metal AOT / WebAssembly 1.0 / AArch64 ELF64 compilers, self-hosts its own assembler, peephole optimizer, and 29-line ontogenic PEG compiler-compiler, and proves a complete **zero-`cc` Ouroboros** (`dash` → native x86_64 ELF → `svasm` → `peg2 == peg3` → `c89` → `shivm` running inside `shivm`).

Zero CES bindings. Zero imports from `../src/`.

## Quick Start

```sh
sh genesis.sh                 # Full 9-stage zero-cc genesis (sh -> ELF -> svasm -> peg -> Lisp/Lisp-Tcl/C0/C89 -> AOT + WASM + Ouroboros + peephole + manifest + ARM64)
sh shivm build/fib_lisp.svm   # Auto-degrading launcher (elf -> c -> awk -> js -> sh; or --carrier=aot|wasm)
sh pack/bundle.sh             # Builds single-file drop-anywhere bundle (build/shivm-one)
sh tests/test_noexec.sh       # Verifies read-only / noexec / stripped-PATH auto-degradation
sh tests/test_conformance.sh  # 304 conformance & trap-parity checks across 8 host carriers
sh tests/test_langs.sh        # Language feature, diagnostics, launcher & browser ESM checks
sh tests/test_regressions.sh  # Audit regression suite (sandbox, parser parity, scoping, Ouroboros)
node tests/fuzz_diff.js       # 1,000-case differential fuzzer across C(ASan), ELF, JS, awk, and sh
node tests/fuzz_boosters.js   # 300-case differential fuzzer across C(ASan), AOT x86_64, and WASM32
```

## Layout

- [DESIGN.md](DESIGN.md) — Sealed `shivm/0` ISA (`0..29`, `SYS 0..7`, 16 MiB → ~2 GiB growable linear memory, strict trap & sandbox contract)
- [core/](core/) — Sealed minimal carriers: [shivm.sh](core/shivm.sh) (POSIX `sh`), [shivm.c](core/shivm.c) (C99), [shivm.js](core/shivm.js) (Node)
- [carriers/](carriers/) — Guaranteed `noexec`/Windows/WASM/Browser carriers: [shivm.awk](carriers/shivm.awk), [shivm.ps1](carriers/shivm.ps1), [shivm_wasm.js](carriers/shivm_wasm.js), [shivm_browser.js](carriers/shivm_browser.js)
- [boosters/](boosters/) — Zero-`cc` native & WASM compilers written in `shivm/0`: [gen_elf_x86_64.sva](boosters/gen_elf_x86_64.sva), [gen_elf_arm64.sva](boosters/gen_elf_arm64.sva) *(statically verified via strict ARMv8-A decoder)*, [aot_x86_64.sva](boosters/aot_x86_64.sva), [gen_wasm32.sva](boosters/gen_wasm32.sva)
- [seed/](seed/) — Self-hosted assembler ([svasm.sva](seed/svasm.sva), [svasm.sh](seed/svasm.sh)), peephole optimizer ([peephole.sva](seed/peephole.sva)), & 29-line ontogenic PEG compiler-compiler ([peg.g](seed/peg.g), [runtime.sva](seed/runtime.sva)) with `line:col` diagnostics & lexical scoping
- [langs/](langs/) — Peer grammars above the seed: [lisp.g](langs/lisp.g), [lisp_tcl.g](langs/lisp_tcl.g) (4-syntax C0 + Lisp + Tcl + verbatim prose), [ltcl_manifest.g](langs/ltcl_manifest.g), [c0.g](langs/c0.g), [c89.g](langs/c89.g)
- [examples/](examples/) — [fib.lisp](examples/fib.lisp), [demo.ltcl](examples/demo.ltcl), [multisyntax.ltcl](examples/multisyntax.ltcl), [fib.c0](examples/fib.c0), [shivm_in_c.c](examples/shivm_in_c.c) (hardened `shivm/0` VM in C89), [browser_demo.html](examples/browser_demo.html)
- [pack/bundle.sh](pack/bundle.sh) — Single-file drop-anywhere `shivm-one` packager
- [tests/](tests/) — [test_isa.sva](tests/test_isa.sva), [test_conformance.sh](tests/test_conformance.sh), [test_noexec.sh](tests/test_noexec.sh), [test_langs.sh](tests/test_langs.sh), [test_regressions.sh](tests/test_regressions.sh), [verify_arm64_elf.js](tests/verify_arm64_elf.js), [fuzz_diff.js](tests/fuzz_diff.js), [fuzz_boosters.js](tests/fuzz_boosters.js)
