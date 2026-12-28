/* ============================================================================
 * base/cc/stage2/s2_parse.c — Target-Independent C99 Parser -> Stack IR
 *
 * Parses a C99 subset (mixed declarations, for-init declarations, compound
 * literals, designated field & index initializers, structs/unions/bitfields/
 * #pragma pack, enums, switch, do/while, goto/labels, local static vars,
 * function pointers, variadics, float/double) and emits 28-opcode Stack IR.
 * It refuses structs by value and variable-length arrays.
 * ============================================================================ */

#include "s2.h"

/* ---- Current Function & Control-Flow State ------------------------------- */

static S2Func *CUR_FN = NULL;
static long    CUR_FRAME = 0;
static long    G_STATIC_SEQ = 0;
static int     G_PARSE_DEPTH = 0;
static int     G_INIT_PROBE = 0;
#define S2_MAX_PARSE_DEPTH 160
#define S2_MAX_INIT_PROBE  4
#define S2_MAX_FRAME       0x20000000L
#define S2_MAX_AGG_SIZE    268435456L

typedef struct S2Ctrl {
  int     is_switch;
  int     break_lbl;
  int     cont_lbl;
  long    sw_slot;     /* local FP offset of switch selector */
  int     def_lbl;     /* -1 if none */
  s2_i64 *case_vals;
  int    *case_lbls;
  long    ncases;
  long    ccases;
} S2Ctrl;

static S2Ctrl G_CTRL[64];
static S2Ctrl G_CTRL_DUMMY;
static int    G_NCTRL = 0;

typedef struct S2GotoLbl {
  char *name;
  int   lbl;
  int   defined;
} S2GotoLbl;

static S2GotoLbl G_GLBLS[256];
static int       G_NGLBLS = 0;

void parse_reset(void) {
  CUR_FN = NULL;
  CUR_FRAME = 0;
  G_STATIC_SEQ = 0;
  G_PARSE_DEPTH = 0;
  G_INIT_PROBE = 0;
  G_NCTRL = 0;
  G_NGLBLS = 0;
}

/* ---- Token Cursor Helpers ------------------------------------------------ */

static S2Tok *pk_at(long off) {
  long p = G_POS + off;
  if (p >= G_NTOKS) p = G_NTOKS - 1;
  return &G_TOKS[p];
}
static S2Tok *pk(void) { return pk_at(0); }
static int    tk(void) { return G_HAD_ERR ? S2TK_EOF : pk()->kind; }

static void sync_err_loc(void) {
  S2Tok *t = pk();
  G_ERR_FILE = t->file;
  G_ERR_LINE = t->line;
}

static void handle_pragmas(void) {
  while (G_POS < G_NTOKS && G_TOKS[G_POS].kind == '#') {
    S2Tok *t = &G_TOKS[G_POS++];
    if (t->sval && strcmp(t->sval, "push") == 0) {
      if (G_PACK_SP < 32) G_PACK_STACK[G_PACK_SP++] = G_PACK_ALIGN;
      if (t->ival > 0) G_PACK_ALIGN = (int)t->ival;
    } else if (t->sval && strcmp(t->sval, "pop") == 0) {
      if (G_PACK_SP > 0) G_PACK_ALIGN = G_PACK_STACK[--G_PACK_SP];
      else G_PACK_ALIGN = 0;
    } else {
      G_PACK_ALIGN = (int)t->ival;
    }
  }
}

static S2Tok *adv(void) {
  S2Tok *t;
  if (G_HAD_ERR) return &G_TOKS[G_NTOKS > 0 ? G_NTOKS - 1 : 0];
  handle_pragmas();
  t = pk();
  G_ERR_FILE = t->file;
  G_ERR_LINE = t->line;
  if (G_POS + 1 < G_NTOKS) G_POS++;
  handle_pragmas();
  return t;
}

static int consume(int k) {
  handle_pragmas();
  if (tk() == k) { adv(); return 1; }
  return 0;
}

static void expect(int k, const char *msg) {
  handle_pragmas();
  sync_err_loc();
  if (tk() != k) s2_die(msg);
  adv();
}

/* 1 if the attribute `s` changes the layout of a struct or of a variable */
static int is_layout_attr(const char *s) {
  return strcmp(s, "packed") == 0 || strcmp(s, "__packed__") == 0 ||
         strcmp(s, "aligned") == 0 || strcmp(s, "__aligned__") == 0;
}

/* Skip each attribute that has no effect on the layout */
static void skip_attrs(void) {
  handle_pragmas();
  while (tk() == S2KW_ATTR || tk() == S2KW_EXTENSION) {
    if (tk() == S2KW_EXTENSION) { adv(); continue; }
    adv();
    if (tk() == '(') {
      int d = 1; adv();
      while (d > 0 && tk() != S2TK_EOF) {
        /* In `((name(args)))` the attribute name is at depth 2 */
        if (d == 2 && tk() == S2TK_IDENT && is_layout_attr(pk()->sval)) {
          sync_err_loc();
          s2_die("unsupported __attribute__ layout modifier (use #pragma pack)");
          return;
        }
        if (tk() == '(') d++;
        else if (tk() == ')') d--;
        adv();
      }
    }
  }
}

/* ---- IR Emission Helpers ------------------------------------------------- */

static int new_lbl(void) {
  if (!CUR_FN) { s2_die("control-flow expression outside function"); return 0; }
  return CUR_FN->nlabels++;
}

static void ir_emit(int op, s2_i64 a, s2_i64 b, s2_i64 c) {
  S2Op *o;
  if (!CUR_FN || G_HAD_ERR) return;
#ifdef S2_EMBEDDED
  if (CUR_FN->nops >= 262144L) {
    s2_die("function IR size limit exceeded");
    return;
  }
#endif
  if (CUR_FN->nops >= CUR_FN->cops) {
    long nc = CUR_FN->cops ? CUR_FN->cops * 2 : 256;
    S2Op *np = (S2Op *)s2_realloc(CUR_FN->ops, nc * (long)sizeof(S2Op));
    if (!np) return;
    CUR_FN->ops = np;
    CUR_FN->cops = nc;
  }
  o = &CUR_FN->ops[CUR_FN->nops++];
  o->op = op; o->a = a; o->b = b; o->c = c;
}

static void ir_lbl(int l) { ir_emit(IR_LABEL, l, 0, 0); }

static long alloc_local_slot(long sz, long al) {
  if (al < 1) al = 1;
  if (sz < 1) sz = 1;
  if (CUR_FRAME > S2_MAX_FRAME - sz - al) {
    s2_die("function stack frame is too large");
    return -CUR_FRAME;
  }
  CUR_FRAME += sz;
  if (al > 1) {
    long rem = CUR_FRAME % al;
    if (rem != 0) CUR_FRAME += (al - rem);
  }
  return -CUR_FRAME;
}

static long add_call_sig(int nargs, int nfixed, int is_vararg, int ret_kind, const unsigned char *akinds) {
  long sid, aoff;
  S2CallSig *cs;
  if (G_HAD_ERR) return 0;
  if (G_NARG_KINDS + nargs > G_CARG_KINDS) {
    long nc = G_CARG_KINDS ? G_CARG_KINDS * 2 + nargs : 512 + nargs;
    unsigned char *np = (unsigned char *)s2_realloc(G_ARG_KINDS, nc);
    if (!np) return 0;
    G_ARG_KINDS = np;
    G_CARG_KINDS = nc;
  }
  aoff = G_NARG_KINDS;
  if (nargs > 0) memcpy(G_ARG_KINDS + aoff, akinds, (size_t)nargs);
  G_NARG_KINDS += nargs;

  if (G_NCALL_SIGS >= G_CCALL_SIGS) {
    long nc = G_CCALL_SIGS ? G_CCALL_SIGS * 2 : 256;
    S2CallSig *np = (S2CallSig *)s2_realloc(G_CALL_SIGS, nc * (long)sizeof(S2CallSig));
    if (!np) return 0;
    G_CALL_SIGS = np;
    G_CCALL_SIGS = nc;
  }
  sid = G_NCALL_SIGS++;
  cs = &G_CALL_SIGS[sid];
  cs->nargs = nargs;
  cs->nfixed = nfixed;
  cs->is_vararg = is_vararg;
  cs->ret_kind = ret_kind;
  cs->arg_off = (int)aoff;
  return sid;
}

static int find_or_add_goto_lbl(const char *name) {
  int i;
  for (i = 0; i < G_NGLBLS; i++) {
    if (strcmp(G_GLBLS[i].name, name) == 0) return i;
  }
  if (G_NGLBLS >= 256) {
    s2_die("too many goto labels in function");
    return 0;
  }
  G_GLBLS[G_NGLBLS].name = s2_strdup(name);
  G_GLBLS[G_NGLBLS].lbl = new_lbl();
  G_GLBLS[G_NGLBLS].defined = 0;
  return G_NGLBLS++;
}

/* ---- Forward Declarations ------------------------------------------------ */

static s2_i64  parse_const_expr(void);
static S2Type *parse_type_name(void);
static S2Type *parse_decl_specs(int *is_typedef, int *is_static, int *is_extern);
static S2Type *parse_declarator(S2Type *base, char **out_name);
static S2Type *s2_parse_expr(void);
static S2Type *parse_assign_from(S2Type *lt, int lv, S2Field *bf);
static S2Type *parse_cond_from(S2Type *lt);
static S2Type *parse_assign(void);
static S2Type *parse_unary(int *is_lval, S2Field **out_bf);
static S2Type *parse_expr_lval(int *is_lval, S2Field **out_bf);
static void    parse_stmt(void);
static void    parse_compound(int push_scope);
static void    parse_local_init(S2Type *t, long base_off);
static void    parse_global_init(S2Type *t, long base_off);
static S2Type *complete_array_type(S2Type *t, int is_static);
static S2Type *parse_struct_or_union(int is_union);

static int is_type_start_tok(S2Tok *t) {
  int k = t->kind;
  if (k == S2KW_VOID || k == S2KW_CHAR || k == S2KW_SHORT || k == S2KW_INT ||
      k == S2KW_LONG || k == S2KW_SIGNED || k == S2KW_UNSIGNED || k == S2KW_FLOAT ||
      k == S2KW_DOUBLE || k == S2KW_BOOL || k == S2KW_STRUCT || k == S2KW_UNION ||
      k == S2KW_ENUM || k == S2KW_TYPEDEF || k == S2KW_EXTERN || k == S2KW_STATIC ||
      k == S2KW_AUTO || k == S2KW_REGISTER || k == S2KW_CONST || k == S2KW_VOLATILE ||
      k == S2KW_RESTRICT || k == S2KW_INLINE || k == S2KW_ATTR || k == S2KW_EXTENSION) {
    return 1;
  }
  if (k == S2TK_IDENT && find_typedef(t->sval) != NULL) return 1;
  return 0;
}

static int is_type_start(void) {
  handle_pragmas();
  return is_type_start_tok(pk());
}

/* ---- Constant Expression Evaluator --------------------------------------- */

/* Value of an integer constant expression and its C99 type. The integer
 * promotions leave four types, which are `int`, `unsigned int` and the two
 * 64-bit types. */
typedef struct S2ConstVal {
  s2_i64 v;      /* sign-extended if signed, zero-extended if unsigned */
  int    is_u;   /* 1 for an unsigned type */
  int    is_32;  /* 1 for a 32-bit type */
  int    is_f;   /* 1 after a cast to `float` or `double`, as in `(float)640` */
} S2ConstVal;

static void ce_cond(S2ConstVal *out);
static void ce_unary(S2ConstVal *out);

static void ce_set(S2ConstVal *r, s2_u64 v, int is_u, int is_32) {
  if (is_32) {
    v &= (s2_u64)0xFFFFFFFFUL;
    if (!is_u && v > (s2_u64)0x7FFFFFFFUL) v |= S2_U64_C(0xFFFFFFFFUL, 0UL);
  }
  r->v = (s2_i64)v;
  r->is_u = is_u;
  r->is_32 = is_32;
  r->is_f = 0;
}

static void ce_need_int(const S2ConstVal *r) {
  if (r->is_f) s2_die("floating-point arithmetic in a constant expression is not supported");
}

/* C99 gives each enumerator the type `int`. A value that does not fit takes
 * `unsigned int` or a 64-bit type, as in GCC. */
static S2Type *enum_val_type(s2_i64 v) {
  if (v >= -(s2_i64)2147483647L - 1 && v <= (s2_i64)2147483647L) return S2T_INT;
  if (v >= 0 && v <= (s2_i64)0xFFFFFFFFUL) return S2T_UINT;
  return S2T_LONG;
}

/* Read an expression for its type only, as `sizeof` does, and drop its code.
 * `is_full` is 1 for an assignment expression and 0 for a unary expression. */
static S2Type *parse_for_type(int is_full) {
  S2Func *save_fn = CUR_FN;
  long save_ops = CUR_FN ? CUR_FN->nops : 0;
  long save_ro = G_RODATA.len;
  long save_fr = CUR_FRAME;
  S2Func dummy;
  S2Type *t;
  int lv = 0;
  S2Field *bf = NULL;
  memset(&dummy, 0, sizeof(dummy));
  if (!CUR_FN) CUR_FN = &dummy;
  t = is_full ? parse_assign() : parse_unary(&lv, &bf);
  CUR_FN = save_fn;
  if (CUR_FN) CUR_FN->nops = save_ops;
  G_RODATA.len = save_ro;
  CUR_FRAME = save_fr;
  s2_free(dummy.ops);
  return t;
}

/* Read the operand after the `sizeof` keyword and return its size */
static long parse_sizeof(void) {
  S2Type *t = NULL;
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      t = parse_type_name();
      expect(')', "expected ')' after sizeof(type)");
      if (tk() == '{') t = NULL; /* compound literal */
    }
    if (!t) G_POS = save;
  }
  if (!t) t = parse_for_type(0);
  if (t->kind == TY_VOID) return 1; /* as in GNU C */
  if (!t->is_complete) { s2_die("sizeof needs a complete type"); return 0; }
  return ty_size(t);
}

