/* @doc-c-module C99 Terminal, Visual & Desktop UI | ANSI SGR styling/width, Unicode sparklines & bar charts, Hiccup SVG/XML renderer, interactive TTY prompts, and desktop clipboard/notify/open. */
/* ---- Axis 5 Human, Terminal & Visual Interfaces: ANSI, Charts, SVG, TTY & Desktop ---- */

static int ansi_style_code_c(cstr s) {
  if (STREQ(s, "bold")) return 1;
  if (STREQ(s, "dim")) return 2;
  if (STREQ(s, "italic")) return 3;
  if (STREQ(s, "underline")) return 4;
  if (STREQ(s, "blink")) return 5;
  if (STREQ(s, "inverse")) return 7;
  if (STREQ(s, "strike")) return 9;
  if (STREQ(s, "black")) return 30;
  if (STREQ(s, "red")) return 31;
  if (STREQ(s, "green")) return 32;
  if (STREQ(s, "yellow")) return 33;
  if (STREQ(s, "blue")) return 34;
  if (STREQ(s, "magenta")) return 35;
  if (STREQ(s, "cyan")) return 36;
  if (STREQ(s, "white")) return 37;
  if (STREQ(s, "bright-black")) return 90;
  if (STREQ(s, "bright-red")) return 91;
  if (STREQ(s, "bright-green")) return 92;
  if (STREQ(s, "bright-yellow")) return 93;
  if (STREQ(s, "bright-blue")) return 94;
  if (STREQ(s, "bright-magenta")) return 95;
  if (STREQ(s, "bright-cyan")) return 96;
  if (STREQ(s, "bright-white")) return 97;
  if (STREQ(s, "bg-black")) return 40;
  if (STREQ(s, "bg-red")) return 41;
  if (STREQ(s, "bg-green")) return 42;
  if (STREQ(s, "bg-yellow")) return 43;
  if (STREQ(s, "bg-blue")) return 44;
  if (STREQ(s, "bg-magenta")) return 45;
  if (STREQ(s, "bg-cyan")) return 46;
  if (STREQ(s, "bg-white")) return 47;
  if (STREQ(s, "bg-bright-black")) return 100;
  if (STREQ(s, "bg-bright-red")) return 101;
  if (STREQ(s, "bg-bright-green")) return 102;
  if (STREQ(s, "bg-bright-yellow")) return 103;
  if (STREQ(s, "bg-bright-blue")) return 104;
  if (STREQ(s, "bg-bright-magenta")) return 105;
  if (STREQ(s, "bg-bright-cyan")) return 106;
  if (STREQ(s, "bg-bright-white")) return 107;
  return -1;
}

static char *ansi_strip_raw_c(cstr s, uz len, uz *out_len) {
  SB(sb);
  uz i = 0;
  while (i < len) {
    u8 c = (u8)s[i];
    if (c == 0x1b && i + 1 < len) {
      u8 n = (u8)s[i + 1];
      if (n == '[') {
        i += 2;
        while (i < len && (u8)s[i] >= 0x30 && (u8)s[i] <= 0x3f) i++;
        while (i < len && (u8)s[i] >= 0x20 && (u8)s[i] <= 0x2f) i++;
        if (i < len && (u8)s[i] >= 0x40 && (u8)s[i] <= 0x7e) i++;
        continue;
      } else if (n == ']') {
        i += 2;
        while (i < len) {
          if ((u8)s[i] == 0x07) { i++; break; }
          if ((u8)s[i] == 0x1b && i + 1 < len && s[i + 1] == '\\') { i += 2; break; }
          i++;
        }
        continue;
      } else if (n >= 0x28 && n <= 0x2b && i + 2 < len) {
        i += 3;
        continue;
      } else if (n >= 0x30 && n <= 0x7e) {
        i += 2;
        continue;
      }
    }
    sb_c(&sb, (char)c);
    i++;
  }
  *out_len = sb.len;
  return sb_take(&sb);
}

