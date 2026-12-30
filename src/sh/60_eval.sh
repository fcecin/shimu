# @doc-module Tree-Walking Evaluator, Closures & Macros
# @doc-desc Evaluates S-expression ASTs with lexical scoping, variadic closures, AST macros, quasiquote/unquote-splicing, try/catch error propagation, stack traces, bounded recursion (150 closure call / 650 eval depth limits), and shared-session Markdown execution.
# @doc-c-peer src/c/30_eval_cli.c
bind_fn_params_sh() {
  # bind_fn_params_sh <cenv> <params_lid> <args_lid> <who>
  _bf_ce=$1; _bf_p=$2; _bf_a=$3; _bf_who=$4
  eval "_pn=\$VL_$_bf_p; _an=\$VL_$_bf_a"
  _pi=0; _ai=0
  while [ "$_pi" -lt "$_pn" ]; do
    lget _psym "$_bf_p" "$_pi"
    eval "_pname=\$VV_$_psym; _psid=\$VS_$_psym"
    if [ "$_pname" = "&" ]; then
      _pi=$((_pi + 1))
      if [ "$_pi" -ge "$_pn" ]; then
        rerr "fn: missing rest parameter name after &"
        return 1
      fi
      lget _rsym "$_bf_p" "$_pi"
      eval "_rsid=\$VS_$_rsym"
      mkl; _rlist=$RET
      while [ "$_ai" -lt "$_an" ]; do
        lget _av "$_bf_a" "$_ai"
        lpush "$_rlist" "$_av"
        _ai=$((_ai + 1))
      done
      env_def "$_bf_ce" "$_rsid" "$_rlist"
      _pi=$((_pi + 1))
      break
    fi
    if [ "$_ai" -ge "$_an" ]; then
      _req=$_pn; _isv=0; _pk=$_pi
      while [ "$_pk" -lt "$_pn" ]; do
        lget _pks "$_bf_p" "$_pk"
        eval "_pkn=\$VV_$_pks"
        if [ "$_pkn" = "&" ]; then _req=$_pk; _isv=1; break; fi
        _pk=$((_pk + 1))
      done
      if [ "$_isv" -eq 1 ]; then
        rerr "${_bf_who}: arity mismatch (expected at least $_req args, got $_an)"
      else
        rerr "${_bf_who}: arity mismatch (expected $_pn args, got $_an)"
      fi
      return 1
    fi
    lget _av "$_bf_a" "$_ai"
    env_def "$_bf_ce" "$_psid" "$_av"
    _pi=$((_pi + 1))
    _ai=$((_ai + 1))
  done
  if [ "$_ai" -lt "$_an" ]; then
    rerr "${_bf_who}: too many arguments (got $_an)"
    return 1
  fi
  return 0
}

call_closure_body() {
  # call_closure_body <fn_or_macro_vid> <args_lid> -> RET
  if [ "$CALL_DEPTH" -ge 150 ]; then
    rerr "recursion depth exceeded (limit: 150)"
    return 1
  fi
  push_sp
  eval "_params=\$VFP_$1; _body=\$VFB_$1; _fenv=\$VFE_$1"
  env_new "$_fenv"
  _cenv=$RET
  bind_fn_params_sh "$_cenv" "$_params" "$2" "fn" || { pop_sp; return 1; }
  eval "F${SP}_params=\$_params; F${SP}_fenv=\$_fenv; F${SP}_body=\$_body; F${SP}_env=\$_cenv; F${SP}_n=\$VL_$_body; F${SP}_i=0"
  eval "_fn_label=\${VFN_$1:-<fn>}"
  CALL_DEPTH=$((CALL_DEPTH + 1))
  eval "CALL_NAME_${CALL_DEPTH}=\$_fn_label"
  RET=$V_NIL
  while :; do
    eval "_bi=\$F${SP}_i; _bn=\$F${SP}_n"
    [ "$_bi" -ge "$_bn" ] && break
    eval "_cb=\$F${SP}_body; _ce=\$F${SP}_env"
    lget _expr "$_cb" "$_bi"
    eval_node "$_expr" "$_ce"
    if [ "$ERR" -ne 0 ]; then
      CALL_DEPTH=$((CALL_DEPTH - 1))
      pop_sp
      return 1
    fi
    if [ "$CTRL" -ne 0 ]; then
      if [ "$CTRL" -eq 3 ]; then
        RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0
        break
      fi
      if [ "$CTRL" -eq 4 ]; then
        _rvals=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0
        eval "_rfenv=\$F${SP}_fenv; _rparams=\$F${SP}_params"
        env_new "$_rfenv"
        _ncenv=$RET
        if ! bind_fn_params_sh "$_ncenv" "$_rparams" "$_rvals" "recur"; then
          CALL_DEPTH=$((CALL_DEPTH - 1))
          pop_sp
          return 1
        fi
        eval "F${SP}_env=\$_ncenv; F${SP}_i=0"
        RET=$V_NIL
        continue
      fi
      rerr_stray_ctrl_sh
      CALL_DEPTH=$((CALL_DEPTH - 1))
      pop_sp
      return 1
    fi
    f_inc_i
  done
  CALL_DEPTH=$((CALL_DEPTH - 1))
  pop_sp
  return 0
}

callv() {
  # callv <callee_vid> <args_lid> <caller_env>
  SH_EX=$((SH_EX + 2))
  vtype _ct "$1"
  if [ "$_ct" = "P" ]; then
    vget _cname "$1"
    if [ -n "$SHIMU_TRACE_PATH" ]; then
      push_sp
      eval "F${SP}_tn=\$_cname; F${SP}_ta=\$2"
      call_builtin "$_cname" "$2" "$3"
      _cv_rc=$?
      eval "_tn=\$F${SP}_tn; _ta=\$F${SP}_ta"
      pop_sp
      if [ "$_cv_rc" -eq 0 ] && [ "$ERR" -eq 0 ]; then
        _cv_ret=$RET
        maybe_trace_effect "$_tn" "$_ta" "$_cv_ret"
        RET=$_cv_ret
      fi
      SH_EX=$((SH_EX - 2))
      return $_cv_rc
    fi
    call_builtin "$_cname" "$2" "$3"
    _cv_rc=$?
    SH_EX=$((SH_EX - 2))
    return $_cv_rc
  elif [ "$_ct" = "F" ]; then
    call_closure_body "$1" "$2"
    _cv_rc=$?
    SH_EX=$((SH_EX - 2))
    return $_cv_rc
  else
    SH_EX=$((SH_EX - 2))
    rerr "attempt to call non-function value"
    return 1
  fi
}

