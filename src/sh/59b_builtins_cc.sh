# @doc-module Stage-0 C0 Compiler, Zero-GCC Self-Bootstrap & Unified C99 Compiler Expert
# @doc-desc Zero-dependency, zero-blob plain-text Stage-0 C0 compiler emitting static executables from pure core (cc/compile, cc/exec), the Stage-0 -> Stage-1 C89 -> Stage-2 C99-subset bootstrap on a Linux x86_64 host (self/bootstrap), plus unified in-process C99 compiler expert discovery and build frontend (cc/recon, cc/build).
# @doc-c-peer src/c/29k_builtins_cc.c

# @doc-group Zero-Dependency C Compilers & Unified C99 Expert
# @doc-note Plain-text Stage-0 C0 compiler targeting static W^X Linux x86_64/arm64 ELF64, macOS arm64 Mach-O, Windows x86_64 PE, and WASM32 (cc/compile: core; cc/exec: exec+fs-write). In the C and shimu.wasm runtimes, cc/compile with c99 true and target wasm32 selects the built-in Stage-2 compiler for a C99 subset: WASI Preview 1 commands, or zero-import reactors with preamble false. self/bootstrap (fs-write) builds and fixpoint-verifies the Stage-1 C89 and Stage-2 C99-subset compilers on a Linux x86_64 host. Unified in-process C99 Compiler Expert (cc/recon: core; cc/build: C99 with atomic recursive-#include cache, or stage0:true zero-GCC build).
# @doc-fns cc/compile cc/exec cc/recon cc/build self/bootstrap
# @doc-example (get (cc/exec "int main() { puts(\"hello from stage-0\"); return 0; }") "out")

CCG=0

# ---- Built-in Zero-Libc Linux x86_64 C Runtime Preamble --------------------
CC_PREAMBLE_SH='long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }
long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }
long syscall2(long n, long a, long b) { return _shimu_syscall(n, a, b, 0, 0, 0, 0); }
long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }
long syscall4(long n, long a, long b, long c, long d) { return _shimu_syscall(n, a, b, c, d, 0, 0); }
long syscall5(long n, long a, long b, long c, long d, long e) { return _shimu_syscall(n, a, b, c, d, e, 0); }
long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }
void exit(int c) { _shimu_syscall(60, c, 0, 0, 0, 0, 0); }
long read(int fd, void *buf, long n) { return _shimu_syscall(0, fd, (long)buf, n, 0, 0, 0); }
long write(int fd, void *buf, long n) { return _shimu_syscall(1, fd, (long)buf, n, 0, 0, 0); }
int open(char *p, int f, int m) { return (int)_shimu_syscall(2, (long)p, f, m, 0, 0, 0); }
int close(int fd) { return (int)_shimu_syscall(3, fd, 0, 0, 0, 0, 0); }
long lseek(int fd, long o, int w) { return _shimu_syscall(8, fd, o, w, 0, 0, 0); }
long brk(void *p) { return _shimu_syscall(12, (long)p, 0, 0, 0, 0, 0); }
void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(9, (long)a, l, pr, fl, fd, o); }
int munmap(void *a, long l) { return (int)_shimu_syscall(11, (long)a, l, 0, 0, 0, 0); }
int fork(void) { return (int)_shimu_syscall(57, 0, 0, 0, 0, 0, 0); }
int execve(char *p, char **av, char **ev) { return (int)_shimu_syscall(59, (long)p, (long)av, (long)ev, 0, 0, 0); }
int wait4(int pid, int *st, int opt, void *ru) { return (int)_shimu_syscall(61, pid, (long)st, opt, (long)ru, 0, 0); }
long strlen(char *s) { long n = 0; while (s[n]) n++; return n; }
int strcmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(char *a, char *b, long n) { while (n > 0 && *a && *a == *b) { a++; b++; n--; } if (n <= 0) return 0; return (unsigned char)*a - (unsigned char)*b; }
char *strcpy(char *d, char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }
void *memcpy(void *d, void *s, long n) { char *a = (char *)d; char *b = (char *)s; long i = 0; while (i < n) { a[i] = b[i]; i++; } return d; }
void *memset(void *d, int c, long n) { char *a = (char *)d; long i = 0; while (i < n) { a[i] = (char)c; i++; } return d; }
int memcmp(void *a, void *b, long n) { unsigned char *p = (unsigned char *)a; unsigned char *q = (unsigned char *)b; long i = 0; while (i < n) { if (p[i] != q[i]) return p[i] - q[i]; i++; } return 0; }
long _cc_brk_cur;
void *malloc(long n) {
  if (n <= 0) n = 1;
  if (n > 1073741824) return 0;
  long tot = ((n + 15) & -16) + 16;
  if (!_cc_brk_cur) _cc_brk_cur = _shimu_syscall(12, 0, 0, 0, 0, 0, 0);
  unsigned long base = ((unsigned long)_cc_brk_cur + 15UL) & (unsigned long)-16L;
  unsigned long end = base + (unsigned long)tot;
  if (end < base) return 0;
  unsigned long got = (unsigned long)_shimu_syscall(12, (long)end, 0, 0, 0, 0, 0);
  if (got < end) return 0;
  _cc_brk_cur = (long)end;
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

CC_WIN64_PREAMBLE_SH='void exit(int c) { _shimu_win64(0, c, 0, 0, 0, 0, 0, 0); }
long read(int fd, void *buf, long n) {
  long h = fd == 0 ? _shimu_win64(1, -10, 0, 0, 0, 0, 0, 0) : (long)fd;
  int got = 0;
  if (!_shimu_win64(3, h, (long)buf, n, (long)&got, 0, 0, 0)) return -1;
  return (long)got;
}
long write(int fd, void *buf, long n) {
  long h = fd == 1 ? _shimu_win64(1, -11, 0, 0, 0, 0, 0, 0)
         : (fd == 2 ? _shimu_win64(1, -12, 0, 0, 0, 0, 0, 0) : (long)fd);
  int wr = 0;
  if (!_shimu_win64(2, h, (long)buf, n, (long)&wr, 0, 0, 0)) return -1;
  return (long)wr;
}
int close(int fd) { return _shimu_win64(5, (long)fd, 0, 0, 0, 0, 0, 0) ? 0 : -1; }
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
  unsigned long base = (unsigned long)_shimu_win64(6, 0, tot, 12288, 4, 0, 0, 0);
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

# ---- Compact Type & Byte-Emitter Helpers (bit-identical to C twin) ---------
cc_err_sh() {
  [ "$CC_ERR" -ne 0 ] && return 1
  CC_ERR=1
  if [ "$1" -gt 0 ]; then
    _cel=$1
    if [ "${CC_PRE_LINES:-0}" -gt 0 ] && [ "$_cel" -gt "$CC_PRE_LINES" ]; then
      _cel=$((_cel - CC_PRE_LINES))
    fi
    rerr "cc/compile: line ${_cel}: ${2}"
  else rerr "cc/compile: ${2}"; fi
  return 1
}

cc_t_has_fnptr_sh() { [ $(($1 & 65536)) -ne 0 ]; }
cc_t_is_fnptr_sh()  { [ $(($1 & 65536)) -ne 0 ] && [ $(( ($1 >> 17) & 15 )) -eq 0 ]; }
cc_t_is_ptr_like_sh() { [ $(($1 & 65536)) -ne 0 ] || [ $(( ($1 >> 8) & 255 )) -gt 0 ]; }
cc_t_is_deref_ptr_sh() {
  if [ $(($1 & 65536)) -ne 0 ]; then [ $(( ($1 >> 17) & 15 )) -gt 0 ]
  else [ $(( ($1 >> 8) & 255 )) -gt 0 ]; fi
}
cc_t_ptr_inc_sh() {
  if [ $(($1 & 65536)) -ne 0 ]; then
    if [ $(( ($1 >> 17) & 15 )) -lt 15 ]; then RET=$(($1 + 131072)); else RET=$1; fi
  else
    if [ $(( ($1 >> 8) & 255 )) -lt 15 ]; then RET=$(($1 + 256)); else RET=$1; fi
  fi
}
cc_t_ptr_dec_sh() {
  if [ $(($1 & 65536)) -ne 0 ]; then RET=$(($1 - 131072))
  else RET=$(( ($1 & 255) | ((((($1 >> 8) & 255) - 1)) << 8) )); fi
}
cc_mk_fnptr_sh() {
  # cc_mk_fnptr_sh <ret_type> <extra_p> -> RET
  if [ $(($1 & 65536)) -ne 0 ]; then
    _mf_p=$(( 1 + (($1 >> 17) & 15) ))
    [ "$_mf_p" -gt 15 ] && _mf_p=15
    _mf_rt=$(( _mf_p << 8 ))
  else
    _mf_rt=$(($1 & 65535))
  fi
  RET=$(( _mf_rt | 65536 | (($2 & 15) << 17) ))
}
cc_t_is_sv_sh() {
  [ $(($1 & 65536)) -eq 0 ] && [ $(( ($1 >> 8) & 255 )) -eq 0 ] && [ $(($1 & 255)) -ge 16 ]
}
cc_promote_sh() {
  if cc_t_is_ptr_like_sh "$1" || cc_t_is_sv_sh "$1"; then RET=$1; return 0; fi
  case $(($1 & 255)) in
  1|2|3|4|5) RET=5 ;;
  6) RET=6 ;;
  7) RET=7 ;;
  8) RET=8 ;;
  *) RET=5 ;;
  esac
}
cc_common_type_sh() {
  cc_promote_sh "$1"; _clt=$RET
  cc_promote_sh "$2"; _crt=$RET
  if cc_t_is_ptr_like_sh "$_clt" || cc_t_is_ptr_like_sh "$_crt"; then RET=8; return 0; fi
  _clb=$((_clt & 255)); _crb=$((_crt & 255))
  if [ "$_clb" -eq 8 ] || [ "$_crb" -eq 8 ]; then RET=8
  elif [ "$_clb" -eq 7 ] || [ "$_crb" -eq 7 ]; then RET=7
  elif [ "$_clb" -eq 6 ] || [ "$_crb" -eq 6 ]; then RET=6
  else RET=5; fi
}
cc_type_size_sh() {
  if cc_t_is_ptr_like_sh "$1"; then RET=8; return 0; fi
  _tb=$(($1 & 255))
  case $_tb in
  0) RET=0 ;; 1|2) RET=1 ;; 3|4) RET=2 ;; 5|6) RET=4 ;; 7|8) RET=8 ;;
  *) eval "RET=\${CSS_${CCG}_$((_tb - 16)):-8}" ;;
  esac
}
cc_type_align_sh() {
  if cc_t_is_ptr_like_sh "$1"; then RET=8; return 0; fi
  _tb=$(($1 & 255))
  case $_tb in
  0|1|2) RET=1 ;; 3|4) RET=2 ;; 5|6) RET=4 ;; 7|8) RET=8 ;;
  *) eval "RET=\${CSA_${CCG}_$((_tb - 16)):-8}" ;;
  esac
}

cc_tx1_sh() {
  [ "$CC_ERR" -ne 0 ] && return 0
  if [ "$CC_TXN" -ge 4194304 ]; then cc_err_sh 0 "output exceeds 4 MiB limit"; return 1; fi
  eval "CCTX_${CC_TXN}=$1"; CC_TXN=$((CC_TXN + 1))
}
cc_tx_sh() {
  for _b in "$@"; do
    [ "$CC_ERR" -ne 0 ] && return 0
    if [ "$CC_TXN" -ge 4194304 ]; then cc_err_sh 0 "output exceeds 4 MiB limit"; return 1; fi
    eval "CCTX_${CC_TXN}=$_b"; CC_TXN=$((CC_TXN + 1))
  done
}
cc_tx32_sh() {
  _v=$1
  cc_tx_sh $((_v & 255)) $(((_v >> 8) & 255)) $(((_v >> 16) & 255)) $(((_v >> 24) & 255))
}
cc_tx64_sh() {
  _v=$1
  cc_tx_sh $((_v & 255)) $(((_v >> 8) & 255)) $(((_v >> 16) & 255)) $(((_v >> 24) & 255)) \
           $(((_v >> 32) & 255)) $(((_v >> 40) & 255)) $(((_v >> 48) & 255)) $(((_v >> 56) & 255))
}
cc_patch32_sh() {
  # cc_patch32_sh <arr_pfx> <off> <val>
  _ap=$1; _po=$2; _pv=$3
  eval "${_ap}_${_po}=$((_pv & 255)); ${_ap}_$((_po+1))=$(((_pv >> 8) & 255)); ${_ap}_$((_po+2))=$(((_pv >> 16) & 255)); ${_ap}_$((_po+3))=$(((_pv >> 24) & 255))"
}
cc_patch64_sh() {
  cc_patch32_sh "$1" "$2" "$3"
  cc_patch32_sh "$1" $(($2 + 4)) $(($3 >> 32))
}
cc_patch_rel32_sh() {
  [ "$CC_ERR" -ne 0 ] && return 0
  cc_patch32_sh "CCTX" "$1" $(($2 - ($1 + 4)))
}
cc_add_fix_sh() {
  eval "CFXK_${CC_NFX}=$1; CFXO_${CC_NFX}=$2; CFXT_${CC_NFX}=$3"
  CC_NFX=$((CC_NFX + 1))
}
cc_ro_add_bytes_sh() {
  # cc_ro_add_bytes_sh "<space-sep byte ints>" -> RET=ro_off
  _ro=$CC_RON
  for _rb in $1; do eval "CCRO_${CC_RON}=$_rb"; CC_RON=$((CC_RON + 1)); done
  eval "CCRO_${CC_RON}=0"; CC_RON=$((CC_RON + 1))
  RET=$_ro
}
cc_da_align_sh() {
  while [ "$1" -gt 1 ] && [ $((CC_DAN % $1)) -ne 0 ] && [ "$CC_ERR" -eq 0 ]; do
    if [ "$CC_DAN" -ge 4194304 ]; then cc_err_sh 0 "output exceeds 4 MiB limit"; return 1; fi
    eval "CCDA_${CC_DAN}=0"; CC_DAN=$((CC_DAN + 1))
  done
}
cc_da_put_sh() {
  [ "$CC_ERR" -ne 0 ] && return 1
  _dv=$1; _dsz=$2; _di=0
  if [ "$_dsz" -gt 4190208 ] || [ $((CC_DAN + _dsz)) -gt 4190208 ]; then
    cc_err_sh 0 "output ELF exceeds 4 MiB limit"; return 1
  fi
  while [ "$_di" -lt "$_dsz" ] && [ "$CC_ERR" -eq 0 ]; do
    if [ "$CC_DAN" -ge 4194304 ]; then cc_err_sh 0 "output exceeds 4 MiB limit"; return 1; fi
    if [ "$_di" -lt 8 ]; then _db=$(( (_dv >> (_di * 8)) & 255 )); else _db=0; fi
    eval "CCDA_${CC_DAN}=\$_db"
    CC_DAN=$((CC_DAN + 1)); _di=$((_di + 1))
  done
}

# ---- Named x86_64 Emitters (100% plain-text readable) ----------------------
cc_emit_mov_rax_i64_sh() { cc_tx_sh 72 184; cc_tx64_sh "$1"; }
cc_emit_push_rax_sh()    { cc_tx1_sh 80; }
cc_emit_pop_rcx_sh()     { cc_tx1_sh 89; }
cc_emit_pop_rax_sh()     { cc_tx1_sh 88; }
cc_emit_mov_rcx_rax_sh() { cc_tx_sh 72 137 193; }
cc_emit_add_rsp_sh()     { [ "$1" -ne 0 ] && { cc_tx_sh 72 129 196; cc_tx32_sh "$1"; }; }
cc_emit_lea_rbp_sh()     { cc_tx_sh 72 141 133; cc_tx32_sh "$1"; }
cc_emit_jmp_sh()         { cc_tx1_sh 233; RET=$CC_TXN; cc_tx32_sh 0; }
cc_emit_jz_sh()          { cc_tx_sh 72 133 192 15 132; RET=$CC_TXN; cc_tx32_sh 0; }
cc_emit_jnz_sh()         { cc_tx_sh 72 133 192 15 133; RET=$CC_TXN; cc_tx32_sh 0; }

cc_emit_load_sh() {
  cc_t_is_sv_sh "$1" && return 0
  if cc_t_is_ptr_like_sh "$1"; then cc_tx_sh 72 139 0; return 0; fi
  case $(($1 & 255)) in
  1) cc_tx_sh 72 15 190 0 ;;
  2) cc_tx_sh 15 182 0 ;;
  3) cc_tx_sh 72 15 191 0 ;;
  4) cc_tx_sh 15 183 0 ;;
  5) cc_tx_sh 72 99 0 ;;
  6) cc_tx_sh 139 0 ;;
  *) cc_tx_sh 72 139 0 ;;
  esac
}
cc_emit_store_sh() {
  if cc_t_is_sv_sh "$1"; then
    cc_type_size_sh "$1"; _ssz=$RET
    cc_tx_sh 81 72 137 207 72 137 198 185; cc_tx32_sh "$_ssz"; cc_tx_sh 252 243 164 88
    return 0
  fi
  cc_type_size_sh "$1"
  case $RET in
  1) cc_tx_sh 136 1 ;;
  2) cc_tx_sh 102 137 1 ;;
  4) cc_tx_sh 137 1 ;;
  *) cc_tx_sh 72 137 1 ;;
  esac
}
cc_emit_cast_sh() {
  if cc_t_is_ptr_like_sh "$1" || cc_t_is_sv_sh "$1"; then return 0; fi
  case $(($1 & 255)) in
  1) cc_tx_sh 72 15 190 192 ;;
  2) cc_tx_sh 15 182 192 ;;
  3) cc_tx_sh 72 15 191 192 ;;
  4) cc_tx_sh 15 183 192 ;;
  5) cc_tx_sh 72 99 192 ;;
  6) cc_tx_sh 137 192 ;;
  esac
}

