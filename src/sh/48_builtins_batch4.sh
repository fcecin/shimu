# @doc-module Sets, Graphs, Combinatorics, Merge Patch & Symlinks
# @doc-desc Order-preserving set algebra, Kahn topological sort, GCD/LCM/combinatorics/stats, RFC 7396 JSON Merge Patch, whitespace/char tokenization, custom sort, env/all, atomic writes, symlinks, and re/find-all.
# @doc-c-peer src/c/28_builtins_batch4.c
#
# @doc-group Set Algebra & Topological Sort
# @doc-note Order-preserving deduplicated set operations (union, intersect, diff, symmetric diff, subset, disjoint) and deterministic lexicographic Kahn topological sort with cycle detection.
# @doc-fns set/union set/intersect set/diff set/subset? set/sym-diff set/disjoint? graph/topo-sort
# @doc-example (graph/topo-sort (map "build" (list "test") "test" (list "deploy")))
#
# @doc-group Combinatorics, Statistics & JSON Merge Patch
# @doc-note Exact overflow-checked GCD, LCM, factorial (0..20), binomial C(n,k), permutations P(n,k), integer summary statistics, and RFC 7396 JSON Merge Patch.
# @doc-fns math/gcd math/lcm math/factorial math/comb math/perm math/stats json/merge-patch
# @doc-example (list (math/comb 10 3) (get (math/stats (list 2 4 6)) "median"))
#
# @doc-group Tokenization & Custom Comparator Sort
# @doc-note Whitespace splitting, ASCII capitalization, byte-character lists, and stable merge sort with user-supplied comparator (list/sort-with).
# @doc-fns str/split-ws str/capitalize str/chars list/sort-with
# @doc-example (list/sort-with (fn (a b) (- b a)) (list 1 3 2))
#
# @doc-group Full Environment, Symlink Inspection, Atomic Write & Regex Find
# @doc-note Snapshot all inherited environment variables (env), symlink inspection/resolution (fs-read), atomic temp+rename file writes (fs-write + fs-rich), and non-overlapping POSIX ERE extraction (regex).
# @doc-fns env/all fs/symlink? fs/realpath fs/write-atomic fs/write-bytes-atomic re/find-all
# @doc-example (re/find-all "[0-9]+" "v1.23-rc4")
# ---- Batch 4 Builtins: env/all, Atomic/Link FS, Sets, Graph Topo-Sort, Math Stats/GCD/LCM, JSON Merge Patch, String Polish, re/find-all ----

