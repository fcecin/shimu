/* ============================================================================
 * base/cc/stage2/s2_main.c — Arena Allocator, Buffers, Relocs & CLI Driver
 * ============================================================================ */

#include "s2.h"
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__) && !defined(S2_EMBEDDED)
#include <sys/stat.h>
#endif

/* ---- Shared Global Definitions ------------------------------------------- */

int   G_TARGET = TGT_LINUX_X64;
int   G_STATIC = 0;
int   G_REACTOR = 0;
int   G_WASM_LONG64 = 0;
int   G_WEAK_DEFS = 0;
int   G_HAD_ERR = 0;
char  G_ERR_MSG[512];
int   G_INC_DEPTH = 0;
char *G_ERR_FILE = NULL;
long  G_ERR_LINE = 0;
int   G_PACK_ALIGN = 0;
int   G_PACK_STACK[32];
int   G_PACK_SP = 0;

char *G_INC_DIRS[64];
int   G_NINC_DIRS = 0;
char *G_LIBS[32];
int   G_NLIBS = 0;

S2Tok *G_TOKS = NULL;
long   G_NTOKS = 0;
long   G_CTOKS = 0;
long   G_POS = 0;

S2Global *G_GLOBS = NULL;
long      G_NGLOBS = 0;
long      G_CGLOBS = 0;

S2Func *G_FUNCS = NULL;
long    G_NFUNCS = 0;
long    G_CFUNCS = 0;

S2CallSig *G_CALL_SIGS = NULL;
long       G_NCALL_SIGS = 0;
long       G_CCALL_SIGS = 0;

unsigned char *G_ARG_KINDS = NULL;
long           G_NARG_KINDS = 0;
long           G_CARG_KINDS = 0;

S2Buf  G_TEXT;
S2Buf  G_DATA;
S2Buf  G_RODATA;
long   G_BSS_LEN = 0;

S2Reloc *G_RELS = NULL;
long     G_NRELS = 0;
long     G_CRELS = 0;

S2Import *G_IMPS = NULL;
long      G_NIMPS = 0;
long      G_CIMPS = 0;

long G_ENTRY_OFF = 0;

/* ---- Tracked Memory Arena & Error Helpers -------------------------------- */

typedef struct S2AllocHdr {
  struct S2AllocHdr *prev;
  struct S2AllocHdr *next;
  s2_u64             sz;
#if !defined(__wasm__) && !defined(__shivm__)
  s2_u64             pad; /* keeps 32-byte (16-aligned) header on 64-bit, 16-byte on wasm32 */
#endif
} S2AllocHdr;

static S2AllocHdr *G_ALLOC_HEAD = NULL;
static s2_u64      G_ALLOC_TOTAL = 0;

int s2_ptr_size(void) {
  return (G_TARGET == TGT_WASM32 || G_TARGET == TGT_SHIVM) ? 4 : 8;
}

int s2_long_size(void) {
  if (G_TARGET == TGT_WIN_X64) return 4;
  if (G_TARGET == TGT_WASM32 || G_TARGET == TGT_SHIVM) return G_WASM_LONG64 ? 8 : 4;
  return 8;
}

static unsigned char S2_ERR_SCRATCH[4096];
static char          S2_ERR_EMPTY[1];

#ifdef S2_EMBEDDED
/* One in-process compile gets 64 MiB, block headers included. The last 1 MiB is
 * for the error path. A parser that unwinds after an error then still gets real
 * blocks, and not the shared scratch block. */
#define S2_MEM_CAP     ((s2_u64)67108864UL)
#define S2_MEM_RESERVE ((s2_u64)1048576UL)

static int s2_over_cap(s2_u64 total) {
  return total > (G_HAD_ERR ? S2_MEM_CAP : S2_MEM_CAP - S2_MEM_RESERVE);
}
#endif

void *s2_alloc(long sz) {
  S2AllocHdr *h;
  if (sz < 0 || sz > 0x20000000L) {
    s2_die("allocation size overflow");
    return NULL;
  }
  if (sz <= 0) sz = 1;
#ifdef S2_EMBEDDED
  if (s2_over_cap(G_ALLOC_TOTAL + (s2_u64)sizeof(S2AllocHdr) + (s2_u64)sz)) {
    s2_die("compiler memory limit exceeded");
    if (sz <= (long)sizeof(S2_ERR_SCRATCH)) {
      memset(S2_ERR_SCRATCH, 0, (size_t)sz);
      return (void *)S2_ERR_SCRATCH;
    }
    return NULL;
  }
#endif
  h = (S2AllocHdr *)calloc(1, sizeof(S2AllocHdr) + (size_t)sz);
  if (!h) {
    s2_die("out of memory");
    if (sz <= (long)sizeof(S2_ERR_SCRATCH)) {
      memset(S2_ERR_SCRATCH, 0, (size_t)sz);
      return (void *)S2_ERR_SCRATCH;
    }
    return NULL;
  }
  h->prev = NULL;
  h->next = G_ALLOC_HEAD;
  h->sz = (s2_u64)sz;
  if (G_ALLOC_HEAD) G_ALLOC_HEAD->prev = h;
  G_ALLOC_HEAD = h;
  G_ALLOC_TOTAL += (s2_u64)sizeof(S2AllocHdr) + (s2_u64)sz;
  return (void *)(h + 1);
}

