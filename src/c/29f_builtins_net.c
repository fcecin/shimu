/* @doc-c-module C99 Sockets, HTTP Server & MCP | DNS lookup, TCP/AF_UNIX client requests, single-threaded HTTP/1.x server (http/serve), and pure-core JSON-RPC 2.0 MCP stdio server. */
/* ---- Axis 1: Servers, Raw Sockets & Agent Protocols (net, net-listen, mcp) ---- */

static int g_http_serve_active = 0;

static int net_valid_host_c(cstr h, uz len) {
  if (len == 0 || len > 255 || h[0] == '-') return 0;
  for (uz k = 0; k < len; k++) {
    u8 c = (u8)h[k];
    if (c <= 32 || c == 127) return 0;
  }
  return 1;
}

static int net_ascii_eq_ci_c(cstr a, cstr b) {
  while (*a && *b) {
    char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
    char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
    if (ca != cb) return 0;
    a++; b++;
  }
  return *a == '\0' && *b == '\0';
}

static int net_cmp_cstr_q(const void *a, const void *b) {
  cstr sa = *(const cstr *)a;
  cstr sb = *(const cstr *)b;
  return strcmp(sa, sb);
}

/* ---- Pure-Core MCP Stdio Server (JSON-RPC 2.0) ---- */
static void mcp_emit_err_c(cstr id_json, int code, cstr msg) {
  SB(sb);
  sb_s(&sb, "{\"jsonrpc\":\"2.0\",\"id\":");
  sb_s(&sb, id_json);
  sb_s(&sb, ",\"error\":{\"code\":");
  char cbuf[32]; snprintf(cbuf, sizeof(cbuf), "%d", code);
  sb_s(&sb, cbuf);
  sb_s(&sb, ",\"message\":");
  sb_push_json_str(&sb, msg, strlen(msg));
  sb_s(&sb, "}}\n");
  fwrite(sb.data, 1, sb.len, stdout);
  fflush(stdout);
  free(sb.data);
}

static void mcp_emit_ok_c(cstr id_json, cstr res_json) {
  SB(sb);
  sb_s(&sb, "{\"jsonrpc\":\"2.0\",\"id\":");
  sb_s(&sb, id_json);
  sb_s(&sb, ",\"result\":");
  sb_s(&sb, res_json);
  sb_s(&sb, "}\n");
  fwrite(sb.data, 1, sb.len, stdout);
  fflush(stdout);
  free(sb.data);
}

static void mcp_clear_err_c(void) {
  g_err = 0;
  free(g_err_msg);
  g_err_msg = NULL;
  clear_err_trace();
}

