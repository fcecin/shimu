/* @doc-c-module C99 Stage-0 C0 Compiler, Stage-2 WASM32 Bridge & Self-Bootstrap | Zero-dependency, zero-blob Stage-0 C0 compiler emitting Linux x86_64/arm64 ELF64, macOS arm64 Mach-O, Windows x86_64 PE32+, and WASM32 executables directly from plain-text codegen (cc/compile in core; cc/exec in exec+fs-write), the in-process Stage-2 C99-subset compiler for cc/compile with c99 true and target wasm32, and the Stage-0 -> Stage-1 -> Stage-2 bootstrap on a Linux x86_64 host (self/bootstrap in fs-write). */
/* ---- Batch D: Zero-Dependency Stage-0 C0 Compiler (5 targets) ------------ */

#define CC_MAX_SRC_BYTES  524288u
#define CC_MAX_PP_BYTES   1048576u
#define CC_MAX_MAC_STEPS  4096u
#define CC_MAX_ELF_BYTES  4194304u
#define CC_MAX_OBJ_BYTES  16777216ULL
#define CC_MAX_TOKENS     65536u
#define CC_MAX_DEPTH      48
#define CC_MAX_PP_DEPTH   32
#define CC_MAX_MAC_DEPTH  16
#define CC_LOAD_BASE      0x400000ULL
#define CC_HDR_TOTAL      176u

/* Compact integer type encoding (identical in C and sh):
   bits 0..7   : base kind (0=void, 1=i8, 2=u8, 3=i16, 4=u16, 5=i32, 6=u32, 7=i64, 8=u64, 16+sid=struct)
   bits 8..15  : pointer depth (0..15) of base type (or return type if CCT_FNPTR_BIT is set)
   bit  16     : CCT_FNPTR_BIT (bits 0..15 hold return type)
   bits 17..20 : pointer depth TO a function pointer (0=fnptr, 1=fnptr*, 2=fnptr**, ...) */
#define CCT_VOID      0
#define CCT_I8        1
#define CCT_U8        2
#define CCT_I16       3
#define CCT_U16       4
#define CCT_I32       5
#define CCT_U32       6
#define CCT_I64       7
#define CCT_U64       8
#define CCT_STR_BASE  16
#define CCT_FNPTR_BIT 65536
#define CCT_FPP_SHIFT 17
#define CCT_FPP_STEP  131072

static int cc_t_base(int t) { return t & 0xFF; }
static int cc_t_ptr(int t)  { return (t >> 8) & 0xFF; }
static int cc_t_mk(int base, int ptr) { return (base & 0xFF) | ((ptr & 0xFF) << 8); }
static int cc_t_has_fnptr(int t) { return (t & CCT_FNPTR_BIT) != 0; }
static int cc_t_fp_ptr(int t)    { return (t >> CCT_FPP_SHIFT) & 15; }
static int cc_t_is_fnptr(int t)  { return cc_t_has_fnptr(t) && cc_t_fp_ptr(t) == 0; }
static int cc_t_fnret(int t)     { return t & 0xFFFF; }
static int cc_t_is_ptr_like(int t)  { return cc_t_has_fnptr(t) || cc_t_ptr(t) > 0; }
static int cc_t_is_deref_ptr(int t) { return cc_t_has_fnptr(t) ? (cc_t_fp_ptr(t) > 0) : (cc_t_ptr(t) > 0); }
static int cc_t_ptr_inc(int t) {
  if (cc_t_has_fnptr(t)) return (cc_t_fp_ptr(t) < 15) ? (t + CCT_FPP_STEP) : t;
  return (cc_t_ptr(t) < 15) ? (t + 256) : t;
}
static int cc_t_ptr_dec(int t) {
  if (cc_t_has_fnptr(t)) return t - CCT_FPP_STEP;
  return cc_t_mk(cc_t_base(t), cc_t_ptr(t) - 1);
}
static int cc_mk_fnptr(int ret_type, int extra_p) {
  int rt;
  if (cc_t_has_fnptr(ret_type)) {
    int p = 1 + cc_t_fp_ptr(ret_type);
    if (p > 15) p = 15;
    rt = cc_t_mk(CCT_VOID, p);
  } else {
    rt = ret_type & 0xFFFF;
  }
  return rt | CCT_FNPTR_BIT | ((extra_p & 15) << CCT_FPP_SHIFT);
}
static int cc_t_is_struct_val(int t) { return !cc_t_has_fnptr(t) && cc_t_ptr(t) == 0 && cc_t_base(t) >= CCT_STR_BASE; }
static int cc_promote(int t) {
  if (cc_t_is_ptr_like(t) || cc_t_is_struct_val(t)) return t;
  switch (cc_t_base(t)) {
  case CCT_I8: case CCT_U8: case CCT_I16: case CCT_U16: case CCT_I32: return CCT_I32;
  case CCT_U32: return CCT_U32;
  case CCT_I64: return CCT_I64;
  case CCT_U64: return CCT_U64;
  default: return CCT_I32;
  }
}
static int cc_common_type(int lt, int rt) {
  lt = cc_promote(lt); rt = cc_promote(rt);
  if (cc_t_is_ptr_like(lt) || cc_t_is_ptr_like(rt)) return CCT_U64;
  int lb = cc_t_base(lt), rb = cc_t_base(rt);
  if (lb == CCT_U64 || rb == CCT_U64) return CCT_U64;
  if (lb == CCT_I64 || rb == CCT_I64) return CCT_I64;
  if (lb == CCT_U32 || rb == CCT_U32) return CCT_U32;
  return CCT_I32;
}

/* Built-in zero-libc Linux x86_64 C runtime preamble (100% plain-text C compiled by Stage-0 itself!) */
static const char CC_PREAMBLE_1[] =
"long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }\n"
"long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }\n"
"long syscall2(long n, long a, long b) { return _shimu_syscall(n, a, b, 0, 0, 0, 0); }\n"
"long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }\n"
"long syscall4(long n, long a, long b, long c, long d) { return _shimu_syscall(n, a, b, c, d, 0, 0); }\n"
"long syscall5(long n, long a, long b, long c, long d, long e) { return _shimu_syscall(n, a, b, c, d, e, 0); }\n"
"long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }\n"
"void exit(int c) { _shimu_syscall(60, c, 0, 0, 0, 0, 0); }\n"
"long read(int fd, void *buf, long n) { return _shimu_syscall(0, fd, (long)buf, n, 0, 0, 0); }\n"
"long write(int fd, void *buf, long n) { return _shimu_syscall(1, fd, (long)buf, n, 0, 0, 0); }\n"
"int open(char *p, int f, int m) { return (int)_shimu_syscall(2, (long)p, f, m, 0, 0, 0); }\n"
"int close(int fd) { return (int)_shimu_syscall(3, fd, 0, 0, 0, 0, 0); }\n"
"long lseek(int fd, long o, int w) { return _shimu_syscall(8, fd, o, w, 0, 0, 0); }\n"
"long brk(void *p) { return _shimu_syscall(12, (long)p, 0, 0, 0, 0, 0); }\n"
"void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(9, (long)a, l, pr, fl, fd, o); }\n"
"int munmap(void *a, long l) { return (int)_shimu_syscall(11, (long)a, l, 0, 0, 0, 0); }\n"
"int fork(void) { return (int)_shimu_syscall(57, 0, 0, 0, 0, 0, 0); }\n"
"int execve(char *p, char **av, char **ev) { return (int)_shimu_syscall(59, (long)p, (long)av, (long)ev, 0, 0, 0); }\n"
"int wait4(int pid, int *st, int opt, void *ru) { return (int)_shimu_syscall(61, pid, (long)st, opt, (long)ru, 0, 0); }\n"
"long strlen(char *s) { long n = 0; while (s[n]) n++; return n; }\n"
"int strcmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }\n"
"int strncmp(char *a, char *b, long n) { while (n > 0 && *a && *a == *b) { a++; b++; n--; } if (n <= 0) return 0; return (unsigned char)*a - (unsigned char)*b; }\n"
"char *strcpy(char *d, char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }\n"
"void *memcpy(void *d, void *s, long n) { char *a = (char *)d; char *b = (char *)s; long i = 0; while (i < n) { a[i] = b[i]; i++; } return d; }\n"
"void *memset(void *d, int c, long n) { char *a = (char *)d; long i = 0; while (i < n) { a[i] = (char)c; i++; } return d; }\n"
"int memcmp(void *a, void *b, long n) { unsigned char *p = (unsigned char *)a; unsigned char *q = (unsigned char *)b; long i = 0; while (i < n) { if (p[i] != q[i]) return p[i] - q[i]; i++; } return 0; }\n";

static const char CC_PREAMBLE_2[] =
"long _cc_brk_cur;\n"
"void *malloc(long n) {\n"
"  if (n <= 0) n = 1;\n"
"  if (n > 1073741824) return 0;\n"
"  long tot = ((n + 15) & -16) + 16;\n"
"  if (!_cc_brk_cur) _cc_brk_cur = _shimu_syscall(12, 0, 0, 0, 0, 0, 0);\n"
"  unsigned long base = ((unsigned long)_cc_brk_cur + 15UL) & (unsigned long)-16L;\n"
"  unsigned long end = base + (unsigned long)tot;\n"
"  if (end < base) return 0;\n"
"  unsigned long got = (unsigned long)_shimu_syscall(12, (long)end, 0, 0, 0, 0, 0);\n"
"  if (got < end) return 0;\n"
"  _cc_brk_cur = (long)end;\n"
"  *((long *)base) = n;\n"
"  return (void *)(base + 16UL);\n"
"}\n"
"void *calloc(long cnt, long sz) { if (cnt < 0 || sz < 0) return 0; if (cnt > 0 && sz > 1073741824 / cnt) return 0; long n = cnt * sz; void *p = malloc(n); if (p) memset(p, 0, n); return p; }\n"
"void *realloc(void *p, long n) {\n"
"  if (!p) return malloc(n);\n"
"  long old = *(((long *)p) - 2);\n"
"  if (n <= old) return p;\n"
"  void *q = malloc(n);\n"
"  if (!q) return 0;\n"
"  memcpy(q, p, old);\n"
"  return q;\n"
"}\n"
"void free(void *p) { (void)p; }\n"
"int putchar(int c) { char b = (char)c; return (int)write(1, &b, 1); }\n"
"int puts(char *s) { write(1, s, strlen(s)); putchar(10); return 0; }\n"
"long atoi(char *s) {\n"
"  long neg = 0; long v = 0;\n"
"  while (*s == 32 || *s == 9 || *s == 10 || *s == 13) s++;\n"
"  if (*s == 45) { neg = 1; s++; } else if (*s == 43) s++;\n"
"  while (*s >= 48 && *s <= 57) { v = v * 10 + (*s - 48); s++; }\n"
"  return neg ? -v : v;\n"
"}\n"
"int _cc_putu_w(unsigned long v, unsigned long base, char *digs, int neg, int w, int left, int zpad) {\n"
"  char buf[32]; int n = 0;\n"
"  if (v == 0) { buf[n++] = 48; }\n"
"  else { while (v > 0) { buf[n++] = digs[v % base]; v = v / base; } }\n"
"  int tot = n + (neg ? 1 : 0);\n"
"  int pad = w > tot ? w - tot : 0;\n"
"  if (!left && !zpad) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  if (neg) putchar(45);\n"
"  if (!left && zpad) { int k = 0; while (k < pad) { putchar(48); k++; } }\n"
"  int i = n - 1; while (i >= 0) { putchar(buf[i]); i--; }\n"
"  if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  return tot + pad;\n"
"}\n"
"int printf(char *fmt, ...) {\n"
"  long *ap = ((long *)&fmt) + 1;\n"
"  int out = 0;\n"
"  while (*fmt) {\n"
"    if (*fmt != 37) { putchar(*fmt); out++; fmt++; continue; }\n"
"    fmt++;\n"
"    int left = 0; int zpad = 0; int w = 0;\n"
"    while (*fmt == 45 || *fmt == 43 || *fmt == 32 || *fmt == 35 || *fmt == 48) {\n"
"      if (*fmt == 45) left = 1;\n"
"      else if (*fmt == 48) zpad = 1;\n"
"      fmt++;\n"
"    }\n"
"    while (*fmt >= 48 && *fmt <= 57) { w = w * 10 + (*fmt - 48); fmt++; }\n"
"    if (*fmt == 46) { fmt++; while (*fmt >= 48 && *fmt <= 57) fmt++; }\n"
"    int is_l = 0;\n"
"    while (*fmt == 108) { is_l = 1; fmt++; }\n"
"    if (*fmt == 0) break;\n"
"    if (*fmt == 37) { putchar(37); out++; }\n"
"    else if (*fmt == 99) { putchar((int)*ap++); out++; }\n"
"    else if (*fmt == 115) {\n"
"      char *s = (char *)*ap++; if (!s) s = \"(null)\";\n"
"      long l = strlen(s); int pad = w > (int)l ? w - (int)l : 0;\n"
"      if (!left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      write(1, s, l);\n"
"      if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      out = out + (int)l + pad;\n"
"    } else if (*fmt == 100 || *fmt == 105) {\n"
"      long v = is_l ? *ap++ : (long)((int)*ap++);\n"
"      unsigned long uv = v < 0 ? (unsigned long)(0 - v) : (unsigned long)v;\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", v < 0 ? 1 : 0, w, left, zpad);\n"
"    } else if (*fmt == 117) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", 0, w, left, zpad);\n"
"    } else if (*fmt == 120 || *fmt == 88) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 16, *fmt == 88 ? \"0123456789ABCDEF\" : \"0123456789abcdef\", 0, w, left, zpad);\n"
"    } else if (*fmt == 112) {\n"
"      unsigned long uv = (unsigned long)*ap++;\n"
"      write(1, \"0x\", 2); out = out + 2 + _cc_putu_w(uv, 16, \"0123456789abcdef\", 0, 0, 0, 0);\n"
"    } else { putchar(37); putchar(*fmt); out = out + 2; }\n"
"    fmt++;\n"
"  }\n"
"  return out;\n"
"}\n";

/* Built-in zero-libc Windows x86_64 C runtime preamble (calls kernel32.dll via _shimu_win64 IAT bridge) */
static const char CC_WIN64_PREAMBLE_1[] =
"void exit(int c) { _shimu_win64(0, c, 0, 0, 0, 0, 0, 0); }\n"
"long read(int fd, void *buf, long n) {\n"
"  long h = fd == 0 ? _shimu_win64(1, -10, 0, 0, 0, 0, 0, 0) : (long)fd;\n"
"  int got = 0;\n"
"  if (!_shimu_win64(3, h, (long)buf, n, (long)&got, 0, 0, 0)) return -1;\n"
"  return (long)got;\n"
"}\n"
"long write(int fd, void *buf, long n) {\n"
"  long h = fd == 1 ? _shimu_win64(1, -11, 0, 0, 0, 0, 0, 0)\n"
"         : (fd == 2 ? _shimu_win64(1, -12, 0, 0, 0, 0, 0, 0) : (long)fd);\n"
"  int wr = 0;\n"
"  if (!_shimu_win64(2, h, (long)buf, n, (long)&wr, 0, 0, 0)) return -1;\n"
"  return (long)wr;\n"
"}\n"
"int close(int fd) { return _shimu_win64(5, (long)fd, 0, 0, 0, 0, 0, 0) ? 0 : -1; }\n"
"long strlen(char *s) { long n = 0; while (s[n]) n++; return n; }\n"
"int strcmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }\n"
"int strncmp(char *a, char *b, long n) { while (n > 0 && *a && *a == *b) { a++; b++; n--; } if (n <= 0) return 0; return (unsigned char)*a - (unsigned char)*b; }\n"
"char *strcpy(char *d, char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }\n"
"void *memcpy(void *d, void *s, long n) { char *a = (char *)d; char *b = (char *)s; long i = 0; while (i < n) { a[i] = b[i]; i++; } return d; }\n"
"void *memset(void *d, int c, long n) { char *a = (char *)d; long i = 0; while (i < n) { a[i] = (char)c; i++; } return d; }\n"
"int memcmp(void *a, void *b, long n) { unsigned char *p = (unsigned char *)a; unsigned char *q = (unsigned char *)b; long i = 0; while (i < n) { if (p[i] != q[i]) return p[i] - q[i]; i++; } return 0; }\n"
"void *malloc(long n) {\n"
"  if (n <= 0) n = 1;\n"
"  if (n > 1073741824) return 0;\n"
"  long tot = ((n + 15) & -16) + 16;\n"
"  unsigned long base = (unsigned long)_shimu_win64(6, 0, tot, 12288, 4, 0, 0, 0);\n"
"  if (!base) return 0;\n"
"  *((long *)base) = n;\n"
"  return (void *)(base + 16UL);\n"
"}\n"
"void *calloc(long cnt, long sz) { if (cnt < 0 || sz < 0) return 0; if (cnt > 0 && sz > 1073741824 / cnt) return 0; long n = cnt * sz; void *p = malloc(n); if (p) memset(p, 0, n); return p; }\n"
"void *realloc(void *p, long n) {\n"
"  if (!p) return malloc(n);\n"
"  long old = *(((long *)p) - 2);\n"
"  if (n <= old) return p;\n"
"  void *q = malloc(n);\n"
"  if (!q) return 0;\n"
"  memcpy(q, p, old);\n"
"  return q;\n"
"}\n"
"void free(void *p) { (void)p; }\n";

static const char CC_WIN64_PREAMBLE_2[] =
"int putchar(int c) { char b = (char)c; return (int)write(1, &b, 1); }\n"
"int puts(char *s) { write(1, s, strlen(s)); putchar(10); return 0; }\n"
"long atoi(char *s) {\n"
"  long neg = 0; long v = 0;\n"
"  while (*s == 32 || *s == 9 || *s == 10 || *s == 13) s++;\n"
"  if (*s == 45) { neg = 1; s++; } else if (*s == 43) s++;\n"
"  while (*s >= 48 && *s <= 57) { v = v * 10 + (*s - 48); s++; }\n"
"  return neg ? -v : v;\n"
"}\n"
"int _cc_putu_w(unsigned long v, unsigned long base, char *digs, int neg, int w, int left, int zpad) {\n"
"  char buf[32]; int n = 0;\n"
"  if (v == 0) { buf[n++] = 48; }\n"
"  else { while (v > 0) { buf[n++] = digs[v % base]; v = v / base; } }\n"
"  int tot = n + (neg ? 1 : 0);\n"
"  int pad = w > tot ? w - tot : 0;\n"
"  if (!left && !zpad) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  if (neg) putchar(45);\n"
"  if (!left && zpad) { int k = 0; while (k < pad) { putchar(48); k++; } }\n"
"  int i = n - 1; while (i >= 0) { putchar(buf[i]); i--; }\n"
"  if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  return tot + pad;\n"
"}\n"
"int printf(char *fmt, ...) {\n"
"  long *ap = ((long *)&fmt) + 1;\n"
"  int out = 0;\n"
"  while (*fmt) {\n"
"    if (*fmt != 37) { putchar(*fmt); out++; fmt++; continue; }\n"
"    fmt++;\n"
"    int left = 0; int zpad = 0; int w = 0;\n"
"    while (*fmt == 45 || *fmt == 43 || *fmt == 32 || *fmt == 35 || *fmt == 48) {\n"
"      if (*fmt == 45) left = 1;\n"
"      else if (*fmt == 48) zpad = 1;\n"
"      fmt++;\n"
"    }\n"
"    while (*fmt >= 48 && *fmt <= 57) { w = w * 10 + (*fmt - 48); fmt++; }\n"
"    if (*fmt == 46) { fmt++; while (*fmt >= 48 && *fmt <= 57) fmt++; }\n"
"    int is_l = 0;\n"
"    while (*fmt == 108) { is_l = 1; fmt++; }\n"
"    if (*fmt == 0) break;\n"
"    if (*fmt == 37) { putchar(37); out++; }\n"
"    else if (*fmt == 99) { putchar((int)*ap++); out++; }\n"
"    else if (*fmt == 115) {\n"
"      char *s = (char *)*ap++; if (!s) s = \"(null)\";\n"
"      long l = strlen(s); int pad = w > (int)l ? w - (int)l : 0;\n"
"      if (!left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      write(1, s, l);\n"
"      if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      out = out + (int)l + pad;\n"
"    } else if (*fmt == 100 || *fmt == 105) {\n"
"      long v = is_l ? *ap++ : (long)((int)*ap++);\n"
"      unsigned long uv = v < 0 ? (unsigned long)(0 - v) : (unsigned long)v;\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", v < 0 ? 1 : 0, w, left, zpad);\n"
"    } else if (*fmt == 117) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", 0, w, left, zpad);\n"
"    } else if (*fmt == 120 || *fmt == 88) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 16, *fmt == 88 ? \"0123456789ABCDEF\" : \"0123456789abcdef\", 0, w, left, zpad);\n"
"    } else if (*fmt == 112) {\n"
"      unsigned long uv = (unsigned long)*ap++;\n"
"      write(1, \"0x\", 2); out = out + 2 + _cc_putu_w(uv, 16, \"0123456789abcdef\", 0, 0, 0, 0);\n"
"    } else { putchar(37); putchar(*fmt); out = out + 2; }\n"
"    fmt++;\n"
"  }\n"
"  return out;\n"
"}\n";

/* ---- Token Kinds --------------------------------------------------------- */
enum {
  TK_EOF = 0, TK_ID, TK_NUM, TK_STR,
  /* Keywords */
  TK_VOID, TK_CHAR, TK_SHORT, TK_INT, TK_LONG, TK_UNSIGNED, TK_SIGNED,
  TK_STRUCT, TK_ENUM, TK_TYPEDEF, TK_SIZEOF,
  TK_IF, TK_ELSE, TK_WHILE, TK_DO, TK_FOR, TK_SWITCH, TK_CASE, TK_DEFAULT,
  TK_BREAK, TK_CONTINUE, TK_RETURN,
  TK_CONST, TK_STATIC, TK_EXTERN, TK_VOLATILE, TK_INLINE,
  /* Punctuation & Operators */
  TK_LPAREN, TK_RPAREN, TK_LBRACE, TK_RBRACE, TK_LBRACK, TK_RBRACK,
  TK_SEMI, TK_COMMA, TK_DOT, TK_ARROW, TK_ELLIPSIS, TK_QMARK, TK_COLON,
  TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PCT,
  TK_AMP, TK_PIPE, TK_CARET, TK_TILDE, TK_BANG,
  TK_INC, TK_DEC, TK_SHL, TK_SHR,
  TK_EQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE,
  TK_LAND, TK_LOR,
  TK_ASSIGN, TK_ADDEQ, TK_SUBEQ, TK_MULEQ, TK_DIVEQ, TK_MODEQ,
  TK_ANDEQ, TK_OREQ, TK_XOREQ, TK_SHLEQ, TK_SHREQ
};

typedef struct {
  int kind;
  char *s;
  uz slen;
  i64 num;
  int num_type;
  int line;
} CcTok;

typedef struct {
  char *name;
  int type;
  int off;
  int arr_len; /* >0 if fixed array */
} CcField;

typedef struct {
  char *name;
  CcField *fields;
  int nfields;
  int cap;
  int size;
  int align;
  int defined;
} CcStruct;

typedef struct {
  char *name;
  int type;
} CcTypedef;

typedef struct {
  char *name;
  i64 val;
} CcEnumConst;

typedef struct {
  char *name;
  int type;
  int arr_len;  /* >0 if array */
  int is_data;  /* 1=.data, 0=.bss */
  uz off;       /* byte offset in .data or .bss */
} CcGlobal;

typedef struct {
  char *name;
  int ret_type;
  int defined;
  uz text_off;
  int nparams;   /* -1 = unknown/unprototyped, >=0 = declared param count */
  int is_vararg; /* 1 if '...' present */
} CcFunc;

typedef struct {
  char *name;
  int type;
  int arr_len;
  int rbp_off; /* negative for local, positive (+16,+24,...) for param */
  int scope;
} CcLocal;

enum {
  FIX_CALL = 1,       /* rel32 in text -> func id */
  FIX_FUNC_ABS64 = 2, /* abs64 in text -> func id */
  FIX_RO_ABS64 = 3,   /* abs64 in text -> rodata off */
  FIX_DA_ABS64 = 4,   /* abs64 in text -> data off */
  FIX_BSS_ABS64 = 5,  /* abs64 in text -> bss off */
  FIX_DATA_RO64 = 6,  /* abs64 in data -> rodata off */
  FIX_WIN_IAT = 7     /* abs64 in text -> PE32+ IAT base VA */
};

typedef struct {
  int kind;
  uz off;
  uz target; /* func idx or section byte offset */
} CcFixup;

typedef struct {
  char *name;
  char *val;
} CcMacro;

typedef struct {
  CcTok *toks;
  uz ntoks, tcap, tpos;
  u8 *text; uz text_len, text_cap;
  u8 *ro;   uz ro_len, ro_cap;
  u8 *data; uz data_len, data_cap;
  uz bss_len;
  CcStruct *structs; int nstructs, scap;
  CcTypedef *tdefs;  int ntdefs, tdcap;
  CcEnumConst *enums; int nenums, ecap;
  CcGlobal *globs;   int nglobs, gcap;
  CcFunc *funcs;     int nfuncs, fcap;
  CcLocal *locs;     int nlocs, lcap;
  CcFixup *fixs;     int nfixs, fxcap;
  int cur_ret_type;
  int cur_scope;
  int cur_frame;
  int depth;
  int pre_lines;
  /* Zero-backtracking lvalue & array-sizeof tracking */
  int lv_kind;     /* 0=none, 1=assignable lvalue, 2=array designator */
  int lv_t;        /* lvalue pointee type */
  uz  lv_tx;       /* text_len immediately before trailing load */
  uz  lv_end;      /* text_len immediately after trailing load (or addr) */
  int lv_arr_sz;   /* >0 byte size of array/string before decay */
  /* Loop/switch break & continue patch stacks */
  uz *brk_offs; int brk_n, brk_cap;
  int brk_base[64]; int brk_sp;
  uz *cnt_offs; int cnt_n, cnt_cap;
  int cnt_base[64]; int cnt_sp;
  int err;
} CcCtx;

static void cc_free_ctx(CcCtx *c) {
  for (uz i = 0; i < c->ntoks; i++) free(c->toks[i].s);
  free(c->toks);
  free(c->text); free(c->ro); free(c->data);
  for (int i = 0; i < c->nstructs; i++) {
    free(c->structs[i].name);
    for (int j = 0; j < c->structs[i].nfields; j++) free(c->structs[i].fields[j].name);
    free(c->structs[i].fields);
  }
  free(c->structs);
  for (int i = 0; i < c->ntdefs; i++) free(c->tdefs[i].name);
  free(c->tdefs);
  for (int i = 0; i < c->nenums; i++) free(c->enums[i].name);
  free(c->enums);
  for (int i = 0; i < c->nglobs; i++) free(c->globs[i].name);
  free(c->globs);
  for (int i = 0; i < c->nfuncs; i++) free(c->funcs[i].name);
  free(c->funcs);
  for (int i = 0; i < c->nlocs; i++) free(c->locs[i].name);
  free(c->locs);
  free(c->fixs);
  free(c->brk_offs);
  free(c->cnt_offs);
}

