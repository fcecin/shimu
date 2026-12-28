/* ============================================================================
 * base/cc/stage2/s2_wasm.c — Clean-Room Stage-2 C99 -> WebAssembly (wasm32)
 *
 * Emits standalone WebAssembly 1.0 + saturating-trunc/bulk-memory (.wasm)
 * directly from Stage-2's 28-opcode stack-machine IR with zero LLVM/Zig/ld:
 *
 *   1. Freestanding Zero-Import Reactor (--target wasm32 --reactor):
 *      - ZERO imports (100% compatible with ~/spell c-wasm.spell & wasm_vm.c)
 *      - Exports `memory` (max 256 pages / 16 MiB) + all defined non-static
 *        C functions with natural WASM ABI wrappers (i32/i64/f32/f64)
 *      - Zero-byte .bss (e.g. `int fb[1048576]` costs 0 bytes in the .wasm!)
 *
 *   2. WASI Preview 1 CLI Executable (--target wasm32 / wasm32-wasi):
 *      - Imports only used `wasi_snapshot_preview1` primitives
 *      - Exports `memory`, `_start` (invokes `__s2_wasi_start` or `main`) and
 *        the non-static C functions that the program can reach
 *      - Unbounded linear memory growth for self-hosting `stage2.wasm`
 *
 * Strict portable C89 (zero literal double-dash-gt sequences for HTML5 safety).
 * ============================================================================ */

#include "s2.h"

/* ---- WASM Binary Encoding Helpers ---------------------------------------- */

static void w_uleb(S2Buf *b, s2_u64 v) {
  do {
    int byte = (int)(v & (s2_u64)0x7F);
    v >>= 7;
    if (v != 0) byte |= 0x80;
    buf_b(b, byte);
  } while (v != 0);
}

static void w_sleb(S2Buf *b, s2_i64 v) {
  int more = 1;
  while (more) {
    int byte = (int)(v & (s2_i64)0x7F);
    v >>= 7;
    if ((v == 0 && (byte & 0x40) == 0) || (v == -1 && (byte & 0x40) != 0)) {
      more = 0;
    } else {
      byte |= 0x80;
    }
    buf_b(b, byte);
  }
}

static void w_str(S2Buf *b, const char *s) {
  long n = (long)strlen(s);
  w_uleb(b, (s2_u64)n);
  buf_n(b, s, n);
}

static void w_sec(S2Buf *mod, int id, S2Buf *body) {
  buf_b(mod, id);
  w_uleb(mod, (s2_u64)body->len);
  buf_n(mod, body->d, body->len);
}

static void w_i32_c(S2Buf *b, s2_i64 v) {
  /* Sign-extend 32-bit value to s2_i64 before SLEB128 encoding */
  s2_i64 sv = (s2_i64)(int)(v & (s2_i64)0xFFFFFFFFL);
  buf_b(b, 0x41);
  w_sleb(b, sv);
}

static void w_i64_c(S2Buf *b, s2_i64 v) {
  buf_b(b, 0x42);
  w_sleb(b, v);
}

static void s2w_lget(S2Buf *b, long idx) { buf_b(b, 0x20); w_uleb(b, (s2_u64)idx); }
static void s2w_lset(S2Buf *b, long idx) { buf_b(b, 0x21); w_uleb(b, (s2_u64)idx); }
static void s2w_gget(S2Buf *b, long idx) { buf_b(b, 0x23); w_uleb(b, (s2_u64)idx); }
static void s2w_gset(S2Buf *b, long idx) { buf_b(b, 0x24); w_uleb(b, (s2_u64)idx); }

static void w_memop(S2Buf *b, int op, long off) {
  buf_b(b, op);
  buf_b(b, 0); /* align=0 (byte-aligned safe for #pragma pack(1)) */
  w_uleb(b, (s2_u64)off);
}

/* ---- WASI Preview 1 Intrinsic Table -------------------------------------- */

#define W_LOC_FP   0
#define W_LOC_PC   1
#define W_LOC_TMPI 2
#define W_LOC_V0   3
#define W_LOC_V1   4
#define W_LOC_T64  5
#define W_LOC_S0   6

typedef struct S2WasiSpec {
  const char *c_name;
  const char *wasi_name;
  int         nparams;
  const char *ptypes; /* 'i'=i32, 'I'=i64 */
  int         has_ret; /* 1=i32, 0=void */
} S2WasiSpec;

static const S2WasiSpec WASI_SPECS[] = {
  { "__wasi_proc_exit",          "proc_exit",          1, "i",         0 },
  { "__wasi_fd_write",           "fd_write",           4, "iiii",      1 },
  { "__wasi_fd_read",            "fd_read",            4, "iiii",      1 },
  { "__wasi_fd_close",           "fd_close",           1, "i",         1 },
  { "__wasi_fd_seek",            "fd_seek",            4, "iIii",      1 },
  { "__wasi_path_open",          "path_open",          9, "iiiiiIIii", 1 },
  { "__wasi_args_sizes_get",     "args_sizes_get",     2, "ii",        1 },
  { "__wasi_args_get",           "args_get",           2, "ii",        1 },
  { "__wasi_fd_prestat_get",     "fd_prestat_get",     2, "ii",        1 },
  { "__wasi_fd_prestat_dir_name","fd_prestat_dir_name",3, "iii",       1 },
  { "__wasi_clock_time_get",     "clock_time_get",     3, "iIi",       1 },
  { NULL, NULL, 0, NULL, 0 }
};

static int wasm_find_wasi_spec(const char *nm) {
  int i;
  for (i = 0; WASI_SPECS[i].c_name != NULL; i++) {
    if (strcmp(WASI_SPECS[i].c_name, nm) == 0) return i;
  }
  return -1;
}

static int wasm_is_builtin_intrinsic(const char *nm) {
  return strcmp(nm, "__wasm_memory_size") == 0 ||
         strcmp(nm, "__wasm_memory_grow") == 0 ||
         strcmp(nm, "__wasm_heap_base") == 0 ||
         strcmp(nm, "__wasm_fabs") == 0 ||
         strcmp(nm, "__wasm_ceil") == 0 ||
         strcmp(nm, "__wasm_floor") == 0 ||
         strcmp(nm, "__wasm_trunc") == 0 ||
         strcmp(nm, "__wasm_sqrt") == 0;
}

/* ---- Module-Wide Layout & Symbol Context --------------------------------- */

typedef struct S2WasmMod {
  long  stack_top;
  long  ro_base;
  long  da_base;
  long  bss_base;
  long  heap_base;
  long  init_pages;

  /* WASI imports actually referenced (indices into WASI_SPECS) */
  int   wasi_used[16];
  int   nwasi;
  /* Map WASI_SPECS idx -> raw imported wasm func index (-1 if unused) */
  int   wasi_raw_fidx[16];
  /* Map WASI_SPECS idx -> internal ()->(i64) bridge wasm func index (-1 if unused) */
  int   wasi_bridge_fidx[16];

  /* Map fn_idx (0..G_NFUNCS-1) -> wasm func index (-1 if unreachable) */
  long *fn_widx;
  /* Map fn_idx (0..G_NFUNCS-1) -> funcref table slot (1..ntab, 0 if unreachable) */
  long *fn_tslot;
  long *tab_widx;
  long  ntab;

  /* Exportable C functions (indices into G_FUNCS) */
  long *exp_fn;
  long *exp_widx;
  long *exp_tidx;
  long  nexp;

  /* Type table (deduplicated) */
  S2Buf *types;
  long   ntypes;
  long   ctypes;
  long   type_internal; /* () -> (i64) */
  long   type_void;     /* () -> () */
} S2WasmMod;

static long wm_intern_type(S2WasmMod *m, const unsigned char *sig, long len) {
  long i;
  if (G_HAD_ERR) return 0; /* `sig` and an entry can have no bytes after an error */
  for (i = 0; i < m->ntypes; i++) {
    if (m->types[i].len == len && memcmp(m->types[i].d, sig, (size_t)len) == 0) {
      return i;
    }
  }
  if (m->ntypes >= m->ctypes) {
    long nc = m->ctypes ? m->ctypes * 2 : 32;
    S2Buf *np = (S2Buf *)s2_realloc(m->types, nc * (long)sizeof(S2Buf));
    if (!np) return 0;
    m->types = np;
    m->ctypes = nc;
  }
  buf_init(&m->types[m->ntypes]);
  buf_n(&m->types[m->ntypes], sig, len);
  return m->ntypes++;
}

static long wm_type_from_str(S2WasmMod *m, const char *ptypes, int nparams, int ret_valtype) {
  S2Buf sb;
  int i;
  buf_init(&sb);
  buf_b(&sb, 0x60);
  w_uleb(&sb, (s2_u64)nparams);
  for (i = 0; i < nparams; i++) {
    char c = ptypes[i];
    if (c == 'I') buf_b(&sb, 0x7E);
    else if (c == 'f') buf_b(&sb, 0x7D);
    else if (c == 'd') buf_b(&sb, 0x7C);
    else buf_b(&sb, 0x7F);
  }
  if (ret_valtype == 0) {
    buf_b(&sb, 0);
  } else {
    buf_b(&sb, 1);
    buf_b(&sb, ret_valtype);
  }
  {
    long tid = wm_intern_type(m, sb.d, sb.len);
    s2_free(sb.d);
    return tid;
  }
}

/* ---- Canonical i64 Value Helpers ----------------------------------------- */

static int w_is_flt(int k) { return k == TY_FLOAT || k == TY_DOUBLE; }
static int w_is_u(int k) {
  return k == TY_BOOL || k == TY_UCHAR || k == TY_USHORT || k == TY_UINT ||
         k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}
