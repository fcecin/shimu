/* ============================================================================
 * base/cc/stage2/s2_pp.c — Full C99 Preprocessor (Strict C89 Implementation)
 *
 * Supports:
 *   #include "file" / <file> (relative to current file & -I search paths)
 *   #define (object-like, function-like, variadic ... / __VA_ARGS__)
 *   # stringification, ## token pasting, Blue Paint hide sets
 *   #undef, #ifdef, #ifndef, #if, #elif, #else, #endif (full C99 #if exprs)
 *   #line, #error, #pragma pack(push, N) / #pragma pack(pop)
 *   __FILE__, __LINE__, __COUNTER__, predefined target macros
 * ============================================================================ */

#include "s2.h"

static S2Macro *G_MACS;
static long     G_NMACS;
static long     G_CMACS;
static long     G_PP_COUNTER;

/* Hide-set stack for C89/C99 Blue Paint recursion prevention */
static char *G_HIDE[128];
static int   G_NHIDE;

static int pp_is_id0(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static int pp_is_id(int c) {
  return pp_is_id0(c) || (c >= '0' && c <= '9');
}
static int pp_is_sp(int c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v';
}

static int pp_is_hidden(const char *name) {
  int i;
  for (i = 0; i < G_NHIDE; i++) {
    if (strcmp(G_HIDE[i], name) == 0) return 1;
  }
  return 0;
}

static S2Macro *pp_find_macro(const char *name) {
  long i;
  for (i = G_NMACS - 1; i >= 0; i--) {
    if (G_MACS[i].defined && strcmp(G_MACS[i].name, name) == 0) {
      return &G_MACS[i];
    }
  }
  return NULL;
}

static void pp_undef(const char *name) {
  long i;
  for (i = 0; i < G_NMACS; i++) {
    if (G_MACS[i].defined && strcmp(G_MACS[i].name, name) == 0) {
      G_MACS[i].defined = 0;
    }
  }
}

static void pp_define_raw(const char *name, const char *body, char **params, int nparams, int is_vararg) {
  S2Macro *m;
  long i;
  for (i = 0; i < G_NMACS; i++) {
    if (strcmp(G_MACS[i].name, name) == 0) {
      m = &G_MACS[i];
      m->body = s2_strdup(body);
      m->params = params;
      m->nparams = nparams;
      m->is_vararg = is_vararg;
      m->defined = 1;
      return;
    }
  }
  if (G_NMACS >= G_CMACS) {
    long nc = G_CMACS ? G_CMACS * 2 : 256;
    S2Macro *np = (S2Macro *)s2_realloc(G_MACS, nc * (long)sizeof(S2Macro));
    if (!np) return;
    G_MACS = np;
    G_CMACS = nc;
  }
  m = &G_MACS[G_NMACS++];
  m->name = s2_strdup(name);
  m->body = s2_strdup(body);
  m->params = params;
  m->nparams = nparams;
  m->is_vararg = is_vararg;
  m->defined = 1;
}

static int G_PP_DEPTH = 0;

void pp_init(void) {
  G_MACS = NULL;
  G_NMACS = 0;
  G_CMACS = 0;
  G_PP_COUNTER = 0;
  G_NHIDE = 0;
  G_PP_DEPTH = 0;
}

void pp_reset_macros(void) {
  G_NMACS = 0;
  G_NHIDE = 0;
  G_PP_DEPTH = 0;
}

void pp_define_cli(const char *arg) {
  const char *eq = strchr(arg, '=');
  if (eq) {
    char *nm = s2_strndup(arg, (long)(eq - arg));
    pp_define_raw(nm, eq + 1, NULL, -1, 0);
  } else {
    pp_define_raw(arg, "1", NULL, -1, 0);
  }
}

void pp_undef_cli(const char *name) {
  pp_undef(name);
}

void pp_define_target_macros(void) {
  pp_define_raw("__STDC__", "1", NULL, -1, 0);
  pp_define_raw("__STDC_HOSTED__", (G_TARGET == TGT_WASM32 && G_REACTOR) ? "0" : "1", NULL, -1, 0);
  pp_define_raw("__STDC_VERSION__", "199901L", NULL, -1, 0);
  pp_define_raw("__SHIMU_STAGE2__", "1", NULL, -1, 0);
  if (G_STATIC) pp_define_raw("__S1_STATIC__", "1", NULL, -1, 0);
  pp_define_raw("__SIZEOF_POINTER__", (s2_ptr_size() == 4) ? "4" : "8", NULL, -1, 0);
  pp_define_raw("__SIZEOF_SIZE_T__", (s2_ptr_size() == 4) ? "4" : "8", NULL, -1, 0);
  pp_define_raw("__SIZEOF_LONG__", (s2_long_size() == 4) ? "4" : "8", NULL, -1, 0);
  pp_define_raw("__SIZEOF_INT__", "4", NULL, -1, 0);
  pp_define_raw("__SIZEOF_SHORT__", "2", NULL, -1, 0);
  pp_define_raw("__SIZEOF_LONG_LONG__", "8", NULL, -1, 0);
  pp_define_raw("__BYTE_ORDER__", "1234", NULL, -1, 0);
  pp_define_raw("__ORDER_LITTLE_ENDIAN__", "1234", NULL, -1, 0);
  pp_define_raw("__ORDER_BIG_ENDIAN__", "4321", NULL, -1, 0);
  pp_define_raw("__LITTLE_ENDIAN__", "1", NULL, -1, 0);

  if (G_TARGET == TGT_LINUX_X64) {
    pp_define_raw("__linux__", "1", NULL, -1, 0);
    pp_define_raw("__linux", "1", NULL, -1, 0);
    pp_define_raw("__unix__", "1", NULL, -1, 0);
    pp_define_raw("__unix", "1", NULL, -1, 0);
    pp_define_raw("__x86_64__", "1", NULL, -1, 0);
    pp_define_raw("__amd64__", "1", NULL, -1, 0);
    pp_define_raw("__LP64__", "1", NULL, -1, 0);
    pp_define_raw("__ELF__", "1", NULL, -1, 0);
  } else if (G_TARGET == TGT_LINUX_ARM64) {
    pp_define_raw("__linux__", "1", NULL, -1, 0);
    pp_define_raw("__linux", "1", NULL, -1, 0);
    pp_define_raw("__unix__", "1", NULL, -1, 0);
    pp_define_raw("__unix", "1", NULL, -1, 0);
    pp_define_raw("__aarch64__", "1", NULL, -1, 0);
    pp_define_raw("__LP64__", "1", NULL, -1, 0);
    pp_define_raw("__ELF__", "1", NULL, -1, 0);
  } else if (G_TARGET == TGT_MACOS_ARM64) {
    pp_define_raw("__APPLE__", "1", NULL, -1, 0);
    pp_define_raw("__MACH__", "1", NULL, -1, 0);
    pp_define_raw("__unix__", "1", NULL, -1, 0);
    pp_define_raw("__aarch64__", "1", NULL, -1, 0);
    pp_define_raw("__arm64__", "1", NULL, -1, 0);
    pp_define_raw("__LP64__", "1", NULL, -1, 0);
  } else if (G_TARGET == TGT_WIN_X64) {
    pp_define_raw("_WIN32", "1", NULL, -1, 0);
    pp_define_raw("_WIN64", "1", NULL, -1, 0);
    pp_define_raw("__WIN32__", "1", NULL, -1, 0);
    pp_define_raw("__x86_64__", "1", NULL, -1, 0);
    pp_define_raw("_M_X64", "100", NULL, -1, 0);
    pp_define_raw("_M_AMD64", "100", NULL, -1, 0);
  } else if (G_TARGET == TGT_WASM32) {
    pp_define_raw("__wasm__", "1", NULL, -1, 0);
    pp_define_raw("__wasm32__", "1", NULL, -1, 0);
    if (s2_long_size() == 4) pp_define_raw("__ILP32__", "1", NULL, -1, 0);
    if (!G_REACTOR) pp_define_raw("__wasi__", "1", NULL, -1, 0);
  }
}

/* Strip backslash-newline splices and replace comments with single space */
static char *pp_clean_source(const char *src, long len, long *out_len) {
  S2Buf b;
  long i = 0;
  buf_init(&b);
  while (i < len) {
    if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
      i += 2;
      continue;
    }
    if (src[i] == '\\' && i + 2 < len && src[i + 1] == '\r' && src[i + 2] == '\n') {
      i += 3;
      continue;
    }
    if (src[i] == '"' || src[i] == '\'') {
      char q = src[i];
      buf_b(&b, q);
      i++;
      while (i < len) {
        if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
          i += 2;
          continue;
        }
        if (src[i] == '\\' && i + 2 < len && src[i + 1] == '\r' && src[i + 2] == '\n') {
          i += 3;
          continue;
        }
        if (src[i] == '\\' && i + 1 < len) {
          buf_b(&b, src[i]);
          buf_b(&b, src[i + 1]);
          i += 2;
          continue;
        }
        if (src[i] == '\n') {
          buf_b(&b, '\n');
          i++;
          break;
        }
        buf_b(&b, src[i]);
        if (src[i] == q) { i++; break; }
        i++;
      }
      continue;
    }
    if (src[i] == '/' && i + 1 < len && src[i + 1] == '/') {
      buf_b(&b, ' ');
      i += 2;
      while (i < len && src[i] != '\n') {
        if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
          buf_b(&b, '\n');
          i += 2;
          continue;
        }
        i++;
      }
      continue;
    }
    if (src[i] == '/' && i + 1 < len && src[i + 1] == '*') {
      buf_b(&b, ' ');
      i += 2;
      while (i < len) {
        if (src[i] == '*' && i + 1 < len && src[i + 1] == '/') {
          i += 2;
          break;
        }
        if (src[i] == '\n') buf_b(&b, '\n');
        i++;
      }
      continue;
    }
    if (src[i] == '\r') { i++; continue; }
    buf_b(&b, src[i]);
    i++;
  }
  buf_b(&b, 0);
  *out_len = b.len - 1;
  return (char *)b.d;
}

