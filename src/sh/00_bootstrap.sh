#!/bin/sh
# ============================================================================
# shimu - Portable AI-Native Scripting Language Interpreter
#
# Runs anywhere POSIX sh exists (Linux, macOS, BSD, BusyBox, Windows Git Bash /
# MSYS2 / Cygwin) with zero required dependencies.
#
# At startup, shimu scans the host environment and progressively unlocks
# richer APIs as tools become available (awk, jq, curl, openssl, python3, git,
# C compilers, ...). When a C compiler is present, programs can call
# (self/compile) or (self/install) to emit, compile, verify, and install a
# native C99 runtime of the exact same language.
# ============================================================================

# @doc-module Bootstrap & Native Auto-Delegation
# @doc-desc Entrypoint preamble: detects and delegates to a matching compiled native C99 binary unless --pure-sh, sanitizes colliding environment variables, and initializes POSIX sh portability state.
# @doc-c-peer src/c/00_core.c

# ---- Auto-delegation to installed native C runtime (unless --pure-sh) ------
_shimu_f=0
if [ "${SHIMU_RUNTIME:-}" = "sh" ] || [ "${SHIMU_BUNDLED_SH:-0}" = "1" ]; then
  _shimu_f=1
fi
_shimu_sk=0
for _shimu_a in "$@"; do
  if [ "$_shimu_sk" -gt 0 ]; then
    _shimu_sk=$((_shimu_sk - 1))
    continue
  fi
  case $_shimu_a in
  --pure-sh|--install|--verify) _shimu_f=1 ;;
  --allow|--deny|--fs-root|--trace-effects|--ipc-fds|--mcp|--search|-e|-p) _shimu_sk=1 ;;
  --bundle) _shimu_sk=2 ;;
  -|--|--cc|-x|--json|--md|--update|--check|--repl|--caps|--spec|--brief|--bootstrap|--version|--build-id|-h|--help)
    case $_shimu_a in -|--|--cc|-x) break ;; esac
    ;;
  -*) ;;
  *) break ;;
  esac
done

