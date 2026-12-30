# @doc-module Capability-Gated Host APIs & Self-Compilation
# @doc-desc Rich directory/file mutations, quoting-free subprocess execution, C99 self-compilation/install, floating-point math, jq queries, POSIX ERE regex, HTTP client, SHA-256/Base64 strings, and Git inspection.
# @doc-c-peer src/c/20_builtins.c
#
# @doc-group Rich Filesystem Mutations & Listing
# @doc-note Directory listing (fs-read + fs-rich) and recursive mkdir -p, atomic rename/mv, and idempotent rm -rf (fs-write + fs-rich), all jailed under --fs-root.
# @doc-fns fs/list fs/mkdir fs/mv fs/rm
# @doc-example (fs/list ".")
#
# @doc-group Process Execution & C99 Self-Compilation
# @doc-note Shell evaluation (sh/exec), quoting-free argv execution with stdin/cwd/env/timeout (proc/run), and embedded C99 runtime emission, compilation, and installation.
# @doc-fns sh/exec proc/run self/emit-c self/compile self/install
# @doc-example (get (proc/run (list "echo" "hello")) "out")
#
# @doc-group Host Tool Integrations (Math, JSON Query, Regex, Git)
# @doc-note Floating-point math expressions (math-float), jq-style JSON queries (json-query), byte-oriented POSIX ERE match/replace (regex), and read-only Git status/revision inspection (git).
# @doc-fns math/eval json/query re/match? re/replace git/status git/rev
# @doc-example (re/replace "[0-9]+" "#" "a1b22c")
#
# @doc-group HTTP Client & Built-in SHA-256 / Base64 Strings
# @doc-note Outbound HTTP GET/POST/custom requests with status, headers, body, and timeout (http), plus built-in SHA-256 and RFC 4648 Base64 string APIs.
# @doc-fns http/get http/post http/req http/download hash/sha256 b64/encode b64/decode
# @doc-example (b64/decode (b64/encode "shimu"))
# ---- Self-Compilation, Install & Quoting-Free Process Runner (sh side) -----
PROC_SEQ=0

py_http_simple_sh() {
  python3 -I -W ignore -c 'import urllib.request as u,urllib.error as e,sys
class R(u.HTTPRedirectHandler):
 def redirect_request(s,r,f,c,m,h,n):
  if not n.lower().startswith(("http://","https://")): raise e.URLError("disallowed redirect scheme")
  return super().redirect_request(r,f,c,m,h,n)
req=sys.argv[1] if len(sys.argv)==2 else u.Request(sys.argv[1],data=sys.argv[2].encode(),headers={"Content-Type":sys.argv[3]})
with u.build_opener(R()).open(req) as resp: sys.stdout.write(resp.read().decode("utf-8","replace"))' "$@"
}

default_install_dir() {
  if [ -n "${SHIMU_INSTALL_DIR:-}" ]; then
    RET=$SHIMU_INSTALL_DIR
    return 0
  fi
  if command -v id >/dev/null 2>&1 && [ "$(id -u 2>/dev/null || printf 1)" = "0" ] && [ -d /usr/local/bin ] && [ -w /usr/local/bin ]; then
    RET="/usr/local/bin"
    return 0
  fi
  if [ -n "${HOME:-}" ]; then
    case ":${PATH:-}:" in
    *":$HOME/.local/bin:"*) RET="$HOME/.local/bin"; return 0 ;;
    *":$HOME/bin:"*)        RET="$HOME/bin"; return 0 ;;
    esac
    RET="$HOME/.local/bin"
    return 0
  fi
  RET="/usr/local/bin"
}

dir_on_path() {
  case ":${PATH:-}:" in
  *":$1:"*) return 0 ;;
  *) return 1 ;;
  esac
}

install_script_to() {
  # install_script_to <dir> -> RET = installed script path
  _is_dir=$1
  if command -v mkdir >/dev/null 2>&1; then
    mkdir -p -- "$_is_dir" 2>/dev/null || { rerr "install: cannot create directory '$_is_dir'"; return 1; }
  elif [ ! -d "$_is_dir" ]; then
    rerr "install: directory '$_is_dir' does not exist"
    return 1
  fi
  _is_dest="${_is_dir%/}/shimu"
  req_fsr "$_is_dir" 1 || return 1
  req_fsr "$_is_dest" 0 || return 1
  req_fsr "$_is_dest" 1 || return 1
  if [ -d "$_is_dest" ]; then
    rerr "install: target is a directory '$_is_dest'"
    return 1
  fi
  _is_src=$SHIMU_SCRIPT_PATH
  _is_cmd="${_is_dir%/}/shimu.cmd"
  # Resolve canonical paths (pure POSIX) to avoid clobbering self
  _is_same=0
  if [ -r "$_is_src" ]; then
    case $_is_src in
    */*) _is_sd=$(cd -P -- "${_is_src%/*}" 2>/dev/null && pwd -P || true); _is_sb=${_is_src##*/} ;;
    *)   _is_sd=$(pwd -P 2>/dev/null || pwd 2>/dev/null || true); _is_sb=$_is_src ;;
    esac
    _is_dd=$(cd -P -- "$_is_dir" 2>/dev/null && pwd -P || true)
    if [ -n "$_is_sd" ] && [ -n "$_is_dd" ] && [ "${_is_sd}/${_is_sb}" = "${_is_dd}/shimu.cmd" ]; then
      _is_same=1
    fi
  fi
  if [ "$_is_same" -eq 0 ]; then
    if [ ! -r "$_is_src" ]; then
      rerr "install: cannot read source script '$_is_src'"
      return 1
    fi
    _is_ctmp="${_is_cmd}.tmp.$$"
    req_fsr "$_is_ctmp" 0 || return 1
    req_fsr "$_is_ctmp" 1 || return 1
    if [ -e "$_is_ctmp" ] || [ -L "$_is_ctmp" ]; then
      rerr "install: temp file already exists for '$_is_cmd'"
      return 1
    fi
    if ! (set -C; cat < "$_is_src" > "$_is_ctmp") 2>/dev/null; then
      rm -f -- "$_is_ctmp" 2>/dev/null || true
      rerr "install: cannot write '$_is_cmd'"
      return 1
    fi
    case $_is_ctmp in -*) _is_cp="./$_is_ctmp" ;; *) _is_cp=$_is_ctmp ;; esac
    chmod +x "$_is_cp" 2>/dev/null || true
    mv -- "$_is_ctmp" "$_is_cmd" 2>/dev/null || {
      rm -f -- "$_is_ctmp" 2>/dev/null || true
      rerr "install: cannot move into '$_is_cmd'"
      return 1
    }
  else
    case $_is_cmd in -*) _is_cp="./$_is_cmd" ;; *) _is_cp=$_is_cmd ;; esac
    chmod +x "$_is_cp" 2>/dev/null || true
  fi
  # Write thin #!/bin/sh shebang companion launcher (`shimu` -> `shimu.cmd`)
  _is_tmp="${_is_dest}.tmp.$$"
  req_fsr "$_is_tmp" 0 || return 1
  req_fsr "$_is_tmp" 1 || return 1
  if [ -e "$_is_tmp" ] || [ -L "$_is_tmp" ]; then
    rerr "install: temp file already exists for '$_is_dest'"
    return 1
  fi
  if ! (set -C; printf '%s\n' \
    '#!/bin/sh' \
    '# shimu launcher — delegates to the polymorphic shimu.cmd carrier (enables #!/usr/bin/env shimu)' \
    '_p=$0' \
    'if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then' \
    '  _t=$(readlink "$_p" 2>/dev/null || true)' \
    '  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac' \
    'fi' \
    '_d=${_p%/*}; [ "$_d" = "$_p" ] && _d=.' \
    'exec /bin/sh "$_d/shimu.cmd" "$@"' > "$_is_tmp") 2>/dev/null; then
    rm -f -- "$_is_tmp" 2>/dev/null || true
    rerr "install: cannot write '$_is_dest'"
    return 1
  fi
  case $_is_tmp in -*) _is_cp="./$_is_tmp" ;; *) _is_cp=$_is_tmp ;; esac
  chmod +x "$_is_cp" 2>/dev/null || true
  mv -- "$_is_tmp" "$_is_dest" 2>/dev/null || {
    rm -f -- "$_is_tmp" 2>/dev/null || true
    rerr "install: cannot move into '$_is_dest'"
    return 1
  }
  # Also write homogeneous zero-GCC C compiler shim (`shimu-cc` -> `shimu.cmd --cc`)
  _is_cc="${_is_dir%/}/shimu-cc"
  _is_cctmp="${_is_cc}.tmp.$$"
  req_fsr "$_is_cctmp" 0 || return 1
  req_fsr "$_is_cctmp" 1 || return 1
  if [ ! -e "$_is_cctmp" ] && [ ! -L "$_is_cctmp" ]; then
    if (set -C; printf '%s\n' \
      '#!/bin/sh' \
      '# shimu-cc — zero-dependency Stage-0 C compiler (linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64 | wasm32)' \
      '_p=$0' \
      'if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then' \
      '  _t=$(readlink "$_p" 2>/dev/null || true)' \
      '  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac' \
      'fi' \
      '_d=${_p%/*}; [ "$_d" = "$_p" ] && _d=.' \
      'exec /bin/sh "$_d/shimu.cmd" --cc "$@"' > "$_is_cctmp") 2>/dev/null; then
      case $_is_cctmp in -*) _is_cp="./$_is_cctmp" ;; *) _is_cp=$_is_cctmp ;; esac
      chmod +x "$_is_cp" 2>/dev/null || true
      mv -- "$_is_cctmp" "$_is_cc" 2>/dev/null || rm -f -- "$_is_cctmp" 2>/dev/null || true
    else
      rm -f -- "$_is_cctmp" 2>/dev/null || true
    fi
  fi
  # Also write the FTLC launcher (`shimu-ftlc` -> direct exec of installed FTLC binary, else `shimu.cmd -x ftlc`)
  _is_fl="${_is_dir%/}/shimu-ftlc"
  _is_fltmp="${_is_fl}.tmp.$$"
  req_fsr "$_is_fltmp" 0 || return 1
  req_fsr "$_is_fltmp" 1 || return 1
  if [ ! -e "$_is_fltmp" ] && [ ! -L "$_is_fltmp" ]; then
    if (set -C; printf '%s\n' \
      '#!/bin/sh' \
      '# shimu-ftlc — zero-overhead launcher for FTLC C23/C++23 static compiler' \
      'case ${1:-} in' \
      '  --shimu-info|--shimu-install|--shimu-upgrade|--shimu-probe) ;;' \
      '  *)' \
      '    _e=${SHIMU_EXT_HOME:-${HOME:+$HOME/.shimu/ext}}' \
      '    _s=${HOME:+$HOME/.local/share/shimu/ext}' \
      '    for _b in "${_e:+$_e/_data/ftlc/bin/ftlc}" "${_s:+$_s/_data/ftlc/bin/ftlc}" "${HOME:+$HOME/.ftlc/bin/ftlc}"; do' \
      '      if [ -f "$_b" ] && [ -x "$_b" ]; then exec "$_b" "$@"; fi' \
      '    done' \
      '    # PATH: skip any ftlc that is this launcher under another name (symlink or copy)' \
      '    _i=$IFS; IFS=:; set -f' \
      '    for _b in ${PATH:-}; do' \
      '      _b=${_b:-.}/ftlc' \
      '      if [ -f "$_b" ] && [ -x "$_b" ]; then' \
      '        _m=; { read -r _m; read -r _m; } 2>/dev/null <"$_b" || :' \
      '        case $_m in "# shimu-ftlc "*) ;; *) exec "$_b" "$@" ;; esac' \
      '      fi' \
      '    done' \
      '    IFS=$_i; set +f ;;' \
      'esac' \
      '_p=$0' \
      'case $_p in */*) ;; *) _p=./$_p ;; esac' \
      'if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then' \
      '  _t=$(readlink "$_p" 2>/dev/null || true)' \
      '  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac' \
      'fi' \
      '_d=${_p%/*}' \
      'exec /bin/sh "$_d/shimu.cmd" -x ftlc "$@"' > "$_is_fltmp") 2>/dev/null; then
      case $_is_fltmp in -*) _is_cp="./$_is_fltmp" ;; *) _is_cp=$_is_fltmp ;; esac
      chmod +x "$_is_cp" 2>/dev/null || true
      mv -- "$_is_fltmp" "$_is_fl" 2>/dev/null || rm -f -- "$_is_fltmp" 2>/dev/null || true
    else
      rm -f -- "$_is_fltmp" 2>/dev/null || true
    fi
  fi
  RET=$_is_dest
  return 0
}

distro_layout_sh() {
  # distro_layout_sh <bin_dir> -> RET = distro_dir (matches (sys/home) 1-to-1, zero symlinks)
  _dl_b=${1%/}
  [ -z "$_dl_b" ] && _dl_b="/"
  _dl_bp=$_dl_b
  case $_dl_bp in -*) _dl_bp="./$_dl_bp" ;; esac
  if [ -d "${_dl_bp}/base" ] || [ -d "${_dl_bp}/ext" ]; then
    RET=$_dl_b; return 0
  fi
  case $_dl_b in
  */bin)
    _dl_par=${_dl_b%/bin}
    [ -z "$_dl_par" ] && _dl_par="/"
    if [ "$_dl_par" = "/" ]; then _dl_sh="/share"; else _dl_sh="${_dl_par}/share"; fi
    _dl_fhs=0
    case $_dl_par in
    /usr/local|/opt/homebrew|/opt/local) _dl_fhs=1 ;;
    esac
    if [ "$_dl_fhs" -eq 0 ] && [ -n "${HOME:-}" ] && [ "$_dl_par" = "${HOME%/}/.local" ]; then
      _dl_fhs=1
    fi
    _dl_shp=$_dl_sh
    case $_dl_shp in -*) _dl_shp="./$_dl_shp" ;; esac
    if [ "$_dl_fhs" -eq 0 ] && [ -d "$_dl_shp" ]; then
      _dl_fhs=1
    fi
    if [ "$_dl_fhs" -eq 1 ]; then
      RET="${_dl_sh}/shimu"; return 0
    fi
    ;;
  esac
  RET=$_dl_b; return 0
}

write_run_shim_sh() {
  # write_run_shim_sh <bin_dir> -> RET = shim path (relocatable, zero hardcoded paths, zero symlinks)
  _wr_dir=${1%/}
  [ -z "$_wr_dir" ] && _wr_dir="/"
  _wr_shim="${_wr_dir}/shimu-run"
  _wr_tmp="${_wr_shim}.tmp.$$"
  req_fsr "$_wr_shim" 0 || return 1
  req_fsr "$_wr_shim" 1 || return 1
  req_fsr "$_wr_tmp" 0 || return 1
  req_fsr "$_wr_tmp" 1 || return 1
  if [ -e "$_wr_tmp" ] || [ -L "$_wr_tmp" ]; then
    rerr "install: temp file already exists for '$_wr_shim'"
    return 1
  fi
  if ! (set -C; printf '%s\n' \
    '#!/bin/sh' \
    '# shimu-run — Universal file explorer & runner (relocatable pass-by-value install)' \
    '_d=${0%/*}; [ "$_d" = "$0" ] && _d=.' \
    '_d=$(cd -- "$_d" 2>/dev/null && pwd || printf "%s" "$_d")' \
    '_h=$_d' \
    'if [ ! -f "$_h/run.shimu" ]; then' \
    '  case $_h in */bin) _p=${_h%/bin}; [ -z "$_p" ] && _p=/; [ "$_p" = "/" ] && _h=/share/shimu || _h="$_p/share/shimu" ;; esac' \
    'fi' \
    'exec /bin/sh "$_d/shimu.cmd" "$_h/run.shimu" "$@"' > "$_wr_tmp") 2>/dev/null; then
    rm -f -- "$_wr_tmp" 2>/dev/null || true
    rerr "install: cannot write '$_wr_shim'"
    return 1
  fi
  case $_wr_tmp in -*) _wr_cp="./$_wr_tmp" ;; *) _wr_cp=$_wr_tmp ;; esac
  chmod +x "$_wr_cp" 2>/dev/null || true
  mv -- "$_wr_tmp" "$_wr_shim" 2>/dev/null || {
    rm -f -- "$_wr_tmp" 2>/dev/null || true
    rerr "install: cannot move into '$_wr_shim'"
    return 1
  }
  RET=$_wr_shim
  return 0
}

copy_tree_sh() {
  # copy_tree_sh <src_dir> <dst_dir> (pass-by-value recursive copy, zero symlinks, pure POSIX sh)
  (
    _ct_s=$1; _ct_d=$2
    case $_ct_s in -*) _ct_s="./$_ct_s" ;; esac
    case $_ct_d in -*) _ct_d="./$_ct_d" ;; esac
    [ -L "$_ct_d" ] && rm -f -- "$_ct_d"
    mkdir -p -- "$_ct_d" || exit 1
    for _ct_e in "$_ct_s"/* "$_ct_s"/.[!.]* "$_ct_s"/..?*; do
      [ -e "$_ct_e" ] || [ -L "$_ct_e" ] || continue
      [ -L "$_ct_e" ] && continue
      _ct_nm=${_ct_e##*/}
      case $_ct_nm in
        .git|.svn|.hg|local|__pycache__|.DS_Store|.pytest_cache|node_modules|*.o|*.tmp|.shimu_*)
          continue ;;
      esac
      _ct_dst="${_ct_d}/${_ct_nm}"
      if [ -d "$_ct_e" ]; then
        copy_tree_sh "$_ct_e" "$_ct_dst" || exit 1
      elif [ -f "$_ct_e" ]; then
        [ -L "$_ct_dst" ] && rm -f -- "$_ct_dst"
        cp -- "$_ct_e" "$_ct_dst" || exit 1
        case $_ct_nm in
          *.shimu|*.sh) chmod +x "$_ct_dst" 2>/dev/null || true ;;
        esac
      fi
    done
  )
}

