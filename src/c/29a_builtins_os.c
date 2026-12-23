/* @doc-c-module C99 OS Control, Locks & Telemetry | Symlink readlink/create, chmod, touch, atomic lockdir fs/with-lock, and host telemetry (hostname, user, uid, CPU, memory, disk). */
/* ---- Axis 3 OS Builtins: FS Metadata/Control, Atomic Locks & Machine Telemetry ---- */

#define LOCK_STACK_MAX 64
static char *g_lock_stack[LOCK_STACK_MAX];
static int g_lock_sp = 0;
static int g_lock_atexit_reg = 0;

static void lock_unlink_dir_c(cstr lp) {
  if (!lp || !*lp) return;
  SB(ob); sb_s(&ob, lp); sb_s(&ob, "/owner");
  unlink(ob.data);
  free(ob.data);
  rmdir(lp);
}

static void lock_cleanup_c(void) {
  while (g_lock_sp > 0) {
    g_lock_sp--;
    if (g_lock_stack[g_lock_sp]) {
      lock_unlink_dir_c(g_lock_stack[g_lock_sp]);
      free(g_lock_stack[g_lock_sp]);
      g_lock_stack[g_lock_sp] = NULL;
    }
  }
}

static void lock_read_boot_id_c(char *buf, uz sz) {
  buf[0] = '\0';
  FILE *f = fopen("/proc/sys/kernel/random/boot_id", "rb");
  if (!f) return;
  if (fgets(buf, (int)sz, f)) {
    uz l = strlen(buf);
    while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r' || buf[l - 1] == ' ')) l--;
    buf[l] = '\0';
  }
  fclose(f);
}

static int lock_read_proc_stat_c(i64 pid, char *state_out, i64 *start_out) {
  *state_out = '\0'; *start_out = 0;
  if (pid <= 0) return 0;
  char pbuf[64];
  snprintf(pbuf, sizeof(pbuf), "/proc/%lld/stat", (long long)pid);
  FILE *f = fopen(pbuf, "rb");
  if (!f) return 0;
  char line[1024];
  uz n = fread(line, 1, sizeof(line) - 1, f);
  fclose(f);
  line[n] = '\0';
  char *rp = strrchr(line, ')');
  if (!rp || rp[1] != ' ' || !rp[2]) return 0;
  *state_out = rp[2];
  /* Field 3 is state (rp+2); field 22 is starttime (skip 19 spaces after rp+2) */
  char *p = rp + 2;
  int field = 3;
  while (*p && field < 22) {
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
    field++;
  }
  if (field == 22 && *p >= '0' && *p <= '9') {
    i64 v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    *start_out = v;
  }
  return 1;
}

static void lock_write_owner_c(cstr lp) {
  char bid[96]; lock_read_boot_id_c(bid, sizeof(bid));
  char stc = '\0'; i64 stt = 0;
  (void)lock_read_proc_stat_c((i64)getpid(), &stc, &stt);
  SB(ob); sb_s(&ob, lp); sb_s(&ob, "/owner");
  int fd = open(ob.data, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd >= 0) {
    char info[192];
    int ilen = snprintf(info, sizeof(info), "%lld %s %lld\n",
                        (long long)getpid(), bid[0] ? bid : "-", (long long)stt);
    if (ilen > 0) {
      ssize_t wr = write(fd, info, (uz)ilen);
      (void)wr;
    }
    close(fd);
  }
  free(ob.data);
}

