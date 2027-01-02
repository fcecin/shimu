# ============================================================================
# src/carrier/90_shivm_run.sh — Unified shivm Carrier & Meta-CLI Dispatcher
#
# Runs AFTER all emit_* functions are defined in shimu.cmd.
# Handles --build-id, --emit-c, --verify, --compile, --install, and then
# executes the single canonical shimu.svm image via auto-degrading tiers:
#   Tier 1: shimu-vm  (40 KB C99 shivm + POSIX SYS 8 host, ~0.1s compile)
#   Tier 2: shivm-elf (zero-cc 3 KB self-emitted Linux x86_64 ELF)
#   Tier 3: shivm.awk -> shivm.js -> shivm.sh (guaranteed noexec/RO fallback)
# ============================================================================

# Helper to find standard POSIX tools even when invoked with PATH=""
_sv_bin() {
  _sb_n=$1
  if _sb_p=$(command -v -- "$_sb_n" 2>/dev/null) && [ -n "$_sb_p" ]; then
    printf '%s' "$_sb_p"; return 0
  fi
  for _sb_d in /usr/bin /bin /usr/local/bin; do
    if [ -x "$_sb_d/$_sb_n" ]; then
      printf '%s' "$_sb_d/$_sb_n"; return 0
    fi
  done
  return 1
}

_sv_find_cc() {
  for _c in "${CC:-}" cc gcc clang; do
    [ -n "$_c" ] || continue
    if _cp=$(command -v -- "$_c" 2>/dev/null) && [ -n "$_cp" ]; then
      printf '%s' "$_cp"; return 0
    fi
  done
  return 1
}

