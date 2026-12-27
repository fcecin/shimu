/* ============================================================================
 * base/cc/stage2/s2_parse.c — Target-Independent C99 Parser -> Stack IR
 *
 * Parses full C99 (mixed declarations, for-init declarations, compound
 * literals, designated field & index initializers, structs/unions/bitfields/
 * #pragma pack, enums, switch, do/while, goto/labels, local static vars,
 * function pointers, variadics, float/double) and emits 28-opcode Stack IR.
 * ============================================================================ */

#include "s2.h"

/* ---- Current Function & Control-Flow State ------------------------------- */

static S2Func *CUR_FN = NULL;
static long    CUR_FRAME = 0;
static long    G_STATIC_SEQ = 0;
static int     G_PARSE_DEPTH = 0;
#define S2_MAX_PARSE_DEPTH 160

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

static void skip_attrs(void) {
  handle_pragmas();
  while (tk() == S2KW_ATTR || tk() == S2KW_EXTENSION) {
    if (tk() == S2KW_EXTENSION) { adv(); continue; }
    adv();
    if (tk() == '(') {
      int d = 1; adv();
      while (d > 0 && tk() != S2TK_EOF) {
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
static long    count_array_init_len(S2Type *elem_ty);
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

static s2_i64 ce_cond(void);

static s2_i64 ce_primary(void) {
  s2_i64 v;
  handle_pragmas();
  sync_err_loc();
  if (consume('(')) {
    v = ce_cond();
    expect(')', "expected ')' in constant expression");
    return v;
  }
  if (tk() == S2TK_INT || tk() == S2TK_UINT || tk() == S2TK_LONG || tk() == S2TK_ULONG) {
    v = (s2_i64)adv()->ival;
    return v;
  }
  if (tk() == S2KW_SIZEOF) {
    adv();
    if (tk() == '(') {
      long save = G_POS;
      adv();
      if (is_type_start()) {
        S2Type *t = parse_type_name();
        expect(')', "expected ')' after sizeof(type)");
        return (s2_i64)ty_size(t);
      }
      G_POS = save;
    }
    /* sizeof(expr) inside constant expression */
    {
      long save_ops = CUR_FN ? CUR_FN->nops : 0;
      long save_ro = G_RODATA.len;
      S2Func *save_fn = CUR_FN;
      S2Func dummy;
      S2Type *t;
      int lv = 0;
      S2Field *bf = NULL;
      if (!CUR_FN) { memset(&dummy, 0, sizeof(dummy)); CUR_FN = &dummy; }
      t = parse_expr_lval(&lv, &bf);
      CUR_FN = save_fn;
      if (CUR_FN) CUR_FN->nops = save_ops;
      G_RODATA.len = save_ro;
      return (s2_i64)ty_size(t);
    }
  }
  if (tk() == S2KW_OFFSETOF) {
    S2Type *st;
    s2_i64 off = 0;
    adv();
    expect('(', "expected '(' after offsetof");
    st = parse_type_name();
    expect(',', "expected ',' in offsetof");
    for (;;) {
      S2Tok *ft;
      long foff = 0;
      S2Field *f;
      if (tk() != S2TK_IDENT) { s2_die("expected field name in offsetof"); return 0; }
      ft = adv();
      f = ty_find_field(st, ft->sval, &foff);
      if (!f) { s2_die2("offsetof: unknown field ", ft->sval); return 0; }
      off += (s2_i64)foff;
      st = f->type;
      while (consume('[')) {
        s2_i64 idx = parse_const_expr();
        expect(']', "expected ']' in offsetof");
        if (st->kind == TY_ARRAY) { off += idx * (s2_i64)ty_size(st->base); st = st->base; }
      }
      if (!consume('.')) break;
    }
    expect(')', "expected ')' in offsetof");
    return off;
  }
  if (tk() == S2TK_IDENT) {
    S2Tok *t = adv();
    if (find_enum_val(t->sval, &v)) return v;
    s2_die2("non-constant identifier in constant expression: ", t->sval);
  }
  s2_die("expected constant expression");
  return 0;
}

static s2_i64 ce_unary(void);

static s2_i64 ce_unary_inner(void) {
  handle_pragmas();
  if (consume('+')) return ce_unary();
  if (consume('-')) return -ce_unary();
  if (consume('~')) return ~ce_unary();
  if (consume('!')) return !ce_unary();
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *t = parse_type_name();
      if (consume(')')) {
        s2_i64 v = ce_unary();
        if (t->kind == TY_BOOL) return v ? 1 : 0;
        if (t->kind == TY_CHAR) return (signed char)v;
        if (t->kind == TY_UCHAR) return (unsigned char)v;
        if (t->kind == TY_SHORT) return (short)v;
        if (t->kind == TY_USHORT) return (unsigned short)v;
        if (t->kind == TY_INT) return (int)v;
        if (t->kind == TY_UINT) return (s2_i64)(unsigned int)v;
        if (t->kind == TY_PTR && s2_ptr_size() == 4) return (s2_i64)(unsigned int)v;
        return v;
      }
    }
    G_POS = save;
  }
  return ce_primary();
}

static s2_i64 ce_unary(void) {
  s2_i64 r;
  if (G_HAD_ERR) return 0;
  if (++G_PARSE_DEPTH > S2_MAX_PARSE_DEPTH) {
    G_PARSE_DEPTH--;
    s2_die("constant expression nesting too deep");
    return 0;
  }
  r = ce_unary_inner();
  G_PARSE_DEPTH--;
  return r;
}

static s2_i64 ce_mul(void) {
  s2_i64 l = ce_unary();
  for (;;) {
    if (consume('*')) l = l * ce_unary();
    else if (consume('/')) {
      s2_i64 r = ce_unary();
      if (!r) { s2_die("const div by zero"); return 0; }
      l = (r == -1) ? (s2_i64)((s2_u64)0 - (s2_u64)l) : (l / r);
    } else if (consume('%')) {
      s2_i64 r = ce_unary();
      if (!r) { s2_die("const mod by zero"); return 0; }
      l = (r == -1) ? 0 : (l % r);
    } else break;
  }
  return l;
}

static s2_i64 ce_add(void) {
  s2_i64 l = ce_mul();
  for (;;) {
    if (consume('+')) l = l + ce_mul();
    else if (consume('-')) l = l - ce_mul();
    else break;
  }
  return l;
}

static s2_i64 ce_shift(void) {
  s2_i64 l = ce_add();
  for (;;) {
    if (consume(S2TK_SHL)) l = (s2_i64)((s2_u64)l << (int)ce_add());
    else if (consume(S2TK_SHR)) l = l >> (int)ce_add();
    else break;
  }
  return l;
}

static s2_i64 ce_rel(void) {
  s2_i64 l = ce_shift();
  for (;;) {
    if (consume('<')) l = (l < ce_shift());
    else if (consume('>')) l = (l > ce_shift());
    else if (consume(S2TK_LE)) l = (l <= ce_shift());
    else if (consume(S2TK_GE)) l = (l >= ce_shift());
    else break;
  }
  return l;
}

static s2_i64 ce_eq(void) {
  s2_i64 l = ce_rel();
  for (;;) {
    if (consume(S2TK_EQ)) l = (l == ce_rel());
    else if (consume(S2TK_NE)) l = (l != ce_rel());
    else break;
  }
  return l;
}

static s2_i64 ce_band(void) { s2_i64 l = ce_eq(); while (consume('&')) l = l & ce_eq(); return l; }
static s2_i64 ce_bxor(void) { s2_i64 l = ce_band(); while (consume('^')) l = l ^ ce_band(); return l; }
static s2_i64 ce_bor(void)  { s2_i64 l = ce_bxor(); while (consume('|')) l = l | ce_bxor(); return l; }
static s2_i64 ce_land(void) { s2_i64 l = ce_bor(); while (consume(S2TK_AND)) { s2_i64 r = ce_bor(); l = (l && r); } return l; }
static s2_i64 ce_lor(void)  { s2_i64 l = ce_land(); while (consume(S2TK_OR)) { s2_i64 r = ce_land(); l = (l || r); } return l; }

static s2_i64 ce_cond(void) {
  s2_i64 c = ce_lor();
  if (consume('?')) {
    s2_i64 t = ce_cond();
    expect(':', "expected ':' in constant ternary");
    { s2_i64 f = ce_cond(); return c ? t : f; }
  }
  return c;
}

static s2_i64 parse_const_expr(void) { return ce_cond(); }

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
  /* Definition with body */
  if (tag) {
    st = find_tag_cur(tag);
    if (!st) {
      st = ty_new(is_union ? TY_UNION : TY_STRUCT);
      st->tag = tag;
      add_tag(tag, st);
    }
  } else {
    st = ty_new(is_union ? TY_UNION : TY_STRUCT);
  }
  adv(); /* consume '{' */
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
          bw = (int)parse_const_expr();
          if (bw < 0 || bw > 64) { s2_die("invalid bitfield width"); bw = 1; }
        }
        skip_attrs();
        if (!ftype || (!ftype->is_complete && !(ftype->kind == TY_ARRAY && ftype->arr_len < 0))) {
          s2_die("incomplete member type in struct/union");
          ftype = S2T_INT;
        }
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
        if (bw != 0) {
          if (!head) head = tail = f; else { tail->next = f; tail = f; }
        }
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
      if (tk() != S2TK_IDENT) s2_die("expected enumerator identifier");
      nt = adv();
      if (consume('=')) val = parse_const_expr();
      add_enum_val(nt->sval, val);
      val++;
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

static S2Type *parse_type_suffix(S2Type *base) {
  if (consume('[')) {
    long len = -1;
    while (tk() == S2KW_CONST || tk() == S2KW_VOLATILE || tk() == S2KW_RESTRICT || tk() == S2KW_STATIC) adv();
    if (tk() != ']') {
      len = (long)parse_const_expr();
      if (len < 0) { s2_die("negative array size"); len = 0; }
    }
    expect(']', "expected ']' in array declarator");
    base = parse_type_suffix(base);
    return ty_array(base, len);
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

static void emit_rval_load(S2Type *t, S2Field *bf) {
  if (bf && bf->bit_w > 0) {
    ir_emit(IR_LOAD, t->kind, 0, 0);
    ir_emit(IR_BF_LOAD, bf->bit_off, bf->bit_w, ty_is_unsigned(t) ? 0 : 1);
    return;
  }
  if (t->kind == TY_ARRAY || t->kind == TY_FUNC || ty_is_agg(t)) return;
  ir_emit(IR_LOAD, t->kind, 0, 0);
}

static void emit_cast_if(S2Type *from, S2Type *to) {
  from = ty_decay(from);
  to = ty_decay(to);
  if (!from || !to || to->kind == TY_VOID) return;
  if (from->kind == to->kind) return;
  ir_emit(IR_CAST, from->kind, to->kind, 0);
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
    s2_i64 off = ce_primary();
    ir_emit(IR_IMM, off, 0, 0);
    return S2T_SIZE;
  }
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *ct = parse_type_name();
      if (consume(')') && tk() == '{') {
        /* C99 Compound literal in primary position so postfix . -> [] ++ -- work! */
        long slot;
        if (ct->kind == TY_ARRAY && ct->arr_len < 0) {
          ct->arr_len = count_array_init_len(ct->base);
          ct->size = ct->arr_len * ty_size(ct->base);
          ct->is_complete = 1;
        }
        slot = alloc_local_slot(ty_size(ct), ty_align(ct));
        parse_local_init(ct, slot);
        ir_emit(IR_LEA_LOCAL, slot, 0, 0);
        *is_lval = 1;
        return ct;
      }
      G_POS = save + 1;
    }
    {
      int lv2 = 0;
      S2Field *bf2 = NULL;
      S2Type *t = parse_unary(&lv2, &bf2);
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
  }
  if (tk() == S2TK_IDENT) {
    S2Tok *t = adv();
    s2_i64 ev = 0;
    S2Local *loc = find_local(t->sval);
    if (loc) {
      if (loc->is_static) {
        ir_emit(IR_LEA_GLOBAL, loc->static_gid, 0, 0);
      } else {
        ir_emit(IR_LEA_LOCAL, loc->off, 0, 0);
      }
      *is_lval = 1;
      return loc->type;
    }
    if (find_enum_val(t->sval, &ev)) {
      ir_emit(IR_IMM, ev, 0, 0);
      return S2T_INT;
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
        gid = add_global(t->sval, ty_func(S2T_INT), 0, 1);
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
      if (gid < 0) gid = add_global(pk()->sval, ty_func(S2T_INT), 0, 1);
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
      if (*is_lval && t->kind != TY_ARRAY) emit_rval_load(t, *out_bf);
      ir_emit(IR_PUSH, 0, 0, 0);
      it = s2_parse_expr();
      expect(']', "expected ']'");
      if (t->kind == TY_PTR || t->kind == TY_ARRAY) {
        elem = t->base;
        emit_cast_if(it, S2T_LONG);
        esz = ty_size(elem);
        if (esz > 1) {
          ir_emit(IR_PUSH, 0, 0, 0);
          ir_emit(IR_IMM, esz, 0, 0);
          ir_emit(IR_BINOP, '*', TY_LONG, 0);
        }
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
        t = elem;
      } else if (it->kind == TY_PTR || it->kind == TY_ARRAY) {
        /* 2[arr] rare form: stack has index (V1), V0 has base ptr */
        elem = it->base;
        esz = ty_size(elem);
        if (t->kind != TY_LONG) ir_emit(IR_CAST, t->kind, TY_LONG, 1);
        if (esz != 1 && G_TARGET != TGT_WASM32) {
          s2_die("unsupported inverted non-byte subscript");
          return S2T_INT;
        }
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
      long esz = (t->kind == TY_PTR) ? ty_size(t->base) : 1;
      long step = (esz > 0) ? esz : 1;
      long old_slot;
      adv();
      if (!*is_lval) { s2_die("postfix ++/-- requires lvalue"); return S2T_INT; }
      old_slot = alloc_local_slot(8, 8);
      ir_emit(IR_PUSH, 0, 0, 0);               /* push addr */
      emit_rval_load(t, *out_bf);              /* V0 = old */
      ir_emit(IR_SAVE_LOCAL, old_slot, 0, 0);  /* save exact lossless old */
      ir_emit(IR_PUSH, 0, 0, 0);               /* push old */
      if (ty_is_flt(t)) {
        s2_u64 one = (t->kind == TY_FLOAT) ? (s2_u64)0x3F800000UL : S2_U64_C(0x3FF00000UL, 0UL);
        ir_emit(IR_IMM, (s2_i64)one, 0, 0);
      } else {
        ir_emit(IR_IMM, step, 0, 0);
      }
      ir_emit(IR_BINOP, op, t->kind, 0);       /* V0 = new */
      if (*out_bf && (*out_bf)->bit_w > 0) {
        ir_emit(IR_BF_STORE, (*out_bf)->bit_off, (*out_bf)->bit_w, t->kind);
      } else {
        ir_emit(IR_STORE, t->kind, 0, 0);      /* *addr = new */
      }
      ir_emit(IR_LEA_LOCAL, old_slot, 0, 0);
      ir_emit(IR_LOAD, TY_LONG, 0, 0);         /* V0 = exact lossless old! */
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
  if (consume('+')) {
    int lv = 0; S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv) emit_rval_load(t, bf);
    if (ty_is_int(t) && ty_size(t) < 4) { emit_cast_if(t, S2T_INT); t = S2T_INT; }
    return t;
  }
  if (consume('-')) {
    int lv = 0; S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv) emit_rval_load(t, bf);
    if (ty_is_int(t) && ty_size(t) < 4) { emit_cast_if(t, S2T_INT); t = S2T_INT; }
    ir_emit(IR_UNOP, UOP_NEG, t->kind, 0);
    return t;
  }
  if (consume('~')) {
    int lv = 0; S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv) emit_rval_load(t, bf);
    if (ty_is_int(t) && ty_size(t) < 4) { emit_cast_if(t, S2T_INT); t = S2T_INT; }
    ir_emit(IR_UNOP, UOP_BITNOT, t->kind, 0);
    return t;
  }
  if (consume('!')) {
    int lv = 0; S2Field *bf = NULL;
    S2Type *t = parse_unary(&lv, &bf);
    if (lv) emit_rval_load(t, bf);
    t = ty_decay(t);
    ir_emit(IR_UNOP, UOP_LNOT, t->kind, 0);
    return S2T_INT;
  }
  if (tk() == S2TK_INC || tk() == S2TK_DEC) {
    int op = (tk() == S2TK_INC) ? '+' : '-';
    int lv = 0; S2Field *bf = NULL;
    S2Type *t;
    long esz, step;
    adv();
    t = parse_unary(&lv, &bf);
    if (!lv) { s2_die("prefix ++/-- requires lvalue"); return S2T_INT; }
    esz = (t->kind == TY_PTR) ? ty_size(t->base) : 1;
    step = (esz > 0) ? esz : 1;
    ir_emit(IR_PUSH, 0, 0, 0); /* push addr */
    emit_rval_load(t, bf);     /* V0 = old */
    ir_emit(IR_PUSH, 0, 0, 0); /* push old */
    if (ty_is_flt(t)) {
      s2_u64 one = (t->kind == TY_FLOAT) ? (s2_u64)0x3F800000UL : S2_U64_C(0x3FF00000UL, 0UL);
      ir_emit(IR_IMM, (s2_i64)one, 0, 0);
    } else {
      ir_emit(IR_IMM, step, 0, 0);
    }
    ir_emit(IR_BINOP, op, t->kind, 0);
    if (bf && bf->bit_w > 0) ir_emit(IR_BF_STORE, bf->bit_off, bf->bit_w, t->kind);
    else ir_emit(IR_STORE, t->kind, 0, 0);
    *is_lval = 0;
    return t;
  }
  if (consume(S2KW_SIZEOF)) {
    if (tk() == '(') {
      long save = G_POS;
      adv();
      if (is_type_start()) {
        S2Type *t = parse_type_name();
        expect(')', "expected ')' after sizeof(type)");
        if (tk() != '{') {
          ir_emit(IR_IMM, ty_size(t), 0, 0);
          return S2T_SIZE;
        }
      }
      G_POS = save;
    }
    {
      long save_ops = CUR_FN ? CUR_FN->nops : 0;
      long save_ro = G_RODATA.len;
      long save_fr = CUR_FRAME;
      int lv = 0; S2Field *bf = NULL;
      S2Type *t = parse_unary(&lv, &bf);
      if (CUR_FN) CUR_FN->nops = save_ops;
      G_RODATA.len = save_ro;
      CUR_FRAME = save_fr;
      ir_emit(IR_IMM, ty_size(t), 0, 0);
      return S2T_SIZE;
    }
  }
  if (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *t = parse_type_name();
      if (consume(')')) {
        if (tk() != '{') {
          /* Cast: `(Type)expr` (compound literals `(Type){...}` handled in parse_primary!) */
          int lv = 0; S2Field *bf = NULL;
          S2Type *from = parse_unary(&lv, &bf);
          if (lv) emit_rval_load(from, bf);
          emit_cast_if(from, t);
          *is_lval = 0;
          return t;
        }
      }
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
  if (lv) emit_rval_load(t, bf);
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
      S2Type *ct = ty_usual_arith(lt, rt);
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
        long sz = ty_size(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
      } else if (op == '+' && ty_is_int(lt) && rt->kind == TY_PTR) {
        long sz = ty_size(rt->base);
        if (sz > 1) {
          ir_emit(IR_CAST, lt->kind, TY_LONG, 1);
          ir_emit(IR_BINOP, '+', S2T_SIZE->kind, sz);
        } else {
          ir_emit(IR_BINOP, '+', S2T_SIZE->kind, 0);
        }
        lt = rt;
      } else if (op == '-' && lt->kind == TY_PTR && ty_is_int(rt)) {
        long sz = ty_size(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, '-', S2T_SIZE->kind, 0);
      } else if (op == '-' && lt->kind == TY_PTR && rt->kind == TY_PTR) {
        long sz = ty_size(lt->base);
        ir_emit(IR_BINOP, '-', S2T_PTRDIFF->kind, 0);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '/', S2T_PTRDIFF->kind, 0); }
        lt = S2T_PTRDIFF;
      } else {
        S2Type *ct = ty_usual_arith(lt, rt);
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
      S2Type *ct = (ty_is_ptr(lt) || ty_is_ptr(rt)) ? S2T_SIZE : ty_usual_arith(lt, rt);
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
      S2Type *ct = (ty_is_ptr(lt) || ty_is_ptr(rt)) ? S2T_SIZE : ty_usual_arith(lt, rt);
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
    ct = ty_usual_arith(lt, rt);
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
    ct = ty_usual_arith(lt, rt);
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
    ct = ty_usual_arith(lt, rt);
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

static S2Type *parse_lor(void) {
  return parse_lor_from(parse_rval_unary());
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
    } else if (ty_is_agg(t1)) {
      rt = t1;
    } else {
      rt = ty_usual_arith(t1, t2);
      emit_cast_if(t2, rt);
      if (t1->kind != rt->kind && CUR_FN) {
        long k;
        ir_emit(IR_NOP, 0, 0, 0);
        for (k = CUR_FN->nops - 1; k > nops_t1_end; k--) {
          CUR_FN->ops[k] = CUR_FN->ops[k - 1];
        }
        CUR_FN->ops[nops_t1_end].op = IR_CAST;
        CUR_FN->ops[nops_t1_end].a = t1->kind;
        CUR_FN->ops[nops_t1_end].b = rt->kind;
        CUR_FN->ops[nops_t1_end].c = 0;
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
    if (op == '=') {
      S2Type *rt;
      ir_emit(IR_PUSH, 0, 0, 0); /* push LHS addr */
      rt = parse_assign();
      if (ty_is_agg(lt)) {
        ir_emit(IR_MEMCPY, ty_size(lt), 0, 0);
      } else {
        emit_cast_if(rt, lt);
        if (bf && bf->bit_w > 0) ir_emit(IR_BF_STORE, bf->bit_off, bf->bit_w, lt->kind);
        else ir_emit(IR_STORE, lt->kind, 0, 0);
      }
      return lt;
    } else {
      int bop = '+';
      S2Type *rt, *ct;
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
      emit_rval_load(lt, bf);
      ir_emit(IR_PUSH, 0, 0, 0);
      rt = parse_assign();
      if ((bop == '+' || bop == '-') && lt->kind == TY_PTR) {
        long sz = ty_size(lt->base);
        emit_cast_if(rt, S2T_LONG);
        if (sz > 1) { ir_emit(IR_PUSH, 0, 0, 0); ir_emit(IR_IMM, sz, 0, 0); ir_emit(IR_BINOP, '*', TY_LONG, 0); }
        ir_emit(IR_BINOP, bop, S2T_SIZE->kind, 0);
      } else if (bop == S2TK_SHL || bop == S2TK_SHR) {
        S2Type *pt = (ty_is_int(lt) && ty_size(lt) < 4) ? S2T_INT : lt;
        if (lt->kind != pt->kind) ir_emit(IR_CAST, lt->kind, pt->kind, 1);
        emit_cast_if(rt, S2T_INT);
        ir_emit(IR_BINOP, bop, pt->kind, 0);
        emit_cast_if(pt, lt);
      } else {
        ct = ty_usual_arith(lt, rt);
        if (lt->kind != ct->kind) ir_emit(IR_CAST, lt->kind, ct->kind, 1);
        emit_cast_if(rt, ct);
        ir_emit(IR_BINOP, bop, ct->kind, 0);
        emit_cast_if(ct, lt);
      }
      if (bf && bf->bit_w > 0) ir_emit(IR_BF_STORE, bf->bit_off, bf->bit_w, lt->kind);
      else ir_emit(IR_STORE, lt->kind, 0, 0);
      return lt;
    }
  }

  /* Not an assignment: convert already-parsed unary LHS to rval with ZERO backtracking! */
  if (lv) emit_rval_load(lt, bf);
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

/* ---- Local Initializer Parsing ------------------------------------------- */

static void parse_local_init_inner(S2Type *t, long base_off) {
  /* String literal initializing char array (bare or `{ "str" }`) */
  if (t->kind == TY_ARRAY && (t->base->kind == TY_CHAR || t->base->kind == TY_UCHAR) &&
      (tk() == S2TK_STR || (tk() == '{' && pk_at(1)->kind == S2TK_STR))) {
    int br = consume('{');
    S2Tok *s = adv();
    long n = s->slen + 1;
    long maxn = (t->arr_len >= 0) ? t->arr_len : n;
    long ro_off = intern_str(s->sval, s->slen);
    if (n > maxn) n = maxn;
    if (t->arr_len < 0) { t->arr_len = n; t->size = n; t->is_complete = 1; }
    ir_emit(IR_LEA_LOCAL, base_off, 0, 0);
    ir_emit(IR_PUSH, 0, 0, 0);
    ir_emit(IR_LEA_RO, ro_off, 0, 0);
    ir_emit(IR_MEMCPY, n, 0, 0);
    if (br) { consume(','); expect('}', "expected '}' closing string initializer"); }
    return;
  }

  if (t->kind == TY_ARRAY) {
    int braced = consume('{');
    long idx = 0;
    long esz = ty_size(t->base);
    if (t->arr_len < 0) { s2_die("cannot initialize incomplete array"); return; }
    if (braced && consume('}')) return;
    while (tk() != '}' && tk() != S2TK_EOF && !G_HAD_ERR) {
      if (consume('[')) {
        idx = (long)parse_const_expr();
        expect(']', "expected ']' in array designator");
        expect('=', "expected '=' after array designator");
        if (idx < 0) { s2_die("negative array designator index"); return; }
      }
      if (t->arr_len >= 0 && idx >= t->arr_len) break;
      parse_local_init_inner(t->base, base_off + idx * esz);
      idx++;
      if (!consume(',')) break;
      if (braced && tk() == '}') break;
      if (!braced && t->arr_len >= 0 && idx >= t->arr_len) break;
    }
    if (braced) expect('}', "expected '}' closing array initializer");
    return;
  }

  if (ty_is_agg(t)) {
    if (!consume('{')) {
      /* Struct copy init: `struct S b = a;` */
      S2Type *rt;
      ir_emit(IR_LEA_LOCAL, base_off, 0, 0);
      ir_emit(IR_PUSH, 0, 0, 0);
      rt = parse_assign();
      (void)rt;
      ir_emit(IR_MEMCPY, ty_size(t), 0, 0);
      return;
    }
    if (consume('}')) return;
    {
      S2Field *f = t->fields;
      while (tk() != '}' && tk() != S2TK_EOF) {
        if (consume('.')) {
          S2Tok *ft;
          long foff = 0;
          S2Field *df;
          if (tk() != S2TK_IDENT) { s2_die("expected field designator"); return; }
          ft = adv();
          df = ty_find_field(t, ft->sval, &foff);
          if (!df) { s2_die2("unknown field designator: ", ft->sval); return; }
          expect('=', "expected '=' after field designator");
          if (df->bit_w > 0) {
            S2Type *rt;
            ir_emit(IR_LEA_LOCAL, base_off + foff, 0, 0);
            ir_emit(IR_PUSH, 0, 0, 0);
            rt = parse_assign();
            emit_cast_if(rt, df->type);
            ir_emit(IR_BF_STORE, df->bit_off, df->bit_w, df->type->kind);
          } else {
            parse_local_init_inner(df->type, base_off + foff);
          }
          f = df->next;
        } else {
          if (!f) break;
          if (f->bit_w > 0) {
            S2Type *rt;
            ir_emit(IR_LEA_LOCAL, base_off + f->off, 0, 0);
            ir_emit(IR_PUSH, 0, 0, 0);
            rt = parse_assign();
            emit_cast_if(rt, f->type);
            ir_emit(IR_BF_STORE, f->bit_off, f->bit_w, f->type->kind);
          } else {
            parse_local_init_inner(f->type, base_off + f->off);
          }
          f = (t->kind == TY_UNION) ? NULL : f->next;
        }
        if (!consume(',')) break;
        if (tk() == '}') break;
      }
    }
    expect('}', "expected '}' closing struct/union initializer");
    return;
  }

  /* Scalar */
  {
    int braced = consume('{');
    S2Type *rt;
    ir_emit(IR_LEA_LOCAL, base_off, 0, 0);
    ir_emit(IR_PUSH, 0, 0, 0);
    rt = parse_assign();
    emit_cast_if(rt, t);
    ir_emit(IR_STORE, t->kind, 0, 0);
    if (braced) { consume(','); expect('}', "expected '}' closing scalar initializer"); }
  }
}

static void parse_local_init(S2Type *t, long base_off) {
  if (ty_is_agg(t) || t->kind == TY_ARRAY) {
    ir_emit(IR_LEA_LOCAL, base_off, 0, 0);
    ir_emit(IR_ZERO, ty_size(t), 0, 0);
  }
  parse_local_init_inner(t, base_off);
}

/* ---- Global Constant Initializer Parsing --------------------------------- */

static void gdata_write_val(long off, S2Type *t, s2_u64 v) {
  long sz = ty_size(t);
  long i;
  if (G_HAD_ERR || !G_DATA.d || off < 0 || sz < 0 || off + sz > G_DATA.len) return;
  if (t->kind == TY_BOOL) v = v ? (s2_u64)1 : (s2_u64)0;
  for (i = 0; i < sz; i++) {
    G_DATA.d[off + i] = (unsigned char)((v >> (i * 8)) & (s2_u64)255);
  }
}

/* Parse a single scalar constant initializer (number, float, string, &global, func, cast) */
static void parse_global_scalar(S2Type *t, long off) {
  int braced = consume('{');
  int neg = 0;
  /* Strip leading pointer casts like (void *)0 or (char *)"abc"; leave scalar casts for ce_unary! */
  while (tk() == '(') {
    long save = G_POS;
    adv();
    if (is_type_start()) {
      S2Type *ct = parse_type_name();
      if (consume(')') && ct->kind == TY_PTR) continue;
    }
    G_POS = save;
    break;
  }
  if (tk() == S2TK_STR) {
    S2Tok *s = adv();
    long ro_off = intern_str(s->sval, s->slen);
    add_reloc(RSEC_DATA, off, (s2_ptr_size() == 4) ? RK_ABS32 : RK_ABS64, RT_RODATA, 0, ro_off);
    if (braced) { consume(','); expect('}', "expected '}'"); }
    return;
  }
  if (tk() == '-') {
    if (pk_at(1)->kind == S2TK_FLOAT || pk_at(1)->kind == S2TK_DOUBLE) { neg = 1; adv(); }
  }
  if (tk() == S2TK_FLOAT || tk() == S2TK_DOUBLE) {
    S2Tok *ft = adv();
    s2_u64 bits = ft->fbits;
    if (t->kind == TY_FLOAT) {
      if (ft->kind == S2TK_DOUBLE) bits = s2_double_to_float_bits(bits);
      if (neg) bits ^= (s2_u64)0x80000000UL;
      gdata_write_val(off, t, bits);
    } else if (t->kind == TY_DOUBLE) {
      if (ft->kind == S2TK_FLOAT) {
        union { float f; unsigned int u; } fu;
        union { double d; s2_u64 u; } du;
        fu.u = (unsigned int)bits;
        du.d = (double)fu.f;
        bits = du.u;
      }
      if (neg) bits ^= S2_U64_C(0x80000000UL, 0UL);
      gdata_write_val(off, t, bits);
    } else {
      union { double d; s2_u64 u; } du;
      du.u = bits;
      gdata_write_val(off, t, (s2_u64)(s2_i64)(neg ? -du.d : du.d));
    }
    if (braced) { consume(','); expect('}', "expected '}'"); }
    return;
  }
  if (tk() == '&') {
    long save = G_POS;
    adv();
    if (tk() == S2TK_IDENT) {
      long gid = find_global(pk()->sval);
      if (gid >= 0) {
        s2_i64 addend = 0;
        adv();
        if (consume('+')) addend = parse_const_expr();
        else if (consume('-')) addend = -parse_const_expr();
        if (addend != 0 && G_GLOBS[gid].type && ty_size(G_GLOBS[gid].type) > 1) {
          addend *= (s2_i64)ty_size(G_GLOBS[gid].type);
        }
        add_reloc(RSEC_DATA, off, (s2_ptr_size() == 4) ? RK_ABS32 : RK_ABS64, RT_GLOB, gid, addend);
        if (braced) { consume(','); expect('}', "expected '}'"); }
        return;
      }
    }
    G_POS = save;
  }
  if (tk() == S2TK_IDENT) {
    s2_i64 ev = 0;
    if (!find_enum_val(pk()->sval, &ev)) {
      long gid = find_global(pk()->sval);
      if (gid >= 0) {
        s2_i64 addend = 0;
        adv();
        if (consume('+')) addend = parse_const_expr();
        else if (consume('-')) addend = -parse_const_expr();
        if (addend != 0 && G_GLOBS[gid].type && G_GLOBS[gid].type->kind == TY_ARRAY && G_GLOBS[gid].type->base) {
          long esz = ty_size(G_GLOBS[gid].type->base);
          if (esz > 1) addend *= (s2_i64)esz;
        }
        add_reloc(RSEC_DATA, off, (s2_ptr_size() == 4) ? RK_ABS32 : RK_ABS64, RT_GLOB, gid, addend);
        if (braced) { consume(','); expect('}', "expected '}'"); }
        return;
      }
    }
  }
  {
    s2_i64 v = parse_const_expr();
    if (ty_is_flt(t)) {
      union { double d; s2_u64 u; } du;
      du.d = (double)v;
      if (t->kind == TY_FLOAT) gdata_write_val(off, t, s2_double_to_float_bits(du.u));
      else gdata_write_val(off, t, du.u);
    } else {
      gdata_write_val(off, t, (s2_u64)v);
    }
  }
  if (braced) { consume(','); expect('}', "expected '}'"); }
}

/* Count elements in an incomplete array initializer (e.g. `int a[] = {1,2,3};`) */
static long count_array_init_len(S2Type *elem_ty) {
  long save = G_POS;
  long max_idx = 0;
  long cur_idx = 0;
  if (tk() == S2TK_STR && (elem_ty->kind == TY_CHAR || elem_ty->kind == TY_UCHAR)) {
    return pk()->slen + 1;
  }
  if (tk() == '{' && pk_at(1)->kind == S2TK_STR && (elem_ty->kind == TY_CHAR || elem_ty->kind == TY_UCHAR)) {
    return pk_at(1)->slen + 1;
  }
  if (!consume('{')) { G_POS = save; return 1; }
  while (tk() != '}' && tk() != S2TK_EOF && !G_HAD_ERR) {
    int depth = 0;
    if (consume('[')) {
      cur_idx = (long)parse_const_expr();
      expect(']', "expected ']'");
      expect('=', "expected '='");
      if (cur_idx < 0) { s2_die("negative array designator index"); G_POS = save; return 1; }
    }
    /* Skip one element expression or nested { ... } */
    while (tk() != S2TK_EOF) {
      if (tk() == '{' || tk() == '(' || tk() == '[') { depth++; adv(); }
      else if (tk() == '}' || tk() == ')' || tk() == ']') {
        if (depth == 0) break;
        depth--; adv();
      } else if (tk() == ',' && depth == 0) {
        break;
      } else {
        adv();
      }
    }
    cur_idx++;
    if (cur_idx > max_idx) max_idx = cur_idx;
    if (!consume(',')) break;
    if (tk() == '}') break;
  }
  G_POS = save;
  return max_idx > 0 ? max_idx : 1;
}

static void parse_global_init(S2Type *t, long base_off) {
  if (G_HAD_ERR) return;
  if (t->kind == TY_ARRAY && (t->base->kind == TY_CHAR || t->base->kind == TY_UCHAR) &&
      (tk() == S2TK_STR || (tk() == '{' && pk_at(1)->kind == S2TK_STR))) {
    int br = consume('{');
    S2Tok *s = adv();
    long n = s->slen + 1;
    long maxn;
    if (t->arr_len < 0) { s2_die("cannot initialize incomplete array"); return; }
    maxn = t->arr_len;
    if (n > maxn) n = maxn;
    if (!G_HAD_ERR && G_DATA.d && base_off >= 0 && base_off + (n > s->slen ? s->slen : n) <= G_DATA.len) {
      memcpy(G_DATA.d + base_off, s->sval, (size_t)(n > s->slen ? s->slen : n));
    }
    if (br) { consume(','); expect('}', "expected '}' closing global string initializer"); }
    return;
  }
  if (t->kind == TY_ARRAY) {
    int braced = consume('{');
    long idx = 0;
    long esz = ty_size(t->base);
    if (t->arr_len < 0) { s2_die("cannot initialize incomplete array"); return; }
    if (braced && consume('}')) return;
    while (tk() != '}' && tk() != S2TK_EOF && !G_HAD_ERR) {
      if (consume('[')) {
        idx = (long)parse_const_expr();
        expect(']', "expected ']' in global array designator");
        expect('=', "expected '=' after global array designator");
        if (idx < 0) { s2_die("negative array designator index"); return; }
      }
      if (t->arr_len >= 0 && idx >= t->arr_len) break;
      parse_global_init(t->base, base_off + idx * esz);
      idx++;
      if (!consume(',')) break;
      if (braced && tk() == '}') break;
      if (!braced && t->arr_len >= 0 && idx >= t->arr_len) break;
    }
    if (braced) expect('}', "expected '}' closing global array initializer");
    return;
  }
  if (ty_is_agg(t)) {
    int braced = consume('{');
    S2Field *f = t->fields;
    if (braced && consume('}')) return;
    while (tk() != '}' && tk() != S2TK_EOF && !G_HAD_ERR) {
      if (consume('.')) {
        S2Tok *ft;
        long foff = 0;
        S2Field *df;
        if (tk() != S2TK_IDENT) { s2_die("expected field designator"); return; }
        ft = adv();
        df = ty_find_field(t, ft->sval, &foff);
        if (!df) { s2_die2("unknown field designator: ", ft->sval); return; }
        expect('=', "expected '=' after field designator");
        if (df->bit_w > 0) {
          s2_u64 bv = (s2_u64)parse_const_expr();
          s2_u64 mask = (df->bit_w >= 64) ? ~(s2_u64)0 : ((((s2_u64)1) << df->bit_w) - 1);
          long sz = ty_size(df->type), bi;
          s2_u64 cur = 0;
          for (bi = 0; bi < sz; bi++) cur |= ((s2_u64)G_DATA.d[base_off + foff + bi]) << (bi * 8);
          cur = (cur & ~(mask << df->bit_off)) | ((bv & mask) << df->bit_off);
          gdata_write_val(base_off + foff, df->type, cur);
        } else {
          parse_global_init(df->type, base_off + foff);
        }
        f = df->next;
      } else {
        if (!f) break;
        if (f->bit_w > 0) {
          s2_u64 bv = (s2_u64)parse_const_expr();
          s2_u64 mask = (f->bit_w >= 64) ? ~(s2_u64)0 : ((((s2_u64)1) << f->bit_w) - 1);
          long sz = ty_size(f->type), bi;
          s2_u64 cur = 0;
          for (bi = 0; bi < sz; bi++) cur |= ((s2_u64)G_DATA.d[base_off + f->off + bi]) << (bi * 8);
          cur = (cur & ~(mask << f->bit_off)) | ((bv & mask) << f->bit_off);
          gdata_write_val(base_off + f->off, f->type, cur);
        } else {
          parse_global_init(f->type, base_off + f->off);
        }
        f = (t->kind == TY_UNION) ? NULL : f->next;
      }
      if (!consume(',')) break;
      if (braced && tk() == '}') break;
      if (!braced && !f) break;
    }
    if (braced) expect('}', "expected '}' closing global struct initializer");
    return;
  }
  parse_global_scalar(t, base_off);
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
    } else if (is_ex || dt->kind == TY_FUNC) {
      if (nm) add_global(nm, dt, 0, 1);
    } else if (is_st) {
      /* Local static variable -> unique global in .data or .bss */
      char sname[128];
      long gid;
      S2Local *loc;
      snprintf(sname, sizeof(sname), "__s2_st_%ld_%s", G_STATIC_SEQ++, nm ? nm : "anon");
      if (dt->kind == TY_ARRAY && dt->arr_len < 0 && tk() == '=') {
        adv();
        {
          long len = count_array_init_len(dt->base);
          dt->arr_len = len; dt->size = len * ty_size(dt->base); dt->is_complete = 1;
          gid = add_global(sname, dt, 1, 0);
          buf_align(&G_DATA, ty_align(dt));
          G_GLOBS[gid].off = G_DATA.len;
          G_GLOBS[gid].size = ty_size(dt);
          G_GLOBS[gid].is_defined = 2;
          G_GLOBS[gid].is_bss = 0;
          buf_zero(&G_DATA, ty_size(dt));
          parse_global_init(dt, G_GLOBS[gid].off);
        }
      } else {
        gid = add_global(sname, dt, 1, 0);
        if (consume('=')) {
          buf_align(&G_DATA, ty_align(dt));
          G_GLOBS[gid].off = G_DATA.len;
          G_GLOBS[gid].size = ty_size(dt);
          G_GLOBS[gid].is_defined = 2;
          G_GLOBS[gid].is_bss = 0;
          buf_zero(&G_DATA, ty_size(dt));
          parse_global_init(dt, G_GLOBS[gid].off);
        } else {
          G_GLOBS[gid].off = alloc_bss(ty_size(dt), ty_align(dt));
          G_GLOBS[gid].size = ty_size(dt);
          G_GLOBS[gid].is_defined = 2;
          G_GLOBS[gid].is_bss = 1;
        }
      }
      if (nm) {
        loc = add_local(nm, dt, 0);
        loc->is_static = 1;
        loc->static_gid = gid;
      }
    } else {
      /* Normal stack local variable */
      int has_init = consume('=');
      if (dt->kind == TY_ARRAY && dt->arr_len < 0) {
        if (!has_init) s2_die("incomplete local array without initializer");
        dt->arr_len = count_array_init_len(dt->base);
        dt->size = dt->arr_len * ty_size(dt->base);
        dt->is_complete = 1;
      }
      {
        long slot = alloc_local_slot(ty_size(dt), ty_align(dt));
        if (nm) add_local(nm, dt, slot);
        if (has_init) parse_local_init(dt, slot);
      }
    }
    if (!consume(',')) break;
  }
  expect(';', "expected ';' after local declaration");
}

static void parse_stmt_inner(void) {
  handle_pragmas();
  sync_err_loc();

  if (tk() == '{') { parse_compound(1); return; }
  if (consume(';')) return;

  /* Label: `ident:` */
  if (tk() == S2TK_IDENT && pk_at(1)->kind == ':') {
    char *nm = adv()->sval;
    int gi;
    adv(); /* consume ':' */
    gi = find_or_add_goto_lbl(nm);
    if (G_HAD_ERR) return;
    G_GLBLS[gi].defined = 1;
    ir_lbl(G_GLBLS[gi].lbl);
    parse_stmt();
    return;
  }

  if (consume(S2KW_IF)) {
    int l_else = new_lbl();
    S2Type *ct;
    expect('(', "expected '(' after if");
    ct = ty_decay(s2_parse_expr());
    expect(')', "expected ')' after if condition");
    ir_emit(IR_JZ, l_else, ty_is_flt(ct) ? ct->kind : 0, 0);
    parse_stmt();
    if (consume(S2KW_ELSE)) {
      int l_end = new_lbl();
      ir_emit(IR_JMP, l_end, 0, 0);
      ir_lbl(l_else);
      parse_stmt();
      ir_lbl(l_end);
    } else {
      ir_lbl(l_else);
    }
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
    emit_cast_if(st, S2T_LONG);
    ir_emit(IR_STORE, TY_LONG, 0, 0);
    ir_emit(IR_JMP, l_disp, 0, 0);
    parse_stmt();
    ir_emit(IR_JMP, cf->break_lbl, 0, 0);
    ir_lbl(l_disp);
    for (i = 0; i < cf->ncases; i++) {
      ir_emit(IR_LEA_LOCAL, cf->sw_slot, 0, 0);
      ir_emit(IR_LOAD, TY_LONG, 0, 0);
      ir_emit(IR_PUSH, 0, 0, 0);
      ir_emit(IR_IMM, cf->case_vals[i], 0, 0);
      ir_emit(IR_BINOP, S2TK_EQ, TY_LONG, 0);
      ir_emit(IR_JNZ, cf->case_lbls[i], 0, 0);
    }
    if (cf->def_lbl >= 0) ir_emit(IR_JMP, cf->def_lbl, 0, 0);
    ir_lbl(cf->break_lbl);
    ctrl_pop(cf);
    return;
  }

  if (consume(S2KW_CASE)) {
    s2_i64 v = parse_const_expr();
    int i = G_NCTRL - 1;
    int cl;
    expect(':', "expected ':' after case value");
    while (i >= 0 && !G_CTRL[i].is_switch) i--;
    if (i < 0) { s2_die("case outside switch"); return; }
    cl = new_lbl();
    if (G_CTRL[i].ncases >= G_CTRL[i].ccases) {
      long nc = G_CTRL[i].ccases ? G_CTRL[i].ccases * 2 : 32;
      s2_i64 *nv = (s2_i64 *)s2_realloc(G_CTRL[i].case_vals, nc * (long)sizeof(s2_i64));
      int *nl = nv ? (int *)s2_realloc(G_CTRL[i].case_lbls, nc * (long)sizeof(int)) : NULL;
      if (!nv || !nl) return;
      G_CTRL[i].case_vals = nv;
      G_CTRL[i].case_lbls = nl;
      G_CTRL[i].ccases = nc;
    }
    G_CTRL[i].case_vals[G_CTRL[i].ncases] = v;
    G_CTRL[i].case_lbls[G_CTRL[i].ncases] = cl;
    G_CTRL[i].ncases++;
    ir_lbl(cl);
    parse_stmt();
    return;
  }

  if (consume(S2KW_DEFAULT)) {
    int i = G_NCTRL - 1;
    expect(':', "expected ':' after default");
    while (i >= 0 && !G_CTRL[i].is_switch) i--;
    if (i < 0) { s2_die("default outside switch"); return; }
    G_CTRL[i].def_lbl = new_lbl();
    ir_lbl(G_CTRL[i].def_lbl);
    parse_stmt();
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
        gid = add_global(nm, dt, is_st, 0);
        if (G_HAD_ERR) break;
        if (!G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 2) {
          s2_die2("duplicate function definition: ", nm);
          break;
        }
        skip_weak = (G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 2);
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
          add_global(nm, dt, is_st, 1);
        } else if (consume('=')) {
          long gid;
          int skip_weak;
          long target_off;
          if (dt->kind == TY_ARRAY && dt->arr_len < 0) {
            dt->arr_len = count_array_init_len(dt->base);
            dt->size = dt->arr_len * ty_size(dt->base);
            dt->is_complete = 1;
          }
          gid = add_global(nm, dt, is_st, 0);
          if (G_HAD_ERR || !G_GLOBS) break;
          skip_weak = (G_WEAK_DEFS && G_GLOBS[gid].is_defined >= 1);
          buf_align(&G_DATA, ty_align(dt));
          target_off = G_DATA.len;
          buf_zero(&G_DATA, ty_size(dt));
          if (!skip_weak) {
            G_GLOBS[gid].off = target_off;
            G_GLOBS[gid].size = ty_size(dt);
            G_GLOBS[gid].is_defined = 2;
            G_GLOBS[gid].is_bss = 0;
          }
          parse_global_init(dt, target_off);
          if (skip_weak) G_DATA.len = target_off;
        } else {
          long gid = add_global(nm, dt, is_st, is_ex);
          if (G_HAD_ERR || !G_GLOBS) break;
          if (!is_ex && G_GLOBS[gid].is_defined == 0) {
            G_GLOBS[gid].off = alloc_bss(ty_size(dt), ty_align(dt));
            G_GLOBS[gid].size = ty_size(dt);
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
