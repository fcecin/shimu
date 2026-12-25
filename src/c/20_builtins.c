/* @doc-c-module C99 Core Builtins & I/O | Core arithmetic, comparisons, strings, lists, maps, JSON, filesystem, environment, and runtime introspection builtins. */
/* ---- Forward Declarations ------------------------------------------------ */
static Val *eval_node(Val *node, Env *env);
static Val *eval_program_in(cstr src, Env *env);
static Val *callv(Val *callee, Val **args, uz argc, Env *env);
static Val *callv_direct(Val *callee, Val **args, uz argc, Env *env);
static Val *macroexpand_form(Val *form, Env *env);
static char *read_stream_all(FILE *f);
static char *read_stream_all_env(FILE *f, Env *env);
static int emit_json_ok(Val *v);
static void emit_json_err(cstr msg);
#if defined(__wasm__)
__attribute__((import_module("shimu"), import_name("call")))
extern int shimu_host_call(const char *port, uz plen, const char *cmd, uz clen,
                           const char *arg_json, uz alen,
                           char **out_ptr_slot, uz *out_len_slot);
#endif

static int check_argc(cstr name, uz argc, uz min_a, int max_a) {
  if (argc < min_a) { rerr("%s: expected at least %zu args, got %zu", name, min_a, argc); return 0; }
  if (max_a >= 0 && argc > (uz)max_a) { rerr("%s: expected at most %d args, got %zu", name, max_a, argc); return 0; }
  return 1;
}

static int expect_t(cstr name, Val *v, ValType t) {
  if (v->type != t) {
    rerr("%s: type mismatch (expected %s, got %s)", name, val_type_name(t), val_type_name(v->type));
    return 0;
  }
  return 1;
}

static FILE *fopen_eintr_c(cstr path, cstr mode, Env *env) {
  for (;;) {
    if (env && g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) return NULL;
    }
    errno = 0;
    FILE *f = fopen(path, mode);
    if (f) return f;
    if (errno == EINTR) continue;
    return NULL;
  }
}

static int req1(cstr nm, Val **a, uz ac, ValType t0) {
  return check_argc(nm, ac, 1, 1) && expect_t(nm, a[0], t0);
}
static int req2(cstr nm, Val **a, uz ac, ValType t0, ValType t1) {
  return check_argc(nm, ac, 2, 2) && expect_t(nm, a[0], t0) && expect_t(nm, a[1], t1);
}
static int req1_cap(cstr nm, cstr cap, Val **a, uz ac, ValType t0) {
  return check_argc(nm, ac, 1, 1) && require_cap(cap) && expect_t(nm, a[0], t0);
}
static int req2_cap(cstr nm, cstr cap, Val **a, uz ac, ValType t0, ValType t1) {
  return check_argc(nm, ac, 2, 2) && require_cap(cap) && expect_t(nm, a[0], t0) && expect_t(nm, a[1], t1);
}
static int req1_fs_r(cstr nm, Val **a, uz ac) {
  return req1_cap(nm, "fs-read", a, ac, T_STR) && require_fs_root_c(SS(a[0]), 1);
}
static int req1_bcap(cstr nm, cstr cap, Val **a, uz ac, ValType t0) {
  return check_argc(nm, ac, 1, 1) && req_bcap(cap) && expect_t(nm, a[0], t0);
}
static int req_fn(cstr nm, Val *v) {
  if (v->type != T_FN && v->type != T_PRIM) {
    rerr("%s: type mismatch (expected fn, got %s)", nm, val_type_name(v->type));
    return 0;
  }
  return 1;
}
static int req2_fl(cstr nm, Val **a, uz ac) {
  return check_argc(nm, ac, 2, 2) && req_fn(nm, a[0]) && expect_t(nm, a[1], T_LIST);
}
#define IS(s)         (strcmp(name, (s)) == 0)
#define FN(s)         if (IS(s))
#define REQ1(t)       do { if (!req1(name, args, argc, (t))) return V_NIL; } while (0)
#define REQ2(a, b)    do { if (!req2(name, args, argc, (a), (b))) return V_NIL; } while (0)
#define REQ_FL()      do { if (!req2_fl(name, args, argc)) return V_NIL; } while (0)
#define REQ_FSR()     do { if (!req1_fs_r(name, args, argc)) return V_NIL; } while (0)
#define REQ_BCAP(c,t) do { if (!req1_bcap(name, (c), args, argc, (t))) return V_NIL; } while (0)
#define REQ_CAP1(c,t) do { if (!req1_cap(name, (c), args, argc, (t))) return V_NIL; } while (0)
#define A0S           (args[0]->u.str.s)
#define A0SL          (args[0]->u.str.len)
#define A1S           (args[1]->u.str.s)
#define A1SL          (args[1]->u.str.len)
#define A0L           (list_ensure_items_c(args[0])->u.list)
#define A1L           (list_ensure_items_c(args[1])->u.list)
#define A0I           (args[0]->u.i)
#define A1I           (args[1]->u.i)
#define A0M           (args[0]->u.map)
#define A1M           (args[1]->u.map)
#define CHK_AC(lo,hi) do { if (!check_argc(name, argc, (lo), (hi))) return V_NIL; } while (0)
#define EXP_T(i, t)   do { if (!expect_t(name, args[(i)], (t))) return V_NIL; } while (0)
#define REQ_FN(i)     do { if (!req_fn(name, args[(i)])) return V_NIL; } while (0)

static int val_cmp_ordered(cstr fn, Val *a, Val *b, int *out_cmp) {
  if (a->type == T_INT && b->type == T_INT) {
    *out_cmp = (a->u.i < b->u.i) ? -1 : (a->u.i > b->u.i) ? 1 : 0;
    return 1;
  }
  if (a->type == T_STR && b->type == T_STR) {
    uz m = SL(a) < SL(b) ? SL(a) : SL(b);
    int c = m ? memcmp(SS(a), SS(b), m) : 0;
    if (c == 0) c = (SL(a) < SL(b)) ? -1 : (SL(a) > SL(b)) ? 1 : 0;
    *out_cmp = (c < 0) ? -1 : (c > 0) ? 1 : 0;
    return 1;
  }
  rerr("%s: cannot compare %s and %s (expected two ints or two strs)", fn, val_type_name(a->type), val_type_name(b->type));
  return 0;
}

static int cmp_val_str_ptr(const void *pa, const void *pb) {
  const Val *a = *(const Val *const *)pa;
  const Val *b = *(const Val *const *)pb;
  return strcmp(SS(a), SS(b));
}

static inline cstr val_as_key_c(Val *v, char **owned) {
  if (v->type == T_STR) { *owned = NULL; return SS(v); }
  *owned = v2s(v, 0);
  return *owned;
}