static void ce_primary(S2ConstVal *out) {
  int sz_32 = (s2_ptr_size() == 4);
  int k;
  ce_set(out, (s2_u64)0, 0, 1);
  handle_pragmas();
  sync_err_loc();
  k = tk();
  if (k == '(') {
    adv();
    ce_cond(out);
    expect(')', "expected ')' in constant expression");
    return;
  }
  if (k == S2TK_INT || k == S2TK_UINT || k == S2TK_LONG || k == S2TK_ULONG) {
    s2_u64 v = adv()->ival;
    ce_set(out, v, k == S2TK_UINT || k == S2TK_ULONG, k == S2TK_INT || k == S2TK_UINT);
    return;
  }
  if (k == S2KW_SIZEOF) {
    adv();
    ce_set(out, (s2_u64)parse_sizeof(), 1, sz_32);
    return;
  }
  if (k == S2KW_OFFSETOF) {
    S2Type *st;
    s2_u64 off = 0;
    adv();
    expect('(', "expected '(' after offsetof");
    st = parse_type_name();
    expect(',', "expected ',' in offsetof");
    for (;;) {
      S2Tok *ft;
      long foff = 0;
      S2Field *f;
      if (tk() != S2TK_IDENT) { s2_die("expected field name in offsetof"); return; }
      ft = adv();
      f = ty_find_field(st, ft->sval, &foff);
      if (!f) { s2_die2("offsetof: unknown field ", ft->sval); return; }
      if (f->bit_w > 0) { s2_die2("offsetof: field is a bitfield: ", ft->sval); return; }
      off += (s2_u64)foff;
      st = f->type;
      while (consume('[')) {
        s2_i64 idx = parse_const_expr();
        expect(']', "expected ']' in offsetof");
        if (st->kind != TY_ARRAY) { s2_die("offsetof: subscript of a field that is not an array"); return; }
        off += (s2_u64)idx * (s2_u64)ty_size(st->base);
        st = st->base;
      }
      if (!consume('.')) break;
    }
    expect(')', "expected ')' in offsetof");
    ce_set(out, off, 1, sz_32);
    return;
  }
  if (k == S2TK_IDENT) {
    S2Tok *t = adv();
    s2_i64 ev = 0;
    if (find_enum_val(t->sval, &ev)) {
      S2Type *et = enum_val_type(ev);
      ce_set(out, (s2_u64)ev, et == S2T_UINT, et != S2T_LONG);
    } else {
      s2_die2("non-constant identifier in constant expression: ", t->sval);
    }
    return;
  }
  s2_die("expected constant expression");
}

static void ce_cast(S2ConstVal *r, S2Type *t) {
  int k = t->kind;
  if (k == TY_FLOAT || k == TY_DOUBLE) { r->is_f = 1; return; }
  if (k == TY_BOOL) ce_set(r, r->v ? (s2_u64)1 : (s2_u64)0, 0, 1);
  else if (k == TY_CHAR) ce_set(r, (s2_u64)(s2_i64)(signed char)r->v, 0, 1);
  else if (k == TY_UCHAR) ce_set(r, (s2_u64)r->v & (s2_u64)255, 0, 1);
  else if (k == TY_SHORT) ce_set(r, (s2_u64)(s2_i64)(short)r->v, 0, 1);
  else if (k == TY_USHORT) ce_set(r, (s2_u64)r->v & (s2_u64)65535UL, 0, 1);
  else if (k == TY_INT || k == TY_UINT) ce_set(r, (s2_u64)r->v, k == TY_UINT, 1);
  else if (k == TY_LONG || k == TY_ULONG) ce_set(r, (s2_u64)r->v, k == TY_ULONG, 0);
  else if (k == TY_PTR) ce_set(r, (s2_u64)r->v, 1, s2_ptr_size() == 4);
  else s2_die("cast to a non-scalar type in a constant expression");
}

static void ce_unary_inner(S2ConstVal *out) {
  handle_pragmas();
  if (consume('+')) { ce_unary(out); return; }
  if (consume('-')) {
    ce_unary(out);
    if (out->is_f) {
      if (out->is_u && out->v < 0) ce_need_int(out);
      ce_set(out, (s2_u64)0 - (s2_u64)out->v, 0, 0);
      out->is_f = 1;
    } else {
      ce_set(out, (s2_u64)0 - (s2_u64)out->v, out->is_u, out->is_32);
    }
    return;
  }
  if (consume('~')) {
    ce_unary(out);
    ce_need_int(out);
    ce_set(out, ~(s2_u64)out->v, out->is_u, out->is_32);
    return;
  }
  if (consume('!')) {
    ce_unary(out);
    ce_set(out, out->v ? (s2_u64)0 : (s2_u64)1, 0, 1);
    return;
  }
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *t = parse_type_name();
      if (consume(')')) {
        ce_unary(out);
        ce_cast(out, t);
        return;
      }
    }
    G_POS = save;
  }
  ce_primary(out);
}

static void ce_unary(S2ConstVal *out) {
  ce_set(out, (s2_u64)0, 0, 1);
  if (G_HAD_ERR) return;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("constant expression nesting too deep");
    return;
  }
  ce_unary_inner(out);
  G_PARSE_DEPTH--;
}

/* Usual arithmetic conversions. The wider operand gives the type. At equal
 * width, an unsigned operand gives the type. */
static void ce_usual(S2ConstVal *a, S2ConstVal *b) {
  int is_32 = a->is_32 && b->is_32;
  int is_u = (a->is_u && a->is_32 == is_32) || (b->is_u && b->is_32 == is_32);
  ce_need_int(a);
  ce_need_int(b);
  ce_set(a, (s2_u64)a->v, is_u, is_32);
  ce_set(b, (s2_u64)b->v, is_u, is_32);
}

/* l = l << r or l >> r. The type of `l` is the type of the result. A count that
 * is out of range gives 0, or the sign bits for a signed `>>`. */
static void ce_shift(int op, S2ConstVal *l, const S2ConstVal *r) {
  s2_u64 v = (s2_u64)l->v;
  int is_big = (r->v < 0 || r->v >= 64);
  int is_neg = (op == S2TK_SHR && !l->is_u && l->v < 0);
  int n = is_big ? 0 : (int)r->v;
  ce_need_int(l);
  ce_need_int(r);
  if (is_neg) v = ~v;
  if (is_big) v = (s2_u64)0;
  else if (op == S2TK_SHL) v = v << n;
  else v = v >> n;
  if (is_neg) v = ~v;
  ce_set(l, v, l->is_u, l->is_32);
}

/* l = l op r for each binary operator */
static void ce_binop(int op, S2ConstVal *l, S2ConstVal *r) {
  s2_u64 a, b;
  if (op == S2TK_AND || op == S2TK_OR) {
    int is_true = (op == S2TK_AND) ? (l->v != 0 && r->v != 0) : (l->v != 0 || r->v != 0);
    ce_set(l, (s2_u64)is_true, 0, 1);
    return;
  }
  if (op == S2TK_SHL || op == S2TK_SHR) { ce_shift(op, l, r); return; }
  ce_usual(l, r);
  a = (s2_u64)l->v;
  b = (s2_u64)r->v;
  if (op == '*') a = a * b;
  else if (op == '+') a = a + b;
  else if (op == '-') a = a - b;
  else if (op == '&') a = a & b;
  else if (op == '^') a = a ^ b;
  else if (op == '|') a = a | b;
  else if (op == '/') {
    if (b == 0) { s2_die("const div by zero"); return; }
    if (l->is_u) a = a / b;
    else if (r->v == -1) a = (s2_u64)0 - a;
    else a = (s2_u64)(l->v / r->v);
  } else if (op == '%') {
    if (b == 0) { s2_die("const mod by zero"); return; }
    if (l->is_u) a = a % b;
    else if (r->v == -1) a = (s2_u64)0;
    else a = (s2_u64)(l->v % r->v);
  } else {
    int is_lt = l->is_u ? (a < b) : (l->v < r->v);
    int is_eq = (a == b);
    int res;
    if (op == '<') res = is_lt;
    else if (op == '>') res = !is_lt && !is_eq;
    else if (op == S2TK_LE) res = is_lt || is_eq;
    else if (op == S2TK_GE) res = !is_lt;
    else if (op == S2TK_EQ) res = is_eq;
    else res = !is_eq;
    ce_set(l, (s2_u64)res, 0, 1);
    return;
  }
  ce_set(l, a, l->is_u, l->is_32);
}

/* Precedence of a binary operator, or 0 for another token */
#define S2_PREC_MUL 10
static int ce_prec(int op) {
  if (op == '*' || op == '/' || op == '%') return S2_PREC_MUL;
  if (op == '+' || op == '-') return 9;
  if (op == S2TK_SHL || op == S2TK_SHR) return 8;
  if (op == '<' || op == '>' || op == S2TK_LE || op == S2TK_GE) return 7;
  if (op == S2TK_EQ || op == S2TK_NE) return 6;
  if (op == '&') return 5;
  if (op == '^') return 4;
  if (op == '|') return 3;
  if (op == S2TK_AND) return 2;
  if (op == S2TK_OR) return 1;
  return 0;
}

/* Read operands and the operators of precedence `min` or higher */
static void ce_binary(S2ConstVal *l, int min) {
  ce_unary(l);
  for (;;) {
    S2ConstVal r;
    int op = tk();
    int p = ce_prec(op);
    if (p == 0 || p < min) return;
    adv();
    ce_binary(&r, p + 1);
    ce_binop(op, l, &r);
  }
}

static void ce_cond(S2ConstVal *out) {
  ce_binary(out, 1);
  if (consume('?')) {
    S2ConstVal t, f;
    int is_true = (out->v != 0);
    if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
      G_PARSE_DEPTH--;
      s2_die("constant expression nesting too deep");
      return;
    }
    ce_cond(&t);
    expect(':', "expected ':' in constant ternary");
    ce_cond(&f);
    G_PARSE_DEPTH--;
    if (t.is_f || f.is_f) {
      if (is_true) *out = t;
      else *out = f;
      out->is_f = 1;
      return;
    }
    ce_usual(&t, &f);
    if (is_true) *out = t;
    else *out = f;
  }
}

static s2_i64 parse_const_expr(void) {
  S2ConstVal r;
  ce_cond(&r);
  if (r.is_f) { s2_die("expected an integer constant expression"); return 0; }
  return r.v;
}

/* ---- Struct, Union, Enum & Declarator Parsing ---------------------------- */

static S2Type *parse_struct_or_union_inner(int is_union) {
  char *tag = NULL;
  S2Type *st = NULL;
  if (tk() == S2TK_IDENT) {
    tag = adv()->sval;
  }
  skip_attrs();
  if (tk() != '{') {
    if (!tag) { s2_die("expected struct/union tag or body"); return S2T_INT; }
    st = find_tag(tag);
    if (!st) {
      st = ty_new(is_union ? TY_UNION : TY_STRUCT);
      st->tag = tag;
      add_tag(tag, st);
    }
    return st;
  }
  /* Definition with body. A second body for the same tag, also one inside the
   * first body, would make a struct that contains itself. */
  if (tag) {
    st = find_tag_cur(tag);
    if (st && (st->is_complete || st->is_defining)) {
      s2_die2("redefinition of struct/union: ", tag);
      return st;
    }
    if (!st) {
      st = ty_new(is_union ? TY_UNION : TY_STRUCT);
      st->tag = tag;
      add_tag(tag, st);
    }
  } else {
    st = ty_new(is_union ? TY_UNION : TY_STRUCT);
  }
  adv(); /* consume '{' */
  st->is_defining = 1;
  {
    S2Field *head = NULL, *tail = NULL;
    long cur_off = 0;
    long max_align = 1;
    long max_size = 0;
    int cur_bf_bit = 0;
    long cur_bf_off = 0;
    long cur_bf_unit = 0;

    while (tk() != '}' && tk() != S2TK_EOF) {
      int dummy1 = 0, dummy2 = 0, dummy3 = 0;
      S2Type *btype;
      handle_pragmas();
      if (consume(';')) continue;
      btype = parse_decl_specs(&dummy1, &dummy2, &dummy3);
      /* Anonymous struct/union member: `union { int i; double d; };` */
      if (tk() == ';') {
        S2Field *f;
        long fsz, fal;
        adv();
        if (!btype || !btype->is_complete) {
          s2_die("incomplete anonymous member in struct/union");
          continue;
        }
        if (!ty_is_agg(btype)) continue; /* `enum { A, B };` declares constants and no member */
        f = (S2Field *)s2_alloc((long)sizeof(S2Field));
        fsz = ty_size(btype);
        fal = ty_align(btype);
        if (G_PACK_ALIGN > 0 && fal > G_PACK_ALIGN) fal = G_PACK_ALIGN;
        cur_bf_unit = 0;
        if (!is_union) {
          long rem = cur_off % fal;
          if (rem != 0) cur_off += (fal - rem);
          f->off = cur_off;
          cur_off += fsz;
        } else {
          f->off = 0;
          if (fsz > max_size) max_size = fsz;
        }
        if (fal > max_align) max_align = fal;
        f->name = NULL;
        f->type = btype;
        f->bit_off = -1;
        f->bit_w = 0;
        if (!head) head = tail = f; else { tail->next = f; tail = f; }
        if (cur_off > S2_MAX_AGG_SIZE || max_size > S2_MAX_AGG_SIZE) s2_die("struct/union is larger than 256 MiB");
        continue;
      }
      for (;;) {
        char *fname = NULL;
        S2Type *ftype = btype;
        int bw = -1;
        S2Field *f;
        long fsz, fal;
        if (tk() != ':') {
          ftype = parse_declarator(btype, &fname);
        }
        if (consume(':')) {
          s2_i64 w = parse_const_expr();
          if (w < 0 || w > 64 || (w == 0 && fname)) { s2_die("invalid bitfield width"); w = 1; }
          bw = (int)w;
        }
        skip_attrs();
        if (!ftype || (!ftype->is_complete && !(ftype->kind == TY_ARRAY && ftype->arr_len < 0))) {
          s2_die("incomplete member type in struct/union");
          ftype = S2T_INT;
        }
        if (bw >= 0 && !ty_is_int(ftype)) { s2_die("bitfield needs an integer type"); ftype = S2T_INT; }
        if (bw < 0 && !fname) s2_die("expected a member name in struct/union");
        fsz = ty_size(ftype);
        fal = ty_align(ftype);
        if (bw >= 0 && fsz > 0 && bw > (int)(fsz * 8)) {
          s2_die("bitfield width exceeds type size");
          bw = (int)(fsz * 8);
        }
        if (G_PACK_ALIGN > 0 && fal > G_PACK_ALIGN) fal = G_PACK_ALIGN;
        f = (S2Field *)s2_alloc((long)sizeof(S2Field));
        f->name = fname;
        f->type = ftype;
        f->bit_off = -1;
        f->bit_w = 0;

        if (bw >= 0) {
          long unit_sz = fsz > 0 ? fsz : 4;
          int unit_bits = (int)(unit_sz * 8);
          if (bw == 0) {
            cur_bf_unit = 0;
          } else if (!is_union) {
            if (cur_bf_unit != unit_sz || cur_bf_bit + bw > unit_bits) {
              long rem = cur_off % fal;
              if (rem != 0) cur_off += (fal - rem);
              cur_bf_off = cur_off;
              cur_off += unit_sz;
              cur_bf_unit = unit_sz;
              cur_bf_bit = 0;
            }
            f->off = cur_bf_off;
            f->bit_off = cur_bf_bit;
            f->bit_w = bw;
            cur_bf_bit += bw;
            if (fal > max_align) max_align = fal;
          } else {
            f->off = 0;
            f->bit_off = 0;
            f->bit_w = bw;
            if (unit_sz > max_size) max_size = unit_sz;
            if (fal > max_align) max_align = fal;
          }
        } else {
          cur_bf_unit = 0;
          if (!is_union) {
            long rem = cur_off % fal;
            if (rem != 0) cur_off += (fal - rem);
            f->off = cur_off;
            cur_off += fsz;
          } else {
            f->off = 0;
            if (fsz > max_size) max_size = fsz;
          }
          if (fal > max_align) max_align = fal;
        }
        /* An unnamed bitfield is only padding. It is not in the list, so member
         * lookup and initializers do not see it (C99 6.7.8). */
        if (bw < 0 || fname) {
          if (!head) head = tail = f; else { tail->next = f; tail = f; }
        }
        if (cur_off > S2_MAX_AGG_SIZE || max_size > S2_MAX_AGG_SIZE) s2_die("struct/union is larger than 256 MiB");
        if (!consume(',')) break;
      }
      expect(';', "expected ';' after struct/union member");
    }
    expect('}', "expected '}' closing struct/union");
    if (is_union) cur_off = max_size;
    if (max_align > 1) {
      long rem = cur_off % max_align;
      if (rem != 0) cur_off += (max_align - rem);
    }
    st->fields = head;
    st->size = cur_off;
    st->align = max_align;
    st->is_complete = 1;
    st->is_defining = 0;
  }
  skip_attrs();
  return st;
}

