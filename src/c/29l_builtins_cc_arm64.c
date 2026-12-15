/* @doc-c-module C99 Stage-0 ARM64 Backend (Linux ELF64 & macOS Ad-Hoc Signed Mach-O) | Zero-dependency AArch64 C0 compiler emitting static W^X Linux ARM64 ELF64 and PIE Apple Silicon ARM64 Mach-O executables with pure-core SHA-256 LC_CODE_SIGNATURE (zero gcc, zero Xcode). */
/* ---- Stage-0 ARM64 Backend (linux-arm64 ELF64 & macos-arm64 Mach-O) ------- */

static const char CC_ARM64_PRE_LINUX[] =
"long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }\n"
"long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }\n"
"long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }\n"
"long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }\n"
"void exit(int c) { _shimu_syscall(93, c, 0, 0, 0, 0, 0); }\n"
"long read(int fd, void *buf, long n) { return _shimu_syscall(63, fd, (long)buf, n, 0, 0, 0); }\n"
"long write(int fd, void *buf, long n) { return _shimu_syscall(64, fd, (long)buf, n, 0, 0, 0); }\n"
"int open(char *p, int f, int m) { return (int)_shimu_syscall(56, -100, (long)p, f, m, 0, 0); }\n"
"int close(int fd) { return (int)_shimu_syscall(57, fd, 0, 0, 0, 0, 0); }\n"
"long lseek(int fd, long o, int w) { return _shimu_syscall(62, fd, o, w, 0, 0, 0); }\n"
"void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(222, (long)a, l, pr, fl, fd, o); }\n"
"int munmap(void *a, long l) { return (int)_shimu_syscall(215, (long)a, l, 0, 0, 0, 0); }\n"
"long strlen(char *s) { long n = 0; while (s[n]) n = n + 1; return n; }\n"
"int puts(char *s) { long n = strlen(s); write(1, s, n); char nl = 10; write(1, &nl, 1); return 0; }\n";

static const char CC_ARM64_PRE_MACOS[] =
"long syscall0(long n) { return _shimu_syscall(n, 0, 0, 0, 0, 0, 0); }\n"
"long syscall1(long n, long a) { return _shimu_syscall(n, a, 0, 0, 0, 0, 0); }\n"
"long syscall3(long n, long a, long b, long c) { return _shimu_syscall(n, a, b, c, 0, 0, 0); }\n"
"long syscall6(long n, long a, long b, long c, long d, long e, long f) { return _shimu_syscall(n, a, b, c, d, e, f); }\n"
"void exit(int c) { _shimu_syscall(1, c, 0, 0, 0, 0, 0); }\n"
"long read(int fd, void *buf, long n) { return _shimu_syscall(3, fd, (long)buf, n, 0, 0, 0); }\n"
"long write(int fd, void *buf, long n) { return _shimu_syscall(4, fd, (long)buf, n, 0, 0, 0); }\n"
"int open(char *p, int f, int m) { return (int)_shimu_syscall(5, (long)p, f, m, 0, 0, 0); }\n"
"int close(int fd) { return (int)_shimu_syscall(6, fd, 0, 0, 0, 0, 0); }\n"
"long lseek(int fd, long o, int w) { return _shimu_syscall(199, fd, o, w, 0, 0, 0); }\n"
"void *mmap(void *a, long l, int pr, int fl, int fd, long o) { return (void *)_shimu_syscall(197, (long)a, l, pr, fl, fd, o); }\n"
"int munmap(void *a, long l) { return (int)_shimu_syscall(73, (long)a, l, 0, 0, 0, 0); }\n"
"long strlen(char *s) { long n = 0; while (s[n]) n = n + 1; return n; }\n"
"int puts(char *s) { long n = strlen(s); write(1, s, n); char nl = 10; write(1, &nl, 1); return 0; }\n";

/* ---- AArch64 32-bit Instruction Emitters --------------------------------- */

static void a64_w(CcCtx *c, u32 insn) { cc_tx32(c, insn); }

static void a64_mov_imm64(CcCtx *c, u32 rd, u64 v) {
  a64_w(c, 0xD2800000u | (((u32)(v & 0xFFFFu)) << 5) | (rd & 31u));
  a64_w(c, 0xF2A00000u | (((u32)((v >> 16) & 0xFFFFu)) << 5) | (rd & 31u));
  a64_w(c, 0xF2C00000u | (((u32)((v >> 32) & 0xFFFFu)) << 5) | (rd & 31u));
  a64_w(c, 0xF2E00000u | (((u32)((v >> 48) & 0xFFFFu)) << 5) | (rd & 31u));
}

static void a64_patch_imm64(u8 *buf, uz off, u32 rd, u64 v) {
  cc_patch32(buf, off +  0u, 0xD2800000u | (((u32)(v & 0xFFFFu)) << 5) | (rd & 31u));
  cc_patch32(buf, off +  4u, 0xF2A00000u | (((u32)((v >> 16) & 0xFFFFu)) << 5) | (rd & 31u));
  cc_patch32(buf, off +  8u, 0xF2C00000u | (((u32)((v >> 32) & 0xFFFFu)) << 5) | (rd & 31u));
  cc_patch32(buf, off + 12u, 0xF2E00000u | (((u32)((v >> 48) & 0xFFFFu)) << 5) | (rd & 31u));
}

static void a64_emit_adrp_stub(CcCtx *c) {
  a64_w(c, 0xD503201Fu); /* nop (patched to adrp x0, page_delta) */
  a64_w(c, 0xD503201Fu); /* nop (patched to add  x0, x0, #off)   */
}

static void a64_patch_adrp(u8 *buf, uz off, u64 pc_va, u64 target_va) {
  i64 dp = (i64)((target_va & ~0xFFFULL) - (pc_va & ~0xFFFULL)) >> 12;
  u32 imm21 = (u32)dp & 0x1FFFFFu;
  u32 adrp = 0x90000000u | ((imm21 & 3u) << 29) | (((imm21 >> 2) & 0x7FFFFu) << 5);
  u32 addi = 0x91000000u | (((u32)(target_va & 0xFFFu)) << 10);
  cc_patch32(buf, off, adrp);
  cc_patch32(buf, off + 4u, addi);
}

static void a64_push_x0(CcCtx *c) { a64_w(c, 0xF81F0FE0u); } /* str x0, [sp, #-16]! */
static void a64_pop_x1(CcCtx *c)  { a64_w(c, 0xF84107E1u); } /* ldr x1, [sp], #16   */

static void a64_lea_fp(CcCtx *c, i64 disp) {
  a64_mov_imm64(c, 9u, (u64)disp);
  a64_w(c, 0x8B0903A0u); /* add x0, x29, x9 */
}

static void a64_load(CcCtx *c, int t) {
  if (cc_t_is_ptr_like(t)) { a64_w(c, 0xF9400000u); return; }
  switch (cc_t_base(t)) {
  case CCT_I8:  a64_w(c, 0x39800000u); break; /* ldrsb x0, [x0] */
  case CCT_U8:  a64_w(c, 0x39400000u); break; /* ldrb  w0, [x0] */
  case CCT_I16: a64_w(c, 0x79800000u); break; /* ldrsh x0, [x0] */
  case CCT_U16: a64_w(c, 0x79400000u); break; /* ldrh  w0, [x0] */
  case CCT_I32: a64_w(c, 0xB9800000u); break; /* ldrsw x0, [x0] */
  case CCT_U32: a64_w(c, 0xB9400000u); break; /* ldr   w0, [x0] */
  default:      a64_w(c, 0xF9400000u); break; /* ldr   x0, [x0] */
  }
}

static void a64_store(CcCtx *c, int t) {
  int sz = cc_type_size(c, t);
  if (sz == 1)      a64_w(c, 0x39000020u); /* strb w0, [x1] */
  else if (sz == 2) a64_w(c, 0x79000020u); /* strh w0, [x1] */
  else if (sz == 4) a64_w(c, 0xB9000020u); /* str  w0, [x1] */
  else              a64_w(c, 0xF9000020u); /* str  x0, [x1] */
}

