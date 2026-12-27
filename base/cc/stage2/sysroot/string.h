#ifndef _S2_STRING_H
#define _S2_STRING_H
#include <stddef.h>
void *memcpy(void *, const void *, size_t), *memmove(void *, const void *, size_t),
     *memset(void *, int, size_t), *memchr(const void *, int, size_t);
size_t strlen(const char *), strnlen(const char *, size_t), strspn(const char *, const char *), strcspn(const char *, const char *);
int memcmp(const void *, const void *, size_t), strcmp(const char *, const char *), strncmp(const char *, const char *, size_t);
char *strcpy(char *, const char *), *strncpy(char *, const char *, size_t),
     *strcat(char *, const char *), *strncat(char *, const char *, size_t),
     *strchr(const char *, int), *strrchr(const char *, int), *strpbrk(const char *, const char *),
     *strstr(const char *, const char *), *strtok(char *, const char *), *strerror(int);
#if defined(_WIN32)
char *_strdup(const char *);
int _stricmp(const char *, const char *), _strnicmp(const char *, const char *, size_t);
static inline char *strdup(const char *s) { return _strdup(s); }
static inline int strcasecmp(const char *a, const char *b) { return _stricmp(a, b); }
static inline int strncasecmp(const char *a, const char *b, size_t n) { return _strnicmp(a, b, n); }
#else
char *strdup(const char *), *strndup(const char *, size_t);
int strcasecmp(const char *, const char *), strncasecmp(const char *, const char *, size_t);
#endif
#endif