static S2Type *parse_struct_or_union(int is_union) {
  S2Type *r;
  if (G_HAD_ERR) return S2T_INT;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("struct/union nesting too deep");
    return S2T_INT;
  }
  r = parse_struct_or_union_inner(is_union);
  G_PARSE_DEPTH--;
  return r;
}

static S2Type *parse_enum(void) {
  if (tk() == S2TK_IDENT) adv();
  if (consume('{')) {
    s2_i64 val = 0;
    while (tk() != '}' && tk() != S2TK_EOF) {
      S2Tok *nt;
      if (tk() != S2TK_IDENT) { s2_die("expected enumerator identifier"); break; }
      nt = adv();
      if (consume('=')) {
        S2ConstVal cv;
        ce_cond(&cv);
        ce_need_int(&cv);
        if (cv.is_u && cv.v < 0) s2_die2("enumerator value is too large: ", nt->sval);
        if (G_HAD_ERR) break;
        val = cv.v;
      }
      add_enum_val(nt->sval, val);
      val = (s2_i64)((s2_u64)val + (s2_u64)1);
      if (!consume(',')) break;
    }
    expect('}', "expected '}' closing enum");
  }
  return S2T_INT;
}

static S2Type *parse_decl_specs(int *is_typedef, int *is_static, int *is_extern) {
  int saw_void = 0, saw_char = 0, saw_short = 0, saw_int = 0, saw_long = 0;
  int saw_signed = 0, saw_unsigned = 0, saw_float = 0, saw_double = 0, saw_bool = 0;
  S2Type *user_t = NULL;
  int saw_any = 0;

  *is_typedef = 0; *is_static = 0; *is_extern = 0;
  handle_pragmas();
  for (;;) {
    int k = tk();
    if (k == S2KW_TYPEDEF) { *is_typedef = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_STATIC)  { *is_static = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_EXTERN)  { *is_extern = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_AUTO || k == S2KW_REGISTER || k == S2KW_CONST || k == S2KW_VOLATILE ||
        k == S2KW_RESTRICT || k == S2KW_INLINE) { adv(); saw_any = 1; continue; }
    if (k == S2KW_ATTR || k == S2KW_EXTENSION) { skip_attrs(); saw_any = 1; continue; }
    if (k == S2KW_VOID)     { saw_void = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_BOOL)     { saw_bool = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_CHAR)     { saw_char = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_SHORT)    { saw_short = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_INT)      { saw_int = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_LONG)     { saw_long++; adv(); saw_any = 1; continue; }
    if (k == S2KW_SIGNED)   { saw_signed = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_UNSIGNED) { saw_unsigned = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_FLOAT)    { saw_float = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_DOUBLE)   { saw_double = 1; adv(); saw_any = 1; continue; }
    if (k == S2KW_STRUCT && !user_t) { adv(); user_t = parse_struct_or_union(0); saw_any = 1; continue; }
    if (k == S2KW_UNION  && !user_t) { adv(); user_t = parse_struct_or_union(1); saw_any = 1; continue; }
    if (k == S2KW_ENUM   && !user_t) { adv(); user_t = parse_enum(); saw_any = 1; continue; }
    if (k == S2TK_IDENT && !user_t && !saw_void && !saw_char && !saw_short &&
        !saw_int && !saw_long && !saw_signed && !saw_unsigned && !saw_float &&
        !saw_double && !saw_bool) {
      S2Type *td = find_typedef(pk()->sval);
      if (td) { adv(); user_t = td; saw_any = 1; continue; }
    }
    break;
  }
  if (!saw_any) { sync_err_loc(); s2_die("expected type specifier"); }
  if (user_t) return user_t;
  if (saw_void) return S2T_VOID;
  if (saw_bool) return S2T_BOOL;
  if (saw_float) return S2T_FLOAT;
  if (saw_double) return S2T_DOUBLE;
  if (saw_char) return saw_unsigned ? S2T_UCHAR : S2T_CHAR;
  if (saw_short) return saw_unsigned ? S2T_USHORT : S2T_SHORT;
  if (saw_long >= 2) return saw_unsigned ? S2T_ULONG : S2T_LONG;
  if (saw_long == 1) {
    /* LLP64 on Win64 & ILP32 on wasm32: long is 32-bit; LP64 (or wasm --long64): long is 64-bit! */
    if (s2_long_size() == 4) return saw_unsigned ? S2T_UINT : S2T_INT;
    return saw_unsigned ? S2T_ULONG : S2T_LONG;
  }
  if (saw_unsigned) return S2T_UINT;
  return S2T_INT;
}

static S2Type *parse_type_suffix(S2Type *base);

static S2Type *parse_type_suffix_inner(S2Type *base) {
  if (consume('[')) {
    s2_i64 len = -1;
    while (tk() == S2KW_CONST || tk() == S2KW_VOLATILE || tk() == S2KW_RESTRICT || tk() == S2KW_STATIC) adv();
    if (tk() != ']') {
      len = parse_const_expr();
      if (len < 0) { s2_die("negative array size"); len = 0; }
      if (len > (s2_i64)0x3FFFFFFFL) { s2_die("array size overflow"); len = 0; }
    }
    expect(']', "expected ']' in array declarator");
    base = parse_type_suffix(base);
    return ty_array(base, (long)len);
  }
  if (consume('(')) {
    S2Type *ft = ty_func(base);
    S2Param *head = NULL, *tail = NULL;
    int np = 0;
    if (consume(')')) {
      ft->is_oldstyle = 1;
      ft->nparams = -1;
      return ft;
    }
    if (tk() == S2KW_VOID && pk_at(1)->kind == ')') {
      adv(); adv();
      ft->nparams = 0;
      return ft;
    }
    for (;;) {
      int d1, d2, d3;
      S2Type *pt;
      char *pn = NULL;
      S2Param *pr;
      if (consume(S2TK_ELLIPSIS)) {
        ft->is_vararg = 1;
        break;
      }
      pt = parse_decl_specs(&d1, &d2, &d3);
      pt = parse_declarator(pt, &pn);
      if (pt->kind == TY_ARRAY) pt = ty_ptr(pt->base);
      if (pt->kind == TY_FUNC) pt = ty_ptr(pt);
      pr = (S2Param *)s2_alloc((long)sizeof(S2Param));
      pr->name = pn;
      pr->type = pt;
      if (!head) head = tail = pr; else { tail->next = pr; tail = pr; }
      np++;
      if (!consume(',')) break;
    }
    expect(')', "expected ')' in parameter list");
    ft->params = head;
    ft->nparams = np;
    return ft;
  }
  return base;
}

static S2Type *parse_type_suffix(S2Type *base) {
  S2Type *r;
  if (G_HAD_ERR) return base ? base : S2T_INT;
  if (++G_PARSE_DEPTH >= S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("array declarator nesting too deep");
    return base ? base : S2T_INT;
  }
  r = parse_type_suffix_inner(base);
  G_PARSE_DEPTH--;
  return r;
}

static S2Type *parse_declarator_inner(S2Type *base, char **out_name) {
  /* Pointers */
  for (;;) {
    skip_attrs();
    if (consume('*')) {
      base = ty_ptr(base);
      while (tk() == S2KW_CONST || tk() == S2KW_VOLATILE || tk() == S2KW_RESTRICT || tk() == S2KW_ATTR) {
        if (tk() == S2KW_ATTR) skip_attrs(); else adv();
      }
    } else break;
  }
  skip_attrs();
  /* Grouped declarator: `(*fn)(...)` or `(*arr)[10]` */
  if (tk() == '(') {
    /* Distinguish grouped declarator from parameter list of abstract declarator! */
    long save = G_POS;
    adv();
    if (tk() == '*' || tk() == '(' || (tk() == S2TK_IDENT && !find_typedef(pk()->sval))) {
      S2Type placeholder;
      S2Type *inner;
      S2Type *outer;
      S2Type *p;
      memset(&placeholder, 0, sizeof(placeholder));
      inner = parse_declarator(&placeholder, out_name);
      expect(')', "expected ')' in grouped declarator");
      outer = parse_type_suffix(base);
      if (inner == &placeholder) return outer;
      p = inner;
      while (p && p->base != &placeholder) p = p->base;
      if (p) {
        p->base = outer;
        if (p->kind == TY_ARRAY) {
          p->align = ty_align(outer);
          p->size = (p->arr_len >= 0) ? p->arr_len * ty_size(outer) : 0;
        }
      }
      skip_attrs();
      return inner;
    }
    G_POS = save;
  }
  if (tk() == S2TK_IDENT) {
    if (out_name) *out_name = adv()->sval;
    else adv();
  }
  base = parse_type_suffix(base);
  skip_attrs();
  return base;
}

static S2Type *parse_declarator(S2Type *base, char **out_name) {
  S2Type *r;
  if (G_HAD_ERR) return base ? base : S2T_INT;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("declarator nesting too deep");
    return base ? base : S2T_INT;
  }
  r = parse_declarator_inner(base, out_name);
  G_PARSE_DEPTH--;
  return r;
}

static S2Type *parse_type_name(void) {
  int d1, d2, d3;
  S2Type *b = parse_decl_specs(&d1, &d2, &d3);
  return parse_declarator(b, NULL);
}

/* ---- Expression Parser -> Stack-Machine IR ------------------------------- */

/* Type of the value of an lvalue. A bitfield whose values all fit `int` has the
 * value type `int`, also for an `unsigned` member (C99 6.3.1.1). */
static S2Type *value_type(S2Type *t, S2Field *bf) {
  if (!bf || bf->bit_w <= 0 || bf->bit_w > 32) return t;
  if (bf->bit_w == 32 && ty_is_unsigned(t)) return S2T_UINT;
  return S2T_INT;
}

/* V0 = value at the address V0. Returns the type of the value. */
static S2Type *emit_rval_load(S2Type *t, S2Field *bf) {
  if (bf && bf->bit_w > 0) {
    ir_emit(IR_LOAD, t->kind, 0, 0);
    ir_emit(IR_BF_LOAD, bf->bit_off, bf->bit_w, ty_is_unsigned(t) ? 0 : 1);
    return value_type(t, bf);
  }
  if (t->kind != TY_ARRAY && t->kind != TY_FUNC && !ty_is_agg(t)) ir_emit(IR_LOAD, t->kind, 0, 0);
  return t;
}

/* Store V0 at the address on top of the stack. V0 becomes the stored value. */
static void emit_store(S2Type *t, S2Field *bf) {
  if (bf && bf->bit_w > 0) ir_emit(IR_BF_STORE, bf->bit_off, bf->bit_w, t->kind);
  else ir_emit(IR_STORE, t->kind, 0, 0);
}

/* Copy the struct at the address V0 to the address on top of the stack */
static void emit_agg_copy(S2Type *to, S2Type *from) {
  if (!to->is_complete) { s2_die("copy of an incomplete struct/union"); return; }
  if (from->kind != to->kind || ty_size(from) != ty_size(to)) {
    s2_die("incompatible types in struct/union copy");
    return;
  }
  ir_emit(IR_MEMCPY, ty_size(to), 0, 0);
}

static void emit_cast_if(S2Type *from, S2Type *to) {
  from = ty_decay(from);
  to = ty_decay(to);
  if (!from || !to || to->kind == TY_VOID) return;
  if (ty_is_agg(from) || ty_is_agg(to)) {
    if (from != to) s2_die("invalid conversion of a struct/union value");
    return;
  }
  if (from->kind == to->kind) return;
  ir_emit(IR_CAST, from->kind, to->kind, 0);
}

/* Usual arithmetic conversions for a binary operator. `need_int` is 1 for the
 * operators that C99 defines only for integers. */
static S2Type *arith_type(S2Type *a, S2Type *b, int need_int) {
  S2Type *ct;
  if (!ty_is_num(a) || !ty_is_num(b)) {
    s2_die("invalid operands to a binary operator");
    return S2T_INT;
  }
  ct = ty_usual_arith(a, b);
  if (need_int && ty_is_flt(ct)) {
    s2_die("the operator needs integer operands");
    return S2T_INT;
  }
  return ct;
}

/* Bytes in one step of a pointer to `t`. The step is 1 for `void` and for functions,
 * as in GNU C. */
static long ptr_step(S2Type *t) {
  if (!t || t->kind == TY_VOID || t->kind == TY_FUNC) return 1;
  if (!t->is_complete) {
    s2_die("arithmetic on a pointer to an incomplete type");
    return 1;
  }
  return ty_size(t) > 0 ? ty_size(t) : 1;
}

