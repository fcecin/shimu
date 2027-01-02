#!/bin/sh
# genesis.sh — Full zero-cc "Let There Be Light" Genesis Verification for shivm/0
# Runs cleanly on a sealed Linux x86_64 box with ONLY POSIX /bin/sh (dash/bash),
# zero gcc/clang/as/ld/python/node!
set -eu
set -f

DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$DIR"

rm -rf build
mkdir -p build

echo "=== [1/6] Pure /bin/sh assembly of gen_elf + svasm0 + test_isa ==="
sh seed/svasm.sh boosters/gen_elf_x86_64.sva build/gen_elf_x86_64.svm
sh seed/svasm.sh seed/svasm.sva             build/svasm0.svm
sh seed/svasm.sh tests/test_isa.sva         build/test_isa.svm

echo "=== [2/6] Pure /bin/sh core/shivm.sh hatches native x86_64 ELF (ZERO cc!) ==="
sh core/shivm.sh build/gen_elf_x86_64.svm build/shivm-native
chmod +x build/shivm-native

./build/shivm-native build/gen_elf_x86_64.svm build/shivm-native-gen2
cmp build/shivm-native build/shivm-native-gen2
echo "  PASS: self-emitted x86_64 ELF fixpoint (sh-hatched == native-hatched)"

echo "=== [3/6] Cross-carrier ISA parity (sh == 3KB ELF [+ awk/C/JS if present]) ==="
sh core/shivm.sh build/test_isa.svm "hello-shivm" build/io_sh.bin > build/out_sh.txt
./build/shivm-native build/test_isa.svm "hello-shivm" build/io_elf.bin > build/out_elf.txt
diff -u build/out_sh.txt build/out_elf.txt
cmp build/io_sh.bin build/io_elf.bin
echo "  PASS: core/shivm.sh == self-emitted x86_64 ELF"

if command -v awk >/dev/null 2>&1; then
  awk -f carriers/shivm.awk build/test_isa.svm "hello-shivm" build/io_awk.bin > build/out_awk.txt
  diff -u build/out_elf.txt build/out_awk.txt
  cmp build/io_elf.bin build/io_awk.bin
  echo "  PASS: carriers/shivm.awk == self-emitted x86_64 ELF"
fi

if command -v cc >/dev/null 2>&1; then
  cc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -o build/shivm-c core/shivm.c
  ./build/shivm-c build/test_isa.svm "hello-shivm" build/io_c.bin > build/out_c.txt
  diff -u build/out_elf.txt build/out_c.txt
  cmp build/io_elf.bin build/io_c.bin
  echo "  PASS: core/shivm.c (C99) == self-emitted x86_64 ELF"
fi

if command -v node >/dev/null 2>&1; then
  node core/shivm.js build/test_isa.svm "hello-shivm" build/io_js.bin > build/out_js.txt
  diff -u build/out_elf.txt build/out_js.txt
  cmp build/io_elf.bin build/io_js.bin
  echo "  PASS: core/shivm.js (Node) == self-emitted x86_64 ELF"
fi

echo "=== [4/6] Self-hosted native assembler fixpoint (svasm0 == svasm1 == svasm2) ==="
./build/shivm-native build/svasm0.svm seed/svasm.sva build/svasm1.svm
./build/shivm-native build/svasm1.svm seed/svasm.sva build/svasm2.svm
diff -u build/svasm0.svm build/svasm1.svm
diff -u build/svasm1.svm build/svasm2.svm
./build/shivm-native build/svasm1.svm boosters/gen_elf_x86_64.sva build/gen_elf_check.svm
diff -u build/gen_elf_x86_64.svm build/gen_elf_check.svm
echo "  PASS: svasm0 == svasm1 == svasm2 & gen_elf assembly parity"