static Val *do_mcp_serve_c(Val *tools, Val *opts, Env *env) {
  if (!expect_t("mcp/serve tools", tools, T_MAP)) return V_NIL;
  cstr srv_name = "shimu-mcp";
  cstr srv_ver = SHIMU_VERSION;
  if (opts != NULL) {
    if (!expect_t("mcp/serve opts", opts, T_MAP)) return V_NIL;
    int f = 0;
    Val *nv = mget(opts, "name", &f);
    if (f) {
      if (!expect_t("mcp/serve name", nv, T_STR)) return V_NIL;
      srv_name = SS(nv);
    }
    Val *vv = mget(opts, "version", &f);
    if (f) {
      if (!expect_t("mcp/serve version", vv, T_STR)) return V_NIL;
      srv_ver = SS(vv);
    }
  }

  /* Validate all tool specs upfront */
  uz tn = ML(tools);
  for (uz ti = 0; ti < tn; ti++) {
    cstr tk = MK(tools, ti);
    Val *tv = MV(tools, ti);
    if (tv->type != T_MAP) RERR("mcp/serve: tool '%s' spec must be a map", tk);
    int f = 0;
    Val *hv = mget(tv, "handler", &f);
    if (!f) RERR("mcp/serve: tool '%s' missing required 'handler'", tk);
    if (!req_fn("mcp/serve", hv)) return V_NIL;
    Val *dv = mget(tv, "description", &f);
    if (f && !expect_t("mcp/serve description", dv, T_STR)) return V_NIL;
    Val *sv = mget(tv, "schema", &f);
    if (f && !expect_t("mcp/serve schema", sv, T_MAP)) return V_NIL;
    Val *av = mget(tv, "annotations", &f);
    if (f && !expect_t("mcp/serve annotations", av, T_MAP)) return V_NIL;
  }

  /* Pre-build sorted tools/list JSON payload */
  cstr *sorted_keys = tn > 0 ? (cstr *)xcalloc(tn, sizeof(cstr)) : NULL;
  for (uz ti = 0; ti < tn; ti++) sorted_keys[ti] = MK(tools, ti);
  if (tn > 1) qsort(sorted_keys, tn, sizeof(cstr), net_cmp_cstr_q);

  SB(init_sb);
  sb_s(&init_sb, "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":");
  sb_push_json_str(&init_sb, srv_name, strlen(srv_name));
  sb_s(&init_sb, ",\"version\":");
  sb_push_json_str(&init_sb, srv_ver, strlen(srv_ver));
  sb_s(&init_sb, "}}");

  SB(list_sb);
  sb_s(&list_sb, "{\"tools\":[");
  for (uz ti = 0; ti < tn; ti++) {
    cstr tk = sorted_keys[ti];
    int f = 0;
    Val *tspec = mget(tools, tk, &f);
    cstr desc = "";
    Val *dv = mget(tspec, "description", &f);
    if (f) desc = SS(dv);
    char *sch_j = NULL;
    Val *sv = mget(tspec, "schema", &f);
    if (f) {
      sch_j = val_to_json(sv);
      if (!sch_j) {
        free(sorted_keys); free(init_sb.data); free(list_sb.data);
        return V_NIL;
      }
    }
    char *ann_j = NULL;
    Val *av = mget(tspec, "annotations", &f);
    if (f) {
      ann_j = val_to_json(av);
      if (!ann_j) {
        free(sch_j); free(sorted_keys); free(init_sb.data); free(list_sb.data);
        return V_NIL;
      }
    }
    if (ti > 0) sb_c(&list_sb, ',');
    sb_s(&list_sb, "{\"name\":");
    sb_push_json_str(&list_sb, tk, strlen(tk));
    sb_s(&list_sb, ",\"description\":");
    sb_push_json_str(&list_sb, desc, strlen(desc));
    sb_s(&list_sb, ",\"inputSchema\":");
    sb_s(&list_sb, sch_j ? sch_j : "{\"type\":\"object\",\"properties\":{}}");
    if (ann_j) {
      sb_s(&list_sb, ",\"annotations\":");
      sb_s(&list_sb, ann_j);
    }
    sb_c(&list_sb, '}');
    free(sch_j);
    free(ann_j);
  }
  sb_s(&list_sb, "]}");
  free(sorted_keys);

  uz vm_mcp = g_val_roots_len, em_mcp = g_env_roots_len;
  gc_vroot_push(tools);
  if (opts) gc_vroot_push(opts);
  gc_eroot_push(env);
  i64 handled = 0;
  for (;;) {
    if (g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err || g_ctrl) { g_val_roots_len = vm_mcp; g_env_roots_len = em_mcp; free(init_sb.data); free(list_sb.data); return V_NIL; }
    }
    SB(lsb);
    int got_any = 0, has_nul = 0;
    for (;;) {
      errno = 0;
      int ch = fgetc(stdin);
      if (ch == EOF) {
        if (ferror(stdin) && errno == EINTR) {
          clearerr(stdin);
          if (g_sig_any) {
            dispatch_pending_signals_c(env);
            if (g_err || g_ctrl) { g_val_roots_len = vm_mcp; g_env_roots_len = em_mcp; free(lsb.data); free(init_sb.data); free(list_sb.data); return V_NIL; }
          }
          continue;
        }
        break;
      }
      got_any = 1;
      if (ch == '\n') break;
      if (ch == '\0') { has_nul = 1; continue; }
      sb_c(&lsb, (char)ch);
    }
    if (!got_any) { free(lsb.data); break; }
    if (lsb.len > 0 && lsb.data[lsb.len - 1] == '\r') {
      lsb.len--; lsb.data[lsb.len] = '\0';
    }
    /* Skip blank / whitespace-only lines */
    uz ws_i = 0;
    while (ws_i < lsb.len && (lsb.data[ws_i] == ' ' || lsb.data[ws_i] == '\t' || lsb.data[ws_i] == '\r')) ws_i++;
    if (ws_i == lsb.len && !has_nul) { free(lsb.data); continue; }
    if (has_nul) {
      free(lsb.data);
      mcp_emit_err_c("null", -32700, "parse error");
      continue;
    }

    mcp_clear_err_c();
    Val *req = json_parse_str(lsb.data, lsb.len);
    free(lsb.data);
    if (g_err) {
      mcp_clear_err_c();
      mcp_emit_err_c("null", -32700, "parse error");
      continue;
    }
    if (req->type != T_MAP) {
      mcp_emit_err_c("null", -32600, "invalid request");
      continue;
    }

    int has_id = 0;
    char *id_j = NULL;
    int fid = 0;
    Val *idv = mget(req, "id", &fid);
    if (fid) {
      if (idv->type == T_NIL || idv->type == T_INT || idv->type == T_STR) {
        id_j = val_to_json(idv);
        if (!id_j) { mcp_clear_err_c(); mcp_emit_err_c("null", -32600, "invalid request"); continue; }
        has_id = 1;
      } else {
        mcp_emit_err_c("null", -32600, "invalid request");
        continue;
      }
    }

    int fj = 0, fm = 0;
    Val *jv = mget(req, "jsonrpc", &fj);
    Val *mv = mget(req, "method", &fm);
    if (!fj || jv->type != T_STR || !STREQ(SS(jv), "2.0") || !fm || mv->type != T_STR || SL(mv) == 0) {
      mcp_emit_err_c(has_id ? id_j : "null", -32600, "invalid request");
      free(id_j);
      continue;
    }
    cstr meth = SS(mv);
    handled++;

    if (!has_id) {
      free(id_j);
      continue;
    }

    if (STREQ(meth, "initialize")) {
      mcp_emit_ok_c(id_j, init_sb.data);
    } else if (STREQ(meth, "ping")) {
      mcp_emit_ok_c(id_j, "{}");
    } else if (STREQ(meth, "tools/list")) {
      mcp_emit_ok_c(id_j, list_sb.data);
    } else if (STREQ(meth, "tools/call")) {
      int fp = 0, fnm = 0, fa = 0, ft = 0;
      Val *prm = mget(req, "params", &fp);
      if (!fp || prm->type != T_MAP) {
        mcp_emit_err_c(id_j, -32602, "invalid params");
        free(id_j);
        continue;
      }
      Val *tnv = mget(prm, "name", &fnm);
      if (!fnm || tnv->type != T_STR) {
        mcp_emit_err_c(id_j, -32602, "invalid params");
        free(id_j);
        continue;
      }
      Val *targs = mget(prm, "arguments", &fa);
      if (!fa || targs->type == T_NIL) {
        targs = mkm();
      } else if (targs->type != T_MAP) {
        mcp_emit_err_c(id_j, -32602, "invalid params");
        free(id_j);
        continue;
      }
      Val *tspec = mget(tools, SS(tnv), &ft);
      if (!ft) {
        SB(um); sb_s(&um, "unknown tool: "); sb_s(&um, SS(tnv));
        mcp_emit_err_c(id_j, -32602, um.data);
        free(um.data); free(id_j);
        continue;
      }
      int fh = 0;
      Val *hfn = mget(tspec, "handler", &fh);
      Val *cargs[1] = { targs };
      mcp_clear_err_c();
      uz vm_req = g_val_roots_len;
      gc_vroot_push(req);
      Val *hres = callv(hfn, cargs, 1, env);
      g_val_roots_len = vm_req;
      if (g_ctrl) rerr_stray_ctrl_c();
      if (g_err) {
        cstr em = g_err_msg ? g_err_msg : "tool error";
        SB(rsb);
        sb_s(&rsb, "{\"content\":[{\"type\":\"text\",\"text\":");
        sb_push_json_str(&rsb, em, strlen(em));
        sb_s(&rsb, "}],\"isError\":true}");
        mcp_clear_err_c();
        mcp_emit_ok_c(id_j, rsb.data);
        free(rsb.data);
      } else {
        char *txt_owned = NULL;
        cstr txt = NULL;
        uz tlen = 0;
        if (hres->type == T_STR) {
          txt = SS(hres); tlen = SL(hres);
        } else {
          txt_owned = val_to_json(hres);
          if (!txt_owned) {
            cstr em = g_err_msg ? g_err_msg : "serialization error";
            SB(rsb);
            sb_s(&rsb, "{\"content\":[{\"type\":\"text\",\"text\":");
            sb_push_json_str(&rsb, em, strlen(em));
            sb_s(&rsb, "}],\"isError\":true}");
            mcp_clear_err_c();
            mcp_emit_ok_c(id_j, rsb.data);
            free(rsb.data); free(id_j);
            continue;
          }
          txt = txt_owned; tlen = strlen(txt_owned);
        }
        SB(rsb);
        sb_s(&rsb, "{\"content\":[{\"type\":\"text\",\"text\":");
        sb_push_json_str(&rsb, txt, tlen);
        sb_s(&rsb, "}],\"isError\":false}");
        free(txt_owned);
        mcp_emit_ok_c(id_j, rsb.data);
        free(rsb.data);
      }
    } else {
      SB(mm); sb_s(&mm, "method not found: "); sb_s(&mm, meth);
      mcp_emit_err_c(id_j, -32601, mm.data);
      free(mm.data);
    }
    free(id_j);
    gc_maybe_collect_c();
  }

  g_val_roots_len = vm_mcp;
  g_env_roots_len = em_mcp;
  free(init_sb.data);
  free(list_sb.data);
  mcp_clear_err_c();
  Val *out = mkm();
  mputi(out, "handled", handled);
  return out;
}

