#ifndef _S1_ERRNO_H
#define _S1_ERRNO_H
extern int *__s1_errno_loc(void);
#define errno (*__s1_errno_loc())
#define EPERM   1
#define ENOENT  2
#define ESRCH   3
#define EINTR   4
#define EIO     5
#define EBADF   9
#define ECHILD 10
#define EAGAIN 11
#define ENOMEM 12
#define EACCES 13
#define EFAULT 14
#define EEXIST 17
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENOSPC 28
#define ESPIPE 29
#define EPIPE  32
#define EDOM   33
#define ERANGE 34
#define ENAMETOOLONG 36
#define ENOSYS 38
#endif