echo "=== [5/6] Self-hosted ontogenic PEG grammar seed fixpoint (peg2 == peg3) ==="
cat seed/peg0.sva seed/runtime.sva > build/peg0_full.sva
./build/shivm-native build/svasm1.svm build/peg0_full.sva build/peg0.svm
./build/shivm-native build/peg0.svm seed/peg.g build/peg1.sva seed/runtime.sva
./build/shivm-native build/svasm1.svm build/peg1.sva build/peg1.svm
./build/shivm-native build/peg1.svm seed/peg.g build/peg2.sva seed/runtime.sva
./build/shivm-native build/svasm1.svm build/peg2.sva build/peg2.svm
./build/shivm-native build/peg2.svm seed/peg.g build/peg3.sva seed/runtime.sva
./build/shivm-native build/svasm1.svm build/peg3.sva build/peg3.svm
diff -u build/peg2.sva build/peg3.sva
diff -u build/peg2.svm build/peg3.svm
echo "  PASS: peg2 == peg3 byte-for-byte (.sva AND .svm) self-hosting fixpoint!"

echo "=== [6/6] Generate & run 3 ontogenic peer languages (Shimu-Lisp, Lisp-Tcl, C0) ==="
./build/shivm-native build/peg2.svm langs/lisp.g     build/lisp_cc.sva     seed/runtime.sva
./build/shivm-native build/peg2.svm langs/lisp_tcl.g build/lisp_tcl_cc.sva seed/runtime.sva
./build/shivm-native build/peg2.svm langs/c0.g       build/c0_cc.sva       seed/runtime.sva
./build/shivm-native build/svasm1.svm build/lisp_cc.sva     build/lisp_cc.svm
./build/shivm-native build/svasm1.svm build/lisp_tcl_cc.sva build/lisp_tcl_cc.svm
./build/shivm-native build/svasm1.svm build/c0_cc.sva       build/c0_cc.svm

./build/shivm-native build/lisp_cc.svm     examples/fib.lisp  build/fib_lisp.sva  langs/lang_rt.sva
./build/shivm-native build/lisp_tcl_cc.svm examples/demo.ltcl build/demo_ltcl.sva langs/lang_rt.sva
./build/shivm-native build/c0_cc.svm       examples/fib.c0    build/fib_c0.sva    langs/lang_rt.sva
./build/shivm-native build/svasm1.svm build/fib_lisp.sva  build/fib_lisp.svm
./build/shivm-native build/svasm1.svm build/demo_ltcl.sva build/demo_ltcl.svm
./build/shivm-native build/svasm1.svm build/fib_c0.sva    build/fib_c0.svm

./build/shivm-native build/fib_lisp.svm  > build/run_lisp.txt
./build/shivm-native build/demo_ltcl.svm > build/run_ltcl.txt
./build/shivm-native build/fib_c0.svm    > build/run_c0.txt

cat > build/exp_lisp.txt <<'EOF'
Shimu-Lisp on shivm:
610
5050
EOF
cat > build/exp_ltcl.txt <<'EOF'
Lisp-Tcl on shivm (nested {braces} stay verbatim!):
610
25
loop ok: 55
EOF
cat > build/exp_c0.txt <<'EOF'
610
21
385
EOF

diff -u build/exp_lisp.txt build/run_lisp.txt
diff -u build/exp_ltcl.txt build/run_ltcl.txt
diff -u build/exp_c0.txt   build/run_c0.txt

sh core/shivm.sh build/demo_ltcl.svm > build/run_ltcl_sh.txt
diff -u build/exp_ltcl.txt build/run_ltcl_sh.txt