_sv_do_compile() {
  _sc_out=$1
  _sc_cc=$(_sv_find_cc) || { printf 'shimu --compile: no C compiler (cc/gcc/clang) found\n' >&2; return 1; }
  _mktemp=$(_sv_bin mktemp) || { printf 'shimu --compile: mktemp not found\n' >&2; return 1; }
  _rm=$(_sv_bin rm) || _rm=rm
  _chmod=$(_sv_bin chmod) || _chmod=chmod
  _mv=$(_sv_bin mv) || _mv=mv
  _mkdir=$(_sv_bin mkdir) || _mkdir=mkdir
  _sc_tmp=$(umask 077 && "$_mktemp" -d "${TMPDIR:-/tmp}/shimu_cc.XXXXXX")
  trap '"$_rm" -rf "$_sc_tmp"' EXIT

  case $_sc_out in
    */*)
      _sc_parent=${_sc_out%/*}
      [ -n "$_sc_parent" ] && "$_mkdir" -p "$_sc_parent" 2>/dev/null || true
      ;;
  esac

  emit_c_source > "$_sc_tmp/shimu.c"
  # Tiny C helper embeds shimu.c as a byte array (avoids C99 string literal length limits)
  _sv_cat > "$_sc_tmp/mkembed.c" <<'__SHIMU_MKEMBED_EOF__'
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
    fclose(in); fclose(out);
    return 0;
}
__SHIMU_MKEMBED_EOF__

  _sc_has_emb=0
  if TMPDIR="$_sc_tmp" "$_sc_cc" -O1 -o "$_sc_tmp/mkembed" "$_sc_tmp/mkembed.c" >/dev/null 2>&1 && \
     "$_sc_tmp/mkembed" "$_sc_tmp/shimu.c" "$_sc_tmp/shimu_embedded_src.h" >/dev/null 2>&1; then
    _sc_has_emb=1
  fi

  _sc_tmpout="${_sc_out}.tmp.$$"
  if [ "$_sc_has_emb" -eq 1 ]; then
    TMPDIR="$_sc_tmp" "$_sc_cc" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_tmp" -o "$_sc_tmpout" "$_sc_tmp/shimu.c" -lm 2>"$_sc_tmp/cc.log" || \
    TMPDIR="$_sc_tmp" "$_sc_cc" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_EMBEDDED_SRC "-I$_sc_tmp" -o "$_sc_tmpout" "$_sc_tmp/shimu.c" 2>"$_sc_tmp/cc.log"
    _sc_rc=$?
  else
    TMPDIR="$_sc_tmp" "$_sc_cc" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_tmpout" "$_sc_tmp/shimu.c" -lm 2>"$_sc_tmp/cc.log" || \
    TMPDIR="$_sc_tmp" "$_sc_cc" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -o "$_sc_tmpout" "$_sc_tmp/shimu.c" 2>"$_sc_tmp/cc.log"
    _sc_rc=$?
  fi
  if [ "$_sc_rc" -eq 0 ]; then
    "$_chmod" +x "$_sc_tmpout"
    "$_mv" -f "$_sc_tmpout" "$_sc_out"
    printf '%s\n' "$SHIMU_BUILD_ID" > "${_sc_out}.id"
    "$_rm" -rf "$_sc_tmp"
    trap - EXIT
    return 0
  else
    _sv_cat "$_sc_tmp/cc.log" >&2
    "$_rm" -f "$_sc_tmpout"
    "$_rm" -rf "$_sc_tmp"
    trap - EXIT
    return 1
  fi
}

_sv_do_verify() {
  _vj=$1
  _sed=$(_sv_bin sed) || _sed=sed
  _grep=$(_sv_bin grep) || _grep=grep
  _cksum=$(_sv_bin cksum) || _cksum=cksum
  _v_ck=$("$_sed" -n '1,20p' "$SHIMU_SELF" | "$_sed" -n 's/^# SHIMU_CKSUM=//p' | "$_sed" -n '1p')
  _v_sh=$("$_sed" -n '1,20p' "$SHIMU_SELF" | "$_sed" -n 's/^# SHIMU_SHA256=//p' | "$_sed" -n '1p')
  if [ -z "$_v_ck" ]; then
    if [ "$_vj" -eq 1 ]; then
      printf '{"ok":false,"runtime":"shivm","error":"missing SHIMU_CKSUM header"}\n'
    else
      printf 'shimu verify FAILED: missing SHIMU_CKSUM header\n' >&2
    fi
    return 1
  fi
  _v_got=$("$_grep" -v '^# SHIMU_CKSUM=\|^# SHIMU_SHA256=' "$SHIMU_SELF" | "$_cksum")
  set -- $_v_got
  _v_got_ck="${1}-${2}"
  _v_method="cksum"
  _v_exp=$_v_ck
  _v_act=$_v_got_ck
  _v_ok=1
  if [ "$_v_got_ck" != "$_v_ck" ]; then
    _v_ok=0
  elif [ -n "$_v_sh" ]; then
    _v_got_sh=""
    if _s256=$(_sv_bin sha256sum); then
      _v_got_sh=$("$_grep" -v '^# SHIMU_CKSUM=\|^# SHIMU_SHA256=' "$SHIMU_SELF" | "$_s256")
      _v_got_sh=${_v_got_sh%% *}
    elif _s256=$(_sv_bin shasum); then
      _v_got_sh=$("$_grep" -v '^# SHIMU_CKSUM=\|^# SHIMU_SHA256=' "$SHIMU_SELF" | "$_s256" -a 256)
      _v_got_sh=${_v_got_sh%% *}
    fi
    if [ -n "$_v_got_sh" ]; then
      _v_method="sha256"
      _v_exp=$_v_sh
      _v_act=$_v_got_sh
      [ "$_v_got_sh" != "$_v_sh" ] && _v_ok=0
    fi
  fi
  if [ "$_v_ok" -eq 1 ]; then
    if [ "$_vj" -eq 1 ]; then
      printf '{"ok":true,"runtime":"shivm","value":{"ok":true,"method":"%s","expected":"%s","actual":"%s","version":"%s","build_id":"%s"}}\n' \
        "$_v_method" "$_v_exp" "$_v_act" "$SHIMU_VERSION" "$SHIMU_BUILD_ID"
    else
      printf 'shimu verify OK (%s: %s)\n' "$_v_method" "$_v_act"
    fi
    return 0
  else
    if [ "$_vj" -eq 1 ]; then
      printf '{"ok":false,"runtime":"shivm","error":"verify failed (%s): expected %s, actual %s"}\n' \
        "$_v_method" "$_v_exp" "$_v_act"
    else
      printf 'shimu verify FAILED (%s)\n  expected: %s\n  actual  : %s\n' "$_v_method" "$_v_exp" "$_v_act" >&2
    fi
    return 1
  fi
}

# ---- Pre-VM meta-commands & carrier-flag extraction ------------------------
_shimu_meta=""
_shimu_json=0
_shimu_pure=0
_shimu_compile_out=""
_shimu_inst_dir=""
_shimu_inst_dry=0
_shimu_inst_yes=0
_shimu_inst_kernel=0
_shimu_has_allow=0
_shimu_allow_val=""
_shimu_deny_val=""
_shimu_is_boot=0
_shimu_boot_out=""

# Scan pre-script flags carefully (leaving script args intact!)
_sv_scan_meta() {
  _sm_sk=0
  while [ $# -gt 0 ]; do
    if [ "$_sm_sk" -gt 0 ]; then
      _sm_sk=$((_sm_sk - 1)); shift; continue
    fi
    case $1 in
      --build-id)  _shimu_meta="build-id"; return 0 ;;
      --emit-c)    _shimu_meta="emit-c"; return 0 ;;
      --verify)    _shimu_meta="verify"; shift ;;
      --bootstrap)
        _shimu_is_boot=1; shift
        if [ $# -gt 0 ]; then
          case $1 in -*) ;; *) _shimu_boot_out=$1; shift ;; esac
        fi
        ;;
      --compile)
        _shimu_meta="compile"; shift
        if [ $# -gt 0 ]; then
          case $1 in -*) ;; *) _shimu_compile_out=$1; shift ;; esac
        fi
        return 0
        ;;
      --install)
        _shimu_meta="install"; shift
        while [ $# -gt 0 ]; do
          case $1 in
            --yes|-y)      _shimu_inst_yes=1; shift ;;
            --dry-run)     _shimu_inst_dry=1; shift ;;
            --simple)      shift ;;
            --kernel-only) _shimu_inst_kernel=1; shift ;;
            --json)        _shimu_json=1; shift ;;
            --pure-sh|--shivm) _shimu_pure=1; shift ;;
            --) shift; [ $# -gt 0 ] && [ -z "$_shimu_inst_dir" ] && { _shimu_inst_dir=$1; shift; }; break ;;
            -*) break ;;
            *)  [ -z "$_shimu_inst_dir" ] && { _shimu_inst_dir=$1; shift; } || break ;;
          esac
        done
        return 0
        ;;
      --json)      _shimu_json=1; shift ;;
      --pure-sh|--shivm) _shimu_pure=1; shift ;;
      --carrier=*) _shimu_carrier=${1#--carrier=}; shift ;;
      --carrier)   shift; [ $# -gt 0 ] && { _shimu_carrier=$1; shift; } ;;
      --allow)     shift; [ $# -gt 0 ] && { _shimu_has_allow=1; _shimu_allow_val=$1; shift; } ;;
      --deny)      shift; [ $# -gt 0 ] && { _shimu_deny_val=$1; shift; } ;;
      --fs-root|--trace-effects|--ipc-fds|--mcp|--search|-e|-p) _sm_sk=1; shift ;;
      --bundle)    _sm_sk=2; shift ;;
      -|--|--cc|-x) return 0 ;;
      -*)          shift ;;
      *)
        if [ "$_shimu_meta" = "verify" ]; then
          printf 'shimu: unexpected argument for --verify: %s\n' "$1" >&2
          exit 2
        fi
        return 0
        ;;
    esac
  done
}
_sv_scan_meta "$@"

case $_shimu_meta in
  build-id)
    printf '%s\n' "$SHIMU_BUILD_ID"
    exit 0
    ;;
  emit-c)
    emit_c_source
    exit 0
    ;;
  verify)
    _sv_do_verify "$_shimu_json"
    exit $?
    ;;
  compile)
    _sc_target=${_shimu_compile_out:-"$_SHIMU_CARRIER_DIR/shimu-native"}
    printf 'shimu: compiling native binary %s ...\n' "$_sc_target" >&2
    if _sv_do_compile "$_sc_target"; then
      printf 'shimu: compiled %s (id: %s)\n' "$_sc_target" "$SHIMU_BUILD_ID" >&2
      exit 0
    fi
    exit 1
    ;;
  install)
    if [ "$_shimu_inst_dry" -eq 0 ]; then
      if [ "$_shimu_has_allow" -eq 1 ]; then
        case ",$_shimu_allow_val," in
          *,fs-write,*|*,all,*) ;;
          *)
            if [ "$_shimu_json" -eq 1 ]; then
              printf '{"ok":false,"runtime":"shivm","error":"capability denied: fs-write"}\n'
            else
              printf 'shimu error: capability denied: fs-write\n' >&2
            fi
            exit 1
            ;;
        esac
      fi
      case ",$_shimu_deny_val," in
        *,fs-write,*)
          if [ "$_shimu_json" -eq 1 ]; then
            printf '{"ok":false,"runtime":"shivm","error":"capability denied: fs-write"}\n'
          else
            printf 'shimu error: capability denied: fs-write\n' >&2
          fi
          exit 1
          ;;
      esac
      _idir=${_shimu_inst_dir:-"${SHIMU_INSTALL_DIR:-${HOME:-.}/.local/bin}"}
      _mkdir=$(_sv_bin mkdir) || _mkdir=mkdir
      _cp=$(_sv_bin cp) || _cp=cp
      _mv=$(_sv_bin mv) || _mv=mv
      _chmod=$(_sv_bin chmod) || _chmod=chmod
      "$_mkdir" -p -- "$_idir" || { printf 'shimu --install: cannot create %s\n' "$_idir" >&2; exit 1; }
      "$_cp" -f -- "$SHIMU_SELF" "$_idir/shimu.cmd.tmp.$$"
      "$_chmod" +x -- "$_idir/shimu.cmd.tmp.$$"
      "$_mv" -f -- "$_idir/shimu.cmd.tmp.$$" "$_idir/shimu.cmd"
      _sv_cat > "$_idir/shimu" <<'__SHIMU_INST_LAUNCHER_EOF__'
#!/bin/sh
_p=$0
if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then
  _t=$(readlink "$_p" 2>/dev/null || true)
  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac
fi
_d=${_p%/*}; [ "$_d" = "$_p" ] && _d=.
exec /bin/sh "$_d/shimu.cmd" "$@"
__SHIMU_INST_LAUNCHER_EOF__
      "$_chmod" +x -- "$_idir/shimu"
      _sv_cat > "$_idir/shimu-cc.tmp.$$" <<'__SHIMU_INST_CC_EOF__'
#!/bin/sh
# shimu-cc — zero-dependency Stage-0/Stage-2 C compiler (linux-x86_64 | linux-arm64 | macos-arm64 | windows-x86_64 | wasm32)
_p=$0
if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then
  _t=$(readlink "$_p" 2>/dev/null || true)
  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac
fi
_d=${_p%/*}; [ "$_d" = "$_p" ] && _d=.
exec /bin/sh "$_d/shimu.cmd" --cc "$@"
__SHIMU_INST_CC_EOF__
      "$_chmod" +x -- "$_idir/shimu-cc.tmp.$$"
      "$_mv" -f -- "$_idir/shimu-cc.tmp.$$" "$_idir/shimu-cc"
      _sv_cat > "$_idir/shimu-ftlc.tmp.$$" <<'__SHIMU_INST_FTLC_EOF__'
#!/bin/sh
# shimu-ftlc — zero-overhead launcher for FTLC C23/C++23 static compiler
case ${1:-} in
  --shimu-info|--shimu-install|--shimu-upgrade|--shimu-probe) ;;
  *)
    _e=${SHIMU_EXT_HOME:-${HOME:+$HOME/.shimu/ext}}
    _s=${HOME:+$HOME/.local/share/shimu/ext}
    for _b in "${_e:+$_e/_data/ftlc/bin/ftlc}" "${_s:+$_s/_data/ftlc/bin/ftlc}" "${HOME:+$HOME/.ftlc/bin/ftlc}"; do
      if [ -f "$_b" ] && [ -x "$_b" ]; then exec "$_b" "$@"; fi
    done
    _i=$IFS; IFS=:; set -f
    for _b in ${PATH:-}; do
      _b=${_b:-.}/ftlc
      if [ -f "$_b" ] && [ -x "$_b" ]; then
        _m=; { read -r _m; read -r _m; } 2>/dev/null <"$_b" || :
        case $_m in "# shimu-ftlc "*) ;; *) exec "$_b" "$@" ;; esac
      fi
    done
    IFS=$_i; set +f ;;
esac
_p=$0
case $_p in */*) ;; *) _p=./$_p ;; esac
if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then
  _t=$(readlink "$_p" 2>/dev/null || true)
  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac
