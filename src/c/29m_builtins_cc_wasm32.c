/* @doc-c-module C99 Stage-0 WebAssembly (wasm32/WASI) Backend | Zero-Emscripten, zero-LLVM Stage-0 C0 compiler emitting standalone WebAssembly 1.0 MVP + WASI Preview 1 (.wasm) executables running natively in browsers (WebAssembly.instantiate), Node.js, Deno, Bun, and wasmtime. */
/* ---- Stage-0 WebAssembly (wasm32 / wasi_snapshot_preview1) Backend ------- */

static const char CC_WASM32_PRE_1[] =
"void exit(int c) { _shimu_wasi(0, c, 0, 0); }\n"
"long write(int fd, void *buf, long n) { return _shimu_wasi(1, fd, (long)buf, n); }\n"
"long read(int fd, void *buf, long n) { return _shimu_wasi(2, fd, (long)buf, n); }\n"
"long strlen(char *s) { long n = 0; while (s[n]) n++; return n; }\n"
"int strcmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }\n"
"int strncmp(char *a, char *b, long n) { while (n > 0 && *a && *a == *b) { a++; b++; n--; } if (n <= 0) return 0; return (unsigned char)*a - (unsigned char)*b; }\n"
"char *strcpy(char *d, char *s) { char *r = d; while ((*d++ = *s++) != 0) {} return r; }\n"
"void *memcpy(void *d, void *s, long n) { char *a = (char *)d; char *b = (char *)s; long i = 0; while (i < n) { a[i] = b[i]; i++; } return d; }\n"
"void *memset(void *d, int c, long n) { char *a = (char *)d; long i = 0; while (i < n) { a[i] = (char)c; i++; } return d; }\n"
"int memcmp(void *a, void *b, long n) { unsigned char *p = (unsigned char *)a; unsigned char *q = (unsigned char *)b; long i = 0; while (i < n) { if (p[i] != q[i]) return p[i] - q[i]; i++; } return 0; }\n"
"void *malloc(long n) {\n"
"  if (n <= 0) n = 1;\n"
"  if (n > 1073741824) return 0;\n"
"  long tot = ((n + 15) & -16) + 16;\n"
"  unsigned long base = (unsigned long)_shimu_wasi(3, tot, 0, 0);\n"
"  if (!base) return 0;\n"
"  *((long *)base) = n;\n"
"  return (void *)(base + 16UL);\n"
"}\n"
"void *calloc(long cnt, long sz) { if (cnt < 0 || sz < 0) return 0; if (cnt > 0 && sz > 1073741824 / cnt) return 0; long n = cnt * sz; void *p = malloc(n); if (p) memset(p, 0, n); return p; }\n"
"void *realloc(void *p, long n) {\n"
"  if (!p) return malloc(n);\n"
"  long old = *(((long *)p) - 2);\n"
"  if (n <= old) return p;\n"
"  void *q = malloc(n);\n"
"  if (!q) return 0;\n"
"  memcpy(q, p, old);\n"
"  return q;\n"
"}\n"
"void free(void *p) { (void)p; }\n";

static const char CC_WASM32_PRE_2[] =
"int putchar(int c) { char b = (char)c; return (int)write(1, &b, 1); }\n"
"int puts(char *s) { write(1, s, strlen(s)); putchar(10); return 0; }\n"
"long atoi(char *s) {\n"
"  long neg = 0; long v = 0;\n"
"  while (*s == 32 || *s == 9 || *s == 10 || *s == 13) s++;\n"
"  if (*s == 45) { neg = 1; s++; } else if (*s == 43) s++;\n"
"  while (*s >= 48 && *s <= 57) { v = v * 10 + (*s - 48); s++; }\n"
"  return neg ? -v : v;\n"
"}\n"
"int _cc_putu_w(unsigned long v, unsigned long base, char *digs, int neg, int w, int left, int zpad) {\n"
"  char buf[32]; int n = 0;\n"
"  if (v == 0) { buf[n++] = 48; }\n"
"  else { while (v > 0) { buf[n++] = digs[v % base]; v = v / base; } }\n"
"  int tot = n + (neg ? 1 : 0);\n"
"  int pad = w > tot ? w - tot : 0;\n"
"  if (!left && !zpad) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  if (neg) putchar(45);\n"
"  if (!left && zpad) { int k = 0; while (k < pad) { putchar(48); k++; } }\n"
"  int i = n - 1; while (i >= 0) { putchar(buf[i]); i--; }\n"
"  if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"  return tot + pad;\n"
"}\n"
"int printf(char *fmt, ...) {\n"
"  long *ap = ((long *)&fmt) + 1;\n"
"  int out = 0;\n"
"  while (*fmt) {\n"
"    if (*fmt != 37) { putchar(*fmt); out++; fmt++; continue; }\n"
"    fmt++;\n"
"    int left = 0; int zpad = 0; int w = 0;\n"
"    while (*fmt == 45 || *fmt == 43 || *fmt == 32 || *fmt == 35 || *fmt == 48) {\n"
"      if (*fmt == 45) left = 1;\n"
"      else if (*fmt == 48) zpad = 1;\n"
"      fmt++;\n"
"    }\n"
"    while (*fmt >= 48 && *fmt <= 57) { w = w * 10 + (*fmt - 48); fmt++; }\n"
"    if (*fmt == 46) { fmt++; while (*fmt >= 48 && *fmt <= 57) fmt++; }\n"
"    int is_l = 0;\n"
"    while (*fmt == 108) { is_l = 1; fmt++; }\n"
"    if (*fmt == 0) break;\n"
"    if (*fmt == 37) { putchar(37); out++; }\n"
"    else if (*fmt == 99) { putchar((int)*ap++); out++; }\n"
"    else if (*fmt == 115) {\n"
"      char *s = (char *)*ap++; if (!s) s = \"(null)\";\n"
"      long l = strlen(s); int pad = w > (int)l ? w - (int)l : 0;\n"
"      if (!left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      write(1, s, l);\n"
"      if (left) { int k = 0; while (k < pad) { putchar(32); k++; } }\n"
"      out = out + (int)l + pad;\n"
"    } else if (*fmt == 100 || *fmt == 105) {\n"
"      long v = is_l ? *ap++ : (long)((int)*ap++);\n"
"      unsigned long uv = v < 0 ? (unsigned long)(0 - v) : (unsigned long)v;\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", v < 0 ? 1 : 0, w, left, zpad);\n"
"    } else if (*fmt == 117) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 10, \"0123456789\", 0, w, left, zpad);\n"
"    } else if (*fmt == 120 || *fmt == 88) {\n"
"      unsigned long uv = is_l ? (unsigned long)*ap++ : (unsigned long)((unsigned int)*ap++);\n"
"      out = out + _cc_putu_w(uv, 16, *fmt == 88 ? \"0123456789ABCDEF\" : \"0123456789abcdef\", 0, w, left, zpad);\n"
"    } else if (*fmt == 112) {\n"
"      unsigned long uv = (unsigned long)*ap++;\n"
"      write(1, \"0x\", 2); out = out + 2 + _cc_putu_w(uv, 16, \"0123456789abcdef\", 0, 0, 0, 0);\n"
"    } else { putchar(37); putchar(*fmt); out = out + 2; }\n"
"    fmt++;\n"
"  }\n"
"  return out;\n"
"}\n";

/* ---- Per-Function Wasm Body & Fixup Context ------------------------------ */
typedef struct {
  u8 *b;
  uz len, cap;
} WBuf;

typedef struct {
  int fidx;   /* index into WasmCtx.bodies (0..nfuncs-1) */
  uz off;     /* byte offset of 5-byte padded SLEB128 inside body */
  int kind;   /* FIX_RO_ABS64, FIX_DA_ABS64, FIX_BSS_ABS64, FIX_FUNC_ABS64 */
  uz target;
} WFix;

typedef struct {
  CcCtx *c;
  WBuf *bodies;
  int nbodies, bcap;
  WBuf *cur;      /* active function body */
  int cur_fidx;   /* active func index in c->funcs */
  WFix *fixs;
  int nfixs, fcap;
  int ctl_depth;
  int brk_sp, brk_depths[64];
  int cnt_sp, cnt_depths[64];
  int lv_kind;    /* 0=none, 1=addr(lv_bpos), 2=array */
  int lv_type;
  uz lv_bpos;     /* body len BEFORE load was appended */
  uz lv_end;      /* body len AFTER load was appended */
  int lv_arr_sz;
  int frame_sz;
} WasmCtx;

static void wb_put1(WBuf *w, u8 v) {
  if (w->len >= w->cap) { w->cap = w->cap ? w->cap * 2 : 128; w->b = (u8 *)xrealloc(w->b, w->cap); }
  w->b[w->len++] = v;
}
static void wb_putn(WBuf *w, const u8 *src, uz n) {
  for (uz i = 0; i < n; i++) wb_put1(w, src[i]);
}
static void wb_uleb(WBuf *w, u64 v) {
  do {
    u8 byte = (u8)(v & 0x7Fu);
    v >>= 7;
    if (v != 0) byte |= 0x80u;
    wb_put1(w, byte);
  } while (v != 0);
}
static void wb_sleb(WBuf *w, i64 v) {
  int more = 1;
  while (more) {
    u8 byte = (u8)((u64)v & 0x7FULL);
    v = (v < 0) ? (i64)(~((~(u64)v) >> 7)) : (i64)((u64)v >> 7);
    if ((v == 0 && (byte & 0x40) == 0) || (v == -1 && (byte & 0x40) != 0)) more = 0;
    else byte |= 0x80u;
    wb_put1(w, byte);
  }
}
static void wb_sleb5_pad(WBuf *w, u32 v) {
  /* Fixed 5-byte signed LEB128 for non-negative 0..134217727 (patchable in-place!) */
  wb_put1(w, (u8)((v & 0x7Fu) | 0x80u));
  wb_put1(w, (u8)(((v >> 7) & 0x7Fu) | 0x80u));
  wb_put1(w, (u8)(((v >> 14) & 0x7Fu) | 0x80u));
  wb_put1(w, (u8)(((v >> 21) & 0x7Fu) | 0x80u));
  wb_put1(w, (u8)((v >> 28) & 0x07u));
}
static void wb_patch_sleb5(u8 *b, uz off, u32 v) {
  b[off + 0] = (u8)((v & 0x7Fu) | 0x80u);
  b[off + 1] = (u8)(((v >> 7) & 0x7Fu) | 0x80u);
  b[off + 2] = (u8)(((v >> 14) & 0x7Fu) | 0x80u);
  b[off + 3] = (u8)(((v >> 21) & 0x7Fu) | 0x80u);
  b[off + 4] = (u8)((v >> 28) & 0x07u);
}
static void wb_str(WBuf *w, cstr s) {
  uz n = strlen(s);
  wb_uleb(w, n);
  wb_putn(w, (const u8 *)s, n);
}
static void wb_section(WBuf *mod, u8 id, WBuf *sec) {
  wb_put1(mod, id);
  wb_uleb(mod, sec->len);
  wb_putn(mod, sec->b, sec->len);
}