static S2Type *parse_primary(int *is_lval, S2Field **out_bf) {
  *is_lval = 0;
  *out_bf = NULL;
  handle_pragmas();
  sync_err_loc();

  if (tk() == S2TK_INT)    { ir_emit(IR_IMM, (s2_i64)adv()->ival, 0, 0); return S2T_INT; }
  if (tk() == S2TK_UINT)   { ir_emit(IR_IMM, (s2_i64)adv()->ival, 0, 0); return S2T_UINT; }
  if (tk() == S2TK_LONG)   { ir_emit(IR_IMM, (s2_i64)adv()->ival, 0, 0); return S2T_LONG; }
  if (tk() == S2TK_ULONG)  { ir_emit(IR_IMM, (s2_i64)adv()->ival, 0, 0); return S2T_ULONG; }
  if (tk() == S2TK_FLOAT)  { ir_emit(IR_IMM, (s2_i64)adv()->fbits, 0, 0); return S2T_FLOAT; }
  if (tk() == S2TK_DOUBLE) { ir_emit(IR_IMM, (s2_i64)adv()->fbits, 0, 0); return S2T_DOUBLE; }
  if (tk() == S2TK_STR) {
    S2Tok *t = adv();
    long off = intern_str(t->sval, t->slen);
    ir_emit(IR_LEA_RO, off, 0, 0);
    return ty_array(S2T_CHAR, t->slen + 1);
  }
  if (tk() == S2KW_VA_START) {
    S2Type *at;
    int lv = 0;
    S2Field *bf = NULL;
    adv();
    expect('(', "expected '(' after __builtin_va_start");
    at = parse_assign();
    /* Note: va_list on SysV is array[1] -> already decayed to ptr to struct!
       On Win64/macOS va_list is char * (scalar lvalue), so we need &ap!
       Actually let's re-parse cleanly using parse_expr_lval! */
    (void)at; (void)lv; (void)bf;
    /* Wait: handled cleanly below before this branch — let's parse ap as lvalue! */
    s2_die("internal va_start error");
  }
  if (tk() == S2KW_VA_END) {
    adv();
    expect('(', "expected '(' after __builtin_va_end");
    parse_assign();
    expect(')', "expected ')' after __builtin_va_end");
    return S2T_VOID;
  }
  if (tk() == S2KW_BSWAP32) {
    S2Type *t;
    adv();
    expect('(', "expected '(' after __builtin_bswap32");
    t = parse_assign();
    expect(')', "expected ')' after __builtin_bswap32");
    emit_cast_if(t, S2T_UINT);
    ir_emit(IR_UNOP, UOP_BSWAP32, TY_UINT, 0);
    return S2T_UINT;
  }
  if (tk() == S2KW_BSWAP64) {
    S2Type *t;
    adv();
    expect('(', "expected '(' after __builtin_bswap64");
    t = parse_assign();
    expect(')', "expected ')' after __builtin_bswap64");
    emit_cast_if(t, S2T_ULONG);
    ir_emit(IR_UNOP, UOP_BSWAP64, TY_ULONG, 0);
    return S2T_ULONG;
  }
  if (tk() == S2KW_OFFSETOF) {
    S2ConstVal cv;
    ce_primary(&cv);
    ir_emit(IR_IMM, cv.v, 0, 0);
    return S2T_SIZE;
  }
  if (tk() == '(') {
    /* parse_unary_inner() already took `(type)`, so this is `(expression)` */
    int lv2 = 0;
    S2Field *bf2 = NULL;
    S2Type *t;
    adv();
    t = parse_unary(&lv2, &bf2);
    if (consume(')')) {
      *is_lval = lv2;
      *out_bf = bf2;
      return t;
    }
    t = parse_assign_from(t, lv2, bf2);
    while (consume(',')) t = parse_assign();
    expect(')', "expected ')' in parenthesized expression");
    return t;
  }
  if (tk() == S2TK_IDENT) {
    S2Tok *t = adv();
    s2_i64 ev = 0;
    S2Local *loc;
    if (find_enum_val(t->sval, &ev)) { /* false if a local variable hides the name */
      ir_emit(IR_IMM, ev, 0, 0);
      return enum_val_type(ev);
    }
    loc = find_local(t->sval);
    if (loc) {
      if (loc->is_static) {
        ir_emit(IR_LEA_GLOBAL, loc->static_gid, 0, 0);
      } else {
        ir_emit(IR_LEA_LOCAL, loc->off, 0, 0);
      }
      *is_lval = 1;
      return loc->type;
    }
    {
      long gid = find_global(t->sval);
      if (gid >= 0) {
        S2Global *g = &G_GLOBS[gid];
        if (g->is_func) {
          ir_emit(IR_LEA_FUNC, gid, 0, 0);
          *is_lval = 0;
          return g->type;
        }
        ir_emit(IR_LEA_GLOBAL, gid, 0, 0);
        *is_lval = 1;
        return g->type;
      }
      /* C89 implicit function declaration if followed by '(' */
      if (tk() == '(') {
        gid = declare_implicit_func(t->sval);
        if (G_HAD_ERR || !G_GLOBS) return S2T_INT;
        ir_emit(IR_LEA_FUNC, gid, 0, 0);
        *is_lval = 0;
        return G_GLOBS[gid].type;
      }
      s2_die2("undeclared identifier: ", t->sval);
    }
  }
  s2_die("unexpected token in expression");
  return S2T_INT;
}

static void emit_va_ap_addr(S2Type *ap_ty, int lv) {
  /* On SysV AMD64 / Linux ARM64, va_list is struct[1]; as a function param it decays to struct*.
     Load that pointer so IR_VA_* receives the struct address, not &param.
     On Win64 / macOS ARM64, va_list is char*, so leave &ap (char**) in V0! */
  if (lv && ap_ty && ap_ty->kind == TY_PTR && ap_ty->base && ap_ty->base->kind == TY_STRUCT) {
    ir_emit(IR_LOAD, TY_PTR, 0, 0);
  }
}

static S2Type *parse_va_builtin(int kind) {
  if (kind == S2KW_VA_START) {
    int lv = 0;
    S2Field *bf = NULL;
    S2Type *ap_ty;
    adv();
    expect('(', "expected '(' after __builtin_va_start");
    ap_ty = parse_expr_lval(&lv, &bf);
    emit_va_ap_addr(ap_ty, lv);
    expect(',', "expected ',' in __builtin_va_start");
    /* Skip last named parameter identifier */
    if (tk() == S2TK_IDENT) adv();
    expect(')', "expected ')' after __builtin_va_start");
    ir_emit(IR_VA_START, CUR_FN->n_gp_named, CUR_FN->n_fp_named, 0);
    return S2T_VOID;
  }
  if (kind == S2KW_VA_COPY) {
    int lv = 0;
    S2Field *bf = NULL;
    S2Type *dst_ty, *src_ty;
    adv();
    expect('(', "expected '(' after __builtin_va_copy");
    dst_ty = parse_expr_lval(&lv, &bf);
    emit_va_ap_addr(dst_ty, lv);
    ir_emit(IR_PUSH, 0, 0, 0);
    expect(',', "expected ',' in __builtin_va_copy");
    lv = 0; bf = NULL;
    src_ty = parse_expr_lval(&lv, &bf);
    emit_va_ap_addr(src_ty, lv);
    expect(')', "expected ')' after __builtin_va_copy");
    ir_emit(IR_VA_COPY, 0, 0, 0);
    return S2T_VOID;
  }
  if (kind == S2KW_VA_ARG) {
    int lv = 0;
    S2Field *bf = NULL;
    S2Type *ap_ty, *rt;
    adv();
    expect('(', "expected '(' after __builtin_va_arg");
    ap_ty = parse_expr_lval(&lv, &bf);
    emit_va_ap_addr(ap_ty, lv);
    expect(',', "expected ',' in __builtin_va_arg");
    rt = parse_type_name();
    expect(')', "expected ')' after __builtin_va_arg");
    if (ty_is_agg(rt)) { s2_die("va_arg with struct/union type is not supported"); return S2T_INT; }
    ir_emit(IR_VA_ARG, rt->kind, 0, 0);
    return rt;
  }
  return S2T_VOID;
}

/* C99 compound literal, with the cursor at the `{` after `(type)`. V0 = address
 * of the new object. Returns the type, which is an lvalue. */
static S2Type *parse_compound_literal(S2Type *t) {
  long slot;
  if (t->kind == TY_ARRAY && t->arr_len < 0) t = complete_array_type(t, 0);
  if (!t->is_complete) { s2_die("compound literal has an incomplete type"); return S2T_INT; }
  slot = alloc_local_slot(ty_size(t), ty_align(t));
  parse_local_init(t, slot);
  ir_emit(IR_LEA_LOCAL, slot, 0, 0);
  return t;
}

/* V0 = old value and top of the stack = address of an lvalue of type `t`. Add or
 * subtract one step and store. V0 = new value. `vt` is the type of the old value. */
static void emit_inc_dec(int op, S2Type *t, S2Field *bf, S2Type *vt) {
  s2_i64 step = 1;
  if (!ty_is_num(t) && t->kind != TY_PTR) { s2_die("++/-- needs a number or a pointer"); return; }
  if (t->kind == TY_FLOAT) step = (s2_i64)0x3F800000L;
  else if (t->kind == TY_DOUBLE) step = (s2_i64)S2_U64_C(0x3FF00000UL, 0UL);
  else if (t->kind == TY_PTR) step = (s2_i64)ptr_step(t->base);
  if (t->kind == TY_BOOL) vt = S2T_INT; /* the cast back to `_Bool` gives 0 or 1 */
  ir_emit(IR_PUSH, 0, 0, 0);
  ir_emit(IR_IMM, step, 0, 0);
  ir_emit(IR_BINOP, op, vt->kind, 0);
  emit_cast_if(vt, t);
  emit_store(t, bf);
}

/* Read the postfix operators after a primary expression of type `t`. If
 * `direct_gid` is not -1, `t` names that function and V0 has no address yet. */
static S2Type *parse_postfix_ops(S2Type *t, long direct_gid, int *is_lval, S2Field **out_bf) {
  for (;;) {
    if (consume('(')) {
      S2Type *ft = t;
      S2Param *pr;
      unsigned char akinds[64];
      int nargs = 0;
      int nfixed;
      int is_va;
      long sid;
      if (direct_gid < 0) {
        if (*is_lval) { emit_rval_load(t, *out_bf); *is_lval = 0; *out_bf = NULL; }
        ir_emit(IR_PUSH, 0, 0, 0); /* push function pointer BEFORE args */
        if (ft->kind == TY_PTR && ft->base && ft->base->kind == TY_FUNC) ft = ft->base;
        if (ft->kind != TY_FUNC) { s2_die("called object is not a function"); return S2T_INT; }
      }
      nfixed = (ft->nparams >= 0) ? ft->nparams : -1;
      is_va = (ft->is_vararg || ft->nparams < 0);
      pr = ft->params;
      if (!consume(')')) {
        for (;;) {
          S2Type *at = parse_assign();
          at = ty_decay(at);
          if (ty_is_agg(at)) { s2_die("passing structs/unions by value is not supported"); break; }
          if (pr) {
            emit_cast_if(at, pr->type);
            at = pr->type;
            pr = pr->next;
          } else if (is_va) {
            /* C99 default argument promotions: float -> double, sub-int -> int */
            if (at->kind == TY_FLOAT) { emit_cast_if(at, S2T_DOUBLE); at = S2T_DOUBLE; }
            else if (ty_is_int(at) && ty_size(at) < 4) { emit_cast_if(at, S2T_INT); at = S2T_INT; }
          }
          if (nargs >= 64) { s2_die("too many function arguments (max 64)"); break; }
          if (at->kind == TY_FLOAT) akinds[nargs] = ARG_FLT;
          else if (at->kind == TY_DOUBLE) akinds[nargs] = ARG_DBL;
          else akinds[nargs] = ARG_GP;
          ir_emit(IR_PUSH, 0, 0, 0);
          nargs++;
          if (!consume(',')) break;
        }
        expect(')', "expected ')' closing function call");
      }
      sid = add_call_sig(nargs, nfixed, is_va, ft->base ? ft->base->kind : TY_VOID, akinds);
      if (direct_gid >= 0) {
        ir_emit(IR_CALL, direct_gid, sid, 0);
        direct_gid = -1;
      } else {
        ir_emit(IR_CALL_IND, sid, 0, 0);
      }
      t = ft->base ? ft->base : S2T_VOID;
      *is_lval = 0;
      *out_bf = NULL;
      if (ty_is_agg(t)) {
        s2_die("calling a function that returns struct/union by value is not supported");
        return S2T_INT;
      }
      continue;
    }

    /* If we skipped emitting LEA_FUNC for direct_gid but didn't see '(', emit it now */
    if (direct_gid >= 0) {
      ir_emit(IR_LEA_FUNC, direct_gid, 0, 0);
      direct_gid = -1;
    }

    if (consume('[')) {
      S2Type *it;
      S2Type *elem;
      long esz;
      if (*is_lval && t->kind != TY_ARRAY) t = emit_rval_load(t, *out_bf);
      ir_emit(IR_PUSH, 0, 0, 0);
      it = s2_parse_expr();
      expect(']', "expected ']'");
      if (t->kind == TY_PTR || t->kind == TY_ARRAY) {
        elem = t->base;
        emit_cast_if(it, S2T_LONG);
        esz = ptr_step(elem);
        if (esz > 1) {
          ir_emit(IR_PUSH, 0, 0, 0);
          ir_emit(IR_IMM, esz, 0, 0);
          ir_emit(IR_BINOP, '*', TY_LONG, 0);
        }
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
        t = elem;
      } else if (ty_is_int(t) && (it->kind == TY_PTR || it->kind == TY_ARRAY)) {
        /* 2[arr] rare form. The stack has the index (V1) and V0 has the pointer. */
        elem = it->base;
        esz = ptr_step(elem);
        if (t->kind != TY_LONG) ir_emit(IR_CAST, t->kind, TY_LONG, 1);
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, (esz > 1) ? esz : 0);
        t = elem;
      } else {
        s2_die("subscripted value is neither array nor pointer");
        return S2T_INT;
      }
      *is_lval = 1;
      *out_bf = NULL;
      continue;
    }

    if (tk() == '.' || tk() == S2TK_ARROW) {
      int is_arr = (tk() == S2TK_ARROW);
      S2Tok *ft;
      long foff = 0;
      S2Field *f;
      adv();
      if (tk() != S2TK_IDENT) { s2_die("expected member name"); return S2T_INT; }
      ft = adv();
      if (is_arr) {
        if (*is_lval && t->kind != TY_ARRAY) emit_rval_load(t, *out_bf);
        if (t->kind != TY_PTR && t->kind != TY_ARRAY) { s2_die("'->' requires pointer to struct/union"); return S2T_INT; }
        t = t->base;
      }
      if (!ty_is_agg(t)) { s2_die("member access on non-struct/union"); return S2T_INT; }
      f = ty_find_field(t, ft->sval, &foff);
      if (!f) { s2_die2("unknown struct/union member: ", ft->sval); return S2T_INT; }
      if (foff != 0) {
        ir_emit(IR_PUSH, 0, 0, 0);
        ir_emit(IR_IMM, foff, 0, 0);
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
      }
      t = f->type;
      *is_lval = 1;
      *out_bf = (f->bit_w > 0) ? f : NULL;
      continue;
    }

    if (tk() == S2TK_INC || tk() == S2TK_DEC) {
      int op = (tk() == S2TK_INC) ? '+' : '-';
      long old_slot;
      S2Type *vt;
      adv();
      if (!*is_lval) { s2_die("postfix ++/-- requires lvalue"); return S2T_INT; }
      old_slot = alloc_local_slot(8, 8);
      ir_emit(IR_PUSH, 0, 0, 0);               /* push addr */
      vt = emit_rval_load(t, *out_bf);         /* V0 = old */
      ir_emit(IR_SAVE_LOCAL, old_slot, 0, 0);  /* save exact lossless old */
      emit_inc_dec(op, t, *out_bf, vt);        /* *addr = new */
      ir_emit(IR_LEA_LOCAL, old_slot, 0, 0);
      ir_emit(IR_LOAD, TY_LONG, 0, 0);         /* V0 = exact lossless old! */
      t = vt;
      *is_lval = 0;
      *out_bf = NULL;
      continue;
    }

    break;
  }

  if (direct_gid >= 0) {
    ir_emit(IR_LEA_FUNC, direct_gid, 0, 0);
  }
  return t;
}

static S2Type *parse_postfix(int *is_lval, S2Field **out_bf) {
  S2Type *t;
  long direct_gid = -1;

  if (tk() == S2KW_VA_START || tk() == S2KW_VA_COPY || tk() == S2KW_VA_ARG) {
    *is_lval = 0; *out_bf = NULL;
    t = parse_va_builtin(tk());
  } else if (tk() == S2TK_IDENT && pk_at(1)->kind == '(') {
    S2Local *loc = find_local(pk()->sval);
    if (!loc) {
      long gid = find_global(pk()->sval);
      if (gid < 0) gid = declare_implicit_func(pk()->sval);
      if (G_HAD_ERR || !G_GLOBS) return S2T_INT;
      if (G_GLOBS[gid].is_func) {
        direct_gid = gid;
        t = G_GLOBS[gid].type;
        adv();
        *is_lval = 0;
        *out_bf = NULL;
      } else {
        t = parse_primary(is_lval, out_bf);
      }
    } else {
      t = parse_primary(is_lval, out_bf);
    }
  } else {
    t = parse_primary(is_lval, out_bf);
  }
  return parse_postfix_ops(t, direct_gid, is_lval, out_bf);
}

