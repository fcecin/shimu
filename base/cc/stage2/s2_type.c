/* ============================================================================
 * base/cc/stage2/s2_type.c — C99 Type System & Scoped Symbol Tables
 * ============================================================================ */

#include "s2.h"

S2Type *S2T_VOID, *S2T_BOOL, *S2T_CHAR, *S2T_UCHAR, *S2T_SHORT, *S2T_USHORT;
S2Type *S2T_INT, *S2T_UINT, *S2T_LONG, *S2T_ULONG, *S2T_FLOAT, *S2T_DOUBLE;
S2Type *S2T_CHAR_PTR, *S2T_VOID_PTR;
S2Type *S2T_SIZE, *S2T_PTRDIFF;

static int G_SCOPE = 0;

static S2Typedef *G_TDEFS;
static long       G_NTDEFS, G_CTDEFS;

static S2EnumVal *G_ENUMS;
static long       G_NENUMS, G_CENUMS;

static S2Tag     *G_TAGS;
static long       G_NTAGS, G_CTAGS;

static S2Local   *G_LOCS;
static long       G_NLOCS, G_CLOCS;

static S2Type *s2_mk_prim(int kind, long sz, long al) {
  S2Type *t = (S2Type *)s2_alloc((long)sizeof(S2Type));
  t->kind = kind;
  t->size = sz;
  t->align = al;
  t->is_complete = (kind != TY_VOID);
  return t;
}

void type_reset_tables(void) {
  G_SCOPE = 0;
  G_TDEFS = NULL; G_NTDEFS = 0; G_CTDEFS = 0;
  G_ENUMS = NULL; G_NENUMS = 0; G_CENUMS = 0;
  G_TAGS  = NULL; G_NTAGS  = 0; G_CTAGS  = 0;
  G_LOCS  = NULL; G_NLOCS  = 0; G_CLOCS  = 0;
}

/* Forget the typedefs, enumerators and tags of the previous translation unit.
 * Globals stay, because all units link into one image. */
void type_reset_tu(void) {
  G_SCOPE = 0;
  G_NTDEFS = 0; G_NENUMS = 0; G_NTAGS = 0; G_NLOCS = 0;
}

void type_init(void) {
  G_SCOPE = 0;
  G_NTDEFS = 0; G_NENUMS = 0; G_NTAGS = 0; G_NLOCS = 0;
  S2T_VOID   = s2_mk_prim(TY_VOID,   0, 1);
  S2T_BOOL   = s2_mk_prim(TY_BOOL,   1, 1);
  S2T_CHAR   = s2_mk_prim(TY_CHAR,   1, 1);
  S2T_UCHAR  = s2_mk_prim(TY_UCHAR,  1, 1);
  S2T_SHORT  = s2_mk_prim(TY_SHORT,  2, 2);
  S2T_USHORT = s2_mk_prim(TY_USHORT, 2, 2);
  S2T_INT    = s2_mk_prim(TY_INT,    4, 4);
  S2T_UINT   = s2_mk_prim(TY_UINT,   4, 4);
  S2T_LONG   = s2_mk_prim(TY_LONG,   8, 8);
  S2T_ULONG  = s2_mk_prim(TY_ULONG,  8, 8);
  S2T_FLOAT  = s2_mk_prim(TY_FLOAT,  4, 4);
  S2T_DOUBLE = s2_mk_prim(TY_DOUBLE, 8, 8);
  S2T_CHAR_PTR = ty_ptr(S2T_CHAR);
  S2T_VOID_PTR = ty_ptr(S2T_VOID);
  S2T_SIZE    = (s2_ptr_size() == 4) ? S2T_UINT : S2T_ULONG;
  S2T_PTRDIFF = (s2_ptr_size() == 4) ? S2T_INT  : S2T_LONG;
}

S2Type *ty_new(int kind) {
  S2Type *t = (S2Type *)s2_alloc((long)sizeof(S2Type));
  t->kind = kind;
  t->align = 1;
  return t;
}

S2Type *ty_ptr(S2Type *base) {
  S2Type *t = ty_new(TY_PTR);
  long ps = (long)s2_ptr_size();
  t->base = base;
  t->size = ps;
  t->align = ps;
  t->is_complete = 1;
  return t;
}

