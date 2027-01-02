#!/bin/sh
# tests/test_conformance.sh — Positive, negative, trap-parity, and sandbox conformance suite
# Verifies bit-exact exit code + stdout parity across ALL 5 carriers:
#   C99 (ASan/UBSan), 3KB x86_64 ELF, Node JS, POSIX awk, POSIX dash sh!
set -eu
set -f

DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$DIR"

if [ ! -x build/shivm-native ]; then sh genesis.sh >/dev/null; fi
cc -std=c99 -O1 -g -Wall -Wextra -Werror -Wpedantic -fsanitize=address,undefined -o build/shivm-asan core/shivm.c

TDIR="build/conf"
rm -rf "$TDIR" && mkdir -p "$TDIR"

PASS=0
FAIL=0

run_all_expect() {
  _name=$1
  _exp_rc=$2
  _opts=$3
  _svm=$4
  shift 4

  _first_out=""
  _ok=1
  for _car in $CARRIERS; do
    _outf="$TDIR/${_name}_${_car}.out"
    set +e
    case $_car in
      # shellcheck disable=SC2086
      asan)  ./build/shivm-asan $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      elf)   ./build/shivm-native $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      js)    node core/shivm.js $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      awk)   awk -f carriers/shivm.awk -- $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      sh)    dash core/shivm.sh $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      bash)  bash core/shivm.sh $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      bbsh)  busybox sh core/shivm.sh $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
      # shellcheck disable=SC2086
      bbawk) busybox awk -f carriers/shivm.awk -- $_opts -- "$_svm" "$@" > "$_outf" 2>/dev/null; _rc=$? ;;
    esac
    set -e
    if [ "$_rc" -ne "$_exp_rc" ]; then
      printf '  FAIL [%s] carrier=%s rc=%d (expected %d)\n' "$_name" "$_car" "$_rc" "$_exp_rc" >&2
      _ok=0
    fi
    if [ -z "$_first_out" ]; then
      _first_out=$_outf
    elif ! cmp -s "$_first_out" "$_outf"; then
      printf '  FAIL [%s] stdout mismatch: %s vs %s\n' "$_name" "$_first_out" "$_outf" >&2
      _ok=0
    fi
  done
  if [ "$_ok" -eq 1 ]; then
    PASS=$((PASS + 1))
  else
    FAIL=$((FAIL + 1))
  fi
}

mk_svm() {
  _f="$TDIR/$1.svm"
  shift
  printf '%s\n' "$@" > "$_f"
}

echo "=== Running shivm/0 Conformance & Trap-Parity Suite ==="

CARRIERS="asan elf js awk sh"
if command -v bash >/dev/null 2>&1; then CARRIERS="$CARRIERS bash"; fi
if command -v busybox >/dev/null 2>&1; then CARRIERS="$CARRIERS bbsh bbawk"; fi
NCAR=0; for _c in $CARRIERS; do NCAR=$((NCAR + 1)); done
echo "  Carriers ($NCAR): $CARRIERS"

# 1. SYS 6 (MEM_SIZE) + exact top-of-16MiB LD8/ST8/LD32/ST32 boundary
cat > "$TDIR/mem_top.sva" <<'EOF'
  PUSH 6 SYS
  PUSH 16777216 EQ JZ fail
  PUSH 16777215 PUSH 171 ST8
  PUSH 16777215 LD8 PUSH 171 EQ JZ fail
  PUSH 16777212 PUSH 305419896 ST32
  PUSH 16777212 LD32 PUSH 305419896 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/mem_top.sva" "$TDIR/mem_top.svm"
run_all_expect "mem_top_16mb" 0 "" "$TDIR/mem_top.svm"

# 2. Memory OOB traps
mk_svm ld8_neg   "SHIV0 4" "1 -1 18 0"
mk_svm ld8_hi    "SHIV0 4" "1 16777216 18 0"
mk_svm st8_neg   "SHIV0 6" "1 -1 1 0 19 0"
mk_svm st8_hi    "SHIV0 6" "1 16777216 1 0 19 0"
mk_svm ld32_neg  "SHIV0 4" "1 -1 20 0"
mk_svm ld32_hi   "SHIV0 4" "1 16777213 20 0"
mk_svm st32_neg  "SHIV0 6" "1 -1 1 0 21 0"
mk_svm st32_hi   "SHIV0 6" "1 16777213 1 0 21 0"
for t in ld8_neg ld8_hi st8_neg st8_hi ld32_neg ld32_hi st32_neg st32_hi; do
  run_all_expect "trap_$t" 2 "" "$TDIR/$t.svm"
