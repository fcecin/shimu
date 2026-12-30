# @doc-module Pure-Core RFC 8259 JSON Parser
# @doc-desc Zero-dependency POSIX sh RFC 8259 JSON parser with 256-level nesting guard, strict validation, UTF-16 surrogate pair decoding, and O(N) string unescaping.
# @doc-c-peer src/c/05_json.c
# ---- Pure-Core JSON Parser (zero external tools, POSIX sh) -----------------
JSON_SRC=""
JSON_DEPTH=0
JSON_BAD_UTF8=0

json_skip_ws() {
  JSON_SRC=${JSON_SRC#"${JSON_SRC%%[!"$WS"]*}"}
}

json_cp_to_utf8() {
  # json_cp_to_utf8 <codepoint_int> -> RET (UTF-8 string)
  _cp=$1
  if [ "$_cp" -eq 0 ]; then
    RET=""
  elif [ "$_cp" -lt 128 ]; then
    _oct=$(printf '\\%03o' "$_cp")
    RET=$(printf "${_oct}x")
    RET=${RET%x}
  elif [ "$_cp" -lt 2048 ]; then
    _b1=$((192 + (_cp / 64)))
    _b2=$((128 + (_cp % 64)))
    _oct=$(printf '\\%03o\\%03o' "$_b1" "$_b2")
    RET=$(printf "${_oct}x")
    RET=${RET%x}
  elif [ "$_cp" -lt 65536 ]; then
    _b1=$((224 + (_cp / 4096)))
    _b2=$((128 + ((_cp / 64) % 64)))
    _b3=$((128 + (_cp % 64)))
    _oct=$(printf '\\%03o\\%03o\\%03o' "$_b1" "$_b2" "$_b3")
    RET=$(printf "${_oct}x")
    RET=${RET%x}
  else
    _b1=$((240 + (_cp / 262144)))
    _b2=$((128 + ((_cp / 4096) % 64)))
    _b3=$((128 + ((_cp / 64) % 64)))
    _b4=$((128 + (_cp % 64)))
    _oct=$(printf '\\%03o\\%03o\\%03o\\%03o' "$_b1" "$_b2" "$_b3" "$_b4")
    RET=$(printf "${_oct}x")
    RET=${RET%x}
  fi
}

json_hex4_val() {
  case $1 in
  [0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]) RET=$((0x$1)); return 0 ;;
  *) return 1 ;;
  esac
}

json_rerr_escape() {
  # json_rerr_escape <char>: one byte of a UTF-8 character is not valid text, so the message shows only printable ASCII
  case $1 in
  [\ -~]) rerr "json/parse: invalid escape \\$1" ;;
  *) rerr "json/parse: invalid escape" ;;
  esac
}

json_check_chunk() {
  # json_check_chunk <text>: a part of a string without `"` and `\`. The first error in the text gives the message.
  case $1 in
  *["$CTRL_CHARS"]*) _jcc_head=${1%%["$CTRL_CHARS"]*}; _jcc_ctrl=1 ;;
  *) _jcc_head=$1; _jcc_ctrl=0 ;;
  esac
  if [ "$JSON_BAD_UTF8" -eq 1 ] && ! utf8_valid_str_sh "$_jcc_head"; then
    rerr "json/parse: invalid UTF-8 in string"; return 1
  fi
  if [ "$_jcc_ctrl" -eq 1 ]; then
    rerr "json/parse: unescaped control character in string"; return 1
  fi
  return 0
}

