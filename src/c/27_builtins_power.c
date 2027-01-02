/* @doc-c-module C99 Time, SemVer, PRNG & Bundler | ISO-8601 calendar & cron matching, SemVer 2.0.0 ranges, SplitMix64 PRNG/UUIDv4, Markdown tables, fs walk/glob/copy, and self/bundle. */
/* ---- Batch 3 Builtins: ISO-8601 Time, SemVer, PRNG/UUID, Text/Table/List/Map, FS Walk/Glob/Copy, Self-Bundle ---- */

/* ---- Howard Hinnant ISO-8601 Civil Calendar ---- */
static int days_in_month_c(i64 y, int m) {
  static const int dim[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (m < 1 || m > 12) return 0;
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
  return dim[m - 1];
}

static i64 days_from_civil_c(i64 y, i64 m, i64 d) {
  i64 cy = y - (m <= 2 ? 1 : 0);
  i64 era = (cy >= 0 ? cy : cy - 399) / 400;
  i64 yoe = cy - era * 400;
  i64 doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  i64 doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static int time_split_utc_c(i64 sec, cstr caller, i64 *oy, i64 *om, i64 *od, i64 *oh, i64 *omi, i64 *os, i64 *odays) {
  if (sec < -62135596800LL || sec > 253402300799LL) {
    rerr("%s: epoch out of ISO-8601 range (0001..9999)", caller);
    return 0;
  }
  i64 days, rem;
  if (sec >= 0) { days = sec / 86400; rem = sec % 86400; }
  else { days = (sec - 86399) / 86400; rem = sec - days * 86400; }
  *oh = rem / 3600; *omi = (rem % 3600) / 60; *os = rem % 60; *odays = days;
  i64 z = days + 719468;
  i64 era = (z >= 0 ? z : z - 146096) / 146097;
  i64 doe = z - era * 146097;
  i64 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  i64 y = yoe + era * 400;
  i64 doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  i64 mp = (5 * doy + 2) / 153;
  i64 d = doy - (153 * mp + 2) / 5 + 1;
  i64 m = mp + (mp < 10 ? 3 : -9);
  if (m <= 2) y += 1;
  *oy = y; *om = m; *od = d;
  return 1;
}

static Val *time_format_iso_c(i64 sec) {
  i64 y, m, d, hh, mm, ss, days;
  if (!time_split_utc_c(sec, "time/format-iso", &y, &m, &d, &hh, &mm, &ss, &days)) return V_NIL;
  char buf[64];
  snprintf(buf, sizeof(buf), "%04lld-%02lld-%02lldT%02lld:%02lld:%02lldZ", y, m, d, hh, mm, ss);
  return mks(buf);
}

static int parse_fixed_digits_c(cstr p, uz n, i64 *out) {
  i64 v = 0;
  FOR(i, n) {
    if (p[i] < '0' || p[i] > '9') return 0;
    v = v * 10 + (p[i] - '0');
  }
  *out = v;
  return 1;
}

static Val *time_parse_iso_c(cstr s, uz len) {
  if (len < 10) RERR("time/parse-iso: invalid ISO-8601 string");
  if (s[4] != '-' || s[7] != '-') RERR("time/parse-iso: invalid date format");
  i64 y = 0, m = 0, d = 0;
  if (!parse_fixed_digits_c(s, 4, &y)) RERR("time/parse-iso: invalid year");
  if (!parse_fixed_digits_c(s + 5, 2, &m)) RERR("time/parse-iso: invalid month");
  if (!parse_fixed_digits_c(s + 8, 2, &d)) RERR("time/parse-iso: invalid day");
  if (y < 1 || m < 1 || m > 12) RERR("time/parse-iso: date out of range");
  if (d < 1 || d > days_in_month_c(y, (int)m)) RERR("time/parse-iso: day out of range for month");
  i64 hh = 0, mm = 0, ss = 0, tz = 0;
  if (len > 10) {
    if (len < 19 || (s[10] != 'T' && s[10] != 't' && s[10] != ' ') || s[13] != ':' || s[16] != ':')
      RERR("time/parse-iso: invalid time format");
    if (!parse_fixed_digits_c(s + 11, 2, &hh)) RERR("time/parse-iso: invalid hour");
    if (!parse_fixed_digits_c(s + 14, 2, &mm)) RERR("time/parse-iso: invalid minute");
    if (!parse_fixed_digits_c(s + 17, 2, &ss)) RERR("time/parse-iso: invalid second");
    if (hh > 23 || mm > 59 || ss > 59) RERR("time/parse-iso: time component out of range");
    uz tlen = len - 19;
    cstr tzs = s + 19;
    if (tlen == 0 || (tlen == 1 && (tzs[0] == 'Z' || tzs[0] == 'z'))) {
      tz = 0;
    } else if (tlen == 6 && (tzs[0] == '+' || tzs[0] == '-') && tzs[3] == ':') {
      i64 tzh = 0, tzm = 0;
      if (!parse_fixed_digits_c(tzs + 1, 2, &tzh) || !parse_fixed_digits_c(tzs + 4, 2, &tzm))
        RERR("time/parse-iso: invalid tz offset");
      if (tzh > 23 || tzm > 59) RERR("time/parse-iso: tz offset out of range");
      tz = tzh * 3600 + tzm * 60;
      if (tzs[0] == '-') tz = -tz;
    } else {
      RERR("time/parse-iso: invalid timezone suffix");
    }
  }
  i64 days = days_from_civil_c(y, m, d);
  return mki(days * 86400 + hh * 3600 + mm * 60 + ss - tz);
}

static int cron_u_c(cstr s, uz n, i64 *out) {
  if (n == 0) return 0;
  FOR(i, n) if (s[i] < '0' || s[i] > '9') return 0;
  uz p = 0; while (p < n && s[p] == '0') p++;
  if (n - p > 4) return 0;
  i64 v = 0;
  for (; p < n; p++) v = v * 10 + (s[p] - '0');
  *out = v;
  return 1;
}

static int cron_field_c(cstr f, uz fl, i64 val, i64 mn, i64 mx, int is_dow, int *ok, int *star) {
  *ok = 0; *star = (fl > 0 && f[0] == '*');
  uz pos = 0;
  for (;;) {
    uz ce = pos; while (ce < fl && f[ce] != ',') ce++;
    uz il = ce - pos;
    if (il == 0) { rerr("cron/match?: invalid field"); return 0; }
    cstr it = f + pos;
    const char *sl = (const char *)memchr(it, '/', il);
    cstr base = it; uz bl = il; i64 st = 1; int hs = 0;
    if (sl) {
      bl = (uz)(sl - it);
      cstr ss = sl + 1; uz ssl = il - bl - 1;
      if (memchr(ss, '/', ssl) || !cron_u_c(ss, ssl, &st) || st < 1) {
        rerr("cron/match?: invalid step"); return 0;
      }
      hs = 1;
    }
    i64 lo = 0, hi = 0;
    if (bl == 1 && base[0] == '*') {
      lo = mn; hi = is_dow ? 6 : mx;
    } else {
      const char *dh = (const char *)memchr(base, '-', bl);
      if (dh) {
        uz al = (uz)(dh - base), b2l = bl - al - 1;
        if (memchr(dh + 1, '-', b2l) || !cron_u_c(base, al, &lo) || !cron_u_c(dh + 1, b2l, &hi)) {
          rerr("cron/match?: invalid field"); return 0;
        }
        if (lo < mn || hi > mx || lo > hi) { rerr("cron/match?: value out of range"); return 0; }
      } else {
        if (!cron_u_c(base, bl, &lo)) { rerr("cron/match?: invalid field"); return 0; }
        if (lo < mn || lo > mx) { rerr("cron/match?: value out of range"); return 0; }
        hi = hs ? mx : lo;
      }
    }
    for (i64 v = lo; v <= hi; v += st) {
      i64 nv = (is_dow && v == 7) ? 0 : v;
      if (nv == val) *ok = 1;
    }
    if (ce >= fl) break;
    pos = ce + 1;
  }
  return 1;
}

/* ---- SemVer 2.0.0 Parser & Comparator ---- */
typedef struct {
  i64 maj, min, pat;
  char *pre;
  char *bld;
} SemVerC;

static int is_sv_ident_char(u8 c) {
  return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-';
}

static int sv_check_num_c(cstr s, uz len, i64 *out) {
  if (len == 0) return 0;
  if (len == 1 && s[0] == '0') { *out = 0; return 1; }
  if (s[0] < '1' || s[0] > '9') return 0;
  FOR(i, len) if (s[i] < '0' || s[i] > '9') return 0;
  return parse_int_exact(s, len, out);
}

static int sv_parse_c(cstr s, uz len, SemVerC *sv) {
  sv->maj = sv->min = sv->pat = 0;
  sv->pre = NULL; sv->bld = NULL;
  uz core_len = len;
  const char *plus = (const char *)memchr(s, '+', len);
  if (plus) {
    uz blen = len - (uz)(plus - s) - 1;
    if (blen == 0) { rerr("semver: empty build metadata"); return 0; }
    cstr bp = plus + 1;
    uz pos = 0;
    for (;;) {
      uz st = pos;
      while (pos < blen && bp[pos] != '.') {
        if (!is_sv_ident_char((u8)bp[pos])) { rerr("semver: invalid build metadata"); return 0; }
        pos++;
      }
      if (pos == st) { rerr("semver: invalid build metadata"); return 0; }
      if (pos >= blen) break;
      pos++;
    }
    sv->bld = xstrdup_n(bp, blen);
    core_len = (uz)(plus - s);
  }
  const char *dash = (const char *)memchr(s, '-', core_len);
  if (dash) {
    uz plen = core_len - (uz)(dash - s) - 1;
    if (plen == 0) { free(sv->bld); sv->bld = NULL; rerr("semver: empty pre-release"); return 0; }
    cstr pp = dash + 1;
    uz pos = 0;
    for (;;) {
      uz st = pos;
      int all_num = 1;
      while (pos < plen && pp[pos] != '.') {
        if (!is_sv_ident_char((u8)pp[pos])) { free(sv->bld); sv->bld = NULL; rerr("semver: invalid pre-release"); return 0; }
        if (pp[pos] < '0' || pp[pos] > '9') all_num = 0;
        pos++;
      }
      uz ilen = pos - st;
      if (ilen == 0) { free(sv->bld); sv->bld = NULL; rerr("semver: invalid pre-release"); return 0; }
      if (all_num && ilen > 1 && pp[st] == '0') { free(sv->bld); sv->bld = NULL; rerr("semver: numeric pre-release has leading zero"); return 0; }
      if (pos >= plen) break;
      pos++;
    }
    sv->pre = xstrdup_n(pp, plen);
    core_len = (uz)(dash - s);
  }
  const char *d1 = (const char *)memchr(s, '.', core_len);
  const char *d2 = d1 ? (const char *)memchr(d1 + 1, '.', core_len - (uz)(d1 + 1 - s)) : NULL;
  const char *d3 = d2 ? (const char *)memchr(d2 + 1, '.', core_len - (uz)(d2 + 1 - s)) : NULL;
  if (!d1 || !d2 || d3) { free(sv->pre); free(sv->bld); sv->pre = sv->bld = NULL; rerr("semver: expected MAJOR.MINOR.PATCH"); return 0; }
  if (!sv_check_num_c(s, (uz)(d1 - s), &sv->maj)) { free(sv->pre); free(sv->bld); sv->pre = sv->bld = NULL; rerr("semver: invalid major version"); return 0; }
  if (!sv_check_num_c(d1 + 1, (uz)(d2 - (d1 + 1)), &sv->min)) { free(sv->pre); free(sv->bld); sv->pre = sv->bld = NULL; rerr("semver: invalid minor version"); return 0; }
  if (!sv_check_num_c(d2 + 1, core_len - (uz)(d2 + 1 - s), &sv->pat)) { free(sv->pre); free(sv->bld); sv->pre = sv->bld = NULL; rerr("semver: invalid patch version"); return 0; }
  return 1;
}

static int sv_cmp_pre_c(cstr a, cstr b) {
  uz pa = 0, pb = 0, la = strlen(a), lb = strlen(b);
  for (;;) {
    if (pa >= la && pb >= lb) return 0;
    if (pa >= la) return -1;
    if (pb >= lb) return 1;
    uz sa = pa; while (pa < la && a[pa] != '.') pa++;
    uz ia_len = pa - sa; if (pa < la) pa++;
    uz sb = pb; while (pb < lb && b[pb] != '.') pb++;
    uz ib_len = pb - sb; if (pb < lb) pb++;
    if (ia_len == ib_len && memcmp(a + sa, b + sb, ia_len) == 0) continue;
    int na = 1, nb = 1;
    FOR(i, ia_len) if (a[sa + i] < '0' || a[sa + i] > '9') { na = 0; break; }
    FOR(i, ib_len) if (b[sb + i] < '0' || b[sb + i] > '9') { nb = 0; break; }
    if (na && nb) {
      if (ia_len != ib_len) return ia_len < ib_len ? -1 : 1;
      int c = memcmp(a + sa, b + sb, ia_len);
      return c < 0 ? -1 : 1;
    }
    if (na) return -1;
    if (nb) return 1;
    uz ml = ia_len < ib_len ? ia_len : ib_len;
    int c = memcmp(a + sa, b + sb, ml);
    if (c != 0) return c < 0 ? -1 : 1;
    return ia_len < ib_len ? -1 : 1;
  }
}

static int sv_cmp_raw_c(const SemVerC *a, const SemVerC *b) {
  if (a->maj != b->maj) return a->maj < b->maj ? -1 : 1;
  if (a->min != b->min) return a->min < b->min ? -1 : 1;
  if (a->pat != b->pat) return a->pat < b->pat ? -1 : 1;
  if (!a->pre && !b->pre) return 0;
  if (!a->pre) return 1;
  if (!b->pre) return -1;
  return sv_cmp_pre_c(a->pre, b->pre);
}

/* ---- SplitMix64 Deterministic PRNG & RFC 4122 UUID v4 ---- */
static int g_rand_seeded = 0;
static u64 g_rand_state = 0;

static u64 rand_next_c(void) {
  if (!g_rand_seeded) {
    g_rand_seeded = 1;
    g_rand_state = (u64)time(NULL) * UINT64_C(6364136223846793005)
           + (u64)getpid() * UINT64_C(1442695040888963407);
  }
  g_rand_state += UINT64_C(0x9e3779b97f4a7c15);
  u64 z = g_rand_state;
  z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
  z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
  return z ^ (z >> 31);
}

/* Fills `buf` with random bytes that are safe for keys. The result is 0 if the host has none. */
static int csprng_fill_c(u8 *buf, uz n, Env *env) {
#if defined(__wasm__) || defined(__shivm__)
  (void)env;
  /* `getentropy` gets the bytes from the host, 256 bytes at most in each call */
  for (uz off = 0; off < n; off += 256)
    if (getentropy(buf + off, n - off < 256 ? n - off : 256) != 0) return 0;
  return 1;
#else
  if (n == 0) return 1;
  FILE *f = fopen_eintr_c("/dev/urandom", "rb", env);
  if (!f) return 0;
  uz got = 0;
  while (got < n) {
    if (env && g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) { fclose(f); return 0; }
    }
    errno = 0;
    uz r = fread(buf + got, 1, n - got, f);
    int r_errno = errno;
    got += r;
    if (got < n) {
      if (ferror(f) && r_errno == EINTR) { clearerr(f); continue; }
      fclose(f);
      return 0;
    }
  }
  fclose(f);
  return 1;
#endif
}

static Val *uuid_v4_c(Env *env) {
  u8 b[16];
  if (!csprng_fill_c(b, sizeof(b), env)) {
    CHK_ERR();
    u64 r1 = rand_next_c(), r2 = rand_next_c();
    for (int i = 0; i < 8; i++) {
      b[i]     = (u8)((r1 >> (i * 8)) & 0xffu);
      b[i + 8] = (u8)((r2 >> (i * 8)) & 0xffu);
    }
  }
  b[6] = (u8)((b[6] & 0x0fu) | 0x40u);
  b[8] = (u8)((b[8] & 0x3fu) | 0x80u);
  char out[37];
  snprintf(out, sizeof(out),
       "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
       b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
       b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
  return mk_str_n(out, 36);
}

/* ---- Text & Table Helpers ---- */
static Val *str_indent_c(cstr s, uz len, cstr pfx, uz plen) {
  if (len == 0) return mks("");
  SB(sb);
  uz pos = 0;
  while (pos < len) {
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    sb_n(&sb, pfx, plen);
    sb_n(&sb, s + st, pos - st);
    if (pos < len && s[pos] == '\n') { sb_c(&sb, '\n'); pos++; }
  }
  return sb_to_val(&sb);
}

static Val *str_dedent_c(cstr s, uz len) {
  if (len == 0) return mks("");
  i64 min_ws = -1;
  uz pos = 0;
  while (pos < len) {
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    uz ed = pos;
    if (pos < len) pos++;
    uz ed2 = (ed > st && s[ed - 1] == '\r') ? ed - 1 : ed;
    uz w = st;
    while (w < ed2 && (s[w] == ' ' || s[w] == '\t')) w++;
    if (w < ed2) {
      i64 ll = (i64)(w - st);
      if (min_ws < 0 || ll < min_ws) min_ws = ll;
    }
  }
  if (min_ws <= 0) return mk_str_n(s, len);
  SB(sb);
  pos = 0;
  while (pos < len) {
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    uz ed = pos;
    int has_nl = 0;
    if (pos < len && s[pos] == '\n') { has_nl = 1; pos++; }
    uz w = st;
    while (w < ed && (s[w] == ' ' || s[w] == '\t')) w++;
    uz drop = (uz)min_ws;
    if (w - st < drop) drop = w - st;
    sb_n(&sb, s + st + drop, ed - (st + drop));
    if (has_nl) sb_c(&sb, '\n');
  }
  return sb_to_val(&sb);
}

static Val *str_wrap_c(cstr s, uz len, i64 width) {
  if (width <= 0) RERR("str/wrap: width must be > 0");
  if (len == 0) return mks("");
  SB(out);
  uz pos = 0;
  int first_p = 1;
  for (;;) {
    uz st = pos;
    while (pos < len && s[pos] != '\n') pos++;
    uz ed = pos;
    int more = 0;
    if (pos < len && s[pos] == '\n') { more = 1; pos++; }
    if (ed > st && s[ed - 1] == '\r') ed--;
    StrBuf pout, cur; sb_init(&pout); sb_init(&cur);
    uz p = st;
    while (p < ed) {
      while (p < ed && (s[p] == ' ' || s[p] == '\t')) p++;
      if (p >= ed) break;
      uz ws = p;
      while (p < ed && s[p] != ' ' && s[p] != '\t') p++;
      uz wlen = p - ws;
      if (cur.len == 0) {
        sb_n(&cur, s + ws, wlen);
      } else if ((i64)(cur.len + 1 + wlen) <= width) {
        sb_c(&cur, ' ');
        sb_n(&cur, s + ws, wlen);
      } else {
        if (pout.len > 0) sb_c(&pout, '\n');
        sb_n(&pout, cur.data, cur.len);
        cur.len = 0; cur.data[0] = '\0';
        sb_n(&cur, s + ws, wlen);
      }
    }
    if (cur.len > 0) {
      if (pout.len > 0) sb_c(&pout, '\n');
      sb_n(&pout, cur.data, cur.len);
    }
    if (!first_p) sb_c(&out, '\n');
    first_p = 0;
    sb_n(&out, pout.data, pout.len);
    free(pout.data); free(cur.data);
    if (!more) break;
  }
  return sb_to_val(&out);
}

/* ---- Recursive FS Walk (deterministic sorted DFS, symlink-safe) ---- */
static void fs_walk_rec_c(cstr base, cstr rel, i64 depth,
              i64 max_depth, int files_only, cstr glob_pat, Val *out) {
  if (depth >= 256 || (max_depth >= 0 && depth >= max_depth)) return;
  uz bl = strlen(base);
  while (bl > 1 && base[bl - 1] == '/') bl--;
  SB(cur);
  if (rel && *rel) {
    if (bl == 1 && base[0] == '/') { sb_c(&cur, '/'); sb_s(&cur, rel); }
    else if (bl == 1 && base[0] == '.') { sb_s(&cur, rel); }
    else {
      sb_n(&cur, base, bl);
      sb_c(&cur, '/');
      sb_s(&cur, rel);
    }
  } else {
    sb_n(&cur, base, bl);
  }
  DIR *d = opendir(cur.data);
  free(cur.data);
  if (!d) return;
  Val *ent = mkl();
  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    if (STREQ(de->d_name, ".") || STREQ(de->d_name, "..")) continue;
    lpush(ent, mks(de->d_name));
  }
  closedir(d);
  if (LL(ent) > 1) qsort(ent->u.list.items, LL(ent), sizeof(Val *), cmp_val_str_ptr);
  int pat_has_slash = (glob_pat && *glob_pat && strchr(glob_pat, '/') != NULL);
  FOR(i, LL(ent)) {
    cstr nm = LI(ent, i)->u.str.s;
    SB(nrel);
    if (rel && *rel) { sb_s(&nrel, rel); sb_c(&nrel, '/'); }
    sb_s(&nrel, nm);
    SB(full);
    if (bl == 1 && base[0] == '/') { sb_c(&full, '/'); sb_s(&full, nrel.data); }
    else if (bl == 1 && base[0] == '.') { sb_s(&full, nrel.data); }
    else {
      sb_n(&full, base, bl);
      sb_c(&full, '/');
      sb_s(&full, nrel.data);
    }
    struct stat lst, st;
    int is_link = (lstat(full.data, &lst) == 0 && S_ISLNK(lst.st_mode));
    int is_dir  = (stat(full.data, &st) == 0 && S_ISDIR(st.st_mode));
    int emit = 1;
    if (files_only && is_dir && !is_link) emit = 0;
    if (emit && glob_pat && *glob_pat) {
      cstr mstr = pat_has_slash ? nrel.data : nm;
      if (!glob_match_c(glob_pat, strlen(glob_pat), mstr, strlen(mstr))) emit = 0;
    }
    if (emit) lpush(out, mk_str_n(full.data, full.len));
    if (is_dir && !is_link) fs_walk_rec_c(base, nrel.data, depth + 1, max_depth, files_only, glob_pat, out);
    free(nrel.data);
    free(full.data);
  }
}

/* ---- Standalone Bundler (C runtime) ---- */
#ifdef SHIMU_HAS_EMBEDDED_SRC
static void emit_c_define_str(FILE *o, cstr name, cstr val) {
  if (!val) return;
  fprintf(o, "#define %s \"", name);
  for (const u8 *p = (const u8 *)val; *p; p++) {
    if (*p == '\\' || *p == '"' || *p == '?') fprintf(o, "\\%c", (int)*p);
    else if (*p < 0x20 || *p >= 0x7f) fprintf(o, "\\%03o", (unsigned)*p);
    else fputc((int)*p, o);
  }
  fprintf(o, "\"\n");
}
#endif

typedef struct { cstr name; u8 *data; uz len; } BundleAssetItem;

static int cmp_bundle_asset_c(const void *a, const void *b) {
  return strcmp(((const BundleAssetItem *)a)->name, ((const BundleAssetItem *)b)->name);
}

static void free_bundle_assets_c(BundleAssetItem *aitems, uz acnt, char *canon_fsr) {
  FOR(k, acnt) free(aitems[k].data);
  free(aitems);
  free(canon_fsr);
}

#ifdef SHIMU_HAS_EMBEDDED_SRC
static void emit_c_str_lit(FILE *o, cstr s) {
  fputc('"', o);
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '\\' || *p == '"' || *p == '?') fprintf(o, "\\%c", (int)*p);
    else if (*p < 0x20 || *p >= 0x7f) fprintf(o, "\\%03o", (unsigned)*p);
    else fputc((int)*p, o);
  }
  fputc('"', o);
}
#endif