static uz a64_emit_b(CcCtx *c)    { uz o = c->text_len; a64_w(c, 0x14000000u); return o; }
static uz a64_emit_cbz(CcCtx *c)  { uz o = c->text_len; a64_w(c, 0xB4000000u); return o; }
static uz a64_emit_cbnz(CcCtx *c) { uz o = c->text_len; a64_w(c, 0xB5000000u); return o; }

static void a64_patch_b26(CcCtx *c, uz off, uz target) {
  i64 diff = ((i64)target - (i64)off) >> 2;
  u32 orig = (u32)c->text[off + 3] << 24;
  cc_patch32(c->text, off, (orig & 0xFC000000u) | ((u32)diff & 0x03FFFFFFu));
}

static void a64_patch_cb19(CcCtx *c, uz off, uz target) {
  i64 diff = ((i64)target - (i64)off) >> 2;
  u32 base = (c->text[off + 3] == 0xB5u) ? 0xB5000000u : 0xB4000000u;
  cc_patch32(c->text, off, base | (((u32)diff & 0x7FFFFu) << 5));
}

static void a64_emit_epilog(CcCtx *c) {
  a64_w(c, 0x910003BFu); /* mov sp, x29           */
  a64_w(c, 0xA8C17BFDu); /* ldp x29, x30, [sp],#16*/
  a64_w(c, 0xD65F03C0u); /* ret                   */
}

static void a64_add_glob(CcCtx *c, cstr name, int type, int arr_len, int is_data, uz off) {
  if (c->nglobs >= c->gcap) {
    c->gcap = c->gcap ? c->gcap * 2 : 32;
    c->globs = (CcGlobal *)xrealloc(c->globs, (uz)c->gcap * sizeof(CcGlobal));
  }
  int gi = c->nglobs++;
  c->globs[gi].name = xstrdup(name);
  c->globs[gi].type = type;
  c->globs[gi].arr_len = arr_len;
  c->globs[gi].is_data = is_data;
  c->globs[gi].off = off;
}

/* ---- AArch64 C0 Recursive-Descent Compiler ------------------------------- */

static int a64_expr(CcCtx *c);
static int a64_assign(CcCtx *c);
static int a64_unary(CcCtx *c);
static void a64_stmt(CcCtx *c);

static int a64_is_type_tok(CcCtx *c, uz idx) {
  if (idx >= c->ntoks) return 0;
  int k = c->toks[idx].kind;
  if (k == TK_VOID || k == TK_CHAR || k == TK_SHORT || k == TK_INT || k == TK_LONG ||
      k == TK_SIGNED || k == TK_UNSIGNED || k == TK_CONST) return 1;
  if (k == TK_ID && cc_find_typedef(c, c->toks[idx].s) >= 0) return 1;
  return 0;
}

static int a64_parse_type(CcCtx *c) {
  while (cc_pk(c)->kind == TK_CONST) c->tpos++;
  int base = CCT_I32;
  int k = cc_pk(c)->kind;
  if (k == TK_VOID) { c->tpos++; base = CCT_VOID; }
  else if (k == TK_UNSIGNED) {
    c->tpos++;
    if (cc_pk(c)->kind == TK_CHAR) { c->tpos++; base = CCT_U8; }
    else if (cc_pk(c)->kind == TK_SHORT) { c->tpos++; base = CCT_U16; }
    else if (cc_pk(c)->kind == TK_LONG) { c->tpos++; if (cc_pk(c)->kind == TK_LONG) c->tpos++; base = CCT_U64; }
    else if (cc_pk(c)->kind == TK_INT) { c->tpos++; base = CCT_U32; }
    else base = CCT_U32;
  } else if (k == TK_SIGNED) {
    c->tpos++;
    if (cc_pk(c)->kind == TK_CHAR) { c->tpos++; base = CCT_I8; }
    else if (cc_pk(c)->kind == TK_SHORT) { c->tpos++; base = CCT_I16; }
    else if (cc_pk(c)->kind == TK_LONG) { c->tpos++; if (cc_pk(c)->kind == TK_LONG) c->tpos++; base = CCT_I64; }
    else if (cc_pk(c)->kind == TK_INT) { c->tpos++; base = CCT_I32; }
    else base = CCT_I32;
  } else if (k == TK_CHAR)  { c->tpos++; base = CCT_I8; }
  else if (k == TK_SHORT)   { c->tpos++; base = CCT_I16; }
  else if (k == TK_INT)     { c->tpos++; base = CCT_I32; }
  else if (k == TK_LONG)    { c->tpos++; if (cc_pk(c)->kind == TK_LONG || cc_pk(c)->kind == TK_INT) c->tpos++; base = CCT_I64; }
  else if (k == TK_ID && cc_find_typedef(c, cc_pk(c)->s) >= 0) { base = cc_find_typedef(c, cc_pk(c)->s); c->tpos++; }
  else { cc_err(c, cc_pk(c)->line, "expected type"); return CCT_I32; }
  int t = base;
  while (cc_pk(c)->kind == TK_STAR || cc_pk(c)->kind == TK_CONST) {
    if (cc_pk(c)->kind == TK_STAR) t = cc_t_ptr_inc(t);
    c->tpos++;
  }
  return t;
}

static int a64_lval_addr(CcCtx *c, int *is_arr_out) {
  *is_arr_out = 0;
  if (cc_pk(c)->kind == TK_STAR) {
    c->tpos++;
    int pt = a64_unary(c);
    if (!cc_t_is_ptr_like(pt)) { cc_err(c, cc_pk(c)->line, "cannot dereference non-pointer"); return CCT_I64; }
    return cc_t_ptr_dec(pt);
  }
  if (cc_pk(c)->kind != TK_ID) { cc_err(c, cc_pk(c)->line, "expected lvalue"); return CCT_I64; }
  cstr nm = cc_pk(c)->s; int ln = cc_pk(c)->line; c->tpos++;
  int base_t = CCT_I64;
  int li = cc_find_loc(c, nm);
  if (li >= 0) {
    a64_lea_fp(c, (i64)c->locs[li].rbp_off);
    if (c->locs[li].arr_len > 0) {
      base_t = cc_t_ptr_inc(c->locs[li].type);
      *is_arr_out = 1;
    } else {
      base_t = c->locs[li].type;
    }
  } else {
    int gi = cc_find_glob(c, nm);
    if (gi < 0) { cc_err(c, ln, "undefined identifier '%s'", nm); return CCT_I64; }
    uz foff = c->text_len;
    a64_emit_adrp_stub(c);
    cc_add_fix(c, c->globs[gi].is_data ? FIX_DA_ABS64 : FIX_BSS_ABS64, foff, c->globs[gi].off);
    if (c->globs[gi].arr_len > 0) {
      base_t = cc_t_ptr_inc(c->globs[gi].type);
      *is_arr_out = 1;
    } else {
      base_t = c->globs[gi].type;
    }
  }
  while (cc_pk(c)->kind == TK_LBRACK) {
    c->tpos++;
    if (!*is_arr_out) a64_load(c, base_t);
    int et = cc_t_is_ptr_like(base_t) ? cc_t_ptr_dec(base_t) : CCT_I8;
    int esz = cc_type_size(c, et);
    a64_push_x0(c);
    a64_expr(c);
    if (c->err) return et;
    if (cc_pk(c)->kind != TK_RBRACK) { cc_err(c, cc_pk(c)->line, "expected ']'"); return et; }
    c->tpos++;
    if (esz > 1) {
      a64_mov_imm64(c, 9u, (u64)esz);
      a64_w(c, 0x9B097C00u); /* mul x0, x0, x9 */
    }
    a64_pop_x1(c);
    a64_w(c, 0x8B000020u); /* add x0, x1, x0 */
    base_t = et;
    *is_arr_out = 0;
  }
  return base_t;
}

