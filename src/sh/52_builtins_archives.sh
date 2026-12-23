# @doc-module Pure-Core Tar & Gzip Archives
# @doc-desc Zero-dependency POSIX ustar tar packing/unpacking and RFC 1952/1951 gzip/DEFLATE compression & decompression with checksum verification and 16 MiB zip-bomb protection.
# @doc-c-peer src/c/29b_builtins_archives.c
#
# @doc-group POSIX ustar Tar & RFC 1952 Gzip
# @doc-note Pure-core NUL-safe archive creation and extraction working even under --allow "" and PATH="". C99 emits deterministic RFC 1951 fixed-Huffman DEFLATE; POSIX sh delegates to host gzip/python3 when available or falls back to RFC 1951 stored blocks under empty PATH. Gzip decompression enforces CRC-32, ISIZE, and a 16 MiB decompressed cap.
# @doc-fns tar/pack tar/unpack gzip/compress-bytes gzip/decompress-bytes
# @doc-example (str/from-bytes (gzip/decompress-bytes (gzip/compress-bytes (str/to-bytes "hello"))))
# ---- Axis 3 Archives & Compression: Pure-Core POSIX ustar tar & RFC 1952 gzip ----

tar_oct_pad_sh() {
  # tar_oct_pad_sh <int_val> <width> -> RET=zero-padded octal str of exact width
  _to_v=$1; _to_w=$2; _to_s=""
  if [ "$_to_v" -eq 0 ]; then
    _to_s="0"
  else
    while [ "$_to_v" -gt 0 ]; do
      _to_s="$((_to_v & 7))${_to_s}"
      _to_v=$((_to_v >> 3))
    done
  fi
  while [ "${#_to_s}" -lt "$_to_w" ]; do _to_s="0${_to_s}"; done
  RET=$_to_s
}

