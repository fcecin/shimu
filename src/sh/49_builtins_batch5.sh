# @doc-module Case Styles, Escaping, .env, Base32, JWT, CIDR & SHA-1
# @doc-desc Radix formatting, identifier case transforms, shlex/HTML/regex escaping, Levenshtein distance, constant-time equality, matrix/window helpers, deep map merge/diff, .env, Base32, Base64URL, JWT decode, UUIDv5, IPv4/CIDR math, gensym, and SHA-1/SHA-256 byte hashing.
# @doc-c-peer src/c/29_builtins_batch5.c
#
# @doc-group Case Conversion, Escaping & Text Analysis
# @doc-note Base-radix integer formatting, snake/kebab/camel/pascal case transforms, POSIX shell quoting/shlex splitting, HTML & ERE escaping, common prefix/suffix, Levenshtein distance, substring count, and constant-time equality.
# @doc-fns int/format str/snake-case str/kebab-case str/camel-case str/pascal-case
# @doc-fns str/shell-quote str/shell-split str/html-escape str/html-unescape str/escape-regex
# @doc-fns str/common-prefix str/common-suffix str/distance str/count str/const-eq? bytes/const-eq?
# @doc-example (list (str/kebab-case "httpServerPort") (str/distance "kitten" "sitting"))
#
# @doc-group Windows, Transpose, Deep Map Ops & Hygienic Macros
# @doc-note Sliding list windows, matrix transposition, key/value map zipping, recursive map deep-merge, shallow map diff, and unique gensym symbols for hygienic macros.
# @doc-fns list/window list/transpose zip-map map/deep-merge map/diff gensym
# @doc-example (list/window (list 1 2 3 4) 2)
#
# @doc-group Dotenv, Base32, Base64URL, JWT & UUIDv5
# @doc-note Single-line .env parser/encoder, RFC 4648 Base32 byte codecs, unpadded Base64URL string codecs, RFC 7519 JWT decoding, and deterministic RFC 4122 SHA-1 UUIDv5.
# @doc-fns dotenv/parse dotenv/encode b32/encode-bytes b32/decode-bytes
# @doc-fns b64/url-encode b64/url-decode jwt/decode uuid/v5
# @doc-example (uuid/v5 "dns" "example.com")
#
# @doc-group IPv4 & CIDR Networking Math
# @doc-note Strict dotted IPv4 validation/integer conversion, CIDR block info, membership checks, overlap detection, and canonical subnet splitting (up to 1024 subnets).
# @doc-fns net/cidr-contains? net/cidr-info net/cidr-overlap? net/cidr-subnets
# @doc-fns net/ip-to-int net/int-to-ip net/ip-valid?
# @doc-example (net/cidr-contains? "10.0.0.0/8" "10.42.1.7")
#
# @doc-group SHA-1 & NUL-Safe SHA-256 Byte Hashing
# @doc-note Pure-core FIPS 180-4 SHA-1/HMAC-SHA1 (strings & byte lists) and NUL-safe SHA-256/HMAC-SHA256 byte-list hashing (built-in; disable via --deny crypto-hash).
# @doc-fns hash/sha1 hash/sha1-bytes hash/hmac-sha1 hash/hmac-sha1-bytes
# @doc-fns hash/sha256-bytes hash/hmac-sha256-bytes
# @doc-example (hash/sha1 "abc")
# ---- Batch 5 Builtins: SHA-1, Base64URL, JWT Decode, Shell/HTML/Distance Strings, zip-map, Window/Transpose, Deep Merge ----

# Pure POSIX sh FIPS 180-4 SHA-1 (zero forks!)
sha1_bytes_sh() {
  # Hashes SHAB_0..SHAB_{n-1} ($1 = n) -> RET=40-char lowercase hex
  _s1_orig=$1
  _s1_n=$1
  eval "SHAB_${_s1_n}=128"; _s1_n=$((_s1_n + 1))
  while [ $((_s1_n % 64)) -ne 56 ]; do
    eval "SHAB_${_s1_n}=0"; _s1_n=$((_s1_n + 1))
  done
  _s1_bits=$((_s1_orig * 8))
  _s1_bhi=$(( (_s1_bits >> 32) & 4294967295 ))
  _s1_blo=$(( _s1_bits & 4294967295 ))
  eval "SHAB_${_s1_n}=$(((_s1_bhi >> 24) & 255))"; _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$(((_s1_bhi >> 16) & 255))"; _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$(((_s1_bhi >> 8) & 255))";  _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$((_s1_bhi & 255))";         _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$(((_s1_blo >> 24) & 255))"; _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$(((_s1_blo >> 16) & 255))"; _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$(((_s1_blo >> 8) & 255))";  _s1_n=$((_s1_n + 1))
  eval "SHAB_${_s1_n}=$((_s1_blo & 255))";         _s1_n=$((_s1_n + 1))

  _s1_h0=1732584193 _s1_h1=4023233417 _s1_h2=2562383102 _s1_h3=271733878 _s1_h4=3285377520

  _s1_off=0
  while [ "$_s1_off" -lt "$_s1_n" ]; do
    _s1_t=0
    while [ "$_s1_t" -lt 16 ]; do
      _s1_p=$((_s1_off + _s1_t * 4))
      eval "_s1_w=$(( (SHAB_${_s1_p} << 24) | (SHAB_$((_s1_p+1)) << 16) | (SHAB_$((_s1_p+2)) << 8) | SHAB_$((_s1_p+3)) ))"
      eval "S1W_${_s1_t}=\$_s1_w"
      _s1_t=$((_s1_t + 1))
    done
    while [ "$_s1_t" -lt 80 ]; do
      eval "_s1_x=\$(( S1W_$((_s1_t - 3)) ^ S1W_$((_s1_t - 8)) ^ S1W_$((_s1_t - 14)) ^ S1W_$((_s1_t - 16)) ))"
      eval "S1W_${_s1_t}=\$(( ((_s1_x << 1) | (_s1_x >> 31)) & 4294967295 ))"
      _s1_t=$((_s1_t + 1))
    done
    _s1_a=$_s1_h0 _s1_b=$_s1_h1 _s1_c=$_s1_h2 _s1_d=$_s1_h3 _s1_e=$_s1_h4
    _s1_t=0
    while [ "$_s1_t" -lt 80 ]; do
      if [ "$_s1_t" -lt 20 ]; then
        _s1_f=$(( ((_s1_b & _s1_c) | (((~_s1_b) & 4294967295) & _s1_d)) & 4294967295 ))
        _s1_k=1518500249
      elif [ "$_s1_t" -lt 40 ]; then
        _s1_f=$(( (_s1_b ^ _s1_c ^ _s1_d) & 4294967295 ))
        _s1_k=1859775393
      elif [ "$_s1_t" -lt 60 ]; then
        _s1_f=$(( ((_s1_b & _s1_c) | (_s1_b & _s1_d) | (_s1_c & _s1_d)) & 4294967295 ))
        _s1_k=2400959708
      else
        _s1_f=$(( (_s1_b ^ _s1_c ^ _s1_d) & 4294967295 ))
        _s1_k=3395469782
      fi
      eval "_s1_wt=\$S1W_${_s1_t}"
      _s1_tmp=$(( ((((_s1_a << 5) | (_s1_a >> 27)) & 4294967295) + _s1_f + _s1_e + _s1_k + _s1_wt) & 4294967295 ))
      _s1_e=$_s1_d
      _s1_d=$_s1_c
      _s1_c=$(( ((_s1_b << 30) | (_s1_b >> 2)) & 4294967295 ))
      _s1_b=$_s1_a
      _s1_a=$_s1_tmp
      _s1_t=$((_s1_t + 1))
    done
    _s1_h0=$(( (_s1_h0 + _s1_a) & 4294967295 ))
    _s1_h1=$(( (_s1_h1 + _s1_b) & 4294967295 ))
    _s1_h2=$(( (_s1_h2 + _s1_c) & 4294967295 ))
    _s1_h3=$(( (_s1_h3 + _s1_d) & 4294967295 ))
    _s1_h4=$(( (_s1_h4 + _s1_e) & 4294967295 ))
    _s1_off=$((_s1_off + 64))
  done
  _s1_hex=""; _s1_di=0
  for _s1_hw in $_s1_h0 $_s1_h1 $_s1_h2 $_s1_h3 $_s1_h4; do
    eval "SHAD_${_s1_di}=$(((_s1_hw >> 24) & 255)); SHAD_$((_s1_di+1))=$(((_s1_hw >> 16) & 255)); SHAD_$((_s1_di+2))=$(((_s1_hw >> 8) & 255)); SHAD_$((_s1_di+3))=$((_s1_hw & 255))"
    _s1_di=$((_s1_di + 4))
    u32_to_hex8_sh "$_s1_hw"
    _s1_hex="${_s1_hex}${RET}"
  done
  RET=$_s1_hex
}

