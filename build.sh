#!/bin/sh
# ============================================================================
# build.sh - Pure POSIX sh amalgamator for shimu (shivm-powered architecture)
#
# Compiles the single canonical C99 interpreter (src/c/*.c) once via Stage-2
# (--target shivm) into shimu.svm, and assembles src/carrier/, src/host/,
# shivm/, src/c/, and src/web/ into:
#   ./shimu.cmd  Polymorphic plain-text carrier (POSIX sh + Windows cmd/.NET + HTML5 + C99)
#   ./shimu      Thin #!/bin/sh companion launcher (enables #!/usr/bin/env shimu)
#
# Usage:
#   ./build.sh                 Build ./shimu.cmd and ./shimu from src/
#   ./build.sh --check         Verify ./shimu.cmd and ./shimu match src/ (exit 1 if stale)
#   ./build.sh --emit-c <out>  Emit amalgamated C99 source to <out> (or '-')
#   ./build.sh --wasm [out]    Build Tier-1 WebAssembly runtime (default: ./dist/shimu.wasm)
#   ./build.sh --shivm [out]   Build universal shivm/0 bytecode (default: ./dist/shimu.svm)
# ============================================================================
set -eu

LC_ALL=C
export LC_ALL

DIR=$(cd "$(dirname "$0")" && pwd)
OUT="$DIR/shimu.cmd"
LAUNCHER="$DIR/shimu"
TMPD=$(umask 077 && mktemp -d "${TMPDIR:-/tmp}/shimu_build.XXXXXX")
TMP="$TMPD/amalg"
TMP_BODY="$TMPD/body"
TMP_LAUNCH="$TMPD/launch"
trap 'rm -rf "$TMPD"' EXIT

compute_build_id() {
  # Deterministic fingerprint over all carrier, host, shivm, C99, compiler, expert, and web sources
  _ck=$(cat "$DIR/src/carrier/"*.sh "$DIR/src/carrier/"*.ps1 \
    "$DIR/src/host/"* \
    "$DIR/shivm/core/shivm.c" "$DIR/shivm/core/shivm.sh" "$DIR/shivm/core/shivm.js" \
    "$DIR/shivm/carriers/shivm.awk" "$DIR/shivm/carriers/shivm.ps1" "$DIR/shivm/carriers/shivm_browser.js" \
    "$DIR/shivm/boosters/gen_elf_x86_64.sva" \
    "$DIR/src/c/"*.c \
    "$DIR/base/cc/stage1/stage1.c0" "$DIR/base/cc/stage1/s1_libc.c" \
    "$DIR/base/cc/stage1/sysroot/"*.h "$DIR/base/cc/stage1/sysroot/sys/"*.h \
    "$DIR/base/cc/stage2/s2.h" "$DIR/base/cc/stage2/s2_"*.c \
    "$DIR/base/cc/stage2/sysroot/"*.h "$DIR/base/cc/stage2/sysroot/arpa/"*.h \
    "$DIR/base/cc/stage2/sysroot/netinet/"*.h "$DIR/base/cc/stage2/sysroot/sys/"*.h \
    "$DIR/src/tools/install_expert.shimu" "$DIR/src/tools/cc_expert.shimu" \
    "$DIR/src/web/02_studio.html" "$DIR/src/web/03_wasm_host.js" | cksum)
  set -- $_ck
  BUILD_ID="${1}-${2}"
}

compute_sha256_file() {
  if command -v sha256sum >/dev/null 2>&1; then
    _s=$(sha256sum < "$1"); SHA256_VAL=${_s%% *}
  elif command -v shasum >/dev/null 2>&1; then
    _s=$(shasum -a 256 < "$1"); SHA256_VAL=${_s%% *}
  elif command -v openssl >/dev/null 2>&1; then
    _s=$(openssl dgst -sha256 -r < "$1"); SHA256_VAL=${_s%% *}
  elif command -v python3 >/dev/null 2>&1; then
    SHA256_VAL=$(python3 -W ignore -c 'import hashlib, sys; print(hashlib.sha256(sys.stdin.buffer.read()).hexdigest())' < "$1")
  else
    SHA256_VAL=""
  fi
}

