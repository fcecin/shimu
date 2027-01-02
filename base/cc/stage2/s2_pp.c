/* ============================================================================
 * base/cc/stage2/s2_pp.c — C99 Preprocessor (Strict C89 Implementation)
 *
 * Supports:
 *   #include "file" / <file> (relative to current file & -I search paths)
 *   #define (object-like, function-like, variadic ... / __VA_ARGS__)
 *   # stringification, ## token pasting, Blue Paint hide sets
 *   #undef, #ifdef, #ifndef, #if, #elif, #else, #endif
 *     (#if with intmax_t / uintmax_t arithmetic, as C99 6.10.1p4 requires)
 *   #error, #pragma pack(push, N) / #pragma pack(pop)
 *   __FILE__, __LINE__, __COUNTER__, predefined target macros
 *
 * Limits: a #line directive is ignored, and an expansion that has the `(` of a macro
 * call must have its `)` too.
 * ============================================================================ */

#include "s2.h"

static S2Macro *G_MACS;
static long     G_NMACS;
static long     G_CMACS;
static long     G_PP_COUNTER;

/* Hide-set stack for C89/C99 Blue Paint recursion prevention */
static char *G_HIDE[128];
static int   G_NHIDE;

/* The function-like macro whose name, without a `(`, ended the text of the last
 * pp_expand_text(), or NULL. The name is at G_TAIL_POS in the output buffer. */
static S2Macro *G_TAIL_MAC;
static long     G_TAIL_POS;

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
static int G_PP_IN_IF = 0; /* 1 while the text of an `#if` expands */

void pp_init(void) {
  G_MACS = NULL;
  G_NMACS = 0;
  G_CMACS = 0;
  G_PP_COUNTER = 0;
  G_NHIDE = 0;
  G_PP_DEPTH = 0;
  G_PP_IN_IF = 0;
}

void pp_reset_macros(void) {
  G_NMACS = 0;
  G_NHIDE = 0;
  G_PP_DEPTH = 0;
  G_PP_IN_IF = 0;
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
  } else if (G_TARGET == TGT_SHIVM) {
    pp_define_raw("__shivm__", "1", NULL, -1, 0);
    if (s2_long_size() == 4) pp_define_raw("__ILP32__", "1", NULL, -1, 0);
  }
}

/* Give the source one form of line end. CRLF and a lone CR both become LF. A CR
 * that is only deleted would join two tokens. */
static const char *pp_unify_newlines(const char *src, long len, long *out_len) {
  char *r;
  long i = 0;
  long n = 0;
  *out_len = len;
  while (i < len && src[i] != '\r') i++;
  if (i >= len) return src;
  r = (char *)s2_alloc(len);
  if (!r) {
    *out_len = 0;
    return src;
  }
  for (i = 0; i < len; i++) {
    if (src[i] != '\r') {
      r[n++] = src[i];
      continue;
    }
    r[n++] = '\n';
    if (i + 1 < len && src[i + 1] == '\n') i++;
  }
  *out_len = n;
  return r;
}

/* End a line in `b`. `*held` counts the line ends that are inside the line (a
 * splice, or a comment in a directive). They follow here as empty lines, so that
 * each later line keeps its number. */
static void pp_end_line(S2Buf *b, long *held) {
  buf_b(b, '\n');
  while (*held > 0) {
    buf_b(b, '\n');
    (*held)--;
  }
}

/* Strip backslash-newline splices and replace comments with single space */
static char *pp_clean_source(const char *raw, long raw_len, long *out_len) {
  S2Buf b;
  long len = 0;
  const char *src = pp_unify_newlines(raw, raw_len, &len);
  long i = 0;
  long held = 0;
  int at_start = 1; /* 1 while the line has only blanks and comments */
  int in_dir = 0;   /* 1 in a line that starts with `#` */
  buf_init(&b);
  while (i < len) {
    if (src[i] == '\n') {
      pp_end_line(&b, &held);
      at_start = 1;
      in_dir = 0;
      i++;
      continue;
    }
    if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
      held++;
      i += 2;
      continue;
    }
    if (src[i] == '/' && i + 1 < len && src[i + 1] == '/') {
      buf_b(&b, ' ');
      i += 2;
      while (i < len && src[i] != '\n') {
        if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
          held++;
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
        if (src[i] == '\n') {
          /* A comment does not end a directive (C99 5.1.1.2, phases 3 and 4) */
          if (in_dir) {
            held++;
          } else {
            pp_end_line(&b, &held);
            at_start = 1;
          }
        }
        i++;
      }
      continue;
    }
    if (at_start && !pp_is_sp((unsigned char)src[i])) {
      in_dir = (src[i] == '#');
      at_start = 0;
    }
    if (src[i] == '"' || src[i] == '\'') {
      char q = src[i];
      buf_b(&b, q);
      i++;
      /* A line end stops a literal that has no closing quote */
      while (i < len && src[i] != '\n') {
        if (src[i] == '\\' && i + 1 < len && src[i + 1] == '\n') {
          held++;
          i += 2;
          continue;
        }
        if (src[i] == '\\' && i + 1 < len) {
          buf_b(&b, src[i]);
          buf_b(&b, src[i + 1]);
          i += 2;
          continue;
        }
        buf_b(&b, src[i]);
        if (src[i] == q) { i++; break; }
        i++;
      }
      continue;
    }
    buf_b(&b, src[i]);
    i++;
  }
  buf_b(&b, 0);
  *out_len = b.len - 1;
  return (char *)b.d;
}

