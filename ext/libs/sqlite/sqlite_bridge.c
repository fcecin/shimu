/*
 * ext/libs/sqlite/sqlite_bridge.c — Persistent NDJSON SQLite3 Worker via shimu_ext.h
 *
 * Compiled against the official public-domain SQLite3 amalgamation (sqlite3.c)
 * via ext/compilers/cc. Zero host libsqlite3-dev required.
 *
 * Features:
 *   - Dynamically sized SQL buffer (no 60 KB cap)
 *   - Buffers entire JSON result before writing so mid-query errors emit {"ok":false}
 *   - Handles non-finite floats (null), NUL-containing TEXT, hex BLOBs, duplicate columns,
 *     multi-statement SQL via pzTail, and --readonly mode for non-mutating inspection
 */
#include "shimu_ext.h"
#include "sqlite3.h"
#include <math.h>
#include <stdint.h>

typedef struct {
  char  *data;
  size_t len;
  size_t cap;
  int    oom;
} SqlSB;

static void sb_init(SqlSB *sb) {
  sb->cap = 4096;
  sb->len = 0;
  sb->oom = 0;
  sb->data = (char *)malloc(sb->cap);
  if (!sb->data) { sb->cap = 0; sb->oom = 1; }
  else sb->data[0] = '\0';
}

static void sb_free(SqlSB *sb) {
  free(sb->data);
  sb->data = NULL;
  sb->len = sb->cap = 0;
}

static void sb_grow(SqlSB *sb, size_t need) {
  if (sb->oom) return;
  if (need > SIZE_MAX - sb->len - 1) { sb->oom = 1; return; }
  if (sb->len + need + 1 <= sb->cap) return;
  size_t req = sb->len + need + 1;
  size_t ncap = sb->cap ? sb->cap : 4096;
  while (ncap < req) {
    if (ncap > SIZE_MAX / 2) { ncap = req; break; }
    ncap *= 2;
  }
  char *nd = (char *)realloc(sb->data, ncap);
  if (!nd) { sb->oom = 1; return; }
  sb->data = nd;
  sb->cap = ncap;
}

static void sb_putc(SqlSB *sb, char c) {
  sb_grow(sb, 1);
  if (sb->oom) return;
  sb->data[sb->len++] = c;
  sb->data[sb->len] = '\0';
}

