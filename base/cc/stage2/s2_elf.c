/* ============================================================================
 * base/cc/stage2/s2_elf.c — Direct Linux ELF64 Emitter (x86_64 & AArch64)
 *
 * Supports BOTH:
 *   - Dynamic ELF64 (default): PT_PHDR + PT_INTERP + PT_LOAD(RX) + PT_LOAD(RW)
 *     + PT_DYNAMIC with DT_NEEDED libc.so.6 (+ any -l libs), R_*_GLOB_DAT,
 *     zero external ld / as / crt1.o!
 *   - Static W^X ELF64 (--static): PT_LOAD(RX) + PT_LOAD(RW), 0 dynamic libs.
 * ============================================================================ */

#include "s2.h"

static unsigned long elf_align(unsigned long x, unsigned long a) {
  return (x + a - 1UL) & ~(a - 1UL);
}

static void elf_patch_a64_bl26(S2Buf *dst, long off, unsigned long pc_va, unsigned long target_va) {
  long diff = ((long)(target_va - pc_va)) >> 2;
  unsigned long orig = (unsigned long)dst->d[off + 3] << 24;
  patch_u32(dst, off, (orig & 0xFC000000UL) | ((unsigned long)diff & 0x03FFFFFFUL));
}

static void elf_patch_a64_adrp_add(S2Buf *dst, long off, unsigned long pc_va, unsigned long target_va, unsigned long rd) {
  long dp = ((long)((target_va & ~0xFFFUL) - (pc_va & ~0xFFFUL))) >> 12;
  unsigned long imm21 = (unsigned long)dp & 0x1FFFFFUL;
  unsigned long adrp = 0x90000000UL | ((imm21 & 3UL) << 29) | (((imm21 >> 2) & 0x7FFFFUL) << 5) | (rd & 31UL);
  unsigned long addi = 0x91000000UL | ((target_va & 0xFFFUL) << 10) | ((rd & 31UL) << 5) | (rd & 31UL);
  patch_u32(dst, off, adrp);
  patch_u32(dst, off + 4, addi);
}

static void elf_patch_a64_got_ldr(S2Buf *dst, long off, unsigned long pc_va, unsigned long got_va, unsigned long rd) {
  long dp = ((long)((got_va & ~0xFFFUL) - (pc_va & ~0xFFFUL))) >> 12;
  unsigned long imm21 = (unsigned long)dp & 0x1FFFFFUL;
  unsigned long adrp = 0x90000000UL | ((imm21 & 3UL) << 29) | (((imm21 >> 2) & 0x7FFFFUL) << 5) | (rd & 31UL);
  unsigned long imm12 = (got_va & 0xFFFUL) >> 3; /* 8-byte scaled offset for ldr Xt */
  unsigned long ldr = 0xF9400000UL | (imm12 << 10) | ((rd & 31UL) << 5) | (rd & 31UL);
  patch_u32(dst, off, adrp);
  patch_u32(dst, off + 4, ldr);
}

