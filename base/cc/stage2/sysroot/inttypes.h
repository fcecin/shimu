#ifndef _S2_INTTYPES_H
#define _S2_INTTYPES_H
#include <stdint.h>
#define PRId8 "d"
#define PRIu8 "u"
#define PRIx8 "x"
#define PRId16 "d"
#define PRIu16 "u"
#define PRIx16 "x"
#define PRId32 "d"
#define PRIi32 "i"
#define PRIu32 "u"
#define PRIx32 "x"
#define PRIX32 "X"
#define SCNd32 "d"
#define SCNu32 "u"
#define SCNx32 "x"
#if defined(_WIN32) || defined(__wasm__) || defined(__shivm__)
#define _S2_P64 "ll"
#else
#define _S2_P64 "l"
#endif
#define PRId64 _S2_P64 "d"
#define PRIi64 _S2_P64 "i"
#define PRIu64 _S2_P64 "u"
#define PRIx64 _S2_P64 "x"
#define PRIX64 _S2_P64 "X"
#if defined(__wasm__) || defined(__shivm__)
#define PRIdPTR "d"
#define PRIuPTR "u"
#define PRIxPTR "x"
#else
#define PRIdPTR _S2_P64 "d"
#define PRIuPTR _S2_P64 "u"
#define PRIxPTR _S2_P64 "x"
#endif
#define PRIdMAX _S2_P64 "d"
#define PRIuMAX _S2_P64 "u"
#define PRIxMAX _S2_P64 "x"
#define SCNd64 _S2_P64 "d"
#define SCNu64 _S2_P64 "u"
#define SCNx64 _S2_P64 "x"
intmax_t strtoimax(const char *, char **, int);
uintmax_t strtoumax(const char *, char **, int);
#endif