static void sb_puts(SqlSB *sb, const char *s) {
  size_t n = strlen(s);
  sb_grow(sb, n);
  if (sb->oom) return;
  memcpy(sb->data + sb->len, s, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
}

static void sb_put_utf8_fffd(SqlSB *sb) {
  sb_putc(sb, (char)0xEF);
  sb_putc(sb, (char)0xBF);
  sb_putc(sb, (char)0xBD);
}

static void sb_put_json_str_n(SqlSB *sb, const unsigned char *s, size_t n) {
  sb_putc(sb, '"');
  for (size_t i = 0; i < n; i++) {
    unsigned char c = s[i];
    if (c == '"') sb_puts(sb, "\\\"");
    else if (c == '\\') sb_puts(sb, "\\\\");
    else if (c == '\b') sb_puts(sb, "\\b");
    else if (c == '\f') sb_puts(sb, "\\f");
    else if (c == '\n') sb_puts(sb, "\\n");
    else if (c == '\r') sb_puts(sb, "\\r");
    else if (c == '\t') sb_puts(sb, "\\t");
    else if (c == 0) {
      sb_put_utf8_fffd(sb);
    } else if (c < 0x20) {
      char u[8];
      snprintf(u, sizeof(u), "\\u%04x", (unsigned)c);
      sb_puts(sb, u);
    } else if (c < 0x80) {
      sb_putc(sb, (char)c);
    } else if (c >= 0xC2 && c <= 0xDF && i + 1 < n && (s[i + 1] & 0xC0) == 0x80) {
      sb_putc(sb, (char)c);
      sb_putc(sb, (char)s[i + 1]);
      i += 1;
    } else if (c >= 0xE0 && c <= 0xEF && i + 2 < n &&
               (s[i + 1] & 0xC0) == 0x80 && (s[i + 2] & 0xC0) == 0x80 &&
               !(c == 0xE0 && s[i + 1] < 0xA0) &&
               !(c == 0xED && s[i + 1] >= 0xA0)) {
      sb_putc(sb, (char)c);
      sb_putc(sb, (char)s[i + 1]);
      sb_putc(sb, (char)s[i + 2]);
      i += 2;
    } else if (c >= 0xF0 && c <= 0xF4 && i + 3 < n &&
               (s[i + 1] & 0xC0) == 0x80 && (s[i + 2] & 0xC0) == 0x80 &&
               (s[i + 3] & 0xC0) == 0x80 &&
               !(c == 0xF0 && s[i + 1] < 0x90) &&
               !(c == 0xF4 && s[i + 1] >= 0x90)) {
      sb_putc(sb, (char)c);
      sb_putc(sb, (char)s[i + 1]);
      sb_putc(sb, (char)s[i + 2]);
      sb_putc(sb, (char)s[i + 3]);
      i += 3;
    } else {
      sb_put_utf8_fffd(sb);
    }
  }
  sb_putc(sb, '"');
}

static void sb_put_json_blob(SqlSB *sb, const unsigned char *b, size_t n) {
  static const char hex[] = "0123456789abcdef";
  sb_puts(sb, "\"0x");
  sb_grow(sb, n * 2 + 1);
  if (!sb->oom) {
    for (size_t i = 0; i < n; i++) {
      sb->data[sb->len++] = hex[(b[i] >> 4) & 0xFu];
      sb->data[sb->len++] = hex[b[i] & 0xFu];
    }
    sb->data[sb->len++] = '"';
    sb->data[sb->len] = '\0';
  }
}

static int handle_sql(const char *op, const char *line, void *ud) {
  sqlite3 *db = (sqlite3 *)ud;
  size_t sql_cap = strlen(line) + 16;
  char *sql = (char *)malloc(sql_cap);
  if (!sql) {
    shimu_ext_reply_err("out of memory");
    return 0;
  }

  if (strcmp(op, "exec") == 0) {
    char *errmsg = NULL;
    if (!shimu_ext_json_str(line, "sql", sql, sql_cap)) {
      free(sql);
      shimu_ext_reply_err("missing sql");
      return 0;
    }
    if (sqlite3_exec(db, sql, NULL, NULL, &errmsg) != SQLITE_OK) {
      shimu_ext_reply_err(errmsg ? errmsg : sqlite3_errmsg(db));
      if (errmsg) sqlite3_free(errmsg);
      free(sql);
      return 0;
    }
    free(sql);
    shimu_ext_reply_ok_int((long long)sqlite3_changes(db));
    return 0;
  }

  if (strcmp(op, "query") == 0) {
    if (!shimu_ext_json_str(line, "sql", sql, sql_cap)) {
      free(sql);
      shimu_ext_reply_err("missing sql");
      return 0;
    }
    SqlSB out;
    sb_init(&out);
    sb_puts(&out, "[]");
    const char *p = sql;
    while (*p) {
      while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ';') p++;
      if (!*p) break;
      sqlite3_stmt *stmt = NULL;
      const char *tail = NULL;
      if (sqlite3_prepare_v2(db, p, -1, &stmt, &tail) != SQLITE_OK) {
        sb_free(&out);
        shimu_ext_reply_err(sqlite3_errmsg(db));
        free(sql);
        return 0;
      }
      if (!stmt) {
        p = (tail && tail > p) ? tail : (p + strlen(p));
        continue;
      }
      int ncols = sqlite3_column_count(stmt);
      /* Precompute collision-free column names once per statement (handles id, id, id_2 AND id, id_2, id) */
      char **col_names = NULL;
      if (ncols > 0) {
        col_names = (char **)calloc((size_t)ncols, sizeof(char *));
        if (!col_names) {
          sqlite3_finalize(stmt);
          sb_free(&out);
          shimu_ext_reply_err("out of memory");
          free(sql);
          return 0;
        }
        for (int i = 0; i < ncols; i++) {
          const char *cname = sqlite3_column_name(stmt, i);
          if (!cname) cname = "";
          size_t clen = strlen(cname);
          char *cand = (char *)malloc(clen + 32);
          if (!cand) {
            for (int j = 0; j < i; j++) free(col_names[j]);
            free(col_names);
            sqlite3_finalize(stmt);
            sb_free(&out);
            shimu_ext_reply_err("out of memory");
            free(sql);
            return 0;
          }
          strcpy(cand, cname);
          int dup_first = 0;
          for (int prev = 0; prev < i; prev++) {
            if (strcmp(col_names[prev], cand) == 0) { dup_first = 1; break; }
          }
          if (dup_first) {
            int suffix = 2;
            for (;;) {
              snprintf(cand, clen + 32, "%s_%d", cname, suffix++);
              int clash = 0;
              for (int prev = 0; prev < i; prev++) {
                if (strcmp(col_names[prev], cand) == 0) { clash = 1; break; }
              }
              for (int all = 0; !clash && all < ncols; all++) {
                const char *rn = sqlite3_column_name(stmt, all);
                if (rn && strcmp(rn, cand) == 0) { clash = 1; break; }
              }
              if (!clash) break;
            }
          }
          col_names[i] = cand;
        }
      }
      SqlSB cur;
      sb_init(&cur);
      sb_putc(&cur, '[');
      int first_row = 1;
      for (;;) {
        int rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
          if (!first_row) sb_putc(&cur, ',');
          first_row = 0;
          sb_putc(&cur, '{');
          for (int i = 0; i < ncols; i++) {
            int t = sqlite3_column_type(stmt, i);
            const char *cname = col_names ? col_names[i] : "";
            if (i > 0) sb_putc(&cur, ',');
            sb_put_json_str_n(&cur, (const unsigned char *)cname, strlen(cname));
            sb_putc(&cur, ':');
            if (t == SQLITE_INTEGER) {
              char nb[32];
              snprintf(nb, sizeof(nb), "%lld", (long long)sqlite3_column_int64(stmt, i));
              sb_puts(&cur, nb);
            } else if (t == SQLITE_FLOAT) {
              double dv = sqlite3_column_double(stmt, i);
              if (!isfinite(dv)) {
                sb_puts(&cur, "null");
              } else {
                char nb[64];
                snprintf(nb, sizeof(nb), "%.17g", dv);
                if (!strchr(nb, '.') && !strchr(nb, 'e') && !strchr(nb, 'E')) {
                  strncat(nb, ".0", sizeof(nb) - strlen(nb) - 1);
                }
                sb_puts(&cur, nb);
              }
            } else if (t == SQLITE_NULL) {
              sb_puts(&cur, "null");
            } else if (t == SQLITE_BLOB) {
              const unsigned char *bl = (const unsigned char *)sqlite3_column_blob(stmt, i);
              int blen = sqlite3_column_bytes(stmt, i);
              sb_put_json_blob(&cur, bl ? bl : (const unsigned char *)"", blen > 0 ? (size_t)blen : 0);
            } else {
              const unsigned char *tx = sqlite3_column_text(stmt, i);
              int tlen = sqlite3_column_bytes(stmt, i);
              sb_put_json_str_n(&cur, tx ? tx : (const unsigned char *)"", tlen > 0 ? (size_t)tlen : 0);
            }
          }
          sb_putc(&cur, '}');
        } else if (rc == SQLITE_DONE) {
          break;
        } else {
          const char *em = sqlite3_errmsg(db);
          if (col_names) {
            for (int j = 0; j < ncols; j++) free(col_names[j]);
            free(col_names);
          }
          sqlite3_finalize(stmt);
          sb_free(&cur);
          sb_free(&out);
          shimu_ext_reply_err(em ? em : "sqlite3_step failed");
          free(sql);
          return 0;
        }
      }
      sb_putc(&cur, ']');
      if (col_names) {
        for (int j = 0; j < ncols; j++) free(col_names[j]);
        free(col_names);
      }
      int frc = sqlite3_finalize(stmt);
      if (frc != SQLITE_OK) {
        const char *em = sqlite3_errmsg(db);
        sb_free(&cur);
        sb_free(&out);
        shimu_ext_reply_err(em ? em : "sqlite3_finalize failed");
        free(sql);
        return 0;
      }
      if (cur.oom) {
        sb_free(&cur);
        sb_free(&out);
        shimu_ext_reply_err("out of memory");
        free(sql);
        return 0;
      }
      if (ncols > 0) {
        sb_free(&out);
        out = cur;
      } else {
        sb_free(&cur);
      }
      p = (tail && tail > p) ? tail : (p + strlen(p));
    }
    if (out.oom) {
      shimu_ext_reply_err("out of memory");
    } else if (out.len > 4000000) {
      shimu_ext_reply_err("query result exceeds 4 MiB IPC frame limit");
    } else {
      shimu_ext_reply_ok_raw(out.data ? out.data : "[]");
    }
    sb_free(&out);
    free(sql);
    return 0;
  }

  free(sql);
  shimu_ext_reply_err("unknown op (expected exec or query)");
  return 0;
}

int main(int argc, char **argv) {
  const char *path = ":memory:";
  int readonly = 0;
  int end_opts = 0;
  for (int i = 1; i < argc; i++) {
    if (!end_opts && strcmp(argv[i], "--") == 0) end_opts = 1;
    else if (!end_opts && strcmp(argv[i], "--readonly") == 0) readonly = 1;
    else path = argv[i];
  }
  sqlite3 *db = NULL;
  int flags = readonly ? SQLITE_OPEN_READONLY : (SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
  if (sqlite3_open_v2(path, &db, flags, NULL) != SQLITE_OK) {
    fprintf(stderr, "sqlite3_open failed: %s\n", db ? sqlite3_errmsg(db) : "oom");
    if (db) sqlite3_close(db);
    return 1;
  }
  shimu_ext_serve(handle_sql, db);
  sqlite3_close(db);
  return 0;
}