static void elf_apply_relocs(unsigned long text_va, unsigned long ro_va,
                             unsigned long data_va, unsigned long bss_va,
                             unsigned long got_va) {
  long i;
  for (i = 0; i < G_NRELS; i++) {
    S2Reloc *r = &G_RELS[i];
    unsigned long target = 0UL;
    S2Buf *dst;
    unsigned long loc_va;

    if (r->tsec == RT_DATA)        target = data_va + (unsigned long)r->addend;
    else if (r->tsec == RT_RODATA) target = ro_va   + (unsigned long)r->addend;
    else if (r->tsec == RT_BSS)    target = bss_va  + (unsigned long)r->addend;
    else if (r->tsec == RT_TEXT)   target = text_va + (unsigned long)r->addend;
    else if (r->tsec == RT_GOT)    target = got_va  + (unsigned long)r->sym_id * 8UL;
    else if (r->tsec == RT_GLOB) {
      S2Global *g = &G_GLOBS[r->sym_id];
      if (!g->is_defined) {
        if (g->imp_idx < 0) s2_die2("undefined symbol: ", g->name);
        if (g->is_func) target = text_va + (unsigned long)G_IMPS[g->imp_idx].thunk_off;
        else target = got_va + (unsigned long)g->imp_idx * 8UL;
      } else if (g->is_func) {
        target = text_va + (unsigned long)g->off;
      } else if (g->is_bss) {
        target = bss_va + (unsigned long)g->off;
      } else {
        target = data_va + (unsigned long)g->off;
      }
      target += (unsigned long)r->addend;
    }

    dst = (r->sec == RSEC_TEXT) ? &G_TEXT : &G_DATA;
    loc_va = ((r->sec == RSEC_TEXT) ? text_va : data_va) + (unsigned long)r->off;

    if (r->kind == RK_ABS64) {
      patch_u64(dst, r->off, target);
    } else if (r->kind == RK_REL32 || r->kind == RK_RIP32) {
      patch_u32(dst, r->off, target - (loc_va + 4UL));
    } else if (r->kind == RK_A64_BL26) {
      elf_patch_a64_bl26(dst, r->off, loc_va, target);
    } else if (r->kind == RK_A64_ADRP) {
      unsigned long rd = (unsigned long)(dst->d[r->off] & 31U);
      elf_patch_a64_adrp_add(dst, r->off, loc_va, target, rd);
    } else if (r->kind == RK_A64_GOT) {
      unsigned long rd = (unsigned long)r->addend;
      elf_patch_a64_got_ldr(dst, r->off, loc_va, target, rd);
    }
  }
}

static void elf_put_phdr(S2Buf *e, unsigned long type, unsigned long flags,
                         unsigned long off, unsigned long va,
                         unsigned long filesz, unsigned long memsz, unsigned long al) {
  buf_u32(e, type);
  buf_u32(e, flags);
  buf_u64(e, off);
  buf_u64(e, va);
  buf_u64(e, va);
  buf_u64(e, filesz);
  buf_u64(e, memsz);
  buf_u64(e, al);
}

static void elf_put_dyn(S2Buf *e, unsigned long tag, unsigned long val) {
  buf_u64(e, tag);
  buf_u64(e, val);
}

static void write_elf64_static(const char *out_path, unsigned long emach, unsigned long page_sz) {
  unsigned long base_va = 0x400000UL;
  unsigned long text_off = 0x1000UL;
  unsigned long text_va = base_va + text_off;
  unsigned long ro_off = elf_align(text_off + (unsigned long)G_TEXT.len, 16UL);
  unsigned long ro_va = base_va + ro_off;
  unsigned long rx_filesz = ro_off + (unsigned long)G_RODATA.len;
  unsigned long data_off = elf_align(rx_filesz, page_sz);
  unsigned long data_va = base_va + data_off;
  unsigned long data_sz = (unsigned long)G_DATA.len;
  unsigned long bss_va = data_va + data_sz;
  unsigned long rw_memsz = data_sz + (unsigned long)G_BSS_LEN;
  S2Buf elf;

  if (rw_memsz == 0UL) rw_memsz = 8UL;
  elf_apply_relocs(text_va, ro_va, data_va, bss_va, 0UL);

  buf_init(&elf);
  /* ELF64 header (64 bytes) */
  buf_b(&elf, 0x7F); buf_b(&elf, 'E'); buf_b(&elf, 'L'); buf_b(&elf, 'F');
  buf_b(&elf, 2); buf_b(&elf, 1); buf_b(&elf, 1); buf_b(&elf, 0);
  buf_zero(&elf, 8);
  buf_u16(&elf, 2UL);                         /* ET_EXEC */
  buf_u16(&elf, emach);
  buf_u32(&elf, 1UL);                         /* EV_CURRENT */
  buf_u64(&elf, text_va + (unsigned long)G_ENTRY_OFF);
  buf_u64(&elf, 64UL);                        /* e_phoff */
  buf_u64(&elf, 0UL);                         /* e_shoff */
  buf_u32(&elf, 0UL);
  buf_u16(&elf, 64UL); buf_u16(&elf, 56UL); buf_u16(&elf, 2UL);
  buf_u16(&elf, 0UL);  buf_u16(&elf, 0UL);  buf_u16(&elf, 0UL);

  elf_put_phdr(&elf, 1UL, 5UL, 0UL, base_va, rx_filesz, rx_filesz, page_sz);
  elf_put_phdr(&elf, 1UL, 6UL, data_off, data_va, data_sz, rw_memsz, page_sz);

  buf_zero(&elf, (long)text_off - elf.len);
  buf_n(&elf, G_TEXT.d, G_TEXT.len);
  buf_zero(&elf, (long)ro_off - elf.len);
  buf_n(&elf, G_RODATA.d, G_RODATA.len);
  buf_zero(&elf, (long)data_off - elf.len);
  buf_n(&elf, G_DATA.d, G_DATA.len);

  s2_write_file(out_path, elf.d, elf.len, 1);
}