static S2Type *parse_unary_inner(int *is_lval, S2Field **out_bf) {
  handle_pragmas();
  sync_err_loc();
  *is_lval = 0;
  *out_bf = NULL;

  if (consume('&')) {
    int lv = 0;
    S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (!lv && t->kind != TY_FUNC && t->kind != TY_ARRAY) { s2_die("operand of '&' must be an lvalue"); return ty_ptr(S2T_INT); }
    if (bf && bf->bit_w > 0) { s2_die("cannot take the address of a bitfield"); return ty_ptr(S2T_INT); }
    *is_lval = 0;
    return ty_ptr(t);
  }
  if (consume('*')) {
    int lv = 0;
    S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv && t->kind != TY_ARRAY) emit_rval_load(t, bf);
    if (t->kind == TY_FUNC) { *is_lval = 0; return t; }
    if (t->kind != TY_PTR && t->kind != TY_ARRAY) { s2_die("cannot dereference non-pointer"); return S2T_INT; }
    *is_lval = 1;
    return t->base;
  }
  if (tk() == '+' || tk() == '-' || tk() == '~') {
    int op = tk();
    int lv = 0; S2Field *bf = NULL;
    S2Type *t;
    adv();
    t = parse_unary(&lv, &bf);
    if (lv) t = emit_rval_load(t, bf);
    if (!ty_is_num(t) || (op == '~' && ty_is_flt(t))) {
      s2_die("invalid operand to a unary operator");
      return S2T_INT;
    }
    if (ty_is_int(t) && ty_size(t) < 4) { emit_cast_if(t, S2T_INT); t = S2T_INT; }
    if (op == '-') ir_emit(IR_UNOP, UOP_NEG, t->kind, 0);
    else if (op == '~') ir_emit(IR_UNOP, UOP_BITNOT, t->kind, 0);
    return t;
  }
  if (consume('!')) {
    int lv = 0; S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv) t = emit_rval_load(t, bf);
    t = ty_decay(t);
    ir_emit(IR_UNOP, UOP_LNOT, t->kind, 0);
    return S2T_INT;
  }
  if (tk() == S2TK_INC || tk() == S2TK_DEC) {
    int op = (tk() == S2TK_INC) ? '+' : '-';
    int lv = 0; S2Field *bf = NULL;
    S2Type *t, *vt;
    adv();
    t = parse_unary(&lv, &bf);
    if (!lv) { s2_die("prefix ++/-- requires lvalue"); return S2T_INT; }
    ir_emit(IR_PUSH, 0, 0, 0); /* push addr */
    vt = emit_rval_load(t, bf); /* V0 = old */
    emit_inc_dec(op, t, bf, vt); /* V0 = new */
    return vt;
  }
  if (consume(S2KW_SIZEOF)) {
    ir_emit(IR_IMM, parse_sizeof(), 0, 0);
    return S2T_SIZE;
  }
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *t = parse_type_name();
      S2Type *from;
      int lv = 0; S2Field *bf = NULL;
      expect(')', "expected ')' after type name");
      if (tk() == '{') {
        /* Read the type name one time only. A second read would define its struct again. */
        t = parse_compound_literal(t);
        *is_lval = 1;
        return parse_postfix_ops(t, -1, is_lval, out_bf);
      }
      from = parse_unary(&lv, &bf);
      if (lv) from = emit_rval_load(from, bf);
      emit_cast_if(from, t);
      return t;
    }
    G_POS = save;
  }
  return parse_postfix(is_lval, out_bf);
}

static S2Type *parse_unary(int *is_lval, S2Field **out_bf) {
  S2Type *r;
  if (G_HAD_ERR) { *is_lval = 0; *out_bf = NULL; return S2T_INT; }
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("expression nesting too deep");
    *is_lval = 0; *out_bf = NULL;
    return S2T_INT;
  }
  r = parse_unary_inner(is_lval, out_bf);
  G_PARSE_DEPTH--;
  return r;
}

static S2Type *parse_expr_lval(int *is_lval, S2Field **out_bf) {
  return parse_unary(is_lval, out_bf);
}

static S2Type *parse_rval_unary(void) {
  int lv = 0; S2Field *bf = NULL;
  S2Type *t = parse_unary(&lv, &bf);
  if (lv) t = emit_rval_load(t, bf);
  return ty_decay(t);
}

static S2Type *parse_mul_from(S2Type *lt) {
  for (;;) {
    int op = tk();
    if (op != '*' && op != '/' && op != '%') break;
    adv();
    ir_emit(IR_PUSH, 0, 0, 0);
    {
      S2Type *rt = parse_rval_unary();
      S2Type *ct = arith_type(lt, rt, op == '%');
      if (lt->kind != ct->kind) {
        ir_emit(IR_CAST, lt->kind, ct->kind, 1); /* c=1: cast top-of-stack LHS! */
      }
      emit_cast_if(rt, ct);
      ir_emit(IR_BINOP, op, ct->kind, 0);
      lt = ct;
    }
  }
  return lt;
}

static S2Type *parse_mul(void) {
  return parse_mul_from(parse_rval_unary());
}

static S2Type *parse_add_from(S2Type *lt) {
  lt = parse_mul_from(lt);
  for (;;) {
    int op = tk();
    if (op != '+' && op != '-') break;
    adv();
    ir_emit(IR_PUSH, 0, 0, 0);
    {
      S2Type *rt = parse_mul();
      if (op == '+' && lt->kind == TY_PTR && ty_is_int(rt)) {
        long sz = ptr_step(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
      } else if (op == '+' && ty_is_int(lt) && rt->kind == TY_PTR) {
        long sz = ptr_step(rt->base);
        if (sz > 1) {
          ir_emit(IR_CAST, lt->kind, TY_LONG, 1);
          ir_emit(IR_BINOP, '+', S2T_SIZE->kind, sz);
        } else {
          ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
        }
        lt = rt;
      } else if (op == '-' && lt->kind == TY_PTR && ty_is_int(rt)) {
        long sz = ptr_step(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, '-', S2T_SIZE->kind, 0);
      } else if (op == '-' && lt->kind == TY_PTR && rt->kind == TY_PTR) {
        long sz = ptr_step(lt->base);
        ir_emit(IR_BINOP, '-', S2T_PTRDIFF->kind, 0);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '/', S2T_PTRDIFF->kind, 0); }
        lt = S2T_PTRDIFF;
      } else {
        S2Type *ct = arith_type(lt, rt, 0);
        if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
        emit_cast_if(rt, ct);
        ir_emit(IR_BINOP, op, ct->kind, 0);
        lt = ct;
      }
    }
  }
  return lt;
}

static S2Type *parse_add(void) {
  return parse_add_from(parse_rval_unary());
}

static S2Type *parse_shift_from(S2Type *lt) {
  lt = parse_add_from(lt);
  for (;;) {
    int op = tk();
    if (op != S2TK_SHL && op != S2TK_SHR) break;
    adv();
    if (ty_is_int(lt) && ty_size(lt) < 4) { emit_cast_if(lt, S2T_INT); lt = S2T_INT; }
    ir_emit(IR_PUSH, 0, 0, 0);
    {
      S2Type *rt = parse_add();
      arith_type(lt, rt, 1); /* checks the operands. The left type is the result type. */
      emit_cast_if(rt, S2T_INT);
      ir_emit(IR_BINOP, op, lt->kind, 0);
    }
  }
  return lt;
}

static S2Type *parse_shift(void) {
  return parse_shift_from(parse_rval_unary());
}

static S2Type *parse_rel_from(S2Type *lt) {
  lt = parse_shift_from(lt);
  for (;;) {
    int op = tk();
    if (op != '<' && op != '>' && op != S2TK_LE && op != S2TK_GE) break;
    adv();
    ir_emit(IR_PUSH, 0, 0, 0);
    {
      S2Type *rt = parse_shift();
      S2Type *ct = (ty_is_ptr(lt) || ty_is_ptr(rt)) ? S2T_SIZE : arith_type(lt, rt, 0);
      if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
      emit_cast_if(rt, ct);
      ir_emit(IR_BINOP, op, ct->kind, 0);
      lt = S2T_INT;
    }
  }
  return lt;
}

static S2Type *parse_rel(void) {
  return parse_rel_from(parse_rval_unary());
}

static S2Type *parse_eq_from(S2Type *lt) {
  lt = parse_rel_from(lt);
  for (;;) {
    int op = tk();
    if (op != S2TK_EQ && op != S2TK_NE) break;
    adv();
    ir_emit(IR_PUSH, 0, 0, 0);
    {
      S2Type *rt = parse_rel();
      S2Type *ct = (ty_is_ptr(lt) || ty_is_ptr(rt)) ? S2T_SIZE : arith_type(lt, rt, 0);
      if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
      emit_cast_if(rt, ct);
      ir_emit(IR_BINOP, op, ct->kind, 0);
      lt = S2T_INT;
    }
  }
  return lt;
}

static S2Type *parse_eq(void) {
  return parse_eq_from(parse_rval_unary());
}

static S2Type *parse_band_from(S2Type *lt) {
  lt = parse_eq_from(lt);
  while (consume('&')) {
    S2Type *rt, *ct;
    ir_emit(IR_PUSH, 0, 0, 0);
    rt = parse_eq();
    ct = arith_type(lt, rt, 1);
    if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
    emit_cast_if(rt, ct);
    ir_emit(IR_BINOP, '&', ct->kind, 0);
    lt = ct;
  }
  return lt;
}

static S2Type *parse_band(void) {
  return parse_band_from(parse_rval_unary());
}

static S2Type *parse_bxor_from(S2Type *lt) {
  lt = parse_band_from(lt);
  while (consume('^')) {
    S2Type *rt, *ct;
    ir_emit(IR_PUSH, 0, 0, 0);
    rt = parse_band();
    ct = arith_type(lt, rt, 1);
    if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
    emit_cast_if(rt, ct);
    ir_emit(IR_BINOP, '^', ct->kind, 0);
    lt = ct;
  }
  return lt;
}

static S2Type *parse_bxor(void) {
  return parse_bxor_from(parse_rval_unary());
}

static S2Type *parse_bor_from(S2Type *lt) {
  lt = parse_bxor_from(lt);
  while (consume('|')) {
    S2Type *rt, *ct;
    ir_emit(IR_PUSH, 0, 0, 0);
    rt = parse_bxor();
    ct = arith_type(lt, rt, 1);
    if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
    emit_cast_if(rt, ct);
    ir_emit(IR_BINOP, '|', ct->kind, 0);
    lt = ct;
  }
  return lt;
}

static S2Type *parse_bor(void) {
  return parse_bor_from(parse_rval_unary());
}

static S2Type *parse_land_from(S2Type *lt) {
  lt = parse_bor_from(lt);
  if (tk() != S2TK_AND) return lt;
  {
    int l_false = new_lbl();
    int l_end = new_lbl();
    while (consume(S2TK_AND)) {
      ir_emit(IR_JZ, l_false, ty_is_flt(lt) ? lt->kind : 0, 0);
      lt = parse_bor();
    }
    ir_emit(IR_JZ, l_false, ty_is_flt(lt) ? lt->kind : 0, 0);
    ir_emit(IR_IMM, 1, 0, 0);
    ir_emit(IR_JMP, l_end, 0, 0);
    ir_lbl(l_false);
    ir_emit(IR_IMM, 0, 0, 0);
    ir_lbl(l_end);
    return S2T_INT;
  }
}

static S2Type *parse_land(void) {
  return parse_land_from(parse_rval_unary());
}

static S2Type *parse_lor_from(S2Type *lt) {
  lt = parse_land_from(lt);
  if (tk() != S2TK_OR) return lt;
  {
    int l_true = new_lbl();
    int l_end = new_lbl();
    while (consume(S2TK_OR)) {
      ir_emit(IR_JNZ, l_true, ty_is_flt(lt) ? lt->kind : 0, 0);
      lt = parse_land();
    }
    ir_emit(IR_JNZ, l_true, ty_is_flt(lt) ? lt->kind : 0, 0);
    ir_emit(IR_IMM, 0, 0, 0);
    ir_emit(IR_JMP, l_end, 0, 0);
    ir_lbl(l_true);
    ir_emit(IR_IMM, 1, 0, 0);
    ir_lbl(l_end);
    return S2T_INT;
  }
}

static S2Type *parse_cond(void);

static S2Type *parse_cond_from(S2Type *ct) {
  ct = parse_lor_from(ct);
  if (!consume('?')) return ct;
  {
    int l_else = new_lbl();
    int l_end = new_lbl();
    S2Type *t1, *t2, *rt;
    long nops_t1_end;
    ir_emit(IR_JZ, l_else, ty_is_flt(ct) ? ct->kind : 0, 0);
    t1 = ty_decay(s2_parse_expr());
    nops_t1_end = CUR_FN ? CUR_FN->nops : 0;
    ir_emit(IR_JMP, l_end, 0, 0);
    expect(':', "expected ':' in ternary expression");
    ir_lbl(l_else);
    t2 = ty_decay(parse_cond());
    if (t1->kind == TY_VOID || t2->kind == TY_VOID) {
      rt = S2T_VOID;
    } else if (t1->kind == TY_PTR && t2->kind == TY_PTR) {
      rt = (t1->base->kind == TY_VOID) ? t2 : t1;
    } else if (t1->kind == TY_PTR) {
      rt = t1;
    } else if (t2->kind == TY_PTR) {
      rt = t2;
    } else if (ty_is_agg(t1) && ty_is_agg(t2)) {
      if (t1 != t2) s2_die("the operands of ?: have different struct/union types");
      rt = t1;
    } else {
      rt = arith_type(t1, t2, 0);
      emit_cast_if(t2, rt);
      if (!G_HAD_ERR && t1->kind != rt->kind && CUR_FN) {
        /* The type of the result was not known at the end of the first arm. Insert
         * the cast there. ir_emit() adds no operation when it reaches a limit. */
        long k, prev_nops = CUR_FN->nops;
        ir_emit(IR_NOP, 0, 0, 0);
        if (!G_HAD_ERR && CUR_FN->nops > prev_nops && nops_t1_end < CUR_FN->nops) {
          for (k = CUR_FN->nops - 1; k > nops_t1_end; k--) {
            CUR_FN->ops[k] = CUR_FN->ops[k - 1];
          }
          CUR_FN->ops[nops_t1_end].op = IR_CAST;
          CUR_FN->ops[nops_t1_end].a = t1->kind;
          CUR_FN->ops[nops_t1_end].b = rt->kind;
          CUR_FN->ops[nops_t1_end].c = 0;
        }
      }
    }
    ir_lbl(l_end);
    return rt;
  }
}