/* ---- Hot Builtin O(1) Switch Dispatcher ---------------------------------- */
static Val *call_builtin_fast(u8 pid, cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  switch (pid) {
    case PRIM_ADD: {
      u64 acc = 0;
      FOR(i, argc) {
        if (!expect_t("+", args[i], T_INT)) return V_NIL;
        acc += (u64)args[i]->u.i;
      }
      return mki((i64)acc);
    }
    case PRIM_SUB: {
      if (!check_argc("-", argc, 1, -1) || !expect_t("-", args[0], T_INT)) return V_NIL;
      if (argc == 1) {
        if (A0I == LLONG_MIN) RERR("-: integer overflow");
        return mki(-A0I);
      }
      u64 acc = (u64)A0I;
      for (uz i = 1; i < argc; i++) {
        if (!expect_t("-", args[i], T_INT)) return V_NIL;
        acc -= (u64)args[i]->u.i;
      }
      return mki((i64)acc);
    }
    case PRIM_MUL: {
      u64 acc = 1;
      FOR(i, argc) {
        if (!expect_t("*", args[i], T_INT)) return V_NIL;
        acc *= (u64)args[i]->u.i;
      }
      return mki((i64)acc);
    }
    case PRIM_DIV:
    case PRIM_MOD: {
      CHK_AC(2, 2);
      if (!expect_t(name, args[0], T_INT) || !expect_t(name, args[1], T_INT)) return V_NIL;
      if (A1I == 0) RERR("%s: %s by zero", name, pid == PRIM_DIV ? "division" : "modulo");
      if (A0I == LLONG_MIN && A1I == -1) RERR("%s: integer overflow", name);
      return mki(pid == PRIM_DIV ? (A0I / A1I) : (A0I % A1I));
    }
    case PRIM_MIN:
    case PRIM_MAX: {
      CHK_AC(1, -1); EXP_T(0, T_INT);
      i64 acc = A0I;
      int is_min = (pid == PRIM_MIN);
      for (uz i = 1; i < argc; i++) {
        if (!expect_t(name, args[i], T_INT)) return V_NIL;
        if (is_min ? (args[i]->u.i < acc) : (args[i]->u.i > acc)) acc = args[i]->u.i;
      }
      return mki(acc);
    }
    case PRIM_EQ: {
      if (!check_argc("=", argc, 2, -1)) return V_NIL;
      for (uz i = 0; i + 1 < argc; i++) {
        int eq = veq(args[i], args[i + 1]);
        if (g_err) return V_NIL;
        if (!eq) return V_FALSE;
      }
      return V_TRUE;
    }
    case PRIM_NEQ: {
      if (!check_argc("!=", argc, 2, 2)) return V_NIL;
      int eq = veq(args[0], args[1]);
      return g_err ? V_NIL : mk_bool(!eq);
    }
    case PRIM_LT:
    case PRIM_LE:
    case PRIM_GT:
    case PRIM_GE: {
      CHK_AC(2, -1);
      ValType t0 = args[0]->type;
      if (t0 == T_INT && argc == 2 && args[1]->type == T_INT) {
        i64 a = args[0]->u.i, b = args[1]->u.i;
        if (pid == PRIM_LT) return mk_bool(a < b);
        if (pid == PRIM_LE) return mk_bool(a <= b);
        if (pid == PRIM_GT) return mk_bool(a > b);
        return mk_bool(a >= b);
      }
      if (t0 != T_INT && t0 != T_STR) {
        int dummy = 0;
        val_cmp_ordered(name, args[0], args[1], &dummy);
        return V_NIL;
      }
      for (uz i = 1; i < argc; i++) {
        if (args[i]->type != t0) {
          int dummy = 0;
          val_cmp_ordered(name, args[0], args[i], &dummy);
          return V_NIL;
        }
      }
      for (uz i = 0; i + 1 < argc; i++) {
        int cmp = 0;
        if (!val_cmp_ordered(name, args[i], args[i + 1], &cmp)) return V_NIL;
        int step = (pid == PRIM_LT) ? (cmp < 0) : (pid == PRIM_LE) ? (cmp <= 0) : (pid == PRIM_GT) ? (cmp > 0) : (cmp >= 0);
        if (!step) return V_FALSE;
      }
      return V_TRUE;
    }
    case PRIM_NOT:
      if (!check_argc("not", argc, 1, 1)) return V_NIL;
      return mk_bool(!is_truthy(args[0]));
    case PRIM_TYPE:
      if (!check_argc("type", argc, 1, 1)) return V_NIL;
      return mks(val_type_name(args[0]->type));
    case PRIM_NIL_P:  CHK_AC(1, 1); return mk_bool(args[0]->type == T_NIL);
    case PRIM_BOOL_P: CHK_AC(1, 1); return mk_bool(args[0]->type == T_BOOL);
    case PRIM_INT_P:  CHK_AC(1, 1); return mk_bool(args[0]->type == T_INT);
    case PRIM_STR_P:  CHK_AC(1, 1); return mk_bool(args[0]->type == T_STR);
    case PRIM_SYM_P:  CHK_AC(1, 1); return mk_bool(args[0]->type == T_SYM);
    case PRIM_LIST_P: CHK_AC(1, 1); return mk_bool(args[0]->type == T_LIST);
    case PRIM_MAP_P:  CHK_AC(1, 1); return mk_bool(args[0]->type == T_MAP);
    case PRIM_FN_P:   CHK_AC(1, 1); return mk_bool(args[0]->type == T_FN || args[0]->type == T_PRIM);
    case PRIM_TO_STR: {
      if (!check_argc("to-str", argc, 1, 1)) return V_NIL;
      if (args[0]->type == T_STR) return args[0];
      char *s = v2s(args[0], 0);
      if (g_err) { free(s); return V_NIL; }
      Val *v = mks(s); free(s); return v;
    }
    case PRIM_TO_INT: {
      if (!check_argc("to-int", argc, 1, 2)) return V_NIL;
      if (argc == 2) {
        if (!expect_t("to-int", args[0], T_STR) || !expect_t("to-int radix", args[1], T_INT)) return V_NIL;
        i64 rad = A1I;
        if (rad < 2 || rad > 36) RERR("to-int: radix must be between 2 and 36");
        cstr s = A0S;
        uz len = A0SL;
        while (len > 0 && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) { s++; len--; }
        while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\n' || s[len - 1] == '\r')) len--;
        int neg = 0;
        if (len > 0 && (*s == '-' || *s == '+')) { neg = (*s == '-'); s++; len--; }
        if (len == 0) RERR("to-int: cannot parse '%s' in radix %lld", A0S, rad);
        u64 base = (u64)rad, acc = 0;
        u64 lim = neg ? ((u64)LLONG_MAX + 1u) : (u64)LLONG_MAX;
        FOR(i, len) {
          u8 c = (u8)s[i];
          int d = (c >= '0' && c <= '9') ? (c - '0') :
              (c >= 'a' && c <= 'z') ? (c - 'a' + 10) :
              (c >= 'A' && c <= 'Z') ? (c - 'A' + 10) : -1;
          if (d < 0 || (i64)d >= rad)
            RERR("to-int: cannot parse '%s' in radix %lld", A0S, rad);
          if (acc > (lim - (u64)d) / base) RERR("to-int: integer overflow");
          acc = acc * base + (u64)d;
        }
        if (neg) return mki(acc == ((u64)LLONG_MAX + 1u) ? LLONG_MIN : -(i64)acc);
        return mki((i64)acc);
      }
      if (args[0]->type == T_INT) return args[0];
      if (args[0]->type == T_BOOL) return mki(args[0]->u.b ? 1 : 0);
      if (args[0]->type == T_STR) {
        cstr s = A0S;
        uz len = A0SL;
        while (len > 0 && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) { s++; len--; }
        while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\n' || s[len - 1] == '\r')) len--;
        if (len > 1 && s[0] == '+' && s[1] >= '0' && s[1] <= '9') { s++; len--; }
        i64 iv = 0;
        if (parse_int_exact(s, len, &iv)) return mki(iv);
        RERR("to-int: cannot parse '%s' as int", A0S);
      }
      RERR("to-int: unsupported type");
    }
    case PRIM_STR: {
      int all_str = 1;
      uz tot = 0;
      FOR(i, argc) {
        if (args[i]->type != T_STR) { all_str = 0; break; }
        tot += SL(args[i]);
      }
      if (all_str) {
        char *buf = (char *)malloc(tot + 1);
        if (!buf) abort();
        uz off = 0;
        FOR(i, argc) {
          uz l = SL(args[i]);
          if (l) { memcpy(buf + off, SS(args[i]), l); off += l; }
        }
        buf[off] = '\0';
        Val *v = val_new(T_STR);
        v->u.str.s = buf;
        v->u.str.len = tot;
        v->u.str.cap = tot + 1;
        gc_note_alloc(tot + 1);
        return v;
      }
      SB(sb);
      FOR(i, argc)
        if (!val_to_sb(args[i], 0, &sb)) { free(sb.data); return V_NIL; }
      return sb_to_val(&sb);
    }
    case PRIM_STR_LEN:
      REQ1(T_STR);
      return mki((i64)A0SL);
    case PRIM_STR_SLICE: {
      if (!check_argc("str/slice", argc, 2, 3) || !expect_t("str/slice", args[0], T_STR) || !expect_t("str/slice", args[1], T_INT)) return V_NIL;
      i64 slen = (i64)A0SL, st = A1I, en = slen;
      if (argc == 3) {
        if (!expect_t("str/slice", args[2], T_INT)) return V_NIL;
        en = args[2]->u.i;
      }
      if (st < 0) st += slen;
      if (en < 0) en += slen;
      if (st < 0) st = 0;
      if (en > slen) en = slen;
      if (st >= en) return mks("");
      return mk_str_n(A0S + st, (uz)(en - st));
    }
    case PRIM_STR_JOIN: {
      REQ2(T_LIST, T_STR);
      SB(sb);
      uz n = LL(args[0]);
      FOR(i, n) {
        if (i > 0) sb_n(&sb, A1S, A1SL);
        if (!val_to_sb(LI(args[0], i), 0, &sb)) { free(sb.data); return V_NIL; }
      }
      return sb_to_val(&sb);
    }
    case PRIM_LIST: {
      Val *l = mkl();
      if (argc > 0) {
        l->u.list.cap = argc < 8 ? 8 : argc;
        l->u.list.items = (Val **)malloc(l->u.list.cap * sizeof(Val *));
        if (!l->u.list.items) abort();
        gc_note_alloc(l->u.list.cap * sizeof(Val *));
        FOR(i, argc) { val_retain(args[i]); l->u.list.items[i] = args[i]; }
        l->u.list.len = argc;
      }
      return l;
    }
    case PRIM_LEN:
      if (!check_argc("len", argc, 1, 1)) return V_NIL;
      if (args[0]->type == T_LIST) return mki((i64)LL(args[0]));
      if (args[0]->type == T_MAP)  return mki((i64)ML(args[0]));
      if (args[0]->type == T_STR)  return mki((i64)A0SL);
      RERR("len: expected list, map, or str");
    case PRIM_NTH: {
      if (!check_argc("nth", argc, 2, 2) || !expect_t("nth", args[0], T_LIST) || !expect_t("nth", args[1], T_INT)) return V_NIL;
      i64 n = (i64)LL(args[0]), idx = A1I;
      if (idx < 0) idx += n;
      if (idx < 0 || idx >= n) RERR("nth: index out of bounds");
      return LI(args[0], (uz)idx);
    }
    case PRIM_FIRST:
    case PRIM_LIST_LAST:
      REQ1(T_LIST);
      if (LL(args[0]) == 0) return V_NIL;
      return pid == PRIM_FIRST ? LI(args[0], 0) : LI(args[0], LL(args[0]) - 1);
    case PRIM_REST:
    case PRIM_LIST_INIT: {
      REQ1(T_LIST);
      uz n = LL(args[0]);
      uz st = (pid == PRIM_REST) ? 1 : 0;
      uz en = (pid == PRIM_REST) ? n : (n > 0 ? n - 1 : 0);
      if (st >= en) return mkl();
      if (args[0]->u.list.raw_bytes) return mkl_bytes_c(args[0]->u.list.raw_bytes + st, en - st);
      Val *l = mkl();
      uz cnt = en - st;
      l->u.list.cap = cnt < 8 ? 8 : cnt;
      l->u.list.items = (Val **)malloc(l->u.list.cap * sizeof(Val *));
      if (!l->u.list.items) abort();
      gc_note_alloc(l->u.list.cap * sizeof(Val *));
      FOR(i, cnt) { Val *it = args[0]->u.list.items[st + i]; val_retain(it); l->u.list.items[i] = it; }
      l->u.list.len = cnt;
      return l;
    }
    case PRIM_PUSH: {
      if (!check_argc("push", argc, 2, -1) || !expect_t("push", args[0], T_LIST)) return V_NIL;
      uz n0 = LL(args[0]);
      uz add = argc - 1;
      if (args[0]->u.list.raw_bytes) {
        int all_b = 1;
        for (uz i = 1; i < argc; i++) {
          if (args[i]->type != T_INT || args[i]->u.i < 0 || args[i]->u.i > 255) { all_b = 0; break; }
        }
        if (all_b) {
          uz tot = n0 + add;
          u8 *buf = (u8 *)malloc(tot);
          if (!buf) abort();
          memcpy(buf, args[0]->u.list.raw_bytes, n0);
          for (uz i = 1; i < argc; i++) buf[n0 + i - 1] = (u8)args[i]->u.i;
          return mkl_bytes_take_c(buf, tot, tot);
        }
      }
      Val *l = mkl();
      uz tot = n0 + add;
      l->u.list.cap = tot < 8 ? 8 : tot;
      l->u.list.items = (Val **)malloc(l->u.list.cap * sizeof(Val *));
      if (!l->u.list.items) abort();
      gc_note_alloc(l->u.list.cap * sizeof(Val *));
      if (args[0]->u.list.raw_bytes) {
        FOR(i, n0) l->u.list.items[i] = LI(args[0], i);
      } else if (n0 > 0) {
        FOR(i, n0) { Val *it = args[0]->u.list.items[i]; val_retain(it); l->u.list.items[i] = it; }
      }
      for (uz i = 1; i < argc; i++) { val_retain(args[i]); l->u.list.items[n0 + i - 1] = args[i]; }
      l->u.list.len = tot;
      return l;
    }
    case PRIM_CONCAT: {
      uz tot = 0;
      int any_raw = 0, all_raw_or_empty = 1;
      FOR(i, argc) {
        if (!expect_t("concat", args[i], T_LIST)) return V_NIL;
        uz li = LL(args[i]);
        tot += li;
        if (li > 0) {
          if (args[i]->u.list.raw_bytes) any_raw = 1;
          else all_raw_or_empty = 0;
        }
      }
      if (tot == 0) return mkl();
      if (any_raw && all_raw_or_empty) {
        u8 *buf = (u8 *)malloc(tot);
        if (!buf) abort();
        uz off = 0;
        FOR(i, argc) {
          uz li = LL(args[i]);
          if (li > 0) { memcpy(buf + off, args[i]->u.list.raw_bytes, li); off += li; }
        }
        return mkl_bytes_take_c(buf, tot, tot);
      }
      Val *l = mkl();
      l->u.list.cap = tot < 8 ? 8 : tot;
      l->u.list.items = (Val **)malloc(l->u.list.cap * sizeof(Val *));
      if (!l->u.list.items) abort();
      gc_note_alloc(l->u.list.cap * sizeof(Val *));
      uz off = 0;
      FOR(i, argc) {
        uz li = LL(args[i]);
        if (li == 0) continue;
        if (args[i]->u.list.raw_bytes) {
          FOR(j, li) l->u.list.items[off++] = LI(args[i], j);
        } else {
          FOR(j, li) { Val *it = args[i]->u.list.items[j]; val_retain(it); l->u.list.items[off++] = it; }
        }
      }
      l->u.list.len = tot;
      return l;
    }
    case PRIM_MAP: {
      if (argc % 2 != 0) RERR("map: expected even number of key/value arguments");
      Val *m = mkm();
      for (uz i = 0; i < argc; i += 2) {
        char *owned = NULL;
        cstr k = val_as_key_c(args[i], &owned);
        if (g_err) { free(owned); return V_NIL; }
        mput(m, k, args[i + 1]);
        free(owned);
      }
      return m;
    }
    case PRIM_GET: {
      if (!check_argc("get", argc, 2, 3) || !expect_t("get", args[0], T_MAP)) return V_NIL;
      char *owned = NULL;
      cstr k = val_as_key_c(args[1], &owned);
      if (g_err) { free(owned); return V_NIL; }
      int found = 0;
      Val *v = mget(args[0], k, &found);
      free(owned);
      if (found) return v;
      return argc == 3 ? args[2] : V_NIL;
    }
    case PRIM_ASSOC: {
      if (argc < 3 || (argc % 2) == 0) RERR("assoc: expected (assoc map k v ...)");
      if (!expect_t("assoc", args[0], T_MAP)) return V_NIL;
      Val *m = mclone(args[0]);
      for (uz i = 1; i < argc; i += 2) {
        char *owned = NULL;
        cstr k = val_as_key_c(args[i], &owned);
        if (g_err) { free(owned); return V_NIL; }
        mput(m, k, args[i + 1]);
        free(owned);
      }
      return m;
    }
    case PRIM_DISSOC: {
      if (!check_argc("dissoc", argc, 2, 2) || !expect_t("dissoc", args[0], T_MAP)) return V_NIL;
      char *owned = NULL;
      cstr dk = val_as_key_c(args[1], &owned);
      if (g_err) { free(owned); return V_NIL; }
      Val *m = mkm();
      FOR(i, A0M.len) {
        if (strcmp(A0M.keys[i], dk) != 0)
          mput(m, A0M.keys[i], A0M.vals[i]);
      }
      free(owned);
      return m;
    }
    case PRIM_HAS_P: {
      if (!check_argc("has?", argc, 2, 2) || !expect_t("has?", args[0], T_MAP)) return V_NIL;
      char *owned = NULL;
      cstr k = val_as_key_c(args[1], &owned);
      if (g_err) { free(owned); return V_NIL; }
      int found = 0;
      mget(args[0], k, &found);
      free(owned);
      return mk_bool(found);
    }
    case PRIM_BIT_AND:
    case PRIM_BIT_OR:
    case PRIM_BIT_XOR: {
      REQ2(T_INT, T_INT);
      u64 a = (u64)A0I, b = (u64)A1I;
      u64 r = (pid == PRIM_BIT_AND) ? (a & b) : (pid == PRIM_BIT_OR ? (a | b) : (a ^ b));
      return mki((i64)r);
    }
    case PRIM_BIT_NOT:
      REQ1(T_INT);
      return mki((i64)(~(u64)A0I));
    case PRIM_BIT_SHL:
    case PRIM_BIT_SHR:
    case PRIM_BIT_USHR: {
      REQ2(T_INT, T_INT);
      i64 n = A1I;
      if (n < 0 || n > 63) RERR("%s: shift count out of range (0..63)", name);
      u64 ua = (u64)A0I;
      unsigned sh = (unsigned)n;
      if (pid == PRIM_BIT_SHL) return mki((i64)(ua << sh));
      if (pid == PRIM_BIT_USHR) return mki((i64)(ua >> sh));
      if (A0I >= 0 || sh == 0) return mki((i64)(ua >> sh));
      return mki((i64)(~((~ua) >> sh)));
    }
    case PRIM_LIST_SET: {
      CHK_AC(3, 3);
      EXP_T(0, T_LIST); EXP_T(1, T_INT);
      uz n = LL(args[0]);
      i64 idx = A1I;
      if (idx < 0) idx += (i64)n;
      if (idx < 0 || (uz)idx >= n) RERR("list/set: index out of bounds");
      Val *v = args[2];
      if (args[0]->u.list.raw_bytes && v->type == T_INT && v->u.i >= 0 && v->u.i <= 255) {
        Val *out = mkl_bytes_c(args[0]->u.list.raw_bytes, n);
        out->u.list.raw_bytes[(uz)idx] = (u8)v->u.i;
        return out;
      }
      Val *out = mkl();
      FOR(i, n) lpush(out, (i == (uz)idx) ? v : LI(args[0], i));
      return out;
    }
    case PRIM_RANGE: {
      if (!check_argc("range", argc, 1, 2) || !expect_t("range", args[0], T_INT)) return V_NIL;
      i64 st = 0, en = A0I;
      if (argc == 2) {
        if (!expect_t("range", args[1], T_INT)) return V_NIL;
        st = A0I; en = A1I;
      }
      if (en > st && ((u64)en - (u64)st) > 1000000ULL)
        RERR("range: length exceeds limit (1000000)");
      Val *l = mkl();
      for (i64 i = st; i < en; i++) lpush(l, mki(i));
      return l;
    }
    default:
      return V_UNHANDLED;
  }
}

