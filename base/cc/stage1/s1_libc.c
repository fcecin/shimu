/* ============================================================================
 * base/cc/stage1/s1_libc.c — Freestanding Linux x86_64 Bootstrap C Runtime
 *
 * 100% clean-room minimal C89/POSIX libc over raw Linux x86_64 syscalls
 * (_s1_syscall), providing the exact runtime needed by Stage-1 compiled
 * bootstrap tools (such as upstream TinyCC) with zero host /usr/include or
 * glibc/musl installed.
 * ============================================================================ */

#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <math.h>
#include <setjmp.h>
#include <assert.h>
#include <glob.h>
#include <dlfcn.h>
#include <signal.h>

extern long _s1_syscall(long n, long a1, long a2, long a3, long a4, long a5, long a6);

void longjmp(jmp_buf env, int val) { _s1_longjmp(env, val); }

char **environ = 0;
static int _s1_errno_val = 0;

int *__s1_errno_loc(void) { return &_s1_errno_val; }

static long _s1_ret(long r) {
  if (r < 0 && r >= -4095) {
    _s1_errno_val = (int)(-r);
    return -1;
  }
  return r;
}

/* ---- Linux x86_64 Raw Syscall Wrappers ----------------------------------- */

ssize_t read(int fd, void *buf, size_t count) {
  return (ssize_t)_s1_ret(_s1_syscall(0, fd, (long)buf, (long)count, 0, 0, 0));
}

ssize_t write(int fd, const void *buf, size_t count) {
  return (ssize_t)_s1_ret(_s1_syscall(1, fd, (long)buf, (long)count, 0, 0, 0));
}

int open(const char *pathname, int flags, ...) {
  mode_t mode = 0;
  if (flags & O_CREAT) {
    va_list ap;
    va_start(ap, flags);
    mode = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  return (int)_s1_ret(_s1_syscall(2, (long)pathname, flags, (long)mode, 0, 0, 0));
}

int close(int fd) {
  return (int)_s1_ret(_s1_syscall(3, fd, 0, 0, 0, 0, 0));
}

int stat(const char *path, struct stat *st) {
  return (int)_s1_ret(_s1_syscall(4, (long)path, (long)st, 0, 0, 0, 0));
}

int fstat(int fd, struct stat *st) {
  return (int)_s1_ret(_s1_syscall(5, fd, (long)st, 0, 0, 0, 0));
}

int lstat(const char *path, struct stat *st) {
  return (int)_s1_ret(_s1_syscall(6, (long)path, (long)st, 0, 0, 0, 0));
}

off_t lseek(int fd, off_t offset, int whence) {
  return (off_t)_s1_ret(_s1_syscall(8, fd, offset, whence, 0, 0, 0));
}

void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset) {
  long r = _s1_syscall(9, (long)addr, (long)length, prot, flags, fd, offset);
  if (r < 0 && r >= -4095) { _s1_errno_val = (int)(-r); return MAP_FAILED; }
  return (void *)r;
}

int mprotect(void *addr, size_t len, int prot) {
  return (int)_s1_ret(_s1_syscall(10, (long)addr, (long)len, prot, 0, 0, 0));
}

int munmap(void *addr, size_t length) {
  return (int)_s1_ret(_s1_syscall(11, (long)addr, (long)length, 0, 0, 0, 0));
}

int access(const char *pathname, int mode) {
  return (int)_s1_ret(_s1_syscall(21, (long)pathname, mode, 0, 0, 0, 0));
}

pid_t getpid(void) { return (pid_t)_s1_syscall(39, 0, 0, 0, 0, 0, 0); }

pid_t fork(void) { return (pid_t)_s1_ret(_s1_syscall(57, 0, 0, 0, 0, 0, 0)); }

int execve(const char *path, char *const argv[], char *const envp[]) {
  return (int)_s1_ret(_s1_syscall(59, (long)path, (long)argv, (long)envp, 0, 0, 0));
}

void _exit(int status) {
  _s1_syscall(231, status, 0, 0, 0, 0, 0);
  _s1_syscall(60, status, 0, 0, 0, 0, 0);
}

char *getcwd(char *buf, size_t size) {
  if (!buf) {
    if (size == 0) size = 4096;
    buf = (char *)malloc(size);
    if (!buf) return NULL;
  }
  long r = _s1_syscall(79, (long)buf, (long)size, 0, 0, 0, 0);
  if (r < 0 && r >= -4095) { _s1_errno_val = (int)(-r); return NULL; }
  return buf;
}

int chdir(const char *path) {
  return (int)_s1_ret(_s1_syscall(80, (long)path, 0, 0, 0, 0, 0));
}

int rename(const char *oldp, const char *newp) {
  return (int)_s1_ret(_s1_syscall(82, (long)oldp, (long)newp, 0, 0, 0, 0));
}

int mkdir(const char *path, mode_t mode) {
  return (int)_s1_ret(_s1_syscall(83, (long)path, (long)mode, 0, 0, 0, 0));
}

int unlink(const char *pathname) {
  return (int)_s1_ret(_s1_syscall(87, (long)pathname, 0, 0, 0, 0, 0));
}

int remove(const char *path) {
  int r = unlink(path);
  if (r < 0 && _s1_errno_val == EISDIR) {
    r = (int)_s1_ret(_s1_syscall(84, (long)path, 0, 0, 0, 0, 0));
  }
  return r;
}

int chmod(const char *path, mode_t mode) {
  return (int)_s1_ret(_s1_syscall(90, (long)path, (long)mode, 0, 0, 0, 0));
}

int gettimeofday(struct timeval *tv, struct timezone *tz) {
  return (int)_s1_ret(_s1_syscall(96, (long)tv, (long)tz, 0, 0, 0, 0));
}