static void pp_expand_text(const char *s, long len, const char *fname, long line, S2Buf *out);

static char *pp_trim(const char *s, long len) {
  long a = 0, e = len;
  while (a < e && pp_is_sp((unsigned char)s[a])) a++;
  while (e > a && pp_is_sp((unsigned char)s[e - 1])) e--;
  return s2_strndup(s + a, e - a);
}

static void pp_stringify(const char *arg, S2Buf *out) {
  const char *p = arg;
  int in_str = 0;
  char q = 0;
  int prev_sp = 0;
  buf_b(out, '"');
  while (*p && pp_is_sp((unsigned char)*p)) p++;
  while (*p) {
    if (!in_str && (*p == '"' || *p == '\'')) {
      in_str = 1; q = *p;
      if (*p == '"') buf_s(out, "\\\""); else buf_b(out, *p);
      prev_sp = 0;
      p++;
      continue;
    }
    if (in_str) {
      if (*p == '\\' && p[1]) {
        buf_s(out, "\\\\");
        if (p[1] == '"') buf_s(out, "\\\"");
        else if (p[1] == '\\') buf_s(out, "\\\\");
        else buf_b(out, p[1]);
        p += 2;
        continue;
      }
      if (*p == q) {
        in_str = 0;
        if (*p == '"') buf_s(out, "\\\""); else buf_b(out, *p);
        p++;
        continue;
      }
      buf_b(out, *p);
      p++;
      continue;
    }
    if (pp_is_sp((unsigned char)*p) || *p == '\n') {
      if (!prev_sp) { buf_b(out, ' '); prev_sp = 1; }
      p++;
      continue;
    }
    prev_sp = 0;
    if (*p == '\\' || *p == '"') buf_b(out, '\\');
    buf_b(out, *p);
    p++;
  }
  /* Trim trailing space before closing quote */
  if (out->len > 1 && out->d[out->len - 1] == ' ') out->len--;
  buf_b(out, '"');
}

