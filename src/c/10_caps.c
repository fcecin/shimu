/* @doc-c-module C99 Capability Scanner & Sandbox | Zero-fork PATH capability scanner, monotonic --allow/--deny/--fs-root enforcement, effect tracing, and --spec builder. */
/* ---- Startup Capability Scanner & Sandbox (zero forks!) ------------------ */
static cstr CAP_CORE     = "builtin-c";
static cstr CAP_ENV      = "builtin-c";
static cstr CAP_FS_READ  = "builtin-c";
static cstr CAP_FS_WRITE = "builtin-c";
static cstr CAP_EXEC     = NULL;
static cstr CAP_CC       = NULL;
static int  CAP_CC_IS_ZIG = 0;
static char CAP_CC_BUF[PATH_MAX];
static cstr CAP_MATH     = NULL;
static cstr CAP_JSON_Q   = NULL;
static cstr CAP_REGEX    = NULL;
static cstr CAP_HASH     = NULL;
static cstr CAP_HTTP     = NULL;
static cstr CAP_B64      = NULL;
static cstr CAP_GIT      = NULL;
static cstr CAP_FS_RICH  = NULL;
static cstr CAP_SYS_INFO   = "builtin-c";
static cstr CAP_DESKTOP    = NULL;
static cstr CAP_NET        = "builtin-c";
static cstr CAP_NET_LISTEN = "builtin-c";
static cstr CAP_AUDIO      = NULL;
static cstr CAP_GUI        = "headless";

#if defined(__wasm__)
static cstr CAP_OS = "wasm";
#elif defined(__shivm__)
static cstr CAP_OS = "shivm";
#elif defined(_WIN32) || defined(__CYGWIN__)
static cstr CAP_OS = "windows";
#elif defined(__APPLE__)
static cstr CAP_OS = "macos";
#elif defined(__linux__)
static cstr CAP_OS = "linux";
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
static cstr CAP_OS = "bsd";
#else
static cstr CAP_OS = "unknown";
#endif

#if defined(__wasm__)
static cstr CAP_ARCH = "wasm32";
#elif defined(__shivm__)
static cstr CAP_ARCH = "shivm0";
#elif defined(__x86_64__) || defined(_M_X64)
static cstr CAP_ARCH = "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
static cstr CAP_ARCH = "arm64";
#elif defined(__riscv) && (__riscv_xlen == 64)
static cstr CAP_ARCH = "riscv64";
#elif defined(__arm__) || defined(_M_ARM)
static cstr CAP_ARCH = "arm";
#elif defined(__i386__) || defined(_M_IX86)
static cstr CAP_ARCH = "x86";
#elif defined(__powerpc64__) && defined(__LITTLE_ENDIAN__)
static cstr CAP_ARCH = "ppc64le";
#elif defined(__s390x__)
static cstr CAP_ARCH = "s390x";
#else
static cstr CAP_ARCH = "unknown";
#endif

static int g_sandbox_has_allow = 0;
static char *g_sandbox_allow = NULL;
static char *g_sandbox_deny  = NULL;
static char *g_fs_root       = NULL;
static cstr g_trace_path    = NULL;

static void emit_trace_line_c(cstr fn, cstr cap, cstr tgt) {
  if (!g_trace_path || !*g_trace_path) return;
  if (!tgt) tgt = "";
  SB(ln);
  sb_s(&ln, "{\"fn\":"); sb_push_json_str(&ln, fn, strlen(fn));
  sb_s(&ln, ",\"cap\":"); sb_push_json_str(&ln, cap, strlen(cap));
  sb_s(&ln, ",\"target\":"); sb_push_json_str(&ln, tgt, strlen(tgt));
  sb_s(&ln, "}\n");
  if (STREQ(g_trace_path, "-")) {
    fwrite(ln.data, 1, ln.len, stderr);
    fflush(stderr);
  } else {
    FILE *f = fopen(g_trace_path, "ab");
    if (f) { fwrite(ln.data, 1, ln.len, f); fclose(f); }
  }
  free(ln.data);
}

static void maybe_trace_effect_c(cstr fn, Val **args, uz argc, Val *ret) {
  if (!g_trace_path || !*g_trace_path) return;
  cstr cap = NULL;
  char *tgt = NULL;
  if (STREQ(fn, "env/get")) {
    cap = "env";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "env/all")) {
    cap = "env";
    tgt = xstrdup("*");
  } else if (STREQ(fn, "gfx/blit-rgb") && argc >= 2 && args[1]->type == T_STR) {
    cap = "fs-read";
    tgt = v2s(args[1], 0);
  } else if (STREQ(fn, "fs/exists?") || STREQ(fn, "fs/dir?") || STREQ(fn, "fs/file?") ||
         STREQ(fn, "fs/symlink?") || STREQ(fn, "fs/realpath") || STREQ(fn, "fs/readlink") ||
         STREQ(fn, "fs/stat") || STREQ(fn, "fs/read") || STREQ(fn, "fs/read-bytes") ||
         STREQ(fn, "fs/list") || STREQ(fn, "fs/walk") || STREQ(fn, "fs/watch") || STREQ(fn, "load") ||
         STREQ(fn, "import") || STREQ(fn, "sys/which") ||
         STREQ(fn, "cmd/resolve") || STREQ(fn, "cmd/list")) {
    cap = "fs-read";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "fs/glob")) {
    cap = "fs-read";
    tgt = (argc >= 2) ? v2s(args[1], 0) : xstrdup(".");
  } else if (STREQ(fn, "fs/write") || STREQ(fn, "fs/write-bytes") || STREQ(fn, "fs/write-atomic") ||
         STREQ(fn, "fs/write-bytes-atomic") ||
         STREQ(fn, "fs/append") || STREQ(fn, "fs/mkdir") || STREQ(fn, "fs/rm") ||
         STREQ(fn, "fs/chmod") || STREQ(fn, "fs/touch") || STREQ(fn, "fs/with-lock")) {
    cap = "fs-write";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "fs/mktemp")) {
    cap = "fs-write";
    tgt = v2s(ret, 0);
  } else if (STREQ(fn, "fs/mv") || STREQ(fn, "fs/copy") || STREQ(fn, "fs/symlink") || STREQ(fn, "self/bundle")) {
    cap = "fs-write";
    if (argc >= 2) {
      char *s1 = v2s(args[0], 0), *s2 = v2s(args[1], 0);
      SB(tsb); sb_s(&tsb, s1); sb_s(&tsb, " -> "); sb_s(&tsb, s2);
      free(s1); free(s2); tgt = tsb.data;
    }
  } else if (STREQ(fn, "sh/exec")) {
    cap = "exec";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "proc/run") || STREQ(fn, "proc/spawn")) {
    cap = "exec";
    if (argc >= 1 && args[0]->type == T_LIST && LL(args[0]) >= 1)
      tgt = v2s(LI(args[0], 0), 0);
  } else if (STREQ(fn, "proc/parallel")) {
    cap = "exec";
    if (argc >= 1 && args[0]->type == T_LIST) {
      char nb[48]; snprintf(nb, sizeof(nb), "%zu jobs", LL(args[0])); tgt = xstrdup(nb);
    }
  } else if (STREQ(fn, "proc/write") || STREQ(fn, "proc/close-stdin") || STREQ(fn, "proc/read-line") ||
             STREQ(fn, "proc/ipc-write") || STREQ(fn, "proc/ipc-read-line") || STREQ(fn, "proc/ipc-close") ||
             STREQ(fn, "proc/wait") || STREQ(fn, "proc/kill")) {
    cap = "exec";
    if (argc >= 1 && args[0]->type == T_MAP) {
      int f = 0; Val *iv = mget(args[0], "id", &f);
      if (f) { char *is = v2s(iv, 0); SB(tsb); sb_c(&tsb, '#'); sb_s(&tsb, is); free(is); tgt = tsb.data; }
    }
  } else if (STREQ(fn, "http/get") || STREQ(fn, "http/post")) {
    cap = "http";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "http/download")) {
    char *u = (argc >= 1) ? v2s(args[0], 0) : xstrdup("");
    char *d = (argc >= 2) ? v2s(args[1], 0) : xstrdup("");
    emit_trace_line_c(fn, "http", u);
    emit_trace_line_c(fn, "fs-write", d);
    free(u); free(d);
    return;
  } else if (STREQ(fn, "http/parallel")) {
    char nb[48]; nb[0] = '\0';
    if (argc >= 1 && args[0]->type == T_LIST) snprintf(nb, sizeof(nb), "%zu reqs", LL(args[0]));
    emit_trace_line_c(fn, "http", nb);
    if (argc >= 1 && args[0]->type == T_LIST) {
      for (uz pi = 0; pi < LL(args[0]); pi++) {
        Val *it = LI(args[0], pi);
        if (it->type == T_MAP) {
          int fo = 0; Val *ov = mget(it, "out_file", &fo);
          if (fo && ov->type == T_STR) emit_trace_line_c(fn, "fs-write", SS(ov));
        }
      }
    }
    return;
  } else if (STREQ(fn, "http/req")) {
    char *u = NULL, *of = NULL;
    if (argc >= 1 && args[0]->type == T_MAP) {
      int f = 0; Val *uv = mget(args[0], "url", &f);
      if (f) u = v2s(uv, 0);
      int fo = 0; Val *ov = mget(args[0], "out_file", &fo);
      if (fo && ov->type == T_STR) of = v2s(ov, 0);
    }
    emit_trace_line_c(fn, "http", u ? u : "");
    if (of) emit_trace_line_c(fn, "fs-write", of);
    free(u); free(of);
    return;
  } else if (STREQ(fn, "git/status") || STREQ(fn, "git/rev")) {
    cap = "git";
    tgt = (argc >= 1) ? v2s(args[0], 0) : xstrdup(".");
  } else if (STREQ(fn, "self/bootstrap")) {
    cap = "fs-write";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "self/compile") || STREQ(fn, "self/install")) {
    cap = "c-compiler";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "c/run")) {
    cap = "c-compiler";
  } else if (STREQ(fn, "cc/build")) {
    int is_s0 = 0;
    if (argc >= 1 && args[0]->type == T_MAP) {
      int f = 0;
      Val *vs0 = mget(args[0], "stage0", &f);
      if (f && is_truthy(vs0)) is_s0 = 1;
      Val *v = mget(args[0], "cache", &f);
      if (!f || v->type != T_STR || SS(v)[0] == '\0') v = mget(args[0], "out", &f);
      if (!f || v->type != T_STR || SS(v)[0] == '\0') v = mget(args[0], "src", &f);
      if (f && v->type == T_STR) tgt = xstrdup(SS(v));
      else {
        Val *sv = mget(args[0], "srcs", &f);
        if (f && sv->type == T_LIST && LL(sv) >= 1) tgt = v2s(LI(sv, 0), 0);
      }
    }
    cap = is_s0 ? "fs-write" : "c-compiler";
  } else if (STREQ(fn, "cc/exec")) {
    emit_trace_line_c(fn, "exec", "");
    emit_trace_line_c(fn, "fs-write", "");
    return;
  } else if (STREQ(fn, "sys/hostname") || STREQ(fn, "sys/user") || STREQ(fn, "sys/uid") ||
         STREQ(fn, "sys/cpu-count") || STREQ(fn, "sys/mem")) {
    cap = "sys-info";
    tgt = xstrdup("");
  } else if (STREQ(fn, "sys/disk")) {
    cap = "sys-info";
    tgt = (argc >= 1) ? v2s(args[0], 0) : xstrdup(".");
  } else if (STREQ(fn, "ui/clip-get") || STREQ(fn, "ui/clip-set")) {
    cap = "desktop";
    tgt = xstrdup("");
  } else if (STREQ(fn, "ui/notify") || STREQ(fn, "ui/open")) {
    cap = "desktop";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "net/dns") || STREQ(fn, "net/unix-req")) {
    cap = "net";
    if (argc >= 1) tgt = v2s(args[0], 0);
  } else if (STREQ(fn, "net/port-open?") || STREQ(fn, "net/tcp-req")) {
    cap = "net";
    if (argc >= 2) {
      char *s1 = v2s(args[0], 0), *s2 = v2s(args[1], 0);
      SB(tsb); sb_s(&tsb, s1); sb_c(&tsb, ':'); sb_s(&tsb, s2);
      free(s1); free(s2); tgt = tsb.data;
    }
  } else if (STREQ(fn, "http/serve")) {
    cap = "net-listen";
    if (argc >= 1 && args[0]->type == T_MAP) {
      int f1 = 0, f2 = 0;
      Val *hv = mget(args[0], "host", &f1), *pv = mget(args[0], "port", &f2);
      char *s1 = f1 ? v2s(hv, 0) : xstrdup("127.0.0.1");
      char *s2 = f2 ? v2s(pv, 0) : xstrdup("0");
      SB(tsb); sb_s(&tsb, s1); sb_c(&tsb, ':'); sb_s(&tsb, s2);
      free(s1); free(s2); tgt = tsb.data;
    }
  } else if (STREQ(fn, "audio/play") || STREQ(fn, "audio/open") || STREQ(fn, "audio/write") ||
             STREQ(fn, "audio/write-pcm") || STREQ(fn, "audio/close")) {
    cap = "audio";
    if (STREQ(fn, "audio/play") && argc >= 1 && args[0]->type == T_LIST) {
      char nb[48]; snprintf(nb, sizeof(nb), "%zu bytes", LL(args[0])); tgt = xstrdup(nb);
    }
  } else if (STREQ(fn, "gfx/open") || STREQ(fn, "gfx/present") || STREQ(fn, "gfx/poll-event") ||
             STREQ(fn, "gfx/push-event") || STREQ(fn, "gfx/set-title") || STREQ(fn, "gfx/close") ||
             STREQ(fn, "gfx/loop")) {
    cap = "gui";
    if (STREQ(fn, "gfx/open") && argc >= 2 && args[0]->type == T_INT && args[1]->type == T_INT) {
      char nb[64]; snprintf(nb, sizeof(nb), "%lldx%lld", args[0]->u.i, args[1]->u.i); tgt = xstrdup(nb);
    }
  } else {
    return;
  }
  emit_trace_line_c(fn, cap, tgt ? tgt : "");
  free(tgt);
}

static cstr ALL_CAP_NAMES[] = {
  "core", "env", "fs-read", "fs-write", "exec", "c-compiler",
  "math-float", "json-query", "regex", "crypto-hash", "http",
  "base64", "git", "fs-rich", "sys-info", "desktop", "net", "net-listen", "audio", "gui", NULL
};

static int is_known_cap(cstr name, uz nlen) {
  for (int i = 0; ALL_CAP_NAMES[i]; i++) {
    if (strlen(ALL_CAP_NAMES[i]) == nlen && memcmp(ALL_CAP_NAMES[i], name, nlen) == 0)
      return 1;
  }
  return 0;
}

static int validate_cap_csv(cstr csv, cstr flag_name) {
  if (!csv || !*csv) return 1;
  cstr p = csv;
  while (*p) {
    cstr comma = strchr(p, ',');
    uz len = comma ? (uz)(comma - p) : strlen(p);
    if (len > 0 && !is_known_cap(p, len)) {
      if (flag_name) {
        char *bad = xstrdup_n(p, len);
        fprintf(stderr, "shimu: unknown capability in %s: %s (valid: core env fs-read fs-write exec c-compiler math-float json-query regex crypto-hash http base64 git fs-rich sys-info desktop net net-listen audio gui)\n", flag_name, bad);
        free(bad);
      }
      return 0;
    }
    if (!comma) break;
    p = comma + 1;
  }
  return 1;
}

static int csv_contains(cstr csv, cstr needle) {
  if (!csv || !*csv) return 0;
  uz nlen = strlen(needle);
  cstr p = csv;
  while (*p) {
    cstr comma = strchr(p, ',');
    uz len = comma ? (uz)(comma - p) : strlen(p);
    if (len == nlen && memcmp(p, needle, nlen) == 0) return 1;
    if (!comma) break;
    p = comma + 1;
  }
  return 0;
}

static int cap_is_denied(cstr name) {
  if (STREQ(name, "core")) return 0;
  if (g_sandbox_deny && csv_contains(g_sandbox_deny, name)) return 1;
  /* fs-rich reflects host tool availability; permitted iff fs-read or fs-write is permitted */
  if (STREQ(name, "fs-rich")) {
    if (cap_is_denied("fs-read") && cap_is_denied("fs-write")) return 1;
    return 0;
  }
  if (STREQ(name, "crypto-hash") || STREQ(name, "base64")) {
    /* Built-in pure computation: permitted under any --allow unless explicitly listed in --deny */
    return 0;
  }
  if (g_sandbox_has_allow) {
    return (g_sandbox_allow && csv_contains(g_sandbox_allow, name)) ? 0 : 1;
  }
  return 0;
}

static char *norm_cap_csv_c(cstr csv, cstr base) {
  SB(sb);
  if (base && *base) sb_s(&sb, base);
  if (csv && *csv) {
    cstr p = csv;
    while (*p) {
      cstr comma = strchr(p, ',');
      uz len = comma ? (uz)(comma - p) : strlen(p);
      if (len > 0) {
        char *tok = xstrdup_n(p, len);
        if (!csv_contains(sb.data, tok)) {
          if (sb.len > 0) sb_c(&sb, ',');
          sb_s(&sb, tok);
        }
        free(tok);
      }
      if (!comma) break;
      p = comma + 1;
    }
  }
  return sb_take(&sb);
}

static int set_sandbox_allow_c(cstr csv) {
  if (!validate_cap_csv(csv, "--allow")) return 0;
  if (!g_sandbox_has_allow) {
    g_sandbox_has_allow = 1;
    free(g_sandbox_allow);
    g_sandbox_allow = norm_cap_csv_c(csv, NULL);
    return 1;
  }
  SB(sb);
  for (int i = 0; ALL_CAP_NAMES[i]; i++) {
    if (csv_contains(g_sandbox_allow, ALL_CAP_NAMES[i]) && csv_contains(csv, ALL_CAP_NAMES[i])) {
      if (sb.len > 0) sb_c(&sb, ',');
      sb_s(&sb, ALL_CAP_NAMES[i]);
    }
  }
  free(g_sandbox_allow);
  g_sandbox_allow = sb_take(&sb);
  return 1;
}

static int set_sandbox_deny_c(cstr csv) {
  if (!validate_cap_csv(csv, "--deny")) return 0;
  if (!csv || !*csv) return 1;
  if (csv_contains(csv, "core")) {
    fprintf(stderr, "shimu: --deny cannot disable required capability: core\n");
    return 0;
  }
  char *merged = norm_cap_csv_c(csv, g_sandbox_deny);
  free(g_sandbox_deny);
  g_sandbox_deny = merged;
  return 1;
}

static int fs_root_contains_c(cstr resolved);

static int set_fs_root_c(cstr dir) {
  struct stat st;
  if (!dir || !*dir || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
    fprintf(stderr, "shimu: --fs-root requires an existing directory: %s\n", dir ? dir : "");
    return 0;
  }
  char *rp = realpath(dir, NULL);
  if (!rp) {
    fprintf(stderr, "shimu: --fs-root cannot resolve directory: %s\n", dir);
    return 0;
  }
  uz n = strlen(rp);
  while (n > 1 && rp[n - 1] == '/') rp[--n] = '\0';
  if (g_fs_root && !fs_root_contains_c(rp)) {
    fprintf(stderr, "shimu: --fs-root cannot widen existing fs-root: %s\n", dir);
    free(rp);
    return 0;
  }
  free(g_fs_root);
  g_fs_root = rp;
  return 1;
}

static int fs_root_contains_c(cstr resolved) {
  if (!g_fs_root) return 1;
  if (STREQ(g_fs_root, "/")) return resolved[0] == '/';
  uz rlen = strlen(g_fs_root);
  return strcmp(resolved, g_fs_root) == 0 ||
       (strncmp(resolved, g_fs_root, rlen) == 0 && resolved[rlen] == '/');
}

static int require_fs_root_ex_c(cstr orig, int follow_final, int *out_is_root) {
  if (out_is_root) *out_is_root = 0;
  if (!g_fs_root) return 1;
  if (!orig || !*orig) {
    rerr("path outside fs-root: %s", orig ? orig : "");
    return 0;
  }
  char *cur = NULL;
  if (orig[0] == '/') {
    cur = xstrdup(orig);
  } else {
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof(cwd))) {
      rerr("path outside fs-root: %s", orig);
      return 0;
    }
    SB(sb);
    sb_s(&sb, cwd);
    if (strcmp(cwd, "/") != 0) sb_c(&sb, '/');
    sb_s(&sb, orig);
    cur = sb_take(&sb);
  }
  uz clen = strlen(cur);
  while (clen > 1 && cur[clen - 1] == '/') cur[--clen] = '\0';

  char *tail = xstrdup("");
  if (!follow_final && strcmp(cur, "/") != 0) {
    char *sl = strrchr(cur, '/');
    cstr base = sl ? sl + 1 : cur;
    if (strcmp(base, ".") != 0 && strcmp(base, "..") != 0 && *base) {
      free(tail); tail = xstrdup(base);
      if (sl == cur) cur[1] = '\0';
      else if (sl) *sl = '\0';
    }
  }

  int hops = 0;
  char *res = NULL;
  for (;;) {
    clen = strlen(cur);
    while (clen > 1 && cur[clen - 1] == '/') cur[--clen] = '\0';
    struct stat st, lst;
    if (stat(cur, &st) == 0) {
      res = realpath(cur, NULL);
      if (!res) {
        free(cur); free(tail);
        rerr("path outside fs-root: %s", orig);
        return 0;
      }
      break;
    } else if (lstat(cur, &lst) == 0 && S_ISLNK(lst.st_mode)) {
      if (++hops > 40) {
        free(cur); free(tail);
        rerr("path outside fs-root: %s", orig);
        return 0;
      }
      char lbuf[PATH_MAX];
      ssize_t ln = readlink(cur, lbuf, sizeof(lbuf) - 1);
      if (ln <= 0) {
        free(cur); free(tail);
        rerr("path outside fs-root: %s", orig);
        return 0;
      }
      lbuf[ln] = '\0';
      if (lbuf[0] == '/') {
        free(cur); cur = xstrdup(lbuf);
      } else {
        char *sl = strrchr(cur, '/');
        SB(sb);
        if (!sl || sl == cur) sb_c(&sb, '/');
        else { sb_n(&sb, cur, (uz)(sl - cur)); sb_c(&sb, '/'); }
        sb_s(&sb, lbuf);
        free(cur); cur = sb_take(&sb);
      }
      continue;
    } else {
      if (STREQ(cur, "/")) { res = xstrdup("/"); break; }
      char *sl = strrchr(cur, '/');
      cstr base = sl ? sl + 1 : cur;
      if (STREQ(base, "..")) {
        free(cur); free(tail);
        rerr("path outside fs-root: %s", orig);
        return 0;
      }
      if (strcmp(base, ".") != 0 && *base) {
        SB(sb);
        sb_s(&sb, base);
        if (*tail) { sb_c(&sb, '/'); sb_s(&sb, tail); }
        free(tail); tail = sb_take(&sb);
      }
      if (sl == cur) cur[1] = '\0';
      else if (sl) *sl = '\0';
      else { free(cur); cur = xstrdup("/"); }
    }
  }

  SB(fsb);
  sb_s(&fsb, res);
  if (*tail) {
    if (strcmp(res, "/") != 0) sb_c(&fsb, '/');
    sb_s(&fsb, tail);
  }
  char *final_res = sb_take(&fsb);
  free(cur); free(tail); free(res);

  int ok = fs_root_contains_c(final_res);
  if (ok && out_is_root) *out_is_root = (strcmp(final_res, g_fs_root) == 0);
  free(final_res);
  if (!ok) {
    rerr("path outside fs-root: %s", orig);
    return 0;
  }
  return 1;
}

