# @doc-module POSIX sh Tagged Heap & Data Structures
# @doc-desc Global VM value representation (nil, bool, int, str, sym, list, map, closure, macro, builtin), lexical environment frames, deep structural equality, and O(N) JSON serialization.
# @doc-c-peer src/c/00_core.c
# ---- Global VM State -------------------------------------------------------
HEAP_N=0
SYM_N=0
ENV_N=0
SP=0
RET=0
ERR=0
ERR_MSG=""
CTRL=0
CTRL_VAL=0
CTRL_LINE=0
CALL_DEPTH=0
EVAL_DEPTH=0
SH_EX=0
SH_READ_N1=-1
RL_EOF=0
ERR_TRACE_N=0
CUR_LINE=0
ERR_LINE=0
ERR_FILE=""
ROOT_ENV=0
SHIMU_ARGS_LID=0
SCRIPT_DEPTH=0
LOAD_DEPTH=0
MOD_CACHE=0
IMPORTING_N=0

# ---- Error handling --------------------------------------------------------
rerr() {
  if [ "$ERR" -eq 0 ]; then
    ERR_LINE=$CUR_LINE
    if [ "$ERR_LINE" -gt 0 ] && [ "$SCRIPT_DEPTH" -gt 0 ]; then
      eval "ERR_FILE=\$SCRIPT_STACK_${SCRIPT_DEPTH}"
    else
      ERR_FILE=""
    fi
  fi
  ERR=1
  ERR_MSG=$1
  RET=$V_NIL
  if [ "$ERR_TRACE_N" -eq 0 ] && [ "$CALL_DEPTH" -gt 0 ]; then
    _et_i=$CALL_DEPTH
    _et_k=0
    while [ "$_et_i" -ge 1 ]; do
      eval "_et_fn=\$CALL_NAME_$_et_i"
      eval "ERR_TRACE_${_et_k}=\$_et_fn"
      _et_k=$((_et_k + 1))
      _et_i=$((_et_i - 1))
    done
    ERR_TRACE_N=$_et_k
  fi
}

push_sp() { SP=$((SP + 1)); }
pop_sp() { SP=$((SP - 1)); }
pop_err() { [ "$ERR" -ne 0 ] && { SP=$((SP - 1)); return 0; }; return 1; }
pop_stop() { if [ "$ERR" -ne 0 ] || [ "$CTRL" -ne 0 ]; then SP=$((SP - 1)); return 0; fi; return 1; }
push_en_sp() { SP=$((SP + 1)); eval "F${SP}_pl=\$_en_pl"; }
pop_en_sp() { eval "CUR_LINE=\$F${SP}_pl"; SP=$((SP - 1)); }
pop_en_err() { if [ "$ERR" -ne 0 ]; then eval "CUR_LINE=\$F${SP}_pl"; SP=$((SP - 1)); return 0; fi; return 1; }
pop_en_stop() { if [ "$ERR" -ne 0 ] || [ "$CTRL" -ne 0 ]; then eval "CUR_LINE=\$F${SP}_pl"; SP=$((SP - 1)); return 0; fi; return 1; }

rerr_stray_ctrl_sh() {
  _sc_c=$CTRL
  _sc_l=${CTRL_LINE:-0}
  CTRL=0; CTRL_VAL=0; CTRL_LINE=0
  [ "$_sc_l" -gt 0 ] && CUR_LINE=$_sc_l
  case $_sc_c in
  1) rerr "break: not inside loop" ;;
  2) rerr "continue: not inside loop" ;;
  3) rerr "return: not inside function" ;;
  4) rerr "recur: not inside loop or fn" ;;
  esac
  return 1
}

realpath_sh() {
  _rp_p=$1
  _rp_arg=$_rp_p
  case $_rp_arg in -*) _rp_arg="./$_rp_arg" ;; esac
  if command -v realpath >/dev/null 2>&1 && _rp_r=$(realpath "$_rp_arg" 2>/dev/null && printf x); then
    _rp_r=${_rp_r%x}; RET=${_rp_r%"$NL"}; return 0
  elif command -v readlink >/dev/null 2>&1 && _rp_r=$(readlink -f "$_rp_arg" 2>/dev/null && printf x); then
    _rp_r=${_rp_r%x}; RET=${_rp_r%"$NL"}; return 0
  elif [ -d "$_rp_p" ]; then
    if _rp_r=$(cd -P -- "$_rp_p" 2>/dev/null && pwd -P && printf x); then
      _rp_r=${_rp_r%x}; RET=${_rp_r%"$NL"}; return 0
    fi
  else
    case $_rp_p in
    */*) _rp_d=${_rp_p%/*}; [ -z "$_rp_d" ] && _rp_d="/"; _rp_b=${_rp_p##*/} ;;
    *)   _rp_d="."; _rp_b=$_rp_p ;;
    esac
    if _rp_rd=$(cd -P -- "$_rp_d" 2>/dev/null && pwd -P && printf x); then
      _rp_rd=${_rp_rd%x}; _rp_rd=${_rp_rd%"$NL"}
      [ "$_rp_rd" = "/" ] && RET="/$_rp_b" || RET="${_rp_rd}/${_rp_b}"
      return 0
    fi
  fi
  RET=$_rp_p; return 1
}

