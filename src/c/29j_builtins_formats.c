/* @doc-c-module C99 ZIP, UTF-8, TOML & XML | Pure-core PKZIP archive create/list/extract reusing RFC 1951 DEFLATE/inflate & CRC-32, strict RFC 3629 UTF-8 codepoint primitives, TOML 1.0 parser/encoder, and Hiccup XML parser. */
/* ---- Batch C: ZIP, UTF-8, TOML 1.0 & XML Parse (cap: core) --------------- */

/* ---- Shared Safe-Path & LE Helpers for ZIP ------------------------------- */
static int zip_safe_path_c(cstr name, uz len) {
  if (len == 0 || len > 4096) return 0;
  if (name[0] == '/') return 0;
  if (len == 1 && name[0] == '.') return 0;
  if (len >= 2 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= 'a' && name[0] <= 'z')) && name[1] == ':')
    return 0;
  uz seg_start = 0;
  for (uz i = 0; i <= len; i++) {
    if (i < len && (name[i] == '\\' || name[i] == '\0')) return 0;
    if (i == len || name[i] == '/') {
      uz sl = i - seg_start;
      if (sl == 2 && name[seg_start] == '.' && name[seg_start + 1] == '.') return 0;
      seg_start = i + 1;
    }
  }
  return 1;
}

static void zip_put16_c(u8 **b, uz *len, uz *cap, u16 v) {
  if (*len + 2 > *cap) { *cap = *cap ? (*cap * 2 + 16) : 256; *b = (u8 *)xrealloc(*b, *cap); }
  (*b)[(*len)++] = (u8)(v & 0xFFu);
  (*b)[(*len)++] = (u8)((v >> 8) & 0xFFu);
}
static void zip_put32_c(u8 **b, uz *len, uz *cap, u32 v) {
  if (*len + 4 > *cap) { *cap = *cap ? (*cap * 2 + 16) : 256; *b = (u8 *)xrealloc(*b, *cap); }
  (*b)[(*len)++] = (u8)(v & 0xFFu);
  (*b)[(*len)++] = (u8)((v >> 8) & 0xFFu);
  (*b)[(*len)++] = (u8)((v >> 16) & 0xFFu);
  (*b)[(*len)++] = (u8)((v >> 24) & 0xFFu);
}
static void zip_putn_c(u8 **b, uz *len, uz *cap, const u8 *src, uz n) {
  if (n == 0) return;
  while (*len + n > *cap) { *cap = *cap ? (*cap * 2 + n) : (n + 256); *b = (u8 *)xrealloc(*b, *cap); }
  memcpy(*b + *len, src, n);
  *len += n;
}

typedef struct {
  cstr name;
  uz nlen;
  u32 crc;
  u32 comp_sz;
  u32 uncomp_sz;
  u16 method;
  u32 lhdr_off;
} ZipCdMeta;

/* Returns: 1 = found valid single-disk EOCD, -1 = multi-disk EOCD, 0 = not found */
static int zip_find_eocd_c(const u8 *b, uz n, uz *eocd_out) {
  if (n < 22u) return 0;
  uz min_pos = (n > 65557u) ? (n - 65557u) : 0u;
  uz p = n - 22u;
  int saw_multidisk = 0;
  int has_fallback = 0;
  uz fallback_eocd = 0;
  for (;;) {
    if (b[p] == 0x50 && b[p + 1] == 0x4b && b[p + 2] == 0x05 && b[p + 3] == 0x06) {
      u16 clen = audio_le16_c(b + p + 20u);
      if (p + 22u + (uz)clen == n) {
        u16 dno = audio_le16_c(b + p + 4u);
        u16 cdd = audio_le16_c(b + p + 6u);
        u16 ent_d = audio_le16_c(b + p + 8u);
        u16 ent_t = audio_le16_c(b + p + 10u);
        u32 cd_sz = audio_le32_c(b + p + 12u);
        u32 cd_off = audio_le32_c(b + p + 16u);
        if (dno != 0u || cdd != 0u || ent_d != ent_t) {
          saw_multidisk = 1;
        } else {
          int cd_valid = 0;
          if ((uz)cd_off <= p && (uz)cd_sz <= p - (uz)cd_off) {
            if (ent_t == 0u) {
              cd_valid = (cd_sz == 0u && (uz)cd_off == p);
            } else if ((uz)cd_sz >= 46u &&
                       b[cd_off] == 0x50 && b[cd_off + 1] == 0x4b &&
                       b[cd_off + 2] == 0x01 && b[cd_off + 3] == 0x02) {
              cd_valid = 1;
            }
          }
          if (cd_valid) { *eocd_out = p; return 1; }
          if (!has_fallback) { has_fallback = 1; fallback_eocd = p; }
        }
      }
    }
    if (p == min_pos) break;
    p--;
  }
  if (has_fallback) { *eocd_out = fallback_eocd; return 1; }
  if (saw_multidisk) return -1;
  return 0;
}

/* ---- Strict RFC 3629 UTF-8 Helpers --------------------------------------- */
static int utf8_decode_one_c(const u8 *s, uz len, uz pos, u32 *cp_out, uz *adv_out) {
  if (pos >= len) return 0;
  u8 b0 = s[pos];
  if (b0 < 0x80u) { *cp_out = (u32)b0; *adv_out = 1; return 1; }
  if (b0 >= 0xC2u && b0 <= 0xDFu) {
    if (pos + 2 > len) return 0;
    u8 b1 = s[pos + 1];
    if ((b1 & 0xC0u) != 0x80u) return 0;
    *cp_out = ((u32)(b0 & 0x1Fu) << 6) | (u32)(b1 & 0x3Fu);
    *adv_out = 2; return 1;
  }
  if (b0 >= 0xE0u && b0 <= 0xEFu) {
    if (pos + 3 > len) return 0;
    u8 b1 = s[pos + 1], b2 = s[pos + 2];
    if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return 0;
    u32 cp = ((u32)(b0 & 0x0Fu) << 12) | ((u32)(b1 & 0x3Fu) << 6) | (u32)(b2 & 0x3Fu);
    if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu)) return 0;
    *cp_out = cp; *adv_out = 3; return 1;
  }
  if (b0 >= 0xF0u && b0 <= 0xF4u) {
    if (pos + 4 > len) return 0;
    u8 b1 = s[pos + 1], b2 = s[pos + 2], b3 = s[pos + 3];
    if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return 0;
    u32 cp = ((u32)(b0 & 0x07u) << 18) | ((u32)(b1 & 0x3Fu) << 12) |
             ((u32)(b2 & 0x3Fu) << 6) | (u32)(b3 & 0x3Fu);
    if (cp < 0x10000u || cp > 0x10FFFFu) return 0;
    *cp_out = cp; *adv_out = 4; return 1;
  }
  return 0;
}

static int utf8_valid_buf_c(const u8 *s, uz len) {
  uz pos = 0;
  while (pos < len) {
    u32 cp = 0; uz adv = 0;
    if (!utf8_decode_one_c(s, len, pos, &cp, &adv)) return 0;
    pos += adv;
  }
  return 1;
}

static void utf8_push_cp_c(StrBuf *sb, u32 cp) {
  if (cp < 0x80u) {
    sb_c(sb, (char)cp);
  } else if (cp < 0x800u) {
    sb_c(sb, (char)(0xC0u | (cp >> 6)));
    sb_c(sb, (char)(0x80u | (cp & 0x3Fu)));
  } else if (cp < 0x10000u) {
    sb_c(sb, (char)(0xE0u | (cp >> 12)));
    sb_c(sb, (char)(0x80u | ((cp >> 6) & 0x3Fu)));
    sb_c(sb, (char)(0x80u | (cp & 0x3Fu)));
  } else {
    sb_c(sb, (char)(0xF0u | (cp >> 18)));
    sb_c(sb, (char)(0x80u | ((cp >> 12) & 0x3Fu)));
    sb_c(sb, (char)(0x80u | ((cp >> 6) & 0x3Fu)));
    sb_c(sb, (char)(0x80u | (cp & 0x3Fu)));
  }
}

/* ---- TOML 1.0 Parser & Encoder (cap: core) ------------------------------- */
#define TOML_MAX_DEPTH 64
#define TOML_MAX_BYTES 4194304u

/* Per-container TOML 1.0 mutability metadata (pointer-keyed; zero string collisions):
   state: 0 = implicit super-table, 1 = explicit [table], 2 = closed inline {}, 3 = dotted-key implicit, 4 = AOT list */
typedef struct {
  Val *ptr;
  u8 state;
} TomlMetaEnt;

typedef struct {
  cstr s;
  uz len;
  uz pos;
  int depth;
  TomlMetaEnt *meta;
  uz mlen;
  uz mcap;
} TomlP;

static u8 toml_meta_get_c(TomlP *p, Val *v) {
  for (uz i = 0; i < p->mlen; i++) {
    if (p->meta[i].ptr == v) return p->meta[i].state;
  }
  return 0;
}

static void toml_meta_set_c(TomlP *p, Val *v, u8 st) {
  for (uz i = 0; i < p->mlen; i++) {
    if (p->meta[i].ptr == v) { p->meta[i].state = st; return; }
  }
  if (p->mlen >= p->mcap) {
    p->mcap = p->mcap ? p->mcap * 2 : 32;
    p->meta = (TomlMetaEnt *)xrealloc(p->meta, p->mcap * sizeof(TomlMetaEnt));
  }
  p->meta[p->mlen].ptr = v;
  p->meta[p->mlen].state = st;
  p->mlen++;
}