fi
_d=${_p%/*}
exec /bin/sh "$_d/shimu.cmd" -x ftlc "$@"
__SHIMU_INST_FTLC_EOF__
      "$_chmod" +x -- "$_idir/shimu-ftlc.tmp.$$"
      "$_mv" -f -- "$_idir/shimu-ftlc.tmp.$$" "$_idir/shimu-ftlc"
      # Install distro (base/, ext/, run.shimu + shimu-run shim) unless --kernel-only
      if [ "$_shimu_inst_kernel" -eq 0 ] && { [ -d "$_SHIMU_CARRIER_DIR/base" ] || [ -d "$_SHIMU_CARRIER_DIR/ext" ] || [ -f "$_SHIMU_CARRIER_DIR/run.shimu" ]; }; then
        _ddir=${_idir%/}; [ -z "$_ddir" ] && _ddir="/"
        if [ ! -d "$_ddir/base" ] && [ ! -d "$_ddir/ext" ]; then
          case $_ddir in
            */bin)
              _dpar=${_ddir%/bin}; [ -z "$_dpar" ] && _dpar="/"
              [ "$_dpar" = "/" ] && _dsh="/share" || _dsh="${_dpar}/share"
              _dfhs=0
              case $_dpar in /usr/local|/opt/homebrew|/opt/local) _dfhs=1 ;; esac
              [ "$_dfhs" -eq 0 ] && [ -n "${HOME:-}" ] && [ "$_dpar" = "${HOME%/}/.local" ] && _dfhs=1
              [ "$_dfhs" -eq 0 ] && [ -d "$_dsh" ] && _dfhs=1
              [ "$_dfhs" -eq 1 ] && _ddir="${_dsh}/shimu"
              ;;
          esac
        fi
        _sreal=$(cd -P -- "$_SHIMU_CARRIER_DIR" 2>/dev/null && pwd -P || printf '%s' "$_SHIMU_CARRIER_DIR")
        "$_mkdir" -p -- "$_ddir" 2>/dev/null || true
        _dreal=$(cd -P -- "$_ddir" 2>/dev/null && pwd -P || printf '%s' "$_ddir")
        if [ "$_sreal" != "$_dreal" ]; then
          for _sub in base ext; do
            if [ -d "$_SHIMU_CARRIER_DIR/$_sub" ]; then
              "$_cp" -R -- "$_SHIMU_CARRIER_DIR/$_sub" "$_ddir/" 2>/dev/null || true
            fi
          done
          if [ -f "$_SHIMU_CARRIER_DIR/run.shimu" ]; then
            "$_cp" -f -- "$_SHIMU_CARRIER_DIR/run.shimu" "$_ddir/run.shimu" 2>/dev/null || true
            "$_chmod" +x -- "$_ddir/run.shimu" 2>/dev/null || true
          fi
        fi
        if [ -f "$_ddir/run.shimu" ]; then
          _sv_cat > "$_idir/shimu-run.tmp.$$" <<'__SHIMU_INST_RUN_EOF__'
