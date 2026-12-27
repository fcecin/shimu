/* @doc-c-module C99 Codecs, Crypto & Binary I/O | NUL-safe byte I/O, binary packing, hex/Base64/URL/CSV/INI/JSONL codecs, SHA-256/HMAC/CRC-32/Adler-32/FNV-1a, paths, and line diff. */
/* ---- Batch 2 Builtins: Binary FS I/O, Codecs, Native Crypto, Formats, Diff, Paths, Math ---- */

static int hex_nib_c(u8 c) {
  if (c >= '0' && c <= '9') return (int)(c - '0');
  if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
  return -1;
}

/* ---- Extensible Command Resolver (base/cmd > ext/cmd > ~/.shimu/cmd) ---- */
static int valid_cmd_name_c(cstr s, uz n) {
  if (!s || n == 0 || n > 32) return 0;
  if (!(s[0] >= 'a' && s[0] <= 'z')) return 0;
  for (uz i = 1; i < n; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return 0;
  }
  return 1;
}

static int cmd_search_dirs_c(char dirs[3][PATH_MAX + 64], cstr origins[3]) {
  char hbuf[PATH_MAX];
  int nd = 0;
  compute_sys_home_c(hbuf, sizeof(hbuf));
  snprintf(dirs[nd], PATH_MAX + 64, "%s/base/cmd", hbuf);
  origins[nd++] = "base";
  snprintf(dirs[nd], PATH_MAX + 64, "%s/ext/cmd", hbuf);
  origins[nd++] = "ext";
  cstr uh = getenv("HOME");
  if (!uh || !*uh) uh = getenv("USERPROFILE");
  if (uh && *uh) {
    uz ul = strlen(uh);
    while (ul > 1 && (uh[ul - 1] == '/' || uh[ul - 1] == '\\')) ul--;
    snprintf(dirs[nd], PATH_MAX + 64, "%.*s/.shimu/cmd", (int)ul, uh);
    origins[nd++] = "user";
  }
  return nd;
}

static int resolve_cmd_c(cstr name, uz nlen, char *out_path, uz out_sz, cstr *out_origin, int check_fs_root) {
  if (!valid_cmd_name_c(name, nlen)) return 0;
  char dirs[3][PATH_MAX + 64];
  cstr origins[3];
  int nd = cmd_search_dirs_c(dirs, origins);
  for (int i = 0; i < nd; i++) {
    char cand[PATH_MAX + 128];
    struct stat st;
    int cn = snprintf(cand, sizeof(cand), "%s/%.*s.shimu", dirs[i], (int)nlen, name);
    if (cn < 0 || (uz)cn >= sizeof(cand)) continue;
    if (check_fs_root && g_fs_root) {
      if (!require_fs_root_c(cand, 1)) {
        g_err = 0; if (g_err_msg) g_err_msg[0] = '\0'; g_err_trace_len = 0;
        continue;
      }
    }
    if (stat(cand, &st) == 0 && S_ISREG(st.st_mode)) {
      snprintf(out_path, out_sz, "%s", cand);
      if (out_origin) *out_origin = origins[i];
      return 1;
    }
  }
  return 0;
}

static void read_cmd_desc_c(cstr path, char *out, uz out_sz) {
  if (!out || out_sz == 0) return;
  out[0] = '\0';
  FILE *f = fopen(path, "rb");
  if (!f) return;
  char line[512];
  for (int ln = 0; ln < 8 && fgets(line, sizeof(line), f); ln++) {
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ';' && *p != '#') continue;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "desc:", 5) == 0) {
      p += 5;
      while (*p == ' ' || *p == '\t') p++;
      uz len = strlen(p);
      while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
      if (len >= out_sz) len = out_sz - 1;
      memcpy(out, p, len);
      out[len] = '\0';
      break;
    }
  }
  fclose(f);
}

static int cmp_cmd_map_ptr_c(const void *a, const void *b) {
  Val *va = *(Val *const *)a;
  Val *vb = *(Val *const *)b;
  int fa = 0, fb = 0;
  Val *na = mget(va, "name", &fa);
  Val *nb = mget(vb, "name", &fb);
  cstr sa = (fa && na->type == T_STR) ? SS(na) : "";
  cstr sb = (fb && nb->type == T_STR) ? SS(nb) : "";
  return strcmp(sa, sb);
}

