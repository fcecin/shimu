/* ============================================================================
 * base/cc/stage2/s2_x64.c — x86_64 Stack-Machine IR -> Machine Code Backend
 *
 * Supports BOTH:
 *   - TGT_LINUX_X64 (System V AMD64 ABI: rdi,rsi,rdx,rcx,r8,r9 + xmm0..7)
 *   - TGT_WIN_X64   (Microsoft x64 ABI:  rcx,rdx,r8,r9 + xmm0..3 + 32B shadow)
 *
 * Pure stack-machine codegen:
 *   V0 = rax (float/double carried as IEEE-754 bits in eax/rax)
 *   V1 = rcx (popped from stack)
 *   rbx saved in function frame and used for dynamic 16-byte stack alignment
 *   around every IR_CALL / IR_CALL_IND!
 * ============================================================================ */

#include "s2.h"

/* ---- Raw x86_64 Emission Helpers ----------------------------------------- */

static void x1(int a) { buf_b(&G_TEXT, a); }
static void x2(int a, int b) { buf_b(&G_TEXT, a); buf_b(&G_TEXT, b); }
static void x3(int a, int b, int c) { buf_b(&G_TEXT, a); buf_b(&G_TEXT, b); buf_b(&G_TEXT, c); }
static void x4(int a, int b, int c, int d) { buf_b(&G_TEXT, a); buf_b(&G_TEXT, b); buf_b(&G_TEXT, c); buf_b(&G_TEXT, d); }
static void xu32(unsigned long v) { buf_u32(&G_TEXT, v); }
static void xu64(s2_u64 v) { buf_u64(&G_TEXT, v); }

static void x_imm64_rax(s2_u64 v) { x2(0x48, 0xB8); xu64(v); }
static void x_imm64_rcx(s2_u64 v) { x2(0x48, 0xB9); xu64(v); }
static void x_lea_rbp(long off) { x3(0x48, 0x8D, 0x85); xu32((unsigned long)off); }

static void x_load(int tyk) {
  switch (tyk) {
  case TY_BOOL:
  case TY_UCHAR:  x3(0x0F, 0xB6, 0x00); break;             /* movzx eax, byte [rax] */
  case TY_CHAR:   x4(0x48, 0x0F, 0xBE, 0x00); break;       /* movsx rax, byte [rax] */
  case TY_USHORT: x3(0x0F, 0xB7, 0x00); break;             /* movzx eax, word [rax] */
  case TY_SHORT:  x4(0x48, 0x0F, 0xBF, 0x00); break;       /* movsx rax, word [rax] */
  case TY_UINT:
  case TY_FLOAT:  x2(0x8B, 0x00); break;                   /* mov eax, dword [rax] */
  case TY_INT:    x3(0x48, 0x63, 0x00); break;             /* movsxd rax, dword [rax] */
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE:
  case TY_PTR:    x3(0x48, 0x8B, 0x00); break;             /* mov rax, qword [rax] */
  default: break;
  }
}

/* Store V0 (rax) into [rcx] */
static void x_store(int tyk) {
  switch (tyk) {
  case TY_BOOL:
    x3(0x48, 0x85, 0xC0); x3(0x0F, 0x95, 0xC0); x3(0x0F, 0xB6, 0xC0);
    x2(0x88, 0x01); break;
  case TY_CHAR:
  case TY_UCHAR:  x2(0x88, 0x01); break;
  case TY_SHORT:
  case TY_USHORT: x3(0x66, 0x89, 0x01); break;
  case TY_INT:
  case TY_UINT:
  case TY_FLOAT:  x2(0x89, 0x01); break;
  case TY_LONG:
  case TY_ULONG:
  case TY_DOUBLE:
  case TY_PTR:    x3(0x48, 0x89, 0x01); break;
  default: break;
  }
}

static int x_is_flt(int k) { return k == TY_FLOAT || k == TY_DOUBLE; }
static int x_is_u(int k) {
  return k == TY_BOOL || k == TY_UCHAR || k == TY_USHORT || k == TY_UINT ||
         k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}
static int x_is_64(int k) {
  return k == TY_LONG || k == TY_ULONG || k == TY_PTR || k == TY_ARRAY || k == TY_FUNC;
}

static void x_rax_to_xmm0_d(int from) {
  if (from == TY_FLOAT) {
    x4(0x66, 0x0F, 0x6E, 0xC0); /* movd xmm0, eax */
    x4(0xF3, 0x0F, 0x5A, 0xC0); /* cvtss2sd xmm0, xmm0 */
  } else {
    x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC0); /* movq xmm0, rax */
  }
}

static void x_cast(int from, int to) {
  if (to == TY_VOID || from == to) return;
  if (to == TY_BOOL) {
    if (x_is_flt(from)) {
      x_rax_to_xmm0_d(from);
      x4(0x66, 0x0F, 0xEF, 0xC9); /* pxor xmm1, xmm1 */
      x4(0x66, 0x0F, 0x2E, 0xC1); /* ucomisd xmm0, xmm1 */
      x3(0x0F, 0x95, 0xC0);       /* setne al */
      x3(0x0F, 0x9A, 0xC2);       /* setp dl */
      x2(0x08, 0xD0);             /* or al, dl */
      x3(0x0F, 0xB6, 0xC0);       /* movzx eax, al */
    } else {
      x3(0x48, 0x85, 0xC0);
      x3(0x0F, 0x95, 0xC0);
      x3(0x0F, 0xB6, 0xC0);
    }
    return;
  }
  if (x_is_flt(from) && x_is_flt(to)) {
    if (from == TY_FLOAT && to == TY_DOUBLE) {
      x4(0x66, 0x0F, 0x6E, 0xC0);
      x4(0xF3, 0x0F, 0x5A, 0xC0);
      x1(0x66); x4(0x48, 0x0F, 0x7E, 0xC0);
    } else if (from == TY_DOUBLE && to == TY_FLOAT) {
      x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC0);
      x4(0xF2, 0x0F, 0x5A, 0xC0);
      x4(0x66, 0x0F, 0x7E, 0xC0);
    }
    return;
  }
  if (!x_is_flt(from) && x_is_flt(to)) {
    if (from == TY_ULONG || from == TY_PTR) {
      long jbig, jdone;
      x3(0x48, 0x85, 0xC0);
      x2(0x0F, 0x88); jbig = G_TEXT.len; xu32(0UL);
      x1(0xF2); x4(0x48, 0x0F, 0x2A, 0xC0);
      x1(0xE9); jdone = G_TEXT.len; xu32(0UL);
      patch_u32(&G_TEXT, jbig, (unsigned long)(G_TEXT.len - (jbig + 4)));
      x3(0x48, 0x89, 0xC1);
      x3(0x48, 0xD1, 0xE8);
      x4(0x48, 0x83, 0xE1, 0x01);
      x3(0x48, 0x09, 0xC8);
      x1(0xF2); x4(0x48, 0x0F, 0x2A, 0xC0);
      x4(0xF2, 0x0F, 0x58, 0xC0);
      patch_u32(&G_TEXT, jdone, (unsigned long)(G_TEXT.len - (jdone + 4)));
    } else {
      x1(0xF2); x4(0x48, 0x0F, 0x2A, 0xC0);
    }
    if (to == TY_FLOAT) {
      x4(0xF2, 0x0F, 0x5A, 0xC0);
      x4(0x66, 0x0F, 0x7E, 0xC0);
    } else {
      x1(0x66); x4(0x48, 0x0F, 0x7E, 0xC0);
    }
    return;
  }
  if (x_is_flt(from) && !x_is_flt(to)) {
    x_rax_to_xmm0_d(from);
    if (to == TY_ULONG || to == TY_PTR) {
      long jbig, jdone;
      x_imm64_rcx(S2_U64_C(0x43E00000UL, 0UL));
      x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC9);
      x4(0x66, 0x0F, 0x2E, 0xC1);
      x2(0x0F, 0x83); jbig = G_TEXT.len; xu32(0UL);
      x1(0xF2); x4(0x48, 0x0F, 0x2C, 0xC0);
      x1(0xE9); jdone = G_TEXT.len; xu32(0UL);
      patch_u32(&G_TEXT, jbig, (unsigned long)(G_TEXT.len - (jbig + 4)));
      x4(0xF2, 0x0F, 0x5C, 0xC1);
      x1(0xF2); x4(0x48, 0x0F, 0x2C, 0xC0);
      x_imm64_rcx(S2_U64_C(0x80000000UL, 0UL));
      x3(0x48, 0x31, 0xC8);
      patch_u32(&G_TEXT, jdone, (unsigned long)(G_TEXT.len - (jdone + 4)));
      return;
    }
    x1(0xF2); x4(0x48, 0x0F, 0x2C, 0xC0);
  }
  switch (to) {
  case TY_CHAR:   x4(0x48, 0x0F, 0xBE, 0xC0); break;
  case TY_UCHAR:  x3(0x0F, 0xB6, 0xC0); break;
  case TY_SHORT:  x4(0x48, 0x0F, 0xBF, 0xC0); break;
  case TY_USHORT: x3(0x0F, 0xB7, 0xC0); break;
  case TY_INT:    x3(0x48, 0x63, 0xC0); break;
  case TY_UINT:   x2(0x89, 0xC0); break;
  default: break;
  }
}

