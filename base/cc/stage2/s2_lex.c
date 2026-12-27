/* ============================================================================
 * base/cc/stage2/s2_lex.c — C99 Lexer & IEEE-754 Float/Double Literal Parser
 * ============================================================================ */

#include "s2.h"

/* Software IEEE-754 double parser (exact, zero libm dependency for Stage-1!) */
static double s2_pow10(int exp) {
  double r = 1.0;
  double b = 10.0;
  int neg = 0;
  if (exp < 0) { neg = 1; exp = -exp; }
  while (exp > 0) {
    if (exp & 1) r = r * b;
    b = b * b;
    exp >>= 1;
  }
  return neg ? (1.0 / r) : r;
}

s2_u64 s2_parse_double_bits(const char *s, long len) {
  double val = 0.0;
  double frac = 0.1;
  int exp = 0;
  int eneg = 0;
  long i = 0;
  union { double d; s2_u64 u; } u;
  while (i < len && s[i] >= '0' && s[i] <= '9') {
    val = val * 10.0 + (double)(s[i] - '0');
    i++;
  }
  if (i < len && s[i] == '.') {
    i++;
    while (i < len && s[i] >= '0' && s[i] <= '9') {
      val = val + (double)(s[i] - '0') * frac;
      frac = frac * 0.1;
      i++;
    }
  }
  if (i < len && (s[i] == 'e' || s[i] == 'E')) {
    i++;
    if (i < len && s[i] == '-') { eneg = 1; i++; }
    else if (i < len && s[i] == '+') { i++; }
    while (i < len && s[i] >= '0' && s[i] <= '9') {
      exp = exp * 10 + (s[i] - '0');
      i++;
    }
    if (eneg) exp = -exp;
    val = val * s2_pow10(exp);
  }
  u.d = val;
  return u.u;
}

s2_u64 s2_double_to_float_bits(s2_u64 dbits) {
  union { double d; s2_u64 u; } du;
  union { float f; unsigned int u; } fu;
  du.u = dbits;
  fu.f = (float)du.d;
  return (s2_u64)fu.u;
}

static void tok_push(int kind, char *sval, long slen, s2_u64 ival, s2_u64 fbits, char *file, long line) {
  S2Tok *t;
  if (G_HAD_ERR && kind != S2TK_EOF) return;
#ifdef S2_EMBEDDED
  if (G_NTOKS >= 524288L && kind != S2TK_EOF) {
    s2_die_at(file, line, "token count limit exceeded");
    return;
  }
#endif
  if (G_NTOKS >= G_CTOKS) {
    long nc = G_CTOKS ? G_CTOKS * 2 : 4096;
    S2Tok *np = (S2Tok *)s2_realloc(G_TOKS, nc * (long)sizeof(S2Tok));
    if (!np) return;
    G_TOKS = np;
    G_CTOKS = nc;
  }
  t = &G_TOKS[G_NTOKS++];
  t->kind = kind;
  t->sval = sval;
  t->slen = slen;
  t->ival = ival;
  t->fbits = fbits;
  t->file = file;
  t->line = line;
}