json_parse_string_raw() {
  # Consumes leading '"' through closing '"', returns decoded string in RET
  case $JSON_SRC in
  '"'*) JSON_SRC=${JSON_SRC#?} ;;
  *) rerr "json/parse: expected string"; return 1 ;;
  esac
  # O(N) fast-path for large strings (>1024 B) avoiding O(N^2) dash %% / # scans
  if [ "$JSON_BAD_UTF8" -eq 0 ] && [ "${#JSON_SRC}" -gt 1024 ]; then
    set -f; _jp_oi=$IFS; IFS='"'
    set -- ${JSON_SRC}X
    IFS=$_jp_oi; set +f
    if [ $# -ge 2 ]; then
      case $1 in
      *\\*|*["$CTRL_CHARS"]*) ;;
      *)
        _jp_val=$1
        shift
        _jp_oi=$IFS; IFS='"'
        _jp_rem="$*"
        IFS=$_jp_oi
        JSON_SRC=${_jp_rem%X}
        RET=$_jp_val
        return 0
        ;;
      esac
    fi
    # Escaped large string: O(N) backslash-split state machine (or O(N) python3 if >256 escapes!)
    if [ "${#JSON_SRC}" -gt 1024 ]; then
      set -f; _jp_oi=$IFS; IFS='\'
      set -- ${JSON_SRC}X
      IFS=$_jp_oi; set +f
      if [ $# -gt 256 ] && command -v python3 >/dev/null 2>&1; then
        _jp_py=$(printf '%s' "$JSON_SRC" | python3 -I -W ignore -c '
import sys
b = sys.stdin.buffer.read()
n = len(b); i = 0; out = bytearray()
while i < n:
    c = b[i]
    if c == 34:
        res = bytes(out); rest = b[i+1:]
        if b"\x1f" in res or b"\x1f" in rest: sys.exit(3)
        sys.stdout.buffer.write(res + b"\x1f" + rest)
        sys.exit(0)
    if c < 32:
        sys.stderr.write("json/parse: unescaped control character in string"); sys.exit(2)
    if c == 92:
        i += 1
        if i >= n: sys.stderr.write("json/parse: unterminated escape"); sys.exit(2)
        e = b[i]
        if e == 34: out.append(34)
        elif e == 92: out.append(92)
        elif e == 47: out.append(47)
        elif e == 110: out.append(10)
        elif e == 116: out.append(9)
        elif e == 114: out.append(13)
        elif e == 98: out.append(8)
        elif e == 102: out.append(12)
        elif e == 117:
            if i + 4 >= n: sys.stderr.write("json/parse: incomplete \\u escape"); sys.exit(2)
            h1 = b[i+1:i+5]
            if not all(x in b"0123456789abcdefABCDEF" for x in h1):
                sys.stderr.write("json/parse: invalid \\u escape"); sys.exit(2)
            cp = int(h1, 16)
            i += 4
            if 0xD800 <= cp <= 0xDBFF:
                if i + 6 >= n or b[i+1:i+3] != b"\\u": sys.stderr.write("json/parse: unpaired UTF-16 surrogate"); sys.exit(2)
                h2 = b[i+3:i+7]
                if not all(x in b"0123456789abcdefABCDEF" for x in h2):
                    sys.stderr.write("json/parse: unpaired UTF-16 surrogate"); sys.exit(2)
                lo = int(h2, 16)
                if not (0xDC00 <= lo <= 0xDFFF): sys.stderr.write("json/parse: unpaired UTF-16 surrogate"); sys.exit(2)
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
                i += 6
            elif 0xDC00 <= cp <= 0xDFFF:
                sys.stderr.write("json/parse: unpaired UTF-16 surrogate"); sys.exit(2)
            if cp == 0:
                sys.stderr.write("json/parse: NUL byte (\\u0000) not allowed in str"); sys.exit(2)
            out.extend(chr(cp).encode("utf-8"))
        else:
            sys.stderr.write("json/parse: invalid escape" + (" \\" + chr(e) if 32 <= e <= 126 else "")); sys.exit(2)
    else:
        out.append(c)
    i += 1
sys.stderr.write("json/parse: unterminated string"); sys.exit(2)
' 2>&1 && printf x); _jp_prc=$?
        if [ "$_jp_prc" -eq 0 ]; then
          _jp_py=${_jp_py%x}
          _jp_us=$(printf '\037')
          set -f; _jp_oi=$IFS; IFS=$_jp_us
          set -- ${_jp_py}X
          IFS=$_jp_oi; set +f
          RET=$1; JSON_SRC=${2%X}
          return 0
        elif [ "$_jp_prc" -eq 2 ]; then
          rerr "${_jp_py:-json/parse: invalid string}"; return 1
        fi
      fi
      _jp_out=""; _jp_esc=0; _jp_idx=0; _jp_done=0; _jp_u_fail=0
      while [ $# -gt 0 ]; do
        _jp_seg=$1; shift
        _jp_last=0
        if [ $# -eq 0 ]; then
          _jp_last=1
          _jp_seg=${_jp_seg%X}
        fi
        _jp_idx=$((_jp_idx + 1))
        if [ "$_jp_idx" -gt 1 ]; then
          if [ "$_jp_esc" -eq 0 ]; then
            _jp_esc=1
          else
            _jp_out="${_jp_out}\\"
            _jp_esc=0
          fi
        fi
        if [ "$_jp_esc" -eq 1 ]; then
          if [ -z "$_jp_seg" ]; then
            if [ $# -eq 0 ]; then rerr "json/parse: unterminated escape"; return 1; fi
            continue
          fi
          case $_jp_seg in
          '"'*) _jp_out="${_jp_out}\""; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          '/'*) _jp_out="${_jp_out}/";  _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          'n'*) _jp_out="${_jp_out}${NL}"; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          't'*) _jp_out="${_jp_out}${TAB}"; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          'r'*) _jp_out="${_jp_out}${CR}"; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          'b'*) _jp_out="${_jp_out}$(printf '\010')"; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          'f'*) _jp_out="${_jp_out}$(printf '\014')"; _jp_seg=${_jp_seg#?}; _jp_esc=0 ;;
          u*)   _jp_u_fail=1; break ;;
          *)    _jp_er=${_jp_seg#?}; json_rerr_escape "${_jp_seg%"$_jp_er"}"; return 1 ;;
          esac
        fi
        case $_jp_seg in
        *'"'*)
          # Closing quote is inside this segment: split it with IFS='"'
          _jp_tail_n=$#
          if [ "$_jp_tail_n" -gt 0 ]; then
            _jp_oi=$IFS; IFS='\'
            _jp_after_bs="\\$*"
            IFS=$_jp_oi
          else
            _jp_after_bs=""
          fi
          set -f; _jp_oi=$IFS; IFS='"'
          set -- ${_jp_seg}Y
          IFS=$_jp_oi; set +f
          _jp_head=$1; shift
          case $_jp_head in
          *["$CTRL_CHARS"]*) rerr "json/parse: unescaped control character in string"; return 1 ;;
          esac
          _jp_out="${_jp_out}${_jp_head}"
          _jp_oi=$IFS; IFS='"'
          _jp_srem="$*"
          IFS=$_jp_oi
          _jp_srem=${_jp_srem%Y}
          _jp_full="${_jp_srem}${_jp_after_bs}"
          if [ "$_jp_last" -eq 1 ]; then JSON_SRC=$_jp_full; else JSON_SRC=${_jp_full%X}; fi
          RET=$_jp_out
          return 0
          ;;
        *)
          case $_jp_seg in
          *["$CTRL_CHARS"]*) rerr "json/parse: unescaped control character in string"; return 1 ;;
          esac
          if [ $# -eq 0 ]; then
            rerr "json/parse: unterminated string"; return 1
          fi
          _jp_out="${_jp_out}${_jp_seg}"
          ;;
        esac
      done
      if [ "$_jp_u_fail" -eq 0 ]; then
        rerr "json/parse: unterminated string"; return 1
      fi
    fi
  fi
  _js=""
  while :; do
    if [ -z "$JSON_SRC" ]; then
      rerr "json/parse: unterminated string"
      return 1
    fi
    _jch=${JSON_SRC%%[\"\\]*}
    if [ -n "$_jch" ]; then
      json_check_chunk "$_jch" || return 1
      _js="${_js}${_jch}"
      JSON_SRC=${JSON_SRC#"$_jch"}
    fi
    if [ -z "$JSON_SRC" ]; then
      rerr "json/parse: unterminated string"
      return 1
    fi
    case $JSON_SRC in
    '"'*)
      JSON_SRC=${JSON_SRC#?}
      RET=$_js
      return 0
      ;;
    '\'*)
      JSON_SRC=${JSON_SRC#?}
      if [ -z "$JSON_SRC" ]; then
        rerr "json/parse: unterminated escape"
        return 1
      fi
      _jrest=${JSON_SRC#?}
      _jesc=${JSON_SRC%"$_jrest"}
      JSON_SRC=$_jrest
      case $_jesc in
      '"') _js="${_js}\"" ;;
      '\') _js="${_js}\\" ;;
      /)   _js="${_js}/" ;;
      n)   _js="${_js}${NL}" ;;
      t)   _js="${_js}${TAB}" ;;
      r)   _js="${_js}${CR}" ;;
      b)   _js="${_js}$(printf '\010')" ;;
      f)   _js="${_js}$(printf '\014')" ;;
      u)
        if [ "${#JSON_SRC}" -lt 4 ]; then
          rerr "json/parse: incomplete \\u escape"
          return 1
        fi
        _jr4=${JSON_SRC#????}
        _jhex=${JSON_SRC%"$_jr4"}
        JSON_SRC=$_jr4
        if ! json_hex4_val "$_jhex"; then
          rerr "json/parse: invalid \\u escape"
          return 1
        fi
        _jcp=$RET
        # Handle UTF-16 surrogate pair (\uD800..\uDBFF + \uDC00..\uDFFF)
        if [ "$_jcp" -ge 55296 ] && [ "$_jcp" -le 56319 ] && [ "${#JSON_SRC}" -ge 6 ]; then
          case $JSON_SRC in
          '\u'*)
            _jrem6=${JSON_SRC#??????}
            _jpair=${JSON_SRC%"$_jrem6"}
            _jlohex=${_jpair#??}
            if json_hex4_val "$_jlohex" && [ "$RET" -ge 56320 ] && [ "$RET" -le 57343 ]; then
              _jcp=$((65536 + ((_jcp - 55296) * 1024) + (RET - 56320)))
              JSON_SRC=$_jrem6
            fi
            ;;
          esac
        fi
        if [ "$_jcp" -ge 55296 ] && [ "$_jcp" -le 57343 ]; then
          rerr "json/parse: unpaired UTF-16 surrogate"
          return 1
        fi
        if [ "$_jcp" -eq 0 ]; then
          rerr "json/parse: NUL byte (\\u0000) not allowed in str"
          return 1
        fi
        json_cp_to_utf8 "$_jcp"
        _js="${_js}${RET}"
        ;;
      *)
        json_rerr_escape "$_jesc"
        return 1
        ;;
      esac
      ;;
    esac
  done
}

