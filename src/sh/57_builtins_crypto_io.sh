# @doc-module Clocks, Binary Stdio & Complete Crypto Suite
# @doc-desc High-resolution UTC/monotonic clocks, NUL-safe binary stdin/stdout, OS CSPRNG bytes, RFC 5869 HKDF-SHA256, pure-core RFC 8439 ChaCha20-Poly1305 AEAD, and RFC 8032 Ed25519 keygen & signing.
# @doc-c-peer src/c/29h_builtins_crypto_io.c

# @doc-group High-Resolution Clocks & Binary Stdio
# @doc-note Millisecond UTC epoch and monotonic clocks plus NUL-safe, EINTR-safe binary stdin/stdout filters (core).
# @doc-fns sys/time-ms sys/mono-ms io/read-stdin-bytes io/write-stdout-bytes io/write-stderr-bytes
# @doc-example (>= (sys/mono-ms) 0)

# @doc-group CSPRNG, HKDF, ChaCha20-Poly1305 AEAD & Ed25519 Signing
# @doc-note OS CSPRNG byte generation, RFC 5869 HKDF-SHA256 key derivation (crypto-hash), pure-core RFC 8439 ChaCha20-Poly1305 authenticated encryption, and RFC 8032 Ed25519 keypair generation & signing (core).
# @doc-fns crypto/random-bytes crypto/hkdf-sha256 crypto/pbkdf2-sha256 crypto/aead-encrypt crypto/aead-decrypt crypto/ed25519-keypair crypto/ed25519-sign
# @doc-example (let ((kp (crypto/ed25519-keypair (list/repeat 32 1)))) (crypto/ed25519-verify? (get kp "public") (str/to-bytes "hi") (crypto/ed25519-sign (get kp "seed") (str/to-bytes "hi"))))

# ---- Pure POSIX sh Helpers: CSPRNG, ChaCha20-Poly1305 & Ed25519 Sign --------
csprng_fill_arr_sh() {
  # csprng_fill_arr_sh <n> <arr_pfx> -> fills <arr_pfx>_0..{n-1}; returns 0 ok, 1 unavailable
  _cr_n=$1; _cr_p=$2
  [ "$_cr_n" -eq 0 ] && return 0
  if [ -r /dev/urandom ] && command -v od >/dev/null 2>&1; then
    _cr_raw=$(od -An -N "$_cr_n" -t u1 -v /dev/urandom 2>/dev/null) || _cr_raw=""
    _cr_i=0
    for _cr_b in $_cr_raw; do
      eval "${_cr_p}_${_cr_i}=\$_cr_b"
      _cr_i=$((_cr_i + 1))
    done
    [ "$_cr_i" -eq "$_cr_n" ] && return 0
  fi
  if command -v python3 >/dev/null 2>&1; then
    _cr_raw=$(python3 -I -W ignore -c 'import os,sys; print(" ".join(str(b) for b in os.urandom(int(sys.argv[1]))))' "$_cr_n" 2>/dev/null) || _cr_raw=""
    _cr_i=0
    for _cr_b in $_cr_raw; do
      eval "${_cr_p}_${_cr_i}=\$_cr_b"
      _cr_i=$((_cr_i + 1))
    done
    [ "$_cr_i" -eq "$_cr_n" ] && return 0
  fi
  return 1
}

cc20_block_pure_sh() {
  # cc20_block_pure_sh <ctr> -> reads CC20K_0..7 (u32), CC20N_0..2 (u32); writes CC20O_0..63
  _s0=1634760805; _s1=857760878; _s2=2036477234; _s3=1797285236
  _s4=$CC20K_0; _s5=$CC20K_1; _s6=$CC20K_2; _s7=$CC20K_3
  _s8=$CC20K_4; _s9=$CC20K_5; _s10=$CC20K_6; _s11=$CC20K_7
  _s12=$(( $1 & 4294967295 ))
  _s13=$CC20N_0; _s14=$CC20N_1; _s15=$CC20N_2
  _w0=$_s0; _w1=$_s1; _w2=$_s2; _w3=$_s3; _w4=$_s4; _w5=$_s5; _w6=$_s6; _w7=$_s7
  _w8=$_s8; _w9=$_s9; _w10=$_s10; _w11=$_s11; _w12=$_s12; _w13=$_s13; _w14=$_s14; _w15=$_s15
  _cc_r=0
  while [ "$_cc_r" -lt 10 ]; do
    # Col 0: 0,4,8,12
    _w0=$(((_w0+_w4)&4294967295)); _t=$((_w12^_w0)); _w12=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w8=$(((_w8+_w12)&4294967295)); _t=$((_w4^_w8)); _w4=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w0=$(((_w0+_w4)&4294967295)); _t=$((_w12^_w0)); _w12=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w8=$(((_w8+_w12)&4294967295)); _t=$((_w4^_w8)); _w4=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Col 1: 1,5,9,13
    _w1=$(((_w1+_w5)&4294967295)); _t=$((_w13^_w1)); _w13=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w9=$(((_w9+_w13)&4294967295)); _t=$((_w5^_w9)); _w5=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w1=$(((_w1+_w5)&4294967295)); _t=$((_w13^_w1)); _w13=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w9=$(((_w9+_w13)&4294967295)); _t=$((_w5^_w9)); _w5=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Col 2: 2,6,10,14
    _w2=$(((_w2+_w6)&4294967295)); _t=$((_w14^_w2)); _w14=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w10=$(((_w10+_w14)&4294967295)); _t=$((_w6^_w10)); _w6=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w2=$(((_w2+_w6)&4294967295)); _t=$((_w14^_w2)); _w14=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w10=$(((_w10+_w14)&4294967295)); _t=$((_w6^_w10)); _w6=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Col 3: 3,7,11,15
    _w3=$(((_w3+_w7)&4294967295)); _t=$((_w15^_w3)); _w15=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w11=$(((_w11+_w15)&4294967295)); _t=$((_w7^_w11)); _w7=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w3=$(((_w3+_w7)&4294967295)); _t=$((_w15^_w3)); _w15=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w11=$(((_w11+_w15)&4294967295)); _t=$((_w7^_w11)); _w7=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Diag 0: 0,5,10,15
    _w0=$(((_w0+_w5)&4294967295)); _t=$((_w15^_w0)); _w15=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w10=$(((_w10+_w15)&4294967295)); _t=$((_w5^_w10)); _w5=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w0=$(((_w0+_w5)&4294967295)); _t=$((_w15^_w0)); _w15=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w10=$(((_w10+_w15)&4294967295)); _t=$((_w5^_w10)); _w5=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Diag 1: 1,6,11,12
    _w1=$(((_w1+_w6)&4294967295)); _t=$((_w12^_w1)); _w12=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w11=$(((_w11+_w12)&4294967295)); _t=$((_w6^_w11)); _w6=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w1=$(((_w1+_w6)&4294967295)); _t=$((_w12^_w1)); _w12=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w11=$(((_w11+_w12)&4294967295)); _t=$((_w6^_w11)); _w6=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Diag 2: 2,7,8,13
    _w2=$(((_w2+_w7)&4294967295)); _t=$((_w13^_w2)); _w13=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w8=$(((_w8+_w13)&4294967295)); _t=$((_w7^_w8)); _w7=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w2=$(((_w2+_w7)&4294967295)); _t=$((_w13^_w2)); _w13=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w8=$(((_w8+_w13)&4294967295)); _t=$((_w7^_w8)); _w7=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    # Diag 3: 3,4,9,14
    _w3=$(((_w3+_w4)&4294967295)); _t=$((_w14^_w3)); _w14=$(( ((_t<<16)|(_t>>16))&4294967295 ))
    _w9=$(((_w9+_w14)&4294967295)); _t=$((_w4^_w9)); _w4=$(( ((_t<<12)|(_t>>20))&4294967295 ))
    _w3=$(((_w3+_w4)&4294967295)); _t=$((_w14^_w3)); _w14=$(( ((_t<<8)|(_t>>24))&4294967295 ))
    _w9=$(((_w9+_w14)&4294967295)); _t=$((_w4^_w9)); _w4=$(( ((_t<<7)|(_t>>25))&4294967295 ))
    _cc_r=$((_cc_r + 1))
  done
  _cc_i=0
  for _cc_v in \
    $(((_w0+_s0)&4294967295)) $(((_w1+_s1)&4294967295)) $(((_w2+_s2)&4294967295)) $(((_w3+_s3)&4294967295)) \
    $(((_w4+_s4)&4294967295)) $(((_w5+_s5)&4294967295)) $(((_w6+_s6)&4294967295)) $(((_w7+_s7)&4294967295)) \
    $(((_w8+_s8)&4294967295)) $(((_w9+_s9)&4294967295)) $(((_w10+_s10)&4294967295)) $(((_w11+_s11)&4294967295)) \
    $(((_w12+_s12)&4294967295)) $(((_w13+_s13)&4294967295)) $(((_w14+_s14)&4294967295)) $(((_w15+_s15)&4294967295)); do
    eval "CC20O_$((_cc_i*4))=$((_cc_v&255)); CC20O_$((_cc_i*4+1))=$(((_cc_v>>8)&255)); CC20O_$((_cc_i*4+2))=$(((_cc_v>>16)&255)); CC20O_$((_cc_i*4+3))=$(((_cc_v>>24)&255))"
    _cc_i=$((_cc_i + 1))
  done
}

