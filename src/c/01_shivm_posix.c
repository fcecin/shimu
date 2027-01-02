/* @doc-c-module shivm/0 POSIX & SYS 8 Host Bridge + Pure-C POSIX ERE Regex | Compiles only on --target shivm. */
#if defined(__shivm__)

/* ---- Raw shivm/0 runtime intrinsics (provided by s2_shivm.c / s2_shivm_rt.c) ---- */
extern int __shivm_sys3(const char *p, int pn, void *dst, int maxn);
extern int __shivm_sys4(const char *p, int pn, const void *src, int n);
extern int __shivm_sys8(int op, const void *req, int req_n, void *resp, int resp_max);
extern int _sv_fd_open(const char *path, int oflags);
extern int _sv_fd_close(int fd);
extern int _sv_fd_read(int fd, void *buf, unsigned int n);
extern int _sv_fd_write(int fd, const void *buf, unsigned int n);
extern long long _sv_fd_lseek(int fd, long long off, int w);
extern int _sv_fd_len(int fd);

/* ---- SYS 8: HOST_OP Wire Protocol Opcodes (1..16) ---- */
#define SHIMU_HOP_SYS_INFO   1
#define SHIMU_HOP_ENV_GET    2
#define SHIMU_HOP_ENV_MUT    3  /* sub: 0=set, 1=unset, 2=all */
#define SHIMU_HOP_CLOCK      4  /* req: i32 clk_id -> resp: i64 sec, i64 nsec */
#define SHIMU_HOP_SLEEP      5  /* req: i64 sec, i64 nsec -> resp: i32 rc */
#define SHIMU_HOP_RANDOM     6  /* req: i32 n -> resp: n bytes */
#define SHIMU_HOP_FS_STAT    7  /* req: u8 lstat, path -> resp: i32 rc, u32 mode, i64 size, i64 mtime_s, i64 mtime_ns, u64 ino, u32 uid, u32 gid */
#define SHIMU_HOP_FS_DIR     8  /* req: path -> resp: [u8 dtype, u16 nlen, name...] */
#define SHIMU_HOP_FS_MUT     9  /* sub: 0=mkdir,1=rmdir,2=unlink,3=rename,4=chmod,5=symlink,6=readlink,7=utime,8=cwd,9=chdir,10=access */
#define SHIMU_HOP_PROC       10 /* sub: 0=exec_capture,1=spawn,2=wait,3=kill,4=read,5=write,6=close,7=poll */
#define SHIMU_HOP_NET        11 /* sub: 0=dns,1=connect,2=listen,3=accept,4=send,5=recv,6=close,7=poll,8=getsockname,9=shutdown */
#define SHIMU_HOP_TTY        12 /* sub: 0=isatty,1=winsz,2=raw_on,3=raw_off */
#define SHIMU_HOP_GUI        13 /* sub: 0=present */
#define SHIMU_HOP_AUDIO      14 /* sub: 0=open,1=write,2=close */
#define SHIMU_HOP_HOST_CALL  15 /* req: u32 plen, u32 clen, u32 alen, port, cmd, arg_json -> resp: u8 ok, out_bytes */
#define SHIMU_HOP_SIG        16 /* sub: 0=poll_pending,1=install */

static void sv_put_u16(unsigned char *p, unsigned int v) {
  p[0] = (unsigned char)(v & 255U);
  p[1] = (unsigned char)((v >> 8) & 255U);
}
static void sv_put_u32(unsigned char *p, unsigned int v) {
  p[0] = (unsigned char)(v & 255U);
  p[1] = (unsigned char)((v >> 8) & 255U);
  p[2] = (unsigned char)((v >> 16) & 255U);
  p[3] = (unsigned char)((v >> 24) & 255U);
}
static void sv_put_u64(unsigned char *p, unsigned long long v) {
  sv_put_u32(p, (unsigned int)(v & 0xFFFFFFFFULL));
  sv_put_u32(p + 4, (unsigned int)(v >> 32));
}
static unsigned int sv_get_u16(const unsigned char *p) {
  return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}
static unsigned int sv_get_u32(const unsigned char *p) {
  return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
         ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}
static unsigned long long sv_get_u64(const unsigned char *p) {
  return (unsigned long long)sv_get_u32(p) | ((unsigned long long)sv_get_u32(p + 4) << 32);
}

/* ---- Host info probe (populated once at startup if SYS 8 is attached) ---- */
static int g_sv_host_probed = 0;
static int g_sv_has_host = 0;
static char g_sv_host_os[32] = "shivm";
static char g_sv_host_arch[32] = "shivm0";
static char g_sv_host_name[128] = "shivm";
static int  g_sv_host_pid = 1;
static int  g_sv_host_ncpu = 1;
static int  g_sv_host_caps = 0; /* bit 0=exec, bit 1=net, bit 2=tty, bit 3=fs */

static void shimu_sv_probe_host(void) {
  if (g_sv_host_probed) return;
  g_sv_host_probed = 1;
  unsigned char req[4] = { 0, 0, 0, 0 };
  unsigned char resp[256];
  int n = __shivm_sys8(SHIMU_HOP_SYS_INFO, req, 0, resp, (int)sizeof(resp));
  if (n >= 16) {
    g_sv_has_host = 1;
    g_sv_host_pid = (int)sv_get_u32(resp + 0);
    g_sv_host_ncpu = (int)sv_get_u32(resp + 4);
    if (g_sv_host_ncpu < 1) g_sv_host_ncpu = 1;
    g_sv_host_caps = (int)sv_get_u32(resp + 8);
    int pos = 12;
    if (pos + 2 <= n) {
      int l = (int)sv_get_u16(resp + pos); pos += 2;
      if (l > 0 && pos + l <= n) {
        int c = l < (int)sizeof(g_sv_host_os) - 1 ? l : (int)sizeof(g_sv_host_os) - 1;
        memcpy(g_sv_host_os, resp + pos, (size_t)c); g_sv_host_os[c] = '\0';
      }
      pos += l;
    }
    if (pos + 2 <= n) {
      int l = (int)sv_get_u16(resp + pos); pos += 2;
      if (l > 0 && pos + l <= n) {
        int c = l < (int)sizeof(g_sv_host_arch) - 1 ? l : (int)sizeof(g_sv_host_arch) - 1;
        memcpy(g_sv_host_arch, resp + pos, (size_t)c); g_sv_host_arch[c] = '\0';
      }
      pos += l;
    }
    if (pos + 2 <= n) {
      int l = (int)sv_get_u16(resp + pos); pos += 2;
      if (l > 0 && pos + l <= n) {
        int c = l < (int)sizeof(g_sv_host_name) - 1 ? l : (int)sizeof(g_sv_host_name) - 1;
        memcpy(g_sv_host_name, resp + pos, (size_t)c); g_sv_host_name[c] = '\0';
      }
    }
  }
}

pid_t shimu_sv_getpid(void) {
  shimu_sv_probe_host();
  return (pid_t)g_sv_host_pid;
}

int shimu_sv_kill(pid_t pid, int sig) {
  unsigned char req[9], resp[4];
  req[0] = 13;
  sv_put_u32(req + 1, (unsigned int)(int)pid);
  sv_put_u32(req + 5, (unsigned int)sig);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, 9, resp, 4);
  if (n < 4) { errno = ENOSYS; return -1; }
  unsigned int e = sv_get_u32(resp);
  if (e != 0) { errno = (int)e; return -1; }
  return 0;
}

int shimu_sv_gethostname(char *b, size_t n) {
  shimu_sv_probe_host();
  if (b && n > 0) {
    size_t l = strlen(g_sv_host_name);
    if (l >= n) l = n - 1;
    memcpy(b, g_sv_host_name, l);
    b[l] = '\0';
  }
  return 0;
}

