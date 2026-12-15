# @doc-module S-Expression Lexer & Parser
# @doc-desc Pure POSIX sh recursive-descent lexer and parser supporting S-expressions, ';' comments, shebangs, string escapes, quote/quasiquote/unquote/unquote-splicing, and Markdown fenced block extraction.
# @doc-c-peer src/c/00_core.c
# ---- Lexer & Recursive-Descent S-Expression Parser (pure POSIX sh) ---------
LEX_SRC=""
LEX_LINE=1
LEX_CI=0
LEX_CN=0
LEX_P512=""
LEX_HAS_SUBSTR=-1
PARSE_DEPTH=0
TOK_KIND=""
TOK_VAL=""
TOK_LINE=1

lex_init_chunker() {
  if [ "$LEX_HAS_SUBSTR" -lt 0 ]; then
    if (eval '_t="abcd"; [ "${_t:1:2}" = "bc" ]') 2>/dev/null; then
      LEX_HAS_SUBSTR=1
    else
      LEX_HAS_SUBSTR=0
      LEX_P512="?"
      for _lp_i in 1 2 3 4 5 6 7 8 9; do LEX_P512="${LEX_P512}${LEX_P512}"; done
    fi
  fi
}

lex_refill() {
  while [ "$LEX_CI" -lt "$LEX_CN" ] && [ "${#LEX_SRC}" -lt 256 ]; do
    eval "_lc=\$LEX_C_${LEX_CI}; unset LEX_C_${LEX_CI}"
    LEX_SRC="${LEX_SRC}${_lc}"
    LEX_CI=$((LEX_CI + 1))
  done
}

lex_chunk_line() {
  # Append line $1 (which is > 512 chars) into LEX_C_* in 512-char pieces
  _lcl=$1
  if [ "$LEX_HAS_SUBSTR" -eq 1 ]; then
    _lcl_off=0; _lcl_tot=${#_lcl}
    while [ "$_lcl_off" -lt "$_lcl_tot" ]; do
      eval "LEX_C_${LEX_CN}=\${_lcl:${_lcl_off}:512}"
      LEX_CN=$((LEX_CN + 1))
      _lcl_off=$((_lcl_off + 512))
    done
  else
    while [ -n "$_lcl" ]; do
      _lcl_r=${_lcl#$LEX_P512}
      if [ "${#_lcl_r}" -eq "${#_lcl}" ]; then
        eval "LEX_C_${LEX_CN}=\$_lcl"
        LEX_CN=$((LEX_CN + 1))
        _lcl=""
      else
        _lcl_c=${_lcl%"$_lcl_r"}
        eval "LEX_C_${LEX_CN}=\$_lcl_c"
        LEX_CN=$((LEX_CN + 1))
        _lcl=$_lcl_r
      fi
    done
  fi
}

lex_hex_val() {
  case $1 in
  [0-9]) RET=$1; return 0 ;;
  a|A) RET=10; return 0 ;;
  b|B) RET=11; return 0 ;;
  c|C) RET=12; return 0 ;;
  d|D) RET=13; return 0 ;;
  e|E) RET=14; return 0 ;;
  f|F) RET=15; return 0 ;;
  *) return 1 ;;
  esac
}

lex_byte_char() {
  _lbc_v=$1
  _lbc_0=$((_lbc_v / 64))
  _lbc_1=$(( (_lbc_v / 8) % 8 ))
  _lbc_2=$((_lbc_v % 8))
  _lbc_s=$(printf "\\${_lbc_0}${_lbc_1}${_lbc_2}x")
  RET=${_lbc_s%x}
}

parse_hex_lit_sh() {
  # parse_hex_lit_sh <tok> -> returns 0 (RET=int), 2 (hex-shaped overflow), 1 (not hex)
  _ph_s=$1; _ph_neg=0
  case $_ph_s in -*) _ph_neg=1; _ph_s=${_ph_s#-} ;; esac
  case $_ph_s in
  0x*|0X*) _ph_h=${_ph_s#??} ;;
  *) return 1 ;;
  esac
  [ -z "$_ph_h" ] && return 1
  case $_ph_h in *[!0-9a-fA-F]*) return 1 ;; esac
  if [ "$_ph_neg" -eq 1 ]; then _ph_lim=$((-9223372036854775807 - 1)); else _ph_lim=-9223372036854775807; fi
  _ph_acc=0; _ph_rem=$_ph_h
  while [ -n "$_ph_rem" ]; do
    _ph_nx=${_ph_rem#?}; _ph_ch=${_ph_rem%"$_ph_nx"}; _ph_rem=$_ph_nx
    lex_hex_val "$_ph_ch"; _ph_d=$RET
    if [ "$_ph_acc" -lt $(( (_ph_lim + _ph_d) / 16 )) ]; then return 2; fi
    _ph_acc=$((_ph_acc * 16 - _ph_d))
  done
  if [ "$_ph_neg" -eq 1 ]; then RET=$_ph_acc; else RET=$((-_ph_acc)); fi
  return 0
}