static Val *do_self_bundle_c(cstr src_path, cstr out_path, cstr target,
               int has_allow, cstr allow, cstr deny, int md_mode, cstr fs_root, Val *assets_map) {
  if (!require_cap("fs-read") || !require_cap("fs-write")) return V_NIL;
  if (!require_fs_root_c(src_path, 1) || !require_fs_root_c(out_path, 1)) return V_NIL;
  char *canon_fsr = NULL;
  if (fs_root && *fs_root) {
    if (!require_fs_root_c(fs_root, 1)) return V_NIL;
    struct stat fst;
    if (stat(fs_root, &fst) != 0 || !S_ISDIR(fst.st_mode))
      RERR("self/bundle: invalid fs_root '%s'", fs_root);
    canon_fsr = realpath(fs_root, NULL);
    if (!canon_fsr) RERR("self/bundle: invalid fs_root '%s'", fs_root);
  }
  struct stat sst;
  if (!src_path || !*src_path || stat(src_path, &sst) != 0 || S_ISDIR(sst.st_mode)) {
    free(canon_fsr);
    RERR("self/bundle: cannot read script '%s'", src_path ? src_path : "");
  }
  if (!out_path || !*out_path) { free(canon_fsr); RERR("self/bundle: empty output path"); }
  if (allow && *allow && !validate_cap_csv(allow, NULL)) {
    free(canon_fsr);
    RERR("self/bundle: unknown capability in allow");
  }
  if (deny && *deny && !validate_cap_csv(deny, NULL)) {
    free(canon_fsr);
    RERR("self/bundle: unknown capability in deny");
  }
  if (deny && csv_contains(deny, "core")) {
    free(canon_fsr);
    RERR("self/bundle: cannot deny required capability 'core'");
  }
  cstr tgt = (target && *target) ? target : "c";
  if (STREQ(tgt, "sh")) {
    free(canon_fsr);
    RERR("self/bundle: target \"sh\" requires sh runtime (run with --pure-sh)");
  }
  if (strcmp(tgt, "c") != 0) {
    free(canon_fsr);
    RERR("self/bundle: target must be \"c\" or \"sh\"");
  }
  if (!require_cap("c-compiler")) { free(canon_fsr); return V_NIL; }
  /* Validate and load optional assets map */
  BundleAssetItem *aitems = NULL; uz acnt = 0;
  if (assets_map && assets_map->u.map.len > 0) {
    aitems = (BundleAssetItem *)xcalloc(assets_map->u.map.len, sizeof(BundleAssetItem));
    FOR(ai, assets_map->u.map.len) {
      cstr ak = assets_map->u.map.keys[ai];
      Val *av = assets_map->u.map.vals[ai];
      if (!ak || !*ak) {
        free_bundle_assets_c(aitems, acnt, canon_fsr);
        RERR("self/bundle: empty asset name");
      }
      u8 *abuf = NULL; uz alen = 0;
      if (av->type == T_STR) {
        cstr ap = SS(av);
        if (!*ap) {
          free_bundle_assets_c(aitems, acnt, canon_fsr);
          RERR("self/bundle: cannot read asset ''");
        }
        if (!require_fs_root_c(ap, 1)) {
          free_bundle_assets_c(aitems, acnt, canon_fsr);
          return V_NIL;
        }
        struct stat ast;
        FILE *af = (stat(ap, &ast) == 0 && !S_ISDIR(ast.st_mode)) ? fopen(ap, "rb") : NULL;
        if (!af) {
          free_bundle_assets_c(aitems, acnt, canon_fsr);
          RERR("self/bundle: cannot read asset '%s'", ap);
        }
        uz acap = 256; abuf = (u8 *)malloc(acap); if (!abuf) abort();
        for (;;) {
          if (alen + 4096 > acap) { acap = (alen + 4096) * 2; abuf = (u8 *)xrealloc(abuf, acap); }
          uz nr = fread(abuf + alen, 1, 4096, af);
          alen += nr;
          if (nr < 4096) break;
        }
        fclose(af);
      } else if (av->type == T_LIST) {
        abuf = val_list_to_bytes_c("self/bundle asset", av, &alen);
        if (!abuf) {
          free_bundle_assets_c(aitems, acnt, canon_fsr);
          return V_NIL;
        }
      } else {
        free_bundle_assets_c(aitems, acnt, canon_fsr);
        RERR("self/bundle: asset value must be file path str or byte list");
      }
      aitems[acnt].name = ak; aitems[acnt].data = abuf; aitems[acnt].len = alen; acnt++;
    }
    if (acnt > 1) qsort(aitems, acnt, sizeof(BundleAssetItem), cmp_bundle_asset_c);
  }
#ifndef SHIMU_HAS_EMBEDDED_SRC
  (void)has_allow; (void)md_mode;
  free_bundle_assets_c(aitems, acnt, canon_fsr);
  RERR("self/bundle: embedded C source not present in this build");
#else
  FILE *sf = fopen(src_path, "rb");
  if (!sf) { free_bundle_assets_c(aitems, acnt, canon_fsr); RERR("self/bundle: cannot read script '%s'", src_path); }
  char final_out[PATH_MAX + 32];
  if (STREQ(CAP_OS, "windows")) {
    uz ol = strlen(out_path);
    int has_exe = (ol >= 4 && (STREQ(out_path + ol - 4, ".exe") || STREQ(out_path + ol - 4, ".EXE")));
    snprintf(final_out, sizeof(final_out), has_exe ? "%s" : "%s.exe", out_path);
  } else {
    snprintf(final_out, sizeof(final_out), "%s", out_path);
  }
  cstr sl = strrchr(final_out, '/');
  if (sl && sl > final_out) {
    char *odir = xstrdup_n(final_out, (uz)(sl - final_out));
    mkdir_p(odir);
    free(odir);
  }
  char dir[PATH_MAX + 64], cfile[PATH_MAX + 96], hfile[PATH_MAX + 96], incf[PATH_MAX + 96];
  if (mk_priv_tmpdir_c("shimu_cbundle_", dir, sizeof(dir)) != 0) {
    fclose(sf); free_bundle_assets_c(aitems, acnt, canon_fsr);
    RERR("self/bundle: cannot create temp dir");
  }
  snprintf(cfile, sizeof(cfile), "%s/shimu.c", dir);
  snprintf(hfile, sizeof(hfile), "%s/shimu_bundled_script.h", dir);
  snprintf(incf, sizeof(incf), "-I%s", dir);
  FILE *cf = fopen(cfile, "wb");
  FILE *hf = fopen(hfile, "wb");
  if (!cf || !hf) {
    if (cf) fclose(cf);
    if (hf) fclose(hf);
    fclose(sf); free_bundle_assets_c(aitems, acnt, canon_fsr); rm_rf(dir);
    RERR("self/bundle: cannot write temp files");
  }
  fwrite(SHIMU_SELF_C, 1, sizeof(SHIMU_SELF_C) - 1, cf);
  fclose(cf);
  fprintf(hf, "static const unsigned char SHIMU_BUNDLED_SRC[] = {\n");
  int ch, cnt = 0;
  while ((ch = fgetc(sf)) != EOF) {
    fprintf(hf, "%d,", ch);
    if (++cnt % 24 == 0) fputc('\n', hf);
  }
  fprintf(hf, "0\n};\n");
  fclose(sf);
  if (has_allow) emit_c_define_str(hf, "SHIMU_BUNDLED_ALLOW", allow ? allow : "");
  if (deny && *deny) emit_c_define_str(hf, "SHIMU_BUNDLED_DENY", deny);
  if (md_mode) fprintf(hf, "#define SHIMU_BUNDLED_MD 1\n");
  if (canon_fsr) { emit_c_define_str(hf, "SHIMU_BUNDLED_FS_ROOT", canon_fsr); free(canon_fsr); }
  if (acnt > 0) {
    FOR(ai, acnt) {
      fprintf(hf, "static const unsigned char SHIMU_ASSET_D_%zu[] = {\n", ai);
      FOR(bi, aitems[ai].len) {
        fprintf(hf, "%u,", (unsigned)aitems[ai].data[bi]);
        if ((bi + 1) % 24 == 0) fputc('\n', hf);
      }
      fprintf(hf, "0\n};\n");
    }
    fprintf(hf, "#define SHIMU_HAS_BUNDLED_ASSETS 1\n");
    fprintf(hf, "typedef struct { const char *name; const unsigned char *data; size_t len; } ShimuBundledAsset;\n");
    fprintf(hf, "static const ShimuBundledAsset SHIMU_BUNDLED_ASSETS[] = {\n");
    FOR(ai, acnt) {
      fprintf(hf, "  { "); emit_c_str_lit(hf, aitems[ai].name);
      fprintf(hf, ", SHIMU_ASSET_D_%zu, %zu },\n", ai, aitems[ai].len);
    }
    fprintf(hf, "  { NULL, NULL, 0 }\n};\n");
    fprintf(hf, "static const size_t SHIMU_BUNDLED_ASSET_COUNT = %zu;\n", acnt);
  }
  free_bundle_assets_c(aitems, acnt, NULL);
  fclose(hf);

  char *argv[16];
  int ai_cc = 0;
  argv[ai_cc++] = (char *)CAP_CC;
  if (CAP_CC_IS_ZIG) argv[ai_cc++] = "cc";
  argv[ai_cc++] = "-O2";
  argv[ai_cc++] = "-std=c99";
  argv[ai_cc++] = "-D_XOPEN_SOURCE=700";
  argv[ai_cc++] = "-D_POSIX_C_SOURCE=200809L";
  argv[ai_cc++] = "-D_DEFAULT_SOURCE";
  argv[ai_cc++] = "-DSHIMU_HAS_BUNDLED_SCRIPT";
  argv[ai_cc++] = incf;
  argv[ai_cc++] = cfile;
  argv[ai_cc++] = "-o";
  argv[ai_cc++] = final_out;
  argv[ai_cc++] = "-lm";
  argv[ai_cc++] = NULL;
  const char *cc_env[3];
  cc_env[0] = "TMPDIR"; cc_env[1] = dir; cc_env[2] = NULL;
  int rc = 0;
  char *cout = run_argv_env(argv, cc_env, NULL, 0, &rc, NULL);
  rm_rf(dir);
  if (rc != 0) {
    Val *e = rerr("self/bundle: C compile failed: %s", cout);
    free(cout);
    return e;
  }
  free(cout);
  Val *res = mkm();
  mput(res, "ok", V_TRUE);
  mputs(res, "path", final_out);
  mputs(res, "target", "c");
  mputs(res, "compiler", CAP_CC);
  return res;
#endif
}

