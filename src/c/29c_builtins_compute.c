/* @doc-c-module C99 PEG & Datalog Engines | Pure-core byte-oriented PEG grammar engine (peg/match, peg/parse) and stratified mini Datalog fixpoint solver (datalog/query). */
/* ---- Axis 6 Computation Models: Pure-Core PEG Grammar Engine & Mini Datalog ---- */

typedef struct {
  cstr tag;
  uz start;
  uz end;
} PegCap;

typedef struct {
  cstr fn;
  Val *gram;
  cstr txt;
  uz len;
  uz steps;
  PegCap *caps;
  uz cap_n;
  uz cap_cap;
} PegCtx;

static void peg_cap_push(PegCtx *ctx, cstr tag, uz s, uz e) {
  if (ctx->cap_n >= ctx->cap_cap) {
    ctx->cap_cap = ctx->cap_cap ? ctx->cap_cap * 2 : 16;
    ctx->caps = (PegCap *)xrealloc(ctx->caps, ctx->cap_cap * sizeof(PegCap));
  }
  ctx->caps[ctx->cap_n].tag = tag;
  ctx->caps[ctx->cap_n].start = s;
  ctx->caps[ctx->cap_n].end = e;
  ctx->cap_n++;
}

/* Returns: 1=match (*out_pos updated), 0=fail, -1=fatal error (g_err set) */
static int peg_eval_c(PegCtx *ctx, Val *pat, uz pos, int depth, uz *out_pos) {
  if (++ctx->steps > 50000U) {
    rerr("%s: step limit exceeded", ctx->fn);
    return -1;
  }
  if (depth > 128) {
    rerr("%s: recursion depth exceeded", ctx->fn);
    return -1;
  }
  if (pat->type == T_STR) {
    uz ll = SL(pat);
    if (pos + ll > ctx->len) return 0;
    if (ll > 0 && memcmp(ctx->txt + pos, SS(pat), ll) != 0) return 0;
    *out_pos = pos + ll;
    return 1;
  }
  if (pat->type != T_LIST || LL(pat) == 0 || LI(pat, 0)->type != T_STR) {
    rerr("%s: invalid pattern", ctx->fn);
    return -1;
  }
  cstr op = SS(LI(pat, 0));
  uz ln = LL(pat);
  if (STREQ(op, "lit")) {
    if (ln != 2 || LI(pat, 1)->type != T_STR) { rerr("%s: lit requires 1 string arg", ctx->fn); return -1; }
    return peg_eval_c(ctx, LI(pat, 1), pos, depth + 1, out_pos);
  }
  if (STREQ(op, "any")) {
    if (ln != 1) { rerr("%s: any takes no args", ctx->fn); return -1; }
    if (pos >= ctx->len) return 0;
    *out_pos = pos + 1;
    return 1;
  }
  if (STREQ(op, "range")) {
    if (ln != 3 || LI(pat, 1)->type != T_STR || LI(pat, 2)->type != T_STR ||
        SL(LI(pat, 1)) != 1 || SL(LI(pat, 2)) != 1) {
      rerr("%s: range requires two 1-byte strings (lo <= hi)", ctx->fn);
      return -1;
    }
    u8 lo = (u8)SS(LI(pat, 1))[0], hi = (u8)SS(LI(pat, 2))[0];
    if (lo > hi) { rerr("%s: range requires two 1-byte strings (lo <= hi)", ctx->fn); return -1; }
    if (pos >= ctx->len) return 0;
    u8 b = (u8)ctx->txt[pos];
    if (b >= lo && b <= hi) { *out_pos = pos + 1; return 1; }
    return 0;
  }
  if (STREQ(op, "class") || STREQ(op, "not-class")) {
    if (ln != 2 || LI(pat, 1)->type != T_STR) { rerr("%s: %s requires 1 string arg", ctx->fn, op); return -1; }
    if (pos >= ctx->len) return 0;
    cstr cs = SS(LI(pat, 1)); uz cl = SL(LI(pat, 1));
    int hit = 0;
    FOR(i, cl) { if (cs[i] == ctx->txt[pos]) { hit = 1; break; } }
    if ((op[0] == 'c' && hit) || (op[0] == 'n' && !hit)) { *out_pos = pos + 1; return 1; }
    return 0;
  }
  if (STREQ(op, "seq")) {
    uz saved_cap = ctx->cap_n, cur = pos;
    for (uz i = 1; i < ln; i++) {
      uz np = cur;
      int rc = peg_eval_c(ctx, LI(pat, i), cur, depth + 1, &np);
      if (rc < 0) return -1;
      if (rc == 0) { ctx->cap_n = saved_cap; return 0; }
      cur = np;
    }
    *out_pos = cur;
    return 1;
  }
  if (STREQ(op, "choice")) {
    uz saved_cap = ctx->cap_n;
    for (uz i = 1; i < ln; i++) {
      ctx->cap_n = saved_cap;
      uz np = pos;
      int rc = peg_eval_c(ctx, LI(pat, i), pos, depth + 1, &np);
      if (rc < 0) return -1;
      if (rc == 1) { *out_pos = np; return 1; }
    }
    ctx->cap_n = saved_cap;
    return 0;
  }
  if (STREQ(op, "star") || STREQ(op, "plus")) {
    if (ln != 2) { rerr("%s: %s requires 1 pattern arg", ctx->fn, op); return -1; }
    Val *sub = LI(pat, 1);
    uz cap0 = ctx->cap_n, cur = pos, cnt = 0;
    for (;;) {
      uz icap = ctx->cap_n, np = cur;
      int rc = peg_eval_c(ctx, sub, cur, depth + 1, &np);
      if (rc < 0) return -1;
      if (rc == 0) { ctx->cap_n = icap; break; }
      cnt++;
      if (np == cur) break;
      cur = np;
    }
    if (op[0] == 'p' && cnt == 0) { ctx->cap_n = cap0; return 0; }
    *out_pos = cur;
    return 1;
  }
  if (STREQ(op, "opt")) {
    if (ln != 2) { rerr("%s: opt requires 1 pattern arg", ctx->fn); return -1; }
    uz saved_cap = ctx->cap_n, np = pos;
    int rc = peg_eval_c(ctx, LI(pat, 1), pos, depth + 1, &np);
    if (rc < 0) return -1;
    if (rc == 1) { *out_pos = np; return 1; }
    ctx->cap_n = saved_cap;
    *out_pos = pos;
    return 1;
  }
  if (STREQ(op, "not") || STREQ(op, "and")) {
    if (ln != 2) { rerr("%s: %s requires 1 pattern arg", ctx->fn, op); return -1; }
    uz saved_cap = ctx->cap_n, np = pos;
    int rc = peg_eval_c(ctx, LI(pat, 1), pos, depth + 1, &np);
    if (rc < 0) return -1;
    ctx->cap_n = saved_cap;
    *out_pos = pos;
    return (op[0] == 'n') ? (rc == 0 ? 1 : 0) : (rc == 1 ? 1 : 0);
  }
  if (STREQ(op, "ref")) {
    if (ln != 2 || LI(pat, 1)->type != T_STR) { rerr("%s: ref requires 1 rule name string", ctx->fn); return -1; }
    cstr rn = SS(LI(pat, 1));
    int found = 0;
    Val *rp = mget(ctx->gram, rn, &found);
    if (!found) { rerr("%s: unknown rule '%s'", ctx->fn, rn); return -1; }
    return peg_eval_c(ctx, rp, pos, depth + 1, out_pos);
  }
  if (STREQ(op, "cap")) {
    if (ln != 3 || LI(pat, 1)->type != T_STR) { rerr("%s: cap requires tag string and 1 pattern arg", ctx->fn); return -1; }
    cstr tag = SS(LI(pat, 1));
    uz ci = ctx->cap_n;
    peg_cap_push(ctx, tag, pos, pos);
    uz np = pos;
    int rc = peg_eval_c(ctx, LI(pat, 2), pos, depth + 1, &np);
    if (rc < 0) return -1;
    if (rc == 0) { ctx->cap_n = ci; return 0; }
    ctx->caps[ci].end = np;
    *out_pos = np;
    return 1;
  }
  rerr("%s: unknown pattern op '%s'", ctx->fn, op);
  return -1;
}

