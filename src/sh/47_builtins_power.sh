# @doc-module Time, SemVer, PRNG, Formatting & Bundler
# @doc-desc Howard Hinnant UTC ISO-8601 calendar & 5-field cron matching, SemVer 2.0.0 ranges, SplitMix64 PRNG/UUIDv4, Markdown tables, text indentation/wrapping, filesystem walk/glob/copy, and standalone bundler.
# @doc-c-peer src/c/27_builtins_power.c
#
# @doc-group Text Layout, Markdown Tables & Collection Helpers
# @doc-note Indentation, dedenting, word wrapping, aligned Markdown table generation, list slicing, frequency counts, min-by/max-by, and map inversion.
# @doc-fns str/indent str/dedent str/wrap table/format list/slice list/frequencies list/min-by list/max-by map/invert
# @doc-example (list/frequencies (list "a" "b" "a"))
#
# @doc-group ISO-8601 UTC Time & Cron Matching
# @doc-note Zero-fork 64-bit Gregorian UTC calendar conversions (0001..9999) and Vixie-compatible 5-field UTC cron schedule matching.
# @doc-fns time/format-iso time/parse-iso time/now-iso time/parts time/make-utc cron/match?
# @doc-example (list (time/format-iso 0) (cron/match? "0 0 * * *" 0))
#
# @doc-group SemVer 2.0.0, SplitMix64 PRNG & UUIDv4
# @doc-note Strict SemVer 2.0.0 parsing, comparison, and range evaluation (^, ~, ||, comparators), deterministic SplitMix64 PRNG, and RFC 4122 UUIDv4 generation/validation.
# @doc-fns semver/parse semver/valid? semver/compare semver/satisfies? rand/seed rand/int uuid/v4 uuid/valid?
# @doc-example (semver/satisfies? "1.4.2" "^1.2.0")
#
# @doc-group Filesystem Traversal, Binary Copy & Standalone Bundler
# @doc-note Sorted recursive directory walk (prefixed with root, e.g. "./...") and glob (* matches across / separators) (fs-read + fs-rich), binary-safe file copy, and self/bundle packaging scripts, sandbox policy, and virtual assets into standalone native C or POSIX sh executables.
# @doc-fns fs/walk fs/glob fs/copy self/bundle
# @doc-example (fs/glob "*.md" ".")
# ---- Batch 3 Builtins: ISO-8601 Time, SemVer, PRNG/UUID, Text/Table/List/Map, FS Walk/Glob/Copy, Self-Bundle ----

# ---- Howard Hinnant ISO-8601 Civil Calendar (pure 64-bit integer math, zero forks) ----
days_in_month_sh() {
  # days_in_month_sh <y> <m> -> RET
  case $2 in
  1|3|5|7|8|10|12) RET=31 ;;
  4|6|9|11)        RET=30 ;;
  2)
    if [ $(($1 % 4)) -eq 0 ] && { [ $(($1 % 100)) -ne 0 ] || [ $(($1 % 400)) -eq 0 ]; }; then
      RET=29
    else
      RET=28
    fi
    ;;
  *) RET=0 ;;
  esac
}

pad2_sh() { [ "$1" -lt 10 ] && RET="0$1" || RET="$1"; }
pad4_sh() {
  if [ "$1" -lt 10 ]; then RET="000$1"
  elif [ "$1" -lt 100 ]; then RET="00$1"
  elif [ "$1" -lt 1000 ]; then RET="0$1"
  else RET="$1"
  fi
}

days_from_civil_sh() {
  # days_from_civil_sh <y> <m> <d> -> RET=days since 1970-01-01
  _dc_cy=$1
  [ "$2" -le 2 ] && _dc_cy=$((_dc_cy - 1))
  if [ "$_dc_cy" -ge 0 ]; then _dc_era=$((_dc_cy / 400)); else _dc_era=$(((_dc_cy - 399) / 400)); fi
  _dc_yoe=$((_dc_cy - _dc_era * 400))
  if [ "$2" -gt 2 ]; then _dc_ma=$(($2 - 3)); else _dc_ma=$(($2 + 9)); fi
  _dc_doy=$(((153 * _dc_ma + 2) / 5 + $3 - 1))
  _dc_doe=$((_dc_yoe * 365 + _dc_yoe / 4 - _dc_yoe / 100 + _dc_doy))
  RET=$((_dc_era * 146097 + _dc_doe - 719468))
}

time_split_utc_sh() {
  # time_split_utc_sh <epoch_sec> <caller> -> sets _tf_y,_tf_m,_tf_d,_tf_hh,_tf_mm,_tf_ss,_tf_days
  _tf_sec=$1
  if [ "$_tf_sec" -lt -62135596800 ] || [ "$_tf_sec" -gt 253402300799 ]; then
    rerr "$2: epoch out of ISO-8601 range (0001..9999)"
    return 1
  fi
  if [ "$_tf_sec" -ge 0 ]; then
    _tf_days=$((_tf_sec / 86400))
    _tf_rem=$((_tf_sec % 86400))
  else
    _tf_days=$(((_tf_sec - 86399) / 86400))
    _tf_rem=$((_tf_sec - _tf_days * 86400))
  fi
  _tf_hh=$((_tf_rem / 3600))
  _tf_mm=$(((_tf_rem % 3600) / 60))
  _tf_ss=$((_tf_rem % 60))
  _tf_z=$((_tf_days + 719468))
  if [ "$_tf_z" -ge 0 ]; then _tf_era=$((_tf_z / 146097)); else _tf_era=$(((_tf_z - 146096) / 146097)); fi
  _tf_doe=$((_tf_z - _tf_era * 146097))
  _tf_yoe=$(((_tf_doe - _tf_doe / 1460 + _tf_doe / 36524 - _tf_doe / 146096) / 365))
  _tf_y=$((_tf_yoe + _tf_era * 400))
  _tf_doy=$((_tf_doe - (365 * _tf_yoe + _tf_yoe / 4 - _tf_yoe / 100)))
  _tf_mp=$(((5 * _tf_doy + 2) / 153))
  _tf_d=$((_tf_doy - (153 * _tf_mp + 2) / 5 + 1))
  if [ "$_tf_mp" -lt 10 ]; then _tf_m=$((_tf_mp + 3)); else _tf_m=$((_tf_mp - 9)); fi
  [ "$_tf_m" -le 2 ] && _tf_y=$((_tf_y + 1))
  return 0
}

time_format_iso_sh() {
  # time_format_iso_sh <epoch_sec> -> RET="YYYY-MM-DDTHH:MM:SSZ"
  time_split_utc_sh "$1" "time/format-iso" || return 1
  pad4_sh "$_tf_y"; _tf_ys=$RET
  pad2_sh "$_tf_m"; _tf_ms=$RET
  pad2_sh "$_tf_d"; _tf_ds=$RET
  pad2_sh "$_tf_hh"; _tf_hs=$RET
  pad2_sh "$_tf_mm"; _tf_ns=$RET
  pad2_sh "$_tf_ss"; _tf_ss2=$RET
  RET="${_tf_ys}-${_tf_ms}-${_tf_ds}T${_tf_hs}:${_tf_ns}:${_tf_ss2}Z"
  return 0
}

parse_dec_digits_sh() {
  # parse_dec_digits_sh <str> -> RET=canonical int, returns 0 ok else 1
  case $1 in
  ''|*[!0-9]*) return 1 ;;
  esac
  _pd_d=${1#"${1%%[!0]*}"}
  [ -z "$_pd_d" ] && RET=0 || RET=$_pd_d
  return 0
}