static int pp_find_param(S2Macro *m, const char *name) {
  int i;
  for (i = 0; i < m->nparams; i++) {
    if (strcmp(m->params[i], name) == 0) return i;
  }
  return -1;
}

static long pp_skip_number(const char *s, long len, long i) {
  if (i < len && s[i] == '.') i++;
  while (i < len) {
    unsigned char ch = (unsigned char)s[i];
    if ((ch == 'e' || ch == 'E' || ch == 'p' || ch == 'P') && i + 1 < len && (s[i + 1] == '+' || s[i + 1] == '-')) {
      i += 2;
      continue;
    }
    if (pp_is_id(ch) || ch == '.') { i++; continue; }
    break;
  }
  return i;
}

static void pp_subst_macro(S2Macro *m, char **args, int nargs, const char *fname, long line, S2Buf *out) {
  S2Buf raw;
  const char *p = m->body;
  long blen = (long)strlen(m->body);
  long i = 0;
  if (G_HAD_ERR) return;
  buf_init(&raw);

  while (i < blen && !G_HAD_ERR) {
    /* Handle stringification # param */
    if (p[i] == '#' && (i + 1 >= blen || p[i + 1] != '#')) {
      long j = i + 1;
      while (j < blen && pp_is_sp((unsigned char)p[j])) j++;
      if (j < blen && pp_is_id0((unsigned char)p[j])) {
        long k = j;
        char *id;
        int pidx;
        while (k < blen && pp_is_id((unsigned char)p[k])) k++;
        id = s2_strndup(p + j, k - j);
        if (m->is_vararg && strcmp(id, "__VA_ARGS__") == 0) {
          const char *va = (nargs > m->nparams) ? args[m->nparams] : "";
          pp_stringify(va, &raw);
          i = k;
          continue;
        }
        pidx = pp_find_param(m, id);
        if (pidx >= 0) {
          pp_stringify(pidx < nargs ? args[pidx] : "", &raw);
          i = k;
          continue;
        }
      }
    }
    /* Handle ## token paste */
    if (p[i] == '#' && i + 1 < blen && p[i + 1] == '#') {
      long j = i + 2;
      /* Trim trailing whitespace from raw */
      while (raw.len > 0 && pp_is_sp(raw.d[raw.len - 1])) raw.len--;
      while (j < blen && pp_is_sp((unsigned char)p[j])) j++;
      /* GNU comma-elision for , ## __VA_ARGS__ */
      if (m->is_vararg && j + 11 <= blen && memcmp(p + j, "__VA_ARGS__", 11) == 0 &&
          (j + 11 == blen || !pp_is_id((unsigned char)p[j + 11]))) {
        const char *va = (nargs > m->nparams) ? args[m->nparams] : "";
        if (!va[0] && raw.len > 0 && raw.d[raw.len - 1] == ',') {
          raw.len--;
        } else {
          buf_s(&raw, va);
        }
        i = j + 11;
        continue;
      }
      if (j < blen && pp_is_id0((unsigned char)p[j])) {
        long k = j;
        char *id;
        int pidx;
        while (k < blen && pp_is_id((unsigned char)p[k])) k++;
        id = s2_strndup(p + j, k - j);
        pidx = pp_find_param(m, id);
        if (pidx >= 0) {
          buf_s(&raw, pidx < nargs ? args[pidx] : "");
          i = k;
          continue;
        }
        buf_n(&raw, p + j, k - j);
        i = k;
        continue;
      }
      i = j;
      continue;
    }
    /* Skip strings/chars verbatim */
    if (p[i] == '"' || p[i] == '\'') {
      char q = p[i];
      buf_b(&raw, q); i++;
      while (i < blen) {
        if (p[i] == '\\' && i + 1 < blen) {
          buf_b(&raw, p[i]); buf_b(&raw, p[i + 1]); i += 2; continue;
        }
        buf_b(&raw, p[i]);
        if (p[i] == q) { i++; break; }
        i++;
      }
      continue;
    }
    /* Skip pp-numbers verbatim (e.g. 2.0f, 0x10UL) so suffix letters are never macro-expanded */
    if ((p[i] >= '0' && p[i] <= '9') || (p[i] == '.' && i + 1 < blen && p[i + 1] >= '0' && p[i + 1] <= '9')) {
      long j = pp_skip_number(p, blen, i);
      buf_n(&raw, p + i, j - i);
      i = j;
      continue;
    }
    /* Identifier: check parameter substitution */
    if (pp_is_id0((unsigned char)p[i])) {
      long j = i;
      char *id;
      int pidx;
      int next_is_paste = 0;
      long k;
      while (j < blen && pp_is_id((unsigned char)p[j])) j++;
      k = j;
      while (k < blen && pp_is_sp((unsigned char)p[k])) k++;
      if (k + 1 < blen && p[k] == '#' && p[k + 1] == '#') next_is_paste = 1;
      id = s2_strndup(p + i, j - i);
      if (m->is_vararg && strcmp(id, "__VA_ARGS__") == 0) {
        const char *va = (nargs > m->nparams) ? args[m->nparams] : "";
        if (next_is_paste) buf_s(&raw, va);
        else pp_expand_text(va, (long)strlen(va), fname, line, &raw);
        i = j;
        continue;
      }
      pidx = pp_find_param(m, id);
      if (pidx >= 0) {
        const char *av = (pidx < nargs) ? args[pidx] : "";
        if (next_is_paste) buf_s(&raw, av);
        else pp_expand_text(av, (long)strlen(av), fname, line, &raw);
        i = j;
        continue;
      }
      buf_n(&raw, p + i, j - i);
      i = j;
      continue;
    }
    buf_b(&raw, p[i]);
    i++;
  }

  /* Rescan with macro name in hide set */
  if (G_HAD_ERR) return;
  if (G_NHIDE >= 128) {
    s2_die_at(fname, line, "macro expansion nesting too deep");
    return;
  }
  G_HIDE[G_NHIDE++] = m->name;
  pp_expand_text((const char *)raw.d, raw.len, fname, line, out);
  G_NHIDE--;
}

