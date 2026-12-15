/* @doc-c-module C99 Tar & Gzip Archives | Pure-core POSIX ustar tar pack/unpack and RFC 1952/1951 gzip/DEFLATE compression and decompression with 16 MiB bomb guard. */
/* ---- Axis 3 Archives & Compression: Pure-Core POSIX ustar tar & RFC 1952/1951 gzip ---- */

static u32 crc32_buf_c(const u8 *data, uz len) {
  u32 crc = 0xffffffffU;
  FOR(i, len) {
    crc ^= data[i];
    for (int k = 0; k < 8; k++) crc = (crc & 1U) ? ((crc >> 1) ^ 0xedb88320U) : (crc >> 1);
  }
  return crc ^ 0xffffffffU;
}

static int tar_parse_oct_c(const u8 *p, uz n, u64 *out) {
  u64 v = 0; int seen = 0;
  FOR(i, n) {
    u8 c = p[i];
    if (c == ' ' || c == 0) { if (seen) break; }
    else if (c >= '0' && c <= '7') { seen = 1; v = (v << 3) | (u64)(c - '0'); }
    else return 0;
  }
  *out = v;
  return 1;
}

/* ---- Pure C99 RFC 1951 Inflate (stored, fixed Huffman, dynamic Huffman) ---- */
typedef struct {
  const u8 *buf;
  uz len, pos;
  u32 bb;
  int bc;
} GzBitR;

static int gzb_bits(GzBitR *r, int n, u32 *out) {
  while (r->bc < n) {
    if (r->pos >= r->len) return 0;
    r->bb |= ((u32)r->buf[r->pos++]) << r->bc;
    r->bc += 8;
  }
  *out = r->bb & ((1U << n) - 1U);
  r->bb >>= n;
  r->bc -= n;
  return 1;
}

typedef struct {
  u16 cnt[16];
  u16 sym[320];
} GzHuf;

static int gzh_build(GzHuf *h, const u8 *lens, int n, int kind) {
  /* kind: 0=code-length tree (must be complete), 1=lit/len tree, 2=dist tree */
  memset(h->cnt, 0, sizeof(h->cnt));
  int maxb = 0;
  for (int i = 0; i < n; i++) {
    if (lens[i] > 15) return 0;
    h->cnt[lens[i]]++;
    if (lens[i] > maxb) maxb = lens[i];
  }
  int nsyms = n - (int)h->cnt[0];
  if (nsyms == 0) return (kind == 2) ? 1 : 0;
  int left = 1;
  for (int l = 1; l <= maxb; l++) {
    left <<= 1;
    left -= h->cnt[l];
    if (left < 0) return 0;
  }
  if (left > 0) {
    if (kind == 0 || !(nsyms == 1 && maxb == 1)) return 0;
  }
  u16 offs[16];
  offs[1] = 0;
  for (int l = 1; l < 15; l++) offs[l + 1] = (u16)(offs[l] + h->cnt[l]);
  for (int i = 0; i < n; i++) {
    if (lens[i]) h->sym[offs[lens[i]]++] = (u16)i;
  }
  return 1;
}

static int gzh_dec(GzBitR *r, const GzHuf *h, int *sym) {
  int code = 0, first = 0, idx = 0;
  for (int l = 1; l <= 15; l++) {
    u32 bit = 0;
    if (!gzb_bits(r, 1, &bit)) return 0;
    code |= (int)bit;
    int c = h->cnt[l];
    if (code - c < first) { *sym = h->sym[idx + (code - first)]; return 1; }
    idx += c; first += c; first <<= 1; code <<= 1;
  }
  return 0;
}

static int gz_out_push(u8 **out, uz *olen, uz *ocap, u8 b, uz max_out) {
  if (*olen >= max_out) return -2;
  if (*olen >= *ocap) {
    *ocap = *ocap ? (*ocap * 2) : 256;
    *out = (u8 *)xrealloc(*out, *ocap);
  }
  (*out)[(*olen)++] = b;
  return 0;
}