sha1_str_pure_sh() {
  _s1s_rem=$1; _s1s_n=0
  while [ -n "$_s1s_rem" ]; do
    _s1s_r=${_s1s_rem#?}
    _s1s_c=${_s1s_rem%"$_s1s_r"}
    ord_byte_sh "$_s1s_c"
    eval "SHAB_${_s1s_n}=\$RET"
    _s1s_n=$((_s1s_n + 1))
    _s1s_rem=$_s1s_r
  done
  sha1_bytes_sh "$_s1s_n"
}

GENSYM_SEQ=0

b32_enc_ch_sh() {
  case $1 in
  0) RET=A ;; 1) RET=B ;; 2) RET=C ;; 3) RET=D ;; 4) RET=E ;; 5) RET=F ;; 6) RET=G ;; 7) RET=H ;;
  8) RET=I ;; 9) RET=J ;; 10) RET=K ;; 11) RET=L ;; 12) RET=M ;; 13) RET=N ;; 14) RET=O ;; 15) RET=P ;;
  16) RET=Q ;; 17) RET=R ;; 18) RET=S ;; 19) RET=T ;; 20) RET=U ;; 21) RET=V ;; 22) RET=W ;; 23) RET=X ;;
  24) RET=Y ;; 25) RET=Z ;; 26) RET=2 ;; 27) RET=3 ;; 28) RET=4 ;; 29) RET=5 ;; 30) RET=6 ;; *) RET=7 ;;
  esac
}

b64_std_to_url_sh() {
  _bue_s=$1; _bue_out=""
  while [ -n "$_bue_s" ]; do
    _bue_r=${_bue_s#?}
    _bue_c=${_bue_s%"$_bue_r"}
    case $_bue_c in
    '+') _bue_out="${_bue_out}-" ;;
    '/') _bue_out="${_bue_out}_" ;;
    '=') ;;
    *)   _bue_out="${_bue_out}${_bue_c}" ;;
    esac
    _bue_s=$_bue_r
  done
  RET=$_bue_out
}

b64url_encode_sh() {
  b64_encode_str_pure_sh "$1"
  b64_std_to_url_sh "$RET"
}

b64_url_to_std_sh() {
  # Strict RFC 4648 §5 base64url -> standard padded base64 (rejects '+', '/', partial '=')
  _bud_s=$1; _bud_std=""; _bud_haseq=0
  while [ -n "$_bud_s" ]; do
    _bud_r=${_bud_s#?}
    _bud_c=${_bud_s%"$_bud_r"}
    case $_bud_c in
    '+'|'/') return 1 ;;
    '-') _bud_std="${_bud_std}+" ;;
    '_') _bud_std="${_bud_std}/" ;;
    '=') _bud_haseq=1; _bud_std="${_bud_std}=" ;;
    "$NL"|"$CR"|' '|"$TAB") ;;
    *)   _bud_std="${_bud_std}${_bud_c}" ;;
    esac
    _bud_s=$_bud_r
  done
  _bud_mod=$((${#_bud_std} % 4))
  if [ "$_bud_haseq" -eq 1 ]; then
    [ "$_bud_mod" -ne 0 ] && return 1
  else
    if [ "$_bud_mod" -eq 1 ]; then return 1
    elif [ "$_bud_mod" -eq 2 ]; then _bud_std="${_bud_std}=="
    elif [ "$_bud_mod" -eq 3 ]; then _bud_std="${_bud_std}="
    fi
  fi
  RET=$_bud_std
  return 0
}

b64url_decode_sh() {
  b64_url_to_std_sh "$1" || return 1
  b64_decode_str_pure_sh "$RET"
}

map_deep_merge_sh() {
  # map_deep_merge_sh <m1_vid> <m2_vid> [depth] -> RET (recursively merges nested maps; nil values preserved)
  _mdm_d=${3:-0}
  if [ "$_mdm_d" -gt 512 ] || [ $((SP + SH_EX)) -ge 950 ]; then
    rerr "map/deep-merge: maximum nesting depth exceeded (limit: 512)"; return 1
  fi
  push_sp
  mkm; _mdm_res=$RET
  eval "_mdm_n1=\$VM_$1"; _mdm_i=0
  while [ "$_mdm_i" -lt "$_mdm_n1" ]; do
    eval "_mdm_k=\$VMK_${1}_${_mdm_i}; _mdm_v=\$VMV_${1}_${_mdm_i}"
    mput "$_mdm_res" "$_mdm_k" "$_mdm_v"
    _mdm_i=$((_mdm_i + 1))
  done
  eval "F${SP}_res=\$_mdm_res; F${SP}_m2=\$2; F${SP}_n2=\$VM_$2; F${SP}_d=\$((_mdm_d + 1)); F${SP}_i=0"
  while :; do
    eval "_ci=\$F${SP}_i; _cn=\$F${SP}_n2"
    [ "$_ci" -ge "$_cn" ] && break
    eval "_cm2=\$F${SP}_m2; _cres=\$F${SP}_res; _cd=\$F${SP}_d"
    eval "_k2=\$VMK_${_cm2}_${_ci}; _v2=\$VMV_${_cm2}_${_ci}"
    vtype _t2 "$_v2"
    if [ "$_t2" = "M" ] && mget "$_cres" "$_k2"; then
      _v1=$RET
      vtype _t1 "$_v1"
      if [ "$_t1" = "M" ]; then
        eval "F${SP}_k2=\$_k2"
        map_deep_merge_sh "$_v1" "$_v2" "$_cd" || { pop_sp; return 1; }
        _nv=$RET
        eval "_cres=\$F${SP}_res; _ck2=\$F${SP}_k2"
        mput "$_cres" "$_ck2" "$_nv"
      else
        mput "$_cres" "$_k2" "$_v2"
      fi
    else
      mput "$_cres" "$_k2" "$_v2"
    fi
    f_inc_i
  done
  eval "RET=\$F${SP}_res"
  pop_sp
  return 0
}

fmt_ipv4_sh() {
  mks "$(( ($1 >> 24) & 255 )).$(( ($1 >> 16) & 255 )).$(( ($1 >> 8) & 255 )).$(( $1 & 255 ))"
}

trim_ht_sh() {
  _th_s=$1
  while :; do case $_th_s in ' '*|"$TAB"*) _th_s=${_th_s#?} ;; *) break ;; esac; done
  while :; do case $_th_s in *' '|*"$TAB") _th_s=${_th_s%?} ;; *) break ;; esac; done
  RET=$_th_s
}

parse_ipv4_sh() {
  _pi_val=0; _pi_oc=0; _pi_rem=$1
  while :; do
    case $_pi_rem in
    *.*) _pi_o=${_pi_rem%%.*}; _pi_rem=${_pi_rem#*.}; _pi_more=1 ;;
    *)   _pi_o=$_pi_rem; _pi_rem=""; _pi_more=0 ;;
    esac
    case $_pi_o in ''|*[!0-9]*|0[0-9]*) return 1 ;; esac
    if [ "${#_pi_o}" -gt 3 ] || [ "$_pi_o" -gt 255 ]; then return 1; fi
    _pi_val=$(( (_pi_val << 8) | _pi_o )); _pi_oc=$((_pi_oc + 1))
    [ "$_pi_more" -eq 0 ] && break
  done
  [ "$_pi_oc" -eq 4 ] || return 1
  RET=$_pi_val; return 0
}

parse_cidr_sh() {
  # parse_cidr_sh <fn> <cidr> -> _pc_net, _pc_pfx
  case $2 in
  */*/*) rerr "$1: invalid CIDR '$2'"; return 1 ;;
  */*)   _pc_ip=${2%%/*}; _pc_pfx=${2#*/} ;;
  *)     rerr "$1: invalid CIDR '$2'"; return 1 ;;
  esac
  case $_pc_pfx in ''|*[!0-9]*|0[0-9]*) rerr "$1: invalid prefix length '$_pc_pfx'"; return 1 ;; esac
  if [ "${#_pc_pfx}" -gt 2 ] || [ "$_pc_pfx" -gt 32 ]; then rerr "$1: invalid prefix length '$_pc_pfx'"; return 1; fi
  if ! parse_ipv4_sh "$_pc_ip"; then rerr "$1: invalid IPv4 address '$_pc_ip'"; return 1; fi
  _pc_net=$RET; return 0
}