/* ---- Mini Datalog Engine (C99) ---- */
static int dl_is_scalar_c(Val *v) {
  return v->type == T_STR || v->type == T_INT || v->type == T_BOOL || v->type == T_NIL;
}

static int dl_is_var_c(Val *v) {
  return v->type == T_STR && SL(v) >= 1 && SS(v)[0] == '?';
}

static int dl_valid_pred_c(Val *v, int allow_cmp) {
  if (v->type != T_STR || SL(v) == 0 || SS(v)[0] == '?') return 0;
  if (!allow_cmp && (STREQ(SS(v), "=") || STREQ(SS(v), "!="))) return 0;
  return 1;
}

static char *dl_tuple_key_c(Val *tup, uz *out_len) {
  SB(sb);
  FOR(i, LL(tup)) {
    if (i > 0) sb_c(&sb, '|');
    Val *v = LI(tup, i);
    if (v->type == T_NIL) {
      sb_c(&sb, 'N');
    } else if (v->type == T_BOOL) {
      sb_s(&sb, v->u.b ? "B1" : "B0");
    } else if (v->type == T_INT) {
      char nb[32]; snprintf(nb, sizeof(nb), "I%lld", (long long)v->u.i);
      sb_s(&sb, nb);
    } else {
      char nb[32]; snprintf(nb, sizeof(nb), "S%zu:", SL(v));
      sb_s(&sb, nb);
      sb_n(&sb, SS(v), SL(v));
    }
  }
  *out_len = sb.len;
  return sb_take(&sb);
}

