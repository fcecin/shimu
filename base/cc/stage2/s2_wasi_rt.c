/* ============================================================================
 * base/cc/stage2/s2_wasi_rt.c — Built-in C Runtime for wasm32
 *
 * The runtime is C source text in C89 string literals. The compiler parses it
 * after the program with `G_WEAK_DEFS=1`, so a definition in the program wins.
 * collect_imports() drops each function that the program does not use.
 *
 * `S2_CORE_RT` is pure C with zero imports. A reactor and a WASI command load it.
 *   - malloc / calloc / realloc / free (power-of-2 free lists over memory.grow)
 *   - memcpy / memmove / memset / memcmp / strlen / strcmp / strncmp / strcpy /
 *     strncpy / strcat / strchr / strrchr / strstr
 *   - vsnprintf / snprintf / sprintf
 *   - qsort (O(n log n) heapsort) / atoi / atol / strtol / strtoll / strtoul /
 *     strtoull
 *
 * `S2_WASI_RT` needs WASI Preview 1 imports. Only a WASI command loads it.
 *   - exit / abort
 *   - fopen (preopen-aware) / fclose / fread / fwrite / fseek / ftell / fflush /
 *     fputc / fputs / putchar / puts / stdin / stdout / stderr
 *   - vfprintf / fprintf / printf
 *   - __s2_wasi_start (arguments, preopen scan, main, proc_exit)
 * ============================================================================ */

#include "s2.h"

/* Two rules keep the core free of cost and of name conflicts.
 *   - The core has no string literal and no initialized object. An unused function
 *     goes away, but bytes in `.rodata` and `.data` always reach the module.
 *   - A core function calls only `static` helpers with the prefix `_w_`. A program
 *     can then define a variable such as `int free;`. */