int isatty(int fd) {
  char ws[16];
  long r = _s1_syscall(16, fd, 0x5413, (long)ws, 0, 0, 0);
  return (r >= 0) ? 1 : 0;
}

long sysconf(int name) {
  if (name == _SC_PAGESIZE) return 4096;
  return -1;
}

/* ---- Memory & String Functions ------------------------------------------- */

void *memcpy(void *dst, const void *src, size_t n) {
  unsigned char *d = (unsigned char *)dst;
  const unsigned char *s = (const unsigned char *)src;
  size_t i = 0;
  while (i < n) { d[i] = s[i]; i++; }
  return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
  unsigned char *d = (unsigned char *)dst;
  const unsigned char *s = (const unsigned char *)src;
  if (d < s) {
    size_t i = 0;
    while (i < n) { d[i] = s[i]; i++; }
  } else if (d > s) {
    size_t i = n;
    while (i > 0) { i--; d[i] = s[i]; }
  }
  return dst;
}

void *memset(void *s, int c, size_t n) {
  unsigned char *p = (unsigned char *)s;
  unsigned char v = (unsigned char)c;
  size_t i = 0;
  while (i < n) { p[i] = v; i++; }
  return s;
}

int memcmp(const void *a, const void *b, size_t n) {
  const unsigned char *p = (const unsigned char *)a;
  const unsigned char *q = (const unsigned char *)b;
  size_t i = 0;
  while (i < n) {
    if (p[i] != q[i]) return (int)p[i] - (int)q[i];
    i++;
  }
  return 0;
}

void *memchr(const void *s, int c, size_t n) {
  const unsigned char *p = (const unsigned char *)s;
  unsigned char v = (unsigned char)c;
  size_t i = 0;
  while (i < n) {
    if (p[i] == v) return (void *)(p + i);
    i++;
  }
  return NULL;
}

size_t strlen(const char *s) {
  size_t n = 0;
  while (s[n]) n++;
  return n;
}

size_t strnlen(const char *s, size_t maxlen) {
  size_t n = 0;
  while (n < maxlen && s[n]) n++;
  return n;
}