void *s2_realloc(void *p, long sz) {
  S2AllocHdr *oh, *nh;
  s2_u64 old_sz;
  if (p == (void *)S2_ERR_SCRATCH || p == (void *)S2_ERR_EMPTY) return NULL;
  if (!p) {
    void *r = s2_alloc(sz);
    return (r == (void *)S2_ERR_SCRATCH) ? NULL : r;
  }
  if (sz < 0 || sz > 0x20000000L) {
    s2_die("allocation size overflow");
    return NULL;
  }
  if (sz <= 0) sz = 1;
  oh = ((S2AllocHdr *)p) - 1;
  old_sz = oh->sz;
#ifdef S2_EMBEDDED
  if (s2_over_cap(G_ALLOC_TOTAL - old_sz + (s2_u64)sz)) {
    s2_die("compiler memory limit exceeded");
    return NULL;
  }
#endif
  if (oh->prev) oh->prev->next = oh->next;
  else G_ALLOC_HEAD = oh->next;
  if (oh->next) oh->next->prev = oh->prev;
  nh = (S2AllocHdr *)realloc(oh, sizeof(S2AllocHdr) + (size_t)sz);
  if (!nh) {
    /* Re-link oh before dying so s2_free_all cleans it up cleanly */
    oh->prev = NULL;
    oh->next = G_ALLOC_HEAD;
    if (G_ALLOC_HEAD) G_ALLOC_HEAD->prev = oh;
    G_ALLOC_HEAD = oh;
    s2_die("out of memory");
    return NULL;
  }
  nh->prev = NULL;
  nh->next = G_ALLOC_HEAD;
  nh->sz = (s2_u64)sz;
  if (G_ALLOC_HEAD) G_ALLOC_HEAD->prev = nh;
  G_ALLOC_HEAD = nh;
  G_ALLOC_TOTAL = (G_ALLOC_TOTAL - old_sz) + (s2_u64)sz;
  return (void *)(nh + 1);
}

void s2_free(void *p) {
  S2AllocHdr *h;
  s2_u64 used;
  if (!p || p == (void *)S2_ERR_SCRATCH || p == (void *)S2_ERR_EMPTY) return;
  h = ((S2AllocHdr *)p) - 1;
  if (h->prev) h->prev->next = h->next;
  else G_ALLOC_HEAD = h->next;
  if (h->next) h->next->prev = h->prev;
  used = (s2_u64)sizeof(S2AllocHdr) + h->sz;
  if (G_ALLOC_TOTAL >= used) G_ALLOC_TOTAL -= used;
  else G_ALLOC_TOTAL = 0;
  free(h);
}

void s2_free_all(void) {
  S2AllocHdr *h = G_ALLOC_HEAD;
  while (h) {
    S2AllocHdr *nx = h->next;
    free(h);
    h = nx;
  }
  G_ALLOC_HEAD = NULL;
  G_ALLOC_TOTAL = 0;
}

void s2_reset_state(void) {
  s2_free_all();
  G_HAD_ERR = 0;
  G_WEAK_DEFS = 0;
  G_ERR_MSG[0] = '\0';
  G_INC_DEPTH = 0;
  G_ERR_FILE = NULL;
  G_ERR_LINE = 0;
  G_PACK_ALIGN = 0;
  G_PACK_SP = 0;
  G_NINC_DIRS = 0;
  G_NLIBS = 0;
  G_TOKS = NULL; G_NTOKS = 0; G_CTOKS = 0; G_POS = 0;
  G_GLOBS = NULL; G_NGLOBS = 0; G_CGLOBS = 0;
  G_FUNCS = NULL; G_NFUNCS = 0; G_CFUNCS = 0;
  G_CALL_SIGS = NULL; G_NCALL_SIGS = 0; G_CCALL_SIGS = 0;
  G_ARG_KINDS = NULL; G_NARG_KINDS = 0; G_CARG_KINDS = 0;
  buf_init(&G_TEXT);
  buf_init(&G_DATA);
  buf_init(&G_RODATA);
  G_BSS_LEN = 0;
  G_RELS = NULL; G_NRELS = 0; G_CRELS = 0;
  G_IMPS = NULL; G_NIMPS = 0; G_CIMPS = 0;
  G_ENTRY_OFF = 0;
  type_reset_tables();
  parse_reset();
  pp_init();
}

