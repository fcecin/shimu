#!/bin/sh
# tests/test_regressions.sh — Targeted regression suite locking down every P0/P1/P2 finding
# from the 3-slice cold adversarial audit (Core/Carriers, Boosters, Seed/Grammars/Ouroboros).
set -eu
set -f
LC_ALL=C
export LC_ALL

DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$DIR"

if [ ! -x build/shivm-native ]; then sh genesis.sh >/dev/null; fi
if [ ! -x build/shivm-asan ]; then
  cc -std=c99 -O1 -g -Wall -Wextra -Werror -Wpedantic -fsanitize=address,undefined -o build/shivm-asan core/shivm.c
fi

TDIR="build/reg"
rm -rf "$TDIR" && mkdir -p "$TDIR"

CARRIERS="asan elf js awk sh"
if command -v bash >/dev/null 2>&1; then CARRIERS="$CARRIERS bash"; fi
if command -v busybox >/dev/null 2>&1; then CARRIERS="$CARRIERS bbsh bbawk"; fi

run_car() {
  _car=$1; _svm=$2; shift 2
  case $_car in
    asan)  ./build/shivm-asan -- "$_svm" "$@" ;;
    elf)   ./build/shivm-native -- "$_svm" "$@" ;;
    js)    node core/shivm.js -- "$_svm" "$@" ;;
    awk)   awk -f carriers/shivm.awk -- -- "$_svm" "$@" ;;
    sh)    dash core/shivm.sh -- "$_svm" "$@" ;;
    bash)  bash core/shivm.sh -- "$_svm" "$@" ;;
    bbsh)  busybox sh core/shivm.sh -- "$_svm" "$@" ;;
    bbawk) busybox awk -f carriers/shivm.awk -- -- "$_svm" "$@" ;;
  esac
}

expect_all() {
  _name=$1; _exp=$2; _svm=$3; shift 3
  for _c in $CARRIERS; do
    set +e
    run_car "$_c" "$_svm" "$@" > "$TDIR/${_name}_${_c}.out" 2>/dev/null
    _rc=$?
    set -e
    if [ "$_rc" -ne "$_exp" ]; then
      printf 'FAIL [%s] carrier=%s rc=%d (expected %d)\n' "$_name" "$_c" "$_rc" "$_exp" >&2
      exit 1
    fi
  done
}

echo "=== [1/7] Sandbox fail-closed & CLI injection hardening ==="
set +e
./shivm --carrier=aot --no-fs build/fib_lisp.svm >/dev/null 2>&1; _r1=$?
./shivm --carrier=aot --max-steps 10 build/fib_lisp.svm >/dev/null 2>&1; _r2=$?
./shivm --carrier=wasm --max-steps 10 build/fib_lisp.svm >/dev/null 2>&1; _r3=$?
./shivm --carrier=js --max-steps "10 evil.svm" build/fib_lisp.svm >/dev/null 2>&1; _r4=$?
./build/shivm-one --max-steps "10 evil.svm" build/fib_lisp.svm >/dev/null 2>&1; _r5=$?
./build/shivm-asan --max-steps -1 build/fib_lisp.svm >/dev/null 2>&1; _r6=$?
./build/shivm-asan --max-steps "" build/fib_lisp.svm >/dev/null 2>&1; _r7=$?
./build/shivm-asan --max-steps 99999999999999999999999 build/fib_lisp.svm >/dev/null 2>&1; _r8=$?
./build/shivm-native --max-steps 99999999999999999999999 build/fib_lisp.svm >/dev/null 2>&1; _r9=$?
set -e
for _r in $_r1 $_r2 $_r3 $_r4 $_r5 $_r6 $_r7 $_r8 $_r9; do
  [ "$_r" -eq 2 ] || { echo "FAIL: sandbox/CLI hardening check returned $_r (expected 2)"; exit 1; }
done
# Verify --carrier=wasm enforces --ro-fs and --no-fs!
printf 'ABCD' > "$TDIR/w_src.bin"
./shivm --carrier=wasm --ro-fs build/conf/ro_test.svm "$TDIR/w_src.bin" "$TDIR/w_no.bin" > "$TDIR/w_ro.out"
[ "$(cat "$TDIR/w_ro.out")" = "4B" ] && [ ! -f "$TDIR/w_no.bin" ]
./shivm --carrier=wasm --no-fs build/conf/ro_test.svm "$TDIR/w_src.bin" "$TDIR/w_no.bin" > "$TDIR/w_no.out"
[ "$(cat "$TDIR/w_no.out")" = "/B" ]
echo "  PASS: sandbox fail-closed, WASM --no-fs/--ro-fs, CLI injection & u64 overflow"

