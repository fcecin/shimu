/* ============================================================================
 * src/host/shimu_host_posix.c — Native POSIX SYS 8: HOST_OP Bridge for shimu
 *
 * Links with shivm/core/shivm.c compiled with -DSHIVM_HOST_OP:
 *   cc -O2 -DSHIVM_HOST_OP shivm/core/shivm.c src/host/shimu_host_posix.c -o shimu-vm
 *
 * Keeps shivm/ 100% sealed and generic (zero shimu env vars or imports in shivm/)
 * while giving shimu.svm full native OS capabilities (fs, env, clock, csprng,
 * proc/run with timeout/cwd/env/stdin, DNS/TCP networking, and TTY).
 * ============================================================================ */

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <regex.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define SHIMU_HOP_SYS_INFO   1
#define SHIMU_HOP_ENV_GET    2
#define SHIMU_HOP_ENV_MUT    3
#define SHIMU_HOP_CLOCK      4
#define SHIMU_HOP_SLEEP      5
#define SHIMU_HOP_RANDOM     6
#define SHIMU_HOP_REGEX     16
#define SHIMU_HOP_REGEX_SUB 17

typedef struct { int used; regex_t re; } HpReSlot;
static HpReSlot g_hp_re[64];
static char *g_hp_re_subj = NULL;
static size_t g_hp_re_subj_len = 0;
#define SHIMU_HOP_FS_STAT    7
#define SHIMU_HOP_FS_DIR     8
#define SHIMU_HOP_FS_MUT     9
#define SHIMU_HOP_PROC       10
#define SHIMU_HOP_NET        11
#define SHIMU_HOP_TTY        12

static void hp_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xff); p[1] = (uint8_t)(v >> 8); }
static void hp_u32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xff); p[1] = (uint8_t)((v >> 8) & 0xff);
  p[2] = (uint8_t)((v >> 16) & 0xff); p[3] = (uint8_t)((v >> 24) & 0xff);
}
static void hp_u64(uint8_t *p, uint64_t v) { hp_u32(p, (uint32_t)v); hp_u32(p + 4, (uint32_t)(v >> 32)); }
static uint16_t hg_u16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t hg_u32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t hg_u64(const uint8_t *p) { return (uint64_t)hg_u32(p) | ((uint64_t)hg_u32(p + 4) << 32); }

static int hp_str(uint8_t *resp, int pos, int max, const char *s) {
  size_t l = s ? strlen(s) : 0;
  if (l > 65535) l = 65535;
  if (pos + 2 + (int)l > max) return -1;
  hp_u16(resp + pos, (uint16_t)l);
  if (l) memcpy(resp + pos + 2, s, l);
  return pos + 2 + (int)l;
}

static int hp_cstr(const uint8_t *src, int len, char *dst, size_t cap) {
  if (len < 0 || (size_t)len >= cap) return -1;
  for (int i = 0; i < len; i++) if (src[i] == 0) return -1;
  if (len) memcpy(dst, src, (size_t)len);
  dst[len] = '\0';
  return 0;
}

static int64_t hp_mono_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static int32_t hop_sys_info(uint8_t *resp, int32_t resp_max) {
  if (resp_max < 24) return -1;
  const char *os =
#if defined(__APPLE__)
    "macos";
#elif defined(__linux__)
    "linux";
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    "bsd";
#else
    "unix";
#endif
  const char *arch =
#if defined(__x86_64__) || defined(_M_X64)
    "x86_64";
#elif defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    "arm64";
#elif defined(__riscv) && (__riscv_xlen == 64)
    "riscv64";
#else
    "unknown";
#endif
  char hname[128];
  if (gethostname(hname, sizeof(hname) - 1) != 0) strcpy(hname, "localhost");
  hname[sizeof(hname) - 1] = '\0';
  long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
  if (ncpu < 1) ncpu = 1;
  hp_u32(resp + 0, (uint32_t)getpid());
  hp_u32(resp + 4, (uint32_t)ncpu);
  hp_u32(resp + 8, 15U); /* caps: exec | net | tty | fs */
  int pos = 12;
  pos = hp_str(resp, pos, resp_max, os); if (pos < 0) return -1;
  pos = hp_str(resp, pos, resp_max, arch); if (pos < 0) return -1;
  pos = hp_str(resp, pos, resp_max, hname); if (pos < 0) return -1;
  return (int32_t)pos;
}