if [ "$_shimu_f" -eq 0 ]; then
  _shimu_nb=""
  if [ -n "${SHIMU_NATIVE_BIN:-}" ] && [ -x "$SHIMU_NATIVE_BIN" ]; then
    _shimu_nb=$SHIMU_NATIVE_BIN
  else
    case $0 in
    */*) _shimu_d=${0%/*}; [ -z "$_shimu_d" ] && _shimu_d="/" ;;
    *)
      if [ -r "./$0" ]; then
        _shimu_d=.
      else
        _shimu_w=$(command -v -- "$0" 2>/dev/null || true)
        case $_shimu_w in
        */*) _shimu_d=${_shimu_w%/*}; [ -z "$_shimu_d" ] && _shimu_d="/" ;;
        *) _shimu_d=. ;;
        esac
      fi
      ;;
    esac
    if [ -x "$_shimu_d/shimu-native" ]; then
      _shimu_nb="$_shimu_d/shimu-native"
    elif [ -x "$_shimu_d/shimu-native.exe" ]; then
      _shimu_nb="$_shimu_d/shimu-native.exe"
    elif [ -n "${HOME:-}" ] && [ -x "$HOME/.local/bin/shimu-native" ]; then
      _shimu_nb="$HOME/.local/bin/shimu-native"
    elif [ -n "${HOME:-}" ] && [ -x "$HOME/.local/bin/shimu-native.exe" ]; then
      _shimu_nb="$HOME/.local/bin/shimu-native.exe"
    fi
  fi
  if [ -n "$_shimu_nb" ]; then
    _shimu_ok=1
    if [ -r "${_shimu_nb}.id" ]; then
      IFS= read -r _shimu_id < "${_shimu_nb}.id" || _shimu_id=""
      if [ "$_shimu_id" != "@@SHIMU_BUILD_ID@@" ]; then
        _shimu_ok=0
      fi
    else
      _shimu_id=$("$_shimu_nb" --build-id 2>/dev/null || true)
      if [ "$_shimu_id" != "@@SHIMU_BUILD_ID@@" ]; then
        _shimu_ok=0
      fi
    fi
    if [ "$_shimu_ok" -eq 1 ]; then
      case $0 in
      */*) _shimu_cd0=${0%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
      *)
        if [ -r "./$0" ]; then
          _shimu_cd0=.
        else
          _shimu_cw=$(command -v -- "$0" 2>/dev/null || true)
          case $_shimu_cw in
          */*) _shimu_cd0=${_shimu_cw%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
          *) _shimu_cd0=. ;;
          esac
        fi
        ;;
      esac
      _shimu_cdir=$(unset CDPATH; cd -P -- "$_shimu_cd0" 2>/dev/null && pwd || printf '%s' "$_shimu_cd0")
      _SHIMU_CARRIER_DIR="$_shimu_cdir" exec "$_shimu_nb" "$@"
    else
      if [ -t 0 ] && [ -t 2 ]; then
        printf 'shimu: stale native binary (build-id mismatch)\n' >&2
        printf '  binary: %s (id: %s)\n' "$_shimu_nb" "${_shimu_id:-<empty>}" >&2
        printf '  script: %s (id: %s)\n\n' "$0" "@@SHIMU_BUILD_ID@@" >&2
        printf '  [1] Recompile native binary now (recommended)\n' >&2
        printf '  [2] Remove stale binary & run POSIX sh\n' >&2
        printf '  [3] Run POSIX sh once (keep stale binary)\n' >&2
        printf '  [?] Explain more\n' >&2
        printf '  [q] Abort\n' >&2
        while :; do
          printf '\nChoice [1/2/3/?/q]: ' >&2
          if ! IFS= read -r _shimu_ans; then
            printf '\nshimu: aborted.\n' >&2
            exit 1
          fi
          case $_shimu_ans in
          ""|1)
            printf 'shimu: recompiling %s ...\n' "$_shimu_nb" >&2
            _shimu_self=$0
            [ -r "$_shimu_self" ] || _shimu_self=$(command -v -- "$0" 2>/dev/null || printf '%s' "$0")
            if /bin/sh "$_shimu_self" --pure-sh -e '(let ((r (self/install (nth (sys/args) 0)))) (if (and (get r "ok") (get r "verified")) (sys/exit 0) (sys/exit 1)))' -- "$_shimu_nb" >/dev/null; then
              printf 'shimu: recompiled %s (id: %s). Please run your command again.\n' "$_shimu_nb" "@@SHIMU_BUILD_ID@@" >&2
              exit 0
            else
              printf 'shimu: recompile failed. Check C compiler/permissions, or re-run with --pure-sh.\n' >&2
              exit 1
            fi
            ;;
          2)
            rm -f -- "$_shimu_nb" "${_shimu_nb}.id"
            printf 'shimu: removed stale %s; continuing in POSIX sh.\n' "$_shimu_nb" >&2
            break
            ;;
          3)
            break
            ;;
          "?"|help|explain)
            printf '\nWhy this happened:\n' >&2
            printf '  shimu.cmd delegates to the compiled C99 binary (shimu-native) only when\n' >&2
            printf '  both share the same build-id. After ./build.sh or upgrading shimu.cmd,\n' >&2
            printf '  the old binary no longer matches -- running it would execute stale code,\n' >&2
            printf '  while silently falling back to POSIX sh is ~100x slower.\n' >&2
            printf '  Choose [1] to rebuild shimu-native to match this shimu.cmd.\n' >&2
            ;;
          q|Q)
            printf 'shimu: aborted.\n' >&2
            exit 1
            ;;
          *)
            printf 'Invalid choice. Enter 1, 2, 3, ?, or q.\n' >&2
            ;;
          esac
        done
      else
        printf 'shimu: stale native binary: %s (id: %s != %s)\n' "$_shimu_nb" "${_shimu_id:-<empty>}" "@@SHIMU_BUILD_ID@@" >&2
        printf 'shimu: refusing silent POSIX sh fallback. Recompile with: shimu --install --yes (or pass --pure-sh / remove stale binary).\n' >&2
        exit 2
      fi
    fi
  fi
fi

# ---- Single-quote shell escaper (result in _shimu_q) -----------------------
sh_sq_esc() {
  case $1 in
  *"'"*)
    _shimu_q=""; _shimu_r=$1
    while :; do
      case $_shimu_r in
      *"'"*) _shimu_q="${_shimu_q}${_shimu_r%%"'"*}'\\''"; _shimu_r=${_shimu_r#*"'"} ;;
      *) _shimu_q="${_shimu_q}${_shimu_r}"; return 0 ;;
      esac
    done
    ;;
  *) _shimu_q=$1 ;;
  esac
}

# ---- Snapshot exported env, sanitize colliding VM vars, force C locale -----
_shimu_exp=$(export -p 2>/dev/null || true)
_shimu_m=0
_shimu_names=" "
_shimu_snap=""
_shimu_unsets=""
_shimu_rest=""
_shimu_nl='
'
while [ -n "$_shimu_exp" ]; do
  case $_shimu_exp in
  *"$_shimu_nl"*)
    _shimu_el=${_shimu_exp%%"$_shimu_nl"*}
    _shimu_exp=${_shimu_exp#*"$_shimu_nl"}
    ;;
  *)
    _shimu_el=$_shimu_exp
    _shimu_exp=""
    ;;
  esac
  _shimu_en=""
  case $_shimu_el in
  'export '[a-zA-Z_]*=*)
    _shimu_en=${_shimu_el#'export '}
    _shimu_en=${_shimu_en%%=*}
    ;;
  'declare -x '[a-zA-Z_]*=*)
    _shimu_en=${_shimu_el#'declare -x '}
    _shimu_en=${_shimu_en%%=*}
    ;;
  esac
  if [ -n "$_shimu_en" ]; then
    case $_shimu_en in
    *[!a-zA-Z0-9_]*) ;;
    *)
      case $_shimu_en in
      _shimu_f|_shimu_sk|_shimu_a|_shimu_nb|_shimu_d|_shimu_w|_shimu_ok|_shimu_id|\
      _shimu_exp|_shimu_m|_shimu_names|_shimu_snap|_shimu_unsets|_shimu_rest|\
      _shimu_nl|_shimu_el|_shimu_en|_shimu_ev|_shimu_set|_shimu_rhs|_shimu_q|_shimu_r)
        # Never eval our own live bootstrap temporaries (e.g., _shimu_exp holds export -p!)
        _shimu_rhs=${_shimu_el#*=}
        case $_shimu_rhs in
        "'"*"'") _shimu_ev=${_shimu_rhs#"'"}; _shimu_ev=${_shimu_ev%"'"} ;;
        '"'*'"') _shimu_ev=${_shimu_rhs#'"'}; _shimu_ev=${_shimu_ev%'"'} ;;
        *) _shimu_ev=$_shimu_rhs ;;
        esac
        _shimu_set=1
        ;;
      *)
        eval "if [ \"\${${_shimu_en}+set}\" = set ]; then _shimu_ev=\$${_shimu_en}; _shimu_set=1; else _shimu_ev=''; _shimu_set=0; fi"
        ;;
      esac
      if [ "$_shimu_set" -eq 1 ]; then
        case $_shimu_names in
        *" $_shimu_en "*) ;;
        *)
          _shimu_names="${_shimu_names}${_shimu_en} "
          sh_sq_esc "$_shimu_ev"
          _shimu_snap="${_shimu_snap}_DENV_K_${_shimu_m}='${_shimu_en}'; _DENV_S_${_shimu_en}=1; _DENV_V_${_shimu_en}='${_shimu_q}'; "
          _shimu_m=$((_shimu_m + 1))
          case $_shimu_en in
          _[a-zA-Z0-9_]*|SB_*|SYM_*|VT_*|VV_*|VL_*|VM_*|VMK_*|VMV_*|VMI_*|VMX_*|VF_*|VF[A-Z]_*|VS_*|EP_*|EB_*|F[0-9]*|\
          CALL_*|EVAL_DEPTH|SH_EX|SH_READ_N1|RL_EOF|ERR|ERR_*|CTRL|CTRL_*|CUR_LINE|RET|SP|HEAP_N|ENV_N|ROOT_ENV|ALL_CAPS|CAP_*|SANDBOX_*|\
          SHIMU_ARGS_LID|SHIMU_ASSET_*|SHIMU_BUILD_ID|SHIMU_CARRIER_DIR|SHIMU_CKSUM|SHIMU_JSON_OUT|SHIMU_RE_*|SHIMU_SCRIPT_PATH|SHIMU_SHA256|SHIMU_STDOUT_BUF|SHIMU_STDOUT_CAP|SHIMU_TRACE_PATH|SHIMU_VERSION|\
          PROC_SEQ|PROC_SUP_*|IPC_*|GENSYM_SEQ|FS_ATOMIC_SEQ|FS_ROOT_LAST_RESOLVED|RAND_*|JSON_*|LEX_*|TOK_*|PARSE_*|\
          SIG_*|HTTP_SERVE_*|UI_READY|UI_*|UISP_*|ANSB_*|ANSO_*|SGA_*|PEGB_*|DL_*|GZ_*|TAR_*|SBA_*|\
          SHAB_*|SHAD_*|SHAK_*|SHAW_*|SHA256_K_INIT|SHA512_*|S5K_*|ED_*|ED[A-Z0-9]*_*|HMB_*|HMK_*|B64B_*|B64D_*|S1W_*|\
          CRND_*|CC20[A-Z0-9]*_*|PL[A-Z0-9]*_*|HK[A-Z0-9]*_*|AEAD[A-Z0-9]*_*|EFI_*|EGP_*|\
          TTY_*|TTYQ_*|TTYH_*|AUDIO_*|ZIPB_*|ZPNB_*|ZCD_*|UTFB_*|UTFC_*|TML_*|TMLC_*|TMLM_*|XML_*|XMLC_*|\
          INF_*|ZDF_*|ZDFH_*|\
          CCG|CC_*|CCX_MOD_ENV|CCTX_*|CCRO_*|CCDA_*|A64_*|MOHD_*|CMACS_*|CMACV_*|CTDM_*|CSNM_*|CSS_*|CSA_*|CSF_*|CSD_*|CSFN_*|CSFT_*|CSFO_*|CSFA_*|\
          CENM_*|CFNM_*|CFNN_*|CFNR_*|CFND_*|CFNO_*|CGLM_*|CGLT_*|CGLA_*|CGLD_*|CGLO_*|\
          CLCN_*|CLCT_*|CLCA_*|CLCO_*|CFXK_*|CFXO_*|CFXT_*|CTK_*|CTS_*|CTSL_*|CTV_*|CTNT_*|CTL_*|\
          DFA_*|DFB_*|DFDP_*|GT[DIN]_*|MSV_*|LD[BCP]_*|TB[CHW]_*|QE[KV]_*|PNS_*|UUB_*|SV_*|\
          V_NIL|V_TRUE|V_FALSE|NL|TAB|CR|CH_VT|CH_FF|BKT|WS|CTRL_CHARS|IFS|LC_ALL|CDPATH)
            _shimu_unsets="${_shimu_unsets}${_shimu_en} "
            _shimu_rest="${_shimu_rest}export ${_shimu_en}='${_shimu_q}'; "
            ;;
          esac
          ;;
        esac
      fi
      _shimu_rhs=${_shimu_el#*=}
      case $_shimu_rhs in
      "\$'"*) ;;
      *)
        while :; do
          case $_shimu_ev in
          *"$_shimu_nl"*)
            _shimu_ev=${_shimu_ev#*"$_shimu_nl"}
            case $_shimu_exp in
            *"$_shimu_nl"*) _shimu_exp=${_shimu_exp#*"$_shimu_nl"} ;;
            *) _shimu_exp="" ;;
            esac
            ;;
          *) break ;;
          esac
        done
        ;;
      esac
      ;;
    esac
  fi
done

while [ -n "$_shimu_unsets" ]; do
  _shimu_en=${_shimu_unsets%% *}
  _shimu_unsets=${_shimu_unsets#*" "}
  case $_shimu_en in
  _shimu_snap|_shimu_rest|_shimu_m|_shimu_unsets|_shimu_en) ;;
  *) unset "$_shimu_en" 2>/dev/null || true ;;
  esac
done

_DENV_KN=$_shimu_m
_DENV_RESTORE=$_shimu_rest
eval "$_shimu_snap"
unset _shimu_f _shimu_sk _shimu_a _shimu_nb _shimu_d _shimu_w _shimu_ok _shimu_id \
      _shimu_exp _shimu_m _shimu_names _shimu_snap _shimu_unsets _shimu_rest \
      _shimu_nl _shimu_el _shimu_en _shimu_ev _shimu_set _shimu_rhs _shimu_q _shimu_r

SHIMU_VERSION="0.2.1"
SHIMU_BUILD_ID="@@SHIMU_BUILD_ID@@"
SHIMU_SCRIPT_PATH=$0
case $0 in
*/*) _shimu_cd0=${0%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
*)
  if [ -r "./$0" ]; then
    _shimu_cd0=.
  else
    _shimu_cw=$(command -v -- "$0" 2>/dev/null || true)
    case $_shimu_cw in
    */*) SHIMU_SCRIPT_PATH=$_shimu_cw; _shimu_cd0=${_shimu_cw%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
    *) _shimu_cd0=. ;;
    esac
  fi
  ;;
esac
SHIMU_CARRIER_DIR=$(unset CDPATH; cd -P -- "$_shimu_cd0" 2>/dev/null && pwd || printf '%s' "$_shimu_cd0")
unset _shimu_cd0 _shimu_cw
LC_ALL=C
unset CDPATH

# ---- Character constants (pure builtins) -----------------------------------
NL='
'
TAB='	'
IFS=" ${TAB}${NL}"
CR=$(printf '\r')
CH_VT=$(printf '\013')
CH_FF=$(printf '\014')
BKT='`'
WS=" ${TAB}${NL}${CR}"
CTRL_CHARS=$(printf '\001\002\003\004\005\006\007\010\011\012\013\014\015\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037')