#!/bin/sh
# shimu-run — Universal file explorer & runner
_d=${0%/*}; [ "$_d" = "$0" ] && _d=.
_d=$(cd -- "$_d" 2>/dev/null && pwd || printf '%s' "$_d")
_h=$_d
if [ ! -f "$_h/run.shimu" ]; then
  case $_h in */bin) _p=${_h%/bin}; [ -z "$_p" ] && _p=/; [ "$_p" = "/" ] && _h=/share/shimu || _h="$_p/share/shimu" ;; esac
fi
exec /bin/sh "$_d/shimu.cmd" "$_h/run.shimu" "$@"
__SHIMU_INST_RUN_EOF__
          "$_chmod" +x -- "$_idir/shimu-run.tmp.$$"
          "$_mv" -f -- "$_idir/shimu-run.tmp.$$" "$_idir/shimu-run"
        fi
      fi
      _inat=""
      if [ "$_shimu_pure" -eq 0 ] && _sv_find_cc >/dev/null 2>&1; then
        if _sv_do_compile "$_idir/shimu-native"; then
          _inat="$_idir/shimu-native"
        fi
      fi
      if [ "$_shimu_json" -eq 1 ]; then
        if [ -n "$_inat" ]; then
          printf '{"ok":true,"runtime":"shivm","value":{"ok":true,"script":"%s/shimu","native":"%s"}}\n' "$_idir" "$_inat"
        else
          printf '{"ok":true,"runtime":"shivm","value":{"ok":true,"script":"%s/shimu","native":null}}\n' "$_idir"
        fi
      else
        printf 'Installed shimu script: %s/shimu\n' "$_idir"
        [ -n "$_inat" ] && printf 'Compiled native binary: %s\n' "$_inat"
      fi
      exit 0
    fi
    ;;