poly1305_block_pure_sh() {
  # Uses PLT_0..16 (17 bytes, PLT_blen=1, rest 0) and updates PLH_0..4 using PLR_0..4 / PLS_1..4
  _t0=$(( PLT_0 | (PLT_1<<8) | (PLT_2<<16) | (PLT_3<<24) ))
  _t1=$(( PLT_3 | (PLT_4<<8) | (PLT_5<<16) | (PLT_6<<24) ))
  _t2=$(( PLT_6 | (PLT_7<<8) | (PLT_8<<16) | (PLT_9<<24) ))
  _t3=$(( PLT_9 | (PLT_10<<8) | (PLT_11<<16) | (PLT_12<<24) ))
  _t4=$(( PLT_12 | (PLT_13<<8) | (PLT_14<<16) | (PLT_15<<24) ))
  _h0=$(( PLH_0 + (_t0 & 67108863) ))
  _h1=$(( PLH_1 + ((_t1 >> 2) & 67108863) ))
  _h2=$(( PLH_2 + ((_t2 >> 4) & 67108863) ))
  _h3=$(( PLH_3 + ((_t3 >> 6) & 67108863) ))
  _h4=$(( PLH_4 + ((_t4 >> 8) | (PLT_16 << 24)) ))
  _d0=$(( _h0*PLR_0 + _h1*PLS_4 + _h2*PLS_3 + _h3*PLS_2 + _h4*PLS_1 ))
  _d1=$(( _h0*PLR_1 + _h1*PLR_0 + _h2*PLS_4 + _h3*PLS_3 + _h4*PLS_2 ))
  _d2=$(( _h0*PLR_2 + _h1*PLR_1 + _h2*PLR_0 + _h3*PLS_4 + _h4*PLS_3 ))
  _d3=$(( _h0*PLR_3 + _h1*PLR_2 + _h2*PLR_1 + _h3*PLR_0 + _h4*PLS_4 ))
  _d4=$(( _h0*PLR_4 + _h1*PLR_3 + _h2*PLR_2 + _h3*PLR_1 + _h4*PLR_0 ))
  _c=$(( _d0 >> 26 )); PLH_0=$(( _d0 & 67108863 )); _d1=$(( _d1 + _c ))
  _c=$(( _d1 >> 26 )); PLH_1=$(( _d1 & 67108863 )); _d2=$(( _d2 + _c ))
  _c=$(( _d2 >> 26 )); PLH_2=$(( _d2 & 67108863 )); _d3=$(( _d3 + _c ))
  _c=$(( _d3 >> 26 )); PLH_3=$(( _d3 & 67108863 )); _d4=$(( _d4 + _c ))
  _c=$(( _d4 >> 26 )); PLH_4=$(( _d4 & 67108863 )); PLH_0=$(( PLH_0 + _c * 5 ))
  _c=$(( PLH_0 >> 26 )); PLH_0=$(( PLH_0 & 67108863 )); PLH_1=$(( PLH_1 + _c ))
}

poly1305_update_arr_sh() {
  # poly1305_update_arr_sh <arr_pfx> <len> (pads final partial 16-byte block with 0s per RFC 8439)
  _pu_p=$1; _pu_n=$2; _pu_i=0
  while [ "$_pu_i" -lt "$_pu_n" ]; do
    _pu_j=0
    while [ "$_pu_j" -lt 16 ]; do
      _pu_k=$((_pu_i + _pu_j))
      if [ "$_pu_k" -lt "$_pu_n" ]; then eval "PLT_${_pu_j}=\$${_pu_p}_${_pu_k}"; else eval "PLT_${_pu_j}=0"; fi
      _pu_j=$((_pu_j + 1))
    done
    PLT_16=1
    poly1305_block_pure_sh
    _pu_i=$((_pu_i + 16))
  done
}

aead_poly1305_tag_pure_sh() {
  # Reads CC20K_0..7, CC20N_0..2, AEADA_0..{an-1}, AEADC_0..{cn-1}; writes PLTAG_0..15
  _ap_an=$1; _ap_cn=$2
  cc20_block_pure_sh 0
  PLR_0=$(( (CC20O_0 | (CC20O_1<<8) | (CC20O_2<<16) | (CC20O_3<<24)) & 67108863 ))
  PLR_1=$(( ((CC20O_3 | (CC20O_4<<8) | (CC20O_5<<16) | (CC20O_6<<24)) >> 2) & 67108611 ))
  PLR_2=$(( ((CC20O_6 | (CC20O_7<<8) | (CC20O_8<<16) | (CC20O_9<<24)) >> 4) & 67092735 ))
  PLR_3=$(( ((CC20O_9 | (CC20O_10<<8) | (CC20O_11<<16) | (CC20O_12<<24)) >> 6) & 66076671 ))
  PLR_4=$(( ((CC20O_12 | (CC20O_13<<8) | (CC20O_14<<16) | (CC20O_15<<24)) >> 8) & 1048575 ))
  PLS_1=$((PLR_1 * 5)); PLS_2=$((PLR_2 * 5)); PLS_3=$((PLR_3 * 5)); PLS_4=$((PLR_4 * 5))
  PLH_0=0; PLH_1=0; PLH_2=0; PLH_3=0; PLH_4=0
  PLP_0=$(( CC20O_16 | (CC20O_17<<8) | (CC20O_18<<16) | (CC20O_19<<24) ))
  PLP_1=$(( CC20O_20 | (CC20O_21<<8) | (CC20O_22<<16) | (CC20O_23<<24) ))
  PLP_2=$(( CC20O_24 | (CC20O_25<<8) | (CC20O_26<<16) | (CC20O_27<<24) ))
  PLP_3=$(( CC20O_28 | (CC20O_29<<8) | (CC20O_30<<16) | (CC20O_31<<24) ))
  poly1305_update_arr_sh AEADA "$_ap_an"
  poly1305_update_arr_sh AEADC "$_ap_cn"
  _ap_i=0
  while [ "$_ap_i" -lt 8 ]; do
    eval "PLT_${_ap_i}=$(( (_ap_an >> (_ap_i * 8)) & 255 ))"
    eval "PLT_$((8 + _ap_i))=$(( (_ap_cn >> (_ap_i * 8)) & 255 ))"
    _ap_i=$((_ap_i + 1))
  done
  PLT_16=1
  poly1305_block_pure_sh
  _c=$((PLH_1 >> 26)); PLH_1=$((PLH_1 & 67108863)); PLH_2=$((PLH_2 + _c))
  _c=$((PLH_2 >> 26)); PLH_2=$((PLH_2 & 67108863)); PLH_3=$((PLH_3 + _c))
  _c=$((PLH_3 >> 26)); PLH_3=$((PLH_3 & 67108863)); PLH_4=$((PLH_4 + _c))
  _c=$((PLH_4 >> 26)); PLH_4=$((PLH_4 & 67108863)); PLH_0=$((PLH_0 + _c * 5))
  _c=$((PLH_0 >> 26)); PLH_0=$((PLH_0 & 67108863)); PLH_1=$((PLH_1 + _c))
  _g0=$((PLH_0 + 5)); _c=$((_g0 >> 26)); _g0=$((_g0 & 67108863))
  _g1=$((PLH_1 + _c)); _c=$((_g1 >> 26)); _g1=$((_g1 & 67108863))
  _g2=$((PLH_2 + _c)); _c=$((_g2 >> 26)); _g2=$((_g2 & 67108863))
  _g3=$((PLH_3 + _c)); _c=$((_g3 >> 26)); _g3=$((_g3 & 67108863))
  _g4=$((PLH_4 + _c - 67108864))
  if [ "$_g4" -ge 0 ]; then
    PLH_0=$_g0; PLH_1=$_g1; PLH_2=$_g2; PLH_3=$_g3; PLH_4=$_g4
  fi
  _f0=$(( ((PLH_0 | (PLH_1 << 26)) & 4294967295) + PLP_0 ))
  _f1=$(( (((PLH_1 >> 6) | (PLH_2 << 20)) & 4294967295) + PLP_1 + (_f0 >> 32) ))
  _f2=$(( (((PLH_2 >> 12) | (PLH_3 << 14)) & 4294967295) + PLP_2 + (_f1 >> 32) ))
  _f3=$(( (((PLH_3 >> 18) | (PLH_4 << 8)) & 4294967295) + PLP_3 + (_f2 >> 32) ))
  PLTAG_0=$((_f0&255)); PLTAG_1=$(((_f0>>8)&255)); PLTAG_2=$(((_f0>>16)&255)); PLTAG_3=$(((_f0>>24)&255))
  PLTAG_4=$((_f1&255)); PLTAG_5=$(((_f1>>8)&255)); PLTAG_6=$(((_f1>>16)&255)); PLTAG_7=$(((_f1>>24)&255))
  PLTAG_8=$((_f2&255)); PLTAG_9=$(((_f2>>8)&255)); PLTAG_10=$(((_f2>>16)&255)); PLTAG_11=$(((_f2>>24)&255))
  PLTAG_12=$((_f3&255)); PLTAG_13=$(((_f3>>8)&255)); PLTAG_14=$(((_f3>>16)&255)); PLTAG_15=$(((_f3>>24)&255))
}