static int require_fs_root_c(cstr orig, int follow_final) {
  return require_fs_root_ex_c(orig, follow_final, NULL);
}

static int cmd_exists(cstr name) {
  if (!name || !*name) return 0;
  if (strchr(name, '/')) {
    struct stat st;
    return stat(name, &st) == 0 && !S_ISDIR(st.st_mode) && access(name, X_OK) == 0;
  }
  cstr path = getenv("PATH");
  if (!path || !*path) return 0;
  cstr p = path;
  while (*p) {
    cstr colon = strchr(p, ':');
    uz dlen = colon ? (uz)(colon - p) : strlen(p);
    char full[PATH_MAX];
    if (dlen == 0) {
      snprintf(full, sizeof(full), "./%s", name);
    } else if (dlen + 1 + strlen(name) + 1 < sizeof(full)) {
      memcpy(full, p, dlen);
      full[dlen] = '/';
      strcpy(full + dlen + 1, name);
    } else {
      full[0] = '\0';
    }
    if (full[0]) {
      struct stat st;
      if (stat(full, &st) == 0 && !S_ISDIR(st.st_mode) && access(full, X_OK) == 0)
        return 1;
    }
    if (!colon) break;
    p = colon + 1;
  }
  return 0;
}

static const char *find_first_cmd(const char **cmds) {
  for (int i = 0; cmds[i]; i++) {
    if (cmd_exists(cmds[i])) return cmds[i];
  }
  return NULL;
}

static char *run_argv(char *const argv[], cstr in_data, uz in_len, int *exit_code, uz *out_len);

static int cap_cc_macos_clt_ok(void) {
#if defined(__APPLE__)
  char *argv[] = { "xcode-select", "-p", NULL };
  int rc = 1;
  char *out = run_argv(argv, NULL, 0, &rc, NULL);
  int ok = (rc == 0 && out && out[0] != '\0');
  free(out);
  return ok;
#else
  return 1;
#endif
}

static int cap_cc_is_exec_file(cstr p) {
  if (!p || !*p) return 0;
  struct stat st;
  return stat(p, &st) == 0 && !S_ISDIR(st.st_mode) && access(p, X_OK) == 0;
}

static int cap_cc_is_file(cstr p) {
  if (!p || !*p) return 0;
  struct stat st;
  return stat(p, &st) == 0 && !S_ISDIR(st.st_mode);
}

static int cap_cc_host_has_c_sysroot(void) {
  if (!STREQ(CAP_OS, "linux") && !STREQ(CAP_OS, "bsd")) return 1;
  int has_hdr = cap_cc_is_file("/usr/include/stdio.h") || cap_cc_is_file("/usr/local/include/stdio.h");
  if (!has_hdr) return 0;
  static cstr crts[] = {
    "/usr/lib/x86_64-linux-gnu/crt1.o",
    "/usr/lib/aarch64-linux-gnu/crt1.o",
    "/usr/lib64/crt1.o",
    "/usr/lib/crt1.o",
    "/lib/crt1.o",
    NULL
  };
  for (int i = 0; crts[i]; i++) {
    if (cap_cc_is_file(crts[i])) return 1;
  }
  return 0;
}

static int cap_cc_try_path(cstr cand, int is_zig) {
  if (!cand || !*cand || !cap_cc_is_exec_file(cand)) return 0;
  if (strlen(cand) >= sizeof(CAP_CC_BUF)) return 0;
  memcpy(CAP_CC_BUF, cand, strlen(cand) + 1);
  CAP_CC = CAP_CC_BUF;
  CAP_CC_IS_ZIG = is_zig;
  return 1;
}

static void scan_cc_capability(void) {
  CAP_CC = NULL;
  CAP_CC_IS_ZIG = 0;
  static cstr ccs[] = { "cc", "gcc", "clang", "tcc", "musl-gcc", "zig", NULL };
  int clt_checked = 0, clt_ok = 1;
  for (int i = 0; ccs[i]; i++) {
    cstr nm = ccs[i];
    if (!cmd_exists(nm)) continue;
    if (STREQ(CAP_OS, "macos") && (STREQ(nm, "cc") || STREQ(nm, "clang") || STREQ(nm, "gcc"))) {
      /* Reject Apple /usr/bin stub shims when Xcode CLT is not installed */
      char full[PATH_MAX];
      full[0] = '\0';
      cstr path = getenv("PATH");
      if (path) {
        cstr p = path;
        while (*p) {
          cstr colon = strchr(p, ':');
          uz dlen = colon ? (uz)(colon - p) : strlen(p);
          while (dlen > 1 && p[dlen - 1] == '/') dlen--;
          if (dlen > 0 && dlen + 1 + strlen(nm) + 1 < sizeof(full)) {
            memcpy(full, p, dlen);
            full[dlen] = '/';
            strcpy(full + dlen + 1, nm);
            if (cap_cc_is_exec_file(full)) break;
            full[0] = '\0';
          }
          if (!colon) break;
          p = colon + 1;
        }
      }
      if (STREQ(full, "/usr/bin/cc") || STREQ(full, "/usr/bin/clang") || STREQ(full, "/usr/bin/gcc")) {
        if (!clt_checked) { clt_ok = cap_cc_macos_clt_ok(); clt_checked = 1; }
        if (!clt_ok) continue;
      }
    }
    CAP_CC = nm;
    CAP_CC_IS_ZIG = STREQ(nm, "zig");
    return;
  }
  cstr hm = getenv("HOME");
  if (!hm || !*hm) hm = getenv("USERPROFILE");
  cstr cur_path = getenv("PATH");
  char pbuf[PATH_MAX + 64];
  /* Well-known platform locations outside default PATH (only in real user env, never under env -i / PATH="") */
  if (hm && *hm && cur_path && *cur_path) {
  if (STREQ(CAP_OS, "macos")) {
    static cstr mac_cands[] = {
      "/opt/homebrew/opt/llvm/bin/clang", "/usr/local/opt/llvm/bin/clang",
      "/opt/homebrew/bin/clang", "/opt/homebrew/bin/gcc",
      "/opt/homebrew/bin/gcc-15", "/opt/homebrew/bin/gcc-14", "/opt/homebrew/bin/gcc-13",
      "/usr/local/bin/clang", "/usr/local/bin/gcc",
      "/opt/local/bin/clang", "/opt/local/bin/gcc", NULL
    };
    for (int i = 0; mac_cands[i]; i++) {
      if (cap_cc_try_path(mac_cands[i], 0)) return;
    }
    static cstr hrels[] = { "/.nix-profile/bin/cc", "/.nix-profile/bin/clang", "/.nix-profile/bin/gcc", NULL };
    for (int i = 0; hrels[i]; i++) {
      snprintf(pbuf, sizeof(pbuf), "%s%s", hm, hrels[i]);
      if (cap_cc_try_path(pbuf, 0)) return;
    }
  } else if (STREQ(CAP_OS, "windows")) {
    static cstr win_cands[] = {
      "C:/msys64/ucrt64/bin/gcc.exe", "/c/msys64/ucrt64/bin/gcc.exe",
      "C:/msys64/ucrt64/bin/clang.exe", "/c/msys64/ucrt64/bin/clang.exe",
      "C:/msys64/mingw64/bin/gcc.exe", "/c/msys64/mingw64/bin/gcc.exe",
      "C:/msys64/clang64/bin/clang.exe", "/c/msys64/clang64/bin/clang.exe",
      "C:/mingw64/bin/gcc.exe", "/c/mingw64/bin/gcc.exe",
      "C:/Program Files/LLVM/bin/clang.exe", "/c/Program Files/LLVM/bin/clang.exe",
      "C:/ProgramData/chocolatey/bin/gcc.exe", "/c/ProgramData/chocolatey/bin/gcc.exe", NULL
    };
    for (int i = 0; win_cands[i]; i++) {
      if (cap_cc_try_path(win_cands[i], 0)) return;
    }
    snprintf(pbuf, sizeof(pbuf), "%s/scoop/shims/gcc.exe", hm);
    if (cap_cc_try_path(pbuf, 0)) return;
    snprintf(pbuf, sizeof(pbuf), "%s/scoop/shims/clang.exe", hm);
    if (cap_cc_try_path(pbuf, 0)) return;
    snprintf(pbuf, sizeof(pbuf), "%s/scoop/shims/zig.exe", hm);
    if (cap_cc_try_path(pbuf, 1)) return;
  } else {
    static cstr unix_cands[] = {
      "/usr/local/bin/cc", "/usr/local/bin/gcc", "/usr/local/bin/clang", "/usr/local/bin/tcc", NULL
    };
    for (int i = 0; unix_cands[i]; i++) {
      if (cap_cc_try_path(unix_cands[i], 0)) return;
    }
    static cstr hrels[] = {
      "/.nix-profile/bin/cc", "/.nix-profile/bin/gcc", "/.nix-profile/bin/clang",
      "/.local/bin/cc", "/.local/bin/gcc", "/.local/bin/clang", "/.local/bin/tcc", NULL
    };
    for (int i = 0; hrels[i]; i++) {
      snprintf(pbuf, sizeof(pbuf), "%s%s", hm, hrels[i]);
      if (cap_cc_try_path(pbuf, 0)) return;
    }
    snprintf(pbuf, sizeof(pbuf), "%s/.local/bin/zig", hm);
    if (cap_cc_try_path(pbuf, 1)) return;
  }
  }
  /* Fallback: already-installed ext/ compilers (pure filesystem probe, zero downloads) */
  cstr eh = getenv("SHIMU_EXT_HOME");
  char eh_buf[PATH_MAX];
  if (!eh || !*eh) {
    if (hm && *hm) {
      snprintf(eh_buf, sizeof(eh_buf), "%s/.shimu/ext", hm);
      eh = eh_buf;
    }
  }
  if (eh && *eh) {
    cstr suf = STREQ(CAP_OS, "windows") ? ".exe" : "";
    if (cap_cc_host_has_c_sysroot()) {
      snprintf(pbuf, sizeof(pbuf), "%s/_data/tcc/bin/tcc%s", eh, suf);
      if (cap_cc_try_path(pbuf, 0)) return;
    }
    snprintf(pbuf, sizeof(pbuf), "%s/_data/zig/zig/zig%s", eh, suf);
    if (cap_cc_try_path(pbuf, 1)) return;
  }
}

static void scan_capabilities(void) {
#if defined(__wasm__)
  CAP_EXEC       = NULL;
  CAP_NET        = NULL;
  CAP_NET_LISTEN = NULL;
  CAP_CC         = NULL;
  CAP_MATH       = NULL;
  CAP_JSON_Q     = NULL;
  CAP_REGEX      = "builtin";
  CAP_HASH       = "builtin";
  CAP_HTTP       = NULL;
  CAP_B64        = "builtin";
  CAP_GIT        = NULL;
  CAP_FS_RICH    = "builtin-c";
  CAP_DESKTOP    = NULL;
  CAP_AUDIO      = "headless";
  CAP_GUI        = "browser";
  return;
#else
#if defined(__shivm__)
  shimu_sv_probe_host();
  CAP_OS         = g_sv_host_os;
  CAP_ARCH       = g_sv_host_arch;
  CAP_EXEC       = (g_sv_host_caps & 1) ? "host" : NULL;
  CAP_NET        = (g_sv_host_caps & 2) ? "host" : NULL;
  CAP_NET_LISTEN = NULL; /* socket/bind/listen/accept lives in Tier-0 shimu-native */
  if (!(g_sv_host_caps & 1)) {
    CAP_CC       = NULL;
    CAP_MATH     = NULL;
    CAP_JSON_Q   = NULL;
    CAP_REGEX    = "builtin";
    CAP_HASH     = "builtin";
    CAP_HTTP     = NULL;
    CAP_B64      = "builtin";
    CAP_GIT      = NULL;
    CAP_FS_RICH  = "builtin-c";
    CAP_DESKTOP  = NULL;
    CAP_AUDIO    = "headless";
    CAP_GUI      = STREQ(CAP_OS, "web") ? "browser" : "headless";
    return;
  }
#else
  if (cmd_exists("/bin/sh") || cmd_exists("sh")) CAP_EXEC = "sh";
#endif
  static cstr maths[] = { "gawk", "mawk", "python3", "awk", "bc", NULL };
  static cstr jsons[] = { "jq", "python3", NULL };
  static cstr https[] = { "curl", "wget", "python3", NULL };
  static cstr gits[]  = { "git", NULL };

  scan_cc_capability();
  CAP_MATH    = find_first_cmd(maths);
  CAP_JSON_Q  = find_first_cmd(jsons);
  CAP_REGEX   = "builtin";
  CAP_HASH    = "builtin";
  CAP_HTTP    = find_first_cmd(https);
  CAP_B64     = "builtin";
  CAP_GIT     = find_first_cmd(gits);
  CAP_FS_RICH = "builtin-c";
  CAP_DESKTOP = NULL;
  if (STREQ(CAP_OS, "macos")) {
    static cstr mac_ui[] = { "pbcopy", "open", "osascript", NULL };
    if (find_first_cmd(mac_ui)) CAP_DESKTOP = "macos";
  } else if (STREQ(CAP_OS, "windows")) {
    static cstr win_ui[] = { "clip.exe", "cmd.exe", NULL };
    if (find_first_cmd(win_ui)) CAP_DESKTOP = "windows";
  } else {
    cstr wd = getenv("WAYLAND_DISPLAY"), xd = getenv("DISPLAY");
    static cstr x_ui[] = { "wl-copy", "wl-paste", "xclip", "xsel", "notify-send", "xdg-open", NULL };
    if (((wd && *wd) || (xd && *xd)) && find_first_cmd(x_ui)) {
      CAP_DESKTOP = (wd && *wd) ? "wayland" : "x11";
    }
  }
  CAP_AUDIO = "headless";
  if (STREQ(CAP_OS, "macos")) {
    static cstr mac_au[] = { "afplay", NULL };
    cstr p = find_first_cmd(mac_au);
    CAP_AUDIO = p ? p : "coreaudio";
  } else if (STREQ(CAP_OS, "windows")) {
    static cstr win_au[] = { "powershell", NULL };
    cstr p = find_first_cmd(win_au);
    CAP_AUDIO = p ? p : "winmm";
  } else {
    static cstr unix_au[] = { "pw-play", "paplay", "aplay", "ffplay", NULL };
    cstr p = find_first_cmd(unix_au);
    if (p) CAP_AUDIO = p;
  }
  CAP_GUI = "headless";
  if (STREQ(CAP_OS, "macos")) {
    CAP_GUI = "cocoa";
  } else if (STREQ(CAP_OS, "windows")) {
    CAP_GUI = "win32";
  } else {
#if !defined(_WIN32)
    cstr gwd = getenv("WAYLAND_DISPLAY"), gxr = getenv("XDG_RUNTIME_DIR"), gxd = getenv("DISPLAY");
    int g_wl = 0, g_x11 = 0;
    if (gwd && *gwd) {
      char wp[512]; struct stat wst;
      if (gwd[0] == '/') snprintf(wp, sizeof(wp), "%s", gwd);
      else if (gxr && *gxr) snprintf(wp, sizeof(wp), "%s/%s", gxr, gwd);
      else wp[0] = '\0';
      if (wp[0] && stat(wp, &wst) == 0 && S_ISSOCK(wst.st_mode)) g_wl = 1;
    }
    if (gxd && *gxd) {
      cstr col = strrchr(gxd, ':');
      if (col) {
        int dn = atoi(col + 1);
        char xp[128]; struct stat xst;
        snprintf(xp, sizeof(xp), "/tmp/.X11-unix/X%d", dn);
        if (dn >= 0 && stat(xp, &xst) == 0 && S_ISSOCK(xst.st_mode)) g_x11 = 1;
      }
    }
    if (g_wl) CAP_GUI = "wayland";
    else if (g_x11) CAP_GUI = "x11";
    else if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) CAP_GUI = "tty";
#endif
  }
#endif
}

static cstr get_cap_provider_raw(cstr name) {
  if (STREQ(name, "core"))        return CAP_CORE;
  if (STREQ(name, "env"))         return CAP_ENV;
  if (STREQ(name, "fs-read"))     return CAP_FS_READ;
  if (STREQ(name, "fs-write"))    return CAP_FS_WRITE;
  if (STREQ(name, "exec"))        return CAP_EXEC;
  if (STREQ(name, "c-compiler"))  return CAP_CC;
  if (STREQ(name, "math-float"))  return CAP_MATH;
  if (STREQ(name, "json-query"))  return CAP_JSON_Q;
  if (STREQ(name, "regex"))       return CAP_REGEX;
  if (STREQ(name, "crypto-hash")) return CAP_HASH;
  if (STREQ(name, "http"))        return CAP_HTTP;
  if (STREQ(name, "base64"))      return CAP_B64;
  if (STREQ(name, "git"))         return CAP_GIT;
  if (STREQ(name, "fs-rich"))     return CAP_FS_RICH;
  if (STREQ(name, "sys-info"))    return CAP_SYS_INFO;
  if (STREQ(name, "desktop"))     return CAP_DESKTOP;
  if (STREQ(name, "net"))         return CAP_NET;
  if (STREQ(name, "net-listen"))  return CAP_NET_LISTEN;
  if (STREQ(name, "audio"))       return CAP_AUDIO;
  if (STREQ(name, "gui"))         return CAP_GUI;
  return NULL;
}

static cstr get_cap_provider(cstr name) {
  if (cap_is_denied(name)) return NULL;
  return get_cap_provider_raw(name);
}

static int require_cap(cstr name) {
  if (cap_is_denied(name)) {
    rerr("capability denied: %s", name);
    return 0;
  }
  if (!get_cap_provider_raw(name)) {
    rerr("capability unavailable: %s", name);
    return 0;
  }
  return 1;
}

static int req_bcap(cstr name) {
  if (csv_contains(g_sandbox_deny, name)) {
    rerr("capability denied: %s", name);
    return 0;
  }
  return 1;
}

static Val *build_caps_map(void) {
  Val *m = mkm();
  for (int i = 0; ALL_CAP_NAMES[i]; i++) {
    cstr p = get_cap_provider(ALL_CAP_NAMES[i]);
    mput(m, ALL_CAP_NAMES[i], p ? mks(p) : V_NIL);
  }
  return m;
}