static int a64_primary(CcCtx *c) {
  CcTok *tk = cc_pk(c);
  if (tk->kind == TK_NUM) { c->tpos++; a64_mov_imm64(c, 0u, (u64)tk->num); return tk->num_type; }
  if (tk->kind == TK_STR) {
    uz ro = cc_ro_add(c, tk->s, tk->slen);
    c->tpos++;
    uz foff = c->text_len;
    a64_emit_adrp_stub(c);
    cc_add_fix(c, FIX_RO_ABS64, foff, ro);
    return cc_t_mk(CCT_I8, 1);
  }
  if (tk->kind == TK_LPAREN) {
    c->tpos++;
    int t = a64_expr(c);
    if (cc_pk(c)->kind != TK_RPAREN) cc_err(c, cc_pk(c)->line, "expected ')'");
    else c->tpos++;
    return t;
  }
  if (tk->kind == TK_ID) {
    if (c->tpos + 1 < c->ntoks && c->toks[c->tpos + 1].kind == TK_LPAREN) {
      cstr fnm = tk->s; int ln = tk->line; c->tpos += 2;
      int fid = cc_get_or_add_func(c, fnm, CCT_I64);
      int nargs = 0;
      if (cc_pk(c)->kind != TK_RPAREN) {
        while (1) {
          if (nargs >= 16) { cc_err(c, ln, "too many call arguments (max 16 on arm64)"); return CCT_I64; }
          a64_expr(c); if (c->err) return CCT_I64;
          a64_push_x0(c);
          nargs++;
          if (cc_pk(c)->kind == TK_COMMA) { c->tpos++; continue; }
          break;
        }
      }
      if (cc_pk(c)->kind != TK_RPAREN) { cc_err(c, cc_pk(c)->line, "expected ')'"); return CCT_I64; }
      c->tpos++;
      /* Reverse pushed args in place so arg0 is at [sp+0], arg1 at [sp+16], ... */
      for (int i = 0; i < nargs / 2; i++) {
        int j = nargs - 1 - i;
        u32 off_i = (u32)(i * 16), off_j = (u32)(j * 16);
        a64_w(c, 0xF94003E9u | ((off_i >> 3) << 10)); /* ldr x9,  [sp, #off_i] */
        a64_w(c, 0xF94003EAu | ((off_j >> 3) << 10)); /* ldr x10, [sp, #off_j] */
        a64_w(c, 0xF90003EAu | ((off_i >> 3) << 10)); /* str x10, [sp, #off_i] */
        a64_w(c, 0xF90003E9u | ((off_j >> 3) << 10)); /* str x9,  [sp, #off_j] */
      }
      uz coff = c->text_len;
      a64_w(c, 0x94000000u); /* bl target */
      cc_add_fix(c, FIX_CALL, coff, (uz)fid);
      if (nargs > 0) {
        a64_mov_imm64(c, 9u, (u64)(nargs * 16));
        a64_w(c, 0x8B2963FFu); /* add sp, sp, x9, uxtx */
      }
      return c->funcs[fid].ret_type;
    }
    int is_arr = 0;
    int t = a64_lval_addr(c, &is_arr);
    if (!c->err && !is_arr) a64_load(c, t);
    return t;
  }
  cc_err(c, tk->line, "unexpected token in expression");
  return CCT_I64;
}

static int a64_unary(CcCtx *c) {
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "expression nesting limit"); return CCT_I64; }
  int t = CCT_I64;
  CcTok *tk = cc_pk(c);
  if (tk->kind == TK_LPAREN && a64_is_type_tok(c, c->tpos + 1)) {
    c->tpos++;
    int dt = a64_parse_type(c);
    if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
    else cc_err(c, cc_pk(c)->line, "expected ')' after cast");
    a64_unary(c);
    t = dt;
  } else if (tk->kind == TK_MINUS) {
    c->tpos++; t = a64_unary(c); a64_w(c, 0xCB0003E0u); /* neg x0, x0 */
  } else if (tk->kind == TK_PLUS) {
    c->tpos++; t = a64_unary(c);
  } else if (tk->kind == TK_TILDE) {
    c->tpos++; t = a64_unary(c); a64_w(c, 0xAA2003E0u); /* mvn x0, x0 */
  } else if (tk->kind == TK_BANG) {
    c->tpos++; a64_unary(c); a64_w(c, 0xF100001Fu); a64_w(c, 0x9A9F17E0u); t = CCT_I32;
  } else if (tk->kind == TK_AMP) {
    c->tpos++; int is_arr = 0; int lt = a64_lval_addr(c, &is_arr); t = is_arr ? lt : cc_t_ptr_inc(lt);
  } else if (tk->kind == TK_STAR) {
    c->tpos++; int pt = a64_unary(c);
    t = cc_t_is_ptr_like(pt) ? cc_t_ptr_dec(pt) : CCT_I64;
    a64_load(c, t);
  } else if (tk->kind == TK_SIZEOF) {
    c->tpos++;
    if (cc_pk(c)->kind == TK_LPAREN) {
      c->tpos++;
      int st = a64_parse_type(c);
      if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
      a64_mov_imm64(c, 0u, (u64)cc_type_size(c, st));
    }
    t = CCT_U64;
  } else {
    t = a64_primary(c);
  }
  c->depth--;
  return t;
}

static int a64_mul(CcCtx *c) {
  int lt = a64_unary(c);
  while (!c->err && (cc_pk(c)->kind == TK_STAR || cc_pk(c)->kind == TK_SLASH || cc_pk(c)->kind == TK_PCT)) {
    int op = cc_pk(c)->kind; c->tpos++;
    a64_push_x0(c);
    int rt = a64_unary(c);
    int ct = cc_common_type(lt, rt);
    a64_pop_x1(c);
    int is_u = (ct == CCT_U32 || ct == CCT_U64 || cc_t_is_ptr_like(ct));
    if (op == TK_STAR)       a64_w(c, 0x9B007C20u); /* mul x0, x1, x0 */
    else if (op == TK_SLASH) a64_w(c, is_u ? 0x9AC00820u : 0x9AC00C20u);
    else { a64_w(c, is_u ? 0x9AC00829u : 0x9AC00C29u); a64_w(c, 0x9B008520u); }
    lt = ct;
  }
  return lt;
}

static int a64_add(CcCtx *c) {
  int lt = a64_mul(c);
  while (!c->err && (cc_pk(c)->kind == TK_PLUS || cc_pk(c)->kind == TK_MINUS)) {
    int op = cc_pk(c)->kind; c->tpos++;
    a64_push_x0(c);
    int rt = a64_mul(c);
    int lscale = (cc_t_is_ptr_like(lt) && !cc_t_is_ptr_like(rt)) ? cc_type_size(c, cc_t_ptr_dec(lt)) : 1;
    if (lscale > 1) { a64_mov_imm64(c, 9u, (u64)lscale); a64_w(c, 0x9B097C00u); }
    a64_pop_x1(c);
    a64_w(c, op == TK_PLUS ? 0x8B000020u : 0xCB000020u);
    if (!cc_t_is_ptr_like(lt)) lt = cc_common_type(lt, rt);
  }
  return lt;
}

static int a64_shift(CcCtx *c) {
  int lt = a64_add(c);
  while (!c->err && (cc_pk(c)->kind == TK_SHL || cc_pk(c)->kind == TK_SHR)) {
    int op = cc_pk(c)->kind; c->tpos++;
    a64_push_x0(c); a64_add(c); a64_pop_x1(c);
    int is_u = (lt == CCT_U32 || lt == CCT_U64 || cc_t_is_ptr_like(lt));
    if (op == TK_SHL) a64_w(c, 0x9AC02020u);
    else              a64_w(c, is_u ? 0x9AC02420u : 0x9AC02820u);
  }
  return lt;
}