ed_fe_inv_sh() {
  # ed_fe_inv_sh <out_pfx> <in_pfx> -> out = in^(p-2) mod p
  ed_fe_copy EFI_T "$2"
  _fi_i=253
  while [ "$_fi_i" -ge 0 ]; do
    ed_fe_sq EFI_T EFI_T
    if [ "$_fi_i" -ne 2 ] && [ "$_fi_i" -ne 4 ]; then ed_fe_mul EFI_T EFI_T "$2"; fi
    _fi_i=$((_fi_i - 1))
  done
  ed_fe_copy "$1" EFI_T
}

ed_ge_pack_sh() {
  # ed_ge_pack_sh <out_arr_pfx> <pt_pfx> -> writes <out>_0..31
  ed_fe_inv_sh EGP_ZI "${2}Z"
  ed_fe_mul EGP_X "${2}X" EGP_ZI
  ed_fe_mul EGP_Y "${2}Y" EGP_ZI
  ed_load_a EGP_X
  O0=$A0;O1=$A1;O2=$A2;O3=$A3;O4=$A4;O5=$A5;O6=$A6;O7=$A7;O8=$A8;O9=$A9;O10=$A10;O11=$A11;O12=$A12;O13=$A13;O14=$A14;O15=$A15
  ed_fe_canon_o
  _gp_sgn=$(( (O0 & 1) << 7 ))
  ed_load_a EGP_Y
  O0=$A0;O1=$A1;O2=$A2;O3=$A3;O4=$A4;O5=$A5;O6=$A6;O7=$A7;O8=$A8;O9=$A9;O10=$A10;O11=$A11;O12=$A12;O13=$A13;O14=$A14;O15=$A15
  ed_fe_canon_o
  _gp_i=0
  for _gp_v in $O0 $O1 $O2 $O3 $O4 $O5 $O6 $O7 $O8 $O9 $O10 $O11 $O12 $O13 $O14 $O15; do
    eval "${1}_$((2*_gp_i))=$((_gp_v & 255)); ${1}_$((2*_gp_i+1))=$(((_gp_v >> 8) & 255))"
    _gp_i=$((_gp_i + 1))
  done
  eval "${1}_31=\$(( ${1}_31 | _gp_sgn ))"
}

ed_sc_reduce64_sh() {
  # ed_sc_reduce64_sh <out_32_pfx> <in_64_pfx> -> reduces 64-byte LE mod L
  _sr_i=0
  while [ "$_sr_i" -le 32 ]; do eval "EDAC_${_sr_i}=0"; _sr_i=$((_sr_i + 1)); done
  _sr_bit=511
  while [ "$_sr_bit" -ge 0 ]; do
    eval "_sr_cy=\$(( (${2}_$((_sr_bit >> 3)) >> (_sr_bit & 7)) & 1 ))"
    _sr_i=0
    while [ "$_sr_i" -le 32 ]; do
      eval "_sr_v=\$(( (EDAC_${_sr_i} << 1) | _sr_cy ))"
      eval "EDAC_${_sr_i}=\$((_sr_v & 255))"
      _sr_cy=$((_sr_v >> 8))
      _sr_i=$((_sr_i + 1))
    done
    _sr_ge=0
    if [ "$EDAC_32" -ne 0 ]; then
      _sr_ge=1
    else
      _sr_ge=1; _sr_i=31
      while [ "$_sr_i" -ge 0 ]; do
        eval "_sr_a=\$EDAC_${_sr_i}; _sr_l=\$EDL_${_sr_i}"
        if [ "$_sr_a" -ne "$_sr_l" ]; then [ "$_sr_a" -gt "$_sr_l" ] && _sr_ge=1 || _sr_ge=0; break; fi
        _sr_i=$((_sr_i - 1))
      done
    fi
    if [ "$_sr_ge" -eq 1 ]; then
      _sr_bw=0; _sr_i=0
      while [ "$_sr_i" -lt 32 ]; do
        eval "_sr_df=\$(( EDAC_${_sr_i} - EDL_${_sr_i} - _sr_bw ))"
        if [ "$_sr_df" -lt 0 ]; then _sr_df=$((_sr_df + 256)); _sr_bw=1; else _sr_bw=0; fi
        eval "EDAC_${_sr_i}=\$_sr_df"
        _sr_i=$((_sr_i + 1))
      done
      EDAC_32=$((EDAC_32 - _sr_bw))
    fi
    _sr_bit=$((_sr_bit - 1))
  done
  _sr_i=0
  while [ "$_sr_i" -lt 32 ]; do eval "${1}_${_sr_i}=\$EDAC_${_sr_i}"; _sr_i=$((_sr_i + 1)); done
}

ed25519_pubkey_pure_sh() {
  # Reads EDSD_0..31 -> writes EDPK_0..31, EDCA_0..31 (clamped a), EDPX_0..31 (prefix)
  ed_init_consts_sh
  _ek_i=0
  while [ "$_ek_i" -lt 32 ]; do eval "SHAB_${_ek_i}=\$EDSD_${_ek_i}"; _ek_i=$((_ek_i + 1)); done
  sha512_arr_pure_sh 32
  _ek_i=0
  while [ "$_ek_i" -lt 32 ]; do
    eval "EDCA_${_ek_i}=\$S5D_${_ek_i}; EDPX_${_ek_i}=\$S5D_$((32 + _ek_i))"
    _ek_i=$((_ek_i + 1))
  done
  EDCA_0=$((EDCA_0 & 248)); EDCA_31=$(((EDCA_31 & 127) | 64))
  ed_fe_copy EPTBX EDBX; ed_fe_copy EPTBY EDBY; ed_fe_one EPTBZ; ed_fe_mul EPTBT EPTBX EPTBY
  ed_ge_smul_sh EPTA EPTB EDCA
  ed_ge_pack_sh EDPK EPTA
}