/* On failure both copies give `S2_ERR_EMPTY`, which s2_free() ignores. */
char *s2_strdup(const char *s) {
  long n;
  char *r;
  if (!s) return S2_ERR_EMPTY;
  n = (long)strlen(s);
  r = (char *)s2_alloc(n + 1);
  if (!r || r == (char *)S2_ERR_SCRATCH) return S2_ERR_EMPTY;
  memcpy(r, s, (size_t)n);
  r[n] = '\0';
  return r;
}

char *s2_strndup(const char *s, long n) {
  char *r;
  if (!s) return S2_ERR_EMPTY;
  if (n < 0) n = 0;
  r = (char *)s2_alloc(n + 1);
  if (!r || r == (char *)S2_ERR_SCRATCH) return S2_ERR_EMPTY;
  if (n > 0) memcpy(r, s, (size_t)n);
  r[n] = '\0';
  return r;
}

void s2_die(const char *msg) {
#ifdef S2_EMBEDDED
  if (!G_HAD_ERR) {
    G_HAD_ERR = 1;
    if (G_ERR_FILE && G_ERR_FILE[0]) {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: %s:%ld: error: %s", G_ERR_FILE, G_ERR_LINE, msg);
    } else if (G_ERR_LINE > 0) {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: line %ld: error: %s", G_ERR_LINE, msg);
    } else {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: error: %s", msg);
    }
  }
  if (G_NTOKS > 0) G_POS = G_NTOKS - 1;
  return;
#else
  if (G_ERR_FILE && G_ERR_FILE[0]) {
    fprintf(stderr, "stage2: %s:%ld: error: %s\n", G_ERR_FILE, G_ERR_LINE, msg);
  } else if (G_ERR_LINE > 0) {
    fprintf(stderr, "stage2: line %ld: error: %s\n", G_ERR_LINE, msg);
  } else {
    fprintf(stderr, "stage2: error: %s\n", msg);
  }
  exit(1);
#endif
}

void s2_die2(const char *a, const char *b) {
#ifdef S2_EMBEDDED
  if (!G_HAD_ERR) {
    G_HAD_ERR = 1;
    if (G_ERR_FILE && G_ERR_FILE[0]) {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: %s:%ld: error: %s%s", G_ERR_FILE, G_ERR_LINE, a, b);
    } else if (G_ERR_LINE > 0) {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: line %ld: error: %s%s", G_ERR_LINE, a, b);
    } else {
      snprintf(G_ERR_MSG, sizeof(G_ERR_MSG), "stage2: error: %s%s", a, b);
    }
  }
  if (G_NTOKS > 0) G_POS = G_NTOKS - 1;
  return;
#else
  if (G_ERR_FILE && G_ERR_FILE[0]) {
    fprintf(stderr, "stage2: %s:%ld: error: %s%s\n", G_ERR_FILE, G_ERR_LINE, a, b);
  } else if (G_ERR_LINE > 0) {
    fprintf(stderr, "stage2: line %ld: error: %s%s\n", G_ERR_LINE, a, b);
  } else {
    fprintf(stderr, "stage2: error: %s%s\n", a, b);
  }
  exit(1);
#endif
}

void s2_die_at(const char *file, long line, const char *msg) {
  G_ERR_FILE = (char *)file;
  G_ERR_LINE = line;
  s2_die(msg);
}

/* ---- Dynamic Buffers ----------------------------------------------------- */

void buf_init(S2Buf *b) {
  b->d = NULL; b->len = 0; b->cap = 0;
}

static void buf_grow(S2Buf *b, long need) {
  long nc;
  unsigned char *nd;
  if (G_HAD_ERR || need <= 0) return;
  if (need > 0x10000000L || b->len > 0x10000000L - need) {
    s2_die("buffer size overflow");
    return;
  }
  if (b->len + need <= b->cap) return;
  nc = b->cap ? b->cap : 256;
  while (nc < b->len + need) {
    if (nc > 0x08000000L) { nc = b->len + need; break; }
    nc = nc * 2;
  }
  nd = (unsigned char *)s2_realloc(b->d, nc);
  if (!nd) return;
  b->d = nd;
  b->cap = nc;
}

void buf_b(S2Buf *b, int v) {
  buf_grow(b, 1);
  if (G_HAD_ERR || !b->d || b->len >= b->cap) return;
  b->d[b->len++] = (unsigned char)(v & 255);
}

