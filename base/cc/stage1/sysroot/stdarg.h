#ifndef _S1_STDARG_H
#define _S1_STDARG_H
/* Stage-1 passes all arguments in uniform 8-byte stack slots */
typedef long *va_list;
#define va_start(ap, last) ((ap) = ((long *)&(last)) + 1)
#define va_arg(ap, type)   (*(type *)((ap)++))
#define va_copy(dst, src)  ((dst) = (src))
#define va_end(ap)         ((void)(ap))
#endif
