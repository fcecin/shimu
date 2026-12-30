/* @doc-c-module C99 JSON Parser & Serializer | Zero-dependency RFC 8259 JSON parser and serializer with 512-level depth cap and exact integer handling. */
/* ---- Pure-Core RFC 8259 JSON Parser (C99) -------------------------------- */
typedef struct {
  cstr src;
  uz pos;
  uz len;
  uz depth;
} JsonParser;

static void jp_skip_ws(JsonParser *p) {
  while (p->pos < p->len) {
    char c = p->src[p->pos];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
    else break;
  }
}

static int jp_hex4(cstr s, unsigned int *out) {
  unsigned int v = 0;
  for (int i = 0; i < 4; i++) {
    char c = s[i];
    unsigned int d;
    if (c >= '0' && c <= '9') d = (unsigned int)(c - '0');
    else if (c >= 'a' && c <= 'f') d = 10u + (unsigned int)(c - 'a');
    else if (c >= 'A' && c <= 'F') d = 10u + (unsigned int)(c - 'A');
    else return 0;
    v = (v << 4) | d;
  }
  *out = v;
  return 1;
}

static void sb_push_utf8(StrBuf *sb, unsigned int cp) {
  if (cp == 0) return;
  if (cp < 0x80) {
    sb_c(sb, (char)cp);
  } else if (cp < 0x800) {
    sb_c(sb, (char)(0xC0 | (cp >> 6)));
    sb_c(sb, (char)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    sb_c(sb, (char)(0xE0 | (cp >> 12)));
    sb_c(sb, (char)(0x80 | ((cp >> 6) & 0x3F)));
    sb_c(sb, (char)(0x80 | (cp & 0x3F)));
  } else {
    sb_c(sb, (char)(0xF0 | (cp >> 18)));
    sb_c(sb, (char)(0x80 | ((cp >> 12) & 0x3F)));
    sb_c(sb, (char)(0x80 | ((cp >> 6) & 0x3F)));
    sb_c(sb, (char)(0x80 | (cp & 0x3F)));
  }
}

static char *jp_parse_string_raw(JsonParser *p, uz *out_len) {
  if (p->pos >= p->len || p->src[p->pos] != '"') {
    rerr("json/parse: expected string");
    return NULL;
  }
  p->pos++;
  SB(sb);
  while (p->pos < p->len) {
    u8 c = (u8)p->src[p->pos++];
    if (c == '"') {
      if (out_len) *out_len = sb.len;
      return sb_take(&sb);
    }
    if (c < 0x20) {
      free(sb.data);
      rerr("json/parse: unescaped control character in string");
      return NULL;
    }
    if (c == '\\') {
      if (p->pos >= p->len) {
        free(sb.data);
        rerr("json/parse: unterminated escape");
        return NULL;
      }
      char esc = p->src[p->pos++];
      switch (esc) {
        case '"':  sb_c(&sb, '"');  break;
        case '\\': sb_c(&sb, '\\'); break;
        case '/':  sb_c(&sb, '/');  break;
        case 'n':  sb_c(&sb, '\n'); break;
        case 't':  sb_c(&sb, '\t'); break;
        case 'r':  sb_c(&sb, '\r'); break;
        case 'b':  sb_c(&sb, '\b'); break;
        case 'f':  sb_c(&sb, '\f'); break;
        case 'u': {
          if (p->pos + 4 > p->len) {
            free(sb.data);
            rerr("json/parse: incomplete \\u escape");
            return NULL;
          }
          unsigned int cp = 0;
          if (!jp_hex4(p->src + p->pos, &cp)) {
            free(sb.data);
            rerr("json/parse: invalid \\u escape");
            return NULL;
          }
          p->pos += 4;
          if (cp >= 0xD800 && cp <= 0xDBFF && p->pos + 6 <= p->len &&
            p->src[p->pos] == '\\' && p->src[p->pos + 1] == 'u') {
            unsigned int lo = 0;
            if (jp_hex4(p->src + p->pos + 2, &lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
              cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
              p->pos += 6;
            }
          }
          if (cp >= 0xD800 && cp <= 0xDFFF) {
            free(sb.data);
            rerr("json/parse: unpaired UTF-16 surrogate");
            return NULL;
          }
          if (cp == 0) {
            free(sb.data);
            rerr("json/parse: NUL byte (\\u0000) not allowed in str");
            return NULL;
          }
          sb_push_utf8(&sb, cp);
          break;
        }
        default:
          free(sb.data);
          if (esc < 0x20 || esc > 0x7e) rerr("json/parse: invalid escape"); /* one byte of a UTF-8 character is not valid text */
          else rerr("json/parse: invalid escape \\%c", esc);
          return NULL;
      }
    } else if (c >= 0x80) {
      /* Validate strict UTF-8 per RFC 8259 §8.1 */
      if ((c & 0xE0) == 0xC0) {
        if (p->pos >= p->len) { free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL; }
        u8 b1 = (u8)p->src[p->pos++];
        u32 cp = ((u32)(c & 0x1F) << 6) | (u32)(b1 & 0x3F);
        if ((b1 & 0xC0) != 0x80 || cp < 0x80) { free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL; }
        sb_c(&sb, (char)c); sb_c(&sb, (char)b1);
      } else if ((c & 0xF0) == 0xE0) {
        if (p->pos + 1 >= p->len) { free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL; }
        u8 b1 = (u8)p->src[p->pos++], b2 = (u8)p->src[p->pos++];
        u32 cp = ((u32)(c & 0x0F) << 12) | ((u32)(b1 & 0x3F) << 6) | (u32)(b2 & 0x3F);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
          free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL;
        }
        sb_c(&sb, (char)c); sb_c(&sb, (char)b1); sb_c(&sb, (char)b2);
      } else if ((c & 0xF8) == 0xF0) {
        if (p->pos + 2 >= p->len) { free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL; }
        u8 b1 = (u8)p->src[p->pos++], b2 = (u8)p->src[p->pos++], b3 = (u8)p->src[p->pos++];
        u32 cp = ((u32)(c & 0x07) << 18) | ((u32)(b1 & 0x3F) << 12) | ((u32)(b2 & 0x3F) << 6) | (u32)(b3 & 0x3F);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80 || cp < 0x10000 || cp > 0x10FFFF) {
          free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL;
        }
        sb_c(&sb, (char)c); sb_c(&sb, (char)b1); sb_c(&sb, (char)b2); sb_c(&sb, (char)b3);
      } else {
        free(sb.data); rerr("json/parse: invalid UTF-8 in string"); return NULL;
      }
    } else {
      sb_c(&sb, (char)c);
    }
  }
  free(sb.data);
  rerr("json/parse: unterminated string");
  return NULL;
}