static void w_add_fix(WasmCtx *wc, int kind, uz off, uz target) {
  if (wc->nfixs >= wc->fcap) {
    wc->fcap = wc->fcap ? wc->fcap * 2 : 64;
    wc->fixs = (WFix *)xrealloc(wc->fixs, (uz)wc->fcap * sizeof(WFix));
  }
  wc->fixs[wc->nfixs].fidx = wc->cur_fidx;
  wc->fixs[wc->nfixs].off = off;
  wc->fixs[wc->nfixs].kind = kind;
  wc->fixs[wc->nfixs].target = target;
  wc->nfixs++;
}

static void w_ensure_body(WasmCtx *wc, int fid) {
  while (wc->nbodies <= fid) {
    if (wc->nbodies >= wc->bcap) {
      wc->bcap = wc->bcap ? wc->bcap * 2 : 32;
      wc->bodies = (WBuf *)xrealloc(wc->bodies, (uz)wc->bcap * sizeof(WBuf));
    }
    memset(&wc->bodies[wc->nbodies], 0, sizeof(WBuf));
    wc->nbodies++;
  }
}

/* ---- Wasm Codegen Helpers (All C values are i64 on Wasm operand stack) --- */
static void w_i32_const(WBuf *w, i64 v) { wb_put1(w, 0x41); wb_sleb(w, v); }
static void w_i64_const(WBuf *w, i64 v) { wb_put1(w, 0x42); wb_sleb(w, v); }
static void w_lget(WBuf *w, u32 i) { wb_put1(w, 0x20); wb_uleb(w, i); }
static void w_lset(WBuf *w, u32 i) { wb_put1(w, 0x21); wb_uleb(w, i); }
static void w_ltee(WBuf *w, u32 i) { wb_put1(w, 0x22); wb_uleb(w, i); }
static void w_gget(WBuf *w, u32 i) { wb_put1(w, 0x23); wb_uleb(w, i); }
static void w_gset(WBuf *w, u32 i) { wb_put1(w, 0x24); wb_uleb(w, i); }

static void w_emit_load(WBuf *w, int t) {
  /* Stack: [addr:i64] -> [val:i64] */
  wb_put1(w, 0xA7); /* i32.wrap_i64 */
  if (cc_t_is_ptr_like(t)) { wb_put1(w, 0x29); wb_put1(w, 0); wb_put1(w, 0); return; }
  switch (cc_t_base(t)) {
  case CCT_I8:  wb_put1(w, 0x30); wb_put1(w, 0); wb_put1(w, 0); break;
  case CCT_U8:  wb_put1(w, 0x31); wb_put1(w, 0); wb_put1(w, 0); break;
  case CCT_I16: wb_put1(w, 0x32); wb_put1(w, 0); wb_put1(w, 0); break;
  case CCT_U16: wb_put1(w, 0x33); wb_put1(w, 0); wb_put1(w, 0); break;
  case CCT_I32: wb_put1(w, 0x34); wb_put1(w, 0); wb_put1(w, 0); break;
  case CCT_U32: wb_put1(w, 0x35); wb_put1(w, 0); wb_put1(w, 0); break;
  default:      wb_put1(w, 0x29); wb_put1(w, 0); wb_put1(w, 0); break;
  }
}

static void w_emit_store(WBuf *w, int t) {
  /* Stack: [addr:i64, val:i64] -> [val:i64] (preserves stored val!) */
  w_lset(w, 1);     /* $t0 = val */
  wb_put1(w, 0xA7); /* i32.wrap_i64(addr) */
  w_lget(w, 1);     /* push val */
  if (cc_t_is_ptr_like(t)) {
    wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0);
  } else {
    switch (cc_t_base(t)) {
    case CCT_I8: case CCT_U8:   wb_put1(w, 0x3C); wb_put1(w, 0); wb_put1(w, 0); break;
    case CCT_I16: case CCT_U16: wb_put1(w, 0x3D); wb_put1(w, 0); wb_put1(w, 0); break;
    case CCT_I32: case CCT_U32: wb_put1(w, 0x3E); wb_put1(w, 0); wb_put1(w, 0); break;
    default:                    wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0); break;
    }
  }
  w_lget(w, 1); /* leave val on stack */
}

static void w_emit_cast(WBuf *w, int t) {
  if (cc_t_is_ptr_like(t) || cc_t_is_struct_val(t)) return;
  switch (cc_t_base(t)) {
  case CCT_I8:  w_i64_const(w, 56); wb_put1(w, 0x86); w_i64_const(w, 56); wb_put1(w, 0x87); break;
  case CCT_U8:  w_i64_const(w, 255); wb_put1(w, 0x83); break;
  case CCT_I16: w_i64_const(w, 48); wb_put1(w, 0x86); w_i64_const(w, 48); wb_put1(w, 0x87); break;
  case CCT_U16: w_i64_const(w, 65535); wb_put1(w, 0x83); break;
  case CCT_I32: wb_put1(w, 0xA7); wb_put1(w, 0xAC); break;
  case CCT_U32: wb_put1(w, 0xA7); wb_put1(w, 0xAD); break;
  default: break;
  }
}

static void w_emit_local_addr(WBuf *w, int rbp_off) {
  /* Param (rbp_off >= 16) -> $fp + (rbp_off - 16); local (rbp_off < 0) -> $fp + rbp_off */
  w_lget(w, 0); /* $fp: i32 */
  if (rbp_off >= 16) {
    int po = rbp_off - 16;
    if (po > 0) { w_i32_const(w, po); wb_put1(w, 0x6A); }
  } else {
    w_i32_const(w, -rbp_off); wb_put1(w, 0x6B);
  }
  wb_put1(w, 0xAD); /* i64.extend_i32_u */
}

static void w_emit_to_bool_i32(WBuf *w) {
  /* Stack: [v:i64] -> [v != 0 : i32] */
  wb_put1(w, 0x50); /* i64.eqz */
  wb_put1(w, 0x45); /* i32.eqz */
}

static int w_expr(WasmCtx *wc);
static int w_assign(WasmCtx *wc);
static int w_unary(WasmCtx *wc);

static int w_emit_call(WasmCtx *wc, int fn_id, int is_ind, int ind_ret) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int call_ln = cc_pk(c)->line;
  int nargs = 0;
  /* If indirect call, fnptr (table index = 1+fid) is currently on Wasm stack! Save into $sp or local?
     Wait: nested calls in args could clobber a single local! Push fnptr onto shadow stack FIRST! */
  if (is_ind) {
    w_lset(w, 1);
    w_gget(w, 0); w_i32_const(w, 8); wb_put1(w, 0x6B); w_gset(w, 0);
    w_gget(w, 0); w_lget(w, 1); wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0);
  }
  /* Evaluate all args onto Wasm operand stack (left-to-right; nested calls can't clobber Wasm stack!) */
  if (!cc_at(c, TK_RPAREN)) {
    for (;;) {
      (void)w_assign(wc);
      if (c->err) return CCT_I32;
      nargs++;
      if (!cc_eat(c, TK_COMMA)) break;
    }
  }
  cc_expect(c, TK_RPAREN, "')'");
  if (!is_ind && fn_id >= 0 && c->funcs[fn_id].nparams >= 0) {
    int exp_n = c->funcs[fn_id].nparams;
    if (c->funcs[fn_id].is_vararg) {
      if (nargs < exp_n) { cc_err(c, call_ln, "too few arguments to '%s'", c->funcs[fn_id].name); return CCT_I32; }
    } else if (nargs != exp_n) {
      cc_err(c, call_ln, "wrong number of arguments to '%s' (expected %d, got %d)", c->funcs[fn_id].name, exp_n, nargs);
      return CCT_I32;
    }
  }
  if (nargs > 0) {
    w_gget(w, 0); w_i32_const(w, nargs * 8); wb_put1(w, 0x6B); w_gset(w, 0);
    for (int k = nargs - 1; k >= 0; k--) {
      w_lset(w, 1); /* pop arg k into $t0 */
      w_gget(w, 0); w_lget(w, 1);
      wb_put1(w, 0x37); wb_put1(w, 0); wb_uleb(w, (u64)(k * 8));
    }
  }
  if (is_ind) {
    /* Load saved fnptr at $sp + nargs*8, wrap to i32, call_indirect (type 3, table 0) */
    w_gget(w, 0); wb_put1(w, 0x28); wb_put1(w, 0); wb_uleb(w, (u64)(nargs * 8));
    wb_put1(w, 0x11); wb_put1(w, 3); wb_put1(w, 0);
    w_gget(w, 0); w_i32_const(w, (nargs + 1) * 8); wb_put1(w, 0x6A); w_gset(w, 0);
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
    return ind_ret;
  } else {
    /* Func index in Wasm: 0..2=WASI imports, 3=_start, 4=_shimu_wasi, 5+fid=C funcs (note _shimu_wasi has fn_id=0 -> map specially!) */
    u32 wfn = (STREQ(c->funcs[fn_id].name, "_shimu_wasi")) ? 4u : (u32)(5 + fn_id);
    wb_put1(w, 0x10); wb_uleb(w, wfn);
    if (nargs > 0) {
      w_gget(w, 0); w_i32_const(w, nargs * 8); wb_put1(w, 0x6A); w_gset(w, 0);
    }
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
    return c->funcs[fn_id].ret_type;
  }
}

