# @doc-module Stage-0 WebAssembly (wasm32/WASI) Backend
# @doc-desc Zero-Emscripten, zero-LLVM Stage-0 C0 compiler emitting standalone WebAssembly 1.0 MVP + WASI Preview 1 (.wasm) executables running natively in browsers (WebAssembly.instantiate), Node.js, Deno, Bun, and wasmtime.
# @doc-c-peer src/c/29m_builtins_cc_wasm32.c

# ---- Built-in Zero-Libc WASI Preview 1 C Runtime Preamble (bit-exact to C) -
CC_WASM32_PRE_SH='void exit(int c) { _shimu_wasi(0, c, 0, 0); }
long write(int fd, void *buf, long n) { return _shimu_wasi(1, fd, (long)buf, n); }
long read(int fd, void *buf, long n) { return _shimu_wasi(2, fd, (long)buf, n); }
long strlen(char *s) { long n = 0; while (s[n]) n++; return n; }
int strcmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(char *a, char *b, long n) { while (n > 0 && *a && *a == *b) { a++; b++; n--; } if (n <= 0) return 0; return (unsigned char)*a - (unsigned char)*b; }
char *strcpy(char *d, char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }
void *memcpy(void *d, void *s, long n) { char *a = (char *)d; char *b = (char *)s; long i = 0; while (i < n) { a[i] = b[i]; i++; } return d; }
void *memset(void *d, int c, long n) { char *a = (char *)d; long i = 0; while (i < n) { a[i] = (char)c; i++; } return d; }
int memcmp(void *a, void *b, long n) { unsigned char *p = (unsigned char *)a; unsigned char *q = (unsigned char *)b; long i = 0; while (i < n) { if (p[i] != q[i]) return p[i] - q[i]; i++; } return 0; }
void *malloc(long n) {
  if (n <= 0) n = 1;
  if (n > 1073741824) return 0;
  long tot = ((n + 15) & -16) + 16;
  unsigned long base = (unsigned long)_shimu_wasi(3, tot, 0, 0);
  if (!base) return 0;
  *((long *)base) = n;
  return (void *)(base + 16UL);
}
void *calloc(long cnt, long sz) { if (cnt < 0 || sz < 0) return 0; if (cnt > 0 && sz > 1073741824 / cnt) return 0; long n = cnt * sz; void *p = malloc(n); if (p) memset(p, 0, n); return p; }
void *realloc(void *p, long n) {
  if (!p) return malloc(n);
  long old = *(((long *)p) - 2);
  if (n <= old) return p;
  void *q = malloc(n);
  if (!q) return 0;
  memcpy(q, p, old);
  return q;
}
void free(void *p) { (void)p; }
int putchar(int c) { char b = (char)c; return (int)write(1, &b, 1); }
int puts(char *s) { write(1, s, strlen(s)); putchar(10); return 0; }
long atoi(char *s) {
  long neg = 0; long v = 0;
  while (*s == 32 || *s == 9 || *s == 10 || *s == 13) s++;
  if (*s == 45) { neg = 1; s++; } else if (*s == 43) s++;
  while (*s >= 48 && *s <= 57) { v = v * 10 + (*s - 48); s++; }
  return neg ? -v : v;
}
int _cc_putu_w(unsigned long v, unsigned long base, char *digs, int neg, int w, int left, int zpad) {
  char buf[32]; int n = 0;
  if (v == 0) { buf[n++] = 48; }
  else { while (v > 0) { buf[n++] = digs[v % base]; v = v / base; } }
  int tot = n + (neg ? 1 : 0);
  int pad = w > tot ? w - tot : 0;
  if (!left && !zpad) { int k = 0; while (k < pad) { putchar(32); k++; } }
  if (neg) putchar(45);
  if (!left && zpad) { int k = 0; while (k < pad) { putchar(48); k++; } }
  int i = n - 1; while (i >= 0) { putchar(buf[i]); i--; }
  if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }
  return tot + pad;
}
int printf(char *fmt, ...) {
  long *ap = ((long *)&fmt) + 1;
  int out = 0;
  while (*fmt) {
    if (*fmt != 37) { putchar(*fmt); out++; fmt++; continue; }
    fmt++;
    int left = 0; int zpad = 0; int w = 0;
    while (*fmt == 45 || *fmt == 43 || *fmt == 32 || *fmt == 35 || *fmt == 48) {
      if (*fmt == 45) left = 1;
      else if (*fmt == 48) zpad = 1;
      fmt++;
    }
    while (*fmt >= 48 && *fmt <= 57) { w = w * 10 + (*fmt - 48); fmt++; }
    if (*fmt == 46) { fmt++; while (*fmt >= 48 && *fmt <= 57) fmt++; }
    int is_l = 0;
    while (*fmt == 108) { is_l = 1; fmt++; }
    if (*fmt == 0) break;
    if (*fmt == 37) { putchar(37); out++; }
    else if (*fmt == 99) { putchar((int)*ap++); out++; }
    else if (*fmt == 115) {
      char *s = (char *)*ap++; if (!s) s = "(null)";
      long l = strlen(s); int pad = w > (int)l ? w - (int)l : 0;
      if (!left) { int k = 0; while (k < pad) { putchar(32); k++; } }
      write(1, s, l);
      if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }
      out = out + (int)l + pad;
    } else if (*fmt == 100 || *fmt == 105) {
      long v = is_l ? *ap++ : (long)((int)*ap++);
      unsigned long uv = v < 0 ? (unsigned long)(0 - v) : (unsigned long)v;
      out = out + _cc_putu_w(uv, 10, "0123456789", v < 0 ? 1 : 0, w, left, zpad);
    } else if (*fmt == 117) {
      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);
      out = out + _cc_putu_w(uv, 10, "0123456789", 0, w, left, zpad);
    } else if (*fmt == 120 || *fmt == 88) {
      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);
      out = out + _cc_putu_w(uv, 16, *fmt == 88 ? "0123456789ABCDEF" : "0123456789abcdef", 0, w, left, zpad);
    } else if (*fmt == 112) {
      unsigned long uv = (unsigned long)*ap++;
      write(1, "0x", 2); out = out + 2 + _cc_putu_w(uv, 16, "0123456789abcdef", 0, 0, 0, 0);
    } else { putchar(37); putchar(*fmt); out = out + 2; }
    fmt++;
  }
  return out;
}
'

# ---- Wasm Active Body & Module Byte-Buffer Helpers -------------------------
# Active function body writes into WMB_${WM_FI}_${WM_BN}; length in WM_BN
wm_b1_sh() { eval "WMB_${WM_FI}_${WM_BN}=\$1"; WM_BN=$((WM_BN + 1)); }
wm_bn_sh() { for _wb in "$@"; do eval "WMB_${WM_FI}_${WM_BN}=\$_wb"; WM_BN=$((WM_BN + 1)); done; }
wm_uleb_sh() {
  _uv=$1
  while :; do
    _ub=$((_uv & 127)); _uv=$((_uv >> 7))
    [ "$_uv" -ne 0 ] && _ub=$((_ub | 128))
    wm_b1_sh "$_ub"
    [ "$_uv" -eq 0 ] && break
  done
}
wm_sleb_sh() {
  _sv=$1
  while :; do
    _sb=$((_sv & 127))
    if [ "$_sv" -lt 0 ]; then _sv=$(( ~((~_sv) >> 7) )); else _sv=$((_sv >> 7)); fi
    if { [ "$_sv" -eq 0 ] && [ $((_sb & 64)) -eq 0 ]; } || { [ "$_sv" -eq -1 ] && [ $((_sb & 64)) -ne 0 ]; }; then
      wm_b1_sh "$_sb"; break
    fi
    wm_b1_sh $((_sb | 128))
  done
}
wm_sleb5_sh() {
  _v=$1
  wm_b1_sh $(( (_v & 127) | 128 ))
  wm_b1_sh $(( ((_v >> 7) & 127) | 128 ))
  wm_b1_sh $(( ((_v >> 14) & 127) | 128 ))
  wm_b1_sh $(( ((_v >> 21) & 127) | 128 ))
  wm_b1_sh $(( (_v >> 28) & 7 ))
}
wm_patch_sleb5_sh() {
  # wm_patch_sleb5_sh <fidx> <off> <val>
  _pf=$1; _po=$2; _pv=$3
  eval "WMB_${_pf}_${_po}=$(( (_pv & 127) | 128 ))"
  eval "WMB_${_pf}_$((_po + 1))=$(( ((_pv >> 7) & 127) | 128 ))"
  eval "WMB_${_pf}_$((_po + 2))=$(( ((_pv >> 14) & 127) | 128 ))"
  eval "WMB_${_pf}_$((_po + 3))=$(( ((_pv >> 21) & 127) | 128 ))"
  eval "WMB_${_pf}_$((_po + 4))=$(( (_pv >> 28) & 7 ))"
}
wm_add_fix_sh() {
  # wm_add_fix_sh <kind> <off> <target>
  eval "WMFF_${WM_NFX}=\$WM_FI; WMFK_${WM_NFX}=\$1; WMFO_${WM_NFX}=\$2; WMFT_${WM_NFX}=\$3"
  WM_NFX=$((WM_NFX + 1))
}

