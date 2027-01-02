/* @doc-c-module C99 Sets, Graphs, Stats & Native Regex | Set algebra, Kahn topological sort, combinatorics/stats, JSON Merge Patch, atomic/symlink FS ops, and zero-fork POSIX ERE regex. */
/* ---- Batch 4 Builtins: env/all, Atomic/Link FS, Sets, Graph Topo-Sort, Math Stats/GCD/LCM, JSON Merge Patch, String Polish, Native POSIX Regex ---- */

static Val *json_merge_patch_d(Val *target, Val *patch, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) RERR("json/merge-patch: maximum nesting depth exceeded (limit: 512)");
  if (patch->type != T_MAP) return patch;
  Val *res = mkm();
  if (target->type == T_MAP) {
    FOR(i, ML(target))
      mput(res, MK(target, i), MV(target, i));
  }
  FOR(i, ML(patch)) {
    cstr pk = MK(patch, i);
    Val *pv = MV(patch, i);
    if (pv->type == T_NIL) {
      Val *del = mkm();
      FOR(j, ML(res))
        if (strcmp(MK(res, j), pk) != 0)
          mput(del, MK(res, j), MV(res, j));
      res = del;
    } else {
      int f = 0;
      Val *old = mget(res, pk, &f);
      if (!f) old = mkm();
      Val *sub = json_merge_patch_d(old, pv, depth + 1);
      CHK_ERR();
      mput(res, pk, sub);
    }
  }
  return res;
}

static Val *json_merge_patch_c(Val *target, Val *patch) {
  return json_merge_patch_d(target, patch, 0);
}

static u64 gcd_u64_c(u64 a, u64 b) {
  while (b != 0) { u64 t = a % b; a = b; b = t; }
  return a;
}

static int cmp_ll_c(const void *pa, const void *pb) {
  i64 a = *(const i64 *)pa, b = *(const i64 *)pb;
  return (a < b) ? -1 : (a > b) ? 1 : 0;
}

static unsigned long g_atomic_seq = 0;

/* Finds the first match at `off` or after it. The result is 1 if there is one, and `pm` is relative to `off`.
 * With `REG_STARTEND` the library sees the character before `off`, which `\b` and `\<` need. It also does not measure the text again for each match. */
static int regex_next_c(const regex_t *re, cstr s, uz len, uz off, int eflags, regmatch_t *pm) {
#ifdef REG_STARTEND
  if (len <= INT_MAX) {
    pm->rm_so = (regoff_t)off;
    pm->rm_eo = (regoff_t)len;
    if (regexec(re, s, 1, pm, eflags | REG_STARTEND) != 0) return 0;
    pm->rm_so -= (regoff_t)off;
    pm->rm_eo -= (regoff_t)off;
    return 1;
  }
#endif
  (void)len;
  return regexec(re, s + off, 1, pm, eflags) == 0;
}

