#!/bin/sh
# core/shivm.sh — Sealed pure POSIX /bin/sh carrier for shivm/0
# Zero bashisms, noglob-safe (set -f), works on dash/bash/busybox ash,
# zero chmod +x required, zero writable disk required.
set -eu
set -f
LC_ALL=C
export LC_ALL

MEM_SIZE=16777216
MEM_MAX=2147418112
STACK_MAX=4096
CODE_MAX=4194304
NO_FS=0
RO_FS=0
MAX_STEPS=0

while [ "$#" -gt 0 ]; do
  case $1 in
    --no-fs) NO_FS=1; shift ;;
    --ro-fs) RO_FS=1; shift ;;
    --max-steps)
      if [ "$#" -lt 2 ]; then printf 'shivm.sh: missing --max-steps arg\n' >&2; exit 2; fi
      case $2 in ''|*[!0-9]*) printf 'shivm.sh: bad --max-steps\n' >&2; exit 2 ;; esac
      MAX_STEPS=$2; shift 2 ;;
    --) shift; break ;;
    --*) printf 'shivm.sh: unknown option %s\n' "$1" >&2; exit 2 ;;
    *) break ;;
  esac
done

if [ "$#" -lt 1 ]; then
  printf 'usage: shivm.sh [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]\n' >&2
  exit 2
fi

PROG_FILE=$1
shift

if [ ! -r "$PROG_FILE" ]; then
  printf 'shivm.sh: cannot open %s\n' "$PROG_FILE" >&2
  exit 2
fi

# Save CLI args for SYS 5 (ARG)
ARGC_N=0
for _a in "$@"; do
  eval "ARG_${ARGC_N}=\$_a"
  ARGC_N=$((ARGC_N + 1))
done

# Detect od/dd once (pure-sh fallback works even in minimal initramfs with zero od!)
HAS_OD=0
if command -v od >/dev/null 2>&1; then HAS_OD=1; fi
HAS_DD=0
if command -v dd >/dev/null 2>&1; then HAS_DD=1; fi

