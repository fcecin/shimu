#ifndef _S2_STDARG_H
#define _S2_STDARG_H
#if (defined(__GNUC__) || defined(__clang__)) && !defined(__SHIMU_STAGE2__)
typedef __builtin_va_list va_list;
#elif defined(__linux__) && defined(__x86_64__)
typedef struct {
  unsigned int gp_offset, fp_offset;
  void *overflow_arg_area, *reg_save_area;
} __s2_va_elem;
typedef __s2_va_elem va_list[1];
#elif defined(__linux__) && defined(__aarch64__)
typedef struct {
  void *__stack, *__gr_top, *__vr_top;
  int __gr_offs, __vr_offs;
} __s2_va_elem;
typedef __s2_va_elem va_list[1];
#else
typedef char *va_list;
#endif
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_copy(d, s) __builtin_va_copy(d, s)
#define va_arg(ap, T) __builtin_va_arg(ap, T)
#define va_end(ap) __builtin_va_end(ap)
#endif