time_parse_iso_sh() {
  _tp_s=$1
  _tp_len=${#_tp_s}
  if [ "$_tp_len" -lt 10 ]; then
    rerr "time/parse-iso: invalid ISO-8601 string"
    return 1
  fi
  # Extract YYYY-MM-DD
  _tp_r=${_tp_s#????}; _tp_ys=${_tp_s%"$_tp_r"}
  case $_tp_r in
  -??-??*) ;;
  *) rerr "time/parse-iso: invalid date format"; return 1 ;;
  esac
  _tp_r=${_tp_r#?}
  _tp_r2=${_tp_r#??}; _tp_ms=${_tp_r%"$_tp_r2"}
  _tp_r2=${_tp_r2#?}
  _tp_tail=${_tp_r2#??}; _tp_ds=${_tp_r2%"$_tp_tail"}
  parse_dec_digits_sh "$_tp_ys" || { rerr "time/parse-iso: invalid year"; return 1; }; _tp_y=$RET
  parse_dec_digits_sh "$_tp_ms" || { rerr "time/parse-iso: invalid month"; return 1; }; _tp_m=$RET
  parse_dec_digits_sh "$_tp_ds" || { rerr "time/parse-iso: invalid day"; return 1; }; _tp_d=$RET
  if [ "$_tp_y" -lt 1 ] || [ "$_tp_m" -lt 1 ] || [ "$_tp_m" -gt 12 ]; then
    rerr "time/parse-iso: date out of range"; return 1
  fi
  days_in_month_sh "$_tp_y" "$_tp_m"
  if [ "$_tp_d" -lt 1 ] || [ "$_tp_d" -gt "$RET" ]; then
    rerr "time/parse-iso: day out of range for month"; return 1
  fi
  _tp_hh=0; _tp_mm=0; _tp_ss=0; _tp_tz=0
  if [ -n "$_tp_tail" ]; then
    case $_tp_tail in
    T??:??:??*|t??:??:??*|' '??:??:??*)
      _tp_tr=${_tp_tail#?}
      _tp_tr1=${_tp_tr#??}; _tp_hs=${_tp_tr%"$_tp_tr1"}
      _tp_tr1=${_tp_tr1#?}
      _tp_tr2=${_tp_tr1#??}; _tp_ns=${_tp_tr1%"$_tp_tr2"}
      _tp_tr2=${_tp_tr2#?}
      _tp_tzs=${_tp_tr2#??}; _tp_ss_s=${_tp_tr2%"$_tp_tzs"}
      parse_dec_digits_sh "$_tp_hs" || { rerr "time/parse-iso: invalid hour"; return 1; }; _tp_hh=$RET
      parse_dec_digits_sh "$_tp_ns" || { rerr "time/parse-iso: invalid minute"; return 1; }; _tp_mm=$RET
      parse_dec_digits_sh "$_tp_ss_s" || { rerr "time/parse-iso: invalid second"; return 1; }; _tp_ss=$RET
      if [ "$_tp_hh" -gt 23 ] || [ "$_tp_mm" -gt 59 ] || [ "$_tp_ss" -gt 59 ]; then
        rerr "time/parse-iso: time component out of range"; return 1
      fi
      case $_tp_tzs in
      ''|Z|z) _tp_tz=0 ;;
      +??:??|-??:??)
        _tp_sign=${_tp_tzs%"${_tp_tzs#?}"}
        _tp_tzr=${_tp_tzs#?}
        _tp_tzh_s=${_tp_tzr%%:*}
        _tp_tzm_s=${_tp_tzr#*:}
        parse_dec_digits_sh "$_tp_tzh_s" || { rerr "time/parse-iso: invalid tz offset"; return 1; }; _tp_tzh=$RET
        parse_dec_digits_sh "$_tp_tzm_s" || { rerr "time/parse-iso: invalid tz offset"; return 1; }; _tp_tzm=$RET
        if [ "$_tp_tzh" -gt 23 ] || [ "$_tp_tzm" -gt 59 ]; then
          rerr "time/parse-iso: tz offset out of range"; return 1
        fi
        _tp_tz=$((_tp_tzh * 3600 + _tp_tzm * 60))
        [ "$_tp_sign" = "-" ] && _tp_tz=$((-_tp_tz))
        ;;
      *) rerr "time/parse-iso: invalid timezone suffix"; return 1 ;;
      esac
      ;;
    *) rerr "time/parse-iso: invalid time format"; return 1 ;;
    esac
  fi
  days_from_civil_sh "$_tp_y" "$_tp_m" "$_tp_d"
  RET=$((RET * 86400 + _tp_hh * 3600 + _tp_mm * 60 + _tp_ss - _tp_tz))
  return 0
}

cron_u_sh() {
  parse_dec_digits_sh "$1" || return 1
  [ "${#RET}" -le 4 ] || return 1
  return 0
}

cron_field_sh() {
  _cf_s=$1; _cf_val=$2; _cf_min=$3; _cf_max=$4; _cf_dow=$5
  _cf_ok=0; _cf_star=0
  case $_cf_s in '*'*) _cf_star=1 ;; esac
  _cf_rem=$_cf_s
  while :; do
    case $_cf_rem in
    *,*) _cf_it=${_cf_rem%%,*}; _cf_rem=${_cf_rem#*,}; _cf_more=1 ;;
    *)   _cf_it=$_cf_rem; _cf_rem=""; _cf_more=0 ;;
    esac
    if [ -z "$_cf_it" ]; then rerr "cron/match?: invalid field"; return 1; fi
    _cf_hs=0; _cf_st=1; _cf_base=$_cf_it
    case $_cf_it in
    */*)
      _cf_base=${_cf_it%%/*}; _cf_ss=${_cf_it#*/}
      case $_cf_ss in */*) rerr "cron/match?: invalid step"; return 1 ;; esac
      cron_u_sh "$_cf_ss" || { rerr "cron/match?: invalid step"; return 1; }
      _cf_st=$RET; _cf_hs=1
      if [ "$_cf_st" -lt 1 ]; then rerr "cron/match?: invalid step"; return 1; fi
      ;;
    esac
    if [ "$_cf_base" = "*" ]; then
      _cf_lo=$_cf_min
      if [ "$_cf_dow" -eq 1 ]; then _cf_hi=6; else _cf_hi=$_cf_max; fi
    else
      case $_cf_base in
      *-*)
        _cf_as=${_cf_base%%-*}; _cf_bs=${_cf_base#*-}
        case $_cf_bs in *-*) rerr "cron/match?: invalid field"; return 1 ;; esac
        cron_u_sh "$_cf_as" || { rerr "cron/match?: invalid field"; return 1; }; _cf_lo=$RET
        cron_u_sh "$_cf_bs" || { rerr "cron/match?: invalid field"; return 1; }; _cf_hi=$RET
        if [ "$_cf_lo" -lt "$_cf_min" ] || [ "$_cf_hi" -gt "$_cf_max" ] || [ "$_cf_lo" -gt "$_cf_hi" ]; then
          rerr "cron/match?: value out of range"; return 1
        fi ;;
      *)
        cron_u_sh "$_cf_base" || { rerr "cron/match?: invalid field"; return 1; }; _cf_lo=$RET
        if [ "$_cf_lo" -lt "$_cf_min" ] || [ "$_cf_lo" -gt "$_cf_max" ]; then
          rerr "cron/match?: value out of range"; return 1
        fi
        if [ "$_cf_hs" -eq 1 ]; then _cf_hi=$_cf_max; else _cf_hi=$_cf_lo; fi ;;
      esac
    fi
    _cf_v=$_cf_lo
    while [ "$_cf_v" -le "$_cf_hi" ]; do
      _cf_nv=$_cf_v
      [ "$_cf_dow" -eq 1 ] && [ "$_cf_nv" -eq 7 ] && _cf_nv=0
      [ "$_cf_nv" -eq "$_cf_val" ] && _cf_ok=1
      _cf_v=$((_cf_v + _cf_st))
    done
    [ "$_cf_more" -eq 0 ] && break
  done
  return 0
}

# ---- SemVer 2.0.0 Parser & Comparator ----
semver_check_num_sh() {
  # Strict non-negative base-10 integer without leading zeros (0 ok, 01 invalid)
  case $1 in
  '') return 1 ;;
  0) RET=0; return 0 ;;
  [1-9]*)
    case $1 in *[!0-9]*) return 1 ;; esac
    is_int "$1" || return 1
    RET=$1; return 0
    ;;
  *) return 1 ;;
  esac
}

semver_parse_raw_sh() {
  # Sets SV_MAJ, SV_MIN, SV_PAT, SV_HAS_PRE, SV_PRE, SV_HAS_BLD, SV_BLD
  _sv_s=$1
  SV_HAS_BLD=0; SV_BLD=""
  case $_sv_s in
  *'+'*)
    SV_BLD=${_sv_s#*'+'}; _sv_s=${_sv_s%%'+'*}; SV_HAS_BLD=1
    if [ -z "$SV_BLD" ]; then rerr "semver: empty build metadata"; return 1; fi
    _sv_br=$SV_BLD
    while :; do
      case $_sv_br in
      *.*) _sv_bi=${_sv_br%%.*}; _sv_br=${_sv_br#*.}; _sv_bm=1 ;;
      *)   _sv_bi=$_sv_br; _sv_br=""; _sv_bm=0 ;;
      esac
      case $_sv_bi in
      ''|*[!0-9A-Za-z-]*) rerr "semver: invalid build metadata"; return 1 ;;
      esac
      [ "$_sv_bm" -eq 0 ] && break
    done
    ;;
  esac
  SV_HAS_PRE=0; SV_PRE=""
  case $_sv_s in
  *'-'*)
    SV_PRE=${_sv_s#*'-'}; _sv_s=${_sv_s%%'-'*}; SV_HAS_PRE=1
    if [ -z "$SV_PRE" ]; then rerr "semver: empty pre-release"; return 1; fi
    _sv_pr=$SV_PRE
    while :; do
      case $_sv_pr in
      *.*) _sv_pi=${_sv_pr%%.*}; _sv_pr=${_sv_pr#*.}; _sv_pm=1 ;;
      *)   _sv_pi=$_sv_pr; _sv_pr=""; _sv_pm=0 ;;
      esac
      case $_sv_pi in
      ''|*[!0-9A-Za-z-]*) rerr "semver: invalid pre-release"; return 1 ;;
      0[0-9]*)
        case $_sv_pi in
        *[!0-9]*) ;;
        *) rerr "semver: numeric pre-release has leading zero"; return 1 ;;
        esac
        ;;
      esac
      [ "$_sv_pm" -eq 0 ] && break
    done
    ;;
  esac
  case $_sv_s in
  *.*.*)
    _sv_p1=${_sv_s%%.*}
    _sv_rest=${_sv_s#*.}
    _sv_p2=${_sv_rest%%.*}
    _sv_p3=${_sv_rest#*.}
    case $_sv_p3 in *.*) rerr "semver: expected MAJOR.MINOR.PATCH"; return 1 ;; esac
    ;;
  *) rerr "semver: expected MAJOR.MINOR.PATCH"; return 1 ;;
  esac
  semver_check_num_sh "$_sv_p1" || { rerr "semver: invalid major version"; return 1; }; SV_MAJ=$RET
  semver_check_num_sh "$_sv_p2" || { rerr "semver: invalid minor version"; return 1; }; SV_MIN=$RET
  semver_check_num_sh "$_sv_p3" || { rerr "semver: invalid patch version"; return 1; }; SV_PAT=$RET
  return 0
}

semver_cmp_pre_sh() {
  # Compare two non-empty pre-release strings $1 $2 -> RET (-1, 0, 1)
  _sp_a=$1; _sp_b=$2
  while :; do
    if [ -z "$_sp_a" ] && [ -z "$_sp_b" ]; then RET=0; return 0; fi
    if [ -z "$_sp_a" ]; then RET=-1; return 0; fi
    if [ -z "$_sp_b" ]; then RET=1; return 0; fi
    case $_sp_a in
    *.*) _sp_ia=${_sp_a%%.*}; _sp_a=${_sp_a#*.} ;;
    *)   _sp_ia=$_sp_a; _sp_a="" ;;
    esac
    case $_sp_b in
    *.*) _sp_ib=${_sp_b%%.*}; _sp_b=${_sp_b#*.} ;;
    *)   _sp_ib=$_sp_b; _sp_b="" ;;
    esac
    if [ "$_sp_ia" != "$_sp_ib" ]; then
      _sp_na=0; _sp_nb=0
      case $_sp_ia in *[!0-9]*) ;; *) _sp_na=1 ;; esac
      case $_sp_ib in *[!0-9]*) ;; *) _sp_nb=1 ;; esac
      if [ "$_sp_na" -eq 1 ] && [ "$_sp_nb" -eq 1 ]; then
        if [ "${#_sp_ia}" -ne "${#_sp_ib}" ]; then
          [ "${#_sp_ia}" -lt "${#_sp_ib}" ] && RET=-1 || RET=1
        else
          str_cmp "$_sp_ia" "$_sp_ib"
        fi
        return 0
      elif [ "$_sp_na" -eq 1 ]; then
        RET=-1; return 0
      elif [ "$_sp_nb" -eq 1 ]; then
        RET=1; return 0
      else
        str_cmp "$_sp_ia" "$_sp_ib"; return 0
      fi
    fi
  done
}

semver_cmp_vals_sh() {
  # semver_cmp_vals_sh <ma> <na> <pa> <hpa> <pra> <mb> <nb> <pb> <hpb> <prb> -> RET (-1|0|1)
  if [ "$1" -ne "$6" ]; then [ "$1" -lt "$6" ] && RET=-1 || RET=1; return 0; fi
  if [ "$2" -ne "$7" ]; then [ "$2" -lt "$7" ] && RET=-1 || RET=1; return 0; fi
  if [ "$3" -ne "$8" ]; then [ "$3" -lt "$8" ] && RET=-1 || RET=1; return 0; fi
  if [ "$4" -eq 0 ] && [ "$9" -eq 0 ]; then RET=0; return 0; fi
  if [ "$4" -eq 0 ]; then RET=1; return 0; fi
  if [ "$9" -eq 0 ]; then RET=-1; return 0; fi
  semver_cmp_pre_sh "$5" "${10}"
}

# ---- SplitMix64 Deterministic PRNG & RFC 4122 UUID v4 ----
RAND_SEEDED=0
RAND_STATE=0

ushr64_sh() {
  if [ "$1" -ge 0 ]; then
    RET=$(($1 >> $2))
  else
    RET=$(( (($1 >> 1) & 9223372036854775807) >> ($2 - 1) ))
  fi
}

rand_next_sh() {
  if [ "$RAND_SEEDED" -eq 0 ]; then
    RAND_SEEDED=1
    _rn_t=$(date +%s 2>/dev/null || printf '1700000000')
    RAND_STATE=$(( _rn_t * 6364136223846793005 + $$ * 1442695040888963407 ))
  fi
  RAND_STATE=$(( RAND_STATE + -7046029254386353131 ))
  _rn_z=$RAND_STATE
  ushr64_sh "$_rn_z" 30; _rn_z=$(( (_rn_z ^ RET) * -4658895280553007687 ))
  ushr64_sh "$_rn_z" 27; _rn_z=$(( (_rn_z ^ RET) * -7723592293110705685 ))
  ushr64_sh "$_rn_z" 31; RET=$(( _rn_z ^ RET ))
}

uuid_v4_sh() {
  _uu_got=0
  if [ -r /dev/urandom ] && command -v od >/dev/null 2>&1; then
    _uu_raw=$(od -An -N 16 -v -tu1 < /dev/urandom 2>/dev/null)
    _uu_i=0
    for _uu_b in $_uu_raw; do
      eval "UUB_${_uu_i}=\$_uu_b"
      _uu_i=$((_uu_i + 1))
    done
    [ "$_uu_i" -eq 16 ] && _uu_got=1
  fi
  if [ "$_uu_got" -eq 0 ]; then
    rand_next_sh; _uu_r1=$RET
    rand_next_sh; _uu_r2=$RET
    _uu_i=0
    while [ "$_uu_i" -lt 8 ]; do
      _uu_sh=$((_uu_i * 8))
      if [ "$_uu_sh" -eq 0 ]; then
        eval "UUB_${_uu_i}=$((_uu_r1 & 255))"
        eval "UUB_$((_uu_i + 8))=$((_uu_r2 & 255))"
      else
        ushr64_sh "$_uu_r1" "$_uu_sh"; eval "UUB_${_uu_i}=$((RET & 255))"
        ushr64_sh "$_uu_r2" "$_uu_sh"; eval "UUB_$((_uu_i + 8))=$((RET & 255))"
      fi
      _uu_i=$((_uu_i + 1))
    done
  fi
  # RFC 4122 version 4 and variant 10xx
  eval "UUB_6=$(( (UUB_6 & 15) | 64 ))"
  eval "UUB_8=$(( (UUB_8 & 63) | 128 ))"
  _uu_out=""
  _uu_i=0
  while [ "$_uu_i" -lt 16 ]; do
    case $_uu_i in 4|6|8|10) _uu_out="${_uu_out}-" ;; esac
    eval "_uu_b=\$UUB_${_uu_i}"
    byte_to_hex2_sh "$_uu_b"
    _uu_out="${_uu_out}${RET}"
    _uu_i=$((_uu_i + 1))
  done
  RET=$_uu_out
}

# ---- Text & Table Helpers ----
str_indent_sh() {
  _si_s=$1; _si_p=$2
  if [ -z "$_si_s" ]; then RET=""; return 0; fi
  _si_out=""
  _si_rem=$_si_s
  while :; do
    case $_si_rem in
    *"$NL"*)
      _si_ln=${_si_rem%%"$NL"*}
      _si_rem=${_si_rem#*"$NL"}
      _si_out="${_si_out}${_si_p}${_si_ln}${NL}"
      [ -z "$_si_rem" ] && break
      ;;
    *)
      _si_out="${_si_out}${_si_p}${_si_rem}"
      break
      ;;
    esac
  done
  RET=$_si_out
}

str_dedent_sh() {
  _sd_s=$1
  if [ -z "$_sd_s" ]; then RET=""; return 0; fi
  # Pass 1: find minimum leading spaces/tabs across non-blank lines
  _sd_min=-1
  _sd_rem=$_sd_s
  while :; do
    case $_sd_rem in
    *"$NL"*) _sd_ln=${_sd_rem%%"$NL"*}; _sd_rem=${_sd_rem#*"$NL"}; _sd_m=1 ;;
    *)       _sd_ln=$_sd_rem; _sd_rem=""; _sd_m=0 ;;
    esac
    _sd_chk=${_sd_ln#"${_sd_ln%%[! $TAB]*}"}
    _sd_chk=${_sd_chk%"$CR"}
    if [ -n "$_sd_chk" ]; then
      _sd_lead=${_sd_ln%%[! $TAB]*}
      _sd_ll=${#_sd_lead}
      if [ "$_sd_min" -lt 0 ] || [ "$_sd_ll" -lt "$_sd_min" ]; then
        _sd_min=$_sd_ll
      fi
    fi
    [ "$_sd_m" -eq 0 ] || [ -z "$_sd_rem" ] && break
  done
  if [ "$_sd_min" -le 0 ]; then RET=$_sd_s; return 0; fi
  # Pass 2: strip _sd_min chars from each line that has at least _sd_min leading ws
  _sd_out=""
  _sd_rem=$_sd_s
  while :; do
    case $_sd_rem in
    *"$NL"*) _sd_ln=${_sd_rem%%"$NL"*}; _sd_rem=${_sd_rem#*"$NL"}; _sd_hasnl=1 ;;
    *)       _sd_ln=$_sd_rem; _sd_rem=""; _sd_hasnl=0 ;;
    esac
    _sd_lead=${_sd_ln%%[! $TAB]*}
    if [ "${#_sd_lead}" -ge "$_sd_min" ]; then
      str_drop_front "$_sd_ln" "$_sd_min"; _sd_ln=$RET
    else
      _sd_ln=${_sd_ln#"$_sd_lead"}
    fi
    if [ "$_sd_hasnl" -eq 1 ]; then
      _sd_out="${_sd_out}${_sd_ln}${NL}"
      [ -z "$_sd_rem" ] && break
    else
      _sd_out="${_sd_out}${_sd_ln}"
      break
    fi
  done
  RET=$_sd_out
}

str_wrap_sh() {
  _swp_s=$1; _swp_w=$2
  if [ "$_swp_w" -le 0 ]; then rerr "str/wrap: width must be > 0"; return 1; fi
  if [ -z "$_swp_s" ]; then RET=""; return 0; fi
  _swp_out=""
  _swp_first_p=1
  _swp_rem=$_swp_s
  while :; do
    case $_swp_rem in
    *"$NL"*) _swp_para=${_swp_rem%%"$NL"*}; _swp_rem=${_swp_rem#*"$NL"}; _swp_more=1 ;;
    *)       _swp_para=$_swp_rem; _swp_rem=""; _swp_more=0 ;;
    esac
    _swp_para=${_swp_para%"$CR"}
    # Wrap words within paragraph
    _swp_cur=""
    _swp_pout=""
    _swp_pr=$_swp_para
    while [ -n "$_swp_pr" ]; do
      _swp_pr=${_swp_pr#"${_swp_pr%%[! $TAB]*}"}
      [ -z "$_swp_pr" ] && break
      _swp_wd=${_swp_pr%%[ $TAB]*}
      _swp_pr=${_swp_pr#"$_swp_wd"}
      if [ -z "$_swp_cur" ]; then
        _swp_cur=$_swp_wd
      elif [ $((${#_swp_cur} + 1 + ${#_swp_wd})) -le "$_swp_w" ]; then
        _swp_cur="${_swp_cur} ${_swp_wd}"
      else
        if [ -n "$_swp_pout" ]; then _swp_pout="${_swp_pout}${NL}${_swp_cur}"; else _swp_pout=$_swp_cur; fi
        _swp_cur=$_swp_wd
      fi
    done
    if [ -n "$_swp_cur" ]; then
      if [ -n "$_swp_pout" ]; then _swp_pout="${_swp_pout}${NL}${_swp_cur}"; else _swp_pout=$_swp_cur; fi
    fi
    if [ "$_swp_first_p" -eq 1 ]; then
      _swp_out=$_swp_pout; _swp_first_p=0
    else
      _swp_out="${_swp_out}${NL}${_swp_pout}"
    fi
    [ "$_swp_more" -eq 0 ] && break
  done
  RET=$_swp_out
  return 0
}

# ---- Pure POSIX sh Zero-Fork Sorted Directory Enumerator (newline-safe) ----
fs_list_dir_sorted_sh() {
  # fs_list_dir_sorted_sh <dir> -> RET = sorted list id (byte-lexicographical, matching C)
  _fld_d=$1
  while [ "${#_fld_d}" -gt 1 ]; do
    case $_fld_d in */) _fld_d=${_fld_d%/} ;; *) break ;; esac
  done
  [ -z "$_fld_d" ] && _fld_d="/"
  if [ "$_fld_d" = "/" ]; then _fld_pfx="/"; else _fld_pfx="${_fld_d}/"; fi
  mkl; _fld_ent=$RET
  case $- in *f*) _fld_nof=1; set +f ;; *) _fld_nof=0 ;; esac
  for _fld_e in "${_fld_pfx}"* "${_fld_pfx}".*; do
    if [ "$_fld_e" = "${_fld_pfx}*" ] || [ "$_fld_e" = "${_fld_pfx}.*" ]; then
      [ -e "$_fld_e" ] || [ -L "$_fld_e" ] || continue
    fi
    _fld_nm=${_fld_e#"$_fld_pfx"}
    [ "$_fld_nm" = "." ] || [ "$_fld_nm" = ".." ] && continue
    lpushs "$_fld_ent" "$_fld_nm"
  done
  if [ "$_fld_nof" -eq 1 ]; then set -f; fi
  llen _fld_en "$_fld_ent"
  _fld_ei=1
  while [ "$_fld_ei" -lt "$_fld_en" ]; do
    lget _fld_ev "$_fld_ent" "$_fld_ei"
    vget _fld_es "$_fld_ev"
    _fld_ej=$((_fld_ei - 1))
    while [ "$_fld_ej" -ge 0 ]; do
      lget _fld_jv "$_fld_ent" "$_fld_ej"
      vget _fld_js "$_fld_jv"
      str_cmp "$_fld_js" "$_fld_es"
      [ "$RET" -le 0 ] && break
      eval "VL_${_fld_ent}_$((_fld_ej + 1))=\$_fld_jv"
      _fld_ej=$((_fld_ej - 1))
    done
    eval "VL_${_fld_ent}_$((_fld_ej + 1))=\$_fld_ev"
    _fld_ei=$((_fld_ei + 1))
  done
  RET=$_fld_ent
  return 0
}

# ---- Recursive FS Walk (deterministic sorted DFS, symlink-safe) ----
fs_walk_rec_sh() {
  # fs_walk_rec_sh <base_dir> <rel_dir> <depth> <max_depth> <files_only> <glob_pat> <out_lid>
  _fw_base=$1; _fw_rel=$2; _fw_dep=$3; _fw_max=$4; _fw_fo=$5; _fw_pat=$6; _fw_out=$7
  if [ "$_fw_dep" -ge 256 ]; then return 0; fi
  if [ "$_fw_max" -ge 0 ] && [ "$_fw_dep" -ge "$_fw_max" ]; then return 0; fi
  if [ -n "$_fw_rel" ]; then
    if [ "$_fw_base" = "/" ]; then _fw_cur="/$_fw_rel"
    elif [ "$_fw_base" = "." ]; then _fw_cur="$_fw_rel"
    else _fw_cur="${_fw_base%/}/$_fw_rel"
    fi
  else
    _fw_cur=$_fw_base
  fi
  if [ ! -d "$_fw_cur" ] || [ ! -r "$_fw_cur" ]; then
    return 0
  fi
  push_sp
  fs_list_dir_sorted_sh "$_fw_cur"
  _fw_ent=$RET
  llen _fw_en "$_fw_ent"
  eval "F${SP}_base=\$_fw_base; F${SP}_rel=\$_fw_rel; F${SP}_dep=\$_fw_dep; F${SP}_max=\$_fw_max; F${SP}_fo=\$_fw_fo; F${SP}_pat=\$_fw_pat; F${SP}_out=\$_fw_out; F${SP}_ent=\$_fw_ent; F${SP}_en=\$_fw_en; F${SP}_i=0"
  while :; do
    eval "_fwi=\$F${SP}_i; _fwn=\$F${SP}_en"
    [ "$_fwi" -ge "$_fwn" ] && break
    eval "_fwb=\$F${SP}_base; _fwr=\$F${SP}_rel; _fwd=\$F${SP}_dep; _fwm=\$F${SP}_max; _fwfo=\$F${SP}_fo; _fwp=\$F${SP}_pat; _fwo=\$F${SP}_out; _fwe=\$F${SP}_ent"
    lget _fwnv "$_fwe" "$_fwi"
    vget _fwnm "$_fwnv"
    if [ -n "$_fwr" ]; then _fw_nrel="${_fwr}/${_fwnm}"; else _fw_nrel="$_fwnm"; fi
    if [ "$_fwb" = "/" ]; then _fw_full="/$_fw_nrel"
    elif [ "$_fwb" = "." ]; then _fw_full="$_fw_nrel"
    else _fw_full="${_fwb%/}/$_fw_nrel"
    fi
    _fw_isdir=0; _fw_islink=0
    [ -L "$_fw_full" ] && _fw_islink=1
    [ -d "$_fw_full" ] && _fw_isdir=1
    _fw_emit=1
    if [ "$_fwfo" -eq 1 ] && [ "$_fw_isdir" -eq 1 ] && [ "$_fw_islink" -eq 0 ]; then
      _fw_emit=0
    fi
    if [ "$_fw_emit" -eq 1 ] && [ -n "$_fwp" ]; then
      case $_fwp in
      */*) glob_match_sh "$_fwp" "$_fw_nrel" || _fw_emit=0 ;;
      *)   glob_match_sh "$_fwp" "$_fwnm" || _fw_emit=0 ;;
      esac
    fi
    if [ "$_fw_emit" -eq 1 ]; then
      mks "$_fw_full"
      lpush "$_fwo" "$RET"
    fi
    if [ "$_fw_isdir" -eq 1 ] && [ "$_fw_islink" -eq 0 ]; then
      fs_walk_rec_sh "$_fwb" "$_fw_nrel" "$((_fwd + 1))" "$_fwm" "$_fwfo" "$_fwp" "$_fwo"
    fi
    f_inc_i
  done
  pop_sp
  return 0
}

# ---- Self-Bundle (standalone native C or portable POSIX sh executable!) ----
file_to_hex_sh() {
  # file_to_hex_sh <path> -> RET=lowercase hex str of exact binary bytes
  _fh_p=$1
  if command -v python3 >/dev/null 2>&1; then
    RET=$(python3 -I -W ignore -c 'import sys
with open(sys.argv[1],"rb") as f: print(f.read().hex())' "$_fh_p" 2>/dev/null) && return 0
  fi
  if command -v od >/dev/null 2>&1; then
    _fh_sp=$_fh_p; case $_fh_sp in -*) _fh_sp="./$_fh_sp" ;; esac
    RET=$(od -An -tx1 -v "$_fh_sp" 2>/dev/null | tr -d ' \t\r\n') && return 0
  fi
  read_file_exact "$_fh_p"; _fh_s=$RET; _fh_o=""
  while [ -n "$_fh_s" ]; do
    _fh_r=${_fh_s#?}; _fh_c=${_fh_s%"$_fh_r"}; _fh_s=$_fh_r
    ord_byte_sh "$_fh_c"
    byte_to_hex2_sh "$RET"
    _fh_o="${_fh_o}${RET}"
  done
  RET=$_fh_o; return 0
}

nib_to_hex_sh() {
  case $1 in
  10) RET=a ;; 11) RET=b ;; 12) RET=c ;; 13) RET=d ;; 14) RET=e ;; 15) RET=f ;; *) RET=$1 ;;
  esac
}
byte_to_hex2_sh() {
  nib_to_hex_sh $(( ($1 >> 4) & 15 )); _bh_c1=$RET
  nib_to_hex_sh $(( $1 & 15 ))
  RET="${_bh_c1}${RET}"
}

do_self_bundle_sh() {
  # do_self_bundle_sh <script_path> <out_path> <target:c|sh|""> <has_allow:0|1> <allow> <deny> <md:0|1> [fs_root] [assets_mid] -> RET=result map
  _sb_src=$1; _sb_out=$2; _sb_tgt=$3; _sb_halw=$4; _sb_alw=$5; _sb_dny=$6; _sb_md=$7; _sb_fsr=${8:-}; _sb_amid=${9:-0}
  req_cap "fs-read" || return 1
  req_cap "fs-write" || return 1
  req_fsr "$_sb_src" 1 || return 1
  req_fsr "$_sb_out" 1 || return 1
  if [ -n "$_sb_fsr" ]; then
    req_fsr "$_sb_fsr" 1 || return 1
    if [ ! -d "$_sb_fsr" ] || ! _sb_fsr=$(cd -P -- "$_sb_fsr" 2>/dev/null && pwd -P); then
      rerr "self/bundle: invalid fs_root '$_sb_fsr'"; return 1
    fi
  fi
  if [ -z "$_sb_src" ] || [ ! -r "$_sb_src" ] || [ -d "$_sb_src" ]; then
    rerr "self/bundle: cannot read script '$_sb_src'"; return 1
  fi
  if [ -z "$_sb_out" ]; then
    rerr "self/bundle: empty output path"; return 1
  fi
  if [ -n "$_sb_alw" ] && ! validate_cap_csv "$_sb_alw" "self/bundle allow" >/dev/null 2>&1; then
    rerr "self/bundle: unknown capability in allow"; return 1
  fi
  if [ -n "$_sb_dny" ] && ! validate_cap_csv "$_sb_dny" "self/bundle deny" >/dev/null 2>&1; then
    rerr "self/bundle: unknown capability in deny"; return 1
  fi
  case ",${_sb_dny}," in *,core,*) rerr "self/bundle: cannot deny required capability 'core'"; return 1 ;; esac
  if [ -z "$_sb_tgt" ]; then
    if cap_effective "c-compiler"; then _sb_tgt="c"; else _sb_tgt="sh"; fi
  fi
  if [ "$_sb_tgt" != "c" ] && [ "$_sb_tgt" != "sh" ]; then
    rerr "self/bundle: target must be \"c\" or \"sh\""; return 1
  fi
  # Validate and sort optional assets map
  _sb_an=0
  if [ "$_sb_amid" -ne 0 ]; then
    eval "_sb_am_n=\$VM_${_sb_amid}"
    _sb_ai=0
    while [ "$_sb_ai" -lt "$_sb_am_n" ]; do
      eval "_sb_ak=\$VMK_${_sb_amid}_${_sb_ai}; _sb_av=\$VMV_${_sb_amid}_${_sb_ai}"
      if [ -z "$_sb_ak" ]; then rerr "self/bundle: empty asset name"; return 1; fi
      vtype _sb_at "$_sb_av"
      if [ "$_sb_at" = "S" ]; then
        vget _sb_ap "$_sb_av"
        if [ -z "$_sb_ap" ]; then rerr "self/bundle: cannot read asset ''"; return 1; fi
        req_fsr "$_sb_ap" 1 || return 1
        if [ ! -r "$_sb_ap" ] || [ -d "$_sb_ap" ]; then rerr "self/bundle: cannot read asset '$_sb_ap'"; return 1; fi
      elif [ "$_sb_at" = "L" ]; then
        b64_read_byte_list_sh "self/bundle asset" "$_sb_av" "SHAB" || return 1
      else
        rerr "self/bundle: asset value must be file path str or byte list"; return 1
      fi
      eval "SBA_K_${_sb_an}=\$_sb_ak; SBA_V_${_sb_an}=\$_sb_av; SBA_T_${_sb_an}=\$_sb_at"
      _sb_an=$((_sb_an + 1))
      _sb_ai=$((_sb_ai + 1))
    done
    # Insertion sort assets by name
    _sb_si=1
    while [ "$_sb_si" -lt "$_sb_an" ]; do
      eval "_sb_sk=\$SBA_K_${_sb_si}; _sb_sv=\$SBA_V_${_sb_si}; _sb_st=\$SBA_T_${_sb_si}"
      _sb_sj=$((_sb_si - 1))
      while [ "$_sb_sj" -ge 0 ]; do
        eval "_sb_jk=\$SBA_K_${_sb_sj}; _sb_jv=\$SBA_V_${_sb_sj}; _sb_jt=\$SBA_T_${_sb_sj}"
        str_cmp "$_sb_jk" "$_sb_sk"
        if [ "$RET" -gt 0 ]; then
          eval "SBA_K_$((_sb_sj + 1))=\$_sb_jk; SBA_V_$((_sb_sj + 1))=\$_sb_jv; SBA_T_$((_sb_sj + 1))=\$_sb_jt"
          _sb_sj=$((_sb_sj - 1))
        else
          break
        fi
      done
      eval "SBA_K_$((_sb_sj + 1))=\$_sb_sk; SBA_V_$((_sb_sj + 1))=\$_sb_sv; SBA_T_$((_sb_sj + 1))=\$_sb_st"
      _sb_si=$((_sb_si + 1))
    done
  fi
  _sb_odir=$(dirname -- "$_sb_out" 2>/dev/null || printf '.')
  if [ ! -d "$_sb_odir" ]; then mkdir -p -- "$_sb_odir" 2>/dev/null || { rerr "self/bundle: cannot create dir '$_sb_odir'"; return 1; }; fi

  if [ "$_sb_tgt" = "sh" ]; then
    if [ ! -r "$SHIMU_SCRIPT_PATH" ]; then
      rerr "self/bundle: cannot read shimu script '$SHIMU_SCRIPT_PATH'"; return 1
    fi
    # Pre-encode asset hex strings before writing script
    _sb_ai=0
    while [ "$_sb_ai" -lt "$_sb_an" ]; do
      eval "_sb_at=\$SBA_T_${_sb_ai}; _sb_av=\$SBA_V_${_sb_ai}"
      if [ "$_sb_at" = "S" ]; then
        vget _sb_ap "$_sb_av"
        file_to_hex_sh "$_sb_ap" || { rerr "self/bundle: cannot read asset '$_sb_ap'"; return 1; }
        eval "SBA_H_${_sb_ai}=\$RET"
      else
        b64_read_byte_list_sh "self/bundle asset" "$_sb_av" "SHAB" || return 1
        _sb_bln=$RET; _sb_hx=""; _sb_bi=0
        while [ "$_sb_bi" -lt "$_sb_bln" ]; do
          eval "_sb_bb=\$SHAB_${_sb_bi}"
          byte_to_hex2_sh "$_sb_bb"
          _sb_hx="${_sb_hx}${RET}"
          _sb_bi=$((_sb_bi + 1))
        done
        eval "SBA_H_${_sb_ai}=\$_sb_hx"
      fi
      _sb_ai=$((_sb_ai + 1))
    done
    read_file_exact "$_sb_src"
    _sb_code=$RET
    # Pick collision-free heredoc marker
    _sb_eof="__SHIMU_BUNDLE_EOF_1__"
    _sb_n=1
    while :; do
      case $_sb_code in
      *"$_sb_eof"*) _sb_n=$((_sb_n + 1)); _sb_eof="__SHIMU_BUNDLE_EOF_${_sb_n}__" ;;
      *) break ;;
      esac
    done
    # Copy shimu script stripping trailing `main "$@"` invocation and disabling auto-delegation
    if [ -d "$_sb_out" ]; then
      rerr "self/bundle: output path is a directory: $_sb_out"; return 1
    fi
    _sb_tmp="${_sb_out}.tmp.$$"
    req_fsr "$_sb_tmp" 0 || return 1
    req_fsr "$_sb_tmp" 1 || return 1
    if [ -e "$_sb_tmp" ] || [ -L "$_sb_tmp" ]; then
      rerr "self/bundle: temp file already exists for '$_sb_out'"; return 1
    fi
    ( set -C
      {
        printf '#!/bin/sh\n'
        printf 'SHIMU_BUNDLED_SH=1\n'
        _sb_in_sh=0
        while IFS= read -r _sb_ln || [ -n "$_sb_ln" ]; do
          if [ "$_sb_in_sh" -eq 0 ]; then
            if [ "$_sb_ln" = '# __SHIMU_SH_START__' ]; then _sb_in_sh=1; fi
            continue
          fi
          if [ "$_sb_ln" = 'main "$@"' ]; then break; fi
          printf '%s\n' "$_sb_ln"
        done < "$SHIMU_SCRIPT_PATH"
        printf '\nshimu_bundle_main() {\n'
        if [ "$_sb_halw" -eq 1 ]; then sh_sq_esc "$_sb_alw"; printf "  set_sandbox_allow '%s'\n" "$_shimu_q"; fi
        if [ -n "$_sb_dny" ]; then sh_sq_esc "$_sb_dny"; printf "  set_sandbox_deny '%s'\n" "$_shimu_q"; fi
        if [ -n "$_sb_fsr" ]; then sh_sq_esc "$_sb_fsr"; printf "  set_fs_root '%s'\n" "$_shimu_q"; fi
        if [ "$_sb_an" -gt 0 ]; then
          printf '  SHIMU_ASSET_N=%d\n' "$_sb_an"
          _sb_ai=0
          while [ "$_sb_ai" -lt "$_sb_an" ]; do
            eval "_sb_ak=\$SBA_K_${_sb_ai}; _sb_ah=\$SBA_H_${_sb_ai}"
            sh_sq_esc "$_sb_ak"
            printf "  SHIMU_ASSET_K_%d='%s'\n" "$_sb_ai" "$_shimu_q"
            printf "  SHIMU_ASSET_H_%d='%s'\n" "$_sb_ai" "$_sb_ah"
            _sb_ai=$((_sb_ai + 1))
          done
        fi
        printf '  vm_init\n'
        printf '  for _ba in "$@"; do lpushs "$SHIMU_ARGS_LID" "$_ba"; done\n'
        printf '  read_stdin_all <<'\''%s'\''\n' "$_sb_eof"
        printf '%s\n' "$_sb_code"
        printf '%s\n' "$_sb_eof"
        printf '  _bsrc=$RET\n'
        if [ "$_sb_md" -eq 1 ]; then
          printf '  eval_markdown_doc "$_bsrc"\n'
        else
          printf '  eval_program "$_bsrc"\n'
        fi
        printf '  if [ "$ERR" -ne 0 ]; then print_err_stderr "$ERR_MSG"; exit 1; fi\n'
        printf '}\n'
        printf 'shimu_bundle_main "$@"\n'
      } > "$_sb_tmp"
    ) 2>/dev/null || { rm -f -- "$_sb_tmp" 2>/dev/null || true; rerr "self/bundle: failed writing '$_sb_out'"; return 1; }
    case $_sb_tmp in -*) chmod +x "./$_sb_tmp" 2>/dev/null || true ;; *) chmod +x "$_sb_tmp" 2>/dev/null || true ;; esac
    mv -f -- "$_sb_tmp" "$_sb_out" 2>/dev/null || { rm -f -- "$_sb_tmp"; rerr "self/bundle: failed moving '$_sb_out'"; return 1; }
    mkm; _sb_res=$RET
    mput "$_sb_res" "ok" "$V_TRUE"
    mputs "$_sb_res" "path" "$_sb_out"
    mputs "$_sb_res" "target" "sh"
    mput "$_sb_res" "compiler" "$V_NIL"
    RET=$_sb_res; return 0
  fi

  # target == "c"
  req_cap "c-compiler" || return 1
  _sb_final=$_sb_out
  if [ "$CAP_OS" = "windows" ]; then
    case $_sb_final in *.exe|*.EXE) ;; *) _sb_final="${_sb_final}.exe" ;; esac
  fi
  if ! mk_priv_tmpdir_sh "shimu_bundle_"; then
    rerr "self/bundle: cannot create temp dir"; return 1
  fi
  _sb_dir=$RET
  emit_c_source > "$_sb_dir/shimu.c"
  # Stage any byte-list assets into temp files and write manifest for mkbundle
  : > "$_sb_dir/assets.list"
  _sb_ai=0
  while [ "$_sb_ai" -lt "$_sb_an" ]; do
    eval "_sb_ak=\$SBA_K_${_sb_ai}; _sb_at=\$SBA_T_${_sb_ai}; _sb_av=\$SBA_V_${_sb_ai}"
    if [ "$_sb_at" = "S" ]; then
      vget _sb_ap "$_sb_av"
    else
      _sb_ap="$_sb_dir/asset_${_sb_ai}.bin"
      b64_read_byte_list_sh "self/bundle asset" "$_sb_av" "SHAB" || { rm -rf -- "$_sb_dir"; return 1; }
      gz_write_bin_sh "$RET" "$_sb_ap" || { rm -rf -- "$_sb_dir"; rerr "self/bundle: failed staging asset"; return 1; }
    fi
    printf '%d\n%s\n%d\n%s\n' "${#_sb_ak}" "$_sb_ak" "${#_sb_ap}" "$_sb_ap" >> "$_sb_dir/assets.list"
    _sb_ai=$((_sb_ai + 1))
  done
  cat > "$_sb_dir/mkbundle.c" <<'__SHIMU_MKBUNDLE_EOF__'
#include <stdio.h>
#include <stdlib.h>
static void emit_lit(FILE *o, const char *val, size_t len) {
    fputc('"', o);
    for (size_t i = 0; i < len; i++) {
        unsigned char p = (unsigned char)val[i];
        if (p == '\\' || p == '"' || p == '?') fprintf(o, "\\%c", (int)p);
        else if (p < 0x20 || p >= 0x7f) fprintf(o, "\\%03o", (unsigned)p);
        else fputc((int)p, o);
    }
    fputc('"', o);
}
static void emit_str(FILE *o, const char *name, const char *val) {
    fprintf(o, "#define %s ", name);
    size_t l = 0; while (val[l]) l++;
    emit_lit(o, val, l);
    fputc('\n', o);
}
int main(int argc, char **argv) {
    FILE *in = fopen(argv[1], "rb");
    FILE *out = fopen(argv[2], "wb");
    if (!in || !out) return 1;
    fprintf(out, "static const unsigned char SHIMU_BUNDLED_SRC[] = {\n");
    int c, n = 0;
    while ((c = fgetc(in)) != EOF) {
        fprintf(out, "%d,", c);
        if (++n % 24 == 0) fputc('\n', out);
    }
    fprintf(out, "0\n};\n");
    if (argc > 4 && argv[3][0] == '1') emit_str(out, "SHIMU_BUNDLED_ALLOW", argv[4]);
    if (argc > 5 && argv[5][0]) emit_str(out, "SHIMU_BUNDLED_DENY", argv[5]);
    if (argc > 6 && argv[6][0] == '1') fprintf(out, "#define SHIMU_BUNDLED_MD 1\n");
    if (argc > 7 && argv[7][0]) emit_str(out, "SHIMU_BUNDLED_FS_ROOT", argv[7]);
    if (argc > 8 && argv[8][0]) {
        FILE *af = fopen(argv[8], "rb");
        if (af) {
            char **names = NULL; size_t *nlens = NULL, *dlens = NULL;
            size_t ac = 0;
            size_t kl = 0;
            while (fscanf(af, "%zu", &kl) == 1) {
                fgetc(af);
                char *k = (char *)malloc(kl + 1);
                if (!k || fread(k, 1, kl, af) != kl) return 1;
                k[kl] = 0; fgetc(af);
                size_t pl = 0;
                if (fscanf(af, "%zu", &pl) != 1) return 1;
                fgetc(af);
                char *p = (char *)malloc(pl + 1);
                if (!p || fread(p, 1, pl, af) != pl) return 1;
                p[pl] = 0; fgetc(af);
                FILE *df = fopen(p, "rb");
                if (!df) return 1;
                fprintf(out, "static const unsigned char SHIMU_ASSET_D_%zu[] = {\n", ac);
                size_t dn = 0;
                while ((c = fgetc(df)) != EOF) {
                    fprintf(out, "%d,", c);
                    if (++dn % 24 == 0) fputc('\n', out);
                }
                fprintf(out, "0\n};\n");
                fclose(df); free(p);
                names = (char **)realloc(names, (ac + 1) * sizeof(char *));
                nlens = (size_t *)realloc(nlens, (ac + 1) * sizeof(size_t));
                dlens = (size_t *)realloc(dlens, (ac + 1) * sizeof(size_t));
                names[ac] = k; nlens[ac] = kl; dlens[ac] = dn; ac++;
            }
            fclose(af);
            if (ac > 0) {
                fprintf(out, "#define SHIMU_HAS_BUNDLED_ASSETS 1\n");
                fprintf(out, "typedef struct { const char *name; const unsigned char *data; size_t len; } ShimuBundledAsset;\n");
                fprintf(out, "static const ShimuBundledAsset SHIMU_BUNDLED_ASSETS[] = {\n");
                for (size_t i = 0; i < ac; i++) {
                    fprintf(out, "  { "); emit_lit(out, names[i], nlens[i]);
                    fprintf(out, ", SHIMU_ASSET_D_%zu, %zu },\n", i, dlens[i]);
                    free(names[i]);
                }
                fprintf(out, "  { NULL, NULL, 0 }\n};\n");
                fprintf(out, "static const size_t SHIMU_BUNDLED_ASSET_COUNT = %zu;\n", ac);
            }
            free(names); free(nlens); free(dlens);
        }
    }
    fclose(in); fclose(out);
    return 0;
}
__SHIMU_MKBUNDLE_EOF__
  if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
    if ! TMPDIR="$_sb_dir" "$CAP_CC" cc -O1 "$_sb_dir/mkbundle.c" -o "$_sb_dir/mkbundle" 2>"$_sb_dir/err.log"; then
      _sb_e=$(cat "$_sb_dir/err.log"); rm -rf -- "$_sb_dir"
      rerr "self/bundle: helper compile failed: $_sb_e"; return 1
    fi
  elif ! TMPDIR="$_sb_dir" "$CAP_CC" -O1 "$_sb_dir/mkbundle.c" -o "$_sb_dir/mkbundle" 2>"$_sb_dir/err.log"; then
    _sb_e=$(cat "$_sb_dir/err.log"); rm -rf -- "$_sb_dir"
    rerr "self/bundle: helper compile failed: $_sb_e"; return 1
  fi
  if ! "$_sb_dir/mkbundle" "$_sb_src" "$_sb_dir/shimu_bundled_script.h" "$_sb_halw" "$_sb_alw" "$_sb_dny" "$_sb_md" "$_sb_fsr" "$_sb_dir/assets.list"; then
    rm -rf -- "$_sb_dir"
    rerr "self/bundle: failed generating bundled header"; return 1
  fi
  if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
    if ! TMPDIR="$_sb_dir" "$CAP_CC" cc -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_BUNDLED_SCRIPT "-I$_sb_dir" "$_sb_dir/shimu.c" -o "$_sb_final" -lm 2>"$_sb_dir/err.log"; then
      _sb_e=$(cat "$_sb_dir/err.log"); rm -rf -- "$_sb_dir"
      rerr "self/bundle: C compile failed: $_sb_e"; return 1
    fi
  elif ! TMPDIR="$_sb_dir" "$CAP_CC" -O2 -std=c99 -D_XOPEN_SOURCE=700 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -DSHIMU_HAS_BUNDLED_SCRIPT "-I$_sb_dir" "$_sb_dir/shimu.c" -o "$_sb_final" -lm 2>"$_sb_dir/err.log"; then
    _sb_e=$(cat "$_sb_dir/err.log"); rm -rf -- "$_sb_dir"
    rerr "self/bundle: C compile failed: $_sb_e"; return 1
  fi
  rm -rf -- "$_sb_dir"
  mkm; _sb_res=$RET
  mput "$_sb_res" "ok" "$V_TRUE"
  mputs "$_sb_res" "path" "$_sb_final"
  mputs "$_sb_res" "target" "c"
  mputs "$_sb_res" "compiler" "$CAP_CC"
  RET=$_sb_res; return 0
}

tb_esc_sh() {
  _tbe_raw=$1; _tbe_o=""; _tbe_bs=""
  while [ -n "$_tbe_raw" ]; do
    _tbe_r=${_tbe_raw#?}; _tbe_c=${_tbe_raw%"$_tbe_r"}
    case $_tbe_c in
    '\')   _tbe_bs="${_tbe_bs}\\"; _tbe_o="${_tbe_o}\\" ;;
    '|')   _tbe_o="${_tbe_o}${_tbe_bs}\\|"; _tbe_bs="" ;;
    "$NL") _tbe_o="${_tbe_o}<br>"; _tbe_bs="" ;;
    "$CR") ;;
    *)     _tbe_o="${_tbe_o}${_tbe_c}"; _tbe_bs="" ;;
    esac
    _tbe_raw=$_tbe_r
  done
  RET=$_tbe_o
}

# ---- Builtin Dispatcher (Batch 3) ----
call_builtin_power() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- ISO-8601 Time ----
  time/format-iso)
    r1 I || return 1
    vget _tfi_n "$_v1"
    time_format_iso_sh "$_tfi_n" || return 1
    mks "$RET"; return 0
    ;;
  time/parse-iso)
    r1 S || return 1
    vget _tpi_s "$_v1"
    time_parse_iso_sh "$_tpi_s" || return 1
    mki "$RET"; return 0
    ;;
  time/now-iso)
    ac 0 0 || return 1
    _tni_s=""
    if command -v date >/dev/null 2>&1; then
      _tni_s=$(date +%s 2>/dev/null || true)
    fi
    if ! is_int "$_tni_s"; then
      rerr "time/now-iso: date +%s unavailable"; return 1
    fi
    time_format_iso_sh "$_tni_s" || return 1
    mks "$RET"; return 0
    ;;
  time/parts)
    r1 I || return 1
    vget _tp_sec "$_v1"
    time_split_utc_sh "$_tp_sec" "time/parts" || return 1
    days_from_civil_sh "$_tf_y" 1 1; _tp_yday=$((_tf_days - RET + 1))
    _tp_wday=$(( ((_tf_days + 4) % 7 + 7) % 7 ))
    mkm; _tp_m=$RET
    mputi "$_tp_m" "year" "$_tf_y"
    mputi "$_tp_m" "month" "$_tf_m"
    mputi "$_tp_m" "day" "$_tf_d"
    mputi "$_tp_m" "hour" "$_tf_hh"
    mputi "$_tp_m" "min" "$_tf_mm"
    mputi "$_tp_m" "sec" "$_tf_ss"
    mputi "$_tp_m" "wday" "$_tp_wday"
    mputi "$_tp_m" "yday" "$_tp_yday"
    RET=$_tp_m; return 0
    ;;
  time/make-utc)
    if [ "$_ac" -ne 3 ] && [ "$_ac" -ne 6 ]; then
      rerr "time/make-utc: expected 3 or 6 args, got $_ac"; return 1
    fi
    lget _tm_v "$_al" 0; rt "$_tm_v" I || return 1; vget _tm_y "$_tm_v"
    lget _tm_v "$_al" 1; rt "$_tm_v" I || return 1; vget _tm_mo "$_tm_v"
    lget _tm_v "$_al" 2; rt "$_tm_v" I || return 1; vget _tm_d "$_tm_v"
    _tm_hh=0; _tm_mi=0; _tm_ss=0
    if [ "$_ac" -eq 6 ]; then
      lget _tm_v "$_al" 3; rt "$_tm_v" I || return 1; vget _tm_hh "$_tm_v"
      lget _tm_v "$_al" 4; rt "$_tm_v" I || return 1; vget _tm_mi "$_tm_v"
      lget _tm_v "$_al" 5; rt "$_tm_v" I || return 1; vget _tm_ss "$_tm_v"
    fi
    if [ "$_tm_y" -lt 1 ] || [ "$_tm_y" -gt 9999 ] || [ "$_tm_mo" -lt 1 ] || [ "$_tm_mo" -gt 12 ]; then
      rerr "time/make-utc: date out of range (0001..9999)"; return 1
    fi
    days_in_month_sh "$_tm_y" "$_tm_mo"
    if [ "$_tm_d" -lt 1 ] || [ "$_tm_d" -gt "$RET" ]; then
      rerr "time/make-utc: day out of range for month"; return 1
    fi
    if [ "$_tm_hh" -lt 0 ] || [ "$_tm_hh" -gt 23 ] || [ "$_tm_mi" -lt 0 ] || [ "$_tm_mi" -gt 59 ] || [ "$_tm_ss" -lt 0 ] || [ "$_tm_ss" -gt 59 ]; then
      rerr "time/make-utc: time component out of range"; return 1
    fi
    days_from_civil_sh "$_tm_y" "$_tm_mo" "$_tm_d"
    mki $((RET * 86400 + _tm_hh * 3600 + _tm_mi * 60 + _tm_ss)); return 0
    ;;
  cron/match?)
    r2 S I || return 1
    vget2 _cm_e "$_v1" _cm_ep "$_v2"
    time_split_utc_sh "$_cm_ep" "cron/match?" || return 1
    _cm_mi=$_tf_mm; _cm_hh=$_tf_hh; _cm_d=$_tf_d; _cm_mo=$_tf_m
    _cm_wd=$(( ((_tf_days + 4) % 7 + 7) % 7 ))
    _cm_rem=$_cm_e; _cm_nf=0
    while [ -n "$_cm_rem" ]; do
      while :; do case $_cm_rem in ' '*|"$TAB"*) _cm_rem=${_cm_rem#?} ;; *) break ;; esac; done
      [ -z "$_cm_rem" ] && break
      _cm_f=${_cm_rem%%[' '"$TAB"]*}
      _cm_rem=${_cm_rem#"$_cm_f"}
      eval "_CMF_${_cm_nf}=\$_cm_f"; _cm_nf=$((_cm_nf + 1))
      [ "$_cm_nf" -gt 5 ] && break
    done
    if [ "$_cm_nf" -ne 5 ]; then rerr "cron/match?: expected 5 fields"; return 1; fi
    cron_field_sh "$_CMF_0" "$_cm_mi" 0 59 0 || return 1; _cm_m0=$_cf_ok
    cron_field_sh "$_CMF_1" "$_cm_hh" 0 23 0 || return 1; _cm_m1=$_cf_ok
    cron_field_sh "$_CMF_2" "$_cm_d"  1 31 0 || return 1; _cm_m2=$_cf_ok; _cm_s2=$_cf_star
    cron_field_sh "$_CMF_3" "$_cm_mo" 1 12 0 || return 1; _cm_m3=$_cf_ok
    cron_field_sh "$_CMF_4" "$_cm_wd" 0 7  1 || return 1; _cm_m4=$_cf_ok; _cm_s4=$_cf_star
    _cm_ok=0
    if [ "$_cm_m0" -eq 1 ] && [ "$_cm_m1" -eq 1 ] && [ "$_cm_m3" -eq 1 ]; then
      if [ "$_cm_s2" -eq 0 ] && [ "$_cm_s4" -eq 0 ]; then
        { [ "$_cm_m2" -eq 1 ] || [ "$_cm_m4" -eq 1 ]; } && _cm_ok=1
      else
        [ "$_cm_m2" -eq 1 ] && [ "$_cm_m4" -eq 1 ] && _cm_ok=1
      fi
    fi
    mk_bool "$_cm_ok"; return 0
    ;;

  # ---- SemVer 2.0.0 ----
  semver/parse)
    r1 S || return 1
    vget _svp_s "$_v1"
    semver_parse_raw_sh "$_svp_s" || return 1
    mkm; _svp_m=$RET
    mputi "$_svp_m" "major" "$SV_MAJ"
    mputi "$_svp_m" "minor" "$SV_MIN"
    mputi "$_svp_m" "patch" "$SV_PAT"
    if [ "$SV_HAS_PRE" -eq 1 ]; then mputs "$_svp_m" "pre" "$SV_PRE"; else mput "$_svp_m" "pre" "$V_NIL"; fi
    if [ "$SV_HAS_BLD" -eq 1 ]; then mputs "$_svp_m" "build" "$SV_BLD"; else mput "$_svp_m" "build" "$V_NIL"; fi
    RET=$_svp_m; return 0
    ;;
  semver/valid?)
    r1 S || return 1
    vget _svv_s "$_v1"
    if semver_parse_raw_sh "$_svv_s"; then RET=$V_TRUE
    else ERR=0; ERR_MSG=""; ERR_TRACE_N=0; RET=$V_FALSE; fi
    return 0
    ;;
  semver/compare)
    r2 S S || return 1
    vget2 _svc_a "$_v1" _svc_b "$_v2"
    semver_parse_raw_sh "$_svc_a" || return 1
    _sc_ma=$SV_MAJ; _sc_na=$SV_MIN; _sc_pa=$SV_PAT; _sc_hpa=$SV_HAS_PRE; _sc_pra=$SV_PRE
    semver_parse_raw_sh "$_svc_b" || return 1
    semver_cmp_vals_sh "$_sc_ma" "$_sc_na" "$_sc_pa" "$_sc_hpa" "$_sc_pra" "$SV_MAJ" "$SV_MIN" "$SV_PAT" "$SV_HAS_PRE" "$SV_PRE"
    mki "$RET"; return 0
    ;;
  semver/satisfies?)
    r2 S S || return 1
    vget2 _svs_v "$_v1" _svs_r "$_v2"
    semver_parse_raw_sh "$_svs_v" || return 1
    _vs_ma=$SV_MAJ; _vs_na=$SV_MIN; _vs_pa=$SV_PAT; _vs_hpa=$SV_HAS_PRE; _vs_pra=$SV_PRE
    _vs_rem=$_svs_r; _vs_any=0
    while :; do
      case $_vs_rem in
      *'||'*) _vs_cl=${_vs_rem%%'||'*}; _vs_rem=${_vs_rem#*'||'}; _vs_more=1 ;;
      *)      _vs_cl=$_vs_rem; _vs_rem=""; _vs_more=0 ;;
      esac
      trim_ht_sh "$_vs_cl"; _vs_cl=$RET
      if [ -z "$_vs_cl" ]; then rerr "semver/satisfies?: empty range clause"; return 1; fi
      _vs_all=1
      while [ -n "$_vs_cl" ]; do
        _vs_tok=${_vs_cl%%[' '"$TAB"]*}
        _vs_cl=${_vs_cl#"$_vs_tok"}
        while :; do case $_vs_cl in ' '*|"$TAB"*) _vs_cl=${_vs_cl#?} ;; *) break ;; esac; done
        if [ "$_vs_tok" = "*" ]; then
          _vs_ok=1
        else
          case $_vs_tok in
          '>='*) _vs_op='>='; _vs_tv=${_vs_tok#'>='} ;;
          '<='*) _vs_op='<='; _vs_tv=${_vs_tok#'<='} ;;
          '!='*) _vs_op='!='; _vs_tv=${_vs_tok#'!='} ;;
          '>'*)  _vs_op='>';  _vs_tv=${_vs_tok#'>'} ;;
          '<'*)  _vs_op='<';  _vs_tv=${_vs_tok#'<'} ;;
          '='*)  _vs_op='=';  _vs_tv=${_vs_tok#'='} ;;
          '^'*)  _vs_op='^';  _vs_tv=${_vs_tok#'^'} ;;
          '~'*)  _vs_op='~';  _vs_tv=${_vs_tok#'~'} ;;
          *)     _vs_op='=';  _vs_tv=$_vs_tok ;;
          esac
          semver_parse_raw_sh "$_vs_tv" || return 1
          semver_cmp_vals_sh "$_vs_ma" "$_vs_na" "$_vs_pa" "$_vs_hpa" "$_vs_pra" "$SV_MAJ" "$SV_MIN" "$SV_PAT" "$SV_HAS_PRE" "$SV_PRE"
          _vs_c=$RET; _vs_ok=0
          case $_vs_op in
          '=')  [ "$_vs_c" -eq 0 ] && _vs_ok=1 ;;
          '!=') [ "$_vs_c" -ne 0 ] && _vs_ok=1 ;;
          '<')  [ "$_vs_c" -lt 0 ] && _vs_ok=1 ;;
          '<=') [ "$_vs_c" -le 0 ] && _vs_ok=1 ;;
          '>')  [ "$_vs_c" -gt 0 ] && _vs_ok=1 ;;
          '>=') [ "$_vs_c" -ge 0 ] && _vs_ok=1 ;;
          '^')
            if [ "$_vs_c" -ge 0 ]; then
              if [ "$SV_MAJ" -gt 0 ]; then [ "$_vs_ma" -eq "$SV_MAJ" ] && _vs_ok=1
              elif [ "$SV_MIN" -gt 0 ]; then [ "$_vs_ma" -eq 0 ] && [ "$_vs_na" -eq "$SV_MIN" ] && _vs_ok=1
              else [ "$_vs_ma" -eq 0 ] && [ "$_vs_na" -eq 0 ] && [ "$_vs_pa" -eq "$SV_PAT" ] && _vs_ok=1
              fi
            fi ;;
          '~')
            [ "$_vs_c" -ge 0 ] && [ "$_vs_ma" -eq "$SV_MAJ" ] && [ "$_vs_na" -eq "$SV_MIN" ] && _vs_ok=1 ;;
          esac
        fi
        [ "$_vs_ok" -eq 0 ] && _vs_all=0
      done
      [ "$_vs_all" -eq 1 ] && _vs_any=1
      [ "$_vs_more" -eq 0 ] && break
    done
    mk_bool "$_vs_any"; return 0
    ;;

  # ---- PRNG & UUID ----
  rand/seed)
    r1 I || return 1
    vget RAND_STATE "$_v1"
    RAND_SEEDED=1
    RET=$V_NIL; return 0
    ;;
  rand/int)
    ac 1 2 || return 1
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" I || return 1
      _ri_lo=0; vget _ri_hi "$_v1"
    else
      get_v12
      rt "$_v1" I || return 1
      rt "$_v2" I || return 1
      vget2 _ri_lo "$_v1" _ri_hi "$_v2"
    fi
    if [ "$_ri_hi" -le "$_ri_lo" ]; then
      rerr "rand/int: hi must be > lo"; return 1
    fi
    _ri_span=$((_ri_hi - _ri_lo))
    if [ "$_ri_span" -le 0 ]; then
      rerr "rand/int: range overflow"; return 1
    fi
    rand_next_sh
    _ri_u63=$((RET & 9223372036854775807))
    mki $((_ri_lo + (_ri_u63 % _ri_span))); return 0
    ;;
  uuid/v4)
    ac 0 0 || return 1
    uuid_v4_sh
    mks "$RET"; return 0
    ;;
  uuid/valid?)
    r1 S || return 1
    vget _uv_s "$_v1"
    _uv_ok=0
    if [ "${#_uv_s}" -eq 36 ]; then
      case $_uv_s in
      *-*-*-*-*)
        _uv_1=${_uv_s%%-*}; _uv_r=${_uv_s#*-}
        _uv_2=${_uv_r%%-*}; _uv_r=${_uv_r#*-}
        _uv_3=${_uv_r%%-*}; _uv_r=${_uv_r#*-}
        _uv_4=${_uv_r%%-*}; _uv_5=${_uv_r#*-}
        if [ "${#_uv_1}" -eq 8 ] && [ "${#_uv_2}" -eq 4 ] && [ "${#_uv_3}" -eq 4 ] && [ "${#_uv_4}" -eq 4 ] && [ "${#_uv_5}" -eq 12 ]; then
          case "${_uv_1}${_uv_2}${_uv_3}${_uv_4}${_uv_5}" in *[!0-9a-fA-F]*) ;; *) _uv_ok=1 ;; esac
        fi ;;
      esac
    fi
    mk_bool "$_uv_ok"; return 0
    ;;

  # ---- Text, Table, List & Map Power Tools ----
  str/indent)
    r2 S S || return 1
    vget2 _sin_s "$_v1" _sin_p "$_v2"
    str_indent_sh "$_sin_s" "$_sin_p"
    mks "$RET"; return 0
    ;;
  str/dedent)
    r1 S || return 1
    vget _sde_s "$_v1"
    str_dedent_sh "$_sde_s"
    mks "$RET"; return 0
    ;;
  str/wrap)
    r2 S I || return 1
    vget2 _swr_s "$_v1" _swr_w "$_v2"
    str_wrap_sh "$_swr_s" "$_swr_w" || return 1
    mks "$RET"; return 0
    ;;
  table/format)
    r2 L L || return 1
    eval "_tf_nc=\$VL_$_v1; _tf_nr=\$VL_$_v2"
    if [ "$_tf_nc" -eq 0 ]; then mks ""; return 0; fi
    _tf_c=0
    while [ "$_tf_c" -lt "$_tf_nc" ]; do
      lget _tf_hv "$_v1" "$_tf_c"
      v2s "$_tf_hv" 0 || return 1
      tb_esc_sh "$RET"; _tf_hs=$RET
      eval "TBH_${_tf_c}=\$_tf_hs"
      ansi_width_sh "$_tf_hs"; _tf_wl=$RET
      eval "TBHW_${_tf_c}=\$_tf_wl"
      [ "$_tf_wl" -lt 3 ] && _tf_wl=3
      eval "TBW_${_tf_c}=\$_tf_wl"
      _tf_c=$((_tf_c + 1))
    done
    _tf_r=0
    while [ "$_tf_r" -lt "$_tf_nr" ]; do
      lget _tf_row "$_v2" "$_tf_r"
      req_t "table/format row" "$_tf_row" "L" || return 1
      llen _tf_rlen "$_tf_row"
      _tf_c=0
      while [ "$_tf_c" -lt "$_tf_nc" ]; do
        if [ "$_tf_c" -lt "$_tf_rlen" ]; then
          lget _tf_cv "$_tf_row" "$_tf_c"
          v2s "$_tf_cv" 0 || return 1
          tb_esc_sh "$RET"; _tf_cs=$RET
        else
          _tf_cs=""
        fi
        eval "TBC_${_tf_r}_${_tf_c}=\$_tf_cs"
        ansi_width_sh "$_tf_cs"; _tf_cl=$RET
        eval "TBCW_${_tf_r}_${_tf_c}=\$_tf_cl"
        eval "_tf_cw=\$TBW_${_tf_c}"
        if [ "$_tf_cl" -gt "$_tf_cw" ]; then eval "TBW_${_tf_c}=\$_tf_cl"; fi
        _tf_c=$((_tf_c + 1))
      done
      _tf_r=$((_tf_r + 1))
    done
    # Build header, separator, and data lines
    _tf_hline="|"; _tf_sline="|"
    _tf_c=0
    while [ "$_tf_c" -lt "$_tf_nc" ]; do
      eval "_tf_hs=\$TBH_${_tf_c}; _tf_hw=\$TBHW_${_tf_c}; _tf_cw=\$TBW_${_tf_c}"
      _tf_pad=""
      _tf_need=$((_tf_cw - _tf_hw))
      while [ "$_tf_need" -gt 0 ]; do _tf_pad="${_tf_pad} "; _tf_need=$((_tf_need - 1)); done
      _tf_dash=""
      _tf_dn=$_tf_cw
      while [ "$_tf_dn" -gt 0 ]; do _tf_dash="${_tf_dash}-"; _tf_dn=$((_tf_dn - 1)); done
      _tf_hline="${_tf_hline} ${_tf_hs}${_tf_pad} |"
      _tf_sline="${_tf_sline} ${_tf_dash} |"
      _tf_c=$((_tf_c + 1))
    done
    _tf_out="${_tf_hline}${NL}${_tf_sline}"
    _tf_r=0
    while [ "$_tf_r" -lt "$_tf_nr" ]; do
      _tf_rline="|"
      _tf_c=0
      while [ "$_tf_c" -lt "$_tf_nc" ]; do
        eval "_tf_cs=\$TBC_${_tf_r}_${_tf_c}; _tf_cl=\$TBCW_${_tf_r}_${_tf_c}; _tf_cw=\$TBW_${_tf_c}"
        _tf_pad=""
        _tf_need=$((_tf_cw - _tf_cl))
        while [ "$_tf_need" -gt 0 ]; do _tf_pad="${_tf_pad} "; _tf_need=$((_tf_need - 1)); done
        _tf_rline="${_tf_rline} ${_tf_cs}${_tf_pad} |"
        _tf_c=$((_tf_c + 1))
      done
      _tf_out="${_tf_out}${NL}${_tf_rline}"
      _tf_r=$((_tf_r + 1))
    done
    mks "$_tf_out"; return 0
    ;;
  list/slice)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" L || return 1
    rt "$_v2" I || return 1
    eval "_ls_n=\$VL_$_v1; _ls_a=\$VV_$_v2"
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" I || return 1
      vget _ls_b "$_v3"
    else
      _ls_b=$_ls_n
    fi
    [ "$_ls_a" -lt 0 ] && _ls_a=$((_ls_n + _ls_a))
    [ "$_ls_b" -lt 0 ] && _ls_b=$((_ls_n + _ls_b))
    [ "$_ls_a" -lt 0 ] && _ls_a=0
    [ "$_ls_b" -gt "$_ls_n" ] && _ls_b=$_ls_n
    mkl; _ls_out=$RET
    _ls_i=$_ls_a
    while [ "$_ls_i" -lt "$_ls_b" ]; do
      lget _ls_el "$_v1" "$_ls_i"
      lpush "$_ls_out" "$_ls_el"
      _ls_i=$((_ls_i + 1))
    done
    RET=$_ls_out; return 0
    ;;
  list/frequencies)
    r1 L || return 1
    llen _lf_n "$_v1"
    mkm; _lf_m=$RET
    _lf_i=0
    while [ "$_lf_i" -lt "$_lf_n" ]; do
      lget _lf_el "$_v1" "$_lf_i"
      v2s "$_lf_el" 0 || return 1
      _lf_k=$RET
      if mget "$_lf_m" "$_lf_k"; then
        vget _lf_cnt "$RET"
        mki $((_lf_cnt + 1))
      else
        mki 1
      fi
      mput "$_lf_m" "$_lf_k" "$RET"
      _lf_i=$((_lf_i + 1))
    done
    RET=$_lf_m; return 0
    ;;
  list/min-by|list/max-by)
    req2_fl_sh "$_bn" || return 1
    llen _lm_n "$_xs"
    if [ "$_lm_n" -eq 0 ]; then RET=$V_NIL; return 0; fi
    push_sp
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_env=\$_benv; F${SP}_n=\$_lm_n; F${SP}_i=0; F${SP}_has=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      _kval=$RET
      eval "_has=\$F${SP}_has"
      if [ "$_has" -eq 0 ]; then
        eval "_cel=\$F${SP}_el"
        eval "F${SP}_best=\$_cel; F${SP}_bk=\$_kval; F${SP}_has=1"
      else
        eval "_bk=\$F${SP}_bk; _cbn=\$F${SP}_bn"
        eval "_t1=\$VT_$_kval; _t2=\$VT_$_bk"
        if [ "$_t1" = "I" ] && [ "$_t2" = "I" ]; then
          vget2 _n1 "$_kval" _n2 "$_bk"
          if [ "$_n1" -lt "$_n2" ]; then _lcmp=-1; elif [ "$_n1" -gt "$_n2" ]; then _lcmp=1; else _lcmp=0; fi
        elif [ "$_t1" = "S" ] && [ "$_t2" = "S" ]; then
          vget2 _s1 "$_kval" _s2 "$_bk"
          str_cmp "$_s1" "$_s2"; _lcmp=$RET
        else
          type_name_of_tag "$_t1"; _tn1=$RET
          type_name_of_tag "$_t2"; _tn2=$RET
          rerr "$_cbn: cannot compare $_tn1 and $_tn2 (expected two ints or two strs)"
          pop_sp; return 1
        fi
        _take=0
        if [ "$_cbn" = "list/min-by" ]; then
          [ "$_lcmp" -lt 0 ] && _take=1
        else
          [ "$_lcmp" -gt 0 ] && _take=1
        fi
        if [ "$_take" -eq 1 ]; then
          eval "_cel=\$F${SP}_el"
          eval "F${SP}_best=\$_cel; F${SP}_bk=\$_kval"
        fi
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_best"
    pop_sp; return 0
    ;;
  map/invert)
    r1 M || return 1
    eval "_mi_n=\$VM_$_v1"
    mkm; _mi_out=$RET
    _mi_idx=0
    while [ "$_mi_idx" -lt "$_mi_n" ]; do
      eval "_mi_k=\$VMK_${_v1}_${_mi_idx}; _mi_v=\$VMV_${_v1}_${_mi_idx}"
      v2s "$_mi_v" 0 || return 1
      _mi_nk=$RET
      mputs "$_mi_out" "$_mi_nk" "$_mi_k"
      _mi_idx=$((_mi_idx + 1))
    done
    RET=$_mi_out; return 0
    ;;

  # ---- FS Walk, Glob, Copy ----
  fs/walk)
    ac 1 2 || return 1
    req_cap "fs-read" || return 1
    req_cap "fs-rich" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _fwa_d "$_v1"
    req_fsr "$_fwa_d" 1 || return 1
    if [ -z "$_fwa_d" ] || [ ! -d "$_fwa_d" ] || [ ! -r "$_fwa_d" ]; then
      rerr "fs/walk: cannot walk '$_fwa_d'"; return 1
    fi
    while [ "${#_fwa_d}" -gt 1 ]; do
      case $_fwa_d in */) _fwa_d=${_fwa_d%/} ;; *) break ;; esac
    done
    _fwa_max=-1; _fwa_fo=0; _fwa_pat=""
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" M || return 1
      if mget "$_v2" "max_depth"; then
        req_t "fs/walk max_depth" "$RET" "I" || return 1
        vget _fwa_max "$RET"
        if [ "$_fwa_max" -lt 0 ]; then rerr "fs/walk: max_depth must be >= 0"; return 1; fi
      fi
      if mget "$_v2" "files_only"; then
        is_truthy "$RET" && _fwa_fo=1
      fi
      if mget "$_v2" "glob"; then
        req_t "fs/walk glob" "$RET" "S" || return 1
        vget _fwa_pat "$RET"
      fi
    fi
    mkl; _fwa_out=$RET
    fs_walk_rec_sh "$_fwa_d" "" 0 "$_fwa_max" "$_fwa_fo" "$_fwa_pat" "$_fwa_out"
    RET=$_fwa_out; return 0
    ;;
  fs/glob)
    ac 1 2 || return 1
    req_cap "fs-read" || return 1
    req_cap "fs-rich" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _fg_pat "$_v1"
    _fg_dir="."
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" S || return 1
      vget _fg_dir "$_v2"
    fi
    req_fsr "$_fg_dir" 1 || return 1
    if [ -z "$_fg_dir" ] || [ ! -d "$_fg_dir" ] || [ ! -r "$_fg_dir" ]; then
      rerr "fs/glob: cannot read dir '$_fg_dir'"; return 1
    fi
    while [ "${#_fg_dir}" -gt 1 ]; do
      case $_fg_dir in */) _fg_dir=${_fg_dir%/} ;; *) break ;; esac
    done
    mkl; _fg_out=$RET
    fs_walk_rec_sh "$_fg_dir" "" 0 -1 0 "$_fg_pat" "$_fg_out"
    RET=$_fg_out; return 0
    ;;
  fs/copy)
    ac 2 2 || return 1
    req_cap "fs-read" || return 1
    req_cap "fs-write" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _fc_s "$_v1" _fc_d "$_v2"
    req_fsr "$_fc_s" 1 || return 1
    req_fsr "$_fc_d" 1 || return 1
    if [ -z "$_fc_s" ] || [ ! -e "$_fc_s" ] || [ -d "$_fc_s" ]; then
      rerr "fs/copy: cannot read source '$_fc_s'"; return 1
    fi
    if [ -z "$_fc_d" ] || [ -d "$_fc_d" ]; then
      rerr "fs/copy: invalid destination '$_fc_d'"; return 1
    fi
    if [ "$_fc_s" = "$_fc_d" ] || [ "$_fc_s" -ef "$_fc_d" ] 2>/dev/null; then
      rerr "fs/copy: source and destination are the same file"; return 1
    fi
    if [ ! -r "$_fc_s" ]; then
      rerr "fs/copy: cannot read source '$_fc_s'"; return 1
    fi
    if [ -L "$_fc_d" ] && [ ! -e "$_fc_d" ] && command -v cat >/dev/null 2>&1; then
      # Some versions of `cp` refuse a link to a missing file
      if ! (cat < "$_fc_s" > "$_fc_d") 2>/dev/null; then
        rerr "fs/copy: failed '$_fc_s' -> '$_fc_d'"; return 1
      fi
    elif command -v cp >/dev/null 2>&1; then
      if ! cp -- "$_fc_s" "$_fc_d" 2>/dev/null; then
        rerr "fs/copy: failed '$_fc_s' -> '$_fc_d'"; return 1
      fi
    elif command -v cat >/dev/null 2>&1; then
      if ! (cat < "$_fc_s" > "$_fc_d") 2>/dev/null; then
        rerr "fs/copy: failed '$_fc_s' -> '$_fc_d'"; return 1
      fi
    else
      rerr "fs/copy: copy tools unavailable (need cp or cat)"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  # ---- Standalone Bundler ----
  self/bundle)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _sbu_s "$_v1" _sbu_o "$_v2"
    _sbu_tgt=""; _sbu_halw=0; _sbu_alw=""; _sbu_dny=""; _sbu_md=0; _sbu_fsr=""; _sbu_am=0
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" M || return 1
      if mget "$_v3" "target"; then
        req_t "self/bundle target" "$RET" "S" || return 1
        vget _sbu_tgt "$RET"
      fi
      if mget "$_v3" "allow"; then
        req_t "self/bundle allow" "$RET" "S" || return 1
        vget _sbu_alw "$RET"; _sbu_halw=1
      fi
      if mget "$_v3" "deny"; then
        req_t "self/bundle deny" "$RET" "S" || return 1
        vget _sbu_dny "$RET"
      fi
      if mget "$_v3" "fs_root"; then
        req_t "self/bundle fs_root" "$RET" "S" || return 1
        vget _sbu_fsr "$RET"
      fi
      if mget "$_v3" "md"; then
        is_truthy "$RET" && _sbu_md=1
      fi
      if mget "$_v3" "assets"; then
        req_t "self/bundle assets" "$RET" "M" || return 1
        _sbu_am=$RET
      fi
    fi
    do_self_bundle_sh "$_sbu_s" "$_sbu_o" "$_sbu_tgt" "$_sbu_halw" "$_sbu_alw" "$_sbu_dny" "$_sbu_md" "$_sbu_fsr" "$_sbu_am"
    return $?
    ;;

  *)
    return 127
    ;;
  esac
}