static void cc_err(CcCtx *c, int line, const char *fmt, ...) {
  if (c->err) return;
  c->err = 1;
  char body[384];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  if (line > 0) {
    int dline = (c->pre_lines > 0 && line > c->pre_lines) ? (line - c->pre_lines) : line;
    rerr("cc/compile: line %d: %s", dline, body);
  } else rerr("cc/compile: %s", body);
}

/* ---- Byte Emission Helpers (100% Plain-Text Readable x86_64) ------------- */
static void cc_b_push(CcCtx *c, u8 **buf, uz *len, uz *cap, u8 b) {
  if (c->err) return;
  if (*len >= CC_MAX_ELF_BYTES) { cc_err(c, 0, "output exceeds 4 MiB limit"); return; }
  if (*len >= *cap) { *cap = *cap ? *cap * 2 : 512; *buf = (u8 *)xrealloc(*buf, *cap); }
  (*buf)[(*len)++] = b;
}
static void cc_tx1(CcCtx *c, u8 b) { cc_b_push(c, &c->text, &c->text_len, &c->text_cap, b); }
static void cc_tx2(CcCtx *c, u8 a, u8 b) { cc_tx1(c, a); cc_tx1(c, b); }
static void cc_tx3(CcCtx *c, u8 a, u8 b, u8 d) { cc_tx1(c, a); cc_tx1(c, b); cc_tx1(c, d); }
static void cc_tx4(CcCtx *c, u8 a, u8 b, u8 d, u8 e) { cc_tx1(c, a); cc_tx1(c, b); cc_tx1(c, d); cc_tx1(c, e); }
static void cc_tx32(CcCtx *c, u32 v) {
  cc_tx1(c, (u8)(v & 0xFFu)); cc_tx1(c, (u8)((v >> 8) & 0xFFu));
  cc_tx1(c, (u8)((v >> 16) & 0xFFu)); cc_tx1(c, (u8)((v >> 24) & 0xFFu));
}
static void cc_tx64(CcCtx *c, u64 v) {
  cc_tx32(c, (u32)(v & 0xFFFFFFFFULL));
  cc_tx32(c, (u32)((v >> 32) & 0xFFFFFFFFULL));
}
static void cc_patch32(u8 *buf, uz off, u32 v) {
  buf[off] = (u8)(v & 0xFFu); buf[off + 1] = (u8)((v >> 8) & 0xFFu);
  buf[off + 2] = (u8)((v >> 16) & 0xFFu); buf[off + 3] = (u8)((v >> 24) & 0xFFu);
}
static void cc_patch64(u8 *buf, uz off, u64 v) {
  cc_patch32(buf, off, (u32)(v & 0xFFFFFFFFULL));
  cc_patch32(buf, off + 4, (u32)((v >> 32) & 0xFFFFFFFFULL));
}
static void cc_add_fix(CcCtx *c, int kind, uz off, uz target) {
  if (c->err) return;
  if (c->nfixs >= c->fxcap) {
    c->fxcap = c->fxcap ? c->fxcap * 2 : 64;
    c->fixs = (CcFixup *)xrealloc(c->fixs, (uz)c->fxcap * sizeof(CcFixup));
  }
  c->fixs[c->nfixs].kind = kind;
  c->fixs[c->nfixs].off = off;
  c->fixs[c->nfixs].target = target;
  c->nfixs++;
}
static uz cc_ro_add(CcCtx *c, const char *s, uz slen) {
  uz off = c->ro_len;
  for (uz i = 0; i < slen; i++) cc_b_push(c, &c->ro, &c->ro_len, &c->ro_cap, (u8)s[i]);
  cc_b_push(c, &c->ro, &c->ro_len, &c->ro_cap, 0u);
  return off;
}
static void cc_da_align(CcCtx *c, uz al) {
  while (al > 1 && (c->data_len % al) != 0) cc_b_push(c, &c->data, &c->data_len, &c->data_cap, 0u);
}
static void cc_da_put(CcCtx *c, u64 v, int sz) {
  if (c->err) return;
  if ((u64)sz > (u64)(CC_MAX_ELF_BYTES - 4096u) || (u64)c->data_len + (u64)sz > (u64)(CC_MAX_ELF_BYTES - 4096u)) {
    cc_err(c, 0, "output ELF exceeds 4 MiB limit"); return;
  }
  for (int i = 0; i < sz && !c->err; i++) {
    u8 b = (i < 8) ? (u8)((v >> (i * 8)) & 0xFFu) : 0u;
    cc_b_push(c, &c->data, &c->data_len, &c->data_cap, b);
  }
}

/* ---- Named x86_64 Instruction Emitters ----------------------------------- */
static void cc_emit_mov_rax_i64(CcCtx *c, i64 v) { cc_tx2(c, 0x48, 0xB8); cc_tx64(c, (u64)v); }
static void cc_emit_push_rax(CcCtx *c) { cc_tx1(c, 0x50); }
static void cc_emit_pop_rcx(CcCtx *c)  { cc_tx1(c, 0x59); }
static void cc_emit_pop_rax(CcCtx *c)  { cc_tx1(c, 0x58); }
static void cc_emit_mov_rcx_rax(CcCtx *c) { cc_tx3(c, 0x48, 0x89, 0xC1); }
static void cc_emit_add_rsp(CcCtx *c, u32 n) { if (n) { cc_tx3(c, 0x48, 0x81, 0xC4); cc_tx32(c, n); } }
static void cc_emit_lea_rbp(CcCtx *c, int disp) { cc_tx3(c, 0x48, 0x8D, 0x85); cc_tx32(c, (u32)(int32_t)disp); }
static uz cc_emit_jmp(CcCtx *c) { cc_tx1(c, 0xE9); uz o = c->text_len; cc_tx32(c, 0); return o; }
static uz cc_emit_jz(CcCtx *c)  { cc_tx3(c, 0x48, 0x85, 0xC0); cc_tx2(c, 0x0F, 0x84); uz o = c->text_len; cc_tx32(c, 0); return o; }
static uz cc_emit_jnz(CcCtx *c) { cc_tx3(c, 0x48, 0x85, 0xC0); cc_tx2(c, 0x0F, 0x85); uz o = c->text_len; cc_tx32(c, 0); return o; }
static void cc_patch_rel32(CcCtx *c, uz patch_off, uz target_off) {
  if (!c->err && patch_off + 4 <= c->text_len)
    cc_patch32(c->text, patch_off, (u32)(int32_t)((i64)target_off - (i64)(patch_off + 4)));
}

static int cc_type_size(CcCtx *c, int t) {
  if (cc_t_is_ptr_like(t)) return 8;
  int b = cc_t_base(t);
  switch (b) {
  case CCT_VOID: return 0;
  case CCT_I8: case CCT_U8: return 1;
  case CCT_I16: case CCT_U16: return 2;
  case CCT_I32: case CCT_U32: return 4;
  case CCT_I64: case CCT_U64: return 8;
  default: {
    int sid = b - CCT_STR_BASE;
    if (sid >= 0 && sid < c->nstructs) return c->structs[sid].size;
    return 8;
  }
  }
}
static int cc_type_align(CcCtx *c, int t) {
  if (cc_t_is_ptr_like(t)) return 8;
  int b = cc_t_base(t);
  switch (b) {
  case CCT_VOID: case CCT_I8: case CCT_U8: return 1;
  case CCT_I16: case CCT_U16: return 2;
  case CCT_I32: case CCT_U32: return 4;
  case CCT_I64: case CCT_U64: return 8;
  default: {
    int sid = b - CCT_STR_BASE;
    if (sid >= 0 && sid < c->nstructs && c->structs[sid].align > 0) return c->structs[sid].align;
    return 8;
  }
  }
}

static void cc_emit_load(CcCtx *c, int t) {
  if (cc_t_is_struct_val(t)) return; /* struct value evaluates to its address */
  if (cc_t_is_ptr_like(t)) { cc_tx3(c, 0x48, 0x8B, 0x00); return; }
  switch (cc_t_base(t)) {
  case CCT_I8:  cc_tx4(c, 0x48, 0x0F, 0xBE, 0x00); break;
  case CCT_U8:  cc_tx3(c, 0x0F, 0xB6, 0x00); break;
  case CCT_I16: cc_tx4(c, 0x48, 0x0F, 0xBF, 0x00); break;
  case CCT_U16: cc_tx3(c, 0x0F, 0xB7, 0x00); break;
  case CCT_I32: cc_tx3(c, 0x48, 0x63, 0x00); break;
  case CCT_U32: cc_tx2(c, 0x8B, 0x00); break;
  default:      cc_tx3(c, 0x48, 0x8B, 0x00); break;
  }
}

/* Store rax into [rcx] (for struct, copies sizeof(t) bytes from [rax] to [rcx] and leaves rcx in rax) */
static void cc_emit_store(CcCtx *c, int t) {
  if (cc_t_is_struct_val(t)) {
    int sz = cc_type_size(c, t);
    cc_tx1(c, 0x51);             /* push rcx (dst) */
    cc_tx3(c, 0x48, 0x89, 0xCF); /* mov rdi, rcx */
    cc_tx3(c, 0x48, 0x89, 0xC6); /* mov rsi, rax */
    cc_tx1(c, 0xB9); cc_tx32(c, (u32)sz); /* mov ecx, sz */
    cc_tx1(c, 0xFC);             /* cld */
    cc_tx2(c, 0xF3, 0xA4);       /* rep movsb */
    cc_tx1(c, 0x58);             /* pop rax */
    return;
  }
  int sz = cc_type_size(c, t);
  if (sz == 1)      cc_tx2(c, 0x88, 0x01);
  else if (sz == 2) cc_tx3(c, 0x66, 0x89, 0x01);
  else if (sz == 4) cc_tx2(c, 0x89, 0x01);
  else              cc_tx3(c, 0x48, 0x89, 0x01);
}

static void cc_emit_cast(CcCtx *c, int dst_t) {
  if (cc_t_is_ptr_like(dst_t) || cc_t_is_struct_val(dst_t)) return;
  switch (cc_t_base(dst_t)) {
  case CCT_I8:  cc_tx4(c, 0x48, 0x0F, 0xBE, 0xC0); break;
  case CCT_U8:  cc_tx3(c, 0x0F, 0xB6, 0xC0); break;
  case CCT_I16: cc_tx4(c, 0x48, 0x0F, 0xBF, 0xC0); break;
  case CCT_U16: cc_tx3(c, 0x0F, 0xB7, 0xC0); break;
  case CCT_I32: cc_tx3(c, 0x48, 0x63, 0xC0); break;
  case CCT_U32: cc_tx2(c, 0x89, 0xC0); break;
  default: break;
  }
}

/* ---- Preprocessor (comments + #define/#undef/#ifdef/#ifndef/#else/#endif) - */
static int cc_id_start(char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}
static int cc_id_ch(char ch) {
  return cc_id_start(ch) || (ch >= '0' && ch <= '9');
}

static int cc_mac_find(CcMacro *ms, int nm, cstr name, uz len) {
  for (int i = 0; i < nm; i++) {
    if (strlen(ms[i].name) == len && memcmp(ms[i].name, name, len) == 0) return i;
  }
  return -1;
}
static void cc_mac_set(CcMacro **ms, int *nm, int *cap, cstr name, cstr val) {
  int idx = cc_mac_find(*ms, *nm, name, strlen(name));
  if (idx >= 0) { free((*ms)[idx].val); (*ms)[idx].val = xstrdup(val); return; }
  if (*nm >= *cap) { *cap = *cap ? *cap * 2 : 32; *ms = (CcMacro *)xrealloc(*ms, (uz)(*cap) * sizeof(CcMacro)); }
  (*ms)[*nm].name = xstrdup(name);
  (*ms)[*nm].val = xstrdup(val);
  (*nm)++;
}
static void cc_mac_del(CcMacro *ms, int *nm, cstr name) {
  int idx = cc_mac_find(ms, *nm, name, strlen(name));
  if (idx < 0) return;
  free(ms[idx].name); free(ms[idx].val);
  ms[idx] = ms[*nm - 1];
  (*nm)--;
}

static void cc_pp_expand_line(StrBuf *out, cstr s, uz len, CcMacro *ms, int nm, int depth, uz *mac_steps) {
  if (out->len > CC_MAX_PP_BYTES || *mac_steps > CC_MAX_MAC_STEPS) return;
  if (depth >= CC_MAX_MAC_DEPTH) { sb_n(out, s, len); return; }
  uz i = 0;
  while (i < len) {
    if (out->len > CC_MAX_PP_BYTES || *mac_steps > CC_MAX_MAC_STEPS) return;
    char ch = s[i];
    if (ch == '"' || ch == '\'') {
      char q = ch; sb_c(out, ch); i++;
      while (i < len) {
        char c2 = s[i++]; sb_c(out, c2);
        if (c2 == '\\' && i < len) { sb_c(out, s[i++]); }
        else if (c2 == q) break;
      }
      continue;
    }
    if (cc_id_start(ch)) {
      uz st = i;
      while (i < len && cc_id_ch(s[i])) i++;
      int mi = cc_mac_find(ms, nm, s + st, i - st);
      if (mi >= 0) {
        if (++(*mac_steps) > CC_MAX_MAC_STEPS) return;
        cc_pp_expand_line(out, ms[mi].val, strlen(ms[mi].val), ms, nm, depth + 1, mac_steps);
      } else {
        sb_n(out, s + st, i - st);
      }
      continue;
    }
    sb_c(out, ch); i++;
  }
}

static char *cc_preprocess_c(CcCtx *c, cstr src, uz len, Val *defines_map, int target_id) {
  /* Step 1: Strip comments preserving strings & line counts */
  SB(nc);
  uz i = 0; int line = 1;
  while (i < len) {
    char ch = src[i];
    if (ch == '"' || ch == '\'') {
      char q = ch; sb_c(&nc, ch); i++;
      while (i < len) {
        char c2 = src[i];
        if (c2 == '\n') break;
        if (c2 == '\r' && i + 1 < len && src[i + 1] == '\n') break;
        i++;
        sb_c(&nc, c2);
        if (c2 == '\\' && i < len) {
          if (src[i] == '\n') break;
          if (src[i] == '\r' && i + 1 < len && src[i + 1] == '\n') break;
          sb_c(&nc, src[i++]);
        } else if (c2 == q) break;
      }
      continue;
    }
    if (ch == '/' && i + 1 < len && src[i + 1] == '/') {
      i += 2;
      while (i < len && src[i] != '\n') i++;
      continue;
    }
    if (ch == '/' && i + 1 < len && src[i + 1] == '*') {
      int sline = line;
      i += 2;
      int closed = 0;
      while (i + 1 < len) {
        if (src[i] == '*' && src[i + 1] == '/') { i += 2; closed = 1; break; }
        if (src[i] == '\n') { sb_c(&nc, '\n'); line++; }
        i++;
      }
      if (!closed) { free(nc.data); cc_err(c, sline, "unterminated block comment"); return NULL; }
      sb_c(&nc, ' ');
      continue;
    }
    if (ch == '\n') line++;
    if (ch == '\r' && i + 1 < len && src[i + 1] == '\n') { i++; continue; }
    sb_c(&nc, ch);
    i++;
  }

  /* Step 2: Process preprocessor directives & macro expansion */
  CcMacro *ms = NULL; int nm = 0, mcap = 0;
  cc_mac_set(&ms, &nm, &mcap, "NULL", "0");
  if (target_id == 1) {
    cc_mac_set(&ms, &nm, &mcap, "__linux__", "1");
    cc_mac_set(&ms, &nm, &mcap, "__aarch64__", "1");
  } else if (target_id == 2) {
    cc_mac_set(&ms, &nm, &mcap, "__APPLE__", "1");
    cc_mac_set(&ms, &nm, &mcap, "__aarch64__", "1");
  } else if (target_id == 3) {
    cc_mac_set(&ms, &nm, &mcap, "_WIN32", "1");
    cc_mac_set(&ms, &nm, &mcap, "_WIN64", "1");
    cc_mac_set(&ms, &nm, &mcap, "__x86_64__", "1");
  } else if (target_id == 4) {
    cc_mac_set(&ms, &nm, &mcap, "__wasm__", "1");
    cc_mac_set(&ms, &nm, &mcap, "__wasm32__", "1");
    cc_mac_set(&ms, &nm, &mcap, "__wasi__", "1");
  } else {
    cc_mac_set(&ms, &nm, &mcap, "__linux__", "1");
    cc_mac_set(&ms, &nm, &mcap, "__x86_64__", "1");
  }
  cc_mac_set(&ms, &nm, &mcap, "__SHIMU_CC__", "1");
  if (defines_map) {
    for (uz di = 0; di < ML(defines_map); di++) {
      cstr dk = MK(defines_map, di);
      Val *dv = MV(defines_map, di);
      cc_mac_set(&ms, &nm, &mcap, dk, SS(dv));
    }
  }

  SB(out);
  int act[CC_MAX_PP_DEPTH + 1], had_else[CC_MAX_PP_DEPTH + 1];
  int sp = 0;
  act[0] = 1; had_else[0] = 0;
  uz pos = 0, mac_steps = 0; line = 1;
  while (pos < nc.len) {
    uz ls = pos;
    while (pos < nc.len && nc.data[pos] != '\n') pos++;
    uz le = pos;
    if (pos < nc.len && nc.data[pos] == '\n') pos++;
    uz p = ls;
    while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
    if (p < le && nc.data[p] == '#') {
      p++;
      while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
      uz ds = p;
      while (p < le && cc_id_ch(nc.data[p])) p++;
      uz dl = p - ds;
      while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
      if (dl == 5 && memcmp(nc.data + ds, "ifdef", 5) == 0) {
        if (sp >= CC_MAX_PP_DEPTH) { cc_err(c, line, "#ifdef nesting too deep"); break; }
        if (p >= le) { cc_err(c, line, "#ifdef missing macro name"); break; }
        if (!cc_id_start(nc.data[p])) { cc_err(c, line, "#ifdef invalid macro name"); break; }
        uz ns = p; while (p < le && cc_id_ch(nc.data[p])) p++;
        uz ne = p;
        while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
        if (p < le) { cc_err(c, line, "unexpected trailing tokens after #ifdef"); break; }
        int defd = cc_mac_find(ms, nm, nc.data + ns, ne - ns) >= 0;
        sp++; act[sp] = act[sp - 1] && defd; had_else[sp] = 0;
      } else if (dl == 6 && memcmp(nc.data + ds, "ifndef", 6) == 0) {
        if (sp >= CC_MAX_PP_DEPTH) { cc_err(c, line, "#ifndef nesting too deep"); break; }
        if (p >= le) { cc_err(c, line, "#ifndef missing macro name"); break; }
        if (!cc_id_start(nc.data[p])) { cc_err(c, line, "#ifndef invalid macro name"); break; }
        uz ns = p; while (p < le && cc_id_ch(nc.data[p])) p++;
        uz ne = p;
        while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
        if (p < le) { cc_err(c, line, "unexpected trailing tokens after #ifndef"); break; }
        int defd = cc_mac_find(ms, nm, nc.data + ns, ne - ns) >= 0;
        sp++; act[sp] = act[sp - 1] && !defd; had_else[sp] = 0;
      } else if (dl == 4 && memcmp(nc.data + ds, "else", 4) == 0) {
        if (sp == 0 || had_else[sp]) { cc_err(c, line, "unexpected #else"); break; }
        had_else[sp] = 1;
        act[sp] = act[sp - 1] && !act[sp];
      } else if (dl == 5 && memcmp(nc.data + ds, "endif", 5) == 0) {
        if (sp == 0) { cc_err(c, line, "unexpected #endif"); break; }
        sp--;
      } else if (act[sp]) {
        if (dl == 6 && memcmp(nc.data + ds, "define", 6) == 0) {
          if (p >= le) { cc_err(c, line, "#define missing macro name"); break; }
          if (!cc_id_start(nc.data[p])) { cc_err(c, line, "#define invalid macro name"); break; }
          uz ns = p; while (p < le && cc_id_ch(nc.data[p])) p++;
          char *mname = xstrdup_n(nc.data + ns, p - ns);
          if (p < le && nc.data[p] == '(') {
            free(mname); cc_err(c, line, "function-like #define macros are not supported"); break;
          }
          while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
          uz ve = le; while (ve > p && (nc.data[ve - 1] == ' ' || nc.data[ve - 1] == '\t')) ve--;
          char *mval = xstrdup_n(nc.data + p, ve - p);
          cc_mac_set(&ms, &nm, &mcap, mname, mval);
          free(mname); free(mval);
        } else if (dl == 5 && memcmp(nc.data + ds, "undef", 5) == 0) {
          if (p >= le) { cc_err(c, line, "#undef missing macro name"); break; }
          if (!cc_id_start(nc.data[p])) { cc_err(c, line, "#undef invalid macro name"); break; }
          uz ns = p; while (p < le && cc_id_ch(nc.data[p])) p++;
          uz ne = p;
          while (p < le && (nc.data[p] == ' ' || nc.data[p] == '\t')) p++;
          if (p < le) { cc_err(c, line, "unexpected trailing tokens after #undef"); break; }
          char *mn = xstrdup_n(nc.data + ns, ne - ns); cc_mac_del(ms, &nm, mn); free(mn);
        } else if (dl == 7 && memcmp(nc.data + ds, "include", 7) == 0) {
          cc_err(c, line, "#include is not supported in zero-libc Stage-0 C (preamble provides printf/malloc/read/write/open/close/syscall0..6)");
          break;
        } else if (dl == 5 && memcmp(nc.data + ds, "error", 5) == 0) {
          cc_err(c, line, "#error %.*s", (int)(le - p), nc.data + p); break;
        } else if (dl == 0 || (dl == 6 && memcmp(nc.data + ds, "pragma", 6) == 0)) {
          /* ignore empty # or #pragma */
        } else {
          cc_err(c, line, "unsupported directive '#%.*s'", (int)dl, nc.data + ds); break;
        }
      }
      sb_c(&out, '\n');
    } else if (act[sp]) {
      cc_pp_expand_line(&out, nc.data + ls, le - ls, ms, nm, 0, &mac_steps);
      sb_c(&out, '\n');
    } else {
      sb_c(&out, '\n');
    }
    if (out.len > CC_MAX_PP_BYTES || mac_steps > CC_MAX_MAC_STEPS) { cc_err(c, line, "preprocessed source exceeds limit"); break; }
    line++;
  }
  if (!c->err && sp != 0) cc_err(c, line, "unterminated #ifdef/#ifndef");
  for (int mi = 0; mi < nm; mi++) { free(ms[mi].name); free(ms[mi].val); }
  free(ms);
  free(nc.data);
  if (c->err) { free(out.data); return NULL; }
  return sb_take(&out);
}

/* ---- Lexer --------------------------------------------------------------- */
static void cc_push_tok_ex(CcCtx *c, int kind, const char *s, uz slen, i64 num, int num_type, int line) {
  if (c->err) return;
  if (c->ntoks >= CC_MAX_TOKENS) { cc_err(c, line, "token limit exceeded (max 65536)"); return; }
  if (c->ntoks >= c->tcap) {
    c->tcap = c->tcap ? c->tcap * 2 : 512;
    c->toks = (CcTok *)xrealloc(c->toks, c->tcap * sizeof(CcTok));
  }
  c->toks[c->ntoks].kind = kind;
  c->toks[c->ntoks].s = s ? xstrdup_n(s, slen) : NULL;
  c->toks[c->ntoks].slen = slen;
  c->toks[c->ntoks].num = num;
  c->toks[c->ntoks].num_type = num_type;
  c->toks[c->ntoks].line = line;
  c->ntoks++;
}
static void cc_push_tok(CcCtx *c, int kind, const char *s, uz slen, i64 num, int line) {
  cc_push_tok_ex(c, kind, s, slen, num, CCT_I32, line);
}

static int cc_read_esc_c(cstr s, uz len, uz *pos, int *out_ch) {
  if (*pos >= len) return 0;
  char e = s[(*pos)++];
  if (e == '\n') return 0;
  switch (e) {
  case 'n': *out_ch = '\n'; return 1;
  case 't': *out_ch = '\t'; return 1;
  case 'r': *out_ch = '\r'; return 1;
  case 'a': *out_ch = '\a'; return 1;
  case 'b': *out_ch = '\b'; return 1;
  case 'f': *out_ch = '\f'; return 1;
  case 'v': *out_ch = '\v'; return 1;
  case '\\': *out_ch = '\\'; return 1;
  case '\'': *out_ch = '\''; return 1;
  case '"': *out_ch = '"'; return 1;
  case 'x': {
    int v = 0, got = 0;
    while (*pos < len && got < 2) {
      int d = toml_hex_dig_c(s[*pos]);
      if (d < 0) break;
      v = (v << 4) | d; (*pos)++; got++;
    }
    if (!got) return 0;
    *out_ch = v & 0xFF; return 1;
  }
  default:
    if (e >= '0' && e <= '7') {
      int v = e - '0';
      for (int k = 0; k < 2 && *pos < len && s[*pos] >= '0' && s[*pos] <= '7'; k++)
        v = (v << 3) | (s[(*pos)++] - '0');
      *out_ch = v & 0xFF; return 1;
    }
    *out_ch = (u8)e; return 1;
  }
}

static int cc_kw_kind(cstr s, uz l) {
  if (l == 2 && memcmp(s, "if", 2) == 0) return TK_IF;
  if (l == 2 && memcmp(s, "do", 2) == 0) return TK_DO;
  if (l == 3 && memcmp(s, "int", 3) == 0) return TK_INT;
  if (l == 3 && memcmp(s, "for", 3) == 0) return TK_FOR;
  if (l == 4 && memcmp(s, "void", 4) == 0) return TK_VOID;
  if (l == 4 && memcmp(s, "char", 4) == 0) return TK_CHAR;
  if (l == 4 && memcmp(s, "long", 4) == 0) return TK_LONG;
  if (l == 4 && memcmp(s, "else", 4) == 0) return TK_ELSE;
  if (l == 4 && memcmp(s, "enum", 4) == 0) return TK_ENUM;
  if (l == 4 && memcmp(s, "case", 4) == 0) return TK_CASE;
  if (l == 5 && memcmp(s, "short", 5) == 0) return TK_SHORT;
  if (l == 5 && memcmp(s, "while", 5) == 0) return TK_WHILE;
  if (l == 5 && memcmp(s, "break", 5) == 0) return TK_BREAK;
  if (l == 5 && memcmp(s, "const", 5) == 0) return TK_CONST;
  if (l == 6 && memcmp(s, "struct", 6) == 0) return TK_STRUCT;
  if (l == 6 && memcmp(s, "sizeof", 6) == 0) return TK_SIZEOF;
  if (l == 6 && memcmp(s, "switch", 6) == 0) return TK_SWITCH;
  if (l == 6 && memcmp(s, "return", 6) == 0) return TK_RETURN;
  if (l == 6 && memcmp(s, "signed", 6) == 0) return TK_SIGNED;
  if (l == 6 && memcmp(s, "static", 6) == 0) return TK_STATIC;
  if (l == 6 && memcmp(s, "extern", 6) == 0) return TK_EXTERN;
  if (l == 6 && memcmp(s, "inline", 6) == 0) return TK_INLINE;
  if (l == 7 && memcmp(s, "typedef", 7) == 0) return TK_TYPEDEF;
  if (l == 7 && memcmp(s, "default", 7) == 0) return TK_DEFAULT;
  if (l == 8 && memcmp(s, "unsigned", 8) == 0) return TK_UNSIGNED;
  if (l == 8 && memcmp(s, "continue", 8) == 0) return TK_CONTINUE;
  if (l == 8 && memcmp(s, "volatile", 8) == 0) return TK_VOLATILE;
  return TK_ID;
}