static int a64_rel(CcCtx *c) {
  int lt = a64_shift(c);
  while (!c->err && (cc_pk(c)->kind == TK_LT || cc_pk(c)->kind == TK_LE || cc_pk(c)->kind == TK_GT || cc_pk(c)->kind == TK_GE)) {
    int op = cc_pk(c)->kind; c->tpos++;
    a64_push_x0(c); int rt = a64_shift(c); a64_pop_x1(c);
    int ct = cc_common_type(lt, rt);
    int is_u = (ct == CCT_U32 || ct == CCT_U64 || cc_t_is_ptr_like(ct));
    a64_w(c, 0xEB00003Fu); /* cmp x1, x0 */
    u32 cset = 0x9A9FA7E0u;
    if (op == TK_LT)      cset = is_u ? 0x9A9F27E0u : 0x9A9FA7E0u;
    else if (op == TK_LE) cset = is_u ? 0x9A9F87E0u : 0x9A9FC7E0u;
    else if (op == TK_GT) cset = is_u ? 0x9A9F97E0u : 0x9A9FD7E0u;
    else                  cset = is_u ? 0x9A9F37E0u : 0x9A9FB7E0u;
    a64_w(c, cset);
    lt = CCT_I32;
  }
  return lt;
}

static int a64_eq(CcCtx *c) {
  int lt = a64_rel(c);
  while (!c->err && (cc_pk(c)->kind == TK_EQ || cc_pk(c)->kind == TK_NE)) {
    int op = cc_pk(c)->kind; c->tpos++;
    a64_push_x0(c); a64_rel(c); a64_pop_x1(c);
    a64_w(c, 0xEB00003Fu);
    a64_w(c, op == TK_EQ ? 0x9A9F17E0u : 0x9A9F07E0u);
    lt = CCT_I32;
  }
  return lt;
}

static int a64_bitand(CcCtx *c) {
  int lt = a64_eq(c);
  while (!c->err && cc_pk(c)->kind == TK_AMP) { c->tpos++; a64_push_x0(c); a64_eq(c); a64_pop_x1(c); a64_w(c, 0x8A000020u); }
  return lt;
}
static int a64_bitxor(CcCtx *c) {
  int lt = a64_bitand(c);
  while (!c->err && cc_pk(c)->kind == TK_CARET) { c->tpos++; a64_push_x0(c); a64_bitand(c); a64_pop_x1(c); a64_w(c, 0xCA000020u); }
  return lt;
}
static int a64_bitor(CcCtx *c) {
  int lt = a64_bitxor(c);
  while (!c->err && cc_pk(c)->kind == TK_PIPE) { c->tpos++; a64_push_x0(c); a64_bitxor(c); a64_pop_x1(c); a64_w(c, 0xAA000020u); }
  return lt;
}
static int a64_land(CcCtx *c) {
  int lt = a64_bitor(c);
  while (!c->err && cc_pk(c)->kind == TK_LAND) {
    c->tpos++;
    uz jz = a64_emit_cbz(c);
    a64_bitor(c);
    a64_w(c, 0xF100001Fu); a64_w(c, 0x9A9F07E0u); /* cset x0, ne */
    uz je = a64_emit_b(c);
    a64_patch_cb19(c, jz, c->text_len);
    a64_mov_imm64(c, 0u, 0ULL);
    a64_patch_b26(c, je, c->text_len);
    lt = CCT_I32;
  }
  return lt;
}
static int a64_lor(CcCtx *c) {
  int lt = a64_land(c);
  while (!c->err && cc_pk(c)->kind == TK_LOR) {
    c->tpos++;
    uz jnz = a64_emit_cbnz(c);
    a64_land(c);
    a64_w(c, 0xF100001Fu); a64_w(c, 0x9A9F07E0u);
    uz je = a64_emit_b(c);
    a64_patch_cb19(c, jnz, c->text_len);
    a64_mov_imm64(c, 0u, 1ULL);
    a64_patch_b26(c, je, c->text_len);
    lt = CCT_I32;
  }
  return lt;
}

static int a64_assign(CcCtx *c) {
  uz save_pos = c->tpos, save_tlen = c->text_len;
  int save_nfix = c->nfixs;
  if (cc_pk(c)->kind == TK_ID || cc_pk(c)->kind == TK_STAR) {
    int is_arr = 0;
    int lt = a64_lval_addr(c, &is_arr);
    int ok_op = (!c->err && !is_arr) ? cc_pk(c)->kind : 0;
    if (ok_op == TK_ASSIGN) {
      c->tpos++;
      a64_push_x0(c);
      a64_assign(c);
      a64_pop_x1(c);
      a64_store(c, lt);
      return lt;
    } else if (ok_op == TK_ADDEQ || ok_op == TK_SUBEQ) {
      c->tpos++;
      a64_push_x0(c); /* save addr */
      a64_load(c, lt);
      a64_push_x0(c); /* save old val */
      a64_assign(c);  /* rhs in x0 */
      a64_pop_x1(c);  /* old val in x1 */
      a64_w(c, ok_op == TK_ADDEQ ? 0x8B000020u : 0xCB000020u);
      a64_pop_x1(c);  /* addr in x1 */
      a64_store(c, lt);
      return lt;
    }
    /* Not an assignment: rollback cleanly and parse as lor expression */
    c->err = 0; free(g_err_msg); g_err_msg = NULL; g_err = 0;
    c->tpos = save_pos; c->text_len = save_tlen; c->nfixs = save_nfix;
  }
  return a64_lor(c);
}

static int a64_expr(CcCtx *c) { return a64_assign(c); }

