#ifndef _S2_FCNTL_H
#define _S2_FCNTL_H
#include <sys/types.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_ACCMODE 3
#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#if defined(__APPLE__)
#define O_NONBLOCK 0x0004
#define O_APPEND 0x0008
#define O_NOFOLLOW 0x0100
#define O_CREAT 0x0200
#define O_TRUNC 0x0400
#define O_EXCL 0x0800
#define O_DIRECTORY 0x100000
#define O_CLOEXEC 0x1000000
#define O_BINARY 0
#define F_DUPFD_CLOEXEC 67
#define AT_FDCWD (-2)
#define AT_SYMLINK_NOFOLLOW 0x0020
#else
#define F_DUPFD_CLOEXEC 1030
#define AT_FDCWD (-100)
#define AT_SYMLINK_NOFOLLOW 0x0100
#if defined(_WIN32)
#define O_APPEND 0x0008
#define O_CLOEXEC 0x0080
#define O_CREAT 0x0100
#define O_TRUNC 0x0200
#define O_EXCL 0x0400
#define O_BINARY 0x8000
#define O_NONBLOCK 0
#define O_DIRECTORY 0
#define O_NOFOLLOW 0
#else
#define O_CREAT 0100
#define O_EXCL 0200
#define O_TRUNC 01000
#define O_APPEND 02000
#define O_NONBLOCK 04000
#if defined(__aarch64__)
#define O_DIRECTORY 040000
#define O_NOFOLLOW 0100000
#else
#define O_DIRECTORY 0200000
#define O_NOFOLLOW 0400000
#endif
#define O_CLOEXEC 02000000
#define O_BINARY 0
#endif
#endif
#if defined(_WIN32)
#include <stdarg.h>
int _open(const char *, int, ...);
static inline int open(const char *p, int fl, ...) {
  if (fl & O_CREAT) { int m; va_list ap; va_start(ap, fl); m = va_arg(ap, int); va_end(ap); return _open(p, fl | O_BINARY, m & 0600); }
  return _open(p, fl | O_BINARY);
}
static inline int fcntl(int fd, int cmd, ...) { (void)fd; (void)cmd; return 0; }
#else
int open(const char *, int, ...), openat(int, const char *, int, ...), fcntl(int, int, ...);
#endif
#endif