/* Binary op: LHS in rax, RHS in rcx */
static void x_binop(int op, int tyk) {
  if (x_is_flt(tyk)) {
    if (tyk == TY_FLOAT) {
      x4(0x66, 0x0F, 0x6E, 0xC0); x4(0xF3, 0x0F, 0x5A, 0xC0);
      x4(0x66, 0x0F, 0x6E, 0xC9); x4(0xF3, 0x0F, 0x5A, 0xC9);
    } else {
      x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC0);
      x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC9);
    }
    if (op == '+' || op == '-' || op == '*' || op == '/') {
      if (op == '+') x4(0xF2, 0x0F, 0x58, 0xC1);
      else if (op == '-') x4(0xF2, 0x0F, 0x5C, 0xC1);
      else if (op == '*') x4(0xF2, 0x0F, 0x59, 0xC1);
      else x4(0xF2, 0x0F, 0x5E, 0xC1);
      if (tyk == TY_FLOAT) {
        x4(0xF2, 0x0F, 0x5A, 0xC0);
        x4(0x66, 0x0F, 0x7E, 0xC0);
      } else {
        x1(0x66); x4(0x48, 0x0F, 0x7E, 0xC0);
      }
      return;
    }
    if (op == S2TK_EQ) {
      x4(0x66, 0x0F, 0x2E, 0xC1); x3(0x0F, 0x94, 0xC0); x3(0x0F, 0x9B, 0xC2); x2(0x20, 0xD0); x3(0x0F, 0xB6, 0xC0);
    } else if (op == S2TK_NE) {
      x4(0x66, 0x0F, 0x2E, 0xC1); x3(0x0F, 0x95, 0xC0); x3(0x0F, 0x9A, 0xC2); x2(0x08, 0xD0); x3(0x0F, 0xB6, 0xC0);
    } else if (op == '<') {
      x4(0x66, 0x0F, 0x2E, 0xC8); x3(0x0F, 0x97, 0xC0); x3(0x0F, 0xB6, 0xC0);
    } else if (op == S2TK_LE) {
      x4(0x66, 0x0F, 0x2E, 0xC8); x3(0x0F, 0x93, 0xC0); x3(0x0F, 0xB6, 0xC0);
    } else if (op == '>') {
      x4(0x66, 0x0F, 0x2E, 0xC1); x3(0x0F, 0x97, 0xC0); x3(0x0F, 0xB6, 0xC0);
    } else if (op == S2TK_GE) {
      x4(0x66, 0x0F, 0x2E, 0xC1); x3(0x0F, 0x93, 0xC0); x3(0x0F, 0xB6, 0xC0);
    }
    return;
  }

  {
    int is_u = x_is_u(tyk);
    int is_64 = x_is_64(tyk);
    switch (op) {
    case '+': x3(0x48, 0x01, 0xC8); if (!is_64) x_cast(TY_LONG, tyk); break;
    case '-': x3(0x48, 0x29, 0xC8); if (!is_64) x_cast(TY_LONG, tyk); break;
    case '*': x4(0x48, 0x0F, 0xAF, 0xC1); if (!is_64) x_cast(TY_LONG, tyk); break;
    case '/':
    case '%':
      if (is_64) {
        if (is_u) { x2(0x31, 0xD2); x3(0x48, 0xF7, 0xF1); }
        else      { x2(0x48, 0x99); x3(0x48, 0xF7, 0xF9); }
        if (op == '%') x3(0x48, 0x89, 0xD0);
      } else {
        if (is_u) { x2(0x31, 0xD2); x2(0xF7, 0xF1); if (op == '%') x2(0x89, 0xD0); }
        else      { x1(0x99); x2(0xF7, 0xF9); if (op == '%') x3(0x48, 0x63, 0xC2); else x3(0x48, 0x63, 0xC0); }
      }
      break;
    case '&': x3(0x48, 0x21, 0xC8); if (!is_64) x_cast(TY_LONG, tyk); break;
    case '|': x3(0x48, 0x09, 0xC8); if (!is_64) x_cast(TY_LONG, tyk); break;
    case '^': x3(0x48, 0x31, 0xC8); if (!is_64) x_cast(TY_LONG, tyk); break;
    case S2TK_SHL:
      if (is_64) x3(0x48, 0xD3, 0xE0);
      else { x2(0xD3, 0xE0); if (!is_u) x3(0x48, 0x63, 0xC0); }
      break;
    case S2TK_SHR:
      if (is_64) { if (is_u) x3(0x48, 0xD3, 0xE8); else x3(0x48, 0xD3, 0xF8); }
      else { if (is_u) x2(0xD3, 0xE8); else { x2(0xD3, 0xF8); x3(0x48, 0x63, 0xC0); } }
      break;
    case S2TK_EQ: x3(0x48, 0x39, 0xC8); x3(0x0F, 0x94, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    case S2TK_NE: x3(0x48, 0x39, 0xC8); x3(0x0F, 0x95, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    case '<':   x3(0x48, 0x39, 0xC8); x3(0x0F, is_u ? 0x92 : 0x9C, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    case S2TK_LE: x3(0x48, 0x39, 0xC8); x3(0x0F, is_u ? 0x96 : 0x9E, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    case '>':   x3(0x48, 0x39, 0xC8); x3(0x0F, is_u ? 0x97 : 0x9F, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    case S2TK_GE: x3(0x48, 0x39, 0xC8); x3(0x0F, is_u ? 0x93 : 0x9D, 0xC0); x3(0x0F, 0xB6, 0xC0); break;
    default: break;
    }
  }
}

/* Load qword from [rbx + disp32] into GP reg (0=rdi,1=rsi,2=rdx,3=rcx,4=r8,5=r9) */
static void x_load_sysv_gp(int idx, long disp) {
  static const unsigned char rex[6] = { 0x48, 0x48, 0x48, 0x48, 0x4C, 0x4C };
  static const unsigned char mod[6] = { 0xBB, 0xB3, 0x93, 0x8B, 0x83, 0x8B };
  x3(rex[idx], 0x8B, mod[idx]); xu32((unsigned long)disp);
}

/* Load qword from [rbx + disp32] into Win64 GP reg (0=rcx,1=rdx,2=r8,3=r9) */
static void x_load_win_gp(int idx, long disp) {
  static const unsigned char rex[4] = { 0x48, 0x48, 0x4C, 0x4C };
  static const unsigned char mod[4] = { 0x8B, 0x93, 0x83, 0x8B };
  x3(rex[idx], 0x8B, mod[idx]); xu32((unsigned long)disp);
}

/* Load float/double from [rbx + disp32] into xmm0..xmm7 */
static void x_load_xmm(int idx, int is_dbl, long disp) {
  x4(is_dbl ? 0xF2 : 0xF3, 0x0F, 0x10, (unsigned char)(0x83 | (idx << 3)));
  xu32((unsigned long)disp);
}

/* Store incoming GP param reg into [rbp + off] (SysV: 0=rdi..5=r9) */
static void x_store_sysv_gp_rbp(int idx, long off) {
  static const unsigned char rex[6] = { 0x48, 0x48, 0x48, 0x48, 0x4C, 0x4C };
  static const unsigned char mod[6] = { 0xBD, 0xB5, 0x95, 0x8D, 0x85, 0x8D };
  x3(rex[idx], 0x89, mod[idx]); xu32((unsigned long)off);
}

/* Store incoming Win64 GP param reg into [rbp + off] (0=rcx,1=rdx,2=r8,3=r9) */
static void x_store_win_gp_rbp(int idx, long off) {
  static const unsigned char rex[4] = { 0x48, 0x48, 0x4C, 0x4C };
  static const unsigned char mod[4] = { 0x8D, 0x95, 0x85, 0x8D };
  x3(rex[idx], 0x89, mod[idx]); xu32((unsigned long)off);
}

/* Store incoming xmm0..xmm7 into [rbp + off] (8-byte movsd or 4-byte movss) */
static void x_store_xmm_rbp(int idx, int is_dbl, long off) {
  x4(is_dbl ? 0xF2 : 0xF3, 0x0F, 0x11, (unsigned char)(0x85 | (idx << 3)));
  xu32((unsigned long)off);
}

/* Store full 16-byte xmm0..xmm7 into [rbp + off] (for SysV reg_save_area) */
static void x_store_xmm16_rbp(int idx, long off) {
  x3(0x0F, 0x11, (unsigned char)(0x85 | (idx << 3))); /* movups [rbp+off], xmmN */
  xu32((unsigned long)off);
}

static void x_emit_call(int is_ind, long gid, long sig_id) {
  S2CallSig *cs = &G_CALL_SIGS[sig_id];
  int nargs = cs->nargs;
  int i;
  int is_win = (G_TARGET == TGT_WIN_X64);

  /* Save stack pointer holding evaluated args in rbx (preserved across call!) */
  x3(0x48, 0x89, 0xE3); /* mov rbx, rsp */

  if (!is_win) {
    /* System V AMD64 ABI */
    int gp_idx[64], fp_idx[64], stk_idx[64];
    int ngp = 0, nfp = 0, nstk = 0;
    long stk_bytes;
    for (i = 0; i < nargs; i++) {
      unsigned char ak = G_ARG_KINDS[cs->arg_off + i];
      if (ak == ARG_GP) {
        if (ngp < 6) gp_idx[ngp++] = i;
        else stk_idx[nstk++] = i;
      } else {
        if (nfp < 8) fp_idx[nfp++] = i;
        else stk_idx[nstk++] = i;
      }
    }
    stk_bytes = (long)nstk * 8L;
    if (stk_bytes % 16L != 0L) stk_bytes += 8L;
    x4(0x48, 0x83, 0xE4, 0xF0); /* and rsp, -16 */
    if (stk_bytes > 0) {
      x3(0x48, 0x81, 0xEC); xu32((unsigned long)stk_bytes); /* sub rsp, stk_bytes */
      for (i = 0; i < nstk; i++) {
        long src_disp = (long)(nargs - 1 - stk_idx[i]) * 8L;
        long dst_disp = (long)i * 8L;
        x3(0x48, 0x8B, 0x83); xu32((unsigned long)src_disp); /* mov rax, [rbx+src] */
        x4(0x48, 0x89, 0x84, 0x24); xu32((unsigned long)dst_disp); /* mov [rsp+dst], rax */
      }
    }
    for (i = 0; i < ngp; i++) {
      x_load_sysv_gp(i, (long)(nargs - 1 - gp_idx[i]) * 8L);
    }
    for (i = 0; i < nfp; i++) {
      unsigned char ak = G_ARG_KINDS[cs->arg_off + fp_idx[i]];
      x_load_xmm(i, ak == ARG_DBL, (long)(nargs - 1 - fp_idx[i]) * 8L);
    }
    /* AL = number of XMM args (required for SysV variadic functions!) */
    x1(0xB8); xu32((unsigned long)nfp);
  } else {
    /* Microsoft x64 ABI: 4 register slots + 32-byte shadow space */
    int total_slots = (nargs > 4) ? nargs : 4;
    long stk_bytes = (long)total_slots * 8L;
    if (stk_bytes % 16L != 0L) stk_bytes += 8L;
    x4(0x48, 0x83, 0xE4, 0xF0); /* and rsp, -16 */
    x3(0x48, 0x81, 0xEC); xu32((unsigned long)stk_bytes); /* sub rsp, stk_bytes */
    for (i = 4; i < nargs; i++) {
      long src_disp = (long)(nargs - 1 - i) * 8L;
      long dst_disp = (long)i * 8L;
      x3(0x48, 0x8B, 0x83); xu32((unsigned long)src_disp);
      x4(0x48, 0x89, 0x84, 0x24); xu32((unsigned long)dst_disp);
    }
    for (i = 0; i < nargs && i < 4; i++) {
      unsigned char ak = G_ARG_KINDS[cs->arg_off + i];
      long src_disp = (long)(nargs - 1 - i) * 8L;
      if (ak == ARG_GP) {
        x_load_win_gp(i, src_disp);
      } else {
        x_load_xmm(i, ak == ARG_DBL, src_disp);
        /* Win64 variadic rule: float/double args in slots 0..3 MUST also be passed in GPR! */
        if (cs->is_vararg) x_load_win_gp(i, src_disp);
      }
    }
  }

  if (is_ind) {
    long fn_disp = (long)nargs * 8L;
    x3(0x4C, 0x8B, 0x9B); xu32((unsigned long)fn_disp); /* mov r11, [rbx + nargs*8] */
    x3(0x41, 0xFF, 0xD3); /* call r11 */
  } else {
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, gid, 0);
    xu32(0UL);
  }

  /* Restore rsp past all pushed args (+ fn ptr if indirect) */
  {
    long pop_bytes = (long)(nargs + (is_ind ? 1 : 0)) * 8L;
    x3(0x48, 0x8D, 0xA3); xu32((unsigned long)pop_bytes); /* lea rsp, [rbx + pop_bytes] */
  }

  /* Move the return value into V0. Both ABIs leave the upper bits of a small integer
   * undefined, so a libc `int` (`strcmp`, `fgetc`) needs a sign extension here. */
  if (cs->ret_kind == TY_FLOAT) {
    x4(0x66, 0x0F, 0x7E, 0xC0); /* movd eax, xmm0 */
  } else if (cs->ret_kind == TY_DOUBLE) {
    x1(0x66); x4(0x48, 0x0F, 0x7E, 0xC0); /* movq rax, xmm0 */
  } else if (cs->ret_kind != TY_VOID) {
    x_cast(TY_LONG, cs->ret_kind == TY_BOOL ? TY_UCHAR : cs->ret_kind);
  }
}

typedef struct X64LblFix {
  long off;
  int  lbl;
} X64LblFix;

static void x_emit_func(S2Func *fn) {
  int is_win = (G_TARGET == TGT_WIN_X64);
  long va_sz = (fn->is_vararg && !is_win) ? 176L : 0L;
  long va_off = fn->frame_sz + va_sz;      /* [rbp - va_off] = start of reg_save_area */
  long rbx_off = va_off + 8L;              /* [rbp - rbx_off] = saved rbx */
  long total_frame = rbx_off;
  long *lbl_offs = NULL;
  X64LblFix *lfix = NULL;
  long nlfix = 0, clfix = 0;
  int i;
  long opi;

  if (total_frame % 16L != 0L) total_frame += (16L - (total_frame % 16L));
  fn->text_off = G_TEXT.len;
  G_GLOBS[fn->gid].off = fn->text_off;

  if (fn->nlabels > 0) {
    lbl_offs = (long *)s2_alloc((long)fn->nlabels * (long)sizeof(long));
  }

  /* Prologue */
  x1(0x55);                     /* push rbp */
  x3(0x48, 0x89, 0xE5);         /* mov rbp, rsp */
  if (is_win && total_frame >= 4096L) {
    /* Win64 stack probe: touch every 4 KiB guard page before allocating large frames */
    long lp_top, j_done;
    x_imm64_rax((s2_u64)total_frame);
    lp_top = G_TEXT.len;
    x3(0x48, 0x3D, 0x00); x3(0x10, 0x00, 0x00);             /* cmp rax, 4096 */
    x2(0x0F, 0x82); j_done = G_TEXT.len; xu32(0UL);         /* jb done */
    x3(0x48, 0x81, 0xEC); xu32(4096UL);                     /* sub rsp, 4096 */
    x3(0x85, 0x04, 0x24);                                   /* test [rsp], eax */
    x3(0x48, 0x2D, 0x00); x3(0x10, 0x00, 0x00);             /* sub rax, 4096 */
    x1(0xE9); xu32((unsigned long)(lp_top - (G_TEXT.len + 4L))); /* jmp lp_top */
    patch_u32(&G_TEXT, j_done, (unsigned long)(G_TEXT.len - (j_done + 4L)));
    x3(0x48, 0x29, 0xC4);                                   /* sub rsp, rax */
    x3(0x85, 0x04, 0x24);                                   /* test [rsp], eax */
  } else {
    x3(0x48, 0x81, 0xEC); xu32((unsigned long)total_frame); /* sub rsp, total_frame */
  }
  x3(0x48, 0x89, 0x9D); xu32((unsigned long)(-rbx_off));  /* mov [rbp - rbx_off], rbx */

  /* Spill incoming arguments into their local parameter slots */
  if (!is_win) {
    int ngp = 0, nfp = 0, nov = 0;
    if (fn->is_vararg) {
      int r;
      for (r = 0; r < 6; r++) x_store_sysv_gp_rbp(r, -va_off + r * 8L);
      for (r = 0; r < 8; r++) x_store_xmm16_rbp(r, -va_off + 48L + r * 16L);
    }
    for (i = 0; i < fn->nparams; i++) {
      int pk = fn->param_kinds[i];
      long slot = fn->param_offs[i];
      if (x_is_flt(pk)) {
        if (nfp < 8) { x_store_xmm_rbp(nfp++, pk == TY_DOUBLE, slot); }
        else {
          x3(0x48, 0x8B, 0x85); xu32((unsigned long)(16L + nov * 8L));
          x3(0x48, 0x89, 0x85); xu32((unsigned long)slot);
          nov++;
        }
      } else {
        if (ngp < 6) { x_store_sysv_gp_rbp(ngp++, slot); }
        else {
          x3(0x48, 0x8B, 0x85); xu32((unsigned long)(16L + nov * 8L));
          x3(0x48, 0x89, 0x85); xu32((unsigned long)slot);
          nov++;
        }
      }
    }
  } else {
    /* Win64 MS-ABI */
    if (fn->is_vararg) {
      int r;
      for (r = 0; r < 4; r++) x_store_win_gp_rbp(r, 16L + r * 8L);
    }
    for (i = 0; i < fn->nparams; i++) {
      int pk = fn->param_kinds[i];
      long slot = fn->param_offs[i];
      if (i < 4) {
        if (x_is_flt(pk)) x_store_xmm_rbp(i, pk == TY_DOUBLE, slot);
        else x_store_win_gp_rbp(i, slot);
      } else {
        x3(0x48, 0x8B, 0x85); xu32((unsigned long)(16L + i * 8L));
        x3(0x48, 0x89, 0x85); xu32((unsigned long)slot);
      }
    }
  }

  /* Translate every IR opcode */
  for (opi = 0; opi < fn->nops; opi++) {
    S2Op *o = &fn->ops[opi];
    switch (o->op) {
    case IR_NOP: break;
    case IR_LABEL:
      lbl_offs[(long)o->a] = G_TEXT.len;
      break;
    case IR_IMM:
      x_imm64_rax((s2_u64)o->a);
      break;
    case IR_LEA_LOCAL:
      x_lea_rbp((long)o->a);
      break;
    case IR_SAVE_LOCAL:
      x3(0x48, 0x89, 0xC2); /* mov rdx, rax */
      x_lea_rbp((long)o->a);
      x3(0x48, 0x89, 0x10); /* mov [rax], rdx */
      x3(0x48, 0x89, 0xD0); /* mov rax, rdx */
      break;
    case IR_LEA_RO:
      x3(0x48, 0x8D, 0x05);
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_RODATA, 0, o->a);
      xu32(0UL);
      break;
    case IR_LEA_FUNC:
      x3(0x48, 0x8D, 0x05);
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GLOB, (long)o->a, 0);
      xu32(0UL);
      break;
    case IR_LEA_GLOBAL: {
      S2Global *g = &G_GLOBS[(long)o->a];
      if (!g->is_defined && g->imp_idx >= 0) {
        /* External data symbol: load address from GOT/IAT slot! */
        x3(0x48, 0x8B, 0x05);
        add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GOT, g->imp_idx, 0);
        xu32(0UL);
        if (o->b != 0) {
          x_imm64_rcx((s2_u64)o->b);
          x3(0x48, 0x01, 0xC8);
        }
      } else {
        x3(0x48, 0x8D, 0x05);
        add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GLOB, (long)o->a, o->b);
        xu32(0UL);
      }
      break;
    }
    case IR_LOAD:
      x_load((int)o->a);
      break;
    case IR_STORE:
      x1(0x59); /* pop rcx (addr) */
      x_store((int)o->a);
      break;
    case IR_MEMCPY:
      x1(0x59); /* pop rcx (dst) */
      if (is_win) { x1(0x57); x1(0x56); } /* preserve Win64 callee-saved rdi, rsi */
      x3(0x48, 0x89, 0xCA); /* mov rdx, rcx */
      x3(0x48, 0x89, 0xCF); /* mov rdi, rcx */
      x3(0x48, 0x89, 0xC6); /* mov rsi, rax */
      x_imm64_rcx((s2_u64)o->a);
      x1(0xFC); x2(0xF3, 0xA4); /* cld; rep movsb */
      if (is_win) { x1(0x5E); x1(0x5F); } /* pop rsi; pop rdi */
      x3(0x48, 0x89, 0xD0); /* mov rax, rdx */
      break;
    case IR_ZERO:
      if (is_win) { x1(0x57); } /* preserve Win64 callee-saved rdi */
      x3(0x48, 0x89, 0xC2); /* mov rdx, rax */
      x3(0x48, 0x89, 0xC7); /* mov rdi, rax */
      x2(0x31, 0xC0);       /* xor eax, eax */
      x_imm64_rcx((s2_u64)o->a);
      x1(0xFC); x2(0xF3, 0xAA); /* cld; rep stosb */
      if (is_win) { x1(0x5F); } /* pop rdi */
      x3(0x48, 0x89, 0xD0); /* mov rax, rdx */
      break;
    case IR_PUSH:
      x1(0x50);
      break;
    case IR_POP_V1:
      x1(0x59);
      break;
    case IR_BINOP:
      /* Stack top = LHS, rax = RHS. Move RHS -> rcx, pop LHS -> rax! */
      x3(0x48, 0x89, 0xC1); /* mov rcx, rax */
      x1(0x58);             /* pop rax (LHS) */
      if (o->a == '+' && o->c != 0) {
        /* Scale LHS (rax) by o->c before adding RHS (rcx) */
        x3(0x48, 0x89, 0xCA); /* mov rdx, rcx */
        x_imm64_rcx((s2_u64)o->c);
        x4(0x48, 0x0F, 0xAF, 0xC1); /* imul rax, rcx */
        x3(0x48, 0x89, 0xD1); /* mov rcx, rdx */
      }
      x_binop((int)o->a, (int)o->b);
      break;
    case IR_UNOP:
      if (o->a == UOP_NEG) {
        if (o->b == TY_FLOAT) {
          x_imm64_rcx((s2_u64)0x80000000UL); x3(0x48, 0x31, 0xC8);
        } else if (o->b == TY_DOUBLE) {
          x_imm64_rcx(S2_U64_C(0x80000000UL, 0UL)); x3(0x48, 0x31, 0xC8);
        } else {
          x3(0x48, 0xF7, 0xD8);
          if (!x_is_64((int)o->b)) x_cast(TY_LONG, (int)o->b);
        }
      } else if (o->a == UOP_BITNOT) {
        x3(0x48, 0xF7, 0xD0);
        if (!x_is_64((int)o->b)) x_cast(TY_LONG, (int)o->b);
      } else if (o->a == UOP_LNOT) {
        if (x_is_flt((int)o->b)) x_cast((int)o->b, TY_BOOL);
        x3(0x48, 0x85, 0xC0);
        x3(0x0F, 0x94, 0xC0);
        x3(0x0F, 0xB6, 0xC0);
      } else if (o->a == UOP_BSWAP32) {
        x2(0x0F, 0xC8); /* bswap eax */
      } else if (o->a == UOP_BSWAP64) {
        x3(0x48, 0x0F, 0xC8); /* bswap rax */
      }
      break;
    case IR_CAST:
      if (o->c == 1) {
        /* Cast top-of-stack slot while preserving rax in rdx */
        x3(0x48, 0x89, 0xC2); /* mov rdx, rax */
        x1(0x58);             /* pop rax */
        x_cast((int)o->a, (int)o->b);
        x1(0x50);             /* push rax */
        x3(0x48, 0x89, 0xD0); /* mov rax, rdx */
      } else {
        x_cast((int)o->a, (int)o->b);
      }
      break;
    case IR_JMP:
      x1(0xE9);
      if (nlfix >= clfix) {
        clfix = clfix ? clfix * 2 : 128;
        lfix = (X64LblFix *)s2_realloc(lfix, clfix * (long)sizeof(X64LblFix));
      }
      lfix[nlfix].off = G_TEXT.len; lfix[nlfix].lbl = (int)o->a; nlfix++;
      xu32(0UL);
      break;
    case IR_JZ:
    case IR_JNZ:
      if (o->b) x_cast((o->b == TY_FLOAT) ? TY_FLOAT : TY_DOUBLE, TY_BOOL);
      x3(0x48, 0x85, 0xC0);
      x2(0x0F, (o->op == IR_JZ) ? 0x84 : 0x85);
      if (nlfix >= clfix) {
        clfix = clfix ? clfix * 2 : 128;
        lfix = (X64LblFix *)s2_realloc(lfix, clfix * (long)sizeof(X64LblFix));
      }
      lfix[nlfix].off = G_TEXT.len; lfix[nlfix].lbl = (int)o->a; nlfix++;
      xu32(0UL);
      break;
    case IR_CALL:
      x_emit_call(0, (long)o->a, (long)o->b);
      break;
    case IR_CALL_IND:
      x_emit_call(1, 0, (long)o->a);
      break;
    case IR_RET:
      if (o->a == TY_FLOAT) {
        x4(0x66, 0x0F, 0x6E, 0xC0); /* movd xmm0, eax */
      } else if (o->a == TY_DOUBLE) {
        x1(0x66); x4(0x48, 0x0F, 0x6E, 0xC0); /* movq xmm0, rax */
      }
      x3(0x48, 0x8B, 0x9D); xu32((unsigned long)(-rbx_off)); /* mov rbx, [rbp - rbx_off] */
      x3(0x48, 0x89, 0xEC); /* mov rsp, rbp */
      x1(0x5D);             /* pop rbp */
      x1(0xC3);             /* ret */
      break;
    case IR_VA_START:
      if (!is_win) {
        /* SysV AMD64: rax = pointer to va_list struct (24 bytes) */
        long gp_o = (long)o->a * 8L;
        long fp_o = 48L + (long)o->b * 16L;
        long ov_slots = 0;
        if (o->a > 6) { ov_slots += ((long)o->a - 6L); gp_o = 48L; }
        if (o->b > 8) { ov_slots += ((long)o->b - 8L); fp_o = 176L; }
        /* [rax + 0] = gp_o (u32), [rax + 4] = fp_o (u32) */
        x2(0xC7, 0x00); xu32((unsigned long)gp_o);
        x3(0xC7, 0x40, 0x04); xu32((unsigned long)fp_o);
        /* [rax + 8] = rbp + 16 + ov_slots*8 (overflow_arg_area) */
        x3(0x48, 0x8D, 0x8D); xu32((unsigned long)(16L + ov_slots * 8L)); /* lea rcx, [rbp+...] */
        x4(0x48, 0x89, 0x48, 0x08); /* mov [rax+8], rcx */
        /* [rax + 16] = rbp - va_off (reg_save_area) */
        x3(0x48, 0x8D, 0x8D); xu32((unsigned long)(-va_off)); /* lea rcx, [rbp - va_off] */
        x4(0x48, 0x89, 0x48, 0x10); /* mov [rax+16], rcx */
      } else {
        /* Win64: rax = &ap (char **); *ap = rbp + 16 + nparams*8 */
        x3(0x48, 0x8D, 0x8D); xu32((unsigned long)(16L + (long)fn->nparams * 8L));
        x3(0x48, 0x89, 0x08); /* mov [rax], rcx */
      }
      break;
    case IR_VA_COPY:
      x1(0x59); /* pop rcx (dst) */
      if (!is_win) {
        /* Copy 24 bytes [rax] -> [rcx] */
        x3(0x48, 0x8B, 0x10);       x3(0x48, 0x89, 0x11);
        x4(0x48, 0x8B, 0x50, 0x08); x4(0x48, 0x89, 0x51, 0x08);
        x4(0x48, 0x8B, 0x50, 0x10); x4(0x48, 0x89, 0x51, 0x10);
      } else {
        /* Copy 8 bytes [rax] -> [rcx] */
        x3(0x48, 0x8B, 0x10); x3(0x48, 0x89, 0x11);
      }
      break;
    case IR_VA_ARG:
      if (!is_win) {
        /* SysV AMD64 va_arg: rax = ap (struct __s2_va_elem *) */
        if (x_is_flt((int)o->a)) {
          long jov, jdn;
          x3(0x8B, 0x50, 0x04);             /* mov edx, [rax+4] (fp_offset) */
          x3(0x81, 0xFA, 0xB0); x3(0,0,0);  /* cmp edx, 176 */
          x2(0x0F, 0x83); jov = G_TEXT.len; xu32(0UL); /* jae overflow */
          x4(0x48, 0x8B, 0x48, 0x10);       /* mov rcx, [rax+16] (reg_save_area) */
          x3(0x48, 0x01, 0xD1);             /* add rcx, rdx */
          x3(0x83, 0xC2, 0x10);             /* add edx, 16 */
          x3(0x89, 0x50, 0x04);             /* mov [rax+4], edx */
          x3(0x48, 0x89, 0xC8);             /* mov rax, rcx */
          x1(0xE9); jdn = G_TEXT.len; xu32(0UL);
          patch_u32(&G_TEXT, jov, (unsigned long)(G_TEXT.len - (jov + 4)));
          x4(0x48, 0x8B, 0x48, 0x08);       /* mov rcx, [rax+8] (overflow_arg_area) */
          x4(0x48, 0x8D, 0x51, 0x08);       /* lea rdx, [rcx+8] */
          x4(0x48, 0x89, 0x50, 0x08);       /* mov [rax+8], rdx */
          x3(0x48, 0x89, 0xC8);             /* mov rax, rcx */
          patch_u32(&G_TEXT, jdn, (unsigned long)(G_TEXT.len - (jdn + 4)));
          x_load((int)o->a);
        } else {
          long jov, jdn;
          x2(0x8B, 0x10);                   /* mov edx, [rax] (gp_offset) */
          x3(0x83, 0xFA, 0x30);             /* cmp edx, 48 */
          x2(0x0F, 0x83); jov = G_TEXT.len; xu32(0UL);
          x4(0x48, 0x8B, 0x48, 0x10);       /* mov rcx, [rax+16] */
          x3(0x48, 0x01, 0xD1);             /* add rcx, rdx */
          x3(0x83, 0xC2, 0x08);             /* add edx, 8 */
          x2(0x89, 0x10);                   /* mov [rax], edx */
          x3(0x48, 0x89, 0xC8);             /* mov rax, rcx */
          x1(0xE9); jdn = G_TEXT.len; xu32(0UL);
          patch_u32(&G_TEXT, jov, (unsigned long)(G_TEXT.len - (jov + 4)));
          x4(0x48, 0x8B, 0x48, 0x08);       /* mov rcx, [rax+8] */
          x4(0x48, 0x8D, 0x51, 0x08);       /* lea rdx, [rcx+8] */
          x4(0x48, 0x89, 0x50, 0x08);       /* mov [rax+8], rdx */
          x3(0x48, 0x89, 0xC8);             /* mov rax, rcx */
          patch_u32(&G_TEXT, jdn, (unsigned long)(G_TEXT.len - (jdn + 4)));
          x_load((int)o->a);
        }
      } else {
        /* Win64: rax = &ap (char **); p = *ap; *ap = p + 8; load *p */
        x3(0x48, 0x8B, 0x08);       /* mov rcx, [rax] */
        x4(0x48, 0x8D, 0x51, 0x08); /* lea rdx, [rcx+8] */
        x3(0x48, 0x89, 0x10);       /* mov [rax], rdx */
        x3(0x48, 0x89, 0xC8);       /* mov rax, rcx */
        x_load((int)o->a);
      }
      break;
    case IR_BF_LOAD: {
      int shl = 64 - (int)(o->a + o->b);
      int shr = 64 - (int)o->b;
      if (shl > 0) { x4(0x48, 0xC1, 0xE0, shl); }
      if (shr > 0) { x4(0x48, 0xC1, o->c ? 0xF8 : 0xE8, shr); }
      break;
    }
    case IR_BF_STORE: {
      s2_u64 mask = (o->b >= 64) ? ~((s2_u64)0) : ((((s2_u64)1) << (int)o->b) - (s2_u64)1);
      s2_u64 smask = mask << (int)o->a;
      int ext = 64 - (int)o->b;
      /* Stack top = addr, rax = val */
      x1(0x59); /* pop rcx (addr) */
      x3(0x48, 0x89, 0xCA); /* mov rdx, rcx (save addr) */
      x1(0x50); /* push val */
      x_imm64_rcx(mask);
      x3(0x48, 0x21, 0xC8); /* and rax, mask */
      if (o->a > 0) { x4(0x48, 0xC1, 0xE0, (int)o->a); } /* shl rax, bit_off */
      x1(0x50); /* push shifted_val */
      x3(0x48, 0x89, 0xD0); /* mov rax, rdx (addr) */
      x_load((int)o->c);    /* rax = old storage */
      x_imm64_rcx(~smask);
      x3(0x48, 0x21, 0xC8); /* and rax, ~smask */
      x1(0x59); /* pop rcx (shifted_val) */
      x3(0x48, 0x09, 0xC8); /* or rax, rcx */
      x3(0x48, 0x89, 0xD1); /* mov rcx, rdx (addr) */
      /* The unit of a `_Bool` field also holds its neighbours, so store a plain byte */
      x_store(o->c == TY_BOOL ? TY_UCHAR : (int)o->c);
      /* V0 = the value that the field now holds, for `a = s.b = 2` and `++s.b` */
      x1(0x58); /* pop rax (val) */
      if (ext > 0) {
        x4(0x48, 0xC1, 0xE0, ext); /* shl rax, ext */
        x4(0x48, 0xC1, x_is_u((int)o->c) ? 0xE8 : 0xF8, ext); /* shr / sar rax, ext */
      }
      break;
    }
    default: break;
    }
  }

  /* Patch all intra-function jumps */
  for (opi = 0; opi < nlfix; opi++) {
    long target = lbl_offs[lfix[opi].lbl];
    patch_u32(&G_TEXT, lfix[opi].off, (unsigned long)(target - (lfix[opi].off + 4L)));
  }
}