/* Pack & invoke SHIMU_HOP_PROC sub=0 (exec_capture):
 * req: u8 sub=0, u8 flags (bit0=merge_err, bit1=inherit_tty, bit2=has_cwd),
 *      u32 timeout_ms, u16 argc, [u32 len, bytes]*argc,
 *      u16 nenv, [u16 kl, k, u32 vl_or_ffff_unset, v]*nenv,
 *      [u16 cwdlen, cwd if has_cwd], u32 in_len, in_bytes
 * resp: i32 rc, u8 timed_out, u32 out_len, out_bytes, u32 err_len, err_bytes */
static int shimu_sv_proc_exec(char *const argv[], const char *const env_pairs[],
                              const char *cwd, const char *in_data, size_t in_len,
                              long long timeout_ms, int merge_err, int inherit_tty,
                              char **out_ptr, size_t *out_len,
                              char **err_ptr, size_t *err_len,
                              int *exit_code, int *timed_out) {
  int ac = 0, ne = 0;
  size_t req_sz = 16;
  while (argv && argv[ac]) { req_sz += 4 + strlen(argv[ac]); ac++; }
  if (env_pairs) {
    for (int i = 0; env_pairs[i] && env_pairs[i + 1]; i += 2) {
      req_sz += 6 + strlen(env_pairs[i]) + strlen(env_pairs[i + 1]);
      ne++;
    }
  }
  if (cwd) req_sz += 2 + strlen(cwd);
  req_sz += 4 + (in_data ? in_len : 0);
  unsigned char *req = (unsigned char *)malloc(req_sz + 16);
  if (!req) return -1;
  size_t p = 0;
  req[p++] = 0; /* sub=0 exec_capture */
  req[p++] = (unsigned char)((merge_err ? 1 : 0) | (inherit_tty ? 2 : 0) | (cwd ? 4 : 0));
  sv_put_u32(req + p, timeout_ms > 0 ? (unsigned int)timeout_ms : 0U); p += 4;
  sv_put_u16(req + p, (unsigned int)ac); p += 2;
  for (int i = 0; i < ac; i++) {
    size_t l = strlen(argv[i]);
    sv_put_u32(req + p, (unsigned int)l); p += 4;
    memcpy(req + p, argv[i], l); p += l;
  }
  sv_put_u16(req + p, (unsigned int)ne); p += 2;
  if (env_pairs) {
    for (int i = 0; env_pairs[i] && env_pairs[i + 1]; i += 2) {
      size_t kl = strlen(env_pairs[i]), vl = strlen(env_pairs[i + 1]);
      sv_put_u16(req + p, (unsigned int)kl); p += 2;
      memcpy(req + p, env_pairs[i], kl); p += kl;
      sv_put_u32(req + p, (unsigned int)vl); p += 4;
      memcpy(req + p, env_pairs[i + 1], vl); p += vl;
    }
  }
  if (cwd) {
    size_t cl = strlen(cwd);
    sv_put_u16(req + p, (unsigned int)cl); p += 2;
    memcpy(req + p, cwd, cl); p += cl;
  }
  sv_put_u32(req + p, in_data ? (unsigned int)in_len : 0U); p += 4;
  if (in_data && in_len > 0) { memcpy(req + p, in_data, in_len); p += in_len; }

  int rcap = 4 * 1024 * 1024;
  unsigned char *resp = (unsigned char *)malloc((size_t)rcap);
  if (!resp) { free(req); return -1; }
  int n = __shivm_sys8(SHIMU_HOP_PROC, req, (int)p, resp, rcap);
  free(req);
  if (n < 13) { free(resp); return -1; }
  int rc = (int)sv_get_u32(resp + 0);
  int to = resp[4] ? 1 : 0;
  unsigned int ol = sv_get_u32(resp + 5);
  if (9 + (int)ol + 4 > n) { free(resp); return -1; }
  unsigned int el = sv_get_u32(resp + 9 + ol);
  if (13 + (int)ol + (int)el > n) { free(resp); return -1; }
  if (exit_code) *exit_code = rc;
  if (timed_out) *timed_out = to;
  if (out_ptr) {
    char *ob = (char *)malloc(ol + 1);
    if (ob) { if (ol) memcpy(ob, resp + 9, ol); ob[ol] = '\0'; }
    *out_ptr = ob;
  }
  if (out_len) *out_len = ol;
  if (err_ptr) {
    char *eb = (char *)malloc(el + 1);
    if (eb) { if (el) memcpy(eb, resp + 13 + ol, el); eb[el] = '\0'; }
    *err_ptr = eb;
  }
  if (err_len) *err_len = el;
  free(resp);
  return 0;
}

static int shimu_sv_tty_size(int *rows, int *cols) {
  unsigned char req[1] = { 1 }; /* sub=winsz */
  unsigned char resp[8];
  int n = __shivm_sys8(SHIMU_HOP_TTY, req, 1, resp, 8);
  if (n >= 8) {
    if (rows) *rows = (int)sv_get_u32(resp + 0);
    if (cols) *cols = (int)sv_get_u32(resp + 4);
    return 0;
  }
  return -1;
}

static int shimu_sv_net_dns(const char *host, char *out_buf, int out_cap) {
  size_t hl = strlen(host);
  if (hl >= 1000) return -1;
  unsigned char req[1024];
  req[0] = 0; /* sub=dns */
  memcpy(req + 1, host, hl);
  return __shivm_sys8(SHIMU_HOP_NET, req, (int)(hl + 1), out_buf, out_cap);
}

static int shimu_sv_net_port_open(const char *host, int port, int to_ms) {
  size_t hl = strlen(host);
  if (hl >= 1000) return -1;
  unsigned char req[1024], resp[4];
  req[0] = 1; /* sub=port_open */
  sv_put_u32(req + 1, (unsigned int)port);
  sv_put_u32(req + 5, (unsigned int)to_ms);
  memcpy(req + 9, host, hl);
  int n = __shivm_sys8(SHIMU_HOP_NET, req, (int)(hl + 9), resp, 4);
  if (n >= 4) return (int)sv_get_u32(resp);
  return -1;
}

static int shimu_sv_net_tcp_req(const char *host, int port, const char *payload, size_t plen,
                                int to_ms, char **resp_out, size_t *resp_len) {
  size_t hl = strlen(host);
  size_t req_sz = 11 + hl + plen;
  unsigned char *req = (unsigned char *)malloc(req_sz);
  if (!req) return -1;
  req[0] = 2; /* sub=tcp_req */
  sv_put_u32(req + 1, (unsigned int)port);
  sv_put_u32(req + 5, (unsigned int)to_ms);
  sv_put_u16(req + 9, (unsigned int)hl);
  memcpy(req + 11, host, hl);
  if (plen) memcpy(req + 11 + hl, payload, plen);
  int rcap = 4 * 1024 * 1024;
  unsigned char *resp = (unsigned char *)malloc((size_t)rcap);
  if (!resp) { free(req); return -1; }
  int n = __shivm_sys8(SHIMU_HOP_NET, req, (int)req_sz, resp, rcap);
  free(req);
  if (n < 1 || resp[0] == 0) { free(resp); return -1; }
  size_t rl = (size_t)(n - 1);
  char *out = (char *)malloc(rl + 1);
  if (!out) { free(resp); return -1; }
  if (rl) memcpy(out, resp + 1, rl);
  out[rl] = '\0';
  free(resp);
  if (resp_out) *resp_out = out;
  if (resp_len) *resp_len = rl;
  return 0;
}

/* ---- POSIX File Descriptors over SYS 0..4 (+ SYS 8 hooks) ---- */
int open(const char *path, int flags, ...) {
  if (!path || !*path) { errno = ENOENT; return -1; }
  int fd = _sv_fd_open(path, flags);
  if (fd < 0) errno = ENOENT;
  return fd;
}
int close(int fd) { return _sv_fd_close(fd); }
ssize_t read(int fd, void *buf, size_t n) { return (ssize_t)_sv_fd_read(fd, buf, (unsigned int)n); }
ssize_t write(int fd, const void *buf, size_t n) { return (ssize_t)_sv_fd_write(fd, buf, (unsigned int)n); }
off_t lseek(int fd, off_t off, int w) { return (off_t)_sv_fd_lseek(fd, (long long)off, w); }

