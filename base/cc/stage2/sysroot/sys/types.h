#ifndef _S2_SYS_TYPES_H
#define _S2_SYS_TYPES_H
#include <stddef.h>
typedef int pid_t, clockid_t;
typedef unsigned int uid_t, gid_t, id_t, useconds_t;
#if defined(__wasm__) || defined(__shivm__)
typedef int ssize_t;
typedef long long off_t, blkcnt_t, time_t, clock_t, suseconds_t;
typedef unsigned long long dev_t, ino_t, nlink_t;
typedef unsigned int mode_t;
typedef int blksize_t;
#elif defined(_WIN32)
typedef long long ssize_t, off_t, blkcnt_t, time_t;
typedef unsigned long long ino_t;
typedef unsigned int mode_t, dev_t, nlink_t;
typedef long blksize_t, suseconds_t;
typedef int clock_t;
#elif defined(__APPLE__)
typedef long ssize_t, off_t, blkcnt_t, time_t, clock_t;
typedef unsigned long ino_t;
typedef unsigned short mode_t, nlink_t;
typedef int dev_t, blksize_t, suseconds_t;
#elif defined(__linux__) && defined(__aarch64__)
typedef long ssize_t, off_t, blkcnt_t, time_t, clock_t, suseconds_t;
typedef unsigned long dev_t, ino_t;
typedef unsigned int mode_t, nlink_t;
typedef int blksize_t;
#else
typedef long ssize_t, off_t, blksize_t, blkcnt_t, time_t, clock_t, suseconds_t;
typedef unsigned long dev_t, ino_t, nlink_t;
typedef unsigned int mode_t;
#endif
#endif