static const char *const CORE_SPECS[][2] = {
  {"+", " n...) -> int"},
  {"-", " n [n...]) -> int"},
  {"*", " n...) -> int"},
  {"/", " a b) -> int"},
  {"%", " a b) -> int"},
  {"math/divmod", " a b) -> (quot rem) pair (truncating toward 0; errors on /0 or INT64_MIN/-1)"},
  {"min", " n...) -> int"},
  {"max", " n...) -> int"},
  {"bit/and", " a b) -> int (64-bit bitwise AND)"},
  {"bit/or", " a b) -> int (64-bit bitwise OR)"},
  {"bit/xor", " a b) -> int (64-bit bitwise XOR)"},
  {"bit/not", " a) -> int (64-bit bitwise NOT)"},
  {"bit/shl", " a n) -> int (shift left, n in 0..63)"},
  {"bit/shr", " a n) -> int (arithmetic shift right, n in 0..63)"},
  {"bit/ushr", " a n) -> int (logical unsigned shift right, n in 0..63)"},
  {"bit/popcount", " n) -> int (count of 1-bits in 64-bit two's-complement n, 0..64)"},
  {"bit/clz", " n) -> int (count of leading 0-bits in 64-bit unsigned n, 0..64)"},
  {"bit/ctz", " n) -> int (count of trailing 0-bits in 64-bit unsigned n, 0..64)"},
  {"=", " a b...) -> bool (deep structural, 2+ args)"},
  {"!=", " a b) -> bool"},
  {"<", " a b...) -> bool (int or str, 2+ args)"},
  {"<=", " a b...) -> bool (int or str, 2+ args)"},
  {">", " a b...) -> bool (int or str, 2+ args)"},
  {">=", " a b...) -> bool (int or str, 2+ args)"},
  {"not", " x) -> bool"},
  {"type", " x) -> str"},
  {"nil?", " x) -> bool"},
  {"bool?", " x) -> bool"},
  {"int?", " x) -> bool"},
  {"str?", " x) -> bool"},
  {"sym?", " x) -> bool"},
  {"list?", " x) -> bool"},
  {"map?", " x) -> bool"},
  {"fn?", " x) -> bool"},
  {"fn/arity", " f) -> {min,max,variadic,builtin} (exact arity for closures; max:nil if variadic)"},
  {"macro?", " x) -> bool"},
  {"identity", " x) -> x"},
  {"to-str", " x) -> str"},
  {"to-int", " x [radix]) -> int (optional radix 2..36 for str)"},
  {"int/format", " n radix) -> lowercase base-radix str (radix 2..36)"},
  {"repr", " x) -> str"},
  {"str", " x...) -> str"},
  {"str/len", " s) -> int (byte length)"},
  {"str/slice", " s start [end]) -> str ([start, end) exclusive end, byte offsets, neg idx ok)"},
  {"str/contains?", " s sub) -> bool"},
  {"str/starts-with?", " s pfx) -> bool"},
  {"str/ends-with?", " s sfx) -> bool"},
  {"str/strip-prefix", " s pfx) -> str with leading pfx removed once if present"},
  {"str/strip-suffix", " s sfx) -> str with trailing sfx removed once if present"},
  {"str/ensure-prefix", " s pfx) -> str starting with pfx (unchanged if already present)"},
  {"str/ensure-suffix", " s sfx) -> str ending with sfx (unchanged if already present)"},
  {"str/replace", " s old new) -> str (replaces all occurrences)"},
  {"str/replace-first", " s old new) -> str (replaces first occurrence only)"},
  {"str/split", " s sep) -> list (\"\" sep splits bytes)"},
  {"str/split-once", " s sep) -> (before after) on first sep, or nil if not found"},
  {"str/rsplit-once", " s sep) -> (before after) on last sep, or nil if not found"},
  {"str/split-ws", " s) -> list of whitespace-delimited non-empty words"},
  {"str/join", " xs sep) -> str"},
  {"str/trim", " s [chars]) -> str (default ASCII whitespace)"},
  {"str/trim-left", " s [chars]) -> str (trim leading whitespace or chars)"},
  {"str/trim-right", " s [chars]) -> str (trim trailing whitespace or chars)"},
  {"str/blank?", " s) -> bool (true if empty or only ASCII space/tab/CR/LF)"},
  {"str/lower", " s) -> str (ASCII)"},
  {"str/upper", " s) -> str (ASCII)"},
  {"str/capitalize", " s) -> ASCII capitalized str (first upper, rest lower)"},
  {"str/title", " s) -> ASCII Title Case (uppercase letter after non-letter, lowercase rest)"},
  {"str/chars", " s) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)"},
  {"str/index-of", " s sub [start]) -> int (byte idx or -1; optional start offset, start<0 -> 0)"},
  {"str/last-index-of", " s sub) -> int (last byte idx or -1; \"\" -> len)"},
  {"str/lines", " s) -> list (strips CRLF and single trailing newline)"},
  {"str/compare", " a b) -> -1|0|1"},
  {"str/repeat", " s n) -> str (n <= 0 returns \"\")"},
  {"str/pad-left", " s width [ch]) -> str"},
  {"str/pad-right", " s width [ch]) -> str"},
  {"str/pad-center", " s width [ch]) -> center-padded str"},
  {"str/truncate", " s max-len [ellipsis]) -> byte-truncated str (default \"...\"; trims ellipsis if <= len)"},
  {"str/reverse", " s) -> str (byte reverse)"},
  {"str/byte-at", " s idx) -> int 0..255 (neg idx ok)"},
  {"str/from-bytes", " xs) -> str (ints 1..255)"},
  {"str/to-bytes", " s) -> list of byte ints 0..255"},
  {"str/template", " tpl map) -> str (replaces {{key}})"},
  {"glob/match?", " pat text) -> bool (* ? [...] \\)"},
  {"glob/filter", " pat xs) -> list of strings in xs matching glob pat (* ? [...] \\)"},
  {"list", " x...) -> list"},
  {"len", " list|map|str) -> int"},
  {"empty?", " list|map|str) -> bool"},
  {"nth", " xs idx) -> val (neg idx ok, errors if OOB)"},
  {"first", " xs) -> val|nil"},
  {"rest", " xs) -> list"},
  {"list/last", " xs) -> last val|nil"},
  {"list/init", " xs) -> all elements except last (() if empty)"},
  {"list/set", " xs idx val) -> new list with element at idx replaced (neg idx ok, errors if OOB)"},
  {"push", " xs x...) -> new list (immutable)"},
  {"concat", " xs...) -> list"},
  {"range", " end | start end) -> list ([start, end) exclusive; start>=end -> ())"},
  {"list/repeat", " n val) -> list of n copies of val (n <= 0 -> ())"},
  {"apply", " f args-list) -> val"},
  {"list/map", " f xs) -> list"},
  {"list/filter", " f xs) -> list"},
  {"list/reject", " pred xs) -> list of elements where (pred el) is falsy"},
  {"list/reduce", " f init xs) -> val (calls (f acc item))"},
  {"list/scan", " f init xs) -> list of running prefix-fold values starting with init"},
  {"list/sort", " xs) -> new sorted list (int or str asc)"},
  {"list/sort-by", " key-fn xs) -> new sorted list (asc)"},
  {"list/sort-with", " cmp-fn xs) -> new stably sorted list using (cmp-fn a b) -> int (<0,0,>0)"},
  {"list/reverse", " xs) -> new reversed list"},
  {"list/take", " xs n) -> list"},
  {"list/drop", " xs n) -> list"},
  {"list/take-last", " xs n) -> last n elements of xs (n<=0 -> (), n>=len -> xs)"},
  {"list/drop-last", " xs n) -> xs without last n elements (n<=0 -> xs, n>=len -> ())"},
  {"list/split-at", " xs n) -> ((take xs n) (drop xs n))"},
  {"list/take-while", " pred xs) -> leading elements while (pred el) is truthy"},
  {"list/drop-while", " pred xs) -> tail starting at first element where (pred el) is falsy"},
  {"list/span", " pred xs) -> ((take-while pred xs) (drop-while pred xs)) in one pass"},
  {"list/contains?", " xs item) -> bool"},
  {"list/any?", " pred xs) -> bool"},
  {"list/all?", " pred xs) -> bool"},
  {"list/find", " pred xs [default]) -> val|nil"},
  {"list/find-index", " pred xs) -> 0-based index of first matching element or -1"},
  {"list/count", " pred xs) -> int count of elements where (pred el) is truthy"},
  {"list/flat-map", " f xs) -> list"},
  {"list/flatten", " xs) -> list (1 level)"},
  {"list/flatten-deep", " xs) -> recursively flattened list (depth limit 512)"},
  {"list/compact", " xs) -> new list with nil and false elements removed"},
  {"list/interpose", " sep xs) -> new list with sep inserted between elements of xs"},
  {"list/unique", " xs) -> deduplicated list"},
  {"list/dedupe", " xs) -> list removing consecutive duplicates (deep structural)"},
  {"list/rotate", " xs n) -> list rotated left by n positions (neg rotates right)"},
  {"list/distinct-by", " f xs) -> deduplicated list keeping first element per distinct (f el)"},
  {"list/group-by", " key-fn xs) -> map of key -> list"},
  {"list/index-by", " key-fn xs) -> map of (to-str (key-fn el)) -> el (later wins on collision)"},
  {"list/chunk", " xs n) -> list of sublists of len <= n"},
  {"list/zip", " xs ys) -> list of (x y) pairs"},
  {"list/zip-with", " f xs ys) -> list of (f x y) up to shorter list"},
  {"list/enumerate", " xs) -> list of (idx item) pairs"},
  {"list/partition", " pred xs) -> (matched unmatched)"},
  {"list/index-of", " xs item) -> int index or -1"},
  {"list/sum", " xs) -> int"},
  {"list/product", " xs) -> int (1 if empty; 64-bit wrapping)"},
  {"map", " k v ...) -> map"},
  {"get", " m k [default]) -> val"},
  {"assoc", " m k v ...) -> new map with one or more k v pairs set (immutable)"},
  {"dissoc", " m k) -> new map without k (immutable)"},
  {"keys", " m) -> list"},
  {"vals", " m) -> list"},
  {"entries", " m) -> list of (k v)"},
  {"map/from-entries", " pairs) -> map from list of (k v) 2-element lists"},
  {"map/merge", " m...) -> new merged map"},
  {"map/deep-merge", " m...) -> recursively merged map (preserves nil values)"},
  {"map/diff", " a b) -> {added:map,removed:list,changed:map} (shallow key diff; removed preserves a-order, changed k->{old,new})"},
  {"has?", " m k) -> bool"},
  {"get-in", " data path [default]) -> val (path list of keys/indices)"},
  {"assoc-in", " data path val) -> new data (immutable)"},
  {"update", " data k f) -> new data with (f old) (map key/list idx; nil auto-vivifies {}; passes nil if missing)"},
  {"update-in", " data path f) -> new data with (f old) (non-empty path; nil auto-vivifies {})"},
  {"select-keys", " m ks) -> new map with only listed keys"},
  {"omit-keys", " m ks) -> new map without listed keys"},
  {"map/filter", " pred m) -> new map keeping (pred k v)"},
  {"map/map-vals", " f m) -> new map with (f v) values"},
  {"map/map-keys", " f m) -> new map with (to-str (f k)) keys (later key wins on collision)"},
  {"map/compact", " m) -> new map omitting entries whose value is nil"},
  {"map/rename-keys", " m kmap) -> new map renaming keys present in kmap (later key wins on collision)"},
  {"path/join", " parts...) -> str"},
  {"path/dirname", " p) -> str"},
  {"path/basename", " p) -> str"},
  {"path/ext", " p) -> str (extension with leading dot or empty)"},
  {"path/stem", " p) -> str (basename without extension)"},
  {"path/norm", " p) -> str (lexical path normalization)"},
  {"path/abs?", " p) -> bool (true if p is lexical absolute POSIX or Windows drive path)"},
  {"path/abs", " p) -> str (lexical absolute normalized path using sys/cwd if relative; works on non-existent paths)"},
  {"path/rel", " base target) -> lexical relative path (errors if abs/rel mixed or ascending past '..')"},
  {"tar/pack", " entries) -> POSIX ustar byte list 0..255 (entries: {name,bytes|data,type:\"file\"|\"dir\"|\"symlink\",mode:int 0..4095,mtime:0..8589934591,linkname})"},
  {"tar/unpack", " tar-bytes) -> list of {name,type,mode,size,mtime,linkname,bytes} maps (type: \"file\"|\"dir\"|\"symlink\"|\"other\"; verifies ustar checksum)"},
  {"gzip/compress-bytes", " bytes) -> RFC 1952 gzip byte list 0..255 (NUL-safe)"},
  {"gzip/decompress-bytes", " gz-bytes) -> decompressed byte list 0..255 (verifies CRC-32/ISIZE, max 16 MiB)"},
  {"peg/match", " grammar start text) -> {ok,end,match,rest,captures} prefix byte-PEG (pats: str|(\"lit\" s)|(\"any\")|(\"range\" lo hi)|(\"class\"|\"not-class\" chars)|(\"seq\"|\"choice\" p...)|(\"star\"|\"plus\"|\"opt\"|\"not\"|\"and\" p)|(\"ref\" rule)|(\"cap\" tag p); captures:[{tag,text,start,end}]; max depth 128, 50000 steps)"},
  {"peg/parse", " grammar start text) -> {ok,end,match,rest,captures} full-input byte-PEG (ok iff end==len; partial match clears captures; same pat ops/limits as peg/match)"},
  {"datalog/query", " facts rules goal [max-iters]) -> sorted unique matching ground tuples (tuples: (pred scalar...); rules: {head,body}; ?vars; = binds, != checks; sort: nil<bool<int<str; max-iters 1..4096 def 256, max 10000 facts)"},
  {"self/assets", ") -> sorted list of bundled virtual asset names (empty unless bundled with assets)"},
  {"self/asset-read", " name) -> str contents of bundled asset (errors if missing or contains NUL byte)"},
  {"self/asset-read-bytes", " name) -> list of byte ints 0..255 of bundled asset (NUL-safe)"},
  {"crypto/ed25519-verify?", " pubkey-bytes msg-bytes sig-bytes) -> bool (pure-core RFC 8032 Ed25519 verify; errors if pubkey!=32B or sig!=64B)"},
  {"sys/time-ms", ") -> int (UTC unix epoch milliseconds)"},
  {"sys/mono-ms", ") -> int (monotonic clock milliseconds, non-decreasing)"},
  {"io/read-stdin-bytes", " [max-bytes]) -> list of ints 0..255 (NUL-safe, EINTR-safe; max 0..16777216, default 16777216; errors if input exceeds limit)"},
  {"io/write-stdout-bytes", " bytes) -> int byte count written raw to stdout (NUL-safe; errors in --json mode or on broken pipe/write failure)"},
  {"io/write-stderr-bytes", " bytes) -> int byte count written raw to stderr (NUL-safe; allowed in --json mode)"},
  {"crypto/random-bytes", " n) -> list of n OS CSPRNG bytes 0..255 from /dev/urandom (n: 0..65536)"},
  {"crypto/aead-encrypt", " key-bytes nonce-bytes plaintext-bytes [aad-bytes]) -> ciphertext||tag-16B byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); pure-core RFC 8439 ChaCha20-Poly1305; <=16 MiB plaintext/aad)"},
  {"crypto/aead-decrypt", " key-bytes nonce-bytes ct-with-tag-bytes [aad-bytes]) -> verified plaintext byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); <=16 MiB+16B input; constant-time tag check; errors on auth failure)"},
  {"crypto/ed25519-keypair", " [seed-bytes]) -> {seed,public} (32-element byte lists 0..255; RFC 8032 Ed25519 keypair; generates 32B CSPRNG seed if omitted)"},
  {"crypto/ed25519-sign", " seed-bytes msg-bytes) -> 64-byte RFC 8032 Ed25519 signature byte list (seed is 32B byte list 0..255)"},
  {"ansi/style", " text styles) -> ANSI SGR styled str (styles: str or list of bold|dim|italic|underline|blink|inverse|strike|black..white|bright-*|bg-*|bg-bright-*; empty list -> text)"},
  {"ansi/strip", " text) -> str with ANSI CSI/OSC/ESC sequences removed"},
  {"ansi/width", " text) -> visible display column width int (ANSI-stripped, UTF-8/wide-char aware)"},
  {"ansi/truncate", " text max-cols [suffix]) -> ANSI-preserving display-width truncated str (default suffix \"...\")"},
  {"ansi/pad-right", " text width [pad]) -> right-padded str to display width (ANSI-aware, default pad \" \")"},
  {"ansi/pad-left", " text width [pad]) -> left-padded str to display width (ANSI-aware, default pad \" \")"},
  {"chart/sparkline", " nums) -> Unicode sparkline str (\xe2\x96\x81\xe2\x96\x82\xe2\x96\x83\xe2\x96\x84\xe2\x96\x85\xe2\x96\x86\xe2\x96\x87\xe2\x96\x88; empty -> \"\"; all-equal -> \xe2\x96\x81)"},
  {"chart/bar", " items [width]) -> horizontal bar chart str (items: list of (label-str int>=0); empty -> \"\"; ansi/width aligned; width 1..200 def 30)"},
  {"svg/render", " hiccup) -> escaped XML/SVG/HTML str (node: (tag-str [attrs-map] child...)|str|int|bool|nil; sorted attrs, nil/false omitted, true=\"true\", max depth 128)"},
  {"tty/isatty?", " [stream]) -> bool (stream: \"stdin\"|\"stdout\"|\"stderr\", default \"stdout\")"},
  {"tty/size", ") -> {cols,rows,tty} terminal dimensions (fallback $COLUMNS/$LINES 1..65535 or 80x24 with tty:false)"},
  {"tty/prompt", " label [default]) -> str or nil (prompts on stderr; blank line or EOF returns the string default, or \"\" if omitted; pass nil for \"\" on blank line and nil on EOF)"},
  {"tty/prompt-secret", " label [default]) -> str or nil (echo-disabled secret prompt on stderr; same default/EOF semantics as tty/prompt)"},
  {"tty/confirm", " label [default]) -> bool (writes [y/N]|[Y/n] to stderr, reads y/yes/n/no; empty/EOF -> default-bool false; errors on invalid)"},
  {"tty/select", " label options) -> selected item (1-based index or exact text match from stdin; errors on invalid)"},
  {"tty/with-raw", " [opts] thunk) -> result of (thunk) in non-canonical raw mode with guaranteed terminal restore on return/error/sys-exit/SIGTERM (opts: {\"kitty\" bool def true \"alt_screen\" bool def false \"hide_cursor\" bool def false \"mouse\" bool def false \"release_ms\" int 10..5000 def 120}; non-TTY stdin/stdout gracefully skips termios/escape emission)"},
  {"tty/read-event", " [timeout-ms]) -> event map ({type:\"down\"|\"repeat\"|\"up\"|\"timeout\"|\"eof\",key,code,ctrl,alt,shift,protocol:\"kitty\"|\"vt\"|\"synth\"|\"none\"} or SGR mouse {type:\"mouse\",action:\"down\"|\"up\"|\"drag\"|\"wheel-up\"|\"wheel-down\",button:0..5,x,y,ctrl,alt,shift,protocol:\"sgr\"}; special keys: up|down|left|right|home|end|insert|delete|page-up|page-down|enter|escape|space|tab|backspace|f1..f35; code=0 for non-Unicode/timeout/eof; timeout-ms -1=block, 0=poll, 1..86400000 ms, def -1)"},
  {"tty/read-key", " [timeout-ms]) -> key str on down/repeat or nil on timeout/eof (skips key-up and mouse events; timeout-ms -1..86400000 def -1)"},
  {"audio/note->hz", " note) -> int frequency in milli-Hz (12-TET LUT: MIDI int 0..127 or note str like \"A4\"->440000, \"C#5\", \"Bb3\")"},
  {"audio/synth", " spec-map) -> list of signed 16-bit PCM ints -32768..32767 (opts: wave sine|square|triangle|saw|noise def sine, freq_mhz 1..20000000 > freq_hz 1..20000 > note def 440000 mHz, duration_ms 1..60000 def 250, sample_rate 8000..48000 def 22050, amp 0..1000 def 500, attack_ms 0..60000 def 5, decay_ms 0..60000 def 20, sustain 0..1000 def 700, release_ms 0..60000 def 20, seed int def 1; <=2646000 samples)"},
  {"audio/seq", " mml [opts]) -> list of signed 16-bit PCM ints (whitespace tokens NOTE[:DUR_MS] or R[:DUR_MS]; opts same as audio/synth with default step duration_ms 150 or tempo 20..600 BPM -> 60000/tempo ms; explicit duration_ms overrides tempo; <=2646000 samples)"},
  {"audio/mix", " tracks [gain-permille]) -> mixed & clamped PCM int list (0..64 tracks, zero-padded to longest, gain 0..10000 def 1000; <=2646000 samples)"},
  {"audio/wav-encode", " samples [sample-rate]) -> RIFF 16-bit mono PCM WAV byte list 0..255 (sample-rate 8000..48000 def 22050; <=2646000 samples)"},
  {"audio/wav-decode", " wav-bytes) -> {sample_rate,channels,bits,samples} (parses 16-bit PCM RIFF/WAVE <=16 MiB, <=2646000 samples; stereo channels:2 returns interleaved L/R samples)"},
  {"audio/backends", ") -> {pipe,coreaudio,winmm,webaudio,headless,default} map of real-time streaming PCM audio backends on this host"},
  {"zip/create", " entries) -> PKZIP archive byte list 0..255 (entries: list <=1024 of {\"name\" str \"data\" str|byte-list \"compress\" bool def true}; pure-core STORE or RFC 1951 DEFLATE; <=16 MiB total; rejects path traversal/drive prefixes/duplicates)"},
  {"zip/list", " zip-bytes) -> list of {name:str,size:int,compressed_size:int,method:str,crc32:int(0..4294967295)} (parses single-disk PKZIP central directory <=16 MiB, <=4096 entries; method: \"store\"|\"deflate\"|\"unknown\"; crc32 is unsigned int, use (to-int (hash/crc32-bytes b) 16) to compare)"},
  {"zip/extract", " zip-bytes) -> list of {name:str,bytes:list[int],size:int,crc32:int(0..4294967295)} (pure-core STORE/DEFLATE extract verifying LFH==CD, CRC-32 & size; rejects encrypted/multi-disk/unsafe paths; 16 MiB cumulative bomb cap)"},
  {"utf8/valid?", " str-or-bytes) -> bool (strict RFC 3629 UTF-8 validation; rejects overlongs, surrogates U+D800..U+DFFF, >U+10FFFF; byte 0 U+0000 is valid in byte-list inputs)"},
  {"utf8/len", " str) -> int Unicode scalar value count (errors on invalid UTF-8)"},
  {"utf8/chars", " str) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)"},
  {"utf8/slice", " str start [end]) -> codepoint-indexed UTF-8 slice (supports negative indices clamped to bounds; errors on invalid UTF-8)"},
  {"utf8/codepoints", " str) -> list of Unicode scalar value ints (errors on invalid UTF-8)"},
  {"utf8/from-codepoints", " int-list) -> UTF-8 str (encodes scalar values 1..0x10FFFF; rejects NUL 0, surrogates, >0x10FFFF)"},
  {"toml/parse", " text) -> map (pure-core TOML 1.0 parser: strict UTF-8, bare/quoted/dotted keys, [table], [[array]], basic/literal/multiline strings, hex/oct/bin/dec ints, bools, floats & RFC 3339 datetimes as str, arrays, closed inline tables; <=4 MiB, depth <=64)"},
  {"toml/encode", " map) -> canonical TOML 1.0 str (sorted keys, scalars before [table]/[[array]]; strings incl parsed floats/datetimes emit as quoted TOML strings; rejects nil/fn values, depth <=64)"},
  {"xml/parse", " text) -> Hiccup (tag attrs-map child...) symmetric with svg/render (strict UTF-8; attrs-map always {} when empty; strips comments/PIs/DOCTYPE; merges adjacent text/CDATA/entities; preserves whitespace text; rejects NUL/surrogates/mismatched tags; <=4 MiB, depth <=128)"},
  {"cc/compile", " c-src [opts]) -> static executable byte list 0..255 (pure-core zero-dependency Stage-0 C0 compiler; \"c99\" true with \"target\" \"wasm32\" selects the built-in Stage-2 compiler for a C99 subset in the C and shimu.wasm runtimes; targets: \"linux-x86_64\" static W^X ELF64, \"linux-arm64\" static W^X AArch64 ELF64, \"macos-arm64\" PIE Apple Silicon Mach-O 64 with pure-core SHA-256 ad-hoc LC_CODE_SIGNATURE, \"windows-x86_64\" standalone PE32+ .exe importing kernel32.dll, \"wasm32\" WebAssembly 1.0 + WASI Preview 1 .wasm, or a zero-import reactor .wasm with \"c99\" true and \"preamble\" false — zero gcc, zero Xcode, zero Visual Studio, zero Emscripten; opts: {\"target\" \"linux-x86_64\"|\"linux-arm64\"|\"macos-arm64\"|\"windows-x86_64\"|\"wasm32\" \"preamble\" bool def true \"c99\" bool def false \"long64\" bool def false (64-bit long for c99) \"defines\" map-of-ident-to-str}; an unknown option is an error; <=512 KiB src, <=4 MiB output)"},
  {"cc/recon", " [opts]) -> {os,arch,ready,best,candidates,stage0,anomalies,hints} (in-process C99 compiler expert discovery across host PATH, platform toolchains, and ext/ cache; skips macOS CLT stubs and headerless Linux ext-tcc; respects --deny c-compiler/exec/fs-read; opts: {\"compiler\" str \"scan_all\" bool \"no_cache\" bool})"},
  {"str/slugify", " s) -> lowercase ASCII hyphen-slug"},
  {"str/snake-case", " s) -> ASCII snake_case str (splits separators & camelCase/acronyms)"},
  {"str/kebab-case", " s) -> ASCII kebab-case str (splits separators & camelCase/acronyms)"},
  {"str/camel-case", " s) -> ASCII camelCase str (splits separators & camelCase/acronyms)"},
  {"str/pascal-case", " s) -> ASCII PascalCase str (splits separators & camelCase/acronyms)"},
  {"str/indent", " s prefix) -> prefix every line in s"},
  {"str/dedent", " s) -> strip common leading spaces/tabs"},
  {"str/wrap", " s width) -> word-wrap paragraphs to width"},
  {"str/shell-quote", " s) -> POSIX single-quoted shell-safe str"},
  {"str/shell-split", " s) -> list of shlex-tokenized argv strs (quotes, \\ escapes; errors on unclosed quote/trailing \\)"},
  {"str/html-escape", " s) -> HTML-escaped str (& < > \" ')"},
  {"str/html-unescape", " s) -> HTML-unescaped str (&amp; &lt; &gt; &quot; &apos; &#N; &#xH;/&#XH;; leaves unknown/NUL/surrogate/OOB literal)"},
  {"str/escape-regex", " s) -> str escaping POSIX ERE metacharacters .^$*+?()[]{}|\\"},
  {"str/common-prefix", " xs) -> longest common byte prefix str of string list (\"\" if empty)"},
  {"str/common-suffix", " xs) -> longest common byte suffix str of string list (\"\" if empty)"},
  {"str/distance", " a b) -> Levenshtein edit distance int (bytes)"},
  {"str/count", " s sub) -> non-overlapping occurrence count int"},
  {"str/const-eq?", " a b) -> constant-time byte equality bool"},
  {"table/format", " headers rows) -> aligned Markdown table str (escapes | and newlines)"},
  {"list/slice", " xs start [end]) -> sub-list ([start, end) exclusive end, neg idx ok)"},
  {"list/frequencies", " xs) -> map of (to-str el) -> count"},
  {"list/frequencies-by", " f xs) -> map of (to-str (f el)) -> count"},
  {"list/interleave", " xs ys) -> interleaved list (x0 y0 x1 y1 ...) up to shorter list"},
  {"list/min-by", " f xs) -> element minimizing (f el), or nil"},
  {"list/max-by", " f xs) -> element maximizing (f el), or nil"},
  {"list/window", " xs n) -> list of sliding windows of length n (n > 0)"},
  {"list/transpose", " rows) -> transposed list of lists (truncates to shortest row)"},
  {"zip-map", " keys vals) -> map pairing (to-str k) -> v"},
  {"set/union", " a b) -> deduplicated union list preserving order"},
  {"set/intersect", " a b) -> deduplicated intersection list preserving order"},
  {"set/diff", " a b) -> deduplicated elements of a not in b"},
  {"set/subset?", " a b) -> bool (true if every element of list a occurs in list b)"},
  {"set/sym-diff", " a b) -> deduplicated symmetric difference ((a\\b) union (b\\a))"},
  {"set/disjoint?", " a b) -> bool (true if lists a and b share no equal element)"},
  {"graph/topo-sort", " adj-map) -> topo order list (edge u->[v] puts u before v, lex tie-break, auto-includes target-only nodes; errors on cycle)"},
  {"map/invert", " m) -> new map swapping (to-str v) -> k"},
  {"math/abs", " n) -> int (errors on INT64_MIN overflow)"},
  {"math/sign", " n) -> -1, 0, or 1"},
  {"math/isqrt", " n) -> exact floor(sqrt(n)) int for n >= 0"},
  {"math/log2", " n) -> exact floor(log2(n)) int for n > 0"},
  {"math/clamp", " n lo hi) -> int clamped to [lo, hi]"},
  {"math/pow", " base exp) -> int (exp >= 0)"},
  {"math/gcd", " a b) -> non-negative int GCD (errors on INT64_MIN overflow)"},
  {"math/lcm", " a b) -> non-negative int LCM (errors on overflow)"},
  {"math/factorial", " n) -> exact int n! for n in 0..20 (errors on <0 or overflow)"},
  {"math/comb", " n k) -> exact binomial coefficient C(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)"},
  {"math/perm", " n k) -> exact k-permutations P(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)"},
  {"math/stats", " xs) -> {count,sum,min,max,mean,median} (all ints) for non-empty int list"},
  {"time/format-iso", " epoch) -> UTC ISO-8601 YYYY-MM-DDTHH:MM:SSZ"},
  {"time/parse-iso", " iso-str) -> UTC unix epoch int"},
  {"time/now-iso", ") -> current UTC ISO-8601 str"},
  {"time/parts", " epoch) -> {year,month,day,hour,min,sec,wday,yday} UTC map (0001..9999; wday 0=Sun..6=Sat, yday 1..366)"},
  {"time/make-utc", " y m d [H M S]) -> UTC unix epoch int (3 or 6 args, strict Gregorian 0001..9999)"},
  {"cron/match?", " expr epoch) -> bool (5-field UTC cron min hr dom mon dow; *, n, a-b, /step, lists; Sun=0|7, Vixie DOM/DOW OR)"},
  {"semver/parse", " s) -> {major,minor,patch,pre,build} (SemVer 2.0.0)"},
  {"semver/valid?", " s) -> bool (true iff valid SemVer 2.0.0)"},
  {"semver/compare", " a b) -> -1|0|1 (SemVer 2.0.0 precedence)"},
  {"semver/satisfies?", " ver range) -> bool (SemVer 2.0.0 range: || OR, space AND; ops * = != < <= > >= ^ ~ attached)"},
  {"rand/seed", " n) -> nil (seeds deterministic SplitMix64 PRNG)"},
  {"rand/int", " [lo] hi) -> int in [lo, hi) (default lo=0)"},
  {"uuid/v4", ") -> RFC 4122 v4 UUID str"},
  {"uuid/valid?", " s) -> bool (strict 36-char case-insensitive hex UUID 8-4-4-4-12 check)"},
  {"uuid/v5", " ns name) -> deterministic RFC 4122 v5 SHA-1 UUID str (ns: UUID str or \"dns\"|\"url\"|\"oid\"|\"x500\")"},
  {"md/blocks", " md-str) -> list of fenced shimu code strings"},
  {"json/encode", " val [pretty?]) -> json-str (preserves map key order; errors on fn/macro)"},
  {"json/parse", " json-str) -> val"},
  {"json/valid?", " json-str) -> bool (true iff json-str parses as valid JSON)"},
  {"json/ptr", " val ptr [default]) -> val (RFC 6901 JSON Pointer)"},
  {"json/merge-patch", " target patch) -> RFC 7396 merged value"},
  {"jsonl/parse", " text) -> list of parsed JSON values per line"},
  {"jsonl/encode", " xs) -> newline-delimited compact JSON str"},
  {"csv/parse", " text [delim]) -> list of rows (RFC 4180)"},
  {"csv/encode", " rows [delim]) -> RFC 4180 CSV str"},
  {"ini/parse", " text) -> map of section -> map of key -> str (top-level \"\"; strips outer quotes; keeps empty [sec])"},
  {"ini/encode", " m) -> INI str (coerces vals via to-str; auto-quotes edge spaces/quotes; no trailing newline)"},
  {"dotenv/parse", " text) -> map of KEY->VAL from single-line .env text (export, quotes, escapes, # comments)"},
  {"dotenv/encode", " m) -> .env str (coerces vals via to-str; auto-quotes specials/newlines; no trailing newline)"},
  {"hex/encode", " s) -> lowercase hex str"},
  {"hex/decode", " hex) -> str (errors on odd/invalid/NUL)"},
  {"hex/encode-bytes", " bytes) -> lowercase hex str (0..255)"},
  {"hex/decode-bytes", " hex) -> list of ints 0..255"},
  {"b32/encode-bytes", " bytes) -> uppercase RFC 4648 Base32 str (0..255)"},
  {"b32/decode-bytes", " b32) -> list of ints 0..255 (case-insensitive, padded/unpadded)"},
  {"bytes/pack-be", " n width) -> big-endian list of width (1..8) low two's-complement bytes 0..255"},
  {"bytes/unpack-be", " bytes) -> int unpacked big-endian from 1..8 bytes (1..7B unsigned, 8B signed)"},
  {"bytes/pack-le", " n width) -> little-endian list of width (1..8) low two's-complement bytes 0..255"},
  {"bytes/unpack-le", " bytes) -> int unpacked little-endian from 1..8 bytes (1..7B unsigned, 8B signed)"},
  {"bytes/xor", " data key) -> byte list XORing data with repeating non-empty key (0..255)"},
  {"bytes/index-of", " data needle [start]) -> 0-based byte index or -1 (0..255, NUL-safe; start<0 -> 0)"},
  {"bytes/starts-with?", " data pfx) -> bool (0..255, NUL-safe)"},
  {"bytes/ends-with?", " data sfx) -> bool (0..255, NUL-safe)"},
  {"bytes/const-eq?", " a b) -> bool (constant-time equality on byte lists 0..255; NUL-safe)"},
  {"url/encode", " s) -> RFC 3986 percent-encoded str"},
  {"url/decode", " s) -> decoded str (errors on bad escape/NUL)"},
  {"url/parse", " url) -> {scheme,userinfo,host,port,path,query,fragment,params}"},
  {"url/query-encode", " m) -> sorted RFC 3986 query string"},
  {"url/query-parse", " qs) -> map of decoded k -> v (optional leading '?', + as space, last wins)"},
  {"jwt/decode", " token) -> {header:map,payload:map,signature:str} (decode-only; pair with hash/hmac-sha256 to verify)"},
  {"hash/crc32", " s) -> 8-char IEEE CRC-32 lowercase hex"},
  {"hash/crc32-bytes", " bytes) -> 8-char IEEE CRC-32 lowercase hex (0..255, NUL-safe)"},
  {"hash/adler32-bytes", " bytes) -> 8-char RFC 1950 Adler-32 lowercase hex (0..255, NUL-safe)"},
  {"hash/fnv1a", " s) -> 16-char 64-bit FNV-1a lowercase hex"},
  {"net/cidr-contains?", " cidr ip) -> bool (strict IPv4 CIDR; masks host bits; errors on invalid)"},
  {"net/cidr-info", " cidr) -> {network:str,broadcast:str,mask:str,prefix:int,count:int} (strict IPv4; masks host bits)"},
  {"net/cidr-overlap?", " cidr1 cidr2) -> bool (true if two strict IPv4 CIDRs share any address)"},
  {"net/cidr-subnets", " cidr new-pfx) -> list of canonical child CIDR strs (masks host bits, new-pfx in pfx..32, max 1024)"},
  {"net/ip-to-int", " ip) -> int 0..4294967295 (strict IPv4, no leading zeros)"},
  {"net/int-to-ip", " n) -> dotted IPv4 str for int 0..4294967295"},
  {"net/ip-valid?", " s) -> bool (strict dotted IPv4 check, no leading zeros)"},
  {"diff/lines", " a b) -> list of {\"op\" \"eq\"|\"del\"|\"ins\" \"line\" str}"},
  {"print", " x...) -> nil (space-joins args)"},
  {"println", " x...) -> nil (space-joins args + newline)"},
  {"eprint", " x...) -> nil (space-joins args to stderr without newline)"},
  {"eprintln", " x...) -> nil (space-joins args + newline to stderr)"},
  {"dbg", " val [label]) -> prints repr to stderr and returns val"},
  {"assert", " cond [msg]) -> true or raises assertion error"},
  {"assert-eq", " got want [msg]) -> true or raises assertion error"},
  {"io/read-stdin", ") -> str"},
  {"error", " msg) -> raises catchable error"},
  {"parse", " src) -> list-of-forms"},
  {"eval", " form) -> val"},
  {"macroexpand", " form) -> expanded AST form"},
  {"gensym", " [prefix]) -> unique sym (for hygienic macros; default prefix \"G\")"},
  {"self/emit-c", ") -> c99-source-str"},
  {"sys/args", ") -> list of CLI script args (index 0 is first arg, excludes script path)"},
  {"sys/script-path", ") -> canonical realpath str of current script/module or nil"},
  {"sys/script-dir", ") -> parent directory str of current script/module or nil"},
  {"sys/main?", ") -> bool (true if top-level entrypoint, false inside load/import)"},
  {"sys/home", ") -> interpreter home directory str (zero env vars; <exe-dir> or ../share/shimu)"},
  {"sys/runtime", ") -> \"sh\"|\"c\""},
  {"host/call", " port cmd [arg]) -> val (invoke host-mounted device port; fails closed if unmounted)"},
  {"sys/shell", ") -> str"},
  {"sys/os", ") -> \"linux\"|\"macos\"|\"windows\"|\"bsd\"|\"unknown\""},
  {"sys/arch", ") -> \"x86_64\"|\"arm64\"|\"arm\"|\"x86\"|\"riscv64\"|\"ppc64le\"|\"s390x\"|\"unknown\""},
  {"sys/cwd", ") -> str"},
  {"sys/time", ") -> int (unix epoch seconds)"},
  {"sys/pid", ") -> int (process id)"},
  {"sys/sleep", " ms) -> nil (sleep integer milliseconds)"},
  {"sys/trap", " sig handler) -> true (sig: \"INT\"|\"TERM\"|\"HUP\"|\"USR1\"|\"USR2\"; handler: (fn (sig))|nil|\"default\"|\"ignore\"; safe synchronous delivery; sys/sleep wakes to run trap then resumes if handler returns)"},
  {"sys/exit", " [code]) -> exits process with code"},
  {"sys/version", ") -> str"},
  {"sys/caps", ") -> map"},
  {"sys/cap?", " name) -> bool"},
  {"sys/api", ") -> map"},
  {"sys/spec", ") -> map"},
  {"mcp/serve", " tools [{\"name\" str \"version\" str}]) -> {handled} (pure-core JSON-RPC 2.0 MCP stdio server; tools:{name:{\"description\" str \"schema\" map \"annotations\" map \"handler\" (fn (args) -> str|json)}}; errors->isError:true; handled counts valid msgs incl notifications)"},
  {"ipc/available?", ") -> bool (true iff started with valid --ipc-fds and not closed; never errors)"},
  {"ipc/write", " data [timeout-ms]) -> true (write str to parent IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms)"},
  {"ipc/read-line", " [timeout-ms]) -> str|nil (reads line from parent IPC pipe stripping \\n/\\r\\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap)"},
  {"ipc/close", ") -> true (close child IPC pipe fds and set ipc/available? to false; idempotent)"},
  {"gfx/backends", ") -> {wayland,x11,cocoa,win32,web,tty,browser,headless,default} map of display backends on this host"},
  {"gfx/fb", " width height [color]) -> {id,w,h} RGBA software framebuffer handle (color: 0xRRGGBB/0xRRGGBBAA int, \"#RGB\"/\"#RRGGBB\"/\"#RRGGBBAA\", or named)"},
  {"gfx/fb-free", " fb) -> true (frees framebuffer handle; idempotent)"},
  {"gfx/clear", " fb color) -> fb (fills framebuffer with color)"},
  {"gfx/pixel", " fb x y color) -> fb (alpha-blended clipped pixel set)"},
  {"gfx/get-pixel", " fb x y) -> int (packed 0xRRGGBBAA pixel or 0 if out of bounds)"},
  {"gfx/rect", " fb x y w h color [fill?]) -> fb (filled default true or 1px outline rectangle)"},
  {"gfx/line", " fb x0 y0 x1 y1 color [thickness]) -> fb (Bresenham line)"},
  {"gfx/circle", " fb cx cy r color [fill?]) -> fb (filled default true or outline circle)"},
  {"gfx/ellipse", " fb cx cy rx ry color [fill?]) -> fb (filled default true or outline ellipse)"},
  {"gfx/poly", " fb points color [fill?]) -> fb (scanline-filled or outlined polygon from ((x y)...))"},
  {"gfx/text", " fb x y text color [scale [font]]) -> fb (crisp built-in bitmap fonts: \"8x8\" default, \"5x7\" compact, \"sans\" proportional workstation, \"8x16\" IBM VGA; scale 1..16)"},
  {"gfx/text-size", " text [scale [font]]) -> {\"w\" int \"h\" int} (exact pixel bounds for built-in bitmap fonts \"8x8\"|\"5x7\"|\"sans\"|\"8x16\")"},
  {"gfx/blit", " dst src dx dy [{\"sx\" int \"sy\" int \"sw\" int \"sh\" int \"scale\" int}]) -> dst (alpha-blended scaled blit)"},
  {"gfx/blit-indexed", " fb pixels-or-path [palette]) -> fb (fast 256-color indexed VGA/SVGA palette blit from byte list or raw file path [cap: fs-read]; palette is 256 colors, 768 RGB bytes, or nil when data appends 768 RGB bytes)"},
  {"gfx/blit-rgb", " fb bytes-or-path) -> fb (fast true-color 24-bit RGB blit from W*H*3 byte-list or raw RGB24 file path)"},
  {"gfx/to-bmp", " fb) -> byte-list (uncompressed 24-bit BMP)"},
  {"gfx/to-ppm", " fb) -> byte-list (binary P6 PPM)"},
  {"gfx/to-ansi", " fb [{\"max_w\" int \"max_h\" int}]) -> str (24-bit ANSI truecolor half-block render)"},
  {NULL, NULL}
};