# List-targeted LEB/string/section emitters (for assembling final module)
wl_uleb_sh() {
  _l=$1; _uv=$2
  while :; do
    _ub=$((_uv & 127)); _uv=$((_uv >> 7))
    [ "$_uv" -ne 0 ] && _ub=$((_ub | 128))
    lpushi "$_l" "$_ub"
    [ "$_uv" -eq 0 ] && break
  done
}
wl_sleb_sh() {
  _l=$1; _sv=$2
  while :; do
    _sb=$((_sv & 127))
    if [ "$_sv" -lt 0 ]; then _sv=$(( ~((~_sv) >> 7) )); else _sv=$((_sv >> 7)); fi
    if { [ "$_sv" -eq 0 ] && [ $((_sb & 64)) -eq 0 ]; } || { [ "$_sv" -eq -1 ] && [ $((_sb & 64)) -ne 0 ]; }; then
      lpushi "$_l" "$_sb"; break
    fi
    lpushi "$_l" $((_sb | 128))
  done
}
wl_bytes_sh() {
  _l=$1; shift
  for _b in "$@"; do lpushi "$_l" "$_b"; done
}
wl_str_sh() {
  _l=$1; _s=$2
  wl_uleb_sh "$_l" "${#_s}"
  while [ -n "$_s" ]; do
    _r=${_s#?}; _c=${_s%"$_r"}; _s=$_r
    ord_byte_sh "$_c"; lpushi "$_l" "$RET"
  done
}
wl_sec_sh() {
  # wl_sec_sh <mod_lid> <sec_id> <sec_lid>
  _ml=$1; _sid=$2; _sl=$3
  llen _sn "$_sl"
  lpushi "$_ml" "$_sid"; wl_uleb_sh "$_ml" "$_sn"
  _i=0
  while [ "$_i" -lt "$_sn" ]; do
    lget _ev "$_sl" "$_i"; lpush "$_ml" "$_ev"
    _i=$((_i + 1))
  done
}

# ---- Wasm Instruction Emitters ---------------------------------------------
wm_i32_sh() { wm_b1_sh 65; wm_sleb_sh "$1"; }
wm_i64_sh() { wm_b1_sh 66; wm_sleb_sh "$1"; }
wm_lget_sh() { wm_b1_sh 32; wm_uleb_sh "$1"; }
wm_lset_sh() { wm_b1_sh 33; wm_uleb_sh "$1"; }
wm_ltee_sh() { wm_b1_sh 34; wm_uleb_sh "$1"; }
wm_gget_sh() { wm_b1_sh 35; wm_uleb_sh "$1"; }
wm_gset_sh() { wm_b1_sh 36; wm_uleb_sh "$1"; }

wm_emit_load_sh() {
  wm_b1_sh 167
  if cc_t_is_ptr_like_sh "$1"; then wm_bn_sh 41 0 0; return; fi
  case $(($1 & 255)) in
  1) wm_bn_sh 48 0 0 ;;
  2) wm_bn_sh 49 0 0 ;;
  3) wm_bn_sh 50 0 0 ;;
  4) wm_bn_sh 51 0 0 ;;
  5) wm_bn_sh 52 0 0 ;;
  6) wm_bn_sh 53 0 0 ;;
  *) wm_bn_sh 41 0 0 ;;
  esac
}

wm_emit_store_sh() {
  wm_lset_sh 1; wm_b1_sh 167; wm_lget_sh 1
  if cc_t_is_ptr_like_sh "$1"; then wm_bn_sh 55 0 0
  else
    case $(($1 & 255)) in
    1|2) wm_bn_sh 60 0 0 ;;
    3|4) wm_bn_sh 61 0 0 ;;
    5|6) wm_bn_sh 62 0 0 ;;
    *)   wm_bn_sh 55 0 0 ;;
    esac
  fi
  wm_lget_sh 1
}

wm_emit_cast_sh() {
  if cc_t_is_ptr_like_sh "$1" || cc_t_is_sv_sh "$1"; then return; fi
  case $(($1 & 255)) in
  1) wm_i64_sh 56; wm_b1_sh 134; wm_i64_sh 56; wm_b1_sh 135 ;;
  2) wm_i64_sh 255; wm_b1_sh 131 ;;
  3) wm_i64_sh 48; wm_b1_sh 134; wm_i64_sh 48; wm_b1_sh 135 ;;
  4) wm_i64_sh 65535; wm_b1_sh 131 ;;
  5) wm_bn_sh 167 172 ;;
  6) wm_bn_sh 167 173 ;;
  esac
}

wm_emit_loc_addr_sh() {
  wm_lget_sh 0
  if [ "$1" -ge 16 ]; then
    _po=$(($1 - 16))
    [ "$_po" -gt 0 ] && { wm_i32_sh "$_po"; wm_b1_sh 106; }
  else
    wm_i32_sh $((-$1)); wm_b1_sh 107
  fi
  wm_b1_sh 173
}

wm_to_bool_i32_sh() { wm_bn_sh 80 69; }

wm_emit_call_sh() {
  # wm_emit_call_sh <fn_id> <is_ind> <ind_ret>
  push_sp
  cc_pk_l_sh; eval "F${SP}_fn=\$1; F${SP}_in=\$2; F${SP}_ir=\$3; F${SP}_cl=\$RET; F${SP}_na=0"
  if [ "$2" -eq 1 ]; then
    wm_lset_sh 1
    wm_gget_sh 0; wm_i32_sh 8; wm_b1_sh 107; wm_gset_sh 0
    wm_gget_sh 0; wm_lget_sh 1; wm_bn_sh 55 0 0
  fi
  if ! cc_at_sh 32; then
    while :; do
      wm_assign_sh || { pop_sp; return 1; }
      eval "F${SP}_na=\$((F${SP}_na + 1))"
      cc_eat_sh 38 || break
    done
  fi
  cc_exp_sh 32 "')'" || { pop_sp; return 1; }
  eval "_fn=\$F${SP}_fn; _in=\$F${SP}_in; _ir=\$F${SP}_ir; _cl=\$F${SP}_cl; _na=\$F${SP}_na"
  pop_sp
  if [ "$_in" -eq 0 ] && [ "$_fn" -ge 0 ]; then
    eval "_en=\$CFNP_${_fn}; _ev=\$CFNV_${_fn}; _enm=\$CFNN_${_fn}"
    if [ "$_en" -ge 0 ]; then
      if [ "$_ev" -eq 1 ]; then
        [ "$_na" -lt "$_en" ] && { cc_err_sh "$_cl" "too few arguments to '${_enm}'"; return 1; }
      elif [ "$_na" -ne "$_en" ]; then
        cc_err_sh "$_cl" "wrong number of arguments to '${_enm}' (expected ${_en}, got ${_na})"; return 1
      fi
    fi
  fi
  if [ "$_na" -gt 0 ]; then
    wm_gget_sh 0; wm_i32_sh $((_na * 8)); wm_b1_sh 107; wm_gset_sh 0
    _k=$((_na - 1))
    while [ "$_k" -ge 0 ]; do
      wm_lset_sh 1; wm_gget_sh 0; wm_lget_sh 1
      wm_bn_sh 55 0; wm_uleb_sh $((_k * 8))
      _k=$((_k - 1))
    done
  fi
  if [ "$_in" -eq 1 ]; then
    wm_gget_sh 0; wm_bn_sh 40 0; wm_uleb_sh $((_na * 8))
    wm_bn_sh 17 3 0
    wm_gget_sh 0; wm_i32_sh $(( (_na + 1) * 8 )); wm_b1_sh 106; wm_gset_sh 0
    WM_LVK=0; WM_LVAS=0; RET=$_ir; return 0
  fi
  eval "_fnm=\$CFNN_${_fn}; _frt=\$CFNR_${_fn}"
  if [ "$_fnm" = "_shimu_wasi" ]; then _wfn=4; else _wfn=$((5 + _fn)); fi
  wm_b1_sh 16; wm_uleb_sh "$_wfn"
  if [ "$_na" -gt 0 ]; then
    wm_gget_sh 0; wm_i32_sh $((_na * 8)); wm_b1_sh 106; wm_gset_sh 0
  fi
  WM_LVK=0; WM_LVAS=0; RET=$_frt; return 0
}

wm_emit_inc_dec_sh() {
  # wm_emit_inc_dec_sh <is_inc> <is_post> <type>
  _ii=$1; _ip=$2; _it=$3
  _st=1
  if cc_t_is_deref_ptr_sh "$_it"; then cc_t_ptr_dec_sh "$_it"; cc_type_size_sh "$RET"; _st=$RET; fi
  wm_ltee_sh 2; wm_emit_load_sh "$_it"
  if [ "$_ip" -eq 1 ]; then
    wm_lset_sh 1; wm_lget_sh 2; wm_lget_sh 1; wm_i64_sh "$_st"
    if [ "$_ii" -eq 1 ]; then wm_b1_sh 124; else wm_b1_sh 125; fi
    wm_emit_cast_sh "$_it"
    wm_lset_sh 2; wm_b1_sh 167; wm_lget_sh 2
    if cc_t_is_ptr_like_sh "$_it"; then wm_bn_sh 55 0 0
    else
      case $((_it & 255)) in
      1|2) wm_bn_sh 60 0 0 ;;
      3|4) wm_bn_sh 61 0 0 ;;
      5|6) wm_bn_sh 62 0 0 ;;
      *)   wm_bn_sh 55 0 0 ;;
      esac
    fi
    wm_lget_sh 1
  else
    wm_i64_sh "$_st"
    if [ "$_ii" -eq 1 ]; then wm_b1_sh 124; else wm_b1_sh 125; fi
    wm_emit_cast_sh "$_it"
    wm_lset_sh 1; wm_lget_sh 2; wm_lget_sh 1; wm_emit_store_sh "$_it"
  fi
  WM_LVK=0; WM_LVAS=0; RET=$_it
}