/* ---- Builtins (Core Module) ---------------------------------------------- */
static Val *call_builtin_core(cstr name, Val **args, uz argc, Env *env) {
  FN("math/divmod") {
    REQ2(T_INT, T_INT);
    if (A1I == 0) RERR("math/divmod: division by zero");
    if (A0I == LLONG_MIN && A1I == -1) RERR("math/divmod: integer overflow");
    Val *l = mkl();
    lpush(l, mki(A0I / A1I));
    lpush(l, mki(A0I % A1I));
    return l;
  }

  /* Types & Conversions */
  FN("fn/arity") {
    CHK_AC(1, 1);
    if (args[0]->type == T_FN) {
      Val *params = args[0]->u.fn.params;
      uz pn = LL(params);
      uz min_a = pn;
      int var = 0;
      FOR(k, pn) {
        if (STREQ(SS(LI(params, k)), "&")) { min_a = k; var = 1; break; }
      }
      Val *m = mkm();
      mputi(m, "min", (i64)min_a);
      mput(m, "max", var ? V_NIL : mki((i64)pn));
      mput(m, "variadic", mk_bool(var));
      mput(m, "builtin", V_FALSE);
      return m;
    }
    if (args[0]->type == T_PRIM) {
      Val *m = mkm();
      mputi(m, "min", 0);
      mput(m, "max", V_NIL);
      mput(m, "variadic", V_TRUE);
      mput(m, "builtin", V_TRUE);
      return m;
    }
    RERR("fn/arity: type mismatch (expected fn, got %s)", val_type_name(args[0]->type));
  }
  FN("repr") {
    if (!check_argc("repr", argc, 1, 1)) return V_NIL;
    char *s = v2s(args[0], 1);
    if (g_err) { free(s); return V_NIL; }
    Val *v = mks(s); free(s); return v;
  }

  /* Strings */
  FN("str/contains?") {
    REQ2(T_STR, T_STR);
    return mk_bool(strstr(A0S, A1S) != NULL);
  }
  if (IS("str/starts-with?") || IS("str/ends-with?") ||
    IS("str/strip-prefix") || IS("str/strip-suffix") ||
    IS("str/ensure-prefix") || IS("str/ensure-suffix")) {
    REQ2(T_STR, T_STR);
    const char *s = A0S, *aff = A1S;
    uz n1 = A0SL, n2 = A1SL;
    int is_strip = (name[6] == 'r'), is_ensure = (name[6] == 's');
    int is_end = is_strip ? (name[10] == 's') : is_ensure ? (name[11] == 's') : (name[4] == 'e');
    int match = (n1 >= n2 && memcmp(is_end ? (s + n1 - n2) : s, aff, n2) == 0);
    if (is_strip) return match ? mk_str_n(is_end ? s : (s + n2), n1 - n2) : args[0];
    if (is_ensure) {
      if (match) return args[0];
      SB(sb);
      if (is_end) { sb_n(&sb, s, n1); sb_n(&sb, aff, n2); }
      else        { sb_n(&sb, aff, n2); sb_n(&sb, s, n1); }
      return sb_to_val(&sb);
    }
    return mk_bool(match);
  }
  if (IS("str/replace") || IS("str/replace-first")) {
    if (!check_argc(name, argc, 3, 3) || !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR) || !expect_t(name, args[2], T_STR)) return V_NIL;
    const char *s = A0S, *old = A1S, *nw = SS(args[2]);
    uz olen = A1SL, nlen = SL(args[2]);
    if (olen == 0) return mk_str_n(s, A0SL);
    int once = (name[11] == '-');
    SB(sb);
    cstr p = s;
    while (*p) {
      cstr hit = strstr(p, old);
      if (!hit) { sb_s(&sb, p); break; }
      sb_n(&sb, p, (uz)(hit - p));
      sb_n(&sb, nw, nlen);
      p = hit + olen;
      if (once) { sb_s(&sb, p); break; }
    }
    return sb_to_val(&sb);
  }
  FN("str/split") {
    REQ2(T_STR, T_STR);
    const char *s = A0S, *sep = A1S;
    uz slen = A0SL, seplen = A1SL;
    Val *l = mkl();
    if (seplen == 0) {
      FOR(i, slen) lpush(l, mk_str_n(s + i, 1));
      return l;
    }
    cstr p = s;
    for (;;) {
      cstr hit = strstr(p, sep);
      if (!hit) { lpush(l, mks(p)); break; }
      lpush(l, mk_str_n(p, (uz)(hit - p)));
      p = hit + seplen;
    }
    return l;
  }
  if (IS("str/split-once") || IS("str/rsplit-once")) {
    REQ2(T_STR, T_STR);
    int is_r = (name[4] == 'r');
    const char *s = A0S, *sep = A1S;
    uz slen = A0SL, seplen = A1SL;
    cstr hit = NULL;
    if (seplen == 0) {
      hit = is_r ? (s + slen) : s;
    } else if (!is_r) {
      hit = strstr(s, sep);
    } else if (seplen <= slen) {
      for (uz i = slen - seplen + 1; i > 0; i--) {
        if (memcmp(s + i - 1, sep, seplen) == 0) { hit = s + i - 1; break; }
      }
    }
    if (!hit) return V_NIL;
    Val *l = mkl();
    lpush(l, mk_str_n(s, (uz)(hit - s)));
    lpush(l, mk_str_n(hit + seplen, slen - (uz)(hit - s) - seplen));
    return l;
  }
  if (IS("str/trim") || IS("str/trim-left") || IS("str/trim-right")) {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    cstr cs = " \t\n\r"; uz clen = 4;
    if (argc == 2) {
      EXP_T(1, T_STR);
      cs = A1S; clen = A1SL;
    }
    cstr s = A0S;
    uz len = A0SL;
    if (clen > 0) {
      int do_l = (strcmp(name, "str/trim-right") != 0);
      int do_r = (strcmp(name, "str/trim-left") != 0);
      if (do_l) while (len > 0 && memchr(cs, (u8)*s, clen) != NULL) { s++; len--; }
      if (do_r) while (len > 0 && memchr(cs, (u8)s[len - 1], clen) != NULL) len--;
    }
    return mk_str_n(s, len);
  }
  FN("str/blank?") {
    REQ1(T_STR);
    FOR(i, A0SL) {
      char c = A0S[i];
      if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return V_FALSE;
    }
    return V_TRUE;
  }
  if (IS("str/lower") || IS("str/upper")) {
    REQ1(T_STR);
    int lower = (name[4] == 'l');
    uz len = A0SL;
    char *buf = xstrdup_n(A0S, len);
    FOR(i, len) {
      u8 c = (u8)buf[i];
      if (lower && c >= 'A' && c <= 'Z') buf[i] = (char)(c + 32);
      else if (!lower && c >= 'a' && c <= 'z') buf[i] = (char)(c - 32);
    }
    Val *v = mk_str_n(buf, len); free(buf); return v;
  }
  FN("str/title") {
    REQ1(T_STR);
    uz len = A0SL;
    char *buf = xstrdup_n(A0S, len);
    int inw = 0;
    FOR(i, len) {
      u8 c = (u8)buf[i];
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
        if (!inw) { if (c >= 'a' && c <= 'z') buf[i] = (char)(c - 32); inw = 1; }
        else      { if (c >= 'A' && c <= 'Z') buf[i] = (char)(c + 32); }
      } else {
        inw = 0;
      }
    }
    Val *v = mk_str_n(buf, len); free(buf); return v;
  }
  FN("str/compare") {
    REQ2(T_STR, T_STR);
    int cmp = 0;
    val_cmp_ordered(name, args[0], args[1], &cmp);
    return mki(cmp);
  }
  FN("str/index-of") {
    CHK_AC(2, 3);
    EXP_T(0, T_STR); EXP_T(1, T_STR);
    i64 start = 0;
    if (argc == 3) { EXP_T(2, T_INT); start = args[2]->u.i; if (start < 0) start = 0; }
    if ((uz)start > A0SL) return mki(-1);
    if (A1SL == 0) return mki(start);
    cstr hit = strstr(A0S + (uz)start, A1S);
    return mki(hit ? (i64)(hit - A0S) : -1);
  }
  FN("str/last-index-of") {
    REQ2(T_STR, T_STR);
    const char *s = A0S, *sub = A1S;
    uz slen = A0SL, sublen = A1SL;
    if (sublen == 0) return mki((i64)slen);
    if (sublen > slen) return mki(-1);
    for (uz i = slen - sublen + 1; i > 0; i--) {
      if (memcmp(s + i - 1, sub, sublen) == 0) return mki((i64)(i - 1));
    }
    return mki(-1);
  }
  FN("str/lines") {
    REQ1(T_STR);
    Val *l = mkl();
    cstr s = A0S;
    uz len = A0SL;
    if (len == 0) return l;
    if (s[len - 1] == '\n') len--;
    uz pos = 0;
    for (;;) {
      uz st = pos;
      while (pos < len && s[pos] != '\n') pos++;
      uz plen = pos - st;
      if (plen > 0 && s[st + plen - 1] == '\r') plen--;
      lpush(l, mk_str_n(s + st, plen));
      if (pos >= len) break;
      pos++;
    }
    return l;
  }

  /* Lists */
  FN("list/repeat") {
    CHK_AC(2, 2); EXP_T(0, T_INT);
    i64 n = A0I;
    if (n > 1000000LL) RERR("list/repeat: length exceeds limit (1000000)");
    Val *l = mkl();
    for (i64 i = 0; i < n; i++) lpush(l, args[1]);
    return l;
  }
  FN("apply") {
    REQ_FL();
    if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
    g_call_stack[g_call_depth++] = "apply";
    g_sh_ex += 2;
    int tr = (args[0]->type == T_PRIM && g_trace_path != NULL);
    if (tr) g_eval_depth++;
    Val *r = callv_direct(args[0], A1L.items, A1L.len, env);
    if (tr) g_eval_depth--;
    g_sh_ex -= 2;
    g_call_depth--;
    return r;
  }
  if (IS("list/map") || IS("list/filter") || IS("list/reject")) {
    REQ_FL();
    int mode = (name[5] == 'm') ? 0 : (name[5] == 'f' ? 1 : 2);
    Val *out = mkl();
    FOR(i, A1L.len) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (mode == 0) lpush(out, r);
      else if (mode == 1 ? is_truthy(r) : !is_truthy(r)) lpush(out, one);
    }
    return out;
  }
  if (IS("list/reduce") || IS("list/scan")) {
    CHK_AC(3, 3); REQ_FN(0); EXP_T(2, T_LIST);
    int is_scan = (name[5] == 's');
    Val *acc = args[1], *out = is_scan ? mkl() : NULL;
    if (is_scan) lpush(out, acc);
    FOR(i, LL(args[2])) {
      Val *pair[2] = { acc, LI(args[2], i) };
      acc = callv(args[0], pair, 2, env);
      CHK_STOP();
      if (is_scan) lpush(out, acc);
    }
    return is_scan ? out : acc;
  }
  FN("list/reverse") {
    REQ1(T_LIST);
    Val *out = mkl();
    for (uz i = A0L.len; i > 0; i--) lpush(out, A0L.items[i - 1]);
    return out;
  }
  if (IS("list/take") || IS("list/drop") || IS("list/take-last") || IS("list/drop-last") || IS("list/split-at")) {
    REQ2(T_LIST, T_INT);
    i64 k = A1I;
    if (k < 0) k = 0;
    uz len = LL(args[0]);
    uz cut = (uz)k > len ? len : (uz)k;
    if (name[5] == 's') {
      Val *a = args[0]->u.list.raw_bytes ? mkl_bytes_c(args[0]->u.list.raw_bytes, cut) : mkl();
      Val *b = args[0]->u.list.raw_bytes ? mkl_bytes_c(args[0]->u.list.raw_bytes + cut, len - cut) : mkl();
      if (!args[0]->u.list.raw_bytes) {
        FOR(i, cut) lpush(a, args[0]->u.list.items[i]);
        for (uz i = cut; i < len; i++) lpush(b, args[0]->u.list.items[i]);
      }
      Val *out = mkl();
      lpush(out, a); lpush(out, b);
      return out;
    }
    uz st = (IS("list/take") || IS("list/drop-last")) ? 0 : (IS("list/drop") ? cut : len - cut);
    uz en = IS("list/take") ? cut : (IS("list/drop-last") ? len - cut : len);
    if (args[0]->u.list.raw_bytes) return mkl_bytes_c(args[0]->u.list.raw_bytes + st, en - st);
    Val *out = mkl();
    for (uz i = st; i < en; i++) lpush(out, args[0]->u.list.items[i]);
    return out;
  }
  if (IS("list/take-while") || IS("list/drop-while") || IS("list/span")) {
    REQ_FL();
    int mode = (name[5] == 't') ? 0 : (name[5] == 'd' ? 1 : 2);
    uz i = 0, len = A1L.len;
    Val *out = mkl();
    for (; i < len; i++) {
      Val *one = A1L.items[i];
      Val *r = callv(args[0], &one, 1, env);
      CHK_STOP();
      if (!is_truthy(r)) break;
      if (mode != 1) lpush(out, one);
    }
    if (mode == 1) {
      for (; i < len; i++) lpush(out, A1L.items[i]);
      return out;
    }
    if (mode == 2) {
      Val *tail = mkl(), *pair = mkl();
      for (; i < len; i++) lpush(tail, A1L.items[i]);
      lpush(pair, out); lpush(pair, tail);
      return pair;
    }
    return out;
  }
  FN("list/contains?") {
    CHK_AC(2, 2); EXP_T(0, T_LIST);
    FOR(i, A0L.len) {
      if (veq(A0L.items[i], args[1])) return V_TRUE;
      CHK_ERR();
    }
    return V_FALSE;
  }
  if (IS("list/sort") || IS("list/sort-by")) {
    int by_fn = (IS("list/sort-by"));
    CHK_AC(by_fn ? 2 : 1, by_fn ? 2 : 1);
    if (by_fn) REQ_FN(0);
    Val *xs = args[by_fn ? 1 : 0];
    if (!expect_t(name, xs, T_LIST)) return V_NIL;
    uz n = LL(xs);
    Val **vals = n ? (Val **)malloc(n * sizeof(Val *)) : NULL;
    Val **keys = n ? (Val **)malloc(n * sizeof(Val *)) : NULL;
    uz vm_sb = g_val_roots_len;
    FOR(i, n) {
      vals[i] = LI(xs, i);
      if (by_fn) {
        Val *one = vals[i];
        keys[i] = callv(args[0], &one, 1, env);
        if (g_err || g_ctrl) {
          FOR(ri, i) val_release(keys[ri]);
          g_val_roots_len = vm_sb;
          free(vals); free(keys); return V_NIL;
        }
        val_retain(keys[i]);
        gc_vroot_push(keys[i]);
      } else {
        keys[i] = vals[i];
      }
    }
    /* Stable bottom-up merge sort O(n log n) */
    if (n > 1) {
      Val **tv = (Val **)malloc(n * sizeof(Val *));
      Val **tk = (Val **)malloc(n * sizeof(Val *));
      if (!tv || !tk) abort();
      for (uz w = 1; w < n; w *= 2) {
        for (uz lo = 0; lo < n; lo += 2 * w) {
          uz mid = lo + w < n ? lo + w : n;
          uz hi = lo + 2 * w < n ? lo + 2 * w : n;
          uz i = lo, j = mid, k = lo;
          while (i < mid && j < hi) {
            int cmp = 0;
            if (!val_cmp_ordered(name, keys[i], keys[j], &cmp)) {
              if (by_fn) { FOR(ri, n) val_release(keys[ri]); g_val_roots_len = vm_sb; }
              free(tv); free(tk); free(vals); free(keys); return V_NIL;
            }
            if (cmp <= 0) { tv[k] = vals[i]; tk[k] = keys[i]; i++; }
            else          { tv[k] = vals[j]; tk[k] = keys[j]; j++; }
            k++;
          }
          while (i < mid) { tv[k] = vals[i]; tk[k] = keys[i]; i++; k++; }
          while (j < hi)  { tv[k] = vals[j]; tk[k] = keys[j]; j++; k++; }
        }
        Val **sv = vals; vals = tv; tv = sv;
        Val **sk = keys; keys = tk; tk = sk;
      }
      free(tv); free(tk);
    }
    if (by_fn) { FOR(ri, n) val_release(keys[ri]); g_val_roots_len = vm_sb; }
    Val *out = mkl();
    FOR(i, n) lpush(out, vals[i]);
    free(vals); free(keys);
    return out;
  }

  /* Maps */
  FN("keys") {
    REQ1(T_MAP);
    Val *l = mkl();
    FOR(i, A0M.len) lpush(l, mks(A0M.keys[i]));
    return l;
  }
  FN("vals") {
    REQ1(T_MAP);
    Val *l = mkl();
    FOR(i, A0M.len) lpush(l, A0M.vals[i]);
    return l;
  }
  FN("entries") {
    REQ1(T_MAP);
    Val *l = mkl();
    FOR(i, A0M.len) {
      Val *pair = mkl();
      lpush(pair, mks(A0M.keys[i]));
      lpush(pair, A0M.vals[i]);
      lpush(l, pair);
    }
    return l;
  }
  FN("map/from-entries") {
    REQ1(T_LIST);
    Val *m = mkm();
    FOR(i, A0L.len) {
      Val *p = A0L.items[i];
      if (p->type != T_LIST || LL(p) != 2)
        RERR("map/from-entries: each entry must be a 2-element list");
      char *owned = NULL;
      cstr k = val_as_key_c(LI(p, 0), &owned);
      if (g_err) { free(owned); return V_NIL; }
      mput(m, k, LI(p, 1));
      free(owned);
    }
    return m;
  }
  FN("map/merge") {
    Val *m = mkm();
    FOR(i, argc) {
      if (!expect_t("map/merge", args[i], T_MAP)) return V_NIL;
      FOR(j, ML(args[i]))
        mput(m, MK(args[i], j), MV(args[i], j));
    }
    return m;
  }

  /* Paths & Markdown (pure core) */
  FN("path/join") {
    SB(sb);
    FOR(i, argc) {
      if (!expect_t("path/join", args[i], T_STR)) { free(sb.data); return V_NIL; }
      cstr seg = SS(args[i]);
      uz slen = SL(args[i]);
      if (slen == 0) continue;
      if (sb.len == 0 || seg[0] == '/') {
        sb.len = 0; sb.data[0] = '\0';
        sb_n(&sb, seg, slen);
      } else {
        while (sb.len > 1 && sb.data[sb.len - 1] == '/') sb.data[--sb.len] = '\0';
        if (!(sb.len == 1 && sb.data[0] == '/')) sb_c(&sb, '/');
        sb_n(&sb, seg, slen);
      }
    }
    return sb_to_val(&sb);
  }
  FN("path/dirname") {
    REQ1(T_STR);
    cstr s = A0S;
    uz len = A0SL;
    while (len > 1 && s[len - 1] == '/') len--;
    if (len == 0) return mks(".");
    if (len == 1 && s[0] == '/') return mks("/");
    uz slash = len;
    while (slash > 0 && s[slash - 1] != '/') slash--;
    if (slash == 0) return mks(".");
    if (slash == 1) return mks("/");
    return mk_str_n(s, slash - 1);
  }
  FN("path/basename") {
    REQ1(T_STR);
    cstr s = A0S;
    uz len = A0SL;
    while (len > 1 && s[len - 1] == '/') len--;
    if (len == 0) return mks("");
    if (len == 1 && s[0] == '/') return mks("/");
    uz slash = len;
    while (slash > 0 && s[slash - 1] != '/') slash--;
    return mk_str_n(s + slash, len - slash);
  }
  FN("md/blocks") {
    REQ1(T_STR);
    return md_extract_blocks(A0S, A0SL);
  }

  /* JSON encode & parse */
  FN("json/encode") {
    if (!check_argc("json/encode", argc, 1, 2)) return V_NIL;
    int pretty = (argc == 2 && is_truthy(args[1]));
    char *j = pretty ? val_to_json_pretty(args[0]) : val_to_json(args[0]);
    if (!j) return V_NIL;
    Val *v = mks(j); free(j); return v;
  }
  FN("json/parse") {
    REQ1(T_STR);
    return json_parse_str(A0S, A0SL);
  }
  FN("json/valid?") {
    REQ1(T_STR);
    json_parse_str(A0S, A0SL);
    if (!g_err) return V_TRUE;
    g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
    return V_FALSE;
  }

  /* I/O, Meta, Core FS & Env */
  if (IS("print") || IS("println") || IS("eprint") || IS("eprintln")) {
    SB(line);
    FOR(i, argc) {
      if (i > 0) sb_c(&line, ' ');
      if (!val_to_sb(args[i], 0, &line)) { free(line.data); return V_NIL; }
    }
    if (IS("eprint") || IS("eprintln")) {
      fwrite(line.data, 1, line.len, stderr);
      if (IS("eprintln")) fputc('\n', stderr);
      fflush(stderr);
    } else if (g_json_out || g_stdout_capture) {
      sb_n(&g_stdout_buf, line.data, line.len);
      FN("println") sb_c(&g_stdout_buf, '\n');
    } else {
      fwrite(line.data, 1, line.len, stdout);
      FN("println") fputc('\n', stdout);
      fflush(stdout);
    }
    free(line.data);
    return V_NIL;
  }
  FN("io/read-stdin") {
    CHK_AC(0, 0);
    char *s = read_stream_all_env(stdin, env);
    if (!s) return V_NIL;
    Val *v = mks(s); free(s); return v;
  }
  FN("load") {
    REQ_FSR();
    if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
    char *src = NULL;
#if defined(__wasm__)
    WasmVfsEntry *ve = wasm_vfs_find(A0S);
    if (ve) {
      src = (char *)malloc(ve->len + 1);
      if (!src) RERR("load: out of memory");
      if (ve->len) memcpy(src, ve->data, ve->len);
      src[ve->len] = '\0';
    } else {
      RERR("load: cannot read '%s'", A0S);
    }
#else
    struct stat st;
    if (stat(A0S, &st) != 0 || S_ISDIR(st.st_mode))
      RERR("load: cannot read '%s'", A0S);
    FILE *f = fopen_eintr_c(A0S, "rb", env);
    if (!f) { if (g_err) return V_NIL; RERR("load: cannot read '%s'", A0S); }
    src = read_stream_all_env(f, env);
    fclose(f);
    if (!src) return V_NIL;
#endif
    script_path_push_c(A0S);
    g_load_depth++;
    g_call_stack[g_call_depth++] = "load";
    g_gc_inhibit--;
    Val *r = eval_program_in(src, env);
    g_gc_inhibit++;
    g_call_depth--;
    g_load_depth--;
    script_path_pop_c();
    free(src);
    return r;
  }
  FN("import") {
    if (!check_argc("import", argc, 1, 2) || !require_cap("fs-read") || !expect_t("import", args[0], T_STR)) return V_NIL;
    cstr pfx = NULL;
    uz pfx_len = 0;
    if (argc == 2) {
      if (!expect_t("import prefix", args[1], T_STR)) return V_NIL;
      pfx = A1S;
      pfx_len = A1SL;
      while (pfx_len > 0 && pfx[pfx_len - 1] == '/') pfx_len--;
    }
    if (A0SL == 0) RERR("import: cannot read ''");
    /* Formal 2-root calculus (zero fallbacks):
     *   /abs or X:/abs -> literal absolute path
     *   ./ or ../      -> relative to (sys/script-dir) (or CWD in -e/REPL/stdin)
     *   bare           -> strictly <sys/home>/<path> */
    char *resolved = NULL;
    int is_abs = (A0S[0] == '/') ||
                 (A0SL >= 3 && ((A0S[0] >= 'A' && A0S[0] <= 'Z') || (A0S[0] >= 'a' && A0S[0] <= 'z')) &&
                  A0S[1] == ':' && (A0S[2] == '/' || A0S[2] == '\\'));
    int is_rel = (A0S[0] == '.' && (A0SL == 1 || A0S[1] == '/' ||
                  (A0S[1] == '.' && (A0SL == 2 || A0S[2] == '/'))));
    if (is_abs) {
      resolved = xstrdup(A0S);
    } else if (is_rel) {
      if (g_script_depth > 0 && g_script_stack[g_script_depth - 1] && g_script_stack[g_script_depth - 1][0]) {
        cstr sp = g_script_stack[g_script_depth - 1];
        uz slen = strlen(sp);
        while (slen > 1 && sp[slen - 1] == '/') slen--;
        uz slash = slen;
        while (slash > 0 && sp[slash - 1] != '/') slash--;
        SB(psb);
        if (slash == 0) sb_c(&psb, '.');
        else if (slash == 1) sb_c(&psb, '/');
        else sb_n(&psb, sp, slash - 1);
        if (psb.len > 0 && psb.data[psb.len - 1] != '/') sb_c(&psb, '/');
        sb_n(&psb, A0S, A0SL);
        resolved = sb_take(&psb);
      } else {
        resolved = xstrdup(A0S);
      }
    } else {
      char hbuf[PATH_MAX + 32];
      cstr hd = compute_sys_home_c(hbuf, sizeof(hbuf));
      SB(psb);
      sb_s(&psb, hd);
      if (psb.len > 0 && psb.data[psb.len - 1] != '/') sb_c(&psb, '/');
      sb_n(&psb, A0S, A0SL);
      resolved = sb_take(&psb);
    }
    if (!require_fs_root_c(resolved, 1)) { free(resolved); return V_NIL; }
    struct stat st;
    if (stat(resolved, &st) != 0 || S_ISDIR(st.st_mode)) {
      Val *er = rerr("import: cannot read '%s' (looked in '%s')", A0S, resolved);
      free(resolved);
      return er;
    }
    char *canon = realpath(resolved, NULL);
    if (!canon) canon = xstrdup(resolved);
    int found = 0;
    Val *cached = g_modules ? mget(g_modules, canon, &found) : NULL;
    if (found) {
      if (pfx) {
        FOR(mi, cached->u.map.len) {
          cstr mk = cached->u.map.keys[mi];
          Val *mv = cached->u.map.vals[mi];
          if (pfx_len == 0 || (strlen(mk) > pfx_len && memcmp(mk, pfx, pfx_len) == 0 && mk[pfx_len] == '/')) {
            env_def(env, mk, mv);
          } else {
            SB(kb); sb_n(&kb, pfx, pfx_len); sb_c(&kb, '/'); sb_s(&kb, mk);
            env_def(env, kb.data, mv);
            free(kb.data);
          }
        }
      }
      free(resolved); free(canon);
      return cached;
    }
    for (int k = 0; k < g_importing_n; k++) {
      if (STREQ(g_importing[k], canon)) {
        char *cmsg = xstrdup(canon);
        free(resolved); free(canon);
        Val *er = rerr("import: circular dependency detected: '%s'", cmsg);
        free(cmsg);
        return er;
      }
    }
    if (g_call_depth >= 150 || g_importing_n >= 256) {
      free(resolved); free(canon);
      RERR("recursion depth exceeded (limit: 150)");
    }
    FILE *f = fopen_eintr_c(canon, "rb", env);
    if (!f) {
      free(resolved); free(canon);
      if (g_err) return V_NIL;
      RERR("import: cannot read '%s'", A0S);
    }
    char *src = read_stream_all_env(f, env);
    fclose(f);
    if (!src) { free(resolved); free(canon); return V_NIL; }
    g_importing[g_importing_n++] = canon;
    script_path_push_c(canon);
    g_load_depth++;
    g_call_stack[g_call_depth++] = "import";
    Env *menv = env_new(g_root_env);
    uz em_imp = g_env_roots_len;
    gc_eroot_push(menv);
    g_gc_inhibit--;
    eval_program_in(src, menv);
    g_gc_inhibit++;
    g_env_roots_len = em_imp;
    g_call_depth--;
    g_load_depth--;
    script_path_pop_c();
    g_importing_n--;
    free(src);
    if (g_err) { free(resolved); free(canon); return V_NIL; }
    uz en = menv->len;
    cstr *ks = en ? (cstr *)xcalloc(en, sizeof(cstr)) : NULL;
    uz kn = 0;
    FOR(i, en) {
      if (menv->keys[i] && menv->keys[i][0] != '_') ks[kn++] = menv->keys[i];
    }
    if (kn > 1) qsort(ks, kn, sizeof(cstr), cmp_cstr_qsort_c);
    Val *mod = mkm();
    FOR(i, kn) {
      int ff = 0;
      Val *mv = env_get(menv, ks[i], &ff);
      if (ff) mput(mod, ks[i], mv);
    }
    free(ks);
    if (!g_modules) g_modules = mkm();
    mput(g_modules, canon, mod);
    if (pfx) {
      FOR(mi, mod->u.map.len) {
        cstr mk = mod->u.map.keys[mi];
        Val *mv = mod->u.map.vals[mi];
        if (pfx_len == 0 || (strlen(mk) > pfx_len && memcmp(mk, pfx, pfx_len) == 0 && mk[pfx_len] == '/')) {
          env_def(env, mk, mv);
        } else {
          SB(kb); sb_n(&kb, pfx, pfx_len); sb_c(&kb, '/'); sb_s(&kb, mk);
          env_def(env, kb.data, mv);
          free(kb.data);
        }
      }
    }
    free(resolved); free(canon);
    return mod;
  }
  FN("error") {
    if (!check_argc("error", argc, 1, 1)) return V_NIL;
    char *s = v2s(args[0], 0);
    if (g_err) { free(s); return V_NIL; }
    Val *r = rerr("%s", s);
    free(s);
    return r;
  }
  FN("parse") {
    REQ1(T_STR);
    return parse_program(A0S);
  }
  FN("eval") {
    if (!check_argc("eval", argc, 1, 1)) return V_NIL;
    if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
    g_call_stack[g_call_depth++] = "eval";
    g_gc_inhibit--;
    Val *r = eval_node(args[0], env);
    g_gc_inhibit++;
    g_call_depth--;
    return r;
  }
  FN("env/get") {
    if (!check_argc("env/get", argc, 1, 2) || !require_cap("env") || !expect_t("env/get", args[0], T_STR)) return V_NIL;
    cstr ev = getenv(A0S);
    if (ev) return mks(ev);
    return argc == 2 ? args[1] : V_NIL;
  }
  if (IS("fs/exists?") || IS("fs/dir?") || IS("fs/file?")) {
    REQ_FSR();
#if defined(__wasm__)
    WasmVfsEntry *ve = wasm_vfs_find(A0S);
    int isd = (!ve) && wasm_vfs_is_dir(A0S);
    if (name[3] == 'd') return mk_bool(isd);
    if (name[3] == 'f') return mk_bool(ve != NULL);
    return mk_bool(ve != NULL || isd);
#else
    struct stat st;
    if (stat(A0S, &st) != 0) return V_FALSE;
    if (name[3] == 'd') return mk_bool(S_ISDIR(st.st_mode));
    if (name[3] == 'f') return mk_bool(S_ISREG(st.st_mode));
    return V_TRUE;
#endif
  }
  FN("fs/stat") {
    REQ_FSR();
    Val *m = mkm();
#if defined(__wasm__)
    WasmVfsEntry *ve = wasm_vfs_find(A0S);
    int isd = (!ve) && wasm_vfs_is_dir(A0S);
    if (!ve && !isd) {
      mput(m, "exists", V_FALSE);
      mput(m, "type", V_NIL);
      mputi(m, "size", 0);
      mput(m, "mtime", V_NIL); mput(m, "mode", V_NIL);
      mput(m, "uid", V_NIL); mput(m, "gid", V_NIL); mput(m, "links", V_NIL);
      return m;
    }
    mput(m, "exists", V_TRUE);
    mputs(m, "type", isd ? "dir" : "file");
    mput(m, "size", mki(ve ? (i64)ve->len : 0));
    mputi(m, "mtime", 0);
    mputi(m, "mode", isd ? 0755 : 0644);
    mputi(m, "uid", 0); mputi(m, "gid", 0); mputi(m, "links", 1);
    return m;
#else
    struct stat st;
    if (stat(A0S, &st) != 0) {
      mput(m, "exists", V_FALSE);
      mput(m, "type", V_NIL);
      mputi(m, "size", 0);
      mput(m, "mtime", V_NIL); mput(m, "mode", V_NIL);
      mput(m, "uid", V_NIL); mput(m, "gid", V_NIL); mput(m, "links", V_NIL);
      return m;
    }
    mput(m, "exists", V_TRUE);
    if (S_ISDIR(st.st_mode)) {
      mputs(m, "type", "dir");
      mputi(m, "size", 0);
    } else if (S_ISREG(st.st_mode)) {
      mputs(m, "type", "file");
      mput(m, "size", mki((i64)st.st_size));
    } else {
      mputs(m, "type", "other");
      mputi(m, "size", 0);
    }
    mputi(m, "mtime", (i64)st.st_mtime);
    mputi(m, "mode", (i64)(st.st_mode & 07777));
    mputi(m, "uid", (i64)st.st_uid);
    mputi(m, "gid", (i64)st.st_gid);
    mputi(m, "links", (i64)st.st_nlink);
    return m;
#endif
  }
  FN("fs/read") {
    REQ_FSR();
#if defined(__wasm__)
    WasmVfsEntry *ve = wasm_vfs_find(A0S);
    if (!ve) RERR("fs/read: cannot read '%s'", A0S);
    return mk_str_n((const char *)ve->data, ve->len);
#else
    struct stat st;
    if (stat(A0S, &st) != 0 || S_ISDIR(st.st_mode))
      RERR("fs/read: cannot read '%s'", A0S);
    FILE *f = fopen_eintr_c(A0S, "rb", env);
    if (!f) { if (g_err) return V_NIL; RERR("fs/read: cannot read '%s'", A0S); }
    char *s = read_stream_all_env(f, env);
    fclose(f);
    if (!s) return V_NIL;
    Val *v = mks(s); free(s); return v;
#endif
  }
  if (IS("fs/write") || IS("fs/append")) {
    if (!req2_cap(name, "fs-write", args, argc, T_STR, T_STR) || !require_fs_root_c(A0S, 1)) return V_NIL;
    int app = (IS("fs/append"));
#if defined(__wasm__)
    if (!wasm_vfs_set(A0S, (const unsigned char *)A1S, A1SL, app))
      RERR("%s: out of memory writing '%s'", name, A0S);
    return V_TRUE;
#else
    FILE *f = fopen(A0S, app ? "ab" : "wb");
    if (!f) RERR("%s: cannot %s '%s'", name, app ? "append" : "write", A0S);
    int ok = (A1SL == 0) || (fwrite(A1S, 1, A1SL, f) == A1SL);
    if (fclose(f) != 0) ok = 0;
    if (!ok) RERR("%s: cannot %s '%s'", name, app ? "append" : "write", A0S);
    return V_TRUE;
#endif
  }
  FN("fs/mktemp") {
    if (!check_argc(name, argc, 0, 2) || !require_cap("fs-write")) return V_NIL;
    cstr pfx = "shimu_";
    int is_dir = 0;
    if (argc >= 1) {
      EXP_T(0, T_STR);
      pfx = A0S;
      if (strchr(pfx, '/') || strchr(pfx, '\\')) {
        RERR("fs/mktemp: prefix must not contain path separators");
      }
    }
    if (argc == 2) is_dir = is_truthy(args[1]);
    cstr tmpbase = getenv("TMPDIR");
    if (!tmpbase || !*tmpbase) tmpbase = "/tmp";
    if (!require_fs_root_c(tmpbase, 1)) return V_NIL;
    char *tmpl = (char *)malloc(PATH_MAX);
    uz blen = strlen(tmpbase);
    while (blen > 1 && tmpbase[blen - 1] == '/') blen--;
    if (blen == 1 && tmpbase[0] == '/') snprintf(tmpl, PATH_MAX, "/%sXXXXXX", pfx);
    else snprintf(tmpl, PATH_MAX, "%.*s/%sXXXXXX", (int)blen, tmpbase, pfx);
    if (is_dir) {
      if (!mkdtemp(tmpl)) { free(tmpl); RERR("fs/mktemp: failed to create temp dir"); }
      Val *v = mks(tmpl); free(tmpl); return v;
    } else {
      int fd = mkstemp(tmpl);
      if (fd < 0) { free(tmpl); RERR("fs/mktemp: failed to create temp file"); }
      close(fd);
      Val *v = mks(tmpl); free(tmpl); return v;
    }
  }

  /* Introspection */