static const char *const S2_CORE_RT[] = {
  /* The backend gives one opcode for each of these calls */
  "unsigned int __wasm_memory_size(void);\n",
  "int __wasm_memory_grow(int d);\n",
  "unsigned int __wasm_heap_base(void);\n",

  /* Memory and strings */
  "void *memcpy(void *d, const void *s, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
  "  if (n >= 8U && (((unsigned int)a & 3U) == ((unsigned int)b & 3U))) {\n",
  "    while (n > 0U && ((unsigned int)a & 3U)) { *a++ = *b++; n--; }\n",
  "    unsigned int *aw = (unsigned int *)a; const unsigned int *bw = (const unsigned int *)b;\n",
  "    while (n >= 16U) { aw[0]=bw[0]; aw[1]=bw[1]; aw[2]=bw[2]; aw[3]=bw[3]; aw += 4; bw += 4; n -= 16U; }\n",
  "    while (n >= 4U) { *aw++ = *bw++; n -= 4U; }\n",
  "    a = (unsigned char *)aw; b = (const unsigned char *)bw;\n",
  "  }\n",
  "  while (n-- > 0U) *a++ = *b++;\n",
  "  return d;\n",
  "}\n",
  "void *memmove(void *d, const void *s, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
  "  unsigned int i;\n",
  "  if (a < b) { return memcpy(d, s, n); }\n",
  "  else if (a > b) { for (i = n; i > 0; i--) a[i - 1] = b[i - 1]; }\n",
  "  return d;\n",
  "}\n",
  "void *memset(void *d, int c, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; unsigned char v = (unsigned char)c;\n",
  "  if (n >= 8U) {\n",
  "    while (n > 0U && ((unsigned int)a & 3U)) { *a++ = v; n--; }\n",
  "    unsigned int w = (unsigned int)v; w |= w << 8; w |= w << 16;\n",
  "    unsigned int *aw = (unsigned int *)a;\n",
  "    while (n >= 16U) { aw[0]=w; aw[1]=w; aw[2]=w; aw[3]=w; aw += 4; n -= 16U; }\n",
  "    while (n >= 4U) { *aw++ = w; n -= 4U; }\n",
  "    a = (unsigned char *)aw;\n",
  "  }\n",
  "  while (n-- > 0U) *a++ = v;\n",
  "  return d;\n",
  "}\n",
  "int memcmp(const void *a, const void *b, unsigned int n) {\n",
  "  const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;\n",
  "  unsigned int i; for (i = 0; i < n; i++) if (p[i] != q[i]) return (int)p[i] - (int)q[i];\n",
  "  return 0;\n",
  "}\n",
  "static unsigned int _w_slen(const char *s) { unsigned int n = 0U; while (s[n]) n++; return n; }\n",
  "static int _w_sncmp(const char *a, const char *b, unsigned int n) {\n",
  "  while (n > 0U && *a && *a == *b) { a++; b++; n--; }\n",
  "  if (n == 0U) return 0; return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
  "}\n",
  "unsigned int strlen(const char *s) { return _w_slen(s); }\n",
  "int strcmp(const char *a, const char *b) {\n",
  "  while (*a && *a == *b) { a++; b++; } return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
  "}\n",
  "int strncmp(const char *a, const char *b, unsigned int n) { return _w_sncmp(a, b, n); }\n",
  "char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }\n",
  "char *strncpy(char *d, const char *s, unsigned int n) {\n",
  "  unsigned int i = 0; while (i < n && s[i]) { d[i] = s[i]; i++; }\n",
  "  while (i < n) { d[i] = 0; i++; } return d;\n",
  "}\n",
  "char *strcat(char *d, const char *s) { char *r = d; while (*d) d++; while ((*d++ = *s++) != 0) {} return r; }\n",
  "char *strchr(const char *s, int c) {\n",
  "  for (; ; s++) { if ((unsigned char)*s == (unsigned char)c) return (char *)s; if (!*s) return (char *)0; }\n",
  "}\n",
  "char *strrchr(const char *s, int c) {\n",
  "  const char *last = (const char *)0;\n",
  "  for (; ; s++) { if ((unsigned char)*s == (unsigned char)c) last = s; if (!*s) return (char *)last; }\n",
  "}\n",
  "char *strstr(const char *h, const char *n) {\n",
  "  unsigned int nl = _w_slen(n); if (!nl) return (char *)h;\n",
  "  for (; *h; h++) { if (*h == *n && _w_sncmp(h, n, nl) == 0) return (char *)h; }\n",
  "  return (char *)0;\n",
  "}\n",

  /* Heap. A program that defines `malloc` owns the heap. The runtime then takes
   * memory from that `malloc` only. It gives no `free` and no `realloc`, because
   * they read the block header of the runtime allocator. */
  "#ifdef _S2_PROG_MALLOC\n",
  "void *malloc(unsigned int n);\n",
  "static void *_w_malloc(unsigned int n) { return malloc(n); }\n",
  "#ifdef _S2_PROG_FREE\n",
  "void free(void *ptr);\n",
  "static void _w_free(void *ptr) { free(ptr); }\n",
  "#else\n",
  "static void _w_free(void *ptr) { (void)ptr; }\n",
  "#endif\n",
  "#else\n",
  "static unsigned int _w_heap_cur;\n",
  "static unsigned int _w_flist[28];\n",
  "static int _w_sz_class(unsigned int n) {\n",
  "  int c = 0; unsigned int b = 16U;\n",
  "  while (c < 27 && b < n) { b <<= 1; c++; }\n",
  "  return c;\n",
  "}\n",
  /* Grow by 16 pages, or by the exact need when the memory limit is near */
  "static unsigned int _w_sbrk(unsigned int n) {\n",
  "  unsigned int base, end, cur_bytes, need;\n",
  "  if (!_w_heap_cur) _w_heap_cur = __wasm_heap_base();\n",
  "  if (_w_heap_cur > 0xFFFFFFF0U) return 0U;\n",
  "  base = (_w_heap_cur + 15U) & ~15U;\n",
  "  end = base + n;\n",
  "  if (end < base) return 0U;\n",
  "  cur_bytes = __wasm_memory_size() << 16;\n",
  "  if (end > cur_bytes) {\n",
  "    need = ((end - cur_bytes) + 65535U) >> 16;\n",
  "    if ((need >= 16U || __wasm_memory_grow(16) < 0) && __wasm_memory_grow((int)need) < 0) return 0U;\n",
  "  }\n",
  "  _w_heap_cur = end;\n",
  "  return base;\n",
  "}\n",
  "static void *_w_malloc(unsigned int n) {\n",
  "  int c; unsigned int bsz, p;\n",
  "  if (n > 0x7FFFFFF0U) return (void *)0;\n",
  "  if (n == 0U) n = 1U;\n",
  "  c = _w_sz_class(n);\n",
  "  bsz = 16U << c;\n",
  "  if (bsz < n) bsz = (n + 15U) & ~15U;\n",
  "  if (c < 27 && _w_flist[c]) {\n",
  "    p = _w_flist[c];\n",
  "    _w_flist[c] = *(unsigned int *)(p + 16U);\n",
  "    *(unsigned int *)(p + 4U) = n;\n",
  "    return (void *)(p + 16U);\n",
  "  }\n",
  "  p = _w_sbrk(16U + bsz);\n",
  "  if (!p) return (void *)0;\n",
  "  *(unsigned int *)p = bsz;\n",
  "  *(unsigned int *)(p + 4U) = n;\n",
  "  *(unsigned int *)(p + 8U) = (unsigned int)c;\n",
  "  return (void *)(p + 16U);\n",
  "}\n",
  "static void _w_free(void *ptr) {\n",
  "  unsigned int p, c;\n",
  "  if (!ptr) return;\n",
  "  p = (unsigned int)ptr - 16U;\n",
  "  c = *(unsigned int *)(p + 8U);\n",
  "  if (c < 27U) {\n",
  "    *(unsigned int *)(p + 16U) = _w_flist[c];\n",
  "    _w_flist[c] = p;\n",
  "  }\n",
  "}\n",
  "void *malloc(unsigned int n) { return _w_malloc(n); }\n",
  "void free(void *ptr) { _w_free(ptr); }\n",
  "void *realloc(void *ptr, unsigned int n) {\n",
  "  unsigned int p, cap, old, i; unsigned char *q;\n",
  "  if (!ptr) return _w_malloc(n);\n",
  "  if (n == 0U) { _w_free(ptr); return (void *)0; }\n",
  "  p = (unsigned int)ptr - 16U;\n",
  "  cap = *(unsigned int *)p;\n",
  "  old = *(unsigned int *)(p + 4U);\n",
  "  if (n <= cap) { *(unsigned int *)(p + 4U) = n; return ptr; }\n",
  "  q = (unsigned char *)_w_malloc(n);\n",
  "  if (!q) return (void *)0;\n",
  "  for (i = 0U; i < old; i++) q[i] = ((unsigned char *)ptr)[i];\n",
  "  _w_free(ptr);\n",
  "  return q;\n",
  "}\n",
  "#endif\n",
  "static void *_w_zalloc(unsigned int n) {\n",
  "  unsigned char *p = (unsigned char *)_w_malloc(n); unsigned int i;\n",
  "  if (p) for (i = 0U; i < n; i++) p[i] = 0;\n",
  "  return p;\n",
  "}\n",
  "void *calloc(unsigned int cnt, unsigned int sz) {\n",
  "  if (cnt > 0U && sz > 0x7FFFFFFFU / cnt) return (void *)0;\n",
  "  return _w_zalloc(cnt * sz);\n",
  "}\n",

  /* Format output. `%e` and `%g` print like `%f`. A value of 1e18 or more prints with
   * an exponent. Digits come from double arithmetic, so a long precision is inexact. */
  "static void _w_putch(char *b, unsigned int sz, unsigned int *pos, int ch) {\n",
  "  if (b && sz > 0U && *pos < sz - 1U) b[*pos] = (char)ch;\n",
  "  (*pos)++;\n",
  "}\n",
  "static void _w_putstr(char *b, unsigned int sz, unsigned int *pos, const char *s, int n, int w, int left, int padc) {\n",
  "  int pad = w > n ? w - n : 0, i;\n",
  "  if (!left) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, padc);\n",
  "  for (i = 0; i < n; i++) _w_putch(b, sz, pos, (unsigned char)s[i]);\n",
  "  if (left) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "}\n",
  /* `pfx` is 0, or 'x' or 'X' for a hex prefix, or '0' for a leading octal zero */
  "static void _w_fmtu(char *b, unsigned int sz, unsigned int *pos, unsigned long long v, unsigned int base, int up, int signch, int w, int left, int zpad, int prec, int pfx) {\n",
  "  char tmp[64]; int n = 0, i, zprec, tot, pad;\n",
  "  if (v == 0ULL) { if (prec != 0) tmp[n++] = '0'; }\n",
  "  while (v > 0ULL) {\n",
  "    int d = (int)(v % (unsigned long long)base);\n",
  "    tmp[n++] = (char)(d < 10 ? '0' + d : (up ? 'A' : 'a') + d - 10);\n",
  "    v /= (unsigned long long)base;\n",
  "  }\n",
  "  zprec = (prec > n) ? (prec - n) : 0;\n",
  "  if (pfx == '0') { if (zprec == 0 && (n == 0 || tmp[n - 1] != '0')) zprec = 1; pfx = 0; }\n",
  "  if (prec >= 0) zpad = 0;\n",
  "  tot = n + zprec + (pfx ? 2 : 0) + (signch ? 1 : 0); pad = w > tot ? w - tot : 0;\n",
  "  if (!left && !zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "  if (signch) _w_putch(b, sz, pos, signch);\n",
  "  if (pfx) { _w_putch(b, sz, pos, '0'); _w_putch(b, sz, pos, pfx); }\n",
  "  if (!left && zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, '0');\n",
  "  for (i = 0; i < zprec; i++) _w_putch(b, sz, pos, '0');\n",
  "  for (i = n - 1; i >= 0; i--) _w_putch(b, sz, pos, tmp[i]);\n",
  "  if (left) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "}\n",
  "static void _w_fmtf(char *b, unsigned int sz, unsigned int *pos, double d, int prec, int w, int left, int zpad, int signch) {\n",
  "  char tmp[128]; int neg = 0, n = 0, i, pfx = 0;\n",
  "  if (d != d) { tmp[0] = 'n'; tmp[1] = 'a'; tmp[2] = 'n'; _w_putstr(b, sz, pos, tmp, 3, w, left, ' '); return; }\n",
  "  if (d < 0.0 || (d == 0.0 && 1.0 / d < 0.0)) { neg = 1; d = -d; signch = '-'; }\n",
  "  if ((d - d) != 0.0) {\n",
  "    if (signch) tmp[n++] = (char)signch;\n",
  "    tmp[n++] = 'i'; tmp[n++] = 'n'; tmp[n++] = 'f';\n",
  "    _w_putstr(b, sz, pos, tmp, n, w, left, ' ');\n",
  "    return;\n",
  "  }\n",
  "  if (prec < 0) prec = 6;\n",
  "  if (prec > 18) prec = 18;\n",
  "  if (d >= 1.0e18) {\n",
  "    int exp10 = 0; double m = d;\n",
  "    while (m >= 10.0) { m *= 0.1; exp10++; }\n",
  "    _w_fmtf(b, sz, pos, neg ? -m : m, prec > 6 ? 6 : prec, 0, 0, 0, signch);\n",
  "    _w_putch(b, sz, pos, 'e'); _w_putch(b, sz, pos, '+');\n",
  "    _w_fmtu(b, sz, pos, (unsigned long long)exp10, 10U, 0, 0, 2, 0, 1, -1, 0);\n",
  "    return;\n",
  "  }\n",
  "  { double frac, half = 0.5; unsigned long long ip;\n",
  "    for (i = 0; i < prec; i++) half *= 0.1;\n",
  "    d += half;\n",
  "    ip = (unsigned long long)d;\n",
  "    frac = d - (double)ip;\n",
  "    { char ib[32]; int in = 0;\n",
  "      if (ip == 0ULL) ib[in++] = '0'; else { while (ip > 0ULL) { ib[in++] = (char)('0' + (ip % 10ULL)); ip /= 10ULL; } }\n",
  "      for (i = in - 1; i >= 0; i--) tmp[n++] = ib[i];\n",
  "    }\n",
  "    if (prec > 0) {\n",
  "      tmp[n++] = '.';\n",
  "      for (i = 0; i < prec; i++) {\n",
  "        int dig;\n",
  "        frac *= 10.0;\n",
  "        dig = (int)frac; if (dig < 0) dig = 0; if (dig > 9) dig = 9;\n",
  "        tmp[n++] = (char)('0' + dig);\n",
  "        frac -= (double)dig;\n",
  "      }\n",
  "    }\n",
  "  }\n",
  "  pfx = signch ? 1 : 0;\n",
  "  { int pad = w > (n + pfx) ? w - (n + pfx) : 0;\n",
  "    if (!left && !zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "    if (signch) _w_putch(b, sz, pos, signch);\n",
  "    if (!left && zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, '0');\n",
  "    for (i = 0; i < n; i++) _w_putch(b, sz, pos, (unsigned char)tmp[i]);\n",
  "    if (left) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "  }\n",
  "}\n",
  "static int _w_vfmt(char *buf, unsigned int sz, const char *fmt, char *ap) {\n",
  "  unsigned int pos = 0U;\n",
  "  while (*fmt) {\n",
  "    int left = 0, zpad = 0, plus = 0, sp = 0, alt = 0, w = 0, prec = -1, lcnt = 0, hcnt = 0;\n",
  "    if (*fmt != '%') { _w_putch(buf, sz, &pos, (unsigned char)*fmt++); continue; }\n",
  "    fmt++;\n",
  "    while (*fmt == '-' || *fmt == '+' || *fmt == ' ' || *fmt == '#' || *fmt == '0') {\n",
  "      if (*fmt == '-') left = 1; else if (*fmt == '0') zpad = 1;\n",
  "      else if (*fmt == '+') plus = 1; else if (*fmt == ' ') sp = 1; else if (*fmt == '#') alt = 1;\n",
  "      fmt++;\n",
  "    }\n",
  "    if (*fmt == '*') { w = __builtin_va_arg(ap, int); if (w < 0) { left = 1; w = -w; } fmt++; }\n",
  "    else { while (*fmt >= '0' && *fmt <= '9') { w = w * 10 + (*fmt - '0'); fmt++; } }\n",
  "    if (*fmt == '.') {\n",
  "      fmt++; prec = 0;\n",
  "      if (*fmt == '*') { prec = __builtin_va_arg(ap, int); if (prec < 0) prec = -1; fmt++; }\n",
  "      else { while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; } }\n",
  "    }\n",
  "    while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h' || *fmt == 'j' || *fmt == 't' || *fmt == 'L') {\n",
  "      if (*fmt == 'l') lcnt++; else if (*fmt == 'j') lcnt = 2; else if (*fmt == 'h') hcnt++;\n",
  "      fmt++;\n",
  "    }\n",
  "    if (!*fmt) break;\n",
  "    if (*fmt == '%') { _w_putch(buf, sz, &pos, '%'); }\n",
  "    else if (*fmt == 'c') { char c = (char)__builtin_va_arg(ap, int); _w_putstr(buf, sz, &pos, &c, 1, w, left, ' '); }\n",
  "    else if (*fmt == 's') {\n",
  "      const char *s = __builtin_va_arg(ap, const char *); int sl = 0; char nb[8];\n",
  "      if (!s) { nb[0] = '('; nb[1] = 'n'; nb[2] = 'u'; nb[3] = 'l'; nb[4] = 'l'; nb[5] = ')'; nb[6] = 0; s = nb; }\n",
  "      while (s[sl] && (prec < 0 || sl < prec)) sl++;\n",
  "      _w_putstr(buf, sz, &pos, s, sl, w, left, ' ');\n",
  "    } else if (*fmt == 'd' || *fmt == 'i') {\n",
  "      long long v = (lcnt >= 2 || (lcnt == 1 && sizeof(long) == 8)) ? __builtin_va_arg(ap, long long) : (long long)__builtin_va_arg(ap, int);\n",
  "      unsigned long long uv; int sch;\n",
  "      if (hcnt >= 2) v = (long long)(signed char)v; else if (hcnt == 1) v = (long long)(short)v;\n",
  "      uv = (v < 0LL) ? (unsigned long long)(0LL - v) : (unsigned long long)v;\n",
  "      sch = (v < 0LL) ? '-' : (plus ? '+' : (sp ? ' ' : 0));\n",
  "      _w_fmtu(buf, sz, &pos, uv, 10U, 0, sch, w, left, zpad, prec, 0);\n",
  "    } else if (*fmt == 'u' || *fmt == 'x' || *fmt == 'X' || *fmt == 'o') {\n",
  "      unsigned long long uv = (lcnt >= 2 || (lcnt == 1 && sizeof(long) == 8)) ? __builtin_va_arg(ap, unsigned long long) : (unsigned long long)__builtin_va_arg(ap, unsigned int);\n",
  "      unsigned int bs = (*fmt == 'u') ? 10U : (*fmt == 'o' ? 8U : 16U); int pfx = 0;\n",
  "      if (hcnt >= 2) uv = (unsigned long long)(unsigned char)uv; else if (hcnt == 1) uv = (unsigned long long)(unsigned short)uv;\n",
  "      if (alt && bs == 8U) pfx = '0'; else if (alt && bs == 16U && uv != 0ULL) pfx = *fmt;\n",
  "      _w_fmtu(buf, sz, &pos, uv, bs, *fmt == 'X', 0, w, left, zpad, prec, pfx);\n",
  "    } else if (*fmt == 'p') {\n",
  "      unsigned long long uv = (unsigned long long)__builtin_va_arg(ap, unsigned int);\n",
  "      _w_fmtu(buf, sz, &pos, uv, 16U, 0, 0, w, left, 0, -1, 'x');\n",
  "    } else if (*fmt == 'f' || *fmt == 'F' || *fmt == 'g' || *fmt == 'G' || *fmt == 'e' || *fmt == 'E') {\n",
  "      double dv = __builtin_va_arg(ap, double);\n",
  "      _w_fmtf(buf, sz, &pos, dv, prec, w, left, zpad, plus ? '+' : (sp ? ' ' : 0));\n",
  "    } else { _w_putch(buf, sz, &pos, '%'); _w_putch(buf, sz, &pos, (unsigned char)*fmt); }\n",
  "    fmt++;\n",
  "  }\n",
  "  if (buf && sz > 0U) buf[pos < sz ? pos : sz - 1U] = 0;\n",
  "  return (int)pos;\n",
  "}\n",
  "int vsnprintf(char *b, unsigned int sz, const char *fmt, char *ap) { return _w_vfmt(b, sz, fmt, ap); }\n",
  "int snprintf(char *b, unsigned int sz, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = _w_vfmt(b, sz, fmt, ap); return n;\n",
  "}\n",
  "int sprintf(char *b, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = _w_vfmt(b, 0x7FFFFFFFU, fmt, ap); return n;\n",
  "}\n",

  /* Sort and numbers */
  "static void _w_swap(unsigned char *a, unsigned char *b, unsigned int sz) {\n",
  "  unsigned int i; for (i = 0U; i < sz; i++) { unsigned char t = a[i]; a[i] = b[i]; b[i] = t; }\n",
  "}\n",
  "static void _w_sift(unsigned char *p, unsigned int root, unsigned int end, unsigned int sz, int (*cmp)(const void *, const void *)) {\n",
  "  while (root * 2U + 1U < end) {\n",
  "    unsigned int ch = root * 2U + 1U, sw = root;\n",
  "    if (cmp(p + sw * sz, p + ch * sz) < 0) sw = ch;\n",
  "    if (ch + 1U < end && cmp(p + sw * sz, p + (ch + 1U) * sz) < 0) sw = ch + 1U;\n",
  "    if (sw == root) return;\n",
  "    _w_swap(p + root * sz, p + sw * sz, sz); root = sw;\n",
  "  }\n",
  "}\n",
  "void qsort(void *base, unsigned int nm, unsigned int sz, int (*cmp)(const void *, const void *)) {\n",
  "  unsigned char *p = (unsigned char *)base; unsigned int i;\n",
  "  if (nm < 2U || sz == 0U) return;\n",
  "  for (i = nm / 2U; i > 0U; i--) _w_sift(p, i - 1U, nm, sz, cmp);\n",
  "  for (i = nm - 1U; i > 0U; i--) { _w_swap(p, p + i * sz, sz); _w_sift(p, 0U, i, sz, cmp); }\n",
  "}\n",
  "static int _w_digit(int c) {\n",
  "  if (c >= '0' && c <= '9') return c - '0';\n",
  "  if (c >= 'a' && c <= 'z') return c - 'a' + 10;\n",
  "  if (c >= 'A' && c <= 'Z') return c - 'A' + 10;\n",
  "  return 99;\n",
  "}\n",
  /* Magnitude of the number at `s`. `*neg` is its sign, `*ovf` is 1 above 64 bits. */
  "static unsigned long long _w_strtou(const char *s, char **ep, int base, int *neg, int *ovf) {\n",
  "  const char *orig = s; int any = 0, d; unsigned long long acc = 0ULL;\n",
  "  *neg = 0; *ovf = 0;\n",
  "  if (base < 0 || base == 1 || base > 36) { if (ep) *ep = (char *)orig; return 0ULL; }\n",
  "  while (*s == ' ' || (*s >= '\\t' && *s <= '\\r')) s++;\n",
  "  if (*s == '-') { *neg = 1; s++; } else if (*s == '+') s++;\n",
  "  if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && _w_digit(s[2]) < 16) { base = 16; s += 2; }\n",
  "  if (base == 0) base = (s[0] == '0') ? 8 : 10;\n",
  "  for (; (d = _w_digit(*s)) < base; s++) {\n",
  "    if (acc > (0xFFFFFFFFFFFFFFFFULL - (unsigned long long)d) / (unsigned long long)base) *ovf = 1;\n",
  "    else acc = acc * (unsigned long long)base + (unsigned long long)d;\n",
  "    any = 1;\n",
  "  }\n",
  "  if (ep) *ep = (char *)(any ? s : orig);\n",
  "  return acc;\n",
  "}\n",
  /* An out-of-range number gives the nearest limit of the result type (C99 7.20.1.4) */
  "#ifdef __shivm__\nextern int *__errno_location(void);\n#endif\n",
  "static long long _w_strtos(const char *s, char **ep, int base, unsigned long long max) {\n",
  "  int neg, ovf; unsigned long long v = _w_strtou(s, ep, base, &neg, &ovf);\n",
  "  if (ovf || (neg ? (v > max + 1ULL) : (v > max))) {\n",
  "#ifdef __shivm__\n",
  "    *__errno_location() = 34;\n",
  "#endif\n",
  "    return neg ? -(long long)max - 1LL : (long long)max;\n",
  "  }\n",
  "  if (neg && v == max + 1ULL) return -(long long)max - 1LL;\n",
  "  return neg ? -(long long)v : (long long)v;\n",
  "}\n",
  "static unsigned long long _w_strtoz(const char *s, char **ep, int base, unsigned long long max) {\n",
  "  int neg, ovf; unsigned long long v = _w_strtou(s, ep, base, &neg, &ovf);\n",
  "  if (ovf || v > max) {\n",
  "#ifdef __shivm__\n",
  "    *__errno_location() = 34;\n",
  "#endif\n",
  "    return max;\n",
  "  }\n",
  "  return neg ? 0ULL - v : v;\n",
  "}\n",
  "#define _W_LMAX (sizeof(long) == 4 ? 0x7FFFFFFFULL : 0x7FFFFFFFFFFFFFFFULL)\n",
  "long long strtoll(const char *s, char **ep, int b) { return _w_strtos(s, ep, b, 0x7FFFFFFFFFFFFFFFULL); }\n",
  "long strtol(const char *s, char **ep, int b) { return (long)_w_strtos(s, ep, b, _W_LMAX); }\n",
  "unsigned long long strtoull(const char *s, char **ep, int b) { return _w_strtoz(s, ep, b, 0xFFFFFFFFFFFFFFFFULL); }\n",
  "unsigned long strtoul(const char *s, char **ep, int b) { return (unsigned long)_w_strtoz(s, ep, b, _W_LMAX * 2ULL + 1ULL); }\n",
  "int atoi(const char *s) { return (int)_w_strtos(s, (char **)0, 10, 0x7FFFFFFFULL); }\n",
  "long atol(const char *s) { return (long)_w_strtos(s, (char **)0, 10, _W_LMAX); }\n",
  NULL
};

