/*
 * ext/shimu_ext.h — Single-Header C99 / C++11 IPC Bridge SDK for shimu Extensions
 *
 * Zero dependencies, strict ISO C99 & C++11/17/20 compatible.
 * Protocol: newline-delimited JSON objects on stdin/stdout.
 *   Request:  {"op":"<name>", ...}\n
 *   Response: {"ok":true,"result":...}\n  or  {"ok":false,"err":"..."}\n
 * Built-in ops handled automatically: "ping" -> "pong", "quit" -> clean exit.
 */
#ifndef SHIMU_EXT_H
#define SHIMU_EXT_H

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

static inline void shimu_ext_print_json_str(FILE *fp, const char *s) {
  fputc('"', fp);
  if (s) {
    for (; *s; s++) {
      unsigned char c = (unsigned char)*s;
      if (c == '"') fputs("\\\"", fp);
      else if (c == '\\') fputs("\\\\", fp);
      else if (c == '\b') fputs("\\b", fp);
      else if (c == '\f') fputs("\\f", fp);
      else if (c == '\n') fputs("\\n", fp);
      else if (c == '\r') fputs("\\r", fp);
      else if (c == '\t') fputs("\\t", fp);
      else if (c < 0x20) fprintf(fp, "\\u%04x", (unsigned)c);
      else fputc((int)c, fp);
    }
  }
  fputc('"', fp);
}

static inline void shimu_ext_reply_ok_str(const char *val) {
  fputs("{\"ok\":true,\"result\":", stdout);
  shimu_ext_print_json_str(stdout, val ? val : "");
  fputs("}\n", stdout);
  fflush(stdout);
}

static inline void shimu_ext_reply_ok_int(long long val) {
  fprintf(stdout, "{\"ok\":true,\"result\":%lld}\n", val);
  fflush(stdout);
}

static inline void shimu_ext_reply_ok_raw(const char *raw_json) {
  fprintf(stdout, "{\"ok\":true,\"result\":%s}\n", raw_json ? raw_json : "null");
  fflush(stdout);
}

static inline void shimu_ext_reply_err(const char *msg) {
  fputs("{\"ok\":false,\"err\":", stdout);
  shimu_ext_print_json_str(stdout, msg ? msg : "error");
  fputs("}\n", stdout);
  fflush(stdout);
}

static inline int shimu_ext_hex4(const char *p, unsigned int *out) {
  unsigned int v = 0;
  int i;
  for (i = 0; i < 4; i++) {
    char c = p[i];
    unsigned int d;
    if (c >= '0' && c <= '9') d = (unsigned int)(c - '0');
    else if (c >= 'a' && c <= 'f') d = (unsigned int)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') d = (unsigned int)(c - 'A' + 10);
    else return 0;
    v = (v << 4) | d;
  }
  *out = v;
  return 1;
}

static inline int shimu_ext_put_utf8(char *out, size_t outsz, size_t *n, unsigned int cp) {
  unsigned char tmp[4];
  size_t len = 0;
  if (cp <= 0x7Fu) {
    tmp[0] = (unsigned char)cp; len = 1;
  } else if (cp <= 0x7FFu) {
    tmp[0] = (unsigned char)(0xC0u | (cp >> 6));
    tmp[1] = (unsigned char)(0x80u | (cp & 0x3Fu));
    len = 2;
  } else if (cp <= 0xFFFFu) {
    tmp[0] = (unsigned char)(0xE0u | (cp >> 12));
    tmp[1] = (unsigned char)(0x80u | ((cp >> 6) & 0x3Fu));
    tmp[2] = (unsigned char)(0x80u | (cp & 0x3Fu));
    len = 3;
  } else if (cp <= 0x10FFFFu) {
    tmp[0] = (unsigned char)(0xF0u | (cp >> 18));
    tmp[1] = (unsigned char)(0x80u | ((cp >> 12) & 0x3Fu));
    tmp[2] = (unsigned char)(0x80u | ((cp >> 6) & 0x3Fu));
    tmp[3] = (unsigned char)(0x80u | (cp & 0x3Fu));
    len = 4;
  } else {
    return 0;
  }
  if (*n + len >= outsz) return 0;
  memcpy(out + *n, tmp, len);
  *n += len;
  return 1;
}