void buf_n(S2Buf *b, const void *p, long n) {
  if (n <= 0 || G_HAD_ERR) return;
  buf_grow(b, n);
  if (G_HAD_ERR || !b->d || b->len + n > b->cap) return;
  memcpy(b->d + b->len, p, (size_t)n);
  b->len += n;
}

void buf_s(S2Buf *b, const char *s) {
  buf_n(b, s, (long)strlen(s));
}

#ifndef S2_EMBEDDED
void buf_u16(S2Buf *b, unsigned long v) {
  buf_b(b, (int)(v & 255UL));
  buf_b(b, (int)((v >> 8) & 255UL));
}
#endif

void buf_u32(S2Buf *b, unsigned long v) {
  buf_b(b, (int)(v & 255UL));
  buf_b(b, (int)((v >> 8) & 255UL));
  buf_b(b, (int)((v >> 16) & 255UL));
  buf_b(b, (int)((v >> 24) & 255UL));
}

void buf_u64(S2Buf *b, s2_u64 v) {
  buf_u32(b, (unsigned long)(v & (s2_u64)0xFFFFFFFFUL));
  buf_u32(b, (unsigned long)((v >> 32) & (s2_u64)0xFFFFFFFFUL));
}

#ifndef S2_EMBEDDED
void buf_be32(S2Buf *b, unsigned long v) {
  buf_b(b, (int)((v >> 24) & 255UL));
  buf_b(b, (int)((v >> 16) & 255UL));
  buf_b(b, (int)((v >> 8) & 255UL));
  buf_b(b, (int)(v & 255UL));
}

void buf_be64(S2Buf *b, s2_u64 v) {
  buf_be32(b, (unsigned long)((v >> 32) & (s2_u64)0xFFFFFFFFUL));
  buf_be32(b, (unsigned long)(v & (s2_u64)0xFFFFFFFFUL));
}
#endif

void buf_zero(S2Buf *b, long n) {
  if (n <= 0 || G_HAD_ERR) return;
  buf_grow(b, n);
  if (G_HAD_ERR || !b->d || b->len + n > b->cap) return;
  memset(b->d + b->len, 0, (size_t)n);
  b->len += n;
}

void buf_align(S2Buf *b, long al) {
  if (al <= 1) return;
  {
    long rem = b->len % al;
    if (rem != 0) buf_zero(b, al - rem);
  }
}

#ifndef S2_EMBEDDED
void patch_u32(S2Buf *b, long off, unsigned long v) {
  b->d[off + 0] = (unsigned char)(v & 255UL);
  b->d[off + 1] = (unsigned char)((v >> 8) & 255UL);
  b->d[off + 2] = (unsigned char)((v >> 16) & 255UL);
  b->d[off + 3] = (unsigned char)((v >> 24) & 255UL);
}

void patch_u64(S2Buf *b, long off, s2_u64 v) {
  patch_u32(b, off, (unsigned long)(v & (s2_u64)0xFFFFFFFFUL));
  patch_u32(b, off + 4, (unsigned long)((v >> 32) & (s2_u64)0xFFFFFFFFUL));
}
#endif

/* ---- File I/O ------------------------------------------------------------ */

#ifndef S2_EMBEDDED
char *s2_read_file(const char *path, long *out_len) {
  FILE *f = fopen(path, "rb");
  long sz;
  char *buf;
  size_t got;
  if (!f) s2_die2("cannot open input file: ", path);
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); s2_die2("seek failed: ", path); }
  sz = ftell(f);
  if (sz < 0) sz = 0;
  fseek(f, 0, SEEK_SET);
  buf = (char *)s2_alloc(sz + 1);
  if (sz > 0) {
    got = fread(buf, 1, (size_t)sz, f);
    buf[got] = '\0';
    *out_len = (long)got;
  } else {
    buf[0] = '\0';
    *out_len = 0;
  }
  fclose(f);
  return buf;
}

void s2_write_file(const char *path, const unsigned char *data, long len, int exec_mode) {
  FILE *f = fopen(path, "wb");
  if (!f) s2_die2("cannot write output file: ", path);
  if (len > 0 && fwrite(data, 1, (size_t)len, f) != (size_t)len) {
    fclose(f);
    s2_die2("write failed: ", path);
  }
  fclose(f);
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  if (exec_mode) chmod(path, 0755);
#else
  (void)exec_mode;
#endif
}
#endif

/* ---- Relocations & Dynamic Imports --------------------------------------- */

/* A `static` name ends with its translation unit. Code already refers to the
 * global by index, so an empty name hides it from the next translation unit
 * and from the built-in runtime. A `static` prototype without a definition keeps
 * its name for an error message, and `tu_ended` hides it. */
