/* @doc-c-module C99 SHA-1, Base32, JWT, CIDR & Text | FIPS 180-4 SHA-1/HMAC-SHA1, Base32, Base64URL, JWT decode, IPv4 CIDR/IP math, .env codec, shell/HTML escaping, and Levenshtein distance. */
/* ---- Batch 5 Builtins: SHA-1, Base64URL, JWT Decode, Shell/HTML/Distance Strings, zip-map, Window/Transpose, Deep Merge ---- */

static u32 sha1_rotl(u32 x, unsigned n) {
  return (x << n) | (x >> (32 - n));
}

static void sha1_raw_c(const u8 *data, uz len, u8 out[20]) {
  u32 h0 = 0x67452301U, h1 = 0xefcdab89U, h2 = 0x98badcfeU, h3 = 0x10325476U, h4 = 0xc3d2e1f0U;
  uz padded = ((len + 9 + 63) / 64) * 64;
  u8 *buf = (u8 *)calloc(padded, 1);
  if (len > 0) memcpy(buf, data, len);
  buf[len] = 0x80;
  u64 bits = (u64)len * 8U;
  for (int i = 0; i < 8; i++) buf[padded - 1 - (uz)i] = (u8)((bits >> (i * 8)) & 0xffU);
  for (uz off = 0; off < padded; off += 64) {
    u32 w[80];
    for (int t = 0; t < 16; t++) {
      w[t] = ((u32)buf[off + (uz)t * 4] << 24) |
           ((u32)buf[off + (uz)t * 4 + 1] << 16) |
           ((u32)buf[off + (uz)t * 4 + 2] << 8) |
           ((u32)buf[off + (uz)t * 4 + 3]);
    }
    for (int t = 16; t < 80; t++)
      w[t] = sha1_rotl(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);
    u32 a = h0, b = h1, c = h2, d = h3, e = h4;
    for (int t = 0; t < 80; t++) {
      u32 f, k;
      if (t < 20)      { f = (b & c) | ((~b) & d); k = 0x5a827999U; }
      else if (t < 40) { f = b ^ c ^ d;            k = 0x6ed9eba1U; }
      else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcU; }
      else             { f = b ^ c ^ d;            k = 0xca62c1d6U; }
      u32 tmp = sha1_rotl(a, 5) + f + e + k + w[t];
      e = d; d = c; c = sha1_rotl(b, 30); b = a; a = tmp;
    }
    h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
  }
  free(buf);
  u32 hs[5] = { h0, h1, h2, h3, h4 };
  for (int i = 0; i < 5; i++) {
    out[i * 4]     = (u8)((hs[i] >> 24) & 0xffU);
    out[i * 4 + 1] = (u8)((hs[i] >> 16) & 0xffU);
    out[i * 4 + 2] = (u8)((hs[i] >> 8) & 0xffU);
    out[i * 4 + 3] = (u8)(hs[i] & 0xffU);
  }
}

static unsigned long long g_gensym_seq = 0;

static Val *fmt_ipv4_c(u32 v) {
  char b[16];
  snprintf(b, sizeof(b), "%u.%u.%u.%u", (v >> 24) & 255u, (v >> 16) & 255u, (v >> 8) & 255u, v & 255u);
  return mks(b);
}

static Val *b64_std_to_url_c(Val *bv) {
  SB(out);
  FOR(i, SL(bv)) {
    char c = SS(bv)[i];
    if (c == '+') sb_c(&out, '-');
    else if (c == '/') sb_c(&out, '_');
    else if (c != '=') sb_c(&out, c);
  }
  return sb_to_val(&out);
}

static u8 *b64url_decode_raw_c(cstr s, uz len, uz *out_len) {
  SB(std);
  int has_eq = 0;
  FOR(i, len) {
    u8 c = (u8)s[i];
    if (c == '+' || c == '/') { free(std.data); return NULL; }
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (c == '-') sb_c(&std, '+');
    else if (c == '_') sb_c(&std, '/');
    else {
      if (c == '=') has_eq = 1;
      sb_c(&std, (char)c);
    }
  }
  uz mod = std.len % 4;
  if (has_eq) {
    if (mod != 0) { free(std.data); return NULL; }
  } else {
    if (mod == 1) { free(std.data); return NULL; }
    if (mod == 2) sb_s(&std, "==");
    else if (mod == 3) sb_c(&std, '=');
  }
  u8 *raw = b64_decode_raw_c(std.data, std.len, out_len);
  free(std.data);
  return raw;
}

static char *b64url_decode_str_c(cstr s, uz len, uz *out_len, int *out_nul) {
  if (out_nul) *out_nul = 0;
  uz olen = 0;
  u8 *raw = b64url_decode_raw_c(s, len, &olen);
  if (!raw) return NULL;
  FOR(i, olen) {
    if (raw[i] == 0) { free(raw); if (out_nul) *out_nul = 1; return NULL; }
  }
  char *res = (char *)malloc(olen + 1);
  if (olen > 0) memcpy(res, raw, olen);
  res[olen] = '\0';
  free(raw);
  if (out_len) *out_len = olen;
  return res;
}

