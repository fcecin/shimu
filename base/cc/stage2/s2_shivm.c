/* ============================================================================
 * base/cc/stage2/s2_shivm.c — Clean-Room Stage-2 C99 -> shivm/0 (.svm) Backend
 *
 * Directly lowers Stage-2's 28-opcode stack-machine IR to plain-text shivm/0
 * bytecode (`SHIV0 <count> ...`) with zero external assembler or linker.
 *
 * Memory layout (32-bit little-endian, ILP32 default, growable via SYS 7):
 *   0..15             NULL guard (zeroed)
 *   16..95            VM runtime register block (SP, FP, V0, V1, A0..A5, HEAP)
 *   96..1048671       1 MiB C shadow stack (grows down from 1048672)
 *   ro_base..         .rodata (initialized at startup, zero words skipped)
 *   da_base..         .data   (relocated with RK_ABS32, zero words skipped)
 *   bss_base..        .bss    (0 words emitted; shivm zero-initializes MEM[])
 *   heap_base..       Heap managed by S2_CORE_RT over SYS 6 / SYS 7
 *
 * Function pointers are native shivm/0 bytecode PCs (> 0) called via ICALL.
 * IEEE-754 float/double ops dispatch to pure-integer C helpers in s2_shivm_rt.c
 * (automatically DCE'd by collect_imports() when a program uses no floats).
 *
 * Strict portable C89 (zero literal double-dash-gt sequences for HTML5 safety).
 * ============================================================================ */

#include "s2.h"

/* ---- shivm/0 Opcodes (0..29) --------------------------------------------- */

#define SV_HALT  0
#define SV_PUSH  1
#define SV_DUP   2
#define SV_DROP  3
#define SV_SWAP  4
#define SV_OVER  5
#define SV_ADD   6
#define SV_SUB   7
#define SV_MUL   8
#define SV_DIV   9
#define SV_MOD   10
#define SV_LT    11
#define SV_EQ    12
#define SV_BAND  13
#define SV_BOR   14
#define SV_BXOR  15
#define SV_SHL   16
#define SV_SHR   17
#define SV_LD8   18
#define SV_ST8   19
#define SV_LD32  20
#define SV_ST32  21
#define SV_JMP   22
#define SV_JZ    23
#define SV_CALL  24
#define SV_RET   25
#define SV_TOR   26
#define SV_FROMR 27
#define SV_ICALL 28
#define SV_SYS   29

/* ---- Fixed Runtime Register Addresses in MEM[16..95] --------------------- */

#define SV_REG_SP    16
#define SV_REG_FP    20
#define SV_REG_V0L   24
#define SV_REG_V0H   28
#define SV_REG_V1L   32
#define SV_REG_V1H   36
#define SV_REG_A0    40
#define SV_REG_A1    44
#define SV_REG_A2    48
#define SV_REG_A3    52
#define SV_REG_A4    56
#define SV_REG_A5    60
#define SV_REG_A6    64
#define SV_REG_A7    68
#define SV_REG_HEAP  72
#define SV_STACK_LIM 96
#define SV_STACK_SZ  8388608L
#define SV_INIT_MEM  16777216L

/* ---- Module Context & Patch Tables --------------------------------------- */

typedef struct S2SvPatch {
  long code_pos;
  long target;
} S2SvPatch;

typedef struct S2SvMod {
  long *w;
  long  len;
  long  cap;

  long  stack_top;
  long  ro_base;
  long  da_base;
  long  bss_base;
  long  heap_base;

  long *fn_pc;       /* G_NFUNCS -> bytecode PC (0 if unreachable) */
  S2SvPatch *fpatch; /* cross-function call / fnptr patches */
  long  nfpatch;
  long  cfpatch;

  /* Runtime helper PCs */
  long h_w4;
  long h_enter;
  long h_leave;
  long h_cp_param;
  long h_arg_cp;
  long h_st_v0_fp;
  long h_ld_v0_fp;
  long h_ld_v1_fp;
  long h_lea_fp;
  long h_imm32u;
  long h_imm32s;
  long h_imm64;
  long h_ld8u, h_ld8s, h_ld16u, h_ld16s, h_ld32s, h_ld32u, h_ld64;
  long h_loc_ld8u, h_loc_ld8s, h_loc_ld16u, h_loc_ld16s, h_loc_ld32s, h_loc_ld32u, h_loc_ld64;
  long h_st8, h_st16, h_st32, h_st64;
  long h_memcpy, h_zero;
  long h_canon_bool, h_canon_i8, h_canon_u8, h_canon_i16, h_canon_u16, h_canon_i32, h_canon_u32;
  long h_sar32;
  long h_udivmod32;
  long h_add32, h_sub32, h_mul32, h_sdiv32, h_smod32, h_udiv32, h_umod32;
  long h_and32, h_or32, h_xor32, h_shl32, h_shr32, h_sar32_v;
  long h_eq32, h_ne32, h_slt32, h_sgt32, h_sle32, h_sge32;
  long h_ult32, h_ugt32, h_ule32, h_uge32;
  long h_add64, h_sub64, h_mul64, h_and64, h_or64, h_xor64;
  long h_shl64, h_shr64, h_sar64;
  long h_eq64, h_ne64, h_slt64, h_sgt64, h_sle64, h_sge64;
  long h_ult64, h_ugt64, h_ule64, h_uge64;
  long h_udivmod64, h_udiv64, h_umod64, h_sdiv64, h_smod64;
  long h_neg64, h_not64, h_lnot64;
  long h_bswap32, h_bswap64;
  long h_scale_v1;
  long h_arg2_v1_v0; /* store V1 -> [SP+0], V0 -> [SP+8] */
  long h_arg1_v0;    /* store V0 -> [SP+0] */
  long h_arg2_v0_0;  /* store V0 -> [SP+0], 0 -> [SP+8] */
  long h_va_arg_step;
} S2SvMod;

static long sv_i32(s2_i64 v) {
  unsigned long u = (unsigned long)(v & (s2_i64)0xFFFFFFFFUL);
  if (u >= 0x80000000UL) return (long)(u - 0x80000000UL) - 2147483647L - 1L;
  return (long)u;
}

static void sv_w(S2SvMod *m, s2_i64 v) {
  if (G_HAD_ERR) return;
  if (m->len >= m->cap) {
    long nc = m->cap ? m->cap * 2 : 4096;
    long *nw = (long *)s2_realloc(m->w, nc * (long)sizeof(long));
    if (!nw) return;
    m->w = nw;
    m->cap = nc;
  }
  m->w[m->len++] = sv_i32(v);
}

static void sv_op(S2SvMod *m, int op) { sv_w(m, (s2_i64)op); }
static void sv_push(S2SvMod *m, s2_i64 v) { sv_op(m, SV_PUSH); sv_w(m, v); }
static void sv_jmp(S2SvMod *m, long tgt) { sv_op(m, SV_JMP); sv_w(m, (s2_i64)tgt); }
static void sv_call(S2SvMod *m, long tgt) { sv_op(m, SV_CALL); sv_w(m, (s2_i64)tgt); }

static long sv_jmp_fwd(S2SvMod *m) {
  long p;
  sv_op(m, SV_JMP);
  p = m->len;
  sv_w(m, 0);
  return p;
}

static long sv_jz_fwd(S2SvMod *m) {
  long p;
  sv_op(m, SV_JZ);
  p = m->len;
  sv_w(m, 0);
  return p;
}

static void sv_patch_here(S2SvMod *m, long pos) {
  if (!G_HAD_ERR && pos >= 0 && pos < m->len) m->w[pos] = m->len;
}

static void sv_add_fpatch(S2SvMod *m, long pos, long fn_idx) {
  if (G_HAD_ERR) return;
  if (m->nfpatch >= m->cfpatch) {
    long nc = m->cfpatch ? m->cfpatch * 2 : 512;
    S2SvPatch *np = (S2SvPatch *)s2_realloc(m->fpatch, nc * (long)sizeof(S2SvPatch));
    if (!np) return;
    m->fpatch = np;
    m->cfpatch = nc;
  }
  m->fpatch[m->nfpatch].code_pos = pos;
  m->fpatch[m->nfpatch].target = fn_idx;
  m->nfpatch++;
}

static void sv_call_fn(S2SvMod *m, long fn_idx) {
  sv_op(m, SV_CALL);
  sv_add_fpatch(m, m->len, fn_idx);
  sv_w(m, 0);
}

static void sv_push_fn(S2SvMod *m, long fn_idx) {
  sv_op(m, SV_PUSH);
  sv_add_fpatch(m, m->len, fn_idx);
  sv_w(m, 0);
}

static void sv_rget(S2SvMod *m, long reg) { sv_push(m, reg); sv_op(m, SV_LD32); }
static void sv_rset(S2SvMod *m, long reg) { sv_push(m, reg); sv_op(m, SV_SWAP); sv_op(m, SV_ST32); }
static void sv_rset_imm(S2SvMod *m, long reg, s2_i64 v) { sv_push(m, reg); sv_push(m, v); sv_op(m, SV_ST32); }

/* Push (a < b) unsigned 32-bit onto stack from ( a b -- 0|1 ) */
static void sv_emit_ult32_tos(S2SvMod *m) {
  sv_push(m, (s2_i64)0x80000000UL); sv_op(m, SV_BXOR);
  sv_op(m, SV_SWAP);
  sv_push(m, (s2_i64)0x80000000UL); sv_op(m, SV_BXOR);
  sv_op(m, SV_SWAP);
  sv_op(m, SV_LT);
}

/* Sign-extend TOS i32 to hi word: ( x -- x (x<0?-1:0) ) */
static void sv_emit_sext_hi(S2SvMod *m) {
  sv_op(m, SV_DUP);
  sv_push(m, 0); sv_op(m, SV_LT);
  sv_push(m, 0); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
}

static int sv_is_flt(int k) { return k == TY_FLOAT || k == TY_DOUBLE; }
static int sv_is_u(int k) {
  return k == TY_BOOL || k == TY_UCHAR || k == TY_USHORT || k == TY_UINT ||
         k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}
static int sv_is_64(int k) { return k == TY_LONG || k == TY_ULONG; }

static int sv_is_intrinsic(const char *nm) {
  return strcmp(nm, "__wasm_memory_size") == 0 ||
         strcmp(nm, "__wasm_memory_grow") == 0 ||
         strcmp(nm, "__wasm_heap_base") == 0 ||
         strcmp(nm, "__shivm_heap_base") == 0 ||
         strcmp(nm, "__shivm_sys0") == 0 ||
         strcmp(nm, "__shivm_sys1") == 0 ||
         strcmp(nm, "__shivm_sys2") == 0 ||
         strcmp(nm, "__shivm_sys3") == 0 ||
         strcmp(nm, "__shivm_sys4") == 0 ||
         strcmp(nm, "__shivm_sys5") == 0 ||
         strcmp(nm, "__shivm_sys6") == 0 ||
         strcmp(nm, "__shivm_sys7") == 0 ||
         strcmp(nm, "__shivm_sys8") == 0 ||
         strcmp(nm, "__shivm_halt") == 0;
}

