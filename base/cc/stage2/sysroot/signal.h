#ifndef _S2_SIGNAL_H
#define _S2_SIGNAL_H
#include <sys/types.h>
typedef int sig_atomic_t;
typedef void (*sighandler_t)(int);
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
#define SIG_ERR ((void (*)(int))-1)
#define SIGHUP 1
#define SIGINT 2
#define SIGQUIT 3
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGFPE 8
#define SIGKILL 9
#define SIGSEGV 11
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15
sighandler_t signal(int, sighandler_t);
int raise(int);
#if defined(__APPLE__)
#define SIGBUS 10
#define SIGSTOP 17
#define SIGTSTP 18
#define SIGCONT 19
#define SIGCHLD 20
#define SIGUSR1 30
#define SIGUSR2 31
#define SA_RESTART 0x0002
#define SA_RESETHAND 0x0004
#define SA_NOCLDSTOP 0x0008
#define SA_NODEFER 0x0010
#define SA_SIGINFO 0x0040
typedef unsigned int sigset_t;
struct sigaction { void (*sa_handler)(int); sigset_t sa_mask; int sa_flags; };
static inline int sigemptyset(sigset_t *s) { if (s) *s = 0; return 0; }
static inline int sigfillset(sigset_t *s) { if (s) *s = ~0U; return 0; }
static inline int sigaddset(sigset_t *s, int g) { if (s && g > 0 && g < 32) *s |= (1U << (g - 1)); return 0; }
int sigaction(int, const struct sigaction *, struct sigaction *), kill(pid_t, int);
#else
#define SIGBUS 7
#define SIGUSR1 10
#define SIGUSR2 12
#define SIGCHLD 17
#define SIGCONT 18
#define SIGSTOP 19
#define SIGTSTP 20
#define SA_NOCLDSTOP 1
#define SA_SIGINFO 4
#define SA_RESTART 0x10000000
#define SA_NODEFER 0x40000000
#define SA_RESETHAND 0x80000000U
#if defined(_WIN32)
#include <errno.h>
typedef unsigned int sigset_t;
struct sigaction { void (*sa_handler)(int); sigset_t sa_mask; int sa_flags; };
static inline int sigemptyset(sigset_t *s) { if (s) *s = 0; return 0; }
static inline int sigaction(int g, const struct sigaction *a, struct sigaction *o) {
  sighandler_t p;
  if (o) { o->sa_handler = SIG_DFL; o->sa_mask = 0; o->sa_flags = 0; }
  if (!a) return 0;
  p = signal(g, a->sa_handler);
  if (o && p != SIG_ERR) o->sa_handler = p;
  return p == SIG_ERR ? -1 : 0;
}
static inline int kill(pid_t p, int g) { (void)p; (void)g; errno = ENOSYS; return -1; }
#else
typedef struct { unsigned long __val[16]; } sigset_t;
struct sigaction { void (*sa_handler)(int); sigset_t sa_mask; int sa_flags; void (*sa_restorer)(void); };
int sigemptyset(sigset_t *), sigfillset(sigset_t *), sigaddset(sigset_t *, int),
    sigdelset(sigset_t *, int), sigaction(int, const struct sigaction *, struct sigaction *), kill(pid_t, int);
#endif
#endif
#endif