subst_build_id() {
  while IFS= read -r _line || [ -n "$_line" ]; do
    case $_line in
      *'@@SHIMU_BUILD_ID@@'*)
        _pre=${_line%%@@SHIMU_BUILD_ID@@*}
        _post=${_line#*@@SHIMU_BUILD_ID@@}
        printf '%s%s%s\n' "$_pre" "$BUILD_ID" "$_post"
        ;;
      *)
        printf '%s\n' "$_line"
        ;;
    esac
  done
}

emit_c_str_lines_array() {
  # emit_c_str_lines_array <C_SYMBOL> <FILE>
  printf '#if !defined(__wasm__)\n'
  printf 'static const char *const %s[] = {\n' "$1"
  if command -v awk >/dev/null 2>&1; then
    awk '{
      s = $0
      gsub(/\\/, "\\\\", s)
      gsub(/"/, "\\\"", s)
      printf "  \"%s\\n\",\n", s
    }' < "$2"
  else
    while IFS= read -r _cln || [ -n "$_cln" ]; do
      _out=""
      _rem=$_cln
      while [ -n "$_rem" ]; do
        _r=${_rem#?}; _ch=${_rem%"$_r"}; _rem=$_r
        case $_ch in
          '\') _out="${_out}\\\\" ;;
          '"') _out="${_out}\\\"" ;;
          *)   _out="${_out}${_ch}" ;;
        esac
      done
      printf '  "%s\\n",\n' "$_out"
    done < "$2"
  fi
  printf '  NULL\n};\n'
  printf '#else\nstatic const char *const %s[] = { NULL };\n#endif\n' "$1"
}

emit_stage2_unity_src() {
  cat "$DIR/base/cc/stage2/s2.h"
  for _s2m in s2_pp.c s2_lex.c s2_type.c s2_parse.c s2_x64.c s2_arm64.c s2_elf.c s2_macho.c s2_pe.c s2_wasm.c s2_wasi_rt.c s2_shivm_rt.c s2_shivm.c s2_main.c; do
    printf '\n'
    grep -v '^#include "s2\.h"$' "$DIR/base/cc/stage2/$_s2m"
  done
}

emit_stage2_wasm_inproc_c() {
  printf '#define S2_EMBEDDED 1\n'
  cat "$DIR/base/cc/stage2/s2.h"
  for _s2m in s2_pp.c s2_lex.c s2_type.c s2_parse.c s2_wasm.c s2_wasi_rt.c s2_main.c; do
    printf '\n'
    grep -v '^#include "s2\.h"$' "$DIR/base/cc/stage2/$_s2m"
  done
  printf '\n#undef S2_EMBEDDED\n'
}

emit_stage2_sysroot_raw() {
  for _hf in "$DIR/base/cc/stage2/sysroot/"*.h \
             "$DIR/base/cc/stage2/sysroot/arpa/"*.h \
             "$DIR/base/cc/stage2/sysroot/netinet/"*.h \
             "$DIR/base/cc/stage2/sysroot/sys/"*.h; do
    [ -f "$_hf" ] || continue
    _hrel=${_hf#"$DIR/base/cc/stage2/sysroot/"}
    printf '@@@SHIMU_S2_HDR:%s\n' "$_hrel"
    cat "$_hf"
  done
}

emit_stage1_c0_c_array() {
  emit_c_str_lines_array SHIMU_STAGE1_C0_LINES "$DIR/base/cc/stage1/stage1.c0"
  printf '\n'
  emit_c_str_lines_array SHIMU_STAGE1_LIBC_LINES "$DIR/base/cc/stage1/s1_libc.c"
  printf '\n#if !defined(__wasm__)\n'
  printf 'static const struct { const char *rel; const char *data; } SHIMU_STAGE1_SYSROOT[] = {\n'
  for _hf in "$DIR/base/cc/stage1/sysroot/"*.h "$DIR/base/cc/stage1/sysroot/sys/"*.h; do
    [ -f "$_hf" ] || continue
    _hrel=${_hf#"$DIR/base/cc/stage1/sysroot/"}
    printf '  { "%s",\n' "$_hrel"
    if command -v awk >/dev/null 2>&1; then
      awk '{
        s = $0
        gsub(/\\/, "\\\\", s)
        gsub(/"/, "\\\"", s)
        printf "    \"%s\\n\"\n", s
      }' < "$_hf"
    else
      while IFS= read -r _hln || [ -n "$_hln" ]; do
        _ho=""
        _hr=$_hln
        while [ -n "$_hr" ]; do
          _hx=${_hr#?}; _hc=${_hr%"$_hx"}; _hr=$_hx
          case $_hc in
            '\') _ho="${_ho}\\\\" ;;
            '"') _ho="${_ho}\\\"" ;;
            *)   _ho="${_ho}${_hc}" ;;
          esac
        done
        printf '    "%s\\n"\n' "$_ho"
      done < "$_hf"
    fi
    printf '  },\n'
  done
  printf '  { NULL, NULL }\n};\n'
  printf '#else\nstatic const struct { const char *rel; const char *data; } SHIMU_STAGE1_SYSROOT[] = { { NULL, NULL } };\n#endif\n'
  _s2_unity="$TMPD/stage2_unity.c"
  _s2_srraw="$TMPD/stage2_sysroot.txt"
  emit_stage2_unity_src > "$_s2_unity"
  emit_stage2_sysroot_raw > "$_s2_srraw"
  printf '\n'
  emit_c_str_lines_array SHIMU_STAGE2_C_LINES "$_s2_unity"
  printf '\n'
  emit_c_str_lines_array SHIMU_STAGE2_SYSROOT_LINES "$_s2_srraw"
}