static inline int shimu_ext_decode_str(const char *p, char *out, size_t outsz, const char **end_out) {
  size_t n = 0;
  int truncated = 0;
  int ok = 1;
  if (out && outsz > 0) out[0] = '\0';
  if (!p || *p != '"') {
    if (end_out) *end_out = p;
    return 0;
  }
  p++;
  while (*p && *p != '"') {
    char c = *p++;
    if (c == '\\') {
      char e = *p;
      if (!e) { ok = 0; break; }
      p++;
      if (e == 'n') c = '\n';
      else if (e == 'r') c = '\r';
      else if (e == 't') c = '\t';
      else if (e == 'b') c = '\b';
      else if (e == 'f') c = '\f';
      else if (e == '"' || e == '\\' || e == '/') c = e;
      else if (e == 'u') {
        unsigned int cp = 0;
        if (!shimu_ext_hex4(p, &cp)) { ok = 0; continue; }
        p += 4;
        if (cp >= 0xD800u && cp <= 0xDBFFu && p[0] == '\\' && p[1] == 'u') {
          unsigned int lo = 0;
          if (shimu_ext_hex4(p + 2, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
            p += 6;
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
          }
        }
        if (cp == 0) { ok = 0; continue; }
        if (out && outsz > 0) {
          if (!shimu_ext_put_utf8(out, outsz, &n, cp)) truncated = 1;
        }
        continue;
      } else {
        ok = 0;
        continue;
      }
    }
    if (out && outsz > 0) {
      if (n + 1 < outsz) out[n++] = c;
      else truncated = 1;
    }
  }
  if (*p == '"') p++;
  else ok = 0;
  if (end_out) *end_out = p;
  if (!ok || truncated) {
    if (out && outsz > 0) out[0] = '\0';
    return 0;
  }
  if (out && outsz > 0) out[n] = '\0';
  return 1;
}

static inline int shimu_ext_key_eq(const char *p, const char *key, const char **end_out) {
  size_t pos = 0;
  int match = 1;
  int ok = 1;
  if (!p || *p != '"' || !key) {
    if (end_out) *end_out = p;
    return 0;
  }
  p++;
  while (*p && *p != '"') {
    char c = *p++;
    if (c == '\\') {
      char e = *p;
      if (!e) { ok = 0; break; }
      p++;
      if (e == 'n') c = '\n';
      else if (e == 'r') c = '\r';
      else if (e == 't') c = '\t';
      else if (e == 'b') c = '\b';
      else if (e == 'f') c = '\f';
      else if (e == '"' || e == '\\' || e == '/') c = e;
      else if (e == 'u') {
        unsigned int cp = 0;
        if (!shimu_ext_hex4(p, &cp)) { ok = 0; continue; }
        p += 4;
        if (cp >= 0xD800u && cp <= 0xDBFFu && p[0] == '\\' && p[1] == 'u') {
          unsigned int lo = 0;
          if (shimu_ext_hex4(p + 2, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
            p += 6;
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
          }
        }
        if (cp == 0) { ok = 0; continue; }
        {
          char u8[5];
          size_t un = 0;
          size_t i;
          if (!shimu_ext_put_utf8(u8, sizeof(u8), &un, cp)) { ok = 0; continue; }
          for (i = 0; i < un; i++) {
            if (match && key[pos] == u8[i]) pos++;
            else match = 0;
          }
        }
        continue;
      } else {
        ok = 0;
        continue;
      }
    }
    if (match && key[pos] == c) pos++;
    else match = 0;
  }
  if (*p == '"') p++;
  else ok = 0;
  if (end_out) *end_out = p;
  return ok && match && key[pos] == '\0';
}

static inline const char *shimu_ext_find_key(const char *json, const char *key) {
  const char *p = json;
  int depth = 0;
  int expect_key = 0;
  if (!json || !key) return NULL;
  while (*p) {
    char c = *p;
    if (c == '"') {
      const char *after = NULL;
      if (depth == 1 && expect_key) {
        int matched = shimu_ext_key_eq(p, key, &after);
        expect_key = 0;
        if (matched) {
          const char *q = after;
          while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
          if (*q == ':') {
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            return q;
          }
        }
        p = after;
      } else {
        shimu_ext_decode_str(p, NULL, 0, &after);
        p = after;
      }
    } else if (c == '{') {
      depth++;
      expect_key = (depth == 1) ? 1 : 0;
      p++;
    } else if (c == '}') {
      if (depth > 0) depth--;
      expect_key = 0;
      p++;
    } else if (c == '[') {
      depth++;
      expect_key = 0;
      p++;
    } else if (c == ']') {
      if (depth > 0) depth--;
      expect_key = 0;
      p++;
    } else if (c == ',') {
      if (depth == 1) expect_key = 1;
      p++;
    } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      p++;
    } else {
      if (depth == 1) expect_key = 0;
      p++;
    }
  }
  return NULL;
}

static inline int shimu_ext_json_str(const char *json, const char *key, char *out, size_t outsz) {
  const char *p = shimu_ext_find_key(json, key);
  if (!out || outsz == 0) return 0;
  out[0] = '\0';
  if (!p || *p != '"') return 0;
  return shimu_ext_decode_str(p, out, outsz, NULL);
}

static inline long long shimu_ext_json_int(const char *json, const char *key, long long def_val) {
  const char *p = shimu_ext_find_key(json, key);
  char *end = NULL;
  long long v;
  if (!p) return def_val;
  if (!(*p == '-' || (*p >= '0' && *p <= '9'))) return def_val;
  errno = 0;
  v = strtoll(p, &end, 10);
  if (end == p || errno == ERANGE) return def_val;
  if (*end != '\0' && *end != ',' && *end != '}' && *end != ']' &&
      *end != ' ' && *end != '\t' && *end != '\r' && *end != '\n') {
    return def_val;
  }
  return v;
}

typedef int (*shimu_ext_handler_fn)(const char *op, const char *line, void *userdata);

/* Read an arbitrarily long NDJSON line up to max_bytes (draining overflow cleanly).
 * Returns: 1 = complete line, 0 = EOF, -1 = line exceeded max_bytes (drained). */
static inline int shimu_ext_read_line(FILE *fp, char **bufp, size_t *capp, size_t max_bytes) {
  size_t len = 0;
  if (!*bufp || *capp == 0) {
    *capp = 65536;
    *bufp = (char *)malloc(*capp);
    if (!*bufp) return 0;
  }
  for (;;) {
    int ch = fgetc(fp);
    if (ch == EOF) {
      if (len == 0) return 0;
      (*bufp)[len] = '\0';
      return 1;
    }
    if (ch == '\n') {
      (*bufp)[len] = '\0';
      return 1;
    }
    if (len + 1 >= max_bytes) {
      while (ch != EOF && ch != '\n') ch = fgetc(fp);
      (*bufp)[0] = '\0';
      return -1;
    }
    if (len + 2 >= *capp) {
      size_t ncap = (*capp) * 2;
      char *nb;
      if (ncap > max_bytes) ncap = max_bytes;
      nb = (char *)realloc(*bufp, ncap);
      if (!nb) {
        while (ch != EOF && ch != '\n') ch = fgetc(fp);
        return -1;
      }
      *bufp = nb;
      *capp = ncap;
    }
    (*bufp)[len++] = (char)ch;
  }
}

static inline int shimu_ext_serve(shimu_ext_handler_fn handler, void *userdata) {
  char *line = NULL;
  size_t cap = 0;
  char op[128];
  int st;
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  while ((st = shimu_ext_read_line(stdin, &line, &cap, 16u * 1024u * 1024u)) != 0) {
    if (st < 0) {
      shimu_ext_reply_err("request line exceeds 16 MiB limit");
      continue;
    }
    {
      const char *ls = line;
      size_t ll = strlen(line);
      while (*ls == ' ' || *ls == '\t' || *ls == '\r') ls++;
      while (ll > 0 && (line[ll - 1] == ' ' || line[ll - 1] == '\t' || line[ll - 1] == '\r')) ll--;
      if (*ls != '{' || ll == 0 || line[ll - 1] != '}') {
        shimu_ext_reply_err("malformed json object");
        continue;
      }
    }
    if (!shimu_ext_json_str(line, "op", op, sizeof(op))) {
      shimu_ext_reply_err("missing op");
      continue;
    }
    if (strcmp(op, "ping") == 0) {
      shimu_ext_reply_ok_str("pong");
      continue;
    }
    if (strcmp(op, "quit") == 0) {
      shimu_ext_reply_ok_str("bye");
      break;
    }
    if (handler) {
      int rc = handler(op, line, userdata);
      if (rc < 0) break;
    } else {
      shimu_ext_reply_err("unknown op");
    }
  }
  free(line);
  return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* SHIMU_EXT_H */