# ---- Preprocessor (fast chunked comment strip + directives + macros) -------
cc_pp_expand_sh() {
  # cc_pp_expand_sh <line> <depth> -> RET=expanded
  _pe_s=$1; _pe_d=$2
  if [ "$CC_PP_LEN" -gt 1048576 ] || [ "$CC_PP_STEPS" -gt 4096 ]; then cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
  if [ "$_pe_d" -ge 16 ]; then
    CC_PP_LEN=$((CC_PP_LEN + ${#_pe_s}))
    if [ "$CC_PP_LEN" -gt 1048576 ]; then cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
    RET=$_pe_s; return 0
  fi
  push_sp
  eval "F${SP}_po=''; F${SP}_pd=\$_pe_d"
  while [ -n "$_pe_s" ]; do
    if [ "$CC_PP_LEN" -gt 1048576 ] || [ "$CC_PP_STEPS" -gt 4096 ]; then pop_sp; cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
    _pe_pre=${_pe_s%%[A-Za-z_\"\']*}
    if [ -n "$_pe_pre" ]; then
      CC_PP_LEN=$((CC_PP_LEN + ${#_pe_pre}))
      if [ "$CC_PP_LEN" -gt 1048576 ]; then pop_sp; cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
      eval "F${SP}_po=\"\${F${SP}_po}\${_pe_pre}\""
      _pe_s=${_pe_s#"$_pe_pre"}
      [ -z "$_pe_s" ] && break
    fi
    case $_pe_s in
    '"'*|"'"*)
      _pe_q=${_pe_s%"${_pe_s#?}"}; _pe_s=${_pe_s#?}
      _pe_qout=$_pe_q
      while [ -n "$_pe_s" ]; do
        if [ "$_pe_q" = '"' ]; then _pe_c=${_pe_s%%[\"\\]*}; else _pe_c=${_pe_s%%[\'\\]*}; fi
        [ -n "$_pe_c" ] && { _pe_qout="${_pe_qout}${_pe_c}"; _pe_s=${_pe_s#"$_pe_c"}; }
        [ -z "$_pe_s" ] && break
        _pe_ch=${_pe_s%"${_pe_s#?}"}; _pe_s=${_pe_s#?}
        _pe_qout="${_pe_qout}${_pe_ch}"
        if [ "$_pe_ch" = '\' ] && [ -n "$_pe_s" ]; then
          _pe_nx=${_pe_s%"${_pe_s#?}"}; _pe_s=${_pe_s#?}
          _pe_qout="${_pe_qout}${_pe_nx}"
        elif [ "$_pe_ch" = "$_pe_q" ]; then
          break
        fi
      done
      CC_PP_LEN=$((CC_PP_LEN + ${#_pe_qout}))
      if [ "$CC_PP_LEN" -gt 1048576 ]; then pop_sp; cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
      eval "F${SP}_po=\"\${F${SP}_po}\${_pe_qout}\"" ;;
    [A-Za-z_]*)
      _pe_id=${_pe_s%%[!A-Za-z0-9_]*}
      _pe_s=${_pe_s#"$_pe_id"}
      eval "_pe_hm=\${CMACS_${CCG}_${_pe_id}:-0}"
      if [ "$_pe_hm" -eq 1 ]; then
        CC_PP_STEPS=$((CC_PP_STEPS + 1))
        if [ "$CC_PP_STEPS" -gt 4096 ]; then pop_sp; cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
        eval "_pe_mv=\$CMACV_${CCG}_${_pe_id}; F${SP}_ps=\$_pe_s; _pe_od=\$F${SP}_pd"
        _pe_nd=$((_pe_od + 1))
        cc_pp_expand_sh "$_pe_mv" "$_pe_nd" || { pop_sp; return 1; }
        eval "F${SP}_po=\"\${F${SP}_po}\${RET}\"; _pe_s=\$F${SP}_ps"
      else
        CC_PP_LEN=$((CC_PP_LEN + ${#_pe_id}))
        if [ "$CC_PP_LEN" -gt 1048576 ]; then pop_sp; cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
        eval "F${SP}_po=\"\${F${SP}_po}\${_pe_id}\""
      fi ;;
    esac
  done
  eval "RET=\$F${SP}_po"
  pop_sp; return 0
}

cc_pp_strip_line_sh() {
  case $_l in *"$CR") _l=${_l%"$CR"} ;; esac
  _lo=""
  while [ -n "$_l" ]; do
    if [ "$_in_blk" -eq 1 ]; then
      case $_l in
      *'*/'*) _l=${_l#*'*/'}; _in_blk=0; _lo="${_lo} " ;;
      *) _l="" ;;
      esac
      continue
    fi
    _pre=${_l%%[\"\'/]*}
    if [ -n "$_pre" ]; then
      _lo="${_lo}${_pre}"; _l=${_l#"$_pre"}
      [ -z "$_l" ] && break
    fi
    case $_l in
    '//'*) _l="" ;;
    '/*'*) _l=${_l#'/*'}; _in_blk=1; _blk_ln=$_pp_ln ;;
    '"'*|"'"*)
      _q=${_l%"${_l#?}"}; _l=${_l#?}; _lo="${_lo}${_q}"
      while [ -n "$_l" ]; do
        if [ "$_q" = '"' ]; then _c=${_l%%[\"\\]*}; else _c=${_l%%[\'\\]*}; fi
        [ -n "$_c" ] && { _lo="${_lo}${_c}"; _l=${_l#"$_c"}; }
        [ -z "$_l" ] && break
        _ch=${_l%"${_l#?}"}; _l=${_l#?}; _lo="${_lo}${_ch}"
        if [ "$_ch" = '\' ] && [ -n "$_l" ]; then
          _nx=${_l%"${_l#?}"}; _l=${_l#?}; _lo="${_lo}${_nx}"
        elif [ "$_ch" = "$_q" ]; then break; fi
      done ;;
    /*) _lo="${_lo}/"; _l=${_l#/} ;;
    esac
  done
}

cc_pp_dir_line_sh() {
  _lt=$_l
  while :; do case $_lt in ' '*|"$TAB"*) _lt=${_lt#?} ;; *) break ;; esac; done
  eval "_cur_act=\$_act_${_sp}"
  _pp_emit=""
  case $_lt in
  '#'*)
    _lt=${_lt#'#'}
    while :; do case $_lt in ' '*|"$TAB"*) _lt=${_lt#?} ;; *) break ;; esac; done
    _dir=${_lt%%[!A-Za-z0-9_]*}
    _arg=${_lt#"$_dir"}
    while :; do case $_arg in ' '*|"$TAB"*) _arg=${_arg#?} ;; *) break ;; esac; done
    case $_dir in
    ifdef|ifndef)
      if [ "$_sp" -ge 32 ]; then cc_err_sh "$_pp_ln" "#${_dir} nesting too deep"; return 1; fi
      if [ -z "$_arg" ]; then cc_err_sh "$_pp_ln" "#${_dir} missing macro name"; return 1; fi
      case $_arg in [A-Za-z_]*) ;; *) cc_err_sh "$_pp_ln" "#${_dir} invalid macro name"; return 1 ;; esac
      _mn=${_arg%%[!A-Za-z0-9_]*}
      _mr=${_arg#"$_mn"}
      while :; do case $_mr in ' '*|"$TAB"*) _mr=${_mr#?} ;; *) break ;; esac; done
      if [ -n "$_mr" ]; then cc_err_sh "$_pp_ln" "unexpected trailing tokens after #${_dir}"; return 1; fi
      eval "_md=\${CMACS_${CCG}_${_mn}:-0}"
      _sp=$((_sp + 1)); eval "_he_${_sp}=0"
      if [ "$_dir" = "ifdef" ]; then _na=$((_cur_act & _md))
      else _na=$((_cur_act & (1 - _md))); fi
      eval "_act_${_sp}=$_na" ;;
    else)
      eval "_ch=\${_he_${_sp}:-0}"
      if [ "$_sp" -eq 0 ] || [ "$_ch" -eq 1 ]; then cc_err_sh "$_pp_ln" "unexpected #else"; return 1; fi
      eval "_he_${_sp}=1; _pa=\$_act_$((_sp - 1))"
      eval "_act_${_sp}=$((_pa & (1 - _cur_act)))" ;;
    endif)
      if [ "$_sp" -eq 0 ]; then cc_err_sh "$_pp_ln" "unexpected #endif"; return 1; fi
      _sp=$((_sp - 1)) ;;
    *)
      if [ "$_cur_act" -eq 1 ]; then
        case $_dir in
        define)
          if [ -z "$_arg" ]; then cc_err_sh "$_pp_ln" "#define missing macro name"; return 1; fi
          case $_arg in [A-Za-z_]*) ;; *) cc_err_sh "$_pp_ln" "#define invalid macro name"; return 1 ;; esac
          _mn=${_arg%%[!A-Za-z0-9_]*}
          _mv=${_arg#"$_mn"}
          case $_mv in '('*) cc_err_sh "$_pp_ln" "function-like #define macros are not supported"; return 1 ;; esac
          str_trim_ws "$_mv"; _mv=$RET
          eval "CMACS_${CCG}_${_mn}=1; CMACV_${CCG}_${_mn}=\$_mv" ;;
        undef)
          if [ -z "$_arg" ]; then cc_err_sh "$_pp_ln" "#undef missing macro name"; return 1; fi
          case $_arg in [A-Za-z_]*) ;; *) cc_err_sh "$_pp_ln" "#undef invalid macro name"; return 1 ;; esac
          _mn=${_arg%%[!A-Za-z0-9_]*}
          _mr=${_arg#"$_mn"}
          while :; do case $_mr in ' '*|"$TAB"*) _mr=${_mr#?} ;; *) break ;; esac; done
          if [ -n "$_mr" ]; then cc_err_sh "$_pp_ln" "unexpected trailing tokens after #undef"; return 1; fi
          eval "CMACS_${CCG}_${_mn}=0" ;;
        include)
          cc_err_sh "$_pp_ln" "#include is not supported in zero-libc Stage-0 C (preamble provides printf/malloc/read/write/open/close/syscall0..6)"; return 1 ;;
        error)
          cc_err_sh "$_pp_ln" "#error ${_arg}"; return 1 ;;
        ''|pragma) ;;
        *) cc_err_sh "$_pp_ln" "unsupported directive '#${_dir}'"; return 1 ;;
        esac
      fi ;;
    esac ;;
  *)
    if [ "$_cur_act" -eq 1 ] && [ -n "$_l" ]; then
      cc_pp_expand_sh "$_l" 0 || return 1
      _pp_emit=$RET
    fi ;;
  esac
  CC_PP_LEN=$((CC_PP_LEN + 1))
  if [ "$CC_PP_LEN" -gt 1048576 ]; then cc_err_sh "$_pp_ln" "preprocessed source exceeds limit"; return 1; fi
  return 0
}

cc_preprocess_sh() {
  # cc_preprocess_sh <src> <defines_mid_or_0> [target_id: 0=linux-x64,1=linux-arm64,2=macos-arm64,3=win-x64]
  _pp_src=$1; _pp_dm=$2; _pp_tgt=${3:-0}
  _CC_LEX_USE_ARR=0
  eval "CMACS_${CCG}_NULL=1; CMACV_${CCG}_NULL=0"
  case $_pp_tgt in
  1) eval "CMACS_${CCG}___linux__=1; CMACV_${CCG}___linux__=1"
     eval "CMACS_${CCG}___aarch64__=1; CMACV_${CCG}___aarch64__=1" ;;
  2) eval "CMACS_${CCG}___APPLE__=1; CMACV_${CCG}___APPLE__=1"
     eval "CMACS_${CCG}___aarch64__=1; CMACV_${CCG}___aarch64__=1" ;;
  3) eval "CMACS_${CCG}__WIN32=1; CMACV_${CCG}__WIN32=1"
     eval "CMACS_${CCG}__WIN64=1; CMACV_${CCG}__WIN64=1"
     eval "CMACS_${CCG}___x86_64__=1; CMACV_${CCG}___x86_64__=1" ;;
  4) eval "CMACS_${CCG}___wasm__=1; CMACV_${CCG}___wasm__=1"
     eval "CMACS_${CCG}___wasm32__=1; CMACV_${CCG}___wasm32__=1"
     eval "CMACS_${CCG}___wasi__=1; CMACV_${CCG}___wasi__=1" ;;
  *) eval "CMACS_${CCG}___linux__=1; CMACV_${CCG}___linux__=1"
     eval "CMACS_${CCG}___x86_64__=1; CMACV_${CCG}___x86_64__=1" ;;
  esac
  eval "CMACS_${CCG}___SHIMU_CC__=1; CMACV_${CCG}___SHIMU_CC__=1"
  if [ "$_pp_dm" -ne 0 ]; then
    eval "_pp_dn=\$VM_$_pp_dm"; _pp_di=0
    while [ "$_pp_di" -lt "$_pp_dn" ]; do
      eval "_pp_dk=\$VMK_${_pp_dm}_${_pp_di}; _pp_dv=\$VMV_${_pp_dm}_${_pp_di}"
      vget _pp_dvs "$_pp_dv"
      case $_pp_dk in
      [A-Za-z_]*)
        case $_pp_dk in *[!A-Za-z0-9_]*) ;; *) eval "CMACS_${CCG}_${_pp_dk}=1; CMACV_${CCG}_${_pp_dk}=\$_pp_dvs" ;; esac ;;
      esac
      _pp_di=$((_pp_di + 1))
    done
  fi

  case ${BASH_VERSION:-} in
  [4-9].*|[1-9][0-9].*) _pp_b4=1 ;;
  *) _pp_b4=0 ;;
  esac

  if [ "$_pp_b4" -eq 1 ]; then
    # O(N) bash 4+ array pipeline (zero O(N^2) string copying)
    _in_blk=0; _pp_ln=1; _blk_ln=1
    eval '_cc_raw_lns=(); _cc_nc_lns=(); _cc_out_lns=()'
    eval 'mapfile -t _cc_raw_lns <<< "$_pp_src"'
    eval 'for _l in "${_cc_raw_lns[@]}"; do cc_pp_strip_line_sh; _cc_nc_lns+=("$_lo"); _pp_ln=$((_pp_ln + 1)); done'
    if [ "$_in_blk" -eq 1 ]; then cc_err_sh "$_blk_ln" "unterminated block comment"; return 1; fi
    _sp=0; _act_0=1; _he_0=0; _pp_ln=1; CC_PP_LEN=0; CC_PP_STEPS=0
    eval 'for _l in "${_cc_nc_lns[@]}"; do cc_pp_dir_line_sh || return 1; _cc_out_lns+=("$_pp_emit"); _pp_ln=$((_pp_ln + 1)); done' || return 1
    if [ "$_sp" -ne 0 ]; then cc_err_sh "$_pp_ln" "unterminated #ifdef/#ifndef"; return 1; fi
    _CC_LEX_USE_ARR=1
    RET=""
    return 0
  fi

  # Step 1: Strip // and /* */ comments while preserving strings & line numbers
  _nc=""; _in_blk=0; _pp_ln=1; _blk_ln=1
  _rem="${_pp_src}${NL}"
  while [ -n "$_rem" ]; do
    _l=${_rem%%"$NL"*}
    _rem=${_rem#*"$NL"}
    cc_pp_strip_line_sh
    _nc="${_nc}${_lo}${NL}"
    _pp_ln=$((_pp_ln + 1))
  done
  if [ "$_in_blk" -eq 1 ]; then cc_err_sh "$_blk_ln" "unterminated block comment"; return 1; fi

  # Step 2: Process directives & expand macros
  _out=""; _sp=0; _act_0=1; _he_0=0; _pp_ln=1; CC_PP_LEN=0; CC_PP_STEPS=0
  _rem=$_nc
  while [ -n "$_rem" ]; do
    _l=${_rem%%"$NL"*}
    _rem=${_rem#*"$NL"}
    cc_pp_dir_line_sh || return 1
    _out="${_out}${_pp_emit}${NL}"
    _pp_ln=$((_pp_ln + 1))
  done
  if [ "$_sp" -ne 0 ]; then cc_err_sh "$_pp_ln" "unterminated #ifdef/#ifndef"; return 1; fi
  RET=$_out
  return 0
}

# ---- Lexer (chunked POSIX parameter expansion; NUL-safe TK_STR byte lists) -
cc_push_tok_sh() {
  # cc_push_tok_sh <kind> <str> <slen> <num> <line> [num_type]
  if [ "$CC_NT" -ge 65536 ]; then cc_err_sh "$5" "token limit exceeded (max 65536)"; return 1; fi
  _pt_nt=${6:-5}
  eval "CTK_${CC_NT}=\$1; CTS_${CC_NT}=\$2; CTSL_${CC_NT}=\$3; CTV_${CC_NT}=\$4; CTL_${CC_NT}=\$5; CTNT_${CC_NT}=\$_pt_nt"
  CC_NT=$((CC_NT + 1))
}

cc_read_esc_sh() {
  # cc_read_esc_sh <after_bs_str> -> RET=byte_int, _cre_rest=remaining_str
  _cre=$1
  [ -z "$_cre" ] && return 1
  _cre_e=${_cre%"${_cre#?}"}; _cre=${_cre#?}
  case $_cre_e in
  n) RET=10; _cre_rest=$_cre; return 0 ;;
  t) RET=9;  _cre_rest=$_cre; return 0 ;;
  r) RET=13; _cre_rest=$_cre; return 0 ;;
  a) RET=7;  _cre_rest=$_cre; return 0 ;;
  b) RET=8;  _cre_rest=$_cre; return 0 ;;
  f) RET=12; _cre_rest=$_cre; return 0 ;;
  v) RET=11; _cre_rest=$_cre; return 0 ;;
  '\') RET=92; _cre_rest=$_cre; return 0 ;;
  "'") RET=39; _cre_rest=$_cre; return 0 ;;
  '"') RET=34; _cre_rest=$_cre; return 0 ;;
  x)
    _xv=0; _xg=0
    while [ -n "$_cre" ] && [ "$_xg" -lt 2 ]; do
      _xc=${_cre%"${_cre#?}"}
      if ! toml_hex_dig_sh "$_xc"; then break; fi
      _xv=$(( (_xv << 4) | RET )); _cre=${_cre#?}; _xg=$((_xg + 1))
    done
    [ "$_xg" -eq 0 ] && return 1
    RET=$((_xv & 255)); _cre_rest=$_cre; return 0 ;;
  [0-7])
    _ov=$_cre_e; _ok=0
    while [ -n "$_cre" ] && [ "$_ok" -lt 2 ]; do
      _oc=${_cre%"${_cre#?}"}
      case $_oc in [0-7]) _ov=$(( (_ov << 3) | _oc )); _cre=${_cre#?}; _ok=$((_ok + 1)) ;; *) break ;; esac
    done
    RET=$((_ov & 255)); _cre_rest=$_cre; return 0 ;;
  *)
    ord_byte_sh "$_cre_e"; _cre_rest=$_cre; return 0 ;;
  esac
}

cc_lex_line_sh() {
    while [ -n "$_l" ] && [ "$CC_ERR" -eq 0 ]; do
      _ws=${_l%%[!" ${TAB}${CR}${CH_FF}${CH_VT}"]*}
      [ -n "$_ws" ] && _l=${_l#"$_ws"}
      [ -z "$_l" ] && break
      case $_l in
      [A-Za-z_]*)
        _id=${_l%%[!A-Za-z0-9_]*}
        _l=${_l#"$_id"}
        case $_id in
        void) _k=4 ;; char) _k=5 ;; short) _k=6 ;; int) _k=7 ;; long) _k=8 ;;
        unsigned) _k=9 ;; signed) _k=10 ;; struct) _k=11 ;; enum) _k=12 ;;
        typedef) _k=13 ;; sizeof) _k=14 ;; if) _k=15 ;; else) _k=16 ;;
        while) _k=17 ;; do) _k=18 ;; for) _k=19 ;; switch) _k=20 ;;
        case) _k=21 ;; default) _k=22 ;; break) _k=23 ;; continue) _k=24 ;;
        return) _k=25 ;; const) _k=26 ;; static) _k=27 ;; extern) _k=28 ;;
        volatile) _k=29 ;; inline) _k=30 ;;
        *) _k=1 ;;
        esac
        cc_push_tok_sh "$_k" "$_id" "${#_id}" 0 "$_ln" || return 1 ;;
      [0-9]*)
        _num=${_l%%[!0-9A-Za-z_]*}
        _l=${_l#"$_num"}
        _hu=0; _hl=0
        while :; do
          case $_num in
          *[uU]) _hu=1; _num=${_num%?} ;;
          *[lL]) _hl=1; _num=${_num%?} ;;
          *) break ;;
          esac
        done
        _nv=0; _ind=0
        case $_num in
        0x*|0X*)
          _ind=1; _hs=${_num#??}; [ -z "$_hs" ] && { cc_err_sh "$_ln" "invalid hex literal"; return 1; }
          while [ -n "$_hs" ]; do
            _hc=${_hs%"${_hs#?}"}; _hs=${_hs#?}
            toml_hex_dig_sh "$_hc" || { cc_err_sh "$_ln" "invalid hex literal"; return 1; }
            _nv=$(( (_nv << 4) | RET ))
          done ;;
        0b*|0B*)
          _ind=1; _bs=${_num#??}; [ -z "$_bs" ] && { cc_err_sh "$_ln" "invalid binary literal"; return 1; }
          while [ -n "$_bs" ]; do
            _bc=${_bs%"${_bs#?}"}; _bs=${_bs#?}
            case $_bc in 0|1) _nv=$(( (_nv << 1) | _bc )) ;; *) cc_err_sh "$_ln" "invalid binary literal"; return 1 ;; esac
          done ;;
        0[0-7]*)
          _ind=1; _os=${_num#?}
          while [ -n "$_os" ]; do
            _oc=${_os%"${_os#?}"}; _os=${_os#?}
            case $_oc in [0-7]) _nv=$(( (_nv << 3) | _oc )) ;; *) cc_err_sh "$_ln" "invalid octal literal"; return 1 ;; esac
          done ;;
        *)
          [ -z "$_num" ] && { cc_err_sh "$_ln" "invalid integer literal"; return 1; }
          _ds=$_num
          while [ -n "$_ds" ]; do
            _dc=${_ds%"${_ds#?}"}; _ds=${_ds#?}
            case $_dc in [0-9]) _nv=$(( _nv * 10 + _dc )) ;; *) cc_err_sh "$_ln" "invalid integer literal"; return 1 ;; esac
          done ;;
        esac
        if [ "$_hu" -eq 1 ] && [ "$_hl" -eq 1 ]; then _nt=8
        elif [ "$_hu" -eq 1 ]; then
          if [ "$_nv" -ge 0 ] && [ "$_nv" -le 4294967295 ]; then _nt=6; else _nt=8; fi
        elif [ "$_hl" -eq 1 ]; then
          if [ "$_nv" -ge 0 ]; then _nt=7; else _nt=8; fi
        elif [ "$_nv" -ge 0 ] && [ "$_nv" -le 2147483647 ]; then _nt=5
        elif [ "$_ind" -eq 1 ] && [ "$_nv" -ge 0 ] && [ "$_nv" -le 4294967295 ]; then _nt=6
        elif [ "$_nv" -ge 0 ]; then _nt=7
        else _nt=8; fi
        cc_push_tok_sh 2 "" 0 "$_nv" "$_ln" "$_nt" || return 1 ;;
      "'"*)
        _l=${_l#?}
        [ -z "$_l" ] && { cc_err_sh "$_ln" "invalid char literal"; return 1; }
        _cc=${_l%"${_l#?}"}; _l=${_l#?}
        [ "$_cc" = "'" ] && { cc_err_sh "$_ln" "invalid char literal"; return 1; }
        if [ "$_cc" = '\' ]; then
          cc_read_esc_sh "$_l" || { cc_err_sh "$_ln" "invalid char escape"; return 1; }
          _cv=$RET; _l=$_cre_rest
        else
          ord_byte_sh "$_cc"; _cv=$RET
        fi
        case $_l in "'"*) _l=${_l#?} ;; *) cc_err_sh "$_ln" "unterminated char literal"; return 1 ;; esac
        cc_push_tok_sh 2 "" 0 "$_cv" "$_ln" || return 1 ;;
      '"'*)
        _l=${_l#?}; _sb=""; _sl=0; _cl=0
        while [ -n "$_l" ]; do
          _ch=${_l%"${_l#?}"}; _l=${_l#?}
          if [ "$_ch" = '"' ]; then _cl=1; break; fi
          if [ "$_ch" = '\' ]; then
            cc_read_esc_sh "$_l" || { cc_err_sh "$_ln" "invalid string escape"; return 1; }
            _bv=$RET; _l=$_cre_rest
          else
            ord_byte_sh "$_ch"; _bv=$RET
          fi
          if [ "$_sl" -eq 0 ]; then _sb="$_bv"; else _sb="${_sb} ${_bv}"; fi
          _sl=$((_sl + 1))
        done
        [ "$_cl" -eq 0 ] && { cc_err_sh "$_ln" "unterminated string literal"; return 1; }
        if [ "$CC_NT" -gt 0 ]; then
          eval "_pk=\$CTK_$((CC_NT - 1))"
          if [ "$_pk" -eq 3 ]; then
            _pi=$((CC_NT - 1))
            eval "_ps=\$CTS_${_pi}; _pl=\$CTSL_${_pi}"
            if [ -n "$_sb" ]; then
              if [ -n "$_ps" ]; then _ps="${_ps} ${_sb}"; else _ps=$_sb; fi
            fi
            eval "CTS_${_pi}=\$_ps; CTSL_${_pi}=$((_pl + _sl))"
            continue
          fi
        fi
        cc_push_tok_sh 3 "$_sb" "$_sl" 0 "$_ln" || return 1 ;;
      '...'*) cc_push_tok_sh 41 "" 0 0 "$_ln" || return 1; _l=${_l#???} ;;
      '<<='*) cc_push_tok_sh 71 "" 0 0 "$_ln" || return 1; _l=${_l#???} ;;
      '>>='*) cc_push_tok_sh 72 "" 0 0 "$_ln" || return 1; _l=${_l#???} ;;
      '->'*)  cc_push_tok_sh 40 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '++'*)  cc_push_tok_sh 54 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '--'*)  cc_push_tok_sh 55 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '<<'*)  cc_push_tok_sh 56 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '>>'*)  cc_push_tok_sh 57 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '=='*)  cc_push_tok_sh 58 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '!='*)  cc_push_tok_sh 59 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '<='*)  cc_push_tok_sh 61 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '>='*)  cc_push_tok_sh 63 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '&&'*)  cc_push_tok_sh 64 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '||'*)  cc_push_tok_sh 65 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '+='*)  cc_push_tok_sh 67 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '-='*)  cc_push_tok_sh 68 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '*='*)  cc_push_tok_sh 69 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '/='*)  cc_push_tok_sh 70 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '%='*)  cc_push_tok_sh 73 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '&='*)  cc_push_tok_sh 74 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '|='*)  cc_push_tok_sh 75 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '^='*)  cc_push_tok_sh 76 "" 0 0 "$_ln" || return 1; _l=${_l#??} ;;
      '('*)   cc_push_tok_sh 31 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      ')'*)   cc_push_tok_sh 32 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '{'*)   cc_push_tok_sh 33 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '}'*)   cc_push_tok_sh 34 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '['*)   cc_push_tok_sh 35 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      ']'*)   cc_push_tok_sh 36 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      ';'*)   cc_push_tok_sh 37 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      ','*)   cc_push_tok_sh 38 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '.'*)   cc_push_tok_sh 39 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '?'*)   cc_push_tok_sh 42 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      ':'*)   cc_push_tok_sh 43 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '+'*)   cc_push_tok_sh 44 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '-'*)   cc_push_tok_sh 45 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '*'*)   cc_push_tok_sh 46 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '/'*)   cc_push_tok_sh 47 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '%'*)   cc_push_tok_sh 48 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '&'*)   cc_push_tok_sh 49 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '|'*)   cc_push_tok_sh 50 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '^'*)   cc_push_tok_sh 51 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '~'*)   cc_push_tok_sh 52 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '!'*)   cc_push_tok_sh 53 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '<'*)   cc_push_tok_sh 60 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '>'*)   cc_push_tok_sh 62 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      '='*)   cc_push_tok_sh 66 "" 0 0 "$_ln" || return 1; _l=${_l#?} ;;
      *)
        _uch=${_l%"${_l#?}"}
        cc_err_sh "$_ln" "unexpected character '${_uch}'"; return 1 ;;
      esac
    done
    return 0
}

cc_lex_sh() {
  _ln=1; CC_NT=0
  if [ "${_CC_LEX_USE_ARR:-0}" -eq 1 ]; then
    eval 'for _l in "${_cc_out_lns[@]}"; do [ "$CC_ERR" -ne 0 ] && break; cc_lex_line_sh || return 1; _ln=$((_ln + 1)); done' || return 1
    _CC_LEX_USE_ARR=0
  else
    _rem="$1"
    while [ -n "$_rem" ] && [ "$CC_ERR" -eq 0 ]; do
      _l=${_rem%%"$NL"*}
      case $_rem in *"$NL"*) _rem=${_rem#*"$NL"} ;; *) _rem="" ;; esac
      cc_lex_line_sh || return 1
      _ln=$((_ln + 1))
    done
  fi
  cc_push_tok_sh 0 "" 0 0 "$_ln"
}

# ---- Token & Symbol Table Helpers ------------------------------------------
cc_pk_k_sh() { eval "RET=\$CTK_${CC_TP}"; }
cc_pk_s_sh() { eval "RET=\$CTS_${CC_TP}"; }
cc_pk_l_sh() { eval "RET=\$CTL_${CC_TP}"; }
cc_at_sh()   { eval "[ \"\$CTK_${CC_TP}\" -eq $1 ]"; }
cc_eat_sh()  { eval "if [ \"\$CTK_${CC_TP}\" -eq $1 ]; then CC_TP=\$((CC_TP + 1)); return 0; fi"; return 1; }
cc_exp_sh()  {
  eval "if [ \"\$CTK_${CC_TP}\" -eq $1 ]; then CC_TP=\$((CC_TP + 1)); return 0; fi"
  cc_pk_l_sh; cc_err_sh "$RET" "expected $2"; return 1
}

cc_get_or_add_fn_sh() {
  # cc_get_or_add_fn_sh <name> <ret_type> -> RET=fid
  eval "_fi=\${CFNM_${CCG}_${1}:--1}"
  if [ "$_fi" -ge 0 ]; then RET=$_fi; return 0; fi
  _fi=$CC_NFN; CC_NFN=$((CC_NFN + 1))
  eval "CFNM_${CCG}_${1}=\$_fi; CFNN_${_fi}=\$1; CFNR_${_fi}=\$2; CFND_${_fi}=0; CFNO_${_fi}=0; CFNP_${_fi}=-1; CFNV_${_fi}=0"
  RET=$_fi
}
cc_find_loc_sh() {
  _fl_i=$((CC_NLOC - 1))
  while [ "$_fl_i" -ge 0 ]; do
    eval "[ \"\$CLCN_${_fl_i}\" = \"\$1\" ]" && { RET=$_fl_i; return 0; }
    _fl_i=$((_fl_i - 1))
  done
  RET=-1; return 1
}
cc_add_loc_sh() {
  eval "CLCN_${CC_NLOC}=\$1; CLCT_${CC_NLOC}=\$2; CLCA_${CC_NLOC}=\$3; CLCO_${CC_NLOC}=\$4; CLCS_${CC_NLOC}=\$CC_SCP"
  CC_NLOC=$((CC_NLOC + 1))
}
cc_is_type_start_sh() {
  eval "_tk=\$CTK_${1}"
  case $_tk in
  4|5|6|7|8|9|10|11|12|26|27|28|29|30) return 0 ;;
  1)
    eval "_ts=\$CTS_${1}"
    eval "_td=\${CTDM_${CCG}_${_ts}:--1}"
    [ "$_td" -ge 0 ] && return 0 ;;
  esac
  return 1
}

# ---- Constant Integer Expression Evaluator ---------------------------------
cc_ce_pri_sh() {
  [ "$CC_ERR" -ne 0 ] && { RET=0; return 1; }
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "expression nesting depth exceeded"; RET=0; return 1; fi
  _cp_rc=0; _cp_res=0
  cc_pk_k_sh; _cp_k=$RET
  if [ "$_cp_k" -eq 2 ]; then
    eval "_cp_res=\$CTV_${CC_TP}"; CC_TP=$((CC_TP + 1))
  elif [ "$_cp_k" -eq 1 ]; then
    cc_pk_s_sh; _cp_nm=$RET
    eval "if [ \"\${CENM_${CCG}_${_cp_nm}+set}\" = set ]; then _cp_res=\$CENM_${CCG}_${_cp_nm}; CC_TP=\$((CC_TP + 1)); else _cp_rc=2; fi"
    if [ "$_cp_rc" -eq 2 ]; then cc_pk_l_sh; cc_err_sh "$RET" "non-constant identifier '${_cp_nm}'"; _cp_rc=1; fi
  elif cc_eat_sh 14; then
    if cc_exp_sh 31 "'('" && cc_parse_type_name_sh; then
      _cp_t=$RET
      if cc_exp_sh 32 "')'"; then cc_type_size_sh "$_cp_t"; _cp_res=$RET; else _cp_rc=1; fi
    else _cp_rc=1; fi
  elif cc_eat_sh 31; then
    if cc_ce_expr_sh; then
      push_sp; eval "F${SP}_v=\$RET"
      if cc_exp_sh 32 "')'"; then eval "_cp_res=\$F${SP}_v"; else _cp_rc=1; fi
      pop_sp
    else _cp_rc=1; fi
  elif cc_eat_sh 45; then
    if cc_ce_pri_sh; then _cp_res=$((0 - RET)); else _cp_rc=1; fi
  elif cc_eat_sh 44; then
    if cc_ce_pri_sh; then _cp_res=$RET; else _cp_rc=1; fi
  elif cc_eat_sh 52; then
    if cc_ce_pri_sh; then _cp_res=$((~RET)); else _cp_rc=1; fi
  elif cc_eat_sh 53; then
    if cc_ce_pri_sh; then if [ "$RET" -eq 0 ]; then _cp_res=1; else _cp_res=0; fi; else _cp_rc=1; fi
  else
    cc_pk_l_sh; cc_err_sh "$RET" "expected constant expression"; _cp_rc=1
  fi
  CC_DEP=$((CC_DEP - 1))
  RET=$_cp_res; return "$_cp_rc"
}
cc_ce_mul_sh() {
  cc_ce_pri_sh || return 1
  push_sp; eval "F${SP}_v=\$RET"
  while :; do
    if cc_eat_sh 46; then cc_ce_pri_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v * RET))"
    elif cc_eat_sh 47; then
      cc_ce_pri_sh || { pop_sp; return 1; }
      [ "$RET" -eq 0 ] && { pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "division by zero"; return 1; }
      eval "_cm_lv=\$F${SP}_v"
      if [ "$_cm_lv" = "-9223372036854775808" ] && [ "$RET" -eq -1 ]; then
        pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "division overflow"; return 1
      fi
      eval "F${SP}_v=\$((F${SP}_v / RET))"
    elif cc_eat_sh 48; then
      cc_ce_pri_sh || { pop_sp; return 1; }
      [ "$RET" -eq 0 ] && { pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "modulo by zero"; return 1; }
      eval "_cm_lv=\$F${SP}_v"
      if [ "$_cm_lv" = "-9223372036854775808" ] && [ "$RET" -eq -1 ]; then
        pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "modulo overflow"; return 1
      fi
      eval "F${SP}_v=\$((F${SP}_v % RET))"
    else break; fi
  done
  eval "RET=\$F${SP}_v"; pop_sp; return 0
}
cc_ce_add_sh() {
  cc_ce_mul_sh || return 1
  push_sp; eval "F${SP}_v=\$RET"
  while :; do
    if cc_eat_sh 44; then cc_ce_mul_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v + RET))"
    elif cc_eat_sh 45; then cc_ce_mul_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v - RET))"
    else break; fi
  done
  eval "RET=\$F${SP}_v"; pop_sp; return 0
}
cc_ce_sh_sh() {
  cc_ce_add_sh || return 1
  push_sp; eval "F${SP}_v=\$RET"
  while :; do
    if cc_eat_sh 56; then cc_ce_add_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v << (RET & 63)))"
    elif cc_eat_sh 57; then cc_ce_add_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v >> (RET & 63)))"
    else break; fi
  done
  eval "RET=\$F${SP}_v"; pop_sp; return 0
}
cc_ce_expr_sh() {
  cc_ce_sh_sh || return 1
  push_sp; eval "F${SP}_v=\$RET"
  while :; do
    if cc_eat_sh 49; then cc_ce_sh_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v & RET))"
    elif cc_eat_sh 51; then cc_ce_sh_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v ^ RET))"
    elif cc_eat_sh 50; then cc_ce_sh_sh || { pop_sp; return 1; }; eval "F${SP}_v=\$((F${SP}_v | RET))"
    else break; fi
  done
  eval "RET=\$F${SP}_v"; pop_sp; return 0
}