wm_primary_sh() {
  [ "$CC_ERR" -ne 0 ] && { RET=5; return 1; }
  WM_LVK=0; WM_LVAS=0
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 2 ]; then
    eval "_v=\$CTV_${CC_TP}; _nt=\$CTNT_${CC_TP}"; CC_TP=$((CC_TP + 1))
    wm_i64_sh "$_v"; RET=$_nt; return 0
  fi
  if [ "$_k" -eq 3 ]; then
    eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
    cc_ro_add_bytes_sh "$_sb"; _ro=$RET
    wm_b1_sh 66; wm_add_fix_sh 3 "$WM_BN" "$_ro"; wm_sleb5_sh 0
    RET=257; return 0
  fi
  if cc_eat_sh 31; then
    wm_expr_sh || return 1; _t=$RET
    cc_exp_sh 32 "')'" || return 1; RET=$_t; return 0
  fi
  if [ "$_k" -eq 1 ]; then
    cc_pk_s_sh; _nm=$RET; cc_pk_l_sh; _ln=$RET
    CC_TP=$((CC_TP + 1))
    eval "if [ \"\${CENM_${CCG}_${_nm}+set}\" = set ]; then wm_i64_sh \"\$CENM_${CCG}_${_nm}\"; RET=5; return 0; fi"
    _li=-1; cc_find_loc_sh "$_nm" && _li=$RET
    if [ "$_li" -ge 0 ]; then
      eval "_lo=\$CLCO_${_li}; _t=\$CLCT_${_li}; _al=\$CLCA_${_li}"
      wm_emit_loc_addr_sh "$_lo"
      if [ "$_al" -gt 0 ]; then
        cc_t_ptr_inc_sh "$_t"; _pt=$RET; cc_type_size_sh "$_t"
        WM_LVK=2; WM_LVT=$_pt; WM_LVE=$WM_BN; WM_LVAS=$((RET * _al))
        RET=$_pt; return 0
      fi
      _pre=$WM_BN
      if ! cc_t_is_sv_sh "$_t"; then wm_emit_load_sh "$_t"; fi
      WM_LVK=1; WM_LVT=$_t; WM_LVB=$_pre; WM_LVE=$WM_BN
      RET=$_t; return 0
    fi
    eval "_gi=\${CGLM_${CCG}_${_nm}:--1}"
    if [ "$_gi" -ge 0 ]; then
      eval "_gd=\$CGLD_${_gi}; _go=\$CGLO_${_gi}; _t=\$CGLT_${_gi}; _al=\$CGLA_${_gi}"
      wm_b1_sh 66
      if [ "$_gd" -eq 1 ]; then wm_add_fix_sh 4 "$WM_BN" "$_go"; else wm_add_fix_sh 5 "$WM_BN" "$_go"; fi
      wm_sleb5_sh 0
      if [ "$_al" -gt 0 ]; then
        cc_t_ptr_inc_sh "$_t"; _pt=$RET; cc_type_size_sh "$_t"
        WM_LVK=2; WM_LVT=$_pt; WM_LVE=$WM_BN; WM_LVAS=$((RET * _al))
        RET=$_pt; return 0
      fi
      _pre=$WM_BN
      if ! cc_t_is_sv_sh "$_t"; then wm_emit_load_sh "$_t"; fi
      WM_LVK=1; WM_LVT=$_t; WM_LVB=$_pre; WM_LVE=$WM_BN
      RET=$_t; return 0
    fi
    if cc_eat_sh 31; then
      eval "_fi=\${CFNM_${CCG}_${_nm}:--1}"
      [ "$_fi" -lt 0 ] && { cc_get_or_add_fn_sh "$_nm" 5; _fi=$RET; }
      wm_emit_call_sh "$_fi" 0 5; return $?
    fi
    eval "_fi=\${CFNM_${CCG}_${_nm}:--1}"
    if [ "$_fi" -ge 0 ]; then
      wm_b1_sh 66; wm_add_fix_sh 2 "$WM_BN" "$_fi"; wm_sleb5_sh 0
      eval "_frt=\$CFNR_${_fi}"; cc_mk_fnptr_sh "$_frt" 0; return 0
    fi
    cc_err_sh "$_ln" "undeclared identifier '${_nm}'"; return 1
  fi
  cc_pk_l_sh; cc_err_sh "$RET" "expected expression"; return 1
}

wm_postfix_sh() {
  wm_primary_sh || return 1
  push_sp; eval "F${SP}_t=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    eval "_t=\$F${SP}_t"
    if cc_eat_sh 31; then
      if ! cc_t_is_fnptr_sh "$_t"; then cc_pk_l_sh; cc_err_sh "$RET" "called object is not a function"; pop_sp; return 1; fi
      wm_emit_call_sh -1 1 $((_t & 65535)) || { pop_sp; return 1; }
      eval "F${SP}_t=\$RET"
    elif cc_eat_sh 35; then
      if ! cc_t_is_deref_ptr_sh "$_t"; then cc_pk_l_sh; cc_err_sh "$RET" "subscripted value is not a pointer"; pop_sp; return 1; fi
      cc_t_ptr_dec_sh "$_t"; _et=$RET; cc_type_size_sh "$_et"; _esz=$RET
      eval "F${SP}_et=\$_et; F${SP}_ez=\$_esz"
      wm_expr_sh || { pop_sp; return 1; }
      cc_exp_sh 36 "']'" || { pop_sp; return 1; }
      eval "_et=\$F${SP}_et; _esz=\$F${SP}_ez"
      [ "$_esz" -gt 1 ] && { wm_i64_sh "$_esz"; wm_b1_sh 126; }
      wm_b1_sh 124
      _pre=$WM_BN
      if ! cc_t_is_sv_sh "$_et"; then wm_emit_load_sh "$_et"; fi
      WM_LVK=1; WM_LVT=$_et; WM_LVB=$_pre; WM_LVE=$WM_BN; WM_LVAS=0
      eval "F${SP}_t=\$_et"
    elif cc_at_sh 39 || cc_at_sh 40; then
      _ia=0; cc_eat_sh 40 && _ia=1
      [ "$_ia" -eq 0 ] && CC_TP=$((CC_TP + 1))
      cc_at_sh 1 || { cc_pk_l_sh; cc_err_sh "$RET" "expected struct field name"; pop_sp; return 1; }
      cc_pk_s_sh; _fn=$RET; CC_TP=$((CC_TP + 1))
      _tb=$((_t & 255)); _tp=$(( (_t >> 8) & 255 ))
      if [ "$_ia" -eq 1 ]; then
        if ! cc_t_is_deref_ptr_sh "$_t" || [ "$_tp" -ne 1 ] || [ "$_tb" -lt 16 ]; then
          cc_pk_l_sh; cc_err_sh "$RET" "-> requires pointer to struct"; pop_sp; return 1
        fi
        _sid=$((_tb - 16))
      else
        if ! cc_t_is_sv_sh "$_t"; then cc_pk_l_sh; cc_err_sh "$RET" ". requires struct value"; pop_sp; return 1; fi
        _sid=$((_tb - 16))
      fi
      eval "_nf=\$CSF_${CCG}_${_sid}"; _fi=-1; _k=0
      while [ "$_k" -lt "$_nf" ]; do
        eval "_cfn=\$CSFN_${CCG}_${_sid}_${_k}"
        [ "$_cfn" = "$_fn" ] && { _fi=$_k; break; }
        _k=$((_k + 1))
      done
      [ "$_fi" -lt 0 ] && { cc_pk_l_sh; cc_err_sh "$RET" "no field '${_fn}' in struct"; pop_sp; return 1; }
      eval "_fo=\$CSFO_${CCG}_${_sid}_${_fi}; _ft=\$CSFT_${CCG}_${_sid}_${_fi}; _fal=\$CSFA_${CCG}_${_sid}_${_fi}"
      [ "$_fo" -gt 0 ] && { wm_i64_sh "$_fo"; wm_b1_sh 124; }
      if [ "$_fal" -gt 0 ]; then
        cc_t_ptr_inc_sh "$_ft"; _pt=$RET; cc_type_size_sh "$_ft"
        WM_LVK=2; WM_LVT=$_pt; WM_LVE=$WM_BN; WM_LVAS=$((RET * _fal))
        eval "F${SP}_t=\$_pt"
      else
        _pre=$WM_BN
        if ! cc_t_is_sv_sh "$_ft"; then wm_emit_load_sh "$_ft"; fi
        WM_LVK=1; WM_LVT=$_ft; WM_LVB=$_pre; WM_LVE=$WM_BN; WM_LVAS=0
        eval "F${SP}_t=\$_ft"
      fi
    elif cc_at_sh 54 || cc_at_sh 55; then
      _ii=0; cc_at_sh 54 && _ii=1; CC_TP=$((CC_TP + 1))
      if [ "$WM_LVK" -ne 1 ] || [ "$WM_LVE" -ne "$WM_BN" ] || cc_t_is_sv_sh "$WM_LVT"; then
        cc_pk_l_sh; cc_err_sh "$RET" "invalid increment target"; pop_sp; return 1
      fi
      WM_BN=$WM_LVB
      wm_emit_inc_dec_sh "$_ii" 1 "$WM_LVT"
      eval "F${SP}_t=\$RET"
    else break; fi
  done
  eval "RET=\$F${SP}_t"; pop_sp; return 0
}

