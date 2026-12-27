/* ============================================================================
 * base/cc/stage2/s2_wasi_rt.c — Self-Contained C99 WASI Preview 1 Runtime
 *
 * Embedded as C89 string chunks (<2500 bytes each for -Wpedantic & Stage-1 C89)
 * and parsed with G_WEAK_DEFS=1 automatically on `--target wasm32` (non-reactor).
 * Dead-code eliminated by collect_imports() BFS so unused functions emit 0 bytes!
 *
 * Provides:
 *   - Power-of-2 free-list malloc / calloc / realloc / free over memory.grow
 *   - memcpy / memmove / memset / memcmp / strlen / strcmp / strncmp / strcpy /
 *     strncpy / strcat / strchr / strrchr / strstr / atoi / atol / strtol /
 *     strtoll / strtoul / strtoull / qsort (O(n log n) heapsort)
 *   - vsnprintf / snprintf / sprintf / vfprintf / fprintf / printf / puts /
 *     putchar / fputs / fputc
 *   - WASI Preview 1 preopen-aware fopen / fclose / fread / fwrite / fseek /
 *     ftell / fflush / stdin / stdout / stderr
 *   - __s2_wasi_start (args_sizes_get + args_get + preopen scan + main + proc_exit)
 * ============================================================================ */

#include "s2.h"