static int cp_disp_width_c(u32 cp) {
  if (cp < 0x20 || cp == 0x7f || (cp >= 0x80 && cp <= 0x9f)) return 0;
  /* Zero-width format & combining marks (Latin, Hebrew, Arabic, Devanagari, Thai, etc.) */
  if ((cp >= 0x0300 && cp <= 0x036f) ||
      (cp >= 0x0591 && cp <= 0x05bd) || cp == 0x05bf || (cp >= 0x05c1 && cp <= 0x05c2) ||
      (cp >= 0x05c4 && cp <= 0x05c5) || cp == 0x05c7 ||
      (cp >= 0x0610 && cp <= 0x061a) || (cp >= 0x064b && cp <= 0x065f) || cp == 0x0670 ||
      (cp >= 0x06d6 && cp <= 0x06dc) || (cp >= 0x06df && cp <= 0x06e4) ||
      (cp >= 0x06e7 && cp <= 0x06e8) || (cp >= 0x06ea && cp <= 0x06ed) ||
      (cp >= 0x0900 && cp <= 0x0902) || cp == 0x093a || cp == 0x093c ||
      (cp >= 0x0941 && cp <= 0x0948) || cp == 0x094d || (cp >= 0x0951 && cp <= 0x0957) ||
      (cp >= 0x0962 && cp <= 0x0963) ||
      cp == 0x0e31 || (cp >= 0x0e34 && cp <= 0x0e3a) || (cp >= 0x0e47 && cp <= 0x0e4e) ||
      (cp >= 0x1ab0 && cp <= 0x1aff) ||
      (cp >= 0x1dc0 && cp <= 0x1dff) ||
      (cp >= 0x200b && cp <= 0x200d) ||
      (cp >= 0x20d0 && cp <= 0x20ff) ||
      (cp >= 0xfe00 && cp <= 0xfe0f) ||
      (cp >= 0xfe20 && cp <= 0xfe2f) ||
      cp == 0xfeff) return 0;
  /* Wide CJK, fullwidth, BMP emoji (U+231A..U+2B55), and SMP emoji (U+1F300..U+1FAFF; excl U+1FB00..U+1FBFF) */
  if ((cp >= 0x1100 && cp <= 0x115f) ||
      (cp >= 0x231a && cp <= 0x231b) || (cp >= 0x23e9 && cp <= 0x23ec) || cp == 0x23f0 || cp == 0x23f3 ||
      (cp >= 0x25fd && cp <= 0x25fe) || (cp >= 0x2614 && cp <= 0x2615) || (cp >= 0x2648 && cp <= 0x2653) ||
      cp == 0x267f || cp == 0x2693 || cp == 0x26a1 || (cp >= 0x26aa && cp <= 0x26ab) ||
      (cp >= 0x26bd && cp <= 0x26be) || (cp >= 0x26c4 && cp <= 0x26c5) || cp == 0x26ce ||
      cp == 0x26d4 || cp == 0x26ea || (cp >= 0x26f2 && cp <= 0x26f3) || cp == 0x26f5 ||
      cp == 0x26fa || cp == 0x26fd || cp == 0x2705 || (cp >= 0x270a && cp <= 0x270b) ||
      cp == 0x2728 || cp == 0x274c || cp == 0x274e || (cp >= 0x2753 && cp <= 0x2755) ||
      cp == 0x2757 || (cp >= 0x2795 && cp <= 0x2797) || cp == 0x27b0 || cp == 0x27bf ||
      (cp >= 0x2b1b && cp <= 0x2b1c) || cp == 0x2b50 || cp == 0x2b55 ||
      (cp >= 0x2e80 && cp <= 0xa4cf) ||
      (cp >= 0xac00 && cp <= 0xd7a3) ||
      (cp >= 0xf900 && cp <= 0xfaff) ||
      (cp >= 0xfe10 && cp <= 0xfe19) ||
      (cp >= 0xfe30 && cp <= 0xfe6f) ||
      (cp >= 0xff01 && cp <= 0xff60) ||
      (cp >= 0xffe0 && cp <= 0xffe6) ||
      (cp >= 0x1f300 && cp <= 0x1faff) ||
      (cp >= 0x20000 && cp <= 0x3fffd)) return 2;
  return 1;
}

static i64 ansi_width_c(cstr s, uz len) {
  uz slen = 0;
  char *plain = ansi_strip_raw_c(s, len, &slen);
  i64 w = 0;
  uz i = 0;
  while (i < slen) {
    u8 b0 = (u8)plain[i];
    if (b0 < 0x80) {
      w += cp_disp_width_c(b0);
      i++;
    } else if ((b0 & 0xe0) == 0xc0 && i + 1 < slen && ((u8)plain[i + 1] & 0xc0) == 0x80) {
      u32 cp = ((u32)(b0 & 0x1f) << 6) | ((u32)(u8)plain[i + 1] & 0x3f);
      w += (cp >= 0x80) ? cp_disp_width_c(cp) : 1;
      i += 2;
    } else if ((b0 & 0xf0) == 0xe0 && i + 2 < slen &&
               ((u8)plain[i + 1] & 0xc0) == 0x80 && ((u8)plain[i + 2] & 0xc0) == 0x80) {
      u32 cp = ((u32)(b0 & 0x0f) << 12) | (((u32)(u8)plain[i + 1] & 0x3f) << 6) | ((u32)(u8)plain[i + 2] & 0x3f);
      w += (cp >= 0x800) ? cp_disp_width_c(cp) : 1;
      i += 3;
    } else if ((b0 & 0xf8) == 0xf0 && i + 3 < slen &&
               ((u8)plain[i + 1] & 0xc0) == 0x80 && ((u8)plain[i + 2] & 0xc0) == 0x80 && ((u8)plain[i + 3] & 0xc0) == 0x80) {
      u32 cp = ((u32)(b0 & 0x07) << 18) | (((u32)(u8)plain[i + 1] & 0x3f) << 12) |
               (((u32)(u8)plain[i + 2] & 0x3f) << 6) | ((u32)(u8)plain[i + 3] & 0x3f);
      w += (cp >= 0x10000 && cp <= 0x10ffff) ? cp_disp_width_c(cp) : 1;
      i += 4;
    } else {
      w += 1;
      i++;
    }
  }
  free(plain);
  return w;
}