static void pp_expand_text(const char *s, long len, const char *fname, long line, S2Buf *out);

/* Copy `s` without the blanks at its ends. A line end is a blank too, and one in
 * the middle becomes a space, so `STR(` with its argument on the next line gives
 * the same string as a call on one line. */
static char *pp_trim(const char *s, long len) {
  long a = 0, e = len, i;
  char *r;
  while (a < e && (pp_is_sp((unsigned char)s[a]) || s[a] == '\n')) a++;
  while (e > a && (pp_is_sp((unsigned char)s[e - 1]) || s[e - 1] == '\n')) e--;
  r = s2_strndup(s + a, e - a);
  for (i = 0; r[i]; i++) {
    if (r[i] == '\n') r[i] = ' ';
  }
  return r;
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
    if (*p == S2_PP_PAINT) { p++; continue; }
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

/* The argument for the parameter s[0..n-1] of `m`. An argument that the call does not
 * give is empty. Returns NULL if the name is not a parameter. */
static const char *pp_find_arg(S2Macro *m, char **args, int nargs, const char *s, long n) {
  int i;
  for (i = 0; i < m->nparams; i++) {
    if ((long)strlen(m->params[i]) == n && memcmp(m->params[i], s, (size_t)n) == 0) {
      return (i < nargs) ? args[i] : "";
    }
  }
  if (m->is_vararg && n == 11 && memcmp(s, "__VA_ARGS__", 11) == 0) {
    return (i < nargs) ? args[i] : "";
  }
  return NULL;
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

/* Position after the name that starts at `pos` */
static long pp_skip_name(const char *s, long len, long pos) {
  while (pos < len && pp_is_id((unsigned char)s[pos])) pos++;
  return pos;
}

/* Position of the first character from `pos` on that is not a blank or a line end */
static long pp_skip_blank(const char *s, long len, long pos) {
  while (pos < len && (pp_is_sp((unsigned char)s[pos]) || s[pos] == '\n')) pos++;
  return pos;
}

/* Append an operand of `##`. The result of `##` is a new name, so the operand loses
 * its S2_PP_PAINT marks. */
static void pp_paste_arg(S2Buf *b, const char *arg) {
  for (; *arg; arg++) {
    if (*arg != S2_PP_PAINT) buf_b(b, *arg);
  }
}

/* Write the expansion of `m` with the arguments `args`. A macro without parameters
 * has no arguments, but `##` works in its body too (C99 6.10.3.3). */
static void pp_subst_macro(S2Macro *m, char **args, int nargs, const char *fname, long line, S2Buf *out) {
  S2Buf raw;
  const char *p = m->body;
  long blen = (long)strlen(m->body);
  long i = 0;
  long left = 0; /* start of the last token in `raw`, the left operand of a `##` */
  if (G_HAD_ERR) return;
  buf_init(&raw);

  while (i < blen && !G_HAD_ERR) {
    if (pp_is_sp((unsigned char)p[i])) {
      buf_b(&raw, p[i]);
      i++;
      continue;
    }
    /* Handle ## token paste */
    if (p[i] == '#' && i + 1 < blen && p[i + 1] == '#') {
      long j = pp_skip_blank(p, blen, i + 2);
      long k = pp_skip_name(p, blen, j);
      const char *arg = pp_find_arg(m, args, nargs, p + j, k - j);
      int is_va = (m->is_vararg && k - j == 11 && memcmp(p + j, "__VA_ARGS__", 11) == 0);
      /* Trim the blanks after the left operand. If it is an empty argument, the blanks
       * before it must stay. */
      while (raw.len > left && pp_is_sp(raw.d[raw.len - 1])) raw.len--;
      if (!arg) {
        buf_n(&raw, p + j, k - j);
      } else if (is_va && raw.len > 0 && raw.d[raw.len - 1] == ',') {
        /* GNU `, ## __VA_ARGS__` makes no new name. It drops the comma if there are
         * no arguments. */
        if (arg[0]) buf_s(&raw, arg);
        else raw.len--;
      } else {
        pp_paste_arg(&raw, arg);
      }
      i = k;
      continue;
    }
    left = raw.len;
    /* Handle stringification # param */
    if (p[i] == '#') {
      long j = pp_skip_blank(p, blen, i + 1);
      long k = pp_skip_name(p, blen, j);
      const char *arg = pp_find_arg(m, args, nargs, p + j, k - j);
      if (arg) {
        pp_stringify(arg, &raw);
        i = k;
        continue;
      }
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
      long j = pp_skip_name(p, blen, i);
      long k = pp_skip_blank(p, blen, j);
      const char *arg = pp_find_arg(m, args, nargs, p + i, j - i);
      if (!arg) buf_n(&raw, p + i, j - i);
      else if (k + 1 < blen && p[k] == '#' && p[k + 1] == '#') pp_paste_arg(&raw, arg);
      else pp_expand_text(arg, (long)strlen(arg), fname, line, &raw);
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
  s2_free(raw.d);
}

/* Read the arguments of a call of `m`. `pos` is after the `(`. Returns the position
 * after the `)`, or -1 if the text ends before it. */
static long pp_read_args(S2Macro *m, const char *s, long len, long pos, char **args, int *nargs) {
  int n = 0;
  int depth = 1;
  long astart = pos;
  while (pos < len) {
    char c = s[pos++];
    if (c == '"' || c == '\'') {
      while (pos < len && s[pos] != c) {
        if (s[pos] == '\\' && pos + 1 < len) pos++;
        pos++;
      }
      if (pos < len) pos++;
      continue;
    }
    if (c == '(') depth++;
    else if (c == ')') depth--;
    /* The commas in the text for `...` belong to __VA_ARGS__ */
    if (depth == 0 || (depth == 1 && c == ',' && !(m->is_vararg && n >= m->nparams))) {
      if (n < 128) args[n++] = pp_trim(s + astart, pos - 1 - astart);
      astart = pos;
    }
    if (depth == 0) {
      /* `F()` has no argument if `F` has no parameters */
      if (m->nparams == 0 && !m->is_vararg && n == 1 && args[0][0] == '\0') n = 0;
      *nargs = n;
      return pos;
    }
  }
  return -1;
}

/* C99 6.10.3.4p1 scans an expansion together with the text after it. So if the name of
 * a function-like macro ends an expansion, a `(` at s[pos] makes a call. This function
 * takes the name out of `out` and returns its macro, or returns NULL if there is no
 * such call. At the end of `s`, the text around `s` can still have the `(`. */
static S2Macro *pp_tail_call(S2Buf *out, const char *s, long len, long pos) {
  S2Macro *m = G_TAIL_MAC;
  pos = pp_skip_blank(s, len, pos);
  if (!m || pos >= len || G_HAD_ERR) return NULL;
  G_TAIL_MAC = NULL;
  if (s[pos] != '(') return NULL;
  out->len = G_TAIL_POS;
  return m;
}

/* Expand the macro `m`, whose name ends at s[pos], into `out`. Returns the position
 * after the name, and after the arguments if it is a call. */
static long pp_expand_macro(S2Macro *m, const char *s, long len, long pos,
                            const char *fname, long line, S2Buf *out) {
  while (m) {
    char *args[128];
    int nargs = 0;
    if (m->nparams >= 0) {
      long k = pp_skip_blank(s, len, pos);
      if (k >= len || s[k] != '(') {
        /* Not a call here. See pp_tail_call() for a name at the end of the text. */
        G_TAIL_MAC = (k >= len) ? m : NULL;
        G_TAIL_POS = out->len;
        buf_s(out, m->name);
        break;
      }
      pos = pp_read_args(m, s, len, k + 1, args, &nargs);
      if (pos < 0) {
        /* A rescan of the rest for each open `F(` would take quadratic time */
        G_ERR_FILE = (char *)fname;
        G_ERR_LINE = line;
        s2_die2("unterminated macro invocation: ", m->name);
        return len;
      }
    }
    buf_b(out, ' ');
    pp_subst_macro(m, args, nargs, fname, line, out);
    buf_b(out, ' ');
    m = pp_tail_call(out, s, len, pos);
  }
  return pos;
}

/* Write the value of `defined NAME` or `defined(NAME)`, where `defined` ends at
 * s[pos]. Returns the position after the operand. */
static long pp_expand_defined(const char *s, long len, long pos, const char *fname, long line, S2Buf *out) {
  int has_paren;
  long end;
  char *id;
  pos = pp_skip_blank(s, len, pos);
  has_paren = (pos < len && s[pos] == '(');
  if (has_paren) pos = pp_skip_blank(s, len, pos + 1);
  if (pos < len && s[pos] == S2_PP_PAINT) pos++;
  if (pos >= len || !pp_is_id0((unsigned char)s[pos])) {
    s2_die_at(fname, line, "`defined` needs a macro name");
    return len;
  }
  end = pp_skip_name(s, len, pos);
  id = s2_strndup(s + pos, end - pos);
  buf_b(out, pp_find_macro(id) ? '1' : '0');
  s2_free(id);
  if (has_paren) {
    end = pp_skip_blank(s, len, end);
    if (end < len && s[end] == ')') end++;
  }
  return end;
}

static void pp_expand_text(const char *s, long len, const char *fname, long line, S2Buf *out) {
  long i = 0;
  G_TAIL_MAC = NULL;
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
    if (s[i] == S2_PP_PAINT) {
      long j = pp_skip_name(s, len, i + 1);
      buf_n(out, s + i, j - i);
      i = j;
      continue;
    }
    if (pp_is_id0((unsigned char)s[i])) {
      long j = pp_skip_name(s, len, i);
      char *id = s2_strndup(s + i, j - i);
      S2Macro *m = pp_find_macro(id);
      char num[32];
      if (strcmp(id, "__LINE__") == 0) {
        snprintf(num, sizeof(num), "%ld", line);
        buf_s(out, num);
      } else if (strcmp(id, "__FILE__") == 0) {
        pp_stringify(fname ? fname : "<input>", out);
      } else if (strcmp(id, "__COUNTER__") == 0) {
        snprintf(num, sizeof(num), "%ld", G_PP_COUNTER++);
        buf_s(out, num);
      } else if (G_PP_IN_IF && strcmp(id, "defined") == 0) {
        j = pp_expand_defined(s, len, j, fname, line, out);
      } else if (!m) {
        buf_n(out, s + i, j - i);
      } else if (pp_is_hidden(id)) {
        buf_b(out, S2_PP_PAINT);
        buf_n(out, s + i, j - i);
      } else {
        j = pp_expand_macro(m, s, len, j, fname, line, out);
      }
      s2_free(id);
      /* The expansion has no line ends. Write those of the call here, so that each
       * later line keeps its number. */
      for (; i < j; i++) {
        if (s[i] == '\n') { buf_b(out, '\n'); line++; }
      }
      continue;
    }
    if (s[i] == '\n') line++;
    buf_b(out, s[i]);
    i++;
  }
  G_PP_DEPTH--;
}

/* ---- Preprocessor #if Expression Evaluator --------------------------------
 * Each operand has the type intmax_t or uintmax_t (C99 6.10.1p4). `is_u` is 1
 * when the last value that a pe_*() function returned is unsigned. */

typedef struct PpEval {
  const char *s;
  long        len;
  long        pos;
  int         is_u;
  int         dead;  /* > 0 inside an operand that C does not evaluate */
} PpEval;

static void pe_skip(PpEval *e) {
  while (e->pos < e->len && (pp_is_sp((unsigned char)e->s[e->pos]) || e->s[e->pos] == S2_PP_PAINT)) e->pos++;
}

static s2_i64 pe_expr(PpEval *e);

static s2_i64 pe_primary(PpEval *e) {
  pe_skip(e);
  e->is_u = 0;
  if (e->pos >= e->len) return 0;
  if (e->s[e->pos] == '(') {
    s2_i64 v;
    e->pos++;
    v = pe_expr(e);
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == ')') e->pos++;
    return v;
  }
  if (e->s[e->pos] == '\'') return (s2_i64)s2_char_const(e->s, e->len, &e->pos, 0);
  if (e->s[e->pos] == 'L' && e->pos + 1 < e->len && e->s[e->pos + 1] == '\'') {
    e->pos++;
    return (s2_i64)s2_char_const(e->s, e->len, &e->pos, 1);
  }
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
      if (e->s[e->pos] == 'u' || e->s[e->pos] == 'U') e->is_u = 1;
      e->pos++;
    }
    if (v > S2_U64_C(0x7FFFFFFFUL, 0xFFFFFFFFUL)) e->is_u = 1;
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
  int c;
  if (G_HAD_ERR) return 0;
  if (++G_PP_DEPTH > 128) { G_PP_DEPTH--; s2_die("#if expression nesting too deep"); return 0; }
  pe_skip(e);
  c = (e->pos < e->len) ? e->s[e->pos] : 0;
  if (c == '+' || c == '-' || c == '~' || c == '!') {
    e->pos++;
    r = pe_unary(e);
    if (c == '-') r = (s2_i64)((s2_u64)0 - (s2_u64)r);
    else if (c == '~') r = (s2_i64)(~(s2_u64)r);
    else if (c == '!') { r = (r == 0); e->is_u = 0; }
  } else {
    r = pe_primary(e);
  }
  G_PP_DEPTH--;
  return r;
}

/* Look at the binary operator at the cursor. `op` gets its S2TK_* code or its
 * character, and `n` gets its length. The result is its precedence, or 0 when
 * there is no operator. */
static int pe_peek_op(PpEval *e, int *op, int *n) {
  int c, d;
  pe_skip(e);
  if (e->pos >= e->len) return 0;
  c = e->s[e->pos];
  d = (e->pos + 1 < e->len) ? e->s[e->pos + 1] : 0;
  *op = c;
  *n = 1;
  if (c == '*' || c == '/' || c == '%') return 10;
  if (c == '+' || c == '-') return 9;
  if ((c == '<' || c == '>') && d != c && d != '=') return 7;
  if (c == '&' && d != '&') return 5;
  if (c == '^') return 4;
  if (c == '|' && d != '|') return 3;
  *n = 2;
  if (c == '<' && d == '<') { *op = S2TK_SHL; return 8; }
  if (c == '>' && d == '>') { *op = S2TK_SHR; return 8; }
  if (c == '<') { *op = S2TK_LE; return 7; }
  if (c == '>') { *op = S2TK_GE; return 7; }
  if (c == '=' && d == '=') { *op = S2TK_EQ; return 6; }
  if (c == '!' && d == '=') { *op = S2TK_NE; return 6; }
  if (c == '&') { *op = S2TK_AND; return 2; }
  if (c == '|') { *op = S2TK_OR; return 1; }
  return 0;
}

/* Compute `l op r`. `lu` is 1 when `l` is unsigned, and `e->is_u` is 1 when `r`
 * is unsigned. If one operand is unsigned, the operation is unsigned. */
static s2_i64 pe_apply(PpEval *e, int op, s2_i64 l, int lu, s2_i64 r) {
  s2_u64 a = (s2_u64)l;
  s2_u64 b = (s2_u64)r;
  int is_u = lu || e->is_u;

  if (op == S2TK_SHL || op == S2TK_SHR) {
    /* The result has the type of the left operand. C does not define a count
     * below 0 or above 63. Here such a count moves all the bits out. */
    e->is_u = lu;
    if (r < 0 || r > 63) return (op == S2TK_SHR && !lu && l < 0) ? (s2_i64)-1 : (s2_i64)0;
    if (op == S2TK_SHL) return (s2_i64)(a << (int)r);
    return lu ? (s2_i64)(a >> (int)r) : (l >> (int)r);
  }

  e->is_u = 0;
  if (op == S2TK_OR) return (l != 0 || r != 0);
  if (op == S2TK_AND) return (l != 0 && r != 0);
  if (op == S2TK_EQ) return (a == b);
  if (op == S2TK_NE) return (a != b);
  if (op == '<') return is_u ? (a < b) : (l < r);
  if (op == '>') return is_u ? (a > b) : (l > r);
  if (op == S2TK_LE) return is_u ? (a <= b) : (l <= r);
  if (op == S2TK_GE) return is_u ? (a >= b) : (l >= r);

  e->is_u = is_u;
  if (op == '+') return (s2_i64)(a + b);
  if (op == '-') return (s2_i64)(a - b);
  if (op == '*') return (s2_i64)(a * b);
  if (op == '&') return (s2_i64)(a & b);
  if (op == '^') return (s2_i64)(a ^ b);
  if (op == '|') return (s2_i64)(a | b);
  if (r == 0) {
    if (e->dead == 0) s2_die("division by zero in #if");
    return 0;
  }
  if (is_u) return (op == '/') ? (s2_i64)(a / b) : (s2_i64)(a % b);
  if (r == -1) return (op == '/') ? (s2_i64)((s2_u64)0 - a) : (s2_i64)0;
  return (op == '/') ? (l / r) : (l % r);
}

/* Read operands and operators with a precedence of `min` or more */
static s2_i64 pe_binary(PpEval *e, int min) {
  s2_i64 l = pe_unary(e);
  for (;;) {
    int op = 0;
    int n = 0;
    int lu = e->is_u;
    int skip;
    s2_i64 r;
    int prec = pe_peek_op(e, &op, &n);
    if (prec == 0 || prec < min) break;
    e->pos += n;
    skip = (op == S2TK_AND && l == 0) || (op == S2TK_OR && l != 0);
    e->dead += skip;
    r = pe_binary(e, prec + 1);
    e->dead -= skip;
    l = pe_apply(e, op, l, lu, r);
  }
  return l;
}

static s2_i64 pe_expr(PpEval *e) {
  s2_i64 c;
  if (G_HAD_ERR) return 0;
  if (++G_PP_DEPTH > 128) { G_PP_DEPTH--; s2_die("#if expression nesting too deep"); return 0; }
  c = pe_binary(e, 1);
  pe_skip(e);
  if (e->pos < e->len && e->s[e->pos] == '?') {
    int skip = (c == 0);
    int tu;
    s2_i64 t, f;
    e->pos++;
    e->dead += skip;
    t = pe_expr(e);
    e->dead -= skip;
    tu = e->is_u;
    pe_skip(e);
    if (e->pos < e->len && e->s[e->pos] == ':') e->pos++;
    e->dead += !skip;
    f = pe_expr(e);
    e->dead -= !skip;
    e->is_u = tu || e->is_u;
    c = skip ? f : t;
  }
  G_PP_DEPTH--;
  return c;
}

static s2_i64 pp_eval_if(const char *expr, long len, const char *fname, long line) {
  S2Buf exp;
  PpEval ev;
  buf_init(&exp);
  G_PP_IN_IF = 1; /* the operand of `defined` must not expand */
  pp_expand_text(expr, len, fname, line, &exp);
  G_PP_IN_IF = 0;
  ev.s = (const char *)exp.d;
  ev.len = exp.len;
  ev.pos = 0;
  ev.is_u = 0;
  ev.dead = 0;
  G_ERR_FILE = (char *)fname;
  G_ERR_LINE = line;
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

/* Position of a `(` that can complete a macro call, or -1. C99 permits a line end
 * between the name of the macro and the `(`. The name, or a call that gives the name,
 * is then at the end of `chunk`, and the next line starts at clean[pos]. */
static long pp_next_paren(S2Buf *chunk, const char *clean, long clen, long pos) {
  long end = chunk->len;
  while (end > 0 && pp_is_sp(chunk->d[end - 1])) end--;
  if (end == 0 || !(pp_is_id(chunk->d[end - 1]) || chunk->d[end - 1] == ')')) return -1;
  pos = pp_skip_blank(clean, clen, pos);
  return (pos < clen && clean[pos] == '(') ? pos : -1;
}

/* The name can have any length. A marker that is cut off has no line end, and the
 * lexer would then skip the first line of the source. */
static void pp_emit_line_marker(S2Buf *out, const char *fname, long line) {
  char head[40];
  snprintf(head, sizeof(head), "\n#line %ld \"", line);
  buf_s(out, head);
  buf_s(out, fname ? fname : "<input>");
  buf_s(out, "\"\n");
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
          if (!params) return;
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
              if (np >= 64) { s2_die_at(fname, line, "too many macro parameters (max 64)"); return; }
              params[np++] = s2_strndup(clean + ps, p - ps);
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
          /* The line end after the marker moves the lexer to the next line */
          pp_emit_line_marker(out, fname, line);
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
        /* The line end after the marker moves the lexer to the next line */
        pp_emit_line_marker(out, fname, line);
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
      long call_at = -1; /* a `(` on a later line that can complete a macro call */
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
          /* A `)` whose `(` is before this chunk must not hide a later open `(` */
          if (ch == '(') par++;
          else if (ch == ')' && par > 0) par--;
          ci++;
        }
        if (par == 0 && pos > call_at) call_at = pp_next_paren(&chunk, clean, clen, pos);
        if ((par > 0 || pos <= call_at) && pos < clen && !G_HAD_ERR) {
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
      s2_free(chunk.d);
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