#if !defined(_WIN32)
static int net_set_nonblock_c(int fd) {
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl < 0) return -1;
  return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}
#else
static int net_set_nonblock_c(int fd) { (void)fd; return -1; }
#endif

#if !defined(_WIN32)

static int net_connect_nb_c(int fd, const struct sockaddr *addr, socklen_t alen, i64 deadline, int *timed_out) {
  *timed_out = 0;
  if (net_set_nonblock_c(fd) != 0) return -1;
  int rc = connect(fd, addr, alen);
  if (rc == 0) return 0;
  if (errno != EINPROGRESS) return -1;
  for (;;) {
    i64 rem = deadline - mono_now_ms();
    if (rem <= 0) { *timed_out = 1; return -1; }
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLOUT;
    pfd.revents = 0;
    int pr = poll(&pfd, 1, (int)(rem > 300000 ? 300000 : rem));
    if (pr < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (pr == 0) { *timed_out = 1; return -1; }
    int so_err = 0;
    socklen_t sl = (socklen_t)sizeof(so_err);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &sl) != 0 || so_err != 0) return -1;
    return 0;
  }
}

static Val *net_sock_req_c(int fd, cstr payload, uz plen, i64 deadline, cstr caller) {
  signal(SIGPIPE, SIG_IGN);
  uz sent = 0;
  while (sent < plen) {
    i64 rem = deadline - mono_now_ms();
    if (rem <= 0) { close(fd); RERR("%s: timeout", caller); }
    struct pollfd pfd;
    pfd.fd = fd; pfd.events = POLLOUT; pfd.revents = 0;
    int pr = poll(&pfd, 1, (int)(rem > 300000 ? 300000 : rem));
    if (pr < 0) { if (errno == EINTR) continue; close(fd); RERR("%s: send failed", caller); }
    if (pr == 0) { close(fd); RERR("%s: timeout", caller); }
    ssize_t w = send(fd, payload + sent, plen - sent, 0);
    if (w < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
      close(fd); RERR("%s: send failed", caller);
    }
    sent += (uz)w;
  }
  (void)shutdown(fd, SHUT_WR);

  SB(rb);
  char buf[8192];
  for (;;) {
    i64 rem = deadline - mono_now_ms();
    if (rem <= 0) { free(rb.data); close(fd); RERR("%s: timeout", caller); }
    struct pollfd pfd;
    pfd.fd = fd; pfd.events = POLLIN; pfd.revents = 0;
    int pr = poll(&pfd, 1, (int)(rem > 300000 ? 300000 : rem));
    if (pr < 0) { if (errno == EINTR) continue; free(rb.data); close(fd); RERR("%s: recv failed", caller); }
    if (pr == 0) { free(rb.data); close(fd); RERR("%s: timeout", caller); }
    ssize_t r = recv(fd, buf, sizeof(buf), 0);
    if (r < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
      free(rb.data); close(fd); RERR("%s: recv failed", caller);
    }
    if (r == 0) break;
    if (memchr(buf, '\0', (uz)r) != NULL) {
      free(rb.data); close(fd); RERR("%s: response contains NUL byte", caller);
    }
    if (rb.len + (uz)r > 4194304) {
      free(rb.data); close(fd); RERR("%s: response exceeded 4 MiB limit", caller);
    }
    sb_n(&rb, buf, (uz)r);
  }
  close(fd);
  return sb_to_val(&rb);
}