int strcmp(const char *a, const char *b) {
  while (*a && *a == *b) { a++; b++; }
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
  while (n > 0 && *a && *a == *b) { a++; b++; n--; }
  if (n == 0) return 0;
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int tolower(int c) { return (c >= 'A' && c <= 'Z') ? (c + 32) : c; }
int toupper(int c) { return (c >= 'a' && c <= 'z') ? (c - 32) : c; }
int isalpha(int c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
int isdigit(int c) { return (c >= '0' && c <= '9'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
int isupper(int c) { return (c >= 'A' && c <= 'Z'); }
int islower(int c) { return (c >= 'a' && c <= 'z'); }
int isprint(int c) { return (c >= 32 && c <= 126); }

int strcasecmp(const char *a, const char *b) {
  while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
  return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n) {
  while (n > 0 && *a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; n--; }
  if (n == 0) return 0;
  return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

char *strcpy(char *dst, const char *src) {
  char *r = dst;
  while ((*dst++ = *src++) != 0) {}
  return r;
}

char *strncpy(char *dst, const char *src, size_t n) {
  size_t i = 0;
  while (i < n && src[i]) { dst[i] = src[i]; i++; }
  while (i < n) { dst[i] = 0; i++; }
  return dst;
}

char *strcat(char *dst, const char *src) {
  char *p = dst + strlen(dst);
  strcpy(p, src);
  return dst;
}

char *strncat(char *dst, const char *src, size_t n) {
  char *p = dst + strlen(dst);
  size_t i = 0;
  while (i < n && src[i]) { p[i] = src[i]; i++; }
  p[i] = 0;
  return dst;
}

char *strchr(const char *s, int c) {
  char ch = (char)c;
  while (*s) {
    if (*s == ch) return (char *)s;
    s++;
  }
  return ch == 0 ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
  char ch = (char)c;
  const char *last = NULL;
  while (*s) {
    if (*s == ch) last = s;
    s++;
  }
  return ch == 0 ? (char *)s : (char *)last;
}

char *strpbrk(const char *s, const char *accept) {
  while (*s) {
    if (strchr(accept, (unsigned char)*s)) return (char *)s;
    s++;
  }
  return NULL;
}

char *strstr(const char *h, const char *n) {
  size_t nl = strlen(n);
  if (nl == 0) return (char *)h;
  while (*h) {
    if (*h == *n && strncmp(h, n, nl) == 0) return (char *)h;
    h++;
  }
  return NULL;
}

char *strdup(const char *s) {
  size_t n = strlen(s) + 1;
  char *p = (char *)malloc(n);
  if (p) memcpy(p, s, n);
  return p;
}

char *strerror(int errnum) {
  if (errnum == 0) return "Success";
  if (errnum == ENOENT) return "No such file or directory";
  if (errnum == EACCES) return "Permission denied";
  if (errnum == ENOMEM) return "Out of memory";
  if (errnum == EEXIST) return "File exists";
  if (errnum == EISDIR) return "Is a directory";
  if (errnum == EINVAL) return "Invalid argument";
  if (errnum == ERANGE) return "Numerical result out of range";
  return "I/O error";
}

/* ---- Allocator (mmap slabs + direct large blocks) ------------------------ */

static unsigned char *_s1_slab = NULL;
static size_t _s1_slab_off = 0;
static size_t _s1_slab_cap = 0;

void *malloc(size_t size) {
  if (size == 0) size = 1;
  size_t aligned = (size + 15UL) & ~15UL;
  size_t total = aligned + 16UL;
  if (total >= 262144UL) {
    size_t map_sz = (total + 4095UL) & ~4095UL;
    void *m = mmap(NULL, map_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) return NULL;
    ((size_t *)m)[0] = size;
    ((size_t *)m)[1] = map_sz;
    return (unsigned char *)m + 16;
  }
  if (!_s1_slab || _s1_slab_off + total > _s1_slab_cap) {
    size_t chunk = 4194304UL;
    void *m = mmap(NULL, chunk, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) return NULL;
    _s1_slab = (unsigned char *)m;
    _s1_slab_off = 0;
    _s1_slab_cap = chunk;
  }
  unsigned char *p = _s1_slab + _s1_slab_off;
  _s1_slab_off += total;
  ((size_t *)p)[0] = size;
  ((size_t *)p)[1] = 0;
  return p + 16;
}

void *calloc(size_t nmemb, size_t size) {
  size_t n = nmemb * size;
  void *p = malloc(n);
  if (p) memset(p, 0, n);
  return p;
}

void free(void *ptr) {
  if (!ptr) return;
  size_t *hdr = (size_t *)((unsigned char *)ptr - 16);
  if (hdr[1] != 0) munmap(hdr, hdr[1]);
}

void *realloc(void *ptr, size_t size) {
  if (!ptr) return malloc(size);
  if (size == 0) { free(ptr); return NULL; }
  size_t *hdr = (size_t *)((unsigned char *)ptr - 16);
  size_t old = hdr[0];
  if (size <= old) return ptr;
  void *q = malloc(size);
  if (!q) return NULL;
  memcpy(q, ptr, old);
  free(ptr);
  return q;
}

/* ---- Buffered FILE* I/O -------------------------------------------------- */

static FILE _s1_stdin_obj  = { 0, 1, 0, 0, 0, 0, {0}, 0, 0 };
static FILE _s1_stdout_obj = { 1, 2, 0, 0, 0, 0, {0}, 0, 0 };
static FILE _s1_stderr_obj = { 2, 2, 0, 0, 0, 0, {0}, 0, 0 };
FILE *stdin  = &_s1_stdin_obj;
FILE *stdout = &_s1_stdout_obj;
FILE *stderr = &_s1_stderr_obj;

int fflush(FILE *f) {
  if (!f) { fflush(stdout); fflush(stderr); return 0; }
  if ((f->flags & 4) && f->pos > 0) {
    int off = 0;
    while (off < f->pos) {
      ssize_t w = write(f->fd, f->buf + off, (size_t)(f->pos - off));
      if (w <= 0) { f->err = 1; f->pos = 0; f->flags &= ~4; return EOF; }
      off += (int)w;
    }
    f->pos = 0;
  }
  f->flags &= ~4;
  return 0;
}

void exit(int status) {
  fflush(stdout);
  fflush(stderr);
  _exit(status);
}

void abort(void) { _exit(134); }

static int _s1_mode_flags(const char *mode, int *fflags) {
  int of = O_RDONLY;
  *fflags = 1;
  if (!mode) return of;
  if (mode[0] == 'r') {
    of = strchr(mode, '+') ? O_RDWR : O_RDONLY;
    *fflags = strchr(mode, '+') ? 3 : 1;
  } else if (mode[0] == 'w') {
    of = (strchr(mode, '+') ? O_RDWR : O_WRONLY) | O_CREAT | O_TRUNC;
    *fflags = strchr(mode, '+') ? 3 : 2;
  } else if (mode[0] == 'a') {
    of = (strchr(mode, '+') ? O_RDWR : O_WRONLY) | O_CREAT | O_APPEND;
    *fflags = strchr(mode, '+') ? 3 : 2;
  }
  return of;
}

FILE *fdopen(int fd, const char *mode) {
  if (fd < 0) return NULL;
  int ff = 1;
  _s1_mode_flags(mode, &ff);
  FILE *f = (FILE *)calloc(1, sizeof(FILE));
  if (!f) return NULL;
  f->fd = fd;
  f->flags = ff;
  return f;
}

FILE *fopen(const char *path, const char *mode) {
  int ff = 1;
  int of = _s1_mode_flags(mode, &ff);
  int fd = open(path, of, 0666);
  if (fd < 0) return NULL;
  FILE *f = (FILE *)calloc(1, sizeof(FILE));
  if (!f) { close(fd); return NULL; }
  f->fd = fd;
  f->flags = ff;
  return f;
}

FILE *freopen(const char *path, const char *mode, FILE *f) {
  if (!f) return NULL;
  fflush(f);
  if (f->fd > 2) close(f->fd);
  int ff = 1;
  int of = _s1_mode_flags(mode, &ff);
  int fd = open(path, of, 0666);
  if (fd < 0) return NULL;
  f->fd = fd;
  f->flags = ff;
  f->eof = 0; f->err = 0; f->has_unget = 0; f->pos = 0; f->len = 0;
  return f;
}

int fclose(FILE *f) {
  if (!f) return EOF;
  fflush(f);
  int r = close(f->fd);
  if (f != stdin && f != stdout && f != stderr) free(f);
  return r == 0 ? 0 : EOF;
}

int fileno(FILE *f) { return f ? f->fd : -1; }
int feof(FILE *f) { return f ? f->eof : 1; }
int ferror(FILE *f) { return f ? f->err : 1; }
void clearerr(FILE *f) { if (f) { f->eof = 0; f->err = 0; } }

int fgetc(FILE *f) {
  if (!f) return EOF;
  if (f->flags & 4) fflush(f);
  if (f->has_unget) { f->has_unget = 0; return f->unget_ch; }
  if (f->pos >= f->len) {
    ssize_t n = read(f->fd, f->buf, sizeof(f->buf));
    if (n <= 0) { if (n == 0) f->eof = 1; else f->err = 1; return EOF; }
    f->pos = 0;
    f->len = (int)n;
  }
  return (int)f->buf[f->pos++];
}

int getc(FILE *f) { return fgetc(f); }
int getchar(void) { return fgetc(stdin); }

int ungetc(int c, FILE *f) {
  if (!f || c == EOF) return EOF;
  f->has_unget = 1;
  f->unget_ch = (unsigned char)c;
  f->eof = 0;
  return f->unget_ch;
}

int fputc(int c, FILE *f) {
  if (!f) return EOF;
  unsigned char b = (unsigned char)c;
  if (f == stderr) {
    return write(f->fd, &b, 1) == 1 ? (int)b : EOF;
  }
  if (!(f->flags & 4) && (f->len > 0 || f->has_unget)) {
    long back = (long)(f->len - f->pos) + (f->has_unget ? 1 : 0);
    if (back > 0) lseek(f->fd, -back, SEEK_CUR);
    f->pos = 0; f->len = 0; f->has_unget = 0;
  }
  if (f->pos >= (int)sizeof(f->buf)) {
    if (fflush(f) == EOF) return EOF;
  }
  f->flags |= 4;
  f->buf[f->pos++] = b;
  if (f == stdout && b == '\n') fflush(f);
  return (int)b;
}

int putc(int c, FILE *f) { return fputc(c, f); }
int putchar(int c) { return fputc(c, stdout); }

int fputs(const char *s, FILE *f) {
  size_t n = strlen(s);
  return fwrite(s, 1, n, f) == n ? 0 : EOF;
}

int puts(const char *s) {
  if (fputs(s, stdout) == EOF) return EOF;
  return fputc('\n', stdout) == EOF ? EOF : 0;
}

char *fgets(char *s, int size, FILE *f) {
  if (size <= 0) return NULL;
  int i = 0;
  while (i < size - 1) {
    int c = fgetc(f);
    if (c == EOF) { if (i == 0) return NULL; break; }
    s[i++] = (char)c;
    if (c == '\n') break;
  }
  s[i] = 0;
  return s;
}

size_t fread(void *ptr, size_t size, size_t nmemb, FILE *f) {
  size_t tot = size * nmemb;
  if (tot == 0 || !f) return 0;
  if (f->flags & 4) fflush(f);
  unsigned char *out = (unsigned char *)ptr;
  size_t got = 0;
  while (got < tot) {
    if (f->has_unget) {
      out[got++] = (unsigned char)f->unget_ch;
      f->has_unget = 0;
      continue;
    }
    if (f->pos < f->len) {
      size_t avail = (size_t)(f->len - f->pos);
      size_t take = (tot - got < avail) ? (tot - got) : avail;
      memcpy(out + got, f->buf + f->pos, take);
      f->pos += (int)take;
      got += take;
    } else if (tot - got >= sizeof(f->buf)) {
      ssize_t n = read(f->fd, out + got, tot - got);
      if (n <= 0) { if (n == 0) f->eof = 1; else f->err = 1; break; }
      got += (size_t)n;
    } else {
      ssize_t n = read(f->fd, f->buf, sizeof(f->buf));
      if (n <= 0) { if (n == 0) f->eof = 1; else f->err = 1; break; }
      f->pos = 0;
      f->len = (int)n;
    }
  }
  return size > 0 ? got / size : 0;
}

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *f) {
  size_t tot = size * nmemb;
  if (tot == 0 || !f) return 0;
  if (!(f->flags & 4) && (f->len > 0 || f->has_unget)) {
    long back = (long)(f->len - f->pos) + (f->has_unget ? 1 : 0);
    if (back > 0) lseek(f->fd, -back, SEEK_CUR);
    f->pos = 0; f->len = 0; f->has_unget = 0;
  }
  const unsigned char *in = (const unsigned char *)ptr;
  if (f == stderr || tot >= sizeof(f->buf)) {
    if (fflush(f) == EOF) return 0;
    size_t off = 0;
    while (off < tot) {
      ssize_t w = write(f->fd, in + off, tot - off);
      if (w <= 0) { f->err = 1; break; }
      off += (size_t)w;
    }
    return size > 0 ? off / size : 0;
  }
  size_t i = 0;
  while (i < tot) {
    if (f->pos >= (int)sizeof(f->buf)) {
      if (fflush(f) == EOF) break;
    }
    f->flags |= 4;
    f->buf[f->pos++] = in[i++];
  }
  if (f == stdout) fflush(f);
  return size > 0 ? i / size : 0;
}

int fseek(FILE *f, long offset, int whence) {
  if (!f) return -1;
  if (f->flags & 4) fflush(f);
  else if (whence == SEEK_CUR) {
    offset -= (long)(f->len - f->pos) + (f->has_unget ? 1 : 0);
  }
  f->pos = 0; f->len = 0; f->has_unget = 0; f->eof = 0;
  return lseek(f->fd, offset, whence) < 0 ? -1 : 0;
}

long ftell(FILE *f) {
  if (!f) return -1;
  if (f->flags & 4) fflush(f);
  long r = (long)lseek(f->fd, 0, SEEK_CUR);
  if (r < 0) return -1;
  if (!(f->flags & 4)) r -= (long)(f->len - f->pos) + (f->has_unget ? 1 : 0);
  return r;
}

void rewind(FILE *f) { fseek(f, 0, SEEK_SET); clearerr(f); }

/* ---- Full vsnprintf / printf Family -------------------------------------- */

static void _s1_outc(char *buf, size_t size, size_t *pos, char c) {
  if (buf && *pos + 1 < size) buf[*pos] = c;
  (*pos)++;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
  size_t pos = 0;
  while (*fmt) {
    if (*fmt != '%') { _s1_outc(buf, size, &pos, *fmt++); continue; }
    fmt++;
    int left = 0, plus = 0, sp = 0, alt = 0, zpad = 0;
    while (*fmt == '-' || *fmt == '+' || *fmt == ' ' || *fmt == '#' || *fmt == '0') {
      if (*fmt == '-') left = 1;
      else if (*fmt == '+') plus = 1;
      else if (*fmt == ' ') sp = 1;
      else if (*fmt == '#') alt = 1;
      else if (*fmt == '0') zpad = 1;
      fmt++;
    }
    int width = 0;
    if (*fmt == '*') { width = va_arg(ap, int); fmt++; if (width < 0) { left = 1; width = -width; } }
    else { while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; } }
    int prec = -1;
    if (*fmt == '.') {
      fmt++;
      prec = 0;
      if (*fmt == '*') { prec = va_arg(ap, int); fmt++; if (prec < 0) prec = -1; }
      else { while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; } }
    }
    int lmod = 0;
    while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z' || *fmt == 'j' || *fmt == 't' || *fmt == 'L') {
      if (*fmt == 'l' || *fmt == 'z' || *fmt == 'j' || *fmt == 't') lmod++;
      fmt++;
    }
    char spec = *fmt;
    if (!spec) break;
    fmt++;
    if (spec == '%') {
      _s1_outc(buf, size, &pos, '%');
    } else if (spec == 'c') {
      char ch = (char)va_arg(ap, int);
      int pad = width > 1 ? width - 1 : 0;
      if (!left) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
      _s1_outc(buf, size, &pos, ch);
      if (left) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
    } else if (spec == 's') {
      const char *s = va_arg(ap, const char *);
      if (!s) s = "(null)";
      size_t sl = (prec >= 0) ? strnlen(s, (size_t)prec) : strlen(s);
      int pad = width > (int)sl ? width - (int)sl : 0;
      if (!left) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
      size_t k = 0;
      while (k < sl) { _s1_outc(buf, size, &pos, s[k]); k++; }
      if (left) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
    } else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X' || spec == 'o' || spec == 'p') {
      int is_signed = (spec == 'd' || spec == 'i');
      unsigned long uv = 0;
      int neg = 0;
      if (spec == 'p') {
        uv = (unsigned long)va_arg(ap, void *);
        alt = 1;
        spec = 'x';
      } else if (is_signed) {
        long sv = (lmod > 0) ? va_arg(ap, long) : (long)va_arg(ap, int);
        if (sv < 0) { neg = 1; uv = (unsigned long)(-(sv + 1)) + 1UL; }
        else uv = (unsigned long)sv;
      } else {
        uv = (lmod > 0) ? va_arg(ap, unsigned long) : (unsigned long)va_arg(ap, unsigned int);
      }
      unsigned long base = (spec == 'o') ? 8UL : ((spec == 'x' || spec == 'X') ? 16UL : 10UL);
      const char *digs = (spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
      char tmp[64];
      int n = 0;
      if (uv == 0) {
        if (prec != 0) tmp[n++] = '0';
      } else {
        while (uv > 0) { tmp[n++] = digs[uv % base]; uv /= base; }
      }
      int zprec = prec > n ? prec - n : 0;
      const char *pfx = "";
      if (neg) pfx = "-";
      else if (is_signed && plus) pfx = "+";
      else if (is_signed && sp) pfx = " ";
      else if (alt && spec == 'x' && n > 0 && !(n == 1 && tmp[0] == '0')) pfx = "0x";
      else if (alt && spec == 'X' && n > 0 && !(n == 1 && tmp[0] == '0')) pfx = "0X";
      else if (alt && spec == 'o' && zprec == 0 && (n == 0 || tmp[n - 1] != '0')) pfx = "0";
      int pl = (int)strlen(pfx);
      int tot = pl + zprec + n;
      int pad = width > tot ? width - tot : 0;
      int use_zero = zpad && !left && prec < 0;
      if (!left && !use_zero) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
      int pk = 0; while (pk < pl) { _s1_outc(buf, size, &pos, pfx[pk]); pk++; }
      if (use_zero) { while (pad-- > 0) _s1_outc(buf, size, &pos, '0'); }
      while (zprec-- > 0) _s1_outc(buf, size, &pos, '0');
      int i = n - 1; while (i >= 0) { _s1_outc(buf, size, &pos, tmp[i]); i--; }
      if (left) { while (pad-- > 0) _s1_outc(buf, size, &pos, ' '); }
    } else if (spec == 'f' || spec == 'g' || spec == 'e' || spec == 'F' || spec == 'G' || spec == 'E') {
      double dv = va_arg(ap, double);
      if (dv != dv) {
        const char *ns = (spec == 'F' || spec == 'G' || spec == 'E') ? "NAN" : "nan";
        while (*ns) _s1_outc(buf, size, &pos, *ns++);
      } else {
        if (dv < 0.0) { _s1_outc(buf, size, &pos, '-'); dv = -dv; }
        if (dv > 1e308) {
          const char *is = (spec == 'F' || spec == 'G' || spec == 'E') ? "INF" : "inf";
          while (*is) _s1_outc(buf, size, &pos, *is++);
        } else if (dv >= 9000000000000000000.0) {
          int exp10 = 0;
          while (dv >= 10.0 && exp10 < 400) { dv *= 0.1; exp10++; }
          int lead = (int)dv;
          if (lead < 0) lead = 0; if (lead > 9) lead = 9;
          _s1_outc(buf, size, &pos, (char)('0' + lead));
          double frac = dv - (double)lead;
          int dp = prec >= 0 ? prec : 6;
          if (dp > 0) {
            _s1_outc(buf, size, &pos, '.');
            int k = 0;
            while (k < dp) {
              frac *= 10.0;
              int d = (int)frac;
              if (d < 0) d = 0; if (d > 9) d = 9;
              _s1_outc(buf, size, &pos, (char)('0' + d));
              frac -= (double)d;
              k++;
            }
          }
          _s1_outc(buf, size, &pos, (spec == 'E' || spec == 'G') ? 'E' : 'e');
          _s1_outc(buf, size, &pos, '+');
          char eb[16]; int en = 0;
          while (exp10 > 0) { eb[en++] = (char)('0' + (exp10 % 10)); exp10 /= 10; }
          if (en < 2) eb[en++] = '0';
          while (en > 0) _s1_outc(buf, size, &pos, eb[--en]);
        } else {
          long ip = (long)dv;
          double frac = dv - (double)ip;
          char tmp[32]; int n = 0;
          if (ip == 0) tmp[n++] = '0';
          else { unsigned long u = (unsigned long)ip; while (u > 0) { tmp[n++] = (char)('0' + (u % 10)); u /= 10; } }
          while (n > 0) _s1_outc(buf, size, &pos, tmp[--n]);
          int dp = prec >= 0 ? prec : 6;
          if (dp > 0) {
            _s1_outc(buf, size, &pos, '.');
            int k = 0;
            while (k < dp) {
              frac *= 10.0;
              int d = (int)frac;
              if (d < 0) d = 0; if (d > 9) d = 9;
              _s1_outc(buf, size, &pos, (char)('0' + d));
              frac -= (double)d;
              k++;
            }
          }
        }
      }
    } else {
      _s1_outc(buf, size, &pos, '%');
      _s1_outc(buf, size, &pos, spec);
    }
  }
  if (buf && size > 0) {
    buf[pos < size ? pos : size - 1] = 0;
  }
  return (int)pos;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vsnprintf(buf, size, fmt, ap);
  va_end(ap);
  return r;
}

int sprintf(char *buf, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vsnprintf(buf, 1073741824UL, fmt, ap);
  va_end(ap);
  return r;
}

int vfprintf(FILE *f, const char *fmt, va_list ap) {
  char sbuf[1024];
  va_list ap2;
  va_copy(ap2, ap);
  int n = vsnprintf(sbuf, sizeof(sbuf), fmt, ap);
  if (n < 0) return n;
  if ((size_t)n < sizeof(sbuf)) {
    fwrite(sbuf, 1, (size_t)n, f);
  } else {
    char *dbuf = (char *)malloc((size_t)n + 1);
    if (!dbuf) return -1;
    vsnprintf(dbuf, (size_t)n + 1, fmt, ap2);
    fwrite(dbuf, 1, (size_t)n, f);
    free(dbuf);
  }
  return n;
}

int fprintf(FILE *f, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vfprintf(f, fmt, ap);
  va_end(ap);
  return r;
}

int vprintf(const char *fmt, va_list ap) { return vfprintf(stdout, fmt, ap); }

int printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vfprintf(stdout, fmt, ap);
  va_end(ap);
  return r;
}