static Val *call_builtin_batch4(cstr name, Val **args, uz argc, Env *env) {

  /* Environment */
  FN("env/all") {
    if (!check_argc(name, argc, 0, 0) || !require_cap("env")) return V_NIL;
#if defined(__shivm__)
    shimu_sv_sync_env_all();
#endif
    Val *m = mkm();
    if (environ) {
      for (char **ep = environ; *ep; ep++) {
        cstr eq = strchr(*ep, '=');
        if (!eq || eq == *ep) continue;
        char *k = xstrdup_n(*ep, (uz)(eq - *ep));
        mput(m, k, mks(eq + 1));
        free(k);
      }
    }
    return m;
  }

  /* Atomic & Link Filesystem */
  if (IS("fs/write-atomic") || IS("fs/write-bytes-atomic")) {
    int is_bytes = IS("fs/write-bytes-atomic");
    if (!check_argc(name, argc, 2, 3) || !require_cap("fs-write") || !require_cap("fs-rich") ||
        !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], is_bytes ? T_LIST : T_STR)) return V_NIL;
    cstr p = A0S;
    if (!require_fs_root_c(p, 0) || !require_fs_root_c(p, 1)) return V_NIL;
    int has_explicit_mode = 0;
    mode_t target_mode = 0;
    if (argc == 3 && args[2]->type != T_NIL) {
      if (args[2]->type == T_INT) {
        if (args[2]->u.i < 0 || args[2]->u.i > 4095) RERR("%s: mode out of range (0..4095)", name);
        target_mode = (mode_t)args[2]->u.i;
        has_explicit_mode = 1;
      } else if (args[2]->type == T_STR) {
        cstr ms = SS(args[2]); uz ml = SL(args[2]);
        if (ml == 0 || ml > 5) RERR("%s: invalid octal mode '%s'", name, ms);
        i64 mv = 0;
        FOR(mi, ml) {
          if (ms[mi] < '0' || ms[mi] > '7') RERR("%s: invalid octal mode '%s'", name, ms);
          mv = mv * 8 + (ms[mi] - '0');
          if (mv > 4095) RERR("%s: mode out of range (0..4095)", name);
        }
        target_mode = (mode_t)mv;
        has_explicit_mode = 1;
      } else {
        RERR("%s: expected int or octal str mode", name);
      }
    }
    const u8 *wdata = NULL;
    u8 *owned_bytes = NULL;
    uz wlen = 0;
    if (is_bytes) {
      owned_bytes = val_list_to_bytes_c(name, args[1], &wlen);
      if (!owned_bytes) return V_NIL;
      wdata = owned_bytes;
    } else {
      wdata = (const u8 *)A1S;
      wlen = A1SL;
    }
    struct stat st;
    int had_existing = 0;
    if (A0SL == 0) { free(owned_bytes); RERR("%s: invalid target '%s'", name, p); }
    if (lstat(p, &st) == 0) {
      if (S_ISDIR(st.st_mode)) { free(owned_bytes); RERR("%s: invalid target '%s'", name, p); }
      if (S_ISREG(st.st_mode)) {
        had_existing = 1;
        if (!has_explicit_mode) target_mode = st.st_mode & 07777;
      } else {
        struct stat st2;
        if (stat(p, &st2) == 0 && S_ISDIR(st2.st_mode)) {
          free(owned_bytes); RERR("%s: invalid target '%s'", name, p);
        }
      }
    }
    g_atomic_seq++;
    SB(tsb);
    sb_n(&tsb, p, A0SL);
    char sfx[64];
    snprintf(sfx, sizeof(sfx), ".shimu_tmp.%ld.%lu", (long)getpid(), g_atomic_seq);
    sb_s(&tsb, sfx);
    cstr tmpf = tsb.data;
    if (!require_fs_root_c(tmpf, 0) || !require_fs_root_c(tmpf, 1)) { free(owned_bytes); free(tsb.data); return V_NIL; }
    int apply_mode = has_explicit_mode || had_existing;
    int fd = open(tmpf, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, apply_mode ? (mode_t)0600 : (mode_t)0666);
    if (fd < 0) { free(owned_bytes); free(tsb.data); RERR("%s: cannot write temp file for '%s'", name, p); }
    if (apply_mode && fchmod(fd, target_mode) != 0) {
      close(fd); unlink(tmpf); free(owned_bytes); free(tsb.data); RERR("%s: cannot set permissions for '%s'", name, p);
    }
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); unlink(tmpf); free(owned_bytes); free(tsb.data); RERR("%s: cannot write temp file for '%s'", name, p); }
    int ok = (wlen == 0) || (fwrite(wdata, 1, wlen, f) == wlen);
    /* The write removes the setuid and setgid bits */
    if (apply_mode && (target_mode & 06000) && (fflush(f) != 0 || fchmod(fd, target_mode) != 0)) ok = 0;
    if (fclose(f) != 0) ok = 0;
#if defined(__shivm__)
    if (ok && apply_mode && chmod(tmpf, target_mode) != 0) ok = 0;
