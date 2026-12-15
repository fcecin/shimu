# @doc-module Stage-0 ARM64 Backend (Linux ELF64 & macOS Ad-Hoc Signed Mach-O)
# @doc-desc Zero-dependency AArch64 C0 compiler emitting static W^X Linux ARM64 ELF64 and PIE Apple Silicon ARM64 Mach-O executables with pure-core SHA-256 LC_CODE_SIGNATURE (zero gcc, zero Xcode).
# @doc-c-peer src/c/29l_builtins_cc_arm64.c

# ---- Built-in Zero-Libc ARM64 C Runtime Preambles (bit-exact to C) ---------
CC_ARM64_PRE_LINUX_SH='long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }
long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }
long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }
long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }
void exit(int c) { _shimu_syscall(93, c, 0, 0, 0, 0, 0); }
long read(int fd, void *buf, long n) { return _shimu_syscall(63, fd, (long)buf, n, 0, 0, 0); }
long write(int fd, void *buf, long n) { return _shimu_syscall(64, fd, (long)buf, n, 0, 0, 0); }
int open(char *p, int f, int m) { return (int)_shimu_syscall(56, -100, (long)p, f, m, 0, 0); }
int close(int fd) { return (int)_shimu_syscall(57, fd, 0, 0, 0, 0, 0); }
long lseek(int fd, long o, int w) { return _shimu_syscall(62, fd, o, w, 0, 0, 0); }
void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(222, (long)a, l, pr, fl, fd, o); }
int munmap(void *a, long l) { return (int)_shimu_syscall(215, (long)a, l, 0, 0, 0, 0); }
long strlen(char *s) { long n = 0; while (s[n]) n = n + 1; return n; }
int puts(char *s) { long n = strlen(s); write(1, s, n); char nl = 10; write(1, &nl, 1); return 0; }
'

CC_ARM64_PRE_MACOS_SH='long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }
long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }
long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }
long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }
void exit(int c) { _shimu_syscall(1, c, 0, 0, 0, 0, 0); }
long read(int fd, void *buf, long n) { return _shimu_syscall(3, fd, (long)buf, n, 0, 0, 0); }
long write(int fd, void *buf, long n) { return _shimu_syscall(4, fd, (long)buf, n, 0, 0, 0); }
int open(char *p, int f, int m) { return (int)_shimu_syscall(5, (long)p, f, m, 0, 0, 0); }
int close(int fd) { return (int)_shimu_syscall(6, fd, 0, 0, 0, 0, 0); }
long lseek(int fd, long o, int w) { return _shimu_syscall(199, fd, o, w, 0, 0, 0); }
void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(197, (long)a, l, pr, fl, fd, o); }
int munmap(void *a, long l) { return (int)_shimu_syscall(73, (long)a, l, 0, 0, 0, 0); }
long strlen(char *s) { long n = 0; while (s[n]) n = n + 1; return n; }
int puts(char *s) { long n = strlen(s); write(1, s, n); char nl = 10; write(1, &nl, 1); return 0; }
'

# ---- AArch64 32-bit Instruction Emitters -----------------------------------
a64_w_sh() { cc_tx32_sh "$1"; }

a64_mov_imm64_sh() {
  # a64_mov_imm64_sh <rd> <val>
  _ar=$1; _av=$2
  a64_w_sh $(( 0xD2800000 | ((_av & 65535) << 5) | (_ar & 31) ))
  a64_w_sh $(( 0xF2A00000 | (((_av >> 16) & 65535) << 5) | (_ar & 31) ))
  a64_w_sh $(( 0xF2C00000 | (((_av >> 32) & 65535) << 5) | (_ar & 31) ))
  a64_w_sh $(( 0xF2E00000 | (((_av >> 48) & 65535) << 5) | (_ar & 31) ))
}

a64_patch_imm64_sh() {
  # a64_patch_imm64_sh <off> <rd> <val>
  _pi_o=$1; _pi_r=$2; _pi_v=$3
  cc_patch32_sh "CCTX" "$_pi_o"       $(( 0xD2800000 | ((_pi_v & 65535) << 5) | (_pi_r & 31) ))
  cc_patch32_sh "CCTX" $((_pi_o + 4)) $(( 0xF2A00000 | (((_pi_v >> 16) & 65535) << 5) | (_pi_r & 31) ))
  cc_patch32_sh "CCTX" $((_pi_o + 8)) $(( 0xF2C00000 | (((_pi_v >> 32) & 65535) << 5) | (_pi_r & 31) ))
  cc_patch32_sh "CCTX" $((_pi_o + 12)) $(( 0xF2E00000 | (((_pi_v >> 48) & 65535) << 5) | (_pi_r & 31) ))
}

a64_emit_adrp_stub_sh() {
  a64_w_sh 0xD503201F
  a64_w_sh 0xD503201F
}

a64_patch_adrp_sh() {
  # a64_patch_adrp_sh <off> <pc_va> <target_va>
  _ap_o=$1; _ap_pva=$2; _ap_tva=$3
  _ap_dp=$(( ((_ap_tva & ~4095) - (_ap_pva & ~4095)) >> 12 ))
  _ap_i21=$(( _ap_dp & 2097151 ))
  _ap_adrp=$(( 0x90000000 | ((_ap_i21 & 3) << 29) | (((_ap_i21 >> 2) & 524287) << 5) ))
  _ap_addi=$(( 0x91000000 | ((_ap_tva & 4095) << 10) ))
  cc_patch32_sh "CCTX" "$_ap_o" "$_ap_adrp"
  cc_patch32_sh "CCTX" $((_ap_o + 4)) "$_ap_addi"
}

a64_push_x0_sh() { a64_w_sh 0xF81F0FE0; }
a64_pop_x1_sh()  { a64_w_sh 0xF84107E1; }

a64_lea_fp_sh() {
  a64_mov_imm64_sh 9 "$1"
  a64_w_sh 0x8B0903A0
}

a64_load_sh() {
  if cc_t_is_ptr_like_sh "$1"; then a64_w_sh 0xF9400000; return 0; fi
  case $(($1 & 255)) in
  1) a64_w_sh 0x39800000 ;;
  2) a64_w_sh 0x39400000 ;;
  3) a64_w_sh 0x79800000 ;;
  4) a64_w_sh 0x79400000 ;;
  5) a64_w_sh 0xB9800000 ;;
  6) a64_w_sh 0xB9400000 ;;
  *) a64_w_sh 0xF9400000 ;;
  esac
}

a64_store_sh() {
  cc_type_size_sh "$1"
  case $RET in
  1) a64_w_sh 0x39000020 ;;
  2) a64_w_sh 0x79000020 ;;
  4) a64_w_sh 0xB9000020 ;;
  *) a64_w_sh 0xF9000020 ;;
  esac
}

a64_emit_b_sh()    { RET=$CC_TXN; a64_w_sh 0x14000000; }
a64_emit_cbz_sh()  { RET=$CC_TXN; a64_w_sh 0xB4000000; }
a64_emit_cbnz_sh() { RET=$CC_TXN; a64_w_sh 0xB5000000; }

a64_patch_b26_sh() {
  _pb_o=$1; _pb_t=$2
  _pb_df=$(( (_pb_t - _pb_o) >> 2 ))
  eval "_pb_ob=\$CCTX_$((_pb_o + 3))"
  _pb_or=$(( (_pb_ob << 24) & 0xFC000000 ))
  cc_patch32_sh "CCTX" "$_pb_o" $(( _pb_or | (_pb_df & 0x03FFFFFF) ))
}

a64_patch_cb19_sh() {
  _pc_o=$1; _pc_t=$2
  _pc_df=$(( (_pc_t - _pc_o) >> 2 ))
  eval "_pc_ob=\$CCTX_$((_pc_o + 3))"
  if [ "$_pc_ob" -eq 181 ]; then _pc_bs=0xB5000000; else _pc_bs=0xB4000000; fi
  cc_patch32_sh "CCTX" "$_pc_o" $(( _pc_bs | ((_pc_df & 0x7FFFF) << 5) ))
}