# ---- Type & Declarator Parsing ---------------------------------------------
cc_parse_base_type_sh() {
  while cc_eat_sh 26 || cc_eat_sh 27 || cc_eat_sh 28 || cc_eat_sh 29 || cc_eat_sh 30; do :; done
  if cc_eat_sh 4; then RET=0; return 0; fi
  if cc_eat_sh 11; then
    _sn=""
    if cc_at_sh 1; then cc_pk_s_sh; _sn=$RET; CC_TP=$((CC_TP + 1)); fi
    _sid=-1
    [ -n "$_sn" ] && eval "_sid=\${CSNM_${CCG}_${_sn}:--1}"
    if [ "$_sid" -lt 0 ]; then
      if [ "$CC_NST" -ge 200 ]; then cc_pk_l_sh; cc_err_sh "$RET" "too many structs (limit: 200)"; return 1; fi
      _sid=$CC_NST; CC_NST=$((CC_NST + 1))
      [ -n "$_sn" ] && eval "CSNM_${CCG}_${_sn}=\$_sid"
      eval "CSS_${CCG}_${_sid}=0; CSA_${CCG}_${_sid}=1; CSF_${CCG}_${_sid}=0; CSD_${CCG}_${_sid}=0"
    fi
    if cc_eat_sh 33; then
      CC_DEP=$((CC_DEP + 1))
      if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "struct nesting depth exceeded"; return 1; fi
      eval "_sdef=\${CSD_${CCG}_${_sid}:-0}"
      if [ "$_sdef" -eq 1 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "duplicate struct '${_sn}'"; return 1; fi
      push_sp
      eval "F${SP}_sid=\$_sid; F${SP}_off=0; F${SP}_al=1; F${SP}_nf=0"
      while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
        cc_parse_base_type_sh || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
        eval "F${SP}_fb=\$RET"
        while :; do
          eval "_fb=\$F${SP}_fb"
          cc_parse_decl_sh "$_fb" || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
          _ft=$RET; _fn=$CC_DNM; _fal=$CC_DAL
          if [ -z "$_fn" ]; then CC_DEP=$((CC_DEP - 1)); pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected struct field name"; return 1; fi
          eval "_sid=\$F${SP}_sid; _off=\$F${SP}_off; _sal=\$F${SP}_al; _nf=\$F${SP}_nf"
          _fk=0
          while [ "$_fk" -lt "$_nf" ]; do
            eval "[ \"\$CSFN_${CCG}_${_sid}_${_fk}\" = \"\$_fn\" ]" && { CC_DEP=$((CC_DEP - 1)); pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "duplicate struct field '${_fn}'"; return 1; }
            _fk=$((_fk + 1))
          done
          cc_type_align_sh "$_ft"; _al=$RET
          cc_type_size_sh "$_ft"; _sz=$RET
          if [ "$_sz" -le 0 ]; then CC_DEP=$((CC_DEP - 1)); pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "incomplete field type"; return 1; fi
          [ "$_al" -gt "$_sal" ] && _sal=$_al
          _off=$(( (_off + _al - 1) & ~(_al - 1) ))
          if [ "$_fal" -gt 0 ]; then _fsz=$((_sz * _fal)); else _fsz=$_sz; fi
          if [ "$_fsz" -gt 16777216 ] || [ $((_off + _fsz)) -gt 16777216 ]; then
            CC_DEP=$((CC_DEP - 1)); pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "struct size exceeds 16 MiB limit"; return 1
          fi
          eval "CSFN_${CCG}_${_sid}_${_nf}=\$_fn; CSFT_${CCG}_${_sid}_${_nf}=\$_ft; CSFO_${CCG}_${_sid}_${_nf}=\$_off; CSFA_${CCG}_${_sid}_${_nf}=\$_fal"
          _nf=$((_nf + 1))
          _off=$((_off + _fsz))
          eval "F${SP}_off=\$_off; F${SP}_al=\$_sal; F${SP}_nf=\$_nf"
          cc_eat_sh 38 || break
        done
        cc_exp_sh 37 "';'" || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
      done
      cc_exp_sh 34 "'}'" || { CC_DEP=$((CC_DEP - 1)); pop_sp; return 1; }
      eval "_sid=\$F${SP}_sid; _off=\$F${SP}_off; _sal=\$F${SP}_al; _nf=\$F${SP}_nf"
      _ssz=$(( (_off + _sal - 1) & ~(_sal - 1) ))
      [ "$_ssz" -eq 0 ] && _ssz=1
      if [ "$_ssz" -gt 16777216 ]; then CC_DEP=$((CC_DEP - 1)); pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "struct size exceeds 16 MiB limit"; return 1; fi
      eval "CSS_${CCG}_${_sid}=\$_ssz; CSA_${CCG}_${_sid}=\$_sal; CSF_${CCG}_${_sid}=\$_nf; CSD_${CCG}_${_sid}=1"
      CC_DEP=$((CC_DEP - 1))
      pop_sp
    fi
    RET=$((16 + _sid)); return 0
  fi
  if cc_eat_sh 12; then
    cc_at_sh 1 && CC_TP=$((CC_TP + 1))
    if cc_eat_sh 33; then
      push_sp; eval "F${SP}_ev=0"
      while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
        cc_at_sh 1 || { pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected enum name"; return 1; }
        cc_pk_s_sh; eval "F${SP}_en=\$RET"; CC_TP=$((CC_TP + 1))
        if cc_eat_sh 66; then cc_ce_expr_sh || { pop_sp; return 1; }; eval "F${SP}_ev=\$RET"; fi
        eval "_en=\$F${SP}_en; _ev=\$F${SP}_ev"
        eval "CENM_${CCG}_${_en}=\$_ev; F${SP}_ev=$((_ev + 1))"
        cc_eat_sh 38 || break
      done
      cc_exp_sh 34 "'}'" || { pop_sp; return 1; }
      pop_sp
    fi
    RET=5; return 0
  fi
  if cc_at_sh 1; then
    cc_pk_s_sh; eval "_td=\${CTDM_${CCG}_${RET}:--1}"
    if [ "$_td" -ge 0 ]; then CC_TP=$((CC_TP + 1)); RET=$_td; return 0; fi
  fi
  _iu=0; _hc=0; _hsh=0; _hl=0; _any=0
  while :; do
    if cc_eat_sh 9; then _iu=1; _any=1
    elif cc_eat_sh 10; then _any=1
    elif cc_eat_sh 5; then _hc=1; _any=1
    elif cc_eat_sh 6; then _hsh=1; _any=1
    elif cc_eat_sh 8; then _hl=1; _any=1
    elif cc_eat_sh 7; then _any=1
    elif cc_eat_sh 26 || cc_eat_sh 29; then :
    else break; fi
  done
  if [ "$_any" -eq 0 ]; then cc_pk_l_sh; cc_err_sh "$RET" "expected type specifier"; return 1; fi
  if [ "$_hc" -eq 1 ]; then if [ "$_iu" -eq 1 ]; then RET=2; else RET=1; fi
  elif [ "$_hsh" -eq 1 ]; then if [ "$_iu" -eq 1 ]; then RET=4; else RET=3; fi
  elif [ "$_hl" -eq 1 ]; then if [ "$_iu" -eq 1 ]; then RET=8; else RET=7; fi
  else if [ "$_iu" -eq 1 ]; then RET=6; else RET=5; fi
  fi
  return 0
}

cc_parse_decl_sh() {
  # cc_parse_decl_sh <base_type> -> RET=type, CC_DNM=name, CC_DAL=arr_len, CC_DFP=is_fnptr
  _pd_t=$1
  CC_DNM=""; CC_DAL=0; CC_DFP=0
  while cc_eat_sh 46; do
    cc_t_ptr_inc_sh "$_pd_t"; _pd_t=$RET
    while cc_eat_sh 26 || cc_eat_sh 29; do :; done
  done
  eval "_k0=\$CTK_${CC_TP}; _k1=\${CTK_$((CC_TP + 1)):-0}"
  if [ "$_k0" -eq 31 ] && [ "$_k1" -eq 46 ]; then
    CC_TP=$((CC_TP + 2))
    _pd_ep=0
    while cc_eat_sh 46; do [ "$_pd_ep" -lt 14 ] && _pd_ep=$((_pd_ep + 1)); done
    if cc_at_sh 1; then cc_pk_s_sh; CC_DNM=$RET; CC_TP=$((CC_TP + 1)); fi
    cc_exp_sh 32 "')'" || return 1
    if cc_eat_sh 31; then
      _dp=1
      while [ "$_dp" -gt 0 ] && ! cc_at_sh 0; do
        cc_pk_k_sh
        if [ "$RET" -eq 31 ]; then _dp=$((_dp + 1))
        elif [ "$RET" -eq 32 ]; then _dp=$((_dp - 1)); fi
        CC_TP=$((CC_TP + 1))
      done
    fi
    CC_DFP=1; cc_mk_fnptr_sh "$_pd_t" "$_pd_ep"; return 0
  fi
  if cc_at_sh 1; then cc_pk_s_sh; CC_DNM=$RET; CC_TP=$((CC_TP + 1)); fi
  if cc_eat_sh 35; then
    if cc_eat_sh 36; then
      CC_DAL=-1
    else
      push_sp; eval "F${SP}_t=\$_pd_t; F${SP}_nm=\$CC_DNM"
      cc_ce_expr_sh || { pop_sp; return 1; }; _an=$RET
      eval "_pd_t=\$F${SP}_t; CC_DNM=\$F${SP}_nm"; pop_sp
      if [ "$_an" -le 0 ] || [ "$_an" -gt 1048576 ]; then cc_pk_l_sh; cc_err_sh "$RET" "invalid array size"; return 1; fi
      CC_DAL=$_an
      cc_exp_sh 36 "']'" || return 1
    fi
  fi
  RET=$_pd_t; return 0
}

cc_parse_type_name_sh() {
  cc_parse_base_type_sh || return 1
  _tn_t=$RET
  while cc_eat_sh 46; do
    cc_t_ptr_inc_sh "$_tn_t"; _tn_t=$RET
    while cc_eat_sh 26 || cc_eat_sh 29; do :; done
  done
  eval "_k0=\$CTK_${CC_TP}; _k1=\${CTK_$((CC_TP + 1)):-0}"
  if [ "$_k0" -eq 31 ] && [ "$_k1" -eq 46 ]; then
    CC_TP=$((CC_TP + 2))
    _tn_ep=0
    while cc_eat_sh 46; do [ "$_tn_ep" -lt 14 ] && _tn_ep=$((_tn_ep + 1)); done
    cc_exp_sh 32 "')'" || return 1
    if cc_eat_sh 31; then
      _dp=1
      while [ "$_dp" -gt 0 ] && ! cc_at_sh 0; do
        cc_pk_k_sh
        if [ "$RET" -eq 31 ]; then _dp=$((_dp + 1))
        elif [ "$RET" -eq 32 ]; then _dp=$((_dp - 1)); fi
        CC_TP=$((CC_TP + 1))
      done
    fi
    cc_mk_fnptr_sh "$_tn_t" "$_tn_ep"; return 0
  fi
  RET=$_tn_t; return 0
}

# ---- Expression Codegen (bit-exact mirror of 29k_builtins_cc.c) ------------
cc_emit_call_args_sh() {
  # cc_emit_call_args_sh <fn_id> <is_indirect> <ind_ret_type> -> RET=ret_type
  cc_pk_l_sh; _cal_ln=$RET
  push_sp; eval "F${SP}_fid=\$1; F${SP}_ind=\$2; F${SP}_irt=\${3:-7}; F${SP}_na=0; F${SP}_cln=\$_cal_ln"
  if ! cc_at_sh 32; then
    while :; do
      cc_assign_sh || { pop_sp; return 1; }
      cc_emit_push_rax_sh
      eval "F${SP}_na=\$((F${SP}_na + 1))"
      cc_eat_sh 38 || break
    done
  fi
  cc_exp_sh 32 "')'" || { pop_sp; return 1; }
  eval "_na=\$F${SP}_na; _fid=\$F${SP}_fid; _ind=\$F${SP}_ind; _irt=\$F${SP}_irt; _cln=\$F${SP}_cln"
  pop_sp
  if [ "$_ind" -eq 0 ]; then
    eval "_fnp=\$CFNP_${_fid}; _fnv=\$CFNV_${_fid}; _fnn=\$CFNN_${_fid}"
    if [ "$_fnp" -ge 0 ]; then
      if [ "$_na" -lt "$_fnp" ]; then cc_err_sh "$_cln" "too few arguments to function '${_fnn}'"; return 1; fi
      if [ "$_fnv" -eq 0 ] && [ "$_na" -gt "$_fnp" ]; then cc_err_sh "$_cln" "too many arguments to function '${_fnn}'"; return 1; fi
    fi
  fi
  _i=0; _half=$((_na / 2))
  while [ "$_i" -lt "$_half" ]; do
    _lo=$((_i * 8)); _hi=$(( (_na - 1 - _i) * 8 ))
    cc_tx_sh 72 139 132 36; cc_tx32_sh "$_lo"
    cc_tx_sh 72 139 140 36; cc_tx32_sh "$_hi"
    cc_tx_sh 72 137 140 36; cc_tx32_sh "$_lo"
    cc_tx_sh 72 137 132 36; cc_tx32_sh "$_hi"
    _i=$((_i + 1))
  done
  CC_LVK=0; CC_LVAS=0
  if [ "$_ind" -eq 1 ]; then
    cc_tx_sh 72 139 132 36; cc_tx32_sh $((_na * 8))
    cc_tx_sh 255 208
    cc_emit_add_rsp_sh $(( (_na + 1) * 8 ))
    RET=$_irt; return 0
  else
    cc_tx1_sh 232; cc_add_fix_sh 1 "$CC_TXN" "$_fid"; cc_tx32_sh 0
    cc_emit_add_rsp_sh $((_na * 8))
    eval "RET=\$CFNR_${_fid}"; return 0
  fi
}

cc_emit_inc_dec_sh() {
  # cc_emit_inc_dec_sh <is_inc> <is_post> <type> -> RET=type
  _ii=$1; _ip=$2; _it=$3
  if cc_t_is_deref_ptr_sh "$_it"; then
    cc_t_ptr_dec_sh "$_it"; cc_type_size_sh "$RET"; _st=$RET
  else _st=1; fi
  [ "$_st" -lt 1 ] && _st=1
  cc_emit_mov_rcx_rax_sh
  cc_emit_load_sh "$_it"
  [ "$_ip" -eq 1 ] && cc_emit_push_rax_sh
  if [ "$_ii" -eq 1 ]; then cc_tx_sh 72 5; cc_tx32_sh "$_st"; else cc_tx_sh 72 45; cc_tx32_sh "$_st"; fi
  cc_emit_store_sh "$_it"
  if [ "$_ip" -eq 1 ]; then cc_emit_pop_rax_sh; else cc_emit_cast_sh "$_it"; fi
  CC_LVK=0; CC_LVAS=0
  RET=$_it
}

cc_primary_sh() {
  [ "$CC_ERR" -ne 0 ] && { RET=7; return 1; }
  CC_LVK=0; CC_LVAS=0
  cc_pk_k_sh; _k=$RET
  if [ "$_k" -eq 2 ]; then
    eval "_v=\$CTV_${CC_TP}; _nt=\$CTNT_${CC_TP}"; CC_TP=$((CC_TP + 1))
    cc_emit_mov_rax_i64_sh "$_v"
    RET=$_nt; return 0
  fi
  if [ "$_k" -eq 3 ]; then
    eval "_sb=\$CTS_${CC_TP}; _sl=\$CTSL_${CC_TP}"; CC_TP=$((CC_TP + 1))
    cc_ro_add_bytes_sh "$_sb"; _ro=$RET
    cc_tx_sh 72 184; cc_add_fix_sh 3 "$CC_TXN" "$_ro"; cc_tx64_sh 0
    CC_LVE=$CC_TXN; CC_LVAS=$((_sl + 1))
    RET=257; return 0
  fi
  if cc_eat_sh 31; then
    cc_expr_sh || return 1; _t=$RET
    cc_exp_sh 32 "')'" || return 1; RET=$_t; return 0
  fi
  if [ "$_k" -eq 1 ]; then
    cc_pk_s_sh; _nm=$RET; cc_pk_l_sh; _ln=$RET
    _li=-1; cc_find_loc_sh "$_nm" && _li=$RET
    _gi=-1; [ "$_li" -lt 0 ] && eval "_gi=\${CGLM_${CCG}_${_nm}:--1}"
    if [ "$_li" -lt 0 ] && [ "$_gi" -lt 0 ]; then
      eval "if [ \"\${CENM_${CCG}_${_nm}+set}\" = set ]; then _ev=\$CENM_${CCG}_${_nm}; CC_TP=\$((CC_TP + 1)); cc_emit_mov_rax_i64_sh \"\$_ev\"; if [ \"\$_ev\" -ge -2147483648 ] && [ \"\$_ev\" -le 2147483647 ]; then RET=5; else RET=7; fi; return 0; fi"
      eval "_fi=\${CFNM_${CCG}_${_nm}:--1}; _nk=\${CTK_$((CC_TP + 1)):-0}"
      if [ "$_fi" -ge 0 ] || [ "$_nk" -eq 31 ]; then
        CC_TP=$((CC_TP + 1))
        [ "$_fi" -lt 0 ] && { cc_get_or_add_fn_sh "$_nm" 7; _fi=$RET; }
        if cc_eat_sh 31; then cc_emit_call_args_sh "$_fi" 0 7; return $?; fi
        cc_tx_sh 72 184; cc_add_fix_sh 2 "$CC_TXN" "$_fi"; cc_tx64_sh 0
        eval "_frt=\$CFNR_${_fi}"; cc_mk_fnptr_sh "$_frt" 0; return 0
      fi
      cc_err_sh "$_ln" "undeclared identifier '${_nm}'"; return 1
    fi
    CC_TP=$((CC_TP + 1))
    if [ "$_li" -ge 0 ]; then
      eval "_lo=\$CLCO_${_li}; _t=\$CLCT_${_li}; _al=\$CLCA_${_li}"
      cc_emit_lea_rbp_sh "$_lo"
    else
      eval "_gd=\$CGLD_${_gi}; _go=\$CGLO_${_gi}; _t=\$CGLT_${_gi}; _al=\$CGLA_${_gi}"
      cc_tx_sh 72 184
      if [ "$_gd" -eq 1 ]; then cc_add_fix_sh 4 "$CC_TXN" "$_go"; else cc_add_fix_sh 5 "$CC_TXN" "$_go"; fi
      cc_tx64_sh 0
    fi
    if [ "$_al" -gt 0 ]; then
      cc_type_size_sh "$_t"
      CC_LVK=2; CC_LVT=$_t; CC_LVTX=$CC_TXN; CC_LVE=$CC_TXN; CC_LVAS=$((RET * _al))
      cc_t_ptr_inc_sh "$_t"; return 0
    fi
    _pre=$CC_TXN
    if ! cc_t_is_sv_sh "$_t"; then cc_emit_load_sh "$_t"; fi
    CC_LVK=1; CC_LVT=$_t; CC_LVTX=$_pre; CC_LVE=$CC_TXN
    RET=$_t; return 0
  fi
  cc_pk_l_sh; cc_err_sh "$RET" "unexpected token in expression"; return 1
}

cc_postfix_sh() {
  push_sp
  cc_primary_sh || { pop_sp; return 1; }
  eval "F${SP}_t=\$RET"
  while :; do
    if cc_eat_sh 35; then
      eval "_t=\$F${SP}_t"
      if ! cc_t_is_deref_ptr_sh "$_t"; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "subscript on non-pointer"; return 1; fi
      cc_t_ptr_dec_sh "$_t"; _et=$RET
      eval "F${SP}_et=\$_et"
      cc_emit_push_rax_sh
      cc_expr_sh || { pop_sp; return 1; }
      cc_exp_sh 36 "']'" || { pop_sp; return 1; }
      eval "_et=\$F${SP}_et"
      cc_type_size_sh "$_et"; _esz=$RET; [ "$_esz" -lt 1 ] && _esz=1
      cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
      if [ "$_esz" -gt 1 ]; then cc_tx_sh 72 105 201; cc_tx32_sh "$_esz"; fi
      cc_tx_sh 72 1 200
      _pre=$CC_TXN
      if ! cc_t_is_sv_sh "$_et"; then cc_emit_load_sh "$_et"; fi
      CC_LVK=1; CC_LVT=$_et; CC_LVTX=$_pre; CC_LVE=$CC_TXN; CC_LVAS=0
      eval "F${SP}_t=\$_et"
    elif cc_at_sh 39 || cc_at_sh 40; then
      _iar=0; cc_at_sh 40 && _iar=1; CC_TP=$((CC_TP + 1))
      eval "_t=\$F${SP}_t"
      if [ "$_iar" -eq 1 ]; then
        _pp=$(( (_t >> 8) & 255 ))
        if cc_t_has_fnptr_sh "$_t" || [ "$_pp" -eq 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "'->' on non-pointer"; return 1; fi
        cc_t_ptr_dec_sh "$_t"; _t=$RET
      fi
      if ! cc_t_is_sv_sh "$_t"; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "member access on non-struct"; return 1; fi
      cc_at_sh 1 || { pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected field name"; return 1; }
      cc_pk_s_sh; _fn=$RET; cc_pk_l_sh; _fln=$RET; CC_TP=$((CC_TP + 1))
      _sid=$(( (_t & 255) - 16 ))
      eval "_nf=\$CSF_${CCG}_${_sid}"; _fi=-1; _k=0
      while [ "$_k" -lt "$_nf" ]; do
        eval "[ \"\$CSFN_${CCG}_${_sid}_${_k}\" = \"\$_fn\" ]" && { _fi=$_k; break; }
        _k=$((_k + 1))
      done
      if [ "$_fi" -lt 0 ]; then pop_sp; cc_err_sh "$_fln" "unknown struct field '${_fn}'"; return 1; fi
      eval "_fo=\$CSFO_${CCG}_${_sid}_${_fi}; _ft=\$CSFT_${CCG}_${_sid}_${_fi}; _fa=\$CSFA_${CCG}_${_sid}_${_fi}"
      [ "$_fo" -gt 0 ] && { cc_tx_sh 72 5; cc_tx32_sh "$_fo"; }
      if [ "$_fa" -gt 0 ]; then
        cc_type_size_sh "$_ft"
        CC_LVK=2; CC_LVT=$_ft; CC_LVTX=$CC_TXN; CC_LVE=$CC_TXN; CC_LVAS=$((RET * _fa))
        cc_t_ptr_inc_sh "$_ft"; eval "F${SP}_t=\$RET"
      else
        _pre=$CC_TXN
        if ! cc_t_is_sv_sh "$_ft"; then cc_emit_load_sh "$_ft"; fi
        CC_LVK=1; CC_LVT=$_ft; CC_LVTX=$_pre; CC_LVE=$CC_TXN; CC_LVAS=0
        eval "F${SP}_t=\$_ft"
      fi
    elif cc_eat_sh 31; then
      eval "_t=\$F${SP}_t"
      if cc_t_is_fnptr_sh "$_t"; then _irt=$((_t & 65535))
      elif ! cc_t_has_fnptr_sh "$_t" && [ $(( (_t >> 8) & 255 )) -gt 0 ]; then _irt=7
      else pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "called object is not a function"; return 1; fi
      cc_emit_push_rax_sh
      cc_emit_call_args_sh 0 1 "$_irt" || { pop_sp; return 1; }
      eval "F${SP}_t=\$RET"
    elif cc_at_sh 54 || cc_at_sh 55; then
      _ii=0; cc_at_sh 54 && _ii=1; CC_TP=$((CC_TP + 1))
      if [ "$CC_LVK" -eq 2 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then
        pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "cannot increment array"; return 1
      fi
      if [ "$CC_LVK" -ne 1 ] || [ "$CC_LVE" -ne "$CC_TXN" ] || cc_t_is_sv_sh "$CC_LVT"; then
        pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "invalid increment target"; return 1
      fi
      CC_TXN=$CC_LVTX
      cc_emit_inc_dec_sh "$_ii" 1 "$CC_LVT"; eval "F${SP}_t=\$RET"
    else
      break
    fi
  done
  eval "RET=\$F${SP}_t"; pop_sp; return 0
}

cc_unary_sh() {
  [ "$CC_ERR" -ne 0 ] && { RET=7; return 1; }
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "expression nesting depth exceeded"; return 1; fi
  _res=7; _rc=0
  if cc_at_sh 31 && cc_is_type_start_sh $((CC_TP + 1)); then
    CC_TP=$((CC_TP + 1))
    push_sp
    if cc_parse_type_name_sh && { eval "F${SP}_dt=\$RET"; cc_exp_sh 32 "')'"; } && cc_unary_sh; then
      eval "_res=\$F${SP}_dt"; cc_emit_cast_sh "$_res"
      CC_LVK=0; CC_LVAS=0
    else _rc=1; fi
    pop_sp
  elif cc_eat_sh 14; then
    _sz=0
    if cc_at_sh 31 && cc_is_type_start_sh $((CC_TP + 1)); then
      CC_TP=$((CC_TP + 1))
      if cc_parse_type_name_sh; then _dt=$RET; cc_exp_sh 32 "')'" || _rc=1; cc_type_size_sh "$_dt"; _sz=$RET; else _rc=1; fi
    else
      _hp=0; cc_eat_sh 31 && _hp=1
      push_sp; eval "F${SP}_stx=\$CC_TXN; F${SP}_sfx=\$CC_NFX; F${SP}_sro=\$CC_RON; F${SP}_hp=\$_hp"
      CC_LVK=0; CC_LVAS=0
      if [ "$_hp" -eq 1 ]; then cc_expr_sh || _rc=1; else cc_unary_sh || _rc=1; fi
      _et=$RET
      eval "_hp=\$F${SP}_hp"
      if [ "$_rc" -eq 0 ] && [ "$_hp" -eq 1 ]; then cc_exp_sh 32 "')'" || _rc=1; fi
      if [ "$_rc" -eq 0 ]; then
        if [ "$CC_LVAS" -gt 0 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then _sz=$CC_LVAS
        else cc_type_size_sh "$_et"; _sz=$RET; fi
      fi
      eval "CC_TXN=\$F${SP}_stx; CC_NFX=\$F${SP}_sfx; CC_RON=\$F${SP}_sro"; pop_sp
    fi
    [ "$_rc" -eq 0 ] && { cc_emit_mov_rax_i64_sh "$_sz"; CC_LVK=0; CC_LVAS=0; _res=8; }
  elif cc_eat_sh 44; then
    if cc_unary_sh; then cc_promote_sh "$RET"; _res=$RET; CC_LVK=0; CC_LVAS=0; else _rc=1; fi
  elif cc_eat_sh 45; then
    if cc_unary_sh; then
      cc_promote_sh "$RET"; _res=$RET
      if [ "$_res" -eq 6 ]; then cc_tx_sh 247 216
      elif [ "$_res" -eq 5 ]; then cc_tx_sh 72 247 216 72 99 192
      else cc_tx_sh 72 247 216; fi
      CC_LVK=0; CC_LVAS=0
    else _rc=1; fi
  elif cc_eat_sh 52; then
    if cc_unary_sh; then
      cc_promote_sh "$RET"; _res=$RET
      if [ "$_res" -eq 6 ]; then cc_tx_sh 247 208
      elif [ "$_res" -eq 5 ]; then cc_tx_sh 72 247 208 72 99 192
      else cc_tx_sh 72 247 208; fi
      CC_LVK=0; CC_LVAS=0
    else _rc=1; fi
  elif cc_eat_sh 53; then
    cc_unary_sh || _rc=1
    [ "$_rc" -eq 0 ] && { cc_tx_sh 72 133 192 15 148 192 15 182 192; CC_LVK=0; CC_LVAS=0; _res=5; }
  elif cc_eat_sh 49; then
    _isfn=0
    if cc_at_sh 1; then
      cc_pk_s_sh; _nm=$RET
      if ! cc_find_loc_sh "$_nm"; then
        eval "_gi=\${CGLM_${CCG}_${_nm}:--1}; _fi=\${CFNM_${CCG}_${_nm}:--1}"
        if [ "$_gi" -lt 0 ] && [ "$_fi" -ge 0 ]; then
          CC_TP=$((CC_TP + 1))
          cc_tx_sh 72 184; cc_add_fix_sh 2 "$CC_TXN" "$_fi"; cc_tx64_sh 0
          eval "_frt=\$CFNR_${_fi}"; cc_mk_fnptr_sh "$_frt" 0; _res=$RET; _isfn=1
        fi
      fi
    fi
    if [ "$_isfn" -eq 0 ]; then
      CC_LVK=0; CC_LVAS=0
      if cc_unary_sh; then
        _et=$RET
        if [ "$CC_LVK" -eq 1 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then
          CC_TXN=$CC_LVTX; cc_t_ptr_inc_sh "$CC_LVT"; _res=$RET
        elif [ "$CC_LVK" -eq 2 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then
          _res=$_et
        else
          cc_pk_l_sh; cc_err_sh "$RET" "cannot take address of non-lvalue"; _rc=1
        fi
      else _rc=1; fi
    fi
    CC_LVK=0; CC_LVAS=0
  elif cc_eat_sh 46; then
    if cc_unary_sh; then
      _pt=$RET
      if cc_t_is_fnptr_sh "$_pt"; then
        CC_LVK=0; CC_LVAS=0; _res=$_pt
      elif ! cc_t_is_deref_ptr_sh "$_pt"; then
        cc_pk_l_sh; cc_err_sh "$RET" "cannot dereference non-pointer"; _rc=1
      else
        cc_t_ptr_dec_sh "$_pt"; _dt=$RET
        _pre=$CC_TXN
        if ! cc_t_is_sv_sh "$_dt"; then cc_emit_load_sh "$_dt"; fi
        CC_LVK=1; CC_LVT=$_dt; CC_LVTX=$_pre; CC_LVE=$CC_TXN; CC_LVAS=0
        _res=$_dt
      fi
    else _rc=1; fi
  elif cc_at_sh 54 || cc_at_sh 55; then
    push_sp; _ii=0; cc_at_sh 54 && _ii=1; CC_TP=$((CC_TP + 1)); eval "F${SP}_ii=\$_ii"
    CC_LVK=0; CC_LVAS=0
    if cc_unary_sh; then
      eval "_ii=\$F${SP}_ii"
      if [ "$CC_LVK" -eq 2 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then
        cc_pk_l_sh; cc_err_sh "$RET" "cannot increment array"; _rc=1
      elif [ "$CC_LVK" -ne 1 ] || [ "$CC_LVE" -ne "$CC_TXN" ] || cc_t_is_sv_sh "$CC_LVT"; then
        cc_pk_l_sh; cc_err_sh "$RET" "invalid increment target"; _rc=1
      else
        CC_TXN=$CC_LVTX
        cc_emit_inc_dec_sh "$_ii" 0 "$CC_LVT"; _res=$RET
      fi
    else _rc=1; fi
    pop_sp
  else
    cc_postfix_sh || _rc=1; _res=$RET
  fi
  CC_DEP=$((CC_DEP - 1))
  RET=$_res; return "$_rc"
}

cc_mul_sh() {
  cc_unary_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while :; do
    cc_pk_k_sh; _op=$RET
    case $_op in 46|47|48) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    cc_emit_push_rax_sh
    cc_unary_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then
      cc_promote_sh "$_lt"; [ "$RET" -ne 6 ] && cc_tx_sh 137 192
      cc_promote_sh "$_rt"; [ "$RET" -ne 6 ] && cc_tx_sh 137 201
      if [ "$_op" -eq 46 ]; then cc_tx_sh 15 175 193
      else cc_tx_sh 49 210 247 241; [ "$_op" -eq 48 ] && cc_tx_sh 137 208; fi
    elif [ "$_ct" -eq 8 ]; then
      if [ "$_op" -eq 46 ]; then cc_tx_sh 72 15 175 193
      else cc_tx_sh 49 210 72 247 241; [ "$_op" -eq 48 ] && cc_tx_sh 72 137 208; fi
    else
      if [ "$_op" -eq 46 ]; then cc_tx_sh 72 15 175 193
      else cc_tx_sh 72 153 72 247 249; [ "$_op" -eq 48 ] && cc_tx_sh 72 137 208; fi
      [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192
    fi
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

cc_add_sh() {
  cc_mul_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while :; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 44 ] && [ "$_op" -ne 45 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    cc_emit_push_rax_sh
    cc_mul_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    _lp=0; cc_t_is_deref_ptr_sh "$_lt" && _lp=1
    _rp=0; cc_t_is_deref_ptr_sh "$_rt" && _rp=1
    if [ "$_op" -eq 44 ]; then
      if [ "$_lp" -eq 1 ] && [ "$_rp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { cc_tx_sh 72 105 201; cc_tx32_sh "$RET"; }
        cc_tx_sh 72 1 200
      elif [ "$_rp" -eq 1 ] && [ "$_lp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_rt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { cc_tx_sh 72 105 192; cc_tx32_sh "$RET"; }
        cc_tx_sh 72 1 200; eval "F${SP}_lt=\$_rt"
      else
        cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
        if [ "$_ct" -eq 6 ]; then cc_tx_sh 1 200
        else cc_tx_sh 72 1 200; [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192; fi
        eval "F${SP}_lt=\$_ct"
      fi
    else
      if [ "$_lp" -eq 1 ] && [ "$_rp" -eq 0 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"
        [ "$RET" -gt 1 ] && { cc_tx_sh 72 105 201; cc_tx32_sh "$RET"; }
        cc_tx_sh 72 41 200
      elif [ "$_lp" -eq 1 ] && [ "$_rp" -eq 1 ]; then
        cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; _sz=$RET
        cc_tx_sh 72 41 200
        if [ "$_sz" -gt 1 ]; then cc_tx_sh 72 199 193; cc_tx32_sh "$_sz"; cc_tx_sh 72 153 72 247 249; fi
        eval "F${SP}_lt=7"
      else
        cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
        if [ "$_ct" -eq 6 ]; then cc_tx_sh 41 200
        else cc_tx_sh 72 41 200; [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192; fi
        eval "F${SP}_lt=\$_ct"
      fi
    fi
    CC_LVK=0; CC_LVAS=0
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

cc_shift_sh() {
  cc_add_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while :; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 56 ] && [ "$_op" -ne 57 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    cc_emit_push_rax_sh
    cc_add_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_promote_sh "$_lt"; _plt=$RET
    if [ "$_plt" -eq 6 ]; then
      if [ "$_op" -eq 56 ]; then cc_tx_sh 211 224; else cc_tx_sh 211 232; fi
    elif [ "$_plt" -eq 5 ]; then
      if [ "$_op" -eq 56 ]; then cc_tx_sh 211 224; else cc_tx_sh 211 248; fi
      cc_tx_sh 72 99 192
    elif [ "$_plt" -eq 8 ] || cc_t_is_ptr_like_sh "$_plt"; then
      if [ "$_op" -eq 56 ]; then cc_tx_sh 72 211 224; else cc_tx_sh 72 211 232; fi
    else
      if [ "$_op" -eq 56 ]; then cc_tx_sh 72 211 224; else cc_tx_sh 72 211 248; fi
    fi
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=\$_plt"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

cc_rel_sh() {
  cc_shift_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while :; do
    cc_pk_k_sh; _op=$RET
    case $_op in 60|61|62|63) ;; *) break ;; esac
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    cc_emit_push_rax_sh
    cc_shift_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    _u=0; if [ "$_ct" -eq 6 ] || [ "$_ct" -eq 8 ]; then _u=1; fi
    if [ "$_ct" -eq 6 ]; then cc_tx_sh 57 200; else cc_tx_sh 72 57 200; fi
    case $_op in
    60) if [ "$_u" -eq 1 ]; then _co=146; else _co=156; fi ;;
    61) if [ "$_u" -eq 1 ]; then _co=150; else _co=158; fi ;;
    62) if [ "$_u" -eq 1 ]; then _co=151; else _co=159; fi ;;
    63) if [ "$_u" -eq 1 ]; then _co=147; else _co=157; fi ;;
    esac
    cc_tx_sh 15 "$_co" 192 15 182 192
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

cc_eq_sh() {
  cc_rel_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while :; do
    cc_pk_k_sh; _op=$RET
    [ "$_op" -ne 58 ] && [ "$_op" -ne 59 ] && break
    CC_TP=$((CC_TP + 1)); eval "F${SP}_op=\$_op"
    cc_emit_push_rax_sh
    cc_rel_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then cc_tx_sh 57 200; else cc_tx_sh 72 57 200; fi
    if [ "$_op" -eq 58 ]; then _co=148; else _co=149; fi
    cc_tx_sh 15 "$_co" 192 15 182 192
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=5"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}

cc_band_sh() {
  cc_eq_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while cc_eat_sh 49; do
    cc_emit_push_rax_sh; cc_eq_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then cc_tx_sh 33 200
    else cc_tx_sh 72 33 200; [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192; fi
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
cc_bxor_sh() {
  cc_band_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while cc_eat_sh 51; do
    cc_emit_push_rax_sh; cc_band_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then cc_tx_sh 49 200
    else cc_tx_sh 72 49 200; [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192; fi
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
cc_bor_sh() {
  cc_bxor_sh || return 1
  push_sp; eval "F${SP}_lt=\$RET"
  while cc_eat_sh 50; do
    cc_emit_push_rax_sh; cc_bxor_sh || { pop_sp; return 1; }; _rt=$RET
    eval "_lt=\$F${SP}_lt"
    cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then cc_tx_sh 9 200
    else cc_tx_sh 72 9 200; [ "$_ct" -eq 5 ] && cc_tx_sh 72 99 192; fi
    CC_LVK=0; CC_LVAS=0
    eval "F${SP}_lt=\$_ct"
  done
  eval "RET=\$F${SP}_lt"; pop_sp; return 0
}
cc_land_sh() {
  cc_bor_sh || return 1
  if ! cc_at_sh 64; then return 0; fi
  push_sp; eval "F${SP}_fs=''"
  while cc_eat_sh 64; do
    cc_emit_jz_sh; eval "F${SP}_fs=\"\${F${SP}_fs} \$RET\""
    cc_bor_sh || { pop_sp; return 1; }
  done
  cc_emit_jz_sh; eval "_fs=\"\${F${SP}_fs} \$RET\""; pop_sp
  cc_emit_mov_rax_i64_sh 1
  cc_emit_jmp_sh; _je=$RET
  _fl=$CC_TXN
  for _jf in $_fs; do cc_patch_rel32_sh "$_jf" "$_fl"; done
  cc_emit_mov_rax_i64_sh 0
  cc_patch_rel32_sh "$_je" "$CC_TXN"
  CC_LVK=0; CC_LVAS=0
  RET=5; return 0
}
cc_lor_sh() {
  cc_land_sh || return 1
  if ! cc_at_sh 65; then return 0; fi
  push_sp; eval "F${SP}_ts=''"
  while cc_eat_sh 65; do
    cc_emit_jnz_sh; eval "F${SP}_ts=\"\${F${SP}_ts} \$RET\""
    cc_land_sh || { pop_sp; return 1; }
  done
  cc_emit_jnz_sh; eval "_ts=\"\${F${SP}_ts} \$RET\""; pop_sp
  cc_emit_mov_rax_i64_sh 0
  cc_emit_jmp_sh; _je=$RET
  _tl=$CC_TXN
  for _jt in $_ts; do cc_patch_rel32_sh "$_jt" "$_tl"; done
  cc_emit_mov_rax_i64_sh 1
  cc_patch_rel32_sh "$_je" "$CC_TXN"
  CC_LVK=0; CC_LVAS=0
  RET=5; return 0
}
cc_ternary_sh() {
  cc_lor_sh || return 1
  if ! cc_eat_sh 42; then return 0; fi
  push_sp
  cc_emit_jz_sh; eval "F${SP}_jf=\$RET"
  cc_expr_sh || { pop_sp; return 1; }; eval "F${SP}_t1=\$RET"
  cc_exp_sh 43 "':'" || { pop_sp; return 1; }
  cc_emit_jmp_sh; eval "F${SP}_je=\$RET; _jf=\$F${SP}_jf"
  cc_patch_rel32_sh "$_jf" "$CC_TXN"
  cc_ternary_sh || { pop_sp; return 1; }; _t2=$RET
  eval "_je=\$F${SP}_je; _t1=\$F${SP}_t1"; pop_sp
  cc_patch_rel32_sh "$_je" "$CC_TXN"
  CC_LVK=0; CC_LVAS=0
  if cc_t_is_ptr_like_sh "$_t1" || cc_t_is_sv_sh "$_t1"; then RET=$_t1
  elif cc_t_is_ptr_like_sh "$_t2" || cc_t_is_sv_sh "$_t2"; then RET=$_t2
  else
    cc_common_type_sh "$_t1" "$_t2"; _ct=$RET
    [ "$_ct" -eq 6 ] && cc_tx_sh 137 192
    RET=$_ct
  fi
  return 0
}

cc_assign_sh() {
  cc_ternary_sh || return 1; _t=$RET
  cc_pk_k_sh; _op=$RET
  case $_op in 66|67|68|69|70|71|72|73|74|75|76) ;; *) RET=$_t; return 0 ;; esac
  if [ "$CC_LVK" -eq 2 ] && [ "$CC_LVE" -eq "$CC_TXN" ]; then
    cc_pk_l_sh; cc_err_sh "$RET" "cannot assign to array"; return 1
  fi
  if [ "$CC_LVK" -ne 1 ] || [ "$CC_LVE" -ne "$CC_TXN" ]; then
    cc_pk_l_sh; cc_err_sh "$RET" "invalid assignment target"; return 1
  fi
  _lt=$CC_LVT
  CC_TXN=$CC_LVTX
  CC_LVK=0; CC_LVAS=0
  CC_TP=$((CC_TP + 1))
  push_sp
  eval "F${SP}_lt=\$_lt; F${SP}_op=\$_op"
  cc_emit_push_rax_sh
  if [ "$_op" -eq 66 ]; then
    cc_assign_sh || { pop_sp; return 1; }
    eval "_lt=\$F${SP}_lt"; pop_sp
    cc_emit_pop_rcx_sh; cc_emit_store_sh "$_lt"; cc_emit_cast_sh "$_lt"
    CC_LVK=0; CC_LVAS=0
    RET=$_lt; return 0
  fi
  if cc_t_is_sv_sh "$_lt"; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "invalid compound assignment on struct"; return 1; fi
  cc_emit_load_sh "$_lt"; cc_emit_push_rax_sh
  cc_assign_sh || { pop_sp; return 1; }; _rt=$RET
  eval "_lt=\$F${SP}_lt; _op=\$F${SP}_op"; pop_sp
  cc_emit_mov_rcx_rax_sh; cc_emit_pop_rax_sh
  _lp=0; cc_t_is_deref_ptr_sh "$_lt" && _lp=1
  case $_op in
  67)
    if [ "$_lp" -eq 1 ]; then cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; [ "$RET" -gt 1 ] && { cc_tx_sh 72 105 201; cc_tx32_sh "$RET"; }; fi
    cc_tx_sh 72 1 200 ;;
  68)
    if [ "$_lp" -eq 1 ]; then cc_t_ptr_dec_sh "$_lt"; cc_type_size_sh "$RET"; [ "$RET" -gt 1 ] && { cc_tx_sh 72 105 201; cc_tx32_sh "$RET"; }; fi
    cc_tx_sh 72 41 200 ;;
  69) cc_tx_sh 72 15 175 193 ;;
  70|73)
    cc_common_type_sh "$_lt" "$_rt"; _ct=$RET
    if [ "$_ct" -eq 6 ]; then
      cc_promote_sh "$_lt"; [ "$RET" -ne 6 ] && cc_tx_sh 137 192
      cc_promote_sh "$_rt"; [ "$RET" -ne 6 ] && cc_tx_sh 137 201
      cc_tx_sh 49 210 247 241; [ "$_op" -eq 73 ] && cc_tx_sh 137 208
    elif [ "$_ct" -eq 8 ]; then
      cc_tx_sh 49 210 72 247 241; [ "$_op" -eq 73 ] && cc_tx_sh 72 137 208
    else
      cc_tx_sh 72 153 72 247 249; [ "$_op" -eq 73 ] && cc_tx_sh 72 137 208
    fi ;;
  74) cc_tx_sh 72 33 200 ;;
  75) cc_tx_sh 72 9 200 ;;
  76) cc_tx_sh 72 49 200 ;;
  71) cc_tx_sh 72 211 224 ;;
  72)
    cc_promote_sh "$_lt"; _plt=$RET
    if [ "$_plt" -eq 6 ]; then cc_tx_sh 211 232
    elif [ "$_plt" -eq 8 ] || cc_t_is_ptr_like_sh "$_plt"; then cc_tx_sh 72 211 232
    else cc_tx_sh 72 211 248; fi ;;
  esac
  cc_emit_pop_rcx_sh; cc_emit_store_sh "$_lt"; cc_emit_cast_sh "$_lt"
  CC_LVK=0; CC_LVAS=0
  RET=$_lt; return 0
}

cc_expr_sh() {
  cc_assign_sh || return 1; _t=$RET
  while cc_eat_sh 38; do
    cc_assign_sh || return 1; _t=$RET
    CC_LVK=0; CC_LVAS=0
  done
  RET=$_t; return 0
}

# ---- Statements & Declarations ---------------------------------------------
cc_push_brk_sh() {
  [ "$CC_BSP" -ge 64 ] && { cc_pk_l_sh; cc_err_sh "$RET" "loop/switch nesting too deep"; return 1; }
  eval "CC_BBASE_${CC_BSP}=\$CC_BN"; CC_BSP=$((CC_BSP + 1))
}
cc_pop_brk_sh() {
  CC_BSP=$((CC_BSP - 1)); eval "_b=\$CC_BBASE_${CC_BSP}"; _i=$_b
  while [ "$_i" -lt "$CC_BN" ]; do eval "cc_patch_rel32_sh \"\$CC_BO_${_i}\" \"$1\""; _i=$((_i + 1)); done
  CC_BN=$_b
}
cc_add_brk_sh() { eval "CC_BO_${CC_BN}=\$1"; CC_BN=$((CC_BN + 1)); }

cc_push_cnt_sh() {
  [ "$CC_CSP" -ge 64 ] && { cc_pk_l_sh; cc_err_sh "$RET" "loop nesting too deep"; return 1; }
  eval "CC_CBASE_${CC_CSP}=\$CC_CN"; CC_CSP=$((CC_CSP + 1))
}
cc_pop_cnt_sh() {
  CC_CSP=$((CC_CSP - 1)); eval "_b=\$CC_CBASE_${CC_CSP}"; _i=$_b
  while [ "$_i" -lt "$CC_CN" ]; do eval "cc_patch_rel32_sh \"\$CC_CO_${_i}\" \"$1\""; _i=$((_i + 1)); done
  CC_CN=$_b
}
cc_add_cnt_sh() { eval "CC_CO_${CC_CN}=\$1"; CC_CN=$((CC_CN + 1)); }

cc_count_brace_init_sh() {
  _cb_p=$((CC_TP + 1)); _cb_d=0; _cb_cnt=0; _cb_hi=0
  while [ "$_cb_p" -lt "$CC_NT" ]; do
    eval "_cb_k=\$CTK_${_cb_p}"
    [ "$_cb_k" -eq 0 ] && break
    if [ "$_cb_k" -eq 34 ] && [ "$_cb_d" -eq 0 ]; then
      [ "$_cb_hi" -eq 1 ] && _cb_cnt=$((_cb_cnt + 1))
      break
    fi
    case $_cb_k in
    31|33|35) _cb_d=$((_cb_d + 1)); _cb_hi=1 ;;
    32|34|36) [ "$_cb_d" -gt 0 ] && _cb_d=$((_cb_d - 1)) ;;
    38) if [ "$_cb_d" -eq 0 ]; then [ "$_cb_hi" -eq 1 ] && _cb_cnt=$((_cb_cnt + 1)); _cb_hi=0; fi ;;
    *) _cb_hi=1 ;;
    esac
    _cb_p=$((_cb_p + 1))
  done
  if [ "$_cb_cnt" -gt 0 ]; then RET=$_cb_cnt; else RET=1; fi
}

cc_parse_local_decl_sh() {
  _qp=$CC_TP
  while [ "$_qp" -lt "$CC_NT" ]; do
    eval "_qk=\$CTK_${_qp}"
    if [ "$_qk" -eq 27 ]; then
      eval "_ql=\$CTL_${_qp}"
      cc_err_sh "$_ql" "static local variables are not supported"; return 1
    fi
    case $_qk in 26|28|29|30) _qp=$((_qp + 1)) ;; *) break ;; esac
  done
  cc_parse_base_type_sh || return 1
  if cc_eat_sh 37; then return 0; fi
  push_sp; eval "F${SP}_b=\$RET"
  while :; do
    eval "_b=\$F${SP}_b"
    cc_parse_decl_sh "$_b" || { pop_sp; return 1; }
    _t=$RET; _nm=$CC_DNM; _al=$CC_DAL
    if [ -z "$_nm" ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected variable name"; return 1; fi
    _dl_i=$((CC_NLOC - 1))
    while [ "$_dl_i" -ge 0 ]; do
      eval "_dl_s=\$CLCS_${_dl_i}"
      [ "$_dl_s" -lt "$CC_SCP" ] && break
      eval "[ \"\$CLCN_${_dl_i}\" = \"\$_nm\" ]" && { pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "redefinition of '${_nm}'"; return 1; }
      _dl_i=$((_dl_i - 1))
    done
    cc_type_size_sh "$_t"; _sz=$RET
    if [ "$_sz" -le 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "incomplete variable type"; return 1; fi
    _hi=0; cc_eat_sh 66 && _hi=1
    if [ "$_al" -eq -1 ] && [ "$_hi" -eq 1 ]; then
      if cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t"; then
        case $(($_t & 255)) in 1|2) eval "_al=\$((CTSL_${CC_TP} + 1))" ;; esac
      elif cc_at_sh 33; then
        cc_count_brace_init_sh; _al=$RET
      fi
    fi
    if [ "$_al" -lt 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "unsized local array"; return 1; fi
    if [ "$_al" -gt 0 ]; then _tot=$((_sz * _al)); else _tot=$_sz; fi
    [ "$_tot" -lt 8 ] && _tot=8
    _tot=$(( (_tot + 7) & ~7 ))
    if [ "$_tot" -gt 16777216 ] || [ $((CC_FRM + _tot)) -gt 16777216 ]; then
      pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "stack frame exceeds 16 MiB limit"; return 1
    fi
    CC_FRM=$((CC_FRM + _tot)); _off=$((0 - CC_FRM))
    cc_add_loc_sh "$_nm" "$_t" "$_al" "$_off"
    eval "F${SP}_t=\$_t; F${SP}_al=\$_al; F${SP}_sz=\$_sz; F${SP}_off=\$_off"
    if [ "$_hi" -eq 1 ]; then
      _is_cs=0
      if [ "$_al" -gt 0 ] && cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t"; then
        case $(($_t & 255)) in 1|2) _is_cs=1 ;; esac
      fi
      if [ "$_is_cs" -eq 1 ]; then
        eval "_sb=\$CTS_${CC_TP}; _sl=\$CTSL_${CC_TP}"; CC_TP=$((CC_TP + 1))
        if [ "$_al" -lt "$_sl" ]; then _cn=$_al; else _cn=$_sl; fi
        if [ $((CC_TXN + _cn * 22)) -gt 4194304 ]; then
          pop_sp; cc_err_sh 0 "output exceeds 4 MiB limit"; return 1
        fi
        _k=0
        for _bv in $_sb; do
          [ "$_k" -ge "$_cn" ] && break
          [ "$CC_ERR" -ne 0 ] && break
          cc_emit_lea_rbp_sh $((_off + _k)); cc_emit_mov_rcx_rax_sh
          cc_emit_mov_rax_i64_sh "$_bv"; cc_tx_sh 136 1
          _k=$((_k + 1))
        done
        if [ "$_k" -lt "$_al" ] && [ "$CC_ERR" -eq 0 ]; then
          _rb=$((_al - _k))
          cc_emit_lea_rbp_sh $((_off + _k))
          cc_tx_sh 72 137 199 49 192 185; cc_tx32_sh "$_rb"; cc_tx_sh 252 243 170
        fi
      elif [ "$_al" -gt 0 ] && cc_eat_sh 33; then
        eval "F${SP}_k=0"
        while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
          eval "_k=\$F${SP}_k; _al=\$F${SP}_al; _off=\$F${SP}_off; _sz=\$F${SP}_sz; _t=\$F${SP}_t"
          if [ "$_k" -lt "$_al" ]; then
            cc_emit_lea_rbp_sh $((_off + _k * _sz)); cc_emit_push_rax_sh
            cc_assign_sh || { pop_sp; return 1; }
            eval "_t=\$F${SP}_t"
            cc_emit_pop_rcx_sh; cc_emit_store_sh "$_t"
          else
            cc_assign_sh || { pop_sp; return 1; }
          fi
          eval "F${SP}_k=\$((F${SP}_k + 1))"
          cc_eat_sh 38 || break
        done
        cc_exp_sh 34 "'}'" || { pop_sp; return 1; }
        eval "_k=\$F${SP}_k; _al=\$F${SP}_al; _off=\$F${SP}_off; _sz=\$F${SP}_sz; _t=\$F${SP}_t"
        if [ "$_k" -lt "$_al" ] && [ "$CC_ERR" -eq 0 ]; then
          _rb=$(( (_al - _k) * _sz ))
          cc_emit_lea_rbp_sh $((_off + _k * _sz))
          cc_tx_sh 72 137 199 49 192 185; cc_tx32_sh "$_rb"; cc_tx_sh 252 243 170
        fi
      else
        cc_emit_lea_rbp_sh "$_off"; cc_emit_push_rax_sh
        cc_assign_sh || { pop_sp; return 1; }
        eval "_t=\$F${SP}_t"
        cc_emit_pop_rcx_sh; cc_emit_store_sh "$_t"
      fi
    fi
    cc_eat_sh 38 || break
  done
  pop_sp
  cc_exp_sh 37 "';'"
}

cc_block_sh() {
  cc_exp_sh 33 "'{'" || return 1
  CC_SCP=$((CC_SCP + 1))
  push_sp; eval "F${SP}_sl=\$CC_NLOC"
  while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
    if cc_eat_sh 13; then
      cc_parse_base_type_sh || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
      cc_parse_decl_sh "$RET" || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
      [ -n "$CC_DNM" ] && eval "CTDM_${CCG}_${CC_DNM}=\$RET"
      cc_exp_sh 37 "';'" || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
    elif cc_is_type_start_sh "$CC_TP"; then
      cc_parse_local_decl_sh || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
    else
      cc_stmt_sh || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
    fi
  done
  cc_exp_sh 34 "'}'" || { CC_SCP=$((CC_SCP - 1)); pop_sp; return 1; }
  eval "CC_NLOC=\$F${SP}_sl"; CC_SCP=$((CC_SCP - 1)); pop_sp; return 0
}

cc_stmt_sh() {
  [ "$CC_ERR" -ne 0 ] && return 1
  CC_DEP=$((CC_DEP + 1))
  if [ "$CC_DEP" -gt 48 ]; then CC_DEP=$((CC_DEP - 1)); cc_pk_l_sh; cc_err_sh "$RET" "statement nesting depth exceeded"; return 1; fi
  _rc=0
  if cc_at_sh 33; then
    cc_block_sh || _rc=1
  elif cc_eat_sh 37; then
    :
  elif cc_eat_sh 25; then
    if ! cc_at_sh 37; then
      if cc_expr_sh; then cc_emit_cast_sh "$CC_CRET"; else _rc=1; fi
    else
      cc_emit_mov_rax_i64_sh 0
    fi
    [ "$_rc" -eq 0 ] && { cc_exp_sh 37 "';'" || _rc=1; }
    [ "$_rc" -eq 0 ] && cc_tx_sh 72 137 236 93 195
  elif cc_eat_sh 15; then
    push_sp
    if cc_exp_sh 31 "'('" && cc_expr_sh && cc_exp_sh 32 "')'"; then
      cc_emit_jz_sh; eval "F${SP}_jf=\$RET"
      if cc_stmt_sh; then
        if cc_eat_sh 16; then
          cc_emit_jmp_sh; eval "F${SP}_je=\$RET; _jf=\$F${SP}_jf"
          cc_patch_rel32_sh "$_jf" "$CC_TXN"
          if cc_stmt_sh; then eval "cc_patch_rel32_sh \"\$F${SP}_je\" \"$CC_TXN\""; else _rc=1; fi
        else
          eval "cc_patch_rel32_sh \"\$F${SP}_jf\" \"$CC_TXN\""
        fi
      else _rc=1; fi
    else _rc=1; fi
    pop_sp
  elif cc_eat_sh 17; then
    push_sp
    if cc_push_brk_sh && cc_push_cnt_sh; then
      eval "F${SP}_top=\$CC_TXN"
      if cc_exp_sh 31 "'('" && cc_expr_sh && cc_exp_sh 32 "')'"; then
        cc_emit_jz_sh; eval "F${SP}_jo=\$RET"
        if cc_stmt_sh; then
          cc_emit_jmp_sh; _jb=$RET; eval "_top=\$F${SP}_top; _jo=\$F${SP}_jo"
          cc_patch_rel32_sh "$_jb" "$_top"
          cc_patch_rel32_sh "$_jo" "$CC_TXN"
          cc_pop_cnt_sh "$_top"
          cc_pop_brk_sh "$CC_TXN"
        else _rc=1; fi
      else _rc=1; fi
    else _rc=1; fi
    pop_sp
  elif cc_eat_sh 18; then
    push_sp
    if cc_push_brk_sh && cc_push_cnt_sh; then
      eval "F${SP}_top=\$CC_TXN"
      if cc_stmt_sh; then
        eval "F${SP}_cp=\$CC_TXN"
        if cc_exp_sh 17 "'while'" && cc_exp_sh 31 "'('" && cc_expr_sh && cc_exp_sh 32 "')'" && cc_exp_sh 37 "';'"; then
          cc_emit_jnz_sh; _jt=$RET; eval "_top=\$F${SP}_top; _cp=\$F${SP}_cp"
          cc_patch_rel32_sh "$_jt" "$_top"
          cc_pop_cnt_sh "$_cp"
          cc_pop_brk_sh "$CC_TXN"
        else _rc=1; fi
      else _rc=1; fi
    else _rc=1; fi
    pop_sp
  elif cc_eat_sh 19; then
    CC_SCP=$((CC_SCP + 1))
    push_sp; eval "F${SP}_sl=\$CC_NLOC; F${SP}_hc=0"
    if cc_exp_sh 31 "'('"; then
      if ! cc_eat_sh 37; then
        if cc_is_type_start_sh "$CC_TP"; then cc_parse_local_decl_sh || _rc=1
        else cc_expr_sh && cc_exp_sh 37 "';'" || _rc=1; fi
      fi
      if [ "$_rc" -eq 0 ] && cc_push_brk_sh && cc_push_cnt_sh; then
        eval "F${SP}_cp=\$CC_TXN"
        if ! cc_at_sh 37; then
          eval "F${SP}_hc=1"
          cc_expr_sh || _rc=1
          [ "$_rc" -eq 0 ] && { cc_emit_jz_sh; eval "F${SP}_jo=\$RET"; }
        fi
        if [ "$_rc" -eq 0 ] && cc_exp_sh 37 "';'"; then
          cc_emit_jmp_sh; eval "F${SP}_jb=\$RET; F${SP}_pp=\$CC_TXN"
          if ! cc_at_sh 32; then cc_expr_sh || _rc=1; fi
          if [ "$_rc" -eq 0 ] && cc_exp_sh 32 "')'"; then
            cc_emit_jmp_sh; _jc=$RET; eval "_cp=\$F${SP}_cp; _jb=\$F${SP}_jb"
            cc_patch_rel32_sh "$_jc" "$_cp"
            cc_patch_rel32_sh "$_jb" "$CC_TXN"
            if cc_stmt_sh; then
              cc_emit_jmp_sh; _jp=$RET; eval "_pp=\$F${SP}_pp; _hc=\$F${SP}_hc"
              cc_patch_rel32_sh "$_jp" "$_pp"
              [ "$_hc" -eq 1 ] && eval "cc_patch_rel32_sh \"\$F${SP}_jo\" \"$CC_TXN\""
              cc_pop_cnt_sh "$_pp"
              cc_pop_brk_sh "$CC_TXN"
            else _rc=1; fi
          else _rc=1; fi
        else _rc=1; fi
      else _rc=1; fi
    else _rc=1; fi
    eval "CC_NLOC=\$F${SP}_sl"; CC_SCP=$((CC_SCP - 1)); pop_sp
  elif cc_eat_sh 20; then
    push_sp
    if cc_exp_sh 31 "'('" && cc_expr_sh && { cc_promote_sh "$RET"; eval "F${SP}_swt=\$RET"; cc_exp_sh 32 "')'"; }; then
      if [ $((CC_FRM + 8)) -gt 16777216 ]; then cc_pk_l_sh; cc_err_sh "$RET" "stack frame exceeds 16 MiB limit"; _rc=1
      else
        CC_FRM=$((CC_FRM + 8)); _swo=$((0 - CC_FRM))
        cc_emit_push_rax_sh; cc_emit_lea_rbp_sh "$_swo"; cc_emit_mov_rcx_rax_sh
        cc_emit_pop_rax_sh; cc_tx_sh 72 137 1
        cc_emit_jmp_sh; eval "F${SP}_jd=\$RET; F${SP}_swo=\$_swo; F${SP}_nc=0; F${SP}_hd=0; F${SP}_do=0"
        if cc_push_brk_sh && cc_exp_sh 33 "'{'"; then
          while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
            if cc_eat_sh 21; then
              cc_ce_expr_sh || { _rc=1; break; }; _cv=$RET
              cc_exp_sh 43 "':'" || { _rc=1; break; }
              eval "_nc=\$F${SP}_nc"
              if [ "$_nc" -ge 256 ]; then cc_pk_l_sh; cc_err_sh "$RET" "too many switch cases (limit: 256)"; _rc=1; break; fi
              eval "F${SP}_cv_${_nc}=\$_cv; F${SP}_co_${_nc}=\$CC_TXN; F${SP}_nc=\$((_nc + 1))"
            elif cc_eat_sh 22; then
              cc_exp_sh 43 "':'" || { _rc=1; break; }
              eval "F${SP}_hd=1; F${SP}_do=\$CC_TXN"
            else
              cc_stmt_sh || { _rc=1; break; }
            fi
          done
          if [ "$_rc" -eq 0 ] && cc_exp_sh 34 "'}'"; then
            cc_emit_jmp_sh; _je=$RET; eval "_jd=\$F${SP}_jd; _swo=\$F${SP}_swo; _nc=\$F${SP}_nc; _hd=\$F${SP}_hd; _do=\$F${SP}_do; _swt=\$F${SP}_swt"
            cc_patch_rel32_sh "$_jd" "$CC_TXN"
            cc_emit_lea_rbp_sh "$_swo"; cc_tx_sh 72 139 0
            _ci=0
            while [ "$_ci" -lt "$_nc" ]; do
              eval "_cv=\$F${SP}_cv_${_ci}; _co=\$F${SP}_co_${_ci}"
              if [ "$_swt" -eq 6 ]; then
                _cv=$(( _cv & 4294967295 ))
              elif [ "$_swt" -eq 5 ]; then
                _cv=$(( _cv & 4294967295 ))
                [ "$_cv" -ge 2147483648 ] && _cv=$(( _cv - 4294967296 ))
              fi
              cc_tx_sh 72 185; cc_tx64_sh "$_cv"
              if [ "$_swt" -eq 6 ]; then cc_tx_sh 57 200; else cc_tx_sh 72 57 200; fi
              cc_tx_sh 15 132; _jo=$CC_TXN; cc_tx32_sh 0
              cc_patch_rel32_sh "$_jo" "$_co"
              _ci=$((_ci + 1))
            done
            [ "$_hd" -eq 1 ] && { cc_emit_jmp_sh; cc_patch_rel32_sh "$RET" "$_do"; }
            cc_patch_rel32_sh "$_je" "$CC_TXN"
            cc_pop_brk_sh "$CC_TXN"
          else _rc=1; fi
        else _rc=1; fi
      fi
    else _rc=1; fi
    pop_sp
  elif cc_eat_sh 23; then
    if [ "$CC_BSP" -le 0 ]; then cc_pk_l_sh; cc_err_sh "$RET" "'break' outside loop/switch"; _rc=1
    else cc_emit_jmp_sh; cc_add_brk_sh "$RET"; cc_exp_sh 37 "';'" || _rc=1; fi
  elif cc_eat_sh 24; then
    if [ "$CC_CSP" -le 0 ]; then cc_pk_l_sh; cc_err_sh "$RET" "'continue' outside loop"; _rc=1
    else cc_emit_jmp_sh; cc_add_cnt_sh "$RET"; cc_exp_sh 37 "';'" || _rc=1; fi
  else
    cc_expr_sh && cc_exp_sh 37 "';'" || _rc=1
  fi
  CC_DEP=$((CC_DEP - 1))
  return "$_rc"
}

# ---- Top-Level Program Parser ----------------------------------------------
cc_parse_program_sh() {
  push_sp
  while ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
    if cc_eat_sh 37; then continue; fi
    if cc_eat_sh 13; then
      cc_parse_base_type_sh || { pop_sp; return 1; }
      cc_parse_decl_sh "$RET" || { pop_sp; return 1; }
      [ -n "$CC_DNM" ] && eval "CTDM_${CCG}_${CC_DNM}=\$RET"
      cc_exp_sh 37 "';'" || { pop_sp; return 1; }
      continue
    fi
    cc_parse_base_type_sh || { pop_sp; return 1; }
    eval "F${SP}_base=\$RET"
    if cc_eat_sh 37; then continue; fi
    eval "_base=\$F${SP}_base"
    cc_parse_decl_sh "$_base" || { pop_sp; return 1; }
    eval "F${SP}_t=\$RET; F${SP}_nm=\$CC_DNM; F${SP}_al=\$CC_DAL; F${SP}_fp=\$CC_DFP"
    eval "_t=\$F${SP}_t; _nm=\$F${SP}_nm; _fp=\$F${SP}_fp"
    if [ -z "$_nm" ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected declaration name"; return 1; fi
    if [ "$_fp" -eq 0 ] && cc_eat_sh 31; then
      if cc_t_is_sv_sh "$_t"; then
        pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "struct-by-value return is not supported (return a pointer or use an out parameter)"; return 1
      fi
      cc_get_or_add_fn_sh "$_nm" "$_t"; eval "F${SP}_fi=\$RET"
      eval "CFNR_${RET}=\$_t"
      CC_NLOC=0; CC_SCP=1; CC_FRM=0; eval "F${SP}_po=16; F${SP}_nsv=0; F${SP}_npc=0; F${SP}_npv=0; F${SP}_npk=0"
      if ! cc_at_sh 32; then
        eval "_k0=\$CTK_${CC_TP}; _k1=\${CTK_$((CC_TP + 1)):-0}"
        if [ "$_k0" -eq 4 ] && [ "$_k1" -eq 32 ]; then
          CC_TP=$((CC_TP + 1)); eval "F${SP}_npk=1"
        else
          eval "F${SP}_npk=1"
          while :; do
            if cc_eat_sh 41; then eval "F${SP}_npv=1"; break; fi
            cc_parse_base_type_sh || { pop_sp; return 1; }
            cc_parse_decl_sh "$RET" || { pop_sp; return 1; }
            _pt=$RET; _pnm=$CC_DNM; _pal=$CC_DAL
            if [ "$_pal" -ne 0 ]; then cc_t_ptr_inc_sh "$_pt"; _pt=$RET; fi
            eval "_po=\$F${SP}_po; _nsv=\$F${SP}_nsv"
            if [ -n "$_pnm" ]; then
              if cc_find_loc_sh "$_pnm"; then
                pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "duplicate parameter '${_pnm}'"; return 1
              fi
              if cc_t_is_sv_sh "$_pt"; then
                cc_type_size_sh "$_pt"; _psz=$RET
                if [ "$_psz" -le 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "incomplete struct parameter"; return 1; fi
                _ptot=$_psz; [ "$_ptot" -lt 8 ] && _ptot=8; _ptot=$(( (_ptot + 7) & ~7 ))
                if [ "$_ptot" -gt 16777216 ] || [ $((CC_FRM + _ptot)) -gt 16777216 ]; then
                  pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "stack frame exceeds 16 MiB limit"; return 1
                fi
                if [ "$_nsv" -ge 64 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "too many struct-by-value parameters"; return 1; fi
                CC_FRM=$((CC_FRM + _ptot)); _loff=$((0 - CC_FRM))
                eval "F${SP}_svs_${_nsv}=\$_po; F${SP}_svd_${_nsv}=\$_loff; F${SP}_svz_${_nsv}=\$_psz; F${SP}_nsv=\$((_nsv + 1))"
                cc_add_loc_sh "$_pnm" "$_pt" 0 "$_loff"
              else
                cc_add_loc_sh "$_pnm" "$_pt" 0 "$_po"
              fi
            fi
            eval "F${SP}_npc=\$((F${SP}_npc + 1)); F${SP}_po=\$((_po + 8))"
            cc_eat_sh 38 || break
          done
        fi
      fi
      cc_exp_sh 32 "')'" || { pop_sp; return 1; }
      eval "_fi=\$F${SP}_fi; _npc=\$F${SP}_npc; _npv=\$F${SP}_npv; _npk=\$F${SP}_npk"
      if cc_eat_sh 37; then
        if [ "$_npk" -eq 1 ]; then eval "CFNP_${_fi}=\$_npc; CFNV_${_fi}=\$_npv"; fi
        CC_NLOC=0; continue
      fi
      eval "_nm=\$F${SP}_nm; _t=\$F${SP}_t; _nsv=\$F${SP}_nsv; _fdef=\$CFND_${_fi}; _efnp=\$CFNP_${_fi}"
      if [ "$_fdef" -eq 1 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "duplicate function '${_nm}'"; return 1; fi
      if [ "$_npk" -eq 1 ] || [ "$_efnp" -lt 0 ]; then eval "CFNP_${_fi}=\$_npc; CFNV_${_fi}=\$_npv"; fi
      eval "CFND_${_fi}=1; CFNO_${_fi}=\$CC_TXN"
      CC_CRET=$_t
      cc_tx_sh 85 72 137 229 72 129 236
      eval "F${SP}_fpo=\$CC_TXN"; cc_tx32_sh 0
      _si=0
      while [ "$_si" -lt "$_nsv" ]; do
        eval "_svs=\$F${SP}_svs_${_si}; _svd=\$F${SP}_svd_${_si}; _svz=\$F${SP}_svz_${_si}"
        cc_emit_lea_rbp_sh "$_svs"; cc_tx_sh 72 139 48
        cc_emit_lea_rbp_sh "$_svd"; cc_tx_sh 72 137 199 185; cc_tx32_sh "$_svz"; cc_tx_sh 252 243 164
        _si=$((_si + 1))
      done
      cc_block_sh || { pop_sp; return 1; }
      cc_emit_mov_rax_i64_sh 0
      cc_tx_sh 72 137 236 93 195
      _fsz=$(( (CC_FRM + 15) & ~15 ))
      eval "_fp_off=\$F${SP}_fpo"
      cc_patch32_sh "CCTX" "$_fp_off" "$_fsz"
      CC_NLOC=0
      continue
    fi
    # Global variable(s) (all loop state kept in F${SP}_* so cc_ce_expr_sh/cc_parse_base_type_sh never clobber)
    while :; do
      eval "_t=\$F${SP}_t; _nm=\$F${SP}_nm; _al=\$F${SP}_al"
      eval "_eg=\${CGLM_${CCG}_${_nm}:--1}"
      if [ "$_eg" -ge 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "duplicate global '${_nm}'"; return 1; fi
      cc_type_size_sh "$_t"; _sz=$RET
      cc_type_align_sh "$_t"; _align=$RET
      if [ "$_sz" -le 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "incomplete global type"; return 1; fi
      _hi=0; cc_eat_sh 66 && _hi=1
      if [ "$_al" -eq -1 ] && [ "$_hi" -eq 1 ]; then
        if cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t"; then
          case $(($_t & 255)) in 1|2) eval "_al=\$((CTSL_${CC_TP} + 1))" ;; esac
        elif cc_at_sh 33; then
          cc_count_brace_init_sh; _al=$RET
        fi
      fi
      _gi=$CC_NGL; CC_NGL=$((CC_NGL + 1))
      eval "CGLM_${CCG}_${_nm}=\$_gi; CGLT_${_gi}=\$_t; CGLA_${_gi}=\$_al"
      eval "F${SP}_t=\$_t; F${SP}_al=\$_al; F${SP}_sz=\$_sz; F${SP}_align=\$_align; F${SP}_gi=\$_gi"
      if [ "$_hi" -eq 1 ]; then
        cc_da_align_sh "$_align"
        eval "CGLD_${_gi}=1; CGLO_${_gi}=\$CC_DAN"
        if [ "$_al" -ge 0 ]; then
          if [ "$_al" -gt 0 ]; then _gsz=$((_sz * _al)); else _gsz=$_sz; fi
          if [ "$_gsz" -gt 4190208 ] || [ $((CC_DAN + _gsz)) -gt 4190208 ]; then
            pop_sp; cc_err_sh 0 "output ELF exceeds 4 MiB limit"; return 1
          fi
        fi
        _is_cs=0
        if [ "$_al" -gt 0 ] && cc_at_sh 3 && ! cc_t_is_ptr_like_sh "$_t"; then
          case $(($_t & 255)) in 1|2) _is_cs=1 ;; esac
        fi
        if [ "$_is_cs" -eq 1 ]; then
          eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1)); _k=0
          for _bv in $_sb; do [ "$_k" -ge "$_al" ] && break; cc_da_put_sh "$_bv" 1; _k=$((_k + 1)); done
          while [ "$_k" -lt "$_al" ] && [ "$CC_ERR" -eq 0 ]; do cc_da_put_sh 0 1; _k=$((_k + 1)); done
        elif [ "$_al" -ne 0 ] && cc_eat_sh 33; then
          eval "F${SP}_k=0"
          while ! cc_at_sh 34 && ! cc_at_sh 0 && [ "$CC_ERR" -eq 0 ]; do
            eval "_t=\$F${SP}_t; _al=\$F${SP}_al; _k=\$F${SP}_k"
            if cc_at_sh 3 && cc_t_is_ptr_like_sh "$_t"; then
              eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
              if [ "$_al" -lt 0 ] || [ "$_k" -lt "$_al" ]; then
                cc_ro_add_bytes_sh "$_sb"; cc_add_fix_sh 6 "$CC_DAN" "$RET"; cc_da_put_sh 0 8
              fi
            else
              cc_ce_expr_sh || { pop_sp; return 1; }
              _cv=$RET
              eval "_al=\$F${SP}_al; _k=\$F${SP}_k; _sz=\$F${SP}_sz"
              if [ "$_al" -lt 0 ] || [ "$_k" -lt "$_al" ]; then cc_da_put_sh "$_cv" "$_sz"; fi
            fi
            eval "F${SP}_k=\$((F${SP}_k + 1))"
            cc_eat_sh 38 || break
          done
          cc_exp_sh 34 "'}'" || { pop_sp; return 1; }
          eval "_al=\$F${SP}_al; _k=\$F${SP}_k; _sz=\$F${SP}_sz; _gi=\$F${SP}_gi"
          if [ "$_al" -lt 0 ]; then if [ "$_k" -gt 0 ]; then _al=$_k; else _al=1; fi; eval "CGLA_${_gi}=\$_al"; fi
          if [ "$CC_ERR" -eq 0 ] && [ "$_al" -gt "$_k" ]; then
            _remz=$(( (_al - _k) * _sz ))
            if [ "$_remz" -gt 4190208 ] || [ $((CC_DAN + _remz)) -gt 4190208 ]; then
              pop_sp; cc_err_sh 0 "output ELF exceeds 4 MiB limit"; return 1
            fi
          fi
          while [ "$_k" -lt "$_al" ] && [ "$CC_ERR" -eq 0 ]; do cc_da_put_sh 0 "$_sz"; _k=$((_k + 1)); done
        elif cc_at_sh 3 && cc_t_is_ptr_like_sh "$_t"; then
          eval "_sb=\$CTS_${CC_TP}"; CC_TP=$((CC_TP + 1))
          cc_ro_add_bytes_sh "$_sb"; cc_add_fix_sh 6 "$CC_DAN" "$RET"; cc_da_put_sh 0 8
        else
          cc_ce_expr_sh || { pop_sp; return 1; }
          _cv=$RET; eval "_sz=\$F${SP}_sz"
          cc_da_put_sh "$_cv" "$_sz"
        fi
      else
        if [ "$_al" -lt 0 ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "unsized global array"; return 1; fi
        _bal=$(( (CC_BSS + _align - 1) & ~(_align - 1) ))
        if [ "$_al" -gt 0 ]; then _gsz=$((_sz * _al)); else _gsz=$_sz; fi
        if [ "$_gsz" -gt 16777216 ] || [ $((_bal + _gsz)) -gt 16777216 ]; then
          pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "BSS size exceeds 16 MiB limit"; return 1
        fi
        CC_BSS=$_bal
        eval "CGLD_${_gi}=0; CGLO_${_gi}=\$CC_BSS"
        CC_BSS=$((CC_BSS + _gsz))
      fi
      cc_eat_sh 38 || break
      eval "_base=\$F${SP}_base"
      cc_parse_decl_sh "$_base" || { pop_sp; return 1; }
      eval "F${SP}_t=\$RET; F${SP}_nm=\$CC_DNM; F${SP}_al=\$CC_DAL; F${SP}_fp=\$CC_DFP"
      if [ -z "$CC_DNM" ]; then pop_sp; cc_pk_l_sh; cc_err_sh "$RET" "expected global name"; return 1; fi
    done
    cc_exp_sh 37 "';'" || { pop_sp; return 1; }
  done
  pop_sp; return 0
}

# ---- Assemble Static W^X Linux x86_64 ELF64 Executable (bit-exact to C) ----
cc_push64_sh() {
  zip_push32_sh "$1" $(($2 & 4294967295))
  zip_push32_sh "$1" $((($2 >> 32) & 4294967295))
}

cc_write_elf64_direct_sh() {
  # cc_write_elf64_direct_sh <hdr_lid> <hdr_n> <rx_fsz> <doff> <out_file>
  _wed_hl=$1; _wed_hn=$2; _wed_rx=$3; _wed_df=$4; _wed_f=$5
  _wed_py=$(s1_find_bin_sh python3)
  if [ -n "$_wed_py" ]; then
    { : > "$_wed_f"; } 2>/dev/null || return 1
    {
      _wi=0; _wb=""
      while [ "$_wi" -lt "$_wed_hn" ]; do
        eval "_we=\$VL_${_wed_hl}_${_wi}"; eval "_wv=\$VV_${_we}"
        _wb="${_wb} ${_wv}"; _wi=$((_wi + 1))
      done
      [ -n "$_wb" ] && printf '%s\n' "$_wb"
      _wi=0; _wb=""
      while [ "$_wi" -lt "$CC_TXN" ]; do
        eval "_wv=\$CCTX_${_wi}"
        _wb="${_wb} ${_wv}"; _wi=$((_wi + 1))
        if [ $((_wi % 256)) -eq 0 ]; then printf '%s\n' "$_wb"; _wb=""; fi
      done
      [ -n "$_wb" ] && printf '%s\n' "$_wb"
      _wi=0; _wb=""
      while [ "$_wi" -lt "$CC_RON" ]; do
        eval "_wv=\$CCRO_${_wi}"
        _wb="${_wb} ${_wv}"; _wi=$((_wi + 1))
        if [ $((_wi % 256)) -eq 0 ]; then printf '%s\n' "$_wb"; _wb=""; fi
      done
      [ -n "$_wb" ] && printf '%s\n' "$_wb"
      _wi=$_wed_rx; _wb=""
      while [ "$_wi" -lt "$_wed_df" ]; do
        _wb="${_wb} 0"; _wi=$((_wi + 1))
        if [ $(( (_wi - _wed_rx) % 256 )) -eq 0 ]; then printf '%s\n' "$_wb"; _wb=""; fi
      done
      [ -n "$_wb" ] && printf '%s\n' "$_wb"
      _wi=0; _wb=""
      while [ "$_wi" -lt "$CC_DAN" ]; do
        eval "_wv=\$CCDA_${_wi}"
        _wb="${_wb} ${_wv}"; _wi=$((_wi + 1))
        if [ $((_wi % 256)) -eq 0 ]; then printf '%s\n' "$_wb"; _wb=""; fi
      done
      [ -n "$_wb" ] && printf '%s\n' "$_wb"
    } | "$_wed_py" -I -W ignore -c 'import sys
with open(sys.argv[1], "wb") as f:
    f.write(bytes(int(x) for x in sys.stdin.read().split()))' "$_wed_f" 2>/dev/null
    return $?
  fi
  {
    _wi=0; _wf=""
    while [ "$_wi" -lt "$_wed_hn" ]; do
      eval "_we=\$VL_${_wed_hl}_${_wi}"; eval "_wv=\$VV_${_we}"
      byte_to_oct3_sh "$_wv"; _wf="${_wf}${RET}"; _wi=$((_wi + 1))
      if [ $((_wi % 64)) -eq 0 ]; then printf "$_wf"; _wf=""; fi
    done
    [ -n "$_wf" ] && printf "$_wf"
    _wi=0; _wf=""
    while [ "$_wi" -lt "$CC_TXN" ]; do
      eval "_wv=\$CCTX_${_wi}"
      byte_to_oct3_sh "$_wv"; _wf="${_wf}${RET}"; _wi=$((_wi + 1))
      if [ $((_wi % 64)) -eq 0 ]; then printf "$_wf"; _wf=""; fi
    done
    [ -n "$_wf" ] && printf "$_wf"
    _wi=0; _wf=""
    while [ "$_wi" -lt "$CC_RON" ]; do
      eval "_wv=\$CCRO_${_wi}"
      byte_to_oct3_sh "$_wv"; _wf="${_wf}${RET}"; _wi=$((_wi + 1))
      if [ $((_wi % 64)) -eq 0 ]; then printf "$_wf"; _wf=""; fi
    done
    [ -n "$_wf" ] && printf "$_wf"
    _wi=$_wed_rx; _wf=""
    while [ "$_wi" -lt "$_wed_df" ]; do
      _wf="${_wf}\\000"; _wi=$((_wi + 1))
      if [ $(( (_wi - _wed_rx) % 64 )) -eq 0 ]; then printf "$_wf"; _wf=""; fi
    done
    [ -n "$_wf" ] && printf "$_wf"
    _wi=0; _wf=""
    while [ "$_wi" -lt "$CC_DAN" ]; do
      eval "_wv=\$CCDA_${_wi}"
      byte_to_oct3_sh "$_wv"; _wf="${_wf}${RET}"; _wi=$((_wi + 1))
      if [ $((_wi % 64)) -eq 0 ]; then printf "$_wf"; _wf=""; fi
    done
    [ -n "$_wf" ] && printf "$_wf"
    :
  } > "$_wed_f" 2>/dev/null
}

cc_compile_to_elf64_sh() {
  # cc_compile_to_elf64_sh <user_src> <use_preamble> <defines_mid_or_0> [out_file] -> RET=byte_list_lid (or byte_len if out_file)
  _usrc=$1; _upre=$2; _udef=$3; _uout=${4:-}
  if [ "${#_usrc}" -gt 524288 ]; then rerr "cc/compile: source exceeds 512 KiB limit"; return 1; fi
  # Avoid dash's 39-bucket shell variable hash cliff on large Stage-0 programs when bash is available
  _b_bash=$(s1_find_bin_sh bash)
  if [ -n "$_uout" ] && [ -z "${BASH_VERSION:-}" ] && [ "${SHIMU_BUNDLED_SH:-0}" != "1" ] && [ "${#_usrc}" -gt 4096 ] && \
     cap_effective "exec" && cap_effective "fs-write" && [ -z "${SANDBOX_FS_ROOT:-}" ] && \
     [ -n "${SHIMU_SCRIPT_PATH:-}" ] && [ -f "$SHIMU_SCRIPT_PATH" ] && [ -r "$SHIMU_SCRIPT_PATH" ] && \
     [ -n "$_b_bash" ]; then
    if mk_priv_tmpdir_sh "shimu_s0b_"; then
      _b_dir=$RET
      _b_src="${_b_dir}/in.c"
      _b_err="${_b_dir}/err.txt"
      printf '%s' "$_usrc" > "$_b_src"
      set -- "$SHIMU_SCRIPT_PATH" --pure-sh --cc --stage0 --target linux-x86_64
      [ "$_upre" -eq 0 ] && set -- "$@" --no-preamble
      if [ "$_udef" -ne 0 ]; then
        eval "_b_dn=\$VM_$_udef"; _b_di=0
        while [ "$_b_di" -lt "$_b_dn" ]; do
          eval "_b_dk=\$VMK_${_udef}_${_b_di}; _b_dv=\$VMV_${_udef}_${_b_di}"
          vget _b_dvs "$_b_dv"
          set -- "$@" -D "${_b_dk}=${_b_dvs}"
          _b_di=$((_b_di + 1))
        done
      fi
      set -- "$@" "$_b_src" -o "$_uout"
      "$_b_bash" "$@" >/dev/null 2>"$_b_err"
      _b_rc=$?
      if [ "$_b_rc" -eq 0 ] && [ -f "$_uout" ]; then
        s1_file_size_sh "$_uout"; _b_sz=$RET
        _b_rm=$(s1_find_bin_sh rm); [ -n "$_b_rm" ] && "$_b_rm" -rf -- "$_b_dir" 2>/dev/null || true
        RET=${_b_sz:-0}
        return 0
      fi
      _b_cat=$(s1_find_bin_sh cat); _b_em=""; [ -n "$_b_cat" ] && _b_em=$("$_b_cat" "$_b_err" 2>/dev/null || true)
      _b_rm=$(s1_find_bin_sh rm); [ -n "$_b_rm" ] && "$_b_rm" -rf -- "$_b_dir" 2>/dev/null || true
      _b_em=${_b_em#'shimu error: '}
      rerr "${_b_em:-cc/compile: Stage-0 bash compile failed}"
      return 1
    fi
  fi
  CCG=$(( ${CCG:-0} + 1 ))
  CC_ERR=0; CC_NT=0; CC_TP=0
  CC_TXN=0; CC_RON=0; CC_DAN=0; CC_BSS=0
  CC_NST=0; CC_NGL=0; CC_NFN=0; CC_NLOC=0; CC_NFX=0
  CC_DEP=0; CC_BSP=0; CC_BN=0; CC_CSP=0; CC_CN=0; CC_FRM=0; CC_CRET=5; CC_SCP=1; CC_PRE_LINES=0
  CC_LVK=0; CC_LVT=7; CC_LVTX=0; CC_LVE=0; CC_LVAS=0; CC_PP_LEN=0; CC_PP_STEPS=0

  # Built-in integer typedefs
  eval "CTDM_${CCG}_size_t=8; CTDM_${CCG}_ssize_t=7; CTDM_${CCG}_int64_t=7; CTDM_${CCG}_uint64_t=8"
  eval "CTDM_${CCG}_int32_t=5; CTDM_${CCG}_uint32_t=6; CTDM_${CCG}_int16_t=3; CTDM_${CCG}_uint16_t=4"
  eval "CTDM_${CCG}_int8_t=1; CTDM_${CCG}_uint8_t=2"

  if [ "$_upre" -eq 1 ]; then
    _full="${CC_PREAMBLE_SH}${_usrc}"
    _pr_rem=$CC_PREAMBLE_SH
    while :; do
      case $_pr_rem in
      *"$NL"*) CC_PRE_LINES=$((CC_PRE_LINES + 1)); _pr_rem=${_pr_rem#*"$NL"} ;;
      *) break ;;
      esac
    done
  else
    _full=$_usrc
  fi
  cc_preprocess_sh "$_full" "$_udef" 0 || return 1
  cc_lex_sh "$RET" || return 1

  # 32-byte _start entry stub at text_off=0 (exact match to C)
  cc_get_or_add_fn_sh "main" 5; _main_id=$RET
  cc_tx_sh 72 139 60 36 72 141 116 36 8 72 141 84 254 8 82 86 87 232
  cc_add_fix_sh 1 "$CC_TXN" "$_main_id"; cc_tx32_sh 0
  cc_tx_sh 72 137 199 184; cc_tx32_sh 60; cc_tx_sh 15 5

  # 38-byte _shimu_syscall(n, a1..a6) bridge at text_off=32
  cc_get_or_add_fn_sh "_shimu_syscall" 7; _sc_id=$RET
  eval "CFNP_${_sc_id}=7; CFNV_${_sc_id}=0"
  eval "CFND_${_sc_id}=1; CFNO_${_sc_id}=\$CC_TXN"
  cc_tx_sh 72 139 68 36 8 72 139 124 36 16 72 139 116 36 24 72 139 84 36 32 \
           76 139 84 36 40 76 139 68 36 48 76 139 76 36 56 15 5 195

  cc_parse_program_sh || return 1
  eval "_mdef=\$CFND_${_main_id}"
  if [ "$_mdef" -eq 0 ]; then cc_err_sh 0 "undefined entry point 'main'"; return 1; fi

  _rx_fsz=$((176 + CC_TXN + CC_RON))
  _doff=$(( (_rx_fsz + 4095) & ~4095 ))
  _tva=$((4194304 + 176))
  _rva=$((_tva + CC_TXN))
  _dva=$((4194304 + _doff))
  _bva=$((_dva + CC_DAN))
  _rw_msz=$((CC_DAN + CC_BSS)); [ "$_rw_msz" -lt 8 ] && _rw_msz=8
  if [ $((_doff + CC_DAN)) -gt 4194304 ]; then cc_err_sh 0 "output ELF exceeds 4 MiB limit"; return 1; fi

  # Resolve all fixups
  _fi=0
  while [ "$_fi" -lt "$CC_NFX" ]; do
    eval "_fk=\$CFXK_${_fi}; _fo=\$CFXO_${_fi}; _ft=\$CFXT_${_fi}"
    case $_fk in
    1)
      eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
      [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
      cc_patch_rel32_sh "$_fo" "$_fno" ;;
    2)
      eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
      [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
      cc_patch64_sh "CCTX" "$_fo" $((_tva + _fno)) ;;
    3) cc_patch64_sh "CCTX" "$_fo" $((_rva + _ft)) ;;
    4) cc_patch64_sh "CCTX" "$_fo" $((_dva + _ft)) ;;
    5) cc_patch64_sh "CCTX" "$_fo" $((_bva + _ft)) ;;
    6) cc_patch64_sh "CCDA" "$_fo" $((_rva + _ft)) ;;
    esac
    _fi=$((_fi + 1))
  done

  mkl; _elf=$RET
  # 64B Elf64_Ehdr
  for _eb in 127 69 76 70 2 1 1 0 0 0 0 0 0 0 0 0; do lpushi "$_elf" "$_eb"; done
  zip_push16_sh "$_elf" 2
  zip_push16_sh "$_elf" 62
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
  # Phdr 0: PT_LOAD (PF_R | PF_X = 5)
  zip_push32_sh "$_elf" 1
  zip_push32_sh "$_elf" 5
  cc_push64_sh  "$_elf" 0
  cc_push64_sh  "$_elf" 4194304
  cc_push64_sh  "$_elf" 4194304
  cc_push64_sh  "$_elf" "$_rx_fsz"
  cc_push64_sh  "$_elf" "$_rx_fsz"
  cc_push64_sh  "$_elf" 4096
  # Phdr 1: PT_LOAD (PF_R | PF_W = 6)
  zip_push32_sh "$_elf" 1
  zip_push32_sh "$_elf" 6
  cc_push64_sh  "$_elf" "$_doff"
  cc_push64_sh  "$_elf" "$_dva"
  cc_push64_sh  "$_elf" "$_dva"
  cc_push64_sh  "$_elf" "$CC_DAN"
  cc_push64_sh  "$_elf" "$_rw_msz"
  cc_push64_sh  "$_elf" 4096
  if [ -n "$_uout" ]; then
    llen _ehdr_n "$_elf"
    if ! cc_write_elf64_direct_sh "$_elf" "$_ehdr_n" "$_rx_fsz" "$_doff" "$_uout"; then
      rerr "cc/compile: failed writing '$_uout'"; return 1
    fi
    RET=$((_doff + CC_DAN)); return 0
  fi
  # Reuse 256 byte integer values instead of creating 3x new heap vars per byte
  _bi=0; while [ "$_bi" -lt 256 ]; do mki "$_bi"; eval "_cc_bv_${_bi}=\$RET"; _bi=$((_bi + 1)); done
  # Sections
  _i=0; while [ "$_i" -lt "$CC_TXN" ]; do eval "_cb=\$CCTX_${_i}"; eval "lpush \"\$_elf\" \"\$_cc_bv_${_cb}\""; _i=$((_i + 1)); done
  _i=0; while [ "$_i" -lt "$CC_RON" ]; do eval "_cb=\$CCRO_${_i}"; eval "lpush \"\$_elf\" \"\$_cc_bv_${_cb}\""; _i=$((_i + 1)); done
  _i=$_rx_fsz; while [ "$_i" -lt "$_doff" ]; do lpush "$_elf" "$_cc_bv_0"; _i=$((_i + 1)); done
  _i=0; while [ "$_i" -lt "$CC_DAN" ]; do eval "_cb=\$CCDA_${_i}"; eval "lpush \"\$_elf\" \"\$_cc_bv_${_cb}\""; _i=$((_i + 1)); done
  RET=$_elf; return 0
}