static long sv_find_fn(const char *name) {
  long gid = find_global(name);
  if (gid >= 0 && G_GLOBS[gid].is_defined && G_GLOBS[gid].fn_idx >= 0) {
    return G_GLOBS[gid].fn_idx;
  }
  s2_die2("missing shivm runtime helper: ", name);
  return 0;
}

/* ---- Runtime Assembly Helpers (Emitted Once) ----------------------------- */

static void sv_emit_helpers(S2SvMod *m) {
  long p1, p2, p3, p4, loop_top;

  /* h_w4: ( addr val -- addr+4 ) */
  m->h_w4 = m->len;
  sv_op(m, SV_OVER); sv_op(m, SV_SWAP); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_RET);

  /* h_enter: ( frame_tot saved_fp_off -- ) */
  m->h_enter = m->len;
  sv_op(m, SV_TOR); sv_op(m, SV_TOR);
  sv_rget(m, SV_REG_FP);
  sv_rget(m, SV_REG_SP);
  sv_op(m, SV_DUP); sv_rset(m, SV_REG_FP);
  sv_op(m, SV_DUP); sv_op(m, SV_FROMR); sv_op(m, SV_SUB);
  sv_op(m, SV_DUP); sv_push(m, SV_STACK_LIM); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_push(m, 2); sv_op(m, SV_HALT);
  sv_patch_here(m, p1);
  sv_rset(m, SV_REG_SP);
  sv_op(m, SV_FROMR); sv_op(m, SV_SUB);
  sv_op(m, SV_SWAP); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* h_leave: tail-jumped ( saved_fp_off -- ) */
  m->h_leave = m->len;
  sv_rget(m, SV_REG_FP);
  sv_op(m, SV_DUP); sv_rset(m, SV_REG_SP);
  sv_op(m, SV_SWAP); sv_op(m, SV_SUB); sv_op(m, SV_LD32);
  sv_rset(m, SV_REG_FP);
  sv_op(m, SV_RET);

  /* h_cp_param: ( src_off dst_off -- ) copy 8B from FP+src to FP+dst */
  m->h_cp_param = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_SWAP); sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_OVER); sv_op(m, SV_OVER); sv_op(m, SV_LD32); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32);
  sv_op(m, SV_SWAP); sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_SWAP); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* h_arg_cp: ( src_fp_off dst_sp_off -- ) copy 8B from FP+src to SP+dst */
  m->h_arg_cp = m->len;
  sv_rget(m, SV_REG_SP); sv_op(m, SV_ADD);
  sv_op(m, SV_SWAP); sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_OVER); sv_op(m, SV_OVER); sv_op(m, SV_LD32); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32);
  sv_op(m, SV_SWAP); sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_SWAP); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* h_st_v0_fp: ( off -- ) [FP+off] = V0 (preserves V0) */
  m->h_st_v0_fp = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_DUP); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0H); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* h_ld_v0_fp: ( off -- ) V0 = [FP+off] */
  m->h_ld_v0_fp = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_DUP); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0L);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* h_ld_v1_fp: ( off -- ) V1 = [FP+off] */
  m->h_ld_v1_fp = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_DUP); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V1L);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V1H);
  sv_op(m, SV_RET);

  /* h_lea_fp: ( off -- ) V0 = (u32)(FP + off) */
  m->h_lea_fp = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_rset(m, SV_REG_V0L);
  sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  /* h_imm32u: ( lo -- ) V0 = (lo, 0) */
  m->h_imm32u = m->len;
  sv_rset(m, SV_REG_V0L);
  sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  /* h_imm32s: ( lo -- ) V0 = (lo, lo<0?-1:0) */
  m->h_imm32s = m->len;
  sv_emit_sext_hi(m);
  sv_rset(m, SV_REG_V0H);
  sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  /* h_imm64: ( lo hi -- ) V0 = (lo, hi) */
  m->h_imm64 = m->len;
  sv_rset(m, SV_REG_V0H);
  sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  /* ---- Load helpers (V0 = load(V0L)) ---- */
  m->h_ld8u = m->len;
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_LD8); sv_rset(m, SV_REG_V0L);
  sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_ld8s = m->len;
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_LD8);
  sv_op(m, SV_DUP); sv_push(m, 128); sv_op(m, SV_BAND);
  p1 = sv_jz_fwd(m);
  sv_push(m, -256); sv_op(m, SV_BOR);
  sv_patch_here(m, p1);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_ld16u = m->len;
  sv_rget(m, SV_REG_V0L);
  sv_op(m, SV_DUP); sv_op(m, SV_LD8);
  sv_op(m, SV_SWAP); sv_push(m, 1); sv_op(m, SV_ADD); sv_op(m, SV_LD8);
  sv_push(m, 8); sv_op(m, SV_SHL); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_ld16s = m->len;
  sv_rget(m, SV_REG_V0L);
  sv_op(m, SV_DUP); sv_op(m, SV_LD8);
  sv_op(m, SV_SWAP); sv_push(m, 1); sv_op(m, SV_ADD); sv_op(m, SV_LD8);
  sv_push(m, 8); sv_op(m, SV_SHL); sv_op(m, SV_BOR);
  sv_op(m, SV_DUP); sv_push(m, 32768); sv_op(m, SV_BAND);
  p1 = sv_jz_fwd(m);
  sv_push(m, -65536); sv_op(m, SV_BOR);
  sv_patch_here(m, p1);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_ld32s = m->len;
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_LD32);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_ld32u = m->len;
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_LD32);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_ld64 = m->len;
  sv_rget(m, SV_REG_V0L);
  sv_op(m, SV_DUP); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0L);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* ---- Fused local load helpers ( off -- ) V0 = load(FP + off) ---- */
  m->h_loc_ld8u = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_op(m, SV_LD8);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_loc_ld8s = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_rset(m, SV_REG_V0L); sv_jmp(m, m->h_ld8s);

  m->h_loc_ld16u = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_rset(m, SV_REG_V0L); sv_jmp(m, m->h_ld16u);

  m->h_loc_ld16s = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_rset(m, SV_REG_V0L); sv_jmp(m, m->h_ld16s);

  m->h_loc_ld32s = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_op(m, SV_LD32);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  m->h_loc_ld32u = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD); sv_op(m, SV_LD32);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_loc_ld64 = m->len;
  sv_rget(m, SV_REG_FP); sv_op(m, SV_ADD);
  sv_op(m, SV_DUP); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0L);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_op(m, SV_LD32); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* ---- Store helpers (*(ty*)V1L = V0, preserves V0) ---- */
  m->h_st8 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST8);
  sv_op(m, SV_RET);

  m->h_st16 = m->len;
  sv_rget(m, SV_REG_V1L); sv_op(m, SV_DUP);
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST8);
  sv_push(m, 1); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_V0L); sv_push(m, 8); sv_op(m, SV_SHR); sv_op(m, SV_ST8);
  sv_op(m, SV_RET);

  m->h_st32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  m->h_st64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_op(m, SV_DUP);
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0H); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* ---- h_memcpy: ( n -- ) copy n bytes from V0L to V1L, leave V0 = (V1L, 0) ---- */
  m->h_memcpy = m->len;
  sv_rset(m, SV_REG_A0); /* n */
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_A1); /* dst */
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A2); /* src */
  sv_rset_imm(m, SV_REG_A3, 0); /* i */
  /* 4-byte word loop (shivm LD32/ST32 is unaligned-safe!) */
  loop_top = m->len;
  sv_rget(m, SV_REG_A3); sv_push(m, 3); sv_op(m, SV_ADD); sv_rget(m, SV_REG_A0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A3); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_A2); sv_rget(m, SV_REG_A3); sv_op(m, SV_ADD); sv_op(m, SV_LD32);
  sv_op(m, SV_ST32);
  sv_rget(m, SV_REG_A3); sv_push(m, 4); sv_op(m, SV_ADD); sv_rset(m, SV_REG_A3);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  /* 1-byte tail loop */
  loop_top = m->len;
  sv_rget(m, SV_REG_A3); sv_rget(m, SV_REG_A0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A3); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_A2); sv_rget(m, SV_REG_A3); sv_op(m, SV_ADD); sv_op(m, SV_LD8);
  sv_op(m, SV_ST8);
  sv_rget(m, SV_REG_A3); sv_push(m, 1); sv_op(m, SV_ADD); sv_rset(m, SV_REG_A3);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_A1); sv_rset(m, SV_REG_V0L);
  sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  /* ---- h_zero: ( n -- ) memset(V0L, 0, n), preserves V0 ---- */
  m->h_zero = m->len;
  sv_rset(m, SV_REG_A0); /* n */
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A1); /* dst */
  sv_rset_imm(m, SV_REG_A2, 0); /* i */
  loop_top = m->len;
  sv_rget(m, SV_REG_A2); sv_push(m, 3); sv_op(m, SV_ADD); sv_rget(m, SV_REG_A0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A2); sv_op(m, SV_ADD);
  sv_push(m, 0); sv_op(m, SV_ST32);
  sv_rget(m, SV_REG_A2); sv_push(m, 4); sv_op(m, SV_ADD); sv_rset(m, SV_REG_A2);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  loop_top = m->len;
  sv_rget(m, SV_REG_A2); sv_rget(m, SV_REG_A0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A2); sv_op(m, SV_ADD);
  sv_push(m, 0); sv_op(m, SV_ST8);
  sv_rget(m, SV_REG_A2); sv_push(m, 1); sv_op(m, SV_ADD); sv_rset(m, SV_REG_A2);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  sv_op(m, SV_RET);

  /* ---- Canonicalization helpers on V0 ---- */
  m->h_canon_bool = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR);
  sv_push(m, 0); sv_op(m, SV_EQ);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_canon_i8 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 255); sv_op(m, SV_BAND);
  sv_op(m, SV_DUP); sv_push(m, 128); sv_op(m, SV_BAND);
  p1 = sv_jz_fwd(m);
  sv_push(m, -256); sv_op(m, SV_BOR);
  sv_patch_here(m, p1);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_canon_u8 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 255); sv_op(m, SV_BAND);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_canon_i16 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 65535); sv_op(m, SV_BAND);
  sv_op(m, SV_DUP); sv_push(m, 32768); sv_op(m, SV_BAND);
  p1 = sv_jz_fwd(m);
  sv_push(m, -65536); sv_op(m, SV_BOR);
  sv_patch_here(m, p1);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_canon_u16 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 65535); sv_op(m, SV_BAND);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_canon_i32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 0); sv_op(m, SV_LT);
  sv_push(m, 0); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_canon_u32 = m->len;
  sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  /* ---- h_sar32: ( a s -- res ) arithmetic right shift 32-bit ---- */
  m->h_sar32 = m->len;
  sv_push(m, 31); sv_op(m, SV_BAND); /* ( a s ) */
  sv_op(m, SV_DUP);
  p1 = sv_jz_fwd(m);
  /* s != 0: stack ( a s ) */
  sv_op(m, SV_OVER); sv_op(m, SV_OVER); sv_op(m, SV_SHR); /* ( a s r ) */
  sv_op(m, SV_TOR); /* ( a s ) R:( r ) */
  sv_op(m, SV_SWAP); sv_push(m, 0); sv_op(m, SV_LT); /* ( s is_neg ) */
  p2 = sv_jz_fwd(m);
  /* negative: fill top s bits with 1s: (-1 << (32 - s)) */
  sv_push(m, 32); sv_op(m, SV_SWAP); sv_op(m, SV_SUB); /* ( 32-s ) */
  sv_push(m, -1); sv_op(m, SV_SWAP); sv_op(m, SV_SHL); /* ( mask ) */
  sv_op(m, SV_FROMR); sv_op(m, SV_BOR); sv_op(m, SV_RET);
  sv_patch_here(m, p2);
  sv_op(m, SV_DROP); sv_op(m, SV_FROMR); sv_op(m, SV_RET);
  sv_patch_here(m, p1);
  sv_op(m, SV_DROP); sv_op(m, SV_RET);

  /* ---- h_udivmod32: A0=n, A1=d -> A2=q, A3=r ---- */
  m->h_udivmod32 = m->len;
  sv_rget(m, SV_REG_A1);
  p1 = sv_jz_fwd(m);
  p2 = sv_jmp_fwd(m);
  sv_patch_here(m, p1);
  sv_push(m, 2); sv_op(m, SV_HALT); /* div by zero trap */
  sv_patch_here(m, p2);
  sv_rset_imm(m, SV_REG_A2, 0); /* q = 0 */
  sv_rset_imm(m, SV_REG_A3, 0); /* r = 0 */
  sv_rset_imm(m, SV_REG_A4, 32); /* i = 32 */
  loop_top = m->len;
  sv_rget(m, SV_REG_A4);
  p1 = sv_jz_fwd(m);
  /* A5 = (r < 0) signed, i.e. bit 31 of r before shift */
  sv_rget(m, SV_REG_A3); sv_push(m, 0); sv_op(m, SV_LT); sv_rset(m, SV_REG_A5);
  /* bit = (n < 0) signed; n <<= 1 */
  sv_rget(m, SV_REG_A0); sv_push(m, 0); sv_op(m, SV_LT); /* ( bit ) */
  sv_rget(m, SV_REG_A0); sv_push(m, 1); sv_op(m, SV_SHL); sv_rset(m, SV_REG_A0);
  /* r = (r << 1) | bit */
  sv_rget(m, SV_REG_A3); sv_push(m, 1); sv_op(m, SV_SHL); sv_op(m, SV_BOR); sv_rset(m, SV_REG_A3);
  /* q <<= 1 */
  sv_rget(m, SV_REG_A2); sv_push(m, 1); sv_op(m, SV_SHL); sv_rset(m, SV_REG_A2);
  /* if (A5 != 0 || !ult32(r, d)) { r -= d; q |= 1; } */
  sv_rget(m, SV_REG_A5);
  p2 = sv_jz_fwd(m);
  p3 = sv_jmp_fwd(m); /* A5 != 0 -> do_sub */
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_A3); sv_rget(m, SV_REG_A1); sv_emit_ult32_tos(m); /* 1 if r < d */
  p4 = sv_jz_fwd(m); /* 0 -> r >= d -> do_sub */
  p2 = sv_jmp_fwd(m); /* skip_sub */
  sv_patch_here(m, p3);
  sv_patch_here(m, p4);
  sv_rget(m, SV_REG_A3); sv_rget(m, SV_REG_A1); sv_op(m, SV_SUB); sv_rset(m, SV_REG_A3);
  sv_rget(m, SV_REG_A2); sv_push(m, 1); sv_op(m, SV_BOR); sv_rset(m, SV_REG_A2);
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_A4); sv_push(m, 1); sv_op(m, SV_SUB); sv_rset(m, SV_REG_A4);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  sv_op(m, SV_RET);

  /* ---- 32-bit Binop Helpers (V0L = V1L op V0L; caller canonicalizes) ---- */
  m->h_add32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ADD); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_sub32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_mul32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_MUL); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_sdiv32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_DIV); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_smod32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_MOD); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_udiv32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A1);
  sv_call(m, m->h_udivmod32);
  sv_rget(m, SV_REG_A2); sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_umod32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A1);
  sv_call(m, m->h_udivmod32);
  sv_rget(m, SV_REG_A3); sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_and32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BAND); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_or32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_xor32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BXOR); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_shl32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SHL); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_shr32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SHR); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);
  m->h_sar32_v = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_call(m, m->h_sar32); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  /* ---- 32-bit Comparisons (leave V0 = 0|1, V0H = 0) ---- */
  m->h_eq32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_EQ);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_ne32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_EQ);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_slt32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_LT);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_sgt32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_op(m, SV_LT);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_sle32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_op(m, SV_LT);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_sge32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_LT);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_ult32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_emit_ult32_tos(m);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_ugt32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_emit_ult32_tos(m);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_ule32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_emit_ult32_tos(m);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);
  m->h_uge32 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_emit_ult32_tos(m);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  /* ---- 64-bit Arithmetic Helpers (V0 = V1 op V0) ---- */
  /* h_add64: rL = aL + bL; carry = ult32(rL, aL); rH = aH + bH + carry */
  m->h_add64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_op(m, SV_DUP);
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_ADD); /* ( aL rL ) */
  sv_op(m, SV_DUP); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_SWAP); sv_emit_ult32_tos(m); /* ( carry ) */
  sv_rget(m, SV_REG_V1H); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_V0H); sv_op(m, SV_ADD);
  sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* h_sub64: borrow = ult32(aL, bL); rL = aL - bL; rH = aH - bH - borrow */
  m->h_sub64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_emit_ult32_tos(m); /* ( borrow ) */
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_SUB);
  sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
  sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* h_mul64: exact 64x64->64 using 16-bit limbs of aL, bL */
  m->h_mul64 = m->len;
  /* A0=a0, A1=a1, A2=b0, A3=b1 */
  sv_rget(m, SV_REG_V1L); sv_push(m, 65535); sv_op(m, SV_BAND); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_V1L); sv_push(m, 16); sv_op(m, SV_SHR); sv_rset(m, SV_REG_A1);
  sv_rget(m, SV_REG_V0L); sv_push(m, 65535); sv_op(m, SV_BAND); sv_rset(m, SV_REG_A2);
  sv_rget(m, SV_REG_V0L); sv_push(m, 16); sv_op(m, SV_SHR); sv_rset(m, SV_REG_A3);
  /* A4=p00, A5=p01, A6=p10, A7=p11 */
  sv_rget(m, SV_REG_A0); sv_rget(m, SV_REG_A2); sv_op(m, SV_MUL); sv_rset(m, SV_REG_A4);
  sv_rget(m, SV_REG_A0); sv_rget(m, SV_REG_A3); sv_op(m, SV_MUL); sv_rset(m, SV_REG_A5);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A2); sv_op(m, SV_MUL); sv_rset(m, SV_REG_A6);
  sv_rget(m, SV_REG_A1); sv_rget(m, SV_REG_A3); sv_op(m, SV_MUL); sv_rset(m, SV_REG_A7);
  /* mid = (p00>>>16) + (p01&65535) + (p10&65535) -> A0 */
  sv_rget(m, SV_REG_A4); sv_push(m, 16); sv_op(m, SV_SHR);
  sv_rget(m, SV_REG_A5); sv_push(m, 65535); sv_op(m, SV_BAND); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_A6); sv_push(m, 65535); sv_op(m, SV_BAND); sv_op(m, SV_ADD);
  sv_rset(m, SV_REG_A0);
  /* rH = p11 + (p01>>>16) + (p10>>>16) + (mid>>>16) + V1L*V0H + V1H*V0L */
  sv_rget(m, SV_REG_A7);
  sv_rget(m, SV_REG_A5); sv_push(m, 16); sv_op(m, SV_SHR); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_A6); sv_push(m, 16); sv_op(m, SV_SHR); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_A0); sv_push(m, 16); sv_op(m, SV_SHR); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0H); sv_op(m, SV_MUL); sv_op(m, SV_ADD);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0L); sv_op(m, SV_MUL); sv_op(m, SV_ADD);
  sv_rset(m, SV_REG_V0H);
  /* rL = (p00 & 65535) | (mid << 16) */
  sv_rget(m, SV_REG_A4); sv_push(m, 65535); sv_op(m, SV_BAND);
  sv_rget(m, SV_REG_A0); sv_push(m, 16); sv_op(m, SV_SHL);
  sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);

  m->h_and64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BAND); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BAND); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_or64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_xor64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BXOR); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BXOR); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* ---- 64-bit Shifts (V0 = V1 << / >>> / >> (V0L & 63)) ---- */
  m->h_shl64 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 63); sv_op(m, SV_BAND); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_A0);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_LT);
  p2 = sv_jz_fwd(m);
  /* 1..31 */
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_A0); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_V1L); sv_push(m, 32); sv_rget(m, SV_REG_A0); sv_op(m, SV_SUB); sv_op(m, SV_SHR);
  sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0H);
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_A0); sv_op(m, SV_SHL); sv_rset(m, SV_REG_V0L);
  sv_op(m, SV_RET);
  /* 32..63 */
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_SUB); sv_op(m, SV_SHL);
  sv_rset(m, SV_REG_V0H); sv_rset_imm(m, SV_REG_V0L, 0);
  sv_op(m, SV_RET);
  /* s == 0 */
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_shr64 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 63); sv_op(m, SV_BAND); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_A0);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_LT);
  p2 = sv_jz_fwd(m);
  /* 1..31 */
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_A0); sv_op(m, SV_SHR);
  sv_rget(m, SV_REG_V1H); sv_push(m, 32); sv_rget(m, SV_REG_A0); sv_op(m, SV_SUB); sv_op(m, SV_SHL);
  sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_A0); sv_op(m, SV_SHR); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);
  /* 32..63 */
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_SUB); sv_op(m, SV_SHR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);
  /* s == 0 */
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_sar64 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, 63); sv_op(m, SV_BAND); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_A0);
  p1 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_LT);
  p2 = sv_jz_fwd(m);
  /* 1..31 */
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_A0); sv_op(m, SV_SHR);
  sv_rget(m, SV_REG_V1H); sv_push(m, 32); sv_rget(m, SV_REG_A0); sv_op(m, SV_SUB); sv_op(m, SV_SHL);
  sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_A0); sv_call(m, m->h_sar32); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);
  /* 32..63 */
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_A0); sv_push(m, 32); sv_op(m, SV_SUB);
  sv_call(m, m->h_sar32); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_push(m, 0); sv_op(m, SV_LT);
  sv_push(m, 0); sv_op(m, SV_SWAP); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);
  /* s == 0 */
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* ---- 64-bit Comparisons ---- */
  m->h_eq64 = m->len;
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_EQ);
  sv_op(m, SV_BAND); sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_ne64 = m->len;
  sv_call(m, m->h_eq64);
  sv_push(m, 1); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  /* h_slt64: (V1H < V0H) | ((V1H == V0H) & ult32(V1L, V0L)) */
  m->h_slt64 = m->len;
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_LT);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_emit_ult32_tos(m);
  sv_op(m, SV_BAND); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_sgt64 = m->len;
  sv_rget(m, SV_REG_V0H); sv_rget(m, SV_REG_V1H); sv_op(m, SV_LT);
  sv_rget(m, SV_REG_V0H); sv_rget(m, SV_REG_V1H); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_emit_ult32_tos(m);
  sv_op(m, SV_BAND); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_sle64 = m->len;
  sv_call(m, m->h_sgt64);
  sv_push(m, 1); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  m->h_sge64 = m->len;
  sv_call(m, m->h_slt64);
  sv_push(m, 1); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  /* h_ult64: ult32(V1H, V0H) | ((V1H == V0H) & ult32(V1L, V0L)) */
  m->h_ult64 = m->len;
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_emit_ult32_tos(m);
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V0L); sv_emit_ult32_tos(m);
  sv_op(m, SV_BAND); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_ugt64 = m->len;
  sv_rget(m, SV_REG_V0H); sv_rget(m, SV_REG_V1H); sv_emit_ult32_tos(m);
  sv_rget(m, SV_REG_V0H); sv_rget(m, SV_REG_V1H); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V1L); sv_emit_ult32_tos(m);
  sv_op(m, SV_BAND); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0); sv_op(m, SV_RET);

  m->h_ule64 = m->len;
  sv_call(m, m->h_ugt64);
  sv_push(m, 1); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  m->h_uge64 = m->len;
  sv_call(m, m->h_ult64);
  sv_push(m, 1); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L); sv_op(m, SV_RET);

  /* ---- 64-bit Unary (V0 = -V0 / ~V0 / !V0) ---- */
  m->h_neg64 = m->len;
  /* V0 = 0 - V0: rL = 0 - V0L; borrow = (V0L != 0); rH = 0 - V0H - borrow */
  sv_rget(m, SV_REG_V0L); sv_push(m, 0); sv_op(m, SV_EQ);
  sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB); /* borrow */
  sv_push(m, 0); sv_rget(m, SV_REG_V0L); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0L);
  sv_push(m, 0); sv_rget(m, SV_REG_V0H); sv_op(m, SV_SUB);
  sv_op(m, SV_SWAP); sv_op(m, SV_SUB); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_not64 = m->len;
  sv_rget(m, SV_REG_V0L); sv_push(m, -1); sv_op(m, SV_BXOR); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V0H); sv_push(m, -1); sv_op(m, SV_BXOR); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  m->h_lnot64 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR);
  sv_push(m, 0); sv_op(m, SV_EQ);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  /* ---- h_udivmod64: V1 (num) / V0 (den) -> V0=quot, V1=rem ---- */
  m->h_udivmod64 = m->len;
  /* Trap on den == 0 */
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR);
  p1 = sv_jz_fwd(m);
  p2 = sv_jmp_fwd(m);
  sv_patch_here(m, p1);
  sv_push(m, 2); sv_op(m, SV_HALT);
  sv_patch_here(m, p2);
  /* Fast path: if V1H == 0 && V0H == 0 use 32-bit udivmod32 */
  sv_rget(m, SV_REG_V1H); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR);
  p1 = sv_jz_fwd(m);
  p2 = sv_jmp_fwd(m); /* full 64-bit path */
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A1);
  sv_call(m, m->h_udivmod32);
  sv_rget(m, SV_REG_A2); sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_rget(m, SV_REG_A3); sv_rset(m, SV_REG_V1L); sv_rset_imm(m, SV_REG_V1H, 0);
  sv_op(m, SV_RET);
  /* Full 64-bit restoring division:
   * A0=nL, A1=nH, A2=dL, A3=dH, A4=qL, A5=qH, A6=rL, A7=rH; counter on R stack! */
  sv_patch_here(m, p2);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_A1);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A2);
  sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_A3);
  sv_rset_imm(m, SV_REG_A4, 0); sv_rset_imm(m, SV_REG_A5, 0);
  sv_rset_imm(m, SV_REG_A6, 0); sv_rset_imm(m, SV_REG_A7, 0);
  sv_push(m, 64); sv_op(m, SV_TOR);
  loop_top = m->len;
  sv_op(m, SV_FROMR); sv_op(m, SV_DUP);
  p1 = sv_jz_fwd(m);
  sv_push(m, 1); sv_op(m, SV_SUB); sv_op(m, SV_TOR);
  /* Save rem_carry = (rH < 0) onto data stack */
  sv_rget(m, SV_REG_A7); sv_push(m, 0); sv_op(m, SV_LT); /* ( r_ovf ) */
  /* Shift (rH, rL) left by 1, bringing in MSB of nH */
  sv_rget(m, SV_REG_A7); sv_push(m, 1); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_A6); sv_push(m, 31); sv_op(m, SV_SHR); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_A7);
  sv_rget(m, SV_REG_A6); sv_push(m, 1); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_A1); sv_push(m, 31); sv_op(m, SV_SHR); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_A6);
  /* Shift (nH, nL) left by 1 */
  sv_rget(m, SV_REG_A1); sv_push(m, 1); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_A0); sv_push(m, 31); sv_op(m, SV_SHR); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_A1);
  sv_rget(m, SV_REG_A0); sv_push(m, 1); sv_op(m, SV_SHL); sv_rset(m, SV_REG_A0);
  /* Shift (qH, qL) left by 1 */
  sv_rget(m, SV_REG_A5); sv_push(m, 1); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_A4); sv_push(m, 31); sv_op(m, SV_SHR); sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_A5);
  sv_rget(m, SV_REG_A4); sv_push(m, 1); sv_op(m, SV_SHL); sv_rset(m, SV_REG_A4);
  /* Check r_ovf || (r >= d unsigned) */
  p2 = sv_jz_fwd(m);
  p3 = sv_jmp_fwd(m); /* r_ovf != 0 -> do_sub */
  sv_patch_here(m, p2);
  /* Compare r >= d: !ult64(r, d) */
  sv_rget(m, SV_REG_A7); sv_rget(m, SV_REG_A3); sv_emit_ult32_tos(m);
  sv_rget(m, SV_REG_A7); sv_rget(m, SV_REG_A3); sv_op(m, SV_EQ);
  sv_rget(m, SV_REG_A6); sv_rget(m, SV_REG_A2); sv_emit_ult32_tos(m);
  sv_op(m, SV_BAND); sv_op(m, SV_BOR); /* 1 if r < d */
  p4 = sv_jz_fwd(m); /* 0 -> r >= d -> do_sub */
  p2 = sv_jmp_fwd(m); /* skip_sub */
  sv_patch_here(m, p3);
  sv_patch_here(m, p4);
  /* r -= d; qL |= 1 */
  sv_rget(m, SV_REG_A6); sv_rget(m, SV_REG_A2); sv_emit_ult32_tos(m); /* borrow */
  sv_rget(m, SV_REG_A6); sv_rget(m, SV_REG_A2); sv_op(m, SV_SUB); sv_rset(m, SV_REG_A6);
  sv_rget(m, SV_REG_A7); sv_rget(m, SV_REG_A3); sv_op(m, SV_SUB);
  sv_op(m, SV_SWAP); sv_op(m, SV_SUB); sv_rset(m, SV_REG_A7);
  sv_rget(m, SV_REG_A4); sv_push(m, 1); sv_op(m, SV_BOR); sv_rset(m, SV_REG_A4);
  sv_patch_here(m, p2);
  sv_jmp(m, loop_top);
  sv_patch_here(m, p1);
  sv_op(m, SV_DROP);
  sv_rget(m, SV_REG_A4); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_A5); sv_rset(m, SV_REG_V0H);
  sv_rget(m, SV_REG_A6); sv_rset(m, SV_REG_V1L);
  sv_rget(m, SV_REG_A7); sv_rset(m, SV_REG_V1H);
  sv_op(m, SV_RET);

  m->h_udiv64 = m->len;
  sv_call(m, m->h_udivmod64); sv_op(m, SV_RET);

  m->h_umod64 = m->len;
  sv_call(m, m->h_udivmod64);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* h_sdiv64: signed 64-bit div (V1 / V0 -> V0) */
  m->h_sdiv64 = m->len;
  /* Save qneg = (V1H < 0) ^ (V0H < 0) on R */
  sv_rget(m, SV_REG_V1H); sv_push(m, 0); sv_op(m, SV_LT);
  sv_rget(m, SV_REG_V0H); sv_push(m, 0); sv_op(m, SV_LT);
  sv_op(m, SV_BXOR); sv_op(m, SV_TOR);
  /* If V0H < 0: negate V0 */
  sv_rget(m, SV_REG_V0H); sv_push(m, 0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_call(m, m->h_neg64);
  sv_patch_here(m, p1);
  /* If V1H < 0: negate V1 (via swap into V0) */
  sv_rget(m, SV_REG_V1H); sv_push(m, 0); sv_op(m, SV_LT);
  p2 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_call(m, m->h_neg64);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
  sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
  sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_patch_here(m, p2);
  sv_call(m, m->h_udivmod64);
  sv_op(m, SV_FROMR);
  p3 = sv_jz_fwd(m);
  sv_call(m, m->h_neg64);
  sv_patch_here(m, p3);
  sv_op(m, SV_RET);

  /* h_smod64: signed 64-bit rem (V1 % V0 -> V0) */
  m->h_smod64 = m->len;
  /* Save rneg = (V1H < 0) on R */
  sv_rget(m, SV_REG_V1H); sv_push(m, 0); sv_op(m, SV_LT); sv_op(m, SV_TOR);
  sv_rget(m, SV_REG_V0H); sv_push(m, 0); sv_op(m, SV_LT);
  p1 = sv_jz_fwd(m);
  sv_call(m, m->h_neg64);
  sv_patch_here(m, p1);
  sv_rget(m, SV_REG_V1H); sv_push(m, 0); sv_op(m, SV_LT);
  p2 = sv_jz_fwd(m);
  sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_call(m, m->h_neg64);
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
  sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
  sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
  sv_patch_here(m, p2);
  sv_call(m, m->h_udivmod64);
  sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
  sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_FROMR);
  p3 = sv_jz_fwd(m);
  sv_call(m, m->h_neg64);
  sv_patch_here(m, p3);
  sv_op(m, SV_RET);

  /* ---- bswap32 & bswap64 on V0 ---- */
  m->h_bswap32 = m->len;
  sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_A0);
  sv_rget(m, SV_REG_A0); sv_push(m, 255); sv_op(m, SV_BAND); sv_push(m, 24); sv_op(m, SV_SHL);
  sv_rget(m, SV_REG_A0); sv_push(m, 65280); sv_op(m, SV_BAND); sv_push(m, 8); sv_op(m, SV_SHL);
  sv_op(m, SV_BOR);
  sv_rget(m, SV_REG_A0); sv_push(m, 8); sv_op(m, SV_SHR); sv_push(m, 65280); sv_op(m, SV_BAND);
  sv_op(m, SV_BOR);
  sv_rget(m, SV_REG_A0); sv_push(m, 24); sv_op(m, SV_SHR); sv_push(m, 255); sv_op(m, SV_BAND);
  sv_op(m, SV_BOR);
  sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
  sv_op(m, SV_RET);

  m->h_bswap64 = m->len;
  /* Save V0H on data stack, bswap32(V0L) -> new V0H, bswap32(old V0H) -> new V0L */
  sv_rget(m, SV_REG_V0H);
  sv_call(m, m->h_bswap32);
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_SWAP);
  sv_rset(m, SV_REG_V0L);
  sv_call(m, m->h_bswap32);
  sv_rset(m, SV_REG_V0H);
  sv_op(m, SV_RET);

  /* h_scale_v1: ( scale -- ) V1L = V1L * scale; V1H = (V1L<0?-1:0) */
  m->h_scale_v1 = m->len;
  sv_rget(m, SV_REG_V1L); sv_op(m, SV_MUL);
  sv_emit_sext_hi(m); sv_rset(m, SV_REG_V1H); sv_rset(m, SV_REG_V1L);
  sv_op(m, SV_RET);

  /* Helper: store V1->[SP+0], V0->[SP+8] for 2-arg soft-float calls */
  m->h_arg2_v1_v0 = m->len;
  sv_rget(m, SV_REG_SP);
  sv_op(m, SV_DUP); sv_rget(m, SV_REG_V1L); sv_op(m, SV_ST32);
  sv_op(m, SV_DUP); sv_push(m, 4); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V1H); sv_op(m, SV_ST32);
  sv_op(m, SV_DUP); sv_push(m, 8); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_push(m, 12); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0H); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* Helper: store V0->[SP+0] for 1-arg soft-float calls */
  m->h_arg1_v0 = m->len;
  sv_rget(m, SV_REG_SP);
  sv_op(m, SV_DUP); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_push(m, 4); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0H); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* Helper: store V0->[SP+0], 0ULL->[SP+8] for float compare-to-zero */
  m->h_arg2_v0_0 = m->len;
  sv_rget(m, SV_REG_SP);
  sv_op(m, SV_DUP); sv_rget(m, SV_REG_V0L); sv_op(m, SV_ST32);
  sv_op(m, SV_DUP); sv_push(m, 4); sv_op(m, SV_ADD); sv_rget(m, SV_REG_V0H); sv_op(m, SV_ST32);
  sv_op(m, SV_DUP); sv_push(m, 8); sv_op(m, SV_ADD); sv_push(m, 0); sv_op(m, SV_ST32);
  sv_push(m, 12); sv_op(m, SV_ADD); sv_push(m, 0); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);

  /* Helper: IR_VA_ARG pointer advance: p = *(i32*)V0L; *(i32*)V0L = p + 8; V0L = p */
  m->h_va_arg_step = m->len;
  sv_rget(m, SV_REG_V0L); sv_op(m, SV_DUP); sv_op(m, SV_LD32); /* ( ap_addr p ) */
  sv_op(m, SV_DUP); sv_rset(m, SV_REG_V0L);
  sv_push(m, 8); sv_op(m, SV_ADD); sv_op(m, SV_ST32);
  sv_op(m, SV_RET);
}

