#ifndef _S2_SETJMP_H
#define _S2_SETJMP_H
#if defined(__wasm__) || defined(__shivm__)
#error "setjmp/longjmp is not supported on wasm32/shivm"
#elif defined(__S1_STATIC__)
typedef long jmp_buf[8];
int _s1_setjmp(long *);
void _s1_longjmp(long *, int);
#define setjmp(e) _s1_setjmp(e)
#define _setjmp(e) _s1_setjmp(e)
void longjmp(jmp_buf, int);
#define _longjmp(e, v) _s1_longjmp(e, v)
#elif defined(_WIN32)
typedef long long jmp_buf[32];
int _setjmp(jmp_buf, void *);
#define setjmp(e) _setjmp((e), (void *)0)
void longjmp(jmp_buf, int);
#else
#if defined(__APPLE__)
typedef int jmp_buf[48];
#elif defined(__linux__) && defined(__aarch64__)
typedef long jmp_buf[40];
#else
typedef long jmp_buf[32];
int _s1_setjmp(long *);
void _s1_longjmp(long *, int);
#endif
int setjmp(jmp_buf);
int _setjmp(jmp_buf);
void longjmp(jmp_buf, int);
void _longjmp(jmp_buf, int);
#endif
#endif