static void api_cap_c(Val *m, cstr c, cstr fns) {
  cstr p = get_cap_provider(c);
  if (!p) return;
  char buf[512];
  snprintf(buf, sizeof(buf), "%s (%s): %s", c, p, fns);
  mputs(m, c, buf);
}

static Val *build_api_map(void) {
  Val *m = mkm();
  SB(csb); sb_s(&csb, "core:");
  for (uz i = 0; CORE_SPECS[i][0]; i++) { sb_c(&csb, ' '); sb_s(&csb, CORE_SPECS[i][0]); }
  mput(m, "core", sb_to_val(&csb));
  char buf[512];
  cstr p;
  api_cap_c(m, "env", "env/get env/all");
  if ((p = get_cap_provider("fs-read")) != NULL) {
    snprintf(buf, sizeof(buf), "fs-read (%s): fs/exists? fs/dir? fs/file? fs/symlink? fs/realpath fs/readlink fs/stat fs/read fs/read-bytes fs/watch load import sys/which cmd/resolve cmd/list%s", p,
         get_cap_provider("fs-rich") ? " fs/list fs/walk fs/glob" : "");
    mputs(m, "fs-read", buf);
  }
  if ((p = get_cap_provider("fs-write")) != NULL) {
    snprintf(buf, sizeof(buf), "fs-write (%s): fs/write fs/write-bytes fs/append fs/mktemp fs/chmod fs/symlink fs/touch fs/with-lock%s%s", p,
         get_cap_provider("fs-read") ? " fs/copy self/bundle cc/build" : "",
         get_cap_provider("fs-rich") ? " fs/write-atomic fs/write-bytes-atomic fs/mkdir fs/mv fs/rm" : "");
    mputs(m, "fs-write", buf);
  }
  if ((p = get_cap_provider("exec")) != NULL) {
    snprintf(buf, sizeof(buf), "exec (%s): sh/exec proc/run proc/parallel proc/spawn proc/write proc/close-stdin proc/read-line proc/ipc-write proc/ipc-read-line proc/ipc-close proc/wait proc/kill%s", p,
         get_cap_provider("fs-write") ? " cc/exec" : "");
    mputs(m, "exec", buf);
  }
  if ((p = get_cap_provider("c-compiler")) != NULL && get_cap_provider("fs-write") != NULL) {
    snprintf(buf, sizeof(buf), "c-compiler (%s): self/compile self/install%s", p,
         get_cap_provider("exec") ? " c/run" : "");
    mputs(m, "c-compiler", buf);
  }
  api_cap_c(m, "math-float", "math/eval");
  api_cap_c(m, "json-query", "json/query");
  api_cap_c(m, "regex", "re/match? re/replace re/find-all");
  api_cap_c(m, "crypto-hash", "hash/sha1 hash/sha1-bytes hash/hmac-sha1 hash/hmac-sha1-bytes hash/sha256 hash/sha256-bytes hash/hmac-sha256 hash/hmac-sha256-bytes hash/sha512 hash/sha512-bytes hash/hmac-sha512 crypto/hkdf-sha256 crypto/pbkdf2-sha256");
  if ((p = get_cap_provider("http")) != NULL) {
    snprintf(buf, sizeof(buf), "http (%s): http/get http/post http/req http/parallel%s", p,
         get_cap_provider("fs-write") ? " http/download" : "");
    mputs(m, "http", buf);
  }
  api_cap_c(m, "base64", "b64/encode b64/decode b64/encode-bytes b64/decode-bytes b64/url-encode b64/url-decode b64/url-encode-bytes b64/url-decode-bytes");
  api_cap_c(m, "git", "git/status git/rev");
  api_cap_c(m, "sys-info", "sys/hostname sys/user sys/uid sys/cpu-count sys/mem sys/disk");
  api_cap_c(m, "desktop", "ui/clip-get ui/clip-set ui/notify ui/open");
  api_cap_c(m, "net", "net/dns net/port-open? net/tcp-req net/unix-req");
  api_cap_c(m, "net-listen", "http/serve");
  api_cap_c(m, "audio", "audio/play audio/open audio/write audio/write-pcm audio/close");
  api_cap_c(m, "gui", "gfx/open gfx/present gfx/poll-event gfx/push-event gfx/set-title gfx/close gfx/loop");
  return m;
}

static void sfn_c(Val *m, cstr k, cstr r) {
  SB(sb); sb_c(&sb, '('); sb_s(&sb, k); sb_s(&sb, r);
  mput(m, k, sb_to_val(&sb));
}
static void sfnc_c(Val *m, cstr c, cstr k, cstr r) {
  SB(sb); sb_c(&sb, '('); sb_s(&sb, k); sb_s(&sb, r); sb_s(&sb, " [cap: "); sb_s(&sb, c); sb_c(&sb, ']');
  mput(m, k, sb_to_val(&sb));
}