void s2_hide_tu_statics(void) {
  long g;
  for (g = 0; g < G_NGLOBS; g++) {
    if (G_GLOBS[g].is_static && G_GLOBS[g].is_defined) G_GLOBS[g].name = S2_ERR_EMPTY;
    G_GLOBS[g].tu_ended = 1;
  }
}

void add_reloc(int sec, long off, int kind, int tsec, long sym_id, s2_i64 addend) {
  S2Reloc *r;
  if (G_HAD_ERR) return;
  if (G_NRELS >= G_CRELS) {
    long nc = G_CRELS ? G_CRELS * 2 : 1024;
    S2Reloc *np = (S2Reloc *)s2_realloc(G_RELS, nc * (long)sizeof(S2Reloc));
    if (!np) return;
    G_RELS = np;
    G_CRELS = nc;
  }
  r = &G_RELS[G_NRELS++];
  r->sec = sec; r->off = off; r->kind = kind;
  r->tsec = tsec; r->sym_id = sym_id; r->addend = addend;
}

#ifndef S2_EMBEDDED
long s2_ensure_extern_func(const char *name) {
  long gid = find_global(name);
  if (gid < 0) gid = add_global(name, ty_func(S2T_INT), 0, 1);
  return get_or_add_import(gid);
}
#endif

long get_or_add_import(long gid) {
  S2Global *g = &G_GLOBS[gid];
  long idx;
  S2Import *imp;
  if (g->imp_idx >= 0) return g->imp_idx;
  if (G_NIMPS >= G_CIMPS) {
    long nc = G_CIMPS ? G_CIMPS * 2 : 128;
    S2Import *np = (S2Import *)s2_realloc(G_IMPS, nc * (long)sizeof(S2Import));
    if (!np) return 0;
    G_IMPS = np;
    G_CIMPS = nc;
  }
  idx = G_NIMPS++;
  imp = &G_IMPS[idx];
  memset(imp, 0, sizeof(S2Import));
  imp->name = g->name;
  imp->is_func = g->is_func;
  imp->gid = gid;
  imp->thunk_off = -1;
  g->imp_idx = (int)idx;
  return idx;
}

/* Reachability BFS from main + data relocations: dead static inline helpers
 * are never emitted and never pull unused external DLL/libc imports! */