int fcntl(int fd, int cmd, ...) { (void)fd; (void)cmd; return 0; }

int isatty(int fd) {
  unsigned char req[5], resp[4];
  req[0] = 0; sv_put_u32(req + 1, (unsigned int)fd);
  int n = __shivm_sys8(SHIMU_HOP_TTY, req, 5, resp, 4);
  if (n >= 4) return (int)sv_get_u32(resp);
  return 0;
}

int poll(struct pollfd *fds, nfds_t nfds, int timeout) {
  if (fds && nfds == 1 && fds[0].fd == STDIN_FILENO) {
    unsigned char req[9], resp[8];
    req[0] = 2;
    sv_put_u32(req + 1, 0U);
    sv_put_u32(req + 5, (unsigned int)timeout);
    int n = __shivm_sys8(SHIMU_HOP_TTY, req, 9, resp, 8);
    if (n >= 8) {
      int pr = (int)sv_get_u32(resp + 0);
      unsigned int rv = sv_get_u32(resp + 4);
      fds[0].revents = 0;
      if (rv & 1U)  fds[0].revents |= POLLIN;
      if (rv & 8U)  fds[0].revents |= POLLERR;
      if (rv & 16U) fds[0].revents |= POLLHUP;
      if (rv & 32U) fds[0].revents |= POLLNVAL;
      if (pr < 0) { errno = EINTR; return -1; }
      return pr;
    }
  }
  errno = ENOSYS;
  return -1;
}

/* ---- Filesystem stat / lstat / fstat / access / dir / mut ---- */
static int sv_stat_impl(const char *path, struct stat *st, int is_lstat) {
  if (!path || !*path) { errno = ENOENT; return -1; }
  size_t plen = strlen(path);
  if (plen < 4000) {
    unsigned char req[4096], resp[64];
    req[0] = (unsigned char)(is_lstat ? 1 : 0);
    memcpy(req + 1, path, plen);
    int n = __shivm_sys8(SHIMU_HOP_FS_STAT, req, (int)(plen + 1), resp, (int)sizeof(resp));
    if (n >= 44) {
      int rc = (int)sv_get_u32(resp + 0);
      if (rc != 0) { errno = rc > 0 ? rc : ENOENT; return -1; }
      if (st) {
        memset(st, 0, sizeof(*st));
        st->st_mode = (mode_t)sv_get_u32(resp + 4);
        st->st_size = (off_t)sv_get_u64(resp + 8);
        st->st_mtim.tv_sec  = (time_t)sv_get_u64(resp + 16);
        st->st_mtim.tv_nsec = (long)sv_get_u64(resp + 24);
        st->st_atim = st->st_mtim;
        st->st_ctim = st->st_mtim;
        st->st_ino  = (ino_t)sv_get_u64(resp + 32);
        st->st_uid  = (uid_t)sv_get_u32(resp + 40);
        if (n >= 48) st->st_gid = (gid_t)sv_get_u32(resp + 44);
        st->st_nlink = 1;
        st->st_blksize = 4096;
      }
      return 0;
    }
  }
  /* Bare shivm fallback (no SYS 8 host): probe regular file via SYS 3 READ_FILE */
  unsigned char tmp[1];
  int probe = __shivm_sys3(path, (int)plen, tmp, 0);
  if (probe < 0) { errno = ENOENT; return -1; }
  if (st) {
    memset(st, 0, sizeof(*st));
    st->st_mode = (mode_t)(S_IFREG | 0644);
    st->st_nlink = 1;
    st->st_blksize = 4096;
    /* Determine file size cleanly */
    FILE *f = fopen(path, "rb");
    if (f) {
      fseek(f, 0, SEEK_END);
      long sz = ftell(f);
      if (sz >= 0) st->st_size = (off_t)sz;
      fclose(f);
    }
  }
  return 0;
}

int stat(const char *path, struct stat *st) { return sv_stat_impl(path, st, 0); }
int lstat(const char *path, struct stat *st) { return sv_stat_impl(path, st, 1); }

int fstat(int fd, struct stat *st) {
  int sz = _sv_fd_len(fd);
  if (sz < 0) {
    if (fd >= 0 && fd <= 2) {
      if (st) { memset(st, 0, sizeof(*st)); st->st_mode = (mode_t)(S_IFCHR | 0666); }
      return 0;
    }
    errno = EBADF;
    return -1;
  }
  if (st) {
    memset(st, 0, sizeof(*st));
    st->st_mode = (mode_t)(S_IFREG | 0644);
    st->st_size = (off_t)sz;
    st->st_nlink = 1;
    st->st_blksize = 4096;
  }
  return 0;
}

int access(const char *path, int mode) {
  if (!path || !*path) { errno = ENOENT; return -1; }
  size_t plen = strlen(path);
  if (plen < 4000) {
    unsigned char req[4096], resp[8];
    req[0] = 10; /* sub=access */
    sv_put_u32(req + 1, (unsigned int)mode);
    memcpy(req + 5, path, plen);
    int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(plen + 5), resp, 8);
    if (n >= 4) {
      int rc = (int)sv_get_u32(resp);
      if (rc == 0) return 0;
      errno = rc > 0 ? rc : EACCES;
      return -1;
    }
  }
  struct stat st;
  return stat(path, &st);
}

int shimu_host_chmod(int fd, const char *path, size_t len, int mode) {
  (void)fd;
  if (!path || len == 0 || len > 4000) return ENOENT;
  unsigned char req[4096], resp[8];
  req[0] = 4; /* sub=chmod */
  sv_put_u32(req + 1, (unsigned int)mode);
  memcpy(req + 5, path, len);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(len + 5), resp, 8);
  if (n >= 4) return (int)sv_get_u32(resp);
  return 0; /* no-op on bare shivm */
}
int chmod(const char *p, mode_t m) {
  int e = shimu_host_chmod(-1, p, p ? strlen(p) : 0, (int)m);
  if (e) { errno = e; return -1; }
  return 0;
}
int fchmod(int fd, mode_t m) { (void)fd; (void)m; return 0; }

static int sv_fs_mut_path1(unsigned char sub, const char *path, unsigned int arg) {
  if (!path || !*path) { errno = ENOENT; return -1; }
  size_t plen = strlen(path);
  if (plen >= 4000) { errno = ENAMETOOLONG; return -1; }
  unsigned char req[4096], resp[8];
  req[0] = sub;
  sv_put_u32(req + 1, arg);
  memcpy(req + 5, path, plen);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(plen + 5), resp, 8);
  if (n >= 4) {
    int rc = (int)sv_get_u32(resp);
    if (rc == 0) return 0;
    errno = rc > 0 ? rc : EIO;
    return -1;
  }
  errno = ENOSYS;
  return -1;
}

static int sv_fs_mut_path2(unsigned char sub, const char *a, const char *b) {
  if (!a || !b || !*a || !*b) { errno = ENOENT; return -1; }
  size_t al = strlen(a), bl = strlen(b);
  if (al + bl + 8 >= 4096) { errno = ENAMETOOLONG; return -1; }
  unsigned char req[4096], resp[8];
  req[0] = sub;
  sv_put_u16(req + 1, (unsigned int)al);
  memcpy(req + 3, a, al);
  sv_put_u16(req + 3 + al, (unsigned int)bl);
  memcpy(req + 5 + al, b, bl);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(5 + al + bl), resp, 8);
  if (n >= 4) {
    int rc = (int)sv_get_u32(resp);
    if (rc == 0) return 0;
    errno = rc > 0 ? rc : EIO;
    return -1;
  }
  errno = ENOSYS;
  return -1;
}