/* ---- Emission Helpers for Loads / Stores / Canon / Cast / Binop ---------- */

static void sv_emit_load(S2SvMod *m, int tyk) {
  switch (tyk) {
  case TY_BOOL:
  case TY_UCHAR:  sv_call(m, m->h_ld8u); break;
  case TY_CHAR:   sv_call(m, m->h_ld8s); break;
  case TY_USHORT: sv_call(m, m->h_ld16u); break;
  case TY_SHORT:  sv_call(m, m->h_ld16s); break;
  case TY_INT:    sv_call(m, m->h_ld32s); break;
  case TY_UINT:
  case TY_FLOAT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:   sv_call(m, m->h_ld32u); break;
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE: sv_call(m, m->h_ld64); break;
  default:        sv_push(m, 0); sv_call(m, m->h_imm32u); break;
  }
}

static void sv_emit_store(S2SvMod *m, int tyk) {
  if (tyk == TY_BOOL) sv_call(m, m->h_canon_bool);
  switch (tyk) {
  case TY_BOOL:
  case TY_CHAR:
  case TY_UCHAR:  sv_call(m, m->h_st8); break;
  case TY_SHORT:
  case TY_USHORT: sv_call(m, m->h_st16); break;
  case TY_INT:
  case TY_UINT:
  case TY_FLOAT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:   sv_call(m, m->h_st32); break;
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE: sv_call(m, m->h_st64); break;
  default:        break;
  }
}