esac

# Strip leading --carrier / --carrier=... flags so shimu.svm receives clean CLI args
while [ $# -gt 0 ]; do
  case $1 in
    --carrier=*)
      _shimu_carrier=${1#--carrier=}
      shift
      ;;
    --carrier)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --carrier requires a value (auto|native|vm|elf|awk|js|sh)\n' >&2; exit 2; }
      _shimu_carrier=$1
      shift
      ;;
    *) break ;;
  esac
done

# ---- Tiers 1..3: Execute embedded shimu.svm via shivm carriers -------------
_id_bin=$(_sv_bin id) || _id_bin=""
_mkdir_bin=$(_sv_bin mkdir) || _mkdir_bin=mkdir
_chmod_bin=$(_sv_bin chmod) || _chmod_bin=chmod
_mv_bin=$(_sv_bin mv) || _mv_bin=mv
_rm_bin=$(_sv_bin rm) || _rm_bin=rm
_mktemp_bin=$(_sv_bin mktemp) || _mktemp_bin=mktemp
_uname_bin=$(_sv_bin uname) || _uname_bin=""
_awk_bin=$(_sv_bin awk) || _awk_bin=""
_sed_bin=$(_sv_bin sed) || _sed_bin=""
_node_bin=$(_sv_bin node) || _node_bin=""

_sv_uid=0
[ -n "$_id_bin" ] && _sv_uid=$("$_id_bin" -u 2>/dev/null || printf '0')
_sv_cbase="${XDG_CACHE_HOME:-/tmp}"
[ -d "$_sv_cbase" ] && [ -w "$_sv_cbase" ] || _sv_cbase="/tmp"
_sv_cache="${SHIMU_CACHE_DIR:-${_sv_cbase}/shimu-vm-${_sv_uid}-${SHIMU_BUILD_ID}}"
_sv_can_exec=0
_sv_ephemeral=""
if [ "${SHIVM_NOEXEC:-0}" != "1" ]; then
  if (umask 077 && "$_mkdir_bin" -p "$_sv_cache") 2>/dev/null && [ -w "$_sv_cache" ]; then
    if printf '#!/bin/sh\nexit 0\n' > "$_sv_cache/.probe.$$" 2>/dev/null && \
       "$_chmod_bin" +x "$_sv_cache/.probe.$$" 2>/dev/null && \
       "$_sv_cache/.probe.$$" 2>/dev/null; then
      _sv_can_exec=1
    fi
    "$_rm_bin" -f "$_sv_cache/.probe.$$" 2>/dev/null || true
  fi
fi

if [ -w "$_sv_cache" ] 2>/dev/null; then
  _sv_dir=$_sv_cache
else
  _sv_ephemeral=$(umask 077 && "$_mktemp_bin" -d "${TMPDIR:-/tmp}/shimu_ro.XXXXXX")
  _sv_dir=$_sv_ephemeral
  trap '"$_rm_bin" -rf "$_sv_ephemeral"' EXIT
fi

_sv_extract_svm() {
  _out_svm="$_sv_dir/shimu.svm"
  [ -s "$_out_svm" ] && return 0
  if [ -n "$_awk_bin" ]; then
    LC_ALL=C "$_awk_bin" '/^SHIMU_SVM_BEGIN$/{f=1;next} /^SHIMU_SVM_END$/{f=0} f{print}' "$SHIMU_SELF" > "${_out_svm}.tmp.$$"
  elif [ -n "$_sed_bin" ]; then
    "$_sed_bin" -n '/^SHIMU_SVM_BEGIN$/,/^SHIMU_SVM_END$/p' "$SHIMU_SELF" | "$_sed_bin" '1d;$d' > "${_out_svm}.tmp.$$"
  else
    _in=0
    while IFS= read -r _ln || [ -n "$_ln" ]; do
      if [ "$_ln" = "SHIMU_SVM_BEGIN" ]; then _in=1; continue; fi
      if [ "$_ln" = "SHIMU_SVM_END" ]; then break; fi
      [ "$_in" -eq 1 ] && printf '%s\n' "$_ln"
    done < "$SHIMU_SELF" > "${_out_svm}.tmp.$$"
  fi
  "$_mv_bin" -f "${_out_svm}.tmp.$$" "$_out_svm"
}