wm_unary_sh() {
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "expression nesting depth exceeded"; return 1; fi
  _res=5; _rc=0
  if cc_at_sh 31 && cc_is_type_start_sh $((CC_TP + 1)); then
    CC_TP=$((CC_TP + 1))
    if cc_parse_type_name_sh; then
      push_sp; eval "F${SP}_ct=\$RET"
      if cc_exp_sh 32 "')'" && wm_unary_sh; then
        eval "_ct=\$F${SP}_ct"; wm_emit_cast_sh "$_ct"; WM_LVK=0; WM_LVAS=0; _res=$_ct
      else _rc=1; fi
      pop_sp
    else _rc=1; fi
  elif cc_eat_sh 14; then
    _sz=0
    if cc_at_sh 31 && cc_is_type_start_sh $((CC_TP + 1)); then
      CC_TP=$((CC_TP + 1))
      if cc_parse_type_name_sh; then
        _st=$RET; cc_exp_sh 32 "')'" || _rc=1
        [ "$_rc" -eq 0 ] && { cc_type_size_sh "$_st"; _sz=$RET; }
      else _rc=1; fi
    else
      _hp=0; cc_eat_sh 31 && _hp=1
      push_sp; eval "F${SP}_sb=\$WM_BN; F${SP}_sf=\$WM_NFX; F${SP}_sr=\$CC_RON; F${SP}_hp=\$_hp"
      WM_LVK=0; WM_LVAS=0
      if [ "$_hp" -eq 1 ]; then wm_expr_sh || _rc=1; else wm_unary_sh || _rc=1; fi
      _et=$RET; eval "_hp=\$F${SP}_hp"
      [ "$_rc" -eq 0 ] && [ "$_hp" -eq 1 ] && { cc_exp_sh 32 "')'" || _rc=1; }
      if [ "$_rc" -eq 0 ]; then
        if [ "$WM_LVAS" -gt 0 ] && [ "$WM_LVE" -eq "$WM_BN" ]; then _sz=$WM_LVAS
        else cc_type_size_sh "$_et"; _sz=$RET; fi
      fi
      eval "WM_BN=\$F${SP}_sb; WM_NFX=\$F${SP}_sf; CC_RON=\$F${SP}_sr"; pop_sp
    fi
    [ "$_rc" -eq 0 ] && { wm_i64_sh "$_sz"; WM_LVK=0; WM_LVAS=0; _res=8; }
  elif cc_eat_sh 44; then
    if wm_unary_sh; then cc_promote_sh "$RET"; _res=$RET; WM_LVK=0; WM_LVAS=0; else _rc=1; fi
  elif cc_eat_sh 45; then
    wm_i64_sh 0
    if wm_unary_sh; then
      cc_promote_sh "$RET"; _res=$RET; wm_b1_sh 125
      if [ "$_res" -eq 5 ] || [ "$_res" -eq 6 ]; then wm_emit_cast_sh "$_res"; fi
      WM_LVK=0; WM_LVAS=0
    else _rc=1; fi
  elif cc_eat_sh 52; then
    if wm_unary_sh; then
      cc_promote_sh "$RET"; _res=$RET; wm_i64_sh -1; wm_b1_sh 133
      if [ "$_res" -eq 5 ] || [ "$_res" -eq 6 ]; then wm_emit_cast_sh "$_res"; fi
      WM_LVK=0; WM_LVAS=0
    else _rc=1; fi
  elif cc_eat_sh 53; then
    wm_unary_sh || _rc=1
    [ "$_rc" -eq 0 ] && { wm_bn_sh 80 173; WM_LVK=0; WM_LVAS=0; _res=5; }
  elif cc_eat_sh 49; then
    _isfn=0
    if cc_at_sh 1; then
      cc_pk_s_sh; _nm=$RET
      if ! cc_find_loc_sh "$_nm"; then
        eval "_gi=\${CGLM_${CCG}_${_nm}:--1}; _fi=\${CFNM_${CCG}_${_nm}:--1}"
        if [ "$_gi" -lt 0 ] && [ "$_fi" -ge 0 ]; then
          CC_TP=$((CC_TP + 1))
          wm_b1_sh 66; wm_add_fix_sh 2 "$WM_BN" "$_fi"; wm_sleb5_sh 0
          eval "_frt=\$CFNR_${_fi}"; cc_mk_fnptr_sh "$_frt" 0; _res=$RET; _isfn=1
        fi
      fi
    fi
    if [ "$_isfn" -eq 0 ]; then
      WM_LVK=0; WM_LVAS=0
      if wm_unary_sh; then
        _et=$RET
        if [ "$WM_LVK" -eq 1 ] && [ "$WM_LVE" -eq "$WM_BN" ]; then
          WM_BN=$WM_LVB; cc_t_ptr_inc_sh "$WM_LVT"; _res=$RET
        elif [ "$WM_LVK" -eq 2 ] && [ "$WM_LVE" -eq "$WM_BN" ]; then
          _res=$_et
        else cc_pk_l_sh; cc_err_sh "$RET" "cannot take address of non-lvalue"; _rc=1; fi
      else _rc=1; fi
    fi
    WM_LVK=0; WM_LVAS=0
  elif cc_eat_sh 46; then
    if wm_unary_sh; then
      _pt=$RET
      if cc_t_is_fnptr_sh "$_pt"; then WM_LVK=0; WM_LVAS=0; _res=$_pt
      elif ! cc_t_is_deref_ptr_sh "$_pt"; then cc_pk_l_sh; cc_err_sh "$RET" "cannot dereference non-pointer"; _rc=1
      else
        cc_t_ptr_dec_sh "$_pt"; _dt=$RET; _pre=$WM_BN
        if ! cc_t_is_sv_sh "$_dt"; then wm_emit_load_sh "$_dt"; fi
        WM_LVK=1; WM_LVT=$_dt; WM_LVB=$_pre; WM_LVE=$WM_BN; WM_LVAS=0; _res=$_dt
      fi
    else _rc=1; fi
  elif cc_at_sh 54 || cc_at_sh 55; then
    push_sp; _ii=0; cc_at_sh 54 && _ii=1; CC_TP=$((CC_TP + 1)); eval "F${SP}_ii=\$_ii"
    WM_LVK=0; WM_LVAS=0
    if wm_unary_sh; then
      eval "_ii=\$F${SP}_ii"
      if [ "$WM_LVK" -ne 1 ] || [ "$WM_LVE" -ne "$WM_BN" ] || cc_t_is_sv_sh "$WM_LVT"; then
        cc_pk_l_sh; cc_err_sh "$RET" "invalid increment target"; _rc=1
      else WM_BN=$WM_LVB; wm_emit_inc_dec_sh "$_ii" 0 "$WM_LVT"; _res=$RET; fi
    else _rc=1; fi
    pop_sp
  else
    wm_postfix_sh || _rc=1; _res=$RET
  fi
  CC_DEP=$((CC_DEP - 1))
  RET=$_res; return "$_rc"
}

wm_mul_sh() {
  wm_unary_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    case $_op in 46|47|48) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    wm_unary_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    _u=0; if [ "$_ct" -eq 6 ] || [ "$_ct" -eq 8 ]; then _u=1; fi
    if [ "$_op" -eq 46 ]; then wm_b1_sh 126
    elif [ "$_op" -eq 47 ]; then if [ "$_u" -eq 1 ]; then wm_b1_sh 128; else wm_b1_sh 127; fi
    else if [ "$_u" -eq 1 ]; then wm_b1_sh 130; else wm_b1_sh 129; fi; fi
    if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

wm_add_sh() {
  wm_mul_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 44 ] && [ "$_op" -ne 45 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    wm_mul_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    _lp=0; cc_t_is_deref_ptr_sh "$_lt" && _lp=1
    _rp=0; cc_t_is_deref_ptr_sh "$_rt" && _rp=1
    if [ "$_op" -eq 44 ]; then
      if [ "$_lp" -eq 1 ] && [ "$_rp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { wm_i64_sh "$RET"; wm_b1_sh 126; }
        wm_b1_sh 124
      elif [ "$_rp" -eq 1 ] && [ "$_lp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_rt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { wm_lset_sh 1; wm_i64_sh "$RET"; wm_b1_sh 126; wm_lget_sh 1; }
        wm_b1_sh 124; eval "F${SP}_lt=\$_rt"
      else
        cc_common_type_sh "$_lt" "$_rt"; _ct=$RET; wm_b1_sh 124
        if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
        eval "F${SP}_lt=\$_ct"
      fi
    else
      if [ "$_lp" -eq 1 ] && [ "$_rp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { wm_i64_sh "$RET"; wm_b1_sh 126; }
        wm_b1_sh 125
      elif [ "$_lp" -eq 1 ] && [ "$_rp" -eq 1 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; _sz=$RET
        wm_b1_sh 125; [ "$_sz" -gt 1 ] && { wm_i64_sh "$_sz"; wm_b1_sh 127; }
        eval "F${SP}_lt=7"
      else
        cc_common_type_sh "$_lt" "$_rt"; _ct=$RET; wm_b1_sh 125
        if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
        eval "F${SP}_lt=\$_ct"
      fi
    fi
    WM_LVK=0; WM_LVAS=0
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

wm_shift_sh() {
  wm_add_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 56 ] && [ "$_op" -ne 57 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    wm_add_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_promote_sh "$_lt"; _plt=$RET
    _u=0; if [ "$_plt" -eq 6 ] || [ "$_plt" -eq 8 ] || cc_t_is_ptr_like_sh "$_plt"; then _u=1; fi
    if [ "$_op" -eq 56 ]; then wm_b1_sh 134
    elif [ "$_u" -eq 1 ]; then wm_b1_sh 136
    else wm_b1_sh 135; fi
    if [ "$_plt" -eq 5 ] || [ "$_plt" -eq 6 ]; then wm_emit_cast_sh "$_plt"; fi
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=\$_plt"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

wm_rel_sh() {
  wm_shift_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    case $_op in 60|61|62|63) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    wm_shift_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    _u=0; if [ "$_ct" -eq 6 ] || [ "$_ct" -eq 8 ]; then _u=1; fi
    case $_op in
    60) if [ "$_u" -eq 1 ]; then wm_b1_sh 84; else wm_b1_sh 83; fi ;;
    61) if [ "$_u" -eq 1 ]; then wm_b1_sh 88; else wm_b1_sh 87; fi ;;
    62) if [ "$_u" -eq 1 ]; then wm_b1_sh 86; else wm_b1_sh 85; fi ;;
    63) if [ "$_u" -eq 1 ]; then wm_b1_sh 90; else wm_b1_sh 89; fi ;;
    esac
    wm_b1_sh 173; WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

wm_eq_sh() {
  wm_rel_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ]; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 58 ] && [ "$_op" -ne 59 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    wm_rel_sh || { pop_sp; return 1; }
    eval "_op=\$F${SP}_op"
    if [ "$_op" -eq 58 ]; then wm_b1_sh 81; else wm_b1_sh 82; fi
    wm_b1_sh 173; WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

wm_band_sh() {
  wm_eq_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 49; do
    wm_eq_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"; cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    wm_b1_sh 131; if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
wm_bxor_sh() {
  wm_band_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 51; do
    wm_band_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"; cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    wm_b1_sh 133; if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
wm_bor_sh() {
  wm_bxor_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 50; do
    wm_bxor_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"; cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    wm_b1_sh 132; if [ "$_ct" -eq 5 ] || [ "$_ct" -eq 6 ]; then wm_emit_cast_sh "$_ct"; fi
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
wm_land_sh() {
  wm_bor_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 64; do
    wm_to_bool_i32_sh; wm_bn_sh 4 126; WM_CD=$((WM_CD + 1))
    wm_bor_sh || { pop_sp; return 1; }
    wm_to_bool_i32_sh; wm_bn_sh 173 5; wm_i64_sh 0; wm_b1_sh 11; WM_CD=$((WM_CD - 1))
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
wm_lor_sh() {
  wm_land_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 65; do
    wm_to_bool_i32_sh; wm_bn_sh 4 126; WM_CD=$((WM_CD + 1))
    wm_i64_sh 1; wm_b1_sh 5
    wm_land_sh || { pop_sp; return 1; }
    wm_to_bool_i32_sh; wm_bn_sh 173 11; WM_CD=$((WM_CD - 1))
    WM_LVK=0; WM_LVAS=0; eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
wm_ternary_sh() {
  wm_lor_sh || return 1
  if ! cc_eat_sh 42; then return 0; fi
  push_sp
  wm_to_bool_i32_sh; wm_bn_sh 4 126; WM_CD=$((WM_CD + 1))
  wm_expr_sh || { pop_sp; return 1; }; eval "F${SP}_t1=\$RET"
  cc_exp_sh 43 "':'" || { pop_sp; return 1; }
  wm_b1_sh 5
  wm_ternary_sh || { pop_sp; return 1; }; _t2=$RET
  wm_b1_sh 11; WM_CD=$((WM_CD - 1))
  eval "_t1=\$F${SP}_t1"; pop_sp
  WM_LVK=0; WM_LVAS=0
  if cc_t_is_ptr_like_sh "$_t1" || cc_t_is_sv_sh "$_t1"; then RET=$_t1
  elif cc_t_is_ptr_like_sh "$_t2" || cc_t_is_sv_sh "$_t2"; then RET=$_t2
  else cc_common_type_sh "$_t1" "$_t2"; fi
  return 0
}

wm_assign_sh() {
  wm_ternary_sh || return 1; _t=$RET
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -lt 66 ] || [ "$_k" -gt 76 ]; then RET=$_t; return 0; fi
  CC_TP=$((CC_TP + 1))
  if [ "$WM_LVK" -ne 1 ] || [ "$WM_LVE" -ne "$WM_BN" ] || cc_t_is_sv_sh "$WM_LVT"; then
    cc_pk_l_sh; cc_err_sh "$RET" "invalid assignment target"; return 1
  fi
  push_sp; eval "F${SP}_lt=\$WM_LVT; F${SP}_op=\$_k"
  WM_BN=$WM_LVB; WM_LVK=0; WM_LVAS=0
  if [ "$_k" -eq 66 ]; then
    wm_assign_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt"
    wm_emit_cast_sh "$_lt"; wm_emit_store_sh "$_lt"
  else
    eval "_lt=\$F${SP}_lt"
    wm_lset_sh 1
    wm_gget_sh 0; wm_i32_sh 8; wm_b1_sh 107; wm_gset_sh 0
    wm_gget_sh 0; wm_lget_sh 1; wm_bn_sh 55 0 0
    wm_lget_sh 1; wm_emit_load_sh "$_lt"
    wm_assign_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    _u=0; if [ "$_lt" -eq 6 ] || [ "$_lt" -eq 8 ] || cc_t_is_ptr_like_sh "$_lt"; then _u=1; fi
    case $_op in
    67|68)
      if cc_t_is_deref_ptr_sh "$_lt"; then cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; [ "$RET" -gt 1 ] && { wm_i64_sh "$RET"; wm_b1_sh 126; }; fi
      if [ "$_op" -eq 67 ]; then wm_b1_sh 124; else wm_b1_sh 125; fi ;;
    69) wm_b1_sh 126 ;;
    70) if [ "$_u" -eq 1 ]; then wm_b1_sh 128; else wm_b1_sh 127; fi ;;
    73) if [ "$_u" -eq 1 ]; then wm_b1_sh 130; else wm_b1_sh 129; fi ;;
    74) wm_b1_sh 131 ;;
    75) wm_b1_sh 132 ;;
    76) wm_b1_sh 133 ;;
    71) wm_b1_sh 134 ;;
    72) if [ "$_u" -eq 1 ]; then wm_b1_sh 136; else wm_b1_sh 135; fi ;;
    esac
    wm_emit_cast_sh "$_lt"; wm_lset_sh 2
    wm_gget_sh 0; wm_bn_sh 41 0 0
    wm_gget_sh 0; wm_i32_sh 8; wm_b1_sh 106; wm_gset_sh 0
    wm_lget_sh 2; wm_emit_store_sh "$_lt"
  fi
  eval "RET=\$F${SP}_lt"; pop_sp; WM_LVK=0; WM_LVAS=0; return 0
}