static S2Type *parse_cond(void) {
  S2Type *r;
  if (G_HAD_ERR) return S2T_INT;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("expression nesting too deep");
    return S2T_INT;
  }
  r = parse_cond_from(parse_rval_unary());
  G_PARSE_DEPTH--;
  return r;
}

static int is_assign_op(int k) {
  return k == '=' || k == S2TK_ADDEQ || k == S2TK_SUBEQ || k == S2TK_MULEQ ||
         k == S2TK_DIVEQ || k == S2TK_MODEQ || k == S2TK_ANDEQ || k == S2TK_OREQ ||
         k == S2TK_XOREQ || k == S2TK_SHLEQ || k == S2TK_SHREQ;
}

static S2Type *parse_assign_from(S2Type *lt, int lv, S2Field *bf) {
  if (lv && is_assign_op(tk())) {
    int op = adv()->kind;
    if (lt->kind == TY_ARRAY || lt->kind == TY_FUNC) {
      s2_die("cannot assign to an array or a function");
      return S2T_INT;
    }
    if (op == '=') {
      S2Type *rt;
      ir_emit(IR_PUSH, 0, 0, 0); /* push LHS addr */
      rt = parse_assign();
      if (ty_is_agg(lt)) {
        emit_agg_copy(lt, rt);
        return lt;
      }
      emit_cast_if(rt, lt);
      emit_store(lt, bf);
      return value_type(lt, bf);
    } else {
      int bop = '+';
      S2Type *rt, *ct, *vt;
      if (op == S2TK_ADDEQ) bop = '+';
      else if (op == S2TK_SUBEQ) bop = '-';
      else if (op == S2TK_MULEQ) bop = '*';
      else if (op == S2TK_DIVEQ) bop = '/';
      else if (op == S2TK_MODEQ) bop = '%';
      else if (op == S2TK_ANDEQ) bop = '&';
      else if (op == S2TK_OREQ)  bop = '|';
      else if (op == S2TK_XOREQ) bop = '^';
      else if (op == S2TK_SHLEQ) bop = S2TK_SHL;
      else if (op == S2TK_SHREQ) bop = S2TK_SHR;

      ir_emit(IR_PUSH, 0, 0, 0);
      vt = emit_rval_load(lt, bf);
      ir_emit(IR_PUSH, 0, 0, 0);
      rt = parse_assign();
      if ((bop == '+' || bop == '-') && lt->kind == TY_PTR && ty_is_int(rt)) {
        long sz = ptr_step(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, bop, S2T_SIZE->kind, 0);
      } else if (bop == S2TK_SHL || bop == S2TK_SHR) {
        S2Type *pt = (ty_is_int(vt) && ty_size(vt) < 4) ? S2T_INT : vt;
        arith_type(vt, rt, 1); /* checks the operands */
        if (vt->kind != pt->kind) ir_emit(IR_CAST, vt->kind, pt->kind, 1);
        emit_cast_if(rt, S2T_INT);
        ir_emit(IR_BINOP, bop, pt->kind, 0);
        emit_cast_if(pt, lt);
      } else {
        ct = arith_type(vt, rt, bop != '+' && bop != '-' && bop != '*' && bop != '/');
        if (vt->kind != ct->kind) ir_emit(IR_CAST, vt->kind, ct->kind, 1);
        emit_cast_if(rt, ct);
        ir_emit(IR_BINOP, bop, ct->kind, 0);
        emit_cast_if(ct, lt);
      }
      emit_store(lt, bf);
      return value_type(lt, bf);
    }
  }

  /* Not an assignment: convert already-parsed unary LHS to rval with ZERO backtracking! */
  if (lv) lt = emit_rval_load(lt, bf);
  return parse_cond_from(ty_decay(lt));
}

static S2Type *parse_assign(void) {
  int lv = 0;
  S2Field *bf = NULL;
  S2Type *lt;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    s2_die("expression nesting too deep");
    G_PARSE_DEPTH--;
    return S2T_INT;
  }
  lt = parse_unary(&lv, &bf);
  lt = parse_assign_from(lt, lv, bf);
  G_PARSE_DEPTH--;
  return lt;
}

static S2Type *s2_parse_expr(void) {
  S2Type *t = parse_assign();
  while (consume(',')) {
    t = parse_assign();
  }
  return t;
}

/* ---- Static Data --------------------------------------------------------- */

/* Write the value `v`, or the bits of a float, to the static object at `off`. A
 * bitfield keeps the other bits of its storage unit. */
static void gdata_store(long off, S2Type *t, S2Field *bf, s2_u64 v) {
  long sz = ty_size(t);
  long i;
  if (G_HAD_ERR || !G_DATA.d || off < 0 || sz < 0 || sz > G_DATA.len || off > G_DATA.len - sz) return;
  if (t->kind == TY_BOOL) v = v ? (s2_u64)1 : (s2_u64)0;
  if (bf && bf->bit_w > 0) {
    s2_u64 mask = (bf->bit_w >= 64) ? ~(s2_u64)0 : (((s2_u64)1 << bf->bit_w) - (s2_u64)1);
    s2_u64 unit = 0;
    for (i = 0; i < sz; i++) unit |= ((s2_u64)G_DATA.d[off + i]) << (i * 8);
    v = (unit & ~(mask << bf->bit_off)) | ((v & mask) << bf->bit_off);
  }
  for (i = 0; i < sz; i++) {
    G_DATA.d[off + i] = (unsigned char)((v >> (i * 8)) & (s2_u64)255);
  }
}

/* Put a constant address in the static object at `off` */
static void gdata_store_addr(long off, S2Type *t, S2Field *bf, int tsec, long sym_id, s2_i64 addend) {
  int is_word = (t->kind == TY_PTR || ty_is_int(t)) && ty_size(t) == (long)s2_ptr_size();
  if (!is_word || (bf && bf->bit_w > 0)) {
    s2_die("a constant address needs a pointer-size static object");
    return;
  }
  if (tk() == '[' || tk() == '.') {
    s2_die("a static initializer cannot take the address of an element or a member (use `arr + N`)");
    return;
  }
  add_reloc(RSEC_DATA, off, (s2_ptr_size() == 4) ? RK_ABS32 : RK_ABS64, tsec, sym_id, addend);
}

/* IEEE double bits of a floating literal. The lexer keeps a `float` literal as the
 * 32 bits of a float, so it needs a conversion here. */
static s2_u64 float_tok_dbits(const S2Tok *t) {
  union { float f; unsigned int u; } fu;
  union { double d; s2_u64 u; } du;
  if (t->kind == S2TK_DOUBLE) return t->fbits;
  fu.u = (unsigned int)t->fbits;
  du.d = (double)fu.f;
  return du.u;
}

/* IEEE double bits of an integer constant */
static s2_u64 const_dbits(const S2ConstVal *c) {
  union { double d; s2_u64 u; } du;
  s2_u64 v = (s2_u64)c->v;
  if (c->is_u && c->v < 0) {
    /* 2^63 or more does not fit the signed type. Convert one half of the value. */
    du.d = (double)(s2_i64)((v >> 1) | (v & (s2_u64)1));
    du.d = du.d + du.d;
  } else {
    du.d = (double)c->v;
  }
  return du.u;
}

/* Convert a double, given as IEEE bits, to the bits of an object of type `t` */
static s2_u64 dbits_to_type(s2_u64 bits, S2Type *t) {
  union { double d; s2_u64 u; } du;
  if (t->kind == TY_DOUBLE) return bits;
  if (t->kind == TY_FLOAT) return s2_double_to_float_bits(bits);
  if (t->kind == TY_BOOL) return (bits & S2_U64_C(0x7FFFFFFFUL, 0xFFFFFFFFUL)) ? (s2_u64)1 : (s2_u64)0;
  /* The exponent field 1086 is 2^63. The host conversion is undefined from there on.
   * Below 2^64, the 53 bits of the mantissa are the top bits of an unsigned value. */
  if (t->kind == TY_ULONG && (bits >> 52) == (s2_u64)1086) return (bits << 11) | S2_U64_C(0x80000000UL, 0UL);
  if (!ty_is_int(t) || ((bits >> 52) & (s2_u64)2047) >= (s2_u64)1086) {
    s2_die("floating constant does not fit the type of the static object");
    return (s2_u64)0;
  }
  du.u = bits;
  return (s2_u64)(s2_i64)du.d;
}

/* Read the `+ N` and `- N` terms after a constant pointer to `pointee`. Returns the
 * byte offset. */
static s2_i64 parse_ptr_offset(S2Type *pointee) {
  s2_u64 sum = 0;
  while (tk() == '+' || tk() == '-') {
    int op = tk();
    s2_u64 step = (s2_u64)ptr_step(pointee);
    S2ConstVal n;
    adv();
    ce_binary(&n, S2_PREC_MUL);
    ce_need_int(&n);
    if (op == '+') sum = sum + (s2_u64)n.v * step;
    else sum = sum - (s2_u64)n.v * step;
  }
  return (s2_i64)sum;
}

/* Global index of the static object or function `name`, or -1. A local `static`
 * hides a global of the same name. */
static long find_static_object(const char *name) {
  S2Local *loc = find_local(name);
  if (loc) return loc->is_static ? loc->static_gid : -1;
  return find_global(name);
}

/* Read one constant initializer for the scalar `t`, or for the bitfield `bf` in
 * it. C99 permits a number, a string literal, and the address of a static object
 * or a function plus a constant. */
static void parse_static_scalar(S2Type *t, S2Field *bf, long off) {
  S2Type *cast_t = NULL; /* outermost pointer cast, which gives the step of `+ N` */
  S2ConstVal cv;
  s2_u64 bits;
  int is_neg = 0;

  /* Read pointer casts as in `(void *)0` or `(char *)arr + 4`. ce_unary() reads
   * casts to other types. */
  while (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *ct = parse_type_name();
      if (ct->kind == TY_PTR && consume(')')) {
        if (!cast_t) cast_t = ct;
        continue;
      }
    }
    G_POS = save;
    break;
  }

  if ((tk() == '-' || tk() == '+') && (pk_at(1)->kind == S2TK_FLOAT || pk_at(1)->kind == S2TK_DOUBLE)) {
    is_neg = (adv()->kind == '-');
  }
  if (tk() == S2TK_FLOAT || tk() == S2TK_DOUBLE) {
    bits = float_tok_dbits(adv());
    if (is_neg) bits ^= S2_U64_C(0x80000000UL, 0UL);
    gdata_store(off, t, bf, dbits_to_type(bits, t));
    return;
  }

  if (tk() == S2TK_STR) {
    S2Tok *s = adv();
    long ro_off = intern_str(s->sval, s->slen);
    s2_i64 addend = parse_ptr_offset(cast_t ? cast_t->base : S2T_CHAR);
    gdata_store_addr(off, t, bf, RT_RODATA, 0, (s2_i64)ro_off + addend);
    return;
  }

  if (tk() == S2TK_IDENT || (tk() == '&' && pk_at(1)->kind == S2TK_IDENT)) {
    int is_addr = (tk() == '&');
    char *nm = pk_at(is_addr ? 1 : 0)->sval;
    if (is_addr || !find_enum_val(nm, NULL)) {
      long gid = find_static_object(nm);
      S2Type *gt = (gid >= 0) ? G_GLOBS[gid].type : NULL;
      /* Without `&`, only an array or a function name is an address. The value of
       * a variable, also of a `const` one, is not a constant in C. */
      if (!gt || (!is_addr && gt->kind != TY_ARRAY && gt->kind != TY_FUNC)) {
        s2_die2("static initializer is not a constant: ", nm);
        return;
      }
      if (is_addr) adv();
      adv();
      if (!is_addr && gt->kind == TY_ARRAY) gt = gt->base;
      gdata_store_addr(off, t, bf, RT_GLOB, gid, parse_ptr_offset(cast_t ? cast_t->base : gt));
      return;
    }
  }

  if (cast_t) {
    ce_unary(&cv);
    ce_need_int(&cv);
    cv.v = (s2_i64)((s2_u64)cv.v + (s2_u64)parse_ptr_offset(cast_t->base));
  } else {
    ce_cond(&cv);
  }
  bits = ty_is_flt(t) ? dbits_to_type(const_dbits(&cv), t) : (s2_u64)cv.v;
  gdata_store(off, t, bf, bits);
}

/* ---- Initializers -------------------------------------------------------- */

/* State of one initializer. One traversal handles local objects (it emits IR),
 * static objects (it writes `G_DATA`) and the length of `T a[] = ...` (it only
 * moves the token cursor).
 *
 * C99 lets an initializer omit inner braces, as in `struct P a[2] = {1, 2}`. The
 * first expression for a nested local struct is then a complete struct or the
 * value of its first scalar. The parser reads that expression one time, keeps the
 * value in the frame at `slot`, and gives it to the part with a matching type. */
typedef struct S2Init {
  int     is_static;
  S2Type *open_t;    /* array type whose elements are counted, or NULL */
  s2_i64  open_len;  /* length of `open_t` so far */
  S2Type *val_t;     /* type of the value that waits in `slot`, or NULL */
  long    slot;      /* 8-byte frame slot, or 0 */
} S2Init;

static void parse_init(S2Init *in, S2Type *t, long off);
static void parse_init_members(S2Init *in, S2Type *t, S2Field *f, long off, int braced);

static int is_char_array(S2Type *t) {
  return t->kind == TY_ARRAY && (t->base->kind == TY_CHAR || t->base->kind == TY_UCHAR);
}

/* 1 if the first scalar of `t` is an element of a `char` array. A string literal
 * then gives the characters of that array and is not a pointer value. */
static int starts_with_char_array(S2Type *t) {
  int n;
  for (n = 0; n < S2_MAX_PARSE_DEPTH; n++) {
    if (is_char_array(t)) return 1;
    if (t->kind == TY_ARRAY) t = t->base;
    else if (ty_is_agg(t) && t->fields) t = t->fields->type;
    else return 0;
  }
  return 0;
}

/* 1 if the next value goes to the same aggregate without braces. A closing brace
 * or a designator after the comma belongs to the enclosing list. */
static int init_has_more(void) {
  int k;
  if (tk() != ',') return 0;
  k = pk_at(1)->kind;
  return k != '}' && k != '[' && k != '.' && k != S2TK_EOF;
}

/* Move the cursor to the end of one initializer expression */
static void skip_init_expr(void) {
  int depth = 0;
  while (tk() != S2TK_EOF) {
    int k = tk();
    if (depth == 0 && (k == ',' || k == '}' || k == ')' || k == ']')) return;
    if (k == '(' || k == '[' || k == '{') depth++;
    else if (k == ')' || k == ']' || k == '}') depth--;
    adv();
  }
}

/* Read a value for a nested local struct before the part that gets it is known */
static void init_read_value(S2Init *in) {
  if (in->open_t) {
    long save = G_POS;
    if (G_INIT_PROBE >= S2_MAX_INIT_PROBE) { s2_die("initializer nesting too deep"); return; }
    G_INIT_PROBE++;
    in->val_t = parse_for_type(1);
    G_INIT_PROBE--;
    G_POS = save;
    return;
  }
  in->val_t = parse_assign();
  if (!in->slot) in->slot = alloc_local_slot(8, 8);
  ir_emit(IR_SAVE_LOCAL, in->slot, 0, 0);
}