S2Type *ty_array(S2Type *base, long len) {
  S2Type *t = ty_new(TY_ARRAY);
  s2_i64 esz;
  if (!base || !base->is_complete) {
    s2_die("array element has incomplete type");
    base = S2T_INT;
  }
  esz = (s2_i64)ty_size(base);
  t->base = base;
  t->arr_len = len;
  t->align = ty_align(base);
  if (len >= 0) {
    s2_i64 tot = (s2_i64)len * esz;
    if (esz > 0 && (tot / esz != (s2_i64)len || tot > (s2_i64)0x3FFFFFFFL)) {
      s2_die("array size overflow");
      tot = 0;
    }
    t->size = (long)tot;
  } else {
    t->size = 0;
  }
  t->is_complete = (len >= 0);
  return t;
}

S2Type *ty_func(S2Type *ret) {
  S2Type *t = ty_new(TY_FUNC);
  long ps = (long)s2_ptr_size();
  t->base = ret;
  t->size = ps;
  t->align = ps;
  t->nparams = -1;
  t->is_complete = 1;
  return t;
}

int ty_is_int(S2Type *t) {
  if (!t) return 0;
  return t->kind >= TY_BOOL && t->kind <= TY_ULONG;
}

int ty_is_flt(S2Type *t) {
  if (!t) return 0;
  return t->kind == TY_FLOAT || t->kind == TY_DOUBLE;
}

int ty_is_num(S2Type *t) {
  return ty_is_int(t) || ty_is_flt(t);
}

int ty_is_ptr(S2Type *t) {
  if (!t) return 0;
  return t->kind == TY_PTR || t->kind == TY_ARRAY || t->kind == TY_FUNC;
}

int ty_is_scalar(S2Type *t) {
  return ty_is_num(t) || ty_is_ptr(t);
}

int ty_is_unsigned(S2Type *t) {
  if (!t) return 0;
  return t->kind == TY_BOOL || t->kind == TY_UCHAR || t->kind == TY_USHORT ||
         t->kind == TY_UINT || t->kind == TY_ULONG || t->kind == TY_PTR ||
         t->kind == TY_ARRAY || t->kind == TY_FUNC;
}

int ty_is_agg(S2Type *t) {
  if (!t) return 0;
  return t->kind == TY_STRUCT || t->kind == TY_UNION;
}

/* ty_array() stores the total size and the element alignment, so a long chain of
 * array typedefs needs no recursion here. An incomplete array has size 0. */
long ty_size(S2Type *t) {
  if (!t) return 0;
  return t->size;
}

long ty_align(S2Type *t) {
  if (!t) return 1;
  return t->align > 0 ? t->align : 1;
}

S2Type *ty_decay(S2Type *t) {
  if (!t) return S2T_VOID;
  if (t->kind == TY_ARRAY) return ty_ptr(t->base);
  if (t->kind == TY_FUNC) return ty_ptr(t);
  return t;
}

S2Type *ty_usual_arith(S2Type *a, S2Type *b) {
  if (!a || !b) return S2T_INT;
  if (a->kind == TY_DOUBLE || b->kind == TY_DOUBLE) return S2T_DOUBLE;
  if (a->kind == TY_FLOAT || b->kind == TY_FLOAT) return S2T_FLOAT;
  /* Integer promotion */
  if (ty_size(a) < 4) a = S2T_INT;
  if (ty_size(b) < 4) b = S2T_INT;
  if (a->kind == TY_ULONG || b->kind == TY_ULONG) return S2T_ULONG;
  if (a->kind == TY_LONG || b->kind == TY_LONG) return S2T_LONG;
  if (a->kind == TY_UINT || b->kind == TY_UINT) return S2T_UINT;
  return S2T_INT;
}

/* One anonymous member type can occur twice at each level, so a plain recursive
 * lookup takes 2^N steps for N levels. `visits` counts each struct searched. */
static S2Field *ty_find_field_in(S2Type *t, const char *name, long *out_off, int depth, int *visits) {
  S2Field *f;
  if (!t || !ty_is_agg(t) || G_HAD_ERR) return NULL;
  *visits = *visits + 1;
  if (*visits > 4096 || depth > 160) {
    s2_die("struct nesting/lookup limit exceeded");
    return NULL;
  }
  for (f = t->fields; f; f = f->next) {
    if (f->name && strcmp(f->name, name) == 0) {
      if (out_off) *out_off = f->off;
      return f;
    }
    if ((!f->name || !f->name[0]) && ty_is_agg(f->type)) {
      long sub_off = 0;
      S2Field *sub = ty_find_field_in(f->type, name, &sub_off, depth + 1, visits);
      if (sub) {
        if (out_off) *out_off = f->off + sub_off;
        return sub;
      }
    }
  }
  return NULL;
}