static void sv_emit_canon(S2SvMod *m, int tyk) {
  switch (tyk) {
  case TY_BOOL:   sv_call(m, m->h_canon_bool); break;
  case TY_CHAR:   sv_call(m, m->h_canon_i8); break;
  case TY_UCHAR:  sv_call(m, m->h_canon_u8); break;
  case TY_SHORT:  sv_call(m, m->h_canon_i16); break;
  case TY_USHORT: sv_call(m, m->h_canon_u16); break;
  case TY_INT:    sv_call(m, m->h_canon_i32); break;
  case TY_UINT:
  case TY_PTR:
  case TY_ARRAY:
  case TY_FUNC:
  case TY_FLOAT:  sv_call(m, m->h_canon_u32); break;
  default:        break;
  }
}

static void sv_emit_cast_v0(S2SvMod *m, int from, int to) {
  if (to == TY_VOID || from == to) return;
  if (to == TY_BOOL) {
    if (from == TY_FLOAT || from == TY_DOUBLE) {
      if (from == TY_FLOAT) {
        sv_call(m, m->h_arg1_v0);
        sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
      }
      sv_call(m, m->h_arg2_v0_0);
      sv_call_fn(m, sv_find_fn("__s2_f64_cmp"));
      sv_call(m, m->h_canon_bool); /* cmp != 0 -> 1 (NaN=2 -> 1, +-0.0=0 -> 0) */
    } else {
      sv_call(m, m->h_canon_bool);
    }
    return;
  }
  if (sv_is_flt(from) && sv_is_flt(to)) {
    sv_call(m, m->h_arg1_v0);
    if (from == TY_FLOAT && to == TY_DOUBLE) sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
    else if (from == TY_DOUBLE && to == TY_FLOAT) sv_call_fn(m, sv_find_fn("__s2_f64_to_f32"));
    return;
  }
  if (!sv_is_flt(from) && sv_is_flt(to)) {
    sv_call(m, m->h_arg1_v0);
    sv_call_fn(m, sv_find_fn(sv_is_u(from) ? "__s2_u64_to_f64" : "__s2_i64_to_f64"));
    if (to == TY_FLOAT) {
      sv_call(m, m->h_arg1_v0);
      sv_call_fn(m, sv_find_fn("__s2_f64_to_f32"));
    }
    return;
  }
  if (sv_is_flt(from) && !sv_is_flt(to)) {
    if (from == TY_FLOAT) {
      sv_call(m, m->h_arg1_v0);
      sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
    }
    sv_call(m, m->h_arg1_v0);
    sv_call_fn(m, sv_find_fn((to == TY_ULONG) ? "__s2_f64_to_u64" : "__s2_f64_to_i64"));
    sv_emit_canon(m, to);
    return;
  }
  sv_emit_canon(m, to);
}

