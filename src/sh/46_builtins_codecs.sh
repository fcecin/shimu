# @doc-module Codecs, Binary I/O, Checksums & Formats
# @doc-desc NUL-safe binary file I/O, endian byte packing, Hex/URL/Base64 byte codecs, CSV/INI/JSONL parsers & encoders, CRC-32/Adler-32/FNV-1a/HMAC-SHA256, extended paths, math, and line diff.
# @doc-c-peer src/c/26_builtins_codecs.c
#
# @doc-group Extended Paths & Integer Math
# @doc-note Lexical extension/stem/normalization/relative paths, URL-safe slugification, and exact integer abs, sign, floor isqrt, floor log2, clamp, and integer power.
# @doc-fns path/ext path/stem path/norm path/abs? path/abs path/rel str/slugify
# @doc-fns math/abs math/sign math/isqrt math/log2 math/clamp math/pow
# @doc-example (list (path/norm "/a/b/../c.txt") (math/isqrt 144) (math/pow 2 10))
#
# @doc-group Structured Formats & Line Diff
# @doc-note Pure-core JSONL, RFC 4180 CSV, and INI parse/encode codecs plus LCS-based line-by-line text diffing.
# @doc-fns jsonl/parse jsonl/encode csv/parse csv/encode ini/parse ini/encode diff/lines
# @doc-example (csv/parse "k,v\na,1\nb,2")
#
# @doc-group Binary I/O & Byte Packing
# @doc-note NUL-safe file byte I/O (fs-read/fs-write), PATH lookup (sys/which), big/little-endian integer packing (1..8 bytes), repeating-key byte XOR, and byte-list searching.
# @doc-fns fs/read-bytes fs/write-bytes sys/which bytes/pack-be bytes/unpack-be
# @doc-fns bytes/pack-le bytes/unpack-le bytes/xor bytes/index-of bytes/starts-with? bytes/ends-with?
# @doc-example (bytes/unpack-be (bytes/pack-be 66051 4))
#
# @doc-group Hex, URL & Base64 Byte Codecs
# @doc-note Lowercase Hex encode/decode, RFC 3986 percent-encoding, URL parsing & query encoding, and NUL-safe RFC 4648 Base64/Base64URL byte-list codecs.
# @doc-fns hex/encode hex/decode hex/encode-bytes hex/decode-bytes
# @doc-fns url/encode url/decode url/parse url/query-encode url/query-parse
# @doc-fns b64/encode-bytes b64/decode-bytes b64/url-encode-bytes b64/url-decode-bytes
# @doc-example (get (url/parse "https://example.com:8080/p?a=1#h") "host")
#
# @doc-group Checksums & HMAC-SHA256
# @doc-note Pure-core IEEE CRC-32, RFC 1950 Adler-32, 64-bit FNV-1a checksums, and built-in FIPS 180-4 HMAC-SHA256.
# @doc-fns hash/crc32 hash/crc32-bytes hash/adler32-bytes hash/fnv1a hash/hmac-sha256
# @doc-example (hash/crc32 "123456789")
#
# @doc-group Command Resolution
# @doc-note Grammar-validated tiered command lookup (cmd/resolve) and discovery (cmd/list) powering `shimu -x <cmd>` across base/cmd/, installed extensions, and user ~/.shimu/cmd/.
# @doc-fns cmd/resolve cmd/list
# @doc-example (list? (cmd/list))
# ---- Batch 2 Builtins: Binary FS I/O, Codecs, Built-in Crypto, Formats, Diff, Paths, Math ----

# Zero-fork ASCII byte -> int (1..255), fallback to printf for non-ASCII/control bytes
ord_byte_sh() {
  case $1 in
  ' ') RET=32 ;; '!') RET=33 ;; '"') RET=34 ;; '#') RET=35 ;; '$') RET=36 ;;
  '%') RET=37 ;; '&') RET=38 ;; "'") RET=39 ;; '(') RET=40 ;; ')') RET=41 ;;
  '*') RET=42 ;; '+') RET=43 ;; ',') RET=44 ;; '-') RET=45 ;; '.') RET=46 ;;
  '/') RET=47 ;; '0') RET=48 ;; '1') RET=49 ;; '2') RET=50 ;; '3') RET=51 ;;
  '4') RET=52 ;; '5') RET=53 ;; '6') RET=54 ;; '7') RET=55 ;; '8') RET=56 ;;
  '9') RET=57 ;; ':') RET=58 ;; ';') RET=59 ;; '<') RET=60 ;; '=') RET=61 ;;
  '>') RET=62 ;; '?') RET=63 ;; '@') RET=64 ;; 'A') RET=65 ;; 'B') RET=66 ;;
  'C') RET=67 ;; 'D') RET=68 ;; 'E') RET=69 ;; 'F') RET=70 ;; 'G') RET=71 ;;
  'H') RET=72 ;; 'I') RET=73 ;; 'J') RET=74 ;; 'K') RET=75 ;; 'L') RET=76 ;;
  'M') RET=77 ;; 'N') RET=78 ;; 'O') RET=79 ;; 'P') RET=80 ;; 'Q') RET=81 ;;
  'R') RET=82 ;; 'S') RET=83 ;; 'T') RET=84 ;; 'U') RET=85 ;; 'V') RET=86 ;;
  'W') RET=87 ;; 'X') RET=88 ;; 'Y') RET=89 ;; 'Z') RET=90 ;; '[') RET=91 ;;
  '\') RET=92 ;; ']') RET=93 ;; '^') RET=94 ;; '_') RET=95 ;; "$BKT") RET=96 ;;
  'a') RET=97 ;; 'b') RET=98 ;; 'c') RET=99 ;; 'd') RET=100 ;; 'e') RET=101 ;;
  'f') RET=102 ;; 'g') RET=103 ;; 'h') RET=104 ;; 'i') RET=105 ;; 'j') RET=106 ;;
  'k') RET=107 ;; 'l') RET=108 ;; 'm') RET=109 ;; 'n') RET=110 ;; 'o') RET=111 ;;
  'p') RET=112 ;; 'q') RET=113 ;; 'r') RET=114 ;; 's') RET=115 ;; 't') RET=116 ;;
  'u') RET=117 ;; 'v') RET=118 ;; 'w') RET=119 ;; 'x') RET=120 ;; 'y') RET=121 ;;
  'z') RET=122 ;; '{') RET=123 ;; '|') RET=124 ;; '}') RET=125 ;; '~') RET=126 ;;
  "$TAB") RET=9 ;; "$NL") RET=10 ;; "$CR") RET=13 ;;
  *) RET=$(printf '%d' "'$1") ;;
  esac
}

nib_lo_sh() {
  case $1 in
  [0-9]) RET=$1 ;; 10) RET=a ;; 11) RET=b ;; 12) RET=c ;; 13) RET=d ;; 14) RET=e ;; *) RET=f ;;
  esac
}

nib_up_sh() {
  case $1 in
  [0-9]) RET=$1 ;; 10) RET=A ;; 11) RET=B ;; 12) RET=C ;; 13) RET=D ;; 14) RET=E ;; *) RET=F ;;
  esac
}

byte_to_hex2_sh() {
  nib_lo_sh $((($1 >> 4) & 15)); _h2_a=$RET
  nib_lo_sh $(($1 & 15))
  RET="${_h2_a}${RET}"
}

byte_to_HEX2_sh() {
  nib_up_sh $((($1 >> 4) & 15)); _H2_a=$RET
  nib_up_sh $(($1 & 15))
  RET="${_H2_a}${RET}"
}

u32_to_hex8_sh() {
  _u32_v=$(($1 & 4294967295))
  byte_to_hex2_sh $(((_u32_v >> 24) & 255)); _u32_a=$RET
  byte_to_hex2_sh $(((_u32_v >> 16) & 255)); _u32_b=$RET
  byte_to_hex2_sh $(((_u32_v >> 8) & 255));  _u32_c=$RET
  byte_to_hex2_sh $((_u32_v & 255))
  RET="${_u32_a}${_u32_b}${_u32_c}${RET}"
}

hex_nib_val_sh() {
  case $1 in
  [0-9]) RET=$1 ;; a|A) RET=10 ;; b|B) RET=11 ;; c|C) RET=12 ;; d|D) RET=13 ;; e|E) RET=14 ;; f|F) RET=15 ;;
  *) return 1 ;;
  esac
  return 0
}

byte_to_oct3_sh() {
  _bo_v=$1
  _bo_d0=$((_bo_v / 64))
  _bo_d1=$(((_bo_v / 8) % 8))
  _bo_d2=$((_bo_v % 8))
  RET="\\${_bo_d0}${_bo_d1}${_bo_d2}"
}

# ---- Pure POSIX sh Base64 (RFC 4648, zero forks!) ----
b64_enc_ch_sh() {
  case $1 in
  0) RET=A ;; 1) RET=B ;; 2) RET=C ;; 3) RET=D ;; 4) RET=E ;; 5) RET=F ;; 6) RET=G ;; 7) RET=H ;;
  8) RET=I ;; 9) RET=J ;; 10) RET=K ;; 11) RET=L ;; 12) RET=M ;; 13) RET=N ;; 14) RET=O ;; 15) RET=P ;;
  16) RET=Q ;; 17) RET=R ;; 18) RET=S ;; 19) RET=T ;; 20) RET=U ;; 21) RET=V ;; 22) RET=W ;; 23) RET=X ;;
  24) RET=Y ;; 25) RET=Z ;; 26) RET=a ;; 27) RET=b ;; 28) RET=c ;; 29) RET=d ;; 30) RET=e ;; 31) RET=f ;;
  32) RET=g ;; 33) RET=h ;; 34) RET=i ;; 35) RET=j ;; 36) RET=k ;; 37) RET=l ;; 38) RET=m ;; 39) RET=n ;;
  40) RET=o ;; 41) RET=p ;; 42) RET=q ;; 43) RET=r ;; 44) RET=s ;; 45) RET=t ;; 46) RET=u ;; 47) RET=v ;;
  48) RET=w ;; 49) RET=x ;; 50) RET=y ;; 51) RET=z ;; 52) RET=0 ;; 53) RET=1 ;; 54) RET=2 ;; 55) RET=3 ;;
  56) RET=4 ;; 57) RET=5 ;; 58) RET=6 ;; 59) RET=7 ;; 60) RET=8 ;; 61) RET=9 ;; 62) RET=+ ;; *) RET=/ ;;
  esac
}

b64_dec_ch_sh() {
  case $1 in
  [A-Z]) ord_byte_sh "$1"; RET=$((RET - 65)) ;;
  [a-z]) ord_byte_sh "$1"; RET=$((RET - 71)) ;;
  [0-9]) ord_byte_sh "$1"; RET=$((RET + 4)) ;;
  '+') RET=62 ;; '/') RET=63 ;; *) return 1 ;;
  esac
  return 0
}

b64_encode_arr_sh() {
  # Encodes global B64B_0..B64B_{n-1} ($1 = n) -> RET
  _be_n=$1
  _be_i=0
  _be_out=""
  while [ "$_be_i" -lt "$_be_n" ]; do
    eval "_be_b0=\$B64B_${_be_i}"
    _be_i1=$((_be_i + 1))
    _be_i2=$((_be_i + 2))
    if [ "$_be_i1" -lt "$_be_n" ]; then
      eval "_be_b1=\$B64B_${_be_i1}"; _be_has1=1
    else
      _be_b1=0; _be_has1=0
    fi
    if [ "$_be_i2" -lt "$_be_n" ]; then
      eval "_be_b2=\$B64B_${_be_i2}"; _be_has2=1
    else
      _be_b2=0; _be_has2=0
    fi
    _be_tr=$(( (_be_b0 << 16) | (_be_b1 << 8) | _be_b2 ))
    b64_enc_ch_sh $(((_be_tr >> 18) & 63)); _be_c0=$RET
    b64_enc_ch_sh $(((_be_tr >> 12) & 63)); _be_c1=$RET
    if [ "$_be_has1" -eq 1 ]; then
      b64_enc_ch_sh $(((_be_tr >> 6) & 63)); _be_c2=$RET
    else
      _be_c2="="
    fi
    if [ "$_be_has2" -eq 1 ]; then
      b64_enc_ch_sh $((_be_tr & 63)); _be_c3=$RET
    else
      _be_c3="="
    fi
    _be_out="${_be_out}${_be_c0}${_be_c1}${_be_c2}${_be_c3}"
    _be_i=$((_be_i + 3))
  done
  RET=$_be_out
}