echo "=== [2/7] .svm parser parity (octal, CRLF, 2^53+1, 10^310 NaN, header wrap, NUL, magic#cmt) ==="
printf 'SHIV0 3\n1 010 0\n' > "$TDIR/oct10.svm"
printf 'SHIV0 3\n1 08 0\n' > "$TDIR/oct8.svm"
printf 'SHIV0 3\r\n1 42 0\r\n' > "$TDIR/crlf.svm"
printf 'SHIV0#hi\n3 1 7 0\n' > "$TDIR/magcmt.svm"
printf 'SHIV0\000bad 3 1 7 0\n' > "$TDIR/magnul.svm"
printf 'SHIV0 4294967299\n1 42 0\n' > "$TDIR/hdrwrap.svm"
printf 'SHIV0 3\n1 9007199254740993 0\n' > "$TDIR/big53.svm"
# 310-digit literal: 10^310 mod 2^32 == 0, must NOT become NaN or bypass bounds in awk!
_big310="1$(printf '%0310d' 0)"
printf 'SHIV0 8\n1 0 1 77 19 1 %s 20\n' "$_big310" > "$TDIR/nan_probe.svm"
# Better: push 10^310 -> LD32 -> HALT (exits 77 cleanly across ALL carriers!)
printf 'SHIV0 9\n1 0 1 77 19 1 %s 20 0\n' "$_big310" > "$TDIR/nan_probe.svm"
# SHL -1 << 31 == -2147483648 -> (val >> 31) == 1
printf 'SHIV0 9\n1 -1 1 31 16 1 31 17 0\n' > "$TDIR/shl64.svm"

expect_all oct10    10 "$TDIR/oct10.svm"
expect_all oct8      8 "$TDIR/oct8.svm"
expect_all crlf     42 "$TDIR/crlf.svm"
expect_all magcmt    7 "$TDIR/magcmt.svm"
expect_all magnul    2 "$TDIR/magnul.svm"
expect_all hdrwrap   2 "$TDIR/hdrwrap.svm"
expect_all big53     1 "$TDIR/big53.svm"
expect_all nan_probe 77 "$TDIR/nan_probe.svm"
expect_all shl64     1 "$TDIR/shl64.svm"
echo "  PASS: .svm parser & SHL parity across all carriers"

echo "=== [3/7] SYS 3/4 directory error parity (READ_FILE('.') == -1, WRITE_FILE('.') == -1) ==="
cat > "$TDIR/dir_io.sva" <<'EOF'
  PUSH 100 PUSH 46 ST8                  # "."
  PUSH 100 PUSH 1 PUSH 200 PUSH 16 PUSH 3 SYS
  PUSH -1 EQ JZ fail
  PUSH 100 PUSH 1 PUSH 200 PUSH 4 PUSH 4 SYS
  PUSH -1 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/dir_io.sva" "$TDIR/dir_io.svm"
expect_all dir_io 0 "$TDIR/dir_io.svm"
echo "  PASS: READ_FILE('.') and WRITE_FILE('.') return -1 cleanly without aborting"