static void cc_lex_c(CcCtx *c, cstr s, uz len) {
  uz i = 0; int line = 1;
  while (i < len && !c->err) {
    char ch = s[i];
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\f' || ch == '\v') { i++; continue; }
    if (ch == '\n') { line++; i++; continue; }
    if (cc_id_start(ch)) {
      uz st = i; while (i < len && cc_id_ch(s[i])) i++;
      int kw = cc_kw_kind(s + st, i - st);
      cc_push_tok(c, kw, s + st, i - st, 0, line);
      continue;
    }
    if (ch >= '0' && ch <= '9') {
      uz st = i;
      while (i < len && cc_id_ch(s[i])) i++;
      uz end = i;
      int has_u = 0, has_l = 0;
      while (end > st && (s[end - 1] == 'u' || s[end - 1] == 'U' || s[end - 1] == 'l' || s[end - 1] == 'L')) {
        if (s[end - 1] == 'u' || s[end - 1] == 'U') has_u = 1;
        else has_l = 1;
        end--;
      }
      u64 v = 0; int is_nondec = 0;
      uz p = st;
      if (p + 1 < end && s[p] == '0' && (s[p + 1] == 'x' || s[p + 1] == 'X')) {
        p += 2; is_nondec = 1;
        if (p >= end) { cc_err(c, line, "invalid hex literal"); return; }
        while (p < end) {
          int d = toml_hex_dig_c(s[p++]);
          if (d < 0) { cc_err(c, line, "invalid hex literal"); return; }
          v = (v << 4) | (u64)d;
        }
      } else if (p + 1 < end && s[p] == '0' && (s[p + 1] == 'b' || s[p + 1] == 'B')) {
        p += 2; is_nondec = 1;
        if (p >= end) { cc_err(c, line, "invalid binary literal"); return; }
        while (p < end) {
          if (s[p] != '0' && s[p] != '1') { cc_err(c, line, "invalid binary literal"); return; }
          v = (v << 1) | (u64)(s[p++] - '0');
        }
      } else if (p + 1 < end && s[p] == '0' && s[p + 1] >= '0' && s[p + 1] <= '7') {
        p++; is_nondec = 1;
        while (p < end) {
          if (s[p] < '0' || s[p] > '7') { cc_err(c, line, "invalid octal literal"); return; }
          v = (v << 3) | (u64)(s[p++] - '0');
        }
      } else {
        if (p >= end) { cc_err(c, line, "invalid integer literal"); return; }
        while (p < end) {
          if (s[p] < '0' || s[p] > '9') { cc_err(c, line, "invalid integer literal"); return; }
          v = v * 10ULL + (u64)(s[p++] - '0');
        }
      }
      int nt;
      if (has_u && has_l) nt = CCT_U64;
      else if (has_u) nt = (v <= 0xFFFFFFFFULL) ? CCT_U32 : CCT_U64;
      else if (has_l) nt = (v <= 0x7FFFFFFFFFFFFFFFULL) ? CCT_I64 : CCT_U64;
      else if (v <= 0x7FFFFFFFULL) nt = CCT_I32;
      else if (is_nondec && v <= 0xFFFFFFFFULL) nt = CCT_U32;
      else if (v <= 0x7FFFFFFFFFFFFFFFULL) nt = CCT_I64;
      else nt = CCT_U64;
      cc_push_tok_ex(c, TK_NUM, NULL, 0, (i64)v, nt, line);
      continue;
    }
    if (ch == '\'') {
      i++;
      int cv = 0;
      if (i >= len || s[i] == '\'' || s[i] == '\n') { cc_err(c, line, "invalid char literal"); return; }
      if (s[i] == '\\') { i++; if (!cc_read_esc_c(s, len, &i, &cv)) { cc_err(c, line, "invalid char escape"); return; } }
      else { cv = (u8)s[i++]; }
      if (i >= len || s[i] != '\'') { cc_err(c, line, "unterminated char literal"); return; }
      i++;
      cc_push_tok(c, TK_NUM, NULL, 0, (i64)cv, line);
      continue;
    }
    if (ch == '"') {
      SB(sb);
      i++;
      int closed = 0;
      while (i < len) {
        char c2 = s[i++];
        if (c2 == '"') { closed = 1; break; }
        if (c2 == '\n') { free(sb.data); cc_err(c, line, "unterminated string literal"); return; }
        if (c2 == '\\') {
          int cv = 0;
          if (!cc_read_esc_c(s, len, &i, &cv)) { free(sb.data); cc_err(c, line, "invalid string escape"); return; }
          sb_c(&sb, (char)cv);
        } else {
          sb_c(&sb, c2);
        }
      }
      if (!closed) { free(sb.data); cc_err(c, line, "unterminated string literal"); return; }
      /* Adjacent string literal concatenation */
      if (c->ntoks > 0 && c->toks[c->ntoks - 1].kind == TK_STR) {
        CcTok *prev = &c->toks[c->ntoks - 1];
        uz nlen = prev->slen + sb.len;
        char *comb = (char *)xcalloc(nlen + 1, 1);
        memcpy(comb, prev->s, prev->slen);
        memcpy(comb + prev->slen, sb.data, sb.len);
        comb[nlen] = '\0';
        free(prev->s); prev->s = comb; prev->slen = nlen;
      } else {
        cc_push_tok(c, TK_STR, sb.data, sb.len, 0, line);
      }
      free(sb.data);
      continue;
    }
    /* 3-char operators */
    if (i + 2 < len) {
      if (ch == '.' && s[i + 1] == '.' && s[i + 2] == '.') { cc_push_tok(c, TK_ELLIPSIS, NULL, 0, 0, line); i += 3; continue; }
      if (ch == '<' && s[i + 1] == '<' && s[i + 2] == '=') { cc_push_tok(c, TK_SHLEQ, NULL, 0, 0, line); i += 3; continue; }
      if (ch == '>' && s[i + 1] == '>' && s[i + 2] == '=') { cc_push_tok(c, TK_SHREQ, NULL, 0, 0, line); i += 3; continue; }
    }
    /* 2-char operators */
    if (i + 1 < len) {
      char n = s[i + 1];
      int k2 = 0;
      if (ch == '-' && n == '>') k2 = TK_ARROW;
      else if (ch == '+' && n == '+') k2 = TK_INC;
      else if (ch == '-' && n == '-') k2 = TK_DEC;
      else if (ch == '<' && n == '<') k2 = TK_SHL;
      else if (ch == '>' && n == '>') k2 = TK_SHR;
      else if (ch == '=' && n == '=') k2 = TK_EQ;
      else if (ch == '!' && n == '=') k2 = TK_NE;
      else if (ch == '<' && n == '=') k2 = TK_LE;
      else if (ch == '>' && n == '=') k2 = TK_GE;
      else if (ch == '&' && n == '&') k2 = TK_LAND;
      else if (ch == '|' && n == '|') k2 = TK_LOR;
      else if (ch == '+' && n == '=') k2 = TK_ADDEQ;
      else if (ch == '-' && n == '=') k2 = TK_SUBEQ;
      else if (ch == '*' && n == '=') k2 = TK_MULEQ;
      else if (ch == '/' && n == '=') k2 = TK_DIVEQ;
      else if (ch == '%' && n == '=') k2 = TK_MODEQ;
      else if (ch == '&' && n == '=') k2 = TK_ANDEQ;
      else if (ch == '|' && n == '=') k2 = TK_OREQ;
      else if (ch == '^' && n == '=') k2 = TK_XOREQ;
      if (k2) { cc_push_tok(c, k2, NULL, 0, 0, line); i += 2; continue; }
    }
    int k1 = 0;
    switch (ch) {
    case '(': k1 = TK_LPAREN; break; case ')': k1 = TK_RPAREN; break;
    case '{': k1 = TK_LBRACE; break; case '}': k1 = TK_RBRACE; break;
    case '[': k1 = TK_LBRACK; break; case ']': k1 = TK_RBRACK; break;
    case ';': k1 = TK_SEMI; break;   case ',': k1 = TK_COMMA; break;
    case '.': k1 = TK_DOT; break;    case '?': k1 = TK_QMARK; break;
    case ':': k1 = TK_COLON; break;  case '+': k1 = TK_PLUS; break;
    case '-': k1 = TK_MINUS; break;  case '*': k1 = TK_STAR; break;
    case '/': k1 = TK_SLASH; break;  case '%': k1 = TK_PCT; break;
    case '&': k1 = TK_AMP; break;    case '|': k1 = TK_PIPE; break;
    case '^': k1 = TK_CARET; break;  case '~': k1 = TK_TILDE; break;
    case '!': k1 = TK_BANG; break;   case '<': k1 = TK_LT; break;
    case '>': k1 = TK_GT; break;     case '=': k1 = TK_ASSIGN; break;
    default: cc_err(c, line, "unexpected character '%c'", ch); return;
    }
    cc_push_tok(c, k1, NULL, 0, 0, line);
    i++;
  }
  cc_push_tok(c, TK_EOF, NULL, 0, 0, line);
}

/* ---- Symbol Tables ------------------------------------------------------- */
static CcTok *cc_pk(CcCtx *c) { return &c->toks[c->tpos]; }
static int cc_at(CcCtx *c, int k) { return c->toks[c->tpos].kind == k; }
static int cc_eat(CcCtx *c, int k) { if (c->toks[c->tpos].kind == k) { c->tpos++; return 1; } return 0; }
static int cc_expect(CcCtx *c, int k, cstr what) {
  if (c->toks[c->tpos].kind == k) { c->tpos++; return 1; }
  cc_err(c, c->toks[c->tpos].line, "expected %s", what);
  return 0;
}

static int cc_find_struct(CcCtx *c, cstr name) {
  for (int i = 0; i < c->nstructs; i++) if (c->structs[i].name && STREQ(c->structs[i].name, name)) return i;
  return -1;
}
static int cc_add_struct(CcCtx *c, cstr name) {
  if (c->nstructs >= 200) { cc_err(c, cc_pk(c)->line, "too many structs (limit: 200)"); return 0; }
  if (c->nstructs >= c->scap) { c->scap = c->scap ? c->scap * 2 : 16; c->structs = (CcStruct *)xrealloc(c->structs, (uz)c->scap * sizeof(CcStruct)); }
  int id = c->nstructs++;
  memset(&c->structs[id], 0, sizeof(CcStruct));
  c->structs[id].name = name ? xstrdup(name) : NULL;
  c->structs[id].align = 1;
  return id;
}
static int cc_find_typedef(CcCtx *c, cstr name) {
  for (int i = c->ntdefs - 1; i >= 0; i--) if (STREQ(c->tdefs[i].name, name)) return c->tdefs[i].type;
  return -1;
}
static void cc_add_typedef(CcCtx *c, cstr name, int t) {
  if (c->ntdefs >= c->tdcap) { c->tdcap = c->tdcap ? c->tdcap * 2 : 32; c->tdefs = (CcTypedef *)xrealloc(c->tdefs, (uz)c->tdcap * sizeof(CcTypedef)); }
  c->tdefs[c->ntdefs].name = xstrdup(name);
  c->tdefs[c->ntdefs].type = t;
  c->ntdefs++;
}
static int cc_find_enum(CcCtx *c, cstr name, i64 *out) {
  for (int i = c->nenums - 1; i >= 0; i--) if (STREQ(c->enums[i].name, name)) { *out = c->enums[i].val; return 1; }
  return 0;
}
static void cc_add_enum(CcCtx *c, cstr name, i64 val) {
  if (c->nenums >= c->ecap) { c->ecap = c->ecap ? c->ecap * 2 : 32; c->enums = (CcEnumConst *)xrealloc(c->enums, (uz)c->ecap * sizeof(CcEnumConst)); }
  c->enums[c->nenums].name = xstrdup(name);
  c->enums[c->nenums].val = val;
  c->nenums++;
}
static int cc_find_func(CcCtx *c, cstr name) {
  for (int i = 0; i < c->nfuncs; i++) if (STREQ(c->funcs[i].name, name)) return i;
  return -1;
}
static int cc_get_or_add_func(CcCtx *c, cstr name, int ret_type) {
  int idx = cc_find_func(c, name);
  if (idx >= 0) return idx;
  if (c->nfuncs >= c->fcap) { c->fcap = c->fcap ? c->fcap * 2 : 64; c->funcs = (CcFunc *)xrealloc(c->funcs, (uz)c->fcap * sizeof(CcFunc)); }
  idx = c->nfuncs++;
  c->funcs[idx].name = xstrdup(name);
  c->funcs[idx].ret_type = ret_type;
  c->funcs[idx].defined = 0;
  c->funcs[idx].text_off = 0;
  c->funcs[idx].nparams = -1;
  c->funcs[idx].is_vararg = 0;
  return idx;
}
static int cc_find_glob(CcCtx *c, cstr name) {
  for (int i = 0; i < c->nglobs; i++) if (STREQ(c->globs[i].name, name)) return i;
  return -1;
}
static int cc_find_loc(CcCtx *c, cstr name) {
  for (int i = c->nlocs - 1; i >= 0; i--) if (STREQ(c->locs[i].name, name)) return i;
  return -1;
}
static void cc_add_loc(CcCtx *c, cstr name, int type, int arr_len, int rbp_off) {
  if (c->nlocs >= c->lcap) { c->lcap = c->lcap ? c->lcap * 2 : 64; c->locs = (CcLocal *)xrealloc(c->locs, (uz)c->lcap * sizeof(CcLocal)); }
  c->locs[c->nlocs].name = xstrdup(name);
  c->locs[c->nlocs].type = type;
  c->locs[c->nlocs].arr_len = arr_len;
  c->locs[c->nlocs].rbp_off = rbp_off;
  c->locs[c->nlocs].scope = c->cur_scope;
  c->nlocs++;
}

static int cc_is_type_start(CcCtx *c, uz pos) {
  int k = c->toks[pos].kind;
  if (k == TK_VOID || k == TK_CHAR || k == TK_SHORT || k == TK_INT || k == TK_LONG ||
      k == TK_UNSIGNED || k == TK_SIGNED || k == TK_STRUCT || k == TK_ENUM ||
      k == TK_CONST || k == TK_STATIC || k == TK_EXTERN || k == TK_VOLATILE || k == TK_INLINE)
    return 1;
  if (k == TK_ID && cc_find_typedef(c, c->toks[pos].s) >= 0) return 1;
  return 0;
}

static i64 cc_parse_const_expr(CcCtx *c);
static int cc_parse_base_type(CcCtx *c);
static int cc_parse_declarator(CcCtx *c, int base, char **name_out, int *arr_out, int *is_fnptr);

static int cc_parse_base_type(CcCtx *c) {
  while (cc_eat(c, TK_CONST) || cc_eat(c, TK_STATIC) || cc_eat(c, TK_EXTERN) ||
         cc_eat(c, TK_VOLATILE) || cc_eat(c, TK_INLINE)) {}
  if (cc_eat(c, TK_VOID)) return CCT_VOID;
  if (cc_eat(c, TK_STRUCT)) {
    char *sname = NULL;
    if (cc_at(c, TK_ID)) { sname = cc_pk(c)->s; c->tpos++; }
    int sid = sname ? cc_find_struct(c, sname) : -1;
    if (sid < 0) sid = cc_add_struct(c, sname);
    if (c->err) return CCT_I32;
    if (cc_eat(c, TK_LBRACE)) {
      if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "struct nesting depth exceeded"); return CCT_I32; }
      if (c->structs[sid].defined) {
        c->depth--;
        cc_err(c, cc_pk(c)->line, "duplicate struct '%s'", sname ? sname : "");
        return CCT_I32;
      }
      c->structs[sid].nfields = 0; c->structs[sid].size = 0; c->structs[sid].align = 1;
      u64 off = 0;
      while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
        int fb = cc_parse_base_type(c);
        if (c->err) { c->depth--; return CCT_I32; }
        do {
          char *fn = NULL; int fal = 0, ffp = 0;
          int ft = cc_parse_declarator(c, fb, &fn, &fal, &ffp);
          if (c->err) { c->depth--; return CCT_I32; }
          if (!fn) { c->depth--; cc_err(c, cc_pk(c)->line, "expected struct field name"); return CCT_I32; }
          /* Never cache &c->structs[sid] across recursive cc_parse_base_type */
          for (int k = 0; k < c->structs[sid].nfields; k++) {
            if (STREQ(c->structs[sid].fields[k].name, fn)) {
              c->depth--; cc_err(c, cc_pk(c)->line, "duplicate struct field '%s'", fn); return CCT_I32;
            }
          }
          int al = cc_type_align(c, ft);
          int sz = cc_type_size(c, ft);
          if (sz <= 0) { c->depth--; cc_err(c, cc_pk(c)->line, "incomplete field type"); return CCT_I32; }
          if (al > c->structs[sid].align) c->structs[sid].align = al;
          u64 alu = (u64)al;
          off = (off + alu - 1ULL) & ~(alu - 1ULL);
          u64 fsz = (fal > 0) ? ((u64)sz * (u64)fal) : (u64)sz;
          if (fsz > CC_MAX_OBJ_BYTES || off + fsz > CC_MAX_OBJ_BYTES) {
            c->depth--; cc_err(c, cc_pk(c)->line, "struct size exceeds 16 MiB limit"); return CCT_I32;
          }
          if (c->structs[sid].nfields >= c->structs[sid].cap) {
            c->structs[sid].cap = c->structs[sid].cap ? c->structs[sid].cap * 2 : 8;
            c->structs[sid].fields = (CcField *)xrealloc(c->structs[sid].fields, (uz)c->structs[sid].cap * sizeof(CcField));
          }
          int fi = c->structs[sid].nfields++;
          c->structs[sid].fields[fi].name = xstrdup(fn);
          c->structs[sid].fields[fi].type = ft;
          c->structs[sid].fields[fi].off = (int)off;
          c->structs[sid].fields[fi].arr_len = fal;
          off += fsz;
        } while (cc_eat(c, TK_COMMA));
        cc_expect(c, TK_SEMI, "';'");
      }
      cc_expect(c, TK_RBRACE, "'}'");
      u64 salu = (u64)c->structs[sid].align;
      u64 ssz = (off + salu - 1ULL) & ~(salu - 1ULL);
      if (ssz == 0) ssz = 1;
      if (ssz > CC_MAX_OBJ_BYTES) {
        c->depth--; cc_err(c, cc_pk(c)->line, "struct size exceeds 16 MiB limit"); return CCT_I32;
      }
      c->structs[sid].size = (int)ssz;
      c->structs[sid].defined = 1;
      c->depth--;
    }
    return cc_t_mk(CCT_STR_BASE + sid, 0);
  }
  if (cc_eat(c, TK_ENUM)) {
    if (cc_at(c, TK_ID)) c->tpos++;
    if (cc_eat(c, TK_LBRACE)) {
      i64 ev = 0;
      while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
        if (!cc_at(c, TK_ID)) { cc_err(c, cc_pk(c)->line, "expected enum name"); return CCT_I32; }
        char *en = cc_pk(c)->s; c->tpos++;
        if (cc_eat(c, TK_ASSIGN)) ev = cc_parse_const_expr(c);
        cc_add_enum(c, en, ev);
        ev = (i64)((u64)ev + 1ULL);
        if (!cc_eat(c, TK_COMMA)) break;
      }
      cc_expect(c, TK_RBRACE, "'}'");
    }
    return CCT_I32;
  }
  if (cc_at(c, TK_ID)) {
    int td = cc_find_typedef(c, cc_pk(c)->s);
    if (td >= 0) { c->tpos++; return td; }
  }
  int is_u = 0, is_s = 0, has_c = 0, has_sh = 0, has_l = 0, has_i = 0, any = 0;
  for (;;) {
    if (cc_eat(c, TK_UNSIGNED)) { is_u = 1; any = 1; }
    else if (cc_eat(c, TK_SIGNED)) { is_s = 1; any = 1; }
    else if (cc_eat(c, TK_CHAR)) { has_c = 1; any = 1; }
    else if (cc_eat(c, TK_SHORT)) { has_sh = 1; any = 1; }
    else if (cc_eat(c, TK_LONG)) { has_l++; any = 1; }
    else if (cc_eat(c, TK_INT)) { has_i = 1; any = 1; }
    else if (cc_eat(c, TK_CONST) || cc_eat(c, TK_VOLATILE)) {}
    else break;
  }
  (void)is_s; (void)has_i;
  if (!any) { cc_err(c, cc_pk(c)->line, "expected type specifier"); return CCT_I32; }
  if (has_c)  return is_u ? CCT_U8  : CCT_I8;
  if (has_sh) return is_u ? CCT_U16 : CCT_I16;
  if (has_l)  return is_u ? CCT_U64 : CCT_I64;
  return is_u ? CCT_U32 : CCT_I32;
}

static int cc_parse_declarator(CcCtx *c, int base, char **name_out, int *arr_out, int *is_fnptr) {
  int t = base;
  *name_out = NULL; *arr_out = 0; if (is_fnptr) *is_fnptr = 0;
  while (cc_eat(c, TK_STAR)) {
    t = cc_t_ptr_inc(t);
    while (cc_eat(c, TK_CONST) || cc_eat(c, TK_VOLATILE)) {}
  }
  /* Function pointer declarator: ret (*name)(params) */
  if (cc_at(c, TK_LPAREN) && c->toks[c->tpos + 1].kind == TK_STAR) {
    c->tpos += 2;
    int extra_p = 0;
    while (cc_eat(c, TK_STAR)) { if (extra_p < 14) extra_p++; }
    if (cc_at(c, TK_ID)) { *name_out = cc_pk(c)->s; c->tpos++; }
    cc_expect(c, TK_RPAREN, "')'");
    if (cc_eat(c, TK_LPAREN)) {
      int d = 1;
      while (d > 0 && !cc_at(c, TK_EOF)) {
        if (cc_at(c, TK_LPAREN)) d++;
        else if (cc_at(c, TK_RPAREN)) d--;
        c->tpos++;
      }
    }
    if (is_fnptr) *is_fnptr = 1;
    return cc_mk_fnptr(t, extra_p);
  }
  if (cc_at(c, TK_ID)) { *name_out = cc_pk(c)->s; c->tpos++; }
  if (cc_eat(c, TK_LBRACK)) {
    if (cc_eat(c, TK_RBRACK)) {
      *arr_out = -1; /* unsized array (param or initializer-sized) */
    } else {
      i64 n = cc_parse_const_expr(c);
      if (n <= 0 || n > 1048576) { cc_err(c, cc_pk(c)->line, "invalid array size"); return CCT_I32; }
      *arr_out = (int)n;
      cc_expect(c, TK_RBRACK, "']'");
    }
  }
  return t;
}

static int cc_parse_type_name(CcCtx *c) {
  int t = cc_parse_base_type(c);
  while (cc_eat(c, TK_STAR)) {
    t = cc_t_ptr_inc(t);
    while (cc_eat(c, TK_CONST) || cc_eat(c, TK_VOLATILE)) {}
  }
  if (cc_at(c, TK_LPAREN) && c->toks[c->tpos + 1].kind == TK_STAR) {
    c->tpos += 2;
    int extra_p = 0;
    while (cc_eat(c, TK_STAR)) { if (extra_p < 14) extra_p++; }
    cc_expect(c, TK_RPAREN, "')'");
    if (cc_eat(c, TK_LPAREN)) {
      int d = 1;
      while (d > 0 && !cc_at(c, TK_EOF)) {
        if (cc_at(c, TK_LPAREN)) d++;
        else if (cc_at(c, TK_RPAREN)) d--;
        c->tpos++;
      }
    }
    return cc_mk_fnptr(t, extra_p);
  }
  return t;
}

/* ---- Constant Integer Expression Evaluator (for enums, cases, array sizes) */
static i64 cc_ce_expr(CcCtx *c);
static i64 cc_ce_pri(CcCtx *c) {
  if (c->err) return 0;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "expression nesting depth exceeded"); return 0; }
  i64 res = 0;
  if (cc_at(c, TK_NUM)) { res = cc_pk(c)->num; c->tpos++; }
  else if (cc_at(c, TK_ID)) {
    i64 ev = 0;
    if (cc_find_enum(c, cc_pk(c)->s, &ev)) { c->tpos++; res = ev; }
    else { cc_err(c, cc_pk(c)->line, "non-constant identifier '%s'", cc_pk(c)->s); }
  } else if (cc_eat(c, TK_SIZEOF)) {
    cc_expect(c, TK_LPAREN, "'('");
    int t = cc_parse_type_name(c);
    cc_expect(c, TK_RPAREN, "')'");
    res = cc_type_size(c, t);
  } else if (cc_eat(c, TK_LPAREN)) { res = cc_ce_expr(c); cc_expect(c, TK_RPAREN, "')'"); }
  else if (cc_eat(c, TK_MINUS)) { res = (i64)(0ULL - (u64)cc_ce_pri(c)); }
  else if (cc_eat(c, TK_PLUS))  { res = cc_ce_pri(c); }
  else if (cc_eat(c, TK_TILDE)) { res = (i64)(~(u64)cc_ce_pri(c)); }
  else if (cc_eat(c, TK_BANG))  { res = !cc_ce_pri(c); }
  else { cc_err(c, cc_pk(c)->line, "expected constant expression"); }
  c->depth--;
  return res;
}
static i64 cc_ce_mul(CcCtx *c) {
  i64 v = cc_ce_pri(c);
  for (;;) {
    if (cc_eat(c, TK_STAR)) v = (i64)((u64)v * (u64)cc_ce_pri(c));
    else if (cc_eat(c, TK_SLASH)) {
      i64 r = cc_ce_pri(c);
      if (c->err) return 0;
      if (!r) { cc_err(c, cc_pk(c)->line, "division by zero"); return 0; }
      if (v == (-9223372036854775807LL - 1LL) && r == -1) { cc_err(c, cc_pk(c)->line, "division overflow"); return 0; }
      v /= r;
    } else if (cc_eat(c, TK_PCT)) {
      i64 r = cc_ce_pri(c);
      if (c->err) return 0;
      if (!r) { cc_err(c, cc_pk(c)->line, "modulo by zero"); return 0; }
      if (v == (-9223372036854775807LL - 1LL) && r == -1) { cc_err(c, cc_pk(c)->line, "modulo overflow"); return 0; }
      v %= r;
    } else break;
  }
  return v;
}
static i64 cc_ce_add(CcCtx *c) {
  i64 v = cc_ce_mul(c);
  for (;;) {
    if (cc_eat(c, TK_PLUS)) v = (i64)((u64)v + (u64)cc_ce_mul(c));
    else if (cc_eat(c, TK_MINUS)) v = (i64)((u64)v - (u64)cc_ce_mul(c));
    else break;
  }
  return v;
}
static i64 cc_ce_sh(CcCtx *c) {
  i64 v = cc_ce_add(c);
  for (;;) {
    if (cc_eat(c, TK_SHL)) v = (i64)((u64)v << ((u64)cc_ce_add(c) & 63ULL));
    else if (cc_eat(c, TK_SHR)) {
      int sh = (int)((u64)cc_ce_add(c) & 63ULL);
      v = (v < 0 && sh > 0) ? (i64)(~((~(u64)v) >> sh)) : (i64)((u64)v >> sh);
    } else break;
  }
  return v;
}
static i64 cc_ce_expr(CcCtx *c) {
  i64 v = cc_ce_sh(c);
  for (;;) {
    if (cc_eat(c, TK_AMP)) v = (i64)((u64)v & (u64)cc_ce_sh(c));
    else if (cc_eat(c, TK_CARET)) v = (i64)((u64)v ^ (u64)cc_ce_sh(c));
    else if (cc_eat(c, TK_PIPE)) v = (i64)((u64)v | (u64)cc_ce_sh(c));
    else break;
  }
  return v;
}
static i64 cc_parse_const_expr(CcCtx *c) { return cc_ce_expr(c); }