cc_pe_push_strpad_sh() {
  # cc_pe_push_strpad_sh <lid> <ascii_str> <total_len>
  _ps_l=$1; _ps_s=$2; _ps_t=$3; _ps_i=0
  while [ -n "$_ps_s" ]; do
    _ps_r=${_ps_s#?}; _ps_c=${_ps_s%"$_ps_r"}; _ps_s=$_ps_r
    ord_byte_sh "$_ps_c"; lpushi "$_ps_l" "$RET"; _ps_i=$((_ps_i + 1))
  done
  while [ "$_ps_i" -lt "$_ps_t" ]; do lpush "$_ps_l" "$_zvid"; _ps_i=$((_ps_i + 1)); done
}

cc_compile_to_win64_pe_sh() {
  # cc_compile_to_win64_pe_sh <user_src> <use_preamble> <defines_mid_or_0> -> RET=byte_list_lid (bit-exact to C)
  _usrc=$1; _upre=$2; _udef=$3
  if [ "${#_usrc}" -gt 524288 ]; then rerr "cc/compile: source exceeds 512 KiB limit"; return 1; fi
  CCG=$(( ${CCG:-0} + 1 ))
  CC_ERR=0; CC_NT=0; CC_TP=0
  CC_TXN=0; CC_RON=0; CC_DAN=0; CC_BSS=0
  CC_NST=0; CC_NGL=0; CC_NFN=0; CC_NLOC=0; CC_NFX=0
  CC_DEP=0; CC_BSP=0; CC_BN=0; CC_CSP=0; CC_CN=0; CC_FRM=0; CC_CRET=5; CC_SCP=1; CC_PRE_LINES=0
  CC_LVK=0; CC_LVT=7; CC_LVTX=0; CC_LVE=0; CC_LVAS=0; CC_PP_LEN=0; CC_PP_STEPS=0

  eval "CTDM_${CCG}_size_t=8; CTDM_${CCG}_ssize_t=7; CTDM_${CCG}_int64_t=7; CTDM_${CCG}_uint64_t=8"
  eval "CTDM_${CCG}_int32_t=5; CTDM_${CCG}_uint32_t=6; CTDM_${CCG}_int16_t=3; CTDM_${CCG}_uint16_t=4"
  eval "CTDM_${CCG}_int8_t=1; CTDM_${CCG}_uint8_t=2"

  if [ "$_upre" -eq 1 ]; then
    _full="${CC_WIN64_PREAMBLE_SH}${_usrc}"
    _pr_rem=$CC_WIN64_PREAMBLE_SH
    while :; do
      case $_pr_rem in *"$NL"*) CC_PRE_LINES=$((CC_PRE_LINES + 1)); _pr_rem=${_pr_rem#*"$NL"} ;; *) break ;; esac
    done
  else
    _full=$_usrc
  fi
  cc_preprocess_sh "$_full" "$_udef" 3 || return 1
  cc_lex_sh "$RET" || return 1

  # Entry stub _start at RVA 0x1000
  cc_get_or_add_fn_sh "main" 5; _main_id=$RET
  cc_tx_sh 72 131 228 240 106 0 106 0 106 0 232
  cc_add_fix_sh 1 "$CC_TXN" "$_main_id"; cc_tx32_sh 0
  cc_tx_sh 72 137 193 72 131 228 240 72 131 236 32 73 186
  cc_add_fix_sh 7 "$CC_TXN" 0; cc_tx64_sh 0
  cc_tx_sh 65 255 18

  # _shimu_win64(idx, a1..a7) bridge
  cc_get_or_add_fn_sh "_shimu_win64" 7; _w64_id=$RET
  eval "CFND_${_w64_id}=1; CFNP_${_w64_id}=8; CFNV_${_w64_id}=0; CFNO_${_w64_id}=\$CC_TXN"
  cc_tx_sh 85 72 137 229 72 131 228 240 72 131 236 64 \
           72 139 69 56 72 137 68 36 32 \
           72 139 69 64 72 137 68 36 40 \
           72 139 69 72 72 137 68 36 48 \
           72 139 77 24 72 139 85 32 76 139 69 40 76 139 77 48 \
           72 139 69 16 73 186
  cc_add_fix_sh 7 "$CC_TXN" 0; cc_tx64_sh 0
  cc_tx_sh 65 255 20 194 72 137 236 93 195

  cc_parse_program_sh || return 1
  eval "_mdef=\$CFND_${_main_id}"
  if [ "$_mdef" -eq 0 ]; then cc_err_sh 0 "undefined entry point 'main'"; return 1; fi

  _idpad=352
  _bva=5368709120
  _trva=4096
  _trsz=$(( (CC_TXN + 511) & ~511 )); [ "$_trsz" -lt 512 ] && _trsz=512
  _rrva=$(( (_trva + CC_TXN + 4095) & ~4095 ))
  _rvsz=$((_idpad + CC_RON))
  _rrsz=$(( (_rvsz + 511) & ~511 ))
  _drva=$(( (_rrva + _rvsz + 4095) & ~4095 ))
  _dvsz=$((CC_DAN + CC_BSS)); [ "$_dvsz" -lt 8 ] && _dvsz=8
  _dsrc=$CC_DAN; [ "$_dsrc" -eq 0 ] && _dsrc=8
  _drsz=$(( (_dsrc + 511) & ~511 ))
  _imsz=$(( (_drva + _dvsz + 4095) & ~4095 ))
  _troff=512
  _rroff=$((_troff + _trsz))
  _droff=$((_rroff + _rrsz))
  if [ $((_droff + _drsz)) -gt 4194304 ]; then cc_err_sh 0 "output PE32+ exceeds 4 MiB limit"; return 1; fi

  _tva=$((_bva + _trva))
  _iva=$((_bva + _rrva))
  _rva=$((_iva + _idpad))
  _dva=$((_bva + _drva))
  _bssva=$((_dva + CC_DAN))

  _fi=0
  while [ "$_fi" -lt "$CC_NFX" ]; do
    eval "_fk=\$CFXK_${_fi}; _fo=\$CFXO_${_fi}; _ft=\$CFXT_${_fi}"
    case $_fk in
    1) eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
       [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
       cc_patch_rel32_sh "$_fo" "$_fno" ;;
    2) eval "_fd=\$CFND_${_ft}; _fnm=\$CFNN_${_ft}; _fno=\$CFNO_${_ft}"
       [ "$_fd" -eq 0 ] && { cc_err_sh 0 "undefined function '${_fnm}'"; return 1; }
       cc_patch64_sh "CCTX" "$_fo" $((_tva + _fno)) ;;
    3) cc_patch64_sh "CCTX" "$_fo" $((_rva + _ft)) ;;
    4) cc_patch64_sh "CCTX" "$_fo" $((_dva + _ft)) ;;
    5) cc_patch64_sh "CCTX" "$_fo" $((_bssva + _ft)) ;;
    6) cc_patch64_sh "CCDA" "$_fo" $((_rva + _ft)) ;;
    7) cc_patch64_sh "CCTX" "$_fo" "$_iva" ;;
    esac
    _fi=$((_fi + 1))
  done

  mki 0; _zvid=$RET
  mkl; _pe=$RET
  # 64B DOS header
  lpushi "$_pe" 77; lpushi "$_pe" 90
  _i=2; while [ "$_i" -lt 60 ]; do lpush "$_pe" "$_zvid"; _i=$((_i + 1)); done
  zip_push32_sh "$_pe" 64
  # PE\0\0 + COFF File Header
  lpushi "$_pe" 80; lpushi "$_pe" 69; lpush "$_pe" "$_zvid"; lpush "$_pe" "$_zvid"
  zip_push16_sh "$_pe" 34404; zip_push16_sh "$_pe" 3
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0
  zip_push16_sh "$_pe" 240; zip_push16_sh "$_pe" 35
  # Optional Header PE32+
  zip_push16_sh "$_pe" 523; lpushi "$_pe" 1; lpush "$_pe" "$_zvid"
  zip_push32_sh "$_pe" "$_trsz"; zip_push32_sh "$_pe" $((_rrsz + _drsz)); zip_push32_sh "$_pe" "$CC_BSS"
  zip_push32_sh "$_pe" "$_trva"; zip_push32_sh "$_pe" "$_trva"
  cc_push64_sh "$_pe" "$_bva"
  zip_push32_sh "$_pe" 4096; zip_push32_sh "$_pe" 512
  zip_push16_sh "$_pe" 6; zip_push16_sh "$_pe" 0
  zip_push16_sh "$_pe" 0; zip_push16_sh "$_pe" 0
  zip_push16_sh "$_pe" 6; zip_push16_sh "$_pe" 0
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" "$_imsz"; zip_push32_sh "$_pe" 512; zip_push32_sh "$_pe" 0
  zip_push16_sh "$_pe" 3; zip_push16_sh "$_pe" 256
  cc_push64_sh "$_pe" 1048576; cc_push64_sh "$_pe" 65536
  cc_push64_sh "$_pe" 1048576; cc_push64_sh "$_pe" 4096
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 16
  _dd=0
  while [ "$_dd" -lt 16 ]; do
    if [ "$_dd" -eq 1 ]; then zip_push32_sh "$_pe" $((_rrva + 80)); zip_push32_sh "$_pe" 40
    elif [ "$_dd" -eq 12 ]; then zip_push32_sh "$_pe" "$_rrva"; zip_push32_sh "$_pe" 80
    else zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; fi
    _dd=$((_dd + 1))
  done
  # 3 Section Headers
  cc_pe_push_strpad_sh "$_pe" ".text" 8
  zip_push32_sh "$_pe" "$CC_TXN"; zip_push32_sh "$_pe" "$_trva"; zip_push32_sh "$_pe" "$_trsz"; zip_push32_sh "$_pe" "$_troff"
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push32_sh "$_pe" 1610612768
  cc_pe_push_strpad_sh "$_pe" ".rdata" 8
  zip_push32_sh "$_pe" "$_rvsz"; zip_push32_sh "$_pe" "$_rrva"; zip_push32_sh "$_pe" "$_rrsz"; zip_push32_sh "$_pe" "$_rroff"
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push32_sh "$_pe" 1073741888
  cc_pe_push_strpad_sh "$_pe" ".data" 8
  zip_push32_sh "$_pe" "$_dvsz"; zip_push32_sh "$_pe" "$_drva"; zip_push32_sh "$_pe" "$_drsz"; zip_push32_sh "$_pe" "$_droff"
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push16_sh "$_pe" 0; zip_push32_sh "$_pe" 3221225536
  # Pad headers to 0x200
  _i=448; while [ "$_i" -lt "$_troff" ]; do lpush "$_pe" "$_zvid"; _i=$((_i + 1)); done
  # .text
  _i=0; while [ "$_i" -lt "$CC_TXN" ]; do eval "lpushi \"\$_pe\" \"\$CCTX_${_i}\""; _i=$((_i + 1)); done
  _i=$((_troff + CC_TXN)); while [ "$_i" -lt "$_rroff" ]; do lpush "$_pe" "$_zvid"; _i=$((_i + 1)); done
  # .rdata: IAT + ImportDir + ILT + KERNEL32.dll + Hint/Names + .rodata
  for _ho in 216 230 246 258 270 284 298 314 328; do cc_push64_sh "$_pe" $((_rrva + _ho)); done
  cc_push64_sh "$_pe" 0
  zip_push32_sh "$_pe" $((_rrva + 120)); zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0
  zip_push32_sh "$_pe" $((_rrva + 200)); zip_push32_sh "$_pe" "$_rrva"
  zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0; zip_push32_sh "$_pe" 0
  for _ho in 216 230 246 258 270 284 298 314 328; do cc_push64_sh "$_pe" $((_rrva + _ho)); done
  cc_push64_sh "$_pe" 0
  cc_pe_push_strpad_sh "$_pe" "KERNEL32.dll" 16
  _hn_cur=216
  for _fn in ExitProcess GetStdHandle WriteFile ReadFile CreateFileA CloseHandle VirtualAlloc VirtualFree GetCommandLineA; do
    zip_push16_sh "$_pe" 0
    _fl=$(( ${#_fn} + 1 ))
    _fpad=$(( (_fl + 2 + 1) & ~1 ))
    cc_pe_push_strpad_sh "$_pe" "$_fn" $((_fpad - 2))
    _hn_cur=$((_hn_cur + _fpad))
  done
  while [ "$_hn_cur" -lt "$_idpad" ]; do lpush "$_pe" "$_zvid"; _hn_cur=$((_hn_cur + 1)); done
  _i=0; while [ "$_i" -lt "$CC_RON" ]; do eval "lpushi \"\$_pe\" \"\$CCRO_${_i}\""; _i=$((_i + 1)); done
  _i=$((_rroff + _rvsz)); while [ "$_i" -lt "$_droff" ]; do lpush "$_pe" "$_zvid"; _i=$((_i + 1)); done
  # .data
  _i=0; while [ "$_i" -lt "$CC_DAN" ]; do eval "lpushi \"\$_pe\" \"\$CCDA_${_i}\""; _i=$((_i + 1)); done
  _i=$CC_DAN; while [ "$_i" -lt "$_drsz" ]; do lpush "$_pe" "$_zvid"; _i=$((_i + 1)); done
  RET=$_pe; return 0
}

cc_known_opts_sh() {
  # cc_known_opts_sh <fn_name> <optm> : reject the first key that <fn_name> does not know.
  # `cc_known_opts_c` is the C peer. The two key lists and the error text must be the same.
  eval "_cko_n=\$VM_$2"; _cko_i=0
  while [ "$_cko_i" -lt "$_cko_n" ]; do
    eval "_cko_k=\$VMK_${2}_${_cko_i}"
    case $_cko_k in
    target|preamble|defines|c99|long64) ;;
    args|stdin|stdin_bytes|cwd|env|timeout_ms)
      if [ "$1" != "cc/exec" ]; then rerr "${1}: unknown option '${_cko_k}'"; return 1; fi ;;
    *) rerr "${1}: unknown option '${_cko_k}'"; return 1 ;;
    esac
    _cko_i=$((_cko_i + 1))
  done
  return 0
}