# Read raw ASCII/text bytes of $1 into M_[$2..] up to $3 bytes without od
str_bytes_to_mem() {
  _sb_s=$1; _sb_dst=$2; _sb_max=$3; _sb_n=0
  if [ "$HAS_OD" -eq 1 ]; then
    for _sb_b in $(printf '%s' "$_sb_s" | od -An -tu1 -v); do
      if [ "$_sb_n" -ge "$_sb_max" ]; then break; fi
      eval "M_$((_sb_dst + _sb_n))=$_sb_b"
      _sb_n=$((_sb_n + 1))
    done
  else
    while [ -n "$_sb_s" ] && [ "$_sb_n" -lt "$_sb_max" ]; do
      _sb_r=${_sb_s#?}
      _sb_c=${_sb_s%"$_sb_r"}
      _sb_b=$(LC_ALL=C printf '%d' "'$_sb_c")
      eval "M_$((_sb_dst + _sb_n))=$_sb_b"
      _sb_n=$((_sb_n + 1))
      _sb_s=$_sb_r
    done
  fi
  _SB_LEN=$_sb_n
}

# Precompute 256 octal escapes for zero-fork raw byte output (including NUL)
_i=0
while [ "$_i" -lt 256 ]; do
  _o0=$(( (_i >> 6) & 3 ))
  _o1=$(( (_i >> 3) & 7 ))
  _o2=$(( _i & 7 ))
  eval "OCT_${_i}='\\${_o0}${_o1}${_o2}'"
  _i=$((_i + 1))
done

trap_err() {
  printf 'shivm.sh: %s\n' "$1" >&2
  exit 2
}

# Load .svm image (SHIV0 <len> <i32>...) with pure shell read (zero external tools)
CR=$(printf '\r')
parse_i32_sh() {
  _ps_t=$1; _ps_neg=0
  case $_ps_t in
    -*) _ps_neg=1; _ps_abs=${_ps_t#-} ;;
    *)  _ps_abs=$_ps_t ;;
  esac
  case $_ps_abs in ''|*[!0-9]*) trap_err "malformed int: $_ps_t" ;; esac
  # Strip leading zeros so shell arithmetic never parses octal!
  while :; do
    case $_ps_abs in 0?*) _ps_abs=${_ps_abs#0} ;; *) break ;; esac
  done
  if [ "${#_ps_abs}" -le 18 ]; then
    if [ "$_ps_neg" -eq 1 ]; then
      _PS_VAL=$(( (((0 - _ps_abs) + 2147483648) & 4294967295) - 2147483648 ))
    else
      _PS_VAL=$(( ((_ps_abs + 2147483648) & 4294967295) - 2147483648 ))
    fi
  else
    _ps_acc=0; _ps_s=$_ps_abs
    while [ -n "$_ps_s" ]; do
      _ps_r=${_ps_s#?}
      _ps_d=${_ps_s%"$_ps_r"}
      _ps_acc=$(( (_ps_acc * 10 + _ps_d) & 4294967295 ))
      _ps_s=$_ps_r
    done
    if [ "$_ps_neg" -eq 1 ]; then _ps_acc=$(( (0 - _ps_acc) & 4294967295 )); fi
    _PS_VAL=$(( ((_ps_acc + 2147483648) & 4294967295) - 2147483648 ))
  fi
}

CODE_LEN=0
_got_hdr=0
_ci=0
while IFS= read -r _line || [ -n "$_line" ]; do
  case $_line in *'#'*) _line=${_line%%'#'*} ;; esac
  _old_ifs=$IFS
  IFS=" 	${CR}"
  for _tok in $_line; do
    if [ "$_got_hdr" -eq 0 ]; then
      if [ "$_tok" != "SHIV0" ]; then IFS=$_old_ifs; trap_err "bad magic: $_tok"; fi
      _got_hdr=1
    elif [ "$_got_hdr" -eq 1 ]; then
      case $_tok in ''|*[!0-9]*) IFS=$_old_ifs; trap_err "bad code length: $_tok" ;; esac
      while :; do case $_tok in 0?*) _tok=${_tok#0} ;; *) break ;; esac; done
      if [ "${#_tok}" -gt 7 ] || [ "$_tok" -lt 0 ] || [ "$_tok" -gt "$CODE_MAX" ]; then IFS=$_old_ifs; trap_err "code length OOB"; fi
      CODE_LEN=$_tok
      _got_hdr=2
    else
      if [ "$_ci" -ge "$CODE_LEN" ]; then IFS=$_old_ifs; trap_err "trailing garbage in image"; fi
      parse_i32_sh "$_tok"
      eval "C_${_ci}=$_PS_VAL"
      _ci=$((_ci + 1))
    fi
  done
  IFS=$_old_ifs
done < "$PROG_FILE"

if [ "$_got_hdr" -lt 2 ] || [ "$_ci" -ne "$CODE_LEN" ]; then
  trap_err "truncated image (expected $CODE_LEN, got $_ci)"
fi

# Extract path string from MEM[p..p+n-1] into _STR (rejects OOB, len<=0, >=1024, embedded NUL)
mem_to_path() {
  _ms_p=$1; _ms_n=$2
  if [ "$_ms_p" -lt 0 ] || [ "$_ms_n" -le 0 ] || [ "$_ms_n" -ge 1024 ] || [ "$_ms_p" -gt $((MEM_SIZE - _ms_n)) ]; then
    return 1
  fi
  _ms_i=0; _ms_oct=""
  while [ "$_ms_i" -lt "$_ms_n" ]; do
    eval "_ms_b=\${M_$((_ms_p + _ms_i)):-0}"
    if [ "$_ms_b" -eq 0 ]; then return 1; fi
    eval "_ms_oct=\${_ms_oct}\${OCT_${_ms_b}}"
    _ms_i=$((_ms_i + 1))
  done
  _STR=$(printf "${_ms_oct}x")
  _STR=${_STR%x}
  return 0
}

STDIN_LOADED=0
STDIN_POS=0
STDIN_LEN=0

PC=0
SP=0
RP=0
STEPS=0

while :; do
  if [ "$MAX_STEPS" -gt 0 ]; then
    STEPS=$((STEPS + 1))
    if [ "$STEPS" -gt "$MAX_STEPS" ]; then trap_err "step limit exceeded"; fi
  fi
  if [ "$PC" -lt 0 ] || [ "$PC" -ge "$CODE_LEN" ]; then trap_err "PC out of bounds: $PC"; fi
  eval "OP=\$C_$PC"
  PC=$((PC + 1))
  case $OP in
    0) # HALT
      if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
      eval "_rc=\$S_$SP"
      exit $(( _rc & 255 ))
      ;;
    1) # PUSH imm
      if [ "$PC" -ge "$CODE_LEN" ] || [ "$SP" -ge "$STACK_MAX" ]; then trap_err "push trap"; fi
      eval "_v=\$C_$PC"; PC=$((PC + 1))
      SP=$((SP + 1)); eval "S_$SP=$_v"
      ;;
    2) # DUP
      if [ "$SP" -lt 1 ] || [ "$SP" -ge "$STACK_MAX" ]; then trap_err "dup trap"; fi
      eval "_a=\$S_$SP"; SP=$((SP + 1)); eval "S_$SP=$_a"
      ;;
    3) # DROP
      if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
      SP=$((SP - 1))
      ;;
    4) # SWAP
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; _p=$((SP - 1)); eval "_a=\$S_$_p"
      eval "S_$_p=$_b; S_$SP=$_a"
      ;;
    5) # OVER
      if [ "$SP" -lt 2 ] || [ "$SP" -ge "$STACK_MAX" ]; then trap_err "over trap"; fi
      _p=$((SP - 1)); eval "_a=\$S_$_p"
      SP=$((SP + 1)); eval "S_$SP=$_a"
      ;;
    6) # ADD
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a + _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    7) # SUB
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a - _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    8) # MUL
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a * _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    9) # DIV
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      if [ "$_b" -eq 0 ]; then trap_err "division by zero"
      elif [ "$_a" -eq -2147483648 ] && [ "$_b" -eq -1 ]; then eval "S_$SP=-2147483648"
      else eval "S_$SP=$(( _a / _b ))"; fi
      ;;
    10) # MOD
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      if [ "$_b" -eq 0 ]; then trap_err "modulo by zero"
      elif [ "$_a" -eq -2147483648 ] && [ "$_b" -eq -1 ]; then eval "S_$SP=0"
      else eval "S_$SP=$(( _a % _b ))"; fi
      ;;
    11) # LT
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      if [ "$_a" -lt "$_b" ]; then eval "S_$SP=1"; else eval "S_$SP=0"; fi
      ;;
    12) # EQ
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      if [ "$_a" -eq "$_b" ]; then eval "S_$SP=1"; else eval "S_$SP=0"; fi
      ;;
    13) # BAND
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a & _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    14) # BOR
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a | _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    15) # BXOR
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((_a ^ _b) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    16) # SHL
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( (((((_a & 4294967295) << (_b & 31)) & 4294967295) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    17) # SHR
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_b=\$S_$SP"; SP=$((SP - 1)); eval "_a=\$S_$SP"
      eval "S_$SP=$(( ((((_a & 4294967295) >> (_b & 31)) + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    18) # LD8
      if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
      eval "_ad=\$S_$SP"
      if [ "$_ad" -lt 0 ] || [ "$_ad" -ge "$MEM_SIZE" ]; then trap_err "LD8 OOB"; fi
      eval "S_$SP=\${M_${_ad}:-0}"
      ;;
    19) # ST8
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_v=\$S_$SP"; SP=$((SP - 1)); eval "_ad=\$S_$SP"; SP=$((SP - 1))
      if [ "$_ad" -lt 0 ] || [ "$_ad" -ge "$MEM_SIZE" ]; then trap_err "ST8 OOB"; fi
      eval "M_${_ad}=$(( _v & 255 ))"
      ;;
    20) # LD32
      if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
      eval "_ad=\$S_$SP"
      if [ "$_ad" -lt 0 ] || [ "$_ad" -gt $((MEM_SIZE - 4)) ]; then trap_err "LD32 OOB"; fi
      eval "_b0=\${M_${_ad}:-0}"
      eval "_b1=\${M_$((_ad + 1)):-0}"
      eval "_b2=\${M_$((_ad + 2)):-0}"
      eval "_b3=\${M_$((_ad + 3)):-0}"
      _w=$(( _b0 | (_b1 << 8) | (_b2 << 16) | (_b3 << 24) ))
      eval "S_$SP=$(( ((_w + 2147483648) & 4294967295) - 2147483648 ))"
      ;;
    21) # ST32
      if [ "$SP" -lt 2 ]; then trap_err "stack underflow"; fi
      eval "_v=\$S_$SP"; SP=$((SP - 1)); eval "_ad=\$S_$SP"; SP=$((SP - 1))
      if [ "$_ad" -lt 0 ] || [ "$_ad" -gt $((MEM_SIZE - 4)) ]; then trap_err "ST32 OOB"; fi
      eval "M_${_ad}=$(( _v & 255 ))"
      eval "M_$((_ad + 1))=$(( (_v >> 8) & 255 ))"
      eval "M_$((_ad + 2))=$(( (_v >> 16) & 255 ))"
      eval "M_$((_ad + 3))=$(( (_v >> 24) & 255 ))"
      ;;
    22) # JMP
      if [ "$PC" -ge "$CODE_LEN" ]; then trap_err "JMP OOB"; fi
      eval "PC=\$C_$PC"
      ;;
    23) # JZ
      if [ "$PC" -ge "$CODE_LEN" ] || [ "$SP" -lt 1 ]; then trap_err "JZ trap"; fi
      eval "_t=\$C_$PC"; PC=$((PC + 1))
      eval "_c=\$S_$SP"; SP=$((SP - 1))
      if [ "$_c" -eq 0 ]; then PC=$_t; fi
      ;;
    24) # CALL
      if [ "$PC" -ge "$CODE_LEN" ] || [ "$RP" -ge "$STACK_MAX" ]; then trap_err "CALL trap"; fi
      eval "_t=\$C_$PC"; PC=$((PC + 1))
      RP=$((RP + 1)); eval "R_$RP=$PC"
      PC=$_t
      ;;
    25) # RET
      if [ "$RP" -lt 1 ]; then trap_err "RET underflow"; fi
      eval "PC=\$R_$RP"; RP=$((RP - 1))
      ;;
    26) # TOR
      if [ "$SP" -lt 1 ] || [ "$RP" -ge "$STACK_MAX" ]; then trap_err "TOR trap"; fi
      eval "_a=\$S_$SP"; SP=$((SP - 1))
      RP=$((RP + 1)); eval "R_$RP=$_a"
      ;;
    27) # FROMR
      if [ "$RP" -lt 1 ] || [ "$SP" -ge "$STACK_MAX" ]; then trap_err "FROMR trap"; fi
      eval "_a=\$R_$RP"; RP=$((RP - 1))
      SP=$((SP + 1)); eval "S_$SP=$_a"
      ;;
    28) # ICALL
      if [ "$SP" -lt 1 ] || [ "$RP" -ge "$STACK_MAX" ]; then trap_err "ICALL trap"; fi
      eval "_t=\$S_$SP"; SP=$((SP - 1))
      RP=$((RP + 1)); eval "R_$RP=$PC"
      PC=$_t
      ;;
    29) # SYS
      if [ "$SP" -lt 1 ]; then trap_err "SYS underflow"; fi
      eval "_sys=\$S_$SP"; SP=$((SP - 1))
      case $_sys in
        0) # GETC
          if [ "$SP" -ge "$STACK_MAX" ]; then trap_err "stack overflow"; fi
          if [ "$STDIN_LOADED" -eq 0 ]; then
            STDIN_LOADED=1
            _si=0
            if [ "$HAS_OD" -eq 1 ]; then
              for _sb in $(od -An -tu1 -v); do
                eval "IN_${_si}=$_sb"; _si=$((_si + 1))
              done
            else
              while :; do
                _g_nl=1
                if ! IFS= read -r _gl; then
                  _g_nl=0
                  [ -n "$_gl" ] || break
                fi
                _gs=$_gl
                while [ -n "$_gs" ]; do
                  _gr=${_gs#?}; _gc=${_gs%"$_gr"}
                  _gb=$(printf '%d' "'$_gc")
                  eval "IN_${_si}=$_gb"; _si=$((_si + 1))
                  _gs=$_gr
                done
                if [ "$_g_nl" -eq 1 ]; then eval "IN_${_si}=10"; _si=$((_si + 1)); fi
              done
            fi
            STDIN_LEN=$_si
          fi
          if [ "$STDIN_POS" -lt "$STDIN_LEN" ]; then
            eval "_res=\$IN_$STDIN_POS"; STDIN_POS=$((STDIN_POS + 1))
          else
            _res=-1
          fi
          SP=$((SP + 1)); eval "S_$SP=$_res"
          ;;
        1) # PUTC
          if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
          eval "_b=\$S_$SP"; _b=$(( _b & 255 ))
          eval "printf \"\$OCT_${_b}\""
          eval "S_$SP=0"
          ;;
        2) # ERRC
          if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
          eval "_b=\$S_$SP"; _b=$(( _b & 255 ))
          eval "printf \"\$OCT_${_b}\"" >&2
          eval "S_$SP=0"
          ;;
        3) # READ_FILE
          if [ "$SP" -lt 4 ]; then trap_err "stack underflow"; fi
          eval "_max=\$S_$SP"; SP=$((SP - 1))
          eval "_dst=\$S_$SP"; SP=$((SP - 1))
          eval "_pn=\$S_$SP"; SP=$((SP - 1))
          eval "_pp=\$S_$SP"
          if [ "$NO_FS" -ne 0 ] || [ "$_dst" -lt 0 ] || [ "$_max" -lt 0 ] || [ "$_dst" -gt $((MEM_SIZE - _max)) ] || ! mem_to_path "$_pp" "$_pn"; then
            eval "S_$SP=-1"
          elif [ -f "$_STR" ] && [ -r "$_STR" ]; then
            _rn=0
            if [ "$_max" -eq 0 ]; then
              _rn=0
            elif [ "$HAS_OD" -eq 1 ] && [ "$HAS_DD" -eq 1 ]; then
              _blks=$(( (_max + 4095) / 4096 ))
              for _rb in $(dd if="$_STR" bs=4096 count="$_blks" 2>/dev/null | od -An -tu1 -v); do
                if [ "$_rn" -ge "$_max" ]; then break; fi
                eval "M_$((_dst + _rn))=$_rb"
                _rn=$((_rn + 1))
              done
            elif [ "$HAS_OD" -eq 1 ]; then
              for _rb in $(od -An -tu1 -v -- "$_STR"); do
                if [ "$_rn" -ge "$_max" ]; then break; fi
                eval "M_$((_dst + _rn))=$_rb"
                _rn=$((_rn + 1))
              done
            else
              while :; do
                _r_nl=1
                if ! IFS= read -r _rl; then
                  _r_nl=0
                  [ -n "$_rl" ] || break
                fi
                str_bytes_to_mem "$_rl" "$((_dst + _rn))" "$((_max - _rn))"
                _rn=$((_rn + _SB_LEN))
                if [ "$_r_nl" -eq 1 ] && [ "$_rn" -lt "$_max" ]; then
                  eval "M_$((_dst + _rn))=10"
                  _rn=$((_rn + 1))
                fi
                if [ "$_rn" -ge "$_max" ]; then break; fi
              done < "$_STR"
            fi
            eval "S_$SP=$_rn"
          else
            eval "S_$SP=-1"
          fi
          ;;
        4) # WRITE_FILE
          if [ "$SP" -lt 4 ]; then trap_err "stack underflow"; fi
          eval "_sn=\$S_$SP"; SP=$((SP - 1))
          eval "_sp=\$S_$SP"; SP=$((SP - 1))
          eval "_pn=\$S_$SP"; SP=$((SP - 1))
          eval "_pp=\$S_$SP"
          if [ "$NO_FS" -ne 0 ] || [ "$RO_FS" -ne 0 ] || [ "$_sp" -lt 0 ] || [ "$_sn" -lt 0 ] || [ "$_sp" -gt $((MEM_SIZE - _sn)) ] || ! mem_to_path "$_pp" "$_pn"; then
            eval "S_$SP=-1"
          elif ( : > "$_STR" ) 2>/dev/null; then
            _wf_i=0; _wf_buf=""; _wf_err=0
            while [ "$_wf_i" -lt "$_sn" ]; do
              eval "_wb=\${M_$((_sp + _wf_i)):-0}"
              eval "_wf_buf=\${_wf_buf}\${OCT_${_wb}}"
              _wf_i=$((_wf_i + 1))
              if [ $(( _wf_i & 255 )) -eq 0 ]; then
                if ! ( printf "$_wf_buf" >> "$_STR" ) 2>/dev/null; then _wf_err=1; break; fi
                _wf_buf=""
              fi
            done
            if [ "$_wf_err" -eq 0 ] && [ -n "$_wf_buf" ]; then
              if ! ( printf "$_wf_buf" >> "$_STR" ) 2>/dev/null; then _wf_err=1; fi
            fi
            if [ "$_wf_err" -eq 0 ]; then eval "S_$SP=$_sn"; else eval "S_$SP=-1"; fi
          else
            eval "S_$SP=-1"
          fi
          ;;
        5) # ARG
          if [ "$SP" -lt 3 ]; then trap_err "stack underflow"; fi
          eval "_max=\$S_$SP"; SP=$((SP - 1))
          eval "_dst=\$S_$SP"; SP=$((SP - 1))
          eval "_idx=\$S_$SP"
          if [ "$_idx" -lt 0 ] || [ "$_idx" -ge "$ARGC_N" ] || [ "$_dst" -lt 0 ] || [ "$_max" -lt 0 ] || [ "$_dst" -gt $((MEM_SIZE - _max)) ]; then
            eval "S_$SP=-1"
          else
            eval "_av=\$ARG_${_idx}"
            str_bytes_to_mem "$_av" "$_dst" "$_max"
            eval "S_$SP=$_SB_LEN"
          fi
          ;;
        6) # MEM_SIZE
          if [ "$SP" -ge "$STACK_MAX" ]; then trap_err "stack overflow"; fi
          SP=$((SP + 1)); eval "S_$SP=$MEM_SIZE"
          ;;
        7) # MEM_GROW (delta_pages -- new_size | -1)
          if [ "$SP" -lt 1 ]; then trap_err "stack underflow"; fi
          eval "_dp=\$S_$SP"
          if [ "$_dp" -eq 0 ]; then
            eval "S_$SP=$MEM_SIZE"
          elif [ "$_dp" -lt 0 ] || [ "$_dp" -gt $(( (MEM_MAX - MEM_SIZE) / 65536 )) ]; then
            eval "S_$SP=-1"
          else
            MEM_SIZE=$((MEM_SIZE + _dp * 65536))
            eval "S_$SP=$MEM_SIZE"
          fi
          ;;
        8) # HOST_OP (op req_p req_n resp_p resp_max -- resp_len | -1; default unsupported)
          if [ "$SP" -lt 5 ]; then trap_err "stack underflow"; fi
          SP=$((SP - 4))
          eval "S_$SP=-1"
          ;;
        *) trap_err "unknown sys $_sys" ;;
      esac
      ;;
    *) trap_err "illegal opcode $OP at pc=$((PC - 1))" ;;
  esac
done
