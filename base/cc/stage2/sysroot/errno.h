#ifndef _S2_ERRNO_H
#define _S2_ERRNO_H
#if defined(_WIN32)
extern int *_errno(void);
#define errno (*_errno())
#elif defined(__APPLE__)
extern int *__error(void);
#define errno (*__error())
#elif defined(__S1_STATIC__)
extern int *__s1_errno_loc(void);
#define errno (*__s1_errno_loc())
#else
extern int *__errno_location(void);
#define errno (*__errno_location())
#endif
#define EPERM 1
#define ENOENT 2
#define ESRCH 3
#define EINTR 4
#define EIO 5
#define ENXIO 6
#define E2BIG 7
#define ENOEXEC 8
#define EBADF 9
#define ECHILD 10
#define ENOMEM 12
#define EACCES 13
#define EFAULT 14
#define EBUSY 16
#define EEXIST 17
#define EXDEV 18
#define ENODEV 19
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENFILE 23
#define EMFILE 24
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define EMLINK 31
#define EPIPE 32
#define EDOM 33
#define ERANGE 34
#if defined(__APPLE__)
#define EAGAIN 35
#define EWOULDBLOCK EAGAIN
#define EINPROGRESS 36
#define EALREADY 37
#define ECONNABORTED 53
#define ECONNRESET 54
#define ENOTCONN 57
#define ETIMEDOUT 60
#define ECONNREFUSED 61
#define ELOOP 62
#define ENAMETOOLONG 63
#define ENOTEMPTY 66
#define ENOSYS 78
#define EPROTO 100
#elif defined(_WIN32)
#define EAGAIN 11
#define ENAMETOOLONG 38
#define ENOSYS 40
#define ENOTEMPTY 41
#define ECONNABORTED 106
#define ECONNREFUSED 107
#define ECONNRESET 108
#define EINPROGRESS 112
#define ELOOP 114
#define ENOTCONN 126
#define EPROTO 134
#define ETIMEDOUT 138
#define EWOULDBLOCK 140
#else
#define EAGAIN 11
#define EWOULDBLOCK EAGAIN
#define ENAMETOOLONG 36
#define ENOSYS 38
#define ENOTEMPTY 39
#define ELOOP 40
#define EPROTO 71
#define ECONNABORTED 103
#define ECONNRESET 104
#define ENOTCONN 107
#define ETIMEDOUT 110
#define ECONNREFUSED 111
#define EINPROGRESS 115
#endif
#endif