static Val *build_spec_map(void) {
  Val *sm = mkm();
  mputs(sm, "name", "shimu");
  mputs(sm, "version", SHIMU_VERSION);
  mputs(sm, "runtime", SHIMU_RUNTIME_NAME);
  mputs(sm, "shell", "native-c");
  mputs(sm, "os", CAP_OS);
  mput(sm, "syntax", mks("S-expressions: (fn arg ...); ';' line comments and leading '#!' shebang skipped; builtins are first-class values; literals: nil true false int (-?[0-9]+ or -?0x[0-9a-fA-F]+) \"str\" (strict escapes \\n \\t \\r \\\" \\\\ \\xHH \\uXXXX) 'quoted `quasiquoted ,unquoted ,@spliced; maps use (map k v ...) (no {...} literal); only false and nil are falsy; collections are immutable; str/len and str/slice operate on bytes while str/chars iterates UTF-8 codepoints; = < <= > >= accept 2+ args (< <= > >= work on int or str); and/or return operand values; try/catch binds error message str; json/parse decodes integers as int and non-integer numbers as str; --md runs fenced shimu blocks sequentially in one shared env; --json emits {ok,runtime,value|error,[stdout],[line],[file],[trace]} (--check --json yields value:{ok,forms}); builtin crypto-hash/base64 stay on under --allow unless listed in --deny; --fs-root <dir> jails host paths (rel paths use cwd; pair with --deny exec); --trace-effects <file|-> appends permitted host calls as {\"fn\",\"cap\",\"target\"} JSONL."));

  Val *sf = mkm();
#define SF(k, r) sfn_c(sf, (k), (r))
#define SFNC(k, r) sfnc_c(fn, c, (k), (r))
  SF("quote", " x) | 'x -> unevaluated datum");
  SF("quasiquote", " x) | `x -> template with ,unquote and ,@unquote-splicing");
  SF("def", " sym expr) -> bind in current scope");
  SF("set!", " sym expr) -> mutate existing lexical binding");
  SF("let", " ((k v) ...) body...) -> sequential lexical bindings");
  SF("if", " cond then [else]) -> branch");
  SF("if-let", " (sym expr) then [else]) -> bind sym if expr truthy, else eval else");
  SF("when", " cond body...) -> eval body if cond truthy, else nil");
  SF("when-let", " (sym expr) body...) -> bind sym and eval body if expr truthy, else nil");
  SF("unless", " cond body...) -> eval body if cond falsy, else nil");
  SF("cond", " (test expr)... [(else expr)]) -> multi-branch conditional");
  SF("case", " expr (datum body...)... [(else body...)]) -> matches expr against unevaluated single-datum clauses");
  SF("do", " e1 e2 ...) -> sequence, returns last");
  SF("while", " cond body...) -> loop while cond is truthy");
  SF("for", " (sym seq) body...) -> iterate list with fresh binding per iteration");
  SF("loop", " ((k v) ...) body...) -> constant-stack tail-recursive loop with (recur ...)");
  SF("recur", " next...) -> rebind enclosing loop or fn/defn params and jump to start");
  SF("break", " [val]) -> exit enclosing while/for/loop with val (default nil)");
  SF("continue", ") -> skip to next iteration of enclosing while/for");
  SF("return", " [val]) -> return val (default nil) from enclosing fn/defn");
  SF("defined?", " sym) -> bool (true if sym is bound in lexical scope)");
  SF("and", " e1 ...) -> short-circuit AND, returns first falsy or last operand");
  SF("or", " e1 ...) -> short-circuit OR, returns first truthy or last operand");
  SF("->", " x step...) -> thread x as first arg through steps");
  SF("->>", " x step...) -> thread x as last arg through steps");
  SF("fn", " (p1 ... [& rest]) body...) -> lexical closure");
  SF("defn", " name (params... [& rest]) body...) -> define function");
  SF("defmacro", " name (params... [& rest]) body...) -> define AST macro");
  SF("try", " expr [(catch err-sym handler...)] [(finally cleanup...)]) -> catch runtime errors and/or guarantee cleanup");
  mput(sm, "special_forms", sf);

  Val *sb = mkm();
  mput(sb, "allow", g_sandbox_has_allow ? mks(g_sandbox_allow ? g_sandbox_allow : "") : V_NIL);
  mput(sb, "deny",  (g_sandbox_deny && *g_sandbox_deny) ? mks(g_sandbox_deny) : V_NIL);
  mput(sb, "fs_root", g_fs_root ? mks(g_fs_root) : V_NIL);
  mput(sm, "sandbox", sb);

  mput(sm, "caps", build_caps_map());

  Val *fn = mkm(); cstr c = NULL;
  for (uz i = 0; CORE_SPECS[i][0]; i++) sfn_c(fn, CORE_SPECS[i][0], CORE_SPECS[i][1]);
  if (get_cap_provider("env")) {
    c = "env";
    SFNC("env/get", " name [default]) -> str|nil");
    SFNC("env/all", ") -> map of all inherited environment variables");
  }
  if (get_cap_provider("fs-read")) {
    c = "fs-read";
    SFNC("fs/exists?", " path) -> bool");
    SFNC("fs/dir?", " path) -> bool");
    SFNC("fs/file?", " path) -> bool");
    SFNC("fs/symlink?", " path) -> bool (true if path is a symlink, even if broken)");
    SFNC("fs/realpath", " path) -> canonical resolved absolute path str");
    SFNC("fs/readlink", " path) -> raw symlink target str (does not follow)");
    SFNC("fs/stat", " path) -> {exists,type,size,mtime,mode,uid,gid,links} (follows symlinks; type:\"file\"|\"dir\"|\"other\"|nil, mode:int 0..4095|nil)");
    SFNC("fs/read", " path) -> str");
    SFNC("fs/read-bytes", " path [offset [max-len]]) -> list of ints 0..255 (NUL-safe; optional byte offset & max length)");
    SFNC("load", " path) -> evals file in current env");
    SFNC("import", " path [prefix]) -> cached module map; ./.. = script-dir, bare = sys/home, / = abs (zero fallbacks); optional prefix binds into scope");
    SFNC("sys/which", " cmd) -> executable path str or nil");
    SFNC("cmd/resolve", " name) -> {name,path,origin} map or nil (base/cmd > ext/cmd > ~/.shimu/cmd)");
    SFNC("cmd/list", ") -> sorted list of {name,path,origin,desc} installed commands");
    SFNC("fs/watch", " path {\"interval_ms\" int \"timeout_ms\" int \"max_events\" int \"recursive\" bool \"on_ready\" (fn ())} (fn ({kind,path}) -> bool|any)) -> {events,polls} (kind: \"created\"|\"modified\"|\"deleted\", path: rel/basename; defaults: 100ms [20..60000], 5000ms [0..3600000], max 0, recursive false; return false to stop; --fs-root jailed)");
    if (get_cap_provider("fs-rich")) {
      c = "fs-read";
      SFNC("fs/list", " dir) -> sorted list of basenames (incl dotfiles, excl . ..)");
      SFNC("fs/walk", " dir [{\"max_depth\" int \"files_only\" bool \"glob\" str}]) -> sorted dir-prefixed paths");
      SFNC("fs/glob", " pat [dir]) -> sorted matching paths");
    }
  }
  if (get_cap_provider("fs-write")) {
    c = "fs-write";
    SFNC("fs/write", " path content) -> true");
    SFNC("fs/write-bytes", " path byte-list) -> true (0..255, NUL-safe)");
    SFNC("fs/append", " path content) -> true");
    SFNC("fs/mktemp", " [prefix] [is-dir?]) -> unique temp path");
    SFNC("fs/chmod", " path mode) -> true (mode: int 0..4095 or octal str like \"0755\")");
    SFNC("fs/symlink", " target linkpath) -> true (creates symlink; jailed under --fs-root)");
    SFNC("fs/touch", " path [mtime]) -> true (create if absent or update mtime epoch)");
    SFNC("fs/with-lock", " path fn [timeout-ms]) -> result of (fn) under atomic lockdir (default 5000ms)");
    SFNC("self/bootstrap", " [path [opts]]) -> {ok,path,sysroot,stage1_path,stage1_include,bytes,target,compiler,runtime,gen1_bytes,gen1_sha256,gen2_bytes,gen2_sha256,gen3_bytes,gen3_sha256,s1_fixpoint,s2_gen1_bytes,s2_gen1_sha256,s2_gen2_bytes,s2_gen2_sha256,s2_gen3_bytes,s2_gen3_sha256,s2_fixpoint,fixpoint,smoke_out,verified,elapsed_ms} (zero-GCC Stage-0 -> Stage-1 C89 -> Stage-2 C99-subset compiler on a linux-x86_64 host with exec: bit-exact fixpoint of Stage-1 and Stage-2 + C99 smoke test + C99 sysroot; a different host gets only the linux-x86_64 Stage-1 compiler and verified false; opts: {\"verbose\" bool})");
    if (get_cap_provider("fs-read")) {
      c = "fs-read,fs-write";
      SFNC("fs/copy", " src dst) -> true (binary-safe file copy)");
      SFNC("self/bundle", " script out [{\"target\" \"c\"|\"sh\" \"allow\" str \"deny\" str \"fs_root\" str \"md\" bool \"assets\" map}]) -> {ok,path,target,compiler} (default target \"c\" also needs c-compiler; \"sh\" requires --pure-sh; assets:{name:path|bytes})");
      SFNC("cc/build", " opts) -> out-path-str (unified in-process C build frontend: default C99 mode uses compiler expert across GCC/Clang/TCC/Zig-CC/MSVC with recursive-#include atomic cache and also needs c-compiler+exec; a \"target\" that is not the host uses the embedded Stage-2 C99-subset compiler; \"stage0\" true compiles single C0 file zero-GCC with fs-read+fs-write only; opts: {\"srcs\" list-or-str \"src\" str \"out\" str \"cache\" str \"cache_dir\" str \"watch_files\" list \"include_dirs\" list \"lib_dirs\" list \"libs\" list \"defines\" list-or-map \"flags\" list \"std\" str \"opt\" str \"compile_only\" bool \"shared\" bool \"compiler\" str \"fallback_lib\" str \"no_ftlc\" bool \"stage0\" bool \"stage1\" bool \"stage2\" bool \"target\" str \"preamble\" bool \"reactor\" bool \"long64\" bool \"static\" bool})");
    }
    if (get_cap_provider("fs-rich")) {
      c = "fs-write";
      SFNC("fs/write-atomic", " path content [mode]) -> true (write temp + optional mode int/octal-str before write + atomic rename)");
      SFNC("fs/write-bytes-atomic", " path byte-list [mode]) -> true (NUL-safe binary write temp + optional mode + atomic rename)");
      SFNC("fs/mkdir", " dir) -> true (mkdir -p)");
      SFNC("fs/mv", " src dst) -> true (atomic rename/move)");
      SFNC("fs/rm", " path) -> true (recursive rm -rf, idempotent)");
    }
  }
  if (get_cap_provider("exec")) {
    c = "exec";
    SFNC("sh/exec", " cmd) -> {code,out}");
    SFNC("proc/run", " argv [{\"stdin\" str \"stdin_bytes\" bytes \"cwd\" str \"env\" map \"timeout_ms\" int \"inherit_tty\" bool}]) -> {code,out,err} (env merges onto inherited env; inherit_tty passes parent stdio directly)");
    SFNC("proc/parallel", " jobs [{\"max_jobs\" int \"timeout_ms\" int}]) -> list of {code,out,err,timed_out} (<=256 jobs; item: argv list or {argv,stdin,cwd,env,timeout_ms}; max_jobs 1..64 def 4; timeout_ms 1..300000)");
    SFNC("proc/spawn", " argv [{\"cwd\" str \"env\" map \"stderr\" \"null\"|\"merge\" \"inherit_tty\" bool \"ipc\" bool}]) -> {id,pid,[ipc_fds]} (interactive child handle; default stderr:\"null\"; inherit_tty inherits parent stdio and forbids stderr; ipc adds child fds (3 4); max 32 open handles)");
    SFNC("proc/write", " handle data [timeout-ms]) -> true (write str to spawned child stdin; optional timeout 1..300000ms)");
    SFNC("proc/close-stdin", " handle) -> true (close spawned child stdin; idempotent)");
    SFNC("proc/read-line", " handle [timeout-ms]) -> str|nil (reads line stripping \\n/\\r\\n; nil on EOF; errors on timeout [1..300000 def 5000ms] or >4 MiB line)");
    SFNC("proc/ipc-write", " handle data [timeout-ms]) -> true (write str to spawned child IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms)");
    SFNC("proc/ipc-read-line", " handle [timeout-ms]) -> str|nil (reads line from spawned child IPC pipe stripping \\n/\\r\\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap)");
    SFNC("proc/ipc-close", " handle) -> true (half-close parent write end of spawned child IPC pipe; idempotent)");
    SFNC("proc/wait", " handle [timeout-ms]) -> {code,timed_out} (wait/reap spawned child; timeout_ms 0=wait; frees handle when reaped)");
    SFNC("proc/kill", " handle [sig]) -> true (send TERM|KILL|INT|HUP|USR1|USR2 to spawned child; default TERM)");
    if (get_cap_provider("fs-write")) {
      c = "exec,fs-write";
      SFNC("cc/exec", " c-src [opts]) -> {code,out,err,elf_bytes:int} (compiles via zero-dep Stage-0 cc/compile and executes natively on matching host linux-x86_64/linux-arm64/macos-arm64/windows-x86_64 without host C compiler, Xcode, or Visual Studio; caps: exec,fs-write; opts: {\"args\" list-of-str \"stdin\" str \"stdin_bytes\" bytes \"cwd\" str \"env\" map \"timeout_ms\" int \"preamble\" bool def true \"defines\" map \"target\" \"linux-x86_64\"|\"linux-arm64\"|\"macos-arm64\"|\"windows-x86_64\"}; an unknown option is an error)");
    }
  }
  if (get_cap_provider("c-compiler") && get_cap_provider("fs-write")) {
    c = "c-compiler,fs-write";
    SFNC("self/compile", " [path]) -> {ok,path,compiler,runtime,verified} (writes <path>.id)");
    SFNC("self/install", " [path]) -> {ok,path,compiler,runtime,verified}");
    if (get_cap_provider("exec")) {
      c = "c-compiler,exec,fs-write";
      SFNC("c/run", " c-src [{\"args\" list \"cflags\" list \"stdin\" str \"cwd\" str \"env\" map \"timeout_ms\" int}]) -> {code,out,err,cached} (default cflags:(\"-O2\"); cached in $TMPDIR/shimu_ccache; errors on compile/timeout)");
    }
  }
  if (get_cap_provider("math-float")) {
    c = "math-float";
    SFNC("math/eval", " expr) -> str");
  }
  if (get_cap_provider("json-query")) {
    c = "json-query";
    SFNC("json/query", " json-str query) -> str");
  }
  if (get_cap_provider("regex")) {
    c = "regex";
    SFNC("re/match?", " pat text) -> bool (byte-oriented POSIX ERE, dotall; errors on invalid regex)");
    SFNC("re/replace", " pat repl text) -> str (byte-oriented POSIX ERE, literal repl; errors on invalid regex)");
    SFNC("re/find-all", " pat text) -> list of non-overlapping matches (byte-oriented POSIX ERE; errors on invalid regex)");
  }
  if (!csv_contains(g_sandbox_deny, "crypto-hash")) {
    c = "crypto-hash";
    SFNC("hash/sha1", " text) -> 40-char SHA-1 hex (builtin; disable via --deny crypto-hash)");
    SFNC("hash/sha1-bytes", " bytes) -> 40-char SHA-1 hex (builtin, 0..255, NUL-safe)");
    SFNC("hash/hmac-sha1", " key msg) -> 40-char HMAC-SHA1 hex (builtin; disable via --deny crypto-hash)");
    SFNC("hash/hmac-sha1-bytes", " key-bytes msg-bytes) -> 40-char HMAC-SHA1 hex (builtin, 0..255, NUL-safe)");
    SFNC("hash/sha256", " text) -> 64-char SHA-256 hex (builtin; disable via --deny crypto-hash)");
    SFNC("hash/sha256-bytes", " bytes) -> 64-char SHA-256 hex (builtin, 0..255, NUL-safe)");
    SFNC("hash/hmac-sha256", " key msg) -> 64-char HMAC-SHA256 hex (builtin; disable via --deny crypto-hash)");
    SFNC("hash/hmac-sha256-bytes", " key-bytes msg-bytes) -> 64-char HMAC-SHA256 hex (builtin, 0..255, NUL-safe)");
    SFNC("hash/sha512", " text) -> 128-char SHA-512 hex (builtin; disable via --deny crypto-hash)");
    SFNC("hash/sha512-bytes", " bytes) -> 128-char SHA-512 hex (builtin, 0..255, NUL-safe)");
    SFNC("hash/hmac-sha512", " key msg) -> 128-char HMAC-SHA512 hex (builtin; disable via --deny crypto-hash)");
    SFNC("crypto/hkdf-sha256", " ikm-bytes salt-bytes info-bytes len) -> list of len derived key bytes 0..255 (all inputs byte lists 0..255; RFC 5869; len: 0..8160)");
    SFNC("crypto/pbkdf2-sha256", " pass-bytes salt-bytes iters len) -> list of len derived key bytes 0..255 (RFC 2898 PBKDF2-HMAC-SHA256; iters 1..1000000, len 0..8160)");
  }
  if (get_cap_provider("http")) {
    c = "http";
    SFNC("http/get", " url) -> str");
    SFNC("http/post", " url body [content-type]) -> str");
    SFNC("http/req", " {\"url\" str \"method\" str \"headers\" map \"body\" str \"timeout_ms\" int \"include_headers\" bool \"body_bytes\" bool \"out_file\" str}) -> {status,body} (follows <=10 http/https redirects; adds lowercased headers map with duplicates joined by \", \" when include_headers/body_bytes/out_file is set; body_bytes returns byte list <=16 MiB; out_file requires fs-write, is jailed under --fs-root, is mutually exclusive with body_bytes, and returns {status,headers,body:\"\",bytes})");
    SFNC("http/parallel", " reqs [{\"max_jobs\" int}]) -> list of {ok,status,body,error} (<=128 reqs; item: url str or http/req map incl. include_headers/body_bytes/out_file; adds headers/bytes when present and returns byte list body for body_bytes; max_jobs 1..32 def 4; error is nil when ok)");
    if (get_cap_provider("fs-write")) {
      c = "http,fs-write";
      SFNC("http/download", " url dest-path [{\"method\" str \"headers\" map \"body\" str \"timeout_ms\" int}]) -> {status,headers,bytes} (NUL-safe binary download; jailed under --fs-root)");
    }
  }
  if (!csv_contains(g_sandbox_deny, "base64")) {
    c = "base64";
    SFNC("b64/encode", " text) -> str (builtin RFC 4648; disable via --deny base64)");
    SFNC("b64/decode", " b64) -> str (errors on invalid/NUL)");
    SFNC("b64/encode-bytes", " bytes) -> base64 str (0..255)");
    SFNC("b64/decode-bytes", " b64) -> list of ints 0..255");
    SFNC("b64/url-encode", " text) -> unpadded RFC 4648 base64url str (builtin)");
    SFNC("b64/url-decode", " b64u) -> decoded str (accepts padded/unpadded; errors on invalid/NUL)");
    SFNC("b64/url-encode-bytes", " bytes) -> unpadded RFC 4648 base64url str (0..255, NUL-safe)");
    SFNC("b64/url-decode-bytes", " b64u) -> list of ints 0..255 (NUL-safe)");
  }
  if (get_cap_provider("git")) {
    c = "git";
    SFNC("git/status", " [dir]) -> str");
    SFNC("git/rev", " [dir]) -> str");
  }
  if (get_cap_provider("sys-info")) {
    c = "sys-info";
    SFNC("sys/hostname", ") -> host name str");
    SFNC("sys/user", ") -> effective username str");
    SFNC("sys/uid", ") -> effective numeric UID int");
    SFNC("sys/cpu-count", ") -> online CPU count int (>= 1)");
    SFNC("sys/mem", ") -> {total,free,avail} host memory in bytes");
    SFNC("sys/disk", " [path]) -> {total,free,avail} filesystem space in bytes (default \".\"; jailed under --fs-root)");
  }
  if (get_cap_provider("desktop")) {
    c = "desktop";
    SFNC("ui/clip-get", ") -> str (reads system clipboard)");
    SFNC("ui/clip-set", " text) -> true (writes system clipboard)");
    SFNC("ui/notify", " title [body]) -> true (sends desktop notification)");
    SFNC("ui/open", " target) -> true (opens http/https/mailto URI or --fs-root-jailed path in default desktop app)");
  }
  if (get_cap_provider("net")) {
    c = "net";
    SFNC("net/dns", " host) -> sorted unique list of IP address strings");
    SFNC("net/port-open?", " host port [timeout-ms]) -> bool (default 2000ms; returns false on refused/timeout/DNS fail)");
    SFNC("net/tcp-req", " host port payload [timeout-ms]) -> str (send, half-close, read <=4 MiB; default 5000ms; errors on timeout/NUL)");
    SFNC("net/unix-req", " sock-path payload [timeout-ms]) -> str (AF_UNIX request <=4 MiB; jailed under --fs-root; default 5000ms)");
  }
  if (get_cap_provider("net-listen")) {
    c = "net-listen";
    SFNC("http/serve", " {\"host\" str \"port\" int \"max_requests\" int \"timeout_ms\" int \"on_listen\" (fn ({host,port}))} (fn ({method,path,query,target,headers,body,remote}) -> str|{status,headers,body,stop})) -> {served,host,port} (defaults: 127.0.0.1, port 0, unlimited; lowercased req headers; 64KiB hdr/4MiB body cap)");
  }
  if (get_cap_provider("audio")) {
    c = "audio";
    SFNC("audio/play", " wav-bytes [{\"async\" bool}]) -> true (plays RIFF/WAVE byte list <=16 MiB via host player pw-play/paplay/aplay/ffplay/afplay/powershell; async:true plays non-blocking and cleans up temp file on completion)");
    SFNC("audio/open", " [opts]) -> {id,rate,channels,backend} (opens real-time streaming 16-bit PCM output: Linux pipe, macOS CoreAudio dlopen, Windows winmm.dll, Browser WebAudio, or headless; opts: rate 8000..48000 def 22050, channels 1..2 def 1, backend auto|pipe|coreaudio|winmm|webaudio|headless)");
    SFNC("audio/write", " stream samples) -> int samples written (streams signed 16-bit PCM int list -32768..32767)");
    SFNC("audio/write-pcm", " stream bytes) -> int samples written (streams raw s16le byte list 0..255 of even length)");
    SFNC("audio/close", " stream) -> {samples,peak,backend} (flushes, closes stream, and returns sample count and peak amplitude 0..32768)");
  }
  if (get_cap_provider("gui")) {
    c = "gui";
    SFNC("gfx/open", " width height [{\"title\" str \"backend\" \"auto\"|\"wayland\"|\"x11\"|\"cocoa\"|\"win32\"|\"web\"|\"tty\"|\"browser\"|\"headless\" \"scale\" 1..8 \"launch\" bool \"titlebar_h\" int>=0 \"close_right_w\" int>=0}]) -> {id,backend,w,h,scale,title,[url,port]}");
    SFNC("gfx/present", " win fb) -> true (uploads RGBA framebuffer to live window/display)");
    SFNC("gfx/poll-event", " win [timeout-ms]) -> event-map|nil (mouse/key/resize/close; default 0ms non-blocking, -1 block)");
    SFNC("gfx/push-event", " win event-map) -> true (injects normalized event into window queue)");
    SFNC("gfx/set-title", " win title) -> true (updates live window title)");
    SFNC("gfx/close", " win) -> true (closes window and releases display resources; idempotent)");
    SFNC("gfx/loop", " win fps step-fn) -> int frames (runs (step-fn frame-idx) paced to fps 1..240 until false/nil or window closes; uses requestAnimationFrame in Browser Studio)");
  }

  #undef SF
#undef SFNC
  mput(sm, "functions", fn);
  return sm;
}

static int ci_contains_c(cstr hay, cstr needle) {
  if (!needle || !needle[0]) return 1;
  uz nlen = strlen(needle), hlen = strlen(hay);
  if (nlen > hlen) return 0;
  for (uz i = 0; i + nlen <= hlen; i++) {
    uz j = 0;
    for (; j < nlen; j++) {
      unsigned char a = (unsigned char)hay[i + j];
      unsigned char b = (unsigned char)needle[j];
      if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32);
      if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + 32);
      if (a != b) break;
    }
    if (j == nlen) return 1;
  }
  return 0;
}

static Val *build_spec_scoped_c(cstr smode, cstr sarg) {
  Val *full = build_spec_map();
  if (!smode || !smode[0]) return full;
  int f = 0;
  Val *fns = mget(full, "functions", &f);
  Val *out = mkm();
  mputs(out, "name", "shimu");
  mputs(out, "version", SHIMU_VERSION);
  mputs(out, "runtime", SHIMU_RUNTIME_NAME);
  { Val *osv = mget(full, "os", &f); if (f) mput(out, "os", osv); }
  if (STREQ(smode, "brief")) {
    Val *sbx = mget(full, "sandbox", &f); if (f) mput(out, "sandbox", sbx);
    Val *cps = mget(full, "caps", &f); if (f) mput(out, "caps", cps);
    Val *sf = mget(full, "special_forms", &f);
    Val *sfl = mkl();
    if (f && sf->type == T_MAP) FOR(i, ML(sf)) lpush(sfl, mks(MK(sf, i)));
    mput(out, "special_forms", sfl);
    mputi(out, "function_count", (i64)(fns ? ML(fns) : 0));
    /* Collect sorted namespace counts */
    char **ns_k = NULL; i64 *ns_v = NULL; uz ns_n = 0, ns_cap = 0;
    if (fns && fns->type == T_MAP) {
      FOR(i, ML(fns)) {
        cstr fk = MK(fns, i);
        cstr sl = strchr(fk, '/');
        char nbuf[64];
        if (sl && (uz)(sl - fk) < sizeof(nbuf)) {
          memcpy(nbuf, fk, (uz)(sl - fk)); nbuf[sl - fk] = '\0';
        } else {
          strcpy(nbuf, "core");
        }
        uz pos = ns_n;
        for (uz j = 0; j < ns_n; j++) if (STREQ(ns_k[j], nbuf)) { pos = j; break; }
        if (pos < ns_n) {
          ns_v[pos]++;
        } else {
          if (ns_n >= ns_cap) {
            ns_cap = ns_cap ? ns_cap * 2 : 32;
            ns_k = (char **)xrealloc(ns_k, ns_cap * sizeof(char *));
            ns_v = (i64 *)xrealloc(ns_v, ns_cap * sizeof(i64));
          }
          ns_k[ns_n] = xstrdup(nbuf); ns_v[ns_n] = 1; ns_n++;
        }
      }
    }
    for (uz i = 1; i < ns_n; i++) {
      char *tk = ns_k[i]; i64 tv = ns_v[i]; uz j = i;
      while (j > 0 && strcmp(ns_k[j - 1], tk) > 0) {
        ns_k[j] = ns_k[j - 1]; ns_v[j] = ns_v[j - 1]; j--;
      }
      ns_k[j] = tk; ns_v[j] = tv;
    }
    Val *nsm = mkm();
    for (uz i = 0; i < ns_n; i++) { mputi(nsm, ns_k[i], ns_v[i]); free(ns_k[i]); }
    free(ns_k); free(ns_v);
    mput(out, "namespaces", nsm);
    mputs(out, "spec_hint", "Use --spec <namespace> (e.g. --spec hash, --spec core) or --spec --search <query> for full signatures.");
    return out;
  }
  Val *filt = mkm();
  if (STREQ(smode, "ns")) {
    uz alen = strlen(sarg);
    int is_core = STREQ(sarg, "core");
    if (fns && fns->type == T_MAP) {
      FOR(i, ML(fns)) {
        cstr fk = MK(fns, i);
        int match = is_core
          ? (strchr(fk, '/') == NULL)
          : (STREQ(fk, sarg) || (strncmp(fk, sarg, alen) == 0 && fk[alen] == '/'));
        if (match) mput(filt, fk, MV(fns, i));
      }
    }
    mputs(out, "namespace", sarg);
    mputi(out, "count", (i64)ML(filt));
    mput(out, "functions", filt);
    return out;
  }
  /* search mode */
  if (fns && fns->type == T_MAP) {
    FOR(i, ML(fns)) {
      cstr fk = MK(fns, i);
      Val *fv = MV(fns, i);
      cstr fs = (fv->type == T_STR) ? SS(fv) : "";
      if (ci_contains_c(fk, sarg) || ci_contains_c(fs, sarg)) mput(filt, fk, fv);
    }
  }
  mputs(out, "query", sarg);
  mputi(out, "count", (i64)ML(filt));
  mput(out, "functions", filt);
  return out;
}