static int toml_is_bare_ch_c(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int toml_bad_comment_ch_c(u8 b) {
  return (b < 0x20u && b != '\t') || b == 0x7Fu;
}

static void toml_skip_ws_c(TomlP *p) {
  while (p->pos < p->len && (p->s[p->pos] == ' ' || p->s[p->pos] == '\t')) p->pos++;
}

static int toml_skip_comment_c(TomlP *p) {
  while (p->pos < p->len && p->s[p->pos] != '\n') {
    char ch = p->s[p->pos];
    if (ch == '\r') {
      if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') break;
      rerr("toml/parse: invalid control character in comment");
      return 0;
    }
    if (toml_bad_comment_ch_c((u8)ch)) {
      rerr("toml/parse: invalid control character in comment");
      return 0;
    }
    p->pos++;
  }
  return 1;
}

static int toml_skip_ws_nl_com_c(TomlP *p) {
  for (;;) {
    while (p->pos < p->len) {
      char ch = p->s[p->pos];
      if (ch == ' ' || ch == '\t' || ch == '\n') { p->pos++; }
      else if (ch == '\r') {
        if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
        else { rerr("toml/parse: bare CR not allowed"); return 0; }
      } else break;
    }
    if (p->pos < p->len && p->s[p->pos] == '#') {
      if (!toml_skip_comment_c(p)) return 0;
      continue;
    }
    return 1;
  }
}

static int toml_skip_eol_c(TomlP *p) {
  toml_skip_ws_c(p);
  if (p->pos < p->len && p->s[p->pos] == '#') {
    if (!toml_skip_comment_c(p)) return -1;
  }
  if (p->pos >= p->len) return 1;
  if (p->s[p->pos] == '\r') {
    if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') { p->pos += 2; return 1; }
    return 0;
  }
  if (p->s[p->pos] == '\n') { p->pos++; return 1; }
  return 0;
}

static int toml_hex_dig_c(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static char *toml_parse_basic_str_c(TomlP *p, int ml) {
  p->pos += ml ? 3u : 1u;
  if (ml) {
    if (p->pos < p->len && p->s[p->pos] == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
    else if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
  }
  SB(sb);
  while (p->pos < p->len) {
    char c = p->s[p->pos];
    if (ml && c == '"' && p->pos + 2 < p->len && p->s[p->pos + 1] == '"' && p->s[p->pos + 2] == '"') {
      uz qrun = 0;
      while (p->pos + qrun < p->len && p->s[p->pos + qrun] == '"') qrun++;
      if (qrun <= 5) {
        for (uz k = 0; k < qrun - 3; k++) sb_c(&sb, '"');
        p->pos += qrun;
        return sb_take(&sb);
      }
      free(sb.data); rerr("toml/parse: invalid multiline basic string quotes"); return NULL;
    }
    if (!ml && c == '"') { p->pos++; return sb_take(&sb); }
    if (!ml && (c == '\n' || c == '\r')) {
      free(sb.data); rerr("toml/parse: unterminated string"); return NULL;
    }
    if ((u8)c == 0x7Fu || ((u8)c < 0x20u && c != '\t' && !(ml && (c == '\n' || c == '\r')))) {
      free(sb.data); rerr("toml/parse: invalid control character in string"); return NULL;
    }
    if (ml && c == '\r' && !(p->pos + 1 < p->len && p->s[p->pos + 1] == '\n')) {
      free(sb.data); rerr("toml/parse: invalid control character in string"); return NULL;
    }
    if (c == '\\') {
      p->pos++;
      if (p->pos >= p->len) { free(sb.data); rerr("toml/parse: unterminated escape"); return NULL; }
      char e = p->s[p->pos++];
      if (ml && (e == ' ' || e == '\t' || e == '\r' || e == '\n')) {
        uz save = p->pos - 1;
        int saw_nl = (e == '\n');
        if (e == '\r') {
          if (p->pos < p->len && p->s[p->pos] == '\n') { p->pos++; saw_nl = 1; }
          else { free(sb.data); rerr("toml/parse: invalid escape"); return NULL; }
        }
        while (p->pos < p->len) {
          char w = p->s[p->pos];
          if (w == ' ' || w == '\t') p->pos++;
          else if (w == '\n') { saw_nl = 1; p->pos++; }
          else if (w == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') { saw_nl = 1; p->pos += 2; }
          else break;
        }
        if (!saw_nl) { p->pos = save; free(sb.data); rerr("toml/parse: invalid escape"); return NULL; }
        continue;
      }
      switch (e) {
      case 'b': sb_c(&sb, '\b'); break;
      case 't': sb_c(&sb, '\t'); break;
      case 'n': sb_c(&sb, '\n'); break;
      case 'f': sb_c(&sb, '\f'); break;
      case 'r': sb_c(&sb, '\r'); break;
      case '"': sb_c(&sb, '"'); break;
      case '\\': sb_c(&sb, '\\'); break;
      case 'u': case 'U': {
        uz need = (e == 'u') ? 4u : 8u;
        if (p->pos + need > p->len) { free(sb.data); rerr("toml/parse: truncated unicode escape"); return NULL; }
        u32 cp = 0;
        for (uz k = 0; k < need; k++) {
          int d = toml_hex_dig_c(p->s[p->pos++]);
          if (d < 0) { free(sb.data); rerr("toml/parse: invalid unicode escape"); return NULL; }
          cp = (cp << 4) | (u32)d;
        }
        if (cp == 0 || (cp >= 0xD800u && cp <= 0xDFFFu) || cp > 0x10FFFFu) {
          free(sb.data); rerr("toml/parse: invalid unicode scalar value"); return NULL;
        }
        utf8_push_cp_c(&sb, cp);
        break;
      }
      default:
        free(sb.data);
        if (e < 0x20 || e > 0x7e) rerr("toml/parse: invalid escape"); /* one byte of a UTF-8 character is not valid text */
        else rerr("toml/parse: invalid escape '\\%c'", e);
        return NULL;
      }
    } else {
      if (ml && c == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') {
        p->pos += 2; sb_c(&sb, '\n');
      } else {
        sb_c(&sb, c); p->pos++;
      }
    }
  }
  free(sb.data);
  rerr("toml/parse: unterminated string");
  return NULL;
}

static char *toml_parse_lit_str_c(TomlP *p, int ml) {
  p->pos += ml ? 3u : 1u;
  if (ml) {
    if (p->pos < p->len && p->s[p->pos] == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
    else if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
  }
  SB(sb);
  while (p->pos < p->len) {
    char c = p->s[p->pos];
    if (ml && c == '\'' && p->pos + 2 < p->len && p->s[p->pos + 1] == '\'' && p->s[p->pos + 2] == '\'') {
      uz qrun = 0;
      while (p->pos + qrun < p->len && p->s[p->pos + qrun] == '\'') qrun++;
      if (qrun <= 5) {
        for (uz k = 0; k < qrun - 3; k++) sb_c(&sb, '\'');
        p->pos += qrun;
        return sb_take(&sb);
      }
      free(sb.data); rerr("toml/parse: invalid multiline literal string quotes"); return NULL;
    }
    if (!ml && c == '\'') { p->pos++; return sb_take(&sb); }
    if (!ml && (c == '\n' || c == '\r')) { free(sb.data); rerr("toml/parse: unterminated literal string"); return NULL; }
    if ((u8)c == 0x7Fu || ((u8)c < 0x20u && c != '\t' && !(ml && (c == '\n' || c == '\r')))) {
      free(sb.data); rerr("toml/parse: invalid control character in literal string"); return NULL;
    }
    if (ml && c == '\r' && !(p->pos + 1 < p->len && p->s[p->pos + 1] == '\n')) {
      free(sb.data); rerr("toml/parse: invalid control character in literal string"); return NULL;
    }
    if (ml && c == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') {
      p->pos += 2; sb_c(&sb, '\n');
    } else {
      sb_c(&sb, c); p->pos++;
    }
  }
  free(sb.data);
  rerr("toml/parse: unterminated literal string");
  return NULL;
}

static char *toml_parse_key_part_c(TomlP *p) {
  toml_skip_ws_c(p);
  if (p->pos >= p->len) { rerr("toml/parse: expected key"); return NULL; }
  char c = p->s[p->pos];
  if (c == '"') {
    if (p->pos + 2 < p->len && p->s[p->pos + 1] == '"' && p->s[p->pos + 2] == '"') {
      rerr("toml/parse: multiline string not allowed as key"); return NULL;
    }
    return toml_parse_basic_str_c(p, 0);
  }
  if (c == '\'') {
    if (p->pos + 2 < p->len && p->s[p->pos + 1] == '\'' && p->s[p->pos + 2] == '\'') {
      rerr("toml/parse: multiline string not allowed as key"); return NULL;
    }
    return toml_parse_lit_str_c(p, 0);
  }
  uz st = p->pos;
  while (p->pos < p->len && toml_is_bare_ch_c(p->s[p->pos])) p->pos++;
  if (p->pos == st) { rerr("toml/parse: invalid key"); return NULL; }
  return xstrdup_n(p->s + st, p->pos - st);
}

static Val *toml_parse_key_path_c(TomlP *p) {
  Val *path = mkl();
  for (;;) {
    char *k = toml_parse_key_part_c(p);
    if (!k) return NULL;
    lpush(path, mks(k));
    free(k);
    if (LL(path) > TOML_MAX_DEPTH) { rerr("toml/parse: key path too deep"); return NULL; }
    toml_skip_ws_c(p);
    if (p->pos < p->len && p->s[p->pos] == '.') { p->pos++; continue; }
    break;
  }
  return path;
}

static int toml_parse_int_radix_c(cstr s, uz len, int base, i64 *out) {
  if (len == 0 || s[0] == '_' || s[len - 1] == '_') return 0;
  u64 v = 0;
  int prev_u = 0, got = 0;
  for (uz i = 0; i < len; i++) {
    char c = s[i];
    if (c == '_') { if (prev_u) return 0; prev_u = 1; continue; }
    prev_u = 0;
    int d = toml_hex_dig_c(c);
    if (d < 0 || d >= base) return 0;
    if (v > ((u64)INT64_MAX - (u64)d) / (u64)base) return 0;
    v = v * (u64)base + (u64)d;
    got = 1;
  }
  if (!got) return 0;
  *out = (i64)v;
  return 1;
}

static int toml_parse_dec_int_c(cstr s, uz len, i64 *out) {
  if (len == 0) return 0;
  int neg = 0;
  uz i = 0;
  if (s[0] == '+' || s[0] == '-') { neg = (s[0] == '-'); i = 1; }
  if (i >= len || s[i] == '_' || s[len - 1] == '_') return 0;
  if (s[i] == '0' && i + 1 < len) return 0;
  u64 v = 0, lim = neg ? ((u64)INT64_MAX + 1ULL) : (u64)INT64_MAX;
  int prev_u = 0, got = 0;
  for (; i < len; i++) {
    char c = s[i];
    if (c == '_') { if (prev_u) return 0; prev_u = 1; continue; }
    prev_u = 0;
    if (c < '0' || c > '9') return 0;
    u64 d = (u64)(c - '0');
    if (v > (lim - d) / 10ULL) return 0;
    v = v * 10ULL + d;
    got = 1;
  }
  if (!got) return 0;
  *out = neg ? ((v == (u64)INT64_MAX + 1ULL) ? INT64_MIN : -(i64)v) : (i64)v;
  return 1;
}

static int toml_dig2_c(cstr s, int *out) {
  if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return 0;
  *out = (s[0] - '0') * 10 + (s[1] - '0');
  return 1;
}

static int toml_valid_date_c(cstr s) {
  int y1 = 0, y2 = 0, mo = 0, da = 0;
  if (!toml_dig2_c(s, &y1) || !toml_dig2_c(s + 2, &y2)) return 0;
  if (s[4] != '-' || !toml_dig2_c(s + 5, &mo) || s[7] != '-' || !toml_dig2_c(s + 8, &da)) return 0;
  if (mo < 1 || mo > 12 || da < 1) return 0;
  int yr = y1 * 100 + y2;
  int maxd = 31;
  if (mo == 4 || mo == 6 || mo == 9 || mo == 11) maxd = 30;
  else if (mo == 2) maxd = ((yr % 4 == 0 && yr % 100 != 0) || (yr % 400 == 0)) ? 29 : 28;
  return da <= maxd;
}

static int toml_valid_time_c(cstr s, uz len, int allow_tz) {
  if (len < 8) return 0;
  int hh = 0, mm = 0, ss = 0;
  if (!toml_dig2_c(s, &hh) || s[2] != ':' || !toml_dig2_c(s + 3, &mm) || s[5] != ':' || !toml_dig2_c(s + 6, &ss))
    return 0;
  if (hh > 23 || mm > 59 || ss > 60) return 0;
  uz i = 8;
  if (i < len && s[i] == '.') {
    i++;
    if (i >= len || s[i] < '0' || s[i] > '9') return 0;
    while (i < len && s[i] >= '0' && s[i] <= '9') i++;
  }
  if (i == len) return 1;
  if (!allow_tz) return 0;
  if (s[i] == 'Z' || s[i] == 'z') return (i + 1 == len);
  if ((s[i] == '+' || s[i] == '-') && i + 6 == len) {
    int oh = 0, om = 0;
    return toml_dig2_c(s + i + 1, &oh) && s[i + 3] == ':' && toml_dig2_c(s + i + 4, &om) && oh <= 23 && om <= 59;
  }
  return 0;
}

static int toml_valid_float_or_dt_c(cstr s, uz len) {
  if (len == 0) return 0;
  if ((len == 3 && (memcmp(s, "inf", 3) == 0 || memcmp(s, "nan", 3) == 0)) ||
      (len == 4 && (s[0] == '+' || s[0] == '-') && (memcmp(s + 1, "inf", 3) == 0 || memcmp(s + 1, "nan", 3) == 0)))
    return 1;
  /* Strict RFC 3339 date / time / date-time */
  if (len >= 8 && s[2] == ':') return toml_valid_time_c(s, len, 0);
  if (len == 10 && s[4] == '-' && s[7] == '-') return toml_valid_date_c(s);
  if (len >= 19 && s[4] == '-' && s[7] == '-' && (s[10] == 'T' || s[10] == 't' || s[10] == ' ')) {
    return toml_valid_date_c(s) && toml_valid_time_c(s + 11, len - 11, 1);
  }
  /* Float: [+-]?digits(.digits)?([eE][+-]?digits)? with at least '.' or 'e'/'E' */
  uz i = 0;
  if (s[i] == '+' || s[i] == '-') i++;
  if (i >= len || s[i] < '0' || s[i] > '9') return 0;
  if (s[i] == '0' && i + 1 < len && s[i + 1] != '.' && s[i + 1] != 'e' && s[i + 1] != 'E') return 0;
  int prev_u = 0;
  while (i < len && ((s[i] >= '0' && s[i] <= '9') || s[i] == '_')) {
    if (s[i] == '_') { if (prev_u) return 0; prev_u = 1; } else prev_u = 0;
    i++;
  }
  if (prev_u) return 0;
  int is_fl = 0;
  if (i < len && s[i] == '.') {
    is_fl = 1; i++;
    if (i >= len || s[i] < '0' || s[i] > '9') return 0;
    prev_u = 0;
    while (i < len && ((s[i] >= '0' && s[i] <= '9') || s[i] == '_')) {
      if (s[i] == '_') { if (prev_u) return 0; prev_u = 1; } else prev_u = 0;
      i++;
    }
    if (prev_u) return 0;
  }
  if (i < len && (s[i] == 'e' || s[i] == 'E')) {
    is_fl = 1; i++;
    if (i < len && (s[i] == '+' || s[i] == '-')) i++;
    if (i >= len || s[i] < '0' || s[i] > '9') return 0;
    prev_u = 0;
    while (i < len && ((s[i] >= '0' && s[i] <= '9') || s[i] == '_')) {
      if (s[i] == '_') { if (prev_u) return 0; prev_u = 1; } else prev_u = 0;
      i++;
    }
    if (prev_u) return 0;
  }
  return is_fl && i == len;
}

static void toml_close_tree_c(TomlP *p, Val *v) {
  if (v->type == T_MAP) {
    toml_meta_set_c(p, v, 2u);
    for (uz i = 0; i < ML(v); i++) toml_close_tree_c(p, MV(v, i));
  }
}

static Val *toml_parse_val_c(TomlP *p);

static int toml_set_dotted_c(TomlP *p, Val *tbl, Val *path, Val *val, u8 new_sub_state) {
  Val *cur = tbl;
  uz n = LL(path);
  for (uz i = 0; i + 1 < n; i++) {
    cstr k = SS(LI(path, i));
    int f = 0;
    Val *ex = mget(cur, k, &f);
    if (!f) {
      Val *sub = mkm();
      mput(cur, k, sub);
      toml_meta_set_c(p, sub, new_sub_state);
      cur = sub;
    } else if (ex->type == T_MAP) {
      u8 st = toml_meta_get_c(p, ex);
      if (st == 2u) {
        rerr("toml/parse: cannot modify inline table '%s'", k);
        return 0;
      }
      if (st == 1u) {
        rerr("toml/parse: cannot extend table '%s' with dotted key", k);
        return 0;
      }
      /* A dotted key defines even a parent implied by an earlier header. */
      if (st == 0u) toml_meta_set_c(p, ex, new_sub_state);
      cur = ex;
    } else {
      rerr("toml/parse: cannot redefine key '%s' as table", k);
      return 0;
    }
  }
  cstr last = SS(LI(path, n - 1));
  int f = 0;
  (void)mget(cur, last, &f);
  if (f) { rerr("toml/parse: duplicate key '%s'", last); return 0; }
  mput(cur, last, val);
  return 1;
}

static Val *toml_parse_val_c(TomlP *p) {
  toml_skip_ws_c(p);
  if (p->pos >= p->len) { rerr("toml/parse: expected value"); return NULL; }
  char c = p->s[p->pos];
  if (c == '"') {
    int ml = (p->pos + 2 < p->len && p->s[p->pos + 1] == '"' && p->s[p->pos + 2] == '"');
    char *s = toml_parse_basic_str_c(p, ml);
    if (!s) return NULL;
    Val *v = mks(s); free(s); return v;
  }
  if (c == '\'') {
    int ml = (p->pos + 2 < p->len && p->s[p->pos + 1] == '\'' && p->s[p->pos + 2] == '\'');
    char *s = toml_parse_lit_str_c(p, ml);
    if (!s) return NULL;
    Val *v = mks(s); free(s); return v;
  }
  if (c == '[') {
    if (p->depth >= TOML_MAX_DEPTH) { rerr("toml/parse: maximum nesting depth exceeded (limit: 64)"); return NULL; }
    p->depth++; p->pos++;
    Val *arr = mkl();
    if (!toml_skip_ws_nl_com_c(p)) { p->depth--; return NULL; }
    if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; p->depth--; return arr; }
    for (;;) {
      Val *el = toml_parse_val_c(p);
      if (!el) { p->depth--; return NULL; }
      lpush(arr, el);
      if (!toml_skip_ws_nl_com_c(p)) { p->depth--; return NULL; }
      if (p->pos < p->len && p->s[p->pos] == ',') {
        p->pos++;
        if (!toml_skip_ws_nl_com_c(p)) { p->depth--; return NULL; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; p->depth--; return arr; }
        continue;
      }
      if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; p->depth--; return arr; }
      p->depth--; rerr("toml/parse: expected ',' or ']' in array"); return NULL;
    }
  }
  if (c == '{') {
    if (p->depth >= TOML_MAX_DEPTH) { rerr("toml/parse: maximum nesting depth exceeded (limit: 64)"); return NULL; }
    p->depth++; p->pos++;
    Val *m = mkm();
    toml_meta_set_c(p, m, 2u); /* closed inline table */
    toml_skip_ws_c(p);
    if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; p->depth--; return m; }
    for (;;) {
      Val *kp = toml_parse_key_path_c(p);
      if (!kp) { p->depth--; return NULL; }
      toml_skip_ws_c(p);
      if (p->pos >= p->len || p->s[p->pos] != '=') { p->depth--; rerr("toml/parse: expected '=' in inline table"); return NULL; }
      p->pos++;
      Val *v = toml_parse_val_c(p);
      if (!v) { p->depth--; return NULL; }
      if (!toml_set_dotted_c(p, m, kp, v, 3u)) { p->depth--; return NULL; }
      toml_skip_ws_c(p);
      if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; toml_skip_ws_c(p); continue; }
      if (p->pos < p->len && p->s[p->pos] == '}') {
        toml_close_tree_c(p, m);
        p->pos++; p->depth--; return m;
      }
      p->depth--; rerr("toml/parse: expected ',' or '}' in inline table"); return NULL;
    }
  }
  /* Bare token: bool, int, float, or RFC 3339 date/time (allowing single space between date and time) */
  uz st = p->pos;
  while (p->pos < p->len) {
    char ch = p->s[p->pos];
    if (ch == ',' || ch == ']' || ch == '}' || ch == '#' || ch == '\r' || ch == '\n' || ch == '\t') break;
    if (ch == ' ') {
      uz cur_l = p->pos - st;
      if (cur_l == 10 && p->s[st + 4] == '-' && p->s[st + 7] == '-' &&
          p->pos + 3 < p->len && p->s[p->pos + 1] >= '0' && p->s[p->pos + 1] <= '9' && p->s[p->pos + 3] == ':') {
        p->pos++; continue;
      }
      break;
    }
    p->pos++;
  }
  uz tlen = p->pos - st;
  cstr tok = p->s + st;
  if (tlen == 4 && memcmp(tok, "true", 4) == 0) return V_TRUE;
  if (tlen == 5 && memcmp(tok, "false", 5) == 0) return V_FALSE;
  i64 iv = 0;
  if (tlen > 2 && tok[0] == '0' && tok[1] == 'x') {
    if (toml_parse_int_radix_c(tok + 2, tlen - 2, 16, &iv)) return mki(iv);
    rerr("toml/parse: invalid hex integer"); return NULL;
  }
  if (tlen > 2 && tok[0] == '0' && tok[1] == 'o') {
    if (toml_parse_int_radix_c(tok + 2, tlen - 2, 8, &iv)) return mki(iv);
    rerr("toml/parse: invalid octal integer"); return NULL;
  }
  if (tlen > 2 && tok[0] == '0' && tok[1] == 'b') {
    if (toml_parse_int_radix_c(tok + 2, tlen - 2, 2, &iv)) return mki(iv);
    rerr("toml/parse: invalid binary integer"); return NULL;
  }
  if (toml_parse_dec_int_c(tok, tlen, &iv)) return mki(iv);
  if (toml_valid_float_or_dt_c(tok, tlen)) return mk_str_n(tok, tlen);
  rerr("toml/parse: invalid value '%.*s'", (int)tlen, tok);
  return NULL;
}

static Val *toml_parse_doc_c(cstr src, uz len) {
  if (len > TOML_MAX_BYTES) RERR("toml/parse: input exceeds 4 MiB limit");
  if (!utf8_valid_buf_c((const u8 *)src, len)) RERR("toml/parse: invalid UTF-8 input");
  TomlP p = { src, len, 0, 0, NULL, 0, 0 };
  if (len >= 3 && (u8)src[0] == 0xEFu && (u8)src[1] == 0xBBu && (u8)src[2] == 0xBFu) p.pos = 3;
  Val *root = mkm();
  toml_meta_set_c(&p, root, 1u);
  Val *cur = root;
  for (;;) {
    if (!toml_skip_ws_nl_com_c(&p)) { free(p.meta); return V_NIL; }
    if (p.pos >= p.len) break;
    if (p.s[p.pos] == '[') {
      int is_arr = (p.pos + 1 < p.len && p.s[p.pos + 1] == '[');
      p.pos += is_arr ? 2u : 1u;
      Val *kp = toml_parse_key_path_c(&p);
      if (!kp) { free(p.meta); return V_NIL; }
      toml_skip_ws_c(&p);
      if (is_arr) {
        if (p.pos + 1 >= p.len || p.s[p.pos] != ']' || p.s[p.pos + 1] != ']') {
          free(p.meta); RERR("toml/parse: expected ']]' after array table header");
        }
        p.pos += 2;
      } else {
        if (p.pos >= p.len || p.s[p.pos] != ']') { free(p.meta); RERR("toml/parse: expected ']' after table header"); }
        p.pos++;
      }
      int eol = toml_skip_eol_c(&p);
      if (eol <= 0) {
        free(p.meta);
        if (eol == 0) RERR("toml/parse: unexpected trailing tokens after table header");
        return V_NIL;
      }
      Val *t = root;
      uz kn = LL(kp);
      for (uz i = 0; i + 1 < kn; i++) {
        cstr seg = SS(LI(kp, i));
        int f = 0;
        Val *ex = mget(t, seg, &f);
        if (!f) {
          Val *sub = mkm(); mput(t, seg, sub); toml_meta_set_c(&p, sub, 0u); t = sub;
        } else if (ex->type == T_MAP) {
          if (toml_meta_get_c(&p, ex) == 2u) { free(p.meta); RERR("toml/parse: cannot modify inline table '%s'", seg); }
          t = ex;
        } else if (ex->type == T_LIST && toml_meta_get_c(&p, ex) == 4u && LL(ex) > 0 && LI(ex, LL(ex) - 1)->type == T_MAP) {
          t = LI(ex, LL(ex) - 1);
        } else {
          free(p.meta); RERR("toml/parse: cannot traverse non-table '%s'", seg);
        }
      }
      cstr last = SS(LI(kp, kn - 1));
      int f = 0;
      Val *ex = mget(t, last, &f);
      if (is_arr) {
        if (!f) {
          Val *al = mkl(); Val *nt = mkm();
          toml_meta_set_c(&p, al, 4u);
          toml_meta_set_c(&p, nt, 1u);
          lpush(al, nt); mput(t, last, al); cur = nt;
        } else if (ex->type == T_LIST && toml_meta_get_c(&p, ex) == 4u) {
          Val *nt = mkm(); toml_meta_set_c(&p, nt, 1u); lpush(ex, nt); cur = nt;
        } else {
          free(p.meta); RERR("toml/parse: cannot redefine '%s' as array of tables", last);
        }
      } else {
        if (!f) {
          Val *nt = mkm(); toml_meta_set_c(&p, nt, 1u); mput(t, last, nt); cur = nt;
        } else if (ex->type == T_MAP) {
          u8 st = toml_meta_get_c(&p, ex);
          if (st == 1u) { free(p.meta); RERR("toml/parse: duplicate table header '%s'", last); }
          if (st == 2u) { free(p.meta); RERR("toml/parse: cannot modify inline table '%s'", last); }
          if (st == 3u) { free(p.meta); RERR("toml/parse: cannot redefine '%s' as table", last); }
          toml_meta_set_c(&p, ex, 1u);
          cur = ex;
        } else {
          free(p.meta); RERR("toml/parse: cannot redefine '%s' as table", last);
        }
      }
      continue;
    }
    Val *kp = toml_parse_key_path_c(&p);
    if (!kp) { free(p.meta); return V_NIL; }
    toml_skip_ws_c(&p);
    if (p.pos >= p.len || p.s[p.pos] != '=') { free(p.meta); RERR("toml/parse: expected '=' after key"); }
    p.pos++;
    Val *v = toml_parse_val_c(&p);
    if (!v) { free(p.meta); return V_NIL; }
    if (v->type == T_MAP && toml_meta_get_c(&p, v) == 2u) toml_close_tree_c(&p, v);
    int eol = toml_skip_eol_c(&p);
    if (eol <= 0) {
      free(p.meta);
      if (eol == 0) RERR("toml/parse: unexpected trailing tokens on line");
      return V_NIL;
    }
    if (!toml_set_dotted_c(&p, cur, kp, v, 3u)) { free(p.meta); return V_NIL; }
  }
  free(p.meta);
  return root;
}

static int toml_is_bare_key_c(cstr k) {
  if (!k || !*k) return 0;
  for (cstr q = k; *q; q++) if (!toml_is_bare_ch_c(*q)) return 0;
  return 1;
}

static void toml_emit_str_c(StrBuf *sb, cstr s, uz len) {
  sb_c(sb, '"');
  for (uz i = 0; i < len; i++) {
    u8 c = (u8)s[i];
    if (c == '\\') sb_s(sb, "\\\\");
    else if (c == '"') sb_s(sb, "\\\"");
    else if (c == '\b') sb_s(sb, "\\b");
    else if (c == '\t') sb_s(sb, "\\t");
    else if (c == '\n') sb_s(sb, "\\n");
    else if (c == '\f') sb_s(sb, "\\f");
    else if (c == '\r') sb_s(sb, "\\r");
    else if (c < 0x20u || c == 0x7Fu) {
      char ubuf[8]; snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned)c); sb_s(sb, ubuf);
    } else sb_c(sb, (char)c);
  }
  sb_c(sb, '"');
}

