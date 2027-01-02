#!/bin/sh
# pack/bundle.sh — Bundles core/shivm.sh + carriers/shivm.awk + gen_elf_x86_64.svm
# into ONE standalone plain-text drop-anywhere file (`build/shivm-one`).
# Drop `shivm-one` on ANY Unix box (even noexec / read-only / zero-cc) and run:
#   sh shivm-one <program.svm> [args...]
set -eu
set -f
LC_ALL=C
export LC_ALL

DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUT=${1:-"$DIR/build/shivm-one"}

mkdir -p "$(dirname -- "$OUT")"
if [ ! -f "$DIR/build/gen_elf_x86_64.svm" ]; then
  sh "$DIR/seed/svasm.sh" "$DIR/boosters/gen_elf_x86_64.sva" "$DIR/build/gen_elf_x86_64.svm"
fi

# Content-addressed cache key so updated shivm-one never runs stale cached ELF/scripts (pure POSIX sh, zero awk!)
_ck=$(cat "$DIR/core/shivm.sh" "$DIR/carriers/shivm.awk" "$DIR/build/gen_elf_x86_64.svm" | cksum)
set -- $_ck
BUNDLE_TAG="${1}-${2}"

{
  printf '#!/bin/sh\n'
  printf '# shivm-one — Single-file drop-anywhere shivm/0 bundle (POSIX sh + POSIX awk + zero-cc x86_64 ELF booster)\n'
  printf '# Usage: sh shivm-one [--carrier=auto|elf|awk|sh] [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]\n'
  printf 'set -eu\nset -f\nLC_ALL=C\nexport LC_ALL\n'
  printf 'BUNDLE_TAG="%s"\n' "$BUNDLE_TAG"
  cat <<'HEADER'

SELF=$0
CARRIER=${SHIVM_CARRIER:-auto}
NO_EXEC=${SHIVM_NOEXEC:-0}
CACHE_DIR=${SHIVM_CACHE_DIR:-""}
OPT_NO_FS=0
OPT_RO_FS=0
OPT_MAX_STEPS=""
TMP_CLEANUP=""
cleanup_tmp() { if [ -n "$TMP_CLEANUP" ]; then rm -rf "$TMP_CLEANUP" 2>/dev/null || true; fi; }
trap cleanup_tmp EXIT INT TERM HUP

while [ "$#" -gt 0 ]; do
  case $1 in
    --carrier=*) CARRIER=${1#--carrier=}; shift ;;
    --carrier)
      if [ "$#" -lt 2 ]; then printf 'shivm-one: missing --carrier arg\n' >&2; exit 2; fi
      CARRIER=$2; shift 2 ;;
    --cache-dir=*) CACHE_DIR=${1#--cache-dir=}; shift ;;
    --cache-dir)
      if [ "$#" -lt 2 ]; then printf 'shivm-one: missing --cache-dir arg\n' >&2; exit 2; fi
      CACHE_DIR=$2; shift 2 ;;
    --no-fs) OPT_NO_FS=1; shift ;;
    --ro-fs) OPT_RO_FS=1; shift ;;
    --max-steps)
      if [ "$#" -lt 2 ]; then printf 'shivm-one: missing --max-steps arg\n' >&2; exit 2; fi
      case $2 in ''|*[!0-9]*) printf 'shivm-one: bad --max-steps\n' >&2; exit 2 ;; esac
      OPT_MAX_STEPS=$2; shift 2 ;;
    --) shift; break ;;
    --*) printf 'shivm-one: unknown option %s\n' "$1" >&2; exit 2 ;;
    *) break ;;
  esac
done

if [ "$#" -lt 1 ]; then
  printf 'usage: shivm-one [--carrier=auto|elf|awk|sh] [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]\n' >&2
  exit 2
fi

extract_part() {
  _tag=$1; _dst=$2; _in=0
  if [ -f "$_dst" ]; then return 0; fi
  _tmp="${_dst}.tmp.$$"
  : > "$_tmp" || return 1
  while IFS= read -r _l || [ -n "$_l" ]; do
    if [ "$_in" -eq 0 ]; then
      [ "$_l" = "### BEGIN $_tag ###" ] && _in=1
    else
      if [ "$_l" = "### END $_tag ###" ]; then
        mv -f "$_tmp" "$_dst" 2>/dev/null || { rm -f "$_tmp"; return 1; }
        return 0
      fi
      printf '%s\n' "$_l" >> "$_tmp"
    fi
  done < "$SELF"
  rm -f "$_tmp"
  return 1
}