copy_distro_to_sh() {
  # copy_distro_to_sh <src_home> <dest_distro> <bin_dir> -> sets _CD_DISTRO_OUT, _CD_RUN_SHIM
  _CD_DISTRO_OUT=""
  _CD_RUN_SHIM=""
  _CD_CES_SHIM=""
  _cd_src=${1%/}; [ -z "$_cd_src" ] && _cd_src="/"
  _cd_dst=${2%/}; [ -z "$_cd_dst" ] && _cd_dst="/"
  _cd_bin=${3%/}; [ -z "$_cd_bin" ] && _cd_bin="/"
  _cd_sp=$_cd_src; case $_cd_sp in -*) _cd_sp="./$_cd_sp" ;; esac
  if [ ! -d "${_cd_sp}/base" ] && [ ! -d "${_cd_sp}/ext" ] && [ ! -f "${_cd_sp}/run.shimu" ]; then
    return 0
  fi
  req_fsr "$_cd_dst" 1 || return 1
  _cd_dp=$_cd_dst; case $_cd_dp in -*) _cd_dp="./$_cd_dp" ;; esac
  _cd_sreal=$(unset CDPATH; cd -P -- "$_cd_sp" 2>/dev/null && pwd -P || printf '%s' "$_cd_src")
  _cd_sreal=${_cd_sreal%/}; [ -z "$_cd_sreal" ] && _cd_sreal="/"
  # Canonicalize destination BEFORE any filesystem mutation (rm -f / mkdir -p)
  case $_cd_dst in
  /*) _cd_cur=$_cd_dst ;;
  *)
    _cd_cwd=$(pwd -P 2>/dev/null || pwd 2>/dev/null || printf '/')
    _cd_cwd=${_cd_cwd%/}; [ -z "$_cd_cwd" ] && _cd_cwd="/"
    [ "$_cd_cwd" = "/" ] && _cd_cur="/$_cd_dst" || _cd_cur="${_cd_cwd}/${_cd_dst}"
    ;;
  esac
  while [ "${#_cd_cur}" -gt 1 ]; do
    case $_cd_cur in */) _cd_cur=${_cd_cur%/} ;; *) break ;; esac
  done
  _cd_tail=""
  if [ "$_cd_cur" != "/" ] && [ -L "$_cd_cur" ]; then
    _cd_tail=${_cd_cur##*/}
    _cd_cur=${_cd_cur%/*}; [ -z "$_cd_cur" ] && _cd_cur="/"
  fi
  while [ "$_cd_cur" != "/" ] && [ ! -d "$_cd_cur" ]; do
    _cd_leaf=${_cd_cur##*/}
    _cd_cur=${_cd_cur%/*}; [ -z "$_cd_cur" ] && _cd_cur="/"
    [ -n "$_cd_tail" ] && _cd_tail="${_cd_leaf}/${_cd_tail}" || _cd_tail=$_cd_leaf
  done
  _cd_base=$(unset CDPATH; cd -P -- "$_cd_cur" 2>/dev/null && pwd -P || printf '%s' "$_cd_cur")
  _cd_base=${_cd_base%/}; [ -z "$_cd_base" ] && _cd_base="/"
  if [ -n "$_cd_tail" ]; then
    [ "$_cd_base" = "/" ] && _cd_dreal="/$_cd_tail" || _cd_dreal="${_cd_base}/${_cd_tail}"
  else
    _cd_dreal=$_cd_base
  fi
  path_norm_sh "$_cd_dreal"; _cd_dreal=$RET
  _cd_dreal=${_cd_dreal%/}; [ -z "$_cd_dreal" ] && _cd_dreal="/"
  if [ "$_cd_sreal" != "$_cd_dreal" ]; then
    for _cd_sub in base ext; do
      if [ -d "${_cd_sp}/${_cd_sub}" ]; then
        _cd_subreal=$(unset CDPATH; cd -P -- "${_cd_sp}/${_cd_sub}" 2>/dev/null && pwd -P || printf '%s/%s' "$_cd_sreal" "$_cd_sub")
        _cd_subreal=${_cd_subreal%/}; [ -z "$_cd_subreal" ] && _cd_subreal="/"
        case $_cd_dreal in
        "$_cd_subreal"|"${_cd_subreal}/"*)
          rerr "install: destination '$_cd_dst' cannot be inside source '${_cd_sub}/' directory"
          return 1
          ;;
        esac
      fi
    done
  fi
  _cd_existed=0
  [ -d "$_cd_dp" ] && [ ! -L "$_cd_dp" ] && _cd_existed=1
  [ -L "$_cd_dp" ] && rm -f -- "$_cd_dp" 2>/dev/null || true
  mkdir -p -- "$_cd_dp" 2>/dev/null || { rerr "install: cannot create distro directory '$_cd_dst'"; return 1; }
  _cd_dreal=$(unset CDPATH; cd -P -- "$_cd_dp" 2>/dev/null && pwd -P || printf '%s' "$_cd_dst")
  _cd_dreal=${_cd_dreal%/}; [ -z "$_cd_dreal" ] && _cd_dreal="/"
  if [ "$_cd_sreal" != "$_cd_dreal" ]; then
    for _cd_sub in base ext; do
      if [ -d "${_cd_sp}/${_cd_sub}" ]; then
        _cd_subreal=$(unset CDPATH; cd -P -- "${_cd_sp}/${_cd_sub}" 2>/dev/null && pwd -P || printf '%s/%s' "$_cd_sreal" "$_cd_sub")
        _cd_subreal=${_cd_subreal%/}; [ -z "$_cd_subreal" ] && _cd_subreal="/"
        case $_cd_dreal in
        "$_cd_subreal"|"${_cd_subreal}/"*)
          [ "$_cd_existed" -eq 0 ] && rmdir -- "$_cd_dp" 2>/dev/null || true
          rerr "install: destination '$_cd_dst' cannot be inside source '${_cd_sub}/' directory"
          return 1
          ;;
        esac
      fi
    done
    if [ -d "${_cd_sp}/base" ]; then
      copy_tree_sh "${_cd_sp}/base" "${_cd_dp}/base" || { rerr "install: failed copying base/ to '$_cd_dst'"; return 1; }
    fi
    if [ -d "${_cd_sp}/ext" ]; then
      copy_tree_sh "${_cd_sp}/ext" "${_cd_dp}/ext" || { rerr "install: failed copying ext/ to '$_cd_dst'"; return 1; }
    fi
    if [ -f "${_cd_sp}/run.shimu" ] && [ ! -L "${_cd_sp}/run.shimu" ]; then
      [ -L "${_cd_dp}/run.shimu" ] && rm -f -- "${_cd_dp}/run.shimu" 2>/dev/null || true
      cp -- "${_cd_sp}/run.shimu" "${_cd_dp}/run.shimu" 2>/dev/null || { rerr "install: failed copying run.shimu to '$_cd_dst'"; return 1; }
      chmod +x "${_cd_dp}/run.shimu" 2>/dev/null || true
    fi
  fi
  _CD_DISTRO_OUT=$_cd_dst
  if [ -f "${_cd_dp}/run.shimu" ]; then
    if write_run_shim_sh "$_cd_bin"; then
      _CD_RUN_SHIM=$RET
    else
      ERR=0; ERR_MSG=""
    fi
  fi
  return 0
}

clean_stale_dir_sh() {
  # clean_stale_dir_sh <dir> -> removes only known shimu files inside <dir>, returns cleaned count in RET
  _cs_d=${1%/}; if [ -z "$_cs_d" ]; then RET=0; return 0; fi
  req_fsr "$_cs_d" 1 || return 1
  _cs_dp=$_cs_d; case $_cs_dp in -*) _cs_dp="./$_cs_dp" ;; esac
  _cs_n=0
  for _cs_nm in shimu shimu.cmd shimu-native shimu-native.id shimu-native.exe shimu-cc shimu-ftlc shimu-stage1 shimu-stage2 shimu-run shimu-ces; do
    _cs_fp="${_cs_dp}/${_cs_nm}"
    if [ -f "$_cs_fp" ] || [ -L "$_cs_fp" ]; then
      if rm -f -- "$_cs_fp" 2>/dev/null; then
        _cs_n=$((_cs_n + 1))
      fi
    fi
  done
  RET=$_cs_n
  return 0
}

find_matching_native_sh() {
  # find_matching_native_sh -> RET = path to matching shimu-native or ""
  RET=""
  _fn_c1="${SHIMU_CARRIER_DIR:-.}/shimu-native"
  _fn_c2="${SHIMU_CARRIER_DIR:-.}/shimu-native.exe"
  _fn_c3=""
  [ -n "${HOME:-}" ] && _fn_c3="${HOME%/}/.local/bin/shimu-native"
  for _fn_b in "$_fn_c1" "$_fn_c2" "$_fn_c3"; do
    [ -n "$_fn_b" ] && [ -x "$_fn_b" ] || continue
    _fn_bid=$("$_fn_b" --build-id 2>/dev/null || true)
    if [ "$_fn_bid" = "$SHIMU_BUILD_ID" ]; then
      RET=$_fn_b
      return 0
    fi
  done
  return 0
}

run_install_expert_sh() {
  # run_install_expert_sh <native_bin_or_empty> <stdout_file_or_empty> [expert_args...]
  _re_nb=$1; _re_out=$2; shift 2
  if [ -n "$_re_nb" ] && [ -x "$_re_nb" ]; then
    if [ -n "$_re_out" ]; then
      _SHIMU_CARRIER_DIR="$SHIMU_CARRIER_DIR" "$_re_nb" --install-expert "$@" > "$_re_out"
    else
      _SHIMU_CARRIER_DIR="$SHIMU_CARRIER_DIR" "$_re_nb" --install-expert "$@"
    fi
    return $?
  fi
  # Pure POSIX sh in-process fallback (zero C compiler needed)
  _re_src=$(emit_install_expert)
  _re_saved_args=$SHIMU_ARGS_LID
  mkl; SHIMU_ARGS_LID=$RET
  for _re_a in "$@"; do
    mks "$_re_a"
    lpush "$SHIMU_ARGS_LID" "$RET"
  done
  env_new "$ROOT_ENV"; _re_env=$RET
  if [ -n "$_re_out" ]; then
    (
      SHIMU_JSON_OUT=0; SHIMU_STDOUT_CAP=0; SHIMU_STDOUT_BUF=""
      eval_program_in "$_re_src" "$_re_env"
      [ "$ERR" -eq 0 ] || { printf 'shimu error: %s\n' "$ERR_MSG" >&2; exit 1; }
    ) > "$_re_out"
    _re_rc=$?
  else
    _re_saved_jo=$SHIMU_JSON_OUT; _re_saved_sc=$SHIMU_STDOUT_CAP; _re_saved_sb=$SHIMU_STDOUT_BUF
    SHIMU_JSON_OUT=0; SHIMU_STDOUT_CAP=0; SHIMU_STDOUT_BUF=""
    eval_program_in "$_re_src" "$_re_env"
    if [ "$ERR" -ne 0 ]; then _re_rc=1; else _re_rc=0; fi
    SHIMU_JSON_OUT=$_re_saved_jo; SHIMU_STDOUT_CAP=$_re_saved_sc; SHIMU_STDOUT_BUF=$_re_saved_sb
  fi
  SHIMU_ARGS_LID=$_re_saved_args
  return "$_re_rc"
}

do_cli_install() {
  # do_cli_install <target_dir_or_empty> <pure_sh_only:0|1> [yes:0|1] [dry_run:0|1] [simple:0|1] [kernel_only:0|1]
  _ci_arg_dir=$1
  _ci_pure=$2
  _ci_yes=${3:-0}
  _ci_dry=${4:-0}
  _ci_simple=${5:-0}
  _ci_konly=${6:-0}

  if [ "$_ci_dry" -eq 1 ]; then
    req_cap "fs-read" || return 1
  else
    req_cap "fs-write" || return 1
  fi

  # Explicit target from CLI arg or legacy SHIMU_INSTALL_DIR env var
  _ci_explicit=$_ci_arg_dir
  if [ -z "$_ci_explicit" ] && [ -n "${SHIMU_INSTALL_DIR:-}" ]; then
    _ci_explicit=$SHIMU_INSTALL_DIR
  fi

  _ci_dir=""
  _ci_distro=""
  _ci_want_distro=1
  [ "$_ci_konly" -eq 1 ] && _ci_want_distro=0
  _ci_run_powerup=0
  _ci_run_bootstrap=0
  _ci_stage1=""
  _ci_clean_lid=""
  _ci_path_hint=""
  _ci_shadow_lid=""
  _ci_precomp=""
  _ci_precomp_cc=""
  _ci_use_expert=0
  if [ "$_ci_dry" -eq 1 ]; then
    _ci_use_expert=1
  elif [ -z "$_ci_explicit" ] && [ "$_ci_simple" -eq 0 ] && [ "$SHIMU_JSON_OUT" -eq 0 ]; then
    _ci_use_expert=1
  fi

  _ci_tmpd=""
  if [ "$_ci_use_expert" -eq 1 ]; then
    if command -v mktemp >/dev/null 2>&1; then
      _ci_tmpd=$(umask 077 && mktemp -d "${TMPDIR:-/tmp}/shimu_inst.XXXXXX" 2>/dev/null || true)
    fi
    if [ -z "$_ci_tmpd" ]; then
      _ci_tmpd="${TMPDIR:-/tmp}/shimu_inst_$$"
      (umask 077 && mkdir -- "$_ci_tmpd") 2>/dev/null || { rerr "install: cannot create private temp dir"; return 1; }
    fi
    _ci_nb=""
    if [ "$_ci_pure" -eq 0 ] && [ -z "${SANDBOX_ALLOW_RAW:-}${SANDBOX_DENY_RAW:-}${SANDBOX_FS_ROOT:-}" ]; then
      find_matching_native_sh
      _ci_nb=$RET
      if [ -z "$_ci_nb" ] && [ "$_ci_dry" -eq 0 ] && cap_effective "c-compiler"; then
        _ci_tmpn="${_ci_tmpd}/shimu-native"
        _ci_p=0; [ "$SHIMU_JSON_OUT" -eq 0 ] && _ci_p=1
        if do_self_compile "$_ci_tmpn" "$_ci_p"; then
          _ci_precomp=$_ci_tmpn
          _ci_precomp_cc=$CAP_CC
          _ci_nb=$_ci_precomp
        else
          rm -f -- "$_ci_tmpn" 2>/dev/null || true
          ERR=0; ERR_MSG=""
        fi
      fi
    fi

    if [ "$_ci_dry" -eq 1 ]; then
      if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
        _ci_jf="${_ci_tmpd}/plan.json"
        set -- --dry-run --json
        [ "$_ci_konly" -eq 1 ] && set -- "$@" --kernel-only
        [ -n "$_ci_explicit" ] && set -- "$@" -- "$_ci_explicit"
        run_install_expert_sh "$_ci_nb" "$_ci_jf" "$@"
        _ci_erc=$?
        if [ "$_ci_erc" -ne 0 ] || [ ! -r "$_ci_jf" ]; then
          rm -rf -- "$_ci_tmpd" 2>/dev/null || true
          rerr "install: dry-run expert failed"
          return 1
        fi
        _ci_jtxt=$(cat "$_ci_jf")
        rm -rf -- "$_ci_tmpd" 2>/dev/null || true
        json_parse_str "$_ci_jtxt" || return 1
        return 0
      else
        set -- --dry-run
        [ "$_ci_konly" -eq 1 ] && set -- "$@" --kernel-only
        [ -n "$_ci_explicit" ] && set -- "$@" -- "$_ci_explicit"
        run_install_expert_sh "$_ci_nb" "" "$@" || { rm -rf -- "$_ci_tmpd" 2>/dev/null || true; rerr "install: dry-run expert failed"; return 1; }
        rm -rf -- "$_ci_tmpd" 2>/dev/null || true
        mkm; _ci_dm=$RET
        mk_bool 1; mput "$_ci_dm" "ok" "$RET"
        mk_bool 1; mput "$_ci_dm" "dry_run" "$RET"
        RET=$_ci_dm
        return 0
      fi
    fi

    # Interactive or --yes expert plan
    _ci_jf="${_ci_tmpd}/plan.json"
    set -- --plan-json
    [ "$_ci_yes" -eq 1 ] && set -- "$@" --yes
    [ "$_ci_konly" -eq 1 ] && set -- "$@" --kernel-only
    run_install_expert_sh "$_ci_nb" "$_ci_jf" "$@"
    _ci_erc=$?
    if [ "$_ci_erc" -ne 0 ] || [ ! -r "$_ci_jf" ]; then
      rm -rf -- "$_ci_tmpd" 2>/dev/null || true
      rerr "install: expert planner failed"
      return 1
    fi
    _ci_jtxt=$(cat "$_ci_jf")
    rm -f -- "$_ci_jf" 2>/dev/null || true
    json_parse_str "$_ci_jtxt" || { rm -rf -- "$_ci_tmpd" 2>/dev/null || true; return 1; }
    _ci_pm=$RET
    _ci_act="install"
    if mget "$_ci_pm" "choice"; then
      _ci_ch=$RET
      if mget "$_ci_ch" "action"; then vget _ci_act "$RET"; fi
      if [ "$_ci_act" = "cancel" ]; then
        rm -rf -- "$_ci_tmpd" 2>/dev/null || true
        mkm; _ci_cm=$RET
        mk_bool 1; mput "$_ci_cm" "ok" "$RET"
        mk_bool 1; mput "$_ci_cm" "cancelled" "$RET"
        RET=$_ci_cm
        return 0
      fi
      if mget "$_ci_ch" "bin_dir"; then vget _ci_dir "$RET"; fi
      if mget "$_ci_ch" "distro_dir"; then vget _ci_distro "$RET"; fi
      if mget "$_ci_ch" "install_distro"; then
        vtype _ci_idt "$RET"
        if [ "$_ci_idt" = "B" ]; then
          vget _ci_idb "$RET"
          [ "$_ci_idb" = "1" ] && _ci_want_distro=1 || _ci_want_distro=0
        fi
      fi
      if mget "$_ci_ch" "clean_dirs"; then
        vtype _ci_cdt "$RET"
        [ "$_ci_cdt" = "L" ] && _ci_clean_lid=$RET
      fi
      if mget "$_ci_ch" "run_powerup"; then
        vtype _ci_rpt "$RET"
        if [ "$_ci_rpt" = "B" ]; then
          vget _ci_rpb "$RET"
          [ "$_ci_rpb" = "1" ] && _ci_run_powerup=1
        fi
      fi
      if mget "$_ci_ch" "run_bootstrap"; then
        vtype _ci_rbt "$RET"
        if [ "$_ci_rbt" = "B" ]; then
          vget _ci_rbb "$RET"
          [ "$_ci_rbb" = "1" ] && _ci_run_bootstrap=1
        fi
      fi
    fi
    if mget "$_ci_pm" "path_hint"; then
      vtype _ci_pht "$RET"
      [ "$_ci_pht" = "S" ] && vget _ci_path_hint "$RET"
    fi
    if mget "$_ci_pm" "shadowers"; then
      vtype _ci_sht "$RET"
      [ "$_ci_sht" = "L" ] && _ci_shadow_lid=$RET
    fi
  fi

  if [ -z "$_ci_dir" ]; then
    if [ -n "$_ci_explicit" ]; then
      _ci_dir=$_ci_explicit
    else
      default_install_dir
      _ci_dir=$RET
    fi
  fi
  if [ -z "$_ci_distro" ]; then
    distro_layout_sh "$_ci_dir"
    _ci_distro=$RET
  fi

  req_fsr "$_ci_dir" 1 || { [ -n "$_ci_tmpd" ] && rm -rf -- "$_ci_tmpd" 2>/dev/null || true; return 1; }
  install_script_to "$_ci_dir" || { [ -n "$_ci_tmpd" ] && rm -rf -- "$_ci_tmpd" 2>/dev/null || true; return 1; }
  _ci_script=$RET

  _ci_native=""
  _ci_cc=""
  if [ "$_ci_pure" -eq 0 ] && cap_effective "c-compiler"; then
    _ci_npath="${_ci_dir%/}/shimu-native"
    if [ -n "$_ci_precomp" ] && [ -f "$_ci_precomp" ]; then
      req_fsr "$_ci_npath" 0 && req_fsr "$_ci_npath" 1 && {
        _ci_np=$_ci_npath; case $_ci_np in -*) _ci_np="./$_ci_np" ;; esac
        chmod +x "$_ci_precomp" 2>/dev/null || true
        [ -L "$_ci_np" ] && rm -f -- "$_ci_np" 2>/dev/null || true
        if mv -- "$_ci_precomp" "$_ci_np" 2>/dev/null || { cp -- "$_ci_precomp" "$_ci_np" 2>/dev/null && rm -f -- "$_ci_precomp" 2>/dev/null; }; then
          chmod +x "$_ci_np" 2>/dev/null || true
          [ -L "${_ci_np}.id" ] && rm -f -- "${_ci_np}.id" 2>/dev/null || true
          printf '%s\n' "$SHIMU_BUILD_ID" > "${_ci_np}.id" 2>/dev/null || true
          _ci_native=$_ci_npath
          _ci_cc=$_ci_precomp_cc
          _ci_precomp=""
        else
          rm -f -- "$_ci_precomp" 2>/dev/null || true
          _ci_precomp=""
        fi
      }
    fi
    if [ -z "$_ci_native" ]; then
      _ci_p=0; [ "$SHIMU_JSON_OUT" -eq 0 ] && _ci_p=1
      if do_self_compile "$_ci_npath" "$_ci_p"; then
        if mget "$RET" "path"; then
          vget _ci_native "$RET"
        fi
        _ci_cc=$CAP_CC
      else
        # Native compilation is a best-effort accelerator; keep portable script install!
        ERR=0; ERR_MSG=""
      fi
    fi
  fi
  [ -n "$_ci_tmpd" ] && rm -rf -- "$_ci_tmpd" 2>/dev/null || true

  # Pass-by-value distro copy (base/, ext/, run.shimu + relocatable shimu-run shim)
  _CD_DISTRO_OUT=""
  _CD_RUN_SHIM=""
  if [ "$_ci_want_distro" -eq 1 ]; then
    sys_home_sh
    _ci_src_home=$RET
    copy_distro_to_sh "$_ci_src_home" "$_ci_distro" "$_ci_dir" || return 1
  fi

  # Optional stale multi-install cleanup (ONLY after the new install succeeded!)
  _ci_cleaned_n=0
  if [ -n "$_ci_clean_lid" ]; then
    _ci_dp=$_ci_dir; case $_ci_dp in -*) _ci_dp="./$_ci_dp" ;; esac
    _ci_dreal=$(cd -P -- "$_ci_dp" 2>/dev/null && pwd -P || printf '%s' "$_ci_dir")
    llen _ci_cln "$_ci_clean_lid"
    _ci_cli=0
    while [ "$_ci_cli" -lt "$_ci_cln" ]; do
      lget _ci_cdv "$_ci_clean_lid" "$_ci_cli"
      vget _ci_cds "$_ci_cdv"
      if [ -n "$_ci_cds" ] && [ "$_ci_cds" != "$_ci_dir" ]; then
        _ci_cdp=$_ci_cds; case $_ci_cdp in -*) _ci_cdp="./$_ci_cdp" ;; esac
        _ci_cdreal=$(cd -P -- "$_ci_cdp" 2>/dev/null && pwd -P || printf '%s' "$_ci_cds")
        if [ "$_ci_cdreal" != "$_ci_dreal" ]; then
          if clean_stale_dir_sh "$_ci_cds"; then
            _ci_cleaned_n=$((_ci_cleaned_n + RET))
          else
            ERR=0; ERR_MSG=""
          fi
        fi
      fi
      _ci_cli=$((_ci_cli + 1))
    done
  fi

  if [ "$_ci_run_bootstrap" -eq 1 ] && [ "$SHIMU_JSON_OUT" -eq 0 ]; then
    _ci_s2_dst="${_ci_dir%/}/shimu-stage2"
    if do_self_bootstrap_sh "$_ci_s2_dst" 1; then
      _ci_stage1=$_ci_s2_dst
      # On a sealed zero-GCC Linux x86_64 box, also compile shimu-native offline with Stage-2!
      if [ -z "$_ci_native" ] && [ -x "$_ci_s2_dst" ] && [ -d "${_ci_s2_dst}.sysroot/include" ]; then
        _ci_s2_tmpc="${_ci_dir%/}/.shimu_s2_self.$$.c"
        _ci_s2_nat="${_ci_dir%/}/shimu-native"
        printf 'shimu: compiling native binary offline with embedded Stage-2 C99-subset compiler...\n' >&2
        if emit_c_source > "$_ci_s2_tmpc" 2>/dev/null && \
           "$_ci_s2_dst" -I "${_ci_s2_dst}.sysroot/include" "$_ci_s2_tmpc" -o "${_ci_s2_nat}.tmp.$$" 2>/dev/null && \
           chmod 0755 "${_ci_s2_nat}.tmp.$$" 2>/dev/null && \
           mv -f -- "${_ci_s2_nat}.tmp.$$" "$_ci_s2_nat" 2>/dev/null; then
          printf '%s\n' "$SHIMU_BUILD_ID" > "${_ci_s2_nat}.id" 2>/dev/null || true
          _ci_native=$_ci_s2_nat
          printf 'Compiled native binary (zero-GCC Stage-2 C99): %s\n' "$_ci_s2_nat"
        fi
        rm -f -- "$_ci_s2_tmpc" "${_ci_s2_nat}.tmp.$$" 2>/dev/null || true
      fi
    else
      ERR=0; ERR_MSG=""
    fi
  fi

  if [ "$_ci_run_powerup" -eq 1 ] && [ "$SHIMU_JSON_OUT" -eq 0 ] && [ -x "${_ci_dir%/}/shimu" ]; then
    "${_ci_dir%/}/shimu" -x powerup || true
  fi

  _ci_on_path=0
  dir_on_path "$_ci_dir" && _ci_on_path=1

  mkm; _ci_m=$RET
  mk_bool 1; mput "$_ci_m" "ok" "$RET"
  mputs "$_ci_m" "script" "$_ci_script"
  mputs "$_ci_m" "cc_shim" "${_ci_dir%/}/shimu-cc"
  mputs "$_ci_m" "ftlc_shim" "${_ci_dir%/}/shimu-ftlc"
  if [ -n "$_ci_native" ]; then
    mputs "$_ci_m" "native" "$_ci_native"
    mputs "$_ci_m" "compiler" "$_ci_cc"
  else
    mput "$_ci_m" "native" "$V_NIL"
    mput "$_ci_m" "compiler" "$V_NIL"
  fi
  if [ -n "$_CD_DISTRO_OUT" ]; then
    mputs "$_ci_m" "distro_dir" "$_CD_DISTRO_OUT"
  else
    mput "$_ci_m" "distro_dir" "$V_NIL"
  fi
  if [ -n "$_CD_RUN_SHIM" ]; then
    mputs "$_ci_m" "run_shim" "$_CD_RUN_SHIM"
  else
    mput "$_ci_m" "run_shim" "$V_NIL"
  fi
  if [ -n "$_ci_stage1" ]; then
    mputs "$_ci_m" "stage1" "$_ci_stage1"
  fi
  mputi "$_ci_m" "cleaned_files" "$_ci_cleaned_n"
  if [ -n "$_ci_path_hint" ]; then
    mputs "$_ci_m" "path_hint" "$_ci_path_hint"
  fi
  mk_bool "$_ci_on_path"; mput "$_ci_m" "on_path" "$RET"
  RET=$_ci_m
  return 0
}

verify_strip_hdrs_sh() {
  # Strip ONLY the stamped header lines (# SHIMU_CKSUM= / # SHIMU_SHA256=) within lines 1..16
  if command -v awk >/dev/null 2>&1; then
    awk 'NR <= 16 && /^# SHIMU_(CKSUM|SHA256)=/ { next } { print }' < "$SHIMU_SCRIPT_PATH"
  else
    _vsh_n=0
    while IFS= read -r _l || [ -n "$_l" ]; do
      _vsh_n=$((_vsh_n + 1))
      if [ "$_vsh_n" -le 16 ]; then
        case $_l in '# SHIMU_CKSUM='*|'# SHIMU_SHA256='*) continue ;; esac
      fi
      printf '%s\n' "$_l"
    done < "$SHIMU_SCRIPT_PATH"
  fi
}

verify_hash_stdin_sh() {
  case $CAP_HASH in
    sha256sum) sha256sum ;;
    shasum)    shasum -a 256 ;;
    openssl)   openssl dgst -sha256 -r ;;
    python3)   python3 -I -W ignore -c 'import hashlib, sys; print(hashlib.sha256(sys.stdin.buffer.read()).hexdigest())' ;;
  esac
}

do_cli_verify() {
  # Verify script integrity against stamped # SHIMU_SHA256= / # SHIMU_CKSUM= headers
  if [ ! -r "$SHIMU_SCRIPT_PATH" ]; then
    rerr "verify: cannot read script '$SHIMU_SCRIPT_PATH'"
    return 1
  fi
  _vf_exp_sha=""
  _vf_exp_ck=""
  _vf_n=0
  while IFS= read -r _vf_ln && [ "$_vf_n" -lt 20 ]; do
    case $_vf_ln in
    '# SHIMU_SHA256='*) _vf_exp_sha=${_vf_ln#'# SHIMU_SHA256='} ;;
    '# SHIMU_CKSUM='*)  _vf_exp_ck=${_vf_ln#'# SHIMU_CKSUM='} ;;
    esac
    _vf_n=$((_vf_n + 1))
  done < "$SHIMU_SCRIPT_PATH"

  if [ -z "$_vf_exp_sha" ] && [ -z "$_vf_exp_ck" ]; then
    rerr "verify: no integrity checksum header found in script"
    return 1
  fi

  _vf_ok=1
  _vf_method=""
  _vf_got=""
  _vf_exp=""

  if [ -n "$_vf_exp_sha" ] && [ -n "$CAP_HASH" ]; then
    _vf_method="sha256:$CAP_HASH"
    _vf_exp=$_vf_exp_sha
    _vf_got=$(verify_strip_hdrs_sh | verify_hash_stdin_sh)
    _vf_got=${_vf_got%% *}
    [ "$_vf_got" = "$_vf_exp" ] || _vf_ok=0
  elif [ -n "$_vf_exp_ck" ] && command -v cksum >/dev/null 2>&1; then
    _vf_method="cksum"
    _vf_exp=$_vf_exp_ck
    _vf_raw=$(verify_strip_hdrs_sh | cksum)
    set -- $_vf_raw
    _vf_got="${1}-${2}"
    [ "$_vf_got" = "$_vf_exp" ] || _vf_ok=0
  else
    rerr "verify: no checksum utility (sha256sum/shasum/openssl/cksum) available in PATH"
    return 1
  fi

  mkm; _vf_m=$RET
  mk_bool "$_vf_ok"; mput "$_vf_m" "ok" "$RET"
  mputs "$_vf_m" "method" "$_vf_method"
  mputs "$_vf_m" "expected" "$_vf_exp"
  mputs "$_vf_m" "actual" "$_vf_got"
  RET=$_vf_m
  [ "$_vf_ok" -eq 1 ] && return 0 || return 1
}

read_file_exact() {
  _rfbuf=""
  _rfline=""
  while IFS= read -r _rfline; do
    _rfbuf="${_rfbuf}${_rfline}${NL}"
  done < "$1"
  if [ -n "$_rfline" ]; then
    _rfbuf="${_rfbuf}${_rfline}"
  fi
  RET=$_rfbuf
}

read_file_exact_env() {
  # read_file_exact_env <path> <env_id> <caller> -> RET=contents; EINTR-safe for FIFOs/pipes
  _rfe_p=$1; _rfe_e=$2; _rfe_c=$3
  if [ "${SIG_HAS_TRAP:-0}" -eq 0 ] || [ -f "$_rfe_p" ]; then
    read_file_exact "$_rfe_p"
    return 0
  fi
  if command -v cat >/dev/null 2>&1 && mk_priv_tmpdir_sh "shimu_rf_"; then
    _rfe_dir=$RET
    _rfe_out="${_rfe_dir}/out"
    _rfe_done="${_rfe_dir}/done"
    _rfe_rcf="${_rfe_dir}/rc"
    ( trap '' INT HUP USR1 USR2 2>/dev/null || true
      ipc_close_in_subshell_sh
      cat < "$_rfe_p" > "$_rfe_out" 2>/dev/null
      printf '%s\n' "$?" > "$_rfe_rcf"
      : > "$_rfe_done" ) 2>/dev/null &
    _rfe_pid=$!
    push_sp
    eval "F${SP}_rd=\$_rfe_dir; F${SP}_ro=\$_rfe_out; F${SP}_rf=\$_rfe_done; F${SP}_rr=\$_rfe_rcf; F${SP}_rp=\$_rfe_pid; F${SP}_re=\$_rfe_e; F${SP}_rc=\$_rfe_c; F${SP}_rmp=\$_rfe_p"
    while :; do
      eval "_rfe_p=\$F${SP}_rp; _rfe_f=\$F${SP}_rf; _rfe_e=\$F${SP}_re"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        if ! dispatch_pending_signals_sh "$_rfe_e"; then
          eval "_rfe_p=\$F${SP}_rp; _rfe_d=\$F${SP}_rd"
          kill -9 "$_rfe_p" 2>/dev/null || true
          wait "$_rfe_p" 2>/dev/null || true
          rm -rf -- "$_rfe_d" 2>/dev/null || /bin/rm -rf -- "$_rfe_d" 2>/dev/null || true
          pop_sp; return 1
        fi
      fi
      if [ -f "$_rfe_f" ] || ! kill -0 "$_rfe_p" 2>/dev/null; then break; fi
      sleep_short_20ms_sh
    done
    eval "_rfe_p=\$F${SP}_rp; _rfe_d=\$F${SP}_rd; _rfe_o=\$F${SP}_ro; _rfe_rr=\$F${SP}_rr; _rfe_e=\$F${SP}_re; _rfe_c=\$F${SP}_rc; _rfe_mp=\$F${SP}_rmp"
    wait "$_rfe_p" 2>/dev/null || true
    _rfe_ok=1
    if [ -f "$_rfe_rr" ]; then
      IFS= read -r _rfe_xv < "$_rfe_rr" 2>/dev/null || _rfe_xv=1
      [ "$_rfe_xv" = "0" ] || _rfe_ok=0
    else
      _rfe_ok=0
    fi
    _rfe_buf=""
    [ "$_rfe_ok" -eq 1 ] && [ -f "$_rfe_o" ] && { read_file_exact "$_rfe_o"; _rfe_buf=$RET; }
    rm -rf -- "$_rfe_d" 2>/dev/null || /bin/rm -rf -- "$_rfe_d" 2>/dev/null || true
    if [ "$_rfe_ok" -eq 0 ]; then
      pop_sp
      rerr "${_rfe_c}: cannot read '${_rfe_mp}'"
      return 1
    fi
    eval "F${SP}_rb=\$_rfe_buf"
    if [ "${SIG_ANY:-0}" -ne 0 ]; then
      if ! dispatch_pending_signals_sh "$_rfe_e"; then pop_sp; return 1; fi
    fi
    eval "RET=\$F${SP}_rb"
    pop_sp
    return 0
  fi
  # Minimal-PATH fallback: open fd 5 retrying EINTR, read line-by-line EINTR-safely
  push_sp
  eval "F${SP}_rp=\$_rfe_p; F${SP}_re=\$_rfe_e; F${SP}_rc=\$_rfe_c; F${SP}_rb=\"\""
  while :; do
    eval "_rfe_mp=\$F${SP}_rp; _rfe_e=\$F${SP}_re"
    if [ "${SIG_ANY:-0}" -ne 0 ]; then
      if ! dispatch_pending_signals_sh "$_rfe_e"; then pop_sp; return 1; fi
    fi
    if exec 5< "$_rfe_mp" 2>/dev/null; then break; fi
    if [ "${SIG_ANY:-0}" -ne 0 ]; then
      if ! dispatch_pending_signals_sh "$_rfe_e"; then pop_sp; return 1; fi
      continue
    fi
    eval "_rfe_c=\$F${SP}_rc"
    pop_sp; rerr "${_rfe_c}: cannot read '${_rfe_mp}'"; return 1
  done
  while :; do
    eval "_rfe_e=\$F${SP}_re"
    if ! read_line_eintr_sh 5 "$_rfe_e"; then exec 5<&-; pop_sp; return 1; fi
    _rfline=$RET
    if [ "$RL_EOF" -eq 0 ]; then
      eval "F${SP}_rb=\"\${F${SP}_rb}\${_rfline}\${NL}\""
    else
      if [ -n "$_rfline" ]; then eval "F${SP}_rb=\"\${F${SP}_rb}\${_rfline}\""; fi
      break
    fi
  done
  exec 5<&-
  eval "RET=\$F${SP}_rb"
  pop_sp
  return 0
}

do_self_compile() {
  # do_self_compile <out_path> [show_progress:0|1] -> RET = map {ok, path, compiler, runtime, verified}
  req_cap "c-compiler" || return 1
  req_cap "fs-write" || return 1
  _sc_out=$1
  _sc_prog=${2:-0}
  req_fsr "$_sc_out" 1 || return 1
  if ! mk_priv_tmpdir_sh "shimu_build_"; then
    rerr "self/compile: failed to create temp dir"
    return 1
  fi
  _sc_dir=$RET

  # Ensure parent directory of target exists
  case $_sc_out in
  */*)
    _sc_parent=${_sc_out%/*}
    [ -n "$_sc_parent" ] && mkdir -p -- "$_sc_parent" 2>/dev/null || true
    ;;
  esac

  _sc_src="$_sc_dir/shimu.c"
  _sc_gen="$_sc_dir/mkembed.c"
  _sc_genbin="$_sc_dir/mkembed"
  _sc_hdr="$_sc_dir/shimu_embedded_src.h"

  _sc_tty=0
  [ "$_sc_prog" -eq 1 ] && [ -t 2 ] && _sc_tty=1
  if [ "$_sc_prog" -eq 1 ]; then
    if [ "$_sc_tty" -eq 1 ]; then
      printf '\rshimu: [1/3] extracting embedded C99 source...      ' >&2
    else
      printf 'shimu: [1/3] extracting embedded C99 source...\n' >&2
    fi
  fi

  emit_c_source > "$_sc_src" || {
    [ "$_sc_tty" -eq 1 ] && printf '\n' >&2
    rm -rf -- "$_sc_dir" 2>/dev/null
    rerr "self/compile: failed to write C source"
    return 1
  }

  if [ "$_sc_prog" -eq 1 ]; then
    if [ "$_sc_tty" -eq 1 ]; then
      printf '\rshimu: [2/3] preparing self-hosted C99 bundle...    ' >&2
    else
      printf 'shimu: [2/3] preparing self-hosted C99 bundle...\n' >&2
    fi
  fi

  # Tiny C helper to embed shimu.c as a byte array header so the compiled binary
  # is 100% self-contained and can re-emit & re-compile itself without shimu.sh!
  cat > "$_sc_gen" <<'__MKEMBED_EOF__'
#include <stdio.h>
int main(int argc, char **argv) {
    FILE *in = fopen(argv[1], "rb");
    FILE *out = fopen(argv[2], "wb");
    int c, col = 0;
    if (!in || !out) return 1;
    fprintf(out, "static const unsigned char SHIMU_SELF_C[] = {\n");
    while ((c = fgetc(in)) != EOF) {
        fprintf(out, "%u,", (unsigned)c);
        if (++col >= 20) { fputc('\n', out); col = 0; }
    }
    fprintf(out, "0\n};\n");
    fclose(in);
    fclose(out);
    return 0;
}
__MKEMBED_EOF__

  _sc_has_emb=0
  if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
    if TMPDIR="$_sc_dir" "$CAP_CC" cc -O1 -o "$_sc_genbin" "$_sc_gen" >/dev/null 2>&1 && "$_sc_genbin" "$_sc_src" "$_sc_hdr" >/dev/null 2>&1; then
      _sc_has_emb=1
    fi
  elif TMPDIR="$_sc_dir" "$CAP_CC" -O1 -o "$_sc_genbin" "$_sc_gen" >/dev/null 2>&1 && "$_sc_genbin" "$_sc_src" "$_sc_hdr" >/dev/null 2>&1; then
    _sc_has_emb=1
  fi

  # On Windows (MSYS2/MinGW/Cygwin), compilers produce .exe executables
  if [ "$CAP_OS" = "windows" ]; then
    case $_sc_out in
    *.exe|*.EXE) ;;
    *) _sc_out="${_sc_out}.exe" ;;
    esac
  fi

  _sc_logf="$_sc_dir/cc.log"
  if [ "$_sc_prog" -eq 1 ]; then
    if [ "$_sc_tty" -eq 1 ]; then
      printf '\rshimu: [3/3] compiling native binary with %s... 0s   ' "$CAP_CC" >&2
    else
      printf 'shimu: [3/3] compiling native binary with %s (one-time build, ~15-20s)' "$CAP_CC" >&2
    fi
    if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
      if [ "$_sc_has_emb" -eq 1 ]; then
        TMPDIR="$_sc_dir" "$CAP_CC" cc -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_dir" -o "$_sc_out" "$_sc_src" >"$_sc_logf" 2>&1 &
      else
        TMPDIR="$_sc_dir" "$CAP_CC" cc -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_out" "$_sc_src" >"$_sc_logf" 2>&1 &
      fi
    elif [ "$_sc_has_emb" -eq 1 ]; then
      TMPDIR="$_sc_dir" "$CAP_CC" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_dir" -o "$_sc_out" "$_sc_src" >"$_sc_logf" 2>&1 &
    else
      TMPDIR="$_sc_dir" "$CAP_CC" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_out" "$_sc_src" >"$_sc_logf" 2>&1 &
    fi
    _sc_pid=$!
    _sc_sec=0
    while kill -0 "$_sc_pid" 2>/dev/null; do
      sleep 1 2>/dev/null || break
      _sc_sec=$((_sc_sec + 1))
      if [ "$_sc_tty" -eq 1 ]; then
        printf '\rshimu: [3/3] compiling native binary with %s... %ds   ' "$CAP_CC" "$_sc_sec" >&2
      elif [ $((_sc_sec % 2)) -eq 0 ]; then
        printf '.' >&2
      fi
    done
    wait "$_sc_pid"
    _sc_rc=$?
    if [ "$_sc_tty" -eq 1 ]; then
      if [ "$_sc_rc" -eq 0 ]; then
        printf '\rshimu: [3/3] compiling native binary with %s... done (%ds)   \n' "$CAP_CC" "$_sc_sec" >&2
      else
        printf '\rshimu: [3/3] compiling native binary with %s... failed (%ds) \n' "$CAP_CC" "$_sc_sec" >&2
      fi
    else
      if [ "$_sc_rc" -eq 0 ]; then
        printf ' done (%ds)\n' "$_sc_sec" >&2
      else
        printf ' failed (%ds)\n' "$_sc_sec" >&2
      fi
    fi
    _sc_log=$(cat "$_sc_logf" 2>/dev/null || true)
  else
    if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
      if [ "$_sc_has_emb" -eq 1 ]; then
        _sc_log=$(TMPDIR="$_sc_dir" "$CAP_CC" cc -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_dir" -o "$_sc_out" "$_sc_src" 2>&1)
      else
        _sc_log=$(TMPDIR="$_sc_dir" "$CAP_CC" cc -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_out" "$_sc_src" 2>&1)
      fi
    elif [ "$_sc_has_emb" -eq 1 ]; then
      _sc_log=$(TMPDIR="$_sc_dir" "$CAP_CC" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_dir" -o "$_sc_out" "$_sc_src" 2>&1)
    else
      _sc_log=$(TMPDIR="$_sc_dir" "$CAP_CC" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_out" "$_sc_src" 2>&1)
    fi
    _sc_rc=$?
  fi
  rm -rf -- "$_sc_dir" 2>/dev/null || true

  if [ "$_sc_rc" -ne 0 ]; then
    rerr "self/compile failed ($CAP_CC): $_sc_log"
    return 1
  fi

  # Write zero-fork build-id marker safely without following symlinks (atomic rename replaces symlink itself)
  _sc_id="${_sc_out}.id"
  _sc_id_tmp="${_sc_out}.id.tmp.$$"
  if [ -z "$SANDBOX_FS_ROOT" ] || req_fsr "$_sc_id" 0; then
    if [ ! -e "$_sc_id_tmp" ] && [ ! -L "$_sc_id_tmp" ]; then
      if (set -C; printf '%s\n' "$SHIMU_BUILD_ID" > "$_sc_id_tmp") 2>/dev/null; then
        mv -f -- "$_sc_id_tmp" "$_sc_id" 2>/dev/null || rm -f -- "$_sc_id_tmp" 2>/dev/null || true
      fi
    fi
  else
    ERR=0; ERR_MSG=""; ERR_TRACE_N=0
  fi

  case $_sc_out in */*) _sc_run=$_sc_out ;; *) _sc_run="./$_sc_out" ;; esac
  _sc_ver=$("$_sc_run" -p '(sys/runtime)' 2>/dev/null || true)
  _sc_verified=0
  [ "$_sc_ver" = '"c"' ] && _sc_verified=1

  mkm
  _sc_map=$RET
  mk_bool 1; mput "$_sc_map" "ok" "$RET"
  mputs "$_sc_map" "path" "$_sc_out"
  mputs "$_sc_map" "compiler" "$CAP_CC"
  mputs "$_sc_map" "runtime" "c"
  mk_bool "$_sc_verified"; mput "$_sc_map" "verified" "$RET"
  RET=$_sc_map
  return 0
}