static const char *const S2_WASI_RT[] = {
  /* WASI Preview 1 imports. A pointer travels as an `int`. */
  "void __wasi_proc_exit(int c);\n",
  "int __wasi_fd_write(int fd, int iovs, int n, int nwr);\n",
  "int __wasi_fd_read(int fd, int iovs, int n, int nrd);\n",
  "int __wasi_fd_close(int fd);\n",
  "int __wasi_fd_seek(int fd, long long off, int w, int noff);\n",
  "int __wasi_path_open(int dfd, int dfl, int p, int pl, int ofl, long long rb, long long ri, int fdfl, int ofd);\n",
  "int __wasi_args_sizes_get(int ac, int bsz);\n",
  "int __wasi_args_get(int av, int buf);\n",
  "int __wasi_fd_prestat_get(int fd, int buf);\n",
  "int __wasi_fd_prestat_dir_name(int fd, int p, int pl);\n",
  "void exit(int c) { __wasi_proc_exit(c); }\n",
  "void abort(void) { __wasi_proc_exit(134); }\n",

  /* Files. This layout is the same as `FILE` in <stdio.h>. */
  "struct _s2_file {\n",
  "  int fd, flags, eof, err, has_unget, unget_ch;\n",
  "  unsigned char buf[4096]; int pos, len;\n",
  "};\n",
  "static struct _s2_file _w_f0 = { 0, 1, 0, 0, 0, 0, {0}, 0, 0 };\n",
  "static struct _s2_file _w_f1 = { 1, 2, 0, 0, 0, 0, {0}, 0, 0 };\n",
  "static struct _s2_file _w_f2 = { 2, 2, 0, 0, 0, 0, {0}, 0, 0 };\n",
  "struct _s2_file *stdin = &_w_f0;\n",
  "struct _s2_file *stdout = &_w_f1;\n",
  "struct _s2_file *stderr = &_w_f2;\n",
  "static int _w_pre_fd[16];\n",
  "static char _w_pre_path[16][256];\n",
  "static int _w_npre = 0;\n",
  "static int _w_pre_inited = 0;\n",
  "static void _w_init_preopens(void) {\n",
  "  int fd; unsigned int ps[2];\n",
  "  if (_w_pre_inited) return;\n",
  "  _w_pre_inited = 1;\n",
  "  for (fd = 3; fd < 19 && _w_npre < 16; fd++) {\n",
  "    if (__wasi_fd_prestat_get(fd, (int)ps) != 0) break;\n",
  "    if (ps[0] == 0U && ps[1] < 255U) {\n",
  "      if (__wasi_fd_prestat_dir_name(fd, (int)_w_pre_path[_w_npre], (int)ps[1]) == 0) {\n",
  "        unsigned int pl = ps[1];\n",
  "        _w_pre_path[_w_npre][pl] = 0;\n",
  "        while (pl > 1U && _w_pre_path[_w_npre][pl - 1U] == '/') _w_pre_path[_w_npre][--pl] = 0;\n",
  "        _w_pre_fd[_w_npre] = fd;\n",
  "        _w_npre++;\n",
  "      }\n",
  "    }\n",
  "  }\n",
  "}\n",
  "static int _w_fd_write_all(int fd, const void *buf, unsigned int n) {\n",
  "  unsigned int sent = 0U;\n",
  "  while (sent < n) {\n",
  "    unsigned int iov[2]; unsigned int nw = 0U;\n",
  "    iov[0] = (unsigned int)buf + sent; iov[1] = n - sent;\n",
  "    if (__wasi_fd_write(fd, (int)iov, 1, (int)&nw) != 0) return -1;\n",
  "    if (nw == 0U) break;\n",
  "    sent += nw;\n",
  "  }\n",
  "  return (int)sent;\n",
  "}\n",
  "struct _s2_file *fopen(const char *path, const char *mode) {\n",
  "  int best_fd = -1, best_len = -1, i, ofl = 0, fdfl = 0, out_fd = -1, is_wr = 0;\n",
  "  long long rights;\n",
  "  const char *rel = path;\n",
  "  struct _s2_file *f;\n",
  "  if (!path || !*path || !mode) return (struct _s2_file *)0;\n",
  "  _w_init_preopens();\n",
  "  for (i = 0; i < _w_npre; i++) {\n",
  "    const char *pp = _w_pre_path[i];\n",
  "    int pl = (int)_w_slen(pp);\n",
  "    if (path[0] == '/') {\n",
  "      if (pl == 1 && pp[0] == '/') {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path + 1; }\n",
  "      } else if (_w_sncmp(path, pp, (unsigned int)pl) == 0 && (path[pl] == '/' || path[pl] == 0)) {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path + pl; if (*rel == '/') rel++; }\n",
  "      }\n",
  "    } else {\n",
  "      if ((pl == 1 && pp[0] == '.') || pl == 0) {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path; }\n",
  "      } else if (pp[0] != '/' && _w_sncmp(path, pp, (unsigned int)pl) == 0 && (path[pl] == '/' || path[pl] == 0)) {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path + pl; if (*rel == '/') rel++; }\n",
  "      }\n",
  "    }\n",
  "  }\n",
  "  if (best_fd < 0 && _w_npre > 0) { best_fd = _w_pre_fd[0]; rel = path; }\n",
  "  if (best_fd < 0) return (struct _s2_file *)0;\n",
  "  while (rel[0] == '.' && rel[1] == '/') rel += 2;\n",
  "  if (mode[0] == 'w') { ofl = 1 | 8; is_wr = 1; }\n",
  "  else if (mode[0] == 'a') { ofl = 1; fdfl = 1; is_wr = 1; }\n",
  "  for (i = 0; mode[i]; i++) if (mode[i] == '+') is_wr = 1;\n",
  /* `FD_READ`, `FD_SEEK`, `FD_TELL` and `FD_FILESTAT_GET`, plus `FD_WRITE` for a write
   * mode. A regular file passes no rights on, so its inheriting rights are 0. */
  "  rights = is_wr ? 0x200066LL : 0x200026LL;\n",
  "  if (__wasi_path_open(best_fd, 1, (int)rel, (int)_w_slen(rel), ofl,\n",
  "                       rights, 0LL, fdfl, (int)&out_fd) != 0) {\n",
  "    return (struct _s2_file *)0;\n",
  "  }\n",
  "  f = (struct _s2_file *)_w_zalloc(sizeof(struct _s2_file));\n",
  "  if (!f) { __wasi_fd_close(out_fd); return (struct _s2_file *)0; }\n",
  "  f->fd = out_fd; f->flags = (mode[0] == 'r') ? 1 : 2;\n",
  "  return f;\n",
  "}\n",
  "int fclose(struct _s2_file *f) {\n",
  "  int rc;\n",
  "  if (!f) return -1;\n",
  "  rc = __wasi_fd_close(f->fd);\n",
  "  if (f != &_w_f0 && f != &_w_f1 && f != &_w_f2) _w_free(f);\n",
  "  return rc == 0 ? 0 : -1;\n",
  "}\n",
  "int fflush(struct _s2_file *f) { (void)f; return 0; }\n",
  "int fseek(struct _s2_file *f, long off, int w) {\n",
  "  long long noff = 0;\n",
  "  if (!f) return -1;\n",
  "  f->eof = 0; f->has_unget = 0;\n",
  "  return __wasi_fd_seek(f->fd, (long long)off, w, (int)&noff) == 0 ? 0 : -1;\n",
  "}\n",
  "long ftell(struct _s2_file *f) {\n",
  "  long long noff = 0;\n",
  "  if (!f) return -1L;\n",
  "  if (__wasi_fd_seek(f->fd, 0LL, 1, (int)&noff) != 0) return -1L;\n",
  "  return (long)noff;\n",
  "}\n",
  "unsigned int fread(void *ptr, unsigned int sz, unsigned int nm, struct _s2_file *f) {\n",
  "  unsigned int tot, got = 0U;\n",
  "  if (!f || sz == 0U || nm == 0U || nm > 0x7FFFFFFFU / sz) return 0U;\n",
  "  tot = sz * nm;\n",
  "  while (got < tot) {\n",
  "    unsigned int iov[2]; unsigned int nr = 0U;\n",
  "    iov[0] = (unsigned int)ptr + got; iov[1] = tot - got;\n",
  "    if (__wasi_fd_read(f->fd, (int)iov, 1, (int)&nr) != 0) { f->err = 1; break; }\n",
  "    if (nr == 0U) { f->eof = 1; break; }\n",
  "    got += nr;\n",
  "  }\n",
  "  return got / sz;\n",
  "}\n",
  "static unsigned int _w_fput(struct _s2_file *f, const void *p, unsigned int n) {\n",
  "  int wr;\n",
  "  if (!f || n == 0U) return 0U;\n",
  "  wr = _w_fd_write_all(f->fd, p, n);\n",
  "  if (wr < 0) { f->err = 1; return 0U; }\n",
  "  return (unsigned int)wr;\n",
  "}\n",
  "static int _w_fputc(int c, struct _s2_file *f) {\n",
  "  unsigned char b = (unsigned char)c; return _w_fput(f, &b, 1U) == 1U ? (int)b : -1;\n",
  "}\n",
  "static int _w_fputs(const char *s, struct _s2_file *f) {\n",
  "  unsigned int n = _w_slen(s); return _w_fput(f, s, n) == n ? 0 : -1;\n",
  "}\n",
  "unsigned int fwrite(const void *ptr, unsigned int sz, unsigned int nm, struct _s2_file *f) {\n",
  "  if (sz == 0U || nm == 0U || nm > 0x7FFFFFFFU / sz) return 0U;\n",
  "  return _w_fput(f, ptr, sz * nm) / sz;\n",
  "}\n",
  "int fputc(int c, struct _s2_file *f) { return _w_fputc(c, f); }\n",
  "int putchar(int c) { return _w_fputc(c, stdout); }\n",
  "int fputs(const char *s, struct _s2_file *f) { return _w_fputs(s, f); }\n",
  "int puts(const char *s) { return (_w_fputs(s, stdout) == 0 && _w_fputc(10, stdout) == 10) ? 0 : -1; }\n",
  "static int _w_vfpr(struct _s2_file *f, const char *fmt, char *ap) {\n",
  "  char sbuf[1024]; char *ap2, *hb; int n;\n",
  "  __builtin_va_copy(ap2, ap);\n",
  "  n = _w_vfmt(sbuf, sizeof(sbuf), fmt, ap);\n",
  "  if (n < 0) return -1;\n",
  "  if (n < (int)sizeof(sbuf)) return _w_fput(f, sbuf, (unsigned int)n) == (unsigned int)n ? n : -1;\n",
  "  hb = (char *)_w_malloc((unsigned int)n + 1U);\n",
  "  if (!hb) return -1;\n",
  "  _w_vfmt(hb, (unsigned int)n + 1U, fmt, ap2);\n",
  "  if (_w_fput(f, hb, (unsigned int)n) != (unsigned int)n) n = -1;\n",
  "  _w_free(hb);\n",
  "  return n;\n",
  "}\n",
  "int vfprintf(struct _s2_file *f, const char *fmt, char *ap) { return _w_vfpr(f, fmt, ap); }\n",
  "int fprintf(struct _s2_file *f, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = _w_vfpr(f, fmt, ap); return n;\n",
  "}\n",
  "int printf(const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = _w_vfpr(stdout, fmt, ap); return n;\n",
  "}\n",

  /* Program start */
  "int main(int argc, char **argv);\n",
  "void __s2_wasi_start(void) {\n",
  "  unsigned int argc = 0U, bsz = 0U; char **argv = (char **)0; char *abuf = (char *)0; int rc;\n",
  "  _w_init_preopens();\n",
  "  if (__wasi_args_sizes_get((int)&argc, (int)&bsz) != 0 || argc > 0x0FFFFFFFU || bsz > 0x7FFFFFF0U) {\n",
  "    argc = 0U; bsz = 0U;\n",
  "  }\n",
  "  argv = (char **)_w_zalloc((argc + 1U) * (unsigned int)sizeof(char *));\n",
  "  if (!argv) __wasi_proc_exit(127);\n",
  "  if (argc > 0U) {\n",
  "    abuf = (char *)_w_malloc(bsz + 1U);\n",
  "    if (!abuf || __wasi_args_get((int)argv, (int)abuf) != 0) __wasi_proc_exit(127);\n",
  "  }\n",
  "  argv[argc] = (char *)0;\n",
  "  rc = main((int)argc, argv);\n",
  "  __wasi_proc_exit(rc);\n",
  "}\n",
  NULL
};

