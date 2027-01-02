#!/bin/sh
# ============================================================================
# src/carrier/00_delegate.sh — Fast Tier-0 Native Auto-Delegation Preamble
#
# Runs at the very top of shimu.cmd (~150 lines) so matching shimu-native
# binaries exec in ~2 ms without parsing any embedded heredocs or bytecode.
# ============================================================================

SHIMU_VERSION="0.4.0"
SHIMU_BUILD_ID="@@SHIMU_BUILD_ID@@"

SHIMU_SELF=$0
case $SHIMU_SELF in
  */*) _shimu_cd0=${SHIMU_SELF%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
  *)
    if [ -r "./$SHIMU_SELF" ]; then
      _shimu_cd0=.
      SHIMU_SELF="./$SHIMU_SELF"
    else
      _shimu_cw=$(command -v -- "$SHIMU_SELF" 2>/dev/null || true)
      case $_shimu_cw in
        */*) SHIMU_SELF=$_shimu_cw; _shimu_cd0=${_shimu_cw%/*}; [ -z "$_shimu_cd0" ] && _shimu_cd0="/" ;;
        *) _shimu_cd0=. ;;
      esac
    fi
    ;;
esac
_SHIMU_CARRIER_DIR=$(unset CDPATH; cd -P -- "$_shimu_cd0" 2>/dev/null && pwd || printf '%s' "$_shimu_cd0")
case $SHIMU_SELF in
  /*) _SHIMU_SELF=$SHIMU_SELF ;;
  *)  _SHIMU_SELF="$_SHIMU_CARRIER_DIR/${SHIMU_SELF##*/}" ;;
esac
export _SHIMU_CARRIER_DIR _SHIMU_SELF

# Scan pre-script CLI flags to decide whether to bypass Tier-0 native binary.
# Mirrors src/c/30_eval_cli.c so script arguments like `script.shimu --pure-sh`
# are NOT mistaken for shimu flags, while `-p '(sys/runtime)' --pure-sh` IS honored.
_shimu_f=0
_shimu_carrier="${SHIMU_CARRIER:-auto}"
if [ "${SHIMU_RUNTIME:-}" = "sh" ] || [ "${SHIMU_RUNTIME:-}" = "shivm" ] || [ "${SHIMU_BUNDLED_SH:-0}" = "1" ]; then
  _shimu_f=1
fi
[ "$_shimu_carrier" != "auto" ] && [ "$_shimu_carrier" != "native" ] && _shimu_f=1

_shimu_sk=0
for _shimu_a in "$@"; do
  if [ "$_shimu_sk" -gt 0 ]; then
    _shimu_sk=$((_shimu_sk - 1))
    continue
  fi
  case $_shimu_a in
    --pure-sh|--shivm|--install|--verify|--compile|--emit-c) _shimu_f=1 ;;
    --carrier=*)
      _shimu_cv=${_shimu_a#--carrier=}
      [ "$_shimu_cv" != "native" ] && _shimu_f=1
      ;;
    --carrier)
      _shimu_f=1; _shimu_sk=1
      ;;
    --allow|--deny|--fs-root|--trace-effects|--ipc-fds|--mcp|--search|-e|-p) _shimu_sk=1 ;;
    --bundle) _shimu_sk=2 ;;
    -|--|--cc|-x|--json|--md|--update|--check|--repl|--caps|--spec|--brief|--bootstrap|--version|--build-id|-h|--help)
      case $_shimu_a in -|--|--cc|-x) break ;; esac
      ;;
    -*) ;;
    *) break ;;
  esac
done

# ---- Tier 0: Auto-delegate to matching shimu-native ------------------------
if [ "$_shimu_f" -eq 0 ]; then
  _shimu_nb=""
  if [ -n "${SHIMU_NATIVE_BIN:-}" ] && [ -x "$SHIMU_NATIVE_BIN" ]; then
    _shimu_nb=$SHIMU_NATIVE_BIN
  elif [ -x "$_SHIMU_CARRIER_DIR/shimu-native" ]; then
    _shimu_nb="$_SHIMU_CARRIER_DIR/shimu-native"
  elif [ -x "$_SHIMU_CARRIER_DIR/shimu-native.exe" ]; then
    _shimu_nb="$_SHIMU_CARRIER_DIR/shimu-native.exe"
  elif [ -n "${HOME:-}" ] && [ -x "$HOME/.local/bin/shimu-native" ]; then
    _shimu_nb="$HOME/.local/bin/shimu-native"
  elif [ -n "${HOME:-}" ] && [ -x "$HOME/.local/bin/shimu-native.exe" ]; then
    _shimu_nb="$HOME/.local/bin/shimu-native.exe"
  fi
  if [ -n "$_shimu_nb" ]; then
    _shimu_ok=1
    if [ -r "${_shimu_nb}.id" ]; then
      IFS= read -r _shimu_id < "${_shimu_nb}.id" || _shimu_id=""
      [ "$_shimu_id" != "$SHIMU_BUILD_ID" ] && _shimu_ok=0
    else
      _shimu_id=$("$_shimu_nb" --build-id 2>/dev/null || true)
      [ "$_shimu_id" != "$SHIMU_BUILD_ID" ] && _shimu_ok=0
    fi
    if [ "$_shimu_ok" -eq 1 ]; then
      exec "$_shimu_nb" "$@"
    else
      if [ -t 0 ] && [ -t 2 ]; then
        printf 'shimu: stale native binary (build-id mismatch)\n' >&2
        printf '  binary: %s (id: %s)\n' "$_shimu_nb" "${_shimu_id:-<empty>}" >&2
        printf '  script: %s (id: %s)\n\n' "$SHIMU_SELF" "$SHIMU_BUILD_ID" >&2
        printf '  [1] Recompile native binary now (recommended)\n' >&2
        printf '  [2] Remove stale binary & run shivm\n' >&2
        printf '  [3] Run shivm once (keep stale binary)\n' >&2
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
              if /bin/sh "$SHIMU_SELF" --compile "$_shimu_nb" >/dev/null; then
                printf 'shimu: recompiled %s (id: %s). Please run your command again.\n' "$_shimu_nb" "$SHIMU_BUILD_ID" >&2
                exit 0
              else
                printf 'shimu: recompile failed. Check C compiler/permissions, or re-run with --shivm.\n' >&2
                exit 1
              fi
              ;;
            2)
              rm -f -- "$_shimu_nb" "${_shimu_nb}.id"
              printf 'shimu: removed stale %s; continuing in shivm.\n' "$_shimu_nb" >&2
              break
              ;;
            3)
              break
              ;;
            "?"|help|explain)
              printf '\nWhy this happened:\n' >&2
              printf '  shimu.cmd delegates to the compiled C99 binary (shimu-native) only when\n' >&2
              printf '  both share the same build-id. After ./build.sh or upgrading shimu.cmd,\n' >&2
              printf '  the old binary no longer matches.\n' >&2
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
        printf 'shimu: stale native binary: %s (id: %s != %s)\n' "$_shimu_nb" "${_shimu_id:-<empty>}" "$SHIMU_BUILD_ID" >&2
        printf 'shimu: recompile with: shimu --compile (or pass --shivm / --pure-sh / remove stale binary).\n' >&2
        exit 2
      fi
    fi
  fi
fi
