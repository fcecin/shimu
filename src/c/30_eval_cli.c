/* @doc-c-module C99 Evaluator, Macros & CLI | Tree-walking S-expression evaluator, lexical closures, AST macros, quasiquote, Markdown runner, and CLI flag/REPL entrypoint. */
/* ---- Evaluator ----------------------------------------------------------- */

static int bind_fn_params_c(Env *cenv, Val *params, Val **args, uz argc, cstr who) {
  uz pi = 0, ai = 0, pn = LL(params);
  while (pi < pn) {
    Val *psym = LI(params, pi);
    if (psym->u.str.len == 1 && psym->u.str.s[0] == '&') {
      pi++;
      if (pi >= pn) { rerr("fn: missing rest parameter name after &"); return 0; }
      Val *rsym = LI(params, pi);
      Val *rlist = mkl();
      while (ai < argc) lpush(rlist, args[ai++]);
      env_def_sym_c(cenv, rsym, rlist);
      pi++;
      break;
    }
    if (ai >= argc) {
      uz req = pn; int is_var = 0;
      for (uz k = pi; k < pn; k++) {
        if (STREQ(SS(LI(params, k)), "&")) { req = k; is_var = 1; break; }
      }
      if (is_var) { rerr("%s: arity mismatch (expected at least %zu args, got %zu)", who, req, argc); return 0; }
      rerr("%s: arity mismatch (expected %zu args, got %zu)", who, pn, argc);
      return 0;
    }
    env_def_sym_c(cenv, psym, args[ai++]);
    pi++;
  }
  if (ai < argc) { rerr("%s: too many arguments (got %zu)", who, argc); return 0; }
  return 1;
}

static Val *call_closure_body(Val *callee, Val **args, uz argc) {
  if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
  Val *params = callee->u.fn.params;
  Val *body = callee->u.fn.body;
  Env *cenv = env_new(callee->u.fn.env);
  if (!bind_fn_params_c(cenv, params, args, argc, "fn")) return V_NIL;
  int pushed = 0;
  if (g_call_depth < 1024) {
    g_call_stack[g_call_depth++] = callee->u.fn.name ? callee->u.fn.name : "<fn>";
    pushed = 1;
  }
  uz vm_fn = g_val_roots_len, em_fn = g_env_roots_len;
  gc_vroot_push(callee);
  gc_eroot_push(cenv);
  Val *res = V_NIL;
  g_eval_depth++;
  for (;;) {
    g_env_roots[em_fn] = cenv;
    int did_recur = 0;
    res = V_NIL;
    FOR(i, LL(body)) {
      res = eval_node(LI(body, i), cenv);
      if (g_err) { g_eval_depth--; if (pushed) g_call_depth--; g_val_roots_len = vm_fn; g_env_roots_len = em_fn; return V_NIL; }
      if (g_ctrl) {
        if (g_ctrl == CTRL_RETURN) {
          res = g_ctrl_val ? g_ctrl_val : V_NIL;
          g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
          break;
        }
        if (g_ctrl == CTRL_RECUR) {
          Val *rvals = g_ctrl_val;
          g_ctrl = CTRL_NONE; g_ctrl_line = 0;
          uz vm_rec = g_val_roots_len;
          gc_vroot_push(rvals);
          set_ctrl_val_c(V_NIL);
          Env *nenv = env_new(callee->u.fn.env);
          uz rargc = (rvals && rvals->type == T_LIST) ? LL(rvals) : (uz)0;
          Val **rargv = (rvals && rvals->type == T_LIST && rargc > 0) ? list_ensure_items_c(rvals)->u.list.items : NULL;
          int bok = bind_fn_params_c(nenv, params, rargv, rargc, "recur");
          g_val_roots_len = vm_rec;
          if (!bok) {
            g_eval_depth--; if (pushed) g_call_depth--; g_val_roots_len = vm_fn; g_env_roots_len = em_fn;
            return V_NIL;
          }
          cenv = nenv;
          g_env_roots[em_fn] = cenv;
          gc_maybe_collect_c();
          did_recur = 1;
          break;
        }
        rerr_stray_ctrl_c();
        g_eval_depth--; if (pushed) g_call_depth--; g_val_roots_len = vm_fn; g_env_roots_len = em_fn; return V_NIL;
      }
    }
    if (!did_recur) break;
  }
  g_eval_depth--;
  if (pushed) g_call_depth--;
  g_val_roots_len = vm_fn;
  g_env_roots_len = em_fn;
  return res;
}

typedef Val *(*BuiltinModFn)(cstr, Val **, uz, Env *);

static Val *call_builtin_cc_expert_c(cstr name, Val **args, uz argc, Env *env);

static const BuiltinModFn BUILTIN_MODS[] = {
  call_builtin_core,
  call_builtin_ext,
  call_builtin_codecs,
  call_builtin_power,
  call_builtin_batch4,
  call_builtin_batch5,
  call_builtin_os,
  call_builtin_archives,
  call_builtin_compute,
  call_builtin_polyglot,
  call_builtin_ui,
  call_builtin_net_c,
  call_builtin_async_c,
  call_builtin_crypto_io_c,
  call_builtin_game_audio,
  call_builtin_formats_c,
  call_builtin_cc_c,
  call_builtin_cc_expert_c,
  call_builtin_gfx_c
};
#define BUILTIN_MOD_COUNT (sizeof(BUILTIN_MODS) / sizeof(BUILTIN_MODS[0]))

static Val *call_builtin_prim(Val *prim, Val **args, uz argc, Env *env) {
  cstr name = SS(prim);
  g_gc_inhibit++;
  Val *res = V_UNHANDLED;
  if (prim->prim_id != PRIM_NONE) {
    res = call_builtin_fast(prim->prim_id, name, args, argc, env);
  } else {
    if (prim->mod_id > 0 && prim->mod_id <= BUILTIN_MOD_COUNT) {
      res = BUILTIN_MODS[prim->mod_id - 1](name, args, argc, env);
    }
    if (res == V_UNHANDLED) {
      for (uz m = 0; m < BUILTIN_MOD_COUNT; m++) {
        Val *r = BUILTIN_MODS[m](name, args, argc, env);
        if (r != V_UNHANDLED) {
          prim->mod_id = (u8)(m + 1);
          res = r;
          break;
        }
      }
    }
  }
  g_gc_inhibit--;
  if (res == V_UNHANDLED) RERR("unknown builtin: %s", name);
  return res;
}

static Val *callv_direct(Val *callee, Val **args, uz argc, Env *env) {
  if (callee->type == T_PRIM) {
    Val *r = call_builtin_prim(callee, args, argc, env);
    if (!g_err && g_trace_path) maybe_trace_effect_c(SS(callee), args, argc, r);
    return r;
  }
  if (callee->type == T_FN) return call_closure_body(callee, args, argc);
  RERR("attempt to call non-function value");
}

static Val *callv(Val *callee, Val **args, uz argc, Env *env) {
  uz vm = g_val_roots_len, em = g_env_roots_len;
  gc_vroot_push(callee);
  gc_eroot_push(env);
  FOR(i, argc) { val_retain(args[i]); gc_vroot_push(args[i]); }
  g_sh_ex += 2;
  g_eval_depth++;
  int tr = (callee->type == T_PRIM && g_trace_path != NULL);
  if (tr) g_eval_depth++;
  Val *r = callv_direct(callee, args, argc, env);
  if (tr) g_eval_depth--;
  g_eval_depth--;
  g_sh_ex -= 2;
  FOR(i, argc) val_release(args[i]);
  g_val_roots_len = vm;
  g_env_roots_len = em;
  return r;
}

static Val *qq_expand_d(Val *form, Env *env, int qd, uz depth) {
  CHK_STOP();
  if (depth > 512 || g_eval_depth + g_sh_ex >= 950) RERR("quasiquote: maximum nesting depth exceeded (limit: 512)");
  if (form->type != T_LIST || LL(form) == 0) return form;
  Val **items = list_ensure_items_c(form)->u.list.items;
  uz n = LL(form);
  if (items[0]->type == T_SYM) {
    cstr h = SS(items[0]);
    if (STREQ(h, "unquote")) {
      if (n != 2) RERR("unquote: expected 1 arg");
      if (qd == 1) return eval_node(items[1], env);
      g_eval_depth++;
      Val *inner = qq_expand_d(items[1], env, qd - 1, depth + 1);
      g_eval_depth--;
      CHK_STOP();
      Val *l = mkl();
      lpush(l, mk_sym("unquote"));
      lpush(l, inner);
      return l;
    }
    if (STREQ(h, "quasiquote")) {
      if (n != 2) RERR("quasiquote: expected 1 arg");
      g_eval_depth++;
      Val *inner = qq_expand_d(items[1], env, qd + 1, depth + 1);
      g_eval_depth--;
      CHK_STOP();
      Val *l = mkl();
      lpush(l, mk_sym("quasiquote"));
      lpush(l, inner);
      return l;
    }
    if (STREQ(h, "unquote-splicing")) {
      if (qd == 1) RERR("unquote-splicing: only valid inside quasiquoted list");
      if (n != 2) RERR("unquote-splicing: expected 1 arg");
      g_eval_depth++;
      Val *inner = qq_expand_d(items[1], env, qd - 1, depth + 1);
      g_eval_depth--;
      CHK_STOP();
      Val *l = mkl();
      lpush(l, mk_sym("unquote-splicing"));
      lpush(l, inner);
      return l;
    }
  }
  g_eval_depth++;
  uz vm_qq = g_val_roots_len;
  Val *out = mkl();
  gc_vroot_push(form);
  gc_vroot_push(out);
  FOR(i, n) {
    Val *el = items[i];
    if (qd == 1 && el->type == T_LIST && LL(el) > 0 &&
      LI(el, 0)->type == T_SYM &&
      STREQ(LI(el, 0)->u.str.s, "unquote-splicing")) {
      if (LL(el) != 2) { g_val_roots_len = vm_qq; g_eval_depth--; RERR("unquote-splicing: expected 1 arg"); }
      Val *spv = eval_node(LI(el, 1), env);
      if (g_err || g_ctrl) { g_val_roots_len = vm_qq; g_eval_depth--; return V_NIL; }
      if (!expect_t("unquote-splicing", spv, T_LIST)) { g_val_roots_len = vm_qq; g_eval_depth--; return V_NIL; }
      FOR(j, LL(spv)) lpush(out, LI(spv, j));
    } else {
      Val *ex = qq_expand_d(el, env, qd, depth + 1);
      if (g_err || g_ctrl) { g_val_roots_len = vm_qq; g_eval_depth--; return V_NIL; }
      lpush(out, ex);
    }
  }
  g_val_roots_len = vm_qq;
  g_eval_depth--;
  return out;
}

static Val *qq_expand(Val *form, Env *env, int qd) {
  return qq_expand_d(form, env, qd, 0);
}

static Val *macroexpand_form(Val *form, Env *env) {
  Val *cur = form;
  int steps = 0;
  uz vm_me = g_val_roots_len;
  gc_vroot_push(cur);
  g_eval_depth++;
  for (;;) {
    if (cur->type != T_LIST || LL(cur) == 0) break;
    Val *h = LI(cur, 0);
    if (h->type != T_SYM) break;
    int found = 0;
    Val *mv = env_get(env, SS(h), &found);
    if (!found || mv->type != T_MACRO) break;
    if (steps >= 200) { g_val_roots_len = vm_me; g_eval_depth--; RERR("macroexpand: expansion depth exceeded (limit: 200)"); }
    cur = call_closure_body(mv, list_ensure_items_c(cur)->u.list.items + 1, LL(cur) - 1);
    if (g_err) { g_val_roots_len = vm_me; g_eval_depth--; return V_NIL; }
    g_val_roots[vm_me] = cur;
    steps++;
  }
  g_val_roots_len = vm_me;
  g_eval_depth--;
  return cur;
}

static Val *eval_node_inner(Val *node, Env *env);

static Val *eval_node(Val *node, Env *env) {
  CHK_STOP();
  if (!g_sig_any) {
    ValType nt = node->type;
    if (nt != T_LIST && nt != T_SYM) {
      g_overwritable_last = NULL;
      return node;
    }
    if (nt == T_SYM) {
      int found = 0;
      Val *v = env_get_sym_c(env, node, &found);
      if (found) {
        g_overwritable_last = NULL;
        return v;
      }
    }
  }
  if (g_eval_depth >= 650 || g_eval_depth + g_sh_ex >= 940) RERR("eval nesting depth exceeded (limit: 650)");
  uz vm = g_val_roots_len, em = g_env_roots_len;
  gc_vroot_push(node);
  gc_eroot_push(env);
  if (g_sig_any) {
    Val *saved_ow = g_overwritable_last;
    g_overwritable_last = NULL;
    dispatch_pending_signals_c(env);
    if (g_err || g_ctrl) { g_val_roots_len = vm; g_env_roots_len = em; return V_NIL; }
    g_overwritable_last = saved_ow;
  }
  u32 prev_line = g_cur_line;
  if (node && node->line > 0) g_cur_line = node->line;
  g_eval_depth++;
  Val *r = eval_node_inner(node, env);
  g_eval_depth--;
  g_val_roots_len = vm;
  g_env_roots_len = em;
  g_cur_line = prev_line;
  return r;
}

static int lev_sym_c(cstr a, uz m, cstr b, uz n) {
  int prev[52], curr[52];
  for (uz j = 0; j <= n; j++) prev[j] = (int)j;
  for (uz i = 1; i <= m; i++) {
    curr[0] = (int)i;
    for (uz j = 1; j <= n; j++) {
      int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
      int best = prev[j] + 1;
      if (curr[j - 1] + 1 < best) best = curr[j - 1] + 1;
      if (prev[j - 1] + cost < best) best = prev[j - 1] + cost;
      curr[j] = best;
    }
    memcpy(prev, curr, (n + 1) * sizeof(int));
  }
  return prev[n];
}

static void rerr_unbound_c(Env *env, cstr name) {
  uz nlen = strlen(name);
  if (nlen < 2) { rerr("unbound symbol: %s", name); return; }
  int max_d = (nlen <= 4) ? 1 : 2;
  cstr best_n[3] = {NULL, NULL, NULL};
  int best_s[3] = {99, 99, 99};
  int nb = 0;
  for (Env *e = env; e; e = e->parent) {
    FOR(i, e->len) {
      cstr cand = e->keys[i];
      if (!cand || STREQ(cand, name)) continue;
      int dup = 0;
      for (int k = 0; k < nb; k++) if (STREQ(best_n[k], cand)) { dup = 1; break; }
      if (dup) continue;
      uz clen = strlen(cand);
      int sc = 99;
      if (clen > nlen && cand[clen - nlen - 1] == '/' && memcmp(cand + clen - nlen, name, nlen) == 0) {
        sc = 0;
      } else if (nlen > clen && name[nlen - clen - 1] == '/' && memcmp(name + nlen - clen, cand, clen) == 0) {
        sc = 0;
      } else if (nlen <= 48 && clen <= 48) {
        uz diff = (nlen > clen) ? (nlen - clen) : (clen - nlen);
        if ((int)diff <= max_d) {
          int d = lev_sym_c(name, nlen, cand, clen);
          if (d <= max_d) sc = d;
        }
      }
      if (sc <= max_d) {
        int pos = nb;
        for (int k = 0; k < nb; k++) {
          if (sc < best_s[k] || (sc == best_s[k] && strcmp(cand, best_n[k]) < 0)) { pos = k; break; }
        }
        if (pos < 3) {
          if (nb < 3) nb++;
          for (int k = nb - 1; k > pos; k--) { best_s[k] = best_s[k - 1]; best_n[k] = best_n[k - 1]; }
          best_s[pos] = sc; best_n[pos] = cand;
        }
      }
    }
  }
  if (nb == 0) { rerr("unbound symbol: %s", name); return; }
  SB(msg);
  sb_s(&msg, "unbound symbol: "); sb_s(&msg, name); sb_s(&msg, " (did you mean: ");
  for (int k = 0; k < nb; k++) {
    if (k > 0) sb_s(&msg, ", ");
    sb_s(&msg, best_n[k]);
  }
  sb_s(&msg, "?)");
  rerr("%s", msg.data);
  free(msg.data);
}