ed25519_sign_pure_sh() {
  # Reads EDSD_0..31, EDMS_0..{mn-1} ($1=mn) -> writes EDSG_0..63
  _es_mn=$1
  ed25519_pubkey_pure_sh
  _es_i=0
  while [ "$_es_i" -lt 32 ]; do eval "SHAB_${_es_i}=\$EDPX_${_es_i}"; _es_i=$((_es_i + 1)); done
  _es_i=0
  while [ "$_es_i" -lt "$_es_mn" ]; do eval "SHAB_$((32 + _es_i))=\$EDMS_${_es_i}"; _es_i=$((_es_i + 1)); done
  sha512_arr_pure_sh $((32 + _es_mn))
  ed_sc_reduce64_sh EDRSC S5D
  ed_fe_copy EPTBX EDBX; ed_fe_copy EPTBY EDBY; ed_fe_one EPTBZ; ed_fe_mul EPTBT EPTBX EPTBY
  ed_ge_smul_sh EPTR EPTB EDRSC
  ed_ge_pack_sh EDSG EPTR
  _es_i=0
  while [ "$_es_i" -lt 32 ]; do eval "SHAB_${_es_i}=\$EDSG_${_es_i}; SHAB_$((32 + _es_i))=\$EDPK_${_es_i}"; _es_i=$((_es_i + 1)); done
  _es_i=0
  while [ "$_es_i" -lt "$_es_mn" ]; do eval "SHAB_$((64 + _es_i))=\$EDMS_${_es_i}"; _es_i=$((_es_i + 1)); done
  sha512_arr_pure_sh $((64 + _es_mn))
  ed_sc_reduce64_sh EDKSC S5D
  # S = (r + k * a) mod L
  _es_i=0
  while [ "$_es_i" -lt 32 ]; do eval "EDPR_${_es_i}=\$EDRSC_${_es_i}"; _es_i=$((_es_i + 1)); done
  while [ "$_es_i" -lt 64 ]; do eval "EDPR_${_es_i}=0"; _es_i=$((_es_i + 1)); done
  _es_i=0
  while [ "$_es_i" -lt 32 ]; do
    eval "_es_kv=\$EDKSC_${_es_i}"
    _es_j=0
    while [ "$_es_j" -lt 32 ]; do
      eval "_es_av=\$EDCA_${_es_j}; EDPR_$((_es_i + _es_j))=\$(( EDPR_$((_es_i + _es_j)) + _es_kv * _es_av ))"
      _es_j=$((_es_j + 1))
    done
    _es_i=$((_es_i + 1))
  done
  _es_cy=0; _es_i=0
  while [ "$_es_i" -lt 64 ]; do
    eval "_es_v=\$(( EDPR_${_es_i} + _es_cy ))"
    eval "EDPR_${_es_i}=\$((_es_v & 255))"
    _es_cy=$((_es_v >> 8))
    _es_i=$((_es_i + 1))
  done
  ed_sc_reduce64_sh EDSOUT EDPR
  _es_i=0
  while [ "$_es_i" -lt 32 ]; do eval "EDSG_$((32 + _es_i))=\$EDSOUT_${_es_i}"; _es_i=$((_es_i + 1)); done
}