run_proc_sh() {
  # run_proc_sh <argv_lid> <opts_mid_or_0> -> RET = map {code, out, err}
  _pr_argv=$1
  _pr_opts=$2
  llen _pr_an "$_pr_argv"
  if [ "$_pr_an" -eq 0 ]; then
    rerr "proc/run: argv list must not be empty"
    return 1
  fi
  _pr_i=0
  while [ "$_pr_i" -lt "$_pr_an" ]; do
    lget _pr_v "$_pr_argv" "$_pr_i"
    req_t "proc/run argv" "$_pr_v" "S" || return 1
    _pr_i=$((_pr_i + 1))
  done

  _pr_stdin=""
  _pr_has_in=0
  _pr_in_bytes=0
  _pr_inherit_tty=0
  _pr_cwd=""
  _pr_env_mid=0
  _pr_timeout_ms=0
  if [ "$_pr_opts" -ne 0 ]; then
    if mget "$_pr_opts" "stdin"; then
      req_t "proc/run opts.stdin" "$RET" "S" || return 1
      vget _pr_stdin "$RET"
      _pr_has_in=1
    fi
    if mget "$_pr_opts" "stdin_bytes"; then
      if [ "$_pr_has_in" -eq 1 ]; then
        rerr "proc/run: cannot specify both stdin and stdin_bytes"; return 1
      fi
      req_t "proc/run opts.stdin_bytes" "$RET" "L" || return 1
      _pr_in_bytes=$RET
      llen _pr_ibn "$_pr_in_bytes"; _pr_ibi=0
      while [ "$_pr_ibi" -lt "$_pr_ibn" ]; do
        lget _pr_ibel "$_pr_in_bytes" "$_pr_ibi"
        req_t "proc/run opts.stdin_bytes" "$_pr_ibel" "I" || return 1
        vget _pr_ibv "$_pr_ibel"
        if [ "$_pr_ibv" -lt 0 ] || [ "$_pr_ibv" -gt 255 ]; then
          rerr "proc/run opts.stdin_bytes: byte value out of range (0..255)"; return 1
        fi
        _pr_ibi=$((_pr_ibi + 1))
      done
      _pr_has_in=2
    fi
    if mget "$_pr_opts" "inherit_tty"; then
      req_t "proc/run opts.inherit_tty" "$RET" "B" || return 1
      is_truthy "$RET" && _pr_inherit_tty=1
    fi
    if mget "$_pr_opts" "cwd"; then
      req_t "proc/run opts.cwd" "$RET" "S" || return 1
      vget _pr_cwd "$RET"
      if [ ! -d "$_pr_cwd" ]; then
        rerr "proc/run: invalid cwd '$_pr_cwd'"
        return 1
      fi
    fi
    if mget "$_pr_opts" "timeout_ms"; then
      req_t "proc/run opts.timeout_ms" "$RET" "I" || return 1
      vget _pr_timeout_ms "$RET"
      if [ "$_pr_timeout_ms" -le 0 ]; then
        rerr "proc/run: timeout_ms must be > 0"
        return 1
      fi
    fi
    if mget "$_pr_opts" "env"; then
      req_t "proc/run opts.env" "$RET" "M" || return 1
      _pr_env_mid=$RET
      eval "_pr_en=\$VM_$_pr_env_mid"
      _pr_ei=0
      while [ "$_pr_ei" -lt "$_pr_en" ]; do
        eval "_pr_ek=\$VMK_${_pr_env_mid}_${_pr_ei}"
        case $_pr_ek in
        [a-zA-Z_]*)
          case $_pr_ek in
          *[!a-zA-Z0-9_]*)
            rerr "proc/run: invalid env var name '$_pr_ek'"
            return 1
            ;;
          esac
          ;;
        *)
          rerr "proc/run: invalid env var name '$_pr_ek'"
          return 1
          ;;
        esac
        eval "_pr_evid=\$VMV_${_pr_env_mid}_${_pr_ei}"
        vtype _pr_evt "$_pr_evid"
        if [ "$_pr_evt" = "N" ]; then
          eval "__shimu_preu_${_pr_ei}=1; __shimu_prev_${_pr_ei}=''"
        else
          v2s "$_pr_evid" 0 || return 1
          eval "__shimu_preu_${_pr_ei}=0; __shimu_prev_${_pr_ei}=\$RET"
        fi
        _pr_ei=$((_pr_ei + 1))
      done
    fi
  fi

  if ! mk_priv_tmpdir_sh "shimu_proc_"; then
    rerr "proc/run: cannot create temp file"
    return 1
  fi
  _pr_dir=$RET
  _pr_in="${_pr_dir}/in"
  _pr_out="${_pr_dir}/out"
  _pr_err="${_pr_dir}/err"

  if [ "$_pr_has_in" -eq 1 ]; then
    { printf '%s' "$_pr_stdin" > "$_pr_in"; } 2>/dev/null
  elif [ "$_pr_has_in" -eq 2 ]; then
    llen _pr_ibn "$_pr_in_bytes"
    gz_write_list_sh "$_pr_in_bytes" "$_pr_ibn" "$_pr_in"
  else
    { true > "$_pr_in"; } 2>/dev/null
  fi
  if [ $? -ne 0 ] || ! { true > "$_pr_out"; } 2>/dev/null || ! { true > "$_pr_err"; } 2>/dev/null; then
    rm -rf -- "$_pr_dir" 2>/dev/null || /bin/rm -rf -- "$_pr_dir" 2>/dev/null || true
    rerr "proc/run: cannot create temp file"
    return 1
  fi

  # Build exact positional argument vector "$@" with zero word splitting or globbing
  set --
  _pr_i=0
  while [ "$_pr_i" -lt "$_pr_an" ]; do
    lget _pr_v "$_pr_argv" "$_pr_i"
    vget _pr_s "$_pr_v"
    set -- "$@" "$_pr_s"
    _pr_i=$((_pr_i + 1))
  done

  _pr_to_flag="${_pr_dir}/to"
  if [ "$_pr_timeout_ms" -gt 0 ]; then
    _pr_tsec=$((_pr_timeout_ms / 1000))
    _pr_trem=$((_pr_timeout_ms % 1000))
    _pr_tdur=$(printf '%d.%03d' "$_pr_tsec" "$_pr_trem")
    _pr_saved_fd9=0
    if [ "$_pr_inherit_tty" -eq 1 ]; then
      if [ "$_pr_has_in" -ne 0 ]; then
        ( trap - INT TERM HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; proc_apply_env_sh || exit 126; proc_exec_sh "$@" ) < "$_pr_in" &
      elif ( exec 9<&0 ) 2>/dev/null && { command exec 9<&0; } 2>/dev/null; then
        _pr_saved_fd9=1
        ( trap - INT TERM HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; proc_apply_env_sh || exit 126; proc_exec_sh "$@" ) <&9 9<&- &
      else
        ( trap - INT TERM HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; proc_apply_env_sh || exit 126; proc_exec_sh "$@" ) &
      fi
    else
      (
        trap - INT TERM HUP USR1 USR2 2>/dev/null || true
        ipc_close_in_subshell_sh
        proc_apply_env_sh || exit 126
        proc_exec_sh "$@"
      ) < "$_pr_in" > "$_pr_out" 2> "$_pr_err" &
    fi
    _pr_cpid=$!
    [ "$_pr_saved_fd9" -eq 1 ] && exec 9<&-
    (
      ipc_close_in_subshell_sh
      _sp=""
      trap 'kill "$_sp" 2>/dev/null || true; exit 0' TERM INT
      sleep "$_pr_tdur" 2>/dev/null &
      _sp=$!
      if ! wait "$_sp" 2>/dev/null; then
        _sp=""
        sleep "$((_pr_tsec > 0 ? _pr_tsec : 1))" 2>/dev/null &
        _sp=$!
        wait "$_sp" 2>/dev/null || exit 0
      fi
      { true > "$_pr_to_flag"; } 2>/dev/null
      kill -9 "$_pr_cpid" 2>/dev/null || true
    ) >/dev/null 2>&1 &
    _pr_wpid=$!
    while :; do
      wait "$_pr_cpid" 2>/dev/null
      _pr_rc=$?
      if [ "$_pr_rc" -le 128 ] || ! kill -0 "$_pr_cpid" 2>/dev/null; then break; fi
    done
    kill "$_pr_wpid" 2>/dev/null || true
    while :; do
      wait "$_pr_wpid" 2>/dev/null
      _pr_wrc=$?
      if [ "$_pr_wrc" -le 128 ] || ! kill -0 "$_pr_wpid" 2>/dev/null; then break; fi
    done
    if [ -f "$_pr_to_flag" ]; then
      rm -rf -- "$_pr_dir" 2>/dev/null || /bin/rm -rf -- "$_pr_dir" 2>/dev/null || true
      rerr "proc/run: timed out after ${_pr_timeout_ms}ms"
      return 1
    fi
  elif [ "$_pr_inherit_tty" -eq 1 ]; then
    if [ "$_pr_has_in" -ne 0 ]; then
      ( trap - INT TERM HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; proc_apply_env_sh || exit 126; proc_exec_sh "$@" ) < "$_pr_in"
    else
      ( trap - INT TERM HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; proc_apply_env_sh || exit 126; proc_exec_sh "$@" )
    fi
    _pr_rc=$?
  else
    (
      (
        trap - INT TERM HUP USR1 USR2 2>/dev/null || true
        ipc_close_in_subshell_sh
        exec 3< "$_pr_in" 4> "$_pr_out" 5> "$_pr_err"
        proc_apply_env_sh || exit 126
        exec <&3 >&4 2>&5 3<&- 4>&- 5>&-
        proc_exec_sh "$@"
      )
      exit $?
    ) 2>/dev/null
    _pr_rc=$?
  fi

  read_file_exact "$_pr_out"
  _pr_out_s=$RET
  read_file_exact "$_pr_err"
  _pr_err_s=$RET

  rm -rf -- "$_pr_dir" 2>/dev/null || /bin/rm -rf -- "$_pr_dir" 2>/dev/null || true

  mkm; _pr_map=$RET
  mputi "$_pr_map" "code" "$_pr_rc"
  mputs "$_pr_map" "out" "$_pr_out_s"
  mputs "$_pr_map" "err" "$_pr_err_s"
  RET=$_pr_map
  return 0
}