static Val *eval_node_inner(Val *node, Env *env) {
  Val *ow_last = g_overwritable_last;
  g_overwritable_last = NULL;
  CHK_STOP();
  switch (node->type) {
    case T_NIL: case T_BOOL: case T_INT: case T_STR: case T_MAP: case T_FN: case T_PRIM: case T_MACRO:
      return node;
    case T_SYM: {
      int found = 0;
      Val *v = env_get_sym_c(env, node, &found);
      if (!found) { rerr_unbound_c(env, SS(node)); return V_NIL; }
      return v;
    }
    case T_LIST: {
      uz n = LL(node);
      if (n == 0) return node;
      Val **items = list_ensure_items_c(node)->u.list.items;
      if (items[0]->type == T_SYM && items[0]->kw_id != KW_NONE) {
        cstr h = SS(items[0]);
        switch (items[0]->kw_id) {
          case KW_QUOTE:
            if (n != 2) RERR("quote: expected 1 arg");
            return items[1];
          case KW_QUASIQUOTE: {
            if (n != 2) RERR("quasiquote: expected 1 arg");
            g_eval_depth++;
            Val *r = qq_expand(items[1], env, 1);
            g_eval_depth--;
            return r;
          }
          case KW_UNQUOTE:
          case KW_UNQUOTE_SPLICING:
            RERR("%s: not inside quasiquote", h);
          case KW_DEFINED_P: {
            if (n != 2 || items[1]->type != T_SYM) RERR("defined?: expected (defined? sym)");
            int found = 0;
            env_get(env, SS(items[1]), &found);
            return mk_bool(found);
          }
          case KW_BREAK: {
            if (n > 2) RERR("break: expected (break [val])");
            Val *bv = (n == 2) ? eval_node(items[1], env) : V_NIL;
            CHK_STOP();
            g_ctrl = CTRL_BREAK;
            g_ctrl_line = g_cur_line;
            set_ctrl_val_c(bv);
            return V_NIL;
          }
          case KW_CONTINUE:
            if (n != 1) RERR("continue: expected (continue)");
            g_ctrl = CTRL_CONTINUE;
            g_ctrl_line = g_cur_line;
            set_ctrl_val_c(V_NIL);
            return V_NIL;
          case KW_RETURN: {
            if (n > 2) RERR("return: expected (return [val])");
            Val *rv = (n == 2) ? eval_node(items[1], env) : V_NIL;
            CHK_STOP();
            g_ctrl = CTRL_RETURN;
            g_ctrl_line = g_cur_line;
            set_ctrl_val_c(rv);
            return V_NIL;
          }
          case KW_RECUR: {
            Val *rvals = mkl();
            uz vm_rc = g_val_roots_len;
            gc_vroot_push(rvals);
            for (uz i = 1; i < n; i++) {
              Val *v = eval_node(items[i], env);
              if (g_err || g_ctrl) { g_val_roots_len = vm_rc; return V_NIL; }
              lpush(rvals, v);
            }
            g_val_roots_len = vm_rc;
            g_ctrl = CTRL_RECUR;
            g_ctrl_line = g_cur_line;
            set_ctrl_val_c(rvals);
            return V_NIL;
          }
          case KW_WHEN:
          case KW_UNLESS: {
            if (n < 2) RERR("%s: expected (%s cond body...)", h, h);
            Val *c = eval_node(items[1], env);
            CHK_STOP();
            int run = (items[0]->kw_id == KW_WHEN) ? is_truthy(c) : !is_truthy(c);
            Val *r = V_NIL;
            if (run) {
              for (uz i = 2; i < n; i++) {
                r = eval_node(items[i], env);
                CHK_STOP();
              }
            }
            return r;
          }
          case KW_IF_LET: {
            if (n < 3 || n > 4) RERR("if-let: expected (if-let (sym expr) then [else])");
            if (!expect_t("if-let", items[1], T_LIST)) return V_NIL;
            if (LL(items[1]) != 2) RERR("if-let: binding must be (sym expr)");
            Val *sym = LI(items[1], 0);
            if (!expect_t("if-let", sym, T_SYM)) return V_NIL;
            Val *v = eval_node(LI(items[1], 1), env);
            CHK_STOP();
            if (is_truthy(v)) {
              Env *ne = env_new(env);
              env_def(ne, SS(sym), v);
              return eval_node(items[2], ne);
            }
            return n == 4 ? eval_node(items[3], env) : V_NIL;
          }
          case KW_WHEN_LET: {
            if (n < 2) RERR("when-let: expected (when-let (sym expr) body...)");
            if (!expect_t("when-let", items[1], T_LIST)) return V_NIL;
            if (LL(items[1]) != 2) RERR("when-let: binding must be (sym expr)");
            Val *sym = LI(items[1], 0);
            if (!expect_t("when-let", sym, T_SYM)) return V_NIL;
            Val *v = eval_node(LI(items[1], 1), env);
            CHK_STOP();
            if (!is_truthy(v)) return V_NIL;
            Env *ne = env_new(env);
            env_def(ne, SS(sym), v);
            uz em_wl = g_env_roots_len;
            gc_eroot_push(ne);
            Val *r = V_NIL;
            for (uz i = 2; i < n; i++) {
              r = eval_node(items[i], ne);
              if (g_err || g_ctrl) { g_env_roots_len = em_wl; return V_NIL; }
            }
            g_env_roots_len = em_wl;
            return r;
          }
          case KW_CASE: {
            if (n < 2) RERR("case: expected (case expr (val body...) ... [(else body...)])");
            Val *val = eval_node(items[1], env);
            CHK_STOP();
            val_retain(val);
            uz vm_cs = g_val_roots_len;
            gc_vroot_push(val);
            for (uz i = 2; i < n; i++) {
              Val *cl = items[i];
              if (cl->type != T_LIST || LL(cl) < 2) {
                val_release(val); g_val_roots_len = vm_cs;
                RERR("case: clause must be (datum expr...)");
              }
              Val *dat = LI(cl, 0);
              int matched = (dat->type == T_SYM && STREQ(SS(dat), "else")) || veq(val, dat);
              if (g_err) { val_release(val); g_val_roots_len = vm_cs; return V_NIL; }
              if (matched) {
                val_release(val); g_val_roots_len = vm_cs;
                Val *r = V_NIL;
                for (uz j = 1; j < LL(cl); j++) {
                  r = eval_node(LI(cl, j), env);
                  CHK_STOP();
                }
                return r;
              }
            }
            val_release(val); g_val_roots_len = vm_cs;
            return V_NIL;
          }
          case KW_THREAD_FIRST:
          case KW_THREAD_LAST: {
            if (n < 2) RERR("%s: expected (%s expr step...)", h, h);
            if (node->u.list.lowered) return eval_node(node->u.list.lowered, env);
            int first_pos = (items[0]->kw_id == KW_THREAD_FIRST);
            Val *acc = items[1];
            for (uz i = 2; i < n; i++) {
              Val *step = items[i];
              Val *nl = mkl();
              nl->line = step->line ? step->line : node->line;
              if (step->type == T_LIST) {
                if (LL(step) == 0) RERR("%s: empty step list", h);
                lpush(nl, LI(step, 0));
                if (first_pos) {
                  lpush(nl, acc);
                  for (uz j = 1; j < LL(step); j++) lpush(nl, LI(step, j));
                } else {
                  for (uz j = 1; j < LL(step); j++) lpush(nl, LI(step, j));
                  lpush(nl, acc);
                }
              } else {
                lpush(nl, step);
                lpush(nl, acc);
              }
              acc = nl;
            }
            if (node->flags & VF_AST) node->u.list.lowered = acc;
            return eval_node(acc, env);
          }
          case KW_DEF: {
            if (n != 3 || items[1]->type != T_SYM) RERR("def: expected (def sym expr)");
            Val *v = eval_node(items[2], env);
            CHK_STOP();
            env_def_sym_c(env, items[1], v);
            return v;
          }
          case KW_SET: {
            if (n != 3 || items[1]->type != T_SYM) RERR("set!: expected (set! sym expr)");
            cstr xname = SS(items[1]);
            Val *rhs = items[2];
            if (rhs->type == T_LIST && LL(rhs) >= 3) {
              Val **ritems = list_ensure_items_c(rhs)->u.list.items;
              uz rn = LL(rhs);
              if (ritems[0]->type == T_SYM && ritems[0]->kw_id == KW_NONE && ritems[1]->type == T_SYM && ritems[1]->u.str.s == xname) {
                cstr r0 = SS(ritems[0]);
                char c0 = r0[0];
                if (c0 == 'p' || c0 == 'a' || c0 == 'd' || c0 == 's' || c0 == 'l') {
                  int opf = 0;
                  Val *opv = env_get_sym_c(env, ritems[0], &opf);
                  u8 pid = (opf && opv->type == T_PRIM) ? opv->prim_id : PRIM_NONE;
                  int cow_op = (pid == PRIM_PUSH) ||
                               (pid == PRIM_LIST_SET && rn == 4) ||
                               (pid == PRIM_ASSOC && rn >= 4 && (rn % 2 == 0)) ||
                               (pid == PRIM_DISSOC && rn == 3) ||
                               (pid == PRIM_STR);
                  Env *slot_env = NULL; uz slot_idx = 0;
                  if (cow_op && env_find_slot_interned(env, xname, items[1]->u.str.hash, &slot_env, &slot_idx)) {
                    Val *old = slot_env->vals[slot_idx];
                    int type_ok = ((pid == PRIM_PUSH || pid == PRIM_LIST_SET) && old->type == T_LIST) ||
                                  ((pid == PRIM_ASSOC || pid == PRIM_DISSOC) && old->type == T_MAP) ||
                                  (pid == PRIM_STR && old->type == T_STR);
                    if (type_ok && !(old->flags & (VF_IMMORTAL | VF_AST))) {
                      uz vm_sw = g_val_roots_len;
                      val_retain(old);
                      gc_vroot_push(old);
                      gc_vroot_push(opv);
                      uz ac = rn - 2;
                      Val *sargs[16];
                      Val **cargs = (ac <= 16) ? sargs : (Val **)malloc(ac * sizeof(Val *));
                      if (!cargs) abort();
                      uz evaled = 0;
                      for (; evaled < ac; evaled++) {
                        cargs[evaled] = eval_node(ritems[evaled + 2], env);
                        if (g_err || g_ctrl) break;
                        val_retain(cargs[evaled]);
                        gc_vroot_push(cargs[evaled]);
                      }
                      if (g_err || g_ctrl) {
                        FOR(j, evaled) val_release(cargs[j]);
                        if (cargs != sargs) free(cargs);
                        val_release(old);
                        g_val_roots_len = vm_sw;
                        return V_NIL;
                      }
                      int self_alias = 0;
                      FOR(j, ac) if (cargs[j] == old) { self_alias = 1; break; }
                      u32 want_rc = (ow_last && old == ow_last) ? 3u : 2u;
                      Env *cur_se = NULL; uz cur_si = 0;
                      int same_slot = (env_find_slot_interned(env, xname, items[1]->u.str.hash, &cur_se, &cur_si) &&
                                       cur_se == slot_env && cur_si == slot_idx &&
                                       slot_env->vals[slot_idx] == old);
                      u32 prev_l = g_cur_line;
                      if (rhs->line > 0) g_cur_line = rhs->line;
                      if (same_slot && old->rc == want_rc && !self_alias) {
                        if (pid == PRIM_PUSH) {
                          old->u.list.lowered = NULL;
                          FOR(j, ac) lpush(old, cargs[j]);
                        } else if (pid == PRIM_LIST_SET) {
                          if (!expect_t("list/set", cargs[0], T_INT)) {
                            /* g_err set */
                          } else {
                            uz ln = LL(old);
                            i64 idx = cargs[0]->u.i;
                            if (idx < 0) idx += (i64)ln;
                            if (idx < 0 || (u64)idx >= ln) {
                              rerr("list/set: index out of bounds");
                            } else {
                              old->u.list.lowered = NULL;
                              Val *nv = cargs[1];
                              if (old->u.list.raw_bytes) {
                                if (nv->type == T_INT && nv->u.i >= 0 && nv->u.i <= 255) {
                                  old->u.list.raw_bytes[(uz)idx] = (u8)nv->u.i;
                                } else {
                                  list_ensure_items_c(old);
                                  val_retain(nv);
                                  val_release(old->u.list.items[(uz)idx]);
                                  old->u.list.items[(uz)idx] = nv;
                                }
                              } else {
                                val_retain(nv);
                                val_release(old->u.list.items[(uz)idx]);
                                old->u.list.items[(uz)idx] = nv;
                              }
                            }
                          }
                        } else if (pid == PRIM_ASSOC) {
                          uz npairs = ac / 2;
                          cstr sk[8]; char *sown[8];
                          cstr *ks = (npairs <= 8) ? sk : (cstr *)malloc(npairs * sizeof(cstr));
                          char **owns = (npairs <= 8) ? sown : (char **)malloc(npairs * sizeof(char *));
                          if (!ks || !owns) abort();
                          uz kdone = 0;
                          for (; kdone < npairs; kdone++) {
                            owns[kdone] = NULL;
                            ks[kdone] = val_as_key_c(cargs[kdone * 2], &owns[kdone]);
                            if (g_err) { free(owns[kdone]); break; }
                          }
                          if (!g_err) {
                            FOR(ki, npairs) mput(old, ks[ki], cargs[ki * 2 + 1]);
                          }
                          FOR(ki, kdone) free(owns[ki]);
                          if (ks != sk) free(ks);
                          if (owns != sown) free(owns);
                        } else if (pid == PRIM_DISSOC) {
                          char *owned = NULL;
                          cstr k = val_as_key_c(cargs[0], &owned);
                          if (!g_err) mdel_inplace_c(old, k);
                          free(owned);
                        } else {
                          int all_s = 1;
                          FOR(j, ac) if (cargs[j]->type != T_STR) { all_s = 0; break; }
                          if (all_s) {
                            FOR(j, ac) str_append_inplace_c(old, SS(cargs[j]), SL(cargs[j]));
                          } else {
                            SB(tsb);
                            int ok = 1;
                            FOR(j, ac) {
                              if (!val_to_sb(cargs[j], 0, &tsb)) { ok = 0; break; }
                            }
                            if (ok) str_append_inplace_c(old, tsb.data, tsb.len);
                            free(tsb.data);
                          }
                        }
                        g_cur_line = prev_l;
                        FOR(j, ac) val_release(cargs[j]);
                        if (cargs != sargs) free(cargs);
                        val_release(old);
                        g_val_roots_len = vm_sw;
                        if (g_err) return V_NIL;
                        return old;
                      }
                      /* Fallback preserving exact left-to-right semantics when aliased or rebound */
                      Val *sfull[17];
                      Val **full = (ac + 1 <= 17) ? sfull : (Val **)malloc((ac + 1) * sizeof(Val *));
                      if (!full) abort();
                      full[0] = old;
                      FOR(j, ac) full[j + 1] = cargs[j];
                      Val *res = call_builtin_fast(pid, SS(opv), full, ac + 1, env);
                      g_cur_line = prev_l;
                      if (full != sfull) free(full);
                      FOR(j, ac) val_release(cargs[j]);
                      if (cargs != sargs) free(cargs);
                      val_release(old);
                      g_val_roots_len = vm_sw;
                      CHK_STOP();
                      if (!env_set_sym_c(env, items[1], res)) RERR("set!: unbound symbol '%s'", xname);
                      return res;
                    }
                  }
                }
              }
            }
            Val *v = eval_node(items[2], env);
            CHK_STOP();
            if (!env_set_sym_c(env, items[1], v))
              RERR("set!: unbound symbol '%s'", xname);
            return v;
          }
          case KW_IF: {
            if (n < 3 || n > 4) RERR("if: expected (if cond then [else])");
            Val *c = eval_node(items[1], env);
            CHK_STOP();
            if (is_truthy(c)) return eval_node(items[2], env);
            if (n == 4) return eval_node(items[3], env);
            return V_NIL;
          }
          case KW_COND: {
            for (uz i = 1; i < n; i++) {
              Val *cl = items[i];
              if (cl->type != T_LIST || LL(cl) < 2)
                RERR("cond: clause must be (test expr...)");
              Val *test = LI(cl, 0);
              int matched = 0;
              if (test->type == T_SYM && STREQ(SS(test), "else")) {
                matched = 1;
              } else {
                Val *tv = eval_node(test, env);
                CHK_STOP();
                matched = is_truthy(tv);
              }
              if (matched) {
                Val *r = V_NIL;
                for (uz j = 1; j < LL(cl); j++) {
                  r = eval_node(LI(cl, j), env);
                  CHK_STOP();
                }
                return r;
              }
            }
            return V_NIL;
          }
          case KW_DO: {
            Val *r = V_NIL;
            for (uz i = 1; i < n; i++) {
              r = eval_node(items[i], env);
              CHK_STOP();
            }
            return r;
          }
          case KW_LET: {
            if (n < 2 || items[1]->type != T_LIST) RERR("let: expected (let ((k v) ...) body...)");
            Env *lenv = env_new(env);
            uz em_lt = g_env_roots_len;
            gc_eroot_push(lenv);
            Val *binds = items[1];
            FOR(i, LL(binds)) {
              Val *pair = LI(binds, i);
              if (pair->type != T_LIST || LL(pair) != 2 || LI(pair, 0)->type != T_SYM) {
                g_env_roots_len = em_lt;
                RERR("let: binding must be (sym expr)");
              }
              Val *v = eval_node(LI(pair, 1), lenv);
              if (g_err || g_ctrl) { g_env_roots_len = em_lt; return V_NIL; }
              env_def(lenv, LI(pair, 0)->u.str.s, v);
            }
            Val *r = V_NIL;
            for (uz i = 2; i < n; i++) {
              r = eval_node(items[i], lenv);
              if (g_err || g_ctrl) { g_env_roots_len = em_lt; return V_NIL; }
            }
            g_env_roots_len = em_lt;
            return r;
          }
          case KW_WHILE: {
            if (n < 2) RERR("while: expected (while cond body...)");
            Val *last = V_NIL;
            uz vm_wh = g_val_roots_len;
            gc_vroot_push(V_NIL);
            for (;;) {
              gc_maybe_collect_c();
              Val *c = eval_node(items[1], env);
              if (g_err) { val_release(last); g_val_roots_len = vm_wh; return V_NIL; }
              if (g_ctrl) {
                if (g_ctrl == CTRL_BREAK) {
                  Val *bv = g_ctrl_val ? g_ctrl_val : V_NIL;
                  g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
                  val_release(last); g_val_roots_len = vm_wh; return bv;
                }
                if (g_ctrl == CTRL_CONTINUE) { g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL); continue; }
                val_release(last); g_val_roots_len = vm_wh; return V_NIL;
              }
              if (!is_truthy(c)) break;
              for (uz i = 2; i < n; i++) {
                Val *stmt = items[i];
                if (stmt->type == T_LIST && LL(stmt) == 3 && LI(stmt, 0)->type == T_SYM && LI(stmt, 0)->kw_id == KW_SET)
                  g_overwritable_last = last;
                Val *v = eval_node(stmt, env);
                g_overwritable_last = NULL;
                if (g_err) { val_release(last); g_val_roots_len = vm_wh; return V_NIL; }
                if (g_ctrl) {
                  if (g_ctrl == CTRL_BREAK) {
                    Val *bv = g_ctrl_val ? g_ctrl_val : V_NIL;
                    g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
                    val_release(last); g_val_roots_len = vm_wh; return bv;
                  }
                  if (g_ctrl == CTRL_CONTINUE) { g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL); break; }
                  val_release(last); g_val_roots_len = vm_wh; return V_NIL;
                }
                val_retain(v); val_release(last);
                last = v; g_val_roots[vm_wh] = last;
              }
            }
            val_release(last); g_val_roots_len = vm_wh;
            return last;
          }
          case KW_FOR: {
            if (n < 2 || items[1]->type != T_LIST || LL(items[1]) != 2 || LI(items[1], 0)->type != T_SYM)
              RERR("for: expected (for (sym seq) body...)");
            Val *var_sym = LI(items[1], 0);
            Val *seq_expr = LI(items[1], 1);
            /* Zero-allocation fast path for (for (sym (range ...)) body...) when range is not shadowed */
            if (seq_expr->type == T_LIST && (LL(seq_expr) == 2 || LL(seq_expr) == 3) &&
                LI(seq_expr, 0)->type == T_SYM && LI(seq_expr, 0)->kw_id == KW_NONE && !g_trace_path) {
              int rf = 0;
              Val *rfn = env_get_sym_c(env, LI(seq_expr, 0), &rf);
              if (rf && rfn->type == T_PRIM && rfn->prim_id == PRIM_RANGE) {
                uz rlen = LL(seq_expr);
                Val *ra0 = eval_node(LI(seq_expr, 1), env);
                CHK_STOP();
                if (!expect_t("range", ra0, T_INT)) return V_NIL;
                i64 st = 0, en = ra0->u.i;
                if (rlen == 3) {
                  uz vm_ra = g_val_roots_len;
                  gc_vroot_push(ra0);
                  Val *ra1 = eval_node(LI(seq_expr, 2), env);
                  g_val_roots_len = vm_ra;
                  CHK_STOP();
                  if (!expect_t("range", ra1, T_INT)) return V_NIL;
                  st = ra0->u.i; en = ra1->u.i;
                }
                if (en > st && ((u64)en - (u64)st) > 1000000ULL)
                  RERR("range: length exceeds limit (1000000)");
                uz vm_fr = g_val_roots_len, em_fr = g_env_roots_len;
                uz lslot = g_val_roots_len;
                gc_vroot_push(V_NIL);
                gc_eroot_push(NULL);
                Val *last = V_NIL;
                for (i64 ri = st; ri < en; ri++) {
                  g_env_roots[em_fr] = NULL;
                  gc_maybe_collect_c();
                  Env *fenv = env_new(env);
                  env_def_sym_c(fenv, var_sym, mki(ri));
                  g_env_roots[em_fr] = fenv;
                  for (uz i = 2; i < n; i++) {
                    Val *stmt = items[i];
                    if (stmt->type == T_LIST && LL(stmt) == 3 && LI(stmt, 0)->type == T_SYM && LI(stmt, 0)->kw_id == KW_SET)
                      g_overwritable_last = last;
                    Val *v = eval_node(stmt, fenv);
                    g_overwritable_last = NULL;
                    if (g_err) { val_release(last); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return V_NIL; }
                    if (g_ctrl) {
                      if (g_ctrl == CTRL_BREAK) {
                        Val *bv = g_ctrl_val ? g_ctrl_val : V_NIL;
                        g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
                        val_release(last); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return bv;
                      }
                      if (g_ctrl == CTRL_CONTINUE) { g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL); break; }
                      val_release(last); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return V_NIL;
                    }
                    val_retain(v); val_release(last);
                    last = v; g_val_roots[lslot] = last;
                  }
                }
                val_release(last);
                g_val_roots_len = vm_fr; g_env_roots_len = em_fr;
                return last;
              }
            }
            Val *seq = eval_node(seq_expr, env);
            CHK_STOP();
            if (!expect_t("for", seq, T_LIST)) return V_NIL;
            val_retain(seq);
            uz vm_fr = g_val_roots_len, em_fr = g_env_roots_len;
            gc_vroot_push(seq);
            uz lslot = g_val_roots_len;
            gc_vroot_push(V_NIL);
            gc_eroot_push(NULL);
            Val *last = V_NIL;
            FOR(k, LL(seq)) {
              g_env_roots[em_fr] = NULL;
              gc_maybe_collect_c();
              Env *fenv = env_new(env);
              env_def_sym_c(fenv, var_sym, LI(seq, k));
              g_env_roots[em_fr] = fenv;
              for (uz i = 2; i < n; i++) {
                Val *stmt = items[i];
                if (stmt->type == T_LIST && LL(stmt) == 3 && LI(stmt, 0)->type == T_SYM && LI(stmt, 0)->kw_id == KW_SET)
                  g_overwritable_last = last;
                Val *v = eval_node(stmt, fenv);
                g_overwritable_last = NULL;
                if (g_err) { val_release(last); val_release(seq); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return V_NIL; }
                if (g_ctrl) {
                  if (g_ctrl == CTRL_BREAK) {
                    Val *bv = g_ctrl_val ? g_ctrl_val : V_NIL;
                    g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
                    val_release(last); val_release(seq); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return bv;
                  }
                  if (g_ctrl == CTRL_CONTINUE) { g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL); break; }
                  val_release(last); val_release(seq); g_val_roots_len = vm_fr; g_env_roots_len = em_fr; return V_NIL;
                }
                val_retain(v); val_release(last);
                last = v; g_val_roots[lslot] = last;
              }
            }
            val_release(last); val_release(seq);
            g_val_roots_len = vm_fr; g_env_roots_len = em_fr;
            return last;
          }
          case KW_LOOP: {
            if (n < 2 || items[1]->type != T_LIST) RERR("loop: expected (loop ((k v) ...) body...)");
            Val *binds = items[1];
            uz nb = LL(binds);
            Env *lenv = env_new(env);
            uz em_lp = g_env_roots_len;
            gc_eroot_push(lenv);
            FOR(i, nb) {
              Val *pair = LI(binds, i);
              if (pair->type != T_LIST || LL(pair) != 2 || LI(pair, 0)->type != T_SYM) {
                g_env_roots_len = em_lp;
                RERR("loop: binding must be (sym expr)");
              }
              Val *v = eval_node(LI(pair, 1), lenv);
              if (g_err || g_ctrl) { g_env_roots_len = em_lp; return V_NIL; }
              env_def(lenv, SS(LI(pair, 0)), v);
            }
            for (;;) {
              g_env_roots[em_lp] = lenv;
              gc_maybe_collect_c();
              Val *last = V_NIL;
              int did_recur = 0;
              for (uz i = 2; i < n; i++) {
                Val *v = eval_node(items[i], lenv);
                if (g_err) { g_env_roots_len = em_lp; return V_NIL; }
                if (g_ctrl) {
                  if (g_ctrl == CTRL_RECUR) {
                    Val *rvals = g_ctrl_val;
                    g_ctrl = CTRL_NONE;
                    if (!rvals || rvals->type != T_LIST || LL(rvals) != nb) {
                      uz got = rvals ? LL(rvals) : (uz)0;
                      set_ctrl_val_c(V_NIL);
                      g_env_roots_len = em_lp;
                      RERR("recur: arity mismatch (expected %zu args, got %zu)", nb, got);
                    }
                    Env *nenv = env_new(env);
                    FOR(bi, nb) env_def(nenv, SS(LI(LI(binds, bi), 0)), LI(rvals, bi));
                    set_ctrl_val_c(V_NIL);
                    lenv = nenv;
                    did_recur = 1;
                    break;
                  }
                  if (g_ctrl == CTRL_BREAK) {
                    Val *bv = g_ctrl_val ? g_ctrl_val : V_NIL;
                    g_ctrl = CTRL_NONE; set_ctrl_val_c(V_NIL);
                    g_env_roots_len = em_lp;
                    return bv;
                  }
                  g_env_roots_len = em_lp;
                  return V_NIL;
                }
                last = v;
              }
              if (!did_recur) { g_env_roots_len = em_lp; return last; }
            }
          }
          case KW_AND: {
            Val *r = V_TRUE;
            for (uz i = 1; i < n; i++) {
              r = eval_node(items[i], env);
              CHK_STOP();
              if (!is_truthy(r)) return r;
            }
            return r;
          }
          case KW_OR: {
            Val *r = V_FALSE;
            for (uz i = 1; i < n; i++) {
              r = eval_node(items[i], env);
              CHK_STOP();
              if (is_truthy(r)) return r;
            }
            return r;
          }
          case KW_FN: {
            if (n < 3 || items[1]->type != T_LIST) RERR("fn: expected (fn (params...) body...)");
            FOR(i, LL(items[1]))
              if (!expect_t("fn param", LI(items[1], i), T_SYM)) return V_NIL;
            Val *body = mkl();
            for (uz i = 2; i < n; i++) lpush(body, items[i]);
            return mk_fn(items[1], body, env, "<fn>");
          }
          case KW_DEFN: {
            if (n < 4 || items[1]->type != T_SYM || items[2]->type != T_LIST)
              RERR("defn: expected (defn name (params...) body...)");
            FOR(i, LL(items[2]))
              if (!expect_t("defn param", LI(items[2], i), T_SYM)) return V_NIL;
            Val *body = mkl();
            for (uz i = 3; i < n; i++) lpush(body, items[i]);
            Val *f = mk_fn(items[2], body, env, SS(items[1]));
            env_def(env, SS(items[1]), f);
            return f;
          }
          case KW_DEFMACRO: {
            if (n < 4 || items[1]->type != T_SYM || items[2]->type != T_LIST)
              RERR("defmacro: expected (defmacro name (params...) body...)");
            FOR(i, LL(items[2]))
              if (!expect_t("defmacro param", LI(items[2], i), T_SYM)) return V_NIL;
            Val *body = mkl();
            for (uz i = 3; i < n; i++) lpush(body, items[i]);
            Val *m = mk_macro(items[2], body, env, SS(items[1]));
            env_def(env, SS(items[1]), m);
            return m;
          }
          case KW_TRY: {
            /* (try expr (catch sym handler...))
               (try expr (finally cleanup...))
               (try expr (catch sym handler...) (finally cleanup...)) */
            Val *cform = NULL, *fform = NULL;
            if (n == 3 && items[2]->type == T_LIST && LL(items[2]) >= 1 && LI(items[2], 0)->type == T_SYM) {
              cstr kw2 = SS(LI(items[2], 0));
              if (STREQ(kw2, "catch")) cform = items[2];
              else if (STREQ(kw2, "finally")) fform = items[2];
            } else if (n == 4 && items[2]->type == T_LIST && LL(items[2]) >= 1 && LI(items[2], 0)->type == T_SYM &&
                       items[3]->type == T_LIST && LL(items[3]) >= 1 && LI(items[3], 0)->type == T_SYM &&
                       STREQ(SS(LI(items[2], 0)), "catch") && STREQ(SS(LI(items[3], 0)), "finally")) {
              cform = items[2];
              fform = items[3];
            }
            if ((!cform && !fform) ||
                (cform && (LL(cform) < 3 || LI(cform, 1)->type != T_SYM)) ||
                (fform && LL(fform) < 2))
              RERR("try: expected (try expr [(catch sym handler...)] [(finally cleanup...)])");
            Val *r = eval_node(items[1], env);
            if (g_err && cform) {
              char *emsg = g_err_msg ? xstrdup(g_err_msg) : xstrdup("error");
              g_err = 0; free(g_err_msg); g_err_msg = NULL;
              g_err_from_trap = 0;
              clear_err_trace();
              Env *henv = env_new(env);
              env_def(henv, LI(cform, 1)->u.str.s, mks(emsg));
              free(emsg);
              uz em_tr = g_env_roots_len;
              gc_eroot_push(henv);
              r = V_NIL;
              for (uz i = 2; i < LL(cform); i++) {
                r = eval_node(LI(cform, i), henv);
                if (g_err || g_ctrl) break;
              }
              g_env_roots_len = em_tr;
            }
            if (fform) {
              int saved_err = g_err;
              char *saved_emsg = g_err_msg; g_err = 0; g_err_msg = NULL;
              u32 saved_eline = g_err_line; g_err_line = 0;
              char *saved_efile = g_err_file; g_err_file = NULL;
              int saved_efrom_trap = g_err_from_trap; g_err_from_trap = 0;
              uz saved_tlen = g_err_trace_len;
              char *saved_trace[256];
              FOR(ti, saved_tlen) { saved_trace[ti] = g_err_trace[ti]; g_err_trace[ti] = NULL; }
              g_err_trace_len = 0;
              int saved_ctrl = g_ctrl;
              Val *saved_cval = g_ctrl_val; g_ctrl = CTRL_NONE; g_ctrl_val = NULL;
              u32 saved_cline = g_ctrl_line; g_ctrl_line = 0;
              uz vm_tr = g_val_roots_len;
              val_retain(r);
              gc_vroot_push(r);
              if (saved_cval) gc_vroot_push(saved_cval);
              for (uz i = 1; i < LL(fform); i++) {
                (void)eval_node(LI(fform, i), env);
                if (g_err || g_ctrl) break;
              }
              val_release(r);
              g_val_roots_len = vm_tr;
              if (g_err || g_ctrl) {
                free(saved_emsg);
                free(saved_efile);
                FOR(ti, saved_tlen) free(saved_trace[ti]);
                if (saved_cval) val_release(saved_cval);
                return V_NIL;
              }
              if (saved_err) {
                clear_err_trace();
                g_err = saved_err;
                g_err_msg = saved_emsg;
                g_err_line = saved_eline;
                free(g_err_file); g_err_file = saved_efile;
                g_err_from_trap = saved_efrom_trap;
                FOR(ti, saved_tlen) g_err_trace[ti] = saved_trace[ti];
                g_err_trace_len = saved_tlen;
                return V_NIL;
              }
              free(saved_emsg);
              free(saved_efile);
              FOR(ti, saved_tlen) free(saved_trace[ti]);
              if (saved_ctrl) {
                g_ctrl = saved_ctrl;
                g_ctrl_val = saved_cval;
                g_ctrl_line = saved_cline;
                return V_NIL;
              }
            }
            if (g_err || g_ctrl) return V_NIL;
            return r;
          }
        }
      }
      Val *callee = eval_node(items[0], env);
      CHK_STOP();
      /* Inline fast path for 2-arg integer primitives (+ - * < <= > >= = !=) */
      if (n == 3 && callee->type == T_PRIM && !g_trace_path) {
        u8 pid = callee->prim_id;
        if (pid >= PRIM_ADD && pid <= PRIM_GE && pid != PRIM_DIV && pid != PRIM_MOD && pid != PRIM_MIN && pid != PRIM_MAX) {
          Val *a0 = eval_node(items[1], env);
          CHK_STOP();
          Val *a1;
          if (items[2]->type != T_LIST) {
            a1 = eval_node(items[2], env);
            CHK_STOP();
          } else {
            uz vm_p = g_val_roots_len;
            gc_vroot_push(a0);
            a1 = eval_node(items[2], env);
            g_val_roots_len = vm_p;
            CHK_STOP();
          }
          if (a0->type == T_INT && a1->type == T_INT) {
            i64 x = a0->u.i, y = a1->u.i;
            switch (pid) {
              case PRIM_ADD: return mki((i64)((u64)x + (u64)y));
              case PRIM_SUB: return mki((i64)((u64)x - (u64)y));
              case PRIM_MUL: return mki((i64)((u64)x * (u64)y));
              case PRIM_EQ:  return mk_bool(x == y);
              case PRIM_NEQ: return mk_bool(x != y);
              case PRIM_LT:  return mk_bool(x < y);
              case PRIM_LE:  return mk_bool(x <= y);
              case PRIM_GT:  return mk_bool(x > y);
              case PRIM_GE:  return mk_bool(x >= y);
              default: break;
            }
          }
          Val *pargs[2] = { a0, a1 };
          uz vm_p2 = g_val_roots_len;
          gc_vroot_push(callee); gc_vroot_push(a0); gc_vroot_push(a1);
          Val *pr = callv_direct(callee, pargs, 2, env);
          g_val_roots_len = vm_p2;
          return pr;
        }
      }
      uz vm_cl = g_val_roots_len;
      gc_vroot_push(callee);
      if (callee->type == T_MACRO) {
        if (g_call_depth >= 150) { g_val_roots_len = vm_cl; RERR("recursion depth exceeded (limit: 150)"); }
        Val *exp = call_closure_body(callee, items + 1, n - 1);
        if (g_err || g_ctrl) { g_val_roots_len = vm_cl; return V_NIL; }
        int pushed = 0;
        if (g_call_depth < 1024) {
          g_call_stack[g_call_depth++] = callee->u.fn.name ? callee->u.fn.name : "<macro>";
          pushed = 1;
        }
        Val *mres = eval_node(exp, env);
        if (pushed) g_call_depth--;
        g_val_roots_len = vm_cl;
        return mres;
      }
      uz argc = n - 1;
      Val *sargv[16];
      Val **argv = (argc <= 16) ? sargv : (Val **)malloc(argc * sizeof(Val *));
      if (!argv) abort();
      uz evaled = 0;
      for (; evaled < argc; evaled++) {
        argv[evaled] = eval_node(items[evaled + 1], env);
        if (g_err || g_ctrl) {
          FOR(j, evaled) val_release(argv[j]);
          if (argv != sargv) free(argv);
          g_val_roots_len = vm_cl;
          return V_NIL;
        }
        val_retain(argv[evaled]);
        gc_vroot_push(argv[evaled]);
      }
      Val *r = callv_direct(callee, argv, argc, env);
      FOR(j, argc) val_release(argv[j]);
      if (argv != sargv) free(argv);
      g_val_roots_len = vm_cl;
      return r;
    }
  }
  return V_NIL;
}