static int w_is_64(int k) {
  return k == TY_LONG || k == TY_ULONG;
}

/* Canonicalize i64 value currently on top of WASM operand stack to type kind k */
static void w_canon_tos(S2Buf *b, int k) {
  switch (k) {
  case TY_BOOL:
    w_i64_c(b, 0);
    buf_b(b, 0x52); /* i64.ne */
    buf_b(b, 0xAD); /* i64.extend_i32_u */
    break;
  case TY_CHAR:
    w_i64_c(b, 56); buf_b(b, 0x86); /* i64.shl */
    w_i64_c(b, 56); buf_b(b, 0x87); /* i64.shr_s */
    break;
  case TY_UCHAR:
    w_i64_c(b, 0xFFL); buf_b(b, 0x83); /* i64.and */
    break;
  case TY_SHORT:
    w_i64_c(b, 48); buf_b(b, 0x86);
    w_i64_c(b, 48); buf_b(b, 0x87);
    break;
  case TY_USHORT:
    w_i64_c(b, 0xFFFFL); buf_b(b, 0x83);
    break;
  case TY_INT:
    buf_b(b, 0xA7); /* i32.wrap_i64 */
    buf_b(b, 0xAC); /* i64.extend_i32_s */
    break;
  case TY_UINT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:
  case TY_FLOAT:
    buf_b(b, 0xA7); /* i32.wrap_i64 */
    buf_b(b, 0xAD); /* i64.extend_i32_u */
    break;
  default:
    break;
  }
}

/* Emit load from i32 address already on top of WASM operand stack -> leaves canonical i64 on stack */
static void w_load_tos(S2Buf *b, int tyk) {
  switch (tyk) {
  case TY_BOOL:
  case TY_UCHAR:  w_memop(b, 0x31, 0); break; /* i64.load8_u */
  case TY_CHAR:   w_memop(b, 0x30, 0); break; /* i64.load8_s */
  case TY_USHORT: w_memop(b, 0x33, 0); break; /* i64.load16_u */
  case TY_SHORT:  w_memop(b, 0x32, 0); break; /* i64.load16_s */
  case TY_INT:    w_memop(b, 0x34, 0); break; /* i64.load32_s */
  case TY_UINT:
  case TY_FLOAT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:   w_memop(b, 0x35, 0); break; /* i64.load32_u */
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE: w_memop(b, 0x29, 0); break; /* i64.load */
  default:        buf_b(b, 0x1A); w_i64_c(b, 0); break;
  }
}

/* Emit store of i64 value in loc_val into i32 address on stack (does NOT alter loc_val except TY_BOOL norm) */
static void w_store_val(S2Buf *b, long loc_addr_i64, int tyk) {
  if (tyk == TY_BOOL) {
    s2w_lget(b, W_LOC_V0);
    w_canon_tos(b, TY_BOOL);
    s2w_lset(b, W_LOC_V0);
  }
  s2w_lget(b, loc_addr_i64);
  buf_b(b, 0xA7); /* i32.wrap_i64 */
  s2w_lget(b, W_LOC_V0);
  switch (tyk) {
  case TY_BOOL:
  case TY_CHAR:
  case TY_UCHAR:  w_memop(b, 0x3C, 0); break; /* i64.store8 */
  case TY_SHORT:
  case TY_USHORT: w_memop(b, 0x3D, 0); break; /* i64.store16 */
  case TY_INT:
  case TY_UINT:
  case TY_FLOAT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:   w_memop(b, 0x3E, 0); break; /* i64.store32 */
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE: w_memop(b, 0x37, 0); break; /* i64.store */
  default:        buf_b(b, 0x1A); buf_b(b, 0x1A); break;
  }
}

/* Cast local `loc` (i64) from type `from` to type `to` in place */
static void w_cast_loc(S2Buf *b, long loc, int from, int to) {
  if (to == TY_VOID || from == to) return;
  if (to == TY_BOOL) {
    s2w_lget(b, loc);
    if (from == TY_FLOAT) {
      buf_b(b, 0xA7); /* i32.wrap_i64 */
      buf_b(b, 0xBE); /* f32.reinterpret_i32 */
      buf_b(b, 0x43); buf_u32(b, 0UL); /* f32.const 0.0 */
      buf_b(b, 0x5C); /* f32.ne (NaN != 0 is true, -0.0 != 0 is false!) */
      buf_b(b, 0xAD); /* i64.extend_i32_u */
    } else if (from == TY_DOUBLE) {
      buf_b(b, 0xBF); /* f64.reinterpret_i64 */
      buf_b(b, 0x44); buf_u64(b, (s2_u64)0); /* f64.const 0.0 */
      buf_b(b, 0x62); /* f64.ne */
      buf_b(b, 0xAD); /* i64.extend_i32_u */
    } else {
      w_canon_tos(b, TY_BOOL);
    }
    s2w_lset(b, loc);
    return;
  }
  if (w_is_flt(from) && w_is_flt(to)) {
    s2w_lget(b, loc);
    if (from == TY_FLOAT && to == TY_DOUBLE) {
      buf_b(b, 0xA7); /* i32.wrap_i64 */
      buf_b(b, 0xBE); /* f32.reinterpret_i32 */
      buf_b(b, 0xBB); /* f64.promote_f32 */
      buf_b(b, 0xBD); /* i64.reinterpret_f64 */
    } else if (from == TY_DOUBLE && to == TY_FLOAT) {
      buf_b(b, 0xBF); /* f64.reinterpret_i64 */
      buf_b(b, 0xB6); /* f32.demote_f64 */
      buf_b(b, 0xBC); /* i32.reinterpret_f32 */
      buf_b(b, 0xAD); /* i64.extend_i32_u */
    }
    s2w_lset(b, loc);
    return;
  }
  if (!w_is_flt(from) && w_is_flt(to)) {
    int isu = w_is_u(from);
    s2w_lget(b, loc);
    if (to == TY_FLOAT) {
      buf_b(b, isu ? 0xB5 : 0xB4); /* f32.convert_i64_u / _s */
      buf_b(b, 0xBC); /* i32.reinterpret_f32 */
      buf_b(b, 0xAD); /* i64.extend_i32_u */
    } else {
      buf_b(b, isu ? 0xBA : 0xB9); /* f64.convert_i64_u / _s */
      buf_b(b, 0xBD); /* i64.reinterpret_f64 */
    }
    s2w_lset(b, loc);
    return;
  }
  if (w_is_flt(from) && !w_is_flt(to)) {
    int isu = (to == TY_ULONG);
    s2w_lget(b, loc);
    if (from == TY_FLOAT) {
      buf_b(b, 0xA7); /* i32.wrap_i64 */
      buf_b(b, 0xBE); /* f32.reinterpret_i32 */
      buf_b(b, 0xFC); buf_b(b, isu ? 0x05 : 0x04); /* i64.trunc_sat_f32_u / _s */
    } else {
      buf_b(b, 0xBF); /* f64.reinterpret_i64 */
      buf_b(b, 0xFC); buf_b(b, isu ? 0x07 : 0x06); /* i64.trunc_sat_f64_u / _s */
    }
    w_canon_tos(b, to);
    s2w_lset(b, loc);
    return;
  }
  /* Int/Ptr -> Int/Ptr */
  s2w_lget(b, loc);
  w_canon_tos(b, to);
  s2w_lset(b, loc);
}

