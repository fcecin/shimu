#ifndef _S2_SYS_STATVFS_H
#define _S2_SYS_STATVFS_H
#if defined(__APPLE__)
struct statvfs {
  unsigned long f_bsize, f_frsize;
  unsigned int f_blocks, f_bfree, f_bavail, f_files, f_ffree, f_favail;
  unsigned long f_fsid, f_flag, f_namemax;
};
int statvfs(const char *, struct statvfs *);
int fstatvfs(int, struct statvfs *);
#elif defined(_WIN32)
#include <errno.h>
struct statvfs {
  unsigned long long f_bsize, f_frsize, f_blocks, f_bfree, f_bavail;
  unsigned long long f_files, f_ffree, f_favail, f_fsid, f_flag, f_namemax;
};
static inline int statvfs(const char *p, struct statvfs *b) { (void)p; (void)b; errno = ENOSYS; return -1; }
#else
struct statvfs {
  unsigned long f_bsize, f_frsize, f_blocks, f_bfree, f_bavail;
  unsigned long f_files, f_ffree, f_favail, f_fsid, f_flag, f_namemax;
  int __f_spare[6];
};
int statvfs(const char *, struct statvfs *);
int fstatvfs(int, struct statvfs *);
#endif
#endif