echo "=== [4/7] Browser VFS prototype pollution & WASM trap exit(2) + stdout flush ==="
if command -v node >/dev/null 2>&1; then
  node --input-type=module -e '
    import { runSvmInMemory } from "./carriers/shivm_browser.js";
    // READ_FILE("toString") -> -1; WRITE_FILE("__proto__", "X") -> 1 without polluting prototype
    const toStr = "toString", proto = "__proto__";
    const w = [];
    for (let i = 0; i < toStr.length; i++) w.push(1, 100 + i, 1, toStr.charCodeAt(i), 19);
    w.push(1, 100, 1, toStr.length, 1, 200, 1, 16, 1, 3, 29); // -> -1
    w.push(1, -1, 12, 23, 999); // if != -1 trap
    for (let i = 0; i < proto.length; i++) w.push(1, 300 + i, 1, proto.charCodeAt(i), 19);
    w.push(1, 400, 1, 88, 19);
    w.push(1, 300, 1, proto.length, 1, 400, 1, 1, 1, 4, 29); // -> 1
    w.push(1, 1, 12, 23, 999);
    w.push(1, 0, 0);
    const r = runSvmInMemory(`SHIV0 ${w.length}\n${w.join(" ")}\n`);
    if (r.rc !== 0) throw new Error("unexpected rc " + r.rc);
    if (Object.getPrototypeOf(r.files) !== null) throw new Error("prototype polluted!");
    if (r.files["__proto__"][0] !== 88) throw new Error("entry not stored!");
  '
  # WASM trap: print 'Z' then divide by zero -> must exit 2 AND flush 'Z'!
  printf 'SHIV0 12\n1 90 1 1 29 3 1 1 1 0 9 0\n' > "$TDIR/wasm_trap.svm"
  ./build/shivm-native build/gen_wasm32.svm "$TDIR/wasm_trap.svm" "$TDIR/wasm_trap.wasm"
  set +e
  node carriers/shivm_wasm.js "$TDIR/wasm_trap.wasm" > "$TDIR/wasm_trap.out" 2>/dev/null
  _wrc=$?
  set -e
  [ "$_wrc" -eq 2 ] && [ "$(cat "$TDIR/wasm_trap.out")" = "Z" ]
  echo "  PASS: browser VFS prototype-safe & WASM trap exits 2 with flushed stdout"
fi

echo "=== [5/7] Boosters: AOT unreachable truncated op & strict .svm rejection ==="
printf 'SHIV0 4\n1 0 0 1\n' > "$TDIR/aot_trunc_ok.svm"
./build/shivm-native build/aot_x86_64.svm "$TDIR/aot_trunc_ok.svm" "$TDIR/aot_trunc_ok"
chmod +x "$TDIR/aot_trunc_ok"
"$TDIR/aot_trunc_ok"
printf 'SHIV0 2\nfoo bar\n' > "$TDIR/bad_tok.svm"
printf 'SHIV0 3\n1 0 0 999\n' > "$TDIR/bad_trail.svm"
for _bad in "$TDIR/bad_tok.svm" "$TDIR/bad_trail.svm" "$TDIR/hdrwrap.svm"; do
  set +e
  ./build/shivm-native build/aot_x86_64.svm "$_bad" "$TDIR/never_aot" 2>/dev/null; _ra=$?
  ./build/shivm-native build/gen_wasm32.svm "$_bad" "$TDIR/never.wasm" 2>/dev/null; _rw=$?
  set -e
  [ "$_ra" -eq 2 ] && [ "$_rw" -eq 2 ]
done
echo "  PASS: AOT & WASM32 strict .svm parser & unreachable trailing op"

echo "=== [6/7] Seed/Grammars: lrt_print INT32_MIN, C eq/rel precedence, lexical scope, peephole, prose ==="
# C89: INT32_MIN print + precedence + lexical block/for shadowing
cat > "$TDIR/c89_reg.c" <<'EOF'
int main() {
  print(-2147483647 - 1);
  print(0 == 1 < 2);
  print(1 < 2 == 2 < 1);
  int x = 10;
  {
    int x = 20;
    print(x);
  }
  print(x);
  int i = 99;
  for (int i = 0; i < 3; i = i + 1) {
    x = x + i;
  }
  print(i);
  print(x);
  return 0;
}
EOF
./build/shivm-native build/c89_cc.svm "$TDIR/c89_reg.c" "$TDIR/c89_reg.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/c89_reg.sva" "$TDIR/c89_reg.svm"
./build/shivm-native "$TDIR/c89_reg.svm" > "$TDIR/c89_reg.out"
cat > "$TDIR/c89_reg.exp" <<'EOF'
-2147483648
0
0
20
10
99
13
EOF
diff -u "$TDIR/c89_reg.exp" "$TDIR/c89_reg.out"

# Lisp: INT32_MIN print + lexical let shadowing + malformed special form rejected!
cat > "$TDIR/lisp_reg.lisp" <<'EOF'
(defn main ()
  (print -2147483648)
  (let ((x 1))
    (let ((x 2)) (print x))
    (print x)))