S2Field *ty_find_field(S2Type *t, const char *name, long *out_off) {
  int visits = 0;
  return ty_find_field_in(t, name, out_off, 0, &visits);
}

/* ---- Scoped Symbol Tables ------------------------------------------------ */

void scope_push(void) { G_SCOPE++; }

void scope_pop(void) {
  while (G_NTDEFS > 0 && G_TDEFS[G_NTDEFS - 1].scope == G_SCOPE) G_NTDEFS--;
  while (G_NENUMS > 0 && G_ENUMS[G_NENUMS - 1].scope == G_SCOPE) G_NENUMS--;
  while (G_NTAGS  > 0 && G_TAGS[G_NTAGS - 1].scope   == G_SCOPE) G_NTAGS--;
  while (G_NLOCS  > 0 && G_LOCS[G_NLOCS - 1].scope   == G_SCOPE) G_NLOCS--;
  G_SCOPE--;
}

int scope_depth(void) { return G_SCOPE; }

void add_typedef(const char *name, S2Type *t) {
  long i;
  for (i = G_NTDEFS - 1; i >= 0 && G_TDEFS[i].scope == G_SCOPE; i--) {
    if (strcmp(G_TDEFS[i].name, name) == 0) {
      G_TDEFS[i].type = t;
      return;
    }
  }
  if (G_NTDEFS >= G_CTDEFS) {
    long nc = G_CTDEFS ? G_CTDEFS * 2 : 256;
    S2Typedef *np = (S2Typedef *)s2_realloc(G_TDEFS, nc * (long)sizeof(S2Typedef));
    if (!np) return;
    G_TDEFS = np;
    G_CTDEFS = nc;
  }
  G_TDEFS[G_NTDEFS].name = s2_strdup(name);
  G_TDEFS[G_NTDEFS].type = t;
  G_TDEFS[G_NTDEFS].scope = G_SCOPE;
  G_NTDEFS++;
}

S2Type *find_typedef(const char *name) {
  long i;
  /* A local variable in an inner scope shadows a typedef of the same name */
  S2Local *loc = find_local(name);
  int loc_sc = loc ? loc->scope : -1;
  for (i = G_NTDEFS - 1; i >= 0; i--) {
    if (G_TDEFS[i].scope < loc_sc) return NULL;
    if (strcmp(G_TDEFS[i].name, name) == 0) return G_TDEFS[i].type;
  }
  return NULL;
}

void add_enum_val(const char *name, s2_i64 v) {
  if (G_NENUMS >= G_CENUMS) {
    long nc = G_CENUMS ? G_CENUMS * 2 : 256;
    S2EnumVal *np = (S2EnumVal *)s2_realloc(G_ENUMS, nc * (long)sizeof(S2EnumVal));
    if (!np) return;
    G_ENUMS = np;
    G_CENUMS = nc;
  }
  G_ENUMS[G_NENUMS].name = s2_strdup(name);
  G_ENUMS[G_NENUMS].val = v;
  G_ENUMS[G_NENUMS].scope = G_SCOPE;
  G_NENUMS++;
}

/* The newest enumerator `name`. A variable in the same scope or in an inner scope
 * hides it. The table is in scope order, so the search stops at that scope. */
int find_enum_val(const char *name, s2_i64 *out_v) {
  long i;
  S2Local *loc = find_local(name);
  int loc_sc = loc ? loc->scope : -1;
  for (i = G_NENUMS - 1; i >= 0 && G_ENUMS[i].scope > loc_sc; i--) {
    if (strcmp(G_ENUMS[i].name, name) == 0) {
      if (out_v) *out_v = G_ENUMS[i].val;
      return 1;
    }
  }
  return 0;
}

void add_tag(const char *name, S2Type *t) {
  if (G_NTAGS >= G_CTAGS) {
    long nc = G_CTAGS ? G_CTAGS * 2 : 128;
    S2Tag *np = (S2Tag *)s2_realloc(G_TAGS, nc * (long)sizeof(S2Tag));
    if (!np) return;
    G_TAGS = np;
    G_CTAGS = nc;
  }
  G_TAGS[G_NTAGS].name = s2_strdup(name);
  G_TAGS[G_NTAGS].type = t;
  G_TAGS[G_NTAGS].scope = G_SCOPE;
  G_NTAGS++;
}

