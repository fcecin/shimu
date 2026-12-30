# @doc-module Extended Pure-Core Builtins
# @doc-desc 64-bit bitwise operations, glob matching, extended list/map/string transforms, deep nested data accessors, RFC 6901 JSON Pointer, assertions, and macro expansion.
# @doc-c-peer src/c/25_builtins_ext.c
#
# @doc-group Bitwise 64-Bit Operations
# @doc-note Exact 64-bit two's-complement bitwise logic, shifts (0..63), popcount, leading-zero count (clz), and trailing-zero count (ctz).
# @doc-fns bit/and bit/or bit/xor bit/not bit/shl bit/shr bit/ushr bit/popcount bit/clz bit/ctz
# @doc-example (list (bit/and 255 15) (bit/popcount 255) (bit/shl 1 10))
#
# @doc-group Extended Strings & Glob Matching
# @doc-note String padding, truncation, reversal, byte-level conversion, {{key}} templating, and pure-core POSIX glob pattern matching (* ? [...] \).
# @doc-fns str/repeat str/pad-left str/pad-right str/pad-center str/truncate str/reverse
# @doc-fns str/byte-at str/from-bytes str/to-bytes str/template glob/match? glob/filter
# @doc-example (glob/filter "*.shimu" (list "a.shimu" "b.txt" "c.shimu"))
#
# @doc-group Extended List Utilities
# @doc-note Quantifiers, search, flattening, deduplication, rotation, grouping, indexing, chunking, zipping, partitioning, interleaving, and numeric aggregation.
# @doc-fns list/any? list/all? list/find list/find-index list/count list/flat-map
# @doc-fns list/flatten list/flatten-deep list/compact list/interpose list/unique list/dedupe
# @doc-fns list/rotate list/distinct-by list/group-by list/index-by list/chunk list/zip
# @doc-fns list/zip-with list/enumerate list/partition list/index-of list/sum list/product
# @doc-fns list/frequencies-by list/interleave
# @doc-example (list/chunk (range 1 7) 2)
#
# @doc-group Deep Data, Map Transforms & JSON Pointer
# @doc-note Immutable nested path navigation/updates (get-in, assoc-in, update, update-in), map key/value filtering and renaming, and RFC 6901 JSON Pointer lookup.
# @doc-fns get-in assoc-in update update-in select-keys omit-keys map/filter map/map-vals
# @doc-fns map/map-keys map/compact map/rename-keys json/ptr
# @doc-example (json/ptr (map "a" (list 10 20 30)) "/a/1")
#
# @doc-group Debugging, Assertions & Macro Inspection
# @doc-note Macro predicate, AST macro expansion, inline stderr debug tap (dbg), and catchable test assertions (assert, assert-eq).
# @doc-fns macro? macroexpand dbg assert assert-eq
# @doc-example (assert-eq (+ 2 2) 4 "math works")
# ---- Extended Pure-Core Builtins (Batch 1: Bitwise, Deep Data, Lists, Strings, Glob, JSON Ptr, Assert) ----

