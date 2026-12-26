#ifndef _S2_STDLIB_H
#define _S2_STDLIB_H
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 2147483647
void *malloc(size_t), *calloc(size_t, size_t), *realloc(void *, size_t), free(void *), abort(void),
     exit(int), _Exit(int), srand(unsigned int),
     qsort(void *, size_t, size_t, int (*)(const void *, const void *)),
     *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
int atoi(const char *), abs(int), rand(void), system(const char *);
#if defined(__linux__) && defined(__SHIMU_STAGE2__) && !defined(__S1_STATIC__)
extern int __cxa_atexit(void (*)(void *), void *, void *);
static inline int atexit(void (*fn)(void)) { return __cxa_atexit((void (*)(void *))fn, (void *)0, (void *)0); }
#else
int atexit(void (*)(void));
#endif
long atol(const char *), strtol(const char *, char **, int), labs(long);
unsigned long strtoul(const char *, char **, int);
long long atoll(const char *), llabs(long long);
double atof(const char *), strtod(const char *, char **);
float strtof(const char *, char **);
long double strtold(const char *, char **);
char *getenv(const char *);
#if defined(_WIN32)
long long _strtoi64(const char *, char **, int);
unsigned long long _strtoui64(const char *, char **, int);
int _putenv(const char *), _open(const char *, int, ...), _mkdir(const char *), _getpid(void);
char *_fullpath(char *, const char *, size_t);
static inline long long strtoll(const char *s, char **e, int b) { return _strtoi64(s, e, b); }
static inline unsigned long long strtoull(const char *s, char **e, int b) { return _strtoui64(s, e, b); }
static inline int setenv(const char *k, const char *v, int ov) {
  size_t kl = 0, vl = 0, i; char *b; int r;
  if (!k || !*k) return -1;
  if (!ov && getenv(k)) return 0;
  while (k[kl]) kl++;
  if (v) while (v[vl]) vl++;
  b = (char *)malloc(kl + vl + 2);
  if (!b) return -1;
  for (i = 0; i < kl; i++) b[i] = k[i];
  b[kl] = '=';
  for (i = 0; i < vl; i++) b[kl + 1 + i] = v[i];
  b[kl + 1 + vl] = '\0';
  r = _putenv(b); free(b); return r;
}
static inline int unsetenv(const char *k) { return setenv(k, "", 1); }
static inline char *realpath(const char *p, char *r) { return p ? _fullpath(r, p, r ? 4096 : 0) : NULL; }
static inline int __s2_wt(char *t, int dir) {
  static unsigned int seq = 0;
  size_t n = 0; int tr;
  if (!t) return -1;
  while (t[n]) n++;
  if (n < 6) return -1;
  for (tr = 0; tr < 64; tr++) {
    unsigned int v = (unsigned int)_getpid() * 2654435761U + (++seq) * 40503U; int i;
    for (i = 0; i < 6; i++) { unsigned int d = (v >> (i * 5)) & 31U; t[n - 6 + (size_t)i] = (char)(d < 10 ? ('0' + d) : ('a' + d - 10)); }
    if (dir) { if (_mkdir(t) == 0) return 0; }
    else { int fd = _open(t, 0x8502, 0600); if (fd >= 0) return fd; }
  }
  return -1;
}
static inline int mkstemp(char *t) { return __s2_wt(t, 0); }
static inline char *mkdtemp(char *t) { return __s2_wt(t, 1) == 0 ? t : NULL; }
#else
long long strtoll(const char *, char **, int);
unsigned long long strtoull(const char *, char **, int);
int setenv(const char *, const char *, int), unsetenv(const char *), putenv(char *), mkstemp(char *);
char *realpath(const char *, char *), *mkdtemp(char *);
#if defined(__linux__) && defined(__SHIMU_STAGE2__) && !defined(__S1_STATIC__)
static inline char *__s2_realpath(const char *p, char *out) {
  char *b = out ? out : (char *)malloc(4096);
  char *r;
  if (!b) return NULL;
  r = realpath(p, b);
  if (!r && !out) free(b);
  return r;
}
#define realpath(p, out) __s2_realpath((p), (out))
#endif
#endif
#endif