cc_parse_opts_sh() {
  # cc_parse_opts_sh <fn_name> <optm_or_0> -> CC_OPT_PRE=0|1, CC_OPT_DEF=mid|0, CC_OPT_TGT=linux-x86_64|linux-arm64|macos-arm64|windows-x86_64|wasm32, CC_OPT_HAS_TGT=0|1, CC_OPT_C99=0|1, CC_OPT_L64=0|1
  _cpo_fn=$1; _cpo_m=$2
  CC_OPT_PRE=1; CC_OPT_DEF=0; CC_OPT_TGT="linux-x86_64"; CC_OPT_HAS_TGT=0; CC_OPT_C99=0; CC_OPT_L64=0
  [ "$_cpo_m" -eq 0 ] && return 0
  cc_known_opts_sh "$_cpo_fn" "$_cpo_m" || return 1
  if mget "$_cpo_m" "target"; then
    req_t "$_cpo_fn" "$RET" "S" || return 1
    vget _cpo_tg "$RET"
    case $_cpo_tg in
    linux-x86_64|linux-arm64|macos-arm64|windows-x86_64|wasm32) CC_OPT_TGT=$_cpo_tg; CC_OPT_HAS_TGT=1 ;;
    *) rerr "${_cpo_fn}: unsupported target '${_cpo_tg}' (supported: \"linux-x86_64\", \"linux-arm64\", \"macos-arm64\", \"windows-x86_64\", \"wasm32\")"; return 1 ;;
    esac
  fi
  if mget "$_cpo_m" "preamble"; then
    req_t "$_cpo_fn" "$RET" "B" || return 1
    vget CC_OPT_PRE "$RET"
  fi
  if mget "$_cpo_m" "c99"; then
    req_t "$_cpo_fn" "$RET" "B" || return 1
    vget CC_OPT_C99 "$RET"
  fi
  if mget "$_cpo_m" "long64"; then
    req_t "$_cpo_fn" "$RET" "B" || return 1
    vget CC_OPT_L64 "$RET"
  fi
  if mget "$_cpo_m" "defines"; then
    req_t "$_cpo_fn" "$RET" "M" || return 1
    _cpo_dm=$RET; eval "_cpo_dn=\$VM_$_cpo_dm"; _cpo_di=0
    while [ "$_cpo_di" -lt "$_cpo_dn" ]; do
      eval "_cpo_dk=\$VMK_${_cpo_dm}_${_cpo_di}; _cpo_dv=\$VMV_${_cpo_dm}_${_cpo_di}"
      case $_cpo_dk in
      [A-Za-z_]*)
        case $_cpo_dk in
        *[!A-Za-z0-9_]*) rerr "${_cpo_fn}: defines key '${_cpo_dk}' must be a valid C identifier"; return 1 ;;
        esac ;;
      *) rerr "${_cpo_fn}: defines key '${_cpo_dk}' must be a valid C identifier"; return 1 ;;
      esac
      vtype _cpo_dt "$_cpo_dv"
      if [ "$_cpo_dt" != "S" ]; then rerr "${_cpo_fn}: defines values must be str"; return 1; fi
      _cpo_di=$((_cpo_di + 1))
    done
    CC_OPT_DEF=$_cpo_dm
  fi
  return 0
}