static int gz_inflate_c(GzBitR *r, u8 **out, uz *olen, uz *ocap, uz max_out) {
  const uz base = *olen;
  static const u16 lbase[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
  };
  static const u8 lext[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
  };
  static const u16 dbase[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
  };
  static const u8 dext[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
  };
  static const u8 clord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

  for (;;) {
    u32 bfin = 0, btype = 0;
    if (!gzb_bits(r, 1, &bfin) || !gzb_bits(r, 2, &btype)) return -1;
    if (btype == 0) {
      while (r->bc >= 8) { r->pos--; r->bc -= 8; }
      r->bb = 0; r->bc = 0;
      if (r->pos + 4 > r->len) return -1;
      u16 bl = (u16)(r->buf[r->pos] | ((u16)r->buf[r->pos + 1] << 8));
      u16 nbl = (u16)(r->buf[r->pos + 2] | ((u16)r->buf[r->pos + 3] << 8));
      r->pos += 4;
      if ((u16)(bl ^ nbl) != 0xffffU || r->pos + bl > r->len) return -1;
      for (u16 i = 0; i < bl; i++) {
        int rc = gz_out_push(out, olen, ocap, r->buf[r->pos++], max_out);
        if (rc != 0) return rc;
      }
    } else if (btype == 1 || btype == 2) {
      GzHuf lht, dht;
      u8 llens[320];
      if (btype == 1) {
        int i = 0;
        for (; i < 144; i++) llens[i] = 8;
        for (; i < 256; i++) llens[i] = 9;
        for (; i < 280; i++) llens[i] = 7;
        for (; i < 288; i++) llens[i] = 8;
        gzh_build(&lht, llens, 288, 1);
        u8 dlens[32]; memset(dlens, 5, 32);
        gzh_build(&dht, dlens, 32, 2);
      } else {
        u32 hlit = 0, hdist = 0, hclen = 0;
        if (!gzb_bits(r, 5, &hlit) || !gzb_bits(r, 5, &hdist) || !gzb_bits(r, 4, &hclen)) return -1;
        hlit += 257; hdist += 1; hclen += 4;
        if (hlit > 286 || hdist > 30) return -1;
        u8 clens[19]; memset(clens, 0, sizeof(clens));
        for (u32 i = 0; i < hclen; i++) {
          u32 v = 0; if (!gzb_bits(r, 3, &v)) return -1;
          clens[clord[i]] = (u8)v;
        }
        GzHuf cht;
        if (!gzh_build(&cht, clens, 19, 0)) return -1;
        u32 tot = hlit + hdist, idx = 0;
        while (idx < tot) {
          int s = 0; if (!gzh_dec(r, &cht, &s)) return -1;
          if (s < 16) {
            llens[idx++] = (u8)s;
          } else {
            u8 val = 0; u32 rep = 0, ex = 0;
            if (s == 16) {
              if (idx == 0 || !gzb_bits(r, 2, &ex)) return -1;
              val = llens[idx - 1]; rep = 3 + ex;
            } else if (s == 17) {
              if (!gzb_bits(r, 3, &ex)) return -1;
              rep = 3 + ex;
            } else {
              if (!gzb_bits(r, 7, &ex)) return -1;
              rep = 11 + ex;
            }
            if (idx + rep > tot) return -1;
            while (rep--) llens[idx++] = val;
          }
        }
        if (llens[256] == 0) return -1;
        if (!gzh_build(&lht, llens, (int)hlit, 1) || !gzh_build(&dht, llens + hlit, (int)hdist, 2)) return -1;
      }
      for (;;) {
        int s = 0; if (!gzh_dec(r, &lht, &s)) return -1;
        if (s < 256) {
          int rc = gz_out_push(out, olen, ocap, (u8)s, max_out);
          if (rc != 0) return rc;
        } else if (s == 256) {
          break;
        } else if (s <= 285) {
          u32 ex = 0;
          int li = s - 257;
          if (lext[li] && !gzb_bits(r, lext[li], &ex)) return -1;
          uz mlen = (uz)lbase[li] + ex;
          int ds = 0; if (!gzh_dec(r, &dht, &ds) || ds >= 30) return -1;
          u32 dex = 0;
          if (dext[ds] && !gzb_bits(r, dext[ds], &dex)) return -1;
          uz dist = (uz)dbase[ds] + dex;
          if (dist > *olen - base) return -1;
          for (uz k = 0; k < mlen; k++) {
            u8 b = (*out)[*olen - dist];
            int rc = gz_out_push(out, olen, ocap, b, max_out);
            if (rc != 0) return rc;
          }
        } else {
          return -1;
        }
      }
    } else {
      return -1;
    }
    if (bfin) break;
  }
  while (r->bc >= 8) { r->pos--; r->bc -= 8; }
  r->bb = 0; r->bc = 0;
  return 0;
}

