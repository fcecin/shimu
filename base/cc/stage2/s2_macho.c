/* ============================================================================
 * base/cc/stage2/s2_macho.c — Direct Apple Silicon ARM64 PIE Mach-O 64 Emitter
 *
 * Emits a self-contained, Apple Silicon `amfid`-valid PIE Mach-O 64 executable:
 *   - 16 KiB segment alignment (0x4000)
 *   - Segments:
 *       0: __PAGEZERO (0 .. 4 GiB)
 *       1: __TEXT     (__text, __cstring) — R+X
 *       2: __DATA     (__got, __data, __bss) — R+W
 *       3: __LINKEDIT (LC_DYLD_INFO_ONLY rebase + bind opcodes +
 *                      LC_CODE_SIGNATURE ad-hoc SHA-256 SuperBlob) — R
 *   - Zero Xcode / clang / ld64 / codesign dependencies!
 * ============================================================================ */

#include "s2.h"

/* ---- Standalone FIPS 180-4 SHA-256 (Strict Portable C89) ----------------- */

static const unsigned int MO_SHA256_K[64] = {
  0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
  0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
  0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
  0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
  0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
  0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
  0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
  0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
  0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
  0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
  0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
  0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
  0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
  0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
  0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
  0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

static unsigned int mo_rotr32(unsigned int x, unsigned int n) {
  x &= 0xFFFFFFFFU;
  return ((x >> n) | (x << (32U - n))) & 0xFFFFFFFFU;
}

static void mo_sha256(const unsigned char *data, unsigned long len, unsigned char out[32]) {
  unsigned int h[8];
  unsigned long rem = len % 64UL;
  unsigned long pad_len = (rem < 56UL) ? (56UL - rem) : (120UL - rem);
  unsigned long total = len + pad_len + 8UL;
  unsigned char *buf = (unsigned char *)s2_alloc((long)total);
  s2_u64 bits = (s2_u64)len * (s2_u64)8;
  unsigned long off;
  int i;

  h[0] = 0x6a09e667U; h[1] = 0xbb67ae85U; h[2] = 0x3c6ef372U; h[3] = 0xa54ff53aU;
  h[4] = 0x510e527fU; h[5] = 0x9b05688cU; h[6] = 0x1f83d9abU; h[7] = 0x5be0cd19U;

  if (len > 0UL) memcpy(buf, data, (size_t)len);
  buf[len] = 0x80U;
  for (i = 0; i < 8; i++) {
    buf[total - 8UL + (unsigned long)i] = (unsigned char)((bits >> (56 - 8 * i)) & (s2_u64)0xFFUL);
  }

  for (off = 0UL; off < total; off += 64UL) {
    unsigned int w[64];
    unsigned int a, b, c, d, e, f, g, hh;
    int t;
    for (t = 0; t < 16; t++) {
      const unsigned char *p = buf + off + (unsigned long)t * 4UL;
      w[t] = (((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) |
              ((unsigned int)p[2] << 8)  | (unsigned int)p[3]) & 0xFFFFFFFFU;
    }
    for (t = 16; t < 64; t++) {
      unsigned int s0 = mo_rotr32(w[t - 15], 7U) ^ mo_rotr32(w[t - 15], 18U) ^ (w[t - 15] >> 3);
      unsigned int s1 = mo_rotr32(w[t - 2], 17U) ^ mo_rotr32(w[t - 2], 19U) ^ (w[t - 2] >> 10);
      w[t] = (w[t - 16] + s0 + w[t - 7] + s1) & 0xFFFFFFFFU;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3];
    e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (t = 0; t < 64; t++) {
      unsigned int S1 = mo_rotr32(e, 6U) ^ mo_rotr32(e, 11U) ^ mo_rotr32(e, 25U);
      unsigned int ch = (e & f) ^ ((~e) & g);
      unsigned int t1 = (hh + S1 + ch + MO_SHA256_K[t] + w[t]) & 0xFFFFFFFFU;
      unsigned int S0 = mo_rotr32(a, 2U) ^ mo_rotr32(a, 13U) ^ mo_rotr32(a, 22U);
      unsigned int maj = (a & b) ^ (a & c) ^ (b & c);
      unsigned int t2 = (S0 + maj) & 0xFFFFFFFFU;
      hh = g; g = f; f = e; e = (d + t1) & 0xFFFFFFFFU;
      d = c; c = b; b = a; a = (t1 + t2) & 0xFFFFFFFFU;
    }
    h[0] = (h[0] + a) & 0xFFFFFFFFU; h[1] = (h[1] + b) & 0xFFFFFFFFU;
    h[2] = (h[2] + c) & 0xFFFFFFFFU; h[3] = (h[3] + d) & 0xFFFFFFFFU;
    h[4] = (h[4] + e) & 0xFFFFFFFFU; h[5] = (h[5] + f) & 0xFFFFFFFFU;
    h[6] = (h[6] + g) & 0xFFFFFFFFU; h[7] = (h[7] + hh) & 0xFFFFFFFFU;
  }
  s2_free(buf);

  for (i = 0; i < 8; i++) {
    out[i * 4 + 0] = (unsigned char)((h[i] >> 24) & 0xFFU);
    out[i * 4 + 1] = (unsigned char)((h[i] >> 16) & 0xFFU);
    out[i * 4 + 2] = (unsigned char)((h[i] >> 8) & 0xFFU);
    out[i * 4 + 3] = (unsigned char)(h[i] & 0xFFU);
  }
}

/* ---- Mach-O Encoding Helpers --------------------------------------------- */

static s2_u64 mo_align(s2_u64 x, s2_u64 a) {
  return (x + a - (s2_u64)1) & ~(a - (s2_u64)1);
}

static void mo_name16(S2Buf *b, const char *s) {
  unsigned char tmp[16];
  size_t n = strlen(s);
  if (n > 16) n = 16;
  memset(tmp, 0, 16);
  memcpy(tmp, s, n);
  buf_n(b, tmp, 16);
}

static void mo_uleb128(S2Buf *b, s2_u64 v) {
  for (;;) {
    unsigned char byte = (unsigned char)(v & (s2_u64)0x7FUL);
    v >>= 7;
    if (v != 0) {
      buf_b(b, (int)(byte | 0x80U));
    } else {
      buf_b(b, (int)byte);
      break;
    }
  }
}

static void mo_sleb128(S2Buf *b, s2_i64 v) {
  for (;;) {
    unsigned char byte = (unsigned char)((s2_u64)v & (s2_u64)0x7FUL);
    int sign_bit = (byte & 0x40U) != 0;
    if (v < 0) v = -((-v - 1) / 128) - 1;
    else v = v / 128;
    if ((v == 0 && !sign_bit) || (v == -1 && sign_bit)) {
      buf_b(b, (int)byte);
      break;
    }
    buf_b(b, (int)(byte | 0x80U));
  }
}

static void mo_put_sect64(S2Buf *b, const char *sectname, const char *segname,
                          s2_u64 addr, s2_u64 size,
                          s2_u64 fileoff, unsigned long align_pow,
                          unsigned long flags) {
  mo_name16(b, sectname);
  mo_name16(b, segname);
  buf_u64(b, addr);
  buf_u64(b, size);
  buf_u32(b, (unsigned long)fileoff);
  buf_u32(b, align_pow);
  buf_u32(b, 0UL); /* reloff */
  buf_u32(b, 0UL); /* nreloc */
  buf_u32(b, flags);
  buf_u32(b, 0UL); /* reserved1 */
  buf_u32(b, 0UL); /* reserved2 */
  buf_u32(b, 0UL); /* reserved3 */
}

/* ---- AArch64 Relocation Patching + PIE Rebase / Extern Data Bind --------- */

static void mo_patch_a64_bl26(S2Buf *dst, long off, s2_u64 pc_va, s2_u64 target_va) {
  s2_i64 diff = ((s2_i64)(target_va - pc_va)) / (s2_i64)4;
  unsigned long orig = (unsigned long)dst->d[off + 3] << 24;
  patch_u32(dst, off, (orig & 0xFC000000UL) | ((unsigned long)diff & 0x03FFFFFFUL));
}

static void mo_patch_a64_adrp_add(S2Buf *dst, long off, s2_u64 pc_va,
                                  s2_u64 target_va, unsigned long rd) {
  s2_i64 dp = ((s2_i64)((target_va & ~((s2_u64)0xFFFUL)) - (pc_va & ~((s2_u64)0xFFFUL)))) / (s2_i64)4096;
  unsigned long imm21 = (unsigned long)dp & 0x1FFFFFUL;
  unsigned long adrp = 0x90000000UL | ((imm21 & 3UL) << 29) |
                       (((imm21 >> 2) & 0x7FFFFUL) << 5) | (rd & 31UL);
  unsigned long addi = 0x91000000UL | (((unsigned long)target_va & 0xFFFUL) << 10) |
                       ((rd & 31UL) << 5) | (rd & 31UL);
  patch_u32(dst, off, adrp);
  patch_u32(dst, off + 4, addi);
}

static void mo_patch_a64_got_ldr(S2Buf *dst, long off, s2_u64 pc_va,
                                 s2_u64 got_va, unsigned long rd) {
  s2_i64 dp = ((s2_i64)((got_va & ~((s2_u64)0xFFFUL)) - (pc_va & ~((s2_u64)0xFFFUL)))) / (s2_i64)4096;
  unsigned long imm21 = (unsigned long)dp & 0x1FFFFFUL;
  unsigned long adrp = 0x90000000UL | ((imm21 & 3UL) << 29) |
                       (((imm21 >> 2) & 0x7FFFFUL) << 5) | (rd & 31UL);
  unsigned long imm12 = ((unsigned long)got_va & 0xFFFUL) >> 3;
  unsigned long ldr = 0xF9400000UL | (imm12 << 10) | ((rd & 31UL) << 5) | (rd & 31UL);
  patch_u32(dst, off, adrp);
  patch_u32(dst, off + 4, ldr);
}

typedef struct MoDataBind {
  s2_u64      seg_off;
  const char *name;
  s2_i64      addend;
} MoDataBind;

static void mo_apply_relocs(s2_u64 text_va, s2_u64 ro_va,
                            s2_u64 data_va, s2_u64 bss_va,
                            s2_u64 got_va, s2_u64 data_off_in_seg,
                            S2Buf *rebase_out, MoDataBind **dbinds_out, long *ndbinds_out) {
  long i;
  int rebase_started = 0;
  MoDataBind *dbinds = NULL;
  long ndbinds = 0, cdbinds = 0;

  for (i = 0; i < G_NRELS; i++) {
    S2Reloc *r = &G_RELS[i];
    s2_u64 target = 0;
    S2Buf *dst;
    s2_u64 loc_va;

    /* Special case: static pointer in .data referencing an undefined extern data symbol */
    if (r->sec == RSEC_DATA && r->kind == RK_ABS64 && r->tsec == RT_GLOB) {
      S2Global *g = &G_GLOBS[r->sym_id];
      if (!g->is_defined && !g->is_func) {
        if (g->imp_idx < 0) s2_die2("undefined symbol: ", g->name);
        patch_u64(&G_DATA, r->off, (s2_u64)0);
        if (ndbinds >= cdbinds) {
          cdbinds = cdbinds ? cdbinds * 2L : 16L;
          dbinds = (MoDataBind *)s2_realloc(dbinds, cdbinds * (long)sizeof(MoDataBind));
        }
        dbinds[ndbinds].seg_off = data_off_in_seg + (s2_u64)r->off;
        dbinds[ndbinds].name = g->name;
        dbinds[ndbinds].addend = r->addend;
        ndbinds++;
        continue;
      }
    }

    if (r->tsec == RT_DATA)        target = data_va + (s2_u64)r->addend;
    else if (r->tsec == RT_RODATA) target = ro_va   + (s2_u64)r->addend;
    else if (r->tsec == RT_BSS)    target = bss_va  + (s2_u64)r->addend;
    else if (r->tsec == RT_TEXT)   target = text_va + (s2_u64)r->addend;
    else if (r->tsec == RT_GOT)    target = got_va  + (s2_u64)r->sym_id * (s2_u64)8;
    else if (r->tsec == RT_GLOB) {
      S2Global *g = &G_GLOBS[r->sym_id];
      if (!g->is_defined) {
        if (g->imp_idx < 0) s2_die2("undefined symbol: ", g->name);
        if (g->is_func) target = text_va + (s2_u64)G_IMPS[g->imp_idx].thunk_off;
        else target = got_va + (s2_u64)g->imp_idx * (s2_u64)8;
      } else if (g->is_func) {
        target = text_va + (s2_u64)g->off;
      } else if (g->is_bss) {
        target = bss_va + (s2_u64)g->off;
      } else {
        target = data_va + (s2_u64)g->off;
      }
      target += (s2_u64)r->addend;
    }

    dst = (r->sec == RSEC_TEXT) ? &G_TEXT : &G_DATA;
    loc_va = ((r->sec == RSEC_TEXT) ? text_va : data_va) + (s2_u64)r->off;

    if (r->kind == RK_ABS64) {
      patch_u64(dst, r->off, target);
      if (r->sec == RSEC_DATA) {
        /* Emit PIE rebase opcode for this static pointer in __DATA (seg=2) */
        if (!rebase_started) {
          buf_b(rebase_out, 0x11); /* REBASE_OPCODE_SET_TYPE_IMM(POINTER=1) */
          rebase_started = 1;
        }
        buf_b(rebase_out, 0x22);   /* REBASE_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB(seg=2=__DATA) */
        mo_uleb128(rebase_out, data_off_in_seg + (s2_u64)r->off);
        buf_b(rebase_out, 0x51);   /* REBASE_OPCODE_DO_REBASE_IMM_TIMES(1) */
      }
    } else if (r->kind == RK_A64_BL26) {
      mo_patch_a64_bl26(dst, r->off, loc_va, target);
    } else if (r->kind == RK_A64_ADRP) {
      unsigned long rd = (unsigned long)(dst->d[r->off] & 31U);
      mo_patch_a64_adrp_add(dst, r->off, loc_va, target, rd);
    } else if (r->kind == RK_A64_GOT) {
      unsigned long rd = (unsigned long)r->addend;
      mo_patch_a64_got_ldr(dst, r->off, loc_va, target, rd);
    }
  }

  if (rebase_started) {
    buf_b(rebase_out, 0x00); /* REBASE_OPCODE_DONE */
    buf_align(rebase_out, 8);
  }

  *dbinds_out = dbinds;
  *ndbinds_out = ndbinds;
}

/* ---- Top-Level Mach-O 64 Writer ------------------------------------------ */

void write_macho64(const char *out_path) {
  s2_u64 page16 = 0x4000UL;
  s2_u64 base_va = S2_U64_C(1UL, 0UL);
  /* 12 load commands:
       LC_SEGMENT_64 __PAGEZERO (72) + __TEXT (232) + __DATA (312) + __LINKEDIT (72)
       + LC_DYLD_INFO_ONLY (48) + LC_SYMTAB (24) + LC_DYSYMTAB (80)
       + LC_LOAD_DYLINKER (32) + LC_BUILD_VERSION (24) + LC_MAIN (24)
       + LC_LOAD_DYLIB (56) + LC_CODE_SIGNATURE (16) = 992 bytes.
     32 (mach_header_64) + 992 = 1024 = 0x400 bytes! */
  unsigned long sizeofcmds = 72UL + 232UL + 312UL + 72UL + 48UL + 24UL + 80UL +
                             32UL + 24UL + 24UL + 56UL + 16UL;
  s2_u64 text_off = 0x400UL;
  s2_u64 text_va = base_va + text_off;
  s2_u64 ro_off = mo_align(text_off + (s2_u64)G_TEXT.len, (s2_u64)16);
  s2_u64 ro_va = base_va + ro_off;
  s2_u64 text_seg_sz = mo_align(ro_off + (s2_u64)G_RODATA.len, page16);

  s2_u64 data_seg_fileoff = text_seg_sz;
  s2_u64 data_seg_va = base_va + text_seg_sz;
  s2_u64 got_sz = (s2_u64)G_NIMPS * (s2_u64)8;
  s2_u64 got_va = data_seg_va;
  s2_u64 data_off_in_seg = mo_align(got_sz, (s2_u64)16);
  s2_u64 data_fileoff = data_seg_fileoff + data_off_in_seg;
  s2_u64 data_va = data_seg_va + data_off_in_seg;
  s2_u64 data_sz = (s2_u64)G_DATA.len;
  s2_u64 bss_off_in_seg = mo_align(data_off_in_seg + data_sz, (s2_u64)16);
  s2_u64 bss_va = data_seg_va + bss_off_in_seg;
  s2_u64 bss_sz = (s2_u64)G_BSS_LEN;
  s2_u64 raw_data_filesz = data_off_in_seg + data_sz;
  s2_u64 data_seg_filesz = mo_align(raw_data_filesz > 0 ? raw_data_filesz : (s2_u64)16, page16);
  s2_u64 data_seg_vmsz = mo_align(bss_off_in_seg + bss_sz, page16);
  s2_u64 linkedit_fileoff;
  s2_u64 linkedit_va;

  S2Buf rebase, bind, mo;
  MoDataBind *dbinds = NULL;
  long ndbinds = 0;
  long i;

  s2_u64 rebase_off, rebase_size;
  s2_u64 bind_off, bind_size;
  s2_u64 sig_off, sig_sz;
  s2_u64 n_slots, cd_hdr_sz, cd_sz, ident_len;
  s2_u64 linkedit_filesz, linkedit_vmsz;
  const char *cs_ident = "shimu-arm64";
  s2_u64 s;

  if (data_seg_vmsz < data_seg_filesz) data_seg_vmsz = data_seg_filesz;
  linkedit_fileoff = data_seg_fileoff + data_seg_filesz;
  linkedit_va = data_seg_va + data_seg_vmsz;

  /* Apply all relocations and synthesize PIE rebase opcodes */
  buf_init(&rebase);
  buf_init(&bind);
  mo_apply_relocs(text_va, ro_va, data_va, bss_va, got_va, data_off_in_seg,
                  &rebase, &dbinds, &ndbinds);

  /* Build LC_DYLD_INFO_ONLY non-lazy bind opcodes for GOT + any extern-data relocs */
  if (G_NIMPS > 0L || ndbinds > 0L) {
    buf_b(&bind, 0x11); /* BIND_OPCODE_SET_DYLIB_ORDINAL_IMM(1 = libSystem.B.dylib) */
    buf_b(&bind, 0x51); /* BIND_OPCODE_SET_TYPE_IMM(BIND_TYPE_POINTER = 1) */
    if (G_NIMPS > 0L) {
      buf_b(&bind, 0x72); /* BIND_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB(seg=2=__DATA) */
      mo_uleb128(&bind, (s2_u64)0);
      for (i = 0; i < G_NIMPS; i++) {
        buf_b(&bind, 0x40); /* BIND_OPCODE_SET_SYMBOL_TRAILING_FLAGS_IMM(0) */
        buf_b(&bind, '_');
        buf_s(&bind, G_IMPS[i].name);
        buf_b(&bind, 0);
        buf_b(&bind, 0x90); /* BIND_OPCODE_DO_BIND (advances offset by 8) */
      }
    }
    for (i = 0; i < ndbinds; i++) {
      buf_b(&bind, 0x72);
      mo_uleb128(&bind, dbinds[i].seg_off);
      if (dbinds[i].addend != 0) {
        buf_b(&bind, 0x60); /* BIND_OPCODE_SET_ADDEND_SLEB */
        mo_sleb128(&bind, dbinds[i].addend);
      }
      buf_b(&bind, 0x40);
      buf_b(&bind, '_');
      buf_s(&bind, dbinds[i].name);
      buf_b(&bind, 0);
      buf_b(&bind, 0x90);
      if (dbinds[i].addend != 0) {
        buf_b(&bind, 0x60);
        mo_sleb128(&bind, (s2_i64)0);
      }
    }
    buf_b(&bind, 0x00); /* BIND_OPCODE_DONE */
    buf_align(&bind, 8);
  }
  s2_free(dbinds);

  /* Layout __LINKEDIT: rebase + bind + 16B-aligned LC_CODE_SIGNATURE */
  rebase_size = (s2_u64)rebase.len;
  rebase_off = (rebase_size > 0) ? linkedit_fileoff : (s2_u64)0;
  bind_size = (s2_u64)bind.len;
  bind_off = (bind_size > 0) ? (linkedit_fileoff + rebase_size) : (s2_u64)0;
  sig_off = mo_align(linkedit_fileoff + rebase_size + bind_size, (s2_u64)16);

  /* Precompute ad-hoc SHA-256 CodeDirectory + SuperBlob dimensions */
  n_slots = (sig_off + (s2_u64)4095) / (s2_u64)4096;
  ident_len = (s2_u64)strlen(cs_ident) + (s2_u64)1; /* 12 bytes incl NUL */
  cd_hdr_sz = 88;
  cd_sz = cd_hdr_sz + ident_len + n_slots * (s2_u64)32;
  sig_sz = (s2_u64)20 + cd_sz;
  linkedit_filesz = (sig_off - linkedit_fileoff) + sig_sz;
  linkedit_vmsz = mo_align(linkedit_filesz, page16);

  /* ---- Emit mach_header_64 (32 bytes) ---- */
  buf_init(&mo);
  buf_u32(&mo, 0xFEEDFACFUL); /* MH_MAGIC_64 */
  buf_u32(&mo, 0x0100000CUL); /* CPU_TYPE_ARM64 */
  buf_u32(&mo, 0UL);          /* CPU_SUBTYPE_ARM64_ALL */
  buf_u32(&mo, 2UL);          /* MH_EXECUTE */
  buf_u32(&mo, 12UL);         /* ncmds */
  buf_u32(&mo, sizeofcmds);
  buf_u32(&mo, 0x00200085UL); /* MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_PIE */
  buf_u32(&mo, 0UL);          /* reserved */

  /* 1. LC_SEGMENT_64 __PAGEZERO (72 B) */
  buf_u32(&mo, 0x19UL); buf_u32(&mo, 72UL);
  mo_name16(&mo, "__PAGEZERO");
  buf_u64(&mo, (s2_u64)0); buf_u64(&mo, base_va);
  buf_u64(&mo, (s2_u64)0); buf_u64(&mo, (s2_u64)0);
  buf_u32(&mo, 0UL); buf_u32(&mo, 0UL);
  buf_u32(&mo, 0UL); buf_u32(&mo, 0UL);

  /* 2. LC_SEGMENT_64 __TEXT + __text + __cstring (232 B) */
  buf_u32(&mo, 0x19UL); buf_u32(&mo, 232UL);
  mo_name16(&mo, "__TEXT");
  buf_u64(&mo, base_va);   buf_u64(&mo, text_seg_sz);
  buf_u64(&mo, (s2_u64)0); buf_u64(&mo, text_seg_sz);
  buf_u32(&mo, 5UL);       buf_u32(&mo, 5UL); /* VM_PROT_READ | VM_PROT_EXECUTE */
  buf_u32(&mo, 2UL);       buf_u32(&mo, 0UL);
  mo_put_sect64(&mo, "__text", "__TEXT", text_va, (s2_u64)G_TEXT.len,
                text_off, 2UL, 0x80000400UL);
  mo_put_sect64(&mo, "__cstring", "__TEXT", ro_va, (s2_u64)G_RODATA.len,
                ro_off, 0UL, 2UL);

  /* 3. LC_SEGMENT_64 __DATA + __got + __data + __bss (312 B) */
  buf_u32(&mo, 0x19UL); buf_u32(&mo, 312UL);
  mo_name16(&mo, "__DATA");
  buf_u64(&mo, data_seg_va);      buf_u64(&mo, data_seg_vmsz);
  buf_u64(&mo, data_seg_fileoff); buf_u64(&mo, data_seg_filesz);
  buf_u32(&mo, 3UL);              buf_u32(&mo, 3UL); /* VM_PROT_READ | VM_PROT_WRITE */
  buf_u32(&mo, 3UL);              buf_u32(&mo, 0UL);
  mo_put_sect64(&mo, "__got", "__DATA", got_va, got_sz,
                data_seg_fileoff, 3UL, 0UL);
  mo_put_sect64(&mo, "__data", "__DATA", data_va, data_sz,
                data_fileoff, 4UL, 0UL);
  mo_put_sect64(&mo, "__bss", "__DATA", bss_va, bss_sz,
                (s2_u64)0, 4UL, 1UL); /* S_ZEROFILL: fileoff = 0 */

  /* 4. LC_SEGMENT_64 __LINKEDIT (72 B) */
  buf_u32(&mo, 0x19UL); buf_u32(&mo, 72UL);
  mo_name16(&mo, "__LINKEDIT");
  buf_u64(&mo, linkedit_va);      buf_u64(&mo, linkedit_vmsz);
  buf_u64(&mo, linkedit_fileoff); buf_u64(&mo, linkedit_filesz);
  buf_u32(&mo, 1UL);              buf_u32(&mo, 1UL); /* VM_PROT_READ */
  buf_u32(&mo, 0UL);              buf_u32(&mo, 0UL);

  /* 5. LC_DYLD_INFO_ONLY (48 B) */
  buf_u32(&mo, 0x80000022UL);            buf_u32(&mo, 48UL);
  buf_u32(&mo, (unsigned long)rebase_off); buf_u32(&mo, (unsigned long)rebase_size);
  buf_u32(&mo, (unsigned long)bind_off);   buf_u32(&mo, (unsigned long)bind_size);
  buf_u32(&mo, 0UL);                       buf_u32(&mo, 0UL); /* weak_bind */
  buf_u32(&mo, 0UL);                       buf_u32(&mo, 0UL); /* lazy_bind */
  buf_u32(&mo, 0UL);                       buf_u32(&mo, 0UL); /* export */

  /* 6. LC_SYMTAB (24 B) */
  buf_u32(&mo, 0x02UL); buf_u32(&mo, 24UL);
  buf_u32(&mo, 0UL);    buf_u32(&mo, 0UL);
  buf_u32(&mo, 0UL);    buf_u32(&mo, 0UL);

  /* 7. LC_DYSYMTAB (80 B) */
  buf_u32(&mo, 0x0BUL); buf_u32(&mo, 80UL);
  buf_zero(&mo, 72);

  /* 8. LC_LOAD_DYLINKER /usr/lib/dyld (32 B) */
  buf_u32(&mo, 0x0EUL); buf_u32(&mo, 32UL); buf_u32(&mo, 12UL);
  {
    unsigned char dy[20];
    memset(dy, 0, 20);
    memcpy(dy, "/usr/lib/dyld", 13);
    buf_n(&mo, dy, 20);
  }

  /* 9. LC_BUILD_VERSION macOS 11.0 (24 B) */
  buf_u32(&mo, 0x32UL);       buf_u32(&mo, 24UL);
  buf_u32(&mo, 1UL);          /* PLATFORM_MACOS */
  buf_u32(&mo, 0x000B0000UL); /* minos 11.0.0 */
  buf_u32(&mo, 0x000B0000UL); /* sdk   11.0.0 */
  buf_u32(&mo, 0UL);          /* ntools */

  /* 10. LC_MAIN (24 B) */
  buf_u32(&mo, 0x80000028UL); buf_u32(&mo, 24UL);
  buf_u64(&mo, text_off + (s2_u64)G_ENTRY_OFF);
  buf_u64(&mo, (s2_u64)0);

  /* 11. LC_LOAD_DYLIB /usr/lib/libSystem.B.dylib (56 B) */
  buf_u32(&mo, 0x0CUL);       buf_u32(&mo, 56UL);
  buf_u32(&mo, 24UL);         /* name offset */
  buf_u32(&mo, 2UL);          /* timestamp */
  buf_u32(&mo, 0x05270000UL); /* current_version */
  buf_u32(&mo, 0x00010000UL); /* compatibility_version */
  {
    unsigned char ls[32];
    memset(ls, 0, 32);
    memcpy(ls, "/usr/lib/libSystem.B.dylib", 26);
    buf_n(&mo, ls, 32);
  }

  /* 12. LC_CODE_SIGNATURE (16 B) */
  buf_u32(&mo, 0x1DUL);                 buf_u32(&mo, 16UL);
  buf_u32(&mo, (unsigned long)sig_off); buf_u32(&mo, (unsigned long)sig_sz);

  if (mo.len != (long)(32UL + sizeofcmds)) {
    s2_die("internal Mach-O load command size mismatch");
  }

  /* ---- Emit __TEXT (__text + __cstring), __DATA (__got + __data), __LINKEDIT ---- */
  buf_zero(&mo, (long)text_off - mo.len);
  buf_n(&mo, G_TEXT.d, G_TEXT.len);
  buf_zero(&mo, (long)ro_off - mo.len);
  buf_n(&mo, G_RODATA.d, G_RODATA.len);
  buf_zero(&mo, (long)data_seg_fileoff - mo.len);
  buf_zero(&mo, (long)got_sz);
  buf_zero(&mo, (long)data_fileoff - mo.len);
  buf_n(&mo, G_DATA.d, G_DATA.len);
  buf_zero(&mo, (long)linkedit_fileoff - mo.len);
  if (rebase.len > 0) buf_n(&mo, rebase.d, rebase.len);
  if (bind.len > 0)   buf_n(&mo, bind.d, bind.len);
  buf_zero(&mo, (long)sig_off - mo.len);

  /* ---- Emit Ad-Hoc SHA-256 LC_CODE_SIGNATURE SuperBlob + CodeDirectory ---- */
  buf_be32(&mo, 0xFADE0CC0UL); /* CSMAGIC_EMBEDDED_SIGNATURE */
  buf_be32(&mo, (unsigned long)sig_sz);
  buf_be32(&mo, 1UL);          /* count = 1 blob */
  buf_be32(&mo, 0UL);          /* CSSLOT_CODEDIRECTORY */
  buf_be32(&mo, 20UL);         /* offset from start of SuperBlob */

  buf_be32(&mo, 0xFADE0C02UL); /* CSMAGIC_CODEDIRECTORY */
  buf_be32(&mo, (unsigned long)cd_sz);
  buf_be32(&mo, 0x00020400UL); /* version 2.4 */
  buf_be32(&mo, 0x00020002UL); /* CS_ADHOC | CS_LINKER_SIGNED */
  buf_be32(&mo, (unsigned long)(cd_hdr_sz + ident_len)); /* hashOffset */
  buf_be32(&mo, (unsigned long)cd_hdr_sz);    /* identOffset */
  buf_be32(&mo, 0UL);                         /* nSpecialSlots */
  buf_be32(&mo, (unsigned long)n_slots);      /* nCodeSlots */
  buf_be32(&mo, (unsigned long)sig_off);      /* codeLimit */
  buf_b(&mo, 32);                             /* hashSize = 32 (SHA-256) */
  buf_b(&mo, 2);                              /* hashType = CS_HASHTYPE_SHA256 */
  buf_b(&mo, 0);                              /* platform */
  buf_b(&mo, 12);                             /* pageSize = 2^12 (4096 bytes) */
  buf_be32(&mo, 0UL);                         /* spare2 */
  buf_be32(&mo, 0UL);                         /* scatterOffset */
  buf_be32(&mo, 0UL);                         /* teamOffset */
  buf_be32(&mo, 0UL);                         /* spare3 */
  buf_be64(&mo, (s2_u64)0);                   /* codeLimit64 */
  buf_be64(&mo, (s2_u64)0);                   /* execSegBase */
  buf_be64(&mo, text_seg_sz);                 /* execSegLimit */
  buf_be64(&mo, (s2_u64)1);                   /* CS_EXECSEG_MAIN_BINARY */
  buf_n(&mo, cs_ident, (long)ident_len);

  for (s = 0; s < n_slots; s++) {
    s2_u64 poff = s * (s2_u64)4096;
    s2_u64 plen = (sig_off - poff < (s2_u64)4096) ? (sig_off - poff) : (s2_u64)4096;
    unsigned char dig[32];
    mo_sha256(mo.d + (long)poff, (unsigned long)plen, dig);
    buf_n(&mo, dig, 32);
  }

  s2_write_file(out_path, mo.d, mo.len, 1);
  s2_free(rebase.d);
  s2_free(bind.d);
  s2_free(mo.d);
}
