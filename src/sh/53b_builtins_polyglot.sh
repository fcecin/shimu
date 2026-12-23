# @doc-module Polyglot Superpowers: Assets, c/run, SHA-512 & Ed25519
# @doc-desc Embedded virtual asset reader for --bundle executables, content-cached native C99 snippet compilation/execution (c/run), pure-core FIPS 180-4 SHA-512, and RFC 8032 Ed25519 signature verification.
# @doc-c-peer src/c/29d_builtins_polyglot.c
#
# @doc-group Bundled Virtual Assets & Native C99 Runner
# @doc-note Read files/bytes baked into standalone bundles (core) and compile/cache/execute inline C99 programs on demand (c-compiler + exec + fs-write) with SHA-256 build caching.
# @doc-fns self/assets self/asset-read self/asset-read-bytes c/run
# @doc-example (self/assets)
#
# @doc-group SHA-512 & RFC 8032 Ed25519 Verification
# @doc-note Pure-core FIPS 180-4 SHA-512 hashing (crypto-hash) and pure-core RFC 8032 Ed25519 elliptic-curve signature verification (core) working identically with zero external libraries.
# @doc-fns hash/sha512 hash/sha512-bytes hash/hmac-sha512 crypto/ed25519-verify?
# @doc-example (str/slice (hash/sha512 "abc") 0 16)
# ---- Axis 6B Polyglot Superpowers: Bundled Assets, c/run, SHA-512 & RFC 8032 Ed25519 ----
SHA512_K_READY=0
ED_CONST_READY=0
SHIMU_ASSET_N=0

sha512_init_k_sh() {
  [ "${SHA512_K_READY:-0}" -eq 1 ] && return 0
  _s5k_i=0
  for _s5k_v in \
    4794697086780616226 8158064640168781261 -5349999486874862801 -1606136188198331460 4131703408338449720 \
    6480981068601479193 -7908458776815382629 -6116909921290321640 -2880145864133508542 1334009975649890238 \
    2608012711638119052 6128411473006802146 8268148722764581231 -9160688886553864527 -7215885187991268811 \
    -4495734319001033068 -1973867731355612462 -1171420211273849373 1135362057144423861 2597628984639134821 \
    3308224258029322869 5365058923640841347 6679025012923562964 8573033837759648693 -7476448914759557205 \
    -6327057829258317296 -5763719355590565569 -4658551843659510044 -4116276920077217854 -3051310485924567259 \
    489312712824947311 1452737877330783856 2861767655752347644 3322285676063803686 5560940570517711597 \
    5996557281743188959 7280758554555802590 8532644243296465576 -9096487096722542874 -7894198246740708037 \
    -6719396339535248540 -6333637450476146687 -4446306890439682159 -4076793802049405392 -3345356375505022440 \
    -2983346525034927856 -860691631967231958 1182934255886127544 1847814050463011016 2177327727835720531 \
    2830643537854262169 3796741975233480872 4115178125766777443 5681478168544905931 6601373596472566643 \
    7507060721942968483 8399075790359081724 8693463985226723168 -8878714635349349518 -8302665154208450068 \
    -8016688836872298968 -6606660893046293015 -4685533653050689259 -4147400797238176981 -3880063495543823972 \
    -3348786107499101689 -1523767162380948706 -757361751448694408 500013540394364858 748580250866718886 \
    1242879168328830382 1977374033974150939 2944078676154940804 3659926193048069267 4368137639120453308 \
    4836135668995329356 5532061633213252278 6448918945643986474 6902733635092675308 7801388544844847127
  do
    eval "S5K_${_s5k_i}=\$_s5k_v"
    _s5k_i=$((_s5k_i + 1))
  done
  SHA512_K_READY=1
}

sha512_arr_pure_sh() {
  # sha512_arr_pure_sh <n> (reads SHAB_0..n-1) -> RET=128-char hex AND sets S5D_0..63 bytes
  sha512_init_k_sh
  _s5_n=$1
  _s5_m=$((_s5_n + 1))
  eval "SHAB_${_s5_n}=128"
  while [ $((_s5_m % 128)) -ne 112 ]; do
    eval "SHAB_${_s5_m}=0"
    _s5_m=$((_s5_m + 1))
  done
  _s5_i=0
  while [ "$_s5_i" -lt 8 ]; do eval "SHAB_$((_s5_m + _s5_i))=0"; _s5_i=$((_s5_i + 1)); done
  _s5_bl=$((_s5_n * 8))
  _s5_i=0
  while [ "$_s5_i" -lt 8 ]; do
    eval "SHAB_$((_s5_m + 8 + _s5_i))=\$(( (_s5_bl >> (56 - _s5_i * 8)) & 255 ))"
    _s5_i=$((_s5_i + 1))
  done
  _s5_tot=$((_s5_m + 16))
  _s5_h0=7640891576956012808; _s5_h1=-4942790177534073029
  _s5_h2=4354685564936845355; _s5_h3=-6534734903238641935
  _s5_h4=5840696475078001361; _s5_h5=-7276294671716946913
  _s5_h6=2270897969802886507; _s5_h7=6620516959819538809
  _s5_off=0
  while [ "$_s5_off" -lt "$_s5_tot" ]; do
    _s5_i=0
    while [ "$_s5_i" -lt 16 ]; do
      _s5_o=$((_s5_off + _s5_i * 8))
      eval "_s5_w=\$(( (SHAB_${_s5_o} << 56) | (SHAB_$((_s5_o+1)) << 48) | (SHAB_$((_s5_o+2)) << 40) | (SHAB_$((_s5_o+3)) << 32) | (SHAB_$((_s5_o+4)) << 24) | (SHAB_$((_s5_o+5)) << 16) | (SHAB_$((_s5_o+6)) << 8) | SHAB_$((_s5_o+7)) ))"
      eval "S5W_${_s5_i}=\$_s5_w"
      _s5_i=$((_s5_i + 1))
    done
    while [ "$_s5_i" -lt 80 ]; do
      eval "_s5_x=\$S5W_$((_s5_i - 15)); _s5_y=\$S5W_$((_s5_i - 2)); _s5_w16=\$S5W_$((_s5_i - 16)); _s5_w7=\$S5W_$((_s5_i - 7))"
      _s5_xh=$(( (_s5_x >> 1) & 9223372036854775807 ))
      _s5_s0=$(( (_s5_xh | (_s5_x << 63)) ^ ((_s5_xh >> 7) | (_s5_x << 56)) ^ (_s5_xh >> 6) ))
      _s5_yh=$(( (_s5_y >> 1) & 9223372036854775807 ))
      _s5_s1=$(( ((_s5_yh >> 18) | (_s5_y << 45)) ^ ((_s5_yh >> 60) | (_s5_y << 3)) ^ (_s5_yh >> 5) ))
      eval "S5W_${_s5_i}=\$(( _s5_w16 + _s5_s0 + _s5_w7 + _s5_s1 ))"
      _s5_i=$((_s5_i + 1))
    done
    _s5_a=$_s5_h0; _s5_b=$_s5_h1; _s5_c=$_s5_h2; _s5_d=$_s5_h3
    _s5_e=$_s5_h4; _s5_f=$_s5_h5; _s5_g=$_s5_h6; _s5_h=$_s5_h7
    _s5_i=0
    while [ "$_s5_i" -lt 80 ]; do
      eval "_s5_ki=\$S5K_${_s5_i}; _s5_wi=\$S5W_${_s5_i}"
      _s5_eh=$(( (_s5_e >> 1) & 9223372036854775807 ))
      _s5_S1=$(( ((_s5_eh >> 13) | (_s5_e << 50)) ^ ((_s5_eh >> 17) | (_s5_e << 46)) ^ ((_s5_eh >> 40) | (_s5_e << 23)) ))
      _s5_ch=$(( (_s5_e & _s5_f) ^ ((~_s5_e) & _s5_g) ))
      _s5_t1=$(( _s5_h + _s5_S1 + _s5_ch + _s5_ki + _s5_wi ))
      _s5_ah=$(( (_s5_a >> 1) & 9223372036854775807 ))
      _s5_S0=$(( ((_s5_ah >> 27) | (_s5_a << 36)) ^ ((_s5_ah >> 33) | (_s5_a << 30)) ^ ((_s5_ah >> 38) | (_s5_a << 25)) ))
      _s5_maj=$(( (_s5_a & _s5_b) ^ (_s5_a & _s5_c) ^ (_s5_b & _s5_c) ))
      _s5_t2=$(( _s5_S0 + _s5_maj ))
      _s5_h=$_s5_g; _s5_g=$_s5_f; _s5_f=$_s5_e; _s5_e=$((_s5_d + _s5_t1))
      _s5_d=$_s5_c; _s5_c=$_s5_b; _s5_b=$_s5_a; _s5_a=$((_s5_t1 + _s5_t2))
      _s5_i=$((_s5_i + 1))
    done
    _s5_h0=$((_s5_h0 + _s5_a)); _s5_h1=$((_s5_h1 + _s5_b))
    _s5_h2=$((_s5_h2 + _s5_c)); _s5_h3=$((_s5_h3 + _s5_d))
    _s5_h4=$((_s5_h4 + _s5_e)); _s5_h5=$((_s5_h5 + _s5_f))
    _s5_h6=$((_s5_h6 + _s5_g)); _s5_h7=$((_s5_h7 + _s5_h))
    _s5_off=$((_s5_off + 128))
  done
  _s5_hex=""; _s5_bi=0
  for _s5_v in $_s5_h0 $_s5_h1 $_s5_h2 $_s5_h3 $_s5_h4 $_s5_h5 $_s5_h6 $_s5_h7; do
    _s5_hi=$(( (_s5_v >> 32) & 4294967295 ))
    _s5_lo=$(( _s5_v & 4294967295 ))
    _s5_hex="${_s5_hex}$(printf '%08x%08x' "$_s5_hi" "$_s5_lo")"
    for _s5_sh in 24 16 8 0; do eval "S5D_${_s5_bi}=\$(( (_s5_hi >> _s5_sh) & 255 ))"; _s5_bi=$((_s5_bi + 1)); done
    for _s5_sh in 24 16 8 0; do eval "S5D_${_s5_bi}=\$(( (_s5_lo >> _s5_sh) & 255 ))"; _s5_bi=$((_s5_bi + 1)); done
  done
  RET=$_s5_hex
}