int mkdir(const char *p, mode_t m) { return sv_fs_mut_path1(0, p, (unsigned int)m); }
int rmdir(const char *p) { return sv_fs_mut_path1(1, p, 0); }
int unlink(const char *p) { return sv_fs_mut_path1(2, p, 0); }
int rename(const char *a, const char *b) { return sv_fs_mut_path2(3, a, b); }
int symlink(const char *t, const char *l) { return sv_fs_mut_path2(5, t, l); }
int chdir(const char *p) { return sv_fs_mut_path1(9, p, 0); }

ssize_t readlink(const char *path, char *buf, size_t bufsiz) {
  if (!path || !*path || !buf || bufsiz == 0) { errno = EINVAL; return -1; }
  size_t plen = strlen(path);
  if (plen >= 4000) { errno = ENAMETOOLONG; return -1; }
  unsigned char req[4096];
  req[0] = 6; /* sub=readlink */
  sv_put_u32(req + 1, 0);
  memcpy(req + 5, path, plen);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(plen + 5), buf, (int)bufsiz);
  if (n >= 0) return (ssize_t)n;
  errno = EINVAL;
  return -1;
}

int utimensat(int dirfd_v, const char *path, const struct timespec times[2], int flags) {
  (void)dirfd_v; (void)flags;
  if (!path || !*path) { errno = ENOENT; return -1; }
  size_t plen = strlen(path);
  if (plen >= 4000) { errno = ENAMETOOLONG; return -1; }
  unsigned char req[4096], resp[8];
  req[0] = 7; /* sub=utime */
  long long m_s = times ? (long long)times[1].tv_sec : 0LL;
  long long m_ns = times ? (long long)times[1].tv_nsec : 0LL;
  sv_put_u64(req + 1, (unsigned long long)m_s);
  sv_put_u64(req + 9, (unsigned long long)m_ns);
  memcpy(req + 17, path, plen);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(plen + 17), resp, 8);
  if (n >= 4) {
    int rc = (int)sv_get_u32(resp);
    if (rc == 0) return 0;
    errno = rc > 0 ? rc : EIO;
    return -1;
  }
  errno = ENOSYS;
  return -1;
}

char *getcwd(char *buf, size_t size) {
  if (!buf || size < 2) { errno = EINVAL; return NULL; }
  unsigned char req[1] = { 8 }; /* sub=cwd */
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, 1, buf, (int)(size - 1));
  if (n > 0) { buf[n] = '\0'; return buf; }
  buf[0] = '.'; buf[1] = '\0';
  return buf;
}

int statvfs(const char *path, struct statvfs *s) {
  if (!path || !*path || !s) { errno = EINVAL; return -1; }
  size_t plen = strlen(path);
  if (plen >= 4000) { errno = ENAMETOOLONG; return -1; }
  unsigned char req[4096], resp[40];
  req[0] = 11; /* sub=statvfs */
  memcpy(req + 1, path, plen);
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, (int)(plen + 1), resp, (int)sizeof(resp));
  if (n >= 36) {
    int rc = (int)sv_get_u32(resp + 0);
    if (rc != 0) { errno = rc > 0 ? rc : ENOENT; return -1; }
    memset(s, 0, sizeof(*s));
    s->f_bsize  = (unsigned long)sv_get_u64(resp + 4);
    s->f_frsize = s->f_bsize;
    s->f_blocks = (unsigned long)sv_get_u64(resp + 12);
    s->f_bfree  = (unsigned long)sv_get_u64(resp + 20);
    s->f_bavail = (unsigned long)sv_get_u64(resp + 28);
    return 0;
  }
  errno = ENOSYS;
  return -1;
}

uid_t getuid(void) {
  unsigned char req[1] = { 12 }, resp[8];
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, 1, resp, 8);
  if (n >= 8) return (uid_t)sv_get_u32(resp + 0);
  return 0;
}

uid_t geteuid(void) {
  unsigned char req[1] = { 12 }, resp[8];
  int n = __shivm_sys8(SHIMU_HOP_FS_MUT, req, 1, resp, 8);
  if (n >= 8) return (uid_t)sv_get_u32(resp + 4);
  return 0;
}

struct __s2_dir {
  unsigned char *buf;
  int len;
  int pos;
  struct dirent ent;
};

DIR *opendir(const char *path) {
  if (!path || !*path) { errno = ENOENT; return NULL; }
  int cap = 65536;
  unsigned char *buf = (unsigned char *)malloc((size_t)cap);
  if (!buf) { errno = ENOMEM; return NULL; }
  int n = __shivm_sys8(SHIMU_HOP_FS_DIR, path, (int)strlen(path), buf, cap);
  if (n < 0) {
    free(buf);
    struct stat st;
    errno = 0;
    if (stat(path, &st) == 0) {
      errno = S_ISDIR(st.st_mode) ? EACCES : ENOTDIR;
    } else if (errno == 0) {
      errno = ENOENT;
    }
    return NULL;
  }
  DIR *d = (DIR *)calloc(1, sizeof(DIR));
  if (!d) { free(buf); errno = ENOMEM; return NULL; }
  d->buf = buf;
  d->len = n;
  d->pos = 0;
  return d;
}

struct dirent *readdir(DIR *d) {
  if (!d || d->pos + 3 > d->len) return NULL;
  unsigned char dt = d->buf[d->pos];
  unsigned int nl = sv_get_u16(d->buf + d->pos + 1);
  d->pos += 3;
  if (d->pos + (int)nl > d->len) return NULL;
  memset(&d->ent, 0, sizeof(d->ent));
  d->ent.d_type = dt;
  size_t c = nl < sizeof(d->ent.d_name) - 1 ? nl : sizeof(d->ent.d_name) - 1;
  memcpy(d->ent.d_name, d->buf + d->pos, c);
  d->ent.d_name[c] = '\0';
  d->pos += (int)nl;
  return &d->ent;
}

int closedir(DIR *d) {
  if (!d) return -1;
  free(d->buf);
  free(d);
  return 0;
}

int dirfd(DIR *d) { (void)d; return -1; }

/* ---- Environment (SYS 8 with in-memory fallback table) ---- */
static char **g_sv_env = NULL;
static int g_sv_env_n = 0;
static int g_sv_env_cap = 0;
static char *g_sv_empty_env[1] = { NULL };
char **environ = g_sv_empty_env;
static char g_sv_getenv_buf[8192];

static int sv_env_find(const char *name, size_t nl) {
  for (int i = 0; i < g_sv_env_n; i++) {
    if (strncmp(g_sv_env[i], name, nl) == 0 && g_sv_env[i][nl] == '=') return i;
  }
  return -1;
}

char *getenv(const char *name) {
  if (!name || !*name) return NULL;
  size_t nl = strlen(name);
  int idx = sv_env_find(name, nl);
  if (idx >= 0) return g_sv_env[idx] + nl + 1;
  int n = __shivm_sys8(SHIMU_HOP_ENV_GET, name, (int)nl, g_sv_getenv_buf, (int)sizeof(g_sv_getenv_buf) - 1);
  if (n >= 0) {
    g_sv_getenv_buf[n] = '\0';
    return g_sv_getenv_buf;
  }
  return NULL;
}