/* Emit binary op: LHS in W_LOC_V1, RHS in W_LOC_V0 -> result in W_LOC_V0 */
static void w_binop(S2Buf *b, int op, int tyk, s2_i64 scale_lhs) {
  if (scale_lhs != 0 && op == '+') {
    s2w_lget(b, W_LOC_V1);
    w_i64_c(b, scale_lhs);
    buf_b(b, 0x7E); /* i64.mul */
    s2w_lset(b, W_LOC_V1);
  }
  if (w_is_flt(tyk)) {
    int isf = (tyk == TY_FLOAT);
    s2w_lget(b, W_LOC_V1);
    if (isf) { buf_b(b, 0xA7); buf_b(b, 0xBE); } else { buf_b(b, 0xBF); }
    s2w_lget(b, W_LOC_V0);
    if (isf) { buf_b(b, 0xA7); buf_b(b, 0xBE); } else { buf_b(b, 0xBF); }
    if (op == '+' || op == '-' || op == '*' || op == '/') {
      if (isf) {
        if (op == '+') buf_b(b, 0x92);
        else if (op == '-') buf_b(b, 0x93);
        else if (op == '*') buf_b(b, 0x94);
        else buf_b(b, 0x95);
        buf_b(b, 0xBC); /* i32.reinterpret_f32 */
        buf_b(b, 0xAD); /* i64.extend_i32_u */
      } else {
        if (op == '+') buf_b(b, 0xA0);
        else if (op == '-') buf_b(b, 0xA1);
        else if (op == '*') buf_b(b, 0xA2);
        else buf_b(b, 0xA3);
        buf_b(b, 0xBD); /* i64.reinterpret_f64 */
      }
      s2w_lset(b, W_LOC_V0);
      return;
    }
    /* Float/Double comparisons -> i32 -> i64 */
    if (isf) {
      if (op == S2TK_EQ) buf_b(b, 0x5B);
      else if (op == S2TK_NE) buf_b(b, 0x5C);
      else if (op == '<') buf_b(b, 0x5D);
      else if (op == '>') buf_b(b, 0x5E);
      else if (op == S2TK_LE) buf_b(b, 0x5F);
      else if (op == S2TK_GE) buf_b(b, 0x60);
    } else {
      if (op == S2TK_EQ) buf_b(b, 0x61);
      else if (op == S2TK_NE) buf_b(b, 0x62);
      else if (op == '<') buf_b(b, 0x63);
      else if (op == '>') buf_b(b, 0x64);
      else if (op == S2TK_LE) buf_b(b, 0x65);
      else if (op == S2TK_GE) buf_b(b, 0x66);
    }
    buf_b(b, 0xAD); /* i64.extend_i32_u */
    s2w_lset(b, W_LOC_V0);
    return;
  }

  {
    int isu = w_is_u(tyk);
    int is64 = w_is_64(tyk);
    if (op == S2TK_SHL || op == S2TK_SHR) {
      if (is64) {
        s2w_lget(b, W_LOC_V1);
        s2w_lget(b, W_LOC_V0);
        if (op == S2TK_SHL) buf_b(b, 0x86);
        else buf_b(b, isu ? 0x88 : 0x87);
      } else {
        /* 32-bit shifts use i32 ops so shift count masks by 31 (matches x64/arm64) */
        s2w_lget(b, W_LOC_V1); buf_b(b, 0xA7);
        s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
        if (op == S2TK_SHL) buf_b(b, 0x74);
        else buf_b(b, isu ? 0x76 : 0x75);
        buf_b(b, isu ? 0xAD : 0xAC);
        w_canon_tos(b, tyk);
      }
      s2w_lset(b, W_LOC_V0);
      return;
    }

    s2w_lget(b, W_LOC_V1);
    s2w_lget(b, W_LOC_V0);
    switch (op) {
    case '+': buf_b(b, 0x7C); if (!is64) w_canon_tos(b, tyk); break;
    case '-': buf_b(b, 0x7D); if (!is64) w_canon_tos(b, tyk); break;
    case '*': buf_b(b, 0x7E); if (!is64) w_canon_tos(b, tyk); break;
    case '/':
      buf_b(b, isu ? 0x80 : 0x7F);
      if (!is64) w_canon_tos(b, tyk);
      break;
    case '%':
      buf_b(b, isu ? 0x82 : 0x81);
      if (!is64) w_canon_tos(b, tyk);
      break;
    case '&': buf_b(b, 0x83); if (!is64) w_canon_tos(b, tyk); break;
    case '|': buf_b(b, 0x84); if (!is64) w_canon_tos(b, tyk); break;
    case '^': buf_b(b, 0x85); if (!is64) w_canon_tos(b, tyk); break;
    case S2TK_EQ: buf_b(b, 0x51); buf_b(b, 0xAD); break;
    case S2TK_NE: buf_b(b, 0x52); buf_b(b, 0xAD); break;
    case '<':     buf_b(b, isu ? 0x54 : 0x53); buf_b(b, 0xAD); break;
    case '>':     buf_b(b, isu ? 0x56 : 0x55); buf_b(b, 0xAD); break;
    case S2TK_LE: buf_b(b, isu ? 0x58 : 0x57); buf_b(b, 0xAD); break;
    case S2TK_GE: buf_b(b, isu ? 0x5A : 0x59); buf_b(b, 0xAD); break;
    default:      buf_b(b, 0x1A); buf_b(b, 0x1A); w_i64_c(b, 0); break;
    }
    s2w_lset(b, W_LOC_V0);
  }
}

/* Emit unary op on W_LOC_V0 */
static void w_unop(S2Buf *b, int uop, int tyk) {
  if (uop == UOP_NEG) {
    if (tyk == TY_FLOAT) {
      s2w_lget(b, W_LOC_V0);
      w_i64_c(b, (s2_i64)0x80000000UL);
      buf_b(b, 0x85); /* i64.xor */
      s2w_lset(b, W_LOC_V0);
    } else if (tyk == TY_DOUBLE) {
      s2w_lget(b, W_LOC_V0);
      w_i64_c(b, (s2_i64)S2_U64_C(0x80000000UL, 0UL));
      buf_b(b, 0x85); /* i64.xor */
      s2w_lset(b, W_LOC_V0);
    } else {
      w_i64_c(b, 0);
      s2w_lget(b, W_LOC_V0);
      buf_b(b, 0x7D); /* i64.sub */
      w_canon_tos(b, tyk);
      s2w_lset(b, W_LOC_V0);
    }
  } else if (uop == UOP_BITNOT) {
    s2w_lget(b, W_LOC_V0);
    w_i64_c(b, -1);
    buf_b(b, 0x85); /* i64.xor */
    w_canon_tos(b, tyk);
    s2w_lset(b, W_LOC_V0);
  } else if (uop == UOP_LNOT) {
    if (tyk == TY_FLOAT) {
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7); buf_b(b, 0xBE);
      buf_b(b, 0x43); buf_u32(b, 0UL);
      buf_b(b, 0x5B); /* f32.eq 0.0 */
      buf_b(b, 0xAD);
    } else if (tyk == TY_DOUBLE) {
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xBF);
      buf_b(b, 0x44); buf_u64(b, (s2_u64)0);
      buf_b(b, 0x61); /* f64.eq 0.0 */
      buf_b(b, 0xAD);
    } else {
      s2w_lget(b, W_LOC_V0);
      buf_b(b, 0x50); /* i64.eqz */
      buf_b(b, 0xAD);
    }
    s2w_lset(b, W_LOC_V0);
  } else if (uop == UOP_BSWAP32) {
    /* ((x & 0xFF)<<24) | ((x & 0xFF00)<<8) | ((x>>8)&0xFF00) | ((x>>24)&0xFF) */
    s2w_lget(b, W_LOC_V0); w_i64_c(b, 0xFFL); buf_b(b, 0x83); w_i64_c(b, 24); buf_b(b, 0x86);
    s2w_lget(b, W_LOC_V0); w_i64_c(b, 0xFF00L); buf_b(b, 0x83); w_i64_c(b, 8); buf_b(b, 0x86);
    buf_b(b, 0x84);
    s2w_lget(b, W_LOC_V0); w_i64_c(b, 8); buf_b(b, 0x88); w_i64_c(b, 0xFF00L); buf_b(b, 0x83);
    buf_b(b, 0x84);
    s2w_lget(b, W_LOC_V0); w_i64_c(b, 24); buf_b(b, 0x88); w_i64_c(b, 0xFFL); buf_b(b, 0x83);
    buf_b(b, 0x84);
    w_canon_tos(b, TY_UINT);
    s2w_lset(b, W_LOC_V0);
  } else if (uop == UOP_BSWAP64) {
    int bi;
    w_i64_c(b, 0);
    for (bi = 0; bi < 8; bi++) {
      s2w_lget(b, W_LOC_V0);
      if (bi > 0) { w_i64_c(b, bi * 8); buf_b(b, 0x88); }
      w_i64_c(b, 0xFFL); buf_b(b, 0x83);
      if (7 - bi > 0) { w_i64_c(b, (7 - bi) * 8); buf_b(b, 0x86); }
      buf_b(b, 0x84);
    }
    s2w_lset(b, W_LOC_V0);
  }
}

/* ---- Per-Function CFG & Op Lowering -------------------------------------- */

typedef struct S2WasmFnCtx {
  S2WasmMod *m;
  S2Func    *fn;
  long       nb;
  long      *b_start;
  long      *b_end;
  long      *b_depth;
  long      *lbl_blk;
  long       max_depth;
  long       max_out_args;
} S2WasmFnCtx;

/* Emit i32 condition (1 if V0 is non-zero, 0 if zero) for IR_JZ/IR_JNZ */
static void w_emit_truthy(S2Buf *b, int is_flt) {
  if (is_flt) {
    /* Both float (-0.0f = 0x80000000) and double (-0.0 = 0x8000000000000000):
     * check (is_flt == TY_FLOAT) vs double cleanly! */
    if (is_flt == TY_FLOAT) {
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7); buf_b(b, 0xBE);
      buf_b(b, 0x43); buf_u32(b, 0UL);
      buf_b(b, 0x5C); /* f32.ne */
    } else {
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xBF);
      buf_b(b, 0x44); buf_u64(b, (s2_u64)0);
      buf_b(b, 0x62); /* f64.ne */
    }
  } else {
    s2w_lget(b, W_LOC_V0);
    w_i64_c(b, 0);
    buf_b(b, 0x52); /* i64.ne */
  }
}