json_merge_patch_sh() {
  # RFC 7396 JSON Merge Patch: json_merge_patch_sh <target_vid> <patch_vid> [depth] -> RET
  _jmp_d=${3:-0}
  if [ "$_jmp_d" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "json/merge-patch: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  _jmp_t=$1; _jmp_p=$2
  vtype _jmp_pt "$_jmp_p"
  if [ "$_jmp_pt" != "M" ]; then
    RET=$_jmp_p; return 0
  fi
  push_sp
  mkm; _jmp_res=$RET
  vtype _jmp_tt "$_jmp_t"
  if [ "$_jmp_tt" = "M" ]; then
    eval "_jmp_tn=\$VM_$_jmp_t"; _jmp_ti=0
    while [ "$_jmp_ti" -lt "$_jmp_tn" ]; do
      eval "_jmp_tk=\$VMK_${_jmp_t}_${_jmp_ti}; _jmp_tv=\$VMV_${_jmp_t}_${_jmp_ti}"
      mput "$_jmp_res" "$_jmp_tk" "$_jmp_tv"
      _jmp_ti=$((_jmp_ti + 1))
    done
  fi
  eval "F${SP}_res=\$_jmp_res; F${SP}_p=\$_jmp_p; F${SP}_pn=\$VM_$_jmp_p; F${SP}_d=\$((_jmp_d + 1)); F${SP}_i=0"
  while :; do
    eval "_ci=\$F${SP}_i; _cn=\$F${SP}_pn"
    [ "$_ci" -ge "$_cn" ] && break
    eval "_cp=\$F${SP}_p; _cres=\$F${SP}_res; _cd=\$F${SP}_d"
    eval "_pk=\$VMK_${_cp}_${_ci}; _pv=\$VMV_${_cp}_${_ci}"
    vtype _pvt "$_pv"
    if [ "$_pvt" = "N" ]; then
      # Delete _pk from _cres by rebuilding map without _pk
      mkm; _jmp_del=$RET
      eval "_jmp_rn=\$VM_$_cres"; _jmp_ri=0
      while [ "$_jmp_ri" -lt "$_jmp_rn" ]; do
        eval "_jmp_rk=\$VMK_${_cres}_${_jmp_ri}; _jmp_rv=\$VMV_${_cres}_${_jmp_ri}"
        if [ "$_jmp_rk" != "$_pk" ]; then
          mput "$_jmp_del" "$_jmp_rk" "$_jmp_rv"
        fi
        _jmp_ri=$((_jmp_ri + 1))
      done
      eval "F${SP}_res=\$_jmp_del"
    else
      eval "F${SP}_pk=\$_pk"
      if mget "$_cres" "$_pk"; then
        _jmp_old=$RET
      else
        mkm; _jmp_old=$RET
      fi
      json_merge_patch_sh "$_jmp_old" "$_pv" "$_cd" || { pop_sp; return 1; }
      _jmp_nv=$RET
      eval "_cres=\$F${SP}_res; _cpk=\$F${SP}_pk"
      mput "$_cres" "$_cpk" "$_jmp_nv"
    fi
    f_inc_i
  done
  eval "RET=\$F${SP}_res"
  pop_sp
  return 0
}

gcd_pos_sh() {
  # gcd_pos_sh <a >= 0> <b >= 0> -> RET
  _ga=$1; _gb=$2
  while [ "$_gb" -ne 0 ]; do
    _gt=$((_ga % _gb))
    _ga=$_gb
    _gb=$_gt
  done
  RET=$_ga
}

FS_ATOMIC_SEQ=0

parse_atomic_mode_sh() {
  # parse_atomic_mode_sh <caller> <val_id> -> RET = 4-digit octal mode or "" if nil
  _pam_c=$1; _pam_v=$2
  vtype _pam_t "$_pam_v"
  if [ "$_pam_t" = "N" ]; then RET=""; return 0; fi
  if [ "$_pam_t" = "I" ]; then
    vget _pam_m "$_pam_v"
    if [ "$_pam_m" -lt 0 ] || [ "$_pam_m" -gt 4095 ]; then
      rerr "${_pam_c}: mode out of range (0..4095)"; return 1
    fi
    dec_to_oct4_sh "$_pam_m"; return 0
  elif [ "$_pam_t" = "S" ]; then
    vget _pam_s "$_pam_v"
    if [ -z "$_pam_s" ] || [ "${#_pam_s}" -gt 5 ]; then
      rerr "${_pam_c}: invalid octal mode '$_pam_s'"; return 1
    fi
    oct_to_dec_sh "$_pam_s" || { rerr "${_pam_c}: invalid octal mode '$_pam_s'"; return 1; }
    _pam_m=$RET
    if [ "$_pam_m" -lt 0 ] || [ "$_pam_m" -gt 4095 ]; then
      rerr "${_pam_c}: mode out of range (0..4095)"; return 1
    fi
    dec_to_oct4_sh "$_pam_m"; return 0
  else
    rerr "${_pam_c}: expected int or octal str mode"; return 1
  fi
}

# Callers check their own capabilities before publishing a complete replacement.
atomic_replace_sh() {
  _fwa_p=$1; _fwa_c=$2; _fwa_who=$3; _fwa_exp_mode=${4:-}
  req_fsr "$_fwa_p" 0 || return 1
  req_fsr "$_fwa_p" 1 || return 1
  if [ -z "$_fwa_p" ] || [ -d "$_fwa_p" ]; then
    rerr "$_fwa_who: invalid target '$_fwa_p'"; return 1
  fi
  FS_ATOMIC_SEQ=$((FS_ATOMIC_SEQ + 1))
  _fwa_tmp="${_fwa_p}.shimu_tmp.$$.${FS_ATOMIC_SEQ}"
  req_fsr "$_fwa_tmp" 0 || return 1
  req_fsr "$_fwa_tmp" 1 || return 1
  if [ -e "$_fwa_tmp" ] || [ -L "$_fwa_tmp" ]; then
    rerr "$_fwa_who: temp file already exists for '$_fwa_p'"; return 1
  fi
  _fwa_mode=$_fwa_exp_mode
  if [ -z "$_fwa_mode" ] && [ -f "$_fwa_p" ] && { [ ! -L "$_fwa_p" ] || [ "$_fwa_who" = "--md --update" ]; }; then
    _fwa_sp=$_fwa_p
    case $_fwa_sp in -*) _fwa_sp="./$_fwa_sp" ;; esac
    if command -v stat >/dev/null 2>&1; then
      _fwa_mode=$(stat -L -c '%a' "$_fwa_sp" 2>/dev/null || stat -L -f '%Lp' "$_fwa_sp" 2>/dev/null || true)
    elif command -v python3 >/dev/null 2>&1; then
      _fwa_mode=$(python3 -I -W ignore -c 'import os,sys; print(format(os.stat(sys.argv[1]).st_mode & 0o7777, "o"))' "$_fwa_p" 2>/dev/null || true)
    fi
    case $_fwa_mode in ''|*[!0-7]*) _fwa_mode="" ;; esac
  fi
  if [ "$_fwa_who" = "--md --update" ] && [ -z "$_fwa_mode" ]; then
    rerr "$_fwa_who: cannot determine permissions for '$_fwa_p'"; return 1
  fi
  if [ -n "$_fwa_mode" ]; then
    if ! (umask 077; set -C; printf '%s' "$_fwa_c" > "$_fwa_tmp") 2>/dev/null; then
      rm -f -- "$_fwa_tmp" 2>/dev/null || true
      rerr "$_fwa_who: cannot write temp file for '$_fwa_p'"; return 1
    fi
    case $_fwa_tmp in -*) _fwa_cp="./$_fwa_tmp" ;; *) _fwa_cp=$_fwa_tmp ;; esac
    if ! chmod "$_fwa_mode" "$_fwa_cp" 2>/dev/null; then
      rm -f -- "$_fwa_tmp" 2>/dev/null || true
      rerr "$_fwa_who: cannot set permissions for '$_fwa_p'"; return 1
    fi
  else
    if ! (set -C; printf '%s' "$_fwa_c" > "$_fwa_tmp") 2>/dev/null; then
      rm -f -- "$_fwa_tmp" 2>/dev/null || true
      rerr "$_fwa_who: cannot write temp file for '$_fwa_p'"; return 1
    fi
  fi
  if ! mv -f -- "$_fwa_tmp" "$_fwa_p" 2>/dev/null; then
    rm -f -- "$_fwa_tmp" 2>/dev/null || true
    rerr "$_fwa_who: cannot rename into '$_fwa_p'"; return 1
  fi
}