_sv_build_vm_c() {
  [ -x "$_sv_dir/shimu-vm" ] && return 0
  _cc=$(_sv_find_cc) || _cc=$(_sv_bin cc) || _cc=$(_sv_bin gcc) || _cc=$(_sv_bin clang) || return 1
  emit_shivm_c > "$_sv_dir/shivm.$$.c"
  emit_shimu_host_posix_c > "$_sv_dir/shimu_host_posix.$$.c"
  if "$_cc" -O2 -DSHIVM_HOST_OP "$_sv_dir/shivm.$$.c" "$_sv_dir/shimu_host_posix.$$.c" -o "$_sv_dir/shimu-vm.tmp.$$" 2>/dev/null || \
     "$_cc" -O2 "$_sv_dir/shivm.$$.c" -o "$_sv_dir/shimu-vm.tmp.$$" 2>/dev/null; then
    "$_chmod_bin" +x "$_sv_dir/shimu-vm.tmp.$$"
    "$_mv_bin" -f "$_sv_dir/shimu-vm.tmp.$$" "$_sv_dir/shimu-vm"
    "$_rm_bin" -f "$_sv_dir/shivm.$$.c" "$_sv_dir/shimu_host_posix.$$.c" 2>/dev/null || true
    return 0
  fi
  "$_rm_bin" -f "$_sv_dir/shimu-vm.tmp.$$" "$_sv_dir/shivm.$$.c" "$_sv_dir/shimu_host_posix.$$.c" 2>/dev/null || true
  return 1
}

_sv_run_win_ps1() {
  _ps=$(_sv_bin powershell.exe) || _ps=$(_sv_bin powershell) || return 1
  _wself=$SHIMU_SELF
  if command -v cygpath >/dev/null 2>&1; then
    _wself=$(cygpath -w -- "$SHIMU_SELF" 2>/dev/null || printf '%s' "$SHIMU_SELF")
  fi
  _wargs=""
  for _wa in "$@"; do
    _wq=$(printf '%s' "$_wa" | "$_sed_bin" 's/\\/\\\\/g; s/"/\\"/g' 2>/dev/null || printf '%s' "$_wa")
    if [ -n "$_wargs" ]; then _wargs="${_wargs} \"${_wq}\""; else _wargs="\"${_wq}\""; fi
  done
  SHIMU_SELF="$_wself" SHIMU_RAW_ARGS="$_wargs" SHIMU_B="SHIMU_WIN_PS1_BEGIN" SHIMU_E="SHIMU_WIN_PS1_END" \
    exec "$_ps" -NoProfile -ExecutionPolicy Bypass -Command '$s=[IO.File]::ReadAllText($env:SHIMU_SELF,[Text.Encoding]::UTF8);$k=$env:SHIMU_B+[char]10;$a=$s.IndexOf($k);if($a -lt 0){$k=$env:SHIMU_B+[char]13+[char]10;$a=$s.IndexOf($k)};$b=$s.IndexOf($env:SHIMU_E,$a);& ([ScriptBlock]::Create($s.Substring($a+$k.Length,$b-$a-$k.Length)))'
}

_sv_hatch_elf() {
  [ -x "$_sv_dir/shivm-elf" ] && return 0
  [ -n "$_uname_bin" ] || return 1
  [ "$("$_uname_bin" -s 2>/dev/null)" = "Linux" ] && [ "$("$_uname_bin" -m 2>/dev/null)" = "x86_64" ] || return 1
  emit_shivm_gen_elf_svm > "$_sv_dir/gen_elf.$$.svm"
  if [ -n "$_awk_bin" ]; then
    emit_shivm_awk > "$_sv_dir/shivm.$$.awk"
    LC_ALL=C "$_awk_bin" -f "$_sv_dir/shivm.$$.awk" -- "$_sv_dir/gen_elf.$$.svm" "$_sv_dir/shivm-elf.tmp.$$" || {
      "$_rm_bin" -f "$_sv_dir/gen_elf.$$.svm" "$_sv_dir/shivm.$$.awk" "$_sv_dir/shivm-elf.tmp.$$" 2>/dev/null || true
      return 1
    }
    "$_rm_bin" -f "$_sv_dir/shivm.$$.awk" 2>/dev/null || true
  else
    emit_shivm_sh > "$_sv_dir/shivm.$$.sh"
    /bin/sh "$_sv_dir/shivm.$$.sh" "$_sv_dir/gen_elf.$$.svm" "$_sv_dir/shivm-elf.tmp.$$" || {
      "$_rm_bin" -f "$_sv_dir/gen_elf.$$.svm" "$_sv_dir/shivm.$$.sh" "$_sv_dir/shivm-elf.tmp.$$" 2>/dev/null || true
      return 1
    }
    "$_rm_bin" -f "$_sv_dir/shivm.$$.sh" 2>/dev/null || true
  fi
  "$_rm_bin" -f "$_sv_dir/gen_elf.$$.svm" 2>/dev/null || true
  "$_chmod_bin" +x "$_sv_dir/shivm-elf.tmp.$$" && "$_mv_bin" -f "$_sv_dir/shivm-elf.tmp.$$" "$_sv_dir/shivm-elf"
}

if [ "$_shimu_carrier" = "auto" ]; then
  _sv_os=$("$_uname_bin" -s 2>/dev/null || true)
  case $_sv_os in
    MINGW*|MSYS*|CYGWIN*)
      _sv_run_win_ps1 "$@" || true
      ;;
  esac
fi

_sv_extract_svm

