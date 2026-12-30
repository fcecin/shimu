# @doc-module Core Language Builtins & Host I/O
# @doc-desc Fundamental arithmetic, comparisons, type predicates, immutable strings/lists/maps, lexical paths, JSON/Markdown, runtime introspection, and core env/filesystem primitives.
# @doc-c-peer src/c/20_builtins.c
#
# @doc-group Arithmetic & Comparisons
# @doc-note Exact 64-bit integer arithmetic, truncating divmod, min/max, deep structural equality (= / !=), ordered comparisons (< <= > >= on int or str), and boolean negation.
# @doc-fns + - * / % math/divmod min max = != < <= > >= not
# @doc-example (list (+ 1 2 3) (math/divmod 17 5) (< "a" "b"))
#
# @doc-group Types, Predicates & Conversions
# @doc-note Runtime type inspection predicates, string/integer conversions (including optional radix 2..36 in to-int), and canonical S-expression repr formatting.
# @doc-fns type nil? bool? int? str? sym? list? map? fn? fn/arity identity to-str to-int repr
# @doc-example (list (type (map "a" 1)) (to-int "ff" 16) (repr '(1 2)))
#
# @doc-group Core Strings
# @doc-note Byte-oriented immutable string operations: concatenation, slicing (negative indices allowed), prefix/suffix helpers, replace, split/join, custom-charset trim, ASCII case transforms, search, and line splitting.
# @doc-fns str str/len str/slice str/contains? str/starts-with? str/ends-with?
# @doc-fns str/strip-prefix str/strip-suffix str/ensure-prefix str/ensure-suffix
# @doc-fns str/replace str/replace-first str/split str/split-once str/rsplit-once
# @doc-fns str/join str/trim str/trim-left str/trim-right str/blank?
# @doc-fns str/lower str/upper str/title str/index-of str/last-index-of str/lines str/compare
# @doc-example (str/join (list/map str/upper (str/split "a,b,c" ",")) "-")
#
# @doc-group Core Lists & Functional Operations
# @doc-note Immutable list construction, indexing, slicing, sorting, higher-order map/filter/reject/reduce/scan, take/drop/span predicates, and membership testing.
# @doc-fns list len empty? nth first rest list/last list/init list/set push concat range list/repeat apply
# @doc-fns list/map list/filter list/reject list/reduce list/scan list/sort list/sort-by
# @doc-fns list/reverse list/take list/drop list/take-last list/drop-last list/split-at
# @doc-fns list/take-while list/drop-while list/span list/contains?
# @doc-example (list/reduce + 0 (list/map (fn (x) (* x x)) (range 1 5)))
#
# @doc-group Core Maps & Lexical Paths
# @doc-note Insertion-ordered immutable string-keyed maps (get, assoc, dissoc, merge, entries) and pure lexical POSIX path manipulation (join, dirname, basename).
# @doc-fns map get assoc dissoc keys vals entries map/from-entries map/merge has?
# @doc-fns path/join path/dirname path/basename
# @doc-example (get (assoc (map "a" 1) "b" 2) "b")
#
# @doc-group JSON, Markdown, I/O & Metaprogramming
# @doc-note Pure-core RFC 8259 JSON encode/parse/validate, Markdown shimu block extraction, stdout/stderr printing, stdin reading, catchable errors, and runtime parse/eval.
# @doc-fns md/blocks json/encode json/parse json/valid? print println eprint eprintln io/read-stdin error parse eval
# @doc-example (get (json/parse "{\"ok\":true,\"n\":42}") "n")
#
# @doc-group Runtime & Capability Introspection
# @doc-note Inspect CLI arguments, active runtime ("sh" or "c"), host OS/shell, working directory, epoch time, PID, sleep, exit, version, and live capability/spec manifests.
# @doc-fns sys/args sys/script-path sys/script-dir sys/main? sys/home sys/runtime sys/shell sys/os sys/arch sys/cwd sys/time sys/pid sys/sleep sys/exit
# @doc-fns sys/version sys/caps sys/cap? sys/api sys/spec host/call
# @doc-example (map "runtime" (sys/runtime) "os" (sys/os) "core" (sys/cap? "core"))
#
# @doc-group Core Environment & Filesystem
# @doc-note Capability-gated environment lookup (env) and core file read/write/append/stat/load/mktemp operations (fs-read / fs-write), all jailed under --fs-root when active (fs/read is text-oriented and strips NUL bytes; use fs/read-bytes for binary data).
# @doc-fns env/get fs/exists? fs/dir? fs/file? fs/stat fs/read load import fs/write fs/append fs/mktemp
# @doc-example (env/get "HOME" "/tmp")
# ---- Evaluator & Builtin Dispatch ------------------------------------------
chk_ac() {
  # chk_ac <name> <actual> <min> <max (-1 = unlimited)>
  if [ "$2" -lt "$3" ]; then
    rerr "$1: expected at least $3 args, got $2"
    return 1
  fi
  if [ "$4" -ge 0 ] && [ "$2" -gt "$4" ]; then
    rerr "$1: expected at most $4 args, got $2"
    return 1
  fi
  return 0
}

req_t() {
  # req_t <fn_name> <val_id> <type_char>
  vtype _et "$2"
  if [ "$_et" != "$3" ]; then
    type_name_of_tag "$3"; _et_want=$RET
    type_name_of_tag "$_et"; _et_got=$RET
    rerr "$1: type mismatch (expected $_et_want, got $_et_got)"
    return 1
  fi
  return 0
}

ac() { chk_ac "$_bn" "$_ac" "$1" "$2"; }
rt() { req_t "$_bn" "$1" "$2"; }
r1() { req1_sh "$_bn" "$1"; }
r2() { req2_sh "$_bn" "$1" "$2"; }

req1_sh() {
  chk_ac "$1" "$_ac" 1 1 || return 1
  get_v1
  req_t "$1" "$_v1" "$2"
}

req2_sh() {
  chk_ac "$1" "$_ac" 2 2 || return 1
  get_v12
  req_t "$1" "$_v1" "$2" || return 1
  req_t "$1" "$_v2" "$3"
}

str_split_fast_sh() {
  # O(N) rare-char-pivot IFS splitter for large strings (>512B) in dash/POSIX sh
  # str_split_fast_sh <str> <sep> <mode: all|once|repl|repl1> <list_id_or_new>
  # Returns 0 if handled (sets _SF_A/_SF_B for once, _SF_OUT for repl/repl1, pushes to $4 for all),
  # or 1 if separator is whitespace-only (caller uses exact-prefix fallback).
  _sf_s=$1; _sf_sep=$2; _sf_mode=$3; _sf_arg=$4
  _sf_r=$_sf_sep; _sf_c=""; _sf_pri=0
  while [ -n "$_sf_r" ]; do
    _sf_t=${_sf_r%?}
    _sf_ch=${_sf_r#"$_sf_t"}
    _sf_r=$_sf_t
    case $_sf_ch in
    " "|"$TAB"|"$NL"|"$CR"|"$CH_VT"|"$CH_FF") ;;
    '@'|'~'|'`'|'^'|'|'|'!'|'?'|'%'|'&'|'#'|'{'|'}'|'['|']'|';'|':'|'<'|'>'|'$'|'\')
      if [ "$_sf_pri" -lt 3 ]; then _sf_c=$_sf_ch; _sf_pri=3; break; fi ;;
    [A-Z0-9jqxzvkwyfbpg])
      if [ "$_sf_pri" -lt 2 ]; then _sf_c=$_sf_ch; _sf_pri=2; fi ;;
    *)
      if [ "$_sf_pri" -lt 1 ]; then _sf_c=$_sf_ch; _sf_pri=1; fi ;;
    esac
  done
  [ -z "$_sf_c" ] && return 1
  # Split _sf_sep at LAST occurrence of _sf_c so _sf_suff never contains _sf_c
  _sf_pref=${_sf_sep%"$_sf_c"*}
  _sf_suff=${_sf_sep##*"$_sf_c"}
  _sf_sent=X; [ "$_sf_c" = "X" ] && _sf_sent=Z
  _sf_oifs=$IFS
  case $- in *f*) _sf_hf=1 ;; *) _sf_hf=0; set -f ;; esac
  IFS=$_sf_c
  set -- ${_sf_s}${_sf_sent}
  IFS=$_sf_oifs
  [ "$_sf_hf" -eq 0 ] && set +f
  _sf_cur=$1; shift
  _sf_n=$#
  [ "$_sf_n" -eq 0 ] && _sf_cur=${_sf_cur%"$_sf_sent"}
  _SF_OUT=""
  while [ "$_sf_n" -gt 0 ]; do
    _sf_p=$1; shift; _sf_n=$((_sf_n - 1))
    [ "$_sf_n" -eq 0 ] && _sf_p=${_sf_p%"$_sf_sent"}
    case $_sf_cur in
    *"$_sf_pref")
      case $_sf_p in
      "$_sf_suff"*)
        _sf_head=${_sf_cur%"$_sf_pref"}
        _sf_p=${_sf_p#"$_sf_suff"}
        if [ "$_sf_mode" = "once" ] || [ "$_sf_mode" = "repl1" ]; then
          if [ "$_sf_n" -gt 0 ]; then
            _sf_oifs=$IFS; IFS=$_sf_c
            _sf_rest="$*"
            IFS=$_sf_oifs
            _sf_rest=${_sf_rest%"$_sf_sent"}
            _sf_tail="${_sf_p}${_sf_c}${_sf_rest}"
          else
            _sf_tail=$_sf_p
          fi
          if [ "$_sf_mode" = "once" ]; then
            _SF_A=$_sf_head; _SF_B=$_sf_tail
          else
            _SF_OUT="${_sf_head}${_sf_arg}${_sf_tail}"
          fi
          return 0
        elif [ "$_sf_mode" = "all" ]; then
          lpushs "$_sf_arg" "$_sf_head"
        else
          _SF_OUT="${_SF_OUT}${_sf_head}${_sf_arg}"
        fi
        _sf_cur=$_sf_p
        continue
        ;;
      esac
      ;;
    esac
    _sf_cur="${_sf_cur}${_sf_c}${_sf_p}"
  done
  if [ "$_sf_mode" = "all" ]; then
    lpushs "$_sf_arg" "$_sf_cur"
  elif [ "$_sf_mode" = "repl" ]; then
    _SF_OUT="${_SF_OUT}${_sf_cur}"
  else
    return 1
  fi
  return 0
}

req1_cap_sh() {
  chk_ac "$1" "$_ac" 1 1 || return 1
  req_cap "$2" || return 1
  [ -n "${4:-}" ] && { req_cap "$4" || return 1; }
  get_v1
  req_t "$1" "$_v1" "$3"
}

req2_cap_sh() {
  chk_ac "$1" "$_ac" 2 2 || return 1
  req_cap "$2" || return 1
  [ -n "${5:-}" ] && { req_cap "$5" || return 1; }
  get_v12
  req_t "$1" "$_v1" "$3" || return 1
  req_t "$1" "$_v2" "$4"
}