#if defined(__wasm__)
  FN("sys/runtime") { CHK_AC(0, 0); return mks("wasm32"); }
  FN("sys/shell")   { CHK_AC(0, 0); return mks("wasm32-c"); }
#else
  FN("sys/runtime") { CHK_AC(0, 0); return mks("c"); }
  FN("sys/shell")   { CHK_AC(0, 0); return mks("native-c"); }
#endif
  FN("host/call") {
    CHK_AC(2, 3);
    EXP_T(0, T_STR);
    EXP_T(1, T_STR);
#if defined(__wasm__)
    char *aj = NULL;
    if (argc == 3) {
      aj = val_to_json(args[2]);
      if (!aj) return V_NIL;
    } else {
      aj = xstrdup("null");
    }
    char *out_ptr = NULL;
    uz out_len = 0;
    int ok = shimu_host_call(A0S, A0SL, A1S, A1SL, aj, strlen(aj), &out_ptr, &out_len);
    free(aj);
    if (!ok) {
      char *emsg = out_ptr ? xstrdup_n(out_ptr, out_len) : xstrdup("host/call: port call failed");
      free(out_ptr);
      Val *er = rerr("%s", emsg);
      free(emsg);
      return er;
    }
    if (!out_ptr || out_len == 0) { free(out_ptr); return V_NIL; }
    Val *rv = json_parse_str(out_ptr, out_len);
    free(out_ptr);
    return rv;
#else
    RERR("host/call: port '%s' is not mounted", A0S);
#endif
  }
  FN("sys/os")      { CHK_AC(0, 0); return mks(CAP_OS); }
  FN("sys/arch")    { CHK_AC(0, 0); return mks(CAP_ARCH); }
  FN("sys/cwd") {
    CHK_AC(0, 0);
    char *buf = (char *)malloc(PATH_MAX);
    if (!getcwd(buf, PATH_MAX)) { free(buf); RERR("sys/cwd: getcwd failed"); }
    Val *v = mks(buf); free(buf); return v;
  }
  FN("sys/pid")     { CHK_AC(0, 0); return mki((i64)getpid()); }
  FN("sys/sleep") {
    REQ1(T_INT);
    i64 ms = A0I;
    if (ms < 0) RERR("sys/sleep: negative duration");
    if (ms > 0) {
      struct timespec ts;
      ts.tv_sec = (time_t)(ms / 1000);
      ts.tv_nsec = (long)((ms % 1000) * 1000000L);
      while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
        if (g_sig_any) {
          dispatch_pending_signals_c(env);
          CHK_ERR();
        }
      }
      if (g_sig_any) {
        dispatch_pending_signals_c(env);
        CHK_ERR();
      }
    }
    return V_NIL;
  }
  FN("sys/time") { CHK_AC(0, 0); return mki((i64)time(NULL)); }
  FN("sys/exit") {
    CHK_AC(0, 1);
    int ec = 0;
    if (argc == 1) {
      EXP_T(0, T_INT);
      ec = (int)(A0I & 255);
    }
    if (g_json_out) {
      if (ec == 0) {
        emit_json_ok(V_NIL);
      } else {
        char msg[64];
        snprintf(msg, sizeof(msg), "exit %d", ec);
        emit_json_err(msg);
      }
    }
    exit(ec);
  }
  FN("sys/version") { CHK_AC(0, 0); return mks(SHIMU_VERSION); }
  FN("sys/args")    { CHK_AC(0, 0); return g_args_list; }
  FN("sys/script-path") {
    CHK_AC(0, 0);
    if (g_script_depth <= 0 || !g_script_stack[g_script_depth - 1]) return V_NIL;
    return mks(g_script_stack[g_script_depth - 1]);
  }
  FN("sys/script-dir") {
    CHK_AC(0, 0);
    if (g_script_depth <= 0 || !g_script_stack[g_script_depth - 1]) return V_NIL;
    cstr s = g_script_stack[g_script_depth - 1];
    uz len = strlen(s);
    while (len > 1 && s[len - 1] == '/') len--;
    if (len == 0) return mks(".");
    if (len == 1 && s[0] == '/') return mks("/");
    uz slash = len;
    while (slash > 0 && s[slash - 1] != '/') slash--;
    if (slash == 0) return mks(".");
    if (slash == 1) return mks("/");
    return mk_str_n(s, slash - 1);
  }
  FN("sys/main?")   { CHK_AC(0, 0); return mk_bool(g_load_depth == 0); }
  FN("sys/home") {
    CHK_AC(0, 0);
    char hbuf[PATH_MAX + 32];
    return mks(compute_sys_home_c(hbuf, sizeof(hbuf)));
  }
  FN("sys/caps")    { CHK_AC(0, 0); return build_caps_map(); }
  FN("sys/api")     { CHK_AC(0, 0); return build_api_map(); }
  FN("sys/spec")    { CHK_AC(0, 0); return build_spec_map(); }
  FN("sys/cap?") {
    REQ1(T_STR);
    return mk_bool(get_cap_provider(A0S) != NULL);
  }

  /* Self-Compilation APIs */
  FN("self/emit-c") {
    CHK_AC(0, 0);
#ifdef SHIMU_HAS_EMBEDDED_SRC
    return mk_str_n((const char *)SHIMU_SELF_C, sizeof(SHIMU_SELF_C) - 1);
#else
    RERR("self/emit-c: embedded C source not present in this build");
#endif
  }
  FN("self/compile") {
    CHK_AC(0, 1);
    char *path = (char *)malloc(PATH_MAX + 64);
    if (argc == 1) {
      if (!expect_t(name, args[0], T_STR)) { free(path); return V_NIL; }
      snprintf(path, PATH_MAX + 64, "%s", A0S);
    } else {
      if (!require_cap("c-compiler") || !require_cap("fs-write")) { free(path); return V_NIL; }
      cstr t = getenv("TMPDIR");
      cstr tb = (t && *t) ? t : "/tmp";
      if (!require_fs_root_c(tb, 1)) { free(path); return V_NIL; }
      char ndir[PATH_MAX];
      if (mk_priv_tmpdir_c("shimu_native_", ndir, sizeof(ndir)) != 0) {
        free(path); RERR("self/compile: cannot create temp dir");
      }
      snprintf(path, PATH_MAX + 64, "%s/shimu-native", ndir);
    }
    Val *v = do_self_compile(path);
    free(path);
    return v;
  }
  FN("self/install") {
    CHK_AC(0, 1);
    char *path = (char *)malloc(PATH_MAX + 32);
    if (argc == 1) {
      if (!expect_t(name, args[0], T_STR)) { free(path); return V_NIL; }
      snprintf(path, PATH_MAX + 32, "%s", A0S);
    } else {
      cstr nb = getenv("SHIMU_NATIVE_BIN");
      if (nb && *nb) {
        snprintf(path, PATH_MAX + 32, "%s", nb);
      } else {
        char *idir = (char *)malloc(PATH_MAX);
        default_install_dir(idir, PATH_MAX);
        uz dlen = strlen(idir);
        while (dlen > 1 && idir[dlen - 1] == '/') idir[--dlen] = '\0';
        snprintf(path, PATH_MAX + 32, "%s/shimu-native", idir);
        free(idir);
      }
    }
    Val *v = do_self_compile(path);
    free(path);
    return v;
  }

  /* Capability: exec */
  FN("sh/exec") {
    REQ_CAP1("exec", T_STR);
    char *argv[] = { "sh", "-c", A0S, NULL };
    int rc = 0; uz olen = 0;
    char *out = run_argv(argv, NULL, 0, &rc, &olen);
    Val *m = mkm();
    mputi(m, "code", rc);
    mput(m, "out", mk_str_n(out, olen));
    free(out);
    return m;
  }
  FN("proc/run") {
    if (!check_argc(name, argc, 1, 2) || !require_cap("exec") || !expect_t(name, args[0], T_LIST)) return V_NIL;
    Val *opts = NULL;
    if (argc == 2) {
      EXP_T(1, T_MAP);
      opts = args[1];
    }
    return run_proc_c(args[0], opts);
  }

  /* Capability: math-float */
  FN("math/eval") {
    REQ_CAP1("math-float", T_STR);
    if (!validate_math_expr_c(A0S, A0SL)) return V_NIL;
    int rc = 0; char *out = NULL;
    if (STREQ(CAP_MATH, "python3")) {
      static cstr py_math =
        "import ast, math, operator, sys\n"
        "FNS = {k: getattr(math, k) for k in ('sin','cos','tan','asin','acos','atan','atan2','sqrt','log','log10','exp','fabs','floor','ceil','pow') if hasattr(math, k)}\n"
        "FNS.update({'abs': abs, 'int': int, 'min': min, 'max': max})\n"
        "CONSTS = {'pi': math.pi, 'e': math.e, 'E': math.e}\n"
        "OPS = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul, ast.Div: operator.truediv, ast.Mod: operator.mod, ast.Pow: math.pow}\n"
        "UOPS = {ast.UAdd: operator.pos, ast.USub: operator.neg}\n"
        "def ev(n):\n"
        "  if isinstance(n, ast.Expression): return ev(n.body)\n"
        "  if isinstance(n, ast.Constant) and isinstance(n.value, (int, float)) and not isinstance(n.value, bool): return n.value\n"
        "  if isinstance(n, ast.Name) and n.id in CONSTS: return CONSTS[n.id]\n"
        "  if isinstance(n, ast.UnaryOp) and type(n.op) in UOPS: return UOPS[type(n.op)](ev(n.operand))\n"
        "  if isinstance(n, ast.BinOp) and type(n.op) in OPS: return OPS[type(n.op)](ev(n.left), ev(n.right))\n"
        "  if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id in FNS and not n.keywords: return FNS[n.func.id](*[ev(a) for a in n.args])\n"
        "  raise ValueError('unsupported math expression')\n"
        "print('{:.12g}'.format(ev(ast.parse(sys.argv[1].replace('^', '**'), mode='eval'))))\n";
      char *argv[] = { "python3", "-I", "-W", "ignore", "-c", (char *)py_math, A0S, NULL };
      out = run_argv(argv, NULL, 0, &rc, NULL);
    } else if (STREQ(CAP_MATH, "bc")) {
      SB(in);
      sb_s(&in, "scale=10\npi=4*a(1)\ne=e(1)\n"
                "define sin(x){return s(x)}\ndefine cos(x){return c(x)}\n"
                "define exp(x){return e(x)}\ndefine log(x){return l(x)}\n"
                "define atan(x){return a(x)}\ndefine tan(x){return s(x)/c(x)}\n"
                "define log10(x){return l(x)/l(10)}\n"
                "define abs(x){if(x<0)return -x;return x}\n"
                "define fabs(x){if(x<0)return -x;return x}\n"
                "define min(a,b){if(a<b)return a;return b}\n"
                "define max(a,b){if(a>b)return a;return b}\n"
                "define int(x){auto s;s=scale;scale=0;x=x/1;scale=s;return x}\n"
                "define floor(x){auto i;i=int(x);if(x<0&&x!=i)return i-1;return i}\n"
                "define ceil(x){auto i;i=int(x);if(x>0&&x!=i)return i+1;return i}\n"
                "define pow(a,b){if(b==int(b))return a^int(b);return e(b*l(a))}\n"
                "define asin(x){if(x==1)return 2*a(1);if(x==-1)return -2*a(1);return a(x/sqrt(1-x*x))}\n"
                "define acos(x){return 2*a(1)-asin(x)}\n");
      sb_s(&in, A0S); sb_c(&in, '\n');
      char *argv[] = { "bc", "-l", NULL };
      out = run_argv(argv, in.data, in.len, &rc, NULL);
      free(in.data);
      if (rc == 0) {
        uz bi = 0; int ok = 0;
        for (; out[bi]; bi++) {
          u8 bc = (u8)out[bi];
          if ((bc >= '0' && bc <= '9') || bc == '.' || bc == '-') ok = 1;
          else if (bc != '\\' && bc != ' ' && bc != '\t' && bc != '\n' && bc != '\r') { ok = 0; break; }
        }
        if (!ok) rc = 1;
      }
    } else {
      SB(prog);
      sb_s(&prog, "function abs(x){return x<0?-x:x} function fabs(x){return x<0?-x:x} function floor(x){return (x>=0||x==int(x))?int(x):int(x)-1} function ceil(x){return (x<=0||x==int(x))?int(x):int(x)+1} function pow(a,b){return a^b} function min(a,b){return a<b?a:b} function max(a,b){return a>b?a:b} function tan(x){return sin(x)/cos(x)} function log10(x){return log(x)/log(10)} function asin(x){return atan2(x,sqrt(1-x*x))} function acos(x){return atan2(sqrt(1-x*x),x)} BEGIN { pi = 3.14159265358979323846; e = 2.71828182845904523536; E = e; printf \"%.12g\", (");
      sb_s(&prog, A0S);
      sb_s(&prog, ") }");
      char *argv[] = { (char *)CAP_MATH, prog.data, NULL };
      out = run_argv(argv, NULL, 0, &rc, NULL);
      free(prog.data);
    }
    strip_trailing_nl(out);
    if (rc != 0) { Val *e = rerr("math/eval: %s", out); free(out); return e; }
    Val *v = mks(out); free(out); return v;
  }

  /* Capability: json-query */
  FN("json/query") {
    if (!req2_cap(name, "json-query", args, argc, T_STR, T_STR)) return V_NIL;
    int rc = 0; char *out = NULL;
    if (STREQ(CAP_JSON_Q, "jq")) {
      char *argv[] = { "jq", "-r", "--", A1S, NULL };
      out = run_argv(argv, A0S, A0SL, &rc, NULL);
    } else {
      static cstr py_jq =
        "import json, sys, re\n"
        "obj = json.loads(sys.argv[1])\n"
        "q = sys.argv[2].strip()\n"
        "if q.startswith('.'): q = q[1:]\n"
        "for tok in [t for t in re.split(r'\\.|\\[|\\]', q) if t]:\n"
        "  if obj is None: break\n"
        "  if isinstance(obj, list):\n"
        "    idx = int(tok)\n"
        "    obj = obj[idx] if -len(obj) <= idx < len(obj) else None\n"
        "  elif isinstance(obj, dict):\n"
        "    obj = obj.get(tok, None)\n"
        "  else:\n"
        "    raise TypeError('cannot index non-container')\n"
        "print(obj if isinstance(obj, str) else json.dumps(obj))\n";
      char *argv[] = { "python3", "-I", "-W", "ignore", "-c", (char *)py_jq, A0S, A1S, NULL };
      out = run_argv(argv, NULL, 0, &rc, NULL);
    }
    strip_trailing_nl(out);
    if (rc != 0) { Val *e = rerr("json/query: %s", out); free(out); return e; }
    Val *v = mks(out); free(out); return v;
  }

  /* Capability: http */
  static cstr PY_HTTP_SIMPLE =
    "import urllib.request as u,urllib.error as e,sys\n"
    "class R(u.HTTPRedirectHandler):\n"
    " def redirect_request(s,r,f,c,m,h,n):\n"
    "  if not n.lower().startswith(('http://','https://')): raise e.URLError('disallowed redirect scheme')\n"
    "  return super().redirect_request(r,f,c,m,h,n)\n"
    "req=sys.argv[1] if len(sys.argv)==2 else u.Request(sys.argv[1],data=sys.argv[2].encode(),headers={'Content-Type':sys.argv[3]})\n"
    "with u.build_opener(R()).open(req) as resp: sys.stdout.write(resp.read().decode('utf-8','replace'))";
  FN("http/get") {
    REQ_CAP1("http", T_STR);
    if (!validate_http_url_c(A0S, A0SL, "http/get")) return V_NIL;
    int rc = 0; uz olen = 0; char *out = NULL;
    if (STREQ(CAP_HTTP, "curl")) {
      char *argv[] = { "curl", "-fsSLg", "--proto", "=http,https", "--proto-redir", "=http,https", "--", A0S, NULL };
      out = run_argv(argv, NULL, 0, &rc, &olen);
    } else if (STREQ(CAP_HTTP, "wget")) {
      Val *req = mkm(); mput(req, "url", args[0]);
      Val *r = run_http_req_c(req, "http/get");
      CHK_ERR();
      int f = 0; Val *st = mget(r, "status", &f);
      if (st && st->u.i >= 400) RERR("http/get: HTTP %lld", st->u.i);
      return mget(r, "body", &f);
    } else {
      char *argv[] = { "python3", "-I", "-W", "ignore", "-c", (char *)PY_HTTP_SIMPLE, A0S, NULL };
      out = run_argv(argv, NULL, 0, &rc, &olen);
    }
    if (rc != 0) { strip_trailing_nl(out); Val *e = rerr("http/get: %s", out); free(out); return e; }
    Val *v = mk_str_n(out, olen); free(out); return v;
  }
  FN("http/post") {
    if (!check_argc(name, argc, 2, 3) || !require_cap("http") || !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR)) return V_NIL;
    if (!validate_http_url_c(A0S, A0SL, "http/post")) return V_NIL;
    cstr ct = "application/json";
    if (argc == 3) {
      EXP_T(2, T_STR);
      ct = SS(args[2]);
      if (strchr(ct, '\r') || strchr(ct, '\n')) RERR("http/post: invalid newline in content-type");
    }
    int rc = 0; uz olen = 0; char *out = NULL;
    if (STREQ(CAP_HTTP, "curl")) {
      SB(hdr); sb_s(&hdr, "Content-Type: "); sb_s(&hdr, ct);
      char *argv[] = { "curl", "-fsSLg", "--proto", "=http,https", "--proto-redir", "=http,https", "-H", hdr.data, "--data-binary", "@-", "--", A0S, NULL };
      out = run_argv(argv, A1S, A1SL, &rc, &olen);
      free(hdr.data);
    } else if (STREQ(CAP_HTTP, "wget")) {
      Val *req = mkm(), *hm = mkm();
      mputs(hm, "Content-Type", ct);
      mputs(req, "method", "POST");
      mput(req, "url", args[0]);
      mput(req, "body", args[1]);
      mput(req, "headers", hm);
      Val *r = run_http_req_c(req, "http/post");
      CHK_ERR();
      int f = 0; Val *st = mget(r, "status", &f);
      if (st && st->u.i >= 400) RERR("http/post: HTTP %lld", st->u.i);
      return mget(r, "body", &f);
    } else {
      char *argv[] = { "python3", "-I", "-W", "ignore", "-c", (char *)PY_HTTP_SIMPLE, A0S, A1S, (char *)ct, NULL };
      out = run_argv(argv, NULL, 0, &rc, &olen);
    }
    if (rc != 0) { strip_trailing_nl(out); Val *e = rerr("http/post: %s", out); free(out); return e; }
    Val *v = mk_str_n(out, olen); free(out); return v;
  }
  FN("http/req") {
    REQ_CAP1("http", T_MAP);
    return run_http_req_c(args[0], "http/req");
  }
  FN("http/download") {
    CHK_AC(2, 3);
    if (!require_cap("http") || !require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_STR);
    Val *req = mkm();
    mput(req, "url", args[0]);
    mput(req, "out_file", args[1]);
    if (argc == 3) {
      EXP_T(2, T_MAP);
      static cstr okeys[] = {"method", "headers", "body", "timeout_ms", NULL};
      for (int k = 0; okeys[k]; k++) {
        int f = 0; Val *ov = mget(args[2], okeys[k], &f);
        if (f) mput(req, okeys[k], ov);
      }
    }
    Val *r = run_http_req_c(req, "http/download");
    CHK_ERR();
    Val *out = mkm();
    int f = 0;
    mput(out, "status", mget(r, "status", &f));
    mput(out, "headers", mget(r, "headers", &f));
    mput(out, "bytes", mget(r, "bytes", &f));
    return out;
  }

  /* Capability: git */
  if (IS("git/status") || IS("git/rev")) {
    if (!check_argc(name, argc, 0, 1) || !require_cap("git")) return V_NIL;
    cstr dir = ".";
    if (argc == 1) { EXP_T(0, T_STR); dir = A0S; }
    if (!require_fs_root_c(dir, 1)) return V_NIL;
    int rc = 0; char *out = NULL;
    char ceil_buf[PATH_MAX + 8];
    cstr git_env[24];
    cstr *use_env = NULL;
    if (g_fs_root) {
      uz ei = 0;
      git_env[ei++] = "!GIT_DIR"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_WORK_TREE"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_COMMON_DIR"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_INDEX_FILE"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_OBJECT_DIRECTORY"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_ALTERNATE_OBJECT_DIRECTORIES"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_CONFIG_GLOBAL"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_CONFIG_SYSTEM"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_CONFIG_PARAMETERS"; git_env[ei++] = "";
      git_env[ei++] = "!GIT_CONFIG_COUNT"; git_env[ei++] = "";
      if (!STREQ(g_fs_root, "/")) {
        cstr sl = strrchr(g_fs_root, '/');
        if (sl && sl > g_fs_root) {
          uz cl = (uz)(sl - g_fs_root);
          if (cl >= sizeof(ceil_buf)) cl = sizeof(ceil_buf) - 1;
          memcpy(ceil_buf, g_fs_root, cl);
          ceil_buf[cl] = '\0';
        } else {
          snprintf(ceil_buf, sizeof(ceil_buf), "/");
        }
        git_env[ei++] = "GIT_CEILING_DIRECTORIES"; git_env[ei++] = ceil_buf;
      }
      git_env[ei] = NULL;
      use_env = git_env;
    }
    FN("git/status") {
      char *argv[] = { "git", "-C", (char *)dir, "status", "--short", NULL };
      out = run_argv_env(argv, use_env, NULL, 0, &rc, NULL);
    } else {
      char *argv[] = { "git", "-C", (char *)dir, "rev-parse", "--short", "HEAD", NULL };
      out = run_argv_env(argv, use_env, NULL, 0, &rc, NULL);
    }
    strip_trailing_nl(out);
    if (rc != 0) { Val *e = rerr("%s: %s", name, out); free(out); return e; }
    Val *v = mks(out); free(out); return v;
  }

  /* Capability: fs-rich (native C!) */
  FN("fs/list") {
    if (!check_argc(name, argc, 1, 1) || !require_cap("fs-read") || !require_cap("fs-rich") || !expect_t(name, args[0], T_STR)) return V_NIL;
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
#if defined(__wasm__)
    char norm[PATH_MAX];
    wasm_vfs_norm(A0S, norm, sizeof(norm));
    if (!wasm_vfs_is_dir(norm)) RERR("fs/list: not a directory '%s'", A0S);
    size_t nl = strlen(norm);
    Val *l = mkl();
    for (size_t i = 0; i < g_wasm_vfs_len; i++) {
      const char *ep = g_wasm_vfs[i].path;
      const char *rest = NULL;
      if (nl == 1 && norm[0] == '/') {
        if (ep[0] == '/') rest = ep + 1;
      } else if (strncmp(ep, norm, nl) == 0 && ep[nl] == '/') {
        rest = ep + nl + 1;
      }
      if (!rest || !*rest) continue;
      const char *sl = strchr(rest, '/');
      size_t clen = sl ? (size_t)(sl - rest) : strlen(rest);
      int dup = 0;
      FOR(k, LL(l)) {
        if (LI(l, k)->u.str.len == clen && memcmp(LI(l, k)->u.str.s, rest, clen) == 0) { dup = 1; break; }
      }
      if (!dup) lpush(l, mk_str_n(rest, clen));
    }
    if (LL(l) > 1) qsort(l->u.list.items, LL(l), sizeof(Val *), cmp_val_str_ptr);
    return l;
#else
    DIR *d = opendir(A0S);
    if (!d) {
      if (errno == EACCES || errno == EPERM)
        RERR("fs/list: cannot list '%s': permission denied", A0S);
      RERR("fs/list: not a directory '%s'", A0S);
    }
    Val *l = mkl();
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (STREQ(de->d_name, ".") || STREQ(de->d_name, "..")) continue;
      lpush(l, mks(de->d_name));
    }
    closedir(d);
    if (LL(l) > 1) qsort(l->u.list.items, LL(l), sizeof(Val *), cmp_val_str_ptr);
    return l;