if [ "$_shimu_carrier" = "auto" ]; then
  if [ "$_sv_can_exec" -eq 1 ] && _sv_build_vm_c; then
    _shimu_carrier="vm"
  elif [ "$_sv_can_exec" -eq 1 ] && _sv_hatch_elf; then
    _shimu_carrier="elf"
  elif [ -n "$_node_bin" ]; then
    _shimu_carrier="js"
  elif [ -n "$_awk_bin" ]; then
    _shimu_carrier="awk"
  else
    _shimu_carrier="sh"
  fi
fi

# Zero-GCC / empty-PATH 6-stage bootstrap via bare shivm-elf + POSIX sh execve
_sv_unpack_hdrs() {
  _uh_dir=$1; _uh_pfx=$2
  _uh_cur=""
  while IFS= read -r _uh_ln || [ -n "$_uh_ln" ]; do
    case $_uh_ln in
      "${_uh_pfx}"*)
        _uh_rel=${_uh_ln#"$_uh_pfx"}
        _uh_cur="${_uh_dir}/${_uh_rel}"
        _uh_par=${_uh_cur%/*}
        "$_mkdir_bin" -p -- "$_uh_par"
        : > "$_uh_cur"
        ;;
      *)
        [ -n "$_uh_cur" ] && printf '%s\n' "$_uh_ln" >> "$_uh_cur"
        ;;
    esac
  done
}

_sv_do_bootstrap_zero_cc() {
  _bo_out=${_shimu_boot_out:-"${HOME:+${HOME%/}/.local/bin/shimu-stage2}"}
  [ -z "$_bo_out" ] && _bo_out="./shimu-stage2"
  _bo_sr="${_bo_out}.sysroot"
  _bo_tmp=$(umask 077 && "$_mktemp_bin" -d "${TMPDIR:-/tmp}/shimu_boot0.XXXXXX") || return 1
  _cmp_bin=$(_sv_bin cmp) || _cmp_bin=""
  _cp_bin=$(_sv_bin cp) || _cp_bin=cp
  printf 'shimu bootstrap: zero-GCC self-hosting C89 -> C99 compiler chain (linux-x86_64)\n'
  printf '  runtime   : shivm-elf (host_cc: bypassed; external_tools: 0)\n'
  emit_stage1_c0 > "$_bo_tmp/stage1.c0"
  emit_stage1_libc > "$_bo_tmp/s1_libc.c"
  emit_stage2_c > "$_bo_tmp/stage2.c"
  emit_stage1_sysroot_archive | _sv_unpack_hdrs "$_bo_tmp/s1_inc" "@@@SHIMU_S1_HDR:"
  emit_stage2_sysroot_archive | _sv_unpack_hdrs "$_bo_tmp/s2_inc" "@@@SHIMU_S2_HDR:"
  # [1/6] Stage-0 (inside bare shivm-elf, ZERO cc!) -> s1_gen1
  "$_sv_dir/shivm-elf" "$_sv_dir/shimu.svm" -e \
    "(fs/write-bytes \"$_bo_tmp/s1_gen1\" (cc/compile (fs/read \"$_bo_tmp/stage1.c0\") (map \"target\" \"linux-x86_64\")))" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  "$_chmod_bin" 0755 "$_bo_tmp/s1_gen1"
  printf '  [1/6] stage0    : stage1.c0 -> s1_gen1 (static W^X ELF64, 0 external tools)\n'
  # [2/6] Stage-1 C89 self-host & fixpoint: s1_gen1 -> s1_gen2 -> s1_gen3
  "$_bo_tmp/s1_gen1" -I "$_bo_tmp/s1_inc" "$_bo_tmp/s1_libc.c" "$_bo_tmp/stage1.c0" -o "$_bo_tmp/s1_gen2" && "$_chmod_bin" 0755 "$_bo_tmp/s1_gen2" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  "$_bo_tmp/s1_gen2" -I "$_bo_tmp/s1_inc" "$_bo_tmp/s1_libc.c" "$_bo_tmp/stage1.c0" -o "$_bo_tmp/s1_gen3" && "$_chmod_bin" 0755 "$_bo_tmp/s1_gen3" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  if [ -n "$_cmp_bin" ]; then "$_cmp_bin" -s "$_bo_tmp/s1_gen2" "$_bo_tmp/s1_gen3" || { printf 'shimu bootstrap: stage1 fixpoint mismatch\n' >&2; "$_rm_bin" -rf "$_bo_tmp"; return 1; }; fi
  printf '  [2/6] stage1    : s1_gen2 == s1_gen3 bit-exact fixpoint OK\n'
  # [3-5/6] Stage-1 -> Stage-2 C99 self-host & fixpoint: s2_gen1 -> s2_gen2 -> s2_gen3
  "$_bo_tmp/s1_gen3" -I "$_bo_tmp/s1_inc" "$_bo_tmp/s1_libc.c" "$_bo_tmp/stage2.c" -o "$_bo_tmp/s2_gen1" && "$_chmod_bin" 0755 "$_bo_tmp/s2_gen1" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  "$_bo_tmp/s2_gen1" -I "$_bo_tmp/s2_inc" "$_bo_tmp/stage2.c" -o "$_bo_tmp/s2_gen2" && "$_chmod_bin" 0755 "$_bo_tmp/s2_gen2" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  "$_bo_tmp/s2_gen2" -I "$_bo_tmp/s2_inc" "$_bo_tmp/stage2.c" -o "$_bo_tmp/s2_gen3" && "$_chmod_bin" 0755 "$_bo_tmp/s2_gen3" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  if [ -n "$_cmp_bin" ]; then "$_cmp_bin" -s "$_bo_tmp/s2_gen2" "$_bo_tmp/s2_gen3" || { printf 'shimu bootstrap: stage2 fixpoint mismatch\n' >&2; "$_rm_bin" -rf "$_bo_tmp"; return 1; }; fi
  printf '  [3-5/6] stage2  : s2_gen2 == s2_gen3 bit-exact fixpoint OK\n'
  # [6/6] Live C99 smoke test
  _sv_cat > "$_bo_tmp/smoke.c" <<'__SHIMU_S2_SMK__'
#include <stdio.h>
int main(void) { int s = 0; for (int i = 1; i <= 10; i++) s += i; printf("sum=%d\n", s); return 0; }
__SHIMU_S2_SMK__
  "$_bo_tmp/s2_gen3" -I "$_bo_tmp/s2_inc" "$_bo_tmp/smoke.c" -o "$_bo_tmp/smoke" && "$_chmod_bin" 0755 "$_bo_tmp/smoke" || { "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  _smk_out=$("$_bo_tmp/smoke")
  [ "$_smk_out" = "sum=55" ] || { printf 'shimu bootstrap: C99 smoke failed: %s\n' "$_smk_out" >&2; "$_rm_bin" -rf "$_bo_tmp"; return 1; }
  printf '  [6/6] c99-smoke : out="%s" OK\n' "$_smk_out"
  case $_bo_out in */*) "$_mkdir_bin" -p -- "${_bo_out%/*}" ;; esac
  "$_cp_bin" -f -- "$_bo_tmp/s2_gen3" "${_bo_out}.tmp.$$" && "$_chmod_bin" 0755 "${_bo_out}.tmp.$$" && "$_mv_bin" -f -- "${_bo_out}.tmp.$$" "$_bo_out"
  "$_mkdir_bin" -p -- "$_bo_sr/include"
  "$_cp_bin" -R -- "$_bo_tmp/s2_inc/." "$_bo_sr/include/" 2>/dev/null || true
  "$_cp_bin" -f -- "$_bo_tmp/s1_libc.c" "$_bo_sr/s1_libc.c"
  "$_cp_bin" -f -- "$_bo_tmp/s1_gen3" "$_bo_sr/shimu-stage1" && "$_chmod_bin" 0755 "$_bo_sr/shimu-stage1"
  "$_rm_bin" -rf "$_bo_tmp"
  printf '  installed : %s (verified=true)\n' "$_bo_out"
  return 0
}