static void sv_emit_binop(S2SvMod *m, int op, int tyk, s2_i64 scale_lhs) {
  if (scale_lhs != 0 && op == '+') {
    sv_push(m, scale_lhs);
    sv_call(m, m->h_scale_v1);
  }
  if (sv_is_flt(tyk)) {
    int isf = (tyk == TY_FLOAT);
    if (isf) {
      /* Promote V0 (RHS) and V1 (LHS) from f32 to f64 */
      sv_rget(m, SV_REG_V1L); sv_rget(m, SV_REG_V1H);
      sv_call(m, m->h_arg1_v0);
      sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
      sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
      /* Stack now: ( oldV1L oldV1H newV0L newV0H ); promote oldV1 */
      sv_op(m, SV_TOR); sv_op(m, SV_TOR);
      sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
      sv_call(m, m->h_arg1_v0);
      sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
      sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
      sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
      sv_op(m, SV_FROMR); sv_rset(m, SV_REG_V0L);
      sv_op(m, SV_FROMR); sv_rset(m, SV_REG_V0H);
    }
    sv_call(m, m->h_arg2_v1_v0);
    if (op == '+' || op == '-' || op == '*' || op == '/') {
      const char *h = (op == '+') ? "__s2_f64_add" :
                      (op == '-') ? "__s2_f64_sub" :
                      (op == '*') ? "__s2_f64_mul" : "__s2_f64_div";
      sv_call_fn(m, sv_find_fn(h));
      if (isf) {
        sv_call(m, m->h_arg1_v0);
        sv_call_fn(m, sv_find_fn("__s2_f64_to_f32"));
      }
      return;
    }
    /* Float comparison via __s2_f64_cmp -> -1, 0, 1, 2 (NaN) */
    sv_call_fn(m, sv_find_fn("__s2_f64_cmp"));
    sv_rget(m, SV_REG_V0L);
    if (op == S2TK_EQ) {
      sv_push(m, 0); sv_op(m, SV_EQ);
    } else if (op == S2TK_NE) {
      sv_push(m, 0); sv_op(m, SV_EQ); sv_push(m, 1); sv_op(m, SV_SWAP); sv_op(m, SV_SUB);
    } else if (op == '<') {
      sv_push(m, -1); sv_op(m, SV_EQ);
    } else if (op == '>') {
      sv_push(m, 1); sv_op(m, SV_EQ);
    } else if (op == S2TK_LE) {
      sv_op(m, SV_DUP); sv_push(m, -1); sv_op(m, SV_EQ);
      sv_op(m, SV_SWAP); sv_push(m, 0); sv_op(m, SV_EQ); sv_op(m, SV_BOR);
    } else if (op == S2TK_GE) {
      sv_op(m, SV_DUP); sv_push(m, 1); sv_op(m, SV_EQ);
      sv_op(m, SV_SWAP); sv_push(m, 0); sv_op(m, SV_EQ); sv_op(m, SV_BOR);
    } else {
      sv_op(m, SV_DROP); sv_push(m, 0);
    }
    sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
    return;
  }

  {
    int isu = sv_is_u(tyk);
    int is64 = sv_is_64(tyk);
    if (is64) {
      switch (op) {
      case '+': sv_call(m, m->h_add64); break;
      case '-': sv_call(m, m->h_sub64); break;
      case '*': sv_call(m, m->h_mul64); break;
      case '/': sv_call(m, isu ? m->h_udiv64 : m->h_sdiv64); break;
      case '%': sv_call(m, isu ? m->h_umod64 : m->h_smod64); break;
      case '&': sv_call(m, m->h_and64); break;
      case '|': sv_call(m, m->h_or64); break;
      case '^': sv_call(m, m->h_xor64); break;
      case S2TK_SHL: sv_call(m, m->h_shl64); break;
      case S2TK_SHR: sv_call(m, isu ? m->h_shr64 : m->h_sar64); break;
      case S2TK_EQ: sv_call(m, m->h_eq64); break;
      case S2TK_NE: sv_call(m, m->h_ne64); break;
      case '<':     sv_call(m, isu ? m->h_ult64 : m->h_slt64); break;
      case '>':     sv_call(m, isu ? m->h_ugt64 : m->h_sgt64); break;
      case S2TK_LE: sv_call(m, isu ? m->h_ule64 : m->h_sle64); break;
      case S2TK_GE: sv_call(m, isu ? m->h_uge64 : m->h_sge64); break;
      default:      sv_push(m, 0); sv_call(m, m->h_imm32u); break;
      }
      return;
    }

    /* 32-bit fast path */
    switch (op) {
    case '+': sv_call(m, m->h_add32); sv_emit_canon(m, tyk); break;
    case '-': sv_call(m, m->h_sub32); sv_emit_canon(m, tyk); break;
    case '*': sv_call(m, m->h_mul32); sv_emit_canon(m, tyk); break;
    case '/': sv_call(m, isu ? m->h_udiv32 : m->h_sdiv32); sv_emit_canon(m, tyk); break;
    case '%': sv_call(m, isu ? m->h_umod32 : m->h_smod32); sv_emit_canon(m, tyk); break;
    case '&': sv_call(m, m->h_and32); sv_emit_canon(m, tyk); break;
    case '|': sv_call(m, m->h_or32); sv_emit_canon(m, tyk); break;
    case '^': sv_call(m, m->h_xor32); sv_emit_canon(m, tyk); break;
    case S2TK_SHL: sv_call(m, m->h_shl32); sv_emit_canon(m, tyk); break;
    case S2TK_SHR: sv_call(m, isu ? m->h_shr32 : m->h_sar32_v); sv_emit_canon(m, tyk); break;
    case S2TK_EQ: sv_call(m, m->h_eq32); break;
    case S2TK_NE: sv_call(m, m->h_ne32); break;
    case '<':     sv_call(m, isu ? m->h_ult32 : m->h_slt32); break;
    case '>':     sv_call(m, isu ? m->h_ugt32 : m->h_sgt32); break;
    case S2TK_LE: sv_call(m, isu ? m->h_ule32 : m->h_sle32); break;
    case S2TK_GE: sv_call(m, isu ? m->h_uge32 : m->h_sge32); break;
    default:      sv_push(m, 0); sv_call(m, m->h_imm32u); break;
    }
  }
}

