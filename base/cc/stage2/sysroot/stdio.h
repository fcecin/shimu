#ifndef _S2_STDIO_H
#define _S2_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#include <sys/types.h>
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define BUFSIZ 4096
#define FILENAME_MAX 4096
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#if defined(_WIN32)
typedef struct _iobuf {
  char *_ptr; int _cnt; char *_base;
  int _flag, _file, _charbuf, _bufsiz; char *_tmpfname;
} FILE;
FILE *__iob_func(void);
#define stdin (&__iob_func()[0])
#define stdout (&__iob_func()[1])
#define stderr (&__iob_func()[2])
#elif defined(__APPLE__)
typedef struct __sFILE FILE;
extern FILE *__stdinp, *__stdoutp, *__stderrp;
#define stdin __stdinp
#define stdout __stdoutp
#define stderr __stderrp
#else
typedef struct _s2_file {
  int fd, flags, eof, err, has_unget, unget_ch;
  unsigned char buf[4096]; int pos, len;
} FILE;
extern FILE *stdin, *stdout, *stderr;
#endif
typedef long long fpos_t;
FILE *fopen(const char *, const char *), *freopen(const char *, const char *, FILE *), *tmpfile(void);
size_t fread(void *, size_t, size_t, FILE *), fwrite(const void *, size_t, size_t, FILE *);
long ftell(FILE *);
char *fgets(char *, int, FILE *);
void rewind(FILE *), clearerr(FILE *), perror(const char *);
int fclose(FILE *), fflush(FILE *), setvbuf(FILE *, char *, int, size_t), fseek(FILE *, long, int),
    fgetpos(FILE *, fpos_t *), fsetpos(FILE *, const fpos_t *),
    feof(FILE *), ferror(FILE *), fgetc(FILE *), getc(FILE *), getchar(void), ungetc(int, FILE *),
    fputc(int, FILE *), putc(int, FILE *), putchar(int), fputs(const char *, FILE *), puts(const char *),
    remove(const char *), rename(const char *, const char *),
    sprintf(char *, const char *, ...), vsprintf(char *, const char *, va_list),
    fprintf(FILE *, const char *, ...), vfprintf(FILE *, const char *, va_list),
    printf(const char *, ...), vprintf(const char *, va_list),
    sscanf(const char *, const char *, ...), fscanf(FILE *, const char *, ...), scanf(const char *, ...);
#if defined(_WIN32)
int _vsnprintf(char *, size_t, const char *, va_list), _vscprintf(const char *, va_list),
    _fileno(FILE *), _pclose(FILE *);
FILE *_fdopen(int, const char *), *_popen(const char *, const char *);
static inline int vsnprintf(char *b, size_t sz, const char *f, va_list ap) {
  int n; va_list a2; va_copy(a2, ap);
  if (b && sz) { n = _vsnprintf(b, sz, f, ap); if (n >= 0 && (size_t)n < sz) { va_end(a2); return n; } b[sz - 1] = '\0'; }
  n = _vscprintf(f, a2); va_end(a2); return n;
}
static inline int snprintf(char *b, size_t sz, const char *f, ...) {
  int n; va_list ap; va_start(ap, f); n = vsnprintf(b, sz, f, ap); va_end(ap); return n;
}
static inline int fileno(FILE *f) { return _fileno(f); }
static inline FILE *fdopen(int fd, const char *m) { return _fdopen(fd, m); }
static inline FILE *popen(const char *c, const char *m) { return _popen(c, m); }
static inline int pclose(FILE *f) { return _pclose(f); }
static inline int fseeko(FILE *f, off_t o, int w) {
  fpos_t p;
  if (w == SEEK_SET) { p = (fpos_t)o; return fsetpos(f, &p); }
  if (w == SEEK_CUR) { if (fgetpos(f, &p) != 0) return -1; p += (fpos_t)o; return fsetpos(f, &p); }
  if (w == SEEK_END) { if (fseek(f, 0L, SEEK_END) != 0 || fgetpos(f, &p) != 0) return -1; p += (fpos_t)o; return fsetpos(f, &p); }
  return -1;
}
static inline off_t ftello(FILE *f) { fpos_t p = 0; return fgetpos(f, &p) == 0 ? (off_t)p : (off_t)-1; }
#else
int vsnprintf(char *, size_t, const char *, va_list), snprintf(char *, size_t, const char *, ...),
    fileno(FILE *), pclose(FILE *), fseeko(FILE *, off_t, int);
FILE *fdopen(int, const char *), *popen(const char *, const char *);
off_t ftello(FILE *);
#endif
#endif