req1_bcap_sh() {
  chk_ac "$1" "$_ac" 1 1 || return 1
  req_bcap_sh "$2" || return 1
  get_v1
  req_t "$1" "$_v1" "$3"
}

req_byte() {
  req_t "$1" "$2" "I" || return 1
  vget RET "$2"
  [ "$RET" -ge 0 ] && [ "$RET" -le 255 ] && return 0
  rerr "$1: byte value out of range (0..255)"; return 1
}

req_fn() {
  vtype _et "$2"
  if [ "$_et" != "F" ] && [ "$_et" != "P" ]; then
    type_name_of_tag "$_et"; rerr "$1: type mismatch (expected fn, got $RET)"; return 1
  fi
  return 0
}

req2_fl_sh() {
  chk_ac "$1" "$_ac" 2 2 || return 1
  eval "_fn=\$VL_${_al}_0; _xs=\$VL_${_al}_1"
  req_fn "$1" "$_fn" || return 1
  req_t "$1" "$_xs" "L"
}

sys_home_sh() {
  _shd=${SHIMU_CARRIER_DIR:-.}
  if [ -d "${_shd}/base" ] || [ -d "${_shd}/ext" ]; then
    RET=$_shd; return 0
  fi
  case $_shd in
  */bin)
    _sh_par=${_shd%/bin}
    [ -z "$_sh_par" ] && _sh_par="/"
    if [ "$_sh_par" = "/" ]; then _sh_sh="/share/shimu"; else _sh_sh="${_sh_par}/share/shimu"; fi
    if [ -d "$_sh_sh" ]; then RET=$_sh_sh; return 0; fi
    ;;
  esac
  RET=$_shd; return 0
}

import_bind_prefix_sh() {
  # import_bind_prefix_sh <mod_mid> <prefix> <target_env>
  _ibp_m=$1; _ibp_p=$2; _ibp_e=$3
  while :; do
    case $_ibp_p in */) _ibp_p=${_ibp_p%/} ;; *) break ;; esac
  done
  eval "_ibp_n=\$VM_${_ibp_m}"
  _ibp_i=0
  while [ "$_ibp_i" -lt "$_ibp_n" ]; do
    eval "_ibp_k=\$VMK_${_ibp_m}_${_ibp_i}; _ibp_v=\$VMV_${_ibp_m}_${_ibp_i}"
    if [ -z "$_ibp_p" ]; then
      _ibp_nm=$_ibp_k
    else
      case $_ibp_k in
      "${_ibp_p}/"*) _ibp_nm=$_ibp_k ;;
      *) _ibp_nm="${_ibp_p}/${_ibp_k}" ;;
      esac
    fi
    intern_sym "$_ibp_nm"
    env_def "$_ibp_e" "$RET" "$_ibp_v"
    _ibp_i=$((_ibp_i + 1))
  done
}

val_cmp_ordered() {
  # val_cmp_ordered <fn_name> <v1> <v2> -> RET = -1|0|1 (supports int or str)
  eval "_ct1=\$VT_$2; _ct2=\$VT_$3"
  if [ "$_ct1" = "I" ] && [ "$_ct2" = "I" ]; then
    vget2 _cn1 "$2" _cn2 "$3"
    if [ "$_cn1" -lt "$_cn2" ]; then RET=-1
    elif [ "$_cn1" -gt "$_cn2" ]; then RET=1
    else RET=0; fi
    return 0
  elif [ "$_ct1" = "S" ] && [ "$_ct2" = "S" ]; then
    vget2 _cs1 "$2" _cs2 "$3"
    str_cmp "$_cs1" "$_cs2"
    return 0
  fi
  type_name_of_tag "$_ct1"; _tn1=$RET
  type_name_of_tag "$_ct2"; _tn2=$RET
  rerr "$1: cannot compare $_tn1 and $_tn2 (expected two ints or two strs)"
  return 1
}

