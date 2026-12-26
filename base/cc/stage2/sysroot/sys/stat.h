#ifndef _S2_SYS_STAT_H
#define _S2_SYS_STAT_H
#include <sys/types.h>
#include <time.h>
#define S_IFMT 0170000
#define S_IFIFO 0010000
#define S_IFCHR 0020000
#define S_IFDIR 0040000
#define S_IFBLK 0060000
#define S_IFREG 0100000
#define S_IFLNK 0120000
#define S_IFSOCK 0140000
#define S_ISFIFO(m) (((m) & S_IFMT) == S_IFIFO)
#define S_ISCHR(m) (((m) & S_IFMT) == S_IFCHR)
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISBLK(m) (((m) & S_IFMT) == S_IFBLK)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#define S_ISSOCK(m) (((m) & S_IFMT) == S_IFSOCK)
#define S_IRWXU 0700
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRWXG 0070
#define S_IRGRP 0040
#define S_IWGRP 0020
#define S_IXGRP 0010
#define S_IRWXO 0007
#define S_IROTH 0004
#define S_IWOTH 0002
#define S_IXOTH 0001
#if defined(__APPLE__)
#define UTIME_NOW (-1)
#define UTIME_OMIT (-2)
struct stat {
  int st_dev; unsigned short st_mode, st_nlink; unsigned long st_ino;
  unsigned int st_uid, st_gid; int st_rdev, __pad0;
  struct timespec st_atimespec, st_mtimespec, st_ctimespec, st_birthtimespec;
  long st_size, st_blocks; int st_blksize; unsigned int st_flags, st_gen;
  int st_lspare; long st_qspare[2];
};
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec
#else
#define UTIME_NOW 0x3fffffffL
#define UTIME_OMIT 0x3ffffffeL
#if defined(__linux__) && defined(__aarch64__)
struct stat {
  dev_t st_dev; ino_t st_ino; mode_t st_mode; nlink_t st_nlink;
  uid_t st_uid; gid_t st_gid; dev_t st_rdev; unsigned long __pad1;
  off_t st_size; blksize_t st_blksize; int __pad2; blkcnt_t st_blocks;
  struct timespec st_atim, st_mtim, st_ctim; int __unused[2];
};
#elif defined(_WIN32)
struct stat {
  dev_t st_dev; ino_t st_ino; nlink_t st_nlink; mode_t st_mode;
  uid_t st_uid; gid_t st_gid; dev_t st_rdev; off_t st_size;
  blksize_t st_blksize; blkcnt_t st_blocks; struct timespec st_atim, st_mtim, st_ctim;
};
struct __s2_win_stat64 {
  unsigned int st_dev; unsigned short st_ino, st_mode; short st_nlink, st_uid, st_gid;
  unsigned int st_rdev; long long st_size, st_atime_s, st_mtime_s, st_ctime_s;
};
int _stat64(const char *, struct __s2_win_stat64 *), _fstat64(int, struct __s2_win_stat64 *),
    _mkdir(const char *), _chmod(const char *, int);
static inline void __s2_ws(const struct __s2_win_stat64 *w, struct stat *s) {
  s->st_dev = w->st_dev; s->st_ino = w->st_ino; s->st_nlink = (nlink_t)w->st_nlink;
  s->st_mode = w->st_mode; s->st_uid = (uid_t)w->st_uid; s->st_gid = (gid_t)w->st_gid;
  s->st_rdev = w->st_rdev; s->st_size = w->st_size; s->st_blksize = 4096;
  s->st_blocks = (w->st_size + 511LL) / 512LL;
  s->st_atim.tv_sec = w->st_atime_s; s->st_atim.tv_nsec = 0;
  s->st_mtim.tv_sec = w->st_mtime_s; s->st_mtim.tv_nsec = 0;
  s->st_ctim.tv_sec = w->st_ctime_s; s->st_ctim.tv_nsec = 0;
}
static inline int stat(const char *p, struct stat *s) { struct __s2_win_stat64 w; if (_stat64(p, &w)) return -1; if (s) __s2_ws(&w, s); return 0; }
static inline int lstat(const char *p, struct stat *s) { return stat(p, s); }
static inline int fstat(int fd, struct stat *s) { struct __s2_win_stat64 w; if (_fstat64(fd, &w)) return -1; if (s) __s2_ws(&w, s); return 0; }
static inline int mkdir(const char *p, mode_t m) { (void)m; return _mkdir(p); }
static inline int chmod(const char *p, mode_t m) { return _chmod(p, (int)(m & 0600)); }
static inline int utimensat(int d, const char *p, const struct timespec t[2], int f) { (void)d; (void)p; (void)t; (void)f; return 0; }
#else
struct stat {
  dev_t st_dev; ino_t st_ino; nlink_t st_nlink; mode_t st_mode;
  uid_t st_uid; gid_t st_gid; int __pad0; dev_t st_rdev;
  off_t st_size; blksize_t st_blksize; blkcnt_t st_blocks;
  struct timespec st_atim, st_mtim, st_ctim; long __unused[3];
};
#endif
#endif
#define st_atime st_atim.tv_sec
#define st_mtime st_mtim.tv_sec
#define st_ctime st_ctim.tv_sec
#if !defined(_WIN32)
int stat(const char *, struct stat *), fstat(int, struct stat *), lstat(const char *, struct stat *),
    chmod(const char *, mode_t), fchmod(int, mode_t), mkdir(const char *, mode_t),
    utimensat(int, const char *, const struct timespec[2], int);
mode_t umask(mode_t);
#endif
#endif