/* ---- Expression Codegen (returns result type; leaves value in rax) ------- */
static int cc_expr(CcCtx *c);
static int cc_assign(CcCtx *c);
static int cc_unary(CcCtx *c);

/* Helper to emit call arguments right-to-left on stack and invoke fn */
static int cc_emit_call_args(CcCtx *c, int fn_id, int is_indirect, int ind_ret_type) {
  int call_ln = cc_pk(c)->line;
  int nargs = 0;
  if (!cc_at(c, TK_RPAREN)) {
    for (;;) {
      (void)cc_assign(c);
      cc_emit_push_rax(c);
      nargs++;
      if (!cc_eat(c, TK_COMMA)) break;
    }
  }
  cc_expect(c, TK_RPAREN, "')'");
  if (!c->err && !is_indirect && c->funcs[fn_id].nparams >= 0) {
    int np = c->funcs[fn_id].nparams;
    if (nargs < np) {
      cc_err(c, call_ln, "too few arguments to function '%s'", c->funcs[fn_id].name);
      return c->funcs[fn_id].ret_type;
    }
    if (!c->funcs[fn_id].is_vararg && nargs > np) {
      cc_err(c, call_ln, "too many arguments to function '%s'", c->funcs[fn_id].name);
      return c->funcs[fn_id].ret_type;
    }
  }
  for (int i = 0; i < nargs / 2; i++) {
    int lo = i * 8, hi = (nargs - 1 - i) * 8;
    cc_tx4(c, 0x48, 0x8B, 0x84, 0x24); cc_tx32(c, (u32)lo);
    cc_tx4(c, 0x48, 0x8B, 0x8C, 0x24); cc_tx32(c, (u32)hi);
    cc_tx4(c, 0x48, 0x89, 0x8C, 0x24); cc_tx32(c, (u32)lo);
    cc_tx4(c, 0x48, 0x89, 0x84, 0x24); cc_tx32(c, (u32)hi);
  }
  c->lv_kind = 0; c->lv_arr_sz = 0;
  if (is_indirect) {
    cc_tx4(c, 0x48, 0x8B, 0x84, 0x24); cc_tx32(c, (u32)(nargs * 8));
    cc_tx2(c, 0xFF, 0xD0); /* call rax */
    cc_emit_add_rsp(c, (u32)((nargs + 1) * 8));
    return ind_ret_type;
  } else {
    cc_tx1(c, 0xE8);
    cc_add_fix(c, FIX_CALL, c->text_len, (uz)fn_id);
    cc_tx32(c, 0);
    cc_emit_add_rsp(c, (u32)(nargs * 8));
    return c->funcs[fn_id].ret_type;
  }
}

static int cc_emit_inc_dec(CcCtx *c, int is_inc, int is_post, int t) {
  int step = cc_t_is_deref_ptr(t) ? cc_type_size(c, cc_t_ptr_dec(t)) : 1;
  if (step < 1) step = 1;
  cc_emit_mov_rcx_rax(c); /* rcx = addr */
  cc_emit_load(c, t);     /* rax = old */
  if (is_post) { cc_emit_push_rax(c); } /* save old */
  if (is_inc) { cc_tx2(c, 0x48, 0x05); cc_tx32(c, (u32)step); }
  else        { cc_tx2(c, 0x48, 0x2D); cc_tx32(c, (u32)step); }
  cc_emit_store(c, t);
  if (is_post) { cc_emit_pop_rax(c); }
  else         { cc_emit_cast(c, t); }
  c->lv_kind = 0; c->lv_arr_sz = 0;
  return t;
}

static int cc_primary(CcCtx *c) {
  if (c->err) return CCT_I64;
  c->lv_kind = 0; c->lv_arr_sz = 0;
  if (cc_at(c, TK_NUM)) {
    i64 v = cc_pk(c)->num; int nt = cc_pk(c)->num_type; c->tpos++;
    cc_emit_mov_rax_i64(c, v);
    return nt;
  }
  if (cc_at(c, TK_STR)) {
    uz slen = cc_pk(c)->slen;
    uz ro_off = cc_ro_add(c, cc_pk(c)->s, slen);
    c->tpos++;
    cc_tx2(c, 0x48, 0xB8);
    cc_add_fix(c, FIX_RO_ABS64, c->text_len, ro_off);
    cc_tx64(c, 0);
    c->lv_end = c->text_len;
    c->lv_arr_sz = (int)(slen + 1u);
    return cc_t_mk(CCT_I8, 1); /* char * */
  }
  if (cc_eat(c, TK_LPAREN)) {
    int t = cc_expr(c);
    cc_expect(c, TK_RPAREN, "')'");
    return t;
  }
  if (cc_at(c, TK_ID)) {
    cstr nm = cc_pk(c)->s; int ln = cc_pk(c)->line;
    int li = cc_find_loc(c, nm);
    int gi = (li < 0) ? cc_find_glob(c, nm) : -1;
    i64 ev = 0;
    if (li < 0 && gi < 0 && cc_find_enum(c, nm, &ev)) {
      c->tpos++;
      cc_emit_mov_rax_i64(c, ev);
      return (ev >= -2147483648LL && ev <= 2147483647LL) ? CCT_I32 : CCT_I64;
    }
    if (li < 0 && gi < 0) {
      int fi = cc_find_func(c, nm);
      if (fi >= 0 || c->toks[c->tpos + 1].kind == TK_LPAREN) {
        c->tpos++;
        if (fi < 0) fi = cc_get_or_add_func(c, nm, CCT_I64);
        if (cc_eat(c, TK_LPAREN)) {
          return cc_emit_call_args(c, fi, 0, CCT_I64);
        }
        /* Function pointer value preserving declared return type */
        cc_tx2(c, 0x48, 0xB8);
        cc_add_fix(c, FIX_FUNC_ABS64, c->text_len, (uz)fi);
        cc_tx64(c, 0);
        return cc_mk_fnptr(c->funcs[fi].ret_type, 0);
      }
      cc_err(c, ln, "undeclared identifier '%s'", nm);
      return CCT_I64;
    }
    /* Local or global variable (possibly array or struct) */
    c->tpos++;
    int t, arr_len;
    if (li >= 0) {
      cc_emit_lea_rbp(c, c->locs[li].rbp_off);
      t = c->locs[li].type; arr_len = c->locs[li].arr_len;
    } else {
      cc_tx2(c, 0x48, 0xB8);
      cc_add_fix(c, c->globs[gi].is_data ? FIX_DA_ABS64 : FIX_BSS_ABS64, c->text_len, c->globs[gi].off);
      cc_tx64(c, 0);
      t = c->globs[gi].type; arr_len = c->globs[gi].arr_len;
    }
    if (arr_len > 0) {
      c->lv_kind = 2; c->lv_t = t; c->lv_tx = c->text_len; c->lv_end = c->text_len;
      c->lv_arr_sz = cc_type_size(c, t) * arr_len;
      return cc_t_ptr_inc(t);
    }
    uz pre = c->text_len;
    if (!cc_t_is_struct_val(t)) cc_emit_load(c, t);
    c->lv_kind = 1; c->lv_t = t; c->lv_tx = pre; c->lv_end = c->text_len;
    return t;
  }
  cc_err(c, cc_pk(c)->line, "unexpected token in expression");
  return CCT_I64;
}

static int cc_postfix(CcCtx *c) {
  int t = cc_primary(c);
  if (c->err) return t;
  for (;;) {
    if (cc_eat(c, TK_LBRACK)) {
      if (!cc_t_is_deref_ptr(t)) { cc_err(c, cc_pk(c)->line, "subscript on non-pointer"); return CCT_I64; }
      int elem_t = cc_t_ptr_dec(t);
      int esz = cc_type_size(c, elem_t); if (esz < 1) esz = 1;
      cc_emit_push_rax(c);
      (void)cc_expr(c);
      cc_expect(c, TK_RBRACK, "']'");
      cc_emit_mov_rcx_rax(c);
      cc_emit_pop_rax(c);
      if (esz > 1) { cc_tx3(c, 0x48, 0x69, 0xC9); cc_tx32(c, (u32)esz); }
      cc_tx3(c, 0x48, 0x01, 0xC8);
      uz pre = c->text_len;
      if (!cc_t_is_struct_val(elem_t)) cc_emit_load(c, elem_t);
      c->lv_kind = 1; c->lv_t = elem_t; c->lv_tx = pre; c->lv_end = c->text_len; c->lv_arr_sz = 0;
      t = elem_t;
    } else if (cc_at(c, TK_DOT) || cc_at(c, TK_ARROW)) {
      int is_ar = cc_at(c, TK_ARROW); c->tpos++;
      if (is_ar) {
        if (cc_t_has_fnptr(t) || cc_t_ptr(t) == 0) { cc_err(c, cc_pk(c)->line, "'->' on non-pointer"); return CCT_I64; }
        t = cc_t_ptr_dec(t);
      }
      if (!cc_t_is_struct_val(t)) { cc_err(c, cc_pk(c)->line, "member access on non-struct"); return CCT_I64; }
      if (!cc_at(c, TK_ID)) { cc_err(c, cc_pk(c)->line, "expected field name"); return CCT_I64; }
      cstr fn = cc_pk(c)->s; int fln = cc_pk(c)->line; c->tpos++;
      CcStruct *st = &c->structs[cc_t_base(t) - CCT_STR_BASE];
      int fi = -1;
      for (int k = 0; k < st->nfields; k++) if (STREQ(st->fields[k].name, fn)) { fi = k; break; }
      if (fi < 0) { cc_err(c, fln, "unknown struct field '%s'", fn); return CCT_I64; }
      if (st->fields[fi].off > 0) { cc_tx2(c, 0x48, 0x05); cc_tx32(c, (u32)st->fields[fi].off); }
      int ft = st->fields[fi].type;
      int fal = st->fields[fi].arr_len;
      if (fal > 0) {
        c->lv_kind = 2; c->lv_t = ft; c->lv_tx = c->text_len; c->lv_end = c->text_len;
        c->lv_arr_sz = cc_type_size(c, ft) * fal;
        t = cc_t_ptr_inc(ft);
      } else {
        uz pre = c->text_len;
        if (!cc_t_is_struct_val(ft)) cc_emit_load(c, ft);
        c->lv_kind = 1; c->lv_t = ft; c->lv_tx = pre; c->lv_end = c->text_len; c->lv_arr_sz = 0;
        t = ft;
      }
    } else if (cc_eat(c, TK_LPAREN)) {
      /* Indirect function pointer call preserving return type */
      int rtype = cc_t_is_fnptr(t) ? cc_t_fnret(t) : ((!cc_t_has_fnptr(t) && cc_t_ptr(t) > 0) ? CCT_I64 : -1);
      if (rtype < 0) { cc_err(c, cc_pk(c)->line, "called object is not a function"); return CCT_I64; }
      cc_emit_push_rax(c);
      t = cc_emit_call_args(c, 0, 1, rtype);
    } else if (cc_at(c, TK_INC) || cc_at(c, TK_DEC)) {
      int is_inc = cc_at(c, TK_INC); c->tpos++;
      if (c->lv_kind == 2 && c->lv_end == c->text_len) { cc_err(c, cc_pk(c)->line, "cannot increment array"); return CCT_I64; }
      if (c->lv_kind != 1 || c->lv_end != c->text_len || cc_t_is_struct_val(c->lv_t)) {
        cc_err(c, cc_pk(c)->line, "invalid increment target"); return CCT_I64;
      }
      c->text_len = c->lv_tx;
      t = cc_emit_inc_dec(c, is_inc, 1, c->lv_t);
    } else {
      break;
    }
  }
  return t;
}

static int cc_unary(CcCtx *c) {
  if (c->err) return CCT_I64;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "expression nesting depth exceeded"); return CCT_I64; }
  int res;
  if (cc_at(c, TK_LPAREN) && cc_is_type_start(c, c->tpos + 1)) {
    c->tpos++;
    int dt = cc_parse_type_name(c);
    cc_expect(c, TK_RPAREN, "')'");
    (void)cc_unary(c);
    cc_emit_cast(c, dt);
    c->lv_kind = 0; c->lv_arr_sz = 0;
    res = dt;
  } else if (cc_eat(c, TK_SIZEOF)) {
    int sz = 0;
    if (cc_at(c, TK_LPAREN) && cc_is_type_start(c, c->tpos + 1)) {
      c->tpos++;
      int dt = cc_parse_type_name(c);
      cc_expect(c, TK_RPAREN, "')'");
      sz = cc_type_size(c, dt);
    } else {
      int has_p = cc_eat(c, TK_LPAREN);
      uz stx = c->text_len, sro = c->ro_len; int sfx = c->nfixs;
      c->lv_kind = 0; c->lv_arr_sz = 0;
      int et = has_p ? cc_expr(c) : cc_unary(c);
      if (has_p) cc_expect(c, TK_RPAREN, "')'");
      if (!c->err) {
        if (c->lv_arr_sz > 0 && c->lv_end == c->text_len) sz = c->lv_arr_sz;
        else sz = cc_type_size(c, et);
      }
      c->text_len = stx; c->nfixs = sfx; c->ro_len = sro; /* discard emitted code & rodata */
    }
    cc_emit_mov_rax_i64(c, (i64)sz);
    c->lv_kind = 0; c->lv_arr_sz = 0;
    res = CCT_U64;
  } else if (cc_eat(c, TK_PLUS)) {
    res = cc_promote(cc_unary(c));
    c->lv_kind = 0; c->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_MINUS)) {
    res = cc_promote(cc_unary(c));
    if (res == CCT_U32) { cc_tx2(c, 0xF7, 0xD8); } /* neg eax (zero-extends to rax) */
    else if (res == CCT_I32) { cc_tx3(c, 0x48, 0xF7, 0xD8); cc_tx3(c, 0x48, 0x63, 0xC0); }
    else { cc_tx3(c, 0x48, 0xF7, 0xD8); }
    c->lv_kind = 0; c->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_TILDE)) {
    res = cc_promote(cc_unary(c));
    if (res == CCT_U32) { cc_tx2(c, 0xF7, 0xD0); } /* not eax (zero-extends to rax) */
    else if (res == CCT_I32) { cc_tx3(c, 0x48, 0xF7, 0xD0); cc_tx3(c, 0x48, 0x63, 0xC0); }
    else { cc_tx3(c, 0x48, 0xF7, 0xD0); }
    c->lv_kind = 0; c->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_BANG)) {
    (void)cc_unary(c);
    cc_tx3(c, 0x48, 0x85, 0xC0); /* test rax, rax */
    cc_tx3(c, 0x0F, 0x94, 0xC0); /* sete al */
    cc_tx3(c, 0x0F, 0xB6, 0xC0); /* movzx eax, al */
    c->lv_kind = 0; c->lv_arr_sz = 0;
    res = CCT_I32;
  } else if (cc_eat(c, TK_AMP)) {
    if (cc_at(c, TK_ID) && cc_find_loc(c, cc_pk(c)->s) < 0 && cc_find_glob(c, cc_pk(c)->s) < 0 && cc_find_func(c, cc_pk(c)->s) >= 0) {
      int fi = cc_find_func(c, cc_pk(c)->s); c->tpos++;
      cc_tx2(c, 0x48, 0xB8);
      cc_add_fix(c, FIX_FUNC_ABS64, c->text_len, (uz)fi);
      cc_tx64(c, 0);
      res = cc_mk_fnptr(c->funcs[fi].ret_type, 0);
    } else {
      c->lv_kind = 0; c->lv_arr_sz = 0;
      int et = cc_unary(c);
      if (c->err) res = CCT_I64;
      else if (c->lv_kind == 1 && c->lv_end == c->text_len) {
        c->text_len = c->lv_tx;
        res = cc_t_ptr_inc(c->lv_t);
      } else if (c->lv_kind == 2 && c->lv_end == c->text_len) {
        res = et;
      } else {
        cc_err(c, cc_pk(c)->line, "cannot take address of non-lvalue"); res = CCT_I64;
      }
    }
    c->lv_kind = 0; c->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_STAR)) {
    int pt = cc_unary(c);
    if (c->err) res = CCT_I64;
    else if (cc_t_is_fnptr(pt)) {
      /* Dereferencing a direct function pointer is a no-op in C */
      c->lv_kind = 0; c->lv_arr_sz = 0;
      res = pt;
    } else if (!cc_t_is_deref_ptr(pt)) {
      cc_err(c, cc_pk(c)->line, "cannot dereference non-pointer"); res = CCT_I64;
    } else {
      int dt = cc_t_ptr_dec(pt);
      uz pre = c->text_len;
      if (!cc_t_is_struct_val(dt)) cc_emit_load(c, dt);
      c->lv_kind = 1; c->lv_t = dt; c->lv_tx = pre; c->lv_end = c->text_len; c->lv_arr_sz = 0;
      res = dt;
    }
  } else if (cc_at(c, TK_INC) || cc_at(c, TK_DEC)) {
    int is_inc = cc_at(c, TK_INC); c->tpos++;
    c->lv_kind = 0; c->lv_arr_sz = 0;
    (void)cc_unary(c);
    if (c->err) res = CCT_I64;
    else if (c->lv_kind == 2 && c->lv_end == c->text_len) { cc_err(c, cc_pk(c)->line, "cannot increment array"); res = CCT_I64; }
    else if (c->lv_kind != 1 || c->lv_end != c->text_len || cc_t_is_struct_val(c->lv_t)) {
      cc_err(c, cc_pk(c)->line, "invalid increment target"); res = CCT_I64;
    } else {
      c->text_len = c->lv_tx;
      res = cc_emit_inc_dec(c, is_inc, 0, c->lv_t);
    }
  } else {
    res = cc_postfix(c);
  }
  c->depth--;
  return res;
}

static int cc_mul(CcCtx *c) {
  int lt = cc_unary(c);
  for (;;) {
    int op = cc_pk(c)->kind;
    if (op != TK_STAR && op != TK_SLASH && op != TK_PCT) break;
    c->tpos++;
    cc_emit_push_rax(c);
    int rt = cc_unary(c);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) {
      if (cc_promote(lt) != CCT_U32) cc_tx2(c, 0x89, 0xC0); /* mov eax, eax */
      if (cc_promote(rt) != CCT_U32) cc_tx2(c, 0x89, 0xC9); /* mov ecx, ecx */
      if (op == TK_STAR) { cc_tx3(c, 0x0F, 0xAF, 0xC1); }  /* imul eax, ecx */
      else {
        cc_tx2(c, 0x31, 0xD2);       /* xor edx, edx */
        cc_tx2(c, 0xF7, 0xF1);       /* div ecx */
        if (op == TK_PCT) cc_tx2(c, 0x89, 0xD0); /* mov eax, edx */
      }
    } else if (ct == CCT_U64) {
      if (op == TK_STAR) { cc_tx4(c, 0x48, 0x0F, 0xAF, 0xC1); }
      else {
        cc_tx2(c, 0x31, 0xD2);
        cc_tx3(c, 0x48, 0xF7, 0xF1);
        if (op == TK_PCT) cc_tx3(c, 0x48, 0x89, 0xD0);
      }
    } else {
      if (op == TK_STAR) { cc_tx4(c, 0x48, 0x0F, 0xAF, 0xC1); }
      else {
        cc_tx2(c, 0x48, 0x99);
        cc_tx3(c, 0x48, 0xF7, 0xF9);
        if (op == TK_PCT) cc_tx3(c, 0x48, 0x89, 0xD0);
      }
      if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); /* movsxd rax, eax */
    }
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = ct;
  }
  return lt;
}

static int cc_add(CcCtx *c) {
  int lt = cc_mul(c);
  for (;;) {
    int op = cc_pk(c)->kind;
    if (op != TK_PLUS && op != TK_MINUS) break;
    c->tpos++;
    cc_emit_push_rax(c);
    int rt = cc_mul(c);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    int lp = cc_t_is_deref_ptr(lt);
    int rp = cc_t_is_deref_ptr(rt);
    if (op == TK_PLUS) {
      if (lp && !rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        if (sz > 1) { cc_tx3(c, 0x48, 0x69, 0xC9); cc_tx32(c, (u32)sz); }
        cc_tx3(c, 0x48, 0x01, 0xC8);
      } else if (rp && !lp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(rt));
        if (sz > 1) { cc_tx3(c, 0x48, 0x69, 0xC0); cc_tx32(c, (u32)sz); }
        cc_tx3(c, 0x48, 0x01, 0xC8);
        lt = rt;
      } else {
        int ct = cc_common_type(lt, rt);
        if (ct == CCT_U32) { cc_tx2(c, 0x01, 0xC8); } /* add eax, ecx */
        else { cc_tx3(c, 0x48, 0x01, 0xC8); if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); }
        lt = ct;
      }
    } else {
      if (lp && !rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        if (sz > 1) { cc_tx3(c, 0x48, 0x69, 0xC9); cc_tx32(c, (u32)sz); }
        cc_tx3(c, 0x48, 0x29, 0xC8);
      } else if (lp && rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        cc_tx3(c, 0x48, 0x29, 0xC8);
        if (sz > 1) {
          cc_tx3(c, 0x48, 0xC7, 0xC1); cc_tx32(c, (u32)sz);
          cc_tx2(c, 0x48, 0x99); cc_tx3(c, 0x48, 0xF7, 0xF9);
        }
        lt = CCT_I64;
      } else {
        int ct = cc_common_type(lt, rt);
        if (ct == CCT_U32) { cc_tx2(c, 0x29, 0xC8); } /* sub eax, ecx */
        else { cc_tx3(c, 0x48, 0x29, 0xC8); if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); }
        lt = ct;
      }
    }
    c->lv_kind = 0; c->lv_arr_sz = 0;
  }
  return lt;
}

static int cc_shift(CcCtx *c) {
  int lt = cc_add(c);
  for (;;) {
    int op = cc_pk(c)->kind;
    if (op != TK_SHL && op != TK_SHR) break;
    c->tpos++;
    cc_emit_push_rax(c);
    (void)cc_add(c);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    int plt = cc_promote(lt);
    if (plt == CCT_U32) {
      if (op == TK_SHL) cc_tx2(c, 0xD3, 0xE0); /* shl eax, cl */
      else              cc_tx2(c, 0xD3, 0xE8); /* shr eax, cl */
    } else if (plt == CCT_I32) {
      if (op == TK_SHL) cc_tx2(c, 0xD3, 0xE0);
      else              cc_tx2(c, 0xD3, 0xF8); /* sar eax, cl */
      cc_tx3(c, 0x48, 0x63, 0xC0);             /* movsxd rax, eax */
    } else if (plt == CCT_U64 || cc_t_is_ptr_like(plt)) {
      if (op == TK_SHL) cc_tx3(c, 0x48, 0xD3, 0xE0);
      else              cc_tx3(c, 0x48, 0xD3, 0xE8);
    } else {
      if (op == TK_SHL) cc_tx3(c, 0x48, 0xD3, 0xE0);
      else              cc_tx3(c, 0x48, 0xD3, 0xF8);
    }
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = plt;
  }
  return lt;
}

static int cc_rel(CcCtx *c) {
  int lt = cc_shift(c);
  for (;;) {
    int op = cc_pk(c)->kind;
    if (op != TK_LT && op != TK_LE && op != TK_GT && op != TK_GE) break;
    c->tpos++;
    cc_emit_push_rax(c);
    int rt = cc_shift(c);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    int uns = (ct == CCT_U32 || ct == CCT_U64);
    if (ct == CCT_U32) cc_tx2(c, 0x39, 0xC8);       /* cmp eax, ecx */
    else               cc_tx3(c, 0x48, 0x39, 0xC8); /* cmp rax, rcx */
    u8 cc_op = 0x9C;
    if (op == TK_LT) cc_op = uns ? 0x92 : 0x9C;
    else if (op == TK_LE) cc_op = uns ? 0x96 : 0x9E;
    else if (op == TK_GT) cc_op = uns ? 0x97 : 0x9F;
    else if (op == TK_GE) cc_op = uns ? 0x93 : 0x9D;
    cc_tx3(c, 0x0F, cc_op, 0xC0);
    cc_tx3(c, 0x0F, 0xB6, 0xC0);
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = CCT_I32;
  }
  return lt;
}

static int cc_eq(CcCtx *c) {
  int lt = cc_rel(c);
  for (;;) {
    int op = cc_pk(c)->kind;
    if (op != TK_EQ && op != TK_NE) break;
    c->tpos++;
    cc_emit_push_rax(c);
    int rt = cc_rel(c);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) cc_tx2(c, 0x39, 0xC8);       /* cmp eax, ecx */
    else               cc_tx3(c, 0x48, 0x39, 0xC8); /* cmp rax, rcx */
    cc_tx3(c, 0x0F, op == TK_EQ ? 0x94 : 0x95, 0xC0);
    cc_tx3(c, 0x0F, 0xB6, 0xC0);
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = CCT_I32;
  }
  return lt;
}