typedef struct {
  char **keys;
  uz *klens;
  u64 *hashes;
  uz cap;
  uz count;
} DlSet;

static u64 dl_hash_bytes(const char *s, uz n) {
  u64 h = UINT64_C(14695981039346656037);
  FOR(i, n) { h ^= (u8)s[i]; h *= UINT64_C(1099511628211); }
  return h ? h : 1;
}

static void dl_set_init(DlSet *s, uz cap) {
  s->cap = cap; s->count = 0;
  s->keys = (char **)xcalloc(cap, sizeof(char *));
  s->klens = (uz *)xcalloc(cap, sizeof(uz));
  s->hashes = (u64 *)xcalloc(cap, sizeof(u64));
}

static void dl_set_free(DlSet *s) {
  FOR(i, s->cap) free(s->keys[i]);
  free(s->keys); free(s->klens); free(s->hashes);
}

static int dl_set_has(const DlSet *s, const char *k, uz kl, u64 h) {
  uz mask = s->cap - 1, idx = (uz)h & mask;
  while (s->keys[idx]) {
    if (s->hashes[idx] == h && s->klens[idx] == kl && memcmp(s->keys[idx], k, kl) == 0) return 1;
    idx = (idx + 1) & mask;
  }
  return 0;
}

static void dl_set_grow(DlSet *s) {
  uz ncap = s->cap * 2;
  DlSet ns; dl_set_init(&ns, ncap);
  uz mask = ncap - 1;
  FOR(i, s->cap) {
    if (!s->keys[i]) continue;
    uz idx = (uz)s->hashes[i] & mask;
    while (ns.keys[idx]) idx = (idx + 1) & mask;
    ns.keys[idx] = s->keys[i];
    ns.klens[idx] = s->klens[i];
    ns.hashes[idx] = s->hashes[i];
    ns.count++;
  }
  free(s->keys); free(s->klens); free(s->hashes);
  *s = ns;
}

/* Takes ownership of heap-allocated k if inserted; frees k if duplicate. Returns 1 if newly inserted. */
static int dl_set_add_take(DlSet *s, char *k, uz kl, u64 h) {
  if ((s->count + 1) * 2 >= s->cap) dl_set_grow(s);
  uz mask = s->cap - 1, idx = (uz)h & mask;
  while (s->keys[idx]) {
    if (s->hashes[idx] == h && s->klens[idx] == kl && memcmp(s->keys[idx], k, kl) == 0) {
      free(k); return 0;
    }
    idx = (idx + 1) & mask;
  }
  s->keys[idx] = k; s->klens[idx] = kl; s->hashes[idx] = h; s->count++;
  return 1;
}