b64_decode_to_arr_sh() {
  # Decodes base64 string $1 into global B64D_0..B64D_{B64D_N-1}; returns 0 ok, 1 invalid
  validate_b64_input "$1" || return 1
  _bd_s=$RET
  B64D_N=0
  while [ -n "$_bd_s" ]; do
    _bd_r1=${_bd_s#?}; _bd_c0=${_bd_s%"$_bd_r1"}
    _bd_r2=${_bd_r1#?}; _bd_c1=${_bd_r1%"$_bd_r2"}
    _bd_r3=${_bd_r2#?}; _bd_c2=${_bd_r2%"$_bd_r3"}
    _bd_s=${_bd_r3#?}; _bd_c3=${_bd_r3%"$_bd_s"}
    b64_dec_ch_sh "$_bd_c0" || return 1; _bd_v0=$RET
    b64_dec_ch_sh "$_bd_c1" || return 1; _bd_v1=$RET
    if [ "$_bd_c2" = "=" ]; then
      _bd_v2=0; _bd_p2=1
    else
      b64_dec_ch_sh "$_bd_c2" || return 1; _bd_v2=$RET; _bd_p2=0
    fi
    if [ "$_bd_c3" = "=" ]; then
      _bd_v3=0; _bd_p3=1
    else
      b64_dec_ch_sh "$_bd_c3" || return 1; _bd_v3=$RET; _bd_p3=0
    fi
    _bd_tr=$(( (_bd_v0 << 18) | (_bd_v1 << 12) | (_bd_v2 << 6) | _bd_v3 ))
    eval "B64D_${B64D_N}=$(((_bd_tr >> 16) & 255))"
    B64D_N=$((B64D_N + 1))
    if [ "$_bd_p2" -eq 0 ]; then
      eval "B64D_${B64D_N}=$(((_bd_tr >> 8) & 255))"
      B64D_N=$((B64D_N + 1))
    fi
    if [ "$_bd_p3" -eq 0 ]; then
      eval "B64D_${B64D_N}=$((_bd_tr & 255))"
      B64D_N=$((B64D_N + 1))
    fi
  done
  return 0
}

b64_encode_str_pure_sh() {
  _bes_rem=$1
  _bes_n=0
  while [ -n "$_bes_rem" ]; do
    _bes_r=${_bes_rem#?}
    _bes_c=${_bes_rem%"$_bes_r"}
    ord_byte_sh "$_bes_c"
    eval "B64B_${_bes_n}=\$RET"
    _bes_n=$((_bes_n + 1))
    _bes_rem=$_bes_r
  done
  b64_encode_arr_sh "$_bes_n"
}

b64_decode_str_pure_sh() {
  b64_decode_to_arr_sh "$1" || { rerr "b64/decode: invalid base64 input"; return 1; }
  _bds_i=0
  _bds_fmt=""
  _bds_out=""
  while [ "$_bds_i" -lt "$B64D_N" ]; do
    eval "_bds_b=\$B64D_${_bds_i}"
    if [ "$_bds_b" -eq 0 ]; then
      rerr "b64/decode: NUL byte not allowed in str; use b64/decode-bytes"
      return 1
    fi
    byte_to_oct3_sh "$_bds_b"
    _bds_fmt="${_bds_fmt}${RET}"
    _bds_i=$((_bds_i + 1))
    if [ $((_bds_i % 256)) -eq 0 ] || [ "$_bds_i" -eq "$B64D_N" ]; then
      _bds_ch=$(printf "${_bds_fmt}x")
      _bds_out="${_bds_out}${_bds_ch%x}"
      _bds_fmt=""
    fi
  done
  RET=$_bds_out
  return 0
}

# ---- Pure POSIX sh FIPS 180-4 SHA-256 & RFC 2104 HMAC-SHA256 (zero forks!) ----
SHA256_K_INIT=0
sha256_init_k() {
  [ "$SHA256_K_INIT" -eq 1 ] && return 0
  SHA256_K_INIT=1
  _sk_i=0
  for _sk_v in \
    1116352408 1899447441 3049323471 3921009573 961987163 1508970993 2453635748 2870763221 \
    3624381080 310598401 607225278 1426881987 1925078388 2162078206 2614888103 3248222580 \
    3835390401 4022224774 264347078 604807628 770255983 1249150122 1555081692 1996064986 \
    2554220882 2821834349 2952996808 3210313671 3336571891 3584528711 113926993 338241895 \
    666307205 773529912 1294757372 1396182291 1695183700 1986661051 2177026350 2456956037 \
    2730485921 2820302411 3259730800 3345764771 3516065817 3600352804 4094571909 275423344 \
    430227734 506948616 659060556 883997877 958139571 1322822218 1537002063 1747873779 \
    1955562222 2024104815 2227730452 2361852424 2428436474 2756734187 3204031479 3329325298
  do
    eval "SHAK_${_sk_i}=\$_sk_v"
    _sk_i=$((_sk_i + 1))
  done
}

sha256_bytes_sh() {
  # Hashes SHAB_0..SHAB_{n-1} ($1 = n) -> RET=64-char hex, SHAD_0..SHAD_31=raw digest bytes
  sha256_init_k
  _sh_orig=$1
  _sh_n=$1
  eval "SHAB_${_sh_n}=128"
  _sh_n=$((_sh_n + 1))
  while [ $((_sh_n % 64)) -ne 56 ]; do
    eval "SHAB_${_sh_n}=0"
    _sh_n=$((_sh_n + 1))
  done
  _sh_bits=$((_sh_orig * 8))
  _sh_bhi=$(( (_sh_bits >> 32) & 4294967295 ))
  _sh_blo=$(( _sh_bits & 4294967295 ))
  eval "SHAB_${_sh_n}=$(((_sh_bhi >> 24) & 255))"; _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$(((_sh_bhi >> 16) & 255))"; _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$(((_sh_bhi >> 8) & 255))";  _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$((_sh_bhi & 255))";         _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$(((_sh_blo >> 24) & 255))"; _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$(((_sh_blo >> 16) & 255))"; _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$(((_sh_blo >> 8) & 255))";  _sh_n=$((_sh_n + 1))
  eval "SHAB_${_sh_n}=$((_sh_blo & 255))";         _sh_n=$((_sh_n + 1))

  _sh_h0=1779033703 _sh_h1=3144134277 _sh_h2=1013904242 _sh_h3=2773480762
  _sh_h4=1359893119 _sh_h5=2600822924 _sh_h6=528734635  _sh_h7=1541459225

  _sh_off=0
  while [ "$_sh_off" -lt "$_sh_n" ]; do
    _sh_t=0
    while [ "$_sh_t" -lt 16 ]; do
      _sh_p=$((_sh_off + _sh_t * 4))
      eval "_sh_w=$(( (SHAB_${_sh_p} << 24) | (SHAB_$((_sh_p+1)) << 16) | (SHAB_$((_sh_p+2)) << 8) | SHAB_$((_sh_p+3)) ))"
      eval "SHAW_${_sh_t}=\$_sh_w"
      _sh_t=$((_sh_t + 1))
    done
    while [ "$_sh_t" -lt 64 ]; do
      eval "_sh_w15=\$SHAW_$((_sh_t - 15)); _sh_w2=\$SHAW_$((_sh_t - 2)); _sh_w16=\$SHAW_$((_sh_t - 16)); _sh_w7=\$SHAW_$((_sh_t - 7))"
      _sh_s0=$(( (((_sh_w15 >> 7) | ((_sh_w15 << 25) & 4294967295)) ^ ((_sh_w15 >> 18) | ((_sh_w15 << 14) & 4294967295)) ^ (_sh_w15 >> 3)) & 4294967295 ))
      _sh_s1=$(( (((_sh_w2 >> 17) | ((_sh_w2 << 15) & 4294967295)) ^ ((_sh_w2 >> 19) | ((_sh_w2 << 13) & 4294967295)) ^ (_sh_w2 >> 10)) & 4294967295 ))
      eval "SHAW_${_sh_t}=$(( (_sh_w16 + _sh_s0 + _sh_w7 + _sh_s1) & 4294967295 ))"
      _sh_t=$((_sh_t + 1))
    done
    _sh_a=$_sh_h0 _sh_b=$_sh_h1 _sh_c=$_sh_h2 _sh_d=$_sh_h3
    _sh_e=$_sh_h4 _sh_f=$_sh_h5 _sh_g=$_sh_h6 _sh_h=$_sh_h7
    _sh_t=0
    while [ "$_sh_t" -lt 64 ]; do
      eval "_sh_kt=\$SHAK_${_sh_t}; _sh_wt=\$SHAW_${_sh_t}"
      _sh_S1=$(( (((_sh_e >> 6) | ((_sh_e << 26) & 4294967295)) ^ ((_sh_e >> 11) | ((_sh_e << 21) & 4294967295)) ^ ((_sh_e >> 25) | ((_sh_e << 7) & 4294967295))) & 4294967295 ))
      _sh_ch=$(( ((_sh_e & _sh_f) ^ ((~_sh_e & 4294967295) & _sh_g)) & 4294967295 ))
      _sh_t1=$(( (_sh_h + _sh_S1 + _sh_ch + _sh_kt + _sh_wt) & 4294967295 ))
      _sh_S0=$(( (((_sh_a >> 2) | ((_sh_a << 30) & 4294967295)) ^ ((_sh_a >> 13) | ((_sh_a << 19) & 4294967295)) ^ ((_sh_a >> 22) | ((_sh_a << 10) & 4294967295))) & 4294967295 ))
      _sh_maj=$(( ((_sh_a & _sh_b) ^ (_sh_a & _sh_c) ^ (_sh_b & _sh_c)) & 4294967295 ))
      _sh_t2=$(( (_sh_S0 + _sh_maj) & 4294967295 ))
      _sh_h=$_sh_g _sh_g=$_sh_f _sh_f=$_sh_e
      _sh_e=$(( (_sh_d + _sh_t1) & 4294967295 ))
      _sh_d=$_sh_c _sh_c=$_sh_b _sh_b=$_sh_a
      _sh_a=$(( (_sh_t1 + _sh_t2) & 4294967295 ))
      _sh_t=$((_sh_t + 1))
    done
    _sh_h0=$(( (_sh_h0 + _sh_a) & 4294967295 ))
    _sh_h1=$(( (_sh_h1 + _sh_b) & 4294967295 ))
    _sh_h2=$(( (_sh_h2 + _sh_c) & 4294967295 ))
    _sh_h3=$(( (_sh_h3 + _sh_d) & 4294967295 ))
    _sh_h4=$(( (_sh_h4 + _sh_e) & 4294967295 ))
    _sh_h5=$(( (_sh_h5 + _sh_f) & 4294967295 ))
    _sh_h6=$(( (_sh_h6 + _sh_g) & 4294967295 ))
    _sh_h7=$(( (_sh_h7 + _sh_h) & 4294967295 ))
    _sh_off=$((_sh_off + 64))
  done

  _sh_di=0
  _sh_hex=""
  for _sh_hw in $_sh_h0 $_sh_h1 $_sh_h2 $_sh_h3 $_sh_h4 $_sh_h5 $_sh_h6 $_sh_h7; do
    eval "SHAD_${_sh_di}=$(((_sh_hw >> 24) & 255))"; _sh_di=$((_sh_di + 1))
    eval "SHAD_${_sh_di}=$(((_sh_hw >> 16) & 255))"; _sh_di=$((_sh_di + 1))
    eval "SHAD_${_sh_di}=$(((_sh_hw >> 8) & 255))";  _sh_di=$((_sh_di + 1))
    eval "SHAD_${_sh_di}=$((_sh_hw & 255))";         _sh_di=$((_sh_di + 1))
    u32_to_hex8_sh "$_sh_hw"
    _sh_hex="${_sh_hex}${RET}"
  done
  RET=$_sh_hex
}

sha256_str_pure_sh() {
  _ss_rem=$1
  _ss_n=0
  while [ -n "$_ss_rem" ]; do
    _ss_r=${_ss_rem#?}
    _ss_c=${_ss_rem%"$_ss_r"}
    ord_byte_sh "$_ss_c"
    eval "SHAB_${_ss_n}=\$RET"
    _ss_n=$((_ss_n + 1))
    _ss_rem=$_ss_r
  done
  sha256_bytes_sh "$_ss_n"
}

hmac_arr_sh() {
  # hmac_arr_sh <hash_bytes_fn> <dig_len> <key_len in SHAB> <msg_len in HMB> -> RET=hex
  _hm_fn=$1; _hm_dl=$2; _hm_kn=$3; _hm_mn=$4
  if [ "$_hm_kn" -gt 64 ]; then
    "$_hm_fn" "$_hm_kn"
    _hm_i=0
    while [ "$_hm_i" -lt "$_hm_dl" ]; do
      eval "HMK_${_hm_i}=\$SHAD_${_hm_i}"
      _hm_i=$((_hm_i + 1))
    done
    while [ "$_hm_i" -lt 64 ]; do eval "HMK_${_hm_i}=0"; _hm_i=$((_hm_i + 1)); done
  else
    _hm_i=0
    while [ "$_hm_i" -lt "$_hm_kn" ]; do
      eval "HMK_${_hm_i}=\$SHAB_${_hm_i}"
      _hm_i=$((_hm_i + 1))
    done
    while [ "$_hm_i" -lt 64 ]; do eval "HMK_${_hm_i}=0"; _hm_i=$((_hm_i + 1)); done
  fi
  _hm_i=0
  while [ "$_hm_i" -lt 64 ]; do
    eval "SHAB_${_hm_i}=$((HMK_${_hm_i} ^ 54))"
    _hm_i=$((_hm_i + 1))
  done
  _hm_i=0
  while [ "$_hm_i" -lt "$_hm_mn" ]; do
    eval "SHAB_$((64 + _hm_i))=\$HMB_${_hm_i}"
    _hm_i=$((_hm_i + 1))
  done
  "$_hm_fn" $((64 + _hm_mn))
  _hm_i=0
  while [ "$_hm_i" -lt 64 ]; do
    eval "SHAB_${_hm_i}=$((HMK_${_hm_i} ^ 92))"
    _hm_i=$((_hm_i + 1))
  done
  _hm_i=0
  while [ "$_hm_i" -lt "$_hm_dl" ]; do
    eval "SHAB_$((64 + _hm_i))=\$SHAD_${_hm_i}"
    _hm_i=$((_hm_i + 1))
  done
  "$_hm_fn" $((64 + _hm_dl))
}

hmac_pure_sh() {
  # hmac_pure_sh <hash_bytes_fn> <dig_len> <key_str> <msg_str> -> RET=hex
  _hm_fn=$1; _hm_dl=$2; _hm_krem=$3; _hm_mrem=$4
  _hm_kn=0
  while [ -n "$_hm_krem" ]; do
    _hm_kr=${_hm_krem#?}; _hm_kc=${_hm_krem%"$_hm_kr"}; _hm_krem=$_hm_kr
    ord_byte_sh "$_hm_kc"; eval "SHAB_${_hm_kn}=\$RET"; _hm_kn=$((_hm_kn + 1))
  done
  _hm_mn=0
  while [ -n "$_hm_mrem" ]; do
    _hm_mr=${_hm_mrem#?}; _hm_mc=${_hm_mrem%"$_hm_mr"}; _hm_mrem=$_hm_mr
    ord_byte_sh "$_hm_mc"; eval "HMB_${_hm_mn}=\$RET"; _hm_mn=$((_hm_mn + 1))
  done
  hmac_arr_sh "$_hm_fn" "$_hm_dl" "$_hm_kn" "$_hm_mn"
}

hmac_sha256_pure_sh() { hmac_pure_sh sha256_bytes_sh 32 "$1" "$2"; }

# ---- URL Helpers ----
url_encode_sh() {
  _ue_rem=$1
  _ue_out=""
  while [ -n "$_ue_rem" ]; do
    _ue_r=${_ue_rem#?}
    _ue_c=${_ue_rem%"$_ue_r"}
    _ue_rem=$_ue_r
    case $_ue_c in
    [A-Za-z0-9._~-])
      _ue_out="${_ue_out}${_ue_c}"
      ;;
    *)
      ord_byte_sh "$_ue_c"
      byte_to_HEX2_sh "$RET"
      _ue_out="${_ue_out}%${RET}"
      ;;
    esac
  done
  RET=$_ue_out
}

url_query_parse_sh() {
  # url_query_parse_sh <qs> <caller> -> RET = map
  mkm; _uqp_m=$RET; _uqp_r=$1; _uqp_c=$2
  while [ -n "$_uqp_r" ]; do
    case $_uqp_r in
    *'&'*) _uqp_seg=${_uqp_r%%'&'*}; _uqp_r=${_uqp_r#*'&'} ;;
    *)     _uqp_seg=$_uqp_r; _uqp_r="" ;;
    esac
    [ -z "$_uqp_seg" ] && continue
    case $_uqp_seg in
    *'='*) _uqp_pk=${_uqp_seg%%'='*}; _uqp_pv=${_uqp_seg#*'='} ;;
    *)     _uqp_pk=$_uqp_seg; _uqp_pv="" ;;
    esac
    url_decode_sh "$_uqp_pk" 1 "$_uqp_c" || return 1; _uqp_dk=$RET
    url_decode_sh "$_uqp_pv" 1 "$_uqp_c" || return 1; _uqp_dv=$RET
    mputs "$_uqp_m" "$_uqp_dk" "$_uqp_dv"
  done
  RET=$_uqp_m; return 0
}

url_decode_sh() {
  # url_decode_sh <str> <plus_as_space: 0|1> <err_prefix> -> RET
  _ud_rem=$1
  _ud_plus=$2
  _ud_epfx=$3
  _ud_out=""
  while [ -n "$_ud_rem" ]; do
    _ud_r=${_ud_rem#?}
    _ud_c=${_ud_rem%"$_ud_r"}
    _ud_rem=$_ud_r
    if [ "$_ud_plus" -eq 1 ] && [ "$_ud_c" = "+" ]; then
      _ud_out="${_ud_out} "
    elif [ "$_ud_c" = "%" ]; then
      if [ "${#_ud_rem}" -lt 2 ]; then
        rerr "${_ud_epfx}: truncated percent-escape"
        return 1
      fi
      _ud_r1=${_ud_rem#?}; _ud_h1=${_ud_rem%"$_ud_r1"}
      _ud_r2=${_ud_r1#?}; _ud_h2=${_ud_r1%"$_ud_r2"}
      _ud_rem=$_ud_r2
      hex_nib_val_sh "$_ud_h1" || { rerr "${_ud_epfx}: invalid hex escape"; return 1; }
      _ud_hi=$RET
      hex_nib_val_sh "$_ud_h2" || { rerr "${_ud_epfx}: invalid hex escape"; return 1; }
      _ud_bv=$(( (_ud_hi << 4) | RET ))
      if [ "$_ud_bv" -eq 0 ]; then
        rerr "${_ud_epfx}: NUL byte (%00) not allowed in str"
        return 1
      fi
      byte_to_oct3_sh "$_ud_bv"
      _ud_ch=$(printf "${RET}x")
      _ud_out="${_ud_out}${_ud_ch%x}"
    else
      _ud_out="${_ud_out}${_ud_c}"
    fi
  done
  RET=$_ud_out
  return 0
}

# ---- Path Helpers (ext, stem, norm) ----
path_basename_only_sh() {
  _pb_p=$1
  while [ "${#_pb_p}" -gt 1 ]; do
    case $_pb_p in
    */) _pb_p=${_pb_p%/} ;;
    *) break ;;
    esac
  done
  if [ "$_pb_p" = "/" ]; then RET=""; return 0; fi
  case $_pb_p in
  */*) RET=${_pb_p##*/} ;;
  *)   RET=$_pb_p ;;
  esac
}

path_norm_sh() {
  _pn_raw=$1
  if [ -z "$_pn_raw" ]; then RET="."; return 0; fi
  _pn_drv=""
  case $_pn_raw in
  [A-Za-z]:/*|[A-Za-z]:\\*)
    _pn_abs=1
    _pn_rest=${_pn_raw#??}
    _pn_drv=${_pn_raw%"$_pn_rest"}
    _pn_rem=""
    while :; do
      case $_pn_rest in
      *\\*)
        _pn_rem="${_pn_rem}${_pn_rest%%\\*}/"
        _pn_rest=${_pn_rest#*\\}
        ;;
      *)
        _pn_rem="${_pn_rem}${_pn_rest}"
        break
        ;;
      esac
    done
    ;;
  /*) _pn_abs=1; _pn_rem=$_pn_raw ;;
  *)  _pn_abs=0; _pn_rem=$_pn_raw ;;
  esac
  _pn_sn=0
  while [ -n "$_pn_rem" ]; do
    case $_pn_rem in
    /*) _pn_rem=${_pn_rem#/}; continue ;;
    esac
    case $_pn_rem in
    */*) _pn_seg=${_pn_rem%%/*}; _pn_rem=${_pn_rem#*/} ;;
    *)   _pn_seg=$_pn_rem; _pn_rem="" ;;
    esac
    if [ "$_pn_seg" = "." ] || [ -z "$_pn_seg" ]; then
      continue
    elif [ "$_pn_seg" = ".." ]; then
      if [ "$_pn_sn" -gt 0 ]; then
        eval "_pn_top=\$PNS_$((_pn_sn - 1))"
        if [ "$_pn_top" != ".." ]; then
          _pn_sn=$((_pn_sn - 1))
        elif [ "$_pn_abs" -eq 0 ]; then
          eval "PNS_${_pn_sn}='..'"
          _pn_sn=$((_pn_sn + 1))
        fi
      elif [ "$_pn_abs" -eq 0 ]; then
        eval "PNS_${_pn_sn}='..'"
        _pn_sn=$((_pn_sn + 1))
      fi
    else
      eval "PNS_${_pn_sn}=\$_pn_seg"
      _pn_sn=$((_pn_sn + 1))
    fi
  done
  if [ "$_pn_sn" -eq 0 ]; then
    if [ -n "$_pn_drv" ]; then RET="${_pn_drv}/"
    elif [ "$_pn_abs" -eq 1 ]; then RET="/"
    else RET="."
    fi
    return 0
  fi
  if [ -n "$_pn_drv" ]; then _pn_out="${_pn_drv}/"
  elif [ "$_pn_abs" -eq 1 ]; then _pn_out="/"
  else _pn_out=""
  fi
  _pn_i=0
  while [ "$_pn_i" -lt "$_pn_sn" ]; do
    eval "_pn_seg=\$PNS_${_pn_i}"
    if [ "$_pn_i" -gt 0 ]; then _pn_out="${_pn_out}/${_pn_seg}"; else _pn_out="${_pn_out}${_pn_seg}"; fi
    _pn_i=$((_pn_i + 1))
  done
  RET=$_pn_out
}

# ---- CSV Parser / Encoder (RFC 4180) ----
csv_parse_sh() {
  # csv_parse_sh <text> <delim_char> -> RET=list_of_list_of_str
  _cp_s=$1
  _cp_dl=$2
  mkl; _cp_rows=$RET
  if [ -z "$_cp_s" ]; then RET=$_cp_rows; return 0; fi
  while [ -n "$_cp_s" ]; do
    mkl; _cp_row=$RET
    while :; do
      case $_cp_s in
      '"'*)
        _cp_s=${_cp_s#?}
        _cp_fld=""
        _cp_closed=0
        while [ -n "$_cp_s" ]; do
          _cp_ch=${_cp_s%%\"*}
          if [ -n "$_cp_ch" ]; then
            _cp_fld="${_cp_fld}${_cp_ch}"
            _cp_s=${_cp_s#"$_cp_ch"}
          fi
          [ -z "$_cp_s" ] && break
          _cp_s=${_cp_s#?}
          case $_cp_s in
          '"'*)
            _cp_fld="${_cp_fld}\""
            _cp_s=${_cp_s#?}
            ;;
          *)
            _cp_closed=1
            break
            ;;
          esac
        done
        if [ "$_cp_closed" -eq 0 ]; then
          rerr "csv/parse: unterminated quoted field"
          return 1
        fi
        lpushs "$_cp_row" "$_cp_fld"
        if [ -z "$_cp_s" ]; then
          break
        elif [ "${_cp_s%"${_cp_s#?}"}" = "$_cp_dl" ]; then
          _cp_s=${_cp_s#?}
          if [ -z "$_cp_s" ]; then
            lpushs "$_cp_row" ""
            break
          fi
          continue
        else
          case $_cp_s in
          "${CR}${NL}"*) _cp_s=${_cp_s#??}; break ;;
          "${NL}"*)      _cp_s=${_cp_s#?}; break ;;
          "${CR}"*)      _cp_s=${_cp_s#?}; break ;;
          *)
            rerr "csv/parse: unexpected character after closing quote"
            return 1
            ;;
          esac
        fi
        ;;
      *)
        # Unquoted field: read until delim, \n, or \r
        _cp_fld=""
        _cp_end=0
        while [ -n "$_cp_s" ]; do
          _cp_r=${_cp_s#?}
          _cp_c=${_cp_s%"$_cp_r"}
          if [ "$_cp_c" = "$_cp_dl" ]; then
            _cp_s=$_cp_r
            _cp_end=1
            break
          elif [ "$_cp_c" = "$NL" ]; then
            _cp_s=$_cp_r
            _cp_end=2
            break
          elif [ "$_cp_c" = "$CR" ]; then
            _cp_s=$_cp_r
            case $_cp_s in
            "${NL}"*) _cp_s=${_cp_s#?} ;;
            esac
            _cp_end=2
            break
          elif [ "$_cp_c" = '"' ]; then
            rerr "csv/parse: bare quote in unquoted field"
            return 1
          else
            _cp_fld="${_cp_fld}${_cp_c}"
            _cp_s=$_cp_r
          fi
        done
        lpushs "$_cp_row" "$_cp_fld"
        if [ "$_cp_end" -eq 1 ]; then
          if [ -z "$_cp_s" ]; then
            lpushs "$_cp_row" ""
            break
          fi
          continue
        fi
        break
        ;;
      esac
    done
    lpush "$_cp_rows" "$_cp_row"
  done
  RET=$_cp_rows
  return 0
}

# ---- INI Parser ----
ini_trim_st_sh() {
  # Trim leading/trailing ASCII space and tab only
  _it_s=$1
  _it_s=${_it_s#"${_it_s%%[! $TAB]*}"}
  _it_s=${_it_s%"${_it_s##*[! $TAB]}"}
  RET=$_it_s
}

ini_parse_sh() {
  _ip_rem=$1
  mkm; _ip_root=$RET
  _ip_sec=""
  _ip_has_sec=0
  _ip_cur=""
  _ip_lno=0
  while [ -n "$_ip_rem" ]; do
    _ip_lno=$((_ip_lno + 1))
    case $_ip_rem in
    *"$NL"*) _ip_ln=${_ip_rem%%"$NL"*}; _ip_rem=${_ip_rem#*"$NL"} ;;
    *)       _ip_ln=$_ip_rem; _ip_rem="" ;;
    esac
    _ip_ln=${_ip_ln%"$CR"}
    ini_trim_st_sh "$_ip_ln"; _ip_ln=$RET
    if [ -z "$_ip_ln" ]; then continue; fi
    case $_ip_ln in
    '#'*|';'*) continue ;;
    '['*)
      case $_ip_ln in
      *']')
        _ip_sec=${_ip_ln#\[}
        _ip_sec=${_ip_sec%\]}
        ini_trim_st_sh "$_ip_sec"; _ip_sec=$RET
        if mget "$_ip_root" "$_ip_sec"; then
          _ip_cur=$RET
        else
          mkm; _ip_cur=$RET
          mput "$_ip_root" "$_ip_sec" "$_ip_cur"
        fi
        _ip_has_sec=1
        ;;
      *)
        rerr "ini/parse (line $_ip_lno): unclosed section header"
        return 1
        ;;
      esac
      ;;
    *'='*)
      _ip_k=${_ip_ln%%=*}
      _ip_v=${_ip_ln#*=}
      ini_trim_st_sh "$_ip_k"; _ip_k=$RET
      ini_trim_st_sh "$_ip_v"; _ip_v=$RET
      if [ -z "$_ip_k" ]; then
        rerr "ini/parse (line $_ip_lno): empty key"
        return 1
      fi
      if [ "${#_ip_v}" -ge 2 ]; then
        case $_ip_v in
        '"'*'"') _ip_v=${_ip_v#\"}; _ip_v=${_ip_v%\"} ;;
        "'"*"'") _ip_v=${_ip_v#\'}; _ip_v=${_ip_v%\'} ;;
        esac
      fi
      if [ "$_ip_has_sec" -eq 0 ]; then
        if mget "$_ip_root" ""; then
          _ip_cur=$RET
        else
          mkm; _ip_cur=$RET
          mput "$_ip_root" "" "$_ip_cur"
        fi
        _ip_has_sec=1
      fi
      mputs "$_ip_cur" "$_ip_k" "$_ip_v"
      ;;
    *)
      rerr "ini/parse (line $_ip_lno): expected key=value or [section]"
      return 1
      ;;
    esac
  done
  RET=$_ip_root
  return 0
}

# ---- LCS Line Diff ----
split_lines_arr_sh() {
  # split_lines_arr_sh <str> <prefix> -> RET=count (populates ${prefix}_0..${prefix}_{n-1})
  _sl_rem=$1
  _sl_pfx=$2
  _sl_cnt=0
  while [ -n "$_sl_rem" ]; do
    case $_sl_rem in
    *"$NL"*) _sl_ln=${_sl_rem%%"$NL"*}; _sl_rem=${_sl_rem#*"$NL"} ;;
    *)       _sl_ln=$_sl_rem; _sl_rem="" ;;
    esac
    _sl_ln=${_sl_ln%"$CR"}
    eval "${_sl_pfx}_${_sl_cnt}=\$_sl_ln"
    _sl_cnt=$((_sl_cnt + 1))
  done
  RET=$_sl_cnt
}