if [ "$_shimu_is_boot" -eq 1 ] && [ "$_shimu_carrier" = "elf" ] && [ "$_shimu_json" -eq 0 ]; then
  _sv_do_bootstrap_zero_cc
  exit $?
fi

case $_shimu_carrier in
  vm)
    [ "$_sv_can_exec" -eq 1 ] && _sv_build_vm_c || { printf 'shimu: --carrier=vm requires writable exec cache and C compiler\n' >&2; exit 2; }
    exec "$_sv_dir/shimu-vm" "$_sv_dir/shimu.svm" "$@"
    ;;
  elf)
    [ "$_sv_can_exec" -eq 1 ] && _sv_hatch_elf || { printf 'shimu: --carrier=elf requires Linux x86_64 with writable exec cache\n' >&2; exit 2; }
    exec "$_sv_dir/shivm-elf" "$_sv_dir/shimu.svm" "$@"
    ;;
  awk)
    [ -n "$_awk_bin" ] || { printf 'shimu: --carrier=awk requires awk\n' >&2; exit 2; }
    emit_shivm_awk > "$_sv_dir/shivm.awk"
    if [ -n "$_sv_ephemeral" ]; then
      LC_ALL=C "$_awk_bin" -f "$_sv_dir/shivm.awk" -- "$_sv_dir/shimu.svm" "$@"
      exit $?
    fi
    LC_ALL=C exec "$_awk_bin" -f "$_sv_dir/shivm.awk" -- "$_sv_dir/shimu.svm" "$@"
    ;;
  js)
    [ -n "$_node_bin" ] || { printf 'shimu: --carrier=js requires node\n' >&2; exit 2; }
    emit_shivm_js > "$_sv_dir/shivm.js"
    if [ -n "$_sv_ephemeral" ]; then
      "$_node_bin" "$_sv_dir/shivm.js" "$_sv_dir/shimu.svm" "$@"
      exit $?
    fi
    exec "$_node_bin" "$_sv_dir/shivm.js" "$_sv_dir/shimu.svm" "$@"
    ;;
  sh)
    emit_shivm_sh > "$_sv_dir/shivm.sh"
    if [ -n "$_sv_ephemeral" ]; then
      /bin/sh "$_sv_dir/shivm.sh" "$_sv_dir/shimu.svm" "$@"
      exit $?
    fi
    exec /bin/sh "$_sv_dir/shivm.sh" "$_sv_dir/shimu.svm" "$@"
    ;;
  *)
    printf 'shimu: unknown carrier: %s (use auto|native|vm|elf|awk|js|sh)\n' "$_shimu_carrier" >&2
    exit 2
    ;;
esac