typedef struct { cstr k; Val *v; } DlBind;

typedef struct {
  Val **facts;
  uz fact_n, fact_cap, round_n;
  DlSet seen;
  Val **nf;
  uz nf_n, nf_cap;
  DlSet nseen;
  DlBind *env;
  uz env_n, env_cap;
} DlCtx;

static Val *dl_env_get(const DlCtx *c, cstr vn) {
  for (uz i = c->env_n; i > 0; i--) {
    if (STREQ(c->env[i - 1].k, vn)) return c->env[i - 1].v;
  }
  return NULL;
}

static void dl_env_push(DlCtx *c, cstr vn, Val *val) {
  if (c->env_n >= c->env_cap) {
    c->env_cap = c->env_cap ? c->env_cap * 2 : 32;
    c->env = (DlBind *)xrealloc(c->env, c->env_cap * sizeof(DlBind));
  }
  c->env[c->env_n].k = vn; c->env[c->env_n].v = val; c->env_n++;
}

static int dl_match_body_c(DlCtx *c, Val *body, Val *head, uz ai) {
  if (ai >= LL(body)) {
    Val *ht = mkl();
    FOR(i, LL(head)) {
      Val *el = LI(head, i);
      if (i > 0 && dl_is_var_c(el)) {
        Val *bv = dl_env_get(c, SS(el));
        if (!bv) { rerr("datalog/query: unbound variable '%s'", SS(el)); return -1; }
        lpush(ht, bv);
      } else {
        lpush(ht, el);
      }
    }
    uz kl = 0; char *k = dl_tuple_key_c(ht, &kl); u64 h = dl_hash_bytes(k, kl);
    if (dl_set_has(&c->seen, k, kl, h) || dl_set_has(&c->nseen, k, kl, h)) {
      free(k); return 0;
    }
    if (c->fact_n + c->nf_n >= 10000U) {
      free(k); rerr("datalog/query: fact limit exceeded"); return -1;
    }
    dl_set_add_take(&c->nseen, k, kl, h);
    if (c->nf_n >= c->nf_cap) {
      c->nf_cap = c->nf_cap ? c->nf_cap * 2 : 32;
      c->nf = (Val **)xrealloc(c->nf, c->nf_cap * sizeof(Val *));
    }
    c->nf[c->nf_n++] = ht;
    return 0;
  }

  Val *at = LI(body, ai);
  cstr pred = SS(LI(at, 0));
  uz an = LL(at);
  if (STREQ(pred, "=") || STREQ(pred, "!=")) {
    Val *t1 = LI(at, 1), *t2 = LI(at, 2);
    int b1 = 1, b2 = 1;
    Val *v1 = t1, *v2 = t2;
    if (dl_is_var_c(t1)) { v1 = dl_env_get(c, SS(t1)); if (!v1) b1 = 0; }
    if (dl_is_var_c(t2)) { v2 = dl_env_get(c, SS(t2)); if (!v2) b2 = 0; }
    if (pred[0] == '!') {
      if (!b1) { rerr("datalog/query: unbound variable '%s'", SS(t1)); return -1; }
      if (!b2) { rerr("datalog/query: unbound variable '%s'", SS(t2)); return -1; }
      if (!veq(v1, v2)) return dl_match_body_c(c, body, head, ai + 1);
      return 0;
    }
    if (!b1 && !b2) { rerr("datalog/query: unbound variable '%s'", SS(t1)); return -1; }
    if (!b1) {
      uz sv = c->env_n; dl_env_push(c, SS(t1), v2);
      int rc = dl_match_body_c(c, body, head, ai + 1);
      c->env_n = sv; return rc;
    }
    if (!b2) {
      uz sv = c->env_n; dl_env_push(c, SS(t2), v1);
      int rc = dl_match_body_c(c, body, head, ai + 1);
      c->env_n = sv; return rc;
    }
    if (veq(v1, v2)) return dl_match_body_c(c, body, head, ai + 1);
    return 0;
  }

  FOR(fi, c->round_n) {
    Val *ft = c->facts[fi];
    if (LL(ft) != an || !STREQ(SS(LI(ft, 0)), pred)) continue;
    uz sv = c->env_n;
    int ok = 1;
    for (uz ti = 1; ti < an; ti++) {
      Val *ae = LI(at, ti), *fe = LI(ft, ti);
      if (dl_is_var_c(ae)) {
        Val *bv = dl_env_get(c, SS(ae));
        if (bv) { if (!veq(bv, fe)) { ok = 0; break; } }
        else dl_env_push(c, SS(ae), fe);
      } else {
        if (!veq(ae, fe)) { ok = 0; break; }
      }
    }
    if (ok) {
      int rc = dl_match_body_c(c, body, head, ai + 1);
      c->env_n = sv;
      if (rc < 0) return -1;
    } else {
      c->env_n = sv;
    }
  }
  return 0;
}