static void sv_emit_unop(S2SvMod *m, int uop, int tyk) {
  if (uop == UOP_NEG) {
    if (tyk == TY_FLOAT) {
      sv_rget(m, SV_REG_V0L); sv_push(m, (s2_i64)0x80000000UL); sv_op(m, SV_BXOR);
      sv_rset(m, SV_REG_V0L);
    } else if (tyk == TY_DOUBLE) {
      sv_rget(m, SV_REG_V0H); sv_push(m, (s2_i64)0x80000000UL); sv_op(m, SV_BXOR);
      sv_rset(m, SV_REG_V0H);
    } else {
      sv_call(m, m->h_neg64);
      sv_emit_canon(m, tyk);
    }
  } else if (uop == UOP_BITNOT) {
    sv_call(m, m->h_not64);
    sv_emit_canon(m, tyk);
  } else if (uop == UOP_LNOT) {
    if (tyk == TY_FLOAT || tyk == TY_DOUBLE) {
      if (tyk == TY_FLOAT) {
        sv_call(m, m->h_arg1_v0);
        sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
      }
      sv_call(m, m->h_arg2_v0_0);
      sv_call_fn(m, sv_find_fn("__s2_f64_cmp"));
      sv_rget(m, SV_REG_V0L); sv_push(m, 0); sv_op(m, SV_EQ);
      sv_rset(m, SV_REG_V0L); sv_rset_imm(m, SV_REG_V0H, 0);
    } else {
      sv_call(m, m->h_lnot64);
    }
  } else if (uop == UOP_BSWAP32) {
    sv_call(m, m->h_bswap32);
  } else if (uop == UOP_BSWAP64) {
    sv_call(m, m->h_bswap64);
  }
}

/* ---- Per-Function Emission ----------------------------------------------- */