void perror(const char *s) {
  if (s && *s) fprintf(stderr, "%s: %s\n", s, strerror(_s1_errno_val));
  else fprintf(stderr, "%s\n", strerror(_s1_errno_val));
}

/* ---- Numeric Parsing, Math & Sorting ------------------------------------- */

static int _s1_digval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'z') return c - 'a' + 10;
  if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
  return 99;
}

static unsigned long long _s1_parse_uint(const char *s, const char **end_out, int base, int *ovf_out) {
  if (base == 0) {
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && _s1_digval((unsigned char)s[2]) < 16) {
      base = 16; s += 2;
    } else if (s[0] == '0') {
      base = 8;
    } else {
      base = 10;
    }
  } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && _s1_digval((unsigned char)s[2]) < 16) {
    s += 2;
  }
  const char *start = s;
  unsigned long long v = 0;
  int ovf = 0;
  unsigned long long b = (unsigned long long)base;
  while (*s) {
    int d = _s1_digval((unsigned char)*s);
    if (d >= base) break;
    if (v > (ULLONG_MAX - (unsigned long long)d) / b) ovf = 1;
    else v = v * b + (unsigned long long)d;
    s++;
  }
  *end_out = (s == start) ? NULL : s;
  *ovf_out = ovf;
  return v;
}