CCX_MOD_ENV=""

ensure_cc_expert_env_sh() {
  if [ -n "$CCX_MOD_ENV" ]; then return 0; fi
  env_new "$ROOT_ENV"; _cce_e=$RET
  intern_sym "CC_EXPERT_LIB_ONLY"; env_def "$_cce_e" "$RET" "$V_TRUE"
  _cce_src=$(emit_cc_expert)
  push_sp
  eval "F${SP}_ccee=\$_cce_e; F${SP}_cccl=\$CUR_LINE"
  eval_program_in "$_cce_src" "$_cce_e"
  _cce_rc=$?
  eval "_cce_e=\$F${SP}_ccee; CUR_LINE=\$F${SP}_cccl"
  pop_sp
  if [ "$_cce_rc" -ne 0 ] || [ "$ERR" -ne 0 ]; then return 1; fi
  CCX_MOD_ENV=$_cce_e
  return 0
}

call_builtin_cc() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  cc/recon)
    ac 0 1 || return 1
    if [ "$CALL_DEPTH" -ge 150 ]; then rerr "recursion depth exceeded (limit: 150)"; return 1; fi
    mkm; _ccx_om=$RET
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" M || return 1
      eval "_ccx_mn=\$VM_${_v1}"; _ccx_mi=0
      while [ "$_ccx_mi" -lt "$_ccx_mn" ]; do
        eval "_ccx_mk=\$VMK_${_v1}_${_ccx_mi}; _ccx_mv=\$VMV_${_v1}_${_ccx_mi}"
        mput "$_ccx_om" "$_ccx_mk" "$_ccx_mv"
        _ccx_mi=$((_ccx_mi + 1))
      done
    fi
    if cap_is_denied "c-compiler" || cap_is_denied "exec" || cap_is_denied "fs-read"; then
      mput "$_ccx_om" "allow_c99" "$V_FALSE"
    fi
    push_sp
    eval "F${SP}_ccx_om=\$_ccx_om; F${SP}_ccx_cl=\$CUR_LINE"
    if ! ensure_cc_expert_env_sh; then
      eval "CUR_LINE=\$F${SP}_ccx_cl"
      pop_sp; return 1
    fi
    eval "_ccx_om=\$F${SP}_ccx_om"
    intern_sym "ccx/recon"
    if ! env_get "$CCX_MOD_ENV" "$RET"; then
      eval "CUR_LINE=\$F${SP}_ccx_cl"
      pop_sp; rerr "cc/recon: internal ccx/recon missing"; return 1
    fi
    _ccx_fn=$RET
    mkl; _ccx_ca=$RET; lpush "$_ccx_ca" "$_ccx_om"
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=cc/recon"
    callv "$_ccx_fn" "$_ccx_ca" "$CCX_MOD_ENV"
    _ccx_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    eval "CUR_LINE=\$F${SP}_ccx_cl"
    pop_sp
    return "$_ccx_rc"
    ;;
  cc/build)
    ac 1 1 || return 1
    get_v1; rt "$_v1" M || return 1
    if mget "$_v1" "stage0" && is_truthy "$RET"; then
      req_cap "fs-read" || return 1
      req_cap "fs-write" || return 1
      # Stage-0 cannot do what these options ask for. Do not ignore them.
      for _s0_k in c99 long64 reactor; do
        if mget "$_v1" "$_s0_k" && is_truthy "$RET"; then
          rerr "cc/build (stage0): option '${_s0_k}' needs Stage-2, but stage0 is true"; return 1
        fi
      done
      _s0_in=""
      if mget "$_v1" "src"; then
        vtype _s0_st "$RET"
        [ "$_s0_st" = "S" ] && vget _s0_in "$RET"
      fi
      if [ -z "$_s0_in" ] && mget "$_v1" "srcs"; then
        _s0_sv=$RET; vtype _s0_st "$_s0_sv"
        if [ "$_s0_st" = "S" ]; then
          vget _s0_in "$_s0_sv"
        elif [ "$_s0_st" = "L" ]; then
          llen _s0_sn "$_s0_sv"
          if [ "$_s0_sn" -eq 1 ]; then
            lget _s0_e0 "$_s0_sv" 0; vtype _s0_et "$_s0_e0"
            [ "$_s0_et" = "S" ] && vget _s0_in "$_s0_e0"
          fi
        fi
      fi
      if [ -z "$_s0_in" ]; then rerr "cc/build (stage0): requires single 'src' string"; return 1; fi
      req_fsr "$_s0_in" 1 || return 1
      cc_host_target_sh; _s0_htgt=$RET
      _s0_tgt=""
      if mget "$_v1" "target"; then
        _s0_tv=$RET; req_t "cc/build (stage0): target" "$_s0_tv" "S" || return 1
        vget _s0_tgt "$_s0_tv"
      fi
      if [ -z "$_s0_tgt" ]; then
        if [ "$_s0_htgt" = "unknown" ]; then _s0_tgt="linux-x86_64"; else _s0_tgt=$_s0_htgt; fi
      fi
      _s0_out=""
      if mget "$_v1" "out"; then
        _s0_ov=$RET; req_t "cc/build (stage0): out" "$_s0_ov" "S" || return 1
        vget _s0_out "$_s0_ov"
      fi
      if [ -z "$_s0_out" ]; then
        if [ "$_s0_tgt" = "windows-x86_64" ]; then _s0_out="a.exe"
        elif [ "$_s0_tgt" = "wasm32" ]; then _s0_out="a.wasm"
        else _s0_out="a.out"; fi
      fi
      req_fsr "$_s0_out" 1 || return 1
      mkm; _s0_om=$RET
      mputs "$_s0_om" "target" "$_s0_tgt"
      if mget "$_v1" "preamble"; then mput "$_s0_om" "preamble" "$RET"; else mput "$_s0_om" "preamble" "$V_TRUE"; fi
      if mget "$_v1" "defines"; then
        _s0_dv=$RET; vtype _s0_dt "$_s0_dv"
        if [ "$_s0_dt" = "L" ]; then
          mkm; _s0_dm=$RET
          llen _s0_dn "$_s0_dv"; _s0_di=0
          while [ "$_s0_di" -lt "$_s0_dn" ]; do
            lget _s0_de "$_s0_dv" "$_s0_di"
            req_t "cc/build defines item" "$_s0_de" "S" || return 1
            vget _s0_sp "$_s0_de"
            case $_s0_sp in *=*) mputs "$_s0_dm" "${_s0_sp%%=*}" "${_s0_sp#*=}" ;; *) mputs "$_s0_dm" "$_s0_sp" "1" ;; esac
            _s0_di=$((_s0_di + 1))
          done
          mput "$_s0_om" "defines" "$_s0_dm"
        else
          mput "$_s0_om" "defines" "$_s0_dv"
        fi
      fi
      cc_parse_opts_sh "cc/build" "$_s0_om" || return 1
      if [ ! -r "$_s0_in" ] || [ -d "$_s0_in" ]; then rerr "cc/build: cannot read '$_s0_in'"; return 1; fi
      read_file_exact "$_s0_in"; _s0_src=$RET
      _s0_tmp="${_s0_out}.tmp.$$"
      req_fsr "$_s0_tmp" 0 || return 1
      if [ -e "$_s0_tmp" ] || [ -L "$_s0_tmp" ]; then rerr "cc/build: temp file already exists"; return 1; fi
      case $_s0_tmp in -*) _s0_tc="./$_s0_tmp" ;; *) _s0_tc=$_s0_tmp ;; esac
      _s0_ch=$(s1_find_bin_sh chmod); _s0_mv=$(s1_find_bin_sh mv); _s0_rm=$(s1_find_bin_sh rm)
      if [ "$CC_OPT_TGT" = "linux-x86_64" ]; then
        if ! cc_compile_to_elf64_sh "$_s0_src" "$CC_OPT_PRE" "$CC_OPT_DEF" "$_s0_tmp" || [ -z "$_s0_ch" ] || ! "$_s0_ch" 0755 "$_s0_tc" 2>/dev/null; then
          [ -n "$_s0_rm" ] && "$_s0_rm" -f -- "$_s0_tmp" 2>/dev/null || true
          [ "$ERR" -eq 0 ] && rerr "cc/build: cannot write output file '$_s0_out'"
          return 1
        fi
      else
        case $CC_OPT_TGT in
        linux-arm64)    cc_compile_arm64_sh "$_s0_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 0 || return 1 ;;
        macos-arm64)    cc_compile_arm64_sh "$_s0_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 1 || return 1 ;;
        windows-x86_64) cc_compile_to_win64_pe_sh "$_s0_src" "$CC_OPT_PRE" "$CC_OPT_DEF" || return 1 ;;
        wasm32)         cc_compile_to_wasm32_sh "$_s0_src" "$CC_OPT_PRE" "$CC_OPT_DEF" || return 1 ;;
        esac
        _s0_bin=$RET; llen _s0_blen "$_s0_bin"
        if ! gz_write_list_sh "$_s0_bin" "$_s0_blen" "$_s0_tmp" || [ -z "$_s0_ch" ] || ! "$_s0_ch" 0755 "$_s0_tc" 2>/dev/null; then
          [ -n "$_s0_rm" ] && "$_s0_rm" -f -- "$_s0_tmp" 2>/dev/null || true
          rerr "cc/build: cannot write output file '$_s0_out'"; return 1
        fi
      fi
      if [ -z "$_s0_mv" ] || ! "$_s0_mv" -f -- "$_s0_tmp" "$_s0_out" 2>/dev/null; then
        [ -n "$_s0_rm" ] && "$_s0_rm" -f -- "$_s0_tmp" 2>/dev/null || true
        rerr "cc/build: failed renaming output file '$_s0_out'"; return 1
      fi
      mks "$_s0_out"; return 0
    fi
    if cap_is_denied "c-compiler"; then rerr "capability denied: c-compiler"; return 1; fi
    req_cap "exec" || return 1
    req_cap "fs-read" || return 1
    req_cap "fs-write" || return 1
    if [ "$CALL_DEPTH" -ge 150 ]; then rerr "recursion depth exceeded (limit: 150)"; return 1; fi
    push_sp
    eval "F${SP}_ccx_om=\$_v1; F${SP}_ccx_cl=\$CUR_LINE"
    if ! ensure_cc_expert_env_sh; then
      eval "CUR_LINE=\$F${SP}_ccx_cl"
      pop_sp; return 1
    fi
    eval "_ccx_om=\$F${SP}_ccx_om"
    intern_sym "ccx/build"
    if ! env_get "$CCX_MOD_ENV" "$RET"; then
      eval "CUR_LINE=\$F${SP}_ccx_cl"
      pop_sp; rerr "cc/build: internal ccx/build missing"; return 1
    fi
    _ccx_fn=$RET
    mkl; _ccx_ca=$RET; lpush "$_ccx_ca" "$_ccx_om"
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=cc/build"
    callv "$_ccx_fn" "$_ccx_ca" "$CCX_MOD_ENV"
    _ccx_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    eval "CUR_LINE=\$F${SP}_ccx_cl"
    pop_sp
    return "$_ccx_rc"
    ;;
  cc/compile)
    ac 1 2 || return 1; get_v1; rt "$_v1" S || return 1
    vget _cc_src "$_v1"
    _cc_om=0
    if [ "$_ac" -eq 2 ]; then lget _v2 "$_al" 1; rt "$_v2" M || return 1; _cc_om=$_v2; fi
    cc_parse_opts_sh "cc/compile" "$_cc_om" || return 1
    # The first two errors are the same as in `src/c/29k_builtins_cc.c`. Only the third is for sh.
    if [ "$CC_OPT_C99" -eq 1 ] && [ "$CC_OPT_TGT" != "wasm32" ]; then
      rerr "cc/compile: c99 in-process mode is supported for target \"wasm32\" (use shimu-cc --stage2 for native C99)"
      return 1
    fi
    if [ "$CC_OPT_L64" -eq 1 ] && [ "$CC_OPT_C99" -ne 1 ]; then
      rerr "cc/compile: long64 option requires target \"wasm32\" with c99 true"
      return 1
    fi
    if [ "$CC_OPT_C99" -eq 1 ]; then
      rerr "cc/compile: c99 in-process wasm32 mode requires native C99 or shimu.wasm runtime"
      return 1
    fi
    case $CC_OPT_TGT in
    linux-arm64)    cc_compile_arm64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 0 ;;
    macos-arm64)    cc_compile_arm64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 1 ;;
    windows-x86_64) cc_compile_to_win64_pe_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" ;;
    wasm32)         cc_compile_to_wasm32_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" ;;
    *)              cc_compile_to_elf64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" ;;
    esac
    return $?
    ;;
  cc/exec)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    req_cap "fs-write" || return 1
    get_v1; rt "$_v1" S || return 1
    vget _cc_src "$_v1"
    _cc_om=0; _cc_args=0; _cc_po=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" M || return 1; _cc_om=$_v2
      if mget "$_v2" "args"; then
        req_t "cc/exec args" "$RET" "L" || return 1
        _cc_args=$RET; llen _cc_an "$_cc_args"; _cc_ai=0
        while [ "$_cc_ai" -lt "$_cc_an" ]; do
          lget _cc_ae "$_cc_args" "$_cc_ai"
          req_t "cc/exec args item" "$_cc_ae" "S" || return 1
          _cc_ai=$((_cc_ai + 1))
        done
      fi
      mkm; _cc_po=$RET
      for _cc_pk in stdin stdin_bytes cwd env timeout_ms; do
        if mget "$_v2" "$_cc_pk"; then
          _cc_pv=$RET
          if [ "$_cc_pk" = "cwd" ]; then
            req_t "cc/exec cwd" "$_cc_pv" "S" || return 1
            vget _cc_cwd "$_cc_pv"
            req_fsr "$_cc_cwd" 1 || return 1
          fi
          mput "$_cc_po" "$_cc_pk" "$_cc_pv"
        fi
      done
    fi
    cc_parse_opts_sh "cc/exec" "$_cc_om" || return 1
    if [ "$CC_OPT_C99" -eq 1 ] || [ "$CC_OPT_L64" -eq 1 ]; then
      rerr "cc/exec: c99/long64 in-process options are only supported on cc/compile with target \"wasm32\""
      return 1
    fi
    _cc_arch=""
    if command -v uname >/dev/null 2>&1; then _cc_arch=$(uname -m 2>/dev/null || true); fi
    _cc_htgt=""
    if [ "$CAP_OS" = "linux" ] && [ "$_cc_arch" = "x86_64" ]; then _cc_htgt="linux-x86_64"
    elif [ "$CAP_OS" = "linux" ] && { [ "$_cc_arch" = "aarch64" ] || [ "$_cc_arch" = "arm64" ]; }; then _cc_htgt="linux-arm64"
    elif [ "$CAP_OS" = "macos" ] && { [ "$_cc_arch" = "arm64" ] || [ "$_cc_arch" = "aarch64" ]; }; then _cc_htgt="macos-arm64"
    elif [ "$CAP_OS" = "windows" ] && [ "$_cc_arch" = "x86_64" ]; then _cc_htgt="windows-x86_64"
    fi
    if [ "$CC_OPT_HAS_TGT" -eq 0 ] && [ -n "$_cc_htgt" ]; then CC_OPT_TGT=$_cc_htgt; fi
    if [ -z "$_cc_htgt" ] || [ "$CC_OPT_TGT" != "$_cc_htgt" ]; then
      rerr "cc/exec: native execution requires a matching host (linux-x86_64, linux-arm64, macos-arm64, or windows-x86_64; use cc/compile to cross-emit)"; return 1
    fi
    if ! mk_priv_tmpdir_sh "shimu_ccx_"; then rerr "cc/exec: cannot create private temp dir"; return 1; fi
    _cc_dir=$RET
    if [ "$CC_OPT_TGT" = "windows-x86_64" ]; then _cc_bin="${_cc_dir}/a.exe"; else _cc_bin="${_cc_dir}/a.out"; fi
    case $_cc_bin in -*) _cc_bc="./$_cc_bin" ;; *) _cc_bc=$_cc_bin ;; esac
    if [ "$CC_OPT_TGT" = "linux-x86_64" ]; then
      if ! cc_compile_to_elf64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" "$_cc_bin"; then
        rm -rf -- "$_cc_dir" 2>/dev/null || /bin/rm -rf -- "$_cc_dir" 2>/dev/null || true
        return 1
      fi
      _cc_elen=$RET
      if ! chmod 0700 "$_cc_bc" 2>/dev/null; then
        rm -rf -- "$_cc_dir" 2>/dev/null || /bin/rm -rf -- "$_cc_dir" 2>/dev/null || true
        rerr "cc/exec: cannot chmod temp executable"; return 1
      fi
    else
      case $CC_OPT_TGT in
      linux-arm64)    cc_compile_arm64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 0 || { rm -rf -- "$_cc_dir" 2>/dev/null || true; return 1; } ;;
      macos-arm64)    cc_compile_arm64_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 1 || { rm -rf -- "$_cc_dir" 2>/dev/null || true; return 1; } ;;
      windows-x86_64) cc_compile_to_win64_pe_sh "$_cc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" || { rm -rf -- "$_cc_dir" 2>/dev/null || true; return 1; } ;;
      esac
      _cc_elf=$RET; llen _cc_elen "$_cc_elf"
      if ! gz_write_list_sh "$_cc_elf" "$_cc_elen" "$_cc_bin" || ! chmod 0700 "$_cc_bc" 2>/dev/null; then
        rm -rf -- "$_cc_dir" 2>/dev/null || /bin/rm -rf -- "$_cc_dir" 2>/dev/null || true
        rerr "cc/exec: cannot write temp executable"; return 1
      fi
    fi
    mkl; _cc_av=$RET
    lpushs "$_cc_av" "$_cc_bin"
    if [ "$_cc_args" -ne 0 ]; then
      llen _cc_an "$_cc_args"; _cc_ai=0
      while [ "$_cc_ai" -lt "$_cc_an" ]; do
        lget _cc_ae "$_cc_args" "$_cc_ai"; lpush "$_cc_av" "$_cc_ae"
        _cc_ai=$((_cc_ai + 1))
      done
    fi
    run_proc_sh "$_cc_av" "$_cc_po"; _cc_rrc=$?
    _cc_res=$RET
    rm -rf -- "$_cc_dir" 2>/dev/null || /bin/rm -rf -- "$_cc_dir" 2>/dev/null || true
    if [ "$_cc_rrc" -ne 0 ]; then
      case $ERR_MSG in 'proc/run: '*) ERR_MSG="cc/exec: ${ERR_MSG#'proc/run: '}" ;; esac
      return "$_cc_rrc"
    fi
    mputi "$_cc_res" "elf_bytes" "$_cc_elen"
    RET=$_cc_res; return 0
    ;;
  self/bootstrap)
    ac 0 2 || return 1
    _bs_out=""; _bs_verb=0
    if [ "$_ac" -ge 1 ]; then
      get_v1
      vtype _bst0 "$_v1"
      if [ "$_bst0" != "N" ]; then
        rt "$_v1" S || return 1
        vget _bs_out "$_v1"
      fi
    fi
    if [ "$_ac" -eq 2 ]; then
      get_v2; rt "$_v2" M || return 1
      if mget "$_v2" "verbose"; then
        vtype _bsvt "$RET"
        if [ "$_bsvt" = "B" ]; then
          vget _bsvb "$RET"
          [ "$_bsvb" = "1" ] && _bs_verb=1
        fi
      fi
    fi
    do_self_bootstrap_sh "$_bs_out" "$_bs_verb"
    return $?
    ;;
  *) return 127 ;;
  esac
}