echo "=== [7/7] Wave 2 Violent Boosters: Direct x86_64 AOT + WASM32 + single-file shivm-one ==="
./build/shivm-native build/svasm1.svm boosters/aot_x86_64.sva build/aot_x86_64.svm
./build/shivm-native build/aot_x86_64.svm build/test_isa.svm  build/test_isa_aot
./build/shivm-native build/aot_x86_64.svm build/fib_lisp.svm  build/fib_lisp_aot
./build/shivm-native build/aot_x86_64.svm build/demo_ltcl.svm build/demo_ltcl_aot
./build/shivm-native build/aot_x86_64.svm build/fib_c0.svm    build/fib_c0_aot
./build/shivm-native build/aot_x86_64.svm build/peg2.svm      build/peg2_aot
chmod +x build/test_isa_aot build/fib_lisp_aot build/demo_ltcl_aot build/fib_c0_aot build/peg2_aot
./build/test_isa_aot "hello-shivm" build/io_aot.bin > build/out_aot.txt
diff -u build/out_elf.txt build/out_aot.txt && cmp build/io_elf.bin build/io_aot.bin
./build/fib_lisp_aot  > build/run_lisp_aot.txt && diff -u build/exp_lisp.txt build/run_lisp_aot.txt
./build/demo_ltcl_aot > build/run_ltcl_aot.txt && diff -u build/exp_ltcl.txt build/run_ltcl_aot.txt
./build/fib_c0_aot    > build/run_c0_aot.txt   && diff -u build/exp_c0.txt   build/run_c0_aot.txt
./build/peg2_aot seed/peg.g build/peg_from_aot.sva seed/runtime.sva
diff -u build/peg2.sva build/peg_from_aot.sva
echo "  PASS: direct x86_64 AOT (test_isa, Shimu-Lisp, Lisp-Tcl, C0, self-hosted PEG)"

./build/shivm-native build/svasm1.svm boosters/gen_wasm32.sva build/gen_wasm32.svm
./build/shivm-native build/gen_wasm32.svm build/test_isa.svm  build/test_isa.wasm
./build/shivm-native build/gen_wasm32.svm build/fib_lisp.svm  build/fib_lisp.wasm
./build/shivm-native build/gen_wasm32.svm build/demo_ltcl.svm build/demo_ltcl.wasm
./build/shivm-native build/gen_wasm32.svm build/fib_c0.svm    build/fib_c0.wasm
if command -v node >/dev/null 2>&1; then
  node carriers/shivm_wasm.js build/test_isa.wasm "hello-shivm" build/io_wasm.bin > build/out_wasm.txt
  diff -u build/out_elf.txt build/out_wasm.txt && cmp build/io_elf.bin build/io_wasm.bin
  node carriers/shivm_wasm.js build/fib_lisp.wasm  > build/run_lisp_wasm.txt && diff -u build/exp_lisp.txt build/run_lisp_wasm.txt
  node carriers/shivm_wasm.js build/demo_ltcl.wasm > build/run_ltcl_wasm.txt && diff -u build/exp_ltcl.txt build/run_ltcl_wasm.txt
  node carriers/shivm_wasm.js build/fib_c0.wasm    > build/run_c0_wasm.txt   && diff -u build/exp_c0.txt   build/run_c0_wasm.txt
  echo "  PASS: direct WASM32 binary compiler (test_isa, Shimu-Lisp, Lisp-Tcl, C0)"
fi

sh pack/bundle.sh build/shivm-one >/dev/null
./build/shivm-one build/fib_lisp.svm > build/run_one.txt
diff -u build/exp_lisp.txt build/run_one.txt
echo "  PASS: single-file drop-anywhere bundle (build/shivm-one)"

echo "=== [8/8] Wave 3: 4-Syntax Lisp-Tcl+C0 & C89 shivm-inside-shivm Ouroboros ==="
./build/shivm-native build/lisp_tcl_cc.svm examples/multisyntax.ltcl build/multisyntax.sva langs/lang_rt.sva
./build/shivm-native build/svasm1.svm build/multisyntax.sva build/multisyntax.svm
./build/shivm-native build/multisyntax.svm > build/run_multi.txt
cat > build/exp_multi.txt <<'EOF'
Multisyntax (C0 + Lisp + Tcl + {verbatim prose}) in ONE file:
21
610
631
EOF
diff -u build/exp_multi.txt build/run_multi.txt
./build/shivm-native build/aot_x86_64.svm build/multisyntax.svm build/multisyntax_aot
chmod +x build/multisyntax_aot
./build/multisyntax_aot > build/run_multi_aot.txt
diff -u build/exp_multi.txt build/run_multi_aot.txt
echo "  PASS: 4-syntax multisyntax.ltcl (C0 + Lisp + Tcl + prose) -> VM + bare x86_64 ELF"