/* ---- Pure C99 RFC 1951 Fixed-Huffman LZ77 Deflate + RFC 1952 Gzip ---- */
typedef struct {
  u8 *buf;
  uz len, cap;
  u32 bb;
  int bc;
} GzBitW;

static void gzw_byte(GzBitW *w, u8 b) {
  if (w->len >= w->cap) { w->cap = w->cap ? w->cap * 2 : 256; w->buf = (u8 *)xrealloc(w->buf, w->cap); }
  w->buf[w->len++] = b;
}
static void gzw_bits(GzBitW *w, u32 val, int n) {
  w->bb |= val << w->bc;
  w->bc += n;
  while (w->bc >= 8) { gzw_byte(w, (u8)(w->bb & 0xffU)); w->bb >>= 8; w->bc -= 8; }
}
static void gzw_huf(GzBitW *w, u32 code, int n) {
  u32 rev = 0;
  for (int i = 0; i < n; i++) rev = (rev << 1) | ((code >> i) & 1U);
  gzw_bits(w, rev, n);
}
static void gzw_lit(GzBitW *w, int s) {
  if (s <= 143) gzw_huf(w, (u32)(0x30 + s), 8);
  else if (s <= 255) gzw_huf(w, (u32)(0x190 + (s - 144)), 9);
  else if (s <= 279) gzw_huf(w, (u32)(s - 256), 7);
  else gzw_huf(w, (u32)(0xc0 + (s - 280)), 8);
}

static u8 *gz_compress_c(const u8 *in, uz ilen, uz *out_len) {
  static const u16 lbase[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
  };
  static const u8 lext[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
  };
  static const u16 dbase[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
  };
  static const u8 dext[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
  };
  GzBitW w = {NULL, 0, 0, 0, 0};
  static const u8 hdr[10] = {0x1f,0x8b,0x08,0x00,0,0,0,0,0x00,0xff};
  FOR(i, 10) gzw_byte(&w, hdr[i]);
  gzw_bits(&w, 1, 1); /* BFINAL=1 */
  gzw_bits(&w, 1, 2); /* BTYPE=1 fixed Huffman */

  int *head = (int *)malloc(4096 * sizeof(int));
  if (!head) abort();
  for (int i = 0; i < 4096; i++) head[i] = -1;

  uz pos = 0;
  while (pos < ilen) {
    uz best_l = 0, best_d = 0;
    if (pos + 3 <= ilen) {
      u32 h = (((u32)in[pos] << 8) ^ ((u32)in[pos + 1] << 4) ^ (u32)in[pos + 2]) & 4095U;
      int prev = head[h];
      head[h] = (int)pos;
      if (prev >= 0 && pos - (uz)prev <= 32768 && pos - (uz)prev >= 1) {
        uz d = pos - (uz)prev;
        uz ml = 0, lim = ilen - pos;
        if (lim > 258) lim = 258;
        while (ml < lim && in[(uz)prev + ml] == in[pos + ml]) ml++;
        if (ml >= 3) { best_l = ml; best_d = d; }
      }
    }
    if (best_l >= 3) {
      int li = 28;
      for (int i = 0; i < 28; i++) { if (best_l < lbase[i + 1]) { li = i; break; } }
      gzw_lit(&w, 257 + li);
      if (lext[li]) gzw_bits(&w, (u32)(best_l - lbase[li]), lext[li]);
      int di = 29;
      for (int i = 0; i < 29; i++) { if (best_d < dbase[i + 1]) { di = i; break; } }
      gzw_huf(&w, (u32)di, 5);
      if (dext[di]) gzw_bits(&w, (u32)(best_d - dbase[di]), dext[di]);
      for (uz k = 1; k < best_l && pos + k + 2 < ilen; k++) {
        u32 hk = (((u32)in[pos + k] << 8) ^ ((u32)in[pos + k + 1] << 4) ^ (u32)in[pos + k + 2]) & 4095U;
        head[hk] = (int)(pos + k);
      }
      pos += best_l;
    } else {
      gzw_lit(&w, in[pos++]);
    }
  }
  free(head);
  gzw_lit(&w, 256); /* EOB */
  if (w.bc > 0) { gzw_byte(&w, (u8)(w.bb & 0xffU)); w.bb = 0; w.bc = 0; }
  u32 crc = crc32_buf_c(in, ilen);
  u32 isz = (u32)(ilen & 0xffffffffU);
  for (int i = 0; i < 4; i++) gzw_byte(&w, (u8)((crc >> (i * 8)) & 0xffU));
  for (int i = 0; i < 4; i++) gzw_byte(&w, (u8)((isz >> (i * 8)) & 0xffU));
  *out_len = w.len;
  return w.buf;
}