/* Give one value to `t` at `off`, or to the bitfield `bf` in it. `t` is a scalar,
 * or a local struct that gets a complete struct value. */
static void init_value(S2Init *in, S2Type *t, S2Field *bf, long off) {
  S2Type *vt = in->val_t;
  in->val_t = NULL;
  if (in->open_t) { skip_init_expr(); return; }
  if (in->is_static) { parse_static_scalar(t, bf, off); return; }
  ir_emit(IR_LEA_LOCAL, off, 0, 0);
  ir_emit(IR_PUSH, 0, 0, 0);
  if (vt) {
    ir_emit(IR_LEA_LOCAL, in->slot, 0, 0);
    ir_emit(IR_LOAD, TY_LONG, 0, 0); /* all 64 bits of the saved V0 */
  } else {
    vt = parse_assign();
  }
  if (ty_is_agg(t)) { emit_agg_copy(t, vt); return; }
  emit_cast_if(vt, t);
  emit_store(t, bf);
}

/* `char s[4] = "abc"` or `char s[4] = { "abc" }` */
static void init_string(S2Init *in, S2Type *t, long off) {
  int braced = consume('{');
  S2Tok *s = adv();
  long n = s->slen + 1;
  if (in->open_t == t) in->open_len = (s2_i64)n;
  else if (n > t->arr_len) n = t->arr_len; /* C99 drops the NUL if there is no room */
  if (in->open_t) {
    /* only counting */
  } else if (in->is_static) {
    if (!G_HAD_ERR && G_DATA.d && n > 0 && off >= 0 && n <= G_DATA.len && off <= G_DATA.len - n) {
      memcpy(G_DATA.d + off, s->sval, (size_t)n);
    }
  } else {
    long ro_off = intern_str(s->sval, s->slen);
    ir_emit(IR_LEA_LOCAL, off, 0, 0);
    ir_emit(IR_PUSH, 0, 0, 0);
    ir_emit(IR_LEA_RO, ro_off, 0, 0);
    ir_emit(IR_MEMCPY, n, 0, 0);
  }
  if (braced) { consume(','); expect('}', "expected '}' closing string initializer"); }
}

static void parse_init_array(S2Init *in, S2Type *t, long off, int braced) {
  int is_open = (in->open_t == t);
  long esz = ty_size(t->base);
  s2_i64 idx = 0;
  while (!G_HAD_ERR) {
    if (braced && consume('[')) {
      idx = parse_const_expr();
      expect(']', "expected ']' in array designator");
      expect('=', "expected '=' after array designator");
      if (idx < 0) { s2_die("negative array designator index"); return; }
    }
    if (is_open ? (idx > (s2_i64)0x3FFFFFFFL) : (idx >= (s2_i64)t->arr_len)) {
      s2_die("too many initializers for the array");
      return;
    }
    parse_init(in, t->base, is_open ? 0L : off + (long)idx * esz);
    idx++;
    if (is_open && idx > in->open_len) in->open_len = idx;
    if (braced) {
      if (!consume(',') || tk() == '}') return;
    } else {
      if (idx >= (s2_i64)t->arr_len || !init_has_more()) return;
      adv();
    }
  }
}

static void parse_init_member(S2Init *in, S2Field *f, long off) {
  if (f->bit_w > 0) init_value(in, f->type, f, off + f->off);
  else parse_init(in, f->type, off + f->off);
}

/* Initialize the member `name` of the aggregate `t` at `off`. The member can be
 * inside an anonymous struct or union. The values that follow then go to the next
 * members of that anonymous aggregate. Returns the direct member of `t`. */
static S2Field *parse_init_named(S2Init *in, S2Type *t, const char *name, long off) {
  S2Field *m, *sub;
  for (m = t->fields; m; m = m->next) {
    if (m->name) {
      if (strcmp(m->name, name) != 0) continue;
      parse_init_member(in, m, off);
      return m;
    }
    if (!ty_find_field(m->type, name, NULL)) continue;
    sub = parse_init_named(in, m->type, name, off + m->off);
    if (sub && sub->next && m->type->kind != TY_UNION && init_has_more()) {
      adv();
      parse_init_members(in, m->type, sub->next, off + m->off, 0);
    }
    return m;
  }
  s2_die2("unknown field designator: ", name);
  return NULL;
}

/* Initialize the members of `t` from the member `f` on */
static void parse_init_members(S2Init *in, S2Type *t, S2Field *f, long off, int braced) {
  while (!G_HAD_ERR) {
    if (braced && consume('.')) {
      S2Tok *ft;
      if (tk() != S2TK_IDENT) { s2_die("expected field designator"); return; }
      ft = adv();
      expect('=', "expected '=' after field designator");
      f = parse_init_named(in, t, ft->sval, off);
    } else {
      if (!f) { s2_die("too many initializers for the struct/union"); return; }
      parse_init_member(in, f, off);
    }
    f = (f && t->kind != TY_UNION) ? f->next : NULL;
    if (braced) {
      if (!consume(',') || tk() == '}') return;
    } else {
      if (!f || !init_has_more()) return;
      adv();
    }
  }
}

static void parse_init_inner(S2Init *in, S2Type *t, long off) {
  int braced;
  if (t->kind == TY_ARRAY && t->arr_len < 0 && in->open_t != t) {
    s2_die("cannot initialize incomplete array");
    return;
  }
  if (!in->val_t && is_char_array(t) &&
      (tk() == S2TK_STR || (tk() == '{' && pk_at(1)->kind == S2TK_STR))) {
    init_string(in, t, off);
    return;
  }
  braced = !in->val_t && consume('{');
  if (t->kind != TY_ARRAY && !ty_is_agg(t)) {
    init_value(in, t, NULL, off);
    if (braced) { consume(','); expect('}', "expected '}' closing scalar initializer"); }
    return;
  }
  if (braced && consume('}')) return; /* `{}` leaves zeros */
  if (t->kind == TY_ARRAY) {
    parse_init_array(in, t, off, braced);
  } else {
    if (!braced && !in->is_static) {
      if (!in->val_t && !(tk() == S2TK_STR && starts_with_char_array(t))) init_read_value(in);
      if (in->val_t == t) { init_value(in, t, NULL, off); return; }
    }
    parse_init_members(in, t, t->fields, off, braced);
  }
  if (braced) expect('}', "expected '}' closing initializer list");
}

static void parse_init(S2Init *in, S2Type *t, long off) {
  if (G_HAD_ERR) return;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("initializer nesting too deep");
    return;
  }
  parse_init_inner(in, t, off);
  G_PARSE_DEPTH--;
}

/* 1 if the cursor is at a list or a string that can initialize the array or the
 * aggregate `t`. Inner braces are optional in C99, but the outer ones are not. */
static int is_init_list(S2Type *t) {
  return tk() == '{' || (is_char_array(t) && tk() == S2TK_STR);
}

static void parse_local_init(S2Type *t, long base_off) {
  S2Init in;
  memset(&in, 0, sizeof(in));
  if (ty_is_agg(t) && tk() != '{') {
    init_value(&in, t, NULL, base_off); /* `struct S b = a;` */
    return;
  }
  if (t->kind == TY_ARRAY || ty_is_agg(t)) {
    if (!is_init_list(t)) { s2_die("array initializer must be a brace-enclosed list or a string literal"); return; }
    ir_emit(IR_LEA_LOCAL, base_off, 0, 0);
    ir_emit(IR_ZERO, ty_size(t), 0, 0);
  }
  parse_init(&in, t, base_off);
}

static void parse_global_init(S2Type *t, long base_off) {
  S2Init in;
  if ((t->kind == TY_ARRAY || ty_is_agg(t)) && !is_init_list(t)) {
    s2_die("static initializer must be a brace-enclosed list or a string literal");
    return;
  }
  memset(&in, 0, sizeof(in));
  in.is_static = 1;
  parse_init(&in, t, base_off);
}

/* Give `T a[]` the length of its initializer. The cursor is at the initializer and
 * stays there. The result is a new type, because `typedef int A[];` shares the
 * incomplete type between all objects that use it. */
static S2Type *complete_array_type(S2Type *t, int is_static) {
  S2Init in;
  long save = G_POS;
  if (G_HAD_ERR) return t;
  if (!is_init_list(t)) { s2_die("array initializer must be a brace-enclosed list or a string literal"); return t; }
  memset(&in, 0, sizeof(in));
  in.is_static = is_static;
  in.open_t = t;
  parse_init(&in, t, 0);
  if (G_HAD_ERR) return t;
  G_POS = save;
  return ty_array(t->base, (long)in.open_len);
}

/* ---- Statements, Control Flow, Local Declarations ------------------------ */

static S2Ctrl *ctrl_push(int is_switch) {
  S2Ctrl *cf;
  if (G_NCTRL >= 64) {
    s2_die("control flow nesting too deep");
    memset(&G_CTRL_DUMMY, 0, sizeof(S2Ctrl));
    G_CTRL_DUMMY.def_lbl = -1;
    return &G_CTRL_DUMMY;
  }
  cf = &G_CTRL[G_NCTRL++];
  memset(cf, 0, sizeof(S2Ctrl));
  cf->is_switch = is_switch;
  cf->break_lbl = new_lbl();
  cf->cont_lbl = is_switch ? -1 : new_lbl();
  cf->def_lbl = -1;
  return cf;
}

static void ctrl_pop(S2Ctrl *cf) {
  if (cf != &G_CTRL_DUMMY && G_NCTRL > 0) G_NCTRL--;
}

static void parse_local_decl(void) {
  int is_td = 0, is_st = 0, is_ex = 0;
  S2Type *btype = parse_decl_specs(&is_td, &is_st, &is_ex);
  if (consume(';')) return;
  for (;;) {
    char *nm = NULL;
    S2Type *dt = parse_declarator(btype, &nm);
    if (is_td) {
      if (nm) add_typedef(nm, dt);
    } else if (dt->kind == TY_FUNC) {
      if (nm) declare_func(nm, dt, 0, 1);
    } else if (is_ex) {
      if (nm) add_global(nm, dt, 0, 1);
    } else if (is_st) {
      /* Local static variable -> unique global in .data or .bss */
      char sname[128];
      long gid;
      int has_init = consume('=');
      if (has_init && dt->kind == TY_ARRAY && dt->arr_len < 0) dt = complete_array_type(dt, 1);
      if (!dt->is_complete) { s2_die2("static variable has an incomplete type: ", nm ? nm : ""); return; }
      snprintf(sname, sizeof(sname), "__s2_st_%ld_%s", G_STATIC_SEQ++, nm ? nm : "anon");
      gid = add_global(sname, dt, 1, 0);
      if (G_HAD_ERR || !G_GLOBS) return;
      if (nm) {
        /* The name is visible in its own initializer, as in `static struct N n = { &n };` */
        S2Local *loc = add_local(nm, dt, 0);
        loc->is_static = 1;
        loc->static_gid = gid;
      }
      G_GLOBS[gid].size = ty_size(dt);
      G_GLOBS[gid].is_defined = 2;
      G_GLOBS[gid].is_bss = !has_init;
      if (has_init) {
        buf_align(&G_DATA, ty_align(dt));
        G_GLOBS[gid].off = G_DATA.len;
        buf_zero(&G_DATA, ty_size(dt));
        parse_global_init(dt, G_GLOBS[gid].off);
      } else {
        G_GLOBS[gid].off = alloc_bss(ty_size(dt), ty_align(dt));
      }
    } else {
      /* Normal stack local variable */
      long slot;
      int has_init = consume('=');
      if (dt->kind == TY_ARRAY && dt->arr_len < 0) {
        if (!has_init) { s2_die("incomplete local array without initializer"); return; }
        dt = complete_array_type(dt, 0);
      }
      if (!dt->is_complete) { s2_die2("local variable has an incomplete type: ", nm ? nm : ""); return; }
      slot = alloc_local_slot(ty_size(dt), ty_align(dt));
      if (nm) add_local(nm, dt, slot);
      if (has_init) parse_local_init(dt, slot);
    }
    if (!consume(',')) break;
  }
  expect(';', "expected ';' after local declaration");
}

/* `case V:`, with the cursor after `case`. The label goes to the innermost switch. */
static void parse_case_label(void) {
  s2_i64 v = parse_const_expr();
  S2Ctrl *cf;
  int i = G_NCTRL - 1;
  int cl;
  expect(':', "expected ':' after case value");
  while (i >= 0 && !G_CTRL[i].is_switch) i--;
  if (i < 0) { s2_die("case outside switch"); return; }
  cf = &G_CTRL[i];
  cl = new_lbl();
  if (cf->ncases >= cf->ccases) {
    long nc = cf->ccases ? cf->ccases * 2 : 32;
    s2_i64 *nv = (s2_i64 *)s2_realloc(cf->case_vals, nc * (long)sizeof(s2_i64));
    int *nl;
    if (!nv) return;
    cf->case_vals = nv; /* the old block is gone, also if the next call fails */
    nl = (int *)s2_realloc(cf->case_lbls, nc * (long)sizeof(int));
    if (!nl) return;
    cf->case_lbls = nl;
    cf->ccases = nc;
  }
  cf->case_vals[cf->ncases] = v;
  cf->case_lbls[cf->ncases] = cl;
  cf->ncases++;
  ir_lbl(cl);
}

/* `default:`, with the cursor after `default` */
static void parse_default_label(void) {
  int i = G_NCTRL - 1;
  expect(':', "expected ':' after default");
  while (i >= 0 && !G_CTRL[i].is_switch) i--;
  if (i < 0) { s2_die("default outside switch"); return; }
  G_CTRL[i].def_lbl = new_lbl();
  ir_lbl(G_CTRL[i].def_lbl);
}

/* `ident:` */
static void parse_goto_label(void) {
  char *nm = adv()->sval;
  int gi;
  adv(); /* consume ':' */
  gi = find_or_add_goto_lbl(nm);
  if (G_HAD_ERR) return;
  G_GLBLS[gi].defined = 1;
  ir_lbl(G_GLBLS[gi].lbl);
}

