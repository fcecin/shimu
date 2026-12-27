/* ============================================================================
 * base/cc/stage2/s2_main.c — Arena Allocator, Buffers, Relocs & CLI Driver
 * ============================================================================ */

#include "s2.h"
#ifndef _WIN32
#include <sys/stat.h>
#endif

/* ---- Shared Global Definitions ------------------------------------------- */

int   G_TARGET = TGT_LINUX_X64;
int   G_STATIC = 0;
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

/* ---- Memory & Error Helpers ---------------------------------------------- */

void *s2_alloc(long sz) {
  void *p;
  if (sz <= 0) sz = 1;
  p = calloc(1, (size_t)sz);
  if (!p) s2_die("out of memory");
  return p;
}

void *s2_realloc(void *p, long sz) {
  void *q;
  if (sz <= 0) sz = 1;
  q = realloc(p, (size_t)sz);
  if (!q) s2_die("out of memory");
  return q;
}

char *s2_strdup(const char *s) {
  long n = (long)strlen(s);
  char *r = (char *)s2_alloc(n + 1);
  memcpy(r, s, (size_t)n);
  r[n] = '\0';
  return r;
}

char *s2_strndup(const char *s, long n) {
  char *r;
  if (n < 0) n = 0;
  r = (char *)s2_alloc(n + 1);
  if (n > 0) memcpy(r, s, (size_t)n);
  r[n] = '\0';
  return r;
}

void s2_die(const char *msg) {
  if (G_ERR_FILE && G_ERR_FILE[0]) {
    fprintf(stderr, "stage2: %s:%ld: error: %s\n", G_ERR_FILE, G_ERR_LINE, msg);
  } else if (G_ERR_LINE > 0) {
    fprintf(stderr, "stage2: line %ld: error: %s\n", G_ERR_LINE, msg);
  } else {
    fprintf(stderr, "stage2: error: %s\n", msg);
  }
  exit(1);
}

void s2_die2(const char *a, const char *b) {
  if (G_ERR_FILE && G_ERR_FILE[0]) {
    fprintf(stderr, "stage2: %s:%ld: error: %s%s\n", G_ERR_FILE, G_ERR_LINE, a, b);
  } else if (G_ERR_LINE > 0) {
    fprintf(stderr, "stage2: line %ld: error: %s%s\n", G_ERR_LINE, a, b);
  } else {
    fprintf(stderr, "stage2: error: %s%s\n", a, b);
  }
  exit(1);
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
  if (b->len + need <= b->cap) return;
  if (b->cap == 0) b->cap = 256;
  while (b->cap < b->len + need) b->cap = b->cap * 2;
  b->d = (unsigned char *)s2_realloc(b->d, b->cap);
}

void buf_b(S2Buf *b, int v) {
  buf_grow(b, 1);
  b->d[b->len++] = (unsigned char)(v & 255);
}

void buf_n(S2Buf *b, const void *p, long n) {
  if (n <= 0) return;
  buf_grow(b, n);
  memcpy(b->d + b->len, p, (size_t)n);
  b->len += n;
}

void buf_s(S2Buf *b, const char *s) {
  buf_n(b, s, (long)strlen(s));
}

void buf_u16(S2Buf *b, unsigned long v) {
  buf_b(b, (int)(v & 255UL));
  buf_b(b, (int)((v >> 8) & 255UL));
}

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

void buf_zero(S2Buf *b, long n) {
  if (n <= 0) return;
  buf_grow(b, n);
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

/* ---- File I/O ------------------------------------------------------------ */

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
#ifndef _WIN32
  if (exec_mode) chmod(path, 0755);
#else
  (void)exec_mode;
#endif
}

/* ---- Relocations & Dynamic Imports --------------------------------------- */

void add_reloc(int sec, long off, int kind, int tsec, long sym_id, s2_i64 addend) {
  S2Reloc *r;
  if (G_NRELS >= G_CRELS) {
    G_CRELS = G_CRELS ? G_CRELS * 2 : 1024;
    G_RELS = (S2Reloc *)s2_realloc(G_RELS, G_CRELS * (long)sizeof(S2Reloc));
  }
  r = &G_RELS[G_NRELS++];
  r->sec = sec; r->off = off; r->kind = kind;
  r->tsec = tsec; r->sym_id = sym_id; r->addend = addend;
}