/* ---- Process Execution Helpers (deadlock-free, injection-free) ----------- */
static char *run_argv_env(char *const argv[], const char *const env_pairs[],
              cstr in_data, uz in_len, int *exit_code, uz *out_len) {
#if defined(__shivm__)
  char *out = NULL; size_t olen = 0; int rc = -1, to = 0;
  if (shimu_sv_proc_exec(argv, env_pairs, NULL, in_data, in_len, 0, 1, 0, &out, &olen, NULL, NULL, &rc, &to) == 0) {
    if (exit_code) *exit_code = rc;
    if (out_len) *out_len = olen;
    return out ? out : xstrdup("");
  }
  if (exit_code) *exit_code = -1;
  if (out_len) *out_len = 0;
  return xstrdup("proc exec unavailable");
#endif
  int pfd[2];
  if (pipe(pfd) != 0) {
    if (exit_code) *exit_code = -1;
    return xstrdup("pipe failed");
  }
  /* Always redirect stdin when in_data != NULL (even for 0-byte ""!) so child
   * never hangs or reads parent stdin. */
  FILE *in_tmp = NULL;
  if (in_data != NULL) {
    in_tmp = tmpfile();
    if (!in_tmp) {
      close(pfd[0]); close(pfd[1]);
      if (exit_code) *exit_code = -1;
      return xstrdup("cannot create temp file");
    }
    if (in_len > 0) fwrite(in_data, 1, in_len, in_tmp);
    fflush(in_tmp);
    rewind(in_tmp);
    (void)lseek(fileno(in_tmp), 0, SEEK_SET);
  }
  pid_t pid = fork();
  if (pid < 0) {
    close(pfd[0]); close(pfd[1]);
    if (in_tmp) fclose(in_tmp);
    if (exit_code) *exit_code = -1;
    return xstrdup("fork failed");
  }
  if (pid == 0) {
    async_reset_child_signals_c();
    async_close_all_fds_in_fork_c();
    close(pfd[0]);
    dup2(pfd[1], STDOUT_FILENO);
    dup2(pfd[1], STDERR_FILENO);
    close(pfd[1]);
    if (in_tmp) {
      dup2(fileno(in_tmp), STDIN_FILENO);
      fclose(in_tmp);
    }
    if (env_pairs) {
      for (uz i = 0; env_pairs[i] && env_pairs[i + 1]; i += 2) {
        if (env_pairs[i][0] == '!') unsetenv(env_pairs[i] + 1);
        else setenv(env_pairs[i], env_pairs[i + 1], 1);
      }
    }
    execvp(argv[0], argv);
    _exit(127);
  }
  close(pfd[1]);
  if (in_tmp) fclose(in_tmp);
  SB(sb);
  char buf[4096];
  for (;;) {
    ssize_t n = read(pfd[0], buf, sizeof(buf));
    if (n > 0) { sb_push_text(&sb, buf, (uz)n); continue; }
    if (n < 0 && errno == EINTR) continue;
    break;
  }
  close(pfd[0]);
  int st = 0;
  if (pid > 0) {
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  }
  if (exit_code) {
    *exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 128);
  }
  if (out_len) *out_len = sb.len;
  return sb_take(&sb);
}

static char *run_argv(char *const argv[], cstr in_data, uz in_len, int *exit_code, uz *out_len) {
  return run_argv_env(argv, NULL, in_data, in_len, exit_code, out_len);
}

static int is_valid_env_name(cstr s) {
  if (!s || !*s) return 0;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z') || s[0] == '_')) return 0;
  for (uz i = 1; s[i]; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
      return 0;
  }
  return 1;
}

static i64 mono_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (i64)ts.tv_sec * 1000LL + (i64)(ts.tv_nsec / 1000000L);
}