static int lex_kw(const char *s, long n) {
  if (n == 2) {
    if (memcmp(s, "if", 2) == 0) return S2KW_IF;
    if (memcmp(s, "do", 2) == 0) return S2KW_DO;
  } else if (n == 3) {
    if (memcmp(s, "int", 3) == 0) return S2KW_INT;
    if (memcmp(s, "for", 3) == 0) return S2KW_FOR;
    if (memcmp(s, "asm", 3) == 0) return S2KW_ASM;
  } else if (n == 4) {
    if (memcmp(s, "void", 4) == 0) return S2KW_VOID;
    if (memcmp(s, "char", 4) == 0) return S2KW_CHAR;
    if (memcmp(s, "long", 4) == 0) return S2KW_LONG;
    if (memcmp(s, "else", 4) == 0) return S2KW_ELSE;
    if (memcmp(s, "case", 4) == 0) return S2KW_CASE;
    if (memcmp(s, "enum", 4) == 0) return S2KW_ENUM;
    if (memcmp(s, "auto", 4) == 0) return S2KW_AUTO;
    if (memcmp(s, "goto", 4) == 0) return S2KW_GOTO;
  } else if (n == 5) {
    if (memcmp(s, "short", 5) == 0) return S2KW_SHORT;
    if (memcmp(s, "float", 5) == 0) return S2KW_FLOAT;
    if (memcmp(s, "const", 5) == 0) return S2KW_CONST;
    if (memcmp(s, "while", 5) == 0) return S2KW_WHILE;
    if (memcmp(s, "break", 5) == 0) return S2KW_BREAK;
    if (memcmp(s, "union", 5) == 0) return S2KW_UNION;
    if (memcmp(s, "_Bool", 5) == 0) return S2KW_BOOL;
  } else if (n == 6) {
    if (memcmp(s, "return", 6) == 0) return S2KW_RETURN;
    if (memcmp(s, "struct", 6) == 0) return S2KW_STRUCT;
    if (memcmp(s, "sizeof", 6) == 0) return S2KW_SIZEOF;
    if (memcmp(s, "static", 6) == 0) return S2KW_STATIC;
    if (memcmp(s, "extern", 6) == 0) return S2KW_EXTERN;
    if (memcmp(s, "signed", 6) == 0) return S2KW_SIGNED;
    if (memcmp(s, "double", 6) == 0) return S2KW_DOUBLE;
    if (memcmp(s, "switch", 6) == 0) return S2KW_SWITCH;
    if (memcmp(s, "inline", 6) == 0) return S2KW_INLINE;
  } else if (n == 7) {
    if (memcmp(s, "typedef", 7) == 0) return S2KW_TYPEDEF;
    if (memcmp(s, "default", 7) == 0) return S2KW_DEFAULT;
    if (memcmp(s, "__asm__", 7) == 0) return S2KW_ASM;
  } else if (n == 8) {
    if (memcmp(s, "unsigned", 8) == 0) return S2KW_UNSIGNED;
    if (memcmp(s, "continue", 8) == 0) return S2KW_CONTINUE;
    if (memcmp(s, "volatile", 8) == 0) return S2KW_VOLATILE;
    if (memcmp(s, "register", 8) == 0) return S2KW_REGISTER;
    if (memcmp(s, "restrict", 8) == 0) return S2KW_RESTRICT;
    if (memcmp(s, "__inline", 8) == 0) return S2KW_INLINE;
    if (memcmp(s, "offsetof", 8) == 0) return S2KW_OFFSETOF;
  } else if (n == 9) {
    if (memcmp(s, "__const__", 9) == 0) return S2KW_CONST;
  } else if (n == 10) {
    if (memcmp(s, "__inline__", 10) == 0) return S2KW_INLINE;
    if (memcmp(s, "__restrict", 10) == 0) return S2KW_RESTRICT;
  } else if (n == 12) {
    if (memcmp(s, "__restrict__", 12) == 0) return S2KW_RESTRICT;
    if (memcmp(s, "__volatile__", 12) == 0) return S2KW_VOLATILE;
  } else if (n == 13) {
    if (memcmp(s, "__attribute__", 13) == 0) return S2KW_ATTR;
    if (memcmp(s, "__extension__", 13) == 0) return S2KW_EXTENSION;
  } else if (n == 16) {
    if (memcmp(s, "__builtin_va_arg", 16) == 0) return S2KW_VA_ARG;
    if (memcmp(s, "__builtin_va_end", 16) == 0) return S2KW_VA_END;
  } else if (n == 17) {
    if (memcmp(s, "__builtin_va_copy", 17) == 0) return S2KW_VA_COPY;
    if (memcmp(s, "__builtin_bswap32", 17) == 0) return S2KW_BSWAP32;
    if (memcmp(s, "__builtin_bswap64", 17) == 0) return S2KW_BSWAP64;
  } else if (n == 18) {
    if (memcmp(s, "__builtin_va_start", 18) == 0) return S2KW_VA_START;
    if (memcmp(s, "__builtin_offsetof", 18) == 0) return S2KW_OFFSETOF;
  }
  return S2TK_IDENT;
}

static int lex_esc(const char *s, long len, long *ip) {
  long i = *ip;
  char c;
  if (i >= len) return 0;
  c = s[i++];
  if (c == 'n') { *ip = i; return '\n'; }
  if (c == 't') { *ip = i; return '\t'; }
  if (c == 'r') { *ip = i; return '\r'; }
  if (c == 'b') { *ip = i; return '\b'; }
  if (c == 'f') { *ip = i; return '\f'; }
  if (c == 'v') { *ip = i; return '\v'; }
  if (c == 'a') { *ip = i; return '\a'; }
  if (c == '\\') { *ip = i; return '\\'; }
  if (c == '\'') { *ip = i; return '\''; }
  if (c == '"') { *ip = i; return '"'; }
  if (c == '?') { *ip = i; return '?'; }
  if (c == 'x') {
    int v = 0;
    while (i < len) {
      char h = s[i];
      if (h >= '0' && h <= '9') { v = v * 16 + (h - '0'); i++; }
      else if (h >= 'a' && h <= 'f') { v = v * 16 + (h - 'a' + 10); i++; }
      else if (h >= 'A' && h <= 'F') { v = v * 16 + (h - 'A' + 10); i++; }
      else break;
    }
    *ip = i;
    return v & 255;
  }
  if (c >= '0' && c <= '7') {
    int v = c - '0';
    int cnt = 1;
    while (cnt < 3 && i < len && s[i] >= '0' && s[i] <= '7') {
      v = v * 8 + (s[i++] - '0');
      cnt++;
    }
    *ip = i;
    return v & 255;
  }
  *ip = i;
  return (unsigned char)c;
}