done

# 3. Arithmetic / div / mod traps
mk_svm div0 "SHIV0 6" "1 10 1 0 9 0"
mk_svm mod0 "SHIV0 6" "1 10 1 0 10 0"
run_all_expect "trap_div0" 2 "" "$TDIR/div0.svm"
run_all_expect "trap_mod0" 2 "" "$TDIR/mod0.svm"

# 4. Data-stack underflow & overflow traps
mk_svm su_halt "SHIV0 1" "0"
mk_svm su_add  "SHIV0 3" "1 5 6"
mk_svm su_drop "SHIV0 1" "3"
mk_svm su_swap "SHIV0 3" "1 5 4"
mk_svm su_sys  "SHIV0 1" "29"
# Overflow: loop pushing 1 forever (hits 4096 limit cleanly!)
mk_svm so_push "SHIV0 4" "1 1 22 0"
run_all_expect "trap_su_halt" 2 "" "$TDIR/su_halt.svm"
run_all_expect "trap_su_add"  2 "" "$TDIR/su_add.svm"
run_all_expect "trap_su_drop" 2 "" "$TDIR/su_drop.svm"
run_all_expect "trap_su_swap" 2 "" "$TDIR/su_swap.svm"
run_all_expect "trap_su_sys"  2 "" "$TDIR/su_sys.svm"
run_all_expect "trap_so_push" 2 "" "$TDIR/so_push.svm"

# 5. Return-stack underflow & overflow traps
mk_svm ru_ret   "SHIV0 1" "25"
mk_svm ru_fromr "SHIV0 1" "27"
mk_svm ro_call  "SHIV0 2" "24 0"
run_all_expect "trap_ru_ret"   2 "" "$TDIR/ru_ret.svm"
run_all_expect "trap_ru_fromr" 2 "" "$TDIR/ru_fromr.svm"
run_all_expect "trap_ro_call"  2 "" "$TDIR/ro_call.svm"

# 6. PC OOB, illegal opcode, unknown SYS
mk_svm pc_fall "SHIV0 2" "1 42"
mk_svm pc_neg  "SHIV0 2" "22 -1"
mk_svm pc_hi   "SHIV0 2" "22 999"
mk_svm bad_op  "SHIV0 1" "30"
mk_svm neg_op  "SHIV0 1" "-1"
mk_svm bad_sys "SHIV0 3" "1 9 29"
mk_svm sys8_uf "SHIV0 5" "1 0 1 8 29"
for t in pc_fall pc_neg pc_hi bad_op neg_op bad_sys sys8_uf; do
  run_all_expect "trap_$t" 2 "" "$TDIR/$t.svm"
done
cat > "$TDIR/sys8_def.sva" <<'EOF'
  PUSH 1 PUSH 0 PUSH 0 PUSH 0 PUSH 0 PUSH 8 SYS
  PUSH -1 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/sys8_def.sva" "$TDIR/sys8_def.svm"
run_all_expect "sys8_default_neg1" 0 "" "$TDIR/sys8_def.svm"

# 7. Malformed .svm image traps
mk_svm img_magic "BADMAG 1" "0"
mk_svm img_neg   "SHIV0 -1" ""
mk_svm img_trunc "SHIV0 4" "1 0"
mk_svm img_trail "SHIV0 2" "1 0 0"
mk_svm img_alpha "SHIV0 2" "1 abc"
for t in img_magic img_neg img_trunc img_trail img_alpha; do
  run_all_expect "trap_$t" 2 "" "$TDIR/$t.svm"
done

# 8. Sandbox flags (--max-steps, --no-fs, --ro-fs) + exit code masking (& 255)
mk_svm inf_loop "SHIV0 2" "22 0"
run_all_expect "sandbox_max_steps" 2 "--max-steps 50" "$TDIR/inf_loop.svm"

mk_svm exit_code "SHIV0 3" "1 300 0"  # 300 & 255 == 44
run_all_expect "exit_code_mask" 44 "" "$TDIR/exit_code.svm"

# Test --ro-fs allows READ_FILE (returns 4) and blocks WRITE_FILE (returns -1 -> prints 'W' if blocked)
printf 'ABCD' > "$TDIR/ro_src.bin"
cat > "$TDIR/ro_test.sva" <<'EOF'
  # ARG 0 = readable file, ARG 1 = write target
  PUSH 0 PUSH 100 PUSH 128 PUSH 5 SYS     # plen0
  PUSH 100 SWAP PUSH 500 PUSH 32 PUSH 3 SYS  # READ_FILE -> n (4)
  PUSH 48 ADD PUSH 1 SYS DROP             # emit '4' if read ok, '/' if -1
  PUSH 1 PUSH 300 PUSH 128 PUSH 5 SYS     # plen1
  PUSH 300 SWAP PUSH 500 PUSH 4 PUSH 4 SYS   # WRITE_FILE -> -1 if blocked
  PUSH 0 LT JZ wr_ok
  PUSH 66 PUSH 1 SYS DROP                 # 'B' = blocked
  PUSH 0 HALT