static void pp_expand_text(const char *s, long len, const char *fname, long line, S2Buf *out) {
  long i = 0;
  if (G_HAD_ERR) return;
  if (++G_PP_DEPTH > 128) {
    G_PP_DEPTH--;
    s2_die_at(fname, line, "macro expansion nesting too deep");
    return;
  }
  while (i < len && !G_HAD_ERR) {
#ifdef S2_EMBEDDED
    if (out->len > 8388608L) {
      s2_die_at(fname, line, "preprocessed source exceeds 8 MiB limit");
      break;
    }
#endif
    if (s[i] == '"' || s[i] == '\'') {
      char q = s[i];
      buf_b(out, q); i++;
      while (i < len) {
        if (s[i] == '\\' && i + 1 < len) {
          buf_b(out, s[i]); buf_b(out, s[i + 1]); i += 2; continue;
        }
        buf_b(out, s[i]);
        if (s[i] == q) { i++; break; }
        i++;
      }
      continue;
    }
    if ((s[i] >= '0' && s[i] <= '9') || (s[i] == '.' && i + 1 < len && s[i + 1] >= '0' && s[i + 1] <= '9')) {
      long j = pp_skip_number(s, len, i);
      buf_n(out, s + i, j - i);
      i = j;
      continue;
    }
    if (pp_is_id0((unsigned char)s[i])) {
      long j = i;
      char *id;
      S2Macro *m;
      while (j < len && pp_is_id((unsigned char)s[j])) j++;
      id = s2_strndup(s + i, j - i);
      if (strcmp(id, "__LINE__") == 0) {
        char num[32];
        snprintf(num, sizeof(num), "%ld", line);
        buf_s(out, num);
        i = j;
        continue;
      }
      if (strcmp(id, "__FILE__") == 0) {
        pp_stringify(fname ? fname : "<input>", out);
        i = j;
        continue;
      }
      if (strcmp(id, "__COUNTER__") == 0) {
        char num[32];
        snprintf(num, sizeof(num), "%ld", G_PP_COUNTER++);
        buf_s(out, num);
        i = j;
        continue;
      }
      m = (!pp_is_hidden(id)) ? pp_find_macro(id) : NULL;
      if (m && m->nparams < 0) {
        /* Object-like macro */
        if (G_NHIDE >= 128) {
          s2_die_at(fname, line, "macro expansion nesting too deep");
          break;
        }
        G_HIDE[G_NHIDE++] = m->name;
        buf_b(out, ' ');
        pp_expand_text(m->body, (long)strlen(m->body), fname, line, out);
        buf_b(out, ' ');
        G_NHIDE--;
        i = j;
        continue;
      }
      if (m && m->nparams >= 0) {
        /* Check for '(' following optional whitespace/newlines */
        long k = j;
        while (k < len && (pp_is_sp((unsigned char)s[k]) || s[k] == '\n')) k++;
        if (k < len && s[k] == '(') {
          char *args[128];
          int nargs = 0;
          int depth = 1;
          long astart = k + 1;
          long p2 = k + 1;
          int closed = 0;
          while (p2 < len && depth > 0) {
            if (s[p2] == '"' || s[p2] == '\'') {
              char q = s[p2++];
              while (p2 < len) {
                if (s[p2] == '\\' && p2 + 1 < len) { p2 += 2; continue; }
                if (s[p2] == q) { p2++; break; }
                p2++;
              }
              continue;
            }
            if (s[p2] == '(') { depth++; p2++; continue; }
            if (s[p2] == ')') {
              depth--;
              if (depth == 0) {
                if (nargs > 0 || p2 > astart || m->nparams > 0 || m->is_vararg) {
                  char *tr = pp_trim(s + astart, p2 - astart);
                  if (nargs < 128) args[nargs++] = tr;
                }
                p2++;
                closed = 1;
                break;
              }
              p2++;
              continue;
            }
            if (s[p2] == ',' && depth == 1) {
              if (m->is_vararg && nargs >= m->nparams) {
                /* Keep remaining commas inside __VA_ARGS__ */
                p2++;
                continue;
              }
              if (nargs < 128) args[nargs++] = pp_trim(s + astart, p2 - astart);
              p2++;
              astart = p2;
              continue;
            }
            p2++;
          }
          if (closed) {
            /* If 0-arg call F() on 0-param macro, drop empty single arg */
            if (m->nparams == 0 && !m->is_vararg && nargs == 1 && args[0][0] == '\0') {
              nargs = 0;
            }
            buf_b(out, ' ');
            pp_subst_macro(m, args, nargs, fname, line, out);
            buf_b(out, ' ');
            i = p2;
            continue;
          }
        }
      }
      buf_n(out, s + i, j - i);
      i = j;
      continue;
    }
    buf_b(out, s[i]);
    i++;
  }
  G_PP_DEPTH--;
}

/* ---- Preprocessor #if Expression Evaluator ------------------------------- */

typedef struct PpEval {
  const char *s;
  long        len;
  long        pos;
} PpEval;

static void pe_skip(PpEval *e) {
  while (e->pos < e->len && pp_is_sp((unsigned char)e->s[e->pos])) e->pos++;
}

static s2_i64 pe_expr(PpEval *e);