wm_expr_sh() {
  wm_assign_sh || return 1; _t=$RET
  while [ "$CC_ERR" -eq 0 ] && cc_eat_sh 38; do
    wm_b1_sh 26; wm_assign_sh || return 1; _t=$RET
  done
  RET=$_t; return 0
}

wm_local_decl_sh() {
  if cc_at_sh 27; then cc_pk_l_sh; cc_err_sh "$RET" "static local variables are not supported"; return 1; fi
  cc_parse_base_type_sh || return 1
  push_sp; eval "F${SP}_bt=\$RET"
  while :; do
    eval "_bt=\$F${SP}_bt"
    cc_parse_decl_sh "$_bt" || { pop_sp; return 1; }
    _t=$RET; _nm=$CC_DNM; _al=$CC_DAL
    [ -z "$_nm" ] && { cc_pk_l_sh; cc_err_sh "$RET" "expected variable name"; pop_sp; return 1; }
    _dl=$((CC_NLOC - 1))
    while [ "$_dl" -ge 0 ]; do
      eval "_dls=\$CLCS_${_dl}; _dln=\$CLCN_${_dl}"
      [ "$_dls" -ne "$CC_SCP" ] && break
      [ "$_dln" = "$_nm" ] && { cc_pk_l_sh; cc_err_sh "$RET" "duplicate local variable '${_nm}'"; pop_sp; return 1; }
      _dl=$((_dl - 1))
    done
    cc_type_size_sh "$_t"; _sz=$RET
    [ "$_sz" -le 0 ] && { cc_pk_l_sh; cc_err_sh "$RET" "incomplete variable type"; pop_sp; return 1; }
    if [ "$_al" -gt 0 ]; then _tot=$((_sz * _al)); else _tot=$_sz; fi
    [ "$_tot" -lt 8 ] && _tot=8
    _tot=$(( (_tot + 7) & ~7 ))
    if [ "$_tot" -gt 131072 ] || [ $((WM_FRM + _tot)) -gt 131072 ]; then
      cc_pk_l_sh; cc_err_sh "$RET" "local stack frame exceeds 128 KiB limit"; pop_sp; return 1
    fi
    WM_FRM=$((WM_FRM + _tot)); _off=$((-WM_FRM))
    cc_add_loc_sh "$_nm" "$_t" "$_al" "$_off"
    if cc_eat_sh 66; then
      [ "$_al" -gt 0 ] && { cc_pk_l_sh; cc_err_sh "$RET" "local array initializer not supported"; pop_sp; return 1; }
      eval "F${SP}_t=\$_t"
      wm_emit_loc_addr_sh "$_off"
      wm_assign_sh || { pop_sp; return 1; }
      eval "_t=\$F${SP}_t"
      wm_emit_cast_sh "$_t"; wm_emit_store_sh "$_t"; wm_b1_sh 26
    fi
    cc_eat_sh 38 || break
  done
  pop_sp
  cc_exp_sh 37 "';'"
}

wm_block_sh() {
  cc_exp_sh 33 "'{'" || return 1
  CC_SCP=$((CC_SCP + 1))
  push_sp; eval "F${SP}_sl=\$CC_NLOC"
  while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
    if cc_is_type_start_sh "$CC_TP"; then wm_local_decl_sh || { pop_sp; return 1; }
    else wm_stmt_sh || { pop_sp; return 1; }; fi
  done
  cc_exp_sh 34 "'}'" || { pop_sp; return 1; }
  eval "CC_NLOC=\$F${SP}_sl"; pop_sp
  CC_SCP=$((CC_SCP - 1)); return 0
}