static cstr http_reason_c(int status) {
  switch (status) {
  case 200: return "OK";
  case 201: return "Created";
  case 204: return "No Content";
  case 301: return "Moved Permanently";
  case 302: return "Found";
  case 304: return "Not Modified";
  case 400: return "Bad Request";
  case 401: return "Unauthorized";
  case 403: return "Forbidden";
  case 404: return "Not Found";
  case 405: return "Method Not Allowed";
  case 412: return "Precondition Failed";
  case 413: return "Payload Too Large";
  case 429: return "Too Many Requests";
  case 500: return "Internal Server Error";
  case 501: return "Not Implemented";
  case 503: return "Service Unavailable";
  default: return (status >= 200 && status < 300) ? "OK" : "Error";
  }
}

static void http_send_all_c(int cfd, cstr data, uz len) {
  i64 dl = mono_now_ms() + 5000;
  uz off = 0;
  while (off < len) {
    i64 rem = dl - mono_now_ms();
    if (rem <= 0) break;
    struct pollfd pfd; pfd.fd = cfd; pfd.events = POLLOUT; pfd.revents = 0;
    int pr = poll(&pfd, 1, (int)rem);
    if (pr <= 0) { if (pr < 0 && errno == EINTR) continue; break; }
    ssize_t w = send(cfd, data + off, len - off, 0);
    if (w < 0) { if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue; break; }
    off += (uz)w;
  }
}

static void http_send_simple_c(int cfd, int status, cstr body) {
  cstr rsn = http_reason_c(status);
  uz blen = strlen(body);
  SB(sb);
  char head[256];
  snprintf(head, sizeof(head),
    "HTTP/1.1 %d %s\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
    status, rsn, blen);
  sb_s(&sb, head);
  sb_n(&sb, body, blen);
  http_send_all_c(cfd, sb.data, sb.len);
  free(sb.data);
}

static int http_recv_chunk_c(int cfd, char *buf, uz cap, i64 dl) {
  for (;;) {
    i64 rem = dl - mono_now_ms();
    if (rem <= 0) return -1;
    struct pollfd pfd; pfd.fd = cfd; pfd.events = POLLIN; pfd.revents = 0;
    int pr = poll(&pfd, 1, (int)rem);
    if (pr < 0) { if (errno == EINTR) continue; return -1; }
    if (pr == 0) return -1;
    ssize_t r = recv(cfd, buf, cap, 0);
    if (r < 0) { if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue; return -1; }
    return (int)r;
  }
}