emit_install_expert_c_array() {
  emit_c_str_lines_array SHIMU_INSTALL_EXPERT_LINES "$DIR/src/tools/install_expert.shimu"
}

emit_cc_expert_src() {
  subst_build_id < "$DIR/src/tools/cc_expert.shimu"
}

emit_cc_expert_c_array() {
  emit_cc_expert_src > "$TMPD/cc_expert.shimu"
  emit_c_str_lines_array SHIMU_CC_EXPERT_LINES "$TMPD/cc_expert.shimu"
}

emit_amalgamated_c() {
  for _cf in "$DIR/src/c/"*.c; do
    [ -f "$_cf" ] || continue
    case $_cf in
      */29k_builtins_cc.c) emit_stage1_c0_c_array; printf '\n'; emit_stage2_wasm_inproc_c; printf '\n' ;;
      */30_eval_cli.c) emit_install_expert_c_array; printf '\n'; emit_cc_expert_c_array; printf '\n' ;;
    esac
    if grep -q '^__SHIMU_C_EOF__$' "$_cf" 2>/dev/null; then
      printf 'build.sh error: %s contains reserved heredoc marker __SHIMU_C_EOF__\n' "$_cf" >&2
      exit 1
    fi
    if grep -q '@@SHIMU_BUILD_ID@@' "$_cf" 2>/dev/null; then
      subst_build_id < "$_cf"
    else
      cat "$_cf"
    fi
    printf '\n'
  done
}

build_shimu_svm() {
  _svm_out=$1
  _sc="$TMPD/shimu_shivm.c"
  _s2bin="$TMPD/stage2"
  emit_amalgamated_c > "$_sc"
  if [ ! -x "$_s2bin" ]; then
    if command -v cc >/dev/null 2>&1; then
      cc -std=c89 -O2 -I "$DIR/base/cc/stage2" "$DIR/base/cc/stage2/stage2.c" -o "$_s2bin"
    elif command -v gcc >/dev/null 2>&1; then
      gcc -std=c89 -O2 -I "$DIR/base/cc/stage2" "$DIR/base/cc/stage2/stage2.c" -o "$_s2bin"
    elif command -v clang >/dev/null 2>&1; then
      clang -std=c89 -O2 -I "$DIR/base/cc/stage2" "$DIR/base/cc/stage2/stage2.c" -o "$_s2bin"
    else
      printf 'build.sh: no host C compiler found to build Stage-2 compiler\n' >&2
      exit 1
    fi
  fi
  "$_s2bin" --target shivm -I "$DIR/base/cc/stage2/sysroot" "$_sc" -o "$_svm_out"
}