int setenv(const char *name, const char *val, int overwrite) {
  if (!name || !*name || !val) { errno = EINVAL; return -1; }
  size_t nl = strlen(name), vl = strlen(val);
  int idx = sv_env_find(name, nl);
  if (idx >= 0 && !overwrite) return 0;
  if (nl + vl + 8 < 4096) {
    unsigned char req[4096], resp[4];
    req[0] = 0; /* set */
    sv_put_u16(req + 1, (unsigned int)nl);
    memcpy(req + 3, name, nl);
    sv_put_u16(req + 3 + nl, (unsigned int)vl);
    memcpy(req + 5 + nl, val, vl);
    __shivm_sys8(SHIMU_HOP_ENV_MUT, req, (int)(5 + nl + vl), resp, 4);
  }
  char *kv = (char *)malloc(nl + vl + 2);
  if (!kv) { errno = ENOMEM; return -1; }
  memcpy(kv, name, nl); kv[nl] = '='; memcpy(kv + nl + 1, val, vl); kv[nl + vl + 1] = '\0';
  if (idx >= 0) { free(g_sv_env[idx]); g_sv_env[idx] = kv; return 0; }
  if (g_sv_env_n + 2 >= g_sv_env_cap) {
    int nc = g_sv_env_cap ? g_sv_env_cap * 2 : 32;
    char **ne = (char **)realloc(g_sv_env, (size_t)nc * sizeof(char *));
    if (!ne) { free(kv); errno = ENOMEM; return -1; }
    g_sv_env = ne; g_sv_env_cap = nc;
  }
  g_sv_env[g_sv_env_n++] = kv;
  g_sv_env[g_sv_env_n] = NULL;
  environ = g_sv_env;
  return 0;
}

int unsetenv(const char *name) {
  if (!name || !*name) { errno = EINVAL; return -1; }
  size_t nl = strlen(name);
  if (nl + 4 < 4096) {
    unsigned char req[4096], resp[4];
    req[0] = 1; /* unset */
    sv_put_u16(req + 1, (unsigned int)nl);
    memcpy(req + 3, name, nl);
    __shivm_sys8(SHIMU_HOP_ENV_MUT, req, (int)(3 + nl), resp, 4);
  }
  int idx = sv_env_find(name, nl);
  if (idx >= 0) {
    free(g_sv_env[idx]);
    for (int i = idx; i < g_sv_env_n - 1; i++) g_sv_env[i] = g_sv_env[i + 1];
    g_sv_env[--g_sv_env_n] = NULL;
    environ = g_sv_env;
  }
  return 0;
}

static void shimu_sv_sync_env_all(void) {
  static int synced = 0;
  if (synced) return;
  synced = 1;
  unsigned char req[1] = { 2 }; /* sub=all */
  int cap = 262144;
  unsigned char *resp = (unsigned char *)malloc((size_t)cap);
  if (!resp) return;
  int n = __shivm_sys8(SHIMU_HOP_ENV_MUT, req, 1, resp, cap);
  if (n > 0) {
    int pos = 0;
    while (pos + 2 <= n) {
      unsigned int kl = sv_get_u16(resp + pos); pos += 2;
      if (pos + (int)kl + 2 > n) break;
      const char *k = (const char *)(resp + pos); pos += (int)kl;
      unsigned int vl = sv_get_u16(resp + pos); pos += 2;
      if (pos + (int)vl > n) break;
      const char *v = (const char *)(resp + pos); pos += (int)vl;
      char *kn = (char *)malloc(kl + 1);
      char *vn = (char *)malloc(vl + 1);
      if (kn && vn) {
        memcpy(kn, k, kl); kn[kl] = '\0';
        memcpy(vn, v, vl); vn[vl] = '\0';
        if (sv_env_find(kn, kl) < 0) {
          char *kv = (char *)malloc(kl + vl + 2);
          if (kv) {
            memcpy(kv, kn, kl); kv[kl] = '='; memcpy(kv + kl + 1, vn, vl); kv[kl + vl + 1] = '\0';
            if (g_sv_env_n + 2 >= g_sv_env_cap) {
              int nc = g_sv_env_cap ? g_sv_env_cap * 2 : 64;
              char **ne = (char **)realloc(g_sv_env, (size_t)nc * sizeof(char *));
              if (ne) { g_sv_env = ne; g_sv_env_cap = nc; }
            }
            if (g_sv_env_n + 2 < g_sv_env_cap) {
              g_sv_env[g_sv_env_n++] = kv;
              g_sv_env[g_sv_env_n] = NULL;
              environ = g_sv_env;
            } else free(kv);
          }
        }
      }
      free(kn); free(vn);
    }
  }
  free(resp);
}

/* ---- Time, Sleep, CSPRNG, Sysconf, Host Call/Present ---- */
int clock_gettime(clockid_t clk, struct timespec *tp) {
  if (!tp) { errno = EINVAL; return -1; }
  unsigned char req[4], resp[16];
  sv_put_u32(req, (unsigned int)clk);
  int n = __shivm_sys8(SHIMU_HOP_CLOCK, req, 4, resp, 16);
  if (n >= 16) {
    tp->tv_sec = (time_t)sv_get_u64(resp);
    tp->tv_nsec = (long)sv_get_u64(resp + 8);
    return 0;
  }
  tp->tv_sec = 0; tp->tv_nsec = 0;
  return 0;
}

time_t time(time_t *tloc) {
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  if (tloc) *tloc = ts.tv_sec;
  return ts.tv_sec;
}

int nanosleep(const struct timespec *req_t, struct timespec *rem) {
  if (rem) { rem->tv_sec = 0; rem->tv_nsec = 0; }
  if (!req_t) return 0;
  unsigned char req[16], resp[4];
  sv_put_u64(req, (unsigned long long)req_t->tv_sec);
  sv_put_u64(req + 8, (unsigned long long)req_t->tv_nsec);
  int n = __shivm_sys8(SHIMU_HOP_SLEEP, req, 16, resp, 4);
  if (n >= 4) return (int)sv_get_u32(resp);
  return 0;
}

int getentropy(void *buf, size_t len) {
  if (!buf || len > 256) { errno = EIO; return -1; }
  unsigned char req[4];
  sv_put_u32(req, (unsigned int)len);
  int n = __shivm_sys8(SHIMU_HOP_RANDOM, req, 4, buf, (int)len);
  if (n == (int)len) return 0;
  errno = ENOSYS;
  return -1;
}

long sysconf(int name) {
  (void)name;
  shimu_sv_probe_host();
  return (long)g_sv_host_ncpu;
}

int shimu_host_call(const char *port, size_t plen, const char *cmd, size_t clen,
                    const char *arg_json, size_t alen,
                    char **out_ptr_slot, size_t *out_len_slot) {
  size_t req_len = 12 + plen + clen + alen;
  unsigned char *req = (unsigned char *)malloc(req_len);
  if (!req) return 0;
  sv_put_u32(req + 0, (unsigned int)plen);
  sv_put_u32(req + 4, (unsigned int)clen);
  sv_put_u32(req + 8, (unsigned int)alen);
  if (plen) memcpy(req + 12, port, plen);
  if (clen) memcpy(req + 12 + plen, cmd, clen);
  if (alen) memcpy(req + 12 + plen + clen, arg_json, alen);
  int cap = 65536;
  unsigned char *resp = (unsigned char *)malloc((size_t)cap);
  if (!resp) { free(req); return 0; }
  int n = __shivm_sys8(SHIMU_HOP_HOST_CALL, req, (int)req_len, resp, cap);
  free(req);
  if (n < 1) {
    free(resp);
    if (out_ptr_slot) *out_ptr_slot = NULL;
    if (out_len_slot) *out_len_slot = 0;
    return 0;
  }
  int ok = resp[0] ? 1 : 0;
  size_t olen = (size_t)(n - 1);
  char *out = (char *)malloc(olen + 1);
  if (out) {
    if (olen) memcpy(out, resp + 1, olen);
    out[olen] = '\0';
  }
  free(resp);
  if (out_ptr_slot) *out_ptr_slot = out;
  if (out_len_slot) *out_len_slot = out ? olen : 0;
  return ok;
}