static void toml_emit_key_c(StrBuf *sb, cstr k) {
  if (toml_is_bare_key_c(k)) sb_s(sb, k);
  else toml_emit_str_c(sb, k, strlen(k));
}

static int toml_is_aot_c(Val *v) {
  if (v->type != T_LIST || LL(v) == 0) return 0;
  for (uz i = 0; i < LL(v); i++) if (LI(v, i)->type != T_MAP) return 0;
  return 1;
}

static int toml_emit_inline_c(StrBuf *sb, Val *v, int depth);

static int toml_cmp_cstr_c(const void *a, const void *b) {
  return strcmp(*(const cstr *)a, *(const cstr *)b);
}

static int toml_emit_inline_c(StrBuf *sb, Val *v, int depth) {
  if (depth > TOML_MAX_DEPTH) { rerr("toml/encode: maximum nesting depth exceeded (limit: 64)"); return 0; }
  switch (v->type) {
  case T_BOOL: sb_s(sb, v->u.b ? "true" : "false"); return 1;
  case T_INT: { char nb[32]; snprintf(nb, sizeof(nb), "%lld", v->u.i); sb_s(sb, nb); return 1; }
  case T_STR: toml_emit_str_c(sb, SS(v), SL(v)); return 1;
  case T_LIST:
    if (depth >= TOML_MAX_DEPTH) { rerr("toml/encode: maximum nesting depth exceeded (limit: 64)"); return 0; }
    sb_c(sb, '[');
    for (uz i = 0; i < LL(v); i++) {
      if (i > 0) sb_s(sb, ", ");
      if (!toml_emit_inline_c(sb, LI(v, i), depth + 1)) return 0;
    }
    sb_c(sb, ']');
    return 1;
  case T_MAP: {
    if (depth >= TOML_MAX_DEPTH) { rerr("toml/encode: maximum nesting depth exceeded (limit: 64)"); return 0; }
    uz n = ML(v);
    cstr *ks = (cstr *)xcalloc(n ? n : 1, sizeof(cstr));
    for (uz i = 0; i < n; i++) ks[i] = MK(v, i);
    if (n > 1) qsort(ks, n, sizeof(cstr), toml_cmp_cstr_c);
    sb_c(sb, '{');
    for (uz i = 0; i < n; i++) {
      if (i > 0) sb_s(sb, ", ");
      toml_emit_key_c(sb, ks[i]);
      sb_s(sb, " = ");
      int f = 0; Val *mv = mget(v, ks[i], &f);
      if (!toml_emit_inline_c(sb, mv, depth + 1)) { free(ks); return 0; }
    }
    sb_c(sb, '}');
    free(ks);
    return 1;
  }
  default:
    rerr("toml/encode: unsupported value type '%s' (TOML has no nil/fn)", val_type_name(v->type));
    return 0;
  }
}