static Val *eval_program_in(cstr src, Env *env) {
  Val *prog = parse_program(src);
  CHK_ERR();
  uz vm_pr = g_val_roots_len, em_pr = g_env_roots_len;
  gc_vroot_push(prog);
  gc_eroot_push(env);
  Val *r = V_NIL;
  g_eval_depth++;
  FOR(i, LL(prog)) {
    gc_maybe_collect_c();
    r = eval_node(LI(prog, i), env);
    if (g_err) { g_eval_depth--; g_val_roots_len = vm_pr; g_env_roots_len = em_pr; return V_NIL; }
    if (g_ctrl) { rerr_stray_ctrl_c(); g_eval_depth--; g_val_roots_len = vm_pr; g_env_roots_len = em_pr; return V_NIL; }
  }
  g_eval_depth--;
  g_val_roots_len = vm_pr;
  g_env_roots_len = em_pr;
  return r;
}

static Val *eval_program(cstr src) {
  return eval_program_in(src, g_root_env);
}

static int md_is_open_fence_c(cstr ln, uz len) {
  if (len > 0 && ln[len - 1] == '\r') len--;
  if (len == 8 && memcmp(ln, "```shimu", 8) == 0) return 1;
  if (len > 8 && memcmp(ln, "```shimu ", 9) == 0 && !memchr(ln + 9, '`', len - 9)) return 1;
  return 0;
}

