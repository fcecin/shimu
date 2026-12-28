# @doc-module Capability Scanner, Sandbox & Self-Spec
# @doc-desc Zero-fork host capability discovery, monotonic --allow/--deny/--fs-root sandbox enforcement, JSONL effect tracing, and canonical --spec / --caps / --api generation.
# @doc-c-peer src/c/10_caps.c
# ---- Startup Environment, Capability Scanner & Sandbox ---------------------
CAP_CORE="builtin-sh"
CAP_ENV="builtin-sh"
CAP_FS_READ="builtin-sh"
CAP_FS_WRITE="builtin-sh"
CAP_EXEC=""
CAP_CC=""
CAP_CC_IS_ZIG=0
CAP_MATH=""
CAP_JSON_Q=""
CAP_REGEX=""
CAP_HASH=""
CAP_HTTP=""
CAP_HTTP_BIN=""
CAP_B64=""
CAP_GIT=""
CAP_FS_RICH=""
CAP_SYS_INFO="builtin-sh"
CAP_DESKTOP=""
CAP_NET=""
CAP_NET_LISTEN=""
CAP_AUDIO=""
CAP_AUDIO_BIN=""
CAP_GUI="headless"
CAP_SHELL=""
CAP_OS="unknown"
CAP_ARCH="unknown"

SANDBOX_HAS_ALLOW=0
SANDBOX_ALLOW=""
SANDBOX_DENY=""
SANDBOX_FS_ROOT=""
FS_ROOT_LAST_RESOLVED=""
SHIMU_TRACE_PATH=""

emit_trace_line_sh() {
  # emit_trace_line_sh <fn> <cap> <target>
  json_escape_str "$1"; _te_jfn=$RET
  json_escape_str "$2"; _te_jcap=$RET
  json_escape_str "$3"; _te_jtgt=$RET
  _te_line="{\"fn\":${_te_jfn},\"cap\":${_te_jcap},\"target\":${_te_jtgt}}"
  if [ "$SHIMU_TRACE_PATH" = "-" ]; then
    printf '%s\n' "$_te_line" >&2
  else
    { printf '%s\n' "$_te_line" >> "$SHIMU_TRACE_PATH"; } 2>/dev/null || true
  fi
}

maybe_trace_effect() {
  # maybe_trace_effect <fn_name> <args_lid> <ret_vid>
  _te_fn=$1; _te_al=$2; _te_rv=$3
  _te_cap=""
  _te_tgt=""
  llen _te_ac "$_te_al"
  case $_te_fn in
  env/get) _te_cap="env"; [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; } ;;
  env/all) _te_cap="env"; _te_tgt="*" ;;
  gfx/blit-rgb)
    if [ "$_te_ac" -ge 2 ]; then
      eval "_te_v=\$VL_${_te_al}_1"
      case $_te_v in S*) _te_cap="fs-read"; v2s "$_te_v" 0; _te_tgt=$RET ;; esac
    fi ;;
  fs/exists?|fs/dir?|fs/file?|fs/symlink?|fs/realpath|fs/readlink|fs/stat|fs/read|fs/read-bytes|fs/list|fs/walk|fs/watch|load|import|sys/which|cmd/resolve|cmd/list)
    _te_cap="fs-read"; [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; } ;;
  fs/glob)
    _te_cap="fs-read"
    if [ "$_te_ac" -ge 2 ]; then eval "_te_v=\$VL_${_te_al}_1"; v2s "$_te_v" 0; _te_tgt=$RET; else _te_tgt="."; fi ;;
  fs/write|fs/write-bytes|fs/write-atomic|fs/write-bytes-atomic|fs/append|fs/mkdir|fs/rm|fs/chmod|fs/touch|fs/with-lock)
    _te_cap="fs-write"; [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; } ;;
  fs/mktemp)
    _te_cap="fs-write"; v2s "$_te_rv" 0; _te_tgt=$RET ;;
  fs/mv|fs/copy|fs/symlink|self/bundle)
    _te_cap="fs-write"
    if [ "$_te_ac" -ge 2 ]; then
      eval "_te_v1=\$VL_${_te_al}_0; _te_v2=\$VL_${_te_al}_1"
      v2s "$_te_v1" 0; _te_t1=$RET
      v2s "$_te_v2" 0; _te_tgt="${_te_t1} -> ${RET}"
    fi ;;
  sh/exec) _te_cap="exec"; [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; } ;;
  proc/run|proc/spawn)
    _te_cap="exec"
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_av=\$VL_${_te_al}_0"
      llen _te_an "$_te_av"
      if [ "$_te_an" -ge 1 ]; then eval "_te_a0=\$VL_${_te_av}_0"; v2s "$_te_a0" 0; _te_tgt=$RET; fi
    fi ;;
  proc/parallel)
    _te_cap="exec"
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_av=\$VL_${_te_al}_0"
      llen _te_an "$_te_av"
      _te_tgt="${_te_an} jobs"
    fi ;;
  proc/write|proc/close-stdin|proc/read-line|proc/ipc-write|proc/ipc-read-line|proc/ipc-close|proc/wait|proc/kill)
    _te_cap="exec"
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_hm=\$VL_${_te_al}_0"
      if mget "$_te_hm" "id"; then v2s "$RET" 0; _te_tgt="#${RET}"; fi
    fi ;;
  http/get|http/post) _te_cap="http"; [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; } ;;
  http/download)
    _te_u=""; _te_d=""
    [ "$_te_ac" -ge 1 ] && { eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_u=$RET; }
    [ "$_te_ac" -ge 2 ] && { eval "_te_v=\$VL_${_te_al}_1"; v2s "$_te_v" 0; _te_d=$RET; }
    emit_trace_line_sh "$_te_fn" "http" "$_te_u"
    emit_trace_line_sh "$_te_fn" "fs-write" "$_te_d"
    return 0 ;;
  http/parallel)
    _te_tgt=""
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_av=\$VL_${_te_al}_0"
      llen _te_an "$_te_av"
      _te_tgt="${_te_an} reqs"
    fi
    emit_trace_line_sh "$_te_fn" "http" "$_te_tgt"
    if [ "$_te_ac" -ge 1 ]; then
      _te_pi=0
      while [ "$_te_pi" -lt "$_te_an" ]; do
        lget _te_pit "$_te_av" "$_te_pi"
        vtype _te_pt "$_te_pit"
        if [ "$_te_pt" = "M" ] && mget "$_te_pit" "out_file"; then
          vtype _te_ot "$RET"
          if [ "$_te_ot" = "S" ]; then
            vget _te_of "$RET"
            emit_trace_line_sh "$_te_fn" "fs-write" "$_te_of"
          fi
        fi
        _te_pi=$((_te_pi + 1))
      done
    fi
    return 0 ;;
  http/req)
    _te_u=""; _te_of=""; _te_hof=0
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_m=\$VL_${_te_al}_0"
      if mget "$_te_m" "url"; then v2s "$RET" 0; _te_u=$RET; fi
      if mget "$_te_m" "out_file"; then
        vtype _te_ot "$RET"
        if [ "$_te_ot" = "S" ]; then vget _te_of "$RET"; _te_hof=1; fi
      fi
    fi
    emit_trace_line_sh "$_te_fn" "http" "$_te_u"
    [ "$_te_hof" -eq 1 ] && emit_trace_line_sh "$_te_fn" "fs-write" "$_te_of"
    return 0 ;;
  git/status|git/rev)
    _te_cap="git"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; else _te_tgt="."; fi ;;
  self/bootstrap)
    _te_cap="fs-write"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; fi ;;
  self/compile|self/install)
    _te_cap="c-compiler"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; fi ;;
  c/run)
    _te_cap="c-compiler"; _te_tgt="" ;;
  cc/build)
    _te_cap="c-compiler"; _te_tgt=""
    if [ "$_te_ac" -ge 1 ]; then
      eval "_te_m=\$VL_${_te_al}_0"
      vtype _te_mt "$_te_m"
      if [ "$_te_mt" = "M" ]; then
        if mget "$_te_m" "stage0" && is_truthy "$RET"; then _te_cap="fs-write"; fi
        if mget "$_te_m" "cache"; then vtype _te_vt "$RET"; [ "$_te_vt" = "S" ] && vget _te_tgt "$RET"; fi
        if [ -z "$_te_tgt" ] && mget "$_te_m" "out"; then vtype _te_vt "$RET"; [ "$_te_vt" = "S" ] && vget _te_tgt "$RET"; fi
        if [ -z "$_te_tgt" ] && mget "$_te_m" "src"; then vtype _te_vt "$RET"; [ "$_te_vt" = "S" ] && vget _te_tgt "$RET"; fi
        if [ -z "$_te_tgt" ] && mget "$_te_m" "srcs"; then
          _te_sv=$RET; vtype _te_vt "$_te_sv"
          if [ "$_te_vt" = "L" ]; then
            llen _te_sn "$_te_sv"
            [ "$_te_sn" -ge 1 ] && { lget _te_s0 "$_te_sv" 0; v2s "$_te_s0" 0; _te_tgt=$RET; }
          fi
        fi
      fi
    fi ;;
  cc/exec)
    emit_trace_line_sh "$_te_fn" "exec" ""
    emit_trace_line_sh "$_te_fn" "fs-write" ""
    return 0 ;;
  sys/hostname|sys/user|sys/uid|sys/cpu-count|sys/mem)
    _te_cap="sys-info"; _te_tgt="" ;;
  sys/disk)
    _te_cap="sys-info"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; else _te_tgt="."; fi ;;
  ui/clip-get|ui/clip-set)
    _te_cap="desktop"; _te_tgt="" ;;
  ui/notify|ui/open)
    _te_cap="desktop"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; fi ;;
  net/dns|net/unix-req)
    _te_cap="net"
    if [ "$_te_ac" -ge 1 ]; then eval "_te_v=\$VL_${_te_al}_0"; v2s "$_te_v" 0; _te_tgt=$RET; fi ;;
  net/port-open?|net/tcp-req)
    _te_cap="net"
    if [ "$_te_ac" -ge 2 ]; then
      eval "_te_v1=\$VL_${_te_al}_0; _te_v2=\$VL_${_te_al}_1"
      v2s "$_te_v1" 0; _te_t1=$RET
      v2s "$_te_v2" 0; _te_tgt="${_te_t1}:${RET}"
    fi ;;
  http/serve)
    _te_cap="net-listen"
    if [ "$_te_ac" -ge 1 ]; then
      _te_h="127.0.0.1"; _te_p="0"
      eval "_te_m=\$VL_${_te_al}_0"
      if mget "$_te_m" "host"; then v2s "$RET" 0; _te_h=$RET; fi
      if mget "$_te_m" "port"; then v2s "$RET" 0; _te_p=$RET; fi
      _te_tgt="${_te_h}:${_te_p}"
    fi ;;
  audio/play|audio/open|audio/write|audio/write-pcm|audio/close)
    _te_cap="audio"
    if [ "$_te_fn" = "audio/play" ] && [ "$_te_ac" -ge 1 ]; then
      eval "_te_av=\$VL_${_te_al}_0"
      llen _te_an "$_te_av"
      _te_tgt="${_te_an} bytes"
    fi ;;
  gfx/open|gfx/present|gfx/poll-event|gfx/push-event|gfx/set-title|gfx/close|gfx/loop)
    _te_cap="gui"
    if [ "$_te_fn" = "gfx/open" ] && [ "$_te_ac" -ge 2 ]; then
      eval "_te_v1=\$VL_${_te_al}_0; _te_v2=\$VL_${_te_al}_1"
      v2s "$_te_v1" 0; _te_s1=$RET; v2s "$_te_v2" 0; _te_s2=$RET
      _te_tgt="${_te_s1}x${_te_s2}"
    fi ;;
  *) return 0 ;;
  esac
  emit_trace_line_sh "$_te_fn" "$_te_cap" "$_te_tgt"
}
SANDBOX_ALLOW_RAW=""
SANDBOX_DENY_RAW=""

# @doc-cap core | always-on | Pure computation, data structures, codecs, PEG, Datalog, tar/gzip, Ed25519, ANSI/SVG/TTY, sys/trap, and MCP stdio server; cannot be denied.
# @doc-cap env | builtin | Read inherited host environment variables via env/get and env/all.
# @doc-cap fs-read | builtin | Read files, binary bytes, metadata, symlinks, watch paths, load scripts, and look up executables (jailed under --fs-root).
# @doc-cap fs-write | builtin | Create, write, append, chmod, symlink, touch, lock, copy files, and build standalone bundles (jailed under --fs-root).
# @doc-cap exec | host-discovered | Spawn host commands and interactive/parallel child processes via sh/exec, proc/run, proc/parallel, and proc/spawn*.
# @doc-cap c-compiler | host-discovered | Host C99 compiler (cc, gcc, clang, tcc); unlocks self/compile, self/install, native C self/bundle, and cached c/run.
# @doc-cap math-float | host-discovered | Host floating-point expression evaluator (gawk, mawk, python3, awk, bc) for math/eval.
# @doc-cap json-query | host-discovered | Host JSON query engine (jq or python3) for json/query.
# @doc-cap regex | host-discovered | POSIX Extended Regular Expressions (native zero-fork libc regex.h in C; gawk/python3/awk/grep in sh) for re/match?, re/replace, re/find-all.
# @doc-cap crypto-hash | builtin-pure | Built-in FIPS 180-4 SHA-1/SHA-256/SHA-512 and HMAC-SHA1/SHA256 (stays enabled under --allow unless explicitly listed in --deny).
# @doc-cap http | host-discovered | Outbound HTTP/HTTPS client (curl, wget, or python3) for http/get, http/post, http/req, and http/parallel.
# @doc-cap base64 | builtin-pure | Built-in RFC 4648 Base64 and Base64URL string/byte codecs (stays enabled under --allow unless explicitly listed in --deny).
# @doc-cap git | host-discovered | Read-only Git repository inspection (git/status, git/rev) when git is on PATH (jailed under --fs-root).
# @doc-cap fs-rich | host-discovered | POSIX directory/file utilities (mkdir, rm, ls; native syscalls in C); unlocks fs/list, fs/walk, fs/glob, fs/write-atomic, fs/mkdir, fs/mv, fs/rm.
# @doc-cap sys-info | builtin | Read-only host machine telemetry: sys/hostname, sys/user, sys/uid, sys/cpu-count, sys/mem, and sys/disk.
# @doc-cap desktop | host-discovered | Desktop clipboard, notification, and URI/file opener (macOS, Windows, Wayland, X11); honestly unavailable in headless environments.
# @doc-cap net | host-discovered | Outbound DNS, TCP port probing, raw TCP, and --fs-root-jailed AF_UNIX client requests (native POSIX sockets in C; python3 in sh).
# @doc-cap net-listen | host-discovered | Inbound single-threaded HTTP/1.x server (http/serve) with closure handlers (native POSIX sockets in C; python3 in sh).
# @doc-cap audio | host-discovered | Host WAV speaker playback (audio/play) and zero-library real-time 16-bit PCM streaming (audio/open, audio/write, audio/write-pcm, audio/close across Linux pipe, macOS CoreAudio dlopen, Windows winmm.dll, Browser WebAudio, and headless).
# @doc-cap gui | host-discovered | Cross-platform live graphics windowing and mouse/keyboard input (Wayland, X11, macOS Cocoa, Windows Win32/.NET, localhost Web canvas, 24-bit ANSI TTY + SGR mouse, Browser Studio canvas, and headless virtual window).
ALL_CAPS="core env fs-read fs-write exec c-compiler math-float json-query regex crypto-hash http base64 git fs-rich sys-info desktop net net-listen audio gui"

is_known_cap() {
  case " $ALL_CAPS " in
  *" $1 "*) return 0 ;;
  *) return 1 ;;
  esac
}