wm_stmt_sh() {
  [ "$CC_ERR" -ne 0 ] && return 1
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "statement nesting depth exceeded"; return 1; fi
  _rc=0
  if cc_at_sh 33; then
    wm_block_sh || _rc=1
  elif cc_eat_sh 37; then
    :
  elif cc_eat_sh 25; then
    if ! cc_at_sh 37; then wm_expr_sh || _rc=1; [ "$_rc" -eq 0 ] && wm_emit_cast_sh "$CC_CRET"
    else wm_i64_sh 0; fi
    [ "$_rc" -eq 0 ] && { cc_exp_sh 37 "';'" || _rc=1; }
    [ "$_rc" -eq 0 ] && { wm_lget_sh 0; wm_gset_sh 0; wm_b1_sh 15; }
  elif cc_eat_sh 15; then
    if cc_exp_sh 31 "'('" && wm_expr_sh && cc_exp_sh 32 "')'"; then
      wm_to_bool_i32_sh; wm_bn_sh 4 64; WM_CD=$((WM_CD + 1))
      wm_stmt_sh || _rc=1
      if [ "$_rc" -eq 0 ] && cc_eat_sh 16; then wm_b1_sh 5; wm_stmt_sh || _rc=1; fi
      wm_b1_sh 11; WM_CD=$((WM_CD - 1))
    else _rc=1; fi
  elif cc_eat_sh 17; then
    if cc_exp_sh 31 "'('"; then
      wm_bn_sh 2 64; WM_CD=$((WM_CD + 1)); _bd=$WM_CD
      wm_bn_sh 3 64; WM_CD=$((WM_CD + 1)); _cd=$WM_CD
      push_sp; eval "F${SP}_bd=\$_bd; F${SP}_cd=\$_cd"
      if wm_expr_sh && cc_exp_sh 32 "')'"; then
        eval "_bd=\$F${SP}_bd; _cd=\$F${SP}_cd"
        wm_b1_sh 80; wm_b1_sh 13; wm_uleb_sh $((WM_CD - _bd))
        eval "WMBD_${WM_BSP}=\$_bd"; WM_BSP=$((WM_BSP + 1))
        eval "WMCD_${WM_CSP}=\$_cd"; WM_CSP=$((WM_CSP + 1))
        wm_stmt_sh || _rc=1
        WM_BSP=$((WM_BSP - 1)); WM_CSP=$((WM_CSP - 1))
        eval "_cd=\$F${SP}_cd"
        wm_b1_sh 12; wm_uleb_sh $((WM_CD - _cd))
      else _rc=1; fi
      pop_sp
      wm_bn_sh 11 11; WM_CD=$((WM_CD - 2))
    else _rc=1; fi
  elif cc_eat_sh 18; then
    wm_bn_sh 2 64; WM_CD=$((WM_CD + 1)); _bd=$WM_CD
    wm_bn_sh 3 64; WM_CD=$((WM_CD + 1)); _ld=$WM_CD
    wm_bn_sh 2 64; WM_CD=$((WM_CD + 1)); _cd=$WM_CD
    push_sp; eval "F${SP}_ld=\$_ld"
    eval "WMBD_${WM_BSP}=\$_bd"; WM_BSP=$((WM_BSP + 1))
    eval "WMCD_${WM_CSP}=\$_cd"; WM_CSP=$((WM_CSP + 1))
    wm_stmt_sh || _rc=1
    WM_BSP=$((WM_BSP - 1)); WM_CSP=$((WM_CSP - 1))
    wm_b1_sh 11; WM_CD=$((WM_CD - 1))
    if [ "$_rc" -eq 0 ] && cc_exp_sh 17 "'while'" && cc_exp_sh 31 "'('" && wm_expr_sh && cc_exp_sh 32 "')'" && cc_exp_sh 37 "';'"; then
      eval "_ld=\$F${SP}_ld"
      wm_to_bool_i32_sh; wm_b1_sh 13; wm_uleb_sh $((WM_CD - _ld))
    else _rc=1; fi
    pop_sp
    wm_bn_sh 11 11; WM_CD=$((WM_CD - 2))
  elif cc_eat_sh 19; then
    if cc_exp_sh 31 "'('"; then
      CC_SCP=$((CC_SCP + 1))
      push_sp; eval "F${SP}_sl=\$CC_NLOC"
      if ! cc_at_sh 37; then
        if cc_is_type_start_sh "$CC_TP"; then wm_local_decl_sh || _rc=1
        else { wm_expr_sh && wm_b1_sh 26 && cc_exp_sh 37 "';'"; } || _rc=1; fi
      else CC_TP=$((CC_TP + 1)); fi
      if [ "$_rc" -eq 0 ]; then
        wm_bn_sh 2 64; WM_CD=$((WM_CD + 1)); _bd=$WM_CD
        wm_bn_sh 3 64; WM_CD=$((WM_CD + 1)); _ld=$WM_CD
        eval "F${SP}_bd=\$_bd; F${SP}_ld=\$_ld"
        if ! cc_at_sh 37; then
          wm_expr_sh || _rc=1
          [ "$_rc" -eq 0 ] && { eval "_bd=\$F${SP}_bd"; wm_b1_sh 80; wm_b1_sh 13; wm_uleb_sh $((WM_CD - _bd)); }
        fi
        [ "$_rc" -eq 0 ] && { cc_exp_sh 37 "';'" || _rc=1; }
        _sp0=$CC_TP; _pd=1
        while [ "$_rc" -eq 0 ] && ! cc_at_sh 0 && [ "$_pd" -gt 0 ]; do
          if cc_at_sh 31; then _pd=$((_pd + 1))
          elif cc_at_sh 32; then _pd=$((_pd - 1)); [ "$_pd" -eq 0 ] && break; fi
          CC_TP=$((CC_TP + 1))
        done
        _sp1=$CC_TP; eval "F${SP}_s0=\$_sp0; F${SP}_s1=\$_sp1"
        [ "$_rc" -eq 0 ] && { cc_exp_sh 32 "')'" || _rc=1; }
        wm_bn_sh 2 64; WM_CD=$((WM_CD + 1)); _cd=$WM_CD
        eval "_bd=\$F${SP}_bd; WMBD_${WM_BSP}=\$_bd"; WM_BSP=$((WM_BSP + 1))
        eval "WMCD_${WM_CSP}=\$_cd"; WM_CSP=$((WM_CSP + 1))
        [ "$_rc" -eq 0 ] && { wm_stmt_sh || _rc=1; }
        WM_BSP=$((WM_BSP - 1)); WM_CSP=$((WM_CSP - 1))
        wm_b1_sh 11; WM_CD=$((WM_CD - 1))
        _ab=$CC_TP
        eval "_s0=\$F${SP}_s0; _s1=\$F${SP}_s1; _ld=\$F${SP}_ld"
        if [ "$_rc" -eq 0 ] && [ "$_s0" -lt "$_s1" ]; then
          CC_TP=$_s0; wm_expr_sh || _rc=1; [ "$_rc" -eq 0 ] && wm_b1_sh 26
        fi
        CC_TP=$_ab
        [ "$_rc" -eq 0 ] && { wm_b1_sh 12; wm_uleb_sh $((WM_CD - _ld)); }
        wm_bn_sh 11 11; WM_CD=$((WM_CD - 2))
      fi
      eval "CC_NLOC=\$F${SP}_sl"; pop_sp
      CC_SCP=$((CC_SCP - 1))
    else _rc=1; fi
  elif cc_eat_sh 23; then
    cc_exp_sh 37 "';'" || _rc=1
    if [ "$_rc" -eq 0 ]; then
      if [ "$WM_BSP" -le 0 ]; then cc_pk_l_sh; cc_err_sh "$RET" "'break' outside loop"; _rc=1
      else eval "_bd=\$WMBD_$((WM_BSP - 1))"; wm_b1_sh 12; wm_uleb_sh $((WM_CD - _bd)); fi
    fi
  elif cc_eat_sh 24; then
    cc_exp_sh 37 "';'" || _rc=1
    if [ "$_rc" -eq 0 ]; then
      if [ "$WM_CSP" -le 0 ]; then cc_pk_l_sh; cc_err_sh "$RET" "'continue' outside loop"; _rc=1
      else eval "_cd=\$WMCD_$((WM_CSP - 1))"; wm_b1_sh 12; wm_uleb_sh $((WM_CD - _cd)); fi
    fi
  else
    if wm_expr_sh; then wm_b1_sh 26; cc_exp_sh 37 "';'" || _rc=1; else _rc=1; fi
  fi
  CC_DEP=$((CC_DEP - 1))
  return "$_rc"
}