static int toml_emit_table_c(StrBuf *sb, Val *m, cstr prefix, int depth) {
  if (depth > TOML_MAX_DEPTH) { rerr("toml/encode: maximum nesting depth exceeded (limit: 64)"); return 0; }
  uz n = ML(m);
  cstr *ks = (cstr *)xcalloc(n ? n : 1, sizeof(cstr));
  for (uz i = 0; i < n; i++) ks[i] = MK(m, i);
  if (n > 1) qsort(ks, n, sizeof(cstr), toml_cmp_cstr_c);
  for (uz i = 0; i < n; i++) {
    int f = 0; Val *v = mget(m, ks[i], &f);
    if (v->type == T_MAP || toml_is_aot_c(v)) continue;
    toml_emit_key_c(sb, ks[i]);
    sb_s(sb, " = ");
    if (!toml_emit_inline_c(sb, v, depth)) { free(ks); return 0; }
    sb_c(sb, '\n');
  }
  for (uz i = 0; i < n; i++) {
    int f = 0; Val *v = mget(m, ks[i], &f);
    if (v->type != T_MAP && !toml_is_aot_c(v)) continue;
    SB(hdr);
    if (prefix && *prefix) { sb_s(&hdr, prefix); sb_c(&hdr, '.'); }
    toml_emit_key_c(&hdr, ks[i]);
    if (v->type == T_MAP) {
      if (sb->len > 0) sb_c(sb, '\n');
      sb_c(sb, '['); sb_s(sb, hdr.data); sb_s(sb, "]\n");
      if (!toml_emit_table_c(sb, v, hdr.data, depth + 1)) { free(hdr.data); free(ks); return 0; }
    } else {
      for (uz j = 0; j < LL(v); j++) {
        if (sb->len > 0) sb_c(sb, '\n');
        sb_s(sb, "[["); sb_s(sb, hdr.data); sb_s(sb, "]]\n");
        if (!toml_emit_table_c(sb, LI(v, j), hdr.data, depth + 1)) { free(hdr.data); free(ks); return 0; }
      }
    }
    free(hdr.data);
  }
  free(ks);
  return 1;
}