void write_elf64(const char *out_path) {
  int is_a64 = (G_TARGET == TGT_LINUX_ARM64);
  unsigned long emach = is_a64 ? 183UL : 62UL;
  unsigned long page_sz = is_a64 ? 0x10000UL : 0x1000UL;
  unsigned long glob_dat_type = is_a64 ? 1025UL : 6UL; /* R_AARCH64_GLOB_DAT / R_X86_64_GLOB_DAT */
  const char *interp = is_a64 ? "/lib/ld-linux-aarch64.so.1" : "/lib64/ld-linux-x86-64.so.2";

  if (G_STATIC) {
    write_elf64_static(out_path, emach, page_sz);
    return;
  }

  /* Dynamic ELF64: PT_PHDR, PT_INTERP, PT_LOAD(RX), PT_LOAD(RW), PT_DYNAMIC */
  {
    unsigned long base_va = 0x400000UL;
    unsigned long phnum = 5UL;
    unsigned long interp_len = (unsigned long)strlen(interp) + 1UL;
    unsigned long interp_off = 64UL + phnum * 56UL;

    S2Buf dynstr, dynsym, hashtab, rela, dyn;
    unsigned long needed_offs[40];
    int n_needed = 0;
    long i;

    unsigned long hash_off, dynsym_off, dynstr_off, rela_off, ro_off, text_off;
    unsigned long rx_filesz, rw_off, rw_va;
    unsigned long dyn_sz, got_off_in_rw, got_va, data_off_in_rw, data_va, bss_va;
    unsigned long rw_filesz, rw_memsz;
    S2Buf elf;

    buf_init(&dynstr);
    buf_b(&dynstr, 0);
    /* Always need libc.so.6 */
    needed_offs[n_needed++] = (unsigned long)dynstr.len;
    buf_s(&dynstr, "libc.so.6"); buf_b(&dynstr, 0);
    for (i = 0; i < G_NLIBS && n_needed < 40; i++) {
      char lbuf[128];
      if (strcmp(G_LIBS[i], "c") == 0) continue;
      if (strcmp(G_LIBS[i], "m") == 0) strcpy(lbuf, "libm.so.6");
      else if (strcmp(G_LIBS[i], "dl") == 0) strcpy(lbuf, "libdl.so.2");
      else if (strcmp(G_LIBS[i], "pthread") == 0) strcpy(lbuf, "libpthread.so.0");
      else if (strcmp(G_LIBS[i], "rt") == 0) strcpy(lbuf, "librt.so.1");
      else snprintf(lbuf, sizeof(lbuf), "lib%s.so", G_LIBS[i]);
      needed_offs[n_needed++] = (unsigned long)dynstr.len;
      buf_s(&dynstr, lbuf); buf_b(&dynstr, 0);
    }

    /* Build .dynsym (entry 0 = STN_UNDEF, entries 1..G_NIMPS = imports) */
    buf_init(&dynsym);
    buf_zero(&dynsym, 24);
    for (i = 0; i < G_NIMPS; i++) {
      unsigned long soff = (unsigned long)dynstr.len;
      int st_info = (1 << 4) | (G_IMPS[i].is_func ? 2 : 1); /* STB_GLOBAL | STT_FUNC/STT_OBJECT */
      buf_s(&dynstr, G_IMPS[i].name); buf_b(&dynstr, 0);
      buf_u32(&dynsym, soff);
      buf_b(&dynsym, st_info);
      buf_b(&dynsym, 0);
      buf_u16(&dynsym, 0UL);
      buf_u64(&dynsym, 0UL);
      buf_u64(&dynsym, 0UL);
    }

    /* Minimal SysV DT_HASH: nbucket=1, nchain=1+G_NIMPS, bucket[0]=0, chains=0 */
    buf_init(&hashtab);
    buf_u32(&hashtab, 1UL);
    buf_u32(&hashtab, (unsigned long)(1L + G_NIMPS));
    buf_u32(&hashtab, 0UL);
    for (i = 0; i < 1L + G_NIMPS; i++) buf_u32(&hashtab, 0UL);

    /* Layout RX segment (page 0..): ehdr + phdrs + interp + hash + dynsym + dynstr + rela + rodata + text */
    hash_off   = elf_align(interp_off + interp_len, 8UL);
    dynsym_off = elf_align(hash_off + (unsigned long)hashtab.len, 8UL);
    dynstr_off = elf_align(dynsym_off + (unsigned long)dynsym.len, 8UL);
    rela_off   = elf_align(dynstr_off + (unsigned long)dynstr.len, 8UL);
    ro_off     = elf_align(rela_off + (unsigned long)G_NIMPS * 24UL, 16UL);
    text_off   = elf_align(ro_off + (unsigned long)G_RODATA.len, 16UL);
    rx_filesz  = text_off + (unsigned long)G_TEXT.len;

    /* Layout RW segment: _DYNAMIC + GOT + .data + .bss */
    rw_off = elf_align(rx_filesz, page_sz);
    rw_va  = base_va + rw_off;
    dyn_sz = (unsigned long)(n_needed + 10) * 16UL; /* n_needed + STRTAB,STRSZ,SYMTAB,SYMENT,HASH,RELA,RELASZ,RELAENT,FLAGS,NULL */
    got_off_in_rw  = elf_align(dyn_sz, 8UL);
    got_va         = rw_va + got_off_in_rw;
    data_off_in_rw = elf_align(got_off_in_rw + (unsigned long)G_NIMPS * 8UL, 16UL);
    data_va        = rw_va + data_off_in_rw;
    bss_va         = data_va + (unsigned long)G_DATA.len;
    rw_filesz      = data_off_in_rw + (unsigned long)G_DATA.len;
    rw_memsz       = rw_filesz + (unsigned long)G_BSS_LEN;

    /* Build .rela.dyn: R_*_GLOB_DAT for each import into GOT[i] */
    buf_init(&rela);
    for (i = 0; i < G_NIMPS; i++) {
      buf_u64(&rela, got_va + (unsigned long)i * 8UL);
      buf_u64(&rela, (((unsigned long)(i + 1L)) << 32) | glob_dat_type);
      buf_u64(&rela, 0UL);
    }

    /* Build _DYNAMIC */
    buf_init(&dyn);
    for (i = 0; i < n_needed; i++) elf_put_dyn(&dyn, 1UL, needed_offs[i]); /* DT_NEEDED */
    elf_put_dyn(&dyn, 5UL,  base_va + dynstr_off);         /* DT_STRTAB */
    elf_put_dyn(&dyn, 10UL, (unsigned long)dynstr.len);    /* DT_STRSZ */
    elf_put_dyn(&dyn, 6UL,  base_va + dynsym_off);         /* DT_SYMTAB */
    elf_put_dyn(&dyn, 11UL, 24UL);                         /* DT_SYMENT */
    elf_put_dyn(&dyn, 4UL,  base_va + hash_off);           /* DT_HASH */
    elf_put_dyn(&dyn, 7UL,  base_va + rela_off);           /* DT_RELA */
    elf_put_dyn(&dyn, 8UL,  (unsigned long)rela.len);      /* DT_RELASZ */
    elf_put_dyn(&dyn, 9UL,  24UL);                         /* DT_RELAENT */
    elf_put_dyn(&dyn, 30UL, 8UL);                          /* DT_FLAGS = DF_BIND_NOW */
    elf_put_dyn(&dyn, 0UL,  0UL);                          /* DT_NULL */

    /* Apply all relocations */
    elf_apply_relocs(base_va + text_off, base_va + ro_off, data_va, bss_va, got_va);

    /* Assemble final ELF64 file */
    buf_init(&elf);
    buf_b(&elf, 0x7F); buf_b(&elf, 'E'); buf_b(&elf, 'L'); buf_b(&elf, 'F');
    buf_b(&elf, 2); buf_b(&elf, 1); buf_b(&elf, 1); buf_b(&elf, 0);
    buf_zero(&elf, 8);
    buf_u16(&elf, 2UL);                         /* ET_EXEC */
    buf_u16(&elf, emach);
    buf_u32(&elf, 1UL);
    buf_u64(&elf, base_va + text_off + (unsigned long)G_ENTRY_OFF);
    buf_u64(&elf, 64UL);
    buf_u64(&elf, 0UL);
    buf_u32(&elf, 0UL);
    buf_u16(&elf, 64UL); buf_u16(&elf, 56UL); buf_u16(&elf, phnum);
    buf_u16(&elf, 0UL);  buf_u16(&elf, 0UL);  buf_u16(&elf, 0UL);

    elf_put_phdr(&elf, 6UL, 4UL, 64UL, base_va + 64UL, phnum * 56UL, phnum * 56UL, 8UL);       /* PT_PHDR */
    elf_put_phdr(&elf, 3UL, 4UL, interp_off, base_va + interp_off, interp_len, interp_len, 1UL); /* PT_INTERP */
    elf_put_phdr(&elf, 1UL, 5UL, 0UL, base_va, rx_filesz, rx_filesz, page_sz);                  /* PT_LOAD RX */
    elf_put_phdr(&elf, 1UL, 6UL, rw_off, rw_va, rw_filesz, rw_memsz, page_sz);                  /* PT_LOAD RW */
    elf_put_phdr(&elf, 2UL, 6UL, rw_off, rw_va, dyn_sz, dyn_sz, 8UL);                           /* PT_DYNAMIC */

    buf_zero(&elf, (long)interp_off - elf.len); buf_n(&elf, interp, (long)interp_len);
    buf_zero(&elf, (long)hash_off   - elf.len); buf_n(&elf, hashtab.d, hashtab.len);
    buf_zero(&elf, (long)dynsym_off - elf.len); buf_n(&elf, dynsym.d, dynsym.len);
    buf_zero(&elf, (long)dynstr_off - elf.len); buf_n(&elf, dynstr.d, dynstr.len);
    buf_zero(&elf, (long)rela_off   - elf.len); buf_n(&elf, rela.d, rela.len);
    buf_zero(&elf, (long)ro_off     - elf.len); buf_n(&elf, G_RODATA.d, G_RODATA.len);
    buf_zero(&elf, (long)text_off   - elf.len); buf_n(&elf, G_TEXT.d, G_TEXT.len);
    buf_zero(&elf, (long)rw_off     - elf.len); buf_n(&elf, dyn.d, dyn.len);
    buf_zero(&elf, (long)(rw_off + got_off_in_rw) - elf.len);
    buf_zero(&elf, G_NIMPS * 8L);
    buf_zero(&elf, (long)(rw_off + data_off_in_rw) - elf.len);
    buf_n(&elf, G_DATA.d, G_DATA.len);

    s2_write_file(out_path, elf.d, elf.len, 1);
  }
}