unsigned long long strtoull(const char *nptr, char **endptr, int base) {
  const char *s = nptr;
  while (isspace((unsigned char)*s)) s++;
  int neg = 0;
  if (*s == '-') { neg = 1; s++; }
  else if (*s == '+') s++;
  const char *ep = NULL;
  int ovf = 0;
  unsigned long long v = _s1_parse_uint(s, &ep, base, &ovf);
  if (endptr) *endptr = (char *)(ep ? ep : nptr);
  if (ovf) { _s1_errno_val = ERANGE; return ULLONG_MAX; }
  return neg ? (0ULL - v) : v;
}

unsigned long strtoul(const char *nptr, char **endptr, int base) {
  return (unsigned long)strtoull(nptr, endptr, base);
}

long long strtoll(const char *nptr, char **endptr, int base) {
  const char *s = nptr;
  while (isspace((unsigned char)*s)) s++;
  int neg = 0;
  if (*s == '-') { neg = 1; s++; }
  else if (*s == '+') s++;
  const char *ep = NULL;
  int ovf = 0;
  unsigned long long v = _s1_parse_uint(s, &ep, base, &ovf);
  if (endptr) *endptr = (char *)(ep ? ep : nptr);
  if (neg) {
    if (ovf || v > (unsigned long long)LLONG_MAX + 1ULL) { _s1_errno_val = ERANGE; return LLONG_MIN; }
    return (long long)(0ULL - v);
  }
  if (ovf || v > (unsigned long long)LLONG_MAX) { _s1_errno_val = ERANGE; return LLONG_MAX; }
  return (long long)v;
}