restore_caller_env_sh() {
  if [ "${_DENV_S_LC_ALL:-0}" != "1" ]; then unset LC_ALL; fi
  if [ "${_DENV_S_CDPATH:-0}" != "1" ]; then unset CDPATH; fi
  if [ -n "${_DENV_RESTORE:-}" ]; then eval "$_DENV_RESTORE"; fi
}

proc_apply_env_sh() {
  if [ -n "$_pr_cwd" ]; then
    cd -- "$_pr_cwd" || return 1
  fi
  _pa_ex=""
  if [ "${_DENV_S_LC_ALL:-0}" != "1" ]; then _pa_ex="unset LC_ALL; "; fi
  if [ "${_DENV_S_CDPATH:-0}" != "1" ]; then _pa_ex="${_pa_ex}unset CDPATH; "; fi
  if [ -n "${_DENV_RESTORE:-}" ]; then _pa_ex="${_pa_ex}${_DENV_RESTORE}"; fi
  if [ "$_pr_env_mid" -ne 0 ]; then
    eval "_pa_en=\$VM_$_pr_env_mid"
    _pa_ei=0
    while [ "$_pa_ei" -lt "$_pa_en" ]; do
      eval "_pa_ek=\$VMK_${_pr_env_mid}_${_pa_ei}"
      eval "_pa_eu=\${__shimu_preu_${_pa_ei}:-0}"
      if [ "$_pa_eu" -eq 1 ]; then
        _pa_ex="${_pa_ex}unset ${_pa_ek}; "
      else
        eval "_pa_ev=\$__shimu_prev_${_pa_ei}"
        sh_sq_esc "$_pa_ev"
        _pa_ex="${_pa_ex}export ${_pa_ek}='${_shimu_q}'; "
      fi
      _pa_ei=$((_pa_ei + 1))
    done
  fi
  if [ -n "$_pa_ex" ]; then eval "$_pa_ex"; fi
  return 0
}