lex_count_nl() {
  _lcn=$1
  while :; do
    case $_lcn in
    *"$NL"*)
      LEX_LINE=$((LEX_LINE + 1))
      _lcn=${_lcn#*"$NL"}
      ;;
    *) break ;;
    esac
  done
}

lex_next() {
  while :; do
    [ "$LEX_CI" -lt "$LEX_CN" ] && [ "${#LEX_SRC}" -lt 256 ] && lex_refill
    [ -z "$LEX_SRC" ] && break
    _lws=${LEX_SRC%%[!"$WS"]*}
    if [ -n "$_lws" ]; then
      lex_count_nl "$_lws"
      LEX_SRC=${LEX_SRC#"$_lws"}
      [ -z "$LEX_SRC" ] && continue
    fi
    case $LEX_SRC in
    ';'*)
      while :; do
        case $LEX_SRC in
        *"$NL"*)
          LEX_SRC=${LEX_SRC#*"$NL"}
          LEX_LINE=$((LEX_LINE + 1))
          break
          ;;
        *)
          LEX_SRC=""
          if [ "$LEX_CI" -lt "$LEX_CN" ]; then
            lex_refill
          else
            break
          fi
          ;;
        esac
      done
      ;;
    *) break ;;
    esac
  done

  [ "$LEX_CI" -lt "$LEX_CN" ] && [ "${#LEX_SRC}" -lt 256 ] && lex_refill
  TOK_LINE=$LEX_LINE
  if [ -z "$LEX_SRC" ]; then
    TOK_KIND="EOF"
    TOK_VAL=""
    return 0
  fi

  case $LEX_SRC in
  '('*)
    LEX_SRC=${LEX_SRC#?}
    TOK_KIND="LPAREN"
    TOK_VAL="("
    return 0
    ;;
  ')'*)
    LEX_SRC=${LEX_SRC#?}
    TOK_KIND="RPAREN"
    TOK_VAL=")"
    return 0
    ;;
  "'"*)
    LEX_SRC=${LEX_SRC#?}
    TOK_KIND="QUOTE"
    TOK_VAL="'"
    return 0
    ;;
  "$BKT"*)
    LEX_SRC=${LEX_SRC#?}
    TOK_KIND="QUASIQUOTE"
    TOK_VAL=$BKT
    return 0
    ;;
  ',@'*)
    LEX_SRC=${LEX_SRC#??}
    TOK_KIND="UNQUOTE_SPLICE"
    TOK_VAL=",@"
    return 0
    ;;
  ','*)
    LEX_SRC=${LEX_SRC#?}
    TOK_KIND="UNQUOTE"
    TOK_VAL=","
    return 0
    ;;
  '"'*)
    _lstart=$LEX_LINE
    LEX_SRC=${LEX_SRC#?}
    _lstr=""
    while :; do
      [ "$LEX_CI" -lt "$LEX_CN" ] && [ "${#LEX_SRC}" -lt 16 ] && lex_refill
      if [ -z "$LEX_SRC" ]; then
        rerr "parse error (line $_lstart): unterminated string literal"
        TOK_KIND="ERR"
        return 1
      fi
      _lchunk=${LEX_SRC%%[\"\\]*}
      if [ -n "$_lchunk" ]; then
        lex_count_nl "$_lchunk"
        _lstr="${_lstr}${_lchunk}"
        LEX_SRC=${LEX_SRC#"$_lchunk"}
      fi
      [ "$LEX_CI" -lt "$LEX_CN" ] && [ "${#LEX_SRC}" -lt 16 ] && lex_refill
      if [ -z "$LEX_SRC" ]; then
        rerr "parse error (line $_lstart): unterminated string literal"
        TOK_KIND="ERR"
        return 1
      fi
      case $LEX_SRC in
      '"'*)
        LEX_SRC=${LEX_SRC#?}
        TOK_KIND="STR"
        TOK_VAL=$_lstr
        return 0
        ;;
      '\'*)
        LEX_SRC=${LEX_SRC#?}
        if [ -z "$LEX_SRC" ]; then
          rerr "parse error (line $_lstart): unterminated escape in string"
          TOK_KIND="ERR"
          return 1
        fi
        _lrest=${LEX_SRC#?}
        _lch=${LEX_SRC%"$_lrest"}
        LEX_SRC=$_lrest
        case $_lch in
        n) _lstr="${_lstr}${NL}" ;;
        t) _lstr="${_lstr}${TAB}" ;;
        r) _lstr="${_lstr}${CR}" ;;
        '"') _lstr="${_lstr}\"" ;;
        '\') _lstr="${_lstr}\\" ;;
        x)
          if [ "${#LEX_SRC}" -lt 2 ]; then
            rerr "parse error (line $_lstart): invalid \\x escape in string"; TOK_KIND="ERR"; return 1
          fi
          _lx_r1=${LEX_SRC#?}; _lx_c1=${LEX_SRC%"$_lx_r1"}
          _lx_r2=${_lx_r1#?}; _lx_c2=${_lx_r1%"$_lx_r2"}
          if ! lex_hex_val "$_lx_c1"; then
            rerr "parse error (line $_lstart): invalid \\x escape in string"; TOK_KIND="ERR"; return 1
          fi
          _lx_h1=$RET
          if ! lex_hex_val "$_lx_c2"; then
            rerr "parse error (line $_lstart): invalid \\x escape in string"; TOK_KIND="ERR"; return 1
          fi
          _lx_bv=$((_lx_h1 * 16 + RET))
          if [ "$_lx_bv" -eq 0 ]; then
            rerr "parse error (line $_lstart): NUL byte (\\x00) not allowed in string"; TOK_KIND="ERR"; return 1
          fi
          LEX_SRC=$_lx_r2
          lex_byte_char "$_lx_bv"
          _lstr="${_lstr}${RET}"
          ;;
        u)
          if [ "${#LEX_SRC}" -lt 4 ]; then
            rerr "parse error (line $_lstart): invalid \\u escape in string"; TOK_KIND="ERR"; return 1
          fi
          _lu_cp=0; _lu_i=0; _lu_rem=$LEX_SRC
          while [ "$_lu_i" -lt 4 ]; do
            _lu_nx=${_lu_rem#?}; _lu_ch=${_lu_rem%"$_lu_nx"}; _lu_rem=$_lu_nx
            if ! lex_hex_val "$_lu_ch"; then
              rerr "parse error (line $_lstart): invalid \\u escape in string"; TOK_KIND="ERR"; return 1
            fi
            _lu_cp=$((_lu_cp * 16 + RET))
            _lu_i=$((_lu_i + 1))
          done
          if [ "$_lu_cp" -eq 0 ]; then
            rerr "parse error (line $_lstart): NUL byte (\\u0000) not allowed in string"; TOK_KIND="ERR"; return 1
          fi
          if [ "$_lu_cp" -ge 55296 ] && [ "$_lu_cp" -le 57343 ]; then
            rerr "parse error (line $_lstart): invalid surrogate \\u escape in string"; TOK_KIND="ERR"; return 1
          fi
          LEX_SRC=$_lu_rem
          if [ "$_lu_cp" -lt 128 ]; then
            lex_byte_char "$_lu_cp"; _lstr="${_lstr}${RET}"
          elif [ "$_lu_cp" -lt 2048 ]; then
            lex_byte_char $((192 + _lu_cp / 64)); _lstr="${_lstr}${RET}"
            lex_byte_char $((128 + _lu_cp % 64)); _lstr="${_lstr}${RET}"
          else
            lex_byte_char $((224 + _lu_cp / 4096)); _lstr="${_lstr}${RET}"
            lex_byte_char $((128 + (_lu_cp / 64) % 64)); _lstr="${_lstr}${RET}"
            lex_byte_char $((128 + _lu_cp % 64)); _lstr="${_lstr}${RET}"
          fi
          ;;
        "$NL")
          LEX_LINE=$((LEX_LINE + 1))
          rerr "parse error (line $_lstart): unknown escape in string"; TOK_KIND="ERR"; return 1
          ;;
        *)
          rerr "parse error (line $_lstart): unknown escape '\\${_lch}' in string"; TOK_KIND="ERR"; return 1
          ;;
        esac
        ;;
      esac
    done
    ;;
  *)
    _ltok=""
    while :; do
      _lp=${LEX_SRC%%["$WS()\"';,$BKT"]*}
      _ltok="${_ltok}${_lp}"
      LEX_SRC=${LEX_SRC#"$_lp"}
      if [ -z "$LEX_SRC" ] && [ "$LEX_CI" -lt "$LEX_CN" ]; then
        lex_refill
      else
        break
      fi
    done
    TOK_KIND="ATOM"
    TOK_VAL=$_ltok
    return 0
    ;;
  esac
}

