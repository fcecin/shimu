# @doc-module Pure-Core PEG & Datalog Engines
# @doc-desc Embedded computation engines requiring zero host tools: a byte-oriented Parsing Expression Grammar (PEG) engine and a stratified mini Datalog fixpoint solver.
# @doc-c-peer src/c/29c_builtins_compute.c
#
# @doc-group PEG Grammars & Mini Datalog
# @doc-note Declarative prefix/full-input PEG parsing with named captures and step/depth bounds, plus bottom-up semi-naive Datalog queries with ?variables, = / != constraints, and deterministic tuple sorting.
# @doc-fns peg/match peg/parse datalog/query
# @doc-example (get (peg/parse (map "num" (list "plus" (list "range" "0" "9"))) "num" "42") "ok")
# ---- Axis 6 Computation Models: Pure-Core PEG Grammar Engine & Mini Datalog ----

peg_slice_sh() {
  # peg_slice_sh <start> <end> -> RET=substring from PEGB_start..PEGB_{end-1}
  _ps_i=$1; _ps_e=$2; _ps_o=""
  while [ "$_ps_i" -lt "$_ps_e" ]; do
    eval "_ps_o=\${_ps_o}\${PEGB_${_ps_i}}"
    _ps_i=$((_ps_i + 1))
  done
  RET=$_ps_o
}