static int md_is_close_fence_c(cstr ln, uz len) {
  if (len > 0 && ln[len - 1] == '\r') len--;
  if (len < 3 || memcmp(ln, "```", 3) != 0) return 0;
  for (uz i = 3; i < len; i++) if (ln[i] != ' ' && ln[i] != '\t') return 0;
  return 1;
}

static int md_is_blank_c(cstr ln, uz len) {
  if (len > 0 && ln[len - 1] == '\r') len--;
  for (uz i = 0; i < len; i++) if (ln[i] != ' ' && ln[i] != '\t') return 0;
  return 1;
}

static int md_line_eq_trimmed_c(cstr ln, uz len, cstr target) {
  if (len > 0 && ln[len - 1] == '\r') len--;
  uz a = 0, b = len;
  while (a < b && (ln[a] == ' ' || ln[a] == '\t')) a++;
  while (b > a && (ln[b - 1] == ' ' || ln[b - 1] == '\t')) b--;
  uz tlen = strlen(target);
  return (b - a == tlen) && memcmp(ln + a, target, tlen) == 0;
}

static Val *md_update_file_c(cstr path) {
  if (!require_cap("fs-read") || !require_cap("fs-write")) return V_NIL;
  if (!require_fs_root_c(path, 1)) return V_NIL;
  struct stat st;
  if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) { RERR("cannot read file: %s", path); }
  FILE *f = fopen(path, "rb");
  if (!f) { RERR("cannot read file: %s", path); }
  char *src = read_stream_all(f);
  fclose(f);
  uz slen = strlen(src);
  int had_nl = (slen > 0 && src[slen - 1] == '\n');

  /* Split src into line slices */
  uz *lstarts = NULL, *llens = NULL, nlines = 0, lcap = 0;
  uz pos = 0;
  while (pos < slen) {
    uz ls = pos;
    while (pos < slen && src[pos] != '\n') pos++;
    uz ll = pos - ls;
    if (pos < slen && src[pos] == '\n') pos++;
    if (nlines >= lcap) {
      lcap = lcap ? lcap * 2 : 64;
      lstarts = (uz *)xrealloc(lstarts, lcap * sizeof(uz));
      llens = (uz *)xrealloc(llens, lcap * sizeof(uz));
    }
    lstarts[nlines] = ls; llens[nlines] = ll; nlines++;
  }

  static const char MARK_OPEN[]  = "<!-- shimu:out --" ">";
  static const char MARK_CLOSE[] = "<!-- /shimu:out --" ">";
  SB(out);
  i64 blocks = 0, updated = 0;
  uz idx = 0;
  while (idx < nlines) {
    cstr ln = src + lstarts[idx]; uz ll = llens[idx];
    if (md_is_open_fence_c(ln, ll)) {
      uz close_i = idx + 1;
      SB(code);
      while (close_i < nlines && !md_is_close_fence_c(src + lstarts[close_i], llens[close_i])) {
        uz cl = llens[close_i];
        if (cl > 0 && src[lstarts[close_i] + cl - 1] == '\r') cl--;
        sb_n(&code, src + lstarts[close_i], cl);
        sb_c(&code, '\n');
        close_i++;
      }
      if (close_i >= nlines) {
        /* Unclosed fence: copy rest verbatim */
        while (idx < nlines) {
          sb_n(&out, src + lstarts[idx], llens[idx]);
          if (idx + 1 < nlines || had_nl) sb_c(&out, '\n');
          idx++;
        }
        free(code.data);
        break;
      }
      /* Emit fence + code + closing fence verbatim */
      for (uz k = idx; k <= close_i; k++) {
        sb_n(&out, src + lstarts[k], llens[k]);
        if (k + 1 < nlines || had_nl) sb_c(&out, '\n');
      }
      blocks++;
      /* Run block with stdout capture */
      g_stdout_capture = 1;
      g_stdout_buf.len = 0;
      g_stdout_buf.data[0] = '\0';
      script_path_push_c(path);
      Val *rv = eval_program_in(code.data, g_root_env);
      script_path_pop_c();
      g_stdout_capture = 0;
      free(code.data);
      if (g_err) {
        char *orig = xstrdup(g_err_msg ? g_err_msg : "error");
        rerr("md block %lld: %s", (long long)blocks, orig);
        free(orig);
        free(out.data); free(lstarts); free(llens); free(src);
        return V_NIL;
      }
      SB(rendered);
      if (g_stdout_buf.len > 0) {
        uz olen = g_stdout_buf.len;
        if (olen > 0 && g_stdout_buf.data[olen - 1] == '\n') olen--;
        sb_n(&rendered, g_stdout_buf.data, olen);
      } else if (rv && rv->type != T_NIL) {
        char *rs = v2s(rv, 1);
        if (g_err) {
          free(rs); free(rendered.data); free(out.data); free(lstarts); free(llens); free(src);
          return V_NIL;
        }
        sb_s(&rendered, rs); free(rs);
      }
      g_stdout_buf.len = 0; g_stdout_buf.data[0] = '\0';

      /* Peek ahead past blank lines for MARK_OPEN */
      uz look = close_i + 1;
      while (look < nlines && md_is_blank_c(src + lstarts[look], llens[look])) look++;
      if (look < nlines && md_line_eq_trimmed_c(src + lstarts[look], llens[look], MARK_OPEN)) {
        uz end_m = look + 1;
        while (end_m < nlines) {
          cstr line = src + lstarts[end_m];
          if (md_line_eq_trimmed_c(line, llens[end_m], MARK_CLOSE) ||
              md_line_eq_trimmed_c(line, llens[end_m], MARK_OPEN)) break;
          end_m++;
        }
        if (end_m >= nlines || !md_line_eq_trimmed_c(src + lstarts[end_m], llens[end_m], MARK_CLOSE)) {
          rerr("md block %lld: unterminated shimu:out marker", (long long)blocks);
          free(rendered.data); free(out.data); free(lstarts); free(llens); free(src);
          return V_NIL;
        }
        for (uz k = close_i + 1; k <= look; k++) {
          sb_n(&out, src + lstarts[k], llens[k]);
          sb_c(&out, '\n');
        }
        if (rendered.len > 0) {
          int crlf = llens[look] && src[lstarts[look] + llens[look] - 1] == '\r';
          for (uz i = 0; i < rendered.len; i++) {
            if (crlf && rendered.data[i] == '\n' && (!i || rendered.data[i - 1] != '\r'))
              sb_c(&out, '\r');
            sb_c(&out, rendered.data[i]);
          }
          if (crlf && rendered.data[rendered.len - 1] != '\r') sb_c(&out, '\r');
          sb_c(&out, '\n');
        }
        sb_n(&out, src + lstarts[end_m], llens[end_m]);
        if (end_m + 1 < nlines || had_nl) sb_c(&out, '\n');
        updated++;
        idx = end_m + 1;
      } else {
        idx = close_i + 1;
      }
      free(rendered.data);
    } else {
      sb_n(&out, ln, ll);
      if (idx + 1 < nlines || had_nl) sb_c(&out, '\n');
      idx++;
    }
  }
  free(lstarts); free(llens); free(src);

  /* Atomic write back */
  char tpath[PATH_MAX + 32];
  snprintf(tpath, sizeof(tpath), "%s.tmp.%ld", path, (long)getpid());
  if (!require_fs_root_c(tpath, 0)) { free(out.data); return V_NIL; }
  mode_t orig_mode = (st.st_mode & 0777) ? (st.st_mode & 0777) : 0644;
  int fd = open(tpath, O_CREAT | O_WRONLY | O_EXCL, orig_mode);
  if (fd < 0) { free(out.data); RERR("--md --update: cannot write temp file for '%s'", path); }
  uz wr = 0;
  while (wr < out.len) {
    ssize_t w = write(fd, out.data + wr, out.len - wr);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) { close(fd); unlink(tpath); free(out.data); RERR("--md --update: write failed"); }
    wr += (uz)w;
  }
  close(fd);
  free(out.data);
  (void)chmod(tpath, orig_mode);
  if (rename(tpath, path) != 0) { unlink(tpath); RERR("--md --update: failed replacing '%s'", path); }
  Val *m = mkm();
  mput(m, "ok", V_TRUE);
  mputs(m, "path", path);
  mputi(m, "blocks", blocks);
  mputi(m, "updated", updated);
  return m;
}

static Val *eval_markdown_doc(cstr src) {
  Val *blks = md_extract_blocks(src, strlen(src));
  uz vm_md = g_val_roots_len;
  gc_vroot_push(blks);
  Val *r = V_NIL;
  FOR(i, LL(blks)) {
    r = eval_program_in(LI(blks, i)->u.str.s, g_root_env);
    if (g_err) {
      char *orig = xstrdup(g_err_msg ? g_err_msg : "error");
      rerr("md block %zu: %s", i + 1, orig);
      free(orig);
      g_val_roots_len = vm_md;
      return V_NIL;
    }
  }
  g_val_roots_len = vm_md;
  return r;
}

/* ---- VM Init & CLI ------------------------------------------------------- */
static void vm_init(void) {
  init_small_ints_c();
  {
    cstr gs = getenv("SHIMU_GC_STRESS");
    if (gs && gs[0] && gs[0] != '0') { g_gc_stress = 1; g_gc_threshold = 1; }
  }
  scan_capabilities();
  if (!g_stdout_init) { sb_init(&g_stdout_buf); g_stdout_init = 1; }
  g_args_list = mkl();
  g_modules = mkm();
  g_ctrl = CTRL_NONE;
  g_ctrl_val = V_NIL;
  g_root_env = env_new(NULL);
  g_cc_expert_env = NULL;
  for (uz i = 0; CORE_SPECS[i][0]; i++) env_def(g_root_env, CORE_SPECS[i][0], mk_prim(CORE_SPECS[i][0]));
  static cstr prims[] = {
    "load", "import", "env/get", "env/all",
    "fs/exists?", "fs/dir?", "fs/file?", "fs/symlink?", "fs/realpath", "fs/readlink", "fs/stat", "fs/read", "fs/read-bytes",
    "fs/write", "fs/write-bytes", "fs/write-atomic", "fs/write-bytes-atomic", "fs/append", "fs/mktemp", "fs/copy",
    "fs/chmod", "fs/symlink", "fs/touch", "fs/with-lock",
    "fs/list", "fs/walk", "fs/glob", "fs/watch", "fs/mkdir", "fs/mv", "fs/rm", "sys/which", "cmd/resolve", "cmd/list",
    "sys/hostname", "sys/user", "sys/uid", "sys/cpu-count", "sys/mem", "sys/disk",
    "ui/clip-get", "ui/clip-set", "ui/notify", "ui/open",
    "net/dns", "net/port-open?", "net/tcp-req", "net/unix-req", "http/serve",
    "self/bootstrap", "self/compile", "self/install", "self/bundle", "c/run", "cc/exec", "cc/build",
    "sh/exec", "proc/run", "proc/parallel", "proc/spawn", "proc/write", "proc/close-stdin", "proc/read-line", "proc/ipc-write", "proc/ipc-read-line", "proc/ipc-close", "proc/wait", "proc/kill",
    "math/eval", "json/query", "re/match?", "re/replace", "re/find-all",
    "hash/sha1", "hash/sha1-bytes", "hash/hmac-sha1", "hash/hmac-sha1-bytes",
    "hash/sha256", "hash/sha256-bytes", "hash/hmac-sha256", "hash/hmac-sha256-bytes",
    "hash/sha512", "hash/sha512-bytes", "hash/hmac-sha512", "crypto/hkdf-sha256", "crypto/pbkdf2-sha256",
    "b64/encode", "b64/decode", "b64/encode-bytes", "b64/decode-bytes",
    "b64/url-encode", "b64/url-decode", "b64/url-encode-bytes", "b64/url-decode-bytes",
    "http/get", "http/post", "http/req", "http/download", "http/parallel", "git/status", "git/rev",
    "audio/play", "audio/open", "audio/write", "audio/write-pcm", "audio/close",
    "gfx/open", "gfx/present", "gfx/poll-event", "gfx/push-event", "gfx/set-title", "gfx/close", "gfx/loop",
    NULL
  };
  for (int i = 0; prims[i]; i++) env_def(g_root_env, prims[i], mk_prim(prims[i]));
  atexit(async_cleanup_c);
}