void collect_imports(void) {
  long *queue;
  long qhead = 0, qtail = 0;
  long main_gid, fi, oi, ri;

  for (fi = 0; fi < G_NFUNCS; fi++) {
    G_FUNCS[fi].reachable = 0;
  }
  /* A module with data only has no functions. It still needs the imports of its
   * data relocations, so an empty queue is an error only when functions exist. */
  queue = (G_NFUNCS > 0) ? (long *)s2_alloc(G_NFUNCS * (long)sizeof(long)) : NULL;
  if (G_HAD_ERR || (G_NFUNCS > 0 && !queue)) {
    s2_free(queue);
    return;
  }

  main_gid = find_global("main");
  if (main_gid >= 0 && G_GLOBS[main_gid].is_defined &&
      G_GLOBS[main_gid].fn_idx >= 0 && G_GLOBS[main_gid].fn_idx < G_NFUNCS) {
    long mfi = G_GLOBS[main_gid].fn_idx;
    G_FUNCS[mfi].reachable = 1;
    queue[qtail++] = mfi;
  }
  if (G_TARGET == TGT_WASM32) {
    if (G_REACTOR) {
      /* Reactor exports all defined non-static C functions with <= 8 params (no leading '_' / 'memory') */
      for (fi = 0; fi < G_NFUNCS; fi++) {
        S2Global *g = &G_GLOBS[G_FUNCS[fi].gid];
        if (!G_FUNCS[fi].is_rt && !g->is_static && !G_FUNCS[fi].is_vararg &&
            G_FUNCS[fi].nparams >= 0 && G_FUNCS[fi].nparams <= 8 &&
            G_FUNCS[fi].name && G_FUNCS[fi].name[0] != '_' &&
            strcmp(G_FUNCS[fi].name, "memory") != 0 &&
            !G_FUNCS[fi].reachable) {
          G_FUNCS[fi].reachable = 1;
          queue[qtail++] = fi;
        }
      }
    } else {
      long sgid = find_global("__s2_wasi_start");
      if (sgid >= 0 && G_GLOBS[sgid].is_defined &&
          G_GLOBS[sgid].fn_idx >= 0 && G_GLOBS[sgid].fn_idx < G_NFUNCS &&
          !G_FUNCS[G_GLOBS[sgid].fn_idx].reachable) {
        long sfi = G_GLOBS[sgid].fn_idx;
        G_FUNCS[sfi].reachable = 1;
        queue[qtail++] = sfi;
      }
    }
  } else if (G_TARGET == TGT_SHIVM) {
    long sgid = find_global("__s2_shivm_start");
    if (sgid >= 0 && G_GLOBS[sgid].is_defined &&
        G_GLOBS[sgid].fn_idx >= 0 && G_GLOBS[sgid].fn_idx < G_NFUNCS &&
        !G_FUNCS[G_GLOBS[sgid].fn_idx].reachable) {
      long sfi = G_GLOBS[sgid].fn_idx;
      G_FUNCS[sfi].reachable = 1;
      queue[qtail++] = sfi;
    }
  }

  for (ri = 0; ri < G_NRELS; ri++) {
    if (G_RELS[ri].tsec == RT_GLOB) {
      long gid = G_RELS[ri].sym_id;
      if (gid >= 0 && gid < G_NGLOBS) {
        S2Global *g = &G_GLOBS[gid];
        if (!g->is_defined) {
          if (G_STATIC) s2_die2("undefined symbol in static build: ", g->name);
          get_or_add_import(gid);
        } else if (g->is_func && g->fn_idx >= 0 && g->fn_idx < G_NFUNCS &&
                   !G_FUNCS[g->fn_idx].reachable) {
          G_FUNCS[g->fn_idx].reachable = 1;
          queue[qtail++] = g->fn_idx;
        }
      }
    }
  }

  while (qhead < qtail) {
    S2Func *fn = &G_FUNCS[queue[qhead++]];
    for (oi = 0; oi < fn->nops; oi++) {
      S2Op *o = &fn->ops[oi];
      if (o->op == IR_CALL || o->op == IR_LEA_FUNC || o->op == IR_LEA_GLOBAL) {
        long gid = (long)o->a;
        if (gid >= 0 && gid < G_NGLOBS) {
          S2Global *g = &G_GLOBS[gid];
          if (!g->is_defined) {
            if (G_STATIC) s2_die2("undefined symbol in static build: ", g->name);
            get_or_add_import(gid);
          } else if (g->is_func && g->fn_idx >= 0 && g->fn_idx < G_NFUNCS &&
                     !G_FUNCS[g->fn_idx].reachable) {
            G_FUNCS[g->fn_idx].reachable = 1;
            queue[qtail++] = g->fn_idx;
          }
        }
      } else if (G_TARGET == TGT_SHIVM) {
        /* Mark soft-float runtime helpers reachable when float/double IR ops are used */
        const char *need[4];
        int nneed = 0, ni;
        if (o->op == IR_BINOP && (o->b == TY_FLOAT || o->b == TY_DOUBLE)) {
          if (o->b == TY_FLOAT) { need[nneed++] = "__s2_f32_to_f64"; need[nneed++] = "__s2_f64_to_f32"; }
          if (o->a == '+') need[nneed++] = "__s2_f64_add";
          else if (o->a == '-') need[nneed++] = "__s2_f64_sub";
          else if (o->a == '*') need[nneed++] = "__s2_f64_mul";
          else if (o->a == '/') need[nneed++] = "__s2_f64_div";
          else need[nneed++] = "__s2_f64_cmp";
        } else if (o->op == IR_CAST &&
                   (o->a == TY_FLOAT || o->a == TY_DOUBLE || o->b == TY_FLOAT || o->b == TY_DOUBLE)) {
          int from = (int)o->a, to = (int)o->b;
          if (from == TY_FLOAT) need[nneed++] = "__s2_f32_to_f64";
          if (to == TY_FLOAT) need[nneed++] = "__s2_f64_to_f32";
          if (to == TY_BOOL && (from == TY_FLOAT || from == TY_DOUBLE)) need[nneed++] = "__s2_f64_cmp";
          else if ((from != TY_FLOAT && from != TY_DOUBLE) && (to == TY_FLOAT || to == TY_DOUBLE)) {
            int isu = (from == TY_BOOL || from == TY_UCHAR || from == TY_USHORT || from == TY_UINT ||
                       from == TY_ULONG || from == TY_PTR || from == TY_ARRAY || from == TY_FUNC);
            need[nneed++] = isu ? "__s2_u64_to_f64" : "__s2_i64_to_f64";
          } else if ((from == TY_FLOAT || from == TY_DOUBLE) && (to != TY_FLOAT && to != TY_DOUBLE && to != TY_VOID)) {
            need[nneed++] = (to == TY_ULONG) ? "__s2_f64_to_u64" : "__s2_f64_to_i64";
          }
        } else if ((o->op == IR_UNOP && o->a == UOP_LNOT && (o->b == TY_FLOAT || o->b == TY_DOUBLE)) ||
                   ((o->op == IR_JZ || o->op == IR_JNZ) && (o->b == TY_FLOAT || o->b == TY_DOUBLE))) {
          if (o->b == TY_FLOAT) need[nneed++] = "__s2_f32_to_f64";
          need[nneed++] = "__s2_f64_cmp";
        }
        for (ni = 0; ni < nneed; ni++) {
          long hgid = find_global(need[ni]);
          if (hgid >= 0 && G_GLOBS[hgid].is_defined && G_GLOBS[hgid].fn_idx >= 0 &&
              G_GLOBS[hgid].fn_idx < G_NFUNCS && !G_FUNCS[G_GLOBS[hgid].fn_idx].reachable) {
            G_FUNCS[G_GLOBS[hgid].fn_idx].reachable = 1;
            queue[qtail++] = G_GLOBS[hgid].fn_idx;
          }
        }
      }
    }
  }

  if (queue) s2_free(queue);
}