/* 1 if the program defines the function `name`. A variable does not count. */
int s2_prog_defines(const char *name) {
  long gid = find_global(name);
  return gid >= 0 && G_GLOBS[gid].is_func && G_GLOBS[gid].is_defined;
}

void s2_append_core_rt(S2Buf *src) {
  int i;
  for (i = 0; S2_CORE_RT[i] != NULL; i++) buf_s(src, S2_CORE_RT[i]);
}

/* Compile the runtime as one more translation unit after the program. No macro,
 * typedef, enumerator or tag of the program is visible in it. */
void s2_load_wasm_rt(void) {
  const char *fname = "<wasm32_rt>";
  S2Buf src, pp_out;
  int i;
  if (G_HAD_ERR) return;
  pp_reset_macros();
  type_reset_tu();
  G_PACK_ALIGN = 0; G_PACK_SP = 0;
  if (s2_prog_defines("malloc")) pp_define_cli("_S2_PROG_MALLOC=1");
  if (s2_prog_defines("free"))   pp_define_cli("_S2_PROG_FREE=1");
  buf_init(&src);
  for (i = 0; S2_CORE_RT[i] != NULL; i++) buf_s(&src, S2_CORE_RT[i]);
  if (!G_REACTOR) {
    for (i = 0; S2_WASI_RT[i] != NULL; i++) buf_s(&src, S2_WASI_RT[i]);
  }
  buf_init(&pp_out);
  if (!G_HAD_ERR) pp_process_string((const char *)src.d, src.len, fname, &pp_out);
  if (!G_HAD_ERR) {
    lex_reset();
    lex_all((const char *)pp_out.d, pp_out.len, fname);
  }
  if (!G_HAD_ERR) {
    G_WEAK_DEFS = 1;
    parse_translation_unit();
    G_WEAK_DEFS = 0;
  }
  s2_free(pp_out.d);
  s2_free(src.d);
}