diff_lines_sh() {
  split_lines_arr_sh "$1" "DFA"; _df_m=$RET
  split_lines_arr_sh "$2" "DFB"; _df_n=$RET
  if [ $((_df_m * _df_n)) -gt 250000 ]; then
    rerr "diff/lines: input too large (max 250000 line pairs)"
    return 1
  fi
  _df_j=0
  while [ "$_df_j" -le "$_df_n" ]; do
    eval "DFDP_${_df_m}_${_df_j}=0"
    _df_j=$((_df_j + 1))
  done
  _df_i=$((_df_m - 1))
  while [ "$_df_i" -ge 0 ]; do
    eval "DFDP_${_df_i}_${_df_n}=0"
    eval "_df_la=\$DFA_${_df_i}"
    _df_i1=$((_df_i + 1))
    _df_j=$((_df_n - 1))
    while [ "$_df_j" -ge 0 ]; do
      eval "_df_lb=\$DFB_${_df_j}"
      _df_j1=$((_df_j + 1))
      if [ "$_df_la" = "$_df_lb" ]; then
        eval "DFDP_${_df_i}_${_df_j}=\$((DFDP_${_df_i1}_${_df_j1} + 1))"
      else
        eval "_df_d1=\$DFDP_${_df_i1}_${_df_j}; _df_d2=\$DFDP_${_df_i}_${_df_j1}"
        if [ "$_df_d1" -ge "$_df_d2" ]; then
          eval "DFDP_${_df_i}_${_df_j}=\$_df_d1"
        else
          eval "DFDP_${_df_i}_${_df_j}=\$_df_d2"
        fi
      fi
      _df_j=$((_df_j - 1))
    done
    _df_i=$((_df_i - 1))
  done
  mkl; _df_out=$RET
  _df_i=0; _df_j=0
  while [ "$_df_i" -lt "$_df_m" ] || [ "$_df_j" -lt "$_df_n" ]; do
    if [ "$_df_i" -lt "$_df_m" ] && [ "$_df_j" -lt "$_df_n" ]; then
      eval "_df_la=\$DFA_${_df_i}; _df_lb=\$DFB_${_df_j}"
      if [ "$_df_la" = "$_df_lb" ]; then
        mkm; _df_e=$RET
        mputs "$_df_e" "op" "eq"
        mputs "$_df_e" "line" "$_df_la"
        lpush "$_df_out" "$_df_e"
        _df_i=$((_df_i + 1)); _df_j=$((_df_j + 1))
        continue
      fi
    fi
    _df_take_a=0
    if [ "$_df_i" -lt "$_df_m" ]; then
      if [ "$_df_j" -ge "$_df_n" ]; then
        _df_take_a=1
      else
        eval "_df_d1=\$DFDP_$((_df_i + 1))_${_df_j}; _df_d2=\$DFDP_${_df_i}_$((_df_j + 1))"
        [ "$_df_d1" -ge "$_df_d2" ] && _df_take_a=1
      fi
    fi
    if [ "$_df_take_a" -eq 1 ]; then
      eval "_df_la=\$DFA_${_df_i}"
      mkm; _df_e=$RET
      mputs "$_df_e" "op" "del"
      mputs "$_df_e" "line" "$_df_la"
      lpush "$_df_out" "$_df_e"
      _df_i=$((_df_i + 1))
    else
      eval "_df_lb=\$DFB_${_df_j}"
      mkm; _df_e=$RET
      mputs "$_df_e" "op" "ins"
      mputs "$_df_e" "line" "$_df_lb"
      lpush "$_df_out" "$_df_e"
      _df_j=$((_df_j + 1))
    fi
  done
  RET=$_df_out
  return 0
}