EOF
./build/shivm-native build/lisp_cc.svm "$TDIR/lisp_reg.lisp" "$TDIR/lisp_reg.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/lisp_reg.sva" "$TDIR/lisp_reg.svm"
./build/shivm-native "$TDIR/lisp_reg.svm" > "$TDIR/lisp_reg.out"
printf '%s\n' "-2147483648" "2" "1" > "$TDIR/lisp_reg.exp"
diff -u "$TDIR/lisp_reg.exp" "$TDIR/lisp_reg.out"
printf '(defn main () (if 1 2))\n' > "$TDIR/lisp_bad_if.lisp"
set +e
./build/shivm-native build/lisp_cc.svm "$TDIR/lisp_bad_if.lisp" "$TDIR/lisp_bad_if.sva" langs/lang_rt.sva 2>/dev/null
_lrc=$?
set -e
[ "$_lrc" -eq 2 ]

# Lisp-Tcl: verbatim backslashes in prose, CRLF, non-greedy decl with comment & ';', no prefix collision
printf 'needs alpha # trailing comment\r\nimport beta; passive gamma\r\nprose {C:\\new\\test\\}\r\n' > "$TDIR/ltcl_reg.ltcl"
./build/shivm-native build/ltcl_manifest_cc.svm "$TDIR/ltcl_reg.ltcl" "$TDIR/ltcl_m.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/ltcl_m.sva" "$TDIR/ltcl_m.svm"
./build/shivm-native "$TDIR/ltcl_m.svm" > "$TDIR/ltcl_m.out"
printf 'needs: alpha\nimport: beta\npassive: gamma\n' > "$TDIR/ltcl_m.exp"
diff -u "$TDIR/ltcl_m.exp" "$TDIR/ltcl_m.out"
./build/shivm-native build/lisp_tcl_cc.svm "$TDIR/ltcl_reg.ltcl" "$TDIR/ltcl_run.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/ltcl_run.sva" "$TDIR/ltcl_run.svm"
./build/shivm-native "$TDIR/ltcl_run.svm" > "$TDIR/ltcl_run.out"
printf 'C:\\new\\test\\' > "$TDIR/ltcl_run.exp"
diff -u "$TDIR/ltcl_run.exp" "$TDIR/ltcl_run.out"
# Prefix collision check: needs_foo is NOT a needs decl
printf 'needs_foo bar\n' > "$TDIR/ltcl_pfx.ltcl"
./build/shivm-native build/ltcl_manifest_cc.svm "$TDIR/ltcl_pfx.ltcl" "$TDIR/ltcl_pfx.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/ltcl_pfx.sva" "$TDIR/ltcl_pfx.svm"
./build/shivm-native "$TDIR/ltcl_pfx.svm" > "$TDIR/ltcl_pfx.out"
[ ! -s "$TDIR/ltcl_pfx.out" ]

# Peephole: must NOT delete multi-instruction DUP JZ line!
cat > "$TDIR/peep_reg.sva" <<'EOF'
  PUSH 1
  DUP JZ skip CALL side_effect
  DROP
skip:
  PUSH 0 HALT
side_effect:
  PUSH 89 PUSH 1 SYS DROP RET
EOF
./build/shivm-native build/peephole.svm "$TDIR/peep_reg.sva" "$TDIR/peep_reg_opt.sva"
./build/shivm-native build/svasm1.svm "$TDIR/peep_reg_opt.sva" "$TDIR/peep_reg_opt.svm"
[ "$(./build/shivm-native "$TDIR/peep_reg_opt.svm")" = "Y" ]

# svasm.sh vs svasm.sva parity: hex 0x80000000, leading-zero 010, reject dup/empty/bare-0x/bare-minus
cat > "$TDIR/asm_ok.sva" <<'EOF'
  PUSH 0x80000000
  PUSH 010
  DROP DROP PUSH 0 HALT
EOF
sh seed/svasm.sh "$TDIR/asm_ok.sva" "$TDIR/asm_sh.svm"
./build/shivm-native build/svasm1.svm "$TDIR/asm_ok.sva" "$TDIR/asm_na.svm"
diff -u "$TDIR/asm_sh.svm" "$TDIR/asm_na.svm"
for _bad_sva in ":\nPUSH 0 HALT\n" "PUSH 0x\nHALT\n" "PUSH -\nHALT\n" "a:\na:\nPUSH 0 HALT\n"; do
  printf "$_bad_sva" > "$TDIR/bad.sva"
  set +e
  sh seed/svasm.sh "$TDIR/bad.sva" "$TDIR/bad_sh.svm" 2>/dev/null; _rs=$?
  ./build/shivm-native build/svasm1.svm "$TDIR/bad.sva" "$TDIR/bad_na.svm" 2>/dev/null; _rn=$?
  set -e
  [ "$_rs" -eq 2 ] && [ "$_rn" -eq 2 ]