static char *read_stream_all_env(FILE *f, Env *env) {
  SB(sb);
  char buf[4096];
  for (;;) {
    if (env && g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) { free(sb.data); return NULL; }
    }
    errno = 0;
    uz n = fread(buf, 1, sizeof(buf), f);
    int r_errno = errno;
    if (n > 0) sb_push_text(&sb, buf, n);
    if (n < sizeof(buf)) {
      if (ferror(f) && r_errno == EINTR) {
        clearerr(f);
        if (env && g_sig_any) {
          dispatch_pending_signals_c(env);
          if (g_err) { free(sb.data); return NULL; }
        }
        continue;
      }
      break;
    }
  }
  return sb_take(&sb);
}

static char *read_stream_all(FILE *f) {
  return read_stream_all_env(f, NULL);
}

static int emit_json_ok(Val *v) {
  SB(extra);
  if (g_stdout_init && g_stdout_buf.len > 0) {
    sb_s(&extra, ",\"stdout\":");
    sb_push_json_str(&extra, g_stdout_buf.data, g_stdout_buf.len);
  }
  char *j = val_to_json(v);
  if (!j) {
    SB(esb);
    sb_push_json_str(&esb, g_err_msg ? g_err_msg : "error", g_err_msg ? strlen(g_err_msg) : 5);
    printf("{\"ok\":false,\"runtime\":\"" SHIMU_RUNTIME_NAME "\",\"error\":%s%s}\n", esb.data, extra.data);
    free(esb.data); free(extra.data);
    return 1;
  }
  printf("{\"ok\":true,\"runtime\":\"" SHIMU_RUNTIME_NAME "\",\"value\":%s%s}\n", j, extra.data);
  free(j); free(extra.data);
  return 0;
}

static void print_err_stderr(cstr msg) {
  fprintf(stderr, "shimu error: %s\n", msg ? msg : "error");
  if (g_err_line > 0) {
    if (g_err_file && g_err_file[0]) fprintf(stderr, "  at: %s:%u\n", g_err_file, (unsigned)g_err_line);
    else fprintf(stderr, "  at: line %u\n", (unsigned)g_err_line);
  }
  if (g_err_trace_len > 0) {
    fprintf(stderr, "  trace: ");
    FOR(i, g_err_trace_len) {
      if (i > 0) fprintf(stderr, " <- ");
      fputs(g_err_trace[i], stderr);
    }
    fputc('\n', stderr);
  }
}

static void emit_json_err(cstr msg) {
  SB(extra);
  if (g_stdout_init && g_stdout_buf.len > 0) {
    sb_s(&extra, ",\"stdout\":");
    sb_push_json_str(&extra, g_stdout_buf.data, g_stdout_buf.len);
  }
  if (g_err_line > 0) {
    char lb[32];
    snprintf(lb, sizeof(lb), ",\"line\":%u", (unsigned)g_err_line);
    sb_s(&extra, lb);
    if (g_err_file && g_err_file[0]) {
      sb_s(&extra, ",\"file\":");
      sb_push_json_str(&extra, g_err_file, strlen(g_err_file));
    }
  }
  if (g_err_trace_len > 0) {
    sb_s(&extra, ",\"trace\":[");
    FOR(i, g_err_trace_len) {
      if (i > 0) sb_c(&extra, ',');
      sb_push_json_str(&extra, g_err_trace[i], strlen(g_err_trace[i]));
    }
    sb_c(&extra, ']');
  }
  SB(sb);
  sb_push_json_str(&sb, msg ? msg : "error", msg ? strlen(msg) : 5);
  printf("{\"ok\":false,\"runtime\":\"" SHIMU_RUNTIME_NAME "\",\"error\":%s%s}\n", sb.data, extra.data);
  free(sb.data); free(extra.data);
}

static void print_usage(void) {
  printf("shimu %s (runtime: c)\n"
       "Usage: shimu [options] [--] [file.shimu | -] [args...]\n"
       "       shimu [options] -e|-p <code> [--] [args...]\n"
       "       shimu [options] -x <cmd> [args...]\n"
       "  -e <code>       Evaluate code string (extra positional args -> sys/args)\n"
       "  -p <code>       Evaluate code string and print final value (repr)\n"
       "  -x <cmd> [...]  Resolve and execute installed command (base/cmd > ext/cmd > ~/.shimu/cmd)\n"
       "  --check         Syntax-check script, -e, stdin, or --md without executing\n"
       "  --repl          Start interactive multi-line REPL (:help, :caps, :env, :clear, :reset, :quit)\n"
       "  --md            Markdown mode: execute fenced ```shimu blocks in file or stdin\n"
       "  --update        With --md <file.md>: execute blocks and rewrite shimu:out sections in place\n"
       "  --json          Wrap result or error in structured JSON envelope\n"
       "  --allow <caps>  Restrict to core + comma-separated caps (\"\" for core-only; crypto-hash/base64 need --deny)\n"
       "  --deny <caps>   Forbid comma-separated capabilities (overrides --allow)\n"
       "  --fs-root <dir> Host-path jail under <dir> (relative paths use cwd; pair with --deny exec)\n"
       "  --trace-effects <file|->  Append permitted host calls as JSONL (stderr for -)\n"
       "  --ipc-fds <r,w> Attach pre-opened parent-brokered IPC pipe fds (rfd,wfd >= 3) for core ipc/*\n"
       "  --bundle <script> <out>   Bundle script + runtime into standalone exe (bakes --allow/--deny/--fs-root/--md; --pure-sh for sh bundle)\n"
       "  --mcp <script> [--] [args...]  Run <script> (returning tools map or {tools,name,version}) as JSON-RPC 2.0 MCP stdio server\n"
       "  --cc [opts] <file.c|->  Unified C compiler expert (auto C99 + --diagnose/--cache + zero-GCC --stage0/--stage2)\n"
       "  --bootstrap [path] Zero-GCC self-bootstrap (linux-x86_64): build & fixpoint-verify embedded Stage-1 C89 + Stage-2 C99 subset\n"
       "  --install [--dry-run|--yes|--simple|--kernel-only] [dir]\n"
       "                  Install shimu (+ native C binary + base/ext distro) onto PATH\n"
       "                  (default: ~/.local/bin or /usr/local/bin; enables #!/usr/bin/env shimu)\n"
       "  --verify        Verify self-integrity checksum (invoke via shimu script)\n"
       "  --spec [--brief|<ns>|--search <q>]  Emit AI spec JSON (full, brief index, namespace, or search)\n"
       "  --caps          Show discovered host capabilities as JSON and exit\n"
       "  --version       Show version and runtime\n"
       "  -h, --help      Show this help\n", SHIMU_VERSION);
}

static int check_syntax_c(cstr src, int is_md) {
  i64 forms = 0;
  if (is_md) {
    Val *blks = md_extract_blocks(src, strlen(src));
    FOR(i, LL(blks)) {
      Val *prog = parse_program(LI(blks, i)->u.str.s);
      if (g_err) {
        char *orig = xstrdup(g_err_msg ? g_err_msg : "error");
        rerr("md block %zu: %s", i + 1, orig);
        free(orig);
        if (g_json_out) emit_json_err(g_err_msg);
        else print_err_stderr(g_err_msg);
        return 1;
      }
      forms += (i64)LL(prog);
    }
  } else {
    Val *prog = parse_program(src);
    if (g_err) {
      if (g_json_out) emit_json_err(g_err_msg);
      else print_err_stderr(g_err_msg);
      return 1;
    }
    forms = (i64)LL(prog);
  }
  if (g_json_out) {
    Val *m = mkm();
    mput(m, "ok", V_TRUE);
    mputi(m, "forms", forms);
    return emit_json_ok(m);
  }
  printf("shimu check OK (%lld forms)\n", forms);
  return 0;
}

static int cli_fail_c(cstr msg, int with_trace) {
  if (g_json_out) emit_json_err(msg);
  else if (with_trace) print_err_stderr(msg);
  else fprintf(stderr, "shimu error: %s\n", msg);
  return 1;
}

static int cli_run_source_c(cstr src, int is_check, int is_md, int do_print) {
  if (is_check) return check_syntax_c(src, is_md);
  Val *r = is_md ? eval_markdown_doc(src) : eval_program(src);
  if (g_err) return cli_fail_c(g_err_msg, 1);
  if (g_json_out) return emit_json_ok(r);
  if (do_print) {
    char *s = v2s(r, 1);
    if (g_err) { free(s); return cli_fail_c(g_err_msg, 1); }
    printf("%s\n", s);
    free(s);
  }
  return 0;
}

static cstr cc_host_target_name_c(void) {
#if defined(__shivm__)
  if (CAP_OS && CAP_ARCH) {
    if (STREQ(CAP_OS, "linux") && (STREQ(CAP_ARCH, "x86_64") || STREQ(CAP_ARCH, "amd64"))) return "linux-x86_64";
    if (STREQ(CAP_OS, "linux") && (STREQ(CAP_ARCH, "arm64") || STREQ(CAP_ARCH, "aarch64"))) return "linux-arm64";
    if ((STREQ(CAP_OS, "macos") || STREQ(CAP_OS, "darwin")) && (STREQ(CAP_ARCH, "arm64") || STREQ(CAP_ARCH, "aarch64"))) return "macos-arm64";
    if (STREQ(CAP_OS, "windows") && (STREQ(CAP_ARCH, "x86_64") || STREQ(CAP_ARCH, "amd64"))) return "windows-x86_64";
  }
  return "unknown";
#elif defined(__linux__) && defined(__x86_64__)
  return "linux-x86_64";
#elif defined(__linux__) && defined(__aarch64__)
  return "linux-arm64";
#elif defined(__APPLE__) && defined(__aarch64__)
  return "macos-arm64";
#elif (defined(_WIN32) || defined(__CYGWIN__) || defined(__MSYS__)) && defined(__x86_64__)
  return "windows-x86_64";
#else
  return "unknown";
#endif
}