static Val *map_deep_merge_d(Val *m1, Val *m2, uz depth) {
  if (depth > 512 || g_eval_depth + g_sh_ex + depth >= 950) RERR("map/deep-merge: maximum nesting depth exceeded (limit: 512)");
  Val *res = mkm();
  FOR(i, ML(m1))
    mput(res, MK(m1, i), MV(m1, i));
  FOR(i, ML(m2)) {
    cstr k = MK(m2, i);
    Val *v2 = MV(m2, i);
    int f = 0;
    Val *v1 = mget(res, k, &f);
    if (f && v1->type == T_MAP && v2->type == T_MAP) {
      Val *sub = map_deep_merge_d(v1, v2, depth + 1);
      CHK_ERR();
      mput(res, k, sub);
    } else {
      mput(res, k, v2);
    }
  }
  return res;
}

static Val *map_deep_merge_c(Val *m1, Val *m2) {
  return map_deep_merge_d(m1, m2, 0);
}

static int parse_ipv4_u32_c(cstr s, uz len, u32 *out) {
  u32 v = 0;
  uz i = 0;
  for (int oc = 0; oc < 4; oc++) {
    uz st = i;
    while (i < len && s[i] != '.') i++;
    uz ol = i - st;
    if (ol == 0 || ol > 3 || (ol > 1 && s[st] == '0')) return 0;
    unsigned val = 0;
    FOR(k, ol) {
      if (s[st + k] < '0' || s[st + k] > '9') return 0;
      val = val * 10u + (unsigned)(s[st + k] - '0');
    }
    if (val > 255u) return 0;
    v = (v << 8) | val;
    if (oc < 3) { if (i >= len || s[i] != '.') return 0; i++; }
  }
  if (i != len) return 0;
  *out = v;
  return 1;
}