#ifdef S2_EMBEDDED
static const char *s2_join_lines_arena(const char *const *lines) {
  S2Buf b;
  int i;
  buf_init(&b);
  for (i = 0; lines[i] != NULL; i++) buf_s(&b, lines[i]);
  buf_b(&b, 0);
  return G_HAD_ERR ? NULL : (const char *)b.d; /* no text without its NUL */
}

const char *s2_lookup_builtin_hdr(const char *name) {
  static const char *const H_STDINT[] = {
    "#ifndef _S2_STDINT_H\n#define _S2_STDINT_H\n",
    "typedef signed char int8_t; typedef unsigned char uint8_t;\n",
    "typedef short int16_t; typedef unsigned short uint16_t;\n",
    "typedef int int32_t; typedef unsigned int uint32_t;\n",
    "typedef long long int64_t, intmax_t; typedef unsigned long long uint64_t, uintmax_t;\n",
    "typedef int intptr_t; typedef unsigned int uintptr_t;\n",
    "typedef int8_t int_least8_t, int_fast8_t; typedef uint8_t uint_least8_t, uint_fast8_t;\n",
    "typedef int16_t int_least16_t, int_fast16_t; typedef uint16_t uint_least16_t, uint_fast16_t;\n",
    "typedef int32_t int_least32_t, int_fast32_t; typedef uint32_t uint_least32_t, uint_fast32_t;\n",
    "typedef int64_t int_least64_t, int_fast64_t; typedef uint64_t uint_least64_t, uint_fast64_t;\n",
    "#define INT8_MIN (-128)\n#define INT8_MAX 127\n#define UINT8_MAX 255\n",
    "#define INT16_MIN (-32768)\n#define INT16_MAX 32767\n#define UINT16_MAX 65535\n",
    "#define INT32_MIN (-2147483647 - 1)\n#define INT32_MAX 2147483647\n#define UINT32_MAX 4294967295U\n",
    "#define INT64_MIN (-9223372036854775807LL - 1LL)\n#define INT64_MAX 9223372036854775807LL\n",
    "#define UINT64_MAX 18446744073709551615ULL\n",
    "#define INT64_C(x) x##LL\n#define UINT64_C(x) x##ULL\n",
    "#define SIZE_MAX UINT32_MAX\n#define PTRDIFF_MIN INT32_MIN\n#define PTRDIFF_MAX INT32_MAX\n",
    "#define INTPTR_MIN INT32_MIN\n#define INTPTR_MAX INT32_MAX\n#define UINTPTR_MAX UINT32_MAX\n",
    "#endif\n", NULL
  };
  static const char *const H_STDDEF[] = {
    "#ifndef _S2_STDDEF_H\n#define _S2_STDDEF_H\n",
    "#ifndef NULL\n#define NULL ((void *)0)\n#endif\n",
    "typedef unsigned int size_t; typedef int ptrdiff_t; typedef int wchar_t;\n",
    "#define offsetof(t, m) __builtin_offsetof(t, m)\n#endif\n", NULL
  };
  static const char *const H_STDBOOL[] = {
    "#ifndef _S2_STDBOOL_H\n#define _S2_STDBOOL_H\n",
    "#define bool _Bool\n#define true 1\n#define false 0\n",
    "#define __bool_true_false_are_defined 1\n#endif\n", NULL
  };
  static const char *const H_STDARG[] = {
    "#ifndef _S2_STDARG_H\n#define _S2_STDARG_H\n",
    "typedef char *va_list;\n",
    "#define va_start(ap, last) __builtin_va_start(ap, last)\n",
    "#define va_arg(ap, type) __builtin_va_arg(ap, type)\n",
    "#define va_copy(dst, src) __builtin_va_copy(dst, src)\n",
    "#define va_end(ap) __builtin_va_end(ap)\n#endif\n", NULL
  };
  static const char *const H_LIMITS[] = {
    "#ifndef _S2_LIMITS_H\n#define _S2_LIMITS_H\n",
    "#define CHAR_BIT 8\n#define SCHAR_MIN (-128)\n#define SCHAR_MAX 127\n#define UCHAR_MAX 255\n",
    "#define CHAR_MIN (-128)\n#define CHAR_MAX 127\n",
    "#define SHRT_MIN (-32768)\n#define SHRT_MAX 32767\n#define USHRT_MAX 65535\n",
    "#define INT_MIN (-2147483647 - 1)\n#define INT_MAX 2147483647\n#define UINT_MAX 4294967295U\n",
    "#if __SIZEOF_LONG__ == 4\n#define LONG_MIN INT_MIN\n#define LONG_MAX INT_MAX\n#define ULONG_MAX UINT_MAX\n",
    "#else\n#define LONG_MIN (-9223372036854775807L - 1L)\n#define LONG_MAX 9223372036854775807L\n#define ULONG_MAX 18446744073709551615UL\n#endif\n",
    "#define LLONG_MIN (-9223372036854775807LL - 1LL)\n#define LLONG_MAX 9223372036854775807LL\n#define ULLONG_MAX 18446744073709551615ULL\n",
    "#endif\n", NULL
  };
  static const char *const H_INTTYPES[] = {
    "#ifndef _S2_INTTYPES_H\n#define _S2_INTTYPES_H\n#include <stdint.h>\n",
    "#define PRId32 \"d\"\n#define PRIu32 \"u\"\n#define PRIx32 \"x\"\n",
    "#define PRId64 \"lld\"\n#define PRIu64 \"llu\"\n#define PRIx64 \"llx\"\n",
    "#define PRIdPTR \"d\"\n#define PRIuPTR \"u\"\n#define PRIxPTR \"x\"\n#endif\n", NULL
  };
  static const char *const H_STRING[] = {
    "#ifndef _S2_STRING_H\n#define _S2_STRING_H\n#include <stddef.h>\n",
    "void *memcpy(void *, const void *, size_t);\n",
    "void *memmove(void *, const void *, size_t);\n",
    "void *memset(void *, int, size_t);\n",
    "int memcmp(const void *, const void *, size_t);\n",
    "size_t strlen(const char *);\n",
    "int strcmp(const char *, const char *);\n",
    "int strncmp(const char *, const char *, size_t);\n",
    "char *strcpy(char *, const char *);\n",
    "char *strncpy(char *, const char *, size_t);\n",
    "char *strcat(char *, const char *);\n",
    "char *strchr(const char *, int);\n",
    "char *strrchr(const char *, int);\n",
    "char *strstr(const char *, const char *);\n#endif\n", NULL
  };
  static const char *const H_STDLIB[] = {
    "#ifndef _S2_STDLIB_H\n#define _S2_STDLIB_H\n#include <stddef.h>\n",
    "void *malloc(size_t); void *calloc(size_t, size_t); void *realloc(void *, size_t); void free(void *);\n",
    "void qsort(void *, size_t, size_t, int (*)(const void *, const void *));\n",
    "int atoi(const char *); long atol(const char *);\n",
    "long strtol(const char *, char **, int); long long strtoll(const char *, char **, int);\n",
    "unsigned long strtoul(const char *, char **, int); unsigned long long strtoull(const char *, char **, int);\n",
    "void exit(int); void abort(void);\n#endif\n", NULL
  };
  static const char *const H_STDIO[] = {
    "#ifndef _S2_STDIO_H\n#define _S2_STDIO_H\n#include <stddef.h>\n#include <stdarg.h>\n",
    "#define EOF (-1)\n#define SEEK_SET 0\n#define SEEK_CUR 1\n#define SEEK_END 2\n",
    "typedef struct _s2_file { int fd, flags, eof, err, has_unget, unget_ch; unsigned char buf[4096]; int pos, len; } FILE;\n",
    "extern FILE *stdin, *stdout, *stderr;\n",
    "FILE *fopen(const char *, const char *); int fclose(FILE *); int fflush(FILE *);\n",
    "size_t fread(void *, size_t, size_t, FILE *); size_t fwrite(const void *, size_t, size_t, FILE *);\n",
    "int fseek(FILE *, long, int); long ftell(FILE *);\n",
    "int putchar(int); int puts(const char *); int fputc(int, FILE *); int fputs(const char *, FILE *);\n",
    "int printf(const char *, ...); int fprintf(FILE *, const char *, ...);\n",
    "int sprintf(char *, const char *, ...); int snprintf(char *, size_t, const char *, ...);\n",
    "int vsnprintf(char *, size_t, const char *, va_list); int vfprintf(FILE *, const char *, va_list);\n#endif\n", NULL
  };
  /* `sysroot/math.h` has the same wasm32 functions. Change both files together. */
  static const char *const H_MATH[] = {
    "#ifndef _S2_MATH_H\n#define _S2_MATH_H\n",
    "#define HUGE_VAL (1e308 * 1e308)\n#define INFINITY (1e308 * 1e308)\n#define NAN (0.0 / 0.0)\n",
    "#define M_E 2.71828182845904523536\n#define M_LN2 0.69314718055994530942\n",
    "#define M_PI 3.14159265358979323846\n#define M_SQRT2 1.41421356237309504880\n",
    "double __wasm_fabs(double); double __wasm_ceil(double); double __wasm_floor(double);\n",
    "double __wasm_trunc(double); double __wasm_sqrt(double);\n",
    "static inline double fabs(double x) { return __wasm_fabs(x); }\n",
    "static inline double ceil(double x) { return __wasm_ceil(x); }\n",
    "static inline double floor(double x) { return __wasm_floor(x); }\n",
    "static inline double trunc(double x) { return __wasm_trunc(x); }\n",
    "static inline double sqrt(double x) { return __wasm_sqrt(x); }\n",
    "static inline int isnan(double x) { return x != x; }\n",
    "static inline int isinf(double x) { return x == x && (x - x) != 0.0; }\n",
    "static inline double fmin(double a, double b) { if (a != a) return b; if (b != b) return a; return a < b ? a : b; }\n",
    "static inline double fmax(double a, double b) { if (a != a) return b; if (b != b) return a; return a > b ? a : b; }\n",
    /* Exact. `s` goes up to the largest b * 2^k in `r`, then down again. */
    "static inline double fmod(double a, double b) {\n",
    "  double r, s; int neg;\n",
    "  if (a != a || b != b || b == 0.0 || (a - a) != 0.0) return 0.0 / 0.0;\n",
    "  if ((b - b) != 0.0) return a;\n",
    "  neg = (a < 0.0); r = __wasm_fabs(a); b = __wasm_fabs(b);\n",
    "  if (r < b) return a;\n",
    "  s = b;\n",
    "  while (s + s <= r) s = s + s;\n",
    "  while (s >= b) { if (r >= s) r = r - s; s = s * 0.5; }\n",
    "  return neg ? -r : r;\n}\n",
    /* `x` minus a multiple of 2 pi, in [-pi, pi]. Two doubles hold 2 pi. The second
     * round reduces the low part, which is large for a large `x`. */
    "static inline double __s2_rem_2pi(double x) {\n",
    "  double r; int i;\n",
    "  for (i = 0; i < 2; i++) {\n",
    "    r = fmod(x, 6.283185307179586);\n",
    "    x = r - __wasm_floor((x - r) / 6.283185307179586 + 0.5) * 2.4492935982947064e-16;\n",
    "  }\n",
    "  if (x > 3.141592653589793) return (x - 6.283185307179586) - 2.4492935982947064e-16;\n",
    "  if (x < -3.141592653589793) return (x + 6.283185307179586) + 2.4492935982947064e-16;\n",
    "  return x;\n}\n",
    /* Taylor series for |x| <= pi/4 */
    "static inline double __s2_sin_k(double x) {\n",
    "  double q = x * x, s = 1.0; int n;\n",
    "  for (n = 9; n > 0; n--) s = 1.0 - s * q / (double)(2 * n * (2 * n + 1));\n",
    "  return x * s;\n}\n",
    "static inline double __s2_cos_k(double x) {\n",
    "  double q = x * x, s = 1.0; int n;\n",
    "  for (n = 9; n > 0; n--) s = 1.0 - s * q / (double)(2 * n * (2 * n - 1));\n",
    "  return s;\n}\n",
    "static inline double sin(double x) {\n",
    "  double a, r;\n",
    "  if (x == 0.0) return x;\n",
    "  if ((x - x) != 0.0) return 0.0 / 0.0;\n",
    "  x = __s2_rem_2pi(x); a = __wasm_fabs(x);\n",
    "  if (a > 2.356194490192345) r = __s2_sin_k((3.141592653589793 - a) + 1.2246467991473532e-16);\n",
    "  else if (a > 0.7853981633974483) r = __s2_cos_k((a - 1.5707963267948966) - 6.123233995736766e-17);\n",
    "  else r = __s2_sin_k(a);\n",
    "  return x < 0.0 ? -r : r;\n}\n",
    "static inline double cos(double x) {\n",
    "  double a;\n",
    "  if ((x - x) != 0.0) return 0.0 / 0.0;\n",
    "  a = __wasm_fabs(__s2_rem_2pi(x));\n",
    "  if (a > 2.356194490192345) return -__s2_cos_k((3.141592653589793 - a) + 1.2246467991473532e-16);\n",
    "  if (a > 0.7853981633974483) return __s2_sin_k((1.5707963267948966 - a) + 6.123233995736766e-17);\n",
    "  return __s2_cos_k(a);\n}\n",
    "static inline double tan(double x) { return sin(x) / cos(x); }\n",
    "static inline double atan(double x) {\n",
    "  double q, t, s; int n, inv = 0, neg = 0;\n",
    "  if (x != x || __wasm_fabs(x) < 1.0e-8) return x;\n",
    "  if (x < 0.0) { neg = 1; x = -x; }\n",
    "  if (x > 1.0) { inv = 1; x = 1.0 / x; }\n",
    "  x = x / (1.0 + __wasm_sqrt(1.0 + x * x));\n",
    "  q = x * x; t = x; s = x;\n",
    "  for (n = 1; n <= 22; n++) { t = -t * q; s += t / (double)(2 * n + 1); }\n",
    "  s = s + s;\n",
    "  if (inv) s = (1.5707963267948966 - s) + 6.123233995736766e-17;\n",
    "  return neg ? -s : s;\n}\n",
    "static inline double atan2(double y, double x) {\n",
    "  union { double d; unsigned long long u; } by, bx; int ny, nx; double r;\n",
    "  if (y != y || x != x) return 0.0 / 0.0;\n",
    "  by.d = y; bx.d = x; ny = (int)(by.u >> 63); nx = (int)(bx.u >> 63);\n",
    "  y = __wasm_fabs(y); x = __wasm_fabs(x);\n",
    "  if (y == 0.0) r = nx ? 3.141592653589793 : 0.0;\n",
    "  else if (x == 0.0) r = 1.5707963267948966;\n",
    "  else if ((y - y) != 0.0 && (x - x) != 0.0) r = nx ? 2.356194490192345 : 0.7853981633974483;\n",
    "  else {\n",
    "    r = atan(y / x);\n",
    "    if (nx) r = (3.141592653589793 - r) + 1.2246467991473532e-16;\n",
    "  }\n",
    "  return ny ? -r : r;\n}\n",
    "static inline float fabsf(float x) { return (float)__wasm_fabs((double)x); }\n",
    "static inline float floorf(float x) { return (float)__wasm_floor((double)x); }\n",
    "static inline float ceilf(float x) { return (float)__wasm_ceil((double)x); }\n",
    "static inline float sqrtf(float x) { return (float)__wasm_sqrt((double)x); }\n",
    "static inline float fmodf(float a, float b) { return (float)fmod((double)a, (double)b); }\n",
    "static inline float sinf(float x) { return (float)sin((double)x); }\n",
    "static inline float cosf(float x) { return (float)cos((double)x); }\n",
    "static inline float tanf(float x) { return (float)tan((double)x); }\n",
    "static inline float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }\n",
    "#endif\n", NULL
  };
  if (strcmp(name, "stdint.h") == 0)   return s2_join_lines_arena(H_STDINT);
  if (strcmp(name, "stddef.h") == 0)   return s2_join_lines_arena(H_STDDEF);
  if (strcmp(name, "stdbool.h") == 0)  return s2_join_lines_arena(H_STDBOOL);
  if (strcmp(name, "stdarg.h") == 0)   return s2_join_lines_arena(H_STDARG);
  if (strcmp(name, "limits.h") == 0)   return s2_join_lines_arena(H_LIMITS);
  if (strcmp(name, "inttypes.h") == 0) return s2_join_lines_arena(H_INTTYPES);
  if (strcmp(name, "string.h") == 0)   return s2_join_lines_arena(H_STRING);
  if (strcmp(name, "stdlib.h") == 0)   return s2_join_lines_arena(H_STDLIB);
  if (strcmp(name, "stdio.h") == 0)    return s2_join_lines_arena(H_STDIO);
  if (strcmp(name, "math.h") == 0)     return s2_join_lines_arena(H_MATH);
  return NULL;
}

