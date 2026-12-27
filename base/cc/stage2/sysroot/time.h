#ifndef _S2_TIME_H
#define _S2_TIME_H
#include <stddef.h>
#include <sys/types.h>
#define CLOCKS_PER_SEC 1000000L
#define CLOCK_REALTIME 0
#if defined(__APPLE__)
#define CLOCK_MONOTONIC 6
#else
#define CLOCK_MONOTONIC 1
#endif
struct timespec { time_t tv_sec; long tv_nsec; };
struct tm {
  int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
#if !defined(_WIN32)
  long tm_gmtoff; const char *tm_zone;
#endif
};
#if defined(_WIN32)
time_t _time64(time_t *), _mktime64(struct tm *);
struct tm *_localtime64(const time_t *), *_gmtime64(const time_t *);
unsigned long long GetTickCount64(void);
void Sleep(unsigned int);
static inline time_t time(time_t *t) { return _time64(t); }
static inline struct tm *localtime(const time_t *t) { return _localtime64(t); }
static inline struct tm *gmtime(const time_t *t) { return _gmtime64(t); }
static inline time_t mktime(struct tm *t) { return _mktime64(t); }
static inline int clock_gettime(clockid_t c, struct timespec *ts) {
  if (!ts) return -1;
  if (c == CLOCK_MONOTONIC) { unsigned long long m = GetTickCount64(); ts->tv_sec = (time_t)(m / 1000ULL); ts->tv_nsec = (long)((m % 1000ULL) * 1000000ULL); }
  else { ts->tv_sec = _time64((time_t *)0); ts->tv_nsec = 0; }
  return 0;
}
static inline int nanosleep(const struct timespec *rq, struct timespec *rm) {
  unsigned long long m; (void)rm; if (!rq) return -1;
  m = (unsigned long long)rq->tv_sec * 1000ULL + (unsigned long long)(rq->tv_nsec + 999999L) / 1000000ULL;
  if (!m && rq->tv_nsec > 0) m = 1ULL;
  Sleep((unsigned int)m); return 0;
}
#else
time_t time(time_t *), mktime(struct tm *);
struct tm *localtime(const time_t *), *gmtime(const time_t *), *localtime_r(const time_t *, struct tm *), *gmtime_r(const time_t *, struct tm *);
int clock_gettime(clockid_t, struct timespec *), nanosleep(const struct timespec *, struct timespec *);
#endif
clock_t clock(void);
double difftime(time_t, time_t);
size_t strftime(char *, size_t, const char *, const struct tm *);
#endif