is_http_token_sh() {
  [ -n "$1" ] || return 1
  case $1 in
  *[!A-Za-z0-9!#\$%\&\'*+.^_\`\|~-]*) return 1 ;;
  esac
  return 0
}


validate_math_expr() {
  # Strict allowlist preventing awk/python3 code execution under --allow math-float
  _vm_s=$1
  str_trim_ws "$_vm_s"
  if [ -z "$RET" ]; then
    rerr "math/eval: empty expression"; return 1
  fi
  case $_vm_s in
  *[!0-9a-zA-Z.+*/%^,"()${WS}"-]*)
    rerr "math/eval: disallowed character in expression"; return 1
    ;;
  esac
  # Verify balanced parentheses so expressions cannot break out of awk (...) wrapper
  _vm_pdep=0; _vm_prem=$_vm_s
  while :; do
    _vm_pn=${_vm_prem%%[()]*}
    _vm_prem=${_vm_prem#"$_vm_pn"}
    [ -z "$_vm_prem" ] && break
    case $_vm_prem in
    '('*) _vm_pdep=$((_vm_pdep + 1)); _vm_prem=${_vm_prem#'('} ;;
    ')'*) _vm_pdep=$((_vm_pdep - 1)); _vm_prem=${_vm_prem#')'}
          if [ "$_vm_pdep" -lt 0 ]; then rerr "math/eval: unbalanced parentheses"; return 1; fi ;;
    esac
  done
  if [ "$_vm_pdep" -ne 0 ]; then rerr "math/eval: unbalanced parentheses"; return 1; fi
  # Validate every alphabetic identifier against math function/constant allowlist
  _vm_rem=$_vm_s
  _vm_prev=""
  while [ -n "$_vm_rem" ]; do
    _vm_non=${_vm_rem%%[a-zA-Z]*}
    if [ -n "$_vm_non" ]; then
      _vm_rem=${_vm_rem#"$_vm_non"}
      _vm_prev=${_vm_non#"${_vm_non%?}"}
    fi
    [ -z "$_vm_rem" ] && break
    _vm_id=${_vm_rem%%[!a-zA-Z0-9]*}
    _vm_rem=${_vm_rem#"$_vm_id"}
    case $_vm_id in
    sin|cos|tan|asin|acos|atan|atan2|sqrt|log|log10|exp|abs|fabs|floor|ceil|pow|int|min|max|pi|e|E)
      ;;
    [eE][0-9]*)
      _vm_erest=${_vm_id#?}
      case $_vm_erest in *[!0-9]*) rerr "math/eval: disallowed identifier '$_vm_id'"; return 1 ;; esac
      case $_vm_prev in
      [0-9.]) ;;
      *) rerr "math/eval: disallowed identifier '$_vm_id'"; return 1 ;;
      esac
      ;;
    *)
      rerr "math/eval: disallowed identifier '$_vm_id'"; return 1
      ;;
    esac
    _vm_prev="a"
  done
  return 0
}

validate_http_url() {
  # Only permit http:// and https:// URLs (blocks file://, gopher://, leading - flags)
  case $1 in
  [hH][tT][tT][pP]://*|[hH][tT][tT][pP][sS]://*) ;;
  *)
    rerr "$2: invalid URL (must start with http:// or https://)"
    return 1
    ;;
  esac
  case $1 in
  *"$NL"*|*"$CR"*)
    rerr "$2: invalid newline in URL"
    return 1
    ;;
  esac
  return 0
}

validate_b64_input() {
  # Strip whitespace and validate RFC 4648 base64 alphabet & padding
  _vb_rem=$1
  _vb_clean=""
  while [ -n "$_vb_rem" ]; do
    _vb_ch=${_vb_rem%%["$WS"]*}
    if [ -n "$_vb_ch" ]; then
      _vb_clean="${_vb_clean}${_vb_ch}"
      _vb_rem=${_vb_rem#"$_vb_ch"}
    fi
    [ -z "$_vb_rem" ] && break
    _vb_ws=${_vb_rem%%[!"$WS"]*}
    _vb_rem=${_vb_rem#"$_vb_ws"}
  done
  [ -z "$_vb_clean" ] && { RET=""; return 0; }
  case $_vb_clean in
  *[!A-Za-z0-9+/=]*) return 1 ;;
  esac
  _vb_len=${#_vb_clean}
  if [ $((_vb_len % 4)) -ne 0 ]; then return 1; fi
  # '=' may only appear as up to 2 trailing padding chars
  case $_vb_clean in
  *'='*[!=]*) return 1 ;;
  *'==='*)    return 1 ;;
  esac
  RET=$_vb_clean
  return 0
}

strip_trailing_nl_str() {
  _sn_s=$1
  while :; do
    case $_sn_s in
    *"$NL") _sn_s=${_sn_s%"$NL"} ;;
    *"$CR") _sn_s=${_sn_s%"$CR"} ;;
    *) break ;;
    esac
  done
  RET=$_sn_s
}

re_run_sh() {
  # re_run_sh <match|replace|findall> <pattern> <replacement> <text> -> RET = output, exit code of awk (2 = invalid pattern, RET = the reason)
  _rr_o=$(printf '%s %d %d\n%s%s%sx' "$1" "${#2}" "${#3}" "$2" "$3" "$4" | LC_ALL=C "$CAP_REGEX" '
# POSIX ERE matcher. It does not use the regex of awk. The match is the leftmost-longest match, as in `regexec`, and each error text is the text of glibc.
function bad(m) { BAD = m; I = N + 1; return 0 }
function node(k) { K[++NN] = k; CN[NN] = 0; return NN }
function chr_node(c,   n) { n = node("c"); HAS[n, c] = 1; NEG[n] = 0; return n }
function add_class(n, name,   i, c) {
  if (!(name in CLS)) return 0
  for (i = 1; i <= length(CLS[name]); i++) { c = substr(CLS[name], i, 1); HAS[n, c] = 1 }
  return 1
}
# The next token in a bracket expression. TK is its kind ("" at the end), TC its character, TL its length.
function br_tok(   c, d) {
  if (I > N) { TK = ""; TL = 0; return }
  c = substr(P, I, 1); TC = c; TL = 1; TK = "ch"
  if (c == "[") { d = substr(P, I + 1, 1); if (d == "." || d == "=" || d == ":") { TK = d; TC = d; TL = 2 } }
  else if (c == "-") TK = "-"
  else if (c == "]") TK = "]"
}
# One element of a bracket expression. EK is its kind ("ch", ".", "=" or ":"), EV its character or name.
function br_elem(hyphen,   k, c, i) {
  I += TL; k = TK
  if (k == "." || k == "=" || k == ":") {
    if (I > N) return bad(EBRACK)
    EV = ""
    for (i = 0; ; i++) {
      if (i >= 32) return bad(EBRACK)
      c = substr(P, I++, 1)
      if (I > N) return bad(EBRACK)
      if (c == k && substr(P, I, 1) == "]") break
      EV = EV c
    }
    I++; EK = k; return 1
  }
  if (k == "-" && !hyphen && substr(P, I, 1) != "]") return bad(I > N ? EBRACK : ERANGE)
  EK = "ch"; EV = TC; return 1
}
function p_bracket(   n, first, k1, v1, range, i) {
  n = node("c"); NEG[n] = 0
  if (substr(P, I, 1) == "^") { NEG[n] = 1; I++ }
  if (I > N) return bad("Invalid regular expression")
  br_tok(); if (TK == "]") TK = "ch"
  for (first = 1; ; first = 0) {
    if (!br_elem(first)) return 0
    k1 = EK; v1 = EV; range = 0; br_tok()
    if (k1 != ":" && k1 != "=") {
      if (TK == "") return bad(EBRACK)
      if (TK == "-") {
        I += TL; br_tok()
        if (TK == "") return bad(EBRACK)
        if (TK == "]") { I--; TK = "ch"; TC = "-"; TL = 1 } else range = 1
      }
    }
    if (range) {
      if (!br_elem(1)) return 0
      br_tok()
      if (EK == ":" || EK == "=") return bad(ERANGE)
      if (length(v1) != 1 || length(EV) != 1) return bad("Invalid collation character")
      if (ORD[v1] > ORD[EV]) return bad(ERANGE)
      for (i = ORD[v1]; i <= ORD[EV]; i++) HAS[n, CHR[i]] = 1
    } else if (k1 == ":") { if (!add_class(n, v1)) return bad("Invalid character class name") }
    else { if (length(v1) != 1) return bad("Invalid collation character"); HAS[n, v1] = 1 }
    if (TK == "") return bad(EBRACK)
    if (TK == "]") { I += TL; return n }
  }
}
function p_num(   c, v) {
  for (v = -1; ; ) {
    if (I > N) return -3
    c = substr(P, I, 1)
    if (c == "}" || c == ",") return v
    I++
    if (index("0123456789", c) == 0 || v == -2) v = -2
    else { v = (v == -1 ? 0 : v) * 10 + c; if (v > 32768) v = 32768 }
  }
}
function p_dup(a,   lo, hi, n) {
  lo = p_num()
  if (lo == -3) return bad("Unmatched \\{")
  if (lo == -1) { if (substr(P, I, 1) == ",") lo = 0; else return bad(EBR) }
  if (lo == -2) return bad(EBR)
  if (substr(P, I, 1) == ",") { I++; hi = p_num(); if (hi == -3) return bad("Unmatched \\{") } else hi = lo
  if (hi == -2 || (hi != -1 && lo > hi) || substr(P, I, 1) != "}") return bad(EBR)
  I++
  if (lo > 32767 || hi > 32767) return bad(EBIG)
  return rep(a, lo, hi)
}
function rep(a, lo, hi,   n) { n = node("*"); C[n, 1] = a; LO[n] = lo; HI[n] = hi; return n }
# One atom that is not a group. DUP is 0 if a quantifier cannot follow it.
function p_atom(c,   a) {
  DUP = 1
  if (c == "[") return p_bracket()
  if (c == ".") { a = node("c"); NEG[a] = 1; return a }
  if (c == "^" || c == "$") { a = node("@"); AK[a] = c; DUP = 0; return a }
  if (c == "*" || c == "+" || c == "?" || c == "{") return bad("Invalid preceding regular expression")
  if (c != "\\") return chr_node(c)
  if (I > N) return bad("Trailing backslash")
  c = substr(P, I++, 1)
  if (index("<>bB`\047", c)) { a = node("@"); AK[a] = c; DUP = 0; return a }
  if (index("wWsS", c)) {
    a = node("c"); NEG[a] = (c == "W" || c == "S")
    if (c == "w" || c == "W") { add_class(a, "alnum"); HAS[a, "_"] = 1 } else add_class(a, "space")
    return a
  }
  if (index("123456789", c)) return bad(c in CLOSED ? "back references are not available in the sh engine" : "Invalid back reference")
  return chr_node(c)
}
function add(n, c) { C[n, ++CN[n]] = c }
# The pattern. The open groups are on a stack and not in recursive calls, because the call stack of mawk is small.
function parse(   d, c, a, alt, seq, grp) {
  alt[0] = node("|"); seq[0] = node("&")
  for (d = 0; I <= N; ) {
    c = substr(P, I++, 1)
    if (c == "|") { add(alt[d], seq[d]); seq[d] = node("&"); continue }
    if (c == "(") { d++; grp[d] = ++NG; alt[d] = node("|"); seq[d] = node("&"); continue }
    if (c == ")" && d > 0) { add(alt[d], seq[d]); a = alt[d]; CLOSED[grp[d]] = 1; d--; DUP = 1 }
    else a = p_atom(c)
    while (DUP && I <= N && BAD == "") {
      c = substr(P, I, 1)
      if (c == "*") { I++; a = rep(a, 0, -1) }
      else if (c == "+") { I++; a = rep(a, 1, -1) }
      else if (c == "?") { I++; a = rep(a, 0, 1) }
      else if (c == "{") { I++; a = p_dup(a) }
      else break
    }
    if (BAD != "") return 0
    add(seq[d], a)
  }
  if (d > 0) return bad("Unmatched ( or \\(")
  add(alt[0], seq[0]); return alt[0]
}
# NFA states. ST is the kind, "c" (reads a character of set SS), "@" (condition SS), "e" (EN exits) or "F" (end of the match).
function state(k) { if (++NS > 100000) BAD = EBIG; ST[NS] = k; EN[NS] = 0; return NS }
function exit_to(s, t) { EX[s, ++EN[s]] = t }
function task(n, s, t) { WN[++WP] = n; WS[WP] = s; WT[WP] = t }
# Makes the states of the pattern. A task is a node of the pattern that must lead from the state s to the state t.
function build(top, first, last,   n, s, t, k, i, m) {
  WP = 0; task(top, first, last)
  while (WP > 0 && BAD == "") {
    n = WN[WP]; s = WS[WP]; t = WT[WP--]; k = K[n]
    if (k == "c" || k == "@") { m = state(k); SN[m] = t; exit_to(s, m); if (k == "c") SS[m] = n; else { SS[m] = AK[n]; COND = 1 } }
    else if (k == "|") for (i = 1; i <= CN[n]; i++) task(C[n, i], s, t)
    else if (k == "&") {
      if (CN[n] == 0) exit_to(s, t)
      for (i = 1; i <= CN[n]; i++) { m = i < CN[n] ? state("e") : t; task(C[n, i], s, m); s = m }
    } else {
      for (i = 1; i <= LO[n] && BAD == ""; i++) { m = state("e"); task(C[n, 1], s, m); s = m }
      if (HI[n] == -1) { m = state("e"); exit_to(s, m); task(C[n, 1], m, m); s = m }
      else for (; i <= HI[n] && BAD == ""; i++) { exit_to(s, t); m = state("e"); task(C[n, 1], s, m); s = m }
      exit_to(s, t)
    }
  }
}
function is_word(c) { return c != "" && ((c == "_") || index(CLS["alnum"], c) > 0) }
function holds(k, prev, c,   w) {
  if (k == "^" || k == "`") return prev == 0
  if (k == "$" || k == "\047") return c == ""
  w = is_word(c)
  if (k == "<") return prev != 2 && w
  if (k == ">") return prev == 2 && !w
  if (k == "b") return (prev == 2) != w
  return (prev == 2) == w
}
# DFA states, made when the text needs them. The key is "<search> <previous> <NFA states>". <previous> is 0 at the start of the text, 2 after a word character.
function dfa(key) {
  if (key in ID) return ID[key]
  if (ND >= 3000) { split("", ID); split("", KEY); split("", TR); split("", AC); ND = 0; GEN++ }
  KEY[++ND] = key; ID[key] = ND
  return ND
}
# One step from the DFA state d with the character c ("" at the end). The results are NX (next DFA state, 0 if none) and OK (a match ends before c).
function step(d, c,   f, nf, i, j, s, k, u, prev, out, stk, sp, gen, w) {
  nf = split(KEY[d], f, " "); u = f[1]; prev = f[2]; OK = 0; out = ""; MARK++
  sp = 0; for (i = nf; i >= 3; i--) stk[++sp] = f[i]
  while (sp > 0) {
    s = stk[sp--]
    if (SEEN[s] == MARK) continue
    SEEN[s] = MARK; k = ST[s]
    if (k == "c") { if (c != "" && (((SS[s], c) in HAS) != NEG[SS[s]]) && NEXT[SN[s]] != MARK) { NEXT[SN[s]] = MARK; out = out " " SN[s] } }
    else if (k == "e") { for (j = EN[s]; j >= 1; j--) stk[++sp] = EX[s, j] }
    else if (k == "@") { if (holds(SS[s], prev, c)) stk[++sp] = SN[s] }
    else OK = 1
  }
  if (u && NEXT[START] != MARK) out = out " " START
  gen = GEN; w = (COND && is_word(c)) ? 2 : 1
  NX = (out == "" || c == "") ? 0 : dfa(u " " w out)
  if (gen == GEN) { TR[d, c] = NX; AC[d, c] = OK }
}
# at(j) is the character j of the text, and slice(a, n) is a part of it. Some awks count from the start of the string in each substr.
# Thus the text has two windows. BL is a block of 8192 characters from BS to BE - 1, and CL has 128 characters of it from CS to CE - 1.
function block(a) { BS = a; BL = substr(S, a, 8192); BE = a + 8192; CS = CE = 0 }
function at(j) {
  if (j < CS || j >= CE) {
    if (j < BS || j >= BE) block(j)
    CS = j; CL = substr(BL, j - BS + 1, 128); CE = j + 128; if (CE > BE) CE = BE
  }
  return substr(CL, j - CS + 1, 1)
}
function slice(a, n) {
  if (n <= 0) return ""
  if (n > 8192) return substr(S, a, n)
  if (a < BS || a + n > BE) block(a)
  return substr(BL, a - BS + 1, n)
}
# lines() reads the rest of the input. It joins the lines in groups, because one long string that grows with each line needs quadratic time.
function lines(   line, t, i, n, k) {
  t = ""; n = 0; k = 0
  while ((getline line) > 0) {
    t = (k++ == 0) ? line : t "\n" line
    if (k == 256) { PART[++n] = t; k = 0; t = "" }
  }
  if (k > 0) PART[++n] = t
  for (; n > 1; n = k) {
    k = 0
    for (i = 1; i <= n; i += 2) { t = i < n ? PART[i] "\n" PART[i + 1] : PART[i]; PART[++k] = t }
  }
  return n ? PART[1] : ""
}
# scan(i, u). With u = 0 the result is the end of the longest match that starts at i. With u = 1 it is the first end of a match that starts at i or after it. The result is 0 if there is no match.
function scan(i, u,   d, j, c, e) {
  d = dfa(u " " (i == 1 ? 0 : (COND && is_word(at(i - 1))) ? 2 : 1) " " START); e = 0
  for (j = i; ; j++) {
    c = j > L ? "" : (j >= CS && j < CE) ? substr(CL, j - CS + 1, 1) : at(j)
    if ((d, c) in TR) { NX = TR[d, c]; OK = AC[d, c] } else step(d, c)
    if (OK) { e = j; if (u) return e }
    if (NX == 0) return e
    d = NX
  }
}
# The leftmost-longest match at i or after it. The result is 1 if there is one, with the start MS and the end ME.
function search(i,   j, e) {
  j = scan(i, 1); if (j == 0) return 0
  for (; i <= j; i++) { e = scan(i, 0); if (e) { MS = i; ME = e; return 1 } }
  return 0
}
BEGIN {
  for (i = 1; i < 256; i++) { CHR[i] = sprintf("%c", i); ORD[CHR[i]] = i }
  EBRACK = "Unmatched [, [^, [:, [., or [="; ERANGE = "Invalid range end"; EBR = "Invalid content of \\{\\}"; EBIG = "Regular expression too big"
  CLS["digit"] = "0123456789"; CLS["lower"] = "abcdefghijklmnopqrstuvwxyz"; CLS["upper"] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
  CLS["alpha"] = CLS["lower"] CLS["upper"]; CLS["alnum"] = CLS["alpha"] CLS["digit"]; CLS["xdigit"] = CLS["digit"] "abcdefABCDEF"
  CLS["blank"] = " \t"; CLS["space"] = " \t\n\r\f\v"; CLS["cntrl"] = CHR[127]; CLS["punct"] = ""
  for (i = 1; i < 32; i++) CLS["cntrl"] = CLS["cntrl"] CHR[i]
  for (i = 33; i < 127; i++) if (index(CLS["alnum"], CHR[i]) == 0) CLS["punct"] = CLS["punct"] CHR[i]
  CLS["graph"] = CLS["alnum"] CLS["punct"]; CLS["print"] = " " CLS["graph"]
  # For `findall` each match starts with ":", and each more line of the match starts with "+".
  # The input is the line "<mode> <pattern length> <replacement length>", then the pattern, the replacement, the text and an "x".
  getline line; split(line, f, " "); S = lines()
  P = substr(S, 1, f[2]); R = substr(S, f[2] + 1, f[3]); S = substr(S, f[2] + f[3] + 1); L = length(S) - 1; S = substr(S, 1, L); block(1)
  N = length(P); I = 1; BAD = ""; top = parse()
  if (BAD == "") { START = state("e"); s = state("F"); build(top, START, s) }
  if (BAD != "") { print BAD; exit 2 }
  if (f[1] == "match") exit (scan(1, 1) ? 10 : 11)
  off = 1; prev_ne = 0
  while (search(off)) {
    if (MS == off && ME == off && prev_ne) {
      if (off > L) break
      if (f[1] == "replace") printf "%s", at(off)
      off++; prev_ne = 0; continue
    }
    if (f[1] == "replace") printf "%s%s", slice(off, MS - off), R
    else { m = slice(MS, ME - MS); if (index(m, "\n")) gsub(/\n/, "\n+", m); print ":" m }
    if (ME == MS) {
      if (ME > L) { off = ME; break }
      if (f[1] == "replace") printf "%s", at(ME)
      off = ME + 1; prev_ne = 0
    } else { off = ME; prev_ne = 1 }
  }
  if (f[1] == "replace") printf "%sx", substr(S, off)
}
' 2>&1; printf '::%d' "$?")
  _rr_c=${_rr_o##*::}
  RET=${_rr_o%::*}
  if [ "$_rr_c" -ne 0 ]; then strip_trailing_nl_str "$RET"; fi
  return "$_rr_c"
}

is_sensitive_http_hdr_sh() {
  case $1 in
  [Aa][Uu][Tt][Hh][Oo][Rr][Ii][Zz][Aa][Tt][Ii][Oo][Nn]|[Cc][Oo][Oo][Kk][Ii][Ee]|[Pp][Rr][Oo][Xx][Yy]-[Aa][Uu][Tt][Hh][Oo][Rr][Ii][Zz][Aa][Tt][Ii][Oo][Nn]) return 0 ;;
  *) return 1 ;;
  esac
}