/* ---- Hiccup XML Parser (cap: core, symmetric with svg/render) ------------ */
#define XML_MAX_DEPTH 128
#define XML_MAX_BYTES 4194304u

typedef struct {
  cstr s;
  uz len;
  uz pos;
  uz bom_end;
  int depth;
  int saw_doctype;
} XmlP;

static int xml_is_ws_c(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int xml_is_name_start_c(u8 c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || c >= 0x80u;
}
static int xml_is_name_ch_c(u8 c) {
  return xml_is_name_start_c(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}
static int xml_valid_char_cp_c(u32 cp) {
  return cp == 0x9u || cp == 0xAu || cp == 0xDu ||
         (cp >= 0x20u && cp <= 0xD7FFu) ||
         (cp >= 0xE000u && cp <= 0xFFFDu) ||
         (cp >= 0x10000u && cp <= 0x10FFFFu);
}

static int xml_is_xml_target_c(cstr s, uz avail) {
  if (avail < 3u) return 0;
  char c0 = s[0], c1 = s[1], c2 = s[2];
  if (!((c0 == 'x' || c0 == 'X') && (c1 == 'm' || c1 == 'M') && (c2 == 'l' || c2 == 'L'))) return 0;
  if (avail == 3u) return 1;
  char c3 = s[3];
  return xml_is_ws_c(c3) || c3 == '?';
}

static int xml_skip_comment_body_c(XmlP *p) {
  while (p->pos + 2 <= p->len) {
    if (p->s[p->pos] == '-' && p->s[p->pos + 1] == '-') {
      if (p->pos + 2 < p->len && p->s[p->pos + 2] == '>') { p->pos += 3; return 1; }
      rerr("xml/parse: '--' not allowed inside comment");
      return 0;
    }
    p->pos++;
  }
  rerr("xml/parse: unterminated comment");
  return 0;
}

static int xml_skip_pi_body_c(XmlP *p, int allow_xmldecl) {
  if (p->pos >= p->len || !xml_is_name_start_c((u8)p->s[p->pos])) {
    rerr("xml/parse: expected processing instruction target");
    return 0;
  }
  if (!allow_xmldecl && xml_is_xml_target_c(p->s + p->pos, p->len - p->pos)) {
    rerr("xml/parse: misplaced XML declaration");
    return 0;
  }
  while (p->pos + 2 <= p->len) {
    if (p->s[p->pos] == '?' && p->s[p->pos + 1] == '>') { p->pos += 2; return 1; }
    p->pos++;
  }
  rerr("xml/parse: unterminated processing instruction");
  return 0;
}

static int xml_decode_entity_c(XmlP *p, StrBuf *sb) {
  p->pos++;
  uz st = p->pos;
  while (p->pos < p->len && p->s[p->pos] != ';' && p->pos - st < 32) p->pos++;
  if (p->pos >= p->len || p->s[p->pos] != ';') { rerr("xml/parse: unterminated entity reference"); return 0; }
  cstr e = p->s + st;
  uz el = p->pos - st;
  p->pos++;
  if (el == 3 && memcmp(e, "amp", 3) == 0)  { sb_c(sb, '&'); return 1; }
  if (el == 2 && memcmp(e, "lt", 2) == 0)   { sb_c(sb, '<'); return 1; }
  if (el == 2 && memcmp(e, "gt", 2) == 0)   { sb_c(sb, '>'); return 1; }
  if (el == 4 && memcmp(e, "quot", 4) == 0) { sb_c(sb, '"'); return 1; }
  if (el == 4 && memcmp(e, "apos", 4) == 0) { sb_c(sb, '\''); return 1; }
  if (el >= 1 && e[0] == '#') {
    u32 cp = 0;
    if (el >= 2 && (e[1] == 'x' || e[1] == 'X')) {
      if (el < 3) { rerr("xml/parse: invalid hex character reference"); return 0; }
      for (uz k = 2; k < el; k++) {
        int d = toml_hex_dig_c(e[k]);
        if (d < 0) { rerr("xml/parse: invalid hex character reference"); return 0; }
        if (cp <= 0x10FFFFu) cp = (cp << 4) | (u32)d;
      }
    } else {
      if (el < 2) { rerr("xml/parse: invalid decimal character reference"); return 0; }
      for (uz k = 1; k < el; k++) {
        if (e[k] < '0' || e[k] > '9') { rerr("xml/parse: invalid decimal character reference"); return 0; }
        if (cp <= 0x10FFFFu) cp = cp * 10u + (u32)(e[k] - '0');
      }
    }
    if (!xml_valid_char_cp_c(cp)) {
      rerr("xml/parse: invalid unicode codepoint in character reference"); return 0;
    }
    utf8_push_cp_c(sb, cp);
    return 1;
  }
  rerr("xml/parse: unknown entity '&%.*s;'", (int)el, e);
  return 0;
}

static int xml_skip_misc_c(XmlP *p, int allow_doctype) {
  for (;;) {
    while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) p->pos++;
    if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "<!--", 4) == 0) {
      p->pos += 4;
      if (!xml_skip_comment_body_c(p)) return 0;
      continue;
    }
    if (p->pos + 2 <= p->len && memcmp(p->s + p->pos, "<?", 2) == 0) {
      int at_start = (allow_doctype && p->pos == p->bom_end);
      p->pos += 2;
      if (!xml_skip_pi_body_c(p, at_start)) return 0;
      continue;
    }
    if (allow_doctype && p->pos + 9 <= p->len && memcmp(p->s + p->pos, "<!DOCTYPE", 9) == 0) {
      if (p->saw_doctype) { rerr("xml/parse: duplicate DOCTYPE"); return 0; }
      p->saw_doctype = 1;
      p->pos += 9;
      if (p->pos >= p->len || !xml_is_ws_c(p->s[p->pos])) {
        rerr("xml/parse: expected whitespace after DOCTYPE");
        return 0;
      }
      while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) p->pos++;
      if (p->pos >= p->len || !xml_is_name_start_c((u8)p->s[p->pos])) {
        rerr("xml/parse: expected DOCTYPE name");
        return 0;
      }
      int brk = 0, closed = 0;
      char q = 0;
      while (p->pos < p->len) {
        if (!q && p->pos + 4 <= p->len && memcmp(p->s + p->pos, "<!--", 4) == 0) {
          p->pos += 4;
          if (!xml_skip_comment_body_c(p)) return 0;
          continue;
        }
        if (!q && p->pos + 2 <= p->len && memcmp(p->s + p->pos, "<?", 2) == 0) {
          p->pos += 2;
          if (!xml_skip_pi_body_c(p, 0)) return 0;
          continue;
        }
        char c = p->s[p->pos++];
        if (q) {
          if (c == q) q = 0;
        } else if (c == '"' || c == '\'') {
          q = c;
        } else if (c == '[') {
          brk++;
        } else if (c == ']' && brk > 0) {
          brk--;
        } else if (c == '>' && brk == 0) {
          closed = 1; break;
        }
      }
      if (!closed || q) { rerr("xml/parse: unterminated DOCTYPE"); return 0; }
      continue;
    }
    return 1;
  }
}