a64_emit_epilog_sh() {
  a64_w_sh 0x910003BF
  a64_w_sh 0xA8C17BFD
  a64_w_sh 0xD65F03C0
}

a64_add_glob_sh() {
  # a64_add_glob_sh <name> <type> <arr_len> <is_data> <off>
  _gi=$CC_NGL; CC_NGL=$((CC_NGL + 1))
  eval "CGLM_${CCG}_${1}=\$_gi; CGLT_${_gi}=\$2; CGLA_${_gi}=\$3; CGLD_${_gi}=\$4; CGLO_${_gi}=\$5"
}

# ---- AArch64 C0 Recursive-Descent Compiler (bit-exact to C) ----------------
a64_is_type_tok_sh() {
  [ "$1" -ge "$CC_NT" ] && return 1
  eval "_tk=\$CTK_${1}"
  case $_tk in
  4|5|6|7|8|9|10|26) return 0 ;;
  1)
    eval "_ts=\$CTS_${1}"
    eval "_td=\${CTDM_${CCG}_${_ts}:--1}"
    [ "$_td" -ge 0 ] && return 0 ;;
  esac
  return 1
}

a64_parse_type_sh() {
  while cc_eat_sh 26; do :; done
  cc_pk_k_sh; _k=$RET; _bs=5
  if [ "$_k" -eq 4 ]; then CC_TP=$((CC_TP + 1)); _bs=0
  elif [ "$_k" -eq 9 ]; then
    CC_TP=$((CC_TP + 1)); cc_pk_k_sh; _k2=$RET
    if [ "$_k2" -eq 5 ]; then CC_TP=$((CC_TP + 1)); _bs=2
    elif [ "$_k2" -eq 6 ]; then CC_TP=$((CC_TP + 1)); _bs=4
    elif [ "$_k2" -eq 8 ]; then CC_TP=$((CC_TP + 1)); cc_eat_sh 8 || true; _bs=8
    elif [ "$_k2" -eq 7 ]; then CC_TP=$((CC_TP + 1)); _bs=6
    else _bs=6; fi
  elif [ "$_k" -eq 10 ]; then
    CC_TP=$((CC_TP + 1)); cc_pk_k_sh; _k2=$RET
    if [ "$_k2" -eq 5 ]; then CC_TP=$((CC_TP + 1)); _bs=1
    elif [ "$_k2" -eq 6 ]; then CC_TP=$((CC_TP + 1)); _bs=3
    elif [ "$_k2" -eq 8 ]; then CC_TP=$((CC_TP + 1)); cc_eat_sh 8 || true; _bs=7
    elif [ "$_k2" -eq 7 ]; then CC_TP=$((CC_TP + 1)); _bs=5
    else _bs=5; fi
  elif [ "$_k" -eq 5 ]; then CC_TP=$((CC_TP + 1)); _bs=1
  elif [ "$_k" -eq 6 ]; then CC_TP=$((CC_TP + 1)); _bs=3
  elif [ "$_k" -eq 7 ]; then CC_TP=$((CC_TP + 1)); _bs=5
  elif [ "$_k" -eq 8 ]; then
    CC_TP=$((CC_TP + 1))
    cc_eat_sh 8 || cc_eat_sh 7 || true
    _bs=7
  elif [ "$_k" -eq 1 ]; then
    cc_pk_s_sh; _ts=$RET
    eval "_td=\${CTDM_${CCG}_${_ts}:--1}"
    if [ "$_td" -ge 0 ]; then _bs=$_td; CC_TP=$((CC_TP + 1))
    else cc_pk_l_sh; cc_err_sh "$RET" "expected type"; RET=5; return 1; fi
  else
    cc_pk_l_sh; cc_err_sh "$RET" "expected type"; RET=5; return 1
  fi
  _t=$_bs
  while cc_at_sh 46 || cc_at_sh 26; do
    if cc_at_sh 46; then cc_t_ptr_inc_sh "$_t"; _t=$RET; fi
    CC_TP=$((CC_TP + 1))
  done
  RET=$_t; return 0
}

a64_lval_addr_sh() {
  # Returns RET=type, sets A64_IS_ARR=0|1
  A64_IS_ARR=0
  if cc_eat_sh 46; then
    a64_unary_sh || return 1
    _pt=$RET
    if ! cc_t_is_ptr_like_sh "$_pt"; then cc_pk_l_sh; cc_err_sh "$RET" "cannot dereference non-pointer"; RET=7; return 1; fi
    cc_t_ptr_dec_sh "$_pt"; return 0
  fi
  if ! cc_at_sh 1; then cc_pk_l_sh; cc_err_sh "$RET" "expected lvalue"; RET=7; return 1; fi
  cc_pk_s_sh; _nm=$RET; cc_pk_l_sh; _ln=$RET; CC_TP=$((CC_TP + 1))
  _bt=7; _ia=0
  if cc_find_loc_sh "$_nm"; then
    _li=$RET
    eval "_lo=\$CLCO_${_li}; _lt=\$CLCT_${_li}; _la=\$CLCA_${_li}"
    a64_lea_fp_sh "$_lo"
    if [ "$_la" -gt 0 ]; then cc_t_ptr_inc_sh "$_lt"; _bt=$RET; _ia=1
    else _bt=$_lt; fi
  else
    eval "_gi=\${CGLM_${CCG}_${_nm}:--1}"
    if [ "$_gi" -lt 0 ]; then cc_err_sh "$_ln" "undefined identifier '${_nm}'"; RET=7; return 1; fi
    eval "_gt=\$CGLT_${_gi}; _ga=\$CGLA_${_gi}; _gd=\$CGLD_${_gi}; _go=\$CGLO_${_gi}"
    _foff=$CC_TXN
    a64_emit_adrp_stub_sh
    if [ "$_gd" -eq 1 ]; then cc_add_fix_sh 4 "$_foff" "$_go"; else cc_add_fix_sh 5 "$_foff" "$_go"; fi
    if [ "$_ga" -gt 0 ]; then cc_t_ptr_inc_sh "$_gt"; _bt=$RET; _ia=1
    else _bt=$_gt; fi
  fi
  push_sp
  eval "F${SP}_bt=\$_bt; F${SP}_ia=\$_ia"
  while cc_eat_sh 35; do
    eval "_bt=\$F${SP}_bt; _ia=\$F${SP}_ia"
    [ "$_ia" -eq 0 ] && a64_load_sh "$_bt"
    if cc_t_is_ptr_like_sh "$_bt"; then cc_t_ptr_dec_sh "$_bt"; _et=$RET; else _et=1; fi
    cc_type_size_sh "$_et"; _esz=$RET
    eval "F${SP}_et=\$_et; F${SP}_esz=\$_esz"
    a64_push_x0_sh
    a64_expr_sh || { pop_sp; return 1; }
    if ! cc_eat_sh 36; then cc_pk_l_sh; cc_err_sh "$RET" "expected ']'"; pop_sp; return 1; fi
    eval "_et=\$F${SP}_et; _esz=\$F${SP}_esz"
    if [ "$_esz" -gt 1 ]; then
      a64_mov_imm64_sh 9 "$_esz"
      a64_w_sh 0x9B097C00
    fi
    a64_pop_x1_sh
    a64_w_sh 0x8B000020
    eval "F${SP}_bt=\$_et; F${SP}_ia=0"
  done
  eval "RET=\$F${SP}_bt; A64_IS_ARR=\$F${SP}_ia"
  pop_sp; return 0
}