call_builtin_batch5() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- SHA-1, Base64URL, JWT Decode ----
  hash/sha1)
    req1_bcap_sh "hash/sha1" "crypto-hash" "S" || return 1
    vget _s1_txt "$_v1"
    if [ "${#_s1_txt}" -gt 256 ] && command -v sha1sum >/dev/null 2>&1; then
      _s1_h=$(printf '%s' "$_s1_txt" | sha1sum); _s1_h=${_s1_h%% *}
    elif [ "${#_s1_txt}" -gt 256 ] && command -v shasum >/dev/null 2>&1; then
      _s1_h=$(printf '%s' "$_s1_txt" | shasum -a 1); _s1_h=${_s1_h%% *}
    else
      sha1_str_pure_sh "$_s1_txt"; _s1_h=$RET
    fi
    mks "$_s1_h"; return 0
    ;;
  hash/hmac-sha1)
    ac 2 2 || return 1
    req_bcap_sh "crypto-hash" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _hm_key "$_v1" _hm_msg "$_v2"
    hmac_pure_sh sha1_bytes_sh 20 "$_hm_key" "$_hm_msg"
    mks "$RET"; return 0
    ;;
  hash/sha256-bytes|hash/sha1-bytes)
    ac 1 1 || return 1
    req_bcap_sh "crypto-hash" || return 1
    get_v1
    b64_read_byte_list_sh "$_bn" "$_v1" "SHAB" || return 1
    if [ "$_bn" = "hash/sha256-bytes" ]; then sha256_bytes_sh "$RET"; else sha1_bytes_sh "$RET"; fi
    mks "$RET"; return 0
    ;;
  hash/hmac-sha256-bytes|hash/hmac-sha1-bytes)
    ac 2 2 || return 1
    req_bcap_sh "crypto-hash" || return 1
    get_v12
    rt "$_v1" L || return 1; rt "$_v2" L || return 1
    b64_read_byte_list_sh "$_bn" "$_v1" "SHAB" || return 1; _hm_kn=$RET
    b64_read_byte_list_sh "$_bn" "$_v2" "HMB" || return 1; _hm_mn=$RET
    if [ "$_bn" = "hash/hmac-sha256-bytes" ]; then hmac_arr_sh sha256_bytes_sh 32 "$_hm_kn" "$_hm_mn"
    else hmac_arr_sh sha1_bytes_sh 20 "$_hm_kn" "$_hm_mn"; fi
    mks "$RET"; return 0
    ;;
  b32/encode-bytes)
    ac 1 1 || return 1
    get_v1
    b64_read_byte_list_sh "b32/encode-bytes" "$_v1" || return 1
    _b3_n=$RET; _b3_i=0; _b3_out=""
    while [ "$_b3_i" -lt "$_b3_n" ]; do
      eval "_b0=\$B64B_${_b3_i}"
      _b1=0; _b2=0; _b3=0; _b4=0; _h1=0; _h2=0; _h3=0; _h4=0
      if [ $((_b3_i + 1)) -lt "$_b3_n" ]; then eval "_b1=\$B64B_$((_b3_i + 1))"; _h1=1; fi
      if [ $((_b3_i + 2)) -lt "$_b3_n" ]; then eval "_b2=\$B64B_$((_b3_i + 2))"; _h2=1; fi
      if [ $((_b3_i + 3)) -lt "$_b3_n" ]; then eval "_b3=\$B64B_$((_b3_i + 3))"; _h3=1; fi
      if [ $((_b3_i + 4)) -lt "$_b3_n" ]; then eval "_b4=\$B64B_$((_b3_i + 4))"; _h4=1; fi
      b32_enc_ch_sh $(( (_b0 >> 3) & 31 )); _c0=$RET
      b32_enc_ch_sh $(( ((_b0 & 7) << 2) | ((_b1 >> 6) & 3) )); _c1=$RET
      if [ "$_h1" -eq 1 ]; then
        b32_enc_ch_sh $(( (_b1 >> 1) & 31 )); _c2=$RET
        b32_enc_ch_sh $(( ((_b1 & 1) << 4) | ((_b2 >> 4) & 15) )); _c3=$RET
      else _c2="="; _c3="="; fi
      if [ "$_h2" -eq 1 ]; then b32_enc_ch_sh $(( ((_b2 & 15) << 1) | ((_b3 >> 7) & 1) )); _c4=$RET; else _c4="="; fi
      if [ "$_h3" -eq 1 ]; then
        b32_enc_ch_sh $(( (_b3 >> 2) & 31 )); _c5=$RET
        b32_enc_ch_sh $(( ((_b3 & 3) << 3) | ((_b4 >> 5) & 7) )); _c6=$RET
      else _c5="="; _c6="="; fi
      if [ "$_h4" -eq 1 ]; then b32_enc_ch_sh $(( _b4 & 31 )); _c7=$RET; else _c7="="; fi
      _b3_out="${_b3_out}${_c0}${_c1}${_c2}${_c3}${_c4}${_c5}${_c6}${_c7}"
      _b3_i=$((_b3_i + 5))
    done
    mks "$_b3_out"; return 0
    ;;
  b32/decode-bytes)
    r1 S || return 1
    vget _b3_rem "$_v1"
    _b3_acc=0; _b3_bits=0; _b3_dc=0; _b3_pad=0
    mkl; _b3_lst=$RET
    while [ -n "$_b3_rem" ]; do
      _b3_nx=${_b3_rem#?}; _b3_ch=${_b3_rem%"$_b3_nx"}; _b3_rem=$_b3_nx
      case $_b3_ch in
      ' '|"$TAB"|"$NL"|"$CR") continue ;;
      '=') _b3_pad=$((_b3_pad + 1)); continue ;;
      esac
      if [ "$_b3_pad" -gt 0 ]; then rerr "b32/decode-bytes: invalid base32 input"; return 1; fi
      case $_b3_ch in
      [A-Z]) ord_byte_sh "$_b3_ch"; _b3_v=$((RET - 65)) ;;
      [a-z]) ord_byte_sh "$_b3_ch"; _b3_v=$((RET - 97)) ;;
      [2-7]) _b3_v=$((_b3_ch + 24)) ;;
      *) rerr "b32/decode-bytes: invalid base32 input"; return 1 ;;
      esac
      _b3_dc=$((_b3_dc + 1))
      _b3_acc=$(( (_b3_acc << 5) | _b3_v ))
      _b3_bits=$((_b3_bits + 5))
      if [ "$_b3_bits" -ge 8 ]; then
        _b3_bits=$((_b3_bits - 8))
        mki $(( (_b3_acc >> _b3_bits) & 255 ))
        lpush "$_b3_lst" "$RET"
      fi
    done
    if [ "$_b3_pad" -gt 0 ]; then
      if [ "$_b3_pad" -gt 6 ] || [ $(( (_b3_dc + _b3_pad) % 8 )) -ne 0 ]; then
        rerr "b32/decode-bytes: invalid base32 input"; return 1
      fi
    fi
    if [ "$_b3_bits" -ge 5 ] || { [ "$_b3_bits" -gt 0 ] && [ $(( _b3_acc & ((1 << _b3_bits) - 1) )) -ne 0 ]; }; then
      rerr "b32/decode-bytes: invalid base32 input"; return 1
    fi
    RET=$_b3_lst; return 0
    ;;
  int/format)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" I || return 1
    req_t "int/format radix" "$_v2" "I" || return 1
    vget2 _if_n "$_v1" _if_r "$_v2"
    if [ "$_if_r" -lt 2 ] || [ "$_if_r" -gt 36 ]; then
      rerr "int/format: radix must be between 2 and 36"; return 1
    fi
    if [ "$_if_n" -eq 0 ]; then mks "0"; return 0; fi
    _if_neg=0; _if_out=""
    if [ "$_if_n" -lt 0 ]; then
      _if_neg=1
      _if_d=$(( -(_if_n % _if_r) ))
      _if_v=$(( -(_if_n / _if_r) ))
    else
      _if_d=$((_if_n % _if_r))
      _if_v=$((_if_n / _if_r))
    fi
    while :; do
      case $_if_d in
      [0-9]) _if_c=$_if_d ;;
      10) _if_c=a ;; 11) _if_c=b ;; 12) _if_c=c ;; 13) _if_c=d ;; 14) _if_c=e ;; 15) _if_c=f ;;
      16) _if_c=g ;; 17) _if_c=h ;; 18) _if_c=i ;; 19) _if_c=j ;; 20) _if_c=k ;; 21) _if_c=l ;;
      22) _if_c=m ;; 23) _if_c=n ;; 24) _if_c=o ;; 25) _if_c=p ;; 26) _if_c=q ;; 27) _if_c=r ;;
      28) _if_c=s ;; 29) _if_c=t ;; 30) _if_c=u ;; 31) _if_c=v ;; 32) _if_c=w ;; 33) _if_c=x ;;
      34) _if_c=y ;; 35) _if_c=z ;;
      esac
      _if_out="${_if_c}${_if_out}"
      [ "$_if_v" -eq 0 ] && break
      _if_d=$((_if_v % _if_r))
      _if_v=$((_if_v / _if_r))
    done
    [ "$_if_neg" -eq 1 ] && _if_out="-${_if_out}"
    mks "$_if_out"; return 0
    ;;
  str/count)
    r2 S S || return 1
    vget2 _sc_s "$_v1" _sc_sub "$_v2"
    if [ -z "$_sc_sub" ]; then mki $(( ${#_sc_s} + 1 )); return 0; fi
    _sc_cnt=0; _sc_rem=$_sc_s
    while :; do
      case $_sc_rem in
      *"$_sc_sub"*) _sc_cnt=$((_sc_cnt + 1)); _sc_rem=${_sc_rem#*"$_sc_sub"} ;;
      *) break ;;
      esac
    done
    mki "$_sc_cnt"; return 0
    ;;
  str/const-eq?)
    r2 S S || return 1
    vget2 _ce_a "$_v1" _ce_b "$_v2"
    _ce_diff=0
    [ "${#_ce_a}" -ne "${#_ce_b}" ] && _ce_diff=1
    while [ -n "$_ce_a" ]; do
      _ce_ra=${_ce_a#?}; _ce_ca=${_ce_a%"$_ce_ra"}; _ce_a=$_ce_ra
      ord_byte_sh "$_ce_ca"; _ce_ba=$RET
      if [ -n "$_ce_b" ]; then
        _ce_rb=${_ce_b#?}; _ce_cb=${_ce_b%"$_ce_rb"}; _ce_b=$_ce_rb
        ord_byte_sh "$_ce_cb"; _ce_bb=$RET
      else
        _ce_bb=0
      fi
      _ce_diff=$((_ce_diff | (_ce_ba ^ _ce_bb)))
    done
    if [ "$_ce_diff" -eq 0 ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  bytes/const-eq?)
    r2 L L || return 1
    llen _ba_n "$_v1"; llen _bb_n "$_v2"
    _bi=0
    while [ "$_bi" -lt "$_ba_n" ]; do
      lget _bel "$_v1" "$_bi"; rt "$_bel" I || return 1; vget _bv "$_bel"
      if [ "$_bv" -lt 0 ] || [ "$_bv" -gt 255 ]; then
        rerr "bytes/const-eq?: byte value out of range (0..255)"; return 1
      fi
      _bi=$((_bi + 1))
    done
    _bi=0
    while [ "$_bi" -lt "$_bb_n" ]; do
      lget _bel "$_v2" "$_bi"; rt "$_bel" I || return 1; vget _bv "$_bel"
      if [ "$_bv" -lt 0 ] || [ "$_bv" -gt 255 ]; then
        rerr "bytes/const-eq?: byte value out of range (0..255)"; return 1
      fi
      _bi=$((_bi + 1))
    done
    _ce_diff=0
    [ "$_ba_n" -ne "$_bb_n" ] && _ce_diff=1
    _bi=0
    while [ "$_bi" -lt "$_ba_n" ]; do
      lget _bel "$_v1" "$_bi"; vget _ba "$_bel"
      if [ "$_bi" -lt "$_bb_n" ]; then lget _bel "$_v2" "$_bi"; vget _bb "$_bel"; else _bb=0; fi
      _ce_diff=$((_ce_diff | (_ba ^ _bb)))
      _bi=$((_bi + 1))
    done
    if [ "$_ce_diff" -eq 0 ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  b64/url-encode)
    req1_bcap_sh "b64/url-encode" "base64" "S" || return 1
    vget _bue_in "$_v1"
    b64url_encode_sh "$_bue_in"
    mks "$RET"; return 0
    ;;
  b64/url-decode)
    req1_bcap_sh "b64/url-decode" "base64" "S" || return 1
    vget _bud_in "$_v1"
    if ! b64url_decode_sh "$_bud_in"; then
      if [ "$ERR" -ne 0 ]; then
        case $ERR_MSG in
        *"NUL byte"*) ERR=0; ERR_MSG=""; rerr "b64/url-decode: NUL byte not allowed in str" ;;
        *) ERR=0; ERR_MSG=""; rerr "b64/url-decode: invalid base64url input" ;;
        esac
      else
        rerr "b64/url-decode: invalid base64url input"
      fi
      return 1
    fi
    mks "$RET"; return 0
    ;;
  gensym)
    ac 0 1 || return 1
    _gs_pfx="G"
    if [ "$_ac" -eq 1 ]; then
      get_v1
      rt "$_v1" S || return 1
      vget _gs_in "$_v1"
      if [ -n "$_gs_in" ]; then
        case $_gs_in in
        *["$WS"'()"'\'';`,']*) rerr "gensym: invalid prefix '$_gs_in'"; return 1 ;;
        esac
        _gs_pfx=$_gs_in
      fi
    fi
    GENSYM_SEQ=$((GENSYM_SEQ + 1))
    mk_sym "${_gs_pfx}__${GENSYM_SEQ}"; return 0
    ;;
  jwt/decode)
    r1 S || return 1
    vget _jw_t "$_v1"
    case $_jw_t in
    *.*.*) ;;
    *) rerr "jwt/decode: expected 3 dot-separated segments"; return 1 ;;
    esac
    _jw_p1=${_jw_t%%.*}
    _jw_r1=${_jw_t#*.}
    _jw_p2=${_jw_r1%%.*}
    _jw_p3=${_jw_r1#*.}
    case $_jw_p3 in
    *.*) rerr "jwt/decode: expected 3 dot-separated segments"; return 1 ;;
    esac
    if [ -z "$_jw_p1" ] || [ -z "$_jw_p2" ]; then
      rerr "jwt/decode: empty header or payload segment"; return 1
    fi
    case $_jw_p1 in *[!A-Za-z0-9_-]*) rerr "jwt/decode: invalid header base64url"; return 1 ;; esac
    case $_jw_p2 in *[!A-Za-z0-9_-]*) rerr "jwt/decode: invalid payload base64url"; return 1 ;; esac
    case $_jw_p3 in *[!A-Za-z0-9_-]*) rerr "jwt/decode: invalid signature base64url"; return 1 ;; esac
    if ! b64url_decode_sh "$_jw_p1"; then
      ERR=0; ERR_MSG=""; rerr "jwt/decode: invalid header base64url"; return 1
    fi
    _jw_hj=$RET
    if ! json_parse_str_utf8 "$_jw_hj"; then
      ERR=0; ERR_MSG=""; rerr "jwt/decode: invalid header JSON"; return 1
    fi
    _jw_hv=$RET
    vtype _jw_ht "$_jw_hv"
    if [ "$_jw_ht" != "M" ]; then rerr "jwt/decode: header must be JSON object"; return 1; fi
    if ! b64url_decode_sh "$_jw_p2"; then
      ERR=0; ERR_MSG=""; rerr "jwt/decode: invalid payload base64url"; return 1
    fi
    _jw_pj=$RET
    if ! json_parse_str_utf8 "$_jw_pj"; then
      ERR=0; ERR_MSG=""; rerr "jwt/decode: invalid payload JSON"; return 1
    fi
    _jw_pv=$RET
    vtype _jw_pt "$_jw_pv"
    if [ "$_jw_pt" != "M" ]; then rerr "jwt/decode: payload must be JSON object"; return 1; fi
    mkm; _jw_m=$RET
    mput "$_jw_m" "header" "$_jw_hv"
    mput "$_jw_m" "payload" "$_jw_pv"
    mputs "$_jw_m" "signature" "$_jw_p3"
    RET=$_jw_m; return 0
    ;;

  # ---- String & Shell Ergonomics ----
  str/shell-quote)
    r1 S || return 1
    vget _sq_rem "$_v1"
    _sq_out="'"
    while :; do
      case $_sq_rem in
      *"'"*)
        _sq_out="${_sq_out}${_sq_rem%%\'*}'\\''"
        _sq_rem=${_sq_rem#*\'}
        ;;
      *)
        _sq_out="${_sq_out}${_sq_rem}'"
        break
        ;;
      esac
    done
    mks "$_sq_out"; return 0
    ;;
  str/html-escape)
    r1 S || return 1
    vget _he_rem "$_v1"
    _he_out=""
    while [ -n "$_he_rem" ]; do
      _he_r=${_he_rem#?}
      _he_c=${_he_rem%"$_he_r"}
      case $_he_c in
      '&') _he_out="${_he_out}&amp;" ;;
      '<') _he_out="${_he_out}&lt;" ;;
      '>') _he_out="${_he_out}&gt;" ;;
      '"') _he_out="${_he_out}&quot;" ;;
      "'") _he_out="${_he_out}&#39;" ;;
      *)   _he_out="${_he_out}${_he_c}" ;;
      esac
      _he_rem=$_he_r
    done
    mks "$_he_out"; return 0
    ;;
  str/html-unescape)
    r1 S || return 1
    vget _hu_rem "$_v1"
    _hu_out=""
    while :; do
      case $_hu_rem in
      *'&'*)
        _hu_pre=${_hu_rem%%'&'*}
        _hu_out="${_hu_out}${_hu_pre}"
        _hu_rem=${_hu_rem#*'&'}
        case $_hu_rem in
        *';'*)
          _hu_ent=${_hu_rem%%';'*}
          _hu_after=${_hu_rem#*';'}
          _hu_ok=0; _hu_rep=""
          case $_hu_ent in
          amp)  _hu_rep='&'; _hu_ok=1 ;;
          lt)   _hu_rep='<'; _hu_ok=1 ;;
          gt)   _hu_rep='>'; _hu_ok=1 ;;
          quot) _hu_rep='"'; _hu_ok=1 ;;
          apos) _hu_rep="'"; _hu_ok=1 ;;
          '#x'*|'#X'*)
            _hu_hx=${_hu_ent#??}
            if [ -n "$_hu_hx" ]; then
              case $_hu_hx in
              *[!0-9a-fA-F]*) ;;
              *)
                _hu_hx=${_hu_hx#"${_hu_hx%%[!0]*}"}
                if [ -n "$_hu_hx" ] && [ "${#_hu_hx}" -le 6 ]; then
                  _hu_cp=$((0x$_hu_hx))
                  if [ "$_hu_cp" -ge 1 ] && [ "$_hu_cp" -le 1114111 ] && { [ "$_hu_cp" -lt 55296 ] || [ "$_hu_cp" -gt 57343 ]; }; then
                    json_cp_to_utf8 "$_hu_cp"; _hu_rep=$RET; _hu_ok=1
                  fi
                fi
                ;;
              esac
            fi
            ;;
          '#'*)
            _hu_dc=${_hu_ent#?}
            if [ -n "$_hu_dc" ]; then
              case $_hu_dc in
              *[!0-9]*) ;;
              *)
                _hu_dc=${_hu_dc#"${_hu_dc%%[!0]*}"}
                if [ -n "$_hu_dc" ] && [ "${#_hu_dc}" -le 7 ]; then
                  if [ "$_hu_dc" -ge 1 ] && [ "$_hu_dc" -le 1114111 ] && { [ "$_hu_dc" -lt 55296 ] || [ "$_hu_dc" -gt 57343 ]; }; then
                    json_cp_to_utf8 "$_hu_dc"; _hu_rep=$RET; _hu_ok=1
                  fi
                fi
                ;;
              esac
            fi
            ;;
          esac
          if [ "$_hu_ok" -eq 1 ]; then
            _hu_out="${_hu_out}${_hu_rep}"
            _hu_rem=$_hu_after
          else
            _hu_out="${_hu_out}&"
          fi
          ;;
        *)
          _hu_out="${_hu_out}&${_hu_rem}"; break
          ;;
        esac
        ;;
      *) _hu_out="${_hu_out}${_hu_rem}"; break ;;
      esac
    done
    mks "$_hu_out"; return 0
    ;;
  str/escape-regex)
    r1 S || return 1
    vget _er_rem "$_v1"
    _er_out=""
    while [ -n "$_er_rem" ]; do
      _er_r=${_er_rem#?}; _er_c=${_er_rem%"$_er_r"}
      case $_er_c in
      '.'|'^'|'$'|'*'|'+'|'?'|'('|')'|'['|']'|'{'|'}'|'|'|'\') _er_out="${_er_out}\\${_er_c}" ;;
      *) _er_out="${_er_out}${_er_c}" ;;
      esac
      _er_rem=$_er_r
    done
    mks "$_er_out"; return 0
    ;;
  str/snake-case|str/kebab-case|str/camel-case|str/pascal-case)
    r1 S || return 1
    vget _cc_rem "$_v1"
    _cc_out=""; _cc_pcls=S; _cc_w=0; _cc_in=0
    while [ -n "$_cc_rem" ]; do
      _cc_r=${_cc_rem#?}; _cc_c=${_cc_rem%"$_cc_r"}; _cc_rem=$_cc_r
      case $_cc_c in [A-Z]) _cc_cls=U ;; [a-z]) _cc_cls=L ;; [0-9]) _cc_cls=D ;; *) _cc_cls=S ;; esac
      if [ "$_cc_cls" = S ]; then
        if [ "$_cc_in" -eq 1 ]; then _cc_in=0; _cc_w=$((_cc_w + 1)); fi
        _cc_pcls=S; continue
      fi
      if [ "$_cc_in" -eq 1 ] && [ "$_cc_cls" = U ]; then
        _cc_sp=0
        if [ "$_cc_pcls" = L ] || [ "$_cc_pcls" = D ]; then _cc_sp=1
        elif [ "$_cc_pcls" = U ] && [ -n "$_cc_rem" ]; then
          _cc_nc=${_cc_rem%"${_cc_rem#?}"}
          case $_cc_nc in [a-z]) _cc_sp=1 ;; esac
        fi
        if [ "$_cc_sp" -eq 1 ]; then _cc_w=$((_cc_w + 1)); _cc_in=0; fi
      fi
      if [ "$_cc_in" -eq 0 ]; then
        if [ "$_cc_w" -gt 0 ]; then
          case $_bn in
          str/snake-case) _cc_out="${_cc_out}_" ;;
          str/kebab-case) _cc_out="${_cc_out}-" ;;
          esac
        fi
        if [ "$_bn" = "str/pascal-case" ] || { [ "$_bn" = "str/camel-case" ] && [ "$_cc_w" -gt 0 ]; }; then
          str_to_upper "$_cc_c"
        else
          str_to_lower "$_cc_c"
        fi
        _cc_out="${_cc_out}${RET}"; _cc_in=1
      else
        str_to_lower "$_cc_c"; _cc_out="${_cc_out}${RET}"
      fi
      _cc_pcls=$_cc_cls
    done
    mks "$_cc_out"; return 0
    ;;
  str/common-prefix|str/common-suffix)
    r1 L || return 1
    llen _cp_n "$_v1"
    if [ "$_cp_n" -eq 0 ]; then mks ""; return 0; fi
    _cp_i=0
    while [ "$_cp_i" -lt "$_cp_n" ]; do
      lget _cp_el "$_v1" "$_cp_i"
      rt "$_cp_el" S || return 1
      _cp_i=$((_cp_i + 1))
    done
    lget _cp_el "$_v1" 0; vget _cp_p "$_cp_el"
    _cp_i=1
    while [ "$_cp_i" -lt "$_cp_n" ] && [ -n "$_cp_p" ]; do
      lget _cp_el "$_v1" "$_cp_i"; vget _cp_s "$_cp_el"
      if [ "$_bn" = "str/common-prefix" ]; then
        while [ -n "$_cp_p" ]; do
          case $_cp_s in "$_cp_p"*) break ;; esac
          _cp_p=${_cp_p%?}
        done
      else
        while [ -n "$_cp_p" ]; do
          case $_cp_s in *"$_cp_p") break ;; esac
          _cp_p=${_cp_p#?}
        done
      fi
      _cp_i=$((_cp_i + 1))
    done
    mks "$_cp_p"; return 0
    ;;
  net/int-to-ip)
    r1 I || return 1
    vget _ni_v "$_v1"
    if [ "$_ni_v" -lt 0 ] || [ "$_ni_v" -gt 4294967295 ]; then
      rerr "net/int-to-ip: integer out of IPv4 range (0..4294967295)"; return 1
    fi
    fmt_ipv4_sh "$_ni_v"
    return 0
    ;;
  net/cidr-contains?|net/cidr-info|net/cidr-overlap?|net/ip-to-int|net/ip-valid?)
    if [ "$_bn" = "net/cidr-contains?" ] || [ "$_bn" = "net/cidr-overlap?" ]; then
      r2 S S || return 1
      vget2 _nc_a "$_v1" _nc_b "$_v2"
    else
      r1 S || return 1
      vget _nc_a "$_v1"
    fi
    if [ "$_bn" = "net/ip-valid?" ] || [ "$_bn" = "net/ip-to-int" ]; then
      if parse_ipv4_sh "$_nc_a"; then
        [ "$_bn" = "net/ip-valid?" ] && RET=$V_TRUE || mki "$RET"
        return 0
      fi
      [ "$_bn" = "net/ip-valid?" ] && { RET=$V_FALSE; return 0; }
      rerr "net/ip-to-int: invalid IPv4 address '$_nc_a'"; return 1
    fi
    parse_cidr_sh "$_bn" "$_nc_a" || return 1
    _nc_nv=$_pc_net; _nc_pfx=$_pc_pfx
    if [ "$_bn" = "net/cidr-overlap?" ]; then
      parse_cidr_sh "$_bn" "$_nc_b" || return 1
      _nc_nv2=$_pc_net; _nc_pfx2=$_pc_pfx
      [ "$_nc_pfx" -lt "$_nc_pfx2" ] && _nc_mp=$_nc_pfx || _nc_mp=$_nc_pfx2
      if [ "$_nc_mp" -eq 0 ]; then _nc_mask=0; else _nc_mask=$(( (4294967295 << (32 - _nc_mp)) & 4294967295 )); fi
      [ $((_nc_nv & _nc_mask)) -eq $((_nc_nv2 & _nc_mask)) ] && RET=$V_TRUE || RET=$V_FALSE
      return 0
    fi
    if [ "$_nc_pfx" -eq 0 ]; then _nc_mask=0; else _nc_mask=$(( (4294967295 << (32 - _nc_pfx)) & 4294967295 )); fi
    if [ "$_bn" = "net/cidr-info" ]; then
      _nc_n0=$((_nc_nv & _nc_mask))
      _nc_bc=$((_nc_n0 | (4294967295 ^ _nc_mask)))
      mkm; _nc_m=$RET
      fmt_ipv4_sh "$_nc_n0"; mput "$_nc_m" "network" "$RET"
      fmt_ipv4_sh "$_nc_bc"; mput "$_nc_m" "broadcast" "$RET"
      fmt_ipv4_sh "$_nc_mask"; mput "$_nc_m" "mask" "$RET"
      mputi "$_nc_m" "prefix" "$_nc_pfx"
      mputi "$_nc_m" "count" "$((1 << (32 - _nc_pfx)))"
      RET=$_nc_m; return 0
    fi
    if ! parse_ipv4_sh "$_nc_b"; then rerr "$_bn: invalid IPv4 address '$_nc_b'"; return 1; fi
    [ $((_nc_nv & _nc_mask)) -eq $((RET & _nc_mask)) ] && RET=$V_TRUE || RET=$V_FALSE
    return 0
    ;;
  net/cidr-subnets)
    r2 S I || return 1
    vget2 _ns_c "$_v1" _ns_np "$_v2"
    parse_cidr_sh "net/cidr-subnets" "$_ns_c" || return 1
    _ns_nv=$_pc_net; _ns_p=$_pc_pfx
    if [ "$_ns_np" -lt "$_ns_p" ] || [ "$_ns_np" -gt 32 ]; then
      rerr "net/cidr-subnets: new prefix must be in ${_ns_p}..32"; return 1
    fi
    _ns_d=$((_ns_np - _ns_p))
    if [ "$_ns_d" -gt 10 ]; then
      rerr "net/cidr-subnets: too many subnets (max 1024)"; return 1
    fi
    if [ "$_ns_p" -eq 0 ]; then _ns_m=0; else _ns_m=$(( (4294967295 << (32 - _ns_p)) & 4294967295 )); fi
    _ns_base=$((_ns_nv & _ns_m))
    _ns_cnt=$((1 << _ns_d))
    _ns_step=$((1 << (32 - _ns_np)))
    mkl; _ns_out=$RET; _ns_i=0
    while [ "$_ns_i" -lt "$_ns_cnt" ]; do
      _ns_cur=$((_ns_base + _ns_i * _ns_step))
      mks "$(( (_ns_cur >> 24) & 255 )).$(( (_ns_cur >> 16) & 255 )).$(( (_ns_cur >> 8) & 255 )).$(( _ns_cur & 255 ))/${_ns_np}"
      lpush "$_ns_out" "$RET"
      _ns_i=$((_ns_i + 1))
    done
    RET=$_ns_out; return 0
    ;;
  str/shell-split)
    r1 S || return 1
    vget _ss_rem "$_v1"
    mkl; _ss_out=$RET
    _ss_tok=""; _ss_has=0; _ss_q=0
    while [ -n "$_ss_rem" ]; do
      _ss_r=${_ss_rem#?}; _ss_c=${_ss_rem%"$_ss_r"}; _ss_rem=$_ss_r
      if [ "$_ss_q" -eq 0 ]; then
        case $_ss_c in
        ' '|"$TAB"|"$NL"|"$CR")
          if [ "$_ss_has" -eq 1 ]; then lpushs "$_ss_out" "$_ss_tok"; _ss_tok=""; _ss_has=0; fi ;;
        "'") _ss_q=1; _ss_has=1 ;;
        '"') _ss_q=2; _ss_has=1 ;;
        '\')
          if [ -z "$_ss_rem" ]; then rerr "str/shell-split: trailing backslash"; return 1; fi
          _ss_r=${_ss_rem#?}; _ss_nc=${_ss_rem%"$_ss_r"}; _ss_rem=$_ss_r
          _ss_tok="${_ss_tok}${_ss_nc}"; _ss_has=1 ;;
        *) _ss_tok="${_ss_tok}${_ss_c}"; _ss_has=1 ;;
        esac
      elif [ "$_ss_q" -eq 1 ]; then
        if [ "$_ss_c" = "'" ]; then _ss_q=0; else _ss_tok="${_ss_tok}${_ss_c}"; fi
      else
        if [ "$_ss_c" = '"' ]; then _ss_q=0
        elif [ "$_ss_c" = '\' ]; then
          if [ -z "$_ss_rem" ]; then rerr "str/shell-split: unclosed double quote"; return 1; fi
          _ss_r=${_ss_rem#?}; _ss_nc=${_ss_rem%"$_ss_r"}; _ss_rem=$_ss_r
          case $_ss_nc in '"'|'\') _ss_tok="${_ss_tok}${_ss_nc}" ;; *) _ss_tok="${_ss_tok}\\${_ss_nc}" ;; esac
        else
          _ss_tok="${_ss_tok}${_ss_c}"
        fi
      fi
    done
    if [ "$_ss_q" -eq 1 ]; then rerr "str/shell-split: unclosed single quote"; return 1; fi
    if [ "$_ss_q" -eq 2 ]; then rerr "str/shell-split: unclosed double quote"; return 1; fi
    if [ "$_ss_has" -eq 1 ]; then lpushs "$_ss_out" "$_ss_tok"; fi
    RET=$_ss_out; return 0
    ;;
  dotenv/parse)
    r1 S || return 1
    vget _de_rem "$_v1"
    mkm; _de_map=$RET; _de_lno=0
    while [ -n "$_de_rem" ]; do
      _de_lno=$((_de_lno + 1))
      case $_de_rem in
      *"$NL"*) _de_ln=${_de_rem%%"$NL"*}; _de_rem=${_de_rem#*"$NL"} ;;
      *)       _de_ln=$_de_rem; _de_rem="" ;;
      esac
      _de_ln=${_de_ln%"$CR"}
      trim_ht_sh "$_de_ln"; _de_tr=$RET
      case $_de_tr in ''|'#'*) continue ;; esac
      case $_de_tr in
      export' '*|export"$TAB"*) _de_tr=${_de_tr#export}; trim_ht_sh "$_de_tr"; _de_tr=$RET ;;
      esac
      case $_de_tr in
      *=*) _de_k=${_de_tr%%=*}; _de_v=${_de_tr#*=} ;;
      *) rerr "dotenv/parse: missing '=' on line $_de_lno"; return 1 ;;
      esac
      trim_ht_sh "$_de_k"; _de_k=$RET
      if [ -z "$_de_k" ]; then rerr "dotenv/parse: empty key on line $_de_lno"; return 1; fi
      case $_de_k in '#'*|*' '*|*"$TAB"*|*"$CR"*)
        rerr "dotenv/parse: invalid key '$_de_k' on line $_de_lno"; return 1 ;;
      esac
      while :; do
        case $_de_v in ' '*|"$TAB"*) _de_v=${_de_v#?} ;; *) break ;; esac
      done
      case $_de_v in
      '"'*)
        _de_v=${_de_v#?}; _de_out=""; _de_cl=0
        while [ -n "$_de_v" ]; do
          _de_r=${_de_v#?}; _de_c=${_de_v%"$_de_r"}; _de_v=$_de_r
          if [ "$_de_c" = '"' ]; then _de_cl=1; break
          elif [ "$_de_c" = '\' ]; then
            [ -z "$_de_v" ] && break
            _de_r=${_de_v#?}; _de_nc=${_de_v%"$_de_r"}; _de_v=$_de_r
            case $_de_nc in
            n) _de_out="${_de_out}${NL}" ;; r) _de_out="${_de_out}${CR}" ;;
            t) _de_out="${_de_out}${TAB}" ;; '"'|'\') _de_out="${_de_out}${_de_nc}" ;;
            *) _de_out="${_de_out}\\${_de_nc}" ;;
            esac
          else
            _de_out="${_de_out}${_de_c}"
          fi
        done
        if [ "$_de_cl" -eq 0 ]; then rerr "dotenv/parse: unclosed double quote on line $_de_lno"; return 1; fi
        trim_ht_sh "$_de_v"; _de_tr2=$RET
        case $_de_tr2 in ''|'#'*) ;; *) rerr "dotenv/parse: unexpected trailing text on line $_de_lno"; return 1 ;; esac
        _de_val=$_de_out
        ;;
      "'"*)
        _de_v=${_de_v#?}
        case $_de_v in
        *"'"*) _de_val=${_de_v%%"'"*}; _de_v=${_de_v#*"'"} ;;
        *) rerr "dotenv/parse: unclosed single quote on line $_de_lno"; return 1 ;;
        esac
        trim_ht_sh "$_de_v"; _de_tr2=$RET
        case $_de_tr2 in ''|'#'*) ;; *) rerr "dotenv/parse: unexpected trailing text on line $_de_lno"; return 1 ;; esac
        ;;
      *)
        _de_out=""; _de_prevws=1; _de_scan=$_de_v
        while [ -n "$_de_scan" ]; do
          _de_r=${_de_scan#?}; _de_c=${_de_scan%"$_de_r"}; _de_scan=$_de_r
          if [ "$_de_c" = '#' ] && [ "$_de_prevws" -eq 1 ]; then break; fi
          _de_out="${_de_out}${_de_c}"
          case $_de_c in ' '|"$TAB") _de_prevws=1 ;; *) _de_prevws=0 ;; esac
        done
        while :; do
          case $_de_out in *' '|*"$TAB") _de_out=${_de_out%?} ;; *) break ;; esac
        done
        _de_val=$_de_out
        ;;
      esac
      mputs "$_de_map" "$_de_k" "$_de_val"
    done
    RET=$_de_map; return 0
    ;;
  dotenv/encode)
    r1 M || return 1
    eval "_de_n=\$VM_$_v1"; _de_i=0; _de_res=""
    while [ "$_de_i" -lt "$_de_n" ]; do
      eval "_de_k=\$VMK_${_v1}_${_de_i}; _de_vid=\$VMV_${_v1}_${_de_i}"
      case $_de_k in ''|'#'*|*'='*|*' '*|*"$TAB"*|*"$NL"*|*"$CR"*)
        rerr "dotenv/encode: invalid key '$_de_k'"; return 1 ;;
      esac
      v2s "$_de_vid" 0 || return 1
      _de_s=$RET; _de_q=0
      case $_de_s in
      *' '*|*"$TAB"*|*"$NL"*|*"$CR"*|*'#'*|*'"'*|*"'"*|*'\'*) _de_q=1 ;;
      esac
      if [ "$_de_q" -eq 1 ]; then
        _de_e='"'; _de_r0=$_de_s
        while [ -n "$_de_r0" ]; do
          _de_r1=${_de_r0#?}; _de_ch=${_de_r0%"$_de_r1"}; _de_r0=$_de_r1
          case $_de_ch in
          '\') _de_e="${_de_e}\\\\" ;; '"') _de_e="${_de_e}\\\"" ;;
          "$NL") _de_e="${_de_e}\\n" ;; "$CR") _de_e="${_de_e}\\r" ;;
          "$TAB") _de_e="${_de_e}\\t" ;; *) _de_e="${_de_e}${_de_ch}" ;;
          esac
        done
        _de_line="${_de_k}=${_de_e}\""
      else
        _de_line="${_de_k}=${_de_s}"
      fi
      if [ "$_de_i" -gt 0 ]; then _de_res="${_de_res}${NL}${_de_line}"; else _de_res=$_de_line; fi
      _de_i=$((_de_i + 1))
    done
    mks "$_de_res"; return 0
    ;;
  str/distance)
    r2 S S || return 1
    vget2 _ld_a "$_v1" _ld_b "$_v2"
    _ld_m=${#_ld_a}; _ld_n=${#_ld_b}
    if [ "$_ld_m" -eq 0 ]; then mki "$_ld_n"; return 0; fi
    if [ "$_ld_n" -eq 0 ]; then mki "$_ld_m"; return 0; fi
    if [ "$_ld_m" -gt $((250000 / _ld_n)) ]; then
      rerr "str/distance: input too large (max 250000 char pairs)"; return 1
    fi
    _ld_rem=$_ld_b; _ld_j=0
    while [ -n "$_ld_rem" ]; do
      _ld_r=${_ld_rem#?}; _ld_c=${_ld_rem%"$_ld_r"}
      eval "LDB_${_ld_j}=\$_ld_c"
      _ld_j=$((_ld_j + 1)); _ld_rem=$_ld_r
    done
    _ld_j=0
    while [ "$_ld_j" -le "$_ld_n" ]; do
      eval "LDP_${_ld_j}=$_ld_j"
      _ld_j=$((_ld_j + 1))
    done
    _ld_rem=$_ld_a; _ld_i=1
    while [ -n "$_ld_rem" ]; do
      _ld_r=${_ld_rem#?}; _ld_ac=${_ld_rem%"$_ld_r"}
      eval "LDC_0=$_ld_i"
      _ld_j=1
      while [ "$_ld_j" -le "$_ld_n" ]; do
        eval "_ld_bc=\$LDB_$((_ld_j - 1))"
        [ "$_ld_ac" = "$_ld_bc" ] && _ld_cost=0 || _ld_cost=1
        eval "_ld_del=\$((LDP_${_ld_j} + 1)); _ld_ins=\$((LDC_$((_ld_j - 1)) + 1)); _ld_sub=\$((LDP_$((_ld_j - 1)) + _ld_cost))"
        _ld_best=$_ld_del
        [ "$_ld_ins" -lt "$_ld_best" ] && _ld_best=$_ld_ins
        [ "$_ld_sub" -lt "$_ld_best" ] && _ld_best=$_ld_sub
        eval "LDC_${_ld_j}=$_ld_best"
        _ld_j=$((_ld_j + 1))
      done
      _ld_j=0
      while [ "$_ld_j" -le "$_ld_n" ]; do
        eval "LDP_${_ld_j}=\$LDC_${_ld_j}"
        _ld_j=$((_ld_j + 1))
      done
      _ld_i=$((_ld_i + 1)); _ld_rem=$_ld_r
    done
    eval "mki \$LDP_${_ld_n}"; return 0
    ;;

  # ---- Data Pipeline Builtins ----
  zip-map)
    r2 L L || return 1
    eval "_zm_n1=\$VL_$_v1; _zm_n2=\$VL_$_v2"
    [ "$_zm_n1" -lt "$_zm_n2" ] && _zm_n=$_zm_n1 || _zm_n=$_zm_n2
    mkm; _zm_m=$RET; _zm_i=0
    while [ "$_zm_i" -lt "$_zm_n" ]; do
      eval "_zm_kv=\$VL_${_v1}_${_zm_i}; _zm_vv=\$VL_${_v2}_${_zm_i}"
      v2s "$_zm_kv" 0 || return 1
      _zm_ks=$RET
      mput "$_zm_m" "$_zm_ks" "$_zm_vv"
      _zm_i=$((_zm_i + 1))
    done
    RET=$_zm_m; return 0
    ;;
  list/window)
    r2 L I || return 1
    eval "_lw_n=\$VL_$_v1; _lw_k=\$VV_$_v2"
    if [ "$_lw_k" -le 0 ]; then rerr "list/window: size must be > 0"; return 1; fi
    mkl; _lw_out=$RET
    _lw_i=0
    while [ $((_lw_i + _lw_k)) -le "$_lw_n" ]; do
      mkl; _lw_sub=$RET; _lw_j=0
      while [ "$_lw_j" -lt "$_lw_k" ]; do
        eval "_lw_el=\$VL_${_v1}_$((_lw_i + _lw_j))"
        lpush "$_lw_sub" "$_lw_el"
        _lw_j=$((_lw_j + 1))
      done
      lpush "$_lw_out" "$_lw_sub"
      _lw_i=$((_lw_i + 1))
    done
    RET=$_lw_out; return 0
    ;;
  list/transpose)
    r1 L || return 1
    llen _lt_nr "$_v1"
    mkl; _lt_out=$RET
    if [ "$_lt_nr" -eq 0 ]; then RET=$_lt_out; return 0; fi
    _lt_nc=-1; _lt_r=0
    while [ "$_lt_r" -lt "$_lt_nr" ]; do
      lget _lt_row "$_v1" "$_lt_r"
      req_t "list/transpose row" "$_lt_row" "L" || return 1
      llen _lt_rl "$_lt_row"
      if [ "$_lt_nc" -lt 0 ] || [ "$_lt_rl" -lt "$_lt_nc" ]; then _lt_nc=$_lt_rl; fi
      _lt_r=$((_lt_r + 1))
    done
    _lt_c=0
    while [ "$_lt_c" -lt "$_lt_nc" ]; do
      mkl; _lt_col=$RET; _lt_r=0
      while [ "$_lt_r" -lt "$_lt_nr" ]; do
        lget _lt_row "$_v1" "$_lt_r"
        lget _lt_el "$_lt_row" "$_lt_c"
        lpush "$_lt_col" "$_lt_el"
        _lt_r=$((_lt_r + 1))
      done
      lpush "$_lt_out" "$_lt_col"
      _lt_c=$((_lt_c + 1))
    done
    RET=$_lt_out; return 0
    ;;
  map/deep-merge)
    mkm; _dm_acc=$RET
    _dm_i=0
    while [ "$_dm_i" -lt "$_ac" ]; do
      lget _dm_m "$_al" "$_dm_i"
      rt "$_dm_m" M || return 1
      _dm_i=$((_dm_i + 1))
    done
    _dm_i=0
    while [ "$_dm_i" -lt "$_ac" ]; do
      lget _dm_m "$_al" "$_dm_i"
      map_deep_merge_sh "$_dm_acc" "$_dm_m" || return 1
      _dm_acc=$RET
      _dm_i=$((_dm_i + 1))
    done
    RET=$_dm_acc; return 0
    ;;
  map/diff)
    r2 M M || return 1
    _md_a=$_v1; _md_b=$_v2
    mkm; _md_add=$RET
    mkl; _md_rem=$RET
    mkm; _md_chg=$RET
    eval "_md_bn=\$VM_$_md_b"; _md_i=0
    while [ "$_md_i" -lt "$_md_bn" ]; do
      eval "_md_k=\$VMK_${_md_b}_${_md_i}; _md_v=\$VMV_${_md_b}_${_md_i}"
      if ! mget "$_md_a" "$_md_k"; then mput "$_md_add" "$_md_k" "$_md_v"; fi
      _md_i=$((_md_i + 1))
    done
    eval "_md_an=\$VM_$_md_a"; _md_i=0
    while [ "$_md_i" -lt "$_md_an" ]; do
      eval "_md_k=\$VMK_${_md_a}_${_md_i}; _md_v=\$VMV_${_md_a}_${_md_i}"
      if ! mget "$_md_b" "$_md_k"; then
        lpushs "$_md_rem" "$_md_k"
      else
        _md_v2=$RET
        if ! veq "$_md_v" "$_md_v2"; then
          [ "$ERR" -ne 0 ] && return 1
          mkm; _md_e=$RET
          mput "$_md_e" "old" "$_md_v"
          mput "$_md_e" "new" "$_md_v2"
          mput "$_md_chg" "$_md_k" "$_md_e"
        fi
      fi
      _md_i=$((_md_i + 1))
    done
    mkm; _md_out=$RET
    mput "$_md_out" "added" "$_md_add"
    mput "$_md_out" "removed" "$_md_rem"
    mput "$_md_out" "changed" "$_md_chg"
    RET=$_md_out; return 0
    ;;
  uuid/v5)
    r2 S S || return 1
    vget2 _u5_ns "$_v1" _u5_nm "$_v2"
    case $_u5_ns in
    dns)  _u5_ns="6ba7b810-9dad-11d1-80b4-00c04fd430c8" ;;
    url)  _u5_ns="6ba7b811-9dad-11d1-80b4-00c04fd430c8" ;;
    oid)  _u5_ns="6ba7b812-9dad-11d1-80b4-00c04fd430c8" ;;
    x500) _u5_ns="6ba7b814-9dad-11d1-80b4-00c04fd430c8" ;;
    esac
    _u5_ok=0
    if [ "${#_u5_ns}" -eq 36 ]; then
      case $_u5_ns in
      *-*-*-*-*)
        _u5_1=${_u5_ns%%-*}; _u5_r=${_u5_ns#*-}
        _u5_2=${_u5_r%%-*}; _u5_r=${_u5_r#*-}
        _u5_3=${_u5_r%%-*}; _u5_r=${_u5_r#*-}
        _u5_4=${_u5_r%%-*}; _u5_5=${_u5_r#*-}
        if [ "${#_u5_1}" -eq 8 ] && [ "${#_u5_2}" -eq 4 ] && [ "${#_u5_3}" -eq 4 ] && [ "${#_u5_4}" -eq 4 ] && [ "${#_u5_5}" -eq 12 ]; then
          _u5_hx="${_u5_1}${_u5_2}${_u5_3}${_u5_4}${_u5_5}"
          case $_u5_hx in *[!0-9a-fA-F]*) ;; *) _u5_ok=1 ;; esac
        fi ;;
      esac
    fi
    if [ "$_u5_ok" -eq 0 ]; then rerr "uuid/v5: invalid namespace UUID"; return 1; fi
    _u5_i=0
    while [ "$_u5_i" -lt 16 ]; do
      _u5_r=${_u5_hx#?}; _u5_c1=${_u5_hx%"$_u5_r"}; _u5_hx=$_u5_r
      _u5_r=${_u5_hx#?}; _u5_c2=${_u5_hx%"$_u5_r"}; _u5_hx=$_u5_r
      hex_nib_val_sh "$_u5_c1"; _u5_hi=$RET
      hex_nib_val_sh "$_u5_c2"
      eval "SHAB_${_u5_i}=$(( (_u5_hi << 4) | RET ))"
      _u5_i=$((_u5_i + 1))
    done
    while [ -n "$_u5_nm" ]; do
      _u5_r=${_u5_nm#?}; _u5_ch=${_u5_nm%"$_u5_r"}; _u5_nm=$_u5_r
      ord_byte_sh "$_u5_ch"
      eval "SHAB_${_u5_i}=\$RET"
      _u5_i=$((_u5_i + 1))
    done
    sha1_bytes_sh "$_u5_i"
    SHAD_6=$(( (SHAD_6 & 15) | 80 ))
    SHAD_8=$(( (SHAD_8 & 63) | 128 ))
    _u5_out=""; _u5_i=0
    while [ "$_u5_i" -lt 16 ]; do
      case $_u5_i in 4|6|8|10) _u5_out="${_u5_out}-" ;; esac
      eval "_u5_b=\$SHAD_${_u5_i}"
      byte_to_hex2_sh "$_u5_b"
      _u5_out="${_u5_out}${RET}"
      _u5_i=$((_u5_i + 1))
    done
    mks "$_u5_out"; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