static int xml_valid_name_c(cstr s, uz len, int allow_colon_first) {
  if (len == 0) return 0;
  u8 c0 = (u8)s[0];
  int ok0 = (c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z') || c0 == '_' || c0 >= 0x80u || (allow_colon_first && c0 == ':');
  if (!ok0) return 0;
  for (uz i = 1; i < len; i++) {
    u8 c = (u8)s[i];
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
          c == '_' || c == '-' || c == '.' || c == ':' || c >= 0x80u)) return 0;
  }
  return 1;
}

static void xml_esc_sb_c(StrBuf *sb, cstr s, uz len, int is_attr) {
  FOR(i, len) {
    char c = s[i];
    if (c == '&') sb_s(sb, "&amp;");
    else if (c == '<') sb_s(sb, "&lt;");
    else if (c == '>') sb_s(sb, "&gt;");
    else if (c == '\r') sb_s(sb, "&#13;");
    else if (is_attr && c == '\n') sb_s(sb, "&#10;");
    else if (is_attr && c == '\t') sb_s(sb, "&#9;");
    else if (is_attr && c == '"') sb_s(sb, "&quot;");
    else if (is_attr && c == '\'') sb_s(sb, "&#39;");
    else sb_c(sb, c);
  }
}

typedef struct { cstr k; Val *v; } SvgAttr;
static int cmp_svg_attr_c(const void *a, const void *b) {
  return strcmp(((const SvgAttr *)a)->k, ((const SvgAttr *)b)->k);
}

static int svg_render_node_c(StrBuf *sb, Val *node, int depth) {
  if (depth > 128) { rerr("svg/render: recursion depth exceeded"); return 0; }
  if (node->type == T_NIL) return 1;
  if (node->type == T_STR) { xml_esc_sb_c(sb, SS(node), SL(node), 0); return 1; }
  if (node->type == T_INT) {
    char nb[32]; snprintf(nb, sizeof(nb), "%lld", (long long)node->u.i);
    sb_s(sb, nb); return 1;
  }
  if (node->type == T_BOOL) { sb_s(sb, node->u.b ? "true" : "false"); return 1; }
  if (node->type != T_LIST || LL(node) == 0 || LI(node, 0)->type != T_STR) {
    rerr("svg/render: expected element list (tag ...) or scalar node");
    return 0;
  }
  Val *tagv = LI(node, 0);
  if (!xml_valid_name_c(SS(tagv), SL(tagv), 1)) {
    rerr("svg/render: invalid tag name '%s'", SS(tagv));
    return 0;
  }
  sb_c(sb, '<'); sb_n(sb, SS(tagv), SL(tagv));
  uz cstart = 1;
  if (LL(node) >= 2 && LI(node, 1)->type == T_MAP) {
    Val *am = LI(node, 1);
    cstart = 2;
    uz an = am->u.map.len;
    if (an > 0) {
      SvgAttr *as = (SvgAttr *)malloc(an * sizeof(SvgAttr));
      if (!as) abort();
      FOR(i, an) { as[i].k = am->u.map.keys[i]; as[i].v = am->u.map.vals[i]; }
      if (an > 1) qsort(as, an, sizeof(SvgAttr), cmp_svg_attr_c);
      FOR(i, an) {
        if (!xml_valid_name_c(as[i].k, strlen(as[i].k), 1)) {
          cstr bk = as[i].k;
          free(as);
          rerr("svg/render: invalid attribute name '%s'", bk);
          return 0;
        }
        Val *av = as[i].v;
        if (av->type == T_NIL || (av->type == T_BOOL && !av->u.b)) continue;
        sb_c(sb, ' '); sb_s(sb, as[i].k); sb_s(sb, "=\"");
        if (av->type == T_STR) {
          xml_esc_sb_c(sb, SS(av), SL(av), 1);
        } else if (av->type == T_INT) {
          char nb[32]; snprintf(nb, sizeof(nb), "%lld", (long long)av->u.i);
          sb_s(sb, nb);
        } else if (av->type == T_BOOL) {
          sb_s(sb, "true");
        } else {
          free(as);
          rerr("svg/render: attribute values must be scalar (str, int, bool, nil)");
          return 0;
        }
        sb_c(sb, '"');
      }
      free(as);
    }
  }
  int has_child = 0;
  for (uz i = cstart; i < LL(node); i++) {
    if (LI(node, i)->type != T_NIL) { has_child = 1; break; }
  }
  if (!has_child) { sb_s(sb, "/>"); return 1; }
  sb_c(sb, '>');
  for (uz i = cstart; i < LL(node); i++) {
    if (!svg_render_node_c(sb, LI(node, i), depth + 1)) return 0;
  }
  sb_s(sb, "</"); sb_n(sb, SS(tagv), SL(tagv)); sb_c(sb, '>');
  return 1;
}

static char *tty_read_line_c(Env *env, int *out_eof) {
  SB(sb);
  int got = 0;
  for (;;) {
    if (g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) { free(sb.data); *out_eof = 1; return NULL; }
    }
    errno = 0;
    int ch = fgetc(stdin);
    if (ch == EOF) {
      if (ferror(stdin) && errno == EINTR) {
        clearerr(stdin);
        if (g_sig_any) {
          dispatch_pending_signals_c(env);
          if (g_err) { free(sb.data); *out_eof = 1; return NULL; }
        }
        continue;
      }
      break;
    }
    got = 1;
    if (ch == '\n') break;
    if (ch == '\0') continue;
    sb_c(&sb, (char)ch);
  }
  if (sb.len > 0 && sb.data[sb.len - 1] == '\r') sb.data[--sb.len] = '\0';
  *out_eof = !got;
  return sb_take(&sb);
}

