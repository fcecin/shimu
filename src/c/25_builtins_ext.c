/* @doc-c-module C99 Extended Pure-Core Builtins | Bitwise 64-bit ops, deep data navigation, extended list/map/string transforms, glob matching, JSON Pointer, and assertions. */
/* ---- Extended Pure-Core Builtins (Batch 1: Bitwise, Deep Data, Lists, Strings, Glob, JSON Ptr, Assert) ---- */

static int glob_match_c(cstr pat, uz plen, cstr str, uz slen) {
  uz pi = 0, si = 0;
  uz star_p = (uz)-1, star_s = 0;
  while (si < slen) {
    if (pi < plen && pat[pi] == '*') {
      while (pi < plen && pat[pi] == '*') pi++;
      star_p = pi;
      star_s = si;
      continue;
    }
    int matched = 0;
    if (pi < plen) {
      char pc = pat[pi];
      u8 sc = (u8)str[si];
      if (pc == '?') {
        pi++; si++;
        continue;
      } else if (pc == '\\') {
        if (pi + 1 < plen) {
          if ((u8)pat[pi + 1] == sc) { pi += 2; si++; matched = 1; }
        } else {
          if (sc == '\\') { pi++; si++; matched = 1; }
        }
      } else if (pc == '[') {
        uz q = pi + 1;
        int neg = 0;
        if (q < plen && (pat[q] == '!' || pat[q] == '^')) { neg = 1; q++; }
        int first = 1, found_end = 0, in_set = 0;
        while (q < plen) {
          if (pat[q] == ']' && !first) { found_end = 1; q++; break; }
          first = 0;
          u8 lo = (u8)pat[q++];
          if (q + 1 < plen && pat[q] == '-' && pat[q + 1] != ']') {
            u8 hi = (u8)pat[q + 1];
            q += 2;
            if (sc >= lo && sc <= hi) in_set = 1;
          } else {
            if (sc == lo) in_set = 1;
          }
        }
        if (found_end) {
          if (neg ? !in_set : in_set) { pi = q; si++; matched = 1; }
        } else {
          if (sc == '[') { pi++; si++; matched = 1; }
        }
      } else if ((u8)pc == sc) {
        pi++; si++; matched = 1;
      }
    }
    if (matched) continue;
    if (star_p != (uz)-1) {
      star_s++;
      pi = star_p;
      si = star_s;
      continue;
    }
    return 0;
  }
  while (pi < plen && pat[pi] == '*') pi++;
  return pi == plen;
}

static Val *get_in_c(Val *cur, Val *path, int *found_out) {
  FOR(i, LL(path)) {
    Val *k = LI(path, i);
    if (cur->type == T_MAP) {
      char *ks = v2s(k, 0);
      if (g_err) { free(ks); *found_out = 0; return V_NIL; }
      int f = 0;
      cur = mget(cur, ks, &f);
      free(ks);
      if (!f) { *found_out = 0; return V_NIL; }
    } else if (cur->type == T_LIST) {
      if (k->type != T_INT) { *found_out = 0; return V_NIL; }
      i64 ln = (i64)LL(cur), idx = k->u.i;
      if (idx < 0) idx += ln;
      if (idx < 0 || idx >= ln) { *found_out = 0; return V_NIL; }
      cur = LI(cur, idx);
    } else {
      *found_out = 0;
      return V_NIL;
    }
  }
  *found_out = 1;
  return cur;
}

static Val *update_in_get_c(cstr caller, Val *cur, Val *path) {
  FOR(i, LL(path)) {
    if (i >= 512 || g_eval_depth + g_sh_ex >= 950) RERR("%s: maximum nesting depth exceeded (limit: 512)", caller);
    Val *k = LI(path, i);
    if (cur->type == T_NIL) {
      char *ks = v2s(k, 0);
      free(ks);
      CHK_ERR();
      cur = V_NIL;
    } else if (cur->type == T_MAP) {
      char *ks = v2s(k, 0);
      if (g_err) { free(ks); return V_NIL; }
      int f = 0;
      Val *sub = mget(cur, ks, &f);
      free(ks);
      cur = f ? sub : V_NIL;
    } else if (cur->type == T_LIST) {
      char ctx[32]; snprintf(ctx, sizeof(ctx), "%s list index", caller);
      if (!expect_t(ctx, k, T_INT)) return V_NIL;
      i64 ln = (i64)LL(cur), li = k->u.i;
      if (li < 0) li += ln;
      if (li < 0 || li >= ln) RERR("%s: list index out of bounds", caller);
      cur = LI(cur, li);
    } else {
      RERR("%s: cannot traverse non-container", caller);
    }
  }
  return cur;
}