build_gen_elf_svm() {
  _gelf_out=$1
  if [ -s "$DIR/shivm/build/svasm1.svm" ] && command -v cc >/dev/null 2>&1; then
    if [ ! -x "$TMPD/shivm_host" ]; then
      cc -O2 "$DIR/shivm/core/shivm.c" -o "$TMPD/shivm_host"
    fi
    "$TMPD/shivm_host" "$DIR/shivm/build/svasm1.svm" "$DIR/shivm/boosters/gen_elf_x86_64.sva" "$_gelf_out"
  else
    sh "$DIR/shivm/seed/svasm.sh" "$DIR/shivm/boosters/gen_elf_x86_64.sva" "$_gelf_out"
  fi
}

emit_win_ps1() {
  sed -e '1s/^\xef\xbb\xbf//' "$DIR/src/carrier/shimu_win_entry.ps1" | while IFS= read -r _pln || [ -n "$_pln" ]; do
    case $_pln in
      '@@SHIMU_WIN_SHIVM_CS@@')
        sed -e '1s/^\xef\xbb\xbf//' -e '/^\$rc = \[ShivmRunner\]::Run/,$d' "$DIR/shivm/carriers/shivm.ps1"
        ;;
      '@@SHIMU_WIN_HOST_CS@@')
        sed -e '1s/^\xef\xbb\xbf//' "$DIR/src/host/shimu_host_win.ps1"
        ;;
      *'@@SHIMU_BUILD_ID@@'*)
        _pre=${_pln%%@@SHIMU_BUILD_ID@@*}
        _post=${_pln#*@@SHIMU_BUILD_ID@@}
        printf '%s%s%s\n' "$_pre" "$BUILD_ID" "$_post"
        ;;
      *)
        printf '%s\n' "$_pln"
        ;;
    esac
  done
}

emit_web_studio() {
  while IFS= read -r _wln || [ -n "$_wln" ]; do
    case $_wln in
      '@@SHIMU_WEB_SHIVM_JS@@')
        sed 's/^export //' "$DIR/shivm/carriers/shivm_browser.js"
        ;;
      '@@SHIMU_WEB_HOST_JS@@')
        sed 's/^export //' "$DIR/src/host/shimu_host_js.mjs"
        ;;
      *)
        printf '%s\n' "$_wln"
        ;;
    esac
  done < "$DIR/src/web/02_studio.html"
}

check_polyglot_safety() {
  for _f in "$DIR/src/carrier/"*.sh "$DIR/src/carrier/"*.ps1 \
    "$DIR/src/host/shimu_host_posix.c" "$DIR/src/host/shimu_host_win.ps1" \
    "$DIR/shivm/core/shivm.c" "$DIR/shivm/core/shivm.sh" "$DIR/shivm/core/shivm.js" \
    "$DIR/shivm/carriers/shivm.awk" "$DIR/shivm/carriers/shivm.ps1" \
    "$DIR/src/c/"*.c \
    "$DIR/base/cc/stage1/stage1.c0" "$DIR/base/cc/stage1/s1_libc.c" \
    "$DIR/base/cc/stage1/sysroot/"*.h "$DIR/base/cc/stage1/sysroot/sys/"*.h \
    "$DIR/base/cc/stage2/s2.h" "$DIR/base/cc/stage2/s2_"*.c \
    "$DIR/base/cc/stage2/sysroot/"*.h "$DIR/base/cc/stage2/sysroot/arpa/"*.h \
    "$DIR/base/cc/stage2/sysroot/netinet/"*.h "$DIR/base/cc/stage2/sysroot/sys/"*.h \
    "$DIR/src/tools/install_expert.shimu" "$DIR/src/tools/cc_expert.shimu"; do
    [ -f "$_f" ] || continue
    if grep -q -- '-->' "$_f" 2>/dev/null; then
      printf 'build.sh error: %s contains "-->" which breaks the HTML5 polyglot comment\n' "$_f" >&2
      exit 1
    fi
    if grep -q '^__SHIMU_POLY_TAIL__$' "$_f" 2>/dev/null; then
      printf 'build.sh error: %s contains reserved marker __SHIMU_POLY_TAIL__\n' "$_f" >&2
      exit 1
    fi
    if grep -q '^__SHIMU_INSTALL_EXPERT_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_CC_EXPERT_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_STAGE1_C0_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_STAGE1_LIBC_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_STAGE1_SYSROOT_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_STAGE2_C_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_STAGE2_SYSROOT_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIVM_C_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIMU_HOST_POSIX_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIVM_AWK_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIVM_JS_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIVM_SH_EOF__$' "$_f" 2>/dev/null || \
       grep -q '^__SHIVM_GEN_ELF_EOF__$' "$_f" 2>/dev/null; then
      printf 'build.sh error: %s contains reserved heredoc marker\n' "$_f" >&2
      exit 1
    fi
  done
  for _f in "$DIR/src/web/"* "$DIR/shivm/carriers/shivm_browser.js" "$DIR/src/host/shimu_host_js.mjs"; do
    [ -f "$_f" ] || continue
    if grep -q '^__SHIMU_POLY_TAIL__$' "$_f" 2>/dev/null; then
      printf 'build.sh error: %s contains reserved marker __SHIMU_POLY_TAIL__\n' "$_f" >&2
      exit 1
    fi
  done
}