call_builtin() {
  # call_builtin <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Arithmetic ----
  +)
    _acc=0; _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" I || return 1
      vget _n "$_v"
      _acc=$((_acc + _n))
      _i=$((_i + 1))
    done
    mki "$_acc"; return 0
    ;;
  -)
    ac 1 -1 || return 1
    eval "_v=\$VL_${_al}_0"
    rt "$_v" I || return 1
    vget _acc "$_v"
    if [ "$_ac" -eq 1 ]; then
      if [ "$_acc" = "-9223372036854775808" ]; then rerr "-: integer overflow"; return 1; fi
      mki "$((0 - _acc))"; return 0
    fi
    _i=1
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" I || return 1
      vget _n "$_v"
      _acc=$((_acc - _n))
      _i=$((_i + 1))
    done
    mki "$_acc"; return 0
    ;;
  '*')
    _acc=1; _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" I || return 1
      vget _n "$_v"
      _acc=$((_acc * _n))
      _i=$((_i + 1))
    done
    mki "$_acc"; return 0
    ;;
  /)
    r2 I I || return 1
    vget2 _n1 "$_v1" _n2 "$_v2"
    if [ "$_n2" -eq 0 ]; then rerr "/: division by zero"; return 1; fi
    if [ "$_n1" = "-9223372036854775808" ] && [ "$_n2" = "-1" ]; then rerr "/: integer overflow"; return 1; fi
    mki "$((_n1 / _n2))"; return 0
    ;;
  %)
    r2 I I || return 1
    vget2 _n1 "$_v1" _n2 "$_v2"
    if [ "$_n2" -eq 0 ]; then rerr "%: modulo by zero"; return 1; fi
    if [ "$_n1" = "-9223372036854775808" ] && [ "$_n2" = "-1" ]; then rerr "%: integer overflow"; return 1; fi
    mki "$((_n1 % _n2))"; return 0
    ;;
  math/divmod)
    r2 I I || return 1
    vget2 _n1 "$_v1" _n2 "$_v2"
    if [ "$_n2" -eq 0 ]; then rerr "math/divmod: division by zero"; return 1; fi
    if [ "$_n1" = "-9223372036854775808" ] && [ "$_n2" = "-1" ]; then rerr "math/divmod: integer overflow"; return 1; fi
    mkl; _dm_l=$RET
    lpushi "$_dm_l" "$((_n1 / _n2))"
    lpushi "$_dm_l" "$((_n1 % _n2))"
    RET=$_dm_l; return 0
    ;;
  min|max)
    ac 1 -1 || return 1
    eval "_v=\$VL_${_al}_0"
    rt "$_v" I || return 1
    vget _acc "$_v"
    _i=1
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" I || return 1
      vget _n "$_v"
      if [ "$_bn" = "min" ]; then
        [ "$_n" -lt "$_acc" ] && _acc=$_n
      else
        [ "$_n" -gt "$_acc" ] && _acc=$_n
      fi
      _i=$((_i + 1))
    done
    mki "$_acc"; return 0
    ;;

  # ---- Comparisons & Logic ----
  =)
    ac 2 -1 || return 1
    _eq_i=0
    while [ $((_eq_i + 1)) -lt "$_ac" ]; do
      lget _v1 "$_al" "$_eq_i"
      lget _v2 "$_al" "$((_eq_i + 1))"
      if ! veq "$_v1" "$_v2"; then
        [ "$ERR" -ne 0 ] && return 1
        RET=$V_FALSE; return 0
      fi
      _eq_i=$((_eq_i + 1))
    done
    RET=$V_TRUE; return 0
    ;;
  !=)
    ac 2 2 || return 1
    get_v12
    if veq "$_v1" "$_v2"; then RET=$V_FALSE; else [ "$ERR" -ne 0 ] && return 1; RET=$V_TRUE; fi
    return 0
    ;;
  '<'|'<='|'>'|'>=')
    ac 2 -1 || return 1
    eval "_v0=\$VL_${_al}_0"
    vtype _ct0 "$_v0"
    if [ "$_ct0" != "I" ] && [ "$_ct0" != "S" ]; then
      eval "_v1=\$VL_${_al}_1"
      val_cmp_ordered "$_bn" "$_v0" "$_v1"; return 1
    fi
    _ci=1
    while [ "$_ci" -lt "$_ac" ]; do
      lget _vc "$_al" "$_ci"
      vtype _ctc "$_vc"
      if [ "$_ctc" != "$_ct0" ]; then
        val_cmp_ordered "$_bn" "$_v0" "$_vc"; return 1
      fi
      _ci=$((_ci + 1))
    done
    _ci=0
    while [ $((_ci + 1)) -lt "$_ac" ]; do
      lget _v1 "$_al" "$_ci"
      lget _v2 "$_al" "$((_ci + 1))"
      val_cmp_ordered "$_bn" "$_v1" "$_v2" || return 1
      _cmp=$RET
      _ok=0
      case $_bn in
      '<')  [ "$_cmp" -lt 0 ] && _ok=1 ;;
      '<=') [ "$_cmp" -le 0 ] && _ok=1 ;;
      '>')  [ "$_cmp" -gt 0 ] && _ok=1 ;;
      '>=') [ "$_cmp" -ge 0 ] && _ok=1 ;;
      esac
      if [ "$_ok" -eq 0 ]; then RET=$V_FALSE; return 0; fi
      _ci=$((_ci + 1))
    done
    RET=$V_TRUE; return 0
    ;;
  not)
    ac 1 1 || return 1
    get_v1
    if is_truthy "$_v1"; then RET=$V_FALSE; else RET=$V_TRUE; fi
    return 0
    ;;

  # ---- Types & Conversions ----
  type)
    ac 1 1 || return 1
    get_v1
    vtype _vt "$_v1"
    case $_vt in
    N) mks "nil" ;;
    B) mks "bool" ;;
    I) mks "int" ;;
    S) mks "str" ;;
    Y) mks "sym" ;;
    L) mks "list" ;;
    M) mks "map" ;;
    F|P) mks "fn" ;;
    X) mks "macro" ;;
    esac
    return 0
    ;;
  nil?|bool?|int?|str?|sym?|list?|map?|fn?)
    ac 1 1 || return 1
    get_v1
    vtype _vt "$_v1"
    _ok=0
    case $_bn:$_vt in
    nil?:N|bool?:B|int?:I|str?:S|sym?:Y|list?:L|map?:M|fn?:F|fn?:P) _ok=1 ;;
    esac
    mk_bool "$_ok"; return 0
    ;;
  fn/arity)
    ac 1 1 || return 1
    get_v1
    vtype _fat "$_v1"
    if [ "$_fat" = "F" ]; then
      eval "_fap=\$VFP_$_v1"
      llen _fapn "$_fap"
      _famin=$_fapn; _favar=0; _fak=0
      while [ "$_fak" -lt "$_fapn" ]; do
        lget _faps "$_fap" "$_fak"; vget _fapnm "$_faps"
        if [ "$_fapnm" = "&" ]; then _famin=$_fak; _favar=1; break; fi
        _fak=$((_fak + 1))
      done
      mkm; _fam=$RET
      mputi "$_fam" "min" "$_famin"
      if [ "$_favar" -eq 1 ]; then mput "$_fam" "max" "$V_NIL"; else mputi "$_fam" "max" "$_fapn"; fi
      mk_bool "$_favar"; mput "$_fam" "variadic" "$RET"
      mput "$_fam" "builtin" "$V_FALSE"
      RET=$_fam; return 0
    elif [ "$_fat" = "P" ]; then
      mkm; _fam=$RET
      mputi "$_fam" "min" 0
      mput "$_fam" "max" "$V_NIL"
      mput "$_fam" "variadic" "$V_TRUE"
      mput "$_fam" "builtin" "$V_TRUE"
      RET=$_fam; return 0
    fi
    type_name_of_tag "$_fat"; rerr "fn/arity: type mismatch (expected fn, got $RET)"; return 1
    ;;
  to-str)
    ac 1 1 || return 1
    get_v1
    v2s "$_v1" 0 || return 1
    mks "$RET"; return 0
    ;;
  repr)
    ac 1 1 || return 1
    get_v1
    v2s "$_v1" 1 || return 1
    mks "$RET"; return 0
    ;;
  to-int)
    ac 1 2 || return 1
    get_v1
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v1" S || return 1
      req_t "to-int radix" "$_v2" "I" || return 1
      vget2 _sv "$_v1" _ti_r "$_v2"
      if [ "$_ti_r" -lt 2 ] || [ "$_ti_r" -gt 36 ]; then
        rerr "to-int: radix must be between 2 and 36"; return 1
      fi
      str_trim_ws "$_sv"; _ti_s=$RET
      _ti_neg=0
      case $_ti_s in
      -*) _ti_neg=1; _ti_s=${_ti_s#-} ;;
      +*) _ti_s=${_ti_s#+} ;;
      esac
      if [ -z "$_ti_s" ]; then
        rerr "to-int: cannot parse '$_sv' in radix $_ti_r"; return 1
      fi
      if [ "$_ti_neg" -eq 1 ]; then _ti_lim=$((-9223372036854775807 - 1)); else _ti_lim=-9223372036854775807; fi
      _ti_acc=0; _ti_rem=$_ti_s
      while [ -n "$_ti_rem" ]; do
        _ti_nx=${_ti_rem#?}; _ti_ch=${_ti_rem%"$_ti_nx"}; _ti_rem=$_ti_nx
        case $_ti_ch in
        [0-9]) _ti_d=$_ti_ch ;;
        [a-z]) ord_byte_sh "$_ti_ch"; _ti_d=$((RET - 87)) ;;
        [A-Z]) ord_byte_sh "$_ti_ch"; _ti_d=$((RET - 55)) ;;
        *) rerr "to-int: cannot parse '$_sv' in radix $_ti_r"; return 1 ;;
        esac
        if [ "$_ti_d" -ge "$_ti_r" ]; then
          rerr "to-int: cannot parse '$_sv' in radix $_ti_r"; return 1
        fi
        if [ "$_ti_acc" -lt $(( (_ti_lim + _ti_d) / _ti_r )) ]; then
          rerr "to-int: integer overflow"; return 1
        fi
        _ti_acc=$((_ti_acc * _ti_r - _ti_d))
      done
      if [ "$_ti_neg" -eq 0 ]; then _ti_acc=$((-_ti_acc)); fi
      mki "$_ti_acc"; return 0
    fi
    vtype _vt "$_v1"
    case $_vt in
    I) RET=$_v1; return 0 ;;
    B) vget _bv "$_v1"; mki "$_bv"; return 0 ;;
    S)
      vget _sv "$_v1"
      str_trim_ws "$_sv"
      _ti1=$RET
      case $_ti1 in +[0-9]*) _ti1=${_ti1#+} ;; esac
      if is_int "$_ti1"; then
        mki "$_ti1"; return 0
      fi
      rerr "to-int: cannot parse '$_sv' as int"; return 1
      ;;
    *) rerr "to-int: unsupported type"; return 1 ;;
    esac
    ;;

  # ---- Strings (pure POSIX sh) ----
  str)
    push_sp
    eval "F${SP}_al=\$_al; F${SP}_ac=\$_ac; F${SP}_i=0; F${SP}_out=''"
    while :; do
      eval "_ci=\$F${SP}_i; _cn=\$F${SP}_ac"
      [ "$_ci" -ge "$_cn" ] && break
      eval "_cal=\$F${SP}_al"
      lget _cv "$_cal" "$_ci"
      v2s "$_cv" 0 || { pop_sp; return 1; }
      eval "F${SP}_out=\"\${F${SP}_out}\$RET\"; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_sout=\$F${SP}_out"
    pop_sp
    mks "$_sout"; return 0
    ;;
  str/len)
    r1 S || return 1
    vget _sv "$_v1"
    mki "${#_sv}"; return 0
    ;;
  str/slice)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" I || return 1
    vget2 _sv "$_v1" _st "$_v2"
    _slen=${#_sv}
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" I || return 1
      vget _en "$_v3"
    else
      _en=$_slen
    fi
    [ "$_st" -lt 0 ] && _st=$((_slen + _st))
    [ "$_en" -lt 0 ] && _en=$((_slen + _en))
    [ "$_st" -lt 0 ] && _st=0
    [ "$_en" -gt "$_slen" ] && _en=$_slen
    if [ "$_st" -ge "$_en" ]; then
      mks ""; return 0
    fi
    str_drop_front "$_sv" "$_st"
    str_drop_back "$RET" "$((_slen - _en))"
    mks "$RET"; return 0
    ;;
  str/contains?|str/starts-with?|str/ends-with?)
    r2 S S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    RET=$V_FALSE
    case $_bn in
    str/contains?)    case $_s1 in *"$_s2"*) RET=$V_TRUE ;; esac ;;
    str/starts-with?) case $_s1 in "$_s2"*)  RET=$V_TRUE ;; esac ;;
    str/ends-with?)   case $_s1 in *"$_s2")  RET=$V_TRUE ;; esac ;;
    esac
    return 0
    ;;
  str/strip-prefix|str/strip-suffix|str/ensure-prefix|str/ensure-suffix)
    r2 S S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    case $_bn in
    str/strip-prefix)  mks "${_s1#"$_s2"}" ;;
    str/strip-suffix)  mks "${_s1%"$_s2"}" ;;
    str/ensure-prefix) case $_s1 in "$_s2"*) mks "$_s1" ;; *) mks "${_s2}${_s1}" ;; esac ;;
    str/ensure-suffix) case $_s1 in *"$_s2") mks "$_s1" ;; *) mks "${_s1}${_s2}" ;; esac ;;
    esac
    return 0
    ;;
  str/replace|str/replace-first)
    ac 3 3 || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    rt "$_v3" S || return 1
    eval "_rem=\$VV_$_v1; _old=\$VV_$_v2; _new=\$VV_$_v3"
    if [ -z "$_old" ]; then mks "$_rem"; return 0; fi
    case $_rem in *"$_old"*) ;; *) mks "$_rem"; return 0 ;; esac
    if [ "${#_rem}" -gt 512 ]; then
      if [ "$_bn" = "str/replace-first" ]; then _sfm=repl1; else _sfm=repl; fi
      if str_split_fast_sh "$_rem" "$_old" "$_sfm" "$_new"; then
        mks "$_SF_OUT"; return 0
      fi
    fi
    _rout=""
    while :; do
      case $_rem in
      *"$_old"*)
        _pre=${_rem%%"$_old"*}
        _rout="${_rout}${_pre}${_new}"
        if [ "${#_pre}" -le 512 ]; then _rem=${_rem#"$_pre$_old"}; else _rem=${_rem#*"$_old"}; fi
        if [ "$_bn" = "str/replace-first" ]; then _rout="${_rout}${_rem}"; break; fi
        ;;
      *)
        _rout="${_rout}${_rem}"
        break
        ;;
      esac
    done
    mks "$_rout"; return 0
    ;;
  str/split)
    r2 S S || return 1
    vget2 _rem "$_v1" _sep "$_v2"
    mkl; _rl=$RET
    if [ -z "$_sep" ]; then
      while [ -n "$_rem" ]; do
        _rest=${_rem#?}
        _ch=${_rem%"$_rest"}
        lpushs "$_rl" "$_ch"
        _rem=$_rest
      done
      RET=$_rl; return 0
    fi
    case $_rem in
    *"$_sep"*) ;;
    *) lpushs "$_rl" "$_rem"; RET=$_rl; return 0 ;;
    esac
    if [ "${#_rem}" -gt 512 ] && str_split_fast_sh "$_rem" "$_sep" all "$_rl"; then
      RET=$_rl; return 0
    fi
    while :; do
      case $_rem in
      *"$_sep"*)
        _part=${_rem%%"$_sep"*}
        lpushs "$_rl" "$_part"
        if [ "${#_part}" -le 512 ]; then _rem=${_rem#"$_part$_sep"}; else _rem=${_rem#*"$_sep"}; fi
        ;;
      *)
        lpushs "$_rl" "$_rem"
        break
        ;;
      esac
    done
    RET=$_rl; return 0
    ;;
  str/split-once|str/rsplit-once)
    r2 S S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    if [ -z "$_s2" ]; then
      mkl; _rl=$RET
      if [ "$_bn" = "str/rsplit-once" ]; then lpushs "$_rl" "$_s1"; lpushs "$_rl" ""
      else lpushs "$_rl" ""; lpushs "$_rl" "$_s1"; fi
      RET=$_rl; return 0
    fi
    case $_s1 in
    *"$_s2"*)
      mkl; _rl=$RET
      if [ "$_bn" = "str/rsplit-once" ]; then
        mks "${_s1%"$_s2"*}"; lpush "$_rl" "$RET"
        mks "${_s1##*"$_s2"}"; lpush "$_rl" "$RET"
      else
        if [ "${#_s1}" -gt 512 ] && str_split_fast_sh "$_s1" "$_s2" once ""; then
          mks "$_SF_A"; lpush "$_rl" "$RET"
          mks "$_SF_B"; lpush "$_rl" "$RET"
        else
          _so_a=${_s1%%"$_s2"*}
          if [ "${#_so_a}" -le 512 ]; then _so_b=${_s1#"$_so_a$_s2"}; else _so_b=${_s1#*"$_s2"}; fi
          mks "$_so_a"; lpush "$_rl" "$RET"
          mks "$_so_b"; lpush "$_rl" "$RET"
        fi
      fi
      RET=$_rl; return 0
      ;;
    *) RET=$V_NIL; return 0 ;;
    esac
    ;;
  str/join)
    r2 L S || return 1
    push_sp
    eval "F${SP}_l=\$_v1; F${SP}_sep=\$VV_$_v2; F${SP}_n=\$VL_$_v1; F${SP}_i=0; F${SP}_out=''"
    while f_step; do
      eval "_cl=\$F${SP}_l"
      lget _el "$_cl" "$_ci"
      v2s "$_el" 0 || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _csep=\$F${SP}_sep; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then _co="${_co}${_csep}${RET}"; else _co="${RET}"; fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_sout=\$F${SP}_out"
    pop_sp
    mks "$_sout"; return 0
    ;;
  str/trim|str/trim-left|str/trim-right)
    ac 1 2 || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _ts "$_v1"
    _tc="$WS"
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" S || return 1
      vget _tc "$_v2"
    fi
    if [ -n "$_tc" ]; then
      if [ "$_bn" != "str/trim-right" ]; then
        if [ "$_ac" -eq 1 ]; then
          _ts=${_ts#"${_ts%%[!"$WS"]*}"}
        else
          while [ -n "$_ts" ]; do
            _tr=${_ts#?}; _ch=${_ts%"$_tr"}
            case $_tc in *"$_ch"*) _ts=$_tr ;; *) break ;; esac
          done
        fi
      fi
      if [ "$_bn" != "str/trim-left" ]; then
        if [ "$_ac" -eq 1 ]; then
          _ts=${_ts%"${_ts##*[!"$WS"]}"}
        else
          while [ -n "$_ts" ]; do
            _tr=${_ts%?}; _ch=${_ts#"$_tr"}
            case $_tc in *"$_ch"*) _ts=$_tr ;; *) break ;; esac
          done
        fi
      fi
    fi
    mks "$_ts"; return 0
    ;;
  str/blank?)
    r1 S || return 1
    vget _sv "$_v1"
    case $_sv in *[!${WS}]*) RET=$V_FALSE ;; *) RET=$V_TRUE ;; esac
    return 0
    ;;
  str/lower|str/upper)
    r1 S || return 1
    vget _sv "$_v1"
    if [ "$_bn" = "str/lower" ]; then str_to_lower "$_sv"; else str_to_upper "$_sv"; fi
    mks "$RET"; return 0
    ;;
  str/title)
    r1 S || return 1
    vget _rem "$_v1"
    _out=""; _inw=0
    while [ -n "$_rem" ]; do
      _r=${_rem#?}; _c=${_rem%"$_r"}; _rem=$_r
      case $_c in
      [a-zA-Z])
        if [ "$_inw" -eq 0 ]; then str_to_upper "$_c"; _inw=1; else str_to_lower "$_c"; fi
        _out="${_out}${RET}"
        ;;
      *) _inw=0; _out="${_out}${_c}" ;;
      esac
    done
    mks "$_out"; return 0
    ;;
  str/compare)
    r2 S S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    str_cmp "$_s1" "$_s2"
    mki "$RET"; return 0
    ;;
  str/index-of)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    _st=0
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" I || return 1
      vget _st "$_v3"
      [ "$_st" -lt 0 ] && _st=0
    fi
    if [ "$_st" -gt "${#_s1}" ]; then mki -1; return 0; fi
    if [ -z "$_s2" ]; then mki "$_st"; return 0; fi
    if [ "$_st" -gt 0 ]; then
      str_drop_front "$_s1" "$_st"; _tail=$RET
    else
      _tail=$_s1
    fi
    case $_tail in
    *"$_s2"*)
      _pre=${_tail%%"$_s2"*}
      mki "$((_st + ${#_pre}))"; return 0
      ;;
    *) mki -1; return 0 ;;
    esac
    ;;
  str/last-index-of)
    r2 S S || return 1
    vget2 _s1 "$_v1" _s2 "$_v2"
    if [ -z "$_s2" ]; then mki "${#_s1}"; return 0; fi
    case $_s1 in
    *"$_s2"*) _pre=${_s1%"$_s2"*}; mki "${#_pre}"; return 0 ;;
    *) mki -1; return 0 ;;
    esac
    ;;
  str/lines)
    r1 S || return 1
    vget _rem "$_v1"
    mkl; _rl=$RET
    if [ -z "$_rem" ]; then RET=$_rl; return 0; fi
    # Strip single trailing newline (LF or CRLF) so line counts match wc -l
    case $_rem in
    *"$NL") _rem=${_rem%"$NL"} ;;
    esac
    while :; do
      case $_rem in
      *"$NL"*)
        _rawp=${_rem%%"$NL"*}
        _part=${_rawp%"$CR"}
        lpushs "$_rl" "$_part"
        if [ "${#_rawp}" -le 512 ]; then _rem=${_rem#"$_rawp$NL"}; else _rem=${_rem#*"$NL"}; fi
        ;;
      *)
        _part=${_rem%"$CR"}
        lpushs "$_rl" "$_part"
        break
        ;;
      esac
    done
    RET=$_rl; return 0
    ;;

  # ---- Lists ----
  list)
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      lpush "$_rl" "$_v"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  len)
    ac 1 1 || return 1
    get_v1
    vtype _vt "$_v1"
    case $_vt in
    L) eval "mki \"\$VL_$_v1\"" ;;
    M) eval "mki \"\$VM_$_v1\"" ;;
    S) vget _sv "$_v1"; mki "${#_sv}" ;;
    *) rerr "len: expected list, map, or str"; return 1 ;;
    esac
    return 0
    ;;
  empty?)
    ac 1 1 || return 1
    get_v1
    vtype _vt "$_v1"
    case $_vt in
    L) eval "_ln=\$VL_$_v1" ;;
    M) eval "_ln=\$VM_$_v1" ;;
    S) vget _sv "$_v1"; _ln=${#_sv} ;;
    *) rerr "empty?: expected list, map, or str"; return 1 ;;
    esac
    _ok=0; [ "$_ln" -ne 0 ] || _ok=1
    mk_bool "$_ok"; return 0
    ;;
  identity)
    ac 1 1 || return 1
    get_v1
    RET=$_v1; return 0
    ;;
  nth)
    r2 L I || return 1
    eval "_ln=\$VL_$_v1; _idx=\$VV_$_v2"
    [ "$_idx" -lt 0 ] && _idx=$((_ln + _idx))
    if [ "$_idx" -lt 0 ] || [ "$_idx" -ge "$_ln" ]; then
      rerr "nth: index out of bounds"; return 1
    fi
    lget RET "$_v1" "$_idx"; return 0
    ;;
  first|list/last)
    r1 L || return 1
    llen _ln "$_v1"
    if [ "$_ln" -eq 0 ]; then RET=$V_NIL
    elif [ "$_bn" = "first" ]; then eval "RET=\$VL_${_v1}_0"
    else eval "RET=\$VL_${_v1}_$((_ln - 1))"; fi
    return 0
    ;;
  rest|list/init)
    r1 L || return 1
    llen _ln "$_v1"
    mkl; _rl=$RET
    if [ "$_bn" = "rest" ]; then _i=1; _lim=$_ln; else _i=0; _lim=$((_ln - 1)); fi
    while [ "$_i" -lt "$_lim" ]; do
      lget _el "$_v1" "$_i"
      lpush "$_rl" "$_el"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/set)
    ac 3 3 || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    rt "$_v1" L || return 1
    rt "$_v2" I || return 1
    eval "_ln=\$VL_$_v1; _idx=\$VV_$_v2"
    [ "$_idx" -lt 0 ] && _idx=$((_ln + _idx))
    if [ "$_idx" -lt 0 ] || [ "$_idx" -ge "$_ln" ]; then
      rerr "list/set: index out of bounds"; return 1
    fi
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      if [ "$_i" -eq "$_idx" ]; then
        eval "VL_${_rl}_${_i}=\$_v3"
      else
        eval "VL_${_rl}_${_i}=\$VL_${_v1}_${_i}"
      fi
      _i=$((_i + 1))
    done
    eval "VL_${_rl}=\$_ln"
    RET=$_rl; return 0
    ;;
  push)
    ac 2 -1 || return 1
    get_v1
    rt "$_v1" L || return 1
    llen _ln "$_v1"
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      eval "VL_${_rl}_${_i}=\$VL_${_v1}_${_i}"
      _i=$((_i + 1))
    done
    _j=1
    while [ "$_j" -lt "$_ac" ]; do
      eval "VL_${_rl}_${_i}=\$VL_${_al}_${_j}"
      _i=$((_i + 1)); _j=$((_j + 1))
    done
    eval "VL_${_rl}=\$_i"
    RET=$_rl; return 0
    ;;
  concat)
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" L || return 1
      llen _ln "$_v"; _j=0
      while [ "$_j" -lt "$_ln" ]; do
        lget _el "$_v" "$_j"
        lpush "$_rl" "$_el"
        _j=$((_j + 1))
      done
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  range)
    ac 1 2 || return 1
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" I || return 1
      _rs=0; vget _re "$_v1"
    else
      get_v12
      rt "$_v1" I || return 1
      rt "$_v2" I || return 1
      vget2 _rs "$_v1" _re "$_v2"
    fi
    if [ "$_re" -gt "$_rs" ]; then
      if [ "$_rs" -lt 0 ] && [ "$_re" -ge 0 ]; then
        if [ "$_re" -gt 1000000 ] || [ "$_rs" -lt -1000000 ] || [ $((_re - _rs)) -gt 1000000 ]; then
          rerr "range: length exceeds limit (1000000)"; return 1
        fi
      elif [ $((_re - _rs)) -gt 1000000 ]; then
        rerr "range: length exceeds limit (1000000)"; return 1
      fi
    fi
    mkl; _rl=$RET; _i=$_rs
    while [ "$_i" -lt "$_re" ]; do
      lpushi "$_rl" "$_i"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/repeat)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" I || return 1
    vget _rn "$_v1"
    if [ "$_rn" -gt 1000000 ]; then
      rerr "list/repeat: length exceeds limit (1000000)"; return 1
    fi
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_rn" ]; do
      lpush "$_rl" "$_v2"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  apply)
    req2_fl_sh "apply" || return 1
    if [ "$CALL_DEPTH" -ge 150 ]; then
      rerr "recursion depth exceeded (limit: 150)"; return 1
    fi
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=apply"
    callv "$_fn" "$_xs" "$_benv"
    _ap_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    return "$_ap_rc"
    ;;
  list/map|list/filter|list/reject)
    req2_fl_sh "$_bn" || return 1
    push_sp
    mkl
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_cbn=\$F${SP}_bn; _cout=\$F${SP}_out"
      if [ "$_cbn" = "list/map" ]; then
        lpush "$_cout" "$RET"
      elif [ "$_cbn" = "list/filter" ]; then
        if is_truthy "$RET"; then eval "_cel=\$F${SP}_el"; lpush "$_cout" "$_cel"; fi
      else
        if ! is_truthy "$RET"; then eval "_cel=\$F${SP}_el"; lpush "$_cout" "$_cel"; fi
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp
    return 0
    ;;
  list/reduce|list/scan)
    ac 3 3 || return 1
    eval "_fn=\$VL_${_al}_0; _acc=\$VL_${_al}_1; _xs=\$VL_${_al}_2"
    req_fn "$_bn" "$_fn" || return 1
    rt "$_xs" L || return 1
    push_sp
    _is_sc=0; _sc_out=0
    if [ "$_bn" = "list/scan" ]; then
      _is_sc=1; mkl; _sc_out=$RET; lpush "$_sc_out" "$_acc"
    fi
    eval "F${SP}_fn=\$_fn; F${SP}_acc=\$_acc; F${SP}_xs=\$_xs; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0; F${SP}_sc=\$_is_sc; F${SP}_out=\$_sc_out"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _cfn=\$F${SP}_fn; _cacc=\$F${SP}_acc; _cenv=\$F${SP}_env"
      mkl; _two=$RET
      f_el
      lpush "$_two" "$_cacc"
      lpush "$_two" "$_el"
      callv "$_cfn" "$_two" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_csc=\$F${SP}_sc; _cout=\$F${SP}_out"
      [ "$_csc" -eq 1 ] && lpush "$_cout" "$RET"
      eval "F${SP}_acc=\$RET; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_csc=\$F${SP}_sc"
    if [ "$_csc" -eq 1 ]; then eval "RET=\$F${SP}_out"; else eval "RET=\$F${SP}_acc"; fi
    pop_sp
    return 0
    ;;
  list/reverse)
    r1 L || return 1
    llen _ln "$_v1"
    mkl; _rl=$RET
    _i=$((_ln - 1))
    while [ "$_i" -ge 0 ]; do
      lget _el "$_v1" "$_i"
      lpush "$_rl" "$_el"
      _i=$((_i - 1))
    done
    RET=$_rl; return 0
    ;;
  list/take|list/drop|list/take-last|list/drop-last|list/split-at)
    r2 L I || return 1
    eval "_ln=\$VL_$_v1; _k=\$VV_$_v2"
    [ "$_k" -lt 0 ] && _k=0
    [ "$_k" -gt "$_ln" ] && _k=$_ln
    if [ "$_bn" = "list/split-at" ]; then
      mkl; _la=$RET; mkl; _lb=$RET; _i=0
      while [ "$_i" -lt "$_k" ]; do lget _el "$_v1" "$_i"; lpush "$_la" "$_el"; _i=$((_i + 1)); done
      while [ "$_i" -lt "$_ln" ]; do lget _el "$_v1" "$_i"; lpush "$_lb" "$_el"; _i=$((_i + 1)); done
      mkl; _rl=$RET; lpush "$_rl" "$_la"; lpush "$_rl" "$_lb"; RET=$_rl; return 0
    fi
    case $_bn in
    list/take)      _i=0; _lim=$_k ;;
    list/drop)      _i=$_k; _lim=$_ln ;;
    list/take-last) _i=$((_ln - _k)); _lim=$_ln ;;
    *)              _i=0; _lim=$((_ln - _k)) ;;
    esac
    mkl; _rl=$RET
    while [ "$_i" -lt "$_lim" ]; do
      lget _el "$_v1" "$_i"
      lpush "$_rl" "$_el"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/take-while|list/drop-while|list/span)
    req2_fl_sh "$_bn" || return 1
    push_sp
    mkl
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      if ! is_truthy "$RET"; then break; fi
      eval "_cbn=\$F${SP}_bn"
      if [ "$_cbn" != "list/drop-while" ]; then
        eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
        lpush "$_cout" "$_cel"
      fi
      f_inc_i
    done
    eval "_cbn=\$F${SP}_bn; _cout=\$F${SP}_out; _ci=\$F${SP}_i; _cn=\$F${SP}_n; _cxs=\$F${SP}_xs"
    pop_sp
    if [ "$_cbn" = "list/drop-while" ]; then
      while [ "$_ci" -lt "$_cn" ]; do
        f_el; lpush "$_cout" "$_el"; _ci=$((_ci + 1))
      done
    elif [ "$_cbn" = "list/span" ]; then
      mkl; _tail=$RET
      while [ "$_ci" -lt "$_cn" ]; do
        f_el; lpush "$_tail" "$_el"; _ci=$((_ci + 1))
      done
      mkl; _pair=$RET; lpush "$_pair" "$_cout"; lpush "$_pair" "$_tail"; _cout=$_pair
    fi
    RET=$_cout; return 0
    ;;
  list/contains?)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" L || return 1
    push_sp
    eval "F${SP}_xs=\$_v1; F${SP}_needle=\$_v2; F${SP}_n=\$VL_$_v1; F${SP}_i=0"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _cnd=\$F${SP}_needle"
      f_el
      if veq "$_el" "$_cnd"; then
        pop_sp; RET=$V_TRUE; return 0
      fi
      pop_err && return 1
      f_inc_i
    done
    pop_sp; RET=$V_FALSE; return 0
    ;;
  list/sort|list/sort-by)
    if [ "$_bn" = "list/sort" ]; then
      r1 L || return 1
      _sxs=$_v1; _skl=$_v1; llen _sn "$_sxs"
    else
      req2_fl_sh "list/sort-by" || return 1
      push_sp
      eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
      mkl; eval "F${SP}_keys=\$RET"
      while f_step; do
        f_xfe
        mkl; _one=$RET
        f_el
        lpush "$_one" "$_el"
        callv "$_cfn" "$_one" "$_cenv"
        pop_stop && return $((ERR != 0))
        eval "_ckl=\$F${SP}_keys"
        lpush "$_ckl" "$RET"
        f_inc_i
      done
      eval "_sxs=\$F${SP}_xs; _skl=\$F${SP}_keys; _sn=\$F${SP}_n"
      pop_sp
      _bn="list/sort-by"
    fi
    _i=0
    while [ "$_i" -lt "$_sn" ]; do
      eval "_SRT_V_${_i}=\$VL_${_sxs}_${_i}; _SRT_K_${_i}=\$VL_${_skl}_${_i}"
      _i=$((_i + 1))
    done
    if [ "$_sn" -gt 1 ]; then
      _sw=1
      while [ "$_sw" -lt "$_sn" ]; do
        _slo=0
        while [ "$_slo" -lt "$_sn" ]; do
          _smid=$((_slo + _sw)); [ "$_smid" -gt "$_sn" ] && _smid=$_sn
          _shi=$((_slo + _sw + _sw)); [ "$_shi" -gt "$_sn" ] && _shi=$_sn
          _si=$_slo; _sj=$_smid; _sk=$_slo
          while [ "$_si" -lt "$_smid" ] && [ "$_sj" -lt "$_shi" ]; do
            eval "_ck1=\$_SRT_K_${_si}; _ck2=\$_SRT_K_${_sj}"
            val_cmp_ordered "$_bn" "$_ck1" "$_ck2" || return 1
            if [ "$RET" -le 0 ]; then
              eval "_SRT_TV_${_sk}=\$_SRT_V_${_si}; _SRT_TK_${_sk}=\$_ck1"
              _si=$((_si + 1))
            else
              eval "_SRT_TV_${_sk}=\$_SRT_V_${_sj}; _SRT_TK_${_sk}=\$_ck2"
              _sj=$((_sj + 1))
            fi
            _sk=$((_sk + 1))
          done
          while [ "$_si" -lt "$_smid" ]; do
            eval "_SRT_TV_${_sk}=\$_SRT_V_${_si}; _SRT_TK_${_sk}=\$_SRT_K_${_si}"
            _si=$((_si + 1)); _sk=$((_sk + 1))
          done
          while [ "$_sj" -lt "$_shi" ]; do
            eval "_SRT_TV_${_sk}=\$_SRT_V_${_sj}; _SRT_TK_${_sk}=\$_SRT_K_${_sj}"
            _sj=$((_sj + 1)); _sk=$((_sk + 1))
          done
          _slo=$((_slo + _sw + _sw))
        done
        _si=0
        while [ "$_si" -lt "$_sn" ]; do
          eval "_SRT_V_${_si}=\$_SRT_TV_${_si}; _SRT_K_${_si}=\$_SRT_TK_${_si}"
          _si=$((_si + 1))
        done
        _sw=$((_sw * 2))
      done
    fi
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_sn" ]; do
      eval "_el=\$_SRT_V_${_i}"
      lpush "$_rl" "$_el"
      unset "_SRT_V_${_i}" "_SRT_K_${_i}" "_SRT_TV_${_i}" "_SRT_TK_${_i}"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;

  # ---- Maps ----
  map)
    if [ $((_ac % 2)) -ne 0 ]; then
      rerr "map: expected even number of key/value arguments"; return 1
    fi
    push_sp
    mkm
    eval "F${SP}_rm=\$RET; F${SP}_al=\$_al; F${SP}_ac=\$_ac; F${SP}_i=0"
    while :; do
      eval "_ci=\$F${SP}_i; _cn=\$F${SP}_ac"
      [ "$_ci" -ge "$_cn" ] && break
      eval "_cal=\$F${SP}_al"
      lget _kv "$_cal" "$_ci"
      _cj=$((_ci + 1))
      eval "F${SP}_val=\$VL_${_cal}_${_cj}"
      v2s "$_kv" 0 || { pop_sp; return 1; }
      eval "_crm=\$F${SP}_rm; _cval=\$F${SP}_val"
      mput "$_crm" "$RET" "$_cval"
      eval "F${SP}_i=\$((F${SP}_i + 2))"
    done
    eval "RET=\$F${SP}_rm"
    pop_sp
    return 0
    ;;
  get)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" M || return 1
    v2s "$_v2" 0 || return 1
    if mget "$_v1" "$RET"; then
      return 0
    elif [ "$_ac" -eq 3 ]; then
      eval "RET=\$VL_${_al}_2"; return 0
    else
      RET=$V_NIL; return 0
    fi
    ;;
  assoc)
    if [ "$_ac" -lt 3 ] || [ $((_ac % 2)) -eq 0 ]; then
      rerr "assoc: expected (assoc map k v ...)"; return 1
    fi
    eval "_v1=\$VL_${_al}_0"
    rt "$_v1" M || return 1
    mkm; _rm=$RET
    eval "_an=\$VM_$_v1; _amx=\${VMX_${_v1}:-0}"
    if [ "$_amx" -eq 1 ]; then
      eval "VM_${_rm}=\$_an; VMX_${_rm}=1"
      _ai=0
      while [ "$_ai" -lt "$_an" ]; do
        eval "_akid=\$VMKID_${_v1}_${_ai}; VMK_${_rm}_${_ai}=\$VMK_${_v1}_${_ai}; VMV_${_rm}_${_ai}=\$VMV_${_v1}_${_ai}; VMKID_${_rm}_${_ai}=\$_akid"
        eval "VMI_${_rm}_${_akid}=\$_ai"
        _ai=$((_ai + 1))
      done
    else
      eval "VM_${_rm}=\$_an"
      _ai=0
      while [ "$_ai" -lt "$_an" ]; do
        eval "VMK_${_rm}_${_ai}=\$VMK_${_v1}_${_ai}; VMV_${_rm}_${_ai}=\$VMV_${_v1}_${_ai}"
        _ai=$((_ai + 1))
      done
    fi
    _ai=1
    while [ "$_ai" -lt "$_ac" ]; do
      lget _akv "$_al" "$_ai"
      lget _avv "$_al" $((_ai + 1))
      v2s "$_akv" 0 || return 1
      mput "$_rm" "$RET" "$_avv"
      _ai=$((_ai + 2))
    done
    RET=$_rm; return 0
    ;;
  keys)
    r1 M || return 1
    mkl; _rl=$RET
    eval "_mn=\$VM_$_v1"; _i=0
    while [ "$_i" -lt "$_mn" ]; do
      eval "_mk=\$VMK_${_v1}_${_i}"
      lpushs "$_rl" "$_mk"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  vals)
    r1 M || return 1
    mkl; _rl=$RET
    eval "_mn=\$VM_$_v1"; _i=0
    while [ "$_i" -lt "$_mn" ]; do
      eval "_mv=\$VMV_${_v1}_${_i}"
      lpush "$_rl" "$_mv"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  entries)
    r1 M || return 1
    mkl; _rl=$RET
    eval "_mn=\$VM_$_v1"; _i=0
    while [ "$_i" -lt "$_mn" ]; do
      eval "_emk=\$VMK_${_v1}_${_i}; _emv=\$VMV_${_v1}_${_i}"
      mkl; _pair=$RET
      lpushs "$_pair" "$_emk"
      lpush "$_pair" "$_emv"
      lpush "$_rl" "$_pair"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  map/from-entries)
    r1 L || return 1
    mkm; _rm=$RET
    llen _fe_n "$_v1"; _fe_i=0
    while [ "$_fe_i" -lt "$_fe_n" ]; do
      lget _fe_p "$_v1" "$_fe_i"
      vtype _fe_pt "$_fe_p"
      if [ "$_fe_pt" != "L" ]; then
        rerr "map/from-entries: each entry must be a 2-element list"; return 1
      fi
      llen _fe_pl "$_fe_p"
      if [ "$_fe_pl" -ne 2 ]; then
        rerr "map/from-entries: each entry must be a 2-element list"; return 1
      fi
      eval "_fe_k=\$VL_${_fe_p}_0; _fe_v=\$VL_${_fe_p}_1"
      v2s "$_fe_k" 0 || return 1
      mput "$_rm" "$RET" "$_fe_v"
      _fe_i=$((_fe_i + 1))
    done
    RET=$_rm; return 0
    ;;
  dissoc)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" M || return 1
    v2s "$_v2" 0 || return 1
    _dk=$RET
    mkm; _rm=$RET
    eval "_an=\$VM_$_v1"; _ai=0
    while [ "$_ai" -lt "$_an" ]; do
      eval "_amk=\$VMK_${_v1}_${_ai}; _amv=\$VMV_${_v1}_${_ai}"
      if [ "$_amk" != "$_dk" ]; then
        mput "$_rm" "$_amk" "$_amv"
      fi
      _ai=$((_ai + 1))
    done
    RET=$_rm; return 0
    ;;
  map/merge)
    mkm; _rm=$RET; _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _vm "$_al" "$_i"
      rt "$_vm" M || return 1
      eval "_an=\$VM_$_vm"; _ai=0
      while [ "$_ai" -lt "$_an" ]; do
        eval "_amk=\$VMK_${_vm}_${_ai}; _amv=\$VMV_${_vm}_${_ai}"
        mput "$_rm" "$_amk" "$_amv"
        _ai=$((_ai + 1))
      done
      _i=$((_i + 1))
    done
    RET=$_rm; return 0
    ;;
  has?)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" M || return 1
    v2s "$_v2" 0 || return 1
    if mget "$_v1" "$RET"; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;

  # ---- Paths & Markdown (pure core!) ----
  path/join)
    _pj_out=""
    _i=0
    while [ "$_i" -lt "$_ac" ]; do
      lget _v "$_al" "$_i"
      rt "$_v" S || return 1
      vget _seg "$_v"
      if [ -z "$_seg" ]; then
        :
      elif [ -z "$_pj_out" ]; then
        _pj_out=$_seg
      else
        case $_seg in
        /*) _pj_out=$_seg ;;
        *)
          while :; do
            case $_pj_out in
            /) break ;;
            */) _pj_out=${_pj_out%/} ;;
            *) break ;;
            esac
          done
          if [ "$_pj_out" = "/" ]; then
            _pj_out="/$_seg"
          else
            _pj_out="${_pj_out}/${_seg}"
          fi
          ;;
        esac
      fi
      _i=$((_i + 1))
    done
    mks "$_pj_out"; return 0
    ;;
  path/dirname)
    r1 S || return 1
    vget _pp "$_v1"
    while :; do
      case $_pp in
      ""|/) break ;;
      */) _pp=${_pp%/} ;;
      *) break ;;
      esac
    done
    case $_pp in
    "") mks "." ;;
    /)  mks "/" ;;
    */*)
      _pd=${_pp%/*}
      [ -z "$_pd" ] && _pd="/"
      mks "$_pd"
      ;;
    *) mks "." ;;
    esac
    return 0
    ;;
  path/basename)
    r1 S || return 1
    vget _pp "$_v1"
    while :; do
      case $_pp in
      ""|/) break ;;
      */) _pp=${_pp%/} ;;
      *) break ;;
      esac
    done
    case $_pp in
    "") mks "" ;;
    /)  mks "/" ;;
    */*) mks "${_pp##*/}" ;;
    *)  mks "$_pp" ;;
    esac
    return 0
    ;;
  md/blocks)
    r1 S || return 1
    vget _ms "$_v1"
    md_extract_blocks "$_ms"
    return 0
    ;;

  # ---- JSON encode & parse (pure core!) ----
  json/encode)
    ac 1 2 || return 1
    get_v1
    _jp=0
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      is_truthy "$_v2" && _jp=1
    fi
    if [ "$_jp" -eq 1 ]; then
      val_to_json_pretty "$_v1" 0 || return 1
    else
      val_to_json "$_v1" || return 1
    fi
    mks "$RET"; return 0
    ;;
  json/parse)
    r1 S || return 1
    vget _sv "$_v1"
    json_parse_str_utf8 "$_sv"
    return $?
    ;;
  json/valid?)
    r1 S || return 1
    vget _sv "$_v1"
    if json_parse_str_utf8 "$_sv"; then RET=$V_TRUE
    else ERR=0; ERR_MSG=""; ERR_TRACE_N=0; ERR_LINE=0; ERR_FILE=""; RET=$V_FALSE; fi
    return 0
    ;;

  # ---- I/O, Meta, Basic FS & Env ----
  print|println|eprint|eprintln)
    push_sp
    eval "F${SP}_al=\$_al; F${SP}_ac=\$_ac; F${SP}_bn=\$_bn; F${SP}_i=0; F${SP}_out=''"
    while :; do
      eval "_ci=\$F${SP}_i; _cn=\$F${SP}_ac"
      [ "$_ci" -ge "$_cn" ] && break
      eval "_cal=\$F${SP}_al"
      lget _cv "$_cal" "$_ci"
      v2s "$_cv" 0 || { pop_sp; return 1; }
      eval "_co=\$F${SP}_out; _ci=\$F${SP}_i"
      if [ "$_ci" -gt 0 ]; then _co="${_co} ${RET}"; else _co="${RET}"; fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_pout=\$F${SP}_out; _pbn=\$F${SP}_bn"
    pop_sp
    if [ "$_pbn" = "eprintln" ]; then
      printf '%s\n' "$_pout" >&2
    elif [ "$_pbn" = "eprint" ]; then
      printf '%s' "$_pout" >&2
    elif [ "$SHIMU_JSON_OUT" -eq 1 ] || [ "${SHIMU_STDOUT_CAP:-0}" -eq 1 ]; then
      if [ "$_pbn" = "println" ]; then
        SHIMU_STDOUT_BUF="${SHIMU_STDOUT_BUF}${_pout}${NL}"
      else
        SHIMU_STDOUT_BUF="${SHIMU_STDOUT_BUF}${_pout}"
      fi
    elif [ "$_pbn" = "println" ]; then
      printf '%s\n' "$_pout"
    else
      printf '%s' "$_pout"
    fi
    RET=$V_NIL; return 0
    ;;
  io/read-stdin)
    ac 0 0 || return 1
    if [ "${SIG_HAS_TRAP:-0}" -ne 0 ] && command -v cat >/dev/null 2>&1 && mk_priv_tmpdir_sh "shimu_stdin_"; then
      _rs_dir=$RET
      _rs_out="${_rs_dir}/in"
      _rs_done="${_rs_dir}/done"
      exec 9<&0
      ( trap '' INT HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; cat > "$_rs_out"; : > "$_rs_done" ) <&9 9<&- 2>/dev/null &
      _rs_pid=$!
      exec 9<&-
      push_sp
      eval "F${SP}_rd=\$_rs_dir; F${SP}_ro=\$_rs_out; F${SP}_rf=\$_rs_done; F${SP}_rp=\$_rs_pid; F${SP}_re=\$_benv"
      while :; do
        eval "_rs_p=\$F${SP}_rp; _rs_f=\$F${SP}_rf; _rs_e=\$F${SP}_re"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          if ! dispatch_pending_signals_sh "$_rs_e"; then
            eval "_rs_p=\$F${SP}_rp; _rs_d=\$F${SP}_rd"
            kill -9 "$_rs_p" 2>/dev/null || true
            wait "$_rs_p" 2>/dev/null || true
            rm -rf -- "$_rs_d" 2>/dev/null || /bin/rm -rf -- "$_rs_d" 2>/dev/null || true
            pop_sp; return 1
          fi
        fi
        if [ -f "$_rs_f" ] || ! kill -0 "$_rs_p" 2>/dev/null; then break; fi
        sleep_short_20ms_sh
      done
      eval "_rs_p=\$F${SP}_rp; _rs_d=\$F${SP}_rd; _rs_o=\$F${SP}_ro; _rs_e=\$F${SP}_re"
      wait "$_rs_p" 2>/dev/null || true
      _ibuf=""
      [ -f "$_rs_o" ] && { read_file_exact "$_rs_o"; _ibuf=$RET; }
      rm -rf -- "$_rs_d" 2>/dev/null || /bin/rm -rf -- "$_rs_d" 2>/dev/null || true
      eval "F${SP}_ib=\$_ibuf"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        if ! dispatch_pending_signals_sh "$_rs_e"; then pop_sp; return 1; fi
      fi
      eval "_ibuf=\$F${SP}_ib"
      pop_sp
      mks "$_ibuf"; return 0
    fi
    push_sp
    eval "F${SP}_ib=\"\"; F${SP}_ie=\$_benv"
    while :; do
      eval "_rs_e=\$F${SP}_ie"
      if ! read_line_eintr_sh 0 "$_rs_e"; then pop_sp; return 1; fi
      _iline=$RET
      if [ "$RL_EOF" -eq 0 ]; then
        eval "F${SP}_ib=\"\${F${SP}_ib}\${_iline}\${NL}\""
      else
        if [ -n "$_iline" ]; then
          eval "F${SP}_ib=\"\${F${SP}_ib}\${_iline}\""
        fi
        break
      fi
    done
    eval "_ibuf=\$F${SP}_ib"
    pop_sp
    mks "$_ibuf"; return 0
    ;;
  load)
    req1_cap_sh "load" "fs-read" "S" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    if [ "$CALL_DEPTH" -ge 150 ]; then
      rerr "recursion depth exceeded (limit: 150)"; return 1
    fi
    if [ ! -r "$_fp" ] || [ -d "$_fp" ]; then
      rerr "load: cannot read '$_fp'"; return 1
    fi
    push_sp
    eval "F${SP}_le=\$_benv; F${SP}_lfp=\$_fp"
    if ! read_file_exact_env "$_fp" "$_benv" "load"; then pop_sp; return 1; fi
    _ld_src=$RET
    eval "_benv=\$F${SP}_le; _fp=\$F${SP}_lfp"
    pop_sp
    script_path_push_sh "$_fp"
    LOAD_DEPTH=$((LOAD_DEPTH + 1))
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=load"
    eval_program_in "$_ld_src" "$_benv"
    _ld_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    LOAD_DEPTH=$((LOAD_DEPTH - 1))
    script_path_pop_sh
    return "$_ld_rc"
    ;;
  import)
    ac 1 2 || return 1
    req_cap "fs-read" || return 1
    lget _v1 "$_al" 0
    rt "$_v1" S || return 1
    vget _imp_raw "$_v1"
    _imp_has_pfx=0; _imp_pfx=""
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      req_t "import prefix" "$_v2" S || return 1
      vget _imp_pfx "$_v2"
      _imp_has_pfx=1
    fi
    if [ -z "$_imp_raw" ]; then rerr "import: cannot read ''"; return 1; fi
    # Formal 2-root calculus (zero fallbacks):
    #   /* or X:/*  -> literal absolute path
    #   ./* or ../* -> relative to (sys/script-dir) (or CWD in -e/REPL/stdin)
    #   bare        -> strictly <sys/home>/<path>
    case $_imp_raw in
    /*|[a-zA-Z]:/*|[a-zA-Z]:\\*)
      _imp_res=$_imp_raw ;;
    ./*|../*|.|..)
      if [ "$SCRIPT_DEPTH" -gt 0 ]; then
        eval "_imp_cur=\$SCRIPT_STACK_${SCRIPT_DEPTH}"
        path_dirname_str_sh "$_imp_cur"; _imp_dir=$RET
        [ "$_imp_dir" = "/" ] && _imp_res="/$_imp_raw" || _imp_res="${_imp_dir}/${_imp_raw}"
      else
        _imp_res=$_imp_raw
      fi ;;
    *)
      sys_home_sh; _imp_hd=$RET
      [ "$_imp_hd" = "/" ] && _imp_res="/$_imp_raw" || _imp_res="${_imp_hd}/${_imp_raw}" ;;
    esac
    req_fsr "$_imp_res" 1 || return 1
    if [ ! -r "$_imp_res" ] || [ -d "$_imp_res" ]; then
      rerr "import: cannot read '$_imp_raw' (looked in '$_imp_res')"; return 1
    fi
    realpath_sh "$_imp_res"; _imp_canon=$RET
    if mget "$MOD_CACHE" "$_imp_canon"; then
      _imod=$RET
      if [ "$_imp_has_pfx" -eq 1 ]; then
        import_bind_prefix_sh "$_imod" "$_imp_pfx" "$_benv"
      fi
      RET=$_imod; return 0
    fi
    _imp_ci=1
    while [ "$_imp_ci" -le "$IMPORTING_N" ]; do
      eval "_imp_chk=\$IMPORTING_${_imp_ci}"
      if [ "$_imp_chk" = "$_imp_canon" ]; then
        rerr "import: circular dependency detected: '$_imp_canon'"; return 1
      fi
      _imp_ci=$((_imp_ci + 1))
    done
    if [ "$CALL_DEPTH" -ge 150 ] || [ "$IMPORTING_N" -ge 256 ]; then
      rerr "recursion depth exceeded (limit: 150)"; return 1
    fi
    push_sp
    eval "F${SP}_ic=\$_imp_canon; F${SP}_ir=\$_imp_raw; F${SP}_ie=\$_benv; F${SP}_ihp=\$_imp_has_pfx; F${SP}_ip=\$_imp_pfx"
    if ! read_file_exact_env "$_imp_canon" "$_benv" "import"; then pop_sp; return 1; fi
    _imp_src=$RET
    eval "_imp_canon=\$F${SP}_ic"
    env_new "$ROOT_ENV"; _imp_menv=$RET
    eval "F${SP}_im=\$_imp_menv"
    IMPORTING_N=$((IMPORTING_N + 1))
    eval "IMPORTING_${IMPORTING_N}=\$_imp_canon"
    script_path_push_sh "$_imp_canon"
    LOAD_DEPTH=$((LOAD_DEPTH + 1))
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=import"
    eval_program_in "$_imp_src" "$_imp_menv"
    _imp_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    LOAD_DEPTH=$((LOAD_DEPTH - 1))
    script_path_pop_sh
    IMPORTING_N=$((IMPORTING_N - 1))
    if [ "$_imp_rc" -ne 0 ] || [ "$ERR" -ne 0 ]; then
      pop_sp; return 1
    fi
    eval "_imp_menv=\$F${SP}_im; _imp_canon=\$F${SP}_ic; _imp_tge=\$F${SP}_ie; _imp_has_pfx=\$F${SP}_ihp; _imp_pfx=\$F${SP}_ip"
    mkl; _ikl=$RET
    _isi=1
    while [ "$_isi" -le "$SYM_N" ]; do
      eval "if [ \"\${EB_${_imp_menv}_${_isi}+set}\" = set ]; then
        _isn=\$SYM_NAME_${_isi}
        case \$_isn in _*) ;; *) mks \"\$_isn\"; lpush \"\$_ikl\" \"\$RET\" ;; esac
      fi"
      _isi=$((_isi + 1))
    done
    llen _ikn "$_ikl"; _ii=1
    while [ "$_ii" -lt "$_ikn" ]; do
      lget _icv "$_ikl" "$_ii"; vget _ics "$_icv"
      _ij=$((_ii - 1))
      while [ "$_ij" -ge 0 ]; do
        lget _ipv "$_ikl" "$_ij"; vget _ips "$_ipv"
        str_cmp "$_ips" "$_ics"
        if [ "$RET" -gt 0 ]; then
          eval "VL_${_ikl}_$((_ij + 1))=\$_ipv"
          _ij=$((_ij - 1))
        else
          break
        fi
      done
      eval "VL_${_ikl}_$((_ij + 1))=\$_icv"
      _ii=$((_ii + 1))
    done
    mkm; _imod=$RET; _ii=0
    while [ "$_ii" -lt "$_ikn" ]; do
      lget _icv "$_ikl" "$_ii"; vget _ics "$_icv"
      intern_sym "$_ics"; _isid=$RET
      eval "_imv=\$EB_${_imp_menv}_${_isid}"
      mput "$_imod" "$_ics" "$_imv"
      _ii=$((_ii + 1))
    done
    mput "$MOD_CACHE" "$_imp_canon" "$_imod"
    if [ "$_imp_has_pfx" -eq 1 ]; then
      import_bind_prefix_sh "$_imod" "$_imp_pfx" "$_imp_tge"
    fi
    pop_sp
    RET=$_imod; return 0
    ;;
  error)
    ac 1 1 || return 1
    get_v1
    v2s "$_v1" 0 || return 1
    rerr "$RET"; return 1
    ;;
  parse)
    r1 S || return 1
    vget _sv "$_v1"
    parse_program "$_sv"
    return $?
    ;;
  eval)
    ac 1 1 || return 1
    get_v1
    if [ "$CALL_DEPTH" -ge 150 ]; then
      rerr "recursion depth exceeded (limit: 150)"; return 1
    fi
    CALL_DEPTH=$((CALL_DEPTH + 1))
    eval "CALL_NAME_${CALL_DEPTH}=eval"
    eval_node "$_v1" "$_benv"
    _ev_rc=$?
    CALL_DEPTH=$((CALL_DEPTH - 1))
    return "$_ev_rc"
    ;;
  env/get)
    ac 1 2 || return 1
    req_cap "env" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _ek "$_v1"
    case $_ek in
    [a-zA-Z_]* )
      case $_ek in
      *[!a-zA-Z0-9_]*)
        if [ "$_ac" -eq 2 ]; then eval "RET=\$VL_${_al}_1"; else RET=$V_NIL; fi
        return 0
        ;;
      esac
      eval "if [ \"\${_DENV_S_${_ek}:-0}\" = 1 ]; then _ev=\$_DENV_V_${_ek}; _ef=1; else _ef=0; fi"
      if [ "$_ef" -eq 1 ]; then
        mks "$_ev"; return 0
      elif [ "$_ac" -eq 2 ]; then
        eval "RET=\$VL_${_al}_1"; return 0
      else
        RET=$V_NIL; return 0
      fi
      ;;
    *)
      if [ "$_ac" -eq 2 ]; then eval "RET=\$VL_${_al}_1"; else RET=$V_NIL; fi
      return 0
      ;;
    esac
    ;;
  fs/exists?|fs/dir?|fs/file?)
    req1_cap_sh "$_bn" "fs-read" "S" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    RET=$V_FALSE
    case $_bn in
    fs/exists?) [ -e "$_fp" ] && RET=$V_TRUE ;;
    fs/dir?)    [ -d "$_fp" ] && RET=$V_TRUE ;;
    fs/file?)   [ -f "$_fp" ] && RET=$V_TRUE ;;
    esac
    return 0
    ;;
  fs/stat)
    req1_cap_sh "fs/stat" "fs-read" "S" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    mkm; _sm=$RET
    if [ ! -e "$_fp" ]; then
      mk_bool 0; mput "$_sm" "exists" "$RET"
      mput "$_sm" "type" "$V_NIL"
      mputi "$_sm" "size" 0
      mput "$_sm" "mtime" "$V_NIL"; mput "$_sm" "mode" "$V_NIL"
      mput "$_sm" "uid" "$V_NIL"; mput "$_sm" "gid" "$V_NIL"; mput "$_sm" "links" "$V_NIL"
      RET=$_sm; return 0
    fi
    mk_bool 1; mput "$_sm" "exists" "$RET"
    if [ -d "$_fp" ]; then
      mputs "$_sm" "type" "dir"
      mputi "$_sm" "size" 0
      fs_stat_meta_sh "$_fp" "$_sm" 0 || true
    elif [ -f "$_fp" ]; then
      mputs "$_sm" "type" "file"
      mputi "$_sm" "size" 0
      if ! fs_stat_meta_sh "$_fp" "$_sm" 1; then
        _fsz=""
        if command -v wc >/dev/null 2>&1; then
          _fsz=$(wc -c < "$_fp" 2>/dev/null || true)
          str_trim_ws "$_fsz"; _fsz=$RET
        fi
        if ! is_int "$_fsz"; then
          read_file_exact "$_fp"
          _fsz=${#RET}
        fi
        mputi "$_sm" "size" "$_fsz"
      fi
    else
      mputs "$_sm" "type" "other"
      mputi "$_sm" "size" 0
      fs_stat_meta_sh "$_fp" "$_sm" 0 || true
    fi
    RET=$_sm; return 0
    ;;
  fs/read)
    req1_cap_sh "fs/read" "fs-read" "S" || return 1
    vget _fp "$_v1"
    req_fsr "$_fp" 1 || return 1
    if [ ! -r "$_fp" ] || [ -d "$_fp" ]; then
      rerr "fs/read: cannot read '$_fp'"; return 1
    fi
    read_file_exact_env "$_fp" "$_benv" "fs/read" || return 1
    mks "$RET"; return 0
    ;;
  fs/write)
    req2_cap_sh "fs/write" "fs-write" "S" "S" || return 1
    vget2 _fp "$_v1" _fc "$_v2"
    req_fsr "$_fp" 1 || return 1
    if ! { printf '%s' "$_fc" > "$_fp"; } 2>/dev/null; then
      rerr "fs/write: cannot write '$_fp'"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;
  fs/append)
    req2_cap_sh "fs/append" "fs-write" "S" "S" || return 1
    vget2 _fp "$_v1" _fc "$_v2"
    req_fsr "$_fp" 1 || return 1
    if ! { printf '%s' "$_fc" >> "$_fp"; } 2>/dev/null; then
      rerr "fs/append: cannot append '$_fp'"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;
  fs/mktemp)
    ac 0 2 || return 1
    req_cap "fs-write" || return 1
    _mt_pfx="shimu_"
    _mt_dir=0
    if [ "$_ac" -ge 1 ]; then
      get_v1
      rt "$_v1" S || return 1
      vget _mt_pfx "$_v1"
      case $_mt_pfx in
      */*|*\\*)
        rerr "fs/mktemp: prefix must not contain path separators"; return 1
        ;;
      esac
    fi
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      is_truthy "$_v2" && _mt_dir=1
    fi
    _mt_base=${TMPDIR:-}
    [ -z "$_mt_base" ] && _mt_base="/tmp"
    while [ "${#_mt_base}" -gt 1 ]; do
      case $_mt_base in */) _mt_base=${_mt_base%/} ;; *) break ;; esac
    done
    req_fsr "$_mt_base" 1 || return 1
    if [ "$_mt_base" = "/" ]; then _mt_join="/${_mt_pfx}"; else _mt_join="${_mt_base}/${_mt_pfx}"; fi
    _mt_out=""
    if command -v mktemp >/dev/null 2>&1; then
      case $_mt_join in
      -*) _mt_arg="./${_mt_join}"; _mt_strip=1 ;;
      *)  _mt_arg=$_mt_join; _mt_strip=0 ;;
      esac
      if [ "$_mt_dir" -eq 1 ]; then
        _mt_out=$(mktemp -d "${_mt_arg}XXXXXX" 2>/dev/null || true)
      else
        _mt_out=$(mktemp "${_mt_arg}XXXXXX" 2>/dev/null || true)
      fi
      if [ "$_mt_strip" -eq 1 ] && [ -n "$_mt_out" ]; then
        _mt_out=${_mt_out#./}
      fi
    fi
    if [ -z "$_mt_out" ]; then
      _mt_try=0
      while [ "$_mt_try" -lt 64 ]; do
        PROC_SEQ=$((PROC_SEQ + 1))
        _mt_cand="${_mt_join}$$_${PROC_SEQ}"
        if [ "$_mt_dir" -eq 1 ]; then
          if ( umask 077 && mkdir -- "$_mt_cand" ) 2>/dev/null; then _mt_out=$_mt_cand; break; fi
        else
          if ( umask 077; set -C; : > "$_mt_cand" ) 2>/dev/null; then _mt_out=$_mt_cand; break; fi
        fi
        _mt_try=$((_mt_try + 1))
      done
    fi
    if [ -z "$_mt_out" ]; then
      if [ "$_mt_dir" -eq 1 ]; then
        rerr "fs/mktemp: failed to create temp dir"
      else
        rerr "fs/mktemp: failed to create temp file"
      fi
      return 1
    fi
    mks "$_mt_out"; return 0
    ;;

  # ---- System & Capability Introspection ----
  sys/runtime) ac 0 0 || return 1; mks "sh"; return 0 ;;
  host/call)
    ac 2 3 || return 1
    lget _hc0 "$al" 0; req_t "host/call" "$_hc0" S || return 1
    lget _hc1 "$al" 1; req_t "host/call" "$_hc1" S || return 1
    vget _hcp "$_hc0"
    rerr "host/call: port '$_hcp' is not mounted"
    return 1
    ;;
  sys/shell)   ac 0 0 || return 1; mks "$CAP_SHELL"; return 0 ;;
  sys/os)      ac 0 0 || return 1; mks "$CAP_OS"; return 0 ;;
  sys/arch)    ac 0 0 || return 1; mks "$CAP_ARCH"; return 0 ;;
  sys/cwd)     ac 0 0 || return 1; mks "$(pwd -P)"; return 0 ;;
  sys/pid)     ac 0 0 || return 1; mki "$$"; return 0 ;;
  sys/sleep)
    r1 I || return 1
    vget _ms "$_v1"
    if [ "$_ms" -lt 0 ]; then rerr "sys/sleep: negative duration"; return 1; fi
    if [ "$_ms" -gt 0 ]; then
      if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
        push_sp
        eval "F${SP}_sr=\$_ms; F${SP}_se=\$_benv"
        while :; do
          eval "_s_rem_ms=\$F${SP}_sr; _s_env=\$F${SP}_se"
          [ "$_s_rem_ms" -le 0 ] && break
          if [ "${SIG_ANY:-0}" -ne 0 ]; then
            dispatch_pending_signals_sh "$_s_env" || { pop_sp; return 1; }
          fi
          eval "_s_rem_ms=\$F${SP}_sr"
          _s_chunk=50
          [ "$_s_rem_ms" -lt 50 ] && _s_chunk=$_s_rem_ms
          _s_cd=$(printf '0.%03d' "$_s_chunk")
          if command -v sleep >/dev/null 2>&1; then
            sleep "$_s_cd" 2>/dev/null || sleep 1 2>/dev/null || true
          elif command -v python3 >/dev/null 2>&1; then
            python3 -I -W ignore -c "import time; time.sleep($_s_cd)" 2>/dev/null || true
          else
            pop_sp; rerr "sys/sleep: sleep utility unavailable"; return 1
          fi
          eval "F${SP}_sr=\$((F${SP}_sr - _s_chunk))"
        done
        eval "_s_env=\$F${SP}_se"
        pop_sp
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          dispatch_pending_signals_sh "$_s_env" || return 1
        fi
      else
        _s_sec=$((_ms / 1000))
        _s_rem=$((_ms % 1000))
        _s_dur=$(printf '%d.%03d' "$_s_sec" "$_s_rem")
        if command -v sleep >/dev/null 2>&1; then
          sleep "$_s_dur" 2>/dev/null || sleep "$((_s_sec > 0 ? _s_sec : 1))" 2>/dev/null || true
        elif command -v python3 >/dev/null 2>&1; then
          python3 -I -W ignore -c "import time; time.sleep($_s_dur)" 2>/dev/null || true
        else
          rerr "sys/sleep: sleep utility unavailable"; return 1
        fi
      fi
    fi
    RET=$V_NIL; return 0
    ;;
  sys/time)
    ac 0 0 || return 1
    _tm=""
    if command -v date >/dev/null 2>&1; then
      _tm=$(date +%s 2>/dev/null || true)
    fi
    if is_int "$_tm"; then
      mki "$_tm"; return 0
    fi
    rerr "sys/time: date +%s unavailable"; return 1
    ;;
  sys/exit)
    ac 0 1 || return 1
    _ec=0
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" I || return 1
      vget _ec "$_v1"
      _ec=$((_ec & 255))
    fi
    if [ "${TTY_RAW_DEPTH:-0}" -gt 0 ]; then
      tty_raw_restore_sh
      tty_raw_restore_sigs_sh
    fi
    if [ "${LOCK_SP:-0}" -gt 0 ]; then
      lock_cleanup_sh
    fi
    if [ -n "${PROC_SUP_PID:-}" ] || [ -n "${PROC_SUP_DIR:-}" ]; then
      proc_sup_cleanup_sh
    fi
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      if [ "$_ec" -eq 0 ]; then
        emit_json_result 1 "$V_NIL"
      else
        emit_json_result 0 "exit $_ec"
      fi
    fi
    exit "$_ec"
    ;;
  sys/version) ac 0 0 || return 1; mks "$SHIMU_VERSION"; return 0 ;;
  sys/args)    ac 0 0 || return 1; RET=$SHIMU_ARGS_LID; return 0 ;;
  sys/script-path)
    ac 0 0 || return 1
    if [ "$SCRIPT_DEPTH" -le 0 ]; then RET=$V_NIL; return 0; fi
    eval "_sp_cur=\$SCRIPT_STACK_${SCRIPT_DEPTH}"
    mks "$_sp_cur"; return 0
    ;;
  sys/script-dir)
    ac 0 0 || return 1
    if [ "$SCRIPT_DEPTH" -le 0 ]; then RET=$V_NIL; return 0; fi
    eval "_sp_cur=\$SCRIPT_STACK_${SCRIPT_DEPTH}"
    path_dirname_str_sh "$_sp_cur"
    mks "$RET"; return 0
    ;;
  sys/main?)
    ac 0 0 || return 1
    [ "$LOAD_DEPTH" -eq 0 ] && RET=$V_TRUE || RET=$V_FALSE
    return 0
    ;;
  sys/home)
    ac 0 0 || return 1
    sys_home_sh
    mks "$RET"; return 0
    ;;
  sys/caps)    ac 0 0 || return 1; build_caps_map; return 0 ;;
  sys/api)     ac 0 0 || return 1; build_api_map; return 0 ;;
  sys/spec)    ac 0 0 || return 1; build_spec_map; return 0 ;;
  sys/cap?)
    r1 S || return 1
    vget _cn "$_v1"
    get_cap_provider "$_cn"
    if [ -n "$RET" ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;

  *)
    for _cb_fn in call_builtin_ext call_builtin_codecs call_builtin_power \
                  call_builtin_batch4 call_builtin_batch5 call_builtin_caps \
                  call_builtin_os call_builtin_archives call_builtin_compute \
                  call_builtin_polyglot call_builtin_ui call_builtin_net \
                  call_builtin_async call_builtin_crypto_io call_builtin_game_audio call_builtin_formats call_builtin_cc call_builtin_gfx; do
      "$_cb_fn" "$1" "$2" "$3"
      _cb_rc=$?
      [ "$_cb_rc" -ne 127 ] && return "$_cb_rc"
    done
    rerr "unknown builtin: $1"
    return 1
    ;;
  esac
}