static Val *call_builtin_ui(cstr name, Val **args, uz argc, Env *env) {
  /* ---- ANSI Terminal Styling (pure-core) ---- */
  FN("ansi/style") {
    CHK_AC(2, 2); EXP_T(0, T_STR);
    SB(csb);
    if (args[1]->type == T_STR) {
      int code = ansi_style_code_c(A1S);
      if (code < 0) { free(csb.data); RERR("ansi/style: unknown style '%s'", A1S); }
      char nb[16]; snprintf(nb, sizeof(nb), "%d", code);
      sb_s(&csb, nb);
    } else if (args[1]->type == T_LIST) {
      if (LL(args[1]) == 0) { free(csb.data); return args[0]; }
      FOR(i, LL(args[1])) {
        Val *el = LI(args[1], i);
        if (!expect_t("ansi/style", el, T_STR)) { free(csb.data); return V_NIL; }
        int code = ansi_style_code_c(SS(el));
        if (code < 0) { free(csb.data); RERR("ansi/style: unknown style '%s'", SS(el)); }
        if (i > 0) sb_c(&csb, ';');
        char nb[16]; snprintf(nb, sizeof(nb), "%d", code);
        sb_s(&csb, nb);
      }
    } else {
      free(csb.data);
      RERR("ansi/style: styles must be str or list of strs");
    }
    SB(out);
    sb_s(&out, "\x1b["); sb_n(&out, csb.data, csb.len); sb_c(&out, 'm');
    sb_n(&out, A0S, A0SL);
    sb_s(&out, "\x1b[0m");
    free(csb.data);
    return sb_to_val(&out);
  }
  FN("ansi/strip") {
    REQ1(T_STR);
    uz olen = 0;
    char *p = ansi_strip_raw_c(A0S, A0SL, &olen);
    Val *v = mk_str_n(p, olen);
    free(p);
    return v;
  }
  FN("ansi/width") {
    REQ1(T_STR);
    return mki(ansi_width_c(A0S, A0SL));
  }
  FN("ansi/truncate") {
    CHK_AC(2, 3);
    EXP_T(0, T_STR); EXP_T(1, T_INT);
    cstr sfx = "..."; uz sfx_len = 3;
    if (argc == 3) { EXP_T(2, T_STR); sfx = SS(args[2]); sfx_len = SL(args[2]); }
    i64 maxc = A1I;
    if (maxc <= 0) return mks("");
    if (ansi_width_c(A0S, A0SL) <= maxc) return args[0];
    i64 sw = ansi_width_c(sfx, sfx_len);
    i64 budget = (maxc > sw) ? (maxc - sw) : 0;
    const char *src = (budget == 0) ? sfx : A0S;
    uz slen = (budget == 0) ? sfx_len : A0SL;
    i64 lim = (budget == 0) ? maxc : budget;
    SB(out);
    i64 w = 0;
    int saw_ansi = 0;
    uz i = 0;
    while (i < slen) {
      u8 c = (u8)src[i];
      if (c == 0x1b && i + 1 < slen) {
        uz start = i;
        u8 n = (u8)src[i + 1];
        if (n == '[') {
          i += 2;
          while (i < slen && !((u8)src[i] >= 0x40 && (u8)src[i] <= 0x7e)) i++;
          if (i < slen) i++;
        } else if (n == ']') {
          i += 2;
          while (i < slen) {
            if ((u8)src[i] == 0x07) { i++; break; }
            if ((u8)src[i] == 0x1b && i + 1 < slen && src[i + 1] == '\\') { i += 2; break; }
            i++;
          }
        } else if (n >= 0x30 && n <= 0x7e) {
          i += 2;
        } else {
          i++;
        }
        sb_n(&out, src + start, i - start);
        saw_ansi = 1;
        continue;
      }
      uz clen = 1;
      int cw = 1;
      if (c < 0x80) {
        cw = cp_disp_width_c(c);
      } else if ((c & 0xe0) == 0xc0 && i + 1 < slen && ((u8)src[i + 1] & 0xc0) == 0x80) {
        u32 cp = ((u32)(c & 0x1f) << 6) | ((u32)(u8)src[i + 1] & 0x3f);
        clen = 2; cw = (cp >= 0x80) ? cp_disp_width_c(cp) : 1;
      } else if ((c & 0xf0) == 0xe0 && i + 2 < slen && ((u8)src[i + 1] & 0xc0) == 0x80 && ((u8)src[i + 2] & 0xc0) == 0x80) {
        u32 cp = ((u32)(c & 0x0f) << 12) | ((u32)((u8)src[i + 1] & 0x3f) << 6) | ((u32)(u8)src[i + 2] & 0x3f);
        clen = 3; cw = (cp >= 0x800) ? cp_disp_width_c(cp) : 1;
      } else if ((c & 0xf8) == 0xf0 && i + 3 < slen && ((u8)src[i + 1] & 0xc0) == 0x80 && ((u8)src[i + 2] & 0xc0) == 0x80 && ((u8)src[i + 3] & 0xc0) == 0x80) {
        u32 cp = ((u32)(c & 0x07) << 18) | ((u32)((u8)src[i + 1] & 0x3f) << 12) | ((u32)((u8)src[i + 2] & 0x3f) << 6) | ((u32)(u8)src[i + 3] & 0x3f);
        clen = 4; cw = (cp >= 0x10000 && cp <= 0x10ffff) ? cp_disp_width_c(cp) : 1;
      }
      if (w + cw > lim) break;
      sb_n(&out, src + i, clen);
      w += cw;
      i += clen;
    }
    if (budget > 0 && sfx_len > 0) sb_n(&out, sfx, sfx_len);
    if (saw_ansi) sb_s(&out, "\x1b[0m");
    return sb_to_val(&out);
  }
  if (IS("ansi/pad-right") || IS("ansi/pad-left")) {
    int is_left = IS("ansi/pad-left");
    CHK_AC(2, 3);
    EXP_T(0, T_STR); EXP_T(1, T_INT);
    cstr pad = " "; uz pad_len = 1;
    if (argc == 3) { EXP_T(2, T_STR); pad = SS(args[2]); pad_len = SL(args[2]); }
    i64 pw = ansi_width_c(pad, pad_len);
    if (pw <= 0) RERR("%s: pad string must have visible width >= 1", name);
    if (A1I > 16777216LL) RERR("%s: width exceeds limit (16777216)", name);
    i64 w = ansi_width_c(A0S, A0SL);
    if (w >= A1I) return args[0];
    i64 need = A1I - w;
    i64 reps = need / pw;
    i64 rem = need % pw;
    SB(out);
    if (!is_left) sb_n(&out, A0S, A0SL);
    for (i64 k = 0; k < reps; k++) sb_n(&out, pad, pad_len);
    for (i64 k = 0; k < rem; k++) sb_c(&out, ' ');
    if (is_left) sb_n(&out, A0S, A0SL);
    return sb_to_val(&out);
  }

  /* ---- Terminal Unicode Charts (pure-core) ---- */
  FN("chart/sparkline") {
    REQ1(T_LIST);
    uz n = LL(args[0]);
    if (n == 0) return mks("");
    i64 mn = 0, mx = 0;
    FOR(i, n) {
      Val *el = LI(args[0], i);
      if (!expect_t("chart/sparkline", el, T_INT)) return V_NIL;
      if (i == 0) { mn = mx = el->u.i; }
      else { if (el->u.i < mn) mn = el->u.i; if (el->u.i > mx) mx = el->u.i; }
    }
    static cstr bars[8] = {
      "\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84",
      "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87", "\xe2\x96\x88"
    };
    SB(sb);
    if (mn == mx) {
      FOR(i, n) sb_s(&sb, bars[0]);
    } else {
      i64 hspan = (mx / 2) - (mn / 2);
      int big = (hspan > INT64_C(576460752303423487));
      i64 smin = big ? (mn / 16) : mn;
      i64 smax = big ? (mx / 16) : mx;
      i64 span = smax - smin;
      FOR(i, n) {
        i64 v = big ? (LI(args[0], i)->u.i / 16) : LI(args[0], i)->u.i;
        i64 idx = span > 0 ? ((v - smin) * 7) / span : 0;
        if (idx < 0) idx = 0;
        if (idx > 7) idx = 7;
        sb_s(&sb, bars[idx]);
      }
    }
    return sb_to_val(&sb);
  }
  FN("chart/bar") {
    CHK_AC(1, 2); EXP_T(0, T_LIST);
    i64 width = 30;
    if (argc == 2) {
      EXP_T(1, T_INT);
      width = A1I;
      if (width < 1 || width > 200) RERR("chart/bar: width must be in 1..200");
    }
    uz n = LL(args[0]);
    if (n == 0) return mks("");
    i64 max_lw = 0, max_v = 0;
    i64 *lws = (i64 *)malloc(n * sizeof(i64));
    i64 *vals = (i64 *)malloc(n * sizeof(i64));
    if (!lws || !vals) abort();
    FOR(i, n) {
      Val *row = LI(args[0], i);
      if (row->type != T_LIST || LL(row) != 2 || LI(row, 0)->type != T_STR || LI(row, 1)->type != T_INT) {
        free(lws); free(vals);
        RERR("chart/bar: each item must be (label int)");
      }
      i64 v = LI(row, 1)->u.i;
      if (v < 0) { free(lws); free(vals); RERR("chart/bar: values must be >= 0"); }
      lws[i] = ansi_width_c(SS(LI(row, 0)), SL(LI(row, 0)));
      vals[i] = v;
      if (lws[i] > max_lw) max_lw = lws[i];
      if (v > max_v) max_v = v;
    }
    int big = (max_v > INT64_C(46116860184273879));
    i64 smax = big ? (max_v / 256) : max_v;
    SB(sb);
    FOR(i, n) {
      if (i > 0) sb_c(&sb, '\n');
      Val *lb = LI(LI(args[0], i), 0);
      sb_n(&sb, SS(lb), SL(lb));
      for (i64 p = lws[i]; p < max_lw; p++) sb_c(&sb, ' ');
      sb_s(&sb, " | ");
      i64 sv = big ? (vals[i] / 256) : vals[i];
      i64 bl = (smax > 0) ? (sv * width) / smax : 0;
      for (i64 b = 0; b < bl; b++) sb_s(&sb, "\xe2\x96\x88");
      if (bl > 0) sb_c(&sb, ' ');
      char nb[32]; snprintf(nb, sizeof(nb), "%lld", (long long)vals[i]);
      sb_s(&sb, nb);
    }
    free(lws); free(vals);
    return sb_to_val(&sb);
  }

  /* ---- Hiccup SVG / HTML Renderer (pure-core) ---- */
  FN("svg/render") {
    CHK_AC(1, 1);
    SB(sb);
    if (!svg_render_node_c(&sb, args[0], 0)) { free(sb.data); return V_NIL; }
    return sb_to_val(&sb);
  }

  /* ---- TTY Introspection & Interactive Prompts (pure-core) ---- */
  FN("tty/isatty?") {
    CHK_AC(0, 1);
    int fd = 1;
    if (argc == 1) {
      EXP_T(0, T_STR);
      if (STREQ(A0S, "stdin")) fd = 0;
      else if (STREQ(A0S, "stdout")) fd = 1;
      else if (STREQ(A0S, "stderr")) fd = 2;
      else RERR("tty/isatty?: stream must be \"stdin\", \"stdout\", or \"stderr\"");
    }
    return isatty(fd) ? V_TRUE : V_FALSE;
  }
  FN("tty/size") {
    CHK_AC(0, 0);
    i64 cols = 0, rows = 0;
    int is_tty = 0;
#if defined(__shivm__)
    {
      int r = 0, c = 0;
      if (shimu_sv_tty_size(&r, &c) == 0 && c > 0 && r > 0) {
        cols = (i64)c; rows = (i64)r; is_tty = 1;
      }
    }
#elif !defined(_WIN32)
    struct winsize ws;
    int fds[3] = {1, 2, 0};
    for (int i = 0; i < 3; i++) {
      if (isatty(fds[i]) && ioctl(fds[i], TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        cols = (i64)ws.ws_col; rows = (i64)ws.ws_row; is_tty = 1; break;
      }
    }
#endif
    if (!is_tty) {
      cstr ec = getenv("COLUMNS"), el = getenv("LINES");
      if (ec && *ec) {
        int okd = 1; for (cstr q = ec; *q; q++) if (*q < '0' || *q > '9') { okd = 0; break; }
        if (okd) { errno = 0; char *ep = NULL; long v = strtol(ec, &ep, 10); if (errno == 0 && ep && !*ep && v >= 1 && v <= 65535) cols = (i64)v; }
      }
      if (el && *el) {
        int okd = 1; for (cstr q = el; *q; q++) if (*q < '0' || *q > '9') { okd = 0; break; }
        if (okd) { errno = 0; char *ep = NULL; long v = strtol(el, &ep, 10); if (errno == 0 && ep && !*ep && v >= 1 && v <= 65535) rows = (i64)v; }
      }
      if (cols <= 0) cols = 80;
      if (rows <= 0) rows = 24;
    }
    Val *m = mkm();
    mputi(m, "cols", cols);
    mputi(m, "rows", rows);
    mput(m, "tty", is_tty ? V_TRUE : V_FALSE);
    return m;
  }
  FN("tty/prompt") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    cstr def = "";
    if (argc == 2 && args[1]->type != T_NIL) { EXP_T(1, T_STR); def = A1S; }
    if (argc == 2 && *def) fprintf(stderr, "%s [%s]: ", A0S, def);
    else fprintf(stderr, "%s: ", A0S);
    fflush(stderr);
    int eof = 0;
    char *ln = tty_read_line_c(env, &eof);
    if (!ln) return V_NIL;
    if (argc == 2 && (eof || (!*ln && args[1]->type != T_NIL))) {
      free(ln);
      return args[1];
    }
    Val *v = mks(ln);
    free(ln);
    return v;
  }
  FN("tty/prompt-secret") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    if (argc == 2 && args[1]->type != T_NIL) EXP_T(1, T_STR);
#if !defined(_WIN32)
    struct termios orig, noecho;
    int did_echo = 0;
    if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &orig) == 0) {
      noecho = orig;
      noecho.c_lflag &= ~(tcflag_t)ECHO;
      if (tcsetattr(STDIN_FILENO, TCSANOW, &noecho) == 0) did_echo = 1;
    }