b64_read_byte_list_sh() {
  # b64_read_byte_list_sh <fn_name> <list_vid> [arr_prefix] -> fills ${pfx}_0..{n-1}, sets RET=n
  req_t "$1" "$2" "L" || return 1
  _b64_pfx=${3:-B64B}
  llen _b64_ln "$2"; _b64_i=0
  while [ "$_b64_i" -lt "$_b64_ln" ]; do
    lget _b64_el "$2" "$_b64_i"
    req_byte "$1" "$_b64_el" || return 1
    _b64_b=$RET
    eval "${_b64_pfx}_${_b64_i}=\$_b64_b"
    _b64_i=$((_b64_i + 1))
  done
  RET=$_b64_ln; return 0
}

b64_arr_to_list_sh() {
  mkl; _b64_out=$RET; _b64_i=0
  while [ "$_b64_i" -lt "$B64D_N" ]; do
    eval "_b64_b=\$B64D_${_b64_i}"
    lpushi "$_b64_out" "$_b64_b"
    _b64_i=$((_b64_i + 1))
  done
  RET=$_b64_out
}

# ---- Builtin Dispatcher (Batch 2) ----
call_builtin_codecs() {
  # call_builtin_codecs <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Binary-safe FS I/O ----
  fs/write-bytes)
    ac 2 2 || return 1
    req_cap "fs-write" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" L || return 1
    eval "_fb_p=\$VV_$_v1; _fb_ln=\$VL_$_v2"
    if [ -z "$_fb_p" ]; then rerr "fs/write-bytes: empty path"; return 1; fi
    req_fsr "$_fb_p" 1 || return 1
    # Validate ALL bytes before opening/truncating the file
    _fb_i=0
    while [ "$_fb_i" -lt "$_fb_ln" ]; do
      lget _fb_el "$_v2" "$_fb_i"
      rt "$_fb_el" I || return 1
      vget _fb_b "$_fb_el"
      if [ "$_fb_b" -lt 0 ] || [ "$_fb_b" -gt 255 ]; then
        rerr "fs/write-bytes: byte value out of range (0..255)"
        return 1
      fi
      _fb_i=$((_fb_i + 1))
    done
    if ! (
      : > "$_fb_p" || exit 1
      _fb_i=0
      _fb_fmt=""
      while [ "$_fb_i" -lt "$_fb_ln" ]; do
        lget _fb_el "$_v2" "$_fb_i"
        vget _fb_b "$_fb_el"
        byte_to_oct3_sh "$_fb_b"
        _fb_fmt="${_fb_fmt}${RET}"
        _fb_i=$((_fb_i + 1))
        if [ $((_fb_i % 256)) -eq 0 ] || [ "$_fb_i" -eq "$_fb_ln" ]; then
          printf "$_fb_fmt" >> "$_fb_p" || exit 1
          _fb_fmt=""
        fi
      done
    ) 2>/dev/null; then
      rerr "fs/write-bytes: cannot write '$_fb_p'"
      return 1
    fi
    RET=$V_TRUE; return 0
    ;;
  fs/read-bytes)
    ac 1 3 || return 1
    req_cap "fs-read" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _fb_p "$_v1"
    _fb_off=0; _fb_has_max=0; _fb_max=0
    if [ "$_ac" -ge 2 ]; then
      lget _v2 "$_al" 1
      req_t "fs/read-bytes offset" "$_v2" "I" || return 1
      vget _fb_off "$_v2"
      if [ "$_fb_off" -lt 0 ]; then rerr "fs/read-bytes: offset must be >= 0"; return 1; fi
    fi
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2
      req_t "fs/read-bytes max-len" "$_v3" "I" || return 1
      vget _fb_max "$_v3"
      if [ "$_fb_max" -lt 0 ]; then rerr "fs/read-bytes: max-len must be >= 0"; return 1; fi
      _fb_has_max=1
    fi
    req_fsr "$_fb_p" 1 || return 1
    if [ -z "$_fb_p" ] || [ ! -r "$_fb_p" ] || [ -d "$_fb_p" ]; then
      rerr "fs/read-bytes: cannot read '$_fb_p'"
      return 1
    fi
    if [ "$_fb_has_max" -eq 1 ] && [ "$_fb_max" -eq 0 ]; then
      mkl; return 0
    fi
    if ! command -v od >/dev/null 2>&1; then
      rerr "fs/read-bytes: requires 'od' utility in sh runtime"
      return 1
    fi
    if [ "$_fb_has_max" -eq 1 ] && [ "$_fb_off" -gt 0 ]; then
      _fb_raw=$(od -An -v -tu1 -j "$_fb_off" -N "$_fb_max" < "$_fb_p" 2>/dev/null)
    elif [ "$_fb_has_max" -eq 1 ]; then
      _fb_raw=$(od -An -v -tu1 -N "$_fb_max" < "$_fb_p" 2>/dev/null)
    elif [ "$_fb_off" -gt 0 ]; then
      _fb_raw=$(od -An -v -tu1 -j "$_fb_off" < "$_fb_p" 2>/dev/null)
    else
      _fb_raw=$(od -An -v -tu1 < "$_fb_p" 2>/dev/null)
    fi
    if [ $? -ne 0 ]; then
      # od -j returns non-zero on some platforms when offset > file size; treat readable file at EOF as empty
      if [ "$_fb_off" -gt 0 ] && [ -r "$_fb_p" ]; then
        mkl; return 0
      fi
      rerr "fs/read-bytes: cannot read '$_fb_p'"
      return 1
    fi
    mkl; _fb_out=$RET
    for _fb_b in $_fb_raw; do
      mki "$_fb_b"
      lpush "$_fb_out" "$RET"
    done
    RET=$_fb_out; return 0
    ;;

  # ---- Hex Codecs ----
  hex/encode)
    r1 S || return 1
    vget _hx_rem "$_v1"
    _hx_out=""
    while [ -n "$_hx_rem" ]; do
      _hx_r=${_hx_rem#?}
      _hx_c=${_hx_rem%"$_hx_r"}
      ord_byte_sh "$_hx_c"
      byte_to_hex2_sh "$RET"
      _hx_out="${_hx_out}${RET}"
      _hx_rem=$_hx_r
    done
    mks "$_hx_out"; return 0
    ;;
  hex/decode)
    r1 S || return 1
    vget _hx_rem "$_v1"
    if [ $((${#_hx_rem} % 2)) -ne 0 ]; then
      rerr "hex/decode: odd-length hex string"; return 1
    fi
    _hx_fmt=""
    _hx_out=""
    _hx_cnt=0
    while [ -n "$_hx_rem" ]; do
      _hx_r1=${_hx_rem#?}; _hx_c1=${_hx_rem%"$_hx_r1"}
      _hx_r2=${_hx_r1#?}; _hx_c2=${_hx_r1%"$_hx_r2"}
      _hx_rem=$_hx_r2
      hex_nib_val_sh "$_hx_c1" || { rerr "hex/decode: invalid hex character"; return 1; }
      _hx_hi=$RET
      hex_nib_val_sh "$_hx_c2" || { rerr "hex/decode: invalid hex character"; return 1; }
      _hx_bv=$(( (_hx_hi << 4) | RET ))
      if [ "$_hx_bv" -eq 0 ]; then
        rerr "hex/decode: NUL byte (00) not allowed in str; use hex/decode-bytes"; return 1
      fi
      byte_to_oct3_sh "$_hx_bv"
      _hx_fmt="${_hx_fmt}${RET}"
      _hx_cnt=$((_hx_cnt + 1))
      if [ $((_hx_cnt % 256)) -eq 0 ] || [ -z "$_hx_rem" ]; then
        _hx_ch=$(printf "${_hx_fmt}x")
        _hx_out="${_hx_out}${_hx_ch%x}"
        _hx_fmt=""
      fi
    done
    mks "$_hx_out"; return 0
    ;;
  hex/encode-bytes)
    r1 L || return 1
    llen _hx_ln "$_v1"; _hx_i=0; _hx_out=""
    while [ "$_hx_i" -lt "$_hx_ln" ]; do
      lget _hx_el "$_v1" "$_hx_i"
      req_byte "hex/encode-bytes" "$_hx_el" || return 1
      _hx_b=$RET
      byte_to_hex2_sh "$_hx_b"
      _hx_out="${_hx_out}${RET}"
      _hx_i=$((_hx_i + 1))
    done
    mks "$_hx_out"; return 0
    ;;
  hex/decode-bytes)
    r1 S || return 1
    vget _hx_rem "$_v1"
    if [ $((${#_hx_rem} % 2)) -ne 0 ]; then
      rerr "hex/decode-bytes: odd-length hex string"; return 1
    fi
    mkl; _hx_out=$RET
    while [ -n "$_hx_rem" ]; do
      _hx_r1=${_hx_rem#?}; _hx_c1=${_hx_rem%"$_hx_r1"}
      _hx_r2=${_hx_r1#?}; _hx_c2=${_hx_r1%"$_hx_r2"}
      _hx_rem=$_hx_r2
      hex_nib_val_sh "$_hx_c1" || { rerr "hex/decode-bytes: invalid hex character"; return 1; }
      _hx_hi=$RET
      hex_nib_val_sh "$_hx_c2" || { rerr "hex/decode-bytes: invalid hex character"; return 1; }
      mki $(( (_hx_hi << 4) | RET ))
      lpush "$_hx_out" "$RET"
    done
    RET=$_hx_out; return 0
    ;;

  # ---- Base64 Byte Codecs ----
  b64/encode-bytes|b64/url-encode-bytes)
    ac 1 1 || return 1
    req_bcap_sh "base64" || return 1
    get_v1
    b64_read_byte_list_sh "$_bn" "$_v1" || return 1
    b64_encode_arr_sh "$RET"
    [ "$_bn" = "b64/url-encode-bytes" ] && b64_std_to_url_sh "$RET"
    mks "$RET"; return 0
    ;;
  b64/decode-bytes|b64/url-decode-bytes)
    req1_bcap_sh "$_bn" "base64" "S" || return 1
    vget _b64_s "$_v1"
    if [ "$_bn" = "b64/url-decode-bytes" ]; then
      b64_url_to_std_sh "$_b64_s" || { rerr "b64/url-decode-bytes: invalid base64url input"; return 1; }
      _b64_s=$RET
    fi
    b64_decode_to_arr_sh "$_b64_s" || {
      if [ "$_bn" = "b64/url-decode-bytes" ]; then rerr "b64/url-decode-bytes: invalid base64url input"
      else rerr "b64/decode-bytes: invalid base64 input"; fi
      return 1
    }
    b64_arr_to_list_sh; return 0
    ;;

  # ---- Checksums & Pure-Core Crypto ----
  hash/crc32|hash/crc32-bytes)
    if [ "$_bn" = "hash/crc32" ]; then r1 S || return 1; else r1 L || return 1; fi
    _c32_v=4294967295
    if [ "$_bn" = "hash/crc32" ]; then
      vget _c32_rem "$_v1"
      while [ -n "$_c32_rem" ]; do
        _c32_r=${_c32_rem#?}; _c32_c=${_c32_rem%"$_c32_r"}
        ord_byte_sh "$_c32_c"
        _c32_v=$(( (_c32_v ^ RET) & 4294967295 ))
        _c32_b=0
        while [ "$_c32_b" -lt 8 ]; do
          if [ $((_c32_v & 1)) -eq 1 ]; then _c32_v=$(( (_c32_v >> 1) ^ 3988292384 )); else _c32_v=$(( _c32_v >> 1 )); fi
          _c32_b=$((_c32_b + 1))
        done
        _c32_rem=$_c32_r
      done
    else
      llen _c32_n "$_v1"; _c32_i=0
      while [ "$_c32_i" -lt "$_c32_n" ]; do
        lget _c32_el "$_v1" "$_c32_i"
        req_byte "hash/crc32-bytes" "$_c32_el" || return 1
        _c32_bv=$RET
        _c32_v=$(( (_c32_v ^ _c32_bv) & 4294967295 ))
        _c32_b=0
        while [ "$_c32_b" -lt 8 ]; do
          if [ $((_c32_v & 1)) -eq 1 ]; then _c32_v=$(( (_c32_v >> 1) ^ 3988292384 )); else _c32_v=$(( _c32_v >> 1 )); fi
          _c32_b=$((_c32_b + 1))
        done
        _c32_i=$((_c32_i + 1))
      done
    fi
    u32_to_hex8_sh $((_c32_v ^ 4294967295))
    mks "$RET"; return 0
    ;;
  hash/adler32-bytes)
    r1 L || return 1
    llen _a32_n "$_v1"; _a32_a=1; _a32_b=0; _a32_i=0
    while [ "$_a32_i" -lt "$_a32_n" ]; do
      lget _a32_el "$_v1" "$_a32_i"
      req_byte "hash/adler32-bytes" "$_a32_el" || return 1
      _a32_v=$RET
      _a32_a=$(( (_a32_a + _a32_v) % 65521 ))
      _a32_b=$(( (_a32_b + _a32_a) % 65521 ))
      _a32_i=$((_a32_i + 1))
    done
    u32_to_hex8_sh $(( (_a32_b << 16) | _a32_a ))
    mks "$RET"; return 0
    ;;
  bytes/index-of)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" L || return 1
    rt "$_v2" L || return 1
    _bi_st=0
    if [ "$_ac" -eq 3 ]; then
      eval "_v3=\$VL_${_al}_2"
      rt "$_v3" I || return 1
      vget _bi_st "$_v3"
      [ "$_bi_st" -lt 0 ] && _bi_st=0
    fi
    eval "_bi_dn=\$VL_$_v1; _bi_nn=\$VL_$_v2"
    _bi_i=0
    while [ "$_bi_i" -lt "$_bi_dn" ]; do
      lget _bi_el "$_v1" "$_bi_i"; req_byte "bytes/index-of" "$_bi_el" || return 1
      _bi_v=$RET
      eval "_BI_D_${_bi_i}=\$_bi_v"; _bi_i=$((_bi_i + 1))
    done
    _bi_i=0
    while [ "$_bi_i" -lt "$_bi_nn" ]; do
      lget _bi_el "$_v2" "$_bi_i"; req_byte "bytes/index-of" "$_bi_el" || return 1
      _bi_v=$RET
      eval "_BI_N_${_bi_i}=\$_bi_v"; _bi_i=$((_bi_i + 1))
    done
    if [ "$_bi_st" -gt "$_bi_dn" ]; then mki -1; return 0; fi
    if [ "$_bi_nn" -eq 0 ]; then mki "$_bi_st"; return 0; fi
    if [ "$_bi_nn" -gt "$_bi_dn" ]; then mki -1; return 0; fi
    _bi_lim=$((_bi_dn - _bi_nn))
    _bi_i=$_bi_st
    while [ "$_bi_i" -le "$_bi_lim" ]; do
      _bi_j=0; _bi_m=1
      while [ "$_bi_j" -lt "$_bi_nn" ]; do
        eval "_bi_a=\$_BI_D_$((_bi_i + _bi_j)); _bi_b=\$_BI_N_${_bi_j}"
        if [ "$_bi_a" -ne "$_bi_b" ]; then _bi_m=0; break; fi
        _bi_j=$((_bi_j + 1))
      done
      if [ "$_bi_m" -eq 1 ]; then mki "$_bi_i"; return 0; fi
      _bi_i=$((_bi_i + 1))
    done
    mki -1; return 0
    ;;
  bytes/starts-with?|bytes/ends-with?)
    r2 L L || return 1
    eval "_bs_dn=\$VL_$_v1; _bs_nn=\$VL_$_v2"
    _bs_i=0
    while [ "$_bs_i" -lt "$_bs_dn" ]; do
      lget _bs_el "$_v1" "$_bs_i"; req_byte "$_bn" "$_bs_el" || return 1
      _bs_v=$RET; eval "_BS_D_${_bs_i}=\$_bs_v"; _bs_i=$((_bs_i + 1))
    done
    _bs_i=0
    while [ "$_bs_i" -lt "$_bs_nn" ]; do
      lget _bs_el "$_v2" "$_bs_i"; req_byte "$_bn" "$_bs_el" || return 1
      _bs_v=$RET; eval "_BS_N_${_bs_i}=\$_bs_v"; _bs_i=$((_bs_i + 1))
    done
    if [ "$_bs_nn" -gt "$_bs_dn" ]; then RET=$V_FALSE; return 0; fi
    if [ "$_bn" = "bytes/ends-with?" ]; then _bs_off=$((_bs_dn - _bs_nn)); else _bs_off=0; fi
    _bs_i=0
    while [ "$_bs_i" -lt "$_bs_nn" ]; do
      eval "_bs_a=\$_BS_D_$((_bs_off + _bs_i)); _bs_b=\$_BS_N_${_bs_i}"
      if [ "$_bs_a" -ne "$_bs_b" ]; then RET=$V_FALSE; return 0; fi
      _bs_i=$((_bs_i + 1))
    done
    RET=$V_TRUE; return 0
    ;;
  bytes/xor)
    r2 L L || return 1
    eval "_bx_dn=\$VL_$_v1; _bx_kn=\$VL_$_v2"
    if [ "$_bx_kn" -eq 0 ]; then rerr "bytes/xor: key must not be empty"; return 1; fi
    _bx_i=0
    while [ "$_bx_i" -lt "$_bx_kn" ]; do
      lget _bx_el "$_v2" "$_bx_i"
      req_byte "bytes/xor" "$_bx_el" || return 1
      _bx_kv=$RET
      _bx_i=$((_bx_i + 1))
    done
    mkl; _bx_out=$RET; _bx_i=0
    while [ "$_bx_i" -lt "$_bx_dn" ]; do
      lget _bx_el "$_v1" "$_bx_i"
      req_byte "bytes/xor" "$_bx_el" || return 1
      _bx_dv=$RET
      eval "_bx_kel=\$VL_${_v2}_$((_bx_i % _bx_kn))"
      vget _bx_kv "$_bx_kel"
      lpushi "$_bx_out" $((_bx_dv ^ _bx_kv))
      _bx_i=$((_bx_i + 1))
    done
    RET=$_bx_out; return 0
    ;;
  hash/fnv1a)
    r1 S || return 1
    vget _fnv_rem "$_v1"
    _fnv_h=-3750763034362895579
    while [ -n "$_fnv_rem" ]; do
      _fnv_r=${_fnv_rem#?}
      _fnv_c=${_fnv_rem%"$_fnv_r"}
      ord_byte_sh "$_fnv_c"
      _fnv_h=$(( (_fnv_h ^ RET) * 1099511628211 ))
      _fnv_rem=$_fnv_r
    done
    _fnv_lo=$(( _fnv_h & 4294967295 ))
    if [ "$_fnv_h" -ge 0 ]; then
      _fnv_hi=$(( (_fnv_h >> 32) & 4294967295 ))
    else
      _fnv_hi=$(( (((_fnv_h >> 1) & 9223372036854775807) >> 31) & 4294967295 ))
    fi
    u32_to_hex8_sh "$_fnv_hi"; _fnv_sh=$RET
    u32_to_hex8_sh "$_fnv_lo"
    mks "${_fnv_sh}${RET}"; return 0
    ;;
  hash/hmac-sha256)
    ac 2 2 || return 1
    req_bcap_sh "crypto-hash" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _hm_key "$_v1" _hm_msg "$_v2"
    hmac_sha256_pure_sh "$_hm_key" "$_hm_msg"
    mks "$RET"; return 0
    ;;

  # ---- URL Codec & Parser ----
  url/encode)
    r1 S || return 1
    vget _ur_s "$_v1"
    url_encode_sh "$_ur_s"
    mks "$RET"; return 0
    ;;
  url/decode)
    r1 S || return 1
    vget _ur_s "$_v1"
    url_decode_sh "$_ur_s" 0 "url/decode" || return 1
    mks "$RET"; return 0
    ;;
  url/parse)
    r1 S || return 1
    vget _up_rem "$_v1"
    _up_has_frag=0; _up_frag=""
    case $_up_rem in
    *'#'*) _up_frag=${_up_rem#*'#'}; _up_rem=${_up_rem%%'#'*}; _up_has_frag=1 ;;
    esac
    _up_has_q=0; _up_q=""
    case $_up_rem in
    *'?'*) _up_q=${_up_rem#*'?'}; _up_rem=${_up_rem%%'?'*}; _up_has_q=1 ;;
    esac
    _up_has_sch=0; _up_sch=""
    _up_has_ui=0; _up_ui=""
    _up_has_host=0; _up_host=""
    _up_has_port=0; _up_port=0
    _up_path=""
    case $_up_rem in
    *'://'*)
      _up_cand=${_up_rem%%'://'*}
      case $_up_cand in
      [A-Za-z]*)
        case $_up_cand in
        *[!A-Za-z0-9+.-]*) ;;
        *)
          _up_has_sch=1
          str_to_lower "$_up_cand"; _up_sch=$RET
          _up_rem=${_up_rem#*'://'}
          ;;
        esac
        ;;
      esac
      ;;
    esac
    if [ "$_up_has_sch" -eq 1 ]; then
      case $_up_rem in
      */*) _up_auth=${_up_rem%%/*}; _up_path="/${_up_rem#*/}" ;;
      *)   _up_auth=$_up_rem; _up_path="" ;;
      esac
      case $_up_auth in
      *'@'*) _up_ui=${_up_auth%'@'*}; _up_hp=${_up_auth##*'@'}; _up_has_ui=1 ;;
      *)     _up_hp=$_up_auth ;;
      esac
      case $_up_hp in
      '['*)
        case $_up_hp in
        *']'*)
          _up_host=${_up_hp#\[}
          _up_host=${_up_host%%\]*}
          [ -n "$_up_host" ] && _up_has_host=1
          _up_after=${_up_hp#*\]}
          if [ -n "$_up_after" ]; then
            case $_up_after in
            :*)
              _up_ps=${_up_after#:}
              if [ -n "$_up_ps" ]; then
                case $_up_ps in
                *[!0-9]*) rerr "url/parse: invalid port"; return 1 ;;
                esac
                if ! is_int "$_up_ps"; then
                  rerr "url/parse: invalid port"; return 1
                fi
                _up_ps_c=${_up_ps#"${_up_ps%%[!0]*}"}
                [ -z "$_up_ps_c" ] && _up_ps_c=0
                if [ "$_up_ps_c" -gt 65535 ]; then
                  rerr "url/parse: invalid port"; return 1
                fi
                _up_has_port=1; _up_port=$_up_ps_c
              fi
              ;;
            *) rerr "url/parse: invalid authority"; return 1 ;;
            esac
          fi
          ;;
        *) rerr "url/parse: unclosed IPv6 bracket"; return 1 ;;
        esac
        ;;
      *)
        case $_up_hp in
        *:*)
          _up_host=${_up_hp%:*}
          _up_ps=${_up_hp##*:}
          [ -n "$_up_host" ] && _up_has_host=1
          if [ -n "$_up_ps" ]; then
            case $_up_ps in
            *[!0-9]*) rerr "url/parse: invalid port"; return 1 ;;
            esac
            if ! is_int "$_up_ps"; then
              rerr "url/parse: invalid port"; return 1
            fi
            _up_ps_c=${_up_ps#"${_up_ps%%[!0]*}"}
            [ -z "$_up_ps_c" ] && _up_ps_c=0
            if [ "$_up_ps_c" -gt 65535 ]; then
              rerr "url/parse: invalid port"; return 1
            fi
            _up_has_port=1; _up_port=$_up_ps_c
          fi
          ;;
        *)
          if [ -n "$_up_hp" ]; then _up_host=$_up_hp; _up_has_host=1; fi
          ;;
        esac
        ;;
      esac
    else
      _up_path=$_up_rem
    fi
    if [ "$_up_has_q" -eq 1 ] && [ -n "$_up_q" ]; then
      url_query_parse_sh "$_up_q" "url/parse" || return 1; _up_pm=$RET
    else
      mkm; _up_pm=$RET
    fi
    mkm; _up_res=$RET
    if [ "$_up_has_sch" -eq 1 ]; then mputs "$_up_res" "scheme" "$_up_sch"; else mput "$_up_res" "scheme" "$V_NIL"; fi
    if [ "$_up_has_ui" -eq 1 ]; then mputs "$_up_res" "userinfo" "$_up_ui"; else mput "$_up_res" "userinfo" "$V_NIL"; fi
    if [ "$_up_has_host" -eq 1 ]; then mputs "$_up_res" "host" "$_up_host"; else mput "$_up_res" "host" "$V_NIL"; fi
    if [ "$_up_has_port" -eq 1 ]; then mputi "$_up_res" "port" "$_up_port"; else mput "$_up_res" "port" "$V_NIL"; fi
    mputs "$_up_res" "path" "$_up_path"
    if [ "$_up_has_q" -eq 1 ]; then mputs "$_up_res" "query" "$_up_q"; else mput "$_up_res" "query" "$V_NIL"; fi
    if [ "$_up_has_frag" -eq 1 ]; then mputs "$_up_res" "fragment" "$_up_frag"; else mput "$_up_res" "fragment" "$V_NIL"; fi
    mput "$_up_res" "params" "$_up_pm"
    RET=$_up_res; return 0
    ;;
  url/query-parse)
    r1 S || return 1
    vget _qp_s "$_v1"
    case $_qp_s in '?'*) _qp_s=${_qp_s#'?'} ;; esac
    url_query_parse_sh "$_qp_s" "url/query-parse"
    return $?
    ;;
  url/query-encode)
    r1 M || return 1
    eval "_qe_n=\$VM_$_v1"
    # Copy keys and insertion-sort lexicographically for deterministic output
    _qe_i=0
    while [ "$_qe_i" -lt "$_qe_n" ]; do
      eval "QEK_${_qe_i}=\$VMK_${_v1}_${_qe_i}; QEV_${_qe_i}=\$VMV_${_v1}_${_qe_i}"
      _qe_i=$((_qe_i + 1))
    done
    _qe_i=1
    while [ "$_qe_i" -lt "$_qe_n" ]; do
      eval "_qe_kk=\$QEK_${_qe_i}; _qe_kv=\$QEV_${_qe_i}"
      _qe_j=$((_qe_i - 1))
      while [ "$_qe_j" -ge 0 ]; do
        eval "_qe_jk=\$QEK_${_qe_j}"
        str_cmp "$_qe_jk" "$_qe_kk"
        [ "$RET" -le 0 ] && break
        eval "QEK_$((_qe_j + 1))=\$_qe_jk; QEV_$((_qe_j + 1))=\$QEV_${_qe_j}"
        _qe_j=$((_qe_j - 1))
      done
      eval "QEK_$((_qe_j + 1))=\$_qe_kk; QEV_$((_qe_j + 1))=\$_qe_kv"
      _qe_i=$((_qe_i + 1))
    done
    _qe_out=""
    _qe_i=0
    while [ "$_qe_i" -lt "$_qe_n" ]; do
      eval "_qe_kk=\$QEK_${_qe_i}; _qe_kv=\$QEV_${_qe_i}"
      url_encode_sh "$_qe_kk"; _qe_ek=$RET
      v2s "$_qe_kv" 0 || return 1
      _qe_vs=$RET
      url_encode_sh "$_qe_vs"; _qe_ev=$RET
      if [ "$_qe_i" -gt 0 ]; then
        _qe_out="${_qe_out}&${_qe_ek}=${_qe_ev}"
      else
        _qe_out="${_qe_ek}=${_qe_ev}"
      fi
      _qe_i=$((_qe_i + 1))
    done
    mks "$_qe_out"; return 0
    ;;

  # ---- CSV / JSONL / INI ----
  csv/parse)
    ac 1 2 || return 1
    get_v1
    rt "$_v1" S || return 1
    _csv_dl=","
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" S || return 1
      vget _csv_dl "$_v2"
      if [ "${#_csv_dl}" -ne 1 ] || [ "$_csv_dl" = '"' ] || [ "$_csv_dl" = "$NL" ] || [ "$_csv_dl" = "$CR" ]; then
        rerr "csv/parse: delimiter must be a single character (not quote or newline)"; return 1
      fi
    fi
    vget _csv_s "$_v1"
    csv_parse_sh "$_csv_s" "$_csv_dl"
    return $?
    ;;
  csv/encode)
    ac 1 2 || return 1
    get_v1
    rt "$_v1" L || return 1
    _ce_dl=","
    if [ "$_ac" -eq 2 ]; then
      eval "_v2=\$VL_${_al}_1"
      rt "$_v2" S || return 1
      vget _ce_dl "$_v2"
      if [ "${#_ce_dl}" -ne 1 ] || [ "$_ce_dl" = '"' ] || [ "$_ce_dl" = "$NL" ] || [ "$_ce_dl" = "$CR" ]; then
        rerr "csv/encode: delimiter must be a single character (not quote or newline)"; return 1
      fi
    fi
    llen _ce_rn "$_v1"
    _ce_out=""
    _ce_r=0
    while [ "$_ce_r" -lt "$_ce_rn" ]; do
      lget _ce_row "$_v1" "$_ce_r"
      req_t "csv/encode row" "$_ce_row" "L" || return 1
      llen _ce_cn "$_ce_row"
      _ce_line=""
      _ce_c=0
      while [ "$_ce_c" -lt "$_ce_cn" ]; do
        lget _ce_el "$_ce_row" "$_ce_c"
        v2s "$_ce_el" 0 || return 1
        _ce_fs=$RET
        _ce_needq=0
        if [ "$_ce_cn" -eq 1 ] && [ -z "$_ce_fs" ]; then _ce_needq=1; fi
        case $_ce_fs in
        *"$_ce_dl"*|*'"'*|*"$NL"*|*"$CR"*) _ce_needq=1 ;;
        esac
        if [ "$_ce_needq" -eq 1 ]; then
          _ce_q='"'
          _ce_fr=$_ce_fs
          while [ -n "$_ce_fr" ]; do
            case $_ce_fr in
            *'"'*)
              _ce_q="${_ce_q}${_ce_fr%%\"*}\"\""
              _ce_fr=${_ce_fr#*\"}
              ;;
            *)
              _ce_q="${_ce_q}${_ce_fr}"
              _ce_fr=""
              ;;
            esac
          done
          _ce_fs="${_ce_q}\""
        fi
        if [ "$_ce_c" -gt 0 ]; then
          _ce_line="${_ce_line}${_ce_dl}${_ce_fs}"
        else
          _ce_line=$_ce_fs
        fi
        _ce_c=$((_ce_c + 1))
      done
      if [ "$_ce_r" -gt 0 ]; then
        _ce_out="${_ce_out}${NL}${_ce_line}"
      else
        _ce_out=$_ce_line
      fi
      _ce_r=$((_ce_r + 1))
    done
    mks "$_ce_out"; return 0
    ;;
  jsonl/parse)
    r1 S || return 1
    push_sp
    mkl
    eval "F${SP}_rem=\$VV_$_v1; F${SP}_out=\$RET; F${SP}_lno=0"
    while :; do
      eval "_jl_rem=\$F${SP}_rem"
      [ -z "$_jl_rem" ] && break
      eval "F${SP}_lno=\$((F${SP}_lno + 1))"
      case $_jl_rem in
      *"$NL"*) _jl_ln=${_jl_rem%%"$NL"*}; _jl_next=${_jl_rem#*"$NL"} ;;
      *)       _jl_ln=$_jl_rem; _jl_next="" ;;
      esac
      eval "F${SP}_rem=\$_jl_next"
      _jl_ln=${_jl_ln%"$CR"}
      str_trim_ws "$_jl_ln"; _jl_tr=$RET
      [ -z "$_jl_tr" ] && continue
      if ! json_parse_str_utf8 "$_jl_tr"; then
        eval "_jl_no=\$F${SP}_lno"
        ERR_MSG="jsonl/parse (line $_jl_no): $ERR_MSG"
        pop_sp; return 1
      fi
      eval "_jl_out=\$F${SP}_out"
      lpush "$_jl_out" "$RET"
    done
    eval "RET=\$F${SP}_out"
    pop_sp; return 0
    ;;
  jsonl/encode)
    r1 L || return 1
    push_sp
    eval "F${SP}_xs=\$_v1; F${SP}_n=\$VL_$_v1; F${SP}_i=0; F${SP}_out=''"
    while f_step; do
      eval "_cxs=\$F${SP}_xs"
      f_el
      val_to_json "$_el" || { pop_sp; return 1; }
      eval "_ci=\$F${SP}_i; _co=\$F${SP}_out"
      if [ "$_ci" -gt 0 ]; then
        _co="${_co}${NL}${RET}"
      else
        _co=$RET
      fi
      eval "F${SP}_out=\$_co; F${SP}_i=\$((F${SP}_i + 1))"
    done
    eval "_jlo=\$F${SP}_out"
    pop_sp
    mks "$_jlo"; return 0
    ;;
  ini/parse)
    r1 S || return 1
    vget _ini_s "$_v1"
    ini_parse_sh "$_ini_s"
    return $?
    ;;
  ini/encode)
    r1 M || return 1
    eval "_ie_mn=\$VM_$_v1"
    _ie_out=""
    _ie_i=0
    while [ "$_ie_i" -lt "$_ie_mn" ]; do
      eval "_ie_sm=\$VMV_${_v1}_${_ie_i}"
      vtype _ie_st "$_ie_sm"
      if [ "$_ie_st" != "M" ]; then rerr "ini/encode: section value must be a map"; return 1; fi
      _ie_i=$((_ie_i + 1))
    done
    _ie_pass=0
    while [ "$_ie_pass" -lt 2 ]; do
      _ie_i=0
      while [ "$_ie_i" -lt "$_ie_mn" ]; do
        eval "_ie_sn=\$VMK_${_v1}_${_ie_i}; _ie_sm=\$VMV_${_v1}_${_ie_i}"
        if [ "$_ie_pass" -eq 0 ] && [ -n "$_ie_sn" ]; then _ie_i=$((_ie_i + 1)); continue; fi
        if [ "$_ie_pass" -eq 1 ] && [ -z "$_ie_sn" ]; then _ie_i=$((_ie_i + 1)); continue; fi
        if [ -n "$_ie_sn" ]; then
          case $_ie_sn in
          *"$NL"*|*"$CR"*|' '*|"$TAB"*|*' '|*"$TAB")
            rerr "ini/encode: invalid section name"; return 1 ;;
          esac
          if [ -n "$_ie_out" ]; then _ie_out="${_ie_out}${NL}${NL}[${_ie_sn}]"; else _ie_out="[${_ie_sn}]"; fi
        fi
        eval "_ie_kn=\$VM_$_ie_sm"; _ie_j=0
        while [ "$_ie_j" -lt "$_ie_kn" ]; do
          eval "_ie_k=\$VMK_${_ie_sm}_${_ie_j}; _ie_vv=\$VMV_${_ie_sm}_${_ie_j}"
          case $_ie_k in
          ""|*'='*|*"$NL"*|*"$CR"*|'#'*|';'*|'['*|' '*|"$TAB"*|*' '|*"$TAB")
            rerr "ini/encode: invalid key"; return 1 ;;
          esac
          v2s "$_ie_vv" 0 || return 1
          _ie_vs=$RET
          case $_ie_vs in
          *"$NL"*|*"$CR"*) rerr "ini/encode: multiline value not supported"; return 1 ;;
          esac
          _ie_q=0
          case $_ie_vs in
          ' '*|"$TAB"*|*' '|*"$TAB") _ie_q=1 ;;
          '"'*'"'|"'"*"'") [ "${#_ie_vs}" -ge 2 ] && _ie_q=1 ;;
          esac
          if [ -z "$_ie_vs" ]; then _ie_ln="${_ie_k} ="
          elif [ "$_ie_q" -eq 1 ]; then _ie_ln="${_ie_k} = \"${_ie_vs}\""
          else _ie_ln="${_ie_k} = ${_ie_vs}"
          fi
          if [ -n "$_ie_out" ]; then _ie_out="${_ie_out}${NL}${_ie_ln}"; else _ie_out=$_ie_ln; fi
          _ie_j=$((_ie_j + 1))
        done
        _ie_i=$((_ie_i + 1))
      done
      _ie_pass=$((_ie_pass + 1))
    done
    mks "$_ie_out"; return 0
    ;;
  bytes/pack-be|bytes/pack-le)
    r2 I I || return 1
    vget2 _bp_n "$_v1" _bp_w "$_v2"
    if [ "$_bp_w" -lt 1 ] || [ "$_bp_w" -gt 8 ]; then
      rerr "$_bn: width must be 1..8"; return 1
    fi
    _bp_hi=0
    if [ "$_bp_n" -lt 0 ]; then
      _bp_u=$((_bp_n + 9223372036854775807 + 1)); _bp_hi=128
    else
      _bp_u=$_bp_n
    fi
    mkl; _bp_out=$RET; _bp_k=0
    while [ "$_bp_k" -lt "$_bp_w" ]; do
      if [ "$_bn" = "bytes/pack-be" ]; then _bp_i=$((_bp_w - 1 - _bp_k)); else _bp_i=$_bp_k; fi
      _bp_b=$(( (_bp_u >> (_bp_i * 8)) & 255 ))
      if [ "$_bp_i" -eq 7 ]; then _bp_b=$(( (_bp_b & 127) | _bp_hi )); fi
      lpushi "$_bp_out" "$_bp_b"
      _bp_k=$((_bp_k + 1))
    done
    RET=$_bp_out; return 0
    ;;
  bytes/unpack-be|bytes/unpack-le)
    r1 L || return 1
    llen _bu_n "$_v1"
    if [ "$_bu_n" -lt 1 ] || [ "$_bu_n" -gt 8 ]; then
      rerr "$_bn: expected 1..8 bytes"; return 1
    fi
    _bu_acc=0; _bu_neg=0; _bu_i=0
    while [ "$_bu_i" -lt "$_bu_n" ]; do
      lget _bu_el "$_v1" "$_bu_i"
      req_byte "$_bn" "$_bu_el" || return 1
      _bu_b=$RET
      if [ "$_bn" = "bytes/unpack-be" ]; then
        if [ "$_bu_i" -eq 0 ] && [ "$_bu_n" -eq 8 ] && [ "$_bu_b" -ge 128 ]; then
          _bu_neg=1; _bu_b=$((_bu_b & 127))
        fi
        _bu_acc=$(( (_bu_acc << 8) | _bu_b ))
      else
        if [ "$_bu_i" -eq 7 ] && [ "$_bu_b" -ge 128 ]; then
          _bu_neg=1; _bu_b=$((_bu_b & 127))
        fi
        _bu_acc=$(( _bu_acc | (_bu_b << (_bu_i * 8)) ))
      fi
      _bu_i=$((_bu_i + 1))
    done
    if [ "$_bu_neg" -eq 1 ]; then _bu_acc=$((_bu_acc - 9223372036854775807 - 1)); fi
    mki "$_bu_acc"; return 0
    ;;

  # ---- Diff, Paths, Slug, Math, sys/which ----
  diff/lines)
    r2 S S || return 1
    vget2 _df_a "$_v1" _df_b "$_v2"
    diff_lines_sh "$_df_a" "$_df_b"
    return $?
    ;;
  path/ext|path/stem)
    r1 S || return 1
    vget _pe_p "$_v1"
    path_basename_only_sh "$_pe_p"; _pe_b=$RET
    _pe_ext=""; _pe_stem=$_pe_b
    case $_pe_b in
    ""|"."|"..") ;;
    *.*)
      _pe_pre=${_pe_b%.*}
      if [ -n "$_pe_pre" ]; then _pe_ext=".${_pe_b##*.}"; _pe_stem=$_pe_pre; fi
      ;;
    esac
    [ "$_bn" = "path/ext" ] && mks "$_pe_ext" || mks "$_pe_stem"
    return 0
    ;;
  path/norm)
    r1 S || return 1
    vget _pn_s "$_v1"
    path_norm_sh "$_pn_s"
    mks "$RET"; return 0
    ;;
  path/abs?)
    r1 S || return 1
    vget _pa_s "$_v1"
    case $_pa_s in
    /*|[A-Za-z]:/*|[A-Za-z]:\\*) RET=$V_TRUE ;;
    *) RET=$V_FALSE ;;
    esac
    return 0
    ;;
  path/abs)
    r1 S || return 1
    vget _pa_s "$_v1"
    case $_pa_s in
    /*|[A-Za-z]:/*|[A-Za-z]:\\*)
      path_norm_sh "$_pa_s"
      mks "$RET"; return 0
      ;;
    esac
    _pa_cw=$(pwd -P 2>/dev/null && printf x || { pwd 2>/dev/null && printf x; }) || { rerr "path/abs: getcwd failed"; return 1; }
    _pa_cw=${_pa_cw%x}; _pa_cw=${_pa_cw%"$NL"}
    if [ -n "$_pa_s" ]; then
      case $_pa_cw in
      */) _pa_full="${_pa_cw}${_pa_s}" ;;
      *)  _pa_full="${_pa_cw}/${_pa_s}" ;;
      esac
    else
      _pa_full=$_pa_cw
    fi
    path_norm_sh "$_pa_full"
    mks "$RET"; return 0
    ;;
  path/rel)
    r2 S S || return 1
    vget2 _pr_b "$_v1" _pr_t "$_v2"
    path_norm_sh "$_pr_b"; _pr_nb=$RET
    path_norm_sh "$_pr_t"; _pr_nt=$RET
    _pr_ba=0; _pr_broot=""
    case $_pr_nb in
    [A-Za-z]:/*)
      _pr_ba=1
      _pr_brem=${_pr_nb#???}
      _pr_broot=${_pr_nb%"$_pr_brem"}
      str_to_upper "$_pr_broot"; _pr_broot=$RET
      ;;
    /*) _pr_ba=1; _pr_broot="/"; _pr_brem=${_pr_nb#/} ;;
    *)  _pr_brem=$_pr_nb ;;
    esac
    _pr_ta=0; _pr_troot=""
    case $_pr_nt in
    [A-Za-z]:/*)
      _pr_ta=1
      _pr_trem=${_pr_nt#???}
      _pr_troot=${_pr_nt%"$_pr_trem"}
      str_to_upper "$_pr_troot"; _pr_troot=$RET
      ;;
    /*) _pr_ta=1; _pr_troot="/"; _pr_trem=${_pr_nt#/} ;;
    *)  _pr_trem=$_pr_nt ;;
    esac
    if [ "$_pr_ba" -ne "$_pr_ta" ]; then
      rerr "path/rel: cannot mix absolute and relative paths"; return 1
    fi
    if [ "$_pr_ba" -eq 1 ] && [ "$_pr_broot" != "$_pr_troot" ]; then
      rerr "path/rel: cannot mix different roots"; return 1
    fi
    _pr_bn=0
    if [ "$_pr_nb" != "." ] && [ -n "$_pr_brem" ]; then
      _pr_rem=$_pr_brem
      while [ -n "$_pr_rem" ]; do
        case $_pr_rem in
        */*) _pr_seg=${_pr_rem%%/*}; _pr_rem=${_pr_rem#*/} ;;
        *)   _pr_seg=$_pr_rem; _pr_rem="" ;;
        esac
        eval "_PRB_${_pr_bn}=\$_pr_seg"; _pr_bn=$((_pr_bn + 1))
      done
    fi
    _pr_tn=0
    if [ "$_pr_nt" != "." ] && [ -n "$_pr_trem" ]; then
      _pr_rem=$_pr_trem
      while [ -n "$_pr_rem" ]; do
        case $_pr_rem in
        */*) _pr_seg=${_pr_rem%%/*}; _pr_rem=${_pr_rem#*/} ;;
        *)   _pr_seg=$_pr_rem; _pr_rem="" ;;
        esac
        eval "_PRT_${_pr_tn}=\$_pr_seg"; _pr_tn=$((_pr_tn + 1))
      done
    fi
    _pr_k=0
    while [ "$_pr_k" -lt "$_pr_bn" ] && [ "$_pr_k" -lt "$_pr_tn" ]; do
      eval "_pr_a=\$_PRB_${_pr_k}; _pr_c=\$_PRT_${_pr_k}"
      [ "$_pr_a" = "$_pr_c" ] || break
      _pr_k=$((_pr_k + 1))
    done
    if [ "$_pr_k" -lt "$_pr_bn" ]; then
      eval "_pr_a=\$_PRB_${_pr_k}"
      if [ "$_pr_a" = ".." ]; then
        rerr "path/rel: cannot compute relative path from parent '..'"; return 1
      fi
    fi
    _pr_out=""
    _pr_i=$_pr_k
    while [ "$_pr_i" -lt "$_pr_bn" ]; do
      if [ -n "$_pr_out" ]; then _pr_out="${_pr_out}/.."; else _pr_out=".."; fi
      _pr_i=$((_pr_i + 1))
    done
    _pr_i=$_pr_k
    while [ "$_pr_i" -lt "$_pr_tn" ]; do
      eval "_pr_c=\$_PRT_${_pr_i}"
      if [ -n "$_pr_out" ]; then _pr_out="${_pr_out}/${_pr_c}"; else _pr_out=$_pr_c; fi
      _pr_i=$((_pr_i + 1))
    done
    [ -z "$_pr_out" ] && _pr_out="."
    mks "$_pr_out"; return 0
    ;;
  str/slugify)
    r1 S || return 1
    vget _sg_s "$_v1"
    str_to_lower "$_sg_s"; _sg_rem=$RET
    _sg_out=""
    _sg_dash=0
    while [ -n "$_sg_rem" ]; do
      _sg_r=${_sg_rem#?}
      _sg_c=${_sg_rem%"$_sg_r"}
      _sg_rem=$_sg_r
      case $_sg_c in
      [a-z0-9])
        if [ "$_sg_dash" -eq 1 ] && [ -n "$_sg_out" ]; then
          _sg_out="${_sg_out}-"
        fi
        _sg_dash=0
        _sg_out="${_sg_out}${_sg_c}"
        ;;
      *)
        _sg_dash=1
        ;;
      esac
    done
    mks "$_sg_out"; return 0
    ;;
  math/abs)
    r1 I || return 1
    vget _ma_n "$_v1"
    if [ "$_ma_n" = "-9223372036854775808" ]; then
      rerr "math/abs: integer overflow"; return 1
    fi
    [ "$_ma_n" -lt 0 ] && mki "$((-_ma_n))" || mki "$_ma_n"
    return 0
    ;;
  math/sign)
    r1 I || return 1
    vget _ms_n "$_v1"
    if [ "$_ms_n" -lt 0 ]; then mki -1
    elif [ "$_ms_n" -gt 0 ]; then mki 1
    else mki 0
    fi
    return 0
    ;;
  math/isqrt)
    r1 I || return 1
    vget _iq_rem "$_v1"
    if [ "$_iq_rem" -lt 0 ]; then rerr "math/isqrt: negative integer"; return 1; fi
    _iq_res=0; _iq_bit=4611686018427387904
    while [ "$_iq_bit" -gt "$_iq_rem" ]; do _iq_bit=$((_iq_bit >> 2)); done
    while [ "$_iq_bit" -ne 0 ]; do
      if [ "$_iq_rem" -ge $((_iq_res + _iq_bit)) ]; then
        _iq_rem=$((_iq_rem - _iq_res - _iq_bit))
        _iq_res=$(( (_iq_res >> 1) + _iq_bit ))
      else
        _iq_res=$((_iq_res >> 1))
      fi
      _iq_bit=$((_iq_bit >> 2))
    done
    mki "$_iq_res"; return 0
    ;;
  math/log2)
    r1 I || return 1
    vget _l2_n "$_v1"
    if [ "$_l2_n" -le 0 ]; then rerr "math/log2: expected positive integer"; return 1; fi
    _l2_r=0
    while [ "$_l2_n" -gt 1 ]; do _l2_n=$((_l2_n >> 1)); _l2_r=$((_l2_r + 1)); done
    mki "$_l2_r"; return 0
    ;;
  math/clamp)
    ac 3 3 || return 1
    eval "_v1=\$VL_${_al}_0; _v2=\$VL_${_al}_1; _v3=\$VL_${_al}_2"
    rt "$_v1" I || return 1
    rt "$_v2" I || return 1
    rt "$_v3" I || return 1
    eval "_mc_n=\$VV_$_v1; _mc_lo=\$VV_$_v2; _mc_hi=\$VV_$_v3"
    if [ "$_mc_lo" -gt "$_mc_hi" ]; then
      rerr "math/clamp: lo must be <= hi"; return 1
    fi
    if [ "$_mc_n" -lt "$_mc_lo" ]; then mki "$_mc_lo"
    elif [ "$_mc_n" -gt "$_mc_hi" ]; then mki "$_mc_hi"
    else mki "$_mc_n"
    fi
    return 0
    ;;
  math/pow)
    r2 I I || return 1
    vget2 _mp_b "$_v1" _mp_e "$_v2"
    if [ "$_mp_e" -lt 0 ]; then
      rerr "math/pow: negative exponent not supported"; return 1
    fi
    _mp_res=1
    while [ "$_mp_e" -gt 0 ]; do
      if [ $((_mp_e & 1)) -eq 1 ]; then _mp_res=$((_mp_res * _mp_b)); fi
      _mp_e=$((_mp_e >> 1))
      [ "$_mp_e" -gt 0 ] && _mp_b=$((_mp_b * _mp_b))
    done
    mki "$_mp_res"; return 0
    ;;
  sys/which)
    req1_cap_sh "sys/which" "fs-read" "S" || return 1
    vget _sw_cmd "$_v1"
    if [ -z "$_sw_cmd" ]; then RET=$V_NIL; return 0; fi
    case $_sw_cmd in
    */*)
      req_fsr "$_sw_cmd" 1 || return 1
      if [ -f "$_sw_cmd" ] && [ -x "$_sw_cmd" ]; then
        mks "$_sw_cmd"
      else
        RET=$V_NIL
      fi
      return 0
      ;;
    esac
    if [ "${_DENV_S_PATH:-0}" = 1 ]; then
      _sw_path=$_DENV_V_PATH
    else
      _sw_path=""
    fi
    if [ -z "$_sw_path" ]; then RET=$V_NIL; return 0; fi
    _sw_rem=$_sw_path
    while :; do
      case $_sw_rem in
      *:*) _sw_dir=${_sw_rem%%:*}; _sw_rem=${_sw_rem#*:}; _sw_more=1 ;;
      *)   _sw_dir=$_sw_rem; _sw_rem=""; _sw_more=0 ;;
      esac
      [ -z "$_sw_dir" ] && _sw_dir="."
      _sw_cand="${_sw_dir%/}/${_sw_cmd}"
      if [ -n "$SANDBOX_FS_ROOT" ]; then
        if ! req_fsr "$_sw_cand" 1; then
          ERR=0; ERR_MSG=""; ERR_TRACE_N=0
          [ "$_sw_more" -eq 0 ] && break
          continue
        fi
      fi
      if [ -f "$_sw_cand" ] && [ -x "$_sw_cand" ]; then
        mks "$_sw_cand"; return 0
      fi
      [ "$_sw_more" -eq 0 ] && break
    done
    RET=$V_NIL; return 0
    ;;

  cmd/resolve)
    req1_cap_sh "cmd/resolve" "fs-read" "S" || return 1
    vget _cr_nm "$_v1"
    if resolve_cmd_sh "$_cr_nm"; then
      mkm; _cr_m=$RET
      mputs "$_cr_m" "name" "$_cr_nm"
      mputs "$_cr_m" "path" "$_CMD_RES_PATH"
      mputs "$_cr_m" "origin" "$_CMD_RES_ORIGIN"
      RET=$_cr_m
    else
      RET=$V_NIL
    fi
    return 0
    ;;

  cmd/list)
    chk_ac "cmd/list" "$_ac" 0 0 || return 1
    req_cap "fs-read" || return 1
    cmd_list_sh
    return 0
    ;;

  *)
    return 127
    ;;
  esac
}

# ---- Extensible Command Resolver Helpers (base/cmd > ext/cmd > ~/.shimu/cmd) ----
valid_cmd_name_sh() {
  _vcn=$1
  [ -z "$_vcn" ] && return 1
  [ "${#_vcn}" -gt 32 ] && return 1
  case $_vcn in
  [a-z]*) ;;
  *) return 1 ;;
  esac
  case $_vcn in
  *[!a-z0-9_-]*) return 1 ;;
  esac
  return 0
}

resolve_cmd_sh() {
  _rc_nm=$1
  _CMD_RES_PATH=""
  _CMD_RES_ORIGIN=""
  valid_cmd_name_sh "$_rc_nm" || return 1
  sys_home_sh; _rc_sh=$RET
  _rc_uh=${HOME:-${USERPROFILE:-}}
  _rc_uh=${_rc_uh%/}
  for _rc_pair in "base:${_rc_sh}/base/cmd" "ext:${_rc_sh}/ext/cmd" "user:${_rc_uh}/.shimu/cmd"; do
    _rc_or=${_rc_pair%%:*}
    _rc_dr=${_rc_pair#*:}
    if [ "$_rc_or" = "user" ] && [ -z "$_rc_uh" ]; then continue; fi
    _rc_cand="${_rc_dr}/${_rc_nm}.shimu"
    if [ -n "$SANDBOX_FS_ROOT" ]; then
      if ! req_fsr "$_rc_cand" 1; then
        ERR=0; ERR_MSG=""; ERR_TRACE_N=0
        continue
      fi
    fi
    if [ -f "$_rc_cand" ] && [ ! -d "$_rc_cand" ]; then
      _CMD_RES_PATH=$_rc_cand
      _CMD_RES_ORIGIN=$_rc_or
      return 0
    fi
  done
  return 1
}

read_cmd_desc_sh() {
  _rcd_p=$1
  RET=""
  [ -r "$_rcd_p" ] || return 0
  _rcd_n=0
  while IFS= read -r _rcd_ln || [ -n "$_rcd_ln" ]; do
    _rcd_n=$((_rcd_n + 1))
    [ "$_rcd_n" -gt 8 ] && break
    _rcd_t=$_rcd_ln
    while :; do
      case $_rcd_t in " "*|"	"*) _rcd_t=${_rcd_t#?} ;; *) break ;; esac
    done
    case $_rcd_t in
    ";"*|"#"*)
      _rcd_t=${_rcd_t#?}
      while :; do
        case $_rcd_t in " "*|"	"*) _rcd_t=${_rcd_t#?} ;; *) break ;; esac
      done
      case $_rcd_t in
      desc:*)
        _rcd_t=${_rcd_t#desc:}
        while :; do
          case $_rcd_t in " "*|"	"*) _rcd_t=${_rcd_t#?} ;; *) break ;; esac
        done
        _rcd_t=$(printf '%s' "$_rcd_t" | tr -d '\r')
        while :; do
          case $_rcd_t in *" "|*"	") _rcd_t=${_rcd_t%?} ;; *) break ;; esac
        done
        RET=$_rcd_t
        break
        ;;
      esac
      ;;
    esac
  done < "$_rcd_p"
}

cmd_list_sh() {
  sys_home_sh; _cl_sh=$RET
  _cl_uh=${HOME:-${USERPROFILE:-}}
  _cl_uh=${_cl_uh%/}
  _cl_seen="|"
  _cl_cnt=0
  for _cl_pair in "base:${_cl_sh}/base/cmd" "ext:${_cl_sh}/ext/cmd" "user:${_cl_uh}/.shimu/cmd"; do
    _cl_or=${_cl_pair%%:*}
    _cl_dr=${_cl_pair#*:}
    if [ "$_cl_or" = "user" ] && [ -z "$_cl_uh" ]; then continue; fi
    [ -d "$_cl_dr" ] || continue
    for _cl_f in "$_cl_dr"/*.shimu; do
      [ -f "$_cl_f" ] || continue
      [ -d "$_cl_f" ] && continue
      _cl_bn=${_cl_f##*/}
      _cl_st=${_cl_bn%.shimu}
      valid_cmd_name_sh "$_cl_st" || continue
      case $_cl_seen in *"|${_cl_st}|"*) continue ;; esac
      if [ -n "$SANDBOX_FS_ROOT" ]; then
        if ! req_fsr "$_cl_f" 1; then
          ERR=0; ERR_MSG=""; ERR_TRACE_N=0
          continue
        fi
      fi
      _cl_seen="${_cl_seen}${_cl_st}|"
      read_cmd_desc_sh "$_cl_f"; _cl_ds=$RET
      eval "_CL_N_${_cl_cnt}=\$_cl_st"
      eval "_CL_P_${_cl_cnt}=\$_cl_f"
      eval "_CL_O_${_cl_cnt}=\$_cl_or"
      eval "_CL_D_${_cl_cnt}=\$_cl_ds"
      _cl_cnt=$((_cl_cnt + 1))
    done
  done
  # Pure-sh lexicographic insertion sort on command names (LC_ALL=C parity with C qsort)
  _cl_i=1
  while [ "$_cl_i" -lt "$_cl_cnt" ]; do
    eval "_cl_kn=\$_CL_N_${_cl_i}; _cl_kp=\$_CL_P_${_cl_i}; _cl_ko=\$_CL_O_${_cl_i}; _cl_kd=\$_CL_D_${_cl_i}"
    _cl_j=$((_cl_i - 1))
    while [ "$_cl_j" -ge 0 ]; do
      eval "_cl_jn=\$_CL_N_${_cl_j}"
      str_cmp "$_cl_jn" "$_cl_kn"
      if [ "$RET" -gt 0 ]; then
        _cl_jp=$((_cl_j + 1))
        eval "_CL_N_${_cl_jp}=\$_CL_N_${_cl_j}; _CL_P_${_cl_jp}=\$_CL_P_${_cl_j}; _CL_O_${_cl_jp}=\$_CL_O_${_cl_j}; _CL_D_${_cl_jp}=\$_CL_D_${_cl_j}"
        _cl_j=$((_cl_j - 1))
      else
        break
      fi
    done
    _cl_jp=$((_cl_j + 1))
    eval "_CL_N_${_cl_jp}=\$_cl_kn; _CL_P_${_cl_jp}=\$_cl_kp; _CL_O_${_cl_jp}=\$_cl_ko; _CL_D_${_cl_jp}=\$_cl_kd"
    _cl_i=$((_cl_i + 1))
  done
  mkl; _cl_out=$RET
  _cl_i=0
  while [ "$_cl_i" -lt "$_cl_cnt" ]; do
    eval "_cl_kn=\$_CL_N_${_cl_i}; _cl_kp=\$_CL_P_${_cl_i}; _cl_ko=\$_CL_O_${_cl_i}; _cl_kd=\$_CL_D_${_cl_i}"
    mkm; _cl_m=$RET
    mputs "$_cl_m" "name" "$_cl_kn"
    mputs "$_cl_m" "path" "$_cl_kp"
    mputs "$_cl_m" "origin" "$_cl_ko"
    mputs "$_cl_m" "desc" "$_cl_kd"
    lpush "$_cl_out" "$_cl_m"
    _cl_i=$((_cl_i + 1))
  done
  RET=$_cl_out
  return 0
}