static void a64_stmt(CcCtx *c) {
  if (c->err) return;
  if (++c->depth > CC_MAX_DEPTH) { c->depth--; cc_err(c, cc_pk(c)->line, "statement nesting limit"); return; }
  CcTok *tk = cc_pk(c);
  if (tk->kind == TK_SEMI) { c->tpos++; c->depth--; return; }
  if (tk->kind == TK_LBRACE) {
    c->tpos++;
    int saved_nloc = c->nlocs;
    while (!c->err && cc_pk(c)->kind != TK_RBRACE && cc_pk(c)->kind != TK_EOF) a64_stmt(c);
    if (cc_pk(c)->kind == TK_RBRACE) c->tpos++;
    else cc_err(c, cc_pk(c)->line, "expected '}'");
    while (c->nlocs > saved_nloc) free(c->locs[--c->nlocs].name);
    c->depth--; return;
  }
  if (tk->kind == TK_RETURN) {
    c->tpos++;
    if (cc_pk(c)->kind != TK_SEMI) a64_expr(c);
    else a64_mov_imm64(c, 0u, 0ULL);
    if (cc_pk(c)->kind == TK_SEMI) c->tpos++;
    a64_emit_epilog(c);
    c->depth--; return;
  }
  if (tk->kind == TK_IF) {
    c->tpos++;
    if (cc_pk(c)->kind == TK_LPAREN) c->tpos++;
    a64_expr(c);
    if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
    uz jz = a64_emit_cbz(c);
    a64_stmt(c);
    if (cc_pk(c)->kind == TK_ELSE) {
      c->tpos++;
      uz je = a64_emit_b(c);
      a64_patch_cb19(c, jz, c->text_len);
      a64_stmt(c);
      a64_patch_b26(c, je, c->text_len);
    } else {
      a64_patch_cb19(c, jz, c->text_len);
    }
    c->depth--; return;
  }
  if (tk->kind == TK_WHILE) {
    c->tpos++;
    uz top = c->text_len;
    if (cc_pk(c)->kind == TK_LPAREN) c->tpos++;
    a64_expr(c);
    if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
    uz jz = a64_emit_cbz(c);
    a64_stmt(c);
    uz jb = a64_emit_b(c);
    a64_patch_b26(c, jb, top);
    a64_patch_cb19(c, jz, c->text_len);
    c->depth--; return;
  }
  if (tk->kind == TK_FOR) {
    c->tpos++;
    int saved_nloc = c->nlocs;
    if (cc_pk(c)->kind == TK_LPAREN) c->tpos++;
    if (cc_pk(c)->kind != TK_SEMI) {
      if (a64_is_type_tok(c, c->tpos)) a64_stmt(c);
      else { a64_expr(c); if (cc_pk(c)->kind == TK_SEMI) c->tpos++; }
    } else { c->tpos++; }
    uz cond_off = c->text_len;
    uz jz = 0; int has_cond = 0;
    if (cc_pk(c)->kind != TK_SEMI) { a64_expr(c); jz = a64_emit_cbz(c); has_cond = 1; }
    if (cc_pk(c)->kind == TK_SEMI) c->tpos++;
    uz jbody = a64_emit_b(c);
    uz step_off = c->text_len;
    if (cc_pk(c)->kind != TK_RPAREN) a64_expr(c);
    if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
    uz jback = a64_emit_b(c);
    a64_patch_b26(c, jback, cond_off);
    a64_patch_b26(c, jbody, c->text_len);
    a64_stmt(c);
    uz jstep = a64_emit_b(c);
    a64_patch_b26(c, jstep, step_off);
    if (has_cond) a64_patch_cb19(c, jz, c->text_len);
    while (c->nlocs > saved_nloc) free(c->locs[--c->nlocs].name);
    c->depth--; return;
  }
  if (a64_is_type_tok(c, c->tpos)) {
    int bt = a64_parse_type(c);
    while (!c->err) {
      int vt = bt;
      while (cc_pk(c)->kind == TK_STAR) { vt = cc_t_ptr_inc(vt); c->tpos++; }
      if (cc_pk(c)->kind != TK_ID) { cc_err(c, cc_pk(c)->line, "expected variable name"); break; }
      cstr vnm = cc_pk(c)->s; c->tpos++;
      int alen = 0;
      if (cc_pk(c)->kind == TK_LBRACK) {
        c->tpos++;
        i64 n = cc_parse_const_expr(c);
        if (n <= 0 || n > 1048576) { cc_err(c, cc_pk(c)->line, "invalid array size"); break; }
        alen = (int)n;
        if (cc_pk(c)->kind == TK_RBRACK) c->tpos++;
      }
      int esz = cc_type_size(c, vt);
      if (esz < 1) esz = 1;
      int tot = alen > 0 ? esz * alen : esz;
      if (tot < 8) tot = 8;
      tot = (tot + 7) & ~7;
      c->cur_frame += tot;
      int off = -c->cur_frame;
      cc_add_loc(c, vnm, vt, alen, off);
      if (alen == 0 && cc_pk(c)->kind == TK_ASSIGN) {
        c->tpos++;
        a64_lea_fp(c, (i64)off);
        a64_push_x0(c);
        a64_expr(c);
        a64_pop_x1(c);
        a64_store(c, vt);
      }
      if (cc_pk(c)->kind == TK_COMMA) { c->tpos++; continue; }
      break;
    }
    if (cc_pk(c)->kind == TK_SEMI) c->tpos++;
    c->depth--; return;
  }
  a64_expr(c);
  if (cc_pk(c)->kind == TK_SEMI) c->tpos++;
  c->depth--;
}

static void a64_parse_program(CcCtx *c) {
  while (!c->err && cc_pk(c)->kind != TK_EOF) {
    int bt = a64_parse_type(c);
    if (c->err) break;
    if (cc_pk(c)->kind != TK_ID) { cc_err(c, cc_pk(c)->line, "expected declaration name"); break; }
    cstr nm = cc_pk(c)->s; c->tpos++;
    if (cc_pk(c)->kind == TK_LPAREN) {
      c->tpos++;
      int fid = cc_get_or_add_func(c, nm, bt);
      while (c->nlocs > 0) free(c->locs[--c->nlocs].name);
      c->cur_frame = 0;
      cstr pnames[16]; int ptypes[16]; int np = 0;
      if (cc_pk(c)->kind == TK_VOID && c->tpos + 1 < c->ntoks && c->toks[c->tpos + 1].kind == TK_RPAREN) {
        c->tpos++;
      } else if (cc_pk(c)->kind != TK_RPAREN) {
        while (!c->err && np < 16) {
          int pt = a64_parse_type(c);
          cstr pn = "";
          if (cc_pk(c)->kind == TK_ID) { pn = cc_pk(c)->s; c->tpos++; }
          pnames[np] = pn; ptypes[np] = pt; np++;
          if (cc_pk(c)->kind == TK_COMMA) { c->tpos++; continue; }
          break;
        }
      }
      if (cc_pk(c)->kind == TK_RPAREN) c->tpos++;
      else { cc_err(c, cc_pk(c)->line, "expected ')'"); break; }
      if (cc_pk(c)->kind == TK_SEMI) { c->tpos++; continue; }
      c->funcs[fid].defined = 1;
      c->funcs[fid].nparams = np;
      c->funcs[fid].text_off = c->text_len;
      /* Prologue: stp x29, x30, [sp, #-16]!; mov x29, sp; sub sp, sp, #frame */
      a64_w(c, 0xA9BF7BFDu);
      a64_w(c, 0x910003FDu);
      uz fr_patch = c->text_len;
      a64_mov_imm64(c, 9u, 0ULL);
      a64_w(c, 0xCB2963FFu); /* sub sp, sp, x9, uxtx */
      for (int i = 0; i < np; i++) {
        if (pnames[i][0]) cc_add_loc(c, pnames[i], ptypes[i], 0, 16 + i * 16);
      }
      a64_stmt(c);
      int fsz = (c->cur_frame + 15) & ~15;
      a64_patch_imm64(c->text, fr_patch, 9u, (u64)fsz);
      a64_mov_imm64(c, 0u, 0ULL);
      a64_emit_epilog(c);
      while (c->nlocs > 0) free(c->locs[--c->nlocs].name);
    } else {
      int alen = 0;
      if (cc_pk(c)->kind == TK_LBRACK) {
        c->tpos++;
        i64 n = cc_parse_const_expr(c);
        if (n <= 0 || n > 1048576) { cc_err(c, cc_pk(c)->line, "invalid global array size"); break; }
        alen = (int)n;
        if (cc_pk(c)->kind == TK_RBRACK) c->tpos++;
      }
      int sz = cc_type_size(c, bt);
      if (sz < 1) sz = 1;
      if (alen > 0) {
        c->bss_len = (c->bss_len + 7u) & ~7u;
        uz off = c->bss_len;
        c->bss_len += (uz)sz * (uz)alen;
        a64_add_glob(c, nm, bt, alen, 0, off);
      } else if (cc_pk(c)->kind == TK_ASSIGN) {
        c->tpos++;
        i64 iv = cc_parse_const_expr(c);
        cc_da_align(c, 8u);
        uz off = c->data_len;
        cc_da_put(c, (u64)iv, sz < 8 ? 8 : sz);
        a64_add_glob(c, nm, bt, 0, 1, off);
      } else {
        c->bss_len = (c->bss_len + 7u) & ~7u;
        uz off = c->bss_len;
        c->bss_len += (uz)(sz < 8 ? 8 : sz);
        a64_add_glob(c, nm, bt, 0, 0, off);
      }
      if (cc_pk(c)->kind == TK_SEMI) c->tpos++;
    }
  }
}

/* ---- Big-Endian Writers for Mach-O LC_CODE_SIGNATURE --------------------- */

static void cc_be32(u8 **b, uz *l, uz *cap, u32 v) {
  u8 t[4]; t[0]=(u8)(v>>24); t[1]=(u8)(v>>16); t[2]=(u8)(v>>8); t[3]=(u8)v;
  zip_putn_c(b, l, cap, t, 4);
}
static void cc_be64(u8 **b, uz *l, uz *cap, u64 v) {
  cc_be32(b, l, cap, (u32)(v >> 32));
  cc_be32(b, l, cap, (u32)(v & 0xFFFFFFFFu));
}