validate_cap_csv() {
  # validate_cap_csv <csv> <flag_name>
  _vc_rem=$1
  _vc_flag=$2
  [ -z "$_vc_rem" ] && return 0
  while :; do
    case $_vc_rem in
    *,*)
      _vc_tok=${_vc_rem%%,*}
      _vc_rem=${_vc_rem#*,}
      ;;
    *)
      _vc_tok=$_vc_rem
      _vc_rem=""
      ;;
    esac
    if [ -n "$_vc_tok" ] && ! is_known_cap "$_vc_tok"; then
      printf 'shimu: unknown capability in %s: %s (valid: %s)\n' "$_vc_flag" "$_vc_tok" "$ALL_CAPS" >&2
      return 1
    fi
    [ -z "$_vc_rem" ] && break
  done
  return 0
}

norm_cap_csv() {
  # norm_cap_csv <csv> <base_raw> -> RET = deduplicated non-empty CSV
  _nc_rem=$1; _nc_raw=$2
  if [ -n "$_nc_raw" ]; then _nc_set=",${_nc_raw},"; else _nc_set=","; fi
  while [ -n "$_nc_rem" ]; do
    case $_nc_rem in
    *,*) _nc_tok=${_nc_rem%%,*}; _nc_rem=${_nc_rem#*,} ;;
    *)   _nc_tok=$_nc_rem; _nc_rem="" ;;
    esac
    if [ -n "$_nc_tok" ]; then
      case $_nc_set in
      *,"$_nc_tok",*) ;;
      *)
        if [ -n "$_nc_raw" ]; then _nc_raw="${_nc_raw},${_nc_tok}"; else _nc_raw=$_nc_tok; fi
        _nc_set="${_nc_set}${_nc_tok},"
        ;;
      esac
    fi
  done
  RET=$_nc_raw
}

set_sandbox_allow() {
  validate_cap_csv "$1" "--allow" || exit 2
  if [ "$SANDBOX_HAS_ALLOW" -eq 0 ]; then
    SANDBOX_HAS_ALLOW=1
    norm_cap_csv "$1" ""
    SANDBOX_ALLOW_RAW=$RET
    if [ -n "$RET" ]; then SANDBOX_ALLOW=",${RET},"; else SANDBOX_ALLOW=","; fi
    return 0
  fi
  _sa_new=",${1},"
  _sa_raw=""
  for _sa_c in $ALL_CAPS; do
    case $SANDBOX_ALLOW in *,"$_sa_c",*)
      case $_sa_new in *,"$_sa_c",*)
        if [ -n "$_sa_raw" ]; then _sa_raw="${_sa_raw},${_sa_c}"; else _sa_raw=$_sa_c; fi ;;
      esac ;;
    esac
  done
  SANDBOX_ALLOW_RAW=$_sa_raw
  if [ -n "$_sa_raw" ]; then SANDBOX_ALLOW=",${_sa_raw},"; else SANDBOX_ALLOW=","; fi
}

set_sandbox_deny() {
  validate_cap_csv "$1" "--deny" || exit 2
  [ -z "$1" ] && return 0
  case ",${1}," in
  *,core,*) printf 'shimu: --deny cannot disable required capability: core\n' >&2; exit 2 ;;
  esac
  norm_cap_csv "$1" "$SANDBOX_DENY_RAW"
  SANDBOX_DENY_RAW=$RET
  if [ -n "$RET" ]; then SANDBOX_DENY=",${RET},"; else SANDBOX_DENY=""; fi
}

set_fs_root() {
  if [ -z "$1" ] || [ ! -d "$1" ]; then
    printf 'shimu: --fs-root requires an existing directory: %s\n' "$1" >&2
    exit 2
  fi
  if ! _sfr=$(cd -P -- "$1" 2>/dev/null && pwd -P && printf x); then
    printf 'shimu: --fs-root cannot resolve directory: %s\n' "$1" >&2
    exit 2
  fi
  _sfr=${_sfr%x}; _sfr=${_sfr%"$NL"}
  while [ "${#_sfr}" -gt 1 ]; do
    case $_sfr in */) _sfr=${_sfr%/} ;; *) break ;; esac
  done
  if [ -n "$SANDBOX_FS_ROOT" ] && ! fs_root_contains "$_sfr"; then
    printf 'shimu: --fs-root cannot widen existing fs-root: %s\n' "$1" >&2
    exit 2
  fi
  SANDBOX_FS_ROOT=$_sfr
}

fs_root_contains() {
  # fs_root_contains <canonical_abs_path> -> return 0 if inside SANDBOX_FS_ROOT, else 1
  if [ "$SANDBOX_FS_ROOT" = "/" ]; then
    case $1 in /*) return 0 ;; *) return 1 ;; esac
  fi
  if [ "$1" = "$SANDBOX_FS_ROOT" ]; then return 0; fi
  case $1 in
  "${SANDBOX_FS_ROOT}/"*) return 0 ;;
  *) return 1 ;;
  esac
}

rfr_fail_sh() { rerr "path outside fs-root: $_rfr_orig"; return 1; }

req_fsr() {
  # req_fsr <path> [follow_final: 1|0] -> sets FS_ROOT_LAST_RESOLVED, returns 0 if allowed else rerr + 1
  FS_ROOT_LAST_RESOLVED=""
  [ -z "$SANDBOX_FS_ROOT" ] && return 0
  _rfr_orig=$1
  _rfr_follow=${2:-1}
  if [ -z "$_rfr_orig" ]; then rfr_fail_sh; return 1; fi
  case $_rfr_orig in
  /*) _rfr_cur=$_rfr_orig ;;
  *)
    _rfr_cwd=$(pwd -P 2>/dev/null && printf x || { pwd 2>/dev/null && printf x; } || printf '/\nx')
    _rfr_cwd=${_rfr_cwd%x}; _rfr_cwd=${_rfr_cwd%"$NL"}
    [ "$_rfr_cwd" = "/" ] && _rfr_cur="/$_rfr_orig" || _rfr_cur="${_rfr_cwd}/${_rfr_orig}"
    ;;
  esac
  while [ "${#_rfr_cur}" -gt 1 ]; do
    case $_rfr_cur in */) _rfr_cur=${_rfr_cur%/} ;; *) break ;; esac
  done
  _rfr_tail=""
  if [ "$_rfr_follow" -eq 0 ] && [ "$_rfr_cur" != "/" ]; then
    _rfr_d=${_rfr_cur%/*}; [ -z "$_rfr_d" ] && _rfr_d="/"
    _rfr_b=${_rfr_cur##*/}
    if [ "$_rfr_b" != "." ] && [ "$_rfr_b" != ".." ] && [ -n "$_rfr_b" ]; then
      _rfr_cur=$_rfr_d
      _rfr_tail=$_rfr_b
    fi
  fi
  _rfr_hops=0
  _rfr_res=""
  while :; do
    while [ "${#_rfr_cur}" -gt 1 ]; do
      case $_rfr_cur in */) _rfr_cur=${_rfr_cur%/} ;; *) break ;; esac
    done
    if [ -e "$_rfr_cur" ]; then
      _rfr_arg=$_rfr_cur
      case $_rfr_arg in -*) _rfr_arg="./$_rfr_arg" ;; esac
      if [ -d "$_rfr_cur" ]; then
        _rfr_res=$(cd -P -- "$_rfr_cur" 2>/dev/null && pwd -P && printf x) || { rfr_fail_sh; return 1; }
        _rfr_res=${_rfr_res%x}; _rfr_res=${_rfr_res%"$NL"}
      elif [ ! -L "$_rfr_cur" ]; then
        case $_rfr_cur in
        */*) _rfr_d=${_rfr_cur%/*}; [ -z "$_rfr_d" ] && _rfr_d="/"; _rfr_b=${_rfr_cur##*/} ;;
        *)   _rfr_d="."; _rfr_b=$_rfr_cur ;;
        esac
        if [ "$_rfr_b" = "." ] || [ "$_rfr_b" = ".." ]; then
          _rfr_res=$(cd -P -- "$_rfr_cur" 2>/dev/null && pwd -P && printf x) || { rfr_fail_sh; return 1; }
          _rfr_res=${_rfr_res%x}; _rfr_res=${_rfr_res%"$NL"}
        else
          _rfr_rd=$(cd -P -- "$_rfr_d" 2>/dev/null && pwd -P && printf x) || { rfr_fail_sh; return 1; }
          _rfr_rd=${_rfr_rd%x}; _rfr_rd=${_rfr_rd%"$NL"}
          [ "$_rfr_rd" = "/" ] && _rfr_res="/$_rfr_b" || _rfr_res="${_rfr_rd}/${_rfr_b}"
        fi
      elif command -v realpath >/dev/null 2>&1; then
        _rfr_res=$(realpath "$_rfr_arg" 2>/dev/null && printf x) || { rfr_fail_sh; return 1; }
        _rfr_res=${_rfr_res%x}; _rfr_res=${_rfr_res%"$NL"}
      elif command -v readlink >/dev/null 2>&1 && _rfr_res=$(readlink -f "$_rfr_arg" 2>/dev/null && printf x); then
        _rfr_res=${_rfr_res%x}; _rfr_res=${_rfr_res%"$NL"}
      else
        rfr_fail_sh; return 1
      fi
      break
    elif [ -L "$_rfr_cur" ]; then
      _rfr_hops=$((_rfr_hops + 1))
      if [ "$_rfr_hops" -gt 40 ]; then rfr_fail_sh; return 1; fi
      _rfr_arg=$_rfr_cur
      case $_rfr_arg in -*) _rfr_arg="./$_rfr_arg" ;; esac
      if ! command -v readlink >/dev/null 2>&1; then rfr_fail_sh; return 1; fi
      _rfr_tgt=$(readlink "$_rfr_arg" 2>/dev/null; printf x) || { rfr_fail_sh; return 1; }
      _rfr_tgt=${_rfr_tgt%x}
      _rfr_tgt=${_rfr_tgt%"$NL"}
      if [ -z "$_rfr_tgt" ]; then rfr_fail_sh; return 1; fi
      case $_rfr_tgt in
      /*) _rfr_cur=$_rfr_tgt ;;
      *)
        _rfr_d=${_rfr_cur%/*}; [ -z "$_rfr_d" ] && _rfr_d="/"
        [ "$_rfr_d" = "/" ] && _rfr_cur="/$_rfr_tgt" || _rfr_cur="${_rfr_d}/${_rfr_tgt}"
        ;;
      esac
      continue
    else
      if [ "$_rfr_cur" = "/" ]; then
        _rfr_res="/"; break
      fi
      _rfr_d=${_rfr_cur%/*}; [ -z "$_rfr_d" ] && _rfr_d="/"
      _rfr_b=${_rfr_cur##*/}
      if [ "$_rfr_b" = ".." ]; then
        rfr_fail_sh; return 1
      elif [ "$_rfr_b" != "." ] && [ -n "$_rfr_b" ]; then
        if [ -n "$_rfr_tail" ]; then _rfr_tail="${_rfr_b}/${_rfr_tail}"; else _rfr_tail=$_rfr_b; fi
      fi
      _rfr_cur=$_rfr_d
    fi
  done
  if [ -n "$_rfr_tail" ]; then
    [ "$_rfr_res" = "/" ] && _rfr_res="/$_rfr_tail" || _rfr_res="${_rfr_res}/${_rfr_tail}"
  fi
  if ! fs_root_contains "$_rfr_res"; then rfr_fail_sh; return 1; fi
  FS_ROOT_LAST_RESOLVED=$_rfr_res
  return 0
}

cap_explicitly_denied() {
  # cap_explicitly_denied <cap_name> -> return 0 if listed in --deny, 1 otherwise
  if [ -n "$SANDBOX_DENY" ]; then
    case $SANDBOX_DENY in
    *,"$1",*) return 0 ;;
    esac
  fi
  return 1
}

req_bcap_sh() {
  if cap_explicitly_denied "$1"; then rerr "capability denied: $1"; return 1; fi
  return 0
}

cap_is_denied() {
  # cap_is_denied <cap_name> -> return 0 if denied by sandbox, 1 if permitted
  [ "$1" = "core" ] && return 1
  if [ -n "$SANDBOX_DENY" ]; then
    case $SANDBOX_DENY in
    *,"$1",*) return 0 ;;
    esac
  fi
  # fs-rich reflects host tool availability; permitted iff fs-read or fs-write is permitted
  if [ "$1" = "fs-rich" ]; then
    if cap_is_denied "fs-read" && cap_is_denied "fs-write"; then
      return 0
    fi
    return 1
  fi
  if [ "$1" = "crypto-hash" ] || [ "$1" = "base64" ]; then
    # Built-in pure computation: permitted under any --allow unless explicitly listed in --deny
    return 1
  fi
  if [ "$SANDBOX_HAS_ALLOW" -eq 1 ]; then
    case $SANDBOX_ALLOW in
    *,"$1",*) return 1 ;;
    *) return 0 ;;
    esac
  fi
  return 1
}

mk_priv_tmpdir_sh() {
  # mk_priv_tmpdir_sh <prefix> -> RET = newly created mode-0700 private dir under ${TMPDIR:-/tmp}, returns 0 ok else 1
  _mpt_pfx=$1
  _mpt_base=${TMPDIR:-}
  [ -z "$_mpt_base" ] && _mpt_base="/tmp"
  if [ ! -d "$_mpt_base" ]; then return 1; fi
  _mpt_abs=$(cd -- "$_mpt_base" 2>/dev/null && pwd -P && printf x) || return 1
  _mpt_abs=${_mpt_abs%x}
  _mpt_abs=${_mpt_abs%"$NL"}
  [ -z "$_mpt_abs" ] && return 1
  _mpt_base=$_mpt_abs
  while [ "${#_mpt_base}" -gt 1 ]; do
    case $_mpt_base in */) _mpt_base=${_mpt_base%/} ;; *) break ;; esac
  done
  if [ "$_mpt_base" = "/" ]; then _mpt_join="/${_mpt_pfx}"; else _mpt_join="${_mpt_base}/${_mpt_pfx}"; fi
  if command -v mktemp >/dev/null 2>&1; then
    _mpt_d=$(umask 077 && mktemp -d "${_mpt_join}XXXXXX" 2>/dev/null)
    if [ -n "$_mpt_d" ] && [ -d "$_mpt_d" ] && [ ! -L "$_mpt_d" ]; then
      case $_mpt_d in -*) chmod 700 "./$_mpt_d" 2>/dev/null || true ;; *) chmod 700 "$_mpt_d" 2>/dev/null || true ;; esac
      RET=$_mpt_d
      return 0
    fi
  fi
  if command -v python3 >/dev/null 2>&1; then
    _mpt_d=$(python3 -I -W ignore -c 'import os,sys,tempfile; d=tempfile.mkdtemp(prefix=sys.argv[2],dir=sys.argv[1]); os.chmod(d,0o700); print(d)' "$_mpt_base" "$_mpt_pfx" 2>/dev/null)
    if [ -n "$_mpt_d" ] && [ -d "$_mpt_d" ] && [ ! -L "$_mpt_d" ]; then
      RET=$_mpt_d
      return 0
    fi
  fi
  _mpt_try=0
  while [ "$_mpt_try" -lt 64 ]; do
    PROC_SEQ=$((PROC_SEQ + 1))
    _mpt_mix=$(( ($$ * 2654435761 + PROC_SEQ * 1013904223 + _mpt_try * 1664525) & 2147483647 ))
    _mpt_d="${_mpt_join}$$_${PROC_SEQ}_${_mpt_mix}"
    if ( umask 077 && { mkdir -- "$_mpt_d" 2>/dev/null || /bin/mkdir -- "$_mpt_d" 2>/dev/null; } ); then
      RET=$_mpt_d
      return 0
    fi
    _mpt_try=$((_mpt_try + 1))
  done
  return 1
}