static void w_emit_inc_dec(WasmCtx *wc, int is_inc, int is_post, int t) {
  /* Stack has [addr:i64] */
  WBuf *w = wc->cur;
  i64 step = cc_t_is_deref_ptr(t) ? (i64)cc_type_size(wc->c, cc_t_ptr_dec(t)) : 1;
  w_ltee(w, 2);           /* $t1 = addr */
  w_emit_load(w, t);      /* push old */
  if (is_post) {
    w_lset(w, 1);         /* $t0 = old */
    w_lget(w, 2);         /* addr */
    w_lget(w, 1); w_i64_const(w, step); wb_put1(w, is_inc ? 0x7C : 0x7D);
    w_emit_cast(w, t);
    /* store without clobbering $t0: swap via $t1 */
    w_lset(w, 2);         /* $t1 = new */
    wb_put1(w, 0xA7);     /* (i32)addr */
    w_lget(w, 2);
    if (cc_t_is_ptr_like(t)) { wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0); }
    else switch (cc_t_base(t)) {
    case CCT_I8: case CCT_U8:   wb_put1(w, 0x3C); wb_put1(w, 0); wb_put1(w, 0); break;
    case CCT_I16: case CCT_U16: wb_put1(w, 0x3D); wb_put1(w, 0); wb_put1(w, 0); break;
    case CCT_I32: case CCT_U32: wb_put1(w, 0x3E); wb_put1(w, 0); wb_put1(w, 0); break;
    default:                    wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0); break;
    }
    w_lget(w, 1);         /* return old */
  } else {
    w_i64_const(w, step); wb_put1(w, is_inc ? 0x7C : 0x7D);
    w_emit_cast(w, t);
    w_lset(w, 1);         /* $t0 = new */
    w_lget(w, 2);         /* addr */
    w_lget(w, 1);         /* new */
    w_emit_store(w, t);   /* leaves new on stack */
  }
  wc->lv_kind = 0; wc->lv_arr_sz = 0;
}

static int w_primary(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  wc->lv_kind = 0; wc->lv_arr_sz = 0;
  if (cc_at(c, TK_NUM)) {
    i64 v = cc_pk(c)->num; int nt = cc_pk(c)->num_type; c->tpos++;
    w_i64_const(w, v);
    return nt;
  }
  if (cc_at(c, TK_STR)) {
    uz ro_off = cc_ro_add(c, cc_pk(c)->s, cc_pk(c)->slen); c->tpos++;
    wb_put1(w, 0x42); w_add_fix(wc, FIX_RO_ABS64, w->len, ro_off); wb_sleb5_pad(w, 0);
    return cc_t_mk(CCT_I8, 1);
  }
  if (cc_eat(c, TK_LPAREN)) {
    int t = w_expr(wc);
    cc_expect(c, TK_RPAREN, "')'");
    return t;
  }
  if (cc_at(c, TK_ID)) {
    char *nm = cc_pk(c)->s; c->tpos++;
    i64 ev = 0;
    if (cc_find_enum(c, nm, &ev)) { w_i64_const(w, ev); return CCT_I32; }
    int li = cc_find_loc(c, nm);
    if (li >= 0) {
      CcLocal *lc = &c->locs[li];
      w_emit_local_addr(w, lc->rbp_off);
      if (lc->arr_len > 0) {
        wc->lv_kind = 2; wc->lv_type = cc_t_ptr_inc(lc->type); wc->lv_end = w->len;
        wc->lv_arr_sz = cc_type_size(c, lc->type) * lc->arr_len;
        return cc_t_ptr_inc(lc->type);
      }
      uz pre = w->len;
      if (!cc_t_is_struct_val(lc->type)) w_emit_load(w, lc->type);
      wc->lv_kind = 1; wc->lv_type = lc->type; wc->lv_bpos = pre; wc->lv_end = w->len;
      return lc->type;
    }
    int gi = cc_find_glob(c, nm);
    if (gi >= 0) {
      CcGlobal *gl = &c->globs[gi];
      wb_put1(w, 0x42);
      w_add_fix(wc, gl->is_data ? FIX_DA_ABS64 : FIX_BSS_ABS64, w->len, gl->off);
      wb_sleb5_pad(w, 0);
      if (gl->arr_len > 0) {
        wc->lv_kind = 2; wc->lv_type = cc_t_ptr_inc(gl->type); wc->lv_end = w->len;
        wc->lv_arr_sz = cc_type_size(c, gl->type) * gl->arr_len;
        return cc_t_ptr_inc(gl->type);
      }
      uz pre = w->len;
      if (!cc_t_is_struct_val(gl->type)) w_emit_load(w, gl->type);
      wc->lv_kind = 1; wc->lv_type = gl->type; wc->lv_bpos = pre; wc->lv_end = w->len;
      return gl->type;
    }
    if (cc_eat(c, TK_LPAREN)) {
      int fi = cc_find_func(c, nm);
      if (fi < 0) fi = cc_get_or_add_func(c, nm, CCT_I32);
      return w_emit_call(wc, fi, 0, CCT_I32);
    }
    int fi = cc_find_func(c, nm);
    if (fi >= 0) {
      wb_put1(w, 0x42); w_add_fix(wc, FIX_FUNC_ABS64, w->len, (uz)fi); wb_sleb5_pad(w, 0);
      return cc_mk_fnptr(c->funcs[fi].ret_type, 0);
    }
    cc_err(c, cc_pk(c)->line, "undeclared identifier '%s'", nm);
    return CCT_I32;
  }
  cc_err(c, cc_pk(c)->line, "expected expression");
  return CCT_I32;
}

static int w_postfix(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int t = w_primary(wc);
  while (!c->err) {
    if (cc_eat(c, TK_LPAREN)) {
      if (!cc_t_is_fnptr(t)) { cc_err(c, cc_pk(c)->line, "called object is not a function"); return CCT_I32; }
      t = w_emit_call(wc, -1, 1, cc_t_fnret(t));
    } else if (cc_eat(c, TK_LBRACK)) {
      if (!cc_t_is_deref_ptr(t)) { cc_err(c, cc_pk(c)->line, "subscripted value is not a pointer"); return CCT_I32; }
      int elem_t = cc_t_ptr_dec(t);
      int esz = cc_type_size(c, elem_t);
      (void)w_expr(wc);
      cc_expect(c, TK_RBRACK, "']'");
      if (esz > 1) { w_i64_const(w, esz); wb_put1(w, 0x7E); }
      wb_put1(w, 0x7C); /* base + idx*esz */
      uz pre = w->len;
      if (!cc_t_is_struct_val(elem_t)) w_emit_load(w, elem_t);
      wc->lv_kind = 1; wc->lv_type = elem_t; wc->lv_bpos = pre; wc->lv_end = w->len; wc->lv_arr_sz = 0;
      t = elem_t;
    } else if (cc_at(c, TK_DOT) || cc_at(c, TK_ARROW)) {
      int is_arr = cc_eat(c, TK_ARROW);
      if (!is_arr) c->tpos++;
      if (!cc_at(c, TK_ID)) { cc_err(c, cc_pk(c)->line, "expected struct field name"); return CCT_I32; }
      char *fn = cc_pk(c)->s; c->tpos++;
      int sid = -1;
      if (is_arr) {
        if (!cc_t_is_deref_ptr(t) || cc_t_ptr(t) != 1 || cc_t_base(t) < CCT_STR_BASE) {
          cc_err(c, cc_pk(c)->line, "-> requires pointer to struct"); return CCT_I32;
        }
        sid = cc_t_base(t) - CCT_STR_BASE;
      } else {
        if (!cc_t_is_struct_val(t)) { cc_err(c, cc_pk(c)->line, ". requires struct value"); return CCT_I32; }
        sid = cc_t_base(t) - CCT_STR_BASE;
      }
      int fi = -1;
      for (int k = 0; k < c->structs[sid].nfields; k++)
        if (STREQ(c->structs[sid].fields[k].name, fn)) { fi = k; break; }
      if (fi < 0) { cc_err(c, cc_pk(c)->line, "no field '%s' in struct", fn); return CCT_I32; }
      CcField *fld = &c->structs[sid].fields[fi];
      if (fld->off > 0) { w_i64_const(w, fld->off); wb_put1(w, 0x7C); }
      if (fld->arr_len > 0) {
        wc->lv_kind = 2; wc->lv_type = cc_t_ptr_inc(fld->type); wc->lv_end = w->len;
        wc->lv_arr_sz = cc_type_size(c, fld->type) * fld->arr_len;
        t = cc_t_ptr_inc(fld->type);
      } else {
        uz pre = w->len;
        if (!cc_t_is_struct_val(fld->type)) w_emit_load(w, fld->type);
        wc->lv_kind = 1; wc->lv_type = fld->type; wc->lv_bpos = pre; wc->lv_end = w->len; wc->lv_arr_sz = 0;
        t = fld->type;
      }
    } else if (cc_at(c, TK_INC) || cc_at(c, TK_DEC)) {
      int is_inc = cc_at(c, TK_INC); c->tpos++;
      if (wc->lv_kind != 1 || wc->lv_end != w->len || cc_t_is_struct_val(wc->lv_type)) {
        cc_err(c, cc_pk(c)->line, "invalid increment target"); return CCT_I32;
      }
      w->len = wc->lv_bpos;
      w_emit_inc_dec(wc, is_inc, 1, wc->lv_type);
      t = wc->lv_type;
    } else break;
  }
  return t;
}

