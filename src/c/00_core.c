/* @doc-c-module C99 Core Runtime, Heap & Parser | Native C99 value model, tagged heap, lexical environments, S-expression lexer/parser, and string/list/map primitives. */
/* ============================================================================
 * shimu - Native C99 Self-Compiled Runtime
 * Generated & compiled by shimu via (self/compile) / (self/install).
 * Implements the exact same language, capability scanner, APIs, and
 * self-compilation capability as the portable POSIX sh runtime.
 * ============================================================================ */
#if !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#if !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE 1
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#if !defined(__wasm__) && !defined(__shivm__)
#include <pwd.h>
#include <signal.h>
#include <sys/statvfs.h>
#endif
#include <regex.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <termios.h>
#if defined(__APPLE__)
#include <dlfcn.h>
#endif
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <sys/types.h>
#if !defined(__wasm__) && !defined(__shivm__)
#include <sys/wait.h>
#endif
#include <time.h>
#include <unistd.h>

#if defined(__wasm__) || defined(__shivm__)
/* Minimal POSIX compatibility shims for wasm32-wasi reactor builds.
 * Native OS processes, signals, raw sockets, and mmap are unavailable inside
 * the browser WebAssembly sandbox and fail cleanly with ENOSYS. */
typedef int sig_atomic_t;
typedef void (*shimu_sig_fn)(int);
#ifndef SIGINT
#define SIGINT   2
#define SIGHUP   1
#define SIGKILL  9
#define SIGPIPE  13
#define SIGTERM  15
#define SIGUSR1  10
#define SIGUSR2  12
#define SIG_DFL  ((shimu_sig_fn)0)
#define SIG_IGN  ((shimu_sig_fn)1)
#define SIG_ERR  ((shimu_sig_fn)-1)
#endif
#ifndef SA_RESTART
#define SA_RESTART 0
#endif
#ifndef SA_SIGINFO
#define SA_SIGINFO 0
#endif
struct sigaction { shimu_sig_fn sa_handler; int sa_flags; int sa_mask; };
static inline int sigemptyset(int *s) { if (s) *s = 0; return 0; }
static inline int sigaction(int sig, const struct sigaction *a, struct sigaction *o) { (void)sig; (void)a; if (o) memset(o, 0, sizeof(*o)); return 0; }
static inline shimu_sig_fn signal(int sig, shimu_sig_fn fn) { (void)sig; return fn; }
static inline int raise(int sig) { (void)sig; return 0; }
#if defined(__shivm__)
extern int shimu_sv_kill(pid_t pid, int sig);
static inline int kill(pid_t pid, int sig) { return shimu_sv_kill(pid, sig); }
#else
static inline int kill(pid_t pid, int sig) { (void)pid; (void)sig; errno = ENOSYS; return -1; }
#endif
static inline pid_t fork(void) { errno = ENOSYS; return -1; }
static inline int pipe(int fds[2]) { (void)fds; errno = ENOSYS; return -1; }
static inline int dup2(int a, int b) { (void)a; (void)b; errno = ENOSYS; return -1; }
static inline int execvp(const char *f, char *const argv[]) { (void)f; (void)argv; errno = ENOSYS; return -1; }
static inline pid_t waitpid(pid_t p, int *st, int opt) { (void)p; (void)st; (void)opt; errno = ENOSYS; return -1; }
#ifndef WIFEXITED
#define WIFEXITED(s)   (((s) & 0x7f) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 0xff)
#define WIFSIGNALED(s) (((s) & 0x7f) != 0)
#define WTERMSIG(s)    ((s) & 0x7f)
#endif
#ifndef WNOHANG
#define WNOHANG 1
#endif
static inline FILE *popen(const char *c, const char *m) { (void)c; (void)m; errno = ENOSYS; return NULL; }
static inline int pclose(FILE *f) { (void)f; return -1; }
#if !defined(__shivm__)
static inline uid_t geteuid(void) { return 0; }
static inline uid_t getuid(void) { return 0; }
#else
uid_t geteuid(void);
uid_t getuid(void);
#endif
#ifndef F_DUPFD
#define F_DUPFD 0
#endif
struct passwd { char *pw_name; char *pw_dir; };
static inline struct passwd *getpwuid(uid_t u) { (void)u; return NULL; }
struct statvfs { unsigned long f_bsize; unsigned long f_frsize; unsigned long f_blocks; unsigned long f_bfree; unsigned long f_bavail; };
#if !defined(__shivm__)
static inline int statvfs(const char *p, struct statvfs *s) { (void)p; if (s) memset(s, 0, sizeof(*s)); errno = ENOSYS; return -1; }
#else
int statvfs(const char *p, struct statvfs *s);
#endif
#ifndef TIOCGWINSZ
#define TIOCGWINSZ 0x5413
#endif
struct winsize { unsigned short ws_row; unsigned short ws_col; unsigned short ws_xpixel; unsigned short ws_ypixel; };
static inline int ioctl(int fd, unsigned long req, ...) { (void)fd; (void)req; errno = ENOSYS; return -1; }
#ifndef PROT_READ
#define PROT_READ  1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_FAILED ((void *)-1)
#endif
static inline void *mmap(void *a, size_t l, int p, int f, int fd, off_t o) { (void)a; (void)l; (void)p; (void)f; (void)fd; (void)o; errno = ENOSYS; return MAP_FAILED; }
static inline int munmap(void *a, size_t l) { (void)a; (void)l; return 0; }
#ifndef AF_UNIX
#define AF_UNIX          1
#define AF_INET          2
#define AF_INET6         10
#define AF_UNSPEC        0
#define SOCK_STREAM      1
#define SOL_SOCKET       1
#define SO_REUSEADDR     2
#define SO_ERROR         4
#define MSG_DONTWAIT     0x40
#define SHUT_WR          1
#define AI_PASSIVE       1
#define INET6_ADDRSTRLEN 46
#endif
typedef uint32_t socklen_t;
struct sockaddr { unsigned short sa_family; char sa_data[14]; };
struct sockaddr_storage { unsigned short ss_family; char __ss_pad[126]; };
struct sockaddr_un { unsigned short sun_family; char sun_path[108]; };
struct sockaddr_in { unsigned short sin_family; unsigned short sin_port; struct { uint32_t s_addr; } sin_addr; char sin_zero[8]; };
struct sockaddr_in6 { unsigned short sin6_family; unsigned short sin6_port; uint32_t sin6_flowinfo; unsigned char sin6_addr[16]; uint32_t sin6_scope_id; };
struct addrinfo { int ai_flags; int ai_family; int ai_socktype; int ai_protocol; socklen_t ai_addrlen; struct sockaddr *ai_addr; char *ai_canonname; struct addrinfo *ai_next; };
static inline int socket(int d, int t, int p) { (void)d; (void)t; (void)p; errno = ENOSYS; return -1; }
static inline int bind(int fd, const struct sockaddr *a, socklen_t l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int listen(int fd, int b) { (void)fd; (void)b; errno = ENOSYS; return -1; }
static inline int connect(int fd, const struct sockaddr *a, socklen_t l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int accept(int fd, struct sockaddr *a, socklen_t *l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int setsockopt(int fd, int lv, int op, const void *v, socklen_t l) { (void)fd; (void)lv; (void)op; (void)v; (void)l; errno = ENOSYS; return -1; }
static inline int getsockopt(int fd, int lv, int op, void *v, socklen_t *l) { (void)fd; (void)lv; (void)op; (void)v; (void)l; errno = ENOSYS; return -1; }
static inline int getsockname(int fd, struct sockaddr *a, socklen_t *l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline ssize_t send(int fd, const void *b, size_t l, int f) { (void)fd; (void)b; (void)l; (void)f; errno = ENOSYS; return -1; }
static inline ssize_t recv(int fd, void *b, size_t l, int f) { (void)fd; (void)b; (void)l; (void)f; errno = ENOSYS; return -1; }
static inline int shutdown(int fd, int how) { (void)fd; (void)how; errno = ENOSYS; return -1; }
static inline int setpgid(pid_t p, pid_t g) { (void)p; (void)g; return 0; }
static inline int getaddrinfo(const char *n, const char *s, const struct addrinfo *h, struct addrinfo **r) { (void)n; (void)s; (void)h; if (r) *r = NULL; return -1; }
static inline void freeaddrinfo(struct addrinfo *r) { (void)r; }
static inline const char *gai_strerror(int e) { (void)e; return "wasm: net unavailable"; }
static inline const char *inet_ntop(int af, const void *src, char *dst, socklen_t sz) { (void)af; (void)src; if (dst && sz) dst[0] = '\0'; return NULL; }
static inline int inet_pton(int af, const char *src, void *dst) { (void)af; (void)src; (void)dst; return 0; }
static inline uint16_t htons(uint16_t x) { return (uint16_t)((x << 8) | (x >> 8)); }
static inline uint16_t ntohs(uint16_t x) { return htons(x); }
static inline uint32_t htonl(uint32_t x) { return __builtin_bswap32(x); }
static inline uint32_t ntohl(uint32_t x) { return __builtin_bswap32(x); }
typedef unsigned int tcflag_t;
struct termios { tcflag_t c_iflag, c_oflag, c_cflag, c_lflag; unsigned char c_cc[32]; };
#ifndef TCSANOW
#define TCSANOW 0
#define VMIN    6
#define VTIME   5
#define IGNBRK  0x01
#define BRKINT  0x02
#define PARMRK  0x08
#define ISTRIP  0x20
#define INLCR   0x40
#define IGNCR   0x80
#define ICRNL   0x100
#define IXON    0x400
#define ECHO    0x08
#define ECHONL  0x40
#define ICANON  0x02
#define ISIG    0x01
#define IEXTEN  0x8000
#define CSIZE   0x30
#define PARENB  0x100
#define CS8     0x30
#endif
static inline int tcgetattr(int fd, struct termios *t) { (void)fd; if (t) memset(t, 0, sizeof(*t)); errno = ENOTTY; return -1; }
static inline int tcsetattr(int fd, int a, const struct termios *t) { (void)fd; (void)a; (void)t; errno = ENOTTY; return -1; }
#if defined(__shivm__)
pid_t shimu_sv_getpid(void);
int shimu_sv_gethostname(char *b, size_t n);
#define getpid() shimu_sv_getpid()
#define gethostname shimu_sv_gethostname
#else
#define getpid() ((pid_t)1)
static inline int shimu_wasm_gethostname(char *b, size_t n) {
  const char *h = "wasm32";
  if (b && n > 0) { size_t l = strlen(h); if (l >= n) l = n - 1; memcpy(b, h, l); b[l] = '\0'; }
  return 0;
}
#define gethostname shimu_wasm_gethostname
#endif
#define tmpfile() ((FILE *)NULL)

#if defined(__wasm__)
/* The files are in the memory of the host (`src/web/03_wasm_host.js`), and the C library gets them with WASI calls.
 * WASI has no permissions, thus the host gives them in `st_dev` and takes them with `shimu.chmod`. */
__attribute__((import_module("shimu"), import_name("chmod")))
int shimu_host_chmod(int fd, const char *path, size_t len, int mode);
static inline int chmod(const char *p, mode_t m) {
  int e = shimu_host_chmod(-1, p, strlen(p), (int)m);
  if (e) { errno = e; return -1; }
  return 0;
}
static inline int fchmod(int fd, mode_t m) {
  int e = shimu_host_chmod(fd, "", 0, (int)m);
  if (e) { errno = e; return -1; }
  return 0;
}
static inline int shimu_wasm_mode(int rc, struct stat *st) {
  if (rc == 0) { st->st_mode |= (mode_t)(st->st_dev & 07777); st->st_dev = 1; }
  return rc;
}
/* The C library changes an empty path to ".". The correct result is an error. */
static inline int shimu_wasm_no_path(const char *p) { if (*p) return 0; errno = ENOENT; return 1; }
static inline int shimu_wasm_stat(const char *p, struct stat *st) { return shimu_wasm_no_path(p) ? -1 : shimu_wasm_mode(stat(p, st), st); }
static inline int shimu_wasm_lstat(const char *p, struct stat *st) { return shimu_wasm_no_path(p) ? -1 : shimu_wasm_mode(lstat(p, st), st); }
static inline int shimu_wasm_fstat(int fd, struct stat *st) { return shimu_wasm_mode(fstat(fd, st), st); }
static inline FILE *shimu_wasm_fopen(const char *p, const char *m) { return shimu_wasm_no_path(p) ? NULL : fopen(p, m); }
static inline DIR *shimu_wasm_opendir(const char *p) { return shimu_wasm_no_path(p) ? NULL : opendir(p); }
/* `open` in WASI ignores the permissions of a new file. The umask is 022. */
static inline int shimu_wasm_open(const char *p, int flags, int mode, ...) {
  struct stat st;
  if (shimu_wasm_no_path(p)) return -1;
  int is_new = (flags & O_CREAT) && stat(p, &st) != 0;
  int fd = open(p, flags, mode);
  if (fd >= 0 && is_new) (void)fchmod(fd, (mode_t)mode & ~(mode_t)022);
  return fd;
}
#define open(...)    shimu_wasm_open(__VA_ARGS__, 0)
#define stat(p, st)  shimu_wasm_stat(p, st)
#define lstat(p, st) shimu_wasm_lstat(p, st)
#define fstat(f, st) shimu_wasm_fstat(f, st)
#define fopen(p, m)  shimu_wasm_fopen(p, m)
#define opendir(p)   shimu_wasm_opendir(p)
#endif

/* `realpath` with `malloc` memory if `out` is NULL */
static char *realpath(const char *path, char *out) {
  char todo[PATH_MAX], done[PATH_MAX] = "", next[PATH_MAX], link[PATH_MAX];
  struct stat st;
  if (stat(path, &st) != 0) return NULL;
  if (strlen(path) >= sizeof(todo)) { errno = ENAMETOOLONG; return NULL; }
  strcpy(todo, path);
  if (path[0] != '/') {
    if (getcwd(done, sizeof(done)) && strcmp(done, "/") == 0) done[0] = '\0';
  }
  int links = 0;
  while (todo[0]) {
    char *sl = strchr(todo, '/');
    size_t n = sl ? (size_t)(sl - todo) : strlen(todo);
    char name[PATH_MAX];
    memcpy(name, todo, n); name[n] = '\0';
    memmove(todo, todo + n + (sl ? 1 : 0), strlen(todo + n) + (sl ? 0 : 1));
    if (n == 0 || strcmp(name, ".") == 0) continue;
    if (strcmp(name, "..") == 0) { char *up = strrchr(done, '/'); if (up) *up = '\0'; continue; }
    if (strlen(done) + n + 2 > sizeof(next)) { errno = ENAMETOOLONG; return NULL; }
    strcpy(next, done); strcat(next, "/"); strcat(next, name);
    ssize_t ll = readlink(next, link, sizeof(link) - 1);
    if (ll < 0) { strcpy(done, next); continue; }
    link[ll] = '\0';
    if (++links > 40 || (size_t)ll + strlen(todo) + 2 > sizeof(todo)) { errno = ELOOP; return NULL; }
    if (link[0] == '/') done[0] = '\0';
    strcat(link, "/"); strcat(link, todo); strcpy(todo, link);
  }
  if (!done[0]) strcpy(done, "/");
  if (!out) return strdup(done);
  return strcpy(out, done);
}

/* `mkstemp` (dir = 0) and `mkdtemp` (dir = 1). `/tmp` is not there before its first use. */
#if defined(__shivm__)
extern int __shivm_sys4(const char *p, int pn, const void *src, int n);
#endif
static int shimu_wasm_mktemp(char *t, int dir) {
  static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  size_t n = strlen(t);
  if (n < 6 || strcmp(t + n - 6, "XXXXXX") != 0) { errno = EINVAL; return -1; }
#if !defined(__shivm__)
  if (strncmp(t, "/tmp/", 5) == 0) (void)mkdir("/tmp", 0777);
#endif
  for (int turn = 0; turn < 100; turn++) {
    unsigned char r[6];
    if (getentropy(r, sizeof(r)) != 0) return -1;
    for (int i = 0; i < 6; i++) t[n - 6 + (size_t)i] = abc[r[i] % 62];
#if defined(__shivm__)
    if (dir) {
      if (mkdir(t, 0700) == 0) { (void)chmod(t, 0700); return 0; }
      if (errno != EEXIST) return -1;
    } else {
      struct stat st;
      if (lstat(t, &st) == 0) continue;
      if (__shivm_sys4(t, (int)n, "", 0) < 0) { errno = EACCES; return -1; }
      (void)chmod(t, 0600);
      int fd = open(t, O_RDWR);
      if (fd >= 0) return fd;
      return -1;
    }
#else
    int fd = dir ? mkdir(t, 0700) : open(t, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) { if (dir) (void)chmod(t, 0700); return fd; }
    if (errno != EEXIST) return -1;
#endif
  }
  return -1;
}
static inline int mkstemp(char *t) { return shimu_wasm_mktemp(t, 0); }
static inline char *mkdtemp(char *t) { return shimu_wasm_mktemp(t, 1) == 0 ? t : NULL; }
#endif

extern char **environ;

#ifdef SHIMU_HAS_EMBEDDED_SRC
#include "shimu_embedded_src.h"
#endif
#ifdef SHIMU_HAS_BUNDLED_SCRIPT
#include "shimu_bundled_script.h"
#endif

#define SHIMU_VERSION  "0.4.0"
#define SHIMU_BUILD_ID "@@SHIMU_BUILD_ID@@"
#if defined(__shivm__)
#define SHIMU_RUNTIME_NAME "shivm"
#elif defined(__wasm__)
#define SHIMU_RUNTIME_NAME "wasm"
#else
#define SHIMU_RUNTIME_NAME "c"
#endif

/* ---- String Builder ------------------------------------------------------ */
typedef unsigned char u8;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint64_t u64;
typedef long long i64;
typedef size_t uz;
typedef const char *cstr;

typedef struct {
  char *data;
  uz len;
  uz cap;
} StrBuf;

static void sb_init(StrBuf *sb) {
  sb->cap = 64;
  sb->len = 0;
  sb->data = (char *)malloc(sb->cap);
  if (!sb->data) abort();
  sb->data[0] = '\0';
}
#define SB(x) StrBuf x; sb_init(&(x))
#define FOR(i, n) for (size_t i = 0; i < (n); i++)
#define STREQ(a, b) (strcmp((a), (b)) == 0)
#define CHK_ERR()     do { if (g_err) return V_NIL; } while (0)
#define CHK_STOP()    do { if (g_err || g_ctrl) return V_NIL; } while (0)
#define RERR(...)     return rerr(__VA_ARGS__)

#define CTRL_NONE     0
#define CTRL_BREAK    1
#define CTRL_CONTINUE 2
#define CTRL_RETURN   3
#define CTRL_RECUR    4

static void *xcalloc(uz n, uz sz) { void *p = calloc(n, sz); if (!p) abort(); return p; }
static void *xrealloc(void *p, uz n) { void *r = realloc(p, n); if (!r) abort(); return r; }

static void sb_reserve(StrBuf *sb, uz extra) {
  if (sb->len + extra + 1 > sb->cap) {
    while (sb->len + extra + 1 > sb->cap) sb->cap *= 2;
    sb->data = (char *)xrealloc(sb->data, sb->cap);
  }
}

static void sb_c(StrBuf *sb, char c) {
  sb_reserve(sb, 1);
  sb->data[sb->len++] = c;
  sb->data[sb->len] = '\0';
}

static void sb_n(StrBuf *sb, cstr s, uz n) {
  if (n == 0) return;
  sb_reserve(sb, n);
  memcpy(sb->data + sb->len, s, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
}

static void sb_push_text(StrBuf *sb, cstr s, uz n) {
  if (!memchr(s, '\0', n)) { sb_n(sb, s, n); return; }
  FOR(i, n) if (s[i] != '\0') sb_c(sb, s[i]);
}

static void sb_s(StrBuf *sb, cstr s) {
  if (s) sb_n(sb, s, strlen(s));
}

static char *sb_take(StrBuf *sb) {
  return sb->data;
}

static char *xstrdup_n(cstr s, uz n) {
  char *p = (char *)malloc(n + 1);
  if (!p) abort();
  if (n) memcpy(p, s, n);
  p[n] = '\0';
  return p;
}

static char *xstrdup(cstr s) {
  return xstrdup_n(s, strlen(s));
}

/* ---- Values & Environments ----------------------------------------------- */
typedef enum {
  T_NIL, T_BOOL, T_INT, T_STR, T_SYM, T_LIST, T_MAP, T_FN, T_PRIM, T_MACRO
} ValType;

typedef struct Val Val;
typedef struct Env Env;

#define VF_IMMORTAL 1u
#define VF_MARK     2u
#define VF_AST      4u

#define SMALL_INT_MIN (-128)
#define SMALL_INT_MAX 383
#define SMALL_INT_CNT (SMALL_INT_MAX - SMALL_INT_MIN + 1)

enum {
  KW_NONE = 0,
  KW_QUOTE, KW_QUASIQUOTE, KW_UNQUOTE, KW_UNQUOTE_SPLICING,
  KW_DEFINED_P, KW_BREAK, KW_CONTINUE, KW_RETURN, KW_RECUR,
  KW_WHEN, KW_UNLESS, KW_IF_LET, KW_WHEN_LET, KW_CASE,
  KW_THREAD_FIRST, KW_THREAD_LAST,
  KW_DEF, KW_SET, KW_IF, KW_COND, KW_DO, KW_LET,
  KW_WHILE, KW_FOR, KW_LOOP, KW_AND, KW_OR,
  KW_FN, KW_DEFN, KW_DEFMACRO, KW_TRY
};

enum {
  PRIM_NONE = 0,
  PRIM_ADD, PRIM_SUB, PRIM_MUL, PRIM_DIV, PRIM_MOD, PRIM_MIN, PRIM_MAX,
  PRIM_EQ, PRIM_NEQ, PRIM_LT, PRIM_LE, PRIM_GT, PRIM_GE, PRIM_NOT,
  PRIM_TYPE, PRIM_NIL_P, PRIM_BOOL_P, PRIM_INT_P, PRIM_STR_P,
  PRIM_SYM_P, PRIM_LIST_P, PRIM_MAP_P, PRIM_FN_P,
  PRIM_TO_STR, PRIM_TO_INT,
  PRIM_STR, PRIM_STR_LEN, PRIM_STR_SLICE, PRIM_STR_JOIN,
  PRIM_LIST, PRIM_LEN, PRIM_EMPTY_P, PRIM_IDENTITY, PRIM_NTH, PRIM_FIRST, PRIM_LIST_LAST,
  PRIM_REST, PRIM_LIST_INIT, PRIM_PUSH, PRIM_CONCAT, PRIM_LIST_SET, PRIM_RANGE,
  PRIM_MAP, PRIM_GET, PRIM_ASSOC, PRIM_DISSOC, PRIM_HAS_P,
  PRIM_BIT_AND, PRIM_BIT_OR, PRIM_BIT_XOR, PRIM_BIT_NOT,
  PRIM_BIT_SHL, PRIM_BIT_SHR, PRIM_BIT_USHR
};

struct Val {
  ValType type;
  u8 flags;
  u8 kw_id;
  u8 mod_id;
  u8 prim_id;
  u32 line;
  u32 rc;
  Val *gc_next;
  union {
    int b;
    i64 i;
    struct { char *s; uz len, cap; u64 hash; } str;
    struct { Val **items; u8 *raw_bytes; uz len, cap; Val *lowered; } list;
    struct { char **keys; Val **vals; uz len, cap; uz *ht; uz hcap; } map;
    struct { Val *params; Val *body; Env *env; char *name; } fn;
  } u;
};

static Val g_small_ints[SMALL_INT_CNT];
static int g_small_ints_inited = 0;

static void init_small_ints_c(void) {
  if (g_small_ints_inited) return;
  for (int i = 0; i < SMALL_INT_CNT; i++) {
    g_small_ints[i].type = T_INT;
    g_small_ints[i].flags = VF_IMMORTAL;
    g_small_ints[i].u.i = (i64)(i + SMALL_INT_MIN);
  }
  g_small_ints_inited = 1;
}

static inline Val *list_get_c(Val *v, uz i) {
  return v->u.list.raw_bytes ? &g_small_ints[(int)v->u.list.raw_bytes[i] - SMALL_INT_MIN] : v->u.list.items[i];
}

static void gc_note_alloc(uz bytes);

static void list_materialize_c(Val *l) {
  if (!l->u.list.raw_bytes) return;
  uz n = l->u.list.len;
  uz cap = n ? n : 8;
  Val **its = (Val **)malloc(cap * sizeof(Val *));
  if (!its) abort();
  u8 *rb = l->u.list.raw_bytes;
  FOR(i, n) its[i] = &g_small_ints[(int)rb[i] - SMALL_INT_MIN];
  free(rb);
  l->u.list.raw_bytes = NULL;
  l->u.list.items = its;
  l->u.list.cap = cap;
  gc_note_alloc(cap * sizeof(Val *));
}

static inline Val *list_ensure_items_c(Val *l) {
  if (l->u.list.raw_bytes) list_materialize_c(l);
  return l;
}

#define LI(v, i) list_get_c((v), (i))
#define LL(v)    ((v)->u.list.len)
#define MK(v, i) ((v)->u.map.keys[(i)])
#define MV(v, i) ((v)->u.map.vals[(i)])
#define ML(v)    ((v)->u.map.len)
#define SS(v)    ((v)->u.str.s)
#define SL(v)    ((v)->u.str.len)

struct Env {
  Env *parent;
  Env *gc_next;
  u8 gc_mark;
  char **keys;
  Val **vals;
  u64 *khashes;
  uz len, cap;
  uz *ht;
  uz hcap;
  char *ikeys[4];
  Val *ivals[4];
  u64 ikhashes[4];
};

static Val g_nil_v       = { T_NIL,  VF_IMMORTAL, 0, 0, 0, 0, 0, NULL, { .b = 0 } };
static Val g_true_v      = { T_BOOL, VF_IMMORTAL, 0, 0, 0, 0, 0, NULL, { .b = 1 } };
static Val g_false_v     = { T_BOOL, VF_IMMORTAL, 0, 0, 0, 0, 0, NULL, { .b = 0 } };
static Val g_unhandled_v = { T_NIL,  VF_IMMORTAL, 0, 0, 0, 0, 0, NULL, { .b = 0 } };
static Val *V_NIL        = &g_nil_v;
static Val *V_TRUE       = &g_true_v;
static Val *V_FALSE      = &g_false_v;
static Val *V_UNHANDLED  = &g_unhandled_v;

static int g_err = 0;
static char *g_err_msg = NULL;
static int g_ctrl = CTRL_NONE;
static Val *g_ctrl_val = NULL;
static u32 g_ctrl_line = 0;
static cstr g_call_stack[1024];
static uz g_call_depth = 0;
static char *g_err_trace[256];
static uz g_err_trace_len = 0;
static u32 g_cur_line = 0;
static u32 g_err_line = 0;
static char *g_err_file = NULL;
static Env *g_root_env = NULL;
static Env *g_cc_expert_env = NULL;
static Val *g_args_list = NULL;
static Val *g_modules = NULL;
static Val *g_sig_handlers[5] = {NULL, NULL, NULL, NULL, NULL};
static Val *g_overwritable_last = NULL;
static Val *g_gc_vals = NULL;
static Env *g_gc_envs = NULL;
static Val *g_val_free = NULL;
static uz g_val_free_n = 0;
static Env *g_env_free = NULL;
static uz g_env_free_n = 0;

/* Global symbol interning table: canonical immortal cstr pointers + precomputed FNV-1a hashes */
typedef struct { char *s; uz len; u64 hash; } SymInternEntry;
static SymInternEntry *g_sym_tab = NULL;
static uz g_sym_len = 0, g_sym_cap = 0;

static inline u64 hash_bytes_fnv_c(cstr s, uz n) {
  u64 h = UINT64_C(14695981039346656037);
  FOR(i, n) { h ^= (u8)s[i]; h *= UINT64_C(1099511628211); }
  return h;
}

static char *intern_sym_c(cstr s, uz n, u64 *out_hash) {
  u64 h = hash_bytes_fnv_c(s, n);
  if (out_hash) *out_hash = h;
  if (g_sym_cap == 0) {
    g_sym_cap = 1024;
    g_sym_tab = (SymInternEntry *)xcalloc(g_sym_cap, sizeof(SymInternEntry));
  } else if (g_sym_len * 2 >= g_sym_cap) {
    uz nc = g_sym_cap * 2;
    SymInternEntry *nt = (SymInternEntry *)xcalloc(nc, sizeof(SymInternEntry));
    uz nmask = nc - 1;
    FOR(i, g_sym_cap) {
      if (g_sym_tab[i].s) {
        uz sl = (uz)g_sym_tab[i].hash & nmask;
        while (nt[sl].s) sl = (sl + 1) & nmask;
        nt[sl] = g_sym_tab[i];
      }
    }
    free(g_sym_tab);
    g_sym_tab = nt;
    g_sym_cap = nc;
  }
  uz mask = g_sym_cap - 1;
  uz slot = (uz)h & mask;
  while (g_sym_tab[slot].s) {
    if (g_sym_tab[slot].hash == h && g_sym_tab[slot].len == n && memcmp(g_sym_tab[slot].s, s, n) == 0) {
      return g_sym_tab[slot].s;
    }
    slot = (slot + 1) & mask;
  }
  char *copy = xstrdup_n(s, n);
  g_sym_tab[slot].s = copy;
  g_sym_tab[slot].len = n;
  g_sym_tab[slot].hash = h;
  g_sym_len++;
  return copy;
}
static uz g_gc_bytes = 0;
static uz g_gc_threshold = 4u * 1024u * 1024u;
static int g_gc_inhibit = 0;
static int g_gc_stress = 0;
static Val **g_val_roots = NULL;
static uz g_val_roots_len = 0, g_val_roots_cap = 0;
static Env **g_env_roots = NULL;
static uz g_env_roots_len = 0, g_env_roots_cap = 0;

static void gc_note_alloc(uz bytes) { g_gc_bytes += bytes; }

static inline void val_retain(Val *v) {
  if (v && !(v->flags & VF_IMMORTAL) && v->rc < UINT32_MAX) v->rc++;
}

static inline void val_release(Val *v) {
  if (v && !(v->flags & VF_IMMORTAL) && v->rc > 0 && v->rc < UINT32_MAX) v->rc--;
}

static inline void set_ctrl_val_c(Val *v) {
  if (v == g_ctrl_val) return;
  val_retain(v);
  val_release(g_ctrl_val);
  g_ctrl_val = v;
}

static inline void gc_vroot_push(Val *v) {
  if (g_val_roots_len == g_val_roots_cap) {
    g_val_roots_cap = g_val_roots_cap ? g_val_roots_cap * 2 : 256;
    g_val_roots = (Val **)xrealloc(g_val_roots, g_val_roots_cap * sizeof(Val *));
  }
  g_val_roots[g_val_roots_len++] = v;
}

static inline void gc_eroot_push(Env *e) {
  if (g_env_roots_len == g_env_roots_cap) {
    g_env_roots_cap = g_env_roots_cap ? g_env_roots_cap * 2 : 128;
    g_env_roots = (Env **)xrealloc(g_env_roots, g_env_roots_cap * sizeof(Env *));
  }
  g_env_roots[g_env_roots_len++] = e;
}

static void gc_collect_c(void) {
  Val **vw = NULL; uz vw_len = 0, vw_cap = 0;
  Env **ew = NULL; uz ew_len = 0, ew_cap = 0;
  #define GC_PUSH_V(pv) do { \
    Val *_v = (pv); \
    if (_v && !(_v->flags & (VF_IMMORTAL | VF_MARK))) { \
      _v->flags |= VF_MARK; \
      if (vw_len == vw_cap) { \
        vw_cap = vw_cap ? vw_cap * 2 : 256; \
        vw = (Val **)xrealloc(vw, vw_cap * sizeof(Val *)); \
      } \
      vw[vw_len++] = _v; \
    } \
  } while (0)
  #define GC_PUSH_E(pe) do { \
    Env *_e = (pe); \
    if (_e && !_e->gc_mark) { \
      _e->gc_mark = 1; \
      if (ew_len == ew_cap) { \
        ew_cap = ew_cap ? ew_cap * 2 : 128; \
        ew = (Env **)xrealloc(ew, ew_cap * sizeof(Env *)); \
      } \
      ew[ew_len++] = _e; \
    } \
  } while (0)

  GC_PUSH_E(g_root_env);
  GC_PUSH_E(g_cc_expert_env);
  GC_PUSH_V(g_args_list);
  GC_PUSH_V(g_modules);
  GC_PUSH_V(g_ctrl_val);
  for (int si = 0; si < 5; si++) GC_PUSH_V(g_sig_handlers[si]);
  FOR(i, g_val_roots_len) GC_PUSH_V(g_val_roots[i]);
  FOR(i, g_env_roots_len) GC_PUSH_E(g_env_roots[i]);

  while (vw_len > 0 || ew_len > 0) {
    while (ew_len > 0) {
      Env *e = ew[--ew_len];
      GC_PUSH_E(e->parent);
      FOR(i, e->len) GC_PUSH_V(e->vals[i]);
    }
    while (vw_len > 0) {
      Val *v = vw[--vw_len];
      switch (v->type) {
        case T_LIST:
          GC_PUSH_V(v->u.list.lowered);
          if (!v->u.list.raw_bytes) {
            FOR(i, v->u.list.len) GC_PUSH_V(v->u.list.items[i]);
          }
          break;
        case T_MAP:
          FOR(i, v->u.map.len) GC_PUSH_V(v->u.map.vals[i]);
          break;
        case T_FN:
        case T_MACRO:
          GC_PUSH_V(v->u.fn.params);
          GC_PUSH_V(v->u.fn.body);
          GC_PUSH_E(v->u.fn.env);
          break;
        default:
          break;
      }
    }
  }
  free(vw);
  free(ew);
  #undef GC_PUSH_V
  #undef GC_PUSH_E

  /* Pass 1: decrement rc of surviving children referenced by dead objects */
  for (Env *e = g_gc_envs; e; e = e->gc_next) {
    if (!e->gc_mark) {
      FOR(i, e->len) {
        Val *c = e->vals[i];
        if (c && (c->flags & VF_MARK)) val_release(c);
      }
    }
  }
  for (Val *v = g_gc_vals; v; v = v->gc_next) {
    if (!(v->flags & VF_MARK)) {
      if (v->type == T_LIST && !v->u.list.raw_bytes) {
        FOR(i, v->u.list.len) {
          Val *c = v->u.list.items[i];
          if (c && (c->flags & VF_MARK)) val_release(c);
        }
      } else if (v->type == T_MAP) {
        FOR(i, v->u.map.len) {
          Val *c = v->u.map.vals[i];
          if (c && (c->flags & VF_MARK)) val_release(c);
        }
      } else if (v->type == T_FN || v->type == T_MACRO) {
        if (v->u.fn.params && (v->u.fn.params->flags & VF_MARK)) val_release(v->u.fn.params);
        if (v->u.fn.body && (v->u.fn.body->flags & VF_MARK)) val_release(v->u.fn.body);
      }
    }
  }

  /* Pass 2: sweep dead Envs and Vals, clear marks, recount live bytes */
  uz live = 0;
  Env **ep = &g_gc_envs;
  while (*ep) {
    Env *e = *ep;
    if (e->gc_mark) {
      e->gc_mark = 0;
      uz ext_b = (e->keys != e->ikeys) ? (e->cap * (sizeof(char *) + sizeof(Val *) + sizeof(u64))) : 0;
      live += sizeof(Env) + ext_b + e->hcap * sizeof(uz);
      ep = &e->gc_next;
    } else {
      *ep = e->gc_next;
      if (e->keys != e->ikeys) {
        free(e->keys);
        free(e->vals);
        free(e->khashes);
      }
      free(e->ht);
      if (g_env_free_n < 8192) {
        e->gc_next = g_env_free;
        g_env_free = e;
        g_env_free_n++;
      } else {
        free(e);
      }
    }
  }
  Val **vp = &g_gc_vals;
  while (*vp) {
    Val *v = *vp;
    if (v->flags & VF_MARK) {
      v->flags &= (u8)~VF_MARK;
      live += sizeof(Val);
      if (v->type == T_STR || v->type == T_PRIM) live += v->u.str.cap ? v->u.str.cap : (v->u.str.len + 1);
      else if (v->type == T_LIST) live += v->u.list.raw_bytes ? v->u.list.cap : (v->u.list.cap * sizeof(Val *));
      else if (v->type == T_MAP) live += v->u.map.cap * (sizeof(char *) + sizeof(Val *)) + v->u.map.hcap * sizeof(uz);
      vp = &v->gc_next;
    } else {
      *vp = v->gc_next;
      switch (v->type) {
        case T_STR:
        case T_PRIM:
          free(v->u.str.s);
          break;
        case T_SYM:
          /* Symbol strings are interned in g_sym_tab */
          break;
        case T_LIST:
          free(v->u.list.items);
          free(v->u.list.raw_bytes);
          break;
        case T_MAP:
          FOR(i, v->u.map.len) free(v->u.map.keys[i]);
          free(v->u.map.keys);
          free(v->u.map.vals);
          free(v->u.map.ht);
          break;
        case T_FN:
        case T_MACRO:
          free(v->u.fn.name);
          break;
        default:
          break;
      }
      if (g_val_free_n < 65536) {
        v->gc_next = g_val_free;
        g_val_free = v;
        g_val_free_n++;
      } else {
        free(v);
      }
    }
  }
  g_gc_bytes = live;
  if (g_gc_stress) {
    g_gc_threshold = 1;
  } else {
    uz next = live * 2;
    if (next < 4u * 1024u * 1024u) next = 4u * 1024u * 1024u;
    g_gc_threshold = next;
  }
}

static inline void gc_maybe_collect_c(void) {
  if (g_gc_inhibit == 0 && (g_gc_stress || g_gc_bytes >= g_gc_threshold)) {
    gc_collect_c();
  }
}

static void val_mark_ast_c(Val *v) {
  if (!v || (v->flags & VF_IMMORTAL)) return;
  v->flags |= VF_AST;
  if (v->type == T_LIST && !v->u.list.raw_bytes) {
    FOR(i, v->u.list.len) val_mark_ast_c(v->u.list.items[i]);
  }
}
static char *g_script_stack[256];
static int g_script_depth = 0;
static int g_load_depth = 0;
static char *g_importing[256];
static int g_importing_n = 0;
static int g_json_out = 0;
static int g_stdout_capture = 0;
static StrBuf g_stdout_buf;
static int g_stdout_init = 0;
static volatile sig_atomic_t g_sig_any = 0;
static int g_err_from_trap = 0;
static uz g_eval_depth = 0;
static uz g_sh_ex = 0;
static void dispatch_pending_signals_c(Env *env);
static void async_reset_child_signals_c(void);
static void async_cleanup_c(void);
static int set_ipc_fds_c(cstr spec);
static void async_close_all_fds_in_fork_c(void);
static i64 ansi_width_c(cstr s, uz len);

static cstr val_type_name(ValType t) {
  switch (t) {
    case T_NIL:  return "nil";
    case T_BOOL: return "bool";
    case T_INT:  return "int";
    case T_STR:  return "str";
    case T_SYM:  return "sym";
    case T_LIST: return "list";
    case T_MAP:  return "map";
    case T_FN:
    case T_PRIM: return "fn";
    case T_MACRO: return "macro";
  }
  return "unknown";
}

static void clear_err_trace(void) {
  FOR(i, g_err_trace_len) free(g_err_trace[i]);
  g_err_trace_len = 0;
  g_err_line = 0;
  free(g_err_file);
  g_err_file = NULL;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
static Val *rerr(cstr fmt, ...) {
  if (!fmt) fmt = "error";
  va_list ap, ap2;
  va_start(ap, fmt);
  va_copy(ap2, ap);
  int need = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  char *msg;
  if (need < 0) {
    msg = xstrdup("error");
  } else {
    msg = (char *)malloc((uz)need + 1);
    vsnprintf(msg, (uz)need + 1, fmt, ap2);
  }
  va_end(ap2);
  if (!g_err) {
    g_err_line = g_cur_line;
    free(g_err_file);
    g_err_file = (g_err_line > 0 && g_script_depth > 0 && g_script_stack[g_script_depth - 1] && g_script_stack[g_script_depth - 1][0])
      ? xstrdup(g_script_stack[g_script_depth - 1]) : NULL;
  }
  g_err = 1;
  free(g_err_msg);
  g_err_msg = msg;
  if (g_err_trace_len == 0 && g_call_depth > 0) {
    uz i = g_call_depth;
    while (i > 0 && g_err_trace_len < 256) {
      g_err_trace[g_err_trace_len++] = xstrdup(g_call_stack[--i]);
    }
  }
  return V_NIL;
}

static Val *rerr_stray_ctrl_c(void) {
  int c = g_ctrl;
  u32 cl = g_ctrl_line;
  g_ctrl = CTRL_NONE;
  g_ctrl_line = 0;
  set_ctrl_val_c(V_NIL);
  if (cl > 0) g_cur_line = cl;
  if (c == CTRL_BREAK)    return rerr("break: not inside loop");
  if (c == CTRL_CONTINUE) return rerr("continue: not inside loop");
  if (c == CTRL_RETURN)   return rerr("return: not inside function");
  if (c == CTRL_RECUR)    return rerr("recur: not inside loop or fn");
  return V_NIL;
}

static char *canonicalize_path_c(cstr raw) {
  if (!raw || !*raw) return NULL;
  char *rp = realpath(raw, NULL);
  if (rp) return rp;
  return xstrdup(raw);
}

static char g_carrier_dir[PATH_MAX] = "";

#ifdef __APPLE__
extern int _NSGetExecutablePath(char *buf, uint32_t *bufsize);
#endif

static void init_carrier_dir_c(cstr argv0) {
  cstr handoff = getenv("_SHIMU_CARRIER_DIR");
  int used_handoff = 0;
  if (handoff && *handoff) {
    char chk1[PATH_MAX + 32], chk2[PATH_MAX + 32];
    snprintf(chk1, sizeof(chk1), "%s/shimu.cmd", handoff);
    snprintf(chk2, sizeof(chk2), "%s/shimu", handoff);
    struct stat st;
    if ((stat(chk1, &st) == 0 && S_ISREG(st.st_mode)) ||
        (stat(chk2, &st) == 0 && S_ISREG(st.st_mode))) {
      char *rp = realpath(handoff, NULL);
      if (rp) { snprintf(g_carrier_dir, sizeof(g_carrier_dir), "%s", rp); free(rp); }
      else snprintf(g_carrier_dir, sizeof(g_carrier_dir), "%s", handoff);
      used_handoff = 1;
    }
  }
  unsetenv("_SHIMU_CARRIER_DIR");
  if (used_handoff) return;

  char exe[PATH_MAX];
  exe[0] = '\0';
#if defined(__linux__)
  ssize_t rl = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
  if (rl > 0) exe[rl] = '\0';
#elif defined(__APPLE__)
  uint32_t sz = (uint32_t)sizeof(exe);
  if (_NSGetExecutablePath(exe, &sz) == 0) {
    char *rp = realpath(exe, NULL);
    if (rp) { snprintf(exe, sizeof(exe), "%s", rp); free(rp); }
  }
#endif
  if (!exe[0] && argv0 && strchr(argv0, '/')) {
    char *rp = realpath(argv0, NULL);
    if (rp) { snprintf(exe, sizeof(exe), "%s", rp); free(rp); }
    else snprintf(exe, sizeof(exe), "%s", argv0);
  }
  if (exe[0]) {
    uz el = strlen(exe);
    while (el > 1 && exe[el - 1] == '/') el--;
    while (el > 0 && exe[el - 1] != '/') el--;
    if (el == 0) snprintf(g_carrier_dir, sizeof(g_carrier_dir), ".");
    else if (el == 1) snprintf(g_carrier_dir, sizeof(g_carrier_dir), "/");
    else {
      uz cp = el - 1;
      if (cp >= sizeof(g_carrier_dir)) cp = sizeof(g_carrier_dir) - 1;
      memcpy(g_carrier_dir, exe, cp);
      g_carrier_dir[cp] = '\0';
    }
  } else {
    snprintf(g_carrier_dir, sizeof(g_carrier_dir), ".");
  }
}

static cstr compute_sys_home_c(char *buf, uz sz) {
  cstr base_d = g_carrier_dir[0] ? g_carrier_dir : ".";
  char probe[PATH_MAX + 32];
  struct stat st;
  snprintf(probe, sizeof(probe), "%s/base", base_d);
  if (stat(probe, &st) == 0 && S_ISDIR(st.st_mode)) {
    snprintf(buf, sz, "%s", base_d);
    return buf;
  }
  snprintf(probe, sizeof(probe), "%s/ext", base_d);
  if (stat(probe, &st) == 0 && S_ISDIR(st.st_mode)) {
    snprintf(buf, sz, "%s", base_d);
    return buf;
  }
  uz bl = strlen(base_d);
  if (bl >= 4 && memcmp(base_d + bl - 4, "/bin", 4) == 0) {
    if (bl == 4) snprintf(probe, sizeof(probe), "/share/shimu");
    else snprintf(probe, sizeof(probe), "%.*s/share/shimu", (int)(bl - 4), base_d);
    if (stat(probe, &st) == 0 && S_ISDIR(st.st_mode)) {
      snprintf(buf, sz, "%s", probe);
      return buf;
    }
  }
  snprintf(buf, sz, "%s", base_d);
  return buf;
}

static void script_path_push_c(cstr raw) {
  if (g_script_depth < 256) {
    char *cp = canonicalize_path_c(raw);
    g_script_stack[g_script_depth++] = cp ? cp : xstrdup(raw ? raw : "");
  }
}

static void script_path_pop_c(void) {
  if (g_script_depth > 0) {
    free(g_script_stack[--g_script_depth]);
    g_script_stack[g_script_depth] = NULL;
  }
}

static int cmp_cstr_qsort_c(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static Val *val_new(ValType t) {
  Val *v;
  if (g_val_free) {
    v = g_val_free;
    g_val_free = v->gc_next;
    g_val_free_n--;
    memset(v, 0, sizeof(Val));
  } else {
    v = (Val *)xcalloc(1, sizeof(Val));
  }
  v->type = t;
  v->gc_next = g_gc_vals;
  g_gc_vals = v;
  gc_note_alloc(sizeof(Val));
  return v;
}

static Val *mk_bool(int b) { return b ? V_TRUE : V_FALSE; }

static Val *mki(i64 n) {
  if (n >= SMALL_INT_MIN && n <= SMALL_INT_MAX) {
    if (!g_small_ints_inited) init_small_ints_c();
    return &g_small_ints[(int)n - SMALL_INT_MIN];
  }
  Val *v = val_new(T_INT);
  v->u.i = n;
  return v;
}

static Val *mk_str_n(cstr s, uz n) {
  Val *v = val_new(T_STR);
  v->u.str.s = xstrdup_n(s, n);
  v->u.str.len = n;
  v->u.str.cap = n + 1;
  gc_note_alloc(n + 1);
  return v;
}

static Val *mks(cstr s) {
  return mk_str_n(s ? s : "", s ? strlen(s) : 0);
}

static Val *sb_to_val(StrBuf *sb) {
  Val *v = val_new(T_STR);
  v->u.str.s = sb->data;
  v->u.str.len = sb->len;
  v->u.str.cap = sb->cap;
  gc_note_alloc(sb->cap);
  return v;
}

static void str_append_inplace_c(Val *s, cstr data, uz n) {
  if (n == 0) return;
  uz need = s->u.str.len + n + 1;
  if (need > s->u.str.cap) {
    uz old_cap = s->u.str.cap ? s->u.str.cap : (s->u.str.len + 1);
    uz nc = old_cap < 32 ? 32 : old_cap;
    while (nc < need) nc *= 2;
    s->u.str.s = (char *)xrealloc(s->u.str.s, nc);
    gc_note_alloc(nc - old_cap);
    s->u.str.cap = nc;
  }
  memcpy(s->u.str.s + s->u.str.len, data, n);
  s->u.str.len += n;
  s->u.str.s[s->u.str.len] = '\0';
}

static u8 sym_kw_id_c(cstr s, uz n) {
  if (n < 2 || n > 16) return KW_NONE;
  switch (s[0]) {
    case '-':
      if (n == 2 && s[1] == '>') return KW_THREAD_FIRST;
      if (n == 3 && s[1] == '>' && s[2] == '>') return KW_THREAD_LAST;
      return KW_NONE;
    case 'a': if (n == 3 && memcmp(s, "and", 3) == 0) return KW_AND; return KW_NONE;
    case 'b': if (n == 5 && memcmp(s, "break", 5) == 0) return KW_BREAK; return KW_NONE;
    case 'c':
      if (n == 4 && memcmp(s, "case", 4) == 0) return KW_CASE;
      if (n == 4 && memcmp(s, "cond", 4) == 0) return KW_COND;
      if (n == 8 && memcmp(s, "continue", 8) == 0) return KW_CONTINUE;
      return KW_NONE;
    case 'd':
      if (n == 2 && s[1] == 'o') return KW_DO;
      if (n == 3 && memcmp(s, "def", 3) == 0) return KW_DEF;
      if (n == 4 && memcmp(s, "defn", 4) == 0) return KW_DEFN;
      if (n == 8 && memcmp(s, "defmacro", 8) == 0) return KW_DEFMACRO;
      if (n == 8 && memcmp(s, "defined?", 8) == 0) return KW_DEFINED_P;
      return KW_NONE;
    case 'f':
      if (n == 2 && s[1] == 'n') return KW_FN;
      if (n == 3 && memcmp(s, "for", 3) == 0) return KW_FOR;
      return KW_NONE;
    case 'i':
      if (n == 2 && s[1] == 'f') return KW_IF;
      if (n == 6 && memcmp(s, "if-let", 6) == 0) return KW_IF_LET;
      return KW_NONE;
    case 'l':
      if (n == 3 && memcmp(s, "let", 3) == 0) return KW_LET;
      if (n == 4 && memcmp(s, "loop", 4) == 0) return KW_LOOP;
      return KW_NONE;
    case 'o': if (n == 2 && s[1] == 'r') return KW_OR; return KW_NONE;
    case 'q':
      if (n == 5 && memcmp(s, "quote", 5) == 0) return KW_QUOTE;
      if (n == 10 && memcmp(s, "quasiquote", 10) == 0) return KW_QUASIQUOTE;
      return KW_NONE;
    case 'r':
      if (n == 5 && memcmp(s, "recur", 5) == 0) return KW_RECUR;
      if (n == 6 && memcmp(s, "return", 6) == 0) return KW_RETURN;
      return KW_NONE;
    case 's': if (n == 4 && memcmp(s, "set!", 4) == 0) return KW_SET; return KW_NONE;
    case 't': if (n == 3 && memcmp(s, "try", 3) == 0) return KW_TRY; return KW_NONE;
    case 'u':
      if (n == 6 && memcmp(s, "unless", 6) == 0) return KW_UNLESS;
      if (n == 7 && memcmp(s, "unquote", 7) == 0) return KW_UNQUOTE;
      if (n == 16 && memcmp(s, "unquote-splicing", 16) == 0) return KW_UNQUOTE_SPLICING;
      return KW_NONE;
    case 'w':
      if (n == 4 && memcmp(s, "when", 4) == 0) return KW_WHEN;
      if (n == 5 && memcmp(s, "while", 5) == 0) return KW_WHILE;
      if (n == 8 && memcmp(s, "when-let", 8) == 0) return KW_WHEN_LET;
      return KW_NONE;
    default: return KW_NONE;
  }
}

static u8 prim_id_for_c(cstr s) {
  if (!s || !s[0]) return PRIM_NONE;
  switch (s[0]) {
    case '+': return s[1] == '\0' ? PRIM_ADD : PRIM_NONE;
    case '-': return s[1] == '\0' ? PRIM_SUB : PRIM_NONE;
    case '*': return s[1] == '\0' ? PRIM_MUL : PRIM_NONE;
    case '/': return s[1] == '\0' ? PRIM_DIV : PRIM_NONE;
    case '%': return s[1] == '\0' ? PRIM_MOD : PRIM_NONE;
    case '=': return s[1] == '\0' ? PRIM_EQ  : PRIM_NONE;
    case '!': return (s[1] == '=' && s[2] == '\0') ? PRIM_NEQ : PRIM_NONE;
    case '<': return s[1] == '\0' ? PRIM_LT : (s[1] == '=' && s[2] == '\0') ? PRIM_LE : PRIM_NONE;
    case '>': return s[1] == '\0' ? PRIM_GT : (s[1] == '=' && s[2] == '\0') ? PRIM_GE : PRIM_NONE;
    case 'a': if (STREQ(s, "assoc")) return PRIM_ASSOC; return PRIM_NONE;
    case 'b':
      if (STREQ(s, "bool?")) return PRIM_BOOL_P;
      if (STREQ(s, "bit/and")) return PRIM_BIT_AND;
      if (STREQ(s, "bit/or")) return PRIM_BIT_OR;
      if (STREQ(s, "bit/xor")) return PRIM_BIT_XOR;
      if (STREQ(s, "bit/not")) return PRIM_BIT_NOT;
      if (STREQ(s, "bit/shl")) return PRIM_BIT_SHL;
      if (STREQ(s, "bit/shr")) return PRIM_BIT_SHR;
      if (STREQ(s, "bit/ushr")) return PRIM_BIT_USHR;
      return PRIM_NONE;
    case 'c': if (STREQ(s, "concat")) return PRIM_CONCAT; return PRIM_NONE;
    case 'd': if (STREQ(s, "dissoc")) return PRIM_DISSOC; return PRIM_NONE;
    case 'e': if (STREQ(s, "empty?")) return PRIM_EMPTY_P; return PRIM_NONE;
    case 'f':
      if (STREQ(s, "first")) return PRIM_FIRST;
      if (STREQ(s, "fn?")) return PRIM_FN_P;
      return PRIM_NONE;
    case 'g': if (STREQ(s, "get")) return PRIM_GET; return PRIM_NONE;
    case 'h': if (STREQ(s, "has?")) return PRIM_HAS_P; return PRIM_NONE;
    case 'i':
      if (STREQ(s, "int?")) return PRIM_INT_P;
      if (STREQ(s, "identity")) return PRIM_IDENTITY;
      return PRIM_NONE;
    case 'l':
      if (STREQ(s, "len")) return PRIM_LEN;
      if (STREQ(s, "list")) return PRIM_LIST;
      if (STREQ(s, "list?")) return PRIM_LIST_P;
      if (STREQ(s, "list/last")) return PRIM_LIST_LAST;
      if (STREQ(s, "list/init")) return PRIM_LIST_INIT;
      if (STREQ(s, "list/set")) return PRIM_LIST_SET;
      return PRIM_NONE;
    case 'm':
      if (STREQ(s, "map")) return PRIM_MAP;
      if (STREQ(s, "map?")) return PRIM_MAP_P;
      if (STREQ(s, "min")) return PRIM_MIN;
      if (STREQ(s, "max")) return PRIM_MAX;
      return PRIM_NONE;
    case 'n':
      if (STREQ(s, "not")) return PRIM_NOT;
      if (STREQ(s, "nth")) return PRIM_NTH;
      if (STREQ(s, "nil?")) return PRIM_NIL_P;
      return PRIM_NONE;
    case 'p': if (STREQ(s, "push")) return PRIM_PUSH; return PRIM_NONE;
    case 'r':
      if (STREQ(s, "rest")) return PRIM_REST;
      if (STREQ(s, "range")) return PRIM_RANGE;
      return PRIM_NONE;
    case 's':
      if (STREQ(s, "str")) return PRIM_STR;
      if (STREQ(s, "str?")) return PRIM_STR_P;
      if (STREQ(s, "sym?")) return PRIM_SYM_P;
      if (STREQ(s, "str/len")) return PRIM_STR_LEN;
      if (STREQ(s, "str/slice")) return PRIM_STR_SLICE;
      if (STREQ(s, "str/join")) return PRIM_STR_JOIN;
      return PRIM_NONE;
    case 't':
      if (STREQ(s, "type")) return PRIM_TYPE;
      if (STREQ(s, "to-str")) return PRIM_TO_STR;
      if (STREQ(s, "to-int")) return PRIM_TO_INT;
      return PRIM_NONE;
    default: return PRIM_NONE;
  }
}

static Val *mk_sym_n(cstr s, uz n) {
  Val *v = val_new(T_SYM);
  v->u.str.s = intern_sym_c(s, n, &v->u.str.hash);
  v->u.str.len = n;
  v->kw_id = sym_kw_id_c(s, n);
  return v;
}

static Val *mk_sym(cstr s) { return mk_sym_n(s, strlen(s)); }

static Val *mk_prim(cstr s) {
  Val *v = val_new(T_PRIM);
  v->u.str.s = xstrdup(s);
  v->u.str.len = strlen(s);
  v->prim_id = prim_id_for_c(s);
  return v;
}

static Val *mkl(void) { return val_new(T_LIST); }

static Val *mkl_bytes_take_c(u8 *buf, uz len, uz cap) {
  if (len == 0) { free(buf); return mkl(); }
  if (!g_small_ints_inited) init_small_ints_c();
  Val *l = val_new(T_LIST);
  l->u.list.raw_bytes = buf;
  l->u.list.len = len;
  l->u.list.cap = cap >= len ? cap : len;
  gc_note_alloc(l->u.list.cap);
  return l;
}

static Val *mkl_bytes_c(const u8 *src, uz n) {
  if (n == 0) return mkl();
  u8 *b = (u8 *)malloc(n);
  if (!b) abort();
  memcpy(b, src, n);
  return mkl_bytes_take_c(b, n, n);
}

static void lpush(Val *l, Val *item) {
  if (l->u.list.raw_bytes) {
    if (item->type == T_INT && item->u.i >= 0 && item->u.i <= 255) {
      if (l->u.list.len == l->u.list.cap) {
        uz oc = l->u.list.cap;
        l->u.list.cap = oc ? oc * 2 : 16;
        l->u.list.raw_bytes = (u8 *)xrealloc(l->u.list.raw_bytes, l->u.list.cap);
        gc_note_alloc(l->u.list.cap - oc);
      }
      l->u.list.raw_bytes[l->u.list.len++] = (u8)item->u.i;
      return;
    }
    list_materialize_c(l);
  }
  if (l->u.list.len == l->u.list.cap) {
    uz oc = l->u.list.cap;
    l->u.list.cap = oc ? oc * 2 : 8;
    l->u.list.items = (Val **)xrealloc(l->u.list.items, l->u.list.cap * sizeof(Val *));
    gc_note_alloc((l->u.list.cap - oc) * sizeof(Val *));
  }
  val_retain(item);
  l->u.list.items[l->u.list.len++] = item;
}

static Val *mkm(void) { return val_new(T_MAP); }

static u64 mhash_c(cstr s) {
  u64 h = UINT64_C(14695981039346656037);
  while (*s) { h ^= (u8)*s++; h *= UINT64_C(1099511628211); }
  return h;
}

static void mht_rebuild(Val *m, uz min_cap) {
  uz hc = 32;
  while (hc < min_cap) hc *= 2;
  uz *ht = (uz *)xcalloc(hc, sizeof(uz));
  uz mask = hc - 1;
  FOR(i, m->u.map.len) {
    uz slot = (uz)mhash_c(m->u.map.keys[i]) & mask;
    while (ht[slot]) slot = (slot + 1) & mask;
    ht[slot] = i + 1;
  }
  free(m->u.map.ht);
  if (hc > m->u.map.hcap) gc_note_alloc((hc - m->u.map.hcap) * sizeof(uz));
  m->u.map.ht = ht;
  m->u.map.hcap = hc;
}

static Val *mclone(Val *src) {
  Val *m = mkm();
  uz n = src->u.map.len;
  if (n == 0) return m;
  uz cap = 8;
  while (cap < n) cap *= 2;
  m->u.map.cap = cap;
  m->u.map.len = n;
  m->u.map.keys = (char **)malloc(cap * sizeof(char *));
  m->u.map.vals = (Val **)malloc(cap * sizeof(Val *));
  if (!m->u.map.keys || !m->u.map.vals) abort();
  gc_note_alloc(cap * (sizeof(char *) + sizeof(Val *)));
  FOR(i, n) {
    m->u.map.keys[i] = xstrdup(src->u.map.keys[i]);
    val_retain(src->u.map.vals[i]);
    m->u.map.vals[i] = src->u.map.vals[i];
  }
  if (src->u.map.ht && src->u.map.hcap > 0) {
    m->u.map.hcap = src->u.map.hcap;
    m->u.map.ht = (uz *)malloc(src->u.map.hcap * sizeof(uz));
    if (!m->u.map.ht) abort();
    memcpy(m->u.map.ht, src->u.map.ht, src->u.map.hcap * sizeof(uz));
    gc_note_alloc(src->u.map.hcap * sizeof(uz));
  }
  return m;
}

static void mput(Val *m, cstr key, Val *val) {
  if (m->u.map.ht) {
    uz mask = m->u.map.hcap - 1;
    uz slot = (uz)mhash_c(key) & mask;
    while (m->u.map.ht[slot]) {
      uz idx = m->u.map.ht[slot] - 1;
      if (strcmp(m->u.map.keys[idx], key) == 0) {
        val_retain(val);
        val_release(m->u.map.vals[idx]);
        m->u.map.vals[idx] = val;
        return;
      }
      slot = (slot + 1) & mask;
    }
    if (m->u.map.len == m->u.map.cap) {
      uz oc = m->u.map.cap;
      m->u.map.cap = oc ? oc * 2 : 8;
      m->u.map.keys = (char **)xrealloc(m->u.map.keys, m->u.map.cap * sizeof(char *));
      m->u.map.vals = (Val **)xrealloc(m->u.map.vals, m->u.map.cap * sizeof(Val *));
      gc_note_alloc((m->u.map.cap - oc) * (sizeof(char *) + sizeof(Val *)));
    }
    uz ni = m->u.map.len++;
    m->u.map.keys[ni] = xstrdup(key);
    val_retain(val);
    m->u.map.vals[ni] = val;
    if (m->u.map.len * 2 >= m->u.map.hcap) {
      mht_rebuild(m, m->u.map.hcap * 2);
    } else {
      m->u.map.ht[slot] = ni + 1;
    }
    return;
  }
  FOR(i, m->u.map.len) {
    if (strcmp(m->u.map.keys[i], key) == 0) {
      val_retain(val);
      val_release(m->u.map.vals[i]);
      m->u.map.vals[i] = val;
      return;
    }
  }
  if (m->u.map.len == m->u.map.cap) {
    uz oc = m->u.map.cap;
    m->u.map.cap = oc ? oc * 2 : 8;
    m->u.map.keys = (char **)xrealloc(m->u.map.keys, m->u.map.cap * sizeof(char *));
    m->u.map.vals = (Val **)xrealloc(m->u.map.vals, m->u.map.cap * sizeof(Val *));
    gc_note_alloc((m->u.map.cap - oc) * (sizeof(char *) + sizeof(Val *)));
  }
  m->u.map.keys[m->u.map.len] = xstrdup(key);
  val_retain(val);
  m->u.map.vals[m->u.map.len] = val;
  m->u.map.len++;
  if (m->u.map.len >= 16) mht_rebuild(m, m->u.map.len * 2);
}

static void mdel_inplace_c(Val *m, cstr key) {
  uz idx = m->u.map.len;
  if (m->u.map.ht) {
    uz mask = m->u.map.hcap - 1;
    uz slot = (uz)mhash_c(key) & mask;
    while (m->u.map.ht[slot]) {
      uz ci = m->u.map.ht[slot] - 1;
      if (strcmp(m->u.map.keys[ci], key) == 0) { idx = ci; break; }
      slot = (slot + 1) & mask;
    }
  } else {
    FOR(i, m->u.map.len) {
      if (strcmp(m->u.map.keys[i], key) == 0) { idx = i; break; }
    }
  }
  if (idx >= m->u.map.len) return;
  free(m->u.map.keys[idx]);
  val_release(m->u.map.vals[idx]);
  uz tail = m->u.map.len - idx - 1;
  if (tail > 0) {
    memmove(m->u.map.keys + idx, m->u.map.keys + idx + 1, tail * sizeof(char *));
    memmove(m->u.map.vals + idx, m->u.map.vals + idx + 1, tail * sizeof(Val *));
  }
  m->u.map.len--;
  if (m->u.map.ht) {
    if (m->u.map.len < 16) {
      free(m->u.map.ht);
      m->u.map.ht = NULL;
      m->u.map.hcap = 0;
    } else {
      mht_rebuild(m, m->u.map.len * 2);
    }
  }
}

static void mputs(Val *m, cstr k, cstr s) { mput(m, k, mks(s)); }
static void mputi(Val *m, cstr k, i64 i) { mput(m, k, mki(i)); }
static Val *mget(Val *m, cstr key, int *found) {
  if (m->u.map.ht) {
    uz mask = m->u.map.hcap - 1;
    uz slot = (uz)mhash_c(key) & mask;
    while (m->u.map.ht[slot]) {
      uz idx = m->u.map.ht[slot] - 1;
      if (strcmp(m->u.map.keys[idx], key) == 0) {
        if (found) *found = 1;
        return m->u.map.vals[idx];
      }
      slot = (slot + 1) & mask;
    }
    if (found) *found = 0;
    return V_NIL;
  }
  FOR(i, m->u.map.len) {
    if (strcmp(m->u.map.keys[i], key) == 0) {
      if (found) *found = 1;
      return m->u.map.vals[i];
    }
  }
  if (found) *found = 0;
  return V_NIL;
}

static Val *mk_fn(Val *params, Val *body, Env *env, cstr name) {
  Val *v = val_new(T_FN);
  val_retain(params);
  val_retain(body);
  v->u.fn.params = params;
  v->u.fn.body = body;
  v->u.fn.env = env;
  v->u.fn.name = xstrdup(name ? name : "<fn>");
  return v;
}

static Val *mk_macro(Val *params, Val *body, Env *env, cstr name) {
  Val *v = val_new(T_MACRO);
  val_retain(params);
  val_retain(body);
  v->u.fn.params = params;
  v->u.fn.body = body;
  v->u.fn.env = env;
  v->u.fn.name = xstrdup(name ? name : "<macro>");
  return v;
}

static int is_truthy(Val *v) {
  if (v->type == T_NIL) return 0;
  if (v->type == T_BOOL) return v->u.b != 0;
  return 1;
}

static Env *env_new(Env *parent) {
  Env *e;
  if (g_env_free) {
    e = g_env_free;
    g_env_free = e->gc_next;
    g_env_free_n--;
  } else {
    e = (Env *)malloc(sizeof(Env));
    if (!e) abort();
  }
  e->parent = parent;
  e->gc_mark = 0;
  e->keys = e->ikeys;
  e->vals = e->ivals;
  e->khashes = e->ikhashes;
  e->len = 0;
  e->cap = 4;
  e->ht = NULL;
  e->hcap = 0;
  e->gc_next = g_gc_envs;
  g_gc_envs = e;
  gc_note_alloc(sizeof(Env));
  return e;
}

static void env_grow_c(Env *e) {
  uz oc = e->cap;
  uz nc = oc ? oc * 2 : 8;
  if (e->keys == e->ikeys) {
    char **nk = (char **)malloc(nc * sizeof(char *));
    Val **nv = (Val **)malloc(nc * sizeof(Val *));
    u64 *nh = (u64 *)malloc(nc * sizeof(u64));
    if (!nk || !nv || !nh) abort();
    if (e->len) {
      memcpy(nk, e->ikeys, e->len * sizeof(char *));
      memcpy(nv, e->ivals, e->len * sizeof(Val *));
      memcpy(nh, e->ikhashes, e->len * sizeof(u64));
    }
    e->keys = nk; e->vals = nv; e->khashes = nh; e->cap = nc;
    gc_note_alloc(nc * (sizeof(char *) + sizeof(Val *) + sizeof(u64)));
  } else {
    e->keys = (char **)xrealloc(e->keys, nc * sizeof(char *));
    e->vals = (Val **)xrealloc(e->vals, nc * sizeof(Val *));
    e->khashes = (u64 *)xrealloc(e->khashes, nc * sizeof(u64));
    e->cap = nc;
    gc_note_alloc((nc - oc) * (sizeof(char *) + sizeof(Val *) + sizeof(u64)));
  }
}

static void eht_rebuild(Env *e, uz min_cap) {
  uz hc = 32;
  while (hc < min_cap) hc *= 2;
  uz *ht = (uz *)xcalloc(hc, sizeof(uz));
  uz mask = hc - 1;
  FOR(i, e->len) {
    uz slot = (uz)e->khashes[i] & mask;
    while (ht[slot]) slot = (slot + 1) & mask;
    ht[slot] = i + 1;
  }
  free(e->ht);
  if (hc > e->hcap) gc_note_alloc((hc - e->hcap) * sizeof(uz));
  e->ht = ht;
  e->hcap = hc;
}

static void env_def_interned(Env *e, char *ikey, u64 h, Val *val) {
  if (e->ht) {
    uz mask = e->hcap - 1;
    uz slot = (uz)h & mask;
    while (e->ht[slot]) {
      uz idx = e->ht[slot] - 1;
      if (e->keys[idx] == ikey) {
        val_retain(val);
        val_release(e->vals[idx]);
        e->vals[idx] = val;
        return;
      }
      slot = (slot + 1) & mask;
    }
    if (e->len == e->cap) env_grow_c(e);
    uz ni = e->len++;
    e->keys[ni] = ikey;
    e->khashes[ni] = h;
    val_retain(val);
    e->vals[ni] = val;
    if (e->len * 2 >= e->hcap) {
      eht_rebuild(e, e->hcap * 2);
    } else {
      e->ht[slot] = ni + 1;
    }
    return;
  }
  FOR(i, e->len) {
    if (e->keys[i] == ikey) {
      val_retain(val);
      val_release(e->vals[i]);
      e->vals[i] = val;
      return;
    }
  }
  if (e->len == e->cap) env_grow_c(e);
  e->keys[e->len] = ikey;
  e->khashes[e->len] = h;
  val_retain(val);
  e->vals[e->len] = val;
  e->len++;
  if (e->len >= 16) eht_rebuild(e, e->len * 2);
}

static void env_def(Env *e, cstr key, Val *val) {
  u64 h = 0;
  char *ikey = intern_sym_c(key, strlen(key), &h);
  env_def_interned(e, ikey, h, val);
}

static inline void env_def_sym_c(Env *e, Val *sym, Val *val) {
  env_def_interned(e, sym->u.str.s, sym->u.str.hash, val);
}

static inline int env_find_slot_interned(Env *e, cstr ikey, u64 h, Env **out_env, uz *out_idx) {
  while (e) {
    if (e->ht) {
      uz mask = e->hcap - 1;
      uz slot = (uz)h & mask;
      while (e->ht[slot]) {
        uz idx = e->ht[slot] - 1;
        if (e->keys[idx] == ikey) {
          *out_env = e;
          *out_idx = idx;
          return 1;
        }
        slot = (slot + 1) & mask;
      }
    } else {
      char **ks = e->keys;
      uz n = e->len;
      for (uz i = 0; i < n; i++) {
        if (ks[i] == ikey) {
          *out_env = e;
          *out_idx = i;
          return 1;
        }
      }
    }
    e = e->parent;
  }
  return 0;
}

static int env_find_slot(Env *e, cstr key, Env **out_env, uz *out_idx) {
  u64 h = 0;
  char *ikey = intern_sym_c(key, strlen(key), &h);
  return env_find_slot_interned(e, ikey, h, out_env, out_idx);
}

static inline Val *env_get_sym_c(Env *e, Val *sym, int *found) {
  Env *oe = NULL; uz idx = 0;
  if (env_find_slot_interned(e, sym->u.str.s, sym->u.str.hash, &oe, &idx)) {
    if (found) *found = 1;
    return oe->vals[idx];
  }
  if (found) *found = 0;
  return V_NIL;
}

static Val *env_get(Env *e, cstr key, int *found) {
  Env *oe = NULL; uz idx = 0;
  if (env_find_slot(e, key, &oe, &idx)) {
    if (found) *found = 1;
    return oe->vals[idx];
  }
  if (found) *found = 0;
  return V_NIL;
}

static inline int env_set_sym_c(Env *e, Val *sym, Val *val) {
  Env *oe = NULL; uz idx = 0;
  if (env_find_slot_interned(e, sym->u.str.s, sym->u.str.hash, &oe, &idx)) {
    val_retain(val);
    val_release(oe->vals[idx]);
    oe->vals[idx] = val;
    return 1;
  }
  return 0;
}

/* ---- Formatting & Equality ----------------------------------------------- */
static void sb_push_json_str(StrBuf *sb, cstr s, uz len) {
  sb_reserve(sb, len + 2);
  sb_c(sb, '"');
  uz i = 0;
  while (i < len) {
    uz start = i;
    while (i < len) {
      u8 c = (u8)s[i];
      if (c < 0x20 || c == '"' || c == '\\') break;
      i++;
    }
    if (i > start) sb_n(sb, s + start, i - start);
    if (i < len) {
      u8 c = (u8)s[i++];
      switch (c) {
        case '"':  sb_s(sb, "\\\""); break;
        case '\\': sb_s(sb, "\\\\"); break;
        case '\n': sb_s(sb, "\\n");  break;
        case '\t': sb_s(sb, "\\t");  break;
        case '\r': sb_s(sb, "\\r");  break;
        default: {
          char tmp[8];
          snprintf(tmp, sizeof(tmp), "\\u%04x", c);
          sb_s(sb, tmp);
          break;
        }
      }
    }
  }
  sb_c(sb, '"');
}

static int val_to_sb_d(Val *v, int repr, StrBuf *sb, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) { rerr("maximum nesting depth exceeded (limit: 512)"); return 0; }
  char buf[64];
  switch (v->type) {
    case T_NIL:  sb_s(sb, "nil"); return 1;
    case T_BOOL: sb_s(sb, v->u.b ? "true" : "false"); return 1;
    case T_INT:  snprintf(buf, sizeof(buf), "%lld", v->u.i); sb_s(sb, buf); return 1;
    case T_SYM:  sb_n(sb, v->u.str.s, v->u.str.len); return 1;
    case T_STR:
      if (repr) sb_push_json_str(sb, v->u.str.s, v->u.str.len);
      else sb_n(sb, v->u.str.s, v->u.str.len);
      return 1;
    case T_FN:
      if (v->u.fn.name && v->u.fn.name[0] && !STREQ(v->u.fn.name, "<fn>")) {
        sb_s(sb, "<fn:"); sb_s(sb, v->u.fn.name); sb_c(sb, '>');
      } else {
        sb_s(sb, "<fn>");
      }
      return 1;
    case T_MACRO:
      if (v->u.fn.name && v->u.fn.name[0] && !STREQ(v->u.fn.name, "<macro>")) {
        sb_s(sb, "<macro:"); sb_s(sb, v->u.fn.name); sb_c(sb, '>');
      } else {
        sb_s(sb, "<macro>");
      }
      return 1;
    case T_PRIM: sb_s(sb, "<builtin:"); sb_s(sb, v->u.str.s); sb_c(sb, '>'); return 1;
    case T_LIST:
      sb_c(sb, '(');
      FOR(i, v->u.list.len) {
        if (i > 0) sb_c(sb, ' ');
        if (!val_to_sb_d(LI(v, i), 1, sb, depth + 1)) return 0;
      }
      sb_c(sb, ')');
      return 1;
    case T_MAP:
      sb_c(sb, '{');
      FOR(i, v->u.map.len) {
        if (i > 0) sb_s(sb, ", ");
        sb_push_json_str(sb, v->u.map.keys[i], strlen(v->u.map.keys[i]));
        sb_s(sb, ": ");
        if (!val_to_sb_d(v->u.map.vals[i], 1, sb, depth + 1)) return 0;
      }
      sb_c(sb, '}');
      return 1;
  }
  return 1;
}

static int val_to_sb(Val *v, int repr, StrBuf *sb) {
  return val_to_sb_d(v, repr, sb, 0);
}

static char *v2s(Val *v, int repr) {
  SB(sb);
  if (!val_to_sb_d(v, repr, &sb, 0)) { free(sb.data); return xstrdup(""); }
  return sb_take(&sb);
}

static int val_to_json_sb_d(Val *v, StrBuf *sb, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) { rerr("json/encode: maximum nesting depth exceeded (limit: 512)"); return 0; }
  char buf[64];
  switch (v->type) {
    case T_NIL:  sb_s(sb, "null"); return 1;
    case T_BOOL: sb_s(sb, v->u.b ? "true" : "false"); return 1;
    case T_INT:  snprintf(buf, sizeof(buf), "%lld", v->u.i); sb_s(sb, buf); return 1;
    case T_STR:
    case T_SYM:  sb_push_json_str(sb, v->u.str.s, v->u.str.len); return 1;
    case T_FN:
    case T_PRIM:
      rerr("json/encode: cannot encode fn");
      return 0;
    case T_MACRO:
      rerr("json/encode: cannot encode macro");
      return 0;
    case T_LIST:
      sb_c(sb, '[');
      FOR(i, v->u.list.len) {
        if (i > 0) sb_c(sb, ',');
        if (!val_to_json_sb_d(LI(v, i), sb, depth + 1)) return 0;
      }
      sb_c(sb, ']');
      return 1;
    case T_MAP:
      sb_c(sb, '{');
      FOR(i, v->u.map.len) {
        if (i > 0) sb_c(sb, ',');
        sb_push_json_str(sb, v->u.map.keys[i], strlen(v->u.map.keys[i]));
        sb_c(sb, ':');
        if (!val_to_json_sb_d(v->u.map.vals[i], sb, depth + 1)) return 0;
      }
      sb_c(sb, '}');
      return 1;
    default:
      rerr("json/encode: invalid value type");
      return 0;
  }
}

static char *val_to_json(Val *v) {
  SB(sb);
  if (!val_to_json_sb_d(v, &sb, 0)) {
    free(sb.data);
    return NULL;
  }
  return sb_take(&sb);
}

static void sb_push_indent(StrBuf *sb, uz depth) {
  FOR(i, depth) sb_s(sb, "  ");
}

static int val_to_json_pretty_sb(Val *v, StrBuf *sb, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) { rerr("json/encode: maximum nesting depth exceeded (limit: 512)"); return 0; }
  char buf[64];
  switch (v->type) {
    case T_NIL:  sb_s(sb, "null"); return 1;
    case T_BOOL: sb_s(sb, v->u.b ? "true" : "false"); return 1;
    case T_INT:  snprintf(buf, sizeof(buf), "%lld", v->u.i); sb_s(sb, buf); return 1;
    case T_STR:
    case T_SYM:  sb_push_json_str(sb, v->u.str.s, v->u.str.len); return 1;
    case T_FN:
    case T_PRIM:
      rerr("json/encode: cannot encode fn");
      return 0;
    case T_MACRO:
      rerr("json/encode: cannot encode macro");
      return 0;
    case T_LIST:
      if (v->u.list.len == 0) { sb_s(sb, "[]"); return 1; }
      sb_c(sb, '[');
      FOR(i, v->u.list.len) {
        if (i > 0) sb_c(sb, ',');
        sb_c(sb, '\n');
        sb_push_indent(sb, depth + 1);
        if (!val_to_json_pretty_sb(LI(v, i), sb, depth + 1)) return 0;
      }
      sb_c(sb, '\n');
      sb_push_indent(sb, depth);
      sb_c(sb, ']');
      return 1;
    case T_MAP:
      if (v->u.map.len == 0) { sb_s(sb, "{}"); return 1; }
      sb_c(sb, '{');
      FOR(i, v->u.map.len) {
        if (i > 0) sb_c(sb, ',');
        sb_c(sb, '\n');
        sb_push_indent(sb, depth + 1);
        sb_push_json_str(sb, v->u.map.keys[i], strlen(v->u.map.keys[i]));
        sb_s(sb, ": ");
        if (!val_to_json_pretty_sb(v->u.map.vals[i], sb, depth + 1)) return 0;
      }
      sb_c(sb, '\n');
      sb_push_indent(sb, depth);
      sb_c(sb, '}');
      return 1;
    default:
      rerr("json/encode: invalid value type");
      return 0;
  }
}

static char *val_to_json_pretty(Val *v) {
  SB(sb);
  if (!val_to_json_pretty_sb(v, &sb, 0)) {
    free(sb.data);
    return NULL;
  }
  return sb_take(&sb);
}

static int val_equal_d(Val *a, Val *b, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) { rerr("=: maximum nesting depth exceeded (limit: 512)"); return 0; }
  if (a->type != b->type) return 0;
  switch (a->type) {
    case T_NIL:  return 1;
    case T_BOOL: return a->u.b == b->u.b;
    case T_INT:  return a->u.i == b->u.i;
    case T_STR:
    case T_SYM:
    case T_PRIM:
      return a->u.str.len == b->u.str.len && memcmp(a->u.str.s, b->u.str.s, a->u.str.len) == 0;
    case T_FN:
    case T_MACRO: return a == b;
    case T_LIST:
      if (a->u.list.len != b->u.list.len) return 0;
      if (a->u.list.raw_bytes && b->u.list.raw_bytes)
        return a->u.list.len == 0 || memcmp(a->u.list.raw_bytes, b->u.list.raw_bytes, a->u.list.len) == 0;
      FOR(i, a->u.list.len)
        if (!val_equal_d(LI(a, i), LI(b, i), depth + 1)) return 0;
      return 1;
    case T_MAP:
      if (a->u.map.len != b->u.map.len) return 0;
      FOR(i, a->u.map.len) {
        int found = 0;
        Val *bv = mget(b, a->u.map.keys[i], &found);
        if (!found || !val_equal_d(a->u.map.vals[i], bv, depth + 1)) return 0;
      }
      return 1;
  }
  return 0;
}

static int veq(Val *a, Val *b) {
  return val_equal_d(a, b, 0);
}

/* ---- Lexer & Parser ------------------------------------------------------ */
typedef struct {
  cstr src;
  uz pos;
  uz len;
  uz line;
  uz depth;
} Parser;

static int is_delim(char c) {
  return c == '\0' || c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
       c == '(' || c == ')' || c == '"' || c == '\'' || c == ';' ||
       c == '`' || c == ',';
}

static void skip_ws(Parser *p) {
  while (p->pos < p->len) {
    char c = p->src[p->pos];
    if (c == '\n') {
      p->line++;
      p->pos++;
    } else if (c == ' ' || c == '\t' || c == '\r') {
      p->pos++;
    } else if (c == ';') {
      while (p->pos < p->len && p->src[p->pos] != '\n') p->pos++;
    } else {
      break;
    }
  }
}

static int parse_int_exact(cstr s, uz n, i64 *out) {
  if (n == 0) return 0;
  uz i = 0;
  if (s[0] == '-') {
    if (n == 1) return 0;
    i = 1;
  }
  for (; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
  }
  char *tmp = xstrdup_n(s, n);
  char *end = NULL;
  errno = 0;
  i64 v = strtoll(tmp, &end, 10);
  int ok = (errno == 0 && end && *end == '\0');
  free(tmp);
  if (ok) *out = v;
  return ok;
}

static int hex_dig_c(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int parse_hex_lit_c(cstr s, uz n, i64 *out, int *is_hex_shape) {
  *is_hex_shape = 0;
  uz i = 0;
  int neg = 0;
  if (n > 0 && s[0] == '-') { neg = 1; i = 1; }
  if (n - i < 3 || s[i] != '0' || (s[i + 1] != 'x' && s[i + 1] != 'X')) return 0;
  i += 2;
  for (uz k = i; k < n; k++) if (hex_dig_c(s[k]) < 0) return 0;
  *is_hex_shape = 1;
  u64 lim = neg ? ((u64)LLONG_MAX + 1u) : (u64)LLONG_MAX;
  u64 acc = 0;
  for (uz k = i; k < n; k++) {
    u64 d = (u64)hex_dig_c(s[k]);
    if (acc > (lim - d) / 16u) return 0;
    acc = acc * 16u + d;
  }
  *out = neg ? (acc == ((u64)LLONG_MAX + 1u) ? LLONG_MIN : -(i64)acc) : (i64)acc;
  return 1;
}

static Val *parse_expr(Parser *p) {
  skip_ws(p);
  if (p->pos >= p->len) RERR("parse error (line %zu): unexpected EOF", p->line);
  uz tok_line = p->line;
  char c = p->src[p->pos];
  if (c == ')') RERR("parse error (line %zu): unexpected ')'", p->line);
  if (c == '\'' || c == '`' || c == ',') {
    if (p->depth >= 256) RERR("parse error (line %zu): maximum nesting depth exceeded", p->line);
    cstr qsym = "quote";
    if (c == '`') {
      qsym = "quasiquote";
      p->pos++;
    } else if (c == ',') {
      if (p->pos + 1 < p->len && p->src[p->pos + 1] == '@') {
        qsym = "unquote-splicing";
        p->pos += 2;
      } else {
        qsym = "unquote";
        p->pos++;
      }
    } else {
      p->pos++;
    }
    p->depth++;
    Val *inner = parse_expr(p);
    p->depth--;
    if (g_err) return V_NIL;
    Val *l = mkl();
    l->line = (u32)tok_line;
    Val *qs = mk_sym(qsym);
    qs->line = (u32)tok_line;
    lpush(l, qs);
    lpush(l, inner);
    return l;
  }
  if (c == '(') {
    if (p->depth >= 256) RERR("parse error (line %zu): maximum nesting depth exceeded", p->line);
    uz open_line = p->line;
    p->depth++;
    p->pos++;
    Val *l = mkl();
    l->line = (u32)open_line;
    for (;;) {
      skip_ws(p);
      if (p->pos >= p->len) { p->depth--; RERR("parse error (line %zu): unclosed '('", open_line); }
      if (p->src[p->pos] == ')') {
        p->pos++;
        p->depth--;
        return l;
      }
      Val *item = parse_expr(p);
      if (g_err) { p->depth--; return V_NIL; }
      lpush(l, item);
    }
  }
  if (c == '"') {
    uz open_line = p->line;
    p->pos++;
    SB(sb);
    while (p->pos < p->len) {
      char ch = p->src[p->pos++];
      if (ch == '"') {
        Val *sv = mk_str_n(sb.data, sb.len);
        sv->line = (u32)open_line;
        free(sb.data);
        return sv;
      }
      if (ch == '\n') p->line++;
      if (ch == '\\') {
        if (p->pos >= p->len) {
          free(sb.data);
          RERR("parse error (line %zu): unterminated escape in string", open_line);
        }
        char esc = p->src[p->pos++];
        if (esc < 0x20 || esc > 0x7e) { /* show only printable ASCII, one byte of a UTF-8 character is not valid text */
          free(sb.data);
          RERR("parse error (line %zu): unknown escape in string", open_line);
        }
        switch (esc) {
          case 'n':  sb_c(&sb, '\n'); break;
          case 't':  sb_c(&sb, '\t'); break;
          case 'r':  sb_c(&sb, '\r'); break;
          case '"':  sb_c(&sb, '"');  break;
          case '\\': sb_c(&sb, '\\'); break;
          case 'x': {
            if (p->pos + 2 > p->len) { free(sb.data); RERR("parse error (line %zu): invalid \\x escape in string", open_line); }
            int h1 = hex_dig_c(p->src[p->pos]), h2 = hex_dig_c(p->src[p->pos + 1]);
            if (h1 < 0 || h2 < 0) { free(sb.data); RERR("parse error (line %zu): invalid \\x escape in string", open_line); }
            int bv = (h1 << 4) | h2;
            if (bv == 0) { free(sb.data); RERR("parse error (line %zu): NUL byte (\\x00) not allowed in string", open_line); }
            p->pos += 2;
            sb_c(&sb, (char)(u8)bv);
            break;
          }
          case 'u': {
            if (p->pos + 4 > p->len) { free(sb.data); RERR("parse error (line %zu): invalid \\u escape in string", open_line); }
            int d0 = hex_dig_c(p->src[p->pos]), d1 = hex_dig_c(p->src[p->pos + 1]),
                d2 = hex_dig_c(p->src[p->pos + 2]), d3 = hex_dig_c(p->src[p->pos + 3]);
            if (d0 < 0 || d1 < 0 || d2 < 0 || d3 < 0) { free(sb.data); RERR("parse error (line %zu): invalid \\u escape in string", open_line); }
            u32 cp = ((u32)d0 << 12) | ((u32)d1 << 8) | ((u32)d2 << 4) | (u32)d3;
            if (cp == 0) { free(sb.data); RERR("parse error (line %zu): NUL byte (\\u0000) not allowed in string", open_line); }
            if (cp >= 0xD800u && cp <= 0xDFFFu) { free(sb.data); RERR("parse error (line %zu): invalid surrogate \\u escape in string", open_line); }
            p->pos += 4;
            if (cp < 0x80u) {
              sb_c(&sb, (char)cp);
            } else if (cp < 0x800u) {
              sb_c(&sb, (char)(0xC0u | (cp >> 6)));
              sb_c(&sb, (char)(0x80u | (cp & 0x3Fu)));
            } else {
              sb_c(&sb, (char)(0xE0u | (cp >> 12)));
              sb_c(&sb, (char)(0x80u | ((cp >> 6) & 0x3Fu)));
              sb_c(&sb, (char)(0x80u | (cp & 0x3Fu)));
            }
            break;
          }
          default:
            free(sb.data);
            RERR("parse error (line %zu): unknown escape '\\%c' in string", open_line, esc);
        }
      } else {
        sb_c(&sb, ch);
      }
    }
    free(sb.data);
    RERR("parse error (line %zu): unterminated string literal", open_line);
  }
  uz start = p->pos;
  while (p->pos < p->len && !is_delim(p->src[p->pos])) p->pos++;
  uz n = p->pos - start;
  cstr tok = p->src + start;
  if (n == 3 && memcmp(tok, "nil", 3) == 0) return V_NIL;
  if (n == 4 && memcmp(tok, "true", 4) == 0) return V_TRUE;
  if (n == 5 && memcmp(tok, "false", 5) == 0) return V_FALSE;
  i64 iv = 0;
  if (parse_int_exact(tok, n, &iv)) { Val *v = mki(iv); if (!(v->flags & VF_IMMORTAL)) v->line = (u32)tok_line; return v; }
  {
    int is_hex = 0;
    if (parse_hex_lit_c(tok, n, &iv, &is_hex)) { Val *v = mki(iv); if (!(v->flags & VF_IMMORTAL)) v->line = (u32)tok_line; return v; }
    if (is_hex) RERR("parse error (line %zu): integer literal overflow: %.*s", tok_line, (int)n, tok);
  }
  {
    uz j = (tok[0] == '-') ? 1 : 0;
    if (j < n) {
      int all_d = 1;
      for (; j < n; j++) if (tok[j] < '0' || tok[j] > '9') { all_d = 0; break; }
      if (all_d) RERR("parse error (line %zu): integer literal overflow: %.*s", tok_line, (int)n, tok);
    }
  }
  Val *sv = mk_sym_n(tok, n);
  sv->line = (u32)tok_line;
  return sv;
}

static Val *parse_program(cstr src) {
  Parser p = { src, 0, strlen(src), 1, 0 };
  /* Skip leading shebang line (#!...) */
  if (p.len >= 2 && p.src[0] == '#' && p.src[1] == '!') {
    while (p.pos < p.len && p.src[p.pos] != '\n') p.pos++;
    if (p.pos < p.len && p.src[p.pos] == '\n') { p.pos++; p.line = 2; }
  }
  Val *prog = mkl();
  for (;;) {
    skip_ws(&p);
    if (p.pos >= p.len) break;
    Val *expr = parse_expr(&p);
    if (g_err) return V_NIL;
    lpush(prog, expr);
  }
  val_mark_ast_c(prog);
  return prog;
}

static Val *md_extract_blocks(cstr src, uz len) {
  Val *l = mkl();
  int in_block = 0;
  SB(buf);
  uz pos = 0;
  while (pos < len) {
    uz lstart = pos;
    while (pos < len && src[pos] != '\n') pos++;
    uz llen = pos - lstart;
    if (pos < len && src[pos] == '\n') pos++;
    if (llen > 0 && src[lstart + llen - 1] == '\r') llen--;
    cstr line = src + lstart;
    if (!in_block) {
      if ((llen == 8 && memcmp(line, "```shimu", 8) == 0) ||
        (llen > 8 && memcmp(line, "```shimu ", 9) == 0 && !memchr(line + 9, '`', llen - 9))) {
        in_block = 1;
        buf.len = 0;
        buf.data[0] = '\0';
      }
    } else {
      int is_close = 0;
      if (llen >= 3 && memcmp(line, "```", 3) == 0) {
        is_close = 1;
        for (uz ci = 3; ci < llen; ci++) {
          if (line[ci] != ' ' && line[ci] != '\t') { is_close = 0; break; }
        }
      }
      if (is_close) {
        lpush(l, mk_str_n(buf.data, buf.len));
        in_block = 0;
        buf.len = 0;
        buf.data[0] = '\0';
      } else {
        sb_n(&buf, line, llen);
        sb_c(&buf, '\n');
      }
    }
  }
  free(buf.data);
  return l;
}