static int cc_file_has_include_c(cstr path) {
  if (!path || !*path || STREQ(path, "-")) return 0;
  if (cap_is_denied("fs-read")) return 0;
  if (g_fs_root) {
    int ok = require_fs_root_c(path, 1);
    if (!ok) {
      g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
      return 0;
    }
  }
  struct stat st;
  if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  char buf[4096];
  uz n = fread(buf, 1, sizeof(buf), f);
  fclose(f);
  uz i = 0;
  while (i < n) {
    while (i < n && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\r')) i++;
    if (i < n && buf[i] == '#') {
      i++;
      while (i < n && (buf[i] == ' ' || buf[i] == '\t')) i++;
      if (i + 7 <= n && memcmp(buf + i, "include", 7) == 0 &&
          (i + 7 == n || buf[i + 7] == ' ' || buf[i + 7] == '\t' || buf[i + 7] == '<' || buf[i + 7] == '"')) {
        return 1;
      }
    }
    while (i < n && buf[i] != '\n') i++;
    if (i < n && buf[i] == '\n') i++;
  }
  return 0;
}

/* Returns: 0 = Stage-0, 1 = Expert C99 compile, 2 = Expert diag (--no-c99), 3 = Expert diag (c99), -1 = C99 denied */
static int cc_wants_expert_c(int argc, char **argv, int start_i) {
  int force_s0 = 0, force_s1 = 0, force_diag = 0, force_exp = 0, saw_target = 0, saw_nopre = 0, saw_stdin = 0, saw_run = 0;
  int n_in = 0;
  cstr first_in = NULL, tgt = NULL;
  for (int i = start_i; i < argc; i++) {
    cstr a = argv[i];
    if (STREQ(a, "--")) break;
    if (STREQ(a, "-h") || STREQ(a, "--help") || STREQ(a, "-v") || STREQ(a, "--version")) return 0;
    if (STREQ(a, "--stage0")) { force_s0 = 1; continue; }
    /* Only the embedded Stage-2 compiler has `--reactor` and `--long64`. The expert never sends them
       to a host compiler, so they do not need the c-compiler capability. */
    if (STREQ(a, "--stage1") || STREQ(a, "--stage2") || STREQ(a, "--reactor") || STREQ(a, "--long64")) {
      force_s1 = 1; continue;
    }
    if (STREQ(a, "--run")) { saw_run = 1; continue; }
    if (STREQ(a, "--diagnose") || STREQ(a, "--info")) { force_diag = 1; continue; }
    if (STREQ(a, "--c99") || STREQ(a, "--host") || STREQ(a, "--ftlc") || STREQ(a, "--no-ftlc") ||
        STREQ(a, "--cache") || strncmp(a, "--cache=", 8) == 0 ||
        STREQ(a, "--cache-dir") || strncmp(a, "--cache-dir=", 12) == 0 ||
        STREQ(a, "--compiler") || strncmp(a, "--compiler=", 11) == 0 ||
        STREQ(a, "--fallback-lib") || strncmp(a, "--fallback-lib=", 15) == 0 ||
        STREQ(a, "-c") || STREQ(a, "-shared") ||
        strncmp(a, "-I", 2) == 0 || strncmp(a, "-L", 2) == 0 || strncmp(a, "-l", 2) == 0) {
      force_exp = 1;
      if (STREQ(a, "--cache") || STREQ(a, "--cache-dir") || STREQ(a, "--compiler") ||
          STREQ(a, "--fallback-lib") || STREQ(a, "-I") || STREQ(a, "-L") || STREQ(a, "-l")) i++;
      continue;
    }
    if (STREQ(a, "--target") || STREQ(a, "-target")) {
      saw_target = 1; i++;
      tgt = i < argc ? argv[i] : NULL;
      continue;
    }
    if (strncmp(a, "--target=", 9) == 0) { saw_target = 1; tgt = a + 9; continue; }
    if (STREQ(a, "--no-preamble") || STREQ(a, "-nostdlib") || STREQ(a, "-ffreestanding")) { saw_nopre = 1; continue; }
    if (STREQ(a, "-o") || STREQ(a, "-D")) { i++; continue; }
    if (STREQ(a, "-")) { saw_stdin = 1; n_in++; continue; }
    if (a[0] == '-') continue;
    if (saw_run && n_in >= 1) break;
    if (!first_in) first_in = a;
    n_in++;
  }
  /* Only Stage-2 has the `wasm32-wasi` target. Examine the last `--target`, because the expert uses
     that one. A test of each `--target` lets a second one start a denied host compiler. */
  if (tgt && STREQ(tgt, "wasm32-wasi")) force_s1 = 1;
  if (force_s0) return 0;
  if (force_s1) return 1;
  if (force_diag) {
    if (cap_is_denied("c-compiler") || cap_is_denied("exec") || cap_is_denied("fs-read")) return 2;
    return 3;
  }
  if (cap_is_denied("c-compiler")) {
    if (force_exp) return -1;
    return 0;
  }
  if (force_exp) return 1;
  if (saw_target || saw_nopre || saw_stdin) return 0;
  if (n_in > 1) return 1;
  if (n_in == 1 && first_in && cc_file_has_include_c(first_in)) return 1;
  return 0;
}

static int ensure_cc_expert_env_c(cstr caller) {
#if defined(__wasm__)
  rerr("%s: not available in shimu.wasm (no host compilers, use cc/compile)", caller);
  return 0;
#endif
  (void)caller;
  if (g_cc_expert_env) return 1;
  Env *ce = env_new(g_root_env);
  env_def(ce, "CC_EXPERT_LIB_ONLY", V_TRUE);
  g_cc_expert_env = ce;
  SB(sb);
  for (int k = 0; SHIMU_CC_EXPERT_LINES[k]; k++) sb_s(&sb, SHIMU_CC_EXPERT_LINES[k]);
  u32 saved_line = g_cur_line;
  g_gc_inhibit--;
  eval_program_in(sb.data, ce);
  g_gc_inhibit++;
  g_cur_line = saved_line;
  free(sb.data);
  if (g_err) { g_cc_expert_env = NULL; return 0; }
  return 1;
}

static Val *call_builtin_cc_expert_c(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  if (STREQ(name, "cc/recon")) {
    if (!check_argc("cc/recon", argc, 0, 1)) return V_NIL;
    if (argc == 1 && !expect_t("cc/recon", args[0], T_MAP)) return V_NIL;
    if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
    Val *om = mkm();
    if (argc == 1) {
      FOR(mi, ML(args[0])) mput(om, MK(args[0], mi), MV(args[0], mi));
    }
    if (cap_is_denied("c-compiler") || cap_is_denied("exec") || cap_is_denied("fs-read")) {
      mput(om, "allow_c99", V_FALSE);
    }
    uz vm = g_val_roots_len;
    gc_vroot_push(om);
    if (!ensure_cc_expert_env_c(name)) { g_val_roots_len = vm; return V_NIL; }
    int found = 0;
    Val *fn = env_get(g_cc_expert_env, "ccx/recon", &found);
    if (!found || !fn) { g_val_roots_len = vm; RERR("cc/recon: internal ccx/recon missing"); }
    Val *cargs[1] = { om };
    u32 saved_line = g_cur_line;
    g_call_stack[g_call_depth++] = "cc/recon";
    g_gc_inhibit--;
    Val *res = callv(fn, cargs, 1, g_cc_expert_env);
    g_gc_inhibit++;
    g_call_depth--;
    g_cur_line = saved_line;
    g_val_roots_len = vm;
    return res;
  }
  if (STREQ(name, "cc/build")) {
    if (!check_argc("cc/build", argc, 1, 1)) return V_NIL;
    if (!expect_t("cc/build", args[0], T_MAP)) return V_NIL;
    int fs0 = 0; Val *vs0 = mget(args[0], "stage0", &fs0);
    if (fs0 && is_truthy(vs0)) {
      if (!require_cap("fs-read") || !require_cap("fs-write")) return V_NIL;
      /* Stage-0 cannot do what these options ask for. Do not ignore them. */
      static cstr s2_keys[] = {"c99", "long64", "reactor", NULL};
      for (int k = 0; s2_keys[k]; k++) {
        int fk = 0; Val *vk = mget(args[0], s2_keys[k], &fk);
        if (fk && is_truthy(vk)) RERR("cc/build (stage0): option '%s' needs Stage-2, but stage0 is true", s2_keys[k]);
      }
      int fs1 = 0; Val *vsrc = mget(args[0], "src", &fs1);
      if (!fs1 || vsrc->type != T_STR || SS(vsrc)[0] == '\0') {
        Val *vsrcs = mget(args[0], "srcs", &fs1);
        if (fs1 && vsrcs->type == T_LIST && LL(vsrcs) == 1 && LI(vsrcs, 0)->type == T_STR && SS(LI(vsrcs, 0))[0]) vsrc = LI(vsrcs, 0);
        else if (fs1 && vsrcs->type == T_STR && SS(vsrcs)[0]) vsrc = vsrcs;
        else RERR("cc/build (stage0): requires single 'src' string");
      }
      cstr in_path = SS(vsrc);
      if (!require_fs_root_c(in_path, 1)) return V_NIL;
      cstr h_tgt = cc_host_target_name_c();
      int ft = 0; Val *vtgt = mget(args[0], "target", &ft);
      if (ft && vtgt->type != T_STR) RERR("cc/build (stage0): target must be str");
      cstr tgt_name = (ft && SS(vtgt)[0]) ? SS(vtgt) : (STREQ(h_tgt, "unknown") ? "linux-x86_64" : h_tgt);
      int fo = 0; Val *vout = mget(args[0], "out", &fo);
      if (fo && vout->type != T_STR) RERR("cc/build (stage0): out must be str");
      cstr out_path = (fo && SS(vout)[0]) ? SS(vout)
        : (STREQ(tgt_name, "windows-x86_64") ? "a.exe" : (STREQ(tgt_name, "wasm32") ? "a.wasm" : "a.out"));
      if (!require_fs_root_c(out_path, 1)) return V_NIL;
      Val *optm = mkm();
      mputs(optm, "target", tgt_name);
      int fp = 0; Val *vpre = mget(args[0], "preamble", &fp);
      if (fp) mput(optm, "preamble", vpre); else mput(optm, "preamble", V_TRUE);
      int fd = 0; Val *vdef = mget(args[0], "defines", &fd);
      if (fd) {
        if (vdef->type == T_LIST) {
          Val *dm = mkm();
          FOR(di, LL(vdef)) {
            Val *it = LI(vdef, di);
            if (!expect_t("cc/build defines item", it, T_STR)) return V_NIL;
            cstr sp = SS(it);
            cstr eq = strchr(sp, '=');
            char *dk = eq ? xstrdup_n(sp, (uz)(eq - sp)) : xstrdup(sp);
            mputs(dm, dk, eq ? (eq + 1) : "1");
            free(dk);
          }
          mput(optm, "defines", dm);
        } else {
          mput(optm, "defines", vdef);
        }
      }
      int pre = 1, tgt = CC_TGT_X86_64; Val *dmap = NULL;
      if (!cc_parse_opts_c("cc/build", optm, &pre, &dmap, &tgt, NULL, NULL)) return V_NIL;
      struct stat st;
      FILE *f = (stat(in_path, &st) == 0 && !S_ISDIR(st.st_mode)) ? fopen(in_path, "rb") : NULL;
      if (!f) RERR("cc/build: cannot read '%s'", in_path);
      char *src = read_stream_all(f);
      fclose(f);
      uz elen = 0;
      u8 *bin = (tgt == CC_TGT_X86_64)
        ? cc_compile_to_elf64_c(src, strlen(src), pre, dmap, &elen)
        : (tgt == CC_TGT_WINDOWS_X64)
          ? cc_compile_to_win64_pe_c(src, strlen(src), pre, dmap, &elen)
          : (tgt == CC_TGT_WASM32)
            ? cc_compile_to_wasm32_c(src, strlen(src), pre, dmap, &elen)
            : cc_compile_arm64_c(src, strlen(src), pre, dmap, tgt == CC_TGT_MACOS_ARM64 ? 1 : 0, &elen);
      free(src);
      if (!bin) return V_NIL;
      char tpath[PATH_MAX + 64];
      if (strlen(out_path) + 32 >= sizeof(tpath)) { free(bin); RERR("cc/build: output path too long"); }
      snprintf(tpath, sizeof(tpath), "%s.tmp.%ld", out_path, (long)getpid());
      if (!require_fs_root_c(tpath, 0)) { free(bin); return V_NIL; }
      int ofd = open(tpath, O_CREAT | O_WRONLY | O_EXCL, 0755);
      if (ofd < 0) { free(bin); RERR("cc/build: cannot write output file '%s'", out_path); }
      uz wr = 0;
      while (wr < elen) {
        ssize_t w = write(ofd, bin + wr, elen - wr);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) { close(ofd); unlink(tpath); free(bin); RERR("cc/build: write failed"); }
        wr += (uz)w;
      }
      close(ofd);
      free(bin);
      chmod(tpath, 0755);
      if (rename(tpath, out_path) != 0) { unlink(tpath); RERR("cc/build: failed renaming output file '%s'", out_path); }
      return mks(out_path);
    }
    if (cap_is_denied("c-compiler")) RERR("capability denied: c-compiler");
    if (!require_cap("exec") || !require_cap("fs-read") || !require_cap("fs-write")) return V_NIL;
    if (g_call_depth >= 150) RERR("recursion depth exceeded (limit: 150)");
    uz vm = g_val_roots_len;
    gc_vroot_push(args[0]);
    if (!ensure_cc_expert_env_c(name)) { g_val_roots_len = vm; return V_NIL; }
    int found = 0;
    Val *fn = env_get(g_cc_expert_env, "ccx/build", &found);
    if (!found || !fn) { g_val_roots_len = vm; RERR("cc/build: internal ccx/build missing"); }
    Val *cargs[1] = { args[0] };
    u32 saved_line = g_cur_line;
    g_call_stack[g_call_depth++] = "cc/build";
    g_gc_inhibit--;
    Val *res = callv(fn, cargs, 1, g_cc_expert_env);
    g_gc_inhibit++;
    g_call_depth--;
    g_cur_line = saved_line;
    g_val_roots_len = vm;
    return res;
  }
  return V_UNHANDLED;
}

static int do_cli_cc_c(int argc, char **argv, int start_i) {
  int ccmode = cc_wants_expert_c(argc, argv, start_i);
  if (ccmode < 0) {
    return cli_fail_c("capability denied: c-compiler", 0);
  }
  if (ccmode == 1) {
    if (!require_cap("exec") || !require_cap("fs-read") || !require_cap("fs-write")) {
      return cli_fail_c(g_err_msg, 0);
    }
  }
  if (ccmode > 0) {
    g_args_list = mkl();
    if (g_json_out) lpush(g_args_list, mks("--json"));
    if (ccmode == 2) lpush(g_args_list, mks("--no-c99"));
    for (int k = start_i; k < argc; k++) lpush(g_args_list, mks(argv[k]));
    int was_json = g_json_out;
    g_json_out = 0;
    SB(sb);
    for (int k = 0; SHIMU_CC_EXPERT_LINES[k]; k++) sb_s(&sb, SHIMU_CC_EXPERT_LINES[k]);
    eval_program(sb.data);
    free(sb.data);
    if (g_err) {
      if (was_json) emit_json_err(g_err_msg ? g_err_msg : "cc error");
      else print_err_stderr(g_err_msg);
      return 1;
    }
    return 0;
  }
  cstr out_path = NULL;
  cstr in_path = NULL;
  cstr tgt_name = NULL;
  int preamble = 1, do_run = 0;
  Val *defs = mkm();
  Val *run_args = mkl();
  int i = start_i;
  while (i < argc) {
    cstr a = argv[i];
    if (STREQ(a, "-h") || STREQ(a, "--help")) {
      printf("shimu-cc %s (runtime: c; host: %s)\n"
             "Usage: shimu-cc [options] <file.c | -> [-- run-args...]\n"
             "  --diagnose          Run C99 compiler expert recon and print findings\n"
             "  --info              Print JSON compiler expert report (host + ext + Stage-0)\n"
             "  --c99 / --host      Force full C99 compiler expert path (auto for #include/-I/-L/-l)\n"
             "  --ftlc / --no-ftlc  Force FTLC fast static compiler, or disable auto-FTLC fast path\n"
             "  --stage0            Force built-in zero-GCC Stage-0 C0 compiler\n"
             "  --stage1            Force embedded zero-GCC self-hosting Stage-1 C89 compiler + libc\n"
             "  --stage2            Force embedded zero-GCC self-hosting Stage-2 C99-subset compiler (5 targets incl. wasm32)\n"
             "  --reactor           Stage-2 wasm32: library module with zero imports (default: WASI Preview 1 command)\n"
             "  --long64            Stage-2 wasm32: 64-bit long (default: 32-bit long, ILP32)\n"
             "  --cache <name>      Content-hashed C99 build cache (prints binary path)\n"
             "  --compiler <bin>    Explicit C99 compiler override\n"
             "  -o <out>            Output executable path (default: a.out)\n"
             "  -I/-L/-l/-D/-O/-std Standard C99 include, library, define, opt, and standard flags\n"
             "  --target <target>   linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64 | wasm32 (built-in Stage-0 or Stage-2)\n"
             "  --no-preamble       Stage-0: omit built-in zero-libc runtime (-nostdlib/-ffreestanding)\n"
             "  --run               Compile and immediately execute on matching host\n"
             "  -v, --version       Print compiler version and supported targets\n"
             "  -h, --help          Show this help\n", SHIMU_VERSION, cc_host_target_name_c());
      return 0;
    } else if (STREQ(a, "-v") || STREQ(a, "--version")) {
      printf("shimu-cc %s (runtime: c; host: %s; targets: linux-x86_64, linux-arm64, macos-arm64, windows-x86_64, wasm32)\n",
             SHIMU_VERSION, cc_host_target_name_c());
      return 0;
    } else if (STREQ(a, "--stage0")) {
      i++;
    } else if (STREQ(a, "-o")) {
      if (++i >= argc) return cli_fail_c("shimu-cc: -o requires an output path", 0);
      out_path = argv[i++];
    } else if (strncmp(a, "-o", 2) == 0 && a[2]) {
      out_path = a + 2; i++;
    } else if (STREQ(a, "-D") || (strncmp(a, "-D", 2) == 0 && a[2])) {
      cstr spec = a[2] ? (a + 2) : (++i < argc ? argv[i] : NULL);
      if (!spec) return cli_fail_c("shimu-cc: -D requires NAME[=VAL]", 0);
      i++;
      cstr eq = strchr(spec, '=');
      char *dk = eq ? xstrdup_n(spec, (uz)(eq - spec)) : xstrdup(spec);
      cstr dv = eq ? (eq + 1) : "1";
      mputs(defs, dk, dv);
      free(dk);
    } else if (STREQ(a, "--target") || STREQ(a, "-target")) {
      if (++i >= argc) return cli_fail_c("shimu-cc: --target requires a target name", 0);
      tgt_name = argv[i++];
    } else if (strncmp(a, "--target=", 9) == 0) {
      tgt_name = a + 9; i++;
    } else if (STREQ(a, "--no-preamble") || STREQ(a, "-nostdlib") || STREQ(a, "-ffreestanding")) {
      preamble = 0; i++;
    } else if (STREQ(a, "--run")) {
      do_run = 1; i++;
    } else if (STREQ(a, "--")) {
      i++;
      if (!in_path && i < argc) in_path = argv[i++];
      while (i < argc) lpush(run_args, mks(argv[i++]));
      break;
    } else if (STREQ(a, "-")) {
      if (in_path) return cli_fail_c("shimu-cc: multiple input files not supported", 0);
      in_path = "-"; i++;
    } else if (a[0] == '-') {
      if (a[1] == 'O' || a[1] == 'g' || a[1] == 'W' || a[1] == 'f' || a[1] == 'm' ||
          STREQ(a, "-s") || STREQ(a, "-pipe") || STREQ(a, "-static") ||
          STREQ(a, "-pie") || STREQ(a, "-pthread") || strncmp(a, "-std=", 5) == 0) {
        i++;
      } else {
        char em[256];
        snprintf(em, sizeof(em), "shimu-cc: unsupported option '%s'", a);
        return cli_fail_c(em, 0);
      }
    } else if (!in_path) {
      in_path = a; i++;
    } else if (do_run) {
      while (i < argc) lpush(run_args, mks(argv[i++]));
      break;
    } else {
      return cli_fail_c("shimu-cc: multiple input files not supported", 0);
    }
  }
  if (!in_path) return cli_fail_c("shimu-cc: no input file", 0);

  cstr h_tgt = cc_host_target_name_c();
  if (!tgt_name) tgt_name = STREQ(h_tgt, "unknown") ? "linux-x86_64" : h_tgt;
  if (!out_path) out_path = STREQ(tgt_name, "windows-x86_64") ? "a.exe" : (STREQ(tgt_name, "wasm32") ? "a.wasm" : "a.out");
  Val *optm = mkm();
  mputs(optm, "target", tgt_name);
  mput(optm, "preamble", preamble ? V_TRUE : V_FALSE);
  if (ML(defs) > 0) mput(optm, "defines", defs);
  int pre = 1, tgt = CC_TGT_X86_64; Val *dmap = NULL;
  if (!cc_parse_opts_c("shimu-cc", optm, &pre, &dmap, &tgt, NULL, NULL)) return cli_fail_c(g_err_msg, 0);

  char *src = NULL;
  if (STREQ(in_path, "-")) {
    src = read_stream_all(stdin);
  } else {
    if (!require_cap("fs-read") || !require_fs_root_c(in_path, 1)) return cli_fail_c(g_err_msg, 0);
    struct stat st;
    FILE *f = (stat(in_path, &st) == 0 && !S_ISDIR(st.st_mode)) ? fopen(in_path, "rb") : NULL;
    if (!f) {
      char em[PATH_MAX + 32];
      snprintf(em, sizeof(em), "shimu-cc: cannot read '%s'", in_path);
      return cli_fail_c(em, 0);
    }
    src = read_stream_all(f);
    fclose(f);
  }

  if (do_run) {
    if (LL(run_args) > 0) mput(optm, "args", run_args);
    Val *ca[2] = { mks(src), optm };
    free(src);
    Val *res = call_builtin_cc_c("cc/exec", ca, 2, g_root_env);
    if (g_err) return cli_fail_c(g_err_msg, 0);
    if (g_json_out) return emit_json_ok(res);
    int fo = 0, fe = 0, fc = 0;
    Val *vo = mget(res, "out", &fo), *ve = mget(res, "err", &fe), *vc = mget(res, "code", &fc);
    if (fo && vo->type == T_STR && vo->u.str.len > 0) fwrite(vo->u.str.s, 1, vo->u.str.len, stdout);
    if (fe && ve->type == T_STR && ve->u.str.len > 0) fwrite(ve->u.str.s, 1, ve->u.str.len, stderr);
    return (fc && vc->type == T_INT) ? (int)vc->u.i : 0;
  }

  if (!require_cap("fs-write") || !require_fs_root_c(out_path, 1)) { free(src); return cli_fail_c(g_err_msg, 0); }
  uz elen = 0;
  u8 *bin = (tgt == CC_TGT_X86_64)
    ? cc_compile_to_elf64_c(src, strlen(src), pre, dmap, &elen)
    : (tgt == CC_TGT_WINDOWS_X64)
      ? cc_compile_to_win64_pe_c(src, strlen(src), pre, dmap, &elen)
      : (tgt == CC_TGT_WASM32)
        ? cc_compile_to_wasm32_c(src, strlen(src), pre, dmap, &elen)
        : cc_compile_arm64_c(src, strlen(src), pre, dmap, tgt == CC_TGT_MACOS_ARM64 ? 1 : 0, &elen);
  free(src);
  if (!bin) return cli_fail_c(g_err_msg, 0);

  char tpath[PATH_MAX + 32];
  snprintf(tpath, sizeof(tpath), "%s.tmp.%ld", out_path, (long)getpid());
  if (!require_fs_root_c(tpath, 0)) { free(bin); return cli_fail_c(g_err_msg, 0); }
  int fd = open(tpath, O_CREAT | O_WRONLY | O_EXCL, 0755);
  if (fd < 0) { free(bin); return cli_fail_c("shimu-cc: cannot write output file", 0); }
  uz wr = 0;
  while (wr < elen) {
    ssize_t w = write(fd, bin + wr, elen - wr);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) { close(fd); unlink(tpath); free(bin); return cli_fail_c("shimu-cc: write failed", 0); }
    wr += (uz)w;
  }
  close(fd);
  free(bin);
  chmod(tpath, 0755);
  if (rename(tpath, out_path) != 0) { unlink(tpath); return cli_fail_c("shimu-cc: failed renaming output file", 0); }
  if (g_json_out) {
    Val *rm = mkm();
    mput(rm, "ok", V_TRUE);
    mputs(rm, "path", out_path);
    mputs(rm, "target", tgt_name);
    mputi(rm, "bytes", (i64)elen);
    return emit_json_ok(rm);
  }
  return 0;
}