S2Type *find_tag(const char *name) {
  long i;
  for (i = G_NTAGS - 1; i >= 0; i--) {
    if (strcmp(G_TAGS[i].name, name) == 0) return G_TAGS[i].type;
  }
  return NULL;
}

S2Type *find_tag_cur(const char *name) {
  long i;
  for (i = G_NTAGS - 1; i >= 0 && G_TAGS[i].scope == G_SCOPE; i--) {
    if (strcmp(G_TAGS[i].name, name) == 0) return G_TAGS[i].type;
  }
  return NULL;
}

S2Local *add_local(const char *name, S2Type *t, long off) {
  S2Local *l;
  if (G_NLOCS >= G_CLOCS) {
    long nc = G_CLOCS ? G_CLOCS * 2 : 128;
    S2Local *np = (S2Local *)s2_realloc(G_LOCS, nc * (long)sizeof(S2Local));
    if (!np) return (S2Local *)s2_alloc((long)sizeof(S2Local));
    G_LOCS = np;
    G_CLOCS = nc;
  }
  l = &G_LOCS[G_NLOCS++];
  l->name = s2_strdup(name);
  l->type = t;
  l->off = off;
  l->scope = G_SCOPE;
  l->is_static = 0;
  l->static_gid = -1;
  return l;
}

S2Local *find_local(const char *name) {
  long i;
  for (i = G_NLOCS - 1; i >= 0; i--) {
    if (strcmp(G_LOCS[i].name, name) == 0) return &G_LOCS[i];
  }
  return NULL;
}

void reset_locals(void) { G_NLOCS = 0; }

/* ---- Global Symbol Table & Data Allocation ------------------------------- */

/* A `static` name is not visible after its translation unit */
long find_global(const char *name) {
  long i;
  if (!name || !name[0]) return -1; /* s2_hide_tu_statics() gives hidden names no text */
  for (i = G_NGLOBS - 1; i >= 0; i--) {
    if (G_GLOBS[i].is_static && G_GLOBS[i].tu_ended) continue;
    if (strcmp(G_GLOBS[i].name, name) == 0) return i;
  }
  return -1;
}

/* The entry that a declaration of `name` continues, or -1 if it makes a new one. A
 * `static` declaration does not continue an entry of an earlier translation unit. */
static long find_declared(const char *name, int is_static) {
  long idx = find_global(name);
  if (idx >= 0 && is_static && G_GLOBS[idx].tu_ended) return -1;
  return idx;
}

/* 1 if declaration type `n` replaces the known type `o` of the same global. A
 * known array length and a known prototype always stay. Between two equal shapes
 * the later one wins, because its translation unit can complete a struct that is
 * incomplete in `o`. The built-in runtime (`G_WEAK_DEFS`) only fills gaps. */
static int ty_refines(S2Type *o, S2Type *n) {
  if (o->kind != n->kind) return 0;
  if (o->kind == TY_ARRAY && (o->arr_len < 0) != (n->arr_len < 0)) return o->arr_len < 0;
  if (o->kind == TY_FUNC && (o->nparams < 0) != (n->nparams < 0)) return o->nparams < 0;
  return !G_WEAK_DEFS && o->size == n->size;
}

long add_global(const char *name, S2Type *t, int is_static, int is_extern) {
  long idx = find_declared(name, is_static);
  S2Global *g;
  if (idx >= 0) {
    g = &G_GLOBS[idx];
    if (t && g->type && ty_refines(g->type, t)) g->type = t;
    if (is_static) g->is_static = 1;
    if (!is_extern) g->is_extern = 0;
    return idx;
  }
  if (G_NGLOBS >= G_CGLOBS) {
    long nc = G_CGLOBS ? G_CGLOBS * 2 : 512;
    S2Global *np = (S2Global *)s2_realloc(G_GLOBS, nc * (long)sizeof(S2Global));
    if (!np) return 0;
    G_GLOBS = np;
    G_CGLOBS = nc;
  }
  idx = G_NGLOBS++;
  g = &G_GLOBS[idx];
  memset(g, 0, sizeof(S2Global));
  g->name = s2_strdup(name);
  g->type = t;
  g->is_func = (t && t->kind == TY_FUNC);
  g->is_static = is_static;
  g->is_extern = is_extern;
  g->fn_idx = -1;
  g->imp_idx = -1;
  return idx;
}