qq_expand() {
  # qq_expand <form_vid> <env_id> <qq_depth> [nest_depth] -> RET
  [ "$ERR" -ne 0 ] && return 1
  [ "$CTRL" -ne 0 ] && { RET=$V_NIL; return 0; }
  _qq_nd=${4:-0}
  if [ "$_qq_nd" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "quasiquote: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  vtype _qt "$1"
  if [ "$_qt" != "L" ]; then
    RET=$1; return 0
  fi
  llen _qn "$1"
  if [ "$_qn" -eq 0 ]; then
    RET=$1; return 0
  fi
  eval "_qh=\$VL_${1}_0"
  vtype _qht "$_qh"
  if [ "$_qht" = "Y" ]; then
    vget _qhn "$_qh"
    if [ "$_qhn" = "unquote" ]; then
      if [ "$_qn" -ne 2 ]; then rerr "unquote: expected 1 arg"; return 1; fi
      eval "_qu=\$VL_${1}_1"
      if [ "$3" -eq 1 ]; then
        eval_node "$_qu" "$2"
        return $?
      fi
      push_sp
      qq_expand "$_qu" "$2" "$(($3 - 1))" "$((_qq_nd + 1))"
      pop_err && return 1
      _qv=$RET
      mkl; _ql=$RET
      mk_sym "unquote"; lpush "$_ql" "$RET"
      lpush "$_ql" "$_qv"
      RET=$_ql; pop_sp; return 0
    elif [ "$_qhn" = "quasiquote" ]; then
      if [ "$_qn" -ne 2 ]; then rerr "quasiquote: expected 1 arg"; return 1; fi
      eval "_qu=\$VL_${1}_1"
      push_sp
      qq_expand "$_qu" "$2" "$(($3 + 1))" "$((_qq_nd + 1))"
      pop_err && return 1
      _qv=$RET
      mkl; _ql=$RET
      mk_sym "quasiquote"; lpush "$_ql" "$RET"
      lpush "$_ql" "$_qv"
      RET=$_ql; pop_sp; return 0
    elif [ "$_qhn" = "unquote-splicing" ]; then
      if [ "$3" -eq 1 ]; then
        rerr "unquote-splicing: only valid inside quasiquoted list"
        return 1
      fi
      if [ "$_qn" -ne 2 ]; then rerr "unquote-splicing: expected 1 arg"; return 1; fi
      eval "_qu=\$VL_${1}_1"
      push_sp
      qq_expand "$_qu" "$2" "$(($3 - 1))" "$((_qq_nd + 1))"
      pop_err && return 1
      _qv=$RET
      mkl; _ql=$RET
      mk_sym "unquote-splicing"; lpush "$_ql" "$RET"
      lpush "$_ql" "$_qv"
      RET=$_ql; pop_sp; return 0
    fi
  fi
  push_sp
  mkl
  eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_qd=\$3; F${SP}_nd=\$((_qq_nd + 1)); F${SP}_n=\$_qn; F${SP}_out=\$RET; F${SP}_i=0"
  while f_step; do
    eval "_cnode=\$F${SP}_node; _ce=\$F${SP}_env; _cqd=\$F${SP}_qd; _cnd=\$F${SP}_nd"
    lget _el "$_cnode" "$_ci"
    vtype _elt "$_el"
    _is_sp=0
    if [ "$_cqd" -eq 1 ] && [ "$_elt" = "L" ]; then
      llen _eln "$_el"
      if [ "$_eln" -gt 0 ]; then
        eval "_elh=\$VL_${_el}_0"
        vtype _elht "$_elh"
        if [ "$_elht" = "Y" ]; then
          vget _elhn "$_elh"
          if [ "$_elhn" = "unquote-splicing" ]; then
            if [ "$_eln" -ne 2 ]; then rerr "unquote-splicing: expected 1 arg"; pop_sp; return 1; fi
            _is_sp=1
          fi
        fi
      fi
    fi
    if [ "$_is_sp" -eq 1 ]; then
      eval "_spex=\$VL_${_el}_1"
      eval_node "$_spex" "$_ce"
      pop_stop && return $((ERR != 0))
      _spv=$RET
      req_t "unquote-splicing" "$_spv" "L" || { pop_sp; return 1; }
      eval "_cout=\$F${SP}_out; _spn=\$VL_$_spv"
      _sj=0
      while [ "$_sj" -lt "$_spn" ]; do
        lget _svel "$_spv" "$_sj"
        lpush "$_cout" "$_svel"
        _sj=$((_sj + 1))
      done
    else
      qq_expand "$_el" "$_ce" "$_cqd" "$_cnd"
      pop_stop && return $((ERR != 0))
      eval "_cout=\$F${SP}_out"
      lpush "$_cout" "$RET"
    fi
    f_inc_i
  done
  eval "RET=\$F${SP}_out"
  pop_sp
  return 0
}

macroexpand_form() {
  # macroexpand_form <form_vid> <env_id> -> RET (repeatedly expands top-level macros)
  push_sp
  eval "F${SP}_cur=\$1; F${SP}_env=\$2; F${SP}_steps=0"
  while :; do
    eval "_cur=\$F${SP}_cur; _ce=\$F${SP}_env; _st=\$F${SP}_steps"
    vtype _ct "$_cur"
    if [ "$_ct" != "L" ]; then break; fi
    llen _cln "$_cur"
    if [ "$_cln" -eq 0 ]; then break; fi
    eval "_ch=\$VL_${_cur}_0"
    vtype _cht "$_ch"
    if [ "$_cht" != "Y" ]; then break; fi
    eval "_csid=\$VS_$_ch"
    if ! env_get "$_ce" "$_csid"; then break; fi
    _mval=$RET
    vtype _mvt "$_mval"
    if [ "$_mvt" != "X" ]; then break; fi
    if [ "$_st" -ge 200 ]; then
      rerr "macroexpand: expansion depth exceeded (limit: 200)"
      pop_sp; return 1
    fi
    mkl; _margs=$RET
    _mi=1
    while [ "$_mi" -lt "$_cln" ]; do
      lget _mel "$_cur" "$_mi"
      lpush "$_margs" "$_mel"
      _mi=$((_mi + 1))
    done
    call_closure_body "$_mval" "$_margs"
    pop_err && return 1
    eval "F${SP}_cur=\$RET; F${SP}_steps=\$((F${SP}_steps + 1))"
  done
  eval "RET=\$F${SP}_cur"
  pop_sp
  return 0
}

lev_sym_sh() {
  # lev_sym_sh <a> <b> -> RET=distance (inputs <=48 bytes)
  _ls_a=$1; _ls_b=$2; _ls_n=${#_ls_b}
  _ls_rem=$_ls_b; _ls_j=0
  while [ -n "$_ls_rem" ]; do
    _ls_r=${_ls_rem#?}; _ls_c=${_ls_rem%"$_ls_r"}
    eval "LDB_${_ls_j}=\$_ls_c"
    _ls_j=$((_ls_j + 1)); _ls_rem=$_ls_r
  done
  _ls_j=0
  while [ "$_ls_j" -le "$_ls_n" ]; do eval "LDP_${_ls_j}=$_ls_j"; _ls_j=$((_ls_j + 1)); done
  _ls_rem=$_ls_a; _ls_i=1
  while [ -n "$_ls_rem" ]; do
    _ls_r=${_ls_rem#?}; _ls_ac=${_ls_rem%"$_ls_r"}
    LDC_0=$_ls_i; _ls_j=1
    while [ "$_ls_j" -le "$_ls_n" ]; do
      eval "_ls_bc=\$LDB_$((_ls_j - 1))"
      [ "$_ls_ac" = "$_ls_bc" ] && _ls_cost=0 || _ls_cost=1
      eval "_ls_del=\$((LDP_${_ls_j} + 1)); _ls_ins=\$((LDC_$((_ls_j - 1)) + 1)); _ls_sub=\$((LDP_$((_ls_j - 1)) + _ls_cost))"
      _ls_best=$_ls_del
      [ "$_ls_ins" -lt "$_ls_best" ] && _ls_best=$_ls_ins
      [ "$_ls_sub" -lt "$_ls_best" ] && _ls_best=$_ls_sub
      eval "LDC_${_ls_j}=$_ls_best"
      _ls_j=$((_ls_j + 1))
    done
    _ls_j=0
    while [ "$_ls_j" -le "$_ls_n" ]; do eval "LDP_${_ls_j}=\$LDC_${_ls_j}"; _ls_j=$((_ls_j + 1)); done
    _ls_i=$((_ls_i + 1)); _ls_rem=$_ls_r
  done
  eval "RET=\$LDP_${_ls_n}"
}

rerr_unbound_sh() {
  # rerr_unbound_sh <env_id> <sym_name>
  _ru_env=$1; _ru_nm=$2; _ru_nl=${#_ru_nm}
  if [ "$_ru_nl" -lt 2 ]; then rerr "unbound symbol: $_ru_nm"; return 1; fi
  if [ "$_ru_nl" -le 4 ]; then _ru_md=1; else _ru_md=2; fi
  _ru_nb=0
  _ru_b0=""; _ru_b1=""; _ru_b2=""
  _ru_s0=99; _ru_s1=99; _ru_s2=99
  _ru_id=1
  while [ "$_ru_id" -le "$SYM_N" ]; do
    if env_get "$_ru_env" "$_ru_id"; then
      eval "_ru_c=\$SYM_NAME_${_ru_id}"
      if [ -n "$_ru_c" ] && [ "$_ru_c" != "$_ru_nm" ]; then
        _ru_cl=${#_ru_c}; _ru_sc=99
        case $_ru_c in
        *"/${_ru_nm}") _ru_sc=0 ;;
        *)
          case $_ru_nm in
          *"/${_ru_c}") _ru_sc=0 ;;
          *)
            if [ "$_ru_nl" -le 48 ] && [ "$_ru_cl" -le 48 ]; then
              if [ "$_ru_nl" -gt "$_ru_cl" ]; then _ru_df=$((_ru_nl - _ru_cl)); else _ru_df=$((_ru_cl - _ru_nl)); fi
              if [ "$_ru_df" -le "$_ru_md" ]; then
                lev_sym_sh "$_ru_nm" "$_ru_c"
                [ "$RET" -le "$_ru_md" ] && _ru_sc=$RET
              fi
            fi ;;
          esac ;;
        esac
        if [ "$_ru_sc" -le "$_ru_md" ]; then
          _ru_pos=$_ru_nb; _ru_k=0
          while [ "$_ru_k" -lt "$_ru_nb" ]; do
            eval "_ru_ks=\$_ru_s${_ru_k}; _ru_kn=\$_ru_b${_ru_k}"
            if [ "$_ru_sc" -lt "$_ru_ks" ]; then _ru_pos=$_ru_k; break
            elif [ "$_ru_sc" -eq "$_ru_ks" ]; then
              str_cmp "$_ru_c" "$_ru_kn"
              if [ "$RET" -lt 0 ]; then _ru_pos=$_ru_k; break; fi
            fi
            _ru_k=$((_ru_k + 1))
          done
          if [ "$_ru_pos" -lt 3 ]; then
            [ "$_ru_nb" -lt 3 ] && _ru_nb=$((_ru_nb + 1))
            if [ "$_ru_pos" -eq 0 ]; then
              _ru_s2=$_ru_s1; _ru_b2=$_ru_b1; _ru_s1=$_ru_s0; _ru_b1=$_ru_b0; _ru_s0=$_ru_sc; _ru_b0=$_ru_c
            elif [ "$_ru_pos" -eq 1 ]; then
              _ru_s2=$_ru_s1; _ru_b2=$_ru_b1; _ru_s1=$_ru_sc; _ru_b1=$_ru_c
            else
              _ru_s2=$_ru_sc; _ru_b2=$_ru_c
            fi
          fi
        fi
      fi
    fi
    _ru_id=$((_ru_id + 1))
  done
  if [ "$_ru_nb" -eq 0 ]; then
    rerr "unbound symbol: $_ru_nm"
  elif [ "$_ru_nb" -eq 1 ]; then
    rerr "unbound symbol: $_ru_nm (did you mean: ${_ru_b0}?)"
  elif [ "$_ru_nb" -eq 2 ]; then
    rerr "unbound symbol: $_ru_nm (did you mean: ${_ru_b0}, ${_ru_b1}?)"
  else
    rerr "unbound symbol: $_ru_nm (did you mean: ${_ru_b0}, ${_ru_b1}, ${_ru_b2}?)"
  fi
  return 1
}

eval_node() {
  # eval_node <ast_vid> <env_id> -> RET
  [ "$ERR" -ne 0 ] && return 1
  [ "$CTRL" -ne 0 ] && { RET=$V_NIL; return 0; }
  if [ "${SIG_ANY:-0}" -ne 0 ]; then
    dispatch_pending_signals_sh "$2" || return 1
  fi
  eval "_nt=\$VT_$1"
  case $_nt in
  N|B|I|S|M|F|P|X)
    RET=$1
    return 0
    ;;
  Y)
    eval "_sid=\$VS_$1"
    if env_get "$2" "$_sid"; then
      return 0
    fi
    if [ "$SP" -ge 650 ] || [ $((SP + SH_EX)) -ge 940 ]; then
      rerr "eval nesting depth exceeded (limit: 650)"
      return 1
    fi
    eval "_en_nl=\${VLN_$1:-0}; _sname=\$VV_$1"
    _en_pl=$CUR_LINE
    [ "$_en_nl" -gt 0 ] && CUR_LINE=$_en_nl
    rerr_unbound_sh "$2" "$_sname"
    CUR_LINE=$_en_pl
    return 1
    ;;
  L)
    # The depth limit is for forms. A symbol or a number at the limit is correct, as in the C engine.
    if [ "$SP" -ge 650 ] || [ $((SP + SH_EX)) -ge 940 ]; then
      rerr "eval nesting depth exceeded (limit: 650)"
      return 1
    fi
    eval "_en_nl=\${VLN_$1:-0}; _ln=\$VL_$1"
    if [ "$_ln" -eq 0 ]; then
      RET=$1
      return 0
    fi
    _en_pl=$CUR_LINE
    [ "$_en_nl" -gt 0 ] && CUR_LINE=$_en_nl
    eval "_head=\$VL_${1}_0"
    eval "_ht=\$VT_$_head"
    if [ "$_ht" = "Y" ]; then
      eval "_hname=\$VV_$_head"
      case $_hname in
      quote)
        if [ "$_ln" -ne 2 ]; then rerr "quote: expected 1 arg"; CUR_LINE=$_en_pl; return 1; fi
        eval "RET=\$VL_${1}_1"; CUR_LINE=$_en_pl; return 0
        ;;
      quasiquote)
        if [ "$_ln" -ne 2 ]; then rerr "quasiquote: expected 1 arg"; CUR_LINE=$_en_pl; return 1; fi
        eval "_qqf=\$VL_${1}_1"
        push_en_sp
        SP=$((SP + 1))
        qq_expand "$_qqf" "$2" 1
        _qq_rc=$?
        SP=$((SP - 1))
        pop_en_sp
        return "$_qq_rc"
        ;;
      unquote|unquote-splicing)
        rerr "$_hname: not inside quasiquote"
        CUR_LINE=$_en_pl
        return 1
        ;;
      defined?)
        if [ "$_ln" -ne 2 ]; then rerr "defined?: expected (defined? sym)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_df_sym=\$VL_${1}_1"
        vtype _df_t "$_df_sym"
        if [ "$_df_t" != "Y" ]; then rerr "defined?: expected (defined? sym)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_df_sid=\$VS_$_df_sym"
        if env_get "$2" "$_df_sid"; then RET=$V_TRUE; else RET=$V_FALSE; fi
        CUR_LINE=$_en_pl
        return 0
        ;;
      break)
        if [ "$_ln" -gt 2 ]; then rerr "break: expected (break [val])"; CUR_LINE=$_en_pl; return 1; fi
        if [ "$_ln" -eq 2 ]; then
          push_en_sp
          eval "_bk_ex=\$VL_${1}_1"
          eval_node "$_bk_ex" "$2"
          pop_en_stop && return $((ERR != 0))
          _bk_v=$RET
          CTRL=1; CTRL_LINE=$CUR_LINE; CTRL_VAL=$_bk_v; RET=$V_NIL
          pop_en_sp; return 0
        else
          CTRL=1; CTRL_LINE=$CUR_LINE; CTRL_VAL=$V_NIL; RET=$V_NIL
          CUR_LINE=$_en_pl; return 0
        fi
        ;;
      continue)
        if [ "$_ln" -ne 1 ]; then rerr "continue: expected (continue)"; CUR_LINE=$_en_pl; return 1; fi
        CTRL=2; CTRL_LINE=$CUR_LINE; CTRL_VAL=$V_NIL; RET=$V_NIL
        CUR_LINE=$_en_pl; return 0
        ;;
      return)
        if [ "$_ln" -gt 2 ]; then rerr "return: expected (return [val])"; CUR_LINE=$_en_pl; return 1; fi
        if [ "$_ln" -eq 2 ]; then
          push_en_sp
          eval "_rt_ex=\$VL_${1}_1"
          eval_node "$_rt_ex" "$2"
          pop_en_stop && return $((ERR != 0))
          _rt_v=$RET
          CTRL=3; CTRL_LINE=$CUR_LINE; CTRL_VAL=$_rt_v; RET=$V_NIL
          pop_en_sp; return 0
        else
          CTRL=3; CTRL_LINE=$CUR_LINE; CTRL_VAL=$V_NIL; RET=$V_NIL
          CUR_LINE=$_en_pl; return 0
        fi
        ;;
      recur)
        push_en_sp
        mkl
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_rv=\$RET; F${SP}_i=1"
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node; _ce=\$F${SP}_env"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_ce"
          pop_en_stop && return $((ERR != 0))
          eval "_crv=\$F${SP}_rv"
          lpush "$_crv" "$RET"
          f_inc_i
        done
        eval "CTRL_VAL=\$F${SP}_rv"
        CTRL=4; CTRL_LINE=$CUR_LINE; RET=$V_NIL; pop_en_sp; return 0
        ;;
      when|unless)
        if [ "$_ln" -lt 2 ]; then rerr "$_hname: expected ($_hname cond body...)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_kind=\$_hname"
        eval "_cond=\$VL_${1}_1"
        eval_node "$_cond" "$2"
        pop_en_stop && return $((ERR != 0))
        eval "_ck=\${F${SP}_kind}"
        _run_body=0
        if [ "$_ck" = "when" ]; then
          is_truthy "$RET" && _run_body=1
        else
          is_truthy "$RET" || _run_body=1
        fi
        RET=$V_NIL
        if [ "$_run_body" -eq 1 ]; then
          eval "F${SP}_i=2"
          while :; do
            eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
            [ "$_ci" -ge "$_cln" ] && break
            eval "_cn=\$F${SP}_node; _ce=\$F${SP}_env"
            lget _ex "$_cn" "$_ci"
            eval_node "$_ex" "$_ce"
            pop_en_stop && return $((ERR != 0))
            f_inc_i
          done
        fi
        pop_en_sp; return 0
        ;;
      if-let)
        if [ "$_ln" -lt 3 ] || [ "$_ln" -gt 4 ]; then rerr "if-let: expected (if-let (sym expr) then [else])"; CUR_LINE=$_en_pl; return 1; fi
        eval "_il_b=\$VL_${1}_1"
        req_t "if-let" "$_il_b" "L" || { CUR_LINE=$_en_pl; return 1; }
        llen _il_bn "$_il_b"
        if [ "$_il_bn" -ne 2 ]; then rerr "if-let: binding must be (sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_il_sym=\$VL_${_il_b}_0; _il_ex=\$VL_${_il_b}_1"
        req_t "if-let" "$_il_sym" "Y" || { CUR_LINE=$_en_pl; return 1; }
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_sid=\$VS_$_il_sym"
        eval_node "$_il_ex" "$2"
        pop_en_stop && return $((ERR != 0))
        _il_v=$RET
        eval "_cn=\$F${SP}_node; _ce=\$F${SP}_env; _cln=\$F${SP}_ln; _csid=\$F${SP}_sid"
        if is_truthy "$_il_v"; then
          env_new "$_ce"; _il_ne=$RET
          env_def "$_il_ne" "$_csid" "$_il_v"
          eval "_il_th=\$VL_${_cn}_2"
          eval_node "$_il_th" "$_il_ne"
        elif [ "$_cln" -eq 4 ]; then
          eval "_il_el=\$VL_${_cn}_3"
          eval_node "$_il_el" "$_ce"
        else
          RET=$V_NIL
        fi
        pop_en_sp
        [ "$ERR" -eq 0 ] && return 0 || return 1
        ;;
      when-let)
        if [ "$_ln" -lt 2 ]; then rerr "when-let: expected (when-let (sym expr) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_wl_b=\$VL_${1}_1"
        req_t "when-let" "$_wl_b" "L" || { CUR_LINE=$_en_pl; return 1; }
        llen _wl_bn "$_wl_b"
        if [ "$_wl_bn" -ne 2 ]; then rerr "when-let: binding must be (sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_wl_sym=\$VL_${_wl_b}_0; _wl_ex=\$VL_${_wl_b}_1"
        req_t "when-let" "$_wl_sym" "Y" || { CUR_LINE=$_en_pl; return 1; }
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_sid=\$VS_$_wl_sym"
        eval_node "$_wl_ex" "$2"
        pop_en_stop && return $((ERR != 0))
        _wl_v=$RET
        if ! is_truthy "$_wl_v"; then
          RET=$V_NIL; pop_en_sp; return 0
        fi
        eval "_ce=\$F${SP}_env; _csid=\$F${SP}_sid"
        env_new "$_ce"; _wl_ne=$RET
        env_def "$_wl_ne" "$_csid" "$_wl_v"
        eval "F${SP}_ne=\$_wl_ne; F${SP}_i=2"
        RET=$V_NIL
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node; _cne=\$F${SP}_ne"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_cne"
          pop_en_stop && return $((ERR != 0))
          f_inc_i
        done
        pop_en_sp; return 0
        ;;
      case)
        if [ "$_ln" -lt 2 ]; then rerr "case: expected (case expr (val body...) ... [(else body...)])"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln"
        eval "_cs_ex=\$VL_${1}_1"
        eval_node "$_cs_ex" "$2"
        pop_en_stop && return $((ERR != 0))
        eval "F${SP}_val=\$RET; F${SP}_i=2"
        RET=$V_NIL
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node; _ce=\$F${SP}_env; _cv=\$F${SP}_val"
          lget _cl "$_cn" "$_ci"
          vtype _clt "$_cl"
          if [ "$_clt" != "L" ]; then rerr "case: clause must be (datum expr...)"; pop_en_sp; return 1; fi
          llen _clm "$_cl"
          if [ "$_clm" -lt 2 ]; then rerr "case: clause must be (datum expr...)"; pop_en_sp; return 1; fi
          eval "_cdat=\$VL_${_cl}_0"
          vtype _cdt "$_cdat"
          _cmatch=0
          if [ "$_cdt" = "Y" ]; then
            vget _cdn "$_cdat"
            [ "$_cdn" = "else" ] && _cmatch=1
          fi
          if [ "$_cmatch" -eq 0 ]; then
            veq "$_cv" "$_cdat" && _cmatch=1
            pop_en_err && return 1
          fi
          if [ "$_cmatch" -eq 1 ]; then
            eval "F${SP}_cl=\$_cl; F${SP}_clm=\$_clm; F${SP}_j=1"
            RET=$V_NIL
            while :; do
              eval "_cj=\$F${SP}_j; _cm=\$F${SP}_clm"
              [ "$_cj" -ge "$_cm" ] && break
              eval "_ccl=\$F${SP}_cl; _ce=\$F${SP}_env"
              lget _ex "$_ccl" "$_cj"
              eval_node "$_ex" "$_ce"
              pop_en_stop && return $((ERR != 0))
              eval "F${SP}_j=\$((F${SP}_j + 1))"
            done
            pop_en_sp; return 0
          fi
          f_inc_i
        done
        RET=$V_NIL
        pop_en_sp; return 0
        ;;
      '->'|'->>')
        if [ "$_ln" -lt 2 ]; then rerr "$_hname: expected ($_hname expr step...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_acc=\$VL_${1}_1"
        _ti=2
        while [ "$_ti" -lt "$_ln" ]; do
          lget _step "$1" "$_ti"
          vtype _st "$_step"
          mkl; _nl=$RET
          if [ "$_st" = "L" ]; then
            llen _sn "$_step"
            if [ "$_sn" -eq 0 ]; then rerr "$_hname: empty step list"; CUR_LINE=$_en_pl; return 1; fi
            eval "_sh=\$VL_${_step}_0"
            lpush "$_nl" "$_sh"
            if [ "$_hname" = "->" ]; then
              lpush "$_nl" "$_acc"
              _tj=1
              while [ "$_tj" -lt "$_sn" ]; do
                lget _sel "$_step" "$_tj"
                lpush "$_nl" "$_sel"
                _tj=$((_tj + 1))
              done
            else
              _tj=1
              while [ "$_tj" -lt "$_sn" ]; do
                lget _sel "$_step" "$_tj"
                lpush "$_nl" "$_sel"
                _tj=$((_tj + 1))
              done
              lpush "$_nl" "$_acc"
            fi
          else
            lpush "$_nl" "$_step"
            lpush "$_nl" "$_acc"
          fi
          _acc=$_nl
          _ti=$((_ti + 1))
        done
        push_en_sp
        eval_node "$_acc" "$2"
        _th_rc=$?
        pop_en_sp
        return "$_th_rc"
        ;;
      def)
        if [ "$_ln" -ne 3 ]; then rerr "def: expected (def sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_sym=\$VL_${1}_1; _expr=\$VL_${1}_2"
        vtype _st "$_sym"
        if [ "$_st" != "Y" ]; then rerr "def: expected (def sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_sid=\$VS_$_sym; F${SP}_env=\$2"
        eval_node "$_expr" "$2"
        pop_en_stop && return $((ERR != 0))
        eval "_csid=\$F${SP}_sid; _cenv=\$F${SP}_env"
        env_def "$_cenv" "$_csid" "$RET"
        pop_en_sp; return 0
        ;;
      set!)
        if [ "$_ln" -ne 3 ]; then rerr "set!: expected (set! sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_sym=\$VL_${1}_1; _expr=\$VL_${1}_2"
        vtype _st "$_sym"
        if [ "$_st" != "Y" ]; then rerr "set!: expected (set! sym expr)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_sid=\$VS_$_sym; F${SP}_sname=\$VV_$_sym; F${SP}_env=\$2"
        eval_node "$_expr" "$2"
        pop_en_stop && return $((ERR != 0))
        eval "_csid=\$F${SP}_sid; _cenv=\$F${SP}_env; _csn=\$F${SP}_sname"
        if ! env_set "$_cenv" "$_csid" "$RET"; then
          rerr "set!: unbound symbol '$_csn'"
          pop_en_sp; return 1
        fi
        pop_en_sp; return 0
        ;;
      if)
        if [ "$_ln" -lt 3 ] || [ "$_ln" -gt 4 ]; then rerr "if: expected (if cond then [else])"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln"
        eval "_cond=\$VL_${1}_1"
        eval_node "$_cond" "$2"
        pop_en_stop && return $((ERR != 0))
        eval "_cn=\$F${SP}_node; _ce=\$F${SP}_env; _cln=\$F${SP}_ln"
        if is_truthy "$RET"; then
          eval "_br=\$VL_${_cn}_2"
          eval_node "$_br" "$_ce"
        elif [ "$_cln" -eq 4 ]; then
          eval "_br=\$VL_${_cn}_3"
          eval_node "$_br" "$_ce"
        else
          RET=$V_NIL
        fi
        pop_en_sp
        [ "$ERR" -eq 0 ] && return 0 || return 1
        ;;
      cond)
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_i=1"
        RET=$V_NIL
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node"
          eval "_ce=\$F${SP}_env"
          lget _cl "$_cn" "$_ci"
          vtype _clt "$_cl"
          if [ "$_clt" != "L" ]; then rerr "cond: clause must be (test expr...)"; pop_en_sp; return 1; fi
          llen _cl_n "$_cl"
          if [ "$_cl_n" -lt 2 ]; then rerr "cond: clause must be (test expr...)"; pop_en_sp; return 1; fi
          eval "_ctest=\$VL_${_cl}_0"
          vtype _ctt "$_ctest"
          _matched=0
          if [ "$_ctt" = "Y" ]; then
            vget _ctn "$_ctest"
            [ "$_ctn" = "else" ] && _matched=1
          fi
          eval "F${SP}_cl=\$_cl; F${SP}_cln2=\$_cl_n"
          if [ "$_matched" -eq 0 ]; then
            eval_node "$_ctest" "$_ce"
            pop_en_stop && return $((ERR != 0))
            if is_truthy "$RET"; then _matched=1; else _matched=0; fi
          fi
          if [ "$_matched" -eq 1 ]; then
            eval "F${SP}_bi=1"
            RET=$V_NIL
            while :; do
              eval "_bi=\$F${SP}_bi; _bn2=\$F${SP}_cln2"
              [ "$_bi" -ge "$_bn2" ] && break
              eval "_ccl=\$F${SP}_cl"
              eval "_ce=\$F${SP}_env"
              lget _bex "$_ccl" "$_bi"
              eval_node "$_bex" "$_ce"
              pop_en_stop && return $((ERR != 0))
              eval "F${SP}_bi=\$((F${SP}_bi + 1))"
            done
            pop_en_sp; return 0
          fi
          f_inc_i
        done
        RET=$V_NIL
        pop_en_sp; return 0
        ;;
      do)
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_i=1"
        RET=$V_NIL
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node"
          eval "_ce=\$F${SP}_env"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_ce"
          pop_en_stop && return $((ERR != 0))
          f_inc_i
        done
        pop_en_sp; return 0
        ;;
      let)
        if [ "$_ln" -lt 2 ]; then rerr "let: expected (let ((k v) ...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_binds=\$VL_${1}_1"
        vtype _bt "$_binds"
        if [ "$_bt" != "L" ]; then rerr "let: expected (let ((k v) ...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        env_new "$2"
        eval "F${SP}_lenv=\$RET; F${SP}_binds=\$_binds; F${SP}_bn=\$VL_$_binds; F${SP}_bi=0; F${SP}_node=\$1; F${SP}_ln=\$_ln"
        while :; do
          eval "_bi=\$F${SP}_bi; _bn=\$F${SP}_bn"
          [ "$_bi" -ge "$_bn" ] && break
          eval "_bs=\$F${SP}_binds"
          lget _pair "$_bs" "$_bi"
          vtype _pt "$_pair"
          if [ "$_pt" != "L" ]; then rerr "let: binding must be (sym expr)"; pop_en_sp; return 1; fi
          llen _plen "$_pair"
          if [ "$_plen" -ne 2 ]; then rerr "let: binding must be (sym expr)"; pop_en_sp; return 1; fi
          eval "_ksym=\$VL_${_pair}_0; _vexpr=\$VL_${_pair}_1"
          vtype _kt "$_ksym"
          if [ "$_kt" != "Y" ]; then rerr "let: binding must be (sym expr)"; pop_en_sp; return 1; fi
          eval "F${SP}_ksid=\$VS_$_ksym; _cle=\$F${SP}_lenv"
          eval_node "$_vexpr" "$_cle"
          pop_en_stop && return $((ERR != 0))
          eval "_cle=\$F${SP}_lenv; _ksid=\$F${SP}_ksid"
          env_def "$_cle" "$_ksid" "$RET"
          eval "F${SP}_bi=\$((F${SP}_bi + 1))"
        done
        eval "F${SP}_i=2"
        RET=$V_NIL
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node"
          eval "_cle=\$F${SP}_lenv"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_cle"
          pop_en_stop && return $((ERR != 0))
          f_inc_i
        done
        pop_en_sp; return 0
        ;;
      while)
        if [ "$_ln" -lt 2 ]; then rerr "while: expected (while cond body...)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_last=\$V_NIL"
        while :; do
          eval "_cn=\$F${SP}_node"
          eval "_ce=\$F${SP}_env"
          eval "_cond=\$VL_${_cn}_1"
          eval_node "$_cond" "$_ce"
          pop_en_err && return 1
          if [ "$CTRL" -ne 0 ]; then
            if [ "$CTRL" -eq 1 ]; then RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; pop_en_sp; return 0; fi
            if [ "$CTRL" -eq 2 ]; then CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; continue; fi
            RET=$V_NIL; pop_en_sp; return 0
          fi
          if ! is_truthy "$RET"; then break; fi
          eval "F${SP}_i=2"
          while :; do
            eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
            [ "$_ci" -ge "$_cln" ] && break
            eval "_cn=\$F${SP}_node"
            eval "_ce=\$F${SP}_env"
            lget _ex "$_cn" "$_ci"
            eval_node "$_ex" "$_ce"
            pop_en_err && return 1
            if [ "$CTRL" -ne 0 ]; then
              if [ "$CTRL" -eq 1 ]; then RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; pop_en_sp; return 0; fi
              if [ "$CTRL" -eq 2 ]; then CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; break; fi
              RET=$V_NIL; pop_en_sp; return 0
            fi
            eval "F${SP}_last=\$RET; F${SP}_i=\$((F${SP}_i + 1))"
          done
        done
        eval "RET=\$F${SP}_last"
        pop_en_sp; return 0
        ;;
      for)
        if [ "$_ln" -lt 2 ]; then rerr "for: expected (for (sym seq) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_fr_b=\$VL_${1}_1"
        vtype _fr_bt "$_fr_b"
        if [ "$_fr_bt" != "L" ]; then rerr "for: expected (for (sym seq) body...)"; CUR_LINE=$_en_pl; return 1; fi
        llen _fr_bn "$_fr_b"
        if [ "$_fr_bn" -ne 2 ]; then rerr "for: expected (for (sym seq) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_fr_sym=\$VL_${_fr_b}_0; _fr_ex=\$VL_${_fr_b}_1"
        vtype _fr_st "$_fr_sym"
        if [ "$_fr_st" != "Y" ]; then rerr "for: expected (for (sym seq) body...)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_sid=\$VS_$_fr_sym; F${SP}_last=\$V_NIL"
        # Zero-allocation fast path for (for (sym (range ...)) body...) when range is not shadowed
        _fr_fast=0
        vtype _fr_ext "$_fr_ex"
        if [ "$_fr_ext" = "L" ] && [ -z "$SHIMU_TRACE_PATH" ]; then
          llen _fr_exn "$_fr_ex"
          if [ "$_fr_exn" -eq 2 ] || [ "$_fr_exn" -eq 3 ]; then
            eval "_fr_rh=\$VL_${_fr_ex}_0"
            vtype _fr_rht "$_fr_rh"
            if [ "$_fr_rht" = "Y" ]; then
              eval "_fr_rsid=\$VS_$_fr_rh"
              if env_get "$2" "$_fr_rsid"; then
                _fr_rv=$RET
                vtype _fr_rvt "$_fr_rv"
                if [ "$_fr_rvt" = "P" ]; then
                  vget _fr_rvn "$_fr_rv"
                  [ "$_fr_rvn" = "range" ] && _fr_fast=1
                fi
              fi
            fi
          fi
        fi
        if [ "$_fr_fast" -eq 1 ]; then
          eval "F${SP}_rex=\$_fr_ex; F${SP}_rexn=\$_fr_exn"
          eval "_fr_a0e=\$VL_${_fr_ex}_1"
          eval_node "$_fr_a0e" "$2"
          pop_en_stop && return $((ERR != 0))
          _fr_a0=$RET
          req_t "range" "$_fr_a0" "I" || { pop_en_sp; return 1; }
          vget _fr_st "$_fr_a0"
          eval "_fr_rex=\${F${SP}_rex}; _fr_rexn=\${F${SP}_rexn}; _fr_ce=\${F${SP}_env}"
          if [ "$_fr_rexn" -eq 2 ]; then
            _fr_en=$_fr_st; _fr_st=0
          else
            eval "F${SP}_rst=\$_fr_st; _fr_a1e=\$VL_${_fr_rex}_2"
            eval_node "$_fr_a1e" "$_fr_ce"
            pop_en_stop && return $((ERR != 0))
            _fr_a1=$RET
            req_t "range" "$_fr_a1" "I" || { pop_en_sp; return 1; }
            vget _fr_en "$_fr_a1"
            eval "_fr_st=\$F${SP}_rst"
          fi
          if [ "$_fr_en" -gt "$_fr_st" ]; then
            if [ "$_fr_st" -lt 0 ] && [ "$_fr_en" -ge 0 ]; then
              if [ "$_fr_en" -gt 1000000 ] || [ "$_fr_st" -lt -1000000 ] || [ $((_fr_en - _fr_st)) -gt 1000000 ]; then
                rerr "range: length exceeds limit (1000000)"; pop_en_sp; return 1
              fi
            elif [ $((_fr_en - _fr_st)) -gt 1000000 ]; then
              rerr "range: length exceeds limit (1000000)"; pop_en_sp; return 1
            fi
          fi
          eval "F${SP}_k=\$_fr_st; F${SP}_sn=\$_fr_en"
          while :; do
            eval "_fk=\$F${SP}_k; _fsn=\$F${SP}_sn"
            [ "$_fk" -ge "$_fsn" ] && break
            eval "_ce=\$F${SP}_env; _fsid=\$F${SP}_sid"
            mki "$_fk"; _fel=$RET
            env_new "$_ce"; _fenv=$RET
            env_def "$_fenv" "$_fsid" "$_fel"
            eval "F${SP}_fenv=\$_fenv; F${SP}_i=2"
            while :; do
              eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
              [ "$_ci" -ge "$_cln" ] && break
              eval "_cn=\$F${SP}_node; _fe=\$F${SP}_fenv"
              lget _ex "$_cn" "$_ci"
              eval_node "$_ex" "$_fe"
              pop_en_err && return 1
              if [ "$CTRL" -ne 0 ]; then
                if [ "$CTRL" -eq 1 ]; then RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; pop_en_sp; return 0; fi
                if [ "$CTRL" -eq 2 ]; then CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; break; fi
                RET=$V_NIL; pop_en_sp; return 0
              fi
              eval "F${SP}_last=\$RET; F${SP}_i=\$((F${SP}_i + 1))"
            done
            eval "F${SP}_k=\$((F${SP}_k + 1))"
          done
          eval "RET=\$F${SP}_last"
          pop_en_sp; return 0
        fi
        eval_node "$_fr_ex" "$2"
        pop_en_stop && return $((ERR != 0))
        _fr_seq=$RET
        req_t "for" "$_fr_seq" "L" || { pop_en_sp; return 1; }
        eval "F${SP}_seq=\$_fr_seq; F${SP}_sn=\$VL_$_fr_seq; F${SP}_k=0"
        while :; do
          eval "_fk=\$F${SP}_k; _fsn=\$F${SP}_sn"
          [ "$_fk" -ge "$_fsn" ] && break
          eval "_fseq=\$F${SP}_seq; _ce=\$F${SP}_env; _fsid=\$F${SP}_sid"
          lget _fel "$_fseq" "$_fk"
          env_new "$_ce"; _fenv=$RET
          env_def "$_fenv" "$_fsid" "$_fel"
          eval "F${SP}_fenv=\$_fenv; F${SP}_i=2"
          while :; do
            eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
            [ "$_ci" -ge "$_cln" ] && break
            eval "_cn=\$F${SP}_node; _fe=\$F${SP}_fenv"
            lget _ex "$_cn" "$_ci"
            eval_node "$_ex" "$_fe"
            pop_en_err && return 1
            if [ "$CTRL" -ne 0 ]; then
              if [ "$CTRL" -eq 1 ]; then RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; pop_en_sp; return 0; fi
              if [ "$CTRL" -eq 2 ]; then CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; break; fi
              RET=$V_NIL; pop_en_sp; return 0
            fi
            eval "F${SP}_last=\$RET; F${SP}_i=\$((F${SP}_i + 1))"
          done
          eval "F${SP}_k=\$((F${SP}_k + 1))"
        done
        eval "RET=\$F${SP}_last"
        pop_en_sp; return 0
        ;;
      loop)
        if [ "$_ln" -lt 2 ]; then rerr "loop: expected (loop ((k v) ...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_binds=\$VL_${1}_1"
        vtype _bt "$_binds"
        if [ "$_bt" != "L" ]; then rerr "loop: expected (loop ((k v) ...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        push_en_sp
        env_new "$2"
        eval "F${SP}_lenv=\$RET; F${SP}_binds=\$_binds; F${SP}_bn=\$VL_$_binds; F${SP}_bi=0; F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln"
        while :; do
          eval "_bi=\$F${SP}_bi; _bn=\$F${SP}_bn"
          [ "$_bi" -ge "$_bn" ] && break
          eval "_bs=\$F${SP}_binds"
          lget _pair "$_bs" "$_bi"
          vtype _pt "$_pair"
          if [ "$_pt" != "L" ]; then rerr "loop: binding must be (sym expr)"; pop_en_sp; return 1; fi
          llen _plen "$_pair"
          if [ "$_plen" -ne 2 ]; then rerr "loop: binding must be (sym expr)"; pop_en_sp; return 1; fi
          eval "_ksym=\$VL_${_pair}_0; _vexpr=\$VL_${_pair}_1"
          vtype _kt "$_ksym"
          if [ "$_kt" != "Y" ]; then rerr "loop: binding must be (sym expr)"; pop_en_sp; return 1; fi
          eval "F${SP}_ksid=\$VS_$_ksym; _cle=\$F${SP}_lenv"
          eval_node "$_vexpr" "$_cle"
          pop_en_stop && return $((ERR != 0))
          eval "_cle=\$F${SP}_lenv; _ksid=\$F${SP}_ksid"
          env_def "$_cle" "$_ksid" "$RET"
          eval "F${SP}_bi=\$((F${SP}_bi + 1))"
        done
        while :; do
          eval "F${SP}_i=2; F${SP}_last=\$V_NIL; F${SP}_rec=0"
          while :; do
            eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
            [ "$_ci" -ge "$_cln" ] && break
            eval "_cn=\$F${SP}_node; _cle=\$F${SP}_lenv"
            lget _ex "$_cn" "$_ci"
            eval_node "$_ex" "$_cle"
            pop_en_err && return 1
            if [ "$CTRL" -ne 0 ]; then
              if [ "$CTRL" -eq 4 ]; then
                _rv=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0
                eval "_bn=\$F${SP}_bn; _bs=\$F${SP}_binds; _ce=\$F${SP}_env"
                llen _rn "$_rv"
                if [ "$_rn" -ne "$_bn" ]; then
                  rerr "recur: arity mismatch (expected $_bn args, got $_rn)"
                  pop_en_sp; return 1
                fi
                env_new "$_ce"; _nenv=$RET
                _bi=0
                while [ "$_bi" -lt "$_bn" ]; do
                  lget _pair "$_bs" "$_bi"
                  eval "_ksym=\$VL_${_pair}_0"
                  eval "_ksid=\$VS_$_ksym"
                  lget _nv "$_rv" "$_bi"
                  env_def "$_nenv" "$_ksid" "$_nv"
                  _bi=$((_bi + 1))
                done
                eval "F${SP}_lenv=\$_nenv; F${SP}_rec=1"
                break
              fi
              if [ "$CTRL" -eq 1 ]; then RET=$CTRL_VAL; CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0; pop_en_sp; return 0; fi
              RET=$V_NIL; pop_en_sp; return 0
            fi
            eval "F${SP}_last=\$RET; F${SP}_i=\$((F${SP}_i + 1))"
          done
          eval "_drec=\$F${SP}_rec"
          [ "$_drec" -eq 0 ] && break
        done
        eval "RET=\$F${SP}_last"
        pop_en_sp; return 0
        ;;
      and)
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_i=1"
        RET=$V_TRUE
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node"
          eval "_ce=\$F${SP}_env"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_ce"
          pop_en_stop && return $((ERR != 0))
          if ! is_truthy "$RET"; then pop_en_sp; return 0; fi
          f_inc_i
        done
        pop_en_sp; return 0
        ;;
      or)
        push_en_sp
        eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln; F${SP}_i=1"
        RET=$V_FALSE
        while :; do
          eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
          [ "$_ci" -ge "$_cln" ] && break
          eval "_cn=\$F${SP}_node"
          eval "_ce=\$F${SP}_env"
          lget _ex "$_cn" "$_ci"
          eval_node "$_ex" "$_ce"
          pop_en_stop && return $((ERR != 0))
          if is_truthy "$RET"; then pop_en_sp; return 0; fi
          f_inc_i
        done
        pop_en_sp; return 0
        ;;
      fn)
        if [ "$_ln" -lt 3 ]; then rerr "fn: expected (fn (params...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_params=\$VL_${1}_1"
        vtype _pt "$_params"
        if [ "$_pt" != "L" ]; then rerr "fn: expected (fn (params...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        llen _pn "$_params"; _pi=0
        while [ "$_pi" -lt "$_pn" ]; do
          lget _ps "$_params" "$_pi"
          req_t "fn param" "$_ps" "Y" || { CUR_LINE=$_en_pl; return 1; }
          _pi=$((_pi + 1))
        done
        mkl; _body=$RET; _i=2
        while [ "$_i" -lt "$_ln" ]; do
          lget _el "$1" "$_i"
          lpush "$_body" "$_el"
          _i=$((_i + 1))
        done
        mk_fn "$_params" "$_body" "$2"
        CUR_LINE=$_en_pl
        return 0
        ;;
      defn|defmacro)
        if [ "$_ln" -lt 4 ]; then rerr "$_hname: expected ($_hname name (params...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        eval "_fname=\$VL_${1}_1; _params=\$VL_${1}_2"
        vtype _fnt "$_fname"; vtype _pt "$_params"
        if [ "$_fnt" != "Y" ] || [ "$_pt" != "L" ]; then rerr "$_hname: expected ($_hname name (params...) body...)"; CUR_LINE=$_en_pl; return 1; fi
        llen _pn "$_params"; _pi=0
        while [ "$_pi" -lt "$_pn" ]; do
          lget _ps "$_params" "$_pi"
          req_t "$_hname param" "$_ps" "Y" || { CUR_LINE=$_en_pl; return 1; }
          _pi=$((_pi + 1))
        done
        mkl; _body=$RET; _i=3
        while [ "$_i" -lt "$_ln" ]; do
          lget _el "$1" "$_i"
          lpush "$_body" "$_el"
          _i=$((_i + 1))
        done
        vget _fstr "$_fname"
        if [ "$_hname" = "defn" ]; then mk_fn "$_params" "$_body" "$2" "$_fstr"
        else mk_macro "$_params" "$_body" "$2" "$_fstr"; fi
        eval "_fsid=\$VS_$_fname"
        env_def "$2" "$_fsid" "$RET"
        CUR_LINE=$_en_pl
        return 0
        ;;
      try)
        _tcform=0; _tfform=0; _tcln=0; _tfln=0; _tcsid=0
        if [ "$_ln" -eq 3 ]; then
          eval "_tf2=\$VL_${1}_2"
          vtype _tf2t "$_tf2"
          if [ "$_tf2t" = "L" ]; then
            llen _tf2n "$_tf2"
            if [ "$_tf2n" -ge 1 ]; then
              eval "_tf2k=\$VL_${_tf2}_0"
              vtype _tf2kt "$_tf2k"
              if [ "$_tf2kt" = "Y" ]; then
                vget _tf2kn "$_tf2k"
                if [ "$_tf2kn" = "catch" ]; then _tcform=$_tf2; _tcln=$_tf2n
                elif [ "$_tf2kn" = "finally" ]; then _tfform=$_tf2; _tfln=$_tf2n; fi
              fi
            fi
          fi
        elif [ "$_ln" -eq 4 ]; then
          eval "_tf2=\$VL_${1}_2; _tf3=\$VL_${1}_3"
          vtype _tf2t "$_tf2"; vtype _tf3t "$_tf3"
          if [ "$_tf2t" = "L" ] && [ "$_tf3t" = "L" ]; then
            llen _tf2n "$_tf2"; llen _tf3n "$_tf3"
            if [ "$_tf2n" -ge 1 ] && [ "$_tf3n" -ge 1 ]; then
              eval "_tf2k=\$VL_${_tf2}_0; _tf3k=\$VL_${_tf3}_0"
              vtype _tf2kt "$_tf2k"; vtype _tf3kt "$_tf3k"
              if [ "$_tf2kt" = "Y" ] && [ "$_tf3kt" = "Y" ]; then
                vget _tf2kn "$_tf2k"; vget _tf3kn "$_tf3k"
                if [ "$_tf2kn" = "catch" ] && [ "$_tf3kn" = "finally" ]; then
                  _tcform=$_tf2; _tcln=$_tf2n; _tfform=$_tf3; _tfln=$_tf3n
                fi
              fi
            fi
          fi
        fi
        _tbad=0
        [ "$_tcform" -eq 0 ] && [ "$_tfform" -eq 0 ] && _tbad=1
        if [ "$_tcform" -ne 0 ]; then
          if [ "$_tcln" -lt 3 ]; then _tbad=1
          else
            eval "_tcsym=\$VL_${_tcform}_1"
            vtype _tcsymt "$_tcsym"
            if [ "$_tcsymt" != "Y" ]; then _tbad=1; else eval "_tcsid=\$VS_$_tcsym"; fi
          fi
        fi
        if [ "$_tfform" -ne 0 ] && [ "$_tfln" -lt 2 ]; then _tbad=1; fi
        if [ "$_tbad" -ne 0 ]; then
          rerr "try: expected (try expr [(catch sym handler...)] [(finally cleanup...)])"; CUR_LINE=$_en_pl; return 1
        fi
        eval "_texpr=\$VL_${1}_1"
        push_en_sp
        eval "F${SP}_cform=\$_tcform; F${SP}_cln=\$_tcln; F${SP}_csid=\$_tcsid; F${SP}_fform=\$_tfform; F${SP}_fln=\$_tfln; F${SP}_env=\$2; F${SP}_res=\$V_NIL"
        eval_node "$_texpr" "$2"
        eval "F${SP}_res=\$RET"
        eval "_tcform=\$F${SP}_cform"
        if [ "$ERR" -ne 0 ] && [ "$_tcform" -ne 0 ]; then
          _emsg=$ERR_MSG
          ERR=0; ERR_MSG=""; ERR_TRACE_N=0; ERR_LINE=0; ERR_FILE=""; ERR_FROM_TRAP=0
          eval "_ce=\$F${SP}_env; _csid=\$F${SP}_csid"
          env_new "$_ce"
          _henv=$RET
          mks "$_emsg"
          env_def "$_henv" "$_csid" "$RET"
          eval "F${SP}_henv=\$_henv; F${SP}_i=2; F${SP}_res=\$V_NIL"
          while :; do
            eval "_ci=\$F${SP}_i; _cln=\$F${SP}_cln"
            [ "$_ci" -ge "$_cln" ] && break
            eval "_cf=\$F${SP}_cform; _he=\$F${SP}_henv"
            lget _ex "$_cf" "$_ci"
            eval_node "$_ex" "$_he"
            eval "F${SP}_res=\$RET"
            if [ "$ERR" -ne 0 ] || [ "$CTRL" -ne 0 ]; then break; fi
            f_inc_i
          done
        fi
        eval "_tfform=\$F${SP}_fform"
        if [ "$_tfform" -ne 0 ]; then
          eval "F${SP}_se=\$ERR; F${SP}_sm=\$ERR_MSG; F${SP}_sl=\$ERR_LINE; F${SP}_sf=\$ERR_FILE; F${SP}_sft=\${ERR_FROM_TRAP:-0}; F${SP}_stn=\$ERR_TRACE_N; F${SP}_sc=\$CTRL; F${SP}_sv=\$CTRL_VAL; F${SP}_scl=\$CTRL_LINE; F${SP}_i=1"
          _tfi=0
          while [ "$_tfi" -lt "$ERR_TRACE_N" ]; do
            eval "F${SP}_st_${_tfi}=\$ERR_TRACE_${_tfi}"
            _tfi=$((_tfi + 1))
          done
          ERR=0; ERR_MSG=""; ERR_LINE=0; ERR_FILE=""; ERR_FROM_TRAP=0; ERR_TRACE_N=0
          CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0
          while :; do
            eval "_fi=\$F${SP}_i; _fln=\$F${SP}_fln"
            [ "$_fi" -ge "$_fln" ] && break
            eval "_ff=\$F${SP}_fform; _fe=\$F${SP}_env"
            lget _ex "$_ff" "$_fi"
            eval_node "$_ex" "$_fe"
            if [ "$ERR" -ne 0 ] || [ "$CTRL" -ne 0 ]; then
              pop_en_sp; return $((ERR != 0))
            fi
            f_inc_i
          done
          eval "ERR=\$F${SP}_se; ERR_MSG=\$F${SP}_sm; ERR_LINE=\$F${SP}_sl; ERR_FILE=\$F${SP}_sf; ERR_FROM_TRAP=\$F${SP}_sft; ERR_TRACE_N=\$F${SP}_stn; CTRL=\$F${SP}_sc; CTRL_VAL=\$F${SP}_sv; CTRL_LINE=\$F${SP}_scl"
          _tfi=0
          while [ "$_tfi" -lt "$ERR_TRACE_N" ]; do
            eval "ERR_TRACE_${_tfi}=\$F${SP}_st_${_tfi}"
            _tfi=$((_tfi + 1))
          done
        fi
        if [ "$ERR" -ne 0 ]; then pop_en_sp; return 1; fi
        if [ "$CTRL" -ne 0 ]; then pop_en_sp; return 0; fi
        eval "RET=\$F${SP}_res"
        pop_en_sp; return 0
        ;;
        esac
      fi

      # Function or Macro call: evaluate head; if macro, pass unevaluated args & eval expansion
      push_en_sp
      eval "F${SP}_node=\$1; F${SP}_env=\$2; F${SP}_ln=\$_ln"
      eval_node "$_head" "$2"
      pop_en_stop && return $((ERR != 0))
      _cal=$RET
      vtype _calt "$_cal"
      if [ "$_calt" = "X" ]; then
        if [ "$CALL_DEPTH" -ge 150 ]; then
          rerr "recursion depth exceeded (limit: 150)"
          pop_en_sp; return 1
        fi
        eval "_cn=\$F${SP}_node; _cln=\$F${SP}_ln"
        eval "F${SP}_mlabel=\${VFN_$_cal:-<macro>}"
        mkl; _margs=$RET
        _mi=1
        while [ "$_mi" -lt "$_cln" ]; do
          lget _mel "$_cn" "$_mi"
          lpush "$_margs" "$_mel"
          _mi=$((_mi + 1))
        done
        call_closure_body "$_cal" "$_margs"
        if [ "$ERR" -ne 0 ]; then
          pop_en_sp; return 1
        fi
        _exp=$RET
        eval "_ce=\$F${SP}_env; _mlabel=\$F${SP}_mlabel"
        CALL_DEPTH=$((CALL_DEPTH + 1))
        eval "CALL_NAME_${CALL_DEPTH}=\$_mlabel"
        eval_node "$_exp" "$_ce"
        CALL_DEPTH=$((CALL_DEPTH - 1))
        pop_en_sp
        [ "$ERR" -eq 0 ] && return 0 || return 1
      fi
      eval "F${SP}_callee=\$_cal"
      mkl
      eval "F${SP}_args=\$RET; F${SP}_i=1"
      while :; do
        eval "_ci=\$F${SP}_i; _cln=\$F${SP}_ln"
        [ "$_ci" -ge "$_cln" ] && break
        eval "_cn=\$F${SP}_node"
        eval "_ce=\$F${SP}_env"
        lget _aex "$_cn" "$_ci"
        eval_node "$_aex" "$_ce"
        pop_en_stop && return $((ERR != 0))
        eval "_cargs=\$F${SP}_args"
        lpush "$_cargs" "$RET"
        f_inc_i
      done
    eval "_callee=\$F${SP}_callee; _cargs=\$F${SP}_args; _ce=\$F${SP}_env; _cn=\$F${SP}_node"
    eval "_en_nl=\${VLN_${_cn}:-0}"
    [ "$_en_nl" -gt 0 ] && CUR_LINE=$_en_nl
    vtype _cvt "$_callee"
    if [ "$_cvt" = "P" ]; then
      vget _cvn "$_callee"
      if [ -n "$SHIMU_TRACE_PATH" ]; then
        eval "F${SP}_tn=\$_cvn; F${SP}_ta=\$_cargs"
        call_builtin "$_cvn" "$_cargs" "$_ce"
        _ev_brc=$?
        if [ "$_ev_brc" -eq 0 ] && [ "$ERR" -eq 0 ]; then
          _ev_bret=$RET
          eval "_tn=\$F${SP}_tn; _ta=\$F${SP}_ta"
          maybe_trace_effect "$_tn" "$_ta" "$_ev_bret"
          RET=$_ev_bret
        fi
      else
        call_builtin "$_cvn" "$_cargs" "$_ce"
      fi
    elif [ "$_cvt" = "F" ]; then
      call_closure_body "$_callee" "$_cargs"
    else
      callv "$_callee" "$_cargs" "$_ce"
    fi
    pop_en_sp
    [ "$ERR" -eq 0 ] && return 0 || return 1
    ;;
  esac
}