s1_find_bin_sh() {
  # Resolve coreutils binary even under env -i PATH=""
  if command -v "$1" >/dev/null 2>&1; then
    command -v "$1"
  elif [ -x "/bin/$1" ]; then
    printf '/bin/%s' "$1"
  elif [ -x "/usr/bin/$1" ]; then
    printf '/usr/bin/%s' "$1"
  else
    printf ''
  fi
}

s1_mono_ms_sh() {
  _sm_r=0
  if [ -r /proc/uptime ]; then
    IFS=' .' read -r _sm_s _sm_cs _sm_x < /proc/uptime 2>/dev/null || _sm_s=""
    case $_sm_s in ''|*[!0-9]*) _sm_s="" ;; esac
    case $_sm_cs in ''|*[!0-9]*) _sm_cs="0" ;; esac
    if [ -n "$_sm_s" ]; then
      _sm_cs=${_sm_cs#0}; [ -z "$_sm_cs" ] && _sm_cs=0
      _sm_r=$((_sm_s * 1000 + _sm_cs * 10))
    fi
  fi
  RET=$_sm_r
}

s1_sha256_file_sh() {
  _shf_p=$1
  _shf_b=$(s1_find_bin_sh sha256sum)
  if [ -n "$_shf_b" ]; then
    _shf_o=$("$_shf_b" < "$_shf_p" 2>/dev/null || true)
    RET=${_shf_o%% *}
    return 0
  fi
  _shf_b=$(s1_find_bin_sh shasum)
  if [ -n "$_shf_b" ]; then
    _shf_o=$("$_shf_b" -a 256 < "$_shf_p" 2>/dev/null || true)
    RET=${_shf_o%% *}
    return 0
  fi
  _shf_b=$(s1_find_bin_sh openssl)
  if [ -n "$_shf_b" ]; then
    _shf_o=$("$_shf_b" dgst -sha256 -r < "$_shf_p" 2>/dev/null || true)
    RET=${_shf_o%% *}
    return 0
  fi
  RET=""
  return 0
}

s1_file_size_sh() {
  _sfs_p=$1
  _sfs_wc=$(s1_find_bin_sh wc)
  if [ -n "$_sfs_wc" ]; then
    _sfs_n=$("$_sfs_wc" -c < "$_sfs_p" 2>/dev/null || printf '0')
    set -- $_sfs_n
    RET=${1:-0}
  else
    RET=0
  fi
}

s1_install_inc_dir_sh() {
  # s1_install_inc_dir_sh <inc_dir> -> extracts Stage-1 C89 headers
  _s1i_d=$1
  _s1i_mk=$(s1_find_bin_sh mkdir)
  [ -z "$_s1i_mk" ] && return 1
  "$_s1i_mk" -p -- "${_s1i_d}/sys" 2>/dev/null || return 1
  _s1i_tmp="${_s1i_d}/._s1_sr.$$"
  emit_stage1_sysroot_archive > "$_s1i_tmp" 2>/dev/null || return 1
  _s1i_cur=""; _s1i_buf=""
  while IFS= read -r _s1i_ln || [ -n "$_s1i_ln" ]; do
    case $_s1i_ln in
    '@@@SHIMU_S1_HDR:'*)
      if [ -n "$_s1i_cur" ]; then
        printf '%s' "$_s1i_buf" > "${_s1i_d}/${_s1i_cur}" 2>/dev/null || { _s1i_rm=$(s1_find_bin_sh rm); [ -n "$_s1i_rm" ] && "$_s1i_rm" -f -- "$_s1i_tmp" 2>/dev/null; return 1; }
      fi
      _s1i_cur=${_s1i_ln#'@@@SHIMU_S1_HDR:'}; _s1i_buf=""
      ;;
    *) _s1i_buf="${_s1i_buf}${_s1i_ln}${NL}" ;;
    esac
  done < "$_s1i_tmp"
  if [ -n "$_s1i_cur" ]; then
    printf '%s' "$_s1i_buf" > "${_s1i_d}/${_s1i_cur}" 2>/dev/null || { _s1i_rm=$(s1_find_bin_sh rm); [ -n "$_s1i_rm" ] && "$_s1i_rm" -f -- "$_s1i_tmp" 2>/dev/null; return 1; }
  fi
  _s1i_rm=$(s1_find_bin_sh rm); [ -n "$_s1i_rm" ] && "$_s1i_rm" -f -- "$_s1i_tmp" 2>/dev/null || true
  return 0
}