static void w_emit_block(S2WasmFnCtx *fc, S2Buf *b, long bi, long loop_depth, int in_loop) {
  S2WasmMod *m = fc->m;
  S2Func *fn = fc->fn;
  long d = fc->b_depth[bi];
  long oi;
  int terminated = 0;

  if (d < 0) {
    /* Unreachable block */
    buf_b(b, 0x00); /* unreachable */
    return;
  }

  for (oi = fc->b_start[bi]; oi < fc->b_end[bi]; oi++) {
    S2Op *o = &fn->ops[oi];
    switch (o->op) {
    case IR_NOP:
    case IR_LABEL:
      break;

    case IR_IMM:
      w_i64_c(b, o->a);
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_LEA_LOCAL:
      s2w_lget(b, W_LOC_FP);
      w_i32_c(b, o->a);
      buf_b(b, 0x6A); /* i32.add */
      buf_b(b, 0xAD); /* i64.extend_i32_u */
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_SAVE_LOCAL:
      s2w_lget(b, W_LOC_FP);
      w_i32_c(b, o->a);
      buf_b(b, 0x6A); /* i32.add */
      s2w_lget(b, W_LOC_V0);
      w_memop(b, 0x37, 0); /* i64.store */
      break;

    case IR_LEA_RO:
      w_i64_c(b, (s2_i64)(m->ro_base + (long)o->a));
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_LEA_GLOBAL: {
      long gid = (long)o->a;
      S2Global *g = &G_GLOBS[gid];
      long addr;
      if (g->is_func) {
        if (g->is_defined && g->fn_idx >= 0) addr = m->fn_tslot[g->fn_idx];
        else { s2_die2("undefined function address in wasm32: ", g->name); addr = 0; }
      } else if (g->is_bss) {
        addr = m->bss_base + g->off + (long)o->b;
      } else {
        addr = m->da_base + g->off + (long)o->b;
      }
      w_i64_c(b, (s2_i64)addr);
      s2w_lset(b, W_LOC_V0);
      break;
    }

    case IR_LEA_FUNC: {
      long gid = (long)o->a;
      S2Global *g = &G_GLOBS[gid];
      long slot = 0;
      if (g->is_defined && g->fn_idx >= 0) {
        slot = m->fn_tslot[g->fn_idx];
      } else {
        s2_die2("undefined function pointer in wasm32: ", g->name);
      }
      w_i64_c(b, (s2_i64)slot);
      s2w_lset(b, W_LOC_V0);
      break;
    }

    case IR_LOAD:
      s2w_lget(b, W_LOC_V0);
      buf_b(b, 0xA7); /* i32.wrap_i64 */
      w_load_tos(b, (int)o->a);
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_STORE:
      d--;
      w_store_val(b, W_LOC_S0 + d, (int)o->a);
      break;

    case IR_MEMCPY:
      d--;
      s2w_lget(b, W_LOC_S0 + d);
      buf_b(b, 0xA7);
      s2w_lset(b, W_LOC_TMPI);
      if (o->a > 0) {
        s2w_lget(b, W_LOC_TMPI);
        s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
        w_i32_c(b, o->a);
        buf_b(b, 0xFC); buf_b(b, 0x0A); buf_b(b, 0x00); buf_b(b, 0x00); /* memory.copy */
      }
      s2w_lget(b, W_LOC_TMPI);
      buf_b(b, 0xAD);
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_ZERO:
      if (o->a > 0) {
        s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
        w_i32_c(b, 0);
        w_i32_c(b, o->a);
        buf_b(b, 0xFC); buf_b(b, 0x0B); buf_b(b, 0x00); /* memory.fill */
      }
      break;

    case IR_PUSH:
      s2w_lget(b, W_LOC_V0);
      s2w_lset(b, W_LOC_S0 + d);
      d++;
      break;

    case IR_POP_V1:
      d--;
      s2w_lget(b, W_LOC_S0 + d);
      s2w_lset(b, W_LOC_V1);
      break;

    case IR_BINOP:
      d--;
      s2w_lget(b, W_LOC_S0 + d);
      s2w_lset(b, W_LOC_V1);
      w_binop(b, (int)o->a, (int)o->b, o->c);
      break;

    case IR_UNOP:
      w_unop(b, (int)o->a, (int)o->b);
      break;

    case IR_CAST: {
      long loc = (o->c == 1) ? (W_LOC_S0 + d - 1) : W_LOC_V0;
      w_cast_loc(b, loc, (int)o->a, (int)o->b);
      break;
    }

    case IR_JMP: {
      long tgt = fc->lbl_blk[o->a];
      if (tgt < 0) { buf_b(b, 0x00); terminated = 1; break; }
      w_i32_c(b, tgt);
      s2w_lset(b, W_LOC_PC);
      buf_b(b, 0x0C); w_uleb(b, (s2_u64)loop_depth);
      terminated = 1;
      break;
    }

    case IR_JZ:
    case IR_JNZ: {
      long tgt = fc->lbl_blk[o->a];
      long fall = (bi + 1 < fc->nb) ? (bi + 1) : tgt;
      if (tgt < 0) tgt = fall;
      if (tgt < 0) { buf_b(b, 0x00); terminated = 1; break; }
      /* select(val_if_true, val_if_false, cond):
       * for IR_JNZ: true -> tgt, false -> fall
       * for IR_JZ : true -> fall, false -> tgt */
      w_i32_c(b, (o->op == IR_JNZ) ? tgt : fall);
      w_i32_c(b, (o->op == IR_JNZ) ? fall : tgt);
      w_emit_truthy(b, (int)o->b);
      buf_b(b, 0x1B); /* select */
      s2w_lset(b, W_LOC_PC);
      buf_b(b, 0x0C); w_uleb(b, (s2_u64)loop_depth);
      terminated = 1;
      break;
    }

    case IR_CALL: {
      long gid = (long)o->a;
      S2CallSig *cs = &G_CALL_SIGS[o->b];
      S2Global *g = &G_GLOBS[gid];
      int na = cs->nargs;
      long base_d = d - na;
      int k;
      d = base_d;
      if (strcmp(g->name, "__wasm_memory_size") == 0) {
        buf_b(b, 0x3F); buf_b(b, 0x00); /* memory.size 0 */
        buf_b(b, 0xAD);
        s2w_lset(b, W_LOC_V0);
        break;
      }
      if (strcmp(g->name, "__wasm_memory_grow") == 0) {
        if (na >= 1) { s2w_lget(b, W_LOC_S0 + base_d); buf_b(b, 0xA7); }
        else { w_i32_c(b, 0); }
        buf_b(b, 0x40); buf_b(b, 0x00); /* memory.grow 0 */
        buf_b(b, 0xAC); /* i64.extend_i32_s (-1 on failure!) */
        s2w_lset(b, W_LOC_V0);
        break;
      }
      if (strcmp(g->name, "__wasm_heap_base") == 0) {
        s2w_gget(b, 1); /* $heap */
        buf_b(b, 0xAD);
        s2w_lset(b, W_LOC_V0);
        break;
      }
      if (strcmp(g->name, "__wasm_fabs") == 0 || strcmp(g->name, "__wasm_ceil") == 0 ||
          strcmp(g->name, "__wasm_floor") == 0 || strcmp(g->name, "__wasm_trunc") == 0 ||
          strcmp(g->name, "__wasm_sqrt") == 0) {
        int mop = 0x9F;
        if (strcmp(g->name, "__wasm_fabs") == 0) mop = 0x99;
        else if (strcmp(g->name, "__wasm_ceil") == 0) mop = 0x9B;
        else if (strcmp(g->name, "__wasm_floor") == 0) mop = 0x9C;
        else if (strcmp(g->name, "__wasm_trunc") == 0) mop = 0x9D;
        if (na >= 1) { s2w_lget(b, W_LOC_S0 + base_d); } else { w_i64_c(b, 0); }
        buf_b(b, 0xBF); /* f64.reinterpret_i64 */
        buf_b(b, mop);  /* hardware f64 unary op */
        buf_b(b, 0xBD); /* i64.reinterpret_f64 */
        s2w_lset(b, W_LOC_V0);
        break;
      }
      /* Store arguments into outgoing shadow stack [$sp + 8*k] */
      for (k = 0; k < na; k++) {
        s2w_gget(b, 0); /* $sp */
        s2w_lget(b, W_LOC_S0 + base_d + k);
        w_memop(b, 0x37, (long)k * 8L); /* i64.store offset=8*k */
      }
      if (g->is_defined && g->fn_idx >= 0) {
        long widx = m->fn_widx[g->fn_idx];
        buf_b(b, 0x10); w_uleb(b, (s2_u64)widx);
      } else {
        int wi = wasm_find_wasi_spec(g->name);
        if (!G_REACTOR && wi >= 0 && m->wasi_bridge_fidx[wi] >= 0) {
          buf_b(b, 0x10); w_uleb(b, (s2_u64)m->wasi_bridge_fidx[wi]);
        } else {
          s2_die2("undefined function for wasm32: ", g->name);
          w_i64_c(b, 0);
        }
      }
      s2w_lset(b, W_LOC_V0);
      if (cs->ret_kind != TY_VOID && cs->ret_kind != TY_FLOAT && cs->ret_kind != TY_DOUBLE) {
        s2w_lget(b, W_LOC_V0);
        w_canon_tos(b, cs->ret_kind);
        s2w_lset(b, W_LOC_V0);
      }
      break;
    }

    case IR_CALL_IND: {
      S2CallSig *cs = &G_CALL_SIGS[o->a];
      int na = cs->nargs;
      long fp_slot = d - na - 1;
      int k;
      d = fp_slot;
      for (k = 0; k < na; k++) {
        s2w_gget(b, 0);
        s2w_lget(b, W_LOC_S0 + fp_slot + 1 + k);
        w_memop(b, 0x37, (long)k * 8L);
      }
      s2w_lget(b, W_LOC_S0 + fp_slot);
      buf_b(b, 0xA7); /* i32 table index */
      buf_b(b, 0x11); w_uleb(b, (s2_u64)m->type_internal); buf_b(b, 0x00); /* call_indirect */
      s2w_lset(b, W_LOC_V0);
      if (cs->ret_kind != TY_VOID && cs->ret_kind != TY_FLOAT && cs->ret_kind != TY_DOUBLE) {
        s2w_lget(b, W_LOC_V0);
        w_canon_tos(b, cs->ret_kind);
        s2w_lset(b, W_LOC_V0);
      }
      break;
    }

    case IR_RET:
      s2w_lget(b, W_LOC_FP);
      s2w_gset(b, 0); /* restore $sp */
      s2w_lget(b, W_LOC_V0);
      buf_b(b, 0x0F); /* return */
      terminated = 1;
      break;

    case IR_VA_START:
      /* *(i32*)V0 = $fp + 8 * fn->nparams */
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
      s2w_lget(b, W_LOC_FP);
      if (fn->nparams > 0) { w_i32_c(b, (s2_i64)fn->nparams * 8); buf_b(b, 0x6A); }
      w_memop(b, 0x36, 0); /* i32.store */
      break;

    case IR_VA_COPY:
      d--;
      s2w_lget(b, W_LOC_S0 + d); buf_b(b, 0xA7);
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
      w_memop(b, 0x28, 0); /* i32.load */
      w_memop(b, 0x36, 0); /* i32.store */
      break;

    case IR_VA_ARG:
      /* ap_addr = (i32)V0; p = *(i32*)ap_addr; *(i32*)ap_addr = p + 8; V0 = load(p, a) */
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
      w_memop(b, 0x28, 0); /* i32.load -> p */
      s2w_lset(b, W_LOC_TMPI);
      s2w_lget(b, W_LOC_V0); buf_b(b, 0xA7);
      s2w_lget(b, W_LOC_TMPI);
      w_i32_c(b, 8);
      buf_b(b, 0x6A);
      w_memop(b, 0x36, 0); /* i32.store */
      s2w_lget(b, W_LOC_TMPI);
      w_load_tos(b, (int)o->a);
      s2w_lset(b, W_LOC_V0);
      break;

    case IR_BF_LOAD: {
      long shl_n = 64L - (long)o->a - (long)o->b;
      long shr_n = 64L - (long)o->b;
      s2w_lget(b, W_LOC_V0);
      if (shl_n > 0) { w_i64_c(b, shl_n); buf_b(b, 0x86); }
      if (shr_n > 0) { w_i64_c(b, shr_n); buf_b(b, o->c ? 0x87 : 0x88); }
      s2w_lset(b, W_LOC_V0);
      break;
    }

    case IR_BF_STORE: {
      int bit_off = (int)o->a;
      int bit_w = (int)o->b;
      int sty = (int)o->c;
      s2_u64 mask = (bit_w >= 64) ? ~(s2_u64)0 : ((((s2_u64)1) << bit_w) - (s2_u64)1);
      d--;
      /* Load existing storage unit into W_LOC_V1 */
      s2w_lget(b, W_LOC_S0 + d); buf_b(b, 0xA7);
      s2w_lset(b, W_LOC_TMPI);
      s2w_lget(b, W_LOC_TMPI);
      w_load_tos(b, sty);
      w_i64_c(b, (s2_i64)(~(mask << bit_off)));
      buf_b(b, 0x83); /* i64.and */
      /* Insert masked V0 */
      s2w_lget(b, W_LOC_V0);
      w_i64_c(b, (s2_i64)mask);
      buf_b(b, 0x83);
      if (bit_off > 0) { w_i64_c(b, bit_off); buf_b(b, 0x86); }
      buf_b(b, 0x84); /* i64.or */
      s2w_lset(b, W_LOC_T64);
      /* Store merged storage unit back */
      s2w_lget(b, W_LOC_TMPI);
      s2w_lget(b, W_LOC_T64);
      switch (sty) {
      case TY_BOOL:
      case TY_CHAR:
      case TY_UCHAR:  w_memop(b, 0x3C, 0); break;
      case TY_SHORT:
      case TY_USHORT: w_memop(b, 0x3D, 0); break;
      case TY_INT:
      case TY_UINT:   w_memop(b, 0x3E, 0); break;
      default:        w_memop(b, 0x37, 0); break;
      }
      /* Leave canonicalized field value in V0 */
      s2w_lget(b, W_LOC_V0);
      if (64 - bit_w > 0) {
        w_i64_c(b, 64 - bit_w); buf_b(b, 0x86);
        w_i64_c(b, 64 - bit_w); buf_b(b, w_is_u(sty) ? 0x88 : 0x87);
      }
      s2w_lset(b, W_LOC_V0);
      break;
    }

    default:
      break;
    }
  }

  if (!terminated) {
    if (in_loop) {
      if (bi + 1 < fc->nb) {
        w_i32_c(b, bi + 1);
        s2w_lset(b, W_LOC_PC);
        buf_b(b, 0x0C); w_uleb(b, (s2_u64)loop_depth);
      } else {
        s2w_lget(b, W_LOC_FP);
        s2w_gset(b, 0);
        s2w_lget(b, W_LOC_V0);
        buf_b(b, 0x0F);
      }
    } else {
      s2w_lget(b, W_LOC_FP);
      s2w_gset(b, 0);
      s2w_lget(b, W_LOC_V0);
      buf_b(b, 0x0F);
    }
  }
}