json_is_valid_num() {
  # Validate RFC 8259 JSON number grammar: -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?
  _jn=$1
  [ -z "$_jn" ] && return 1
  case $_jn in
  -*) _jn=${_jn#-} ;;
  esac
  [ -z "$_jn" ] && return 1
  # Integer part
  case $_jn in
  0) return 0 ;;
  0[0-9]*) return 1 ;;
  0.*|0[eE]*) _jn=${_jn#0} ;;
  [1-9]*)
    _jint=${_jn%%[!0-9]*}
    _jn=${_jn#"$_jint"}
    ;;
  *) return 1 ;;
  esac
  # Optional fraction part
  case $_jn in
  .*)
    _jn=${_jn#.}
    _jfrac=${_jn%%[!0-9]*}
    [ -z "$_jfrac" ] && return 1
    _jn=${_jn#"$_jfrac"}
    ;;
  esac
  # Optional exponent part
  case $_jn in
  [eE]*)
    _jn=${_jn#?}
    case $_jn in
    [+-]*) _jn=${_jn#?} ;;
    esac
    _jexp=${_jn%%[!0-9]*}
    [ -z "$_jexp" ] && return 1
    _jn=${_jn#"$_jexp"}
    ;;
  esac
  [ -z "$_jn" ] && return 0 || return 1
}

json_parse_val() {
  json_skip_ws
  if [ -z "$JSON_SRC" ]; then
    rerr "json/parse: unexpected end of input"
    return 1
  fi
  case $JSON_SRC in
  '"'*)
    json_parse_string_raw || return 1
    mks "$RET"
    return 0
    ;;
  '['*)
    if [ "$JSON_DEPTH" -ge 256 ]; then
      rerr "json/parse: maximum nesting depth exceeded"
      return 1
    fi
    JSON_DEPTH=$((JSON_DEPTH + 1))
    JSON_SRC=${JSON_SRC#?}
    push_sp
    mkl
    eval "F${SP}_jl=\$RET"
    json_skip_ws
    case $JSON_SRC in
    ']'*)
      JSON_SRC=${JSON_SRC#?}
      eval "RET=\$F${SP}_jl"
      pop_sp
      JSON_DEPTH=$((JSON_DEPTH - 1))
      return 0
      ;;
    esac
    while :; do
      json_parse_val || { pop_sp; JSON_DEPTH=$((JSON_DEPTH - 1)); return 1; }
      eval "_cjl=\$F${SP}_jl"
      lpush "$_cjl" "$RET"
      json_skip_ws
      case $JSON_SRC in
      ','*)
        JSON_SRC=${JSON_SRC#?}
        ;;
      ']'*)
        JSON_SRC=${JSON_SRC#?}
        eval "RET=\$F${SP}_jl"
        pop_sp
        JSON_DEPTH=$((JSON_DEPTH - 1))
        return 0
        ;;
      *)
        rerr "json/parse: expected ',' or ']' in array"
        pop_sp
        JSON_DEPTH=$((JSON_DEPTH - 1))
        return 1
        ;;
      esac
    done
    ;;
  '{'*)
    if [ "$JSON_DEPTH" -ge 256 ]; then
      rerr "json/parse: maximum nesting depth exceeded"
      return 1
    fi
    JSON_DEPTH=$((JSON_DEPTH + 1))
    JSON_SRC=${JSON_SRC#?}
    push_sp
    mkm
    eval "F${SP}_jm=\$RET"
    json_skip_ws
    case $JSON_SRC in
    '}'*)
      JSON_SRC=${JSON_SRC#?}
      eval "RET=\$F${SP}_jm"
      pop_sp
      JSON_DEPTH=$((JSON_DEPTH - 1))
      return 0
      ;;
    esac
    while :; do
      json_skip_ws
      json_parse_string_raw || { pop_sp; JSON_DEPTH=$((JSON_DEPTH - 1)); return 1; }
      eval "F${SP}_jk=\$RET"
      json_skip_ws
      case $JSON_SRC in
      ':'*) JSON_SRC=${JSON_SRC#?} ;;
      *)
        rerr "json/parse: expected ':' after object key"
        pop_sp
        JSON_DEPTH=$((JSON_DEPTH - 1))
        return 1
        ;;
      esac
      json_parse_val || { pop_sp; JSON_DEPTH=$((JSON_DEPTH - 1)); return 1; }
      eval "_cjm=\$F${SP}_jm"
      eval "_cjk=\$F${SP}_jk"
      mput "$_cjm" "$_cjk" "$RET"
      json_skip_ws
      case $JSON_SRC in
      ','*)
        JSON_SRC=${JSON_SRC#?}
        ;;
      '}'*)
        JSON_SRC=${JSON_SRC#?}
        eval "RET=\$F${SP}_jm"
        pop_sp
        JSON_DEPTH=$((JSON_DEPTH - 1))
        return 0
        ;;
      *)
        rerr "json/parse: expected ',' or '}' in object"
        pop_sp
        JSON_DEPTH=$((JSON_DEPTH - 1))
        return 1
        ;;
      esac
    done
    ;;
  *)
    _jtok=${JSON_SRC%%[]"$WS,}:"]*}
    JSON_SRC=${JSON_SRC#"$_jtok"}
    case $_jtok in
    null)  RET=$V_NIL; return 0 ;;
    true)  RET=$V_TRUE; return 0 ;;
    false) RET=$V_FALSE; return 0 ;;
    *)
      if json_is_valid_num "$_jtok"; then
        if is_int "$_jtok"; then
          mki "$_jtok"
        else
          mks "$_jtok"
        fi
        return 0
      fi
      rerr "json/parse: unexpected token '$_jtok'"
      return 1
      ;;
    esac
    ;;
  esac
}

json_parse_str() {
  JSON_SRC=$1
  JSON_DEPTH=0
  json_parse_val || return 1
  _jres=$RET
  json_skip_ws
  if [ -n "$JSON_SRC" ]; then
    rerr "json/parse: trailing characters"
    return 1
  fi
  RET=$_jres
  return 0
}

json_parse_str_utf8() {
  # A text that is not valid UTF-8 always gives an error. The parser examines each string then, thus the first error in the text gives the message.
  case $1 in
  *[![:print:][:space:]]*) utf8_valid_str_sh "$1" || JSON_BAD_UTF8=1 ;;
  esac
  json_parse_str "$1"; _jpu_rc=$?
  JSON_BAD_UTF8=0
  return "$_jpu_rc"
}