tar_put_str_sh() {
  # tar_put_str_sh <off> <str> <max_len> -> writes bytes into TARH_<off+i>
  _tp_off=$1; _tp_s=$2; _tp_max=$3; _tp_i=0
  while [ -n "$_tp_s" ] && [ "$_tp_i" -lt "$_tp_max" ]; do
    _tp_r=${_tp_s#?}; _tp_c=${_tp_s%"$_tp_r"}; _tp_s=$_tp_r
    ord_byte_sh "$_tp_c"
    eval "TARH_$((_tp_off + _tp_i))=\$RET"
    _tp_i=$((_tp_i + 1))
  done
}

tar_get_cstr_sh() {
  # tar_get_cstr_sh <base_off> <max_len> -> reads NUL-terminated bytes from SHAB_ into RET
  _tg_b=$1; _tg_m=$2; _tg_i=0; _tg_fmt=""
  while [ "$_tg_i" -lt "$_tg_m" ]; do
    eval "_tg_v=\$SHAB_$((_tg_b + _tg_i))"
    [ "$_tg_v" -eq 0 ] && break
    byte_to_oct3_sh "$_tg_v"
    _tg_fmt="${_tg_fmt}${RET}"
    _tg_i=$((_tg_i + 1))
  done
  if [ -z "$_tg_fmt" ]; then
    RET=""
  else
    _tg_s=$(printf "${_tg_fmt}x")
    RET=${_tg_s%x}
  fi
}

tar_get_oct_sh() {
  # tar_get_oct_sh <base_off> <len> -> parses POSIX octal header field into RET, returns 0 ok else 1
  _go_b=$1; _go_l=$2; _go_i=0; _go_v=0; _go_seen=0
  while [ "$_go_i" -lt "$_go_l" ]; do
    eval "_go_c=\$SHAB_$((_go_b + _go_i))"
    if [ "$_go_c" -eq 32 ] || [ "$_go_c" -eq 0 ]; then
      if [ "$_go_seen" -eq 1 ]; then break; fi
    elif [ "$_go_c" -ge 48 ] && [ "$_go_c" -le 55 ]; then
      _go_seen=1
      _go_v=$((_go_v * 8 + (_go_c - 48)))
    else
      return 1
    fi
    _go_i=$((_go_i + 1))
  done
  RET=$_go_v; return 0
}

crc32_arr_sh() {
  # crc32_arr_sh <n> [start_idx] (reads SHAB_start..start+n-1) -> RET = u32 crc32
  _cr_n=$1; _cr_st=${2:-0}; _cr_end=$((_cr_st + _cr_n)); _cr_c=4294967295; _cr_i=$_cr_st
  while [ "$_cr_i" -lt "$_cr_end" ]; do
    eval "_cr_b=\$SHAB_${_cr_i}"
    _cr_c=$((_cr_c ^ _cr_b))
    _cr_k=0
    while [ "$_cr_k" -lt 8 ]; do
      if [ $((_cr_c & 1)) -ne 0 ]; then
        _cr_c=$(( (_cr_c >> 1) ^ 3988292384 ))
      else
        _cr_c=$((_cr_c >> 1))
      fi
      _cr_k=$((_cr_k + 1))
    done
    _cr_i=$((_cr_i + 1))
  done
  RET=$((_cr_c ^ 4294967295))
}

gz_write_bin_sh() {
  # gz_write_bin_sh <n> <file> (reads SHAB_0..n-1) -> writes raw binary bytes to file
  _gw_n=$1; _gw_f=$2
  if [ "$_gw_n" -eq 0 ]; then
    { : > "$_gw_f"; } 2>/dev/null
    return $?
  fi
  _gw_fmt=""; _gw_i=0
  {
    {
      while [ "$_gw_i" -lt "$_gw_n" ]; do
        eval "_gw_b=\$SHAB_${_gw_i}"
        byte_to_oct3_sh "$_gw_b"
        _gw_fmt="${_gw_fmt}${RET}"
        _gw_i=$((_gw_i + 1))
        if [ $((_gw_i % 64)) -eq 0 ]; then
          printf "$_gw_fmt"
          _gw_fmt=""
        fi
      done
      if [ -n "$_gw_fmt" ]; then printf "$_gw_fmt"; fi
    } > "$_gw_f"
  } 2>/dev/null
}

gz_validate_list_sh() {
  # gz_validate_list_sh <caller> <list_vid> -> validates byte list 0..255 without creating SHAB_* vars; RET=len
  _gv_c=$1; _gv_l=$2
  eval "_gv_n=\$VL_$_gv_l"
  _gv_i=0
  while [ "$_gv_i" -lt "$_gv_n" ]; do
    eval "_gv_e=\$VL_${_gv_l}_${_gv_i}"
    req_t "$_gv_c" "$_gv_e" "I" || return 1
    eval "_gv_b=\$VV_$_gv_e"
    if [ "$_gv_b" -lt 0 ] || [ "$_gv_b" -gt 255 ]; then
      rerr "${_gv_c}: byte value out of range (0..255)"; return 1
    fi
    _gv_i=$((_gv_i + 1))
  done
  RET=$_gv_n
  return 0
}

gz_write_list_sh() {
  # gz_write_list_sh <list_vid> <n> <file> -> writes list bytes directly to file (zero SHAB_* vars)
  _gwl_l=$1; _gwl_n=$2; _gwl_f=$3
  if [ "$_gwl_n" -eq 0 ]; then
    { : > "$_gwl_f"; } 2>/dev/null
    return $?
  fi
  if command -v python3 >/dev/null 2>&1; then
    { : > "$_gwl_f"; } 2>/dev/null || return 1
    _gwl_i=0; _gwl_buf=""
    {
      while [ "$_gwl_i" -lt "$_gwl_n" ]; do
        eval "_gwl_e=\$VL_${_gwl_l}_${_gwl_i}"
        eval "_gwl_b=\$VV_$_gwl_e"
        _gwl_buf="${_gwl_buf} ${_gwl_b}"
        _gwl_i=$((_gwl_i + 1))
        if [ $((_gwl_i % 256)) -eq 0 ]; then
          printf '%s\n' "$_gwl_buf"
          _gwl_buf=""
        fi
      done
      [ -n "$_gwl_buf" ] && printf '%s\n' "$_gwl_buf"
    } | python3 -I -W ignore -c 'import sys
with open(sys.argv[1], "wb") as f:
    f.write(bytes(int(x) for x in sys.stdin.read().split()))' "$_gwl_f" 2>/dev/null
    return $?
  fi
  _gwl_i=0; _gwl_fmt=""
  {
    {
      while [ "$_gwl_i" -lt "$_gwl_n" ]; do
        eval "_gwl_e=\$VL_${_gwl_l}_${_gwl_i}"
        eval "_gwl_b=\$VV_$_gwl_e"
        byte_to_oct3_sh "$_gwl_b"
        _gwl_fmt="${_gwl_fmt}${RET}"
        _gwl_i=$((_gwl_i + 1))
        if [ $((_gwl_i % 64)) -eq 0 ]; then
          printf "$_gwl_fmt"
          _gwl_fmt=""
        fi
      done
      if [ -n "$_gwl_fmt" ]; then printf "$_gwl_fmt"; fi
    } > "$_gwl_f"
  } 2>/dev/null
}

gz_chk_hdr_sh() {
  # gz_chk_hdr_sh <list_vid> <len> <start_pos> -> validates RFC 1952 header, reserved flags & FHCRC
  _gh_l=$1; _gh_n=$2; _gh_s=$3
  [ $((_gh_s + 18)) -gt "$_gh_n" ] && return 1
  eval "_gh_e0=\$VL_${_gh_l}_${_gh_s}; _gh_e1=\$VL_${_gh_l}_$((_gh_s+1)); _gh_e2=\$VL_${_gh_l}_$((_gh_s+2)); _gh_e3=\$VL_${_gh_l}_$((_gh_s+3))"
  eval "_gh_b0=\$VV_$_gh_e0; _gh_b1=\$VV_$_gh_e1; _gh_b2=\$VV_$_gh_e2; _gh_flg=\$VV_$_gh_e3"
  if [ "$_gh_b0" -ne 31 ] || [ "$_gh_b1" -ne 139 ] || [ "$_gh_b2" -ne 8 ] || [ $((_gh_flg & 224)) -ne 0 ]; then
    return 1
  fi
  _gh_p=$((_gh_s + 10))
  if [ $((_gh_flg & 4)) -ne 0 ]; then
    [ $((_gh_p + 2)) -gt "$_gh_n" ] && return 1
    eval "_gh_e0=\$VL_${_gh_l}_${_gh_p}; _gh_e1=\$VL_${_gh_l}_$((_gh_p+1))"
    eval "_gh_xl=\$(( VV_$_gh_e0 | (VV_$_gh_e1 << 8) ))"
    _gh_p=$((_gh_p + 2 + _gh_xl))
    [ "$_gh_p" -gt "$_gh_n" ] && return 1
  fi
  if [ $((_gh_flg & 8)) -ne 0 ]; then
    _gh_z=0
    while [ "$_gh_p" -lt "$_gh_n" ]; do
      eval "_gh_e=\$VL_${_gh_l}_${_gh_p}"
      eval "_gh_b=\$VV_$_gh_e"
      _gh_p=$((_gh_p + 1))
      [ "$_gh_b" -eq 0 ] && { _gh_z=1; break; }
    done
    [ "$_gh_z" -eq 0 ] && return 1
  fi
  if [ $((_gh_flg & 16)) -ne 0 ]; then
    _gh_z=0
    while [ "$_gh_p" -lt "$_gh_n" ]; do
      eval "_gh_e=\$VL_${_gh_l}_${_gh_p}"
      eval "_gh_b=\$VV_$_gh_e"
      _gh_p=$((_gh_p + 1))
      [ "$_gh_b" -eq 0 ] && { _gh_z=1; break; }
    done
    [ "$_gh_z" -eq 0 ] && return 1
  fi
  if [ $((_gh_flg & 2)) -ne 0 ]; then
    [ $((_gh_p + 2)) -gt "$_gh_n" ] && return 1
    _gh_hl=$((_gh_p - _gh_s))
    _gh_i=0
    while [ "$_gh_i" -lt "$_gh_hl" ]; do
      eval "_gh_e=\$VL_${_gh_l}_$((_gh_s + _gh_i))"
      eval "SHAB_${_gh_i}=\$VV_$_gh_e"
      _gh_i=$((_gh_i + 1))
    done
    eval "_gh_e0=\$VL_${_gh_l}_${_gh_p}; _gh_e1=\$VL_${_gh_l}_$((_gh_p+1))"
    eval "_gh_want=\$(( VV_$_gh_e0 | (VV_$_gh_e1 << 8) ))"
    crc32_arr_sh "$_gh_hl"
    [ $((RET & 65535)) -ne "$_gh_want" ] && return 1
  fi
  return 0
}

gz_read_bin_to_list_sh() {
  # gz_read_bin_to_list_sh <file> <max_bytes> -> RET=list_vid, returns 0 ok else 1 (2=limit exceeded)
  _gr_f=$1; _gr_max=$2
  if command -v python3 >/dev/null 2>&1; then
    _gr_out=$(python3 -I -W ignore -c '
import sys
with open(sys.argv[1], "rb") as f:
    d = f.read(int(sys.argv[2]) + 1)
if len(d) > int(sys.argv[2]):
    sys.exit(2)
print(" ".join(str(b) for b in d))
' "$_gr_f" "$_gr_max" 2>/dev/null)
    _gr_rc=$?
    [ "$_gr_rc" -ne 0 ] && return "$_gr_rc"
    mkl; _gr_l=$RET
    for _gr_b in $_gr_out; do lpushi "$_gr_l" "$_gr_b"; done
    RET=$_gr_l; return 0
  elif command -v od >/dev/null 2>&1; then
    _gr_out=$(od -An -tu1 -v < "$_gr_f" 2>/dev/null) || return 1
    mkl; _gr_l=$RET; _gr_c=0
    for _gr_b in $_gr_out; do
      _gr_c=$((_gr_c + 1))
      [ "$_gr_c" -gt "$_gr_max" ] && return 2
      lpushi "$_gr_l" "$_gr_b"
    done
    RET=$_gr_l; return 0
  fi
  return 1
}

call_builtin_archives() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  tar/pack)
    r1 L || return 1
    _tp_xs=$_v1
    llen _tp_ne "$_tp_xs"
    mkl; _tp_out=$RET
    _tp_ei=0
    while [ "$_tp_ei" -lt "$_tp_ne" ]; do
      lget _tp_m "$_tp_xs" "$_tp_ei"
      req_t "tar/pack entry" "$_tp_m" "M" || return 1
      if ! mget "$_tp_m" "name"; then rerr "tar/pack: entry missing 'name'"; return 1; fi
      req_t "tar/pack name" "$RET" "S" || return 1
      vget _tp_name "$RET"
      if [ -z "$_tp_name" ]; then rerr "tar/pack: empty entry name"; return 1; fi
      _tp_type="file"
      if mget "$_tp_m" "type"; then
        req_t "tar/pack type" "$RET" "S" || return 1
        vget _tp_type "$RET"
      fi
      case $_tp_type in
      file)    _tp_tf=48; _tp_dmode=420 ;;
      dir)     _tp_tf=53; _tp_dmode=493 ;;
      symlink) _tp_tf=50; _tp_dmode=511 ;;
      *) rerr "tar/pack: invalid entry type '$_tp_type'"; return 1 ;;
      esac
      _tp_mode=$_tp_dmode
      if mget "$_tp_m" "mode"; then
        req_t "tar/pack mode" "$RET" "I" || return 1
        vget _tp_mode "$RET"
        if [ "$_tp_mode" -lt 0 ] || [ "$_tp_mode" -gt 4095 ]; then
          rerr "tar/pack: mode out of range (0..4095)"; return 1
        fi
      fi
      _tp_mtime=0
      if mget "$_tp_m" "mtime"; then
        req_t "tar/pack mtime" "$RET" "I" || return 1
        vget _tp_mtime "$RET"
        if [ "$_tp_mtime" -lt 0 ] || [ "$_tp_mtime" -gt 8589934591 ]; then rerr "tar/pack: mtime out of range (0..8589934591)"; return 1; fi
      fi
      _tp_lnk=""
      if [ "$_tp_type" = "symlink" ]; then
        if ! mget "$_tp_m" "linkname"; then rerr "tar/pack: symlink entry missing 'linkname'"; return 1; fi
        req_t "tar/pack linkname" "$RET" "S" || return 1
        vget _tp_lnk "$RET"
        if [ "${#_tp_lnk}" -gt 100 ]; then rerr "tar/pack: linkname exceeds 100 bytes"; return 1; fi
      fi
      # Split name into ustar prefix (<=155) + name (<=100) if needed
      _tp_pfx=""; _tp_nm=$_tp_name
      if [ "${#_tp_nm}" -gt 100 ]; then
        _tp_split_ok=0
        _tp_try=$_tp_name
        while :; do
          case $_tp_try in
          */*)
            _tp_try=${_tp_try%/*}
            _tp_suf=${_tp_name#"${_tp_try}/"}
            if [ -n "$_tp_try" ] && [ "${#_tp_try}" -le 155 ] && [ "${#_tp_suf}" -le 100 ] && [ -n "$_tp_suf" ]; then
              _tp_pfx=$_tp_try; _tp_nm=$_tp_suf; _tp_split_ok=1; break
            fi ;;
          *) break ;;
          esac
        done
        if [ "$_tp_split_ok" -eq 0 ]; then rerr "tar/pack: entry name too long for ustar"; return 1; fi
      fi
      # Payload bytes (only for regular files)
      _tp_psz=0
      if [ "$_tp_type" = "file" ]; then
        if mget "$_tp_m" "bytes"; then
          b64_read_byte_list_sh "tar/pack" "$RET" "SHAB" || return 1
          _tp_psz=$RET
        elif mget "$_tp_m" "data"; then
          req_t "tar/pack data" "$RET" "S" || return 1
          vget _tp_ds "$RET"
          while [ -n "$_tp_ds" ]; do
            _tp_dr=${_tp_ds#?}; _tp_dc=${_tp_ds%"$_tp_dr"}; _tp_ds=$_tp_dr
            ord_byte_sh "$_tp_dc"
            eval "SHAB_${_tp_psz}=\$RET"
            _tp_psz=$((_tp_psz + 1))
          done
        fi
      fi
      # Build 512-byte ustar header in TARH_0..511
      _tp_hi=0
      while [ "$_tp_hi" -lt 512 ]; do eval "TARH_${_tp_hi}=0"; _tp_hi=$((_tp_hi + 1)); done
      tar_put_str_sh 0 "$_tp_nm" 100
      tar_oct_pad_sh "$_tp_mode" 7; tar_put_str_sh 100 "$RET" 7
      tar_put_str_sh 108 "0000000" 7
      tar_put_str_sh 116 "0000000" 7
      tar_oct_pad_sh "$_tp_psz" 11; tar_put_str_sh 124 "$RET" 11
      tar_oct_pad_sh "$_tp_mtime" 11; tar_put_str_sh 136 "$RET" 11
      _tp_hi=148; while [ "$_tp_hi" -lt 156 ]; do eval "TARH_${_tp_hi}=32"; _tp_hi=$((_tp_hi + 1)); done
      TARH_156=$_tp_tf
      [ -n "$_tp_lnk" ] && tar_put_str_sh 157 "$_tp_lnk" 100
      tar_put_str_sh 257 "ustar" 5
      TARH_263=48; TARH_264=48
      [ -n "$_tp_pfx" ] && tar_put_str_sh 345 "$_tp_pfx" 155
      _tp_sum=0; _tp_hi=0
      while [ "$_tp_hi" -lt 512 ]; do
        eval "_tp_hv=\$TARH_${_tp_hi}"
        _tp_sum=$((_tp_sum + _tp_hv))
        _tp_hi=$((_tp_hi + 1))
      done
      tar_oct_pad_sh "$_tp_sum" 6; tar_put_str_sh 148 "$RET" 6
      TARH_154=0; TARH_155=32
      _tp_hi=0
      while [ "$_tp_hi" -lt 512 ]; do
        eval "_tp_hv=\$TARH_${_tp_hi}"
        lpushi "$_tp_out" "$_tp_hv"
        _tp_hi=$((_tp_hi + 1))
      done
      _tp_pi=0
      while [ "$_tp_pi" -lt "$_tp_psz" ]; do
        eval "_tp_pv=\$SHAB_${_tp_pi}"
        lpushi "$_tp_out" "$_tp_pv"
        _tp_pi=$((_tp_pi + 1))
      done
      _tp_rem=$((_tp_psz % 512))
      if [ "$_tp_rem" -ne 0 ]; then
        _tp_pad=$((512 - _tp_rem))
        while [ "$_tp_pad" -gt 0 ]; do lpushi "$_tp_out" 0; _tp_pad=$((_tp_pad - 1)); done
      fi
      _tp_ei=$((_tp_ei + 1))
    done
    # Two 512-byte zero EOF blocks
    _tp_z=0
    while [ "$_tp_z" -lt 1024 ]; do lpushi "$_tp_out" 0; _tp_z=$((_tp_z + 1)); done
    RET=$_tp_out; return 0
    ;;
  tar/unpack)
    r1 L || return 1
    b64_read_byte_list_sh "tar/unpack" "$_v1" "SHAB" || return 1
    _tu_len=$RET
    if [ "$_tu_len" -eq 0 ] || [ $((_tu_len % 512)) -ne 0 ]; then
      rerr "tar/unpack: archive length must be a positive multiple of 512"; return 1
    fi
    mkl; _tu_out=$RET
    _tu_off=0
    while [ $((_tu_off + 512)) -le "$_tu_len" ]; do
      _tu_zero=1; _tu_i=0
      while [ "$_tu_i" -lt 512 ]; do
        eval "_tu_b=\$SHAB_$((_tu_off + _tu_i))"
        if [ "$_tu_b" -ne 0 ]; then _tu_zero=0; break; fi
        _tu_i=$((_tu_i + 1))
      done
      [ "$_tu_zero" -eq 1 ] && break
      tar_get_oct_sh $((_tu_off + 148)) 8 || { rerr "tar/unpack: invalid header checksum"; return 1; }
      _tu_want_sum=$RET
      _tu_sum=0; _tu_i=0
      while [ "$_tu_i" -lt 512 ]; do
        if [ "$_tu_i" -ge 148 ] && [ "$_tu_i" -lt 156 ]; then
          _tu_sum=$((_tu_sum + 32))
        else
          eval "_tu_b=\$SHAB_$((_tu_off + _tu_i))"
          _tu_sum=$((_tu_sum + _tu_b))
        fi
        _tu_i=$((_tu_i + 1))
      done
      if [ "$_tu_sum" -ne "$_tu_want_sum" ]; then
        rerr "tar/unpack: header checksum mismatch"; return 1
      fi
      tar_get_cstr_sh "$_tu_off" 100; _tu_nm=$RET
      tar_get_cstr_sh $((_tu_off + 257)) 6; _tu_mag=$RET
      if [ "$_tu_mag" = "ustar" ] || [ "$_tu_mag" = "ustar " ]; then
        tar_get_cstr_sh $((_tu_off + 345)) 155; _tu_pfx=$RET
        [ -n "$_tu_pfx" ] && _tu_nm="${_tu_pfx}/${_tu_nm}"
      fi
      tar_get_oct_sh $((_tu_off + 100)) 8 || { rerr "tar/unpack: invalid mode"; return 1; }
      _tu_mode=$((RET & 4095))
      tar_get_oct_sh $((_tu_off + 124)) 12 || { rerr "tar/unpack: invalid size"; return 1; }
      _tu_sz=$RET
      tar_get_oct_sh $((_tu_off + 136)) 12 || { rerr "tar/unpack: invalid mtime"; return 1; }
      _tu_mt=$RET
      eval "_tu_tf=\$SHAB_$((_tu_off + 156))"
      case $_tu_tf in
      0|48) _tu_ts="file" ;;
      53)   _tu_ts="dir" ;;
      50)   _tu_ts="symlink" ;;
      *)    _tu_ts="other" ;;
      esac
      tar_get_cstr_sh $((_tu_off + 157)) 100; _tu_lnk=$RET
      _tu_off=$((_tu_off + 512))
      if [ $((_tu_off + _tu_sz)) -gt "$_tu_len" ]; then
        rerr "tar/unpack: truncated entry payload"; return 1
      fi
      mkl; _tu_bl=$RET
      _tu_i=0
      while [ "$_tu_i" -lt "$_tu_sz" ]; do
        eval "_tu_b=\$SHAB_$((_tu_off + _tu_i))"
        lpushi "$_tu_bl" "$_tu_b"
        _tu_i=$((_tu_i + 1))
      done
      _tu_off=$((_tu_off + ((_tu_sz + 511) / 512) * 512))
      mkm; _tu_em=$RET
      mputs "$_tu_em" "name" "$_tu_nm"
      mputs "$_tu_em" "type" "$_tu_ts"
      mputi "$_tu_em" "mode" "$_tu_mode"
      mputi "$_tu_em" "size" "$_tu_sz"
      mputi "$_tu_em" "mtime" "$_tu_mt"
      if [ -n "$_tu_lnk" ]; then mputs "$_tu_em" "linkname" "$_tu_lnk"; else mput "$_tu_em" "linkname" "$V_NIL"; fi
      mput "$_tu_em" "bytes" "$_tu_bl"
      lpush "$_tu_out" "$_tu_em"
    done
    RET=$_tu_out; return 0
    ;;
  gzip/compress-bytes)
    r1 L || return 1
    gz_validate_list_sh "gzip/compress-bytes" "$_v1" || return 1
    _gc_n=$RET
    if [ "$_gc_n" -gt 16777216 ]; then rerr "gzip/compress-bytes: input exceeds limit (16777216 bytes)"; return 1; fi
    if command -v python3 >/dev/null 2>&1 || { command -v gzip >/dev/null 2>&1 && command -v od >/dev/null 2>&1; }; then
      if mk_priv_tmpdir_sh "shimu_gzc_"; then
        _gc_dir=$RET
        _gc_t1="${_gc_dir}/in"
        _gc_t2="${_gc_dir}/out"
        if gz_write_list_sh "$_v1" "$_gc_n" "$_gc_t1"; then
          _gc_ok=0
          if command -v gzip >/dev/null 2>&1 && gzip -c -n < "$_gc_t1" > "$_gc_t2" 2>/dev/null; then
            _gc_ok=1
          elif command -v python3 >/dev/null 2>&1 && python3 -I -W ignore -c 'import gzip,sys
with open(sys.argv[1],"rb") as f: d=f.read()
with open(sys.argv[2],"wb") as f: f.write(gzip.compress(d, mtime=0))' "$_gc_t1" "$_gc_t2" 2>/dev/null; then
            _gc_ok=1
          fi
          if [ "$_gc_ok" -eq 1 ] && gz_read_bin_to_list_sh "$_gc_t2" 16777216; then
            _gc_res=$RET
            rm -rf -- "$_gc_dir" 2>/dev/null || /bin/rm -rf -- "$_gc_dir" 2>/dev/null || true
            RET=$_gc_res; return 0
          fi
        fi
        rm -rf -- "$_gc_dir" 2>/dev/null || /bin/rm -rf -- "$_gc_dir" 2>/dev/null || true
      fi
    fi
    # Zero-PATH pure-sh RFC 1952 gzip with RFC 1951 stored blocks (BTYPE=0)
    b64_read_byte_list_sh "gzip/compress-bytes" "$_v1" "SHAB" || return 1
    crc32_arr_sh "$_gc_n"; _gc_crc=$RET
    mkl; _gc_out=$RET
    for _gc_hb in 31 139 8 0 0 0 0 0 0 255; do lpushi "$_gc_out" "$_gc_hb"; done
    _gc_pos=0
    while :; do
      _gc_rem=$((_gc_n - _gc_pos))
      if [ "$_gc_rem" -gt 65535 ]; then _gc_blk=65535; _gc_fin=0; else _gc_blk=$_gc_rem; _gc_fin=1; fi
      lpushi "$_gc_out" "$_gc_fin"
      lpushi "$_gc_out" $((_gc_blk & 255))
      lpushi "$_gc_out" $(((_gc_blk >> 8) & 255))
      _gc_nblk=$((_gc_blk ^ 65535))
      lpushi "$_gc_out" $((_gc_nblk & 255))
      lpushi "$_gc_out" $(((_gc_nblk >> 8) & 255))
      _gc_k=0
      while [ "$_gc_k" -lt "$_gc_blk" ]; do
        eval "_gc_b=\$SHAB_$((_gc_pos + _gc_k))"
        lpushi "$_gc_out" "$_gc_b"
        _gc_k=$((_gc_k + 1))
      done
      _gc_pos=$((_gc_pos + _gc_blk))
      [ "$_gc_fin" -eq 1 ] && break
    done
    lpushi "$_gc_out" $((_gc_crc & 255))
    lpushi "$_gc_out" $(((_gc_crc >> 8) & 255))
    lpushi "$_gc_out" $(((_gc_crc >> 16) & 255))
    lpushi "$_gc_out" $(((_gc_crc >> 24) & 255))
    lpushi "$_gc_out" $((_gc_n & 255))
    lpushi "$_gc_out" $(((_gc_n >> 8) & 255))
    lpushi "$_gc_out" $(((_gc_n >> 16) & 255))
    lpushi "$_gc_out" $(((_gc_n >> 24) & 255))
    RET=$_gc_out; return 0
    ;;
  gzip/decompress-bytes)
    r1 L || return 1
    gz_validate_list_sh "gzip/decompress-bytes" "$_v1" || return 1
    _gd_n=$RET
    if [ "$_gd_n" -lt 18 ]; then rerr "gzip/decompress-bytes: invalid or truncated gzip stream"; return 1; fi
    eval "_gd_e0=\$VL_${_v1}_0; _gd_e1=\$VL_${_v1}_1; _gd_e2=\$VL_${_v1}_2; _gd_e3=\$VL_${_v1}_3"
    eval "_gd_h0=\$VV_$_gd_e0; _gd_h1=\$VV_$_gd_e1; _gd_h2=\$VV_$_gd_e2; _gd_h3=\$VV_$_gd_e3"
    if [ "$_gd_h0" -ne 31 ] || [ "$_gd_h1" -ne 139 ] || [ "$_gd_h2" -ne 8 ]; then
      rerr "gzip/decompress-bytes: invalid gzip header"; return 1
    fi
    if [ $((_gd_h3 & 224)) -ne 0 ]; then
      rerr "gzip/decompress-bytes: invalid gzip header flags"; return 1
    fi
    if command -v python3 >/dev/null 2>&1 || { command -v gzip >/dev/null 2>&1 && command -v od >/dev/null 2>&1 && command -v wc >/dev/null 2>&1 && { command -v head >/dev/null 2>&1 || command -v dd >/dev/null 2>&1; }; }; then
      if mk_priv_tmpdir_sh "shimu_gzd_"; then
        _gd_dir=$RET
        _gd_t1="${_gd_dir}/in"
        _gd_t2="${_gd_dir}/out"
        _gd_st="${_gd_dir}/st"
        if gz_write_list_sh "$_v1" "$_gd_n" "$_gd_t1"; then
        _gd_rc=1
        if command -v python3 >/dev/null 2>&1; then
          python3 -I -W ignore -c '
import struct, sys, zlib
with open(sys.argv[1], "rb") as f:
    raw = f.read()
n = len(raw); pos = 0; out = bytearray(); lim = 16777216
if n < 18: sys.exit(1)
while pos < n:
    mhdr = pos
    if pos + 18 > n or raw[pos] != 0x1f or raw[pos+1] != 0x8b or raw[pos+2] != 8: sys.exit(1)
    flg = raw[pos+3]
    if flg & 0xe0: sys.exit(1)
    pos += 10
    if flg & 4:
        if pos + 2 > n: sys.exit(1)
        xl = raw[pos] | (raw[pos+1] << 8); pos += 2
        if pos + xl > n: sys.exit(1)
        pos += xl
    if flg & 8:
        z = raw.find(0, pos)
        if z < 0: sys.exit(1)
        pos = z + 1
    if flg & 16:
        z = raw.find(0, pos)
        if z < 0: sys.exit(1)
        pos = z + 1
    if flg & 2:
        if pos + 2 > n: sys.exit(1)
        wh = raw[pos] | (raw[pos+1] << 8)
        gh = zlib.crc32(raw[mhdr:pos]) & 0xffff
        if gh != wh: sys.exit(1)
        pos += 2
    dc = zlib.decompressobj(-15)
    try:
        chunk = dc.decompress(raw[pos:], (lim - len(out)) + 1)
    except zlib.error:
        sys.exit(1)
    if len(out) + len(chunk) > lim: sys.exit(2)
    if not dc.eof:
        if dc.unconsumed_tail: sys.exit(2)
        sys.exit(1)
    try:
        fl = dc.flush()
    except zlib.error:
        sys.exit(1)
    if len(out) + len(chunk) + len(fl) > lim: sys.exit(2)
    mdata = chunk + fl
    out.extend(mdata)
    consumed = (n - pos) - len(dc.unused_data)
    pos += consumed
    if pos + 8 > n: sys.exit(1)
    wcrc, wsz = struct.unpack("<II", raw[pos:pos+8])
    pos += 8
    if (zlib.crc32(mdata) & 0xffffffff) != wcrc or (len(mdata) & 0xffffffff) != wsz:
        sys.exit(1)
with open(sys.argv[2], "wb") as f:
    f.write(out)
' "$_gd_t1" "$_gd_t2" 2>/dev/null
          _gd_rc=$?
        elif command -v gzip >/dev/null 2>&1; then
          if ! gz_chk_hdr_sh "$_v1" "$_gd_n" 0; then
            _gd_rc=1
          else
            _gd_has_hc=0
            head -c 1 </dev/null >/dev/null 2>&1 && _gd_has_hc=1
            if [ "$_gd_has_hc" -eq 1 ]; then
              { gzip -dc < "$_gd_t1" 2>/dev/null; printf '%d\n' "$?" > "$_gd_st"; } | head -c 16777217 > "$_gd_t2" 2>/dev/null
            else
              { gzip -dc < "$_gd_t1" 2>/dev/null; printf '%d\n' "$?" > "$_gd_st"; } | dd bs=1 count=16777217 > "$_gd_t2" 2>/dev/null
            fi
            if ! IFS= read -r _gd_grc < "$_gd_st" 2>/dev/null; then _gd_grc=1; fi
            _gd_sz=$(wc -c < "$_gd_t2" 2>/dev/null || printf 0)
            str_trim_ws "$_gd_sz"; _gd_sz=$RET
            if [ "$_gd_sz" -gt 16777216 ]; then
              _gd_rc=2
            elif [ "$_gd_grc" -eq 0 ]; then
              _gd_rc=0
              # Reject trailing NULs (GNU gzip) and trailing garbage (BusyBox gzip):
              # truncating 1 byte from a valid RFC 1952 stream always breaks the 8-byte trailer.
              if [ "$_gd_n" -gt 18 ]; then
                if [ "$_gd_has_hc" -eq 1 ]; then
                  if head -c $((_gd_n - 1)) < "$_gd_t1" 2>/dev/null | gzip -dc >/dev/null 2>&1; then _gd_rc=1; fi
                else
                  if dd bs=1 count=$((_gd_n - 1)) < "$_gd_t1" 2>/dev/null | gzip -dc >/dev/null 2>&1; then _gd_rc=1; fi
                fi
              fi
              # For non-GNU gzip (e.g. BusyBox), also validate member 2+ reserved flags & FHCRC
              if [ "$_gd_rc" -eq 0 ] && [ "$_gd_n" -ge 36 ] && ! gzip -V >/dev/null 2>&1; then
                _gm_p=18; _gm_lim=$((_gd_n - 18))
                while [ "$_gm_p" -le "$_gm_lim" ]; do
                  eval "_gm_e0=\$VL_${_v1}_${_gm_p}"
                  eval "_gm_b0=\$VV_$_gm_e0"
                  if [ "$_gm_b0" -eq 31 ]; then
                    eval "_gm_e1=\$VL_${_v1}_$((_gm_p+1)); _gm_e2=\$VL_${_v1}_$((_gm_p+2))"
                    eval "_gm_b1=\$VV_$_gm_e1; _gm_b2=\$VV_$_gm_e2"
                    if [ "$_gm_b1" -eq 139 ] && [ "$_gm_b2" -eq 8 ]; then
                      _gm_hit=0
                      if [ "$_gd_has_hc" -eq 1 ]; then
                        head -c "$_gm_p" < "$_gd_t1" 2>/dev/null | gzip -dc >/dev/null 2>&1 && _gm_hit=1
                      else
                        dd bs=1 count="$_gm_p" < "$_gd_t1" 2>/dev/null | gzip -dc >/dev/null 2>&1 && _gm_hit=1
                      fi
                      if [ "$_gm_hit" -eq 1 ]; then
                        if ! gz_chk_hdr_sh "$_v1" "$_gd_n" "$_gm_p"; then
                          _gd_rc=1; break
                        fi
                      fi
                    fi
                  fi
                  _gm_p=$((_gm_p + 1))
                done
              fi
            else
              _gd_rc=1
            fi
          fi
        fi
        if [ "$_gd_rc" -eq 2 ]; then
          rm -rf -- "$_gd_dir" 2>/dev/null || /bin/rm -rf -- "$_gd_dir" 2>/dev/null || true
          rerr "gzip/decompress-bytes: output exceeds limit (16777216 bytes)"; return 1
        elif [ "$_gd_rc" -eq 0 ] && gz_read_bin_to_list_sh "$_gd_t2" 16777216; then
          _gd_res=$RET
          rm -rf -- "$_gd_dir" 2>/dev/null || /bin/rm -rf -- "$_gd_dir" 2>/dev/null || true
          RET=$_gd_res; return 0
        else
          rm -rf -- "$_gd_dir" 2>/dev/null || /bin/rm -rf -- "$_gd_dir" 2>/dev/null || true
          rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1
        fi
      fi
      rm -rf -- "$_gd_dir" 2>/dev/null || /bin/rm -rf -- "$_gd_dir" 2>/dev/null || true
      fi
    fi
    # Zero-PATH pure-sh RFC 1952 multi-member stored-block decoder fallback
    b64_read_byte_list_sh "gzip/decompress-bytes" "$_v1" "SHAB" || return 1
    _gd_pos=0; mkl; _gd_out=$RET; _gd_tot=0
    while [ "$_gd_pos" -lt "$_gd_n" ]; do
      _gd_mhdr=$_gd_pos
      if [ $((_gd_pos + 18)) -gt "$_gd_n" ]; then rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; fi
      eval "_gd_b0=\$SHAB_${_gd_pos}; _gd_b1=\$SHAB_$((_gd_pos+1)); _gd_b2=\$SHAB_$((_gd_pos+2)); _gd_flg=\$SHAB_$((_gd_pos+3))"
      if [ "$_gd_b0" -ne 31 ] || [ "$_gd_b1" -ne 139 ] || [ "$_gd_b2" -ne 8 ] || [ $((_gd_flg & 224)) -ne 0 ]; then
        rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1
      fi
      _gd_pos=$((_gd_pos + 10))
      if [ $((_gd_flg & 4)) -ne 0 ]; then
        [ $((_gd_pos + 2)) -gt "$_gd_n" ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
        eval "_gd_xl=$(( SHAB_${_gd_pos} | (SHAB_$((_gd_pos+1)) << 8) ))"
        _gd_pos=$((_gd_pos + 2 + _gd_xl))
        [ "$_gd_pos" -gt "$_gd_n" ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
      fi
      if [ $((_gd_flg & 8)) -ne 0 ]; then
        _gd_z=0
        while [ "$_gd_pos" -lt "$_gd_n" ]; do eval "_gd_b=\$SHAB_${_gd_pos}"; _gd_pos=$((_gd_pos + 1)); [ "$_gd_b" -eq 0 ] && { _gd_z=1; break; }; done
        [ "$_gd_z" -eq 0 ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
      fi
      if [ $((_gd_flg & 16)) -ne 0 ]; then
        _gd_z=0
        while [ "$_gd_pos" -lt "$_gd_n" ]; do eval "_gd_b=\$SHAB_${_gd_pos}"; _gd_pos=$((_gd_pos + 1)); [ "$_gd_b" -eq 0 ] && { _gd_z=1; break; }; done
        [ "$_gd_z" -eq 0 ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
      fi
      if [ $((_gd_flg & 2)) -ne 0 ]; then
        [ $((_gd_pos + 2)) -gt "$_gd_n" ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
        eval "_gd_whc=$(( SHAB_${_gd_pos} | (SHAB_$((_gd_pos+1)) << 8) ))"
        crc32_arr_sh $((_gd_pos - _gd_mhdr)) "$_gd_mhdr"
        if [ $((RET & 65535)) -ne "$_gd_whc" ]; then
          rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1
        fi
        _gd_pos=$((_gd_pos + 2))
      fi
      _gd_on=0
      while :; do
        [ $((_gd_pos + 5)) -gt "$_gd_n" ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
        eval "_gd_hdr=\$SHAB_${_gd_pos}"; _gd_pos=$((_gd_pos + 1))
        _gd_bfin=$((_gd_hdr & 1)); _gd_btype=$(( (_gd_hdr >> 1) & 3 ))
        if [ "$_gd_btype" -ne 0 ]; then
          rerr "gzip/decompress-bytes: compressed deflate requires gzip/python3 or native C runtime"; return 1
        fi
        eval "_gd_bl=$(( SHAB_${_gd_pos} | (SHAB_$((_gd_pos+1)) << 8) ))"
        eval "_gd_nbl=$(( SHAB_$((_gd_pos+2)) | (SHAB_$((_gd_pos+3)) << 8) ))"
        _gd_pos=$((_gd_pos + 4))
        if [ $((_gd_bl ^ _gd_nbl)) -ne 65535 ] || [ $((_gd_pos + _gd_bl)) -gt $((_gd_n - 8)) ]; then
          rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1
        fi
        if [ $((_gd_tot + _gd_bl)) -gt 16777216 ]; then
          rerr "gzip/decompress-bytes: output exceeds limit (16777216 bytes)"; return 1
        fi
        _gd_k=0
        while [ "$_gd_k" -lt "$_gd_bl" ]; do
          eval "_gd_b=\$SHAB_$((_gd_pos + _gd_k))"
          eval "GZO_${_gd_on}=\$_gd_b"
          lpushi "$_gd_out" "$_gd_b"
          _gd_on=$((_gd_on + 1)); _gd_tot=$((_gd_tot + 1)); _gd_k=$((_gd_k + 1))
        done
        _gd_pos=$((_gd_pos + _gd_bl))
        [ "$_gd_bfin" -eq 1 ] && break
      done
      [ $((_gd_pos + 8)) -gt "$_gd_n" ] && { rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1; }
      eval "_gd_wcrc=$(( SHAB_${_gd_pos} | (SHAB_$((_gd_pos+1)) << 8) | (SHAB_$((_gd_pos+2)) << 16) | (SHAB_$((_gd_pos+3)) << 24) ))"
      eval "_gd_wsz=$(( SHAB_$((_gd_pos+4)) | (SHAB_$((_gd_pos+5)) << 8) | (SHAB_$((_gd_pos+6)) << 16) | (SHAB_$((_gd_pos+7)) << 24) ))"
      _gd_pos=$((_gd_pos + 8))
      # Compute member CRC-32 directly over GZO_0.._gd_on-1 without clobbering SHAB_ for subsequent members
      _gd_mc=4294967295; _gd_k=0
      while [ "$_gd_k" -lt "$_gd_on" ]; do
        eval "_gd_mb=\$GZO_${_gd_k}"
        _gd_mc=$((_gd_mc ^ _gd_mb))
        _gd_j=0
        while [ "$_gd_j" -lt 8 ]; do
          if [ $((_gd_mc & 1)) -ne 0 ]; then _gd_mc=$(( (_gd_mc >> 1) ^ 3988292384 )); else _gd_mc=$((_gd_mc >> 1)); fi
          _gd_j=$((_gd_j + 1))
        done
        _gd_k=$((_gd_k + 1))
      done
      _gd_mc=$((_gd_mc ^ 4294967295))
      if [ "$_gd_mc" -ne "$_gd_wcrc" ] || [ $((_gd_on & 4294967295)) -ne "$_gd_wsz" ]; then
        rerr "gzip/decompress-bytes: invalid or corrupted gzip stream"; return 1
      fi
    done
    RET=$_gd_out; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