#if !defined(__wasm__)
int main(int argc, char **argv) {
  init_carrier_dir_c(argc > 0 ? argv[0] : NULL);
#ifdef SHIMU_HAS_BUNDLED_SCRIPT
  if (1) {
#ifdef SHIMU_BUNDLED_ALLOW
    if (!set_sandbox_allow_c(SHIMU_BUNDLED_ALLOW)) return 2;
#endif
#ifdef SHIMU_BUNDLED_DENY
    if (!set_sandbox_deny_c(SHIMU_BUNDLED_DENY)) return 2;
#endif
#ifdef SHIMU_BUNDLED_FS_ROOT
    if (!set_fs_root_c(SHIMU_BUNDLED_FS_ROOT)) return 2;
#endif
    vm_init();
    for (int bi = 1; bi < argc; bi++) lpush(g_args_list, mks(argv[bi]));
#ifdef SHIMU_BUNDLED_MD
    eval_markdown_doc((const char *)SHIMU_BUNDLED_SRC);
#else
    eval_program((const char *)SHIMU_BUNDLED_SRC);
#endif
    if (g_err) { print_err_stderr(g_err_msg); return 1; }
    return 0;
  }
#endif
  cstr mode = "auto";
  int is_md = 0;
  int is_update = 0;
  int is_check = 0;
  int cc_start = 0;
  cstr cmd_name = NULL;
  cstr spec_mode = NULL;
  cstr spec_arg = NULL;
  cstr install_dir = NULL;
  int install_dry = 0, install_yes = 0, install_simple = 0, install_kernel_only = 0;
  cstr boot_path = NULL;
  cstr bundle_src = NULL;
  cstr bundle_out = NULL;
  cstr code = NULL;
  cstr file = NULL;
  g_json_out = 0;
  g_trace_path = NULL;
  int i = 1;
  while (i < argc) {
    if (STREQ(argv[i], "--pure-sh") || STREQ(argv[i], "--shivm") || STREQ(argv[i], "--win-native")) {
#if defined(__shivm__)
      i++;
#else
      fprintf(stderr, "shimu-native: already running compiled C runtime (invoke shimu script for --pure-sh)\n");
      return 2;
#endif
    } else if (STREQ(argv[i], "--cc")) {
      mode = "cc"; cc_start = ++i; break;
    } else if (STREQ(argv[i], "-x")) {
      if (++i >= argc) { fprintf(stderr, "shimu: -x requires <cmd>\n"); return 2; }
      mode = "cmd"; cmd_name = argv[i++]; break;
    } else if (STREQ(argv[i], "--bootstrap")) {
      mode = "bootstrap"; i++;
      if (i < argc && argv[i][0] != '-') boot_path = argv[i++];
    } else if (STREQ(argv[i], "--install-expert")) {
      mode = "install-expert"; i++; break;
    } else if (STREQ(argv[i], "--install")) {
      mode = "install"; i++;
      while (i < argc) {
        if (STREQ(argv[i], "--yes") || STREQ(argv[i], "-y")) { install_yes = 1; i++; }
        else if (STREQ(argv[i], "--dry-run")) { install_dry = 1; i++; }
        else if (STREQ(argv[i], "--simple")) { install_simple = 1; i++; }
        else if (STREQ(argv[i], "--kernel-only")) { install_kernel_only = 1; i++; }
        else if (STREQ(argv[i], "--json")) { g_json_out = 1; i++; }
        else if (STREQ(argv[i], "--")) {
          i++;
          if (i < argc && !install_dir) install_dir = argv[i++];
          break;
        } else if (argv[i][0] == '-') {
          break;
        } else if (!install_dir) {
          install_dir = argv[i++];
        } else {
          break;
        }
      }
    } else if (STREQ(argv[i], "--json")) {
      g_json_out = 1; i++;
    } else if (STREQ(argv[i], "--allow")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --allow requires an argument\n"); return 2; }
      if (!set_sandbox_allow_c(argv[i++])) return 2;
    } else if (STREQ(argv[i], "--deny")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --deny requires an argument\n"); return 2; }
      if (!set_sandbox_deny_c(argv[i++])) return 2;
    } else if (STREQ(argv[i], "--fs-root")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --fs-root requires a directory\n"); return 2; }
      if (!set_fs_root_c(argv[i++])) return 2;
    } else if (STREQ(argv[i], "--trace-effects")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --trace-effects requires a path (or -)\n"); return 2; }
      g_trace_path = argv[i++];
    } else if (STREQ(argv[i], "--ipc-fds")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --ipc-fds requires <rfd>,<wfd>\n"); return 2; }
      if (!set_ipc_fds_c(argv[i++])) return 2;
    } else if (STREQ(argv[i], "--bundle")) {
      if (i + 2 >= argc) { fprintf(stderr, "shimu: --bundle requires <script> <out>\n"); return 2; }
      mode = "bundle"; bundle_src = argv[i + 1]; bundle_out = argv[i + 2]; i += 3;
    } else if (STREQ(argv[i], "--mcp")) {
      if (++i >= argc) { fprintf(stderr, "shimu: --mcp requires <script>\n"); return 2; }
      mode = "mcp"; file = argv[i++];
    } else if (STREQ(argv[i], "-e")) {
      if (++i >= argc) { fprintf(stderr, "shimu: -e requires an argument\n"); return 2; }
      mode = "eval"; code = argv[i++];
    } else if (STREQ(argv[i], "-p")) {
      if (++i >= argc) { fprintf(stderr, "shimu: -p requires an argument\n"); return 2; }
      mode = "print"; code = argv[i++];
    } else if (STREQ(argv[i], "--md")) {
      is_md = 1; i++;
    } else if (STREQ(argv[i], "--update")) {
      is_update = 1; i++;
    } else if (STREQ(argv[i], "--check")) {
      is_check = 1; i++;
    } else if (STREQ(argv[i], "--repl")) {
      mode = "repl"; i++;
    } else if (STREQ(argv[i], "--verify")) {
      fprintf(stderr, "shimu-native: --verify checks the portable shimu script (run shimu --verify)\n");
      return 2;
    } else if (STREQ(argv[i], "--caps")) {
      mode = "caps"; i++;
    } else if (STREQ(argv[i], "--spec")) {
      mode = "spec"; i++;
      if (i < argc) {
        if (STREQ(argv[i], "--brief")) { spec_mode = "brief"; i++; }
        else if (STREQ(argv[i], "--search")) {
          if (++i >= argc) { fprintf(stderr, "shimu: --spec --search requires a query\n"); return 2; }
          spec_mode = "search"; spec_arg = argv[i++];
        } else if (argv[i][0] != '-') {
          spec_mode = "ns"; spec_arg = argv[i++];
        }
      }
    } else if (STREQ(argv[i], "--build-id")) {
      printf("%s\n", SHIMU_BUILD_ID);
      return 0;
    } else if (STREQ(argv[i], "--version")) {
#if defined(__shivm__)
      printf("shimu %s (runtime: shivm)\n", SHIMU_VERSION);
#else
      printf("shimu %s (runtime: c)\n", SHIMU_VERSION);
#endif
      return 0;
    } else if (STREQ(argv[i], "-h") || STREQ(argv[i], "--help")) {
      print_usage();
      return 0;
    } else if (STREQ(argv[i], "-")) {
      if (STREQ(mode, "eval") || STREQ(mode, "print") || STREQ(mode, "mcp")) {
        break;
      } else if (!STREQ(mode, "auto")) {
        fprintf(stderr, "shimu: unexpected argument for --%s: %s\n", mode, argv[i]);
        return 2;
      }
      mode = "stdin"; i++; break;
    } else if (STREQ(argv[i], "--")) {
      i++;
      if (STREQ(mode, "auto") && i < argc) {
        file = argv[i++]; mode = "file";
      } else if (!STREQ(mode, "auto") && !STREQ(mode, "eval") && !STREQ(mode, "print") && !STREQ(mode, "mcp") && i < argc) {
        fprintf(stderr, "shimu: unexpected argument for --%s: %s\n", mode, argv[i]);
        return 2;
      }
      break;
    } else if (argv[i][0] == '-') {
      fprintf(stderr, "shimu: unknown option: %s\n", argv[i]);
      return 2;
    } else if (STREQ(mode, "eval") || STREQ(mode, "print") || STREQ(mode, "mcp")) {
      break;
    } else if (!STREQ(mode, "auto")) {
      fprintf(stderr, "shimu: unexpected argument for --%s: %s\n", mode, argv[i]);
      return 2;
    } else {
      file = argv[i++]; mode = "file"; break;
    }
  }

  vm_init();
  for (; i < argc; i++) lpush(g_args_list, mks(argv[i]));

  if (STREQ(mode, "cc")) {
    return do_cli_cc_c(argc, argv, cc_start);
  }
  if (STREQ(mode, "cmd")) {
    if (!require_cap("fs-read")) {
      if (g_json_out) emit_json_err(g_err_msg);
      else print_err_stderr(g_err_msg);
      return 1;
    }
    char ppath[PATH_MAX + 128];
    if (!cmd_name || !valid_cmd_name_c(cmd_name, strlen(cmd_name))) {
      char msg[256];
      snprintf(msg, sizeof(msg), "invalid command name '%s' (must match ^[a-z][a-z0-9_-]{0,31}$)", cmd_name ? cmd_name : "");
      return cli_fail_c(msg, 0);
    }
    if (!resolve_cmd_c(cmd_name, strlen(cmd_name), ppath, sizeof(ppath), NULL, 1)) {
      char msg[256];
      snprintf(msg, sizeof(msg), "unknown command '%s' (run 'shimu -x cmds' to list commands)", cmd_name);
      return cli_fail_c(msg, 0);
    }
    struct stat st;
    FILE *f = (stat(ppath, &st) == 0 && !S_ISDIR(st.st_mode)) ? fopen(ppath, "rb") : NULL;
    if (!f) {
      char msg[sizeof(ppath) + 32];
      snprintf(msg, sizeof(msg), "cannot read command file: %s", ppath);
      return cli_fail_c(msg, 0);
    }
    char *src = read_stream_all(f);
    fclose(f);
    script_path_push_c(ppath);
    int rc = cli_run_source_c(src, is_check, 0, 0);
    script_path_pop_c();
    free(src);
    return rc;
  }
  if (STREQ(mode, "caps")) {
    char *j = val_to_json(build_caps_map());
    printf("%s\n", j);
    free(j);
    return 0;
  }
  if (STREQ(mode, "spec")) {
    char *j = val_to_json(build_spec_scoped_c(spec_mode, spec_arg));
    printf("%s\n", j);
    free(j);
    return 0;
  }
  if (STREQ(mode, "bundle")) {
    int b_ha = g_sandbox_has_allow;
    char *b_al = g_sandbox_allow;
    char *b_dn = g_sandbox_deny;
    char *b_fsr = g_fs_root;
    g_sandbox_has_allow = 0; g_sandbox_allow = NULL; g_sandbox_deny = NULL; g_fs_root = NULL;
    Val *r = do_self_bundle_c(bundle_src, bundle_out, "c", b_ha, b_al, b_dn, is_md, b_fsr, NULL);
    free(b_al); free(b_dn); free(b_fsr);
    if (g_err) {
      if (g_json_out) emit_json_err(g_err_msg);
      else print_err_stderr(g_err_msg);
      return 1;
    }
    if (g_json_out) return emit_json_ok(r);
    int found = 0;
    Val *bp = mget(r, "path", &found);
    printf("Bundled standalone executable (c): %s\n", (found && bp->type == T_STR) ? SS(bp) : bundle_out);
    return 0;
  }
  if (STREQ(mode, "bootstrap")) {
    Val *r = do_self_bootstrap_c(boot_path, !g_json_out);
    if (g_err) {
      if (g_json_out) emit_json_err(g_err_msg);
      else fprintf(stderr, "shimu error: %s\n", g_err_msg);
      return 1;
    }
    if (g_json_out) return emit_json_ok(r);
    return 0;
  }
  if (STREQ(mode, "install-expert")) {
    g_json_out = 0;
    SB(sb);
    for (int k = 0; SHIMU_INSTALL_EXPERT_LINES[k]; k++) sb_s(&sb, SHIMU_INSTALL_EXPERT_LINES[k]);
    eval_program(sb.data);
    free(sb.data);
    if (g_err) { print_err_stderr(g_err_msg); return 1; }
    return 0;
  }
  if (STREQ(mode, "install")) {
    (void)install_yes; (void)install_simple;
    if (install_dry) {
      int want_json = g_json_out;
      g_json_out = want_json ? 1 : 0;
      lpush(g_args_list, mks("--dry-run"));
      if (install_kernel_only) lpush(g_args_list, mks("--kernel-only"));
      if (want_json) lpush(g_args_list, mks("--json"));
      if (install_dir && *install_dir) {
        lpush(g_args_list, mks("--"));
        lpush(g_args_list, mks(install_dir));
      }
      SB(sb);
      for (int k = 0; SHIMU_INSTALL_EXPERT_LINES[k]; k++) sb_s(&sb, SHIMU_INSTALL_EXPERT_LINES[k]);
      eval_program(sb.data);
      free(sb.data);
      if (g_err) {
        if (want_json) { if (g_stdout_init) { g_stdout_buf.len = 0; g_stdout_buf.data[0] = '\0'; } emit_json_err(g_err_msg); }
        else print_err_stderr(g_err_msg);
        return 1;
      }
      if (want_json) {
        char *jcopy = (g_stdout_init && g_stdout_buf.len > 0) ? xstrdup_n(g_stdout_buf.data, g_stdout_buf.len) : xstrdup("");
        uz jlen = strlen(jcopy);
        if (g_stdout_init) { g_stdout_buf.len = 0; g_stdout_buf.data[0] = '\0'; }
        Val *pv = json_parse_str(jcopy, jlen);
        free(jcopy);
        if (g_err) { emit_json_err(g_err_msg); return 1; }
        return emit_json_ok(pv);
      }
      return 0;
    }
    if (!g_json_out) {
      fprintf(stderr, "shimu: compiling native binary with %s (one-time build, ~15-20s)...\n",
              (CAP_CC && *CAP_CC) ? CAP_CC : "cc");
      fflush(stderr);
    }
    Val *r = do_cli_install_c(install_dir);
    if (g_err) {
      if (g_json_out) emit_json_err(g_err_msg);
      else fprintf(stderr, "shimu error: %s\n", g_err_msg);
      return 1;
    }
    if (g_json_out) return emit_json_ok(r);
    int found = 0;
    Val *np = mget(r, "native", &found);
    if (found && np->type == T_STR) {
      printf("Installed native shimu binary: %s\n(Run portable 'shimu --install' to also install the 'shimu' launcher script.)\n", SS(np));
    }
    Val *op = mget(r, "on_path", &found);
    if (found && !is_truthy(op)) {
      char dirbuf[PATH_MAX];
      if (install_dir && *install_dir) snprintf(dirbuf, sizeof(dirbuf), "%s", install_dir);
      else default_install_dir(dirbuf, sizeof(dirbuf));
      printf("Note: %s is not in PATH. Add it to enable `#!/usr/bin/env shimu`:\n  export PATH=\"%s:$PATH\"\n", dirbuf, dirbuf);
    }
    return 0;
  }
  if (is_update) {
    if (!is_md || !STREQ(mode, "file") || is_check) {
      fprintf(stderr, "shimu: --update requires --md <file.md>\n");
      return 2;
    }
    Val *r = md_update_file_c(file);
    if (g_err) return cli_fail_c(g_err_msg, 1);
    if (g_json_out) return emit_json_ok(r);
    int f1 = 0, f2 = 0;
    Val *vb = mget(r, "blocks", &f1), *vu = mget(r, "updated", &f2);
    printf("Updated %s (%lld blocks, %lld outputs)\n", file,
           (long long)((f1 && vb->type == T_INT) ? vb->u.i : 0),
           (long long)((f2 && vu->type == T_INT) ? vu->u.i : 0));
    return 0;
  }
  if (STREQ(mode, "eval") || STREQ(mode, "print")) {
    return cli_run_source_c(code, is_check, is_md, STREQ(mode, "print"));
  }
  if (STREQ(mode, "file")) {
    struct stat st;
    FILE *f = (stat(file, &st) == 0 && !S_ISDIR(st.st_mode)) ? fopen(file, "rb") : NULL;
    if (!f) {
      char msg[PATH_MAX + 32];
      snprintf(msg, sizeof(msg), "cannot read file: %s", file);
      return cli_fail_c(msg, 0);
    }
    char *src = read_stream_all(f);
    fclose(f);
    script_path_push_c(file);
    int rc = cli_run_source_c(src, is_check, is_md, 0);
    script_path_pop_c();
    free(src);
    return rc;
  }
  if (STREQ(mode, "mcp")) {
    struct stat st;
    FILE *f = (stat(file, &st) == 0 && !S_ISDIR(st.st_mode)) ? fopen(file, "rb") : NULL;
    if (!f) {
      char msg[PATH_MAX + 32];
      snprintf(msg, sizeof(msg), "cannot read file: %s", file);
      return cli_fail_c(msg, 0);
    }
    char *src = read_stream_all(f);
    fclose(f);
    if (is_check) {
      int rc = check_syntax_c(src, is_md);
      free(src);
      return rc;
    }
    script_path_push_c(file);
    Val *r = is_md ? eval_markdown_doc(src) : eval_program(src);
    script_path_pop_c();
    free(src);
    if (g_err) return cli_fail_c(g_err_msg, 1);
    if (r->type != T_MAP) return cli_fail_c("--mcp: script must return a tools map or {\"tools\": map}", 0);
    Val *tools = r;
    Val *opts = NULL;
    int ft = 0, fh = 0;
    Val *tc = mget(r, "tools", &ft);
    if (ft && tc->type == T_MAP) {
      mget(tc, "handler", &fh);
      if (!fh) {
        int env_ok = 1;
        for (uz mi = 0; mi < ML(r); mi++) {
          cstr mk = MK(r, mi);
          if (!STREQ(mk, "tools") && !STREQ(mk, "name") && !STREQ(mk, "version")) { env_ok = 0; break; }
        }
        if (env_ok) { tools = tc; opts = r; }
      }
    }
    do_mcp_serve_c(tools, opts, g_root_env);
    if (g_err) return cli_fail_c(g_err_msg, 1);
    return 0;
  }
  if (!STREQ(mode, "repl") && (STREQ(mode, "stdin") || !isatty(STDIN_FILENO) || is_md || is_check)) {
    char *src = read_stream_all(stdin);
    int rc = cli_run_source_c(src, is_check, is_md, 0);
    free(src);
    return rc;
  }

  printf("shimu %s (runtime: c) - :help for commands, Ctrl-D to exit\n", SHIMU_VERSION);
  Env *repl_env = env_new(g_root_env);
  uz em_repl = g_env_roots_len;
  gc_eroot_push(repl_env);
  SB(acc);
  int r_depth = 0, r_in_str = 0, r_esc = 0, r_dangling = 0;
  for (;;) {
    printf("%s", acc.len > 0 ? "... " : "shimu[" SHIMU_RUNTIME_NAME "]> ");
    fflush(stdout);
    SB(lsb);
    int got_any = 0, hit_eof = 0;
    for (;;) {
      errno = 0;
      int ch = fgetc(stdin);
      if (ch == EOF) {
        if (ferror(stdin) && errno == EINTR) { clearerr(stdin); continue; }
        hit_eof = 1;
        break;
      }
      got_any = 1;
      if (ch == '\0') continue; /* match POSIX sh read NUL behavior */
      sb_c(&lsb, (char)ch);
      if (ch == '\n') break;
    }
    if (!got_any) {
      free(lsb.data);
      if (acc.len > 0) {
        g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
        Val *forms = parse_program(acc.data);
        if (g_err) { print_err_stderr(g_err_msg); }
        else if (LL(forms) > 0) {
          uz vm_re = g_val_roots_len;
          gc_vroot_push(forms);
          Val *r = V_NIL;
          FOR(fi, LL(forms)) {
            gc_maybe_collect_c();
            r = eval_node(LI(forms, fi), repl_env);
            if (g_err) break;
            if (g_ctrl) { rerr_stray_ctrl_c(); break; }
          }
          g_val_roots_len = vm_re;
          if (g_err) print_err_stderr(g_err_msg);
          else { char *s = v2s(r, 1); if (g_err) print_err_stderr(g_err_msg); else printf("%s\n", s); free(s); }
        }
      }
      break;
    }
    /* Trim leading/trailing whitespace on line to detect REPL commands */
    uz ls = 0, le = lsb.len;
    while (le > ls && (lsb.data[le - 1] == '\n' || lsb.data[le - 1] == '\r' || lsb.data[le - 1] == ' ' || lsb.data[le - 1] == '\t')) le--;
    while (ls < le && (lsb.data[ls] == ' ' || lsb.data[ls] == '\t')) ls++;
    uz tlen = le - ls;
    cstr tstr = lsb.data + ls;
    if (!r_in_str && tlen == 6 && memcmp(tstr, ":clear", 6) == 0) {
      acc.len = 0; acc.data[0] = '\0';
      r_depth = 0; r_in_str = 0; r_esc = 0; r_dangling = 0;
      free(lsb.data);
      if (hit_eof) break;
      continue;
    }
    if (acc.len == 0) {
      if (tlen == 0) { free(lsb.data); if (hit_eof) break; continue; }
      if (tstr[0] == ':') {
        if ((tlen == 5 && memcmp(tstr, ":quit", 5) == 0) || (tlen == 2 && memcmp(tstr, ":q", 2) == 0)) {
          free(lsb.data); free(acc.data); return 0;
        } else if (tlen == 5 && memcmp(tstr, ":help", 5) == 0) {
          printf("REPL commands:\n"
                 "  :help       Show this help\n"
                 "  :caps       Show available capabilities (JSON)\n"
                 "  :env        List user-defined bindings in this session\n"
                 "  :clear      Clear pending multi-line input buffer\n"
                 "  :reset      Reset user-defined bindings in this session\n"
                 "  :quit, :q   Exit REPL\n");
        } else if (tlen == 5 && memcmp(tstr, ":caps", 5) == 0) {
          char *j = val_to_json(build_caps_map());
          printf("%s\n", j);
          free(j);
        } else if (tlen == 4 && memcmp(tstr, ":env", 4) == 0) {
          uz en = repl_env->len;
          cstr *ks = (cstr *)xcalloc(en ? en : 1, sizeof(cstr));
          FOR(ki, en) ks[ki] = repl_env->keys[ki];
          if (en > 1) qsort(ks, en, sizeof(cstr), toml_cmp_cstr_c);
          putchar('(');
          FOR(ki, en) { if (ki > 0) putchar(' '); fputs(ks[ki], stdout); }
          printf(")\n");
          free(ks);
        } else if (tlen == 6 && memcmp(tstr, ":reset", 6) == 0) {
          repl_env = env_new(g_root_env);
          g_env_roots[em_repl] = repl_env;
        } else {
          fprintf(stderr, "Unknown REPL command: %.*s (try :help)\n", (int)tlen, tstr);
        }
        free(lsb.data);
        if (hit_eof) break;
        continue;
      }
    }
    /* Strip trailing \r before \n for CRLF parity */
    uz alen = lsb.len;
    if (alen >= 2 && lsb.data[alen - 1] == '\n' && lsb.data[alen - 2] == '\r') {
      lsb.data[alen - 2] = '\n'; alen--;
    } else if (alen >= 1 && lsb.data[alen - 1] == '\r') {
      alen--;
    }
    sb_n(&acc, lsb.data, alen);
    if (acc.len == 0 || acc.data[acc.len - 1] != '\n') sb_c(&acc, '\n');
    /* Incrementally scan the newly appended line */
    int in_com = 0;
    for (uz k = 0; k < alen; k++) {
      char ch = lsb.data[k];
      if (in_com) { if (ch == '\n') in_com = 0; continue; }
      if (r_in_str) {
        if (r_esc) r_esc = 0;
        else if (ch == '\\') r_esc = 1;
        else if (ch == '"') { r_in_str = 0; r_dangling = 0; }
      } else {
        if (ch == ';') in_com = 1;
        else if (ch == '"') { r_in_str = 1; r_dangling = 0; }
        else if (ch == '(') { r_depth++; r_dangling = 0; }
        else if (ch == ')') { r_depth--; r_dangling = 0; if (r_depth < 0) break; }
        else if (ch == '\'' || ch == '`' || ch == ',') { r_dangling = 1; }
        else if (ch == '@' && r_dangling) { r_dangling = 1; }
        else if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') { r_dangling = 0; }
      }
    }
    free(lsb.data);
    if (!hit_eof && (r_in_str || r_depth > 0 || r_dangling)) continue;
    g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
    Val *forms = parse_program(acc.data);
    acc.len = 0; acc.data[0] = '\0';
    r_depth = 0; r_in_str = 0; r_esc = 0; r_dangling = 0;
    if (g_err) {
      print_err_stderr(g_err_msg);
    } else if (LL(forms) > 0) {
      uz vm_rf = g_val_roots_len;
      gc_vroot_push(forms);
      Val *r = V_NIL;
      FOR(fi, LL(forms)) {
        gc_maybe_collect_c();
        r = eval_node(LI(forms, fi), repl_env);
        if (g_err) break;
        if (g_ctrl) { rerr_stray_ctrl_c(); break; }
      }
      g_val_roots_len = vm_rf;
      if (g_err) {
        print_err_stderr(g_err_msg);
      } else {
        char *s = v2s(r, 1);
        if (g_err) print_err_stderr(g_err_msg);
        else printf("%s\n", s);
        free(s);
      }
    }
    if (hit_eof) break;
  }
  free(acc.data);
  printf("\n");
  return 0;
}
#else
/* ==========================================================================
 * Tier-1 WebAssembly Reactor ABI (shimu.wasm)
 * Zero-copy linear-memory bridge for browsers, Node.js, and Wasm hosts.
 * ========================================================================== */