/* 1 if `a` and `b` are the same type. A type has no qualifiers here. Two structs
 * without a tag pass, because each translation unit makes its own copy of one. */
static int ty_same(S2Type *a, S2Type *b) {
  while (a != b) {
    if (!a || !b || a->kind != b->kind) return 0;
    if (ty_is_agg(a)) return !a->tag || !b->tag || strcmp(a->tag, b->tag) == 0;
    if (a->kind != TY_PTR && a->kind != TY_ARRAY) return 1;
    a = a->base;
    b = b->base;
  }
  return 1;
}

/* 1 if a new declaration of type `n` agrees with the known function `g`. The code of
 * each earlier call depends on the known type. */
static int func_decl_agrees(S2Global *g, S2Type *n) {
  S2Type *o = g->type;
  S2Param *p, *q;
  if (g->is_implicit) {
    /* The call reads an `int` result. A program without a header can also call a
     * `void` function of the runtime, for example `free`. */
    int is_rt_void = (G_WEAK_DEFS && n->base->kind == TY_VOID);
    if (!is_rt_void && (ty_is_flt(n->base) || ty_is_agg(n->base) || ty_size(n->base) != 4)) return 0;
  } else if (G_WEAK_DEFS) {
    return 1; /* the declaration in the program wins */
  } else if (!ty_same(o->base, n->base)) {
    return 0;
  }
  if (o->nparams < 0 || n->nparams < 0) {
    /* A call without a prototype passes a `float` as a `double` and does not make a
     * `_Bool` 0 or 1. On macOS it uses registers, but `va_arg` reads the stack. */
    if (o->nparams < 0) o = n;
    for (p = o->params; p; p = p->next) {
      S2Type *t = p->type;
      if (t->kind == TY_FLOAT || t->kind == TY_BOOL) return 0;
      if (g->is_implicit && (t->kind == TY_DOUBLE || ty_is_agg(t) || (ty_is_int(t) && ty_size(t) == 8))) return 0;
    }
    return !(o->is_vararg && G_TARGET == TGT_MACOS_ARM64);
  }
  if (o->nparams != n->nparams || o->is_vararg != n->is_vararg) return 0;
  p = o->params;
  q = n->params;
  while (p && q) {
    if (!ty_same(p->type, q->type)) return 0;
    p = p->next;
    q = q->next;
  }
  return 1;
}

/* Declare or define the function `name`. All declarations of one function must
 * agree, or an earlier call has wrong code. */
long declare_func(const char *name, S2Type *t, int is_static, int is_extern) {
  long gid = find_declared(name, is_static);
  if (gid >= 0 && !G_HAD_ERR && G_GLOBS[gid].is_func) {
    if (!func_decl_agrees(&G_GLOBS[gid], t)) {
      if (G_WEAK_DEFS) { G_ERR_FILE = NULL; G_ERR_LINE = 0; } /* not a line of the program */
      s2_die2("conflicting types for function: ", name);
      return gid;
    }
    if (t->nparams >= 0) G_GLOBS[gid].is_implicit = 0;
  }
  return add_global(name, t, is_static, is_extern);
}

/* In C89 a call to an unknown function declares it as `int name()` */
long declare_implicit_func(const char *name) {
  long gid = add_global(name, ty_func(S2T_INT), 0, 1);
  if (!G_HAD_ERR && G_GLOBS) G_GLOBS[gid].is_implicit = 1;
  return gid;
}

long alloc_bss(long sz, long al) {
  s2_u64 cur = (s2_u64)(G_BSS_LEN >= 0 ? G_BSS_LEN : 0);
  s2_u64 off;
  if (al > 1) {
    s2_u64 rem = cur % (s2_u64)al;
    if (rem != 0) cur += ((s2_u64)al - rem);
  }
  off = cur;
  if (sz < 1) sz = 1;
  if (cur + (s2_u64)sz > (s2_u64)0x7FFFFFFFUL) {
    s2_die("BSS size overflow");
    return 0;
  }
  G_BSS_LEN = (long)(cur + (s2_u64)sz);
  return (long)off;
}

long intern_str(const char *s, long slen) {
  long off = G_RODATA.len;
  buf_n(&G_RODATA, s, slen);
  buf_b(&G_RODATA, 0);
  return off;
}