static int32_t hop_proc_exec(const uint8_t *req, int32_t req_n, uint8_t *resp, int32_t resp_max) {
  if (req_n < 12 || req[0] != 0) return -1;
  int merge_err   = (req[1] & 1) != 0;
  int inherit_tty = (req[1] & 2) != 0;
  int has_cwd     = (req[1] & 4) != 0;
  uint32_t to_ms  = hg_u32(req + 2);
  uint16_t ac     = hg_u16(req + 6);
  int32_t p = 8;
  if (ac == 0 || ac > 4096) return -1;
  char **argv = (char **)calloc((size_t)ac + 1, sizeof(char *));
  if (!argv) return -1;
  for (uint16_t i = 0; i < ac; i++) {
    if (p + 4 > req_n) goto fail_argv;
    uint32_t l = hg_u32(req + p); p += 4;
    if (l > (uint32_t)(req_n - p)) goto fail_argv;
    argv[i] = (char *)malloc(l + 1);
    if (!argv[i]) goto fail_argv;
    if (l) memcpy(argv[i], req + p, l);
    argv[i][l] = '\0';
    p += (int32_t)l;
  }
  if (p + 2 > req_n) goto fail_argv;
  uint16_t ne = hg_u16(req + p); p += 2;
  char **ek = ne ? (char **)calloc(ne, sizeof(char *)) : NULL;
  char **ev = ne ? (char **)calloc(ne, sizeof(char *)) : NULL;
  for (uint16_t i = 0; i < ne; i++) {
    if (p + 2 > req_n) goto fail_env;
    uint16_t kl = hg_u16(req + p); p += 2;
    if (kl > (uint32_t)(req_n - p)) goto fail_env;
    ek[i] = (char *)malloc(kl + 1);
    if (!ek[i]) goto fail_env;
    if (kl) memcpy(ek[i], req + p, kl);
    ek[i][kl] = '\0'; p += kl;
    if (p + 4 > req_n) goto fail_env;
    uint32_t vl = hg_u32(req + p); p += 4;
    if (vl > (uint32_t)(req_n - p)) goto fail_env;
    ev[i] = (char *)malloc(vl + 1);
    if (!ev[i]) goto fail_env;
    if (vl) memcpy(ev[i], req + p, vl);
    ev[i][vl] = '\0'; p += (int32_t)vl;
  }
  char *cwd = NULL;
  if (has_cwd) {
    if (p + 2 > req_n) goto fail_env;
    uint16_t cl = hg_u16(req + p); p += 2;
    if (cl > (uint32_t)(req_n - p)) goto fail_env;
    cwd = (char *)malloc(cl + 1);
    if (!cwd) goto fail_env;
    if (cl) memcpy(cwd, req + p, cl);
    cwd[cl] = '\0'; p += cl;
  }
  if (p + 4 > req_n) goto fail_cwd;
  uint32_t in_len = hg_u32(req + p); p += 4;
  if (in_len > (uint32_t)(req_n - p)) goto fail_cwd;
  const uint8_t *in_data = req + p;

  int out_p[2] = { -1, -1 }, err_p[2] = { -1, -1 }, in_p[2] = { -1, -1 };
  if (!inherit_tty) {
    if (pipe(out_p) != 0) goto fail_cwd;
    if (!merge_err && pipe(err_p) != 0) { close(out_p[0]); close(out_p[1]); goto fail_cwd; }
  }
  if (in_len > 0 || !inherit_tty) {
    if (pipe(in_p) != 0) {
      if (out_p[0] >= 0) { close(out_p[0]); close(out_p[1]); }
      if (err_p[0] >= 0) { close(err_p[0]); close(err_p[1]); }
      goto fail_cwd;
    }
  }

  pid_t pid = fork();
  if (pid < 0) {
    if (out_p[0] >= 0) { close(out_p[0]); close(out_p[1]); }
    if (err_p[0] >= 0) { close(err_p[0]); close(err_p[1]); }
    if (in_p[0] >= 0) { close(in_p[0]); close(in_p[1]); }
    goto fail_cwd;
  }
  if (pid == 0) {
    if (in_p[0] >= 0) {
      close(in_p[1]);
      dup2(in_p[0], STDIN_FILENO);
      close(in_p[0]);
    }
    if (!inherit_tty) {
      close(out_p[0]);
      dup2(out_p[1], STDOUT_FILENO);
      if (merge_err) dup2(out_p[1], STDERR_FILENO);
      close(out_p[1]);
      if (!merge_err) {
        close(err_p[0]);
        dup2(err_p[1], STDERR_FILENO);
        close(err_p[1]);
      }
    }
    if (cwd && chdir(cwd) != 0) _exit(126);
    for (uint16_t i = 0; i < ne; i++) {
      if (ek[i][0] == '!') unsetenv(ek[i] + 1);
      else setenv(ek[i], ev[i], 1);
    }
    if (argv[0] && argv[0][0]) {
      execvp(argv[0], argv);
    } else {
      errno = ENOENT;
    }
    {
      int ee = errno ? errno : ENOENT;
      fprintf(stderr, "proc/run: exec failed for '%s': %s\n", argv[0] ? argv[0] : "", strerror(ee));
      fflush(stderr);
    }
    _exit(127);
  }

  if (in_p[0] >= 0) {
    close(in_p[0]);
    size_t sent = 0;
    while (sent < in_len) {
      ssize_t w = write(in_p[1], in_data + sent, in_len - sent);
      if (w < 0) { if (errno == EINTR) continue; break; }
      sent += (size_t)w;
    }
    close(in_p[1]);
  }
  if (!inherit_tty) {
    close(out_p[1]);
    if (!merge_err) close(err_p[1]);
  }

  uint8_t *ob = NULL, *eb = NULL;
  size_t ol = 0, ocap = 0, el = 0, ecap = 0;
  int timed_out = 0;
  int64_t deadline = to_ms ? (hp_mono_ms() + (int64_t)to_ms) : 0;

  if (!inherit_tty) {
    struct pollfd pfds[2];
    int nf = merge_err ? 1 : 2;
    pfds[0].fd = out_p[0]; pfds[0].events = POLLIN;
    pfds[1].fd = merge_err ? -1 : err_p[0]; pfds[1].events = POLLIN;
    int open_cnt = nf;
    uint8_t tmp[4096];
    while (open_cnt > 0) {
      int wms = -1;
      if (to_ms) {
        int64_t rem = deadline - hp_mono_ms();
        if (rem <= 0) { timed_out = 1; break; }
        wms = rem > 2147483647LL ? 2147483647 : (int)rem;
      }
      int pr = poll(pfds, (nfds_t)nf, wms);
      if (pr < 0) { if (errno == EINTR) continue; break; }
      if (pr == 0) { timed_out = 1; break; }
      for (int k = 0; k < nf; k++) {
        if (pfds[k].fd < 0) continue;
        if (pfds[k].revents & (POLLIN | POLLHUP | POLLERR)) {
          ssize_t rd = read(pfds[k].fd, tmp, sizeof(tmp));
          if (rd > 0) {
            uint8_t **bp = (k == 0) ? &ob : &eb;
            size_t *lp = (k == 0) ? &ol : &el;
            size_t *cp = (k == 0) ? &ocap : &ecap;
            if (*lp + (size_t)rd > *cp) {
              size_t nc = *cp ? *cp * 2 : 4096;
              while (nc < *lp + (size_t)rd) nc *= 2;
              uint8_t *nb = (uint8_t *)realloc(*bp, nc);
              if (nb) { *bp = nb; *cp = nc; }
            }
            if (*bp && *lp + (size_t)rd <= *cp) {
              memcpy(*bp + *lp, tmp, (size_t)rd);
              *lp += (size_t)rd;
            }
          } else if (rd < 0 && errno == EINTR) {
            continue;
          } else {
            close(pfds[k].fd);
            pfds[k].fd = -1;
            open_cnt--;
          }
        }
      }
    }
    if (pfds[0].fd >= 0) close(pfds[0].fd);
    if (nf > 1 && pfds[1].fd >= 0) close(pfds[1].fd);
  }

  int st = 0;
  if (timed_out) {
    kill(pid, SIGKILL);
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  } else if (to_ms) {
    for (;;) {
      pid_t wp = waitpid(pid, &st, WNOHANG);
      if (wp == pid) break;
      if (wp < 0 && errno != EINTR) break;
      if (hp_mono_ms() >= deadline) {
        timed_out = 1;
        kill(pid, SIGKILL);
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        break;
      }
      struct timespec sl = { 0, 5000000L };
      nanosleep(&sl, NULL);
    }
  } else {
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  }

  int rc = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 128);
  int32_t ret = -1;
  if (13 + ol + el <= (size_t)resp_max) {
    hp_u32(resp + 0, (uint32_t)rc);
    resp[4] = (uint8_t)(timed_out ? 1 : 0);
    hp_u32(resp + 5, (uint32_t)ol);
    if (ol) memcpy(resp + 9, ob, ol);
    hp_u32(resp + 9 + ol, (uint32_t)el);
    if (el) memcpy(resp + 13 + ol, eb, el);
    ret = (int32_t)(13 + ol + el);
  }
  free(ob); free(eb);