peg_eval_sh() {
  # peg_eval_sh <pat_vid> <pos> <depth> -> 0=match (PEG_POS=end), 1=fail, 2=error
  _pe_pat=$1; _pe_pos=$2; _pe_d=$3
  PEG_STEPS=$((PEG_STEPS + 1))
  if [ "$PEG_STEPS" -gt 50000 ]; then
    rerr "$PEG_FN: step limit exceeded"; return 2
  fi
  if [ "$_pe_d" -gt 128 ]; then
    rerr "$PEG_FN: recursion depth exceeded"; return 2
  fi
  vtype _pe_t "$_pe_pat"
  if [ "$_pe_t" = "S" ]; then
    vget _pe_lit "$_pe_pat"
    _pe_ll=${#_pe_lit}
    if [ $((_pe_pos + _pe_ll)) -gt "$PEG_LEN" ]; then return 1; fi
    _pe_k=0; _pe_s=$_pe_lit
    while [ -n "$_pe_s" ]; do
      _pe_r=${_pe_s#?}; _pe_c=${_pe_s%"$_pe_r"}; _pe_s=$_pe_r
      eval "_pe_tb=\$PEGB_$((_pe_pos + _pe_k))"
      if [ "$_pe_tb" != "$_pe_c" ]; then return 1; fi
      _pe_k=$((_pe_k + 1))
    done
    PEG_POS=$((_pe_pos + _pe_ll)); return 0
  fi
  if [ "$_pe_t" != "L" ]; then rerr "$PEG_FN: invalid pattern"; return 2; fi
  llen _pe_ln "$_pe_pat"
  if [ "$_pe_ln" -eq 0 ]; then rerr "$PEG_FN: invalid pattern"; return 2; fi
  lget _pe_opv "$_pe_pat" 0
  vtype _pe_ot "$_pe_opv"
  if [ "$_pe_ot" != "S" ]; then rerr "$PEG_FN: invalid pattern"; return 2; fi
  vget _pe_op "$_pe_opv"
  case $_pe_op in
  lit)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: lit requires 1 string arg"; return 2; fi
    lget _pe_a1 "$_pe_pat" 1
    vtype _pe_at "$_pe_a1"
    if [ "$_pe_at" != "S" ]; then rerr "$PEG_FN: lit requires 1 string arg"; return 2; fi
    peg_eval_sh "$_pe_a1" "$_pe_pos" $((_pe_d + 1))
    return $?
    ;;
  any)
    if [ "$_pe_ln" -ne 1 ]; then rerr "$PEG_FN: any takes no args"; return 2; fi
    if [ "$_pe_pos" -ge "$PEG_LEN" ]; then return 1; fi
    PEG_POS=$((_pe_pos + 1)); return 0
    ;;
  range)
    if [ "$_pe_ln" -ne 3 ]; then rerr "$PEG_FN: range requires two 1-byte strings (lo <= hi)"; return 2; fi
    lget _pe_a1 "$_pe_pat" 1; lget _pe_a2 "$_pe_pat" 2
    vtype _pe_t1 "$_pe_a1"; vtype _pe_t2 "$_pe_a2"
    if [ "$_pe_t1" != "S" ] || [ "$_pe_t2" != "S" ]; then
      rerr "$PEG_FN: range requires two 1-byte strings (lo <= hi)"; return 2
    fi
    vget2 _pe_lo "$_pe_a1" _pe_hi "$_pe_a2"
    if [ "${#_pe_lo}" -ne 1 ] || [ "${#_pe_hi}" -ne 1 ]; then
      rerr "$PEG_FN: range requires two 1-byte strings (lo <= hi)"; return 2
    fi
    ord_byte_sh "$_pe_lo"; _pe_blo=$RET
    ord_byte_sh "$_pe_hi"; _pe_bhi=$RET
    if [ "$_pe_blo" -gt "$_pe_bhi" ]; then
      rerr "$PEG_FN: range requires two 1-byte strings (lo <= hi)"; return 2
    fi
    if [ "$_pe_pos" -ge "$PEG_LEN" ]; then return 1; fi
    eval "_pe_bo=\$PEGO_${_pe_pos}"
    if [ "$_pe_bo" -ge "$_pe_blo" ] && [ "$_pe_bo" -le "$_pe_bhi" ]; then
      PEG_POS=$((_pe_pos + 1)); return 0
    fi
    return 1
    ;;
  class|not-class)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: $_pe_op requires 1 string arg"; return 2; fi
    lget _pe_a1 "$_pe_pat" 1
    vtype _pe_at "$_pe_a1"
    if [ "$_pe_at" != "S" ]; then rerr "$PEG_FN: $_pe_op requires 1 string arg"; return 2; fi
    if [ "$_pe_pos" -ge "$PEG_LEN" ]; then return 1; fi
    vget _pe_cs "$_pe_a1"
    eval "_pe_tb=\$PEGB_${_pe_pos}"
    _pe_hit=0; _pe_s=$_pe_cs
    while [ -n "$_pe_s" ]; do
      _pe_r=${_pe_s#?}; _pe_c=${_pe_s%"$_pe_r"}; _pe_s=$_pe_r
      if [ "$_pe_tb" = "$_pe_c" ]; then _pe_hit=1; break; fi
    done
    if [ "$_pe_op" = "class" ]; then
      [ "$_pe_hit" -eq 1 ] && { PEG_POS=$((_pe_pos + 1)); return 0; }
      return 1
    else
      [ "$_pe_hit" -eq 0 ] && { PEG_POS=$((_pe_pos + 1)); return 0; }
      return 1
    fi
    ;;
  seq)
    eval "PG_${3}_pat=\$_pe_pat; PG_${3}_pos=\$_pe_pos; PG_${3}_cap=\$PEG_CAP_N; PG_${3}_ln=\$_pe_ln; PG_${3}_i=1; PG_${3}_cur=\$_pe_pos"
    while :; do
      eval "_pe_i=\$PG_${3}_i; _pe_ln=\$PG_${3}_ln; _pe_pat=\$PG_${3}_pat; _pe_cur=\$PG_${3}_cur"
      if [ "$_pe_i" -ge "$_pe_ln" ]; then PEG_POS=$_pe_cur; return 0; fi
      lget _pe_sub "$_pe_pat" "$_pe_i"
      peg_eval_sh "$_pe_sub" "$_pe_cur" $(( $3 + 1 ))
      _pe_rc=$?
      if [ "$_pe_rc" -eq 2 ]; then return 2; fi
      if [ "$_pe_rc" -ne 0 ]; then
        eval "PEG_CAP_N=\$PG_${3}_cap"
        return 1
      fi
      eval "PG_${3}_cur=\$PEG_POS; PG_${3}_i=\$((PG_${3}_i + 1))"
    done
    ;;
  choice)
    eval "PG_${3}_pat=\$_pe_pat; PG_${3}_pos=\$_pe_pos; PG_${3}_cap=\$PEG_CAP_N; PG_${3}_ln=\$_pe_ln; PG_${3}_i=1"
    while :; do
      eval "_pe_i=\$PG_${3}_i; _pe_ln=\$PG_${3}_ln; _pe_pat=\$PG_${3}_pat; _pe_pos=\$PG_${3}_pos"
      if [ "$_pe_i" -ge "$_pe_ln" ]; then eval "PEG_CAP_N=\$PG_${3}_cap"; return 1; fi
      eval "PEG_CAP_N=\$PG_${3}_cap"
      lget _pe_sub "$_pe_pat" "$_pe_i"
      peg_eval_sh "$_pe_sub" "$_pe_pos" $(( $3 + 1 ))
      _pe_rc=$?
      if [ "$_pe_rc" -eq 2 ]; then return 2; fi
      if [ "$_pe_rc" -eq 0 ]; then return 0; fi
      eval "PG_${3}_i=\$((PG_${3}_i + 1))"
    done
    ;;
  star|plus)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: $_pe_op requires 1 pattern arg"; return 2; fi
    lget _pe_sub "$_pe_pat" 1
    eval "PG_${3}_sub=\$_pe_sub; PG_${3}_op=\$_pe_op; PG_${3}_cur=\$_pe_pos; PG_${3}_cnt=0; PG_${3}_cap0=\$PEG_CAP_N"
    while :; do
      eval "_pe_sub=\$PG_${3}_sub; _pe_cur=\$PG_${3}_cur; PG_${3}_icap=\$PEG_CAP_N"
      peg_eval_sh "$_pe_sub" "$_pe_cur" $(( $3 + 1 ))
      _pe_rc=$?
      if [ "$_pe_rc" -eq 2 ]; then return 2; fi
      if [ "$_pe_rc" -ne 0 ]; then
        eval "PEG_CAP_N=\$PG_${3}_icap"
        break
      fi
      eval "_pe_cur=\$PG_${3}_cur; PG_${3}_cnt=\$((PG_${3}_cnt + 1))"
      if [ "$PEG_POS" -eq "$_pe_cur" ]; then break; fi
      eval "PG_${3}_cur=\$PEG_POS"
    done
    eval "_pe_op=\$PG_${3}_op; _pe_cnt=\$PG_${3}_cnt; _pe_cur=\$PG_${3}_cur"
    if [ "$_pe_op" = "plus" ] && [ "$_pe_cnt" -eq 0 ]; then
      eval "PEG_CAP_N=\$PG_${3}_cap0"
      return 1
    fi
    PEG_POS=$_pe_cur; return 0
    ;;
  opt)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: opt requires 1 pattern arg"; return 2; fi
    lget _pe_sub "$_pe_pat" 1
    eval "PG_${3}_pos=\$_pe_pos; PG_${3}_cap=\$PEG_CAP_N"
    peg_eval_sh "$_pe_sub" "$_pe_pos" $(( $3 + 1 ))
    _pe_rc=$?
    if [ "$_pe_rc" -eq 2 ]; then return 2; fi
    if [ "$_pe_rc" -eq 0 ]; then return 0; fi
    eval "PEG_CAP_N=\$PG_${3}_cap; PEG_POS=\$PG_${3}_pos"
    return 0
    ;;
  not|and)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: $_pe_op requires 1 pattern arg"; return 2; fi
    lget _pe_sub "$_pe_pat" 1
    eval "PG_${3}_op=\$_pe_op; PG_${3}_pos=\$_pe_pos; PG_${3}_cap=\$PEG_CAP_N"
    peg_eval_sh "$_pe_sub" "$_pe_pos" $(( $3 + 1 ))
    _pe_rc=$?
    if [ "$_pe_rc" -eq 2 ]; then return 2; fi
    eval "PEG_CAP_N=\$PG_${3}_cap; PEG_POS=\$PG_${3}_pos; _pe_op=\$PG_${3}_op"
    if [ "$_pe_op" = "not" ]; then
      [ "$_pe_rc" -ne 0 ] && return 0 || return 1
    else
      [ "$_pe_rc" -eq 0 ] && return 0 || return 1
    fi
    ;;
  ref)
    if [ "$_pe_ln" -ne 2 ]; then rerr "$PEG_FN: ref requires 1 rule name string"; return 2; fi
    lget _pe_a1 "$_pe_pat" 1
    vtype _pe_at "$_pe_a1"
    if [ "$_pe_at" != "S" ]; then rerr "$PEG_FN: ref requires 1 rule name string"; return 2; fi
    vget _pe_rn "$_pe_a1"
    if ! mget "$PEG_GRAM" "$_pe_rn"; then
      rerr "$PEG_FN: unknown rule '$_pe_rn'"; return 2
    fi
    peg_eval_sh "$RET" "$_pe_pos" $(( $3 + 1 ))
    return $?
    ;;
  cap)
    if [ "$_pe_ln" -ne 3 ]; then rerr "$PEG_FN: cap requires tag string and 1 pattern arg"; return 2; fi
    lget _pe_a1 "$_pe_pat" 1; lget _pe_sub "$_pe_pat" 2
    vtype _pe_at "$_pe_a1"
    if [ "$_pe_at" != "S" ]; then rerr "$PEG_FN: cap requires tag string and 1 pattern arg"; return 2; fi
    vget _pe_tag "$_pe_a1"
    _pe_ci=$PEG_CAP_N
    PEG_CAP_N=$((PEG_CAP_N + 1))
    eval "PG_${3}_ci=\$_pe_ci; PG_${3}_s=\$_pe_pos; PG_${3}_tag=\$_pe_tag"
    peg_eval_sh "$_pe_sub" "$_pe_pos" $(( $3 + 1 ))
    _pe_rc=$?
    if [ "$_pe_rc" -eq 2 ]; then return 2; fi
    eval "_pe_ci=\$PG_${3}_ci; _pe_s=\$PG_${3}_s; _pe_tag=\$PG_${3}_tag"
    if [ "$_pe_rc" -ne 0 ]; then
      PEG_CAP_N=$_pe_ci
      return 1
    fi
    eval "PEGC_T_${_pe_ci}=\$_pe_tag; PEGC_S_${_pe_ci}=\$_pe_s; PEGC_E_${_pe_ci}=\$PEG_POS"
    return 0
    ;;
  *)
    rerr "$PEG_FN: unknown pattern op '$_pe_op'"; return 2
    ;;
  esac
}