static Val *assoc_in_c(Val *cur, Val *path, uz idx, Val *val) {
  if (idx >= 512 || g_eval_depth + g_sh_ex + idx >= 950) RERR("assoc-in: maximum nesting depth exceeded (limit: 512)");
  Val *k = LI(path, idx);
  if (cur->type == T_NIL) cur = mkm();
  if (cur->type == T_MAP) {
    char *ks = v2s(k, 0);
    if (g_err) { free(ks); return V_NIL; }
    Val *newv;
    if (idx + 1 == LL(path)) {
      newv = val;
    } else {
      int f = 0;
      Val *sub = mget(cur, ks, &f);
      if (!f) sub = mkm();
      newv = assoc_in_c(sub, path, idx + 1, val);
      if (g_err) { free(ks); return V_NIL; }
    }
    Val *rm = mkm();
    FOR(i, ML(cur))
      mput(rm, MK(cur, i), MV(cur, i));
    mput(rm, ks, newv);
    free(ks);
    return rm;
  }
  if (cur->type == T_LIST) {
    if (!expect_t("assoc-in list index", k, T_INT)) return V_NIL;
    i64 ln = (i64)LL(cur), li = k->u.i;
    if (li < 0) li += ln;
    if (li < 0 || li >= ln) RERR("assoc-in: list index out of bounds");
    Val *newv;
    if (idx + 1 == LL(path)) {
      newv = val;
    } else {
      newv = assoc_in_c(LI(cur, li), path, idx + 1, val);
      CHK_ERR();
    }
    Val *rl = mkl();
    for (i64 i = 0; i < ln; i++)
      lpush(rl, i == li ? newv : LI(cur, i));
    return rl;
  }
  RERR("assoc-in: cannot traverse non-container");
}

static int list_flatten_deep_c(Val *xs, Val *out, int depth) {
  if (depth >= 512 || g_eval_depth + g_sh_ex + depth >= 950) {
    rerr("list/flatten-deep: maximum nesting depth exceeded (limit: 512)");
    return 0;
  }
  FOR(i, LL(xs)) {
    Val *el = LI(xs, i);
    if (el->type == T_LIST) {
      if (!list_flatten_deep_c(el, out, depth + 1)) return 0;
    } else {
      lpush(out, el);
    }
  }
  return 1;
}

