#ifndef _S2_SYS_TIME_H
#define _S2_SYS_TIME_H
#include <time.h>
struct timeval { time_t tv_sec; suseconds_t tv_usec; };
struct timezone { int tz_minuteswest, tz_dsttime; };
#if defined(_WIN32)
static inline int gettimeofday(struct timeval *tv, struct timezone *tz) {
  (void)tz;
  if (tv) { tv->tv_sec = _time64((time_t *)0); tv->tv_usec = 0; }
  return 0;
}
#else
int gettimeofday(struct timeval *, struct timezone *);
#endif
#endif