static Val *run_proc_c(Val *argv_list, Val *opts_map) {
  uz an = LL(argv_list);
  if (an == 0) RERR("proc/run: argv list must not be empty");
  char **argv = (char **)calloc(an + 1, sizeof(char *));
  FOR(i, an) {
    Val *v = LI(argv_list, i);
    if (v->type != T_STR) { free(argv); RERR("proc/run argv: type mismatch (expected str, got %s)", val_type_name(v->type)); }
    argv[i] = SS(v);
  }
  argv[an] = NULL;

  cstr in_data = NULL;
  u8 *in_bytes_owned = NULL;
  uz in_len = 0;
  int has_stdin = 0;
  int inherit_tty = 0;
  cstr cwd = NULL;
  Val *env_map = NULL;
  i64 timeout_ms = 0;
  if (opts_map) {
    int found = 0;
    Val *v = mget(opts_map, "stdin", &found);
    if (found) {
      if (v->type != T_STR) { free(argv); RERR("proc/run opts.stdin: type mismatch (expected str, got %s)", val_type_name(v->type)); }
      in_data = SS(v);
      in_len = SL(v);
      has_stdin = 1;
    }
    v = mget(opts_map, "stdin_bytes", &found);
    if (found) {
      if (has_stdin) { free(argv); RERR("proc/run: cannot specify both stdin and stdin_bytes"); }
      if (v->type != T_LIST) { free(argv); RERR("proc/run opts.stdin_bytes: type mismatch (expected list, got %s)", val_type_name(v->type)); }
      uz bn = LL(v);
      in_bytes_owned = bn ? (u8 *)malloc(bn) : NULL;
      FOR(bi, bn) {
        Val *el = LI(v, bi);
        if (el->type != T_INT) { free(in_bytes_owned); free(argv); RERR("proc/run opts.stdin_bytes: type mismatch (expected int, got %s)", val_type_name(el->type)); }
        if (el->u.i < 0 || el->u.i > 255) { free(in_bytes_owned); free(argv); RERR("proc/run opts.stdin_bytes: byte value out of range (0..255)"); }
        in_bytes_owned[bi] = (u8)el->u.i;
      }
      in_data = (cstr)in_bytes_owned;
      in_len = bn;
      has_stdin = 1;
    }
    v = mget(opts_map, "inherit_tty", &found);
    if (found) {
      if (v->type != T_BOOL) { free(in_bytes_owned); free(argv); RERR("proc/run opts.inherit_tty: type mismatch (expected bool, got %s)", val_type_name(v->type)); }
      inherit_tty = v->u.b ? 1 : 0;
    }
    v = mget(opts_map, "cwd", &found);
    if (found) {
      if (v->type != T_STR) { free(in_bytes_owned); free(argv); RERR("proc/run opts.cwd: type mismatch (expected str, got %s)", val_type_name(v->type)); }
      struct stat st;
      if (stat(SS(v), &st) != 0 || !S_ISDIR(st.st_mode)) {
        free(in_bytes_owned); free(argv);
        RERR("proc/run: invalid cwd '%s'", SS(v));
      }
      cwd = SS(v);
    }
    v = mget(opts_map, "timeout_ms", &found);
    if (found) {
      if (v->type != T_INT) { free(in_bytes_owned); free(argv); RERR("proc/run opts.timeout_ms: type mismatch (expected int, got %s)", val_type_name(v->type)); }
      if (v->u.i <= 0) { free(in_bytes_owned); free(argv); RERR("proc/run: timeout_ms must be > 0"); }
      timeout_ms = v->u.i;
    }
    v = mget(opts_map, "env", &found);
    if (found) {
      if (v->type != T_MAP) { free(in_bytes_owned); free(argv); RERR("proc/run opts.env: type mismatch (expected map, got %s)", val_type_name(v->type)); }
      env_map = mkm();
      FOR(i, ML(v)) {
        if (!is_valid_env_name(MK(v, i))) {
          free(in_bytes_owned); free(argv);
          RERR("proc/run: invalid env var name '%s'", MK(v, i));
        }
        if (MV(v, i)->type == T_NIL) {
          mput(env_map, MK(v, i), V_NIL);
        } else {
          char *vs = v2s(MV(v, i), 0);
          if (g_err) { free(vs); free(in_bytes_owned); free(argv); return V_NIL; }
          mput(env_map, MK(v, i), mks(vs));
          free(vs);
        }
      }
    }
  }

#if defined(__shivm__)
  {
    const char **ep = NULL;
    if (env_map && ML(env_map) > 0) {
      ep = (const char **)calloc(ML(env_map) * 2 + 2, sizeof(char *));
      uz k = 0;
      FOR(i, ML(env_map)) {
        if (MV(env_map, i)->type == T_NIL) {
          char *uk = (char *)malloc(strlen(MK(env_map, i)) + 2);
          uk[0] = '!'; strcpy(uk + 1, MK(env_map, i));
          ep[k++] = uk; ep[k++] = "";
        } else {
          ep[k++] = MK(env_map, i); ep[k++] = MV(env_map, i)->u.str.s;
        }
      }
    }
    char *ob = NULL, *eb = NULL; size_t ol = 0, el = 0; int rc = -1, to = 0;
    int ok = shimu_sv_proc_exec(argv, ep, cwd, has_stdin ? (in_data ? in_data : "") : NULL,
                                in_len, timeout_ms, 0, inherit_tty, &ob, &ol, &eb, &el, &rc, &to);
    if (ep) {
      for (uz i = 0; ep[i]; i += 2) if (ep[i][0] == '!') free((void *)ep[i]);
      free(ep);
    }
    free(in_bytes_owned);
    free(argv);
    if (ok != 0) RERR("proc/run: host process execution unavailable");
    if (to) { free(ob); free(eb); RERR("proc/run: timed out after %lldms", timeout_ms); }
    /* Strip NUL bytes to preserve shimu's NUL-free T_STR invariant (BUG-086) */
    if (ob && ol > 0) {
      size_t w = 0;
      for (size_t i = 0; i < ol; i++) if (ob[i] != '\0') ob[w++] = ob[i];
      ol = w;
    }
    if (eb && el > 0) {
      size_t w = 0;
      for (size_t i = 0; i < el; i++) if (eb[i] != '\0') eb[w++] = eb[i];
      el = w;
    }
    Val *m = mkm();
    mputi(m, "code", rc);
    mput(m, "out", mk_str_n(ob ? ob : "", ol));
    mput(m, "err", mk_str_n(eb ? eb : "", el));
    free(ob); free(eb);
    return m;
  }
#endif

  int out_p[2] = { -1, -1 }, err_p[2] = { -1, -1 };
  if (!inherit_tty) {
    if (pipe(out_p) != 0) { free(in_bytes_owned); free(argv); RERR("proc/run: pipe failed"); }
    if (pipe(err_p) != 0) { close(out_p[0]); close(out_p[1]); free(in_bytes_owned); free(argv); RERR("proc/run: pipe failed"); }
  }

  FILE *in_tmp = NULL;
  if (!inherit_tty || has_stdin) {
    in_tmp = tmpfile();
    if (!in_tmp && in_data && in_len > 0) {
      if (!inherit_tty) { close(out_p[0]); close(out_p[1]); close(err_p[0]); close(err_p[1]); }
      free(in_bytes_owned); free(argv);
      RERR("proc/run: cannot create temp file");
    }
    if (in_tmp && in_data && in_len > 0) {
      fwrite(in_data, 1, in_len, in_tmp);
      fflush(in_tmp);
      rewind(in_tmp);
      (void)lseek(fileno(in_tmp), 0, SEEK_SET);
    }
  }
  free(in_bytes_owned);
  in_bytes_owned = NULL;

  pid_t pid = fork();
  if (pid < 0) {
    if (!inherit_tty) { close(out_p[0]); close(out_p[1]); close(err_p[0]); close(err_p[1]); }
    if (in_tmp) fclose(in_tmp);
    free(argv);
    RERR("proc/run: fork failed");
  }
  if (pid == 0) {
    async_reset_child_signals_c();
    async_close_all_fds_in_fork_c();
    if (!inherit_tty) {
      close(out_p[0]);
      close(err_p[0]);
      dup2(out_p[1], STDOUT_FILENO);
      dup2(err_p[1], STDERR_FILENO);
      close(out_p[1]);
      close(err_p[1]);
    }
    if (in_tmp) {
      dup2(fileno(in_tmp), STDIN_FILENO);
      fclose(in_tmp);
    }
    if (cwd && chdir(cwd) != 0) _exit(126);
    if (env_map) {
      FOR(i, ML(env_map)) {
        if (MV(env_map, i)->type == T_NIL) unsetenv(MK(env_map, i));
        else setenv(MK(env_map, i), MV(env_map, i)->u.str.s, 1);
      }
    }
    execvp(argv[0], argv);
    fprintf(stderr, "proc/run: exec failed for '%s': %s\n", argv[0], strerror(errno));
    _exit(127);
  }

  if (!inherit_tty) {
    close(out_p[1]);
    close(err_p[1]);
  }
  if (in_tmp) fclose(in_tmp);
  free(argv);

  StrBuf sb_out, sb_err;
  sb_init(&sb_out);
  sb_init(&sb_err);

  i64 deadline = timeout_ms > 0 ? (mono_now_ms() + timeout_ms) : 0;
  int timed_out = 0;

  if (!inherit_tty) {
    struct pollfd pfds[2];
    pfds[0].fd = out_p[0]; pfds[0].events = POLLIN;
    pfds[1].fd = err_p[0]; pfds[1].events = POLLIN;
    int open_cnt = 2;
    char buf[4096];
    while (open_cnt > 0) {
      int wait_ms = -1;
      if (timeout_ms > 0) {
        i64 rem = deadline - mono_now_ms();
        if (rem <= 0) { timed_out = 1; break; }
        wait_ms = rem > INT_MAX ? INT_MAX : (int)rem;
      }
      int pr = poll(pfds, 2, wait_ms);
      if (pr < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (pr == 0) {
        timed_out = 1;
        break;
      }
      for (int k = 0; k < 2; k++) {
        if (pfds[k].fd < 0) continue;
        if (pfds[k].revents & (POLLIN | POLLHUP | POLLERR)) {
          ssize_t n = read(pfds[k].fd, buf, sizeof(buf));
          if (n > 0) {
            sb_push_text(k == 0 ? &sb_out : &sb_err, buf, (uz)n);
          } else if (n < 0 && errno == EINTR) {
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
    if (pfds[1].fd >= 0) close(pfds[1].fd);
  }

  int st = 0;
  if (!timed_out && pid > 0) {
    if (timeout_ms > 0) {
      for (;;) {
        pid_t wp = waitpid(pid, &st, WNOHANG);
        if (wp == pid) break;
        if (wp < 0) {
          if (errno == EINTR) continue;
          break;
        }
        if (mono_now_ms() >= deadline) {
          timed_out = 1;
          break;
        }
        struct timespec ts = { 0, 5000000L };
        nanosleep(&ts, NULL);
      }
    } else {
      while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    }
  }

  if (timed_out) {
    if (pid > 0) { kill(pid, SIGKILL); while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {} }
    free(sb_out.data);
    free(sb_err.data);
    RERR("proc/run: timed out after %lldms", timeout_ms);
  }

  int rc = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 128);

  Val *m = mkm();
  mputi(m, "code", rc);
  mput(m, "out", mk_str_n(sb_out.data, sb_out.len));
  mput(m, "err", mk_str_n(sb_err.data, sb_err.len));
  free(sb_out.data);
  free(sb_err.data);
  return m;
}

static void strip_trailing_nl(char *s) {
  uz n = strlen(s);
  while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = '\0';
}

static int validate_math_expr_c(cstr s, uz len) {
  static cstr allowed[] = {
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sqrt",
    "log", "log10", "exp", "abs", "fabs", "floor", "ceil", "pow",
    "int", "min", "max", "pi", "e", "E", NULL
  };
  int has_non_ws = 0, pdepth = 0, pbad = 0;
  FOR(i, len) {
    u8 c = (u8)s[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
    has_non_ws = 1;
    int ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         c == '.' || c == '+' || c == '-' || c == '*' || c == '/' || c == '%' ||
         c == '^' || c == '(' || c == ')' || c == ',';
    if (!ok) {
      rerr("math/eval: disallowed character in expression");
      return 0;
    }
    if (c == '(') pdepth++;
    else if (c == ')' && --pdepth < 0) pbad = 1;
  }
  if (!has_non_ws) {
    rerr("math/eval: empty expression");
    return 0;
  }
  if (pbad || pdepth != 0) {
    rerr("math/eval: unbalanced parentheses");
    return 0;
  }
  uz i = 0;
  while (i < len) {
    u8 c = (u8)s[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
      int prev_num = (i > 0 && ((s[i - 1] >= '0' && s[i - 1] <= '9') || s[i - 1] == '.'));
      uz st = i;
      while (i < len && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
                 (s[i] >= '0' && s[i] <= '9'))) {
        i++;
      }
      uz tlen = i - st;
      int found = 0;
      for (int k = 0; allowed[k]; k++) {
        if (strlen(allowed[k]) == tlen && memcmp(s + st, allowed[k], tlen) == 0) {
          found = 1;
          break;
        }
      }
      if (!found && prev_num && (s[st] == 'e' || s[st] == 'E')) {
        int all_dig = 1;
        for (uz j = st + 1; j < i; j++) {
          if (s[j] < '0' || s[j] > '9') { all_dig = 0; break; }
        }
        if (all_dig) found = 1;
      }
      if (!found) {
        char *bad = xstrdup_n(s + st, tlen);
        rerr("math/eval: disallowed identifier '%s'", bad);
        free(bad);
        return 0;
      }
    } else {
      i++;
    }
  }
  return 1;
}

static int validate_http_url_c(cstr url, uz len, cstr fn) {
  int ok = 0;
  if (len >= 7 &&
    (url[0] == 'h' || url[0] == 'H') && (url[1] == 't' || url[1] == 'T') &&
    (url[2] == 't' || url[2] == 'T') && (url[3] == 'p' || url[3] == 'P')) {
    if (url[4] == ':' && url[5] == '/' && url[6] == '/') ok = 1;
    else if (len >= 8 && (url[4] == 's' || url[4] == 'S') &&
         url[5] == ':' && url[6] == '/' && url[7] == '/') ok = 1;
  }
  if (!ok) {
    rerr("%s: invalid URL (must start with http:// or https://)", fn);
    return 0;
  }
  FOR(i, len) {
    if (url[i] == '\r' || url[i] == '\n') {
      rerr("%s: invalid newline in URL", fn);
      return 0;
    }
  }
  return 1;
}

static int validate_b64_c(cstr s, uz len) {
  uz n = 0;
  int seen_pad = 0;
  FOR(i, len) {
    u8 c = (u8)s[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
    if (c == '=') {
      seen_pad++;
      if (seen_pad > 2) return 0;
      n++;
      continue;
    }
    if (seen_pad) return 0;
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '+' || c == '/')) return 0;
    n++;
  }
  return (n % 4) == 0;
}

static int is_http_token_c(cstr s, uz len) {
  if (len == 0) return 0;
  FOR(i, len) {
    u8 c = (u8)s[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
      c == '!' || c == '#' || c == '$' || c == '%' || c == '&' || c == '\'' ||
      c == '*' || c == '+' || c == '-' || c == '.' || c == '^' || c == '_' ||
      c == '`' || c == '|' || c == '~') continue;
    return 0;
  }
  return 1;
}

static int ascii_ieq_n(cstr a, cstr b, uz n) {
  FOR(i, n) {
    u8 ca = (u8)a[i], cb = (u8)b[i];
    if (ca >= 'A' && ca <= 'Z') ca = (u8)(ca + 32);
    if (cb >= 'A' && cb <= 'Z') cb = (u8)(cb + 32);
    if (ca != cb) return 0;
  }
  return 1;
}

static int is_sensitive_http_hdr_c(cstr k) {
  uz l = strlen(k);
  return (l == 13 && ascii_ieq_n(k, "authorization", 13)) ||
         (l == 6  && ascii_ieq_n(k, "cookie", 6)) ||
         (l == 19 && ascii_ieq_n(k, "proxy-authorization", 19));
}

static void parse_http_origin_c(cstr u, char *sch, uz sch_sz, char *host, uz host_sz, int *port) {
  sch[0] = '\0'; host[0] = '\0'; *port = 0;
  cstr sep = strstr(u, "://");
  if (!sep) return;
  uz sl = (uz)(sep - u);
  if (sl >= sch_sz) sl = sch_sz - 1;
  FOR(i, sl) { char c = u[i]; sch[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
  sch[sl] = '\0';
  int def_p = STREQ(sch, "https") ? 443 : 80;
  *port = def_p;
  cstr a = sep + 3;
  cstr aend = a;
  while (*aend && *aend != '/' && *aend != '?' && *aend != '#') aend++;
  cstr at = (cstr)memchr(a, '@', (uz)(aend - a));
  if (at) a = at + 1;
  cstr hstart = a, hend = aend;
  if (a < aend && *a == '[') {
    cstr rb = (cstr)memchr(a, ']', (uz)(aend - a));
    if (rb) {
      hend = rb + 1;
      if (rb + 1 < aend && rb[1] == ':') {
        i64 pv = 0;
        if (parse_int_exact(rb + 2, (uz)(aend - (rb + 2)), &pv) && pv > 0 && pv <= 65535) *port = (int)pv;
      }
    }
  } else {
    cstr col = (cstr)memchr(a, ':', (uz)(aend - a));
    if (col) {
      hend = col;
      i64 pv = 0;
      if (parse_int_exact(col + 1, (uz)(aend - (col + 1)), &pv) && pv > 0 && pv <= 65535) *port = (int)pv;
    }
  }
  uz hl = (uz)(hend - hstart);
  if (hl >= host_sz) hl = host_sz - 1;
  FOR(i, hl) { char c = hstart[i]; host[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
  host[hl] = '\0';
}

static int same_http_origin_c(cstr u1, cstr u2) {
  char s1[16], s2[16], h1[256], h2[256];
  int p1 = 0, p2 = 0;
  parse_http_origin_c(u1, s1, sizeof(s1), h1, sizeof(h1), &p1);
  parse_http_origin_c(u2, s2, sizeof(s2), h2, sizeof(h2), &p2);
  return s1[0] && STREQ(s1, s2) && h1[0] && STREQ(h1, h2) && p1 == p2;
}

static char *resolve_http_redir_c(cstr cur, cstr raw_loc) {
  while (*raw_loc == ' ' || *raw_loc == '\t') raw_loc++;
  uz ll = strlen(raw_loc);
  while (ll > 0 && (raw_loc[ll - 1] == ' ' || raw_loc[ll - 1] == '\t' || raw_loc[ll - 1] == '\r')) ll--;
  if (ll == 0) return NULL;
  FOR(i, ll) if (raw_loc[i] == '\r' || raw_loc[i] == '\n') return NULL;
  if ((ll >= 7 && ascii_ieq_n(raw_loc, "http://", 7)) ||
    (ll >= 8 && ascii_ieq_n(raw_loc, "https://", 8)))
    return xstrdup_n(raw_loc, ll);
  cstr sep = strstr(cur, "://");
  if (!sep) return NULL;
  uz sch_len = (uz)(sep - cur);
  cstr after = sep + 3;
  cstr auth_end = after;
  while (*auth_end && *auth_end != '/' && *auth_end != '?' && *auth_end != '#') auth_end++;
  if (ll >= 2 && raw_loc[0] == '/' && raw_loc[1] == '/') {
    SB(sb); sb_n(&sb, cur, sch_len); sb_c(&sb, ':'); sb_n(&sb, raw_loc, ll);
    return sb_take(&sb);
  }
  if (raw_loc[0] == '/') {
    SB(sb); sb_n(&sb, cur, (uz)(auth_end - cur)); sb_n(&sb, raw_loc, ll);
    return sb_take(&sb);
  }
  if (raw_loc[0] == '?') {
    cstr p_end = auth_end;
    while (*p_end && *p_end != '?' && *p_end != '#') p_end++;
    SB(sb);
    sb_n(&sb, cur, (uz)(p_end - cur));
    if (p_end == auth_end) sb_c(&sb, '/');
    sb_n(&sb, raw_loc, ll);
    return sb_take(&sb);
  }
  if (raw_loc[0] == '#') {
    cstr h_end = auth_end;
    while (*h_end && *h_end != '#') h_end++;
    SB(sb);
    sb_n(&sb, cur, (uz)(h_end - cur));
    sb_n(&sb, raw_loc, ll);
    return sb_take(&sb);
  }
  for (uz i = 0; i < ll && raw_loc[i] != '/' && raw_loc[i] != '?' && raw_loc[i] != '#'; i++) {
    if (raw_loc[i] == ':') return NULL;
  }
  SB(sb);
  cstr p_end = auth_end;
  while (*p_end && *p_end != '?' && *p_end != '#') p_end++;
  cstr last_sl = NULL;
  for (cstr q = auth_end; q < p_end; q++) if (*q == '/') last_sl = q;
  sb_n(&sb, cur, (uz)(auth_end - cur));
  if (last_sl) sb_n(&sb, auth_end, (uz)(last_sl - auth_end) + 1);
  else sb_c(&sb, '/');
  sb_n(&sb, raw_loc, ll);
  return sb_take(&sb);
}

static int rm_rf(cstr path);

static int mk_priv_tmpdir_c(cstr prefix, char *out, uz outsz) {
  cstr tb = getenv("TMPDIR");
  if (!tb || !*tb) tb = "/tmp";
  char rbuf[PATH_MAX];
  if (!realpath(tb, rbuf)) return -1;
  uz tl = strlen(rbuf);
  while (tl > 1 && rbuf[tl - 1] == '/') tl--;
  if (tl + 1 + strlen(prefix) + 7 >= outsz) return -1;
  if (tl == 1 && rbuf[0] == '/') snprintf(out, outsz, "/%sXXXXXX", prefix);
  else snprintf(out, outsz, "%.*s/%sXXXXXX", (int)tl, rbuf, prefix);
  if (!mkdtemp(out)) return -1;
  (void)chmod(out, 0700);
  return 0;
}

static Val *parse_http_hdrs_text_c(cstr text) {
  Val *hm = mkm();
  if (!text) return hm;
  cstr p = text;
  while (*p) {
    cstr nl = strchr(p, '\n');
    uz len = nl ? (uz)(nl - p) : strlen(p);
    while (len > 0 && p[len - 1] == '\r') len--;
    uz s = 0;
    while (s < len && (p[s] == ' ' || p[s] == '\t')) s++;
    cstr ln = p + s;
    uz llen = len - s;
    if (llen >= 5 && memcmp(ln, "HTTP/", 5) == 0) {
      hm = mkm();
    } else if (llen > 0) {
      cstr col = (cstr)memchr(ln, ':', llen);
      if (col && col > ln) {
        uz kn = (uz)(col - ln);
        char *lk = (char *)malloc(kn + 1);
        if (!lk) abort();
        for (uz i = 0; i < kn; i++) {
          char ch = ln[i];
          lk[i] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
        }
        lk[kn] = '\0';
        cstr vp = col + 1;
        uz vl = (uz)((ln + llen) - vp);
        while (vl > 0 && (*vp == ' ' || *vp == '\t')) { vp++; vl--; }
        while (vl > 0 && (vp[vl - 1] == ' ' || vp[vl - 1] == '\t' || vp[vl - 1] == '\r')) vl--;
        int f = 0;
        Val *prev = mget(hm, lk, &f);
        if (f && prev->type == T_STR) {
          SB(jsb); sb_n(&jsb, SS(prev), SL(prev)); sb_s(&jsb, ", "); sb_n(&jsb, vp, vl);
          mput(hm, lk, sb_to_val(&jsb));
        } else {
          mput(hm, lk, mk_str_n(vp, vl));
        }
        free(lk);
      }
    }
    p = nl ? nl + 1 : p + len;
  }
  return hm;
}

static Val *run_http_req_c(Val *opts, cstr caller) {
  int found = 0;
  Val *v_url = mget(opts, "url", &found);
  if (!found) RERR("%s: missing required 'url' field", caller);
  if (v_url->type != T_STR) RERR("%s url: type mismatch (expected str, got %s)", caller, val_type_name(v_url->type));
  cstr url = SS(v_url);
  if (!validate_http_url_c(url, SL(v_url), caller)) return V_NIL;

  cstr method = "GET";
  Val *v_m = mget(opts, "method", &found);
  if (found) {
    if (v_m->type != T_STR) RERR("%s method: type mismatch (expected str, got %s)", caller, val_type_name(v_m->type));
    method = SS(v_m);
    if (SL(v_m) == 0 || method[0] == '-' || !is_http_token_c(method, SL(v_m)))
      RERR("%s: invalid HTTP method", caller);
  }
  cstr body = NULL;
  uz body_len = 0;
  int has_body = 0;
  Val *v_b = mget(opts, "body", &found);
  if (found) {
    if (v_b->type != T_STR) RERR("%s body: type mismatch (expected str, got %s)", caller, val_type_name(v_b->type));
    body = SS(v_b); body_len = SL(v_b); has_body = 1;
  }
  Val *hdrs = NULL;
  Val *v_h = mget(opts, "headers", &found);
  if (found) {
    if (v_h->type != T_MAP) RERR("%s headers: type mismatch (expected map, got %s)", caller, val_type_name(v_h->type));
    hdrs = mkm();
    FOR(i, ML(v_h)) {
      cstr hk = MK(v_h, i);
      if (strchr(hk, '\r') || strchr(hk, '\n'))
        RERR("%s: invalid newline in header", caller);
      if (!is_http_token_c(hk, strlen(hk)))
        RERR("%s: invalid header name", caller);
      char *vs = v2s(MV(v_h, i), 0);
      if (g_err) { free(vs); return V_NIL; }
      int bad = (strchr(vs, '\r') != NULL || strchr(vs, '\n') != NULL);
      if (bad) { free(vs); RERR("%s: invalid newline in header", caller); }
      mput(hdrs, hk, mks(vs));
      free(vs);
    }
  }
  i64 to_ms = 0;
  Val *v_t = mget(opts, "timeout_ms", &found);
  if (found) {
    if (v_t->type != T_INT) RERR("%s timeout_ms: type mismatch (expected int, got %s)", caller, val_type_name(v_t->type));
    if (v_t->u.i <= 0) RERR("%s: timeout_ms must be > 0", caller);
    to_ms = v_t->u.i;
  }
  int include_hdrs = 0, body_bytes = 0;
  cstr out_file = NULL;
  Val *v_ih = mget(opts, "include_headers", &found);
  if (found) {
    if (v_ih->type != T_BOOL) RERR("%s include_headers: type mismatch (expected bool, got %s)", caller, val_type_name(v_ih->type));
    include_hdrs = v_ih->u.b ? 1 : 0;
  }
  Val *v_bb = mget(opts, "body_bytes", &found);
  if (found) {
    if (v_bb->type != T_BOOL) RERR("%s body_bytes: type mismatch (expected bool, got %s)", caller, val_type_name(v_bb->type));
    body_bytes = v_bb->u.b ? 1 : 0;
  }
  Val *v_of = mget(opts, "out_file", &found);
  if (found) {
    if (v_of->type != T_STR) RERR("%s out_file: type mismatch (expected str, got %s)", caller, val_type_name(v_of->type));
    if (SL(v_of) == 0) RERR("%s: out_file must not be empty", caller);
    if (!require_cap("fs-write")) return V_NIL;
    if (!require_fs_root_c(SS(v_of), 1)) return V_NIL;
    out_file = SS(v_of);
  }
  if (body_bytes && out_file) RERR("%s: body_bytes and out_file are mutually exclusive", caller);
  int want_hdrs = (include_hdrs || body_bytes || out_file != NULL);

  char tdir[PATH_MAX], body_file[PATH_MAX + 16], in_file[PATH_MAX + 16], hdr_file[PATH_MAX + 16];
  if (mk_priv_tmpdir_c("shimu_http_", tdir, sizeof(tdir)) != 0)
    RERR("%s: cannot create temp file", caller);
  snprintf(body_file, sizeof(body_file), "%s/body", tdir);
  snprintf(in_file, sizeof(in_file), "%s/in", tdir);
  snprintf(hdr_file, sizeof(hdr_file), "%s/hdrs", tdir);
  FILE *bf0 = fopen(body_file, "wb");
  if (!bf0) { rm_rf(tdir); RERR("%s: cannot create temp file", caller); }
  fclose(bf0);
  if (want_hdrs) {
    FILE *hf0 = fopen(hdr_file, "wb");
    if (!hf0) { rm_rf(tdir); RERR("%s: cannot create temp file", caller); }
    fclose(hf0);
  }
  if (has_body) {
    FILE *f = fopen(in_file, "wb");
    if (!f) { rm_rf(tdir); RERR("%s: cannot create temp file", caller); }
    if (body_len > 0) fwrite(body, 1, body_len, f);
    fclose(f);
  }

  int rc = 0;
  char *out = NULL;
  char *wget_hdr_raw = NULL;
  i64 status_code = -1;

  if (STREQ(CAP_HTTP, "curl")) {
    char *cur_url = xstrdup(url);
    cstr cur_m = method;
    int cur_hb = has_body, hop = 0, strip_auth = 0;
    for (;;) {
      FILE *tb0 = fopen(body_file, "wb"); if (tb0) fclose(tb0);
      FILE *th0 = fopen(hdr_file, "wb"); if (th0) fclose(th0);
      uz max_args = 30 + (hdrs ? ML(hdrs) * 2 : 0);
      char **argv = (char **)calloc(max_args, sizeof(char *));
      char **allocs = (char **)calloc(max_args, sizeof(char *));
      uz ac = 0, nc = 0;
      argv[ac++] = "curl";
      argv[ac++] = "-sS";
      argv[ac++] = "-g";
      argv[ac++] = "--proto"; argv[ac++] = "=http,https";
      if (STREQ(cur_m, "HEAD")) {
        argv[ac++] = "-I";
        argv[ac++] = "-o"; argv[ac++] = "/dev/null";
      } else {
        if (STREQ(cur_m, "POST")) {
          if (!cur_hb) { argv[ac++] = "--data-binary"; argv[ac++] = ""; }
        } else if (!STREQ(cur_m, "GET") || cur_hb) {
          argv[ac++] = "-X"; argv[ac++] = (char *)cur_m;
        }
        argv[ac++] = "-o"; argv[ac++] = body_file;
      }
      argv[ac++] = "-D"; argv[ac++] = hdr_file;
      argv[ac++] = "-w"; argv[ac++] = "%{http_code}";
      if (to_ms > 0) {
        char *tbuf = (char *)malloc(32);
        snprintf(tbuf, 32, "%lld.%03lld", to_ms / 1000, to_ms % 1000);
        allocs[nc++] = tbuf;
        argv[ac++] = "--max-time"; argv[ac++] = tbuf;
      }
      if (hdrs) {
        FOR(i, ML(hdrs)) {
          if (strip_auth && is_sensitive_http_hdr_c(MK(hdrs, i))) continue;
          SB(hs);
          sb_s(&hs, MK(hdrs, i)); sb_s(&hs, ": "); sb_s(&hs, MV(hdrs, i)->u.str.s);
          allocs[nc++] = sb_take(&hs);
          argv[ac++] = "-H"; argv[ac++] = allocs[nc - 1];
        }
      }
      if (cur_hb && !STREQ(cur_m, "HEAD")) {
        SB(db); sb_c(&db, '@'); sb_s(&db, in_file);
        char *dstr = sb_take(&db);
        allocs[nc++] = dstr;
        argv[ac++] = "--data-binary"; argv[ac++] = dstr;
      }
      argv[ac++] = "--";
      argv[ac++] = cur_url;
      argv[ac] = NULL;
      free(out);
      out = run_argv(argv, NULL, 0, &rc, NULL);
      FOR(i, nc) free(allocs[i]);
      free(allocs); free(argv);
      status_code = -1;
      if (rc == 0 && out) {
        strip_trailing_nl(out);
        parse_int_exact(out, strlen(out), &status_code);
      } else if (out) {
        /* `-w` writes the status also after an error. It is not a part of the message. */
        strip_trailing_nl(out);
        uz ol = strlen(out);
        if (ol >= 3 && strspn(out + ol - 3, "0123456789") == 3 && (ol == 3 || out[ol - 4] == '\n')) out[ol - 3] = '\0';
        strip_trailing_nl(out);
      }
      if (rc == 0 && (status_code == 301 || status_code == 302 || status_code == 303 || status_code == 307 || status_code == 308)) {
        char *loc = NULL;
        FILE *hf = fopen(hdr_file, "rb");
        if (hf) {
          SB(hsb); char hbuf[4096]; uz hn;
          while ((hn = fread(hbuf, 1, sizeof(hbuf), hf)) > 0) sb_push_text(&hsb, hbuf, hn);
          fclose(hf);
          cstr p = hsb.data;
          while (p && *p) {
            cstr nl = strchr(p, '\n');
            uz llen = nl ? (uz)(nl - p) : strlen(p);
            while (llen > 0 && p[llen - 1] == '\r') llen--;
            cstr lp = p;
            while ((uz)(lp - p) < llen && (*lp == ' ' || *lp == '\t')) lp++;
            uz rem = (uz)((p + llen) - lp);
            if (rem >= 5 && memcmp(lp, "HTTP/", 5) == 0) {
              free(loc); loc = NULL;
            } else if (rem >= 9 && ascii_ieq_n(lp, "Location:", 9)) {
              free(loc); loc = xstrdup_n(lp + 9, rem - 9);
            }
            p = nl ? nl + 1 : NULL;
          }
          free(hsb.data);
        }
        if (loc) {
          if (hop >= 10) { free(loc); free(out); out = xstrdup("too many redirects"); rc = 1; break; }
          char *nxt = resolve_http_redir_c(cur_url, loc);
          free(loc);
          if (!nxt) { free(out); out = xstrdup("disallowed redirect scheme"); rc = 1; break; }
          if (!same_http_origin_c(cur_url, nxt)) strip_auth = 1;
          free(cur_url); cur_url = nxt; hop++;
          if (status_code == 303) {
            if (!STREQ(cur_m, "GET") && !STREQ(cur_m, "HEAD")) cur_m = "GET";
            cur_hb = 0;
          } else if ((status_code == 301 || status_code == 302) && STREQ(cur_m, "POST")) {
            cur_m = "GET"; cur_hb = 0;
          }
          continue;
        }
      }
      break;
    }
    free(cur_url);
  } else if (STREQ(CAP_HTTP, "python3")) {
    char *hjson = hdrs ? val_to_json(hdrs) : xstrdup("{}");
    if (!hjson) { rm_rf(tdir); return V_NIL; }
    char tobuf[32]; snprintf(tobuf, sizeof(tobuf), "%lld", to_ms);
    cstr py =
      "import json,sys,urllib.request,urllib.error,urllib.parse\n"
      "url,method,hjson,has_b,inp,outp,to_ms,hdrp=sys.argv[1:]\n"
      "hdrs={str(k):str(v) for k,v in json.loads(hjson).items()}\n"
      "data=None\n"
      "if has_b=='1':\n"
      "  with open(inp,'rb') as f: data=f.read()\n"
      "kw={'timeout':int(to_ms)/1000.0} if int(to_ms)>0 else {}\n"
      "class NR(urllib.request.HTTPRedirectHandler):\n"
      "  def http_error_301(s,r,fp,c,m,h): return fp\n"
      "  http_error_302=http_error_303=http_error_307=http_error_308=http_error_301\n"
      "op=urllib.request.build_opener(NR())\n"
      "def dump_h(hm):\n"
      "  if hdrp:\n"
      "    with open(hdrp,'wb') as hf:\n"
      "      for k,v in hm.items(): hf.write((str(k)+': '+str(v)+'\\n').encode('latin1','replace'))\n"
      "cur_u,cur_m,cur_d,cur_h,hop=url,method,data,dict(hdrs),0\n"
      "while True:\n"
      "  req=urllib.request.Request(cur_u,data=cur_d,headers=cur_h,method=cur_m)\n"
      "  try:\n"
      "    resp=op.open(req,**kw)\n"
      "    st,rh,rb=resp.status,resp.headers,resp.read()\n"
      "    resp.close()\n"
      "  except urllib.error.HTTPError as e:\n"
      "    st,rh,rb=e.code,e.headers,e.read()\n"
      "    e.close()\n"
      "  loc=rh.get('Location') if rh is not None else None\n"
      "  if loc and st in (301,302,303,307,308):\n"
      "    if hop>=10: raise urllib.error.URLError('too many redirects')\n"
      "    loc=loc.strip()\n"
      "    if '\\r' in loc or '\\n' in loc: raise urllib.error.URLError('disallowed redirect scheme')\n"
      "    nxt=urllib.parse.urljoin(cur_u,loc)\n"
      "    if not nxt.lower().startswith(('http://','https://')): raise urllib.error.URLError('disallowed redirect scheme')\n"
      "    p1,p2=urllib.parse.urlsplit(cur_u),urllib.parse.urlsplit(nxt)\n"
      "    o1=(p1.scheme.lower(),(p1.hostname or '').lower(),p1.port or (443 if p1.scheme.lower()=='https' else 80))\n"
      "    o2=(p2.scheme.lower(),(p2.hostname or '').lower(),p2.port or (443 if p2.scheme.lower()=='https' else 80))\n"
      "    if o1!=o2:\n"
      "      cur_h={k:v for k,v in cur_h.items() if k.lower() not in ('authorization','cookie','proxy-authorization')}\n"
      "    cur_u=nxt; hop+=1\n"
      "    if st==303:\n"
      "      if cur_m not in ('GET','HEAD'): cur_m='GET'\n"
      "      cur_d=None\n"
      "      cur_h={k:v for k,v in cur_h.items() if k.lower()!='content-length'}\n"
      "    elif st in (301,302) and cur_m=='POST':\n"
      "      cur_m='GET'; cur_d=None\n"
      "      cur_h={k:v for k,v in cur_h.items() if k.lower()!='content-length'}\n"
      "    continue\n"
      "  if rh is not None: dump_h(rh)\n"
      "  with open(outp,'wb') as f: f.write(b'' if cur_m=='HEAD' else rb)\n"
      "  print(st)\n"
      "  break\n";
    char *argv[] = {
      "python3", "-I", "-W", "ignore", "-c", (char *)py, (char *)url, (char *)method,
      hjson, has_body ? "1" : "0", in_file, body_file, tobuf, want_hdrs ? hdr_file : "", NULL
    };
    out = run_argv(argv, NULL, 0, &rc, NULL);
    free(hjson);
    if (rc == 0) {
      strip_trailing_nl(out);
      parse_int_exact(out, strlen(out), &status_code);
    }
  } else {
    char *cur_url = xstrdup(url);
    cstr cur_m = method;
    int cur_hb = has_body, hop = 0, strip_auth = 0;
    for (;;) {
      uz max_args = 18 + (hdrs ? ML(hdrs) : 0);
      char **argv = (char **)calloc(max_args, sizeof(char *));
      char **allocs = (char **)calloc(max_args, sizeof(char *));
      uz ac = 0, nc = 0;
      argv[ac++] = "wget"; argv[ac++] = "-q"; argv[ac++] = "-S";
      argv[ac++] = "--tries=1"; argv[ac++] = "--max-redirect=0";
      argv[ac++] = "-O"; argv[ac++] = body_file;
      SB(mf); sb_s(&mf, "--method="); sb_s(&mf, cur_m);
      allocs[nc++] = sb_take(&mf); argv[ac++] = allocs[nc - 1];
      if (to_ms > 0) {
        char *tbuf = (char *)malloc(32);
        snprintf(tbuf, 32, "--timeout=%lld.%03lld", to_ms / 1000, to_ms % 1000);
        allocs[nc++] = tbuf; argv[ac++] = tbuf;
      }
      if (hdrs) {
        FOR(i, ML(hdrs)) {
          if (strip_auth && is_sensitive_http_hdr_c(MK(hdrs, i))) continue;
          SB(hs); sb_s(&hs, "--header="); sb_s(&hs, MK(hdrs, i)); sb_s(&hs, ": "); sb_s(&hs, MV(hdrs, i)->u.str.s);
          allocs[nc++] = sb_take(&hs); argv[ac++] = allocs[nc - 1];
        }
      }
      if (cur_hb) {
        SB(bf); sb_s(&bf, "--body-file="); sb_s(&bf, in_file);
        allocs[nc++] = sb_take(&bf); argv[ac++] = allocs[nc - 1];
      }
      argv[ac++] = "--content-on-error"; argv[ac++] = "--"; argv[ac++] = cur_url;
      argv[ac] = NULL;
      free(out);
      out = run_argv(argv, NULL, 0, &rc, NULL);
      FOR(i, nc) free(allocs[i]);
      free(allocs); free(argv);
      status_code = -1;
      char *loc = NULL;
      cstr ln = out;
      while (ln && *ln) {
        cstr nl = strchr(ln, '\n');
        uz llen = nl ? (uz)(nl - ln) : strlen(ln);
        while (llen > 0 && ln[llen - 1] == '\r') llen--;
        cstr lp = ln;
        while ((uz)(lp - ln) < llen && (*lp == ' ' || *lp == '\t')) lp++;
        uz rem = (uz)((ln + llen) - lp);
        if (rem >= 5 && memcmp(lp, "HTTP/", 5) == 0) {
          cstr sp = (cstr)memchr(lp, ' ', rem);
          if (sp && (uz)((ln + llen) - sp) >= 4 && sp[1] >= '1' && sp[1] <= '9' && sp[2] >= '0' && sp[2] <= '9' && sp[3] >= '0' && sp[3] <= '9') {
            parse_int_exact(sp + 1, 3, &status_code);
            free(loc); loc = NULL;
          }
        } else if (rem >= 9 && ascii_ieq_n(lp, "Location:", 9)) {
          free(loc);
          loc = xstrdup_n(lp + 9, rem - 9);
        }
        ln = nl ? nl + 1 : NULL;
      }
      if (loc && (status_code == 301 || status_code == 302 || status_code == 303 || status_code == 307 || status_code == 308)) {
        if (hop >= 10) { free(loc); free(out); out = xstrdup("too many redirects"); rc = 1; break; }
        char *nxt = resolve_http_redir_c(cur_url, loc);
        free(loc);
        if (!nxt) { free(out); out = xstrdup("disallowed redirect scheme"); rc = 1; break; }
        if (!same_http_origin_c(cur_url, nxt)) strip_auth = 1;
        free(cur_url); cur_url = nxt; hop++;
        if (status_code == 303) {
          if (!STREQ(cur_m, "GET") && !STREQ(cur_m, "HEAD")) cur_m = "GET";
          cur_hb = 0;
        } else if ((status_code == 301 || status_code == 302) && STREQ(cur_m, "POST")) {
          cur_m = "GET"; cur_hb = 0;
        }
        continue;
      }
      free(loc);
      if (rc == 8 && status_code >= 300) rc = 0;
      if (want_hdrs && rc == 0 && out) wget_hdr_raw = xstrdup(out);
      break;
    }
    free(cur_url);
  }

  if (rc != 0 || status_code < 0) {
    free(wget_hdr_raw);
    rm_rf(tdir);
    strip_trailing_nl(out);
    Val *e = rerr("%s: %s", caller, (out && *out) ? out : "request failed");
    free(out);
    return e;
  }
  free(out);

  Val *resp_hdrs = NULL;
  if (want_hdrs) {
    if (wget_hdr_raw) {
      resp_hdrs = parse_http_hdrs_text_c(wget_hdr_raw);
      free(wget_hdr_raw);
    } else {
      FILE *hf = fopen(hdr_file, "rb");
      SB(hsb);
      if (hf) {
        char hbuf[4096]; uz hn;
        while ((hn = fread(hbuf, 1, sizeof(hbuf), hf)) > 0) sb_push_text(&hsb, hbuf, hn);
        fclose(hf);
      }
      resp_hdrs = parse_http_hdrs_text_c(hsb.data);
      free(hsb.data);
    }
  } else {
    free(wget_hdr_raw);
  }

  if (out_file) {
    FILE *bf = fopen(body_file, "rb");
    if (!bf) { rm_rf(tdir); RERR("%s: cannot read response body", caller); }
    FILE *of = fopen(out_file, "wb");
    if (!of) { fclose(bf); rm_rf(tdir); RERR("%s: cannot write '%s'", caller, out_file); }
    u8 bbuf[8192]; uz bn; i64 total_b = 0; int ok = 1;
    while ((bn = fread(bbuf, 1, sizeof(bbuf), bf)) > 0) {
      if (fwrite(bbuf, 1, bn, of) != bn) { ok = 0; break; }
      total_b += (i64)bn;
    }
    if (ferror(bf)) ok = 0;
    if (fclose(of) != 0) ok = 0;
    fclose(bf);
    rm_rf(tdir);
    if (!ok) RERR("%s: cannot write '%s'", caller, out_file);
    Val *res = mkm();
    mputi(res, "status", status_code);
    mput(res, "headers", resp_hdrs);
    mputs(res, "body", "");
    mputi(res, "bytes", total_b);
    return res;
  }

  if (body_bytes) {
    FILE *bf = fopen(body_file, "rb");
    Val *bl = mkl();
    if (bf) {
      u8 bbuf[4096]; uz bn, total_b = 0;
      while ((bn = fread(bbuf, 1, sizeof(bbuf), bf)) > 0) {
        if (total_b + bn > 16777216u) {
          fclose(bf); rm_rf(tdir);
          RERR("%s: binary response exceeds 16 MiB limit", caller);
        }
        FOR(i, bn) lpush(bl, mki((i64)bbuf[i]));
        total_b += bn;
      }
      fclose(bf);
    }
    rm_rf(tdir);
    Val *res = mkm();
    mputi(res, "status", status_code);
    mput(res, "headers", resp_hdrs);
    mput(res, "body", bl);
    return res;
  }

  FILE *bf = fopen(body_file, "rb");
  SB(rbody);
  if (bf) {
    char bbuf[4096]; uz bn;
    while ((bn = fread(bbuf, 1, sizeof(bbuf), bf)) > 0) sb_push_text(&rbody, bbuf, bn);
    fclose(bf);
  }
  rm_rf(tdir);

  Val *res = mkm();
  mputi(res, "status", status_code);
  if (resp_hdrs) mput(res, "headers", resp_hdrs);
  mput(res, "body", mk_str_n(rbody.data, rbody.len));
  free(rbody.data);
  return res;
}

/* ---- Filesystem Helpers -------------------------------------------------- */
static int mkdir_p(cstr path) {
  if (!path || !*path) return -1;
  char *tmp = xstrdup(path);
  uz len = strlen(tmp);
  while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
  struct stat st;
  for (char *p = tmp + 1; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      if (mkdir(tmp, 0777) != 0 && !(errno == EEXIST && stat(tmp, &st) == 0 && S_ISDIR(st.st_mode))) {
        free(tmp); return -1;
      }
      *p = '/';
    }
  }
  int rc = (mkdir(tmp, 0777) == 0 || (errno == EEXIST && stat(tmp, &st) == 0 && S_ISDIR(st.st_mode))) ? 0 : -1;
  free(tmp);
  return rc;
}

/* `/`, `.`, `..`, a path that ends in `/.` or `/..`, and each other name of `/`.
   A removal of one of these deletes files that the caller did not name. */
static int is_root_or_dot_c(cstr path) {
  uz n = strlen(path);
  if (n == 0) return 0;
  while (n > 0 && path[n - 1] == '/') n--;
  if (n == 0) return 1;
  uz b = n;
  while (b > 0 && path[b - 1] != '/') b--;
  if ((n - b == 1 && path[b] == '.') || (n - b == 2 && path[b] == '.' && path[b + 1] == '.')) return 1;
  struct stat st, rst;
  return lstat(path, &st) == 0 && stat("/", &rst) == 0 && st.st_dev == rst.st_dev && st.st_ino == rst.st_ino;
}

/* `link/` is the directory behind the link, but `rmdir` cannot remove it by that name */
static int is_link_with_slash_c(cstr path) {
  uz n = strlen(path);
  if (n < 2 || path[n - 1] != '/') return 0;
  while (n > 1 && path[n - 1] == '/') n--;
  char *bare = xstrdup_n(path, n);
  struct stat st;
  int is_link = lstat(bare, &st) == 0 && S_ISLNK(st.st_mode);
  free(bare);
  return is_link;
}

static int rm_tree_c(cstr path, int private_copy) {
  struct stat st;
  if (lstat(path, &st) != 0) return (errno == ENOENT || errno == ENOTDIR) ? 0 : -1;
  if (S_ISDIR(st.st_mode)) {
    /* A staged copy may already have inherited a read-only directory mode. */
    if (private_copy && chmod(path, 0700) != 0) return -1;
    DIR *d = opendir(path);
    if (!d) {
      if (errno == ENOENT) return 0;
      if (rmdir(path) == 0 || errno == ENOENT) return 0;
      return -1;
    }
    struct dirent *de;
    int fail = 0;
    while ((de = readdir(d)) != NULL) {
      if (STREQ(de->d_name, ".") || STREQ(de->d_name, "..")) continue;
      SB(sub);
      sb_s(&sub, path); sb_c(&sub, '/'); sb_s(&sub, de->d_name);
      int rc = rm_tree_c(sub.data, private_copy);
      free(sub.data);
      if (rc != 0) fail = 1;
    }
    closedir(d);
    if (fail) return -1;
    return (rmdir(path) == 0 || errno == ENOENT) ? 0 : -1;
  }
  return (unlink(path) == 0 || errno == ENOENT) ? 0 : -1;
}

static int rm_rf(cstr path) { return rm_tree_c(path, 0); }

static int copy_path_c(cstr src, cstr dst) {
  struct stat st;
  if (lstat(src, &st) != 0) return -1;
  if (S_ISDIR(st.st_mode)) {
    if (mkdir(dst, 0700) != 0) return -1;
    DIR *d = opendir(src);
    if (!d) return -1;
    for (;;) {
      errno = 0;
      struct dirent *de = readdir(d);
      if (!de) {
        int saved = errno;
        closedir(d);
        if (saved != 0) { errno = saved; return -1; }
        return chmod(dst, st.st_mode & 0777);
      }
      if (STREQ(de->d_name, ".") || STREQ(de->d_name, "..")) continue;
      StrBuf s2, d2; sb_init(&s2); sb_init(&d2);
      sb_s(&s2, src); sb_c(&s2, '/'); sb_s(&s2, de->d_name);
      sb_s(&d2, dst); sb_c(&d2, '/'); sb_s(&d2, de->d_name);
      int rc = copy_path_c(s2.data, d2.data);
      free(s2.data); free(d2.data);
      if (rc != 0) { closedir(d); return -1; }
    }
  }
  if (S_ISLNK(st.st_mode)) {
    char linkbuf[PATH_MAX + 1];
    ssize_t n = readlink(src, linkbuf, sizeof(linkbuf) - 1);
    if (n < 0) return -1;
    if ((uz)n == sizeof(linkbuf) - 1) { errno = ENAMETOOLONG; return -1; }
    linkbuf[n] = '\0';
    return symlink(linkbuf, dst);
  }
  if (!S_ISREG(st.st_mode)) { errno = EINVAL; return -1; }
  FILE *in = fopen(src, "rb");
  if (!in) return -1;
  FILE *out = fopen(dst, "wb");
  if (!out) { fclose(in); return -1; }
  char buf[8192];
  uz n;
  int err = 0;
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
    if (fwrite(buf, 1, n, out) != n) { err = 1; break; }
  }
  if (ferror(in)) err = 1;
  fclose(in);
  if (fclose(out) != 0) err = 1;
  return err ? -1 : chmod(dst, st.st_mode & 0777);
}

static int mv_cross_device_c(cstr src, cstr target, uz len) {
  /* Keep the previous target intact until a full copy can be renamed into place. */
  while (len > 1 && target[len - 1] == '/') len--;
  while (len > 0 && target[len - 1] != '/') len--;
  SB(stage);
  sb_n(&stage, target, len);
  sb_s(&stage, ".shimu_mv.XXXXXX");
  if (!mkdtemp(stage.data)) { free(stage.data); return -1; }

  SB(entry);
  sb_s(&entry, stage.data);
  sb_s(&entry, "/entry");
  int rc = copy_path_c(src, entry.data);
  if (rc == 0) rc = rename(entry.data, target);
  int saved = errno;
  rm_tree_c(stage.data, 1);
  free(entry.data);
  free(stage.data);
  if (rc != 0) { errno = saved; return -1; }
  return rm_rf(src);
}

static int mv_path_c(cstr src, cstr dst) {
  SB(target);
  struct stat dst_st;
  if (stat(dst, &dst_st) == 0 && S_ISDIR(dst_st.st_mode)) {
    /* POSIX mv behavior: moving into an existing directory places basename inside it */
    uz slen = strlen(src);
    while (slen > 1 && src[slen - 1] == '/') slen--;
    cstr base = src;
    for (uz i = slen; i > 0; i--) {
      if (src[i - 1] == '/') { base = src + i; break; }
    }
    uz blen = (uz)((src + slen) - base);
    uz dlen = strlen(dst);
    while (dlen > 1 && dst[dlen - 1] == '/') dlen--;
    sb_n(&target, dst, dlen);
    if (!(dlen == 1 && dst[0] == '/')) sb_c(&target, '/');
    sb_n(&target, base, blen);
  } else {
    sb_s(&target, dst);
  }
  struct stat src_lst, src_st, tgt_lst;
  if (lstat(src, &src_lst) == 0 && S_ISLNK(src_lst.st_mode) && stat(src, &src_st) == 0 &&
      lstat(target.data, &tgt_lst) == 0 && src_st.st_dev == tgt_lst.st_dev && src_st.st_ino == tgt_lst.st_ino) {
    /* `rename` puts a link in the place of its own target, and the data is lost */
    free(target.data);
    errno = EINVAL;
    return -1;
  }
  if (rename(src, target.data) == 0) {
    free(target.data);
    return 0;
  }
  if (errno == EXDEV) {
    int rc = mv_cross_device_c(src, target.data, target.len);
    free(target.data);
    return rc;
  }
  int saved = errno;
  free(target.data);
  errno = saved;
  return -1;
}

/* ---- Self-Compilation (C -> C!) ------------------------------------------ */
static Val *do_self_compile(cstr out_path) {
  if (!require_cap("c-compiler")) return V_NIL;
  if (!require_cap("fs-write")) return V_NIL;
  if (!require_fs_root_c(out_path, 1)) return V_NIL;
#if defined(__shivm__) && !defined(SHIMU_HAS_EMBEDDED_SRC)
  {
    cstr self_sh = getenv("_SHIMU_SELF");
    if (!self_sh || !*self_sh)
      RERR("self/compile: embedded C source not present (set _SHIMU_SELF to shimu.cmd)");
    char final_out[PATH_MAX + 8];
    uz olen = strlen(out_path);
    if (STREQ(CAP_OS, "windows") &&
      !(olen >= 4 && (STREQ(out_path + olen - 4, ".exe") || STREQ(out_path + olen - 4, ".EXE")))) {
      snprintf(final_out, sizeof(final_out), "%s.exe", out_path);
    } else {
      snprintf(final_out, sizeof(final_out), "%s", out_path);
    }
    char *cargv[] = { "/bin/sh", (char *)self_sh, "--compile", final_out, NULL };
    int crc = 0;
    char *clog = run_argv(cargv, NULL, 0, &crc, NULL);
    if (crc != 0) {
      Val *e = rerr("self/compile failed (%s): %s", CAP_CC, clog ? clog : "");
      free(clog);
      return e;
    }
    free(clog);
    char run_out[PATH_MAX + 12];
    if (strchr(final_out, '/')) snprintf(run_out, sizeof(run_out), "%s", final_out);
    else snprintf(run_out, sizeof(run_out), "./%s", final_out);
    char *vargv[] = { run_out, "-p", "(sys/runtime)", NULL };
    int vrc = 0;
    char *vout = run_argv(vargv, NULL, 0, &vrc, NULL);
    strip_trailing_nl(vout);
    int verified = (vrc == 0 && strcmp(vout, "\"c\"") == 0);
    free(vout);
    Val *m = mkm();
    mput(m, "ok", V_TRUE);
    mputs(m, "path", final_out);
    mputs(m, "compiler", CAP_CC);
    mputs(m, "runtime", "c");
    mput(m, "verified", mk_bool(verified));
    return m;
  }
#elif !defined(SHIMU_HAS_EMBEDDED_SRC)
  (void)out_path;
  RERR("self/compile: embedded C source not present in this build");
#else
  char final_out[PATH_MAX + 8];
  uz olen = strlen(out_path);
  if (STREQ(CAP_OS, "windows") &&
    !(olen >= 4 && (STREQ(out_path + olen - 4, ".exe") || STREQ(out_path + olen - 4, ".EXE")))) {
    snprintf(final_out, sizeof(final_out), "%s.exe", out_path);
  } else {
    snprintf(final_out, sizeof(final_out), "%s", out_path);
  }

  char dir[PATH_MAX + 32], src[PATH_MAX + 64], hdr[PATH_MAX + 64], incflag[PATH_MAX + 64];
  if (mk_priv_tmpdir_c("shimu_cbuild_", dir, sizeof(dir)) != 0)
    RERR("self/compile: cannot create temp dir");

  cstr slash = strrchr(final_out, '/');
  if (slash && slash > final_out) {
    char *parent = xstrdup_n(final_out, (uz)(slash - final_out));
    mkdir_p(parent);
    free(parent);
  }

  snprintf(src, sizeof(src), "%s/shimu.c", dir);
  snprintf(hdr, sizeof(hdr), "%s/shimu_embedded_src.h", dir);
  snprintf(incflag, sizeof(incflag), "-I%s", dir);

  uz srclen = sizeof(SHIMU_SELF_C) - 1;
  FILE *f = fopen(src, "wb");
  if (!f) { rm_rf(dir); RERR("self/compile: cannot write C source"); }
  fwrite(SHIMU_SELF_C, 1, srclen, f);
  fclose(f);

  FILE *hf = fopen(hdr, "wb");
  if (!hf) { rm_rf(dir); RERR("self/compile: cannot write embedded header"); }
  fprintf(hf, "static const unsigned char SHIMU_SELF_C[] = {\n");
  FOR(i, srclen) {
    fprintf(hf, "%u,", (unsigned)SHIMU_SELF_C[i]);
    if ((i + 1) % 20 == 0) fputc('\n', hf);
  }
  fprintf(hf, "0\n};\n");
  fclose(hf);

  char *argv[16];
  int ai = 0;
  argv[ai++] = (char *)CAP_CC;
  if (CAP_CC_IS_ZIG) argv[ai++] = "cc";
  argv[ai++] = "-O2";
  argv[ai++] = "-std=c99";
  argv[ai++] = "-D_XOPEN_SOURCE=700";
  argv[ai++] = "-D_POSIX_C_SOURCE=200809L";
  argv[ai++] = "-D_DEFAULT_SOURCE";
  argv[ai++] = "-DSHIMU_HAS_EMBEDDED_SRC";
  argv[ai++] = incflag;
  argv[ai++] = "-o";
  argv[ai++] = final_out;
  argv[ai++] = src;
  argv[ai++] = NULL;
  const char *cc_env[3];
  cc_env[0] = "TMPDIR"; cc_env[1] = dir; cc_env[2] = NULL;
  int rc = 0;
  char *log = run_argv_env(argv, cc_env, NULL, 0, &rc, NULL);
  rm_rf(dir);
  if (rc != 0) {
    Val *e = rerr("self/compile failed (%s): %s", CAP_CC, log);
    free(log);
    return e;
  }
  free(log);

  char idpath[PATH_MAX + 64], idtmp[PATH_MAX + 96];
  snprintf(idpath, sizeof(idpath), "%s.id", final_out);
  snprintf(idtmp, sizeof(idtmp), "%s.id.tmp.%ld", final_out, (long)getpid());
  if (!g_fs_root || require_fs_root_c(idpath, 0)) {
    int idfd = open(idtmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
    if (idfd >= 0) {
      FILE *idf = fdopen(idfd, "wb");
      if (idf) {
        fprintf(idf, "%s\n", SHIMU_BUILD_ID);
        if (fclose(idf) == 0) {
          if (rename(idtmp, idpath) != 0) unlink(idtmp);
        } else {
          unlink(idtmp);
        }
      } else {
        close(idfd); unlink(idtmp);
      }
    }
  } else {
    g_err = 0; g_err_msg[0] = '\0'; g_err_trace_len = 0;
  }

  char run_out[PATH_MAX + 12];
  if (strchr(final_out, '/')) snprintf(run_out, sizeof(run_out), "%s", final_out);
  else snprintf(run_out, sizeof(run_out), "./%s", final_out);
  char *vargv[] = { run_out, "-p", "(sys/runtime)", NULL };
  int vrc = 0;
  char *vout = run_argv(vargv, NULL, 0, &vrc, NULL);
  strip_trailing_nl(vout);
  int verified = (vrc == 0 && strcmp(vout, "\"c\"") == 0);
  free(vout);

  Val *m = mkm();
  mput(m, "ok", V_TRUE);
  mputs(m, "path", final_out);
  mputs(m, "compiler", CAP_CC);
  mputs(m, "runtime", "c");
  mput(m, "verified", mk_bool(verified));
  return m;
#endif
}

static int dir_on_path(cstr dir) {
  cstr path = getenv("PATH");
  if (!path || !*path || !dir || !*dir) return 0;
  uz dlen = strlen(dir);
  while (dlen > 1 && dir[dlen - 1] == '/') dlen--;
  cstr p = path;
  while (*p) {
    cstr colon = strchr(p, ':');
    uz len = colon ? (uz)(colon - p) : strlen(p);
    while (len > 1 && p[len - 1] == '/') len--;
    if (len == dlen && memcmp(p, dir, dlen) == 0) return 1;
    if (!colon) break;
    p = colon + 1;
  }
  return 0;
}

static void default_install_dir(char *buf, uz sz) {
  cstr envd = getenv("SHIMU_INSTALL_DIR");
  if (envd && *envd) { snprintf(buf, sz, "%s", envd); return; }
  if (geteuid() == 0 && access("/usr/local/bin", W_OK) == 0) {
    snprintf(buf, sz, "/usr/local/bin");
    return;
  }
  cstr home = getenv("HOME");
  if (home && *home) {
    char cand[PATH_MAX];
    snprintf(cand, sizeof(cand), "%s/.local/bin", home);
    if (dir_on_path(cand)) { snprintf(buf, sz, "%s", cand); return; }
    snprintf(cand, sizeof(cand), "%s/bin", home);
    if (dir_on_path(cand)) { snprintf(buf, sz, "%s", cand); return; }
    snprintf(buf, sz, "%s/.local/bin", home);
    return;
  }
  snprintf(buf, sz, "/usr/local/bin");
}

static Val *do_cli_install_c(cstr target_dir) {
  if (!require_cap("fs-write")) return V_NIL;
  char dir[PATH_MAX];
  if (target_dir && *target_dir) snprintf(dir, sizeof(dir), "%s", target_dir);
  else default_install_dir(dir, sizeof(dir));
  if (!require_fs_root_c(dir, 1)) return V_NIL;
  uz dlen = strlen(dir);
  while (dlen > 1 && dir[dlen - 1] == '/') dir[--dlen] = '\0';
  if (mkdir_p(dir) != 0) RERR("install: cannot create directory '%s'", dir);
  char dest[PATH_MAX + 32];
  snprintf(dest, sizeof(dest), "%s/shimu-native", dir);
  Val *res = do_self_compile(dest);
  CHK_ERR();
  int found = 0;
  Val *p = mget(res, "path", &found);
  Val *m = mkm();
  mput(m, "ok", V_TRUE);
  mput(m, "script", V_NIL);
  mput(m, "native", found ? p : mks(dest));
  mput(m, "compiler", CAP_CC ? mks(CAP_CC) : V_NIL);
  mput(m, "on_path", mk_bool(dir_on_path(dir)));
  return m;
}