static Val *call_builtin_ext(cstr name, Val **args, uz argc, Env *env) {
  /* Macros */
  FN("macro?") {
    CHK_AC(1, 1);
    return mk_bool(args[0]->type == T_MACRO);
  }
  FN("macroexpand") {
    CHK_AC(1, 1);
    return macroexpand_form(args[0], env);
  }

  /* Bitwise */
  FN("bit/popcount") {
    REQ1(T_INT);
    u64 u = (u64)A0I; int c = 0;
    while (u) { u &= u - 1u; c++; }
    return mki(c);
  }
  if (IS("bit/clz") || IS("bit/ctz")) {
    REQ1(T_INT);
    u64 u = (u64)A0I;
    if (!u) return mki(64);
    int c = 0;
    if (name[5] == 'l') { while ((u & (UINT64_C(1) << 63)) == 0) { u <<= 1; c++; } }
    else { while ((u & 1u) == 0) { u >>= 1; c++; } }
    return mki(c);
  }

  /* Deep Data Wrangling */
  FN("get-in") {
    CHK_AC(2, 3); EXP_T(1, T_LIST);
    int found = 0;
    Val *v = get_in_c(args[0], args[1], &found);
    CHK_ERR();
    if (found) return v;
    return argc == 3 ? args[2] : V_NIL;
  }
  FN("assoc-in") {
    CHK_AC(3, 3); EXP_T(1, T_LIST);
    if (A1L.len == 0) RERR("assoc-in: path must not be empty");
    return assoc_in_c(args[0], args[1], 0, args[2]);
  }
  if (IS("update") || IS("update-in")) {
    int is_in = (name[6] == '-');
    CHK_AC(3, 3);
    Val *path;
    if (is_in) {
      EXP_T(1, T_LIST);
      if (A1L.len == 0) RERR("update-in: path must not be empty");
      path = args[1];
    } else {
      path = mkl();
      lpush(path, args[1]);
    }
    REQ_FN(2);
    Val *oldv = update_in_get_c(name, args[0], path);
    CHK_ERR();
    Val *newv = callv(args[2], &oldv, 1, env);
    CHK_STOP();
    return assoc_in_c(args[0], path, 0, newv);
  }
  FN("select-keys") {
    REQ2(T_MAP, T_LIST);
    Val *out = mkm();
    FOR(i, A1L.len) {
      char *owned = NULL;
      cstr ks = val_as_key_c(A1L.items[i], &owned);
      if (g_err) { free(owned); return V_NIL; }
      int f = 0;
      Val *v = mget(args[0], ks, &f);
      if (f) mput(out, ks, v);
      free(owned);
    }
    return out;
  }
  FN("omit-keys") {
    REQ2(T_MAP, T_LIST);
    Val *omit = mkm();
    FOR(i, A1L.len) {
      char *owned = NULL;
      cstr ks = val_as_key_c(A1L.items[i], &owned);
      if (g_err) { free(owned); return V_NIL; }
      mput(omit, ks, V_TRUE);
      free(owned);
    }
    Val *out = mkm();
    FOR(i, A0M.len) {
      int f = 0;
      mget(omit, A0M.keys[i], &f);
      if (!f) mput(out, A0M.keys[i], A0M.vals[i]);
    }
    return out;
  }
  FN("map/filter") {
    CHK_AC(2, 2); REQ_FN(0); EXP_T(1, T_MAP);
    Val *out = mkm();
    FOR(i, A1M.len) {
      Val *pair[2] = { mks(A1M.keys[i]), A1M.vals[i] };
      Val *r = callv(args[0], pair, 2, env);
      CHK_STOP();
      if (is_truthy(r)) mput(out, A1M.keys[i], A1M.vals[i]);
    }
    return out;
  }
  if (IS("map/map-vals") || IS("map/map-keys")) {
    CHK_AC(2, 2); REQ_FN(0); EXP_T(1, T_MAP);
    int is_keys = (name[8] == 'k');
    Val *out = mkm();
    FOR(i, A1M.len) {
      Val *one = is_keys ? mks(A1M.keys[i]) : A1M.vals[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (is_keys) {
        char *nk = v2s(r, 0);
        if (g_err) { free(nk); return V_NIL; }
        mput(out, nk, A1M.vals[i]);
        free(nk);
      } else {
        mput(out, A1M.keys[i], r);
      }
    }
    return out;
  }
  FN("map/compact") {
    REQ1(T_MAP);
    Val *out = mkm();
    FOR(i, A0M.len)
      if (A0M.vals[i]->type != T_NIL) mput(out, A0M.keys[i], A0M.vals[i]);
    return out;
  }
  FN("map/rename-keys") {
    REQ2(T_MAP, T_MAP);
    Val *out = mkm();
    FOR(i, A0M.len) {
      int f = 0;
      Val *nv = mget(args[1], A0M.keys[i], &f);
      if (f) {
        char *nk = v2s(nv, 0);
        if (g_err) { free(nk); return V_NIL; }
        mput(out, nk, A0M.vals[i]);
        free(nk);
      } else {
        mput(out, A0M.keys[i], A0M.vals[i]);
      }
    }
    return out;
  }

  /* Extended List Operations */
  if (IS("list/any?") || IS("list/all?")) {
    REQ_FL();
    int is_any = (IS("list/any?"));
    FOR(i, A1L.len) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (is_any && is_truthy(r)) return V_TRUE;
      if (!is_any && !is_truthy(r)) return V_FALSE;
    }
    return is_any ? V_FALSE : V_TRUE;
  }
  if (IS("list/find") || IS("list/find-index") || IS("list/count")) {
    int is_find = (name[9] == '\0'), is_idx = (name[9] == '-');
    CHK_AC(2, is_find ? 3 : 2); REQ_FN(0); EXP_T(1, T_LIST);
    i64 cnt = 0;
    FOR(i, A1L.len) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (is_truthy(r)) {
        if (is_find) return one;
        if (is_idx) return mki((i64)i);
        cnt++;
      }
    }
    if (is_find) return argc == 3 ? args[2] : V_NIL;
    return mki(is_idx ? -1 : cnt);
  }
  FN("list/flat-map") {
    REQ_FL();
    Val *out = mkl();
    FOR(i, A1L.len) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (!expect_t("list/flat-map result", r, T_LIST)) return V_NIL;
      FOR(j, LL(r)) lpush(out, LI(r, j));
    }
    return out;
  }
  FN("list/flatten") {
    REQ1(T_LIST);
    Val *out = mkl();
    FOR(i, A0L.len) {
      Val *el = A0L.items[i];
      if (el->type == T_LIST) {
        FOR(j, LL(el)) lpush(out, LI(el, j));
      } else {
        lpush(out, el);
      }
    }
    return out;
  }
  FN("list/flatten-deep") {
    REQ1(T_LIST);
    Val *out = mkl();
    if (!list_flatten_deep_c(args[0], out, 0)) return V_NIL;
    return out;
  }
  FN("list/compact") {
    REQ1(T_LIST);
    Val *out = mkl();
    FOR(i, A0L.len)
      if (is_truthy(A0L.items[i])) lpush(out, A0L.items[i]);
    return out;
  }
  FN("list/interpose") {
    CHK_AC(2, 2); EXP_T(1, T_LIST);
    Val *out = mkl();
    FOR(i, A1L.len) {
      if (i > 0) lpush(out, args[0]);
      lpush(out, A1L.items[i]);
    }
    return out;
  }
  FN("list/unique") {
    REQ1(T_LIST);
    Val *out = mkl();
    uz n = A0L.len;
    int scalar_only = (n >= 16);
    if (scalar_only) {
      FOR(i, n) {
        ValType t = A0L.items[i]->type;
        if (t != T_STR && t != T_INT && t != T_BOOL && t != T_NIL && t != T_SYM) { scalar_only = 0; break; }
      }
    }
    if (scalar_only) {
      Val *seen = mkm();
      char kbuf[48];
      FOR(i, n) {
        Val *el = A0L.items[i];
        cstr sk; char *dyn = NULL;
        if (el->type == T_STR) { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
        else if (el->type == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)el->u.i); sk = kbuf; }
        else if (el->type == T_BOOL) { sk = el->u.b ? "B:1" : "B:0"; }
        else if (el->type == T_NIL) { sk = "N:"; }
        else { dyn = (char *)malloc(el->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, el->u.str.s, el->u.str.len + 1); sk = dyn; }
        int f = 0;
        mget(seen, sk, &f);
        if (!f) { mput(seen, sk, V_TRUE); lpush(out, el); }
        free(dyn);
      }
      return out;
    }
    FOR(i, n) {
      Val *el = A0L.items[i];
      int dup = 0;
      FOR(j, LL(out)) {
        if (veq(el, LI(out, j))) { dup = 1; break; }
        CHK_ERR();
      }
      if (!dup) lpush(out, el);
    }
    return out;
  }
  FN("list/dedupe") {
    REQ1(T_LIST);
    Val *out = mkl();
    Val *prev = NULL;
    FOR(i, A0L.len) {
      Val *el = A0L.items[i];
      if (prev) {
        if (veq(el, prev)) continue;
        CHK_ERR();
      }
      lpush(out, el); prev = el;
    }
    return out;
  }
  FN("list/rotate") {
    REQ2(T_LIST, T_INT);
    Val *out = mkl();
    uz n = A0L.len;
    if (n > 0) {
      i64 r = A1I % (i64)n;
      if (r < 0) r += (i64)n;
      FOR(i, n) lpush(out, A0L.items[(i + (uz)r) % n]);
    }
    return out;
  }
  FN("list/distinct-by") {
    REQ_FL();
    Val *out = mkl(), *seen = mkl(), *seen_s = mkm();
    char kbuf[48];
    FOR(i, A1L.len) {
      Val *el = A1L.items[i];
      Val *kv = callv(args[0], &el, 1, env);
      CHK_STOP();
      ValType t = kv->type;
      if (t == T_STR || t == T_INT || t == T_BOOL || t == T_NIL || t == T_SYM) {
        cstr sk; char *dyn = NULL;
        if (t == T_STR) { dyn = (char *)malloc(kv->u.str.len + 3); dyn[0] = 'S'; dyn[1] = ':'; memcpy(dyn + 2, kv->u.str.s, kv->u.str.len + 1); sk = dyn; }
        else if (t == T_INT) { snprintf(kbuf, sizeof(kbuf), "I:%lld", (long long)kv->u.i); sk = kbuf; }
        else if (t == T_BOOL) { sk = kv->u.b ? "B:1" : "B:0"; }
        else if (t == T_NIL) { sk = "N:"; }
        else { dyn = (char *)malloc(kv->u.str.len + 3); dyn[0] = 'Y'; dyn[1] = ':'; memcpy(dyn + 2, kv->u.str.s, kv->u.str.len + 1); sk = dyn; }
        int f = 0;
        mget(seen_s, sk, &f);
        if (!f) { mput(seen_s, sk, V_TRUE); lpush(out, el); }
        free(dyn);
      } else {
        int dup = 0;
        FOR(j, LL(seen)) {
          if (veq(kv, LI(seen, j))) { dup = 1; break; }
          CHK_ERR();
        }
        if (!dup) { lpush(seen, kv); lpush(out, el); }
      }
    }
    return out;
  }
  if (IS("list/group-by") || IS("list/index-by")) {
    REQ_FL();
    int is_idx = (name[5] == 'i');
    Val *out = mkm();
    FOR(i, A1L.len) {
      Val *el = A1L.items[i];
      Val *kv = callv(args[0], &el, 1, env);
      CHK_STOP();
      char *ks = v2s(kv, 0);
      if (g_err) { free(ks); return V_NIL; }
      if (is_idx) {
        mput(out, ks, el);
      } else {
        int f = 0;
        Val *gl = mget(out, ks, &f);
        if (!f) { gl = mkl(); mput(out, ks, gl); }
        lpush(gl, el);
      }
      free(ks);
    }
    return out;
  }
  FN("list/chunk") {
    REQ2(T_LIST, T_INT);
    if (A1I <= 0) RERR("list/chunk: size must be > 0");
    uz sz = (u64)A1I > A0L.len ? A0L.len : (uz)A1I;
    Val *out = mkl();
    for (uz i = 0; i < A0L.len; ) {
      Val *ch = mkl();
      for (uz k = 0; k < sz && i < A0L.len; k++, i++)
        lpush(ch, A0L.items[i]);
      lpush(out, ch);
    }
    return out;
  }
  FN("list/zip") {
    REQ2(T_LIST, T_LIST);
    uz n = A0L.len < A1L.len ? A0L.len : A1L.len;
    Val *out = mkl();
    FOR(i, n) {
      Val *pair = mkl();
      lpush(pair, A0L.items[i]);
      lpush(pair, A1L.items[i]);
      lpush(out, pair);
    }
    return out;
  }
  FN("list/zip-with") {
    CHK_AC(3, 3); REQ_FN(0); EXP_T(1, T_LIST); EXP_T(2, T_LIST);
    uz n = A1L.len < LL(args[2]) ? A1L.len : LL(args[2]);
    Val *out = mkl();
    FOR(i, n) {
      Val *pair[2] = { A1L.items[i], LI(args[2], i) };
      Val *r = callv(args[0], pair, 2, env);
      CHK_STOP();
      lpush(out, r);
    }
    return out;
  }
  FN("list/enumerate") {
    REQ1(T_LIST);
    Val *out = mkl();
    FOR(i, A0L.len) {
      Val *pair = mkl();
      lpush(pair, mki((i64)i));
      lpush(pair, A0L.items[i]);
      lpush(out, pair);
    }
    return out;
  }
  FN("list/partition") {
    REQ_FL();
    Val *yes = mkl(), *no = mkl();
    FOR(i, A1L.len) {
      Val *el = A1L.items[i];
      Val *r = callv(args[0], &el, 1, env);
      CHK_STOP();
      lpush(is_truthy(r) ? yes : no, el);
    }
    Val *out = mkl();
    lpush(out, yes);
    lpush(out, no);
    return out;
  }
  FN("list/index-of") {
    CHK_AC(2, 2); EXP_T(0, T_LIST);
    FOR(i, A0L.len) {
      if (veq(A0L.items[i], args[1])) return mki((i64)i);
      CHK_ERR();
    }
    return mki(-1);
  }
  if (IS("list/sum") || IS("list/product")) {
    int is_p = (name[5] == 'p');
    REQ1(T_LIST);
    u64 acc = is_p ? 1u : 0u;
    FOR(i, A0L.len) {
      if (!expect_t(name, A0L.items[i], T_INT)) return V_NIL;
      if (is_p) acc *= (u64)A0L.items[i]->u.i; else acc += (u64)A0L.items[i]->u.i;
    }
    return mki((i64)acc);
  }

  /* Extended String, Byte, Template, Glob, JSON Pointer */
  FN("str/repeat") {
    REQ2(T_STR, T_INT);
    i64 cnt = A1I;
    uz slen = A0SL;
    if (cnt <= 0 || slen == 0) return mks("");
    if ((u64)cnt > 16777216ULL / slen)
      RERR("str/repeat: output size exceeds limit (16777216 bytes)");
    uz total = (uz)cnt * slen;
    char *buf = (char *)xrealloc(NULL, total + 1);
    memcpy(buf, A0S, slen);
    uz cur = slen;
    while (cur < total) {
      uz chunk = total - cur;
      if (chunk > cur) chunk = cur;
      memcpy(buf + cur, buf, chunk);
      cur += chunk;
    }
    buf[total] = '\0';
    StrBuf sb; sb.data = buf; sb.len = total; sb.cap = total + 1;
    return sb_to_val(&sb);
  }
  if (IS("str/pad-left") || IS("str/pad-right") || IS("str/pad-center")) {
    CHK_AC(2, 3); EXP_T(0, T_STR); EXP_T(1, T_INT);
    cstr pch = " "; uz plen = 1;
    if (argc == 3) {
      EXP_T(2, T_STR);
      if (SL(args[2]) == 0) RERR("%s: pad string must not be empty", name);
      pch = SS(args[2]); plen = SL(args[2]);
    }
    i64 w = A1I;
    uz slen = A0SL;
    if (w > 16777216LL) RERR("%s: width exceeds limit (16777216)", name);
    if (w <= (i64)slen) return args[0];
    uz need = (uz)w - slen;
    uz lneed = (name[8] == 'c') ? (need / 2) : (name[8] == 'l' ? need : 0);
    uz rneed = need - lneed;
    char *buf = (char *)xrealloc(NULL, (uz)w + 1);
    if (lneed > 0) {
      uz c0 = lneed < plen ? lneed : plen;
      memcpy(buf, pch, c0);
      uz cur = c0;
      while (cur < lneed) {
        uz chunk = lneed - cur;
        if (chunk > cur) chunk = cur;
        memcpy(buf + cur, buf, chunk);
        cur += chunk;
      }
    }
    memcpy(buf + lneed, A0S, slen);
    if (rneed > 0) {
      char *rp = buf + lneed + slen;
      uz c0 = rneed < plen ? rneed : plen;
      memcpy(rp, pch, c0);
      uz cur = c0;
      while (cur < rneed) {
        uz chunk = rneed - cur;
        if (chunk > cur) chunk = cur;
        memcpy(rp + cur, rp, chunk);
        cur += chunk;
      }
    }
    buf[w] = '\0';
    StrBuf sb; sb.data = buf; sb.len = (uz)w; sb.cap = (uz)w + 1;
    return sb_to_val(&sb);
  }
  FN("str/truncate") {
    CHK_AC(2, 3); EXP_T(0, T_STR); EXP_T(1, T_INT);
    cstr el = "..."; uz elen = 3;
    if (argc == 3) { EXP_T(2, T_STR); el = SS(args[2]); elen = SL(args[2]); }
    i64 m = A1I;
    if ((i64)A0SL <= m) return args[0];
    if (m <= 0) return mks("");
    if ((uz)m <= elen) return mk_str_n(el, (uz)m);
    SB(sb);
    sb_n(&sb, A0S, (uz)m - elen);
    sb_n(&sb, el, elen);
    return sb_to_val(&sb);
  }
  FN("str/reverse") {
    REQ1(T_STR);
    uz n = A0SL;
    char *buf = (char *)malloc(n + 1);
    FOR(i, n) buf[i] = A0S[n - 1 - i];
    buf[n] = '\0';
    Val *v = mk_str_n(buf, n); free(buf); return v;
  }
  FN("str/byte-at") {
    REQ2(T_STR, T_INT);
    i64 slen = (i64)A0SL, idx = A1I;
    if (idx < 0) idx += slen;
    if (idx < 0 || idx >= slen) RERR("str/byte-at: index out of bounds");
    return mki((u8)A0S[idx]);
  }
  FN("str/from-bytes") {
    REQ1(T_LIST);
    uz n = A0L.len;
    char *buf = (char *)malloc(n + 1);
    FOR(i, n) {
      Val *el = A0L.items[i];
      if (!expect_t("str/from-bytes", el, T_INT)) { free(buf); return V_NIL; }
      if (el->u.i < 1 || el->u.i > 255) { free(buf); RERR("str/from-bytes: byte value out of range (1..255)"); }
      buf[i] = (char)(u8)el->u.i;
    }
    buf[n] = '\0';
    Val *v = mk_str_n(buf, n); free(buf); return v;
  }
  FN("str/to-bytes") {
    REQ1(T_STR);
    return mkl_bytes_c((const u8 *)A0S, A0SL);
  }
  FN("str/template") {
    REQ2(T_STR, T_MAP);
    cstr s = A0S;
    uz len = A0SL, pos = 0;
    SB(sb);
    while (pos < len) {
      if (pos + 1 < len && s[pos] == '{' && s[pos + 1] == '{') {
        uz ks = pos + 2, ke = ks;
        int found_end = 0, has_brace = 0;
        while (ke + 1 < len) {
          if (s[ke] == '}' && s[ke + 1] == '}') { found_end = 1; break; }
          if (s[ke] == '{') has_brace = 1;
          ke++;
        }
        if (!found_end) {
          sb_n(&sb, s + pos, len - pos);
          break;
        }
        if (ke == ks) {
          sb_s(&sb, "{{");
          pos += 2;
          continue;
        }
        if (has_brace) {
          sb_c(&sb, '{');
          pos += 1;
          continue;
        }
        char *key = xstrdup_n(s + ks, ke - ks);
        int f = 0;
        Val *v = mget(args[1], key, &f);
        free(key);
        if (f) {
          char *vs = v2s(v, 0);
          if (g_err) { free(vs); free(sb.data); return V_NIL; }
          sb_s(&sb, vs);
          free(vs);
        } else {
          sb_n(&sb, s + pos, (ke + 2) - pos);
        }
        pos = ke + 2;
      } else {
        sb_c(&sb, s[pos++]);
      }
    }
    return sb_to_val(&sb);
  }
  FN("glob/match?") {
    REQ2(T_STR, T_STR);
    return mk_bool(glob_match_c(A0S, A0SL, A1S, A1SL));
  }
  FN("glob/filter") {
    REQ2(T_STR, T_LIST);
    Val *out = mkl();
    FOR(i, A1L.len) {
      Val *el = A1L.items[i];
      if (!expect_t("glob/filter", el, T_STR)) return V_NIL;
      if (glob_match_c(A0S, A0SL, SS(el), SL(el))) lpush(out, el);
    }
    return out;
  }
  FN("list/interleave") {
    REQ2(T_LIST, T_LIST);
    uz n = A0L.len < A1L.len ? A0L.len : A1L.len;
    Val *out = mkl();
    FOR(i, n) { lpush(out, A0L.items[i]); lpush(out, A1L.items[i]); }
    return out;
  }
  FN("list/frequencies-by") {
    REQ_FL();
    Val *out = mkm();
    FOR(i, A1L.len) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      char *k = v2s(r, 0);
      if (g_err) { free(k); return V_NIL; }
      int f = 0;
      Val *prev = mget(out, k, &f);
      mputi(out, k, f ? prev->u.i + 1 : 1);
      free(k);
    }
    return out;
  }
  FN("json/ptr") {
    CHK_AC(2, 3); EXP_T(1, T_STR);
    Val *def = argc == 3 ? args[2] : V_NIL;
    cstr ptr = A1S;
    uz plen = A1SL;
    if (plen == 0) return args[0];
    if (ptr[0] != '/') RERR("json/ptr: pointer must be empty or start with '/'");
    /* Validate the whole pointer before a missing key can return the default. */
    for (uz i = 1; i < plen; i++) {
      if (ptr[i] == '~' && (i + 1 == plen || (ptr[i + 1] != '0' && ptr[i + 1] != '1')))
        RERR("json/ptr: invalid escape (expected ~0 or ~1)");
    }
    Val *cur = args[0];
    uz pos = 1;
    for (;;) {
      uz st = pos;
      while (pos < plen && ptr[pos] != '/') pos++;
      SB(seg);
      for (uz i = st; i < pos; i++) {
        if (ptr[i] == '~') {
          sb_c(&seg, ptr[i + 1] == '1' ? '/' : '~');
          i++;
        } else {
          sb_c(&seg, ptr[i]);
        }
      }
      if (cur->type == T_MAP) {
        int f = 0;
        cur = mget(cur, seg.data, &f);
        free(seg.data);
        if (!f) return def;
      } else if (cur->type == T_LIST) {
        int ok_idx = 0;
        i64 idx = 0;
        if (seg.len == 1 && seg.data[0] == '0') {
          ok_idx = 1; idx = 0;
        } else if (seg.len > 0 && seg.data[0] >= '1' && seg.data[0] <= '9') {
          ok_idx = parse_int_exact(seg.data, seg.len, &idx);
        }
        free(seg.data);
        if (!ok_idx || idx < 0 || (u64)idx >= LL(cur)) return def;
        cur = LI(cur, idx);
      } else {
        free(seg.data);
        return def;
      }
      if (pos >= plen) break;
      pos++;
    }
    return cur;
  }

  /* Debug & Assertions */
  FN("assert") {
    CHK_AC(1, 2);
    if (is_truthy(args[0])) return V_TRUE;
    if (argc == 2) {
      char *m = v2s(args[1], 0);
      if (g_err) { free(m); return V_NIL; }
      Val *r = rerr("assertion failed: %s", m);
      free(m);
      return r;
    }
    RERR("assertion failed");
  }
  FN("assert-eq") {
    CHK_AC(2, 3);
    if (veq(args[0], args[1])) return V_TRUE;
    CHK_ERR();
    char *s1 = v2s(args[0], 1);
    if (g_err) { free(s1); return V_NIL; }
    char *s2 = v2s(args[1], 1);
    if (g_err) { free(s1); free(s2); return V_NIL; }
    Val *r;
    if (argc == 3) {
      char *m = v2s(args[2], 0);
      if (g_err) { free(s1); free(s2); free(m); return V_NIL; }
      r = rerr("assertion failed (%s): got=%s want=%s", m, s1, s2);
      free(m);
    } else {
      r = rerr("assertion failed: got=%s want=%s", s1, s2);
    }
    free(s1); free(s2);
    return r;
  }
  FN("dbg") {
    CHK_AC(1, 2);
    char *sr = v2s(args[0], 1);
    if (g_err) { free(sr); return V_NIL; }
    if (argc == 2) {
      char *lb = v2s(args[1], 0);
      if (g_err) { free(sr); free(lb); return V_NIL; }
      fprintf(stderr, "[%s] %s\n", lb, sr);
      free(lb);
    } else {
      fprintf(stderr, "%s\n", sr);
    }
    fflush(stderr);
    free(sr);
    return args[0];
  }

  return V_UNHANDLED;
}