#else
    HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD orig_mode = 0;
    int did_echo = 0;
    if (h_in != INVALID_HANDLE_VALUE && GetConsoleMode(h_in, &orig_mode)) {
      if (SetConsoleMode(h_in, orig_mode & ~(DWORD)ENABLE_ECHO_INPUT)) did_echo = 1;
    }
#endif
    fprintf(stderr, "%s: ", A0S);
    fflush(stderr);
    int eof = 0;
    char *ln = tty_read_line_c(env, &eof);
    if (did_echo) {
#if !defined(_WIN32)
      tcsetattr(STDIN_FILENO, TCSANOW, &orig);
#else
      SetConsoleMode(h_in, orig_mode);
#endif
      fputc('\n', stderr);
      fflush(stderr);
    }
    if (!ln) return V_NIL;
    if (argc == 2 && (eof || (!*ln && args[1]->type != T_NIL))) {
      free(ln);
      return args[1];
    }
    Val *v = mks(ln);
    free(ln);
    return v;
  }
  FN("tty/confirm") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    int def = 0;
    if (argc == 2) { EXP_T(1, T_BOOL); def = args[1]->u.b; }
    fprintf(stderr, "%s [%s]: ", A0S, def ? "Y/n" : "y/N");
    fflush(stderr);
    int eof = 0;
    char *ln = tty_read_line_c(env, &eof);
    if (!ln) return V_NIL;
    cstr p = ln;
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    uz len = strlen(p);
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t' || p[len - 1] == '\r')) len--;
    if (eof || len == 0) { free(ln); return def ? V_TRUE : V_FALSE; }
    char low[8];
    if (len < sizeof(low)) {
      FOR(i, len) low[i] = (p[i] >= 'A' && p[i] <= 'Z') ? (char)(p[i] + 32) : p[i];
      low[len] = '\0';
      if (STREQ(low, "y") || STREQ(low, "yes")) { free(ln); return V_TRUE; }
      if (STREQ(low, "n") || STREQ(low, "no"))  { free(ln); return V_FALSE; }
    }
    Val *e = rerr("tty/confirm: invalid response '%.*s'", (int)len, p);
    free(ln);
    return e;
  }
  FN("tty/select") {
    CHK_AC(2, 2); EXP_T(0, T_STR); EXP_T(1, T_LIST);
    uz n = LL(args[1]);
    if (n == 0) RERR("tty/select: options must be non-empty");
    fprintf(stderr, "%s\n", A0S);
    FOR(i, n) {
      char *os = v2s(LI(args[1], i), 0);
      if (g_err) { free(os); return V_NIL; }
      fprintf(stderr, "  %zu) %s\n", i + 1, os);
      free(os);
    }
    fprintf(stderr, "Choice: ");
    fflush(stderr);
    int eof = 0;
    char *ln = tty_read_line_c(env, &eof);
    if (!ln) return V_NIL;
    cstr p = ln;
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    uz len = strlen(p);
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t' || p[len - 1] == '\r')) len--;
    if (!eof && len > 0) {
      char *trimmed = xstrdup_n(p, len);
      int all_dig = 1;
      FOR(k, len) if (trimmed[k] < '0' || trimmed[k] > '9') { all_dig = 0; break; }
      if (all_dig) {
        errno = 0;
        char *ep = NULL;
        long idx = strtol(trimmed, &ep, 10);
        if (errno == 0 && ep && !*ep && idx >= 1 && (u64)idx <= n) {
          free(trimmed); free(ln);
          return LI(args[1], (uz)(idx - 1));
        }
      }
      FOR(i, n) {
        char *os = v2s(LI(args[1], i), 0);
        if (g_err) { free(os); free(trimmed); free(ln); return V_NIL; }
        int eq = STREQ(os, trimmed);
        free(os);
        if (eq) { free(trimmed); free(ln); return LI(args[1], i); }
      }
      Val *e = rerr("tty/select: invalid selection '%s'", trimmed);
      free(trimmed); free(ln);
      return e;
    }
    free(ln);
    RERR("tty/select: invalid selection ''");
  }

  /* ---- Explicit Desktop Capability (cap: desktop) ---- */
  FN("ui/clip-get") {
    CHK_AC(0, 0);
    if (!require_cap("desktop")) return V_NIL;
    int rc = 1; char *out = NULL;
    if (STREQ(CAP_OS, "macos") && cmd_exists("pbpaste")) {
      char *av[] = {"pbpaste", NULL}; out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (STREQ(CAP_OS, "windows") && cmd_exists("powershell")) {
      char *av[] = {"powershell", "-NoProfile", "-Command", "Get-Clipboard", NULL};
      out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (getenv("WAYLAND_DISPLAY") && *getenv("WAYLAND_DISPLAY") && cmd_exists("wl-paste")) {
      char *av[] = {"wl-paste", "--no-newline", NULL}; out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (cmd_exists("xclip")) {
      char *av[] = {"xclip", "-o", "-selection", "clipboard", NULL}; out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (cmd_exists("xsel")) {
      char *av[] = {"xsel", "-ob", NULL}; out = run_argv(av, NULL, 0, &rc, NULL);
    } else {
      RERR("ui/clip-get: no clipboard backend available");
    }
    if (rc != 0) { free(out); RERR("ui/clip-get: failed reading clipboard"); }
    Val *v = mks(out ? out : "");
    free(out);
    return v;
  }
  FN("ui/clip-set") {
    if (!req1_cap(name, "desktop", args, argc, T_STR)) return V_NIL;
    int rc = 1; char *out = NULL;
    if (STREQ(CAP_OS, "macos") && cmd_exists("pbcopy")) {
      char *av[] = {"pbcopy", NULL}; out = run_argv(av, A0S, A0SL, &rc, NULL);
    } else if (STREQ(CAP_OS, "windows") && cmd_exists("clip.exe")) {
      char *av[] = {"clip.exe", NULL}; out = run_argv(av, A0S, A0SL, &rc, NULL);
    } else if (getenv("WAYLAND_DISPLAY") && *getenv("WAYLAND_DISPLAY") && cmd_exists("wl-copy")) {
      char *av[] = {"wl-copy", NULL}; out = run_argv(av, A0S, A0SL, &rc, NULL);
    } else if (cmd_exists("xclip")) {
      char *av[] = {"xclip", "-i", "-selection", "clipboard", NULL}; out = run_argv(av, A0S, A0SL, &rc, NULL);
    } else if (cmd_exists("xsel")) {
      char *av[] = {"xsel", "-ib", NULL}; out = run_argv(av, A0S, A0SL, &rc, NULL);
    } else {
      RERR("ui/clip-set: no clipboard backend available");
    }
    free(out);
    if (rc != 0) RERR("ui/clip-set: failed writing clipboard");
    return V_TRUE;
  }
  FN("ui/notify") {
    CHK_AC(1, 2);
    if (!require_cap("desktop")) return V_NIL;
    EXP_T(0, T_STR);
    cstr body = "";
    if (argc == 2) { EXP_T(1, T_STR); body = A1S; }
    int rc = 1; char *out = NULL;
    if (STREQ(CAP_OS, "macos") && cmd_exists("osascript")) {
      char *av[] = {"osascript", "-e", "on run argv\ndisplay notification (item 2 of argv) with title (item 1 of argv)\nend run", (char *)A0S, (char *)body, NULL};
      out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (cmd_exists("notify-send")) {
      char *av[] = {"notify-send", "--", (char *)A0S, (char *)body, NULL};
      out = run_argv(av, NULL, 0, &rc, NULL);
    } else {
      RERR("ui/notify: no notification backend available");
    }
    free(out);
    if (rc != 0) RERR("ui/notify: failed sending notification");
    return V_TRUE;
  }
  FN("ui/open") {
    if (!req1_cap(name, "desktop", args, argc, T_STR)) return V_NIL;
    FOR(i, A0SL) {
      u8 c = (u8)A0S[i];
      if (c < 32 || c == 127) RERR("ui/open: invalid target '%s'", A0S);
    }
    uz tstart = 0, tend = A0SL;
    while (tstart < tend && A0S[tstart] == ' ') tstart++;
    while (tend > tstart && A0S[tend - 1] == ' ') tend--;
    uz tlen = tend - tstart;
    if (tlen == 0 || A0S[tstart] == '-') RERR("ui/open: invalid target '%s'", A0S);
    char *tcopy = (char *)malloc(tlen + 1);
    if (!tcopy) abort();
    memcpy(tcopy, A0S + tstart, tlen);
    tcopy[tlen] = '\0';
    /* Allow only safe URI schemes (http://, https://, mailto:); jail filesystem paths under --fs-root */
    int is_safe_uri = 0;
    {
      static cstr safe_p[3] = {"http://", "https://", "mailto:"};
      static const uz safe_l[3] = {7, 8, 7};
      for (int sp = 0; sp < 3; sp++) {
        if (tlen > safe_l[sp]) {
          int ok = 1;
          for (uz k = 0; k < safe_l[sp]; k++) {
            char a = tcopy[k]; if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (a != safe_p[sp][k]) { ok = 0; break; }
          }
          if (ok) { is_safe_uri = 1; break; }
        }
      }
    }
    if (!is_safe_uri) {
      if (strstr(tcopy, "://") != NULL) { free(tcopy); RERR("ui/open: unsupported URI scheme in '%s'", A0S); }
      const char *col = strchr(tcopy, ':');
      const char *sl = strchr(tcopy, '/');
      if (col && ((tcopy[0] >= 'A' && tcopy[0] <= 'Z') || (tcopy[0] >= 'a' && tcopy[0] <= 'z')) && (!sl || col < sl)) {
        free(tcopy); RERR("ui/open: unsupported URI scheme in '%s'", A0S);
      }
      if (!require_fs_root_c(tcopy, 1)) { free(tcopy); return V_NIL; }
    }
    int rc = 1; char *out = NULL;
    if (STREQ(CAP_OS, "macos") && cmd_exists("open")) {
      char *av[] = {"open", "--", tcopy, NULL};
      out = run_argv(av, NULL, 0, &rc, NULL);
    } else if (STREQ(CAP_OS, "windows")) {
      if (cmd_exists("rundll32.exe")) {
        char *av[] = {"rundll32.exe", "url.dll,FileProtocolHandler", tcopy, NULL};
        out = run_argv(av, NULL, 0, &rc, NULL);
      } else if (cmd_exists("explorer.exe")) {
        char *av[] = {"explorer.exe", tcopy, NULL};
        out = run_argv(av, NULL, 0, &rc, NULL);
      } else {
        free(tcopy); RERR("ui/open: no opener backend available");
      }
    } else if (cmd_exists("xdg-open")) {
      char *av[] = {"xdg-open", tcopy, NULL};
      out = run_argv(av, NULL, 0, &rc, NULL);
    } else {
      free(tcopy); RERR("ui/open: no opener backend available");
    }
    free(tcopy);
    free(out);
    if (rc != 0) RERR("ui/open: failed opening '%s'", A0S);
    return V_TRUE;
  }

  return V_UNHANDLED;
}