static const char *const S2_WASI_RT_CHUNKS[] = {
  /* Chunk 0: WASI & WASM intrinsic decls + memory/string primitives */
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
  "unsigned int __wasm_memory_size(void);\n",
  "int __wasm_memory_grow(int d);\n",
  "unsigned int __wasm_heap_base(void);\n",
  "void *memcpy(void *d, const void *s, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
  "  unsigned int i; for (i = 0; i < n; i++) a[i] = b[i]; return d;\n",
  "}\n",
  "void *memmove(void *d, const void *s, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
  "  unsigned int i;\n",
  "  if (a < b) { for (i = 0; i < n; i++) a[i] = b[i]; }\n",
  "  else if (a > b) { for (i = n; i > 0; i--) a[i - 1] = b[i - 1]; }\n",
  "  return d;\n",
  "}\n",
  "void *memset(void *d, int c, unsigned int n) {\n",
  "  unsigned char *a = (unsigned char *)d; unsigned int i;\n",
  "  for (i = 0; i < n; i++) a[i] = (unsigned char)c; return d;\n",
  "}\n",
  "int memcmp(const void *a, const void *b, unsigned int n) {\n",
  "  const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;\n",
  "  unsigned int i; for (i = 0; i < n; i++) if (p[i] != q[i]) return (int)p[i] - (int)q[i];\n",
  "  return 0;\n",
  "}\n",
  "unsigned int strlen(const char *s) { unsigned int n = 0; while (s[n]) n++; return n; }\n",
  "int strcmp(const char *a, const char *b) {\n",
  "  while (*a && *a == *b) { a++; b++; } return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
  "}\n",
  "int strncmp(const char *a, const char *b, unsigned int n) {\n",
  "  while (n > 0 && *a && *a == *b) { a++; b++; n--; }\n",
  "  if (n == 0) return 0; return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
  "}\n",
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
  "  unsigned int nl = strlen(n); if (!nl) return (char *)h;\n",
  "  for (; *h; h++) { if (*h == *n && strncmp(h, n, nl) == 0) return (char *)h; }\n",
  "  return (char *)0;\n",
  "}\n",

  /* Chunk 1: Power-of-2 free-list allocator over memory.grow */
  "static unsigned int _w_heap_cur = 0;\n",
  "static unsigned int _w_flist[28];\n",
  "static int _w_sz_class(unsigned int n) {\n",
  "  int c = 0; unsigned int b = 16U;\n",
  "  while (c < 27 && b < n) { b <<= 1; c++; }\n",
  "  return c;\n",
  "}\n",
  "static unsigned int _w_sbrk(unsigned int n) {\n",
  "  unsigned int base, end, cur_bytes, need_pages;\n",
  "  if (!_w_heap_cur) _w_heap_cur = __wasm_heap_base();\n",
  "  if (_w_heap_cur > 0xFFFFFFF0U) return 0U;\n",
  "  base = (_w_heap_cur + 15U) & ~15U;\n",
  "  end = base + n;\n",
  "  if (end < base) return 0U;\n",
  "  cur_bytes = __wasm_memory_size() << 16;\n",
  "  if (end > cur_bytes) {\n",
  "    need_pages = ((end - cur_bytes) + 65535U) >> 16;\n",
  "    if (need_pages < 16U) need_pages = 16U;\n",
  "    if (__wasm_memory_grow((int)need_pages) < 0) return 0U;\n",
  "  }\n",
  "  _w_heap_cur = end;\n",
  "  return base;\n",
  "}\n",
  "void *malloc(unsigned int n) {\n",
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
  "void free(void *ptr) {\n",
  "  unsigned int p, c;\n",
  "  if (!ptr) return;\n",
  "  p = (unsigned int)ptr - 16U;\n",
  "  c = *(unsigned int *)(p + 8U);\n",
  "  if (c < 27U) {\n",
  "    *(unsigned int *)(p + 16U) = _w_flist[c];\n",
  "    _w_flist[c] = p;\n",
  "  }\n",
  "}\n",
  "void *calloc(unsigned int cnt, unsigned int sz) {\n",
  "  unsigned int tot; void *p;\n",
  "  if (cnt > 0U && sz > 0x7FFFFFFFU / cnt) return (void *)0;\n",
  "  tot = cnt * sz;\n",
  "  p = malloc(tot);\n",
  "  if (p && tot > 0U) memset(p, 0, tot);\n",
  "  return p;\n",
  "}\n",
  "void *realloc(void *ptr, unsigned int n) {\n",
  "  unsigned int p, cap, old; void *q;\n",
  "  if (!ptr) return malloc(n);\n",
  "  if (n == 0U) { free(ptr); return (void *)0; }\n",
  "  p = (unsigned int)ptr - 16U;\n",
  "  cap = *(unsigned int *)p;\n",
  "  old = *(unsigned int *)(p + 4U);\n",
  "  if (n <= cap) { *(unsigned int *)(p + 4U) = n; return ptr; }\n",
  "  q = malloc(n);\n",
  "  if (!q) return (void *)0;\n",
  "  memcpy(q, ptr, old < n ? old : n);\n",
  "  free(ptr);\n",
  "  return q;\n",
  "}\n",
  "void exit(int c) { __wasi_proc_exit(c); }\n",
  "void abort(void) { __wasi_proc_exit(134); }\n",

  /* Chunk 2: WASI file I/O (preopen scan + fopen/fread/fwrite/fseek/ftell/fclose) */
  "#ifndef _S2_STDIO_H\n",
  "struct _s2_file {\n",
  "  int fd, flags, eof, err, has_unget, unget_ch;\n",
  "  unsigned char buf[4096]; int pos, len;\n",
  "};\n",
  "#endif\n",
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
  "    int pl = (int)strlen(pp);\n",
  "    if (path[0] == '/') {\n",
  "      if (pl == 1 && pp[0] == '/') {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path + 1; }\n",
  "      } else if (strncmp(path, pp, (unsigned int)pl) == 0 && (path[pl] == '/' || path[pl] == 0)) {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path + pl; if (*rel == '/') rel++; }\n",
  "      }\n",
  "    } else {\n",
  "      if ((pl == 1 && pp[0] == '.') || pl == 0) {\n",
  "        if (pl > best_len) { best_len = pl; best_fd = _w_pre_fd[i]; rel = path; }\n",
  "      } else if (pp[0] != '/' && strncmp(path, pp, (unsigned int)pl) == 0 && (path[pl] == '/' || path[pl] == 0)) {\n",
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
  "  rights = is_wr ? 0x0FFFFFFFLL : (2LL | 4LL | 32LL | 0x00200000LL);\n",
  "  if (__wasi_path_open(best_fd, 1, (int)rel, (int)strlen(rel), ofl,\n",
  "                       rights, rights, fdfl, (int)&out_fd) != 0) {\n",
  "    return (struct _s2_file *)0;\n",
  "  }\n",
  "  f = (struct _s2_file *)calloc(1U, sizeof(struct _s2_file));\n",
  "  if (!f) { __wasi_fd_close(out_fd); return (struct _s2_file *)0; }\n",
  "  f->fd = out_fd; f->flags = (mode[0] == 'r') ? 1 : 2;\n",
  "  return f;\n",
  "}\n",
  "int fclose(struct _s2_file *f) {\n",
  "  int rc;\n",
  "  if (!f) return -1;\n",
  "  rc = __wasi_fd_close(f->fd);\n",
  "  if (f != &_w_f0 && f != &_w_f1 && f != &_w_f2) free(f);\n",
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
  "unsigned int fwrite(const void *ptr, unsigned int sz, unsigned int nm, struct _s2_file *f) {\n",
  "  unsigned int tot; int wr;\n",
  "  if (!f || sz == 0U || nm == 0U || nm > 0x7FFFFFFFU / sz) return 0U;\n",
  "  tot = sz * nm;\n",
  "  wr = _w_fd_write_all(f->fd, ptr, tot);\n",
  "  if (wr < 0) { f->err = 1; return 0U; }\n",
  "  return (unsigned int)wr / sz;\n",
  "}\n",
  "int fputc(int c, struct _s2_file *f) { unsigned char b = (unsigned char)c; return fwrite(&b, 1U, 1U, f) == 1U ? (int)b : -1; }\n",
  "int putchar(int c) { return fputc(c, stdout); }\n",
  "int fputs(const char *s, struct _s2_file *f) { unsigned int n = strlen(s); return fwrite(s, 1U, n, f) == n ? 0 : -1; }\n",
  "int puts(const char *s) { fputs(s, stdout); fputc(10, stdout); return 0; }\n",

  /* Chunk 3: Full C99 vsnprintf / snprintf / sprintf / vfprintf / fprintf / printf */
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
  "static void _w_fmtu(char *b, unsigned int sz, unsigned int *pos, unsigned long long v, unsigned int base, const char *digs, int signch, int w, int left, int zpad, int prec, const char *pfx) {\n",
  "  char tmp[64]; int n = 0, i, zprec, pfxlen = 0, tot, pad;\n",
  "  if (pfx) while (pfx[pfxlen]) pfxlen++;\n",
  "  if (v == 0ULL) { if (prec != 0) tmp[n++] = '0'; }\n",
  "  else { while (v > 0ULL) { tmp[n++] = digs[v % (unsigned long long)base]; v /= (unsigned long long)base; } }\n",
  "  zprec = (prec > n) ? (prec - n) : 0;\n",
  "  if (prec >= 0) zpad = 0;\n",
  "  tot = n + zprec + pfxlen + (signch ? 1 : 0); pad = w > tot ? w - tot : 0;\n",
  "  if (!left && !zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "  if (signch) _w_putch(b, sz, pos, signch);\n",
  "  for (i = 0; i < pfxlen; i++) _w_putch(b, sz, pos, pfx[i]);\n",
  "  if (!left && zpad) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, '0');\n",
  "  for (i = 0; i < zprec; i++) _w_putch(b, sz, pos, '0');\n",
  "  for (i = n - 1; i >= 0; i--) _w_putch(b, sz, pos, tmp[i]);\n",
  "  if (left) for (i = 0; i < pad; i++) _w_putch(b, sz, pos, ' ');\n",
  "}\n",
  "static void _w_fmtf(char *b, unsigned int sz, unsigned int *pos, double d, int prec, int w, int left, int zpad, int signch) {\n",
  "  char tmp[128]; int neg = 0, n = 0, i, pfx = 0;\n",
  "  if (d != d) { _w_putstr(b, sz, pos, \"nan\", 3, w, left, ' '); return; }\n",
  "  if (d < 0.0) { neg = 1; d = -d; }\n",
  "  if ((d - d) != 0.0) {\n",
  "    if (neg) { tmp[0] = '-'; tmp[1] = 'i'; tmp[2] = 'n'; tmp[3] = 'f'; _w_putstr(b, sz, pos, tmp, 4, w, left, ' '); }\n",
  "    else if (signch) { tmp[0] = (char)signch; tmp[1] = 'i'; tmp[2] = 'n'; tmp[3] = 'f'; _w_putstr(b, sz, pos, tmp, 4, w, left, ' '); }\n",
  "    else _w_putstr(b, sz, pos, \"inf\", 3, w, left, ' ');\n",
  "    return;\n",
  "  }\n",
  "  if (prec < 0) prec = 6;\n",
  "  if (prec > 18) prec = 18;\n",
  "  if (neg) signch = '-';\n",
  "  if (d >= 1.0e18) {\n",
  "    int exp10 = 0; double m = d;\n",
  "    while (m >= 10.0) { m *= 0.1; exp10++; }\n",
  "    _w_fmtf(b, sz, pos, neg ? -m : m, prec > 6 ? 6 : prec, 0, 0, 0, signch);\n",
  "    _w_putch(b, sz, pos, 'e'); _w_putch(b, sz, pos, '+');\n",
  "    _w_fmtu(b, sz, pos, (unsigned long long)exp10, 10U, \"0123456789\", 0, 2, 0, 1, -1, (const char *)0);\n",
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
  "int vsnprintf(char *buf, unsigned int sz, const char *fmt, char *ap) {\n",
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
  "      const char *s = __builtin_va_arg(ap, const char *); int sl = 0;\n",
  "      if (!s) s = \"(null)\";\n",
  "      while (s[sl] && (prec < 0 || sl < prec)) sl++;\n",
  "      _w_putstr(buf, sz, &pos, s, sl, w, left, ' ');\n",
  "    } else if (*fmt == 'd' || *fmt == 'i') {\n",
  "      long long v = (lcnt >= 2 || (lcnt == 1 && sizeof(long) == 8)) ? __builtin_va_arg(ap, long long) : (long long)__builtin_va_arg(ap, int);\n",
  "      unsigned long long uv; int sch;\n",
  "      if (hcnt >= 2) v = (long long)(signed char)v; else if (hcnt == 1) v = (long long)(short)v;\n",
  "      uv = (v < 0LL) ? (unsigned long long)(0LL - v) : (unsigned long long)v;\n",
  "      sch = (v < 0LL) ? '-' : (plus ? '+' : (sp ? ' ' : 0));\n",
  "      _w_fmtu(buf, sz, &pos, uv, 10U, \"0123456789\", sch, w, left, zpad, prec, (const char *)0);\n",
  "    } else if (*fmt == 'u') {\n",
  "      unsigned long long uv = (lcnt >= 2 || (lcnt == 1 && sizeof(long) == 8)) ? __builtin_va_arg(ap, unsigned long long) : (unsigned long long)__builtin_va_arg(ap, unsigned int);\n",
  "      if (hcnt >= 2) uv = (unsigned long long)(unsigned char)uv; else if (hcnt == 1) uv = (unsigned long long)(unsigned short)uv;\n",
  "      _w_fmtu(buf, sz, &pos, uv, 10U, \"0123456789\", 0, w, left, zpad, prec, (const char *)0);\n",
  "    } else if (*fmt == 'x' || *fmt == 'X' || *fmt == 'o') {\n",
  "      unsigned long long uv = (lcnt >= 2 || (lcnt == 1 && sizeof(long) == 8)) ? __builtin_va_arg(ap, unsigned long long) : (unsigned long long)__builtin_va_arg(ap, unsigned int);\n",
  "      unsigned int bs = (*fmt == 'o') ? 8U : 16U;\n",
  "      const char *pfx = (alt && uv != 0ULL) ? (*fmt == 'X' ? \"0X\" : (*fmt == 'x' ? \"0x\" : \"0\")) : (const char *)0;\n",
  "      if (hcnt >= 2) uv = (unsigned long long)(unsigned char)uv; else if (hcnt == 1) uv = (unsigned long long)(unsigned short)uv;\n",
  "      _w_fmtu(buf, sz, &pos, uv, bs, (*fmt == 'X') ? \"0123456789ABCDEF\" : \"0123456789abcdef\", 0, w, left, zpad, prec, pfx);\n",
  "    } else if (*fmt == 'p') {\n",
  "      unsigned long long uv = (unsigned long long)__builtin_va_arg(ap, unsigned int);\n",
  "      _w_fmtu(buf, sz, &pos, uv, 16U, \"0123456789abcdef\", 0, w, left, 0, -1, \"0x\");\n",
  "    } else if (*fmt == 'f' || *fmt == 'F' || *fmt == 'g' || *fmt == 'G' || *fmt == 'e' || *fmt == 'E') {\n",
  "      double dv = __builtin_va_arg(ap, double);\n",
  "      _w_fmtf(buf, sz, &pos, dv, prec, w, left, zpad, plus ? '+' : (sp ? ' ' : 0));\n",
  "    } else { _w_putch(buf, sz, &pos, '%'); _w_putch(buf, sz, &pos, (unsigned char)*fmt); }\n",
  "    fmt++;\n",
  "  }\n",
  "  if (buf && sz > 0U) buf[pos < sz ? pos : sz - 1U] = 0;\n",
  "  return (int)pos;\n",
  "}\n",
  "int snprintf(char *b, unsigned int sz, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = vsnprintf(b, sz, fmt, ap); return n;\n",
  "}\n",
  "int sprintf(char *b, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = vsnprintf(b, 0x7FFFFFFFU, fmt, ap); return n;\n",
  "}\n",
  "int vfprintf(struct _s2_file *f, const char *fmt, char *ap) {\n",
  "  char sbuf[1024]; char *ap2; int n;\n",
  "  __builtin_va_copy(ap2, ap);\n",
  "  n = vsnprintf(sbuf, sizeof(sbuf), fmt, ap);\n",
  "  if (n < (int)sizeof(sbuf)) { if (n > 0) fwrite(sbuf, 1U, (unsigned int)n, f); return n; }\n",
  "  { char *hb = (char *)malloc((unsigned int)n + 1U);\n",
  "    if (!hb) return -1;\n",
  "    vsnprintf(hb, (unsigned int)n + 1U, fmt, ap2);\n",
  "    fwrite(hb, 1U, (unsigned int)n, f); free(hb); return n;\n",
  "  }\n",
  "}\n",
  "int fprintf(struct _s2_file *f, const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = vfprintf(f, fmt, ap); return n;\n",
  "}\n",
  "int printf(const char *fmt, ...) {\n",
  "  char *ap; int n; __builtin_va_start(ap, fmt); n = vfprintf(stdout, fmt, ap); return n;\n",
  "}\n",

  /* Chunk 4: qsort (O(n log n) heapsort), strto*, atoi, and __s2_wasi_start */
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
  "long long strtoll(const char *s, char **ep, int base) {\n",
  "  const char *orig = s; int neg = 0, any = 0; unsigned long long acc = 0ULL;\n",
  "  while (*s == ' ' || *s == '\\t' || *s == '\\n' || *s == '\\r') s++;\n",
  "  if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;\n",
  "  if (base == 0) {\n",
  "    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }\n",
  "    else if (s[0] == '0') { base = 8; s++; any = 1; } else base = 10;\n",
  "  } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;\n",
  "  while (*s) {\n",
  "    int d = -1;\n",
  "    if (*s >= '0' && *s <= '9') d = *s - '0';\n",
  "    else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;\n",
  "    else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;\n",
  "    if (d < 0 || d >= base) break;\n",
  "    acc = acc * (unsigned long long)base + (unsigned long long)d; any = 1; s++;\n",
  "  }\n",
  "  if (ep) *ep = (char *)(any ? s : orig);\n",
  "  return neg ? -(long long)acc : (long long)acc;\n",
  "}\n",
  "long strtol(const char *s, char **ep, int b) { return (long)strtoll(s, ep, b); }\n",
  "unsigned long strtoul(const char *s, char **ep, int b) { return (unsigned long)strtoll(s, ep, b); }\n",
  "unsigned long long strtoull(const char *s, char **ep, int b) { return (unsigned long long)strtoll(s, ep, b); }\n",
  "int atoi(const char *s) { return (int)strtoll(s, (char **)0, 10); }\n",
  "long atol(const char *s) { return (long)strtoll(s, (char **)0, 10); }\n",
  "int main(int argc, char **argv);\n",
  "void __s2_wasi_start(void) {\n",
  "  unsigned int argc = 0U, bsz = 0U; char **argv = (char **)0; char *abuf = (char *)0; int rc;\n",
  "  _w_init_preopens();\n",
  "  if (__wasi_args_sizes_get((int)&argc, (int)&bsz) != 0 || argc > 0x0FFFFFFFU || bsz > 0x7FFFFFF0U) {\n",
  "    argc = 0U; bsz = 0U;\n",
  "  }\n",
  "  argv = (char **)calloc(argc + 1U, sizeof(char *));\n",
  "  if (!argv) __wasi_proc_exit(127);\n",
  "  if (argc > 0U) {\n",
  "    abuf = (char *)malloc(bsz + 1U);\n",
  "    if (!abuf || __wasi_args_get((int)argv, (int)abuf) != 0) __wasi_proc_exit(127);\n",
  "  }\n",
  "  argv[argc] = (char *)0;\n",
  "  rc = main((int)argc, argv);\n",
  "  __wasi_proc_exit(rc);\n",
  "}\n",
  NULL
};