long strtol(const char *nptr, char **endptr, int base) {
  return (long)strtoll(nptr, endptr, base);
}

int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
long atol(const char *s) { return strtol(s, NULL, 10); }
int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }

double ldexp(double x, int exp) {
  if (x == 0.0 || x != x || x > 1e308 || x < -1e308) return x;
  if (exp > 2048) return (x < 0.0 ? -1e308 : 1e308) * 1e308;
  if (exp < -2048) return 0.0;
  while (exp > 0) { x *= 2.0; exp--; }
  while (exp < 0) { x *= 0.5; exp++; }
  return x;
}

long double ldexpl(long double x, int exp) { return (long double)ldexp((double)x, exp); }
double fabs(double x) { return x < 0.0 ? -x : x; }
double floor(double x) { long i = (long)x; return (x < (double)i) ? (double)(i - 1) : (double)i; }
double ceil(double x) { long i = (long)x; return (x > (double)i) ? (double)(i + 1) : (double)i; }
int isnan(double x) { return x != x; }
int isinf(double x) { return x > 1e308 || x < -1e308; }

double sqrt(double x) {
  if (x <= 0.0) return 0.0;
  double g = x;
  int i = 0;
  while (i < 40) { g = 0.5 * (g + x / g); i++; }
  return g;
}