static int dl_type_rank_c(ValType t) {
  switch (t) { case T_NIL: return 0; case T_BOOL: return 1; case T_INT: return 2; case T_STR: return 3; default: return 4; }
}

static int dl_qsort_cmp_c(const void *pa, const void *pb) {
  Val *a = *(Val * const *)pa;
  Val *b = *(Val * const *)pb;
  uz n1 = LL(a), n2 = LL(b), m = n1 < n2 ? n1 : n2;
  FOR(i, m) {
    Val *ea = LI(a, i), *eb = LI(b, i);
    if (ea->type != eb->type) {
      int ra = dl_type_rank_c(ea->type), rb = dl_type_rank_c(eb->type);
      return ra < rb ? -1 : 1;
    }
    if (ea->type == T_BOOL) {
      if (ea->u.b != eb->u.b) return ea->u.b < eb->u.b ? -1 : 1;
    } else if (ea->type == T_INT) {
      if (ea->u.i != eb->u.i) return ea->u.i < eb->u.i ? -1 : 1;
    } else if (ea->type == T_STR) {
      uz la = SL(ea), lb = SL(eb), lm = la < lb ? la : lb;
      int cm = lm ? memcmp(SS(ea), SS(eb), lm) : 0;
      if (cm != 0) return cm < 0 ? -1 : 1;
      if (la != lb) return la < lb ? -1 : 1;
    }
  }
  return n1 < n2 ? -1 : (n1 > n2 ? 1 : 0);
}