/* ---- Native C99 FIPS 180-4 SHA-256 & RFC 2104 HMAC-SHA256 ---- */
static const u32 SHIMU_SHA256_K[64] = {
  0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
  0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
  0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
  0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
  0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
  0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
  0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
  0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static u32 rotr32_c(u32 x, unsigned n) {
  return (x >> n) | (x << (32u - n));
}

static void sha256_raw_c(const u8 *data, uz len, u8 out[32]) {
  u32 h[8] = {
    0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
  };
  uz rem = len % 64;
  uz pad_len = (rem < 56) ? (56 - rem) : (120 - rem);
  uz total = len + pad_len + 8;
  u8 *buf = (u8 *)calloc(total, 1);
  if (len > 0) memcpy(buf, data, len);
  buf[len] = 0x80u;
  u64 bits = (u64)len * 8u;
  for (int i = 0; i < 8; i++)
    buf[total - 8 + (uz)i] = (u8)((bits >> (56 - 8 * i)) & 0xffu);

  for (uz off = 0; off < total; off += 64) {
    u32 w[64];
    for (int t = 0; t < 16; t++) {
      const u8 *p = buf + off + (uz)t * 4;
      w[t] = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
    }
    for (int t = 16; t < 64; t++) {
      u32 s0 = rotr32_c(w[t - 15], 7) ^ rotr32_c(w[t - 15], 18) ^ (w[t - 15] >> 3);
      u32 s1 = rotr32_c(w[t - 2], 17) ^ rotr32_c(w[t - 2], 19) ^ (w[t - 2] >> 10);
      w[t] = w[t - 16] + s0 + w[t - 7] + s1;
    }
    u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int t = 0; t < 64; t++) {
      u32 S1 = rotr32_c(e, 6) ^ rotr32_c(e, 11) ^ rotr32_c(e, 25);
      u32 ch = (e & f) ^ ((~e) & g);
      u32 t1 = hh + S1 + ch + SHIMU_SHA256_K[t] + w[t];
      u32 S0 = rotr32_c(a, 2) ^ rotr32_c(a, 13) ^ rotr32_c(a, 22);
      u32 maj = (a & b) ^ (a & c) ^ (b & c);
      u32 t2 = S0 + maj;
      hh = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  free(buf);
  for (int i = 0; i < 8; i++) {
    out[i * 4 + 0] = (u8)((h[i] >> 24) & 0xffu);
    out[i * 4 + 1] = (u8)((h[i] >> 16) & 0xffu);
    out[i * 4 + 2] = (u8)((h[i] >> 8) & 0xffu);
    out[i * 4 + 3] = (u8)(h[i] & 0xffu);
  }
}

static void bytes_to_hex_c(const u8 *in, uz len, char *out) {
  static const char hex[] = "0123456789abcdef";
  FOR(i, len) {
    out[i * 2]     = hex[(in[i] >> 4) & 0x0f];
    out[i * 2 + 1] = hex[in[i] & 0x0f];
  }
  out[len * 2] = '\0';
}

static Val *hmac_buf_c(void (*hfn)(const u8 *, uz, u8 *), uz dlen,
             const u8 *k, uz klen, const u8 *m, uz mlen) {
  u8 kblk[64];
  memset(kblk, 0, sizeof(kblk));
  if (klen > 64) hfn(k, klen, kblk);
  else if (klen > 0) memcpy(kblk, k, klen);
  u8 *ibuf = (u8 *)malloc(64 + mlen);
  for (int i = 0; i < 64; i++) ibuf[i] = (u8)(kblk[i] ^ 0x36u);
  if (mlen > 0) memcpy(ibuf + 64, m, mlen);
  u8 idig[32], obuf[96], odig[32];
  hfn(ibuf, 64 + mlen, idig);
  free(ibuf);
  for (int i = 0; i < 64; i++) obuf[i] = (u8)(kblk[i] ^ 0x5cu);
  memcpy(obuf + 64, idig, dlen);
  hfn(obuf, 64 + dlen, odig);
  char hex[65];
  bytes_to_hex_c(odig, dlen, hex);
  return mk_str_n(hex, dlen * 2);
}

static Val *hmac_raw_c(void (*hfn)(const u8 *, uz, u8 *), uz dlen, Val *vk, Val *vm) {
  return hmac_buf_c(hfn, dlen, (const u8 *)SS(vk), SL(vk),
            (const u8 *)SS(vm), SL(vm));
}

/* ---- Native C99 RFC 4648 Base64 ---- */
static Val *b64_encode_raw_c(const u8 *data, uz len) {
  static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  SB(sb);
  for (uz i = 0; i < len; i += 3) {
    u32 b0 = data[i];
    u32 b1 = (i + 1 < len) ? data[i + 1] : 0;
    u32 b2 = (i + 2 < len) ? data[i + 2] : 0;
    u32 tr = (b0 << 16) | (b1 << 8) | b2;
    sb_c(&sb, tbl[(tr >> 18) & 63]);
    sb_c(&sb, tbl[(tr >> 12) & 63]);
    sb_c(&sb, (i + 1 < len) ? tbl[(tr >> 6) & 63] : '=');
    sb_c(&sb, (i + 2 < len) ? tbl[tr & 63] : '=');
  }
  Val *v = mk_str_n(sb.data, sb.len);
  free(sb.data);
  return v;
}

static int b64_dec_val_c(u8 c) {
  if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
  if (c >= 'a' && c <= 'z') return (int)(c - 'a' + 26);
  if (c >= '0' && c <= '9') return (int)(c - '0' + 52);
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

static u8 *b64_decode_raw_c(cstr s, uz len, uz *out_len) {
  if (!validate_b64_c(s, len)) return NULL;
  SB(cl);
  FOR(i, len) {
    u8 c = (u8)s[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
    sb_c(&cl, (char)c);
  }
  u8 *out = (u8 *)malloc((cl.len / 4) * 3 + 1);
  uz olen = 0;
  for (uz i = 0; i < cl.len; i += 4) {
    int v0 = b64_dec_val_c((u8)cl.data[i]);
    int v1 = b64_dec_val_c((u8)cl.data[i + 1]);
    int p2 = (cl.data[i + 2] == '=');
    int p3 = (cl.data[i + 3] == '=');
    int v2 = p2 ? 0 : b64_dec_val_c((u8)cl.data[i + 2]);
    int v3 = p3 ? 0 : b64_dec_val_c((u8)cl.data[i + 3]);
    if (v0 < 0 || v1 < 0 || v2 < 0 || v3 < 0) { free(cl.data); free(out); return NULL; }
    u32 tr = ((u32)v0 << 18) | ((u32)v1 << 12) | ((u32)v2 << 6) | (u32)v3;
    out[olen++] = (u8)((tr >> 16) & 0xffu);
    if (!p2) out[olen++] = (u8)((tr >> 8) & 0xffu);
    if (!p3) out[olen++] = (u8)(tr & 0xffu);
  }
  free(cl.data);
  out[olen] = '\0';
  *out_len = olen;
  return out;
}

/* ---- URL Helpers ---- */
static void url_encode_c(cstr s, uz len, StrBuf *sb) {
  static const char HEX[] = "0123456789ABCDEF";
  FOR(i, len) {
    u8 c = (u8)s[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
      c == '-' || c == '_' || c == '.' || c == '~') {
      sb_c(sb, (char)c);
    } else {
      sb_c(sb, '%');
      sb_c(sb, HEX[(c >> 4) & 0x0f]);
      sb_c(sb, HEX[c & 0x0f]);
    }
  }
}

static int url_decode_c(cstr s, uz len, int plus_as_space, cstr epfx, StrBuf *sb) {
  FOR(i, len) {
    u8 c = (u8)s[i];
    if (plus_as_space && c == '+') {
      sb_c(sb, ' ');
    } else if (c == '%') {
      if (i + 2 >= len) { rerr("%s: truncated percent-escape", epfx); return 0; }
      int hi = hex_nib_c((u8)s[i + 1]);
      int lo = hex_nib_c((u8)s[i + 2]);
      if (hi < 0 || lo < 0) { rerr("%s: invalid hex escape", epfx); return 0; }
      u8 b = (u8)((hi << 4) | lo);
      if (b == 0) { rerr("%s: NUL byte (%%00) not allowed in str", epfx); return 0; }
      sb_c(sb, (char)b);
      i += 2;
    } else {
      sb_c(sb, (char)c);
    }
  }
  return 1;
}

typedef struct { const char *k; Val *v; } KvPairC;
static Val *url_query_parse_c(cstr qptr, uz qlen, cstr caller) {
  Val *pm = mkm();
  if (!qptr || qlen == 0) return pm;
  uz pos = 0;
  while (pos < qlen) {
    uz st = pos;
    while (pos < qlen && qptr[pos] != '&') pos++;
    uz slen = pos - st;
    if (pos < qlen) pos++;
    if (slen == 0) continue;
    const char *eq = (const char *)memchr(qptr + st, '=', slen);
    uz klen = eq ? (uz)(eq - (qptr + st)) : slen;
    cstr vp = eq ? eq + 1 : "";
    uz vlen = eq ? (slen - klen - 1) : 0;
    StrBuf dk, dv; sb_init(&dk); sb_init(&dv);
    if (!url_decode_c(qptr + st, klen, 1, caller, &dk) ||
        !url_decode_c(vp, vlen, 1, caller, &dv)) {
      free(dk.data); free(dv.data); return V_NIL;
    }
    mput(pm, dk.data, mk_str_n(dv.data, dv.len));
    free(dk.data); free(dv.data);
  }
  return pm;
}

static int cmp_kv_pair_c(const void *a, const void *b) {
  const KvPairC *pa = (const KvPairC *)a;
  const KvPairC *pb = (const KvPairC *)b;
  return strcmp(pa->k, pb->k);
}

/* ---- CSV / INI / Path / Diff Helpers ---- */
static Val *csv_parse_c(cstr s, uz len, char delim) {
  Val *rows = mkl();
  if (len == 0) return rows;
  uz pos = 0;
  while (pos < len) {
    Val *row = mkl();
    for (;;) {
      if (pos < len && s[pos] == '"') {
        pos++;
        SB(fld);
        int closed = 0;
        while (pos < len) {
          if (s[pos] == '"') {
            pos++;
            if (pos < len && s[pos] == '"') {
              sb_c(&fld, '"');
              pos++;
            } else {
              closed = 1;
              break;
            }
          } else {
            sb_c(&fld, s[pos++]);
          }
        }
        if (!closed) { free(fld.data); RERR("csv/parse: unterminated quoted field"); }
        lpush(row, mk_str_n(fld.data, fld.len));
        free(fld.data);
        if (pos >= len) break;
        if (s[pos] == delim) {
          pos++;
          if (pos >= len) { lpush(row, mks("")); break; }
          continue;
        }
        if (s[pos] == '\r') { pos++; if (pos < len && s[pos] == '\n') pos++; break; }
        if (s[pos] == '\n') { pos++; break; }
        RERR("csv/parse: unexpected character after closing quote");
      } else {
        SB(fld);
        int end_kind = 0;
        while (pos < len) {
          char c = s[pos];
          if (c == delim) { pos++; end_kind = 1; break; }
          if (c == '\n') { pos++; end_kind = 2; break; }
          if (c == '\r') { pos++; if (pos < len && s[pos] == '\n') pos++; end_kind = 2; break; }
          if (c == '"') { free(fld.data); RERR("csv/parse: bare quote in unquoted field"); }
          sb_c(&fld, c);
          pos++;
        }
        lpush(row, mk_str_n(fld.data, fld.len));
        free(fld.data);
        if (end_kind == 1) {
          if (pos >= len) { lpush(row, mks("")); break; }
          continue;
        }
        break;
      }
    }
    lpush(rows, row);
  }
  return rows;
}

static void ini_trim_bounds_c(cstr s, uz *a, uz *b) {
  while (*a < *b && (s[*a] == ' ' || s[*a] == '\t')) (*a)++;
  while (*b > *a && (s[*b - 1] == ' ' || s[*b - 1] == '\t')) (*b)--;
}

static Val *ini_parse_c(cstr s, uz len) {
  Val *root = mkm();
  Val *cur = NULL;
  uz pos = 0, lno = 0;
  while (pos < len) {
    lno++;
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    uz ed = pos;
    if (pos < len && s[pos] == '\n') pos++;
    if (ed > st && s[ed - 1] == '\r') ed--;
    ini_trim_bounds_c(s, &st, &ed);
    if (st == ed) continue;
    if (s[st] == '#' || s[st] == ';') continue;
    if (s[st] == '[') {
      if (s[ed - 1] != ']') RERR("ini/parse (line %zu): unclosed section header", lno);
      uz sa = st + 1, sb = ed - 1;
      ini_trim_bounds_c(s, &sa, &sb);
      char *sec = xstrdup_n(s + sa, sb - sa);
      int found = 0;
      cur = mget(root, sec, &found);
      if (!found) { cur = mkm(); mput(root, sec, cur); }
      free(sec);
      continue;
    }
    const char *eq = (const char *)memchr(s + st, '=', ed - st);
    if (!eq) RERR("ini/parse (line %zu): expected key=value or [section]", lno);
    uz ka = st, kb = (uz)(eq - s);
    uz va = kb + 1, vb = ed;
    ini_trim_bounds_c(s, &ka, &kb);
    ini_trim_bounds_c(s, &va, &vb);
    if (ka == kb) RERR("ini/parse (line %zu): empty key", lno);
    if (vb - va >= 2 && ((s[va] == '"' && s[vb - 1] == '"') || (s[va] == '\'' && s[vb - 1] == '\''))) {
      va++; vb--;
    }
    if (!cur) {
      int found = 0;
      cur = mget(root, "", &found);
      if (!found) { cur = mkm(); mput(root, "", cur); }
    }
    char *key = xstrdup_n(s + ka, kb - ka);
    mput(cur, key, mk_str_n(s + va, vb - va));
    free(key);
  }
  return root;
}

static char *path_basename_only_c(cstr p, uz len) {
  while (len > 1 && p[len - 1] == '/') len--;
  if (len == 1 && p[0] == '/') return xstrdup("");
  uz i = len;
  while (i > 0 && p[i - 1] != '/') i--;
  return xstrdup_n(p + i, len - i);
}

static Val *path_norm_c(cstr p, uz len) {
  if (len == 0) return mks(".");
  int has_drive = (len >= 3 &&
                   ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) &&
                   p[1] == ':' && (p[2] == '/' || p[2] == '\\'));
  int is_abs = has_drive || (p[0] == '/');
  char drive[3] = { has_drive ? p[0] : '\0', has_drive ? ':' : '\0', '\0' };
  char **segs = NULL;
  uz sn = 0, scap = 0;
  uz pos = has_drive ? 2 : 0;
  while (pos < len) {
    while (pos < len && (p[pos] == '/' || (has_drive && p[pos] == '\\'))) pos++;
    if (pos >= len) break;
    uz st = pos;
    while (pos < len && p[pos] != '/' && !(has_drive && p[pos] == '\\')) pos++;
    uz slen = pos - st;
    if (slen == 1 && p[st] == '.') continue;
    if (slen == 2 && p[st] == '.' && p[st + 1] == '.') {
      if (sn > 0 && strcmp(segs[sn - 1], "..") != 0) {
        free(segs[--sn]);
      } else if (!is_abs) {
        if (sn >= scap) { scap = scap ? scap * 2 : 8; segs = (char **)realloc(segs, scap * sizeof(char *)); }
        segs[sn++] = xstrdup("..");
      }
    } else {
      if (sn >= scap) { scap = scap ? scap * 2 : 8; segs = (char **)realloc(segs, scap * sizeof(char *)); }
      segs[sn++] = xstrdup_n(p + st, slen);
    }
  }
  Val *res;
  if (sn == 0) {
    if (has_drive) {
      char root[4] = { drive[0], ':', '/', '\0' };
      res = mks(root);
    } else {
      res = mks(is_abs ? "/" : ".");
    }
  } else {
    SB(sb);
    if (has_drive) { sb_s(&sb, drive); sb_c(&sb, '/'); }
    else if (is_abs) sb_c(&sb, '/');
    FOR(i, sn) {
      if (i > 0) sb_c(&sb, '/');
      sb_s(&sb, segs[i]);
      free(segs[i]);
    }
    res = mk_str_n(sb.data, sb.len);
    free(sb.data);
  }
  free(segs);
  return res;
}

static char **split_lines_c(cstr s, uz len, uz *out_n) {
  char **arr = NULL;
  uz n = 0, cap = 0, pos = 0;
  while (pos < len) {
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    uz ed = pos;
    if (pos < len && s[pos] == '\n') pos++;
    if (ed > st && s[ed - 1] == '\r') ed--;
    if (n >= cap) { cap = cap ? cap * 2 : 16; arr = (char **)realloc(arr, cap * sizeof(char *)); }
    arr[n++] = xstrdup_n(s + st, ed - st);
  }
  *out_n = n;
  return arr;
}

static Val *diff_lines_c(cstr sa, uz la_len, cstr sb, uz lb_len) {
  uz m = 0, n = 0;
  char **a = split_lines_c(sa, la_len, &m);
  char **b = split_lines_c(sb, lb_len, &n);
  if (m > 0 && n > 0 && m > 250000 / n) {
    FOR(i, m) free(a[i]);
    FOR(j, n) free(b[j]);
    free(a); free(b);
    RERR("diff/lines: input too large (max 250000 line pairs)");
  }
  uz cols = n + 1;
  int *dp = (int *)calloc((m + 1) * cols, sizeof(int));
  for (uz ii = m; ii > 0; ii--) {
    uz i = ii - 1;
    for (uz jj = n; jj > 0; jj--) {
      uz j = jj - 1;
      if (strcmp(a[i], b[j]) == 0) {
        dp[i * cols + j] = dp[(i + 1) * cols + (j + 1)] + 1;
      } else {
        int d1 = dp[(i + 1) * cols + j];
        int d2 = dp[i * cols + (j + 1)];
        dp[i * cols + j] = d1 >= d2 ? d1 : d2;
      }
    }
  }
  Val *out = mkl();
  uz i = 0, j = 0;
  while (i < m || j < n) {
    if (i < m && j < n && strcmp(a[i], b[j]) == 0) {
      Val *e = mkm();
      mputs(e, "op", "eq");
      mputs(e, "line", a[i]);
      lpush(out, e);
      i++; j++;
    } else if (i < m && (j >= n || dp[(i + 1) * cols + j] >= dp[i * cols + (j + 1)])) {
      Val *e = mkm();
      mputs(e, "op", "del");
      mputs(e, "line", a[i]);
      lpush(out, e);
      i++;
    } else {
      Val *e = mkm();
      mputs(e, "op", "ins");
      mputs(e, "line", b[j]);
      lpush(out, e);
      j++;
    }
  }
  free(dp);
  FOR(k, m) free(a[k]);
  FOR(k, n) free(b[k]);
  free(a); free(b);
  return out;
}

/* ---- Builtin Dispatcher (Batch 2) ---- */
static u8 *val_list_to_bytes_c(cstr name, Val *list, uz *out_n) {
  uz n = LL(list);
  u8 *buf = (u8 *)malloc(n ? n : 1);
  if (!buf) abort();
  if (list->u.list.raw_bytes) {
    if (n > 0) memcpy(buf, list->u.list.raw_bytes, n);
    *out_n = n;
    return buf;
  }
  FOR(i, n) {
    Val *el = list->u.list.items[i];
    if (!expect_t(name, el, T_INT)) { free(buf); return NULL; }
    if (el->u.i < 0 || el->u.i > 255) { free(buf); rerr("%s: byte value out of range (0..255)", name); return NULL; }
    buf[i] = (u8)el->u.i;
  }
  *out_n = n;
  return buf;
}

static Val *bytes_to_val_list_c(const u8 *raw, uz n) {
  return mkl_bytes_c(raw, n);
}

static Val *call_builtin_codecs(cstr name, Val **args, uz argc, Env *env) {
  (void)env;

  /* Binary-safe FS I/O */
  FN("fs/write-bytes") {
    if (!check_argc(name, argc, 2, 2) || !require_cap("fs-write") ||
      !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_LIST)) return V_NIL;
    cstr p = A0S;
    if (A0SL == 0) RERR("fs/write-bytes: empty path");
    if (!require_fs_root_c(p, 1)) return V_NIL;
    uz n = 0;
    u8 *buf = val_list_to_bytes_c(name, args[1], &n);
    if (!buf) return V_NIL;
#if defined(__wasm__)
    int ok = wasm_vfs_set(p, buf, n, 0);
    free(buf);
    if (!ok) RERR("fs/write-bytes: cannot write '%s'", p);
    return V_TRUE;
#else
    FILE *f = fopen(p, "wb");
    if (!f) { free(buf); RERR("fs/write-bytes: cannot write '%s'", p); }
    int ok = (n == 0) || (fwrite(buf, 1, n, f) == n);
    if (fclose(f) != 0) ok = 0;
    free(buf);
    if (!ok) RERR("fs/write-bytes: cannot write '%s'", p);
    return V_TRUE;
#endif
  }
  FN("fs/read-bytes") {
    if (!check_argc(name, argc, 1, 3) || !require_cap("fs-read") || !expect_t(name, args[0], T_STR)) return V_NIL;
    i64 off = 0, max_len = -1;
    if (argc >= 2) {
      if (!expect_t("fs/read-bytes offset", args[1], T_INT)) return V_NIL;
      off = A1I;
      if (off < 0) RERR("fs/read-bytes: offset must be >= 0");
    }
    if (argc == 3) {
      if (!expect_t("fs/read-bytes max-len", args[2], T_INT)) return V_NIL;
      max_len = args[2]->u.i;
      if (max_len < 0) RERR("fs/read-bytes: max-len must be >= 0");
    }
    cstr p = A0S;
    if (!require_fs_root_c(p, 1)) return V_NIL;
#if defined(__wasm__)
    WasmVfsEntry *ve = wasm_vfs_find(p);
    if (A0SL == 0 || !ve) RERR("fs/read-bytes: cannot read '%s'", p);
    Val *out = mkl();
    if (max_len == 0 || (uz)off >= ve->len) return out;
    uz avail = ve->len - (uz)off;
    uz take = (max_len >= 0 && (uz)max_len < avail) ? (uz)max_len : avail;
    FOR(k, take) lpush(out, mki((i64)ve->data[(uz)off + k]));
    return out;
#else
    struct stat st;
    if (A0SL == 0 || stat(p, &st) != 0 || S_ISDIR(st.st_mode))
      RERR("fs/read-bytes: cannot read '%s'", p);
    FILE *f = fopen_eintr_c(p, "rb", env);
    if (!f) { if (g_err) return V_NIL; RERR("fs/read-bytes: cannot read '%s'", p); }
    if (max_len == 0) { fclose(f); return mkl(); }
    if (off > 0) {
      if (fseeko(f, (off_t)off, SEEK_SET) != 0) {
        /* Fallback for non-seekable streams: discard off bytes */
        u8 skip_buf[4096];
        i64 rem = off;
        while (rem > 0) {
          if (g_sig_any) {
            dispatch_pending_signals_c(env);
            if (g_err || g_ctrl) { fclose(f); return V_NIL; }
          }
          uz want = rem > (i64)sizeof(skip_buf) ? sizeof(skip_buf) : (uz)rem;
          errno = 0;
          uz sr = fread(skip_buf, 1, want, f);
          int sr_errno = errno;
          if (sr > 0) rem -= (i64)sr;
          if (sr < want) {
            if (ferror(f) && sr_errno == EINTR) { clearerr(f); continue; }
            break;
          }
        }
      }
    }
    u8 *rbuf = NULL;
    uz rlen = 0, rcap = 0;
    u8 buf[4096];
    int ferr = 0;
    i64 left = max_len;
    for (;;) {
      if (left == 0) break;
      if (g_sig_any) {
        dispatch_pending_signals_c(env);
        if (g_err) { free(rbuf); fclose(f); return V_NIL; }
      }
      uz want = (left > 0 && left < (i64)sizeof(buf)) ? (uz)left : sizeof(buf);
      errno = 0;
      uz r = fread(buf, 1, want, f);
      int r_errno = errno;
      if (r > 0) {
        if (rlen + r > rcap) {
          uz nc = rcap ? rcap * 2 : 4096;
          while (nc < rlen + r) nc *= 2;
          rbuf = (u8 *)xrealloc(rbuf, nc);
          rcap = nc;
        }
        memcpy(rbuf + rlen, buf, r);
        rlen += r;
        if (left > 0) left -= (i64)r;
      }
      if (r < want) {
        if (ferror(f) && r_errno == EINTR) {
          clearerr(f);
          continue;
        }
        if (ferror(f)) ferr = 1;
        break;
      }
    }
    fclose(f);
    if (ferr) { free(rbuf); RERR("fs/read-bytes: cannot read '%s'", p); }
    return mkl_bytes_take_c(rbuf, rlen, rcap);
#endif
  }

  /* Hex Codecs */
  FN("hex/encode") {
    REQ1(T_STR);
    uz n = A0SL;
    char *out = (char *)malloc(n * 2 + 1);
    bytes_to_hex_c((const u8 *)A0S, n, out);
    Val *v = mk_str_n(out, n * 2); free(out); return v;
  }
  FN("hex/decode") {
    REQ1(T_STR);
    uz n = A0SL;
    if (n % 2 != 0) RERR("hex/decode: odd-length hex string");
    char *out = (char *)malloc(n / 2 + 1);
    for (uz i = 0; i < n; i += 2) {
      int hi = hex_nib_c((u8)A0S[i]);
      int lo = hex_nib_c((u8)A0S[i + 1]);
      if (hi < 0 || lo < 0) { free(out); RERR("hex/decode: invalid hex character"); }
      u8 b = (u8)((hi << 4) | lo);
      if (b == 0) { free(out); RERR("hex/decode: NUL byte (00) not allowed in str; use hex/decode-bytes"); }
      out[i / 2] = (char)b;
    }
    out[n / 2] = '\0';
    Val *v = mk_str_n(out, n / 2); free(out); return v;
  }
  FN("hex/encode-bytes") {
    REQ1(T_LIST);
    uz n = 0;
    u8 *tmp = val_list_to_bytes_c(name, args[0], &n);
    if (!tmp) return V_NIL;
    char *out = (char *)malloc(n * 2 + 1);
    bytes_to_hex_c(tmp, n, out);
    free(tmp);
    Val *v = mk_str_n(out, n * 2); free(out); return v;
  }
  FN("hex/decode-bytes") {
    REQ1(T_STR);
    uz n = A0SL;
    if (n % 2 != 0) RERR("hex/decode-bytes: odd-length hex string");
    uz m = n / 2;
    if (m == 0) return mkl();
    u8 *buf = (u8 *)malloc(m);
    if (!buf) abort();
    for (uz i = 0; i < n; i += 2) {
      int hi = hex_nib_c((u8)A0S[i]);
      int lo = hex_nib_c((u8)A0S[i + 1]);
      if (hi < 0 || lo < 0) { free(buf); RERR("hex/decode-bytes: invalid hex character"); }
      buf[i / 2] = (u8)((hi << 4) | lo);
    }
    return mkl_bytes_take_c(buf, m, m);
  }

  /* Native C99 Base64 (str & bytes) */
  FN("b64/encode") {
    REQ_BCAP("base64", T_STR);
    return b64_encode_raw_c((const u8 *)A0S, A0SL);
  }
  FN("b64/decode") {
    REQ_BCAP("base64", T_STR);
    uz olen = 0;
    u8 *raw = b64_decode_raw_c(A0S, A0SL, &olen);
    if (!raw) RERR("b64/decode: invalid base64 input");
    FOR(i, olen) {
      if (raw[i] == 0) { free(raw); RERR("b64/decode: NUL byte not allowed in str; use b64/decode-bytes"); }
    }
    Val *v = mk_str_n((const char *)raw, olen); free(raw); return v;
  }

  /* Native C99 Checksums & Crypto */
  if (IS("hash/crc32") || IS("hash/crc32-bytes")) {
    int is_b = (name[10] == '-');
    const u8 *p = NULL;
    u8 *owned = NULL;
    uz n = 0;
    if (is_b) {
      REQ1(T_LIST);
      owned = val_list_to_bytes_c(name, args[0], &n);
      if (!owned) return V_NIL;
      p = owned;
    } else {
      REQ1(T_STR);
      p = (const u8 *)A0S; n = A0SL;
    }
    u32 crc = 0xffffffffu;
    FOR(i, n) {
      crc ^= p[i];
      for (int b = 0; b < 8; b++)
        crc = (crc & 1u) ? ((crc >> 1) ^ 0xedb88320u) : (crc >> 1);
    }
    free(owned);
    crc ^= 0xffffffffu;
    char hex[9];
    snprintf(hex, sizeof(hex), "%08x", (unsigned)crc);
    return mk_str_n(hex, 8);
  }
  FN("hash/adler32-bytes") {
    REQ1(T_LIST);
    uz n = 0;
    u8 *p = val_list_to_bytes_c(name, args[0], &n);
    if (!p) return V_NIL;
    u32 a = 1u, b = 0u;
    FOR(i, n) { a = (a + p[i]) % 65521u; b = (b + a) % 65521u; }
    free(p);
    char hex[9];
    snprintf(hex, sizeof(hex), "%08x", (unsigned)((b << 16) | a));
    return mk_str_n(hex, 8);
  }
  FN("bytes/index-of") {
    CHK_AC(2, 3); EXP_T(0, T_LIST); EXP_T(1, T_LIST);
    i64 st = 0;
    if (argc == 3) { EXP_T(2, T_INT); st = args[2]->u.i; if (st < 0) st = 0; }
    uz dn = 0, nn = 0;
    u8 *d = val_list_to_bytes_c(name, args[0], &dn);
    if (!d) return V_NIL;
    u8 *nd = val_list_to_bytes_c(name, args[1], &nn);
    if (!nd) { free(d); return V_NIL; }
    i64 ans = -1;
    if ((u64)st <= (u64)dn) {
      if (nn == 0) ans = st;
      else if (nn <= dn && (uz)st + nn <= dn) {
        for (uz i = (uz)st; i + nn <= dn; i++) {
          if (memcmp(d + i, nd, nn) == 0) { ans = (i64)i; break; }
        }
      }
    }
    free(d); free(nd);
    return mki(ans);
  }
  if (IS("bytes/starts-with?") || IS("bytes/ends-with?")) {
    REQ2(T_LIST, T_LIST);
    int is_end = (name[6] == 'e');
    uz dn = 0, nn = 0;
    u8 *d = val_list_to_bytes_c(name, args[0], &dn);
    if (!d) return V_NIL;
    u8 *nd = val_list_to_bytes_c(name, args[1], &nn);
    if (!nd) { free(d); return V_NIL; }
    int ok = (nn <= dn) && (nn == 0 || memcmp(d + (is_end ? (dn - nn) : 0), nd, nn) == 0);
    free(d); free(nd);
    return mk_bool(ok);
  }
  FN("bytes/xor") {
    REQ2(T_LIST, T_LIST);
    uz dn = 0, kn = 0;
    if (LL(args[1]) == 0) RERR("bytes/xor: key must not be empty");
    u8 *k = val_list_to_bytes_c(name, args[1], &kn);
    if (!k) return V_NIL;
    u8 *d = val_list_to_bytes_c(name, args[0], &dn);
    if (!d) { free(k); return V_NIL; }
    FOR(i, dn) d[i] = (u8)(d[i] ^ k[i % kn]);
    free(k);
    return mkl_bytes_take_c(d, dn, dn ? dn : 1);
  }
  FN("hash/fnv1a") {
    REQ1(T_STR);
    u64 h = UINT64_C(14695981039346656037);
    const u8 *p = (const u8 *)A0S;
    FOR(i, A0SL) {
      h ^= (u64)p[i];
      h *= UINT64_C(1099511628211);
    }
    char hex[17];
    snprintf(hex, sizeof(hex), "%08x%08x", (unsigned)(h >> 32), (unsigned)(h & 0xffffffffu));
    return mk_str_n(hex, 16);
  }
  FN("hash/sha256") {
    REQ_BCAP("crypto-hash", T_STR);
    u8 dig[32];
    sha256_raw_c((const u8 *)A0S, A0SL, dig);
    char hex[65];
    bytes_to_hex_c(dig, 32, hex);
    return mk_str_n(hex, 64);
  }
  FN("hash/hmac-sha256") {
    if (!check_argc(name, argc, 2, 2) || !req_bcap("crypto-hash") || !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR)) return V_NIL;
    return hmac_raw_c(sha256_raw_c, 32, args[0], args[1]);
  }

  /* URL Codecs & Parser */
  FN("url/encode") {
    REQ1(T_STR);
    SB(sb);
    url_encode_c(A0S, A0SL, &sb);
    return sb_to_val(&sb);
  }
  FN("url/decode") {
    REQ1(T_STR);
    SB(sb);
    if (!url_decode_c(A0S, A0SL, 0, "url/decode", &sb)) { free(sb.data); return V_NIL; }
    return sb_to_val(&sb);
  }
  FN("url/parse") {
    REQ1(T_STR);
    cstr s = A0S;
    uz rem_len = A0SL;
    Val *v_frag = V_NIL, *v_query = V_NIL, *v_sch = V_NIL, *v_ui = V_NIL, *v_host = V_NIL, *v_port = V_NIL;
    const char *hash = (const char *)memchr(s, '#', rem_len);
    if (hash) {
      uz hpos = (uz)(hash - s);
      v_frag = mk_str_n(s + hpos + 1, rem_len - hpos - 1);
      rem_len = hpos;
    }
    cstr qptr = NULL; uz qlen = 0;
    const char *qm = (const char *)memchr(s, '?', rem_len);
    if (qm) {
      uz qpos = (uz)(qm - s);
      qptr = s + qpos + 1;
      qlen = rem_len - qpos - 1;
      v_query = mk_str_n(qptr, qlen);
      rem_len = qpos;
    }
    cstr cur = s;
    int has_sch = 0;
    for (uz i = 0; i + 2 < rem_len; i++) {
      if (cur[i] == ':' && cur[i + 1] == '/' && cur[i + 2] == '/') {
        int valid = (i > 0 && ((cur[0] >= 'A' && cur[0] <= 'Z') || (cur[0] >= 'a' && cur[0] <= 'z')));
        for (uz j = 1; valid && j < i; j++) {
          u8 c = (u8)cur[j];
          if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '.' || c == '-'))
            valid = 0;
        }
        if (valid) {
          char *sl = (char *)malloc(i + 1);
          FOR(j, i)
            sl[j] = (cur[j] >= 'A' && cur[j] <= 'Z') ? (char)(cur[j] + 32) : cur[j];
          sl[i] = '\0';
          v_sch = mk_str_n(sl, i);
          free(sl);
          cur += i + 3;
          rem_len -= i + 3;
          has_sch = 1;
        }
        break;
      }
    }
    Val *v_path;
    if (has_sch) {
      const char *sl = (const char *)memchr(cur, '/', rem_len);
      uz alen = sl ? (uz)(sl - cur) : rem_len;
      v_path = sl ? mk_str_n(sl, rem_len - alen) : mks("");
      cstr hp = cur;
      uz hplen = alen;
      /* Last '@' separates userinfo */
      for (uz i = alen; i > 0; i--) {
        if (cur[i - 1] == '@') {
          v_ui = mk_str_n(cur, i - 1);
          hp = cur + i;
          hplen = alen - i;
          break;
        }
      }
      if (hplen > 0 && hp[0] == '[') {
        const char *rb = (const char *)memchr(hp + 1, ']', hplen - 1);
        if (!rb) RERR("url/parse: unclosed IPv6 bracket");
        uz host_len = (uz)(rb - (hp + 1));
        if (host_len > 0) v_host = mk_str_n(hp + 1, host_len);
        cstr after = rb + 1;
        uz al = hplen - (uz)(after - hp);
        if (al > 0) {
          if (after[0] != ':') RERR("url/parse: invalid authority");
          if (al > 1) {
            for (uz j = 1; j < al; j++)
              if (after[j] < '0' || after[j] > '9') RERR("url/parse: invalid port");
            i64 pv = 0;
            if (!parse_int_exact(after + 1, al - 1, &pv) || pv < 0 || pv > 65535)
              RERR("url/parse: invalid port");
            v_port = mki(pv);
          }
        }
      } else {
        cstr colon = NULL;
        for (uz i = hplen; i > 0; i--) {
          if (hp[i - 1] == ':') { colon = hp + i - 1; break; }
        }
        if (colon) {
          uz host_len = (uz)(colon - hp);
          if (host_len > 0) v_host = mk_str_n(hp, host_len);
          uz plen = hplen - host_len - 1;
          if (plen > 0) {
            FOR(j, plen)
              if (colon[1 + j] < '0' || colon[1 + j] > '9') RERR("url/parse: invalid port");
            i64 pv = 0;
            if (!parse_int_exact(colon + 1, plen, &pv) || pv < 0 || pv > 65535)
              RERR("url/parse: invalid port");
            v_port = mki(pv);
          }
        } else if (hplen > 0) {
          v_host = mk_str_n(hp, hplen);
        }
      }
    } else {
      v_path = mk_str_n(cur, rem_len);
    }
    Val *pm = url_query_parse_c(qptr, qlen, "url/parse");
    CHK_ERR();
    Val *res = mkm();
    mput(res, "scheme", v_sch);
    mput(res, "userinfo", v_ui);
    mput(res, "host", v_host);
    mput(res, "port", v_port);
    mput(res, "path", v_path);
    mput(res, "query", v_query);
    mput(res, "fragment", v_frag);
    mput(res, "params", pm);
    return res;
  }
  FN("url/query-parse") {
    REQ1(T_STR);
    cstr s = A0S; uz l = A0SL;
    if (l > 0 && s[0] == '?') { s++; l--; }
    return url_query_parse_c(s, l, "url/query-parse");
  }
  FN("url/query-encode") {
    REQ1(T_MAP);
    uz n = A0M.len;
    KvPairC *arr = n ? (KvPairC *)malloc(n * sizeof(KvPairC)) : NULL;
    FOR(i, n) {
      arr[i].k = A0M.keys[i];
      arr[i].v = A0M.vals[i];
    }
    if (n > 1) qsort(arr, n, sizeof(KvPairC), cmp_kv_pair_c);
    SB(sb);
    FOR(i, n) {
      if (i > 0) sb_c(&sb, '&');
      url_encode_c(arr[i].k, strlen(arr[i].k), &sb);
      sb_c(&sb, '=');
      char *vs = v2s(arr[i].v, 0);
      if (g_err) { free(vs); free(arr); free(sb.data); return V_NIL; }
      url_encode_c(vs, strlen(vs), &sb);
      free(vs);
    }
    free(arr);
    return sb_to_val(&sb);
  }

  /* CSV / JSONL / INI */
  FN("csv/parse") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    char delim = ',';
    if (argc == 2) {
      EXP_T(1, T_STR);
      if (A1SL != 1 || A1S[0] == '"' ||
        A1S[0] == '\n' || A1S[0] == '\r')
        RERR("csv/parse: delimiter must be a single character (not quote or newline)");
      delim = A1S[0];
    }
    return csv_parse_c(A0S, A0SL, delim);
  }
  FN("csv/encode") {
    CHK_AC(1, 2); EXP_T(0, T_LIST);
    char delim = ',';
    if (argc == 2) {
      EXP_T(1, T_STR);
      if (A1SL != 1 || A1S[0] == '"' ||
        A1S[0] == '\n' || A1S[0] == '\r')
        RERR("csv/encode: delimiter must be a single character (not quote or newline)");
      delim = A1S[0];
    }
    SB(out);
    FOR(r, A0L.len) {
      Val *row = A0L.items[r];
      if (!expect_t("csv/encode row", row, T_LIST)) { free(out.data); return V_NIL; }
      if (r > 0) sb_c(&out, '\n');
      FOR(c, LL(row)) {
        if (c > 0) sb_c(&out, delim);
        char *fs = v2s(LI(row, c), 0);
        if (g_err) { free(fs); free(out.data); return V_NIL; }
        uz fl = strlen(fs);
        int needq = (LL(row) == 1 && fl == 0) ? 1 : 0;
        FOR(i, fl)
          if (fs[i] == delim || fs[i] == '"' || fs[i] == '\n' || fs[i] == '\r') { needq = 1; break; }
        if (needq) {
          sb_c(&out, '"');
          FOR(i, fl) {
            if (fs[i] == '"') sb_s(&out, "\"\"");
            else sb_c(&out, fs[i]);
          }
          sb_c(&out, '"');
        } else {
          sb_n(&out, fs, fl);
        }
        free(fs);
      }
    }
    return sb_to_val(&out);
  }
  FN("jsonl/parse") {
    REQ1(T_STR);
    cstr s = A0S;
    uz len = A0SL, pos = 0, lno = 0;
    Val *out = mkl();
    while (pos < len) {
      lno++;
      uz st = pos;
      while (pos < len && s[pos] != '\n') pos++;
      uz ed = pos;
      if (pos < len && s[pos] == '\n') pos++;
      if (ed > st && s[ed - 1] == '\r') ed--;
      while (st < ed && (s[st] == ' ' || s[st] == '\t' || s[st] == '\r')) st++;
      while (ed > st && (s[ed - 1] == ' ' || s[ed - 1] == '\t' || s[ed - 1] == '\r')) ed--;
      if (st == ed) continue;
      Val *v = json_parse_str(s + st, ed - st);
      if (g_err) {
        char *prev = g_err_msg ? xstrdup(g_err_msg) : xstrdup("parse error");
        g_err = 0; free(g_err_msg); g_err_msg = NULL;
        Val *e = rerr("jsonl/parse (line %zu): %s", lno, prev);
        free(prev);
        return e;
      }
      lpush(out, v);
    }
    return out;
  }
  FN("jsonl/encode") {
    REQ1(T_LIST);
    SB(out);
    FOR(i, A0L.len) {
      if (i > 0) sb_c(&out, '\n');
      char *j = val_to_json(A0L.items[i]);
      if (!j) { free(out.data); return V_NIL; }
      sb_s(&out, j);
      free(j);
    }
    return sb_to_val(&out);
  }
  FN("ini/parse") {
    REQ1(T_STR);
    return ini_parse_c(A0S, A0SL);
  }
  FN("ini/encode") {
    REQ1(T_MAP);
    Val *m = args[0];
    FOR(i, ML(m)) {
      if (MV(m, i)->type != T_MAP) RERR("ini/encode: section value must be a map");
    }
    SB(sb);
    for (int pass = 0; pass < 2; pass++) {
      FOR(i, ML(m)) {
        cstr sn = MK(m, i);
        uz slen = strlen(sn);
        if (pass == 0 && slen != 0) continue;
        if (pass == 1 && slen == 0) continue;
        if (slen > 0) {
          if (sn[0] == ' ' || sn[0] == '\t' || sn[slen - 1] == ' ' || sn[slen - 1] == '\t' ||
            memchr(sn, '\n', slen) || memchr(sn, '\r', slen)) {
            free(sb.data); RERR("ini/encode: invalid section name");
          }
          if (sb.len > 0) sb_s(&sb, "\n\n");
          sb_c(&sb, '['); sb_n(&sb, sn, slen); sb_c(&sb, ']');
        }
        Val *sm = MV(m, i);
        FOR(j, ML(sm)) {
          cstr k = MK(sm, j);
          uz klen = strlen(k);
          if (klen == 0 || k[0] == '#' || k[0] == ';' || k[0] == '[' ||
            k[0] == ' ' || k[0] == '\t' || k[klen - 1] == ' ' || k[klen - 1] == '\t' ||
            memchr(k, '=', klen) || memchr(k, '\n', klen) || memchr(k, '\r', klen)) {
            free(sb.data); RERR("ini/encode: invalid key");
          }
          char *vs = v2s(MV(sm, j), 0);
          if (g_err) { free(vs); free(sb.data); return V_NIL; }
          uz vlen = strlen(vs);
          if (memchr(vs, '\n', vlen) || memchr(vs, '\r', vlen)) {
            free(vs); free(sb.data); RERR("ini/encode: multiline value not supported");
          }
          int q = 0;
          if (vlen > 0 && (vs[0] == ' ' || vs[0] == '\t' || vs[vlen - 1] == ' ' || vs[vlen - 1] == '\t')) q = 1;
          else if (vlen >= 2 && ((vs[0] == '"' && vs[vlen - 1] == '"') || (vs[0] == '\'' && vs[vlen - 1] == '\''))) q = 1;
          if (sb.len > 0) sb_c(&sb, '\n');
          sb_n(&sb, k, klen);
          if (vlen == 0) { sb_s(&sb, " ="); }
          else if (q) { sb_s(&sb, " = \""); sb_n(&sb, vs, vlen); sb_c(&sb, '"'); }
          else { sb_s(&sb, " = "); sb_n(&sb, vs, vlen); }
          free(vs);
        }
      }
    }
    return sb_to_val(&sb);
  }
  if (IS("bytes/pack-be") || IS("bytes/pack-le")) {
    REQ2(T_INT, T_INT);
    i64 w = A1I;
    if (w < 1 || w > 8) RERR("%s: width must be 1..8", name);
    int is_be = (name[11] == 'b');
    u64 u = (u64)A0I;
    Val *out = mkl();
    for (i64 k = 0; k < w; k++) {
      i64 i = is_be ? (w - 1 - k) : k;
      lpush(out, mki((i64)((u >> (unsigned)(i * 8)) & 0xFFU)));
    }
    return out;
  }
  if (IS("bytes/unpack-be") || IS("bytes/unpack-le")) {
    REQ1(T_LIST);
    uz n = A0L.len;
    if (n < 1 || n > 8) RERR("%s: expected 1..8 bytes", name);
    int is_be = (name[13] == 'b');
    u64 acc = 0;
    FOR(i, n) {
      Val *el = A0L.items[i];
      if (!expect_t(name, el, T_INT)) return V_NIL;
      if (el->u.i < 0 || el->u.i > 255) RERR("%s: byte value out of range (0..255)", name);
      if (is_be) acc = (acc << 8) | (u64)el->u.i;
      else acc |= ((u64)el->u.i << (unsigned)(i * 8));
    }
    if (acc <= (u64)LLONG_MAX) return mki((i64)acc);
    return mki(-(i64)(~acc) - 1LL);
  }

  /* Diff, Paths, Slug, Math, sys/which */
  FN("diff/lines") {
    REQ2(T_STR, T_STR);
    return diff_lines_c(A0S, A0SL, A1S, A1SL);
  }
  if (IS("path/ext") || IS("path/stem")) {
    REQ1(T_STR);
    int is_ext = (IS("path/ext"));
    char *base = path_basename_only_c(A0S, A0SL);
    uz blen = strlen(base);
    Val *res;
    if (blen == 0 || STREQ(base, ".") || STREQ(base, "..")) {
      res = is_ext ? mks("") : mks(base);
    } else {
      cstr dot = strrchr(base, '.');
      if (!dot || dot == base) {
        res = is_ext ? mks("") : mks(base);
      } else {
        res = is_ext ? mks(dot) : mk_str_n(base, (uz)(dot - base));
      }
    }
    free(base);
    return res;
  }
  FN("path/norm") {
    REQ1(T_STR);
    return path_norm_c(A0S, A0SL);
  }
  FN("path/abs?") {
    REQ1(T_STR);
    int is_abs = (A0SL >= 1 && A0S[0] == '/') ||
                 (A0SL >= 3 && ((A0S[0] >= 'A' && A0S[0] <= 'Z') || (A0S[0] >= 'a' && A0S[0] <= 'z')) &&
                  A0S[1] == ':' && (A0S[2] == '/' || A0S[2] == '\\'));
    return mk_bool(is_abs);
  }
  FN("path/abs") {
    REQ1(T_STR);
    int is_abs = (A0SL >= 1 && A0S[0] == '/') ||
                 (A0SL >= 3 && ((A0S[0] >= 'A' && A0S[0] <= 'Z') || (A0S[0] >= 'a' && A0S[0] <= 'z')) &&
                  A0S[1] == ':' && (A0S[2] == '/' || A0S[2] == '\\'));
    if (is_abs) return path_norm_c(A0S, A0SL);
    char cw[PATH_MAX];
    if (!getcwd(cw, sizeof(cw))) RERR("path/abs: getcwd failed");
    SB(sb);
    sb_s(&sb, cw);
    if (A0SL > 0) {
      if (sb.len > 0 && sb.data[sb.len - 1] != '/') sb_c(&sb, '/');
      sb_n(&sb, A0S, A0SL);
    }
    Val *res = path_norm_c(sb.data, sb.len);
    free(sb.data);
    return res;
  }
  FN("path/rel") {
    REQ2(T_STR, T_STR);
    Val *vb = path_norm_c(A0S, A0SL), *vt = path_norm_c(A1S, A1SL);
    cstr nb = SS(vb), nt = SS(vt);
    uz nbl = SL(vb), ntl = SL(vt);
    int bdrv = (nbl >= 3 && ((nb[0] >= 'A' && nb[0] <= 'Z') || (nb[0] >= 'a' && nb[0] <= 'z')) && nb[1] == ':' && nb[2] == '/');
    int tdrv = (ntl >= 3 && ((nt[0] >= 'A' && nt[0] <= 'Z') || (nt[0] >= 'a' && nt[0] <= 'z')) && nt[1] == ':' && nt[2] == '/');
    int ba = bdrv || (nbl > 0 && nb[0] == '/');
    int ta = tdrv || (ntl > 0 && nt[0] == '/');
    if (ba != ta) RERR("path/rel: cannot mix absolute and relative paths");
    if (bdrv != tdrv) RERR("path/rel: cannot compute relative path across different roots");
    if (bdrv && tdrv) {
      char bd = (nb[0] >= 'a' && nb[0] <= 'z') ? (char)(nb[0] - 32) : nb[0];
      char td = (nt[0] >= 'a' && nt[0] <= 'z') ? (char)(nt[0] - 32) : nt[0];
      if (bd != td) RERR("path/rel: cannot compute relative path across different roots");
    }
    Val *bc = mkl(), *tc = mkl();
    if (!(nbl == 1 && (nb[0] == '/' || nb[0] == '.')) && !(bdrv && nbl == 3)) {
      uz p = bdrv ? 3 : (ba ? 1 : 0);
      while (p < nbl) {
        uz q = p; while (q < nbl && nb[q] != '/') q++;
        lpush(bc, mk_str_n(nb + p, q - p));
        p = q < nbl ? q + 1 : nbl;
      }
    }
    if (!(ntl == 1 && (nt[0] == '/' || nt[0] == '.')) && !(tdrv && ntl == 3)) {
      uz p = tdrv ? 3 : (ta ? 1 : 0);
      while (p < ntl) {
        uz q = p; while (q < ntl && nt[q] != '/') q++;
        lpush(tc, mk_str_n(nt + p, q - p));
        p = q < ntl ? q + 1 : ntl;
      }
    }
    uz bn = LL(bc), tn = LL(tc), k = 0;
    while (k < bn && k < tn && SL(LI(bc, k)) == SL(LI(tc, k)) &&
      memcmp(SS(LI(bc, k)), SS(LI(tc, k)), SL(LI(bc, k))) == 0) k++;
    if (k < bn && STREQ(SS(LI(bc, k)), ".."))
      RERR("path/rel: cannot compute relative path from parent '..'");
    SB(out);
    for (uz i = k; i < bn; i++) {
      if (out.len > 0) sb_c(&out, '/');
      sb_s(&out, "..");
    }
    for (uz i = k; i < tn; i++) {
      if (out.len > 0) sb_c(&out, '/');
      sb_n(&out, SS(LI(tc, i)), SL(LI(tc, i)));
    }
    if (out.len == 0) sb_c(&out, '.');
    return sb_to_val(&out);
  }
  FN("str/slugify") {
    REQ1(T_STR);
    SB(sb);
    int dash = 0;
    FOR(i, A0SL) {
      u8 c = (u8)A0S[i];
      if (c >= 'A' && c <= 'Z') c = (u8)(c + 32);
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        if (dash && sb.len > 0) sb_c(&sb, '-');
        dash = 0;
        sb_c(&sb, (char)c);
      } else {
        dash = 1;
      }
    }
    return sb_to_val(&sb);
  }
  FN("math/abs") {
    REQ1(T_INT);
    if (A0I == LLONG_MIN) RERR("math/abs: integer overflow");
    return mki(A0I < 0 ? -A0I : A0I);
  }
  FN("math/sign") {
    REQ1(T_INT);
    return mki(A0I < 0 ? -1 : (A0I > 0 ? 1 : 0));
  }
  FN("math/isqrt") {
    REQ1(T_INT);
    if (A0I < 0) RERR("math/isqrt: negative integer");
    u64 rem = (u64)A0I, res = 0, bit = UINT64_C(1) << 62;
    while (bit > rem) bit >>= 2;
    while (bit != 0) {
      if (rem >= res + bit) { rem -= res + bit; res = (res >> 1) + bit; }
      else { res >>= 1; }
      bit >>= 2;
    }
    return mki((i64)res);
  }
  FN("math/log2") {
    REQ1(T_INT);
    if (A0I <= 0) RERR("math/log2: expected positive integer");
    u64 n = (u64)A0I; int r = 0;
    while (n > 1u) { n >>= 1; r++; }
    return mki(r);
  }
  FN("math/clamp") {
    if (!check_argc(name, argc, 3, 3) || !expect_t(name, args[0], T_INT) ||
      !expect_t(name, args[1], T_INT) || !expect_t(name, args[2], T_INT)) return V_NIL;
    i64 n = A0I, lo = A1I, hi = args[2]->u.i;
    if (lo > hi) RERR("math/clamp: lo must be <= hi");
    if (n < lo) return mki(lo);
    if (n > hi) return mki(hi);
    return mki(n);
  }
  FN("math/pow") {
    REQ2(T_INT, T_INT);
    if (A1I < 0) RERR("math/pow: negative exponent not supported");
    u64 b = (u64)A0I, res = 1;
    u64 e = (u64)A1I;
    while (e > 0) {
      if (e & 1u) res *= b;
      e >>= 1;
      if (e > 0) b *= b;
    }
    return mki((i64)res);
  }
  FN("sys/which") {
    REQ_CAP1("fs-read", T_STR);
    cstr cmd = A0S;
    uz clen = A0SL;
    if (clen == 0) return V_NIL;
    struct stat st;
    if (strchr(cmd, '/')) {
      if (!require_fs_root_c(cmd, 1)) return V_NIL;
      if (stat(cmd, &st) == 0 && S_ISREG(st.st_mode) && access(cmd, X_OK) == 0)
        return mks(cmd);
      return V_NIL;
    }
    cstr path = getenv("PATH");
    if (!path || !*path) return V_NIL;
    cstr p = path;
    for (;;) {
      cstr colon = strchr(p, ':');
      uz dlen = colon ? (uz)(colon - p) : strlen(p);
      cstr dir = dlen ? p : ".";
      uz use_len = dlen ? dlen : 1;
      if (use_len > 1 && dir[use_len - 1] == '/') use_len--;
      SB(cand);
      if (!(use_len == 1 && dir[0] == '/')) sb_n(&cand, dir, use_len);
      sb_c(&cand, '/');
      sb_n(&cand, cmd, clen);
      int allowed = 1;
      if (g_fs_root) {
        if (!require_fs_root_c(cand.data, 1)) {
          g_err = 0; g_err_msg[0] = '\0'; g_err_trace_len = 0;
          allowed = 0;
        }
      }
      if (allowed && stat(cand.data, &st) == 0 && S_ISREG(st.st_mode) && access(cand.data, X_OK) == 0) {
        Val *v = mk_str_n(cand.data, cand.len);
        free(cand.data);
        return v;
      }
      free(cand.data);
      if (!colon) break;
      p = colon + 1;
    }
    return V_NIL;
  }
  FN("cmd/resolve") {
    REQ_CAP1("fs-read", T_STR);
    char pbuf[PATH_MAX + 128];
    cstr origin = NULL;
    if (!resolve_cmd_c(A0S, A0SL, pbuf, sizeof(pbuf), &origin, 1)) return V_NIL;
    Val *m = mkm();
    mput(m, "name", mk_str_n(A0S, A0SL));
    mputs(m, "path", pbuf);
    mputs(m, "origin", origin);
    return m;
  }
  FN("cmd/list") {
    if (!check_argc(name, argc, 0, 0) || !require_cap("fs-read")) return V_NIL;
    char dirs[3][PATH_MAX + 64];
    cstr origins[3];
    int nd = cmd_search_dirs_c(dirs, origins);
    Val *out = mkl();
    Val *seen = mkm();
    uz vm_cl = g_val_roots_len;
    gc_vroot_push(out);
    gc_vroot_push(seen);
    for (int i = 0; i < nd; i++) {
      DIR *d = opendir(dirs[i]);
      if (!d) continue;
      struct dirent *de;
      while ((de = readdir(d)) != NULL) {
        cstr fnm = de->d_name;
        uz fl = strlen(fnm);
        if (fl <= 6 || strcmp(fnm + fl - 6, ".shimu") != 0) continue;
        uz stem_len = fl - 6;
        if (!valid_cmd_name_c(fnm, stem_len)) continue;
        char stem[40];
        memcpy(stem, fnm, stem_len);
        stem[stem_len] = '\0';
        int already = 0;
        mget(seen, stem, &already);
        if (already) continue;
        char full[PATH_MAX + 128];
        struct stat st;
        int fn = snprintf(full, sizeof(full), "%s/%s", dirs[i], fnm);
        if (fn < 0 || (uz)fn >= sizeof(full)) continue;
        if (g_fs_root) {
          if (!require_fs_root_c(full, 1)) {
            g_err = 0; if (g_err_msg) g_err_msg[0] = '\0'; g_err_trace_len = 0;
            continue;
          }
        }
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        mput(seen, stem, V_TRUE);
        char desc[512];
        read_cmd_desc_c(full, desc, sizeof(desc));
        Val *rec = mkm();
        mputs(rec, "name", stem);
        mputs(rec, "path", full);
        mputs(rec, "origin", origins[i]);
        mputs(rec, "desc", desc);
        lpush(out, rec);
      }
      closedir(d);
    }
    if (LL(out) > 1) qsort(out->u.list.items, LL(out), sizeof(Val *), cmp_cmd_map_ptr_c);
    g_val_roots_len = vm_cl;
    return out;
  }

  return V_UNHANDLED;
}