static int w_unary(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "expression nesting depth exceeded"); return CCT_I32; }
  int res = CCT_I32;
  if (cc_at(c, TK_LPAREN) && cc_is_type_start(c, c->tpos + 1)) {
    c->tpos++;
    int ct = cc_parse_type_name(c);
    cc_expect(c, TK_RPAREN, "')'");
    (void)w_unary(wc);
    w_emit_cast(w, ct);
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
    res = ct;
  } else if (cc_eat(c, TK_SIZEOF)) {
    int sz = 0;
    if (cc_at(c, TK_LPAREN) && cc_is_type_start(c, c->tpos + 1)) {
      c->tpos++; int st = cc_parse_type_name(c); cc_expect(c, TK_RPAREN, "')'");
      sz = cc_type_size(c, st);
    } else {
      uz sb = w->len; int sf = wc->nfixs; uz sro = c->ro_len;
      int hp = cc_eat(c, TK_LPAREN);
      wc->lv_kind = 0; wc->lv_arr_sz = 0;
      int et = hp ? w_expr(wc) : w_unary(wc);
      if (hp) cc_expect(c, TK_RPAREN, "')'");
      sz = (wc->lv_arr_sz > 0 && wc->lv_end == w->len) ? wc->lv_arr_sz : cc_type_size(c, et);
      w->len = sb; wc->nfixs = sf; c->ro_len = sro;
    }
    w_i64_const(w, sz); wc->lv_kind = 0; wc->lv_arr_sz = 0; res = CCT_U64;
  } else if (cc_eat(c, TK_PLUS)) {
    res = cc_promote(w_unary(wc)); wc->lv_kind = 0; wc->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_MINUS)) {
    w_i64_const(w, 0);
    int t = cc_promote(w_unary(wc));
    wb_put1(w, 0x7D); /* 0 - x */
    if (t == CCT_I32 || t == CCT_U32) w_emit_cast(w, t);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; res = t;
  } else if (cc_eat(c, TK_TILDE)) {
    int t = cc_promote(w_unary(wc));
    w_i64_const(w, -1); wb_put1(w, 0x85); /* xor -1 */
    if (t == CCT_I32 || t == CCT_U32) w_emit_cast(w, t);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; res = t;
  } else if (cc_eat(c, TK_BANG)) {
    (void)w_unary(wc);
    wb_put1(w, 0x50); wb_put1(w, 0xAD); /* i64.eqz; i64.extend_i32_u */
    wc->lv_kind = 0; wc->lv_arr_sz = 0; res = CCT_I32;
  } else if (cc_eat(c, TK_AMP)) {
    if (cc_at(c, TK_ID) && cc_find_loc(c, cc_pk(c)->s) < 0 && cc_find_glob(c, cc_pk(c)->s) < 0) {
      int fi = cc_find_func(c, cc_pk(c)->s);
      if (fi >= 0) {
        c->tpos++;
        wb_put1(w, 0x42); w_add_fix(wc, FIX_FUNC_ABS64, w->len, (uz)fi); wb_sleb5_pad(w, 0);
        wc->lv_kind = 0; wc->lv_arr_sz = 0; c->depth--; return cc_mk_fnptr(c->funcs[fi].ret_type, 0);
      }
    }
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
    int et = w_unary(wc);
    if (wc->lv_kind == 1 && wc->lv_end == w->len) {
      w->len = wc->lv_bpos; res = cc_t_ptr_inc(wc->lv_type);
    } else if (wc->lv_kind == 2 && wc->lv_end == w->len) {
      res = et;
    } else {
      cc_err(c, cc_pk(c)->line, "cannot take address of non-lvalue"); res = CCT_I32;
    }
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
  } else if (cc_eat(c, TK_STAR)) {
    int pt = w_unary(wc);
    if (cc_t_is_fnptr(pt)) { wc->lv_kind = 0; wc->lv_arr_sz = 0; res = pt; }
    else if (!cc_t_is_deref_ptr(pt)) { cc_err(c, cc_pk(c)->line, "cannot dereference non-pointer"); res = CCT_I32; }
    else {
      int dt = cc_t_ptr_dec(pt);
      uz pre = w->len;
      if (!cc_t_is_struct_val(dt)) w_emit_load(w, dt);
      wc->lv_kind = 1; wc->lv_type = dt; wc->lv_bpos = pre; wc->lv_end = w->len; wc->lv_arr_sz = 0;
      res = dt;
    }
  } else if (cc_at(c, TK_INC) || cc_at(c, TK_DEC)) {
    int is_inc = cc_at(c, TK_INC); c->tpos++;
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
    (void)w_unary(wc);
    if (wc->lv_kind != 1 || wc->lv_end != w->len || cc_t_is_struct_val(wc->lv_type)) {
      cc_err(c, cc_pk(c)->line, "invalid increment target"); res = CCT_I32;
    } else {
      w->len = wc->lv_bpos;
      w_emit_inc_dec(wc, is_inc, 0, wc->lv_type);
      res = wc->lv_type;
    }
  } else {
    res = w_postfix(wc);
  }
  c->depth--;
  return res;
}

static int w_mul(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_unary(wc);
  while (!c->err && (cc_at(c, TK_STAR) || cc_at(c, TK_SLASH) || cc_at(c, TK_PCT))) {
    int op = cc_pk(c)->kind; c->tpos++;
    int rt = w_unary(wc);
    int ct = cc_common_type(lt, rt);
    int is_u = (ct == CCT_U32 || ct == CCT_U64);
    if (op == TK_STAR) wb_put1(w, 0x7E);
    else if (op == TK_SLASH) wb_put1(w, is_u ? 0x80 : 0x7F);
    else wb_put1(w, is_u ? 0x82 : 0x81);
    if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = ct;
  }
  return lt;
}

static int w_add(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_mul(wc);
  while (!c->err && (cc_at(c, TK_PLUS) || cc_at(c, TK_MINUS))) {
    int op = cc_pk(c)->kind; c->tpos++;
    int rt = w_mul(wc);
    int lp = cc_t_is_deref_ptr(lt), rp = cc_t_is_deref_ptr(rt);
    if (op == TK_PLUS) {
      if (lp && !rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        if (sz > 1) { w_i64_const(w, sz); wb_put1(w, 0x7E); }
        wb_put1(w, 0x7C);
      } else if (rp && !lp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(rt));
        if (sz > 1) { w_lset(w, 1); w_i64_const(w, sz); wb_put1(w, 0x7E); w_lget(w, 1); }
        wb_put1(w, 0x7C); lt = rt;
      } else {
        int ct = cc_common_type(lt, rt);
        wb_put1(w, 0x7C);
        if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
        lt = ct;
      }
    } else {
      if (lp && !rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        if (sz > 1) { w_i64_const(w, sz); wb_put1(w, 0x7E); }
        wb_put1(w, 0x7D);
      } else if (lp && rp) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        wb_put1(w, 0x7D);
        if (sz > 1) { w_i64_const(w, sz); wb_put1(w, 0x7F); }
        lt = CCT_I64;
      } else {
        int ct = cc_common_type(lt, rt);
        wb_put1(w, 0x7D);
        if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
        lt = ct;
      }
    }
    wc->lv_kind = 0; wc->lv_arr_sz = 0;
  }
  return lt;
}

static int w_shift(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_add(wc);
  while (!c->err && (cc_at(c, TK_SHL) || cc_at(c, TK_SHR))) {
    int op = cc_pk(c)->kind; c->tpos++;
    (void)w_add(wc);
    int plt = cc_promote(lt);
    int is_u = (plt == CCT_U32 || plt == CCT_U64 || cc_t_is_ptr_like(plt));
    if (op == TK_SHL) wb_put1(w, 0x86);
    else wb_put1(w, is_u ? 0x88 : 0x87);
    if (plt == CCT_I32 || plt == CCT_U32) w_emit_cast(w, plt);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = plt;
  }
  return lt;
}

static int w_rel(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_shift(wc);
  while (!c->err && (cc_at(c, TK_LT) || cc_at(c, TK_LE) || cc_at(c, TK_GT) || cc_at(c, TK_GE))) {
    int op = cc_pk(c)->kind; c->tpos++;
    int rt = w_shift(wc);
    int ct = cc_common_type(lt, rt);
    int is_u = (ct == CCT_U32 || ct == CCT_U64);
    if (op == TK_LT) wb_put1(w, is_u ? 0x54 : 0x53);
    else if (op == TK_LE) wb_put1(w, is_u ? 0x58 : 0x57);
    else if (op == TK_GT) wb_put1(w, is_u ? 0x56 : 0x55);
    else wb_put1(w, is_u ? 0x5A : 0x59);
    wb_put1(w, 0xAD);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = CCT_I32;
  }
  return lt;
}

static int w_eq(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_rel(wc);
  while (!c->err && (cc_at(c, TK_EQ) || cc_at(c, TK_NE))) {
    int op = cc_pk(c)->kind; c->tpos++;
    (void)w_rel(wc);
    wb_put1(w, op == TK_EQ ? 0x51 : 0x52);
    wb_put1(w, 0xAD);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = CCT_I32;
  }
  return lt;
}

static int w_band(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_eq(wc);
  while (!c->err && cc_eat(c, TK_AMP)) {
    int rt = w_eq(wc); int ct = cc_common_type(lt, rt);
    wb_put1(w, 0x83); if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = ct;
  }
  return lt;
}
static int w_bxor(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_band(wc);
  while (!c->err && cc_eat(c, TK_CARET)) {
    int rt = w_band(wc); int ct = cc_common_type(lt, rt);
    wb_put1(w, 0x85); if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = ct;
  }
  return lt;
}
static int w_bor(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_bxor(wc);
  while (!c->err && cc_eat(c, TK_PIPE)) {
    int rt = w_bxor(wc); int ct = cc_common_type(lt, rt);
    wb_put1(w, 0x84); if (ct == CCT_I32 || ct == CCT_U32) w_emit_cast(w, ct);
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = ct;
  }
  return lt;
}

static int w_land(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_bor(wc);
  while (!c->err && cc_eat(c, TK_LAND)) {
    w_emit_to_bool_i32(w);
    wb_put1(w, 0x04); wb_put1(w, 0x7E); wc->ctl_depth++;
    (void)w_bor(wc);
    w_emit_to_bool_i32(w); wb_put1(w, 0xAD);
    wb_put1(w, 0x05);
    w_i64_const(w, 0);
    wb_put1(w, 0x0B); wc->ctl_depth--;
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = CCT_I32;
  }
  return lt;
}

static int w_lor(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int lt = w_land(wc);
  while (!c->err && cc_eat(c, TK_LOR)) {
    w_emit_to_bool_i32(w);
    wb_put1(w, 0x04); wb_put1(w, 0x7E); wc->ctl_depth++;
    w_i64_const(w, 1);
    wb_put1(w, 0x05);
    (void)w_land(wc);
    w_emit_to_bool_i32(w); wb_put1(w, 0xAD);
    wb_put1(w, 0x0B); wc->ctl_depth--;
    wc->lv_kind = 0; wc->lv_arr_sz = 0; lt = CCT_I32;
  }
  return lt;
}

static int w_ternary(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int t = w_lor(wc);
  if (!cc_eat(c, TK_QMARK)) return t;
  w_emit_to_bool_i32(w);
  wb_put1(w, 0x04); wb_put1(w, 0x7E); wc->ctl_depth++;
  int t1 = w_expr(wc);
  cc_expect(c, TK_COLON, "':'");
  wb_put1(w, 0x05);
  int t2 = w_ternary(wc);
  wb_put1(w, 0x0B); wc->ctl_depth--;
  wc->lv_kind = 0; wc->lv_arr_sz = 0;
  if (cc_t_is_ptr_like(t1) || cc_t_is_struct_val(t1)) return t1;
  if (cc_t_is_ptr_like(t2) || cc_t_is_struct_val(t2)) return t2;
  return cc_common_type(t1, t2);
}