static Val *call_builtin_batch5(cstr name, Val **args, uz argc, Env *env) {
  (void)env;

  /* SHA-1, HMAC-SHA1, Radix Format, String Count/Const-Eq, Base64URL, JWT Decode */
  FN("hash/sha1") {
    REQ_BCAP("crypto-hash", T_STR);
    u8 dig[20];
    sha1_raw_c((const u8 *)A0S, A0SL, dig);
    char hex[41]; bytes_to_hex_c(dig, 20, hex);
    return mk_str_n(hex, 40);
  }
  FN("hash/hmac-sha1") {
    if (!check_argc(name, argc, 2, 2) || !req_bcap("crypto-hash") || !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR)) return V_NIL;
    return hmac_raw_c(sha1_raw_c, 20, args[0], args[1]);
  }
  if (IS("hash/sha256-bytes") || IS("hash/sha1-bytes")) {
    REQ_BCAP("crypto-hash", T_LIST);
    uz n = 0; u8 *buf = val_list_to_bytes_c(name, args[0], &n);
    if (!buf) return V_NIL;
    int is256 = (IS("hash/sha256-bytes"));
    u8 dig[32]; char hex[65];
    if (is256) sha256_raw_c(buf, n, dig); else sha1_raw_c(buf, n, dig);
    free(buf);
    uz dl = is256 ? 32 : 20;
    bytes_to_hex_c(dig, dl, hex);
    return mk_str_n(hex, dl * 2);
  }
  if (IS("hash/hmac-sha256-bytes") || IS("hash/hmac-sha1-bytes")) {
    if (!check_argc(name, argc, 2, 2) || !req_bcap("crypto-hash") || !expect_t(name, args[0], T_LIST) || !expect_t(name, args[1], T_LIST)) return V_NIL;
    uz kn = 0, mn = 0;
    u8 *kb = val_list_to_bytes_c(name, args[0], &kn);
    if (!kb) return V_NIL;
    u8 *mb = val_list_to_bytes_c(name, args[1], &mn);
    if (!mb) { free(kb); return V_NIL; }
    Val *v = (IS("hash/hmac-sha256-bytes"))
      ? hmac_buf_c(sha256_raw_c, 32, kb, kn, mb, mn)
      : hmac_buf_c(sha1_raw_c, 20, kb, kn, mb, mn);
    free(kb); free(mb);
    return v;
  }
  FN("b32/encode-bytes") {
    REQ1(T_LIST);
    uz n = 0; u8 *d = val_list_to_bytes_c(name, args[0], &n);
    if (!d) return V_NIL;
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    SB(sb);
    for (uz i = 0; i < n; i += 5) {
      unsigned b0 = d[i], b1 = i + 1 < n ? d[i + 1] : 0, b2 = i + 2 < n ? d[i + 2] : 0,
           b3 = i + 3 < n ? d[i + 3] : 0, b4 = i + 4 < n ? d[i + 4] : 0;
      sb_c(&sb, tbl[(b0 >> 3) & 31]);
      sb_c(&sb, tbl[((b0 & 7) << 2) | ((b1 >> 6) & 3)]);
      sb_c(&sb, i + 1 < n ? tbl[(b1 >> 1) & 31] : '=');
      sb_c(&sb, i + 1 < n ? tbl[((b1 & 1) << 4) | ((b2 >> 4) & 15)] : '=');
      sb_c(&sb, i + 2 < n ? tbl[((b2 & 15) << 1) | ((b3 >> 7) & 1)] : '=');
      sb_c(&sb, i + 3 < n ? tbl[(b3 >> 2) & 31] : '=');
      sb_c(&sb, i + 3 < n ? tbl[((b3 & 3) << 3) | ((b4 >> 5) & 7)] : '=');
      sb_c(&sb, i + 4 < n ? tbl[b4 & 31] : '=');
    }
    free(d);
    return sb_to_val(&sb);
  }
  FN("b32/decode-bytes") {
    REQ1(T_STR);
    cstr s = A0S; uz len = A0SL;
    unsigned int acc = 0; int bits = 0; uz dc = 0, pad = 0;
    Val *out = mkl();
    FOR(i, len) {
      u8 c = (u8)s[i];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
      if (c == '=') { pad++; continue; }
      if (pad > 0) RERR("b32/decode-bytes: invalid base32 input");
      int v = (c >= 'A' && c <= 'Z') ? (c - 'A') :
          (c >= 'a' && c <= 'z') ? (c - 'a') :
          (c >= '2' && c <= '7') ? (c - '2' + 26) : -1;
      if (v < 0) RERR("b32/decode-bytes: invalid base32 input");
      dc++; acc = (acc << 5) | (unsigned int)v; bits += 5;
      if (bits >= 8) { bits -= 8; lpush(out, mki((i64)((acc >> bits) & 0xffu))); }
    }
    if ((pad > 0 && (pad > 6 || (dc + pad) % 8 != 0)) ||
      bits >= 5 || (bits > 0 && (acc & ((1u << bits) - 1u)) != 0))
      RERR("b32/decode-bytes: invalid base32 input");
    return out;
  }
  FN("int/format") {
    if (!check_argc(name, argc, 2, 2) || !expect_t(name, args[0], T_INT) || !expect_t("int/format radix", args[1], T_INT)) return V_NIL;
    i64 n = A0I, r = A1I;
    if (r < 2 || r > 36) RERR("int/format: radix must be between 2 and 36");
    if (n == 0) return mks("0");
    static const char digs[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    char buf[72]; uz pos = sizeof(buf);
    u64 u = (n < 0) ? ((u64)(-(n + 1)) + 1u) : (u64)n;
    u64 base = (u64)r;
    while (u > 0) { buf[--pos] = digs[u % base]; u /= base; }
    if (n < 0) buf[--pos] = '-';
    return mk_str_n(buf + pos, sizeof(buf) - pos);
  }
  FN("str/count") {
    REQ2(T_STR, T_STR);
    const char *s = A0S, *sub = A1S;
    uz slen = A0SL, sublen = A1SL;
    if (sublen == 0) return mki((i64)(slen + 1));
    i64 cnt = 0;
    cstr p = s;
    while ((p = strstr(p, sub)) != NULL) { cnt++; p += sublen; }
    return mki(cnt);
  }
  FN("str/const-eq?") {
    REQ2(T_STR, T_STR);
    const u8 *a = (const u8 *)A0S;
    const u8 *b = (const u8 *)A1S;
    uz la = A0SL, lb = A1SL;
    volatile u8 diff = (la != lb) ? 1u : 0u;
    FOR(i, la) diff |= (u8)(a[i] ^ (i < lb ? b[i] : 0u));
    return mk_bool(diff == 0u);
  }
  FN("bytes/const-eq?") {
    REQ2(T_LIST, T_LIST);
    uz la = 0, lb = 0;
    u8 *a = val_list_to_bytes_c("bytes/const-eq?", args[0], &la);
    if (!a) return V_NIL;
    u8 *b = val_list_to_bytes_c("bytes/const-eq?", args[1], &lb);
    if (!b) { free(a); return V_NIL; }
    volatile u8 diff = (la != lb) ? 1u : 0u;
    FOR(i, la) diff |= (u8)(a[i] ^ (i < lb ? b[i] : 0u));
    free(a);
    free(b);
    return mk_bool(diff == 0u);
  }
  FN("b64/url-encode") {
    REQ_BCAP("base64", T_STR);
    return b64_std_to_url_c(b64_encode_raw_c((const u8 *)A0S, A0SL));
  }
  FN("b64/url-decode") {
    REQ_BCAP("base64", T_STR);
    uz olen = 0;
    int had_nul = 0;
    char *dec = b64url_decode_str_c(A0S, A0SL, &olen, &had_nul);
    if (!dec) {
      if (had_nul) RERR("b64/url-decode: NUL byte not allowed in str");
      RERR("b64/url-decode: invalid base64url input");
    }
    Val *v = mk_str_n(dec, olen); free(dec); return v;
  }
  if (IS("b64/encode-bytes") || IS("b64/url-encode-bytes")) {
    REQ_BCAP("base64", T_LIST);
    uz n = 0;
    u8 *buf = val_list_to_bytes_c(name, args[0], &n);
    if (!buf) return V_NIL;
    Val *v = b64_encode_raw_c(buf, n); free(buf);
    return (name[4] == 'u') ? b64_std_to_url_c(v) : v;
  }
  if (IS("b64/decode-bytes") || IS("b64/url-decode-bytes")) {
    REQ_BCAP("base64", T_STR);
    int is_url = (name[4] == 'u');
    uz olen = 0;
    u8 *raw = is_url
      ? b64url_decode_raw_c(A0S, A0SL, &olen)
      : b64_decode_raw_c(A0S, A0SL, &olen);
    if (!raw) RERR("%s: invalid %s input", name, is_url ? "base64url" : "base64");
    Val *out = bytes_to_val_list_c(raw, olen); free(raw); return out;
  }
  FN("gensym") {
    CHK_AC(0, 1);
    cstr pfx = "G";
    if (argc == 1) {
      EXP_T(0, T_STR);
      if (A0SL > 0) {
        FOR(i, A0SL) {
          char ch = A0S[i];
          if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' ||
            ch == '(' || ch == ')' || ch == '"' || ch == '\'' ||
            ch == ';' || ch == '`' || ch == ',') {
            RERR("gensym: invalid prefix '%s'", A0S);
          }
        }
        pfx = A0S;
      }
    }
    g_gensym_seq++;
    char nbuf[32];
    snprintf(nbuf, sizeof(nbuf), "__%llu", g_gensym_seq);
    SB(sb);
    sb_s(&sb, pfx); sb_s(&sb, nbuf);
    Val *sym = mk_sym(sb.data);
    free(sb.data);
    return sym;
  }
  FN("jwt/decode") {
    REQ1(T_STR);
    cstr s = A0S;
    cstr d1 = strchr(s, '.');
    cstr d2 = d1 ? strchr(d1 + 1, '.') : NULL;
    if (!d1 || !d2 || strchr(d2 + 1, '.') != NULL)
      RERR("jwt/decode: expected 3 dot-separated segments");
    uz l1 = (uz)(d1 - s), l2 = (uz)(d2 - (d1 + 1)), l3 = strlen(d2 + 1);
    if (l1 == 0 || l2 == 0) RERR("jwt/decode: empty header or payload segment");
    /* Strict RFC 7515/7519 unpadded base64url segment validation (no whitespace, no '=') */
    FOR(k, l1) { u8 c = (u8)s[k]; if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) RERR("jwt/decode: invalid header base64url"); }
    FOR(k, l2) { u8 c = (u8)d1[1 + k]; if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) RERR("jwt/decode: invalid payload base64url"); }
    FOR(k, l3) { u8 c = (u8)d2[1 + k]; if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) RERR("jwt/decode: invalid signature base64url"); }
    uz hlen = 0, plen = 0;
    char *hj = b64url_decode_str_c(s, l1, &hlen, NULL);
    if (!hj) RERR("jwt/decode: invalid header base64url");
    Val *hv = json_parse_str(hj, hlen);
    free(hj);
    if (g_err) { g_err = 0; free(g_err_msg); g_err_msg = NULL; RERR("jwt/decode: invalid header JSON"); }
    if (hv->type != T_MAP) RERR("jwt/decode: header must be JSON object");
    char *pj = b64url_decode_str_c(d1 + 1, l2, &plen, NULL);
    if (!pj) RERR("jwt/decode: invalid payload base64url");
    Val *pv = json_parse_str(pj, plen);
    free(pj);
    if (g_err) { g_err = 0; free(g_err_msg); g_err_msg = NULL; RERR("jwt/decode: invalid payload JSON"); }
    if (pv->type != T_MAP) RERR("jwt/decode: payload must be JSON object");
    Val *m = mkm();
    mput(m, "header", hv);
    mput(m, "payload", pv);
    mputs(m, "signature", d2 + 1);
    return m;
  }

  /* String & Shell Ergonomics */
  FN("str/shell-quote") {
    REQ1(T_STR);
    SB(out);
    sb_c(&out, '\'');
    FOR(i, A0SL) {
      char c = A0S[i];
      if (c == '\'') sb_s(&out, "'\\''");
      else sb_c(&out, c);
    }
    sb_c(&out, '\'');
    return sb_to_val(&out);
  }
  FN("str/html-escape") {
    REQ1(T_STR);
    SB(out);
    FOR(i, A0SL) {
      char c = A0S[i];
      if (c == '&') sb_s(&out, "&amp;");
      else if (c == '<') sb_s(&out, "&lt;");
      else if (c == '>') sb_s(&out, "&gt;");
      else if (c == '"') sb_s(&out, "&quot;");
      else if (c == '\'') sb_s(&out, "&#39;");
      else sb_c(&out, c);
    }
    return sb_to_val(&out);
  }
  FN("str/html-unescape") {
    REQ1(T_STR);
    cstr s = A0S; uz n = A0SL;
    SB(out);
    for (uz i = 0; i < n; ) {
      if (s[i] == '&') {
        uz semi = i + 1;
        while (semi < n && s[semi] != ';' &&
             ((s[semi] >= '0' && s[semi] <= '9') || (s[semi] >= 'a' && s[semi] <= 'z') ||
            (s[semi] >= 'A' && s[semi] <= 'Z') || (semi == i + 1 && s[semi] == '#'))) semi++;
        if (semi < n && s[semi] == ';') {
          cstr e = s + i + 1;
          uz el = semi - (i + 1);
          int ok = 0;
          if (el == 3 && memcmp(e, "amp", 3) == 0) { sb_c(&out, '&'); ok = 1; }
          else if (el == 2 && memcmp(e, "lt", 2) == 0) { sb_c(&out, '<'); ok = 1; }
          else if (el == 2 && memcmp(e, "gt", 2) == 0) { sb_c(&out, '>'); ok = 1; }
          else if (el == 4 && memcmp(e, "quot", 4) == 0) { sb_c(&out, '"'); ok = 1; }
          else if (el == 4 && memcmp(e, "apos", 4) == 0) { sb_c(&out, '\''); ok = 1; }
          else if (el >= 2 && e[0] == '#') {
            int is_x = (e[1] == 'x' || e[1] == 'X');
            uz p = is_x ? 2 : 1;
            if (p < el) {
              unsigned long cp = 0;
              int valid = 1;
              for (; p < el; p++) {
                u8 ch = (u8)e[p];
                int d = is_x ? hex_nib_c(ch) : ((ch >= '0' && ch <= '9') ? (int)(ch - '0') : -1);
                if (d < 0) { valid = 0; break; }
                if (cp <= 0x10FFFFUL) cp = cp * (is_x ? 16UL : 10UL) + (unsigned long)d;
              }
              if (valid && cp >= 1UL && cp <= 0x10FFFFUL && !(cp >= 0xD800UL && cp <= 0xDFFFUL)) {
                sb_push_utf8(&out, (unsigned int)cp);
                ok = 1;
              }
            }
          }
          if (ok) { i = semi + 1; continue; }
        }
      }
      sb_c(&out, s[i++]);
    }
    return sb_to_val(&out);
  }
  FN("str/escape-regex") {
    REQ1(T_STR);
    SB(out);
    FOR(i, A0SL) {
      char c = A0S[i];
      if (strchr(".^$*+?()[]{}|\\", c) != NULL) sb_c(&out, '\\');
      sb_c(&out, c);
    }
    return sb_to_val(&out);
  }
  if (IS("str/snake-case") || IS("str/kebab-case") || IS("str/camel-case") || IS("str/pascal-case")) {
    REQ1(T_STR);
    char mode = name[4]; /* 's', 'k', 'c', 'p' */
    cstr s = A0S; uz n = A0SL;
    SB(out);
    int pcls = 0, w = 0, in = 0; /* 0:sep, 1:U, 2:L, 3:D */
    FOR(i, n) {
      u8 ch = (u8)s[i];
      int cls = (ch >= 'A' && ch <= 'Z') ? 1 : (ch >= 'a' && ch <= 'z') ? 2 : (ch >= '0' && ch <= '9') ? 3 : 0;
      if (cls == 0) { if (in) { in = 0; w++; } pcls = 0; continue; }
      if (in && cls == 1) {
        int nlo = (i + 1 < n && (u8)s[i + 1] >= 'a' && (u8)s[i + 1] <= 'z');
        if (pcls == 2 || pcls == 3 || (pcls == 1 && nlo)) { w++; in = 0; }
      }
      if (!in) {
        if (w > 0 && mode != 'c' && mode != 'p') sb_c(&out, mode == 's' ? '_' : '-');
        if (mode == 'p' || (mode == 'c' && w > 0)) sb_c(&out, (char)((ch >= 'a' && ch <= 'z') ? (ch - 32) : ch));
        else sb_c(&out, (char)((ch >= 'A' && ch <= 'Z') ? (ch + 32) : ch));
        in = 1;
      } else {
        sb_c(&out, (char)((ch >= 'A' && ch <= 'Z') ? (ch + 32) : ch));
      }
      pcls = cls;
    }
    return sb_to_val(&out);
  }
  if (IS("str/common-prefix") || IS("str/common-suffix")) {
    int is_sfx = (name[11] == 's');
    REQ1(T_LIST);
    uz n = A0L.len;
    if (n == 0) return mks("");
    FOR(i, n) if (!expect_t(name, A0L.items[i], T_STR)) return V_NIL;
    cstr p = SS(A0L.items[0]);
    uz p0len = SL(A0L.items[0]), plen = p0len;
    for (uz i = 1; i < n && plen > 0; i++) {
      cstr s = SS(A0L.items[i]);
      uz slen = SL(A0L.items[i]);
      if (slen < plen) plen = slen;
      uz k = 0;
      if (is_sfx) {
        while (k < plen && p[p0len - 1 - k] == s[slen - 1 - k]) k++;
      } else {
        while (k < plen && p[k] == s[k]) k++;
      }
      plen = k;
    }
    return mk_str_n(is_sfx ? (p + p0len - plen) : p, plen);
  }
  if (IS("net/ip-to-int") || IS("net/ip-valid?")) {
    REQ1(T_STR);
    u32 v = 0;
    int ok = parse_ipv4_u32_c(A0S, A0SL, &v);
    if (name[7] == 'v') return mk_bool(ok);
    if (!ok) RERR("net/ip-to-int: invalid IPv4 address '%s'", A0S);
    return mki((i64)(u64)v);
  }
  FN("net/int-to-ip") {
    REQ1(T_INT);
    if (A0I < 0 || A0I > 4294967295LL)
      RERR("net/int-to-ip: integer out of IPv4 range (0..4294967295)");
    return fmt_ipv4_c((u32)(u64)A0I);
  }
  if (IS("net/cidr-contains?") || IS("net/cidr-info") || IS("net/cidr-overlap?")) {
    int is_info = (name[9] == 'i'), is_ov = (name[9] == 'o');
    if (is_info) { REQ1(T_STR); } else { REQ2(T_STR, T_STR); }
    u32 nv[2] = {0, 0}; unsigned pfx[2] = {0, 0};
    int nc = is_ov ? 2 : 1;
    for (int ci = 0; ci < nc; ci++) {
      cstr cs = SS(args[ci]);
      cstr sl = strchr(cs, '/');
      if (!sl || strchr(sl + 1, '/')) RERR("%s: invalid CIDR '%s'", name, cs);
      cstr ps = sl + 1; uz pl = strlen(ps);
      if (pl == 0 || pl > 2 || (pl > 1 && ps[0] == '0')) RERR("%s: invalid prefix length '%s'", name, ps);
      unsigned p = 0;
      FOR(k, pl) {
        if (ps[k] < '0' || ps[k] > '9') RERR("%s: invalid prefix length '%s'", name, ps);
        p = p * 10u + (unsigned)(ps[k] - '0');
      }
      if (p > 32u) RERR("%s: invalid prefix length '%s'", name, ps);
      if (!parse_ipv4_u32_c(cs, (uz)(sl - cs), &nv[ci]))
        RERR("%s: invalid IPv4 address '%.*s'", name, (int)(sl - cs), cs);
      pfx[ci] = p;
    }
    if (is_ov) {
      unsigned mp = pfx[0] < pfx[1] ? pfx[0] : pfx[1];
      u32 mask = (mp == 0u) ? 0u : (0xffffffffu << (32u - mp));
      return mk_bool((nv[0] & mask) == (nv[1] & mask));
    }
    u32 mask = (pfx[0] == 0u) ? 0u : (0xffffffffu << (32u - pfx[0]));
    if (is_info) {
      u32 n0 = nv[0] & mask, bc = n0 | (~mask);
      Val *m = mkm();
      mput(m, "network", fmt_ipv4_c(n0));
      mput(m, "broadcast", fmt_ipv4_c(bc));
      mput(m, "mask", fmt_ipv4_c(mask));
      mputi(m, "prefix", (i64)pfx[0]);
      mputi(m, "count", (i64)(1ULL << (32u - pfx[0])));
      return m;
    }
    u32 iv = 0;
    if (!parse_ipv4_u32_c(A1S, A1SL, &iv))
      RERR("%s: invalid IPv4 address '%s'", name, A1S);
    return mk_bool((nv[0] & mask) == (iv & mask));
  }
  FN("net/cidr-subnets") {
    REQ2(T_STR, T_INT);
    cstr sl = strchr(A0S, '/');
    if (!sl || strchr(sl + 1, '/')) RERR("net/cidr-subnets: invalid CIDR '%s'", A0S);
    cstr ps = sl + 1; uz pl = strlen(ps);
    if (pl == 0 || pl > 2 || (pl > 1 && ps[0] == '0')) RERR("net/cidr-subnets: invalid prefix length '%s'", ps);
    unsigned p = 0;
    FOR(k, pl) {
      if (ps[k] < '0' || ps[k] > '9') RERR("net/cidr-subnets: invalid prefix length '%s'", ps);
      p = p * 10u + (unsigned)(ps[k] - '0');
    }
    if (p > 32u) RERR("net/cidr-subnets: invalid prefix length '%s'", ps);
    u32 nv = 0;
    if (!parse_ipv4_u32_c(A0S, (uz)(sl - A0S), &nv))
      RERR("net/cidr-subnets: invalid IPv4 address '%.*s'", (int)(sl - A0S), A0S);
    i64 np = A1I;
    if (np < (i64)p || np > 32) RERR("net/cidr-subnets: new prefix must be in %u..32", p);
    unsigned diff = (unsigned)np - p;
    if (diff > 10u) RERR("net/cidr-subnets: too many subnets (max 1024)");
    u32 mask = (p == 0u) ? 0u : (0xffffffffu << (32u - p));
    u64 base = (u64)(nv & mask), cnt = UINT64_C(1) << diff, step = UINT64_C(1) << (32u - (unsigned)np);
    Val *out = mkl();
    for (u64 i = 0; i < cnt; i++) {
      u32 cur = (u32)(base + i * step);
      char buf[32];
      snprintf(buf, sizeof(buf), "%u.%u.%u.%u/%lld",
               (cur >> 24) & 255u, (cur >> 16) & 255u, (cur >> 8) & 255u, cur & 255u, np);
      lpush(out, mks(buf));
    }
    return out;
  }
  FN("str/shell-split") {
    REQ1(T_STR);
    cstr s = A0S; uz n = A0SL;
    Val *out = mkl();
    SB(tok);
    int has = 0, q = 0;
    for (uz i = 0; i < n; ) {
      char c = s[i++];
      if (q == 0) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
          if (has) { lpush(out, mk_str_n(tok.data, tok.len)); tok.len = 0; tok.data[0] = '\0'; has = 0; }
        } else if (c == '\'') { q = 1; has = 1; }
        else if (c == '"') { q = 2; has = 1; }
        else if (c == '\\') {
          if (i >= n) { free(tok.data); RERR("str/shell-split: trailing backslash"); }
          sb_c(&tok, s[i++]); has = 1;
        } else { sb_c(&tok, c); has = 1; }
      } else if (q == 1) {
        if (c == '\'') q = 0; else sb_c(&tok, c);
      } else {
        if (c == '"') q = 0;
        else if (c == '\\') {
          if (i >= n) { free(tok.data); RERR("str/shell-split: unclosed double quote"); }
          char nc = s[i++];
          if (nc == '"' || nc == '\\') sb_c(&tok, nc);
          else { sb_c(&tok, '\\'); sb_c(&tok, nc); }
        } else sb_c(&tok, c);
      }
    }
    if (q == 1) { free(tok.data); RERR("str/shell-split: unclosed single quote"); }
    if (q == 2) { free(tok.data); RERR("str/shell-split: unclosed double quote"); }
    if (has) lpush(out, mk_str_n(tok.data, tok.len));
    free(tok.data);
    return out;
  }
  FN("dotenv/parse") {
    REQ1(T_STR);
    cstr s = A0S; uz n = A0SL, pos = 0, lno = 0;
    Val *m = mkm();
    while (pos < n) {
      lno++;
      uz start = pos;
      while (pos < n && s[pos] != '\n') pos++;
      uz end = pos;
      if (pos < n && s[pos] == '\n') pos++;
      if (end > start && s[end - 1] == '\r') end--;
      while (start < end && (s[start] == ' ' || s[start] == '\t')) start++;
      while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) end--;
      if (start == end || s[start] == '#') continue;
      if (end - start >= 7 && memcmp(s + start, "export", 6) == 0 && (s[start + 6] == ' ' || s[start + 6] == '\t')) {
        start += 6;
        while (start < end && (s[start] == ' ' || s[start] == '\t')) start++;
      }
      uz eq = start;
      while (eq < end && s[eq] != '=') eq++;
      if (eq == end) RERR("dotenv/parse: missing '=' on line %lu", (unsigned long)lno);
      uz ke = eq;
      while (ke > start && (s[ke - 1] == ' ' || s[ke - 1] == '\t')) ke--;
      if (ke == start) RERR("dotenv/parse: empty key on line %lu", (unsigned long)lno);
      char *key = xstrdup_n(s + start, ke - start);
      int kbad = (key[0] == '#');
      for (uz ki = 0; !kbad && ki < ke - start; ki++)
        if (key[ki] == ' ' || key[ki] == '\t' || key[ki] == '\r') kbad = 1;
      if (kbad) { Val *er = rerr("dotenv/parse: invalid key '%s' on line %lu", key, (unsigned long)lno); free(key); return er; }
      uz vs = eq + 1;
      while (vs < end && (s[vs] == ' ' || s[vs] == '\t')) vs++;
      SB(val);
      if (vs < end && s[vs] == '"') {
        vs++; int cl = 0;
        while (vs < end) {
          char c = s[vs++];
          if (c == '"') { cl = 1; break; }
          if (c == '\\') {
            if (vs >= end) break;
            char nc = s[vs++];
            if (nc == 'n') sb_c(&val, '\n');
            else if (nc == 'r') sb_c(&val, '\r');
            else if (nc == 't') sb_c(&val, '\t');
            else if (nc == '"' || nc == '\\') sb_c(&val, nc);
            else { sb_c(&val, '\\'); sb_c(&val, nc); }
          } else sb_c(&val, c);
        }
        if (!cl) { free(key); free(val.data); RERR("dotenv/parse: unclosed double quote on line %lu", (unsigned long)lno); }
        while (vs < end && (s[vs] == ' ' || s[vs] == '\t')) vs++;
        if (vs < end && s[vs] != '#') { free(key); free(val.data); RERR("dotenv/parse: unexpected trailing text on line %lu", (unsigned long)lno); }
      } else if (vs < end && s[vs] == '\'') {
        vs++; uz q0 = vs;
        while (vs < end && s[vs] != '\'') vs++;
        if (vs == end) { free(key); free(val.data); RERR("dotenv/parse: unclosed single quote on line %lu", (unsigned long)lno); }
        sb_n(&val, s + q0, vs - q0);
        vs++;
        while (vs < end && (s[vs] == ' ' || s[vs] == '\t')) vs++;
        if (vs < end && s[vs] != '#') { free(key); free(val.data); RERR("dotenv/parse: unexpected trailing text on line %lu", (unsigned long)lno); }
      } else {
        int pws = 1;
        uz ve = vs;
        while (ve < end) {
          if (s[ve] == '#' && pws) break;
          pws = (s[ve] == ' ' || s[ve] == '\t');
          ve++;
        }
        while (ve > vs && (s[ve - 1] == ' ' || s[ve - 1] == '\t')) ve--;
        sb_n(&val, s + vs, ve - vs);
      }
      mput(m, key, sb_to_val(&val));
      free(key);
    }
    return m;
  }
  FN("dotenv/encode") {
    REQ1(T_MAP);
    SB(out);
    FOR(i, A0M.len) {
      cstr k = A0M.keys[i]; uz kl = strlen(k);
      int bad = (kl == 0 || k[0] == '#');
      for (uz j = 0; !bad && j < kl; j++)
        if (k[j] == '=' || k[j] == ' ' || k[j] == '\t' || k[j] == '\n' || k[j] == '\r') bad = 1;
      if (bad) { free(out.data); RERR("dotenv/encode: invalid key '%s'", k); }
      char *vs = v2s(A0M.vals[i], 0);
      if (g_err) { free(vs); free(out.data); return V_NIL; }
      if (i > 0) sb_c(&out, '\n');
      sb_s(&out, k); sb_c(&out, '=');
      int q = 0;
      for (cstr p = vs; *p; p++)
        if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '#' || *p == '"' || *p == '\'' || *p == '\\') { q = 1; break; }
      if (q) {
        sb_c(&out, '"');
        for (cstr p = vs; *p; p++) {
          if (*p == '\\') sb_s(&out, "\\\\");
          else if (*p == '"') sb_s(&out, "\\\"");
          else if (*p == '\n') sb_s(&out, "\\n");
          else if (*p == '\r') sb_s(&out, "\\r");
          else if (*p == '\t') sb_s(&out, "\\t");
          else sb_c(&out, *p);
        }
        sb_c(&out, '"');
      } else {
        sb_s(&out, vs);
      }
      free(vs);
    }
    return sb_to_val(&out);
  }
  FN("str/distance") {
    REQ2(T_STR, T_STR);
    const char *a = A0S, *b = A1S;
    uz m = A0SL, n = A1SL;
    if (m == 0) return mki((i64)n);
    if (n == 0) return mki((i64)m);
    if (m > 250000 / n) RERR("str/distance: input too large (max 250000 char pairs)");
    uz *prev = (uz *)malloc((n + 1) * sizeof(uz));
    uz *curr = (uz *)malloc((n + 1) * sizeof(uz));
    for (uz j = 0; j <= n; j++) prev[j] = j;
    for (uz i = 1; i <= m; i++) {
      curr[0] = i;
      for (uz j = 1; j <= n; j++) {
        uz cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
        uz best = prev[j] + 1;
        if (curr[j - 1] + 1 < best) best = curr[j - 1] + 1;
        if (prev[j - 1] + cost < best) best = prev[j - 1] + cost;
        curr[j] = best;
      }
      uz *t = prev; prev = curr; curr = t;
    }
    i64 ans = (i64)prev[n];
    free(prev); free(curr);
    return mki(ans);
  }

  /* Data Pipeline Builtins */
  FN("zip-map") {
    REQ2(T_LIST, T_LIST);
    uz n = A0L.len < A1L.len ? A0L.len : A1L.len;
    Val *m = mkm();
    FOR(i, n) {
      char *ks = v2s(A0L.items[i], 0);
      if (g_err) { free(ks); return V_NIL; }
      mput(m, ks, A1L.items[i]);
      free(ks);
    }
    return m;
  }
  FN("list/window") {
    REQ2(T_LIST, T_INT);
    i64 k = A1I;
    if (k <= 0) RERR("list/window: size must be > 0");
    Val *out = mkl();
    uz n = A0L.len;
    if ((u64)k <= n) {
      uz ku = (uz)k;
      for (uz i = 0; i + ku <= n; i++) {
        Val *sub = mkl();
        FOR(j, ku) lpush(sub, A0L.items[i + j]);
        lpush(out, sub);
      }
    }
    return out;
  }
  FN("list/transpose") {
    REQ1(T_LIST);
    uz nr = A0L.len;
    Val *out = mkl();
    if (nr == 0) return out;
    uz nc = 0;
    FOR(r, nr) {
      Val *row = A0L.items[r];
      if (!expect_t("list/transpose row", row, T_LIST)) return V_NIL;
      if (r == 0 || LL(row) < nc) nc = LL(row);
    }
    FOR(c, nc) {
      Val *col = mkl();
      FOR(r, nr)
        lpush(col, LI(A0L.items[r], c));
      lpush(out, col);
    }
    return out;
  }
  FN("map/deep-merge") {
    FOR(i, argc)
      if (!expect_t(name, args[i], T_MAP)) return V_NIL;
    Val *acc = mkm();
    FOR(i, argc) {
      acc = map_deep_merge_c(acc, args[i]);
      CHK_ERR();
    }
    return acc;
  }
  FN("map/diff") {
    REQ2(T_MAP, T_MAP);
    Val *added = mkm(), *removed = mkl(), *changed = mkm();
    FOR(i, A1M.len) {
      int f = 0; mget(args[0], A1M.keys[i], &f);
      if (!f) mput(added, A1M.keys[i], A1M.vals[i]);
    }
    FOR(i, A0M.len) {
      int f = 0; Val *v2 = mget(args[1], A0M.keys[i], &f);
      if (!f) {
        lpush(removed, mks(A0M.keys[i]));
      } else {
        int eq = veq(A0M.vals[i], v2);
        CHK_ERR();
        if (!eq) {
          Val *e = mkm();
          mput(e, "old", A0M.vals[i]); mput(e, "new", v2);
          mput(changed, A0M.keys[i], e);
        }
      }
    }
    Val *out = mkm();
    mput(out, "added", added); mput(out, "removed", removed); mput(out, "changed", changed);
    return out;
  }
  FN("uuid/v5") {
    REQ2(T_STR, T_STR);
    cstr ns = A0S; uz nsl = A0SL;
    if (STREQ(ns, "dns"))       { ns = "6ba7b810-9dad-11d1-80b4-00c04fd430c8"; nsl = 36; }
    else if (STREQ(ns, "url"))  { ns = "6ba7b811-9dad-11d1-80b4-00c04fd430c8"; nsl = 36; }
    else if (STREQ(ns, "oid"))  { ns = "6ba7b812-9dad-11d1-80b4-00c04fd430c8"; nsl = 36; }
    else if (STREQ(ns, "x500")) { ns = "6ba7b814-9dad-11d1-80b4-00c04fd430c8"; nsl = 36; }
    if (nsl != 36) RERR("uuid/v5: invalid namespace UUID");
    u8 nsb[16]; uz bi = 0; int hi = -1;
    FOR(i, 36) {
      u8 c = (u8)ns[i];
      if (i == 8 || i == 13 || i == 18 || i == 23) {
        if (c != '-') RERR("uuid/v5: invalid namespace UUID");
        continue;
      }
      int v = hex_nib_c(c);
      if (v < 0) RERR("uuid/v5: invalid namespace UUID");
      if (hi < 0) hi = v; else { nsb[bi++] = (u8)((hi << 4) | v); hi = -1; }
    }
    uz tot = 16 + A1SL;
    u8 *buf = (u8 *)malloc(tot);
    if (!buf) abort();
    memcpy(buf, nsb, 16);
    if (A1SL > 0) memcpy(buf + 16, A1S, A1SL);
    u8 d[20];
    sha1_raw_c(buf, tot, d);
    free(buf);
    d[6] = (u8)((d[6] & 0x0fU) | 0x50U);
    d[8] = (u8)((d[8] & 0x3fU) | 0x80U);
    char out[37];
    snprintf(out, sizeof(out),
      "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
      d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7],
      d[8], d[9], d[10], d[11], d[12], d[13], d[14], d[15]);
    return mks(out);
  }

  return V_UNHANDLED;
}