static void sv_emit_func(S2SvMod *m, S2Func *fn, long fn_idx) {
  unsigned char *is_start;
  long *b_start, *b_end, *b_depth, *lbl_blk, *lbl_pc, *q;
  S2SvPatch *lpatch = NULL;
  long nlpatch = 0, clpatch = 0;
  long nb = 0, max_depth = 0, max_out_args = 2;
  long qh = 0, qt = 0, i, bi, saved_fp_off, slot_base, frame_tot;

  m->fn_pc[fn_idx] = m->len;
  if (fn->nops == 0) {
    sv_push(m, 0); sv_call(m, m->h_imm32u); sv_op(m, SV_RET);
    return;
  }
  if (G_HAD_ERR) return;

  is_start = (unsigned char *)s2_alloc(fn->nops + 1);
  lbl_blk  = (long *)s2_alloc((fn->nlabels > 0 ? fn->nlabels : 1) * (long)sizeof(long));
  lbl_pc   = (long *)s2_alloc((fn->nlabels > 0 ? fn->nlabels : 1) * (long)sizeof(long));
  if (G_HAD_ERR || !is_start || !lbl_blk || !lbl_pc) return;
  for (i = 0; i < fn->nlabels; i++) { lbl_blk[i] = -1; lbl_pc[i] = -1; }

  is_start[0] = 1;
  for (i = 0; i < fn->nops; i++) {
    int op = fn->ops[i].op;
    if (op == IR_LABEL) is_start[i] = 1;
    if ((op == IR_JMP || op == IR_JZ || op == IR_JNZ || op == IR_RET) && i + 1 < fn->nops) {
      is_start[i + 1] = 1;
    }
  }
  for (i = 0; i < fn->nops; i++) if (is_start[i]) nb++;

  b_start = (long *)s2_alloc(nb * (long)sizeof(long));
  b_end   = (long *)s2_alloc(nb * (long)sizeof(long));
  b_depth = (long *)s2_alloc(nb * (long)sizeof(long));
  q       = (long *)s2_alloc(nb * (long)sizeof(long));
  if (G_HAD_ERR || !b_start || !b_end || !b_depth || !q) return;

  bi = 0;
  for (i = 0; i < fn->nops; i++) {
    if (is_start[i]) {
      if (bi > 0) b_end[bi - 1] = i;
      b_start[bi] = i;
      b_depth[bi] = -1;
      bi++;
    }
    if (fn->ops[i].op == IR_LABEL && fn->ops[i].a >= 0 && fn->ops[i].a < fn->nlabels) {
      lbl_blk[fn->ops[i].a] = bi - 1;
    }
  }
  if (bi > 0) b_end[bi - 1] = fn->nops;

  /* BFS operand-stack depth propagation */
  b_depth[0] = 0;
  q[qt++] = 0;
  while (qh < qt) {
    long cur = q[qh++];
    long d = b_depth[cur];
    int term = 0;
    for (i = b_start[cur]; i < b_end[cur]; i++) {
      S2Op *o = &fn->ops[i];
      switch (o->op) {
      case IR_PUSH:
        d++;
        if (d > max_depth) max_depth = d;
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
        if (na > max_out_args) max_out_args = na;
        d -= na;
        if (d < 0) d = 0;
        break;
      }
      case IR_CALL_IND: {
        int na = G_CALL_SIGS[o->a].nargs;
        if (na > max_out_args) max_out_args = na;
        d -= (na + 1);
        if (d < 0) d = 0;
        break;
      }
      case IR_JMP: {
        long t = (o->a >= 0 && o->a < fn->nlabels) ? lbl_blk[o->a] : -1;
        if (t >= 0 && b_depth[t] < 0) { b_depth[t] = d; q[qt++] = t; }
        term = 1;
        break;
      }
      case IR_JZ:
      case IR_JNZ: {
        long t = (o->a >= 0 && o->a < fn->nlabels) ? lbl_blk[o->a] : -1;
        if (t >= 0 && b_depth[t] < 0) { b_depth[t] = d; q[qt++] = t; }
        if (cur + 1 < nb && b_depth[cur + 1] < 0) { b_depth[cur + 1] = d; q[qt++] = cur + 1; }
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
    if (!term && cur + 1 < nb && b_depth[cur + 1] < 0) {
      b_depth[cur + 1] = d;
      q[qt++] = cur + 1;
    }
  }

  /* Frame layout (negative offsets from FP):
   *   [FP - fn->frame_sz .. FP)                locals & copied params
   *   [FP - saved_fp_off]                      4B saved caller FP
   *   [FP - slot_base - (d+1)*8]               IR operand stack slot d (8B)
   *   [SP .. SP + max_out_args*8)              outgoing call arguments */
  saved_fp_off = fn->frame_sz + 8L;
  slot_base    = saved_fp_off;
  frame_tot    = saved_fp_off + max_depth * 8L + max_out_args * 8L;
  if (frame_tot % 16L != 0) frame_tot += (16L - (frame_tot % 16L));
  if (frame_tot > SV_STACK_SZ - 4096L || frame_tot < 0) {
    s2_die("function stack frame exceeds 1 MiB shivm shadow stack");
    return;
  }

  /* Prologue */
  sv_push(m, frame_tot);
  sv_push(m, saved_fp_off);
  sv_call(m, m->h_enter);
  for (i = 0; i < fn->nparams; i++) {
    sv_push(m, i * 8L);
    sv_push(m, fn->param_offs[i]);
    sv_call(m, m->h_cp_param);
  }

  /* Emit blocks */
  for (bi = 0; bi < nb; bi++) {
    long d = b_depth[bi];
    long oi;
    if (d < 0) continue; /* unreachable block */
    for (oi = b_start[bi]; oi < b_end[bi]; oi++) {
      S2Op *o = &fn->ops[oi];
      switch (o->op) {
      case IR_NOP:
        break;
      case IR_LABEL:
        if (o->a >= 0 && o->a < fn->nlabels) lbl_pc[o->a] = m->len;
        break;
      case IR_IMM: {
        long lo = sv_i32(o->a);
        long hi = sv_i32(o->a >> 32);
        if (hi == 0) {
          sv_push(m, lo); sv_call(m, m->h_imm32u);
        } else if (hi == (lo < 0 ? -1L : 0L)) {
          sv_push(m, lo); sv_call(m, m->h_imm32s);
        } else {
          sv_push(m, lo); sv_push(m, hi); sv_call(m, m->h_imm64);
        }
        break;
      }
      case IR_LEA_LOCAL:
        if (oi + 1 < b_end[bi] && fn->ops[oi + 1].op == IR_LOAD) {
          int lk = (int)fn->ops[oi + 1].a;
          long h = -1;
          switch (lk) {
          case TY_BOOL:
          case TY_UCHAR:  h = m->h_loc_ld8u; break;
          case TY_CHAR:   h = m->h_loc_ld8s; break;
          case TY_USHORT: h = m->h_loc_ld16u; break;
          case TY_SHORT:  h = m->h_loc_ld16s; break;
          case TY_INT:    h = m->h_loc_ld32s; break;
          case TY_UINT:
          case TY_FLOAT:
          case TY_PTR:
          case TY_ARRAY:
          case TY_FUNC:   h = m->h_loc_ld32u; break;
          case TY_LONG:
          case TY_ULONG:
          case TY_DOUBLE: h = m->h_loc_ld64; break;
          default: break;
          }
          if (h >= 0) {
            sv_push(m, o->a); sv_call(m, h);
            oi++;
            break;
          }
        }
        sv_push(m, o->a); sv_call(m, m->h_lea_fp);
        break;
      case IR_SAVE_LOCAL:
        sv_push(m, o->a); sv_call(m, m->h_st_v0_fp);
        break;
      case IR_LEA_RO:
        sv_push(m, m->ro_base + (long)o->a); sv_call(m, m->h_imm32u);
        break;
      case IR_LEA_GLOBAL: {
        long gid = (long)o->a;
        S2Global *g = &G_GLOBS[gid];
        if (g->is_func) {
          if (g->is_defined && g->fn_idx >= 0) {
            sv_push_fn(m, g->fn_idx); sv_call(m, m->h_imm32u);
          } else {
            s2_die2("undefined function address for shivm: ", g->name);
          }
        } else {
          long addr = (g->is_bss ? m->bss_base : m->da_base) + g->off + (long)o->b;
          sv_push(m, addr); sv_call(m, m->h_imm32u);
        }
        break;
      }
      case IR_LEA_FUNC: {
        long gid = (long)o->a;
        S2Global *g = &G_GLOBS[gid];
        if (g->is_defined && g->fn_idx >= 0) {
          sv_push_fn(m, g->fn_idx); sv_call(m, m->h_imm32u);
        } else {
          s2_die2("undefined function pointer for shivm: ", g->name);
        }
        break;
      }
      case IR_LOAD:
        sv_emit_load(m, (int)o->a);
        break;
      case IR_STORE:
        d--;
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_ld_v1_fp);
        sv_emit_store(m, (int)o->a);
        break;
      case IR_MEMCPY:
        d--;
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_ld_v1_fp);
        sv_push(m, o->a);
        sv_call(m, m->h_memcpy);
        break;
      case IR_ZERO:
        if (o->a > 0) {
          sv_push(m, o->a);
          sv_call(m, m->h_zero);
        }
        break;
      case IR_PUSH:
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_st_v0_fp);
        d++;
        break;
      case IR_POP_V1:
        d--;
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_ld_v1_fp);
        break;
      case IR_BINOP:
        d--;
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_ld_v1_fp);
        sv_emit_binop(m, (int)o->a, (int)o->b, o->c);
        break;
      case IR_UNOP:
        sv_emit_unop(m, (int)o->a, (int)o->b);
        break;
      case IR_CAST:
        if (o->c == 1) {
          long soff = -(slot_base + d * 8L);
          sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
          sv_push(m, soff); sv_call(m, m->h_ld_v0_fp);
          sv_emit_cast_v0(m, (int)o->a, (int)o->b);
          sv_push(m, soff); sv_call(m, m->h_st_v0_fp);
          sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
        } else {
          sv_emit_cast_v0(m, (int)o->a, (int)o->b);
        }
        break;
      case IR_JMP: {
        if (nlpatch >= clpatch) {
          long nc = clpatch ? clpatch * 2 : 64;
          S2SvPatch *np = (S2SvPatch *)s2_realloc(lpatch, nc * (long)sizeof(S2SvPatch));
          if (!np) return;
          lpatch = np; clpatch = nc;
        }
        sv_op(m, SV_JMP);
        lpatch[nlpatch].code_pos = m->len;
        lpatch[nlpatch].target = (long)o->a;
        nlpatch++;
        sv_w(m, 0);
        break;
      }
      case IR_JZ:
      case IR_JNZ: {
        if (o->b == TY_FLOAT || o->b == TY_DOUBLE) {
          /* Preserve V0 across float zero comparison */
          sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
          if (o->b == TY_FLOAT) {
            sv_call(m, m->h_arg1_v0);
            sv_call_fn(m, sv_find_fn("__s2_f32_to_f64"));
          }
          sv_call(m, m->h_arg2_v0_0);
          sv_call_fn(m, sv_find_fn("__s2_f64_cmp"));
          sv_rget(m, SV_REG_V0L); /* truthy iff != 0 */
          sv_op(m, SV_TOR);
          sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
          sv_op(m, SV_FROMR);
        } else {
          sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BOR);
        }
        if (o->op == IR_JNZ) { sv_push(m, 0); sv_op(m, SV_EQ); }
        if (nlpatch >= clpatch) {
          long nc = clpatch ? clpatch * 2 : 64;
          S2SvPatch *np = (S2SvPatch *)s2_realloc(lpatch, nc * (long)sizeof(S2SvPatch));
          if (!np) return;
          lpatch = np; clpatch = nc;
        }
        sv_op(m, SV_JZ);
        lpatch[nlpatch].code_pos = m->len;
        lpatch[nlpatch].target = (long)o->a;
        nlpatch++;
        sv_w(m, 0);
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
          sv_push(m, 6); sv_op(m, SV_SYS);
          sv_push(m, 16); sv_op(m, SV_SHR);
          sv_call(m, m->h_imm32u);
          break;
        }
        if (strcmp(g->name, "__wasm_memory_grow") == 0 || strcmp(g->name, "__shivm_sys7") == 0) {
          if (na >= 1) {
            sv_rget(m, SV_REG_FP); sv_push(m, -(slot_base + (base_d + 1L) * 8L));
            sv_op(m, SV_ADD); sv_op(m, SV_LD32);
          } else sv_push(m, 0);
          sv_push(m, 7); sv_op(m, SV_SYS);
          sv_call(m, m->h_imm32s);
          break;
        }
        if (strcmp(g->name, "__wasm_heap_base") == 0 || strcmp(g->name, "__shivm_heap_base") == 0) {
          sv_rget(m, SV_REG_HEAP); sv_call(m, m->h_imm32u);
          break;
        }
        if (strcmp(g->name, "__shivm_halt") == 0) {
          if (na >= 1) {
            sv_rget(m, SV_REG_FP); sv_push(m, -(slot_base + (base_d + 1L) * 8L));
            sv_op(m, SV_ADD); sv_op(m, SV_LD32);
          } else sv_push(m, 0);
          sv_op(m, SV_HALT);
          break;
        }
        if (strncmp(g->name, "__shivm_sys", 11) == 0 && g->name[11] >= '0' && g->name[11] <= '8' && g->name[12] == '\0') {
          int sno = g->name[11] - '0';
          int want = (sno == 0 || sno == 6) ? 0 :
                     (sno == 1 || sno == 2 || sno == 7) ? 1 :
                     (sno == 5) ? 3 :
                     (sno == 3 || sno == 4) ? 4 : 5;
          for (k = 0; k < want; k++) {
            if (k < na) {
              sv_rget(m, SV_REG_FP); sv_push(m, -(slot_base + (base_d + k + 1L) * 8L));
              sv_op(m, SV_ADD); sv_op(m, SV_LD32);
            } else {
              sv_push(m, 0);
            }
          }
          sv_push(m, sno); sv_op(m, SV_SYS);
          sv_call(m, (sno == 6) ? m->h_imm32u : m->h_imm32s);
          break;
        }
        for (k = 0; k < na; k++) {
          sv_push(m, -(slot_base + (base_d + k + 1L) * 8L));
          sv_push(m, (long)k * 8L);
          sv_call(m, m->h_arg_cp);
        }
        if (g->is_defined && g->fn_idx >= 0) {
          sv_call_fn(m, g->fn_idx);
        } else {
          s2_die2("undefined symbol for shivm: ", g->name);
        }
        if (cs->ret_kind != TY_VOID && !sv_is_flt(cs->ret_kind)) {
          sv_emit_canon(m, cs->ret_kind);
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
          sv_push(m, -(slot_base + (fp_slot + 1 + k + 1L) * 8L));
          sv_push(m, (long)k * 8L);
          sv_call(m, m->h_arg_cp);
        }
        sv_rget(m, SV_REG_FP);
        sv_push(m, -(slot_base + (fp_slot + 1L) * 8L));
        sv_op(m, SV_ADD); sv_op(m, SV_LD32);
        sv_op(m, SV_ICALL);
        if (cs->ret_kind != TY_VOID && !sv_is_flt(cs->ret_kind)) {
          sv_emit_canon(m, cs->ret_kind);
        }
        break;
      }
      case IR_RET:
        sv_push(m, saved_fp_off);
        sv_jmp(m, m->h_leave);
        break;
      case IR_VA_START:
        sv_rget(m, SV_REG_V0L);
        sv_rget(m, SV_REG_FP);
        if (fn->nparams > 0) { sv_push(m, (long)fn->nparams * 8L); sv_op(m, SV_ADD); }
        sv_op(m, SV_ST32);
        break;
      case IR_VA_COPY:
        d--;
        sv_push(m, -(slot_base + (d + 1L) * 8L));
        sv_call(m, m->h_ld_v1_fp);
        sv_rget(m, SV_REG_V1L);
        sv_rget(m, SV_REG_V0L); sv_op(m, SV_LD32);
        sv_op(m, SV_ST32);
        break;
      case IR_VA_ARG:
        sv_call(m, m->h_va_arg_step);
        sv_emit_load(m, (int)o->a);
        break;
      case IR_BF_LOAD: {
        long shl_n = 64L - (long)o->a - (long)o->b;
        long shr_n = 64L - (long)o->b;
        if (shl_n > 0) {
          sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
          sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
          sv_push(m, shl_n); sv_call(m, m->h_imm32u);
          sv_call(m, m->h_shl64);
        }
        if (shr_n > 0) {
          sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
          sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
          sv_push(m, shr_n); sv_call(m, m->h_imm32u);
          sv_call(m, o->c ? m->h_sar64 : m->h_shr64);
        }
        break;
      }
      case IR_BF_STORE: {
        int bit_off = (int)o->a;
        int bit_w = (int)o->b;
        int sty = (int)o->c;
        s2_u64 mask = (bit_w >= 64) ? ~(s2_u64)0 : ((((s2_u64)1) << bit_w) - (s2_u64)1);
        s2_u64 clr  = ~(mask << bit_off);
        long addr_slot;
        d--;
        addr_slot = -(slot_base + (d + 1L) * 8L);
        /* Save raw V0 (val) on data stack */
        sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
        /* Compute masked & shifted val into V0: (val & mask) << bit_off */
        sv_push(m, sv_i32((s2_i64)mask)); sv_rget(m, SV_REG_V0L); sv_op(m, SV_BAND); sv_rset(m, SV_REG_V1L);
        sv_push(m, sv_i32((s2_i64)(mask >> 32))); sv_rget(m, SV_REG_V0H); sv_op(m, SV_BAND); sv_rset(m, SV_REG_V1H);
        if (bit_off > 0) {
          sv_push(m, bit_off); sv_call(m, m->h_imm32u);
          sv_call(m, m->h_shl64);
        } else {
          sv_rget(m, SV_REG_V1L); sv_rset(m, SV_REG_V0L);
          sv_rget(m, SV_REG_V1H); sv_rset(m, SV_REG_V0H);
        }
        /* Push shifted_val onto data stack; load storage unit at addr_slot */
        sv_rget(m, SV_REG_V0L); sv_rget(m, SV_REG_V0H);
        sv_push(m, addr_slot); sv_call(m, m->h_ld_v0_fp);
        sv_emit_load(m, sty);
        /* Clear bitfield bits in V0 and OR with shifted_val (shL shH on stack) */
        sv_rget(m, SV_REG_V0H); sv_push(m, sv_i32((s2_i64)(clr >> 32))); sv_op(m, SV_BAND);
        sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0H);
        sv_rget(m, SV_REG_V0L); sv_push(m, sv_i32((s2_i64)clr)); sv_op(m, SV_BAND);
        sv_op(m, SV_BOR); sv_rset(m, SV_REG_V0L);
        /* Store merged storage unit back to addr_slot */
        sv_push(m, addr_slot); sv_call(m, m->h_ld_v1_fp);
        sv_emit_store(m, sty);
        /* Restore orig val into V0 and canonicalize to bitfield width/signedness */
        sv_rset(m, SV_REG_V0H); sv_rset(m, SV_REG_V0L);
        if (64 - bit_w > 0) {
          sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
          sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
          sv_push(m, 64 - bit_w); sv_call(m, m->h_imm32u);
          sv_call(m, m->h_shl64);
          sv_rget(m, SV_REG_V0L); sv_rset(m, SV_REG_V1L);
          sv_rget(m, SV_REG_V0H); sv_rset(m, SV_REG_V1H);
          sv_push(m, 64 - bit_w); sv_call(m, m->h_imm32u);
          sv_call(m, sv_is_u(sty) ? m->h_shr64 : m->h_sar64);
        }
        break;
      }
      default:
        break;
      }
    }
  }

  /* Implicit fallthrough epilogue */
  sv_push(m, saved_fp_off);
  sv_jmp(m, m->h_leave);

  /* Resolve intra-function label patches */
  for (i = 0; i < nlpatch; i++) {
    long lid = lpatch[i].target;
    if (lid >= 0 && lid < fn->nlabels && lbl_pc[lid] >= 0) {
      m->w[lpatch[i].code_pos] = lbl_pc[lid];
    } else {
      s2_die("unresolved internal label in shivm backend");
    }
  }

  s2_free(lpatch);
  s2_free(q);
  s2_free(b_depth);
  s2_free(b_end);
  s2_free(b_start);
  s2_free(lbl_pc);
  s2_free(lbl_blk);
  s2_free(is_start);
}