static Val *http_read_req_c(int cfd, cstr remote_ip, int *err_status) {
  *err_status = 0;
  i64 dl = mono_now_ms() + 5000;
  SB(buf);
  char tmp[4096];
  uz hdr_end = 0, sep_len = 0;
  int found_end = 0;
  while (!found_end) {
    int r = http_recv_chunk_c(cfd, tmp, sizeof(tmp), dl);
    if (r == 0 && buf.len == 0) { free(buf.data); *err_status = -1; return NULL; }
    if (r <= 0) { free(buf.data); *err_status = 400; return NULL; }
    if (memchr(tmp, '\0', (uz)r) != NULL) { free(buf.data); *err_status = 400; return NULL; }
    sb_n(&buf, tmp, (uz)r);
    cstr p1 = strstr(buf.data, "\r\n\r\n");
    cstr p2 = strstr(buf.data, "\n\n");
    if (p1 && (!p2 || p1 < p2)) { hdr_end = (uz)(p1 - buf.data); sep_len = 4; found_end = 1; }
    else if (p2) { hdr_end = (uz)(p2 - buf.data); sep_len = 2; found_end = 1; }
    else if (buf.len > 65540) { free(buf.data); *err_status = 400; return NULL; }
  }
  if (hdr_end > 65536) { free(buf.data); *err_status = 400; return NULL; }

  /* Parse request line */
  uz pos = 0;
  uz le = 0;
  while (le < hdr_end && buf.data[le] != '\n') le++;
  uz le_clean = (le > 0 && buf.data[le - 1] == '\r') ? le - 1 : le;
  cstr sp1 = (cstr)memchr(buf.data, ' ', le_clean);
  if (!sp1 || sp1 == buf.data) { free(buf.data); *err_status = 400; return NULL; }
  uz mlen = (uz)(sp1 - buf.data);
  cstr tstart = sp1 + 1;
  uz trem = le_clean - mlen - 1;
  cstr sp2 = (cstr)memchr(tstart, ' ', trem);
  if (!sp2 || sp2 == tstart) { free(buf.data); *err_status = 400; return NULL; }
  uz tlen = (uz)(sp2 - tstart);
  cstr vstart = sp2 + 1;
  uz vlen = le_clean - (uz)(vstart - buf.data);
  if (vlen != 8 || memcmp(vstart, "HTTP/1.", 7) != 0 || (vstart[7] != '0' && vstart[7] != '1')) {
    free(buf.data); *err_status = 400; return NULL;
  }

  char *method = xstrdup_n(buf.data, mlen);
  char *target = xstrdup_n(tstart, tlen);
  cstr qm = strchr(target, '?');
  char *path_s = qm ? xstrdup_n(target, (uz)(qm - target)) : xstrdup(target);
  char *query_s = qm ? xstrdup(qm + 1) : xstrdup("");

  Val *hdrs = mkm();
  int has_cl = 0;
  uz cl_val = 0;
  pos = (le < hdr_end) ? le + 1 : hdr_end;
  while (pos < hdr_end) {
    uz nl = pos;
    while (nl < hdr_end && buf.data[nl] != '\n') nl++;
    uz cl = (nl > pos && buf.data[nl - 1] == '\r') ? nl - 1 : nl;
    if (cl > pos) {
      cstr col = (cstr)memchr(buf.data + pos, ':', cl - pos);
      if (!col) { free(method); free(target); free(path_s); free(query_s); free(buf.data); *err_status = 400; return NULL; }
      uz ks = pos, ke = (uz)(col - buf.data);
      while (ks < ke && (buf.data[ks] == ' ' || buf.data[ks] == '\t')) ks++;
      while (ke > ks && (buf.data[ke - 1] == ' ' || buf.data[ke - 1] == '\t')) ke--;
      if (ks == ke) { free(method); free(target); free(path_s); free(query_s); free(buf.data); *err_status = 400; return NULL; }
      char *hk = xstrdup_n(buf.data + ks, ke - ks);
      for (uz ki = 0; hk[ki]; ki++) if (hk[ki] >= 'A' && hk[ki] <= 'Z') hk[ki] = (char)(hk[ki] + 32);
      uz vs = (uz)(col - buf.data) + 1, ve = cl;
      while (vs < ve && (buf.data[vs] == ' ' || buf.data[vs] == '\t')) vs++;
      while (ve > vs && (buf.data[ve - 1] == ' ' || buf.data[ve - 1] == '\t')) ve--;
      char *hv = xstrdup_n(buf.data + vs, ve - vs);
      if (STREQ(hk, "transfer-encoding")) {
        free(hk); free(hv); free(method); free(target); free(path_s); free(query_s); free(buf.data);
        *err_status = 501; return NULL;
      }
      if (STREQ(hk, "content-length")) {
        if (has_cl || !*hv) {
          free(hk); free(hv); free(method); free(target); free(path_s); free(query_s); free(buf.data);
          *err_status = 400; return NULL;
        }
        for (uz di = 0; hv[di]; di++) {
          if (hv[di] < '0' || hv[di] > '9') {
            free(hk); free(hv); free(method); free(target); free(path_s); free(query_s); free(buf.data);
            *err_status = 400; return NULL;
          }
        }
        errno = 0;
        unsigned long long parsed = strtoull(hv, NULL, 10);
        if (errno != 0 || parsed > 4194304ULL) {
          free(hk); free(hv); free(method); free(target); free(path_s); free(query_s); free(buf.data);
          *err_status = 413; return NULL;
        }
        has_cl = 1;
        cl_val = (uz)parsed;
      }
      mputs(hdrs, hk, hv);
      free(hk); free(hv);
    }
    pos = (nl < hdr_end) ? nl + 1 : hdr_end;
  }

  SB(body);
  uz already = buf.len - (hdr_end + sep_len);
  if (has_cl && cl_val > 0) {
    uz take = already < cl_val ? already : cl_val;
    if (take > 0) sb_n(&body, buf.data + hdr_end + sep_len, take);
    while (body.len < cl_val) {
      uz need = cl_val - body.len;
      if (need > sizeof(tmp)) need = sizeof(tmp);
      int r = http_recv_chunk_c(cfd, tmp, need, dl);
      if (r <= 0) {
        free(body.data); free(method); free(target); free(path_s); free(query_s); free(buf.data);
        *err_status = 400; return NULL;
      }
      if (memchr(tmp, '\0', (uz)r) != NULL) {
        free(body.data); free(method); free(target); free(path_s); free(query_s); free(buf.data);
        *err_status = 400; return NULL;
      }
      sb_n(&body, tmp, (uz)r);
    }
  }
  free(buf.data);

  Val *req = mkm();
  mputs(req, "method", method);
  mputs(req, "path", path_s);
  mputs(req, "query", query_s);
  mputs(req, "target", target);
  mput(req, "headers", hdrs);
  mput(req, "body", sb_to_val(&body));
  mputs(req, "remote", remote_ip ? remote_ip : "");
  free(method); free(target); free(path_s); free(query_s);
  return req;
}