void s2_load_reactor_rt(void) {
  static const char *const REACTOR_RT[] = {
    "void *memcpy(void *d, const void *s, unsigned int n) {\n",
    "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
    "  unsigned int i; for (i = 0U; i < n; i++) a[i] = b[i]; return d;\n",
    "}\n",
    "void *memmove(void *d, const void *s, unsigned int n) {\n",
    "  unsigned char *a = (unsigned char *)d; const unsigned char *b = (const unsigned char *)s;\n",
    "  unsigned int i;\n",
    "  if (a < b) { for (i = 0U; i < n; i++) a[i] = b[i]; }\n",
    "  else if (a > b) { for (i = n; i > 0U; i--) a[i - 1U] = b[i - 1U]; }\n",
    "  return d;\n",
    "}\n",
    "void *memset(void *d, int c, unsigned int n) {\n",
    "  unsigned char *a = (unsigned char *)d; unsigned int i;\n",
    "  for (i = 0U; i < n; i++) a[i] = (unsigned char)c; return d;\n",
    "}\n",
    "int memcmp(const void *a, const void *b, unsigned int n) {\n",
    "  const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;\n",
    "  unsigned int i; for (i = 0U; i < n; i++) if (p[i] != q[i]) return (int)p[i] - (int)q[i];\n",
    "  return 0;\n",
    "}\n",
    "unsigned int strlen(const char *s) { unsigned int n = 0U; while (s[n]) n++; return n; }\n",
    "int strcmp(const char *a, const char *b) {\n",
    "  while (*a && *a == *b) { a++; b++; } return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
    "}\n",
    "int strncmp(const char *a, const char *b, unsigned int n) {\n",
    "  while (n > 0U && *a && *a == *b) { a++; b++; n--; }\n",
    "  if (n == 0U) return 0; return (int)(unsigned char)*a - (int)(unsigned char)*b;\n",
    "}\n",
    "char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }\n",
    "char *strncpy(char *d, const char *s, unsigned int n) {\n",
    "  unsigned int i = 0U; while (i < n && s[i]) { d[i] = s[i]; i++; }\n",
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
    "  unsigned int nl = strlen(n); if (!nl) return (char *)h;\n",
    "  for (; *h; h++) { if (*h == *n && strncmp(h, n, nl) == 0) return (char *)h; }\n",
    "  return (char *)0;\n",
    "}\n",
    "static void _r_swap(unsigned char *a, unsigned char *b, unsigned int sz) {\n",
    "  unsigned int i; for (i = 0U; i < sz; i++) { unsigned char t = a[i]; a[i] = b[i]; b[i] = t; }\n",
    "}\n",
    "static void _r_sift(unsigned char *p, unsigned int root, unsigned int end, unsigned int sz, int (*cmp)(const void *, const void *)) {\n",
    "  while (root * 2U + 1U < end) {\n",
    "    unsigned int ch = root * 2U + 1U, sw = root;\n",
    "    if (cmp(p + sw * sz, p + ch * sz) < 0) sw = ch;\n",
    "    if (ch + 1U < end && cmp(p + sw * sz, p + (ch + 1U) * sz) < 0) sw = ch + 1U;\n",
    "    if (sw == root) return;\n",
    "    _r_swap(p + root * sz, p + sw * sz, sz); root = sw;\n",
    "  }\n",
    "}\n",
    "void qsort(void *base, unsigned int nm, unsigned int sz, int (*cmp)(const void *, const void *)) {\n",
    "  unsigned char *p = (unsigned char *)base; unsigned int i;\n",
    "  if (nm < 2U || sz == 0U) return;\n",
    "  for (i = nm / 2U; i > 0U; i--) _r_sift(p, i - 1U, nm, sz, cmp);\n",
    "  for (i = nm - 1U; i > 0U; i--) { _r_swap(p, p + i * sz, sz); _r_sift(p, 0U, i, sz, cmp); }\n",
    "}\n",
    "long long strtoll(const char *s, char **ep, int base) {\n",
    "  const char *orig = s; int neg = 0, any = 0; unsigned long long acc = 0ULL;\n",
    "  while (*s == ' ' || *s == '\\t' || *s == '\\n' || *s == '\\r') s++;\n",
    "  if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;\n",
    "  if (base == 0) {\n",
    "    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }\n",
    "    else if (s[0] == '0') { base = 8; s++; any = 1; } else base = 10;\n",
    "  } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;\n",
    "  while (*s) {\n",
    "    int d = -1;\n",
    "    if (*s >= '0' && *s <= '9') d = *s - '0';\n",
    "    else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;\n",
    "    else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;\n",
    "    if (d < 0 || d >= base) break;\n",
    "    acc = acc * (unsigned long long)base + (unsigned long long)d; any = 1; s++;\n",
    "  }\n",
    "  if (ep) *ep = (char *)(any ? s : orig);\n",
    "  return neg ? -(long long)acc : (long long)acc;\n",
    "}\n",
    "long strtol(const char *s, char **ep, int b) { return (long)strtoll(s, ep, b); }\n",
    "unsigned long strtoul(const char *s, char **ep, int b) { return (unsigned long)strtoll(s, ep, b); }\n",
    "unsigned long long strtoull(const char *s, char **ep, int b) { return (unsigned long long)strtoll(s, ep, b); }\n",
    "int atoi(const char *s) { return (int)strtoll(s, (char **)0, 10); }\n",
    "long atol(const char *s) { return (long)strtoll(s, (char **)0, 10); }\n",
    NULL
  };
  S2Buf src, pp_out;
  int i;
  pp_reset_macros();
  G_PACK_ALIGN = 0; G_PACK_SP = 0;
  buf_init(&src);
  for (i = 0; REACTOR_RT[i] != NULL; i++) buf_s(&src, REACTOR_RT[i]);
  buf_init(&pp_out);
  pp_process_string((const char *)src.d, src.len, "<reactor_rt>", &pp_out);
  lex_reset();
  lex_all((const char *)pp_out.d, pp_out.len, "<reactor_rt>");
  G_WEAK_DEFS = 1;
  parse_translation_unit();
  G_WEAK_DEFS = 0;
  s2_free(pp_out.d);
  s2_free(src.d);
}