fail_cwd:
  free(cwd);
fail_env:
  if (ek) { for (uint16_t i = 0; i < ne; i++) free(ek[i]); free(ek); }
  if (ev) { for (uint16_t i = 0; i < ne; i++) free(ev[i]); free(ev); }
fail_argv:
  for (uint16_t i = 0; i < ac; i++) free(argv[i]);
  free(argv);
  return ret;
}

static int hp_connect_nb(const char *host, int port, int to_ms) {
  char pstr[16];
  snprintf(pstr, sizeof(pstr), "%d", port);
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, pstr, &hints, &res) != 0 || !res) return -1;
  int64_t dl = hp_mono_ms() + to_ms;
  int cfd = -1;
  for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
    int64_t rem = dl - hp_mono_ms();
    if (rem <= 0) break;
    int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd < 0) continue;
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
    if (r == 0) {
      if (fl >= 0) fcntl(fd, F_SETFL, fl);
      cfd = fd; break;
    }
    if (errno == EINPROGRESS) {
      struct pollfd pf = { fd, POLLOUT, 0 };
      if (poll(&pf, 1, (int)rem) > 0) {
        int soerr = 0; socklen_t slen = sizeof(soerr);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen) == 0 && soerr == 0) {
          if (fl >= 0) fcntl(fd, F_SETFL, fl);
          cfd = fd; break;
        }
      }
    }
    close(fd);
  }
  freeaddrinfo(res);
  return cfd;
}