static int lex_is_id0(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}
static int lex_is_id(int c) {
  return lex_is_id0(c) || (c >= '0' && c <= '9');
}

void lex_reset(void) {
  G_NTOKS = 0;
  G_POS = 0;
}

void lex_all(const char *src, long len, const char *fname) {
  long i = 0;
  long line = 1;
  char *cur_file = s2_strdup(fname ? fname : "<input>");

  while (i < len) {
    unsigned char c = (unsigned char)src[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { i++; continue; }
    if (c == '\n') { line++; i++; continue; }

    /* Handle #line markers and #pragma pack(...) */
    if (c == '#') {
      long ls = i + 1;
      long le = ls;
      while (le < len && src[le] != '\n') le++;
      while (ls < le && (src[ls] == ' ' || src[ls] == '\t')) ls++;
      if (le - ls >= 4 && memcmp(src + ls, "line", 4) == 0 && (ls + 4 == le || src[ls + 4] == ' ')) {
        long p = ls + 4;
        long nl = 0;
        while (p < le && (src[p] == ' ' || src[p] == '\t')) p++;
        while (p < le && src[p] >= '0' && src[p] <= '9') { nl = nl * 10 + (src[p++] - '0'); }
        while (p < le && (src[p] == ' ' || src[p] == '\t')) p++;
        if (p < le && src[p] == '"') {
          long qs = ++p;
          while (p < le && src[p] != '"') p++;
          cur_file = s2_strndup(src + qs, p - qs);
        }
        line = nl;
        i = (le < len) ? le + 1 : le;
        continue;
      }
      if (le - ls >= 6 && memcmp(src + ls, "pragma", 6) == 0) {
        /* Emit special pragma pack token or handle at parse time via synthetic keyword?
           Handle directly as token '#' followed by 'pack' ... wait: easier to emit special token!
           Actually even simpler: parse #pragma pack right here if we track it at parse time?
           No! Lexing happens BEFORE parsing, so emit a synthetic token '#' + int val! */
        long p = ls + 6;
        while (p < le && (src[p] == ' ' || src[p] == '\t')) p++;
        if (le - p >= 4 && memcmp(src + p, "pack", 4) == 0) {
          p += 4;
          while (p < le && (src[p] == ' ' || src[p] == '\t')) p++;
          if (p < le && src[p] == '(') {
            p++;
            while (p < le && (src[p] == ' ' || src[p] == '\t')) p++;
            if (le - p >= 4 && memcmp(src + p, "push", 4) == 0) {
              long pv = 0;
              p += 4;
              while (p < le && (src[p] == ' ' || src[p] == '\t' || src[p] == ',')) p++;
              while (p < le && src[p] >= '0' && src[p] <= '9') { pv = pv * 10 + (src[p++] - '0'); }
              tok_push('#', "push", 4, (s2_u64)pv, (s2_u64)0, cur_file, line);
            } else if (le - p >= 3 && memcmp(src + p, "pop", 3) == 0) {
              tok_push('#', "pop", 3, (s2_u64)0, (s2_u64)0, cur_file, line);
            } else if (p < le && src[p] >= '0' && src[p] <= '9') {
              long pv = 0;
              while (p < le && src[p] >= '0' && src[p] <= '9') { pv = pv * 10 + (src[p++] - '0'); }
              tok_push('#', "set", 3, (s2_u64)pv, (s2_u64)0, cur_file, line);
            } else {
              tok_push('#', "set", 3, (s2_u64)0, (s2_u64)0, cur_file, line);
            }
          }
        }
      }
      i = (le < len) ? le + 1 : le;
      line++;
      continue;
    }

    /* String literal (with adjacent literal concatenation!) */
    if (c == '"') {
      S2Buf sb;
      long sline = line;
      buf_init(&sb);
      for (;;) {
        i++; /* skip opening '"' */
        while (i < len && src[i] != '"') {
          if (src[i] == '\\') { i++; buf_b(&sb, lex_esc(src, len, &i)); }
          else { if (src[i] == '\n') line++; buf_b(&sb, (unsigned char)src[i++]); }
        }
        if (i < len && src[i] == '"') i++;
        /* Peek ahead past whitespace/newlines for another string literal */
        {
          long j = i;
          long nlines = 0;
          while (j < len && (src[j] == ' ' || src[j] == '\t' || src[j] == '\r' || src[j] == '\n')) {
            if (src[j] == '\n') nlines++;
            j++;
          }
          if (j < len && src[j] == '"') {
            i = j; line += nlines;
            continue;
          }
        }
        break;
      }
      buf_b(&sb, 0);
      tok_push(S2TK_STR, (char *)sb.d, sb.len - 1, (s2_u64)0, (s2_u64)0, cur_file, sline);
      continue;
    }

    /* Char literal */
    if (c == '\'') {
      s2_u64 v = 0;
      long sline = line;
      i++;
      while (i < len && src[i] != '\'') {
        int ch;
        if (src[i] == '\\') { i++; ch = lex_esc(src, len, &i); }
        else { ch = (unsigned char)src[i++]; }
        v = (v << 8) | (s2_u64)(unsigned char)ch;
      }
      if (i < len && src[i] == '\'') i++;
      tok_push(S2TK_INT, NULL, 0, v, (s2_u64)0, cur_file, sline);
      continue;
    }

    /* Number literal */
    if ((c >= '0' && c <= '9') || (c == '.' && i + 1 < len && src[i + 1] >= '0' && src[i + 1] <= '9')) {
      long st = i;
      int is_hex = 0;
      int is_flt = 0;
      int is_u = 0;
      int is_l = 0;
      int is_f = 0;
      s2_u64 iv = 0;
      if (c == '0' && i + 1 < len && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
        is_hex = 1;
        i += 2;
        while (i < len) {
          char h = src[i];
          if (h >= '0' && h <= '9') { iv = iv * (s2_u64)16 + (s2_u64)(h - '0'); i++; }
          else if (h >= 'a' && h <= 'f') { iv = iv * (s2_u64)16 + (s2_u64)(h - 'a' + 10); i++; }
          else if (h >= 'A' && h <= 'F') { iv = iv * (s2_u64)16 + (s2_u64)(h - 'A' + 10); i++; }
          else break;
        }
      } else {
        while (i < len && src[i] >= '0' && src[i] <= '9') i++;
        if (i < len && src[i] == '.') {
          is_flt = 1; i++;
          while (i < len && src[i] >= '0' && src[i] <= '9') i++;
        }
        if (i < len && (src[i] == 'e' || src[i] == 'E')) {
          is_flt = 1; i++;
          if (i < len && (src[i] == '+' || src[i] == '-')) i++;
          while (i < len && src[i] >= '0' && src[i] <= '9') i++;
        }
      }
      if (is_flt) {
        long flen = i - st;
        s2_u64 db;
        if (i < len && (src[i] == 'f' || src[i] == 'F')) { is_f = 1; i++; }
        else if (i < len && (src[i] == 'l' || src[i] == 'L')) { i++; }
        db = s2_parse_double_bits(src + st, flen);
        if (is_f) tok_push(S2TK_FLOAT, NULL, 0, (s2_u64)0, s2_double_to_float_bits(db), cur_file, line);
        else tok_push(S2TK_DOUBLE, NULL, 0, (s2_u64)0, db, cur_file, line);
        continue;
      }
      if (!is_hex) {
        long p = st;
        if (src[st] == '0' && i - st > 1) {
          while (p < i) { iv = iv * (s2_u64)8 + (s2_u64)(src[p++] - '0'); }
        } else {
          while (p < i) { iv = iv * (s2_u64)10 + (s2_u64)(src[p++] - '0'); }
        }
      }
      while (i < len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) {
        if (src[i] == 'u' || src[i] == 'U') is_u = 1;
        else is_l++;
        i++;
      }
      if (is_u) {
        int force64 = (is_l >= 2) || (is_l == 1 && (s2_long_size() == 8 || G_TARGET == TGT_WIN_X64));
        int tk = (force64 || iv > (s2_u64)0xFFFFFFFFUL) ? S2TK_ULONG : S2TK_UINT;
        tok_push(tk, NULL, 0, iv, (s2_u64)0, cur_file, line);
      } else {
        int is_oct = (!is_hex && src[st] == '0' && i - st > 1);
        int force64 = (is_l >= 2) || (is_l == 1 && (s2_long_size() == 8 || G_TARGET == TGT_WIN_X64));
        int tk = S2TK_INT;
        if (force64 || iv > (s2_u64)0x7FFFFFFFUL) {
          if (iv > S2_U64_C(0x7FFFFFFFUL, 0xFFFFFFFFUL)) tk = S2TK_ULONG;
          else if ((is_hex || is_oct) && !force64 && iv <= (s2_u64)0xFFFFFFFFUL) tk = S2TK_UINT;
          else tk = S2TK_LONG;
        }
        tok_push(tk, NULL, 0, iv, (s2_u64)0, cur_file, line);
      }
      continue;
    }

    /* Identifier or keyword */
    if (lex_is_id0(c)) {
      long st = i;
      int kw;
      while (i < len && lex_is_id((unsigned char)src[i])) i++;
      /* Wide string/char prefix L"..." or L'...' -> treat as normal string/char */
      if (i - st == 1 && src[st] == 'L' && i < len && (src[i] == '"' || src[i] == '\'')) {
        continue;
      }
      kw = lex_kw(src + st, i - st);
      if (kw == S2TK_IDENT) {
        tok_push(S2TK_IDENT, s2_strndup(src + st, i - st), i - st, 0UL, 0UL, cur_file, line);
      } else {
        tok_push(kw, NULL, 0, 0UL, 0UL, cur_file, line);
      }
      continue;
    }

    /* 3-char punctuators */
    if (i + 2 < len) {
      if (src[i] == '.' && src[i + 1] == '.' && src[i + 2] == '.') { tok_push(S2TK_ELLIPSIS, NULL, 0, 0, 0, cur_file, line); i += 3; continue; }
      if (src[i] == '<' && src[i + 1] == '<' && src[i + 2] == '=') { tok_push(S2TK_SHLEQ, NULL, 0, 0, 0, cur_file, line); i += 3; continue; }
      if (src[i] == '>' && src[i + 1] == '>' && src[i + 2] == '=') { tok_push(S2TK_SHREQ, NULL, 0, 0, 0, cur_file, line); i += 3; continue; }
    }

    /* 2-char punctuators */
    if (i + 1 < len) {
      char c1 = src[i], c2 = src[i + 1];
      int mk = 0;
      if (c1 == '=' && c2 == '=') mk = S2TK_EQ;
      else if (c1 == '!' && c2 == '=') mk = S2TK_NE;
      else if (c1 == '<' && c2 == '=') mk = S2TK_LE;
      else if (c1 == '>' && c2 == '=') mk = S2TK_GE;
      else if (c1 == '&' && c2 == '&') mk = S2TK_AND;
      else if (c1 == '|' && c2 == '|') mk = S2TK_OR;
      else if (c1 == '<' && c2 == '<') mk = S2TK_SHL;
      else if (c1 == '>' && c2 == '>') mk = S2TK_SHR;
      else if (c1 == '+' && c2 == '+') mk = S2TK_INC;
      else if (c1 == '-' && c2 == '-') mk = S2TK_DEC;
      else if (c1 == '-' && c2 == '>') mk = S2TK_ARROW;
      else if (c1 == '+' && c2 == '=') mk = S2TK_ADDEQ;
      else if (c1 == '-' && c2 == '=') mk = S2TK_SUBEQ;
      else if (c1 == '*' && c2 == '=') mk = S2TK_MULEQ;
      else if (c1 == '/' && c2 == '=') mk = S2TK_DIVEQ;
      else if (c1 == '%' && c2 == '=') mk = S2TK_MODEQ;
      else if (c1 == '&' && c2 == '=') mk = S2TK_ANDEQ;
      else if (c1 == '|' && c2 == '=') mk = S2TK_OREQ;
      else if (c1 == '^' && c2 == '=') mk = S2TK_XOREQ;
      if (mk) {
        tok_push(mk, NULL, 0, 0, 0, cur_file, line);
        i += 2;
        continue;
      }
    }

    /* Single-char punctuator (reject embedded NUL byte) */
    if (c == 0) {
      s2_die_at(cur_file, line, "unexpected NUL byte in source");
      break;
    }
    tok_push((int)c, NULL, 0, 0, 0, cur_file, line);
    i++;
  }

  tok_push(S2TK_EOF, NULL, 0, 0, 0, cur_file, line);
}