sha512_arr_sh() {
  # sha512_arr_sh <n> (reads SHAB_0..n-1) -> RET=128-char hex (fast python3/sha512sum or pure-sh fallback)
  _s5f_n=$1
  if [ "$_s5f_n" -gt 256 ] && { command -v python3 >/dev/null 2>&1 || command -v sha512sum >/dev/null 2>&1; }; then
    if mk_priv_tmpdir_sh "shimu_s5_"; then
      _s5f_d=$RET
      _s5f_t="${_s5f_d}/in"
      if gz_write_bin_sh "$_s5f_n" "$_s5f_t"; then
        _s5f_h=""
        if command -v sha512sum >/dev/null 2>&1; then
          _s5f_h=$(sha512sum < "$_s5f_t" 2>/dev/null || true); _s5f_h=${_s5f_h%% *}
        elif command -v python3 >/dev/null 2>&1; then
          _s5f_h=$(python3 -I -W ignore -c 'import hashlib,sys
with open(sys.argv[1],"rb") as f: print(hashlib.sha512(f.read()).hexdigest())' "$_s5f_t" 2>/dev/null || true)
        fi
        rm -rf -- "$_s5f_d" 2>/dev/null || /bin/rm -rf -- "$_s5f_d" 2>/dev/null || true
        if [ "${#_s5f_h}" -eq 128 ]; then RET=$_s5f_h; return 0; fi
      else
        rm -rf -- "$_s5f_d" 2>/dev/null || /bin/rm -rf -- "$_s5f_d" 2>/dev/null || true
      fi
    fi
  fi
  sha512_arr_pure_sh "$_s5f_n"
}

# ---- Pure POSIX sh Unrolled 16-Limb Ed25519 Verify (Zero-PATH fallback) ----
ed_fe_car_o_sh() {
  _c=$(( O0 >= 0 ? O0 / 65536 : -(((-O0) + 65535) / 65536) )); O0=$((O0 - _c * 65536)); O1=$((O1 + _c))
  _c=$(( O1 >= 0 ? O1 / 65536 : -(((-O1) + 65535) / 65536) )); O1=$((O1 - _c * 65536)); O2=$((O2 + _c))
  _c=$(( O2 >= 0 ? O2 / 65536 : -(((-O2) + 65535) / 65536) )); O2=$((O2 - _c * 65536)); O3=$((O3 + _c))
  _c=$(( O3 >= 0 ? O3 / 65536 : -(((-O3) + 65535) / 65536) )); O3=$((O3 - _c * 65536)); O4=$((O4 + _c))
  _c=$(( O4 >= 0 ? O4 / 65536 : -(((-O4) + 65535) / 65536) )); O4=$((O4 - _c * 65536)); O5=$((O5 + _c))
  _c=$(( O5 >= 0 ? O5 / 65536 : -(((-O5) + 65535) / 65536) )); O5=$((O5 - _c * 65536)); O6=$((O6 + _c))
  _c=$(( O6 >= 0 ? O6 / 65536 : -(((-O6) + 65535) / 65536) )); O6=$((O6 - _c * 65536)); O7=$((O7 + _c))
  _c=$(( O7 >= 0 ? O7 / 65536 : -(((-O7) + 65535) / 65536) )); O7=$((O7 - _c * 65536)); O8=$((O8 + _c))
  _c=$(( O8 >= 0 ? O8 / 65536 : -(((-O8) + 65535) / 65536) )); O8=$((O8 - _c * 65536)); O9=$((O9 + _c))
  _c=$(( O9 >= 0 ? O9 / 65536 : -(((-O9) + 65535) / 65536) )); O9=$((O9 - _c * 65536)); O10=$((O10 + _c))
  _c=$(( O10 >= 0 ? O10 / 65536 : -(((-O10) + 65535) / 65536) )); O10=$((O10 - _c * 65536)); O11=$((O11 + _c))
  _c=$(( O11 >= 0 ? O11 / 65536 : -(((-O11) + 65535) / 65536) )); O11=$((O11 - _c * 65536)); O12=$((O12 + _c))
  _c=$(( O12 >= 0 ? O12 / 65536 : -(((-O12) + 65535) / 65536) )); O12=$((O12 - _c * 65536)); O13=$((O13 + _c))
  _c=$(( O13 >= 0 ? O13 / 65536 : -(((-O13) + 65535) / 65536) )); O13=$((O13 - _c * 65536)); O14=$((O14 + _c))
  _c=$(( O14 >= 0 ? O14 / 65536 : -(((-O14) + 65535) / 65536) )); O14=$((O14 - _c * 65536)); O15=$((O15 + _c))
  _c=$(( O15 >= 0 ? O15 / 65536 : -(((-O15) + 65535) / 65536) )); O15=$((O15 - _c * 65536)); O0=$((O0 + 38 * _c))
}

ed_fe_mul_ab_sh() {
  # Multiplies A0..A15 * B0..B15 -> O0..O15 (zero eval, zero loops!)
  _t16=$((A1*B15+A2*B14+A3*B13+A4*B12+A5*B11+A6*B10+A7*B9+A8*B8+A9*B7+A10*B6+A11*B5+A12*B4+A13*B3+A14*B2+A15*B1))
  _t17=$((A2*B15+A3*B14+A4*B13+A5*B12+A6*B11+A7*B10+A8*B9+A9*B8+A10*B7+A11*B6+A12*B5+A13*B4+A14*B3+A15*B2))
  _t18=$((A3*B15+A4*B14+A5*B13+A6*B12+A7*B11+A8*B10+A9*B9+A10*B8+A11*B7+A12*B6+A13*B5+A14*B4+A15*B3))
  _t19=$((A4*B15+A5*B14+A6*B13+A7*B12+A8*B11+A9*B10+A10*B9+A11*B8+A12*B7+A13*B6+A14*B5+A15*B4))
  _t20=$((A5*B15+A6*B14+A7*B13+A8*B12+A9*B11+A10*B10+A11*B9+A12*B8+A13*B7+A14*B6+A15*B5))
  _t21=$((A6*B15+A7*B14+A8*B13+A9*B12+A10*B11+A11*B10+A12*B9+A13*B8+A14*B7+A15*B6))
  _t22=$((A7*B15+A8*B14+A9*B13+A10*B12+A11*B11+A12*B10+A13*B9+A14*B8+A15*B7))
  _t23=$((A8*B15+A9*B14+A10*B13+A11*B12+A12*B11+A13*B10+A14*B9+A15*B8))
  _t24=$((A9*B15+A10*B14+A11*B13+A12*B12+A13*B11+A14*B10+A15*B9))
  _t25=$((A10*B15+A11*B14+A12*B13+A13*B12+A14*B11+A15*B10))
  _t26=$((A11*B15+A12*B14+A13*B13+A14*B12+A15*B11))
  _t27=$((A12*B15+A13*B14+A14*B13+A15*B12))
  _t28=$((A13*B15+A14*B14+A15*B13))
  _t29=$((A14*B15+A15*B14))
  _t30=$((A15*B15))
  O0=$((A0*B0 + 38*_t16))
  O1=$((A0*B1+A1*B0 + 38*_t17))
  O2=$((A0*B2+A1*B1+A2*B0 + 38*_t18))
  O3=$((A0*B3+A1*B2+A2*B1+A3*B0 + 38*_t19))
  O4=$((A0*B4+A1*B3+A2*B2+A3*B1+A4*B0 + 38*_t20))
  O5=$((A0*B5+A1*B4+A2*B3+A3*B2+A4*B1+A5*B0 + 38*_t21))
  O6=$((A0*B6+A1*B5+A2*B4+A3*B3+A4*B2+A5*B1+A6*B0 + 38*_t22))
  O7=$((A0*B7+A1*B6+A2*B5+A3*B4+A4*B3+A5*B2+A6*B1+A7*B0 + 38*_t23))
  O8=$((A0*B8+A1*B7+A2*B6+A3*B5+A4*B4+A5*B3+A6*B2+A7*B1+A8*B0 + 38*_t24))
  O9=$((A0*B9+A1*B8+A2*B7+A3*B6+A4*B5+A5*B4+A6*B3+A7*B2+A8*B1+A9*B0 + 38*_t25))
  O10=$((A0*B10+A1*B9+A2*B8+A3*B7+A4*B6+A5*B5+A6*B4+A7*B3+A8*B2+A9*B1+A10*B0 + 38*_t26))
  O11=$((A0*B11+A1*B10+A2*B9+A3*B8+A4*B7+A5*B6+A6*B5+A7*B4+A8*B3+A9*B2+A10*B1+A11*B0 + 38*_t27))
  O12=$((A0*B12+A1*B11+A2*B10+A3*B9+A4*B8+A5*B7+A6*B6+A7*B5+A8*B4+A9*B3+A10*B2+A11*B1+A12*B0 + 38*_t28))
  O13=$((A0*B13+A1*B12+A2*B11+A3*B10+A4*B9+A5*B8+A6*B7+A7*B6+A8*B5+A9*B4+A10*B3+A11*B2+A12*B1+A13*B0 + 38*_t29))
  O14=$((A0*B14+A1*B13+A2*B12+A3*B11+A4*B10+A5*B9+A6*B8+A7*B7+A8*B6+A9*B5+A10*B4+A11*B3+A12*B2+A13*B1+A14*B0 + 38*_t30))
  O15=$((A0*B15+A1*B14+A2*B13+A3*B12+A4*B11+A5*B10+A6*B9+A7*B8+A8*B7+A9*B6+A10*B5+A11*B4+A12*B3+A13*B2+A14*B1+A15*B0))
  ed_fe_car_o_sh; ed_fe_car_o_sh
}

ed_load_a() { eval "A0=\$${1}_0;A1=\$${1}_1;A2=\$${1}_2;A3=\$${1}_3;A4=\$${1}_4;A5=\$${1}_5;A6=\$${1}_6;A7=\$${1}_7;A8=\$${1}_8;A9=\$${1}_9;A10=\$${1}_10;A11=\$${1}_11;A12=\$${1}_12;A13=\$${1}_13;A14=\$${1}_14;A15=\$${1}_15"; }
ed_load_b() { eval "B0=\$${1}_0;B1=\$${1}_1;B2=\$${1}_2;B3=\$${1}_3;B4=\$${1}_4;B5=\$${1}_5;B6=\$${1}_6;B7=\$${1}_7;B8=\$${1}_8;B9=\$${1}_9;B10=\$${1}_10;B11=\$${1}_11;B12=\$${1}_12;B13=\$${1}_13;B14=\$${1}_14;B15=\$${1}_15"; }
ed_store_o() { eval "${1}_0=\$O0;${1}_1=\$O1;${1}_2=\$O2;${1}_3=\$O3;${1}_4=\$O4;${1}_5=\$O5;${1}_6=\$O6;${1}_7=\$O7;${1}_8=\$O8;${1}_9=\$O9;${1}_10=\$O10;${1}_11=\$O11;${1}_12=\$O12;${1}_13=\$O13;${1}_14=\$O14;${1}_15=\$O15"; }
ed_fe_mul() { ed_load_a "$2"; ed_load_b "$3"; ed_fe_mul_ab_sh; ed_store_o "$1"; }
ed_fe_sq()  { ed_load_a "$2"; B0=$A0;B1=$A1;B2=$A2;B3=$A3;B4=$A4;B5=$A5;B6=$A6;B7=$A7;B8=$A8;B9=$A9;B10=$A10;B11=$A11;B12=$A12;B13=$A13;B14=$A14;B15=$A15; ed_fe_mul_ab_sh; ed_store_o "$1"; }
ed_fe_add() { ed_load_a "$2"; ed_load_b "$3"; O0=$((A0+B0));O1=$((A1+B1));O2=$((A2+B2));O3=$((A3+B3));O4=$((A4+B4));O5=$((A5+B5));O6=$((A6+B6));O7=$((A7+B7));O8=$((A8+B8));O9=$((A9+B9));O10=$((A10+B10));O11=$((A11+B11));O12=$((A12+B12));O13=$((A13+B13));O14=$((A14+B14));O15=$((A15+B15)); ed_store_o "$1"; }
ed_fe_sub() { ed_load_a "$2"; ed_load_b "$3"; O0=$((A0-B0));O1=$((A1-B1));O2=$((A2-B2));O3=$((A3-B3));O4=$((A4-B4));O5=$((A5-B5));O6=$((A6-B6));O7=$((A7-B7));O8=$((A8-B8));O9=$((A9-B9));O10=$((A10-B10));O11=$((A11-B11));O12=$((A12-B12));O13=$((A13-B13));O14=$((A14-B14));O15=$((A15-B15)); ed_store_o "$1"; }
ed_fe_zero() { O0=0;O1=0;O2=0;O3=0;O4=0;O5=0;O6=0;O7=0;O8=0;O9=0;O10=0;O11=0;O12=0;O13=0;O14=0;O15=0; ed_store_o "$1"; }
ed_fe_one()  { O0=1;O1=0;O2=0;O3=0;O4=0;O5=0;O6=0;O7=0;O8=0;O9=0;O10=0;O11=0;O12=0;O13=0;O14=0;O15=0; ed_store_o "$1"; }
ed_fe_copy() { ed_load_a "$2"; O0=$A0;O1=$A1;O2=$A2;O3=$A3;O4=$A4;O5=$A5;O6=$A6;O7=$A7;O8=$A8;O9=$A9;O10=$A10;O11=$A11;O12=$A12;O13=$A13;O14=$A14;O15=$A15; ed_store_o "$1"; }

ed_fe_canon_o() {
  ed_fe_car_o_sh; ed_fe_car_o_sh; ed_fe_car_o_sh
  for _ej in 1 2; do
    _m0=$((O0 - 65517))
    _b=$((_m0 < 0 ? 1 : 0)); _m0=$((_m0 & 65535)); _m1=$((O1 - 65535 - _b))
    _b=$((_m1 < 0 ? 1 : 0)); _m1=$((_m1 & 65535)); _m2=$((O2 - 65535 - _b))
    _b=$((_m2 < 0 ? 1 : 0)); _m2=$((_m2 & 65535)); _m3=$((O3 - 65535 - _b))
    _b=$((_m3 < 0 ? 1 : 0)); _m3=$((_m3 & 65535)); _m4=$((O4 - 65535 - _b))
    _b=$((_m4 < 0 ? 1 : 0)); _m4=$((_m4 & 65535)); _m5=$((O5 - 65535 - _b))
    _b=$((_m5 < 0 ? 1 : 0)); _m5=$((_m5 & 65535)); _m6=$((O6 - 65535 - _b))
    _b=$((_m6 < 0 ? 1 : 0)); _m6=$((_m6 & 65535)); _m7=$((O7 - 65535 - _b))
    _b=$((_m7 < 0 ? 1 : 0)); _m7=$((_m7 & 65535)); _m8=$((O8 - 65535 - _b))
    _b=$((_m8 < 0 ? 1 : 0)); _m8=$((_m8 & 65535)); _m9=$((O9 - 65535 - _b))
    _b=$((_m9 < 0 ? 1 : 0)); _m9=$((_m9 & 65535)); _m10=$((O10 - 65535 - _b))
    _b=$((_m10 < 0 ? 1 : 0)); _m10=$((_m10 & 65535)); _m11=$((O11 - 65535 - _b))
    _b=$((_m11 < 0 ? 1 : 0)); _m11=$((_m11 & 65535)); _m12=$((O12 - 65535 - _b))
    _b=$((_m12 < 0 ? 1 : 0)); _m12=$((_m12 & 65535)); _m13=$((O13 - 65535 - _b))
    _b=$((_m13 < 0 ? 1 : 0)); _m13=$((_m13 & 65535)); _m14=$((O14 - 65535 - _b))
    _b=$((_m14 < 0 ? 1 : 0)); _m14=$((_m14 & 65535)); _m15=$((O15 - 32767 - _b))
    if [ "$_m15" -ge 0 ]; then
      O0=$_m0;O1=$_m1;O2=$_m2;O3=$_m3;O4=$_m4;O5=$_m5;O6=$_m6;O7=$_m7;O8=$_m8;O9=$_m9;O10=$_m10;O11=$_m11;O12=$_m12;O13=$_m13;O14=$_m14;O15=$_m15
    fi
  done
}

ed_fe_is_zero() {
  ed_load_a "$1"
  O0=$A0;O1=$A1;O2=$A2;O3=$A3;O4=$A4;O5=$A5;O6=$A6;O7=$A7;O8=$A8;O9=$A9;O10=$A10;O11=$A11;O12=$A12;O13=$A13;O14=$A14;O15=$A15
  ed_fe_canon_o
  [ $((O0|O1|O2|O3|O4|O5|O6|O7|O8|O9|O10|O11|O12|O13|O14|O15)) -eq 0 ]
}

ed_init_consts_sh() {
  [ "${ED_CONST_READY:-0}" -eq 1 ] && return 0
  EDD_0=30883;EDD_1=4953;EDD_2=19914;EDD_3=30187;EDD_4=55467;EDD_5=16705;EDD_6=2637;EDD_7=112;EDD_8=59544;EDD_9=30585;EDD_10=16505;EDD_11=36039;EDD_12=65139;EDD_13=11119;EDD_14=27886;EDD_15=20995
  EDD2_0=61785;EDD2_1=9906;EDD2_2=39828;EDD2_3=60374;EDD2_4=45398;EDD2_5=33411;EDD2_6=5274;EDD2_7=224;EDD2_8=53552;EDD2_9=61171;EDD2_10=33010;EDD2_11=6542;EDD2_12=64743;EDD2_13=22239;EDD2_14=55772;EDD2_15=9222
  EDI_0=41136;EDI_1=18958;EDI_2=6951;EDI_3=50414;EDI_4=58488;EDI_5=44335;EDI_6=6150;EDI_7=12099;EDI_8=55207;EDI_9=15867;EDI_10=153;EDI_11=11085;EDI_12=57099;EDI_13=20417;EDI_14=9344;EDI_15=11139
  EDBX_0=54554;EDBX_1=36645;EDBX_2=11616;EDBX_3=51542;EDBX_4=42930;EDBX_5=38181;EDBX_6=51040;EDBX_7=26924;EDBX_8=56412;EDBX_9=64982;EDBX_10=57905;EDBX_11=49316;EDBX_12=21502;EDBX_13=52590;EDBX_14=14035;EDBX_15=8553
  EDBY_0=26200;EDBY_1=26214;EDBY_2=26214;EDBY_3=26214;EDBY_4=26214;EDBY_5=26214;EDBY_6=26214;EDBY_7=26214;EDBY_8=26214;EDBY_9=26214;EDBY_10=26214;EDBY_11=26214;EDBY_12=26214;EDBY_13=26214;EDBY_14=26214;EDBY_15=26214
  _el_i=0
  for _el_v in 237 211 245 92 26 99 18 88 214 156 247 162 222 249 222 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 16; do
    eval "EDL_${_el_i}=\$_el_v"; _el_i=$((_el_i + 1))
  done
  ED_CONST_READY=1
}

ed_ge_unpack_sh() {
  # ed_ge_unpack_sh <pt_pfx> <arr_pfx> -> returns 0 ok, 1 invalid
  _eu_p=$1; _eu_s=$2
  eval "_eu_s31=\$${_eu_s}_31; _eu_s0=\$${_eu_s}_0"
  if [ $((_eu_s31 & 127)) -eq 127 ]; then
    _eu_ff=1; _eu_i=1
    while [ "$_eu_i" -le 30 ]; do
      eval "_eu_b=\$${_eu_s}_${_eu_i}"
      if [ "$_eu_b" -ne 255 ]; then _eu_ff=0; break; fi
      _eu_i=$((_eu_i + 1))
    done
    [ "$_eu_ff" -eq 1 ] && [ "$_eu_s0" -ge 237 ] && return 1
  fi
  _eu_i=0
  while [ "$_eu_i" -lt 16 ]; do
    eval "${_eu_p}Y_${_eu_i}=\$(( ${_eu_s}_$((2*_eu_i)) | (${_eu_s}_$((2*_eu_i+1)) << 8) ))"
    _eu_i=$((_eu_i + 1))
  done
  eval "${_eu_p}Y_15=\$(( ${_eu_p}Y_15 & 32767 ))"
  ed_fe_one "${_eu_p}Z"
  ed_fe_sq EU_Y2 "${_eu_p}Y"
  ed_fe_sub EU_U EU_Y2 "${_eu_p}Z"
  ed_fe_mul EU_V EU_Y2 EDD; ed_fe_add EU_V EU_V "${_eu_p}Z"
  ed_fe_sq EU_V3 EU_V; ed_fe_mul EU_V3 EU_V3 EU_V
  ed_fe_mul EU_UV3 EU_U EU_V3
  ed_fe_sq EU_UV7 EU_V3; ed_fe_mul EU_UV7 EU_UV7 EU_V; ed_fe_mul EU_UV7 EU_UV7 EU_U
  ed_fe_copy EU_T EU_UV7
  _eu_a=250
  while [ "$_eu_a" -ge 0 ]; do
    ed_fe_sq EU_T EU_T
    [ "$_eu_a" -ne 1 ] && ed_fe_mul EU_T EU_T EU_UV7
    _eu_a=$((_eu_a - 1))
  done
  ed_fe_mul EU_X EU_T EU_UV3
  ed_fe_sq EU_X2 EU_X; ed_fe_mul EU_VX2 EU_V EU_X2
  ed_fe_sub EU_CK EU_VX2 EU_U
  if ! ed_fe_is_zero EU_CK; then
    ed_fe_add EU_CK EU_VX2 EU_U
    if ! ed_fe_is_zero EU_CK; then return 1; fi
    ed_fe_mul EU_X EU_X EDI
  fi
  ed_load_a EU_X
  O0=$A0;O1=$A1;O2=$A2;O3=$A3;O4=$A4;O5=$A5;O6=$A6;O7=$A7;O8=$A8;O9=$A9;O10=$A10;O11=$A11;O12=$A12;O13=$A13;O14=$A14;O15=$A15
  ed_fe_canon_o
  _eu_sgn=$(( (_eu_s31 >> 7) & 1 ))
  if [ $((O0|O1|O2|O3|O4|O5|O6|O7|O8|O9|O10|O11|O12|O13|O14|O15)) -eq 0 ]; then
    [ "$_eu_sgn" -eq 1 ] && return 1
  elif [ $((O0 & 1)) -ne "$_eu_sgn" ]; then
    ed_fe_zero EU_Z0; ed_fe_sub EU_X EU_Z0 EU_X
  fi
  ed_fe_copy "${_eu_p}X" EU_X
  ed_fe_mul "${_eu_p}T" "${_eu_p}X" "${_eu_p}Y"
  return 0
}

ed_ge_add_sh() {
  # ed_ge_add_sh <p_pfx> <q_pfx> -> p = p + q
  ed_fe_sub EA_A "${1}Y" "${1}X"; ed_fe_sub EA_T "${2}Y" "${2}X"; ed_fe_mul EA_A EA_A EA_T
  ed_fe_add EA_B "${1}X" "${1}Y"; ed_fe_add EA_T "${2}X" "${2}Y"; ed_fe_mul EA_B EA_B EA_T
  ed_fe_mul EA_C "${1}T" "${2}T"; ed_fe_mul EA_C EA_C EDD2
  ed_fe_mul EA_D "${1}Z" "${2}Z"; ed_fe_add EA_D EA_D EA_D
  ed_fe_sub EA_E EA_B EA_A; ed_fe_sub EA_F EA_D EA_C; ed_fe_add EA_G EA_D EA_C; ed_fe_add EA_H EA_B EA_A
  ed_fe_mul "${1}X" EA_E EA_F; ed_fe_mul "${1}Y" EA_G EA_H; ed_fe_mul "${1}Z" EA_F EA_G; ed_fe_mul "${1}T" EA_E EA_H
}

ed_ge_smul_sh() {
  # ed_ge_smul_sh <out_pfx> <base_pfx> <sc_pfx>
  ed_fe_zero "${1}X"; ed_fe_one "${1}Y"; ed_fe_one "${1}Z"; ed_fe_zero "${1}T"
  ed_fe_copy EMCX "${2}X"; ed_fe_copy EMCY "${2}Y"; ed_fe_copy EMCZ "${2}Z"; ed_fe_copy EMCT "${2}T"
  _em_bi=0
  while [ "$_em_bi" -lt 32 ]; do
    eval "_em_byte=\$${3}_${_em_bi}"
    _em_k=0
    while [ "$_em_k" -lt 8 ]; do
      if [ $(( (_em_byte >> _em_k) & 1 )) -eq 1 ]; then ed_ge_add_sh "$1" EMC; fi
      ed_ge_add_sh EMC EMC
      _em_k=$((_em_k + 1))
    done
    _em_bi=$((_em_bi + 1))
  done
}

ed25519_verify_pure_sh() {
  # Uses EDPK_0..31, EDSG_0..63, EDMS_0..{n-1} (n=$1) -> returns 0 valid, 1 invalid
  ed_init_consts_sh
  _ev_mn=$1
  # Reject S >= L
  _ev_ge=1; _ev_i=31
  while [ "$_ev_i" -ge 0 ]; do
    eval "_ev_sb=\$EDSG_$((32 + _ev_i)); _ev_lb=\$EDL_${_ev_i}"
    if [ "$_ev_sb" -ne "$_ev_lb" ]; then
      [ "$_ev_sb" -gt "$_ev_lb" ] && _ev_ge=1 || _ev_ge=0
      break
    fi
    _ev_i=$((_ev_i - 1))
  done
  [ "$_ev_ge" -eq 1 ] && return 1
  ed_ge_unpack_sh EPTA EDPK || return 1
  ed_ge_unpack_sh EPTR EDSG || return 1
  # Compute SHA-512(R || A || msg)
  _ev_i=0
  while [ "$_ev_i" -lt 32 ]; do eval "SHAB_${_ev_i}=\$EDSG_${_ev_i}"; _ev_i=$((_ev_i + 1)); done
  _ev_i=0
  while [ "$_ev_i" -lt 32 ]; do eval "SHAB_$((32 + _ev_i))=\$EDPK_${_ev_i}"; _ev_i=$((_ev_i + 1)); done
  _ev_i=0
  while [ "$_ev_i" -lt "$_ev_mn" ]; do eval "SHAB_$((64 + _ev_i))=\$EDMS_${_ev_i}"; _ev_i=$((_ev_i + 1)); done
  sha512_arr_pure_sh $((64 + _ev_mn))
  # Reduce 64-byte S5D_0..63 mod L -> EDHR_0..31
  _ev_i=0
  while [ "$_ev_i" -le 32 ]; do eval "EDAC_${_ev_i}=0"; _ev_i=$((_ev_i + 1)); done
  _ev_bit=511
  while [ "$_ev_bit" -ge 0 ]; do
    eval "_ev_cy=\$(( (S5D_$((_ev_bit >> 3)) >> (_ev_bit & 7)) & 1 ))"
    _ev_i=0
    while [ "$_ev_i" -le 32 ]; do
      eval "_ev_v=\$(( (EDAC_${_ev_i} << 1) | _ev_cy ))"
      eval "EDAC_${_ev_i}=\$((_ev_v & 255))"
      _ev_cy=$((_ev_v >> 8))
      _ev_i=$((_ev_i + 1))
    done
    _ev_ge=0
    if [ "$EDAC_32" -ne 0 ]; then
      _ev_ge=1
    else
      _ev_ge=1; _ev_i=31
      while [ "$_ev_i" -ge 0 ]; do
        eval "_ev_a=\$EDAC_${_ev_i}; _ev_l=\$EDL_${_ev_i}"
        if [ "$_ev_a" -ne "$_ev_l" ]; then [ "$_ev_a" -gt "$_ev_l" ] && _ev_ge=1 || _ev_ge=0; break; fi
        _ev_i=$((_ev_i - 1))
      done
    fi
    if [ "$_ev_ge" -eq 1 ]; then
      _ev_bw=0; _ev_i=0
      while [ "$_ev_i" -lt 32 ]; do
        eval "_ev_df=\$(( EDAC_${_ev_i} - EDL_${_ev_i} - _ev_bw ))"
        if [ "$_ev_df" -lt 0 ]; then _ev_df=$((_ev_df + 256)); _ev_bw=1; else _ev_bw=0; fi
        eval "EDAC_${_ev_i}=\$_ev_df"
        _ev_i=$((_ev_i + 1))
      done
      EDAC_32=$((EDAC_32 - _ev_bw))
    fi
    _ev_bit=$((_ev_bit - 1))
  done
  _ev_i=0
  while [ "$_ev_i" -lt 32 ]; do eval "EDHR_${_ev_i}=\$EDAC_${_ev_i}; EDSC_${_ev_i}=\$EDSG_$((32 + _ev_i))"; _ev_i=$((_ev_i + 1)); done
  ed_fe_copy EPTBX EDBX; ed_fe_copy EPTBY EDBY; ed_fe_one EPTBZ; ed_fe_mul EPTBT EPTBX EPTBY
  ed_ge_smul_sh EPTP EPTB EDSC
  ed_ge_smul_sh EPTQ EPTA EDHR
  ed_ge_add_sh EPTQ EPTR
  ed_fe_mul EV_L EPTPX EPTQZ; ed_fe_mul EV_R EPTQX EPTPZ; ed_fe_sub EV_D EV_L EV_R
  ed_fe_is_zero EV_D || return 1
  ed_fe_mul EV_L EPTPY EPTQZ; ed_fe_mul EV_R EPTQY EPTPZ; ed_fe_sub EV_D EV_L EV_R
  ed_fe_is_zero EV_D
}

ed_find_asset_sh() {
  # ed_find_asset_sh <name> -> RET=hex str if found (rc 0), else rc 1
  _fa_n=${SHIMU_ASSET_N:-0}; _fa_i=0
  while [ "$_fa_i" -lt "$_fa_n" ]; do
    eval "_fa_k=\$SHIMU_ASSET_K_${_fa_i}"
    if [ "$_fa_k" = "$1" ]; then
      eval "RET=\$SHIMU_ASSET_H_${_fa_i}"
      return 0
    fi
    _fa_i=$((_fa_i + 1))
  done
  return 1
}

hex_to_byte_list_sh() {
  # hex_to_byte_list_sh <hex_str> -> RET=list_vid
  _hb_s=$1; mkl; _hb_l=$RET
  while [ -n "$_hb_s" ]; do
    _hb_r=${_hb_s#??}; _hb_pair=${_hb_s%"$_hb_r"}; _hb_s=$_hb_r
    _hb_v=$((0x${_hb_pair}))
    lpushi "$_hb_l" "$_hb_v"
  done
  RET=$_hb_l
}

call_builtin_polyglot() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  # ---- Bundled Virtual Assets (pure-core) ----
  self/assets)
    ac 0 0 || return 1
    mkl; _sa_l=$RET
    _sa_n=${SHIMU_ASSET_N:-0}; _sa_i=0
    while [ "$_sa_i" -lt "$_sa_n" ]; do
      eval "_sa_k=\$SHIMU_ASSET_K_${_sa_i}"
      lpushs "$_sa_l" "$_sa_k"
      _sa_i=$((_sa_i + 1))
    done
    RET=$_sa_l; return 0
    ;;
  self/asset-read-bytes)
    r1 S || return 1
    vget _ar_nm "$_v1"
    if ! ed_find_asset_sh "$_ar_nm"; then
      rerr "self/asset-read-bytes: asset not found '$_ar_nm'"; return 1
    fi
    hex_to_byte_list_sh "$RET"
    return 0
    ;;
  self/asset-read)
    r1 S || return 1
    vget _ar_nm "$_v1"
    if ! ed_find_asset_sh "$_ar_nm"; then
      rerr "self/asset-read: asset not found '$_ar_nm'"; return 1
    fi
    _ar_hx=$RET; _ar_fmt=""
    while [ -n "$_ar_hx" ]; do
      _ar_r=${_ar_hx#??}; _ar_p=${_ar_hx%"$_ar_r"}; _ar_hx=$_ar_r
      _ar_b=$((0x${_ar_p}))
      if [ "$_ar_b" -eq 0 ]; then
        rerr "self/asset-read: asset contains NUL byte"; return 1
      fi
      byte_to_oct3_sh "$_ar_b"
      _ar_fmt="${_ar_fmt}${RET}"
    done
    if [ -z "$_ar_fmt" ]; then
      mks ""; return 0
    fi
    _ar_s=$(printf "${_ar_fmt}x")
    mks "${_ar_s%x}"; return 0
    ;;

  # ---- Cached Inline C Execution (caps: c-compiler, exec, fs-write) ----
  c/run)
    ac 1 2 || return 1
    req_cap "c-compiler" || return 1
    req_cap "exec" || return 1
    req_cap "fs-write" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _cr_src "$_v1"
    _cr_args=0; _cr_cf=0; _cr_po=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      rt "$_v2" M || return 1
      if mget "$_v2" "args"; then
        req_t "c/run args" "$RET" "L" || return 1
        _cr_args=$RET
        llen _cr_an "$_cr_args"; _cr_i=0
        while [ "$_cr_i" -lt "$_cr_an" ]; do
          lget _cr_el "$_cr_args" "$_cr_i"
          req_t "c/run args item" "$_cr_el" "S" || return 1
          _cr_i=$((_cr_i + 1))
        done
      fi
      if mget "$_v2" "cflags"; then
        req_t "c/run cflags" "$RET" "L" || return 1
        _cr_cf=$RET
        llen _cr_cn "$_cr_cf"; _cr_i=0
        while [ "$_cr_i" -lt "$_cr_cn" ]; do
          lget _cr_el "$_cr_cf" "$_cr_i"
          req_t "c/run cflags item" "$_cr_el" "S" || return 1
          _cr_i=$((_cr_i + 1))
        done
      fi
      mkm; _cr_po=$RET
      for _cr_pk in stdin cwd env timeout_ms; do
        if mget "$_v2" "$_cr_pk"; then mput "$_cr_po" "$_cr_pk" "$RET"; fi
      done
    fi
    # Content-addressed cache key via injective length-prefixed SHA-256
    _cr_key="C${#CAP_CC}:${CAP_CC}"
    if [ "$_cr_cf" -ne 0 ]; then
      llen _cr_cn "$_cr_cf"
      _cr_key="${_cr_key}|N${_cr_cn}"
      _cr_i=0
      while [ "$_cr_i" -lt "$_cr_cn" ]; do
        lget _cr_el "$_cr_cf" "$_cr_i"; vget _cr_fs "$_cr_el"
        _cr_key="${_cr_key}|F${#_cr_fs}:${_cr_fs}"
        _cr_i=$((_cr_i + 1))
      done
    else
      _cr_key="${_cr_key}|N1|F3:-O2"
    fi
    _cr_key="${_cr_key}|S${#_cr_src}:${_cr_src}"
    sha256_str_pure_sh "$_cr_key"
    _cr_kh=$(printf '%.24s' "$RET")
    _cr_uid=$(id -u 2>/dev/null || printf '0')
    _cr_tb=${TMPDIR:-}
    [ -z "$_cr_tb" ] && _cr_tb="/tmp"
    if [ -d "$_cr_tb" ]; then
      _cr_abs=$(cd -- "$_cr_tb" 2>/dev/null && pwd -P && printf x) || _cr_abs=""
      if [ -n "$_cr_abs" ]; then
        _cr_abs=${_cr_abs%x}; _cr_abs=${_cr_abs%"$NL"}
        _cr_tb=$_cr_abs
      fi
    fi
    while [ "${#_cr_tb}" -gt 1 ]; do
      case $_cr_tb in */) _cr_tb=${_cr_tb%/} ;; *) break ;; esac
    done
    if [ "$_cr_tb" = "/" ]; then _cr_dir="/shimu_ccache_${_cr_uid}"; else _cr_dir="${_cr_tb}/shimu_ccache_${_cr_uid}"; fi
    if [ -L "$_cr_dir" ]; then
      rerr "c/run: unsafe cache dir '$_cr_dir'"; return 1
    fi
    if [ ! -d "$_cr_dir" ]; then
      mkdir -m 0700 -p -- "$_cr_dir" 2>/dev/null || { rerr "c/run: cannot create cache dir '$_cr_dir'"; return 1; }
      case $_cr_dir in -*) chmod 0700 "./$_cr_dir" 2>/dev/null || true ;; *) chmod 0700 "$_cr_dir" 2>/dev/null || true ;; esac
    fi
    if [ -L "$_cr_dir" ] || [ ! -d "$_cr_dir" ] || [ ! -O "$_cr_dir" ]; then
      rerr "c/run: unsafe cache dir '$_cr_dir'"; return 1
    fi
    _cr_abs=$(cd -- "$_cr_dir" 2>/dev/null && pwd -P && printf x) || _cr_abs=""
    if [ -n "$_cr_abs" ]; then
      _cr_abs=${_cr_abs%x}; _cr_abs=${_cr_abs%"$NL"}
      _cr_dir=$_cr_abs
    fi
    _cr_mstr=$(stat -c '%a' -- "$_cr_dir" 2>/dev/null || stat -f '%Lp' -- "$_cr_dir" 2>/dev/null || true)
    if [ -n "$_cr_mstr" ] && oct_to_dec_sh "$_cr_mstr" && [ $((RET & 18)) -ne 0 ]; then
      case $_cr_dir in -*) chmod 0700 "./$_cr_dir" 2>/dev/null || true ;; *) chmod 0700 "$_cr_dir" 2>/dev/null || true ;; esac
      _cr_mstr=$(stat -c '%a' -- "$_cr_dir" 2>/dev/null || stat -f '%Lp' -- "$_cr_dir" 2>/dev/null || true)
      if [ -n "$_cr_mstr" ] && oct_to_dec_sh "$_cr_mstr" && [ $((RET & 18)) -ne 0 ]; then
        rerr "c/run: unsafe cache dir permissions '$_cr_dir'"; return 1
      fi
    fi
    _cr_sfx=""; [ "$CAP_OS" = "windows" ] && _cr_sfx=".exe"
    _cr_bin="${_cr_dir}/c_${_cr_kh}${_cr_sfx}"
    _cr_cached=0
    if [ ! -L "$_cr_bin" ] && [ -f "$_cr_bin" ] && [ -O "$_cr_bin" ] && [ -x "$_cr_bin" ]; then
      _cr_cached=1
    else
      if [ -L "$_cr_bin" ]; then rm -f -- "$_cr_bin" 2>/dev/null || { rerr "c/run: unsafe cached binary"; return 1; }; fi
      _cr_cfile="${_cr_dir}/c_${_cr_kh}_$$.c"
      _cr_tmp="${_cr_dir}/c_${_cr_kh}_$$.tmp${_cr_sfx}"
      if ! { printf '%s' "$_cr_src" > "$_cr_cfile"; } 2>/dev/null; then
        rerr "c/run: cannot write temp C file"; return 1
      fi
      _cr_err="${_cr_dir}/c_${_cr_kh}_$$.err"
      if [ "${CAP_CC_IS_ZIG:-0}" -eq 1 ]; then
        set -- "$CAP_CC" "cc"
      else
        set -- "$CAP_CC"
      fi
      if [ "$_cr_cf" -ne 0 ]; then
        llen _cr_cn "$_cr_cf"; _cr_i=0
        while [ "$_cr_i" -lt "$_cr_cn" ]; do
          lget _cr_el "$_cr_cf" "$_cr_i"; vget _cr_fs "$_cr_el"
          set -- "$@" "$_cr_fs"
          _cr_i=$((_cr_i + 1))
        done
      else
        set -- "$@" "-O2"
      fi
      set -- "$@" "$_cr_cfile" "-o" "$_cr_tmp" "-lm"
      if ! TMPDIR="$_cr_dir" "$@" >/dev/null 2>"$_cr_err"; then
        _cr_em=$(cat < "$_cr_err" 2>/dev/null || true)
        rm -f -- "$_cr_cfile" "$_cr_tmp" "$_cr_err" 2>/dev/null || true
        rerr "c/run: compile failed: $_cr_em"; return 1
      fi
      rm -f -- "$_cr_cfile" "$_cr_err" 2>/dev/null || true
      if ! mv -f -- "$_cr_tmp" "$_cr_bin" 2>/dev/null; then
        rm -f -- "$_cr_tmp" 2>/dev/null || true
        rerr "c/run: cannot publish cached binary"; return 1
      fi
    fi
    mkl; _cr_av=$RET
    lpushs "$_cr_av" "$_cr_bin"
    if [ "$_cr_args" -ne 0 ]; then
      llen _cr_an "$_cr_args"; _cr_i=0
      while [ "$_cr_i" -lt "$_cr_an" ]; do
        lget _cr_el "$_cr_args" "$_cr_i"; lpush "$_cr_av" "$_cr_el"
        _cr_i=$((_cr_i + 1))
      done
    fi
    run_proc_sh "$_cr_av" "$_cr_po" || return 1
    _cr_res=$RET
    if [ "$_cr_cached" -eq 1 ]; then mput "$_cr_res" "cached" "$V_TRUE"; else mput "$_cr_res" "cached" "$V_FALSE"; fi
    RET=$_cr_res; return 0
    ;;

  # ---- SHA-512 (cap: crypto-hash) ----
  hash/sha512)
    req1_cap_sh "hash/sha512" "crypto-hash" "S" || return 1
    vget _s5_s "$_v1"
    _s5_ln=0; _s5_r=$_s5_s
    while [ -n "$_s5_r" ]; do
      _s5_tl=${_s5_r#?}; _s5_ch=${_s5_r%"$_s5_tl"}; _s5_r=$_s5_tl
      ord_byte_sh "$_s5_ch"
      eval "SHAB_${_s5_ln}=\$RET"
      _s5_ln=$((_s5_ln + 1))
    done
    sha512_arr_sh "$_s5_ln"
    mks "$RET"; return 0
    ;;
  hash/sha512-bytes)
    req1_cap_sh "hash/sha512-bytes" "crypto-hash" "L" || return 1
    b64_read_byte_list_sh "hash/sha512-bytes" "$_v1" "SHAB" || return 1
    sha512_arr_sh "$RET"
    mks "$RET"; return 0
    ;;
  hash/hmac-sha512)
    ac 2 2 || return 1
    req_cap "crypto-hash" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _hm5_k "$_v1" _hm5_m "$_v2"
    _hm5_kn=0; _hm5_r=$_hm5_k
    while [ -n "$_hm5_r" ]; do
      _hm5_tl=${_hm5_r#?}; _hm5_ch=${_hm5_r%"$_hm5_tl"}; _hm5_r=$_hm5_tl
      ord_byte_sh "$_hm5_ch"
      eval "HM5K_${_hm5_kn}=\$RET"
      _hm5_kn=$((_hm5_kn + 1))
    done
    if [ "$_hm5_kn" -gt 128 ]; then
      _hm5_i=0
      while [ "$_hm5_i" -lt "$_hm5_kn" ]; do eval "SHAB_${_hm5_i}=\$HM5K_${_hm5_i}"; _hm5_i=$((_hm5_i + 1)); done
      sha512_arr_sh "$_hm5_kn"
      _hm5_hex=$RET; _hm5_i=0
      while [ "$_hm5_i" -lt 64 ]; do
        _hm5_r2=${_hm5_hex#??}; _hm5_p=${_hm5_hex%"$_hm5_r2"}; _hm5_hex=$_hm5_r2
        eval "HM5K_${_hm5_i}=\$((0x$_hm5_p))"
        _hm5_i=$((_hm5_i + 1))
      done
      _hm5_kn=64
    fi
    while [ "$_hm5_kn" -lt 128 ]; do
      eval "HM5K_${_hm5_kn}=0"
      _hm5_kn=$((_hm5_kn + 1))
    done
    _hm5_i=0
    while [ "$_hm5_i" -lt 128 ]; do
      eval "_hm5_kb=\$HM5K_${_hm5_i}"
      eval "SHAB_${_hm5_i}=\$((_hm5_kb ^ 54))"
      _hm5_i=$((_hm5_i + 1))
    done
    _hm5_mn=0; _hm5_r=$_hm5_m
    while [ -n "$_hm5_r" ]; do
      _hm5_tl=${_hm5_r#?}; _hm5_ch=${_hm5_r%"$_hm5_tl"}; _hm5_r=$_hm5_tl
      ord_byte_sh "$_hm5_ch"
      eval "SHAB_$((128 + _hm5_mn))=\$RET"
      _hm5_mn=$((_hm5_mn + 1))
    done
    sha512_arr_sh $((128 + _hm5_mn))
    _hm5_hex=$RET
    _hm5_i=0
    while [ "$_hm5_i" -lt 128 ]; do
      eval "_hm5_kb=\$HM5K_${_hm5_i}"
      eval "SHAB_${_hm5_i}=\$((_hm5_kb ^ 92))"
      _hm5_i=$((_hm5_i + 1))
    done
    _hm5_i=0
    while [ "$_hm5_i" -lt 64 ]; do
      _hm5_r2=${_hm5_hex#??}; _hm5_p=${_hm5_hex%"$_hm5_r2"}; _hm5_hex=$_hm5_r2
      eval "SHAB_$((128 + _hm5_i))=\$((0x$_hm5_p))"
      _hm5_i=$((_hm5_i + 1))
    done
    sha512_arr_sh 192
    mks "$RET"; return 0
    ;;

  # ---- Pure-Core RFC 8032 Ed25519 Signature Verification ----
  crypto/ed25519-verify?)
    ac 3 3 || return 1
    lget _v1 "$_al" 0; lget _v2 "$_al" 1; lget _v3 "$_al" 2
    rt "$_v1" L || return 1
    rt "$_v2" L || return 1
    rt "$_v3" L || return 1
    b64_read_byte_list_sh "crypto/ed25519-verify?" "$_v1" "EDPK" || return 1; _ed_pkn=$RET
    b64_read_byte_list_sh "crypto/ed25519-verify?" "$_v2" "EDMS" || return 1; _ed_msn=$RET
    b64_read_byte_list_sh "crypto/ed25519-verify?" "$_v3" "EDSG" || return 1; _ed_sgn=$RET
    if [ "$_ed_pkn" -ne 32 ]; then rerr "crypto/ed25519-verify?: pubkey must be 32 bytes"; return 1; fi
    if [ "$_ed_sgn" -ne 64 ]; then rerr "crypto/ed25519-verify?: signature must be 64 bytes"; return 1; fi
    if command -v python3 >/dev/null 2>&1; then
      _ed_pkh=""; _ed_i=0
      while [ "$_ed_i" -lt 32 ]; do eval "_ed_b=\$EDPK_${_ed_i}"; byte_to_hex2_sh "$_ed_b"; _ed_pkh="${_ed_pkh}${RET}"; _ed_i=$((_ed_i + 1)); done
      _ed_sgh=""; _ed_i=0
      while [ "$_ed_i" -lt 64 ]; do eval "_ed_b=\$EDSG_${_ed_i}"; byte_to_hex2_sh "$_ed_b"; _ed_sgh="${_ed_sgh}${RET}"; _ed_i=$((_ed_i + 1)); done
      if mk_priv_tmpdir_sh "shimu_ed_"; then
      _ed_md=$RET
      _ed_mf="${_ed_md}/msg"
      _ed_i=0
      while [ "$_ed_i" -lt "$_ed_msn" ]; do eval "SHAB_${_ed_i}=\$EDMS_${_ed_i}"; _ed_i=$((_ed_i + 1)); done
      if gz_write_bin_sh "$_ed_msn" "$_ed_mf"; then
        _ed_res=$(python3 -I -W ignore -c '
import hashlib, sys
pk = bytes.fromhex(sys.argv[1])
sig = bytes.fromhex(sys.argv[2])
with open(sys.argv[3], "rb") as f: msg = f.read()
p = (1 << 255) - 19
L = (1 << 252) + 27742317777372353535851937790883648493
d = (-121665 * pow(121666, p - 2, p)) % p
I = pow(2, (p - 1) // 4, p)
def unpack(b):
    y = int.from_bytes(b, "little") & ((1 << 255) - 1)
    if y >= p: return None
    sign = b[31] >> 7
    u = (y * y - 1) % p
    v = (d * y * y + 1) % p
    x = (u * pow(v, 3, p) * pow(u * pow(v, 7, p), (p - 5) // 8, p)) % p
    if (v * x * x - u) % p != 0:
        if (v * x * x + u) % p != 0: return None
        x = (x * I) % p
    if x == 0:
        if sign: return None
    elif (x & 1) != sign:
        x = p - x
    return (x, y, 1, (x * y) % p)
def padd(P, Q):
    x1, y1, z1, t1 = P; x2, y2, z2, t2 = Q
    A = ((y1 - x1) * (y2 - x2)) % p
    B = ((y1 + x1) * (y2 + x2)) % p
    C = (t1 * 2 * d * t2) % p
    D = (2 * z1 * z2) % p
    E, F, G, H = (B - A) % p, (D - C) % p, (D + C) % p, (B + A) % p
    return ((E * F) % p, (G * H) % p, (F * G) % p, (E * H) % p)
def smul(P, s):
    R = (0, 1, 1, 0); Q = P
    while s > 0:
        if s & 1: R = padd(R, Q)
        Q = padd(Q, Q); s >>= 1
    return R
S = int.from_bytes(sig[32:], "little")
if S >= L: print(0); sys.exit(0)
A = unpack(pk); R = unpack(sig[:32])
if A is None or R is None: print(0); sys.exit(0)
By = (4 * pow(5, p - 2, p)) % p
Bx = 15112221349535400772501151409588531511454012693041857206046113283949847762202
B = (Bx, By, 1, (Bx * By) % p)
h = int.from_bytes(hashlib.sha512(sig[:32] + pk + msg).digest(), "little") % L
P = smul(B, S)
Q = padd(R, smul(A, h))
print(1 if (P[0] * Q[2] - Q[0] * P[2]) % p == 0 and (P[1] * Q[2] - Q[1] * P[2]) % p == 0 else 0)
' "$_ed_pkh" "$_ed_sgh" "$_ed_mf" 2>/dev/null || true)
        rm -rf -- "$_ed_md" 2>/dev/null || /bin/rm -rf -- "$_ed_md" 2>/dev/null || true
        if [ "$_ed_res" = "1" ]; then RET=$V_TRUE; return 0
        elif [ "$_ed_res" = "0" ]; then RET=$V_FALSE; return 0; fi
      else
        rm -rf -- "$_ed_md" 2>/dev/null || /bin/rm -rf -- "$_ed_md" 2>/dev/null || true
      fi
      fi
    fi
    if ed25519_verify_pure_sh "$_ed_msn"; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  *)
    return 127
    ;;
  esac
}