static int cc_band(CcCtx *c) {
  int lt = cc_eq(c);
  while (cc_eat(c, TK_AMP)) {
    cc_emit_push_rax(c); int rt = cc_eq(c); cc_emit_mov_rcx_rax(c); cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) { cc_tx2(c, 0x21, 0xC8); }
    else { cc_tx3(c, 0x48, 0x21, 0xC8); if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); }
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = ct;
  }
  return lt;
}
static int cc_bxor(CcCtx *c) {
  int lt = cc_band(c);
  while (cc_eat(c, TK_CARET)) {
    cc_emit_push_rax(c); int rt = cc_band(c); cc_emit_mov_rcx_rax(c); cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) { cc_tx2(c, 0x31, 0xC8); }
    else { cc_tx3(c, 0x48, 0x31, 0xC8); if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); }
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = ct;
  }
  return lt;
}
static int cc_bor(CcCtx *c) {
  int lt = cc_bxor(c);
  while (cc_eat(c, TK_PIPE)) {
    cc_emit_push_rax(c); int rt = cc_bxor(c); cc_emit_mov_rcx_rax(c); cc_emit_pop_rax(c);
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) { cc_tx2(c, 0x09, 0xC8); }
    else { cc_tx3(c, 0x48, 0x09, 0xC8); if (ct == CCT_I32) cc_tx3(c, 0x48, 0x63, 0xC0); }
    c->lv_kind = 0; c->lv_arr_sz = 0;
    lt = ct;
  }
  return lt;
}
static int cc_land(CcCtx *c) {
  int lt = cc_bor(c);
  if (!cc_at(c, TK_LAND)) return lt;
  uz *falses = NULL; int nf = 0, fcap = 0;
  while (cc_eat(c, TK_LAND)) {
    if (nf >= fcap) { fcap = fcap ? fcap * 2 : 16; falses = (uz *)xrealloc(falses, (uz)fcap * sizeof(uz)); }
    falses[nf++] = cc_emit_jz(c);
    (void)cc_bor(c);
  }
  if (nf >= fcap) { fcap = fcap ? fcap * 2 : 16; falses = (uz *)xrealloc(falses, (uz)fcap * sizeof(uz)); }
  falses[nf++] = cc_emit_jz(c);
  cc_emit_mov_rax_i64(c, 1);
  uz jend = cc_emit_jmp(c);
  uz flbl = c->text_len;
  for (int i = 0; i < nf; i++) cc_patch_rel32(c, falses[i], flbl);
  free(falses);
  cc_emit_mov_rax_i64(c, 0);
  cc_patch_rel32(c, jend, c->text_len);
  c->lv_kind = 0; c->lv_arr_sz = 0;
  return CCT_I32;
}
static int cc_lor(CcCtx *c) {
  int lt = cc_land(c);
  if (!cc_at(c, TK_LOR)) return lt;
  uz *trues = NULL; int nt = 0, tcap = 0;
  while (cc_eat(c, TK_LOR)) {
    if (nt >= tcap) { tcap = tcap ? tcap * 2 : 16; trues = (uz *)xrealloc(trues, (uz)tcap * sizeof(uz)); }
    trues[nt++] = cc_emit_jnz(c);
    (void)cc_land(c);
  }
  if (nt >= tcap) { tcap = tcap ? tcap * 2 : 16; trues = (uz *)xrealloc(trues, (uz)tcap * sizeof(uz)); }
  trues[nt++] = cc_emit_jnz(c);
  cc_emit_mov_rax_i64(c, 0);
  uz jend = cc_emit_jmp(c);
  uz tlbl = c->text_len;
  for (int i = 0; i < nt; i++) cc_patch_rel32(c, trues[i], tlbl);
  free(trues);
  cc_emit_mov_rax_i64(c, 1);
  cc_patch_rel32(c, jend, c->text_len);
  c->lv_kind = 0; c->lv_arr_sz = 0;
  return CCT_I32;
}
static int cc_ternary(CcCtx *c) {
  int t = cc_lor(c);
  if (!cc_eat(c, TK_QMARK)) return t;
  uz jf = cc_emit_jz(c);
  int t1 = cc_expr(c);
  cc_expect(c, TK_COLON, "':'");
  uz je = cc_emit_jmp(c);
  cc_patch_rel32(c, jf, c->text_len);
  int t2 = cc_ternary(c);
  cc_patch_rel32(c, je, c->text_len);
  c->lv_kind = 0; c->lv_arr_sz = 0;
  if (cc_t_is_ptr_like(t1) || cc_t_is_struct_val(t1)) return t1;
  if (cc_t_is_ptr_like(t2) || cc_t_is_struct_val(t2)) return t2;
  int ct = cc_common_type(t1, t2);
  if (ct == CCT_U32) cc_tx2(c, 0x89, 0xC0); /* mov eax, eax (maintain CCT_U32 zero-ext invariant) */
  return ct;
}

static int cc_is_assign_op(int k) {
  return k == TK_ASSIGN || k == TK_ADDEQ || k == TK_SUBEQ || k == TK_MULEQ ||
         k == TK_DIVEQ || k == TK_MODEQ || k == TK_ANDEQ || k == TK_OREQ ||
         k == TK_XOREQ || k == TK_SHLEQ || k == TK_SHREQ;
}

static int cc_assign(CcCtx *c) {
  int t = cc_ternary(c);
  if (c->err || !cc_is_assign_op(cc_pk(c)->kind)) return t;
  int op = cc_pk(c)->kind;
  if (c->lv_kind == 2 && c->lv_end == c->text_len) { cc_err(c, cc_pk(c)->line, "cannot assign to array"); return t; }
  if (c->lv_kind != 1 || c->lv_end != c->text_len) { cc_err(c, cc_pk(c)->line, "invalid assignment target"); return t; }
  int lt = c->lv_t;
  c->text_len = c->lv_tx; /* erase trailing load; exact lvalue address is now in rax */
  c->lv_kind = 0; c->lv_arr_sz = 0;
  c->tpos++; /* consume assignment op */
  cc_emit_push_rax(c); /* push LHS addr */
  if (op == TK_ASSIGN) {
    (void)cc_assign(c);
    cc_emit_pop_rcx(c);
    cc_emit_store(c, lt);
    cc_emit_cast(c, lt);
    c->lv_kind = 0; c->lv_arr_sz = 0;
    return lt;
  }
  if (cc_t_is_struct_val(lt)) { cc_err(c, cc_pk(c)->line, "invalid compound assignment on struct"); return lt; }
  /* Compound assignment: load LHS, eval RHS, apply op, store, cast return */
  cc_emit_load(c, lt);
  cc_emit_push_rax(c); /* push LHS val */
  int rt = cc_assign(c);
  cc_emit_mov_rcx_rax(c); /* rcx = RHS */
  cc_emit_pop_rax(c);     /* rax = LHS val */
  int lp = cc_t_is_deref_ptr(lt);
  if (op == TK_ADDEQ) {
    if (lp) {
      int sz = cc_type_size(c, cc_t_ptr_dec(lt));
      if (sz > 1) { cc_tx3(c, 0x48, 0x69, 0xC9); cc_tx32(c, (u32)sz); }
    }
    cc_tx3(c, 0x48, 0x01, 0xC8);
  } else if (op == TK_SUBEQ) {
    if (lp) {
      int sz = cc_type_size(c, cc_t_ptr_dec(lt));
      if (sz > 1) { cc_tx3(c, 0x48, 0x69, 0xC9); cc_tx32(c, (u32)sz); }
    }
    cc_tx3(c, 0x48, 0x29, 0xC8);
  } else if (op == TK_MULEQ) { cc_tx4(c, 0x48, 0x0F, 0xAF, 0xC1); }
  else if (op == TK_DIVEQ || op == TK_MODEQ) {
    int ct = cc_common_type(lt, rt);
    if (ct == CCT_U32) {
      if (cc_promote(lt) != CCT_U32) cc_tx2(c, 0x89, 0xC0);
      if (cc_promote(rt) != CCT_U32) cc_tx2(c, 0x89, 0xC9);
      cc_tx2(c, 0x31, 0xD2); cc_tx2(c, 0xF7, 0xF1);
      if (op == TK_MODEQ) cc_tx2(c, 0x89, 0xD0);
    } else if (ct == CCT_U64) {
      cc_tx2(c, 0x31, 0xD2); cc_tx3(c, 0x48, 0xF7, 0xF1);
      if (op == TK_MODEQ) cc_tx3(c, 0x48, 0x89, 0xD0);
    } else {
      cc_tx2(c, 0x48, 0x99); cc_tx3(c, 0x48, 0xF7, 0xF9);
      if (op == TK_MODEQ) cc_tx3(c, 0x48, 0x89, 0xD0);
    }
  } else if (op == TK_ANDEQ) { cc_tx3(c, 0x48, 0x21, 0xC8); }
  else if (op == TK_OREQ)    { cc_tx3(c, 0x48, 0x09, 0xC8); }
  else if (op == TK_XOREQ)   { cc_tx3(c, 0x48, 0x31, 0xC8); }
  else if (op == TK_SHLEQ)   { cc_tx3(c, 0x48, 0xD3, 0xE0); }
  else if (op == TK_SHREQ) {
    int plt = cc_promote(lt);
    if (plt == CCT_U32) cc_tx2(c, 0xD3, 0xE8);
    else if (plt == CCT_U64 || cc_t_is_ptr_like(plt)) cc_tx3(c, 0x48, 0xD3, 0xE8);
    else cc_tx3(c, 0x48, 0xD3, 0xF8);
  }
  cc_emit_pop_rcx(c); /* rcx = LHS addr */
  cc_emit_store(c, lt);
  cc_emit_cast(c, lt);
  c->lv_kind = 0; c->lv_arr_sz = 0;
  return lt;
}

static int cc_expr(CcCtx *c) {
  int t = cc_assign(c);
  while (cc_eat(c, TK_COMMA)) {
    t = cc_assign(c);
    c->lv_kind = 0; c->lv_arr_sz = 0;
  }
  return t;
}

/* ---- Statements & Declarations ------------------------------------------- */
static void cc_push_brk_scope(CcCtx *c) {
  if (c->brk_sp >= 64) { cc_err(c, cc_pk(c)->line, "loop/switch nesting too deep"); return; }
  c->brk_base[c->brk_sp++] = c->brk_n;
}
static void cc_pop_brk_scope(CcCtx *c, uz target) {
  if (c->brk_sp <= 0) return;
  int base = c->brk_base[--c->brk_sp];
  for (int i = base; i < c->brk_n; i++) cc_patch_rel32(c, c->brk_offs[i], target);
  c->brk_n = base;
}
static void cc_add_brk(CcCtx *c, uz off) {
  if (c->brk_n >= c->brk_cap) { c->brk_cap = c->brk_cap ? c->brk_cap * 2 : 32; c->brk_offs = (uz *)xrealloc(c->brk_offs, (uz)c->brk_cap * sizeof(uz)); }
  c->brk_offs[c->brk_n++] = off;
}
static void cc_push_cnt_scope(CcCtx *c) {
  if (c->cnt_sp >= 64) { cc_err(c, cc_pk(c)->line, "loop nesting too deep"); return; }
  c->cnt_base[c->cnt_sp++] = c->cnt_n;
}
static void cc_pop_cnt_scope(CcCtx *c, uz target) {
  if (c->cnt_sp <= 0) return;
  int base = c->cnt_base[--c->cnt_sp];
  for (int i = base; i < c->cnt_n; i++) cc_patch_rel32(c, c->cnt_offs[i], target);
  c->cnt_n = base;
}
static void cc_add_cnt(CcCtx *c, uz off) {
  if (c->cnt_n >= c->cnt_cap) { c->cnt_cap = c->cnt_cap ? c->cnt_cap * 2 : 32; c->cnt_offs = (uz *)xrealloc(c->cnt_offs, (uz)c->cnt_cap * sizeof(uz)); }
  c->cnt_offs[c->cnt_n++] = off;
}

static int cc_count_brace_init(CcCtx *c) {
  uz p = c->tpos + 1; int d = 0, cnt = 0, has_item = 0;
  while (p < c->ntoks && c->toks[p].kind != TK_EOF) {
    int k = c->toks[p].kind;
    if (k == TK_RBRACE && d == 0) { if (has_item) cnt++; break; }
    if (k == TK_LBRACE || k == TK_LPAREN || k == TK_LBRACK) { d++; has_item = 1; }
    else if (k == TK_RBRACE || k == TK_RPAREN || k == TK_RBRACK) { if (d > 0) d--; }
    else if (k == TK_COMMA && d == 0) { if (has_item) cnt++; has_item = 0; }
    else has_item = 1;
    p++;
  }
  return cnt > 0 ? cnt : 1;
}

static void cc_parse_local_decl(CcCtx *c) {
  for (uz q = c->tpos; q < c->ntoks; q++) {
    int qk = c->toks[q].kind;
    if (qk == TK_STATIC) {
      cc_err(c, c->toks[q].line, "static local variables are not supported");
      return;
    }
    if (qk != TK_CONST && qk != TK_EXTERN && qk != TK_VOLATILE && qk != TK_INLINE) break;
  }
  int base = cc_parse_base_type(c);
  if (cc_eat(c, TK_SEMI)) return; /* struct/enum definition only */
  do {
    char *nm = NULL; int al = 0, fp = 0;
    int t = cc_parse_declarator(c, base, &nm, &al, &fp);
    if (c->err) return;
    if (!nm) { cc_err(c, cc_pk(c)->line, "expected variable name"); return; }
    for (int li = c->nlocs - 1; li >= 0; li--) {
      if (c->locs[li].scope < c->cur_scope) break;
      if (STREQ(c->locs[li].name, nm)) {
        cc_err(c, cc_pk(c)->line, "redefinition of '%s'", nm);
        return;
      }
    }
    int sz = cc_type_size(c, t);
    if (sz <= 0) { cc_err(c, cc_pk(c)->line, "incomplete variable type"); return; }
    int has_init = cc_eat(c, TK_ASSIGN);
    if (al == -1 && has_init) {
      if (cc_at(c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8)) {
        al = (int)cc_pk(c)->slen + 1;
      } else if (cc_at(c, TK_LBRACE)) {
        al = cc_count_brace_init(c);
      }
    }
    if (al < 0) { cc_err(c, cc_pk(c)->line, "unsized local array"); return; }
    u64 tot_u = (al > 0) ? ((u64)sz * (u64)al) : (u64)sz;
    if (tot_u < 8ULL) tot_u = 8ULL;
    tot_u = (tot_u + 7ULL) & ~7ULL;
    if (tot_u > CC_MAX_OBJ_BYTES || (u64)c->cur_frame + tot_u > CC_MAX_OBJ_BYTES) {
      cc_err(c, cc_pk(c)->line, "stack frame exceeds 16 MiB limit"); return;
    }
    c->cur_frame += (int)tot_u;
    int off = -c->cur_frame;
    cc_add_loc(c, nm, t, al, off);
    if (has_init) {
      if (al > 0 && cc_at(c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8)) {
        cstr ss = cc_pk(c)->s; uz sl = cc_pk(c)->slen; c->tpos++;
        int copy_n = ((uz)al < sl) ? al : (int)sl;
        if ((u64)c->text_len + (u64)copy_n * 22ULL > (u64)CC_MAX_ELF_BYTES) {
          cc_err(c, 0, "output exceeds 4 MiB limit"); return;
        }
        for (int k = 0; k < copy_n && !c->err; k++) {
          cc_emit_lea_rbp(c, off + k);
          cc_emit_mov_rcx_rax(c);
          cc_emit_mov_rax_i64(c, (i64)(u8)ss[k]);
          cc_tx2(c, 0x88, 0x01);
        }
        if (copy_n < al && !c->err) {
          u32 rem_b = (u32)(al - copy_n);
          cc_emit_lea_rbp(c, off + copy_n);
          cc_tx3(c, 0x48, 0x89, 0xC7);        /* mov rdi, rax */
          cc_tx2(c, 0x31, 0xC0);              /* xor eax, eax */
          cc_tx1(c, 0xB9); cc_tx32(c, rem_b); /* mov ecx, rem_b */
          cc_tx1(c, 0xFC);                    /* cld */
          cc_tx2(c, 0xF3, 0xAA);              /* rep stosb */
        }
      } else if (al > 0 && cc_eat(c, TK_LBRACE)) {
        int k = 0;
        while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
          if (k < al) {
            cc_emit_lea_rbp(c, off + k * sz);
            cc_emit_push_rax(c);
            (void)cc_assign(c);
            cc_emit_pop_rcx(c);
            cc_emit_store(c, t);
          } else {
            (void)cc_assign(c);
          }
          k++;
          if (!cc_eat(c, TK_COMMA)) break;
        }
        cc_expect(c, TK_RBRACE, "'}'");
        if (k < al && !c->err) {
          u32 rem_b = (u32)((u64)(al - k) * (u64)sz);
          cc_emit_lea_rbp(c, off + k * sz);
          cc_tx3(c, 0x48, 0x89, 0xC7);        /* mov rdi, rax */
          cc_tx2(c, 0x31, 0xC0);              /* xor eax, eax */
          cc_tx1(c, 0xB9); cc_tx32(c, rem_b); /* mov ecx, rem_b */
          cc_tx1(c, 0xFC);                    /* cld */
          cc_tx2(c, 0xF3, 0xAA);              /* rep stosb */
        }
      } else {
        cc_emit_lea_rbp(c, off);
        cc_emit_push_rax(c);
        (void)cc_assign(c);
        cc_emit_pop_rcx(c);
        cc_emit_store(c, t);
      }
    }
  } while (cc_eat(c, TK_COMMA));
  cc_expect(c, TK_SEMI, "';'");
}

static void cc_stmt(CcCtx *c);
static void cc_block(CcCtx *c) {
  cc_expect(c, TK_LBRACE, "'{'");
  c->cur_scope++;
  int saved_locs = c->nlocs;
  while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
    if (cc_eat(c, TK_TYPEDEF)) {
      int b = cc_parse_base_type(c);
      char *nm = NULL; int al = 0, fp = 0;
      int t = cc_parse_declarator(c, b, &nm, &al, &fp);
      if (nm) cc_add_typedef(c, nm, t);
      cc_expect(c, TK_SEMI, "';'");
    } else if (cc_is_type_start(c, c->tpos)) {
      cc_parse_local_decl(c);
    } else {
      cc_stmt(c);
    }
  }
  cc_expect(c, TK_RBRACE, "'}'");
  while (c->nlocs > saved_locs) { free(c->locs[--c->nlocs].name); }
  c->cur_scope--;
}

static void cc_stmt(CcCtx *c) {
  if (c->err) return;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "statement nesting depth exceeded"); return; }
  if (cc_at(c, TK_LBRACE)) {
    cc_block(c);
  } else if (cc_eat(c, TK_SEMI)) {
    /* empty */
  } else if (cc_eat(c, TK_RETURN)) {
    if (!cc_at(c, TK_SEMI)) {
      (void)cc_expr(c);
      cc_emit_cast(c, c->cur_ret_type);
    } else {
      cc_emit_mov_rax_i64(c, 0);
    }
    cc_expect(c, TK_SEMI, "';'");
    cc_tx3(c, 0x48, 0x89, 0xEC); /* mov rsp, rbp */
    cc_tx1(c, 0x5D);             /* pop rbp */
    cc_tx1(c, 0xC3);             /* ret */
  } else if (cc_eat(c, TK_IF)) {
    cc_expect(c, TK_LPAREN, "'('");
    (void)cc_expr(c);
    cc_expect(c, TK_RPAREN, "')'");
    uz jf = cc_emit_jz(c);
    cc_stmt(c);
    if (cc_eat(c, TK_ELSE)) {
      uz je = cc_emit_jmp(c);
      cc_patch_rel32(c, jf, c->text_len);
      cc_stmt(c);
      cc_patch_rel32(c, je, c->text_len);
    } else {
      cc_patch_rel32(c, jf, c->text_len);
    }
  } else if (cc_eat(c, TK_WHILE)) {
    cc_push_brk_scope(c); cc_push_cnt_scope(c);
    uz top = c->text_len;
    cc_expect(c, TK_LPAREN, "'('");
    (void)cc_expr(c);
    cc_expect(c, TK_RPAREN, "')'");
    uz jout = cc_emit_jz(c);
    cc_stmt(c);
    uz jback = cc_emit_jmp(c);
    cc_patch_rel32(c, jback, top);
    cc_patch_rel32(c, jout, c->text_len);
    cc_pop_cnt_scope(c, top);
    cc_pop_brk_scope(c, c->text_len);
  } else if (cc_eat(c, TK_DO)) {
    cc_push_brk_scope(c); cc_push_cnt_scope(c);
    uz top = c->text_len;
    cc_stmt(c);
    uz cond_pos = c->text_len;
    cc_expect(c, TK_WHILE, "'while'");
    cc_expect(c, TK_LPAREN, "'('");
    (void)cc_expr(c);
    cc_expect(c, TK_RPAREN, "')'");
    cc_expect(c, TK_SEMI, "';'");
    uz jtop = cc_emit_jnz(c);
    cc_patch_rel32(c, jtop, top);
    cc_pop_cnt_scope(c, cond_pos);
    cc_pop_brk_scope(c, c->text_len);
  } else if (cc_eat(c, TK_FOR)) {
    c->cur_scope++;
    int saved_locs = c->nlocs;
    cc_expect(c, TK_LPAREN, "'('");
    if (!cc_eat(c, TK_SEMI)) {
      if (cc_is_type_start(c, c->tpos)) cc_parse_local_decl(c);
      else { (void)cc_expr(c); cc_expect(c, TK_SEMI, "';'"); }
    }
    cc_push_brk_scope(c); cc_push_cnt_scope(c);
    uz cond_pos = c->text_len;
    uz jout = 0; int has_cond = 0;
    if (!cc_at(c, TK_SEMI)) {
      has_cond = 1;
      (void)cc_expr(c);
      jout = cc_emit_jz(c);
    }
    cc_expect(c, TK_SEMI, "';'");
    uz jbody = cc_emit_jmp(c);
    uz post_pos = c->text_len;
    if (!cc_at(c, TK_RPAREN)) (void)cc_expr(c);
    cc_expect(c, TK_RPAREN, "')'");
    uz jcond = cc_emit_jmp(c);
    cc_patch_rel32(c, jcond, cond_pos);
    cc_patch_rel32(c, jbody, c->text_len);
    cc_stmt(c);
    uz jpost = cc_emit_jmp(c);
    cc_patch_rel32(c, jpost, post_pos);
    if (has_cond) cc_patch_rel32(c, jout, c->text_len);
    cc_pop_cnt_scope(c, post_pos);
    cc_pop_brk_scope(c, c->text_len);
    while (c->nlocs > saved_locs) { free(c->locs[--c->nlocs].name); }
    c->cur_scope--;
  } else if (cc_eat(c, TK_SWITCH)) {
    cc_expect(c, TK_LPAREN, "'('");
    int sw_t = cc_promote(cc_expr(c));
    cc_expect(c, TK_RPAREN, "')'");
    /* Save switch value in a hidden local slot */
    if ((u64)c->cur_frame + 8ULL > CC_MAX_OBJ_BYTES) {
      c->depth--; cc_err(c, cc_pk(c)->line, "stack frame exceeds 16 MiB limit"); return;
    }
    c->cur_frame += 8;
    int sw_off = -c->cur_frame;
    cc_emit_push_rax(c);
    cc_emit_lea_rbp(c, sw_off);
    cc_emit_mov_rcx_rax(c);
    cc_emit_pop_rax(c);
    cc_tx3(c, 0x48, 0x89, 0x01); /* mov [rcx], rax */
    uz jdisp = cc_emit_jmp(c);
    cc_push_brk_scope(c);
    cc_expect(c, TK_LBRACE, "'{'");
    i64 cvals[256]; uz coffs[256]; int ncases = 0;
    int has_def = 0; uz def_off = 0;
    while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
      if (cc_eat(c, TK_CASE)) {
        i64 cv = cc_parse_const_expr(c);
        cc_expect(c, TK_COLON, "':'");
        if (ncases >= 256) { cc_err(c, cc_pk(c)->line, "too many switch cases (limit: 256)"); break; }
        cvals[ncases] = cv; coffs[ncases] = c->text_len; ncases++;
      } else if (cc_eat(c, TK_DEFAULT)) {
        cc_expect(c, TK_COLON, "':'");
        has_def = 1; def_off = c->text_len;
      } else {
        cc_stmt(c);
      }
    }
    cc_expect(c, TK_RBRACE, "'}'");
    uz jend = cc_emit_jmp(c);
    cc_patch_rel32(c, jdisp, c->text_len);
    /* Emit switch dispatch table */
    cc_emit_lea_rbp(c, sw_off);
    cc_tx3(c, 0x48, 0x8B, 0x00); /* mov rax, [rax] */
    for (int i = 0; i < ncases; i++) {
      u64 cvu = (u64)cvals[i];
      if (sw_t == CCT_U32) cvu = (u64)(u32)cvu;
      else if (sw_t == CCT_I32) cvu = (u64)(i64)(int32_t)cvu;
      cc_tx2(c, 0x48, 0xB9); cc_tx64(c, cvu); /* movabs rcx, cval */
      if (sw_t == CCT_U32) cc_tx2(c, 0x39, 0xC8);       /* cmp eax, ecx */
      else                 cc_tx3(c, 0x48, 0x39, 0xC8); /* cmp rax, rcx */
      cc_tx2(c, 0x0F, 0x84); uz jo = c->text_len; cc_tx32(c, 0); /* je case */
      cc_patch_rel32(c, jo, coffs[i]);
    }
    if (has_def) { uz jd = cc_emit_jmp(c); cc_patch_rel32(c, jd, def_off); }
    cc_patch_rel32(c, jend, c->text_len);
    cc_pop_brk_scope(c, c->text_len);
  } else if (cc_eat(c, TK_BREAK)) {
    if (c->brk_sp <= 0) { cc_err(c, cc_pk(c)->line, "'break' outside loop/switch"); }
    else cc_add_brk(c, cc_emit_jmp(c));
    cc_expect(c, TK_SEMI, "';'");
  } else if (cc_eat(c, TK_CONTINUE)) {
    if (c->cnt_sp <= 0) { cc_err(c, cc_pk(c)->line, "'continue' outside loop"); }
    else cc_add_cnt(c, cc_emit_jmp(c));
    cc_expect(c, TK_SEMI, "';'");
  } else {
    (void)cc_expr(c);
    cc_expect(c, TK_SEMI, "';'");
  }
  c->depth--;
}