static int http_send_val_resp_c(int cfd, Val *rv, int *stop_out) {
  *stop_out = 0;
  int want_stop = 0;
  int status = 200;
  cstr body = "";
  uz blen = 0;
  Val *hm = NULL;

  if (rv->type == T_STR) {
    body = SS(rv); blen = SL(rv);
  } else if (rv->type == T_MAP) {
    int f = 0;
    Val *sv = mget(rv, "status", &f);
    if (f) {
      if (sv->type != T_INT || sv->u.i < 100 || sv->u.i > 599) return 0;
      status = (int)sv->u.i;
    }
    Val *bv = mget(rv, "body", &f);
    if (f) {
      if (bv->type != T_STR) return 0;
      body = SS(bv); blen = SL(bv);
    }
    Val *stv = mget(rv, "stop", &f);
    if (f && is_truthy(stv)) want_stop = 1;
    Val *hv = mget(rv, "headers", &f);
    if (f) {
      if (hv->type != T_MAP) return 0;
      hm = hv;
    }
  } else {
    return 0;
  }

  SB(hsb);
  char sline[128];
  snprintf(sline, sizeof(sline), "HTTP/1.1 %d %s\r\n", status, http_reason_c(status));
  sb_s(&hsb, sline);
  int has_ct = 0;
  if (hm) {
    for (uz hi = 0; hi < ML(hm); hi++) {
      cstr hk = MK(hm, hi);
      if (!is_http_token_c(hk, strlen(hk))) { free(hsb.data); return 0; }
      char *hvs = v2s(MV(hm, hi), 0);
      if (g_err || !hvs) { mcp_clear_err_c(); free(hvs); free(hsb.data); return 0; }
      if (strchr(hvs, '\r') || strchr(hvs, '\n')) { free(hvs); free(hsb.data); return 0; }
      if (!net_ascii_eq_ci_c(hk, "content-length") && !net_ascii_eq_ci_c(hk, "connection") && !net_ascii_eq_ci_c(hk, "transfer-encoding")) {
        if (net_ascii_eq_ci_c(hk, "content-type")) has_ct = 1;
        sb_s(&hsb, hk); sb_s(&hsb, ": "); sb_s(&hsb, hvs); sb_s(&hsb, "\r\n");
      }
      free(hvs);
    }
  }
  if (status == 204 || status == 304) {
    sb_s(&hsb, "Connection: close\r\n\r\n");
  } else {
    if (!has_ct) sb_s(&hsb, "Content-Type: text/plain; charset=utf-8\r\n");
    char clbuf[64];
    snprintf(clbuf, sizeof(clbuf), "Content-Length: %zu\r\nConnection: close\r\n\r\n", blen);
    sb_s(&hsb, clbuf);
    if (blen > 0) sb_n(&hsb, body, blen);
  }
  http_send_all_c(cfd, hsb.data, hsb.len);
  free(hsb.data);
  *stop_out = want_stop;
  return 1;
}
#endif