# ---- Mini Datalog Helpers ----

dl_chk_scalar_sh() {
  vtype _dcs_t "$1"
  case $_dcs_t in
  S|I|B|N) return 0 ;;
  *) rerr "datalog/query: tuple elements must be scalar (str, int, bool, nil)"; return 1 ;;
  esac
}

dl_is_var_sh() {
  # dl_is_var_sh <vid> -> returns 0 (RET=name) if string starting with '?', else 1
  vtype _div_t "$1"
  [ "$_div_t" != "S" ] && return 1
  vget _div_s "$1"
  case $_div_s in
  '?'*) RET=$_div_s; return 0 ;;
  *) return 1 ;;
  esac
}

dl_tuple_key_sh() {
  # dl_tuple_key_sh <lid> -> RET=injective canonical key
  llen _dtk_n "$1"; _dtk_i=0; _dtk_o=""
  while [ "$_dtk_i" -lt "$_dtk_n" ]; do
    lget _dtk_v "$1" "$_dtk_i"
    vtype _dtk_t "$_dtk_v"
    case $_dtk_t in
    N) _dtk_p="N" ;;
    B) vget _dtk_b "$_dtk_v"; _dtk_p="B${_dtk_b}" ;;
    I) vget _dtk_iv "$_dtk_v"; _dtk_p="I${_dtk_iv}" ;;
    S) vget _dtk_sv "$_dtk_v"; _dtk_p="S${#_dtk_sv}:${_dtk_sv}" ;;
    esac
    if [ "$_dtk_i" -eq 0 ]; then _dtk_o=$_dtk_p; else _dtk_o="${_dtk_o}|${_dtk_p}"; fi
    _dtk_i=$((_dtk_i + 1))
  done
  RET=$_dtk_o
}

