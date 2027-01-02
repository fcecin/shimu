#ifndef _S2_STDDEF_H
#define _S2_STDDEF_H
#ifndef NULL
#define NULL ((void *)0)
#endif
#if defined(__wasm__) || defined(__shivm__)
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef int wchar_t;
#elif defined(_WIN32)
typedef unsigned long long size_t;
typedef long long ptrdiff_t;
typedef unsigned short wchar_t;
#else
typedef unsigned long size_t;
typedef long ptrdiff_t;
typedef int wchar_t;
#endif
#define offsetof(t, m) __builtin_offsetof(t, m)
#endif