double strtod(const char *nptr, char **endptr) {
  const char *s = nptr;
  while (isspace((unsigned char)*s)) s++;
  int neg = 0;
  if (*s == '-') { neg = 1; s++; }
  else if (*s == '+') s++;
  const char *start = s;
  double v = 0.0;
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    s += 2;
    int any = 0;
    while (isxdigit((unsigned char)*s)) { v = v * 16.0 + (double)_s1_digval((unsigned char)*s); s++; any = 1; }
    if (*s == '.') {
      s++;
      double sc = 1.0 / 16.0;
      while (isxdigit((unsigned char)*s)) { v += (double)_s1_digval((unsigned char)*s) * sc; sc /= 16.0; s++; any = 1; }
    }
    if (any && (*s == 'p' || *s == 'P')) {
      s++;
      int en = 0, ev = 0;
      if (*s == '-') { en = 1; s++; } else if (*s == '+') s++;
      while (isdigit((unsigned char)*s)) {
        if (ev < 10000) ev = ev * 10 + (*s - '0');
        s++;
      }
      v = ldexp(v, en ? -ev : ev);
    }
    if (endptr) *endptr = (char *)(any ? s : nptr);
    return neg ? -v : v;
  }
  int any = 0;
  while (isdigit((unsigned char)*s)) { v = v * 10.0 + (double)(*s - '0'); s++; any = 1; }
  if (*s == '.') {
    s++;
    double sc = 0.1;
    while (isdigit((unsigned char)*s)) { v += (double)(*s - '0') * sc; sc *= 0.1; s++; any = 1; }
  }
  if (any && (*s == 'e' || *s == 'E')) {
    s++;
    int en = 0, ev = 0;
    if (*s == '-') { en = 1; s++; } else if (*s == '+') s++;
    while (isdigit((unsigned char)*s)) {
      if (ev < 1000) ev = ev * 10 + (*s - '0');
      s++;
    }
    if (v != 0.0) {
      if (ev > 400) { v = en ? 0.0 : (1e308 * 1e308); }
      else { while (ev > 0) { v = en ? (v * 0.1) : (v * 10.0); ev--; } }
    }
  }
  if (endptr) *endptr = (char *)(any ? s : nptr);
  return neg ? -v : v;
}

float strtof(const char *nptr, char **endptr) { return (float)strtod(nptr, endptr); }
long double strtold(const char *nptr, char **endptr) { return (long double)strtod(nptr, endptr); }

static void _s1_swap(unsigned char *a, unsigned char *b, size_t sz) {
  size_t i = 0;
  while (i < sz) { unsigned char t = a[i]; a[i] = b[i]; b[i] = t; i++; }
}

void qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *)) {
  if (nmemb < 2 || size == 0) return;
  unsigned char *arr = (unsigned char *)base;
  /* Heapsort: O(N log N) worst-case, O(1) stack space, zero recursion risk */
  size_t start = nmemb / 2;
  while (start > 0) {
    start--;
    size_t root = start;
    while (root * 2 + 1 < nmemb) {
      size_t ch = root * 2 + 1;
      if (ch + 1 < nmemb && compar(arr + ch * size, arr + (ch + 1) * size) < 0) ch++;
      if (compar(arr + root * size, arr + ch * size) < 0) {
        _s1_swap(arr + root * size, arr + ch * size, size);
        root = ch;
      } else break;
    }
  }
  size_t end = nmemb - 1;
  while (end > 0) {
    _s1_swap(arr, arr + end * size, size);
    size_t root = 0;
    while (root * 2 + 1 < end) {
      size_t ch = root * 2 + 1;
      if (ch + 1 < end && compar(arr + ch * size, arr + (ch + 1) * size) < 0) ch++;
      if (compar(arr + root * size, arr + ch * size) < 0) {
        _s1_swap(arr + root * size, arr + ch * size, size);
        root = ch;
      } else break;
    }
    end--;
  }
}

/* ---- Environment, Paths, Time, Exec, Misc -------------------------------- */

char *getenv(const char *name) {
  if (!environ || !name) return NULL;
  size_t nlen = strlen(name);
  char **e = environ;
  while (*e) {
    if (strncmp(*e, name, nlen) == 0 && (*e)[nlen] == '=') return *e + nlen + 1;
    e++;
  }
  return NULL;
}