dl_type_rank_sh() {
  case $1 in
  N) RET=0 ;; B) RET=1 ;; I) RET=2 ;; S) RET=3 ;; *) RET=4 ;;
  esac
}

dl_cmp_tuple_sh() {
  # dl_cmp_tuple_sh <lid1> <lid2> -> RET=-1|0|1
  llen _dc_n1 "$1"; llen _dc_n2 "$2"
  _dc_m=$_dc_n1; [ "$_dc_n2" -lt "$_dc_m" ] && _dc_m=$_dc_n2
  _dc_i=0
  while [ "$_dc_i" -lt "$_dc_m" ]; do
    lget _dc_a "$1" "$_dc_i"; lget _dc_b "$2" "$_dc_i"
    vtype _dc_ta "$_dc_a"; vtype _dc_tb "$_dc_b"
    if [ "$_dc_ta" != "$_dc_tb" ]; then
      dl_type_rank_sh "$_dc_ta"; _dc_ra=$RET
      dl_type_rank_sh "$_dc_tb"; _dc_rb=$RET
      [ "$_dc_ra" -lt "$_dc_rb" ] && { RET=-1; return 0; } || { RET=1; return 0; }
    fi
    case $_dc_ta in
    N) ;;
    B|I)
      vget2 _dc_va "$_dc_a" _dc_vb "$_dc_b"
      if [ "$_dc_va" -lt "$_dc_vb" ]; then RET=-1; return 0
      elif [ "$_dc_va" -gt "$_dc_vb" ]; then RET=1; return 0; fi ;;
    S)
      vget2 _dc_sa "$_dc_a" _dc_sb "$_dc_b"
      str_cmp "$_dc_sa" "$_dc_sb"
      if [ "$RET" -ne 0 ]; then return 0; fi ;;
    esac
    _dc_i=$((_dc_i + 1))
  done
  if [ "$_dc_n1" -lt "$_dc_n2" ]; then RET=-1
  elif [ "$_dc_n1" -gt "$_dc_n2" ]; then RET=1
  else RET=0; fi
}

dl_lookup_var_sh() {
  # dl_lookup_var_sh <var_name> -> return 0 (RET=val_vid) if bound in DLV_, else 1
  _dlv_i=$((DLV_N - 1))
  while [ "$_dlv_i" -ge 0 ]; do
    eval "_dlv_k=\$DLV_K_${_dlv_i}"
    if [ "$_dlv_k" = "$1" ]; then
      eval "RET=\$DLV_V_${_dlv_i}"
      return 0
    fi
    _dlv_i=$((_dlv_i - 1))
  done
  return 1
}