static Val *call_builtin_compute(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  if (STREQ(name, "peg/match") || STREQ(name, "peg/parse")) {
    CHK_AC(3, 3);
    EXP_T(0, T_MAP); EXP_T(1, T_STR); EXP_T(2, T_STR);
    int found = 0;
    Val *root = mget(args[0], A1S, &found);
    if (!found) RERR("%s: unknown rule '%s'", name, A1S);
    PegCtx ctx;
    ctx.fn = name; ctx.gram = args[0]; ctx.txt = SS(args[2]); ctx.len = SL(args[2]);
    ctx.steps = 0; ctx.caps = NULL; ctx.cap_n = 0; ctx.cap_cap = 0;
    uz end_pos = 0;
    int rc = peg_eval_c(&ctx, root, 0, 0, &end_pos);
    if (rc < 0) { free(ctx.caps); return V_NIL; }
    Val *res = mkm();
    int is_match = (STREQ(name, "peg/match"));
    if (rc == 1 && (is_match || end_pos == ctx.len)) {
      mput(res, "ok", V_TRUE);
      mputi(res, "end", (i64)end_pos);
      mput(res, "match", mk_str_n(ctx.txt, end_pos));
      mput(res, "rest", mk_str_n(ctx.txt + end_pos, ctx.len - end_pos));
      Val *cl = mkl();
      FOR(i, ctx.cap_n) {
        Val *cm = mkm();
        mputs(cm, "tag", ctx.caps[i].tag);
        mput(cm, "text", mk_str_n(ctx.txt + ctx.caps[i].start, ctx.caps[i].end - ctx.caps[i].start));
        mputi(cm, "start", (i64)ctx.caps[i].start);
        mputi(cm, "end", (i64)ctx.caps[i].end);
        lpush(cl, cm);
      }
      mput(res, "captures", cl);
    } else if (rc == 1) {
      mput(res, "ok", V_FALSE);
      mputi(res, "end", (i64)end_pos);
      mput(res, "match", mk_str_n(ctx.txt, end_pos));
      mput(res, "rest", mk_str_n(ctx.txt + end_pos, ctx.len - end_pos));
      mput(res, "captures", mkl());
    } else {
      mput(res, "ok", V_FALSE);
      mputi(res, "end", 0);
      mputs(res, "match", "");
      mput(res, "rest", args[2]);
      mput(res, "captures", mkl());
    }
    free(ctx.caps);
    return res;
  }
  FN("datalog/query") {
    CHK_AC(3, 4);
    EXP_T(0, T_LIST); EXP_T(1, T_LIST); EXP_T(2, T_LIST);
    i64 max_iters = 256;
    if (argc == 4) {
      EXP_T(3, T_INT);
      max_iters = args[3]->u.i;
      if (max_iters < 1 || max_iters > 4096) RERR("datalog/query: max_iters must be in 1..4096");
    }
    Val *goal = args[2];
    if (LL(goal) == 0 || !dl_valid_pred_c(LI(goal, 0), 0)) RERR("datalog/query: invalid goal tuple");
    for (uz i = 1; i < LL(goal); i++) {
      if (!dl_is_scalar_c(LI(goal, i))) RERR("datalog/query: tuple elements must be scalar (str, int, bool, nil)");
    }
    DlCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    dl_set_init(&ctx.seen, 64);
    /* Validate and load initial facts */
    FOR(fi, LL(args[0])) {
      Val *ft = LI(args[0], fi);
      if (ft->type != T_LIST || LL(ft) == 0 || !dl_valid_pred_c(LI(ft, 0), 0)) {
        dl_set_free(&ctx.seen); free(ctx.facts);
        RERR("datalog/query: invalid fact tuple");
      }
      for (uz i = 1; i < LL(ft); i++) {
        if (!dl_is_scalar_c(LI(ft, i))) {
          dl_set_free(&ctx.seen); free(ctx.facts);
          RERR("datalog/query: tuple elements must be scalar (str, int, bool, nil)");
        }
      }
      uz kl = 0; char *k = dl_tuple_key_c(ft, &kl); u64 h = dl_hash_bytes(k, kl);
      if (!dl_set_has(&ctx.seen, k, kl, h)) {
        if (ctx.fact_n >= 10000U) {
          free(k); dl_set_free(&ctx.seen); free(ctx.facts);
          RERR("datalog/query: fact limit exceeded");
        }
        dl_set_add_take(&ctx.seen, k, kl, h);
        if (ctx.fact_n >= ctx.fact_cap) {
          ctx.fact_cap = ctx.fact_cap ? ctx.fact_cap * 2 : 32;
          ctx.facts = (Val **)xrealloc(ctx.facts, ctx.fact_cap * sizeof(Val *));
        }
        ctx.facts[ctx.fact_n++] = ft;
      } else {
        free(k);
      }
    }
    /* Validate rules up front */
    uz rn = LL(args[1]);
    Val **rheads = rn ? (Val **)malloc(rn * sizeof(Val *)) : NULL;
    Val **rbodies = rn ? (Val **)malloc(rn * sizeof(Val *)) : NULL;
    if (rn && (!rheads || !rbodies)) abort();
    FOR(ri, rn) {
      Val *rm = LI(args[1], ri);
      if (rm->type != T_MAP) { dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: invalid rule"); }
      int fh = 0, fb = 0;
      Val *rh = mget(rm, "head", &fh), *rb = mget(rm, "body", &fb);
      if (!fh || !fb || rh->type != T_LIST || LL(rh) == 0 || !dl_valid_pred_c(LI(rh, 0), 0) || rb->type != T_LIST) {
        dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: invalid rule");
      }
      for (uz i = 1; i < LL(rh); i++) {
        if (!dl_is_scalar_c(LI(rh, i))) { dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: tuple elements must be scalar (str, int, bool, nil)"); }
      }
      FOR(bi, LL(rb)) {
        Val *ba = LI(rb, bi);
        if (ba->type != T_LIST || LL(ba) == 0 || !dl_valid_pred_c(LI(ba, 0), 1)) {
          dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: invalid rule");
        }
        cstr bp = SS(LI(ba, 0));
        if ((STREQ(bp, "=") || STREQ(bp, "!=")) && LL(ba) != 3) {
          dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: '=' and '!=' require 2 arguments");
        }
        for (uz i = 1; i < LL(ba); i++) {
          if (!dl_is_scalar_c(LI(ba, i))) { dl_set_free(&ctx.seen); free(ctx.facts); free(rheads); free(rbodies); RERR("datalog/query: tuple elements must be scalar (str, int, bool, nil)"); }
        }
      }
      rheads[ri] = rh; rbodies[ri] = rb;
    }
    /* Fixed-point evaluation rounds */
    i64 iters = 0;
    for (;;) {
      dl_set_init(&ctx.nseen, 32);
      ctx.nf_n = 0;
      ctx.round_n = ctx.fact_n;
      int err = 0;
      FOR(ri, rn) {
        ctx.env_n = 0;
        if (dl_match_body_c(&ctx, rbodies[ri], rheads[ri], 0) < 0) { err = 1; break; }
      }
      dl_set_free(&ctx.nseen);
      if (err) {
        dl_set_free(&ctx.seen); free(ctx.facts); free(ctx.nf); free(ctx.env); free(rheads); free(rbodies);
        return V_NIL;
      }
      if (ctx.nf_n == 0) break;
      iters++;
      if (iters > max_iters) {
        dl_set_free(&ctx.seen); free(ctx.facts); free(ctx.nf); free(ctx.env); free(rheads); free(rbodies);
        RERR("datalog/query: max iterations exceeded");
      }
      FOR(ni, ctx.nf_n) {
        Val *nt = ctx.nf[ni];
        uz kl = 0; char *k = dl_tuple_key_c(nt, &kl); u64 h = dl_hash_bytes(k, kl);
        dl_set_add_take(&ctx.seen, k, kl, h);
        if (ctx.fact_n >= ctx.fact_cap) {
          ctx.fact_cap = ctx.fact_cap ? ctx.fact_cap * 2 : 32;
          ctx.facts = (Val **)xrealloc(ctx.facts, ctx.fact_cap * sizeof(Val *));
        }
        ctx.facts[ctx.fact_n++] = nt;
      }
    }
    /* Match goal */
    Val **matches = NULL; uz mn = 0, mcap = 0;
    cstr gpred = SS(LI(goal, 0)); uz gn = LL(goal);
    FOR(fi, ctx.fact_n) {
      Val *ft = ctx.facts[fi];
      if (LL(ft) != gn || !STREQ(SS(LI(ft, 0)), gpred)) continue;
      ctx.env_n = 0;
      int ok = 1;
      for (uz ti = 1; ti < gn; ti++) {
        Val *ge = LI(goal, ti), *fe = LI(ft, ti);
        if (dl_is_var_c(ge)) {
          Val *bv = dl_env_get(&ctx, SS(ge));
          if (bv) { if (!veq(bv, fe)) { ok = 0; break; } }
          else dl_env_push(&ctx, SS(ge), fe);
        } else {
          if (!veq(ge, fe)) { ok = 0; break; }
        }
      }
      if (ok) {
        if (mn >= mcap) {
          mcap = mcap ? mcap * 2 : 16;
          matches = (Val **)xrealloc(matches, mcap * sizeof(Val *));
        }
        matches[mn++] = ft;
      }
    }
    if (mn > 1) qsort(matches, mn, sizeof(Val *), dl_qsort_cmp_c);
    Val *out = mkl();
    FOR(i, mn) lpush(out, matches[i]);
    free(matches);
    dl_set_free(&ctx.seen); free(ctx.facts); free(ctx.nf); free(ctx.env); free(rheads); free(rbodies);
    return out;
  }

  return V_UNHANDLED;
}