/* ---- CLI Driver ---------------------------------------------------------- */

#ifndef S2_EMBEDDED
static int parse_target_name(const char *s) {
  if (strcmp(s, "linux-x86_64") == 0 || strcmp(s, "linux-x64") == 0) return TGT_LINUX_X64;
  if (strcmp(s, "linux-arm64") == 0 || strcmp(s, "linux-aarch64") == 0) return TGT_LINUX_ARM64;
  if (strcmp(s, "macos-arm64") == 0 || strcmp(s, "darwin-arm64") == 0) return TGT_MACOS_ARM64;
  if (strcmp(s, "windows-x86_64") == 0 || strcmp(s, "win64") == 0) return TGT_WIN_X64;
  if (strcmp(s, "wasm32") == 0 || strcmp(s, "wasm32-wasi") == 0) return TGT_WASM32;
  if (strcmp(s, "shivm") == 0 || strcmp(s, "shivm0") == 0) return TGT_SHIVM;
  s2_die2("unsupported target (use linux-x86_64, linux-arm64, macos-arm64, windows-x86_64, wasm32, shivm): ", s);
  return TGT_LINUX_X64;
}

static int default_host_target(void) {
#if defined(__wasm__)
  return TGT_WASM32;
#elif defined(__shivm__)
  return TGT_SHIVM;
#elif defined(_WIN32)
  return TGT_WIN_X64;
#elif defined(__APPLE__)
  return TGT_MACOS_ARM64;
#elif defined(__aarch64__)
  return TGT_LINUX_ARM64;
#else
  return TGT_LINUX_X64;
#endif
}

static const char *target_name_str(int t) {
  if (t == TGT_LINUX_ARM64) return "linux-arm64";
  if (t == TGT_MACOS_ARM64) return "macos-arm64";
  if (t == TGT_WIN_X64)     return "windows-x86_64";
  if (t == TGT_WASM32)      return "wasm32";
  if (t == TGT_SHIVM)       return "shivm";
  return "linux-x86_64";
}