static char *xml_parse_name_c(XmlP *p) {
  if (p->pos >= p->len || !xml_is_name_start_c((u8)p->s[p->pos])) {
    rerr("xml/parse: expected tag or attribute name");
    return NULL;
  }
  uz st = p->pos++;
  while (p->pos < p->len && xml_is_name_ch_c((u8)p->s[p->pos])) p->pos++;
  return xstrdup_n(p->s + st, p->pos - st);
}

static Val *xml_parse_elem_c(XmlP *p) {
  if (p->depth >= XML_MAX_DEPTH) { rerr("xml/parse: maximum nesting depth exceeded (limit: 128)"); return NULL; }
  if (p->pos >= p->len || p->s[p->pos] != '<') { rerr("xml/parse: expected '<'"); return NULL; }
  p->pos++;
  char *tag = xml_parse_name_c(p);
  if (!tag) return NULL;
  Val *attrs = mkm();
  int self_close = 0;
  for (;;) {
    int had_ws = 0;
    while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) { p->pos++; had_ws = 1; }
    if (p->pos >= p->len) { free(tag); rerr("xml/parse: unterminated start tag"); return NULL; }
    if (p->s[p->pos] == '>') { p->pos++; break; }
    if (p->s[p->pos] == '/' && p->pos + 1 < p->len && p->s[p->pos + 1] == '>') {
      p->pos += 2; self_close = 1; break;
    }
    if (!had_ws) { free(tag); rerr("xml/parse: expected whitespace before attribute"); return NULL; }
    char *ak = xml_parse_name_c(p);
    if (!ak) { free(tag); return NULL; }
    while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) p->pos++;
    if (p->pos >= p->len || p->s[p->pos] != '=') {
      free(ak); free(tag); rerr("xml/parse: expected '=' after attribute"); return NULL;
    }
    p->pos++;
    while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) p->pos++;
    if (p->pos >= p->len || (p->s[p->pos] != '"' && p->s[p->pos] != '\'')) {
      free(ak); free(tag); rerr("xml/parse: expected quoted attribute value"); return NULL;
    }
    char q = p->s[p->pos++];
    SB(av);
    int closed = 0;
    while (p->pos < p->len) {
      char ch = p->s[p->pos];
      if (ch == q) { p->pos++; closed = 1; break; }
      if (ch == '<') { free(av.data); free(ak); free(tag); rerr("xml/parse: '<' not allowed in attribute"); return NULL; }
      if (ch == '&') {
        if (!xml_decode_entity_c(p, &av)) { free(av.data); free(ak); free(tag); return NULL; }
      } else if (ch == '\r') {
        if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
        else p->pos++;
        sb_c(&av, ' ');
      } else if (ch == '\n' || ch == '\t') {
        sb_c(&av, ' '); p->pos++;
      } else {
        sb_c(&av, ch); p->pos++;
      }
    }
    if (!closed) { free(av.data); free(ak); free(tag); rerr("xml/parse: unterminated attribute value"); return NULL; }
    int dup = 0; (void)mget(attrs, ak, &dup);
    if (dup) { free(av.data); free(ak); free(tag); rerr("xml/parse: duplicate attribute"); return NULL; }
    mput(attrs, ak, sb_to_val(&av));
    free(ak);
  }
  Val *node = mkl();
  lpush(node, mks(tag));
  lpush(node, attrs);
  if (self_close) { free(tag); return node; }

  p->depth++;
  SB(txt);
  for (;;) {
    if (p->pos >= p->len) {
      free(txt.data); free(tag); p->depth--;
      rerr("xml/parse: unclosed element"); return NULL;
    }
    if (p->s[p->pos] == '<') {
      if (p->pos + 9 <= p->len && memcmp(p->s + p->pos, "<![CDATA[", 9) == 0) {
        p->pos += 9;
        int closed = 0;
        while (p->pos + 3 <= p->len) {
          if (memcmp(p->s + p->pos, "]]>", 3) == 0) { p->pos += 3; closed = 1; break; }
          if (p->s[p->pos] == '\r') {
            if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
            else p->pos++;
            sb_c(&txt, '\n');
          } else {
            sb_c(&txt, p->s[p->pos++]);
          }
        }
        if (!closed) { free(txt.data); free(tag); p->depth--; rerr("xml/parse: unterminated CDATA"); return NULL; }
        continue;
      }
      if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "<!--", 4) == 0) {
        p->pos += 4;
        if (!xml_skip_comment_body_c(p)) { free(txt.data); free(tag); p->depth--; return NULL; }
        continue;
      }
      if (p->pos + 2 <= p->len && memcmp(p->s + p->pos, "<?", 2) == 0) {
        p->pos += 2;
        if (!xml_skip_pi_body_c(p, 0)) { free(txt.data); free(tag); p->depth--; return NULL; }
        continue;
      }
      if (txt.len > 0) {
        lpush(node, mk_str_n(txt.data, txt.len));
        txt.len = 0; txt.data[0] = '\0';
      }
      if (p->pos + 2 <= p->len && p->s[p->pos + 1] == '/') {
        p->pos += 2;
        char *etag = xml_parse_name_c(p);
        if (!etag) { free(txt.data); free(tag); p->depth--; return NULL; }
        while (p->pos < p->len && xml_is_ws_c(p->s[p->pos])) p->pos++;
        if (p->pos >= p->len || p->s[p->pos] != '>') {
          free(etag); free(txt.data); free(tag); p->depth--;
          rerr("xml/parse: expected '>' in closing tag"); return NULL;
        }
        p->pos++;
        int eq = STREQ(etag, tag);
        if (!eq) {
          rerr("xml/parse: mismatched closing tag </%s> (expected </%s>)", etag, tag);
          free(etag); free(txt.data); free(tag); p->depth--;
          return NULL;
        }
        free(etag); free(txt.data); free(tag); p->depth--;
        return node;
      }
      Val *child = xml_parse_elem_c(p);
      if (!child) { free(txt.data); free(tag); p->depth--; return NULL; }
      lpush(node, child);
    } else if (p->s[p->pos] == '&') {
      if (!xml_decode_entity_c(p, &txt)) { free(txt.data); free(tag); p->depth--; return NULL; }
    } else {
      if (p->s[p->pos] == ']' && p->pos + 2 < p->len && p->s[p->pos + 1] == ']' && p->s[p->pos + 2] == '>') {
        free(txt.data); free(tag); p->depth--;
        rerr("xml/parse: ']]>' not allowed in text"); return NULL;
      }
      if (p->s[p->pos] == '\r') {
        if (p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2;
        else p->pos++;
        sb_c(&txt, '\n');
      } else {
        sb_c(&txt, p->s[p->pos++]);
      }
    }
  }
}