char *realpath(const char *path, char *resolved) {
  if (!path || !*path) { _s1_errno_val = ENOENT; return NULL; }
  struct stat st;
  if (stat(path, &st) != 0) return NULL;
  char *out = resolved ? resolved : (char *)malloc(PATH_MAX);
  if (!out) return NULL;
  char tmp[PATH_MAX];
  if (path[0] == '/') {
    strncpy(tmp, path, PATH_MAX - 1); tmp[PATH_MAX - 1] = 0;
  } else {
    if (!getcwd(tmp, PATH_MAX - 2)) { if (!resolved) free(out); return NULL; }
    size_t l = strlen(tmp);
    if (l + 1 + strlen(path) >= PATH_MAX) { if (!resolved) free(out); return NULL; }
    tmp[l] = '/'; strcpy(tmp + l + 1, path);
  }
  /* Normalize . and .. */
  char *segs[256];
  int nseg = 0;
  char *p = tmp;
  while (*p) {
    while (*p == '/') p++;
    if (!*p) break;
    char *s = p;
    while (*p && *p != '/') p++;
    if (*p) *p++ = 0;
    if (strcmp(s, ".") == 0) continue;
    if (strcmp(s, "..") == 0) { if (nseg > 0) nseg--; continue; }
    if (nseg < 256) segs[nseg++] = s;
  }
  char *w = out;
  if (nseg == 0) { *w++ = '/'; *w = 0; }
  else {
    int i = 0;
    while (i < nseg) {
      *w++ = '/';
      size_t sl = strlen(segs[i]);
      memcpy(w, segs[i], sl);
      w += sl;
      i++;
    }
    *w = 0;
  }
  return out;
}

int execvp(const char *file, char *const argv[]) {
  if (!file || !*file) { _s1_errno_val = ENOENT; return -1; }
  if (strchr(file, '/')) return execve(file, argv, environ);
  const char *pe = getenv("PATH");
  if (!pe) pe = "/usr/bin:/bin";
  char cand[PATH_MAX];
  while (*pe) {
    const char *c = strchr(pe, ':');
    size_t dl = c ? (size_t)(c - pe) : strlen(pe);
    if (dl + 1 + strlen(file) < PATH_MAX) {
      memcpy(cand, pe, dl);
      cand[dl] = '/';
      strcpy(cand + dl + 1, file);
      execve(cand, argv, environ);
    }
    if (!c) break;
    pe = c + 1;
  }
  _s1_errno_val = ENOENT;
  return -1;
}

int system(const char *cmd) { (void)cmd; return -1; }

time_t time(time_t *tloc) {
  struct timeval tv;
  tv.tv_sec = 0; tv.tv_usec = 0;
  gettimeofday(&tv, NULL);
  if (tloc) *tloc = tv.tv_sec;
  return tv.tv_sec;
}

static struct tm _s1_tm_buf;
struct tm *gmtime(const time_t *timep) {
  long t = timep ? *timep : 0;
  long days = t / 86400L;
  long rem = t % 86400L;
  if (rem < 0) { rem += 86400L; days--; }
  _s1_tm_buf.tm_hour = (int)(rem / 3600L);
  _s1_tm_buf.tm_min  = (int)((rem % 3600L) / 60L);
  _s1_tm_buf.tm_sec  = (int)(rem % 60L);
  _s1_tm_buf.tm_wday = (int)((days + 4L) % 7L);
  if (_s1_tm_buf.tm_wday < 0) _s1_tm_buf.tm_wday += 7;
  int yr = 1970;
  while (1) {
    int leap = (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0));
    long yd = leap ? 366L : 365L;
    if (days >= yd) { days -= yd; yr++; }
    else if (days < 0) { yr--; leap = (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0)); days += leap ? 366L : 365L; }
    else break;
  }
  _s1_tm_buf.tm_year = yr - 1900;
  _s1_tm_buf.tm_yday = (int)days;
  int leap = (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0));
  static const int md[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
  int m = 0;
  while (m < 12) {
    int dim = md[m] + ((m == 1 && leap) ? 1 : 0);
    if (days < dim) break;
    days -= dim;
    m++;
  }
  _s1_tm_buf.tm_mon = m;
  _s1_tm_buf.tm_mday = (int)days + 1;
  _s1_tm_buf.tm_isdst = 0;
  return &_s1_tm_buf;
}

struct tm *localtime(const time_t *timep) { return gmtime(timep); }

int glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob) {
  (void)flags; (void)errfunc;
  if (!pglob) return GLOB_NOMATCH;
  pglob->gl_pathc = 0;
  pglob->gl_pathv = NULL;
  if (!pattern || !*pattern) return GLOB_NOMATCH;
  struct stat st;
  if (stat(pattern, &st) == 0) {
    pglob->gl_pathv = (char **)calloc(2, sizeof(char *));
    if (!pglob->gl_pathv) return GLOB_NOMATCH;
    pglob->gl_pathv[0] = strdup(pattern);
    pglob->gl_pathc = 1;
    return 0;
  }
  return GLOB_NOMATCH;
}

void globfree(glob_t *pglob) {
  if (!pglob || !pglob->gl_pathv) return;
  size_t i = 0;
  while (i < pglob->gl_pathc) { free(pglob->gl_pathv[i]); i++; }
  free(pglob->gl_pathv);
  pglob->gl_pathv = NULL;
  pglob->gl_pathc = 0;
}

void *dlopen(const char *f, int fl) { (void)f; (void)fl; return NULL; }
void *dlsym(void *h, const char *s) { (void)h; (void)s; return NULL; }
int dlclose(void *h) { (void)h; return 0; }
char *dlerror(void) { return "dlopen unsupported in static stage1 bootstrap"; }
sighandler_t signal(int sig, sighandler_t h) { (void)sig; (void)h; return SIG_DFL; }
int raise(int sig) { (void)sig; abort(); return 0; }

void __assert_fail(const char *expr, const char *file, int line, const char *func) {
  (void)func;
  fprintf(stderr, "%s:%d: assertion failed: %s\n", file ? file : "?", line, expr ? expr : "?");
  abort();
}