/* Static Linux x86_64 runtime stubs (_s1_syscall, _s1_setjmp, _s1_longjmp) using SysV AMD64 ABI */
static void x_emit_static_linux_stubs(void) {
  long gid;
  gid = find_global("_s1_syscall");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    G_GLOBS[gid].is_func = 1; G_GLOBS[gid].is_defined = 2; G_GLOBS[gid].off = G_TEXT.len;
    /* SysV: rdi=n, rsi=a1, rdx=a2, rcx=a3, r8=a4, r9=a5, [rsp+8]=a6
       Linux syscall: rax=n, rdi=a1, rsi=a2, rdx=a3, r10=a4, r8=a5, r9=a6 */
    x3(0x48, 0x89, 0xF8);             /* mov rax, rdi */
    x3(0x48, 0x89, 0xF7);             /* mov rdi, rsi */
    x3(0x48, 0x89, 0xD6);             /* mov rsi, rdx */
    x3(0x48, 0x89, 0xCA);             /* mov rdx, rcx */
    x3(0x4D, 0x89, 0xC2);             /* mov r10, r8  */
    x3(0x4D, 0x89, 0xC8);             /* mov r8,  r9  */
    x1(0x4C); x4(0x8B, 0x4C, 0x24, 0x08); /* mov r9, [rsp+8] */
    x2(0x0F, 0x05);                   /* syscall */
    x1(0xC3);                         /* ret */
  }
  gid = find_global("_s1_setjmp");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    G_GLOBS[gid].is_func = 1; G_GLOBS[gid].is_defined = 2; G_GLOBS[gid].off = G_TEXT.len;
    /* rdi = env */
    x3(0x48, 0x89, 0x2F);                 /* mov [rdi+0], rbp */
    x1(0x48); x4(0x8D, 0x44, 0x24, 0x08); /* lea rax, [rsp+8] */
    x4(0x48, 0x89, 0x47, 0x08);           /* mov [rdi+8], rax */
    x4(0x48, 0x8B, 0x04, 0x24);           /* mov rax, [rsp] */
    x4(0x48, 0x89, 0x47, 0x10);           /* mov [rdi+16], rax */
    x4(0x48, 0x89, 0x5F, 0x18);           /* mov [rdi+24], rbx */
    x4(0x4C, 0x89, 0x67, 0x20);           /* mov [rdi+32], r12 */
    x4(0x4C, 0x89, 0x6F, 0x28);           /* mov [rdi+40], r13 */
    x4(0x4C, 0x89, 0x77, 0x30);           /* mov [rdi+48], r14 */
    x4(0x4C, 0x89, 0x7F, 0x38);           /* mov [rdi+56], r15 */
    x2(0x31, 0xC0); x1(0xC3);
  }
  gid = find_global("_s1_longjmp");
  if (gid >= 0 && !G_GLOBS[gid].is_defined) {
    G_GLOBS[gid].is_func = 1; G_GLOBS[gid].is_defined = 2; G_GLOBS[gid].off = G_TEXT.len;
    /* rdi = env, esi = val */
    x3(0x48, 0x63, 0xC6);                 /* movsxd rax, esi */
    x2(0x85, 0xC0); x2(0x75, 0x02); x2(0xFF, 0xC0);
    x3(0x48, 0x8B, 0x2F);                 /* mov rbp, [rdi+0] */
    x4(0x48, 0x8B, 0x67, 0x08);           /* mov rsp, [rdi+8] */
    x4(0x48, 0x8B, 0x4F, 0x10);           /* mov rcx, [rdi+16] */
    x4(0x48, 0x8B, 0x5F, 0x18);           /* mov rbx, [rdi+24] */
    x4(0x4C, 0x8B, 0x67, 0x20);           /* mov r12, [rdi+32] */
    x4(0x4C, 0x8B, 0x6F, 0x28);           /* mov r13, [rdi+40] */
    x4(0x4C, 0x8B, 0x77, 0x30);           /* mov r14, [rdi+48] */
    x4(0x4C, 0x8B, 0x7F, 0x38);           /* mov r15, [rdi+56] */
    x2(0xFF, 0xE1);                       /* jmp rcx */
  }
}