long s2_ensure_extern_func(const char *name) {
  long gid = find_global(name);
  if (gid < 0) gid = add_global(name, ty_func(S2T_INT), 0, 1);
  return get_or_add_import(gid);
}

long get_or_add_import(long gid) {
  S2Global *g = &G_GLOBS[gid];
  long idx;
  S2Import *imp;
  if (g->imp_idx >= 0) return g->imp_idx;
  if (G_NIMPS >= G_CIMPS) {
    G_CIMPS = G_CIMPS ? G_CIMPS * 2 : 128;
    G_IMPS = (S2Import *)s2_realloc(G_IMPS, G_CIMPS * (long)sizeof(S2Import));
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
  queue = (G_NFUNCS > 0) ? (long *)s2_alloc(G_NFUNCS * (long)sizeof(long)) : NULL;

  main_gid = find_global("main");
  if (main_gid >= 0 && G_GLOBS[main_gid].is_defined &&
      G_GLOBS[main_gid].fn_idx >= 0 && G_GLOBS[main_gid].fn_idx < G_NFUNCS) {
    long mfi = G_GLOBS[main_gid].fn_idx;
    G_FUNCS[mfi].reachable = 1;
    queue[qtail++] = mfi;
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
      }
    }
  }

  if (queue) free(queue);
}

/* ---- CLI Driver ---------------------------------------------------------- */

static int parse_target_name(const char *s) {
  if (strcmp(s, "linux-x86_64") == 0 || strcmp(s, "linux-x64") == 0) return TGT_LINUX_X64;
  if (strcmp(s, "linux-arm64") == 0 || strcmp(s, "linux-aarch64") == 0) return TGT_LINUX_ARM64;
  if (strcmp(s, "macos-arm64") == 0 || strcmp(s, "darwin-arm64") == 0) return TGT_MACOS_ARM64;
  if (strcmp(s, "windows-x86_64") == 0 || strcmp(s, "win64") == 0) return TGT_WIN_X64;
  s2_die2("unsupported target (use linux-x86_64, linux-arm64, macos-arm64, windows-x86_64): ", s);
  return TGT_LINUX_X64;
}

static int default_host_target(void) {
#if defined(_WIN32)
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
  buf_init(&G_TEXT);
  buf_init(&G_DATA);
  buf_init(&G_RODATA);

  for (i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (strcmp(a, "--version") == 0 || strcmp(a, "-v") == 0) {
      printf("shimu-stage2 0.1.0 (clean-room C99 compiler; host=%s; targets=linux-x86_64,linux-arm64,macos-arm64,windows-x86_64)\n",
             target_name_str(default_host_target()));
      return 0;
    } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
      printf("Usage: stage2 [options] file.c ... -o out\n");
      printf("  --target <t>    linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64\n");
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
  if (!out_path) out_path = (G_TARGET == TGT_WIN_X64) ? "a.exe" : "a.out";

  type_init();
  pp_init();
  pp_define_target_macros();
  for (i = 0; i < ndefines; i++) pp_define_cli(defines[i]);
  for (i = 0; i < nundefs; i++) pp_undef_cli(undefs[i]);

  /* Preprocess, lex, and parse each input translation unit into unified IR */
  for (i = 0; i < ninputs; i++) {
    S2Buf pp_out;
    buf_init(&pp_out);
    pp_process_file(inputs[i], &pp_out);
    lex_reset();
    lex_all((const char *)pp_out.d, pp_out.len, inputs[i]);
    parse_translation_unit();
  }

  /* Emit target machine code + executable container */
  if (G_TARGET == TGT_LINUX_X64 || G_TARGET == TGT_WIN_X64) {
    emit_x64_all();
  } else {
    emit_arm64_all();
  }

  if (G_TARGET == TGT_LINUX_X64 || G_TARGET == TGT_LINUX_ARM64) {
    write_elf64(out_path);
  } else if (G_TARGET == TGT_MACOS_ARM64) {
    write_macho64(out_path);
  } else if (G_TARGET == TGT_WIN_X64) {
    write_pe64(out_path);
  }

  return 0;
}