#endif
    free(owned_bytes);
    if (!ok) { unlink(tmpf); free(tsb.data); RERR("%s: cannot write temp file for '%s'", name, p); }
    if (rename(tmpf, p) != 0) { unlink(tmpf); free(tsb.data); RERR("%s: cannot rename into '%s'", name, p); }
    free(tsb.data);
    return V_TRUE;
  }
  FN("fs/symlink?") {
    if (!check_argc(name, argc, 1, 1) || !require_cap("fs-read") || !expect_t(name, args[0], T_STR)) return V_NIL;
    if (!require_fs_root_c(A0S, 0)) return V_NIL;
    struct stat lst;
    return mk_bool(A0SL > 0 && lstat(A0S, &lst) == 0 && S_ISLNK(lst.st_mode));
  }
  FN("fs/realpath") {
    if (!check_argc(name, argc, 1, 1) || !require_cap("fs-read") || !expect_t(name, args[0], T_STR)) return V_NIL;
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    if (A0SL == 0) RERR("fs/realpath: cannot resolve ''");
    char *rp = realpath(A0S, NULL);
    if (!rp) RERR("fs/realpath: cannot resolve '%s'", A0S);
    Val *v = mks(rp); free(rp); return v;
  }

  /* Set Operations (O(n+m) hash fast-path for str/int/bool/nil/sym lists; fallback to veq) */
  if (IS("set/union") || IS("set/intersect") || IS("set/diff") || IS("set/subset?") || IS("set/sym-diff") || IS("set/disjoint?")) {
    REQ2(T_LIST, T_LIST);
    int mode = IS("set/union") ? 0 : IS("set/intersect") ? 1 : IS("set/diff") ? 2 : IS("set/subset?") ? 3 : IS("set/sym-diff") ? 4 : 5;
    int scalar_only = 1;
    FOR(i, A0L.len) {
      ValType t = A0L.items[i]->type;
      if (t != T_STR && t != T_INT && t != T_BOOL && t != T_NIL && t != T_SYM) { scalar_only = 0; break; }
    }
    if (scalar_only) {
      FOR(i, A1L.len) {
        ValType t = A1L.items[i]->type;
        if (t != T_STR && t != T_INT && t != T_BOOL && t != T_NIL && t != T_SYM) { scalar_only = 0; break; }
      }
    }
    if (scalar_only && (A0L.len + A1L.len) >= 16) {
      char kbuf[48];
      Val *mb = (mode != 0) ? mkm() : NULL;
      Val *ma = (mode == 4) ? mkm() : NULL;
      Val *seen = (mode != 3 && mode != 5) ? mkm() : NULL;
      if (mb) {
        FOR(j, A1L.len) {
          Val *el = A1L.items[j];
          cstr sk; char *dyn = NULL;
          if (el->type == T_STR) { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          else if (el->type == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)el->u.i); sk = kbuf; }
          else if (el->type == T_BOOL) { sk = el->u.b ? "B:1" : "B:0"; }
          else if (el->type == T_NIL) { sk = "N:"; }
          else { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          mput(mb, sk, V_TRUE);
          free(dyn);
        }
      }
      if (ma) {
        FOR(j, A0L.len) {
          Val *el = A0L.items[j];
          cstr sk; char *dyn = NULL;
          if (el->type == T_STR) { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          else if (el->type == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)el->u.i); sk = kbuf; }
          else if (el->type == T_BOOL) { sk = el->u.b ? "B:1" : "B:0"; }
          else if (el->type == T_NIL) { sk = "N:"; }
          else { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          mput(ma, sk, V_TRUE);
          free(dyn);
        }
      }
      Val *out = mkl();
      FOR(i, A0L.len) {
        Val *el = A0L.items[i];
        cstr sk; char *dyn = NULL;
        if (el->type == T_STR) { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
        else if (el->type == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)el->u.i); sk = kbuf; }
        else if (el->type == T_BOOL) { sk = el->u.b ? "B:1" : "B:0"; }
        else if (el->type == T_NIL) { sk = "N:"; }
        else { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
        int in_b = 0;
        if (mb) (void)mget(mb, sk, &in_b);
        if (mode == 3) { free(dyn); if (!in_b) return V_FALSE; continue; }
        if (mode == 5) { free(dyn); if (in_b) return V_FALSE; continue; }
        if ((mode == 0) || (mode == 1 && in_b) || ((mode == 2 || mode == 4) && !in_b)) {
          int dup = 0;
          (void)mget(seen, sk, &dup);
          if (!dup) { mput(seen, sk, V_TRUE); lpush(out, el); }
        }
        free(dyn);
      }
      if (mode == 3 || mode == 5) return V_TRUE;
      if (mode == 0 || mode == 4) {
        FOR(i, A1L.len) {
          Val *el = A1L.items[i];
          cstr sk; char *dyn = NULL;
          if (el->type == T_STR) { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          else if (el->type == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)el->u.i); sk = kbuf; }
          else if (el->type == T_BOOL) { sk = el->u.b ? "B:1" : "B:0"; }
          else if (el->type == T_NIL) { sk = "N:"; }
          else { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
          if (mode == 4) {
            int in_a = 0;
            (void)mget(ma, sk, &in_a);
            if (in_a) { free(dyn); continue; }
          }
          int dup = 0;
          (void)mget(seen, sk, &dup);
          if (!dup) { mput(seen, sk, V_TRUE); lpush(out, el); }
          free(dyn);
        }
      }
      return out;
    }
    Val *out = mkl();
    FOR(i, A0L.len) {
      Val *el = A0L.items[i];
      int in_b = 0;
      if (mode != 0) {
        FOR(j, A1L.len) {
          if (veq(el, A1L.items[j])) { in_b = 1; break; }
          CHK_ERR();
        }
      }
      if (mode == 3) {
        if (!in_b) return V_FALSE;
        continue;
      }
      if (mode == 5) {
        if (in_b) return V_FALSE;
        continue;
      }
      if ((mode == 0) || (mode == 1 && in_b) || ((mode == 2 || mode == 4) && !in_b)) {
        int dup = 0;
        FOR(j, LL(out)) {
          if (veq(el, LI(out, j))) { dup = 1; break; }
          CHK_ERR();
        }
        if (!dup) lpush(out, el);
      }
    }
    if (mode == 3 || mode == 5) return V_TRUE;
    if (mode == 0 || mode == 4) {
      FOR(i, A1L.len) {
        Val *el = A1L.items[i];
        if (mode == 4) {
          int in_a = 0;
          FOR(j, A0L.len) {
            if (veq(el, A0L.items[j])) { in_a = 1; break; }
            CHK_ERR();
          }
          if (in_a) continue;
        }
        int dup = 0;
        FOR(j, LL(out)) {
          if (veq(el, LI(out, j))) { dup = 1; break; }
          CHK_ERR();
        }
        if (!dup) lpush(out, el);
      }
    }
    return out;
  }

  /* Graph Topological Sort (deterministic Kahn's algorithm) */
  FN("graph/topo-sort") {
    REQ1(T_MAP);
    Val *adj_map = args[0];
    Val *idx_map = mkm();
    char **names = NULL;
    uz *indeg = NULL;
    u8 *done = NULL;
    uz nn = 0, cap = 0;
    FOR(i, ML(adj_map)) {
      cstr u = MK(adj_map, i);
      Val *adj = MV(adj_map, i);
      if (!expect_t("graph/topo-sort adj", adj, T_LIST)) {
        FOR(k, nn) free(names[k]);
        free(names); free(indeg); free(done);
        return V_NIL;
      }
      int f = 0;
      mget(idx_map, u, &f);
      if (!f) {
        if (nn >= cap) {
          cap = cap ? cap * 2 : 16;
          names = (char **)realloc(names, cap * sizeof(char *));
          indeg = (uz *)realloc(indeg, cap * sizeof(uz));
          done  = (u8 *)realloc(done, cap);
        }
        mput(idx_map, u, mki((i64)nn));
        names[nn] = xstrdup(u); indeg[nn] = 0; done[nn] = 0;
        nn++;
      }
      FOR(j, LL(adj)) {
        char *vn = v2s(LI(adj, j), 0);
        if (g_err) { free(vn); FOR(k, nn) free(names[k]); free(names); free(indeg); free(done); return V_NIL; }
        int vf = 0;
        Val *vid = mget(idx_map, vn, &vf);
        if (!vf) {
          if (nn >= cap) {
            cap = cap ? cap * 2 : 16;
            names = (char **)realloc(names, cap * sizeof(char *));
            indeg = (uz *)realloc(indeg, cap * sizeof(uz));
            done  = (u8 *)realloc(done, cap);
          }
          vid = mki((i64)nn);
          mput(idx_map, vn, vid);
          names[nn] = xstrdup(vn); indeg[nn] = 0; done[nn] = 0;
          nn++;
        }
        indeg[(uz)vid->u.i]++;
        free(vn);
      }
    }
    Val *out = mkl();
    FOR(emitted, nn) {
      i64 best = -1;
      FOR(i, nn) {
        if (!done[i] && indeg[i] == 0) {
          if (best < 0 || strcmp(names[i], names[best]) < 0) best = (i64)i;
        }
      }
      if (best < 0) {
        FOR(k, nn) free(names[k]);
        free(names); free(indeg); free(done);
        RERR("graph/topo-sort: cycle detected");
      }
      done[best] = 1;
      lpush(out, mks(names[best]));
      int af = 0;
      Val *adj = mget(adj_map, names[best], &af);
      if (af) {
        FOR(j, LL(adj)) {
          char *vn = v2s(LI(adj, j), 0);
          if (g_err) { free(vn); FOR(k, nn) free(names[k]); free(names); free(indeg); free(done); return V_NIL; }
          int vf = 0;
          Val *vid = mget(idx_map, vn, &vf);
          if (vf) indeg[(uz)vid->u.i]--;
          free(vn);
        }
      }
    }
    FOR(k, nn) free(names[k]);
    free(names); free(indeg); free(done);
    return out;
  }

  /* Math: GCD, LCM, Stats */
  FN("math/gcd") {
    REQ2(T_INT, T_INT);
    i64 a = A0I, b = A1I;
    u64 ua = (a < 0) ? (UINT64_C(0) - (u64)a) : (u64)a;
    u64 ub = (b < 0) ? (UINT64_C(0) - (u64)b) : (u64)b;
    u64 g = gcd_u64_c(ua, ub);
    if (g > (u64)LLONG_MAX) RERR("math/gcd: integer overflow");
    return mki((i64)g);
  }
  FN("math/lcm") {
    REQ2(T_INT, T_INT);
    i64 a = A0I, b = A1I;
    if (a == 0 || b == 0) return mki(0);
    if (a == LLONG_MIN || b == LLONG_MIN) RERR("math/lcm: integer overflow");
    u64 ua = (u64)(a < 0 ? -a : a);
    u64 ub = (u64)(b < 0 ? -b : b);
    u64 g = gcd_u64_c(ua, ub);
    u64 q = ua / g;
    if (q > (u64)LLONG_MAX / ub) RERR("math/lcm: integer overflow");
    return mki((i64)(q * ub));
  }
  FN("math/stats") {
    REQ1(T_LIST);
    uz n = A0L.len;
    if (n == 0) RERR("math/stats: list must not be empty");
    i64 *vals = (i64 *)malloc(n * sizeof(i64));
    if (!vals) abort();
    i64 sum = 0;
    FOR(i, n) {
      if (!expect_t("math/stats", A0L.items[i], T_INT)) { free(vals); return V_NIL; }
      i64 x = A0L.items[i]->u.i;
      vals[i] = x;
      if ((x > 0 && sum > LLONG_MAX - x) || (x < 0 && sum < LLONG_MIN - x)) {
        free(vals);
        RERR("math/stats: integer overflow");
      }
      sum += x;
    }
    qsort(vals, n, sizeof(i64), cmp_ll_c);
    i64 med = (n % 2 == 1) ? vals[n / 2] : (vals[n / 2 - 1] + (i64)(((u64)vals[n / 2] - (u64)vals[n / 2 - 1]) / 2));
    Val *m = mkm();
    mput(m, "count", mki((i64)n));
    mputi(m, "sum", sum);
    mputi(m, "min", vals[0]);
    mputi(m, "max", vals[n - 1]);
    mput(m, "mean", mki(sum / (i64)n));
    mputi(m, "median", med);
    free(vals);
    return m;
  }
  FN("math/factorial") {
    REQ1(T_INT);
    i64 n = A0I;
    if (n < 0) RERR("math/factorial: negative input");
    if (n > 20) RERR("math/factorial: integer overflow (max 20)");
    i64 r = 1;
    for (i64 i = 2; i <= n; i++) r *= i;
    return mki(r);
  }
  FN("math/comb") {
    REQ2(T_INT, T_INT);
    i64 n = A0I, k = A1I;
    if (n < 0) RERR("math/comb: n must be >= 0");
    if (k < 0 || k > n) return mki(0);
    if (k > n - k) k = n - k;
    u64 acc = 1;
    for (i64 i = 1; i <= k; i++) {
      u64 num = (u64)(n - k + i), den = (u64)i;
      u64 g1 = gcd_u64_c(num, den); num /= g1; den /= g1;
      u64 g2 = gcd_u64_c(acc, den); acc /= g2;
      if (num > 0 && acc > (u64)LLONG_MAX / num) RERR("math/comb: integer overflow");
      acc *= num;
    }
    return mki((i64)acc);
  }
  FN("math/perm") {
    REQ2(T_INT, T_INT);
    i64 n = A0I, k = A1I;
    if (n < 0) RERR("math/perm: n must be >= 0");
    if (k < 0 || k > n) return mki(0);
    u64 acc = 1;
    for (i64 i = 0; i < k; i++) {
      u64 f = (u64)(n - i);
      if (f > 0 && acc > (u64)LLONG_MAX / f) RERR("math/perm: integer overflow");
      acc *= f;
    }
    return mki((i64)acc);
  }

  /* String Polish & JSON Merge Patch */
  FN("str/split-ws") {
    REQ1(T_STR);
    cstr s = A0S;
    uz len = A0SL, pos = 0;
    Val *out = mkl();
    while (pos < len) {
      while (pos < len && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r')) pos++;
      if (pos >= len) break;
      uz st = pos;
      while (pos < len && s[pos] != ' ' && s[pos] != '\t' && s[pos] != '\n' && s[pos] != '\r') pos++;
      lpush(out, mk_str_n(s + st, pos - st));
    }
    return out;
  }
  FN("str/capitalize") {
    REQ1(T_STR);
    uz n = A0SL;
    if (n == 0) return mks("");
    char *buf = (char *)malloc(n + 1);
    u8 c0 = (u8)A0S[0];
    buf[0] = (c0 >= 'a' && c0 <= 'z') ? (char)(c0 - 32) : (char)c0;
    for (uz i = 1; i < n; i++) {
      u8 c = (u8)A0S[i];
      buf[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    buf[n] = '\0';
    Val *v = mk_str_n(buf, n); free(buf); return v;
  }
  FN("json/merge-patch") {
    CHK_AC(2, 2);
    return json_merge_patch_c(args[0], args[1]);
  }
  FN("list/sort-with") {
    REQ_FL();
    uz n = A1L.len;
    Val **arr = n ? (Val **)malloc(n * sizeof(Val *)) : NULL;
    FOR(i, n) arr[i] = A1L.items[i];
    if (n > 1) {
      Val **tmp = (Val **)malloc(n * sizeof(Val *));
      if (!tmp) abort();
      for (uz w = 1; w < n; w *= 2) {
        for (uz lo = 0; lo < n; lo += 2 * w) {
          uz mid = lo + w < n ? lo + w : n;
          uz hi = lo + 2 * w < n ? lo + 2 * w : n;
          uz i = lo, j = mid, k = lo;
          while (i < mid && j < hi) {
            Val *pair[2] = { arr[i], arr[j] };
            Val *cr = callv(args[0], pair, 2, env);
            if (g_err || g_ctrl || !expect_t("list/sort-with cmp", cr, T_INT)) { free(tmp); free(arr); return V_NIL; }
            if (cr->u.i <= 0) tmp[k++] = arr[i++];
            else              tmp[k++] = arr[j++];
          }
          while (i < mid) tmp[k++] = arr[i++];
          while (j < hi)  tmp[k++] = arr[j++];
        }
        Val **sw = arr; arr = tmp; tmp = sw;
      }
      free(tmp);
    }
    Val *out = mkl();
    FOR(i, n) lpush(out, arr[i]);
    free(arr);
    return out;
  }

  /* Native Zero-Fork POSIX ERE Regex (re/match?, re/replace, re/find-all) */
  FN("re/match?") {
    if (!req2_cap(name, "regex", args, argc, T_STR, T_STR)) return V_NIL;
    regex_t re;
    int rc = regcomp(&re, A0S, REG_EXTENDED | REG_NOSUB);
    if (rc != 0) {
      char eb[256]; regerror(rc, &re, eb, sizeof(eb));
      RERR("re/match?: invalid regex: %s", eb);
    }
    int m = regexec(&re, A1S, 0, NULL, 0);
    regfree(&re);
    return mk_bool(m == 0);
  }
  FN("re/replace") {
    if (!check_argc(name, argc, 3, 3) || !require_cap("regex") ||
      !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR) || !expect_t(name, args[2], T_STR)) return V_NIL;
    regex_t re;
    int rc = regcomp(&re, A0S, REG_EXTENDED);
    if (rc != 0) {
      char eb[256]; regerror(rc, &re, eb, sizeof(eb));
      RERR("re/replace: invalid regex: %s", eb);
    }
    cstr s = SS(args[2]);
    uz slen = SL(args[2]);
    cstr repl = A1S;
    uz rlen = A1SL;
    SB(out);
    uz off = 0;
    int eflags = 0, prev_ne = 0;
    regmatch_t pm[1];
    for (;;) {
      if (!regex_next_c(&re, s, slen, off, eflags, pm)) {
        sb_n(&out, s + off, slen - off);
        break;
      }
      uz so = (uz)pm[0].rm_so, eo = (uz)pm[0].rm_eo;
      if (so == 0 && eo == 0 && prev_ne) {
        if (off >= slen) break;
        sb_c(&out, s[off]);
        off++;
        eflags = REG_NOTBOL;
        prev_ne = 0;
        continue;
      }
      if (so > 0) sb_n(&out, s + off, so);
      sb_n(&out, repl, rlen);
      if (eo == so) {
        if (off + eo >= slen) break;
        sb_c(&out, s[off + eo]);
        off += eo + 1;
        prev_ne = 0;
      } else {
        off += eo;
        prev_ne = 1;
      }
      eflags = REG_NOTBOL;
    }
    regfree(&re);
    return sb_to_val(&out);
  }
  FN("re/find-all") {
    if (!req2_cap(name, "regex", args, argc, T_STR, T_STR)) return V_NIL;
    regex_t re;
    int rc = regcomp(&re, A0S, REG_EXTENDED);
    if (rc != 0) {
      char eb[256]; regerror(rc, &re, eb, sizeof(eb));
      RERR("re/find-all: invalid regex: %s", eb);
    }
    cstr s = A1S;
    uz slen = A1SL, off = 0;
    int eflags = 0, prev_ne = 0;
    regmatch_t pm[1];
    Val *out = mkl();
    for (;;) {
      if (!regex_next_c(&re, s, slen, off, eflags, pm)) break;
      uz so = (uz)pm[0].rm_so, eo = (uz)pm[0].rm_eo;
      if (so == 0 && eo == 0 && prev_ne) {
        if (off >= slen) break;
        off++;
        eflags = REG_NOTBOL;
        prev_ne = 0;
        continue;
      }
      lpush(out, mk_str_n(s + off + so, eo - so));
      if (eo == so) {
        if (off + eo >= slen) break;
        off += eo + 1;
        prev_ne = 0;
      } else {
        off += eo;
        prev_ne = 1;
      }
      eflags = REG_NOTBOL;
    }
    regfree(&re);
    return out;
  }

  return V_UNHANDLED;
}
