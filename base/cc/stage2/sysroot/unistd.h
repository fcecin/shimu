#ifndef _S2_UNISTD_H
#define _S2_UNISTD_H
#include <stddef.h>
#include <sys/types.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
#if defined(__APPLE__)
#define _SC_OPEN_MAX 5
#define _SC_PAGESIZE 29
#define _SC_PAGE_SIZE 29
#define _SC_NPROCESSORS_ONLN 58
#else
#define _SC_OPEN_MAX 4
#define _SC_PAGESIZE 30
#define _SC_PAGE_SIZE 30
#define _SC_NPROCESSORS_ONLN 84
#endif
#if defined(_WIN32)
#include <errno.h>
extern char **_environ;
#define environ _environ
int _read(int, void *, unsigned int), _write(int, const void *, unsigned int), _close(int),
    _unlink(const char *), _rmdir(const char *), _access(const char *, int), _isatty(int),
    _chdir(const char *), _dup(int), _dup2(int, int), _pipe(int *, unsigned int, int),
    _getpid(void), _chsize_s(int, long long);
long long _lseeki64(int, long long, int);
char *_getcwd(char *, int);
void _exit(int), Sleep(unsigned int);
static inline ssize_t read(int f, void *b, size_t n) { return (ssize_t)_read(f, b, (unsigned int)n); }
static inline ssize_t write(int f, const void *b, size_t n) { return (ssize_t)_write(f, b, (unsigned int)n); }
static inline off_t lseek(int f, off_t o, int w) { return (off_t)_lseeki64(f, (long long)o, w); }
static inline char *getcwd(char *b, size_t n) { return _getcwd(b, (int)n); }
static inline int close(int f) { return _close(f); }
static inline int unlink(const char *p) { return _unlink(p); }
static inline int rmdir(const char *p) { return _rmdir(p); }
static inline int access(const char *p, int m) { return _access(p, m & 6); }
static inline int isatty(int f) { return _isatty(f); }
static inline int chdir(const char *p) { return _chdir(p); }
static inline int dup(int f) { return _dup(f); }
static inline int dup2(int a, int b) { return _dup2(a, b); }
static inline int pipe(int f[2]) { return _pipe(f, 4096U, 0x8000); }
static inline int ftruncate(int f, off_t l) { return _chsize_s(f, (long long)l) == 0 ? 0 : -1; }
static inline int fsync(int f) { (void)f; return 0; }
static inline int fchmod(int f, mode_t m) { (void)f; (void)m; return 0; }
static inline int setpgid(pid_t p, pid_t g) { (void)p; (void)g; return 0; }
static inline pid_t getpid(void) { return (pid_t)_getpid(); }
static inline pid_t getppid(void) { return 0; }
static inline uid_t getuid(void) { return 0; }
static inline uid_t geteuid(void) { return 0; }
static inline gid_t getgid(void) { return 0; }
static inline gid_t getegid(void) { return 0; }
static inline pid_t fork(void) { errno = ENOSYS; return -1; }
static inline int execvp(const char *f, char *const a[]) { (void)f; (void)a; errno = ENOSYS; return -1; }
static inline int execve(const char *p, char *const a[], char *const e[]) { (void)p; (void)a; (void)e; errno = ENOSYS; return -1; }
static inline int execlp(const char *f, const char *a, ...) { (void)f; (void)a; errno = ENOSYS; return -1; }
static inline int symlink(const char *t, const char *l) { (void)t; (void)l; errno = ENOSYS; return -1; }
static inline ssize_t readlink(const char *p, char *b, size_t n) { (void)p; (void)b; (void)n; errno = ENOSYS; return -1; }
static inline unsigned int sleep(unsigned int s) { Sleep(s * 1000U); return 0; }
static inline int usleep(useconds_t u) { Sleep((u + 999U) / 1000U); return 0; }
static inline int gethostname(char *b, size_t n) {
  const char *h = "windows"; size_t i = 0;
  if (!b || !n) return -1;
  while (h[i] && i + 1 < n) { b[i] = h[i]; i++; }
  b[i] = '\0'; return 0;
}
static inline long sysconf(int n) { return n == _SC_PAGESIZE ? 4096 : n == _SC_OPEN_MAX ? 512 : n == _SC_NPROCESSORS_ONLN ? 1 : -1; }
#else
extern char **environ;
ssize_t read(int, void *, size_t), write(int, const void *, size_t), readlink(const char *, char *, size_t);
off_t lseek(int, off_t, int);
char *getcwd(char *, size_t);
pid_t fork(void), getpid(void), getppid(void);
uid_t getuid(void), geteuid(void);
gid_t getgid(void), getegid(void);
int close(int), unlink(const char *), rmdir(const char *), access(const char *, int), isatty(int),
    chdir(const char *), dup(int), dup2(int, int), pipe(int[2]), setpgid(pid_t, pid_t),
    execvp(const char *, char *const[]), execve(const char *, char *const[], char *const[]),
    execlp(const char *, const char *, ...), ftruncate(int, off_t), fsync(int),
    symlink(const char *, const char *), gethostname(char *, size_t), usleep(useconds_t);
void _exit(int);
long sysconf(int);
unsigned int sleep(unsigned int);
#endif
#endif