atomic_replace_bytes_sh() {
  _fwb_p=$1; _fwb_lid=$2; _fwb_who=$3; _fwb_exp_mode=${4:-}
  req_fsr "$_fwb_p" 0 || return 1
  req_fsr "$_fwb_p" 1 || return 1
  llen _fwb_ln "$_fwb_lid"
  _fwb_i=0
  while [ "$_fwb_i" -lt "$_fwb_ln" ]; do
    lget _fwb_el "$_fwb_lid" "$_fwb_i"
    rt "$_fwb_el" I || return 1
    vget _fwb_b "$_fwb_el"
    if [ "$_fwb_b" -lt 0 ] || [ "$_fwb_b" -gt 255 ]; then
      rerr "$_fwb_who: byte value out of range (0..255)"; return 1
    fi
    _fwb_i=$((_fwb_i + 1))
  done
  if [ -z "$_fwb_p" ] || [ -d "$_fwb_p" ]; then
    rerr "$_fwb_who: invalid target '$_fwb_p'"; return 1
  fi
  FS_ATOMIC_SEQ=$((FS_ATOMIC_SEQ + 1))
  _fwb_tmp="${_fwb_p}.shimu_tmp.$$.${FS_ATOMIC_SEQ}"
  req_fsr "$_fwb_tmp" 0 || return 1
  req_fsr "$_fwb_tmp" 1 || return 1
  if [ -e "$_fwb_tmp" ] || [ -L "$_fwb_tmp" ]; then
    rerr "$_fwb_who: temp file already exists for '$_fwb_p'"; return 1
  fi
  _fwb_mode=$_fwb_exp_mode
  if [ -z "$_fwb_mode" ] && [ -f "$_fwb_p" ] && [ ! -L "$_fwb_p" ]; then
    _fwb_sp=$_fwb_p
    case $_fwb_sp in -*) _fwb_sp="./$_fwb_sp" ;; esac
    if command -v stat >/dev/null 2>&1; then
      _fwb_mode=$(stat -L -c '%a' "$_fwb_sp" 2>/dev/null || stat -L -f '%Lp' "$_fwb_sp" 2>/dev/null || true)
    elif command -v python3 >/dev/null 2>&1; then
      _fwb_mode=$(python3 -I -W ignore -c 'import os,sys; print(format(os.stat(sys.argv[1]).st_mode & 0o7777, "o"))' "$_fwb_p" 2>/dev/null || true)
    fi
    case $_fwb_mode in ''|*[!0-7]*) _fwb_mode="" ;; esac
  fi
  if ! (
    [ -n "$_fwb_mode" ] && umask 077
    set -C
    : > "$_fwb_tmp" || exit 1
    _fwb_i=0; _fwb_fmt=""
    while [ "$_fwb_i" -lt "$_fwb_ln" ]; do
      lget _fwb_el "$_fwb_lid" "$_fwb_i"
      vget _fwb_b "$_fwb_el"
      byte_to_oct3_sh "$_fwb_b"
      _fwb_fmt="${_fwb_fmt}${RET}"
      _fwb_i=$((_fwb_i + 1))
      if [ $((_fwb_i % 256)) -eq 0 ] || [ "$_fwb_i" -eq "$_fwb_ln" ]; then
        printf "$_fwb_fmt" >> "$_fwb_tmp" || exit 1
        _fwb_fmt=""
      fi
    done
  ) 2>/dev/null; then
    rm -f -- "$_fwb_tmp" 2>/dev/null || true
    rerr "$_fwb_who: cannot write temp file for '$_fwb_p'"; return 1
  fi
  if [ -n "$_fwb_mode" ]; then
    case $_fwb_tmp in -*) _fwb_cp="./$_fwb_tmp" ;; *) _fwb_cp=$_fwb_tmp ;; esac
    if ! chmod "$_fwb_mode" "$_fwb_cp" 2>/dev/null; then
      rm -f -- "$_fwb_tmp" 2>/dev/null || true
      rerr "$_fwb_who: cannot set permissions for '$_fwb_p'"; return 1
    fi
  fi
  if ! mv -f -- "$_fwb_tmp" "$_fwb_p" 2>/dev/null; then
    rm -f -- "$_fwb_tmp" 2>/dev/null || true
    rerr "$_fwb_who: cannot rename into '$_fwb_p'"; return 1
  fi
}

