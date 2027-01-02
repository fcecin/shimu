#!/bin/sh
# svasm.sh — Hardened two-pass shivm/0 assembler in pure POSIX /bin/sh (dash/bash)
# Syntax:
#   label:
#   OP [imm_or_label]
#   PUSH 'A'
#   # comments
set -eu
set -f
LC_ALL=C
export LC_ALL

if [ "$#" -lt 1 ]; then
  printf 'usage: svasm.sh <input.sva> [output.svm]\n' >&2
  exit 2
fi

IN_FILE=$1
OUT_FILE=${2:-""}

op_num() {
  case $1 in
    HALT)  RET=0;  IMM=0 ;;
    PUSH)  RET=1;  IMM=1 ;;
    DUP)   RET=2;  IMM=0 ;;
    DROP)  RET=3;  IMM=0 ;;
    SWAP)  RET=4;  IMM=0 ;;
    OVER)  RET=5;  IMM=0 ;;
    ADD)   RET=6;  IMM=0 ;;
    SUB)   RET=7;  IMM=0 ;;
    MUL)   RET=8;  IMM=0 ;;
    DIV)   RET=9;  IMM=0 ;;
    MOD)   RET=10; IMM=0 ;;
    LT)    RET=11; IMM=0 ;;
    EQ)    RET=12; IMM=0 ;;
    BAND)  RET=13; IMM=0 ;;
    BOR)   RET=14; IMM=0 ;;
    BXOR)  RET=15; IMM=0 ;;
    SHL)   RET=16; IMM=0 ;;
    SHR)   RET=17; IMM=0 ;;
    LD8)   RET=18; IMM=0 ;;
    ST8)   RET=19; IMM=0 ;;
    LD32)  RET=20; IMM=0 ;;
    ST32)  RET=21; IMM=0 ;;
    JMP)   RET=22; IMM=1 ;;
    JZ)    RET=23; IMM=1 ;;
    CALL)  RET=24; IMM=1 ;;
    RET)   RET=25; IMM=0 ;;
    TOR)   RET=26; IMM=0 ;;
    FROMR) RET=27; IMM=0 ;;
    ICALL) RET=28; IMM=0 ;;
    SYS)   RET=29; IMM=0 ;;
    *) return 1 ;;
  esac
}

is_ident() {
  case $1 in
    ''|[0-9]*|*[!A-Za-z0-9_]*) return 1 ;;
    *) return 0 ;;
  esac
}

CR=$(printf '\r')

# Pass 1: collect labels & tokens
N=0
while IFS= read -r _line || [ -n "$_line" ]; do
  case $_line in *'#'*) _line=${_line%%'#'*} ;; esac
  _expect_imm=0
  _old_ifs=$IFS
  IFS=" 	${CR}"
  for _t in $_line; do
    if [ "$_expect_imm" -eq 1 ]; then
      eval "W_${N}=\$_t"
      N=$((N + 1))
      _expect_imm=0
      continue
    fi
    case $_t in
      *:)
        _lbl=${_t%:}
        if ! is_ident "$_lbl"; then
          IFS=$_old_ifs; printf 'svasm.sh: invalid label: %s\n' "$_t" >&2; exit 2
        fi
        eval "_prev=\${LBL_${_lbl}:-__UNDEF__}"
        if [ "$_prev" != "__UNDEF__" ]; then
          IFS=$_old_ifs; printf 'svasm.sh: duplicate label: %s\n' "$_lbl" >&2; exit 2
        fi
        eval "LBL_${_lbl}=$N"
        ;;
      *)
        if ! op_num "$_t"; then
          IFS=$_old_ifs; printf 'svasm.sh: unknown mnemonic: %s\n' "$_t" >&2; exit 2
        fi
        eval "W_${N}=$RET"
        N=$((N + 1))
        if [ "$IMM" -eq 1 ]; then
          _expect_imm=1
        fi
        ;;
    esac
  done
  IFS=$_old_ifs
  if [ "$_expect_imm" -eq 1 ]; then
    printf 'svasm.sh: missing immediate operand\n' >&2
    exit 2
  fi
done < "$IN_FILE"

wrap32() {
  _v=$(( (($1 + 2147483648) & 4294967295) - 2147483648 ))
}

# Pass 2: resolve labels and emit SHIV0 image
emit() {
  printf 'SHIV0 %d\n' "$N"
  _i=0
  while [ "$_i" -lt "$N" ]; do
    eval "_w=\$W_${_i}"
    case $_w in
      0x*)
        _hx=${_w#0x}
        case $_hx in ''|*[!0-9a-fA-F]*) printf 'svasm.sh: bad hex: %s\n' "$_w" >&2; exit 2 ;; esac
        wrap32 "$(( _w ))"
        ;;
      -[0-9]*)
        _abs=${_w#-}
        case $_abs in ''|*[!0-9]*) printf 'svasm.sh: bad int: %s\n' "$_w" >&2; exit 2 ;; esac
        while :; do case $_abs in 0?*) _abs=${_abs#0} ;; *) break ;; esac; done
        wrap32 "$(( 0 - _abs ))"
        ;;
      [0-9]*)
        case $_w in *[!0-9]*) printf 'svasm.sh: bad int: %s\n' "$_w" >&2; exit 2 ;; esac
        _abs=$_w
        while :; do case $_abs in 0?*) _abs=${_abs#0} ;; *) break ;; esac; done
        wrap32 "$_abs"
        ;;
      \'?\')
        _c=${_w#\'}
        _c=${_c%\'}
        _v=$(printf '%d' "'$_c")
        ;;
      *)
        if ! is_ident "$_w"; then
          printf 'svasm.sh: invalid operand: %s\n' "$_w" >&2
          exit 2
        fi
        eval "_v=\${LBL_${_w}:-__UNDEF__}"
        if [ "$_v" = "__UNDEF__" ]; then
          printf 'svasm.sh: undefined label: %s\n' "$_w" >&2
          exit 2
        fi
        ;;
    esac
    printf '%d' "$_v"
    _i=$((_i + 1))
    if [ $(( _i % 16 )) -eq 0 ] || [ "$_i" -eq "$N" ]; then
      printf '\n'
    else
      printf ' '
    fi
  done
}

if [ -n "$OUT_FILE" ]; then
  emit > "$OUT_FILE"
else
  emit
fi