static char *tb_esc_c(cstr raw) {
  SB(es);
  uz bs = 0;
  for (cstr p = raw; *p; p++) {
    if (*p == '\\') { bs++; sb_c(&es, '\\'); }
    else if (*p == '|') {
      /* Double any preceding backslashes so Markdown renders literal backslashes + escaped pipe */
      FOR(k, bs) sb_c(&es, '\\');
      bs = 0;
      sb_s(&es, "\\|");
    } else if (*p == '\n') { bs = 0; sb_s(&es, "<br>"); }
    else if (*p != '\r') { bs = 0; sb_c(&es, *p); }
  }
  return sb_take(&es);
}

/* ---- Builtin Dispatcher (Batch 3) ---- */
static Val *call_builtin_power(cstr name, Val **args, uz argc, Env *env) {
  /* ISO-8601 Time */
  FN("time/format-iso") {
    REQ1(T_INT);
    return time_format_iso_c(A0I);
  }
  FN("time/parse-iso") {
    REQ1(T_STR);
    return time_parse_iso_c(A0S, A0SL);
  }
  FN("time/now-iso") {
    CHK_AC(0, 0);
    return time_format_iso_c((i64)time(NULL));
  }
  FN("time/parts") {
    REQ1(T_INT);
    i64 y, m, d, hh, mm, ss, days;
    if (!time_split_utc_c(A0I, "time/parts", &y, &m, &d, &hh, &mm, &ss, &days)) return V_NIL;
    i64 wday = ((days + 4) % 7 + 7) % 7;
    i64 yday = days - days_from_civil_c(y, 1, 1) + 1;
    Val *mp = mkm();
    mputi(mp, "year", y); mputi(mp, "month", m); mputi(mp, "day", d);
    mputi(mp, "hour", hh); mputi(mp, "min", mm); mputi(mp, "sec", ss);
    mputi(mp, "wday", wday); mputi(mp, "yday", yday);
    return mp;
  }
  FN("time/make-utc") {
    if (argc != 3 && argc != 6) RERR("time/make-utc: expected 3 or 6 args, got %lu", (unsigned long)argc);
    FOR(i, argc) if (!expect_t(name, args[i], T_INT)) return V_NIL;
    i64 y = args[0]->u.i, mo = args[1]->u.i, d = args[2]->u.i;
    i64 hh = argc == 6 ? args[3]->u.i : 0, mi = argc == 6 ? args[4]->u.i : 0, ss = argc == 6 ? args[5]->u.i : 0;
    if (y < 1 || y > 9999 || mo < 1 || mo > 12) RERR("time/make-utc: date out of range (0001..9999)");
    if (d < 1 || d > days_in_month_c(y, (int)mo)) RERR("time/make-utc: day out of range for month");
    if (hh < 0 || hh > 23 || mi < 0 || mi > 59 || ss < 0 || ss > 59) RERR("time/make-utc: time component out of range");
    return mki(days_from_civil_c(y, mo, d) * 86400 + hh * 3600 + mi * 60 + ss);
  }
  FN("cron/match?") {
    REQ2(T_STR, T_INT);
    i64 y, mo, d, hh, mi, ss, days;
    if (!time_split_utc_c(A1I, "cron/match?", &y, &mo, &d, &hh, &mi, &ss, &days)) return V_NIL;
    i64 wd = ((days + 4) % 7 + 7) % 7;
    cstr s = A0S; uz len = A0SL, pos = 0;
    cstr fs[5]; uz fls[5]; int nf = 0;
    while (pos < len) {
      while (pos < len && (s[pos] == ' ' || s[pos] == '\t')) pos++;
      if (pos >= len) break;
      uz st = pos;
      while (pos < len && s[pos] != ' ' && s[pos] != '\t') pos++;
      if (nf < 5) { fs[nf] = s + st; fls[nf] = pos - st; }
      nf++;
      if (nf > 5) break;
    }
    if (nf != 5) RERR("cron/match?: expected 5 fields");
    int m0, m1, m2, m3, m4, s0, s1, s2, s3, s4;
    if (!cron_field_c(fs[0], fls[0], mi, 0, 59, 0, &m0, &s0) ||
      !cron_field_c(fs[1], fls[1], hh, 0, 23, 0, &m1, &s1) ||
      !cron_field_c(fs[2], fls[2], d,  1, 31, 0, &m2, &s2) ||
      !cron_field_c(fs[3], fls[3], mo, 1, 12, 0, &m3, &s3) ||
      !cron_field_c(fs[4], fls[4], wd, 0, 7,  1, &m4, &s4)) return V_NIL;
    int ok = m0 && m1 && m3 && ((!s2 && !s4) ? (m2 || m4) : (m2 && m4));
    return mk_bool(ok);
  }

  /* SemVer 2.0.0 */
  FN("semver/parse") {
    REQ1(T_STR);
    SemVerC sv;
    if (!sv_parse_c(A0S, A0SL, &sv)) return V_NIL;
    Val *m = mkm();
    mputi(m, "major", sv.maj);
    mputi(m, "minor", sv.min);
    mputi(m, "patch", sv.pat);
    mput(m, "pre", sv.pre ? mks(sv.pre) : V_NIL);
    mput(m, "build", sv.bld ? mks(sv.bld) : V_NIL);
    free(sv.pre); free(sv.bld);
    return m;
  }
  FN("semver/valid?") {
    REQ1(T_STR);
    SemVerC sv;
    if (sv_parse_c(A0S, A0SL, &sv)) { free(sv.pre); free(sv.bld); return V_TRUE; }
    g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
    return V_FALSE;
  }
  FN("semver/compare") {
    REQ2(T_STR, T_STR);
    SemVerC a, b;
    if (!sv_parse_c(A0S, A0SL, &a)) return V_NIL;
    if (!sv_parse_c(A1S, A1SL, &b)) { free(a.pre); free(a.bld); return V_NIL; }
    int cmp = sv_cmp_raw_c(&a, &b);
    free(a.pre); free(a.bld); free(b.pre); free(b.bld);
    return mki(cmp);
  }
  FN("semver/satisfies?") {
    REQ2(T_STR, T_STR);
    SemVerC ver;
    if (!sv_parse_c(A0S, A0SL, &ver)) return V_NIL;
    cstr rs = A1S; uz rl = A1SL, pos = 0;
    int any_ok = 0;
    for (;;) {
      uz cs = pos, ce = pos;
      int more = 0;
      while (ce < rl) {
        if (ce + 1 < rl && rs[ce] == '|' && rs[ce + 1] == '|') { more = 1; break; }
        ce++;
      }
      pos = more ? ce + 2 : rl;
      while (cs < ce && (rs[cs] == ' ' || rs[cs] == '\t')) cs++;
      while (ce > cs && (rs[ce - 1] == ' ' || rs[ce - 1] == '\t')) ce--;
      if (cs == ce) { free(ver.pre); free(ver.bld); RERR("semver/satisfies?: empty range clause"); }
      int all_ok = 1;
      uz tp = cs;
      while (tp < ce) {
        uz ts = tp;
        while (tp < ce && rs[tp] != ' ' && rs[tp] != '\t') tp++;
        uz tl = tp - ts;
        while (tp < ce && (rs[tp] == ' ' || rs[tp] == '\t')) tp++;
        int ok = 0;
        if (tl == 1 && rs[ts] == '*') {
          ok = 1;
        } else {
          int op = 0; /* 0:=, 1:!=, 2:<, 3:<=, 4:>, 5:>=, 6:^, 7:~ */
          uz vs = ts;
          if (tl >= 2 && rs[ts] == '>' && rs[ts + 1] == '=') { op = 5; vs += 2; }
          else if (tl >= 2 && rs[ts] == '<' && rs[ts + 1] == '=') { op = 3; vs += 2; }
          else if (tl >= 2 && rs[ts] == '!' && rs[ts + 1] == '=') { op = 1; vs += 2; }
          else if (rs[ts] == '>') { op = 4; vs += 1; }
          else if (rs[ts] == '<') { op = 2; vs += 1; }
          else if (rs[ts] == '=') { op = 0; vs += 1; }
          else if (rs[ts] == '^') { op = 6; vs += 1; }
          else if (rs[ts] == '~') { op = 7; vs += 1; }
          SemVerC tgt;
          if (!sv_parse_c(rs + vs, ts + tl - vs, &tgt)) { free(ver.pre); free(ver.bld); return V_NIL; }
          int cmp = sv_cmp_raw_c(&ver, &tgt);
          if (op == 0) ok = (cmp == 0);
          else if (op == 1) ok = (cmp != 0);
          else if (op == 2) ok = (cmp < 0);
          else if (op == 3) ok = (cmp <= 0);
          else if (op == 4) ok = (cmp > 0);
          else if (op == 5) ok = (cmp >= 0);
          else if (op == 6) {
            if (cmp >= 0) {
              if (tgt.maj > 0) ok = (ver.maj == tgt.maj);
              else if (tgt.min > 0) ok = (ver.maj == 0 && ver.min == tgt.min);
              else ok = (ver.maj == 0 && ver.min == 0 && ver.pat == tgt.pat);
            }
          } else {
            ok = (cmp >= 0 && ver.maj == tgt.maj && ver.min == tgt.min);
          }
          free(tgt.pre); free(tgt.bld);
        }
        if (!ok) all_ok = 0;
      }
      if (all_ok) any_ok = 1;
      if (!more) break;
    }
    free(ver.pre); free(ver.bld);
    return mk_bool(any_ok);
  }

  /* PRNG & UUID */
  FN("rand/seed") {
    REQ1(T_INT);
    g_rand_state = (u64)A0I;
    g_rand_seeded = 1;
    return V_NIL;
  }
  FN("rand/int") {
    CHK_AC(1, 2);
    i64 lo = 0, hi = 0;
    if (argc == 1) {
      EXP_T(0, T_INT);
      hi = A0I;
    } else {
      if (!expect_t(name, args[0], T_INT) || !expect_t(name, args[1], T_INT)) return V_NIL;
      lo = A0I; hi = A1I;
    }
    if (hi <= lo) RERR("rand/int: hi must be > lo");
    u64 uspan = (u64)hi - (u64)lo;
    if (uspan > (u64)LLONG_MAX) RERR("rand/int: range overflow");
    u64 u63 = rand_next_c() & UINT64_C(0x7fffffffffffffff);
    return mki(lo + (i64)(u63 % uspan));
  }
  FN("uuid/v4") {
    CHK_AC(0, 0);
    return uuid_v4_c(env);
  }
  FN("uuid/valid?") {
    REQ1(T_STR);
    if (A0SL != 36) return V_FALSE;
    FOR(i, 36) {
      u8 c = (u8)A0S[i];
      if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != '-') return V_FALSE; }
      else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return V_FALSE;
    }
    return V_TRUE;
  }

  /* Text, Table, List & Map Power Tools */
  FN("str/indent") {
    REQ2(T_STR, T_STR);
    return str_indent_c(A0S, A0SL, A1S, A1SL);
  }
  FN("str/dedent") {
    REQ1(T_STR);
    return str_dedent_c(A0S, A0SL);
  }
  FN("str/wrap") {
    REQ2(T_STR, T_INT);
    return str_wrap_c(A0S, A0SL, A1I);
  }
  FN("table/format") {
    REQ2(T_LIST, T_LIST);
    uz nc = A0L.len, nr = A1L.len;
    if (nc == 0) return mks("");
    char **hdrs = (char **)calloc(nc, sizeof(char *));
    uz *widths = (uz *)malloc(nc * sizeof(uz));
    FOR(c, nc) {
      char *raw = v2s(A0L.items[c], 0);
      if (g_err) {
        free(raw);
        FOR(i, c) free(hdrs[i]);
        free(hdrs); free(widths); return V_NIL;
      }
      hdrs[c] = tb_esc_c(raw); free(raw);
      uz wl = (uz)ansi_width_c(hdrs[c], strlen(hdrs[c]));
      widths[c] = wl < 3 ? 3 : wl;
    }
    char **cells = nr ? (char **)calloc(nr * nc, sizeof(char *)) : NULL;
    FOR(r, nr) {
      Val *row = A1L.items[r];
      if (!expect_t("table/format row", row, T_LIST)) {
        FOR(i, nc) free(hdrs[i]);
        FOR(i, r * nc) free(cells[i]);
        free(hdrs); free(widths); free(cells);
        return V_NIL;
      }
      FOR(c, nc) {
        char *raw = (c < LL(row)) ? v2s(LI(row, c), 0) : xstrdup("");
        if (g_err) {
          free(raw);
          FOR(i, nc) free(hdrs[i]);
          FOR(i, r * nc + c) free(cells[i]);
          free(hdrs); free(widths); free(cells);
          return V_NIL;
        }
        char *cs = tb_esc_c(raw); free(raw);
        cells[r * nc + c] = cs;
        uz cl = (uz)ansi_width_c(cs, strlen(cs));
        if (cl > widths[c]) widths[c] = cl;
      }
    }
    SB(out);
    sb_c(&out, '|');
    FOR(c, nc) {
      uz hw = (uz)ansi_width_c(hdrs[c], strlen(hdrs[c]));
      sb_c(&out, ' '); sb_s(&out, hdrs[c]);
      for (uz k = hw; k < widths[c]; k++) sb_c(&out, ' ');
      sb_s(&out, " |");
      free(hdrs[c]);
    }
    sb_s(&out, "\n|");
    FOR(c, nc) {
      sb_c(&out, ' ');
      FOR(k, widths[c]) sb_c(&out, '-');
      sb_s(&out, " |");
    }
    FOR(r, nr) {
      sb_s(&out, "\n|");
      FOR(c, nc) {
        char *cs = cells[r * nc + c];
        uz cw = (uz)ansi_width_c(cs, strlen(cs));
        sb_c(&out, ' '); sb_s(&out, cs);
        for (uz k = cw; k < widths[c]; k++) sb_c(&out, ' ');
        sb_s(&out, " |");
        free(cs);
      }
    }
    free(hdrs); free(widths); free(cells);
    return sb_to_val(&out);
  }
  FN("list/slice") {
    CHK_AC(2, 3); EXP_T(0, T_LIST); EXP_T(1, T_INT);
    i64 n = (i64)A0L.len;
    i64 a = A1I, b = n;
    if (argc == 3) {
      EXP_T(2, T_INT);
      b = args[2]->u.i;
    }
    if (a < 0) a += n;
    if (b < 0) b += n;
    if (a < 0) a = 0;
    if (b > n) b = n;
    Val *out = mkl();
    for (i64 i = a; i < b; i++) lpush(out, A0L.items[i]);
    return out;
  }
  FN("list/frequencies") {
    REQ1(T_LIST);
    Val *m = mkm();
    FOR(i, A0L.len) {
      char *k = v2s(A0L.items[i], 0);
      if (g_err) { free(k); return V_NIL; }
      int f = 0;
      Val *cur = mget(m, k, &f);
      mput(m, k, mki(f ? cur->u.i + 1 : 1));
      free(k);
    }
    return m;
  }
  if (IS("list/min-by") || IS("list/max-by")) {
    REQ_FL();
    if (A1L.len == 0) return V_NIL;
    int is_min = (IS("list/min-by"));
    Val *best = NULL, *best_k = NULL;
    uz vm_mb = g_val_roots_len;
    gc_vroot_push(V_NIL);
    FOR(i, A1L.len) {
      Val *el = A1L.items[i];
      Val *kv = callv(args[0], &el, 1, env);
      if (g_err || g_ctrl) {
        if (best_k) val_release(best_k);
        g_val_roots_len = vm_mb;
        return V_NIL;
      }
      if (!best) {
        best = el; best_k = kv;
        val_retain(best_k);
        g_val_roots[vm_mb] = best_k;
      } else {
        int cmp = 0;
        if (!val_cmp_ordered(name, kv, best_k, &cmp)) {
          val_release(best_k);
          g_val_roots_len = vm_mb;
          return V_NIL;
        }
        if ((is_min && cmp < 0) || (!is_min && cmp > 0)) {
          val_retain(kv);
          val_release(best_k);
          best = el; best_k = kv;
          g_val_roots[vm_mb] = best_k;
        }
      }
    }
    if (best_k) val_release(best_k);
    g_val_roots_len = vm_mb;
    return best;
  }
  FN("map/invert") {
    REQ1(T_MAP);
    Val *out = mkm();
    FOR(i, A0M.len) {
      char *nk = v2s(A0M.vals[i], 0);
      if (g_err) { free(nk); return V_NIL; }
      mput(out, nk, mks(A0M.keys[i]));
      free(nk);
    }
    return out;
  }

  /* FS Walk, Glob, Copy */
  FN("fs/walk") {
    if (!check_argc(name, argc, 1, 2) || !require_cap("fs-read") || !require_cap("fs-rich") ||
      !expect_t(name, args[0], T_STR)) return V_NIL;
    cstr dir = A0S;
    if (!require_fs_root_c(dir, 1)) return V_NIL;
    struct stat st;
    if (A0SL == 0 || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || access(dir, R_OK) != 0)
      RERR("fs/walk: cannot walk '%s'", dir);
    i64 max_depth = -1;
    int files_only = 0;
    cstr gpat = NULL;
    if (argc == 2) {
      EXP_T(1, T_MAP);
      int f = 0;
      Val *v = mget(args[1], "max_depth", &f);
      if (f) {
        if (!expect_t("fs/walk max_depth", v, T_INT)) return V_NIL;
        if (v->u.i < 0) RERR("fs/walk: max_depth must be >= 0");
        max_depth = v->u.i;
      }
      v = mget(args[1], "files_only", &f);
      if (f) files_only = is_truthy(v);
      v = mget(args[1], "glob", &f);
      if (f) {
        if (!expect_t("fs/walk glob", v, T_STR)) return V_NIL;
        gpat = SS(v);
      }
    }
    Val *out = mkl();
    fs_walk_rec_c(dir, "", 0, max_depth, files_only, gpat, out);
    return out;
  }
  FN("fs/glob") {
    if (!check_argc(name, argc, 1, 2) || !require_cap("fs-read") || !require_cap("fs-rich") ||
      !expect_t(name, args[0], T_STR)) return V_NIL;
    cstr pat = A0S;
    cstr dir = ".";
    if (argc == 2) {
      EXP_T(1, T_STR);
      dir = A1S;
    }
    if (!require_fs_root_c(dir, 1)) return V_NIL;
    struct stat st;
    if (!*dir || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || access(dir, R_OK) != 0)
      RERR("fs/glob: cannot read dir '%s'", dir);
    Val *out = mkl();
    fs_walk_rec_c(dir, "", 0, -1, 0, pat, out);
    return out;
  }
  FN("fs/copy") {
    if (!check_argc(name, argc, 2, 2) || !require_cap("fs-read") || !require_cap("fs-write") ||
      !expect_t(name, args[0], T_STR) || !expect_t(name, args[1], T_STR)) return V_NIL;
    const char *sp = A0S, *dp = A1S;
    if (!require_fs_root_c(sp, 1) || !require_fs_root_c(dp, 1)) return V_NIL;
    struct stat sst, dst;
    if (!*sp || stat(sp, &sst) != 0 || S_ISDIR(sst.st_mode))
      RERR("fs/copy: cannot read source '%s'", sp);
    if (!*dp) RERR("fs/copy: invalid destination '%s'", dp);
    /* A new file gets the permissions of the source, as with `cp`. Behind a link to a missing file, it gets the usual permissions. */
    mode_t new_mode = sst.st_mode & 0777;
    int dp_existed = 1;
    if (stat(dp, &dst) != 0) {
      dp_existed = 0;
      if (lstat(dp, &dst) == 0) new_mode = 0666;
    } else {
      if (S_ISDIR(dst.st_mode))
        RERR("fs/copy: invalid destination '%s'", dp);
      if (sst.st_dev == dst.st_dev && sst.st_ino == dst.st_ino)
        RERR("fs/copy: source and destination are the same file");
    }
    FILE *in = fopen_eintr_c(sp, "rb", env);
    if (!in) { if (g_err) return V_NIL; RERR("fs/copy: cannot read source '%s'", sp); }
    int out_fd;
    while ((out_fd = open(dp, O_WRONLY | O_CREAT | O_TRUNC, new_mode)) < 0 && errno == EINTR) {
      if (g_sig_any) dispatch_pending_signals_c(env);
      if (g_err) { fclose(in); return V_NIL; }
    }
    FILE *out = out_fd < 0 ? NULL : fdopen(out_fd, "wb");
    if (!out) { if (out_fd >= 0) close(out_fd); fclose(in); if (g_err) return V_NIL; RERR("fs/copy: failed '%s' -> '%s'", sp, dp); }
    u8 buf[8192];
    int ok = 1;
    for (;;) {
      if (g_sig_any) {
        dispatch_pending_signals_c(env);
        if (g_err) { fclose(out); fclose(in); return V_NIL; }
      }
      errno = 0;
      uz r = fread(buf, 1, sizeof(buf), in);
      int r_errno = errno;
      if (r > 0) {
        uz wpos = 0;
        while (wpos < r) {
          errno = 0;
          uz w = fwrite(buf + wpos, 1, r - wpos, out);
          int w_errno = errno;
          wpos += w;
          if (wpos < r) {
            if (ferror(out) && w_errno == EINTR) { clearerr(out); continue; }
            ok = 0; break;
          }
        }
        if (!ok) break;
      }
      if (r < sizeof(buf)) {
        if (ferror(in) && r_errno == EINTR) { clearerr(in); continue; }
        if (ferror(in)) ok = 0;
        break;
      }
    }
    if (fclose(out) != 0) ok = 0;
    fclose(in);
    if (!ok) RERR("fs/copy: failed '%s' -> '%s'", sp, dp);
#if defined(__shivm__)
    if (!dp_existed) (void)chmod(dp, new_mode & ~(mode_t)022);
#else
    (void)dp_existed;
#endif
    return V_TRUE;
  }

  /* Standalone Bundler */
  FN("self/bundle") {
    CHK_AC(2, 3); EXP_T(0, T_STR); EXP_T(1, T_STR);
    const char *tgt = NULL, *alw = NULL, *dny = NULL, *fsr = NULL;
    int has_alw = 0, md = 0;
    Val *assets = NULL;
    if (argc == 3) {
      EXP_T(2, T_MAP);
      int f = 0;
      Val *v = mget(args[2], "target", &f);
      if (f) { if (!expect_t("self/bundle target", v, T_STR)) return V_NIL; tgt = SS(v); }
      v = mget(args[2], "allow", &f);
      if (f) { if (!expect_t("self/bundle allow", v, T_STR)) return V_NIL; alw = SS(v); has_alw = 1; }
      v = mget(args[2], "deny", &f);
      if (f) { if (!expect_t("self/bundle deny", v, T_STR)) return V_NIL; dny = SS(v); }
      v = mget(args[2], "fs_root", &f);
      if (f) { if (!expect_t("self/bundle fs_root", v, T_STR)) return V_NIL; fsr = SS(v); }
      v = mget(args[2], "md", &f);
      if (f) md = is_truthy(v);
      v = mget(args[2], "assets", &f);
      if (f) { if (!expect_t("self/bundle assets", v, T_MAP)) return V_NIL; assets = v; }
    }
    return do_self_bundle_c(A0S, A1S, tgt, has_alw, alw, dny, md, fsr, assets);
  }

  return V_UNHANDLED;
}
