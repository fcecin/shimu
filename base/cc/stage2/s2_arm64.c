/* ============================================================================
 * base/cc/stage2/s2_arm64.c — AArch64 Stack-Machine IR -> Machine Code Backend
 *
 * Supports BOTH:
 *   - TGT_LINUX_ARM64 (Linux AAPCS64: x0..x7, s0/d0..s7/d7, 32B struct va_list)
 *   - TGT_MACOS_ARM64 (Darwin AAPCS64: named in regs, all varargs on stack,
 *                      char * va_list, direct LC_MAIN entry)
 *
 * Stack-machine codegen invariants:
 *   - Value accumulator V0 = x0 (float/double carried as raw IEEE-754 bits in
 *     w0/x0; moved to s0/d0 for FP arithmetic, casts, calls, and returns).
 *   - Secondary operand V1 = x1.
 *   - SP is kept 16-byte aligned at EVERY instruction:
 *       push V0 = str x0, [sp, #-16]!
 *       pop  V1 = ldr x1, [sp], #16
 *   - Every function saves x29, x30 and callee-saved x19 (used to preserve SP
 *     around IR_CALL / IR_CALL_IND without overlapping fn->frame_sz locals).
 * ============================================================================ */

#include "s2.h"

/* ---- Raw AArch64 32-bit Instruction Emitters ----------------------------- */

static void a64_w(unsigned long insn) {
  buf_u32(&G_TEXT, insn & 0xFFFFFFFFUL);
}

static void a64_mov_imm64(int rd, s2_u64 v) {
  unsigned long r = (unsigned long)(rd & 31);
  unsigned long w0 = (unsigned long)(v & (s2_u64)0xFFFFUL);
  unsigned long w1 = (unsigned long)((v >> 16) & (s2_u64)0xFFFFUL);
  unsigned long w2 = (unsigned long)((v >> 32) & (s2_u64)0xFFFFUL);
  unsigned long w3 = (unsigned long)((v >> 48) & (s2_u64)0xFFFFUL);
  a64_w(0xD2800000UL | (w0 << 5) | r); /* movz Xd, #w0 */
  if (w1 != 0UL) a64_w(0xF2A00000UL | (w1 << 5) | r); /* movk Xd, #w1, lsl #16 */
  if (w2 != 0UL) a64_w(0xF2C00000UL | (w2 << 5) | r); /* movk Xd, #w2, lsl #32 */
  if (w3 != 0UL) a64_w(0xF2E00000UL | (w3 << 5) | r); /* movk Xd, #w3, lsl #48 */
}

static void a64_mov_x(int rd, int rm) {
  a64_w(0xAA0003E0UL | (((unsigned long)(rm & 31)) << 16) | (unsigned long)(rd & 31));
}