pick_cache() {
  if [ -n "$CACHE_DIR" ]; then
    mkdir -p "$CACHE_DIR" 2>/dev/null && [ -w "$CACHE_DIR" ] && return 0
    return 1
  fi
  _xdg="${XDG_CACHE_HOME:-${HOME:-/nonexistent}/.cache}/shivm-one"
  case $_xdg in
    /nonexistent/*) ;;
    *)
      if [ ! -L "$_xdg" ] && mkdir -p "$_xdg" 2>/dev/null && [ -O "$_xdg" ] && [ -w "$_xdg" ]; then
        CACHE_DIR=$_xdg; return 0
      fi ;;
  esac
  if command -v mktemp >/dev/null 2>&1; then
    _td=$(umask 077 && mktemp -d "${TMPDIR:-/tmp}/shivm-one.XXXXXX" 2>/dev/null) || return 1
    CACHE_DIR=$_td; TMP_CLEANUP=$_td; return 0
  fi
  return 1
}

can_exec() {
  [ "$NO_EXEC" -eq 0 ] && [ -f "$1" ] && [ -x "$1" ] || return 1
  set +e; "$1" >/dev/null 2>&1; _r=$?; set -e
  [ "$_r" -eq 2 ]
}

try_elf() {
  [ "$NO_EXEC" -eq 0 ] || return 1
  [ "$(uname -s 2>/dev/null || echo x)" = "Linux" ] || return 1
  [ "$(uname -m 2>/dev/null || echo x)" = "x86_64" ] || return 1
  pick_cache || return 1
  ELF_BIN="$CACHE_DIR/shivm-native-$BUNDLE_TAG"
  if can_exec "$ELF_BIN"; then return 0; fi
  _gen="$CACHE_DIR/gen_elf-$BUNDLE_TAG.svm"
  extract_part "GEN_ELF_SVM" "$_gen" || return 1
  _tmp="$ELF_BIN.$$"
  if command -v awk >/dev/null 2>&1; then
    _awk="$CACHE_DIR/shivm-$BUNDLE_TAG.awk"
    extract_part "SHIVM_AWK" "$_awk" || return 1
    LC_ALL=C awk -f "$_awk" -- "$_gen" "$_tmp" 2>/dev/null || { rm -f "$_tmp"; return 1; }
  else
    _sh="$CACHE_DIR/shivm-$BUNDLE_TAG.sh"
    extract_part "SHIVM_SH" "$_sh" || return 1
    sh "$_sh" -- "$_gen" "$_tmp" 2>/dev/null || { rm -f "$_tmp"; return 1; }
  fi
  chmod +x "$_tmp" 2>/dev/null || { rm -f "$_tmp"; return 1; }
  can_exec "$_tmp" || { rm -f "$_tmp"; return 1; }
  mv -f "$_tmp" "$ELF_BIN" 2>/dev/null || { rm -f "$_tmp"; return 1; }
  return 0
}

run_awk() {
  if pick_cache && extract_part "SHIVM_AWK" "$CACHE_DIR/shivm-$BUNDLE_TAG.awk" 2>/dev/null; then
    if [ -z "$TMP_CLEANUP" ]; then
      exec awk -f "$CACHE_DIR/shivm-$BUNDLE_TAG.awk" -- "$@"
    fi
    set +e; LC_ALL=C awk -f "$CACHE_DIR/shivm-$BUNDLE_TAG.awk" -- "$@"; _rc=$?; set -e
    exit $_rc
  fi
  # Zero-disk streaming fallback via inline awk program!
  _awk_src=""
  _in=0
  while IFS= read -r _l || [ -n "$_l" ]; do
    if [ "$_in" -eq 0 ]; then
      [ "$_l" = "### BEGIN SHIVM_AWK ###" ] && _in=1
    else
      [ "$_l" = "### END SHIVM_AWK ###" ] && break
      _awk_src="${_awk_src}${_l}
"
    fi
  done < "$SELF"
  exec awk -- "$_awk_src" "$@"
}

run_sh() {
  if pick_cache && extract_part "SHIVM_SH" "$CACHE_DIR/shivm-$BUNDLE_TAG.sh" 2>/dev/null; then
    if [ -z "$TMP_CLEANUP" ]; then
      exec sh "$CACHE_DIR/shivm-$BUNDLE_TAG.sh" "$@"
    fi
    set +e; sh "$CACHE_DIR/shivm-$BUNDLE_TAG.sh" "$@"; _rc=$?; set -e
    exit $_rc
  fi
  _sh_src=""
  _in=0
  while IFS= read -r _l || [ -n "$_l" ]; do
    if [ "$_in" -eq 0 ]; then
      [ "$_l" = "### BEGIN SHIVM_SH ###" ] && _in=1
    else
      [ "$_l" = "### END SHIVM_SH ###" ] && break
      _sh_src="${_sh_src}${_l}
"
    fi
  done < "$SELF"
  exec sh -c "$_sh_src" shivm-one "$@"
}

# Build validated argument list without word-splitting
set -- -- "$@"
if [ -n "$OPT_MAX_STEPS" ]; then set -- --max-steps "$OPT_MAX_STEPS" "$@"; fi
if [ "$OPT_RO_FS" -ne 0 ]; then set -- --ro-fs "$@"; fi
if [ "$OPT_NO_FS" -ne 0 ]; then set -- --no-fs "$@"; fi

run_elf() {
  if [ -z "$TMP_CLEANUP" ]; then exec "$ELF_BIN" "$@"; fi
  set +e; "$ELF_BIN" "$@"; _rc=$?; set -e; exit $_rc
}

case $CARRIER in
  auto)
    if try_elf; then run_elf "$@"
    elif command -v awk >/dev/null 2>&1; then run_awk "$@"
    else run_sh "$@"
    fi
    ;;
  elf) try_elf || { printf 'shivm-one: elf unavailable\n' >&2; exit 2; }; run_elf "$@" ;;
  awk) run_awk "$@" ;;
  sh)  run_sh "$@" ;;
  *)   printf 'shivm-one: unknown carrier %s\n' "$CARRIER" >&2; exit 2 ;;
esac
exit 0
HEADER
  printf '### BEGIN SHIVM_SH ###\n'
  cat "$DIR/core/shivm.sh"
  printf '### END SHIVM_SH ###\n'
  printf '### BEGIN SHIVM_AWK ###\n'
  cat "$DIR/carriers/shivm.awk"
  printf '### END SHIVM_AWK ###\n'
  printf '### BEGIN GEN_ELF_SVM ###\n'
  cat "$DIR/build/gen_elf_x86_64.svm"
  printf '### END GEN_ELF_SVM ###\n'
} > "$OUT"

chmod +x "$OUT"
printf 'Bundled %s (%s bytes)\n' "$OUT" "$(wc -c < "$OUT")"