int s2_compile_wasm32_inproc(const char *src, long slen, int reactor, int long64,
                             const char **def_keys, const char **def_vals, int ndefs,
                             unsigned char **out_buf, long *out_len,
                             char *err_buf, long err_cap) {
  static int s2_busy = 0;
  S2Buf pp_out, mod;
  int i;
  if (out_buf) *out_buf = NULL;
  if (out_len) *out_len = 0;
  if (err_buf && err_cap > 0) err_buf[0] = '\0';
  if (s2_busy) {
    if (err_buf && err_cap > 0) snprintf(err_buf, (size_t)err_cap, "stage2: re-entrant compile call rejected");
    return 0;
  }
  s2_busy = 1;
  s2_reset_state();
  G_TARGET = TGT_WASM32;
  G_STATIC = 0;
  G_REACTOR = reactor ? 1 : 0;
  G_WASM_LONG64 = long64 ? 1 : 0;

  type_init();
  /* Predeclare Stage-0 compatibility fixed-width typedefs (idempotently overwritten by #include <stdint.h>) */
  add_typedef("size_t", S2T_SIZE);
  add_typedef("ssize_t", S2T_PTRDIFF);
  add_typedef("int64_t", S2T_LONG);
  add_typedef("uint64_t", S2T_ULONG);
  add_typedef("int32_t", S2T_INT);
  add_typedef("uint32_t", S2T_UINT);
  add_typedef("int16_t", S2T_SHORT);
  add_typedef("uint16_t", S2T_USHORT);
  add_typedef("int8_t", S2T_CHAR);
  add_typedef("uint8_t", S2T_UCHAR);

  pp_init();
  pp_define_target_macros();
  for (i = 0; i < ndefs; i++) {
    S2Buf db;
    buf_init(&db);
    buf_s(&db, def_keys[i]);
    buf_b(&db, '=');
    buf_s(&db, def_vals[i] ? def_vals[i] : "");
    buf_b(&db, 0);
    if (G_HAD_ERR || !db.d) break;
    pp_define_cli((const char *)db.d);
    s2_free(db.d);
  }

  buf_init(&pp_out);
  if (!G_HAD_ERR) pp_process_string(src, slen, "<input>", &pp_out);
  if (!G_HAD_ERR) {
    lex_reset();
    lex_all((const char *)pp_out.d, pp_out.len, "<input>");
  }
  if (!G_HAD_ERR) parse_translation_unit();
  if (!G_HAD_ERR) {
    s2_hide_tu_statics();
    s2_load_wasm_rt();
  }
  buf_init(&mod);
  if (!G_HAD_ERR) emit_wasm32_buf(&mod);

  if (G_HAD_ERR || mod.len <= 0) {
    if (err_buf && err_cap > 0) {
      snprintf(err_buf, (size_t)err_cap, "%s", G_ERR_MSG[0] ? G_ERR_MSG : "stage2: wasm32 compilation failed");
    }
    s2_reset_state();
    s2_busy = 0;
    return 0;
  }

  {
    unsigned char *copy = (unsigned char *)malloc((size_t)mod.len);
    if (!copy) {
      if (err_buf && err_cap > 0) snprintf(err_buf, (size_t)err_cap, "stage2: out of memory copying wasm output");
      s2_reset_state();
      s2_busy = 0;
      return 0;
    }
    memcpy(copy, mod.d, (size_t)mod.len);
    if (out_buf) *out_buf = copy;
    if (out_len) *out_len = mod.len;
  }

  s2_reset_state();
  s2_busy = 0;
  return 1;
}
#endif