static Val *call_builtin_net_c(cstr name, Val **args, uz argc, Env *env) {
  /* ---- Pure-Core MCP Stdio Server ---- */
  FN("mcp/serve") {
    CHK_AC(1, 2);
    Val *opts = (argc == 2) ? args[1] : NULL;
    g_gc_inhibit--;
    Val *r = do_mcp_serve_c(args[0], opts, env);
    g_gc_inhibit++;
    return r;
  }

#if !defined(_WIN32)
  /* ---- Outbound Raw Sockets & DNS (cap: net) ---- */
  FN("net/dns") {
    if (!req1_cap(name, "net", args, argc, T_STR)) return V_NIL;
    if (!net_valid_host_c(A0S, A0SL)) RERR("net/dns: invalid host '%s'", A0S);
#if defined(__shivm__)
    {
      char dbuf[8192];
      int dn = shimu_sv_net_dns(A0S, dbuf, (int)sizeof(dbuf) - 1);
      if (dn <= 0) RERR("net/dns: failed to resolve '%s'", A0S);
      dbuf[dn] = '\0';
      Val *lst = mkl();
      char *p = dbuf;
      while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        if (*p) lpush(lst, mks(p));
        if (!nl) break;
        p = nl + 1;
      }
      return lst;
    }
#endif
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(A0S, NULL, &hints, &res) != 0 || !res) {
      if (res) freeaddrinfo(res);
      RERR("net/dns: failed to resolve '%s'", A0S);
    }
    uz cap = 8, cnt = 0;
    char **ips = (char **)xcalloc(cap, sizeof(char *));
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
      char ibuf[INET6_ADDRSTRLEN];
      cstr r = NULL;
      if (ai->ai_family == AF_INET) {
        r = inet_ntop(AF_INET, &((const struct sockaddr_in *)ai->ai_addr)->sin_addr, ibuf, sizeof(ibuf));
      } else if (ai->ai_family == AF_INET6) {
        r = inet_ntop(AF_INET6, &((const struct sockaddr_in6 *)ai->ai_addr)->sin6_addr, ibuf, sizeof(ibuf));
      }
      if (!r) continue;
      int dup = 0;
      for (uz k = 0; k < cnt; k++) { if (STREQ(ips[k], ibuf)) { dup = 1; break; } }
      if (dup) continue;
      if (cnt == cap) { cap *= 2; ips = (char **)xrealloc(ips, cap * sizeof(char *)); }
      ips[cnt++] = xstrdup(ibuf);
    }
    freeaddrinfo(res);
    if (cnt > 1) qsort(ips, cnt, sizeof(char *), net_cmp_cstr_q);
    Val *lst = mkl();
    for (uz k = 0; k < cnt; k++) { lpush(lst, mks(ips[k])); free(ips[k]); }
    free(ips);
    return lst;
  }

  FN("net/port-open?") {
    CHK_AC(2, 3);
    if (!require_cap("net")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_INT);
    if (!net_valid_host_c(A0S, A0SL)) RERR("net/port-open?: invalid host '%s'", A0S);
    if (A1I < 1 || A1I > 65535) RERR("net/port-open?: port must be 1..65535");
    i64 to_ms = 2000;
    if (argc == 3) {
      EXP_T(2, T_INT); to_ms = args[2]->u.i;
      if (to_ms < 1 || to_ms > 300000) RERR("net/port-open?: timeout_ms must be 1..300000");
    }
#if defined(__shivm__)
    {
      int r = shimu_sv_net_port_open(A0S, (int)A1I, (int)to_ms);
      return mk_bool(r == 1);
    }
#endif
    char pstr[16]; snprintf(pstr, sizeof(pstr), "%lld", A1I);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(A0S, pstr, &hints, &res) != 0 || !res) {
      if (res) freeaddrinfo(res);
      return V_FALSE;
    }
    i64 deadline = mono_now_ms() + to_ms;
    int opened = 0;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
      if (mono_now_ms() >= deadline) break;
      int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
      if (fd < 0) continue;
      int timed_out = 0;
      if (net_connect_nb_c(fd, ai->ai_addr, ai->ai_addrlen, deadline, &timed_out) == 0) {
        close(fd);
        opened = 1;
        break;
      }
      close(fd);
    }
    freeaddrinfo(res);
    return mk_bool(opened);
  }

  FN("net/tcp-req") {
    CHK_AC(3, 4);
    if (!require_cap("net")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_INT); EXP_T(2, T_STR);
    if (!net_valid_host_c(A0S, A0SL)) RERR("net/tcp-req: invalid host '%s'", A0S);
    if (A1I < 1 || A1I > 65535) RERR("net/tcp-req: port must be 1..65535");
    i64 to_ms = 5000;
    if (argc == 4) {
      EXP_T(3, T_INT); to_ms = args[3]->u.i;
      if (to_ms < 1 || to_ms > 300000) RERR("net/tcp-req: timeout_ms must be 1..300000");
    }
#if defined(__shivm__)
    {
      char *rb = NULL; size_t rl = 0;
      if (shimu_sv_net_tcp_req(A0S, (int)A1I, SS(args[2]), SL(args[2]), (int)to_ms, &rb, &rl) != 0)
        RERR("net/tcp-req: connect failed");
      Val *v = mk_str_n(rb ? rb : "", rl);
      free(rb);
      return v;
    }
#endif
    char pstr[16]; snprintf(pstr, sizeof(pstr), "%lld", A1I);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(A0S, pstr, &hints, &res) != 0 || !res) {
      if (res) freeaddrinfo(res);
      RERR("net/tcp-req: connect failed");
    }
    i64 deadline = mono_now_ms() + to_ms;
    int cfd = -1, any_to = 0;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
      if (mono_now_ms() >= deadline) { any_to = 1; break; }
      int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
      if (fd < 0) continue;
      int timed_out = 0;
      if (net_connect_nb_c(fd, ai->ai_addr, ai->ai_addrlen, deadline, &timed_out) == 0) {
        cfd = fd; break;
      }
      if (timed_out) any_to = 1;
      close(fd);
    }
    freeaddrinfo(res);
    if (cfd < 0) RERR("net/tcp-req: %s", any_to ? "timeout" : "connect failed");
    return net_sock_req_c(cfd, SS(args[2]), SL(args[2]), deadline, "net/tcp-req");
  }

  FN("net/unix-req") {
    CHK_AC(2, 3);
    if (!require_cap("net")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_STR);
    if (A0SL == 0) RERR("net/unix-req: empty socket path");
    struct sockaddr_un sun;
    if (A0SL >= sizeof(sun.sun_path)) RERR("net/unix-req: socket path too long");
    if (!require_fs_root_c(A0S, 1)) return V_NIL;
    i64 to_ms = 5000;
    if (argc == 3) {
      EXP_T(2, T_INT); to_ms = args[2]->u.i;
      if (to_ms < 1 || to_ms > 300000) RERR("net/unix-req: timeout_ms must be 1..300000");
    }
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) RERR("net/unix-req: socket failed");
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    memcpy(sun.sun_path, A0S, A0SL + 1);
    i64 deadline = mono_now_ms() + to_ms;
    int timed_out = 0;
    if (net_connect_nb_c(fd, (const struct sockaddr *)&sun, (socklen_t)sizeof(sun), deadline, &timed_out) != 0) {
      close(fd);
      RERR("net/unix-req: %s", timed_out ? "timeout" : "connect failed");
    }
    return net_sock_req_c(fd, A1S, A1SL, deadline, "net/unix-req");
  }

  /* ---- Inbound HTTP/1.1 Server (cap: net-listen) ---- */
  FN("http/serve") {
    CHK_AC(2, 2);
    if (!require_cap("net-listen")) return V_NIL;
    EXP_T(0, T_MAP);
    REQ_FN(1);
    if (g_http_serve_active) RERR("http/serve: nested http/serve not supported");

    cstr host = "127.0.0.1";
    i64 port = 0, max_req = 0, to_ms = 0;
    Val *on_listen = NULL;
    int f = 0;
    Val *hv = mget(args[0], "host", &f);
    if (f) {
      if (!expect_t("http/serve host", hv, T_STR)) return V_NIL;
      if (!net_valid_host_c(SS(hv), SL(hv))) RERR("http/serve: invalid host '%s'", SS(hv));
      host = SS(hv);
    }
    Val *pv = mget(args[0], "port", &f);
    if (f) {
      if (!expect_t("http/serve port", pv, T_INT)) return V_NIL;
      if (pv->u.i < 0 || pv->u.i > 65535) RERR("http/serve: port must be 0..65535");
      port = pv->u.i;
    }
    Val *mv = mget(args[0], "max_requests", &f);
    if (f) {
      if (!expect_t("http/serve max_requests", mv, T_INT)) return V_NIL;
      if (mv->u.i < 0 || mv->u.i > 1000000) RERR("http/serve: max_requests must be 0..1000000");
      max_req = mv->u.i;
    }
    Val *tv = mget(args[0], "timeout_ms", &f);
    if (f) {
      if (!expect_t("http/serve timeout_ms", tv, T_INT)) return V_NIL;
      if (tv->u.i < 0 || tv->u.i > 3600000) RERR("http/serve: timeout_ms must be 0..3600000");
      to_ms = tv->u.i;
    }
    Val *ov = mget(args[0], "on_listen", &f);
    if (f && ov->type != T_NIL) {
      if (!req_fn("http/serve", ov)) return V_NIL;
      on_listen = ov;
    }

    signal(SIGPIPE, SIG_IGN);
    char pstr[16]; snprintf(pstr, sizeof(pstr), "%lld", port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    if (getaddrinfo(host, pstr, &hints, &res) != 0 || !res) {
      if (res) freeaddrinfo(res);
      RERR("http/serve: bind failed for '%s:%lld'", host, port);
    }
    int lfd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
      int s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
      if (s < 0) continue;
      int yes = 1;
      (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
      if (bind(s, ai->ai_addr, ai->ai_addrlen) == 0 && listen(s, 64) == 0) {
        (void)fcntl(s, F_SETFD, FD_CLOEXEC);
        lfd = s; break;
      }
      close(s);
    }
    freeaddrinfo(res);
    if (lfd < 0) RERR("http/serve: bind failed for '%s:%lld'", host, port);

    i64 actual_port = port;
    struct sockaddr_storage baddr;
    socklen_t blen = (socklen_t)sizeof(baddr);
    if (getsockname(lfd, (struct sockaddr *)&baddr, &blen) == 0) {
      if (baddr.ss_family == AF_INET)
        actual_port = (i64)ntohs(((const struct sockaddr_in *)&baddr)->sin_port);
      else if (baddr.ss_family == AF_INET6)
        actual_port = (i64)ntohs(((const struct sockaddr_in6 *)&baddr)->sin6_port);
    }

    g_http_serve_active = 1;
    if (on_listen) {
      Val *im = mkm();
      mputs(im, "host", host);
      mputi(im, "port", actual_port);
      Val *oa[1] = { im };
      g_gc_inhibit--;
      callv(on_listen, oa, 1, env);
      g_gc_inhibit++;
      if (g_ctrl) rerr_stray_ctrl_c();
      if (g_err) {
        close(lfd);
        g_http_serve_active = 0;
        return V_NIL;
      }
    }

    i64 served = 0;
    for (;;) {
      if (g_sig_any) {
        dispatch_pending_signals_c(env);
        if (g_err) { close(lfd); g_http_serve_active = 0; return V_NIL; }
      }
      if (max_req > 0 && served >= max_req) break;
      if (to_ms > 0) {
        struct pollfd pfd; pfd.fd = lfd; pfd.events = POLLIN; pfd.revents = 0;
        int pr = poll(&pfd, 1, (int)to_ms);
        if (pr == 0) break;
        if (pr < 0) {
          if (errno == EINTR) {
            if (g_sig_any) {
              dispatch_pending_signals_c(env);
              if (g_err) { close(lfd); g_http_serve_active = 0; return V_NIL; }
            }
            continue;
          }
          break;
        }
      }
      struct sockaddr_storage caddr;
      socklen_t clen = (socklen_t)sizeof(caddr);
      int cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
      if (cfd < 0) {
        if (errno == EINTR) {
          if (g_sig_any) {
            dispatch_pending_signals_c(env);
            if (g_err) { close(lfd); g_http_serve_active = 0; return V_NIL; }
          }
          continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED || errno == EPROTO) {
          continue;
        }
        if (errno == EMFILE || errno == ENFILE) {
          struct timespec slp; slp.tv_sec = 0; slp.tv_nsec = 50000000L;
          nanosleep(&slp, NULL);
          continue;
        }
        break;
      }
      (void)fcntl(cfd, F_SETFD, FD_CLOEXEC);
      (void)net_set_nonblock_c(cfd);
      char rip[INET6_ADDRSTRLEN]; rip[0] = '\0';
      if (caddr.ss_family == AF_INET)
        inet_ntop(AF_INET, &((const struct sockaddr_in *)&caddr)->sin_addr, rip, sizeof(rip));
      else if (caddr.ss_family == AF_INET6)
        inet_ntop(AF_INET6, &((const struct sockaddr_in6 *)&caddr)->sin6_addr, rip, sizeof(rip));

      int err_st = 0;
      Val *req = http_read_req_c(cfd, rip, &err_st);
      int stop_now = 0;
      if (err_st == -1) {
        /* Zero-byte immediate EOF (e.g. net/port-open? health probe): ignore silently */
      } else if (err_st || !req) {
        int st = err_st ? err_st : 400;
        SB(eb); sb_s(&eb, http_reason_c(st)); sb_c(&eb, '\n');
        http_send_simple_c(cfd, st, eb.data);
        free(eb.data);
        served++;
      } else {
        Val *ha[1] = { req };
        mcp_clear_err_c();
        g_err_from_trap = 0;
        g_gc_inhibit--;
        Val *rv = callv(args[1], ha, 1, env);
        g_gc_inhibit++;
        if (g_ctrl) rerr_stray_ctrl_c();
        if (g_err) {
          if (g_err_from_trap) {
            g_err_from_trap = 0;
            close(cfd);
            close(lfd);
            g_http_serve_active = 0;
            return V_NIL;
          }
          mcp_clear_err_c();
          http_send_simple_c(cfd, 500, "internal server error\n");
        } else if (!http_send_val_resp_c(cfd, rv, &stop_now)) {
          http_send_simple_c(cfd, 500, "internal server error\n");
        }
        served++;
      }
      close(cfd);
      g_gc_inhibit--;
      gc_maybe_collect_c();
      g_gc_inhibit++;
      if (stop_now) break;
    }

    close(lfd);
    g_http_serve_active = 0;
    Val *out = mkm();
    mputi(out, "served", served);
    mputs(out, "host", host);
    mputi(out, "port", actual_port);
    return out;
  }
#endif

  return V_UNHANDLED;
}