static s2_i64 pe_parse_char(PpEval *e) {
  s2_i64 v = 0;
  e->pos++; /* skip '\'' */
  if (e->pos < e->len && e->s[e->pos] == '\\') {
    e->pos++;
    if (e->pos < e->len) {
      char c = e->s[e->pos++];
      if (c == 'n') v = 10;
      else if (c == 't') v = 9;
      else if (c == 'r') v = 13;
      else if (c == '0') v = 0;
      else if (c == '\\') v = '\\';
      else if (c == '\'') v = '\'';
      else if (c == '"') v = '"';
      else if (c == 'x') {
        while (e->pos < e->len) {
          char h = e->s[e->pos];
          if (h >= '0' && h <= '9') { v = v * 16 + (h - '0'); e->pos++; }
          else if (h >= 'a' && h <= 'f') { v = v * 16 + (h - 'a' + 10); e->pos++; }
          else if (h >= 'A' && h <= 'F') { v = v * 16 + (h - 'A' + 10); e->pos++; }
          else break;
        }
      } else v = (unsigned char)c;
    }
  } else if (e->pos < e->len) {
    v = (unsigned char)e->s[e->pos++];
  }
  while (e->pos < e->len && e->s[e->pos] != '\'') e->pos++;
  if (e->pos < e->len) e->pos++;
  return v;
}

static s2_i64 pe_primary(PpEval *e) {
  pe_skip(e);
  if (e->pos >= e->len) return 0;
  if (e->s[e->pos] == '(') {
    s2_i64 v;
    e->pos++;
    v = pe_expr(e);
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == ')') e->pos++;
    return v;
  }
  if (e->s[e->pos] == '\'') return pe_parse_char(e);
  if (e->s[e->pos] >= '0' && e->s[e->pos] <= '9') {
    s2_u64 v = 0;
    if (e->s[e->pos] == '0' && e->pos + 1 < e->len && (e->s[e->pos + 1] == 'x' || e->s[e->pos + 1] == 'X')) {
      e->pos += 2;
      while (e->pos < e->len) {
        char c = e->s[e->pos];
        if (c >= '0' && c <= '9') { v = v * (s2_u64)16 + (s2_u64)(c - '0'); e->pos++; }
        else if (c >= 'a' && c <= 'f') { v = v * (s2_u64)16 + (s2_u64)(c - 'a' + 10); e->pos++; }
        else if (c >= 'A' && c <= 'F') { v = v * (s2_u64)16 + (s2_u64)(c - 'A' + 10); e->pos++; }
        else break;
      }
    } else if (e->s[e->pos] == '0') {
      e->pos++;
      while (e->pos < e->len && e->s[e->pos] >= '0' && e->s[e->pos] <= '7') {
        v = v * (s2_u64)8 + (s2_u64)(e->s[e->pos++] - '0');
      }
    } else {
      while (e->pos < e->len && e->s[e->pos] >= '0' && e->s[e->pos] <= '9') {
        v = v * (s2_u64)10 + (s2_u64)(e->s[e->pos++] - '0');
      }
    }
    while (e->pos < e->len && (e->s[e->pos] == 'u' || e->s[e->pos] == 'U' || e->s[e->pos] == 'l' || e->s[e->pos] == 'L')) {
      e->pos++;
    }
    return (s2_i64)v;
  }
  if (pp_is_id0((unsigned char)e->s[e->pos])) {
    long st = e->pos;
    while (e->pos < e->len && pp_is_id((unsigned char)e->s[e->pos])) e->pos++;
    /* Unexpanded identifier in #if evaluates to 0 (or 1 for true) */
    if (e->pos - st == 4 && memcmp(e->s + st, "true", 4) == 0) return 1;
    return 0;
  }
  return 0;
}

static s2_i64 pe_unary(PpEval *e) {
  s2_i64 r;
  if (G_HAD_ERR) return 0;
  if (++G_PP_DEPTH > 128) { G_PP_DEPTH--; s2_die("#if expression nesting too deep"); return 0; }
  pe_skip(e);
  if (e->pos < e->len) {
    char c = e->s[e->pos];
    if (c == '+') { e->pos++; r = pe_unary(e); G_PP_DEPTH--; return r; }
    if (c == '-') { e->pos++; r = -pe_unary(e); G_PP_DEPTH--; return r; }
    if (c == '!') { e->pos++; r = !pe_unary(e); G_PP_DEPTH--; return r; }
    if (c == '~') { e->pos++; r = ~pe_unary(e); G_PP_DEPTH--; return r; }
  }
  r = pe_primary(e);
  G_PP_DEPTH--;
  return r;
}

static s2_i64 pe_mul(PpEval *e) {
  s2_i64 l = pe_unary(e);
  for (;;) {
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == '*') { e->pos++; l = l * pe_unary(e); }
    else if (e->pos < e->len && e->s[e->pos] == '/') {
      s2_i64 r; e->pos++; r = pe_unary(e);
      if (!r) l = 0;
      else if (r == -1) l = (s2_i64)((s2_u64)0 - (s2_u64)l);
      else l = l / r;
    } else if (e->pos < e->len && e->s[e->pos] == '%') {
      s2_i64 r; e->pos++; r = pe_unary(e);
      if (!r || r == -1) l = 0;
      else l = l % r;
    } else break;
  }
  return l;
}

static s2_i64 pe_add(PpEval *e) {
  s2_i64 l = pe_mul(e);
  for (;;) {
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == '+') { e->pos++; l = l + pe_mul(e); }
    else if (e->pos < e->len && e->s[e->pos] == '-') { e->pos++; l = l - pe_mul(e); }
    else break;
  }
  return l;
}

static s2_i64 pe_shift(PpEval *e) {
  s2_i64 l = pe_add(e);
  for (;;) {
    pe_skip(e);
    if (e->pos + 1 < e->len && e->s[e->pos] == '<' && e->s[e->pos + 1] == '<') { e->pos += 2; l = (s2_i64)((s2_u64)l << (int)pe_add(e)); }
    else if (e->pos + 1 < e->len && e->s[e->pos] == '>' && e->s[e->pos + 1] == '>') { e->pos += 2; l = l >> (int)pe_add(e); }
    else break;
  }
  return l;
}