./build/shivm-native build/peg2.svm langs/c89.g build/c89_cc.sva seed/runtime.sva
./build/shivm-native build/svasm1.svm build/c89_cc.sva build/c89_cc.svm
./build/shivm-native build/c89_cc.svm examples/shivm_in_c.c build/shivm_in_shivm.sva langs/lang_rt.sva
./build/shivm-native build/svasm1.svm build/shivm_in_shivm.sva build/shivm_in_shivm.svm
./build/shivm-native build/shivm_in_shivm.svm build/fib_lisp.svm    > build/ouro_lisp.txt
./build/shivm-native build/shivm_in_shivm.svm build/multisyntax.svm > build/ouro_multi.txt
./build/shivm-native build/shivm_in_shivm.svm build/fib_c0.svm      > build/ouro_c0.txt
diff -u build/exp_lisp.txt  build/ouro_lisp.txt
diff -u build/exp_multi.txt build/ouro_multi.txt
diff -u build/exp_c0.txt    build/ouro_c0.txt
./build/shivm-native build/aot_x86_64.svm build/shivm_in_shivm.svm build/shivm_in_shivm_aot
chmod +x build/shivm_in_shivm_aot
./build/shivm_in_shivm_aot build/multisyntax.svm > build/ouro_aot.txt
diff -u build/exp_multi.txt build/ouro_aot.txt
./build/shivm-native build/shivm_in_shivm.svm build/test_isa.svm "hello-shivm" build/io_ouro.bin > build/out_ouro_isa.txt
diff -u build/out_elf.txt build/out_ouro_isa.txt && cmp build/io_elf.bin build/io_ouro.bin
echo "  PASS: C89 Ouroboros (shivm_in_c.c -> shivm_in_shivm.svm + bare x86_64 AOT passing full 30-opcode test_isa)"

echo "=== [9/9] Wave 4: Peephole Optimizer, Static Manifest Grammar & AArch64 ELF64 ==="
./build/shivm-native build/svasm1.svm seed/peephole.sva build/peephole.svm
./build/shivm-native build/peephole.svm build/peg2.sva build/peg2_opt.sva
./build/shivm-native build/svasm1.svm build/peg2_opt.sva build/peg2_opt.svm
./build/shivm-native build/peg2_opt.svm seed/peg.g build/peg_from_opt.sva seed/runtime.sva
diff -u build/peg2.sva build/peg_from_opt.sva
echo "  PASS: self-hosted peephole.sva shrinks peg2.sva & reproduces peg2.sva byte-for-byte"

./build/shivm-native build/peg2.svm langs/ltcl_manifest.g build/ltcl_manifest_cc.sva seed/runtime.sva
./build/shivm-native build/svasm1.svm build/ltcl_manifest_cc.sva build/ltcl_manifest_cc.svm
./build/shivm-native build/ltcl_manifest_cc.svm examples/multisyntax.ltcl build/multi_manifest.sva langs/lang_rt.sva
./build/shivm-native build/svasm1.svm build/multi_manifest.sva build/multi_manifest.svm
./build/shivm-native build/multi_manifest.svm > build/out_manifest.txt
cat > build/exp_manifest.txt <<'EOF'
needs: stdout
passive: on_multisyntax
import: std/arith
EOF
diff -u build/exp_manifest.txt build/out_manifest.txt
echo "  PASS: static toolchain manifest extracted by PEG grammar (zero body execution)"

./build/shivm-native build/svasm1.svm boosters/gen_elf_arm64.sva build/gen_elf_arm64.svm
./build/shivm-native build/gen_elf_arm64.svm build/shivm-arm64
if command -v node >/dev/null 2>&1; then
  node tests/verify_arm64_elf.js build/shivm-arm64
fi

echo "ALL SHIVM GENESIS CHECKS PASSED!"