wr_ok:
  PUSH 87 PUSH 1 SYS DROP                 # 'W' = wrote
  PUSH 0 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/ro_test.sva" "$TDIR/ro_test.svm"
run_all_expect "sandbox_ro_fs" 0 "--ro-fs" "$TDIR/ro_test.svm" "$TDIR/ro_src.bin" "$TDIR/should_not_write.bin"
[ ! -f "$TDIR/should_not_write.bin" ] || { echo "FAIL: --ro-fs wrote file!"; FAIL=$((FAIL + 1)); }
run_all_expect "sandbox_no_fs" 0 "--no-fs" "$TDIR/ro_test.svm" "$TDIR/ro_src.bin" "$TDIR/should_not_write.bin"

# 9. Path safety: embedded NUL in path rejected cleanly (returns -1, no crash)
cat > "$TDIR/nul_path.sva" <<'EOF'
  PUSH 100 PUSH 65 ST8
  PUSH 101 PUSH 0  ST8
  PUSH 102 PUSH 66 ST8
  PUSH 100 PUSH 3 PUSH 200 PUSH 10 PUSH 3 SYS
  PUSH -1 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/nul_path.sva" "$TDIR/nul_path.svm"
run_all_expect "path_embedded_nul" 0 "" "$TDIR/nul_path.svm"

# 10. SYS 7 (MEM_GROW): grow from 16 MiB -> 48 MiB, preserve old data, zero-init new, reject neg/overflow
cat > "$TDIR/mem_grow.sva" <<'EOF'
  # Write sentinel at top of initial 16 MiB
  PUSH 16777212 PUSH 305419896 ST32
  # delta=0 -> 16777216
  PUSH 0 PUSH 7 SYS PUSH 16777216 EQ JZ fail
  # delta=-1 -> -1
  PUSH -1 PUSH 7 SYS PUSH -1 EQ JZ fail
  # delta=100000 (> 2 GiB cap) -> -1
  PUSH 100000 PUSH 7 SYS PUSH -1 EQ JZ fail
  # Grow by 512 pages (+32 MiB -> 48 MiB = 50331648)
  PUSH 512 PUSH 7 SYS PUSH 50331648 EQ JZ fail
  PUSH 6 SYS PUSH 50331648 EQ JZ fail
  # Old sentinel preserved
  PUSH 16777212 LD32 PUSH 305419896 EQ JZ fail
  # New pages zero-initialized
  PUSH 40000000 LD32 PUSH 0 EQ JZ fail
  PUSH 50331644 LD32 PUSH 0 EQ JZ fail
  # Read/write at top of 48 MiB
  PUSH 50331644 PUSH 1516993677 ST32
  PUSH 50331644 LD32 PUSH 1516993677 EQ JZ fail
  # SYS 5 ARG into grown memory (> 16 MiB!)
  PUSH 0 PUSH 40000000 PUSH 32 PUSH 5 SYS PUSH 2 EQ JZ fail
  PUSH 40000000 LD8 PUSH 79 EQ JZ fail
  PUSH 40000001 LD8 PUSH 75 EQ JZ fail
  PUSH 0 HALT
fail:
  PUSH 1 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/mem_grow.sva" "$TDIR/mem_grow.svm"
run_all_expect "sys7_mem_grow_48mb" 0 "" "$TDIR/mem_grow.svm" "OK"

# OOB immediately above grown 48 MiB traps cleanly!
cat > "$TDIR/mem_grow_oob.sva" <<'EOF'
  PUSH 1 PUSH 7 SYS DROP
  PUSH 16842752 LD8 HALT
EOF
./build/shivm-native build/svasm1.svm "$TDIR/mem_grow_oob.sva" "$TDIR/mem_grow_oob.svm"
run_all_expect "sys7_mem_grow_oob" 2 "" "$TDIR/mem_grow_oob.svm"

echo "=== Conformance summary: PASS=$PASS FAIL=$FAIL (x $NCAR carriers = $((PASS * NCAR)) checks) ==="
[ "$FAIL" -eq 0 ]