parse_http_origin_sh() {
  # parse_http_origin_sh <url> -> RET = "scheme|host|port" (lowercased, default port normalized)
  _po_u=$1
  _po_sch=$(printf '%s' "${_po_u%%://*}" | tr 'A-Z' 'a-z')
  _po_rest=${_po_u#*://}
  _po_auth=${_po_rest%%[/?#]*}
  case $_po_auth in *@*) _po_auth=${_po_auth#*@} ;; esac
  _po_def=80; [ "$_po_sch" = "https" ] && _po_def=443
  _po_host=$_po_auth; _po_port=$_po_def
  case $_po_auth in
  \[*\]:*) _po_host="${_po_auth%%\]:*}]"; _po_port=${_po_auth##*\]:} ;;
  \[*\])   _po_host=$_po_auth; _po_port=$_po_def ;;
  *:*)     _po_host=${_po_auth%:*}; _po_port=${_po_auth##*:} ;;
  esac
  _po_host=$(printf '%s' "$_po_host" | tr 'A-Z' 'a-z')
  RET="${_po_sch}|${_po_host}|${_po_port}"
}

same_http_origin_sh() {
  parse_http_origin_sh "$1"; _so_a=$RET
  parse_http_origin_sh "$2"; _so_b=$RET
  [ "$_so_a" = "$_so_b" ]
}

resolve_http_redir_sh() {
  # resolve_http_redir_sh <cur_url> <loc> -> RET=resolved http(s) URL or return 1
  _rr_cur=$1; _rr_loc=$2
  while :; do
    case $_rr_loc in
    ' '*|"$TAB"*) _rr_loc=${_rr_loc#?} ;;
    *' '|*"$TAB"|*"$CR") _rr_loc=${_rr_loc%?} ;;
    *) break ;;
    esac
  done
  [ -z "$_rr_loc" ] && return 1
  case $_rr_loc in *"$NL"*|*"$CR"*) return 1 ;; esac
  _rr_sch=${_rr_cur%%://*}
  _rr_rest=${_rr_cur#*://}
  _rr_auth=${_rr_rest%%[/?#]*}
  case $_rr_loc in
  [hH][tT][tT][pP]://*|[hH][tT][tT][pP][sS]://*) RET=$_rr_loc; return 0 ;;
  //*) RET="${_rr_sch}:${_rr_loc}"; return 0 ;;
  /*)  RET="${_rr_sch}://${_rr_auth}${_rr_loc}"; return 0 ;;
  \?*)
    _rr_path=${_rr_rest#"$_rr_auth"}
    _rr_path=${_rr_path%%[?#]*}
    [ -z "$_rr_path" ] && _rr_path="/"
    RET="${_rr_sch}://${_rr_auth}${_rr_path}${_rr_loc}"; return 0 ;;
  \#*)
    _rr_base=${_rr_cur%%#*}
    RET="${_rr_base}${_rr_loc}"; return 0 ;;
  esac
  _rr_pre=${_rr_loc%%[/?#]*}
  case $_rr_pre in *:*) return 1 ;; esac
  _rr_path=${_rr_rest#"$_rr_auth"}
  _rr_path=${_rr_path%%[?#]*}
  case $_rr_path in
  */*) _rr_dir="${_rr_path%/*}/" ;;
  *)   _rr_dir="/" ;;
  esac
  RET="${_rr_sch}://${_rr_auth}${_rr_dir}${_rr_loc}"
  return 0
}

parse_http_hdrs_file_sh() {
  # parse_http_hdrs_file_sh <hdr_file> -> RET = map of lowercase header -> value (joins duplicates with ", "; resets on new HTTP/ status line)
  mkm; _ph_m=$RET
  if [ -r "$1" ]; then
    while IFS= read -r _ph_ln || [ -n "$_ph_ln" ]; do
      case $_ph_ln in *"$CR") _ph_ln=${_ph_ln%"$CR"} ;; esac
      while :; do
        case $_ph_ln in ' '*|"$TAB"*) _ph_ln=${_ph_ln#?} ;; *) break ;; esac
      done
      case $_ph_ln in
      HTTP/*) mkm; _ph_m=$RET ;;
      *:*)
        _ph_k=${_ph_ln%%:*}
        _ph_v=${_ph_ln#*:}
        [ -z "$_ph_k" ] && continue
        # ASCII lowercase header name
        _ph_lk=""
        _ph_kr=$_ph_k
        while [ -n "$_ph_kr" ]; do
          _ph_kt=${_ph_kr#?}; _ph_kc=${_ph_kr%"$_ph_kt"}; _ph_kr=$_ph_kt
          case $_ph_kc in
          A) _ph_kc=a ;; B) _ph_kc=b ;; C) _ph_kc=c ;; D) _ph_kc=d ;; E) _ph_kc=e ;; F) _ph_kc=f ;;
          G) _ph_kc=g ;; H) _ph_kc=h ;; I) _ph_kc=i ;; J) _ph_kc=j ;; K) _ph_kc=k ;; L) _ph_kc=l ;;
          M) _ph_kc=m ;; N) _ph_kc=n ;; O) _ph_kc=o ;; P) _ph_kc=p ;; Q) _ph_kc=q ;; R) _ph_kc=r ;;
          S) _ph_kc=s ;; T) _ph_kc=t ;; U) _ph_kc=u ;; V) _ph_kc=v ;; W) _ph_kc=w ;; X) _ph_kc=x ;;
          Y) _ph_kc=y ;; Z) _ph_kc=z ;;
          esac
          _ph_lk="${_ph_lk}${_ph_kc}"
        done
        while :; do
          case $_ph_v in
          ' '*|"$TAB"*) _ph_v=${_ph_v#?} ;;
          *' '|*"$TAB"|*"$CR") _ph_v=${_ph_v%?} ;;
          *) break ;;
          esac
        done
        if mget "$_ph_m" "$_ph_lk"; then
          vget _ph_prev "$RET"
          mputs "$_ph_m" "$_ph_lk" "${_ph_prev}, ${_ph_v}"
        else
          mputs "$_ph_m" "$_ph_lk" "$_ph_v"
        fi
        ;;
      esac
    done < "$1"
  fi
  RET=$_ph_m
}

do_http_req_sh() {
  # do_http_req_sh <req_map_id> <caller_name>
  _hm=$1; _hcaller=$2
  if ! mget "$_hm" "url"; then
    rerr "${_hcaller}: missing required 'url' field"; return 1
  fi
  req_t "${_hcaller} url" "$RET" "S" || return 1
  vget _hurl "$RET"
  validate_http_url "$_hurl" "$_hcaller" || return 1
  _hmethod="GET"
  if mget "$_hm" "method"; then
    req_t "${_hcaller} method" "$RET" "S" || return 1
    vget _hmethod "$RET"
    case $_hmethod in
    -*) rerr "${_hcaller}: invalid HTTP method"; return 1 ;;
    esac
    if ! is_http_token_sh "$_hmethod"; then rerr "${_hcaller}: invalid HTTP method"; return 1; fi
  fi
  _hhas_body=0; _hbody=""
  if mget "$_hm" "body"; then
    req_t "${_hcaller} body" "$RET" "S" || return 1
    vget _hbody "$RET"; _hhas_body=1
  fi
  _hhdrs_mid=0
  if mget "$_hm" "headers"; then
    req_t "${_hcaller} headers" "$RET" "M" || return 1
    _hhdrs_raw=$RET
    mkm; _hhdrs_mid=$RET
    eval "_hhn=\$VM_$_hhdrs_raw"; _hhi=0
    while [ "$_hhi" -lt "$_hhn" ]; do
      eval "_hhk=\$VMK_${_hhdrs_raw}_${_hhi}; _hhvid=\$VMV_${_hhdrs_raw}_${_hhi}"
      case $_hhk in *"$NL"*|*"$CR"*) rerr "${_hcaller}: invalid newline in header"; return 1 ;; esac
      if ! is_http_token_sh "$_hhk"; then rerr "${_hcaller}: invalid header name"; return 1; fi
      v2s "$_hhvid" 0 || return 1
      _hhvs=$RET
      case $_hhvs in *"$NL"*|*"$CR"*) rerr "${_hcaller}: invalid newline in header"; return 1 ;; esac
      mputs "$_hhdrs_mid" "$_hhk" "$_hhvs"
      _hhi=$((_hhi + 1))
    done
  fi
  _hto_ms=0
  if mget "$_hm" "timeout_ms"; then
    req_t "${_hcaller} timeout_ms" "$RET" "I" || return 1
    vget _hto_ms "$RET"
    if [ "$_hto_ms" -le 0 ]; then rerr "${_hcaller}: timeout_ms must be > 0"; return 1; fi
  fi
  _hinc_hdrs=0; _hbody_bytes=0; _hout_file=""
  if mget "$_hm" "include_headers"; then
    req_t "${_hcaller} include_headers" "$RET" "B" || return 1
    vget _hinc_hdrs "$RET"
  fi
  if mget "$_hm" "body_bytes"; then
    req_t "${_hcaller} body_bytes" "$RET" "B" || return 1
    vget _hbody_bytes "$RET"
  fi
  if mget "$_hm" "out_file"; then
    req_t "${_hcaller} out_file" "$RET" "S" || return 1
    vget _hout_file "$RET"
    if [ -z "$_hout_file" ]; then rerr "${_hcaller}: out_file must not be empty"; return 1; fi
    req_cap "fs-write" || return 1
    req_fsr "$_hout_file" 1 || return 1
  fi
  if [ "$_hbody_bytes" -eq 1 ] && [ -n "$_hout_file" ]; then
    rerr "${_hcaller}: body_bytes and out_file are mutually exclusive"; return 1
  fi
  if [ -n "$_hout_file" ]; then
    if [ -d "$_hout_file" ]; then
      rerr "${_hcaller}: cannot write '${_hout_file}'"; return 1
    fi
    if command -v cat >/dev/null 2>&1; then
      _hcopy=cat
    elif command -v cp >/dev/null 2>&1; then
      _hcopy=cp
    else
      rerr "${_hcaller}: copy tools unavailable (need cat or cp)"; return 1
    fi
  fi
  _hwant_hdrs=0
  if [ "$_hinc_hdrs" -eq 1 ] || [ "$_hbody_bytes" -eq 1 ] || [ -n "$_hout_file" ]; then _hwant_hdrs=1; fi

  if ! mk_priv_tmpdir_sh "shimu_http_"; then
    rerr "${_hcaller}: cannot create temp file"; return 1
  fi
  _ht_dir=$RET
  _ht_body="${_ht_dir}/body"; _ht_in="${_ht_dir}/in"; _ht_err="${_ht_dir}/err"; _ht_hdr="${_ht_dir}/hdrs"
  if ! { true > "$_ht_body"; } 2>/dev/null || ! { true > "$_ht_err"; } 2>/dev/null || ! { true > "$_ht_hdr"; } 2>/dev/null || { [ "$_hhas_body" -eq 1 ] && ! { printf '%s' "$_hbody" > "$_ht_in"; } 2>/dev/null; }; then
    rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
    rerr "${_hcaller}: cannot create temp file"; return 1
  fi

  _hstatus=""; _hrc=1
  case $CAP_HTTP in
  curl)
    _chop=0; _ccur=$_hurl; _cmeth=$_hmethod; _chb=$_hhas_body; _cstrip=0
    while :; do
      { true > "$_ht_body"; true > "$_ht_hdr"; } 2>/dev/null || true
      set -- "${CAP_HTTP_BIN:-curl}" -sS -g --proto =http,https
      if [ "$_cmeth" = "HEAD" ]; then
        set -- "$@" -I -o /dev/null
      else
        if [ "$_cmeth" = "POST" ]; then
          [ "$_chb" -eq 0 ] && set -- "$@" --data-binary ""
        elif [ "$_cmeth" != "GET" ] || [ "$_chb" -eq 1 ]; then
          set -- "$@" -X "$_cmeth"
        fi
        set -- "$@" -o "$_ht_body"
      fi
      set -- "$@" -D "$_ht_hdr" -w '%{http_code}'
      if [ "$_hto_ms" -gt 0 ]; then
        set -- "$@" --max-time "$(printf '%d.%03d' "$((_hto_ms / 1000))" "$((_hto_ms % 1000))")"
      fi
      if [ "$_hhdrs_mid" -ne 0 ]; then
        eval "_hhn=\$VM_$_hhdrs_mid"; _hhi=0
        while [ "$_hhi" -lt "$_hhn" ]; do
          eval "_hhk=\$VMK_${_hhdrs_mid}_${_hhi}; _hhvid=\$VMV_${_hhdrs_mid}_${_hhi}"
          if [ "$_cstrip" -eq 1 ] && is_sensitive_http_hdr_sh "$_hhk"; then
            _hhi=$((_hhi + 1)); continue
          fi
          vget _hhvs "$_hhvid"
          set -- "$@" -H "${_hhk}: ${_hhvs}"
          _hhi=$((_hhi + 1))
        done
      fi
      if [ "$_chb" -eq 1 ] && [ "$_cmeth" != "HEAD" ]; then
        set -- "$@" --data-binary "@$_ht_in"
      fi
      set -- "$@" -- "$_ccur"
      _hstatus=$("$@" 2>"$_ht_err"); _hrc=$?
      if [ "$_hrc" -eq 0 ]; then
        case $_hstatus in
        301|302|303|307|308)
          _cloc=""
          while IFS= read -r _cln || [ -n "$_cln" ]; do
            case $_cln in *"$CR") _cln=${_cln%"$CR"} ;; esac
            trim_ht_sh "$_cln"; _ctrim=$RET
            case $_ctrim in
            HTTP/*) _cloc="" ;;
            [Ll][Oo][Cc][Aa][Tt][Ii][Oo][Nn]:*) _cloc=${_ctrim#*:} ;;
            esac
          done < "$_ht_hdr"
          if [ -n "$_cloc" ]; then
            if [ "$_chop" -ge 10 ]; then
              printf 'too many redirects\n' > "$_ht_err"; _hrc=1; break
            fi
            if ! resolve_http_redir_sh "$_ccur" "$_cloc"; then
              printf 'disallowed redirect scheme\n' > "$_ht_err"; _hrc=1; break
            fi
            _cnxt=$RET
            if ! same_http_origin_sh "$_ccur" "$_cnxt"; then _cstrip=1; fi
            _ccur=$_cnxt; _chop=$((_chop + 1))
            if [ "$_hstatus" = "303" ]; then
              if [ "$_cmeth" != "GET" ] && [ "$_cmeth" != "HEAD" ]; then _cmeth="GET"; fi
              _chb=0
            elif [ "$_cmeth" = "POST" ] && { [ "$_hstatus" = "301" ] || [ "$_hstatus" = "302" ]; }; then
              _cmeth="GET"; _chb=0
            fi
            continue
          fi
          ;;
        esac
      fi
      break
    done
    ;;
  python3)
    _hh_json="{}"
    if [ "$_hhdrs_mid" -ne 0 ]; then
      val_to_json "$_hhdrs_mid" || { rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true; return 1; }
      _hh_json=$RET
    fi
    _hp_hdrarg=""; [ "$_hwant_hdrs" -eq 1 ] && _hp_hdrarg=$_ht_hdr
    _hstatus=$("${CAP_HTTP_BIN:-python3}" -I -W ignore - "$_hurl" "$_hmethod" "$_hh_json" "$_hhas_body" "$_ht_in" "$_ht_body" "$_hto_ms" "$_hp_hdrarg" 2>"$_ht_err" <<'__SHIMU_PY_HTTP__'
import json, sys, urllib.request, urllib.error, urllib.parse
url, method, hjson, has_body, in_path, out_path, to_ms, hdr_path = sys.argv[1:]
hdrs = {str(k): str(v) for k, v in json.loads(hjson).items()}
if has_body == "1":
    with open(in_path, "rb") as f:
        data = f.read()
else:
    data = None
kw = {}
if int(to_ms) > 0:
    kw["timeout"] = int(to_ms) / 1000.0
class NR(urllib.request.HTTPRedirectHandler):
    def http_error_301(self, r, fp, c, m, h):
        return fp
    http_error_302 = http_error_303 = http_error_307 = http_error_308 = http_error_301
def dump_h(hm):
    if hdr_path:
        with open(hdr_path, "wb") as hf:
            for k, v in hm.items():
                hf.write((str(k) + ": " + str(v) + "\n").encode("latin1", "replace"))
op = urllib.request.build_opener(NR())
cur_u, cur_m, cur_d, cur_h, hop = url, method, data, dict(hdrs), 0
while True:
    req = urllib.request.Request(cur_u, data=cur_d, headers=cur_h, method=cur_m)
    try:
        resp = op.open(req, **kw)
        st, rh, rb = resp.status, resp.headers, resp.read()
        resp.close()
    except urllib.error.HTTPError as e:
        st, rh, rb = e.code, e.headers, e.read()
        e.close()
    loc = rh.get("Location") if rh is not None else None
    if loc and st in (301, 302, 303, 307, 308):
        if hop >= 10:
            raise urllib.error.URLError("too many redirects")
        loc = loc.strip()
        if "\r" in loc or "\n" in loc:
            raise urllib.error.URLError("disallowed redirect scheme")
        nxt = urllib.parse.urljoin(cur_u, loc)
        if not nxt.lower().startswith(("http://", "https://")):
            raise urllib.error.URLError("disallowed redirect scheme")
        p1, p2 = urllib.parse.urlsplit(cur_u), urllib.parse.urlsplit(nxt)
        o1 = (p1.scheme.lower(), (p1.hostname or "").lower(), p1.port or (443 if p1.scheme.lower() == "https" else 80))
        o2 = (p2.scheme.lower(), (p2.hostname or "").lower(), p2.port or (443 if p2.scheme.lower() == "https" else 80))
        if o1 != o2:
            cur_h = {k: v for k, v in cur_h.items() if k.lower() not in ("authorization", "cookie", "proxy-authorization")}
        cur_u = nxt
        hop += 1
        if st == 303:
            if cur_m not in ("GET", "HEAD"):
                cur_m = "GET"
            cur_d = None
            cur_h = {k: v for k, v in cur_h.items() if k.lower() != "content-length"}
        elif st in (301, 302) and cur_m == "POST":
            cur_m = "GET"
            cur_d = None
            cur_h = {k: v for k, v in cur_h.items() if k.lower() != "content-length"}
        continue
    if rh is not None:
        dump_h(rh)
    with open(out_path, "wb") as f:
        f.write(b"" if cur_m == "HEAD" else rb)
    print(st)
    break
__SHIMU_PY_HTTP__
    ); _hrc=$?
    ;;
  wget)
    _whop=0; _wcur=$_hurl; _wmeth=$_hmethod; _whb=$_hhas_body; _wstrip=0
    while :; do
      set -- "${CAP_HTTP_BIN:-wget}" -q -S --tries=1 --max-redirect=0 -O "$_ht_body" --method="$_wmeth"
      if [ "$_hto_ms" -gt 0 ]; then
        set -- "$@" --timeout="$(printf '%d.%03d' "$((_hto_ms / 1000))" "$((_hto_ms % 1000))")"
      fi
      if [ "$_hhdrs_mid" -ne 0 ]; then
        eval "_hhn=\$VM_$_hhdrs_mid"; _hhi=0
        while [ "$_hhi" -lt "$_hhn" ]; do
          eval "_hhk=\$VMK_${_hhdrs_mid}_${_hhi}; _hhvid=\$VMV_${_hhdrs_mid}_${_hhi}"
          if [ "$_wstrip" -eq 1 ] && is_sensitive_http_hdr_sh "$_hhk"; then
            _hhi=$((_hhi + 1)); continue
          fi
          vget _hhvs "$_hhvid"
          set -- "$@" --header="${_hhk}: ${_hhvs}"
          _hhi=$((_hhi + 1))
        done
      fi
      [ "$_whb" -eq 1 ] && set -- "$@" --body-file="$_ht_in"
      set -- "$@" --content-on-error -- "$_wcur"
      "$@" 2>"$_ht_err"; _hrc=$?
      _hstatus=""; _wloc=""
      while IFS= read -r _wln || [ -n "$_wln" ]; do
        case $_wln in *"$CR") _wln=${_wln%"$CR"} ;; esac
        trim_ht_sh "$_wln"; _wtrim=$RET
        case $_wtrim in
        HTTP/*' '[0-9][0-9][0-9]*)
          _wt=${_wtrim#* }; _wcode=${_wt%% *}
          case $_wcode in
          [1-9][0-9][0-9]) _hstatus=$_wcode; _wloc="" ;;
          esac
          ;;
        [Ll][Oo][Cc][Aa][Tt][Ii][Oo][Nn]:*)
          _wloc=${_wtrim#*:}
          ;;
        esac
      done < "$_ht_err"
      case $_hstatus in
      301|302|303|307|308)
        if [ -n "$_wloc" ]; then
          if [ "$_whop" -ge 10 ]; then
            printf 'too many redirects\n' > "$_ht_err"; _hrc=1; break
          fi
          if ! resolve_http_redir_sh "$_wcur" "$_wloc"; then
            printf 'disallowed redirect scheme\n' > "$_ht_err"; _hrc=1; break
          fi
          _wnxt=$RET
          if ! same_http_origin_sh "$_wcur" "$_wnxt"; then _wstrip=1; fi
          _wcur=$_wnxt; _whop=$((_whop + 1))
          if [ "$_hstatus" = "303" ]; then
            if [ "$_wmeth" != "GET" ] && [ "$_wmeth" != "HEAD" ]; then _wmeth="GET"; fi
            _whb=0
          elif [ "$_wmeth" = "POST" ] && { [ "$_hstatus" = "301" ] || [ "$_hstatus" = "302" ]; }; then
            _wmeth="GET"; _whb=0
          fi
          continue
        fi
        ;;
      esac
      if [ "$_hrc" -eq 8 ] && is_int "$_hstatus" && [ "$_hstatus" -ge 300 ]; then _hrc=0; fi
      if [ "$_hwant_hdrs" -eq 1 ] && [ "$_hrc" -eq 0 ]; then
        _ht_hdr=$_ht_err
      fi
      break
    done
    ;;
  esac

  if [ "$_hrc" -ne 0 ] || ! is_int "$_hstatus"; then
    read_file_exact "$_ht_err"; strip_trailing_nl_str "$RET"; _hemsg=$RET
    rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
    rerr "${_hcaller}: ${_hemsg:-request failed}"
    return 1
  fi
  _hres_hdrs=0
  if [ "$_hwant_hdrs" -eq 1 ]; then
    parse_http_hdrs_file_sh "$_ht_hdr"
    _hres_hdrs=$RET
  fi
  if [ -n "$_hout_file" ]; then
    _hbytes=""
    if command -v wc >/dev/null 2>&1; then
      _hbytes=$(wc -c < "$_ht_body" 2>/dev/null || true)
      str_trim_ws "$_hbytes"; _hbytes=$RET
      is_int "$_hbytes" || _hbytes=""
    fi
    if [ -z "$_hbytes" ] && command -v python3 >/dev/null 2>&1; then
      _hbytes=$(python3 -I -W ignore -c 'import os,sys; print(os.path.getsize(sys.argv[1]))' "$_ht_body" 2>/dev/null || true)
      is_int "$_hbytes" || _hbytes=""
    fi
    if [ -z "$_hbytes" ] && command -v cksum >/dev/null 2>&1; then
      _hck=$(cksum < "$_ht_body" 2>/dev/null || true)
      set -- $_hck
      [ -n "${2:-}" ] && is_int "$2" && _hbytes=$2
    fi
    if [ -z "$_hbytes" ] && [ ! -s "$_ht_body" ]; then
      _hbytes=0
    fi
    if [ -z "$_hbytes" ]; then
      rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
      rerr "${_hcaller}: cannot determine response byte count (wc/python3/cksum unavailable)"; return 1
    fi
    if ! (
      if [ "$_hcopy" = cat ]; then
        cat < "$_ht_body" > "$_hout_file"
      else
        cp -- "$_ht_body" "$_hout_file"
      fi
    ) 2>/dev/null; then
      rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
      rerr "${_hcaller}: cannot write '${_hout_file}'"; return 1
    fi
    rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
    mkm; _hresm=$RET
    mputi "$_hresm" "status" "$_hstatus"
    mput "$_hresm" "headers" "$_hres_hdrs"
    mputs "$_hresm" "body" ""
    mputi "$_hresm" "bytes" "$_hbytes"
    RET=$_hresm; return 0
  fi
  if [ "$_hbody_bytes" -eq 1 ]; then
    _hbytes=""
    if command -v wc >/dev/null 2>&1; then
      _hbytes=$(wc -c < "$_ht_body" 2>/dev/null || true)
      str_trim_ws "$_hbytes"; _hbytes=$RET
      is_int "$_hbytes" || _hbytes=""
    fi
    if [ -z "$_hbytes" ] && command -v python3 >/dev/null 2>&1; then
      _hbytes=$(python3 -I -W ignore -c 'import os,sys; print(os.path.getsize(sys.argv[1]))' "$_ht_body" 2>/dev/null || true)
      is_int "$_hbytes" || _hbytes=""
    fi
    if [ -z "$_hbytes" ] && command -v cksum >/dev/null 2>&1; then
      _hck=$(cksum < "$_ht_body" 2>/dev/null || true)
      set -- $_hck
      [ -n "${2:-}" ] && is_int "$2" && _hbytes=$2
    fi
    if [ -z "$_hbytes" ] && [ ! -s "$_ht_body" ]; then
      _hbytes=0
    fi
    if [ -n "$_hbytes" ] && [ "$_hbytes" -gt 16777216 ]; then
      rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
      rerr "${_hcaller}: binary response exceeds 16 MiB limit"; return 1
    fi
    _hb_ok=0; _hbraw=""
    if [ ! -s "$_ht_body" ]; then
      _hb_ok=1
    elif command -v od >/dev/null 2>&1; then
      if _hbraw=$(od -An -t u1 -v < "$_ht_body" 2>/dev/null); then _hb_ok=1; fi
    elif command -v python3 >/dev/null 2>&1; then
      if _hbraw=$(python3 -I -W ignore -c 'import sys; d=open(sys.argv[1],"rb").read(); print(" ".join(str(b) for b in d))' "$_ht_body" 2>/dev/null); then _hb_ok=1; fi
    fi
    rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
    if [ "$_hb_ok" -ne 1 ]; then
      rerr "${_hcaller}: binary response decoding requires od or python3"; return 1
    fi
    mkl; _hbl=$RET; _hbcnt=0
    for _hbv in $_hbraw; do
      _hbcnt=$((_hbcnt + 1))
      if [ "$_hbcnt" -gt 16777216 ]; then
        rerr "${_hcaller}: binary response exceeds 16 MiB limit"; return 1
      fi
      lpushi "$_hbl" "$_hbv"
    done
    mkm; _hresm=$RET
    mputi "$_hresm" "status" "$_hstatus"
    mput "$_hresm" "headers" "$_hres_hdrs"
    mput "$_hresm" "body" "$_hbl"
    RET=$_hresm; return 0
  fi
  read_file_exact "$_ht_body"; _hresp=$RET
  rm -rf -- "$_ht_dir" 2>/dev/null || /bin/rm -rf -- "$_ht_dir" 2>/dev/null || true
  mkm; _hresm=$RET
  mputi "$_hresm" "status" "$_hstatus"
  [ "$_hres_hdrs" -ne 0 ] && mput "$_hresm" "headers" "$_hres_hdrs"
  mputs "$_hresm" "body" "$_hresp"
  RET=$_hresm; return 0
}

is_root_or_dot_sh() {
  # is_root_or_dot_sh <path>: true for `/`, `.`, `..`, a path that ends in `/.` or `/..`, and each other name of `/`.
  # A removal of one of these deletes files that the caller did not name. Some versions of `rm` do not refuse them.
  _rod=$1
  [ -n "$_rod" ] || return 1
  while :; do case $_rod in ?*/) _rod=${_rod%/} ;; *) break ;; esac; done
  case $_rod in /|.|..|*/.|*/..) return 0 ;; esac
  [ ! -L "$_rod" ] && [ "$_rod" -ef / ] 2>/dev/null
}