parse_expr() {
  # Assumes TOK_KIND / TOK_VAL already holds current token; consumes it.
  # Returns AST value ID in RET.
  case $TOK_KIND in
  EOF)
    rerr "parse error (line $TOK_LINE): unexpected EOF"
    return 1
    ;;
  RPAREN)
    rerr "parse error (line $TOK_LINE): unexpected ')'"
    return 1
    ;;
  STR)
    mks "$TOK_VAL"
    eval "VLN_$RET=\$TOK_LINE"
    return 0
    ;;
  ATOM)
    case $TOK_VAL in
    nil)   RET=$V_NIL; return 0 ;;
    true)  RET=$V_TRUE; return 0 ;;
    false) RET=$V_FALSE; return 0 ;;
    *)
      case $TOK_VAL in
      [0-9]*|-[0-9]*)
        if is_int "$TOK_VAL"; then
          mki "$TOK_VAL"
          eval "VLN_$RET=\$TOK_LINE"
        else
          parse_hex_lit_sh "$TOK_VAL"
          _ph_rc=$?
          if [ "$_ph_rc" -eq 0 ]; then
            mki "$RET"
            eval "VLN_$RET=\$TOK_LINE"
          elif [ "$_ph_rc" -eq 2 ]; then
            rerr "parse error (line $TOK_LINE): integer literal overflow: $TOK_VAL"; return 1
          else
            _id=${TOK_VAL#-}
            case $_id in
            *[!0-9]*) mk_sym "$TOK_VAL"; eval "VLN_$RET=\$TOK_LINE" ;;
            *) rerr "parse error (line $TOK_LINE): integer literal overflow: $TOK_VAL"; return 1 ;;
            esac
          fi
        fi
        ;;
      *)
        mk_sym "$TOK_VAL"
        eval "VLN_$RET=\$TOK_LINE"
        ;;
      esac
      return 0
      ;;
    esac
    ;;
  QUOTE|QUASIQUOTE|UNQUOTE|UNQUOTE_SPLICE)
    if [ "$PARSE_DEPTH" -ge 256 ]; then
      rerr "parse error (line $TOK_LINE): maximum nesting depth exceeded"
      return 1
    fi
    case $TOK_KIND in
    QUOTE)          _qsym="quote" ;;
    QUASIQUOTE)     _qsym="quasiquote" ;;
    UNQUOTE)        _qsym="unquote" ;;
    UNQUOTE_SPLICE) _qsym="unquote-splicing" ;;
    esac
    PARSE_DEPTH=$((PARSE_DEPTH + 1))
    push_sp
    eval "F${SP}_qsym=\$_qsym; F${SP}_qln=\$TOK_LINE"
    lex_next || { pop_sp; PARSE_DEPTH=$((PARSE_DEPTH - 1)); return 1; }
    parse_expr || { pop_sp; PARSE_DEPTH=$((PARSE_DEPTH - 1)); return 1; }
    eval "F${SP}_qval=\$RET"
    mkl
    _qlid=$RET
    eval "_qs=\$F${SP}_qsym; _qln=\$F${SP}_qln"
    eval "VLN_${_qlid}=\$_qln"
    mk_sym "$_qs"
    eval "VLN_$RET=\$_qln"
    lpush "$_qlid" "$RET"
    eval "_qv=\$F${SP}_qval"
    lpush "$_qlid" "$_qv"
    RET=$_qlid
    pop_sp
    PARSE_DEPTH=$((PARSE_DEPTH - 1))
    return 0
    ;;
  LPAREN)
    if [ "$PARSE_DEPTH" -ge 256 ]; then
      rerr "parse error (line $TOK_LINE): maximum nesting depth exceeded"
      return 1
    fi
    PARSE_DEPTH=$((PARSE_DEPTH + 1))
    push_sp
    mkl
    eval "F${SP}_lid=\$RET; F${SP}_ln=\$TOK_LINE; VLN_$RET=\$TOK_LINE"
    while :; do
      lex_next || { pop_sp; PARSE_DEPTH=$((PARSE_DEPTH - 1)); return 1; }
      if [ "$TOK_KIND" = "RPAREN" ]; then
        eval "RET=\$F${SP}_lid"
        pop_sp
        PARSE_DEPTH=$((PARSE_DEPTH - 1))
        return 0
      fi
      if [ "$TOK_KIND" = "EOF" ]; then
        eval "_pln=\$F${SP}_ln"
        rerr "parse error (line $_pln): unclosed '('"
        pop_sp
        PARSE_DEPTH=$((PARSE_DEPTH - 1))
        return 1
      fi
      parse_expr || { pop_sp; PARSE_DEPTH=$((PARSE_DEPTH - 1)); return 1; }
      eval "_plid=\$F${SP}_lid"
      lpush "$_plid" "$RET"
    done
    ;;
  *)
    rerr "parse error (line $TOK_LINE): unexpected token"
    return 1
    ;;
  esac
}

