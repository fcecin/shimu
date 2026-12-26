#ifndef _S2_POLL_H
#define _S2_POLL_H
#define POLLIN 0x0001
#define POLLPRI 0x0002
#define POLLOUT 0x0004
#define POLLERR 0x0008
#define POLLHUP 0x0010
#define POLLNVAL 0x0020
#if defined(__APPLE__)
typedef unsigned int nfds_t;
#else
typedef unsigned long nfds_t;
#endif
struct pollfd { int fd; short events, revents; };
#if defined(_WIN32)
#include <errno.h>
static inline int poll(struct pollfd *f, nfds_t n, int t) { (void)f; (void)n; (void)t; errno = ENOSYS; return -1; }
#else
int poll(struct pollfd *, nfds_t, int);
#endif
#endif