dl_match_body_sh() {
  # dl_match_body_sh <body_lid> <head_lid> <atom_idx> <depth> -> 0=ok, 2=error
  _dm_body=$1; _dm_head=$2; _dm_ai=$3; _dm_d=$4
  llen _dm_bn "$_dm_body"
  if [ "$_dm_ai" -ge "$_dm_bn" ]; then
    # Instantiate head
    llen _dm_hn "$_dm_head"
    mkl; _dm_ht=$RET
    _dm_hi=0
    while [ "$_dm_hi" -lt "$_dm_hn" ]; do
      lget _dm_hv "$_dm_head" "$_dm_hi"
      if [ "$_dm_hi" -gt 0 ] && dl_is_var_sh "$_dm_hv"; then
        _dm_vn=$RET
        if ! dl_lookup_var_sh "$_dm_vn"; then
          rerr "datalog/query: unbound variable '$_dm_vn'"; return 2
        fi
        lpush "$_dm_ht" "$RET"
      else
        lpush "$_dm_ht" "$_dm_hv"
      fi
      _dm_hi=$((_dm_hi + 1))
    done
    dl_tuple_key_sh "$_dm_ht"; _dm_hk=$RET
    if ! mget "$DLF_SET" "$_dm_hk" && ! mget "$DLN_SET" "$_dm_hk"; then
      if [ $((DLF_N + DLN_N)) -ge 10000 ]; then
        rerr "datalog/query: fact limit exceeded"; return 2
      fi
      mput "$DLN_SET" "$_dm_hk" "$V_TRUE"
      eval "DLN_${DLN_N}=\$_dm_ht"
      DLN_N=$((DLN_N + 1))
    fi
    return 0
  fi

  lget _dm_at "$_dm_body" "$_dm_ai"
  llen _dm_an "$_dm_at"
  lget _dm_pv "$_dm_at" 0
  vget _dm_pred "$_dm_pv"
  if [ "$_dm_pred" = "=" ] || [ "$_dm_pred" = "!=" ]; then
    lget _dm_t1 "$_dm_at" 1; lget _dm_t2 "$_dm_at" 2
    _dm_b1=1; _dm_v1=$_dm_t1; _dm_n1=""
    if dl_is_var_sh "$_dm_t1"; then
      _dm_n1=$RET
      if dl_lookup_var_sh "$_dm_n1"; then _dm_v1=$RET; else _dm_b1=0; fi
    fi
    _dm_b2=1; _dm_v2=$_dm_t2; _dm_n2=""
    if dl_is_var_sh "$_dm_t2"; then
      _dm_n2=$RET
      if dl_lookup_var_sh "$_dm_n2"; then _dm_v2=$RET; else _dm_b2=0; fi
    fi
    if [ "$_dm_pred" = "!=" ]; then
      if [ "$_dm_b1" -eq 0 ]; then rerr "datalog/query: unbound variable '$_dm_n1'"; return 2; fi
      if [ "$_dm_b2" -eq 0 ]; then rerr "datalog/query: unbound variable '$_dm_n2'"; return 2; fi
      if ! veq "$_dm_v1" "$_dm_v2"; then
        dl_match_body_sh "$_dm_body" "$_dm_head" $((_dm_ai + 1)) $((_dm_d + 1))
        return $?
      fi
      return 0
    else
      if [ "$_dm_b1" -eq 0 ] && [ "$_dm_b2" -eq 0 ]; then
        rerr "datalog/query: unbound variable '$_dm_n1'"; return 2
      elif [ "$_dm_b1" -eq 0 ]; then
        eval "DL_${4}_sv=\$DLV_N"
        eval "DLV_K_${DLV_N}=\$_dm_n1; DLV_V_${DLV_N}=\$_dm_v2"
        DLV_N=$((DLV_N + 1))
        dl_match_body_sh "$1" "$2" $(( $3 + 1 )) $(( $4 + 1 ))
        _dm_rc=$?
        eval "DLV_N=\$DL_${4}_sv"
        return $_dm_rc
      elif [ "$_dm_b2" -eq 0 ]; then
        eval "DL_${4}_sv=\$DLV_N"
        eval "DLV_K_${DLV_N}=\$_dm_n2; DLV_V_${DLV_N}=\$_dm_v1"
        DLV_N=$((DLV_N + 1))
        dl_match_body_sh "$1" "$2" $(( $3 + 1 )) $(( $4 + 1 ))
        _dm_rc=$?
        eval "DLV_N=\$DL_${4}_sv"
        return $_dm_rc
      else
        if veq "$_dm_v1" "$_dm_v2"; then
          dl_match_body_sh "$1" "$2" $(( $3 + 1 )) $(( $4 + 1 ))
          return $?
        fi
        return 0
      fi
    fi
  fi

  eval "DL_${4}_at=\$_dm_at; DL_${4}_an=\$_dm_an; DL_${4}_pred=\$_dm_pred; DL_${4}_fi=0"
  while :; do
    eval "_dm_fi=\$DL_${4}_fi; _dm_pred=\$DL_${4}_pred; _dm_an=\$DL_${4}_an; _dm_at=\$DL_${4}_at"
    if [ "$_dm_fi" -ge "$DL_ROUND_N" ]; then return 0; fi
    eval "DL_${4}_fi=\$((_dm_fi + 1))"
    eval "_dm_fp=\$DLF_P_${_dm_fi}; _dm_fl=\$DLF_L_${_dm_fi}; _dm_fv=\$DLF_${_dm_fi}"
    if [ "$_dm_fp" != "$_dm_pred" ] || [ "$_dm_fl" -ne "$_dm_an" ]; then continue; fi
    eval "DL_${4}_sv=\$DLV_N"
    _dm_ok=1; _dm_ti=1
    while [ "$_dm_ti" -lt "$_dm_an" ]; do
      lget _dm_at_el "$_dm_at" "$_dm_ti"
      lget _dm_ft_el "$_dm_fv" "$_dm_ti"
      if dl_is_var_sh "$_dm_at_el"; then
        _dm_vn=$RET
        if dl_lookup_var_sh "$_dm_vn"; then
          _dm_bv=$RET
          if ! veq "$_dm_bv" "$_dm_ft_el"; then _dm_ok=0; break; fi
        else
          eval "DLV_K_${DLV_N}=\$_dm_vn; DLV_V_${DLV_N}=\$_dm_ft_el"
          DLV_N=$((DLV_N + 1))
        fi
      else
        if ! veq "$_dm_at_el" "$_dm_ft_el"; then _dm_ok=0; break; fi
      fi
      _dm_ti=$((_dm_ti + 1))
    done
    if [ "$_dm_ok" -eq 1 ]; then
      dl_match_body_sh "$1" "$2" $(( $3 + 1 )) $(( $4 + 1 ))
      _dm_rc=$?
      eval "DLV_N=\$DL_${4}_sv"
      if [ "$_dm_rc" -eq 2 ]; then return 2; fi
    else
      eval "DLV_N=\$DL_${4}_sv"
    fi
  done
}

