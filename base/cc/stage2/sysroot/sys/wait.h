#ifndef _S2_SYS_WAIT_H
#define _S2_SYS_WAIT_H
#include <sys/types.h>
#define WNOHANG 1
#define WUNTRACED 2
#define WIFEXITED(s) (((s) & 0x7f) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 0xff)
#define WIFSIGNALED(s) ((((s) & 0x7f) != 0) && (((s) & 0x7f) != 0x7f))
#define WTERMSIG(s) ((s) & 0x7f)
#define WIFSTOPPED(s) (((s) & 0xff) == 0x7f)
#define WSTOPSIG(s) (((s) >> 8) & 0xff)
#if defined(_WIN32)
#include <errno.h>
static inline pid_t waitpid(pid_t p, int *s, int o) { (void)p; (void)s; (void)o; errno = ENOSYS; return -1; }
#else
pid_t wait(int *);
pid_t waitpid(pid_t, int *, int);
#endif
#endif