parse_program() {
  # parse_program <source_str> -> RET = list of AST forms
  LEX_LINE=1
  LEX_CI=0
  LEX_CN=0
  PARSE_DEPTH=0
  _pp_len=${#1}
  if [ "$_pp_len" -le 512 ]; then
    LEX_SRC=$1
  else
    lex_init_chunker
    _pp_buf=""; _pp_first=1
    while IFS= read -r _pp_line; do
      if [ "$_pp_first" -eq 1 ]; then
        _pp_first=0
        _pp_seg=$_pp_line
      else
        _pp_seg="${NL}${_pp_line}"
      fi
      if [ "${#_pp_seg}" -gt 512 ]; then
        if [ -n "$_pp_buf" ]; then
          eval "LEX_C_${LEX_CN}=\$_pp_buf"
          LEX_CN=$((LEX_CN + 1)); _pp_buf=""
        fi
        lex_chunk_line "$_pp_seg"
      else
        _pp_buf="${_pp_buf}${_pp_seg}"
        if [ "${#_pp_buf}" -ge 512 ]; then
          eval "LEX_C_${LEX_CN}=\$_pp_buf"
          LEX_CN=$((LEX_CN + 1)); _pp_buf=""
        fi
      fi
    done <<__SHIMU_LEX_CHUNK_EOF__
$1
__SHIMU_LEX_CHUNK_EOF__
    if [ -n "$_pp_buf" ]; then
      eval "LEX_C_${LEX_CN}=\$_pp_buf"
      LEX_CN=$((LEX_CN + 1)); _pp_buf=""
    fi
    LEX_SRC=""
    lex_refill
  fi
  # Skip leading shebang line (#!...) so executable shimu scripts work natively
  case $LEX_SRC in
  '#!'*)
    while :; do
      case $LEX_SRC in
      *"$NL"*)
        LEX_SRC=${LEX_SRC#*"$NL"}
        LEX_LINE=2
        break
        ;;
      *)
        LEX_SRC=""
        if [ "$LEX_CI" -lt "$LEX_CN" ]; then lex_refill; else break; fi
        ;;
      esac
    done
    ;;
  esac
  push_sp
  mkl
  eval "F${SP}_prog=\$RET"
  while :; do
    lex_next || { LEX_CI=0; LEX_CN=0; pop_sp; return 1; }
    [ "$TOK_KIND" = "EOF" ] && break
    parse_expr || { LEX_CI=0; LEX_CN=0; pop_sp; return 1; }
    eval "_pl=\$F${SP}_prog"
    lpush "$_pl" "$RET"
  done
  LEX_CI=0; LEX_CN=0
  eval "RET=\$F${SP}_prog"
  pop_sp
  return 0
}