eval_program_in() {
  # eval_program_in <source_str> <env_id> -> RET = last value
  push_sp
  eval "F${SP}_env=\$2"
  parse_program "$1" || { pop_sp; return 1; }
  eval "F${SP}_prog=\$RET; F${SP}_n=\$VL_$RET; F${SP}_i=0"
  RET=$V_NIL
  while f_step; do
    eval "_cp=\$F${SP}_prog"
    eval "_ce=\$F${SP}_env"
    lget _ex "$_cp" "$_ci"
    eval_node "$_ex" "$_ce"
    pop_err && return 1
    if [ "$CTRL" -ne 0 ]; then
      rerr_stray_ctrl_sh
      pop_sp; return 1
    fi
    f_inc_i
  done
  pop_sp
  return 0
}

eval_program() {
  eval_program_in "$1" "$ROOT_ENV"
  return $?
}

eval_markdown_doc() {
  # Extract and execute all fenced ```shimu blocks in shared ROOT_ENV
  md_extract_blocks "$1"
  push_sp
  eval "F${SP}_blks=\$RET; F${SP}_n=\$VL_$RET; F${SP}_i=0"
  RET=$V_NIL
  while f_step; do
    eval "_cb=\$F${SP}_blks"
    lget _bvid "$_cb" "$_ci"
    vget _bsrc "$_bvid"
    eval_program_in "$_bsrc" "$ROOT_ENV"
    if [ "$ERR" -ne 0 ]; then
      eval "_ci=\$F${SP}_i"
      ERR_MSG="md block $((_ci + 1)): $ERR_MSG"
      pop_sp; return 1
    fi
    f_inc_i
  done
  pop_sp
  return 0
}