void emit_x64_all(void) {
  long main_gid = find_global("main");
  long i;
  if (main_gid < 0 || !G_GLOBS[main_gid].is_defined) {
    s2_die("undefined reference to 'main'");
  }

  /* Register CRT entry imports before collecting imports */
  if (G_TARGET == TGT_LINUX_X64 && G_STATIC) {
    x_emit_static_linux_stubs();
  } else if (G_TARGET == TGT_LINUX_X64 && !G_STATIC) {
    s2_ensure_extern_func("__libc_start_main");
  } else if (G_TARGET == TGT_WIN_X64) {
    s2_ensure_extern_func("__getmainargs");
    s2_ensure_extern_func("exit");
    s2_ensure_extern_func("ExitProcess");
  }

  collect_imports();

  /* Emit entry point _start */
  buf_align(&G_TEXT, 16);
  G_ENTRY_OFF = G_TEXT.len;

  if (G_TARGET == TGT_LINUX_X64 && G_STATIC) {
    long env_gid = find_global("environ");
    x3(0x48, 0x31, 0xED);             /* xor rbp, rbp */
    x4(0x48, 0x8B, 0x3C, 0x24);       /* mov rdi, [rsp] ; argc */
    x1(0x48); x4(0x8D, 0x74, 0x24, 0x08); /* lea rsi, [rsp+8] ; argv */
    x1(0x48); x4(0x8D, 0x54, 0xFE, 0x08); /* lea rdx, [rsi+rdi*8+8] ; envp */
    if (env_gid >= 0 && G_GLOBS[env_gid].is_defined) {
      x3(0x48, 0x8D, 0x05);
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GLOB, env_gid, 0);
      xu32(0UL);
      x3(0x48, 0x89, 0x10); /* mov [rax], rdx */
    }
    x4(0x48, 0x83, 0xE4, 0xF0);       /* and rsp, -16 */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, main_gid, 0);
    xu32(0UL);
    x2(0x89, 0xC7);                   /* mov edi, eax */
    x1(0xB8); xu32(231UL);            /* exit_group */
    x2(0x0F, 0x05);
    x1(0xB8); xu32(60UL);             /* exit */
    x2(0x0F, 0x05);
  } else if (G_TARGET == TGT_LINUX_X64) {
    /* Dynamic ELF64: call __libc_start_main(main, argc, argv, 0, 0, 0, sp) */
    long lsm_gid = find_global("__libc_start_main");
    x3(0x48, 0x31, 0xED);             /* xor rbp, rbp */
    x3(0x48, 0x8D, 0x3D);             /* lea rdi, [rip + main] */
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GLOB, main_gid, 0);
    xu32(0UL);
    x4(0x48, 0x8B, 0x34, 0x24);       /* mov rsi, [rsp] */
    x1(0x48); x4(0x8D, 0x54, 0x24, 0x08); /* lea rdx, [rsp+8] */
    x3(0x48, 0x31, 0xC9);             /* xor rcx, rcx */
    x3(0x4D, 0x31, 0xC0);             /* xor r8, r8 */
    x3(0x4D, 0x31, 0xC9);             /* xor r9, r9 */
    x3(0x49, 0x89, 0xE2);             /* mov r10, rsp */
    x4(0x48, 0x83, 0xE4, 0xF0);       /* and rsp, -16 */
    x1(0x50);                         /* push rax (align) */
    x2(0x41, 0x52);                   /* push r10 (stack_end) */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, lsm_gid, 0);
    xu32(0UL);
    x1(0xF4);                         /* hlt */
  } else if (G_TARGET == TGT_WIN_X64) {
    /* Windows x64 PE32+ entry: call __getmainargs(&argc,&argv,&envp,0,&si) -> main -> exit -> ExitProcess */
    long gma_gid = find_global("__getmainargs");
    long ex_gid = find_global("exit");
    long ep_gid = find_global("ExitProcess");
    /* sub rsp, 96 (aligned: entry RSP is 8 mod 16 -> sub 88 -> 0 mod 16! Use push rbp; mov rbp, rsp; sub rsp, 96) */
    x1(0x55); x3(0x48, 0x89, 0xE5);
    x4(0x48, 0x83, 0xE4, 0xF0);       /* and rsp, -16 */
    x4(0x48, 0x83, 0xEC, 0x60);       /* sub rsp, 96: [rsp+0..31]=shadow, [rsp+32]=arg5, [rsp+48]=argc, [rsp+56]=argv, [rsp+64]=envp, [rsp+72]=si */
    x1(0x48); x4(0xC7, 0x44, 0x24, 0x30); xu32(0UL); /* argc=0 */
    x1(0x48); x4(0xC7, 0x44, 0x24, 0x38); xu32(0UL); /* argv=0 */
    x1(0x48); x4(0xC7, 0x44, 0x24, 0x40); xu32(0UL); /* envp=0 */
    x1(0x48); x4(0xC7, 0x44, 0x24, 0x48); xu32(0UL); /* si=0 */
    x1(0x48); x4(0x8D, 0x4C, 0x24, 0x30); /* lea rcx, [rsp+48] (&argc) */
    x1(0x48); x4(0x8D, 0x54, 0x24, 0x38); /* lea rdx, [rsp+56] (&argv) */
    x1(0x4C); x4(0x8D, 0x44, 0x24, 0x40); /* lea r8,  [rsp+64] (&envp) */
    x3(0x4D, 0x31, 0xC9);                 /* xor r9, r9 (dowildcard=0) */
    x1(0x48); x4(0x8D, 0x44, 0x24, 0x48); /* lea rax, [rsp+72] (&si) */
    x1(0x48); x4(0x89, 0x44, 0x24, 0x20); /* mov [rsp+32], rax */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, gma_gid, 0);
    xu32(0UL);
    /* Call main(argc, argv, envp) */
    x4(0x8B, 0x4C, 0x24, 0x30);           /* mov ecx, [rsp+48] */
    x1(0x48); x4(0x8B, 0x54, 0x24, 0x38); /* mov rdx, [rsp+56] */
    x1(0x4C); x4(0x8B, 0x44, 0x24, 0x40); /* mov r8,  [rsp+64] */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, main_gid, 0);
    xu32(0UL);
    /* Call msvcrt exit(ret), then ExitProcess(ret) */
    x2(0x89, 0xC3);                       /* mov ebx, eax */
    x2(0x89, 0xD9);                       /* mov ecx, ebx */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, ex_gid, 0);
    xu32(0UL);
    x2(0x89, 0xD9);                       /* mov ecx, ebx */
    x1(0xE8);
    add_reloc(RSEC_TEXT, G_TEXT.len, RK_REL32, RT_GLOB, ep_gid, 0);
    xu32(0UL);
    x1(0xF4);
  }

  /* Emit 6-byte jump thunks for every imported external function */
  for (i = 0; i < G_NIMPS; i++) {
    if (G_IMPS[i].is_func) {
      G_IMPS[i].thunk_off = G_TEXT.len;
      x2(0xFF, 0x25); /* jmp qword ptr [rip + disp32] */
      add_reloc(RSEC_TEXT, G_TEXT.len, RK_RIP32, RT_GOT, i, 0);
      xu32(0UL);
    }
  }

  /* Emit all reachable defined functions */
  for (i = 0; i < G_NFUNCS; i++) {
    if (!G_FUNCS[i].reachable) continue;
    buf_align(&G_TEXT, 16);
    x_emit_func(&G_FUNCS[i]);
  }
}