/* Hybrid binary-split + radix-16 br_table CFG dispatcher:
 * Max control depth <= ceil(log2(nb/16)) + 17 (<= 25 even for 4,096 blocks!) */
static void w_emit_cfg_range(S2WasmFnCtx *fc, S2Buf *b, long lo, long hi, long loop_depth) {
  long cnt = hi - lo;
  if (cnt <= 0) {
    buf_b(b, 0x00);
    return;
  }
  if (cnt == 1) {
    w_emit_block(fc, b, lo, loop_depth, 1);
    return;
  }
  if (cnt <= 16) {
    long k;
    for (k = 0; k < cnt; k++) {
      buf_b(b, 0x02); buf_b(b, 0x40); /* block (void) */
    }
    s2w_lget(b, W_LOC_PC);
    if (lo > 0) { w_i32_c(b, lo); buf_b(b, 0x6B); /* i32.sub */ }
    buf_b(b, 0x0E); /* br_table */
    w_uleb(b, (s2_u64)cnt);
    for (k = 0; k < cnt; k++) w_uleb(b, (s2_u64)k);
    w_uleb(b, (s2_u64)(cnt - 1));
    for (k = 0; k < cnt; k++) {
      buf_b(b, 0x0B); /* end block k */
      w_emit_block(fc, b, lo + k, loop_depth + (cnt - 1 - k), 1);
    }
    return;
  }
  {
    long mid = lo + cnt / 2;
    s2w_lget(b, W_LOC_PC);
    w_i32_c(b, mid);
    buf_b(b, 0x49); /* i32.lt_u */
    buf_b(b, 0x04); buf_b(b, 0x40); /* if (void) */
    w_emit_cfg_range(fc, b, lo, mid, loop_depth + 1);
    buf_b(b, 0x05); /* else */
    w_emit_cfg_range(fc, b, mid, hi, loop_depth + 1);
    buf_b(b, 0x0B); /* end if */
  }
}