#endif
  }
  FN("fs/mkdir") {
    if (!check_argc(name, argc, 1, 1) || !require_cap("fs-write") || !require_cap("fs-rich") || !expect_t(name, args[0], T_STR)) return V_NIL;
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    if (mkdir_p(A0S) != 0) RERR("fs/mkdir: failed for '%s'", A0S);
    return V_TRUE;
  }
  FN("fs/mv") {
    if (!check_argc(name, argc, 2, 2) || !require_cap("fs-write") || !require_cap("fs-rich") || !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR)) return V_NIL;
    struct stat mv_lst;
    int mv_lnk = (lstat(A0S, &mv_lst) == 0 && S_ISLNK(mv_lst.st_mode));
    int mv_root = 0;
    if (!require_fs_root_ex_c(A0S, mv_lnk ? 0 : 1, &mv_root)) return V_NIL;
    if (g_fs_root && !mv_lnk && mv_root) RERR("fs/mv: cannot move fs-root itself");
    if (!require_fs_root_c(A1S, 1)) return V_NIL;
    if (g_fs_root && mv_lnk) {
      char lbuf[PATH_MAX + 1];
      ssize_t ln = readlink(A0S, lbuf, PATH_MAX);
      if (ln <= 0) RERR("path outside fs-root: %s", A0S);
      lbuf[ln] = '\0';
      if (lbuf[0] == '/') {
        if (!require_fs_root_c(lbuf, 1)) return V_NIL;
      } else {
        SB(csb);
        struct stat dst_st;
        if (stat(A1S, &dst_st) == 0 && S_ISDIR(dst_st.st_mode)) {
          sb_s(&csb, A1S);
        } else {
          cstr sl = strrchr(A1S, '/');
          if (!sl) sb_s(&csb, ".");
          else if (sl == A1S) sb_s(&csb, "/");
          else sb_n(&csb, A1S, (uz)(sl - A1S));
        }
        if (csb.len == 0 || csb.data[csb.len - 1] != '/') sb_c(&csb, '/');
        sb_s(&csb, lbuf);
        int ok = require_fs_root_c(csb.data, 1);
        free(csb.data);
        if (!ok) return V_NIL;
      }
    }
    if (mv_path_c(A0S, A1S) != 0)
      RERR("fs/mv: failed '%s' -> '%s'", A0S, A1S);
    return V_TRUE;
  }
  FN("fs/rm") {
    if (!check_argc(name, argc, 1, 1) || !require_cap("fs-write") || !require_cap("fs-rich") || !expect_t(name, args[0], T_STR)) return V_NIL;
    struct stat rm_lst;
    int rm_lnk = (lstat(A0S, &rm_lst) == 0 && S_ISLNK(rm_lst.st_mode));
    int rm_root = 0;
    if (!require_fs_root_ex_c(A0S, rm_lnk ? 0 : 1, &rm_root)) return V_NIL;
    if (g_fs_root && !rm_lnk && rm_root) RERR("fs/rm: cannot remove fs-root itself");
    if (rm_rf(A0S) != 0) RERR("fs/rm: failed for '%s'", A0S);
    return V_TRUE;
  }

  return V_UNHANDLED;
}