static s2_i64 pe_rel(PpEval *e) {
  s2_i64 l = pe_shift(e);
  for (;;) {
    pe_skip(e);
    if (e->pos + 1 < e->len && e->s[e->pos] == '<' && e->s[e->pos + 1] == '=') { e->pos += 2; l = (l <= pe_shift(e)); }
    else if (e->pos + 1 < e->len && e->s[e->pos] == '>' && e->s[e->pos + 1] == '=') { e->pos += 2; l = (l >= pe_shift(e)); }
    else if (e->pos < e->len && e->s[e->pos] == '<' && (e->pos + 1 >= e->len || e->s[e->pos + 1] != '<')) { e->pos++; l = (l < pe_shift(e)); }
    else if (e->pos < e->len && e->s[e->pos] == '>' && (e->pos + 1 >= e->len || e->s[e->pos + 1] != '>')) { e->pos++; l = (l > pe_shift(e)); }
    else break;
  }
  return l;
}

static s2_i64 pe_eq(PpEval *e) {
  s2_i64 l = pe_rel(e);
  for (;;) {
    pe_skip(e);
    if (e->pos + 1 < e->len && e->s[e->pos] == '=' && e->s[e->pos + 1] == '=') { e->pos += 2; l = (l == pe_rel(e)); }
    else if (e->pos + 1 < e->len && e->s[e->pos] == '!' && e->s[e->pos + 1] == '=') { e->pos += 2; l = (l != pe_rel(e)); }
    else break;
  }
  return l;
}

static s2_i64 pe_band(PpEval *e) {
  s2_i64 l = pe_eq(e);
  for (;;) {
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == '&' && (e->pos + 1 >= e->len || e->s[e->pos + 1] != '&')) {
      e->pos++; l = l & pe_eq(e);
    } else break;
  }
  return l;
}

static s2_i64 pe_bxor(PpEval *e) {
  s2_i64 l = pe_band(e);
  for (;;) {
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == '^') { e->pos++; l = l ^ pe_band(e); }
    else break;
  }
  return l;
}

static s2_i64 pe_bor(PpEval *e) {
  s2_i64 l = pe_bxor(e);
  for (;;) {
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == '|' && (e->pos + 1 >= e->len || e->s[e->pos + 1] != '|')) {
      e->pos++; l = l | pe_bxor(e);
    } else break;
  }
  return l;
}

static s2_i64 pe_land(PpEval *e) {
  s2_i64 l = pe_bor(e);
  for (;;) {
    pe_skip(e);
    if (e->pos + 1 < e->len && e->s[e->pos] == '&' && e->s[e->pos + 1] == '&') {
      s2_i64 r; e->pos += 2; r = pe_bor(e); l = (l && r);
    } else break;
  }
  return l;
}

static s2_i64 pe_lor(PpEval *e) {
  s2_i64 l = pe_land(e);
  for (;;) {
    pe_skip(e);
    if (e->pos + 1 < e->len && e->s[e->pos] == '|' && e->s[e->pos + 1] == '|') {
      s2_i64 r; e->pos += 2; r = pe_land(e); l = (l || r);
    } else break;
  }
  return l;
}

static s2_i64 pe_expr(PpEval *e) {
  s2_i64 c;
  if (G_HAD_ERR) return 0;
  if (++G_PP_DEPTH > 128) { G_PP_DEPTH--; s2_die("#if expression nesting too deep"); return 0; }
  c = pe_lor(e);
  pe_skip(e);
  if (e->pos < e->len && e->s[e->pos] == '?') {
    s2_i64 t, f;
    e->pos++;
    t = pe_expr(e);
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == ':') e->pos++;
    f = pe_expr(e);
    G_PP_DEPTH--;
    return c ? t : f;
  }
  G_PP_DEPTH--;
  return c;
}

static s2_i64 pp_eval_if(const char *expr, long len, const char *fname, long line) {
  /* First resolve defined(X) / defined X BEFORE macro expansion */
  S2Buf pre, exp;
  PpEval ev;
  long i = 0;
  buf_init(&pre);
  while (i < len) {
    if (pp_is_id0((unsigned char)expr[i])) {
      long j = i;
      while (j < len && pp_is_id((unsigned char)expr[j])) j++;
      if (j - i == 7 && memcmp(expr + i, "defined", 7) == 0) {
        long k = j;
        int parens = 0;
        long ns, ne;
        char *nm;
        while (k < len && pp_is_sp((unsigned char)expr[k])) k++;
        if (k < len && expr[k] == '(') { parens = 1; k++; while (k < len && pp_is_sp((unsigned char)expr[k])) k++; }
        ns = k;
        while (k < len && pp_is_id((unsigned char)expr[k])) k++;
        ne = k;
        nm = s2_strndup(expr + ns, ne - ns);
        if (parens) {
          while (k < len && pp_is_sp((unsigned char)expr[k])) k++;
          if (k < len && expr[k] == ')') k++;
        }
        buf_b(&pre, pp_find_macro(nm) ? '1' : '0');
        i = k;
        continue;
      }
      buf_n(&pre, expr + i, j - i);
      i = j;
      continue;
    }
    buf_b(&pre, expr[i]);
    i++;
  }
  buf_init(&exp);
  pp_expand_text((const char *)pre.d, pre.len, fname, line, &exp);
  ev.s = (const char *)exp.d;
  ev.len = exp.len;
  ev.pos = 0;
  return pe_expr(&ev);
}