find_path_exe_sh() {
  # Searches $PATH directly (zero forks, immune to BusyBox SH_STANDALONE applets)
  _fpe_cmd=$1
  [ -z "${PATH:-}" ] && { RET=""; return 1; }
  _fpe_p="${PATH}:"
  while [ -n "$_fpe_p" ]; do
    _fpe_d=${_fpe_p%%:*}
    _fpe_p=${_fpe_p#*:}
    [ -z "$_fpe_d" ] && _fpe_d="."
    _fpe_cand="${_fpe_d%/}/${_fpe_cmd}"
    if [ -f "$_fpe_cand" ] && [ -x "$_fpe_cand" ] && [ ! -d "$_fpe_cand" ]; then
      RET=$_fpe_cand
      return 0
    fi
  done
  RET=""
  return 1
}

find_first_cmd() {
  for _fc in "$@"; do
    if command -v "$_fc" >/dev/null 2>&1; then
      RET=$_fc
      return 0
    fi
  done
  RET=""
  return 1
}

scan_capabilities() {
  # Detect host shell (pure parameter inspection, zero forks)
  if [ -n "${BASH_VERSION:-}" ]; then
    CAP_SHELL="bash"
  elif [ -n "${ZSH_VERSION:-}" ]; then
    CAP_SHELL="zsh"
  elif [ -n "${KSH_VERSION:-}" ]; then
    CAP_SHELL="ksh"
  else
    CAP_SHELL="posix-sh"
  fi

  # Detect host OS
  if [ -n "${MSYSTEM:-}" ] || [ "${OS:-}" = "Windows_NT" ] || [ -n "${WINDIR:-}" ]; then
    CAP_OS="windows"
  elif [ -n "${OSTYPE:-}" ]; then
    case $OSTYPE in
    linux*)  CAP_OS="linux" ;;
    darwin*) CAP_OS="macos" ;;
    *bsd*)   CAP_OS="bsd" ;;
    msys*|cygwin*|mingw*) CAP_OS="windows" ;;
    *) CAP_OS="unknown" ;;
    esac
  elif command -v uname >/dev/null 2>&1; then
    case $(uname -s 2>/dev/null || true) in
    Linux*)  CAP_OS="linux" ;;
    Darwin*) CAP_OS="macos" ;;
    *BSD*)   CAP_OS="bsd" ;;
    MINGW*|MSYS*|CYGWIN*) CAP_OS="windows" ;;
    *) CAP_OS="unknown" ;;
    esac
  elif [ -r /proc/sys/kernel/ostype ] && IFS= read -r _os < /proc/sys/kernel/ostype 2>/dev/null; then
    case $_os in Linux*) CAP_OS="linux" ;; *) CAP_OS="unknown" ;; esac
  else
    CAP_OS="unknown"
  fi

  # Detect host CPU architecture (prefer env vars before forking uname -m; fall back if unrecognized)
  CAP_ARCH="unknown"
  for _arch_raw in "${HOSTTYPE:-}" "${PROCESSOR_ARCHITECTURE:-}"; do
    [ -z "$_arch_raw" ] && continue
    case $_arch_raw in
    x86_64|amd64|AMD64)         CAP_ARCH="x86_64"; break ;;
    aarch64|arm64|arm64*|ARM64) CAP_ARCH="arm64"; break ;;
    riscv64)                    CAP_ARCH="riscv64"; break ;;
    arm*|armv*)                 CAP_ARCH="arm"; break ;;
    i[3456]86|x86)              CAP_ARCH="x86"; break ;;
    ppc64le|powerpc64le)        CAP_ARCH="ppc64le"; break ;;
    s390x)                      CAP_ARCH="s390x"; break ;;
    esac
  done
  if [ "$CAP_ARCH" = "unknown" ] && command -v uname >/dev/null 2>&1; then
    case $(uname -m 2>/dev/null || true) in
    x86_64|amd64|AMD64)         CAP_ARCH="x86_64" ;;
    aarch64|arm64|arm64*|ARM64) CAP_ARCH="arm64" ;;
    riscv64)                    CAP_ARCH="riscv64" ;;
    arm*|armv*)                 CAP_ARCH="arm" ;;
    i[3456]86|x86)              CAP_ARCH="x86" ;;
    ppc64le|powerpc64le)        CAP_ARCH="ppc64le" ;;
    s390x)                      CAP_ARCH="s390x" ;;
    esac
  fi

  # Execution capability
  if [ -x /bin/sh ] || command -v sh >/dev/null 2>&1; then
    CAP_EXEC="sh"
  fi

  # C compiler capability (unlocks self-compilation; skips macOS /usr/bin stub when CLT missing; checks platform paths & ext tcc/zig)
  CAP_CC=""; CAP_CC_IS_ZIG=0
  _cc_clt_chk=0; _cc_clt_ok=1
  for _cc_nm in cc gcc clang tcc musl-gcc zig; do
    if find_path_exe_sh "$_cc_nm"; then
      _cc_fp=$RET
      if [ "$CAP_OS" = "macos" ]; then
        case $_cc_fp in
        /usr/bin/cc|/usr/bin/clang|/usr/bin/gcc)
          if [ "$_cc_clt_chk" -eq 0 ]; then
            _cc_clt_chk=1
            if command -v xcode-select >/dev/null 2>&1 && xcode-select -p >/dev/null 2>&1; then
              _cc_clt_ok=1
            else
              _cc_clt_ok=0
            fi
          fi
          [ "$_cc_clt_ok" -eq 0 ] && continue
          ;;
        esac
      fi
      CAP_CC=$_cc_nm
      [ "$_cc_nm" = "zig" ] && CAP_CC_IS_ZIG=1
      break
    fi
  done
  _cc_hm=${HOME:-${USERPROFILE:-}}
  if [ -z "$CAP_CC" ] && [ -n "$_cc_hm" ] && [ -n "${PATH:-}" ]; then
    # Well-known platform locations outside default PATH (only in real user env, never under env -i / PATH="")
    if [ "$CAP_OS" = "macos" ]; then
      for _cc_cand in \
        "/opt/homebrew/opt/llvm/bin/clang" "/usr/local/opt/llvm/bin/clang" \
        "/opt/homebrew/bin/clang" "/opt/homebrew/bin/gcc" \
        "/opt/homebrew/bin/gcc-15" "/opt/homebrew/bin/gcc-14" "/opt/homebrew/bin/gcc-13" \
        "/usr/local/bin/clang" "/usr/local/bin/gcc" \
        "/opt/local/bin/clang" "/opt/local/bin/gcc" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/cc}" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/clang}" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/gcc}"; do
        if [ -n "$_cc_cand" ] && [ -f "$_cc_cand" ] && [ -x "$_cc_cand" ]; then
          CAP_CC=$_cc_cand; break
        fi
      done
    elif [ "$CAP_OS" = "windows" ]; then
      for _cc_cand in \
        "C:/msys64/ucrt64/bin/gcc.exe" "/c/msys64/ucrt64/bin/gcc.exe" \
        "C:/msys64/ucrt64/bin/clang.exe" "/c/msys64/ucrt64/bin/clang.exe" \
        "C:/msys64/mingw64/bin/gcc.exe" "/c/msys64/mingw64/bin/gcc.exe" \
        "C:/msys64/clang64/bin/clang.exe" "/c/msys64/clang64/bin/clang.exe" \
        "C:/mingw64/bin/gcc.exe" "/c/mingw64/bin/gcc.exe" \
        "C:/Program Files/LLVM/bin/clang.exe" "/c/Program Files/LLVM/bin/clang.exe" \
        "C:/ProgramData/chocolatey/bin/gcc.exe" "/c/ProgramData/chocolatey/bin/gcc.exe" \
        "${_cc_hm:+${_cc_hm%/}/scoop/shims/gcc.exe}" \
        "${_cc_hm:+${_cc_hm%/}/scoop/shims/clang.exe}" \
        "${_cc_hm:+${_cc_hm%/}/scoop/shims/zig.exe}"; do
        if [ -n "$_cc_cand" ] && [ -f "$_cc_cand" ] && [ -x "$_cc_cand" ]; then
          CAP_CC=$_cc_cand
          case $_cc_cand in */zig.exe) CAP_CC_IS_ZIG=1 ;; esac
          break
        fi
      done
    else
      for _cc_cand in \
        "/usr/local/bin/cc" "/usr/local/bin/gcc" "/usr/local/bin/clang" "/usr/local/bin/tcc" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/cc}" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/gcc}" \
        "${_cc_hm:+${_cc_hm%/}/.nix-profile/bin/clang}" \
        "${_cc_hm:+${_cc_hm%/}/.local/bin/cc}" \
        "${_cc_hm:+${_cc_hm%/}/.local/bin/gcc}" \
        "${_cc_hm:+${_cc_hm%/}/.local/bin/clang}" \
        "${_cc_hm:+${_cc_hm%/}/.local/bin/tcc}" \
        "${_cc_hm:+${_cc_hm%/}/.local/bin/zig}"; do
        if [ -n "$_cc_cand" ] && [ -f "$_cc_cand" ] && [ -x "$_cc_cand" ]; then
          CAP_CC=$_cc_cand
          case $_cc_cand in */zig) CAP_CC_IS_ZIG=1 ;; esac
          break
        fi
      done
    fi
  fi
  if [ -z "$CAP_CC" ]; then
    _cc_eh=${SHIMU_EXT_HOME:-}
    [ -z "$_cc_eh" ] && [ -n "$_cc_hm" ] && _cc_eh="${_cc_hm%/}/.shimu/ext"
    if [ -n "$_cc_eh" ]; then
      _cc_suf=""; [ "$CAP_OS" = "windows" ] && _cc_suf=".exe"
      _cc_sysroot=1
      if [ "$CAP_OS" = "linux" ] || [ "$CAP_OS" = "bsd" ]; then
        _cc_sysroot=0
        if [ -f /usr/include/stdio.h ] || [ -f /usr/local/include/stdio.h ]; then
          for _cc_crt in /usr/lib/x86_64-linux-gnu/crt1.o /usr/lib/aarch64-linux-gnu/crt1.o /usr/lib64/crt1.o /usr/lib/crt1.o /lib/crt1.o; do
            if [ -f "$_cc_crt" ]; then _cc_sysroot=1; break; fi
          done
        fi
      fi
      _cc_cand="${_cc_eh%/}/_data/tcc/bin/tcc${_cc_suf}"
      if [ "$_cc_sysroot" -eq 1 ] && [ -f "$_cc_cand" ] && [ -x "$_cc_cand" ]; then
        CAP_CC=$_cc_cand
      else
        _cc_cand="${_cc_eh%/}/_data/zig/zig/zig${_cc_suf}"
        if [ -f "$_cc_cand" ] && [ -x "$_cc_cand" ]; then
          CAP_CC=$_cc_cand; CAP_CC_IS_ZIG=1
        fi
      fi
    fi
  fi

  # Floating-point math capability (prefer gawk/mawk/python3 over busybox awk which may lack libm)
  if find_first_cmd gawk mawk python3 awk bc; then CAP_MATH=$RET; else CAP_MATH=""; fi

  # JSON query capability
  if find_first_cmd jq python3; then CAP_JSON_Q=$RET; else CAP_JSON_Q=""; fi

  # Regex capability (prefer gawk/python3 over mawk whose 1.3.4 breaks {m,n} intervals)
  if find_first_cmd gawk python3 awk mawk grep; then CAP_REGEX=$RET; else CAP_REGEX=""; fi

  # Crypto hash capability (pure-sh builtin fallback; external fast-path when present)
  if find_first_cmd sha256sum shasum openssl python3; then CAP_HASH=$RET; else CAP_HASH="builtin"; fi

  # HTTP capability (scan $PATH directly so BusyBox SH_STANDALONE wget applet never shadows PATH tools)
  CAP_HTTP=""; CAP_HTTP_BIN=""
  if find_path_exe_sh curl; then
    CAP_HTTP="curl"; CAP_HTTP_BIN=$RET
  elif find_path_exe_sh wget; then
    CAP_HTTP="wget"; CAP_HTTP_BIN=$RET
  elif find_path_exe_sh python3; then
    CAP_HTTP="python3"; CAP_HTTP_BIN=$RET
  fi

  # Base64 capability (pure-sh builtin fallback; external fast-path when present)
  if find_first_cmd base64 openssl python3; then CAP_B64=$RET; else CAP_B64="builtin"; fi

  # Git capability
  if find_first_cmd git; then CAP_GIT=$RET; else CAP_GIT=""; fi

  # Rich filesystem utilities
  if command -v mkdir >/dev/null 2>&1 && command -v rm >/dev/null 2>&1 && command -v ls >/dev/null 2>&1; then
    CAP_FS_RICH="posix-utils"
  else
    CAP_FS_RICH=""
  fi

  # Desktop UI capability (honestly unavailable in headless environments)
  CAP_DESKTOP=""
  if [ "$CAP_OS" = "macos" ] && find_first_cmd pbcopy open osascript; then
    CAP_DESKTOP="macos"
  elif [ "$CAP_OS" = "windows" ] && find_first_cmd clip.exe cmd.exe; then
    CAP_DESKTOP="windows"
  elif { [ -n "${WAYLAND_DISPLAY:-}" ] || [ -n "${DISPLAY:-}" ]; } && find_first_cmd wl-copy wl-paste xclip xsel notify-send xdg-open; then
    if [ -n "${WAYLAND_DISPLAY:-}" ]; then CAP_DESKTOP="wayland"; else CAP_DESKTOP="x11"; fi
  fi

  # Raw sockets (net) and inbound servers (net-listen)
  if command -v python3 >/dev/null 2>&1; then
    CAP_NET="python3"
    CAP_NET_LISTEN="python3"
  else
    CAP_NET=""
    CAP_NET_LISTEN=""
  fi

  # Host audio playback & real-time streaming (audio)
  CAP_AUDIO="headless"; CAP_AUDIO_BIN=""
  if [ "$CAP_OS" = "macos" ]; then
    if find_path_exe_sh afplay; then CAP_AUDIO="afplay"; CAP_AUDIO_BIN=$RET; else CAP_AUDIO="coreaudio"; fi
  elif [ "$CAP_OS" = "windows" ]; then
    if find_path_exe_sh powershell; then CAP_AUDIO="powershell"; CAP_AUDIO_BIN=$RET; else CAP_AUDIO="winmm"; fi
  else
    for _acmd in pw-play paplay aplay ffplay; do
      if find_path_exe_sh "$_acmd"; then CAP_AUDIO=$_acmd; CAP_AUDIO_BIN=$RET; break; fi
    done
  fi

  # Cross-platform graphics & input display capability (gui)
  CAP_GUI="headless"
  if [ "$CAP_OS" = "macos" ]; then
    CAP_GUI="cocoa"
  elif [ "$CAP_OS" = "windows" ]; then
    CAP_GUI="win32"
  else
    _gw_ok=0; _gx_ok=0
    if [ -n "${WAYLAND_DISPLAY:-}" ]; then
      case $WAYLAND_DISPLAY in
      /*) [ -S "$WAYLAND_DISPLAY" ] && _gw_ok=1 ;;
      *)  [ -n "${XDG_RUNTIME_DIR:-}" ] && [ -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ] && _gw_ok=1 ;;
      esac
    fi
    if [ -n "${DISPLAY:-}" ]; then
      _gx_dn=${DISPLAY##*:}; _gx_dn=${_gx_dn%%.*}
      case $_gx_dn in ''|*[!0-9]*) ;; *) [ -S "/tmp/.X11-unix/X${_gx_dn}" ] && _gx_ok=1 ;; esac
    fi
    if [ "$_gw_ok" -eq 1 ]; then CAP_GUI="wayland"
    elif [ "$_gx_ok" -eq 1 ]; then CAP_GUI="x11"
    elif [ -t 0 ] && [ -t 1 ]; then CAP_GUI="tty"
    fi
  fi
}

get_cap_provider_raw() {
  case $1 in
  core)        RET=$CAP_CORE ;;
  env)         RET=$CAP_ENV ;;
  fs-read)     RET=$CAP_FS_READ ;;
  fs-write)    RET=$CAP_FS_WRITE ;;
  exec)        RET=$CAP_EXEC ;;
  c-compiler)  RET=$CAP_CC ;;
  math-float)  RET=$CAP_MATH ;;
  json-query)  RET=$CAP_JSON_Q ;;
  regex)       RET=$CAP_REGEX ;;
  crypto-hash) RET=$CAP_HASH ;;
  http)        RET=$CAP_HTTP ;;
  base64)      RET=$CAP_B64 ;;
  git)         RET=$CAP_GIT ;;
  fs-rich)     RET=$CAP_FS_RICH ;;
  sys-info)    RET=$CAP_SYS_INFO ;;
  desktop)     RET=$CAP_DESKTOP ;;
  net)         RET=$CAP_NET ;;
  net-listen)  RET=$CAP_NET_LISTEN ;;
  audio)       RET=$CAP_AUDIO ;;
  gui)         RET=$CAP_GUI ;;
  *)           RET="" ;;
  esac
}

get_cap_provider() {
  if cap_is_denied "$1"; then
    RET=""
    return 0
  fi
  get_cap_provider_raw "$1"
}

cap_effective() {
  get_cap_provider "$1"
  [ -n "$RET" ]
}

req_cap() {
  # req_cap <cap_name> -> return 0 if permitted & available, else rerr + return 1
  if cap_is_denied "$1"; then
    rerr "capability denied: $1"
    return 1
  fi
  get_cap_provider_raw "$1"
  if [ -z "$RET" ]; then
    rerr "capability unavailable: $1"
    return 1
  fi
  return 0
}

build_caps_map() {
  mkm
  _cm=$RET
  for _cname in $ALL_CAPS; do
    get_cap_provider "$_cname"
    if [ -n "$RET" ]; then
      mputs "$_cm" "$_cname" "$RET"
    else
      mput "$_cm" "$_cname" "$V_NIL"
    fi
  done
  RET=$_cm
}

api_cap() {
  if cap_effective "$1"; then
    mputs "$_am" "$1" "$1 ($RET): $2"
  fi
}

build_api_map() {
  mkm
  _am=$RET
  _SFN_MODE=api; _api_core="core:"; emit_core_specs; _SFN_MODE=spec
  mputs "$_am" "core" "$_api_core"
  api_cap "env" "env/get env/all"
  if cap_effective "fs-read"; then
    _fr="fs/exists? fs/dir? fs/file? fs/symlink? fs/realpath fs/readlink fs/stat fs/read fs/read-bytes fs/watch load import sys/which cmd/resolve cmd/list"
    cap_effective "fs-rich" && _fr="$_fr fs/list fs/walk fs/glob"
    get_cap_provider "fs-read"
    mputs "$_am" "fs-read" "fs-read ($RET): $_fr"
  fi
  if cap_effective "fs-write"; then
    _fw="fs/write fs/write-bytes fs/append fs/mktemp fs/chmod fs/symlink fs/touch fs/with-lock"
    cap_effective "fs-read" && _fw="$_fw fs/copy self/bundle cc/build"
    cap_effective "fs-rich" && _fw="$_fw fs/write-atomic fs/write-bytes-atomic fs/mkdir fs/mv fs/rm"
    get_cap_provider "fs-write"
    mputs "$_am" "fs-write" "fs-write ($RET): $_fw"
  fi
  if cap_effective "exec"; then
    _ex="sh/exec proc/run proc/parallel proc/spawn proc/write proc/close-stdin proc/read-line proc/ipc-write proc/ipc-read-line proc/ipc-close proc/wait proc/kill"
    cap_effective "fs-write" && _ex="$_ex cc/exec"
    get_cap_provider "exec"
    mputs "$_am" "exec" "exec ($RET): $_ex"
  fi
  if cap_effective "c-compiler" && cap_effective "fs-write"; then
    _cc_fns="self/compile self/install"
    cap_effective "exec" && _cc_fns="$_cc_fns c/run"
    get_cap_provider "c-compiler"
    mputs "$_am" "c-compiler" "c-compiler ($RET): $_cc_fns"
  fi
  api_cap "math-float" "math/eval"
  api_cap "json-query" "json/query"
  api_cap "regex" "re/match? re/replace re/find-all"
  api_cap "crypto-hash" "hash/sha1 hash/sha1-bytes hash/hmac-sha1 hash/hmac-sha1-bytes hash/sha256 hash/sha256-bytes hash/hmac-sha256 hash/hmac-sha256-bytes hash/sha512 hash/sha512-bytes hash/hmac-sha512 crypto/hkdf-sha256 crypto/pbkdf2-sha256"
  if cap_effective "http"; then
    _ht_fns="http/get http/post http/req http/parallel"
    cap_effective "fs-write" && _ht_fns="$_ht_fns http/download"
    get_cap_provider "http"
    mputs "$_am" "http" "http ($RET): $_ht_fns"
  fi
  api_cap "base64" "b64/encode b64/decode b64/encode-bytes b64/decode-bytes b64/url-encode b64/url-decode b64/url-encode-bytes b64/url-decode-bytes"
  api_cap "git" "git/status git/rev"
  api_cap "sys-info" "sys/hostname sys/user sys/uid sys/cpu-count sys/mem sys/disk"
  api_cap "desktop" "ui/clip-get ui/clip-set ui/notify ui/open"
  api_cap "net" "net/dns net/port-open? net/tcp-req net/unix-req"
  api_cap "net-listen" "http/serve"
  api_cap "audio" "audio/play audio/open audio/write audio/write-pcm audio/close"
  api_cap "gui" "gfx/open gfx/present gfx/poll-event gfx/push-event gfx/set-title gfx/close gfx/loop"
  RET=$_am
}

sfn() {
  case ${_SFN_MODE:-spec} in
  spec) spec_put "$_fn" "$1" "($1$2" ;;
  api)  _api_core="${_api_core} $1" ;;
  prim) def_prim "$1" ;;
  esac
}
sfs() { spec_put "$_sf" "$1" "($1$2"; }
sfnc() { sfn "$1" "$2 [cap: $_sc]"; }
spec_put() {
  # spec_put <map_id> <key> <str_val>
  mputs "$1" "$2" "$3"
}

emit_core_specs() {
  sfn "+" " n...) -> int"
  sfn "-" " n [n...]) -> int"
  sfn "*" " n...) -> int"
  sfn "/" " a b) -> int"
  sfn "%" " a b) -> int"
  sfn "math/divmod" " a b) -> (quot rem) pair (truncating toward 0; errors on /0 or INT64_MIN/-1)"
  sfn "min" " n...) -> int"
  sfn "max" " n...) -> int"
  sfn "bit/and" " a b) -> int (64-bit bitwise AND)"
  sfn "bit/or" " a b) -> int (64-bit bitwise OR)"
  sfn "bit/xor" " a b) -> int (64-bit bitwise XOR)"
  sfn "bit/not" " a) -> int (64-bit bitwise NOT)"
  sfn "bit/shl" " a n) -> int (shift left, n in 0..63)"
  sfn "bit/shr" " a n) -> int (arithmetic shift right, n in 0..63)"
  sfn "bit/ushr" " a n) -> int (logical unsigned shift right, n in 0..63)"
  sfn "bit/popcount" " n) -> int (count of 1-bits in 64-bit two's-complement n, 0..64)"
  sfn "bit/clz" " n) -> int (count of leading 0-bits in 64-bit unsigned n, 0..64)"
  sfn "bit/ctz" " n) -> int (count of trailing 0-bits in 64-bit unsigned n, 0..64)"
  sfn "=" " a b...) -> bool (deep structural, 2+ args)"
  sfn "!=" " a b) -> bool"
  sfn "<" " a b...) -> bool (int or str, 2+ args)"
  sfn "<=" " a b...) -> bool (int or str, 2+ args)"
  sfn ">" " a b...) -> bool (int or str, 2+ args)"
  sfn ">=" " a b...) -> bool (int or str, 2+ args)"
  sfn "not" " x) -> bool"
  sfn "type" " x) -> str"
  sfn "nil?" " x) -> bool"
  sfn "bool?" " x) -> bool"
  sfn "int?" " x) -> bool"
  sfn "str?" " x) -> bool"
  sfn "sym?" " x) -> bool"
  sfn "list?" " x) -> bool"
  sfn "map?" " x) -> bool"
  sfn "fn?" " x) -> bool"
  sfn "fn/arity" " f) -> {min,max,variadic,builtin} (exact arity for closures; max:nil if variadic)"
  sfn "macro?" " x) -> bool"
  sfn "to-str" " x) -> str"
  sfn "to-int" " x [radix]) -> int (optional radix 2..36 for str)"
  sfn "int/format" " n radix) -> lowercase base-radix str (radix 2..36)"
  sfn "repr" " x) -> str"
  sfn "str" " x...) -> str"
  sfn "str/len" " s) -> int (byte length)"
  sfn "str/slice" " s start [end]) -> str ([start, end) exclusive end, byte offsets, neg idx ok)"
  sfn "str/contains?" " s sub) -> bool"
  sfn "str/starts-with?" " s pfx) -> bool"
  sfn "str/ends-with?" " s sfx) -> bool"
  sfn "str/strip-prefix" " s pfx) -> str with leading pfx removed once if present"
  sfn "str/strip-suffix" " s sfx) -> str with trailing sfx removed once if present"
  sfn "str/ensure-prefix" " s pfx) -> str starting with pfx (unchanged if already present)"
  sfn "str/ensure-suffix" " s sfx) -> str ending with sfx (unchanged if already present)"
  sfn "str/replace" " s old new) -> str (replaces all occurrences)"
  sfn "str/replace-first" " s old new) -> str (replaces first occurrence only)"
  sfn "str/split" " s sep) -> list (\"\" sep splits bytes)"
  sfn "str/split-once" " s sep) -> (before after) on first sep, or nil if not found"
  sfn "str/rsplit-once" " s sep) -> (before after) on last sep, or nil if not found"
  sfn "str/split-ws" " s) -> list of whitespace-delimited non-empty words"
  sfn "str/join" " xs sep) -> str"
  sfn "str/trim" " s [chars]) -> str (default ASCII whitespace)"
  sfn "str/trim-left" " s [chars]) -> str (trim leading whitespace or chars)"
  sfn "str/trim-right" " s [chars]) -> str (trim trailing whitespace or chars)"
  sfn "str/blank?" " s) -> bool (true if empty or only ASCII space/tab/CR/LF)"
  sfn "str/lower" " s) -> str (ASCII)"
  sfn "str/upper" " s) -> str (ASCII)"
  sfn "str/capitalize" " s) -> ASCII capitalized str (first upper, rest lower)"
  sfn "str/title" " s) -> ASCII Title Case (uppercase letter after non-letter, lowercase rest)"
  sfn "str/chars" " s) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)"
  sfn "str/index-of" " s sub [start]) -> int (byte idx or -1; optional start offset, start<0 -> 0)"
  sfn "str/last-index-of" " s sub) -> int (last byte idx or -1; \"\" -> len)"
  sfn "str/lines" " s) -> list (strips CRLF and single trailing newline)"
  sfn "str/compare" " a b) -> -1|0|1"
  sfn "str/repeat" " s n) -> str (n <= 0 returns \"\")"
  sfn "str/pad-left" " s width [ch]) -> str"
  sfn "str/pad-right" " s width [ch]) -> str"
  sfn "str/pad-center" " s width [ch]) -> center-padded str"
  sfn "str/truncate" " s max-len [ellipsis]) -> byte-truncated str (default \"...\"; trims ellipsis if <= len)"
  sfn "str/reverse" " s) -> str (byte reverse)"
  sfn "str/byte-at" " s idx) -> int 0..255 (neg idx ok)"
  sfn "str/from-bytes" " xs) -> str (ints 1..255)"
  sfn "str/to-bytes" " s) -> list of byte ints 0..255"
  sfn "str/template" " tpl map) -> str (replaces {{key}})"
  sfn "glob/match?" " pat text) -> bool (* ? [...] \\)"
  sfn "glob/filter" " pat xs) -> list of strings in xs matching glob pat (* ? [...] \\)"
  sfn "list" " x...) -> list"
  sfn "len" " list|map|str) -> int"
  sfn "nth" " xs idx) -> val (neg idx ok, errors if OOB)"
  sfn "first" " xs) -> val|nil"
  sfn "rest" " xs) -> list"
  sfn "list/last" " xs) -> last val|nil"
  sfn "list/init" " xs) -> all elements except last (() if empty)"
  sfn "list/set" " xs idx val) -> new list with element at idx replaced (neg idx ok, errors if OOB)"
  sfn "push" " xs x...) -> new list (immutable)"
  sfn "concat" " xs...) -> list"
  sfn "range" " end | start end) -> list ([start, end) exclusive; start>=end -> ())"
  sfn "list/repeat" " n val) -> list of n copies of val (n <= 0 -> ())"
  sfn "apply" " f args-list) -> val"
  sfn "list/map" " f xs) -> list"
  sfn "list/filter" " f xs) -> list"
  sfn "list/reject" " pred xs) -> list of elements where (pred el) is falsy"
  sfn "list/reduce" " f init xs) -> val (calls (f acc item))"
  sfn "list/scan" " f init xs) -> list of running prefix-fold values starting with init"
  sfn "list/sort" " xs) -> new sorted list (int or str asc)"
  sfn "list/sort-by" " key-fn xs) -> new sorted list (asc)"
  sfn "list/sort-with" " cmp-fn xs) -> new stably sorted list using (cmp-fn a b) -> int (<0,0,>0)"
  sfn "list/reverse" " xs) -> new reversed list"
  sfn "list/take" " xs n) -> list"
  sfn "list/drop" " xs n) -> list"
  sfn "list/take-last" " xs n) -> last n elements of xs (n<=0 -> (), n>=len -> xs)"
  sfn "list/drop-last" " xs n) -> xs without last n elements (n<=0 -> xs, n>=len -> ())"
  sfn "list/split-at" " xs n) -> ((take xs n) (drop xs n))"
  sfn "list/take-while" " pred xs) -> leading elements while (pred el) is truthy"
  sfn "list/drop-while" " pred xs) -> tail starting at first element where (pred el) is falsy"
  sfn "list/span" " pred xs) -> ((take-while pred xs) (drop-while pred xs)) in one pass"
  sfn "list/contains?" " xs item) -> bool"
  sfn "list/any?" " pred xs) -> bool"
  sfn "list/all?" " pred xs) -> bool"
  sfn "list/find" " pred xs [default]) -> val|nil"
  sfn "list/find-index" " pred xs) -> 0-based index of first matching element or -1"
  sfn "list/count" " pred xs) -> int count of elements where (pred el) is truthy"
  sfn "list/flat-map" " f xs) -> list"
  sfn "list/flatten" " xs) -> list (1 level)"
  sfn "list/flatten-deep" " xs) -> recursively flattened list (depth limit 512)"
  sfn "list/compact" " xs) -> new list with nil and false elements removed"
  sfn "list/interpose" " sep xs) -> new list with sep inserted between elements of xs"
  sfn "list/unique" " xs) -> deduplicated list"
  sfn "list/dedupe" " xs) -> list removing consecutive duplicates (deep structural)"
  sfn "list/rotate" " xs n) -> list rotated left by n positions (neg rotates right)"
  sfn "list/distinct-by" " f xs) -> deduplicated list keeping first element per distinct (f el)"
  sfn "list/group-by" " key-fn xs) -> map of key -> list"
  sfn "list/index-by" " key-fn xs) -> map of (to-str (key-fn el)) -> el (later wins on collision)"
  sfn "list/chunk" " xs n) -> list of sublists of len <= n"
  sfn "list/zip" " xs ys) -> list of (x y) pairs"
  sfn "list/zip-with" " f xs ys) -> list of (f x y) up to shorter list"
  sfn "list/enumerate" " xs) -> list of (idx item) pairs"
  sfn "list/partition" " pred xs) -> (matched unmatched)"
  sfn "list/index-of" " xs item) -> int index or -1"
  sfn "list/sum" " xs) -> int"
  sfn "list/product" " xs) -> int (1 if empty; 64-bit wrapping)"
  sfn "map" " k v ...) -> map"
  sfn "get" " m k [default]) -> val"
  sfn "assoc" " m k v ...) -> new map with one or more k v pairs set (immutable)"
  sfn "dissoc" " m k) -> new map without k (immutable)"
  sfn "keys" " m) -> list"
  sfn "vals" " m) -> list"
  sfn "entries" " m) -> list of (k v)"
  sfn "map/from-entries" " pairs) -> map from list of (k v) 2-element lists"
  sfn "map/merge" " m...) -> new merged map"
  sfn "map/deep-merge" " m...) -> recursively merged map (preserves nil values)"
  sfn "map/diff" " a b) -> {added:map,removed:list,changed:map} (shallow key diff; removed preserves a-order, changed k->{old,new})"
  sfn "has?" " m k) -> bool"
  sfn "get-in" " data path [default]) -> val (path list of keys/indices)"
  sfn "assoc-in" " data path val) -> new data (immutable)"
  sfn "update" " data k f) -> new data with (f old) (map key/list idx; nil auto-vivifies {}; passes nil if missing)"
  sfn "update-in" " data path f) -> new data with (f old) (non-empty path; nil auto-vivifies {})"
  sfn "select-keys" " m ks) -> new map with only listed keys"
  sfn "omit-keys" " m ks) -> new map without listed keys"
  sfn "map/filter" " pred m) -> new map keeping (pred k v)"
  sfn "map/map-vals" " f m) -> new map with (f v) values"
  sfn "map/map-keys" " f m) -> new map with (to-str (f k)) keys (later key wins on collision)"
  sfn "map/compact" " m) -> new map omitting entries whose value is nil"
  sfn "map/rename-keys" " m kmap) -> new map renaming keys present in kmap (later key wins on collision)"
  sfn "path/join" " parts...) -> str"
  sfn "path/dirname" " p) -> str"
  sfn "path/basename" " p) -> str"
  sfn "path/ext" " p) -> str (extension with leading dot or empty)"
  sfn "path/stem" " p) -> str (basename without extension)"
  sfn "path/norm" " p) -> str (lexical path normalization)"
  sfn "path/abs?" " p) -> bool (true if p is lexical absolute POSIX or Windows drive path)"
  sfn "path/abs" " p) -> str (lexical absolute normalized path using sys/cwd if relative; works on non-existent paths)"
  sfn "path/rel" " base target) -> lexical relative path (errors if abs/rel mixed or ascending past '..')"
  sfn "tar/pack" " entries) -> POSIX ustar byte list 0..255 (entries: {name,bytes|data,type:\"file\"|\"dir\"|\"symlink\",mode:int 0..4095,mtime:0..8589934591,linkname})"
  sfn "tar/unpack" " tar-bytes) -> list of {name,type,mode,size,mtime,linkname,bytes} maps (type: \"file\"|\"dir\"|\"symlink\"|\"other\"; verifies ustar checksum)"
  sfn "gzip/compress-bytes" " bytes) -> RFC 1952 gzip byte list 0..255 (NUL-safe)"
  sfn "gzip/decompress-bytes" " gz-bytes) -> decompressed byte list 0..255 (verifies CRC-32/ISIZE, max 16 MiB)"
  sfn "peg/match" " grammar start text) -> {ok,end,match,rest,captures} prefix byte-PEG (pats: str|(\"lit\" s)|(\"any\")|(\"range\" lo hi)|(\"class\"|\"not-class\" chars)|(\"seq\"|\"choice\" p...)|(\"star\"|\"plus\"|\"opt\"|\"not\"|\"and\" p)|(\"ref\" rule)|(\"cap\" tag p); captures:[{tag,text,start,end}]; max depth 128, 50000 steps)"
  sfn "peg/parse" " grammar start text) -> {ok,end,match,rest,captures} full-input byte-PEG (ok iff end==len; partial match clears captures; same pat ops/limits as peg/match)"
  sfn "datalog/query" " facts rules goal [max-iters]) -> sorted unique matching ground tuples (tuples: (pred scalar...); rules: {head,body}; ?vars; = binds, != checks; sort: nil<bool<int<str; max-iters 1..4096 def 256, max 10000 facts)"
  sfn "self/assets" ") -> sorted list of bundled virtual asset names (empty unless bundled with assets)"
  sfn "self/asset-read" " name) -> str contents of bundled asset (errors if missing or contains NUL byte)"
  sfn "self/asset-read-bytes" " name) -> list of byte ints 0..255 of bundled asset (NUL-safe)"
  sfn "crypto/ed25519-verify?" " pubkey-bytes msg-bytes sig-bytes) -> bool (pure-core RFC 8032 Ed25519 verify; errors if pubkey!=32B or sig!=64B)"
  sfn "sys/time-ms" ") -> int (UTC unix epoch milliseconds)"
  sfn "sys/mono-ms" ") -> int (monotonic clock milliseconds, non-decreasing)"
  sfn "io/read-stdin-bytes" " [max-bytes]) -> list of ints 0..255 (NUL-safe, EINTR-safe; max 0..16777216, default 16777216; errors if input exceeds limit)"
  sfn "io/write-stdout-bytes" " bytes) -> int byte count written raw to stdout (NUL-safe; errors in --json mode or on broken pipe/write failure)"
  sfn "io/write-stderr-bytes" " bytes) -> int byte count written raw to stderr (NUL-safe; allowed in --json mode)"
  sfn "crypto/random-bytes" " n) -> list of n OS CSPRNG bytes 0..255 from /dev/urandom (n: 0..65536)"
  sfn "crypto/aead-encrypt" " key-bytes nonce-bytes plaintext-bytes [aad-bytes]) -> ciphertext||tag-16B byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); pure-core RFC 8439 ChaCha20-Poly1305; <=16 MiB plaintext/aad)"
  sfn "crypto/aead-decrypt" " key-bytes nonce-bytes ct-with-tag-bytes [aad-bytes]) -> verified plaintext byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); <=16 MiB+16B input; constant-time tag check; errors on auth failure)"
  sfn "crypto/ed25519-keypair" " [seed-bytes]) -> {seed,public} (32-element byte lists 0..255; RFC 8032 Ed25519 keypair; generates 32B CSPRNG seed if omitted)"
  sfn "crypto/ed25519-sign" " seed-bytes msg-bytes) -> 64-byte RFC 8032 Ed25519 signature byte list (seed is 32B byte list 0..255)"
  sfn "ansi/style" " text styles) -> ANSI SGR styled str (styles: str or list of bold|dim|italic|underline|blink|inverse|strike|black..white|bright-*|bg-*|bg-bright-*; empty list -> text)"
  sfn "ansi/strip" " text) -> str with ANSI CSI/OSC/ESC sequences removed"
  sfn "ansi/width" " text) -> visible display column width int (ANSI-stripped, UTF-8/wide-char aware)"
  sfn "ansi/truncate" " text max-cols [suffix]) -> ANSI-preserving display-width truncated str (default suffix \"...\")"
  sfn "ansi/pad-right" " text width [pad]) -> right-padded str to display width (ANSI-aware, default pad \" \")"
  sfn "ansi/pad-left" " text width [pad]) -> left-padded str to display width (ANSI-aware, default pad \" \")"
  sfn "chart/sparkline" " nums) -> Unicode sparkline str (▁▂▃▄▅▆▇█; empty -> \"\"; all-equal -> ▁)"
  sfn "chart/bar" " items [width]) -> horizontal bar chart str (items: list of (label-str int>=0); empty -> \"\"; ansi/width aligned; width 1..200 def 30)"
  sfn "svg/render" " hiccup) -> escaped XML/SVG/HTML str (node: (tag-str [attrs-map] child...)|str|int|bool|nil; sorted attrs, nil/false omitted, true=\"true\", max depth 128)"
  sfn "tty/isatty?" " [stream]) -> bool (stream: \"stdin\"|\"stdout\"|\"stderr\", default \"stdout\")"
  sfn "tty/size" ") -> {cols,rows,tty} terminal dimensions (fallback \$COLUMNS/\$LINES 1..65535 or 80x24 with tty:false)"
  sfn "tty/prompt" " label [default]) -> str or nil (prompts on stderr; blank line or EOF returns the string default, or \"\" if omitted; pass nil for \"\" on blank line and nil on EOF)"
  sfn "tty/prompt-secret" " label [default]) -> str or nil (echo-disabled secret prompt on stderr; same default/EOF semantics as tty/prompt)"
  sfn "tty/confirm" " label [default]) -> bool (writes [y/N]|[Y/n] to stderr, reads y/yes/n/no; empty/EOF -> default-bool false; errors on invalid)"
  sfn "tty/select" " label options) -> selected item (1-based index or exact text match from stdin; errors on invalid)"
  sfn "tty/with-raw" " [opts] thunk) -> result of (thunk) in non-canonical raw mode with guaranteed terminal restore on return/error/sys-exit/SIGTERM (opts: {\"kitty\" bool def true \"alt_screen\" bool def false \"hide_cursor\" bool def false \"mouse\" bool def false \"release_ms\" int 10..5000 def 120}; non-TTY stdin/stdout gracefully skips termios/escape emission)"
  sfn "tty/read-event" " [timeout-ms]) -> event map ({type:\"down\"|\"repeat\"|\"up\"|\"timeout\"|\"eof\",key,code,ctrl,alt,shift,protocol:\"kitty\"|\"vt\"|\"synth\"|\"none\"} or SGR mouse {type:\"mouse\",action:\"down\"|\"up\"|\"drag\"|\"wheel-up\"|\"wheel-down\",button:0..5,x,y,ctrl,alt,shift,protocol:\"sgr\"}; special keys: up|down|left|right|home|end|insert|delete|page-up|page-down|enter|escape|space|tab|backspace|f1..f35; code=0 for non-Unicode/timeout/eof; timeout-ms -1=block, 0=poll, 1..86400000 ms, def -1)"
  sfn "tty/read-key" " [timeout-ms]) -> key str on down/repeat or nil on timeout/eof (skips key-up and mouse events; timeout-ms -1..86400000 def -1)"
  sfn "audio/note->hz" " note) -> int frequency in milli-Hz (12-TET LUT: MIDI int 0..127 or note str like \"A4\"->440000, \"C#5\", \"Bb3\")"
  sfn "audio/synth" " spec-map) -> list of signed 16-bit PCM ints -32768..32767 (opts: wave sine|square|triangle|saw|noise def sine, freq_mhz 1..20000000 > freq_hz 1..20000 > note def 440000 mHz, duration_ms 1..60000 def 250, sample_rate 8000..48000 def 22050, amp 0..1000 def 500, attack_ms 0..60000 def 5, decay_ms 0..60000 def 20, sustain 0..1000 def 700, release_ms 0..60000 def 20, seed int def 1; <=2646000 samples)"
  sfn "audio/seq" " mml [opts]) -> list of signed 16-bit PCM ints (whitespace tokens NOTE[:DUR_MS] or R[:DUR_MS]; opts same as audio/synth with default step duration_ms 150 or tempo 20..600 BPM -> 60000/tempo ms; explicit duration_ms overrides tempo; <=2646000 samples)"
  sfn "audio/mix" " tracks [gain-permille]) -> mixed & clamped PCM int list (0..64 tracks, zero-padded to longest, gain 0..10000 def 1000; <=2646000 samples)"
  sfn "audio/wav-encode" " samples [sample-rate]) -> RIFF 16-bit mono PCM WAV byte list 0..255 (sample-rate 8000..48000 def 22050; <=2646000 samples)"
  sfn "audio/wav-decode" " wav-bytes) -> {sample_rate,channels,bits,samples} (parses 16-bit PCM RIFF/WAVE <=16 MiB, <=2646000 samples; stereo channels:2 returns interleaved L/R samples)"
  sfn "audio/backends" ") -> {pipe,coreaudio,winmm,webaudio,headless,default} map of real-time streaming PCM audio backends on this host"
  sfn "zip/create" " entries) -> PKZIP archive byte list 0..255 (entries: list <=1024 of {\"name\" str \"data\" str|byte-list \"compress\" bool def true}; pure-core STORE or RFC 1951 DEFLATE; <=16 MiB total; rejects path traversal/drive prefixes/duplicates)"
  sfn "zip/list" " zip-bytes) -> list of {name:str,size:int,compressed_size:int,method:str,crc32:int(0..4294967295)} (parses single-disk PKZIP central directory <=16 MiB, <=4096 entries; method: \"store\"|\"deflate\"|\"unknown\"; crc32 is unsigned int, use (to-int (hash/crc32-bytes b) 16) to compare)"
  sfn "zip/extract" " zip-bytes) -> list of {name:str,bytes:list[int],size:int,crc32:int(0..4294967295)} (pure-core STORE/DEFLATE extract verifying LFH==CD, CRC-32 & size; rejects encrypted/multi-disk/unsafe paths; 16 MiB cumulative bomb cap)"
  sfn "utf8/valid?" " str-or-bytes) -> bool (strict RFC 3629 UTF-8 validation; rejects overlongs, surrogates U+D800..U+DFFF, >U+10FFFF; byte 0 U+0000 is valid in byte-list inputs)"
  sfn "utf8/len" " str) -> int Unicode scalar value count (errors on invalid UTF-8)"
  sfn "utf8/chars" " str) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)"
  sfn "utf8/slice" " str start [end]) -> codepoint-indexed UTF-8 slice (supports negative indices clamped to bounds; errors on invalid UTF-8)"
  sfn "utf8/codepoints" " str) -> list of Unicode scalar value ints (errors on invalid UTF-8)"
  sfn "utf8/from-codepoints" " int-list) -> UTF-8 str (encodes scalar values 1..0x10FFFF; rejects NUL 0, surrogates, >0x10FFFF)"
  sfn "toml/parse" " text) -> map (pure-core TOML 1.0 parser: strict UTF-8, bare/quoted/dotted keys, [table], [[array]], basic/literal/multiline strings, hex/oct/bin/dec ints, bools, floats & RFC 3339 datetimes as str, arrays, closed inline tables; <=4 MiB, depth <=64)"
  sfn "toml/encode" " map) -> canonical TOML 1.0 str (sorted keys, scalars before [table]/[[array]]; strings incl parsed floats/datetimes emit as quoted TOML strings; rejects nil/fn values, depth <=64)"
  sfn "xml/parse" " text) -> Hiccup (tag attrs-map child...) symmetric with svg/render (strict UTF-8; attrs-map always {} when empty; strips comments/PIs/DOCTYPE; merges adjacent text/CDATA/entities; preserves whitespace text; rejects NUL/surrogates/mismatched tags; <=4 MiB, depth <=128)"
  sfn "cc/compile" " c-src [opts]) -> static executable byte list 0..255 (pure-core zero-dependency Stage-0 C0 compiler; \"c99\" true with \"target\" \"wasm32\" selects the built-in Stage-2 compiler for a C99 subset in the C and shimu.wasm runtimes; targets: \"linux-x86_64\" static W^X ELF64, \"linux-arm64\" static W^X AArch64 ELF64, \"macos-arm64\" PIE Apple Silicon Mach-O 64 with pure-core SHA-256 ad-hoc LC_CODE_SIGNATURE, \"windows-x86_64\" standalone PE32+ .exe importing kernel32.dll, \"wasm32\" WebAssembly 1.0 + WASI Preview 1 .wasm, or a zero-import reactor .wasm with \"c99\" true and \"preamble\" false — zero gcc, zero Xcode, zero Visual Studio, zero Emscripten; opts: {\"target\" \"linux-x86_64\"|\"linux-arm64\"|\"macos-arm64\"|\"windows-x86_64\"|\"wasm32\" \"preamble\" bool def true \"c99\" bool def false \"long64\" bool def false (64-bit long for c99) \"defines\" map-of-ident-to-str}; an unknown option is an error; <=512 KiB src, <=4 MiB output)"
  sfn "cc/recon" " [opts]) -> {os,arch,ready,best,candidates,stage0,anomalies,hints} (in-process C99 compiler expert discovery across host PATH, platform toolchains, and ext/ cache; skips macOS CLT stubs and headerless Linux ext-tcc; respects --deny c-compiler/exec/fs-read; opts: {\"compiler\" str \"scan_all\" bool \"no_cache\" bool})"
  sfn "str/slugify" " s) -> lowercase ASCII hyphen-slug"
  sfn "str/snake-case" " s) -> ASCII snake_case str (splits separators & camelCase/acronyms)"
  sfn "str/kebab-case" " s) -> ASCII kebab-case str (splits separators & camelCase/acronyms)"
  sfn "str/camel-case" " s) -> ASCII camelCase str (splits separators & camelCase/acronyms)"
  sfn "str/pascal-case" " s) -> ASCII PascalCase str (splits separators & camelCase/acronyms)"
  sfn "str/indent" " s prefix) -> prefix every line in s"
  sfn "str/dedent" " s) -> strip common leading spaces/tabs"
  sfn "str/wrap" " s width) -> word-wrap paragraphs to width"
  sfn "str/shell-quote" " s) -> POSIX single-quoted shell-safe str"
  sfn "str/shell-split" " s) -> list of shlex-tokenized argv strs (quotes, \\ escapes; errors on unclosed quote/trailing \\)"
  sfn "str/html-escape" " s) -> HTML-escaped str (& < > \" ')"
  sfn "str/html-unescape" " s) -> HTML-unescaped str (&amp; &lt; &gt; &quot; &apos; &#N; &#xH;/&#XH;; leaves unknown/NUL/surrogate/OOB literal)"
  sfn "str/escape-regex" " s) -> str escaping POSIX ERE metacharacters .^\$*+?()[]{}|\\"
  sfn "str/common-prefix" " xs) -> longest common byte prefix str of string list (\"\" if empty)"
  sfn "str/common-suffix" " xs) -> longest common byte suffix str of string list (\"\" if empty)"
  sfn "str/distance" " a b) -> Levenshtein edit distance int (bytes)"
  sfn "str/count" " s sub) -> non-overlapping occurrence count int"
  sfn "str/const-eq?" " a b) -> constant-time byte equality bool"
  sfn "table/format" " headers rows) -> aligned Markdown table str (escapes | and newlines)"
  sfn "list/slice" " xs start [end]) -> sub-list ([start, end) exclusive end, neg idx ok)"
  sfn "list/frequencies" " xs) -> map of (to-str el) -> count"
  sfn "list/frequencies-by" " f xs) -> map of (to-str (f el)) -> count"
  sfn "list/interleave" " xs ys) -> interleaved list (x0 y0 x1 y1 ...) up to shorter list"
  sfn "list/min-by" " f xs) -> element minimizing (f el), or nil"
  sfn "list/max-by" " f xs) -> element maximizing (f el), or nil"
  sfn "list/window" " xs n) -> list of sliding windows of length n (n > 0)"
  sfn "list/transpose" " rows) -> transposed list of lists (truncates to shortest row)"
  sfn "zip-map" " keys vals) -> map pairing (to-str k) -> v"
  sfn "set/union" " a b) -> deduplicated union list preserving order"
  sfn "set/intersect" " a b) -> deduplicated intersection list preserving order"
  sfn "set/diff" " a b) -> deduplicated elements of a not in b"
  sfn "set/subset?" " a b) -> bool (true if every element of list a occurs in list b)"
  sfn "set/sym-diff" " a b) -> deduplicated symmetric difference ((a\\b) union (b\\a))"
  sfn "set/disjoint?" " a b) -> bool (true if lists a and b share no equal element)"
  sfn "graph/topo-sort" " adj-map) -> topo order list (edge u->[v] puts u before v, lex tie-break, auto-includes target-only nodes; errors on cycle)"
  sfn "map/invert" " m) -> new map swapping (to-str v) -> k"
  sfn "math/abs" " n) -> int (errors on INT64_MIN overflow)"
  sfn "math/sign" " n) -> -1, 0, or 1"
  sfn "math/isqrt" " n) -> exact floor(sqrt(n)) int for n >= 0"
  sfn "math/log2" " n) -> exact floor(log2(n)) int for n > 0"
  sfn "math/clamp" " n lo hi) -> int clamped to [lo, hi]"
  sfn "math/pow" " base exp) -> int (exp >= 0)"
  sfn "math/gcd" " a b) -> non-negative int GCD (errors on INT64_MIN overflow)"
  sfn "math/lcm" " a b) -> non-negative int LCM (errors on overflow)"
  sfn "math/factorial" " n) -> exact int n! for n in 0..20 (errors on <0 or overflow)"
  sfn "math/comb" " n k) -> exact binomial coefficient C(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)"
  sfn "math/perm" " n k) -> exact k-permutations P(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)"
  sfn "math/stats" " xs) -> {count,sum,min,max,mean,median} (all ints) for non-empty int list"
  sfn "time/format-iso" " epoch) -> UTC ISO-8601 YYYY-MM-DDTHH:MM:SSZ"
  sfn "time/parse-iso" " iso-str) -> UTC unix epoch int"
  sfn "time/now-iso" ") -> current UTC ISO-8601 str"
  sfn "time/parts" " epoch) -> {year,month,day,hour,min,sec,wday,yday} UTC map (0001..9999; wday 0=Sun..6=Sat, yday 1..366)"
  sfn "time/make-utc" " y m d [H M S]) -> UTC unix epoch int (3 or 6 args, strict Gregorian 0001..9999)"
  sfn "cron/match?" " expr epoch) -> bool (5-field UTC cron min hr dom mon dow; *, n, a-b, /step, lists; Sun=0|7, Vixie DOM/DOW OR)"
  sfn "semver/parse" " s) -> {major,minor,patch,pre,build} (SemVer 2.0.0)"
  sfn "semver/valid?" " s) -> bool (true iff valid SemVer 2.0.0)"
  sfn "semver/compare" " a b) -> -1|0|1 (SemVer 2.0.0 precedence)"
  sfn "semver/satisfies?" " ver range) -> bool (SemVer 2.0.0 range: || OR, space AND; ops * = != < <= > >= ^ ~ attached)"
  sfn "rand/seed" " n) -> nil (seeds deterministic SplitMix64 PRNG)"
  sfn "rand/int" " [lo] hi) -> int in [lo, hi) (default lo=0)"
  sfn "uuid/v4" ") -> RFC 4122 v4 UUID str"
  sfn "uuid/valid?" " s) -> bool (strict 36-char case-insensitive hex UUID 8-4-4-4-12 check)"
  sfn "uuid/v5" " ns name) -> deterministic RFC 4122 v5 SHA-1 UUID str (ns: UUID str or \"dns\"|\"url\"|\"oid\"|\"x500\")"
  sfn "md/blocks" " md-str) -> list of fenced shimu code strings"
  sfn "json/encode" " val [pretty?]) -> json-str (preserves map key order; errors on fn/macro)"
  sfn "json/parse" " json-str) -> val"
  sfn "json/valid?" " json-str) -> bool (true iff json-str parses as valid JSON)"
  sfn "json/ptr" " val ptr [default]) -> val (RFC 6901 JSON Pointer)"
  sfn "json/merge-patch" " target patch) -> RFC 7396 merged value"
  sfn "jsonl/parse" " text) -> list of parsed JSON values per line"
  sfn "jsonl/encode" " xs) -> newline-delimited compact JSON str"
  sfn "csv/parse" " text [delim]) -> list of rows (RFC 4180)"
  sfn "csv/encode" " rows [delim]) -> RFC 4180 CSV str"
  sfn "ini/parse" " text) -> map of section -> map of key -> str (top-level \"\"; strips outer quotes; keeps empty [sec])"
  sfn "ini/encode" " m) -> INI str (coerces vals via to-str; auto-quotes edge spaces/quotes; no trailing newline)"
  sfn "dotenv/parse" " text) -> map of KEY->VAL from single-line .env text (export, quotes, escapes, # comments)"
  sfn "dotenv/encode" " m) -> .env str (coerces vals via to-str; auto-quotes specials/newlines; no trailing newline)"
  sfn "hex/encode" " s) -> lowercase hex str"
  sfn "hex/decode" " hex) -> str (errors on odd/invalid/NUL)"
  sfn "hex/encode-bytes" " bytes) -> lowercase hex str (0..255)"
  sfn "hex/decode-bytes" " hex) -> list of ints 0..255"
  sfn "b32/encode-bytes" " bytes) -> uppercase RFC 4648 Base32 str (0..255)"
  sfn "b32/decode-bytes" " b32) -> list of ints 0..255 (case-insensitive, padded/unpadded)"
  sfn "bytes/pack-be" " n width) -> big-endian list of width (1..8) low two's-complement bytes 0..255"
  sfn "bytes/unpack-be" " bytes) -> int unpacked big-endian from 1..8 bytes (1..7B unsigned, 8B signed)"
  sfn "bytes/pack-le" " n width) -> little-endian list of width (1..8) low two's-complement bytes 0..255"
  sfn "bytes/unpack-le" " bytes) -> int unpacked little-endian from 1..8 bytes (1..7B unsigned, 8B signed)"
  sfn "bytes/xor" " data key) -> byte list XORing data with repeating non-empty key (0..255)"
  sfn "bytes/index-of" " data needle [start]) -> 0-based byte index or -1 (0..255, NUL-safe; start<0 -> 0)"
  sfn "bytes/starts-with?" " data pfx) -> bool (0..255, NUL-safe)"
  sfn "bytes/ends-with?" " data sfx) -> bool (0..255, NUL-safe)"
  sfn "bytes/const-eq?" " a b) -> bool (constant-time equality on byte lists 0..255; NUL-safe)"
  sfn "url/encode" " s) -> RFC 3986 percent-encoded str"
  sfn "url/decode" " s) -> decoded str (errors on bad escape/NUL)"
  sfn "url/parse" " url) -> {scheme,userinfo,host,port,path,query,fragment,params}"
  sfn "url/query-encode" " m) -> sorted RFC 3986 query string"
  sfn "url/query-parse" " qs) -> map of decoded k -> v (optional leading '?', + as space, last wins)"
  sfn "jwt/decode" " token) -> {header:map,payload:map,signature:str} (decode-only; pair with hash/hmac-sha256 to verify)"
  sfn "hash/crc32" " s) -> 8-char IEEE CRC-32 lowercase hex"
  sfn "hash/crc32-bytes" " bytes) -> 8-char IEEE CRC-32 lowercase hex (0..255, NUL-safe)"
  sfn "hash/adler32-bytes" " bytes) -> 8-char RFC 1950 Adler-32 lowercase hex (0..255, NUL-safe)"
  sfn "hash/fnv1a" " s) -> 16-char 64-bit FNV-1a lowercase hex"
  sfn "net/cidr-contains?" " cidr ip) -> bool (strict IPv4 CIDR; masks host bits; errors on invalid)"
  sfn "net/cidr-info" " cidr) -> {network:str,broadcast:str,mask:str,prefix:int,count:int} (strict IPv4; masks host bits)"
  sfn "net/cidr-overlap?" " cidr1 cidr2) -> bool (true if two strict IPv4 CIDRs share any address)"
  sfn "net/cidr-subnets" " cidr new-pfx) -> list of canonical child CIDR strs (masks host bits, new-pfx in pfx..32, max 1024)"
  sfn "net/ip-to-int" " ip) -> int 0..4294967295 (strict IPv4, no leading zeros)"
  sfn "net/int-to-ip" " n) -> dotted IPv4 str for int 0..4294967295"
  sfn "net/ip-valid?" " s) -> bool (strict dotted IPv4 check, no leading zeros)"
  sfn "diff/lines" " a b) -> list of {\"op\" \"eq\"|\"del\"|\"ins\" \"line\" str}"
  sfn "print" " x...) -> nil (space-joins args)"
  sfn "println" " x...) -> nil (space-joins args + newline)"
  sfn "eprint" " x...) -> nil (space-joins args to stderr without newline)"
  sfn "eprintln" " x...) -> nil (space-joins args + newline to stderr)"
  sfn "dbg" " val [label]) -> prints repr to stderr and returns val"
  sfn "assert" " cond [msg]) -> true or raises assertion error"
  sfn "assert-eq" " got want [msg]) -> true or raises assertion error"
  sfn "io/read-stdin" ") -> str"
  sfn "error" " msg) -> raises catchable error"
  sfn "parse" " src) -> list-of-forms"
  sfn "eval" " form) -> val"
  sfn "macroexpand" " form) -> expanded AST form"
  sfn "gensym" " [prefix]) -> unique sym (for hygienic macros; default prefix \"G\")"
  sfn "self/emit-c" ") -> c99-source-str"
  sfn "sys/args" ") -> list of CLI script args (index 0 is first arg, excludes script path)"
  sfn "sys/script-path" ") -> canonical realpath str of current script/module or nil"
  sfn "sys/script-dir" ") -> parent directory str of current script/module or nil"
  sfn "sys/main?" ") -> bool (true if top-level entrypoint, false inside load/import)"
  sfn "sys/home" ") -> interpreter home directory str (zero env vars; <exe-dir> or ../share/shimu)"
  sfn "sys/runtime" ") -> \"sh\"|\"c\""
  sfn "host/call" " port cmd [arg]) -> val (invoke host-mounted device port; fails closed if unmounted)"
  sfn "sys/shell" ") -> str"
  sfn "sys/os" ") -> \"linux\"|\"macos\"|\"windows\"|\"bsd\"|\"unknown\""
  sfn "sys/arch" ") -> \"x86_64\"|\"arm64\"|\"arm\"|\"x86\"|\"riscv64\"|\"ppc64le\"|\"s390x\"|\"unknown\""
  sfn "sys/cwd" ") -> str"
  sfn "sys/time" ") -> int (unix epoch seconds)"
  sfn "sys/pid" ") -> int (process id)"
  sfn "sys/sleep" " ms) -> nil (sleep integer milliseconds)"
  sfn "sys/trap" " sig handler) -> true (sig: \"INT\"|\"TERM\"|\"HUP\"|\"USR1\"|\"USR2\"; handler: (fn (sig))|nil|\"default\"|\"ignore\"; safe synchronous delivery; sys/sleep wakes to run trap then resumes if handler returns)"
  sfn "sys/exit" " [code]) -> exits process with code"
  sfn "sys/version" ") -> str"
  sfn "sys/caps" ") -> map"
  sfn "sys/cap?" " name) -> bool"
  sfn "sys/api" ") -> map"
  sfn "sys/spec" ") -> map"
  sfn "mcp/serve" " tools [{\"name\" str \"version\" str}]) -> {handled} (pure-core JSON-RPC 2.0 MCP stdio server; tools:{name:{\"description\" str \"schema\" map \"annotations\" map \"handler\" (fn (args) -> str|json)}}; errors->isError:true; handled counts valid msgs incl notifications)"
  sfn "ipc/available?" ") -> bool (true iff started with valid --ipc-fds and not closed; never errors)"
  sfn "ipc/write" " data [timeout-ms]) -> true (write str to parent IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms)"
  sfn "ipc/read-line" " [timeout-ms]) -> str|nil (reads line from parent IPC pipe stripping \\n/\\r\\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap)"
  sfn "ipc/close" ") -> true (close child IPC pipe fds and set ipc/available? to false; idempotent)"
  sfn "gfx/backends" ") -> {wayland,x11,cocoa,win32,web,tty,browser,headless,default} map of display backends on this host"
  sfn "gfx/fb" " width height [color]) -> {id,w,h} RGBA software framebuffer handle (color: 0xRRGGBB/0xRRGGBBAA int, \"#RGB\"/\"#RRGGBB\"/\"#RRGGBBAA\", or named)"
  sfn "gfx/fb-free" " fb) -> true (frees framebuffer handle; idempotent)"
  sfn "gfx/clear" " fb color) -> fb (fills framebuffer with color)"
  sfn "gfx/pixel" " fb x y color) -> fb (alpha-blended clipped pixel set)"
  sfn "gfx/get-pixel" " fb x y) -> int (packed 0xRRGGBBAA pixel or 0 if out of bounds)"
  sfn "gfx/rect" " fb x y w h color [fill?]) -> fb (filled default true or 1px outline rectangle)"
  sfn "gfx/line" " fb x0 y0 x1 y1 color [thickness]) -> fb (Bresenham line)"
  sfn "gfx/circle" " fb cx cy r color [fill?]) -> fb (filled default true or outline circle)"
  sfn "gfx/ellipse" " fb cx cy rx ry color [fill?]) -> fb (filled default true or outline ellipse)"
  sfn "gfx/poly" " fb points color [fill?]) -> fb (scanline-filled or outlined polygon from ((x y)...))"
  sfn "gfx/text" " fb x y text color [scale [font]]) -> fb (crisp built-in bitmap fonts: \"8x8\" default, \"5x7\" compact, \"sans\" proportional workstation, \"8x16\" IBM VGA; scale 1..16)"
  sfn "gfx/text-size" " text [scale [font]]) -> {\"w\" int \"h\" int} (exact pixel bounds for built-in bitmap fonts \"8x8\"|\"5x7\"|\"sans\"|\"8x16\")"
  sfn "gfx/blit" " dst src dx dy [{\"sx\" int \"sy\" int \"sw\" int \"sh\" int \"scale\" int}]) -> dst (alpha-blended scaled blit)"
  sfn "gfx/blit-indexed" " fb pixels-or-path [palette]) -> fb (fast 256-color indexed VGA/SVGA palette blit from byte list or raw file path [cap: fs-read]; palette is 256 colors, 768 RGB bytes, or nil when data appends 768 RGB bytes)"
  sfn "gfx/blit-rgb" " fb bytes-or-path) -> fb (fast true-color 24-bit RGB blit from W*H*3 byte-list or raw RGB24 file path)"
  sfn "gfx/to-bmp" " fb) -> byte-list (uncompressed 24-bit BMP)"
  sfn "gfx/to-ppm" " fb) -> byte-list (binary P6 PPM)"
  sfn "gfx/to-ansi" " fb [{\"max_w\" int \"max_h\" int}]) -> str (24-bit ANSI truecolor half-block render)"

}

build_spec_map() {
  mkm; _sm=$RET
  spec_put "$_sm" "name" "shimu"
  spec_put "$_sm" "version" "$SHIMU_VERSION"
  spec_put "$_sm" "runtime" "sh"
  spec_put "$_sm" "shell" "$CAP_SHELL"
  spec_put "$_sm" "os" "$CAP_OS"
  spec_put "$_sm" "syntax" "S-expressions: (fn arg ...); ';' line comments and leading '#!' shebang skipped; builtins are first-class values; literals: nil true false int (-?[0-9]+ or -?0x[0-9a-fA-F]+) \"str\" (strict escapes \\n \\t \\r \\\" \\\\ \\xHH \\uXXXX) 'quoted \`quasiquoted ,unquoted ,@spliced; maps use (map k v ...) (no {...} literal); only false and nil are falsy; collections are immutable; str/len and str/slice operate on bytes while str/chars iterates UTF-8 codepoints; = < <= > >= accept 2+ args (< <= > >= work on int or str); and/or return operand values; try/catch binds error message str; json/parse decodes integers as int and non-integer numbers as str; --md runs fenced shimu blocks sequentially in one shared env; --json emits {ok,runtime,value|error,[stdout],[line],[file],[trace]} (--check --json yields value:{ok,forms}); builtin crypto-hash/base64 stay on under --allow unless listed in --deny; --fs-root <dir> jails host paths (rel paths use cwd; pair with --deny exec); --trace-effects <file|-> appends permitted host calls as {\"fn\",\"cap\",\"target\"} JSONL."

  mkm; _sf=$RET
  sfs "quote" " x) | 'x -> unevaluated datum"
  sfs "quasiquote" " x) | \`x -> template with ,unquote and ,@unquote-splicing"
  sfs "def" " sym expr) -> bind in current scope"
  sfs "set!" " sym expr) -> mutate existing lexical binding"
  sfs "let" " ((k v) ...) body...) -> sequential lexical bindings"
  sfs "if" " cond then [else]) -> branch"
  sfs "if-let" " (sym expr) then [else]) -> bind sym if expr truthy, else eval else"
  sfs "when" " cond body...) -> eval body if cond truthy, else nil"
  sfs "when-let" " (sym expr) body...) -> bind sym and eval body if expr truthy, else nil"
  sfs "unless" " cond body...) -> eval body if cond falsy, else nil"
  sfs "cond" " (test expr)... [(else expr)]) -> multi-branch conditional"
  sfs "case" " expr (datum body...)... [(else body...)]) -> matches expr against unevaluated single-datum clauses"
  sfs "do" " e1 e2 ...) -> sequence, returns last"
  sfs "while" " cond body...) -> loop while cond is truthy"
  sfs "for" " (sym seq) body...) -> iterate list with fresh binding per iteration"
  sfs "loop" " ((k v) ...) body...) -> constant-stack tail-recursive loop with (recur ...)"
  sfs "recur" " next...) -> rebind enclosing loop or fn/defn params and jump to start"
  sfs "break" " [val]) -> exit enclosing while/for/loop with val (default nil)"
  sfs "continue" ") -> skip to next iteration of enclosing while/for"
  sfs "return" " [val]) -> return val (default nil) from enclosing fn/defn"
  sfs "defined?" " sym) -> bool (true if sym is bound in lexical scope)"
  sfs "and" " e1 ...) -> short-circuit AND, returns first falsy or last operand"
  sfs "or" " e1 ...) -> short-circuit OR, returns first truthy or last operand"
  sfs "->" " x step...) -> thread x as first arg through steps"
  sfs "->>" " x step...) -> thread x as last arg through steps"
  sfs "fn" " (p1 ... [& rest]) body...) -> lexical closure"
  sfs "defn" " name (params... [& rest]) body...) -> define function"
  sfs "defmacro" " name (params... [& rest]) body...) -> define AST macro"
  sfs "try" " expr [(catch err-sym handler...)] [(finally cleanup...)]) -> catch runtime errors and/or guarantee cleanup"
  mput "$_sm" "special_forms" "$_sf"

  mkm; _sb=$RET
  if [ "$SANDBOX_HAS_ALLOW" -eq 1 ]; then
    spec_put "$_sb" "allow" "$SANDBOX_ALLOW_RAW"
  else
    mput "$_sb" "allow" "$V_NIL"
  fi
  if [ -n "$SANDBOX_DENY_RAW" ]; then
    spec_put "$_sb" "deny" "$SANDBOX_DENY_RAW"
  else
    mput "$_sb" "deny" "$V_NIL"
  fi
  if [ -n "$SANDBOX_FS_ROOT" ]; then
    spec_put "$_sb" "fs_root" "$SANDBOX_FS_ROOT"
  else
    mput "$_sb" "fs_root" "$V_NIL"
  fi
  mput "$_sm" "sandbox" "$_sb"

  build_caps_map
  mput "$_sm" "caps" "$RET"

  mkm; _fn=$RET
  _SFN_MODE=spec; emit_core_specs

  if cap_effective "env"; then
    _sc="env"
    sfnc "env/get" " name [default]) -> str|nil"
    sfnc "env/all" ") -> map of all inherited environment variables"
  fi
  if cap_effective "fs-read"; then
    _sc="fs-read"
    sfnc "fs/exists?" " path) -> bool"
    sfnc "fs/dir?" " path) -> bool"
    sfnc "fs/file?" " path) -> bool"
    sfnc "fs/symlink?" " path) -> bool (true if path is a symlink, even if broken)"
    sfnc "fs/realpath" " path) -> canonical resolved absolute path str"
    sfnc "fs/readlink" " path) -> raw symlink target str (does not follow)"
    sfnc "fs/stat" " path) -> {exists,type,size,mtime,mode,uid,gid,links} (follows symlinks; type:\"file\"|\"dir\"|\"other\"|nil, mode:int 0..4095|nil)"
    sfnc "fs/read" " path) -> str"
    sfnc "fs/read-bytes" " path [offset [max-len]]) -> list of ints 0..255 (NUL-safe; optional byte offset & max length)"
    sfnc "load" " path) -> evals file in current env"
    sfnc "import" " path [prefix]) -> cached module map; ./.. = script-dir, bare = sys/home, / = abs (zero fallbacks); optional prefix binds into scope"
    sfnc "sys/which" " cmd) -> executable path str or nil"
    sfnc "cmd/resolve" " name) -> {name,path,origin} map or nil (base/cmd > ext/cmd > ~/.shimu/cmd)"
    sfnc "cmd/list" ") -> sorted list of {name,path,origin,desc} installed commands"
    sfnc "fs/watch" " path {\"interval_ms\" int \"timeout_ms\" int \"max_events\" int \"recursive\" bool \"on_ready\" (fn ())} (fn ({kind,path}) -> bool|any)) -> {events,polls} (kind: \"created\"|\"modified\"|\"deleted\", path: rel/basename; defaults: 100ms [20..60000], 5000ms [0..3600000], max 0, recursive false; return false to stop; --fs-root jailed)"
    if cap_effective "fs-rich"; then
      _sc="fs-read"
      sfnc "fs/list" " dir) -> sorted list of basenames (incl dotfiles, excl . ..)"
      sfnc "fs/walk" " dir [{\"max_depth\" int \"files_only\" bool \"glob\" str}]) -> sorted dir-prefixed paths"
      sfnc "fs/glob" " pat [dir]) -> sorted matching paths"
    fi
  fi
  if cap_effective "fs-write"; then
    _sc="fs-write"
    sfnc "fs/write" " path content) -> true"
    sfnc "fs/write-bytes" " path byte-list) -> true (0..255, NUL-safe)"
    sfnc "fs/append" " path content) -> true"
    sfnc "fs/mktemp" " [prefix] [is-dir?]) -> unique temp path"
    sfnc "fs/chmod" " path mode) -> true (mode: int 0..4095 or octal str like \"0755\")"
    sfnc "fs/symlink" " target linkpath) -> true (creates symlink; jailed under --fs-root)"
    sfnc "fs/touch" " path [mtime]) -> true (create if absent or update mtime epoch)"
    sfnc "fs/with-lock" " path fn [timeout-ms]) -> result of (fn) under atomic lockdir (default 5000ms)"
    sfnc "self/bootstrap" " [path [opts]]) -> {ok,path,sysroot,stage1_path,stage1_include,bytes,target,compiler,runtime,gen1_bytes,gen1_sha256,gen2_bytes,gen2_sha256,gen3_bytes,gen3_sha256,s1_fixpoint,s2_gen1_bytes,s2_gen1_sha256,s2_gen2_bytes,s2_gen2_sha256,s2_gen3_bytes,s2_gen3_sha256,s2_fixpoint,fixpoint,smoke_out,verified,elapsed_ms} (zero-GCC Stage-0 -> Stage-1 C89 -> Stage-2 C99-subset compiler on a linux-x86_64 host with exec: bit-exact fixpoint of Stage-1 and Stage-2 + C99 smoke test + C99 sysroot; a different host gets only the linux-x86_64 Stage-1 compiler and verified false; opts: {\"verbose\" bool})"
    if cap_effective "fs-read"; then
      _sc="fs-read,fs-write"
      sfnc "fs/copy" " src dst) -> true (binary-safe file copy)"
      sfnc "self/bundle" " script out [{\"target\" \"c\"|\"sh\" \"allow\" str \"deny\" str \"fs_root\" str \"md\" bool \"assets\" map}]) -> {ok,path,target,compiler} (default target \"c\" also needs c-compiler; \"sh\" requires --pure-sh; assets:{name:path|bytes})"
      sfnc "cc/build" " opts) -> out-path-str (unified in-process C build frontend: default C99 mode uses compiler expert across GCC/Clang/TCC/Zig-CC/MSVC with recursive-#include atomic cache and also needs c-compiler+exec; a \"target\" that is not the host uses the embedded Stage-2 C99-subset compiler; \"stage0\" true compiles single C0 file zero-GCC with fs-read+fs-write only; opts: {\"srcs\" list-or-str \"src\" str \"out\" str \"cache\" str \"cache_dir\" str \"watch_files\" list \"include_dirs\" list \"lib_dirs\" list \"libs\" list \"defines\" list-or-map \"flags\" list \"std\" str \"opt\" str \"compile_only\" bool \"shared\" bool \"compiler\" str \"fallback_lib\" str \"no_ftlc\" bool \"stage0\" bool \"stage1\" bool \"stage2\" bool \"target\" str \"preamble\" bool \"reactor\" bool \"long64\" bool \"static\" bool})"
    fi
    if cap_effective "fs-rich"; then
      _sc="fs-write"
      sfnc "fs/write-atomic" " path content [mode]) -> true (write temp + optional mode int/octal-str before write + atomic rename)"
      sfnc "fs/write-bytes-atomic" " path byte-list [mode]) -> true (NUL-safe binary write temp + optional mode + atomic rename)"
      sfnc "fs/mkdir" " dir) -> true (mkdir -p)"
      sfnc "fs/mv" " src dst) -> true (atomic rename/move)"
      sfnc "fs/rm" " path) -> true (recursive rm -rf, idempotent)"
    fi
  fi
  if cap_effective "exec"; then
    _sc="exec"
    sfnc "sh/exec" " cmd) -> {code,out}"
    sfnc "proc/run" " argv [{\"stdin\" str \"stdin_bytes\" bytes \"cwd\" str \"env\" map \"timeout_ms\" int \"inherit_tty\" bool}]) -> {code,out,err} (env merges onto inherited env; inherit_tty passes parent stdio directly)"
    sfnc "proc/parallel" " jobs [{\"max_jobs\" int \"timeout_ms\" int}]) -> list of {code,out,err,timed_out} (<=256 jobs; item: argv list or {argv,stdin,cwd,env,timeout_ms}; max_jobs 1..64 def 4; timeout_ms 1..300000)"
    sfnc "proc/spawn" " argv [{\"cwd\" str \"env\" map \"stderr\" \"null\"|\"merge\" \"inherit_tty\" bool \"ipc\" bool}]) -> {id,pid,[ipc_fds]} (interactive child handle; default stderr:\"null\"; inherit_tty inherits parent stdio and forbids stderr; ipc adds child fds (3 4); max 32 open handles)"
    sfnc "proc/write" " handle data [timeout-ms]) -> true (write str to spawned child stdin; optional timeout 1..300000ms)"
    sfnc "proc/close-stdin" " handle) -> true (close spawned child stdin; idempotent)"
    sfnc "proc/read-line" " handle [timeout-ms]) -> str|nil (reads line stripping \\n/\\r\\n; nil on EOF; errors on timeout [1..300000 def 5000ms] or >4 MiB line)"
    sfnc "proc/ipc-write" " handle data [timeout-ms]) -> true (write str to spawned child IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms)"
    sfnc "proc/ipc-read-line" " handle [timeout-ms]) -> str|nil (reads line from spawned child IPC pipe stripping \\n/\\r\\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap)"
    sfnc "proc/ipc-close" " handle) -> true (half-close parent write end of spawned child IPC pipe; idempotent)"
    sfnc "proc/wait" " handle [timeout-ms]) -> {code,timed_out} (wait/reap spawned child; timeout_ms 0=wait; frees handle when reaped)"
    sfnc "proc/kill" " handle [sig]) -> true (send TERM|KILL|INT|HUP|USR1|USR2 to spawned child; default TERM)"
    if cap_effective "fs-write"; then
      _sc="exec,fs-write"
      sfnc "cc/exec" " c-src [opts]) -> {code,out,err,elf_bytes:int} (compiles via zero-dep Stage-0 cc/compile and executes natively on matching host linux-x86_64/linux-arm64/macos-arm64/windows-x86_64 without host C compiler, Xcode, or Visual Studio; caps: exec,fs-write; opts: {\"args\" list-of-str \"stdin\" str \"stdin_bytes\" bytes \"cwd\" str \"env\" map \"timeout_ms\" int \"preamble\" bool def true \"defines\" map \"target\" \"linux-x86_64\"|\"linux-arm64\"|\"macos-arm64\"|\"windows-x86_64\"}; an unknown option is an error)"
    fi
  fi
  if cap_effective "c-compiler" && cap_effective "fs-write"; then
    _sc="c-compiler,fs-write"
    sfnc "self/compile" " [path]) -> {ok,path,compiler,runtime,verified} (writes <path>.id)"
    sfnc "self/install" " [path]) -> {ok,path,compiler,runtime,verified}"
    if cap_effective "exec"; then
      _sc="c-compiler,exec,fs-write"
      sfnc "c/run" " c-src [{\"args\" list \"cflags\" list \"stdin\" str \"cwd\" str \"env\" map \"timeout_ms\" int}]) -> {code,out,err,cached} (default cflags:(\"-O2\"); cached in \$TMPDIR/shimu_ccache; errors on compile/timeout)"
    fi
  fi
  if cap_effective "math-float"; then
    _sc="math-float"
    sfnc "math/eval" " expr) -> str"
  fi
  if cap_effective "json-query"; then
    _sc="json-query"
    sfnc "json/query" " json-str query) -> str"
  fi
  if cap_effective "regex"; then
    _sc="regex"
    sfnc "re/match?" " pat text) -> bool (byte-oriented POSIX ERE, dotall; errors on invalid regex)"
    sfnc "re/replace" " pat repl text) -> str (byte-oriented POSIX ERE, literal repl; errors on invalid regex)"
    sfnc "re/find-all" " pat text) -> list of non-overlapping matches (byte-oriented POSIX ERE; errors on invalid regex)"
  fi
  if ! cap_explicitly_denied "crypto-hash"; then
    _sc="crypto-hash"
    sfnc "hash/sha1" " text) -> 40-char SHA-1 hex (builtin; disable via --deny crypto-hash)"
    sfnc "hash/sha1-bytes" " bytes) -> 40-char SHA-1 hex (builtin, 0..255, NUL-safe)"
    sfnc "hash/hmac-sha1" " key msg) -> 40-char HMAC-SHA1 hex (builtin; disable via --deny crypto-hash)"
    sfnc "hash/hmac-sha1-bytes" " key-bytes msg-bytes) -> 40-char HMAC-SHA1 hex (builtin, 0..255, NUL-safe)"
    sfnc "hash/sha256" " text) -> 64-char SHA-256 hex (builtin; disable via --deny crypto-hash)"
    sfnc "hash/sha256-bytes" " bytes) -> 64-char SHA-256 hex (builtin, 0..255, NUL-safe)"
    sfnc "hash/hmac-sha256" " key msg) -> 64-char HMAC-SHA256 hex (builtin; disable via --deny crypto-hash)"
    sfnc "hash/hmac-sha256-bytes" " key-bytes msg-bytes) -> 64-char HMAC-SHA256 hex (builtin, 0..255, NUL-safe)"
    sfnc "hash/sha512" " text) -> 128-char SHA-512 hex (builtin; disable via --deny crypto-hash)"
    sfnc "hash/sha512-bytes" " bytes) -> 128-char SHA-512 hex (builtin, 0..255, NUL-safe)"
    sfnc "hash/hmac-sha512" " key msg) -> 128-char HMAC-SHA512 hex (builtin; disable via --deny crypto-hash)"
    sfnc "crypto/hkdf-sha256" " ikm-bytes salt-bytes info-bytes len) -> list of len derived key bytes 0..255 (all inputs byte lists 0..255; RFC 5869; len: 0..8160)"
    sfnc "crypto/pbkdf2-sha256" " pass-bytes salt-bytes iters len) -> list of len derived key bytes 0..255 (RFC 2898 PBKDF2-HMAC-SHA256; iters 1..1000000, len 0..8160)"
  fi
  if cap_effective "http"; then
    _sc="http"
    sfnc "http/get" " url) -> str"
    sfnc "http/post" " url body [content-type]) -> str"
    sfnc "http/req" " {\"url\" str \"method\" str \"headers\" map \"body\" str \"timeout_ms\" int \"include_headers\" bool \"body_bytes\" bool \"out_file\" str}) -> {status,body} (follows <=10 http/https redirects; adds lowercased headers map with duplicates joined by \", \" when include_headers/body_bytes/out_file is set; body_bytes returns byte list <=16 MiB; out_file requires fs-write, is jailed under --fs-root, is mutually exclusive with body_bytes, and returns {status,headers,body:\"\",bytes})"
    sfnc "http/parallel" " reqs [{\"max_jobs\" int}]) -> list of {ok,status,body,error} (<=128 reqs; item: url str or http/req map incl. include_headers/body_bytes/out_file; adds headers/bytes when present and returns byte list body for body_bytes; max_jobs 1..32 def 4; error is nil when ok)"
    if cap_effective "fs-write"; then
      _sc="http,fs-write"
      sfnc "http/download" " url dest-path [{\"method\" str \"headers\" map \"body\" str \"timeout_ms\" int}]) -> {status,headers,bytes} (NUL-safe binary download; jailed under --fs-root)"
    fi
  fi
  if ! cap_explicitly_denied "base64"; then
    _sc="base64"
    sfnc "b64/encode" " text) -> str (builtin RFC 4648; disable via --deny base64)"
    sfnc "b64/decode" " b64) -> str (errors on invalid/NUL)"
    sfnc "b64/encode-bytes" " bytes) -> base64 str (0..255)"
    sfnc "b64/decode-bytes" " b64) -> list of ints 0..255"
    sfnc "b64/url-encode" " text) -> unpadded RFC 4648 base64url str (builtin)"
    sfnc "b64/url-decode" " b64u) -> decoded str (accepts padded/unpadded; errors on invalid/NUL)"
    sfnc "b64/url-encode-bytes" " bytes) -> unpadded RFC 4648 base64url str (0..255, NUL-safe)"
    sfnc "b64/url-decode-bytes" " b64u) -> list of ints 0..255 (NUL-safe)"
  fi
  if cap_effective "git"; then
    _sc="git"
    sfnc "git/status" " [dir]) -> str"
    sfnc "git/rev" " [dir]) -> str"
  fi
  if cap_effective "sys-info"; then
    _sc="sys-info"
    sfnc "sys/hostname" ") -> host name str"
    sfnc "sys/user" ") -> effective username str"
    sfnc "sys/uid" ") -> effective numeric UID int"
    sfnc "sys/cpu-count" ") -> online CPU count int (>= 1)"
    sfnc "sys/mem" ") -> {total,free,avail} host memory in bytes"
    sfnc "sys/disk" " [path]) -> {total,free,avail} filesystem space in bytes (default \".\"; jailed under --fs-root)"
  fi
  if cap_effective "desktop"; then
    _sc="desktop"
    sfnc "ui/clip-get" ") -> str (reads system clipboard)"
    sfnc "ui/clip-set" " text) -> true (writes system clipboard)"
    sfnc "ui/notify" " title [body]) -> true (sends desktop notification)"
    sfnc "ui/open" " target) -> true (opens http/https/mailto URI or --fs-root-jailed path in default desktop app)"
  fi
  if cap_effective "net"; then
    _sc="net"
    sfnc "net/dns" " host) -> sorted unique list of IP address strings"
    sfnc "net/port-open?" " host port [timeout-ms]) -> bool (default 2000ms; returns false on refused/timeout/DNS fail)"
    sfnc "net/tcp-req" " host port payload [timeout-ms]) -> str (send, half-close, read <=4 MiB; default 5000ms; errors on timeout/NUL)"
    sfnc "net/unix-req" " sock-path payload [timeout-ms]) -> str (AF_UNIX request <=4 MiB; jailed under --fs-root; default 5000ms)"
  fi
  if cap_effective "net-listen"; then
    _sc="net-listen"
    sfnc "http/serve" " {\"host\" str \"port\" int \"max_requests\" int \"timeout_ms\" int \"on_listen\" (fn ({host,port}))} (fn ({method,path,query,target,headers,body,remote}) -> str|{status,headers,body,stop})) -> {served,host,port} (defaults: 127.0.0.1, port 0, unlimited; lowercased req headers; 64KiB hdr/4MiB body cap)"
  fi
  if cap_effective "audio"; then
    _sc="audio"
    sfnc "audio/play" " wav-bytes [{\"async\" bool}]) -> true (plays RIFF/WAVE byte list <=16 MiB via host player pw-play/paplay/aplay/ffplay/afplay/powershell; async:true plays non-blocking and cleans up temp file on completion)"
    sfnc "audio/open" " [opts]) -> {id,rate,channels,backend} (opens real-time streaming 16-bit PCM output: Linux pipe, macOS CoreAudio dlopen, Windows winmm.dll, Browser WebAudio, or headless; opts: rate 8000..48000 def 22050, channels 1..2 def 1, backend auto|pipe|coreaudio|winmm|webaudio|headless)"
    sfnc "audio/write" " stream samples) -> int samples written (streams signed 16-bit PCM int list -32768..32767)"
    sfnc "audio/write-pcm" " stream bytes) -> int samples written (streams raw s16le byte list 0..255 of even length)"
    sfnc "audio/close" " stream) -> {samples,peak,backend} (flushes, closes stream, and returns sample count and peak amplitude 0..32768)"
  fi
  if cap_effective "gui"; then
    _sc="gui"
    sfnc "gfx/open" " width height [{\"title\" str \"backend\" \"auto\"|\"wayland\"|\"x11\"|\"cocoa\"|\"win32\"|\"web\"|\"tty\"|\"browser\"|\"headless\" \"scale\" 1..8 \"launch\" bool \"titlebar_h\" int>=0 \"close_right_w\" int>=0}]) -> {id,backend,w,h,scale,title,[url,port]}"
    sfnc "gfx/present" " win fb) -> true (uploads RGBA framebuffer to live window/display)"
    sfnc "gfx/poll-event" " win [timeout-ms]) -> event-map|nil (mouse/key/resize/close; default 0ms non-blocking, -1 block)"
    sfnc "gfx/push-event" " win event-map) -> true (injects normalized event into window queue)"
    sfnc "gfx/set-title" " win title) -> true (updates live window title)"
    sfnc "gfx/close" " win) -> true (closes window and releases display resources; idempotent)"
    sfnc "gfx/loop" " win fps step-fn) -> int frames (runs (step-fn frame-idx) paced to fps 1..240 until false/nil or window closes; uses requestAnimationFrame in Browser Studio)"
  fi

  mput "$_sm" "functions" "$_fn"
  RET=$_sm
}

build_spec_scoped_sh() {
  # build_spec_scoped_sh <mode: ""|"brief"|"ns"|"search"> <arg> -> RET=map_id
  _bs_mode=$1; _bs_arg=$2
  build_spec_map
  _bs_full=$RET
  [ -z "$_bs_mode" ] && { RET=$_bs_full; return 0; }
  mget "$_bs_full" "functions"; _bs_fns=$RET
  eval "_bs_fn_n=\$VM_${_bs_fns}"
  mkm; _bs_out=$RET
  spec_put "$_bs_out" "name" "shimu"
  spec_put "$_bs_out" "version" "$SHIMU_VERSION"
  spec_put "$_bs_out" "runtime" "sh"
  spec_put "$_bs_out" "os" "$CAP_OS"
  if [ "$_bs_mode" = "brief" ]; then
    if mget "$_bs_full" "sandbox"; then mput "$_bs_out" "sandbox" "$RET"; fi
    if mget "$_bs_full" "caps"; then mput "$_bs_out" "caps" "$RET"; fi
    mkl; _bs_sfl=$RET
    if mget "$_bs_full" "special_forms"; then
      _bs_sf=$RET; eval "_bs_sfn=\$VM_${_bs_sf}"; _bs_i=0
      while [ "$_bs_i" -lt "$_bs_sfn" ]; do
        eval "_bs_sk=\$VMK_${_bs_sf}_${_bs_i}"
        lpushs "$_bs_sfl" "$_bs_sk"
        _bs_i=$((_bs_i + 1))
      done
    fi
    mput "$_bs_out" "special_forms" "$_bs_sfl"
    mputi "$_bs_out" "function_count" "$_bs_fn_n"
    _bs_nn=0; _bs_i=0
    while [ "$_bs_i" -lt "$_bs_fn_n" ]; do
      eval "_bs_fk=\$VMK_${_bs_fns}_${_bs_i}"
      case $_bs_fk in
      */*) _bs_ns=${_bs_fk%%/*} ;;
      *)   _bs_ns="core" ;;
      esac
      _bs_j=0; _bs_fnd=0
      while [ "$_bs_j" -lt "$_bs_nn" ]; do
        eval "[ \"\$_bs_nk_${_bs_j}\" = \"\$_bs_ns\" ]" && {
          eval "_bs_nv_${_bs_j}=\$((_bs_nv_${_bs_j} + 1))"
          _bs_fnd=1; break
        }
        _bs_j=$((_bs_j + 1))
      done
      if [ "$_bs_fnd" -eq 0 ]; then
        eval "_bs_nk_${_bs_nn}=\$_bs_ns; _bs_nv_${_bs_nn}=1"
        _bs_nn=$((_bs_nn + 1))
      fi
      _bs_i=$((_bs_i + 1))
    done
    # Insertion-sort namespaces by ASCII key
    _bs_i=1
    while [ "$_bs_i" -lt "$_bs_nn" ]; do
      eval "_bs_tk=\$_bs_nk_${_bs_i}; _bs_tv=\$_bs_nv_${_bs_i}"
      _bs_j=$_bs_i
      while [ "$_bs_j" -gt 0 ]; do
        _bs_p=$((_bs_j - 1))
        eval "_bs_pk=\$_bs_nk_${_bs_p}; _bs_pv=\$_bs_nv_${_bs_p}"
        str_cmp "$_bs_pk" "$_bs_tk"
        [ "$RET" -le 0 ] && break
        eval "_bs_nk_${_bs_j}=\$_bs_pk; _bs_nv_${_bs_j}=\$_bs_pv"
        _bs_j=$_bs_p
      done
      eval "_bs_nk_${_bs_j}=\$_bs_tk; _bs_nv_${_bs_j}=\$_bs_tv"
      _bs_i=$((_bs_i + 1))
    done
    mkm; _bs_nsm=$RET; _bs_i=0
    while [ "$_bs_i" -lt "$_bs_nn" ]; do
      eval "mputi \"\$_bs_nsm\" \"\$_bs_nk_${_bs_i}\" \"\$_bs_nv_${_bs_i}\""
      _bs_i=$((_bs_i + 1))
    done
    mput "$_bs_out" "namespaces" "$_bs_nsm"
    spec_put "$_bs_out" "spec_hint" "Use --spec <namespace> (e.g. --spec hash, --spec core) or --spec --search <query> for full signatures."
    RET=$_bs_out; return 0
  fi
  mkm; _bs_filt=$RET; _bs_cnt=0; _bs_i=0
  if [ "$_bs_mode" = "ns" ]; then
    while [ "$_bs_i" -lt "$_bs_fn_n" ]; do
      eval "_bs_fk=\$VMK_${_bs_fns}_${_bs_i}; _bs_fv=\$VMV_${_bs_fns}_${_bs_i}"
      _bs_ok=0
      if [ "$_bs_arg" = "core" ]; then
        case $_bs_fk in */*) ;; *) _bs_ok=1 ;; esac
      else
        if [ "$_bs_fk" = "$_bs_arg" ]; then _bs_ok=1
        else case $_bs_fk in "${_bs_arg}/"*) _bs_ok=1 ;; esac; fi
      fi
      if [ "$_bs_ok" -eq 1 ]; then
        mput "$_bs_filt" "$_bs_fk" "$_bs_fv"
        _bs_cnt=$((_bs_cnt + 1))
      fi
      _bs_i=$((_bs_i + 1))
    done
    spec_put "$_bs_out" "namespace" "$_bs_arg"
    mputi "$_bs_out" "count" "$_bs_cnt"
    mput "$_bs_out" "functions" "$_bs_filt"
    RET=$_bs_out; return 0
  fi
  str_to_lower "$_bs_arg"; _bs_ql=$RET
  while [ "$_bs_i" -lt "$_bs_fn_n" ]; do
    eval "_bs_fk=\$VMK_${_bs_fns}_${_bs_i}; _bs_fv=\$VMV_${_bs_fns}_${_bs_i}"
    vget _bs_fs "$_bs_fv"
    str_to_lower "$_bs_fk"; _bs_kl=$RET
    _bs_ok=0
    case $_bs_kl in *"$_bs_ql"*) _bs_ok=1 ;; esac
    if [ "$_bs_ok" -eq 0 ]; then
      str_to_lower "$_bs_fs"; _bs_sl=$RET
      case $_bs_sl in *"$_bs_ql"*) _bs_ok=1 ;; esac
    fi
    if [ "$_bs_ok" -eq 1 ]; then
      mput "$_bs_filt" "$_bs_fk" "$_bs_fv"
      _bs_cnt=$((_bs_cnt + 1))
    fi
    _bs_i=$((_bs_i + 1))
  done
  spec_put "$_bs_out" "query" "$_bs_arg"
  mputi "$_bs_out" "count" "$_bs_cnt"
  mput "$_bs_out" "functions" "$_bs_filt"
  RET=$_bs_out; return 0
}