emit_launcher() {
  printf '%s\n' \
    '#!/bin/sh' \
    '# shimu launcher — delegates to the polymorphic shimu.cmd carrier (enables #!/usr/bin/env shimu)' \
    '_p=$0' \
    'if [ -L "$_p" ] && command -v readlink >/dev/null 2>&1; then' \
    '  _t=$(readlink "$_p" 2>/dev/null || true)' \
    '  case $_t in /*) _p=$_t ;; ?*) _p="${_p%/*}/$_t" ;; esac' \
    'fi' \
    '_d=${_p%/*}; [ "$_d" = "$_p" ] && _d=.' \
    'exec /bin/sh "$_d/shimu.cmd" "$@"'
}

assemble_shimu() {
  _dest=$1
  check_polyglot_safety

  _shimu_svm="$TMPD/shimu.svm"
  _gen_elf_svm="$TMPD/gen_elf_x86_64.svm"
  build_shimu_svm "$_shimu_svm"
  build_gen_elf_svm "$_gen_elf_svm"

  {
    # CRLF Windows cmd.exe header tucked cleanly inside POSIX sh single quotes
    printf ": '\r\n"
    printf "@echo off\r\n"
    printf "setlocal\r\n"
    printf 'set "SHIMU_SELF=%%~f0"\r\n'
    printf 'set "SHIMU_B=SHIMU_WIN_PS1_BEGIN"\r\n'
    printf 'set "SHIMU_E=SHIMU_WIN_PS1_END"\r\n'
    printf 'set SHIMU_RAW_ARGS=%%*\r\n'
    printf 'powershell -NoProfile -ExecutionPolicy Bypass -Command "$s=[IO.File]::ReadAllText($env:SHIMU_SELF,[Text.Encoding]::UTF8);$k=$env:SHIMU_B+[char]10;$a=$s.IndexOf($k);if($a -lt 0){$k=$env:SHIMU_B+[char]13+[char]10;$a=$s.IndexOf($k)};$b=$s.IndexOf($env:SHIMU_E,$a);& ([ScriptBlock]::Create($s.Substring($a+$k.Length,$b-$a-$k.Length)))"\r\n'
    printf "exit /b %%ERRORLEVEL%%\r\n"
    # A browser looks for the charset only in the first 1024 bytes
    printf '<meta charset="utf-8"><!-- '"'"'\n'
    printf '# __SHIMU_SH_START__\n'
    printf '# NOTE: Amalgamated by ./build.sh from src/{carrier,host,c,web}/ + shivm/ — edit src/ instead.\n'

    # Tier-0 fast auto-delegation preamble (runs before heredocs for ~2 ms native startup)
    _skip1=1
    while IFS= read -r _ln || [ -n "$_ln" ]; do
      if [ "$_skip1" -eq 1 ]; then
        _skip1=0
        case $_ln in '#!'*) continue ;; esac
      fi
      case $_ln in
        *'@@SHIMU_BUILD_ID@@'*)
          _pre=${_ln%%@@SHIMU_BUILD_ID@@*}
          _post=${_ln#*@@SHIMU_BUILD_ID@@}
          _ln="${_pre}${BUILD_ID}${_post}"
          ;;
      esac
      printf '%s\n' "$_ln"
    done < "$DIR/src/carrier/00_delegate.sh"

    printf '\n# ---- Embedded shivm/0 Carriers & POSIX SYS 8 Host Bridge -----------------\n'
    printf '_sv_cat() {\n'
    printf '  if [ -x /bin/cat ]; then /bin/cat "$@"\n'
    printf '  elif [ -x /usr/bin/cat ]; then /usr/bin/cat "$@"\n'
    printf '  elif command -v cat >/dev/null 2>&1; then cat "$@"\n'
    printf '  else while IFS= read -r _cl || [ -n "$_cl" ]; do printf '\''%%s\\n'\'' "$_cl"; done\n'
    printf '  fi\n'
    printf '}\n'
    printf 'emit_shivm_c() {\n'
    printf "_sv_cat <<'__SHIVM_C_EOF__'\n"
    cat "$DIR/shivm/core/shivm.c"
    printf '__SHIVM_C_EOF__\n'
    printf '}\n'
    printf 'emit_shimu_host_posix_c() {\n'
    printf "_sv_cat <<'__SHIMU_HOST_POSIX_EOF__'\n"
    cat "$DIR/src/host/shimu_host_posix.c"
    printf '__SHIMU_HOST_POSIX_EOF__\n'
    printf '}\n'
    printf 'emit_shivm_awk() {\n'
    printf "_sv_cat <<'__SHIVM_AWK_EOF__'\n"
    cat "$DIR/shivm/carriers/shivm.awk"
    printf '__SHIVM_AWK_EOF__\n'
    printf '}\n'
    printf 'emit_shivm_js() {\n'
    printf "_sv_cat <<'__SHIVM_JS_EOF__'\n"
    cat "$DIR/shivm/core/shivm.js"
    printf '__SHIVM_JS_EOF__\n'
    printf '}\n'
    printf 'emit_shivm_sh() {\n'
    printf "_sv_cat <<'__SHIVM_SH_EOF__'\n"
    cat "$DIR/shivm/core/shivm.sh"
    printf '__SHIVM_SH_EOF__\n'
    printf '}\n'
    printf 'emit_shivm_gen_elf_svm() {\n'
    printf "_sv_cat <<'__SHIVM_GEN_ELF_EOF__'\n"
    cat "$_gen_elf_svm"
    printf '__SHIVM_GEN_ELF_EOF__\n'
    printf '}\n'

    printf '\n# ---- Embedded C99 Self-Hosting Interpreter Source (Tier-0 --compile) -----\n'
    printf 'emit_c_source() {\n'
    printf "_sv_cat <<'__SHIMU_C_EOF__'\n"
    emit_amalgamated_c
    printf '__SHIMU_C_EOF__\n'
    printf '}\n'

    printf '\n# ---- Embedded Zero-GCC Self-Hosting Stage-1/Stage-2 Compilers ------------\n'
    printf 'emit_stage1_c0() {\n'
    printf "_sv_cat <<'__SHIMU_STAGE1_C0_EOF__'\n"
    cat "$DIR/base/cc/stage1/stage1.c0"
    printf '__SHIMU_STAGE1_C0_EOF__\n'
    printf '}\n'
    printf 'emit_stage1_libc() {\n'
    printf "_sv_cat <<'__SHIMU_STAGE1_LIBC_EOF__'\n"
    cat "$DIR/base/cc/stage1/s1_libc.c"
    printf '__SHIMU_STAGE1_LIBC_EOF__\n'
    printf '}\n'
    printf 'emit_stage1_sysroot_archive() {\n'
    printf "_sv_cat <<'__SHIMU_STAGE1_SYSROOT_EOF__'\n"
    for _hf in "$DIR/base/cc/stage1/sysroot/"*.h "$DIR/base/cc/stage1/sysroot/sys/"*.h; do
      [ -f "$_hf" ] || continue
      _hrel=${_hf#"$DIR/base/cc/stage1/sysroot/"}
      printf '@@@SHIMU_S1_HDR:%s\n' "$_hrel"
      cat "$_hf"
    done
    printf '__SHIMU_STAGE1_SYSROOT_EOF__\n'
    printf '}\n'
    printf 'emit_stage2_c() {\n'
    printf "_sv_cat <<'__SHIMU_STAGE2_C_EOF__'\n"
    emit_stage2_unity_src
    printf '__SHIMU_STAGE2_C_EOF__\n'
    printf '}\n'
    printf 'emit_stage2_sysroot_archive() {\n'
    printf "_sv_cat <<'__SHIMU_STAGE2_SYSROOT_EOF__'\n"
    emit_stage2_sysroot_raw
    printf '__SHIMU_STAGE2_SYSROOT_EOF__\n'
    printf '}\n'
    printf 'emit_install_expert() {\n'
    printf "_sv_cat <<'__SHIMU_INSTALL_EXPERT_EOF__'\n"
    cat "$DIR/src/tools/install_expert.shimu"
    printf '__SHIMU_INSTALL_EXPERT_EOF__\n'
    printf '}\n'
    printf 'emit_cc_expert() {\n'
    printf "_sv_cat <<'__SHIMU_CC_EXPERT_EOF__'\n"
    emit_cc_expert_src
    printf '__SHIMU_CC_EXPERT_EOF__\n'
    printf '}\n'

    printf '\n'
    subst_build_id < "$DIR/src/carrier/90_shivm_run.sh"

    printf 'exit $?\n'
    printf ": <<'__SHIMU_POLY_TAIL__'\n"
    printf 'SHIMU_WIN_PS1_BEGIN\n'
    emit_win_ps1
    printf 'SHIMU_WIN_PS1_END\n'
    printf -- '-->\n'
    printf '<script type="text/plain" id="shimu-svm-data">\n'
    printf 'SHIMU_SVM_BEGIN\n'
    cat "$_shimu_svm"
    printf 'SHIMU_SVM_END\n'
    printf '</script>\n'
    emit_web_studio
    printf '__SHIMU_POLY_TAIL__\n'
  } > "$TMP_BODY"

  # Compute self-verification checksums over TMP_BODY and stamp them at lines 13-14
  _bck=$(cksum < "$TMP_BODY")
  set -- $_bck
  CKSUM_VAL="${1}-${2}"
  compute_sha256_file "$TMP_BODY"

  {
    _n=0
    while IFS= read -r _ln || [ -n "$_ln" ]; do
      _n=$((_n + 1))
      printf '%s\n' "$_ln"
      if [ "$_n" -eq 12 ]; then
        printf '# SHIMU_CKSUM=%s\n' "$CKSUM_VAL"
        if [ -n "$SHA256_VAL" ]; then
          printf '# SHIMU_SHA256=%s\n' "$SHA256_VAL"
        fi
      fi
    done < "$TMP_BODY"
  } > "$_dest"
}