list_flatten_deep_sh() {
  # list_flatten_deep_sh <list_id> <out_id> <depth>
  if [ "$3" -ge 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "list/flatten-deep: maximum nesting depth exceeded (limit: 512)"
    return 1
  fi
  push_sp
  eval "F${SP}_xs=\$1; F${SP}_out=\$2; F${SP}_d=\$3; F${SP}_n=\$VL_$1; F${SP}_i=0"
  while f_step; do
    eval "_cxs=\$F${SP}_xs; _cout=\$F${SP}_out; _cd=\$F${SP}_d"
    f_el
    vtype _elt "$_el"
    if [ "$_elt" = "L" ]; then
      list_flatten_deep_sh "$_el" "$_cout" "$((_cd + 1))" || { pop_sp; return 1; }
    else
      lpush "$_cout" "$_el"
    fi
    f_inc_i
  done
  pop_sp; return 0
}

glob_match_sh() {
  # Iterative O(N*M) wildcard matcher: *, ?, [abc], [a-z], [!abc]/[^abc], \escape
  # glob_match_sh <pattern> <text> -> return 0 on match else 1
  _gp=$1
  _gs=$2
  _ghas_star=0
  _gstar_p=""
  _gstar_s=""
  while [ -n "$_gs" ]; do
    _gmatched=0
    if [ -n "$_gp" ]; then
      _gpr=${_gp#?}
      _gpc=${_gp%"$_gpr"}
      _gsr=${_gs#?}
      _gsc=${_gs%"$_gsr"}
      case $_gpc in
      '*')
        _gp=$_gpr
        while :; do
          case $_gp in
          '*'*) _gp=${_gp#?} ;;
          *) break ;;
          esac
        done
        _ghas_star=1
        _gstar_p=$_gp
        _gstar_s=$_gs
        continue
        ;;
      '?')
        _gp=$_gpr
        _gs=$_gsr
        continue
        ;;
      '\')
        if [ -n "$_gpr" ]; then
          _gpr2=${_gpr#?}
          _glit=${_gpr%"$_gpr2"}
          if [ "$_gsc" = "$_glit" ]; then
            _gp=$_gpr2; _gs=$_gsr; _gmatched=1
          fi
        else
          if [ "$_gsc" = '\' ]; then
            _gp=""; _gs=$_gsr; _gmatched=1
          fi
        fi
        ;;
      '[')
        # Scan for closing ']'
        _gneg=0
        _gscan=$_gpr
        case $_gscan in
        '!'*|'^'*) _gneg=1; _gscan=${_gscan#?} ;;
        esac
        _gfirst=1
        _gfound_end=0
        _gin=0
        _gsco=$(printf '%d' "'$_gsc")
        while [ -n "$_gscan" ]; do
          _gcr=${_gscan#?}
          _gcc=${_gscan%"$_gcr"}
          if [ "$_gcc" = ']' ] && [ "$_gfirst" -eq 0 ]; then
            _gfound_end=1
            _gafter=$_gcr
            break
          fi
          _gfirst=0
          _gscan=$_gcr
          # Check for range a-b
          case $_gscan in
          '-'?*)
            _gnextr=${_gscan#?}
            _gnextr2=${_gnextr#?}
            _gnextc=${_gnextr%"$_gnextr2"}
            if [ "$_gnextc" != ']' ]; then
              _glo=$(printf '%d' "'$_gcc")
              _ghi=$(printf '%d' "'$_gnextc")
              if [ "$_gsco" -ge "$_glo" ] && [ "$_gsco" -le "$_ghi" ]; then
                _gin=1
              fi
              _gscan=$_gnextr2
              continue
            fi
            ;;
          esac
          [ "$_gsc" = "$_gcc" ] && _gin=1
        done
        if [ "$_gfound_end" -eq 1 ]; then
          if [ "$_gneg" -eq 1 ]; then
            [ "$_gin" -eq 0 ] && _gmatched=1
          else
            [ "$_gin" -eq 1 ] && _gmatched=1
          fi
          if [ "$_gmatched" -eq 1 ]; then
            _gp=$_gafter; _gs=$_gsr
          fi
        else
          # Unclosed '[' matches literal '['
          if [ "$_gsc" = '[' ]; then
            _gp=$_gpr; _gs=$_gsr; _gmatched=1
          fi
        fi
        ;;
      *)
        if [ "$_gsc" = "$_gpc" ]; then
          _gp=$_gpr; _gs=$_gsr; _gmatched=1
        fi
        ;;
      esac
    fi
    if [ "$_gmatched" -eq 1 ]; then
      continue
    fi
    if [ "$_ghas_star" -eq 1 ]; then
      _gstar_s=${_gstar_s#?}
      _gp=$_gstar_p
      _gs=$_gstar_s
      continue
    fi
    return 1
  done
  while :; do
    case $_gp in
    '*'*) _gp=${_gp#?} ;;
    *) break ;;
    esac
  done
  [ -z "$_gp" ] && return 0 || return 1
}

get_in_raw() {
  # get_in_raw <data_vid> <path_lid> -> RET=val_id, return 0 if found else 1
  _gi_cur=$1
  _gi_pl=$2
  llen _gi_pn "$_gi_pl"
  _gi_i=0
  while [ "$_gi_i" -lt "$_gi_pn" ]; do
    lget _gi_k "$_gi_pl" "$_gi_i"
    vtype _gi_ct "$_gi_cur"
    if [ "$_gi_ct" = "M" ]; then
      v2s "$_gi_k" 0 || return 1
      if ! mget "$_gi_cur" "$RET"; then
        return 1
      fi
      _gi_cur=$RET
    elif [ "$_gi_ct" = "L" ]; then
      vtype _gi_kt "$_gi_k"
      if [ "$_gi_kt" != "I" ]; then return 1; fi
      eval "_gi_idx=\$VV_$_gi_k; _gi_ln=\$VL_$_gi_cur"
      [ "$_gi_idx" -lt 0 ] && _gi_idx=$((_gi_ln + _gi_idx))
      if [ "$_gi_idx" -lt 0 ] || [ "$_gi_idx" -ge "$_gi_ln" ]; then return 1; fi
      lget _gi_cur "$_gi_cur" "$_gi_idx"
    else
      return 1
    fi
    _gi_i=$((_gi_i + 1))
  done
  RET=$_gi_cur
  return 0
}

update_in_get_sh() {
  # update_in_get_sh <caller> <data_vid> <path_lid> -> RET=old_val_id (validates containers/indices before calling fn)
  _ui_caller=$1; _ui_cur=$2; _ui_pl=$3
  llen _ui_pn "$_ui_pl"
  _ui_i=0
  while [ "$_ui_i" -lt "$_ui_pn" ]; do
    if [ "$_ui_i" -ge 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
      rerr "${_ui_caller}: maximum nesting depth exceeded (limit: 512)"; return 1
    fi
    lget _ui_k "$_ui_pl" "$_ui_i"
    vtype _ui_ct "$_ui_cur"
    if [ "$_ui_ct" = "N" ]; then
      v2s "$_ui_k" 0 || return 1
      _ui_cur=$V_NIL
    elif [ "$_ui_ct" = "M" ]; then
      v2s "$_ui_k" 0 || return 1
      if mget "$_ui_cur" "$RET"; then _ui_cur=$RET; else _ui_cur=$V_NIL; fi
    elif [ "$_ui_ct" = "L" ]; then
      req_t "${_ui_caller} list index" "$_ui_k" "I" || return 1
      eval "_ui_idx=\$VV_$_ui_k; _ui_ln=\$VL_$_ui_cur"
      [ "$_ui_idx" -lt 0 ] && _ui_idx=$((_ui_ln + _ui_idx))
      if [ "$_ui_idx" -lt 0 ] || [ "$_ui_idx" -ge "$_ui_ln" ]; then
        rerr "${_ui_caller}: list index out of bounds"; return 1
      fi
      lget _ui_cur "$_ui_cur" "$_ui_idx"
    else
      rerr "${_ui_caller}: cannot traverse non-container"; return 1
    fi
    _ui_i=$((_ui_i + 1))
  done
  RET=$_ui_cur; return 0
}

assoc_in_rec() {
  # assoc_in_rec <data_vid> <path_lid> <path_idx> <path_len> <val_vid> -> RET
  if [ "$3" -ge 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "assoc-in: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  _ai_cur=$1
  _ai_pl=$2
  _ai_idx=$3
  _ai_plen=$4
  _ai_val=$5
  lget _ai_k "$_ai_pl" "$_ai_idx"
  vtype _ai_ct "$_ai_cur"
  if [ "$_ai_ct" = "N" ]; then
    mkm; _ai_cur=$RET; _ai_ct="M"
  fi
  if [ "$_ai_ct" = "M" ]; then
    v2s "$_ai_k" 0 || return 1
    _ai_ks=$RET
    if [ $((_ai_idx + 1)) -eq "$_ai_plen" ]; then
      _ai_newv=$_ai_val
    else
      if mget "$_ai_cur" "$_ai_ks"; then
        _ai_sub=$RET
      else
        mkm; _ai_sub=$RET
      fi
      push_sp
      eval "F${SP}_cur=\$_ai_cur; F${SP}_ks=\$_ai_ks"
      assoc_in_rec "$_ai_sub" "$_ai_pl" "$((_ai_idx + 1))" "$_ai_plen" "$_ai_val" || { pop_sp; return 1; }
      _ai_newv=$RET
      eval "_ai_cur=\$F${SP}_cur; _ai_ks=\$F${SP}_ks"
      pop_sp
    fi
    mkm; _ai_rm=$RET
    eval "_ai_mn=\$VM_$_ai_cur"; _ai_j=0
    while [ "$_ai_j" -lt "$_ai_mn" ]; do
      eval "_ai_mk=\$VMK_${_ai_cur}_${_ai_j}; _ai_mv=\$VMV_${_ai_cur}_${_ai_j}"
      mput "$_ai_rm" "$_ai_mk" "$_ai_mv"
      _ai_j=$((_ai_j + 1))
    done
    mput "$_ai_rm" "$_ai_ks" "$_ai_newv"
    RET=$_ai_rm; return 0
  elif [ "$_ai_ct" = "L" ]; then
    req_t "assoc-in list index" "$_ai_k" "I" || return 1
    eval "_ai_li=\$VV_$_ai_k; _ai_ln=\$VL_$_ai_cur"
    [ "$_ai_li" -lt 0 ] && _ai_li=$((_ai_ln + _ai_li))
    if [ "$_ai_li" -lt 0 ] || [ "$_ai_li" -ge "$_ai_ln" ]; then
      rerr "assoc-in: list index out of bounds"; return 1
    fi
    if [ $((_ai_idx + 1)) -eq "$_ai_plen" ]; then
      _ai_newv=$_ai_val
    else
      lget _ai_sub "$_ai_cur" "$_ai_li"
      push_sp
      eval "F${SP}_cur=\$_ai_cur; F${SP}_li=\$_ai_li; F${SP}_ln=\$_ai_ln"
      assoc_in_rec "$_ai_sub" "$_ai_pl" "$((_ai_idx + 1))" "$_ai_plen" "$_ai_val" || { pop_sp; return 1; }
      _ai_newv=$RET
      eval "_ai_cur=\$F${SP}_cur; _ai_li=\$F${SP}_li; _ai_ln=\$F${SP}_ln"
      pop_sp
    fi
    mkl; _ai_rl=$RET; _ai_j=0
    while [ "$_ai_j" -lt "$_ai_ln" ]; do
      if [ "$_ai_j" -eq "$_ai_li" ]; then
        lpush "$_ai_rl" "$_ai_newv"
      else
        lget _ai_el "$_ai_cur" "$_ai_j"
        lpush "$_ai_rl" "$_ai_el"
      fi
      _ai_j=$((_ai_j + 1))
    done
    RET=$_ai_rl; return 0
  else
    rerr "assoc-in: cannot traverse non-container"; return 1
  fi
}

str_times_sh() {
  # str_times_sh <str> <count> -> RET = the string <count> times. The number of steps is log2(count).
  _stm_c=$1; _stm_n=$2; _stm_o=""
  while [ "$_stm_n" -gt 0 ]; do
    if [ $((_stm_n % 2)) -eq 1 ]; then _stm_o="${_stm_o}${_stm_c}"; fi
    _stm_n=$((_stm_n / 2))
    if [ "$_stm_n" -gt 0 ]; then _stm_c="${_stm_c}${_stm_c}"; fi
  done
  RET=$_stm_o
}

call_builtin_ext() {
  # call_builtin_ext <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Macros ----
  macro?)
    ac 1 1 || return 1
    get_v1
    vtype _vt "$_v1"
    [ "$_vt" = "X" ] && RET=$V_TRUE || RET=$V_FALSE
    return 0
    ;;
  macroexpand)
    ac 1 1 || return 1
    get_v1
    macroexpand_form "$_v1" "$_benv"
    return $?
    ;;

  # ---- Bitwise (64-bit, zero forks) ----
  bit/and|bit/or|bit/xor)
    r2 I I || return 1
    vget2 _n1 "$_v1" _n2 "$_v2"
    case $_bn in
    bit/and) mki "$((_n1 & _n2))" ;;
    bit/or)  mki "$((_n1 | _n2))" ;;
    bit/xor) mki "$((_n1 ^ _n2))" ;;
    esac
    return 0
    ;;
  bit/not)
    r1 I || return 1
    vget _n1 "$_v1"
    mki "$((~_n1))"; return 0
    ;;
  bit/shl|bit/shr|bit/ushr)
    r2 I I || return 1
    vget2 _n1 "$_v1" _n2 "$_v2"
    if [ "$_n2" -lt 0 ] || [ "$_n2" -gt 63 ]; then
      rerr "$_bn: shift count out of range (0..63)"; return 1
    fi
    case $_bn in
    bit/shl) mki "$((_n1 << _n2))" ;;
    bit/shr) mki "$((_n1 >> _n2))" ;;
    bit/ushr)
      if [ "$_n2" -eq 0 ] || [ "$_n1" -ge 0 ]; then
        mki "$((_n1 >> _n2))"
      else
        mki "$(( ((_n1 >> 1) & 9223372036854775807) >> (_n2 - 1) ))"
      fi
      ;;
    esac
    return 0
    ;;
  bit/popcount)
    r1 I || return 1
    vget _bp_n "$_v1"
    if [ "$_bp_n" -lt 0 ]; then _bp_c=1; _bp_u=$((_bp_n & 9223372036854775807)); else _bp_c=0; _bp_u=$_bp_n; fi
    while [ "$_bp_u" -ne 0 ]; do _bp_u=$((_bp_u & (_bp_u - 1))); _bp_c=$((_bp_c + 1)); done
    mki "$_bp_c"; return 0
    ;;
  bit/clz|bit/ctz)
    r1 I || return 1
    vget _bp_n "$_v1"
    if [ "$_bp_n" -eq 0 ]; then mki 64; return 0; fi
    if [ "$_bn" = "bit/clz" ]; then
      if [ "$_bp_n" -lt 0 ]; then mki 0; return 0; fi
      _bp_c=1
      while [ $((_bp_n & 4611686018427387904)) -eq 0 ]; do _bp_n=$((_bp_n << 1)); _bp_c=$((_bp_c + 1)); done
    else
      _bp_c=0
      while [ $((_bp_n & 1)) -eq 0 ]; do _bp_n=$((_bp_n >> 1)); _bp_c=$((_bp_c + 1)); done
    fi
    mki "$_bp_c"; return 0
    ;;

  # ---- Deep Data Wrangling ----
  get-in)
    ac 2 3 || return 1
    get_v12
    rt "$_v2" L || return 1
    if get_in_raw "$_v1" "$_v2"; then
      return 0
    elif [ "$ERR" -ne 0 ]; then
      return 1
    elif [ "$_ac" -eq 3 ]; then
      eval "RET=\$VL_${_al}_2"; return 0
    else
      RET=$V_NIL; return 0
    fi
    ;;
  assoc-in)
    ac 3 3 || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    rt "$_v2" L || return 1
    llen _pn "$_v2"
    if [ "$_pn" -eq 0 ]; then rerr "assoc-in: path must not be empty"; return 1; fi
    assoc_in_rec "$_v1" "$_v2" 0 "$_pn" "$_v3"
    return $?
    ;;
  update|update-in)
    ac 3 3 || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    if [ "$_bn" = "update" ]; then
      mkl; _upath=$RET; lpush "$_upath" "$_v2"; _pn=1
    else
      rt "$_v2" L || return 1
      _upath=$_v2; llen _pn "$_upath"
      if [ "$_pn" -eq 0 ]; then rerr "update-in: path must not be empty"; return 1; fi
    fi
    req_fn "$_bn" "$_v3" || return 1
    update_in_get_sh "$_bn" "$_v1" "$_upath" || return 1
    _uold=$RET
    push_sp
    eval "F${SP}_d=\$_v1; F${SP}_p=\$_upath; F${SP}_pn=\$_pn"
    mkl; _uargs=$RET; lpush "$_uargs" "$_uold"
    callv "$_v3" "$_uargs" "$_benv"
    pop_stop && return $((ERR != 0))
    _unew=$RET
    eval "_ud=\$F${SP}_d; _up=\$F${SP}_p; _upn=\$F${SP}_pn"
    pop_sp
    assoc_in_rec "$_ud" "$_up" 0 "$_upn" "$_unew"
    return $?
    ;;
  select-keys)
    r2 M L || return 1
    push_sp
    mkm
    eval "F${SP}_m=\$_v1; F${SP}_ks=\$_v2; F${SP}_out=\$RET; F${SP}_n=\$VL_$_v2; F${SP}_i=0"
    while f_step; do
      eval "_cm=\$F${SP}_m; _cks=\$F${SP}_ks"
      lget _kv "$_cks" "$_ci"
      v2s "$_kv" 0 || { pop_sp; return 1; }
      _ks=$RET
      if mget "$_cm" "$_ks"; then
        _mv=$RET
        eval "_cout=\$F${SP}_out"
        mput "$_cout" "$_ks" "$_mv"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  omit-keys)
    r2 M L || return 1
    push_sp
    mkm; _omit_set=$RET
    eval "F${SP}_m=\$_v1; F${SP}_ks=\$_v2; F${SP}_set=\$_omit_set; F${SP}_kn=\$VL_$_v2; F${SP}_i=0"
    while :; do
      eval "_ci=\$F${SP}_i; _cn=\$F${SP}_kn"
      [ "$_ci" -ge "$_cn" ] && break
      eval "_cks=\$F${SP}_ks; _cset=\$F${SP}_set"
      lget _kv "$_cks" "$_ci"
      v2s "$_kv" 0 || { pop_sp; return 1; }
      mput "$_cset" "$RET" "$V_TRUE"
      f_inc_i
    done
    mkm; _out=$RET
    eval "_cm=\$F${SP}_m; _cset=\$F${SP}_set"
    eval "_ok_mn=\$VM_$_cm"; _ok_j=0
    while [ "$_ok_j" -lt "$_ok_mn" ]; do
      eval "_ok_mk=\$VMK_${_cm}_${_ok_j}; _ok_mv=\$VMV_${_cm}_${_ok_j}"
      if ! mget "$_cset" "$_ok_mk"; then
        mput "$_out" "$_ok_mk" "$_ok_mv"
      fi
      _ok_j=$((_ok_j + 1))
    done
    pop_sp; RET=$_out; return 0
    ;;
  map/filter)
    ac 2 2 || return 1
    eval "_fn=\$VL_${_al}_0; _m=\$VL_${_al}_1"
    req_fn "map/filter" "$_fn" || return 1
    rt "$_m" M || return 1
    push_sp
    mkm
    eval "F${SP}_fn=\$_fn; F${SP}_m=\$_m; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VM_$_m; F${SP}_i=0"
    while f_step; do
      eval "_cm=\$F${SP}_m; _cfn=\$F${SP}_fn; _cenv=\$F${SP}_env"
      eval "_mfk=\$VMK_${_cm}_${_ci}; _mfv=\$VMV_${_cm}_${_ci}"
      eval "F${SP}_mk=\$_mfk; F${SP}_mv=\$_mfv"
      mkl; _two=$RET
      lpushs "$_two" "$_mfk"
      lpush "$_two" "$_mfv"
      callv "$_cfn" "$_two" "$_cenv"
      pop_stop && return $((ERR != 0))
      if is_truthy "$RET"; then
        eval "_cout=\$F${SP}_out; _cmk=\$F${SP}_mk; _cmv=\$F${SP}_mv"
        mput "$_cout" "$_cmk" "$_cmv"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  map/map-vals|map/map-keys)
    ac 2 2 || return 1
    eval "_fn=\$VL_${_al}_0; _m=\$VL_${_al}_1"
    req_fn "$_bn" "$_fn" || return 1
    rt "$_m" M || return 1
    push_sp
    mkm
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_m=\$_m; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VM_$_m; F${SP}_i=0"
    while f_step; do
      eval "_cbn=\$F${SP}_bn; _cm=\$F${SP}_m; _cfn=\$F${SP}_fn; _cenv=\$F${SP}_env"
      eval "_mmk=\$VMK_${_cm}_${_ci}; _mmv=\$VMV_${_cm}_${_ci}"
      eval "F${SP}_mk=\$_mmk; F${SP}_mv=\$_mmv"
      mkl; _one=$RET
      if [ "$_cbn" = "map/map-keys" ]; then
        lpushs "$_one" "$_mmk"
      else
        lpush "$_one" "$_mmv"
      fi
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_cbn=\$F${SP}_bn; _cout=\$F${SP}_out; _cmk=\$F${SP}_mk; _cmv=\$F${SP}_mv"
      if [ "$_cbn" = "map/map-keys" ]; then
        v2s "$RET" 0 || { pop_sp; return 1; }
        mput "$_cout" "$RET" "$_cmv"
      else
        mput "$_cout" "$_cmk" "$RET"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  map/compact)
    r1 M || return 1
    mkm; _mc_out=$RET; eval "_mc_n=\$VM_$_v1"; _mc_i=0
    while [ "$_mc_i" -lt "$_mc_n" ]; do
      eval "_mc_k=\$VMK_${_v1}_${_mc_i}; _mc_v=\$VMV_${_v1}_${_mc_i}"
      vtype _mc_t "$_mc_v"
      [ "$_mc_t" != "N" ] && mput "$_mc_out" "$_mc_k" "$_mc_v"
      _mc_i=$((_mc_i + 1))
    done
    RET=$_mc_out; return 0
    ;;
  map/rename-keys)
    r2 M M || return 1
    _rk_m=$_v1; _rk_km=$_v2
    mkm; _rk_out=$RET; eval "_rk_n=\$VM_$_rk_m"; _rk_i=0
    while [ "$_rk_i" -lt "$_rk_n" ]; do
      eval "_rk_k=\$VMK_${_rk_m}_${_rk_i}; _rk_v=\$VMV_${_rk_m}_${_rk_i}"
      if mget "$_rk_km" "$_rk_k"; then
        v2s "$RET" 0 || return 1
        _rk_nk=$RET
      else
        _rk_nk=$_rk_k
      fi
      mput "$_rk_out" "$_rk_nk" "$_rk_v"
      _rk_i=$((_rk_i + 1))
    done
    RET=$_rk_out; return 0
    ;;

  # ---- Extended List Operations ----
  list/any?|list/all?)
    req2_fl_sh "$_bn" || return 1
    push_sp
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _cfn=\$F${SP}_fn; _cenv=\$F${SP}_env; _cbn=\$F${SP}_bn"
      mkl; _one=$RET
      f_el
      lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_cbn=\$F${SP}_bn"
      if [ "$_cbn" = "list/any?" ]; then
        if is_truthy "$RET"; then pop_sp; RET=$V_TRUE; return 0; fi
      else
        if ! is_truthy "$RET"; then pop_sp; RET=$V_FALSE; return 0; fi
      fi
      f_inc_i
    done
    eval "_cbn=\$F${SP}_bn"
    pop_sp
    [ "$_cbn" = "list/any?" ] && RET=$V_FALSE || RET=$V_TRUE
    return 0
    ;;
  list/find|list/find-index|list/count)
    if [ "$_bn" = "list/find" ]; then ac 2 3 || return 1
    else ac 2 2 || return 1; fi
    eval "_fn=\$VL_${_al}_0; _xs=\$VL_${_al}_1"
    req_fn "$_bn" "$_fn" || return 1
    rt "$_xs" L || return 1
    if [ "$_ac" -eq 3 ]; then eval "_def=\$VL_${_al}_2"; else _def=$V_NIL; fi
    push_sp
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_def=\$_def; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0; F${SP}_cnt=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      if is_truthy "$RET"; then
        eval "_cbn=\$F${SP}_bn"
        if [ "$_cbn" = "list/find" ]; then
          eval "RET=\$F${SP}_el"; pop_sp; return 0
        elif [ "$_cbn" = "list/find-index" ]; then
          eval "_ci=\$F${SP}_i"; pop_sp; mki "$_ci"; return 0
        else
          eval "F${SP}_cnt=\$((F${SP}_cnt + 1))"
        fi
      fi
      f_inc_i
    done
    eval "_cbn=\$F${SP}_bn; _ccnt=\$F${SP}_cnt; _cdef=\$F${SP}_def"
    pop_sp
    if [ "$_cbn" = "list/find" ]; then RET=$_cdef
    elif [ "$_cbn" = "list/find-index" ]; then mki -1
    else mki "$_ccnt"; fi
    return 0
    ;;
  list/flat-map)
    req2_fl_sh "list/flat-map" || return 1
    push_sp
    mkl
    eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      mkl; _one=$RET
      f_el
      lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      _sub=$RET
      req_t "list/flat-map result" "$_sub" "L" || { pop_sp; return 1; }
      eval "_cout=\$F${SP}_out; _subn=\$VL_$_sub"
      _j=0
      while [ "$_j" -lt "$_subn" ]; do
        lget _sel "$_sub" "$_j"
        lpush "$_cout" "$_sel"
        _j=$((_j + 1))
      done
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/flatten)
    r1 L || return 1
    _xs=$_v1
    mkl; _rl=$RET
    llen _ln "$_xs"; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      lget _el "$_xs" "$_i"
      vtype _elt "$_el"
      if [ "$_elt" = "L" ]; then
        llen _sn "$_el"; _j=0
        while [ "$_j" -lt "$_sn" ]; do
          lget _sel "$_el" "$_j"
          lpush "$_rl" "$_sel"
          _j=$((_j + 1))
        done
      else
        lpush "$_rl" "$_el"
      fi
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/flatten-deep)
    r1 L || return 1
    mkl; _fd_out=$RET
    list_flatten_deep_sh "$_v1" "$_fd_out" 0 || return 1
    RET=$_fd_out; return 0
    ;;
  list/compact)
    r1 L || return 1
    _xs=$_v1; mkl; _rl=$RET; llen _ln "$_xs"; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      lget _el "$_xs" "$_i"
      is_truthy "$_el" && lpush "$_rl" "$_el"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/interpose)
    ac 2 2 || return 1
    eval "_fn=\$VL_${_al}_0; _xs=\$VL_${_al}_1"
    rt "$_xs" L || return 1
    mkl; _rl=$RET
    llen _ln "$_xs"; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      [ "$_i" -gt 0 ] && lpush "$_rl" "$_fn"
      lget _el "$_xs" "$_i"
      lpush "$_rl" "$_el"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/unique)
    r1 L || return 1
    _xs=$_v1
    push_sp
    mkl
    eval "F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _cout=\$F${SP}_out"
      f_el
      eval "F${SP}_el=\$_el; F${SP}_on=\$VL_$_cout; F${SP}_j=0; F${SP}_dup=0"
      while :; do
        eval "_cj=\$F${SP}_j; _con=\$F${SP}_on"
        [ "$_cj" -ge "$_con" ] && break
        eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
        lget _oel "$_cout" "$_cj"
        if veq "$_cel" "$_oel"; then
          eval "F${SP}_dup=1"
          break
        fi
        pop_err && return 1
        eval "F${SP}_j=\$((F${SP}_j + 1))"
      done
      eval "_dup=\$F${SP}_dup"
      if [ "$_dup" -eq 0 ]; then
        eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
        lpush "$_cout" "$_cel"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/dedupe)
    r1 L || return 1
    _xs=$_v1; push_sp; mkl
    eval "F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_n=\$VL_$_xs; F${SP}_i=0; F${SP}_has=0; F${SP}_prev=0"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _chas=\$F${SP}_has; _cprev=\$F${SP}_prev"
      f_el
      eval "F${SP}_el=\$_el"
      _dd_keep=1
      if [ "$_chas" -eq 1 ]; then
        if veq "$_el" "$_cprev"; then _dd_keep=0; else pop_err && return 1; fi
      fi
      if [ "$_dd_keep" -eq 1 ]; then
        eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
        lpush "$_cout" "$_cel"
        eval "F${SP}_prev=\$_cel; F${SP}_has=1"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/rotate)
    r2 L I || return 1
    llen _lr_n "$_v1"; vget _lr_k "$_v2"
    mkl; _lr_out=$RET
    if [ "$_lr_n" -gt 0 ]; then
      _lr_r=$((_lr_k % _lr_n))
      [ "$_lr_r" -lt 0 ] && _lr_r=$((_lr_r + _lr_n))
      _lr_i=0
      while [ "$_lr_i" -lt "$_lr_n" ]; do
        lget _lr_el "$_v1" "$(( (_lr_i + _lr_r) % _lr_n ))"
        lpush "$_lr_out" "$_lr_el"
        _lr_i=$((_lr_i + 1))
      done
    fi
    RET=$_lr_out; return 0
    ;;
  list/distinct-by)
    req2_fl_sh "list/distinct-by" || return 1
    push_sp
    mkl; _lo=$RET
    mkl; _lk=$RET
    eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_out=\$_lo; F${SP}_seen=\$_lk; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "F${SP}_kv=\$RET"
      eval "_cseen=\$F${SP}_seen"
      eval "F${SP}_sn=\$VL_$_cseen; F${SP}_j=0; F${SP}_dup=0"
      while :; do
        eval "_cj=\$F${SP}_j; _csn=\$F${SP}_sn"
        [ "$_cj" -ge "$_csn" ] && break
        eval "_cseen=\$F${SP}_seen; _ckv=\$F${SP}_kv"
        lget _sk "$_cseen" "$_cj"
        if veq "$_ckv" "$_sk"; then
          eval "F${SP}_dup=1"; break
        fi
        pop_err && return 1
        eval "F${SP}_j=\$((F${SP}_j + 1))"
      done
      eval "_dup=\$F${SP}_dup"
      if [ "$_dup" -eq 0 ]; then
        eval "_cout=\$F${SP}_out; _cseen=\$F${SP}_seen; _cel=\$F${SP}_el; _ckv=\$F${SP}_kv"
        lpush "$_cseen" "$_ckv"
        lpush "$_cout" "$_cel"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/group-by|list/index-by)
    req2_fl_sh "$_bn" || return 1
    push_sp
    mkm
    eval "F${SP}_bn=\$_bn; F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      v2s "$RET" 0 || { pop_sp; return 1; }
      _gk=$RET
      eval "_cbn=\$F${SP}_bn; _cout=\$F${SP}_out; _cel=\$F${SP}_el"
      if [ "$_cbn" = "list/index-by" ]; then
        mput "$_cout" "$_gk" "$_cel"
      else
        if mget "$_cout" "$_gk"; then _gl=$RET
        else mkl; _gl=$RET; mput "$_cout" "$_gk" "$_gl"; fi
        lpush "$_gl" "$_cel"
      fi
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/chunk)
    r2 L I || return 1
    _xs=$_v1; eval "_sz=\$VV_$_v2; _ln=\$VL_$_xs"
    if [ "$_sz" -le 0 ]; then rerr "list/chunk: size must be > 0"; return 1; fi
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      mkl; _ch=$RET; _k=0
      while [ "$_k" -lt "$_sz" ] && [ "$_i" -lt "$_ln" ]; do
        lget _el "$_xs" "$_i"
        lpush "$_ch" "$_el"
        _i=$((_i + 1)); _k=$((_k + 1))
      done
      lpush "$_rl" "$_ch"
    done
    RET=$_rl; return 0
    ;;
  list/zip)
    r2 L L || return 1
    _x1=$_v1; _x2=$_v2; eval "_n1=\$VL_$_x1; _n2=\$VL_$_x2"
    [ "$_n1" -lt "$_n2" ] && _mn=$_n1 || _mn=$_n2
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_mn" ]; do
      mkl; _pair=$RET
      eval "_e1=\$VL_${_x1}_${_i}; _e2=\$VL_${_x2}_${_i}"
      lpush "$_pair" "$_e1"
      lpush "$_pair" "$_e2"
      lpush "$_rl" "$_pair"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/zip-with)
    ac 3 3 || return 1
    eval "_fn=\$VL_${_al}_0; _xs=\$VL_${_al}_1; _ys=\$VL_${_al}_2"
    req_fn "list/zip-with" "$_fn" || return 1
    rt "$_xs" L || return 1
    rt "$_ys" L || return 1
    eval "_nx=\$VL_$_xs; _ny=\$VL_$_ys"
    _n=$_nx; [ "$_ny" -lt "$_n" ] && _n=$_ny
    push_sp
    mkl
    eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_ys=\$_ys; F${SP}_out=\$RET; F${SP}_env=\$_benv; F${SP}_n=\$_n; F${SP}_i=0"
    while f_step; do
      f_xfe
      eval "_cys=\$F${SP}_ys"
      eval "_ex=\$VL_${_cxs}_${_ci}; _ey=\$VL_${_cys}_${_ci}"
      mkl; _two=$RET; lpush "$_two" "$_ex"; lpush "$_two" "$_ey"
      callv "$_cfn" "$_two" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_cout=\$F${SP}_out"
      lpush "$_cout" "$RET"
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  list/enumerate)
    r1 L || return 1
    _xs=$_v1; llen _ln "$_xs"
    mkl; _rl=$RET; _i=0
    while [ "$_i" -lt "$_ln" ]; do
      mkl; _pair=$RET
      lpushi "$_pair" "$_i"
      lget _el "$_xs" "$_i"
      lpush "$_pair" "$_el"
      lpush "$_rl" "$_pair"
      _i=$((_i + 1))
    done
    RET=$_rl; return 0
    ;;
  list/partition)
    req2_fl_sh "list/partition" || return 1
    push_sp
    mkl; _yes=$RET
    mkl; _no=$RET
    eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_yes=\$_yes; F${SP}_no=\$_no; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      f_xfe
      f_el
      eval "F${SP}_el=\$_el"
      mkl; _one=$RET; lpush "$_one" "$_el"
      callv "$_cfn" "$_one" "$_cenv"
      pop_stop && return $((ERR != 0))
      eval "_cel=\$F${SP}_el"
      if is_truthy "$RET"; then
        eval "_cy=\$F${SP}_yes"; lpush "$_cy" "$_cel"
      else
        eval "_cn2=\$F${SP}_no"; lpush "$_cn2" "$_cel"
      fi
      f_inc_i
    done
    eval "_cy=\$F${SP}_yes; _cn2=\$F${SP}_no"
    pop_sp
    mkl; _res=$RET
    lpush "$_res" "$_cy"
    lpush "$_res" "$_cn2"
    RET=$_res; return 0
    ;;
  list/index-of)
    ac 2 2 || return 1
    eval "_xs=\$VL_${_al}_0; _nd=\$VL_${_al}_1"
    rt "$_xs" L || return 1
    push_sp
    eval "F${SP}_xs=\$_xs; F${SP}_nd=\$_nd; F${SP}_n=\$VL_$_xs; F${SP}_i=0"
    while f_step; do
      eval "_cxs=\$F${SP}_xs; _cnd=\$F${SP}_nd"
      f_el
      if veq "$_el" "$_cnd"; then
        eval "_fi=\$F${SP}_i"
        pop_sp; mki "$_fi"; return 0
      fi
      pop_err && return 1
      f_inc_i
    done
    pop_sp; mki -1; return 0
    ;;
  list/sum|list/product)
    r1 L || return 1
    _xs=$_v1; llen _ln "$_xs"; _i=0
    if [ "$_bn" = "list/product" ]; then _acc=1; else _acc=0; fi
    while [ "$_i" -lt "$_ln" ]; do
      lget _el "$_xs" "$_i"
      rt "$_el" I || return 1
      vget _n "$_el"
      if [ "$_bn" = "list/product" ]; then _acc=$((_acc * _n)); else _acc=$((_acc + _n)); fi
      _i=$((_i + 1))
    done
    mki "$_acc"; return 0
    ;;

  # ---- Extended String, Byte, Template, Glob, JSON Pointer ----
  str/repeat)
    r2 S I || return 1
    vget2 _s "$_v1" _cnt "$_v2"
    _out=""
    if [ "$_cnt" -gt 0 ] && [ -n "$_s" ]; then
      _sr_sl=${#_s}
      if [ "$_cnt" -gt $((16777216 / _sr_sl)) ]; then
        rerr "str/repeat: output size exceeds limit (16777216 bytes)"; return 1
      fi
      str_times_sh "$_s" "$_cnt"; _out=$RET
    fi
    mks "$_out"; return 0
    ;;
  str/pad-left|str/pad-right|str/pad-center)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" I || return 1
    _pch=" "
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" S || return 1
      vget _pch "$_v3"
      if [ -z "$_pch" ]; then rerr "$_bn: pad string must not be empty"; return 1; fi
    fi
    vget2 _sv "$_v1" _w "$_v2"
    _slen=${#_sv}
    if [ "$_w" -gt 16777216 ]; then rerr "$_bn: width exceeds limit (16777216)"; return 1; fi
    if [ "$_slen" -ge "$_w" ]; then mks "$_sv"; return 0; fi
    _need=$((_w - _slen))
    if [ "$_bn" = "str/pad-center" ]; then
      _ln=$((_need / 2)); _rn=$((_need - _ln))
    elif [ "$_bn" = "str/pad-left" ]; then
      _ln=$_need; _rn=0
    else
      _ln=0; _rn=$_need
    fi
    str_times_sh "$_pch" $(((_ln + ${#_pch} - 1) / ${#_pch})); _lp=$RET
    if [ "${#_lp}" -gt "$_ln" ]; then str_drop_back "$_lp" "$((${#_lp} - _ln))"; _lp=$RET; fi
    str_times_sh "$_pch" $(((_rn + ${#_pch} - 1) / ${#_pch})); _rp=$RET
    if [ "${#_rp}" -gt "$_rn" ]; then str_drop_back "$_rp" "$((${#_rp} - _rn))"; _rp=$RET; fi
    mks "${_lp}${_sv}${_rp}"; return 0
    ;;
  str/truncate)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" I || return 1
    _tr_el="..."
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"; rt "$_v3" S || return 1
      vget _tr_el "$_v3"
    fi
    vget2 _tr_s "$_v1" _tr_m "$_v2"
    if [ "${#_tr_s}" -le "$_tr_m" ]; then mks "$_tr_s"; return 0; fi
    if [ "$_tr_m" -le 0 ]; then mks ""; return 0; fi
    _tr_elen=${#_tr_el}
    if [ "$_tr_m" -le "$_tr_elen" ]; then
      str_drop_back "$_tr_el" "$((_tr_elen - _tr_m))"; mks "$RET"; return 0
    fi
    str_drop_back "$_tr_s" "$((${#_tr_s} - (_tr_m - _tr_elen)))"
    mks "${RET}${_tr_el}"; return 0
    ;;
  str/reverse)
    r1 S || return 1
    vget _rem "$_v1"
    _out=""
    while [ -n "$_rem" ]; do
      _r=${_rem#?}
      _c=${_rem%"$_r"}
      _out="${_c}${_out}"
      _rem=$_r
    done
    mks "$_out"; return 0
    ;;
  str/byte-at)
    r2 S I || return 1
    vget2 _sv "$_v1" _idx "$_v2"
    _slen=${#_sv}
    [ "$_idx" -lt 0 ] && _idx=$((_slen + _idx))
    if [ "$_idx" -lt 0 ] || [ "$_idx" -ge "$_slen" ]; then
      rerr "str/byte-at: index out of bounds"; return 1
    fi
    str_drop_front "$_sv" "$_idx"
    _rem=$RET
    _r=${_rem#?}
    _c=${_rem%"$_r"}
    _ord=$(printf '%d' "'$_c")
    mki "$_ord"; return 0
    ;;
  str/from-bytes)
    r1 L || return 1
    _xs=$_v1; llen _ln "$_xs"; _i=0; _fmt=""
    while [ "$_i" -lt "$_ln" ]; do
      lget _el "$_xs" "$_i"
      rt "$_el" I || return 1
      vget _b "$_el"
      if [ "$_b" -lt 1 ] || [ "$_b" -gt 255 ]; then
        rerr "str/from-bytes: byte value out of range (1..255)"; return 1
      fi
      _fmt="${_fmt}\\$((_b / 64))$(((_b / 8) % 8))$((_b % 8))"
      _i=$((_i + 1))
    done
    if [ -z "$_fmt" ]; then
      mks ""
    else
      _out=$(printf "${_fmt}x")
      mks "${_out%x}"
    fi
    return 0
    ;;
  str/to-bytes)
    r1 S || return 1
    vget _rem "$_v1"
    mkl; _rl=$RET
    while [ -n "$_rem" ]; do
      set --; _n=0
      while [ -n "$_rem" ] && [ "$_n" -lt 128 ]; do
        _r=${_rem#?}; _c=${_rem%"$_r"}
        set -- "$@" "'$_c"
        _rem=$_r; _n=$((_n + 1))
      done
      _ords=$(printf '%d ' "$@")
      for _ord in $_ords; do
        lpushi "$_rl" "$_ord"
      done
    done
    RET=$_rl; return 0
    ;;
  str/template)
    r2 S M || return 1
    push_sp
    eval "F${SP}_rem=\$VV_$_v1; F${SP}_m=\$_v2; F${SP}_out=''"
    while :; do
      eval "_rem=\$F${SP}_rem"
      case $_rem in
      *'{{'*)
        _pre=${_rem%%'{{'*}
        _after=${_rem#*'{{'}
        eval "F${SP}_out=\"\${F${SP}_out}\$_pre\""
        case $_after in
        *'}}'*)
          _key=${_after%%'}}'*}
          _rest=${_after#*'}}'}
          case $_key in
          "")
            # Empty placeholder {{}}; emit literal {{ and continue
            eval "F${SP}_out=\"\${F${SP}_out}{{\"; F${SP}_rem=\$_after"
            ;;
          *'{'*)
            # Nested brace before closing }}; emit single { and advance by 1 so {{{a}}} -> {val}
            eval "F${SP}_out=\"\${F${SP}_out}{\"; F${SP}_rem=\"{\$_after\""
            ;;
          *)
            eval "_cm=\$F${SP}_m"
            if mget "$_cm" "$_key"; then
              v2s "$RET" 0 || { pop_sp; return 1; }
              eval "F${SP}_out=\"\${F${SP}_out}\$RET\"; F${SP}_rem=\$_rest"
            else
              eval "F${SP}_out=\"\${F${SP}_out}{{\$_key}}\"; F${SP}_rem=\$_rest"
            fi
            ;;
          esac
          ;;
        *)
          eval "F${SP}_out=\"\${F${SP}_out}{{\$_after\"; F${SP}_rem=''"
          break
          ;;
        esac
        ;;
      *)
        eval "F${SP}_out=\"\${F${SP}_out}\$_rem\""
        break
        ;;
      esac
    done
    eval "_sout=\$F${SP}_out"
    pop_sp
    mks "$_sout"; return 0
    ;;
  glob/match?)
    r2 S S || return 1
    vget2 _pat "$_v1" _txt "$_v2"
    if glob_match_sh "$_pat" "$_txt"; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  glob/filter)
    r2 S L || return 1
    vget _gf_pat "$_v1"; llen _gf_n "$_v2"
    mkl; _gf_out=$RET; _gf_i=0
    while [ "$_gf_i" -lt "$_gf_n" ]; do
      lget _gf_el "$_v2" "$_gf_i"
      rt "$_gf_el" S || return 1
      vget _gf_s "$_gf_el"
      if glob_match_sh "$_gf_pat" "$_gf_s"; then lpush "$_gf_out" "$_gf_el"; fi
      _gf_i=$((_gf_i + 1))
    done
    RET=$_gf_out; return 0
    ;;
  list/interleave)
    r2 L L || return 1
    eval "_li_n1=\$VL_$_v1; _li_n2=\$VL_$_v2"
    [ "$_li_n1" -lt "$_li_n2" ] && _li_n=$_li_n1 || _li_n=$_li_n2
    mkl; _li_out=$RET; _li_i=0
    while [ "$_li_i" -lt "$_li_n" ]; do
      lget _li_a "$_v1" "$_li_i"; lget _li_b "$_v2" "$_li_i"
      lpush "$_li_out" "$_li_a"; lpush "$_li_out" "$_li_b"
      _li_i=$((_li_i + 1))
    done
    RET=$_li_out; return 0
    ;;
  list/frequencies-by)
    req2_fl_sh "list/frequencies-by" || return 1
    push_sp
    mkm
    eval "F${SP}_fn=\$_fn; F${SP}_xs=\$_xs; F${SP}_env=\$_benv; F${SP}_n=\$VL_$_xs; F${SP}_out=\$RET; F${SP}_i=0"
    while f_step; do
      f_xfe; f_el
      mkl; _ca=$RET; lpush "$_ca" "$_el"
      callv "$_cfn" "$_ca" "$_cenv"
      pop_stop && return $((ERR != 0))
      v2s "$RET" 0 || { pop_sp; return 1; }
      _fk=$RET
      eval "_cout=\$F${SP}_out"
      if mget "$_cout" "$_fk"; then
        vget _fc "$RET"; mki $((_fc + 1))
      else
        mki 1
      fi
      mput "$_cout" "$_fk" "$RET"
      f_inc_i
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  json/ptr)
    ac 2 3 || return 1
    eval "_cur=\$VL_${_al}_0; _v2=\$VL_${_al}_1"
    rt "$_v2" S || return 1
    if [ "$_ac" -eq 3 ]; then eval "_def=\$VL_${_al}_2"; else _def=$V_NIL; fi
    vget _ptr "$_v2"
    if [ -z "$_ptr" ]; then RET=$_cur; return 0; fi
    case $_ptr in
    /*) _rem=${_ptr#/} ;;
    *) rerr "json/ptr: pointer must be empty or start with '/'"; return 1 ;;
    esac
    # Validate even the segments after a failed lookup.
    case $_ptr in
    *'~'|*'~'[!01]*) rerr "json/ptr: invalid escape (expected ~0 or ~1)"; return 1 ;;
    esac
    while :; do
      case $_rem in
      */*) _seg=${_rem%%/*}; _rem=${_rem#*/}; _more=1 ;;
      *)   _seg=$_rem; _rem=""; _more=0 ;;
      esac
      # RFC 6901 §3 single-pass unescape: only ~0 (-> ~) and ~1 (-> /) are valid
      _u=""
      _srem=$_seg
      while :; do
        case $_srem in
        *'~'*)
          _u="${_u}${_srem%%'~'*}"
          _srem=${_srem#*'~'}
          case $_srem in
          0*) _u="${_u}~"; _srem=${_srem#0} ;;
          1*) _u="${_u}/"; _srem=${_srem#1} ;;
          esac
          ;;
        *) _u="${_u}${_srem}"; break ;;
        esac
      done
      _seg=$_u
      vtype _ct "$_cur"
      if [ "$_ct" = "M" ]; then
        if ! mget "$_cur" "$_seg"; then RET=$_def; return 0; fi
        _cur=$RET
      elif [ "$_ct" = "L" ]; then
        case $_seg in
        0) _idx=0 ;;
        [1-9]*)
          case $_seg in
          *[!0-9]*) RET=$_def; return 0 ;;
          esac
          if ! is_int "$_seg"; then RET=$_def; return 0; fi
          _idx=$_seg
          ;;
        *) RET=$_def; return 0 ;;
        esac
        llen _ln "$_cur"
        if [ "$_idx" -ge "$_ln" ]; then RET=$_def; return 0; fi
        lget _cur "$_cur" "$_idx"
      else
        RET=$_def; return 0
      fi
      [ "$_more" -eq 0 ] && break
    done
    RET=$_cur; return 0
    ;;

  # ---- Debug & Assertions ----
  assert)
    ac 1 2 || return 1
    get_v1
    if is_truthy "$_v1"; then RET=$V_TRUE; return 0; fi
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      v2s "$_v2" 0 || return 1
      rerr "assertion failed: $RET"
    else
      rerr "assertion failed"
    fi
    return 1
    ;;
  assert-eq)
    ac 2 3 || return 1
    eval "_ae1=\$VL_${_al}_0; _ae2=\$VL_${_al}_1"
    push_sp
    eval "F${SP}_v1=\$_ae1; F${SP}_v2=\$_ae2; F${SP}_al=\$_al; F${SP}_ac=\$_ac"
    if veq "$_ae1" "$_ae2"; then
      pop_sp; RET=$V_TRUE; return 0
    fi
    pop_err && return 1
    eval "_cv1=\$F${SP}_v1"
    v2s "$_cv1" 1 || { pop_sp; return 1; }
    eval "F${SP}_s1=\$RET"
    eval "_cv2=\$F${SP}_v2"
    v2s "$_cv2" 1 || { pop_sp; return 1; }
    eval "F${SP}_s2=\$RET"
    eval "_s1=\$F${SP}_s1; _s2=\$F${SP}_s2; _cal=\$F${SP}_al; _cac=\$F${SP}_ac"
    if [ "$_cac" -eq 3 ]; then
      eval "_v3=\$VL_${_cal}_2"
      v2s "$_v3" 0 || { pop_sp; return 1; }
      _amsg="assertion failed ($RET): got=$_s1 want=$_s2"
    else
      _amsg="assertion failed: got=$_s1 want=$_s2"
    fi
    pop_sp
    rerr "$_amsg"; return 1
    ;;
  dbg)
    ac 1 2 || return 1
    get_v1
    push_sp
    eval "F${SP}_v1=\$_v1; F${SP}_al=\$_al; F${SP}_ac=\$_ac"
    v2s "$_v1" 1 || { pop_sp; return 1; }
    eval "F${SP}_sr=\$RET"
    eval "_sr=\$F${SP}_sr; _cal=\$F${SP}_al; _cac=\$F${SP}_ac"
    if [ "$_cac" -eq 2 ]; then
      eval "_v2=\$VL_${_cal}_1"
      v2s "$_v2" 0 || { pop_sp; return 1; }
      printf '[%s] %s\n' "$RET" "$_sr" >&2
    else
      printf '%s\n' "$_sr" >&2
    fi
    eval "RET=\$F${SP}_v1"
    pop_sp; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