/* ---- Top-Level Parser (Globals, Structs, Enums, Typedefs, Functions) ----- */
static void cc_parse_program(CcCtx *c) {
  while (!cc_at(c, TK_EOF) && !c->err) {
    if (cc_eat(c, TK_SEMI)) continue;
    if (cc_eat(c, TK_TYPEDEF)) {
      int b = cc_parse_base_type(c);
      char *nm = NULL; int al = 0, fp = 0;
      int t = cc_parse_declarator(c, b, &nm, &al, &fp);
      if (nm) cc_add_typedef(c, nm, t);
      cc_expect(c, TK_SEMI, "';'");
      continue;
    }
    int base = cc_parse_base_type(c);
    if (c->err) return;
    if (cc_eat(c, TK_SEMI)) continue; /* struct/enum definition */
    char *nm = NULL; int al = 0, fp = 0;
    int t = cc_parse_declarator(c, base, &nm, &al, &fp);
    if (c->err) return;
    if (!nm) { cc_err(c, cc_pk(c)->line, "expected declaration name"); return; }

    /* Function prototype or definition */
    if (!fp && cc_eat(c, TK_LPAREN)) {
      if (cc_t_is_struct_val(t)) {
        cc_err(c, cc_pk(c)->line, "struct-by-value return is not supported (return a pointer or use an out parameter)");
        return;
      }
      int fi = cc_get_or_add_func(c, nm, t);
      c->funcs[fi].ret_type = t;
      c->nlocs = 0; c->cur_scope = 1; c->cur_frame = 0;
      int p_off = 16;
      int sv_src[64], sv_dst[64], sv_sz[64], nsv = 0;
      int np_cnt = 0, np_var = 0, np_known = 0;
      if (!cc_at(c, TK_RPAREN)) {
        if (cc_at(c, TK_VOID) && c->toks[c->tpos + 1].kind == TK_RPAREN) {
          c->tpos++;
          np_known = 1;
        } else {
          np_known = 1;
          for (;;) {
            if (cc_eat(c, TK_ELLIPSIS)) { np_var = 1; break; }
            int pb = cc_parse_base_type(c);
            char *pnm = NULL; int pal = 0, pfp = 0;
            int pt = cc_parse_declarator(c, pb, &pnm, &pal, &pfp);
            if (c->err) return;
            if (pal != 0) pt = cc_t_ptr_inc(pt);
            if (pnm) {
              if (cc_find_loc(c, pnm) >= 0) { cc_err(c, cc_pk(c)->line, "duplicate parameter '%s'", pnm); return; }
              if (cc_t_is_struct_val(pt)) {
                int psz = cc_type_size(c, pt);
                if (psz <= 0) { cc_err(c, cc_pk(c)->line, "incomplete struct parameter"); return; }
                u64 ptot = (u64)psz; if (ptot < 8ULL) ptot = 8ULL; ptot = (ptot + 7ULL) & ~7ULL;
                if (ptot > CC_MAX_OBJ_BYTES || (u64)c->cur_frame + ptot > CC_MAX_OBJ_BYTES) {
                  cc_err(c, cc_pk(c)->line, "stack frame exceeds 16 MiB limit"); return;
                }
                if (nsv >= 64) { cc_err(c, cc_pk(c)->line, "too many struct-by-value parameters"); return; }
                c->cur_frame += (int)ptot;
                int loff = -c->cur_frame;
                sv_src[nsv] = p_off; sv_dst[nsv] = loff; sv_sz[nsv] = psz; nsv++;
                cc_add_loc(c, pnm, pt, 0, loff);
              } else {
                cc_add_loc(c, pnm, pt, 0, p_off);
              }
            }
            np_cnt++;
            p_off += 8;
            if (!cc_eat(c, TK_COMMA)) break;
          }
        }
      }
      cc_expect(c, TK_RPAREN, "')'");
      if (cc_eat(c, TK_SEMI)) {
        if (np_known) { c->funcs[fi].nparams = np_cnt; c->funcs[fi].is_vararg = np_var; }
        while (c->nlocs > 0) free(c->locs[--c->nlocs].name);
        continue;
      }
      if (c->funcs[fi].defined) { cc_err(c, cc_pk(c)->line, "duplicate function '%s'", nm); return; }
      if (np_known || c->funcs[fi].nparams < 0) {
        c->funcs[fi].nparams = np_cnt;
        c->funcs[fi].is_vararg = np_var;
      }
      c->funcs[fi].defined = 1;
      c->funcs[fi].text_off = c->text_len;
      c->cur_ret_type = t;
      /* Prologue: push rbp; mov rbp, rsp; sub rsp, imm32 (patched after body) */
      cc_tx1(c, 0x55);
      cc_tx3(c, 0x48, 0x89, 0xE5);
      cc_tx3(c, 0x48, 0x81, 0xEC);
      uz frame_patch = c->text_len;
      cc_tx32(c, 0);
      /* Copy struct-by-value parameters from caller's address into private local slots */
      for (int si = 0; si < nsv; si++) {
        cc_emit_lea_rbp(c, sv_src[si]);
        cc_tx3(c, 0x48, 0x8B, 0x30);          /* mov rsi, [rax] */
        cc_emit_lea_rbp(c, sv_dst[si]);
        cc_tx3(c, 0x48, 0x89, 0xC7);          /* mov rdi, rax */
        cc_tx1(c, 0xB9); cc_tx32(c, (u32)sv_sz[si]); /* mov ecx, psz */
        cc_tx1(c, 0xFC);                      /* cld */
        cc_tx2(c, 0xF3, 0xA4);                /* rep movsb */
      }
      cc_block(c);
      /* Default epilogue returning 0 */
      cc_emit_mov_rax_i64(c, 0);
      cc_tx3(c, 0x48, 0x89, 0xEC);
      cc_tx1(c, 0x5D);
      cc_tx1(c, 0xC3);
      u32 fsz = (u32)((c->cur_frame + 15) & ~15);
      if (!c->err) cc_patch32(c->text, frame_patch, fsz);
      while (c->nlocs > 0) free(c->locs[--c->nlocs].name);
      continue;
    }

    /* Global variable(s) */
    for (;;) {
      if (cc_find_glob(c, nm) >= 0) { cc_err(c, cc_pk(c)->line, "duplicate global '%s'", nm); return; }
      int sz = cc_type_size(c, t);
      int align = cc_type_align(c, t);
      if (sz <= 0) { cc_err(c, cc_pk(c)->line, "incomplete global type"); return; }
      int has_init = cc_eat(c, TK_ASSIGN);
      if (al == -1 && has_init) {
        if (cc_at(c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8)) {
          al = (int)cc_pk(c)->slen + 1;
        } else if (cc_at(c, TK_LBRACE)) {
          al = cc_count_brace_init(c);
        }
      }
      if (c->nglobs >= c->gcap) { c->gcap = c->gcap ? c->gcap * 2 : 32; c->globs = (CcGlobal *)xrealloc(c->globs, (uz)c->gcap * sizeof(CcGlobal)); }
      int gi = c->nglobs++;
      c->globs[gi].name = xstrdup(nm);
      c->globs[gi].type = t;
      c->globs[gi].arr_len = al;
      if (has_init) {
        c->globs[gi].is_data = 1;
        cc_da_align(c, (uz)align);
        c->globs[gi].off = c->data_len;
        if (al >= 0) {
          u64 gsz = (al > 0) ? ((u64)sz * (u64)al) : (u64)sz;
          if (gsz > (u64)(CC_MAX_ELF_BYTES - 4096u) || (u64)c->data_len + gsz > (u64)(CC_MAX_ELF_BYTES - 4096u)) {
            cc_err(c, 0, "output ELF exceeds 4 MiB limit"); return;
          }
        }
        if (al > 0 && cc_at(c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8)) {
          cstr ss = cc_pk(c)->s; uz sl = cc_pk(c)->slen; c->tpos++;
          for (int k = 0; k < al && !c->err; k++) cc_da_put(c, ((uz)k < sl) ? (u8)ss[k] : 0u, 1);
        } else if (al != 0 && cc_eat(c, TK_LBRACE)) {
          int k = 0;
          while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
            if (cc_at(c, TK_STR) && cc_t_is_ptr_like(t)) {
              cstr ss = cc_pk(c)->s; uz sl = cc_pk(c)->slen; c->tpos++;
              if (al < 0 || k < al) {
                uz ro_off = cc_ro_add(c, ss, sl);
                cc_add_fix(c, FIX_DATA_RO64, c->data_len, ro_off);
                cc_da_put(c, 0, 8);
              }
            } else {
              i64 v = cc_parse_const_expr(c);
              if (al < 0 || k < al) cc_da_put(c, (u64)v, sz);
            }
            k++;
            if (!cc_eat(c, TK_COMMA)) break;
          }
          cc_expect(c, TK_RBRACE, "'}'");
          if (al < 0) { al = k > 0 ? k : 1; c->globs[gi].arr_len = al; }
          if (!c->err && (u64)c->data_len + (u64)(al > k ? (al - k) : 0) * (u64)sz > (u64)(CC_MAX_ELF_BYTES - 4096u)) {
            cc_err(c, 0, "output ELF exceeds 4 MiB limit"); return;
          }
          while (k < al && !c->err) { cc_da_put(c, 0, sz); k++; }
        } else if (cc_at(c, TK_STR) && cc_t_is_ptr_like(t)) {
          uz ro_off = cc_ro_add(c, cc_pk(c)->s, cc_pk(c)->slen); c->tpos++;
          cc_add_fix(c, FIX_DATA_RO64, c->data_len, ro_off);
          cc_da_put(c, 0, 8);
        } else {
          i64 v = cc_parse_const_expr(c);
          cc_da_put(c, (u64)v, sz);
        }
      } else {
        if (al < 0) { cc_err(c, cc_pk(c)->line, "unsized global array"); return; }
        c->globs[gi].is_data = 0;
        u64 al_u = (u64)align;
        u64 bss_al = ((u64)c->bss_len + al_u - 1ULL) & ~(al_u - 1ULL);
        u64 gsz = (al > 0) ? ((u64)sz * (u64)al) : (u64)sz;
        if (gsz > CC_MAX_OBJ_BYTES || bss_al + gsz > CC_MAX_OBJ_BYTES) {
          cc_err(c, cc_pk(c)->line, "BSS size exceeds 16 MiB limit"); return;
        }
        c->bss_len = (uz)bss_al;
        c->globs[gi].off = c->bss_len;
        c->bss_len += (uz)gsz;
      }
      if (!cc_eat(c, TK_COMMA)) break;
      t = cc_parse_declarator(c, base, &nm, &al, &fp);
      if (c->err || !nm) { cc_err(c, cc_pk(c)->line, "expected global name"); return; }
    }
    cc_expect(c, TK_SEMI, "';'");
  }
}

/* ---- Emit Readable ELF64 Static Executable (W^X: RX + RW PT_LOAD) -------- */
static void cc_elf_u16(u8 **b, uz *l, uz *cap, u16 v) { zip_put16_c(b, l, cap, v); }
static void cc_elf_u32(u8 **b, uz *l, uz *cap, u32 v) { zip_put32_c(b, l, cap, v); }
static void cc_elf_u64(u8 **b, uz *l, uz *cap, u64 v) {
  zip_put32_c(b, l, cap, (u32)(v & 0xFFFFFFFFULL));
  zip_put32_c(b, l, cap, (u32)((v >> 32) & 0xFFFFFFFFULL));
}

static u8 *cc_compile_to_elf64_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, uz *elf_len_out) {
  if (user_len > CC_MAX_SRC_BYTES) { rerr("cc/compile: source exceeds 512 KiB limit"); return NULL; }
  CcCtx c; memset(&c, 0, sizeof(c));

  /* Built-in integer typedefs */
  cc_add_typedef(&c, "size_t",   CCT_U64);
  cc_add_typedef(&c, "ssize_t",  CCT_I64);
  cc_add_typedef(&c, "int64_t",  CCT_I64);
  cc_add_typedef(&c, "uint64_t", CCT_U64);
  cc_add_typedef(&c, "int32_t",  CCT_I32);
  cc_add_typedef(&c, "uint32_t", CCT_U32);
  cc_add_typedef(&c, "int16_t",  CCT_I16);
  cc_add_typedef(&c, "uint16_t", CCT_U16);
  cc_add_typedef(&c, "int8_t",   CCT_I8);
  cc_add_typedef(&c, "uint8_t",  CCT_U8);

  /* Combine optional zero-libc preamble + user source */
  SB(full);
  if (use_preamble) {
    sb_s(&full, CC_PREAMBLE_1); sb_s(&full, CC_PREAMBLE_2);
    for (uz pl = 0; pl < full.len; pl++) if (full.data[pl] == '\n') c.pre_lines++;
  }
  sb_n(&full, user_src, user_len);
  char *pp = cc_preprocess_c(&c, full.data, full.len, defines_map, 0);
  free(full.data);
  if (!pp || c.err) { free(pp); cc_free_ctx(&c); return NULL; }

  cc_lex_c(&c, pp, strlen(pp));
  free(pp);
  if (c.err) { cc_free_ctx(&c); return NULL; }

  /* Emit 32-byte _start entry stub at text_off = 0 (plain-text x86_64 instructions) */
  int main_id = cc_get_or_add_func(&c, "main", CCT_I32);
  /* mov rdi, [rsp]         */ cc_tx4(&c, 0x48, 0x8B, 0x3C, 0x24);
  /* lea rsi, [rsp+8]       */ cc_tx4(&c, 0x48, 0x8D, 0x74, 0x24); cc_tx1(&c, 0x08);
  /* lea rdx, [rsi+rdi*8+8] */ cc_tx4(&c, 0x48, 0x8D, 0x54, 0xFE); cc_tx1(&c, 0x08);
  /* push rdx; push rsi; push rdi */ cc_tx3(&c, 0x52, 0x56, 0x57);
  /* call main              */ cc_tx1(&c, 0xE8); cc_add_fix(&c, FIX_CALL, c.text_len, (uz)main_id); cc_tx32(&c, 0);
  /* mov rdi, rax           */ cc_tx3(&c, 0x48, 0x89, 0xC7);
  /* mov eax, 60 (SYS_exit) */ cc_tx1(&c, 0xB8); cc_tx32(&c, 60u);
  /* syscall                */ cc_tx2(&c, 0x0F, 0x05);

  /* Emit 38-byte _shimu_syscall(n, a1..a6) Linux x86_64 syscall bridge at text_off = 32 */
  int sc_id = cc_get_or_add_func(&c, "_shimu_syscall", CCT_I64);
  c.funcs[sc_id].defined = 1;
  c.funcs[sc_id].nparams = 7;
  c.funcs[sc_id].is_vararg = 0;
  c.funcs[sc_id].text_off = c.text_len;
  /* mov rax, [rsp+8]  */ cc_tx4(&c, 0x48, 0x8B, 0x44, 0x24); cc_tx1(&c, 0x08);
  /* mov rdi, [rsp+16] */ cc_tx4(&c, 0x48, 0x8B, 0x7C, 0x24); cc_tx1(&c, 0x10);
  /* mov rsi, [rsp+24] */ cc_tx4(&c, 0x48, 0x8B, 0x74, 0x24); cc_tx1(&c, 0x18);
  /* mov rdx, [rsp+32] */ cc_tx4(&c, 0x48, 0x8B, 0x54, 0x24); cc_tx1(&c, 0x20);
  /* mov r10, [rsp+40] */ cc_tx4(&c, 0x4C, 0x8B, 0x54, 0x24); cc_tx1(&c, 0x28);
  /* mov r8,  [rsp+48] */ cc_tx4(&c, 0x4C, 0x8B, 0x44, 0x24); cc_tx1(&c, 0x30);
  /* mov r9,  [rsp+56] */ cc_tx4(&c, 0x4C, 0x8B, 0x4C, 0x24); cc_tx1(&c, 0x38);
  /* syscall; ret      */ cc_tx3(&c, 0x0F, 0x05, 0xC3);

  cc_parse_program(&c);
  if (c.err) { cc_free_ctx(&c); return NULL; }

  /* Verify main and all called/referenced functions are defined */
  if (!c.funcs[main_id].defined) {
    cc_err(&c, 0, "undefined entry point 'main'");
    cc_free_ctx(&c); return NULL;
  }

  /* Compute static W^X ELF64 section virtual addresses */
  uz rx_filesz = CC_HDR_TOTAL + c.text_len + c.ro_len;
  uz data_off = (rx_filesz + 4095u) & ~4095u;
  u64 text_va = CC_LOAD_BASE + CC_HDR_TOTAL;
  u64 ro_va   = text_va + c.text_len;
  u64 data_va = CC_LOAD_BASE + data_off;
  u64 bss_va  = data_va + c.data_len;
  uz rw_memsz = c.data_len + c.bss_len;
  if (rw_memsz < 8u) rw_memsz = 8u;
  uz total_elf = data_off + c.data_len;
  if (total_elf > CC_MAX_ELF_BYTES) {
    cc_err(&c, 0, "output ELF exceeds 4 MiB limit");
    cc_free_ctx(&c); return NULL;
  }

  /* Resolve all fixups */
  for (int i = 0; i < c.nfixs; i++) {
    CcFixup *fx = &c.fixs[i];
    if (fx->kind == FIX_CALL) {
      CcFunc *fn = &c.funcs[fx->target];
      if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
      cc_patch_rel32(&c, fx->off, fn->text_off);
    } else if (fx->kind == FIX_FUNC_ABS64) {
      CcFunc *fn = &c.funcs[fx->target];
      if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
      cc_patch64(c.text, fx->off, text_va + fn->text_off);
    } else if (fx->kind == FIX_RO_ABS64) {
      cc_patch64(c.text, fx->off, ro_va + fx->target);
    } else if (fx->kind == FIX_DA_ABS64) {
      cc_patch64(c.text, fx->off, data_va + fx->target);
    } else if (fx->kind == FIX_BSS_ABS64) {
      cc_patch64(c.text, fx->off, bss_va + fx->target);
    } else if (fx->kind == FIX_DATA_RO64) {
      cc_patch64(c.data, fx->off, ro_va + fx->target);
    }
  }

  /* Assemble 64B Elf64_Ehdr + 2x56B Elf64_Phdr + .text + .rodata + pad + .data */
  u8 *elf = NULL; uz elen = 0, ecap = 0;
  static const u8 e_ident[16] = {0x7F,'E','L','F', 2, 1, 1, 0, 0,0,0,0,0,0,0,0};
  zip_putn_c(&elf, &elen, &ecap, e_ident, 16);
  cc_elf_u16(&elf, &elen, &ecap, 2u);                /* ET_EXEC */
  cc_elf_u16(&elf, &elen, &ecap, 62u);               /* EM_X86_64 */
  cc_elf_u32(&elf, &elen, &ecap, 1u);                /* EV_CURRENT */
  cc_elf_u64(&elf, &elen, &ecap, text_va);           /* e_entry = _start */
  cc_elf_u64(&elf, &elen, &ecap, 64ULL);             /* e_phoff */
  cc_elf_u64(&elf, &elen, &ecap, 0ULL);              /* e_shoff */
  cc_elf_u32(&elf, &elen, &ecap, 0u);                /* e_flags */
  cc_elf_u16(&elf, &elen, &ecap, 64u);               /* e_ehsize */
  cc_elf_u16(&elf, &elen, &ecap, 56u);               /* e_phentsize */
  cc_elf_u16(&elf, &elen, &ecap, 2u);                /* e_phnum (RX + RW) */
  cc_elf_u16(&elf, &elen, &ecap, 0u);                /* e_shentsize */
  cc_elf_u16(&elf, &elen, &ecap, 0u);                /* e_shnum */
  cc_elf_u16(&elf, &elen, &ecap, 0u);                /* e_shstrndx */

  /* Program Header 0: PT_LOAD (PF_R | PF_X) */
  cc_elf_u32(&elf, &elen, &ecap, 1u);                /* PT_LOAD */
  cc_elf_u32(&elf, &elen, &ecap, 5u);                /* PF_R | PF_X */
  cc_elf_u64(&elf, &elen, &ecap, 0ULL);              /* p_offset */
  cc_elf_u64(&elf, &elen, &ecap, CC_LOAD_BASE);      /* p_vaddr */
  cc_elf_u64(&elf, &elen, &ecap, CC_LOAD_BASE);      /* p_paddr */
  cc_elf_u64(&elf, &elen, &ecap, rx_filesz);         /* p_filesz */
  cc_elf_u64(&elf, &elen, &ecap, rx_filesz);         /* p_memsz */
  cc_elf_u64(&elf, &elen, &ecap, 0x1000ULL);         /* p_align */

  /* Program Header 1: PT_LOAD (PF_R | PF_W) */
  cc_elf_u32(&elf, &elen, &ecap, 1u);                /* PT_LOAD */
  cc_elf_u32(&elf, &elen, &ecap, 6u);                /* PF_R | PF_W */
  cc_elf_u64(&elf, &elen, &ecap, data_off);          /* p_offset */
  cc_elf_u64(&elf, &elen, &ecap, data_va);           /* p_vaddr */
  cc_elf_u64(&elf, &elen, &ecap, data_va);           /* p_paddr */
  cc_elf_u64(&elf, &elen, &ecap, c.data_len);        /* p_filesz */
  cc_elf_u64(&elf, &elen, &ecap, rw_memsz);          /* p_memsz */
  cc_elf_u64(&elf, &elen, &ecap, 0x1000ULL);         /* p_align */

  zip_putn_c(&elf, &elen, &ecap, c.text, c.text_len);
  zip_putn_c(&elf, &elen, &ecap, c.ro, c.ro_len);
  while (elen < data_off) { u8 z = 0; zip_putn_c(&elf, &elen, &ecap, &z, 1); }
  zip_putn_c(&elf, &elen, &ecap, c.data, c.data_len);

  cc_free_ctx(&c);
  *elf_len_out = elen;
  return elf;
}

static void cc_pe_put_strpad(u8 **b, uz *l, uz *cap, cstr s, uz total) {
  uz sl = strlen(s);
  if (sl > total) sl = total;
  if (sl > 0) zip_putn_c(b, l, cap, (const u8 *)s, sl);
  for (uz i = sl; i < total; i++) { u8 z = 0; zip_putn_c(b, l, cap, &z, 1); }
}