static int w_assign(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  int t = w_ternary(wc);
  int k = cc_pk(c)->kind;
  if (k < TK_ASSIGN || k > TK_SHREQ) return t;
  c->tpos++;
  if (wc->lv_kind != 1 || wc->lv_end != w->len || cc_t_is_struct_val(wc->lv_type)) {
    cc_err(c, cc_pk(c)->line, "invalid assignment target"); return CCT_I32;
  }
  int lt = wc->lv_type;
  w->len = wc->lv_bpos; /* stack now has [addr:i64] */
  wc->lv_kind = 0; wc->lv_arr_sz = 0;
  if (k == TK_ASSIGN) {
    (void)w_assign(wc);
    w_emit_cast(w, lt);
    w_emit_store(w, lt);
  } else {
    /* Compound assignment: duplicate addr on stack via $t1, load old, eval rhs, op, store */
    /* Wait: rhs might call a function! Save addr onto shadow stack! */
    w_lset(w, 1);
    w_gget(w, 0); w_i32_const(w, 8); wb_put1(w, 0x6B); w_gset(w, 0);
    w_gget(w, 0); w_lget(w, 1); wb_put1(w, 0x37); wb_put1(w, 0); wb_put1(w, 0);
    w_lget(w, 1); w_emit_load(w, lt); /* push old */
    (void)w_assign(wc);               /* push rhs */
    int is_u = (lt == CCT_U32 || lt == CCT_U64 || cc_t_is_ptr_like(lt));
    if (k == TK_ADDEQ || k == TK_SUBEQ) {
      if (cc_t_is_deref_ptr(lt)) {
        int sz = cc_type_size(c, cc_t_ptr_dec(lt));
        if (sz > 1) { w_i64_const(w, sz); wb_put1(w, 0x7E); }
      }
      wb_put1(w, k == TK_ADDEQ ? 0x7C : 0x7D);
    } else if (k == TK_MULEQ) wb_put1(w, 0x7E);
    else if (k == TK_DIVEQ) wb_put1(w, is_u ? 0x80 : 0x7F);
    else if (k == TK_MODEQ) wb_put1(w, is_u ? 0x82 : 0x81);
    else if (k == TK_ANDEQ) wb_put1(w, 0x83);
    else if (k == TK_OREQ)  wb_put1(w, 0x84);
    else if (k == TK_XOREQ) wb_put1(w, 0x85);
    else if (k == TK_SHLEQ) wb_put1(w, 0x86);
    else if (k == TK_SHREQ) wb_put1(w, is_u ? 0x88 : 0x87);
    w_emit_cast(w, lt);
    w_lset(w, 2); /* $t1 = new */
    w_gget(w, 0); wb_put1(w, 0x29); wb_put1(w, 0); wb_put1(w, 0); /* reload addr */
    w_gget(w, 0); w_i32_const(w, 8); wb_put1(w, 0x6A); w_gset(w, 0);
    w_lget(w, 2);
    w_emit_store(w, lt);
  }
  wc->lv_kind = 0; wc->lv_arr_sz = 0;
  return lt;
}

static int w_expr(WasmCtx *wc) {
  int t = w_assign(wc);
  while (!wc->c->err && cc_eat(wc->c, TK_COMMA)) {
    wb_put1(wc->cur, 0x1A); /* drop */
    t = w_assign(wc);
  }
  return t;
}

/* ---- Statements (Structured Control Flow -> Wasm block/loop/if/br) ------- */
static void w_stmt(WasmCtx *wc);

static void w_local_decl(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  if (cc_at(c, TK_STATIC)) { cc_err(c, cc_pk(c)->line, "static local variables are not supported"); return; }
  int base = cc_parse_base_type(c);
  if (c->err) return;
  for (;;) {
    char *nm = NULL; int al = 0, fp = 0;
    int t = cc_parse_declarator(c, base, &nm, &al, &fp);
    if (c->err) return;
    if (!nm) { cc_err(c, cc_pk(c)->line, "expected variable name"); return; }
    for (int dl = c->nlocs - 1; dl >= 0 && c->locs[dl].scope == c->cur_scope; dl--) {
      if (STREQ(c->locs[dl].name, nm)) { cc_err(c, cc_pk(c)->line, "duplicate local variable '%s'", nm); return; }
    }
    int sz = cc_type_size(c, t);
    if (sz <= 0) { cc_err(c, cc_pk(c)->line, "incomplete variable type"); return; }
    u64 tot_u = (al > 0) ? ((u64)sz * (u64)al) : (u64)sz;
    if (tot_u < 8ULL) tot_u = 8ULL;
    tot_u = (tot_u + 7ULL) & ~7ULL;
    if (tot_u > 131072ULL || (u64)wc->frame_sz + tot_u > 131072ULL) {
      cc_err(c, cc_pk(c)->line, "local stack frame exceeds 128 KiB limit"); return;
    }
    wc->frame_sz += (int)tot_u;
    int off = -wc->frame_sz;
    cc_add_loc(c, nm, t, al, off);
    if (cc_eat(c, TK_ASSIGN)) {
      if (al > 0) { cc_err(c, cc_pk(c)->line, "local array initializer not supported"); return; }
      w_emit_local_addr(w, off);
      (void)w_assign(wc);
      w_emit_cast(w, t);
      w_emit_store(w, t);
      wb_put1(w, 0x1A); /* drop */
    }
    if (!cc_eat(c, TK_COMMA)) break;
  }
  cc_expect(c, TK_SEMI, "';'");
}

static void w_block(WasmCtx *wc) {
  CcCtx *c = wc->c;
  cc_expect(c, TK_LBRACE, "'{'");
  c->cur_scope++;
  int saved_locs = c->nlocs;
  while (!cc_at(c, TK_RBRACE) && !cc_at(c, TK_EOF) && !c->err) {
    if (cc_is_type_start(c, c->tpos)) w_local_decl(wc);
    else w_stmt(wc);
  }
  cc_expect(c, TK_RBRACE, "'}'");
  while (c->nlocs > saved_locs) free(c->locs[--c->nlocs].name);
  c->cur_scope--;
}

static void w_stmt(WasmCtx *wc) {
  CcCtx *c = wc->c; WBuf *w = wc->cur;
  if (c->err) return;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "statement nesting depth exceeded"); return; }
  if (cc_at(c, TK_LBRACE)) {
    w_block(wc);
  } else if (cc_eat(c, TK_SEMI)) {
    /* empty */
  } else if (cc_eat(c, TK_RETURN)) {
    if (!cc_at(c, TK_SEMI)) { (void)w_expr(wc); w_emit_cast(w, c->cur_ret_type); }
    else w_i64_const(w, 0);
    cc_expect(c, TK_SEMI, "';'");
    w_lget(w, 0); w_gset(w, 0); /* $sp = $fp */
    wb_put1(w, 0x0F);           /* return */
  } else if (cc_eat(c, TK_IF)) {
    cc_expect(c, TK_LPAREN, "'('"); (void)w_expr(wc); cc_expect(c, TK_RPAREN, "')'");
    w_emit_to_bool_i32(w);
    wb_put1(w, 0x04); wb_put1(w, 0x40); wc->ctl_depth++;
    w_stmt(wc);
    if (cc_eat(c, TK_ELSE)) { wb_put1(w, 0x05); w_stmt(wc); }
    wb_put1(w, 0x0B); wc->ctl_depth--;
  } else if (cc_eat(c, TK_WHILE)) {
    cc_expect(c, TK_LPAREN, "'('");
    wb_put1(w, 0x02); wb_put1(w, 0x40); wc->ctl_depth++;
    int bd = wc->ctl_depth;
    wb_put1(w, 0x03); wb_put1(w, 0x40); wc->ctl_depth++;
    int cd = wc->ctl_depth;
    (void)w_expr(wc); cc_expect(c, TK_RPAREN, "')'");
    wb_put1(w, 0x50); /* i64.eqz */
    wb_put1(w, 0x0D); wb_uleb(w, (u64)(wc->ctl_depth - bd)); /* br_if $brk */
    if (wc->brk_sp < 64) wc->brk_depths[wc->brk_sp++] = bd;
    if (wc->cnt_sp < 64) wc->cnt_depths[wc->cnt_sp++] = cd;
    w_stmt(wc);
    if (wc->brk_sp > 0) wc->brk_sp--;
    if (wc->cnt_sp > 0) wc->cnt_sp--;
    wb_put1(w, 0x0C); wb_uleb(w, (u64)(wc->ctl_depth - cd)); /* br $cnt */
    wb_put1(w, 0x0B); wc->ctl_depth--;
    wb_put1(w, 0x0B); wc->ctl_depth--;
  } else if (cc_eat(c, TK_DO)) {
    wb_put1(w, 0x02); wb_put1(w, 0x40); wc->ctl_depth++; int bd = wc->ctl_depth;
    wb_put1(w, 0x03); wb_put1(w, 0x40); wc->ctl_depth++; int ld = wc->ctl_depth;
    wb_put1(w, 0x02); wb_put1(w, 0x40); wc->ctl_depth++; int cd = wc->ctl_depth;
    if (wc->brk_sp < 64) wc->brk_depths[wc->brk_sp++] = bd;
    if (wc->cnt_sp < 64) wc->cnt_depths[wc->cnt_sp++] = cd;
    w_stmt(wc);
    if (wc->brk_sp > 0) wc->brk_sp--;
    if (wc->cnt_sp > 0) wc->cnt_sp--;
    wb_put1(w, 0x0B); wc->ctl_depth--; /* end $cnt */
    cc_expect(c, TK_WHILE, "'while'");
    cc_expect(c, TK_LPAREN, "'('"); (void)w_expr(wc); cc_expect(c, TK_RPAREN, "')'");
    cc_expect(c, TK_SEMI, "';'");
    w_emit_to_bool_i32(w);
    wb_put1(w, 0x0D); wb_uleb(w, (u64)(wc->ctl_depth - ld));
    wb_put1(w, 0x0B); wc->ctl_depth--;
    wb_put1(w, 0x0B); wc->ctl_depth--;
  } else if (cc_eat(c, TK_FOR)) {
    cc_expect(c, TK_LPAREN, "'('");
    c->cur_scope++; int saved_locs = c->nlocs;
    if (!cc_at(c, TK_SEMI)) {
      if (cc_is_type_start(c, c->tpos)) w_local_decl(wc);
      else { (void)w_expr(wc); wb_put1(w, 0x1A); cc_expect(c, TK_SEMI, "';'"); }
    } else c->tpos++;
    wb_put1(w, 0x02); wb_put1(w, 0x40); wc->ctl_depth++; int bd = wc->ctl_depth;
    wb_put1(w, 0x03); wb_put1(w, 0x40); wc->ctl_depth++; int ld = wc->ctl_depth;
    if (!cc_at(c, TK_SEMI)) {
      (void)w_expr(wc);
      wb_put1(w, 0x50);
      wb_put1(w, 0x0D); wb_uleb(w, (u64)(wc->ctl_depth - bd));
    }
    cc_expect(c, TK_SEMI, "';'");
    /* Record step tokens by skipping to matching ')' and replaying after body! */
    uz step_pos = c->tpos;
    int pd = 1;
    while (!cc_at(c, TK_EOF) && pd > 0) {
      if (cc_at(c, TK_LPAREN)) pd++;
      else if (cc_at(c, TK_RPAREN)) { pd--; if (pd == 0) break; }
      c->tpos++;
    }
    uz step_end = c->tpos;
    cc_expect(c, TK_RPAREN, "')'");
    wb_put1(w, 0x02); wb_put1(w, 0x40); wc->ctl_depth++; int cd = wc->ctl_depth;
    if (wc->brk_sp < 64) wc->brk_depths[wc->brk_sp++] = bd;
    if (wc->cnt_sp < 64) wc->cnt_depths[wc->cnt_sp++] = cd;
    w_stmt(wc);
    if (wc->brk_sp > 0) wc->brk_sp--;
    if (wc->cnt_sp > 0) wc->cnt_sp--;
    wb_put1(w, 0x0B); wc->ctl_depth--; /* end $cnt */
    uz after_body = c->tpos;
    if (step_pos < step_end) {
      c->tpos = step_pos;
      (void)w_expr(wc); wb_put1(w, 0x1A);
    }
    c->tpos = after_body;
    wb_put1(w, 0x0C); wb_uleb(w, (u64)(wc->ctl_depth - ld));
    wb_put1(w, 0x0B); wc->ctl_depth--;
    wb_put1(w, 0x0B); wc->ctl_depth--;
    while (c->nlocs > saved_locs) free(c->locs[--c->nlocs].name);
    c->cur_scope--;
  } else if (cc_eat(c, TK_BREAK)) {
    cc_expect(c, TK_SEMI, "';'");
    if (wc->brk_sp <= 0) cc_err(c, cc_pk(c)->line, "'break' outside loop");
    else { wb_put1(w, 0x0C); wb_uleb(w, (u64)(wc->ctl_depth - wc->brk_depths[wc->brk_sp - 1])); }
  } else if (cc_eat(c, TK_CONTINUE)) {
    cc_expect(c, TK_SEMI, "';'");
    if (wc->cnt_sp <= 0) cc_err(c, cc_pk(c)->line, "'continue' outside loop");
    else { wb_put1(w, 0x0C); wb_uleb(w, (u64)(wc->ctl_depth - wc->cnt_depths[wc->cnt_sp - 1])); }
  } else {
    (void)w_expr(wc);
    wb_put1(w, 0x1A); /* drop */
    cc_expect(c, TK_SEMI, "';'");
  }
  c->depth--;
}

