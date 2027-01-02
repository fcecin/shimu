#ifndef _S2_MATH_H
#define _S2_MATH_H
#define HUGE_VAL (1e308 * 1e308)
#define INFINITY (1e308 * 1e308)
#define NAN (0.0 / 0.0)
#define M_E 2.71828182845904523536
#define M_LN2 0.69314718055994530942
#define M_PI 3.14159265358979323846
#define M_SQRT2 1.41421356237309504880
#if defined(__wasm__) || defined(__shivm__)
/* wasm32 has no libm. Five functions are one opcode each. The others are C code.
 * `H_MATH` in `s2_wasi_rt.c` has the same functions. Change both files together. */
double __wasm_fabs(double), __wasm_ceil(double), __wasm_floor(double), __wasm_trunc(double),
       __wasm_sqrt(double);
static inline double fabs(double x) { return __wasm_fabs(x); }
static inline double ceil(double x) { return __wasm_ceil(x); }
static inline double floor(double x) { return __wasm_floor(x); }
static inline double trunc(double x) { return __wasm_trunc(x); }
static inline double sqrt(double x) { return __wasm_sqrt(x); }
static inline int isnan(double x) { return x != x; }
static inline int isinf(double x) { return x == x && (x - x) != 0.0; }
static inline double fmin(double a, double b) { if (a != a) return b; if (b != b) return a; return a < b ? a : b; }
static inline double fmax(double a, double b) { if (a != a) return b; if (b != b) return a; return a > b ? a : b; }
/* Exact. `s` goes up to the largest b * 2^k in `r`, then down again. */
static inline double fmod(double a, double b) {
  double r, s; int neg;
  if (a != a || b != b || b == 0.0 || (a - a) != 0.0) return 0.0 / 0.0;
  if ((b - b) != 0.0) return a;
  neg = (a < 0.0); r = __wasm_fabs(a); b = __wasm_fabs(b);
  if (r < b) return a;
  s = b;
  while (s + s <= r) s = s + s;
  while (s >= b) { if (r >= s) r = r - s; s = s * 0.5; }
  return neg ? -r : r;
}
/* `x` minus a multiple of 2 pi, in [-pi, pi]. Two doubles hold 2 pi. The second
 * round reduces the low part, which is large for a large `x`. */
static inline double __s2_rem_2pi(double x) {
  double r; int i;
  for (i = 0; i < 2; i++) {
    r = fmod(x, 6.283185307179586);
    x = r - __wasm_floor((x - r) / 6.283185307179586 + 0.5) * 2.4492935982947064e-16;
  }
  if (x > 3.141592653589793) return (x - 6.283185307179586) - 2.4492935982947064e-16;
  if (x < -3.141592653589793) return (x + 6.283185307179586) + 2.4492935982947064e-16;
  return x;
}
/* Taylor series for |x| <= pi/4 */
static inline double __s2_sin_k(double x) {
  double q = x * x, s = 1.0; int n;
  for (n = 9; n > 0; n--) s = 1.0 - s * q / (double)(2 * n * (2 * n + 1));
  return x * s;
}
static inline double __s2_cos_k(double x) {
  double q = x * x, s = 1.0; int n;
  for (n = 9; n > 0; n--) s = 1.0 - s * q / (double)(2 * n * (2 * n - 1));
  return s;
}
static inline double sin(double x) {
  double a, r;
  if (x == 0.0) return x;
  if ((x - x) != 0.0) return 0.0 / 0.0;
  x = __s2_rem_2pi(x); a = __wasm_fabs(x);
  if (a > 2.356194490192345) r = __s2_sin_k((3.141592653589793 - a) + 1.2246467991473532e-16);
  else if (a > 0.7853981633974483) r = __s2_cos_k((a - 1.5707963267948966) - 6.123233995736766e-17);
  else r = __s2_sin_k(a);
  return x < 0.0 ? -r : r;
}
static inline double cos(double x) {
  double a;
  if ((x - x) != 0.0) return 0.0 / 0.0;
  a = __wasm_fabs(__s2_rem_2pi(x));
  if (a > 2.356194490192345) return -__s2_cos_k((3.141592653589793 - a) + 1.2246467991473532e-16);
  if (a > 0.7853981633974483) return __s2_sin_k((1.5707963267948966 - a) + 6.123233995736766e-17);
  return __s2_cos_k(a);
}
static inline double tan(double x) { return sin(x) / cos(x); }
static inline double atan(double x) {
  double q, t, s; int n, inv = 0, neg = 0;
  if (x != x || __wasm_fabs(x) < 1.0e-8) return x;
  if (x < 0.0) { neg = 1; x = -x; }
  if (x > 1.0) { inv = 1; x = 1.0 / x; }
  x = x / (1.0 + __wasm_sqrt(1.0 + x * x));
  q = x * x; t = x; s = x;
  for (n = 1; n <= 22; n++) { t = -t * q; s += t / (double)(2 * n + 1); }
  s = s + s;
  if (inv) s = (1.5707963267948966 - s) + 6.123233995736766e-17;
  return neg ? -s : s;
}
static inline double atan2(double y, double x) {
  union { double d; unsigned long long u; } by, bx; int ny, nx; double r;
  if (y != y || x != x) return 0.0 / 0.0;
  by.d = y; bx.d = x; ny = (int)(by.u >> 63); nx = (int)(bx.u >> 63);
  y = __wasm_fabs(y); x = __wasm_fabs(x);
  if (y == 0.0) r = nx ? 3.141592653589793 : 0.0;
  else if (x == 0.0) r = 1.5707963267948966;
  else if ((y - y) != 0.0 && (x - x) != 0.0) r = nx ? 2.356194490192345 : 0.7853981633974483;
  else {
    r = atan(y / x);
    if (nx) r = (3.141592653589793 - r) + 1.2246467991473532e-16;
  }
  return ny ? -r : r;
}
static inline float fabsf(float x) { return (float)__wasm_fabs((double)x); }
static inline float floorf(float x) { return (float)__wasm_floor((double)x); }
static inline float ceilf(float x) { return (float)__wasm_ceil((double)x); }
static inline float sqrtf(float x) { return (float)__wasm_sqrt((double)x); }
static inline float fmodf(float a, float b) { return (float)fmod((double)a, (double)b); }
static inline float sinf(float x) { return (float)sin((double)x); }
static inline float cosf(float x) { return (float)cos((double)x); }
static inline float tanf(float x) { return (float)tan((double)x); }
static inline float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }
#else
double fabs(double), floor(double), ceil(double), trunc(double), sqrt(double),
       sin(double), cos(double), tan(double), atan(double), atan2(double, double),
       fmod(double, double), fmin(double, double), fmax(double, double);
float fabsf(float), floorf(float), ceilf(float), sqrtf(float), sinf(float), cosf(float),
      tanf(float), atan2f(float, float), fmodf(float, float);
int isnan(double), isinf(double);
#endif
/* A wasm32 program that calls one of these functions must define it */
double round(double), pow(double, double), exp(double), log(double), log10(double), log2(double),
       asin(double), acos(double), sinh(double), cosh(double), tanh(double),
       ldexp(double, int), frexp(double, int *), modf(double, double *),
       hypot(double, double), copysign(double, double);
float powf(float, float), expf(float), logf(float);
long double ldexpl(long double, int);
#endif