static void wasm_emit_func_body(S2WasmMod *m, S2Func *fn, S2Buf *out) {
  S2WasmFnCtx fc;
  unsigned char *is_start;
  long *q;
  long qh = 0, qt = 0;
  long i, nb = 0, frame_tot;
  S2Buf code;

  memset(&fc, 0, sizeof(fc));
  fc.m = m;
  fc.fn = fn;
  buf_init(&code);

  if (fn->nops == 0) {
    buf_b(out, 0); /* 0 local groups */
    w_i64_c(out, 0);
    buf_b(out, 0x0B);
    return;
  }

  /* After an error the caller drops the module. An early return here leaves its
   * blocks to s2_free_all(). */
  if (G_HAD_ERR) return;
  is_start = (unsigned char *)s2_alloc(fn->nops + 1);
  fc.lbl_blk = (long *)s2_alloc((fn->nlabels > 0 ? fn->nlabels : 1) * (long)sizeof(long));
  if (G_HAD_ERR || !is_start || !fc.lbl_blk) return;
  for (i = 0; i < fn->nlabels; i++) fc.lbl_blk[i] = -1;

  is_start[0] = 1;
  for (i = 0; i < fn->nops; i++) {
    int op = fn->ops[i].op;
    if (op == IR_LABEL) is_start[i] = 1;
    if ((op == IR_JMP || op == IR_JZ || op == IR_JNZ || op == IR_RET) && i + 1 < fn->nops) {
      is_start[i + 1] = 1;
    }
  }
  for (i = 0; i < fn->nops; i++) {
    if (is_start[i]) nb++;
  }

  fc.nb = nb;
  fc.b_start = (long *)s2_alloc(nb * (long)sizeof(long));
  fc.b_end   = (long *)s2_alloc(nb * (long)sizeof(long));
  fc.b_depth = (long *)s2_alloc(nb * (long)sizeof(long));
  q          = (long *)s2_alloc(nb * (long)sizeof(long));
  if (G_HAD_ERR || !fc.b_start || !fc.b_end || !fc.b_depth || !q) return;

  {
    long bi = 0;
    for (i = 0; i < fn->nops; i++) {
      if (is_start[i]) {
        if (bi > 0) fc.b_end[bi - 1] = i;
        fc.b_start[bi] = i;
        fc.b_depth[bi] = -1;
        bi++;
      }
      if (fn->ops[i].op == IR_LABEL && fn->ops[i].a >= 0 && fn->ops[i].a < fn->nlabels) {
        fc.lbl_blk[fn->ops[i].a] = bi - 1;
      }
    }
    if (bi > 0) fc.b_end[bi - 1] = fn->nops;
  }

  /* BFS depth propagation from block 0 */
  fc.b_depth[0] = 0;
  q[qt++] = 0;
  while (qh < qt) {
    long bi = q[qh++];
    long d = fc.b_depth[bi];
    int term = 0;
    for (i = fc.b_start[bi]; i < fc.b_end[bi]; i++) {
      S2Op *o = &fn->ops[i];
      switch (o->op) {
      case IR_PUSH:
        d++;
        if (d > fc.max_depth) fc.max_depth = d;
        break;
      case IR_POP_V1:
      case IR_STORE:
      case IR_MEMCPY:
      case IR_BINOP:
      case IR_VA_COPY:
      case IR_BF_STORE:
        if (d > 0) d--;
        break;
      case IR_CALL: {
        int na = G_CALL_SIGS[o->b].nargs;
        if (na > fc.max_out_args) fc.max_out_args = na;
        d -= na;
        if (d < 0) d = 0;
        break;
      }
      case IR_CALL_IND: {
        int na = G_CALL_SIGS[o->a].nargs;
        if (na > fc.max_out_args) fc.max_out_args = na;
        d -= (na + 1);
        if (d < 0) d = 0;
        break;
      }
      case IR_JMP: {
        long t = (o->a >= 0 && o->a < fn->nlabels) ? fc.lbl_blk[o->a] : -1;
        if (t >= 0 && fc.b_depth[t] < 0) { fc.b_depth[t] = d; q[qt++] = t; }
        term = 1;
        break;
      }
      case IR_JZ:
      case IR_JNZ: {
        long t = (o->a >= 0 && o->a < fn->nlabels) ? fc.lbl_blk[o->a] : -1;
        if (t >= 0 && fc.b_depth[t] < 0) { fc.b_depth[t] = d; q[qt++] = t; }
        if (bi + 1 < nb && fc.b_depth[bi + 1] < 0) { fc.b_depth[bi + 1] = d; q[qt++] = bi + 1; }
        term = 1;
        break;
      }
      case IR_RET:
        term = 1;
        break;
      default:
        break;
      }
    }
    if (!term && bi + 1 < nb && fc.b_depth[bi + 1] < 0) {
      fc.b_depth[bi + 1] = d;
      q[qt++] = bi + 1;
    }
  }

  /* Emit prologue */
  frame_tot = fn->frame_sz + fc.max_out_args * 8L;
  if (frame_tot % 16L != 0) frame_tot += (16L - (frame_tot % 16L));
  if (frame_tot > 262144L || frame_tot < 0) {
    s2_die("function stack frame exceeds 256 KiB wasm32 shadow stack");
    return;
  }
  s2w_gget(&code, 0);
  s2w_lset(&code, W_LOC_FP);
  if (frame_tot > 0) {
    /* Shadow stack overflow guard: trap cleanly before touching NULL guard (0..15) */
    s2w_lget(&code, W_LOC_FP);
    w_i32_c(&code, 16L + frame_tot);
    buf_b(&code, 0x49); /* i32.lt_u */
    buf_b(&code, 0x04); buf_b(&code, 0x40); /* if (void) */
    buf_b(&code, 0x00); /* unreachable */
    buf_b(&code, 0x0B); /* end if */
    s2w_lget(&code, W_LOC_FP);
    w_i32_c(&code, frame_tot);
    buf_b(&code, 0x6B); /* i32.sub */
    s2w_gset(&code, 0);
  }
  for (i = 0; i < fn->nparams; i++) {
    s2w_lget(&code, W_LOC_FP);
    w_i32_c(&code, fn->param_offs[i]);
    buf_b(&code, 0x6A); /* i32.add */
    s2w_lget(&code, W_LOC_FP);
    w_memop(&code, 0x29, i * 8L); /* i64.load offset=8*i */
    w_memop(&code, 0x37, 0);      /* i64.store */
  }

  /* Emit body */
  if (nb == 1) {
    w_emit_block(&fc, &code, 0, 0, 0);
  } else {
    w_i32_c(&code, 0);
    s2w_lset(&code, W_LOC_PC);
    buf_b(&code, 0x03); buf_b(&code, 0x40); /* loop (void) */
    w_emit_cfg_range(&fc, &code, 0, nb, 0);
    buf_b(&code, 0x0B); /* end loop */
  }
  buf_b(&code, 0x00); /* unreachable */
  buf_b(&code, 0x0B); /* end func */

  /* Pack locals header + code into `out` */
  w_uleb(out, 2); /* 2 local groups: 3 x i32, (3 + max_depth) x i64 */
  w_uleb(out, 3); buf_b(out, 0x7F);
  w_uleb(out, (s2_u64)(3 + fc.max_depth)); buf_b(out, 0x7E);
  buf_n(out, code.d, code.len);

  s2_free(code.d);
  s2_free(q);
  s2_free(fc.b_start);
  s2_free(fc.b_end);
  s2_free(fc.b_depth);
  s2_free(fc.lbl_blk);
  s2_free(is_start);
}

/* ---- Module Assembly (Reactor + WASI Preview 1) -------------------------- */

/* The WASM type of an exported parameter or result. A 64-bit integer is an `i64`,
 * so no bits are lost. JavaScript uses a `BigInt` for it. Each other integer and
 * each pointer is an `i32`. */
static int wasm_param_valtype(int k) {
  if (k == TY_FLOAT) return 0x7D;
  if (k == TY_DOUBLE) return 0x7C;
  if (w_is_64(k)) return 0x7E;
  return 0x7F; /* i32 (safe for JS Number|0 & Spell wasm_vm.c!) */
}

static int wasm_ret_valtype(int k) {
  if (k == TY_FLOAT) return 0x7D;
  if (k == TY_DOUBLE) return 0x7C;
  if (w_is_64(k)) return 0x7E;
  return 0x7F; /* i32 (void returns 0, matching Stage-0 c-wasm.spell!) */
}

static void wasm_emit_wasi_bridge(S2Buf *out, int raw_fidx, const S2WasiSpec *sp) {
  int i;
  buf_b(out, 0); /* 0 extra locals */
  for (i = 0; i < sp->nparams; i++) {
    s2w_gget(out, 0); /* $sp */
    w_memop(out, 0x29, (long)i * 8L); /* i64.load offset=8*i */
    if (sp->ptypes[i] == 'i') buf_b(out, 0xA7); /* i32.wrap_i64 */
  }
  buf_b(out, 0x10); w_uleb(out, (s2_u64)raw_fidx);
  if (sp->has_ret) {
    buf_b(out, 0xAD); /* i64.extend_i32_u */
  } else {
    w_i64_c(out, 0);
  }
  buf_b(out, 0x0B);
}

static void wasm_emit_export_thunk(S2WasmMod *m, S2Func *fn, long internal_widx, S2Buf *out) {
  int np = fn->nparams;
  int ret_k = (fn->type && fn->type->base) ? fn->type->base->kind : TY_INT;
  long arg_frame = (np > 0) ? (((long)np * 8L + 15L) & ~15L) : 0L;
  int p;

  buf_b(out, 0); /* 0 extra locals */
  if (G_REACTOR) {
    /* Zero-import reactor: reset $sp on every entry so traps self-heal! */
    w_i32_c(out, m->stack_top - arg_frame);
    s2w_gset(out, 0);
  } else if (arg_frame > 0) {
    s2w_gget(out, 0);
    w_i32_c(out, arg_frame);
    buf_b(out, 0x6B);
    s2w_gset(out, 0);
  }
  for (p = 0; p < np; p++) {
    int pk = fn->param_kinds[p];
    s2w_gget(out, 0);
    s2w_lget(out, p);
    if (pk == TY_FLOAT) {
      buf_b(out, 0xBC); /* i32.reinterpret_f32 */
      buf_b(out, 0xAD); /* i64.extend_i32_u */
    } else if (pk == TY_DOUBLE) {
      buf_b(out, 0xBD); /* i64.reinterpret_f64 */
    } else if (pk == TY_BOOL || pk == TY_CHAR || pk == TY_UCHAR || pk == TY_SHORT || pk == TY_USHORT) {
      /* The host can pass any i32. Convert it to the C type, so the 8-byte slot
       * holds the same bits as after a call from C. */
      buf_b(out, 0xAD); /* i64.extend_i32_u */
      w_canon_tos(out, pk);
    } else if (!w_is_64(pk)) {
      /* A 64-bit integer is already an `i64`, the type of the 8-byte slot */
      buf_b(out, w_is_u(pk) ? 0xAD : 0xAC); /* i64.extend_i32_u or i64.extend_i32_s */
    }
    w_memop(out, 0x37, (long)p * 8L);
  }
  buf_b(out, 0x10); w_uleb(out, (s2_u64)internal_widx);
  if (G_REACTOR) {
    w_i32_c(out, m->stack_top);
    s2w_gset(out, 0);
  } else if (arg_frame > 0) {
    s2w_gget(out, 0);
    w_i32_c(out, arg_frame);
    buf_b(out, 0x6A);
    s2w_gset(out, 0);
  }
  if (ret_k == TY_FLOAT) {
    buf_b(out, 0xA7); buf_b(out, 0xBE);
  } else if (ret_k == TY_DOUBLE) {
    buf_b(out, 0xBF);
  } else if (ret_k == TY_VOID) {
    buf_b(out, 0x1A); w_i32_c(out, 0);
  } else if (!w_is_64(ret_k)) {
    buf_b(out, 0xA7); /* i32.wrap_i64 */
  }
  buf_b(out, 0x0B);
}