static void parse_stmt_inner(void) {
  /* All labels of one statement. A loop reads them, because a long list of `case`
   * labels is not nesting and must not use the depth limit. */
  for (;;) {
    handle_pragmas();
    sync_err_loc();
    if (tk() == S2TK_IDENT && pk_at(1)->kind == ':') parse_goto_label();
    else if (consume(S2KW_CASE)) parse_case_label();
    else if (consume(S2KW_DEFAULT)) parse_default_label();
    else break;
  }

  if (tk() == '{') { parse_compound(1); return; }
  if (consume(';')) return;

  if (consume(S2KW_IF)) {
    /* A loop reads an `else if` chain, so its length does not use the depth limit */
    int l_end = -1;
    for (;;) {
      int l_else = new_lbl();
      S2Type *ct;
      expect('(', "expected '(' after if");
      ct = ty_decay(s2_parse_expr());
      expect(')', "expected ')' after if condition");
      ir_emit(IR_JZ, l_else, ty_is_flt(ct) ? ct->kind : 0, 0);
      parse_stmt();
      if (!consume(S2KW_ELSE)) { ir_lbl(l_else); break; }
      if (l_end < 0) l_end = new_lbl();
      ir_emit(IR_JMP, l_end, 0, 0);
      ir_lbl(l_else);
      if (!consume(S2KW_IF)) { parse_stmt(); break; }
    }
    if (l_end >= 0) ir_lbl(l_end);
    return;
  }

  if (consume(S2KW_WHILE)) {
    S2Ctrl *cf = ctrl_push(0);
    S2Type *ct;
    ir_lbl(cf->cont_lbl);
    expect('(', "expected '(' after while");
    ct = ty_decay(s2_parse_expr());
    expect(')', "expected ')' after while condition");
    ir_emit(IR_JZ, cf->break_lbl, ty_is_flt(ct) ? ct->kind : 0, 0);
    parse_stmt();
    ir_emit(IR_JMP, cf->cont_lbl, 0, 0);
    ir_lbl(cf->break_lbl);
    ctrl_pop(cf);
    return;
  }

  if (consume(S2KW_DO)) {
    S2Ctrl *cf = ctrl_push(0);
    int l_top = new_lbl();
    S2Type *ct;
    ir_lbl(l_top);
    parse_stmt();
    expect(S2KW_WHILE, "expected 'while' after do body");
    ir_lbl(cf->cont_lbl);
    expect('(', "expected '(' after do-while");
    ct = ty_decay(s2_parse_expr());
    expect(')', "expected ')' after do-while condition");
    expect(';', "expected ';' after do-while");
    ir_emit(IR_JNZ, l_top, ty_is_flt(ct) ? ct->kind : 0, 0);
    ir_lbl(cf->break_lbl);
    ctrl_pop(cf);
    return;
  }

  if (consume(S2KW_FOR)) {
    S2Ctrl *cf;
    int l_cond = new_lbl();
    int l_body = new_lbl();
    scope_push();
    expect('(', "expected '(' after for");
    if (!consume(';')) {
      if (is_type_start()) {
        parse_local_decl(); /* consumes ';' */
      } else {
        s2_parse_expr();
        expect(';', "expected ';' in for init");
      }
    }
    cf = ctrl_push(0);
    ir_lbl(l_cond);
    if (tk() != ';') {
      S2Type *ct = ty_decay(s2_parse_expr());
      ir_emit(IR_JZ, cf->break_lbl, ty_is_flt(ct) ? ct->kind : 0, 0);
    }
    expect(';', "expected ';' after for condition");
    ir_emit(IR_JMP, l_body, 0, 0);
    ir_lbl(cf->cont_lbl);
    if (tk() != ')') s2_parse_expr();
    expect(')', "expected ')' closing for header");
    ir_emit(IR_JMP, l_cond, 0, 0);
    ir_lbl(l_body);
    parse_stmt();
    ir_emit(IR_JMP, cf->cont_lbl, 0, 0);
    ir_lbl(cf->break_lbl);
    ctrl_pop(cf);
    scope_pop();
    return;
  }

  if (consume(S2KW_SWITCH)) {
    S2Ctrl *cf = ctrl_push(1);
    int l_disp = new_lbl();
    S2Type *st;
    long i;
    cf->sw_slot = alloc_local_slot(8, 8);
    expect('(', "expected '(' after switch");
    ir_emit(IR_LEA_LOCAL, cf->sw_slot, 0, 0);
    ir_emit(IR_PUSH, 0, 0, 0);
    st = ty_decay(s2_parse_expr());
    expect(')', "expected ')' after switch expression");
    if (!ty_is_int(st)) s2_die("switch needs an integer expression");
    emit_cast_if(st, S2T_LONG);
    ir_emit(IR_STORE, TY_LONG, 0, 0);
    ir_emit(IR_JMP, l_disp, 0, 0);
    parse_stmt();
    ir_emit(IR_JMP, cf->break_lbl, 0, 0);
    ir_lbl(l_disp);
    for (i = 0; i < cf->ncases; i++) {
      s2_i64 cv = cf->case_vals[i];
      /* A label converts to the promoted type of the selector (C99 6.8.4.2), so
       * `case -1:` matches 0xFFFFFFFF for an `unsigned` selector */
      if (st->kind == TY_UINT) cv = (s2_i64)((s2_u64)cv & (s2_u64)0xFFFFFFFFUL);
      else if (ty_size(st) <= 4) cv = (s2_i64)(int)(unsigned int)((s2_u64)cv & (s2_u64)0xFFFFFFFFUL);
      ir_emit(IR_LEA_LOCAL, cf->sw_slot, 0, 0);
      ir_emit(IR_LOAD, TY_LONG, 0, 0);
      ir_emit(IR_PUSH, 0, 0, 0);
      ir_emit(IR_IMM, cv, 0, 0);
      ir_emit(IR_BINOP, S2TK_EQ, TY_LONG, 0);
      ir_emit(IR_JNZ, cf->case_lbls[i], 0, 0);
    }
    if (cf->def_lbl >= 0) ir_emit(IR_JMP, cf->def_lbl, 0, 0);
    ir_lbl(cf->break_lbl);
    ctrl_pop(cf);
    return;
  }

  if (consume(S2KW_BREAK)) {
    if (G_NCTRL <= 0) { s2_die("break outside loop/switch"); return; }
    expect(';', "expected ';' after break");
    ir_emit(IR_JMP, G_CTRL[G_NCTRL - 1].break_lbl, 0, 0);
    return;
  }

  if (consume(S2KW_CONTINUE)) {
    int i = G_NCTRL - 1;
    while (i >= 0 && G_CTRL[i].is_switch) i--;
    if (i < 0) { s2_die("continue outside loop"); return; }
    expect(';', "expected ';' after continue");
    ir_emit(IR_JMP, G_CTRL[i].cont_lbl, 0, 0);
    return;
  }

  if (consume(S2KW_GOTO)) {
    S2Tok *t;
    int gi;
    if (tk() != S2TK_IDENT) { s2_die("expected label after goto"); return; }
    t = adv();
    expect(';', "expected ';' after goto");
    gi = find_or_add_goto_lbl(t->sval);
    if (G_HAD_ERR) return;
    ir_emit(IR_JMP, G_GLBLS[gi].lbl, 0, 0);
    return;
  }

  if (consume(S2KW_RETURN)) {
    S2Type *rt = CUR_FN->type->base;
    if (!consume(';')) {
      S2Type *et = s2_parse_expr();
      expect(';', "expected ';' after return expression");
      if (rt->kind != TY_VOID) emit_cast_if(et, rt);
    }
    ir_emit(IR_RET, rt->kind, 0, 0);
    return;
  }

  if (consume(S2KW_ASM)) {
    s2_die("inline assembly is not supported in Stage-2");
    return;
  }

  s2_parse_expr();
  expect(';', "expected ';' after expression");
}

static void parse_stmt(void) {
  if (G_HAD_ERR) return;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("statement nesting too deep");
    return;
  }
  parse_stmt_inner();
  G_PARSE_DEPTH--;
}

static void parse_compound(int push_scope) {
  expect('{', "expected '{'");
  if (push_scope) scope_push();
  while (tk() != '}' && tk() != S2TK_EOF && !G_HAD_ERR) {
    handle_pragmas();
    if (tk() == '}') break;
    /* Note: check `ident:` label before is_type_start in case a typedef name is used as label */
    if (is_type_start() && !(tk() == S2TK_IDENT && pk_at(1)->kind == ':')) {
      parse_local_decl();
    } else {
      parse_stmt();
    }
  }
  expect('}', "expected '}'");
  if (push_scope) scope_pop();
}

/* ---- Top-Level Declarations & Function Definitions ----------------------- */

/* 1 if the global `gid` can hold an object. A prototype of the same name comes
 * from invalid C, and a later call would jump to the bytes of the variable. */
static int check_global_var(long gid, const char *nm) {
  if (G_HAD_ERR || !G_GLOBS) return 0;
  if (!G_WEAK_DEFS && G_GLOBS[gid].is_func) {
    s2_die2("variable name is already a function: ", nm);
    return 0;
  }
  return 1;
}

void parse_translation_unit(void) {
  handle_pragmas();
  while (tk() != S2TK_EOF && !G_HAD_ERR) {
    int is_td = 0, is_st = 0, is_ex = 0;
    S2Type *btype;
    if (consume(';')) { handle_pragmas(); continue; }
    btype = parse_decl_specs(&is_td, &is_st, &is_ex);
    if (consume(';')) { handle_pragmas(); continue; }

    for (;;) {
      char *nm = NULL;
      S2Type *dt = parse_declarator(btype, &nm);

      if (is_td) {
        if (nm) add_typedef(nm, dt);
        if (!consume(',')) { expect(';', "expected ';' after typedef"); break; }
        continue;
      }

      /* Function definition */
      if (dt->kind == TY_FUNC && tk() == '{') {
        long gid;
        int skip_weak;
        S2Func *fn;
        S2Param *pr;
        int np = 0, i = 0;
        int ngp = 0, nfp = 0;
        if (!nm) { s2_die("expected function name"); break; }
        if (ty_is_agg(dt->base)) { s2_die("returning structs/unions by value is not supported"); break; }
        gid = declare_func(nm, dt, is_st, 0);
        if (G_HAD_ERR || !G_GLOBS) break;
        if (!G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 2) {
          s2_die2("duplicate function definition: ", nm);
          break;
        }
        if (!G_WEAK_DEFS && !G_GLOBS[gid].is_func) {
          s2_die2("function name is already a variable: ", nm);
          break;
        }
        /* The program owns a name that it declares as a variable (`int qsort;`) or
         * defines. The runtime function then stays out of the symbol table. */
        skip_weak = (G_WEAK_DEFS && (G_GLOBS[gid].is_defined >= 1 || !G_GLOBS[gid].is_func));
        if (G_NFUNCS >= G_CFUNCS) {
          long nc = G_CFUNCS ? G_CFUNCS * 2 : 128;
          S2Func *npf = (S2Func *)s2_realloc(G_FUNCS, nc * (long)sizeof(S2Func));
          if (!npf) break;
          G_FUNCS = npf;
          G_CFUNCS = nc;
        }
        if (!skip_weak) {
          G_GLOBS[gid].is_func = 1;
          G_GLOBS[gid].is_defined = 2;
          G_GLOBS[gid].fn_idx = (int)G_NFUNCS;
        }
        fn = &G_FUNCS[G_NFUNCS++];
        memset(fn, 0, sizeof(S2Func));
        fn->gid = gid;
        fn->name = s2_strdup(nm);
        fn->type = dt;
        fn->is_vararg = dt->is_vararg;
        fn->is_rt = G_WEAK_DEFS ? 1 : 0;

        CUR_FN = fn;
        CUR_FRAME = 0;
        G_NCTRL = 0;
        G_NGLBLS = 0;
        reset_locals();
        scope_push();

        for (pr = dt->params; pr; pr = pr->next) {
          if (ty_is_agg(pr->type)) s2_die("passing structs/unions by value is not supported");
          np++;
        }
        fn->nparams = np;
        if (np > 0) {
          fn->param_offs = (long *)s2_alloc(np * (long)sizeof(long));
          fn->param_kinds = (int *)s2_alloc(np * (long)sizeof(int));
        }
        if (G_HAD_ERR || (np > 0 && (!fn->param_offs || !fn->param_kinds))) {
          fn->nparams = 0;
          CUR_FN = NULL;
          break;
        }
        for (pr = dt->params; pr; pr = pr->next) {
          long slot = alloc_local_slot(8, 8);
          fn->param_offs[i] = slot;
          fn->param_kinds[i] = pr->type->kind;
          if (pr->name) add_local(pr->name, pr->type, slot);
          if (ty_is_flt(pr->type)) nfp++; else ngp++;
          i++;
        }
        fn->n_gp_named = ngp;
        fn->n_fp_named = nfp;

        parse_compound(0);

        if (!G_HAD_ERR) {
          int gi;
          for (gi = 0; gi < G_NGLBLS; gi++) {
            if (!G_GLBLS[gi].defined) {
              s2_die2("undefined goto label: ", G_GLBLS[gi].name);
              break;
            }
          }
        }

        /* Implicit return at function end (main returns 0 per C99) */
        if (strcmp(nm, "main") == 0) {
          ir_emit(IR_IMM, 0, 0, 0);
          ir_emit(IR_RET, TY_INT, 0, 0);
        } else {
          ir_emit(IR_RET, TY_VOID, 0, 0);
        }

        /* Align frame to 16 bytes */
        if (CUR_FRAME % 16 != 0) CUR_FRAME += (16 - (CUR_FRAME % 16));
        fn->frame_sz = CUR_FRAME;

        scope_pop();
        reset_locals();
        CUR_FN = NULL;
        break;
      }

      /* Global variable or function prototype */
      if (nm && !G_HAD_ERR) {
        if (dt->kind == TY_FUNC) {
          declare_func(nm, dt, is_st, 1);
        } else if (consume('=')) {
          long gid;
          int skip_weak;
          long target_off;
          long save_rels;
          if (dt->kind == TY_ARRAY && dt->arr_len < 0) dt = complete_array_type(dt, 1);
          if (!dt->is_complete) { s2_die2("variable has an incomplete type: ", nm); break; }
          gid = add_global(nm, dt, is_st, 0);
          if (!check_global_var(gid, nm)) break;
          if (!G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 2) {
            s2_die2("duplicate variable definition: ", nm);
            break;
          }
          skip_weak = (G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 1);
          buf_align(&G_DATA, ty_align(dt));
          target_off = G_DATA.len;
          save_rels = G_NRELS;
          buf_zero(&G_DATA, ty_size(dt));
          if (!skip_weak) {
            G_GLOBS[gid].off = target_off;
            G_GLOBS[gid].size = ty_size(dt);
            G_GLOBS[gid].is_defined = 2;
            G_GLOBS[gid].is_bss = 0;
          }
          parse_global_init(dt, target_off);
          if (skip_weak) {
            /* The next object reuses these bytes, so their relocations must go too */
            G_DATA.len = target_off;
            G_NRELS = save_rels;
          }
        } else {
          /* A tentative `T a[];` has one element until a later declaration gives
           * the length (C99 6.9.2). The larger size then gets a new place. */
          int is_open = (dt->kind == TY_ARRAY && dt->arr_len < 0);
          long sz = is_open ? ty_size(dt->base) : ty_size(dt);
          long gid;
          if (!is_ex && !is_open && !dt->is_complete) {
            s2_die2("variable has an incomplete type: ", nm);
            break;
          }
          gid = add_global(nm, dt, is_st, is_ex);
          if (!check_global_var(gid, nm)) break;
          if (!is_ex && (G_GLOBS[gid].is_defined == 0 ||
                         (G_GLOBS[gid].is_defined == 1 && !G_WEAK_DEFS && G_GLOBS[gid].size < sz))) {
            G_GLOBS[gid].off = alloc_bss(sz, ty_align(dt));
            G_GLOBS[gid].size = sz;
            G_GLOBS[gid].is_defined = 1;
            G_GLOBS[gid].is_bss = 1;
          }
        }
      }

      if (G_HAD_ERR || !consume(',')) { if (!G_HAD_ERR) expect(';', "expected ';' after top-level declaration"); break; }
    }
    handle_pragmas();
  }
}
