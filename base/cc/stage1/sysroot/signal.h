#ifndef _S1_SIGNAL_H
#define _S1_SIGNAL_H
#define SIGINT  2
#define SIGILL  4
#define SIGABRT 6
#define SIGFPE  8
#define SIGKILL 9
#define SIGSEGV 11
#define SIGPIPE 13
#define SIGTERM 15
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
typedef void (*sighandler_t)(int);
sighandler_t signal(int sig, sighandler_t h);
int raise(int sig);
#endif