a64_primary_sh() {
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 2 ]; then
    eval "_nv=\$CTV_${CC_TP}; _nt=\$CTNT_${CC_TP}"
    CC_TP=$((CC_TP + 1))
    a64_mov_imm64_sh 0 "$_nv"
    RET=$_nt; return 0
  fi
  if [ "$_k" -eq 3 ]; then
    eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
    cc_ro_add_bytes_sh "$_sb"; _ro=$RET
    _foff=$CC_TXN
    a64_emit_adrp_stub_sh
    cc_add_fix_sh 3 "$_foff" "$_ro"
    RET=257; return 0
  fi
  if [ "$_k" -eq 31 ]; then
    CC_TP=$((CC_TP + 1))
    a64_expr_sh || return 1
    _t=$RET
    if ! cc_eat_sh 32; then cc_pk_l_sh; cc_err_sh "$RET" "expected ')'"; return 1; fi
    RET=$_t; return 0
  fi
  if [ "$_k" -eq 1 ]; then
    _nx=$((CC_TP + 1))
    eval "_nk=\${CTK_${_nx}:-0}"
    if [ "$_nk" -eq 31 ]; then
      cc_pk_s_sh; _fnm=$RET; cc_pk_l_sh; _ln=$RET
      CC_TP=$((CC_TP + 2))
      cc_get_or_add_fn_sh "$_fnm" 7; _fid=$RET
      push_sp
      eval "F${SP}_fid=\$_fid; F${SP}_ln=\$_ln; F${SP}_na=0"
      if ! cc_at_sh 32; then
        while :; do
          eval "_na=\$F${SP}_na; _ln=\$F${SP}_ln"
          if [ "$_na" -ge 16 ]; then cc_err_sh "$_ln" "too many call arguments (max 16 on arm64)"; pop_sp; return 1; fi
          a64_expr_sh || { pop_sp; return 1; }
          a64_push_x0_sh
          eval "F${SP}_na=\$((F${SP}_na + 1))"
          cc_eat_sh 38 || break
        done
      fi
      if ! cc_eat_sh 32; then cc_pk_l_sh; cc_err_sh "$RET" "expected ')'"; pop_sp; return 1; fi
      eval "_fid=\$F${SP}_fid; _na=\$F${SP}_na"; pop_sp
      _ri=0; _half=$((_na / 2))
      while [ "$_ri" -lt "$_half" ]; do
        _rj=$((_na - 1 - _ri))
        _oi=$((_ri * 16)); _oj=$((_rj * 16))
        a64_w_sh $(( 0xF94003E9 | ((_oi >> 3) << 10) ))
        a64_w_sh $(( 0xF94003EA | ((_oj >> 3) << 10) ))
        a64_w_sh $(( 0xF90003EA | ((_oi >> 3) << 10) ))
        a64_w_sh $(( 0xF90003E9 | ((_oj >> 3) << 10) ))
        _ri=$((_ri + 1))
      done
      _coff=$CC_TXN
      a64_w_sh 0x94000000
      cc_add_fix_sh 1 "$_coff" "$_fid"
      if [ "$_na" -gt 0 ]; then
        a64_mov_imm64_sh 9 $((_na * 16))
        a64_w_sh 0x8B2963FF
      fi
      eval "RET=\$CFNR_${_fid}"; return 0
    fi
    a64_lval_addr_sh || return 1
    _t=$RET
    [ "$CC_ERR" -eq 0 ] && [ "$A64_IS_ARR" -eq 0 ] && a64_load_sh "$_t"
    RET=$_t; return 0
  fi
  cc_pk_l_sh; cc_err_sh "$RET" "unexpected token in expression"
  RET=7; return 1
}

a64_unary_sh() {
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "expression nesting limit"; return 1; fi
  _rc=0; _t=7
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 31 ] && a64_is_type_tok_sh $((CC_TP + 1)); then
    CC_TP=$((CC_TP + 1))
    if a64_parse_type_sh; then
      push_sp; eval "F${SP}_dt=\$RET"
      if ! cc_eat_sh 32; then cc_pk_l_sh; cc_err_sh "$RET" "expected ')' after cast"; _rc=1
      else a64_unary_sh || _rc=1; fi
      eval "_t=\$F${SP}_dt"; pop_sp
    else _rc=1; fi
  elif [ "$_k" -eq 45 ]; then
    CC_TP=$((CC_TP + 1)); a64_unary_sh || _rc=1; _t=$RET
    [ "$_rc" -eq 0 ] && a64_w_sh 0xCB0003E0
  elif [ "$_k" -eq 44 ]; then
    CC_TP=$((CC_TP + 1)); a64_unary_sh || _rc=1; _t=$RET
  elif [ "$_k" -eq 52 ]; then
    CC_TP=$((CC_TP + 1)); a64_unary_sh || _rc=1; _t=$RET
    [ "$_rc" -eq 0 ] && a64_w_sh 0xAA2003E0
  elif [ "$_k" -eq 53 ]; then
    CC_TP=$((CC_TP + 1)); a64_unary_sh || _rc=1
    if [ "$_rc" -eq 0 ]; then a64_w_sh 0xF100001F; a64_w_sh 0x9A9F17E0; _t=5; fi
  elif [ "$_k" -eq 49 ]; then
    CC_TP=$((CC_TP + 1))
    if a64_lval_addr_sh; then
      if [ "$A64_IS_ARR" -eq 1 ]; then _t=$RET; else cc_t_ptr_inc_sh "$RET"; _t=$RET; fi
    else _rc=1; fi
  elif [ "$_k" -eq 46 ]; then
    CC_TP=$((CC_TP + 1))
    if a64_unary_sh; then
      _pt=$RET
      if cc_t_is_ptr_like_sh "$_pt"; then cc_t_ptr_dec_sh "$_pt"; _t=$RET; else _t=7; fi
      a64_load_sh "$_t"
    else _rc=1; fi
  elif [ "$_k" -eq 14 ]; then
    CC_TP=$((CC_TP + 1))
    if cc_eat_sh 31; then
      if a64_parse_type_sh; then
        _st=$RET; cc_eat_sh 32 || true
        cc_type_size_sh "$_st"; a64_mov_imm64_sh 0 "$RET"
      else _rc=1; fi
    fi
    _t=8
  else
    a64_primary_sh || _rc=1; _t=$RET
  fi
  CC_DEP=$((CC_DEP - 1))
  RET=$_t; return "$_rc"
}