static int lock_try_reclaim_stale_c(cstr lp) {
  /* Serialize stale check + reclaim under a sibling meta-lock so two concurrent
   * waiters can never race and rename a freshly re-acquired live lock. */
  SB(mb); sb_s(&mb, lp); sb_s(&mb, ".reclaim.lock");
  if (mkdir(mb.data, 0700) != 0) {
    struct stat mst;
    if (lstat(mb.data, &mst) == 0 && S_ISDIR(mst.st_mode) && (time(NULL) - mst.st_mtime) >= 5) {
      (void)rmdir(mb.data);
    }
    free(mb.data);
    return 0;
  }
  int reclaimed = 0;
  SB(ob); sb_s(&ob, lp); sb_s(&ob, "/owner");
  FILE *f = fopen(ob.data, "rb");
  if (f) {
    int dead = 0;
    int parsed = 0;
    char line[256];
    line[0] = '\0';
    if (fgets(line, sizeof(line), f)) {
      long long opid = 0, ost = 0;
      char obid[96]; obid[0] = '\0';
      if (sscanf(line, "%lld %95s %lld", &opid, obid, &ost) >= 1 && opid > 0) {
        parsed = 1;
        char cbid[96]; lock_read_boot_id_c(cbid, sizeof(cbid));
        if (obid[0] && !STREQ(obid, "-") && cbid[0] && !STREQ(obid, cbid)) {
          dead = 1;
        } else if (kill((pid_t)opid, 0) != 0 && errno == ESRCH) {
          dead = 1;
        } else if (ost > 0) {
          char stc = '\0'; i64 cur_st = 0;
          if (lock_read_proc_stat_c((i64)opid, &stc, &cur_st)) {
            if (stc == 'Z' || (cur_st > 0 && cur_st != ost)) dead = 1;
          }
        }
      }
    }
    fclose(f);
    if (!parsed) {
      /* Crash mid-write left empty/corrupt owner file: reclaim if >= 2s old */
      struct stat ost_st;
      if (lstat(ob.data, &ost_st) == 0 && (time(NULL) - ost_st.st_mtime) >= 2) {
        dead = 1;
      }
    }
    free(ob.data);
    if (dead) {
      char rbuf[64];
      snprintf(rbuf, sizeof(rbuf), ".reclaim.%lld.%lld", (long long)getpid(), (long long)mono_now_ms());
      SB(rb); sb_s(&rb, lp); sb_s(&rb, rbuf);
      if (rename(lp, rb.data) == 0) {
        lock_unlink_dir_c(rb.data);
        reclaimed = 1;
      }
      free(rb.data);
    }
  } else {
    /* Owner killed between mkdir() and owner-file creation: safe rmdir only if empty & >= 2s old */
    struct stat st;
    if (lstat(lp, &st) == 0 && S_ISDIR(st.st_mode)) {
      time_t nowt = time(NULL);
      if (nowt - st.st_mtime >= 2) {
        if (rmdir(lp) == 0) reclaimed = 1;
      }
    }
  }
  (void)rmdir(mb.data);
  free(mb.data);
  return reclaimed;
}

static int parse_octal_mode_c(cstr s, uz len, i64 *out) {
  if (len == 0) return 0;
  i64 v = 0;
  FOR(i, len) {
    if (s[i] < '0' || s[i] > '7') return 0;
    v = v * 8 + (s[i] - '0');
    if (v > 4095) return 0;
  }
  *out = v;
  return 1;
}