int main(int argc, char **argv) {
  char *inputs[128];
  int ninputs = 0;
  char *defines[128];
  int ndefines = 0;
  char *undefs[64];
  int nundefs = 0;
  const char *out_path = NULL;
  int i;

  G_TARGET = default_host_target();
  G_STATIC = 0;
  G_REACTOR = 0;
  G_WASM_LONG64 = 0;
  buf_init(&G_TEXT);
  buf_init(&G_DATA);
  buf_init(&G_RODATA);

  for (i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (strcmp(a, "--version") == 0 || strcmp(a, "-v") == 0) {
      printf("shimu-stage2 0.4.0 (clean-room C99 subset compiler; host=%s; targets=linux-x86_64,linux-arm64,macos-arm64,windows-x86_64,wasm32,shivm)\n",
             target_name_str(default_host_target()));
      return 0;
    } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
      printf("Usage: stage2 [options] file.c ... -o out\n");
      printf("  --target <t>    linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64 | wasm32 | shivm\n");
      printf("  --reactor       Freestanding zero-import wasm32 reactor module\n");
      printf("  --long64        Use 64-bit long with 32-bit pointers on wasm32\n");
      printf("  --static        Emit static syscall ELF64 (Linux only)\n");
      printf("  -o <file>       Output executable path\n");
      printf("  -I <dir>        Add header search directory\n");
      printf("  -D <name[=val]> Define preprocessor macro\n");
      printf("  -U <name>       Undefine preprocessor macro\n");
      printf("  -l <lib>        Add DT_NEEDED shared library (Linux)\n");
      return 0;
    } else if (strcmp(a, "-o") == 0 && i + 1 < argc) {
      out_path = argv[++i];
    } else if (strncmp(a, "-o", 2) == 0 && a[2]) {
      out_path = a + 2;
    } else if (strcmp(a, "--target") == 0 && i + 1 < argc) {
      G_TARGET = parse_target_name(argv[++i]);
    } else if (strncmp(a, "--target=", 9) == 0) {
      G_TARGET = parse_target_name(a + 9);
    } else if (strcmp(a, "--reactor") == 0) {
      G_REACTOR = 1;
    } else if (strcmp(a, "--long64") == 0) {
      G_WASM_LONG64 = 1;
    } else if (strcmp(a, "--static") == 0 || strcmp(a, "-static") == 0) {
      G_STATIC = 1;
    } else if (strcmp(a, "-I") == 0 && i + 1 < argc) {
      if (G_NINC_DIRS < 64) G_INC_DIRS[G_NINC_DIRS++] = s2_strdup(argv[++i]);
    } else if (strncmp(a, "-I", 2) == 0 && a[2]) {
      if (G_NINC_DIRS < 64) G_INC_DIRS[G_NINC_DIRS++] = s2_strdup(a + 2);
    } else if (strcmp(a, "-isystem") == 0 && i + 1 < argc) {
      if (G_NINC_DIRS < 64) G_INC_DIRS[G_NINC_DIRS++] = s2_strdup(argv[++i]);
    } else if (strcmp(a, "-D") == 0 && i + 1 < argc) {
      if (ndefines < 128) defines[ndefines++] = argv[++i];
    } else if (strncmp(a, "-D", 2) == 0 && a[2]) {
      if (ndefines < 128) defines[ndefines++] = (char *)(a + 2);
    } else if (strcmp(a, "-U") == 0 && i + 1 < argc) {
      if (nundefs < 64) undefs[nundefs++] = argv[++i];
    } else if (strncmp(a, "-U", 2) == 0 && a[2]) {
      if (nundefs < 64) undefs[nundefs++] = (char *)(a + 2);
    } else if (strcmp(a, "-l") == 0 && i + 1 < argc) {
      if (G_NLIBS < 32) G_LIBS[G_NLIBS++] = s2_strdup(argv[++i]);
    } else if (strncmp(a, "-l", 2) == 0 && a[2]) {
      if (G_NLIBS < 32) G_LIBS[G_NLIBS++] = s2_strdup(a + 2);
    } else if (strcmp(a, "-L") == 0 && i + 1 < argc) {
      i++; /* ignore library search path */
    } else if (a[0] == '-') {
      /* Absorb standard GCC flags cleanly (-O*, -std=*, -W*, -f*, -g, -pipe, -pthread, etc.) */
      continue;
    } else {
      if (ninputs < 128) inputs[ninputs++] = argv[i];
    }
  }

  if (ninputs == 0) s2_die("no input files");
  if (!out_path) {
    if (G_TARGET == TGT_WIN_X64) out_path = "a.exe";
    else if (G_TARGET == TGT_WASM32) out_path = "a.wasm";
    else if (G_TARGET == TGT_SHIVM) out_path = "a.svm";
    else out_path = "a.out";
  }

  type_init();
  pp_init();

  /* Preprocess, lex, and parse each input translation unit into unified IR.
   * Each unit starts with the target macros, -D and -U only. Macros, pack state,
   * tags, typedefs and `static` names of one unit are not visible in the next. */
  for (i = 0; i < ninputs; i++) {
    S2Buf pp_out;
    int j;
    if (i > 0) {
      pp_reset_macros();
      type_reset_tu();
      G_PACK_ALIGN = 0;
      G_PACK_SP = 0;
    }
    pp_define_target_macros();
    for (j = 0; j < ndefines; j++) pp_define_cli(defines[j]);
    for (j = 0; j < nundefs; j++) pp_undef_cli(undefs[j]);
    buf_init(&pp_out);
    pp_process_file(inputs[i], &pp_out);
    lex_reset();
    lex_all((const char *)pp_out.d, pp_out.len, inputs[i]);
    parse_translation_unit();
    s2_hide_tu_statics();
  }

  if (G_TARGET == TGT_WASM32) s2_load_wasm_rt();
  else if (G_TARGET == TGT_SHIVM) s2_load_shivm_rt();

  /* Emit target machine code + executable container */
  if (G_TARGET == TGT_WASM32) {
    write_wasm32(out_path);
  } else if (G_TARGET == TGT_SHIVM) {
    write_shivm(out_path);
  } else if (G_TARGET == TGT_LINUX_X64 || G_TARGET == TGT_WIN_X64) {
    emit_x64_all();
    if (G_TARGET == TGT_LINUX_X64) write_elf64(out_path);
    else write_pe64(out_path);
  } else if (G_TARGET == TGT_LINUX_ARM64 || G_TARGET == TGT_MACOS_ARM64) {
    emit_arm64_all();
    if (G_TARGET == TGT_LINUX_ARM64) write_elf64(out_path);
    else write_macho64(out_path);
  } else {
    s2_die("unsupported target");
  }

  return 0;
}
#endif