/* ---- Entry Point: Compile C0 -> linux-arm64 ELF64 or macos-arm64 Mach-O -- */

static u8 *cc_compile_arm64_c(cstr user_src, uz user_len, int use_preamble, Val *defines_map, int is_macos, uz *out_len) {
  if (user_len > CC_MAX_SRC_BYTES) { rerr("cc/compile: source exceeds 512 KiB limit"); return NULL; }
  CcCtx c; memset(&c, 0, sizeof(c));
  cc_add_typedef(&c, "size_t", CCT_U64); cc_add_typedef(&c, "ssize_t", CCT_I64);
  cc_add_typedef(&c, "int64_t", CCT_I64); cc_add_typedef(&c, "uint64_t", CCT_U64);
  cc_add_typedef(&c, "int32_t", CCT_I32); cc_add_typedef(&c, "uint32_t", CCT_U32);
  cc_add_typedef(&c, "int16_t", CCT_I16); cc_add_typedef(&c, "uint16_t", CCT_U16);
  cc_add_typedef(&c, "int8_t", CCT_I8);   cc_add_typedef(&c, "uint8_t", CCT_U8);

  SB(full);
  if (use_preamble) {
    cstr pre = is_macos ? CC_ARM64_PRE_MACOS : CC_ARM64_PRE_LINUX;
    sb_s(&full, pre);
    for (uz pl = 0; pl < full.len; pl++) if (full.data[pl] == '\n') c.pre_lines++;
  }
  sb_n(&full, user_src, user_len);
  char *pp = cc_preprocess_c(&c, full.data, full.len, defines_map, is_macos ? 2 : 1);
  free(full.data);
  if (!pp || c.err) { free(pp); cc_free_ctx(&c); return NULL; }
  cc_lex_c(&c, pp, strlen(pp));
  free(pp);
  if (c.err) { cc_free_ctx(&c); return NULL; }

  /* Entry stub at text_off = 0 */
  int main_id = cc_get_or_add_func(&c, "main", CCT_I32);
  if (!is_macos) {
    /* Linux ELF64 _start: x0=[sp] (argc), x1=sp+8 (argv) */
    a64_w(&c, 0xF94003E0u); /* ldr x0, [sp]      */
    a64_w(&c, 0x910023E1u); /* add x1, sp, #8    */
    a64_w(&c, 0xF81F0FE1u); /* str x1, [sp,#-16]!*/
    a64_w(&c, 0xF81F0FE0u); /* str x0, [sp,#-16]!*/
    uz mc = c.text_len; a64_w(&c, 0x94000000u); cc_add_fix(&c, FIX_CALL, mc, (uz)main_id);
    a64_w(&c, 0xD2800BA8u); /* movz x8, #93 (SYS_exit) */
    a64_w(&c, 0xD4000001u); /* svc #0            */
  } else {
    /* macOS LC_MAIN: dyld passes argc in x0, argv in x1 */
    a64_w(&c, 0xF81F0FE1u); /* str x1, [sp,#-16]!*/
    a64_w(&c, 0xF81F0FE0u); /* str x0, [sp,#-16]!*/
    uz mc = c.text_len; a64_w(&c, 0x94000000u); cc_add_fix(&c, FIX_CALL, mc, (uz)main_id);
    a64_w(&c, 0xD2800030u); /* movz x16, #1 (BSD SYS_exit) */
    a64_w(&c, 0xD4001001u); /* svc #0x80         */
  }

  /* _shimu_syscall(n, a1..a6) bridge (params at [sp+0], [sp+16], ..., [sp+96]) */
  int sc_id = cc_get_or_add_func(&c, "_shimu_syscall", CCT_I64);
  c.funcs[sc_id].defined = 1; c.funcs[sc_id].nparams = 7; c.funcs[sc_id].text_off = c.text_len;
  a64_w(&c, is_macos ? 0xF94003F0u : 0xF94003E8u); /* ldr x16/x8, [sp, #0]  */
  a64_w(&c, 0xF9400BE0u); /* ldr x0, [sp, #16] */
  a64_w(&c, 0xF94013E1u); /* ldr x1, [sp, #32] */
  a64_w(&c, 0xF9401BE2u); /* ldr x2, [sp, #48] */
  a64_w(&c, 0xF94023E3u); /* ldr x3, [sp, #64] */
  a64_w(&c, 0xF9402BE4u); /* ldr x4, [sp, #80] */
  a64_w(&c, 0xF94033E5u); /* ldr x5, [sp, #96] */
  a64_w(&c, is_macos ? 0xD4001001u : 0xD4000001u); /* svc #0x80 / svc #0 */
  a64_w(&c, 0xD65F03C0u); /* ret               */

  a64_parse_program(&c);
  if (c.err) { cc_free_ctx(&c); return NULL; }
  if (!c.funcs[main_id].defined) { cc_err(&c, 0, "undefined entry point 'main'"); cc_free_ctx(&c); return NULL; }

  if (!is_macos) {
    /* ---- Linux ARM64 Static W^X ELF64 (EM_AARCH64 = 183) ---- */
    uz text_off = 256u;
    uz rx_filesz = text_off + c.text_len + c.ro_len;
    uz data_off = (rx_filesz + 65535u) & ~65535u;
    if (data_off + c.data_len > CC_MAX_ELF_BYTES) {
      cc_err(&c, 0, "output ELF exceeds 4 MiB limit"); cc_free_ctx(&c); return NULL;
    }
    u64 base_va = 0x400000ULL;
    u64 text_va = base_va + text_off;
    u64 ro_va   = text_va + c.text_len;
    u64 data_va = base_va + data_off;
    u64 bss_va  = data_va + c.data_len;
    uz rw_memsz = c.data_len + c.bss_len; if (rw_memsz < 8u) rw_memsz = 8u;

    for (int i = 0; i < c.nfixs; i++) {
      CcFixup *fx = &c.fixs[i];
      if (fx->kind == FIX_CALL) {
        CcFunc *fn = &c.funcs[fx->target];
        if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
        a64_patch_b26(&c, fx->off, fn->text_off);
      } else if (fx->kind == FIX_RO_ABS64)  a64_patch_adrp(c.text, fx->off, text_va + fx->off, ro_va + fx->target);
      else if (fx->kind == FIX_DA_ABS64)    a64_patch_adrp(c.text, fx->off, text_va + fx->off, data_va + fx->target);
      else if (fx->kind == FIX_BSS_ABS64)   a64_patch_adrp(c.text, fx->off, text_va + fx->off, bss_va + fx->target);
    }

    u8 *elf = NULL; uz elen = 0, ecap = 0;
    static const u8 e_ident[16] = {0x7F,'E','L','F', 2, 1, 1, 0, 0,0,0,0,0,0,0,0};
    zip_putn_c(&elf, &elen, &ecap, e_ident, 16);
    cc_elf_u16(&elf, &elen, &ecap, 2u);     /* ET_EXEC */
    cc_elf_u16(&elf, &elen, &ecap, 183u);   /* EM_AARCH64 */
    cc_elf_u32(&elf, &elen, &ecap, 1u);
    cc_elf_u64(&elf, &elen, &ecap, text_va);
    cc_elf_u64(&elf, &elen, &ecap, 64ULL);
    cc_elf_u64(&elf, &elen, &ecap, 0ULL);
    cc_elf_u32(&elf, &elen, &ecap, 0u);
    cc_elf_u16(&elf, &elen, &ecap, 64u);
    cc_elf_u16(&elf, &elen, &ecap, 56u);
    cc_elf_u16(&elf, &elen, &ecap, 2u);
    cc_elf_u16(&elf, &elen, &ecap, 0u);
    cc_elf_u16(&elf, &elen, &ecap, 0u);
    cc_elf_u16(&elf, &elen, &ecap, 0u);
    /* Phdr 0: RX */
    cc_elf_u32(&elf, &elen, &ecap, 1u); cc_elf_u32(&elf, &elen, &ecap, 5u);
    cc_elf_u64(&elf, &elen, &ecap, 0ULL); cc_elf_u64(&elf, &elen, &ecap, base_va); cc_elf_u64(&elf, &elen, &ecap, base_va);
    cc_elf_u64(&elf, &elen, &ecap, rx_filesz); cc_elf_u64(&elf, &elen, &ecap, rx_filesz); cc_elf_u64(&elf, &elen, &ecap, 0x10000ULL);
    /* Phdr 1: RW */
    cc_elf_u32(&elf, &elen, &ecap, 1u); cc_elf_u32(&elf, &elen, &ecap, 6u);
    cc_elf_u64(&elf, &elen, &ecap, data_off); cc_elf_u64(&elf, &elen, &ecap, data_va); cc_elf_u64(&elf, &elen, &ecap, data_va);
    cc_elf_u64(&elf, &elen, &ecap, c.data_len); cc_elf_u64(&elf, &elen, &ecap, rw_memsz); cc_elf_u64(&elf, &elen, &ecap, 0x10000ULL);
    while (elen < text_off) { u8 z = 0; zip_putn_c(&elf, &elen, &ecap, &z, 1); }
    zip_putn_c(&elf, &elen, &ecap, c.text, c.text_len);
    zip_putn_c(&elf, &elen, &ecap, c.ro, c.ro_len);
    while (elen < data_off) { u8 z = 0; zip_putn_c(&elf, &elen, &ecap, &z, 1); }
    zip_putn_c(&elf, &elen, &ecap, c.data, c.data_len);
    cc_free_ctx(&c);
    *out_len = elen;
    return elf;
  }

  /* ---- macOS Apple Silicon ARM64 PIE Mach-O 64 + Ad-Hoc SHA-256 LC_CODE_SIGNATURE ---- */
  uz page16 = 0x4000u;
  uz text_off = 0x400u;
  uz ro_off = text_off + c.text_len;
  uz text_seg_sz = ((ro_off + c.ro_len) + page16 - 1u) & ~(page16 - 1u);
  uz data_off = text_seg_sz;
  uz data_seg_filesz = c.data_len > 0 ? ((c.data_len + page16 - 1u) & ~(page16 - 1u)) : page16;
  uz data_seg_vmsz = ((c.data_len + c.bss_len > 0 ? (c.data_len + c.bss_len) : 16u) + page16 - 1u) & ~(page16 - 1u);
  uz linkedit_off = data_off + data_seg_filesz;

  u64 base_va = 0x100000000ULL;
  u64 text_va = base_va + text_off;
  u64 ro_va   = base_va + ro_off;
  u64 data_va = base_va + data_off;
  u64 bss_va  = data_va + c.data_len;
  u64 linkedit_va = data_va + data_seg_vmsz;

  for (int i = 0; i < c.nfixs; i++) {
    CcFixup *fx = &c.fixs[i];
    if (fx->kind == FIX_CALL) {
      CcFunc *fn = &c.funcs[fx->target];
      if (!fn->defined) { cc_err(&c, 0, "undefined function '%s'", fn->name); cc_free_ctx(&c); return NULL; }
      a64_patch_b26(&c, fx->off, fn->text_off);
    } else if (fx->kind == FIX_RO_ABS64)  a64_patch_adrp(c.text, fx->off, text_va + fx->off, ro_va + fx->target);
    else if (fx->kind == FIX_DA_ABS64)    a64_patch_adrp(c.text, fx->off, text_va + fx->off, data_va + fx->target);
    else if (fx->kind == FIX_BSS_ABS64)   a64_patch_adrp(c.text, fx->off, text_va + fx->off, bss_va + fx->target);
  }

  /* Precompute CodeSignature SuperBlob dimensions (4096B code pages, SHA-256) */
  u32 n_slots = (u32)((linkedit_off + 4095u) / 4096u);
  static const char cs_ident[] = "shimu-arm64";
  u32 ident_len = (u32)sizeof(cs_ident); /* 12 bytes incl NUL */
  u32 cd_hdr_sz = 88u;
  u32 cd_sz = cd_hdr_sz + ident_len + n_slots * 32u;
  u32 sig_sz = 20u + cd_sz;
  uz linkedit_vmsz = (sig_sz + page16 - 1u) & ~(page16 - 1u);
  if (linkedit_off + sig_sz > CC_MAX_ELF_BYTES) {
    cc_err(&c, 0, "output Mach-O exceeds 4 MiB limit"); cc_free_ctx(&c); return NULL;
  }

  u8 *mo = NULL; uz mlen = 0, mcap = 0;
  u32 sizeofcmds = 72u + 232u + 152u + 72u + 32u + 56u + 24u + 24u + 16u; /* 680 bytes */
  /* mach_header_64 (32 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0xFEEDFACFu); /* MH_MAGIC_64 */
  cc_elf_u32(&mo, &mlen, &mcap, 0x0100000Cu); /* CPU_TYPE_ARM64 */
  cc_elf_u32(&mo, &mlen, &mcap, 0u);          /* CPU_SUBTYPE_ARM64_ALL */
  cc_elf_u32(&mo, &mlen, &mcap, 2u);          /* MH_EXECUTE */
  cc_elf_u32(&mo, &mlen, &mcap, 9u);          /* ncmds */
  cc_elf_u32(&mo, &mlen, &mcap, sizeofcmds);
  cc_elf_u32(&mo, &mlen, &mcap, 0x00200085u); /* MH_NOUNDEFS|MH_DYLDLINK|MH_TWOLEVEL|MH_PIE */
  cc_elf_u32(&mo, &mlen, &mcap, 0u);

#define MO_NAME16(s) do { u8 _n16[16]; memset(_n16, 0, 16); memcpy(_n16, (s), strlen(s)); zip_putn_c(&mo, &mlen, &mcap, _n16, 16); } while (0)
  /* 1. LC_SEGMENT_64 __PAGEZERO (72 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x19u); cc_elf_u32(&mo, &mlen, &mcap, 72u);
  MO_NAME16("__PAGEZERO");
  cc_elf_u64(&mo, &mlen, &mcap, 0ULL); cc_elf_u64(&mo, &mlen, &mcap, base_va);
  cc_elf_u64(&mo, &mlen, &mcap, 0ULL); cc_elf_u64(&mo, &mlen, &mcap, 0ULL);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);

  /* 2. LC_SEGMENT_64 __TEXT + __text + __cstring (232 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x19u); cc_elf_u32(&mo, &mlen, &mcap, 232u);
  MO_NAME16("__TEXT");
  cc_elf_u64(&mo, &mlen, &mcap, base_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)text_seg_sz);
  cc_elf_u64(&mo, &mlen, &mcap, 0ULL); cc_elf_u64(&mo, &mlen, &mcap, (u64)text_seg_sz);
  cc_elf_u32(&mo, &mlen, &mcap, 5u); cc_elf_u32(&mo, &mlen, &mcap, 5u);
  cc_elf_u32(&mo, &mlen, &mcap, 2u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  /* section __text (80 B) */
  MO_NAME16("__text"); MO_NAME16("__TEXT");
  cc_elf_u64(&mo, &mlen, &mcap, text_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)c.text_len);
  cc_elf_u32(&mo, &mlen, &mcap, (u32)text_off); cc_elf_u32(&mo, &mlen, &mcap, 2u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0x80000400u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  /* section __cstring (80 B) */
  MO_NAME16("__cstring"); MO_NAME16("__TEXT");
  cc_elf_u64(&mo, &mlen, &mcap, ro_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)c.ro_len);
  cc_elf_u32(&mo, &mlen, &mcap, (u32)ro_off); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 2u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);

  /* 3. LC_SEGMENT_64 __DATA + __data (152 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x19u); cc_elf_u32(&mo, &mlen, &mcap, 152u);
  MO_NAME16("__DATA");
  cc_elf_u64(&mo, &mlen, &mcap, data_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)data_seg_vmsz);
  cc_elf_u64(&mo, &mlen, &mcap, (u64)data_off); cc_elf_u64(&mo, &mlen, &mcap, (u64)data_seg_filesz);
  cc_elf_u32(&mo, &mlen, &mcap, 3u); cc_elf_u32(&mo, &mlen, &mcap, 3u);
  cc_elf_u32(&mo, &mlen, &mcap, 1u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  MO_NAME16("__data"); MO_NAME16("__DATA");
  cc_elf_u64(&mo, &mlen, &mcap, data_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)(c.data_len ? c.data_len : 8u));
  cc_elf_u32(&mo, &mlen, &mcap, (u32)data_off); cc_elf_u32(&mo, &mlen, &mcap, 3u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);

  /* 4. LC_SEGMENT_64 __LINKEDIT (72 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x19u); cc_elf_u32(&mo, &mlen, &mcap, 72u);
  MO_NAME16("__LINKEDIT");
  cc_elf_u64(&mo, &mlen, &mcap, linkedit_va); cc_elf_u64(&mo, &mlen, &mcap, (u64)linkedit_vmsz);
  cc_elf_u64(&mo, &mlen, &mcap, (u64)linkedit_off); cc_elf_u64(&mo, &mlen, &mcap, (u64)sig_sz);
  cc_elf_u32(&mo, &mlen, &mcap, 1u); cc_elf_u32(&mo, &mlen, &mcap, 1u);
  cc_elf_u32(&mo, &mlen, &mcap, 0u); cc_elf_u32(&mo, &mlen, &mcap, 0u);
#undef MO_NAME16

  /* 5. LC_LOAD_DYLINKER /usr/lib/dyld (32 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x0Eu); cc_elf_u32(&mo, &mlen, &mcap, 32u); cc_elf_u32(&mo, &mlen, &mcap, 12u);
  { u8 dy[20]; memset(dy, 0, 20); memcpy(dy, "/usr/lib/dyld", 13); zip_putn_c(&mo, &mlen, &mcap, dy, 20); }

  /* 6. LC_LOAD_DYLIB /usr/lib/libSystem.B.dylib (56 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x0Cu); cc_elf_u32(&mo, &mlen, &mcap, 56u);
  cc_elf_u32(&mo, &mlen, &mcap, 24u); cc_elf_u32(&mo, &mlen, &mcap, 2u);
  cc_elf_u32(&mo, &mlen, &mcap, 0x05270000u); cc_elf_u32(&mo, &mlen, &mcap, 0x00010000u);
  { u8 ls[32]; memset(ls, 0, 32); memcpy(ls, "/usr/lib/libSystem.B.dylib", 26); zip_putn_c(&mo, &mlen, &mcap, ls, 32); }

  /* 7. LC_BUILD_VERSION macOS 11.0 (24 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x32u); cc_elf_u32(&mo, &mlen, &mcap, 24u);
  cc_elf_u32(&mo, &mlen, &mcap, 1u); cc_elf_u32(&mo, &mlen, &mcap, 0x000B0000u);
  cc_elf_u32(&mo, &mlen, &mcap, 0x000B0000u); cc_elf_u32(&mo, &mlen, &mcap, 0u);

  /* 8. LC_MAIN (24 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x80000028u); cc_elf_u32(&mo, &mlen, &mcap, 24u);
  cc_elf_u64(&mo, &mlen, &mcap, (u64)text_off); cc_elf_u64(&mo, &mlen, &mcap, 0ULL);

  /* 9. LC_CODE_SIGNATURE (16 B) */
  cc_elf_u32(&mo, &mlen, &mcap, 0x1Du); cc_elf_u32(&mo, &mlen, &mcap, 16u);
  cc_elf_u32(&mo, &mlen, &mcap, (u32)linkedit_off); cc_elf_u32(&mo, &mlen, &mcap, sig_sz);

  /* Emit __TEXT (__text + __cstring) and __DATA padded to 16 KiB boundaries */
  while (mlen < text_off) { u8 z = 0; zip_putn_c(&mo, &mlen, &mcap, &z, 1); }
  zip_putn_c(&mo, &mlen, &mcap, c.text, c.text_len);
  zip_putn_c(&mo, &mlen, &mcap, c.ro, c.ro_len);
  while (mlen < data_off) { u8 z = 0; zip_putn_c(&mo, &mlen, &mcap, &z, 1); }
  zip_putn_c(&mo, &mlen, &mcap, c.data, c.data_len);
  while (mlen < linkedit_off) { u8 z = 0; zip_putn_c(&mo, &mlen, &mcap, &z, 1); }

  /* Compute pure-core SHA-256 ad-hoc LC_CODE_SIGNATURE SuperBlob + CodeDirectory! */
  cc_be32(&mo, &mlen, &mcap, 0xFADE0CC0u); /* CSMAGIC_EMBEDDED_SIGNATURE */
  cc_be32(&mo, &mlen, &mcap, sig_sz);
  cc_be32(&mo, &mlen, &mcap, 1u);          /* 1 blob */
  cc_be32(&mo, &mlen, &mcap, 0u);          /* CSSLOT_CODEDIRECTORY */
  cc_be32(&mo, &mlen, &mcap, 20u);         /* offset from SuperBlob */

  cc_be32(&mo, &mlen, &mcap, 0xFADE0C02u); /* CSMAGIC_CODEDIRECTORY */
  cc_be32(&mo, &mlen, &mcap, cd_sz);
  cc_be32(&mo, &mlen, &mcap, 0x00020400u); /* version 2.4 */
  cc_be32(&mo, &mlen, &mcap, 0x00020002u); /* CS_ADHOC | CS_LINKER_SIGNED */
  cc_be32(&mo, &mlen, &mcap, cd_hdr_sz + ident_len); /* hashOffset */
  cc_be32(&mo, &mlen, &mcap, cd_hdr_sz);   /* identOffset */
  cc_be32(&mo, &mlen, &mcap, 0u);          /* nSpecialSlots */
  cc_be32(&mo, &mlen, &mcap, n_slots);     /* nCodeSlots */
  cc_be32(&mo, &mlen, &mcap, (u32)linkedit_off); /* codeLimit */
  {
    u8 meta[4] = { 32u, 2u, 0u, 12u };     /* hashSize=32, hashType=SHA256(2), platform=0, pageSize=2^12(4096) */
    zip_putn_c(&mo, &mlen, &mcap, meta, 4);
  }
  cc_be32(&mo, &mlen, &mcap, 0u);          /* spare2 */
  cc_be32(&mo, &mlen, &mcap, 0u);          /* scatterOffset */
  cc_be32(&mo, &mlen, &mcap, 0u);          /* teamOffset */
  cc_be32(&mo, &mlen, &mcap, 0u);          /* spare3 */
  cc_be64(&mo, &mlen, &mcap, 0ULL);        /* codeLimit64 */
  cc_be64(&mo, &mlen, &mcap, 0ULL);        /* execSegBase */
  cc_be64(&mo, &mlen, &mcap, (u64)text_seg_sz); /* execSegLimit */
  cc_be64(&mo, &mlen, &mcap, 1ULL);        /* CS_EXECSEG_MAIN_BINARY */
  zip_putn_c(&mo, &mlen, &mcap, (const u8 *)cs_ident, ident_len);

  for (u32 s = 0; s < n_slots; s++) {
    uz poff = (uz)s * 4096u;
    uz plen = (linkedit_off - poff < 4096u) ? (linkedit_off - poff) : 4096u;
    u8 dig[32];
    sha256_raw_c(mo + poff, plen, dig);
    zip_putn_c(&mo, &mlen, &mcap, dig, 32);
  }

  cc_free_ctx(&c);
  *out_len = mlen;
  return mo;
}