static Val *call_builtin_os(cstr name, Val **args, uz argc, Env *env) {
  FN("fs/chmod") {
    CHK_AC(2, 2);
    if (!require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR);
    i64 mv = 0;
    if (args[1]->type == T_INT) {
      mv = A1I;
      if (mv < 0 || mv > 4095) RERR("fs/chmod: mode out of range (0..4095)");
    } else if (args[1]->type == T_STR) {
      if (!parse_octal_mode_c(A1S, A1SL, &mv)) RERR("fs/chmod: invalid octal mode '%s'", A1S);
    } else {
      RERR("fs/chmod: expected int or octal str mode");
    }
    if (A0SL == 0) RERR("fs/chmod: empty path");
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    if (chmod(A0S, (mode_t)mv) != 0) RERR("fs/chmod: failed on '%s'", A0S);
    return V_TRUE;
  }
  FN("fs/symlink") {
    if (!req2_cap(name, "fs-write", args, argc, T_STR, T_STR)) return V_NIL;
    if (A0SL == 0 || A1SL == 0) RERR("fs/symlink: empty path");
    int is_root = 0;
    if (!require_fs_root_ex_c(A1S, 0, &is_root)) return V_NIL;
    if (g_fs_root) {
      if (is_root) RERR("fs/symlink: cannot overwrite fs-root itself");
      if (A0S[0] == '/') {
        if (!require_fs_root_c(A0S, 1)) return V_NIL;
      } else {
        const char *sl = strrchr(A1S, '/');
        SB(jb);
        if (!sl) sb_c(&jb, '.');
        else if (sl == A1S) sb_c(&jb, '/');
        else sb_n(&jb, A1S, (uz)(sl - A1S));
        sb_c(&jb, '/'); sb_n(&jb, A0S, A0SL);
        int ok = require_fs_root_c(jb.data, 1);
        free(jb.data);
        if (!ok) return V_NIL;
      }
    }
    struct stat lst;
    if (lstat(A1S, &lst) == 0) RERR("fs/symlink: destination already exists '%s'", A1S);
    if (symlink(A0S, A1S) != 0) RERR("fs/symlink: failed '%s' -> '%s'", A0S, A1S);
    return V_TRUE;
  }
  FN("fs/readlink") {
    if (!req1_cap(name, "fs-read", args, argc, T_STR)) return V_NIL;
    if (A0SL == 0) RERR("fs/readlink: cannot readlink ''");
    if (!require_fs_root_c(A0S, 0)) return V_NIL;
    uz cap = 256;
    char *buf = (char *)malloc(cap);
    if (!buf) abort();
    for (;;) {
      ssize_t n = readlink(A0S, buf, cap);
      if (n < 0) { free(buf); RERR("fs/readlink: cannot readlink '%s'", A0S); }
      if ((uz)n < cap) {
        Val *v = mk_str_n(buf, (uz)n);
        free(buf);
        return v;
      }
      cap *= 2;
      buf = (char *)xrealloc(buf, cap);
    }
  }
  FN("fs/touch") {
    CHK_AC(1, 2);
    if (!require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR);
    int has_mt = 0; i64 mt = 0;
    if (argc == 2) {
      EXP_T(1, T_INT);
      mt = A1I;
      if (mt < INT64_C(-62135596800) || mt > INT64_C(253402300799))
        RERR("fs/touch: mtime out of ISO-8601 range (0001..9999)");
      has_mt = 1;
    }
    if (A0SL == 0) RERR("fs/touch: empty path");
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    struct stat st;
    if (stat(A0S, &st) != 0) {
      int fd = open(A0S, O_CREAT | O_WRONLY, 0666);
      if (fd < 0) RERR("fs/touch: failed on '%s'", A0S);
      close(fd);
    }
    struct timespec ts[2];
    if (has_mt) {
      ts[0].tv_sec = (time_t)mt; ts[0].tv_nsec = 0;
      ts[1].tv_sec = (time_t)mt; ts[1].tv_nsec = 0;
    } else {
      ts[0].tv_sec = 0; ts[0].tv_nsec = UTIME_NOW;
      ts[1].tv_sec = 0; ts[1].tv_nsec = UTIME_NOW;
    }
    if (utimensat(AT_FDCWD, A0S, ts, 0) != 0) RERR("fs/touch: failed on '%s'", A0S);
    return V_TRUE;
  }
  FN("fs/with-lock") {
    CHK_AC(2, 3);
    if (!require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR);
    REQ_FN(1);
    i64 timeout_ms = 5000;
    if (argc == 3) {
      EXP_T(2, T_INT);
      timeout_ms = args[2]->u.i;
      if (timeout_ms < 0) RERR("fs/with-lock: timeout_ms must be >= 0");
    }
    if (A0SL == 0) RERR("fs/with-lock: empty path");
    int is_root = 0;
    if (!require_fs_root_ex_c(A0S, 0, &is_root)) return V_NIL;
    if (g_fs_root && is_root) RERR("fs/with-lock: cannot lock fs-root itself");
    i64 t0 = mono_now_ms();
    int got = 0;
    for (;;) {
      if (g_sig_any) { dispatch_pending_signals_c(env); CHK_ERR(); }
      if (mkdir(A0S, 0700) == 0) { got = 1; break; }
      if (errno != EEXIST) RERR("fs/with-lock: cannot create lock '%s'", A0S);
      if (lock_try_reclaim_stale_c(A0S)) continue;
      if (mono_now_ms() - t0 >= timeout_ms) break;
      struct timespec slp; slp.tv_sec = 0; slp.tv_nsec = 20000000L;
      nanosleep(&slp, NULL);
    }
    if (!got) RERR("fs/with-lock: timeout acquiring lock '%s'", A0S);
    lock_write_owner_c(A0S);
    if (!g_lock_atexit_reg) { atexit(lock_cleanup_c); g_lock_atexit_reg = 1; }
    char *lp = xstrdup(A0S);
    int pushed = 0;
    if (g_lock_sp < LOCK_STACK_MAX) { g_lock_stack[g_lock_sp++] = lp; pushed = 1; }
    Val *res = callv(args[1], NULL, 0, env);
    if (pushed && g_lock_sp > 0 && g_lock_stack[g_lock_sp - 1] == lp) {
      g_lock_sp--;
      g_lock_stack[g_lock_sp] = NULL;
    }
    lock_unlink_dir_c(lp);
    free(lp);
    CHK_ERR();
    return res;
  }

  /* Machine Telemetry (cap: sys-info) */
  FN("sys/hostname") {
    CHK_AC(0, 0);
    if (!require_cap("sys-info")) return V_NIL;
    char buf[256];
    if (gethostname(buf, sizeof(buf) - 1) != 0) RERR("sys/hostname: unavailable");
    buf[sizeof(buf) - 1] = '\0';
    return mks(buf);
  }
  FN("sys/uid") {
    CHK_AC(0, 0);
    if (!require_cap("sys-info")) return V_NIL;
    return mki((i64)geteuid());
  }
  FN("sys/user") {
    CHK_AC(0, 0);
    if (!require_cap("sys-info")) return V_NIL;
    struct passwd *pw = getpwuid(geteuid());
    if (pw && pw->pw_name && *pw->pw_name) return mks(pw->pw_name);
    cstr u = getenv("USER");
    if (u && *u) return mks(u);
    char buf[32]; snprintf(buf, sizeof(buf), "%lu", (unsigned long)geteuid());
    return mks(buf);
  }
  FN("sys/cpu-count") {
    CHK_AC(0, 0);
    if (!require_cap("sys-info")) return V_NIL;
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1;
    return mki((i64)n);
  }
  FN("sys/mem") {
    CHK_AC(0, 0);
    if (!require_cap("sys-info")) return V_NIL;
    i64 tot = -1, fre = -1, avail = -1;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
      char ln[256];
      while (fgets(ln, sizeof(ln), f)) {
        unsigned long long kb = 0;
        if (sscanf(ln, "MemTotal: %llu", &kb) == 1) tot = (i64)(kb * 1024ULL);
        else if (sscanf(ln, "MemFree: %llu", &kb) == 1) fre = (i64)(kb * 1024ULL);
        else if (sscanf(ln, "MemAvailable: %llu", &kb) == 1) avail = (i64)(kb * 1024ULL);
      }
      fclose(f);
      if (avail < 0) avail = fre;
    }
    if (tot < 0) RERR("sys/mem: unavailable");
    Val *m = mkm();
    mputi(m, "total", tot); mputi(m, "free", fre); mputi(m, "avail", avail);
    return m;
  }
  FN("sys/disk") {
    CHK_AC(0, 1);
    if (!require_cap("sys-info")) return V_NIL;
    cstr dp = ".";
    if (argc == 1) { EXP_T(0, T_STR); dp = A0S; }
    if (!*dp) RERR("sys/disk: empty path");
    if (!require_fs_root_c(dp, 1)) return V_NIL;
    struct statvfs sv;
    if (statvfs(dp, &sv) != 0) RERR("sys/disk: cannot stat '%s'", dp);
    u64 bs = (u64)(sv.f_frsize ? sv.f_frsize : sv.f_bsize);
    Val *m = mkm();
    mputi(m, "total", (i64)((u64)sv.f_blocks * bs));
    mputi(m, "free",  (i64)((u64)sv.f_bfree  * bs));
    mputi(m, "avail", (i64)((u64)sv.f_bavail * bs));
    return m;
  }

  return V_UNHANDLED;
}