static void a64_add_x(int rd, int rn, int rm) {
  a64_w(0x8B000000UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_sub_x(int rd, int rn, int rm) {
  a64_w(0xCB000000UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_add_imm(int rd, int rn, unsigned long imm12) {
  a64_w(0x91000000UL | ((imm12 & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_sub_imm(int rd, int rn, unsigned long imm12) {
  a64_w(0xD1000000UL | ((imm12 & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_mul_x(int rd, int rn, int rm) {
  a64_w(0x9B007C00UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_and_x(int rd, int rn, int rm) {
  a64_w(0x8A000000UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_orr_x(int rd, int rn, int rm) {
  a64_w(0xAA000000UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_eor_x(int rd, int rn, int rm) {
  a64_w(0xCA000000UL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rd & 31));
}

static void a64_ldr_x_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xF9400000UL | (((off >> 3) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_str_x_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xF9000000UL | (((off >> 3) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_ldrsw_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xB9800000UL | (((off >> 2) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_str_w_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xB9000000UL | (((off >> 2) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_ldr_s_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xBD400000UL | (((off >> 2) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_str_s_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xBD000000UL | (((off >> 2) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_ldr_d_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xFD400000UL | (((off >> 3) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_str_d_uoff(int rt, int rn, unsigned long off) {
  a64_w(0xFD000000UL | (((off >> 3) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_str_q_uoff(int rt, int rn, unsigned long off) {
  a64_w(0x3D800000UL | (((off >> 4) & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5) | (unsigned long)(rt & 31));
}

static void a64_push_x0(void) {
  a64_w(0xF81F0FE0UL); /* str x0, [sp, #-16]! */
}

static void a64_pop_x(int rt) {
  a64_w(0xF84107E0UL | (unsigned long)(rt & 31)); /* ldr Xt, [sp], #16 */
}

static void a64_cmp_x(int rn, int rm) {
  a64_w(0xEB00001FUL | (((unsigned long)(rm & 31)) << 16) |
        (((unsigned long)(rn & 31)) << 5));
}

static void a64_cmp_imm(int rn, unsigned long imm12) {
  a64_w(0xF100001FUL | ((imm12 & 0xFFFUL) << 10) |
        (((unsigned long)(rn & 31)) << 5));
}

/* CSET Xd, cond (cond: 0=eq, 1=ne, 2=hs, 3=lo, 4=mi, 8=hi, 9=ls, A=ge, B=lt, C=gt, D=le) */
static void a64_cset(int rd, unsigned long cond) {
  a64_w(0x9A9F07E0UL | (((cond ^ 1UL) & 15UL) << 12) | (unsigned long)(rd & 31));
}

/* Compute Xd = x29 + signed_off safely for arbitrary 64-bit offsets (e.g. > 64 KiB) */
static void a64_lea_fp_reg(int rd, s2_i64 signed_off) {
  if (signed_off == 0) {
    a64_mov_x(rd, 29);
  } else if (signed_off > 0 && signed_off < 4096) {
    a64_add_imm(rd, 29, (unsigned long)signed_off);
  } else if (signed_off < 0 && -signed_off < 4096) {
    a64_sub_imm(rd, 29, (unsigned long)(-signed_off));
  } else {
    a64_mov_imm64(rd, (s2_u64)signed_off);
    a64_add_x(rd, 29, rd);
  }
}

/* Adjust sp -= bytes (bytes must be a non-negative multiple of 16) */
static void a64_sub_sp(long bytes) {
  if (bytes <= 0L) return;
  if (bytes < 4096L) {
    a64_sub_imm(31, 31, (unsigned long)bytes);
  } else {
    a64_mov_imm64(9, (s2_u64)bytes);
    a64_w(0xCB2963FFUL); /* sub sp, sp, x9, uxtx */
  }
}

/* Set sp = Xn + bytes (bytes must be non-negative) */
static void a64_set_sp_from(int rn, long bytes) {
  if (bytes >= 0L && bytes < 4096L) {
    a64_add_imm(31, rn, (unsigned long)bytes);
  } else {
    a64_mov_imm64(9, (s2_u64)bytes);
    a64_add_x(9, rn, 9);
    a64_add_imm(31, 9, 0UL); /* mov sp, x9 */
  }
}

/* Emit ADRP + ADD placeholder pair carrying rd in bits [4:0] for patcher */
static void a64_emit_adrp_add(int rd, int tsec, long sym_id, s2_i64 addend) {
  unsigned long r = (unsigned long)(rd & 31);
  add_reloc(RSEC_TEXT, G_TEXT.len, RK_A64_ADRP, tsec, sym_id, addend);
  a64_w(0x90000000UL | r);
  a64_w(0x91000000UL | (r << 5) | r);
}

/* Emit ADRP + LDR GOT placeholder pair; addend encodes destination register rd */
static void a64_emit_got_ldr(int rd, long imp_idx) {
  unsigned long r = (unsigned long)(rd & 31);
  add_reloc(RSEC_TEXT, G_TEXT.len, RK_A64_GOT, RT_GOT, imp_idx, (long)rd);
  a64_w(0x90000000UL | r);
  a64_w(0xF9400000UL | (r << 5) | r);
}

static void a64_patch_b26(long off, long target) {
  long diff = (target - off) / 4L;
  unsigned long orig = (unsigned long)G_TEXT.d[off + 3] << 24;
  patch_u32(&G_TEXT, off, (orig & 0xFC000000UL) | ((unsigned long)diff & 0x03FFFFFFUL));
}

static void a64_patch_bcond19(long off, long target, unsigned long cond) {
  long diff = (target - off) / 4L;
  patch_u32(&G_TEXT, off,
            0x54000000UL | (((unsigned long)diff & 0x7FFFFUL) << 5) | (cond & 15UL));
}

static void a64_emit_cbnz(int rt, long target_off) {
  long diff = (target_off - G_TEXT.len) / 4L;
  a64_w(0xB5000000UL | (((unsigned long)diff & 0x7FFFFUL) << 5) | (unsigned long)(rt & 31));
}

/* ---- Type Classification Helpers ----------------------------------------- */

static int a64_is_flt(int k) {
  return k == TY_FLOAT || k == TY_DOUBLE;
}

static int a64_is_u(int k) {
  return k == TY_BOOL || k == TY_UCHAR || k == TY_USHORT || k == TY_UINT ||
         k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}

static int a64_is_64(int k) {
  return k == TY_LONG || k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}

/* ---- Memory Load / Store on V0=x0, V1=x1 --------------------------------- */

static void a64_load(int tyk) {
  switch (tyk) {
  case TY_BOOL:
  case TY_UCHAR:  a64_w(0x39400000UL); break; /* ldrb  w0, [x0] */
  case TY_CHAR:   a64_w(0x39800000UL); break; /* ldrsb x0, [x0] */
  case TY_USHORT: a64_w(0x79400000UL); break; /* ldrh  w0, [x0] */
  case TY_SHORT:  a64_w(0x79800000UL); break; /* ldrsh x0, [x0] */
  case TY_UINT:
  case TY_FLOAT:  a64_w(0xB9400000UL); break; /* ldr   w0, [x0] */
  case TY_INT:    a64_w(0xB9800000UL); break; /* ldrsw x0, [x0] */
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE:
  case TY_PTR:    a64_w(0xF9400000UL); break; /* ldr   x0, [x0] */
  default: break;
  }
}

/* Store V0 (x0) into [x1]; preserves V0 (normalizes TY_BOOL to 0/1) */
static void a64_store(int tyk) {
  switch (tyk) {
  case TY_BOOL:
    a64_cmp_imm(0, 0UL);
    a64_cset(0, 1UL);       /* cset x0, ne */
    a64_w(0x39000020UL);    /* strb w0, [x1] */
    break;
  case TY_CHAR:
  case TY_UCHAR:  a64_w(0x39000020UL); break; /* strb w0, [x1] */
  case TY_SHORT:
  case TY_USHORT: a64_w(0x79000020UL); break; /* strh w0, [x1] */
  case TY_INT:
  case TY_UINT:
  case TY_FLOAT:  a64_w(0xB9000020UL); break; /* str  w0, [x1] */
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE:
  case TY_PTR:    a64_w(0xF9000020UL); break; /* str  x0, [x1] */
  default: break;
  }
}

/* ---- Type Cast on V0=x0 (touches ONLY x0, s0, d0!) ----------------------- */

static void a64_cast(int from, int to) {
  if (to == TY_VOID || from == to) return;

  if (to == TY_BOOL) {
    if (from == TY_FLOAT) {
      a64_w(0x1E270000UL); /* fmov s0, w0 */
      a64_w(0x1E202008UL); /* fcmp s0, #0.0 */
      a64_cset(0, 1UL);    /* cset x0, ne (NaN -> Z=0 -> 1!) */
    } else if (from == TY_DOUBLE) {
      a64_w(0x9E670000UL); /* fmov d0, x0 */
      a64_w(0x1E602008UL); /* fcmp d0, #0.0 */
      a64_cset(0, 1UL);    /* cset x0, ne */
    } else {
      a64_cmp_imm(0, 0UL);
      a64_cset(0, 1UL);
    }
    return;
  }

  if (a64_is_flt(from) && a64_is_flt(to)) {
    if (from == TY_FLOAT && to == TY_DOUBLE) {
      a64_w(0x1E270000UL); /* fmov s0, w0 */
      a64_w(0x1E22C000UL); /* fcvt d0, s0 */
      a64_w(0x9E660000UL); /* fmov x0, d0 */
    } else if (from == TY_DOUBLE && to == TY_FLOAT) {
      a64_w(0x9E670000UL); /* fmov d0, x0 */
      a64_w(0x1E624000UL); /* fcvt s0, d0 */
      a64_w(0x1E260000UL); /* fmov w0, s0 */
    }
    return;
  }

  if (!a64_is_flt(from) && a64_is_flt(to)) {
    int is_u = a64_is_u(from);
    if (to == TY_FLOAT) {
      a64_w(is_u ? 0x9E230000UL : 0x9E220000UL); /* ucvtf/scvtf s0, x0 */
      a64_w(0x1E260000UL);                       /* fmov w0, s0 */
    } else {
      a64_w(is_u ? 0x9E630000UL : 0x9E620000UL); /* ucvtf/scvtf d0, x0 */
      a64_w(0x9E660000UL);                       /* fmov x0, d0 */
    }
    return;
  }

  if (a64_is_flt(from) && !a64_is_flt(to)) {
    int is_u = a64_is_u(to);
    if (from == TY_FLOAT) {
      a64_w(0x1E270000UL);                       /* fmov s0, w0 */
      a64_w(is_u ? 0x9E390000UL : 0x9E380000UL); /* fcvtzu/fcvtzs x0, s0 */
    } else {
      a64_w(0x9E670000UL);                       /* fmov d0, x0 */
      a64_w(is_u ? 0x9E790000UL : 0x9E780000UL); /* fcvtzu/fcvtzs x0, d0 */
    }
  }

  switch (to) {
  case TY_CHAR:   a64_w(0x93401C00UL); break; /* sxtb x0, w0 */
  case TY_UCHAR:  a64_w(0xD3401C00UL); break; /* uxtb x0, w0 */
  case TY_SHORT:  a64_w(0x93403C00UL); break; /* sxth x0, w0 */
  case TY_USHORT: a64_w(0xD3403C00UL); break; /* uxth x0, w0 */
  case TY_INT:    a64_w(0x93407C00UL); break; /* sxtw x0, w0 */
  case TY_UINT:   a64_w(0x2A0003E0UL); break; /* mov  w0, w0 (zero-ext 32->64) */
  default: break;
  }
}

/* ---- Binary Operations: LHS in x1, RHS in x0 -> result in x0 ------------- */

static void a64_binop(int op, int tyk) {
  if (a64_is_flt(tyk)) {
    int is_dbl = (tyk == TY_DOUBLE);
    if (is_dbl) {
      a64_w(0x9E670021UL); /* fmov d1, x1 (LHS) */
      a64_w(0x9E670000UL); /* fmov d0, x0 (RHS) */
    } else {
      a64_w(0x1E270021UL); /* fmov s1, w1 (LHS) */
      a64_w(0x1E270000UL); /* fmov s0, w0 (RHS) */
    }
    if (op == '+' || op == '-' || op == '*' || op == '/') {
      unsigned long fbase = is_dbl ? 0x1E600820UL : 0x1E200820UL; /* Rn=1, Rm=0, Rd=0 */
      if (op == '+')      a64_w(fbase | 0x2000UL); /* fadd */
      else if (op == '-') a64_w(fbase | 0x3000UL); /* fsub */
      else if (op == '*') a64_w(fbase | 0x0000UL); /* fmul */
      else                a64_w(fbase | 0x1000UL); /* fdiv */
      a64_w(is_dbl ? 0x9E660000UL : 0x1E260000UL); /* fmov x0/w0, d0/s0 */
      return;
    }
    /* IEEE-754 comparison: fcmp d1/s1, d0/s0 (NaN-safe conditions!) */
    a64_w(is_dbl ? 0x1E602020UL : 0x1E202020UL); /* fcmp d1/s1, d0/s0 */
    if (op == S2TK_EQ)      a64_cset(0, 0x0UL); /* eq */
    else if (op == S2TK_NE) a64_cset(0, 0x1UL); /* ne (true on NaN) */
    else if (op == '<')   a64_cset(0, 0x4UL); /* mi (N==1, false on NaN) */
    else if (op == S2TK_LE) a64_cset(0, 0x9UL); /* ls (C==0||Z==1, false on NaN) */
    else if (op == '>')   a64_cset(0, 0xCUL); /* gt (false on NaN) */
    else if (op == S2TK_GE) a64_cset(0, 0xAUL); /* ge (false on NaN) */
    return;
  }

  {
    int is_u = a64_is_u(tyk);
    int is_64 = a64_is_64(tyk);
    switch (op) {
    case '+':
      a64_add_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case '-':
      a64_sub_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case '*':
      a64_mul_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case '/':
      if (is_64) {
        a64_w(is_u ? 0x9AC00820UL : 0x9AC00C20UL); /* udiv/sdiv x0, x1, x0 */
      } else {
        a64_w(is_u ? 0x1AC00820UL : 0x1AC00C20UL); /* udiv/sdiv w0, w1, w0 */
        if (!is_u) a64_cast(TY_LONG, tyk);
      }
      break;
    case '%':
      if (is_64) {
        a64_w(is_u ? 0x9AC00829UL : 0x9AC00C29UL); /* udiv/sdiv x9, x1, x0 */
        a64_w(0x9B008520UL);                       /* msub x0, x9, x0, x1 */
      } else {
        a64_w(is_u ? 0x1AC00829UL : 0x1AC00C29UL); /* udiv/sdiv w9, w1, w0 */
        a64_w(0x1B008520UL);                       /* msub w0, w9, w0, w1 */
        if (!is_u) a64_cast(TY_LONG, tyk);
      }
      break;
    case '&':
      a64_and_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case '|':
      a64_orr_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case '^':
      a64_eor_x(0, 1, 0);
      if (!is_64) a64_cast(TY_LONG, tyk);
      break;
    case S2TK_SHL:
      if (is_64) {
        a64_w(0x9AC02020UL); /* lslv x0, x1, x0 */
      } else {
        a64_w(0x1AC02020UL); /* lslv w0, w1, w0 */
        if (!is_u) a64_cast(TY_LONG, tyk);
      }
      break;
    case S2TK_SHR:
      if (is_64) {
        a64_w(is_u ? 0x9AC02420UL : 0x9AC02820UL); /* lsrv/asrv x0, x1, x0 */
      } else {
        a64_w(is_u ? 0x1AC02420UL : 0x1AC02820UL); /* lsrv/asrv w0, w1, w0 */
        if (!is_u) a64_cast(TY_LONG, tyk);
      }
      break;
    case S2TK_EQ: a64_cmp_x(1, 0); a64_cset(0, 0x0UL); break;
    case S2TK_NE: a64_cmp_x(1, 0); a64_cset(0, 0x1UL); break;
    case '<':   a64_cmp_x(1, 0); a64_cset(0, is_u ? 0x3UL : 0xBUL); break;
    case S2TK_LE: a64_cmp_x(1, 0); a64_cset(0, is_u ? 0x9UL : 0xDUL); break;
    case '>':   a64_cmp_x(1, 0); a64_cset(0, is_u ? 0x8UL : 0xCUL); break;
    case S2TK_GE: a64_cmp_x(1, 0); a64_cset(0, is_u ? 0x2UL : 0xAUL); break;
    default: break;
    }
  }
}

/* ---- Call Site Emission (Linux AAPCS64 & Darwin AAPCS64) ----------------- */

static void a64_emit_call(int is_ind, long gid, long sig_id) {
  S2CallSig *cs = &G_CALL_SIGS[sig_id];
  int nargs = cs->nargs;
  int is_macos = (G_TARGET == TGT_MACOS_ARM64);
  int gp_idx[64], fp_idx[64], stk_idx[64];
  int ngp = 0, nfp = 0, nstk = 0;
  long stk_bytes;
  long pop_bytes;
  int i;

  /* Preserve stack pointer holding 16-byte-spaced evaluated args in x19 */
  a64_add_imm(19, 31, 0UL); /* mov x19, sp */

  for (i = 0; i < nargs; i++) {
    unsigned char ak = G_ARG_KINDS[cs->arg_off + i];
    /* Darwin AAPCS64: ALL variadic args (index >= nfixed) go on the stack! */
    if (is_macos && cs->is_vararg && cs->nfixed >= 0 && i >= cs->nfixed) {
      stk_idx[nstk++] = i;
    } else if (ak == ARG_GP) {
      if (ngp < 8) gp_idx[ngp++] = i;
      else stk_idx[nstk++] = i;
    } else {
      if (nfp < 8) fp_idx[nfp++] = i;
      else stk_idx[nstk++] = i;
    }
  }

  /* Pack overflow / Darwin variadic args in 8-byte slots; keep SP 16B-aligned */
  stk_bytes = ((long)nstk * 8L + 15L) & ~15L;
  if (stk_bytes > 0L) {
    a64_sub_sp(stk_bytes);
    for (i = 0; i < nstk; i++) {
      unsigned long src_off = (unsigned long)(nargs - 1 - stk_idx[i]) * 16UL;
      unsigned long dst_off = (unsigned long)i * 8UL;
      a64_ldr_x_uoff(9, 19, src_off);
      a64_str_x_uoff(9, 31, dst_off);
    }
  }

  /* Load GP register arguments x0..x7 */
  for (i = 0; i < ngp; i++) {
    unsigned long src_off = (unsigned long)(nargs - 1 - gp_idx[i]) * 16UL;
    a64_ldr_x_uoff(i, 19, src_off);
  }

  /* Load FP register arguments s0..s7 / d0..d7 */
  for (i = 0; i < nfp; i++) {
    unsigned char ak = G_ARG_KINDS[cs->arg_off + fp_idx[i]];
    unsigned long src_off = (unsigned long)(nargs - 1 - fp_idx[i]) * 16UL;
    if (ak == ARG_DBL) a64_ldr_d_uoff(i, 19, src_off);
    else               a64_ldr_s_uoff(i, 19, src_off);
  }

  /* Call target */
  if (is_ind) {
    unsigned long fn_off = (unsigned long)nargs * 16UL;
    a64_ldr_x_uoff(16, 19, fn_off);
    a64_w(0xD63F0200UL); /* blr x16 */
  } else {
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_A64_BL26, RT_GLOB, gid, 0);
    a64_w(0x94000000UL); /* bl target */
  }

  /* Restore SP past evaluated args (+ fn ptr slot if indirect) */
  pop_bytes = (long)(nargs + (is_ind ? 1 : 0)) * 16L;
  a64_set_sp_from(19, pop_bytes);

  /* Move the return value into V0. FP values become IEEE-754 bits. AAPCS64 leaves the
   * upper bits of a small integer undefined, so a libc `int` (`strcmp`, `fgetc`)
   * needs a sign extension here. */
  if (cs->ret_kind == TY_FLOAT) {
    a64_w(0x1E260000UL); /* fmov w0, s0 */
  } else if (cs->ret_kind == TY_DOUBLE) {
    a64_w(0x9E660000UL); /* fmov x0, d0 */
  } else if (cs->ret_kind != TY_VOID) {
    a64_cast(TY_LONG, cs->ret_kind == TY_BOOL ? TY_UCHAR : cs->ret_kind);
  }
}

/* ---- Function Codegen ---------------------------------------------------- */

typedef struct A64LblFix {
  long off;
  int  lbl;
} A64LblFix;

static void a64_add_lbl_fix(A64LblFix **lfix, long *nlfix, long *clfix, long off, int lbl) {
  if (*nlfix >= *clfix) {
    *clfix = *clfix ? (*clfix) * 2L : 128L;
    *lfix = (A64LblFix *)s2_realloc(*lfix, (*clfix) * (long)sizeof(A64LblFix));
  }
  (*lfix)[*nlfix].off = off;
  (*lfix)[*nlfix].lbl = lbl;
  (*nlfix)++;
}

static void a64_emit_func(S2Func *fn) {
  int is_macos = (G_TARGET == TGT_MACOS_ARM64);
  long locals_sz = (fn->frame_sz + 15L) & ~15L;
  long x19_off = locals_sz + 16L;     /* [x29 - x19_off] = saved x19 (zero overlap with locals) */
  long gr_top_off = x19_off;          /* Linux vararg: __gr_top = x29 - gr_top_off */
  long gr_base_off = gr_top_off + 64L;
  long vr_top_off = gr_base_off;      /* Linux vararg: __vr_top = x29 - vr_top_off */
  long vr_base_off = vr_top_off + 128L;
  long total_frame = (fn->is_vararg && !is_macos) ? vr_base_off : x19_off;
  long *lbl_offs = NULL;
  A64LblFix *lfix = NULL;
  long nlfix = 0, clfix = 0;
  int i;
  long opi;

  fn->text_off = G_TEXT.len;
  G_GLOBS[fn->gid].off = fn->text_off;

  if (fn->nlabels > 0) {
    lbl_offs = (long *)s2_alloc((long)fn->nlabels * (long)sizeof(long));
  }

  /* Prologue: save x29, x30; establish frame pointer; allocate frame; save x19 */
  a64_w(0xA9BF7BFDUL); /* stp x29, x30, [sp, #-16]! */
  a64_w(0x910003FDUL); /* mov x29, sp */
  a64_sub_sp(total_frame);
  a64_lea_fp_reg(9, -x19_off);
  a64_str_x_uoff(19, 9, 0UL);

  /* Linux AAPCS64 variadic prologue: save x0..x7 (64B) and q0..q7 (128B) */
  if (fn->is_vararg && !is_macos) {
    int r;
    a64_lea_fp_reg(9, -gr_base_off);
    for (r = 0; r < 8; r++) a64_str_x_uoff(r, 9, (unsigned long)r * 8UL);
    a64_lea_fp_reg(9, -vr_base_off);
    for (r = 0; r < 8; r++) a64_str_q_uoff(r, 9, (unsigned long)r * 16UL);
  }

  /* Spill incoming named parameters into their local slots [x29 + slot] */
  {
    int ngp = 0, nfp = 0, nov = 0;
    for (i = 0; i < fn->nparams; i++) {
      int pk = fn->param_kinds[i];
      long slot = fn->param_offs[i];
      a64_lea_fp_reg(9, slot);
      if (a64_is_flt(pk)) {
        if (nfp < 8) {
          if (pk == TY_DOUBLE) a64_str_d_uoff(nfp, 9, 0UL);
          else                 a64_str_s_uoff(nfp, 9, 0UL);
          nfp++;
        } else {
          a64_lea_fp_reg(10, 16L + (long)nov * 8L);
          a64_ldr_x_uoff(10, 10, 0UL);
          a64_str_x_uoff(10, 9, 0UL);
          nov++;
        }
      } else {
        if (ngp < 8) {
          a64_str_x_uoff(ngp, 9, 0UL);
          ngp++;
        } else {
          a64_lea_fp_reg(10, 16L + (long)nov * 8L);
          a64_ldr_x_uoff(10, 10, 0UL);
          a64_str_x_uoff(10, 9, 0UL);
          nov++;
        }
      }
    }
  }

  /* Translate all 28 Stack-IR opcodes */
  for (opi = 0; opi < fn->nops; opi++) {
    S2Op *o = &fn->ops[opi];
    switch (o->op) {
    case IR_NOP:
      break;
    case IR_LABEL:
      lbl_offs[(long)o->a] = G_TEXT.len;
      break;
    case IR_IMM:
      a64_mov_imm64(0, (s2_u64)o->a);
      break;
    case IR_LEA_LOCAL:
      a64_lea_fp_reg(0, o->a);
      break;
    case IR_SAVE_LOCAL:
      a64_lea_fp_reg(9, o->a);
      a64_w(0xF9000120UL); /* str x0, [x9] */
      break;
    case IR_LEA_RO:
      a64_emit_adrp_add(0, RT_RODATA, 0, o->a);
      break;
    case IR_LEA_FUNC:
      a64_emit_adrp_add(0, RT_GLOB, (long)o->a, 0);
      break;
    case IR_LEA_GLOBAL: {
      S2Global *g = &G_GLOBS[(long)o->a];
      if (!g->is_defined && g->imp_idx >= 0) {
        a64_emit_got_ldr(0, g->imp_idx);
        if (o->b != 0) {
          a64_mov_imm64(9, (s2_u64)o->b);
          a64_add_x(0, 0, 9);
        }
      } else {
        a64_emit_adrp_add(0, RT_GLOB, (long)o->a, o->b);
      }
      break;
    }
    case IR_LOAD:
      a64_load((int)o->a);
      break;
    case IR_STORE:
      a64_pop_x(1);
      a64_store((int)o->a);
      break;
    case IR_MEMCPY:
      a64_pop_x(1); /* x1 = dst, x0 = src */
      if (o->a > 0) {
        long loop_off;
        a64_mov_x(9, 1);  /* dst cursor */
        a64_mov_x(10, 0); /* src cursor */
        a64_mov_imm64(11, (s2_u64)o->a);
        loop_off = G_TEXT.len;
        a64_w(0x3940014CUL); /* ldrb w12, [x10] */
        a64_w(0x3900012CUL); /* strb w12, [x9] */
        a64_add_imm(10, 10, 1UL);
        a64_add_imm(9, 9, 1UL);
        a64_sub_imm(11, 11, 1UL);
        a64_emit_cbnz(11, loop_off);
      }
      a64_mov_x(0, 1); /* leave dst in V0 */
      break;
    case IR_ZERO:
      if (o->a > 0) {
        long loop_off;
        a64_mov_x(9, 0); /* cursor */
        a64_mov_imm64(10, (s2_u64)o->a);
        loop_off = G_TEXT.len;
        a64_w(0x3900013FUL); /* strb wzr, [x9] */
        a64_add_imm(9, 9, 1UL);
        a64_sub_imm(10, 10, 1UL);
        a64_emit_cbnz(10, loop_off);
      }
      break;
    case IR_PUSH:
      a64_push_x0();
      break;
    case IR_POP_V1:
      a64_pop_x(1);
      break;
    case IR_BINOP:
      /* Stack top = LHS, x0 = RHS -> pop LHS into x1 */
      a64_pop_x(1);
      if (o->a == '+' && o->c != 0) {
        a64_mov_imm64(9, (s2_u64)o->c);
        a64_mul_x(1, 1, 9);
      }
      a64_binop((int)o->a, (int)o->b);
      break;
    case IR_UNOP:
      if (o->a == UOP_NEG) {
        if (o->b == TY_FLOAT) {
          a64_mov_imm64(9, (s2_u64)0x80000000UL);
          a64_eor_x(0, 0, 9);
        } else if (o->b == TY_DOUBLE) {
          a64_mov_imm64(9, S2_U64_C(0x80000000UL, 0UL));
          a64_eor_x(0, 0, 9);
        } else {
          a64_w(0xCB0003E0UL); /* neg x0, x0 */
          if (!a64_is_64((int)o->b)) a64_cast(TY_LONG, (int)o->b);
        }
      } else if (o->a == UOP_BITNOT) {
        a64_w(0xAA2003E0UL); /* mvn x0, x0 */
        if (!a64_is_64((int)o->b)) a64_cast(TY_LONG, (int)o->b);
      } else if (o->a == UOP_LNOT) {
        if (a64_is_flt((int)o->b)) a64_cast((int)o->b, TY_BOOL);
        a64_cmp_imm(0, 0UL);
        a64_cset(0, 0UL); /* cset x0, eq */
      } else if (o->a == UOP_BSWAP32) {
        a64_w(0x5AC00800UL); /* rev w0, w0 */
      } else if (o->a == UOP_BSWAP64) {
        a64_w(0xDAC00C00UL); /* rev x0, x0 */
      }
      break;
    case IR_CAST:
      if (o->c == 1L) {
        /* Cast top-of-stack slot while preserving V0 (x0) in x2 */
        a64_mov_x(2, 0);
        a64_pop_x(0);
        a64_cast((int)o->a, (int)o->b);
        a64_push_x0();
        a64_mov_x(0, 2);
      } else {
        a64_cast((int)o->a, (int)o->b);
      }
      break;
    case IR_JMP:
      a64_add_lbl_fix(&lfix, &nlfix, &clfix, G_TEXT.len, (int)o->a);
      a64_w(0x14000000UL); /* b target */
      break;
    case IR_JZ:
    case IR_JNZ:
      if (o->b) a64_cast((o->b == TY_FLOAT) ? TY_FLOAT : TY_DOUBLE, TY_BOOL);
      /* Use +/-128 MiB unconditional B behind a 1-insn skip so huge funcs never overflow imm19 */
      a64_w((o->op == IR_JZ) ? 0xB5000040UL : 0xB4000040UL); /* cbnz/cbz x0, +8 */
      a64_add_lbl_fix(&lfix, &nlfix, &clfix, G_TEXT.len, (int)o->a);
      a64_w(0x14000000UL); /* b target */
      break;
    case IR_CALL:
      a64_emit_call(0, (long)o->a, (long)o->b);
      break;
    case IR_CALL_IND:
      a64_emit_call(1, 0, (long)o->a);
      break;
    case IR_RET:
      if (o->a == TY_FLOAT) {
        a64_w(0x1E270000UL); /* fmov s0, w0 */
      } else if (o->a == TY_DOUBLE) {
        a64_w(0x9E670000UL); /* fmov d0, x0 */
      }
      a64_lea_fp_reg(9, -x19_off);
      a64_ldr_x_uoff(19, 9, 0UL);
      a64_w(0x910003BFUL); /* mov sp, x29 */
      a64_w(0xA8C17BFDUL); /* ldp x29, x30, [sp], #16 */
      a64_w(0xD65F03C0UL); /* ret */
      break;
    case IR_VA_START: {
      s2_i64 ov_named = 0;
      if (o->a > 8) ov_named += (o->a - 8);
      if (o->b > 8) ov_named += (o->b - 8);
      if (!is_macos) {
        /* Linux AAPCS64 32-byte va_list struct at [x0]:
           +0: __stack, +8: __gr_top, +16: __vr_top, +24: __gr_offs, +28: __vr_offs */
        s2_i64 gr_offs = (o->a < 8) ? -((8 - o->a) * 8) : 0;
        s2_i64 vr_offs = (o->b < 8) ? -((8 - o->b) * 16) : 0;
        a64_lea_fp_reg(9, 16 + ov_named * 8);
        a64_str_x_uoff(9, 0, 0UL);
        a64_lea_fp_reg(9, -gr_top_off);
        a64_str_x_uoff(9, 0, 8UL);
        a64_lea_fp_reg(9, -vr_top_off);
        a64_str_x_uoff(9, 0, 16UL);
        a64_mov_imm64(9, (s2_u64)gr_offs);
        a64_str_w_uoff(9, 0, 24UL);
        a64_mov_imm64(9, (s2_u64)vr_offs);
        a64_str_w_uoff(9, 0, 28UL);
      } else {
        /* Darwin AAPCS64: x0 = &ap (char **); *ap = x29 + 16 + overflow_named*8 */
        a64_lea_fp_reg(9, 16 + ov_named * 8);
        a64_str_x_uoff(9, 0, 0UL);
      }
      break;
    }
    case IR_VA_COPY:
      a64_pop_x(1); /* x1 = dst, x0 = src */
      if (!is_macos) {
        a64_ldr_x_uoff(9, 0, 0UL);  a64_str_x_uoff(9, 1, 0UL);
        a64_ldr_x_uoff(9, 0, 8UL);  a64_str_x_uoff(9, 1, 8UL);
        a64_ldr_x_uoff(9, 0, 16UL); a64_str_x_uoff(9, 1, 16UL);
        a64_ldr_x_uoff(9, 0, 24UL); a64_str_x_uoff(9, 1, 24UL);
      } else {
        a64_ldr_x_uoff(9, 0, 0UL);  a64_str_x_uoff(9, 1, 0UL);
      }
      break;
    case IR_VA_ARG:
      if (!is_macos) {
        long jov, jdn;
        if (a64_is_flt((int)o->a)) {
          a64_ldrsw_uoff(9, 0, 28UL);   /* x9 = __vr_offs (sign-extended) */
          a64_cmp_imm(9, 0UL);
          jov = G_TEXT.len; a64_w(0x5400000AUL); /* b.ge overflow */
          a64_add_imm(10, 9, 16UL);
          a64_str_w_uoff(10, 0, 28UL);  /* __vr_offs += 16 */
          a64_ldr_x_uoff(10, 0, 16UL);  /* x10 = __vr_top */
          a64_add_x(0, 10, 9);          /* x0 = __vr_top + old_offs */
          jdn = G_TEXT.len; a64_w(0x14000000UL); /* b done */
          a64_patch_bcond19(jov, G_TEXT.len, 0xAUL);
          a64_ldr_x_uoff(10, 0, 0UL);   /* x10 = __stack */
          a64_add_imm(11, 10, 8UL);
          a64_str_x_uoff(11, 0, 0UL);   /* __stack += 8 */
          a64_mov_x(0, 10);
          a64_patch_b26(jdn, G_TEXT.len);
        } else {
          a64_ldrsw_uoff(9, 0, 24UL);   /* x9 = __gr_offs (sign-extended) */
          a64_cmp_imm(9, 0UL);
          jov = G_TEXT.len; a64_w(0x5400000AUL); /* b.ge overflow */
          a64_add_imm(10, 9, 8UL);
          a64_str_w_uoff(10, 0, 24UL);  /* __gr_offs += 8 */
          a64_ldr_x_uoff(10, 0, 8UL);   /* x10 = __gr_top */
          a64_add_x(0, 10, 9);          /* x0 = __gr_top + old_offs */
          jdn = G_TEXT.len; a64_w(0x14000000UL); /* b done */
          a64_patch_bcond19(jov, G_TEXT.len, 0xAUL);
          a64_ldr_x_uoff(10, 0, 0UL);   /* x10 = __stack */
          a64_add_imm(11, 10, 8UL);
          a64_str_x_uoff(11, 0, 0UL);   /* __stack += 8 */
          a64_mov_x(0, 10);
          a64_patch_b26(jdn, G_TEXT.len);
        }
        a64_load((int)o->a);
      } else {
        /* Darwin AAPCS64: x0 = &ap (char **); p = *ap; *ap = p + 8; load *p */
        a64_ldr_x_uoff(9, 0, 0UL);
        a64_add_imm(10, 9, 8UL);
        a64_str_x_uoff(10, 0, 0UL);
        a64_mov_x(0, 9);
        a64_load((int)o->a);
      }
      break;
    case IR_BF_LOAD:
      if (o->b > 0 && o->b <= 64 && o->a >= 0 && o->a + o->b <= 64) {
        unsigned long immr = (unsigned long)o->a & 63UL;
        unsigned long imms = (unsigned long)(o->a + o->b - 1) & 63UL;
        a64_w((o->c ? 0x93400000UL : 0xD3400000UL) | (immr << 16) | (imms << 10));
      }
      break;
    case IR_BF_STORE: {
      s2_u64 mask = (o->b >= 64) ? ~((s2_u64)0) : ((((s2_u64)1) << (int)o->b) - (s2_u64)1);
      s2_u64 smask = mask << (int)o->a;
      a64_pop_x(1);     /* x1 = addr */
      a64_mov_x(2, 1);  /* save addr in x2 */
      /* Compute normalized assigned value in x4 to leave in V0 after store */
      if (o->b > 0 && o->b < 64) {
        unsigned long imms = (unsigned long)(o->b - 1) & 63UL;
        a64_w((a64_is_u((int)o->c) ? 0xD3400004UL : 0x93400004UL) | (imms << 10));
      } else {
        a64_mov_x(4, 0);
      }
      a64_mov_imm64(9, mask);
      a64_and_x(0, 0, 9);
      if (o->a > 0 && o->a < 64) {
        unsigned long immr = (unsigned long)(64 - o->a) & 63UL;
        unsigned long imms = (unsigned long)(63 - o->a) & 63UL;
        a64_w(0xD3400000UL | (immr << 16) | (imms << 10)); /* lsl x0, x0, #bit_off */
      }
      a64_mov_x(3, 0);  /* save shifted val in x3 */
      a64_mov_x(0, 2);  /* addr -> x0 */
      a64_load((int)o->c);
      a64_mov_imm64(9, ~smask);
      a64_and_x(0, 0, 9);
      a64_orr_x(0, 0, 3);
      a64_mov_x(1, 2);  /* addr -> x1 */
      a64_store((o->c == TY_BOOL) ? TY_UCHAR : (int)o->c);
      a64_mov_x(0, 4);  /* restore assigned field value in V0 */
      break;
    }
    default:
      break;
    }
  }

  /* Patch all intra-function branches */
  for (opi = 0; opi < nlfix; opi++) {
    a64_patch_b26(lfix[opi].off, lbl_offs[lfix[opi].lbl]);
  }
  s2_free(lbl_offs);
  s2_free(lfix);
}

/* ---- Static Linux ARM64 Runtime Stubs (_s1_syscall, _s1_setjmp/longjmp) -- */

static void a64_emit_static_linux_stubs(void) {
  long gid;

  gid = find_global("_s1_syscall");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    buf_align(&G_TEXT, 4);
    G_GLOBS[gid].is_func = 1;
    G_GLOBS[gid].is_defined = 2;
    G_GLOBS[gid].off = G_TEXT.len;
    /* Incoming AAPCS64: x0=n, x1=a1, x2=a2, x3=a3, x4=a4, x5=a5, x6=a6
       Linux AArch64 svc: x8=n, x0=a1, x1=a2, x2=a3, x3=a4, x4=a5, x5=a6 */
    a64_mov_x(8, 0);
    a64_mov_x(0, 1);
    a64_mov_x(1, 2);
    a64_mov_x(2, 3);
    a64_mov_x(3, 4);
    a64_mov_x(4, 5);
    a64_mov_x(5, 6);
    a64_w(0xD4000001UL); /* svc #0 */
    a64_w(0xD65F03C0UL); /* ret */
  }

  gid = find_global("_s1_setjmp");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    buf_align(&G_TEXT, 4);
    G_GLOBS[gid].is_func = 1;
    G_GLOBS[gid].is_defined = 2;
    G_GLOBS[gid].off = G_TEXT.len;
    /* x0 = env (8 longs = 64B): [x29, sp, x30, x19, x20, x21, x22, x23] */
    a64_str_x_uoff(29, 0, 0UL);
    a64_add_imm(9, 31, 0UL); /* mov x9, sp */
    a64_str_x_uoff(9,  0, 8UL);
    a64_str_x_uoff(30, 0, 16UL);
    a64_str_x_uoff(19, 0, 24UL);
    a64_str_x_uoff(20, 0, 32UL);
    a64_str_x_uoff(21, 0, 40UL);
    a64_str_x_uoff(22, 0, 48UL);
    a64_str_x_uoff(23, 0, 56UL);
    a64_mov_imm64(0, 0UL);
    a64_w(0xD65F03C0UL); /* ret */
  }

  gid = find_global("_s1_longjmp");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    buf_align(&G_TEXT, 4);
    G_GLOBS[gid].is_func = 1;
    G_GLOBS[gid].is_defined = 2;
    G_GLOBS[gid].off = G_TEXT.len;
    /* x0 = env, w1 = val (0 -> 1) */
    a64_w(0x93407C29UL); /* sxtw x9, w1 */
    a64_w(0xB5000049UL); /* cbnz x9, +8 */
    a64_mov_imm64(9, 1UL);
    a64_ldr_x_uoff(29, 0, 0UL);
    a64_ldr_x_uoff(10, 0, 8UL);
    a64_add_imm(31, 10, 0UL); /* mov sp, x10 */
    a64_ldr_x_uoff(30, 0, 16UL);
    a64_ldr_x_uoff(19, 0, 24UL);
    a64_ldr_x_uoff(20, 0, 32UL);
    a64_ldr_x_uoff(21, 0, 40UL);
    a64_ldr_x_uoff(22, 0, 48UL);
    a64_ldr_x_uoff(23, 0, 56UL);
    a64_mov_x(0, 9);
    a64_w(0xD65F03C0UL); /* ret */
  }
}

/* ---- Top-Level AArch64 Backend Entry Point ------------------------------- */

void emit_arm64_all(void) {
  long main_gid = find_global("main");
  long i;

  if (main_gid < 0 || !G_GLOBS[main_gid].is_defined) {
    s2_die("undefined reference to 'main'");
  }

  /* Register CRT / static runtime symbols BEFORE collecting imports & thunks */
  if (G_TARGET == TGT_LINUX_ARM64 && G_STATIC) {
    a64_emit_static_linux_stubs();
  } else if (G_TARGET == TGT_LINUX_ARM64 && !G_STATIC) {
    s2_ensure_extern_func("__libc_start_main");
  }

  collect_imports();

  /* Emit 12-byte GOT jump thunks for every imported external function */
  for (i = 0; i < G_NIMPS; i++) {
    if (G_IMPS[i].is_func) {
      buf_align(&G_TEXT, 4);
      G_IMPS[i].thunk_off = G_TEXT.len;
      a64_emit_got_ldr(16, i);  /* adrp x16, got@PAGE; ldr x16, [x16, got@PAGEOFF] */
      a64_w(0xD61F0200UL);      /* br x16 */
    }
  }

  /* Emit _start entry stub for Linux ARM64 (macOS LC_MAIN enters main directly) */
  if (G_TARGET == TGT_LINUX_ARM64) {
    buf_align(&G_TEXT, 16);
    G_ENTRY_OFF = G_TEXT.len;
    if (!G_STATIC) {
      long lsm_gid = find_global("__libc_start_main");
      a64_mov_imm64(29, 0UL);                    /* mov x29, #0 */
      a64_mov_imm64(30, 0UL);                    /* mov x30, #0 */
      a64_emit_adrp_add(0, RT_GLOB, main_gid, 0);/* adrp+add x0, main */
      a64_ldr_x_uoff(1, 31, 0UL);                /* ldr x1, [sp] (argc) */
      a64_add_imm(2, 31, 8UL);                   /* add x2, sp, #8 (argv) */
      a64_mov_imm64(3, 0UL);                     /* mov x3, #0 (init) */
      a64_mov_imm64(4, 0UL);                     /* mov x4, #0 (fini) */
      a64_mov_imm64(5, 0UL);                     /* mov x5, #0 (rtld_fini) */
      a64_add_imm(6, 31, 0UL);                   /* mov x6, sp (stack_end) */
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_A64_BL26, RT_GLOB, lsm_gid, 0);
      a64_w(0x94000000UL);                       /* bl __libc_start_main */
      a64_w(0xD4200000UL);                       /* brk #0 */
    } else {
      long env_gid = find_global("environ");
      a64_mov_imm64(29, 0UL);                    /* mov x29, #0 */
      a64_ldr_x_uoff(0, 31, 0UL);                /* ldr x0, [sp] (argc) */
      a64_add_imm(1, 31, 8UL);                   /* add x1, sp, #8 (argv) */
      a64_add_imm(2, 0, 1UL);                    /* x2 = argc + 1 */
      a64_w(0xD37DF042UL);                       /* lsl x2, x2, #3 (UBFM x2,x2,#61,#60) */
      a64_add_x(2, 1, 2);                        /* x2 = envp */
      if (env_gid >= 0 && G_GLOBS[env_gid].is_defined) {
        a64_emit_adrp_add(9, RT_GLOB, env_gid, 0);
        a64_str_x_uoff(2, 9, 0UL);
      }
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_A64_BL26, RT_GLOB, main_gid, 0);
      a64_w(0x94000000UL);                       /* bl main */
      a64_mov_imm64(8, 94UL);                    /* movz x8, #94 (SYS_exit_group) */
      a64_w(0xD4000001UL);                       /* svc #0 */
      a64_mov_imm64(8, 93UL);                    /* movz x8, #93 (SYS_exit) */
      a64_w(0xD4000001UL);                       /* svc #0 */
    }
  }

  /* Emit all reachable defined functions */
  for (i = 0; i < G_NFUNCS; i++) {
    if (!G_FUNCS[i].reachable) continue;
    buf_align(&G_TEXT, 16);
    a64_emit_func(&G_FUNCS[i]);
  }

  /* macOS LC_MAIN enters main() directly with dyld-supplied argc/argv/envp */
  if (G_TARGET == TGT_MACOS_ARM64) {
    G_ENTRY_OFF = G_FUNCS[G_GLOBS[main_gid].fn_idx].text_off;
  }
}