void shimu_host_present(int win_id, const unsigned char *rgba, int w, int h) {
  if (!rgba || w <= 0 || h <= 0) return;
  size_t nbytes = (size_t)w * (size_t)h * 4U;
  unsigned char *req = (unsigned char *)malloc(13 + nbytes);
  if (!req) return;
  req[0] = 0;
  sv_put_u32(req + 1, (unsigned int)win_id);
  sv_put_u32(req + 5, (unsigned int)w);
  sv_put_u32(req + 9, (unsigned int)h);
  memcpy(req + 13, rgba, nbytes);
  unsigned char resp[4];
  __shivm_sys8(SHIMU_HOP_GUI, req, (int)(13 + nbytes), resp, 4);
  free(req);
}

/* ---- Pure-C POSIX ERE Regex Engine (regcomp / regexec / regfree / regerror) ---- */
#define SV_RE_MAX_NODES 1024
#define SV_RE_MAX_CAPS  16

enum {
  SV_RE_LIT = 1,
  SV_RE_DOT,
  SV_RE_BOL,
  SV_RE_EOL,
  SV_RE_CLASS,
  SV_RE_CONCAT,
  SV_RE_ALT,
  SV_RE_REP,
  SV_RE_GROUP
};

typedef struct {
  int kind;
  int a, b;          /* child indices, or min/max repeat, or char value, or group idx */
  int c;             /* child for REP/GROUP */
  int neg;           /* class negation */
  unsigned char bm[32]; /* 256-bit char class bitmap */
} SvReNode;

typedef struct {
  SvReNode *nodes;
  int nnodes;
  int root;
  int ncaps;
  int cflags;
} SvReProg;

typedef struct {
  const char *p;
  SvReProg *pr;
  int err;
} SvRePar;

static void sv_re_bm_set(unsigned char bm[32], int ch, int icase) {
  ch &= 255;
  bm[ch >> 3] |= (unsigned char)(1U << (ch & 7));
  if (icase) {
    if (ch >= 'a' && ch <= 'z') { int u = ch - 32; bm[u >> 3] |= (unsigned char)(1U << (u & 7)); }
    else if (ch >= 'A' && ch <= 'Z') { int l = ch + 32; bm[l >> 3] |= (unsigned char)(1U << (l & 7)); }
  }
}

static int sv_re_new(SvRePar *pa, int kind) {
  if (pa->pr->nnodes >= SV_RE_MAX_NODES) { pa->err = REG_BADPAT; return -1; }
  int id = pa->pr->nnodes++;
  memset(&pa->pr->nodes[id], 0, sizeof(SvReNode));
  pa->pr->nodes[id].kind = kind;
  return id;
}

static int sv_re_parse_alt(SvRePar *pa);

static int sv_re_parse_class(SvRePar *pa) {
  int id = sv_re_new(pa, SV_RE_CLASS);
  if (id < 0) return -1;
  SvReNode *nd = &pa->pr->nodes[id];
  int ic = (pa->pr->cflags & REG_ICASE) != 0;
  if (*pa->p == '^') { nd->neg = 1; pa->p++; }
  int first = 1;
  while (*pa->p && (*pa->p != ']' || first)) {
    first = 0;
    if (pa->p[0] == '[' && pa->p[1] == ':') {
      const char *end = strstr(pa->p + 2, ":]");
      if (end) {
        size_t cl = (size_t)(end - (pa->p + 2));
        for (int ch = 0; ch < 128; ch++) {
          int m = 0;
          if (cl == 5 && strncmp(pa->p + 2, "digit", 5) == 0) m = isdigit(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "alpha", 5) == 0) m = isalpha(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "alnum", 5) == 0) m = isalnum(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "space", 5) == 0) m = isspace(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "blank", 5) == 0) m = isblank(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "lower", 5) == 0) m = islower(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "upper", 5) == 0) m = isupper(ch);
          else if (cl == 6 && strncmp(pa->p + 2, "xdigit", 6) == 0) m = isxdigit(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "punct", 5) == 0) m = ispunct(ch);
          else if (cl == 5 && strncmp(pa->p + 2, "print", 5) == 0) m = isprint(ch);
          if (m) sv_re_bm_set(nd->bm, ch, ic);
        }
        pa->p = end + 2;
        continue;
      }
    }
    int c1 = (unsigned char)*pa->p++;
    if (c1 == '\\' && *pa->p) c1 = (unsigned char)*pa->p++;
    if (pa->p[0] == '-' && pa->p[1] && pa->p[1] != ']') {
      pa->p++;
      int c2 = (unsigned char)*pa->p++;
      if (c2 == '\\' && *pa->p) c2 = (unsigned char)*pa->p++;
      if (c1 <= c2) for (int c = c1; c <= c2; c++) sv_re_bm_set(nd->bm, c, ic);
    } else {
      sv_re_bm_set(nd->bm, c1, ic);
    }
  }
  if (*pa->p != ']') { pa->err = REG_BADPAT; return -1; }
  pa->p++;
  return id;
}

static int sv_re_parse_atom(SvRePar *pa) {
  if (!*pa->p || *pa->p == ')' || *pa->p == '|') return -1;
  char ch = *pa->p++;
  if (ch == '.') return sv_re_new(pa, SV_RE_DOT);
  if (ch == '^') return sv_re_new(pa, SV_RE_BOL);
  if (ch == '$') return sv_re_new(pa, SV_RE_EOL);
  if (ch == '[') return sv_re_parse_class(pa);
  if (ch == '(') {
    int gidx = pa->pr->ncaps++;
    int inner = sv_re_parse_alt(pa);
    if (pa->err || *pa->p != ')') { pa->err = REG_BADPAT; return -1; }
    pa->p++;
    int g = sv_re_new(pa, SV_RE_GROUP);
    if (g < 0) return -1;
    pa->pr->nodes[g].a = gidx;
    pa->pr->nodes[g].c = inner;
    return g;
  }
  if (ch == '\\') {
    if (!*pa->p) { pa->err = REG_BADPAT; return -1; }
    char ec = *pa->p++;
    int id;
    if (ec == 'd' || ec == 'w' || ec == 's' || ec == 'D' || ec == 'W' || ec == 'S') {
      id = sv_re_new(pa, SV_RE_CLASS);
      if (id < 0) return -1;
      SvReNode *nd = &pa->pr->nodes[id];
      nd->neg = (ec == 'D' || ec == 'W' || ec == 'S');
      for (int k = 0; k < 128; k++) {
        int m = (ec == 'd' || ec == 'D') ? isdigit(k) :
                (ec == 's' || ec == 'S') ? isspace(k) : (isalnum(k) || k == '_');
        if (m) sv_re_bm_set(nd->bm, k, 0);
      }
      return id;
    }
    if (ec == 'n') ec = '\n';
    else if (ec == 't') ec = '\t';
    else if (ec == 'r') ec = '\r';
    id = sv_re_new(pa, SV_RE_LIT);
    if (id < 0) return -1;
    pa->pr->nodes[id].a = (unsigned char)ec;
    return id;
  }
  if (ch == '*' || ch == '+' || ch == '?' || ch == '{') { pa->err = REG_BADPAT; return -1; }
  {
    int id = sv_re_new(pa, SV_RE_LIT);
    if (id < 0) return -1;
    pa->pr->nodes[id].a = (unsigned char)ch;
    return id;
  }
}

