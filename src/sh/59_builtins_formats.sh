# @doc-module ZIP Archives, Strict UTF-8, TOML 1.0 & Hiccup XML
# @doc-desc Pure-core PKZIP archive create/list/extract (STORE & DEFLATE with CRC-32 and 16 MiB bomb guard), strict RFC 3629 UTF-8 codepoint primitives, TOML 1.0 parser/encoder, and Hiccup XML parser symmetric with svg/render.
# @doc-c-peer src/c/29j_builtins_formats.c

# @doc-group Pure-Core PKZIP Archives
# @doc-note Zero-dependency PKZIP archive creation, listing, and extraction reusing deterministic RFC 1951 DEFLATE/inflate and CRC-32 with path-traversal and 16 MiB cumulative bomb guards (core).
# @doc-fns zip/create zip/list zip/extract
# @doc-example (let ((z (zip/create (list (map "name" "hi.txt" "data" "hello zip"))))) (str/from-bytes (get (first (zip/extract z)) "bytes")))

# @doc-group Strict RFC 3629 UTF-8 Codepoint Primitives
# @doc-note Unicode scalar-value validation, counting, splitting, codepoint-indexed slicing, and encoding rejecting overlongs, UTF-16 surrogates, and >U+10FFFF (core).
# @doc-fns utf8/valid? utf8/len utf8/chars utf8/slice utf8/codepoints utf8/from-codepoints
# @doc-example (list (utf8/len "café🚀") (utf8/slice "café🚀" 3 5) (utf8/from-codepoints (list 99 97 102 233)))

# @doc-group TOML 1.0 & Hiccup XML Codecs
# @doc-note Pure-core TOML 1.0 parser/encoder and Hiccup XML parser producing (tag attrs children...) symmetric with svg/render (core; 4 MiB & nesting depth guards).
# @doc-fns toml/parse toml/encode xml/parse
# @doc-example (list (get (get (toml/parse "[pkg]\nname = \"shimu\"\nver = 1\n") "pkg") "name") (xml/parse "<svg w=\"10\"><rect/></svg>"))