path_hidden_sh() {
  # path_hidden_sh <path>: true if a directory in the path does not permit a search. `-e` is false for such a path also when it exists.
  _phs=$1
  while :; do
    while :; do case $_phs in ?*/) _phs=${_phs%/} ;; *) break ;; esac; done
    case $_phs in
    ''|/) return 1 ;;
    */*) _phs=${_phs%/*}; _phs=${_phs:-/} ;;
    *) [ ! -x . ]; return ;;
    esac
    if [ -d "$_phs" ]; then [ ! -x "$_phs" ]; return; fi
  done
}

proc_exec_sh() {
  # proc_exec_sh <argv...>: replaces this shell with the program. If it cannot start, the message and the exit code are the same as in the C engine.
  _px_e="No such file or directory"
  case $1 in
  '') ;;
  */*)
    if [ -f "$1" ] && [ -x "$1" ]; then exec "$@"; fi
    if [ -e "$1" ]; then _px_e="Permission denied"; fi ;;
  *)
    _px_ifs=$IFS; IFS=:; set -f
    for _px_d in $PATH; do
      _px_f="${_px_d:-.}/$1"
      if [ -f "$_px_f" ]; then
        if [ -x "$_px_f" ]; then set +f; IFS=$_px_ifs; exec "$@"; fi
        _px_e="Permission denied"
      fi
    done
    set +f; IFS=$_px_ifs ;;
  esac
  printf "proc/run: exec failed for '%s': %s\n" "$1" "$_px_e" >&2
  exit 127
}

is_link_with_slash_sh() {
  # `link/` is the directory behind the link, but `rmdir` cannot remove it by that name
  case $1 in ?*/) ;; *) return 1 ;; esac
  _lws=$1
  while :; do case $_lws in ?*/) _lws=${_lws%/} ;; *) break ;; esac; done
  [ -L "$_lws" ]
}

call_builtin_caps() {
  # call_builtin_caps <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Self-Compilation APIs ----
  self/emit-c)
    ac 0 0 || return 1
    _cs=$(emit_c_source; printf x)
    mks "${_cs%x}"; return 0
    ;;
  self/compile)
    ac 0 1 || return 1
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" S || return 1
      vget _outp "$_v1"
    else
      req_cap "c-compiler" || return 1
      req_cap "fs-write" || return 1
      req_fsr "${TMPDIR:-/tmp}" 1 || return 1
      mk_priv_tmpdir_sh "shimu_native_" || { rerr "self/compile: failed to create temp dir"; return 1; }
      _outp="${RET}/shimu-native"
    fi
    do_self_compile "$_outp"
    return $?
    ;;
  self/install)
    ac 0 1 || return 1
    req_cap "c-compiler" || return 1
    req_cap "fs-write" || return 1
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" S || return 1
      vget _outp "$_v1"
      do_self_compile "$_outp"
      return $?
    elif [ -n "${SHIMU_NATIVE_BIN:-}" ]; then
      do_self_compile "$SHIMU_NATIVE_BIN"
      return $?
    else
      default_install_dir
      _si_dir=$RET
      req_fsr "$_si_dir" 1 || return 1
      req_fsr "${_si_dir%/}/shimu" 0 || return 1
      req_fsr "${_si_dir%/}/shimu" 1 || return 1
      req_fsr "${_si_dir%/}/shimu-native" 0 || return 1
      req_fsr "${_si_dir%/}/shimu-native" 1 || return 1
      install_script_to "$_si_dir" || return 1
      _si_script=$RET
      do_self_compile "${_si_dir%/}/shimu-native" || return 1
      _si_map=$RET
      mputs "$_si_map" "script" "$_si_script"
      RET=$_si_map
      return 0
    fi
    ;;

  # ---- Capability APIs: exec ----
  sh/exec)
    req1_cap_sh "sh/exec" "exec" "S" || return 1
    vget _cmd "$_v1"
    _out=$(
      set -- "$_cmd"
      ipc_close_in_subshell_sh
      restore_caller_env_sh
      # The inner shell writes "Killed" and other such messages, and they are not part of the output
      ( ( exec sh -c "$1" 2>&1 ); exit $? ) 2>/dev/null
      _ec=$?
      printf '::%d' "$_ec"
    )
    _ec=${_out##*::}
    _out=${_out%::*}
    mkm; _rm=$RET
    mputi "$_rm" "code" "$_ec"
    mputs "$_rm" "out" "$_out"
    RET=$_rm; return 0
    ;;
  proc/run)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    rt "$_v1" L || return 1
    _optm=0
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" M || return 1
      _optm=$_v2
    fi
    run_proc_sh "$_v1" "$_optm"
    return $?
    ;;

  # ---- Capability APIs: math-float ----
  math/eval)
    req1_cap_sh "math/eval" "math-float" "S" || return 1
    vget _expr "$_v1"
    validate_math_expr "$_expr" || return 1
    case $CAP_MATH in
    awk|gawk|mawk)
      _mout=$("$CAP_MATH" "function abs(x){return x<0?-x:x} function fabs(x){return x<0?-x:x} function floor(x){return (x>=0||x==int(x))?int(x):int(x)-1} function ceil(x){return (x<=0||x==int(x))?int(x):int(x)+1} function pow(a,b){return a^b} function min(a,b){return a<b?a:b} function max(a,b){return a>b?a:b} function tan(x){return sin(x)/cos(x)} function log10(x){return log(x)/log(10)} function asin(x){return atan2(x,sqrt(1-x*x))} function acos(x){return atan2(sqrt(1-x*x),x)} BEGIN { pi = 3.14159265358979323846; e = 2.71828182845904523536; E = e; printf \"%.12g\", ($_expr) }" 2>&1) || { rerr "math/eval: $_mout"; return 1; }
      ;;
    python3)
      _mout=$(python3 -I -W ignore -c '
import ast, math, operator, sys
FNS = {k: getattr(math, k) for k in ("sin","cos","tan","asin","acos","atan","atan2","sqrt","log","log10","exp","fabs","floor","ceil","pow") if hasattr(math, k)}
FNS.update({"abs": abs, "int": int, "min": min, "max": max})
CONSTS = {"pi": math.pi, "e": math.e, "E": math.e}
OPS = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul, ast.Div: operator.truediv, ast.Mod: operator.mod, ast.Pow: math.pow}
UOPS = {ast.UAdd: operator.pos, ast.USub: operator.neg}
def ev(n):
  if isinstance(n, ast.Expression): return ev(n.body)
  if isinstance(n, ast.Constant) and isinstance(n.value, (int, float)) and not isinstance(n.value, bool): return n.value
  if isinstance(n, ast.Name) and n.id in CONSTS: return CONSTS[n.id]
  if isinstance(n, ast.UnaryOp) and type(n.op) in UOPS: return UOPS[type(n.op)](ev(n.operand))
  if isinstance(n, ast.BinOp) and type(n.op) in OPS: return OPS[type(n.op)](ev(n.left), ev(n.right))
  if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id in FNS and not n.keywords: return FNS[n.func.id](*[ev(a) for a in n.args])
  raise ValueError("unsupported math expression")
print("{:.12g}".format(ev(ast.parse(sys.argv[1].replace("^", "**"), mode="eval"))))
' "$_expr" 2>&1) || { rerr "math/eval: $_mout"; return 1; }
      ;;
    bc)
      _bc_pre='scale=10