static int sv_re_parse_piece(SvRePar *pa) {
  int atom = sv_re_parse_atom(pa);
  if (atom < 0 || pa->err) return atom;
  while (*pa->p == '*' || *pa->p == '+' || *pa->p == '?' || *pa->p == '{') {
    int mn = 0, mx = -1;
    if (*pa->p == '*') { mn = 0; mx = -1; pa->p++; }
    else if (*pa->p == '+') { mn = 1; mx = -1; pa->p++; }
    else if (*pa->p == '?') { mn = 0; mx = 1; pa->p++; }
    else {
      const char *save = pa->p;
      pa->p++;
      if (!isdigit((unsigned char)*pa->p)) { pa->p = save; break; }
      while (isdigit((unsigned char)*pa->p)) { mn = mn * 10 + (*pa->p - '0'); pa->p++; }
      if (*pa->p == ',') {
        pa->p++;
        if (*pa->p == '}') { mx = -1; pa->p++; }
        else if (isdigit((unsigned char)*pa->p)) {
          mx = 0;
          while (isdigit((unsigned char)*pa->p)) { mx = mx * 10 + (*pa->p - '0'); pa->p++; }
          if (*pa->p != '}') { pa->err = REG_BADPAT; return -1; }
          pa->p++;
        } else { pa->err = REG_BADPAT; return -1; }
      } else if (*pa->p == '}') {
        mx = mn; pa->p++;
      } else { pa->err = REG_BADPAT; return -1; }
      if (mx >= 0 && mx < mn) { pa->err = REG_BADPAT; return -1; }
    }
    int r = sv_re_new(pa, SV_RE_REP);
    if (r < 0) return -1;
    pa->pr->nodes[r].a = mn;
    pa->pr->nodes[r].b = mx;
    pa->pr->nodes[r].c = atom;
    atom = r;
  }
  return atom;
}

static int sv_re_parse_cat(SvRePar *pa) {
  int cur = -1;
  while (*pa->p && *pa->p != '|' && *pa->p != ')') {
    int p = sv_re_parse_piece(pa);
    if (pa->err) return -1;
    if (p < 0) break;
    if (cur < 0) cur = p;
    else {
      int c = sv_re_new(pa, SV_RE_CONCAT);
      if (c < 0) return -1;
      pa->pr->nodes[c].a = cur;
      pa->pr->nodes[c].b = p;
      cur = c;
    }
  }
  return cur;
}

static int sv_re_parse_alt(SvRePar *pa) {
  int cur = sv_re_parse_cat(pa);
  if (pa->err) return -1;
  while (*pa->p == '|') {
    pa->p++;
    int rhs = sv_re_parse_cat(pa);
    if (pa->err) return -1;
    int a = sv_re_new(pa, SV_RE_ALT);
    if (a < 0) return -1;
    pa->pr->nodes[a].a = cur;
    pa->pr->nodes[a].b = rhs;
    cur = a;
  }
  return cur;
}

typedef struct {
  const SvReProg *pr;
  const char *s;
  int slen;
  int eflags;
  int caps_so[SV_RE_MAX_CAPS];
  int caps_eo[SV_RE_MAX_CAPS];
  int steps;
} SvReRun;

/* Continuation-based backtracking matcher: executes `node` at `pos`, then invokes
 * continuation stack `cont[0..ncont-1]` (top at ncont-1). */
static int sv_re_exec_cont(SvReRun *r, int node, int pos, int *cont, int ncont, int *end_out);

static int sv_re_run_next(SvReRun *r, int pos, int *cont, int ncont, int *end_out) {
  if (ncont <= 0) { *end_out = pos; return 1; }
  {
    int top = cont[ncont - 1];
    if (top < -1) {
      /* Sentinel -(gidx + 2): record closing capture offset */
      int gidx = -(top + 2);
      int old_eo = (gidx < SV_RE_MAX_CAPS) ? r->caps_eo[gidx] : -1;
      if (gidx < SV_RE_MAX_CAPS) r->caps_eo[gidx] = pos;
      if (sv_re_run_next(r, pos, cont, ncont - 1, end_out)) return 1;
      if (gidx < SV_RE_MAX_CAPS) r->caps_eo[gidx] = old_eo;
      return 0;
    }
    return sv_re_exec_cont(r, top, pos, cont, ncont - 1, end_out);
  }
}

static int sv_re_match_rep(SvReRun *r, int child, int mn, int mx, int cnt, int pos,
                           int *cont, int ncont, int *end_out) {
  if (++r->steps > 500000) return 0;
  /* Greedy: try matching one more repetition first if allowed */
  if (mx < 0 || cnt < mx) {
    /* Try matching `child` once, then continuing rep(cnt+1) */
    int sub_end = -1;
    int saved_so[SV_RE_MAX_CAPS], saved_eo[SV_RE_MAX_CAPS];
    memcpy(saved_so, r->caps_so, sizeof(saved_so));
    memcpy(saved_eo, r->caps_eo, sizeof(saved_eo));
    if (sv_re_exec_cont(r, child, pos, NULL, 0, &sub_end)) {
      /* Guard zero-width infinite loop on * / + */
      if (sub_end > pos || cnt < mn) {
        if (sv_re_match_rep(r, child, mn, mx, cnt + 1, sub_end, cont, ncont, end_out)) return 1;
      }
      memcpy(r->caps_so, saved_so, sizeof(saved_so));
      memcpy(r->caps_eo, saved_eo, sizeof(saved_eo));
    }
  }
  if (cnt >= mn) {
    return sv_re_run_next(r, pos, cont, ncont, end_out);
  }
  return 0;
}

static int sv_re_exec_cont(SvReRun *r, int node, int pos, int *cont, int ncont, int *end_out) {
  if (++r->steps > 500000) return 0;
  if (node < 0) return sv_re_run_next(r, pos, cont, ncont, end_out);
  {
    const SvReNode *nd = &r->pr->nodes[node];
    int ic = (r->pr->cflags & REG_ICASE) != 0;
    int nl = (r->pr->cflags & REG_NEWLINE) != 0;
    switch (nd->kind) {
    case SV_RE_LIT:
      if (pos < r->slen) {
        int c = (unsigned char)r->s[pos], t = nd->a;
        if (c == t || (ic && tolower(c) == tolower(t))) {
          return sv_re_run_next(r, pos + 1, cont, ncont, end_out);
        }
      }
      return 0;
    case SV_RE_DOT:
      if (pos < r->slen && (!nl || r->s[pos] != '\n')) {
        return sv_re_run_next(r, pos + 1, cont, ncont, end_out);
      }
      return 0;
    case SV_RE_BOL:
      if ((pos == 0 && !(r->eflags & REG_NOTBOL)) || (nl && pos > 0 && r->s[pos - 1] == '\n')) {
        return sv_re_run_next(r, pos, cont, ncont, end_out);
      }
      return 0;
    case SV_RE_EOL:
      if ((pos == r->slen && !(r->eflags & REG_NOTEOL)) || (nl && pos < r->slen && r->s[pos] == '\n')) {
        return sv_re_run_next(r, pos, cont, ncont, end_out);
      }
      return 0;
    case SV_RE_CLASS:
      if (pos < r->slen) {
        int c = (unsigned char)r->s[pos];
        int in = (nd->bm[c >> 3] >> (c & 7)) & 1;
        if (nd->neg) in = !in && (!nl || c != '\n');
        if (in) return sv_re_run_next(r, pos + 1, cont, ncont, end_out);
      }
      return 0;
    case SV_RE_CONCAT: {
      int nstack[256];
      if (ncont + 1 >= 256) return 0;
      if (ncont > 0) memcpy(nstack, cont, (size_t)ncont * sizeof(int));
      nstack[ncont] = nd->b;
      return sv_re_exec_cont(r, nd->a, pos, nstack, ncont + 1, end_out);
    }
    case SV_RE_ALT: {
      int saved_so[SV_RE_MAX_CAPS], saved_eo[SV_RE_MAX_CAPS];
      memcpy(saved_so, r->caps_so, sizeof(saved_so));
      memcpy(saved_eo, r->caps_eo, sizeof(saved_eo));
      if (sv_re_exec_cont(r, nd->a, pos, cont, ncont, end_out)) return 1;
      memcpy(r->caps_so, saved_so, sizeof(saved_so));
      memcpy(r->caps_eo, saved_eo, sizeof(saved_eo));
      return sv_re_exec_cont(r, nd->b, pos, cont, ncont, end_out);
    }
    case SV_RE_GROUP: {
      int gidx = nd->a;
      int nstack[256];
      int old_so = (gidx < SV_RE_MAX_CAPS) ? r->caps_so[gidx] : -1;
      if (ncont + 1 >= 256) return 0;
      if (ncont > 0) memcpy(nstack, cont, (size_t)ncont * sizeof(int));
      nstack[ncont] = -(gidx + 2);
      if (gidx < SV_RE_MAX_CAPS) r->caps_so[gidx] = pos;
      if (sv_re_exec_cont(r, nd->c, pos, nstack, ncont + 1, end_out)) return 1;
      if (gidx < SV_RE_MAX_CAPS) r->caps_so[gidx] = old_so;
      return 0;
    }
    case SV_RE_REP:
      return sv_re_match_rep(r, nd->c, nd->a, nd->b, 0, pos, cont, ncont, end_out);
    default:
      return 0;
    }
  }
}