static u8 *cc_compile_to_win64_pe_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, uz *pe_len_out) {
  if (user_len > CC_MAX_SRC_BYTES) { rerr("cc/compile: source exceeds 512 KiB limit"); return NULL; }
  CcCtx c; memset(&c, 0, sizeof(c));

  cc_add_typedef(&c, "size_t",   CCT_U64);
  cc_add_typedef(&c, "ssize_t",  CCT_I64);
  cc_add_typedef(&c, "int64_t",  CCT_I64);
  cc_add_typedef(&c, "uint64_t", CCT_U64);
  cc_add_typedef(&c, "int32_t",  CCT_I32);
  cc_add_typedef(&c, "uint32_t", CCT_U32);
  cc_add_typedef(&c, "int16_t",  CCT_I16);
  cc_add_typedef(&c, "uint16_t", CCT_U16);
  cc_add_typedef(&c, "int8_t",   CCT_I8);
  cc_add_typedef(&c, "uint8_t",  CCT_U8);

  SB(full);
  if (use_preamble) {
    sb_s(&full, CC_WIN64_PREAMBLE_1); sb_s(&full, CC_WIN64_PREAMBLE_2);
    for (uz pl = 0; pl < full.len; pl++) if (full.data[pl] == '\n') c.pre_lines++;
  }
  sb_n(&full, user_src, user_len);
  char *pp = cc_preprocess_c(&c, full.data, full.len, defines_map, 3);
  free(full.data);
  if (!pp || c.err) { free(pp); cc_free_ctx(&c); return NULL; }

  cc_lex_c(&c, pp, strlen(pp));
  free(pp);
  if (c.err) { cc_free_ctx(&c); return NULL; }

  /* Entry stub _start at RVA 0x1000 */
  int main_id = cc_get_or_add_func(&c, "main", CCT_I32);
  /* and rsp, -16; push 0; push 0; push 0; call main */
  cc_tx4(&c, 0x48, 0x83, 0xE4, 0xF0);
  cc_tx4(&c, 0x6A, 0x00, 0x6A, 0x00);
  cc_tx3(&c, 0x6A, 0x00, 0xE8);
  cc_add_fix(&c, FIX_CALL, c.text_len, (uz)main_id); cc_tx32(&c, 0);
  /* mov rcx, rax; and rsp, -16; sub rsp, 32; mov r10, iat_va; call [r10] */
  cc_tx3(&c, 0x48, 0x89, 0xC1);
  cc_tx4(&c, 0x48, 0x83, 0xE4, 0xF0);
  cc_tx4(&c, 0x48, 0x83, 0xEC, 0x20);
  cc_tx2(&c, 0x49, 0xBA); cc_add_fix(&c, FIX_WIN_IAT, c.text_len, 0); cc_tx64(&c, 0);
  cc_tx3(&c, 0x41, 0xFF, 0x12);

  /* _shimu_win64(idx, a1..a7) Microsoft x64 ABI bridge */
  int w64_id = cc_get_or_add_func(&c, "_shimu_win64", CCT_I64);
  c.funcs[w64_id].defined = 1;
  c.funcs[w64_id].nparams = 8;
  c.funcs[w64_id].is_vararg = 0;
  c.funcs[w64_id].text_off = c.text_len;
  cc_tx4(&c, 0x55, 0x48, 0x89, 0xE5);             /* push rbp; mov rbp, rsp */
  cc_tx4(&c, 0x48, 0x83, 0xE4, 0xF0);             /* and rsp, -16 */
  cc_tx4(&c, 0x48, 0x83, 0xEC, 0x40);             /* sub rsp, 64 */
  cc_tx4(&c, 0x48, 0x8B, 0x45, 0x38);             /* mov rax, [rbp+56] */
  cc_tx4(&c, 0x48, 0x89, 0x44, 0x24); cc_tx1(&c, 0x20); /* mov [rsp+32], rax */
  cc_tx4(&c, 0x48, 0x8B, 0x45, 0x40);             /* mov rax, [rbp+64] */
  cc_tx4(&c, 0x48, 0x89, 0x44, 0x24); cc_tx1(&c, 0x28); /* mov [rsp+40], rax */
  cc_tx4(&c, 0x48, 0x8B, 0x45, 0x48);             /* mov rax, [rbp+72] */
  cc_tx4(&c, 0x48, 0x89, 0x44, 0x24); cc_tx1(&c, 0x30); /* mov [rsp+48], rax */
  cc_tx4(&c, 0x48, 0x8B, 0x4D, 0x18);             /* mov rcx, [rbp+24] */
  cc_tx4(&c, 0x48, 0x8B, 0x55, 0x20);             /* mov rdx, [rbp+32] */
  cc_tx4(&c, 0x4C, 0x8B, 0x45, 0x28);             /* mov r8,  [rbp+40] */
  cc_tx4(&c, 0x4C, 0x8B, 0x4D, 0x30);             /* mov r9,  [rbp+48] */
  cc_tx4(&c, 0x48, 0x8B, 0x45, 0x10);             /* mov rax, [rbp+16] */
  cc_tx2(&c, 0x49, 0xBA); cc_add_fix(&c, FIX_WIN_IAT, c.text_len, 0); cc_tx64(&c, 0);
  cc_tx4(&c, 0x41, 0xFF, 0x14, 0xC2);             /* call [r10 + rax*8] */
  cc_tx4(&c, 0x48, 0x89, 0xEC, 0x5D); cc_tx1(&c, 0xC3); /* mov rsp, rbp; pop rbp; ret */

  cc_parse_program(&c);
  if (c.err) { cc_free_ctx(&c); return NULL; }
  if (!c.funcs[main_id].defined) {
    cc_err(&c, 0, "undefined entry point 'main'");
    cc_free_ctx(&c); return NULL;
  }

  uz idpad = 352u;
  u64 bva = 0x140000000ULL;
  uz trva = 0x1000u;
  uz trsz = (c.text_len + 511u) & ~511u; if (trsz < 512u) trsz = 512u;
  uz rrva = (trva + c.text_len + 4095u) & ~4095u;
  uz rvsz = idpad + c.ro_len;
  uz rrsz = (rvsz + 511u) & ~511u;
  uz drva = (rrva + rvsz + 4095u) & ~4095u;
  uz dvsz = c.data_len + c.bss_len; if (dvsz < 8u) dvsz = 8u;
  uz dsrc = c.data_len ? c.data_len : 8u;
  uz drsz = (dsrc + 511u) & ~511u;
  uz imsz = (drva + dvsz + 4095u) & ~4095u;
  uz troff = 512u;
  uz rroff = troff + trsz;
  uz droff = rroff + rrsz;
  if (droff + drsz > CC_MAX_ELF_BYTES) {
    cc_err(&c, 0, "output PE32+ exceeds 4 MiB limit");
    cc_free_ctx(&c); return NULL;
  }

  u64 tva   = bva + trva;
  u64 iva   = bva + rrva;
  u64 rva   = iva + idpad;
  u64 dva   = bva + drva;
  u64 bssva = dva + c.data_len;

  for (int i = 0; i < c.nfixs; i++) {
    CcFixup *fx = &c.fixs[i];
    if (fx->kind == FIX_CALL) {
      CcFunc *fn = &c.funcs[fx->target];
      if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
      cc_patch_rel32(&c, fx->off, fn->text_off);
    } else if (fx->kind == FIX_FUNC_ABS64) {
      CcFunc *fn = &c.funcs[fx->target];
      if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
      cc_patch64(c.text, fx->off, tva + fn->text_off);
    } else if (fx->kind == FIX_RO_ABS64) {
      cc_patch64(c.text, fx->off, rva + fx->target);
    } else if (fx->kind == FIX_DA_ABS64) {
      cc_patch64(c.text, fx->off, dva + fx->target);
    } else if (fx->kind == FIX_BSS_ABS64) {
      cc_patch64(c.text, fx->off, bssva + fx->target);
    } else if (fx->kind == FIX_DATA_RO64) {
      cc_patch64(c.data, fx->off, rva + fx->target);
    } else if (fx->kind == FIX_WIN_IAT) {
      cc_patch64(c.text, fx->off, iva);
    }
  }

  u8 *pe = NULL; uz plen = 0, pcap = 0;
  /* 64B DOS Header */
  u8 mz[2] = {'M', 'Z'}; zip_putn_c(&pe, &plen, &pcap, mz, 2);
  for (uz i = 2; i < 60; i++) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); }
  cc_elf_u32(&pe, &plen, &pcap, 64u);
  /* PE\0\0 + COFF File Header */
  static const u8 pesig[4] = {'P', 'E', 0, 0}; zip_putn_c(&pe, &plen, &pcap, pesig, 4);
  cc_elf_u16(&pe, &plen, &pcap, 0x8664u); cc_elf_u16(&pe, &plen, &pcap, 3u);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 240u); cc_elf_u16(&pe, &plen, &pcap, 0x0023u);
  /* Optional Header PE32+ */
  cc_elf_u16(&pe, &plen, &pcap, 0x020Bu);
  u8 lv[2] = {1, 0}; zip_putn_c(&pe, &plen, &pcap, lv, 2);
  cc_elf_u32(&pe, &plen, &pcap, (u32)trsz);
  cc_elf_u32(&pe, &plen, &pcap, (u32)(rrsz + drsz));
  cc_elf_u32(&pe, &plen, &pcap, (u32)c.bss_len);
  cc_elf_u32(&pe, &plen, &pcap, (u32)trva);
  cc_elf_u32(&pe, &plen, &pcap, (u32)trva);
  cc_elf_u64(&pe, &plen, &pcap, bva);
  cc_elf_u32(&pe, &plen, &pcap, 4096u); cc_elf_u32(&pe, &plen, &pcap, 512u);
  cc_elf_u16(&pe, &plen, &pcap, 6u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 0u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 6u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, (u32)imsz);
  cc_elf_u32(&pe, &plen, &pcap, 512u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 3u); cc_elf_u16(&pe, &plen, &pcap, 0x0100u);
  cc_elf_u64(&pe, &plen, &pcap, 1048576ULL); cc_elf_u64(&pe, &plen, &pcap, 65536ULL);
  cc_elf_u64(&pe, &plen, &pcap, 1048576ULL); cc_elf_u64(&pe, &plen, &pcap, 4096ULL);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 16u);
  for (int dd = 0; dd < 16; dd++) {
    if (dd == 1) { cc_elf_u32(&pe, &plen, &pcap, (u32)(rrva + 80u)); cc_elf_u32(&pe, &plen, &pcap, 40u); }
    else if (dd == 12) { cc_elf_u32(&pe, &plen, &pcap, (u32)rrva); cc_elf_u32(&pe, &plen, &pcap, 80u); }
    else { cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u); }
  }
  /* 3 Section Headers: .text, .rdata, .data */
  cc_pe_put_strpad(&pe, &plen, &pcap, ".text", 8);
  cc_elf_u32(&pe, &plen, &pcap, (u32)c.text_len); cc_elf_u32(&pe, &plen, &pcap, (u32)trva);
  cc_elf_u32(&pe, &plen, &pcap, (u32)trsz); cc_elf_u32(&pe, &plen, &pcap, (u32)troff);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 0u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u32(&pe, &plen, &pcap, 0x60000020u);

  cc_pe_put_strpad(&pe, &plen, &pcap, ".rdata", 8);
  cc_elf_u32(&pe, &plen, &pcap, (u32)rvsz); cc_elf_u32(&pe, &plen, &pcap, (u32)rrva);
  cc_elf_u32(&pe, &plen, &pcap, (u32)rrsz); cc_elf_u32(&pe, &plen, &pcap, (u32)rroff);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 0u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u32(&pe, &plen, &pcap, 0x40000040u);

  cc_pe_put_strpad(&pe, &plen, &pcap, ".data", 8);
  cc_elf_u32(&pe, &plen, &pcap, (u32)dvsz); cc_elf_u32(&pe, &plen, &pcap, (u32)drva);
  cc_elf_u32(&pe, &plen, &pcap, (u32)drsz); cc_elf_u32(&pe, &plen, &pcap, (u32)droff);
  cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u16(&pe, &plen, &pcap, 0u); cc_elf_u16(&pe, &plen, &pcap, 0u);
  cc_elf_u32(&pe, &plen, &pcap, 0xC0000040u);

  while (plen < troff) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); }
  /* .text */
  zip_putn_c(&pe, &plen, &pcap, c.text, c.text_len);
  while (plen < rroff) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); }
  /* .rdata: IAT + ImportDir + ILT + KERNEL32.dll + Hint/Names + .rodata */
  static const uz hn_offs[9] = {216u, 230u, 246u, 258u, 270u, 284u, 298u, 314u, 328u};
  static cstr const hn_names[9] = {
    "ExitProcess", "GetStdHandle", "WriteFile", "ReadFile",
    "CreateFileA", "CloseHandle", "VirtualAlloc", "VirtualFree", "GetCommandLineA"
  };
  for (int i = 0; i < 9; i++) cc_elf_u64(&pe, &plen, &pcap, (u64)(rrva + hn_offs[i]));
  cc_elf_u64(&pe, &plen, &pcap, 0ULL);
  cc_elf_u32(&pe, &plen, &pcap, (u32)(rrva + 120u)); cc_elf_u32(&pe, &plen, &pcap, 0u); cc_elf_u32(&pe, &plen, &pcap, 0u);
  cc_elf_u32(&pe, &plen, &pcap, (u32)(rrva + 200u)); cc_elf_u32(&pe, &plen, &pcap, (u32)rrva);
  for (int i = 0; i < 5; i++) cc_elf_u32(&pe, &plen, &pcap, 0u);
  for (int i = 0; i < 9; i++) cc_elf_u64(&pe, &plen, &pcap, (u64)(rrva + hn_offs[i]));
  cc_elf_u64(&pe, &plen, &pcap, 0ULL);
  cc_pe_put_strpad(&pe, &plen, &pcap, "KERNEL32.dll", 16);
  uz hn_cur = 216u;
  for (int i = 0; i < 9; i++) {
    cc_elf_u16(&pe, &plen, &pcap, 0u);
    uz fl = strlen(hn_names[i]) + 1u;
    uz fpad = (fl + 2u + 1u) & ~1u;
    cc_pe_put_strpad(&pe, &plen, &pcap, hn_names[i], fpad - 2u);
    hn_cur += fpad;
  }
  while (hn_cur < idpad) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); hn_cur++; }
  zip_putn_c(&pe, &plen, &pcap, c.ro, c.ro_len);
  while (plen < droff) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); }
  /* .data */
  zip_putn_c(&pe, &plen, &pcap, c.data, c.data_len);
  while (plen < droff + drsz) { u8 z = 0; zip_putn_c(&pe, &plen, &pcap, &z, 1); }

  cc_free_ctx(&c);
  *pe_len_out = plen;
  return pe;
}

static u8 *cc_compile_arm64_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, int is_macos, uz *out_len);
static u8 *cc_compile_to_wasm32_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, uz *wasm_len_out);

enum { CC_TGT_X86_64 = 0, CC_TGT_LINUX_ARM64 = 1, CC_TGT_MACOS_ARM64 = 2, CC_TGT_WINDOWS_X64 = 3, CC_TGT_WASM32 = 4 };

/* Reject the first key of `optm` that `fn` does not know. Without this check a misspelled key such
   as "C99" selects a different compiler and gives no error. `cc_known_opts_sh` is the sh peer. */
static int cc_known_opts_c(cstr fn, Val *optm) {
  static cstr all_keys[]  = {"target", "preamble", "defines", "c99", "long64", NULL};
  static cstr exec_keys[] = {"args", "stdin", "stdin_bytes", "cwd", "env", "timeout_ms", NULL};
  int is_exec = STREQ(fn, "cc/exec");
  FOR(i, ML(optm)) {
    cstr k = MK(optm, i) ? MK(optm, i) : "";
    int known = 0;
    for (int j = 0; all_keys[j] && !known; j++) known = STREQ(k, all_keys[j]);
    for (int j = 0; is_exec && exec_keys[j] && !known; j++) known = STREQ(k, exec_keys[j]);
    if (!known) { rerr("%s: unknown option '%s'", fn, k); return 0; }
  }
  return 1;
}

static int cc_parse_opts_c(cstr fn, Val *optm, int *preamble_out, Val **defines_out, int *target_out, int *c99_out, int *long64_out) {
  *preamble_out = 1; *defines_out = NULL; *target_out = CC_TGT_X86_64;
  if (c99_out) *c99_out = 0;
  if (long64_out) *long64_out = 0;
  if (!optm) return 1;
  if (!cc_known_opts_c(fn, optm)) return 0;
  int f = 0;
  Val *v = mget(optm, "target", &f);
  if (f) {
    if (!expect_t(fn, v, T_STR)) return 0;
    if (STREQ(SS(v), "linux-x86_64")) *target_out = CC_TGT_X86_64;
    else if (STREQ(SS(v), "linux-arm64")) *target_out = CC_TGT_LINUX_ARM64;
    else if (STREQ(SS(v), "macos-arm64")) *target_out = CC_TGT_MACOS_ARM64;
    else if (STREQ(SS(v), "windows-x86_64")) *target_out = CC_TGT_WINDOWS_X64;
    else if (STREQ(SS(v), "wasm32")) *target_out = CC_TGT_WASM32;
    else {
      rerr("%s: unsupported target '%s' (supported: \"linux-x86_64\", \"linux-arm64\", \"macos-arm64\", \"windows-x86_64\", \"wasm32\")", fn, SS(v));
      return 0;
    }
  }
  v = mget(optm, "preamble", &f);
  if (f) {
    if (!expect_t(fn, v, T_BOOL)) return 0;
    *preamble_out = v->u.b ? 1 : 0;
  }
  v = mget(optm, "c99", &f);
  if (f) {
    if (!expect_t(fn, v, T_BOOL)) return 0;
    if (c99_out) *c99_out = v->u.b ? 1 : 0;
  }
  v = mget(optm, "long64", &f);
  if (f) {
    if (!expect_t(fn, v, T_BOOL)) return 0;
    if (long64_out) *long64_out = v->u.b ? 1 : 0;
  }
  v = mget(optm, "defines", &f);
  if (f) {
    if (!expect_t(fn, v, T_MAP)) return 0;
    for (uz i = 0; i < ML(v); i++) {
      cstr dk = MK(v, i);
      if (!dk || !dk[0] || !cc_id_start(dk[0])) {
        rerr("%s: defines key '%s' must be a valid C identifier", fn, dk ? dk : ""); return 0;
      }
      for (uz j = 1; dk[j]; j++) {
        if (!cc_id_ch(dk[j])) {
          rerr("%s: defines key '%s' must be a valid C identifier", fn, dk); return 0;
        }
      }
      if (MV(v, i)->type != T_STR) { rerr("%s: defines values must be str", fn); return 0; }
    }
    *defines_out = v;
  }
  return 1;
}

static void s1_sha256_hex_c(const u8 *buf, uz len, char out_hex[65]) {
  u8 dig[32];
  sha256_raw_c(buf, len, dig);
  for (int i = 0; i < 32; i++) snprintf(out_hex + i * 2, 3, "%02x", dig[i]);
  out_hex[64] = '\0';
}

static u8 *s1_read_bin_c(cstr path, uz *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz < 0) { fclose(f); return NULL; }
  rewind(f);
  u8 *buf = (u8 *)malloc((uz)sz + 1);
  if (!buf) { fclose(f); return NULL; }
  uz got = sz > 0 ? fread(buf, 1, (uz)sz, f) : 0;
  fclose(f);
  if (got != (uz)sz) { free(buf); return NULL; }
  buf[got] = 0;
  *out_len = got;
  return buf;
}

static int s1_write_bin_c(cstr path, const u8 *buf, uz len, mode_t mode) {
  int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC | O_NOFOLLOW, mode);
  if (fd < 0) return 0;
  uz wr = 0;
  while (wr < len) {
    ssize_t w = write(fd, buf + wr, len - wr);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) { close(fd); unlink(path); return 0; }
    wr += (uz)w;
  }
  if (close(fd) != 0) { unlink(path); return 0; }
  chmod(path, mode);
  return 1;
}

static int s2_install_sysroot_c(cstr root_dir, uz *hdr_cnt_out, uz *hdr_bytes_out) {
  char inc_dir[PATH_MAX + 64], d_sys[PATH_MAX + 80], d_arpa[PATH_MAX + 80], d_net[PATH_MAX + 80];
  int n1 = snprintf(inc_dir, sizeof(inc_dir), "%s/include", root_dir);
  int n2 = snprintf(d_sys,   sizeof(d_sys),   "%s/include/sys", root_dir);
  int n3 = snprintf(d_arpa,  sizeof(d_arpa),  "%s/include/arpa", root_dir);
  int n4 = snprintf(d_net,   sizeof(d_net),   "%s/include/netinet", root_dir);
  if (n1 < 0 || (uz)n1 >= sizeof(inc_dir) || n2 < 0 || (uz)n2 >= sizeof(d_sys) ||
      n3 < 0 || (uz)n3 >= sizeof(d_arpa)  || n4 < 0 || (uz)n4 >= sizeof(d_net)) return 0;
  if (mkdir_p(d_sys) != 0 || mkdir_p(d_arpa) != 0 || mkdir_p(d_net) != 0) return 0;
  uz cnt = 0, bytes = 0;
  char cur_rel[256] = "";
  SB(cur_buf);
  for (uz k = 0; SHIMU_STAGE2_SYSROOT_LINES[k]; k++) {
    cstr ln = SHIMU_STAGE2_SYSROOT_LINES[k];
    if (strncmp(ln, "@@@SHIMU_S2_HDR:", 16) == 0) {
      if (cur_rel[0]) {
        char hp[PATH_MAX + 320];
        int hn = snprintf(hp, sizeof(hp), "%s/%s", inc_dir, cur_rel);
        if (hn < 0 || (uz)hn >= sizeof(hp) || !s1_write_bin_c(hp, (const u8 *)cur_buf.data, cur_buf.len, 0644)) {
          free(cur_buf.data); return 0;
        }
        bytes += cur_buf.len;
        cur_buf.len = 0;
      }
      cstr rn = ln + 16;
      uz rl = strlen(rn);
      while (rl > 0 && (rn[rl - 1] == '\n' || rn[rl - 1] == '\r')) rl--;
      if (rl >= sizeof(cur_rel)) { free(cur_buf.data); return 0; }
      memcpy(cur_rel, rn, rl); cur_rel[rl] = '\0';
      cnt++;
    } else {
      sb_s(&cur_buf, ln);
    }
  }
  if (cur_rel[0]) {
    char hp[PATH_MAX + 320];
    int hn = snprintf(hp, sizeof(hp), "%s/%s", inc_dir, cur_rel);
    if (hn < 0 || (uz)hn >= sizeof(hp) || !s1_write_bin_c(hp, (const u8 *)cur_buf.data, cur_buf.len, 0644)) {
      free(cur_buf.data); return 0;
    }
    bytes += cur_buf.len;
  }
  free(cur_buf.data);
  if (hdr_cnt_out) *hdr_cnt_out = cnt;
  if (hdr_bytes_out) *hdr_bytes_out = bytes;
  return 1;
}

static int s1_install_inc_dir_c(cstr inc_dir) {
  char sys_dir[PATH_MAX + 80];
  int n2 = snprintf(sys_dir, sizeof(sys_dir), "%s/sys", inc_dir);
  if (n2 < 0 || (uz)n2 >= sizeof(sys_dir)) return 0;
  if (mkdir_p(sys_dir) != 0) return 0;
  for (uz k = 0; SHIMU_STAGE1_SYSROOT[k].rel; k++) {
    char hp[PATH_MAX + 128];
    int hn = snprintf(hp, sizeof(hp), "%s/%s", inc_dir, SHIMU_STAGE1_SYSROOT[k].rel);
    if (hn < 0 || (uz)hn >= sizeof(hp)) return 0;
    uz dl = strlen(SHIMU_STAGE1_SYSROOT[k].data);
    if (!s1_write_bin_c(hp, (const u8 *)SHIMU_STAGE1_SYSROOT[k].data, dl, 0644)) return 0;
  }
  return 1;
}