a64_mul_sh() {
  a64_unary_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    case $_op in 46|47|48) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    a64_push_x0_sh
    a64_unary_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    a64_pop_x1_sh
    _u=0; if [ "$_ct" -eq 6 ] || [ "$_ct" -eq 8 ] || cc_t_is_ptr_like_sh "$_ct"; then _u=1; fi
    if [ "$_op" -eq 46 ]; then a64_w_sh 0x9B007C20
    elif [ "$_op" -eq 47 ]; then if [ "$_u" -eq 1 ]; then a64_w_sh 0x9AC00820; else a64_w_sh 0x9AC00C20; fi
    else
      if [ "$_u" -eq 1 ]; then a64_w_sh 0x9AC00829; else a64_w_sh 0x9AC00C29; fi
      a64_w_sh 0x9B008520
    fi
    eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_add_sh() {
  a64_mul_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 44 ] && [ "$_op" -ne 45 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    a64_push_x0_sh
    a64_mul_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    _ls=1
    if cc_t_is_ptr_like_sh "$_lt" && ! cc_t_is_ptr_like_sh "$_rt"; then
      cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; _ls=$RET
    fi
    if [ "$_ls" -gt 1 ]; then a64_mov_imm64_sh 9 "$_ls"; a64_w_sh 0x9B097C00; fi
    a64_pop_x1_sh
    if [ "$_op" -eq 44 ]; then a64_w_sh 0x8B000020; else a64_w_sh 0xCB000020; fi
    if ! cc_t_is_ptr_like_sh "$_lt"; then cc_common_type_sh "$_lt" "$_rt"; eval "F${SP}_lt=\$RET"; fi
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_shift_sh() {
  a64_add_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 56 ] && [ "$_op" -ne 57 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    a64_push_x0_sh
    a64_add_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    a64_pop_x1_sh
    _u=0; if [ "$_lt" -eq 6 ] || [ "$_lt" -eq 8 ] || cc_t_is_ptr_like_sh "$_lt"; then _u=1; fi
    if [ "$_op" -eq 56 ]; then a64_w_sh 0x9AC02020
    elif [ "$_u" -eq 1 ]; then a64_w_sh 0x9AC02420
    else a64_w_sh 0x9AC02820; fi
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_rel_sh() {
  a64_shift_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    case $_op in 60|61|62|63) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    a64_push_x0_sh
    a64_shift_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    a64_pop_x1_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    _u=0; if [ "$_ct" -eq 6 ] || [ "$_ct" -eq 8 ] || cc_t_is_ptr_like_sh "$_ct"; then _u=1; fi
    a64_w_sh 0xEB00003F
    case $_op in
    60) if [ "$_u" -eq 1 ]; then _cs=0x9A9F27E0; else _cs=0x9A9FA7E0; fi ;;
    61) if [ "$_u" -eq 1 ]; then _cs=0x9A9F87E0; else _cs=0x9A9FC7E0; fi ;;
    62) if [ "$_u" -eq 1 ]; then _cs=0x9A9F97E0; else _cs=0x9A9FD7E0; fi ;;
    63) if [ "$_u" -eq 1 ]; then _cs=0x9A9F37E0; else _cs=0x9A9FB7E0; fi ;;
    esac
    a64_w_sh "$_cs"
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_eq_sh() {
  a64_rel_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 58 ] && [ "$_op" -ne 59 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    a64_push_x0_sh
    a64_rel_sh || { pop_sp; return 1; }
    eval "_op=\$F${SP}_op"
    a64_pop_x1_sh
    a64_w_sh 0xEB00003F
    if [ "$_op" -eq 58 ]; then a64_w_sh 0x9A9F17E0; else a64_w_sh 0x9A9F07E0; fi
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_bitand_sh() {
  a64_eq_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 49; do
    a64_push_x0_sh; a64_eq_sh || { pop_sp; return 1; }; a64_pop_x1_sh; a64_w_sh 0x8A000020
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
a64_bitxor_sh() {
  a64_bitand_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 51; do
    a64_push_x0_sh; a64_bitand_sh || { pop_sp; return 1; }; a64_pop_x1_sh; a64_w_sh 0xCA000020
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
a64_bitor_sh() {
  a64_bitxor_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 50; do
    a64_push_x0_sh; a64_bitxor_sh || { pop_sp; return 1; }; a64_pop_x1_sh; a64_w_sh 0xAA000020
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
a64_land_sh() {
  a64_bitor_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 64; do
    a64_emit_cbz_sh; eval "F${SP}_jz=\$RET"
    a64_bitor_sh || { pop_sp; return 1; }
    a64_w_sh 0xF100001F; a64_w_sh 0x9A9F07E0
    a64_emit_b_sh; _je=$RET
    eval "_jz=\$F${SP}_jz"
    a64_patch_cb19_sh "$_jz" "$CC_TXN"
    a64_mov_imm64_sh 0 0
    a64_patch_b26_sh "$_je" "$CC_TXN"
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
a64_lor_sh() {
  a64_land_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 65; do
    a64_emit_cbnz_sh; eval "F${SP}_jnz=\$RET"
    a64_land_sh || { pop_sp; return 1; }
    a64_w_sh 0xF100001F; a64_w_sh 0x9A9F07E0
    a64_emit_b_sh; _je=$RET
    eval "_jnz=\$F${SP}_jnz"
    a64_patch_cb19_sh "$_jnz" "$CC_TXN"
    a64_mov_imm64_sh 0 1
    a64_patch_b26_sh "$_je" "$CC_TXN"
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

a64_assign_sh() {
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 1 ] || [ "$_k" -eq 46 ]; then
    push_sp
    eval "F${SP}_sp=\$CC_TP; F${SP}_st=\$CC_TXN; F${SP}_sf=\$CC_NFX"
    if a64_lval_addr_sh && [ "$CC_ERR" -eq 0 ] && [ "$A64_IS_ARR" -eq 0 ]; then
      _lt=$RET; cc_pk_k_sh; _ak=$RET
      if [ "$_ak" -eq 66 ]; then
        CC_TP=$((CC_TP + 1))
        eval "F${SP}_lt=\$_lt"
        a64_push_x0_sh
        a64_assign_sh || { pop_sp; return 1; }
        eval "_lt=\$F${SP}_lt"; pop_sp
        a64_pop_x1_sh
        a64_store_sh "$_lt"
        RET=$_lt; return 0
      elif [ "$_ak" -eq 67 ] || [ "$_ak" -eq 68 ]; then
        CC_TP=$((CC_TP + 1))
        eval "F${SP}_lt=\$_lt; F${SP}_ak=\$_ak"
        a64_push_x0_sh
        a64_load_sh "$_lt"
        a64_push_x0_sh
        a64_assign_sh || { pop_sp; return 1; }
        eval "_lt=\$F${SP}_lt; _ak=\$F${SP}_ak"; pop_sp
        a64_pop_x1_sh
        if [ "$_ak" -eq 67 ]; then a64_w_sh 0x8B000020; else a64_w_sh 0xCB000020; fi
        a64_pop_x1_sh
        a64_store_sh "$_lt"
        RET=$_lt; return 0
      fi
    fi
    eval "CC_TP=\$F${SP}_sp; CC_TXN=\$F${SP}_st; CC_NFX=\$F${SP}_sf"
    CC_ERR=0; ERR=0; ERR_MSG=""
    pop_sp
  fi
  a64_lor_sh
}

a64_expr_sh() { a64_assign_sh; }

a64_stmt_sh() {
  [ "$CC_ERR" -ne 0 ] && return 1
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "statement nesting limit"; return 1; fi
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 37 ]; then CC_TP=$((CC_TP + 1)); CC_DEP=$((CC_DEP - 1)); return 0; fi
  if [ "$_k" -eq 33 ]; then
    CC_TP=$((CC_TP + 1))
    push_sp; eval "F${SP}_nl=\$CC_NLOC"
    while [ "$CC_ERR" -eq 0 ] && ! cc_at_sh 34 && ! cc_at_sh 0; do
      a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
    done
    if ! cc_eat_sh 34; then cc_pk_l_sh; cc_err_sh "$RET" "expected '}'"; CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; fi
    eval "CC_NLOC=\$F${SP}_nl"; pop_sp
    CC_DEP=$((CC_DEP - 1)); return 0
  fi
  if [ "$_k" -eq 25 ]; then
    CC_TP=$((CC_TP + 1))
    if ! cc_at_sh 37; then a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); return 1; }
    else a64_mov_imm64_sh 0 0; fi
    cc_eat_sh 37 || true
    a64_emit_epilog_sh
    CC_DEP=$((CC_DEP - 1)); return 0
  fi
  if [ "$_k" -eq 15 ]; then
    CC_TP=$((CC_TP + 1)); cc_eat_sh 31 || true
    a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); return 1; }
    cc_eat_sh 32 || true
    push_sp
    a64_emit_cbz_sh; eval "F${SP}_jz=\$RET"
    a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
    if cc_eat_sh 16; then
      a64_emit_b_sh; eval "F${SP}_je=\$RET; _jz=\$F${SP}_jz"
      a64_patch_cb19_sh "$_jz" "$CC_TXN"
      a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
      eval "_je=\$F${SP}_je"
      a64_patch_b26_sh "$_je" "$CC_TXN"
    else
      eval "_jz=\$F${SP}_jz"
      a64_patch_cb19_sh "$_jz" "$CC_TXN"
    fi
    pop_sp; CC_DEP=$((CC_DEP - 1)); return 0
  fi
  if [ "$_k" -eq 17 ]; then
    CC_TP=$((CC_TP + 1))
    push_sp; eval "F${SP}_top=\$CC_TXN"
    cc_eat_sh 31 || true
    a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
    cc_eat_sh 32 || true
    a64_emit_cbz_sh; eval "F${SP}_jz=\$RET"
    a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
    a64_emit_b_sh; _jb=$RET
    eval "_top=\$F${SP}_top; _jz=\$F${SP}_jz"; pop_sp
    a64_patch_b26_sh "$_jb" "$_top"
    a64_patch_cb19_sh "$_jz" "$CC_TXN"
    CC_DEP=$((CC_DEP - 1)); return 0
  fi
  if [ "$_k" -eq 19 ]; then
    CC_TP=$((CC_TP + 1))
    push_sp; eval "F${SP}_nl=\$CC_NLOC"
    cc_eat_sh 31 || true
    if ! cc_at_sh 37; then
      if a64_is_type_tok_sh "$CC_TP"; then a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
      else a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }; cc_eat_sh 37 || true; fi
    else CC_TP=$((CC_TP + 1)); fi
    eval "F${SP}_co=\$CC_TXN; F${SP}_hc=0; F${SP}_jz=0"
    if ! cc_at_sh 37; then
      a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
      a64_emit_cbz_sh; eval "F${SP}_jz=\$RET; F${SP}_hc=1"
    fi
    cc_eat_sh 37 || true
    a64_emit_b_sh; eval "F${SP}_jb=\$RET; F${SP}_so=\$CC_TXN"
    if ! cc_at_sh 32; then a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }; fi
    cc_eat_sh 32 || true
    a64_emit_b_sh; _jback=$RET
    eval "_co=\$F${SP}_co; _jb=\$F${SP}_jb"
    a64_patch_b26_sh "$_jback" "$_co"
    a64_patch_b26_sh "$_jb" "$CC_TXN"
    a64_stmt_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
    a64_emit_b_sh; _jst=$RET
    eval "_so=\$F${SP}_so; _hc=\$F${SP}_hc; _jz=\$F${SP}_jz; CC_NLOC=\$F${SP}_nl"; pop_sp
    a64_patch_b26_sh "$_jst" "$_so"
    [ "$_hc" -eq 1 ] && a64_patch_cb19_sh "$_jz" "$CC_TXN"
    CC_DEP=$((CC_DEP - 1)); return 0
  fi
  if a64_is_type_tok_sh "$CC_TP"; then
    a64_parse_type_sh || { CC_DEP=$((CC_DEP - 1)); return 1; }
    push_sp; eval "F${SP}_bt=\$RET"
    while [ "$CC_ERR" -eq 0 ]; do
      eval "_vt=\$F${SP}_bt"
      while cc_eat_sh 46; do cc_t_ptr_inc_sh "$_vt"; _vt=$RET; done
      if ! cc_at_sh 1; then cc_pk_l_sh; cc_err_sh "$RET" "expected variable name"; pop_sp; CC_DEP=$((CC_DEP - 1)); return 1; fi
      cc_pk_s_sh; _vnm=$RET; CC_TP=$((CC_TP + 1))
      _al=0
      if cc_eat_sh 35; then
        eval "F${SP}_vt=\$_vt; F${SP}_vnm=\$_vnm"
        cc_ce_expr_sh || { pop_sp; CC_DEP=$((CC_DEP - 1)); return 1; }
        _n=$RET
        eval "_vt=\$F${SP}_vt; _vnm=\$F${SP}_vnm"
        if [ "$_n" -le 0 ] || [ "$_n" -gt 1048576 ]; then cc_pk_l_sh; cc_err_sh "$RET" "invalid array size"; pop_sp; CC_DEP=$((CC_DEP - 1)); return 1; fi
        _al=$_n
        cc_eat_sh 36 || true
      fi
      cc_type_size_sh "$_vt"; _esz=$RET; [ "$_esz" -lt 1 ] && _esz=1
      if [ "$_al" -gt 0 ]; then _tot=$((_esz * _al)); else _tot=$_esz; fi
      [ "$_tot" -lt 8 ] && _tot=8
      _tot=$(( (_tot + 7) & ~7 ))
      CC_FRM=$((CC_FRM + _tot))
      _off=$((0 - CC_FRM))
      cc_add_loc_sh "$_vnm" "$_vt" "$_al" "$_off"
      if [ "$_al" -eq 0 ] && cc_eat_sh 66; then
        eval "F${SP}_vt=\$_vt"
        a64_lea_fp_sh "$_off"
        a64_push_x0_sh
        a64_expr_sh || { pop_sp; CC_DEP=$((CC_DEP - 1)); return 1; }
        eval "_vt=\$F${SP}_vt"
        a64_pop_x1_sh
        a64_store_sh "$_vt"
      fi
      cc_eat_sh 38 || break
    done
    cc_eat_sh 37 || true
    pop_sp; CC_DEP=$((CC_DEP - 1)); return 0
  fi
  a64_expr_sh || { CC_DEP=$((CC_DEP - 1)); return 1; }
  cc_eat_sh 37 || true
  CC_DEP=$((CC_DEP - 1)); return 0
}