static Val *call_builtin_archives(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  FN("tar/pack") {
    REQ1(T_LIST);
    Val *out = mkl();
    FOR(ei, A0L.len) {
      Val *em = A0L.items[ei];
      if (!expect_t("tar/pack entry", em, T_MAP)) return V_NIL;
      int f = 0;
      Val *vn = mget(em, "name", &f);
      if (!f) RERR("tar/pack: entry missing 'name'");
      if (!expect_t("tar/pack name", vn, T_STR)) return V_NIL;
      if (SL(vn) == 0) RERR("tar/pack: empty entry name");
      cstr ename = SS(vn); uz elen = SL(vn);
      cstr tstr = "file";
      Val *vt = mget(em, "type", &f);
      if (f) {
        if (!expect_t("tar/pack type", vt, T_STR)) return V_NIL;
        tstr = SS(vt);
      }
      u8 tf = '0'; i64 mode = 420;
      if (STREQ(tstr, "file"))         { tf = '0'; mode = 420; }
      else if (STREQ(tstr, "dir"))     { tf = '5'; mode = 493; }
      else if (STREQ(tstr, "symlink")) { tf = '2'; mode = 511; }
      else RERR("tar/pack: invalid entry type '%s'", tstr);
      Val *vm = mget(em, "mode", &f);
      if (f) {
        if (!expect_t("tar/pack mode", vm, T_INT)) return V_NIL;
        if (vm->u.i < 0 || vm->u.i > 4095) RERR("tar/pack: mode out of range (0..4095)");
        mode = vm->u.i;
      }
      i64 mt = 0;
      Val *vmt = mget(em, "mtime", &f);
      if (f) {
        if (!expect_t("tar/pack mtime", vmt, T_INT)) return V_NIL;
        if (vmt->u.i < 0 || vmt->u.i > 8589934591LL) RERR("tar/pack: mtime out of range (0..8589934591)");
        mt = vmt->u.i;
      }
      cstr lnk = ""; uz lnkl = 0;
      if (tf == '2') {
        Val *vl = mget(em, "linkname", &f);
        if (!f) RERR("tar/pack: symlink entry missing 'linkname'");
        if (!expect_t("tar/pack linkname", vl, T_STR)) return V_NIL;
        if (SL(vl) > 100) RERR("tar/pack: linkname exceeds 100 bytes");
        lnk = SS(vl); lnkl = SL(vl);
      }
      cstr pfx = "", nm = ename; uz pfxl = 0, nml = elen;
      if (elen > 100) {
        int split_ok = 0;
        for (uz p = elen > 155 ? 155 : elen - 1; p > 0; p--) {
          if (ename[p] == '/' && elen - p - 1 > 0 && elen - p - 1 <= 100) {
            pfx = ename; pfxl = p; nm = ename + p + 1; nml = elen - p - 1;
            split_ok = 1; break;
          }
        }
        if (!split_ok) RERR("tar/pack: entry name too long for ustar");
      }
      u8 *pay = NULL; uz psz = 0;
      if (tf == '0') {
        Val *vb = mget(em, "bytes", &f);
        if (f) {
          if (!expect_t("tar/pack", vb, T_LIST)) return V_NIL;
          pay = val_list_to_bytes_c("tar/pack", vb, &psz);
          if (!pay) return V_NIL;
        } else {
          Val *vd = mget(em, "data", &f);
          if (f) {
            if (!expect_t("tar/pack data", vd, T_STR)) return V_NIL;
            psz = SL(vd);
            if (psz) { pay = (u8 *)malloc(psz); if (!pay) abort(); memcpy(pay, SS(vd), psz); }
          }
        }
      }
      u8 hdr[512]; memset(hdr, 0, sizeof(hdr));
      memcpy(hdr, nm, nml);
      snprintf((char *)hdr + 100, 8, "%07o", (unsigned)(mode & 07777));
      memcpy(hdr + 108, "0000000", 7);
      memcpy(hdr + 116, "0000000", 7);
      snprintf((char *)hdr + 124, 12, "%011llo", (unsigned long long)(psz & 077777777777ULL));
      snprintf((char *)hdr + 136, 12, "%011llo", (unsigned long long)(mt & 077777777777LL));
      memset(hdr + 148, ' ', 8);
      hdr[156] = tf;
      if (lnkl) memcpy(hdr + 157, lnk, lnkl);
      memcpy(hdr + 257, "ustar", 5);
      hdr[263] = '0'; hdr[264] = '0';
      if (pfxl) memcpy(hdr + 345, pfx, pfxl);
      unsigned sum = 0;
      FOR(i, 512) sum += hdr[i];
      snprintf((char *)hdr + 148, 7, "%06o", sum & 0777777U);
      hdr[154] = 0; hdr[155] = ' ';
      FOR(i, 512) lpush(out, mki(hdr[i]));
      FOR(i, psz) lpush(out, mki(pay[i]));
      free(pay);
      uz rem = psz % 512;
      if (rem) { FOR(i, 512 - rem) lpush(out, mki(0)); }
    }
    FOR(i, 1024) lpush(out, mki(0));
    return out;
  }
  FN("tar/unpack") {
    REQ1(T_LIST);
    uz tlen = 0;
    u8 *buf = val_list_to_bytes_c("tar/unpack", args[0], &tlen);
    if (!buf) return V_NIL;
    if (tlen == 0 || (tlen % 512) != 0) {
      free(buf); RERR("tar/unpack: archive length must be a positive multiple of 512");
    }
    Val *out = mkl();
    uz off = 0;
    while (off + 512 <= tlen) {
      const u8 *h = buf + off;
      int all0 = 1;
      FOR(i, 512) if (h[i] != 0) { all0 = 0; break; }
      if (all0) break;
      u64 wsum = 0, mode = 0, sz = 0, mt = 0;
      if (!tar_parse_oct_c(h + 148, 8, &wsum)) { free(buf); RERR("tar/unpack: invalid header checksum"); }
      u64 csum = 0;
      FOR(i, 512) csum += (i >= 148 && i < 156) ? (u64)' ' : (u64)h[i];
      if (csum != wsum) { free(buf); RERR("tar/unpack: header checksum mismatch"); }
      if (!tar_parse_oct_c(h + 100, 8, &mode)) { free(buf); RERR("tar/unpack: invalid mode"); }
      if (!tar_parse_oct_c(h + 124, 12, &sz)) { free(buf); RERR("tar/unpack: invalid size"); }
      if (!tar_parse_oct_c(h + 136, 12, &mt)) { free(buf); RERR("tar/unpack: invalid mtime"); }
      uz nlen = 0; while (nlen < 100 && h[nlen]) nlen++;
      SB(nsb);
      if (memcmp(h + 257, "ustar", 5) == 0 && (h[262] == 0 || h[262] == ' ')) {
        uz pl = 0; while (pl < 155 && h[345 + pl]) pl++;
        if (pl) { sb_n(&nsb, (cstr)(h + 345), pl); sb_c(&nsb, '/'); }
      }
      sb_n(&nsb, (cstr)h, nlen);
      u8 tf = h[156];
      cstr ts = (tf == 0 || tf == '0') ? "file" : (tf == '5') ? "dir" : (tf == '2') ? "symlink" : "other";
      uz ll = 0; while (ll < 100 && h[157 + ll]) ll++;
      off += 512;
      if (sz > (u64)(tlen - off)) { free(nsb.data); free(buf); RERR("tar/unpack: truncated entry payload"); }
      Val *bl = mkl();
      for (u64 i = 0; i < sz; i++) lpush(bl, mki(buf[off + (uz)i]));
      off += (uz)(((sz + 511ULL) / 512ULL) * 512ULL);
      Val *em = mkm();
      mput(em, "name", sb_to_val(&nsb));
      mputs(em, "type", ts);
      mputi(em, "mode", (i64)(mode & 07777ULL));
      mputi(em, "size", (i64)sz);
      mputi(em, "mtime", (i64)mt);
      mput(em, "linkname", ll ? mk_str_n((cstr)(h + 157), ll) : V_NIL);
      mput(em, "bytes", bl);
      lpush(out, em);
    }
    free(buf);
    return out;
  }
  FN("gzip/compress-bytes") {
    REQ1(T_LIST);
    uz ilen = 0;
    u8 *in = val_list_to_bytes_c("gzip/compress-bytes", args[0], &ilen);
    if (!in) return V_NIL;
    if (ilen > 16777216U) { free(in); RERR("gzip/compress-bytes: input exceeds limit (16777216 bytes)"); }
    uz olen = 0;
    u8 *gz = gz_compress_c(in, ilen, &olen);
    free(in);
    Val *out = bytes_to_val_list_c(gz, olen);
    free(gz);
    return out;
  }
  FN("gzip/decompress-bytes") {
    REQ1(T_LIST);
    uz ilen = 0;
    u8 *in = val_list_to_bytes_c("gzip/decompress-bytes", args[0], &ilen);
    if (!in) return V_NIL;
    if (ilen < 18) { free(in); RERR("gzip/decompress-bytes: invalid or truncated gzip stream"); }
    u8 *out = NULL; uz olen = 0, ocap = 0, pos = 0;
    while (pos < ilen) {
      uz mhdr = pos;
      if (pos + 18 > ilen || in[pos] != 0x1f || in[pos + 1] != 0x8b || in[pos + 2] != 0x08) {
        free(out); free(in);
        RERR(pos == 0 ? "gzip/decompress-bytes: invalid gzip header" : "gzip/decompress-bytes: invalid or corrupted gzip stream");
      }
      u8 flg = in[pos + 3];
      if (flg & 0xe0U) {
        free(out); free(in);
        RERR(pos == 0 ? "gzip/decompress-bytes: invalid gzip header flags" : "gzip/decompress-bytes: invalid or corrupted gzip stream");
      }
      pos += 10;
      if (flg & 4U) {
        if (pos + 2 > ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); }
        u16 xl = (u16)(in[pos] | ((u16)in[pos + 1] << 8));
        pos += 2;
        if (pos + xl > ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); }
        pos += xl;
      }
      if (flg & 8U) { while (pos < ilen && in[pos]) pos++; if (pos >= ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); } pos++; }
      if (flg & 16U) { while (pos < ilen && in[pos]) pos++; if (pos >= ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); } pos++; }
      if (flg & 2U) {
        if (pos + 2 > ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); }
        u16 want_hcrc = (u16)(in[pos] | ((u16)in[pos + 1] << 8));
        u16 got_hcrc = (u16)(crc32_buf_c(in + mhdr, pos - mhdr) & 0xffffU);
        if (got_hcrc != want_hcrc) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); }
        pos += 2;
      }
      uz mstart = olen;
      GzBitR br = {in, ilen, pos, 0, 0};
      int rc = gz_inflate_c(&br, &out, &olen, &ocap, 16777216U);
      if (rc == -2) { free(out); free(in); RERR("gzip/decompress-bytes: output exceeds limit (16777216 bytes)"); }
      if (rc != 0 || br.pos + 8 > ilen) { free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream"); }
      pos = br.pos;
      u32 wcrc = (u32)in[pos] | ((u32)in[pos + 1] << 8) | ((u32)in[pos + 2] << 16) | ((u32)in[pos + 3] << 24);
      u32 wsz  = (u32)in[pos + 4] | ((u32)in[pos + 5] << 8) | ((u32)in[pos + 6] << 16) | ((u32)in[pos + 7] << 24);
      pos += 8;
      uz mlen = olen - mstart;
      u32 ccrc = mlen ? crc32_buf_c(out + mstart, mlen) : 0U;
      if (ccrc != wcrc || (u32)(mlen & 0xffffffffU) != wsz) {
        free(out); free(in); RERR("gzip/decompress-bytes: invalid or corrupted gzip stream");
      }
    }
    free(in);
    Val *lv = bytes_to_val_list_c(out, olen);
    free(out);
    return lv;
  }

  return V_UNHANDLED;
}