#ifndef S2_EMBEDDED
static char *pp_resolve_include(const char *inc, int is_angle, const char *cur_file) {
  char cand[1024];
  FILE *f;
  int i;
  if (!is_angle && cur_file) {
    const char *sl = strrchr(cur_file, '/');
    if (sl) {
      long dlen = (long)(sl - cur_file);
      if (dlen + 1 + (long)strlen(inc) < (long)sizeof(cand) - 1) {
        memcpy(cand, cur_file, (size_t)dlen);
        cand[dlen] = '/';
        strcpy(cand + dlen + 1, inc);
        f = fopen(cand, "rb");
        if (f) { fclose(f); return s2_strdup(cand); }
      }
    } else {
      f = fopen(inc, "rb");
      if (f) { fclose(f); return s2_strdup(inc); }
    }
  }
  for (i = 0; i < G_NINC_DIRS; i++) {
    snprintf(cand, sizeof(cand), "%s/%s", G_INC_DIRS[i], inc);
    f = fopen(cand, "rb");
    if (f) { fclose(f); return s2_strdup(cand); }
  }
  if (is_angle && cur_file) {
    const char *sl = strrchr(cur_file, '/');
    if (sl) {
      long dlen = (long)(sl - cur_file);
      if (dlen + 1 + (long)strlen(inc) < (long)sizeof(cand) - 1) {
        memcpy(cand, cur_file, (size_t)dlen);
        cand[dlen] = '/';
        strcpy(cand + dlen + 1, inc);
        f = fopen(cand, "rb");
        if (f) { fclose(f); return s2_strdup(cand); }
      }
    }
  }
  return NULL;
}
#endif

static void pp_emit_line_marker(S2Buf *out, const char *fname, long line) {
  char buf[1200];
  snprintf(buf, sizeof(buf), "\n#line %ld \"%s\"\n", line, fname ? fname : "<input>");
  buf_s(out, buf);
}