s2_install_sysroot_sh() {
  # s2_install_sysroot_sh <root_dir> -> extracts Stage-2 C99 sysroot into <root_dir>/include; sets _S2_HDR_N, _S2_HDR_BYTES
  _s2i_d=$1
  _s2i_mk=$(s1_find_bin_sh mkdir)
  [ -z "$_s2i_mk" ] && return 1
  "$_s2i_mk" -p -- "${_s2i_d}/include/sys" "${_s2i_d}/include/arpa" "${_s2i_d}/include/netinet" 2>/dev/null || return 1
  _s2i_tmp="${_s2i_d}/._s2_sr.$$"
  emit_stage2_sysroot_archive > "$_s2i_tmp" 2>/dev/null || return 1
  _S2_HDR_N=0; _S2_HDR_BYTES=0
  _s2i_cur=""; _s2i_buf=""
  while IFS= read -r _s2i_ln || [ -n "$_s2i_ln" ]; do
    case $_s2i_ln in
    '@@@SHIMU_S2_HDR:'*)
      if [ -n "$_s2i_cur" ]; then
        printf '%s' "$_s2i_buf" > "${_s2i_d}/include/${_s2i_cur}" 2>/dev/null || { _s2i_rm=$(s1_find_bin_sh rm); [ -n "$_s2i_rm" ] && "$_s2i_rm" -f -- "$_s2i_tmp" 2>/dev/null; return 1; }
        _S2_HDR_BYTES=$((_S2_HDR_BYTES + ${#_s2i_buf}))
      fi
      _s2i_cur=${_s2i_ln#'@@@SHIMU_S2_HDR:'}; _s2i_buf=""
      _S2_HDR_N=$((_S2_HDR_N + 1))
      ;;
    *) _s2i_buf="${_s2i_buf}${_s2i_ln}${NL}" ;;
    esac
  done < "$_s2i_tmp"
  if [ -n "$_s2i_cur" ]; then
    printf '%s' "$_s2i_buf" > "${_s2i_d}/include/${_s2i_cur}" 2>/dev/null || { _s2i_rm=$(s1_find_bin_sh rm); [ -n "$_s2i_rm" ] && "$_s2i_rm" -f -- "$_s2i_tmp" 2>/dev/null; return 1; }
    _S2_HDR_BYTES=$((_S2_HDR_BYTES + ${#_s2i_buf}))
  fi
  _s2i_rm=$(s1_find_bin_sh rm); [ -n "$_s2i_rm" ] && "$_s2i_rm" -f -- "$_s2i_tmp" 2>/dev/null || true
  return 0
}

do_self_bootstrap_sh() {
  # do_self_bootstrap_sh [out_path] [verbose:0|1]
  req_cap "fs-write" || return 1
  _bs_out=$1
  _bs_verb=${2:-0}
  s1_mono_ms_sh; _bs_t0=$RET
  if [ -z "$_bs_out" ]; then
    if [ -n "${HOME:-}" ]; then _bs_out="${HOME}/.local/bin/shimu-stage2"
    else _bs_out="./shimu-stage2"; fi
  fi
  _bs_srout="${_bs_out}.sysroot"
  req_fsr "$_bs_out" 1 || return 1
  req_fsr "$_bs_srout" 1 || return 1

  _bs_mk=$(s1_find_bin_sh mkdir)
  _bs_ch=$(s1_find_bin_sh chmod)
  _bs_mv=$(s1_find_bin_sh mv)
  _bs_rm=$(s1_find_bin_sh rm)
  _bs_un=$(s1_find_bin_sh uname)
  _bs_cp=$(s1_find_bin_sh cp)

  case $_bs_out in
  */*) _bs_par=${_bs_out%/*}; [ -n "$_bs_par" ] && [ -n "$_bs_mk" ] && "$_bs_mk" -p -- "$_bs_par" 2>/dev/null || true ;;
  esac

  _bs_src=$(emit_stage1_c0; printf x); _bs_src=${_bs_src%x}
  _bs_libc=$(emit_stage1_libc; printf x); _bs_libc=${_bs_libc%x}

  _bs_tmpd=""
  _bs_mkt=$(s1_find_bin_sh mktemp)
  if [ -n "$_bs_mkt" ]; then
    _bs_tmpd=$(umask 077 && "$_bs_mkt" -d "${TMPDIR:-/tmp}/shimu_s2boot.XXXXXX" 2>/dev/null || true)
  fi
  if [ -z "$_bs_tmpd" ] && [ -n "$_bs_mk" ]; then
    _bs_tmpd="${TMPDIR:-/tmp}/shimu_s2boot_$$"
    (umask 077 && "$_bs_mk" -p -- "$_bs_tmpd") 2>/dev/null || _bs_tmpd=""
  fi
  if [ -z "$_bs_tmpd" ]; then
    rerr "self/bootstrap: failed to create temp workspace"; return 1
  fi

  if ! s1_install_inc_dir_sh "${_bs_tmpd}/s1_sysroot/include" || ! s2_install_sysroot_sh "${_bs_tmpd}/s2_sysroot"; then
    [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
    rerr "self/bootstrap: failed staging embedded sysroots"; return 1
  fi
  printf '%s' "$_bs_src" > "${_bs_tmpd}/stage1.c0" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed staging stage1.c0"; return 1; }
  printf '%s' "$_bs_libc" > "${_bs_tmpd}/s1_sysroot/s1_libc.c" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed staging s1_libc.c"; return 1; }
  emit_stage2_c > "${_bs_tmpd}/stage2.c" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed staging stage2.c"; return 1; }
  s1_file_size_sh "${_bs_tmpd}/stage2.c"; _bs_s2_b=$RET
  _bs_c0_b=${#_bs_src}
  _bs_lc_b=${#_bs_libc}

  if [ "$_bs_verb" -eq 1 ]; then
    printf 'shimu bootstrap: zero-GCC self-hosting C89 -> C99 compiler chain (linux-x86_64)\n'
    printf '  runtime   : sh (host_cc: bypassed; external_tools: 0)\n'
    printf '  embedded  : stage1.c0 (%s B) + s1_libc.c (%s B) + stage2.c (%s B) + sysroot (%s headers, %s B)\n' \
      "$_bs_c0_b" "$_bs_lc_b" "$_bs_s2_b" "$_S2_HDR_N" "$_S2_HDR_BYTES"
  fi

  # [1/6] Stage-0 -> s1_gen1
  s1_mono_ms_sh; _bs_t1=$RET
  _bs_g1="${_bs_tmpd}/s1_gen1"
  if ! cc_compile_to_elf64_sh "$_bs_src" 1 0 "$_bs_g1"; then
    [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
    return 1
  fi
  _bs_g1_len=$RET
  s1_mono_ms_sh; _bs_dt1=$((RET - _bs_t1))
  [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_g1" 2>/dev/null || true
  s1_sha256_file_sh "$_bs_g1"; _bs_g1_sha=$RET
  if [ "$_bs_verb" -eq 1 ]; then
    printf '  [1/6] stage0    : stage1.c0 -> s1_gen1 (static W^X ELF64, 0 external tools)\n'
    printf '                    %s bytes, sha256=%s (%s ms)\n' "$_bs_g1_len" "${_bs_g1_sha:-n/a}" "$_bs_dt1"
  fi

  _bs_g2_len=0; _bs_g2_sha=""; _bs_g3_len=0; _bs_g3_sha=""
  _bs_s2g1_len=0; _bs_s2g1_sha=""; _bs_s2g2_len=0; _bs_s2g2_sha=""; _bs_s2g3_len=0; _bs_s2g3_sha=""
  _bs_s1fix=0; _bs_s2fix=0; _bs_ver=0; _bs_smk_out=""
  _bs_final_bin=$_bs_g1; _bs_final_len=$_bs_g1_len
  _bs_s1_final=$_bs_g1

  _bs_arch=""
  [ -n "$_bs_un" ] && _bs_arch=$("$_bs_un" -m 2>/dev/null || true)
  if [ "$CAP_OS" = "linux" ] && [ "$_bs_arch" = "x86_64" ] && cap_effective "exec"; then
    _bs_g2="${_bs_tmpd}/s1_gen2"; _bs_g3="${_bs_tmpd}/s1_gen3"
    _bs_s1inc="${_bs_tmpd}/s1_sysroot/include"; _bs_lc="${_bs_tmpd}/s1_sysroot/s1_libc.c"
    _bs_c0="${_bs_tmpd}/stage1.c0"; _bs_s2c="${_bs_tmpd}/stage2.c"
    _bs_s2inc="${_bs_tmpd}/s2_sysroot/include"
    _bs_s2g1="${_bs_tmpd}/s2_gen1"; _bs_s2g2="${_bs_tmpd}/s2_gen2"; _bs_s2g3="${_bs_tmpd}/s2_gen3"
    _bs_cmp=$(s1_find_bin_sh cmp)

    # [2/6] Stage-1 C89 fixpoint: s1_gen1 -> s1_gen2 -> s1_gen3
    s1_mono_ms_sh; _bs_t2=$RET
    _bs_log2=$("$_bs_g1" -I "$_bs_s1inc" "$_bs_lc" "$_bs_c0" -o "$_bs_g2" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: stage1 pass 1 failed: $_bs_log2"; return 1
    }
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_g2" 2>/dev/null || true
    s1_file_size_sh "$_bs_g2"; _bs_g2_len=$RET; s1_sha256_file_sh "$_bs_g2"; _bs_g2_sha=$RET
    _bs_log3=$("$_bs_g2" -I "$_bs_s1inc" "$_bs_lc" "$_bs_c0" -o "$_bs_g3" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: stage1 pass 2 failed: $_bs_log3"; return 1
    }
    s1_mono_ms_sh; _bs_dt23=$((RET - _bs_t2))
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_g3" 2>/dev/null || true
    s1_file_size_sh "$_bs_g3"; _bs_g3_len=$RET; s1_sha256_file_sh "$_bs_g3"; _bs_g3_sha=$RET
    if [ -n "$_bs_g2_sha" ] && [ "$_bs_g2_sha" = "$_bs_g3_sha" ] && [ "$_bs_g2_len" = "$_bs_g3_len" ]; then _bs_s1fix=1
    elif [ -n "$_bs_cmp" ] && "$_bs_cmp" -s "$_bs_g2" "$_bs_g3" 2>/dev/null; then _bs_s1fix=1; fi
    if [ "$_bs_verb" -eq 1 ]; then
      printf '  [2/6] s1-fixpt  : s1_gen1 -> s1_gen2 -> s1_gen3 (C89, 0 host headers, 0 host libc)\n'
      printf '                    %s bytes, sha256=%s (%s ms)\n' "$_bs_g3_len" "${_bs_g3_sha:-n/a}" "$_bs_dt23"
      [ "$_bs_s1fix" -eq 1 ] && printf '                    PROOF: sha256(s1_gen2) == sha256(s1_gen3) [BIT-EXACT C89 FIXPOINT]\n' || printf '                    PROOF: sha256(s1_gen2) != sha256(s1_gen3) [FIXPOINT MISMATCH]\n'
    fi
    if [ "$_bs_s1fix" -ne 1 ]; then
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: Stage-1 fixpoint mismatch"; return 1
    fi
    _bs_s1_final=$_bs_g3

    # [3/6] Stage-2 gen1: s1_gen3(stage2.c + s1_libc.c) -> s2_gen1
    s1_mono_ms_sh; _bs_t3=$RET
    _bs_log_s2g1=$("$_bs_g3" -I "$_bs_s1inc" "$_bs_lc" "$_bs_s2c" -o "$_bs_s2g1" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: stage2 gen1 build failed: $_bs_log_s2g1"; return 1
    }
    s1_mono_ms_sh; _bs_dt3=$((RET - _bs_t3))
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_s2g1" 2>/dev/null || true
    s1_file_size_sh "$_bs_s2g1"; _bs_s2g1_len=$RET; s1_sha256_file_sh "$_bs_s2g1"; _bs_s2g1_sha=$RET
    if [ "$_bs_verb" -eq 1 ]; then
      printf '  [3/6] stage2-g1 : s1_gen3(stage2.c + s1_libc.c) -> s2_gen1 (static W^X ELF64, 0 host gcc/as/ld)\n'
      printf '                    %s bytes, sha256=%s (%s ms)\n' "$_bs_s2g1_len" "${_bs_s2g1_sha:-n/a}" "$_bs_dt3"
    fi

    # [4/6] Stage-2 self-host pass 1: s2_gen1 -> s2_gen2
    s1_mono_ms_sh; _bs_t4=$RET
    _bs_log_s2g2=$("$_bs_s2g1" -I "$_bs_s2inc" "$_bs_s2c" -o "$_bs_s2g2" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: stage2 self-host pass 1 failed: $_bs_log_s2g2"; return 1
    }
    s1_mono_ms_sh; _bs_dt4=$((RET - _bs_t4))
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_s2g2" 2>/dev/null || true
    s1_file_size_sh "$_bs_s2g2"; _bs_s2g2_len=$RET; s1_sha256_file_sh "$_bs_s2g2"; _bs_s2g2_sha=$RET
    if [ "$_bs_verb" -eq 1 ]; then
      printf '  [4/6] s2-self   : s2_gen1(stage2.c + s2_sysroot) -> s2_gen2 (dynamic ELF64, libc.so.6, 0 ld/crt1.o)\n'
      printf '                    %s bytes, sha256=%s (%s ms)\n' "$_bs_s2g2_len" "${_bs_s2g2_sha:-n/a}" "$_bs_dt4"
    fi

    # [5/6] Stage-2 fixpoint pass 2: s2_gen2 -> s2_gen3
    s1_mono_ms_sh; _bs_t5=$RET
    _bs_log_s2g3=$("$_bs_s2g2" -I "$_bs_s2inc" "$_bs_s2c" -o "$_bs_s2g3" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: stage2 fixpoint pass 2 failed: $_bs_log_s2g3"; return 1
    }
    s1_mono_ms_sh; _bs_dt5=$((RET - _bs_t5))
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_s2g3" 2>/dev/null || true
    s1_file_size_sh "$_bs_s2g3"; _bs_s2g3_len=$RET; s1_sha256_file_sh "$_bs_s2g3"; _bs_s2g3_sha=$RET
    if [ -n "$_bs_s2g2_sha" ] && [ "$_bs_s2g2_sha" = "$_bs_s2g3_sha" ] && [ "$_bs_s2g2_len" = "$_bs_s2g3_len" ]; then _bs_s2fix=1
    elif [ -n "$_bs_cmp" ] && "$_bs_cmp" -s "$_bs_s2g2" "$_bs_s2g3" 2>/dev/null; then _bs_s2fix=1; fi
    if [ "$_bs_verb" -eq 1 ]; then
      printf '  [5/6] s2-fixpt  : s2_gen2(stage2.c + s2_sysroot) -> s2_gen3\n'
      printf '                    %s bytes, sha256=%s (%s ms)\n' "$_bs_s2g3_len" "${_bs_s2g3_sha:-n/a}" "$_bs_dt5"
      [ "$_bs_s2fix" -eq 1 ] && printf '                    PROOF: sha256(s2_gen2) == sha256(s2_gen3) [BIT-EXACT SELF-HOSTING FIXPOINT]\n' || printf '                    PROOF: sha256(s2_gen2) != sha256(s2_gen3) [FIXPOINT MISMATCH]\n'
    fi
    if [ "$_bs_s2fix" -ne 1 ]; then
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: Stage-2 C99 fixpoint mismatch"; return 1
    fi

    # [6/6] Live C99 smoke compile & execute via s2_gen3
    _bs_smkc="${_bs_tmpd}/smoke_c99.c"; _bs_smkb="${_bs_tmpd}/smoke_c99"
    printf '%s\n' \
      '#include <stdio.h>' '#include <stdlib.h>' '#include <stdarg.h>' '#include <string.h>' \
      'typedef struct { int a; union { int i; double d; } u; } Box;' \
      'typedef struct { unsigned int f1 : 3; unsigned int f2 : 5; int s3 : 4; } Bits;' \
      'static int cmp_i(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }' \
      'static void emit(const char *fmt, ...) { char b1[128], b2[128]; va_list ap, ap2; va_start(ap, fmt); va_copy(ap2, ap); vsnprintf(b1, sizeof(b1), fmt, ap); vsnprintf(b2, sizeof(b2), fmt, ap2); va_end(ap); va_end(ap2); printf("%s match=%d\n", b1, strcmp(b1, b2) == 0); }' \
      'int main(void) { int sum = 0; for (int i = 1; i <= 10; i++) sum += i; int arr[5] = { 42, 7, 19, 3, 100 }; qsort(arr, 5, sizeof(int), cmp_i); Box *p = &(Box){ .a = 9, .u = { .d = 2.5 } }; Bits bf = { .f1 = 5, .f2 = 21, .s3 = -3 }; unsigned int bs = __builtin_bswap32(0x12345678U); emit("sum=%d sorted=%d,%d,%d bf=%u,%u,%d d=%.1f bs=%x", sum, arr[0], arr[2], arr[4], bf.f1, bf.f2, bf.s3, p->u.d * 4.0 + (double)p->a, bs); return 0; }' > "$_bs_smkc"
    s1_mono_ms_sh; _bs_t6=$RET
    _bs_log6=$("$_bs_s2g3" -I "$_bs_s2inc" "$_bs_smkc" -o "$_bs_smkb" 2>&1) || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: C99 smoke compile failed: $_bs_log6"; return 1
    }
    [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_smkb" 2>/dev/null || true
    _bs_smk_out=$("$_bs_smkb" 2>&1); _bs_rc6r=$?
    s1_mono_ms_sh; _bs_dt6=$((RET - _bs_t6))
    if [ "$_bs_rc6r" -eq 0 ] && [ "$_bs_smk_out" = "sum=55 sorted=3,19,100 bf=5,21,-3 d=19.0 bs=78563412 match=1" ]; then _bs_ver=1; fi
    if [ "$_bs_verb" -eq 1 ]; then
      printf '  [6/6] c99-smoke : s2_gen3(for-init/compound-lit/bitfields/va_copy/qsort/double/bswap32) -> ELF64 -> exec\n'
      printf '                    rc=%s, out="%s" (%s ms)\n' "$_bs_rc6r" "$_bs_smk_out" "$_bs_dt6"
    fi
    if [ "$_bs_ver" -ne 1 ]; then
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: C99 smoke verification failed (rc=$_bs_rc6r, out=\"$_bs_smk_out\")"; return 1
    fi
    _bs_final_bin=$_bs_s2g3; _bs_final_len=$_bs_s2g3_len
  elif [ "$_bs_verb" -eq 1 ]; then
    printf '  [2-6] selfhost  : skipped (non-linux-x86_64 host or exec capability denied)\n'
  fi

  _bs_tmp="${_bs_out}.tmp.$$"
  req_fsr "$_bs_tmp" 0 || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; return 1; }
  if [ -e "$_bs_tmp" ] || [ -L "$_bs_tmp" ]; then
    [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
    rerr "self/bootstrap: temp file already exists for '$_bs_out'"; return 1
  fi
  if [ -n "$_bs_cp" ]; then "$_bs_cp" -- "$_bs_final_bin" "$_bs_tmp" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed writing '$_bs_out'"; return 1; }
  else [ -n "$_bs_mv" ] && "$_bs_mv" -- "$_bs_final_bin" "$_bs_tmp" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed writing '$_bs_out'"; return 1; }; fi
  [ -n "$_bs_ch" ] && "$_bs_ch" 0755 "$_bs_tmp" 2>/dev/null || true
  [ -n "$_bs_mv" ] && "$_bs_mv" -f -- "$_bs_tmp" "$_bs_out" 2>/dev/null || { [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmp" "$_bs_tmpd" 2>/dev/null || true; rerr "self/bootstrap: failed moving '$_bs_out'"; return 1; }

  s2_install_sysroot_sh "$_bs_srout" && s1_install_inc_dir_sh "${_bs_srout}/stage1_include" && \
    printf '%s' "$_bs_libc" > "${_bs_srout}/s1_libc.c" 2>/dev/null && \
    { [ -n "$_bs_cp" ] && "$_bs_cp" -- "$_bs_s1_final" "${_bs_srout}/stage1" 2>/dev/null || "$_bs_mv" -- "$_bs_s1_final" "${_bs_srout}/stage1" 2>/dev/null; } && \
    { [ -z "$_bs_ch" ] || "$_bs_ch" 0755 "${_bs_srout}/stage1" 2>/dev/null || true; } || {
      [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true
      rerr "self/bootstrap: failed installing sysroot '$_bs_srout'"; return 1
    }
  [ -n "$_bs_rm" ] && "$_bs_rm" -rf -- "$_bs_tmpd" 2>/dev/null || true

  s1_mono_ms_sh; _bs_tot=$((RET - _bs_t0))
  _bs_fix=0; [ "$_bs_s1fix" -eq 1 ] && [ "$_bs_s2fix" -eq 1 ] && _bs_fix=1
  if [ "$_bs_verb" -eq 1 ]; then
    _bs_vs="false"; [ "$_bs_ver" -eq 1 ] && _bs_vs="true"
    _bs_desc="Stage-1 C89 compiler (static W^X ELF64)"
    [ "$_bs_s2fix" -eq 1 ] && _bs_desc="Stage-2 C99-subset compiler: linux-x86_64|linux-arm64|macos-arm64|windows-x86_64|wasm32"
    printf '  installed : %s (%s bytes, %s, verified=%s, total=%s ms)\n' "$_bs_out" "$_bs_final_len" "$_bs_desc" "$_bs_vs" "$_bs_tot"
    printf '  sysroot   : %s (%s C99/POSIX/Win32 headers + Stage-1 C89 + s1_libc.c)\n' "$_bs_srout" "$_S2_HDR_N"
    printf '  invoke    : %s -I %s/include prog.c -o prog\n' "$_bs_out" "$_bs_srout"
    printf '              or: shimu --cc --stage2 prog.c -o prog\n'
    printf '              cross: %s --target linux-arm64|macos-arm64|windows-x86_64|wasm32 -I %s/include prog.c -o out\n' "$_bs_out" "$_bs_srout"
  fi

  mkm; _bs_m=$RET
  mk_bool 1; mput "$_bs_m" "ok" "$RET"
  mputs "$_bs_m" "path" "$_bs_out"
  mputs "$_bs_m" "sysroot" "$_bs_srout"
  mputs "$_bs_m" "stage1_path" "${_bs_srout}/stage1"
  mputs "$_bs_m" "stage1_include" "${_bs_srout}/stage1_include"
  mputi "$_bs_m" "bytes" "$_bs_final_len"
  mputs "$_bs_m" "target" "linux-x86_64"
  if [ "$_bs_s2fix" -eq 1 ]; then mputs "$_bs_m" "compiler" "shimu-stage2"; mputs "$_bs_m" "runtime" "stage2-c99"
  else mputs "$_bs_m" "compiler" "shimu-stage1"; mputs "$_bs_m" "runtime" "stage1-c89"; fi
  mputi "$_bs_m" "gen1_bytes" "$_bs_g1_len"; mputs "$_bs_m" "gen1_sha256" "$_bs_g1_sha"
  mputi "$_bs_m" "gen2_bytes" "$_bs_g2_len"; mputs "$_bs_m" "gen2_sha256" "$_bs_g2_sha"
  mputi "$_bs_m" "gen3_bytes" "$_bs_g3_len"; mputs "$_bs_m" "gen3_sha256" "$_bs_g3_sha"
  mk_bool "$_bs_s1fix"; mput "$_bs_m" "s1_fixpoint" "$RET"
  mputi "$_bs_m" "s2_gen1_bytes" "$_bs_s2g1_len"; mputs "$_bs_m" "s2_gen1_sha256" "$_bs_s2g1_sha"
  mputi "$_bs_m" "s2_gen2_bytes" "$_bs_s2g2_len"; mputs "$_bs_m" "s2_gen2_sha256" "$_bs_s2g2_sha"
  mputi "$_bs_m" "s2_gen3_bytes" "$_bs_s2g3_len"; mputs "$_bs_m" "s2_gen3_sha256" "$_bs_s2g3_sha"
  mk_bool "$_bs_s2fix"; mput "$_bs_m" "s2_fixpoint" "$RET"
  mk_bool "$_bs_fix"; mput "$_bs_m" "fixpoint" "$RET"
  mputs "$_bs_m" "smoke_out" "$_bs_smk_out"
  mk_bool "$_bs_ver"; mput "$_bs_m" "verified" "$RET"
  mputi "$_bs_m" "elapsed_ms" "$_bs_tot"
  RET=$_bs_m; return 0
}

cc_host_target_sh() {
  _cht_a=""
  if command -v uname >/dev/null 2>&1; then _cht_a=$(uname -m 2>/dev/null || true); fi
  if [ "$CAP_OS" = "linux" ] && [ "$_cht_a" = "x86_64" ]; then RET="linux-x86_64"
  elif [ "$CAP_OS" = "linux" ] && { [ "$_cht_a" = "aarch64" ] || [ "$_cht_a" = "arm64" ]; }; then RET="linux-arm64"
  elif [ "$CAP_OS" = "macos" ] && { [ "$_cht_a" = "arm64" ] || [ "$_cht_a" = "aarch64" ]; }; then RET="macos-arm64"
  elif [ "$CAP_OS" = "windows" ] && [ "$_cht_a" = "x86_64" ]; then RET="windows-x86_64"
  else RET="unknown"; fi
}

cc_file_has_include_sh() {
  _cfi_p=$1
  [ -n "$_cfi_p" ] && [ "$_cfi_p" != "-" ] || return 1
  cap_is_denied "fs-read" && return 1
  if [ -n "${SANDBOX_FS_ROOT:-}" ]; then
    if ! req_fsr "$_cfi_p" 1; then
      ERR=0; ERR_MSG=""; ERR_LINE=0; ERR_FILE=""; ERR_TRACE_N=0
      return 1
    fi
  fi
  [ -f "$_cfi_p" ] && [ -r "$_cfi_p" ] || return 1
  _cfi_bytes=0
  while IFS= read -r _cfi_ln || [ -n "$_cfi_ln" ]; do
    _cfi_bytes=$((_cfi_bytes + ${#_cfi_ln} + 1))
    case $_cfi_ln in
    *'#'*include*)
      _cfi_t=$_cfi_ln
      while :; do
        case $_cfi_t in ' '*|'	'*|"$CR"*) _cfi_t=${_cfi_t#?} ;; *) break ;; esac
      done
      case $_cfi_t in
      '#'*)
        _cfi_t=${_cfi_t#'#'}
        while :; do
          case $_cfi_t in ' '*|'	'*) _cfi_t=${_cfi_t#?} ;; *) break ;; esac
        done
        case $_cfi_t in include|include' '*|include'	'*|include'<'*|include'"'*) return 0 ;; esac
        ;;
      esac
      ;;
    esac
    [ "$_cfi_bytes" -ge 4096 ] && break
  done < "$_cfi_p"
  return 1
}

cc_wants_expert_sh() {
  # Sets RET: 0=Stage-0, 1=Expert C99/Stage-1 compile, 2=Expert diag (--no-c99), 3=Expert diag (c99), -1=C99 denied
  _cwe_s0=0; _cwe_s1=0; _cwe_diag=0; _cwe_exp=0; _cwe_tgt=0; _cwe_nopre=0; _cwe_stdin=0; _cwe_run=0
  _cwe_nin=0; _cwe_fin=""; _cwe_tnm=""
  while [ $# -gt 0 ]; do
    case $1 in
    --) break ;;
    -h|--help|-v|--version) RET=0; return 0 ;;
    --stage0) _cwe_s0=1; shift ;;
    # Only the embedded Stage-2 compiler has `--reactor` and `--long64`. The expert never sends them
    # to a host compiler, so they do not need the c-compiler capability.
    --stage1|--stage2|--reactor|--long64) _cwe_s1=1; shift ;;
    --run) _cwe_run=1; shift ;;
    --diagnose|--info) _cwe_diag=1; shift ;;
    --c99|--host|--ftlc|--no-ftlc|--cache=*|--cache-dir=*|--compiler=*|--fallback-lib=*|-c|-shared|-I?*|-L?*|-l?*)
      _cwe_exp=1; shift ;;
    --cache|--cache-dir|--compiler|--fallback-lib|-I|-L|-l)
      _cwe_exp=1; shift; [ $# -gt 0 ] && shift ;;
    --target|-target)
      _cwe_tgt=1; shift; _cwe_tnm=${1-}; [ $# -gt 0 ] && shift ;;
    --target=*) _cwe_tgt=1; _cwe_tnm=${1#--target=}; shift ;;
    --no-preamble|-nostdlib|-ffreestanding) _cwe_nopre=1; shift ;;
    -o|-D) shift; [ $# -gt 0 ] && shift ;;
    -) _cwe_stdin=1; _cwe_nin=$((_cwe_nin + 1)); shift ;;
    -*) shift ;;
    *)
      if [ "$_cwe_run" -eq 1 ] && [ "$_cwe_nin" -ge 1 ]; then break; fi
      [ -z "$_cwe_fin" ] && _cwe_fin=$1
      _cwe_nin=$((_cwe_nin + 1)); shift ;;
    esac
  done
  # Only Stage-2 has the `wasm32-wasi` target. Examine the last `--target`, because the expert uses
  # that one. A test of each `--target` lets a second one start a denied host compiler.
  [ "$_cwe_tnm" = "wasm32-wasi" ] && _cwe_s1=1
  if [ "$_cwe_s0" -eq 1 ]; then RET=0; return 0; fi
  if [ "$_cwe_s1" -eq 1 ]; then RET=1; return 0; fi
  if [ "$_cwe_diag" -eq 1 ]; then
    if cap_is_denied "c-compiler" || cap_is_denied "exec" || cap_is_denied "fs-read"; then
      RET=2; return 0
    fi
    RET=3; return 0
  fi
  if cap_is_denied "c-compiler"; then
    if [ "$_cwe_exp" -eq 1 ]; then RET=-1; return 0; fi
    RET=0; return 0
  fi
  if [ "$_cwe_exp" -eq 1 ]; then RET=1; return 0; fi
  if [ "$_cwe_tgt" -eq 1 ] || [ "$_cwe_nopre" -eq 1 ] || [ "$_cwe_stdin" -eq 1 ]; then RET=0; return 0; fi
  if [ "$_cwe_nin" -gt 1 ]; then RET=1; return 0; fi
  if [ "$_cwe_nin" -eq 1 ] && [ -n "$_cwe_fin" ] && cc_file_has_include_sh "$_cwe_fin"; then RET=1; return 0; fi
  RET=0; return 0
}

do_cli_cc_sh() {
  # do_cli_cc_sh <args...> — unified C99 Compiler Expert + zero-GCC Stage-0 C compiler CLI
  cc_wants_expert_sh "$@"
  _cce_mode=$RET
  if [ "$_cce_mode" -lt 0 ]; then
    rerr "capability denied: c-compiler"
    return 1
  fi
  if [ "$_cce_mode" -eq 1 ]; then
    req_cap "exec" || return 1
    req_cap "fs-read" || return 1
    req_cap "fs-write" || return 1
  fi
  if [ "$_cce_mode" -gt 0 ]; then
    _cce_src=$(emit_cc_expert)
    _cce_saved_args=$SHIMU_ARGS_LID
    mkl; SHIMU_ARGS_LID=$RET
    _cce_was_json=${SHIMU_JSON_OUT:-0}
    [ "$_cce_was_json" -eq 1 ] && { mks "--json"; lpush "$SHIMU_ARGS_LID" "$RET"; }
    [ "$_cce_mode" -eq 2 ] && { mks "--no-c99"; lpush "$SHIMU_ARGS_LID" "$RET"; }
    for _cce_a in "$@"; do
      mks "$_cce_a"
      lpush "$SHIMU_ARGS_LID" "$RET"
    done
    SHIMU_JSON_OUT=0; SHIMU_STDOUT_CAP=0; SHIMU_STDOUT_BUF=""
    env_new "$ROOT_ENV"; _cce_env=$RET
    eval_program_in "$_cce_src" "$_cce_env"
    SHIMU_ARGS_LID=$_cce_saved_args
    if [ "$ERR" -eq 0 ]; then return 0; fi
    if [ "$_cce_was_json" -eq 1 ]; then
      emit_json_result 0 "${ERR_MSG:-cc error}"
      ERR=0; ERR_MSG=""
    fi
    return 1
  fi
  _dc_out=""; _dc_in=""; _dc_tgt=""; _dc_pre=1; _dc_run=0
  mkm; _dc_defs=$RET
  mkl; _dc_rargs=$RET
  cc_host_target_sh; _dc_htgt=$RET
  while [ $# -gt 0 ]; do
    case $1 in
    -h|--help)
      printf '%s\n' \
        "shimu-cc $SHIMU_VERSION (runtime: sh; host: $_dc_htgt)" \
        "Usage: shimu-cc [options] <file.c | -> [-- run-args...]" \
        "  --diagnose          Run C99 compiler expert recon and print findings" \
        "  --info              Print JSON compiler expert report (host + ext + Stage-0)" \
        "  --c99 / --host      Force full C99 compiler expert path (auto for #include/-I/-L/-l)" \
        "  --ftlc / --no-ftlc  Force FTLC fast static compiler, or disable auto-FTLC fast path" \
        "  --stage0            Force built-in zero-GCC Stage-0 C0 compiler" \
        "  --stage1            Force embedded zero-GCC self-hosting Stage-1 C89 compiler + libc" \
        "  --stage2            Force embedded zero-GCC self-hosting Stage-2 C99-subset compiler (5 targets incl. wasm32)" \
        "  --reactor           Stage-2 wasm32: library module with zero imports (default: WASI Preview 1 command)" \
        "  --long64            Stage-2 wasm32: 64-bit long (default: 32-bit long, ILP32)" \
        "  --cache <name>      Content-hashed C99 build cache (prints binary path)" \
        "  --compiler <bin>    Explicit C99 compiler override" \
        "  -o <out>            Output executable path (default: a.out)" \
        "  -I/-L/-l/-D/-O/-std Standard C99 include, library, define, opt, and standard flags" \
        "  --target <target>   linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64 | wasm32 (built-in Stage-0 or Stage-2)" \
        "  --no-preamble       Stage-0: omit built-in zero-libc runtime (-nostdlib/-ffreestanding)" \
        "  --run               Compile and immediately execute on matching host" \
        "  -v, --version       Print compiler version and supported targets" \
        "  -h, --help          Show this help"
      return 0 ;;
    -v|--version)
      printf 'shimu-cc %s (runtime: sh; host: %s; targets: linux-x86_64, linux-arm64, macos-arm64, windows-x86_64, wasm32)\n' "$SHIMU_VERSION" "$_dc_htgt"
      return 0 ;;
    --stage0) shift ;;
    -o)
      shift; [ $# -eq 0 ] && { rerr "shimu-cc: -o requires an output path"; return 1; }
      _dc_out=$1; shift ;;
    -o?*) _dc_out=${1#-o}; shift ;;
    -D)
      shift; [ $# -eq 0 ] && { rerr "shimu-cc: -D requires NAME[=VAL]"; return 1; }
      _dc_sp=$1; shift
      case $_dc_sp in *=*) mputs "$_dc_defs" "${_dc_sp%%=*}" "${_dc_sp#*=}" ;; *) mputs "$_dc_defs" "$_dc_sp" "1" ;; esac ;;
    -D?*)
      _dc_sp=${1#-D}; shift
      case $_dc_sp in *=*) mputs "$_dc_defs" "${_dc_sp%%=*}" "${_dc_sp#*=}" ;; *) mputs "$_dc_defs" "$_dc_sp" "1" ;; esac ;;
    --target|-target)
      shift; [ $# -eq 0 ] && { rerr "shimu-cc: --target requires a target name"; return 1; }
      _dc_tgt=$1; shift ;;
    --target=*) _dc_tgt=${1#--target=}; shift ;;
    --no-preamble|-nostdlib|-ffreestanding) _dc_pre=0; shift ;;
    --run) _dc_run=1; shift ;;
    --)
      shift
      if [ -z "$_dc_in" ] && [ $# -gt 0 ]; then _dc_in=$1; shift; fi
      while [ $# -gt 0 ]; do lpushs "$_dc_rargs" "$1"; shift; done
      break ;;
    -)
      if [ -n "$_dc_in" ]; then rerr "shimu-cc: multiple input files not supported"; return 1; fi
      _dc_in="-"; shift ;;
    -O*|-g*|-W*|-f*|-m*|-s|-pipe|-static|-pie|-pthread|-std=*) shift ;;
    -*)
      rerr "shimu-cc: unsupported option '$1'"; return 1 ;;
    *)
      if [ -z "$_dc_in" ]; then _dc_in=$1; shift
      elif [ "$_dc_run" -eq 1 ]; then
        while [ $# -gt 0 ]; do lpushs "$_dc_rargs" "$1"; shift; done
        break
      else
        rerr "shimu-cc: multiple input files not supported"; return 1
      fi ;;
    esac
  done
  if [ -z "$_dc_in" ]; then rerr "shimu-cc: no input file"; return 1; fi
  if [ -z "$_dc_tgt" ]; then
    if [ "$_dc_htgt" = "unknown" ]; then _dc_tgt="linux-x86_64"; else _dc_tgt=$_dc_htgt; fi
  fi
  if [ -z "$_dc_out" ]; then
    if [ "$_dc_tgt" = "windows-x86_64" ]; then _dc_out="a.exe"
    elif [ "$_dc_tgt" = "wasm32" ]; then _dc_out="a.wasm"
    else _dc_out="a.out"; fi
  fi

  mkm; _dc_optm=$RET
  mputs "$_dc_optm" "target" "$_dc_tgt"
  mk_bool "$_dc_pre"; mput "$_dc_optm" "preamble" "$RET"
  eval "_dc_dn=\$VM_$_dc_defs"
  [ "$_dc_dn" -gt 0 ] && mput "$_dc_optm" "defines" "$_dc_defs"
  cc_parse_opts_sh "shimu-cc" "$_dc_optm" || return 1

  if [ "$_dc_in" = "-" ]; then
    read_stdin_all; _dc_src=$RET
  else
    req_cap "fs-read" || return 1
    req_fsr "$_dc_in" 1 || return 1
    if [ ! -r "$_dc_in" ] || [ -d "$_dc_in" ]; then rerr "shimu-cc: cannot read '$_dc_in'"; return 1; fi
    read_file_exact "$_dc_in"; _dc_src=$RET
  fi

  if [ "$_dc_run" -eq 1 ]; then
    llen _dc_rn "$_dc_rargs"
    [ "$_dc_rn" -gt 0 ] && mput "$_dc_optm" "args" "$_dc_rargs"
    mkl; _dc_al=$RET; lpushs "$_dc_al" "$_dc_src"; lpush "$_dc_al" "$_dc_optm"
    call_builtin_cc "cc/exec" "$_dc_al" "$ROOT_ENV" || return 1
    _dc_res=$RET
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      emit_json_result 1 "$_dc_res" || return 1
      return 0
    fi
    mget "$_dc_res" "out"; vget _dc_so "$RET"
    mget "$_dc_res" "err"; vget _dc_se "$RET"
    mget "$_dc_res" "code"; vget _dc_rc "$RET"
    [ -n "$_dc_so" ] && printf '%s' "$_dc_so"
    [ -n "$_dc_se" ] && printf '%s' "$_dc_se" >&2
    exit "$_dc_rc"
  fi

  req_cap "fs-write" || return 1
  req_fsr "$_dc_out" 1 || return 1
  _dc_tmp="${_dc_out}.tmp.$$"
  req_fsr "$_dc_tmp" 0 || return 1
  if [ -e "$_dc_tmp" ] || [ -L "$_dc_tmp" ]; then rerr "shimu-cc: temp file already exists"; return 1; fi
  case $_dc_tmp in -*) _dc_tc="./$_dc_tmp" ;; *) _dc_tc=$_dc_tmp ;; esac
  _dc_ch=$(s1_find_bin_sh chmod); _dc_mv=$(s1_find_bin_sh mv); _dc_rm=$(s1_find_bin_sh rm)
  if [ "$CC_OPT_TGT" = "linux-x86_64" ]; then
    if ! cc_compile_to_elf64_sh "$_dc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" "$_dc_tmp"; then
      [ -n "$_dc_rm" ] && "$_dc_rm" -f -- "$_dc_tmp" 2>/dev/null || true
      return 1
    fi
    _dc_blen=$RET
    if [ -z "$_dc_ch" ] || ! "$_dc_ch" 0755 "$_dc_tc" 2>/dev/null; then
      [ -n "$_dc_rm" ] && "$_dc_rm" -f -- "$_dc_tmp" 2>/dev/null || true
      rerr "shimu-cc: cannot write output file"; return 1
    fi
  else
    case $CC_OPT_TGT in
    linux-arm64)    cc_compile_arm64_sh "$_dc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 0 || return 1 ;;
    macos-arm64)    cc_compile_arm64_sh "$_dc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" 1 || return 1 ;;
    windows-x86_64) cc_compile_to_win64_pe_sh "$_dc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" || return 1 ;;
    wasm32)         cc_compile_to_wasm32_sh "$_dc_src" "$CC_OPT_PRE" "$CC_OPT_DEF" || return 1 ;;
    esac
    _dc_bin=$RET; llen _dc_blen "$_dc_bin"
    if ! gz_write_list_sh "$_dc_bin" "$_dc_blen" "$_dc_tmp" || [ -z "$_dc_ch" ] || ! "$_dc_ch" 0755 "$_dc_tc" 2>/dev/null; then
      [ -n "$_dc_rm" ] && "$_dc_rm" -f -- "$_dc_tmp" 2>/dev/null || true
      rerr "shimu-cc: cannot write output file"; return 1
    fi
  fi
  if [ -z "$_dc_mv" ] || ! "$_dc_mv" -f -- "$_dc_tmp" "$_dc_out" 2>/dev/null; then
    [ -n "$_dc_rm" ] && "$_dc_rm" -f -- "$_dc_tmp" 2>/dev/null || true
    rerr "shimu-cc: failed renaming output file"; return 1
  fi
  if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
    mkm; _dc_rm=$RET
    mput "$_dc_rm" "ok" "$V_TRUE"
    mputs "$_dc_rm" "path" "$_dc_out"
    mputs "$_dc_rm" "target" "$_dc_tgt"
    mputi "$_dc_rm" "bytes" "$_dc_blen"
    emit_json_result 1 "$_dc_rm" || return 1
  fi
  return 0
}