void emit_wasm32_buf(S2Buf *out) {
  S2WasmMod m;
  long fi, ri, i;
  long cur_widx = 0;
  long start_widx = -1;
  long wasi_start_fn = -1;
  long main_fn = -1;
  unsigned char *data_copy = NULL;
  static const unsigned char magic[8] = { 0x00, 'a', 's', 'm', 0x01, 0x00, 0x00, 0x00 };

  memset(&m, 0, sizeof(m));
  for (i = 0; i < 16; i++) { m.wasi_raw_fidx[i] = -1; m.wasi_bridge_fidx[i] = -1; }

  /* An error from here on belongs to the module and not to the last token */
  G_ERR_FILE = NULL;
  G_ERR_LINE = 0;

  collect_imports();
  if (G_HAD_ERR) return;

  /* 1. Compute linear memory layout in u64 (stack FIRST so overflow traps at 0!) */
  {
    s2_u64 m15 = ~(s2_u64)15;
    s2_u64 st = (s2_u64)16 + (s2_u64)262144UL; /* 16B NULL guard + 256 KiB shadow stack */
    s2_u64 ro = (st + (s2_u64)15) & m15;
    s2_u64 da = (ro + (s2_u64)G_RODATA.len + (s2_u64)15) & m15;
    s2_u64 bs = (da + (s2_u64)G_DATA.len + (s2_u64)15) & m15;
    s2_u64 hb = (bs + (s2_u64)(G_BSS_LEN > 0 ? G_BSS_LEN : 0) + (s2_u64)15) & m15;
    s2_u64 pg = (hb + (s2_u64)65535UL) / (s2_u64)65536UL;
    if (pg < (s2_u64)5) pg = (s2_u64)5;
    if (hb > (s2_u64)0x7FFFFFFFUL || pg > (s2_u64)32768UL) {
      s2_die("wasm32 linear memory layout exceeds 2 GiB limit");
      return;
    }
    if (G_REACTOR && pg > (s2_u64)128) {
      s2_die("wasm32 reactor initial memory exceeds 128 pages (8 MiB)");
      return;
    }
    m.stack_top  = (long)st;
    m.ro_base    = (long)ro;
    m.da_base    = (long)da;
    m.bss_base   = (long)bs;
    m.heap_base  = (long)hb;
    m.init_pages = (long)pg;
  }

  /* 2. Register core WASM types */
  {
    static const unsigned char t_int[]  = { 0x60, 0, 1, 0x7E }; /* () -> (i64) */
    static const unsigned char t_void[] = { 0x60, 0, 0 };       /* () -> () */
    m.type_internal = wm_intern_type(&m, t_int, 4);
    m.type_void     = wm_intern_type(&m, t_void, 3);
  }

  /* 3. Inspect unresolved imports: allow only WASI specs in CLI mode + built-in intrinsics */
  for (i = 0; i < G_NIMPS; i++) {
    const char *nm = G_IMPS[i].name;
    if (wasm_is_builtin_intrinsic(nm)) continue;
    if (!G_REACTOR) {
      int wi = wasm_find_wasi_spec(nm);
      if (wi >= 0) {
        if (m.wasi_raw_fidx[wi] < 0) {
          m.wasi_raw_fidx[wi] = (int)cur_widx++;
          m.wasi_used[m.nwasi++] = wi;
        }
        continue;
      }
    }
    s2_die2("undefined symbol for wasm32: ", nm);
    return;
  }
  /* In WASI CLI mode, if __s2_wasi_start is absent, ensure proc_exit is imported for _start */
  {
    long sgid = find_global("__s2_wasi_start");
    long mgid = find_global("main");
    if (sgid >= 0 && G_GLOBS[sgid].is_defined && G_GLOBS[sgid].fn_idx >= 0) {
      wasi_start_fn = G_GLOBS[sgid].fn_idx;
    }
    if (mgid >= 0 && G_GLOBS[mgid].is_defined && G_GLOBS[mgid].fn_idx >= 0) {
      main_fn = G_GLOBS[mgid].fn_idx;
    }
    if (!G_REACTOR && wasi_start_fn < 0) {
      if (m.wasi_raw_fidx[0] < 0) {
        m.wasi_raw_fidx[0] = (int)cur_widx++;
        m.wasi_used[m.nwasi++] = 0; /* proc_exit */
      }
    }
  }

  /* 4. Assign WASM function indices:
   *    [0 .. nwasi-1]       : raw WASI imports
   *    [nwasi .. +nwasi-1]  : internal ()->(i64) WASI bridges
   *    [_start]             : WASI CLI entry (if !G_REACTOR)
   *    [reachable C funcs]  : internal ()->(i64) C functions
   *    [export wrappers]    : natural WASM ABI wrappers for JS/Spell */
  for (i = 0; i < m.nwasi; i++) {
    m.wasi_bridge_fidx[m.wasi_used[i]] = (int)cur_widx++;
  }
  if (!G_REACTOR) {
    start_widx = cur_widx++;
  }

  m.fn_widx  = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  m.fn_tslot = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  m.tab_widx = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  if (G_HAD_ERR || !m.fn_widx || !m.fn_tslot || !m.tab_widx) return;
  for (fi = 0; fi < G_NFUNCS; fi++) {
    if (G_FUNCS[fi].reachable) {
      m.fn_widx[fi] = cur_widx++;
      m.fn_tslot[fi] = ++m.ntab; /* slot 1..ntab (0 is null) */
      m.tab_widx[m.ntab - 1] = m.fn_widx[fi];
    } else {
      m.fn_widx[fi] = -1;
      m.fn_tslot[fi] = 0;
    }
  }

  /* Collect exportable C functions */
  m.exp_fn   = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  m.exp_widx = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  m.exp_tidx = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  if (G_HAD_ERR || !m.exp_fn || !m.exp_widx || !m.exp_tidx) return;
  for (fi = 0; fi < G_NFUNCS; fi++) {
    S2Global *g = &G_GLOBS[G_FUNCS[fi].gid];
    if (G_FUNCS[fi].reachable && !G_FUNCS[fi].is_rt && !g->is_static && !G_FUNCS[fi].is_vararg &&
        G_FUNCS[fi].nparams >= 0 && G_FUNCS[fi].nparams <= 8 &&
        G_FUNCS[fi].name && G_FUNCS[fi].name[0] != '_' &&
        strcmp(G_FUNCS[fi].name, "memory") != 0 &&
        strcmp(G_FUNCS[fi].name, "_start") != 0) {
      char pstr[16];
      int p, rvt, ok_exp = 1;
      int rk = (G_FUNCS[fi].type && G_FUNCS[fi].type->base) ? G_FUNCS[fi].type->base->kind : TY_INT;
      if (rk == TY_STRUCT || rk == TY_UNION) ok_exp = 0;
      for (p = 0; p < G_FUNCS[fi].nparams; p++) {
        int pk = G_FUNCS[fi].param_kinds[p];
        int vt;
        if (pk == TY_STRUCT || pk == TY_UNION) { ok_exp = 0; break; }
        vt = wasm_param_valtype(pk);
        pstr[p] = (vt == 0x7D) ? 'f' : ((vt == 0x7C) ? 'd' : ((vt == 0x7E) ? 'I' : 'i'));
      }
      if (!ok_exp) continue;
      rvt = wasm_ret_valtype(rk);
      m.exp_fn[m.nexp] = fi;
      m.exp_widx[m.nexp] = cur_widx++;
      m.exp_tidx[m.nexp] = wm_type_from_str(&m, pstr, G_FUNCS[fi].nparams, rvt);
      m.nexp++;
    }
  }

  /* Intern WASI import types */
  {
    long wasi_tidx[16];
    for (i = 0; i < m.nwasi; i++) {
      const S2WasiSpec *sp = &WASI_SPECS[m.wasi_used[i]];
      wasi_tidx[i] = wm_type_from_str(&m, sp->ptypes, sp->nparams, sp->has_ret ? 0x7F : 0);
    }

    /* 5. Patch .data copy with RK_ABS32 relocations */
    if (G_DATA.len > 0) {
      data_copy = (unsigned char *)s2_alloc(G_DATA.len);
      if (!data_copy || G_HAD_ERR) return;
      memcpy(data_copy, G_DATA.d, (size_t)G_DATA.len);
      for (ri = 0; ri < G_NRELS; ri++) {
        S2Reloc *r = &G_RELS[ri];
        unsigned long val = 0;
        if (r->sec != RSEC_DATA) continue;
        if (r->tsec == RT_RODATA) {
          val = (unsigned long)(m.ro_base + (long)r->addend);
        } else if (r->tsec == RT_DATA) {
          val = (unsigned long)(m.da_base + (long)r->addend);
        } else if (r->tsec == RT_BSS) {
          val = (unsigned long)(m.bss_base + (long)r->addend);
        } else if (r->tsec == RT_GLOB) {
          S2Global *g = &G_GLOBS[r->sym_id];
          if (g->is_func) {
            if (!(g->is_defined && g->fn_idx >= 0)) {
              s2_die2("undefined function pointer in wasm32: ", g->name);
              break;
            }
            val = (unsigned long)m.fn_tslot[g->fn_idx];
          } else if (g->is_bss) {
            val = (unsigned long)(m.bss_base + g->off + (long)r->addend);
          } else {
            val = (unsigned long)(m.da_base + g->off + (long)r->addend);
          }
        }
        if (r->off >= 0 && r->off + 4 <= G_DATA.len) {
          data_copy[r->off + 0] = (unsigned char)(val & 255UL);
          data_copy[r->off + 1] = (unsigned char)((val >> 8) & 255UL);
          data_copy[r->off + 2] = (unsigned char)((val >> 16) & 255UL);
          data_copy[r->off + 3] = (unsigned char)((val >> 24) & 255UL);
        }
      }
    }

    /* 6. Emit WASM binary sections */
    buf_n(out, magic, 8);

    /* Section 1: Type */
    {
      S2Buf s1; buf_init(&s1);
      w_uleb(&s1, (s2_u64)m.ntypes);
      for (i = 0; i < m.ntypes; i++) buf_n(&s1, m.types[i].d, m.types[i].len);
      w_sec(out, 1, &s1);
      s2_free(s1.d);
    }

    /* Section 2: Import (OMITTED completely in zero-import reactor mode!) */
    if (m.nwasi > 0) {
      S2Buf s2; buf_init(&s2);
      w_uleb(&s2, (s2_u64)m.nwasi);
      for (i = 0; i < m.nwasi; i++) {
        w_str(&s2, "wasi_snapshot_preview1");
        w_str(&s2, WASI_SPECS[m.wasi_used[i]].wasi_name);
        buf_b(&s2, 0x00);
        w_uleb(&s2, (s2_u64)wasi_tidx[i]);
      }
      w_sec(out, 2, &s2);
      s2_free(s2.d);
    }

    /* Section 3: Function */
    {
      S2Buf s3;
      long nlocal_fns = cur_widx - (long)m.nwasi;
      buf_init(&s3);
      w_uleb(&s3, (s2_u64)nlocal_fns);
      for (i = 0; i < m.nwasi; i++) w_uleb(&s3, (s2_u64)m.type_internal);
      if (!G_REACTOR) w_uleb(&s3, (s2_u64)m.type_void); /* _start */
      for (fi = 0; fi < G_NFUNCS; fi++) {
        if (G_FUNCS[fi].reachable) w_uleb(&s3, (s2_u64)m.type_internal);
      }
      for (i = 0; i < m.nexp; i++) w_uleb(&s3, (s2_u64)m.exp_tidx[i]);
      w_sec(out, 3, &s3);
      s2_free(s3.d);
    }

    /* Section 4: Table (funcref table, slot 0 = null, slots 1..ntab = reachable funcs) */
    {
      S2Buf s4; buf_init(&s4);
      w_uleb(&s4, 1);
      buf_b(&s4, 0x70); /* funcref */
      buf_b(&s4, 0x00); /* min only */
      w_uleb(&s4, (s2_u64)(1 + m.ntab));
      w_sec(out, 4, &s4);
      s2_free(s4.d);
    }

    /* Section 5: Memory */
    {
      S2Buf s5; buf_init(&s5);
      w_uleb(&s5, 1);
      if (G_REACTOR) {
        buf_b(&s5, 0x01); /* min + max (<= 256 pages / 16 MiB for Spell!) */
        w_uleb(&s5, (s2_u64)m.init_pages);
        w_uleb(&s5, 256);
      } else {
        buf_b(&s5, 0x00); /* min only (unbounded grow for self-hosting stage2.wasm!) */
        w_uleb(&s5, (s2_u64)m.init_pages);
      }
      w_sec(out, 5, &s5);
      s2_free(s5.d);
    }

    /* Section 6: Global ($sp = stack_top, $heap = heap_base) */
    {
      S2Buf s6; buf_init(&s6);
      w_uleb(&s6, 2);
      buf_b(&s6, 0x7F); buf_b(&s6, 0x01); w_i32_c(&s6, m.stack_top); buf_b(&s6, 0x0B);
      buf_b(&s6, 0x7F); buf_b(&s6, 0x01); w_i32_c(&s6, m.heap_base); buf_b(&s6, 0x0B);
      w_sec(out, 6, &s6);
      s2_free(s6.d);
    }

    /* Section 7: Export ("memory", optional "_start", + exportable C funcs) */
    {
      S2Buf s7; buf_init(&s7);
      w_uleb(&s7, (s2_u64)(1 + (G_REACTOR ? 0 : 1) + m.nexp));
      w_str(&s7, "memory"); buf_b(&s7, 0x02); w_uleb(&s7, 0);
      if (!G_REACTOR) {
        w_str(&s7, "_start"); buf_b(&s7, 0x00); w_uleb(&s7, (s2_u64)start_widx);
      }
      for (i = 0; i < m.nexp; i++) {
        w_str(&s7, G_FUNCS[m.exp_fn[i]].name);
        buf_b(&s7, 0x00);
        w_uleb(&s7, (s2_u64)m.exp_widx[i]);
      }
      w_sec(out, 7, &s7);
      s2_free(s7.d);
    }

    /* Section 9: Element (populate table[1..ntab]) */
    if (m.ntab > 0) {
      S2Buf s9; buf_init(&s9);
      w_uleb(&s9, 1);
      w_uleb(&s9, 0); w_i32_c(&s9, 1); buf_b(&s9, 0x0B);
      w_uleb(&s9, (s2_u64)m.ntab);
      for (i = 0; i < m.ntab; i++) w_uleb(&s9, (s2_u64)m.tab_widx[i]);
      w_sec(out, 9, &s9);
      s2_free(s9.d);
    }

    /* Section 10: Code */
    {
      S2Buf s10;
      long nlocal_fns = cur_widx - (long)m.nwasi;
      buf_init(&s10);
      w_uleb(&s10, (s2_u64)nlocal_fns);

      /* WASI bridges */
      for (i = 0; i < m.nwasi; i++) {
        S2Buf fb;
        int wi = m.wasi_used[i];
        buf_init(&fb);
        wasm_emit_wasi_bridge(&fb, m.wasi_raw_fidx[wi], &WASI_SPECS[wi]);
        w_uleb(&s10, (s2_u64)fb.len); buf_n(&s10, fb.d, fb.len);
        s2_free(fb.d);
      }

      /* _start (WASI CLI mode) */
      if (!G_REACTOR) {
        S2Buf fb; buf_init(&fb);
        buf_b(&fb, 0); /* 0 extra locals */
        if (wasi_start_fn >= 0 && m.fn_widx[wasi_start_fn] >= 0) {
          buf_b(&fb, 0x10); w_uleb(&fb, (s2_u64)m.fn_widx[wasi_start_fn]);
          buf_b(&fb, 0x1A); /* drop i64 */
        } else if (main_fn >= 0 && m.fn_widx[main_fn] >= 0) {
          /* Allocate 16 bytes for (argc=0, argv=0), call main, proc_exit(rc) */
          s2w_gget(&fb, 0); w_i32_c(&fb, 16); buf_b(&fb, 0x6B); s2w_gset(&fb, 0);
          s2w_gget(&fb, 0); w_i64_c(&fb, 0); w_memop(&fb, 0x37, 0);
          s2w_gget(&fb, 0); w_i64_c(&fb, 0); w_memop(&fb, 0x37, 8);
          buf_b(&fb, 0x10); w_uleb(&fb, (s2_u64)m.fn_widx[main_fn]);
          buf_b(&fb, 0xA7); /* i32.wrap_i64 */
          buf_b(&fb, 0x10); w_uleb(&fb, (s2_u64)m.wasi_raw_fidx[0]); /* proc_exit */
          buf_b(&fb, 0x00); /* unreachable */
        } else {
          w_i32_c(&fb, 0);
          buf_b(&fb, 0x10); w_uleb(&fb, (s2_u64)m.wasi_raw_fidx[0]);
          buf_b(&fb, 0x00);
        }
        buf_b(&fb, 0x0B);
        w_uleb(&s10, (s2_u64)fb.len); buf_n(&s10, fb.d, fb.len);
        s2_free(fb.d);
      }

      /* Reachable C functions */
      for (fi = 0; fi < G_NFUNCS && !G_HAD_ERR; fi++) {
        if (G_FUNCS[fi].reachable) {
          S2Buf fb; buf_init(&fb);
          wasm_emit_func_body(&m, &G_FUNCS[fi], &fb);
          w_uleb(&s10, (s2_u64)fb.len); buf_n(&s10, fb.d, fb.len);
          s2_free(fb.d);
        }
      }

      /* Export wrapper thunks */
      for (i = 0; i < m.nexp && !G_HAD_ERR; i++) {
        S2Buf fb;
        long efi = m.exp_fn[i];
        buf_init(&fb);
        wasm_emit_export_thunk(&m, &G_FUNCS[efi], m.fn_widx[efi], &fb);
        w_uleb(&s10, (s2_u64)fb.len); buf_n(&s10, fb.d, fb.len);
        s2_free(fb.d);
      }

      w_sec(out, 10, &s10);
      s2_free(s10.d);
    }

    /* Section 11: Data (emit .rodata and .data as separate compact active segments; .bss is 0 bytes!) */
    {
      int nsegs = (G_RODATA.len > 0 ? 1 : 0) + (G_DATA.len > 0 ? 1 : 0);
      if (nsegs > 0) {
        S2Buf s11; buf_init(&s11);
        w_uleb(&s11, (s2_u64)nsegs);
        if (G_RODATA.len > 0) {
          w_uleb(&s11, 0); w_i32_c(&s11, m.ro_base); buf_b(&s11, 0x0B);
          w_uleb(&s11, (s2_u64)G_RODATA.len);
          buf_n(&s11, G_RODATA.d, G_RODATA.len);
        }
        if (G_DATA.len > 0) {
          w_uleb(&s11, 0); w_i32_c(&s11, m.da_base); buf_b(&s11, 0x0B);
          w_uleb(&s11, (s2_u64)G_DATA.len);
          buf_n(&s11, data_copy, G_DATA.len);
        }
        w_sec(out, 11, &s11);
        s2_free(s11.d);
      }
    }
  }

  if (data_copy) s2_free(data_copy);
  for (i = 0; i < m.ntypes; i++) s2_free(m.types[i].d);
  s2_free(m.types);
  s2_free(m.fn_widx);
  s2_free(m.fn_tslot);
  s2_free(m.tab_widx);
  s2_free(m.exp_fn);
  s2_free(m.exp_widx);
  s2_free(m.exp_tidx);
}

#ifndef S2_EMBEDDED
void write_wasm32(const char *out_path) {
  S2Buf mod;
  buf_init(&mod);
  emit_wasm32_buf(&mod);
  if (G_HAD_ERR) { s2_free(mod.d); return; }
  s2_write_file(out_path, mod.d, mod.len, 0);
  s2_free(mod.d);
}
#endif