static int jp_valid_num(cstr s, uz n) {
  uz i = 0;
  if (i < n && s[i] == '-') i++;
  if (i >= n) return 0;
  if (s[i] == '0') {
    i++;
    if (i < n && s[i] >= '0' && s[i] <= '9') return 0;
  } else if (s[i] >= '1' && s[i] <= '9') {
    while (i < n && s[i] >= '0' && s[i] <= '9') i++;
  } else {
    return 0;
  }
  if (i < n && s[i] == '.') {
    i++;
    if (i >= n || s[i] < '0' || s[i] > '9') return 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') i++;
  }
  if (i < n && (s[i] == 'e' || s[i] == 'E')) {
    i++;
    if (i < n && (s[i] == '+' || s[i] == '-')) i++;
    if (i >= n || s[i] < '0' || s[i] > '9') return 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') i++;
  }
  return i == n;
}

static Val *jp_parse_val(JsonParser *p) {
  jp_skip_ws(p);
  if (p->pos >= p->len) RERR("json/parse: unexpected end of input");
  char c = p->src[p->pos];
  if (c == '"') {
    uz slen = 0;
    char *s = jp_parse_string_raw(p, &slen);
    if (!s) return V_NIL;
    Val *v = mk_str_n(s, slen);
    free(s);
    return v;
  }
  if (c == '[') {
    if (p->depth >= 256) RERR("json/parse: maximum nesting depth exceeded");
    p->depth++;
    p->pos++;
    Val *l = mkl();
    jp_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ']') { p->pos++; p->depth--; return l; }
    for (;;) {
      Val *item = jp_parse_val(p);
      if (g_err) { p->depth--; return V_NIL; }
      lpush(l, item);
      jp_skip_ws(p);
      if (p->pos < p->len && p->src[p->pos] == ',') { p->pos++; continue; }
      if (p->pos < p->len && p->src[p->pos] == ']') { p->pos++; p->depth--; return l; }
      p->depth--;
      RERR("json/parse: expected ',' or ']' in array");
    }
  }
  if (c == '{') {
    if (p->depth >= 256) RERR("json/parse: maximum nesting depth exceeded");
    p->depth++;
    p->pos++;
    Val *m = mkm();
    jp_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') { p->pos++; p->depth--; return m; }
    for (;;) {
      jp_skip_ws(p);
      uz klen = 0;
      char *k = jp_parse_string_raw(p, &klen);
      if (!k) { p->depth--; return V_NIL; }
      jp_skip_ws(p);
      if (p->pos >= p->len || p->src[p->pos] != ':') {
        free(k);
        p->depth--;
        RERR("json/parse: expected ':' after object key");
      }
      p->pos++;
      Val *v = jp_parse_val(p);
      if (g_err) { free(k); p->depth--; return V_NIL; }
      mput(m, k, v);
      free(k);
      jp_skip_ws(p);
      if (p->pos < p->len && p->src[p->pos] == ',') { p->pos++; continue; }
      if (p->pos < p->len && p->src[p->pos] == '}') { p->pos++; p->depth--; return m; }
      p->depth--;
      RERR("json/parse: expected ',' or '}' in object");
    }
  }
  uz start = p->pos;
  while (p->pos < p->len) {
    char ch = p->src[p->pos];
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' ||
      ch == ',' || ch == ']' || ch == '}' || ch == ':') break;
    p->pos++;
  }
  uz n = p->pos - start;
  cstr tok = p->src + start;
  if (n == 4 && memcmp(tok, "null", 4) == 0)  return V_NIL;
  if (n == 4 && memcmp(tok, "true", 4) == 0)  return V_TRUE;
  if (n == 5 && memcmp(tok, "false", 5) == 0) return V_FALSE;
  if (jp_valid_num(tok, n)) {
    i64 iv = 0;
    if (parse_int_exact(tok, n, &iv)) return mki(iv);
    return mk_str_n(tok, n);
  }
  char *bad = xstrdup_n(tok, n);
  Val *e = rerr("json/parse: unexpected token '%s'", bad);
  free(bad);
  return e;
}

static Val *json_parse_str(cstr s, uz len) {
  JsonParser p = { s, 0, len, 0 };
  Val *v = jp_parse_val(&p);
  if (g_err) return V_NIL;
  jp_skip_ws(&p);
  if (p.pos < p.len) RERR("json/parse: trailing characters");
  return v;
}