cc_compile_to_wasm32_sh() {
  # cc_compile_to_wasm32_sh <user_src> <use_preamble> <defines_mid_or_0> -> RET=byte_list_lid (bit-exact to C)
  _usrc=$1; _upre=$2; _udef=$3
  if [ "${#_usrc}" -gt 524288 ]; then rerr "cc/compile: source exceeds 512 KiB limit"; return 1; fi
  CCG=$(( ${CCG:-0} + 1 ))
  CC_ERR=0; CC_NT=0; CC_TP=0
  CC_TXN=0; CC_RON=0; CC_DAN=0; CC_BSS=0
  CC_NST=0; CC_NGL=0; CC_NFN=0; CC_NLOC=0; CC_NFX=0
  CC_DEP=0; CC_BSP=0; CC_BN=0; CC_CSP=0; CC_CN=0; CC_FRM=0; CC_CRET=5; CC_SCP=1; CC_PRE_LINES=0
  CC_PP_LEN=0; CC_PP_STEPS=0
  WM_NFX=0; WM_LVK=0; WM_LVT=7; WM_LVB=0; WM_LVE=0; WM_LVAS=0; WM_CD=0; WM_BSP=0; WM_CSP=0; WM_FRM=0

  eval "CTDM_${CCG}_size_t=8; CTDM_${CCG}_ssize_t=7; CTDM_${CCG}_int64_t=7; CTDM_${CCG}_uint64_t=8"
  eval "CTDM_${CCG}_int32_t=5; CTDM_${CCG}_uint32_t=6; CTDM_${CCG}_int16_t=3; CTDM_${CCG}_uint16_t=4"
  eval "CTDM_${CCG}_int8_t=1; CTDM_${CCG}_uint8_t=2"

  if [ "$_upre" -eq 1 ]; then
    _full="${CC_WASM32_PRE_SH}${_usrc}"
    _pr_rem=$CC_WASM32_PRE_SH
    while :; do
      case $_pr_rem in *"$NL"*) CC_PRE_LINES=$((CC_PRE_LINES + 1)); _pr_rem=${_pr_rem#*"$NL"} ;; *) break ;; esac
    done
  else
    _full=$_usrc
  fi
  cc_preprocess_sh "$_full" "$_udef" 4 || return 1
  cc_lex_sh "$RET" || return 1

  cc_get_or_add_fn_sh "main" 5; _main_id=$RET; eval "WMBL_${_main_id}=0"
  cc_get_or_add_fn_sh "_shimu_wasi" 7; _wasi_id=$RET
  eval "CFND_${_wasi_id}=1; CFNP_${_wasi_id}=4; CFNV_${_wasi_id}=0; WMBL_${_wasi_id}=0"

  while ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
    cc_eat_sh 37 && continue
    if cc_eat_sh 13; then
      cc_parse_base_type_sh || return 1
      cc_parse_decl_sh "$RET" || return 1
      [ -n "$CC_DNM" ] && eval "CTDM_${CCG}_${CC_DNM}=\$RET"
      cc_exp_sh 37 "';'" || return 1
      continue
    fi
    cc_parse_base_type_sh || return 1; _base=$RET
    cc_eat_sh 37 && continue
    cc_parse_decl_sh "$_base" || return 1
    _t=$RET; _nm=$CC_DNM; _al=$CC_DAL
    [ -z "$_nm" ] && { cc_pk_l_sh; cc_err_sh "$RET" "expected declaration name"; return 1; }

    if cc_eat_sh 31; then
      cc_get_or_add_fn_sh "$_nm" "$_t"; _fi=$RET
      eval "CFNR_${_fi}=\$_t"
      CC_NLOC=0; CC_SCP=1; WM_FRM=0; CC_CRET=$_t
      _np=0; _va=0
      if ! cc_at_sh 32; then
        eval "_k0=\$CTK_${CC_TP}; _k1=\${CTK_$((CC_TP + 1)):-0}"
        if [ "$_k0" -eq 4 ] && [ "$_k1" -eq 32 ]; then
          CC_TP=$((CC_TP + 1))
        else
          while :; do
            if cc_eat_sh 41; then _va=1; break; fi
            cc_parse_base_type_sh || return 1
            cc_parse_decl_sh "$RET" || return 1
            _pt=$RET; _pn=$CC_DNM; _pal=$CC_DAL
            [ "$_pal" -ne 0 ] && { cc_t_ptr_inc_sh "$_pt"; _pt=$RET; }
            [ -n "$_pn" ] && cc_add_loc_sh "$_pn" "$_pt" 0 $((16 + _np * 8))
            _np=$((_np + 1))
            cc_eat_sh 38 || break
          done
        fi
      fi
      cc_exp_sh 32 "')'" || return 1
      if cc_eat_sh 37; then
        eval "_ep=\$CFNP_${_fi}"
        [ "$_ep" -lt 0 ] && eval "CFNP_${_fi}=\$_np; CFNV_${_fi}=\$_va"
        CC_NLOC=0; continue
      fi
      eval "_fdef=\$CFND_${_fi}"
      [ "$_fdef" -ne 0 ] && { cc_pk_l_sh; cc_err_sh "$RET" "duplicate function '${_nm}'"; return 1; }
      eval "CFND_${_fi}=1; CFNP_${_fi}=\$_np; CFNV_${_fi}=\$_va"
      WM_FI=$_fi; WM_BN=0; WM_CD=0; WM_BSP=0; WM_CSP=0
      wm_gget_sh 0; wm_lset_sh 0
      wm_gget_sh 0; wm_b1_sh 65; _fsz_off=$WM_BN; wm_sleb5_sh 0; wm_b1_sh 107; wm_gset_sh 0
      wm_block_sh || return 1
      wm_i64_sh 0; wm_lget_sh 0; wm_gset_sh 0; wm_b1_sh 11
      _afsz=$(( (WM_FRM + 15) & ~15 ))
      wm_patch_sleb5_sh "$WM_FI" "$_fsz_off" "$_afsz"
      eval "WMBL_${WM_FI}=\$WM_BN"
      CC_NLOC=0; continue
    fi

    # Globals
    while :; do
      eval "_eg=\${CGLM_${CCG}_${_nm}:--1}"
      [ "$_eg" -ge 0 ] && { cc_pk_l_sh; cc_err_sh "$RET" "duplicate global '${_nm}'"; return 1; }
      cc_type_size_sh "$_t"; _sz=$RET; cc_type_align_sh "$_t"; _aln=$RET
      _hi=0; cc_eat_sh 66 && _hi=1
      if [ "$_al" -eq -1 ] && [ "$_hi" -eq 1 ]; then
        _tb=$((_t & 255))
        if cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t" && { [ "$_tb" -eq 1 ] || [ "$_tb" -eq 2 ]; }; then
          eval "_al=\$((CTSL_${CC_TP} + 1))"
        elif cc_at_sh 33; then
          cc_count_brace_init_sh; _al=$RET
        fi
      fi
      _gi=$CC_NGL; CC_NGL=$((CC_NGL + 1))
      eval "CGLM_${CCG}_${_nm}=\$_gi; CGLT_${_gi}=\$_t; CGLA_${_gi}=\$_al"
      if [ "$_hi" -eq 1 ]; then
        cc_da_align_sh "$_aln"
        eval "CGLD_${_gi}=1; CGLO_${_gi}=\$CC_DAN"
        _tb=$((_t & 255))
        if [ "$_al" -gt 0 ] && cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t" && { [ "$_tb" -eq 1 ] || [ "$_tb" -eq 2 ]; }; then
          eval "_sb=\$CTS_${CC_TP}; _sl=\$CTSL_${CC_TP}"; CC_TP=$((CC_TP + 1))
          _k=0
          for _b in $_sb; do [ "$_k" -ge "$_al" ] && break; cc_da_put_sh "$_b" 1; _k=$((_k + 1)); done
          while [ "$_k" -lt "$_al" ]; do cc_da_put_sh 0 1; _k=$((_k + 1)); done
        elif [ "$_al" -ne 0 ] && cc_eat_sh 33; then
          _k=0
          while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
            if cc_at_sh 3 && cc_t_is_ptr_like_sh "$_t"; then
              eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
              if [ "$_al" -lt 0 ] || [ "$_k" -lt "$_al" ]; then
                cc_ro_add_bytes_sh "$_sb"; cc_add_fix_sh 6 "$CC_DAN" "$RET"; cc_da_put_sh 0 8
              fi
            else
              cc_ce_expr_sh || return 1
              if [ "$_al" -lt 0 ] || [ "$_k" -lt "$_al" ]; then cc_da_put_sh "$RET" "$_sz"; fi
            fi
            _k=$((_k + 1)); cc_eat_sh 38 || break
          done
          cc_exp_sh 34 "'}'" || return 1
          if [ "$_al" -lt 0 ]; then if [ "$_k" -gt 0 ]; then _al=$_k; else _al=1; fi; eval "CGLA_${_gi}=\$_al"; fi
          while [ "$_k" -lt "$_al" ]; do cc_da_put_sh 0 "$_sz"; _k=$((_k + 1)); done
        elif cc_at_sh 3 && cc_t_is_ptr_like_sh "$_t"; then
          eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
          cc_ro_add_bytes_sh "$_sb"; cc_add_fix_sh 6 "$CC_DAN" "$RET"; cc_da_put_sh 0 8
        else
          cc_ce_expr_sh || return 1; cc_da_put_sh "$RET" "$_sz"
        fi
      else
        CC_BSS=$(( (CC_BSS + _aln - 1) & ~(_aln - 1) ))
        eval "CGLD_${_gi}=0; CGLO_${_gi}=\$CC_BSS"
        if [ "$_al" -gt 0 ]; then CC_BSS=$((CC_BSS + _sz * _al)); else CC_BSS=$((CC_BSS + _sz)); fi
      fi
      cc_eat_sh 38 || break
      cc_parse_decl_sh "$_base" || return 1; _t=$RET; _nm=$CC_DNM; _al=$CC_DAL
    done
    cc_exp_sh 37 "';'" || return 1
  done

  eval "_mdef=\$CFND_${_main_id}"
  [ "$_mdef" -eq 0 ] && { cc_err_sh 0 "undefined entry point 'main'"; return 1; }
  _i=0
  while [ "$_i" -lt "$CC_NFN" ]; do
    eval "_fd=\$CFND_${_i}; _fnm=\$CFNN_${_i}"
    [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
    _i=$((_i + 1))
  done

  _ro_base=4096
  _da_base=$(( (_ro_base + CC_RON + 7) & ~7 ))
  _bss_base=$((_da_base + CC_DAN))
  _bss_end=$(( (_bss_base + CC_BSS + 15) & ~15 ))
  _stack_top=$((_bss_end + 262144))
  _init_pages=$(( (_stack_top + 65535) / 65536 + 4 ))
  [ "$_init_pages" -lt 16 ] && _init_pages=16

  # Patch data-section string pointers
  _i=0
  while [ "$_i" -lt "$CC_NFX" ]; do
    eval "_fk=\$CFXK_${_i}; _fo=\$CFXO_${_i}; _ft=\$CFXT_${_i}"
    [ "$_fk" -eq 6 ] && cc_patch64_sh "CCDA" "$_fo" $((_ro_base + _ft))
    _i=$((_i + 1))
  done
  # Patch Wasm code fixups (5-byte SLEB128)
  _i=0
  while [ "$_i" -lt "$WM_NFX" ]; do
    eval "_ff=\$WMFF_${_i}; _fk=\$WMFK_${_i}; _fo=\$WMFO_${_i}; _ft=\$WMFT_${_i}"
    _val=0
    case $_fk in
    3) _val=$((_ro_base + _ft)) ;;
    4) _val=$((_da_base + _ft)) ;;
    5) _val=$((_bss_base + _ft)) ;;
    2) _val=$((1 + _ft)) ;;
    esac
    wm_patch_sleb5_sh "$_ff" "$_fo" "$_val"
    _i=$((_i + 1))
  done

  # Assemble Wasm 1.0 MVP + WASI Preview 1 binary
  mkl; _mod=$RET
  wl_bytes_sh "$_mod" 0 97 115 109 1 0 0 0

  # Collect JS-callable exportable C functions (defined, non-vararg, 0..6 params, not _* or memory)
  _nexp=0; _i=0
  while [ "$_i" -lt "$CC_NFN" ]; do
    eval "_fd=\$CFND_${_i}; _fnm=\$CFNN_${_i}; _fnp=\$CFNP_${_i}; _fva=\$CFNV_${_i}"
    case "$_fnm" in
      _*|memory) ;;
      *)
        if [ "$_fd" -ne 0 ] && [ "$_fva" -eq 0 ] && [ "$_fnp" -ge 0 ] && [ "$_fnp" -le 6 ]; then
          eval "_WEXP_${_nexp}=\$_i"
          _nexp=$((_nexp + 1))
        fi
        ;;
    esac
    _i=$((_i + 1))
  done

  # Section 1: Type (4 core + 7 export wrapper types (i32 x 0..6)->(i32))
  mkl; _s1=$RET
  wl_uleb_sh "$_s1" 11
  wl_bytes_sh "$_s1" 96 4 127 127 127 127 1 127
  wl_bytes_sh "$_s1" 96 1 127 0
  wl_bytes_sh "$_s1" 96 0 0
  wl_bytes_sh "$_s1" 96 0 1 126
  _k=0
  while [ "$_k" -le 6 ]; do
    lpushi "$_s1" 96; wl_uleb_sh "$_s1" "$_k"
    _p=0; while [ "$_p" -lt "$_k" ]; do lpushi "$_s1" 127; _p=$((_p + 1)); done
    wl_bytes_sh "$_s1" 1 127
    _k=$((_k + 1))
  done
  wl_sec_sh "$_mod" 1 "$_s1"

  # Section 2: Import
  mkl; _s2=$RET
  wl_uleb_sh "$_s2" 3
  wl_str_sh "$_s2" "wasi_snapshot_preview1"; wl_str_sh "$_s2" "fd_write";  lpushi "$_s2" 0; wl_uleb_sh "$_s2" 0
  wl_str_sh "$_s2" "wasi_snapshot_preview1"; wl_str_sh "$_s2" "fd_read";   lpushi "$_s2" 0; wl_uleb_sh "$_s2" 0
  wl_str_sh "$_s2" "wasi_snapshot_preview1"; wl_str_sh "$_s2" "proc_exit"; lpushi "$_s2" 0; wl_uleb_sh "$_s2" 1
  wl_sec_sh "$_mod" 2 "$_s2"

  # Section 3: Function
  mkl; _s3=$RET
  wl_uleb_sh "$_s3" $((2 + CC_NFN + _nexp))
  wl_uleb_sh "$_s3" 2; wl_uleb_sh "$_s3" 3
  _i=0; while [ "$_i" -lt "$CC_NFN" ]; do wl_uleb_sh "$_s3" 3; _i=$((_i + 1)); done
  _k=0; while [ "$_k" -lt "$_nexp" ]; do
    eval "_fi=\$_WEXP_${_k}"
    eval "_fnp=\$CFNP_${_fi}"
    wl_uleb_sh "$_s3" $((4 + _fnp))
    _k=$((_k + 1))
  done
  wl_sec_sh "$_mod" 3 "$_s3"

  # Section 4: Table
  mkl; _s4=$RET
  wl_uleb_sh "$_s4" 1; wl_bytes_sh "$_s4" 112 0; wl_uleb_sh "$_s4" $((1 + CC_NFN))
  wl_sec_sh "$_mod" 4 "$_s4"

  # Section 5: Memory
  mkl; _s5=$RET
  wl_uleb_sh "$_s5" 1; lpushi "$_s5" 0; wl_uleb_sh "$_s5" "$_init_pages"
  wl_sec_sh "$_mod" 5 "$_s5"

  # Section 6: Global
  mkl; _s6=$RET
  wl_uleb_sh "$_s6" 2
  wl_bytes_sh "$_s6" 127 1 65; wl_sleb_sh "$_s6" "$_stack_top"; lpushi "$_s6" 11
  wl_bytes_sh "$_s6" 127 1 65; wl_sleb_sh "$_s6" "$_stack_top"; lpushi "$_s6" 11
  wl_sec_sh "$_mod" 6 "$_s6"

  # Section 7: Export
  mkl; _s7=$RET
  wl_uleb_sh "$_s7" $((2 + _nexp))
  wl_str_sh "$_s7" "memory"; lpushi "$_s7" 2; wl_uleb_sh "$_s7" 0
  wl_str_sh "$_s7" "_start"; lpushi "$_s7" 0; wl_uleb_sh "$_s7" 3
  _k=0; while [ "$_k" -lt "$_nexp" ]; do
    eval "_fi=\$_WEXP_${_k}"
    eval "_fnm=\$CFNN_${_fi}"
    wl_str_sh "$_s7" "$_fnm"; lpushi "$_s7" 0; wl_uleb_sh "$_s7" $((5 + CC_NFN + _k))
    _k=$((_k + 1))
  done
  wl_sec_sh "$_mod" 7 "$_s7"

  # Section 9: Element
  mkl; _s9=$RET
  wl_uleb_sh "$_s9" 1; wl_uleb_sh "$_s9" 0; lpushi "$_s9" 65; wl_sleb_sh "$_s9" 1; lpushi "$_s9" 11
  wl_uleb_sh "$_s9" "$CC_NFN"
  _i=0; while [ "$_i" -lt "$CC_NFN" ]; do wl_uleb_sh "$_s9" $((5 + _i)); _i=$((_i + 1)); done
  wl_sec_sh "$_mod" 9 "$_s9"

  # Section 10: Code
  mkl; _s10=$RET
  wl_uleb_sh "$_s10" $((2 + CC_NFN + _nexp))
  # func 3: _start
  mkl; _fb=$RET
  wl_uleb_sh "$_fb" 0
  wl_bytes_sh "$_fb" 35 0 65; wl_sleb_sh "$_fb" 24; wl_bytes_sh "$_fb" 107 36 0
  wl_bytes_sh "$_fb" 35 0 66; wl_sleb_sh "$_fb" 0; wl_bytes_sh "$_fb" 55 0 0
  wl_bytes_sh "$_fb" 35 0 66; wl_sleb_sh "$_fb" 0; wl_bytes_sh "$_fb" 55 0 8
  wl_bytes_sh "$_fb" 35 0 66; wl_sleb_sh "$_fb" 0; wl_bytes_sh "$_fb" 55 0 16
  lpushi "$_fb" 16; wl_uleb_sh "$_fb" $((5 + _main_id))
  wl_bytes_sh "$_fb" 167 16; wl_uleb_sh "$_fb" 2; lpushi "$_fb" 11
  llen _fbl "$_fb"; wl_uleb_sh "$_s10" "$_fbl"
  _k=0; while [ "$_k" -lt "$_fbl" ]; do lget _v "$_fb" "$_k"; lpush "$_s10" "$_v"; _k=$((_k + 1)); done

  # func 4: _shimu_wasi
  mkl; _fb=$RET
  wl_uleb_sh "$_fb" 1; wl_uleb_sh "$_fb" 8; lpushi "$_fb" 127
  wl_bytes_sh "$_fb" 35 0 33 0
  wl_bytes_sh "$_fb" 32 0 40 0 0  33 1
  wl_bytes_sh "$_fb" 32 0 40 0 8  33 2
  wl_bytes_sh "$_fb" 32 0 40 0 16 33 3
  wl_bytes_sh "$_fb" 32 0 40 0 24 33 4
  # op == 0: proc_exit
  wl_bytes_sh "$_fb" 32 1 69 4 64 32 2 16 2 66 0 15 11
  # op == 1: fd_write
  wl_bytes_sh "$_fb" 32 1 65; wl_sleb_sh "$_fb" 1; wl_bytes_sh "$_fb" 70 4 64
  lpushi "$_fb" 65; wl_sleb_sh "$_fb" 256; wl_bytes_sh "$_fb" 32 3 54 0 0
  lpushi "$_fb" 65; wl_sleb_sh "$_fb" 260; wl_bytes_sh "$_fb" 32 4 54 0 0
  wl_bytes_sh "$_fb" 32 2 65; wl_sleb_sh "$_fb" 256; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 1; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 264; wl_bytes_sh "$_fb" 16 0
  wl_bytes_sh "$_fb" 4 126 66; wl_sleb_sh "$_fb" -1; lpushi "$_fb" 5; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 264; wl_bytes_sh "$_fb" 53 0 0 11 15 11
  # op == 2: fd_read
  wl_bytes_sh "$_fb" 32 1 65; wl_sleb_sh "$_fb" 2; wl_bytes_sh "$_fb" 70 4 64
  lpushi "$_fb" 65; wl_sleb_sh "$_fb" 256; wl_bytes_sh "$_fb" 32 3 54 0 0
  lpushi "$_fb" 65; wl_sleb_sh "$_fb" 260; wl_bytes_sh "$_fb" 32 4 54 0 0
  wl_bytes_sh "$_fb" 32 2 65; wl_sleb_sh "$_fb" 256; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 1; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 264; wl_bytes_sh "$_fb" 16 1
  wl_bytes_sh "$_fb" 4 126 66; wl_sleb_sh "$_fb" -1; lpushi "$_fb" 5; lpushi "$_fb" 65; wl_sleb_sh "$_fb" 264; wl_bytes_sh "$_fb" 53 0 0 11 15 11
  # op == 3: sbrk via memory.grow
  wl_bytes_sh "$_fb" 32 1 65; wl_sleb_sh "$_fb" 3; wl_bytes_sh "$_fb" 70 4 64
  wl_bytes_sh "$_fb" 35 1 33 5
  wl_bytes_sh "$_fb" 32 5 32 2 106 65; wl_sleb_sh "$_fb" 15; wl_bytes_sh "$_fb" 106 65; wl_sleb_sh "$_fb" -16; wl_bytes_sh "$_fb" 113 33 6
  wl_bytes_sh "$_fb" 32 6 63 0 65; wl_sleb_sh "$_fb" 16; wl_bytes_sh "$_fb" 116 75 4 64
  wl_bytes_sh "$_fb" 32 6 63 0 65; wl_sleb_sh "$_fb" 16; wl_bytes_sh "$_fb" 116 107 65; wl_sleb_sh "$_fb" 65535; wl_bytes_sh "$_fb" 106 65; wl_sleb_sh "$_fb" 16; wl_bytes_sh "$_fb" 118 33 7
  wl_bytes_sh "$_fb" 32 7 64 0 65; wl_sleb_sh "$_fb" -1; wl_bytes_sh "$_fb" 70 4 64 66 0 15 11 11
  wl_bytes_sh "$_fb" 32 6 36 1 32 5 173 15 11
  lpushi "$_fb" 66; wl_sleb_sh "$_fb" -1; lpushi "$_fb" 11
  llen _fbl "$_fb"; wl_uleb_sh "$_s10" "$_fbl"
  _k=0; while [ "$_k" -lt "$_fbl" ]; do lget _v "$_fb" "$_k"; lpush "$_s10" "$_v"; _k=$((_k + 1)); done

  # C functions 0..CC_NFN-1
  _i=0
  while [ "$_i" -lt "$CC_NFN" ]; do
    mkl; _fb=$RET
    if [ "$_i" -eq "$_wasi_id" ]; then
      wl_bytes_sh "$_fb" 0 66 0 11
    else
      wl_bytes_sh "$_fb" 2 1 127 2 126
      eval "_bl=\$WMBL_${_i}"
      _k=0; while [ "$_k" -lt "$_bl" ]; do eval "lpushi \"\$_fb\" \"\$WMB_${_i}_${_k}\""; _k=$((_k + 1)); done
    fi
    llen _fbl "$_fb"; wl_uleb_sh "$_s10" "$_fbl"
    _k=0; while [ "$_k" -lt "$_fbl" ]; do lget _v "$_fb" "$_k"; lpush "$_s10" "$_v"; _k=$((_k + 1)); done
    _i=$((_i + 1))
  done
  # Export wrapper thunks: (i32 x np) -> (i32)
  _e=0
  while [ "$_e" -lt "$_nexp" ]; do
    eval "_fi=\$_WEXP_${_e}"
    eval "_fnp=\$CFNP_${_fi}"
    mkl; _fb=$RET
    lpushi "$_fb" 0
    if [ "$_fnp" -gt 0 ]; then
      wl_bytes_sh "$_fb" 35 0 65; wl_sleb_sh "$_fb" $((_fnp * 8)); wl_bytes_sh "$_fb" 107 36 0
      _p=0
      while [ "$_p" -lt "$_fnp" ]; do
        wl_bytes_sh "$_fb" 35 0 32; wl_uleb_sh "$_fb" "$_p"
        wl_bytes_sh "$_fb" 172 55 0; wl_uleb_sh "$_fb" $((_p * 8))
        _p=$((_p + 1))
      done
    fi
    lpushi "$_fb" 16; wl_uleb_sh "$_fb" $((5 + _fi))
    if [ "$_fnp" -gt 0 ]; then
      wl_bytes_sh "$_fb" 35 0 65; wl_sleb_sh "$_fb" $((_fnp * 8)); wl_bytes_sh "$_fb" 106 36 0
    fi
    wl_bytes_sh "$_fb" 167 11
    llen _fbl "$_fb"; wl_uleb_sh "$_s10" "$_fbl"
    _k=0; while [ "$_k" -lt "$_fbl" ]; do lget _v "$_fb" "$_k"; lpush "$_s10" "$_v"; _k=$((_k + 1)); done
    _e=$((_e + 1))
  done
  wl_sec_sh "$_mod" 10 "$_s10"

  # Section 11: Data
  _dseg_len=$(( (_da_base - _ro_base) + CC_DAN ))
  if [ "$_dseg_len" -gt 0 ]; then
    mkl; _s11=$RET
    wl_uleb_sh "$_s11" 1; wl_uleb_sh "$_s11" 0; lpushi "$_s11" 65; wl_sleb_sh "$_s11" "$_ro_base"; lpushi "$_s11" 11
    wl_uleb_sh "$_s11" "$_dseg_len"
    _i=0; while [ "$_i" -lt "$CC_RON" ]; do eval "lpushi \"\$_s11\" \"\$CCRO_${_i}\""; _i=$((_i + 1)); done
    _p=$((_ro_base + CC_RON)); while [ "$_p" -lt "$_da_base" ]; do lpushi "$_s11" 0; _p=$((_p + 1)); done
    _i=0; while [ "$_i" -lt "$CC_DAN" ]; do eval "lpushi \"\$_s11\" \"\$CCDA_${_i}\""; _i=$((_i + 1)); done
    wl_sec_sh "$_mod" 11 "$_s11"
  fi

  RET=$_mod; return 0
}
