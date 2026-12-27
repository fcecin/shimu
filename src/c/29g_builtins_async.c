/* @doc-c-module C99 Concurrency, Streaming & Signals | Bounded parallel process/HTTP runners, interactive proc/spawn pipes, synchronous sys/trap signals, and jailed fs/watch polling. */
/* ---- Axis 2: Concurrency, Streaming & Process Lifecycle ---- */

/* ---- Safe Synchronous Signal Trapping (cap: core) ---- */
static volatile sig_atomic_t g_sig_flags[5] = {0, 0, 0, 0, 0};
static unsigned char g_sig_user_set[5] = {0, 0, 0, 0, 0};
static int g_sig_in_dispatch = 0;

static int async_sig_idx_c(cstr s, int *signum_out) {
  if (STREQ(s, "INT"))  { if (signum_out) *signum_out = SIGINT;  return 0; }
  if (STREQ(s, "TERM")) { if (signum_out) *signum_out = SIGTERM; return 1; }
  if (STREQ(s, "HUP"))  { if (signum_out) *signum_out = SIGHUP;  return 2; }
  if (STREQ(s, "USR1")) { if (signum_out) *signum_out = SIGUSR1; return 3; }
  if (STREQ(s, "USR2")) { if (signum_out) *signum_out = SIGUSR2; return 4; }
  return -1;
}

static cstr async_sig_name_c(int idx) {
  static cstr names[5] = { "INT", "TERM", "HUP", "USR1", "USR2" };
  return (idx >= 0 && idx < 5) ? names[idx] : "";
}

static void async_os_sig_handler(int signo) {
  int idx = -1;
  if (signo == SIGINT) idx = 0;
  else if (signo == SIGTERM) idx = 1;
  else if (signo == SIGHUP) idx = 2;
  else if (signo == SIGUSR1) idx = 3;
  else if (signo == SIGUSR2) idx = 4;
  if (idx >= 0) {
    g_sig_flags[idx] = 1;
    g_sig_any = 1;
  }
}

static void async_reset_child_signals_c(void) {
  static const int sigs[5] = { SIGINT, SIGTERM, SIGHUP, SIGUSR1, SIGUSR2 };
  for (int k = 0; k < 5; k++) {
    struct sigaction cur;
    if (!g_sig_user_set[k] &&
        sigaction(sigs[k], NULL, &cur) == 0 &&
        !(cur.sa_flags & SA_SIGINFO) &&
        cur.sa_handler == SIG_IGN) {
      continue;
    }
    signal(sigs[k], SIG_DFL);
  }
  signal(SIGPIPE, SIG_DFL);
}

static void dispatch_pending_signals_c(Env *env) {
  if (g_sig_in_dispatch || !g_sig_any) return;
  g_sig_in_dispatch = 1;
  g_sig_any = 0;
  for (int k = 0; k < 5; k++) {
    if (g_sig_flags[k]) {
      g_sig_flags[k] = 0;
      Val *h = g_sig_handlers[k];
      if (h != NULL) {
        Val *a[1] = { mks(async_sig_name_c(k)) };
        callv(h, a, 1, env ? env : g_root_env);
        if (g_ctrl) rerr_stray_ctrl_c();
        if (g_err) {
          g_err_from_trap = 1;
          for (int rem = k + 1; rem < 5; rem++) {
            if (g_sig_flags[rem]) { g_sig_any = 1; break; }
          }
          g_sig_in_dispatch = 0;
          return;
        }
      }
    }
  }
  g_sig_in_dispatch = 0;
}

/* ---- Streaming Interactive Child Handle Table & Capability IPC ---- */
#define ASYNC_MAX_PROCS 32

typedef struct {
  int active;
  int id;
  pid_t pid;
  int inherit_tty;
  int in_fd;
  int out_fd;
  int in_closed;
  int eof;
  int discard_to_nl;
  StrBuf rbuf;
  int has_ipc;
  int ipc_wfd;
  int ipc_rfd;
  int ipc_wclosed;
  int ipc_eof;
  int ipc_discard_to_nl;
  StrBuf ipc_rbuf;
} AsyncProc;

static AsyncProc g_aprocs[ASYNC_MAX_PROCS];
static int g_aproc_next_id = 1;

static int g_ipc_flag_set = 0;
static int g_ipc_avail = 0;
static int g_ipc_rfd = -1;
static int g_ipc_wfd = -1;
static int g_ipc_eof = 0;
static int g_ipc_discard_to_nl = 0;
static StrBuf g_ipc_rbuf;
static int g_ipc_rbuf_init = 0;

static int parse_ipc_fd_num_c(cstr s, uz len, int *out) {
  if (len == 0 || len > 4) return 0;
  if (s[0] < '1' || s[0] > '9') return 0;
  int v = 0;
  for (uz k = 0; k < len; k++) {
    if (s[k] < '0' || s[k] > '9') return 0;
    v = v * 10 + (s[k] - '0');
  }
  if (v < 3 || v > 1024) return 0;
  *out = v;
  return 1;
}

static int set_ipc_fds_c(cstr spec) {
  if (g_ipc_flag_set) {
    fprintf(stderr, "shimu: duplicate --ipc-fds option\n");
    return 0;
  }
  if (!spec || !*spec) {
    fprintf(stderr, "shimu: --ipc-fds requires <rfd>,<wfd>\n");
    return 0;
  }
  cstr comma = strchr(spec, ',');
  if (!comma || strchr(comma + 1, ',') != NULL) {
    fprintf(stderr, "shimu: --ipc-fds requires <rfd>,<wfd> with distinct fds in 3..1024\n");
    return 0;
  }
  int rfd = -1, wfd = -1;
  if (!parse_ipc_fd_num_c(spec, (uz)(comma - spec), &rfd) ||
      !parse_ipc_fd_num_c(comma + 1, strlen(comma + 1), &wfd) ||
      rfd == wfd) {
    fprintf(stderr, "shimu: --ipc-fds requires <rfd>,<wfd> with distinct fds in 3..1024\n");
    return 0;
  }
  struct stat rst, wst;
  if (fstat(rfd, &rst) != 0 || !S_ISFIFO(rst.st_mode)) {
    fprintf(stderr, "shimu: --ipc-fds: read fd %d is not an open pipe\n", rfd);
    return 0;
  }
  if (fstat(wfd, &wst) != 0 || !S_ISFIFO(wst.st_mode)) {
    fprintf(stderr, "shimu: --ipc-fds: write fd %d is not an open pipe\n", wfd);
    return 0;
  }
  int rfl = fcntl(rfd, F_GETFL, 0);
  if (rfl < 0 || (rfl & O_ACCMODE) == O_WRONLY) {
    fprintf(stderr, "shimu: --ipc-fds: read fd %d is not readable\n", rfd);
    return 0;
  }
  int wfl = fcntl(wfd, F_GETFL, 0);
  if (wfl < 0 || (wfl & O_ACCMODE) == O_RDONLY) {
    fprintf(stderr, "shimu: --ipc-fds: write fd %d is not writable\n", wfd);
    return 0;
  }
  (void)fcntl(rfd, F_SETFD, FD_CLOEXEC);
  (void)fcntl(wfd, F_SETFD, FD_CLOEXEC);
  (void)fcntl(rfd, F_SETFL, rfl | O_NONBLOCK);
  g_ipc_flag_set = 1;
  g_ipc_avail = 1;
  g_ipc_rfd = rfd;
  g_ipc_wfd = wfd;
  g_ipc_eof = 0;
  g_ipc_discard_to_nl = 0;
  if (!g_ipc_rbuf_init) {
    sb_init(&g_ipc_rbuf);
    g_ipc_rbuf_init = 1;
  } else {
    g_ipc_rbuf.len = 0;
    g_ipc_rbuf.data[0] = '\0';
  }
  return 1;
}

static void async_close_all_fds_in_fork_c(void) {
  for (int k = 0; k < ASYNC_MAX_PROCS; k++) {
    if (!g_aprocs[k].active) continue;
    if (g_aprocs[k].in_fd >= 0) { close(g_aprocs[k].in_fd); g_aprocs[k].in_fd = -1; }
    if (g_aprocs[k].out_fd >= 0) { close(g_aprocs[k].out_fd); g_aprocs[k].out_fd = -1; }
    if (g_aprocs[k].ipc_wfd >= 0) { close(g_aprocs[k].ipc_wfd); g_aprocs[k].ipc_wfd = -1; }
    if (g_aprocs[k].ipc_rfd >= 0) { close(g_aprocs[k].ipc_rfd); g_aprocs[k].ipc_rfd = -1; }
  }
  if (g_ipc_rfd >= 0) { close(g_ipc_rfd); g_ipc_rfd = -1; }
  if (g_ipc_wfd >= 0) { close(g_ipc_wfd); g_ipc_wfd = -1; }
  g_ipc_avail = 0;
}

static int async_lift_fd_c(int *fdp, int cloexec) {
  if (*fdp >= 0 && *fdp < 5) {
    int nfd = fcntl(*fdp, F_DUPFD, 5);
    if (nfd < 0) return -1;
    if (cloexec) (void)fcntl(nfd, F_SETFD, FD_CLOEXEC);
    close(*fdp);
    *fdp = nfd;
  } else if (*fdp >= 0 && cloexec) {
    (void)fcntl(*fdp, F_SETFD, FD_CLOEXEC);
  }
  return 0;
}