# ---- Shared ZIP Helpers (sh) -----------------------------------------------
zip_safe_path_sh() {
  _zsp=$1
  [ -z "$_zsp" ] && return 1
  [ "${#_zsp}" -gt 4096 ] && return 1
  case $_zsp in
  .|/*|*\\*|..|../*|*/..|*/../*|[A-Za-z]:*) return 1 ;;
  esac
  return 0
}

zip_push16_sh() {
  lpushi "$1" $(($2 & 255))
  lpushi "$1" $((($2 >> 8) & 255))
}

zip_push32_sh() {
  lpushi "$1" $(($2 & 255))
  lpushi "$1" $((($2 >> 8) & 255))
  lpushi "$1" $((($2 >> 16) & 255))
  lpushi "$1" $((($2 >> 24) & 255))
}

zip_le16_sh() {
  eval "_zl0=\$ZIPB_${1}; _zl1=\$ZIPB_$(($1 + 1))"
  RET=$(( _zl0 | (_zl1 << 8) ))
}

zip_le32_sh() {
  eval "_zl0=\$ZIPB_${1}; _zl1=\$ZIPB_$(($1 + 1)); _zl2=\$ZIPB_$(($1 + 2)); _zl3=\$ZIPB_$(($1 + 3))"
  RET=$(( _zl0 | (_zl1 << 8) | (_zl2 << 16) | (_zl3 << 24) ))
}

zip_str_from_arr_sh() {
  # zip_str_from_arr_sh <off> <len> (reads ZIPB_*) -> RET=str, returns 1 if NUL found
  _zsa_o=$1; _zsa_n=$2; _zsa_i=0; _zsa_fmt=""
  while [ "$_zsa_i" -lt "$_zsa_n" ]; do
    eval "_zsa_b=\$ZIPB_$((_zsa_o + _zsa_i))"
    [ "$_zsa_b" -eq 0 ] && return 1
    byte_to_oct3_sh "$_zsa_b"
    _zsa_fmt="${_zsa_fmt}${RET}"
    _zsa_i=$((_zsa_i + 1))
  done
  if [ -z "$_zsa_fmt" ]; then
    RET=""
  else
    _zsa_s=$(printf "${_zsa_fmt}x")
    RET=${_zsa_s%x}
  fi
  return 0
}

zip_find_eocd_sh() {
  # zip_find_eocd_sh <len> (reads ZIPB_*) -> RET=eocd_off; returns 0 ok, 2 multi-disk, 1 missing
  _zfe_n=$1
  [ "$_zfe_n" -lt 22 ] && return 1
  _zfe_min=0; [ "$_zfe_n" -gt 65557 ] && _zfe_min=$((_zfe_n - 65557))
  _zfe_p=$((_zfe_n - 22))
  _zfe_md=0; _zfe_hfb=0; _zfe_fb=0
  while [ "$_zfe_p" -ge "$_zfe_min" ]; do
    eval "_b0=\$ZIPB_${_zfe_p}; _b1=\$ZIPB_$((_zfe_p+1)); _b2=\$ZIPB_$((_zfe_p+2)); _b3=\$ZIPB_$((_zfe_p+3))"
    if [ "$_b0" -eq 80 ] && [ "$_b1" -eq 75 ] && [ "$_b2" -eq 5 ] && [ "$_b3" -eq 6 ]; then
      zip_le16_sh $((_zfe_p + 20))
      if [ $((_zfe_p + 22 + RET)) -eq "$_zfe_n" ]; then
        zip_le16_sh $((_zfe_p + 4)); _zfe_dn=$RET
        zip_le16_sh $((_zfe_p + 6)); _zfe_cd=$RET
        zip_le16_sh $((_zfe_p + 8)); _zfe_ed=$RET
        zip_le16_sh $((_zfe_p + 10)); _zfe_et=$RET
        zip_le32_sh $((_zfe_p + 12)); _zfe_cs=$RET
        zip_le32_sh $((_zfe_p + 16)); _zfe_co=$RET
        if [ "$_zfe_dn" -ne 0 ] || [ "$_zfe_cd" -ne 0 ] || [ "$_zfe_ed" -ne "$_zfe_et" ]; then
          _zfe_md=1
        else
          _zfe_v=0
          if [ "$_zfe_co" -le "$_zfe_p" ] && [ "$_zfe_cs" -le $((_zfe_p - _zfe_co)) ]; then
            if [ "$_zfe_et" -eq 0 ]; then
              [ "$_zfe_cs" -eq 0 ] && [ "$_zfe_co" -eq "$_zfe_p" ] && _zfe_v=1
            elif [ "$_zfe_cs" -ge 46 ]; then
              eval "_c0=\$ZIPB_${_zfe_co}; _c1=\$ZIPB_$((_zfe_co+1)); _c2=\$ZIPB_$((_zfe_co+2)); _c3=\$ZIPB_$((_zfe_co+3))"
              [ "$_c0" -eq 80 ] && [ "$_c1" -eq 75 ] && [ "$_c2" -eq 1 ] && [ "$_c3" -eq 2 ] && _zfe_v=1
            fi
          fi
          if [ "$_zfe_v" -eq 1 ]; then RET=$_zfe_p; return 0; fi
          if [ "$_zfe_hfb" -eq 0 ]; then _zfe_hfb=1; _zfe_fb=$_zfe_p; fi
        fi
      fi
    fi
    _zfe_p=$((_zfe_p - 1))
  done
  if [ "$_zfe_hfb" -eq 1 ]; then RET=$_zfe_fb; return 0; fi
  [ "$_zfe_md" -eq 1 ] && return 2
  return 1
}

# ---- Pure POSIX sh RFC 1951 DEFLATE Inflate (BTYPE 0/1/2, zero PATH!) ------
inf_init_tables_sh() {
  [ "${INF_T_INIT:-0}" -eq 1 ] && return 0
  _ii=0
  for _v in 3 4 5 6 7 8 9 10 11 13 15 17 19 23 27 31 35 43 51 59 67 83 99 115 131 163 195 227 258; do
    eval "INF_LB_${_ii}=$_v"; _ii=$((_ii + 1))
  done
  _ii=0
  for _v in 0 0 0 0 0 0 0 0 1 1 1 1 2 2 2 2 3 3 3 3 4 4 4 4 5 5 5 5 0; do
    eval "INF_LE_${_ii}=$_v"; _ii=$((_ii + 1))
  done
  _ii=0
  for _v in 1 2 3 4 5 7 9 13 17 25 33 49 65 97 129 193 257 385 513 769 1025 1537 2049 3073 4097 6145 8193 12289 16385 24577; do
    eval "INF_DB_${_ii}=$_v"; _ii=$((_ii + 1))
  done
  _ii=0
  for _v in 0 0 0 0 1 1 2 2 3 3 4 4 5 5 6 6 7 7 8 8 9 9 10 10 11 11 12 12 13 13; do
    eval "INF_DE_${_ii}=$_v"; _ii=$((_ii + 1))
  done
  _ii=0
  for _v in 16 17 18 0 8 7 9 6 10 5 11 4 12 3 13 2 14 1 15; do
    eval "INF_CO_${_ii}=$_v"; _ii=$((_ii + 1))
  done
  INF_T_INIT=1
}

inf_bits_sh() {
  _ib_n=$1
  [ "$_ib_n" -eq 0 ] && { RET=0; return 0; }
  while [ "$_ir_bc" -lt "$_ib_n" ]; do
    [ "$_ir_p" -ge "$_ir_end" ] && return 1
    eval "_ib_b=\$ZIPB_${_ir_p}"
    _ir_p=$((_ir_p + 1))
    _ir_bb=$(( _ir_bb | (_ib_b << _ir_bc) ))
    _ir_bc=$((_ir_bc + 8))
  done
  RET=$(( _ir_bb & ((1 << _ib_n) - 1) ))
  _ir_bb=$(( _ir_bb >> _ib_n ))
  _ir_bc=$(( _ir_bc - _ib_n ))
  return 0
}

inf_build_huf_sh() {
  # inf_build_huf_sh <pfx> <len_pfx> <len_off> <nsym> <kind:0=cl,1=lit,2=dist>
  _ih_p=$1; _ih_lp=$2; _ih_lo=$3; _ih_n=$4; _ih_k=$5
  _ih_b=0
  while [ "$_ih_b" -le 15 ]; do eval "INF_${_ih_p}_C_${_ih_b}=0"; _ih_b=$((_ih_b + 1)); done
  _ih_i=0
  while [ "$_ih_i" -lt "$_ih_n" ]; do
    eval "_ih_l=\$${_ih_lp}_$((_ih_lo + _ih_i))"
    if [ "$_ih_l" -gt 15 ]; then return 1; fi
    if [ "$_ih_l" -gt 0 ]; then eval "INF_${_ih_p}_C_${_ih_l}=\$((INF_${_ih_p}_C_${_ih_l} + 1))"; fi
    _ih_i=$((_ih_i + 1))
  done
  _ih_left=1; _ih_code=0; _ih_off=0; _ih_b=1
  while [ "$_ih_b" -le 15 ]; do
    eval "_ih_cnt=\$INF_${_ih_p}_C_${_ih_b}"
    _ih_left=$(( (_ih_left << 1) - _ih_cnt ))
    [ "$_ih_left" -lt 0 ] && return 1
    eval "INF_${_ih_p}_F_${_ih_b}=\$_ih_code; INF_${_ih_p}_O_${_ih_b}=\$_ih_off; _ih_next_${_ih_b}=\$_ih_off"
    _ih_code=$(( (_ih_code + _ih_cnt) << 1 ))
    _ih_off=$(( _ih_off + _ih_cnt ))
    _ih_b=$((_ih_b + 1))
  done
  if [ "$_ih_left" -gt 0 ]; then
    if [ "$_ih_k" -eq 2 ] && [ "$_ih_off" -le 1 ]; then :
    elif [ "$_ih_k" -ne 2 ] && [ "$_ih_off" -eq 1 ]; then :
    else return 1
    fi
  fi
  _ih_i=0
  while [ "$_ih_i" -lt "$_ih_n" ]; do
    eval "_ih_l=\$${_ih_lp}_$((_ih_lo + _ih_i))"
    if [ "$_ih_l" -gt 0 ]; then
      eval "_ih_pos=\$_ih_next_${_ih_l}"
      eval "_ih_next_${_ih_l}=\$((_ih_pos + 1)); INF_${_ih_p}_S_${_ih_pos}=\$_ih_i"
    fi
    _ih_i=$((_ih_i + 1))
  done
  return 0
}

inf_dec_huf_sh() {
  _id_p=$1; _id_c=0; _id_l=1
  while [ "$_id_l" -le 15 ]; do
    if [ "$_ir_bc" -eq 0 ]; then
      [ "$_ir_p" -ge "$_ir_end" ] && return 1
      eval "_ir_bb=\$ZIPB_${_ir_p}"; _ir_p=$((_ir_p + 1)); _ir_bc=8
    fi
    _id_c=$(( (_id_c << 1) | (_ir_bb & 1) ))
    _ir_bb=$(( _ir_bb >> 1 )); _ir_bc=$(( _ir_bc - 1 ))
    eval "_id_cnt=\$INF_${_id_p}_C_${_id_l}; _id_fst=\$INF_${_id_p}_F_${_id_l}"
    _id_d=$((_id_c - _id_fst))
    if [ "$_id_d" -ge 0 ] && [ "$_id_d" -lt "$_id_cnt" ]; then
      eval "_id_o=\$INF_${_id_p}_O_${_id_l}"
      eval "RET=\$INF_${_id_p}_S_$((_id_o + _id_d))"
      return 0
    fi
    _id_l=$((_id_l + 1))
  done
  return 1
}

zip_inflate_pure_sh() {
  # zip_inflate_pure_sh <off> <csz> <max_out> -> fills SHAB_0.._io_n-1, _io_n, _io_dl (list); rc: 0=ok, 1=corrupt, 2=bomb
  inf_init_tables_sh
  _ir_p=$1; _ir_end=$(($1 + $2)); _io_max=$3
  _ir_bb=0; _ir_bc=0; _io_n=0
  mkl; _io_dl=$RET
  while :; do
    inf_bits_sh 1 || return 1; _ib_fin=$RET
    inf_bits_sh 2 || return 1; _ib_bt=$RET
    if [ "$_ib_bt" -eq 0 ]; then
      _ir_bb=0; _ir_bc=0
      [ $((_ir_p + 4)) -gt "$_ir_end" ] && return 1
      zip_le16_sh "$_ir_p"; _ib_bl=$RET
      zip_le16_sh $((_ir_p + 2)); _ib_nbl=$RET
      _ir_p=$((_ir_p + 4))
      if [ $((_ib_bl ^ _ib_nbl)) -ne 65535 ] || [ $((_ir_p + _ib_bl)) -gt "$_ir_end" ]; then return 1; fi
      [ $((_io_n + _ib_bl)) -gt "$_io_max" ] && return 2
      _ib_k=0
      while [ "$_ib_k" -lt "$_ib_bl" ]; do
        eval "_ib_b=\$ZIPB_$((_ir_p + _ib_k))"
        eval "SHAB_${_io_n}=\$_ib_b"
        lpushi "$_io_dl" "$_ib_b"
        _io_n=$((_io_n + 1)); _ib_k=$((_ib_k + 1))
      done
      _ir_p=$((_ir_p + _ib_bl))
    elif [ "$_ib_bt" -eq 1 ] || [ "$_ib_bt" -eq 2 ]; then
      if [ "$_ib_bt" -eq 1 ]; then
        _ib_i=0
        while [ "$_ib_i" -lt 144 ]; do eval "INF_LL_${_ib_i}=8"; _ib_i=$((_ib_i + 1)); done
        while [ "$_ib_i" -lt 256 ]; do eval "INF_LL_${_ib_i}=9"; _ib_i=$((_ib_i + 1)); done
        while [ "$_ib_i" -lt 280 ]; do eval "INF_LL_${_ib_i}=7"; _ib_i=$((_ib_i + 1)); done
        while [ "$_ib_i" -lt 288 ]; do eval "INF_LL_${_ib_i}=8"; _ib_i=$((_ib_i + 1)); done
        _ib_i=0
        while [ "$_ib_i" -lt 32 ]; do eval "INF_DL_${_ib_i}=5"; _ib_i=$((_ib_i + 1)); done
        inf_build_huf_sh "L" "INF_LL" 0 288 1 || return 1
        inf_build_huf_sh "D" "INF_DL" 0 32 2 || return 1
      else
        inf_bits_sh 5 || return 1; _ib_hl=$((RET + 257))
        inf_bits_sh 5 || return 1; _ib_hd=$((RET + 1))
        inf_bits_sh 4 || return 1; _ib_hc=$((RET + 4))
        [ "$_ib_hl" -gt 286 ] || [ "$_ib_hd" -gt 30 ] && return 1
        _ib_i=0; while [ "$_ib_i" -lt 19 ]; do eval "INF_CL_${_ib_i}=0"; _ib_i=$((_ib_i + 1)); done
        _ib_i=0
        while [ "$_ib_i" -lt "$_ib_hc" ]; do
          inf_bits_sh 3 || return 1
          eval "_ib_co=\$INF_CO_${_ib_i}; INF_CL_${_ib_co}=\$RET"
          _ib_i=$((_ib_i + 1))
        done
        inf_build_huf_sh "C" "INF_CL" 0 19 0 || return 1
        _ib_tot=$((_ib_hl + _ib_hd)); _ib_idx=0
        while [ "$_ib_idx" -lt "$_ib_tot" ]; do
          inf_dec_huf_sh "C" || return 1; _ib_cs=$RET
          if [ "$_ib_cs" -lt 16 ]; then
            eval "INF_LL_${_ib_idx}=\$_ib_cs"; _ib_idx=$((_ib_idx + 1))
          else
            if [ "$_ib_cs" -eq 16 ]; then
              [ "$_ib_idx" -eq 0 ] && return 1
              eval "_ib_rv=\$INF_LL_$((_ib_idx - 1))"
              inf_bits_sh 2 || return 1; _ib_rp=$((3 + RET))
            elif [ "$_ib_cs" -eq 17 ]; then
              _ib_rv=0; inf_bits_sh 3 || return 1; _ib_rp=$((3 + RET))
            else
              _ib_rv=0; inf_bits_sh 7 || return 1; _ib_rp=$((11 + RET))
            fi
            [ $((_ib_idx + _ib_rp)) -gt "$_ib_tot" ] && return 1
            while [ "$_ib_rp" -gt 0 ]; do
              eval "INF_LL_${_ib_idx}=\$_ib_rv"; _ib_idx=$((_ib_idx + 1)); _ib_rp=$((_ib_rp - 1))
            done
          fi
        done
        [ "${INF_LL_256:-0}" -eq 0 ] && return 1
        inf_build_huf_sh "L" "INF_LL" 0 "$_ib_hl" 1 || return 1
        inf_build_huf_sh "D" "INF_LL" "$_ib_hl" "$_ib_hd" 2 || return 1
      fi
      while :; do
        inf_dec_huf_sh "L" || return 1; _ib_s=$RET
        if [ "$_ib_s" -lt 256 ]; then
          [ "$_io_n" -ge "$_io_max" ] && return 2
          eval "SHAB_${_io_n}=\$_ib_s"; lpushi "$_io_dl" "$_ib_s"; _io_n=$((_io_n + 1))
        elif [ "$_ib_s" -eq 256 ]; then
          break
        elif [ "$_ib_s" -le 285 ]; then
          _ib_li=$((_ib_s - 257))
          eval "_ib_lb=\$INF_LB_${_ib_li}; _ib_le=\$INF_LE_${_ib_li}"
          _ib_ex=0; [ "$_ib_le" -gt 0 ] && { inf_bits_sh "$_ib_le" || return 1; _ib_ex=$RET; }
          _ib_ml=$((_ib_lb + _ib_ex))
          inf_dec_huf_sh "D" || return 1; _ib_ds=$RET
          [ "$_ib_ds" -ge 30 ] && return 1
          eval "_ib_db=\$INF_DB_${_ib_ds}; _ib_de=\$INF_DE_${_ib_ds}"
          _ib_dex=0; [ "$_ib_de" -gt 0 ] && { inf_bits_sh "$_ib_de" || return 1; _ib_dex=$RET; }
          _ib_dist=$((_ib_db + _ib_dex))
          [ "$_ib_dist" -gt "$_io_n" ] && return 1
          [ $((_io_n + _ib_ml)) -gt "$_io_max" ] && return 2
          _ib_k=0
          while [ "$_ib_k" -lt "$_ib_ml" ]; do
            eval "_ib_b=\$SHAB_$((_io_n - _ib_dist))"
            eval "SHAB_${_io_n}=\$_ib_b"; lpushi "$_io_dl" "$_ib_b"
            _io_n=$((_io_n + 1)); _ib_k=$((_ib_k + 1))
          done
        else
          return 1
        fi
      done
    else
      return 1
    fi
    [ "$_ib_fin" -eq 1 ] && break
  done
  while [ "$_ir_bc" -ge 8 ]; do _ir_p=$((_ir_p - 1)); _ir_bc=$((_ir_bc - 8)); done
  [ "$_ir_p" -ne "$_ir_end" ] && return 1
  return 0
}

# ---- Pure POSIX sh RFC 1951 Fixed-Huffman LZ77 Deflate (zero PATH!) --------
zdf_bits_sh() {
  _zdf_bb=$(( _zdf_bb | ($1 << _zdf_bc) ))
  _zdf_bc=$(( _zdf_bc + $2 ))
  while [ "$_zdf_bc" -ge 8 ]; do
    lpushi "$_zdf_out" $((_zdf_bb & 255))
    _zdf_bb=$(( _zdf_bb >> 8 )); _zdf_bc=$(( _zdf_bc - 8 ))
  done
}

zdf_huf_sh() {
  _zh_c=$1; _zh_n=$2; _zh_r=0; _zh_i=0
  while [ "$_zh_i" -lt "$_zh_n" ]; do
    _zh_r=$(( (_zh_r << 1) | ((_zh_c >> _zh_i) & 1) ))
    _zh_i=$((_zh_i + 1))
  done
  zdf_bits_sh "$_zh_r" "$_zh_n"
}

zdf_lit_sh() {
  if [ "$1" -le 143 ]; then zdf_huf_sh $((48 + $1)) 8
  elif [ "$1" -le 255 ]; then zdf_huf_sh $((400 + $1 - 144)) 9
  elif [ "$1" -le 279 ]; then zdf_huf_sh $(($1 - 256)) 7
  else zdf_huf_sh $((192 + $1 - 280)) 8
  fi
}

zip_deflate_pure_sh() {
  # zip_deflate_pure_sh <len> (reads SHAB_0..len-1) -> RET=list of raw DEFLATE bytes
  inf_init_tables_sh
  _zdf_n=$1; _zdf_bb=0; _zdf_bc=0; mkl; _zdf_out=$RET
  ZDF_GEN=$(( ${ZDF_GEN:-0} + 1 ))
  zdf_bits_sh 1 1
  zdf_bits_sh 1 2
  _zdf_p=0
  while [ "$_zdf_p" -lt "$_zdf_n" ]; do
    _zdf_bl=0; _zdf_bd=0
    if [ $((_zdf_p + 3)) -le "$_zdf_n" ]; then
      eval "_zb0=\$SHAB_${_zdf_p}; _zb1=\$SHAB_$((_zdf_p+1)); _zb2=\$SHAB_$((_zdf_p+2))"
      _zh=$(( ((_zb0 << 8) ^ (_zb1 << 4) ^ _zb2) & 4095 ))
      eval "_zpr=\${ZDFH_${ZDF_GEN}_${_zh}:--1}"
      eval "ZDFH_${ZDF_GEN}_${_zh}=\$_zdf_p"
      if [ "$_zpr" -ge 0 ] && [ $((_zdf_p - _zpr)) -le 32768 ] && [ $((_zdf_p - _zpr)) -ge 1 ]; then
        _zdf_d=$((_zdf_p - _zpr))
        _zdf_lim=$((_zdf_n - _zdf_p)); [ "$_zdf_lim" -gt 258 ] && _zdf_lim=258
        _zdf_ml=0
        while [ "$_zdf_ml" -lt "$_zdf_lim" ]; do
          eval "_za=\$SHAB_$((_zpr + _zdf_ml)); _zb=\$SHAB_$((_zdf_p + _zdf_ml))"
          [ "$_za" -ne "$_zb" ] && break
          _zdf_ml=$((_zdf_ml + 1))
        done
        if [ "$_zdf_ml" -ge 3 ]; then _zdf_bl=$_zdf_ml; _zdf_bd=$_zdf_d; fi
      fi
    fi
    if [ "$_zdf_bl" -ge 3 ]; then
      _zdf_li=28; _zdf_i=0
      while [ "$_zdf_i" -lt 28 ]; do
        eval "_zlb=\$INF_LB_$((_zdf_i + 1))"
        if [ "$_zdf_bl" -lt "$_zlb" ]; then _zdf_li=$_zdf_i; break; fi
        _zdf_i=$((_zdf_i + 1))
      done
      eval "_zlb=\$INF_LB_${_zdf_li}; _zle=\$INF_LE_${_zdf_li}"
      zdf_lit_sh $((257 + _zdf_li))
      [ "$_zle" -gt 0 ] && zdf_bits_sh $((_zdf_bl - _zlb)) "$_zle"
      _zdf_di=29; _zdf_i=0
      while [ "$_zdf_i" -lt 29 ]; do
        eval "_zdb=\$INF_DB_$((_zdf_i + 1))"
        if [ "$_zdf_bd" -lt "$_zdb" ]; then _zdf_di=$_zdf_i; break; fi
        _zdf_i=$((_zdf_i + 1))
      done
      eval "_zdb=\$INF_DB_${_zdf_di}; _zde=\$INF_DE_${_zdf_di}"
      zdf_huf_sh "$_zdf_di" 5
      [ "$_zde" -gt 0 ] && zdf_bits_sh $((_zdf_bd - _zdb)) "$_zde"
      _zdf_p=$((_zdf_p + _zdf_bl))
    else
      eval "_zb0=\$SHAB_${_zdf_p}"
      zdf_lit_sh "$_zb0"
      _zdf_p=$((_zdf_p + 1))
    fi
  done
  zdf_lit_sh 256
  if [ "$_zdf_bc" -gt 0 ]; then lpushi "$_zdf_out" $((_zdf_bb & 255)); fi
  RET=$_zdf_out
}

zip_inflate_raw_sh() {
  # zip_inflate_raw_sh <off> <csz> <max_out> -> fills SHAB_0.._io_n-1, _io_n, _io_dl; rc: 0=ok, 1=corrupt, 2=bomb
  _zir_o=$1; _zir_c=$2; _zir_m=$3
  if command -v python3 >/dev/null 2>&1 && command -v od >/dev/null 2>&1; then
    if mk_priv_tmpdir_sh "shimu_zin_"; then
      _zir_dir=$RET; _zir_f1="${_zir_dir}/in"; _zir_f2="${_zir_dir}/out"
      mkl; _zir_tmp=$RET; _zir_k=0
      while [ "$_zir_k" -lt "$_zir_c" ]; do
        eval "lpushi \"\$_zir_tmp\" \"\$ZIPB_$((_zir_o + _zir_k))\""
        _zir_k=$((_zir_k + 1))
      done
      if gz_write_list_sh "$_zir_tmp" "$_zir_c" "$_zir_f1"; then
        python3 -I -W ignore -c '
import sys, zlib
lim = int(sys.argv[3])
raw = open(sys.argv[1], "rb").read()
dc = zlib.decompressobj(-15)
try:
    out = dc.decompress(raw, lim + 1)
    if len(out) > lim: sys.exit(2)
    if not dc.eof:
        if dc.unconsumed_tail: sys.exit(2)
        sys.exit(1)
    fl = dc.flush()
    if len(out) + len(fl) > lim: sys.exit(2)
    if dc.unused_data: sys.exit(1)
    open(sys.argv[2], "wb").write(out + fl)
except zlib.error:
    sys.exit(1)
' "$_zir_f1" "$_zir_f2" "$_zir_m" 2>/dev/null
        _zir_rc=$?
        if [ "$_zir_rc" -eq 0 ] && gz_read_bin_to_list_sh "$_zir_f2" "$_zir_m"; then
          _io_dl=$RET
          rm -rf -- "$_zir_dir" 2>/dev/null || /bin/rm -rf -- "$_zir_dir" 2>/dev/null || true
          b64_read_byte_list_sh "zip/extract" "$_io_dl" "SHAB" || return 1
          _io_n=$RET
          return 0
        fi
        rm -rf -- "$_zir_dir" 2>/dev/null || /bin/rm -rf -- "$_zir_dir" 2>/dev/null || true
        [ "$_zir_rc" -eq 2 ] && return 2
        return 1
      fi
      rm -rf -- "$_zir_dir" 2>/dev/null || /bin/rm -rf -- "$_zir_dir" 2>/dev/null || true
    fi
  fi
  zip_inflate_pure_sh "$_zir_o" "$_zir_c" "$_zir_m"
  return $?
}

# ---- Strict RFC 3629 UTF-8 Helpers (sh) ------------------------------------
utf8_bytes_from_str_sh() {
  _ubs=$1; _ubn=0
  while [ -n "$_ubs" ]; do
    _ubr=${_ubs#?}; _ubc=${_ubs%"$_ubr"}; _ubs=$_ubr
    ord_byte_sh "$_ubc"
    eval "UTFB_${_ubn}=\$RET"
    _ubn=$((_ubn + 1))
  done
  RET=$_ubn
}

utf8_decode_one_sh() {
  _udp=$1; _udl=$2
  [ "$_udp" -ge "$_udl" ] && return 1
  eval "_ub0=\$UTFB_${_udp}"
  if [ "$_ub0" -lt 128 ]; then
    RET=$_ub0; _ud_adv=1; return 0
  fi
  if [ "$_ub0" -ge 194 ] && [ "$_ub0" -le 223 ]; then
    [ $((_udp + 2)) -gt "$_udl" ] && return 1
    eval "_ub1=\$UTFB_$((_udp + 1))"
    [ $((_ub1 & 192)) -ne 128 ] && return 1
    RET=$(( ((_ub0 & 31) << 6) | (_ub1 & 63) ))
    _ud_adv=2; return 0
  fi
  if [ "$_ub0" -ge 224 ] && [ "$_ub0" -le 239 ]; then
    [ $((_udp + 3)) -gt "$_udl" ] && return 1
    eval "_ub1=\$UTFB_$((_udp + 1)); _ub2=\$UTFB_$((_udp + 2))"
    if [ $((_ub1 & 192)) -ne 128 ] || [ $((_ub2 & 192)) -ne 128 ]; then return 1; fi
    _ucp=$(( ((_ub0 & 15) << 12) | ((_ub1 & 63) << 6) | (_ub2 & 63) ))
    if [ "$_ucp" -lt 2048 ] || { [ "$_ucp" -ge 55296 ] && [ "$_ucp" -le 57343 ]; }; then return 1; fi
    RET=$_ucp; _ud_adv=3; return 0
  fi
  if [ "$_ub0" -ge 240 ] && [ "$_ub0" -le 244 ]; then
    [ $((_udp + 4)) -gt "$_udl" ] && return 1
    eval "_ub1=\$UTFB_$((_udp + 1)); _ub2=\$UTFB_$((_udp + 2)); _ub3=\$UTFB_$((_udp + 3))"
    if [ $((_ub1 & 192)) -ne 128 ] || [ $((_ub2 & 192)) -ne 128 ] || [ $((_ub3 & 192)) -ne 128 ]; then return 1; fi
    _ucp=$(( ((_ub0 & 7) << 18) | ((_ub1 & 63) << 12) | ((_ub2 & 63) << 6) | (_ub3 & 63) ))
    if [ "$_ucp" -lt 65536 ] || [ "$_ucp" -gt 1114111 ]; then return 1; fi
    RET=$_ucp; _ud_adv=4; return 0
  fi
  return 1
}

utf8_valid_str_sh() {
  utf8_bytes_from_str_sh "$1"; _uvs_n=$RET; _uvs_p=0
  while [ "$_uvs_p" -lt "$_uvs_n" ]; do
    utf8_decode_one_sh "$_uvs_p" "$_uvs_n" || return 1
    _uvs_p=$((_uvs_p + _ud_adv))
  done
  return 0
}

utf8_cp_to_str_sh() {
  _uc=$1
  if [ "$_uc" -lt 128 ]; then
    byte_to_oct3_sh "$_uc"; _us=$(printf "${RET}x"); RET=${_us%x}
  elif [ "$_uc" -lt 2048 ]; then
    byte_to_oct3_sh $((192 | (_uc >> 6))); _o1=$RET
    byte_to_oct3_sh $((128 | (_uc & 63))); _o2=$RET
    _us=$(printf "${_o1}${_o2}x"); RET=${_us%x}
  elif [ "$_uc" -lt 65536 ]; then
    byte_to_oct3_sh $((224 | (_uc >> 12))); _o1=$RET
    byte_to_oct3_sh $((128 | ((_uc >> 6) & 63))); _o2=$RET
    byte_to_oct3_sh $((128 | (_uc & 63))); _o3=$RET
    _us=$(printf "${_o1}${_o2}${_o3}x"); RET=${_us%x}
  else
    byte_to_oct3_sh $((240 | (_uc >> 18))); _o1=$RET
    byte_to_oct3_sh $((128 | ((_uc >> 12) & 63))); _o2=$RET
    byte_to_oct3_sh $((128 | ((_uc >> 6) & 63))); _o3=$RET
    byte_to_oct3_sh $((128 | (_uc & 63))); _o4=$RET
    _us=$(printf "${_o1}${_o2}${_o3}${_o4}x"); RET=${_us%x}
  fi
}

# ---- TOML 1.0 Parser & Encoder (pure POSIX sh) -----------------------------
toml_meta_get_sh() {
  eval "RET=\${TMLM_${TML_GEN}_${1}:-0}"
}
toml_meta_set_sh() {
  eval "TMLM_${TML_GEN}_${1}=$2"
}

toml_close_tree_sh() {
  _tct_v=$1
  vtype _tct_t "$_tct_v"
  [ "$_tct_t" = "M" ] || return 0
  toml_meta_set_sh "$_tct_v" 2
  eval "_tct_n=\$VM_$_tct_v"
  push_sp
  eval "F${SP}_tcm=\$_tct_v; F${SP}_tcn=\$_tct_n; F${SP}_tci=0"
  while :; do
    eval "_tci=\$F${SP}_tci; _tcn=\$F${SP}_tcn; _tcm=\$F${SP}_tcm"
    [ "$_tci" -ge "$_tcn" ] && break
    eval "_tcv=\$VMV_${_tcm}_${_tci}"
    toml_close_tree_sh "$_tcv"
    eval "_tci=\$F${SP}_tci"; eval "F${SP}_tci=$((_tci + 1))"
  done
  pop_sp
}

toml_init_src_sh() {
  _ts=$1; TML_LEN=0; TML_POS=0; TML_DEP=0
  TML_GEN=$(( ${TML_GEN:-0} + 1 ))
  while [ -n "$_ts" ]; do
    _tr=${_ts#?}; _tc=${_ts%"$_tr"}; _ts=$_tr
    eval "TMLC_${TML_LEN}=\$_tc"
    TML_LEN=$((TML_LEN + 1))
  done
  if [ "$TML_LEN" -ge 3 ]; then
    ord_byte_sh "$TMLC_0"; _b0=$RET
    ord_byte_sh "$TMLC_1"; _b1=$RET
    ord_byte_sh "$TMLC_2"; _b2=$RET
    if [ "$_b0" -eq 239 ] && [ "$_b1" -eq 187 ] && [ "$_b2" -eq 191 ]; then TML_POS=3; fi
  fi
}

toml_cleanup_src_sh() {
  _tci=0
  while [ "$_tci" -lt "${TML_LEN:-0}" ]; do
    unset "TMLC_${_tci}"
    _tci=$((_tci + 1))
  done
  TML_LEN=0
}

toml_parse_doc_sh() {
  mkm; _tp_root=$RET; _tp_cur=$_tp_root
  toml_meta_set_sh "$_tp_root" 1
  while :; do
    toml_skip_ws_nl_com_sh || return 1
    [ "$TML_POS" -ge "$TML_LEN" ] && break
    eval "_tc=\$TMLC_${TML_POS}"
    if [ "$_tc" = "[" ]; then
      _tp_arr=0
      if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "[" ] && _tp_arr=1
      fi
      if [ "$_tp_arr" -eq 1 ]; then TML_POS=$((TML_POS + 2)); else TML_POS=$((TML_POS + 1)); fi
      toml_parse_key_path_sh || return 1; _tp_kp=$RET
      toml_skip_ws_sh
      if [ "$_tp_arr" -eq 1 ]; then
        if [ $((TML_POS + 1)) -ge "$TML_LEN" ]; then rerr "toml/parse: expected ']]' after array table header"; return 1; fi
        eval "_c1=\$TMLC_${TML_POS}; _c2=\$TMLC_$((TML_POS + 1))"
        if [ "$_c1" != "]" ] || [ "$_c2" != "]" ]; then rerr "toml/parse: expected ']]' after array table header"; return 1; fi
        TML_POS=$((TML_POS + 2))
      else
        if [ "$TML_POS" -ge "$TML_LEN" ]; then rerr "toml/parse: expected ']' after table header"; return 1; fi
        eval "_c1=\$TMLC_${TML_POS}"
        if [ "$_c1" != "]" ]; then rerr "toml/parse: expected ']' after table header"; return 1; fi
        TML_POS=$((TML_POS + 1))
      fi
      toml_skip_eol_sh; _tp_er=$?
      if [ "$_tp_er" -eq 2 ]; then return 1; fi
      if [ "$_tp_er" -ne 0 ]; then rerr "toml/parse: unexpected trailing tokens after table header"; return 1; fi
      _tp_t=$_tp_root; llen _tp_kn "$_tp_kp"; _tp_i=0
      while [ $((_tp_i + 1)) -lt "$_tp_kn" ]; do
        lget _tp_sv "$_tp_kp" "$_tp_i"; vget _tp_seg "$_tp_sv"
        if mget "$_tp_t" "$_tp_seg"; then
          _tp_ex=$RET; vtype _tp_et "$_tp_ex"
          if [ "$_tp_et" = "M" ]; then
            toml_meta_get_sh "$_tp_ex"
            if [ "$RET" -eq 2 ]; then rerr "toml/parse: cannot modify inline table '${_tp_seg}'"; return 1; fi
            _tp_t=$_tp_ex
          elif [ "$_tp_et" = "L" ]; then
            toml_meta_get_sh "$_tp_ex"; _tp_lm=$RET
            llen _tp_ln "$_tp_ex"
            if [ "$_tp_lm" -eq 4 ] && [ "$_tp_ln" -gt 0 ]; then
              lget _tp_le "$_tp_ex" $((_tp_ln - 1)); vtype _tp_lt "$_tp_le"
              if [ "$_tp_lt" = "M" ]; then _tp_t=$_tp_le; else rerr "toml/parse: cannot traverse non-table '${_tp_seg}'"; return 1; fi
            else
              rerr "toml/parse: cannot traverse non-table '${_tp_seg}'"; return 1
            fi
          else
            rerr "toml/parse: cannot traverse non-table '${_tp_seg}'"; return 1
          fi
        else
          mkm; _tp_sub=$RET; mput "$_tp_t" "$_tp_seg" "$_tp_sub"; toml_meta_set_sh "$_tp_sub" 0; _tp_t=$_tp_sub
        fi
        _tp_i=$((_tp_i + 1))
      done
      lget _tp_lv "$_tp_kp" $((_tp_kn - 1)); vget _tp_last "$_tp_lv"
      if [ "$_tp_arr" -eq 1 ]; then
        if mget "$_tp_t" "$_tp_last"; then
          _tp_ex=$RET; vtype _tp_et "$_tp_ex"
          toml_meta_get_sh "$_tp_ex"; _tp_lm=$RET
          if [ "$_tp_et" != "L" ] || [ "$_tp_lm" -ne 4 ]; then rerr "toml/parse: cannot redefine '${_tp_last}' as array of tables"; return 1; fi
          mkm; _tp_nt=$RET; toml_meta_set_sh "$_tp_nt" 1; lpush "$_tp_ex" "$_tp_nt"; _tp_cur=$_tp_nt
        else
          mkl; _tp_al=$RET; mkm; _tp_nt=$RET
          toml_meta_set_sh "$_tp_al" 4; toml_meta_set_sh "$_tp_nt" 1
          lpush "$_tp_al" "$_tp_nt"; mput "$_tp_t" "$_tp_last" "$_tp_al"; _tp_cur=$_tp_nt
        fi
      else
        if mget "$_tp_t" "$_tp_last"; then
          _tp_ex=$RET; vtype _tp_et "$_tp_ex"
          if [ "$_tp_et" != "M" ]; then rerr "toml/parse: cannot redefine '${_tp_last}' as table"; return 1; fi
          toml_meta_get_sh "$_tp_ex"; _tp_ms=$RET
          if [ "$_tp_ms" -eq 1 ]; then rerr "toml/parse: duplicate table header '${_tp_last}'"; return 1; fi
          if [ "$_tp_ms" -eq 2 ]; then rerr "toml/parse: cannot modify inline table '${_tp_last}'"; return 1; fi
          if [ "$_tp_ms" -eq 3 ]; then rerr "toml/parse: cannot redefine '${_tp_last}' as table"; return 1; fi
          toml_meta_set_sh "$_tp_ex" 1
          _tp_cur=$_tp_ex
        else
          mkm; _tp_nt=$RET; toml_meta_set_sh "$_tp_nt" 1; mput "$_tp_t" "$_tp_last" "$_tp_nt"; _tp_cur=$_tp_nt
        fi
      fi
      continue
    fi
    toml_parse_key_path_sh || return 1; _tp_kp=$RET
    toml_skip_ws_sh
    if [ "$TML_POS" -ge "$TML_LEN" ]; then rerr "toml/parse: expected '=' after key"; return 1; fi
    eval "_tc=\$TMLC_${TML_POS}"
    if [ "$_tc" != "=" ]; then rerr "toml/parse: expected '=' after key"; return 1; fi
    TML_POS=$((TML_POS + 1))
    toml_parse_val_sh || return 1; _tp_v=$RET
    toml_skip_eol_sh; _tp_er=$?
    if [ "$_tp_er" -eq 2 ]; then return 1; fi
    if [ "$_tp_er" -ne 0 ]; then rerr "toml/parse: unexpected trailing tokens on line"; return 1; fi
    toml_set_dotted_sh "$_tp_cur" "$_tp_kp" "$_tp_v" 3 || return 1
  done
  RET=$_tp_root; return 0
}

toml_skip_ws_sh() {
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    case $_tc in ' '|"$TAB") TML_POS=$((TML_POS + 1)) ;; *) break ;; esac
  done
}

toml_skip_comment_sh() {
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    [ "$_tc" = "$NL" ] && break
    if [ "$_tc" = "$CR" ]; then
      if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "$NL" ] && break
      fi
      rerr "toml/parse: invalid control character in comment"; return 1
    fi
    ord_byte_sh "$_tc"; _tbv=$RET
    if [ "$_tbv" -eq 127 ] || { [ "$_tbv" -lt 32 ] && [ "$_tbv" -ne 9 ]; }; then
      rerr "toml/parse: invalid control character in comment"; return 1
    fi
    TML_POS=$((TML_POS + 1))
  done
  return 0
}

toml_skip_ws_nl_com_sh() {
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    case $_tc in
    ' '|"$TAB"|"$NL") TML_POS=$((TML_POS + 1)) ;;
    "$CR")
      if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        if [ "$_tc2" = "$NL" ]; then TML_POS=$((TML_POS + 2)); continue; fi
      fi
      rerr "toml/parse: bare CR not allowed"; return 1 ;;
    '#') toml_skip_comment_sh || return 1 ;;
    *) break ;;
    esac
  done
  return 0
}

toml_skip_eol_sh() {
  # Returns: 0=ok, 1=trailing tokens, 2=comment error already raised
  toml_skip_ws_sh
  if [ "$TML_POS" -lt "$TML_LEN" ]; then
    eval "_tc=\$TMLC_${TML_POS}"
    if [ "$_tc" = "#" ]; then
      toml_skip_comment_sh || return 2
    fi
  fi
  [ "$TML_POS" -ge "$TML_LEN" ] && return 0
  eval "_tc=\$TMLC_${TML_POS}"
  if [ "$_tc" = "$CR" ]; then
    if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
      eval "_tc2=\$TMLC_$((TML_POS + 1))"
      if [ "$_tc2" = "$NL" ]; then TML_POS=$((TML_POS + 2)); return 0; fi
    fi
    return 1
  fi
  if [ "$_tc" = "$NL" ]; then TML_POS=$((TML_POS + 1)); return 0; fi
  return 1
}

toml_hex_dig_sh() {
  case $1 in
  [0-9]) RET=$1; return 0 ;;
  a|A) RET=10; return 0 ;; b|B) RET=11; return 0 ;; c|C) RET=12; return 0 ;;
  d|D) RET=13; return 0 ;; e|E) RET=14; return 0 ;; f|F) RET=15; return 0 ;;
  *) return 1 ;;
  esac
}

toml_parse_basic_str_sh() {
  _tml_ml=$1
  if [ "$_tml_ml" -eq 1 ]; then
    TML_POS=$((TML_POS + 3))
    if [ "$TML_POS" -lt "$TML_LEN" ]; then
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" = "$CR" ] && [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "$NL" ] && TML_POS=$((TML_POS + 2))
      elif [ "$_tc" = "$NL" ]; then
        TML_POS=$((TML_POS + 1))
      fi
    fi
  else
    TML_POS=$((TML_POS + 1))
  fi
  _tbs=""
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    if [ "$_tml_ml" -eq 1 ] && [ "$_tc" = '"' ] && [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_tc1=\$TMLC_$((TML_POS + 1)); _tc2=\$TMLC_$((TML_POS + 2))"
      if [ "$_tc1" = '"' ] && [ "$_tc2" = '"' ]; then
        _qr=0
        while [ $((TML_POS + _qr)) -lt "$TML_LEN" ]; do
          eval "_tq=\$TMLC_$((TML_POS + _qr))"
          [ "$_tq" = '"' ] || break
          _qr=$((_qr + 1))
        done
        if [ "$_qr" -le 5 ]; then
          _qk=3
          while [ "$_qk" -lt "$_qr" ]; do _tbs="${_tbs}\""; _qk=$((_qk + 1)); done
          TML_POS=$((TML_POS + _qr)); RET=$_tbs; return 0
        fi
        rerr "toml/parse: invalid multiline basic string quotes"; return 1
      fi
    fi
    if [ "$_tml_ml" -eq 0 ] && [ "$_tc" = '"' ]; then
      TML_POS=$((TML_POS + 1)); RET=$_tbs; return 0
    fi
    if [ "$_tml_ml" -eq 0 ] && { [ "$_tc" = "$NL" ] || [ "$_tc" = "$CR" ]; }; then
      rerr "toml/parse: unterminated string"; return 1
    fi
    ord_byte_sh "$_tc"; _tbv=$RET
    if [ "$_tbv" -eq 127 ] || { [ "$_tbv" -lt 32 ] && [ "$_tbv" -ne 9 ] && ! { [ "$_tml_ml" -eq 1 ] && { [ "$_tbv" -eq 10 ] || [ "$_tbv" -eq 13 ]; }; }; }; then
      rerr "toml/parse: invalid control character in string"; return 1
    fi
    if [ "$_tml_ml" -eq 1 ] && [ "$_tc" = "$CR" ]; then
      _tb_cr=0
      if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "$NL" ] && _tb_cr=1
      fi
      if [ "$_tb_cr" -eq 0 ]; then rerr "toml/parse: invalid control character in string"; return 1; fi
    fi
    if [ "$_tc" = '\' ]; then
      TML_POS=$((TML_POS + 1))
      if [ "$TML_POS" -ge "$TML_LEN" ]; then rerr "toml/parse: unterminated escape"; return 1; fi
      eval "_te=\$TMLC_${TML_POS}"; TML_POS=$((TML_POS + 1))
      if [ "$_tml_ml" -eq 1 ]; then
        case $_te in
        ' '|"$TAB"|"$CR"|"$NL")
          _snl=0; [ "$_te" = "$NL" ] && _snl=1
          if [ "$_te" = "$CR" ]; then
            if [ "$TML_POS" -lt "$TML_LEN" ]; then
              eval "_tw0=\$TMLC_${TML_POS}"
              if [ "$_tw0" = "$NL" ]; then TML_POS=$((TML_POS + 1)); _snl=1
              else rerr "toml/parse: invalid escape"; return 1; fi
            else rerr "toml/parse: invalid escape"; return 1; fi
          fi
          while [ "$TML_POS" -lt "$TML_LEN" ]; do
            eval "_tw=\$TMLC_${TML_POS}"
            case $_tw in
            ' '|"$TAB") TML_POS=$((TML_POS + 1)) ;;
            "$NL") _snl=1; TML_POS=$((TML_POS + 1)) ;;
            "$CR")
              if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
                eval "_tw2=\$TMLC_$((TML_POS + 1))"
                if [ "$_tw2" = "$NL" ]; then _snl=1; TML_POS=$((TML_POS + 2)); continue; fi
              fi
              break ;;
            *) break ;;
            esac
          done
          if [ "$_snl" -eq 0 ]; then rerr "toml/parse: invalid escape"; return 1; fi
          continue ;;
        esac
      fi
      case $_te in
      b) _tbs="${_tbs}$(printf '\010')" ;;
      t) _tbs="${_tbs}${TAB}" ;;
      n) _tbs="${_tbs}${NL}" ;;
      f) _tbs="${_tbs}${CH_FF}" ;;
      r) _tbs="${_tbs}${CR}" ;;
      '"') _tbs="${_tbs}\"" ;;
      '\') _tbs="${_tbs}\\" ;;
      u|U)
        _un=4; [ "$_te" = "U" ] && _un=8
        if [ $((TML_POS + _un)) -gt "$TML_LEN" ]; then rerr "toml/parse: truncated unicode escape"; return 1; fi
        _ucp=0; _uk=0
        while [ "$_uk" -lt "$_un" ]; do
          eval "_uh=\$TMLC_${TML_POS}"; TML_POS=$((TML_POS + 1))
          if ! toml_hex_dig_sh "$_uh"; then rerr "toml/parse: invalid unicode escape"; return 1; fi
          _ucp=$(( (_ucp << 4) | RET ))
          _uk=$((_uk + 1))
        done
        if [ "$_ucp" -eq 0 ] || { [ "$_ucp" -ge 55296 ] && [ "$_ucp" -le 57343 ]; } || [ "$_ucp" -gt 1114111 ]; then
          rerr "toml/parse: invalid unicode scalar value"; return 1
        fi
        utf8_cp_to_str_sh "$_ucp"
        _tbs="${_tbs}${RET}" ;;
      [\ -~]) rerr "toml/parse: invalid escape '\\${_te}'"; return 1 ;;
      *) rerr "toml/parse: invalid escape"; return 1 ;;
      esac
    else
      if [ "$_tml_ml" -eq 1 ] && [ "$_tc" = "$CR" ]; then
        _tbs="${_tbs}${NL}"; TML_POS=$((TML_POS + 2)); continue
      fi
      _tbs="${_tbs}${_tc}"; TML_POS=$((TML_POS + 1))
    fi
  done
  rerr "toml/parse: unterminated string"; return 1
}

toml_parse_lit_str_sh() {
  _tml_ml=$1
  if [ "$_tml_ml" -eq 1 ]; then
    TML_POS=$((TML_POS + 3))
    if [ "$TML_POS" -lt "$TML_LEN" ]; then
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" = "$CR" ] && [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "$NL" ] && TML_POS=$((TML_POS + 2))
      elif [ "$_tc" = "$NL" ]; then
        TML_POS=$((TML_POS + 1))
      fi
    fi
  else
    TML_POS=$((TML_POS + 1))
  fi
  _tls=""
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    if [ "$_tml_ml" -eq 1 ] && [ "$_tc" = "'" ] && [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_tc1=\$TMLC_$((TML_POS + 1)); _tc2=\$TMLC_$((TML_POS + 2))"
      if [ "$_tc1" = "'" ] && [ "$_tc2" = "'" ]; then
        _qr=0
        while [ $((TML_POS + _qr)) -lt "$TML_LEN" ]; do
          eval "_tq=\$TMLC_$((TML_POS + _qr))"
          [ "$_tq" = "'" ] || break
          _qr=$((_qr + 1))
        done
        if [ "$_qr" -le 5 ]; then
          _qk=3
          while [ "$_qk" -lt "$_qr" ]; do _tls="${_tls}'"; _qk=$((_qk + 1)); done
          TML_POS=$((TML_POS + _qr)); RET=$_tls; return 0
        fi
        rerr "toml/parse: invalid multiline literal string quotes"; return 1
      fi
    fi
    if [ "$_tml_ml" -eq 0 ] && [ "$_tc" = "'" ]; then
      TML_POS=$((TML_POS + 1)); RET=$_tls; return 0
    fi
    if [ "$_tml_ml" -eq 0 ] && { [ "$_tc" = "$NL" ] || [ "$_tc" = "$CR" ]; }; then
      rerr "toml/parse: unterminated literal string"; return 1
    fi
    ord_byte_sh "$_tc"; _tbv=$RET
    if [ "$_tbv" -eq 127 ] || { [ "$_tbv" -lt 32 ] && [ "$_tbv" -ne 9 ] && ! { [ "$_tml_ml" -eq 1 ] && { [ "$_tbv" -eq 10 ] || [ "$_tbv" -eq 13 ]; }; }; }; then
      rerr "toml/parse: invalid control character in literal string"; return 1
    fi
    if [ "$_tml_ml" -eq 1 ] && [ "$_tc" = "$CR" ]; then
      _tl_cr=0
      if [ $((TML_POS + 1)) -lt "$TML_LEN" ]; then
        eval "_tc2=\$TMLC_$((TML_POS + 1))"
        [ "$_tc2" = "$NL" ] && _tl_cr=1
      fi
      if [ "$_tl_cr" -eq 0 ]; then rerr "toml/parse: invalid control character in literal string"; return 1; fi
      _tls="${_tls}${NL}"; TML_POS=$((TML_POS + 2)); continue
    fi
    _tls="${_tls}${_tc}"; TML_POS=$((TML_POS + 1))
  done
  rerr "toml/parse: unterminated literal string"; return 1
}

toml_parse_key_part_sh() {
  toml_skip_ws_sh
  if [ "$TML_POS" -ge "$TML_LEN" ]; then rerr "toml/parse: expected key"; return 1; fi
  eval "_tc=\$TMLC_${TML_POS}"
  if [ "$_tc" = '"' ]; then
    if [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_t1=\$TMLC_$((TML_POS + 1)); _t2=\$TMLC_$((TML_POS + 2))"
      if [ "$_t1" = '"' ] && [ "$_t2" = '"' ]; then rerr "toml/parse: multiline string not allowed as key"; return 1; fi
    fi
    toml_parse_basic_str_sh 0; return $?
  fi
  if [ "$_tc" = "'" ]; then
    if [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_t1=\$TMLC_$((TML_POS + 1)); _t2=\$TMLC_$((TML_POS + 2))"
      if [ "$_t1" = "'" ] && [ "$_t2" = "'" ]; then rerr "toml/parse: multiline string not allowed as key"; return 1; fi
    fi
    toml_parse_lit_str_sh 0; return $?
  fi
  _tk=""
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    case $_tc in
    [A-Za-z0-9_-]) _tk="${_tk}${_tc}"; TML_POS=$((TML_POS + 1)) ;;
    *) break ;;
    esac
  done
  if [ -z "$_tk" ]; then rerr "toml/parse: invalid key"; return 1; fi
  RET=$_tk; return 0
}

toml_parse_key_path_sh() {
  mkl; _tkp=$RET; _tkd=0
  while :; do
    toml_parse_key_part_sh || return 1
    mks "$RET"; lpush "$_tkp" "$RET"
    _tkd=$((_tkd + 1))
    if [ "$_tkd" -gt 64 ]; then rerr "toml/parse: key path too deep"; return 1; fi
    toml_skip_ws_sh
    if [ "$TML_POS" -lt "$TML_LEN" ]; then
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" = "." ]; then TML_POS=$((TML_POS + 1)); continue; fi
    fi
    break
  done
  RET=$_tkp; return 0
}

toml_set_dotted_sh() {
  # toml_set_dotted_sh <tbl_mid> <path_lid> <val_vid> <new_sub_state>
  _tsd_c=$1; _tsd_p=$2; _tsd_v=$3; _tsd_st=$4
  llen _tsd_n "$_tsd_p"; _tsd_i=0
  while [ $((_tsd_i + 1)) -lt "$_tsd_n" ]; do
    lget _tsd_kv "$_tsd_p" "$_tsd_i"; vget _tsd_k "$_tsd_kv"
    if mget "$_tsd_c" "$_tsd_k"; then
      _tsd_ex=$RET; vtype _tsd_et "$_tsd_ex"
      if [ "$_tsd_et" != "M" ]; then rerr "toml/parse: cannot redefine key '${_tsd_k}' as table"; return 1; fi
      toml_meta_get_sh "$_tsd_ex"
      if [ "$RET" -eq 2 ]; then rerr "toml/parse: cannot modify inline table '${_tsd_k}'"; return 1; fi
      if [ "$RET" -eq 1 ]; then rerr "toml/parse: cannot extend table '${_tsd_k}' with dotted key"; return 1; fi
      if [ "$RET" -eq 0 ]; then toml_meta_set_sh "$_tsd_ex" "$_tsd_st"; fi
      _tsd_c=$_tsd_ex
    else
      mkm; _tsd_sub=$RET; mput "$_tsd_c" "$_tsd_k" "$_tsd_sub"
      toml_meta_set_sh "$_tsd_sub" "$_tsd_st"
      _tsd_c=$_tsd_sub
    fi
    _tsd_i=$((_tsd_i + 1))
  done
  lget _tsd_lv "$_tsd_p" $((_tsd_n - 1)); vget _tsd_lk "$_tsd_lv"
  if mget "$_tsd_c" "$_tsd_lk"; then rerr "toml/parse: duplicate key '${_tsd_lk}'"; return 1; fi
  mput "$_tsd_c" "$_tsd_lk" "$_tsd_v"
  return 0
}

toml_parse_radix_int_sh() {
  _tri_s=$1; _tri_b=$2
  [ -z "$_tri_s" ] && return 1
  case $_tri_s in _*|*_) return 1 ;; esac
  _tri_v=0; _tri_pu=0; _tri_g=0
  while [ -n "$_tri_s" ]; do
    _tri_r=${_tri_s#?}; _tri_c=${_tri_s%"$_tri_r"}; _tri_s=$_tri_r
    if [ "$_tri_c" = "_" ]; then
      [ "$_tri_pu" -eq 1 ] && return 1
      _tri_pu=1; continue
    fi
    _tri_pu=0
    toml_hex_dig_sh "$_tri_c" || return 1
    _tri_d=$RET
    [ "$_tri_d" -ge "$_tri_b" ] && return 1
    if [ "$_tri_v" -gt $(( (9223372036854775807 - _tri_d) / _tri_b )) ]; then return 1; fi
    _tri_v=$((_tri_v * _tri_b + _tri_d)); _tri_g=1
  done
  [ "$_tri_g" -eq 0 ] && return 1
  RET=$_tri_v; return 0
}

toml_parse_dec_int_sh() {
  _tdi_s=$1; _tdi_neg=0
  [ -z "$_tdi_s" ] && return 1
  case $_tdi_s in
  +*) _tdi_s=${_tdi_s#+} ;;
  -*) _tdi_neg=1; _tdi_s=${_tdi_s#-} ;;
  esac
  [ -z "$_tdi_s" ] && return 1
  case $_tdi_s in _*|*_) return 1 ;; 0?*) return 1 ;; esac
  _tdi_cl=""; _tdi_pu=0
  while [ -n "$_tdi_s" ]; do
    _tdi_r=${_tdi_s#?}; _tdi_c=${_tdi_s%"$_tdi_r"}; _tdi_s=$_tdi_r
    if [ "$_tdi_c" = "_" ]; then
      [ "$_tdi_pu" -eq 1 ] && return 1
      _tdi_pu=1; continue
    fi
    _tdi_pu=0
    case $_tdi_c in [0-9]) _tdi_cl="${_tdi_cl}${_tdi_c}" ;; *) return 1 ;; esac
  done
  [ -z "$_tdi_cl" ] && return 1
  [ "$_tdi_neg" -eq 1 ] && _tdi_cl="-${_tdi_cl}"
  if ! is_int "$_tdi_cl"; then return 1; fi
  if [ "$_tdi_cl" = "-0" ]; then RET=0; else RET=$_tdi_cl; fi
  return 0
}

toml_dec2_sh() {
  case $1 in
  [0-9][0-9])
    _d2a=${1%?}; _d2b=${1#?}
    RET=$(( _d2a * 10 + _d2b ))
    return 0 ;;
  *) return 1 ;;
  esac
}

toml_valid_date_sh() {
  case $1 in
  [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9])
    _vdy=${1%%-*}; _vdy1=${_vdy%??}; _vdy2=${_vdy#??}
    _vdm=${1#*-}; _vdm=${_vdm%-*}; _vdd=${1##*-}
    toml_dec2_sh "$_vdy1" || return 1; _vdy1i=$RET
    toml_dec2_sh "$_vdy2" || return 1; _vdy2i=$RET
    toml_dec2_sh "$_vdm" || return 1; _vdmi=$RET
    toml_dec2_sh "$_vdd" || return 1; _vddi=$RET
    if [ "$_vdmi" -lt 1 ] || [ "$_vdmi" -gt 12 ] || [ "$_vddi" -lt 1 ]; then return 1; fi
    _vdyr=$((_vdy1i * 100 + _vdy2i))
    _vdmd=31
    case $_vdmi in
    4|6|9|11) _vdmd=30 ;;
    2)
      if { [ $((_vdyr % 4)) -eq 0 ] && [ $((_vdyr % 100)) -ne 0 ]; } || [ $((_vdyr % 400)) -eq 0 ]; then
        _vdmd=29
      else
        _vdmd=28
      fi ;;
    esac
    [ "$_vddi" -le "$_vdmd" ]
    return $? ;;
  *) return 1 ;;
  esac
}

toml_valid_time_sh() {
  # toml_valid_time_sh <str> <allow_tz:0|1>
  _vt_s=$1; _vt_tz=$2
  case $_vt_s in
  [0-9][0-9]:[0-9][0-9]:[0-9][0-9]*) ;;
  *) return 1 ;;
  esac
  _vt_hh=${_vt_s%%:*}
  _vt_r1=${_vt_s#*:}; _vt_mm=${_vt_r1%%:*}
  _vt_r2=${_vt_r1#*:}; _vt_ss=${_vt_r2%"${_vt_r2#??}"}
  _vt_tail=${_vt_r2#??}
  toml_dec2_sh "$_vt_hh" || return 1; [ "$RET" -le 23 ] || return 1
  toml_dec2_sh "$_vt_mm" || return 1; [ "$RET" -le 59 ] || return 1
  toml_dec2_sh "$_vt_ss" || return 1; [ "$RET" -le 60 ] || return 1
  case $_vt_tail in
  .*)
    _vt_tail=${_vt_tail#.}
    case $_vt_tail in [0-9]*) ;; *) return 1 ;; esac
    while :; do
      case $_vt_tail in [0-9]*) _vt_tail=${_vt_tail#?} ;; *) break ;; esac
    done ;;
  esac
  [ -z "$_vt_tail" ] && return 0
  [ "$_vt_tz" -eq 0 ] && return 1
  case $_vt_tail in
  Z|z) return 0 ;;
  [+-][0-9][0-9]:[0-9][0-9])
    _vt_o=${_vt_tail#?}
    toml_dec2_sh "${_vt_o%:*}" || return 1; [ "$RET" -le 23 ] || return 1
    toml_dec2_sh "${_vt_o#*:}" || return 1; [ "$RET" -le 59 ] || return 1
    return 0 ;;
  *) return 1 ;;
  esac
}

toml_valid_float_or_dt_sh() {
  _tfd=$1
  case $_tfd in
  inf|+inf|-inf|nan|+nan|-nan) return 0 ;;
  [0-9][0-9]:*)
    toml_valid_time_sh "$_tfd" 0; return $? ;;
  [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9])
    toml_valid_date_sh "$_tfd"; return $? ;;
  [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9][Tt\ ]*)
    _tfd_r=${_tfd#??????????}; _tfd_d=${_tfd%"$_tfd_r"}; _tfd_t=${_tfd_r#?}
    toml_valid_date_sh "$_tfd_d" || return 1
    toml_valid_time_sh "$_tfd_t" 1; return $? ;;
  esac
  _tfs=$_tfd
  case $_tfs in +*|-*) _tfs=${_tfs#?} ;; esac
  case $_tfs in ''|[!0-9]*) return 1 ;; 0[0-9_]*) return 1 ;; esac
  _tfpu=0; _tffl=0; _tfst=0
  while [ -n "$_tfs" ]; do
    _tfr=${_tfs#?}; _tfc=${_tfs%"$_tfr"}; _tfs=$_tfr
    case $_tfst in
    0)
      case $_tfc in
      [0-9]) _tfpu=0 ;;
      _) [ "$_tfpu" -eq 1 ] && return 1; _tfpu=1 ;;
      .) [ "$_tfpu" -eq 1 ] && return 1; _tffl=1; _tfst=1 ;;
      e|E) [ "$_tfpu" -eq 1 ] && return 1; _tffl=1; _tfst=3 ;;
      *) return 1 ;;
      esac ;;
    1)
      case $_tfc in [0-9]) _tfpu=0; _tfst=2 ;; *) return 1 ;; esac ;;
    2)
      case $_tfc in
      [0-9]) _tfpu=0 ;;
      _) [ "$_tfpu" -eq 1 ] && return 1; _tfpu=1 ;;
      e|E) [ "$_tfpu" -eq 1 ] && return 1; _tfst=3 ;;
      *) return 1 ;;
      esac ;;
    3)
      case $_tfc in +|-) _tfst=4 ;; [0-9]) _tfpu=0; _tfst=5 ;; *) return 1 ;; esac ;;
    4)
      case $_tfc in [0-9]) _tfpu=0; _tfst=5 ;; *) return 1 ;; esac ;;
    5)
      case $_tfc in
      [0-9]) _tfpu=0 ;;
      _) [ "$_tfpu" -eq 1 ] && return 1; _tfpu=1 ;;
      *) return 1 ;;
      esac ;;
    esac
  done
  if [ "$_tffl" -eq 1 ] && [ "$_tfpu" -eq 0 ] && { [ "$_tfst" -eq 2 ] || [ "$_tfst" -eq 5 ]; }; then return 0; fi
  return 1
}

toml_parse_val_sh() {
  toml_skip_ws_sh
  if [ "$TML_POS" -ge "$TML_LEN" ]; then rerr "toml/parse: expected value"; return 1; fi
  eval "_tc=\$TMLC_${TML_POS}"
  if [ "$_tc" = '"' ]; then
    _tml=0
    if [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_t1=\$TMLC_$((TML_POS + 1)); _t2=\$TMLC_$((TML_POS + 2))"
      [ "$_t1" = '"' ] && [ "$_t2" = '"' ] && _tml=1
    fi
    toml_parse_basic_str_sh "$_tml" || return 1
    mks "$RET"; return 0
  fi
  if [ "$_tc" = "'" ]; then
    _tml=0
    if [ $((TML_POS + 2)) -lt "$TML_LEN" ]; then
      eval "_t1=\$TMLC_$((TML_POS + 1)); _t2=\$TMLC_$((TML_POS + 2))"
      [ "$_t1" = "'" ] && [ "$_t2" = "'" ] && _tml=1
    fi
    toml_parse_lit_str_sh "$_tml" || return 1
    mks "$RET"; return 0
  fi
  if [ "$_tc" = '[' ]; then
    if [ "$TML_DEP" -ge 64 ]; then rerr "toml/parse: maximum nesting depth exceeded (limit: 64)"; return 1; fi
    TML_DEP=$((TML_DEP + 1)); TML_POS=$((TML_POS + 1))
    mkl; _tarr=$RET
    if ! toml_skip_ws_nl_com_sh; then TML_DEP=$((TML_DEP - 1)); return 1; fi
    if [ "$TML_POS" -lt "$TML_LEN" ]; then
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" = ']' ]; then TML_POS=$((TML_POS + 1)); TML_DEP=$((TML_DEP - 1)); RET=$_tarr; return 0; fi
    fi
    push_sp
    eval "F${SP}_tarr=\$_tarr"
    while :; do
      if ! toml_parse_val_sh; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
      eval "_tarr=\$F${SP}_tarr"
      lpush "$_tarr" "$RET"
      if ! toml_skip_ws_nl_com_sh; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
      if [ "$TML_POS" -lt "$TML_LEN" ]; then
        eval "_tc=\$TMLC_${TML_POS}"
        if [ "$_tc" = ',' ]; then
          TML_POS=$((TML_POS + 1))
          if ! toml_skip_ws_nl_com_sh; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
          if [ "$TML_POS" -lt "$TML_LEN" ]; then
            eval "_tc=\$TMLC_${TML_POS}"
            if [ "$_tc" = ']' ]; then TML_POS=$((TML_POS + 1)); pop_sp; TML_DEP=$((TML_DEP - 1)); RET=$_tarr; return 0; fi
          fi
          continue
        fi
        if [ "$_tc" = ']' ]; then TML_POS=$((TML_POS + 1)); pop_sp; TML_DEP=$((TML_DEP - 1)); RET=$_tarr; return 0; fi
      fi
      pop_sp; TML_DEP=$((TML_DEP - 1)); rerr "toml/parse: expected ',' or ']' in array"; return 1
    done
  fi
  if [ "$_tc" = '{' ]; then
    if [ "$TML_DEP" -ge 64 ]; then rerr "toml/parse: maximum nesting depth exceeded (limit: 64)"; return 1; fi
    TML_DEP=$((TML_DEP + 1)); TML_POS=$((TML_POS + 1))
    mkm; _tit=$RET
    toml_meta_set_sh "$_tit" 2
    toml_skip_ws_sh
    if [ "$TML_POS" -lt "$TML_LEN" ]; then
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" = '}' ]; then TML_POS=$((TML_POS + 1)); TML_DEP=$((TML_DEP - 1)); RET=$_tit; return 0; fi
    fi
    push_sp
    eval "F${SP}_tit=\$_tit"
    while :; do
      if ! toml_parse_key_path_sh; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
      eval "F${SP}_tkp=\$RET"
      toml_skip_ws_sh
      if [ "$TML_POS" -ge "$TML_LEN" ]; then pop_sp; TML_DEP=$((TML_DEP - 1)); rerr "toml/parse: expected '=' in inline table"; return 1; fi
      eval "_tc=\$TMLC_${TML_POS}"
      if [ "$_tc" != '=' ]; then pop_sp; TML_DEP=$((TML_DEP - 1)); rerr "toml/parse: expected '=' in inline table"; return 1; fi
      TML_POS=$((TML_POS + 1))
      if ! toml_parse_val_sh; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
      _tvv=$RET
      eval "_tit=\$F${SP}_tit; _tkp=\$F${SP}_tkp"
      if ! toml_set_dotted_sh "$_tit" "$_tkp" "$_tvv" 3; then pop_sp; TML_DEP=$((TML_DEP - 1)); return 1; fi
      toml_skip_ws_sh
      if [ "$TML_POS" -lt "$TML_LEN" ]; then
        eval "_tc=\$TMLC_${TML_POS}"
        if [ "$_tc" = ',' ]; then TML_POS=$((TML_POS + 1)); toml_skip_ws_sh; continue; fi
        if [ "$_tc" = '}' ]; then
          toml_close_tree_sh "$_tit"
          TML_POS=$((TML_POS + 1)); pop_sp; TML_DEP=$((TML_DEP - 1)); RET=$_tit; return 0
        fi
      fi
      pop_sp; TML_DEP=$((TML_DEP - 1)); rerr "toml/parse: expected ',' or '}' in inline table"; return 1
    done
  fi
  _ttok=""
  while [ "$TML_POS" -lt "$TML_LEN" ]; do
    eval "_tc=\$TMLC_${TML_POS}"
    case $_tc in
    ','|']'|'}'|'#'|"$CR"|"$NL"|"$TAB") break ;;
    ' ')
      case $_ttok in
      [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9])
        if [ $((TML_POS + 3)) -lt "$TML_LEN" ]; then
          eval "_tn1=\$TMLC_$((TML_POS + 1)); _tn3=\$TMLC_$((TML_POS + 3))"
          case $_tn1 in [0-9]) if [ "$_tn3" = ":" ]; then _ttok="${_ttok}${_tc}"; TML_POS=$((TML_POS + 1)); continue; fi ;; esac
        fi ;;
      esac
      break ;;
    *) _ttok="${_ttok}${_tc}"; TML_POS=$((TML_POS + 1)) ;;
    esac
  done
  case $_ttok in
  true)  RET=$V_TRUE; return 0 ;;
  false) RET=$V_FALSE; return 0 ;;
  0x?*)
    if toml_parse_radix_int_sh "${_ttok#0x}" 16; then mki "$RET"; return 0; fi
    rerr "toml/parse: invalid hex integer"; return 1 ;;
  0o?*)
    if toml_parse_radix_int_sh "${_ttok#0o}" 8; then mki "$RET"; return 0; fi
    rerr "toml/parse: invalid octal integer"; return 1 ;;
  0b?*)
    if toml_parse_radix_int_sh "${_ttok#0b}" 2; then mki "$RET"; return 0; fi
    rerr "toml/parse: invalid binary integer"; return 1 ;;
  esac
  if toml_parse_dec_int_sh "$_ttok"; then mki "$RET"; return 0; fi
  if toml_valid_float_or_dt_sh "$_ttok"; then mks "$_ttok"; return 0; fi
  rerr "toml/parse: invalid value '${_ttok}'"; return 1
}

toml_emit_str_sh() {
  _tes=$1; _teo='"'
  while [ -n "$_tes" ]; do
    _ter=${_tes#?}; _tec=${_tes%"$_ter"}; _tes=$_ter
    case $_tec in
    '\') _teo="${_teo}\\\\" ;;
    '"') _teo="${_teo}\\\"" ;;
    "$TAB") _teo="${_teo}\\t" ;;
    "$NL") _teo="${_teo}\\n" ;;
    "$CR") _teo="${_teo}\\r" ;;
    "$CH_FF") _teo="${_teo}\\f" ;;
    *)
      ord_byte_sh "$_tec"; _teb=$RET
      if [ "$_teb" -eq 8 ]; then _teo="${_teo}\\b"
      elif [ "$_teb" -lt 32 ] || [ "$_teb" -eq 127 ]; then
        byte_to_hex2_sh "$_teb"; _teo="${_teo}\\u00${RET}"
      else
        _teo="${_teo}${_tec}"
      fi ;;
    esac
  done
  RET="${_teo}\""
}

toml_emit_key_sh() {
  case $1 in
  ''|*[!A-Za-z0-9_-]*) toml_emit_str_sh "$1" ;;
  *) RET=$1 ;;
  esac
}

toml_is_aot_sh() {
  vtype _tia_t "$1"
  [ "$_tia_t" = "L" ] || return 1
  llen _tia_n "$1"
  [ "$_tia_n" -gt 0 ] || return 1
  _tia_i=0
  while [ "$_tia_i" -lt "$_tia_n" ]; do
    lget _tia_e "$1" "$_tia_i"; vtype _tia_et "$_tia_e"
    [ "$_tia_et" = "M" ] || return 1
    _tia_i=$((_tia_i + 1))
  done
  return 0
}

toml_str_gt_sh() {
  _sg1=$1; _sg2=$2
  while [ -n "$_sg1" ] && [ -n "$_sg2" ]; do
    _r1=${_sg1#?}; _c1=${_sg1%"$_r1"}; _sg1=$_r1
    _r2=${_sg2#?}; _c2=${_sg2%"$_r2"}; _sg2=$_r2
    if [ "$_c1" != "$_c2" ]; then
      ord_byte_sh "$_c1"; _b1=$RET
      ord_byte_sh "$_c2"; _b2=$RET
      [ "$_b1" -gt "$_b2" ] && return 0 || return 1
    fi
  done
  [ -n "$_sg1" ] && return 0 || return 1
}

toml_sort_keys_pure_sh() {
  _tsk_m=$1
  eval "_tsk_n=\$VM_$_tsk_m"
  mkl; _tsk_l=$RET; _tsk_i=0
  while [ "$_tsk_i" -lt "$_tsk_n" ]; do
    eval "_tsk_k=\$VMK_${_tsk_m}_${_tsk_i}"
    mks "$_tsk_k"; lpush "$_tsk_l" "$RET"
    _tsk_i=$((_tsk_i + 1))
  done
  _tsk_i=1
  while [ "$_tsk_i" -lt "$_tsk_n" ]; do
    lget _tsk_cur "$_tsk_l" "$_tsk_i"; vget _tsk_cs "$_tsk_cur"
    _tsk_j=$((_tsk_i - 1))
    while [ "$_tsk_j" -ge 0 ]; do
      lget _tsk_pv "$_tsk_l" "$_tsk_j"; vget _tsk_ps "$_tsk_pv"
      if toml_str_gt_sh "$_tsk_ps" "$_tsk_cs"; then
        eval "VL_${_tsk_l}_$((_tsk_j + 1))=\$_tsk_pv"
        _tsk_j=$((_tsk_j - 1))
      else
        break
      fi
    done
    eval "VL_${_tsk_l}_$((_tsk_j + 1))=\$_tsk_cur"
    _tsk_i=$((_tsk_i + 1))
  done
  RET=$_tsk_l
}

toml_emit_inline_sh() {
  _tei_v=$1; _tei_d=$2
  if [ "$_tei_d" -gt 64 ]; then rerr "toml/encode: maximum nesting depth exceeded (limit: 64)"; return 1; fi
  vtype _tei_t "$_tei_v"
  case $_tei_t in
  B) vget _tb "$_tei_v"; if [ "$_tb" -eq 1 ]; then RET="true"; else RET="false"; fi; return 0 ;;
  I) vget RET "$_tei_v"; return 0 ;;
  S) vget _ts "$_tei_v"; toml_emit_str_sh "$_ts"; return 0 ;;
  L)
    if [ "$_tei_d" -ge 64 ]; then rerr "toml/encode: maximum nesting depth exceeded (limit: 64)"; return 1; fi
    llen _tn "$_tei_v"
    push_sp
    eval "F${SP}_tv=\$_tei_v; F${SP}_td=\$_tei_d; F${SP}_tn=\$_tn; F${SP}_ti=0; F${SP}_to='['"
    while :; do
      eval "_ti=\$F${SP}_ti; _tn=\$F${SP}_tn; _tv=\$F${SP}_tv; _td=\$F${SP}_td"
      [ "$_ti" -ge "$_tn" ] && break
      lget _te "$_tv" "$_ti"
      if ! toml_emit_inline_sh "$_te" $((_td + 1)); then pop_sp; return 1; fi
      _ts=$RET
      eval "_to=\$F${SP}_to; _ti=\$F${SP}_ti"
      [ "$_ti" -gt 0 ] && _to="${_to}, "
      eval "F${SP}_to=\"\${_to}\${_ts}\"; F${SP}_ti=$((_ti + 1))"
    done
    eval "RET=\"\${F${SP}_to}]\""
    pop_sp; return 0 ;;
  M)
    if [ "$_tei_d" -ge 64 ]; then rerr "toml/encode: maximum nesting depth exceeded (limit: 64)"; return 1; fi
    toml_sort_keys_pure_sh "$_tei_v"; _tkl=$RET; llen _tkn "$_tkl"
    push_sp
    eval "F${SP}_tm=\$_tei_v; F${SP}_td=\$_tei_d; F${SP}_tkl=\$_tkl; F${SP}_tkn=\$_tkn; F${SP}_ti=0; F${SP}_to='{'"
    while :; do
      eval "_ti=\$F${SP}_ti; _tkn=\$F${SP}_tkn; _tkl=\$F${SP}_tkl; _tm=\$F${SP}_tm; _td=\$F${SP}_td"
      [ "$_ti" -ge "$_tkn" ] && break
      lget _tkv "$_tkl" "$_ti"; vget _tk "$_tkv"
      toml_emit_key_sh "$_tk"; _tek=$RET
      mget "$_tm" "$_tk"; _tmv=$RET
      eval "F${SP}_tek=\$_tek"
      if ! toml_emit_inline_sh "$_tmv" $((_td + 1)); then pop_sp; return 1; fi
      _tev=$RET
      eval "_to=\$F${SP}_to; _ti=\$F${SP}_ti; _tek=\$F${SP}_tek"
      [ "$_ti" -gt 0 ] && _to="${_to}, "
      eval "F${SP}_to=\"\${_to}\${_tek} = \${_tev}\"; F${SP}_ti=$((_ti + 1))"
    done
    eval "RET=\"\${F${SP}_to}}\""
    pop_sp; return 0 ;;
  *)
    case $_tei_t in
    N) _tn="nil" ;;
    F|P) _tn="fn" ;;
    Y) _tn="sym" ;;
    H) _tn="proc" ;;
    *) _tn="unknown" ;;
    esac
    rerr "toml/encode: unsupported value type '${_tn}' (TOML has no nil/fn)"; return 1 ;;
  esac
}

toml_emit_table_sh() {
  _tet_m=$1; _tet_p=$2; _tet_d=$3
  if [ "$_tet_d" -gt 64 ]; then rerr "toml/encode: maximum nesting depth exceeded (limit: 64)"; return 1; fi
  toml_sort_keys_pure_sh "$_tet_m"; _tet_kl=$RET; llen _tet_kn "$_tet_kl"
  push_sp
  eval "F${SP}_tm=\$_tet_m; F${SP}_tp=\$_tet_p; F${SP}_td=\$_tet_d; F${SP}_tkl=\$_tet_kl; F${SP}_tkn=\$_tet_kn; F${SP}_ti=0"
  while :; do
    eval "_ti=\$F${SP}_ti; _tkn=\$F${SP}_tkn; _tkl=\$F${SP}_tkl; _tm=\$F${SP}_tm; _td=\$F${SP}_td"
    [ "$_ti" -ge "$_tkn" ] && break
    lget _tkv "$_tkl" "$_ti"; vget _tk "$_tkv"
    mget "$_tm" "$_tk"; _tv=$RET; vtype _tvt "$_tv"
    if [ "$_tvt" != "M" ] && ! toml_is_aot_sh "$_tv"; then
      toml_emit_key_sh "$_tk"; eval "F${SP}_tek=\$RET"
      if ! toml_emit_inline_sh "$_tv" "$_td"; then pop_sp; return 1; fi
      eval "_tek=\$F${SP}_tek"
      TML_OUT="${TML_OUT}${_tek} = ${RET}${NL}"
    fi
    eval "_ti=\$F${SP}_ti"; eval "F${SP}_ti=$((_ti + 1))"
  done
  eval "F${SP}_ti=0"
  while :; do
    eval "_ti=\$F${SP}_ti; _tkn=\$F${SP}_tkn; _tkl=\$F${SP}_tkl; _tm=\$F${SP}_tm; _tp=\$F${SP}_tp; _td=\$F${SP}_td"
    [ "$_ti" -ge "$_tkn" ] && break
    lget _tkv "$_tkl" "$_ti"; vget _tk "$_tkv"
    mget "$_tm" "$_tk"; _tv=$RET; vtype _tvt "$_tv"
    if [ "$_tvt" = "M" ] || toml_is_aot_sh "$_tv"; then
      toml_emit_key_sh "$_tk"; _thdr=$RET
      [ -n "$_tp" ] && _thdr="${_tp}.${_thdr}"
      if [ "$_tvt" = "M" ]; then
        [ -n "$TML_OUT" ] && TML_OUT="${TML_OUT}${NL}"
        TML_OUT="${TML_OUT}[${_thdr}]${NL}"
        if ! toml_emit_table_sh "$_tv" "$_thdr" $((_td + 1)); then pop_sp; return 1; fi
      else
        llen _tln "$_tv"
        eval "F${SP}_tv=\$_tv; F${SP}_th=\$_thdr; F${SP}_tln=\$_tln; F${SP}_tj=0"
        while :; do
          eval "_tj=\$F${SP}_tj; _tln=\$F${SP}_tln; _tv=\$F${SP}_tv; _th=\$F${SP}_th; _td=\$F${SP}_td"
          [ "$_tj" -ge "$_tln" ] && break
          [ -n "$TML_OUT" ] && TML_OUT="${TML_OUT}${NL}"
          TML_OUT="${TML_OUT}[[${_th}]]${NL}"
          lget _tel "$_tv" "$_tj"
          if ! toml_emit_table_sh "$_tel" "$_th" $((_td + 1)); then pop_sp; return 1; fi
          eval "_tj=\$F${SP}_tj"; eval "F${SP}_tj=$((_tj + 1))"
        done
      fi
    fi
    eval "_ti=\$F${SP}_ti"; eval "F${SP}_ti=$((_ti + 1))"
  done
  pop_sp; return 0
}

# ---- Hiccup XML Parser (pure POSIX sh) -------------------------------------
xml_init_src_sh() {
  _xs=$1; XML_LEN=0; XML_POS=0; XML_BOM=0; XML_DEP=0; XML_SAW_DT=0
  while [ -n "$_xs" ]; do
    _xr=${_xs#?}; _xc=${_xs%"$_xr"}; _xs=$_xr
    eval "XMLC_${XML_LEN}=\$_xc"
    XML_LEN=$((XML_LEN + 1))
  done
  if [ "$XML_LEN" -ge 3 ]; then
    ord_byte_sh "$XMLC_0"; _b0=$RET
    ord_byte_sh "$XMLC_1"; _b1=$RET
    ord_byte_sh "$XMLC_2"; _b2=$RET
    if [ "$_b0" -eq 239 ] && [ "$_b1" -eq 187 ] && [ "$_b2" -eq 191 ]; then XML_POS=3; XML_BOM=3; fi
  fi
}

xml_skip_ws_sh() {
  while [ "$XML_POS" -lt "$XML_LEN" ]; do
    eval "_xc=\$XMLC_${XML_POS}"
    case $_xc in ' '|"$TAB"|"$CR"|"$NL") XML_POS=$((XML_POS + 1)) ;; *) break ;; esac
  done
}

xml_match_lit_sh() {
  _xml_s=$1; _xml_i=$XML_POS
  while [ -n "$_xml_s" ]; do
    [ "$_xml_i" -ge "$XML_LEN" ] && return 1
    _xml_r=${_xml_s#?}; _xml_c=${_xml_s%"$_xml_r"}; _xml_s=$_xml_r
    eval "_xml_h=\$XMLC_${_xml_i}"
    [ "$_xml_h" = "$_xml_c" ] || return 1
    _xml_i=$((_xml_i + 1))
  done
  return 0
}

xml_skip_comment_body_sh() {
  while [ $((XML_POS + 2)) -le "$XML_LEN" ]; do
    eval "_xc0=\$XMLC_${XML_POS}; _xc1=\$XMLC_$((XML_POS + 1))"
    if [ "$_xc0" = "-" ] && [ "$_xc1" = "-" ]; then
      if [ $((XML_POS + 2)) -lt "$XML_LEN" ]; then
        eval "_xc2=\$XMLC_$((XML_POS + 2))"
        if [ "$_xc2" = ">" ]; then XML_POS=$((XML_POS + 3)); return 0; fi
      fi
      rerr "xml/parse: '--' not allowed inside comment"; return 1
    fi
    XML_POS=$((XML_POS + 1))
  done
  rerr "xml/parse: unterminated comment"; return 1
}

xml_cleanup_src_sh() {
  _xci=0
  while [ "$_xci" -lt "${XML_LEN:-0}" ]; do
    unset "XMLC_${_xci}"
    _xci=$((_xci + 1))
  done
  XML_LEN=0
}

xml_is_name_start_sh() {
  _xns=$1
  case $_xns in
  [A-Za-z_:]) return 0 ;;
  *) ord_byte_sh "$_xns"; [ "$RET" -ge 128 ] && return 0; return 1 ;;
  esac
}

xml_skip_pi_body_sh() {
  # xml_skip_pi_body_sh <allow_xmldecl:0|1>
  _xpi_ax=$1
  if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected processing instruction target"; return 1; fi
  eval "_xpc0=\$XMLC_${XML_POS}"
  if ! xml_is_name_start_sh "$_xpc0"; then rerr "xml/parse: expected processing instruction target"; return 1; fi
  if [ "$_xpi_ax" -eq 0 ] && [ $((XML_POS + 3)) -le "$XML_LEN" ]; then
    eval "_xp0=\$XMLC_${XML_POS}; _xp1=\$XMLC_$((XML_POS + 1)); _xp2=\$XMLC_$((XML_POS + 2))"
    case "${_xp0}${_xp1}${_xp2}" in
    [xX][mM][lL])
      if [ $((XML_POS + 3)) -eq "$XML_LEN" ]; then
        rerr "xml/parse: misplaced XML declaration"; return 1
      fi
      eval "_xp3=\$XMLC_$((XML_POS + 3))"
      case $_xp3 in ' '|"$TAB"|"$CR"|"$NL"|'?') rerr "xml/parse: misplaced XML declaration"; return 1 ;; esac ;;
    esac
  fi
  while [ $((XML_POS + 2)) -le "$XML_LEN" ]; do
    if xml_match_lit_sh "?>"; then XML_POS=$((XML_POS + 2)); return 0; fi
    XML_POS=$((XML_POS + 1))
  done
  rerr "xml/parse: unterminated processing instruction"; return 1
}

xml_skip_misc_sh() {
  _xm_dt=$1
  while :; do
    xml_skip_ws_sh
    if xml_match_lit_sh "<!--"; then
      XML_POS=$((XML_POS + 4))
      xml_skip_comment_body_sh || return 1
      continue
    fi
    if xml_match_lit_sh "<?"; then
      _xm_at=0; [ "$_xm_dt" -eq 1 ] && [ "$XML_POS" -eq "$XML_BOM" ] && _xm_at=1
      XML_POS=$((XML_POS + 2))
      xml_skip_pi_body_sh "$_xm_at" || return 1
      continue
    fi
    if [ "$_xm_dt" -eq 1 ] && xml_match_lit_sh "<!DOCTYPE"; then
      if [ "$XML_SAW_DT" -eq 1 ]; then rerr "xml/parse: duplicate DOCTYPE"; return 1; fi
      XML_SAW_DT=1
      XML_POS=$((XML_POS + 9))
      if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected whitespace after DOCTYPE"; return 1; fi
      eval "_xc=\$XMLC_${XML_POS}"
      case $_xc in ' '|"$TAB"|"$CR"|"$NL") ;; *) rerr "xml/parse: expected whitespace after DOCTYPE"; return 1 ;; esac
      xml_skip_ws_sh
      if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected DOCTYPE name"; return 1; fi
      eval "_xc=\$XMLC_${XML_POS}"
      if ! xml_is_name_start_sh "$_xc"; then rerr "xml/parse: expected DOCTYPE name"; return 1; fi
      _xbr=0; _xcl=0; _xdq=""
      while [ "$XML_POS" -lt "$XML_LEN" ]; do
        if [ -z "$_xdq" ] && xml_match_lit_sh "<!--"; then
          XML_POS=$((XML_POS + 4))
          xml_skip_comment_body_sh || return 1
          continue
        fi
        if [ -z "$_xdq" ] && xml_match_lit_sh "<?"; then
          XML_POS=$((XML_POS + 2))
          xml_skip_pi_body_sh 0 || return 1
          continue
        fi
        eval "_xc=\$XMLC_${XML_POS}"; XML_POS=$((XML_POS + 1))
        if [ -n "$_xdq" ]; then
          [ "$_xc" = "$_xdq" ] && _xdq=""
        elif [ "$_xc" = '"' ] || [ "$_xc" = "'" ]; then
          _xdq=$_xc
        elif [ "$_xc" = "[" ]; then _xbr=$((_xbr + 1))
        elif [ "$_xc" = "]" ] && [ "$_xbr" -gt 0 ]; then _xbr=$((_xbr - 1))
        elif [ "$_xc" = ">" ] && [ "$_xbr" -eq 0 ]; then _xcl=1; break
        fi
      done
      if [ "$_xcl" -eq 0 ] || [ -n "$_xdq" ]; then rerr "xml/parse: unterminated DOCTYPE"; return 1; fi
      continue
    fi
    return 0
  done
}

xml_parse_name_sh() {
  if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected tag or attribute name"; return 1; fi
  eval "_xc=\$XMLC_${XML_POS}"; ord_byte_sh "$_xc"; _xb=$RET
  case $_xc in
  [A-Za-z_:]) ;;
  *) if [ "$_xb" -lt 128 ]; then rerr "xml/parse: expected tag or attribute name"; return 1; fi ;;
  esac
  _xn=$_xc; XML_POS=$((XML_POS + 1))
  while [ "$XML_POS" -lt "$XML_LEN" ]; do
    eval "_xc=\$XMLC_${XML_POS}"; ord_byte_sh "$_xc"; _xb=$RET
    case $_xc in
    [A-Za-z0-9_.:-]) _xn="${_xn}${_xc}"; XML_POS=$((XML_POS + 1)) ;;
    *)
      if [ "$_xb" -ge 128 ]; then _xn="${_xn}${_xc}"; XML_POS=$((XML_POS + 1))
      else break
      fi ;;
    esac
  done
  RET=$_xn; return 0
}

xml_valid_cp_sh() {
  _vcp=$1
  if [ "$_vcp" -eq 9 ] || [ "$_vcp" -eq 10 ] || [ "$_vcp" -eq 13 ]; then return 0; fi
  if [ "$_vcp" -ge 32 ] && [ "$_vcp" -le 55295 ]; then return 0; fi
  if [ "$_vcp" -ge 57344 ] && [ "$_vcp" -le 65533 ]; then return 0; fi
  if [ "$_vcp" -ge 65536 ] && [ "$_vcp" -le 1114111 ]; then return 0; fi
  return 1
}

xml_decode_entity_sh() {
  XML_POS=$((XML_POS + 1))
  _xe=""; _xel=0; _xcl=0
  while [ "$XML_POS" -lt "$XML_LEN" ]; do
    eval "_xc=\$XMLC_${XML_POS}"
    if [ "$_xc" = ";" ]; then XML_POS=$((XML_POS + 1)); _xcl=1; break; fi
    [ "$_xel" -ge 32 ] && break
    XML_POS=$((XML_POS + 1))
    _xe="${_xe}${_xc}"; _xel=$((_xel + 1))
  done
  if [ "$_xcl" -eq 0 ]; then rerr "xml/parse: unterminated entity reference"; return 1; fi
  case $_xe in
  amp)  RET="&"; return 0 ;;
  lt)   RET="<"; return 0 ;;
  gt)   RET=">"; return 0 ;;
  quot) RET='"'; return 0 ;;
  apos) RET="'"; return 0 ;;
  '#x'*|'#X'*)
    _xh=${_xe#??}
    [ -z "$_xh" ] && { rerr "xml/parse: invalid hex character reference"; return 1; }
    _xcp=0
    while [ -n "$_xh" ]; do
      _xr=${_xh#?}; _xc=${_xh%"$_xr"}; _xh=$_xr
      if ! toml_hex_dig_sh "$_xc"; then rerr "xml/parse: invalid hex character reference"; return 1; fi
      [ "$_xcp" -le 1114111 ] && _xcp=$(( (_xcp << 4) | RET ))
    done
    if ! xml_valid_cp_sh "$_xcp"; then
      rerr "xml/parse: invalid unicode codepoint in character reference"; return 1
    fi
    utf8_cp_to_str_sh "$_xcp"; return 0 ;;
  '#'*)
    _xd=${_xe#?}
    [ -z "$_xd" ] && { rerr "xml/parse: invalid decimal character reference"; return 1; }
    _xcp=0
    while [ -n "$_xd" ]; do
      _xr=${_xd#?}; _xc=${_xd%"$_xr"}; _xd=$_xr
      case $_xc in [0-9]) ;; *) rerr "xml/parse: invalid decimal character reference"; return 1 ;; esac
      [ "$_xcp" -le 1114111 ] && _xcp=$((_xcp * 10 + _xc))
    done
    if ! xml_valid_cp_sh "$_xcp"; then
      rerr "xml/parse: invalid unicode codepoint in character reference"; return 1
    fi
    utf8_cp_to_str_sh "$_xcp"; return 0 ;;
  *) rerr "xml/parse: unknown entity '&${_xe};'"; return 1 ;;
  esac
}

xml_parse_elem_sh() {
  if [ "$XML_DEP" -ge 128 ]; then rerr "xml/parse: maximum nesting depth exceeded (limit: 128)"; return 1; fi
  if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected '<'"; return 1; fi
  eval "_xc=\$XMLC_${XML_POS}"
  if [ "$_xc" != "<" ]; then rerr "xml/parse: expected '<'"; return 1; fi
  XML_POS=$((XML_POS + 1))
  xml_parse_name_sh || return 1
  _xtag=$RET
  mkm; _xat=$RET; _xsc=0
  while :; do
    _xhw=0
    while [ "$XML_POS" -lt "$XML_LEN" ]; do
      eval "_xc=\$XMLC_${XML_POS}"
      case $_xc in ' '|"$TAB"|"$CR"|"$NL") XML_POS=$((XML_POS + 1)); _xhw=1 ;; *) break ;; esac
    done
    if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: unterminated start tag"; return 1; fi
    eval "_xc=\$XMLC_${XML_POS}"
    if [ "$_xc" = ">" ]; then XML_POS=$((XML_POS + 1)); break; fi
    if [ "$_xc" = "/" ] && [ $((XML_POS + 1)) -lt "$XML_LEN" ]; then
      eval "_xc2=\$XMLC_$((XML_POS + 1))"
      if [ "$_xc2" = ">" ]; then XML_POS=$((XML_POS + 2)); _xsc=1; break; fi
    fi
    if [ "$_xhw" -eq 0 ]; then rerr "xml/parse: expected whitespace before attribute"; return 1; fi
    xml_parse_name_sh || return 1; _xak=$RET
    xml_skip_ws_sh
    if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected '=' after attribute"; return 1; fi
    eval "_xc=\$XMLC_${XML_POS}"
    if [ "$_xc" != "=" ]; then rerr "xml/parse: expected '=' after attribute"; return 1; fi
    XML_POS=$((XML_POS + 1))
    xml_skip_ws_sh
    if [ "$XML_POS" -ge "$XML_LEN" ]; then rerr "xml/parse: expected quoted attribute value"; return 1; fi
    eval "_xq=\$XMLC_${XML_POS}"
    if [ "$_xq" != '"' ] && [ "$_xq" != "'" ]; then rerr "xml/parse: expected quoted attribute value"; return 1; fi
    XML_POS=$((XML_POS + 1))
    _xav=""; _xcl=0
    while [ "$XML_POS" -lt "$XML_LEN" ]; do
      eval "_xc=\$XMLC_${XML_POS}"
      if [ "$_xc" = "$_xq" ]; then XML_POS=$((XML_POS + 1)); _xcl=1; break; fi
      if [ "$_xc" = "<" ]; then rerr "xml/parse: '<' not allowed in attribute"; return 1; fi
      if [ "$_xc" = "&" ]; then
        xml_decode_entity_sh || return 1
        _xav="${_xav}${RET}"
      elif [ "$_xc" = "$CR" ]; then
        if [ $((XML_POS + 1)) -lt "$XML_LEN" ]; then
          eval "_xc2=\$XMLC_$((XML_POS + 1))"
          if [ "$_xc2" = "$NL" ]; then XML_POS=$((XML_POS + 2)); else XML_POS=$((XML_POS + 1)); fi
        else
          XML_POS=$((XML_POS + 1))
        fi
        _xav="${_xav} "
      elif [ "$_xc" = "$NL" ] || [ "$_xc" = "$TAB" ]; then
        _xav="${_xav} "; XML_POS=$((XML_POS + 1))
      else
        _xav="${_xav}${_xc}"; XML_POS=$((XML_POS + 1))
      fi
    done
    [ "$_xcl" -eq 0 ] && { rerr "xml/parse: unterminated attribute value"; return 1; }
    if mget "$_xat" "$_xak"; then rerr "xml/parse: duplicate attribute"; return 1; fi
    mputs "$_xat" "$_xak" "$_xav"
  done
  mkl; _xnd=$RET
  mks "$_xtag"; lpush "$_xnd" "$RET"
  lpush "$_xnd" "$_xat"
  if [ "$_xsc" -eq 1 ]; then RET=$_xnd; return 0; fi

  XML_DEP=$((XML_DEP + 1))
  push_sp
  eval "F${SP}_xtg=\$_xtag; F${SP}_xnd=\$_xnd; F${SP}_xtx=''"
  while :; do
    if [ "$XML_POS" -ge "$XML_LEN" ]; then
      pop_sp; XML_DEP=$((XML_DEP - 1)); rerr "xml/parse: unclosed element"; return 1
    fi
    eval "_xc=\$XMLC_${XML_POS}"
    if [ "$_xc" = "<" ]; then
      if xml_match_lit_sh "<![CDATA["; then
        XML_POS=$((XML_POS + 9)); _xcl=0; _xcd=""
        while [ $((XML_POS + 3)) -le "$XML_LEN" ]; do
          if xml_match_lit_sh "]]>"; then XML_POS=$((XML_POS + 3)); _xcl=1; break; fi
          eval "_xcc=\$XMLC_${XML_POS}"
          if [ "$_xcc" = "$CR" ]; then
            if [ $((XML_POS + 1)) -lt "$XML_LEN" ]; then
              eval "_xcc2=\$XMLC_$((XML_POS + 1))"
              if [ "$_xcc2" = "$NL" ]; then XML_POS=$((XML_POS + 2)); else XML_POS=$((XML_POS + 1)); fi
            else
              XML_POS=$((XML_POS + 1))
            fi
            _xcd="${_xcd}${NL}"
          else
            _xcd="${_xcd}${_xcc}"; XML_POS=$((XML_POS + 1))
          fi
        done
        if [ "$_xcl" -eq 0 ]; then pop_sp; XML_DEP=$((XML_DEP - 1)); rerr "xml/parse: unterminated CDATA"; return 1; fi
        eval "F${SP}_xtx=\"\${F${SP}_xtx}\${_xcd}\""
        continue
      fi
      if xml_match_lit_sh "<!--"; then
        XML_POS=$((XML_POS + 4))
        if ! xml_skip_comment_body_sh; then pop_sp; XML_DEP=$((XML_DEP - 1)); return 1; fi
        continue
      fi
      if xml_match_lit_sh "<?"; then
        XML_POS=$((XML_POS + 2))
        if ! xml_skip_pi_body_sh 0; then pop_sp; XML_DEP=$((XML_DEP - 1)); return 1; fi
        continue
      fi
      eval "_xtx=\$F${SP}_xtx; _xnd=\$F${SP}_xnd"
      if [ -n "$_xtx" ]; then
        mks "$_xtx"; lpush "$_xnd" "$RET"
        eval "F${SP}_xtx=''"
      fi
      if xml_match_lit_sh "</"; then
        XML_POS=$((XML_POS + 2))
        if ! xml_parse_name_sh; then pop_sp; XML_DEP=$((XML_DEP - 1)); return 1; fi
        _xet=$RET
        xml_skip_ws_sh
        if [ "$XML_POS" -ge "$XML_LEN" ]; then pop_sp; XML_DEP=$((XML_DEP - 1)); rerr "xml/parse: expected '>' in closing tag"; return 1; fi
        eval "_xc=\$XMLC_${XML_POS}"
        if [ "$_xc" != ">" ]; then pop_sp; XML_DEP=$((XML_DEP - 1)); rerr "xml/parse: expected '>' in closing tag"; return 1; fi
        XML_POS=$((XML_POS + 1))
        eval "_xtag=\$F${SP}_xtg; _xnd=\$F${SP}_xnd"
        pop_sp; XML_DEP=$((XML_DEP - 1))
        if [ "$_xet" != "$_xtag" ]; then
          rerr "xml/parse: mismatched closing tag </${_xet}> (expected </${_xtag}>)"; return 1
        fi
        RET=$_xnd; return 0
      fi
      if ! xml_parse_elem_sh; then pop_sp; XML_DEP=$((XML_DEP - 1)); return 1; fi
      eval "_xnd=\$F${SP}_xnd"
      lpush "$_xnd" "$RET"
    elif [ "$_xc" = "&" ]; then
      if ! xml_decode_entity_sh; then pop_sp; XML_DEP=$((XML_DEP - 1)); return 1; fi
      eval "F${SP}_xtx=\"\${F${SP}_xtx}\${RET}\""
    else
      if [ "$_xc" = "]" ] && xml_match_lit_sh "]]>"; then
        pop_sp; XML_DEP=$((XML_DEP - 1)); rerr "xml/parse: ']]>' not allowed in text"; return 1
      fi
      if [ "$_xc" = "$CR" ]; then
        if [ $((XML_POS + 1)) -lt "$XML_LEN" ]; then
          eval "_xc2=\$XMLC_$((XML_POS + 1))"
          if [ "$_xc2" = "$NL" ]; then XML_POS=$((XML_POS + 2)); else XML_POS=$((XML_POS + 1)); fi
        else
          XML_POS=$((XML_POS + 1))
        fi
        eval "F${SP}_xtx=\"\${F${SP}_xtx}\${NL}\""
        continue
      fi
      eval "F${SP}_xtx=\"\${F${SP}_xtx}\${_xc}\""
      XML_POS=$((XML_POS + 1))
    fi
  done
}

call_builtin_formats() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  # ---- Pure-Core PKZIP Archives (core) ----
  zip/create)
    ac 1 1 || return 1; get_v1; rt "$_v1" L || return 1
    _zc_in=$_v1
    llen _zc_n "$_zc_in"
    if [ "$_zc_n" -gt 1024 ]; then rerr "zip/create: too many entries (limit: 1024)"; return 1; fi
    mkl; _zc_out=$RET
    mkm; _zc_seen=$RET
    _zc_tot=0; _zc_i=0
    while [ "$_zc_i" -lt "$_zc_n" ]; do
      lget _zc_em "$_zc_in" "$_zc_i"
      vtype _zc_et "$_zc_em"
      if [ "$_zc_et" != "M" ]; then rerr "zip/create: entry ${_zc_i} must be a map"; return 1; fi
      if ! mget "$_zc_em" "name"; then rerr "zip/create: entry ${_zc_i} missing 'name' str"; return 1; fi
      _zc_nv=$RET; vtype _zc_nt "$_zc_nv"
      if [ "$_zc_nt" != "S" ]; then rerr "zip/create: entry ${_zc_i} missing 'name' str"; return 1; fi
      vget _zc_nm "$_zc_nv"
      if ! zip_safe_path_sh "$_zc_nm"; then rerr "zip/create: unsafe entry name '${_zc_nm}'"; return 1; fi
      if mget "$_zc_seen" "$_zc_nm"; then rerr "zip/create: duplicate entry name '${_zc_nm}'"; return 1; fi
      mput "$_zc_seen" "$_zc_nm" "$V_TRUE"
      _zc_wc=1
      if mget "$_zc_em" "compress"; then
        _zc_cv=$RET; vtype _zc_ct "$_zc_cv"
        if [ "$_zc_ct" != "B" ]; then rerr "zip/create: 'compress' must be bool"; return 1; fi
        vget _zc_wc "$_zc_cv"
      fi
      _zc_rl=0; mkl; _zc_bl=$RET
      if mget "$_zc_em" "data"; then
        _zc_dv=$RET; vtype _zc_dt "$_zc_dv"
        if [ "$_zc_dt" = "S" ]; then
          vget _zc_ds "$_zc_dv"
          while [ -n "$_zc_ds" ]; do
            _zc_dr=${_zc_ds#?}; _zc_dc=${_zc_ds%"$_zc_dr"}; _zc_ds=$_zc_dr
            ord_byte_sh "$_zc_dc"
            eval "SHAB_${_zc_rl}=\$RET"
            lpushi "$_zc_bl" "$RET"
            _zc_rl=$((_zc_rl + 1))
          done
        elif [ "$_zc_dt" = "L" ]; then
          b64_read_byte_list_sh "zip/create" "$_zc_dv" "SHAB" || return 1
          _zc_rl=$RET; _zc_bl=$_zc_dv
        else
          rerr "zip/create: 'data' must be str or byte list"; return 1
        fi
      fi
      _zc_tot=$((_zc_tot + _zc_rl))
      if [ "$_zc_tot" -gt 16777216 ]; then rerr "zip/create: total uncompressed size exceeds 16 MiB limit"; return 1; fi
      crc32_arr_sh "$_zc_rl"; _zc_crc=$RET
      _zc_meth=0; _zc_pay=$_zc_bl; _zc_ps=0; _zc_pl=$_zc_rl
      if [ "$_zc_wc" -eq 1 ] && [ "$_zc_rl" -gt 0 ]; then
        if command -v python3 >/dev/null 2>&1 || { command -v gzip >/dev/null 2>&1 && command -v od >/dev/null 2>&1; }; then
          mkl; _zc_ga=$RET; lpush "$_zc_ga" "$_zc_bl"
          if call_builtin_archives "gzip/compress-bytes" "$_zc_ga" "$_benv"; then
            _zc_gz=$RET; llen _zc_gl "$_zc_gz"
            if [ "$_zc_gl" -ge 18 ] && [ $((_zc_gl - 18)) -lt "$_zc_rl" ]; then
              _zc_meth=8; _zc_pay=$_zc_gz; _zc_ps=10; _zc_pl=$((_zc_gl - 18))
            fi
          else
            ERR=0; ERR_MSG=""
          fi
        elif [ "$_zc_rl" -le 8192 ]; then
          zip_deflate_pure_sh "$_zc_rl"
          _zc_df=$RET; llen _zc_dl "$_zc_df"
          if [ "$_zc_dl" -lt "$_zc_rl" ]; then
            _zc_meth=8; _zc_pay=$_zc_df; _zc_ps=0; _zc_pl=$_zc_dl
          fi
        fi
      fi
      llen _zc_loff "$_zc_out"
      _zc_nlen=0; _zc_ns=$_zc_nm
      while [ -n "$_zc_ns" ]; do
        _zc_nr=${_zc_ns#?}; _zc_nc=${_zc_ns%"$_zc_nr"}; _zc_ns=$_zc_nr
        ord_byte_sh "$_zc_nc"; eval "ZPNB_${_zc_nlen}=\$RET"; _zc_nlen=$((_zc_nlen + 1))
      done
      lpushi "$_zc_out" 80; lpushi "$_zc_out" 75; lpushi "$_zc_out" 3; lpushi "$_zc_out" 4
      zip_push16_sh "$_zc_out" 20
      zip_push16_sh "$_zc_out" 2048
      zip_push16_sh "$_zc_out" "$_zc_meth"
      zip_push16_sh "$_zc_out" 0
      zip_push16_sh "$_zc_out" 33
      zip_push32_sh "$_zc_out" "$_zc_crc"
      zip_push32_sh "$_zc_out" "$_zc_pl"
      zip_push32_sh "$_zc_out" "$_zc_rl"
      zip_push16_sh "$_zc_out" "$_zc_nlen"
      zip_push16_sh "$_zc_out" 0
      _zc_k=0
      while [ "$_zc_k" -lt "$_zc_nlen" ]; do eval "lpushi \"\$_zc_out\" \"\$ZPNB_${_zc_k}\""; _zc_k=$((_zc_k + 1)); done
      _zc_k=0
      while [ "$_zc_k" -lt "$_zc_pl" ]; do
        lget _zc_pb "$_zc_pay" $((_zc_ps + _zc_k)); vget _zc_pv "$_zc_pb"
        lpushi "$_zc_out" "$_zc_pv"
        _zc_k=$((_zc_k + 1))
      done
      eval "ZCD_NM_${_zc_i}=\$_zc_nm; ZCD_NL_${_zc_i}=\$_zc_nlen; ZCD_CR_${_zc_i}=\$_zc_crc; ZCD_CS_${_zc_i}=\$_zc_pl; ZCD_US_${_zc_i}=\$_zc_rl; ZCD_MT_${_zc_i}=\$_zc_meth; ZCD_OF_${_zc_i}=\$_zc_loff"
      _zc_i=$((_zc_i + 1))
    done
    llen _zc_cdoff "$_zc_out"
    _zc_i=0
    while [ "$_zc_i" -lt "$_zc_n" ]; do
      eval "_zc_nm=\$ZCD_NM_${_zc_i}; _zc_nlen=\$ZCD_NL_${_zc_i}; _zc_crc=\$ZCD_CR_${_zc_i}; _zc_pl=\$ZCD_CS_${_zc_i}; _zc_rl=\$ZCD_US_${_zc_i}; _zc_meth=\$ZCD_MT_${_zc_i}; _zc_loff=\$ZCD_OF_${_zc_i}"
      lpushi "$_zc_out" 80; lpushi "$_zc_out" 75; lpushi "$_zc_out" 1; lpushi "$_zc_out" 2
      zip_push16_sh "$_zc_out" 20
      zip_push16_sh "$_zc_out" 20
      zip_push16_sh "$_zc_out" 2048
      zip_push16_sh "$_zc_out" "$_zc_meth"
      zip_push16_sh "$_zc_out" 0
      zip_push16_sh "$_zc_out" 33
      zip_push32_sh "$_zc_out" "$_zc_crc"
      zip_push32_sh "$_zc_out" "$_zc_pl"
      zip_push32_sh "$_zc_out" "$_zc_rl"
      zip_push16_sh "$_zc_out" "$_zc_nlen"
      zip_push16_sh "$_zc_out" 0
      zip_push16_sh "$_zc_out" 0
      zip_push16_sh "$_zc_out" 0
      zip_push16_sh "$_zc_out" 0
      zip_push32_sh "$_zc_out" 0
      zip_push32_sh "$_zc_out" "$_zc_loff"
      _zc_ns=$_zc_nm
      while [ -n "$_zc_ns" ]; do
        _zc_nr=${_zc_ns#?}; _zc_nc=${_zc_ns%"$_zc_nr"}; _zc_ns=$_zc_nr
        ord_byte_sh "$_zc_nc"; lpushi "$_zc_out" "$RET"
      done
      _zc_i=$((_zc_i + 1))
    done
    llen _zc_cdend "$_zc_out"
    _zc_cdsz=$((_zc_cdend - _zc_cdoff))
    lpushi "$_zc_out" 80; lpushi "$_zc_out" 75; lpushi "$_zc_out" 5; lpushi "$_zc_out" 6
    zip_push16_sh "$_zc_out" 0
    zip_push16_sh "$_zc_out" 0
    zip_push16_sh "$_zc_out" "$_zc_n"
    zip_push16_sh "$_zc_out" "$_zc_n"
    zip_push32_sh "$_zc_out" "$_zc_cdsz"
    zip_push32_sh "$_zc_out" "$_zc_cdoff"
    zip_push16_sh "$_zc_out" 0
    RET=$_zc_out; return 0
    ;;
  zip/list|zip/extract)
    ac 1 1 || return 1; get_v1; rt "$_v1" L || return 1
    _ze_bn=$_bn
    _ze_ext=0; [ "$_ze_bn" = "zip/extract" ] && _ze_ext=1
    b64_read_byte_list_sh "$_ze_bn" "$_v1" "ZIPB" || return 1
    _ze_n=$RET
    if [ "$_ze_n" -gt 16777216 ]; then rerr "${_ze_bn}: input exceeds 16 MiB limit"; return 1; fi
    zip_find_eocd_sh "$_ze_n"; _ze_ef=$?
    if [ "$_ze_ef" -eq 2 ]; then rerr "${_ze_bn}: multi-disk ZIP archives are not supported"; return 1; fi
    if [ "$_ze_ef" -ne 0 ]; then rerr "${_ze_bn}: invalid ZIP (missing EOCD)"; return 1; fi
    _ze_eocd=$RET
    zip_le16_sh $((_ze_eocd + 10)); _ze_ne=$RET
    zip_le32_sh $((_ze_eocd + 12)); _ze_cdsz=$RET
    zip_le32_sh $((_ze_eocd + 16)); _ze_cdoff=$RET
    if [ "$_ze_cdoff" -gt "$_ze_eocd" ] || [ "$_ze_cdsz" -gt $((_ze_eocd - _ze_cdoff)) ]; then
      rerr "${_ze_bn}: truncated central directory"; return 1
    fi
    if [ "$_ze_ne" -gt 4096 ]; then rerr "${_ze_bn}: too many entries (limit: 4096)"; return 1; fi
    _ze_cdend=$((_ze_cdoff + _ze_cdsz))
    # Pre-scan all CD entries for cumulative bomb cap before inflating anything
    if [ "$_ze_ext" -eq 1 ]; then
      _ze_sp=$_ze_cdoff; _ze_dt=0; _ze_si=0
      while [ "$_ze_si" -lt "$_ze_ne" ]; do
        if [ $((_ze_sp + 46)) -gt "$_ze_cdend" ]; then rerr "zip/extract: corrupt central directory entry"; return 1; fi
        eval "_b0=\$ZIPB_${_ze_sp}; _b1=\$ZIPB_$((_ze_sp+1)); _b2=\$ZIPB_$((_ze_sp+2)); _b3=\$ZIPB_$((_ze_sp+3))"
        if [ "$_b0" -ne 80 ] || [ "$_b1" -ne 75 ] || [ "$_b2" -ne 1 ] || [ "$_b3" -ne 2 ]; then
          rerr "zip/extract: corrupt central directory entry"; return 1
        fi
        zip_le32_sh $((_ze_sp + 24)); _ze_su=$RET
        zip_le16_sh $((_ze_sp + 28)); _ze_snl=$RET
        zip_le16_sh $((_ze_sp + 30)); _ze_sel=$RET
        zip_le16_sh $((_ze_sp + 32)); _ze_scl=$RET
        if [ $((_ze_snl + _ze_sel + _ze_scl)) -gt $((_ze_cdend - _ze_sp - 46)) ]; then
          rerr "zip/extract: truncated central directory entry"; return 1
        fi
        if [ "$_ze_su" -gt 16777216 ] || [ $((_ze_dt + _ze_su)) -gt 16777216 ]; then
          rerr "zip/extract: total extracted size exceeds 16 MiB limit"; return 1
        fi
        _ze_dt=$((_ze_dt + _ze_su))
        _ze_sp=$((_ze_sp + 46 + _ze_snl + _ze_sel + _ze_scl))
        _ze_si=$((_ze_si + 1))
      done
    fi
    mkl; _ze_out=$RET
    _ze_pos=$_ze_cdoff; _ze_tot=0; _ze_i=0
    while [ "$_ze_i" -lt "$_ze_ne" ]; do
      if [ $((_ze_pos + 46)) -gt "$_ze_cdend" ]; then rerr "${_ze_bn}: corrupt central directory entry"; return 1; fi
      eval "_b0=\$ZIPB_${_ze_pos}; _b1=\$ZIPB_$((_ze_pos+1)); _b2=\$ZIPB_$((_ze_pos+2)); _b3=\$ZIPB_$((_ze_pos+3))"
      if [ "$_b0" -ne 80 ] || [ "$_b1" -ne 75 ] || [ "$_b2" -ne 1 ] || [ "$_b3" -ne 2 ]; then
        rerr "${_ze_bn}: corrupt central directory entry"; return 1
      fi
      zip_le16_sh $((_ze_pos + 8));  _ze_fl=$RET
      zip_le16_sh $((_ze_pos + 10)); _ze_mt=$RET
      zip_le32_sh $((_ze_pos + 16)); _ze_cr=$RET
      zip_le32_sh $((_ze_pos + 20)); _ze_cs=$RET
      zip_le32_sh $((_ze_pos + 24)); _ze_us=$RET
      zip_le16_sh $((_ze_pos + 28)); _ze_nl=$RET
      zip_le16_sh $((_ze_pos + 30)); _ze_el=$RET
      zip_le16_sh $((_ze_pos + 32)); _ze_cl=$RET
      zip_le32_sh $((_ze_pos + 42)); _ze_lo=$RET
      if [ $((_ze_nl + _ze_el + _ze_cl)) -gt $((_ze_cdend - _ze_pos - 46)) ]; then
        rerr "${_ze_bn}: truncated central directory entry"; return 1
      fi
      _ze_noff=$((_ze_pos + 46))
      if ! zip_str_from_arr_sh "$_ze_noff" "$_ze_nl"; then
        rerr "${_ze_bn}: NUL byte in entry name"; return 1
      fi
      _ze_nm=$RET
      _ze_pos=$((_ze_pos + 46 + _ze_nl + _ze_el + _ze_cl))
      if [ "$_ze_ext" -eq 0 ]; then
        mkm; _ze_m=$RET
        mputs "$_ze_m" "name" "$_ze_nm"
        mputi "$_ze_m" "size" "$_ze_us"
        mputi "$_ze_m" "compressed_size" "$_ze_cs"
        if [ "$_ze_mt" -eq 0 ]; then _ze_ms="store"; elif [ "$_ze_mt" -eq 8 ]; then _ze_ms="deflate"; else _ze_ms="unknown"; fi
        mputs "$_ze_m" "method" "$_ze_ms"
        mputi "$_ze_m" "crc32" "$_ze_cr"
        lpush "$_ze_out" "$_ze_m"
        _ze_i=$((_ze_i + 1)); continue
      fi
      if ! zip_safe_path_sh "$_ze_nm"; then rerr "zip/extract: unsafe path traversal in ZIP entry"; return 1; fi
      if [ $((_ze_fl & 1)) -ne 0 ]; then rerr "zip/extract: encrypted ZIP entries are not supported"; return 1; fi
      if [ "$_ze_mt" -ne 0 ] && [ "$_ze_mt" -ne 8 ]; then rerr "zip/extract: unsupported compression method ${_ze_mt}"; return 1; fi
      if [ $((_ze_lo + 30)) -gt "$_ze_n" ]; then rerr "zip/extract: invalid local file header"; return 1; fi
      eval "_l0=\$ZIPB_${_ze_lo}; _l1=\$ZIPB_$((_ze_lo+1)); _l2=\$ZIPB_$((_ze_lo+2)); _l3=\$ZIPB_$((_ze_lo+3))"
      if [ "$_l0" -ne 80 ] || [ "$_l1" -ne 75 ] || [ "$_l2" -ne 3 ] || [ "$_l3" -ne 4 ]; then
        rerr "zip/extract: invalid local file header"; return 1
      fi
      zip_le16_sh $((_ze_lo + 6));  _ze_lfl=$RET
      zip_le16_sh $((_ze_lo + 8));  _ze_lmt=$RET
      zip_le32_sh $((_ze_lo + 14)); _ze_lcr=$RET
      zip_le32_sh $((_ze_lo + 18)); _ze_lcs=$RET
      zip_le32_sh $((_ze_lo + 22)); _ze_lus=$RET
      zip_le16_sh $((_ze_lo + 26)); _ze_lnl=$RET
      zip_le16_sh $((_ze_lo + 28)); _ze_lel=$RET
      if [ $((_ze_lnl + _ze_lel)) -gt $((_ze_n - _ze_lo - 30)) ]; then rerr "zip/extract: truncated local file header"; return 1; fi
      if [ $((_ze_lfl & 1)) -ne 0 ]; then rerr "zip/extract: encrypted ZIP entries are not supported"; return 1; fi
      if [ "$_ze_lmt" -ne "$_ze_mt" ] || [ "$_ze_lnl" -ne "$_ze_nl" ]; then rerr "zip/extract: local header mismatch"; return 1; fi
      _ze_k=0
      while [ "$_ze_k" -lt "$_ze_nl" ]; do
        eval "_zb1=\$ZIPB_$((_ze_lo + 30 + _ze_k)); _zb2=\$ZIPB_$((_ze_noff + _ze_k))"
        if [ "$_zb1" -ne "$_zb2" ]; then rerr "zip/extract: local header mismatch"; return 1; fi
        _ze_k=$((_ze_k + 1))
      done
      if [ $((_ze_lfl & 8)) -eq 0 ]; then
        if [ "$_ze_lcr" -ne "$_ze_cr" ] || [ "$_ze_lcs" -ne "$_ze_cs" ] || [ "$_ze_lus" -ne "$_ze_us" ]; then
          rerr "zip/extract: local header mismatch"; return 1
        fi
      fi
      _ze_do=$((_ze_lo + 30 + _ze_lnl + _ze_lel))
      if [ "$_ze_cs" -gt $((_ze_n - _ze_do)) ]; then rerr "zip/extract: truncated entry data"; return 1; fi
      if [ "$_ze_us" -gt 16777216 ] || [ $((_ze_tot + _ze_us)) -gt 16777216 ]; then
        rerr "zip/extract: total extracted size exceeds 16 MiB limit"; return 1
      fi
      if [ "$_ze_mt" -eq 0 ]; then
        if [ "$_ze_cs" -ne "$_ze_us" ]; then rerr "zip/extract: stored entry size mismatch"; return 1; fi
        mkl; _ze_dl=$RET; _ze_k=0
        while [ "$_ze_k" -lt "$_ze_cs" ]; do
          eval "_zb=\$ZIPB_$((_ze_do + _ze_k))"
          eval "SHAB_${_ze_k}=\$_zb"
          lpushi "$_ze_dl" "$_zb"
          _ze_k=$((_ze_k + 1))
        done
        crc32_arr_sh "$_ze_cs"
        if [ "$RET" -ne "$_ze_cr" ]; then rerr "zip/extract: CRC-32 or size mismatch"; return 1; fi
        _ze_dlen=$_ze_cs
      else
        zip_inflate_raw_sh "$_ze_do" "$_ze_cs" $((16777216 - _ze_tot))
        _ze_irc=$?
        if [ "$_ze_irc" -eq 2 ]; then rerr "zip/extract: total extracted size exceeds 16 MiB limit"; return 1; fi
        if [ "$_ze_irc" -ne 0 ]; then rerr "zip/extract: corrupt DEFLATE stream"; return 1; fi
        _ze_dl=$_io_dl; _ze_dlen=$_io_n
        crc32_arr_sh "$_ze_dlen"
        if [ "$_ze_dlen" -ne "$_ze_us" ] || [ "$RET" -ne "$_ze_cr" ]; then
          rerr "zip/extract: CRC-32 or size mismatch"; return 1
        fi
      fi
      _ze_tot=$((_ze_tot + _ze_dlen))
      mkm; _ze_m=$RET
      mputs "$_ze_m" "name" "$_ze_nm"
      mput "$_ze_m" "bytes" "$_ze_dl"
      mputi "$_ze_m" "size" "$_ze_dlen"
      mputi "$_ze_m" "crc32" "$_ze_cr"
      lpush "$_ze_out" "$_ze_m"
      _ze_i=$((_ze_i + 1))
    done
    RET=$_ze_out; return 0
    ;;

  # ---- Strict RFC 3629 UTF-8 Codepoint Primitives (core) ----
  utf8/valid?)
    ac 1 1 || return 1; get_v1; vtype _uv_t "$_v1"
    if [ "$_uv_t" = "S" ]; then
      vget _uv_s "$_v1"; utf8_bytes_from_str_sh "$_uv_s"; _uv_n=$RET
    elif [ "$_uv_t" = "L" ]; then
      b64_read_byte_list_sh "utf8/valid?" "$_v1" "UTFB" || return 1; _uv_n=$RET
    else
      rerr "utf8/valid?: expected str or byte list"; return 1
    fi
    _uv_p=0; _uv_ok=1
    while [ "$_uv_p" -lt "$_uv_n" ]; do
      if ! utf8_decode_one_sh "$_uv_p" "$_uv_n"; then _uv_ok=0; break; fi
      _uv_p=$((_uv_p + _ud_adv))
    done
    if [ "$_uv_ok" -eq 1 ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  utf8/len)
    r1 S || return 1; vget _ul_s "$_v1"
    utf8_bytes_from_str_sh "$_ul_s"; _ul_n=$RET; _ul_p=0; _ul_c=0
    while [ "$_ul_p" -lt "$_ul_n" ]; do
      if ! utf8_decode_one_sh "$_ul_p" "$_ul_n"; then rerr "utf8/len: invalid UTF-8"; return 1; fi
      _ul_p=$((_ul_p + _ud_adv)); _ul_c=$((_ul_c + 1))
    done
    mki "$_ul_c"; return 0
    ;;
  utf8/chars|str/chars)
    r1 S || return 1; vget _uc_s "$_v1"
    utf8_bytes_from_str_sh "$_uc_s"; _uc_n=$RET; _uc_p=0
    mkl; _uc_out=$RET
    while [ "$_uc_p" -lt "$_uc_n" ]; do
      if ! utf8_decode_one_sh "$_uc_p" "$_uc_n"; then rerr "$_bn: invalid UTF-8"; return 1; fi
      utf8_cp_to_str_sh "$RET"
      mks "$RET"; lpush "$_uc_out" "$RET"
      _uc_p=$((_uc_p + _ud_adv))
    done
    RET=$_uc_out; return 0
    ;;
  utf8/slice)
    ac 2 3 || return 1; get_v12; rt "$_v1" S || return 1; rt "$_v2" I || return 1
    _us_has_en=0; _us_en=0
    if [ "$_ac" -eq 3 ]; then lget _v3 "$_al" 2; rt "$_v3" I || return 1; vget _us_en "$_v3"; _us_has_en=1; fi
    vget _us_s "$_v1"; vget _us_st "$_v2"
    utf8_bytes_from_str_sh "$_us_s"; _us_n=$RET; _us_p=0; _us_nc=0
    while [ "$_us_p" -lt "$_us_n" ]; do
      if ! utf8_decode_one_sh "$_us_p" "$_us_n"; then rerr "utf8/slice: invalid UTF-8"; return 1; fi
      eval "UTFC_${_us_nc}=\$RET"
      _us_p=$((_us_p + _ud_adv)); _us_nc=$((_us_nc + 1))
    done
    [ "$_us_has_en" -eq 0 ] && _us_en=$_us_nc
    [ "$_us_st" -lt 0 ] && _us_st=$((_us_nc + _us_st))
    [ "$_us_en" -lt 0 ] && _us_en=$((_us_nc + _us_en))
    [ "$_us_st" -lt 0 ] && _us_st=0
    [ "$_us_st" -gt "$_us_nc" ] && _us_st=$_us_nc
    [ "$_us_en" -lt "$_us_st" ] && _us_en=$_us_st
    [ "$_us_en" -gt "$_us_nc" ] && _us_en=$_us_nc
    _us_res=""; _us_i=$_us_st
    while [ "$_us_i" -lt "$_us_en" ]; do
      eval "_ucp=\$UTFC_${_us_i}"
      utf8_cp_to_str_sh "$_ucp"
      _us_res="${_us_res}${RET}"
      _us_i=$((_us_i + 1))
    done
    mks "$_us_res"; return 0
    ;;
  utf8/codepoints)
    r1 S || return 1; vget _up_s "$_v1"
    utf8_bytes_from_str_sh "$_up_s"; _up_n=$RET; _up_p=0
    mkl; _up_out=$RET
    while [ "$_up_p" -lt "$_up_n" ]; do
      if ! utf8_decode_one_sh "$_up_p" "$_up_n"; then rerr "utf8/codepoints: invalid UTF-8"; return 1; fi
      lpushi "$_up_out" "$RET"
      _up_p=$((_up_p + _ud_adv))
    done
    RET=$_up_out; return 0
    ;;
  utf8/from-codepoints)
    r1 L || return 1; llen _uf_n "$_v1"
    if [ "$_uf_n" -gt 4194304 ]; then rerr "utf8/from-codepoints: exceeds 4 MiB codepoint limit"; return 1; fi
    _uf_res=""; _uf_i=0
    while [ "$_uf_i" -lt "$_uf_n" ]; do
      lget _uf_el "$_v1" "$_uf_i"; vtype _uf_t "$_uf_el"
      if [ "$_uf_t" != "I" ]; then rerr "utf8/from-codepoints: expected int codepoints"; return 1; fi
      vget _uf_cp "$_uf_el"
      if [ "$_uf_cp" -eq 0 ]; then rerr "utf8/from-codepoints: NUL codepoint U+0000 not allowed in strings"; return 1; fi
      if [ "$_uf_cp" -lt 0 ] || [ "$_uf_cp" -gt 1114111 ] || { [ "$_uf_cp" -ge 55296 ] && [ "$_uf_cp" -le 57343 ]; }; then
        rerr "utf8/from-codepoints: invalid Unicode scalar value ${_uf_cp}"; return 1
      fi
      utf8_cp_to_str_sh "$_uf_cp"
      _uf_res="${_uf_res}${RET}"
      _uf_i=$((_uf_i + 1))
    done
    mks "$_uf_res"; return 0
    ;;

  # ---- TOML 1.0 Codec (core) ----
  toml/parse)
    r1 S || return 1; vget _tp_s "$_v1"
    if [ "${#_tp_s}" -gt 4194304 ]; then rerr "toml/parse: input exceeds 4 MiB limit"; return 1; fi
    if ! utf8_valid_str_sh "$_tp_s"; then rerr "toml/parse: invalid UTF-8 input"; return 1; fi
    toml_init_src_sh "$_tp_s"
    if ! toml_parse_doc_sh; then toml_cleanup_src_sh; return 1; fi
    _tp_out=$RET
    toml_cleanup_src_sh
    RET=$_tp_out; return 0
    ;;
  toml/encode)
    r1 M || return 1
    TML_OUT=""
    toml_emit_table_sh "$_v1" "" 0 || return 1
    mks "$TML_OUT"; return 0
    ;;

  # ---- Hiccup XML Parser (core) ----
  xml/parse)
    r1 S || return 1; vget _xp_s "$_v1"
    if [ "${#_xp_s}" -gt 4194304 ]; then rerr "xml/parse: input exceeds 4 MiB limit"; return 1; fi
    if ! utf8_valid_str_sh "$_xp_s"; then rerr "xml/parse: invalid UTF-8 input"; return 1; fi
    xml_init_src_sh "$_xp_s"
    _xpi=0
    while [ "$_xpi" -lt "$XML_LEN" ]; do
      eval "_xc=\$XMLC_${_xpi}"
      case $_xc in
      ' '|"$TAB"|"$CR"|"$NL"|['!-~']) ;;
      *)
        ord_byte_sh "$_xc"
        if [ "$RET" -lt 32 ]; then
          xml_cleanup_src_sh
          rerr "xml/parse: invalid control character in XML input"; return 1
        fi ;;
      esac
      _xpi=$((_xpi + 1))
    done
    if ! xml_skip_misc_sh 1; then xml_cleanup_src_sh; return 1; fi
    if [ "$XML_POS" -ge "$XML_LEN" ]; then xml_cleanup_src_sh; rerr "xml/parse: expected root element"; return 1; fi
    eval "_xc=\$XMLC_${XML_POS}"
    if [ "$_xc" != "<" ]; then xml_cleanup_src_sh; rerr "xml/parse: expected root element"; return 1; fi
    if ! xml_parse_elem_sh; then xml_cleanup_src_sh; return 1; fi
    _xp_root=$RET
    if ! xml_skip_misc_sh 0; then xml_cleanup_src_sh; return 1; fi
    if [ "$XML_POS" -lt "$XML_LEN" ]; then xml_cleanup_src_sh; rerr "xml/parse: unexpected trailing content after root element"; return 1; fi
    xml_cleanup_src_sh
    RET=$_xp_root; return 0
    ;;
  *) return 127 ;;
  esac
}