script_path_push_sh() {
  realpath_sh "$1"
  _spp_p=$RET
  SCRIPT_DEPTH=$((SCRIPT_DEPTH + 1))
  eval "SCRIPT_STACK_${SCRIPT_DEPTH}=\$_spp_p"
}

script_path_pop_sh() {
  if [ "$SCRIPT_DEPTH" -gt 0 ]; then
    SCRIPT_DEPTH=$((SCRIPT_DEPTH - 1))
  fi
}

path_dirname_str_sh() {
  _pds=$1
  while :; do
    case $_pds in
    ""|/) break ;;
    */) _pds=${_pds%/} ;;
    *) break ;;
    esac
  done
  case $_pds in
  "") RET="." ;;
  /)  RET="/" ;;
  */*)
    _pds_d=${_pds%/*}
    [ -z "$_pds_d" ] && _pds_d="/"
    RET=$_pds_d
    ;;
  *) RET="." ;;
  esac
}

probe_read_n1_sh() {
  if [ "${SH_READ_N1:-0}" -lt 0 ]; then
    IFS= read -r -n 1 _rn1_t </dev/null 2>/dev/null
    if [ "$?" -eq 1 ]; then SH_READ_N1=1; else SH_READ_N1=0; fi
  fi
}

read_line_eintr_sh() {
  # read_line_eintr_sh <fd:0|3..9> <env_id> -> RET=line (no \n), RL_EOF=0|1; returns 1 on trap error
  push_sp
  eval "F${SP}_rl=\"\"; F${SP}_re=\$2; F${SP}_rfd=\$1"
  RL_EOF=0
  if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
    probe_read_n1_sh
  fi
  if [ "${SIG_HAS_TRAP:-0}" -ne 0 ] && [ "${SH_READ_N1:-0}" -eq 1 ]; then
    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        eval "_rle=\$F${SP}_re"
        if ! dispatch_pending_signals_sh "$_rle"; then pop_sp; return 1; fi
      fi
      eval "_rlfd=\$F${SP}_rfd"
      if [ "$_rlfd" -eq 3 ] && [ "${IPC_AVAIL:-0}" -ne 1 ]; then RL_EOF=1; break; fi
      _rlc=""
      case $_rlfd in
      0) IFS= read -r -n 1 _rlc; _rlrc=$? ;;
      3) IFS= read -r -n 1 _rlc <&3; _rlrc=$? ;;
      4) IFS= read -r -n 1 _rlc <&4; _rlrc=$? ;;
      5) IFS= read -r -n 1 _rlc <&5; _rlrc=$? ;;
      6) IFS= read -r -n 1 _rlc <&6; _rlrc=$? ;;
      7) IFS= read -r -n 1 _rlc <&7; _rlrc=$? ;;
      8) IFS= read -r -n 1 _rlc <&8; _rlrc=$? ;;
      9) IFS= read -r -n 1 _rlc <&9; _rlrc=$? ;;
      esac
      if [ "$_rlrc" -ne 0 ]; then
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          eval "_rle=\$F${SP}_re"
          if ! dispatch_pending_signals_sh "$_rle"; then pop_sp; return 1; fi
          eval "_rlfd=\$F${SP}_rfd"
          if [ "$_rlfd" -eq 3 ] && [ "${IPC_AVAIL:-0}" -ne 1 ]; then RL_EOF=1; break; fi
          continue
        fi
        RL_EOF=1
        break
      fi
      if [ -z "$_rlc" ]; then
        break
      fi
      eval "F${SP}_rl=\"\${F${SP}_rl}\${_rlc}\""
    done
  else
    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        eval "_rle=\$F${SP}_re"
        if ! dispatch_pending_signals_sh "$_rle"; then pop_sp; return 1; fi
      fi
      eval "_rlfd=\$F${SP}_rfd"
      if [ "$_rlfd" -eq 3 ] && [ "${IPC_AVAIL:-0}" -ne 1 ]; then RL_EOF=1; break; fi
      _rll=""
      case $_rlfd in
      0) IFS= read -r _rll; _rlrc=$? ;;
      3) IFS= read -r _rll <&3; _rlrc=$? ;;
      4) IFS= read -r _rll <&4; _rlrc=$? ;;
      5) IFS= read -r _rll <&5; _rlrc=$? ;;
      6) IFS= read -r _rll <&6; _rlrc=$? ;;
      7) IFS= read -r _rll <&7; _rlrc=$? ;;
      8) IFS= read -r _rll <&8; _rlrc=$? ;;
      9) IFS= read -r _rll <&9; _rlrc=$? ;;
      esac
      if [ "$_rlrc" -ne 0 ]; then
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          eval "F${SP}_rl=\"\${F${SP}_rl}\${_rll}\"; _rle=\$F${SP}_re"
          if ! dispatch_pending_signals_sh "$_rle"; then pop_sp; return 1; fi
          eval "_rlfd=\$F${SP}_rfd"
          if [ "$_rlfd" -eq 3 ] && [ "${IPC_AVAIL:-0}" -ne 1 ]; then RL_EOF=1; break; fi
          continue
        fi
        eval "F${SP}_rl=\"\${F${SP}_rl}\${_rll}\""
        RL_EOF=1
        break
      fi
      eval "F${SP}_rl=\"\${F${SP}_rl}\${_rll}\""
      break
    done
  fi
  eval "RET=\$F${SP}_rl"
  pop_sp
  return 0
}
f_step() { eval "_ci=\$F${SP}_i; _cn=\$F${SP}_n"; [ "$_ci" -lt "$_cn" ]; }
f_el() { eval "_el=\$VL_${_cxs}_${_ci}"; }
lget() { eval "$1=\$VL_${2}_${3}"; }
vget() { eval "$1=\$VV_$2"; }
vget2() { eval "$1=\$VV_$2; $3=\$VV_$4"; }
llen() { eval "$1=\$VL_$2"; }
vtype() { eval "$1=\$VT_$2"; }
f_inc_i() { eval "F${SP}_i=\$((F${SP}_i + 1))"; }
get_v1() { eval "_v1=\$VL_${_al}_0"; }
get_v12() { eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1"; }
f_xfe() { eval "_cxs=\$F${SP}_xs; _cfn=\$F${SP}_fn; _cenv=\$F${SP}_env"; }

# ---- Symbol interning (2-char+len bucketed table, pure POSIX sh) -----------
intern_sym() {
  case $1 in
  [a-zA-Z]*)
    _ib_r=${1#?}
    _ib=${1%"$_ib_r"}
    case $_ib_r in
    [a-zA-Z0-9]*)
      _ib_r2=${_ib_r#?}
      _ib="${_ib}${_ib_r%"$_ib_r2"}_${#1}"
      ;;
    *)
      _ib="${_ib}_${#1}"
      ;;
    esac
    ;;
  *) _ib="X_${#1}" ;;
  esac
  eval "_blist=\${SB_${_ib}:-}"
  for _isid in $_blist; do
    eval "_iname=\$SYM_NAME_$_isid"
    if [ "$_iname" = "$1" ]; then
      RET=$_isid
      return 0
    fi
  done
  SYM_N=$((SYM_N + 1))
  _in=$1
  eval "SYM_NAME_$SYM_N=\$_in"
  if [ -n "$_blist" ]; then
    eval "SB_${_ib}=\"\${SB_${_ib}} \$SYM_N\""
  else
    eval "SB_${_ib}=\$SYM_N"
  fi
  RET=$SYM_N
}

# ---- Heap Constructors -----------------------------------------------------
mk_nil() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  eval "VT_$RET=N"
}

mk_bool() {
  if [ "$1" = "1" ]; then
    RET=$V_TRUE
  else
    RET=$V_FALSE
  fi
}

mki() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _mv=$1
  # Canonicalize base-10 integer (strip leading zeros, normalize -0 -> 0)
  case $_mv in
  -0|-0[0-9]*)
    _mvd=${_mv#-}
    _mvd=${_mvd#"${_mvd%%[!0]*}"}
    if [ -z "$_mvd" ]; then _mv=0; else _mv="-$_mvd"; fi
    ;;
  0[0-9]*)
    _mvd=${_mv#"${_mv%%[!0]*}"}
    if [ -z "$_mvd" ]; then _mv=0; else _mv=$_mvd; fi
    ;;
  esac
  eval "VT_$RET=I; VV_$RET=\$_mv"
}

mks() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _mv=$1
  eval "VT_$RET=S; VV_$RET=\$_mv"
}

mk_sym() {
  intern_sym "$1"
  _msid=$RET
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _mv=$1
  eval "VT_$RET=Y; VV_$RET=\$_mv; VS_$RET=\$_msid"
}

mkl() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  eval "VT_$RET=L; VL_$RET=0"
}

lpush() {
  # lpush <list_id> <val_id>
  eval "_lidx=\$VL_$1"
  eval "VL_${1}_${_lidx}=\$2; VL_$1=$((_lidx + 1))"
}

mkm() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  eval "VT_$RET=M; VM_$RET=0"
}

mput() {
  # mput <map_id> <key_str> <val_id> (lazy O(1) index for maps >= 16 keys)
  eval "_mn=\$VM_$1; _mx=\${VMX_${1}:-0}"
  if [ "$_mx" -eq 1 ]; then
    _mp_sret=$RET
    intern_sym "$2"; _mp_kid=$RET
    RET=$_mp_sret
    eval "_mpos=\${VMI_${1}_${_mp_kid}:-}"
    if [ -n "$_mpos" ]; then
      eval "VMV_${1}_${_mpos}=\$3"
      return 0
    fi
    _mk=$2
    eval "VMK_${1}_${_mn}=\$_mk; VMV_${1}_${_mn}=\$3; VMKID_${1}_${_mn}=\$_mp_kid; VMI_${1}_${_mp_kid}=\$_mn; VM_$1=$((_mn + 1))"
    return 0
  fi
  _mi=0
  while [ "$_mi" -lt "$_mn" ]; do
    eval "_mk=\$VMK_${1}_${_mi}"
    if [ "$_mk" = "$2" ]; then
      eval "VMV_${1}_${_mi}=\$3"
      return 0
    fi
    _mi=$((_mi + 1))
  done
  _mk=$2
  eval "VMK_${1}_${_mn}=\$_mk; VMV_${1}_${_mn}=\$3"
  _mn=$((_mn + 1))
  eval "VM_$1=\$_mn"
  if [ "$_mn" -ge 16 ]; then
    _mp_sret=$RET
    eval "VMX_$1=1"
    _mi=0
    while [ "$_mi" -lt "$_mn" ]; do
      eval "_mk=\$VMK_${1}_${_mi}"
      intern_sym "$_mk"
      eval "VMKID_${1}_${_mi}=\$RET; VMI_${1}_${RET}=\$_mi"
      _mi=$((_mi + 1))
    done
    RET=$_mp_sret
  fi
}

mget() {
  # mget <map_id> <key_str> -> RET=val_id, return 0 if found else 1
  eval "_mx=\${VMX_${1}:-0}"
  if [ "$_mx" -eq 1 ]; then
    intern_sym "$2"; _mg_kid=$RET
    eval "_mpos=\${VMI_${1}_${_mg_kid}:-}"
    if [ -n "$_mpos" ]; then
      eval "RET=\$VMV_${1}_${_mpos}"
      return 0
    fi
    return 1
  fi
  eval "_mn=\$VM_$1"
  _mi=0
  while [ "$_mi" -lt "$_mn" ]; do
    eval "_mk=\$VMK_${1}_${_mi}"
    if [ "$_mk" = "$2" ]; then
      eval "RET=\$VMV_${1}_${_mi}"
      return 0
    fi
    _mi=$((_mi + 1))
  done
  return 1
}

mputs() { mks "$3"; mput "$1" "$2" "$RET"; }
mputi() { mki "$3"; mput "$1" "$2" "$RET"; }
lpushs() { mks "$2"; lpush "$1" "$RET"; }
lpushi() { mki "$2"; lpush "$1" "$RET"; }

mk_fn() {
  # mk_fn <params_lid> <body_lid> <env_id> [name]
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _fnm=${4:-<fn>}
  eval "VT_$RET=F; VFP_$RET=\$1; VFB_$RET=\$2; VFE_$RET=\$3; VFN_$RET=\$_fnm"
}

mk_macro() {
  # mk_macro <params_lid> <body_lid> <env_id> [name]
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _fnm=${4:-<macro>}
  eval "VT_$RET=X; VFP_$RET=\$1; VFB_$RET=\$2; VFE_$RET=\$3; VFN_$RET=\$_fnm"
}

mk_prim() {
  HEAP_N=$((HEAP_N + 1))
  RET=$HEAP_N
  _mv=$1
  eval "VT_$RET=P; VV_$RET=\$_mv"
}

is_truthy() {
  eval "_tt=\$VT_$1"
  if [ "$_tt" = "N" ]; then
    return 1
  elif [ "$_tt" = "B" ]; then
    eval "_tv=\$VV_$1"
    [ "$_tv" = "1" ] && return 0 || return 1
  fi
  return 0
}

# ---- Environments ----------------------------------------------------------
env_new() {
  ENV_N=$((ENV_N + 1))
  RET=$ENV_N
  eval "EP_$RET=\$1"
}

env_def() {
  # env_def <env_id> <sym_id> <val_id>
  eval "EB_${1}_${2}=\$3"
}

env_get() {
  # env_get <env_id> <sym_id> -> RET=val_id, returns 0 or 1
  _ee=$1
  while [ "$_ee" -gt 0 ]; do
    eval "if [ \"\${EB_${_ee}_${2}+set}\" = set ]; then RET=\$EB_${_ee}_${2}; return 0; fi"
    eval "_ee=\$EP_$_ee"
  done
  return 1
}

env_set() {
  # env_set <env_id> <sym_id> <val_id> -> returns 0 or 1
  _ee=$1
  while [ "$_ee" -gt 0 ]; do
    eval "if [ \"\${EB_${_ee}_${2}+set}\" = set ]; then EB_${_ee}_${2}=\$3; return 0; fi"
    eval "_ee=\$EP_$_ee"
  done
  return 1
}

def_prim() {
  intern_sym "$1"
  _psid=$RET
  mk_prim "$1"
  env_def "$ROOT_ENV" "$_psid" "$RET"
}

# ---- String Utilities (pure POSIX sh, zero forks) --------------------------
is_int() {
  # Validate base-10 signed 64-bit integer syntax and range (zero forks)
  case $1 in
  ''|'-') return 1 ;;
  '-'*)
    _iv_neg=1
    _iv_num=${1#-}
    ;;
  *)
    _iv_neg=0
    _iv_num=$1
    ;;
  esac
  case $_iv_num in
  *[!0-9]*) return 1 ;;
  esac
  _iv_num=${_iv_num#"${_iv_num%%[!0]*}"}
  [ -z "$_iv_num" ] && return 0
  _iv_len=${#_iv_num}
  if [ "$_iv_len" -lt 19 ]; then return 0; fi
  if [ "$_iv_len" -gt 19 ]; then return 1; fi
  if [ "$_iv_neg" -eq 1 ]; then
    _iv_lim="9223372036854775808"
  else
    _iv_lim="9223372036854775807"
  fi
  [ "$_iv_num" = "$_iv_lim" ] && return 0
  _iv_a=$_iv_num
  _iv_b=$_iv_lim
  while [ -n "$_iv_a" ]; do
    _iv_ra=${_iv_a#?}
    _iv_da=${_iv_a%"$_iv_ra"}
    _iv_rb=${_iv_b#?}
    _iv_db=${_iv_b%"$_iv_rb"}
    if [ "$_iv_da" != "$_iv_db" ]; then
      [ "$_iv_da" -lt "$_iv_db" ] && return 0 || return 1
    fi
    _iv_a=$_iv_ra
    _iv_b=$_iv_rb
  done
  return 0
}

str_drop_front() {
  # str_drop_front <str> <n> -> RET
  _sd=$1
  _sn=$2
  while [ "$_sn" -ge 16 ]; do _sd=${_sd#????????????????}; _sn=$((_sn - 16)); done
  while [ "$_sn" -ge 4 ];  do _sd=${_sd#????}; _sn=$((_sn - 4)); done
  while [ "$_sn" -ge 1 ];  do _sd=${_sd#?}; _sn=$((_sn - 1)); done
  RET=$_sd
}

str_drop_back() {
  # str_drop_back <str> <n> -> RET
  _sd=$1
  _sn=$2
  while [ "$_sn" -ge 16 ]; do _sd=${_sd%????????????????}; _sn=$((_sn - 16)); done
  while [ "$_sn" -ge 4 ];  do _sd=${_sd%????}; _sn=$((_sn - 4)); done
  while [ "$_sn" -ge 1 ];  do _sd=${_sd%?}; _sn=$((_sn - 1)); done
  RET=$_sd
}

str_trim_ws() {
  _st=$1
  _st=${_st#"${_st%%[!"$WS"]*}"}
  _st=${_st%"${_st##*[!"$WS"]}"}
  RET=$_st
}

json_escape_str() {
  # json_escape_str <raw_str> -> RET (with surrounding quotes, RFC 8259 compliant)
  _js=$1
  case $_js in
  *[\"\\"$CTRL_CHARS"]*) ;;
  *) RET="\"${_js}\""; return 0 ;;
  esac
  if [ "${#_js}" -gt 1024 ] && command -v python3 >/dev/null 2>&1; then
    _jpy=$(printf '%s' "$_js" | python3 -I -W ignore -c '
import sys
b = sys.stdin.buffer.read()
out = bytearray(b"\"")
for c in b:
    if c == 34: out.extend(b"\\\"")
    elif c == 92: out.extend(b"\\\\")
    elif c == 10: out.extend(b"\\n")
    elif c == 9: out.extend(b"\\t")
    elif c == 13: out.extend(b"\\r")
    elif c < 32: out.extend(f"\\u{c:04x}".encode("ascii"))
    else: out.append(c)
out.append(34)
sys.stdout.buffer.write(out)
' 2>/dev/null && printf x)
    if [ -n "$_jpy" ]; then
      RET=${_jpy%x}
      return 0
    fi
  fi
  _jout='"'
  while [ -n "$_js" ]; do
    _jchunk=${_js%%[\"\\"$CTRL_CHARS"]*}
    if [ -n "$_jchunk" ]; then
      _jout="${_jout}${_jchunk}"
      _js=${_js#"$_jchunk"}
    fi
    [ -z "$_js" ] && break
    _jrest=${_js#?}
    _jch=${_js%"$_jrest"}
    _js=$_jrest
    case $_jch in
    '"')    _jout="${_jout}\\\"" ;;
    '\')    _jout="${_jout}\\\\" ;;
    "$NL")  _jout="${_jout}\\n" ;;
    "$TAB") _jout="${_jout}\\t" ;;
    "$CR")  _jout="${_jout}\\r" ;;
    ["$CTRL_CHARS"])
      _jhex=$(printf '\\u%04x' "'$_jch")
      _jout="${_jout}${_jhex}"
      ;;
    *) _jout="${_jout}${_jch}" ;;
    esac
  done
  RET="${_jout}\""
}

# ---- Value Formatting (recursive, uses frame stack SP) ---------------------
v2s() {
  # v2s <val_id> <repr_mode: 0=raw str, 1=quoted repr> [depth] -> RET (string)
  _vts_d=${3:-0}
  if [ "$_vts_d" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  eval "_vt=\$VT_$1"
  case $_vt in
  N) RET="nil"; return 0 ;;
  B)
    eval "_vv=\$VV_$1"
    [ "$_vv" = "1" ] && RET="true" || RET="false"
    return 0
    ;;
  I|Y) eval "RET=\$VV_$1"; return 0 ;;
  S)
    eval "_vv=\$VV_$1"
    if [ "$2" = "1" ]; then
      json_escape_str "$_vv"
    else
      RET=$_vv
    fi
    return 0
    ;;
  F)
    eval "_vfn=\${VFN_$1:-<fn>}"
    if [ -n "$_vfn" ] && [ "$_vfn" != "<fn>" ]; then RET="<fn:${_vfn}>"; else RET="<fn>"; fi
    return 0 ;;
  X)
    eval "_vfn=\${VFN_$1:-<macro>}"
    if [ -n "$_vfn" ] && [ "$_vfn" != "<macro>" ]; then RET="<macro:${_vfn}>"; else RET="<macro>"; fi
    return 0 ;;
  P) eval "RET=\"<builtin:\$VV_$1>\""; return 0 ;;
  L)
    push_sp
    eval "F${SP}_id=\$1; F${SP}_mode=\$2; F${SP}_d=\$((_vts_d + 1)); F${SP}_out='('; F${SP}_i=0"
    eval "F${SP}_n=\$VL_$1"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_el=\$VL_${_cid}_${_ci}"
      v2s "$_el" 1 "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co} ${RET}"
      else
        _co="${_co}${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "RET=\"\${F${SP}_out})\""
    pop_sp
    return 0
    ;;
  M)
    push_sp
    eval "F${SP}_id=\$1; F${SP}_d=\$((_vts_d + 1)); F${SP}_out='{'; F${SP}_i=0"
    eval "F${SP}_n=\$VM_$1"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_ck=\$VMK_${_cid}_${_ci}"
      eval "_cv=\$VMV_${_cid}_${_ci}"
      json_escape_str "$_ck"
      eval "F${SP}_ks=\$RET"
      v2s "$_cv" 1 "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _cks=\$F${SP}_ks; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co}, ${_cks}: ${RET}"
      else
        _co="${_co}${_cks}: ${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "RET=\"\${F${SP}_out}}\""
    pop_sp
    return 0
    ;;
  esac
  RET="<unknown>"
}

val_to_json() {
  # val_to_json <val_id> [depth] -> RET (JSON string)
  _vtj_d=${2:-0}
  if [ "$_vtj_d" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "json/encode: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  eval "_vt=\$VT_$1"
  case $_vt in
  N) RET="null"; return 0 ;;
  B)
    eval "_vv=\$VV_$1"
    [ "$_vv" = "1" ] && RET="true" || RET="false"
    return 0
    ;;
  I) eval "RET=\$VV_$1"; return 0 ;;
  S|Y)
    eval "_vv=\$VV_$1"
    json_escape_str "$_vv"
    return 0
    ;;
  F|P)
    rerr "json/encode: cannot encode fn"
    return 1
    ;;
  X)
    rerr "json/encode: cannot encode macro"
    return 1
    ;;
  L)
    push_sp
    eval "F${SP}_id=\$1; F${SP}_d=\$((_vtj_d + 1)); F${SP}_out='['; F${SP}_i=0"
    eval "F${SP}_n=\$VL_$1"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_el=\$VL_${_cid}_${_ci}"
      val_to_json "$_el" "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co},${RET}"
      else
        _co="${_co}${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "RET=\"\${F${SP}_out}]\""
    pop_sp
    return 0
    ;;
  M)
    push_sp
    eval "F${SP}_id=\$1; F${SP}_d=\$((_vtj_d + 1)); F${SP}_out='{'; F${SP}_i=0"
    eval "F${SP}_n=\$VM_$1"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_ck=\$VMK_${_cid}_${_ci}"
      eval "_cv=\$VMV_${_cid}_${_ci}"
      json_escape_str "$_ck"
      eval "F${SP}_ks=\$RET"
      val_to_json "$_cv" "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _cks=\$F${SP}_ks; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co},${_cks}:${RET}"
      else
        _co="${_co}${_cks}:${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "RET=\"\${F${SP}_out}}\""
    pop_sp
    return 0
    ;;
  esac
  RET="null"
}

json_indent_str() {
  # json_indent_str <depth> -> RET (2 * depth spaces)
  _ji_n=$1
  _ji_s=""
  while [ "$_ji_n" -gt 0 ]; do
    _ji_s="${_ji_s}  "
    _ji_n=$((_ji_n - 1))
  done
  RET=$_ji_s
}

val_to_json_pretty() {
  # val_to_json_pretty <val_id> <depth> -> RET
  if [ "$2" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "json/encode: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  eval "_vt=\$VT_$1"
  case $_vt in
  N) RET="null"; return 0 ;;
  B)
    eval "_vv=\$VV_$1"
    [ "$_vv" = "1" ] && RET="true" || RET="false"
    return 0
    ;;
  I) eval "RET=\$VV_$1"; return 0 ;;
  S|Y)
    eval "_vv=\$VV_$1"
    json_escape_str "$_vv"
    return 0
    ;;
  F|P)
    rerr "json/encode: cannot encode fn"
    return 1
    ;;
  X)
    rerr "json/encode: cannot encode macro"
    return 1
    ;;
  L)
    eval "_pn=\$VL_$1"
    if [ "$_pn" -eq 0 ]; then RET="[]"; return 0; fi
    push_sp
    _pd1=$(($2 + 1))
    json_indent_str "$_pd1"; _pin1=$RET
    json_indent_str "$2"; _pin0=$RET
    eval "F${SP}_id=\$1; F${SP}_n=\$_pn; F${SP}_d=\$_pd1; F${SP}_in1=\$_pin1; F${SP}_in0=\$_pin0; F${SP}_out='['; F${SP}_i=0"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_el=\$VL_${_cid}_${_ci}"
      val_to_json_pretty "$_el" "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _cin1=\$F${SP}_in1; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co},${NL}${_cin1}${RET}"
      else
        _co="${_co}${NL}${_cin1}${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_co=\$F${SP}_out; _cin0=\$F${SP}_in0"
    RET="${_co}${NL}${_cin0}]"
    pop_sp
    return 0
    ;;
  M)
    eval "_pn=\$VM_$1"
    if [ "$_pn" -eq 0 ]; then RET="{}"; return 0; fi
    push_sp
    _pd1=$(($2 + 1))
    json_indent_str "$_pd1"; _pin1=$RET
    json_indent_str "$2"; _pin0=$RET
    eval "F${SP}_id=\$1; F${SP}_n=\$_pn; F${SP}_d=\$_pd1; F${SP}_in1=\$_pin1; F${SP}_in0=\$_pin0; F${SP}_out='{'; F${SP}_i=0"
    while f_step; do
      eval "_cid=\$F${SP}_id; _cd=\$F${SP}_d"
      eval "_ck=\$VMK_${_cid}_${_ci}"
      eval "_cv=\$VMV_${_cid}_${_ci}"
      json_escape_str "$_ck"
      eval "F${SP}_ks=\$RET"
      val_to_json_pretty "$_cv" "$_cd" || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _cks=\$F${SP}_ks; _cin1=\$F${SP}_in1; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co},${NL}${_cin1}${_cks}: ${RET}"
      else
        _co="${_co}${NL}${_cin1}${_cks}: ${RET}"
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_co=\$F${SP}_out; _cin0=\$F${SP}_in0"
    RET="${_co}${NL}${_cin0}}"
    pop_sp
    return 0
    ;;
  esac
  RET="null"
}

type_name_of_tag() {
  case $1 in
  N) RET="nil" ;;
  B) RET="bool" ;;
  I) RET="int" ;;
  S) RET="str" ;;
  Y) RET="sym" ;;
  L) RET="list" ;;
  M) RET="map" ;;
  F|P) RET="fn" ;;
  X) RET="macro" ;;
  *) RET="unknown" ;;
  esac
}

str_cmp() {
  # Pure POSIX sh lexicographical byte comparison: RET = -1, 0, or 1
  if [ "$1" = "$2" ]; then RET=0; return 0; fi
  _sc_a=$1
  _sc_b=$2
  while [ -n "$_sc_a" ] && [ -n "$_sc_b" ]; do
    _sc_ra=${_sc_a#?}
    _sc_ca=${_sc_a%"$_sc_ra"}
    _sc_rb=${_sc_b#?}
    _sc_cb=${_sc_b%"$_sc_rb"}
    if [ "$_sc_ca" != "$_sc_cb" ]; then
      _sc_oa=$(printf '%d' "'$_sc_ca")
      _sc_ob=$(printf '%d' "'$_sc_cb")
      if [ "$_sc_oa" -lt "$_sc_ob" ]; then RET=-1; else RET=1; fi
      return 0
    fi
    _sc_a=$_sc_ra
    _sc_b=$_sc_rb
  done
  if [ -z "$_sc_a" ]; then RET=-1; else RET=1; fi
}

str_to_lower() {
  _sl_in=$1
  _sl_out=""
  while [ -n "$_sl_in" ]; do
    _sl_ch=${_sl_in%%[ABCDEFGHIJKLMNOPQRSTUVWXYZ]*}
    if [ -n "$_sl_ch" ]; then
      _sl_out="${_sl_out}${_sl_ch}"
      _sl_in=${_sl_in#"$_sl_ch"}
    fi
    [ -z "$_sl_in" ] && break
    _sl_r=${_sl_in#?}
    _sl_c=${_sl_in%"$_sl_r"}
    _sl_in=$_sl_r
    case $_sl_c in
    A) _sl_c=a ;; B) _sl_c=b ;; C) _sl_c=c ;; D) _sl_c=d ;; E) _sl_c=e ;;
    F) _sl_c=f ;; G) _sl_c=g ;; H) _sl_c=h ;; I) _sl_c=i ;; J) _sl_c=j ;;
    K) _sl_c=k ;; L) _sl_c=l ;; M) _sl_c=m ;; N) _sl_c=n ;; O) _sl_c=o ;;
    P) _sl_c=p ;; Q) _sl_c=q ;; R) _sl_c=r ;; S) _sl_c=s ;; T) _sl_c=t ;;
    U) _sl_c=u ;; V) _sl_c=v ;; W) _sl_c=w ;; X) _sl_c=x ;; Y) _sl_c=y ;;
    Z) _sl_c=z ;;
    esac
    _sl_out="${_sl_out}${_sl_c}"
  done
  RET=$_sl_out
}

str_to_upper() {
  _su_in=$1
  _su_out=""
  while [ -n "$_su_in" ]; do
    _su_ch=${_su_in%%[abcdefghijklmnopqrstuvwxyz]*}
    if [ -n "$_su_ch" ]; then
      _su_out="${_su_out}${_su_ch}"
      _su_in=${_su_in#"$_su_ch"}
    fi
    [ -z "$_su_in" ] && break
    _su_r=${_su_in#?}
    _su_c=${_su_in%"$_su_r"}
    _su_in=$_su_r
    case $_su_c in
    a) _su_c=A ;; b) _su_c=B ;; c) _su_c=C ;; d) _su_c=D ;; e) _su_c=E ;;
    f) _su_c=F ;; g) _su_c=G ;; h) _su_c=H ;; i) _su_c=I ;; j) _su_c=J ;;
    k) _su_c=K ;; l) _su_c=L ;; m) _su_c=M ;; n) _su_c=N ;; o) _su_c=O ;;
    p) _su_c=P ;; q) _su_c=Q ;; r) _su_c=R ;; s) _su_c=S ;; t) _su_c=T ;;
    u) _su_c=U ;; v) _su_c=V ;; w) _su_c=W ;; x) _su_c=X ;; y) _su_c=Y ;;
    z) _su_c=Z ;;
    esac
    _su_out="${_su_out}${_su_c}"
  done
  RET=$_su_out
}

md_extract_blocks() {
  # Extract fenced ```shimu ... ``` blocks from Markdown string -> RET = list_id
  mkl; _md_l=$RET
  _md_rem=$1
  _md_in=0
  _md_buf=""
  while [ -n "$_md_rem" ]; do
    case $_md_rem in
    *"$NL"*)
      _md_line=${_md_rem%%"$NL"*}
      _md_rem=${_md_rem#*"$NL"}
      ;;
    *)
      _md_line=$_md_rem
      _md_rem=""
      ;;
    esac
    _md_clean=${_md_line%"$CR"}
    if [ "$_md_in" -eq 0 ]; then
      case $_md_clean in
      '```shimu')
        _md_in=1; _md_buf=""
        ;;
      '```shimu '*)
        _md_tail=${_md_clean#'```shimu '}
        case $_md_tail in
        *'`'*) ;;
        *) _md_in=1; _md_buf="" ;;
        esac
        ;;
      esac
    else
      case $_md_clean in
      '```'*)
        _md_tail=${_md_clean#'```'}
        case $_md_tail in
        *[!" $TAB"]*) _md_buf="${_md_buf}${_md_clean}${NL}" ;;
        *)
          mks "$_md_buf"
          lpush "$_md_l" "$RET"
          _md_in=0; _md_buf=""
          ;;
        esac
        ;;
      *)
        _md_buf="${_md_buf}${_md_clean}${NL}"
        ;;
      esac
    fi
  done
  RET=$_md_l
}

veq() {
  # veq <v1> <v2> [depth] -> return 0 if equal else 1 (sets ERR on depth overflow)
  _ve_d=${3:-0}
  if [ "$_ve_d" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "=: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  eval "_t1=\$VT_$1; _t2=\$VT_$2"
  [ "$_t1" != "$_t2" ] && return 1
  case $_t1 in
  N) return 0 ;;
  B|I|S|Y|P)
    eval "_v1=\$VV_$1; _v2=\$VV_$2"
    [ "$_v1" = "$_v2" ] && return 0 || return 1
    ;;
  F|X)
    [ "$1" = "$2" ] && return 0 || return 1
    ;;
  L)
    eval "_n1=\$VL_$1; _n2=\$VL_$2"
    [ "$_n1" != "$_n2" ] && return 1
    push_sp
    eval "F${SP}_a=\$1; F${SP}_b=\$2; F${SP}_n=\$_n1; F${SP}_d=\$((_ve_d + 1)); F${SP}_i=0"
    while f_step; do
      eval "_ca=\$F${SP}_a; _cb=\$F${SP}_b; _cd=\$F${SP}_d"
      eval "_ea=\$VL_${_ca}_${_ci}; _eb=\$VL_${_cb}_${_ci}"
      if ! veq "$_ea" "$_eb" "$_cd"; then
        pop_sp
        return 1
      fi
      eval "F${SP}_i=\$((F${SP}_i + 1))"
    done
    pop_sp
    return 0
    ;;
  M)
    eval "_n1=\$VM_$1; _n2=\$VM_$2"
    [ "$_n1" != "$_n2" ] && return 1
    push_sp
    eval "F${SP}_a=\$1; F${SP}_b=\$2; F${SP}_n=\$_n1; F${SP}_d=\$((_ve_d + 1)); F${SP}_i=0"
    while f_step; do
      eval "_ca=\$F${SP}_a; _cb=\$F${SP}_b; _cd=\$F${SP}_d"
      eval "_ck=\$VMK_${_ca}_${_ci}; _ev1=\$VMV_${_ca}_${_ci}"
      if ! mget "$_cb" "$_ck"; then
        pop_sp
        return 1
      fi
      if ! veq "$_ev1" "$RET" "$_cd"; then
        pop_sp
        return 1
      fi
      eval "F${SP}_i=\$((F${SP}_i + 1))"
    done
    pop_sp
    return 0
    ;;
  esac
  return 1
}