a64_parse_program_sh() {
  while [ "$CC_ERR" -eq 0 ] && ! cc_at_sh 0; do
    a64_parse_type_sh || return 1
    _bt=$RET
    if ! cc_at_sh 1; then cc_pk_l_sh; cc_err_sh "$RET" "expected declaration name"; return 1; fi
    cc_pk_s_sh; _nm=$RET; CC_TP=$((CC_TP + 1))
    if cc_eat_sh 31; then
      cc_get_or_add_fn_sh "$_nm" "$_bt"; _fid=$RET
      CC_NLOC=0; CC_FRM=0; _np=0
      _nx=$((CC_TP + 1)); eval "_nk=\${CTK_${_nx}:-0}"
      if cc_at_sh 4 && [ "$_nk" -eq 32 ]; then
        CC_TP=$((CC_TP + 1))
      elif ! cc_at_sh 32; then
        while [ "$CC_ERR" -eq 0 ] && [ "$_np" -lt 16 ]; do
          a64_parse_type_sh || return 1
          _pt=$RET; _pn=""
          if cc_at_sh 1; then cc_pk_s_sh; _pn=$RET; CC_TP=$((CC_TP + 1)); fi
          eval "_a64_pn_${_np}=\$_pn; _a64_pt_${_np}=\$_pt"
          _np=$((_np + 1))
          cc_eat_sh 38 || break
        done
      fi
      if ! cc_eat_sh 32; then cc_pk_l_sh; cc_err_sh "$RET" "expected ')'"; return 1; fi
      if cc_eat_sh 37; then continue; fi
      eval "CFND_${_fid}=1; CFNP_${_fid}=\$_np; CFNO_${_fid}=\$CC_TXN"
      a64_w_sh 0xA9BF7BFD
      a64_w_sh 0x910003FD
      _frp=$CC_TXN
      a64_mov_imm64_sh 9 0
      a64_w_sh 0xCB2963FF
      _pi=0
      while [ "$_pi" -lt "$_np" ]; do
        eval "_pn=\$_a64_pn_${_pi}; _pt=\$_a64_pt_${_pi}"
        [ -n "$_pn" ] && cc_add_loc_sh "$_pn" "$_pt" 0 $((16 + _pi * 16))
        _pi=$((_pi + 1))
      done
      push_sp; eval "F${SP}_frp=\$_frp"
      a64_stmt_sh || { pop_sp; return 1; }
      eval "_frp=\$F${SP}_frp"; pop_sp
      _fsz=$(( (CC_FRM + 15) & ~15 ))
      a64_patch_imm64_sh "$_frp" 9 "$_fsz"
      a64_mov_imm64_sh 0 0
      a64_emit_epilog_sh
      CC_NLOC=0
    else
      _al=0
      if cc_eat_sh 35; then
        cc_ce_expr_sh || return 1; _n=$RET
        if [ "$_n" -le 0 ] || [ "$_n" -gt 1048576 ]; then cc_pk_l_sh; cc_err_sh "$RET" "invalid global array size"; return 1; fi
        _al=$_n
        cc_eat_sh 36 || true
      fi
      cc_type_size_sh "$_bt"; _sz=$RET; [ "$_sz" -lt 1 ] && _sz=1
      if [ "$_al" -gt 0 ]; then
        CC_BSS=$(( (CC_BSS + 7) & ~7 ))
        _off=$CC_BSS; CC_BSS=$((CC_BSS + _sz * _al))
        a64_add_glob_sh "$_nm" "$_bt" "$_al" 0 "$_off"
      elif cc_eat_sh 66; then
        cc_ce_expr_sh || return 1; _iv=$RET
        cc_da_align_sh 8; _off=$CC_DAN
        _gsz=$_sz; [ "$_gsz" -lt 8 ] && _gsz=8
        cc_da_put_sh "$_iv" "$_gsz"
        a64_add_glob_sh "$_nm" "$_bt" 0 1 "$_off"
      else
        CC_BSS=$(( (CC_BSS + 7) & ~7 ))
        _off=$CC_BSS; _gsz=$_sz; [ "$_gsz" -lt 8 ] && _gsz=8
        CC_BSS=$((CC_BSS + _gsz))
        a64_add_glob_sh "$_nm" "$_bt" 0 0 "$_off"
      fi
      cc_eat_sh 37 || true
    fi
  done
  return 0
}