void s2_load_wasi_rt(void) {
  S2Buf src, pp_out;
  int i;
  int had_stdio = (find_tag("_s2_file") != NULL);
  pp_reset_macros();
  G_PACK_ALIGN = 0; G_PACK_SP = 0;
  if (had_stdio) pp_define_cli("_S2_STDIO_H=1");
  buf_init(&src);
  for (i = 0; S2_WASI_RT_CHUNKS[i] != NULL; i++) {
    buf_s(&src, S2_WASI_RT_CHUNKS[i]);
  }
  buf_init(&pp_out);
  pp_process_string((const char *)src.d, src.len, "<wasi_rt>", &pp_out);
  lex_reset();
  lex_all((const char *)pp_out.d, pp_out.len, "<wasi_rt>");
  G_WEAK_DEFS = 1;
  parse_translation_unit();
  G_WEAK_DEFS = 0;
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
  return (const char *)b.d;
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
  static const char *const H_MATH[] = {
    "#ifndef _S2_MATH_H\n#define _S2_MATH_H\n",
    "#define M_PI 3.14159265358979323846\n#define M_E 2.71828182845904523536\n",
    "double __wasm_fabs(double); double __wasm_ceil(double); double __wasm_floor(double);\n",
    "double __wasm_trunc(double); double __wasm_sqrt(double);\n",
    "static inline double fabs(double x) { return __wasm_fabs(x); }\n",
    "static inline float fabsf(float x) { return (float)__wasm_fabs((double)x); }\n",
    "static inline double ceil(double x) { return __wasm_ceil(x); }\n",
    "static inline double floor(double x) { return __wasm_floor(x); }\n",
    "static inline double trunc(double x) { return __wasm_trunc(x); }\n",
    "static inline double sqrt(double x) { return __wasm_sqrt(x); }\n",
    "static inline float sqrtf(float x) { return (float)__wasm_sqrt((double)x); }\n",
    "static inline double fmin(double a, double b) { if (a != a) return b; if (b != b) return a; return a < b ? a : b; }\n",
    "static inline double fmax(double a, double b) { if (a != a) return b; if (b != b) return a; return a > b ? a : b; }\n",
    "static inline double fmod(double a, double b) {\n",
    "  int neg; double r, s;\n",
    "  if (a != a || b != b || b == 0.0) return 0.0 / 0.0;\n",
    "  if ((a - a) != 0.0) return 0.0 / 0.0;\n",
    "  if ((b - b) != 0.0) return a;\n",
    "  neg = (a < 0.0); r = __wasm_fabs(a); b = __wasm_fabs(b);\n",
    "  if (r < b) return a;\n",
    "  if (r / b < 4503599627370496.0) { r = r - __wasm_trunc(r / b) * b; return neg ? -r : r; }\n",
    "  while (r >= b) {\n",
    "    s = b;\n",
    "    while (s <= r * 0.5 && s < 1.0e300) s = s + s;\n",
    "    r = r - s;\n",
    "  }\n",
    "  return neg ? -r : r;\n}\n",
    "static inline double sin(double x) {\n",
    "  double t, s, x2; int n;\n",
    "  if (x != x || (x - x) != 0.0) return 0.0 / 0.0;\n",
    "  x = fmod(x, 6.28318530717958647692);\n",
    "  if (x > 3.14159265358979323846) x -= 6.28318530717958647692;\n",
    "  if (x < -3.14159265358979323846) x += 6.28318530717958647692;\n",
    "  if (x > 1.57079632679489661923) x = 3.14159265358979323846 - x;\n",
    "  if (x < -1.57079632679489661923) x = -3.14159265358979323846 - x;\n",
    "  x2 = x * x; t = x; s = x;\n",
    "  for (n = 1; n <= 11; n++) { t = -t * x2 / (double)((2 * n) * (2 * n + 1)); s += t; }\n",
    "  return s;\n}\n",
    "static inline double cos(double x) { return sin(x + 1.57079632679489661923); }\n",
    "static inline float sinf(float x) { return (float)sin((double)x); }\n",
    "static inline float cosf(float x) { return (float)cos((double)x); }\n",
    "static inline double tan(double x) { return sin(x) / cos(x); }\n",
    "static inline double atan(double x) {\n",
    "  int neg = 0, inv = 0; double x2, t, s; int n;\n",
    "  if (x != x) return x;\n",
    "  if (x < 0.0) { neg = 1; x = -x; }\n",
    "  if ((x - x) != 0.0) return neg ? -1.57079632679489661923 : 1.57079632679489661923;\n",
    "  if (x > 1.0) { inv = 1; x = 1.0 / x; }\n",
    "  x = x / (1.0 + __wasm_sqrt(1.0 + x * x));\n",
    "  x2 = x * x; t = x; s = x;\n",
    "  for (n = 1; n <= 11; n++) { t = -t * x2; s += t / (double)(2 * n + 1); }\n",
    "  s *= 2.0;\n",
    "  if (inv) s = 1.57079632679489661923 - s;\n",
    "  return neg ? -s : s;\n}\n",
    "static inline double atan2(double y, double x) {\n",
    "  if (y != y || x != x) return 0.0 / 0.0;\n",
    "  if ((y - y) != 0.0 && (x - x) != 0.0) {\n",
    "    double q = (x < 0.0) ? 2.35619449019234492885 : 0.78539816339744830962;\n",
    "    return (y < 0.0) ? -q : q;\n",
    "  }\n",
    "  if (x > 0.0) return atan(y / x);\n",
    "  if (x < 0.0 && y >= 0.0) return atan(y / x) + 3.14159265358979323846;\n",
    "  if (x < 0.0 && y < 0.0) return atan(y / x) - 3.14159265358979323846;\n",
    "  if (y > 0.0) return 1.57079632679489661923;\n",
    "  if (y < 0.0) return -1.57079632679489661923;\n",
    "  return 0.0;\n}\n",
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
    pp_define_cli((const char *)db.d);
  }

  buf_init(&pp_out);
  pp_process_string(src, slen, "<input>", &pp_out);
  if (!G_HAD_ERR) {
    lex_reset();
    lex_all((const char *)pp_out.d, pp_out.len, "<input>");
  }
  if (!G_HAD_ERR) parse_translation_unit();
  if (!G_HAD_ERR) {
    if (G_REACTOR) s2_load_reactor_rt();
    else s2_load_wasi_rt();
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