pi=4*a(1)
e=e(1)
define sin(x){return s(x)}
define cos(x){return c(x)}
define exp(x){return e(x)}
define log(x){return l(x)}
define atan(x){return a(x)}
define tan(x){return s(x)/c(x)}
define log10(x){return l(x)/l(10)}
define abs(x){if(x<0)return -x;return x}
define fabs(x){if(x<0)return -x;return x}
define min(a,b){if(a<b)return a;return b}
define max(a,b){if(a>b)return a;return b}
define int(x){auto s;s=scale;scale=0;x=x/1;scale=s;return x}
define floor(x){auto i;i=int(x);if(x<0&&x!=i)return i-1;return i}
define ceil(x){auto i;i=int(x);if(x>0&&x!=i)return i+1;return i}
define pow(a,b){if(b==int(b))return a^int(b);return e(b*l(a))}
define asin(x){if(x==1)return 2*a(1);if(x==-1)return -2*a(1);return a(x/sqrt(1-x*x))}
define acos(x){return 2*a(1)-asin(x)}'
      _mout=$(printf '%s\n%s\n' "$_bc_pre" "$_expr" | bc -l 2>&1) || { rerr "math/eval: $_mout"; return 1; }
      case $_mout in
      ''|*[!0-9.\\${WS}-]*) rerr "math/eval: ${_mout:-empty result}"; return 1 ;;
      esac
      ;;
    esac
    mks "$_mout"; return 0
    ;;

  # ---- Capability APIs: json-query ----
  json/query)
    req2_cap_sh "json/query" "json-query" "S" "S" || return 1
    vget2 _js "$_v1" _jq "$_v2"
    case $CAP_JSON_Q in
    jq)
      _jout=$(printf '%s' "$_js" | jq -r -- "$_jq" 2>&1) || { rerr "json/query: $_jout"; return 1; }
      ;;
    python3)
      _jout=$(python3 -I -W ignore -c '
import json, sys, re
obj = json.loads(sys.argv[1])
q = sys.argv[2].strip()
if q.startswith("."): q = q[1:]
for tok in [t for t in re.split(r"\.|\[|\]", q) if t]:
  if obj is None:
      break
  if isinstance(obj, list):
      idx = int(tok)
      obj = obj[idx] if -len(obj) <= idx < len(obj) else None
  elif isinstance(obj, dict):
      obj = obj.get(tok, None)
  else:
      raise TypeError("cannot index non-container")
print(obj if isinstance(obj, str) else json.dumps(obj))
' "$_js" "$_jq" 2>&1) || { rerr "json/query: $_jout"; return 1; }
      ;;
    esac
    mks "$_jout"; return 0
    ;;

  # ---- Capability APIs: regex ----
  re/match?)
    req2_cap_sh "re/match?" "regex" "S" "S" || return 1
    vget2 _pat "$_v1" _txt "$_v2"
    re_run_sh match "$_pat" "" "$_txt"
    case $? in
    10) RET=$V_TRUE; return 0 ;;
    11) RET=$V_FALSE; return 0 ;;
    *) rerr "re/match?: invalid regex: $RET"; return 1 ;;
    esac
    ;;
  re/replace)
    ac 3 3 || return 1
    req_cap "regex" || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    rt "$_v3" S || return 1
    eval "_pat=\$VV_$_v1; _rep=\$VV_$_v2; _txt=\$VV_$_v3"
    re_run_sh replace "$_pat" "$_rep" "$_txt" || { rerr "re/replace: invalid regex: $RET"; return 1; }
    mks "${RET%x}"; return 0
    ;;

  # ---- Pure-Core / Accelerated Crypto Hash ----
  hash/sha256)
    req1_bcap_sh "hash/sha256" "crypto-hash" "S" || return 1
    vget _txt "$_v1"
    get_cap_provider "crypto-hash"; _ch_prov=$RET
    if [ "${#_txt}" -gt 256 ] && [ "$_ch_prov" != "builtin" ] && [ -n "$_ch_prov" ]; then
      case $_ch_prov in
      sha256sum) _h=$(printf '%s' "$_txt" | sha256sum); _h=${_h%% *} ;;
      shasum)    _h=$(printf '%s' "$_txt" | shasum -a 256); _h=${_h%% *} ;;
      openssl)   _h=$(printf '%s' "$_txt" | openssl dgst -sha256 -r); _h=${_h%% *} ;;
      python3)   _h=$(printf '%s' "$_txt" | python3 -I -W ignore -c 'import hashlib, sys; print(hashlib.sha256(sys.stdin.buffer.read()).hexdigest())') ;;
      esac
    else
      sha256_str_pure_sh "$_txt"; _h=$RET
    fi
    mks "$_h"; return 0
    ;;

  # ---- Pure-Core / Accelerated Base64 ----
  b64/encode)
    req1_bcap_sh "b64/encode" "base64" "S" || return 1
    vget _txt "$_v1"
    get_cap_provider "base64"; _b6_prov=$RET
    if [ "${#_txt}" -gt 4096 ] && [ "$_b6_prov" != "builtin" ] && [ -n "$_b6_prov" ]; then
      case $_b6_prov in
      base64)  _bo=$(printf '%s' "$_txt" | base64 | tr -d '\n\r') ;;
      openssl) _bo=$(printf '%s' "$_txt" | openssl base64 -A) ;;
      python3) _bo=$(printf '%s' "$_txt" | python3 -I -W ignore -c 'import base64, sys; print(base64.b64encode(sys.stdin.buffer.read()).decode())') ;;
      esac
    else
      b64_encode_str_pure_sh "$_txt"; _bo=$RET
    fi
    mks "$_bo"; return 0
    ;;
  b64/decode)
    req1_bcap_sh "b64/decode" "base64" "S" || return 1
    vget _txt "$_v1"
    if ! validate_b64_input "$_txt"; then
      rerr "b64/decode: invalid base64 input"
      return 1
    fi
    get_cap_provider "base64"; _b6_prov=$RET
    if [ "${#_txt}" -gt 4096 ] && [ "$_b6_prov" != "builtin" ] && [ -n "$_b6_prov" ]; then
      case $_b6_prov in
      base64)
        if command -v tr >/dev/null 2>&1; then
          _bflag="-d"
          printf 'YQ==' | base64 -d >/dev/null 2>&1 || _bflag="-D"
          if [ -n "$(printf '%s' "$_txt" | base64 "$_bflag" 2>/dev/null | tr -dc '\000' | tr '\000' 'X')" ]; then
            rerr "b64/decode: NUL byte not allowed in str; use b64/decode-bytes"; return 1
          fi
          _bo=$(printf '%s' "$_txt" | base64 "$_bflag" 2>&1; _brc=$?; printf '::%d' "$_brc")
        else
          b64_decode_str_pure_sh "$_txt" || return 1
          mks "$RET"; return 0
        fi
        ;;
      openssl)
        if command -v tr >/dev/null 2>&1; then
          if [ -n "$(printf '%s' "$_txt" | openssl base64 -d -A 2>/dev/null | tr -dc '\000' | tr '\000' 'X')" ]; then
            rerr "b64/decode: NUL byte not allowed in str; use b64/decode-bytes"; return 1
          fi
          _bo=$(printf '%s' "$_txt" | openssl base64 -d -A 2>&1; _brc=$?; printf '::%d' "$_brc")
        else
          b64_decode_str_pure_sh "$_txt" || return 1
          mks "$RET"; return 0
        fi
        ;;
      python3)
        _bo=$(printf '%s' "$_txt" | python3 -I -W ignore -c 'import base64, sys; raw = base64.b64decode(b"".join(sys.stdin.buffer.read().split()), validate=True); (sys.exit(3) if b"\x00" in raw else sys.stdout.buffer.write(raw))' 2>&1; _brc=$?; printf '::%d' "$_brc")
        ;;
      esac
      _brc=${_bo##*::}
      _bo=${_bo%::*}
      if [ "$_brc" -eq 3 ]; then
        rerr "b64/decode: NUL byte not allowed in str; use b64/decode-bytes"
        return 1
      fi
      if [ "$_brc" -ne 0 ]; then
        strip_trailing_nl_str "$_bo"
        rerr "b64/decode: invalid base64 input: $RET"
        return 1
      fi
      mks "$_bo"; return 0
    fi
    b64_decode_str_pure_sh "$_txt" || return 1
    mks "$RET"; return 0
    ;;

  # ---- Capability APIs: http ----
  http/get)
    req1_cap_sh "http/get" "http" "S" || return 1
    vget _url "$_v1"
    validate_http_url "$_url" "http/get" || return 1
    case $CAP_HTTP in
    curl)    _ho=$(curl -fsSLg --proto =http,https --proto-redir =http,https -- "$_url" 2>&1; _hrc=$?; printf '::%d' "$_hrc") ;;
    wget)
      mkm; _wrm=$RET
      mputs "$_wrm" "url" "$_url"
      do_http_req_sh "$_wrm" "http/get" || return 1
      _wrm=$RET; mget "$_wrm" "status"; vget _wst "$RET"
      if [ "$_wst" -ge 400 ]; then rerr "http/get: HTTP $_wst"; return 1; fi
      mget "$_wrm" "body"; return 0
      ;;
    python3) _ho=$(py_http_simple_sh "$_url" 2>&1; _hrc=$?; printf '::%d' "$_hrc") ;;
    esac
    _hrc=${_ho##*::}
    _ho=${_ho%::*}
    if [ "$_hrc" -ne 0 ]; then
      strip_trailing_nl_str "$_ho"
      rerr "http/get: $RET"; return 1
    fi
    mks "$_ho"; return 0
    ;;
  http/post)
    ac 2 3 || return 1
    req_cap "http" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _url "$_v1" _body "$_v2"
    validate_http_url "$_url" "http/post" || return 1
    _ct="application/json"
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"; rt "$_v3" S || return 1
      vget _ct "$_v3"
    fi
    case $_ct in
    *"$NL"*|*"$CR"*) rerr "http/post: invalid newline in content-type"; return 1 ;;
    esac
    case $CAP_HTTP in
    curl)    _ho=$(printf '%s' "$_body" | curl -fsSLg --proto =http,https --proto-redir =http,https -H "Content-Type: $_ct" --data-binary @- -- "$_url" 2>&1; _hrc=$?; printf '::%d' "$_hrc") ;;
    wget)
      mkm; _wrm=$RET; mkm; _whm=$RET
      mputs "$_whm" "Content-Type" "$_ct"
      mputs "$_wrm" "method" "POST"
      mputs "$_wrm" "url" "$_url"
      mputs "$_wrm" "body" "$_body"
      mput "$_wrm" "headers" "$_whm"
      do_http_req_sh "$_wrm" "http/post" || return 1
      _wrm=$RET; mget "$_wrm" "status"; vget _wst "$RET"
      if [ "$_wst" -ge 400 ]; then rerr "http/post: HTTP $_wst"; return 1; fi
      mget "$_wrm" "body"; return 0
      ;;
    python3) _ho=$(py_http_simple_sh "$_url" "$_body" "$_ct" 2>&1; _hrc=$?; printf '::%d' "$_hrc") ;;
    esac
    _hrc=${_ho##*::}
    _ho=${_ho%::*}
    if [ "$_hrc" -ne 0 ]; then
      strip_trailing_nl_str "$_ho"
      rerr "http/post: $RET"; return 1
    fi
    mks "$_ho"; return 0
    ;;
  http/req)
    req1_cap_sh "http/req" "http" "M" || return 1
    do_http_req_sh "$_v1" "http/req"
    return $?
    ;;
  http/download)
    ac 2 3 || return 1
    req_cap "http" || return 1
    req_cap "fs-write" || return 1
    get_v12; rt "$_v1" S || return 1; rt "$_v2" S || return 1
    mkm; _hd_req=$RET
    mput "$_hd_req" "url" "$_v1"
    mput "$_hd_req" "out_file" "$_v2"
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; rt "$_v3" M || return 1
      for _hd_k in method headers body timeout_ms; do
        if mget "$_v3" "$_hd_k"; then mput "$_hd_req" "$_hd_k" "$RET"; fi
      done
    fi
    do_http_req_sh "$_hd_req" "http/download" || return 1
    _hd_r=$RET
    mkm; _hd_out=$RET
    mget "$_hd_r" "status"; mput "$_hd_out" "status" "$RET"
    mget "$_hd_r" "headers"; mput "$_hd_out" "headers" "$RET"
    mget "$_hd_r" "bytes"; mput "$_hd_out" "bytes" "$RET"
    RET=$_hd_out; return 0
    ;;

  # ---- Capability APIs: git ----
  git/status|git/rev)
    ac 0 1 || return 1
    req_cap "git" || return 1
    _gd="."
    if [ "$_ac" -eq 1 ]; then get_v1; rt "$_v1" S || return 1; vget _gd "$_v1"; fi
    req_fsr "$_gd" 1 || return 1
    if [ -n "$SANDBOX_FS_ROOT" ]; then
      _gc_ceil=""
      if [ "$SANDBOX_FS_ROOT" != "/" ]; then
        _gc_ceil=${SANDBOX_FS_ROOT%/*}
        [ -z "$_gc_ceil" ] && _gc_ceil="/"
      fi
      if [ "$_bn" = "git/status" ]; then
        _go=$(unset GIT_DIR GIT_WORK_TREE GIT_COMMON_DIR GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_CONFIG_GLOBAL GIT_CONFIG_SYSTEM GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT
              [ -n "$_gc_ceil" ] && { GIT_CEILING_DIRECTORIES=$_gc_ceil; export GIT_CEILING_DIRECTORIES; }
              git -C "$_gd" status --short 2>&1)
      else
        _go=$(unset GIT_DIR GIT_WORK_TREE GIT_COMMON_DIR GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_CONFIG_GLOBAL GIT_CONFIG_SYSTEM GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT
              [ -n "$_gc_ceil" ] && { GIT_CEILING_DIRECTORIES=$_gc_ceil; export GIT_CEILING_DIRECTORIES; }
              git -C "$_gd" rev-parse --short HEAD 2>&1)
      fi || { rerr "$_bn: $_go"; return 1; }
    else
      if [ "$_bn" = "git/status" ]; then _go=$(git -C "$_gd" status --short 2>&1)
      else _go=$(git -C "$_gd" rev-parse --short HEAD 2>&1); fi || { rerr "$_bn: $_go"; return 1; }
    fi
    mks "$_go"; return 0
    ;;

  # ---- Capability APIs: fs-rich ----
  fs/list)
    req1_cap_sh "fs/list" "fs-read" "S" "fs-rich" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    if path_hidden_sh "$_fp"; then rerr "fs/list: cannot list '$_fp': permission denied"; return 1; fi
    if [ ! -d "$_fp" ]; then rerr "fs/list: not a directory '$_fp'"; return 1; fi
    if [ ! -r "$_fp" ]; then rerr "fs/list: cannot list '$_fp': permission denied"; return 1; fi
    fs_list_dir_sorted_sh "$_fp"
    return 0
    ;;
  fs/mkdir)
    req1_cap_sh "fs/mkdir" "fs-write" "S" "fs-rich" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    mkdir -p -- "$_fp" 2>/dev/null || { rerr "fs/mkdir: failed for '$_fp'"; return 1; }
    RET=$V_TRUE; return 0
    ;;
  fs/mv)
    req2_cap_sh "fs/mv" "fs-write" "S" "S" "fs-rich" || return 1
    vget2 _src "$_v1" _dst "$_v2"
    if [ -L "$_src" ]; then
      req_fsr "$_src" 0 || return 1
    else
      req_fsr "$_src" 1 || return 1
      if [ -n "$SANDBOX_FS_ROOT" ] && [ "$FS_ROOT_LAST_RESOLVED" = "$SANDBOX_FS_ROOT" ]; then
        rerr "fs/mv: cannot move fs-root itself"; return 1
      fi
    fi
    req_fsr "$_dst" 1 || return 1
    if [ -n "$SANDBOX_FS_ROOT" ] && [ -L "$_src" ]; then
      # Ensure moving a relative/absolute symlink does not create a link escaping --fs-root at the destination
      _mv_sarg=$_src
      case $_mv_sarg in -*) _mv_sarg="./$_mv_sarg" ;; esac
      if ! command -v readlink >/dev/null 2>&1; then
        rerr "path outside fs-root: $_src"; return 1
      fi
      _mv_lt=$(readlink "$_mv_sarg" 2>/dev/null && printf x) || { rerr "path outside fs-root: $_src"; return 1; }
      _mv_lt=${_mv_lt%x}; _mv_lt=${_mv_lt%"$NL"}
      if [ -d "$_dst" ]; then
        _mv_dd=$_dst
      else
        case $_dst in
        */*) _mv_dd=${_dst%/*}; [ -z "$_mv_dd" ] && _mv_dd="/" ;;
        *)   _mv_dd="." ;;
        esac
      fi
      case $_mv_lt in
      /*) req_fsr "$_mv_lt" 1 || return 1 ;;
      *)  req_fsr "${_mv_dd%/}/${_mv_lt}" 1 || return 1 ;;
      esac
    fi
    if is_root_or_dot_sh "$_src"; then
      rerr "fs/mv: cannot move '$_src' (the root, '.' or '..')"; return 1
    fi
    if [ -e "$_src" ] || [ -L "$_src" ]; then
      _mv_tgt=$_dst
      if [ -d "$_dst" ]; then
        _mv_b=$_src
        while [ "${#_mv_b}" -gt 1 ]; do
          case $_mv_b in */) _mv_b=${_mv_b%/} ;; *) break ;; esac
        done
        _mv_b=${_mv_b##*/}
        if [ "$_dst" = "/" ]; then _mv_tgt="/${_mv_b}"; else _mv_tgt="${_dst%/}/${_mv_b}"; fi
      fi
      if [ "$_src" = "$_mv_tgt" ] || ( [ ! -L "$_src" ] && [ ! -L "$_mv_tgt" ] && [ "$_src" -ef "$_mv_tgt" ] 2>/dev/null ); then
        RET=$V_TRUE; return 0
      fi
      if [ -L "$_src" ] && [ ! -L "$_mv_tgt" ] && [ "$_src" -ef "$_mv_tgt" ] 2>/dev/null; then
        # A rename puts a link in the place of its own target, and the data is lost
        rerr "fs/mv: failed '$_src' -> '$_dst'"; return 1
      fi
      if [ -L "$_src" ] && [ -L "$_mv_tgt" ]; then
        case $_src in */*) _msd=${_src%/*}; [ -z "$_msd" ] && _msd="/"; _msb=${_src##*/} ;; *) _msd="."; _msb=$_src ;; esac
        case $_mv_tgt in */*) _mtd=${_mv_tgt%/*}; [ -z "$_mtd" ] && _mtd="/"; _mtb=${_mv_tgt##*/} ;; *) _mtd="."; _mtb=$_mv_tgt ;; esac
        if [ "$_msb" = "$_mtb" ]; then
          _msdr=$(cd -P -- "$_msd" 2>/dev/null && pwd -P && printf x) || _msdr=""
          _mtdr=$(cd -P -- "$_mtd" 2>/dev/null && pwd -P && printf x) || _mtdr=""
          if [ -n "$_msdr" ] && [ "$_msdr" = "$_mtdr" ]; then
            RET=$V_TRUE; return 0
          fi
        fi
      fi
    fi
    mv -- "$_src" "$_dst" 2>/dev/null || { rerr "fs/mv: failed '$_src' -> '$_dst'"; return 1; }
    RET=$V_TRUE; return 0
    ;;
  fs/rm)
    req1_cap_sh "fs/rm" "fs-write" "S" "fs-rich" || return 1
    vget _fp "$_v1"
    if [ -L "$_fp" ]; then
      req_fsr "$_fp" 0 || return 1
    else
      req_fsr "$_fp" 1 || return 1
      if [ -n "$SANDBOX_FS_ROOT" ] && [ "$FS_ROOT_LAST_RESOLVED" = "$SANDBOX_FS_ROOT" ]; then
        rerr "fs/rm: cannot remove fs-root itself"; return 1
      fi
    fi
    if is_root_or_dot_sh "$_fp"; then
      rerr "fs/rm: cannot remove '$_fp' (the root, '.' or '..')"; return 1
    fi
    if is_link_with_slash_sh "$_fp"; then
      rerr "fs/rm: failed for '$_fp'"; return 1
    fi
    if ! rm -rf -- "$_fp" 2>/dev/null; then
      if [ -d "$_fp" ] && [ ! -L "$_fp" ] && rmdir -- "$_fp" 2>/dev/null; then
        :
      elif [ -e "$_fp" ] || [ -L "$_fp" ] || path_hidden_sh "$_fp"; then
        rerr "fs/rm: failed for '$_fp'"; return 1
      fi
    fi
    RET=$V_TRUE; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