mode="build"
emit_c_target=""
wasm_target="$DIR/dist/shimu.wasm"
shivm_target="$DIR/dist/shimu.svm"

while [ $# -gt 0 ]; do
  case $1 in
    --check)
      mode="check"; shift
      ;;
    --emit-c)
      shift
      [ $# -eq 0 ] && { printf 'build.sh: --emit-c requires a path (or -)\n' >&2; exit 2; }
      mode="emit-c"; emit_c_target=$1; shift
      ;;
    --wasm)
      mode="wasm"; shift
      if [ $# -gt 0 ]; then
        case $1 in
          -*) ;;
          *) wasm_target=$1; shift ;;
        esac
      fi
      ;;
    --shivm)
      mode="shivm"; shift
      if [ $# -gt 0 ]; then
        case $1 in
          -*) ;;
          *) shivm_target=$1; shift ;;
        esac
      fi
      ;;
    -h|--help)
      printf '%s\n' \
        "Usage: ./build.sh [--check | --emit-c <path|-> | --wasm [out.wasm] | --shivm [out.svm]]" \
        "  (default)            Amalgamate src/{carrier,host,c,web}/ + shivm/ into ./shimu.cmd + ./shimu" \
        "  --check              Exit 0 if ./shimu.cmd and ./shimu match src/, else exit 1" \
        "  --emit-c <out>       Write amalgamated C99 source to <out> (or stdout for -)" \
        "  --wasm [out.wasm]    Compile C99 VM to Tier-1 wasm32-wasi reactor (default: ./dist/shimu.wasm)" \
        "  --shivm [out.svm]    Compile C99 VM to universal shivm/0 bytecode (default: ./dist/shimu.svm)"
      exit 0
      ;;
    *)
      printf 'build.sh: unknown option: %s\n' "$1" >&2
      exit 2
      ;;
  esac
