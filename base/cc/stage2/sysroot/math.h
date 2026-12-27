#ifndef _S2_MATH_H
#define _S2_MATH_H
#define HUGE_VAL (1e308 * 1e308)
#define INFINITY (1e308 * 1e308)
#define NAN (0.0 / 0.0)
#define M_E 2.71828182845904523536
#define M_LN2 0.69314718055994530942
#define M_PI 3.14159265358979323846
#define M_SQRT2 1.41421356237309504880
double fabs(double), floor(double), ceil(double), trunc(double), round(double), sqrt(double),
       pow(double, double), exp(double), log(double), log10(double), log2(double),
       sin(double), cos(double), tan(double), asin(double), acos(double), atan(double),
       atan2(double, double), sinh(double), cosh(double), tanh(double), fmod(double, double),
       ldexp(double, int), frexp(double, int *), modf(double, double *),
       hypot(double, double), copysign(double, double), fmin(double, double), fmax(double, double);
float fabsf(float), floorf(float), ceilf(float), sqrtf(float), powf(float, float), expf(float),
      logf(float), sinf(float), cosf(float), tanf(float), atan2f(float, float), fmodf(float, float);
long double ldexpl(long double, int);
int isnan(double), isinf(double);
#endif