static StrBuf g_wasm_out;
static int g_wasm_out_init = 0;
static int g_wasm_vm_ready = 0;

__attribute__((export_name("shimu_wasm_alloc")))
void *shimu_wasm_alloc(uz n) {
  return malloc(n ? n : 1u);
}

__attribute__((export_name("shimu_wasm_free")))
void shimu_wasm_free(void *p) {
  free(p);
}

__attribute__((export_name("shimu_wasm_init")))
int shimu_wasm_init(const char *allow_csv, uz allow_len) {
  if (!g_wasm_out_init) { sb_init(&g_wasm_out); g_wasm_out_init = 1; }
  if (g_wasm_vm_ready) return 1;
  init_carrier_dir_c("/shimu");
  if (allow_csv && allow_len > 0) {
    char *ac = (char *)malloc(allow_len + 1u);
    if (!ac) return 0;
    memcpy(ac, allow_csv, allow_len);
    ac[allow_len] = '\0';
    int ok = set_sandbox_allow_c(ac);
    free(ac);
    if (!ok) return 0;
  }
  vm_init();
  g_stdout_capture = 1;
  g_wasm_vm_ready = 1;
  return 1;
}

__attribute__((export_name("shimu_wasm_eval")))
int shimu_wasm_eval(const char *code, uz clen) {
  if (!g_wasm_vm_ready) shimu_wasm_init(NULL, 0);
  g_wasm_out.len = 0; g_wasm_out.data[0] = '\0';
  g_stdout_buf.len = 0; g_stdout_buf.data[0] = '\0';
  g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
  g_ctrl = CTRL_NONE; g_ctrl_val = V_NIL;

  char *src = (char *)malloc(clen + 1u);
  if (!src) { sb_s(&g_wasm_out, "{\"ok\":false,\"error\":\"oom\"}"); return 0; }
  if (clen) memcpy(src, code, clen);
  src[clen] = '\0';

  Val *r = eval_program_in(src, g_root_env);
  free(src);

  if (g_err) {
    sb_s(&g_wasm_out, "{\"ok\":false,\"error\":");
    sb_push_json_str(&g_wasm_out, g_err_msg ? g_err_msg : "error", g_err_msg ? strlen(g_err_msg) : 5u);
    if (g_stdout_buf.len > 0) {
      sb_s(&g_wasm_out, ",\"stdout\":");
      sb_push_json_str(&g_wasm_out, g_stdout_buf.data, g_stdout_buf.len);
    }
    sb_c(&g_wasm_out, '}');
    gc_maybe_collect_c();
    return 0;
  }
  char *j = val_to_json(r);
  if (!j) {
    /* Top-level defn/fn returns a closure that isn't JSON-encodable: succeed with null */
    g_err = 0; free(g_err_msg); g_err_msg = NULL; clear_err_trace();
    sb_s(&g_wasm_out, "{\"ok\":true,\"value\":null");
  } else {
    sb_s(&g_wasm_out, "{\"ok\":true,\"value\":");
    sb_s(&g_wasm_out, j);
    free(j);
  }
  if (g_stdout_buf.len > 0) {
    sb_s(&g_wasm_out, ",\"stdout\":");
    sb_push_json_str(&g_wasm_out, g_stdout_buf.data, g_stdout_buf.len);
  }
  sb_c(&g_wasm_out, '}');
  gc_maybe_collect_c();
  return 1;
}

__attribute__((export_name("shimu_wasm_out_ptr")))
const char *shimu_wasm_out_ptr(void) { return g_wasm_out_init ? g_wasm_out.data : ""; }

__attribute__((export_name("shimu_wasm_out_len")))
uz shimu_wasm_out_len(void) { return g_wasm_out_init ? g_wasm_out.len : 0u; }

__attribute__((export_name("shimu_wasm_fb_ptr")))
const u8 *shimu_wasm_fb_ptr(void) { return g_wasm_rgba; }

__attribute__((export_name("shimu_wasm_fb_w")))
int shimu_wasm_fb_w(void) { return g_wasm_fb_w; }

__attribute__((export_name("shimu_wasm_fb_h")))
int shimu_wasm_fb_h(void) { return g_wasm_fb_h; }

__attribute__((export_name("shimu_wasm_fb_seq")))
u32 shimu_wasm_fb_seq(void) { return g_wasm_fb_seq; }
#endif