done

compute_build_id

case $mode in
  emit-c)
    if [ "$emit_c_target" = "-" ]; then
      emit_amalgamated_c
    else
      emit_amalgamated_c > "$emit_c_target"
    fi
    ;;
  wasm)
    _wc="$TMPD/shimu_wasm.c"
    emit_amalgamated_c > "$_wc"
    mkdir -p "$(dirname "$wasm_target")"
    _wflags="${SHIMU_WASM_OPT:--O2} -s -mexec-model=reactor -Wl,--import-memory"
    _ext_zig="${SHIMU_EXT_HOME:-${HOME:-}/.shimu/ext}/_data/zig/zig/zig"
    _shr_zig="${HOME:-}/.local/share/shimu/ext/_data/zig/zig/zig"
    if [ -n "${WASM_CC:-}" ]; then
      # shellcheck disable=SC2086
      $WASM_CC $_wflags "$_wc" -o "$wasm_target"
    elif command -v zig >/dev/null 2>&1; then
      # shellcheck disable=SC2086
      zig cc -target wasm32-wasi $_wflags "$_wc" -o "$wasm_target"
    elif [ -x "$_ext_zig" ]; then
      # shellcheck disable=SC2086
      "$_ext_zig" cc -target wasm32-wasi $_wflags "$_wc" -o "$wasm_target"
    elif [ -x "$_shr_zig" ]; then
      # shellcheck disable=SC2086
      "$_shr_zig" cc -target wasm32-wasi $_wflags "$_wc" -o "$wasm_target"
    else
      printf 'build.sh --wasm: no wasm32-wasi compiler found\n' >&2
      printf '  Power up zero-sudo: shimu -x powerup --install zig  (or: shimu -x ext install zig)\n' >&2
      printf '  Or set WASM_CC="clang --target=wasm32-wasi --sysroot=..."\n' >&2
      exit 1
    fi
    _wsz=$(wc -c < "$wasm_target")
    printf 'Built %s (%s bytes, build-id: %s)\n' "$wasm_target" "$_wsz" "$BUILD_ID"
    ;;
  shivm)
    mkdir -p "$(dirname "$shivm_target")"
    build_shimu_svm "$shivm_target"
    _ssz=$(wc -c < "$shivm_target")
    printf 'Built %s (%s bytes, build-id: %s)\n' "$shivm_target" "$_ssz" "$BUILD_ID"
    ;;
  check)
    if [ ! -f "$OUT" ] || [ ! -f "$LAUNCHER" ]; then
      printf 'build.sh --check FAILED: %s or %s does not exist (run ./build.sh)\n' "$OUT" "$LAUNCHER" >&2
      exit 1
    fi
    assemble_shimu "$TMP"
    emit_launcher > "$TMP_LAUNCH"
    if cmp -s "$TMP" "$OUT" && cmp -s "$TMP_LAUNCH" "$LAUNCHER"; then
      exit 0
    else
      printf 'build.sh --check FAILED: %s or %s is out of date with src/ (run ./build.sh)\n' "$OUT" "$LAUNCHER" >&2
      exit 1
    fi
    ;;
  build)
    assemble_shimu "$TMP"
    emit_launcher > "$TMP_LAUNCH"
    sh -n "$TMP"
    sh -n "$TMP_LAUNCH"
    chmod +x "$TMP" "$TMP_LAUNCH"
    mv "$TMP" "$OUT"
    mv "$TMP_LAUNCH" "$LAUNCHER"
    _lines=$(wc -l < "$OUT")
    printf 'Built %s (%s lines, build-id: %s) + %s\n' "$OUT" "$_lines" "$BUILD_ID" "$LAUNCHER"
    ;;
esac
