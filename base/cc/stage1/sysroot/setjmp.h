#ifndef _S1_SETJMP_H
#define _S1_SETJMP_H
typedef long jmp_buf[8];
int _s1_setjmp(long *env);
void _s1_longjmp(long *env, int val);
#define setjmp(env)      _s1_setjmp(env)
#define _setjmp(env)     _s1_setjmp(env)
void longjmp(jmp_buf env, int val);
#define _longjmp(env, v) _s1_longjmp(env, v)
#endif