static Val *call_builtin_formats_c(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  /* ---- Pure-Core ZIP Archives (cap: core) ---- */
  FN("zip/create") {
    CHK_AC(1, 1); EXP_T(0, T_LIST);
    uz n = LL(args[0]);
    if (n > 1024u) RERR("zip/create: too many entries (limit: 1024)");
    u8 *out = NULL; uz olen = 0, ocap = 0;
    ZipCdMeta *cds = (ZipCdMeta *)xcalloc(n ? n : 1, sizeof(ZipCdMeta));
    Val *seen = mkm();
    uz total_uncomp = 0;
    for (uz i = 0; i < n; i++) {
      Val *em = LI(args[0], i);
      if (em->type != T_MAP) { free(out); free(cds); RERR("zip/create: entry %zu must be a map", i); }
      int fn = 0, fd = 0, fc = 0;
      Val *nv = mget(em, "name", &fn);
      Val *dv = mget(em, "data", &fd);
      Val *cv = mget(em, "compress", &fc);
      if (!fn || nv->type != T_STR) { free(out); free(cds); RERR("zip/create: entry %zu missing 'name' str", i); }
      if (!zip_safe_path_c(SS(nv), SL(nv))) { free(out); free(cds); RERR("zip/create: unsafe entry name '%s'", SS(nv)); }
      int dup = 0; (void)mget(seen, SS(nv), &dup);
      if (dup) { free(out); free(cds); RERR("zip/create: duplicate entry name '%s'", SS(nv)); }
      mput(seen, SS(nv), V_TRUE);
      int want_comp = 1;
      if (fc) {
        if (cv->type != T_BOOL) { free(out); free(cds); RERR("zip/create: 'compress' must be bool"); }
        want_comp = cv->u.b ? 1 : 0;
      }
      u8 *raw = NULL; uz rlen = 0; int raw_alloc = 0;
      if (!fd) {
        raw = (u8 *)""; rlen = 0;
      } else if (dv->type == T_STR) {
        raw = (u8 *)SS(dv); rlen = SL(dv);
      } else if (dv->type == T_LIST) {
        raw = val_list_to_bytes_c("zip/create", dv, &rlen);
        if (!raw) { free(out); free(cds); return V_NIL; }
        raw_alloc = 1;
      } else {
        free(out); free(cds); RERR("zip/create: 'data' must be str or byte list");
      }
      if (rlen > 16777216u || total_uncomp + rlen > 16777216u) {
        if (raw_alloc) free(raw);
        free(out); free(cds);
        RERR("zip/create: total uncompressed size exceeds 16 MiB limit");
      }
      total_uncomp += rlen;
      u32 crc = crc32_buf_c(raw, rlen);
      u16 meth = 0;
      const u8 *pay = raw; uz plen = rlen;
      u8 *gz = NULL;
      if (want_comp && rlen > 0) {
        uz gzl = 0;
        gz = gz_compress_c(raw, rlen, &gzl);
        if (gz && gzl >= 18u && (gzl - 18u) < rlen) {
          meth = 8; pay = gz + 10u; plen = gzl - 18u;
        }
      }
      u32 lhdr_off = (u32)olen;
      u8 sig[4] = {0x50, 0x4b, 0x03, 0x04};
      zip_putn_c(&out, &olen, &ocap, sig, 4);
      zip_put16_c(&out, &olen, &ocap, 20u);
      zip_put16_c(&out, &olen, &ocap, 0x0800u);
      zip_put16_c(&out, &olen, &ocap, meth);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put16_c(&out, &olen, &ocap, 0x0021u);
      zip_put32_c(&out, &olen, &ocap, crc);
      zip_put32_c(&out, &olen, &ocap, (u32)plen);
      zip_put32_c(&out, &olen, &ocap, (u32)rlen);
      zip_put16_c(&out, &olen, &ocap, (u16)SL(nv));
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_putn_c(&out, &olen, &ocap, (const u8 *)SS(nv), SL(nv));
      zip_putn_c(&out, &olen, &ocap, pay, plen);
      cds[i].name = SS(nv); cds[i].nlen = SL(nv);
      cds[i].crc = crc; cds[i].comp_sz = (u32)plen; cds[i].uncomp_sz = (u32)rlen;
      cds[i].method = meth; cds[i].lhdr_off = lhdr_off;
      free(gz);
      if (raw_alloc) free(raw);
    }
    u32 cd_off = (u32)olen;
    for (uz i = 0; i < n; i++) {
      u8 csig[4] = {0x50, 0x4b, 0x01, 0x02};
      zip_putn_c(&out, &olen, &ocap, csig, 4);
      zip_put16_c(&out, &olen, &ocap, 20u);
      zip_put16_c(&out, &olen, &ocap, 20u);
      zip_put16_c(&out, &olen, &ocap, 0x0800u);
      zip_put16_c(&out, &olen, &ocap, cds[i].method);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put16_c(&out, &olen, &ocap, 0x0021u);
      zip_put32_c(&out, &olen, &ocap, cds[i].crc);
      zip_put32_c(&out, &olen, &ocap, cds[i].comp_sz);
      zip_put32_c(&out, &olen, &ocap, cds[i].uncomp_sz);
      zip_put16_c(&out, &olen, &ocap, (u16)cds[i].nlen);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put16_c(&out, &olen, &ocap, 0u);
      zip_put32_c(&out, &olen, &ocap, 0u);
      zip_put32_c(&out, &olen, &ocap, cds[i].lhdr_off);
      zip_putn_c(&out, &olen, &ocap, (const u8 *)cds[i].name, cds[i].nlen);
    }
    u32 cd_sz = (u32)(olen - (uz)cd_off);
    u8 esig[4] = {0x50, 0x4b, 0x05, 0x06};
    zip_putn_c(&out, &olen, &ocap, esig, 4);
    zip_put16_c(&out, &olen, &ocap, 0u);
    zip_put16_c(&out, &olen, &ocap, 0u);
    zip_put16_c(&out, &olen, &ocap, (u16)n);
    zip_put16_c(&out, &olen, &ocap, (u16)n);
    zip_put32_c(&out, &olen, &ocap, cd_sz);
    zip_put32_c(&out, &olen, &ocap, cd_off);
    zip_put16_c(&out, &olen, &ocap, 0u);
    free(cds);
    Val *res = bytes_to_val_list_c(out, olen);
    free(out);
    return res;
  }
  if (IS("zip/list") || IS("zip/extract")) {
    int do_ext = IS("zip/extract");
    CHK_AC(1, 1); EXP_T(0, T_LIST);
    uz n = 0;
    u8 *b = val_list_to_bytes_c(name, args[0], &n);
    if (!b) return V_NIL;
    if (n > 16777216u) { free(b); RERR("%s: input exceeds 16 MiB limit", name); }
    uz eocd = 0;
    int ef = zip_find_eocd_c(b, n, &eocd);
    if (ef == -1) { free(b); RERR("%s: multi-disk ZIP archives are not supported", name); }
    if (ef == 0)  { free(b); RERR("%s: invalid ZIP (missing EOCD)", name); }
    u16 nents = audio_le16_c(b + eocd + 10u);
    u32 cd_sz = audio_le32_c(b + eocd + 12u);
    u32 cd_off = audio_le32_c(b + eocd + 16u);
    if ((uz)cd_off > eocd || (uz)cd_sz > eocd - (uz)cd_off) {
      free(b); RERR("%s: truncated central directory", name);
    }
    if (nents > 4096u) { free(b); RERR("%s: too many entries (limit: 4096)", name); }
    /* Pre-scan all CD entries for bomb guard before inflating any bytes */
    if (do_ext) {
      uz spos = (uz)cd_off, cd_end0 = (uz)cd_off + (uz)cd_sz, decl_tot = 0;
      for (u16 i = 0; i < nents; i++) {
        if (spos + 46u > cd_end0 || b[spos] != 0x50 || b[spos + 1] != 0x4b || b[spos + 2] != 0x01 || b[spos + 3] != 0x02) {
          free(b); RERR("zip/extract: corrupt central directory entry");
        }
        u32 susz = audio_le32_c(b + spos + 24u);
        u16 snl = audio_le16_c(b + spos + 28u);
        u16 sel = audio_le16_c(b + spos + 30u);
        u16 scl = audio_le16_c(b + spos + 32u);
        if ((uz)snl + (uz)sel + (uz)scl > cd_end0 - spos - 46u) {
          free(b); RERR("zip/extract: truncated central directory entry");
        }
        if ((uz)susz > 16777216u || decl_tot + (uz)susz > 16777216u) {
          free(b); RERR("zip/extract: total extracted size exceeds 16 MiB limit");
        }
        decl_tot += (uz)susz;
        spos += 46u + (uz)snl + (uz)sel + (uz)scl;
      }
    }
    Val *out = mkl();
    uz pos = (uz)cd_off, cd_end = (uz)cd_off + (uz)cd_sz;
    uz total_out = 0;
    for (u16 i = 0; i < nents; i++) {
      if (pos + 46u > cd_end || b[pos] != 0x50 || b[pos + 1] != 0x4b || b[pos + 2] != 0x01 || b[pos + 3] != 0x02) {
        free(b); RERR("%s: corrupt central directory entry", name);
      }
      u16 flags = audio_le16_c(b + pos + 8u);
      u16 meth  = audio_le16_c(b + pos + 10u);
      u32 crc   = audio_le32_c(b + pos + 16u);
      u32 csz   = audio_le32_c(b + pos + 20u);
      u32 usz   = audio_le32_c(b + pos + 24u);
      u16 nl    = audio_le16_c(b + pos + 28u);
      u16 el    = audio_le16_c(b + pos + 30u);
      u16 cl    = audio_le16_c(b + pos + 32u);
      u32 loff  = audio_le32_c(b + pos + 42u);
      if ((uz)nl + (uz)el + (uz)cl > cd_end - pos - 46u) {
        free(b); RERR("%s: truncated central directory entry", name);
      }
      const u8 *np = b + pos + 46u;
      pos += 46u + (uz)nl + (uz)el + (uz)cl;
      if (memchr(np, 0, nl) != NULL) { free(b); RERR("%s: NUL byte in entry name", name); }
      if (!do_ext) {
        Val *m = mkm();
        mput(m, "name", mk_str_n((cstr)np, nl));
        mputi(m, "size", (i64)usz);
        mputi(m, "compressed_size", (i64)csz);
        mputs(m, "method", meth == 0 ? "store" : (meth == 8 ? "deflate" : "unknown"));
        mputi(m, "crc32", (i64)crc);
        lpush(out, m);
        continue;
      }
      if (!zip_safe_path_c((cstr)np, nl)) { free(b); RERR("zip/extract: unsafe path traversal in ZIP entry"); }
      if (flags & 1u) { free(b); RERR("zip/extract: encrypted ZIP entries are not supported"); }
      if (meth != 0u && meth != 8u) { free(b); RERR("zip/extract: unsupported compression method %u", (unsigned)meth); }
      if ((uz)loff + 30u > n || b[loff] != 0x50 || b[loff + 1] != 0x4b || b[loff + 2] != 0x03 || b[loff + 3] != 0x04) {
        free(b); RERR("zip/extract: invalid local file header");
      }
      u16 lfl  = audio_le16_c(b + loff + 6u);
      u16 lmt  = audio_le16_c(b + loff + 8u);
      u32 lcrc = audio_le32_c(b + loff + 14u);
      u32 lcsz = audio_le32_c(b + loff + 18u);
      u32 lusz = audio_le32_c(b + loff + 22u);
      u16 lnl  = audio_le16_c(b + loff + 26u);
      u16 lel  = audio_le16_c(b + loff + 28u);
      if ((uz)lnl + (uz)lel > n - (uz)loff - 30u) { free(b); RERR("zip/extract: truncated local file header"); }
      if (lfl & 1u) { free(b); RERR("zip/extract: encrypted ZIP entries are not supported"); }
      if (lmt != meth || lnl != nl || memcmp(b + loff + 30u, np, nl) != 0) {
        free(b); RERR("zip/extract: local header mismatch");
      }
      if ((lfl & 8u) == 0u && (lcrc != crc || lcsz != csz || lusz != usz)) {
        free(b); RERR("zip/extract: local header mismatch");
      }
      uz doff = (uz)loff + 30u + (uz)lnl + (uz)lel;
      if ((uz)csz > n - doff) { free(b); RERR("zip/extract: truncated entry data"); }
      if ((uz)usz > 16777216u || total_out + (uz)usz > 16777216u) {
        free(b); RERR("zip/extract: total extracted size exceeds 16 MiB limit");
      }
      u8 *dec = NULL; uz dlen = 0; int dec_alloc = 0;
      if (meth == 0u) {
        if (csz != usz) { free(b); RERR("zip/extract: stored entry size mismatch"); }
        dec = b + doff; dlen = csz;
      } else {
        GzBitR br; memset(&br, 0, sizeof(br));
        br.buf = b + doff; br.len = csz; br.pos = 0;
        uz dcap = 0;
        int ir = gz_inflate_c(&br, &dec, &dlen, &dcap, 16777216u - total_out);
        if (ir == -2) { free(dec); free(b); RERR("zip/extract: total extracted size exceeds 16 MiB limit"); }
        if (ir != 0 || br.pos != (uz)csz) { free(dec); free(b); RERR("zip/extract: corrupt DEFLATE stream"); }
        dec_alloc = 1;
      }
      if (dlen != (uz)usz || crc32_buf_c(dec, dlen) != crc) {
        if (dec_alloc) free(dec);
        free(b);
        RERR("zip/extract: CRC-32 or size mismatch");
      }
      total_out += dlen;
      Val *m = mkm();
      mput(m, "name", mk_str_n((cstr)np, nl));
      mput(m, "bytes", bytes_to_val_list_c(dec, dlen));
      mputi(m, "size", (i64)dlen);
      mputi(m, "crc32", (i64)crc);
      lpush(out, m);
      if (dec_alloc) free(dec);
    }
    free(b);
    return out;
  }

  /* ---- Strict RFC 3629 UTF-8 Codepoint Primitives (cap: core) ---- */
  FN("utf8/valid?") {
    CHK_AC(1, 1);
    const u8 *buf = NULL; uz len = 0; u8 *alloc = NULL;
    if (args[0]->type == T_STR) {
      buf = (const u8 *)A0S; len = SL(args[0]);
    } else if (args[0]->type == T_LIST) {
      alloc = val_list_to_bytes_c("utf8/valid?", args[0], &len);
      if (!alloc) return V_NIL;
      buf = alloc;
    } else {
      RERR("utf8/valid?: expected str or byte list");
    }
    int ok = utf8_valid_buf_c(buf, len);
    free(alloc);
    return ok ? V_TRUE : V_FALSE;
  }
  FN("utf8/len") {
    REQ1(T_STR);
    const u8 *s = (const u8 *)A0S; uz len = SL(args[0]), pos = 0; i64 cnt = 0;
    while (pos < len) {
      u32 cp = 0; uz adv = 0;
      if (!utf8_decode_one_c(s, len, pos, &cp, &adv)) RERR("utf8/len: invalid UTF-8");
      pos += adv; cnt++;
    }
    return mki(cnt);
  }
  if (IS("utf8/chars") || IS("str/chars")) {
    REQ1(T_STR);
    const u8 *s = (const u8 *)A0S; uz len = SL(args[0]), pos = 0;
    Val *out = mkl();
    while (pos < len) {
      u32 cp = 0; uz adv = 0;
      if (!utf8_decode_one_c(s, len, pos, &cp, &adv)) RERR("%s: invalid UTF-8", name);
      lpush(out, mk_str_n((cstr)(s + pos), adv));
      pos += adv;
    }
    return out;
  }
  FN("utf8/slice") {
    CHK_AC(2, 3); EXP_T(0, T_STR); EXP_T(1, T_INT);
    i64 en_arg = 0;
    if (argc == 3) { EXP_T(2, T_INT); en_arg = args[2]->u.i; }
    const u8 *s = (const u8 *)A0S; uz len = SL(args[0]);
    uz *offs = (uz *)xcalloc(len + 1, sizeof(uz));
    uz pos = 0, nc = 0;
    while (pos < len) {
      u32 cp = 0; uz adv = 0;
      if (!utf8_decode_one_c(s, len, pos, &cp, &adv)) { free(offs); RERR("utf8/slice: invalid UTF-8"); }
      offs[nc++] = pos;
      pos += adv;
    }
    offs[nc] = len;
    i64 nci = (i64)nc;
    i64 st = A1I;
    i64 en = (argc == 3) ? en_arg : nci;
    if (st < 0) st = nci + st;
    if (en < 0) en = nci + en;
    if (st < 0) st = 0;
    if (st > nci) st = nci;
    if (en < st) en = st;
    if (en > nci) en = nci;
    Val *v = mk_str_n((cstr)(s + offs[st]), offs[en] - offs[st]);
    free(offs);
    return v;
  }
  FN("utf8/codepoints") {
    REQ1(T_STR);
    const u8 *s = (const u8 *)A0S; uz len = SL(args[0]), pos = 0;
    Val *out = mkl();
    while (pos < len) {
      u32 cp = 0; uz adv = 0;
      if (!utf8_decode_one_c(s, len, pos, &cp, &adv)) RERR("utf8/codepoints: invalid UTF-8");
      lpush(out, mki((i64)cp));
      pos += adv;
    }
    return out;
  }
  FN("utf8/from-codepoints") {
    REQ1(T_LIST);
    uz n = LL(args[0]);
    if (n > 4194304u) RERR("utf8/from-codepoints: exceeds 4 MiB codepoint limit");
    SB(sb);
    for (uz i = 0; i < n; i++) {
      Val *el = LI(args[0], i);
      if (el->type != T_INT) { free(sb.data); RERR("utf8/from-codepoints: expected int codepoints"); }
      i64 cp = el->u.i;
      if (cp == 0) { free(sb.data); RERR("utf8/from-codepoints: NUL codepoint U+0000 not allowed in strings"); }
      if (cp < 0 || cp > 0x10FFFFLL || (cp >= 0xD800LL && cp <= 0xDFFFLL)) {
        free(sb.data); RERR("utf8/from-codepoints: invalid Unicode scalar value %lld", cp);
      }
      utf8_push_cp_c(&sb, (u32)cp);
    }
    return sb_to_val(&sb);
  }

  /* ---- TOML 1.0 Codec (cap: core) ---- */
  FN("toml/parse") {
    REQ1(T_STR);
    return toml_parse_doc_c(A0S, SL(args[0]));
  }
  FN("toml/encode") {
    REQ1(T_MAP);
    SB(sb);
    if (!toml_emit_table_c(&sb, args[0], "", 0)) { free(sb.data); return V_NIL; }
    return sb_to_val(&sb);
  }

  /* ---- Hiccup XML Parser (cap: core) ---- */
  FN("xml/parse") {
    REQ1(T_STR);
    uz len = SL(args[0]);
    if (len > XML_MAX_BYTES) RERR("xml/parse: input exceeds 4 MiB limit");
    if (!utf8_valid_buf_c((const u8 *)A0S, len)) RERR("xml/parse: invalid UTF-8 input");
    for (uz i = 0; i < len; i++) {
      u8 b = (u8)A0S[i];
      if (b < 0x20u && b != 0x09u && b != 0x0Au && b != 0x0Du)
        RERR("xml/parse: invalid control character in XML input");
    }
    XmlP p = { A0S, len, 0, 0, 0, 0 };
    if (len >= 3 && (u8)A0S[0] == 0xEFu && (u8)A0S[1] == 0xBBu && (u8)A0S[2] == 0xBFu) {
      p.pos = 3; p.bom_end = 3;
    }
    if (!xml_skip_misc_c(&p, 1)) return V_NIL;
    if (p.pos >= p.len || p.s[p.pos] != '<') RERR("xml/parse: expected root element");
    Val *root = xml_parse_elem_c(&p);
    if (!root || g_err) return V_NIL;
    if (!xml_skip_misc_c(&p, 0)) return V_NIL;
    if (p.pos < p.len) RERR("xml/parse: unexpected trailing content after root element");
    return root;
  }

  return V_UNHANDLED;
}