call_builtin_batch4() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Environment ----
  env/all)
    ac 0 0 || return 1
    req_cap "env" || return 1
    mkm; _ea_m=$RET
    _ea_i=0
    while [ "$_ea_i" -lt "${_DENV_KN:-0}" ]; do
      eval "_ea_k=\$_DENV_K_${_ea_i}"
      eval "_ea_v=\$_DENV_V_${_ea_k}"
      mputs "$_ea_m" "$_ea_k" "$_ea_v"
      _ea_i=$((_ea_i + 1))
    done
    RET=$_ea_m; return 0
    ;;

  # ---- Atomic & Link Filesystem ----
  fs/write-atomic)
    ac 2 3 || return 1
    req_cap "fs-write" || return 1
    req_cap "fs-rich" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    _fwa_em=""
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      parse_atomic_mode_sh "fs/write-atomic" "$_v3" || return 1
      _fwa_em=$RET
    fi
    vget2 _fwa_p "$_v1" _fwa_c "$_v2"
    atomic_replace_sh "$_fwa_p" "$_fwa_c" "fs/write-atomic" "$_fwa_em" || return 1
    RET=$V_TRUE; return 0
    ;;
  fs/write-bytes-atomic)
    ac 2 3 || return 1
    req_cap "fs-write" || return 1
    req_cap "fs-rich" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" L || return 1
    _fwb_em=""
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      parse_atomic_mode_sh "fs/write-bytes-atomic" "$_v3" || return 1
      _fwb_em=$RET
    fi
    vget _fwb_p "$_v1"
    atomic_replace_bytes_sh "$_fwb_p" "$_v2" "fs/write-bytes-atomic" "$_fwb_em" || return 1
    RET=$V_TRUE; return 0
    ;;
  fs/symlink?)
    ac 1 1 || return 1
    req_cap "fs-read" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _fsl_p "$_v1"
    req_fsr "$_fsl_p" 0 || return 1
    [ -n "$_fsl_p" ] && [ -L "$_fsl_p" ] && RET=$V_TRUE || RET=$V_FALSE
    return 0
    ;;
  fs/realpath)
    ac 1 1 || return 1
    req_cap "fs-read" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _frp_p "$_v1"
    req_fsr "$_frp_p" 1 || return 1
    if [ -z "$_frp_p" ] || [ ! -e "$_frp_p" ]; then
      rerr "fs/realpath: cannot resolve '$_frp_p'"; return 1
    fi
    _frp_arg=$_frp_p
    case $_frp_arg in -*) _frp_arg="./$_frp_arg" ;; esac
    if command -v realpath >/dev/null 2>&1; then
      if ! _frp_res=$(realpath "$_frp_arg" 2>/dev/null && printf x); then
        rerr "fs/realpath: cannot resolve '$_frp_p'"; return 1
      fi
      _frp_res=${_frp_res%x}; _frp_res=${_frp_res%"$NL"}
    elif command -v readlink >/dev/null 2>&1 && _frp_res=$(readlink -f "$_frp_arg" 2>/dev/null && printf x); then
      _frp_res=${_frp_res%x}; _frp_res=${_frp_res%"$NL"}
    elif [ -d "$_frp_p" ]; then
      if ! _frp_res=$(cd -P -- "$_frp_p" 2>/dev/null && pwd -P && printf x); then
        rerr "fs/realpath: cannot resolve '$_frp_p'"; return 1
      fi
      _frp_res=${_frp_res%x}; _frp_res=${_frp_res%"$NL"}
    else
      case $_frp_p in
      */*) _frp_d=${_frp_p%/*}; [ -z "$_frp_d" ] && _frp_d="/"; _frp_b=${_frp_p##*/} ;;
      *)   _frp_d="."; _frp_b=$_frp_p ;;
      esac
      if ! _frp_rd=$(cd -P -- "$_frp_d" 2>/dev/null && pwd -P && printf x); then
        rerr "fs/realpath: cannot resolve '$_frp_p'"; return 1
      fi
      _frp_rd=${_frp_rd%x}; _frp_rd=${_frp_rd%"$NL"}
      [ "$_frp_rd" = "/" ] && _frp_res="/$_frp_b" || _frp_res="${_frp_rd}/${_frp_b}"
    fi
    mks "$_frp_res"; return 0
    ;;

  # ---- Set Operations ----
  set/union|set/intersect|set/diff|set/subset?|set/sym-diff|set/disjoint?)
    r2 L L || return 1
    push_sp
    mkl; _so_out=$RET
    eval "F${SP}_bn=\$_bn; F${SP}_a=\$_v1; F${SP}_b=\$_v2; F${SP}_out=\$_so_out; F${SP}_na=\$VL_$_v1; F${SP}_nb=\$VL_$_v2; F${SP}_i=0"
    while :; do
      eval "_ci=\$F${SP}_i; _cna=\$F${SP}_na"
      [ "$_ci" -ge "$_cna" ] && break
      eval "_ca=\$F${SP}_a; _cb=\$F${SP}_b; _cbn=\$F${SP}_bn; _cout=\$F${SP}_out; _cnb=\$F${SP}_nb"
      lget _el "$_ca" "$_ci"
      eval "F${SP}_el=\$_el"
      _in_b=0
      if [ "$_cbn" != "set/union" ]; then
        eval "F${SP}_j=0"
        while :; do
          eval "_cj=\$F${SP}_j; _cnb=\$F${SP}_nb"
          [ "$_cj" -ge "$_cnb" ] && break
          eval "_cb=\$F${SP}_b; _cel=\$F${SP}_el"
          lget _bel "$_cb" "$_cj"
          if veq "$_cel" "$_bel"; then _in_b=1; break; fi
          pop_err && return 1
          eval "F${SP}_j=\$((F${SP}_j + 1))"
        done
      fi
      eval "_cbn=\$F${SP}_bn"
      if [ "$_cbn" = "set/subset?" ]; then
        if [ "$_in_b" -eq 0 ]; then RET=$V_FALSE; pop_sp; return 0; fi
        f_inc_i; continue
      elif [ "$_cbn" = "set/disjoint?" ]; then
        if [ "$_in_b" -eq 1 ]; then RET=$V_FALSE; pop_sp; return 0; fi
        f_inc_i; continue
      fi
      _want=0
      if [ "$_cbn" = "set/union" ]; then _want=1
      elif [ "$_cbn" = "set/intersect" ]; then [ "$_in_b" -eq 1 ] && _want=1
      else [ "$_in_b" -eq 0 ] && _want=1
      fi
      if [ "$_want" -eq 1 ]; then
        eval "_cout=\$F${SP}_out"
        eval "F${SP}_on=\$VL_$_cout; F${SP}_j=0; F${SP}_dup=0"
        while :; do
          eval "_cj=\$F${SP}_j; _con=\$F${SP}_on"
          [ "$_cj" -ge "$_con" ] && break
          eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
          lget _oel "$_cout" "$_cj"
          if veq "$_cel" "$_oel"; then eval "F${SP}_dup=1"; break; fi
          pop_err && return 1
          eval "F${SP}_j=\$((F${SP}_j + 1))"
        done
        eval "_dup=\$F${SP}_dup"
        if [ "$_dup" -eq 0 ]; then
          eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
          lpush "$_cout" "$_cel"
        fi
      fi
      f_inc_i
    done
    eval "_cbn=\$F${SP}_bn"
    if [ "$_cbn" = "set/subset?" ] || [ "$_cbn" = "set/disjoint?" ]; then RET=$V_TRUE; pop_sp; return 0; fi
    if [ "$_cbn" = "set/union" ] || [ "$_cbn" = "set/sym-diff" ]; then
      eval "F${SP}_i=0"
      while :; do
        eval "_ci=\$F${SP}_i; _cnb=\$F${SP}_nb"
        [ "$_ci" -ge "$_cnb" ] && break
        eval "_ca=\$F${SP}_a; _cb=\$F${SP}_b; _cbn=\$F${SP}_bn; _cout=\$F${SP}_out; _cna=\$F${SP}_na"
        lget _el "$_cb" "$_ci"
        eval "F${SP}_el=\$_el"
        _in_a=0
        if [ "$_cbn" = "set/sym-diff" ]; then
          eval "F${SP}_j=0"
          while :; do
            eval "_cj=\$F${SP}_j; _cna=\$F${SP}_na"
            [ "$_cj" -ge "$_cna" ] && break
            eval "_ca=\$F${SP}_a; _cel=\$F${SP}_el"
            lget _ael "$_ca" "$_cj"
            if veq "$_cel" "$_ael"; then _in_a=1; break; fi
            pop_err && return 1
            eval "F${SP}_j=\$((F${SP}_j + 1))"
          done
        fi
        if [ "$_in_a" -eq 0 ]; then
          eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
          eval "F${SP}_on=\$VL_$_cout; F${SP}_j=0; F${SP}_dup=0"
          while :; do
            eval "_cj=\$F${SP}_j; _con=\$F${SP}_on"
            [ "$_cj" -ge "$_con" ] && break
            eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
            lget _oel "$_cout" "$_cj"
            if veq "$_cel" "$_oel"; then eval "F${SP}_dup=1"; break; fi
            pop_err && return 1
            eval "F${SP}_j=\$((F${SP}_j + 1))"
          done
          eval "_dup=\$F${SP}_dup"
          if [ "$_dup" -eq 0 ]; then
            eval "_cout=\$F${SP}_out; _cel=\$F${SP}_el"
            lpush "$_cout" "$_cel"
          fi
        fi
        f_inc_i
      done
    fi
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;

  # ---- Graph Topological Sort (deterministic Kahn's algorithm) ----
  graph/topo-sort)
    r1 M || return 1
    # Collect all unique nodes (keys + neighbors) and compute in-degrees
    mkm; _gt_idx=$RET
    _gt_nn=0
    eval "_gt_mn=\$VM_$_v1"; _gt_i=0
    while [ "$_gt_i" -lt "$_gt_mn" ]; do
      eval "_gt_u=\$VMK_${_v1}_${_gt_i}; _gt_adj=\$VMV_${_v1}_${_gt_i}"
      req_t "graph/topo-sort adj" "$_gt_adj" "L" || return 1
      if ! mget "$_gt_idx" "$_gt_u"; then
        mputi "$_gt_idx" "$_gt_u" "$_gt_nn"
        eval "GTN_${_gt_nn}=\$_gt_u; GTI_${_gt_nn}=0; GTD_${_gt_nn}=0"
        _gt_nn=$((_gt_nn + 1))
      fi
      llen _gt_an "$_gt_adj"; _gt_j=0
      while [ "$_gt_j" -lt "$_gt_an" ]; do
        lget _gt_vv "$_gt_adj" "$_gt_j"
        v2s "$_gt_vv" 0 || return 1
        _gt_vn=$RET
        if ! mget "$_gt_idx" "$_gt_vn"; then
          mputi "$_gt_idx" "$_gt_vn" "$_gt_nn"
          eval "GTN_${_gt_nn}=\$_gt_vn; GTI_${_gt_nn}=0; GTD_${_gt_nn}=0"
          _gt_nn=$((_gt_nn + 1))
        fi
        mget "$_gt_idx" "$_gt_vn"
        vget _gt_vi "$RET"
        eval "GTI_${_gt_vi}=\$((GTI_${_gt_vi} + 1))"
        _gt_j=$((_gt_j + 1))
      done
      _gt_i=$((_gt_i + 1))
    done
    mkl; _gt_out=$RET; _gt_emitted=0
    while [ "$_gt_emitted" -lt "$_gt_nn" ]; do
      _gt_best=-1; _gt_bestk=""
      _gt_i=0
      while [ "$_gt_i" -lt "$_gt_nn" ]; do
        eval "_gt_dn=\$GTD_${_gt_i}; _gt_ind=\$GTI_${_gt_i}"
        if [ "$_gt_dn" -eq 0 ] && [ "$_gt_ind" -eq 0 ]; then
          eval "_gt_nm=\$GTN_${_gt_i}"
          if [ "$_gt_best" -lt 0 ]; then
            _gt_best=$_gt_i; _gt_bestk=$_gt_nm
          else
            str_cmp "$_gt_nm" "$_gt_bestk"
            if [ "$RET" -lt 0 ]; then _gt_best=$_gt_i; _gt_bestk=$_gt_nm; fi
          fi
        fi
        _gt_i=$((_gt_i + 1))
      done
      if [ "$_gt_best" -lt 0 ]; then
        rerr "graph/topo-sort: cycle detected"; return 1
      fi
      eval "GTD_${_gt_best}=1"
      lpushs "$_gt_out" "$_gt_bestk"
      _gt_emitted=$((_gt_emitted + 1))
      if mget "$_v1" "$_gt_bestk"; then
        _gt_adj=$RET
        llen _gt_an "$_gt_adj"; _gt_j=0
        while [ "$_gt_j" -lt "$_gt_an" ]; do
          lget _gt_vv "$_gt_adj" "$_gt_j"
          v2s "$_gt_vv" 0 || return 1
        _gt_vn=$RET
          mget "$_gt_idx" "$_gt_vn"
          vget _gt_vi "$RET"
          eval "GTI_${_gt_vi}=\$((GTI_${_gt_vi} - 1))"
          _gt_j=$((_gt_j + 1))
        done
      fi
    done
    RET=$_gt_out; return 0
    ;;

  # ---- Math: GCD, LCM, Stats ----
  math/gcd)
    r2 I I || return 1
    vget2 _mg_a "$_v1" _mg_b "$_v2"
    if [ "$_mg_a" = "-9223372036854775808" ] || [ "$_mg_b" = "-9223372036854775808" ]; then
      if [ "$_mg_a" = "-9223372036854775808" ] && { [ "$_mg_b" = "0" ] || [ "$_mg_b" = "-9223372036854775808" ]; }; then
        rerr "math/gcd: integer overflow"; return 1
      fi
      if [ "$_mg_b" = "-9223372036854775808" ] && [ "$_mg_a" = "0" ]; then
        rerr "math/gcd: integer overflow"; return 1
      fi
      # Factor out one 2 from INT64_MIN safely: gcd(-2^63, b) = gcd(2^62, |b|/(b odd?1:2)) * (b even?2:1)
      if [ "$_mg_a" = "-9223372036854775808" ]; then _mg_o=$_mg_b; else _mg_o=$_mg_a; fi
      [ "$_mg_o" -lt 0 ] && _mg_o=$((-_mg_o))
      if [ $((_mg_o % 2)) -eq 0 ]; then
        gcd_pos_sh 4611686018427387904 $((_mg_o / 2))
        mki $((RET * 2)); return 0
      else
        gcd_pos_sh 4611686018427387904 "$_mg_o"
        mki "$RET"; return 0
      fi
    fi
    [ "$_mg_a" -lt 0 ] && _mg_a=$((-_mg_a))
    [ "$_mg_b" -lt 0 ] && _mg_b=$((-_mg_b))
    gcd_pos_sh "$_mg_a" "$_mg_b"
    mki "$RET"; return 0
    ;;
  math/lcm)
    r2 I I || return 1
    vget2 _ml_a "$_v1" _ml_b "$_v2"
    if [ "$_ml_a" = "0" ] || [ "$_ml_b" = "0" ]; then mki 0; return 0; fi
    if [ "$_ml_a" = "-9223372036854775808" ] || [ "$_ml_b" = "-9223372036854775808" ]; then
      rerr "math/lcm: integer overflow"; return 1
    fi
    [ "$_ml_a" -lt 0 ] && _ml_a=$((-_ml_a))
    [ "$_ml_b" -lt 0 ] && _ml_b=$((-_ml_b))
    gcd_pos_sh "$_ml_a" "$_ml_b"; _ml_g=$RET
    _ml_q=$((_ml_a / _ml_g))
    if [ "$_ml_q" -gt $((9223372036854775807 / _ml_b)) ]; then
      rerr "math/lcm: integer overflow"; return 1
    fi
    mki $((_ml_q * _ml_b)); return 0
    ;;
  math/stats)
    r1 L || return 1
    llen _ms_n "$_v1"
    if [ "$_ms_n" -eq 0 ]; then rerr "math/stats: list must not be empty"; return 1; fi
    _ms_sum=0; _ms_i=0
    while [ "$_ms_i" -lt "$_ms_n" ]; do
      lget _ms_el "$_v1" "$_ms_i"
      rt "$_ms_el" I || return 1
      vget _ms_x "$_ms_el"
      eval "MSV_${_ms_i}=\$_ms_x"
      if [ "$_ms_x" -gt 0 ] && [ "$_ms_sum" -gt $((9223372036854775807 - _ms_x)) ]; then
        rerr "math/stats: integer overflow"; return 1
      fi
      if [ "$_ms_x" -lt 0 ] && [ "$_ms_sum" -lt $((-9223372036854775807 - 1 - _ms_x)) ]; then
        rerr "math/stats: integer overflow"; return 1
      fi
      _ms_sum=$((_ms_sum + _ms_x))
      _ms_i=$((_ms_i + 1))
    done
    # Insertion-sort MSV_0..MSV_{n-1}
    _ms_i=1
    while [ "$_ms_i" -lt "$_ms_n" ]; do
      eval "_ms_k=\$MSV_${_ms_i}"
      _ms_j=$((_ms_i - 1))
      while [ "$_ms_j" -ge 0 ]; do
        eval "_ms_jv=\$MSV_${_ms_j}"
        [ "$_ms_jv" -le "$_ms_k" ] && break
        eval "MSV_$((_ms_j + 1))=\$_ms_jv"
        _ms_j=$((_ms_j - 1))
      done
      eval "MSV_$((_ms_j + 1))=\$_ms_k"
      _ms_i=$((_ms_i + 1))
    done
    eval "_ms_min=\$MSV_0; _ms_max=\$MSV_$((_ms_n - 1))"
    _ms_mid=$((_ms_n / 2))
    if [ $((_ms_n % 2)) -eq 1 ]; then
      eval "_ms_med=\$MSV_${_ms_mid}"
    else
      eval "_ms_m1=\$MSV_$((_ms_mid - 1)); _ms_m2=\$MSV_${_ms_mid}"
      if [ "$_ms_m1" -lt 0 ] && [ "$_ms_m2" -ge 0 ]; then
        _ms_s=$((_ms_m1 + _ms_m2))
        if [ "$_ms_s" -lt 0 ] && [ $((_ms_s % 2)) -ne 0 ]; then
          _ms_med=$((_ms_s / 2 - 1))
        else
          _ms_med=$((_ms_s / 2))
        fi
      else
        _ms_med=$((_ms_m1 + (_ms_m2 - _ms_m1) / 2))
      fi
    fi
    mkm; _ms_out=$RET
    mputi "$_ms_out" "count" "$_ms_n"
    mputi "$_ms_out" "sum" "$_ms_sum"
    mputi "$_ms_out" "min" "$_ms_min"
    mputi "$_ms_out" "max" "$_ms_max"
    mki $((_ms_sum / _ms_n)); mput "$_ms_out" "mean" "$RET"
    mputi "$_ms_out" "median" "$_ms_med"
    RET=$_ms_out; return 0
    ;;
  math/factorial)
    r1 I || return 1
    vget _mf_n "$_v1"
    if [ "$_mf_n" -lt 0 ]; then rerr "math/factorial: negative input"; return 1; fi
    if [ "$_mf_n" -gt 20 ]; then rerr "math/factorial: integer overflow (max 20)"; return 1; fi
    _mf_r=1; _mf_i=2
    while [ "$_mf_i" -le "$_mf_n" ]; do _mf_r=$((_mf_r * _mf_i)); _mf_i=$((_mf_i + 1)); done
    mki "$_mf_r"; return 0
    ;;
  math/comb)
    r2 I I || return 1
    vget2 _mc_n "$_v1" _mc_k "$_v2"
    if [ "$_mc_n" -lt 0 ]; then rerr "math/comb: n must be >= 0"; return 1; fi
    if [ "$_mc_k" -lt 0 ] || [ "$_mc_k" -gt "$_mc_n" ]; then mki 0; return 0; fi
    if [ "$_mc_k" -gt $((_mc_n - _mc_k)) ]; then _mc_k=$((_mc_n - _mc_k)); fi
    _mc_acc=1; _mc_i=1
    while [ "$_mc_i" -le "$_mc_k" ]; do
      _mc_num=$((_mc_n - _mc_k + _mc_i)); _mc_den=$_mc_i
      gcd_pos_sh "$_mc_num" "$_mc_den"; _mc_num=$((_mc_num / RET)); _mc_den=$((_mc_den / RET))
      gcd_pos_sh "$_mc_acc" "$_mc_den"; _mc_acc=$((_mc_acc / RET))
      if [ "$_mc_num" -gt 0 ] && [ "$_mc_acc" -gt $((9223372036854775807 / _mc_num)) ]; then
        rerr "math/comb: integer overflow"; return 1
      fi
      _mc_acc=$((_mc_acc * _mc_num))
      _mc_i=$((_mc_i + 1))
    done
    mki "$_mc_acc"; return 0
    ;;
  math/perm)
    r2 I I || return 1
    vget2 _mp_n "$_v1" _mp_k "$_v2"
    if [ "$_mp_n" -lt 0 ]; then rerr "math/perm: n must be >= 0"; return 1; fi
    if [ "$_mp_k" -lt 0 ] || [ "$_mp_k" -gt "$_mp_n" ]; then mki 0; return 0; fi
    _mp_acc=1; _mp_i=0
    while [ "$_mp_i" -lt "$_mp_k" ]; do
      _mp_f=$((_mp_n - _mp_i))
      if [ "$_mp_f" -gt 0 ] && [ "$_mp_acc" -gt $((9223372036854775807 / _mp_f)) ]; then
        rerr "math/perm: integer overflow"; return 1
      fi
      _mp_acc=$((_mp_acc * _mp_f))
      _mp_i=$((_mp_i + 1))
    done
    mki "$_mp_acc"; return 0
    ;;

  # ---- String Polish & JSON Merge Patch ----
  str/split-ws)
    r1 S || return 1
    vget _sws_rem "$_v1"
    mkl; _sws_out=$RET
    while [ -n "$_sws_rem" ]; do
      _sws_rem=${_sws_rem#"${_sws_rem%%[!"$WS"]*}"}
      [ -z "$_sws_rem" ] && break
      _sws_w=${_sws_rem%%["$WS"]*}
      _sws_rem=${_sws_rem#"$_sws_w"}
      lpushs "$_sws_out" "$_sws_w"
    done
    RET=$_sws_out; return 0
    ;;
  str/capitalize)
    r1 S || return 1
    vget _sc_s "$_v1"
    if [ -z "$_sc_s" ]; then mks ""; return 0; fi
    _sc_rest=${_sc_s#?}
    _sc_hd=${_sc_s%"$_sc_rest"}
    str_to_upper "$_sc_hd"; _sc_h2=$RET
    str_to_lower "$_sc_rest"; _sc_t2=$RET
    mks "${_sc_h2}${_sc_t2}"; return 0
    ;;
  json/merge-patch)
    ac 2 2 || return 1
    get_v12
    json_merge_patch_sh "$_v1" "$_v2" || return 1
    return 0
    ;;
  list/sort-with)
    ac 2 2 || return 1
    get_v12
    req_fn "list/sort-with" "$_v1" || return 1
    rt "$_v2" L || return 1
    llen _sw_n "$_v2"
    push_sp
    eval "F${SP}_fn=\$_v1; F${SP}_env=\$_benv; F${SP}_n=\$_sw_n"
    _sw_i=0
    while [ "$_sw_i" -lt "$_sw_n" ]; do
      eval "F${SP}_a_${_sw_i}=\$VL_${_v2}_${_sw_i}"
      _sw_i=$((_sw_i + 1))
    done
    eval "F${SP}_w=1"
    while :; do
      eval "_cw=\$F${SP}_w; _cn=\$F${SP}_n"
      [ "$_cw" -ge "$_cn" ] && break
      eval "F${SP}_lo=0"
      while :; do
        eval "_clo=\$F${SP}_lo; _cw=\$F${SP}_w; _cn=\$F${SP}_n"
        [ "$_clo" -ge "$_cn" ] && break
        _cmid=$((_clo + _cw)); [ "$_cmid" -gt "$_cn" ] && _cmid=$_cn
        _chi=$((_clo + _cw + _cw)); [ "$_chi" -gt "$_cn" ] && _chi=$_cn
        eval "F${SP}_mi=\$_clo; F${SP}_mj=\$_cmid; F${SP}_mk=\$_clo; F${SP}_mid=\$_cmid; F${SP}_hi=\$_chi"
        while :; do
          eval "_mi=\$F${SP}_mi; _mj=\$F${SP}_mj; _mid=\$F${SP}_mid; _hi=\$F${SP}_hi"
          { [ "$_mi" -ge "$_mid" ] || [ "$_mj" -ge "$_hi" ]; } && break
          eval "_cfn=\$F${SP}_fn; _cenv=\$F${SP}_env; _ca=\$F${SP}_a_${_mi}; _cb=\$F${SP}_a_${_mj}"
          mkl; _two=$RET
          lpush "$_two" "$_ca"
          lpush "$_two" "$_cb"
          callv "$_cfn" "$_two" "$_cenv"
          pop_stop && return $((ERR != 0))
          req_t "list/sort-with cmp" "$RET" "I" || { pop_sp; return 1; }
          vget _cr "$RET"
          eval "_mi=\$F${SP}_mi; _mj=\$F${SP}_mj; _mk=\$F${SP}_mk"
          if [ "$_cr" -le 0 ]; then
            eval "F${SP}_t_${_mk}=\$F${SP}_a_${_mi}; F${SP}_mi=\$((_mi + 1))"
          else
            eval "F${SP}_t_${_mk}=\$F${SP}_a_${_mj}; F${SP}_mj=\$((_mj + 1))"
          fi
          eval "F${SP}_mk=\$((_mk + 1))"
        done
        eval "_mi=\$F${SP}_mi; _mj=\$F${SP}_mj; _mk=\$F${SP}_mk; _mid=\$F${SP}_mid; _hi=\$F${SP}_hi"
        while [ "$_mi" -lt "$_mid" ]; do
          eval "F${SP}_t_${_mk}=\$F${SP}_a_${_mi}"
          _mi=$((_mi + 1)); _mk=$((_mk + 1))
        done
        while [ "$_mj" -lt "$_hi" ]; do
          eval "F${SP}_t_${_mk}=\$F${SP}_a_${_mj}"
          _mj=$((_mj + 1)); _mk=$((_mk + 1))
        done
        eval "F${SP}_lo=\$((F${SP}_lo + F${SP}_w + F${SP}_w))"
      done
      eval "_cn=\$F${SP}_n"; _sw_i=0
      while [ "$_sw_i" -lt "$_cn" ]; do
        eval "F${SP}_a_${_sw_i}=\$F${SP}_t_${_sw_i}"
        _sw_i=$((_sw_i + 1))
      done
      eval "F${SP}_w=\$((F${SP}_w * 2))"
    done
    mkl; _sw_out=$RET
    eval "_cn=\$F${SP}_n"; _sw_i=0
    while [ "$_sw_i" -lt "$_cn" ]; do
      eval "_el=\$F${SP}_a_${_sw_i}"
      lpush "$_sw_out" "$_el"
      unset "F${SP}_a_${_sw_i}" "F${SP}_t_${_sw_i}"
      _sw_i=$((_sw_i + 1))
    done
    pop_sp
    RET=$_sw_out; return 0
    ;;

  # ---- Regex find-all (length-framed so matches may contain arbitrary chars incl newlines) ----
  re/find-all)
    req2_cap_sh "re/find-all" "regex" "S" "S" || return 1
    vget2 _rf_pat "$_v1" _rf_txt "$_v2"
    case $CAP_REGEX in
    awk|gawk|mawk)
      _rf_out=$(printf '%sx' "$_rf_txt" | SHIMU_RE_P="$_rf_pat" awk_re_sh findall 2>&1; _rf_rc=$?; printf '::%d' "$_rf_rc")
      ;;
    python3)
      _rf_out=$(printf '%s\000%s' "$_rf_pat" "$_rf_txt" | py_re_sh findall 2>&1; _rf_rc=$?; printf '::%d' "$_rf_rc")
      ;;
    *)
      rerr "re/find-all: requires awk or python3"; return 1
      ;;
    esac
    _rf_rc=${_rf_out##*::}
    _rf_out=${_rf_out%::*}
    if [ "$_rf_rc" -ne 0 ]; then
      strip_trailing_nl_str "$_rf_out"
      rerr "re/find-all: invalid regex: $RET"; return 1
    fi
    mkl; _rf_list=$RET
    _rf_rem=$_rf_out
    while [ -n "$_rf_rem" ]; do
      _rf_len=${_rf_rem%%:*}
      case $_rf_len in ''|*[!0-9]*) rerr "re/find-all: backend protocol error"; return 1 ;; esac
      _rf_rem=${_rf_rem#*:}
      _rf_rest=$_rf_rem
      str_drop_front "$_rf_rest" "$_rf_len"; _rf_after=$RET
      _rf_m=${_rf_rem%"$_rf_after"}
      lpushs "$_rf_list" "$_rf_m"
      _rf_rem=${_rf_after#"$NL"}
    done
    RET=$_rf_list; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