static Val *do_self_bootstrap_c(cstr out_arg, int verbose) {
  if (!require_cap("fs-write")) return V_NIL;
  i64 t_all0 = mono_now_ms();
  char out_path[PATH_MAX];
  if (out_arg && out_arg[0]) {
    if (strlen(out_arg) >= sizeof(out_path) - 16) RERR("self/bootstrap: output path too long");
    snprintf(out_path, sizeof(out_path), "%s", out_arg);
  } else {
    cstr home = getenv("HOME");
    if (home && home[0]) {
      int hn = snprintf(out_path, sizeof(out_path), "%s/.local/bin/shimu-stage2", home);
      if (hn < 0 || (uz)hn >= sizeof(out_path) - 16) RERR("self/bootstrap: default path too long");
    } else {
      snprintf(out_path, sizeof(out_path), "./shimu-stage2");
    }
  }
  char sysroot_out[PATH_MAX + 32];
  int srn = snprintf(sysroot_out, sizeof(sysroot_out), "%s.sysroot", out_path);
  if (srn < 0 || (uz)srn >= sizeof(sysroot_out)) RERR("self/bootstrap: sysroot path too long");
  if (!require_fs_root_c(out_path, 1)) return V_NIL;
  if (!require_fs_root_c(sysroot_out, 1)) return V_NIL;

  char *slash = strrchr(out_path, '/');
  if (slash && slash > out_path) {
    char pdir[PATH_MAX];
    uz pl = (uz)(slash - out_path);
    if (pl < sizeof(pdir)) { memcpy(pdir, out_path, pl); pdir[pl] = 0; mkdir_p(pdir); }
  }

  SB(c0src); uz c0_lines = 0;
  for (uz k = 0; SHIMU_STAGE1_C0_LINES[k]; k++) { sb_s(&c0src, SHIMU_STAGE1_C0_LINES[k]); c0_lines++; }
  SB(libcsrc); uz libc_lines = 0;
  for (uz k = 0; SHIMU_STAGE1_LIBC_LINES[k]; k++) { sb_s(&libcsrc, SHIMU_STAGE1_LIBC_LINES[k]); libc_lines++; }
  SB(s2src); uz s2_lines = 0;
  for (uz k = 0; SHIMU_STAGE2_C_LINES[k]; k++) { sb_s(&s2src, SHIMU_STAGE2_C_LINES[k]); s2_lines++; }
  uz s2_hdr_cnt = 0, s2_hdr_bytes = 0;
  for (uz k = 0; SHIMU_STAGE2_SYSROOT_LINES[k]; k++) {
    cstr ln = SHIMU_STAGE2_SYSROOT_LINES[k];
    if (strncmp(ln, "@@@SHIMU_S2_HDR:", 16) == 0) s2_hdr_cnt++;
    else s2_hdr_bytes += strlen(ln);
  }

  if (verbose) {
    printf("shimu bootstrap: zero-GCC self-hosting C89 -> C99 compiler chain (linux-x86_64)\n");
    printf("  runtime   : %s (host_cc: bypassed; external_tools: 0)\n", SHIMU_RUNTIME_NAME);
    printf("  embedded  : stage1.c0 (%zu lines, %zu B) + s1_libc.c (%zu lines, %zu B) + stage2.c (%zu lines, %zu B) + sysroot (%zu headers, %zu B)\n",
           c0_lines, c0src.len, libc_lines, libcsrc.len, s2_lines, s2src.len, s2_hdr_cnt, s2_hdr_bytes);
    fflush(stdout);
  }

  /* [1/6] Stage-0 (in-process C0) -> s1_gen1 */
  i64 t1 = mono_now_ms();
  uz gen1_len = 0;
  u8 *gen1 = cc_compile_to_elf64_c(c0src.data, c0src.len, 1, NULL, &gen1_len);
  if (!gen1) { free(c0src.data); free(libcsrc.data); free(s2src.data); return V_NIL; }
  i64 dt1 = mono_now_ms() - t1;
  char gen1_sha[65];
  s1_sha256_hex_c(gen1, gen1_len, gen1_sha);
  if (verbose) {
    printf("  [1/6] stage0    : stage1.c0 -> s1_gen1 (static W^X ELF64, 0 external tools)\n");
    printf("                    %zu bytes, sha256=%s (%lld ms)\n", gen1_len, gen1_sha, (long long)dt1);
    fflush(stdout);
  }

  char gen2_sha[65] = "", gen3_sha[65] = "";
  uz gen2_len = 0, gen3_len = 0;
  char s2_g1_sha[65] = "", s2_g2_sha[65] = "", s2_g3_sha[65] = "";
  uz s2_g1_len = 0, s2_g2_len = 0, s2_g3_len = 0;
  int s1_fixpoint = 0, s2_fixpoint = 0, verified = 0;
  char smoke_out[256] = "";
  u8 *final_elf = gen1;
  uz final_len = gen1_len;
  u8 *s1_gen3_buf = NULL, *s2_gen3_buf = NULL;

  char tdir[PATH_MAX + 32];
  int have_tdir = (mk_priv_tmpdir_c("shimu_s2boot_", tdir, sizeof(tdir)) == 0);

#if (defined(__linux__) && defined(__x86_64__)) || defined(__shivm__)
  if (have_tdir && get_cap_provider("exec") &&
      CAP_OS && STREQ(CAP_OS, "linux") &&
      CAP_ARCH && (STREQ(CAP_ARCH, "x86_64") || STREQ(CAP_ARCH, "amd64"))) {
    char p_g1[PATH_MAX + 64], p_g2[PATH_MAX + 64], p_g3[PATH_MAX + 64];
    char p_s1c[PATH_MAX + 64], p_s1sr[PATH_MAX + 64], p_s1inc[PATH_MAX + 80], p_libc[PATH_MAX + 80];
    char p_s2c[PATH_MAX + 64], p_s2sr[PATH_MAX + 64], p_s2inc[PATH_MAX + 80];
    char p_s2g1[PATH_MAX + 64], p_s2g2[PATH_MAX + 64], p_s2g3[PATH_MAX + 64];
    char p_smkc[PATH_MAX + 64], p_smkb[PATH_MAX + 64];
    snprintf(p_g1,    sizeof(p_g1),    "%s/s1_gen1", tdir);
    snprintf(p_g2,    sizeof(p_g2),    "%s/s1_gen2", tdir);
    snprintf(p_g3,    sizeof(p_g3),    "%s/s1_gen3", tdir);
    snprintf(p_s1c,   sizeof(p_s1c),   "%s/stage1.c0", tdir);
    snprintf(p_s1sr,  sizeof(p_s1sr),  "%s/s1_sysroot", tdir);
    snprintf(p_s1inc, sizeof(p_s1inc), "%s/s1_sysroot/include", tdir);
    snprintf(p_libc,  sizeof(p_libc),  "%s/s1_sysroot/s1_libc.c", tdir);
    snprintf(p_s2c,   sizeof(p_s2c),   "%s/stage2.c", tdir);
    snprintf(p_s2sr,  sizeof(p_s2sr),  "%s/s2_sysroot", tdir);
    snprintf(p_s2inc, sizeof(p_s2inc), "%s/s2_sysroot/include", tdir);
    snprintf(p_s2g1,  sizeof(p_s2g1),  "%s/s2_gen1", tdir);
    snprintf(p_s2g2,  sizeof(p_s2g2),  "%s/s2_gen2", tdir);
    snprintf(p_s2g3,  sizeof(p_s2g3),  "%s/s2_gen3", tdir);
    snprintf(p_smkc,  sizeof(p_smkc),  "%s/smoke_c99.c", tdir);
    snprintf(p_smkb,  sizeof(p_smkb),  "%s/smoke_c99", tdir);

    if (!s1_write_bin_c(p_g1, gen1, gen1_len, 0755) ||
        !s1_write_bin_c(p_s1c, (const u8 *)c0src.data, c0src.len, 0644) ||
        !s1_write_bin_c(p_s2c, (const u8 *)s2src.data, s2src.len, 0644) ||
        !s1_install_inc_dir_c(p_s1inc) ||
        !s1_write_bin_c(p_libc, (const u8 *)libcsrc.data, libcsrc.len, 0644) ||
        !s2_install_sysroot_c(p_s2sr, NULL, NULL)) {
      rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: failed staging temporary workspace");
    }

    /* [2/6] Stage-1 C89 self-host & fixpoint: s1_gen1 -> s1_gen2 -> s1_gen3 */
    i64 t2 = mono_now_ms();
    char *av2[] = { p_g1, "-I", p_s1inc, p_libc, p_s1c, "-o", p_g2, NULL };
    int rc2 = 0; char *log2 = run_argv(av2, NULL, 0, &rc2, NULL);
    if (rc2 != 0) {
      Val *e = rerr("self/bootstrap: stage1 pass 1 (gen1 -> gen2) failed (rc=%d): %s", rc2, log2 ? log2 : "");
      free(log2); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log2); chmod(p_g2, 0755);
    u8 *g2_buf = s1_read_bin_c(p_g2, &gen2_len);
    if (!g2_buf || gen2_len < 64) {
      free(g2_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: s1_gen2 missing");
    }
    s1_sha256_hex_c(g2_buf, gen2_len, gen2_sha); free(g2_buf);

    char *av3[] = { p_g2, "-I", p_s1inc, p_libc, p_s1c, "-o", p_g3, NULL };
    int rc3 = 0; char *log3 = run_argv(av3, NULL, 0, &rc3, NULL);
    i64 dt23 = mono_now_ms() - t2;
    if (rc3 != 0) {
      Val *e = rerr("self/bootstrap: stage1 pass 2 (gen2 -> gen3) failed (rc=%d): %s", rc3, log3 ? log3 : "");
      free(log3); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log3); chmod(p_g3, 0755);
    s1_gen3_buf = s1_read_bin_c(p_g3, &gen3_len);
    if (!s1_gen3_buf || gen3_len < 64) {
      free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: s1_gen3 missing");
    }
    s1_sha256_hex_c(s1_gen3_buf, gen3_len, gen3_sha);
    s1_fixpoint = (gen2_len == gen3_len && strcmp(gen2_sha, gen3_sha) == 0);
    if (verbose) {
      printf("  [2/6] s1-fixpt  : s1_gen1 -> s1_gen2 -> s1_gen3 (C89, 0 host headers, 0 host libc)\n");
      printf("                    %zu bytes, sha256=%s (%lld ms)\n", gen3_len, gen3_sha, (long long)dt23);
      printf("                    PROOF: sha256(s1_gen2) %s sha256(s1_gen3) [%s]\n",
             s1_fixpoint ? "==" : "!=", s1_fixpoint ? "BIT-EXACT C89 FIXPOINT" : "FIXPOINT MISMATCH");
      fflush(stdout);
    }
    if (!s1_fixpoint) {
      free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: Stage-1 fixpoint mismatch (%s != %s)", gen2_sha, gen3_sha);
    }

    /* [3/6] Stage-2 gen1: s1_gen3(stage2.c + s1_libc.c) -> s2_gen1 (static ELF64) */
    i64 t_s2g1 = mono_now_ms();
    char *av_s2g1[] = { p_g3, "-I", p_s1inc, p_libc, p_s2c, "-o", p_s2g1, NULL };
    int rc_s2g1 = 0; char *log_s2g1 = run_argv(av_s2g1, NULL, 0, &rc_s2g1, NULL);
    i64 dt_s2g1 = mono_now_ms() - t_s2g1;
    if (rc_s2g1 != 0) {
      Val *e = rerr("self/bootstrap: stage2 gen1 build failed (rc=%d): %s", rc_s2g1, log_s2g1 ? log_s2g1 : "");
      free(log_s2g1); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log_s2g1); chmod(p_s2g1, 0755);
    u8 *s2g1_buf = s1_read_bin_c(p_s2g1, &s2_g1_len);
    if (!s2g1_buf || s2_g1_len < 64) {
      free(s2g1_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: s2_gen1 missing");
    }
    s1_sha256_hex_c(s2g1_buf, s2_g1_len, s2_g1_sha); free(s2g1_buf);
    if (verbose) {
      printf("  [3/6] stage2-g1 : s1_gen3(stage2.c + s1_libc.c) -> s2_gen1 (static W^X ELF64, 0 host gcc/as/ld)\n");
      printf("                    %zu bytes, sha256=%s (%lld ms)\n", s2_g1_len, s2_g1_sha, (long long)dt_s2g1);
      fflush(stdout);
    }

    /* [4/6] Stage-2 self-host pass 1: s2_gen1(stage2.c + s2_sysroot) -> s2_gen2 (dynamic ELF64) */
    i64 t_s2g2 = mono_now_ms();
    char *av_s2g2[] = { p_s2g1, "-I", p_s2inc, p_s2c, "-o", p_s2g2, NULL };
    int rc_s2g2 = 0; char *log_s2g2 = run_argv(av_s2g2, NULL, 0, &rc_s2g2, NULL);
    i64 dt_s2g2 = mono_now_ms() - t_s2g2;
    if (rc_s2g2 != 0) {
      Val *e = rerr("self/bootstrap: stage2 self-host pass 1 failed (rc=%d): %s", rc_s2g2, log_s2g2 ? log_s2g2 : "");
      free(log_s2g2); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log_s2g2); chmod(p_s2g2, 0755);
    u8 *s2g2_buf = s1_read_bin_c(p_s2g2, &s2_g2_len);
    if (!s2g2_buf || s2_g2_len < 64) {
      free(s2g2_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: s2_gen2 missing");
    }
    s1_sha256_hex_c(s2g2_buf, s2_g2_len, s2_g2_sha); free(s2g2_buf);
    if (verbose) {
      printf("  [4/6] s2-self   : s2_gen1(stage2.c + s2_sysroot) -> s2_gen2 (dynamic ELF64, libc.so.6, 0 ld/crt1.o)\n");
      printf("                    %zu bytes, sha256=%s (%lld ms)\n", s2_g2_len, s2_g2_sha, (long long)dt_s2g2);
      fflush(stdout);
    }

    /* [5/6] Stage-2 fixpoint pass 2: s2_gen2(stage2.c + s2_sysroot) -> s2_gen3 */
    i64 t_s2g3 = mono_now_ms();
    char *av_s2g3[] = { p_s2g2, "-I", p_s2inc, p_s2c, "-o", p_s2g3, NULL };
    int rc_s2g3 = 0; char *log_s2g3 = run_argv(av_s2g3, NULL, 0, &rc_s2g3, NULL);
    i64 dt_s2g3 = mono_now_ms() - t_s2g3;
    if (rc_s2g3 != 0) {
      Val *e = rerr("self/bootstrap: stage2 fixpoint pass 2 failed (rc=%d): %s", rc_s2g3, log_s2g3 ? log_s2g3 : "");
      free(log_s2g3); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log_s2g3); chmod(p_s2g3, 0755);
    s2_gen3_buf = s1_read_bin_c(p_s2g3, &s2_g3_len);
    if (!s2_gen3_buf || s2_g3_len < 64) {
      free(s2_gen3_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: s2_gen3 missing");
    }
    s1_sha256_hex_c(s2_gen3_buf, s2_g3_len, s2_g3_sha);
    s2_fixpoint = (s2_g2_len == s2_g3_len && strcmp(s2_g2_sha, s2_g3_sha) == 0);
    if (verbose) {
      printf("  [5/6] s2-fixpt  : s2_gen2(stage2.c + s2_sysroot) -> s2_gen3\n");
      printf("                    %zu bytes, sha256=%s (%lld ms)\n", s2_g3_len, s2_g3_sha, (long long)dt_s2g3);
      printf("                    PROOF: sha256(s2_gen2) %s sha256(s2_gen3) [%s]\n",
             s2_fixpoint ? "==" : "!=", s2_fixpoint ? "BIT-EXACT SELF-HOSTING FIXPOINT" : "FIXPOINT MISMATCH");
      fflush(stdout);
    }
    if (!s2_fixpoint) {
      free(s2_gen3_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: Stage-2 C99 fixpoint mismatch (%s != %s)", s2_g2_sha, s2_g3_sha);
    }

    /* [6/6] Live C99 smoke compile & execute via s2_gen3 */
    static const char S2_SMOKE_C[] =
      "#include <stdio.h>\n"
      "#include <stdlib.h>\n"
      "#include <stdarg.h>\n"
      "#include <string.h>\n"
      "typedef struct { int a; union { int i; double d; } u; } Box;\n"
      "typedef struct { unsigned int f1 : 3; unsigned int f2 : 5; int s3 : 4; } Bits;\n"
      "static int cmp_i(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }\n"
      "static void emit(const char *fmt, ...) {\n"
      "  char b1[128], b2[128]; va_list ap, ap2;\n"
      "  va_start(ap, fmt); va_copy(ap2, ap);\n"
      "  vsnprintf(b1, sizeof(b1), fmt, ap); vsnprintf(b2, sizeof(b2), fmt, ap2);\n"
      "  va_end(ap); va_end(ap2);\n"
      "  printf(\"%s match=%d\\n\", b1, strcmp(b1, b2) == 0);\n"
      "}\n"
      "int main(void) {\n"
      "  int sum = 0; for (int i = 1; i <= 10; i++) sum += i;\n"
      "  int arr[5] = { 42, 7, 19, 3, 100 }; qsort(arr, 5, sizeof(int), cmp_i);\n"
      "  Box *p = &(Box){ .a = 9, .u = { .d = 2.5 } };\n"
      "  Bits bf = { .f1 = 5, .f2 = 21, .s3 = -3 };\n"
      "  unsigned int bs = __builtin_bswap32(0x12345678U);\n"
      "  emit(\"sum=%d sorted=%d,%d,%d bf=%u,%u,%d d=%.1f bs=%x\",\n"
      "       sum, arr[0], arr[2], arr[4], bf.f1, bf.f2, bf.s3, p->u.d * 4.0 + (double)p->a, bs);\n"
      "  return 0;\n"
      "}\n";
    if (!s1_write_bin_c(p_smkc, (const u8 *)S2_SMOKE_C, sizeof(S2_SMOKE_C) - 1, 0644)) {
      free(s2_gen3_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: failed writing C99 smoke probe");
    }
    i64 t6 = mono_now_ms();
    char *av6c[] = { p_s2g3, "-I", p_s2inc, p_smkc, "-o", p_smkb, NULL };
    int rc6c = 0; char *log6c = run_argv(av6c, NULL, 0, &rc6c, NULL);
    if (rc6c != 0) {
      Val *e = rerr("self/bootstrap: C99 smoke compile failed (rc=%d): %s", rc6c, log6c ? log6c : "");
      free(log6c); free(s2_gen3_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      return e;
    }
    free(log6c); chmod(p_smkb, 0755);
    char *av6r[] = { p_smkb, NULL };
    int rc6r = 0; char *out6r = run_argv(av6r, NULL, 0, &rc6r, NULL);
    i64 dt6 = mono_now_ms() - t6;
    if (out6r) {
      strip_trailing_nl(out6r);
      snprintf(smoke_out, sizeof(smoke_out), "%s", out6r);
      free(out6r);
    }
    verified = (s1_fixpoint && s2_fixpoint && rc6r == 0 &&
                STREQ(smoke_out, "sum=55 sorted=3,19,100 bf=5,21,-3 d=19.0 bs=78563412 match=1"));
    if (verbose) {
      printf("  [6/6] c99-smoke : s2_gen3(for-init/compound-lit/bitfields/va_copy/qsort/double/bswap32) -> ELF64 -> exec\n");
      printf("                    rc=%d, out=\"%s\" (%lld ms)\n", rc6r, smoke_out, (long long)dt6);
      fflush(stdout);
    }
    if (!verified) {
      free(s2_gen3_buf); free(s1_gen3_buf); rm_rf(tdir); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: C99 smoke verification failed (rc=%d, out=\"%s\")", rc6r, smoke_out);
    }
    final_elf = s2_gen3_buf;
    final_len = s2_g3_len;
  } else if (verbose) {
    printf("  [2-6] selfhost  : skipped (exec capability denied or temp workspace unavailable)\n");
    fflush(stdout);
  }
#else
  if (verbose) {
    printf("  [2-6] selfhost  : skipped (cross-compiled linux-x86_64 ELF64 on non-linux-x86_64 host)\n");
    fflush(stdout);
  }
#endif
  if (have_tdir) rm_rf(tdir);

  /* Atomic install of final compiler + companion sysroot (Stage-2 C99 headers + Stage-1 C89 + s1_libc.c) */
  char tpath[PATH_MAX + 32];
  snprintf(tpath, sizeof(tpath), "%s.tmp.%ld", out_path, (long)getpid());
  if (!require_fs_root_c(tpath, 0)) {
    free(s2_gen3_buf); free(s1_gen3_buf); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
    return V_NIL;
  }
  int fd = open(tpath, O_CREAT | O_WRONLY | O_EXCL | O_NOFOLLOW, 0755);
  if (fd < 0) {
    free(s2_gen3_buf); free(s1_gen3_buf); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
    RERR("self/bootstrap: cannot write '%s'", out_path);
  }
  uz wr = 0;
  while (wr < final_len) {
    ssize_t w = write(fd, final_elf + wr, final_len - wr);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) {
      close(fd); unlink(tpath);
      free(s2_gen3_buf); free(s1_gen3_buf); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
      RERR("self/bootstrap: write failed");
    }
    wr += (uz)w;
  }
  close(fd);
  chmod(tpath, 0755);
  if (rename(tpath, out_path) != 0) {
    unlink(tpath);
    free(s2_gen3_buf); free(s1_gen3_buf); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
    RERR("self/bootstrap: failed moving '%s'", out_path);
  }

  /* Install Stage-2 C99 sysroot + s1_libc.c + companion Stage-1 C89 compiler & headers */
  char s1_bin_out[PATH_MAX + 64], s1_inc_out[PATH_MAX + 64], s1_lc_out[PATH_MAX + 64];
  snprintf(s1_bin_out, sizeof(s1_bin_out), "%s/stage1", sysroot_out);
  snprintf(s1_inc_out, sizeof(s1_inc_out), "%s/stage1_include", sysroot_out);
  snprintf(s1_lc_out,  sizeof(s1_lc_out),  "%s/s1_libc.c", sysroot_out);
  if (!s2_install_sysroot_c(sysroot_out, NULL, NULL) ||
      !s1_install_inc_dir_c(s1_inc_out) ||
      !s1_write_bin_c(s1_lc_out, (const u8 *)libcsrc.data, libcsrc.len, 0644) ||
      !s1_write_bin_c(s1_bin_out, s1_gen3_buf ? s1_gen3_buf : gen1, s1_gen3_buf ? gen3_len : gen1_len, 0755)) {
    free(s2_gen3_buf); free(s1_gen3_buf); free(gen1); free(c0src.data); free(libcsrc.data); free(s2src.data);
    RERR("self/bootstrap: failed installing sysroot '%s'", sysroot_out);
  }

  free(s2_gen3_buf);
  free(s1_gen3_buf);
  free(gen1);
  free(c0src.data);
  free(libcsrc.data);
  free(s2src.data);

  i64 total_ms = mono_now_ms() - t_all0;
  if (verbose) {
    printf("  installed : %s (%zu bytes, %s, verified=%s, total=%lld ms)\n",
           out_path, final_len,
           s2_fixpoint ? "Stage-2 C99-subset compiler: linux-x86_64|linux-arm64|macos-arm64|windows-x86_64|wasm32"
                       : "Stage-1 C89 compiler (static W^X ELF64)",
           verified ? "true" : "false", (long long)total_ms);
    printf("  sysroot   : %s (%zu C99/POSIX/Win32 headers + Stage-1 C89 + s1_libc.c)\n", sysroot_out, s2_hdr_cnt);
    printf("  invoke    : %s -I %s/include prog.c -o prog\n", out_path, sysroot_out);
    printf("              or: shimu --cc --stage2 prog.c -o prog\n");
    printf("              cross: %s --target linux-arm64|macos-arm64|windows-x86_64|wasm32 -I %s/include prog.c -o out\n",
           out_path, sysroot_out);
    fflush(stdout);
  }

  Val *m = mkm();
  mput(m, "ok", V_TRUE);
  mputs(m, "path", out_path);
  mputs(m, "sysroot", sysroot_out);
  mputs(m, "stage1_path", s1_bin_out);
  mputs(m, "stage1_include", s1_inc_out);
  mputi(m, "bytes", (i64)final_len);
  mputs(m, "target", "linux-x86_64");
  mputs(m, "compiler", s2_fixpoint ? "shimu-stage2" : "shimu-stage1");
  mputs(m, "runtime", s2_fixpoint ? "stage2-c99" : "stage1-c89");
  mputi(m, "gen1_bytes", (i64)gen1_len);
  mputs(m, "gen1_sha256", gen1_sha);
  mputi(m, "gen2_bytes", (i64)gen2_len);
  mputs(m, "gen2_sha256", gen2_sha);
  mputi(m, "gen3_bytes", (i64)gen3_len);
  mputs(m, "gen3_sha256", gen3_sha);
  mput(m, "s1_fixpoint", s1_fixpoint ? V_TRUE : V_FALSE);
  mputi(m, "s2_gen1_bytes", (i64)s2_g1_len);
  mputs(m, "s2_gen1_sha256", s2_g1_sha);
  mputi(m, "s2_gen2_bytes", (i64)s2_g2_len);
  mputs(m, "s2_gen2_sha256", s2_g2_sha);
  mputi(m, "s2_gen3_bytes", (i64)s2_g3_len);
  mputs(m, "s2_gen3_sha256", s2_g3_sha);
  mput(m, "s2_fixpoint", s2_fixpoint ? V_TRUE : V_FALSE);
  mput(m, "fixpoint", (s1_fixpoint && s2_fixpoint) ? V_TRUE : V_FALSE);
  mputs(m, "smoke_out", smoke_out);
  mput(m, "verified", verified ? V_TRUE : V_FALSE);
  mputi(m, "elapsed_ms", total_ms);
  return m;
}

static u8 *cc_compile_stage2_wasm32_c(cstr user_src, uz user_len, int use_preamble, int use_long64, Val *defines_map, uz *wasm_len_out) {
  uz total_len = user_len;
  int ndefs = defines_map ? (int)ML(defines_map) : 0;
  for (int i = 0; i < ndefs; i++) {
    total_len += strlen(MK(defines_map, (uz)i)) + MV(defines_map, (uz)i)->u.str.len + 16;
  }
  if (total_len > CC_MAX_SRC_BYTES) { rerr("cc/compile: source + defines exceeds 512 KiB limit"); return NULL; }
  const char **dkeys = NULL, **dvals = NULL;
  if (ndefs > 0) {
    dkeys = (const char **)xcalloc((uz)ndefs, sizeof(const char *));
    dvals = (const char **)xcalloc((uz)ndefs, sizeof(const char *));
    for (int i = 0; i < ndefs; i++) {
      dkeys[i] = MK(defines_map, (uz)i);
      dvals[i] = SS(MV(defines_map, (uz)i));
    }
  }
  unsigned char *wbuf = NULL;
  long wlen = 0;
  char errbuf[512];
  int ok = s2_compile_wasm32_inproc(user_src, (long)user_len, use_preamble ? 0 : 1, use_long64 ? 1 : 0,
                                    dkeys, dvals, ndefs, &wbuf, &wlen, errbuf, (long)sizeof(errbuf));
  free(dkeys);
  free(dvals);
  if (!ok || !wbuf || wlen <= 0) {
    free(wbuf);
    rerr("cc/compile: %s", errbuf[0] ? errbuf : "stage2 wasm32 compilation failed");
    return NULL;
  }
  if ((uz)wlen > CC_MAX_ELF_BYTES) {
    free(wbuf);
    rerr("cc/compile: wasm32 output exceeds 4 MiB limit");
    return NULL;
  }
  *wasm_len_out = (uz)wlen;
  return (u8 *)wbuf;
}

static Val *call_builtin_cc_c(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  FN("cc/compile") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    Val *optm = NULL;
    if (argc == 2) { EXP_T(1, T_MAP); optm = args[1]; }
    int preamble = 1, target = CC_TGT_X86_64, use_c99 = 0, use_long64 = 0; Val *defines = NULL;
    if (!cc_parse_opts_c("cc/compile", optm, &preamble, &defines, &target, &use_c99, &use_long64)) return V_NIL;
    if (use_c99 && target != CC_TGT_WASM32) {
      RERR("cc/compile: c99 in-process mode is supported for target \"wasm32\" (use shimu-cc --stage2 for native C99)");
    }
    if (use_long64 && !(target == CC_TGT_WASM32 && use_c99)) {
      RERR("cc/compile: long64 option requires target \"wasm32\" with c99 true");
    }
    uz elen = 0;
    u8 *elf = (target == CC_TGT_WASM32 && use_c99)
      ? cc_compile_stage2_wasm32_c(A0S, A0SL, preamble, use_long64, defines, &elen)
      : (target == CC_TGT_X86_64)
        ? cc_compile_to_elf64_c(A0S, A0SL, preamble, defines, &elen)
        : (target == CC_TGT_WINDOWS_X64)
          ? cc_compile_to_win64_pe_c(A0S, A0SL, preamble, defines, &elen)
          : (target == CC_TGT_WASM32)
            ? cc_compile_to_wasm32_c(A0S, A0SL, preamble, defines, &elen)
            : cc_compile_arm64_c(A0S, A0SL, preamble, defines, target == CC_TGT_MACOS_ARM64 ? 1 : 0, &elen);
    if (!elf) return V_NIL;
    Val *res = bytes_to_val_list_c(elf, elen);
    free(elf);
    return res;
  }
  FN("cc/exec") {
    CHK_AC(1, 2);
    if (!require_cap("exec") || !require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR);
    Val *optm = NULL, *arg_list = NULL, *proc_opts = NULL;
    if (argc == 2) {
      EXP_T(1, T_MAP); optm = args[1];
      int f = 0;
      Val *v = mget(optm, "args", &f);
      if (f) {
        if (!expect_t("cc/exec args", v, T_LIST)) return V_NIL;
        FOR(i, LL(v)) if (!expect_t("cc/exec args item", LI(v, i), T_STR)) return V_NIL;
        arg_list = v;
      }
      proc_opts = mkm();
      static cstr pkeys[] = {"stdin", "stdin_bytes", "cwd", "env", "timeout_ms", NULL};
      for (int k = 0; pkeys[k]; k++) {
        v = mget(optm, pkeys[k], &f);
        if (f) {
          if (STREQ(pkeys[k], "cwd")) {
            if (!expect_t("cc/exec cwd", v, T_STR)) return V_NIL;
            if (!require_fs_root_c(SS(v), 1)) return V_NIL;
          }
          mput(proc_opts, pkeys[k], v);
        }
      }
    }
    int preamble = 1, target = CC_TGT_X86_64, use_c99 = 0, use_long64 = 0; Val *defines = NULL;
    if (!cc_parse_opts_c("cc/exec", optm, &preamble, &defines, &target, &use_c99, &use_long64)) return V_NIL;
    if (use_c99 || use_long64) {
      RERR("cc/exec: c99/long64 in-process options are only supported on cc/compile with target \"wasm32\"");
    }
    int host_tgt = -1;
#if defined(__linux__) && defined(__x86_64__)
    host_tgt = CC_TGT_X86_64;
#elif defined(__linux__) && defined(__aarch64__)
    host_tgt = CC_TGT_LINUX_ARM64;
#elif defined(__APPLE__) && defined(__aarch64__)
    host_tgt = CC_TGT_MACOS_ARM64;
#elif (defined(_WIN32) || defined(__CYGWIN__) || defined(__MSYS__)) && defined(__x86_64__)
    host_tgt = CC_TGT_WINDOWS_X64;
#elif defined(__shivm__)
    if (STREQ(CAP_OS, "linux") && (STREQ(CAP_ARCH, "x86_64") || STREQ(CAP_ARCH, "amd64"))) host_tgt = CC_TGT_X86_64;
    else if (STREQ(CAP_OS, "linux") && (STREQ(CAP_ARCH, "arm64") || STREQ(CAP_ARCH, "aarch64"))) host_tgt = CC_TGT_LINUX_ARM64;
    else if (STREQ(CAP_OS, "macos") && (STREQ(CAP_ARCH, "arm64") || STREQ(CAP_ARCH, "aarch64"))) host_tgt = CC_TGT_MACOS_ARM64;
    else if (STREQ(CAP_OS, "windows") && (STREQ(CAP_ARCH, "x86_64") || STREQ(CAP_ARCH, "amd64"))) host_tgt = CC_TGT_WINDOWS_X64;
#endif
    int has_explicit_tgt = 0;
    if (optm) { int ft = 0; (void)mget(optm, "target", &ft); has_explicit_tgt = ft; }
    if (!has_explicit_tgt && host_tgt >= 0) target = host_tgt;
    if (host_tgt < 0 || target != host_tgt) {
      RERR("cc/exec: native execution requires a matching host (linux-x86_64, linux-arm64, macos-arm64, or windows-x86_64; use cc/compile to cross-emit)");
    }
    uz elen = 0;
    u8 *elf = (target == CC_TGT_X86_64)
      ? cc_compile_to_elf64_c(A0S, A0SL, preamble, defines, &elen)
      : (target == CC_TGT_WINDOWS_X64)
        ? cc_compile_to_win64_pe_c(A0S, A0SL, preamble, defines, &elen)
        : cc_compile_arm64_c(A0S, A0SL, preamble, defines, target == CC_TGT_MACOS_ARM64 ? 1 : 0, &elen);
    if (!elf) return V_NIL;
    char tdir[PATH_MAX];
    if (mk_priv_tmpdir_c("shimu_ccx_", tdir, sizeof(tdir)) != 0) {
      free(elf); RERR("cc/exec: cannot create private temp dir");
    }
    char bpath[PATH_MAX + 32];
    snprintf(bpath, sizeof(bpath), "%s/%s", tdir, target == CC_TGT_WINDOWS_X64 ? "a.exe" : "a.out");
    int fd = open(bpath, O_CREAT | O_WRONLY | O_EXCL, 0700);
    if (fd < 0) {
      rmdir(tdir); free(elf);
      RERR("cc/exec: cannot write temp executable");
    }
    uz wr = 0;
    while (wr < elen) {
      ssize_t w = write(fd, elf + wr, elen - wr);
      if (w < 0 && errno == EINTR) continue;
      if (w <= 0) { close(fd); unlink(bpath); rmdir(tdir); free(elf); RERR("cc/exec: write failed"); }
      wr += (uz)w;
    }
    close(fd);
#if defined(__shivm__)
    if (target != CC_TGT_WINDOWS_X64) (void)chmod(bpath, 0700);
#endif
    free(elf);
    Val *run_av = mkl();
    lpush(run_av, mks(bpath));
    if (arg_list) { FOR(i, LL(arg_list)) lpush(run_av, LI(arg_list, i)); }
    Val *res = run_proc_c(run_av, proc_opts);
    unlink(bpath);
    rmdir(tdir);
    if (g_err && g_err_msg && strncmp(g_err_msg, "proc/run: ", 10) == 0) {
      char *nm2 = (char *)xcalloc(strlen(g_err_msg) + 1, 1);
      memcpy(nm2, "cc/exec: ", 9);
      strcpy(nm2 + 9, g_err_msg + 10);
      free(g_err_msg); g_err_msg = nm2;
    }
    CHK_ERR();
    mputi(res, "elf_bytes", (i64)elen);
    return res;
  }
  FN("self/bootstrap") {
    CHK_AC(0, 2);
    cstr out_arg = NULL;
    int verbose = 0;
    if (argc >= 1 && args[0]->type != T_NIL) { EXP_T(0, T_STR); out_arg = A0S; }
    if (argc == 2) {
      EXP_T(1, T_MAP);
      int fv = 0;
      Val *vv = mget(args[1], "verbose", &fv);
      if (fv && vv->type == T_BOOL && vv->u.b) verbose = 1;
    }
    return do_self_bootstrap_c(out_arg, verbose);
  }
  return V_UNHANDLED;
}