/* ---- Top-Level Program Parser & WASI Preview 1 .wasm Module Emitter ------ */
static u8 *cc_compile_to_wasm32_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, uz *wasm_len_out) {
  if (user_len > CC_MAX_SRC_BYTES) { rerr("cc/compile: source exceeds 512 KiB limit"); return NULL; }
  CcCtx c; memset(&c, 0, sizeof(c));
  cc_add_typedef(&c, "size_t", CCT_U64);   cc_add_typedef(&c, "ssize_t", CCT_I64);
  cc_add_typedef(&c, "int64_t", CCT_I64);  cc_add_typedef(&c, "uint64_t", CCT_U64);
  cc_add_typedef(&c, "int32_t", CCT_I32);  cc_add_typedef(&c, "uint32_t", CCT_U32);
  cc_add_typedef(&c, "int16_t", CCT_I16);  cc_add_typedef(&c, "uint16_t", CCT_U16);
  cc_add_typedef(&c, "int8_t", CCT_I8);    cc_add_typedef(&c, "uint8_t", CCT_U8);

  SB(full);
  if (use_preamble) {
    sb_s(&full, CC_WASM32_PRE_1); sb_s(&full, CC_WASM32_PRE_2);
    for (uz pl = 0; pl < full.len; pl++) if (full.data[pl] == '\n') c.pre_lines++;
  }
  sb_n(&full, user_src, user_len);
  char *pp = cc_preprocess_c(&c, full.data, full.len, defines_map, 4);
  free(full.data);
  if (!pp || c.err) { free(pp); cc_free_ctx(&c); return NULL; }
  cc_lex_c(&c, pp, strlen(pp));
  free(pp);
  if (c.err) { cc_free_ctx(&c); return NULL; }

  WasmCtx wc; memset(&wc, 0, sizeof(wc)); wc.c = &c;
  int main_id = cc_get_or_add_func(&c, "main", CCT_I32);
  w_ensure_body(&wc, main_id);
  int wasi_id = cc_get_or_add_func(&c, "_shimu_wasi", CCT_I64);
  c.funcs[wasi_id].defined = 1;
  c.funcs[wasi_id].nparams = 4;
  c.funcs[wasi_id].is_vararg = 0;
  w_ensure_body(&wc, wasi_id);

  /* Parse top-level declarations & functions (mirrors cc_parse_program) */
  while (!cc_at(&c, TK_EOF) && !c.err) {
    if (cc_eat(&c, TK_SEMI)) continue;
    if (cc_eat(&c, TK_TYPEDEF)) {
      int bt = cc_parse_base_type(&c); char *tn = NULL; int al = 0, fp = 0;
      int dt = cc_parse_declarator(&c, bt, &tn, &al, &fp);
      if (tn) cc_add_typedef(&c, tn, dt);
      cc_expect(&c, TK_SEMI, "';'");
      continue;
    }
    int base = cc_parse_base_type(&c);
    if (c.err) break;
    if (cc_eat(&c, TK_SEMI)) continue;
    char *nm = NULL; int al = 0, fp = 0;
    int t = cc_parse_declarator(&c, base, &nm, &al, &fp);
    if (c.err) break;
    if (!nm) { cc_err(&c, cc_pk(&c)->line, "expected declaration name"); break; }

    if (cc_eat(&c, TK_LPAREN)) {
      int fi = cc_get_or_add_func(&c, nm, t);
      w_ensure_body(&wc, fi);
      c.funcs[fi].ret_type = t;
      c.nlocs = 0; c.cur_scope = 1; wc.frame_sz = 0; c.cur_ret_type = t;
      int np = 0, is_va = 0;
      if (!cc_at(&c, TK_RPAREN)) {
        if (cc_at(&c, TK_VOID) && c.toks[c.tpos + 1].kind == TK_RPAREN) {
          c.tpos++;
        } else {
          for (;;) {
            if (cc_eat(&c, TK_ELLIPSIS)) { is_va = 1; break; }
            int pb = cc_parse_base_type(&c); char *pn = NULL; int pal = 0, pfp = 0;
            int pt = cc_parse_declarator(&c, pb, &pn, &pal, &pfp);
            if (pal != 0) pt = cc_t_ptr_inc(pt);
            if (pn) cc_add_loc(&c, pn, pt, 0, 16 + np * 8);
            np++;
            if (!cc_eat(&c, TK_COMMA)) break;
          }
        }
      }
      cc_expect(&c, TK_RPAREN, "')'");
      if (cc_eat(&c, TK_SEMI)) {
        if (c.funcs[fi].nparams < 0) { c.funcs[fi].nparams = np; c.funcs[fi].is_vararg = is_va; }
        while (c.nlocs > 0) free(c.locs[--c.nlocs].name);
        continue;
      }
      if (c.funcs[fi].defined) { cc_err(&c, cc_pk(&c)->line, "duplicate function '%s'", nm); break; }
      c.funcs[fi].defined = 1; c.funcs[fi].nparams = np; c.funcs[fi].is_vararg = is_va;
      wc.cur = &wc.bodies[fi]; wc.cur_fidx = fi; wc.ctl_depth = 0; wc.brk_sp = 0; wc.cnt_sp = 0;
      /* Prologue: $fp = $sp; $sp -= frame_sz (patched with 5-byte SLEB128!) */
      w_gget(wc.cur, 0); w_lset(wc.cur, 0);
      w_gget(wc.cur, 0); wb_put1(wc.cur, 0x41);
      uz fsz_off = wc.cur->len; wb_sleb5_pad(wc.cur, 0);
      wb_put1(wc.cur, 0x6B); w_gset(wc.cur, 0);
      w_block(&wc);
      /* Fallback return 0; $sp = $fp; end */
      w_i64_const(wc.cur, 0);
      w_lget(wc.cur, 0); w_gset(wc.cur, 0);
      wb_put1(wc.cur, 0x0B);
      uz aligned_fsz = ((uz)wc.frame_sz + 15u) & ~15u;
      wb_patch_sleb5(wc.cur->b, fsz_off, (u32)aligned_fsz);
      while (c.nlocs > 0) free(c.locs[--c.nlocs].name);
      continue;
    }

    /* Globals */
    for (;;) {
      if (cc_find_glob(&c, nm) >= 0) { cc_err(&c, cc_pk(&c)->line, "duplicate global '%s'", nm); break; }
      int sz = cc_type_size(&c, t), align = cc_type_align(&c, t);
      int has_init = cc_eat(&c, TK_ASSIGN);
      if (al == -1 && has_init) {
        if (cc_at(&c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8))
          al = (int)cc_pk(&c)->slen + 1;
        else if (cc_at(&c, TK_LBRACE)) al = cc_count_brace_init(&c);
      }
      if (c.nglobs >= c.gcap) { c.gcap = c.gcap ? c.gcap * 2 : 32; c.globs = (CcGlobal *)xrealloc(c.globs, (uz)c.gcap * sizeof(CcGlobal)); }
      int gi = c.nglobs++;
      c.globs[gi].name = xstrdup(nm); c.globs[gi].type = t; c.globs[gi].arr_len = al;
      if (has_init) {
        c.globs[gi].is_data = 1; cc_da_align(&c, (uz)align); c.globs[gi].off = c.data_len;
        if (al > 0 && cc_at(&c, TK_STR) && !cc_t_is_ptr_like(t) && (cc_t_base(t) == CCT_I8 || cc_t_base(t) == CCT_U8)) {
          cstr ss = cc_pk(&c)->s; uz sl = cc_pk(&c)->slen; c.tpos++;
          for (int k = 0; k < al; k++) cc_da_put(&c, ((uz)k < sl) ? (u8)ss[k] : 0u, 1);
        } else if (al != 0 && cc_eat(&c, TK_LBRACE)) {
          int k = 0;
          while (!cc_at(&c, TK_RBRACE) && !cc_at(&c, TK_EOF) && !c.err) {
            if (cc_at(&c, TK_STR) && cc_t_is_ptr_like(t)) {
              uz ro_off = cc_ro_add(&c, cc_pk(&c)->s, cc_pk(&c)->slen); c.tpos++;
              if (al < 0 || k < al) { cc_add_fix(&c, FIX_DATA_RO64, c.data_len, ro_off); cc_da_put(&c, 0, 8); }
            } else {
              i64 v = cc_parse_const_expr(&c);
              if (al < 0 || k < al) cc_da_put(&c, (u64)v, sz);
            }
            k++; if (!cc_eat(&c, TK_COMMA)) break;
          }
          cc_expect(&c, TK_RBRACE, "'}'");
          if (al < 0) { al = k > 0 ? k : 1; c.globs[gi].arr_len = al; }
          while (k < al) { cc_da_put(&c, 0, sz); k++; }
        } else if (cc_at(&c, TK_STR) && cc_t_is_ptr_like(t)) {
          uz ro_off = cc_ro_add(&c, cc_pk(&c)->s, cc_pk(&c)->slen); c.tpos++;
          cc_add_fix(&c, FIX_DATA_RO64, c.data_len, ro_off); cc_da_put(&c, 0, 8);
        } else {
          cc_da_put(&c, (u64)cc_parse_const_expr(&c), sz);
        }
      } else {
        c.globs[gi].is_data = 0;
        u64 al_u = (u64)align;
        c.bss_len = (uz)(((u64)c.bss_len + al_u - 1ULL) & ~(al_u - 1ULL));
        c.globs[gi].off = c.bss_len;
        c.bss_len += (uz)((al > 0) ? ((u64)sz * (u64)al) : (u64)sz);
      }
      if (!cc_eat(&c, TK_COMMA)) break;
      t = cc_parse_declarator(&c, base, &nm, &al, &fp);
    }
    cc_expect(&c, TK_SEMI, "';'");
  }

  if (!c.err && !c.funcs[main_id].defined) cc_err(&c, 0, "undefined entry point 'main'");
  if (!c.err) {
    for (int i = 0; i < c.nfuncs; i++) {
      if (!c.funcs[i].defined) { cc_err(&c, 0, "undefined function '%s'", c.funcs[i].name); break; }
    }
  }
  if (c.err) {
    for (int i = 0; i < wc.nbodies; i++) free(wc.bodies[i].b);
    free(wc.bodies); free(wc.fixs); cc_free_ctx(&c); return NULL;
  }

  /* Compute linear memory layout */
  u32 ro_base  = 0x1000u;
  u32 da_base  = (u32)((ro_base + c.ro_len + 7u) & ~7u);
  u32 bss_base = (u32)(da_base + c.data_len);
  u32 bss_end  = (u32)((bss_base + c.bss_len + 15u) & ~15u);
  u32 stack_top = bss_end + 0x40000u; /* 256 KiB shadow stack */
  u32 init_pages = (stack_top + 65535u) / 65536u + 4u;
  if (init_pages < 16u) init_pages = 16u;

  /* Patch data-section string pointers */
  for (int i = 0; i < c.nfixs; i++) {
    if (c.fixs[i].kind == FIX_DATA_RO64) cc_patch64(c.data, c.fixs[i].off, (u64)(ro_base + c.fixs[i].target));
  }
  /* Patch Wasm code fixups (5-byte SLEB128) */
  for (int i = 0; i < wc.nfixs; i++) {
    WFix *fx = &wc.fixs[i];
    u32 val = 0;
    if (fx->kind == FIX_RO_ABS64)        val = ro_base + (u32)fx->target;
    else if (fx->kind == FIX_DA_ABS64)   val = da_base + (u32)fx->target;
    else if (fx->kind == FIX_BSS_ABS64)  val = bss_base + (u32)fx->target;
    else if (fx->kind == FIX_FUNC_ABS64) val = 1u + (u32)fx->target; /* table index */
    wb_patch_sleb5(wc.bodies[fx->fidx].b, fx->off, val);
  }

  /* Assemble Wasm 1.0 MVP + WASI Preview 1 binary */
  WBuf mod; memset(&mod, 0, sizeof(mod));
  static const u8 magic[8] = {0x00, 'a', 's', 'm', 0x01, 0x00, 0x00, 0x00};
  wb_putn(&mod, magic, 8);

  /* Collect JS-callable exportable C functions (defined, non-vararg, 0..6 params, not _* or memory) */
  int *exp_ids = (int *)malloc((size_t)(c.nfuncs > 0 ? c.nfuncs : 1) * sizeof(int));
  int nexp = 0;
  for (int i = 0; i < c.nfuncs; i++) {
    if (c.funcs[i].defined && !c.funcs[i].is_vararg &&
        c.funcs[i].nparams >= 0 && c.funcs[i].nparams <= 6 &&
        c.funcs[i].name[0] != '_' && !STREQ(c.funcs[i].name, "memory")) {
      exp_ids[nexp++] = i;
    }
  }

  /* Section 1: Type (4 core types + 7 export wrapper types (i32 x 0..6)->(i32)) */
  WBuf s1; memset(&s1, 0, sizeof(s1));
  wb_uleb(&s1, 11);
  /* type 0: (i32,i32,i32,i32)->(i32) */
  { static const u8 t0[] = {0x60, 4, 0x7F, 0x7F, 0x7F, 0x7F, 1, 0x7F}; wb_putn(&s1, t0, sizeof(t0)); }
  /* type 1: (i32)->() */
  { static const u8 t1[] = {0x60, 1, 0x7F, 0}; wb_putn(&s1, t1, sizeof(t1)); }
  /* type 2: ()->() */
  { static const u8 t2[] = {0x60, 0, 0}; wb_putn(&s1, t2, sizeof(t2)); }
  /* type 3: ()->(i64) */
  { static const u8 t3[] = {0x60, 0, 1, 0x7E}; wb_putn(&s1, t3, sizeof(t3)); }
  /* types 4..10: (i32 x k)->(i32) for k=0..6 */
  for (int k = 0; k <= 6; k++) {
    wb_put1(&s1, 0x60); wb_uleb(&s1, (u64)k);
    for (int p = 0; p < k; p++) wb_put1(&s1, 0x7F);
    wb_put1(&s1, 1); wb_put1(&s1, 0x7F);
  }
  wb_section(&mod, 1, &s1); free(s1.b);

  /* Section 2: Import (3 WASI Preview 1 functions) */
  WBuf s2; memset(&s2, 0, sizeof(s2));
  wb_uleb(&s2, 3);
  wb_str(&s2, "wasi_snapshot_preview1"); wb_str(&s2, "fd_write");  wb_put1(&s2, 0x00); wb_uleb(&s2, 0);
  wb_str(&s2, "wasi_snapshot_preview1"); wb_str(&s2, "fd_read");   wb_put1(&s2, 0x00); wb_uleb(&s2, 0);
  wb_str(&s2, "wasi_snapshot_preview1"); wb_str(&s2, "proc_exit"); wb_put1(&s2, 0x00); wb_uleb(&s2, 1);
  wb_section(&mod, 2, &s2); free(s2.b);

  /* Section 3: Function (_start + _shimu_wasi + all C funcs + export wrappers) */
  WBuf s3; memset(&s3, 0, sizeof(s3));
  wb_uleb(&s3, (u64)(2 + c.nfuncs + nexp));
  wb_uleb(&s3, 2); /* func 3: _start (type 2) */
  wb_uleb(&s3, 3); /* func 4: _shimu_wasi (type 3) */
  for (int i = 0; i < c.nfuncs; i++) wb_uleb(&s3, 3); /* func 5+i (type 3) */
  for (int k = 0; k < nexp; k++) wb_uleb(&s3, (u64)(4 + c.funcs[exp_ids[k]].nparams));
  wb_section(&mod, 3, &s3); free(s3.b);

  /* Section 4: Table (funcref table for indirect calls, size = 1 + nfuncs) */
  WBuf s4; memset(&s4, 0, sizeof(s4));
  wb_uleb(&s4, 1); wb_put1(&s4, 0x70); wb_put1(&s4, 0x00); wb_uleb(&s4, (u64)(1 + c.nfuncs));
  wb_section(&mod, 4, &s4); free(s4.b);

  /* Section 5: Memory */
  WBuf s5; memset(&s5, 0, sizeof(s5));
  wb_uleb(&s5, 1); wb_put1(&s5, 0x00); wb_uleb(&s5, init_pages);
  wb_section(&mod, 5, &s5); free(s5.b);

  /* Section 6: Global ($sp = stack_top, $heap = stack_top) */
  WBuf s6; memset(&s6, 0, sizeof(s6));
  wb_uleb(&s6, 2);
  wb_put1(&s6, 0x7F); wb_put1(&s6, 0x01); w_i32_const(&s6, (i64)stack_top); wb_put1(&s6, 0x0B);
  wb_put1(&s6, 0x7F); wb_put1(&s6, 0x01); w_i32_const(&s6, (i64)stack_top); wb_put1(&s6, 0x0B);
  wb_section(&mod, 6, &s6); free(s6.b);

  /* Section 7: Export ("memory", "_start", + JS-callable C function wrappers) */
  WBuf s7; memset(&s7, 0, sizeof(s7));
  wb_uleb(&s7, (u64)(2 + nexp));
  wb_str(&s7, "memory"); wb_put1(&s7, 0x02); wb_uleb(&s7, 0);
  wb_str(&s7, "_start"); wb_put1(&s7, 0x00); wb_uleb(&s7, 3);
  for (int k = 0; k < nexp; k++) {
    wb_str(&s7, c.funcs[exp_ids[k]].name);
    wb_put1(&s7, 0x00);
    wb_uleb(&s7, (u64)(5 + c.nfuncs + k));
  }
  wb_section(&mod, 7, &s7); free(s7.b);

  /* Section 9: Element (populate table[1..nfuncs] with func 5..5+nfuncs-1) */
  WBuf s9; memset(&s9, 0, sizeof(s9));
  wb_uleb(&s9, 1); wb_uleb(&s9, 0); w_i32_const(&s9, 1); wb_put1(&s9, 0x0B);
  wb_uleb(&s9, (u64)c.nfuncs);
  for (int i = 0; i < c.nfuncs; i++) wb_uleb(&s9, (u64)(5 + i));
  wb_section(&mod, 9, &s9); free(s9.b);

  /* Section 10: Code */
  WBuf s10; memset(&s10, 0, sizeof(s10));
  wb_uleb(&s10, (u64)(2 + c.nfuncs + nexp));
  /* Body of func 3 (_start) */
  {
    WBuf fb; memset(&fb, 0, sizeof(fb));
    wb_uleb(&fb, 0); /* 0 local groups */
    w_gget(&fb, 0); w_i32_const(&fb, 24); wb_put1(&fb, 0x6B); w_gset(&fb, 0);
    w_gget(&fb, 0); w_i64_const(&fb, 0); wb_put1(&fb, 0x37); wb_put1(&fb, 0); wb_put1(&fb, 0);
    w_gget(&fb, 0); w_i64_const(&fb, 0); wb_put1(&fb, 0x37); wb_put1(&fb, 0); wb_put1(&fb, 8);
    w_gget(&fb, 0); w_i64_const(&fb, 0); wb_put1(&fb, 0x37); wb_put1(&fb, 0); wb_put1(&fb, 16);
    wb_put1(&fb, 0x10); wb_uleb(&fb, (u64)(5 + main_id));
    wb_put1(&fb, 0xA7); /* i32.wrap_i64 */
    wb_put1(&fb, 0x10); wb_uleb(&fb, 2); /* proc_exit */
    wb_put1(&fb, 0x0B);
    wb_uleb(&s10, fb.len); wb_putn(&s10, fb.b, fb.len); free(fb.b);
  }
  /* Body of func 4 (_shimu_wasi) */
  {
    WBuf fb; memset(&fb, 0, sizeof(fb));
    wb_uleb(&fb, 1); wb_uleb(&fb, 8); wb_put1(&fb, 0x7F); /* 8 i32 locals */
    w_gget(&fb, 0); w_lset(&fb, 0);
    w_lget(&fb, 0); wb_put1(&fb, 0x28); wb_put1(&fb, 0); wb_put1(&fb, 0);  w_lset(&fb, 1); /* op */
    w_lget(&fb, 0); wb_put1(&fb, 0x28); wb_put1(&fb, 0); wb_put1(&fb, 8);  w_lset(&fb, 2); /* a1 */
    w_lget(&fb, 0); wb_put1(&fb, 0x28); wb_put1(&fb, 0); wb_put1(&fb, 16); w_lset(&fb, 3); /* a2 */
    w_lget(&fb, 0); wb_put1(&fb, 0x28); wb_put1(&fb, 0); wb_put1(&fb, 24); w_lset(&fb, 4); /* a3 */
    /* op == 0: proc_exit */
    w_lget(&fb, 1); wb_put1(&fb, 0x45); wb_put1(&fb, 0x04); wb_put1(&fb, 0x40);
      w_lget(&fb, 2); wb_put1(&fb, 0x10); wb_uleb(&fb, 2);
      w_i64_const(&fb, 0); wb_put1(&fb, 0x0F);
    wb_put1(&fb, 0x0B);
    /* op == 1: fd_write */
    w_lget(&fb, 1); w_i32_const(&fb, 1); wb_put1(&fb, 0x46); wb_put1(&fb, 0x04); wb_put1(&fb, 0x40);
      w_i32_const(&fb, 256); w_lget(&fb, 3); wb_put1(&fb, 0x36); wb_put1(&fb, 0); wb_put1(&fb, 0);
      w_i32_const(&fb, 260); w_lget(&fb, 4); wb_put1(&fb, 0x36); wb_put1(&fb, 0); wb_put1(&fb, 0);
      w_lget(&fb, 2); w_i32_const(&fb, 256); w_i32_const(&fb, 1); w_i32_const(&fb, 264);
      wb_put1(&fb, 0x10); wb_uleb(&fb, 0);
      wb_put1(&fb, 0x04); wb_put1(&fb, 0x7E);
        w_i64_const(&fb, -1);
      wb_put1(&fb, 0x05);
        w_i32_const(&fb, 264); wb_put1(&fb, 0x35); wb_put1(&fb, 0); wb_put1(&fb, 0);
      wb_put1(&fb, 0x0B);
      wb_put1(&fb, 0x0F);
    wb_put1(&fb, 0x0B);
    /* op == 2: fd_read */
    w_lget(&fb, 1); w_i32_const(&fb, 2); wb_put1(&fb, 0x46); wb_put1(&fb, 0x04); wb_put1(&fb, 0x40);
      w_i32_const(&fb, 256); w_lget(&fb, 3); wb_put1(&fb, 0x36); wb_put1(&fb, 0); wb_put1(&fb, 0);
      w_i32_const(&fb, 260); w_lget(&fb, 4); wb_put1(&fb, 0x36); wb_put1(&fb, 0); wb_put1(&fb, 0);
      w_lget(&fb, 2); w_i32_const(&fb, 256); w_i32_const(&fb, 1); w_i32_const(&fb, 264);
      wb_put1(&fb, 0x10); wb_uleb(&fb, 1);
      wb_put1(&fb, 0x04); wb_put1(&fb, 0x7E);
        w_i64_const(&fb, -1);
      wb_put1(&fb, 0x05);
        w_i32_const(&fb, 264); wb_put1(&fb, 0x35); wb_put1(&fb, 0); wb_put1(&fb, 0);
      wb_put1(&fb, 0x0B);
      wb_put1(&fb, 0x0F);
    wb_put1(&fb, 0x0B);
    /* op == 3: sbrk via memory.grow */
    w_lget(&fb, 1); w_i32_const(&fb, 3); wb_put1(&fb, 0x46); wb_put1(&fb, 0x04); wb_put1(&fb, 0x40);
      w_gget(&fb, 1); w_lset(&fb, 5);
      w_lget(&fb, 5); w_lget(&fb, 2); wb_put1(&fb, 0x6A);
      w_i32_const(&fb, 15); wb_put1(&fb, 0x6A); w_i32_const(&fb, -16); wb_put1(&fb, 0x71); w_lset(&fb, 6);
      w_lget(&fb, 6); wb_put1(&fb, 0x3F); wb_put1(&fb, 0x00); w_i32_const(&fb, 16); wb_put1(&fb, 0x74); wb_put1(&fb, 0x4B);
      wb_put1(&fb, 0x04); wb_put1(&fb, 0x40);
        w_lget(&fb, 6); wb_put1(&fb, 0x3F); wb_put1(&fb, 0x00); w_i32_const(&fb, 16); wb_put1(&fb, 0x74); wb_put1(&fb, 0x6B);
        w_i32_const(&fb, 65535); wb_put1(&fb, 0x6A); w_i32_const(&fb, 16); wb_put1(&fb, 0x76); w_lset(&fb, 7);
        w_lget(&fb, 7); wb_put1(&fb, 0x40); wb_put1(&fb, 0x00); w_i32_const(&fb, -1); wb_put1(&fb, 0x46);
        wb_put1(&fb, 0x04); wb_put1(&fb, 0x40); w_i64_const(&fb, 0); wb_put1(&fb, 0x0F); wb_put1(&fb, 0x0B);
      wb_put1(&fb, 0x0B);
      w_lget(&fb, 6); w_gset(&fb, 1);
      w_lget(&fb, 5); wb_put1(&fb, 0xAD); wb_put1(&fb, 0x0F);
    wb_put1(&fb, 0x0B);
    w_i64_const(&fb, -1); wb_put1(&fb, 0x0B);
    wb_uleb(&s10, fb.len); wb_putn(&s10, fb.b, fb.len); free(fb.b);
  }
  /* Bodies of C functions 0..nfuncs-1 (each has 1 i32 local $fp, 2 i64 locals $t0/$t1) */
  for (int i = 0; i < c.nfuncs; i++) {
    WBuf fb; memset(&fb, 0, sizeof(fb));
    if (i == wasi_id) {
      /* Stub slot (calls go directly to func 4) */
      wb_uleb(&fb, 0); w_i64_const(&fb, 0); wb_put1(&fb, 0x0B);
    } else {
      wb_uleb(&fb, 2);
      wb_uleb(&fb, 1); wb_put1(&fb, 0x7F); /* local 0: $fp (i32) */
      wb_uleb(&fb, 2); wb_put1(&fb, 0x7E); /* local 1,2: $t0, $t1 (i64) */
      wb_putn(&fb, wc.bodies[i].b, wc.bodies[i].len);
    }
    wb_uleb(&s10, fb.len); wb_putn(&s10, fb.b, fb.len); free(fb.b);
  }
  /* Export wrapper thunks: (i32 x np) -> (i32) marshaling onto shadow stack $sp */
  for (int k = 0; k < nexp; k++) {
    int fi = exp_ids[k];
    int np = c.funcs[fi].nparams;
    WBuf fb; memset(&fb, 0, sizeof(fb));
    wb_uleb(&fb, 0); /* 0 extra local groups */
    if (np > 0) {
      w_gget(&fb, 0); w_i32_const(&fb, np * 8); wb_put1(&fb, 0x6B); w_gset(&fb, 0);
      for (int p = 0; p < np; p++) {
        w_gget(&fb, 0);
        w_lget(&fb, (u32)p);
        wb_put1(&fb, 0xAC); /* i64.extend_i32_s */
        wb_put1(&fb, 0x37); wb_put1(&fb, 0); wb_uleb(&fb, (u64)(p * 8));
      }
    }
    wb_put1(&fb, 0x10); wb_uleb(&fb, (u64)(5 + fi));
    if (np > 0) {
      w_gget(&fb, 0); w_i32_const(&fb, np * 8); wb_put1(&fb, 0x6A); w_gset(&fb, 0);
    }
    wb_put1(&fb, 0xA7); /* i32.wrap_i64 */
    wb_put1(&fb, 0x0B);
    wb_uleb(&s10, fb.len); wb_putn(&s10, fb.b, fb.len); free(fb.b);
  }
  free(exp_ids);
  wb_section(&mod, 10, &s10); free(s10.b);

  /* Section 11: Data (single active segment at ro_base containing .rodata + pad + .data) */
  uz dseg_len = (da_base - ro_base) + c.data_len;
  if (dseg_len > 0) {
    WBuf s11; memset(&s11, 0, sizeof(s11));
    wb_uleb(&s11, 1);
    wb_uleb(&s11, 0); w_i32_const(&s11, (i64)ro_base); wb_put1(&s11, 0x0B);
    wb_uleb(&s11, dseg_len);
    wb_putn(&s11, c.ro, c.ro_len);
    for (uz p = ro_base + c.ro_len; p < da_base; p++) wb_put1(&s11, 0);
    wb_putn(&s11, c.data, c.data_len);
    wb_section(&mod, 11, &s11); free(s11.b);
  }

  for (int i = 0; i < wc.nbodies; i++) free(wc.bodies[i].b);
  free(wc.bodies); free(wc.fixs); cc_free_ctx(&c);
  *wasm_len_out = mod.len;
  return mod.b;
}