static int async_has_sig_trap_c(void) {
  for (int k = 0; k < 5; k++) {
    if (g_sig_handlers[k] != NULL) return 1;
  }
  return 0;
}

static void async_close_extra_fds_in_child_c(int min_fd, int keep_fd) {
  DIR *d = opendir("/proc/self/fd");
  if (!d) d = opendir("/dev/fd");
  if (d) {
    int dfd = dirfd(d);
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      cstr nm = de->d_name;
      if (nm[0] < '0' || nm[0] > '9') continue;
      char *end = NULL;
      long v = strtol(nm, &end, 10);
      if (!end || *end != '\0' || v < (long)min_fd || v > INT_MAX) continue;
      int fd = (int)v;
      if (fd == keep_fd || fd == dfd) continue;
      close(fd);
    }
    closedir(d);
    return;
  }
  long max_fd = sysconf(_SC_OPEN_MAX);
  if (max_fd < 0 || max_fd > 4096) max_fd = 4096;
  for (int fd = min_fd; fd < (int)max_fd; fd++) {
    if (fd != keep_fd) close(fd);
  }
}

static Val *async_make_line_val_c(const char *s, uz len) {
  if (len == 0) return mk_str_n("", 0);
  if (!memchr(s, '\0', len)) {
    if (s[len - 1] == '\r') len--;
    return mk_str_n(s, len);
  }
  SB(clean);
  sb_push_text(&clean, s, len);
  uz clen = clean.len;
  if (clen > 0 && clean.data[clen - 1] == '\r') clen--;
  Val *v = mk_str_n(clean.data, clen);
  free(clean.data);
  return v;
}

static void async_reset_rbuf_c(StrBuf *rbuf) {
  free(rbuf->data);
  sb_init(rbuf);
}

static Val *async_write_fd_c(cstr caller, int *fdp, cstr data, uz len, i64 to_ms,
                             Env *env, AsyncProc *ap, int ap_id, int is_child_ipc) {
  signal(SIGPIPE, SIG_IGN);
  int old_fl = -1;
  if (to_ms > 0 && *fdp >= 0) {
    old_fl = fcntl(*fdp, F_GETFL, 0);
    if (old_fl >= 0) (void)fcntl(*fdp, F_SETFL, old_fl | O_NONBLOCK);
  }
  i64 dl = to_ms > 0 ? (mono_now_ms() + to_ms) : 0;
  uz off = 0;
  int err_kind = 0;
  int need_poll = (to_ms > 0);
  while (off < len) {
    if (g_sig_any) {
      if (old_fl >= 0 && *fdp >= 0) (void)fcntl(*fdp, F_SETFL, old_fl);
      dispatch_pending_signals_c(env);
      CHK_ERR();
      if (ap && (!ap->active || ap->id != ap_id))
        RERR("%s: invalid or closed handle", caller);
      if (is_child_ipc && (!g_ipc_avail || g_ipc_wfd < 0))
        RERR("%s: IPC channel is not available", caller);
      if (*fdp < 0) RERR("%s: write end closed", caller);
      if (to_ms > 0 && old_fl >= 0) (void)fcntl(*fdp, F_SETFL, old_fl | O_NONBLOCK);
    }
    if (need_poll) {
      int poll_to = -1;
      if (to_ms > 0) {
        i64 rem = dl - mono_now_ms();
        if (rem <= 0) { err_kind = 2; break; }
        poll_to = rem > INT_MAX ? INT_MAX : (int)rem;
        if (async_has_sig_trap_c() && poll_to > 100) poll_to = 100;
      } else if (async_has_sig_trap_c()) {
        poll_to = 100;
      }
      if (g_sig_any) continue;
      struct pollfd pfd;
      pfd.fd = *fdp; pfd.events = POLLOUT; pfd.revents = 0;
      int pr = poll(&pfd, 1, poll_to);
      if (pr < 0) { if (errno == EINTR) continue; err_kind = 1; break; }
      if (pr == 0) {
        if (to_ms > 0 && mono_now_ms() >= dl) { err_kind = 2; break; }
        continue;
      }
      if (to_ms == 0) need_poll = 0;
    }
    ssize_t w = write(*fdp, data + off, len - off);
    if (w < 0) {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) { need_poll = 1; continue; }
      err_kind = 1; break;
    }
    if (w == 0) { err_kind = 1; break; }
    off += (uz)w;
  }
  if (old_fl >= 0 && *fdp >= 0) (void)fcntl(*fdp, F_SETFL, old_fl);
  if (err_kind == 2) RERR("%s: timed out after %lldms", caller, (long long)to_ms);
  if (err_kind == 1) RERR("%s: write failed", caller);
  return V_TRUE;
}

static Val *async_read_line_fd_c(cstr caller, int *fdp, int *eofp, int *discard_p, StrBuf *rbuf,
                                 i64 to_ms, Env *env, AsyncProc *ap, int ap_id,
                                 int is_child_ipc) {
  i64 dl = to_ms > 0 ? (mono_now_ms() + to_ms) : 0;
  char buf[4096];
  for (;;) {
    if (g_sig_any) {
      dispatch_pending_signals_c(env);
      CHK_ERR();
      if (ap && (!ap->active || ap->id != ap_id))
        RERR("%s: invalid or closed handle", caller);
      if (is_child_ipc && (!g_ipc_avail || g_ipc_rfd < 0))
        RERR("%s: IPC channel is not available", caller);
    }
    if (*discard_p) {
      if (rbuf->len > 0) {
        char *nl = (char *)memchr(rbuf->data, '\n', rbuf->len);
        if (nl) {
          uz rem_len = rbuf->len - (uz)(nl - rbuf->data) - 1;
          if (rem_len > 0) memmove(rbuf->data, nl + 1, rem_len);
          rbuf->len = rem_len;
          rbuf->data[rem_len] = '\0';
          *discard_p = 0;
          continue;
        }
        async_reset_rbuf_c(rbuf);
      }
      if (*eofp) {
        *discard_p = 0;
        return V_NIL;
      }
    } else {
      char *nl = rbuf->len > 0 ? (char *)memchr(rbuf->data, '\n', rbuf->len) : NULL;
      if (nl) {
        uz llen = (uz)(nl - rbuf->data);
        uz rem_len = rbuf->len - (llen + 1);
        if (llen > 4194304) {
          if (rem_len > 0) memmove(rbuf->data, rbuf->data + llen + 1, rem_len);
          rbuf->len = rem_len;
          rbuf->data[rem_len] = '\0';
          if (rem_len == 0 && rbuf->cap > 65536) async_reset_rbuf_c(rbuf);
          RERR("%s: line exceeded 4 MiB limit", caller);
        }
        Val *res = async_make_line_val_c(rbuf->data, llen);
        if (rem_len > 0) memmove(rbuf->data, rbuf->data + llen + 1, rem_len);
        rbuf->len = rem_len;
        rbuf->data[rem_len] = '\0';
        return res;
      }
      if (rbuf->len > 4194304) {
        async_reset_rbuf_c(rbuf);
        *discard_p = 1;
        RERR("%s: line exceeded 4 MiB limit", caller);
      }
      if (*eofp) {
        if (rbuf->len > 0) {
          Val *res = async_make_line_val_c(rbuf->data, rbuf->len);
          rbuf->len = 0; rbuf->data[0] = '\0';
          return res;
        }
        return V_NIL;
      }
    }
    int poll_to = -1;
    if (to_ms > 0) {
      i64 rem = dl - mono_now_ms();
      if (rem <= 0) RERR("%s: timeout", caller);
      poll_to = (int)(rem > 300000 ? 300000 : rem);
      if (async_has_sig_trap_c() && poll_to > 100) poll_to = 100;
    } else if (async_has_sig_trap_c()) {
      poll_to = 100;
    }
    if (g_sig_any) continue;
    struct pollfd pfd; pfd.fd = *fdp; pfd.events = POLLIN; pfd.revents = 0;
    int pr = poll(&pfd, 1, poll_to);
    if (pr < 0) { if (errno == EINTR) continue; *eofp = 1; continue; }
    if (pr == 0) {
      if (to_ms > 0 && mono_now_ms() >= dl) RERR("%s: timeout", caller);
      continue;
    }
    ssize_t r = read(*fdp, buf, sizeof(buf));
    if (r < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
      *eofp = 1;
    } else if (r == 0) {
      *eofp = 1;
    } else if (*discard_p) {
      char *nl = (char *)memchr(buf, '\n', (uz)r);
      if (nl) {
        uz tail = (uz)r - (uz)(nl - buf) - 1;
        if (tail > 0) sb_n(rbuf, nl + 1, tail);
        *discard_p = 0;
      }
    } else {
      sb_n(rbuf, buf, (uz)r);
      char *nl = (char *)memchr(rbuf->data, '\n', rbuf->len);
      if (!nl && rbuf->len > 4194304) {
        async_reset_rbuf_c(rbuf);
        *discard_p = 1;
        RERR("%s: line exceeded 4 MiB limit", caller);
      }
    }
  }
}