static char g_sv_re_last_err[256] = "";
static const char *g_sv_re_subj_ptr = NULL;
static size_t g_sv_re_subj_len = 0;

int regcomp(regex_t *preg, const char *pattern, int cflags) {
  if (!preg || !pattern) return REG_BADPAT;
  memset(preg, 0, sizeof(*preg));
  g_sv_re_last_err[0] = '\0';
  g_sv_re_subj_ptr = NULL;
  /* Fast path: delegate to POSIX host <regex.h> over SYS 8 (SHIMU_HOP_REGEX = 16) when attached */
  {
    size_t pl = strlen(pattern);
    unsigned char *req = (unsigned char *)malloc(5 + pl);
    if (req) {
      unsigned char resp[300];
      req[0] = 0;
      sv_put_u32(req + 1, (unsigned int)cflags);
      if (pl) memcpy(req + 5, pattern, pl);
      int n = __shivm_sys8(16, req, (int)(5 + pl), resp, (int)sizeof(resp));
      free(req);
      if (n >= 8) {
        int rc = (int)sv_get_u32(resp + 0);
        unsigned int handle = sv_get_u32(resp + 4);
        if (rc == 0 && handle > 0) {
          preg->__opaque[1] = (unsigned long long)handle;
          return 0;
        }
        int el = n - 8;
        if (el > 0) {
          if (el >= (int)sizeof(g_sv_re_last_err)) el = (int)sizeof(g_sv_re_last_err) - 1;
          memcpy(g_sv_re_last_err, resp + 8, (size_t)el);
          g_sv_re_last_err[el] = '\0';
        }
        return rc ? rc : REG_BADPAT;
      }
    }
  }
  SvReProg *pr = (SvReProg *)calloc(1, sizeof(SvReProg));
  if (!pr) return REG_BADPAT;
  pr->nodes = (SvReNode *)calloc(SV_RE_MAX_NODES, sizeof(SvReNode));
  if (!pr->nodes) { free(pr); return REG_BADPAT; }
  pr->ncaps = 1;
  pr->cflags = cflags;
  SvRePar pa;
  pa.p = pattern; pa.pr = pr; pa.err = 0;
  pr->root = sv_re_parse_alt(&pa);
  if (pa.err || *pa.p != '\0') {
    free(pr->nodes); free(pr);
    return REG_BADPAT;
  }
  preg->__opaque[0] = (unsigned long long)(uintptr_t)pr;
  return 0;
}

int regexec(const regex_t *preg, const char *string, size_t nmatch, regmatch_t pmatch[], int eflags) {
  if (!preg || !string) return REG_NOMATCH;
  if (preg->__opaque[1] != 0) {
    unsigned int handle = (unsigned int)preg->__opaque[1];
    int in_so = (pmatch && (eflags & REG_STARTEND)) ? (int)pmatch[0].rm_so : 0;
    int in_eo = (pmatch && (eflags & REG_STARTEND)) ? (int)pmatch[0].rm_eo : (int)strlen(string);
    size_t sl = (eflags & REG_STARTEND) ? (size_t)(in_eo > 0 ? in_eo : 0) : strlen(string);
    unsigned int nm = (unsigned int)(pmatch ? nmatch : 0);
    if (nm > 64) nm = 64;
    if (string != g_sv_re_subj_ptr || sl != g_sv_re_subj_len) {
      unsigned char dummy[4];
      if (__shivm_sys8(17, string, (int)sl, dummy, 0) < 0) return REG_NOMATCH;
      g_sv_re_subj_ptr = string;
      g_sv_re_subj_len = sl;
    }
    unsigned char req[21];
    req[0] = 4; /* cached subject */
    sv_put_u32(req + 1, handle);
    sv_put_u32(req + 5, (unsigned int)eflags);
    sv_put_u32(req + 9, nm);
    sv_put_u32(req + 13, (unsigned int)in_so);
    sv_put_u32(req + 17, (unsigned int)in_eo);
    unsigned char resp[4 + 64 * 8];
    int n = __shivm_sys8(16, req, 21, resp, (int)sizeof(resp));
    if (n < 4) return REG_NOMATCH;
    if (sv_get_u32(resp) != 0) return REG_NOMATCH;
    for (unsigned int i = 0; i < nm && (int)(4 + (i + 1) * 8) <= n; i++) {
      pmatch[i].rm_so = (regoff_t)(int)sv_get_u32(resp + 4 + i * 8);
      pmatch[i].rm_eo = (regoff_t)(int)sv_get_u32(resp + 8 + i * 8);
    }
    return 0;
  }
  SvReProg *pr = (SvReProg *)(uintptr_t)preg->__opaque[0];
  if (!pr) return REG_NOMATCH;
  int start0 = (pmatch && (eflags & REG_STARTEND)) ? (int)pmatch[0].rm_so : 0;
  int slen = (pmatch && (eflags & REG_STARTEND)) ? (int)pmatch[0].rm_eo : (int)strlen(string);
  for (int start = start0; start <= slen; start++) {
    SvReRun run;
    memset(&run, 0, sizeof(run));
    run.pr = pr; run.s = string; run.slen = slen; run.eflags = eflags;
    for (int i = 0; i < SV_RE_MAX_CAPS; i++) { run.caps_so[i] = -1; run.caps_eo[i] = -1; }
    int end = -1;
    if (sv_re_exec_cont(&run, pr->root, start, NULL, 0, &end)) {
      if (!(pr->cflags & REG_NOSUB) && pmatch && nmatch > 0) {
        pmatch[0].rm_so = start;
        pmatch[0].rm_eo = end;
        for (size_t k = 1; k < nmatch; k++) {
          if (k < SV_RE_MAX_CAPS) {
            pmatch[k].rm_so = run.caps_so[k];
            pmatch[k].rm_eo = run.caps_eo[k];
          } else {
            pmatch[k].rm_so = -1;
            pmatch[k].rm_eo = -1;
          }
        }
      }
      return 0;
    }
  }
  return REG_NOMATCH;
}

void regfree(regex_t *preg) {
  if (!preg) return;
  if (preg->__opaque[1] != 0) {
    unsigned char req[5];
    req[0] = 2;
    sv_put_u32(req + 1, (unsigned int)preg->__opaque[1]);
    (void)__shivm_sys8(16, req, 5, req, 0);
    preg->__opaque[1] = 0;
    g_sv_re_subj_ptr = NULL;
    return;
  }
  SvReProg *pr = (SvReProg *)(uintptr_t)preg->__opaque[0];
  if (pr) { free(pr->nodes); free(pr); preg->__opaque[0] = 0; }
}

size_t regerror(int errcode, const regex_t *preg, char *errbuf, size_t errbuf_size) {
  (void)preg;
  const char *msg = g_sv_re_last_err[0] ? g_sv_re_last_err :
                    ((errcode == REG_NOMATCH) ? "no match" : "invalid regular expression");
  size_t l = strlen(msg);
  if (errbuf && errbuf_size > 0) {
    size_t c = l < errbuf_size - 1 ? l : errbuf_size - 1;
    memcpy(errbuf, msg, c); errbuf[c] = '\0';
  }
  return l + 1;
}

#endif /* defined(__shivm__) */