call_builtin_compute() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  peg/match|peg/parse)
    ac 3 3 || return 1
    lget _v1 "$_al" 0; lget _v2 "$_al" 1; lget _v3 "$_al" 2
    rt "$_v1" M || return 1
    rt "$_v2" S || return 1
    rt "$_v3" S || return 1
    PEG_FN=$_bn; PEG_GRAM=$_v1
    vget _pg_start "$_v2"; vget _pg_txt "$_v3"
    if ! mget "$PEG_GRAM" "$_pg_start"; then
      rerr "$_bn: unknown rule '$_pg_start'"; return 1
    fi
    _pg_root=$RET
    # Pre-index input bytes
    PEG_LEN=0; _pg_s=$_pg_txt
    while [ -n "$_pg_s" ]; do
      _pg_r=${_pg_s#?}; _pg_c=${_pg_s%"$_pg_r"}; _pg_s=$_pg_r
      ord_byte_sh "$_pg_c"
      eval "PEGB_${PEG_LEN}=\$_pg_c; PEGO_${PEG_LEN}=\$RET"
      PEG_LEN=$((PEG_LEN + 1))
    done
    PEG_STEPS=0; PEG_CAP_N=0; PEG_POS=0
    peg_eval_sh "$_pg_root" 0 0
    _pg_rc=$?
    if [ "$_pg_rc" -eq 2 ]; then return 1; fi
    mkm; _pg_res=$RET
    if [ "$_pg_rc" -eq 0 ] && { [ "$_bn" = "peg/match" ] || [ "$PEG_POS" -eq "$PEG_LEN" ]; }; then
      mput "$_pg_res" "ok" "$V_TRUE"
      mputi "$_pg_res" "end" "$PEG_POS"
      peg_slice_sh 0 "$PEG_POS"; mputs "$_pg_res" "match" "$RET"
      peg_slice_sh "$PEG_POS" "$PEG_LEN"; mputs "$_pg_res" "rest" "$RET"
      mkl; _pg_cl=$RET
      _pg_ci=0
      while [ "$_pg_ci" -lt "$PEG_CAP_N" ]; do
        eval "_pg_ct=\$PEGC_T_${_pg_ci}; _pg_cs=\$PEGC_S_${_pg_ci}; _pg_ce=\$PEGC_E_${_pg_ci}"
        mkm; _pg_cm=$RET
        mputs "$_pg_cm" "tag" "$_pg_ct"
        peg_slice_sh "$_pg_cs" "$_pg_ce"; mputs "$_pg_cm" "text" "$RET"
        mputi "$_pg_cm" "start" "$_pg_cs"
        mputi "$_pg_cm" "end" "$_pg_ce"
        lpush "$_pg_cl" "$_pg_cm"
        _pg_ci=$((_pg_ci + 1))
      done
      mput "$_pg_res" "captures" "$_pg_cl"
    elif [ "$_pg_rc" -eq 0 ]; then
      # peg/parse partial prefix match -> ok=false with partial end/match/rest and empty captures
      mput "$_pg_res" "ok" "$V_FALSE"
      mputi "$_pg_res" "end" "$PEG_POS"
      peg_slice_sh 0 "$PEG_POS"; mputs "$_pg_res" "match" "$RET"
      peg_slice_sh "$PEG_POS" "$PEG_LEN"; mputs "$_pg_res" "rest" "$RET"
      mkl; mput "$_pg_res" "captures" "$RET"
    else
      mput "$_pg_res" "ok" "$V_FALSE"
      mputi "$_pg_res" "end" 0
      mputs "$_pg_res" "match" ""
      mputs "$_pg_res" "rest" "$_pg_txt"
      mkl; mput "$_pg_res" "captures" "$RET"
    fi
    RET=$_pg_res; return 0
    ;;
  datalog/query)
    ac 3 4 || return 1
    lget _dl_facts "$_al" 0; lget _dl_rules "$_al" 1; lget _dl_goal "$_al" 2
    rt "$_dl_facts" L || return 1
    rt "$_dl_rules" L || return 1
    rt "$_dl_goal" L || return 1
    _dl_max=256
    if [ "$_ac" -eq 4 ]; then
      lget _dl_mv "$_al" 3
      rt "$_dl_mv" I || return 1
      vget _dl_max "$_dl_mv"
      if [ "$_dl_max" -lt 1 ] || [ "$_dl_max" -gt 4096 ]; then
        rerr "datalog/query: max_iters must be in 1..4096"; return 1
      fi
    fi
    # Validate goal
    llen _dl_gn "$_dl_goal"
    if [ "$_dl_gn" -eq 0 ]; then rerr "datalog/query: invalid goal tuple"; return 1; fi
    lget _dl_gpv "$_dl_goal" 0; vtype _dl_gpt "$_dl_gpv"
    if [ "$_dl_gpt" != "S" ]; then rerr "datalog/query: invalid goal tuple"; return 1; fi
    vget _dl_gp "$_dl_gpv"
    case $_dl_gp in ''|'='|'!='|'?'*) rerr "datalog/query: invalid goal tuple"; return 1 ;; esac
    _dl_gi=1
    while [ "$_dl_gi" -lt "$_dl_gn" ]; do
      lget _dl_ge "$_dl_goal" "$_dl_gi"
      dl_chk_scalar_sh "$_dl_ge" || return 1
      _dl_gi=$((_dl_gi + 1))
    done
    # Validate and index initial facts
    mkm; DLF_SET=$RET; DLF_N=0
    llen _dl_fn "$_dl_facts"; _dl_fi=0
    while [ "$_dl_fi" -lt "$_dl_fn" ]; do
      lget _dl_ft "$_dl_facts" "$_dl_fi"
      vtype _dl_ftt "$_dl_ft"
      if [ "$_dl_ftt" != "L" ]; then rerr "datalog/query: invalid fact tuple"; return 1; fi
      llen _dl_ftl "$_dl_ft"
      if [ "$_dl_ftl" -eq 0 ]; then rerr "datalog/query: invalid fact tuple"; return 1; fi
      lget _dl_fpv "$_dl_ft" 0; vtype _dl_fpt "$_dl_fpv"
      if [ "$_dl_fpt" != "S" ]; then rerr "datalog/query: invalid fact tuple"; return 1; fi
      vget _dl_fp "$_dl_fpv"
      case $_dl_fp in ''|'='|'!='|'?'*) rerr "datalog/query: invalid fact tuple"; return 1 ;; esac
      _dl_ei=1
      while [ "$_dl_ei" -lt "$_dl_ftl" ]; do
        lget _dl_fe "$_dl_ft" "$_dl_ei"
        dl_chk_scalar_sh "$_dl_fe" || return 1
        _dl_ei=$((_dl_ei + 1))
      done
      dl_tuple_key_sh "$_dl_ft"; _dl_fk=$RET
      if ! mget "$DLF_SET" "$_dl_fk"; then
        if [ "$DLF_N" -ge 10000 ]; then rerr "datalog/query: fact limit exceeded"; return 1; fi
        mput "$DLF_SET" "$_dl_fk" "$V_TRUE"
        eval "DLF_${DLF_N}=\$_dl_ft; DLF_P_${DLF_N}=\$_dl_fp; DLF_L_${DLF_N}=\$_dl_ftl"
        DLF_N=$((DLF_N + 1))
      fi
      _dl_fi=$((_dl_fi + 1))
    done
    # Validate rules up front
    llen _dl_rn "$_dl_rules"; _dl_ri=0
    while [ "$_dl_ri" -lt "$_dl_rn" ]; do
      lget _dl_rm "$_dl_rules" "$_dl_ri"
      vtype _dl_rmt "$_dl_rm"
      if [ "$_dl_rmt" != "M" ]; then rerr "datalog/query: invalid rule"; return 1; fi
      if ! mget "$_dl_rm" "head"; then rerr "datalog/query: invalid rule"; return 1; fi
      _dl_rh=$RET; vtype _dl_rht "$_dl_rh"
      if [ "$_dl_rht" != "L" ]; then rerr "datalog/query: invalid rule"; return 1; fi
      llen _dl_rhl "$_dl_rh"
      if [ "$_dl_rhl" -eq 0 ]; then rerr "datalog/query: invalid rule"; return 1; fi
      lget _dl_rhp "$_dl_rh" 0; vtype _dl_rhpt "$_dl_rhp"
      if [ "$_dl_rhpt" != "S" ]; then rerr "datalog/query: invalid rule"; return 1; fi
      vget _dl_rhps "$_dl_rhp"
      case $_dl_rhps in ''|'='|'!='|'?'*) rerr "datalog/query: invalid rule"; return 1 ;; esac
      if ! mget "$_dl_rm" "body"; then rerr "datalog/query: invalid rule"; return 1; fi
      _dl_rb=$RET; vtype _dl_rbt "$_dl_rb"
      if [ "$_dl_rbt" != "L" ]; then rerr "datalog/query: invalid rule"; return 1; fi
      _dl_ei=1
      while [ "$_dl_ei" -lt "$_dl_rhl" ]; do
        lget _dl_he "$_dl_rh" "$_dl_ei"; dl_chk_scalar_sh "$_dl_he" || return 1
        _dl_ei=$((_dl_ei + 1))
      done
      llen _dl_rbl "$_dl_rb"; _dl_bi=0
      while [ "$_dl_bi" -lt "$_dl_rbl" ]; do
        lget _dl_ba "$_dl_rb" "$_dl_bi"; vtype _dl_bat "$_dl_ba"
        if [ "$_dl_bat" != "L" ]; then rerr "datalog/query: invalid rule"; return 1; fi
        llen _dl_bal "$_dl_ba"
        if [ "$_dl_bal" -eq 0 ]; then rerr "datalog/query: invalid rule"; return 1; fi
        lget _dl_bap "$_dl_ba" 0; vtype _dl_bapt "$_dl_bap"
        if [ "$_dl_bapt" != "S" ]; then rerr "datalog/query: invalid rule"; return 1; fi
        vget _dl_baps "$_dl_bap"
        case $_dl_baps in ''|'?'*) rerr "datalog/query: invalid rule"; return 1 ;; esac
        if [ "$_dl_baps" = "=" ] || [ "$_dl_baps" = "!=" ]; then
          if [ "$_dl_bal" -ne 3 ]; then rerr "datalog/query: '=' and '!=' require 2 arguments"; return 1; fi
        fi
        _dl_ei=1
        while [ "$_dl_ei" -lt "$_dl_bal" ]; do
          lget _dl_be "$_dl_ba" "$_dl_ei"; dl_chk_scalar_sh "$_dl_be" || return 1
          _dl_ei=$((_dl_ei + 1))
        done
        _dl_bi=$((_dl_bi + 1))
      done
      eval "DLR_H_${_dl_ri}=\$_dl_rh; DLR_B_${_dl_ri}=\$_dl_rb"
      _dl_ri=$((_dl_ri + 1))
    done
    # Fixed-point evaluation rounds
    _dl_it=0
    while :; do
      mkm; DLN_SET=$RET; DLN_N=0
      DL_ROUND_N=$DLF_N
      _dl_ri=0
      while [ "$_dl_ri" -lt "$_dl_rn" ]; do
        eval "_dl_rh=\$DLR_H_${_dl_ri}; _dl_rb=\$DLR_B_${_dl_ri}"
        DLV_N=0
        dl_match_body_sh "$_dl_rb" "$_dl_rh" 0 0
        [ $? -eq 2 ] && return 1
        _dl_ri=$((_dl_ri + 1))
      done
      if [ "$DLN_N" -eq 0 ]; then break; fi
      _dl_it=$((_dl_it + 1))
      if [ "$_dl_it" -gt "$_dl_max" ]; then
        rerr "datalog/query: max iterations exceeded"; return 1
      fi
      _dl_ni=0
      while [ "$_dl_ni" -lt "$DLN_N" ]; do
        eval "_dl_nt=\$DLN_${_dl_ni}"
        dl_tuple_key_sh "$_dl_nt"; _dl_nk=$RET
        mput "$DLF_SET" "$_dl_nk" "$V_TRUE"
        lget _dl_npv "$_dl_nt" 0; vget _dl_np "$_dl_npv"; llen _dl_nl "$_dl_nt"
        eval "DLF_${DLF_N}=\$_dl_nt; DLF_P_${DLF_N}=\$_dl_np; DLF_L_${DLF_N}=\$_dl_nl"
        DLF_N=$((DLF_N + 1))
        _dl_ni=$((_dl_ni + 1))
      done
    done
    # Match goal against all derived facts
    _dl_mn=0; _dl_fi=0
    while [ "$_dl_fi" -lt "$DLF_N" ]; do
      eval "_dl_fp=\$DLF_P_${_dl_fi}; _dl_fl=\$DLF_L_${_dl_fi}; _dl_fv=\$DLF_${_dl_fi}"
      if [ "$_dl_fp" = "$_dl_gp" ] && [ "$_dl_fl" -eq "$_dl_gn" ]; then
        DLV_N=0; _dl_ok=1; _dl_ti=1
        while [ "$_dl_ti" -lt "$_dl_gn" ]; do
          lget _dl_ge "$_dl_goal" "$_dl_ti"
          lget _dl_fe "$_dl_fv" "$_dl_ti"
          if dl_is_var_sh "$_dl_ge"; then
            _dl_vn=$RET
            if dl_lookup_var_sh "$_dl_vn"; then
              _dl_bv=$RET
              if ! veq "$_dl_bv" "$_dl_fe"; then _dl_ok=0; break; fi
            else
              eval "DLV_K_${DLV_N}=\$_dl_vn; DLV_V_${DLV_N}=\$_dl_fe"
              DLV_N=$((DLV_N + 1))
            fi
          else
            if ! veq "$_dl_ge" "$_dl_fe"; then _dl_ok=0; break; fi
          fi
          _dl_ti=$((_dl_ti + 1))
        done
        if [ "$_dl_ok" -eq 1 ]; then
          eval "DLM_${_dl_mn}=\$_dl_fv"
          _dl_mn=$((_dl_mn + 1))
        fi
      fi
      _dl_fi=$((_dl_fi + 1))
    done
    # Deterministic insertion sort on matched tuples
    _dl_si=1
    while [ "$_dl_si" -lt "$_dl_mn" ]; do
      eval "_dl_kv=\$DLM_${_dl_si}"
      _dl_sj=$((_dl_si - 1))
      while [ "$_dl_sj" -ge 0 ]; do
        eval "_dl_jv=\$DLM_${_dl_sj}"
        dl_cmp_tuple_sh "$_dl_jv" "$_dl_kv"
        if [ "$RET" -gt 0 ]; then
          eval "DLM_$((_dl_sj + 1))=\$_dl_jv"
          _dl_sj=$((_dl_sj - 1))
        else
          break
        fi
      done
      eval "DLM_$((_dl_sj + 1))=\$_dl_kv"
      _dl_si=$((_dl_si + 1))
    done
    mkl; _dl_out=$RET
    _dl_si=0
    while [ "$_dl_si" -lt "$_dl_mn" ]; do
      eval "_dl_mv=\$DLM_${_dl_si}"
      lpush "$_dl_out" "$_dl_mv"
      _dl_si=$((_dl_si + 1))
    done
    RET=$_dl_out; return 0
    ;;
  *)
    return 127
    ;;
  esac
}