static void async_cleanup_c(void) {
  for (int k = 0; k < ASYNC_MAX_PROCS; k++) {
    if (!g_aprocs[k].active) continue;
    if (g_aprocs[k].in_fd >= 0) { close(g_aprocs[k].in_fd); g_aprocs[k].in_fd = -1; }
    if (g_aprocs[k].out_fd >= 0) { close(g_aprocs[k].out_fd); g_aprocs[k].out_fd = -1; }
    if (g_aprocs[k].ipc_wfd >= 0) { close(g_aprocs[k].ipc_wfd); g_aprocs[k].ipc_wfd = -1; }
    if (g_aprocs[k].ipc_rfd >= 0) { close(g_aprocs[k].ipc_rfd); g_aprocs[k].ipc_rfd = -1; }
    if (g_aprocs[k].pid > 0) {
      int st = 0;
      if (waitpid(g_aprocs[k].pid, &st, WNOHANG) == 0) {
        (void)kill(g_aprocs[k].pid, SIGKILL);
        while (waitpid(g_aprocs[k].pid, &st, 0) < 0 && errno == EINTR) {}
      }
      g_aprocs[k].pid = -1;
    }
    free(g_aprocs[k].rbuf.data);
    g_aprocs[k].rbuf.data = NULL;
    free(g_aprocs[k].ipc_rbuf.data);
    g_aprocs[k].ipc_rbuf.data = NULL;
    g_aprocs[k].active = 0;
  }
  if (g_ipc_rfd >= 0) { close(g_ipc_rfd); g_ipc_rfd = -1; }
  if (g_ipc_wfd >= 0) { close(g_ipc_wfd); g_ipc_wfd = -1; }
  g_ipc_avail = 0;
  if (g_ipc_rbuf_init) {
    free(g_ipc_rbuf.data);
    g_ipc_rbuf.data = NULL;
    g_ipc_rbuf_init = 0;
  }
}

static AsyncProc *async_find_proc_c(cstr caller, Val *hval) {
  if (hval->type != T_MAP) {
    rerr("%s: expected handle map from proc/spawn", caller);
    return NULL;
  }
  int f = 0;
  Val *iv = mget(hval, "id", &f);
  if (!f || iv->type != T_INT) {
    rerr("%s: invalid handle (missing 'id')", caller);
    return NULL;
  }
  i64 want = iv->u.i;
  for (int k = 0; k < ASYNC_MAX_PROCS; k++) {
    if (g_aprocs[k].active && (i64)g_aprocs[k].id == want) return &g_aprocs[k];
  }
  rerr("%s: invalid or closed handle", caller);
  return NULL;
}

static int async_kill_sig_c(cstr s) {
  if (STREQ(s, "TERM")) return SIGTERM;
  if (STREQ(s, "KILL")) return SIGKILL;
  if (STREQ(s, "INT"))  return SIGINT;
  if (STREQ(s, "HUP"))  return SIGHUP;
  if (STREQ(s, "USR1")) return SIGUSR1;
  if (STREQ(s, "USR2")) return SIGUSR2;
  return -1;
}

/* ---- Parallel Process Pool Helpers ---- */
typedef struct {
  char **argv;
  uz argc;
  cstr stdin_data;
  uz stdin_len;
  int has_stdin;
  cstr cwd;
  Val *env_map;
  i64 timeout_ms;
} ParJobSpec;

typedef struct {
  int active;
  uz job_idx;
  pid_t pid;
  int out_fd;
  int err_fd;
  i64 deadline;
  int timed_out;
  StrBuf ob;
  StrBuf eb;
} ParSlot;

static void par_free_specs_c(ParJobSpec *specs, uz cnt) {
  for (uz u = 0; u < cnt; u++) free(specs[u].argv);
  free(specs);
}

static void par_slot_drain_fd_c(int *fdp, StrBuf *sb) {
  if (*fdp < 0) return;
  char buf[4096];
  for (;;) {
    ssize_t r = read(*fdp, buf, sizeof(buf));
    if (r > 0) {
      uz rem = sb->len < 4194304 ? (4194304 - sb->len) : 0;
      if (rem > 0) sb_push_text(sb, buf, (uz)r < rem ? (uz)r : rem);
    } else if (r == 0) {
      close(*fdp); *fdp = -1; break;
    } else {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      close(*fdp); *fdp = -1; break;
    }
  }
}

static void par_slot_drain_ipc_c(int *fdp, StrBuf *sb) {
  if (*fdp < 0) return;
  char buf[8192];
  for (;;) {
    ssize_t r = read(*fdp, buf, sizeof(buf));
    if (r > 0) {
      uz rem = sb->len < 71303168 ? (71303168 - sb->len) : 0;
      if (rem > 0) sb_push_text(sb, buf, (uz)r < rem ? (uz)r : rem);
    } else if (r == 0) {
      close(*fdp); *fdp = -1; break;
    } else {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      close(*fdp); *fdp = -1; break;
    }
  }
}

/* ---- Portable Polling Filesystem Watcher Snapshot ---- */
static void fs_watch_fmt_stat_c(char *buf, uz bsz, const struct stat *st) {
  char tc = S_ISDIR(st->st_mode) ? 'd' : (S_ISLNK(st->st_mode) ? 'l' : 'f');
  long long sec = (long long)st->st_mtime;
#if defined(__APPLE__)
  long long ns = (long long)st->st_mtimespec.tv_nsec;
#elif defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200809L
  long long ns = (long long)st->st_mtim.tv_nsec;
#else
  long long ns = 0;
#endif
  snprintf(buf, bsz, "%c:%lld:%lld%09lld", tc, (long long)st->st_size, sec, ns);
}

static void fs_watch_walk_c(cstr dir_path, cstr rel_prefix, int rec, int depth, Val *snap, uz *cnt) {
  if (depth > 32 || *cnt >= 4096) return;
  DIR *d = opendir(dir_path);
  if (!d) return;
  struct dirent *de;
  while ((de = readdir(d)) != NULL && *cnt < 4096) {
    cstr nm = de->d_name;
    if (STREQ(nm, ".") || STREQ(nm, "..")) continue;
    SB(fp);
    sb_s(&fp, dir_path);
    if (fp.len > 0 && fp.data[fp.len - 1] != '/') sb_c(&fp, '/');
    sb_s(&fp, nm);
    SB(rp);
    if (rel_prefix && *rel_prefix) { sb_s(&rp, rel_prefix); sb_c(&rp, '/'); }
    sb_s(&rp, nm);
    struct stat st;
    if (lstat(fp.data, &st) == 0) {
      char fbuf[96];
      fs_watch_fmt_stat_c(fbuf, sizeof(fbuf), &st);
      mputs(snap, rp.data, fbuf);
      (*cnt)++;
      if (rec && S_ISDIR(st.st_mode) && !S_ISLNK(st.st_mode)) {
        fs_watch_walk_c(fp.data, rp.data, rec, depth + 1, snap, cnt);
      }
    }
    free(fp.data);
    free(rp.data);
  }
  closedir(d);
}

static Val *fs_watch_snap_c(cstr path, int rec) {
  Val *snap = mkm();
  struct stat st;
  if (stat(path, &st) != 0) return snap;
  if (!S_ISDIR(st.st_mode)) {
    uz plen = strlen(path);
    while (plen > 1 && path[plen - 1] == '/') plen--;
    cstr slash = NULL;
    for (uz k = 0; k < plen; k++) if (path[k] == '/') slash = path + k;
    char *base = slash ? xstrdup_n(slash + 1, plen - (uz)(slash + 1 - path)) : xstrdup_n(path, plen);
    char fbuf[96];
    fs_watch_fmt_stat_c(fbuf, sizeof(fbuf), &st);
    mputs(snap, base, fbuf);
    free(base);
    return snap;
  }
  uz cnt = 0;
  fs_watch_walk_c(path, "", rec, 0, snap, &cnt);
  return snap;
}

