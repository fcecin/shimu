#ifndef _S2_REGEX_H
#define _S2_REGEX_H
#include <stddef.h>
#define REG_EXTENDED 1
#define REG_ICASE 2
#define REG_NOTBOL 1
#define REG_NOTEOL 2
#define REG_STARTEND 4
#define REG_NOMATCH 1
#define REG_BADPAT 2
#if defined(__APPLE__)
#define REG_NOSUB 4
#define REG_NEWLINE 8
typedef long long regoff_t;
typedef struct { int re_magic; size_t re_nsub; const char *re_endp; void *re_g; } regex_t;
#else
#define REG_NEWLINE 4
#define REG_NOSUB 8
typedef int regoff_t;
typedef struct { unsigned long long __opaque[8]; } regex_t;
#endif
typedef struct { regoff_t rm_so, rm_eo; } regmatch_t;
#if defined(_WIN32)
static inline int regcomp(regex_t *p, const char *r, int f) { (void)p; (void)r; (void)f; return REG_BADPAT; }
static inline int regexec(const regex_t *p, const char *s, size_t n, regmatch_t m[], int f) { (void)p; (void)s; (void)n; (void)m; (void)f; return REG_NOMATCH; }
static inline size_t regerror(int e, const regex_t *p, char *b, size_t sz) {
  const char *s = "regex unavailable"; size_t i = 0; (void)e; (void)p;
  if (b && sz) { while (s[i] && i + 1 < sz) { b[i] = s[i]; i++; } b[i] = '\0'; }
  while (s[i]) i++;
  return i + 1;
}
static inline void regfree(regex_t *p) { (void)p; }
#else
int regcomp(regex_t *, const char *, int), regexec(const regex_t *, const char *, size_t, regmatch_t[], int);
size_t regerror(int, const regex_t *, char *, size_t);
void regfree(regex_t *);
#endif
#endif