# ---- Mach-O Header & Big-Endian Helpers ------------------------------------
a64_mh_b_sh() {
  eval "MOHD_${A64_MHN}=$1"; A64_MHN=$((A64_MHN + 1))
}
a64_mh_u32_sh() {
  _v=$1
  a64_mh_b_sh $((_v & 255))
  a64_mh_b_sh $(((_v >> 8) & 255))
  a64_mh_b_sh $(((_v >> 16) & 255))
  a64_mh_b_sh $(((_v >> 24) & 255))
}
a64_mh_u64_sh() {
  a64_mh_u32_sh $(($1 & 4294967295))
  a64_mh_u32_sh $((($1 >> 32) & 4294967295))
}
a64_mh_strpad_sh() {
  # a64_mh_strpad_sh <ascii_str> <total_len>
  _ms=$1; _mt=$2; _mi=0
  while [ -n "$_ms" ]; do
    _mr=${_ms#?}; _mc=${_ms%"$_mr"}; _ms=$_mr
    ord_byte_sh "$_mc"; a64_mh_b_sh "$RET"; _mi=$((_mi + 1))
  done
  while [ "$_mi" -lt "$_mt" ]; do a64_mh_b_sh 0; _mi=$((_mi + 1)); done
}
a64_be32_sh() {
  _lid=$1; _v=$2
  lpushi "$_lid" $(((_v >> 24) & 255))
  lpushi "$_lid" $(((_v >> 16) & 255))
  lpushi "$_lid" $(((_v >> 8) & 255))
  lpushi "$_lid" $((_v & 255))
}
a64_be64_sh() {
  a64_be32_sh "$1" $((($2 >> 32) & 4294967295))
  a64_be32_sh "$1" $(($2 & 4294967295))
}

# ---- Entry Point: Compile C0 -> linux-arm64 ELF64 or macos-arm64 Mach-O ----
cc_compile_arm64_sh() {
  # cc_compile_arm64_sh <user_src> <use_preamble> <defines_mid_or_0> <is_macos:0|1> -> RET=byte_list_lid
  _usrc=$1; _upre=$2; _udef=$3; _imac=$4
  if [ "${#_usrc}" -gt 524288 ]; then rerr "cc/compile: source exceeds 512 KiB limit"; return 1; fi
  CCG=$(( ${CCG:-0} + 1 ))
  CC_ERR=0; CC_NT=0; CC_TP=0
  CC_TXN=0; CC_RON=0; CC_DAN=0; CC_BSS=0
  CC_NST=0; CC_NGL=0; CC_NFN=0; CC_NLOC=0; CC_NFX=0
  CC_DEP=0; CC_FRM=0; CC_SCP=1; CC_PRE_LINES=0; CC_PP_LEN=0; CC_PP_STEPS=0

  eval "CTDM_${CCG}_size_t=8; CTDM_${CCG}_ssize_t=7; CTDM_${CCG}_int64_t=7; CTDM_${CCG}_uint64_t=8"
  eval "CTDM_${CCG}_int32_t=5; CTDM_${CCG}_uint32_t=6; CTDM_${CCG}_int16_t=3; CTDM_${CCG}_uint16_t=4"
  eval "CTDM_${CCG}_int8_t=1; CTDM_${CCG}_uint8_t=2"

  if [ "$_upre" -eq 1 ]; then
    if [ "$_imac" -eq 1 ]; then _pre=$CC_ARM64_PRE_MACOS_SH; else _pre=$CC_ARM64_PRE_LINUX_SH; fi
    _full="${_pre}${_usrc}"
    _pr_rem=$_pre
    while :; do
      case $_pr_rem in
      *"$NL"*) CC_PRE_LINES=$((CC_PRE_LINES + 1)); _pr_rem=${_pr_rem#*"$NL"} ;;
      *) break ;;
      esac
    done
  else
    _full=$_usrc
  fi
  if [ "$_imac" -eq 1 ]; then _ptgt=2; else _ptgt=1; fi
  cc_preprocess_sh "$_full" "$_udef" "$_ptgt" || return 1
  cc_lex_sh "$RET" || return 1

  cc_get_or_add_fn_sh "main" 5; _main_id=$RET
  if [ "$_imac" -eq 0 ]; then
    a64_w_sh 0xF94003E0
    a64_w_sh 0x910023E1
    a64_w_sh 0xF81F0FE1
    a64_w_sh 0xF81F0FE0
    _mc=$CC_TXN; a64_w_sh 0x94000000; cc_add_fix_sh 1 "$_mc" "$_main_id"
    a64_w_sh 0xD2800BA8
    a64_w_sh 0xD4000001
  else
    a64_w_sh 0xF81F0FE1
    a64_w_sh 0xF81F0FE0
    _mc=$CC_TXN; a64_w_sh 0x94000000; cc_add_fix_sh 1 "$_mc" "$_main_id"
    a64_w_sh 0xD2800030
    a64_w_sh 0xD4001001
  fi

  cc_get_or_add_fn_sh "_shimu_syscall" 7; _sc_id=$RET
  eval "CFND_${_sc_id}=1; CFNP_${_sc_id}=7; CFNO_${_sc_id}=\$CC_TXN"
  if [ "$_imac" -eq 1 ]; then a64_w_sh 0xF94003F0; else a64_w_sh 0xF94003E8; fi
  a64_w_sh 0xF9400BE0
  a64_w_sh 0xF94013E1
  a64_w_sh 0xF9401BE2
  a64_w_sh 0xF94023E3
  a64_w_sh 0xF9402BE4
  a64_w_sh 0xF94033E5
  if [ "$_imac" -eq 1 ]; then a64_w_sh 0xD4001001; else a64_w_sh 0xD4000001; fi
  a64_w_sh 0xD65F03C0

  a64_parse_program_sh || return 1
  eval "_mdef=\$CFND_${_main_id}"
  if [ "$_mdef" -eq 0 ]; then cc_err_sh 0 "undefined entry point 'main'"; return 1; fi

  mki 0; _zvid=$RET

  if [ "$_imac" -eq 0 ]; then
    # ---- Linux ARM64 Static W^X ELF64 (EM_AARCH64 = 183) ----
    _toff=256
    _rx_fsz=$((_toff + CC_TXN + CC_RON))
    _doff=$(( (_rx_fsz + 65535) & ~65535 ))
    if [ $((_doff + CC_DAN)) -gt 4194304 ]; then cc_err_sh 0 "output ELF exceeds 4 MiB limit"; return 1; fi
    _bva=4194304
    _tva=$((_bva + _toff))
    _rva=$((_tva + CC_TXN))
    _dva=$((_bva + _doff))
    _bssva=$((_dva + CC_DAN))
    _rw_msz=$((CC_DAN + CC_BSS)); [ "$_rw_msz" -lt 8 ] && _rw_msz=8

    _fi=0
    while [ "$_fi" -lt "$CC_NFX" ]; do
      eval "_fk=\$CFXK_${_fi}; _fo=\$CFXO_${_fi}; _ft=\$CFXT_${_fi}"
      case $_fk in
      1)
        eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
        [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
        a64_patch_b26_sh "$_fo" "$_fno" ;;
      3) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_rva + _ft)) ;;
      4) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_dva + _ft)) ;;
      5) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_bssva + _ft)) ;;
      esac
      _fi=$((_fi + 1))
    done

    mkl; _elf=$RET
    for _eb in 127 69 76 70 2 1 1 0 0 0 0 0 0 0 0 0; do lpushi "$_elf" "$_eb"; done
    zip_push16_sh "$_elf" 2
    zip_push16_sh "$_elf" 183
    zip_push32_sh "$_elf" 1
    cc_push64_sh  "$_elf" "$_tva"
    cc_push64_sh  "$_elf" 64
    cc_push64_sh  "$_elf" 0
    zip_push32_sh "$_elf" 0
    zip_push16_sh "$_elf" 64
    zip_push16_sh "$_elf" 56
    zip_push16_sh "$_elf" 2
    zip_push16_sh "$_elf" 0
    zip_push16_sh "$_elf" 0
    zip_push16_sh "$_elf" 0
    # Phdr 0: RX
    zip_push32_sh "$_elf" 1; zip_push32_sh "$_elf" 5
    cc_push64_sh "$_elf" 0; cc_push64_sh "$_elf" "$_bva"; cc_push64_sh "$_elf" "$_bva"
    cc_push64_sh "$_elf" "$_rx_fsz"; cc_push64_sh "$_elf" "$_rx_fsz"; cc_push64_sh "$_elf" 65536
    # Phdr 1: RW
    zip_push32_sh "$_elf" 1; zip_push32_sh "$_elf" 6
    cc_push64_sh "$_elf" "$_doff"; cc_push64_sh "$_elf" "$_dva"; cc_push64_sh "$_elf" "$_dva"
    cc_push64_sh "$_elf" "$CC_DAN"; cc_push64_sh "$_elf" "$_rw_msz"; cc_push64_sh "$_elf" 65536
    _i=176; while [ "$_i" -lt "$_toff" ]; do lpush "$_elf" "$_zvid"; _i=$((_i + 1)); done
    _i=0; while [ "$_i" -lt "$CC_TXN" ]; do eval "lpushi \"\$_elf\" \"\$CCTX_${_i}\""; _i=$((_i + 1)); done
    _i=0; while [ "$_i" -lt "$CC_RON" ]; do eval "lpushi \"\$_elf\" \"\$CCRO_${_i}\""; _i=$((_i + 1)); done
    _i=$_rx_fsz; while [ "$_i" -lt "$_doff" ]; do lpush "$_elf" "$_zvid"; _i=$((_i + 1)); done
    _i=0; while [ "$_i" -lt "$CC_DAN" ]; do eval "lpushi \"\$_elf\" \"\$CCDA_${_i}\""; _i=$((_i + 1)); done
    RET=$_elf; return 0
  fi

  # ---- macOS Apple Silicon ARM64 PIE Mach-O 64 + Ad-Hoc SHA-256 LC_CODE_SIGNATURE ----
  _p16=16384
  _toff=1024
  _ro_off=$((_toff + CC_TXN))
  _ro_end=$((_ro_off + CC_RON))
  _tseg_sz=$(( (_ro_end + _p16 - 1) & ~(_p16 - 1) ))
  _doff=$_tseg_sz
  if [ "$CC_DAN" -gt 0 ]; then _dseg_fsz=$(( (CC_DAN + _p16 - 1) & ~(_p16 - 1) )); else _dseg_fsz=$_p16; fi
  _db_tot=$((CC_DAN + CC_BSS)); [ "$_db_tot" -eq 0 ] && _db_tot=16
  _dseg_vsz=$(( (_db_tot + _p16 - 1) & ~(_p16 - 1) ))
  _le_off=$((_doff + _dseg_fsz))
  _da_end=$((_doff + CC_DAN))

  _bva=4294967296
  _tva=$((_bva + _toff))
  _rva=$((_bva + _ro_off))
  _dva=$((_bva + _doff))
  _bssva=$((_dva + CC_DAN))
  _leva=$((_dva + _dseg_vsz))

  _fi=0
  while [ "$_fi" -lt "$CC_NFX" ]; do
    eval "_fk=\$CFXK_${_fi}; _fo=\$CFXO_${_fi}; _ft=\$CFXT_${_fi}"
    case $_fk in
    1)
      eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
      [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
      a64_patch_b26_sh "$_fo" "$_fno" ;;
    3) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_rva + _ft)) ;;
    4) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_dva + _ft)) ;;
    5) a64_patch_adrp_sh "$_fo" $((_tva + _fo)) $((_bssva + _ft)) ;;
    esac
    _fi=$((_fi + 1))
  done

  _nslots=$(( (_le_off + 4095) / 4096 ))
  _cd_hdr=88; _id_len=12
  _cd_sz=$((_cd_hdr + _id_len + _nslots * 32))
  _sig_sz=$((20 + _cd_sz))
  _le_vsz=$(( (_sig_sz + _p16 - 1) & ~(_p16 - 1) ))
  if [ $((_le_off + _sig_sz)) -gt 4194304 ]; then cc_err_sh 0 "output Mach-O exceeds 4 MiB limit"; return 1; fi

  # Build 712-byte Mach-O header + 9 load commands in MOHD_0..711
  A64_MHN=0
  a64_mh_u32_sh 0xFEEDFACF; a64_mh_u32_sh 0x0100000C; a64_mh_u32_sh 0; a64_mh_u32_sh 2
  a64_mh_u32_sh 9; a64_mh_u32_sh 680; a64_mh_u32_sh 0x00200085; a64_mh_u32_sh 0
  # 1. __PAGEZERO (72 B)
  a64_mh_u32_sh 25; a64_mh_u32_sh 72; a64_mh_strpad_sh "__PAGEZERO" 16
  a64_mh_u64_sh 0; a64_mh_u64_sh "$_bva"; a64_mh_u64_sh 0; a64_mh_u64_sh 0
  a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0
  # 2. __TEXT + __text + __cstring (232 B)
  a64_mh_u32_sh 25; a64_mh_u32_sh 232; a64_mh_strpad_sh "__TEXT" 16
  a64_mh_u64_sh "$_bva"; a64_mh_u64_sh "$_tseg_sz"; a64_mh_u64_sh 0; a64_mh_u64_sh "$_tseg_sz"
  a64_mh_u32_sh 5; a64_mh_u32_sh 5; a64_mh_u32_sh 2; a64_mh_u32_sh 0
  a64_mh_strpad_sh "__text" 16; a64_mh_strpad_sh "__TEXT" 16
  a64_mh_u64_sh "$_tva"; a64_mh_u64_sh "$CC_TXN"; a64_mh_u32_sh "$_toff"; a64_mh_u32_sh 2
  a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0x80000400; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0
  a64_mh_strpad_sh "__cstring" 16; a64_mh_strpad_sh "__TEXT" 16
  a64_mh_u64_sh "$_rva"; a64_mh_u64_sh "$CC_RON"; a64_mh_u32_sh "$_ro_off"; a64_mh_u32_sh 0
  a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 2; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0
  # 3. __DATA + __data (152 B)
  a64_mh_u32_sh 25; a64_mh_u32_sh 152; a64_mh_strpad_sh "__DATA" 16
  a64_mh_u64_sh "$_dva"; a64_mh_u64_sh "$_dseg_vsz"; a64_mh_u64_sh "$_doff"; a64_mh_u64_sh "$_dseg_fsz"
  a64_mh_u32_sh 3; a64_mh_u32_sh 3; a64_mh_u32_sh 1; a64_mh_u32_sh 0
  a64_mh_strpad_sh "__data" 16; a64_mh_strpad_sh "__DATA" 16
  if [ "$CC_DAN" -gt 0 ]; then _dsec_sz=$CC_DAN; else _dsec_sz=8; fi
  a64_mh_u64_sh "$_dva"; a64_mh_u64_sh "$_dsec_sz"; a64_mh_u32_sh "$_doff"; a64_mh_u32_sh 3
  a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0; a64_mh_u32_sh 0
  # 4. __LINKEDIT (72 B)
  a64_mh_u32_sh 25; a64_mh_u32_sh 72; a64_mh_strpad_sh "__LINKEDIT" 16
  a64_mh_u64_sh "$_leva"; a64_mh_u64_sh "$_le_vsz"; a64_mh_u64_sh "$_le_off"; a64_mh_u64_sh "$_sig_sz"
  a64_mh_u32_sh 1; a64_mh_u32_sh 1; a64_mh_u32_sh 0; a64_mh_u32_sh 0
  # 5. LC_LOAD_DYLINKER (32 B)
  a64_mh_u32_sh 14; a64_mh_u32_sh 32; a64_mh_u32_sh 12; a64_mh_strpad_sh "/usr/lib/dyld" 20
  # 6. LC_LOAD_DYLIB (56 B)
  a64_mh_u32_sh 12; a64_mh_u32_sh 56; a64_mh_u32_sh 24; a64_mh_u32_sh 2
  a64_mh_u32_sh 0x05270000; a64_mh_u32_sh 0x00010000; a64_mh_strpad_sh "/usr/lib/libSystem.B.dylib" 32
  # 7. LC_BUILD_VERSION macOS 11.0 (24 B)
  a64_mh_u32_sh 50; a64_mh_u32_sh 24; a64_mh_u32_sh 1
  a64_mh_u32_sh 0x000B0000; a64_mh_u32_sh 0x000B0000; a64_mh_u32_sh 0
  # 8. LC_MAIN (24 B)
  a64_mh_u32_sh 0x80000028; a64_mh_u32_sh 24; a64_mh_u64_sh "$_toff"; a64_mh_u64_sh 0
  # 9. LC_CODE_SIGNATURE (16 B)
  a64_mh_u32_sh 29; a64_mh_u32_sh 16; a64_mh_u32_sh "$_le_off"; a64_mh_u32_sh "$_sig_sz"

  mkl; _mo=$RET
  _i=0; while [ "$_i" -lt "$A64_MHN" ]; do eval "lpushi \"\$_mo\" \"\$MOHD_${_i}\""; _i=$((_i + 1)); done
  _i=$A64_MHN; while [ "$_i" -lt "$_toff" ]; do lpush "$_mo" "$_zvid"; _i=$((_i + 1)); done
  _i=0; while [ "$_i" -lt "$CC_TXN" ]; do eval "lpushi \"\$_mo\" \"\$CCTX_${_i}\""; _i=$((_i + 1)); done
  _i=0; while [ "$_i" -lt "$CC_RON" ]; do eval "lpushi \"\$_mo\" \"\$CCRO_${_i}\""; _i=$((_i + 1)); done
  _i=$_ro_end; while [ "$_i" -lt "$_doff" ]; do lpush "$_mo" "$_zvid"; _i=$((_i + 1)); done
  _i=0; while [ "$_i" -lt "$CC_DAN" ]; do eval "lpushi \"\$_mo\" \"\$CCDA_${_i}\""; _i=$((_i + 1)); done
  _i=$_da_end; while [ "$_i" -lt "$_le_off" ]; do lpush "$_mo" "$_zvid"; _i=$((_i + 1)); done

  # SuperBlob + CS_CodeDirectory v2.4 (big-endian)
  a64_be32_sh "$_mo" 0xFADE0CC0
  a64_be32_sh "$_mo" "$_sig_sz"
  a64_be32_sh "$_mo" 1
  a64_be32_sh "$_mo" 0
  a64_be32_sh "$_mo" 20

  a64_be32_sh "$_mo" 0xFADE0C02
  a64_be32_sh "$_mo" "$_cd_sz"
  a64_be32_sh "$_mo" 0x00020400
  a64_be32_sh "$_mo" 0x00020002
  a64_be32_sh "$_mo" $((_cd_hdr + _id_len))
  a64_be32_sh "$_mo" "$_cd_hdr"
  a64_be32_sh "$_mo" 0
  a64_be32_sh "$_mo" "$_nslots"
  a64_be32_sh "$_mo" "$_le_off"
  lpushi "$_mo" 32; lpushi "$_mo" 2; lpushi "$_mo" 0; lpushi "$_mo" 12
  a64_be32_sh "$_mo" 0
  a64_be32_sh "$_mo" 0
  a64_be32_sh "$_mo" 0
  a64_be32_sh "$_mo" 0
  a64_be64_sh "$_mo" 0
  a64_be64_sh "$_mo" 0
  a64_be64_sh "$_mo" "$_tseg_sz"
  a64_be64_sh "$_mo" 1
  for _cb in 115 104 105 109 117 45 97 114 109 54 52 0; do lpushi "$_mo" "$_cb"; done

  # Compute pure-core SHA-256 hash for every 4096-byte page slot!
  _s=0
  while [ "$_s" -lt "$_nslots" ]; do
    _p0=$((_s * 4096))
    _p1=$((_p0 + 4096)); [ "$_p1" -gt "$_le_off" ] && _p1=$_le_off
    _plen=$((_p1 - _p0))
    if [ "$_plen" -eq 4096 ] && { { [ "$_p0" -ge "$_ro_end" ] && [ "$_p1" -le "$_doff" ]; } || [ "$_p0" -ge "$_da_end" ]; }; then
      # Guaranteed 4096-byte all-zero page: exact SHA-256(0x00 * 4096)
      for _zb in 173 127 172 178 88 111 198 233 102 192 4 215 209 209 107 2 79 88 5 255 124 180 124 122 133 218 189 139 72 137 44 167; do
        lpushi "$_mo" "$_zb"
      done
    else
      _k=0
      while [ "$_k" -lt "$_plen" ]; do
        _p=$((_p0 + _k))
        if [ "$_p" -lt "$A64_MHN" ]; then eval "SHAB_${_k}=\$MOHD_${_p}"
        elif [ "$_p" -ge "$_toff" ] && [ "$_p" -lt "$_ro_off" ]; then eval "SHAB_${_k}=\$CCTX_$((_p - _toff))"
        elif [ "$_p" -ge "$_ro_off" ] && [ "$_p" -lt "$_ro_end" ]; then eval "SHAB_${_k}=\$CCRO_$((_p - _ro_off))"
        elif [ "$_p" -ge "$_doff" ] && [ "$_p" -lt "$_da_end" ]; then eval "SHAB_${_k}=\$CCDA_$((_p - _doff))"
        else eval "SHAB_${_k}=0"; fi
        _k=$((_k + 1))
      done
      sha256_bytes_sh "$_plen"
      _di=0
      while [ "$_di" -lt 32 ]; do eval "lpushi \"\$_mo\" \"\$SHAD_${_di}\""; _di=$((_di + 1)); done
    fi
    _s=$((_s + 1))
  done

  RET=$_mo; return 0
}
