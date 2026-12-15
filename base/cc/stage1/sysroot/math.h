#ifndef _S1_MATH_H
#define _S1_MATH_H
#define HUGE_VAL  (1e308 * 1e308)
#define INFINITY  (1e308 * 1e308)
#define NAN       (0.0 / 0.0)
double ldexp(double x, int exp);
long double ldexpl(long double x, int exp);
double fabs(double x);
double floor(double x);
double ceil(double x);
double sqrt(double x);
int isnan(double x);
int isinf(double x);
#endif