done
echo "  PASS: lrt_print INT32_MIN, C precedence, lexical scoping, prose verbatim, peephole, svasm parity"

echo "=== [7/7] Ouroboros shivm_in_c.c hardening (stack traps, bad images, SYS 3/4/5 sandbox escape) ==="
# Guest escape attempt: SYS 5 arg(-1) -> -1; SYS 3 read_file with dst = -2097152 -> -1
cat > "$TDIR/ouro_esc.sva" <<'EOF'
  PUSH -1 PUSH 0 PUSH 16 PUSH 5 SYS
  PUSH -1 EQ JZ fail
  PUSH 100 PUSH 46 ST8
  PUSH 100 PUSH 1 PUSH -2097152 PUSH 16 PUSH 3 SYS
  PUSH -1 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/ouro_esc.sva" "$TDIR/ouro_esc.svm"
./build/shivm-native build/shivm_in_shivm.svm "$TDIR/ouro_esc.svm"
for _otrap in "$TDIR/bad_tok.svm" "$TDIR/bad_trail.svm" build/conf/so_push.svm build/conf/su_add.svm build/conf/ro_call.svm; do
  set +e
  ./build/shivm-native build/shivm_in_shivm.svm "$_otrap" 2>/dev/null
  _orc=$?
  set -e
  [ "$_orc" -eq 2 ] || { echo "FAIL: shivm_in_shivm did not trap on $_otrap (rc=$_orc)"; exit 1; }
done
echo "  PASS: Ouroboros shivm_in_shivm.svm traps & guest sandbox isolation"

echo "=== [8/8] SYS 7 MEM_GROW across AOT x86_64, WASM32, Browser ESM, C89 & Shimu-Lisp ==="
./build/shivm-native build/aot_x86_64.svm build/conf/mem_grow.svm "$TDIR/mem_grow_aot"
chmod +x "$TDIR/mem_grow_aot"
"$TDIR/mem_grow_aot" "OK"
if command -v node >/dev/null 2>&1; then
  ./build/shivm-native build/gen_wasm32.svm build/conf/mem_grow.svm "$TDIR/mem_grow.wasm"
  node carriers/shivm_wasm.js "$TDIR/mem_grow.wasm" "OK"
  node --input-type=module -e '
    import fs from "fs";
    import { runSvmInMemory, runWasmInMemory } from "./carriers/shivm_browser.js";
    const r1 = runSvmInMemory(fs.readFileSync("build/conf/mem_grow.svm", "utf8"), { args: ["OK"] });
    const r2 = await runWasmInMemory(fs.readFileSync("'"$TDIR"'/mem_grow.wasm"), { args: ["OK"] });
    if (r1.rc !== 0 || r2.rc !== 0) throw new Error("browser mem_grow failed");
  '
fi
cat > "$TDIR/grow.c" <<'EOF'
int main() {
  int sz = mem_grow(256);
  wr32(30000000, 123456);
  print(sz);
  print(rd32(30000000));
  return 0;
}
EOF
./build/shivm-native build/c89_cc.svm "$TDIR/grow.c" "$TDIR/grow_c.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/grow_c.sva" "$TDIR/grow_c.svm"
[ "$(./build/shivm-native "$TDIR/grow_c.svm")" = "$(printf '33554432\n123456')" ]
cat > "$TDIR/grow.lisp" <<'EOF'
(defn main ()
  (let ((sz (mem-grow 256)))
    (wr32 30000000 654321)
    (print sz)
    (print (rd32 30000000))))
EOF
./build/shivm-native build/lisp_cc.svm "$TDIR/grow.lisp" "$TDIR/grow_l.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/grow_l.sva" "$TDIR/grow_l.svm"
[ "$(./build/shivm-native "$TDIR/grow_l.svm")" = "$(printf '33554432\n654321')" ]
echo "  PASS: SYS 7 MEM_GROW across AOT x86_64, WASM32, Browser ESM, C89 & Shimu-Lisp"

echo "ALL AUDIT REGRESSION TESTS PASSED!"