static Val *call_builtin_async_c(cstr name, Val **args, uz argc, Env *env) {
  /* ---- Safe Synchronous Signal Trapping (cap: core) ---- */
  FN("sys/trap") {
    CHK_AC(2, 2);
    EXP_T(0, T_STR);
    int signo = 0;
    int idx = async_sig_idx_c(A0S, &signo);
    if (idx < 0) RERR("sys/trap: unsupported signal '%s' (allowed: INT TERM HUP USR1 USR2)", A0S);
    int mode = 0; /* 1=default, 2=ignore, 3=fn */
    if (args[1]->type == T_NIL || (args[1]->type == T_STR && STREQ(SS(args[1]), "default"))) mode = 1;
    else if (args[1]->type == T_STR && STREQ(SS(args[1]), "ignore")) mode = 2;
    else if (args[1]->type == T_FN || args[1]->type == T_PRIM) mode = 3;
    else RERR("sys/trap: handler must be fn, nil, \"default\", or \"ignore\"");
    /* POSIX nohup parity: never override SIGHUP inherited as SIG_IGN at startup */
    if (signo == SIGHUP && !g_sig_user_set[idx]) {
      struct sigaction cur;
      if (sigaction(signo, NULL, &cur) == 0 && !(cur.sa_flags & SA_SIGINFO) && cur.sa_handler == SIG_IGN) {
        return V_TRUE;
      }
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    g_sig_flags[idx] = 0;
    g_sig_user_set[idx] = 1;
    if (mode == 1) {
      g_sig_handlers[idx] = NULL;
      sa.sa_handler = SIG_DFL;
    } else if (mode == 2) {
      g_sig_handlers[idx] = NULL;
      sa.sa_handler = SIG_IGN;
    } else {
      g_sig_handlers[idx] = args[1];
      sa.sa_handler = async_os_sig_handler;
    }
    (void)sigaction(signo, &sa, NULL);
    return V_TRUE;
  }

  /* ---- Parallel Process Pool (cap: exec) ---- */
  FN("proc/parallel") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    EXP_T(0, T_LIST);
    i64 max_jobs = 4, def_to = 0;
    if (argc == 2) {
      EXP_T(1, T_MAP);
      int f = 0;
      Val *mv = mget(args[1], "max_jobs", &f);
      if (f) {
        if (!expect_t("proc/parallel max_jobs", mv, T_INT)) return V_NIL;
        if (mv->u.i < 1 || mv->u.i > 64) RERR("proc/parallel: max_jobs must be 1..64");
        max_jobs = mv->u.i;
      }
      Val *tv = mget(args[1], "timeout_ms", &f);
      if (f) {
        if (!expect_t("proc/parallel timeout_ms", tv, T_INT)) return V_NIL;
        if (tv->u.i < 1 || tv->u.i > 300000) RERR("proc/parallel: timeout_ms must be 1..300000");
        def_to = tv->u.i;
      }
    }
    uz njobs = LL(args[0]);
    if (njobs > 256) RERR("proc/parallel: too many jobs (limit: 256)");
    if (njobs == 0) return mkl();

    ParJobSpec *specs = (ParJobSpec *)xcalloc(njobs, sizeof(ParJobSpec));
    for (uz ji = 0; ji < njobs; ji++) {
      Val *jv = LI(args[0], ji);
      Val *av = NULL;
      specs[ji].timeout_ms = def_to;
      if (jv->type == T_LIST) {
        av = jv;
      } else if (jv->type == T_MAP) {
        int f = 0;
        av = mget(jv, "argv", &f);
        if (!f) { par_free_specs_c(specs, ji); RERR("proc/parallel: job %zu missing 'argv'", ji); }
        if (av->type != T_LIST) { par_free_specs_c(specs, ji); RERR("proc/parallel argv: type mismatch (expected list, got %s)", val_type_name(av->type)); }
        Val *sv = mget(jv, "stdin", &f);
        if (f) {
          if (sv->type != T_STR) { par_free_specs_c(specs, ji); RERR("proc/parallel stdin: type mismatch"); }
          specs[ji].stdin_data = SS(sv); specs[ji].stdin_len = SL(sv); specs[ji].has_stdin = 1;
        }
        Val *cv = mget(jv, "cwd", &f);
        if (f) {
          if (!expect_t("proc/parallel cwd", cv, T_STR)) { par_free_specs_c(specs, ji); return V_NIL; }
          struct stat cst;
          if (stat(SS(cv), &cst) != 0 || !S_ISDIR(cst.st_mode)) {
            par_free_specs_c(specs, ji);
            RERR("proc/parallel: invalid cwd '%s'", SS(cv));
          }
          specs[ji].cwd = SS(cv);
        }
        Val *ev = mget(jv, "env", &f);
        if (f) {
          if (ev->type != T_MAP) { par_free_specs_c(specs, ji); RERR("proc/parallel env: type mismatch"); }
          Val *em = mkm();
          for (uz ei = 0; ei < ML(ev); ei++) {
            if (!is_valid_env_name(MK(ev, ei))) {
              par_free_specs_c(specs, ji);
              RERR("proc/parallel: invalid env var name '%s'", MK(ev, ei));
            }
            char *vs = v2s(MV(ev, ei), 0);
            if (g_err || !vs) { free(vs); par_free_specs_c(specs, ji); return V_NIL; }
            mputs(em, MK(ev, ei), vs); free(vs);
          }
          specs[ji].env_map = em;
        }
        Val *tv = mget(jv, "timeout_ms", &f);
        if (f) {
          if (tv->type != T_INT || tv->u.i < 1 || tv->u.i > 300000) {
            par_free_specs_c(specs, ji);
            RERR("proc/parallel: timeout_ms must be 1..300000");
          }
          specs[ji].timeout_ms = tv->u.i;
        }
      } else {
        par_free_specs_c(specs, ji);
        RERR("proc/parallel: job %zu must be argv list or map", ji);
      }
      uz an = LL(av);
      if (an == 0) { par_free_specs_c(specs, ji); RERR("proc/parallel: job %zu argv must not be empty", ji); }
      specs[ji].argv = (char **)xcalloc(an + 1, sizeof(char *));
      specs[ji].argc = an;
      for (uz ai = 0; ai < an; ai++) {
        Val *ae = LI(av, ai);
        if (ae->type != T_STR) {
          par_free_specs_c(specs, ji + 1);
          RERR("proc/parallel argv: type mismatch (expected str, got %s)", val_type_name(ae->type));
        }
        specs[ji].argv[ai] = SS(ae);
      }
      specs[ji].argv[an] = NULL;
    }

    Val **results = (Val **)xcalloc(njobs, sizeof(Val *));
    uz cap_slots = (uz)max_jobs < njobs ? (uz)max_jobs : njobs;
    ParSlot *slots = (ParSlot *)xcalloc(cap_slots, sizeof(ParSlot));
    for (uz si = 0; si < cap_slots; si++) { slots[si].out_fd = -1; slots[si].err_fd = -1; }

    uz next_launch = 0, completed = 0;
    while (completed < njobs) {
      /* Launch jobs into free slots */
      for (uz si = 0; si < cap_slots && next_launch < njobs; si++) {
        if (slots[si].active) continue;
        uz ji = next_launch++;
        int op[2], ep[2];
        if (pipe(op) != 0) {
          Val *m = mkm(); mputi(m, "code", 127); mputs(m, "out", ""); mputs(m, "err", ""); mput(m, "timed_out", V_FALSE);
          results[ji] = m; completed++; continue;
        }
        if (pipe(ep) != 0) {
          close(op[0]); close(op[1]);
          Val *m = mkm(); mputi(m, "code", 127); mputs(m, "out", ""); mputs(m, "err", ""); mput(m, "timed_out", V_FALSE);
          results[ji] = m; completed++; continue;
        }
        FILE *in_tmp = NULL;
        if (specs[ji].has_stdin) {
          in_tmp = tmpfile();
          if (in_tmp) {
            if (specs[ji].stdin_len > 0) fwrite(specs[ji].stdin_data, 1, specs[ji].stdin_len, in_tmp);
            fflush(in_tmp);
            rewind(in_tmp);
            (void)lseek(fileno(in_tmp), 0, SEEK_SET);
          }
        }
        pid_t pid = fork();
        if (pid < 0) {
          close(op[0]); close(op[1]); close(ep[0]); close(ep[1]);
          if (in_tmp) fclose(in_tmp);
          Val *m = mkm(); mputi(m, "code", 127); mputs(m, "out", ""); mputs(m, "err", ""); mput(m, "timed_out", V_FALSE);
          results[ji] = m; completed++; continue;
        }
        if (pid == 0) {
          (void)setpgid(0, 0);
          async_reset_child_signals_c();
          async_close_all_fds_in_fork_c();
          for (uz j = 0; j < cap_slots; j++) {
            if (slots[j].active && slots[j].out_fd >= 0) close(slots[j].out_fd);
          }
          close(op[0]); close(ep[0]);
          dup2(op[1], STDOUT_FILENO); dup2(ep[1], STDERR_FILENO);
          close(op[1]); close(ep[1]);
          if (in_tmp) {
            dup2(fileno(in_tmp), STDIN_FILENO);
            fclose(in_tmp);
          } else {
            int dn = open("/dev/null", O_RDONLY);
            if (dn >= 0) { dup2(dn, STDIN_FILENO); close(dn); }
          }
          if (specs[ji].cwd && chdir(specs[ji].cwd) != 0) _exit(127);
          if (specs[ji].env_map) {
            for (uz ei = 0; ei < ML(specs[ji].env_map); ei++)
              setenv(MK(specs[ji].env_map, ei), SS(MV(specs[ji].env_map, ei)), 1);
          }
          execvp(specs[ji].argv[0], specs[ji].argv);
          _exit(127);
        }
        close(op[1]); close(ep[1]);
        if (in_tmp) fclose(in_tmp);
        (void)fcntl(op[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(ep[0], F_SETFD, FD_CLOEXEC);
        (void)net_set_nonblock_c(op[0]);
        (void)net_set_nonblock_c(ep[0]);
        slots[si].active = 1;
        slots[si].job_idx = ji;
        slots[si].pid = pid;
        slots[si].out_fd = op[0];
        slots[si].err_fd = ep[0];
        slots[si].deadline = specs[ji].timeout_ms > 0 ? (mono_now_ms() + specs[ji].timeout_ms) : 0;
        slots[si].timed_out = 0;
        sb_init(&slots[si].ob);
        sb_init(&slots[si].eb);
      }

      /* Build pollfd list for active slots */
      struct pollfd pfds[128];
      uz nfds = 0;
      i64 now = mono_now_ms();
      int poll_ms = 50;
      for (uz si = 0; si < cap_slots; si++) {
        if (!slots[si].active) continue;
        if (slots[si].out_fd >= 0 && nfds < 128) { pfds[nfds].fd = slots[si].out_fd; pfds[nfds].events = POLLIN; pfds[nfds].revents = 0; nfds++; }
        if (slots[si].err_fd >= 0 && nfds < 128) { pfds[nfds].fd = slots[si].err_fd; pfds[nfds].events = POLLIN; pfds[nfds].revents = 0; nfds++; }
        if (slots[si].deadline > 0) {
          i64 rem = slots[si].deadline - now;
          if (rem <= 0) poll_ms = 0;
          else if (rem < poll_ms) poll_ms = (int)rem;
        }
      }
      if (nfds > 0) {
        (void)poll(pfds, (nfds_t)nfds, poll_ms);
      } else {
        struct timespec slp; slp.tv_sec = 0; slp.tv_nsec = 10000000L;
        nanosleep(&slp, NULL);
      }

      now = mono_now_ms();
      for (uz si = 0; si < cap_slots; si++) {
        if (!slots[si].active) continue;
        par_slot_drain_fd_c(&slots[si].out_fd, &slots[si].ob);
        par_slot_drain_fd_c(&slots[si].err_fd, &slots[si].eb);
        if (slots[si].deadline > 0 && now >= slots[si].deadline && !slots[si].timed_out) {
          slots[si].timed_out = 1;
          (void)kill(-slots[si].pid, SIGKILL);
          (void)kill(slots[si].pid, SIGKILL);
          if (slots[si].out_fd >= 0) { close(slots[si].out_fd); slots[si].out_fd = -1; }
          if (slots[si].err_fd >= 0) { close(slots[si].err_fd); slots[si].err_fd = -1; }
        }
        int st = 0;
        pid_t wr;
        do { wr = waitpid(slots[si].pid, &st, slots[si].timed_out ? 0 : WNOHANG); }
        while (wr < 0 && errno == EINTR);
        if (wr > 0) {
          par_slot_drain_fd_c(&slots[si].out_fd, &slots[si].ob);
          par_slot_drain_fd_c(&slots[si].err_fd, &slots[si].eb);
          if (slots[si].out_fd >= 0) { close(slots[si].out_fd); slots[si].out_fd = -1; }
          if (slots[si].err_fd >= 0) { close(slots[si].err_fd); slots[si].err_fd = -1; }
          int code = slots[si].timed_out ? 124 : (WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 128));
          Val *m = mkm();
          mputi(m, "code", (i64)code);
          mput(m, "out", sb_to_val(&slots[si].ob));
          mput(m, "err", sb_to_val(&slots[si].eb));
          mput(m, "timed_out", mk_bool(slots[si].timed_out));
          results[slots[si].job_idx] = m;
          slots[si].active = 0;
          completed++;
        }
      }
    }

    Val *out_l = mkl();
    for (uz ji = 0; ji < njobs; ji++) {
      lpush(out_l, results[ji] ? results[ji] : V_NIL);
      free(specs[ji].argv);
    }
    free(slots); free(results); free(specs);
    return out_l;
  }

  /* ---- Parallel HTTP Batch (cap: http) ---- */
  FN("http/parallel") {
    CHK_AC(1, 2);
    if (!require_cap("http")) return V_NIL;
    EXP_T(0, T_LIST);
    i64 max_jobs = 4;
    if (argc == 2) {
      EXP_T(1, T_MAP);
      int f = 0;
      Val *mv = mget(args[1], "max_jobs", &f);
      if (f) {
        if (!expect_t("http/parallel max_jobs", mv, T_INT)) return V_NIL;
        if (mv->u.i < 1 || mv->u.i > 32) RERR("http/parallel: max_jobs must be 1..32");
        max_jobs = mv->u.i;
      }
    }
    uz nreqs = LL(args[0]);
    if (nreqs > 128) RERR("http/parallel: too many requests (limit: 128)");
    if (nreqs == 0) return mkl();

    /* Validate all request items upfront */
    Val **rmaps = (Val **)xcalloc(nreqs, sizeof(Val *));
    for (uz ri = 0; ri < nreqs; ri++) {
      Val *it = LI(args[0], ri);
      if (it->type == T_STR) {
        if (!validate_http_url_c(SS(it), SL(it), "http/parallel")) { free(rmaps); return V_NIL; }
        Val *rm = mkm(); mput(rm, "url", it); rmaps[ri] = rm;
      } else if (it->type == T_MAP) {
        int f = 0;
        Val *uv = mget(it, "url", &f);
        if (!f || uv->type != T_STR) { free(rmaps); RERR("http/parallel: missing required 'url' field"); }
        if (!validate_http_url_c(SS(uv), SL(uv), "http/parallel")) { free(rmaps); return V_NIL; }
        Val *mv = mget(it, "method", &f);
        if (f) {
          if (mv->type != T_STR || SL(mv) == 0 || SS(mv)[0] == '-' || !is_http_token_c(SS(mv), SL(mv))) {
            free(rmaps); RERR("http/parallel: invalid HTTP method");
          }
        }
        Val *bv = mget(it, "body", &f);
        if (f && bv->type != T_STR) { free(rmaps); RERR("http/parallel body: type mismatch"); }
        Val *hv = mget(it, "headers", &f);
        if (f) {
          if (hv->type != T_MAP) { free(rmaps); RERR("http/parallel headers: type mismatch"); }
          for (uz hi = 0; hi < ML(hv); hi++) {
            cstr hk = MK(hv, hi);
            if (strchr(hk, '\r') || strchr(hk, '\n') || !is_http_token_c(hk, strlen(hk))) {
              free(rmaps); RERR("http/parallel: invalid header name");
            }
            char *hvs = v2s(MV(hv, hi), 0);
            if (g_err || !hvs || strchr(hvs, '\r') || strchr(hvs, '\n')) {
              free(hvs); free(rmaps);
              if (!g_err) rerr("http/parallel: invalid newline in header");
              return V_NIL;
            }
            free(hvs);
          }
        }
        Val *tv = mget(it, "timeout_ms", &f);
        if (f && (tv->type != T_INT || tv->u.i <= 0)) { free(rmaps); RERR("http/parallel: timeout_ms must be > 0"); }
        int it_bb = 0;
        Val *ihv = mget(it, "include_headers", &f);
        if (f && ihv->type != T_BOOL) { free(rmaps); RERR("http/parallel include_headers: type mismatch"); }
        Val *bbv = mget(it, "body_bytes", &f);
        if (f) {
          if (bbv->type != T_BOOL) { free(rmaps); RERR("http/parallel body_bytes: type mismatch"); }
          it_bb = bbv->u.b ? 1 : 0;
        }
        Val *ofv = mget(it, "out_file", &f);
        if (f) {
          if (ofv->type != T_STR) { free(rmaps); RERR("http/parallel out_file: type mismatch"); }
          if (SL(ofv) == 0) { free(rmaps); RERR("http/parallel: out_file must not be empty"); }
          if (!require_cap("fs-write")) { free(rmaps); return V_NIL; }
          if (!require_fs_root_c(SS(ofv), 1)) { free(rmaps); return V_NIL; }
          if (it_bb) { free(rmaps); RERR("http/parallel: body_bytes and out_file are mutually exclusive"); }
        }
        rmaps[ri] = it;
      } else {
        free(rmaps); RERR("http/parallel: item %zu must be URL str or request map", ri);
      }
    }

    /* Fork up to max_jobs worker children reusing run_http_req_c */
    Val **results = (Val **)xcalloc(nreqs, sizeof(Val *));
    uz cap_slots = (uz)max_jobs < nreqs ? (uz)max_jobs : nreqs;
    ParSlot *slots = (ParSlot *)xcalloc(cap_slots, sizeof(ParSlot));
    for (uz si = 0; si < cap_slots; si++) { slots[si].out_fd = -1; slots[si].err_fd = -1; }

    uz next_launch = 0, completed = 0;
    while (completed < nreqs) {
      for (uz si = 0; si < cap_slots && next_launch < nreqs; si++) {
        if (slots[si].active) continue;
        uz ri = next_launch++;
        int op[2];
        if (pipe(op) != 0) {
          Val *m = mkm(); mput(m, "ok", V_FALSE); mputi(m, "status", 0); mputs(m, "body", ""); mputs(m, "error", "http/parallel: pipe failed");
          results[ri] = m; completed++; continue;
        }
        pid_t pid = fork();
        if (pid < 0) {
          close(op[0]); close(op[1]);
          Val *m = mkm(); mput(m, "ok", V_FALSE); mputi(m, "status", 0); mputs(m, "body", ""); mputs(m, "error", "http/parallel: fork failed");
          results[ri] = m; completed++; continue;
        }
        if (pid == 0) {
          async_reset_child_signals_c();
          for (uz j = 0; j < cap_slots; j++) {
            if (slots[j].active && slots[j].out_fd >= 0) close(slots[j].out_fd);
          }
          async_close_all_fds_in_fork_c();
          close(op[0]);
          mcp_clear_err_c();
          Val *res = run_http_req_c(rmaps[ri], "http/parallel");
          SB(jb);
          if (g_err || !res) {
            cstr em = g_err_msg ? g_err_msg : "request failed";
            sb_s(&jb, "{\"ok\":false,\"status\":0,\"body\":\"\",\"error\":");
            sb_push_json_str(&jb, em, strlen(em));
            sb_c(&jb, '}');
          } else {
            Val *rm = mkm();
            mput(rm, "ok", V_TRUE);
            int fs = 0, fh = 0, fb = 0, fn = 0;
            Val *sv = mget(res, "status", &fs);
            Val *hv = mget(res, "headers", &fh);
            Val *bv = mget(res, "body", &fb);
            Val *nv = mget(res, "bytes", &fn);
            mputi(rm, "status", (fs && sv->type == T_INT) ? sv->u.i : 0);
            if (fh) mput(rm, "headers", hv);
            mput(rm, "body", fb ? bv : mks(""));
            if (fn) mput(rm, "bytes", nv);
            mput(rm, "error", V_NIL);
            char *js = val_to_json(rm);
            if (js) { sb_s(&jb, js); free(js); }
            else sb_s(&jb, "{\"ok\":false,\"status\":0,\"body\":\"\",\"error\":\"http/parallel: serialize failed\"}");
          }
          uz off = 0;
          while (off < jb.len) {
            ssize_t w = write(op[1], jb.data + off, jb.len - off);
            if (w <= 0) break;
            off += (uz)w;
          }
          close(op[1]);
          _exit(0);
        }
        close(op[1]);
        (void)fcntl(op[0], F_SETFD, FD_CLOEXEC);
        (void)net_set_nonblock_c(op[0]);
        slots[si].active = 1;
        slots[si].job_idx = ri;
        slots[si].pid = pid;
        slots[si].out_fd = op[0];
        sb_init(&slots[si].ob);
      }

      struct pollfd pfds[64];
      uz nfds = 0;
      for (uz si = 0; si < cap_slots; si++) {
        if (slots[si].active && slots[si].out_fd >= 0 && nfds < 64) {
          pfds[nfds].fd = slots[si].out_fd; pfds[nfds].events = POLLIN; pfds[nfds].revents = 0; nfds++;
        }
      }
      if (nfds > 0) (void)poll(pfds, (nfds_t)nfds, 50);

      for (uz si = 0; si < cap_slots; si++) {
        if (!slots[si].active) continue;
        par_slot_drain_ipc_c(&slots[si].out_fd, &slots[si].ob);
        int st = 0;
        if (waitpid(slots[si].pid, &st, WNOHANG) > 0) {
          par_slot_drain_ipc_c(&slots[si].out_fd, &slots[si].ob);
          if (slots[si].out_fd >= 0) { close(slots[si].out_fd); slots[si].out_fd = -1; }
          mcp_clear_err_c();
          Val *parsed = slots[si].ob.len > 0 ? json_parse_str(slots[si].ob.data, slots[si].ob.len) : NULL;
          free(slots[si].ob.data);
          if (g_err || !parsed || parsed->type != T_MAP) {
            mcp_clear_err_c();
            parsed = mkm();
            mput(parsed, "ok", V_FALSE); mputi(parsed, "status", 0);
            mputs(parsed, "body", ""); mputs(parsed, "error", "http/parallel: worker failed");
          }
          results[slots[si].job_idx] = parsed;
          slots[si].active = 0;
          completed++;
        }
      }
    }

    Val *out_l = mkl();
    for (uz ri = 0; ri < nreqs; ri++) lpush(out_l, results[ri]);
    free(slots); free(results); free(rmaps);
    return out_l;
  }

  /* ---- Streaming Interactive Child Processes (cap: exec) ---- */
  FN("proc/spawn") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    EXP_T(0, T_LIST);
    uz an = LL(args[0]);
    if (an == 0) RERR("proc/spawn: argv list must not be empty");
    char **argv = (char **)xcalloc(an + 1, sizeof(char *));
    for (uz ai = 0; ai < an; ai++) {
      Val *ae = LI(args[0], ai);
      if (ae->type != T_STR) { free(argv); RERR("proc/spawn argv: type mismatch"); }
      argv[ai] = SS(ae);
    }
    argv[an] = NULL;

    cstr cwd = NULL;
    int merge_err = 0;
    int has_stderr = 0;
    int inherit_tty = 0;
    int want_ipc = 0;
    Val *env_map = NULL;
    if (argc == 2) {
      if (args[1]->type != T_MAP) { free(argv); RERR("proc/spawn opts: type mismatch (expected map)"); }
      int f = 0;
      Val *cv = mget(args[1], "cwd", &f);
      if (f) {
        if (!expect_t("proc/spawn cwd", cv, T_STR)) { free(argv); return V_NIL; }
        struct stat cst;
        if (stat(SS(cv), &cst) != 0 || !S_ISDIR(cst.st_mode)) {
          free(argv); RERR("proc/spawn: invalid cwd '%s'", SS(cv));
        }
        cwd = SS(cv);
      }
      Val *sv = mget(args[1], "stderr", &f);
      if (f) {
        if (sv->type != T_STR || (!STREQ(SS(sv), "null") && !STREQ(SS(sv), "merge"))) {
          free(argv); RERR("proc/spawn: stderr must be \"null\" or \"merge\"");
        }
        has_stderr = 1;
        merge_err = STREQ(SS(sv), "merge");
      }
      Val *itv = mget(args[1], "inherit_tty", &f);
      if (f) {
        if (!expect_t("proc/spawn inherit_tty", itv, T_BOOL)) { free(argv); return V_NIL; }
        inherit_tty = itv->u.b ? 1 : 0;
      }
      Val *ipv = mget(args[1], "ipc", &f);
      if (f) {
        if (!expect_t("proc/spawn ipc", ipv, T_BOOL)) { free(argv); return V_NIL; }
        want_ipc = ipv->u.b ? 1 : 0;
      }
      if (inherit_tty && has_stderr) {
        free(argv); RERR("proc/spawn: inherit_tty and stderr are mutually exclusive");
      }
      Val *ev = mget(args[1], "env", &f);
      if (f) {
        if (ev->type != T_MAP) { free(argv); RERR("proc/spawn env: type mismatch"); }
        env_map = mkm();
        for (uz ei = 0; ei < ML(ev); ei++) {
          if (!is_valid_env_name(MK(ev, ei))) { free(argv); RERR("proc/spawn: invalid env var name '%s'", MK(ev, ei)); }
          if (MV(ev, ei)->type == T_NIL) {
            mput(env_map, MK(ev, ei), V_NIL);
          } else {
            char *vs = v2s(MV(ev, ei), 0);
            if (g_err || !vs) { free(vs); free(argv); return V_NIL; }
            mputs(env_map, MK(ev, ei), vs); free(vs);
          }
        }
      }
    }

    int slot_idx = -1;
    for (int k = 0; k < ASYNC_MAX_PROCS; k++) {
      if (!g_aprocs[k].active) { slot_idx = k; break; }
    }
    if (slot_idx < 0) { free(argv); RERR("proc/spawn: maximum open handles exceeded (limit: 32)"); }

    int ip[2] = { -1, -1 }, op[2] = { -1, -1 }, ep[2] = { -1, -1 };
    int ipc_p2c[2] = { -1, -1 }, ipc_c2p[2] = { -1, -1 };
    int pipe_ok = 1;
    if (!inherit_tty) {
      if (pipe(ip) != 0) pipe_ok = 0;
      if (pipe_ok && pipe(op) != 0) pipe_ok = 0;
    }
    if (pipe_ok && pipe(ep) != 0) pipe_ok = 0;
    if (pipe_ok && want_ipc) {
      if (pipe(ipc_p2c) != 0) pipe_ok = 0;
      if (pipe_ok && pipe(ipc_c2p) != 0) pipe_ok = 0;
    }
    if (!pipe_ok) {
      if (ip[0] >= 0) { close(ip[0]); close(ip[1]); }
      if (op[0] >= 0) { close(op[0]); close(op[1]); }
      if (ep[0] >= 0) { close(ep[0]); close(ep[1]); }
      if (ipc_p2c[0] >= 0) { close(ipc_p2c[0]); close(ipc_p2c[1]); }
      if (ipc_c2p[0] >= 0) { close(ipc_c2p[0]); close(ipc_c2p[1]); }
      free(argv); RERR("proc/spawn: pipe failed");
    }
    (void)fcntl(ep[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = fork();
    if (pid < 0) {
      if (ip[0] >= 0) { close(ip[0]); close(ip[1]); }
      if (op[0] >= 0) { close(op[0]); close(op[1]); }
      close(ep[0]); close(ep[1]);
      if (ipc_p2c[0] >= 0) { close(ipc_p2c[0]); close(ipc_p2c[1]); }
      if (ipc_c2p[0] >= 0) { close(ipc_c2p[0]); close(ipc_c2p[1]); }
      free(argv); RERR("proc/spawn: fork failed");
    }
    if (pid == 0) {
      async_reset_child_signals_c();
      async_close_all_fds_in_fork_c();
      close(ep[0]);
      if (!inherit_tty) { close(ip[1]); close(op[0]); }
      if (want_ipc) { close(ipc_p2c[1]); close(ipc_c2p[0]); }
      int c_ep = ep[1];
      int c_in = inherit_tty ? -1 : ip[0];
      int c_out = inherit_tty ? -1 : op[1];
      int c_rfd = want_ipc ? ipc_p2c[0] : -1;
      int c_wfd = want_ipc ? ipc_c2p[1] : -1;
      if (async_lift_fd_c(&c_ep, 1) != 0 ||
          (!inherit_tty && (async_lift_fd_c(&c_in, 0) != 0 || async_lift_fd_c(&c_out, 0) != 0)) ||
          (want_ipc && (async_lift_fd_c(&c_rfd, 0) != 0 || async_lift_fd_c(&c_wfd, 0) != 0))) {
        int e = errno; ssize_t wr_ign = write(c_ep, &e, sizeof(e)); (void)wr_ign; _exit(127);
      }
      if (!inherit_tty) {
        dup2(c_in, STDIN_FILENO);
        dup2(c_out, STDOUT_FILENO);
        if (merge_err) {
          dup2(c_out, STDERR_FILENO);
        } else {
          int dn = open("/dev/null", O_WRONLY);
          if (dn >= 0) {
            if (dn != STDERR_FILENO) { dup2(dn, STDERR_FILENO); close(dn); }
          }
        }
        close(c_in); close(c_out);
      }
      if (want_ipc) {
        if (dup2(c_rfd, 3) < 0 || dup2(c_wfd, 4) < 0) {
          int e = errno; ssize_t wr_ign = write(c_ep, &e, sizeof(e)); (void)wr_ign; _exit(127);
        }
        (void)fcntl(3, F_SETFD, 0);
        (void)fcntl(4, F_SETFD, 0);
        close(c_rfd); close(c_wfd);
      }
      async_close_extra_fds_in_child_c(want_ipc ? 5 : 3, c_ep);
      if (cwd && chdir(cwd) != 0) {
        int e = errno; ssize_t wr_ign = write(c_ep, &e, sizeof(e)); (void)wr_ign; _exit(127);
      }
      if (env_map) {
        for (uz ei = 0; ei < ML(env_map); ei++) {
          if (MV(env_map, ei)->type == T_NIL) unsetenv(MK(env_map, ei));
          else setenv(MK(env_map, ei), SS(MV(env_map, ei)), 1);
        }
      }
      execvp(argv[0], argv);
      int e = errno;
      ssize_t wr_ign = write(c_ep, &e, sizeof(e)); (void)wr_ign;
      _exit(127);
    }
    close(ep[1]);
    if (!inherit_tty) { close(ip[0]); close(op[1]); }
    if (want_ipc) { close(ipc_p2c[0]); close(ipc_c2p[1]); }
    int child_err = 0;
    ssize_t er;
    do { er = read(ep[0], &child_err, sizeof(child_err)); } while (er < 0 && errno == EINTR);
    close(ep[0]);
    if (er > 0) {
      if (!inherit_tty) { close(ip[1]); close(op[0]); }
      if (want_ipc) { close(ipc_p2c[1]); close(ipc_c2p[0]); }
      int st = 0;
      while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
      cstr a0 = argv[0];
      free(argv);
      RERR("proc/spawn: failed to execute '%s'", a0);
    }
    free(argv);
    if (!inherit_tty) {
      (void)fcntl(ip[1], F_SETFD, FD_CLOEXEC);
      (void)fcntl(op[0], F_SETFD, FD_CLOEXEC);
      (void)net_set_nonblock_c(op[0]);
    }
    if (want_ipc) {
      (void)fcntl(ipc_p2c[1], F_SETFD, FD_CLOEXEC);
      (void)fcntl(ipc_c2p[0], F_SETFD, FD_CLOEXEC);
      (void)net_set_nonblock_c(ipc_c2p[0]);
    }
    signal(SIGPIPE, SIG_IGN);

    AsyncProc *ap = &g_aprocs[slot_idx];
    memset(ap, 0, sizeof(*ap));
    ap->active = 1;
    ap->id = g_aproc_next_id++;
    ap->pid = pid;
    ap->inherit_tty = inherit_tty;
    ap->in_fd = inherit_tty ? -1 : ip[1];
    ap->out_fd = inherit_tty ? -1 : op[0];
    ap->in_closed = inherit_tty ? 1 : 0;
    ap->eof = inherit_tty ? 1 : 0;
    sb_init(&ap->rbuf);
    ap->has_ipc = want_ipc;
    ap->ipc_wfd = want_ipc ? ipc_p2c[1] : -1;
    ap->ipc_rfd = want_ipc ? ipc_c2p[0] : -1;
    ap->ipc_wclosed = want_ipc ? 0 : 1;
    ap->ipc_eof = want_ipc ? 0 : 1;
    sb_init(&ap->ipc_rbuf);

    Val *hm = mkm();
    mputi(hm, "id", (i64)ap->id);
    mputi(hm, "pid", (i64)ap->pid);
    if (want_ipc) {
      Val *fds = mkl();
      lpush(fds, mki(3));
      lpush(fds, mki(4));
      mput(hm, "ipc_fds", fds);
    }
    return hm;
  }

  FN("proc/write") {
    CHK_AC(2, 3);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/write", args[0]);
    if (!ap) return V_NIL;
    EXP_T(1, T_STR);
    i64 to_ms = 0;
    if (argc == 3) {
      EXP_T(2, T_INT); to_ms = args[2]->u.i;
      if (to_ms < 1 || to_ms > 300000) RERR("proc/write: timeout_ms must be 1..300000");
    }
    if (ap->inherit_tty) RERR("proc/write: child stdio is inherited (inherit_tty: true)");
    if (ap->in_closed || ap->in_fd < 0) RERR("proc/write: stdin already closed");
    return async_write_fd_c("proc/write", &ap->in_fd, A1S, A1SL, to_ms, env, ap, ap->id, 0);
  }

  FN("proc/close-stdin") {
    CHK_AC(1, 1);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/close-stdin", args[0]);
    if (!ap) return V_NIL;
    if (ap->inherit_tty) RERR("proc/close-stdin: child stdio is inherited (inherit_tty: true)");
    if (!ap->in_closed && ap->in_fd >= 0) {
      close(ap->in_fd); ap->in_fd = -1; ap->in_closed = 1;
    }
    return V_TRUE;
  }

  FN("proc/read-line") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/read-line", args[0]);
    if (!ap) return V_NIL;
    i64 to_ms = 5000;
    if (argc == 2) {
      EXP_T(1, T_INT); to_ms = A1I;
      if (to_ms < 1 || to_ms > 300000) RERR("proc/read-line: timeout_ms must be 1..300000");
    }
    if (ap->inherit_tty) RERR("proc/read-line: child stdio is inherited (inherit_tty: true)");
    return async_read_line_fd_c("proc/read-line", &ap->out_fd, &ap->eof, &ap->discard_to_nl,
                                &ap->rbuf, to_ms, env, ap, ap->id, 0);
  }

  FN("proc/ipc-write") {
    CHK_AC(2, 3);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/ipc-write", args[0]);
    if (!ap) return V_NIL;
    EXP_T(1, T_STR);
    i64 to_ms = 0;
    if (argc == 3) {
      EXP_T(2, T_INT); to_ms = args[2]->u.i;
      if (to_ms < 1 || to_ms > 300000) RERR("proc/ipc-write: timeout_ms must be 1..300000");
    }
    if (!ap->has_ipc) RERR("proc/ipc-write: handle was not spawned with ipc:true");
    if (ap->ipc_wclosed || ap->ipc_wfd < 0) RERR("proc/ipc-write: IPC write end already closed");
    return async_write_fd_c("proc/ipc-write", &ap->ipc_wfd, A1S, A1SL, to_ms, env, ap, ap->id, 0);
  }

  FN("proc/ipc-read-line") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/ipc-read-line", args[0]);
    if (!ap) return V_NIL;
    i64 to_ms = 5000;
    if (argc == 2) {
      EXP_T(1, T_INT); to_ms = A1I;
      if (to_ms < 0 || to_ms > 300000) RERR("proc/ipc-read-line: timeout_ms must be 0..300000");
    }
    if (!ap->has_ipc) RERR("proc/ipc-read-line: handle was not spawned with ipc:true");
    return async_read_line_fd_c("proc/ipc-read-line", &ap->ipc_rfd, &ap->ipc_eof,
                                &ap->ipc_discard_to_nl, &ap->ipc_rbuf, to_ms, env, ap, ap->id, 0);
  }

  FN("proc/ipc-close") {
    CHK_AC(1, 1);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/ipc-close", args[0]);
    if (!ap) return V_NIL;
    if (!ap->has_ipc) RERR("proc/ipc-close: handle was not spawned with ipc:true");
    if (!ap->ipc_wclosed && ap->ipc_wfd >= 0) {
      close(ap->ipc_wfd); ap->ipc_wfd = -1; ap->ipc_wclosed = 1;
    }
    return V_TRUE;
  }

  /* ---- Child Capability IPC Pipe (cap: core) ---- */
  FN("ipc/available?") {
    CHK_AC(0, 0);
    return mk_bool(g_ipc_avail && g_ipc_rfd >= 0 && g_ipc_wfd >= 0);
  }

  FN("ipc/write") {
    CHK_AC(1, 2);
    EXP_T(0, T_STR);
    i64 to_ms = 0;
    if (argc == 2) {
      EXP_T(1, T_INT); to_ms = A1I;
      if (to_ms < 1 || to_ms > 300000) RERR("ipc/write: timeout_ms must be 1..300000");
    }
    if (!g_ipc_avail || g_ipc_wfd < 0) RERR("ipc/write: IPC channel is not available");
    return async_write_fd_c("ipc/write", &g_ipc_wfd, A0S, A0SL, to_ms, env, NULL, 0, 1);
  }

  FN("ipc/read-line") {
    CHK_AC(0, 1);
    i64 to_ms = 5000;
    if (argc == 1) {
      EXP_T(0, T_INT); to_ms = A0I;
      if (to_ms < 0 || to_ms > 300000) RERR("ipc/read-line: timeout_ms must be 0..300000");
    }
    if (!g_ipc_avail || g_ipc_rfd < 0) RERR("ipc/read-line: IPC channel is not available");
    return async_read_line_fd_c("ipc/read-line", &g_ipc_rfd, &g_ipc_eof, &g_ipc_discard_to_nl,
                                &g_ipc_rbuf, to_ms, env, NULL, 0, 1);
  }

  FN("ipc/close") {
    CHK_AC(0, 0);
    if (g_ipc_rfd >= 0) { close(g_ipc_rfd); g_ipc_rfd = -1; }
    if (g_ipc_wfd >= 0) { close(g_ipc_wfd); g_ipc_wfd = -1; }
    g_ipc_avail = 0;
    g_ipc_eof = 1;
    g_ipc_discard_to_nl = 0;
    if (g_ipc_rbuf_init) {
      free(g_ipc_rbuf.data);
      g_ipc_rbuf.data = NULL;
      g_ipc_rbuf.len = 0;
      g_ipc_rbuf.cap = 0;
      g_ipc_rbuf_init = 0;
    }
    return V_TRUE;
  }

  FN("proc/wait") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/wait", args[0]);
    if (!ap) return V_NIL;
    i64 to_ms = 0;
    if (argc == 2) {
      EXP_T(1, T_INT); to_ms = A1I;
      if (to_ms < 0 || to_ms > 300000) RERR("proc/wait: timeout_ms must be 0..300000");
    }
    int st = 0;
    pid_t wr = 0;
    int ap_id = ap->id;
    if (to_ms == 0) {
      for (;;) {
        if (g_sig_any) {
          dispatch_pending_signals_c(env);
          CHK_ERR();
          if (!ap->active || ap->id != ap_id) RERR("proc/wait: invalid or closed handle");
        }
        wr = waitpid(ap->pid, &st, 0);
        if (wr < 0 && errno == EINTR) continue;
        break;
      }
    } else {
      i64 dl = mono_now_ms() + to_ms;
      for (;;) {
        if (g_sig_any) {
          dispatch_pending_signals_c(env);
          CHK_ERR();
          if (!ap->active || ap->id != ap_id) RERR("proc/wait: invalid or closed handle");
        }
        wr = waitpid(ap->pid, &st, WNOHANG);
        if (wr < 0 && errno == EINTR) continue;
        if (wr != 0) break;
        i64 rem = dl - mono_now_ms();
        if (rem <= 0) {
          Val *tm = mkm(); mputi(tm, "code", -1); mput(tm, "timed_out", V_TRUE);
          return tm;
        }
        struct timespec slp; slp.tv_sec = 0; slp.tv_nsec = (rem < 10 ? rem : 10) * 1000000L;
        nanosleep(&slp, NULL);
      }
    }
    int code = (wr > 0) ? (WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 128)) : -1;
    if (ap->in_fd >= 0) { close(ap->in_fd); ap->in_fd = -1; }
    if (ap->out_fd >= 0) { close(ap->out_fd); ap->out_fd = -1; }
    if (ap->ipc_wfd >= 0) { close(ap->ipc_wfd); ap->ipc_wfd = -1; }
    if (ap->ipc_rfd >= 0) { close(ap->ipc_rfd); ap->ipc_rfd = -1; }
    free(ap->rbuf.data); ap->rbuf.data = NULL;
    free(ap->ipc_rbuf.data); ap->ipc_rbuf.data = NULL;
    ap->pid = -1; ap->active = 0;
    Val *rm = mkm(); mputi(rm, "code", (i64)code); mput(rm, "timed_out", V_FALSE);
    return rm;
  }

  FN("proc/kill") {
    CHK_AC(1, 2);
    if (!require_cap("exec")) return V_NIL;
    AsyncProc *ap = async_find_proc_c("proc/kill", args[0]);
    if (!ap) return V_NIL;
    int signo = SIGTERM;
    if (argc == 2) {
      EXP_T(1, T_STR);
      signo = async_kill_sig_c(A1S);
      if (signo < 0) RERR("proc/kill: unsupported signal '%s' (allowed: TERM KILL INT HUP USR1 USR2)", A1S);
    }
    if (ap->pid > 0) {
      if (kill(ap->pid, signo) != 0 && errno != ESRCH) RERR("proc/kill: kill failed");
    }
    return V_TRUE;
  }

  /* ---- Portable Polling Filesystem Watcher (cap: fs-read, --fs-root jailed) ---- */
  FN("fs/watch") {
    CHK_AC(3, 3);
    if (!require_cap("fs-read")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_MAP); REQ_FN(2);
    if (A0SL == 0) RERR("fs/watch: empty path");
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    struct stat chk_st;
    if (lstat(A0S, &chk_st) != 0) RERR("fs/watch: path does not exist: %s", A0S);

    i64 iv_ms = 100, to_ms = 5000, max_ev = 0;
    int rec = 0;
    Val *on_ready = NULL;
    int f = 0;
    Val *v = mget(args[1], "interval_ms", &f);
    if (f) {
      if (!expect_t("fs/watch interval_ms", v, T_INT)) return V_NIL;
      if (v->u.i < 20 || v->u.i > 60000) RERR("fs/watch: interval_ms must be 20..60000");
      iv_ms = v->u.i;
    }
    v = mget(args[1], "timeout_ms", &f);
    if (f) {
      if (!expect_t("fs/watch timeout_ms", v, T_INT)) return V_NIL;
      if (v->u.i < 0 || v->u.i > 3600000) RERR("fs/watch: timeout_ms must be 0..3600000");
      to_ms = v->u.i;
    }
    v = mget(args[1], "max_events", &f);
    if (f) {
      if (!expect_t("fs/watch max_events", v, T_INT)) return V_NIL;
      if (v->u.i < 0 || v->u.i > 1000000) RERR("fs/watch: max_events must be 0..1000000");
      max_ev = v->u.i;
    }
    v = mget(args[1], "recursive", &f);
    if (f && is_truthy(v)) rec = 1;
    v = mget(args[1], "on_ready", &f);
    if (f && v->type != T_NIL) {
      if (!req_fn("fs/watch", v)) return V_NIL;
      on_ready = v;
    }

    Val *prev = fs_watch_snap_c(A0S, rec);
    if (on_ready) {
      callv(on_ready, NULL, 0, env);
      CHK_STOP();
    }
    i64 t0 = mono_now_ms();

    i64 events = 0, polls = 0;
    for (;;) {
      if (max_ev > 0 && events >= max_ev) break;
      i64 slp_ms = iv_ms;
      if (to_ms > 0) {
        i64 el = mono_now_ms() - t0;
        if (el >= to_ms) break;
        if (to_ms - el < slp_ms) slp_ms = to_ms - el;
      }
      if (slp_ms > 0) {
        struct timespec ts;
        ts.tv_sec = (time_t)(slp_ms / 1000);
        ts.tv_nsec = (long)((slp_ms % 1000) * 1000000L);
        while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
          if (g_sig_any) { dispatch_pending_signals_c(env); CHK_ERR(); }
        }
        if (g_sig_any) { dispatch_pending_signals_c(env); CHK_ERR(); }
      }

      if (g_fs_root && !require_fs_root_c(A0S, 1)) return V_NIL;
      Val *cur = fs_watch_snap_c(A0S, rec);
      polls++;

      /* Build sorted unique union of keys from prev & cur */
      uz max_k = ML(prev) + ML(cur);
      cstr *keys = max_k > 0 ? (cstr *)xcalloc(max_k, sizeof(cstr)) : NULL;
      uz kn = 0;
      for (uz k = 0; k < ML(prev); k++) keys[kn++] = MK(prev, k);
      for (uz k = 0; k < ML(cur); k++) {
        int found = 0;
        (void)mget(prev, MK(cur, k), &found);
        if (!found) keys[kn++] = MK(cur, k);
      }
      if (kn > 1) qsort(keys, kn, sizeof(cstr), net_cmp_cstr_q);

      int stop_now = 0;
      for (uz k = 0; k < kn; k++) {
        int fo = 0, fn_c = 0;
        Val *ov = mget(prev, keys[k], &fo);
        Val *nv = mget(cur, keys[k], &fn_c);
        cstr kind = NULL;
        if (!fo && fn_c) kind = "created";
        else if (fo && !fn_c) kind = "deleted";
        else if (fo && fn_c && !STREQ(SS(ov), SS(nv))) kind = "modified";
        if (kind) {
          Val *evm = mkm();
          mputs(evm, "kind", kind);
          mputs(evm, "path", keys[k]);
          Val *ea[1] = { evm };
          Val *hr = callv(args[2], ea, 1, env);
          if (g_err || g_ctrl) { free(keys); return V_NIL; }
          events++;
          if (hr->type == T_BOOL && hr->u.b == 0) { stop_now = 1; break; }
          if (max_ev > 0 && events >= max_ev) { stop_now = 1; break; }
        }
      }
      free(keys);
      prev = cur;
      if (stop_now) break;
    }

    Val *out = mkm();
    mputi(out, "events", events);
    mputi(out, "polls", polls);
    return out;
  }

  return V_UNHANDLED;
}