int32_t shivm_host_op(int32_t op, const uint8_t *req, int32_t req_n, uint8_t *resp, int32_t resp_max) {
  switch (op) {
  case SHIMU_HOP_SYS_INFO:
    return hop_sys_info(resp, resp_max);

  case SHIMU_HOP_ENV_GET: {
    char key[1024];
    if (hp_cstr(req, req_n, key, sizeof(key)) != 0) return -1;
    const char *v = getenv(key);
    if (!v) return -1;
    size_t l = strlen(v);
    if ((int32_t)l > resp_max) return -1;
    if (l) memcpy(resp, v, l);
    return (int32_t)l;
  }

  case SHIMU_HOP_ENV_MUT: {
    if (req_n < 1) return -1;
    if (req[0] == 0) {
      if (req_n < 5) return -1;
      uint16_t kl = hg_u16(req + 1);
      if (3 + kl + 2 > req_n) return -1;
      uint16_t vl = hg_u16(req + 3 + kl);
      if (5 + kl + vl > req_n) return -1;
      char k[1024], v[4096];
      if (hp_cstr(req + 3, kl, k, sizeof(k)) != 0 || hp_cstr(req + 5 + kl, vl, v, sizeof(v)) != 0) return -1;
      setenv(k, v, 1);
      return 0;
    } else if (req[0] == 1) {
      if (req_n < 3) return -1;
      uint16_t kl = hg_u16(req + 1);
      char k[1024];
      if (3 + kl > req_n || hp_cstr(req + 3, kl, k, sizeof(k)) != 0) return -1;
      unsetenv(k);
      return 0;
    } else if (req[0] == 2) {
      int pos = 0;
      if (environ) {
        for (char **ep = environ; *ep; ep++) {
          const char *eq = strchr(*ep, '=');
          if (!eq || eq == *ep) continue;
          size_t kl = (size_t)(eq - *ep), vl = strlen(eq + 1);
          if (kl > 65535 || vl > 65535 || pos + 4 + (int)kl + (int)vl > resp_max) break;
          hp_u16(resp + pos, (uint16_t)kl); pos += 2;
          memcpy(resp + pos, *ep, kl); pos += (int)kl;
          hp_u16(resp + pos, (uint16_t)vl); pos += 2;
          memcpy(resp + pos, eq + 1, vl); pos += (int)vl;
        }
      }
      return (int32_t)pos;
    }
    return -1;
  }

  case SHIMU_HOP_CLOCK: {
    if (req_n < 4 || resp_max < 16) return -1;
    int cid = (int)hg_u32(req);
    struct timespec ts;
    if (clock_gettime(cid == 1 ? CLOCK_MONOTONIC : CLOCK_REALTIME, &ts) != 0) return -1;
    hp_u64(resp + 0, (uint64_t)ts.tv_sec);
    hp_u64(resp + 8, (uint64_t)ts.tv_nsec);
    return 16;
  }

  case SHIMU_HOP_SLEEP: {
    if (req_n < 16 || resp_max < 4) return -1;
    struct timespec ts;
    ts.tv_sec = (time_t)hg_u64(req + 0);
    ts.tv_nsec = (long)hg_u64(req + 8);
    int r = nanosleep(&ts, NULL);
    hp_u32(resp, (uint32_t)(r == 0 ? 0 : errno));
    return 4;
  }

  case SHIMU_HOP_RANDOM: {
    if (req_n < 4) return -1;
    uint32_t n = hg_u32(req);
    if (n > 256 || (int32_t)n > resp_max) return -1;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    size_t got = 0;
    while (got < n) {
      ssize_t r = read(fd, resp + got, n - got);
      if (r <= 0) { if (r < 0 && errno == EINTR) continue; close(fd); return -1; }
      got += (size_t)r;
    }
    close(fd);
    return (int32_t)n;
  }

  case SHIMU_HOP_FS_STAT: {
    if (req_n < 2 || resp_max < 48) return -1;
    char path[4096];
    if (hp_cstr(req + 1, req_n - 1, path, sizeof(path)) != 0) return -1;
    struct stat st;
    int rc = req[0] ? lstat(path, &st) : stat(path, &st);
    if (rc != 0) {
      hp_u32(resp + 0, (uint32_t)(errno ? errno : ENOENT));
      return 48;
    }
    hp_u32(resp + 0, 0);
    hp_u32(resp + 4, (uint32_t)st.st_mode);
    hp_u64(resp + 8, (uint64_t)st.st_size);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    hp_u64(resp + 16, (uint64_t)st.st_mtimespec.tv_sec);
    hp_u64(resp + 24, (uint64_t)st.st_mtimespec.tv_nsec);
#else
    hp_u64(resp + 16, (uint64_t)st.st_mtim.tv_sec);
    hp_u64(resp + 24, (uint64_t)st.st_mtim.tv_nsec);
#endif
    hp_u64(resp + 32, (uint64_t)st.st_ino);
    hp_u32(resp + 40, (uint32_t)st.st_uid);
    hp_u32(resp + 44, (uint32_t)st.st_gid);
    return 48;
  }

  case SHIMU_HOP_FS_DIR: {
    char path[4096];
    if (hp_cstr(req, req_n, path, sizeof(path)) != 0) return -1;
    DIR *d = opendir(path);
    if (!d) return -1;
    int pos = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      size_t nl = strlen(de->d_name);
      if (nl > 65535 || pos + 3 + (int)nl > resp_max) break;
      resp[pos] = (uint8_t)de->d_type;
      hp_u16(resp + pos + 1, (uint16_t)nl);
      memcpy(resp + pos + 3, de->d_name, nl);
      pos += 3 + (int)nl;
    }
    closedir(d);
    return (int32_t)pos;
  }

  case SHIMU_HOP_FS_MUT: {
    if (req_n < 1) return -1;
    uint8_t sub = req[0];
    if (sub == 8) { /* cwd */
      char cwd[4096];
      if (!getcwd(cwd, sizeof(cwd))) return -1;
      size_t l = strlen(cwd);
      if ((int32_t)l > resp_max) return -1;
      memcpy(resp, cwd, l);
      return (int32_t)l;
    }
    if (sub == 11) { /* statvfs: u8 sub=11, path -> u32 rc, u64 bsize, u64 blocks, u64 bfree, u64 bavail */
      if (req_n < 2 || resp_max < 36) return -1;
      char path[4096];
      if (hp_cstr(req + 1, req_n - 1, path, sizeof(path)) != 0) return -1;
      struct statvfs sv;
      if (statvfs(path, &sv) != 0) {
        hp_u32(resp, (uint32_t)(errno ? errno : ENOENT));
        return 36;
      }
      uint64_t bs = (uint64_t)(sv.f_frsize ? sv.f_frsize : sv.f_bsize);
      hp_u32(resp + 0, 0);
      hp_u64(resp + 4, bs);
      hp_u64(resp + 12, (uint64_t)sv.f_blocks);
      hp_u64(resp + 20, (uint64_t)sv.f_bfree);
      hp_u64(resp + 28, (uint64_t)sv.f_bavail);
      return 36;
    }
    if (sub == 12) { /* getuid/geteuid */
      if (resp_max < 8) return -1;
      hp_u32(resp + 0, (uint32_t)getuid());
      hp_u32(resp + 4, (uint32_t)geteuid());
      return 8;
    }
    if (sub == 13) { /* kill(pid, sig) */
      if (req_n < 9 || resp_max < 4) return -1;
      pid_t kpid = (pid_t)(int32_t)hg_u32(req + 1);
      int ksig = (int)(int32_t)hg_u32(req + 5);
      int rc = kill(kpid, ksig);
      hp_u32(resp, (uint32_t)(rc == 0 ? 0 : (errno ? errno : EPERM)));
      return 4;
    }
    if (sub == 3 || sub == 5) { /* rename / symlink */
      if (req_n < 5 || resp_max < 4) return -1;
      uint16_t al = hg_u16(req + 1);
      if (3 + al + 2 > req_n) return -1;
      uint16_t bl = hg_u16(req + 3 + al);
      if (5 + al + bl > req_n) return -1;
      char a[4096], b[4096];
      if (hp_cstr(req + 3, al, a, sizeof(a)) != 0 || hp_cstr(req + 5 + al, bl, b, sizeof(b)) != 0) return -1;
      int rc = (sub == 3) ? rename(a, b) : symlink(a, b);
      hp_u32(resp, (uint32_t)(rc == 0 ? 0 : (errno ? errno : EIO)));
      return 4;
    }
    if (sub == 7) { /* utime */
      if (req_n < 18 || resp_max < 4) return -1;
      struct timespec ts[2];
      ts[0].tv_sec = (time_t)hg_u64(req + 1); ts[0].tv_nsec = (long)hg_u64(req + 9);
      ts[1] = ts[0];
      char path[4096];
      if (hp_cstr(req + 17, req_n - 17, path, sizeof(path)) != 0) return -1;
      int rc = utimensat(AT_FDCWD, path, ts, 0);
      hp_u32(resp, (uint32_t)(rc == 0 ? 0 : (errno ? errno : EIO)));
      return 4;
    }
    if (req_n < 6) return -1;
    uint32_t arg = hg_u32(req + 1);
    char path[4096];
    if (hp_cstr(req + 5, req_n - 5, path, sizeof(path)) != 0) return -1;
    if (sub == 6) { /* readlink */
      ssize_t n = readlink(path, (char *)resp, (size_t)resp_max);
      return n < 0 ? -1 : (int32_t)n;
    }
    if (resp_max < 4) return -1;
    int rc = -1;
    if (sub == 0) rc = mkdir(path, (mode_t)arg);
    else if (sub == 1) rc = rmdir(path);
    else if (sub == 2) rc = unlink(path);
    else if (sub == 4) rc = chmod(path, (mode_t)arg);
    else if (sub == 9) rc = chdir(path);
    else if (sub == 10) rc = access(path, (int)arg);
    hp_u32(resp, (uint32_t)(rc == 0 ? 0 : (errno ? errno : EIO)));
    return 4;
  }

  case SHIMU_HOP_PROC:
    return hop_proc_exec(req, req_n, resp, resp_max);

  case SHIMU_HOP_NET: {
    if (req_n < 1) return -1;
    if (req[0] == 0) { /* dns */
      char host[1024];
      if (hp_cstr(req + 1, req_n - 1, host, sizeof(host)) != 0) return -1;
      struct addrinfo hints, *res = NULL;
      memset(&hints, 0, sizeof(hints));
      hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
      if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return -1;
      int pos = 0;
      for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        char ib[INET6_ADDRSTRLEN];
        const char *r = NULL;
        if (ai->ai_family == AF_INET) r = inet_ntop(AF_INET, &((struct sockaddr_in *)ai->ai_addr)->sin_addr, ib, sizeof(ib));
        else if (ai->ai_family == AF_INET6) r = inet_ntop(AF_INET6, &((struct sockaddr_in6 *)ai->ai_addr)->sin6_addr, ib, sizeof(ib));
        if (!r) continue;
        size_t l = strlen(r);
        if (pos + (int)l + 1 > resp_max) break;
        memcpy(resp + pos, r, l); resp[pos + l] = '\n'; pos += (int)l + 1;
      }
      freeaddrinfo(res);
      return (int32_t)pos;
    } else if (req[0] == 1) { /* port_open */
      if (req_n < 10 || resp_max < 4) return -1;
      int port = (int)hg_u32(req + 1), to = (int)hg_u32(req + 5);
      char host[1024];
      if (hp_cstr(req + 9, req_n - 9, host, sizeof(host)) != 0) return -1;
      int fd = hp_connect_nb(host, port, to);
      if (fd >= 0) close(fd);
      hp_u32(resp, (uint32_t)(fd >= 0 ? 1 : 0));
      return 4;
    } else if (req[0] == 2) { /* tcp_req */
      if (req_n < 11 || resp_max < 1) return -1;
      int port = (int)hg_u32(req + 1), to = (int)hg_u32(req + 5);
      uint16_t hl = hg_u16(req + 9);
      if (11 + hl > req_n) return -1;
      char host[1024];
      if (hp_cstr(req + 11, hl, host, sizeof(host)) != 0) return -1;
      const uint8_t *pl = req + 11 + hl;
      int32_t plen = req_n - 11 - (int32_t)hl;
      int fd = hp_connect_nb(host, port, to);
      if (fd < 0) { resp[0] = 0; return 1; }
      int32_t sent = 0;
      while (sent < plen) {
        ssize_t w = send(fd, pl + sent, (size_t)(plen - sent), 0);
        if (w <= 0) break;
        sent += (int32_t)w;
      }
      shutdown(fd, SHUT_WR);
      resp[0] = 1;
      int32_t pos = 1;
      int64_t dl = hp_mono_ms() + to;
      while (pos < resp_max) {
        int64_t rem = dl - hp_mono_ms();
        if (rem <= 0) break;
        struct pollfd pf = { fd, POLLIN, 0 };
        if (poll(&pf, 1, (int)rem) <= 0) break;
        ssize_t r = recv(fd, resp + pos, (size_t)(resp_max - pos), 0);
        if (r <= 0) break;
        pos += (int32_t)r;
      }
      close(fd);
      return pos;
    }
    return -1;
  }

  case SHIMU_HOP_TTY: {
    if (req_n < 1) return -1;
    if (req[0] == 0 && req_n >= 5 && resp_max >= 4) {
      int fd = (int)hg_u32(req + 1);
      hp_u32(resp, (uint32_t)(isatty(fd) ? 1 : 0));
      return 4;
    } else if (req[0] == 1 && resp_max >= 8) {
      struct winsize ws;
      int fds[3] = { 1, 2, 0 };
      for (int i = 0; i < 3; i++) {
        if (isatty(fds[i]) && ioctl(fds[i], TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
          hp_u32(resp + 0, (uint32_t)ws.ws_row);
          hp_u32(resp + 4, (uint32_t)ws.ws_col);
          return 8;
        }
      }
      return -1;
    } else if (req[0] == 2 && req_n >= 9 && resp_max >= 8) { /* poll stdin: u8 sub=2, i32 fd, i32 timeout_ms -> i32 rc, u32 revents */
      int fd = (int)hg_u32(req + 1);
      int to = (int)hg_u32(req + 5);
      if (fd != 0) return -1;
      struct pollfd pf = { STDIN_FILENO, POLLIN, 0 };
      int pr = poll(&pf, 1, to);
      hp_u32(resp + 0, (uint32_t)(pr < 0 ? -1 : pr));
      uint32_t rv = 0;
      if (pf.revents & POLLIN)  rv |= 1U;
      if (pf.revents & POLLERR) rv |= 8U;
      if (pf.revents & POLLHUP) rv |= 16U;
      if (pf.revents & POLLNVAL) rv |= 32U;
      hp_u32(resp + 4, rv);
      return 8;
    }
    return -1;
  }

  case SHIMU_HOP_REGEX: {
    if (req_n < 1) return -1;
    uint8_t sub = req[0];
    if (sub == 0) { /* regcomp: u8 sub=0, u32 cflags, pat_bytes -> u32 rc, u32 handle, [err_str] */
      if (req_n < 5 || resp_max < 8) return -1;
      uint32_t cf = hg_u32(req + 1);
      int rcflags = REG_EXTENDED;
      if (cf & 2U) rcflags |= REG_ICASE;
      if (cf & 4U) rcflags |= REG_NEWLINE;
      if (cf & 8U) rcflags |= REG_NOSUB;
      size_t pl = (size_t)(req_n - 5);
      char *pat = (char *)malloc(pl + 1);
      if (!pat) return -1;
      if (pl) memcpy(pat, req + 5, pl);
      pat[pl] = '\0';
      int slot = -1;
      for (int i = 0; i < 64; i++) if (!g_hp_re[i].used) { slot = i; break; }
      if (slot < 0) { free(pat); return -1; }
      int rc = regcomp(&g_hp_re[slot].re, pat, rcflags);
      free(pat);
      if (rc == 0) {
        g_hp_re[slot].used = 1;
        hp_u32(resp + 0, 0);
        hp_u32(resp + 4, (uint32_t)(slot + 1));
        return 8;
      }
      char ebuf[256];
      size_t el = regerror(rc, &g_hp_re[slot].re, ebuf, sizeof(ebuf));
      size_t copy_n = strlen(ebuf);
      (void)el;
      if ((int32_t)(8 + copy_n) > resp_max) copy_n = (size_t)(resp_max - 8);
      hp_u32(resp + 0, (uint32_t)rc);
      hp_u32(resp + 4, 0);
      if (copy_n) memcpy(resp + 8, ebuf, copy_n);
      return (int32_t)(8 + copy_n);
    } else if (sub == 1 || sub == 4) { /* regexec: sub=1 inline str, sub=4 cached subject from op 17 */
      if (req_n < 21 || resp_max < 4) return -1;
      uint32_t h = hg_u32(req + 1), ef = hg_u32(req + 5), nm = hg_u32(req + 9);
      int32_t in_so = (int32_t)hg_u32(req + 13), in_eo = (int32_t)hg_u32(req + 17);
      if (h < 1 || h > 64 || !g_hp_re[h - 1].used) return -1;
      if (nm > 64) nm = 64;
      int refl = 0;
      if (ef & 1U) refl |= REG_NOTBOL;
      if (ef & 2U) refl |= REG_NOTEOL;
#ifdef REG_STARTEND
      if (ef & 4U) refl |= REG_STARTEND;
#endif
      const char *subj = NULL;
      char *owned = NULL;
      if (sub == 4) {
        if (!g_hp_re_subj) return -1;
        subj = g_hp_re_subj;
        if (in_so < 0 || in_eo < in_so || (size_t)in_eo > g_hp_re_subj_len) return -1;
      } else {
        size_t sl = (size_t)(req_n - 21);
        owned = (char *)malloc(sl + 1);
        if (!owned) return -1;
        if (sl) memcpy(owned, req + 21, sl);
        owned[sl] = '\0';
        subj = owned;
      }
      regmatch_t pm[64];
      memset(pm, 0, sizeof(pm));
      if (ef & 4U) {
        pm[0].rm_so = (regoff_t)in_so;
        pm[0].rm_eo = (regoff_t)in_eo;
      }
      int rc = regexec(&g_hp_re[h - 1].re, subj, (size_t)(nm ? nm : ((ef & 4U) ? 1 : 0)), (nm || (ef & 4U)) ? pm : NULL, refl);
      free(owned);
      if (rc != 0) { hp_u32(resp, 1); return 4; }
      if ((int32_t)(4 + nm * 8) > resp_max) return -1;
      hp_u32(resp, 0);
      for (uint32_t i = 0; i < nm; i++) {
        hp_u32(resp + 4 + i * 8, (uint32_t)(int32_t)pm[i].rm_so);
        hp_u32(resp + 8 + i * 8, (uint32_t)(int32_t)pm[i].rm_eo);
      }
      return (int32_t)(4 + nm * 8);
    } else if (sub == 2) { /* regfree: u8 sub=2, u32 handle */
      if (req_n < 5) return -1;
      uint32_t h = hg_u32(req + 1);
      if (h >= 1 && h <= 64 && g_hp_re[h - 1].used) {
        regfree(&g_hp_re[h - 1].re);
        g_hp_re[h - 1].used = 0;
      }
      return 0;
    }
    return -1;
  }

  case SHIMU_HOP_REGEX_SUB: { /* bind subject string once (zero-copy in guest) */
    char *ns = (char *)malloc((size_t)req_n + 1);
    if (!ns) return -1;
    if (req_n > 0) memcpy(ns, req, (size_t)req_n);
    ns[req_n] = '\0';
    free(g_hp_re_subj);
    g_hp_re_subj = ns;
    g_hp_re_subj_len = (size_t)req_n;
    return 0;
  }

  default:
    return -1;
  }
}