void pp_process_string(const char *src, long len, const char *fname, S2Buf *out) {
  long clen = 0;
  char *clean = pp_clean_source(src, len, &clen);
  long pos = 0;
  long line = 1;
  int cond_active[128];
  int cond_seen_true[128];
  int cond_sp = 0;

  cond_active[0] = 1;
  cond_seen_true[0] = 1;
  pp_emit_line_marker(out, fname, 1);

  while (pos < clen && !G_HAD_ERR) {
    long lstart = pos;
    long lend = pos;
    long p;
    while (lend < clen && clean[lend] != '\n') lend++;
    pos = (lend < clen) ? lend + 1 : lend;

    p = lstart;
    while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;

    if (p < lend && clean[p] == '#') {
      long d0, d1;
      char dir[64];
      long dlen;
      p++;
      while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
      d0 = p;
      while (p < lend && pp_is_id((unsigned char)clean[p])) p++;
      d1 = p;
      dlen = d1 - d0;
      if (dlen >= (long)sizeof(dir)) dlen = (long)sizeof(dir) - 1;
      memcpy(dir, clean + d0, (size_t)dlen);
      dir[dlen] = '\0';
      while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;

      if (strcmp(dir, "ifdef") == 0 || strcmp(dir, "ifndef") == 0) {
        int is_n = (dir[2] == 'n');
        long n0 = p;
        char *nm;
        int ok = 0;
        while (p < lend && pp_is_id((unsigned char)clean[p])) p++;
        nm = s2_strndup(clean + n0, p - n0);
        if (cond_sp >= 127) { s2_die_at(fname, line, "#if nesting too deep"); return; }
        if (cond_active[cond_sp]) {
          int def = (pp_find_macro(nm) != NULL);
          ok = is_n ? !def : def;
        }
        cond_sp++;
        cond_active[cond_sp] = ok;
        cond_seen_true[cond_sp] = ok;
        buf_b(out, '\n');
        line++;
        continue;
      }
      if (strcmp(dir, "if") == 0) {
        int ok = 0;
        if (cond_sp >= 127) { s2_die_at(fname, line, "#if nesting too deep"); return; }
        if (cond_active[cond_sp]) {
          ok = (pp_eval_if(clean + p, lend - p, fname, line) != 0);
        }
        cond_sp++;
        cond_active[cond_sp] = ok;
        cond_seen_true[cond_sp] = ok;
        buf_b(out, '\n');
        line++;
        continue;
      }
      if (strcmp(dir, "elif") == 0) {
        if (cond_sp <= 0) { s2_die_at(fname, line, "#elif without #if"); return; }
        if (cond_active[cond_sp - 1] && !cond_seen_true[cond_sp]) {
          int ok = (pp_eval_if(clean + p, lend - p, fname, line) != 0);
          cond_active[cond_sp] = ok;
          if (ok) cond_seen_true[cond_sp] = 1;
        } else {
          cond_active[cond_sp] = 0;
        }
        buf_b(out, '\n');
        line++;
        continue;
      }
      if (strcmp(dir, "else") == 0) {
        if (cond_sp <= 0) { s2_die_at(fname, line, "#else without #if"); return; }
        if (cond_active[cond_sp - 1] && !cond_seen_true[cond_sp]) {
          cond_active[cond_sp] = 1;
          cond_seen_true[cond_sp] = 1;
        } else {
          cond_active[cond_sp] = 0;
        }
        buf_b(out, '\n');
        line++;
        continue;
      }
      if (strcmp(dir, "endif") == 0) {
        if (cond_sp <= 0) { s2_die_at(fname, line, "#endif without #if"); return; }
        cond_sp--;
        buf_b(out, '\n');
        line++;
        continue;
      }

      if (!cond_active[cond_sp]) {
        buf_b(out, '\n');
        line++;
        continue;
      }

      if (strcmp(dir, "define") == 0) {
        long n0 = p;
        char *nm;
        while (p < lend && pp_is_id((unsigned char)clean[p])) p++;
        nm = s2_strndup(clean + n0, p - n0);
        if (p < lend && clean[p] == '(') {
          char **params = (char **)s2_alloc(64 * (long)sizeof(char *));
          int np = 0;
          int is_va = 0;
          p++; /* skip '(' */
          while (p < lend) {
            while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
            if (p < lend && clean[p] == ')') { p++; break; }
            if (p + 2 < lend && clean[p] == '.' && clean[p + 1] == '.' && clean[p + 2] == '.') {
              is_va = 1;
              p += 3;
              while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
              if (p < lend && clean[p] == ')') { p++; break; }
              break;
            }
            if (pp_is_id0((unsigned char)clean[p])) {
              long ps = p;
              while (p < lend && pp_is_id((unsigned char)clean[p])) p++;
              if (np < 64) params[np++] = s2_strndup(clean + ps, p - ps);
              while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
              if (p < lend && clean[p] == ',') p++;
            } else {
              break;
            }
          }
          while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
          pp_define_raw(nm, pp_trim(clean + p, lend - p), params, np, is_va);
        } else {
          while (p < lend && pp_is_sp((unsigned char)clean[p])) p++;
          pp_define_raw(nm, pp_trim(clean + p, lend - p), NULL, -1, 0);
        }
      } else if (strcmp(dir, "undef") == 0) {
        long n0 = p;
        while (p < lend && pp_is_id((unsigned char)clean[p])) p++;
        pp_undef(s2_strndup(clean + n0, p - n0));
      } else if (strcmp(dir, "include") == 0) {
        S2Buf inc_exp;
        const char *is;
        long ilen;
        int is_angle = 0;
        char endc = '"';
        long s0, s1;
        char *inc_name;
        char *full_path;
        buf_init(&inc_exp);
        if (p < lend && (clean[p] == '"' || clean[p] == '<')) {
          buf_n(&inc_exp, clean + p, lend - p);
        } else {
          pp_expand_text(clean + p, lend - p, fname, line, &inc_exp);
        }
        is = (const char *)inc_exp.d;
        ilen = inc_exp.len;
        s0 = 0;
        while (s0 < ilen && pp_is_sp((unsigned char)is[s0])) s0++;
        if (s0 < ilen && is[s0] == '<') { is_angle = 1; endc = '>'; s0++; }
        else if (s0 < ilen && is[s0] == '"') { is_angle = 0; endc = '"'; s0++; }
        else { s2_die_at(fname, line, "malformed #include"); return; }
        s1 = s0;
        while (s1 < ilen && is[s1] != endc) s1++;
        inc_name = s2_strndup(is + s0, s1 - s0);
#ifdef S2_EMBEDDED
        (void)is_angle;
        (void)full_path;
        {
          const char *bh = s2_lookup_builtin_hdr(inc_name);
          if (!bh) {
            G_ERR_FILE = (char *)fname; G_ERR_LINE = line;
            s2_die2("include file not found: ", inc_name);
            return;
          }
          if (G_INC_DEPTH >= 32) { s2_die_at(fname, line, "include nesting too deep"); return; }
          G_INC_DEPTH++;
          pp_emit_line_marker(out, inc_name, 1);
          pp_process_string(bh, (long)strlen(bh), inc_name, out);
          G_INC_DEPTH--;
          if (G_HAD_ERR) return;
          pp_emit_line_marker(out, fname, line + 1);
        }
#else
        full_path = pp_resolve_include(inc_name, is_angle, fname);
        if (!full_path) {
          G_ERR_FILE = (char *)fname; G_ERR_LINE = line;
          s2_die2("include file not found: ", inc_name);
        }
        if (G_INC_DEPTH >= 32) s2_die_at(fname, line, "include nesting too deep");
        G_INC_DEPTH++;
        pp_process_file(full_path, out);
        G_INC_DEPTH--;
        pp_emit_line_marker(out, fname, line + 1);
#endif
      } else if (strcmp(dir, "pragma") == 0) {
        /* Forward #pragma pack(...) cleanly to lexer/parser via special marker */
        if (lend - p >= 4 && memcmp(clean + p, "pack", 4) == 0) {
          buf_s(out, "#pragma ");
          buf_n(out, clean + p, lend - p);
          buf_b(out, '\n');
          line++;
          continue;
        }
      } else if (strcmp(dir, "error") == 0) {
        char *msg = s2_strndup(clean + p, lend - p);
        s2_die_at(fname, line, msg);
      }
      buf_b(out, '\n');
      line++;
      continue;
    }

    if (!cond_active[cond_sp]) {
      buf_b(out, '\n');
      line++;
      continue;
    }

    /* Normal line: may have multi-line function-like macro invocation! */
    /* If line has unbalanced '(' at end, pull continuation lines until balanced (O(N) incremental scan!) */
    {
      S2Buf chunk;
      long start_line = line;
      int par = 0;
      long ci = 0;
      int in_s = 0;
      char qc = 0;
      buf_init(&chunk);
      buf_n(&chunk, clean + lstart, lend - lstart);
      for (;;) {
        while (ci < chunk.len) {
          char ch = (char)chunk.d[ci];
          if (in_s) {
            if (ch == '\\' && ci + 1 < chunk.len) { ci += 2; continue; }
            if (ch == qc || ch == '\n') in_s = 0;
            ci++; continue;
          }
          if (ch == '"' || ch == '\'') { in_s = 1; qc = ch; ci++; continue; }
          if (ch == '(') par++;
          else if (ch == ')') par--;
          ci++;
        }
        if (par > 0 && pos < clen && !G_HAD_ERR) {
          /* Check next line is not a # directive */
          long np = pos;
          while (np < clen && pp_is_sp((unsigned char)clean[np])) np++;
          if (np < clen && clean[np] == '#') break;
          {
            long nl_end = pos;
            while (nl_end < clen && clean[nl_end] != '\n') nl_end++;
            buf_b(&chunk, '\n');
            buf_n(&chunk, clean + pos, nl_end - pos);
            pos = (nl_end < clen) ? nl_end + 1 : nl_end;
            line++;
          }
        } else {
          break;
        }
      }
      pp_expand_text((const char *)chunk.d, chunk.len, fname, start_line, out);
      buf_b(out, '\n');
      line++;
    }
  }
  if (!G_HAD_ERR && cond_sp != 0) {
    s2_die_at(fname, line, "unterminated #if");
  }
}

#ifndef S2_EMBEDDED
void pp_process_file(const char *path, S2Buf *out) {
  long len = 0;
  char *src = s2_read_file(path, &len);
  pp_process_string(src, len, path, out);
}
#endif