call_builtin_crypto_io() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  # ---- High-Resolution & Monotonic Clocks (core) ----
  sys/time-ms)
    ac 0 0 || return 1
    _tm=""
    if command -v date >/dev/null 2>&1; then
      _tm=$(date +%s%3N 2>/dev/null || true)
      case $_tm in ''|*[!0-9]*) _tm="" ;; esac
    fi
    if [ -z "$_tm" ] && command -v python3 >/dev/null 2>&1; then
      _tm=$(python3 -I -W ignore -c 'import time; print(int(time.time()*1000))' 2>/dev/null || true)
      case $_tm in ''|*[!0-9]*) _tm="" ;; esac
    fi
    if [ -z "$_tm" ] && command -v date >/dev/null 2>&1; then
      _ts=$(date +%s 2>/dev/null || true)
      case $_ts in ''|*[!0-9]*) _tm="" ;; *) _tm=$((_ts * 1000)) ;; esac
    fi
    if [ -z "$_tm" ]; then
      rerr "sys/time-ms: date/python3 unavailable"; return 1
    fi
    mki "$_tm"; return 0
    ;;
  sys/mono-ms)
    ac 0 0 || return 1
    _mm=""
    if [ -r /proc/uptime ]; then
      IFS=' .' read -r _mm_s _mm_cs _mm_r < /proc/uptime 2>/dev/null || _mm_s=""
      case $_mm_s in ''|*[!0-9]*) _mm_s="" ;; esac
      case $_mm_cs in ''|*[!0-9]*) _mm_cs="0" ;; esac
      if [ -n "$_mm_s" ]; then
        _mm_cs=${_mm_cs#0}
        [ -z "$_mm_cs" ] && _mm_cs=0
        _mm=$((_mm_s * 1000 + _mm_cs * 10))
      fi
    fi
    if [ -z "$_mm" ] && command -v python3 >/dev/null 2>&1; then
      _mm=$(python3 -I -W ignore -c 'import time; print(int(time.monotonic()*1000))' 2>/dev/null || true)
      case $_mm in ''|*[!0-9]*) _mm="" ;; esac
    fi
    if [ -z "$_mm" ] && command -v date >/dev/null 2>&1; then
      _mm=$(date +%s%3N 2>/dev/null || true)
      case $_mm in
      ''|*[!0-9]*)
        _ts=$(date +%s 2>/dev/null || true)
        case $_ts in ''|*[!0-9]*) _mm="" ;; *) _mm=$((_ts * 1000)) ;; esac ;;
      esac
    fi
    if [ -z "$_mm" ]; then
      rerr "sys/mono-ms: monotonic clock unavailable"; return 1
    fi
    mki "$_mm"; return 0
    ;;

  # ---- NUL-Safe Binary Stdio (core) ----
  io/read-stdin-bytes)
    ac 0 1 || return 1
    _rb_lim=16777216
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" I || return 1; vget _rb_lim "$_v1"
      if [ "$_rb_lim" -lt 0 ] || [ "$_rb_lim" -gt 16777216 ]; then
        rerr "io/read-stdin-bytes: max-bytes must be 0..16777216"; return 1
      fi
    fi
    if { command -v od >/dev/null 2>&1 || command -v python3 >/dev/null 2>&1; } && mk_priv_tmpdir_sh "shimu_inb_"; then
      _rb_dir=$RET
      _rb_out="${_rb_dir}/in"
      _rb_done="${_rb_dir}/done"
      _rb_cap=$((_rb_lim + 1))
      exec 9<&0
      if command -v head >/dev/null 2>&1; then
        ( trap '' INT HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; head -c "$_rb_cap" > "$_rb_out" 2>/dev/null; : > "$_rb_done" ) <&9 9<&- 2>/dev/null &
      elif command -v python3 >/dev/null 2>&1; then
        ( trap '' INT HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; python3 -I -W ignore -c 'import sys; d=sys.stdin.buffer.read(int(sys.argv[1])); open(sys.argv[2],"wb").write(d)' "$_rb_cap" "$_rb_out" 2>/dev/null; : > "$_rb_done" ) <&9 9<&- 2>/dev/null &
      else
        ( trap '' INT HUP USR1 USR2 2>/dev/null || true; ipc_close_in_subshell_sh; cat > "$_rb_out" 2>/dev/null; : > "$_rb_done" ) <&9 9<&- 2>/dev/null &
      fi
      _rb_pid=$!
      exec 9<&-
      push_sp
      eval "F${SP}_rd=\$_rb_dir; F${SP}_ro=\$_rb_out; F${SP}_rf=\$_rb_done; F${SP}_rp=\$_rb_pid; F${SP}_rl=\$_rb_lim; F${SP}_re=\$_benv"
      while :; do
        eval "_rb_p=\$F${SP}_rp; _rb_f=\$F${SP}_rf; _rb_e=\$F${SP}_re"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          if ! dispatch_pending_signals_sh "$_rb_e"; then
            eval "_rb_p=\$F${SP}_rp; _rb_d=\$F${SP}_rd"
            kill -9 "$_rb_p" 2>/dev/null || true; wait "$_rb_p" 2>/dev/null || true
            rm -rf -- "$_rb_d" 2>/dev/null || /bin/rm -rf -- "$_rb_d" 2>/dev/null || true
            pop_sp; return 1
          fi
        fi
        if [ -f "$_rb_f" ] || ! kill -0 "$_rb_p" 2>/dev/null; then break; fi
        sleep_short_20ms_sh
      done
      eval "_rb_p=\$F${SP}_rp; _rb_d=\$F${SP}_rd; _rb_o=\$F${SP}_ro; _rb_lim=\$F${SP}_rl; _rb_e=\$F${SP}_re"
      wait "$_rb_p" 2>/dev/null || true
      if command -v od >/dev/null 2>&1; then
        _rb_raw=$(od -An -t u1 -v < "$_rb_o" 2>/dev/null) || _rb_raw=""
      else
        _rb_raw=$(python3 -I -W ignore -c 'import sys; print(" ".join(str(b) for b in open(sys.argv[1],"rb").read()))' "$_rb_o" 2>/dev/null) || _rb_raw=""
      fi
      rm -rf -- "$_rb_d" 2>/dev/null || /bin/rm -rf -- "$_rb_d" 2>/dev/null || true
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        eval "F${SP}_rraw=\$_rb_raw"
        if ! dispatch_pending_signals_sh "$_rb_e"; then pop_sp; return 1; fi
        eval "_rb_raw=\$F${SP}_rraw; _rb_lim=\$F${SP}_rl"
      fi
      pop_sp
      mkl; _rb_l=$RET; _rb_cnt=0
      for _rb_b in $_rb_raw; do
        _rb_cnt=$((_rb_cnt + 1))
        if [ "$_rb_cnt" -gt "$_rb_lim" ]; then
          rerr "io/read-stdin-bytes: input exceeds limit (${_rb_lim} bytes)"; return 1
        fi
        lpushi "$_rb_l" "$_rb_b"
      done
      RET=$_rb_l; return 0
    fi
    rerr "io/read-stdin-bytes: binary stdin reader (od or python3) unavailable"; return 1
    ;;
  io/write-stdout-bytes|io/write-stderr-bytes)
    ac 1 1 || return 1
    get_v1; rt "$_v1" L || return 1
    if [ "$_bn" = "io/write-stdout-bytes" ] && [ "${SHIMU_JSON_OUT:-0}" -eq 1 ]; then
      rerr "io/write-stdout-bytes: cannot write raw binary stdout in --json mode"; return 1
    fi
    llen _wb_n "$_v1"
    _wb_i=0
    while [ "$_wb_i" -lt "$_wb_n" ]; do
      lget _wb_el "$_v1" "$_wb_i"
      rt "$_wb_el" I || return 1
      vget _wb_b "$_wb_el"
      if [ "$_wb_b" -lt 0 ] || [ "$_wb_b" -gt 255 ]; then
        rerr "$_bn: byte value out of range (0..255)"; return 1
      fi
      _wb_i=$((_wb_i + 1))
    done
    trap '' PIPE 2>/dev/null || true
    _wb_ok=1
    _wb_i=0; _wb_fmt=""
    while [ "$_wb_i" -lt "$_wb_n" ]; do
      lget _wb_el "$_v1" "$_wb_i"
      vget _wb_b "$_wb_el"
      byte_to_oct3_sh "$_wb_b"
      _wb_fmt="${_wb_fmt}${RET}"
      _wb_i=$((_wb_i + 1))
      if [ $((_wb_i % 256)) -eq 0 ] || [ "$_wb_i" -eq "$_wb_n" ]; then
        if [ "$_bn" = "io/write-stderr-bytes" ]; then
          if ! printf "$_wb_fmt" >&2 2>/dev/null; then _wb_ok=0; break; fi
        else
          if ! printf "$_wb_fmt" 2>/dev/null; then _wb_ok=0; break; fi
        fi
        _wb_fmt=""
      fi
    done
    trap - PIPE 2>/dev/null || true
    if [ "$_wb_ok" -ne 1 ]; then
      rerr "$_bn: write failed"; return 1
    fi
    mki "$_wb_n"; return 0
    ;;

  # ---- CSPRNG, HKDF-SHA256, ChaCha20-Poly1305 AEAD & Ed25519 Sign ----
  crypto/random-bytes)
    r1 I || return 1
    vget _cr_n "$_v1"
    if [ "$_cr_n" -lt 0 ] || [ "$_cr_n" -gt 65536 ]; then
      rerr "crypto/random-bytes: length must be 0..65536"; return 1
    fi
    if ! csprng_fill_arr_sh "$_cr_n" CRND; then
      rerr "crypto/random-bytes: CSPRNG unavailable"; return 1
    fi
    mkl; _cr_l=$RET; _cr_i=0
    while [ "$_cr_i" -lt "$_cr_n" ]; do
      eval "lpushi \"\$_cr_l\" \"\$CRND_${_cr_i}\""
      _cr_i=$((_cr_i + 1))
    done
    RET=$_cr_l; return 0
    ;;
  crypto/hkdf-sha256)
    ac 4 4 || return 1
    req_cap "crypto-hash" || return 1
    lget _v1 "$_al" 0; lget _v2 "$_al" 1; lget _v3 "$_al" 2; lget _v4 "$_al" 3
    rt "$_v1" L || return 1; rt "$_v2" L || return 1; rt "$_v3" L || return 1; rt "$_v4" I || return 1
    vget _hk_len "$_v4"
    if [ "$_hk_len" -lt 0 ] || [ "$_hk_len" -gt 8160 ]; then
      rerr "crypto/hkdf-sha256: length must be 0..8160"; return 1
    fi
    b64_read_byte_list_sh "crypto/hkdf-sha256" "$_v1" "HKIKM" || return 1; _hk_in=$RET
    b64_read_byte_list_sh "crypto/hkdf-sha256" "$_v2" "HKSAL" || return 1; _hk_sn=$RET
    b64_read_byte_list_sh "crypto/hkdf-sha256" "$_v3" "HKINF" || return 1; _hk_fn=$RET
    if [ "$_hk_len" -eq 0 ]; then mkl; return 0; fi
    # Extract: PRK = HMAC-SHA256(salt or 32 zeros, ikm)
    if [ "$_hk_sn" -gt 0 ]; then
      _hk_i=0; while [ "$_hk_i" -lt "$_hk_sn" ]; do eval "SHAB_${_hk_i}=\$HKSAL_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
      _hk_kn=$_hk_sn
    else
      _hk_i=0; while [ "$_hk_i" -lt 32 ]; do eval "SHAB_${_hk_i}=0"; _hk_i=$((_hk_i + 1)); done
      _hk_kn=32
    fi
    _hk_i=0; while [ "$_hk_i" -lt "$_hk_in" ]; do eval "HMB_${_hk_i}=\$HKIKM_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
    hmac_arr_sh sha256_bytes_sh 32 "$_hk_kn" "$_hk_in"
    _hk_i=0; while [ "$_hk_i" -lt 32 ]; do eval "HKPRK_${_hk_i}=\$SHAD_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
    # Expand
    mkl; _hk_out=$RET; _hk_w=0; _hk_pn=0; _hk_ctr=1
    while [ "$_hk_w" -lt "$_hk_len" ]; do
      _hk_i=0; while [ "$_hk_i" -lt 32 ]; do eval "SHAB_${_hk_i}=\$HKPRK_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
      _hk_i=0; while [ "$_hk_i" -lt "$_hk_pn" ]; do eval "HMB_${_hk_i}=\$HKPV_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
      _hk_i=0; while [ "$_hk_i" -lt "$_hk_fn" ]; do eval "HMB_$((_hk_pn + _hk_i))=\$HKINF_${_hk_i}"; _hk_i=$((_hk_i + 1)); done
      eval "HMB_$((_hk_pn + _hk_fn))=\$_hk_ctr"
      hmac_arr_sh sha256_bytes_sh 32 32 $((_hk_pn + _hk_fn + 1))
      _hk_pn=32; _hk_ctr=$((_hk_ctr + 1))
      _hk_i=0
      while [ "$_hk_i" -lt 32 ]; do
        eval "_hk_b=\$SHAD_${_hk_i}; HKPV_${_hk_i}=\$_hk_b"
        if [ "$_hk_w" -lt "$_hk_len" ]; then lpushi "$_hk_out" "$_hk_b"; _hk_w=$((_hk_w + 1)); fi
        _hk_i=$((_hk_i + 1))
      done
    done
    RET=$_hk_out; return 0
    ;;
  crypto/pbkdf2-sha256)
    ac 4 4 || return 1
    req_cap "crypto-hash" || return 1
    lget _v1 "$_al" 0; lget _v2 "$_al" 1; lget _v3 "$_al" 2; lget _v4 "$_al" 3
    rt "$_v3" I || return 1; rt "$_v4" I || return 1
    vget _pb_it "$_v3"; vget _pb_len "$_v4"
    if [ "$_pb_it" -lt 1 ] || [ "$_pb_it" -gt 1000000 ]; then
      rerr "crypto/pbkdf2-sha256: iterations must be 1..1000000"; return 1
    fi
    if [ "$_pb_len" -lt 0 ] || [ "$_pb_len" -gt 8160 ]; then
      rerr "crypto/pbkdf2-sha256: length must be 0..8160"; return 1
    fi
    vtype _pb_t1 "$_v1"
    if [ "$_pb_t1" = "S" ]; then
      vget _pb_ps "$_v1"; _pb_pn=0; _pb_r=$_pb_ps
      while [ -n "$_pb_r" ]; do
        _pb_tl=${_pb_r#?}; _pb_ch=${_pb_r%"$_pb_tl"}; _pb_r=$_pb_tl
        ord_byte_sh "$_pb_ch"; eval "PBP_${_pb_pn}=\$RET"; _pb_pn=$((_pb_pn + 1))
      done
    elif [ "$_pb_t1" = "L" ]; then
      b64_read_byte_list_sh "crypto/pbkdf2-sha256" "$_v1" "PBP" || return 1; _pb_pn=$RET
    else
      rerr "crypto/pbkdf2-sha256: password must be byte list or str"; return 1
    fi
    vtype _pb_t2 "$_v2"
    if [ "$_pb_t2" = "S" ]; then
      vget _pb_ss "$_v2"; _pb_sn=0; _pb_r=$_pb_ss
      while [ -n "$_pb_r" ]; do
        _pb_tl=${_pb_r#?}; _pb_ch=${_pb_r%"$_pb_tl"}; _pb_r=$_pb_tl
        ord_byte_sh "$_pb_ch"; eval "PBS_${_pb_sn}=\$RET"; _pb_sn=$((_pb_sn + 1))
      done
    elif [ "$_pb_t2" = "L" ]; then
      b64_read_byte_list_sh "crypto/pbkdf2-sha256" "$_v2" "PBS" || return 1; _pb_sn=$RET
    else
      rerr "crypto/pbkdf2-sha256: salt must be byte list or str"; return 1
    fi
    if [ "$_pb_len" -eq 0 ]; then mkl; return 0; fi
    if command -v python3 >/dev/null 2>&1 && mk_priv_tmpdir_sh "shimu_pbk_"; then
      _pb_td=$RET; _pb_pf="${_pb_td}/p"; _pb_sf="${_pb_td}/s"
      _pb_i=0; while [ "$_pb_i" -lt "$_pb_pn" ]; do eval "SHAB_${_pb_i}=\$PBP_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
      _pb_ok=0
      if gz_write_bin_sh "$_pb_pn" "$_pb_pf"; then
        _pb_i=0; while [ "$_pb_i" -lt "$_pb_sn" ]; do eval "SHAB_${_pb_i}=\$PBS_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
        if gz_write_bin_sh "$_pb_sn" "$_pb_sf"; then
          _pb_py=$(python3 -I -W ignore -c 'import hashlib,sys
p=open(sys.argv[1],"rb").read()
s=open(sys.argv[2],"rb").read()
dk=hashlib.pbkdf2_hmac("sha256",p,s,int(sys.argv[3]),int(sys.argv[4]))
print(" ".join(str(b) for b in dk))' "$_pb_pf" "$_pb_sf" "$_pb_it" "$_pb_len" 2>/dev/null) && _pb_ok=1
        fi
      fi
      rm -rf -- "$_pb_td" 2>/dev/null || /bin/rm -rf -- "$_pb_td" 2>/dev/null || true
      if [ "$_pb_ok" -eq 1 ]; then
        mkl; _pb_out=$RET
        for _pb_b in $_pb_py; do lpushi "$_pb_out" "$_pb_b"; done
        RET=$_pb_out; return 0
      fi
    fi
    # Pure POSIX sh RFC 2898 fallback
    mkl; _pb_out=$RET; _pb_w=0; _pb_blk=1
    while [ "$_pb_w" -lt "$_pb_len" ]; do
      _pb_i=0; while [ "$_pb_i" -lt "$_pb_pn" ]; do eval "SHAB_${_pb_i}=\$PBP_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
      _pb_i=0; while [ "$_pb_i" -lt "$_pb_sn" ]; do eval "HMB_${_pb_i}=\$PBS_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
      eval "HMB_${_pb_sn}=\$(( (_pb_blk >> 24) & 255 ))"
      eval "HMB_$((_pb_sn + 1))=\$(( (_pb_blk >> 16) & 255 ))"
      eval "HMB_$((_pb_sn + 2))=\$(( (_pb_blk >> 8) & 255 ))"
      eval "HMB_$((_pb_sn + 3))=\$(( _pb_blk & 255 ))"
      hmac_arr_sh sha256_bytes_sh 32 "$_pb_pn" $((_pb_sn + 4))
      _pb_i=0; while [ "$_pb_i" -lt 32 ]; do eval "PBU_${_pb_i}=\$SHAD_${_pb_i}; PBT_${_pb_i}=\$SHAD_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
      _pb_c=1
      while [ "$_pb_c" -lt "$_pb_it" ]; do
        _pb_i=0; while [ "$_pb_i" -lt "$_pb_pn" ]; do eval "SHAB_${_pb_i}=\$PBP_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
        _pb_i=0; while [ "$_pb_i" -lt 32 ]; do eval "HMB_${_pb_i}=\$PBU_${_pb_i}"; _pb_i=$((_pb_i + 1)); done
        hmac_arr_sh sha256_bytes_sh 32 "$_pb_pn" 32
        _pb_i=0
        while [ "$_pb_i" -lt 32 ]; do
          eval "PBU_${_pb_i}=\$SHAD_${_pb_i}; PBT_${_pb_i}=\$(( PBT_${_pb_i} ^ SHAD_${_pb_i} ))"
          _pb_i=$((_pb_i + 1))
        done
        _pb_c=$((_pb_c + 1))
      done
      _pb_i=0
      while [ "$_pb_i" -lt 32 ] && [ "$_pb_w" -lt "$_pb_len" ]; do
        eval "_pb_b=\$PBT_${_pb_i}"
        lpushi "$_pb_out" "$_pb_b"
        _pb_w=$((_pb_w + 1)); _pb_i=$((_pb_i + 1))
      done
      _pb_blk=$((_pb_blk + 1))
    done
    RET=$_pb_out; return 0
    ;;
  crypto/aead-encrypt|crypto/aead-decrypt)
    ac 3 4 || return 1
    lget _v1 "$_al" 0; lget _v2 "$_al" 1; lget _v3 "$_al" 2
    rt "$_v1" L || return 1; rt "$_v2" L || return 1; rt "$_v3" L || return 1
    if [ "$_ac" -eq 4 ]; then lget _v4 "$_al" 3; rt "$_v4" L || return 1; fi
    _ae_enc=0; [ "$_bn" = "crypto/aead-encrypt" ] && _ae_enc=1
    b64_read_byte_list_sh "$_bn" "$_v1" "AEADK" || return 1; _ae_kn=$RET
    b64_read_byte_list_sh "$_bn" "$_v2" "AEADN" || return 1; _ae_nn=$RET
    b64_read_byte_list_sh "$_bn" "$_v3" "AEADD" || return 1; _ae_dn=$RET
    _ae_an=0
    if [ "$_ac" -eq 4 ]; then
      b64_read_byte_list_sh "$_bn" "$_v4" "AEADA" || return 1; _ae_an=$RET
    fi
    if [ "$_ae_kn" -ne 32 ]; then rerr "${_bn}: key must be 32 bytes"; return 1; fi
    if [ "$_ae_nn" -ne 12 ]; then rerr "${_bn}: nonce must be 12 bytes"; return 1; fi
    _ae_max=16777216; [ "$_ae_enc" -eq 0 ] && _ae_max=16777232
    if [ "$_ae_dn" -gt "$_ae_max" ] || [ "$_ae_an" -gt 16777216 ]; then
      rerr "${_bn}: input exceeds 16 MiB limit"; return 1
    fi
    if [ "$_ae_enc" -eq 0 ] && [ "$_ae_dn" -lt 16 ]; then
      rerr "crypto/aead-decrypt: authentication failed"; return 1
    fi
    # Fast Python 3 stdlib-only exact RFC 8439 path when available (handles large payloads quickly)
    if command -v python3 >/dev/null 2>&1 && mk_priv_tmpdir_sh "shimu_aead_"; then
      _ae_td=$RET
      _ae_kh=""; _ae_i=0; while [ "$_ae_i" -lt 32 ]; do eval "_ae_b=\$AEADK_${_ae_i}"; byte_to_hex2_sh "$_ae_b"; _ae_kh="${_ae_kh}${RET}"; _ae_i=$((_ae_i + 1)); done
      _ae_nh=""; _ae_i=0; while [ "$_ae_i" -lt 12 ]; do eval "_ae_b=\$AEADN_${_ae_i}"; byte_to_hex2_sh "$_ae_b"; _ae_nh="${_ae_nh}${RET}"; _ae_i=$((_ae_i + 1)); done
      _ae_df="${_ae_td}/data"; _ae_af="${_ae_td}/aad"; _ae_of="${_ae_td}/out"
      _ae_i=0; while [ "$_ae_i" -lt "$_ae_dn" ]; do eval "SHAB_${_ae_i}=\$AEADD_${_ae_i}"; _ae_i=$((_ae_i + 1)); done
      _ae_w1=0; gz_write_bin_sh "$_ae_dn" "$_ae_df" && _ae_w1=1
      _ae_i=0; while [ "$_ae_i" -lt "$_ae_an" ]; do eval "SHAB_${_ae_i}=\$AEADA_${_ae_i}"; _ae_i=$((_ae_i + 1)); done
      _ae_w2=0; [ "$_ae_w1" -eq 1 ] && gz_write_bin_sh "$_ae_an" "$_ae_af" && _ae_w2=1
      if [ "$_ae_w2" -eq 1 ]; then
        _ae_pr=$(printf '%s %s\n' "$_ae_kh" "$_ae_nh" | python3 -I -W ignore -c '
import hmac, struct, sys
mode, df, af, of = sys.argv[1:]
kh, nh = sys.stdin.readline().strip().split()
key = bytes.fromhex(kh); nonce = bytes.fromhex(nh)
with open(df, "rb") as f: data = f.read()
with open(af, "rb") as f: aad = f.read()
def rotl(v, n): return ((v << n) | (v >> (32 - n))) & 0xffffffff
def qr(s, a, b, c, d):
    s[a]=(s[a]+s[b])&0xffffffff; s[d]=rotl(s[d]^s[a],16)
    s[c]=(s[c]+s[d])&0xffffffff; s[b]=rotl(s[b]^s[c],12)
    s[a]=(s[a]+s[b])&0xffffffff; s[d]=rotl(s[d]^s[a],8)
    s[c]=(s[c]+s[d])&0xffffffff; s[b]=rotl(s[b]^s[c],7)
def block(ctr):
    st = list(struct.unpack("<4I8II3I", b"expand 32-byte k" + key + struct.pack("<I", ctr) + nonce))
    wk = list(st)
    for _ in range(10):
        qr(wk,0,4,8,12); qr(wk,1,5,9,13); qr(wk,2,6,10,14); qr(wk,3,7,11,15)
        qr(wk,0,5,10,15); qr(wk,1,6,11,12); qr(wk,2,7,8,13); qr(wk,3,4,9,14)
    return struct.pack("<16I", *((wk[i]+st[i])&0xffffffff for i in range(16)))
def cc20(src, ctr):
    out = bytearray(len(src)); pos = 0
    while pos < len(src):
        ks = block(ctr); ctr += 1
        n = min(64, len(src) - pos)
        for i in range(n): out[pos + i] = src[pos + i] ^ ks[i]
        pos += n
    return bytes(out)
def poly(otk, ad, ct):
    r = int.from_bytes(otk[:16], "little") & 0x0ffffffc0ffffffc0ffffffc0fffffff
    s = int.from_bytes(otk[16:32], "little")
    P = (1 << 130) - 5; acc = 0
    def feed(b):
        nonlocal acc
        for i in range(0, len(b), 16):
            blk = b[i:i+16]
            if len(blk) < 16: blk = blk + b"\x00" * (16 - len(blk))
            acc = ((acc + int.from_bytes(blk + b"\x01", "little")) * r) % P
    if ad: feed(ad)
    if ct: feed(ct)
    lens = struct.pack("<QQ", len(ad), len(ct))
    acc = ((acc + int.from_bytes(lens + b"\x01", "little")) * r) % P
    return ((acc + s) & ((1 << 128) - 1)).to_bytes(16, "little")
otk = block(0)
if mode == "1":
    ct = cc20(data, 1)
    tag = poly(otk, aad, ct)
    with open(of, "w") as f: f.write(" ".join(str(b) for b in (ct + tag)))
    print("OK")
else:
    ct, tag = data[:-16], data[-16:]
    exp = poly(otk, aad, ct)
    if not hmac.compare_digest(exp, tag):
        print("AUTH")
    else:
        with open(of, "w") as f: f.write(" ".join(str(b) for b in cc20(ct, 1)))
        print("OK")
' "$_ae_enc" "$_ae_df" "$_ae_af" "$_ae_of" 2>/dev/null || true)
        if [ "$_ae_pr" = "AUTH" ]; then
          rm -rf -- "$_ae_td" 2>/dev/null || /bin/rm -rf -- "$_ae_td" 2>/dev/null || true
          rerr "crypto/aead-decrypt: authentication failed"; return 1
        elif [ "$_ae_pr" = "OK" ]; then
          read_file_exact "$_ae_of"; _ae_raw=$RET
          rm -rf -- "$_ae_td" 2>/dev/null || /bin/rm -rf -- "$_ae_td" 2>/dev/null || true
          mkl; _ae_ol=$RET
          for _ae_b in $_ae_raw; do lpushi "$_ae_ol" "$_ae_b"; done
          RET=$_ae_ol; return 0
        fi
      fi
      rm -rf -- "$_ae_td" 2>/dev/null || /bin/rm -rf -- "$_ae_td" 2>/dev/null || true
    fi
    # 100% Pure POSIX sh fallback (zero PATH!)
    _ae_i=0
    while [ "$_ae_i" -lt 8 ]; do
      eval "CC20K_${_ae_i}=\$(( AEADK_$((4*_ae_i)) | (AEADK_$((4*_ae_i+1))<<8) | (AEADK_$((4*_ae_i+2))<<16) | (AEADK_$((4*_ae_i+3))<<24) ))"
      _ae_i=$((_ae_i + 1))
    done
    _ae_i=0
    while [ "$_ae_i" -lt 3 ]; do
      eval "CC20N_${_ae_i}=\$(( AEADN_$((4*_ae_i)) | (AEADN_$((4*_ae_i+1))<<8) | (AEADN_$((4*_ae_i+2))<<16) | (AEADN_$((4*_ae_i+3))<<24) ))"
      _ae_i=$((_ae_i + 1))
    done
    if [ "$_ae_enc" -eq 1 ]; then
      _ae_pos=0; _ae_ctr=1
      while [ "$_ae_pos" -lt "$_ae_dn" ]; do
        cc20_block_pure_sh "$_ae_ctr"; _ae_ctr=$((_ae_ctr + 1))
        _ae_j=0
        while [ "$_ae_j" -lt 64 ] && [ $((_ae_pos + _ae_j)) -lt "$_ae_dn" ]; do
          eval "AEADC_$((_ae_pos + _ae_j))=\$(( AEADD_$((_ae_pos + _ae_j)) ^ CC20O_${_ae_j} ))"
          _ae_j=$((_ae_j + 1))
        done
        _ae_pos=$((_ae_pos + 64))
      done
      aead_poly1305_tag_pure_sh "$_ae_an" "$_ae_dn"
      mkl; _ae_ol=$RET; _ae_i=0
      while [ "$_ae_i" -lt "$_ae_dn" ]; do eval "lpushi \"\$_ae_ol\" \"\$AEADC_${_ae_i}\""; _ae_i=$((_ae_i + 1)); done
      _ae_i=0
      while [ "$_ae_i" -lt 16 ]; do eval "lpushi \"\$_ae_ol\" \"\$PLTAG_${_ae_i}\""; _ae_i=$((_ae_i + 1)); done
      RET=$_ae_ol; return 0
    else
      _ae_cn=$((_ae_dn - 16))
      _ae_i=0
      while [ "$_ae_i" -lt "$_ae_cn" ]; do eval "AEADC_${_ae_i}=\$AEADD_${_ae_i}"; _ae_i=$((_ae_i + 1)); done
      aead_poly1305_tag_pure_sh "$_ae_an" "$_ae_cn"
      _ae_diff=0; _ae_i=0
      while [ "$_ae_i" -lt 16 ]; do
        eval "_ae_diff=\$(( _ae_diff | (PLTAG_${_ae_i} ^ AEADD_$((_ae_cn + _ae_i))) ))"
        _ae_i=$((_ae_i + 1))
      done
      if [ "$_ae_diff" -ne 0 ]; then
        rerr "crypto/aead-decrypt: authentication failed"; return 1
      fi
      mkl; _ae_ol=$RET; _ae_pos=0; _ae_ctr=1
      while [ "$_ae_pos" -lt "$_ae_cn" ]; do
        cc20_block_pure_sh "$_ae_ctr"; _ae_ctr=$((_ae_ctr + 1))
        _ae_j=0
        while [ "$_ae_j" -lt 64 ] && [ $((_ae_pos + _ae_j)) -lt "$_ae_cn" ]; do
          eval "_ae_pb=\$(( AEADC_$((_ae_pos + _ae_j)) ^ CC20O_${_ae_j} ))"
          lpushi "$_ae_ol" "$_ae_pb"
          _ae_j=$((_ae_j + 1))
        done
        _ae_pos=$((_ae_pos + 64))
      done
      RET=$_ae_ol; return 0
    fi
    ;;
  crypto/ed25519-keypair)
    ac 0 1 || return 1
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" L || return 1
      b64_read_byte_list_sh "crypto/ed25519-keypair" "$_v1" "EDSD" || return 1
      if [ "$RET" -ne 32 ]; then rerr "crypto/ed25519-keypair: seed must be 32 bytes"; return 1; fi
    else
      if ! csprng_fill_arr_sh 32 EDSD; then
        rerr "crypto/ed25519-keypair: CSPRNG unavailable"; return 1
      fi
    fi
    _ek_done=0
    if command -v python3 >/dev/null 2>&1; then
      _ek_sh=""; _ek_i=0; while [ "$_ek_i" -lt 32 ]; do eval "_ek_b=\$EDSD_${_ek_i}"; byte_to_hex2_sh "$_ek_b"; _ek_sh="${_ek_sh}${RET}"; _ek_i=$((_ek_i + 1)); done
      _ek_ph=$(printf '%s\n' "$_ek_sh" | python3 -I -W ignore -c '
import hashlib, sys
seed = bytes.fromhex(sys.stdin.readline().strip())
p = (1 << 255) - 19
d = (-121665 * pow(121666, p - 2, p)) % p
def padd(P, Q):
    x1,y1,z1,t1 = P; x2,y2,z2,t2 = Q
    A = ((y1-x1)*(y2-x2))%p; B = ((y1+x1)*(y2+x2))%p
    C = (t1*2*d*t2)%p; D = (2*z1*z2)%p
    E,F,G,H = (B-A)%p, (D-C)%p, (D+C)%p, (B+A)%p
    return ((E*F)%p, (G*H)%p, (F*G)%p, (E*H)%p)
def smul(P, s):
    R = (0,1,1,0); Q = P
    while s > 0:
        if s & 1: R = padd(R, Q)
        Q = padd(Q, Q); s >>= 1
    return R
def pack(P):
    zi = pow(P[2], p - 2, p); x = (P[0]*zi)%p; y = (P[1]*zi)%p
    b = bytearray(y.to_bytes(32, "little"))
    if x & 1: b[31] |= 0x80
    return bytes(b)
h = bytearray(hashlib.sha512(seed).digest())
h[0] &= 248; h[31] &= 127; h[31] |= 64
a = int.from_bytes(h[:32], "little")
By = (4 * pow(5, p - 2, p)) % p
Bx = 15112221349535400772501151409588531511454012693041857206046113283949847762202
print(pack(smul((Bx, By, 1, (Bx*By)%p), a)).hex())
' 2>/dev/null || true)
      if [ "${#_ek_ph}" -eq 64 ]; then
        hex_to_byte_list_sh "$_ek_ph"; _ek_pl=$RET
        _ek_done=1
      fi
    fi
    if [ "$_ek_done" -eq 0 ]; then
      ed25519_pubkey_pure_sh
      mkl; _ek_pl=$RET; _ek_i=0
      while [ "$_ek_i" -lt 32 ]; do eval "lpushi \"\$_ek_pl\" \"\$EDPK_${_ek_i}\""; _ek_i=$((_ek_i + 1)); done
    fi
    mkl; _ek_sl=$RET; _ek_i=0
    while [ "$_ek_i" -lt 32 ]; do eval "lpushi \"\$_ek_sl\" \"\$EDSD_${_ek_i}\""; _ek_i=$((_ek_i + 1)); done
    mkm; _ek_m=$RET
    mput "$_ek_m" "seed" "$_ek_sl"
    mput "$_ek_m" "public" "$_ek_pl"
    RET=$_ek_m; return 0
    ;;
  crypto/ed25519-sign)
    ac 2 2 || return 1
    get_v12; rt "$_v1" L || return 1; rt "$_v2" L || return 1
    b64_read_byte_list_sh "crypto/ed25519-sign" "$_v1" "EDSD" || return 1; _es_sn=$RET
    b64_read_byte_list_sh "crypto/ed25519-sign" "$_v2" "EDMS" || return 1; _es_mn=$RET
    if [ "$_es_sn" -ne 32 ]; then rerr "crypto/ed25519-sign: seed must be 32 bytes"; return 1; fi
    if command -v python3 >/dev/null 2>&1 && mk_priv_tmpdir_sh "shimu_eds_"; then
      _es_md=$RET; _es_mf="${_es_md}/msg"
      _es_sh=""; _es_i=0; while [ "$_es_i" -lt 32 ]; do eval "_es_b=\$EDSD_${_es_i}"; byte_to_hex2_sh "$_es_b"; _es_sh="${_es_sh}${RET}"; _es_i=$((_es_i + 1)); done
      _es_i=0; while [ "$_es_i" -lt "$_es_mn" ]; do eval "SHAB_${_es_i}=\$EDMS_${_es_i}"; _es_i=$((_es_i + 1)); done
      if gz_write_bin_sh "$_es_mn" "$_es_mf"; then
        _es_gh=$(printf '%s\n' "$_es_sh" | python3 -I -W ignore -c '
import hashlib, sys
seed = bytes.fromhex(sys.stdin.readline().strip())
with open(sys.argv[1], "rb") as f: msg = f.read()
p = (1 << 255) - 19
L = (1 << 252) + 27742317777372353535851937790883648493
d = (-121665 * pow(121666, p - 2, p)) % p
def padd(P, Q):
    x1,y1,z1,t1 = P; x2,y2,z2,t2 = Q
    A = ((y1-x1)*(y2-x2))%p; B = ((y1+x1)*(y2+x2))%p
    C = (t1*2*d*t2)%p; D = (2*z1*z2)%p
    E,F,G,H = (B-A)%p, (D-C)%p, (D+C)%p, (B+A)%p
    return ((E*F)%p, (G*H)%p, (F*G)%p, (E*H)%p)
def smul(P, s):
    R = (0,1,1,0); Q = P
    while s > 0:
        if s & 1: R = padd(R, Q)
        Q = padd(Q, Q); s >>= 1
    return R
def pack(P):
    zi = pow(P[2], p - 2, p); x = (P[0]*zi)%p; y = (P[1]*zi)%p
    b = bytearray(y.to_bytes(32, "little"))
    if x & 1: b[31] |= 0x80
    return bytes(b)
By = (4 * pow(5, p - 2, p)) % p
Bx = 15112221349535400772501151409588531511454012693041857206046113283949847762202
B = (Bx, By, 1, (Bx*By)%p)
h = bytearray(hashlib.sha512(seed).digest())
pfx = bytes(h[32:])
h[0] &= 248; h[31] &= 127; h[31] |= 64
a = int.from_bytes(h[:32], "little")
A = pack(smul(B, a))
r = int.from_bytes(hashlib.sha512(pfx + msg).digest(), "little") % L
R = pack(smul(B, r))
k = int.from_bytes(hashlib.sha512(R + A + msg).digest(), "little") % L
S = ((r + k * a) % L).to_bytes(32, "little")
print((R + S).hex())
' "$_es_mf" 2>/dev/null || true)
        rm -rf -- "$_es_md" 2>/dev/null || /bin/rm -rf -- "$_es_md" 2>/dev/null || true
        if [ "${#_es_gh}" -eq 128 ]; then
          hex_to_byte_list_sh "$_es_gh"; return 0
        fi
      else
        rm -rf -- "$_es_md" 2>/dev/null || /bin/rm -rf -- "$_es_md" 2>/dev/null || true
      fi
    fi
    ed25519_sign_pure_sh "$_es_mn"
    mkl; _es_ol=$RET; _es_i=0
    while [ "$_es_i" -lt 64 ]; do eval "lpushi \"\$_es_ol\" \"\$EDSG_${_es_i}\""; _es_i=$((_es_i + 1)); done
    RET=$_es_ol; return 0
    ;;
  *)
    return 127
    ;;
  esac
}