/* ---- Data Section Initializer Emitter ------------------------------------ */

static void sv_emit_mem_init(S2SvMod *m, long base_addr, const unsigned char *data, long len) {
  long i = 0;
  int have_addr = 0;
  long cur_addr = 0;

  while (i + 4 <= len) {
    unsigned long word = (unsigned long)data[i] |
                         ((unsigned long)data[i + 1] << 8) |
                         ((unsigned long)data[i + 2] << 16) |
                         ((unsigned long)data[i + 3] << 24);
    if (word != 0UL) {
      long addr = base_addr + i;
      if (!have_addr || cur_addr != addr) {
        if (have_addr) sv_op(m, SV_DROP);
        sv_push(m, addr);
        cur_addr = addr;
        have_addr = 1;
      }
      sv_push(m, (s2_i64)word);
      sv_call(m, m->h_w4);
      cur_addr += 4;
    }
    i += 4;
  }
  if (have_addr) sv_op(m, SV_DROP);

  while (i < len) {
    if (data[i] != 0) {
      sv_push(m, base_addr + i);
      sv_push(m, (s2_i64)data[i]);
      sv_op(m, SV_ST8);
    }
    i++;
  }
}

/* ---- Whole-Module Assembly & Text Formatting ----------------------------- */

static void buf_i32_dec(S2Buf *b, long v) {
  char tmp[24];
  int n = 0;
  unsigned long uv;
  if (v < 0) {
    buf_b(b, '-');
    uv = (unsigned long)(-(v + 1L)) + 1UL;
  } else {
    uv = (unsigned long)v;
  }
  if (uv == 0UL) {
    buf_b(b, '0');
    return;
  }
  while (uv > 0UL) {
    tmp[n++] = (char)('0' + (uv % 10UL));
    uv /= 10UL;
  }
  while (n > 0) buf_b(b, tmp[--n]);
}

void emit_shivm_buf(S2Buf *out) {
  S2SvMod m;
  long fi, ri, i;
  long start_fn = -1, main_fn = -1;
  long jmp_start_pos, startup_pc;
  unsigned char *data_copy = NULL;

  memset(&m, 0, sizeof(m));
  G_ERR_FILE = NULL;
  G_ERR_LINE = 0;

  collect_imports();
  if (G_HAD_ERR) return;

  /* 1. Verify no unresolved non-intrinsic symbols */
  for (i = 0; i < G_NIMPS; i++) {
    if (!sv_is_intrinsic(G_IMPS[i].name)) {
      s2_die2("undefined symbol for shivm: ", G_IMPS[i].name);
      return;
    }
  }

  /* 2. Compute linear memory layout (stack first -> 1 MiB -> rodata -> data -> bss -> heap) */
  {
    s2_u64 m15 = ~(s2_u64)15;
    s2_u64 st = (s2_u64)SV_STACK_LIM + (s2_u64)SV_STACK_SZ;
    s2_u64 ro = (st + (s2_u64)15) & m15;
    s2_u64 da = (ro + (s2_u64)G_RODATA.len + (s2_u64)15) & m15;
    s2_u64 bs = (da + (s2_u64)G_DATA.len + (s2_u64)15) & m15;
    s2_u64 hb = (bs + (s2_u64)(G_BSS_LEN > 0 ? G_BSS_LEN : 0) + (s2_u64)15) & m15;
    if (hb > (s2_u64)0x7FFF0000UL) {
      s2_die("shivm linear memory layout exceeds 2 GiB limit");
      return;
    }
    m.stack_top = (long)st;
    m.ro_base   = (long)ro;
    m.da_base   = (long)da;
    m.bss_base  = (long)bs;
    m.heap_base = (long)hb;
  }

  {
    long sgid = find_global("__s2_shivm_start");
    long mgid = find_global("main");
    if (sgid >= 0 && G_GLOBS[sgid].is_defined && G_GLOBS[sgid].fn_idx >= 0) {
      start_fn = G_GLOBS[sgid].fn_idx;
    }
    if (mgid >= 0 && G_GLOBS[mgid].is_defined && G_GLOBS[mgid].fn_idx >= 0) {
      main_fn = G_GLOBS[mgid].fn_idx;
    }
  }

  m.fn_pc = (long *)s2_alloc((G_NFUNCS > 0 ? G_NFUNCS : 1) * (long)sizeof(long));
  if (G_HAD_ERR || !m.fn_pc) return;

  /* 3. PC 0..1: JMP startup_pc (patched after functions are emitted) */
  jmp_start_pos = sv_jmp_fwd(&m);

  /* 4. Emit runtime assembly helpers */
  sv_emit_helpers(&m);

  /* 5. Emit all reachable C functions */
  for (fi = 0; fi < G_NFUNCS; fi++) {
    if (G_FUNCS[fi].reachable) {
      sv_emit_func(&m, &G_FUNCS[fi], fi);
      if (G_HAD_ERR) break;
    }
  }
  if (G_HAD_ERR) { s2_free(m.fn_pc); s2_free(m.fpatch); s2_free(m.w); return; }

  /* 6. Resolve cross-function CALL / fnptr patches */
  for (i = 0; i < m.nfpatch; i++) {
    long tfi = m.fpatch[i].target;
    if (tfi < 0 || tfi >= G_NFUNCS || m.fn_pc[tfi] <= 0) {
      s2_die("unresolved function patch in shivm backend");
      break;
    }
    m.w[m.fpatch[i].code_pos] = m.fn_pc[tfi];
  }

  /* 7. Relocate .data copy with RK_ABS32 (including fn_pc function pointers!) */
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
          if (!(g->is_defined && g->fn_idx >= 0 && m.fn_pc[g->fn_idx] > 0)) {
            s2_die2("undefined function pointer in shivm .data: ", g->name);
            break;
          }
          val = (unsigned long)m.fn_pc[g->fn_idx];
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

  /* 8. Emit startup sequence */
  startup_pc = m.len;
  m.w[jmp_start_pos] = startup_pc;

  /* Grow linear memory via SYS 7 if static layout exceeds 16 MiB */
  if (m.heap_base > SV_INIT_MEM) {
    long need_pages = (m.heap_base - SV_INIT_MEM + 65535L) / 65536L;
    long ok_p;
    sv_push(&m, need_pages);
    sv_push(&m, 7);
    sv_op(&m, SV_SYS);
    sv_push(&m, 0);
    sv_op(&m, SV_LT);
    ok_p = sv_jz_fwd(&m);
    sv_push(&m, 2);
    sv_op(&m, SV_HALT);
    sv_patch_here(&m, ok_p);
  }

  sv_rset_imm(&m, SV_REG_SP, m.stack_top);
  sv_rset_imm(&m, SV_REG_FP, m.stack_top);
  sv_rset_imm(&m, SV_REG_HEAP, m.heap_base);

  if (G_RODATA.len > 0) sv_emit_mem_init(&m, m.ro_base, G_RODATA.d, G_RODATA.len);
  if (G_DATA.len > 0 && data_copy) sv_emit_mem_init(&m, m.da_base, data_copy, G_DATA.len);

  if (start_fn >= 0 && m.fn_pc[start_fn] > 0) {
    sv_call(&m, m.fn_pc[start_fn]);
    sv_push(&m, 0);
    sv_op(&m, SV_HALT);
  } else if (main_fn >= 0 && m.fn_pc[main_fn] > 0) {
    sv_call(&m, m.fn_pc[main_fn]);
    sv_rget(&m, SV_REG_V0L);
    sv_op(&m, SV_HALT);
  } else {
    sv_push(&m, 0);
    sv_op(&m, SV_HALT);
  }

  /* 9. Format plain-text SHIV0 image */
  if (!G_HAD_ERR) {
    buf_s(out, "SHIV0 ");
    buf_i32_dec(out, m.len);
    buf_b(out, '\n');
    for (i = 0; i < m.len; i++) {
      if (i > 0) buf_b(out, (i % 64 == 0) ? '\n' : ' ');
      buf_i32_dec(out, m.w[i]);
    }
    buf_b(out, '\n');
  }

  s2_free(data_copy);
  s2_free(m.fn_pc);
  s2_free(m.fpatch);
  s2_free(m.w);
}

#ifndef S2_EMBEDDED
void write_shivm(const char *out_path) {
  S2Buf mod;
  buf_init(&mod);
  emit_shivm_buf(&mod);
  if (!G_HAD_ERR) s2_write_file(out_path, mod.d, mod.len, 0);
  s2_free(mod.d);
}
#endif
