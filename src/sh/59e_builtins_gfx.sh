# @doc-module 2D Pixel Framebuffer, Font & Cross-Platform Windowing
# @doc-desc Pure-core RGBA software framebuffer pool, CSS/int/named color parser with alpha blending, 2D primitives (pixel, rect, Bresenham line, midpoint circle/ellipse, scanline polygon, scaled blit), built-in 8x8 ASCII bitmap font, BMP/PPM/24-bit ANSI encoders, and cross-platform live windowing & input (Wayland, X11, Cocoa, Win32, Web, TTY, Headless).
# @doc-c-peer src/c/29n_builtins_gfx.c

# @doc-group Pure-Core 2D Pixel Framebuffer, Font & Rasterizer
# @doc-note Zero-dependency RGBA software framebuffer pool with alpha blending, CSS/int/named colors, 2D raster primitives, crisp 8x8 ASCII bitmap font, and BMP/PPM/24-bit ANSI half-block encoders (core; 100% sh==C bit-exact parity).
# @doc-fns gfx/backends gfx/fb gfx/fb-free gfx/clear gfx/pixel gfx/get-pixel gfx/rect gfx/line gfx/circle gfx/ellipse gfx/poly gfx/text gfx/text-size gfx/blit gfx/blit-indexed gfx/blit-rgb gfx/to-bmp gfx/to-ppm gfx/to-ansi
# @doc-example (let ((fb (gfx/fb 16 8 "#000"))) (gfx/rect fb 2 2 4 4 "#ff0000") (gfx/get-pixel fb 3 3))

# @doc-group Cross-Platform Live Windows & Input
# @doc-note Zero-library native windowing and normalized mouse/keyboard/resize/close event loop across Wayland (wl_shm + xdg_shell), X11 (+ .Xauthority), macOS Cocoa (dlopen + objc_msgSend), Windows Win32/.NET, localhost Web canvas, 24-bit ANSI TTY + SGR mouse, Browser Studio canvas, and headless testing (gui).
# @doc-fns gfx/open gfx/present gfx/poll-event gfx/push-event gfx/set-title gfx/close gfx/loop
# @doc-example (let ((w (gfx/open 32 16 (map "backend" "headless"))) (fb (gfx/fb 32 16 "#112233"))) (gfx/present w fb) (gfx/close w))

# ---- Pure-Core 2D Software Framebuffer & Window State (sh) -----------------
GFX_NEXT_FB_SH=1
GFX_NEXT_WIN_SH=1
GFX_FONT_READY_SH=0

gfx_init_font_sh() {
  [ "$GFX_FONT_READY_SH" -eq 1 ] && return 0
  GFX_FONT_READY_SH=1
  GFX_F_32="0 0 0 0 0 0 0 0";        GFX_F_33="24 60 60 24 24 0 24 0"
  GFX_F_34="102 102 36 0 0 0 0 0";   GFX_F_35="54 54 127 54 127 54 54 0"
  GFX_F_36="12 62 3 30 48 31 12 0";  GFX_F_37="0 99 51 24 12 102 99 0"
  GFX_F_38="28 54 28 110 59 51 110 0"; GFX_F_39="24 24 12 0 0 0 0 0"
  GFX_F_40="24 12 6 6 6 12 24 0";    GFX_F_41="6 12 24 24 24 12 6 0"
  GFX_F_42="0 102 60 255 60 102 0 0"; GFX_F_43="0 24 24 126 24 24 0 0"
  GFX_F_44="0 0 0 0 0 24 24 12";     GFX_F_45="0 0 0 126 0 0 0 0"
  GFX_F_46="0 0 0 0 0 24 24 0";      GFX_F_47="96 48 24 12 6 3 1 0"
  GFX_F_48="62 99 115 123 111 103 62 0"; GFX_F_49="12 14 12 12 12 12 63 0"
  GFX_F_50="30 51 48 28 6 51 63 0";  GFX_F_51="30 51 48 28 48 51 30 0"
  GFX_F_52="56 60 54 51 127 48 120 0"; GFX_F_53="63 3 31 48 48 51 30 0"
  GFX_F_54="28 6 3 31 51 51 30 0";   GFX_F_55="63 51 48 24 12 12 12 0"
  GFX_F_56="30 51 51 30 51 51 30 0"; GFX_F_57="30 51 51 62 48 24 14 0"
  GFX_F_58="0 24 24 0 0 24 24 0";    GFX_F_59="0 24 24 0 0 24 24 12"
  GFX_F_60="24 12 6 3 6 12 24 0";    GFX_F_61="0 0 126 0 0 126 0 0"
  GFX_F_62="6 12 24 48 24 12 6 0";   GFX_F_63="30 51 48 24 12 0 12 0"
  GFX_F_64="62 99 123 123 123 3 30 0"; GFX_F_65="12 30 51 51 63 51 51 0"
  GFX_F_66="63 102 102 62 102 102 63 0"; GFX_F_67="60 102 3 3 3 102 60 0"
  GFX_F_68="31 54 102 102 102 54 31 0"; GFX_F_69="127 70 22 30 22 70 127 0"
  GFX_F_70="127 70 22 30 22 6 15 0"; GFX_F_71="60 102 3 3 115 102 124 0"
  GFX_F_72="51 51 51 63 51 51 51 0"; GFX_F_73="30 12 12 12 12 12 30 0"
  GFX_F_74="120 48 48 48 51 51 30 0"; GFX_F_75="103 102 54 30 54 102 103 0"
  GFX_F_76="15 6 6 6 70 102 127 0";  GFX_F_77="99 119 127 127 107 99 99 0"
  GFX_F_78="99 103 111 123 115 99 99 0"; GFX_F_79="28 54 99 99 99 54 28 0"
  GFX_F_80="63 102 102 62 6 6 15 0"; GFX_F_81="30 51 51 51 59 30 56 0"
  GFX_F_82="63 102 102 62 54 102 103 0"; GFX_F_83="30 51 7 14 56 51 30 0"
  GFX_F_84="63 45 12 12 12 12 30 0"; GFX_F_85="51 51 51 51 51 51 63 0"
  GFX_F_86="51 51 51 51 51 30 12 0"; GFX_F_87="99 99 99 107 127 119 99 0"
  GFX_F_88="99 99 54 28 28 54 99 0"; GFX_F_89="51 51 51 30 12 12 30 0"
  GFX_F_90="127 99 49 24 76 102 127 0"; GFX_F_91="30 6 6 6 6 6 30 0"
  GFX_F_92="3 6 12 24 48 96 64 0";   GFX_F_93="30 24 24 24 24 24 30 0"
  GFX_F_94="8 28 54 99 0 0 0 0";     GFX_F_95="0 0 0 0 0 0 0 255"
  GFX_F_96="12 12 24 0 0 0 0 0";     GFX_F_97="0 0 30 48 62 51 110 0"
  GFX_F_98="7 6 6 62 102 102 59 0";  GFX_F_99="0 0 30 51 3 51 30 0"
  GFX_F_100="56 48 48 62 51 51 110 0"; GFX_F_101="0 0 30 51 63 3 30 0"
  GFX_F_102="28 54 6 15 6 6 15 0";   GFX_F_103="0 0 110 51 51 62 48 31"
  GFX_F_104="7 6 54 110 102 102 103 0"; GFX_F_105="12 0 14 12 12 12 30 0"
  GFX_F_106="48 0 48 48 48 51 51 30"; GFX_F_107="7 6 102 54 30 54 103 0"
  GFX_F_108="14 12 12 12 12 12 30 0"; GFX_F_109="0 0 51 127 127 107 99 0"
  GFX_F_110="0 0 31 51 51 51 51 0";  GFX_F_111="0 0 30 51 51 51 30 0"
  GFX_F_112="0 0 59 102 102 62 6 15"; GFX_F_113="0 0 110 51 51 62 48 120"
  GFX_F_114="0 0 59 110 102 6 15 0"; GFX_F_115="0 0 62 3 30 48 31 0"
  GFX_F_116="8 12 62 12 12 44 24 0"; GFX_F_117="0 0 51 51 51 51 110 0"
  GFX_F_118="0 0 51 51 51 30 12 0";  GFX_F_119="0 0 99 107 127 127 54 0"
  GFX_F_120="0 0 99 54 28 54 99 0";  GFX_F_121="0 0 51 51 51 62 48 31"
  GFX_F_122="0 0 63 25 12 38 63 0";  GFX_F_123="56 12 12 7 12 12 56 0"
  GFX_F_124="24 24 24 0 24 24 24 0"; GFX_F_125="7 12 12 56 12 12 7 0"
  GFX_F_126="110 59 0 0 0 0 0 0"
  GFX_F5_32="0 0 0 0 0 0 0 0"; GFX_F5_33="4 4 4 4 4 0 4 0"
  GFX_F5_34="10 10 0 0 0 0 0 0"; GFX_F5_35="10 31 10 10 31 10 0 0"
  GFX_F5_36="4 30 5 14 20 15 4 0"; GFX_F5_37="19 11 4 2 25 24 0 0"
  GFX_F5_38="6 9 6 21 9 9 14 0"; GFX_F5_39="4 4 2 0 0 0 0 0"
  GFX_F5_40="8 4 2 2 2 4 8 0"; GFX_F5_41="2 4 8 8 8 4 2 0"
  GFX_F5_42="0 10 14 31 14 10 0 0"; GFX_F5_43="0 4 4 31 4 4 0 0"
  GFX_F5_44="0 0 0 0 0 4 4 2"; GFX_F5_45="0 0 0 15 0 0 0 0"
  GFX_F5_46="0 0 0 0 0 4 4 0"; GFX_F5_47="16 8 8 4 2 2 1 0"
  GFX_F5_48="14 25 21 21 19 17 14 0"; GFX_F5_49="4 6 4 4 4 4 14 0"
  GFX_F5_50="14 17 16 12 2 1 31 0"; GFX_F5_51="14 17 16 12 16 17 14 0"
  GFX_F5_52="8 12 10 9 31 8 8 0"; GFX_F5_53="31 1 15 16 16 17 14 0"
  GFX_F5_54="14 1 15 17 17 17 14 0"; GFX_F5_55="31 16 8 4 2 2 2 0"
  GFX_F5_56="14 17 17 14 17 17 14 0"; GFX_F5_57="14 17 17 30 16 8 14 0"
  GFX_F5_58="0 4 4 0 4 4 0 0"; GFX_F5_59="0 4 4 0 4 4 2 0"
  GFX_F5_60="8 4 2 1 2 4 8 0"; GFX_F5_61="0 0 31 0 31 0 0 0"
  GFX_F5_62="2 4 8 16 8 4 2 0"; GFX_F5_63="14 17 16 12 4 0 4 0"
  GFX_F5_64="14 17 29 21 29 1 14 0"; GFX_F5_65="14 17 17 31 17 17 17 0"
  GFX_F5_66="15 17 17 15 17 17 15 0"; GFX_F5_67="14 17 1 1 1 17 14 0"
  GFX_F5_68="7 9 17 17 17 9 7 0"; GFX_F5_69="31 1 1 15 1 1 31 0"
  GFX_F5_70="31 1 1 15 1 1 1 0"; GFX_F5_71="14 17 1 29 17 17 14 0"
  GFX_F5_72="17 17 17 31 17 17 17 0"; GFX_F5_73="14 4 4 4 4 4 14 0"
  GFX_F5_74="28 8 8 8 9 9 6 0"; GFX_F5_75="17 9 5 3 5 9 17 0"
  GFX_F5_76="1 1 1 1 1 1 31 0"; GFX_F5_77="17 27 21 21 17 17 17 0"
  GFX_F5_78="17 19 21 25 17 17 17 0"; GFX_F5_79="14 17 17 17 17 17 14 0"
  GFX_F5_80="15 17 17 15 1 1 1 0"; GFX_F5_81="14 17 17 17 21 9 14 16"
  GFX_F5_82="15 17 17 15 5 9 17 0"; GFX_F5_83="14 17 1 14 16 17 14 0"
  GFX_F5_84="31 4 4 4 4 4 4 0"; GFX_F5_85="17 17 17 17 17 17 14 0"
  GFX_F5_86="17 17 17 17 17 10 4 0"; GFX_F5_87="17 17 17 21 21 27 17 0"
  GFX_F5_88="17 17 10 4 10 17 17 0"; GFX_F5_89="17 17 10 4 4 4 4 0"
  GFX_F5_90="31 16 8 4 2 1 31 0"; GFX_F5_91="14 2 2 2 2 2 14 0"
  GFX_F5_92="1 2 2 4 8 8 16 0"; GFX_F5_93="14 8 8 8 8 8 14 0"
  GFX_F5_94="4 10 17 0 0 0 0 0"; GFX_F5_95="0 0 0 0 0 0 31 0"
  GFX_F5_96="2 4 0 0 0 0 0 0"; GFX_F5_97="0 0 14 16 30 17 30 0"
  GFX_F5_98="1 1 15 17 17 17 15 0"; GFX_F5_99="0 0 14 1 1 17 14 0"
  GFX_F5_100="16 16 30 17 17 17 30 0"; GFX_F5_101="0 0 14 17 31 1 14 0"
  GFX_F5_102="12 2 15 2 2 2 2 0"; GFX_F5_103="0 0 30 17 17 30 16 14"
  GFX_F5_104="1 1 15 17 17 17 17 0"; GFX_F5_105="4 0 4 4 4 4 4 0"
  GFX_F5_106="8 0 8 8 8 9 9 6"; GFX_F5_107="1 1 9 5 3 5 9 0"
  GFX_F5_108="4 4 4 4 4 4 12 0"; GFX_F5_109="0 0 11 21 21 21 17 0"
  GFX_F5_110="0 0 15 17 17 17 17 0"; GFX_F5_111="0 0 14 17 17 17 14 0"
  GFX_F5_112="0 0 15 17 17 15 1 1"; GFX_F5_113="0 0 30 17 17 30 16 16"
  GFX_F5_114="0 0 13 19 1 1 1 0"; GFX_F5_115="0 0 30 1 14 16 15 0"
  GFX_F5_116="2 2 15 2 2 18 12 0"; GFX_F5_117="0 0 17 17 17 17 30 0"
  GFX_F5_118="0 0 17 17 17 10 4 0"; GFX_F5_119="0 0 17 21 21 21 10 0"
  GFX_F5_120="0 0 17 10 4 10 17 0"; GFX_F5_121="0 0 17 17 17 30 16 14"
  GFX_F5_122="0 0 31 8 4 2 31 0"; GFX_F5_123="12 2 2 1 2 2 12 0"
  GFX_F5_124="4 4 4 4 4 4 4 0"; GFX_F5_125="6 8 8 16 8 8 6 0"
  GFX_F5_126="2 21 8 0 0 0 0 0"
}

gfx_hex_nib_sh() {
  case $1 in
  0) RET=0 ;; 1) RET=1 ;; 2) RET=2 ;; 3) RET=3 ;; 4) RET=4 ;;
  5) RET=5 ;; 6) RET=6 ;; 7) RET=7 ;; 8) RET=8 ;; 9) RET=9 ;;
  a|A) RET=10 ;; b|B) RET=11 ;; c|C) RET=12 ;; d|D) RET=13 ;; e|E) RET=14 ;; f|F) RET=15 ;;
  *) return 1 ;;
  esac
  return 0
}

gfx_parse_color_sh() {
  # gfx_parse_color_sh <vid> -> RET=u32 packed 0xRRGGBBAA
  _gc_v=$1
  vtype _gc_t "$_gc_v"
  if [ "$_gc_t" = "I" ]; then
    vget _gc_iv "$_gc_v"
    if [ "$_gc_iv" -ge 0 ] && [ "$_gc_iv" -le 16777215 ]; then
      RET=$(( _gc_iv * 256 + 255 ))
    else
      RET=$(( _gc_iv & 4294967295 ))
    fi
    return 0
  fi
  if [ "$_gc_t" = "S" ]; then
    vget _gc_s "$_gc_v"
    case $_gc_s in
    \#*)
      _gc_h=${_gc_s#\#}
      _gc_hn=${#_gc_h}
      if [ "$_gc_hn" -eq 3 ] || [ "$_gc_hn" -eq 4 ]; then
        _gc_r1=${_gc_h#?}; _gc_c0=${_gc_h%"$_gc_r1"}
        _gc_r2=${_gc_r1#?}; _gc_c1=${_gc_r1%"$_gc_r2"}
        _gc_r3=${_gc_r2#?}; _gc_c2=${_gc_r2%"$_gc_r3"}
        gfx_hex_nib_sh "$_gc_c0" || return 1; _gc_rv=$((RET * 17))
        gfx_hex_nib_sh "$_gc_c1" || return 1; _gc_gv=$((RET * 17))
        gfx_hex_nib_sh "$_gc_c2" || return 1; _gc_bv=$((RET * 17))
        if [ "$_gc_hn" -eq 4 ]; then
          gfx_hex_nib_sh "$_gc_r3" || return 1; _gc_av=$((RET * 17))
        else
          _gc_av=255
        fi
        RET=$(( _gc_rv * 16777216 + _gc_gv * 65536 + _gc_bv * 256 + _gc_av ))
        return 0
      elif [ "$_gc_hn" -eq 6 ] || [ "$_gc_hn" -eq 8 ]; then
        _gc_acc=0; _gc_rem=$_gc_h
        while [ -n "$_gc_rem" ]; do
          _gc_rr=${_gc_rem#?}; _gc_ch=${_gc_rem%"$_gc_rr"}; _gc_rem=$_gc_rr
          gfx_hex_nib_sh "$_gc_ch" || return 1
          _gc_acc=$(( _gc_acc * 16 + RET ))
        done
        if [ "$_gc_hn" -eq 6 ]; then RET=$(( _gc_acc * 256 + 255 ))
        else RET=$_gc_acc; fi
        return 0
      fi
      return 1
      ;;
    *)
      _gc_lo=$(printf '%s' "$_gc_s" | tr 'ABCDEFGHIJKLMNOPQRSTUVWXYZ' 'abcdefghijklmnopqrstuvwxyz')
      case $_gc_lo in
      transparent|none) RET=0 ;;
      black)   RET=255 ;;
      white)   RET=4294967295 ;;
      red)     RET=4278190335 ;;
      green)   RET=8388863 ;;
      lime)    RET=16711935 ;;
      blue)    RET=65535 ;;
      yellow)  RET=4294902015 ;;
      cyan)    RET=16777215 ;;
      magenta) RET=4278255615 ;;
      gray|grey) RET=2155905279 ;;
      silver)  RET=3233857791 ;;
      tkgray|tk-gray) RET=3654932991 ;;
      navy)    RET=33023 ;;
      orange)  RET=4289003775 ;;
      purple)  RET=2147516671 ;;
      *) return 1 ;;
      esac
      return 0
      ;;
    esac
  fi
  return 1
}

gfx_get_fb_sh() {
  # gfx_get_fb_sh <fn_name> <vid> -> sets GFX_FID, GFX_FW, GFX_FH
  _gfb_fn=$1; _gfb_v=$2
  vtype _gfb_t "$_gfb_v"
  if [ "$_gfb_t" != "M" ]; then rerr "${_gfb_fn}: expected framebuffer handle map"; return 1; fi
  if ! mget "$_gfb_v" "id"; then rerr "${_gfb_fn}: invalid framebuffer handle"; return 1; fi; _gfb_idv=$RET
  vtype _gfb_it "$_gfb_idv"
  if [ "$_gfb_it" != "I" ]; then rerr "${_gfb_fn}: invalid framebuffer handle"; return 1; fi
  vget GFX_FID "$_gfb_idv"
  eval "_gfb_u=\${GFX_FB_U_${GFX_FID}:-0}"
  if [ "$_gfb_u" -ne 1 ]; then rerr "${_gfb_fn}: framebuffer #${GFX_FID} not found or freed"; return 1; fi
  eval "GFX_FW=\$GFX_FB_W_${GFX_FID}; GFX_FH=\$GFX_FB_H_${GFX_FID}"
  return 0
}

gfx_put_px_sh() {
  # gfx_put_px_sh <fid> <fw> <fh> <x> <y> <col>
  _gp_id=$1; _gp_w=$2; _gp_h=$3; _gp_x=$4; _gp_y=$5; _gp_c=$6
  if [ "$_gp_x" -lt 0 ] || [ "$_gp_y" -lt 0 ] || [ "$_gp_x" -ge "$_gp_w" ] || [ "$_gp_y" -ge "$_gp_h" ]; then return 0; fi
  _gp_sa=$(( _gp_c % 256 ))
  [ "$_gp_sa" -eq 0 ] && return 0
  _gp_idx=$(( _gp_y * _gp_w + _gp_x ))
  if [ "$_gp_sa" -eq 255 ]; then
    eval "GFX_P_${_gp_id}_${_gp_idx}=$_gp_c"
    return 0
  fi
  eval "_gp_dst=\$GFX_P_${_gp_id}_${_gp_idx}"
  _gp_ia=$(( 255 - _gp_sa ))
  _gp_sr=$(( (_gp_c / 16777216) % 256 )); _gp_sg=$(( (_gp_c / 65536) % 256 )); _gp_sb=$(( (_gp_c / 256) % 256 ))
  _gp_dr=$(( (_gp_dst / 16777216) % 256 )); _gp_dg=$(( (_gp_dst / 65536) % 256 )); _gp_db=$(( (_gp_dst / 256) % 256 )); _gp_da=$(( _gp_dst % 256 ))
  _gp_rr=$(( (_gp_sr * _gp_sa + _gp_dr * _gp_ia) / 255 ))
  _gp_rg=$(( (_gp_sg * _gp_sa + _gp_dg * _gp_ia) / 255 ))
  _gp_rb=$(( (_gp_sb * _gp_sa + _gp_db * _gp_ia) / 255 ))
  _gp_ra=$(( _gp_sa + (_gp_da * _gp_ia) / 255 ))
  [ "$_gp_ra" -gt 255 ] && _gp_ra=255
  _gp_out=$(( _gp_rr * 16777216 + _gp_rg * 65536 + _gp_rb * 256 + _gp_ra ))
  eval "GFX_P_${_gp_id}_${_gp_idx}=$_gp_out"
}

gfx_fill_rect_sh() {
  # gfx_fill_rect_sh <fid> <fw> <fh> <x> <y> <rw> <rh> <col>
  _gr_id=$1; _gr_fw=$2; _gr_fh=$3; _gr_x=$4; _gr_y=$5; _gr_w=$6; _gr_h=$7; _gr_c=$8
  if [ "$_gr_w" -le 0 ] || [ "$_gr_h" -le 0 ]; then return 0; fi
  _gr_x0=$_gr_x; [ "$_gr_x0" -lt 0 ] && _gr_x0=0
  _gr_y0=$_gr_y; [ "$_gr_y0" -lt 0 ] && _gr_y0=0
  _gr_x1=$(( _gr_x + _gr_w )); [ "$_gr_x1" -gt "$_gr_fw" ] && _gr_x1=$_gr_fw
  _gr_y1=$(( _gr_y + _gr_h )); [ "$_gr_y1" -gt "$_gr_fh" ] && _gr_y1=$_gr_fh
  if [ "$_gr_x0" -ge "$_gr_x1" ] || [ "$_gr_y0" -ge "$_gr_y1" ]; then return 0; fi
  _gr_sa=$(( _gr_c % 256 ))
  _gr_ry=$_gr_y0
  while [ "$_gr_ry" -lt "$_gr_y1" ]; do
    _gr_rx=$_gr_x0
    if [ "$_gr_sa" -eq 255 ]; then
      _gr_base=$(( _gr_ry * _gr_fw ))
      while [ "$_gr_rx" -lt "$_gr_x1" ]; do
        eval "GFX_P_${_gr_id}_$(( _gr_base + _gr_rx ))=$_gr_c"
        _gr_rx=$(( _gr_rx + 1 ))
      done
    else
      while [ "$_gr_rx" -lt "$_gr_x1" ]; do
        gfx_put_px_sh "$_gr_id" "$_gr_fw" "$_gr_fh" "$_gr_rx" "$_gr_ry" "$_gr_c"
        _gr_rx=$(( _gr_rx + 1 ))
      done
    fi
    _gr_ry=$(( _gr_ry + 1 ))
  done
}

gfx_draw_line_sh() {
  _gl_id=$1; _gl_fw=$2; _gl_fh=$3; _gl_x0=$4; _gl_y0=$5; _gl_x1=$6; _gl_y1=$7; _gl_c=$8; _gl_th=$9
  [ "$_gl_th" -lt 1 ] && _gl_th=1
  _gl_dx=$(( _gl_x1 - _gl_x0 )); [ "$_gl_dx" -lt 0 ] && _gl_dx=$(( -_gl_dx ))
  _gl_dy=$(( _gl_y1 - _gl_y0 )); [ "$_gl_dy" -lt 0 ] && _gl_dy=$(( -_gl_dy ))
  if [ "$_gl_x0" -lt "$_gl_x1" ]; then _gl_sx=1; else _gl_sx=-1; fi
  if [ "$_gl_y0" -lt "$_gl_y1" ]; then _gl_sy=1; else _gl_sy=-1; fi
  _gl_err=$(( _gl_dx - _gl_dy ))
  _gl_half=$(( _gl_th / 2 ))
  while :; do
    if [ "$_gl_th" -eq 1 ]; then
      gfx_put_px_sh "$_gl_id" "$_gl_fw" "$_gl_fh" "$_gl_x0" "$_gl_y0" "$_gl_c"
    else
      gfx_fill_rect_sh "$_gl_id" "$_gl_fw" "$_gl_fh" $(( _gl_x0 - _gl_half )) $(( _gl_y0 - _gl_half )) "$_gl_th" "$_gl_th" "$_gl_c"
    fi
    if [ "$_gl_x0" -eq "$_gl_x1" ] && [ "$_gl_y0" -eq "$_gl_y1" ]; then break; fi
    _gl_e2=$(( _gl_err * 2 ))
    if [ "$_gl_e2" -gt $(( -_gl_dy )) ]; then _gl_err=$(( _gl_err - _gl_dy )); _gl_x0=$(( _gl_x0 + _gl_sx )); fi
    if [ "$_gl_e2" -lt "$_gl_dx" ]; then _gl_err=$(( _gl_err + _gl_dx )); _gl_y0=$(( _gl_y0 + _gl_sy )); fi
  done
}

gfx_encode_ansi_sh() {
  # gfx_encode_ansi_sh <fid> <fw> <fh> <max_w> <max_h> -> RET=ansi str
  _ga_id=$1; _ga_fw=$2; _ga_fh=$3; _ga_mw=$4; _ga_mh=$5
  _ga_tw=$_ga_fw; _ga_th=$_ga_fh
  if [ "$_ga_mw" -gt 0 ] && [ "$_ga_tw" -gt "$_ga_mw" ]; then _ga_tw=$_ga_mw; fi
  if [ "$_ga_mh" -gt 0 ] && [ "$_ga_th" -gt $(( _ga_mh * 2 )) ]; then _ga_th=$(( _ga_mh * 2 )); fi
  [ "$_ga_tw" -lt 1 ] && _ga_tw=1
  [ "$_ga_th" -lt 1 ] && _ga_th=1
  _ga_esc=$(printf '\033')
  _ga_blk=$(printf '\342\226\200')
  _ga_nl=$(printf '\nX'); _ga_nl=${_ga_nl%X}
  _ga_out=""
  _ga_y=0
  while [ "$_ga_y" -lt "$_ga_th" ]; do
    _ga_sy0=$(( (_ga_y * _ga_fh) / _ga_th ))
    [ "$_ga_sy0" -ge "$_ga_fh" ] && _ga_sy0=$(( _ga_fh - 1 ))
    if [ $(( _ga_y + 1 )) -lt "$_ga_th" ]; then
      _ga_sy1=$(( ((_ga_y + 1) * _ga_fh) / _ga_th ))
      [ "$_ga_sy1" -ge "$_ga_fh" ] && _ga_sy1=$(( _ga_fh - 1 ))
    else
      _ga_sy1=-1
    fi
    _ga_have=0; _ga_lt=0; _ga_lb=0
    _ga_x=0
    while [ "$_ga_x" -lt "$_ga_tw" ]; do
      _ga_sx=$(( (_ga_x * _ga_fw) / _ga_tw ))
      [ "$_ga_sx" -ge "$_ga_fw" ] && _ga_sx=$(( _ga_fw - 1 ))
      eval "_ga_pt=\$GFX_P_${_ga_id}_$(( _ga_sy0 * _ga_fw + _ga_sx ))"
      _ga_ct=$(( (_ga_pt / 256) * 256 ))
      if [ "$_ga_sy1" -ge 0 ]; then
        eval "_ga_pb=\$GFX_P_${_ga_id}_$(( _ga_sy1 * _ga_fw + _ga_sx ))"
        _ga_cb=$(( (_ga_pb / 256) * 256 ))
      else
        _ga_cb=0
      fi
      if [ "$_ga_have" -eq 0 ] || [ "$_ga_ct" -ne "$_ga_lt" ] || [ "$_ga_cb" -ne "$_ga_lb" ]; then
        _ga_tr=$(( (_ga_ct / 16777216) % 256 )); _ga_tg=$(( (_ga_ct / 65536) % 256 )); _ga_tb=$(( (_ga_ct / 256) % 256 ))
        if [ "$_ga_sy1" -ge 0 ]; then
          _ga_br=$(( (_ga_cb / 16777216) % 256 )); _ga_bg=$(( (_ga_cb / 65536) % 256 )); _ga_bb=$(( (_ga_cb / 256) % 256 ))
          _ga_out="${_ga_out}${_ga_esc}[38;2;${_ga_tr};${_ga_tg};${_ga_tb};48;2;${_ga_br};${_ga_bg};${_ga_bb}m"
        else
          _ga_out="${_ga_out}${_ga_esc}[38;2;${_ga_tr};${_ga_tg};${_ga_tb};49m"
        fi
        _ga_lt=$_ga_ct; _ga_lb=$_ga_cb; _ga_have=1
      fi
      _ga_out="${_ga_out}${_ga_blk}"
      _ga_x=$(( _ga_x + 1 ))
    done
    _ga_out="${_ga_out}${_ga_esc}[0m"
    [ $(( _ga_y + 2 )) -lt "$_ga_th" ] && _ga_out="${_ga_out}${_ga_nl}"
    _ga_y=$(( _ga_y + 2 ))
  done
  RET=$_ga_out
}

gfx_get_win_sh() {
  _gwn_fn=$1; _gwn_v=$2
  vtype _gwn_t "$_gwn_v"
  if [ "$_gwn_t" != "M" ]; then rerr "${_gwn_fn}: expected window handle map"; return 1; fi
  if ! mget "$_gwn_v" "id"; then rerr "${_gwn_fn}: invalid window handle"; return 1; fi; _gwn_idv=$RET
  vtype _gwn_it "$_gwn_idv"
  if [ "$_gwn_it" != "I" ]; then rerr "${_gwn_fn}: invalid window handle"; return 1; fi
  vget GFX_WID "$_gwn_idv"
  eval "_gwn_u=\${GFX_W_U_${GFX_WID}:-0}"
  if [ "$_gwn_u" -ne 1 ]; then rerr "${_gwn_fn}: window #${GFX_WID} not found or closed"; return 1; fi
  eval "GFX_WBK=\$GFX_W_BK_${GFX_WID}; GFX_WW=\$GFX_W_W_${GFX_WID}; GFX_WH=\$GFX_W_H_${GFX_WID}"
  return 0
}

gfx_norm_event_sh() {
  # Validate & normalize event map <vid> -> RET=normalized map vid
  _ge_m=$1
  vtype _ge_t "$_ge_m"
  [ "$_ge_t" != "M" ] && return 1
  if ! mget "$_ge_m" "type"; then return 1; fi; _ge_tv=$RET
  vtype _ge_tt "$_ge_tv"; [ "$_ge_tt" != "S" ] && return 1
  vget _ge_ts "$_ge_tv"
  mkm; _ge_o=$RET
  case $_ge_ts in
  mouse)
    mputs "$_ge_o" "type" "mouse"
    _ge_ac="move"
    if mget "$_ge_m" "action"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "S" ] && vget _ge_ac "$_ge_v"; fi
    mputs "$_ge_o" "action" "$_ge_ac"
    _ge_btn=0; _ge_btns=0; _ge_x=0; _ge_y=0; _ge_ct=0; _ge_al=0; _ge_sh=0
    if mget "$_ge_m" "button"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_btn "$_ge_v"; fi
    if mget "$_ge_m" "buttons"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_btns "$_ge_v"; fi
    if mget "$_ge_m" "x"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_x "$_ge_v"; fi
    if mget "$_ge_m" "y"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_y "$_ge_v"; fi
    if mget "$_ge_m" "ctrl"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_ct=1; fi
    if mget "$_ge_m" "alt"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_al=1; fi
    if mget "$_ge_m" "shift"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_sh=1; fi
    mputi "$_ge_o" "button" "$_ge_btn"; mputi "$_ge_o" "buttons" "$_ge_btns"
    mputi "$_ge_o" "x" "$_ge_x"; mputi "$_ge_o" "y" "$_ge_y"
    mk_bool "$_ge_ct"; mput "$_ge_o" "ctrl" "$RET"
    mk_bool "$_ge_al"; mput "$_ge_o" "alt" "$RET"
    mk_bool "$_ge_sh"; mput "$_ge_o" "shift" "$RET"
    ;;
  key)
    mputs "$_ge_o" "type" "key"
    _ge_ac="down"; _ge_k=""; _ge_tx=""; _ge_cd=0; _ge_ct=0; _ge_al=0; _ge_sh=0
    if mget "$_ge_m" "action"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "S" ] && vget _ge_ac "$_ge_v"; fi
    if mget "$_ge_m" "key"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "S" ] && vget _ge_k "$_ge_v"; fi
    if mget "$_ge_m" "text"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "S" ] && vget _ge_tx "$_ge_v"; fi
    if [ -z "$_ge_tx" ] && [ "${#_ge_k}" -eq 1 ]; then _ge_tx=$_ge_k; fi
    if mget "$_ge_m" "code"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_cd "$_ge_v"; fi
    if [ "$_ge_cd" -eq 0 ] && [ "${#_ge_tx}" -eq 1 ]; then _ge_cd=$(LC_ALL=C printf '%d' "'$_ge_tx"); fi
    if mget "$_ge_m" "ctrl"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_ct=1; fi
    if mget "$_ge_m" "alt"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_al=1; fi
    if mget "$_ge_m" "shift"; then _ge_v=$RET; is_truthy "$_ge_v" && _ge_sh=1; fi
    mputs "$_ge_o" "action" "$_ge_ac"; mputs "$_ge_o" "key" "$_ge_k"; mputs "$_ge_o" "text" "$_ge_tx"
    mputi "$_ge_o" "code" "$_ge_cd"
    mk_bool "$_ge_ct"; mput "$_ge_o" "ctrl" "$RET"
    mk_bool "$_ge_al"; mput "$_ge_o" "alt" "$RET"
    mk_bool "$_ge_sh"; mput "$_ge_o" "shift" "$RET"
    ;;
  resize)
    mputs "$_ge_o" "type" "resize"
    _ge_w=0; _ge_h=0
    if mget "$_ge_m" "w"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_w "$_ge_v"; fi
    if mget "$_ge_m" "h"; then _ge_v=$RET; vtype _ge_vt "$_ge_v"; [ "$_ge_vt" = "I" ] && vget _ge_h "$_ge_v"; fi
    mputi "$_ge_o" "w" "$_ge_w"; mputi "$_ge_o" "h" "$_ge_h"
    ;;
  close)
    mputs "$_ge_o" "type" "close"
    ;;
  *) return 1 ;;
  esac
  RET=$_ge_o; return 0
}

call_builtin_gfx() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  gfx/backends)
    ac 0 0 || return 1
    _gb_wl=0; _gb_x11=0; _gb_mac=0; _gb_win=0; _gb_tty=0; _gb_def="headless"
    if [ -t 0 ] && [ -t 1 ]; then _gb_tty=1; _gb_def="tty"; fi
    if [ "$CAP_OS" = "macos" ]; then
      _gb_mac=1; _gb_def="cocoa"
    elif [ "$CAP_OS" = "windows" ]; then
      _gb_win=1; _gb_def="win32"
    else
      if [ -n "${WAYLAND_DISPLAY:-}" ]; then
        case $WAYLAND_DISPLAY in
        /*) [ -S "$WAYLAND_DISPLAY" ] && _gb_wl=1 ;;
        *)  [ -n "${XDG_RUNTIME_DIR:-}" ] && [ -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ] && _gb_wl=1 ;;
        esac
      fi
      if [ -n "${DISPLAY:-}" ]; then
        _gb_dn=${DISPLAY##*:}; _gb_dn=${_gb_dn%%.*}
        case $_gb_dn in ''|*[!0-9]*) ;; *) [ -S "/tmp/.X11-unix/X${_gb_dn}" ] && _gb_x11=1 ;; esac
      fi
      [ "$_gb_x11" -eq 1 ] && _gb_def="x11"
      [ "$_gb_wl" -eq 1 ] && _gb_def="wayland"
    fi
    mkm; _gb_m=$RET
    mk_bool "$_gb_wl";  mput "$_gb_m" "wayland" "$RET"
    mk_bool "$_gb_x11"; mput "$_gb_m" "x11" "$RET"
    mk_bool "$_gb_mac"; mput "$_gb_m" "cocoa" "$RET"
    mk_bool "$_gb_win"; mput "$_gb_m" "win32" "$RET"
    mk_bool 1;          mput "$_gb_m" "web" "$RET"
    mk_bool "$_gb_tty"; mput "$_gb_m" "tty" "$RET"
    mk_bool 0;          mput "$_gb_m" "browser" "$RET"
    mk_bool 1;          mput "$_gb_m" "headless" "$RET"
    mputs "$_gb_m" "default" "$_gb_def"
    RET=$_gb_m; return 0
    ;;
  gfx/fb)
    ac 2 3 || return 1
    get_v12; rt "$_v1" I || return 1; rt "$_v2" I || return 1
    vget _gfw "$_v1"; vget _gfh "$_v2"
    if [ "$_gfw" -lt 1 ] || [ "$_gfh" -lt 1 ] || [ "$_gfw" -gt 4096 ] || [ "$_gfh" -gt 4096 ]; then
      rerr "gfx/fb: invalid dimensions ${_gfw}x${_gfh}"; return 1
    fi
    _gfc=255
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2
      if ! gfx_parse_color_sh "$_v3"; then rerr "gfx/fb: invalid color"; return 1; fi
      _gfc=$RET
    fi
    _gfid=$GFX_NEXT_FB_SH; GFX_NEXT_FB_SH=$((GFX_NEXT_FB_SH + 1))
    eval "GFX_FB_U_${_gfid}=1; GFX_FB_W_${_gfid}=$_gfw; GFX_FB_H_${_gfid}=$_gfh"
    _gfn=$(( _gfw * _gfh )); _gfi=0
    while [ "$_gfi" -lt "$_gfn" ]; do
      eval "GFX_P_${_gfid}_${_gfi}=$_gfc"
      _gfi=$(( _gfi + 1 ))
    done
    mkm; _gfm=$RET
    mputi "$_gfm" "id" "$_gfid"; mputi "$_gfm" "w" "$_gfw"; mputi "$_gfm" "h" "$_gfh"
    RET=$_gfm; return 0
    ;;
  gfx/fb-free)
    ac 1 1 || return 1
    get_v1; rt "$_v1" M || return 1
    if ! mget "$_v1" "id"; then rerr "gfx/fb-free: invalid framebuffer handle"; return 1; fi; _gf_iv=$RET
    rt "$_gf_iv" I || return 1
    vget _gf_id "$_gf_iv"
    eval "GFX_FB_U_${_gf_id}=0"
    RET=$V_TRUE; return 0
    ;;
  gfx/clear)
    ac 2 2 || return 1
    get_v12
    gfx_get_fb_sh "gfx/clear" "$_v1" || return 1
    if ! gfx_parse_color_sh "$_v2"; then rerr "gfx/clear: invalid color"; return 1; fi
    _gc_col=$RET
    _gfn=$(( GFX_FW * GFX_FH )); _gfi=0
    while [ "$_gfi" -lt "$_gfn" ]; do
      eval "GFX_P_${GFX_FID}_${_gfi}=$_gc_col"
      _gfi=$(( _gfi + 1 ))
    done
    RET=$_v1; return 0
    ;;
  gfx/pixel)
    ac 4 4 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3
    gfx_get_fb_sh "gfx/pixel" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1
    if ! gfx_parse_color_sh "$_v4"; then rerr "gfx/pixel: invalid color"; return 1; fi
    _gpx_c=$RET; vget _gpx_x "$_v2"; vget _gpx_y "$_v3"
    gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gpx_x" "$_gpx_y" "$_gpx_c"
    RET=$_v1; return 0
    ;;
  gfx/get-pixel)
    ac 3 3 || return 1
    get_v12; lget _v3 "$_al" 2
    gfx_get_fb_sh "gfx/get-pixel" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1
    vget _gg_x "$_v2"; vget _gg_y "$_v3"
    if [ "$_gg_x" -lt 0 ] || [ "$_gg_y" -lt 0 ] || [ "$_gg_x" -ge "$GFX_FW" ] || [ "$_gg_y" -ge "$GFX_FH" ]; then
      mki 0; return 0
    fi
    eval "_gg_v=\$GFX_P_${GFX_FID}_$(( _gg_y * GFX_FW + _gg_x ))"
    mki "$_gg_v"; return 0
    ;;
  gfx/rect)
    ac 6 7 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3; lget _v5 "$_al" 4; lget _v6 "$_al" 5
    gfx_get_fb_sh "gfx/rect" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1; rt "$_v4" I || return 1; rt "$_v5" I || return 1
    if ! gfx_parse_color_sh "$_v6"; then rerr "gfx/rect: invalid color"; return 1; fi
    _grc_c=$RET
    vget _grc_x "$_v2"; vget _grc_y "$_v3"; vget _grc_w "$_v4"; vget _grc_h "$_v5"
    _grc_f=1
    if [ "$_ac" -eq 7 ]; then lget _v7 "$_al" 6; if is_truthy "$_v7"; then _grc_f=1; else _grc_f=0; fi; fi
    if [ "$_grc_f" -eq 1 ]; then
      gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_grc_x" "$_grc_y" "$_grc_w" "$_grc_h" "$_grc_c"
    elif [ "$_grc_w" -gt 0 ] && [ "$_grc_h" -gt 0 ]; then
      gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_grc_x" "$_grc_y" "$_grc_w" 1 "$_grc_c"
      [ "$_grc_h" -gt 1 ] && gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_grc_x" $(( _grc_y + _grc_h - 1 )) "$_grc_w" 1 "$_grc_c"
      if [ "$_grc_h" -gt 2 ]; then
        gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_grc_x" $(( _grc_y + 1 )) 1 $(( _grc_h - 2 )) "$_grc_c"
        [ "$_grc_w" -gt 1 ] && gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _grc_x + _grc_w - 1 )) $(( _grc_y + 1 )) 1 $(( _grc_h - 2 )) "$_grc_c"
      fi
    fi
    RET=$_v1; return 0
    ;;
  gfx/line)
    ac 6 7 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3; lget _v5 "$_al" 4; lget _v6 "$_al" 5
    gfx_get_fb_sh "gfx/line" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1; rt "$_v4" I || return 1; rt "$_v5" I || return 1
    if ! gfx_parse_color_sh "$_v6"; then rerr "gfx/line: invalid color"; return 1; fi
    _gln_c=$RET; _gln_th=1
    if [ "$_ac" -eq 7 ]; then lget _v7 "$_al" 6; rt "$_v7" I || return 1; vget _gln_th "$_v7"; fi
    vget _gln_x0 "$_v2"; vget _gln_y0 "$_v3"; vget _gln_x1 "$_v4"; vget _gln_y1 "$_v5"
    gfx_draw_line_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gln_x0" "$_gln_y0" "$_gln_x1" "$_gln_y1" "$_gln_c" "$_gln_th"
    RET=$_v1; return 0
    ;;
  gfx/circle)
    ac 5 6 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3; lget _v5 "$_al" 4
    gfx_get_fb_sh "gfx/circle" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1; rt "$_v4" I || return 1
    if ! gfx_parse_color_sh "$_v5"; then rerr "gfx/circle: invalid color"; return 1; fi
    _gci_c=$RET; vget _gci_cx "$_v2"; vget _gci_cy "$_v3"; vget _gci_r "$_v4"
    _gci_f=1
    if [ "$_ac" -eq 6 ]; then lget _v6 "$_al" 5; if is_truthy "$_v6"; then _gci_f=1; else _gci_f=0; fi; fi
    if [ "$_gci_r" -eq 0 ]; then
      gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gci_cx" "$_gci_cy" "$_gci_c"
    elif [ "$_gci_r" -gt 0 ]; then
      if [ "$_gci_f" -eq 1 ]; then
        _gci_r2=$(( _gci_r * _gci_r ))
        _gci_dy=$(( -_gci_r ))
        while [ "$_gci_dy" -le "$_gci_r" ]; do
          _gci_dy2=$(( _gci_dy * _gci_dy )); _gci_dx=0
          while [ $(( (_gci_dx + 1) * (_gci_dx + 1) + _gci_dy2 )) -le "$_gci_r2" ]; do _gci_dx=$(( _gci_dx + 1 )); done
          gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx - _gci_dx )) $(( _gci_cy + _gci_dy )) $(( _gci_dx * 2 + 1 )) 1 "$_gci_c"
          _gci_dy=$(( _gci_dy + 1 ))
        done
      else
        _gci_x=$_gci_r; _gci_y=0; _gci_d=$(( 1 - _gci_r ))
        while [ "$_gci_x" -ge "$_gci_y" ]; do
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx + _gci_x )) $(( _gci_cy + _gci_y )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx + _gci_y )) $(( _gci_cy + _gci_x )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx - _gci_y )) $(( _gci_cy + _gci_x )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx - _gci_x )) $(( _gci_cy + _gci_y )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx - _gci_x )) $(( _gci_cy - _gci_y )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx - _gci_y )) $(( _gci_cy - _gci_x )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx + _gci_y )) $(( _gci_cy - _gci_x )) "$_gci_c"
          gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gci_cx + _gci_x )) $(( _gci_cy - _gci_y )) "$_gci_c"
          _gci_y=$(( _gci_y + 1 ))
          if [ "$_gci_d" -lt 0 ]; then _gci_d=$(( _gci_d + 2 * _gci_y + 1 ))
          else _gci_x=$(( _gci_x - 1 )); _gci_d=$(( _gci_d + 2 * (_gci_y - _gci_x) + 1 )); fi
        done
      fi
    fi
    RET=$_v1; return 0
    ;;
  gfx/ellipse)
    ac 6 7 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3; lget _v5 "$_al" 4; lget _v6 "$_al" 5
    gfx_get_fb_sh "gfx/ellipse" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1; rt "$_v4" I || return 1; rt "$_v5" I || return 1
    if ! gfx_parse_color_sh "$_v6"; then rerr "gfx/ellipse: invalid color"; return 1; fi
    _gel_c=$RET; vget _gel_cx "$_v2"; vget _gel_cy "$_v3"; vget _gel_rx "$_v4"; vget _gel_ry "$_v5"
    _gel_f=1
    if [ "$_ac" -eq 7 ]; then lget _v7 "$_al" 6; if is_truthy "$_v7"; then _gel_f=1; else _gel_f=0; fi; fi
    if [ "$_gel_rx" -eq 0 ] && [ "$_gel_ry" -eq 0 ]; then
      gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gel_cx" "$_gel_cy" "$_gel_c"
    elif [ "$_gel_rx" -eq 0 ] && [ "$_gel_ry" -gt 0 ]; then
      gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gel_cx" $(( _gel_cy - _gel_ry )) 1 $(( _gel_ry * 2 + 1 )) "$_gel_c"
    elif [ "$_gel_ry" -eq 0 ] && [ "$_gel_rx" -gt 0 ]; then
      gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gel_cx - _gel_rx )) "$_gel_cy" $(( _gel_rx * 2 + 1 )) 1 "$_gel_c"
    elif [ "$_gel_rx" -gt 0 ] && [ "$_gel_ry" -gt 0 ]; then
      _gel_rx2=$(( _gel_rx * _gel_rx )); _gel_ry2=$(( _gel_ry * _gel_ry )); _gel_lim=$(( _gel_rx2 * _gel_ry2 ))
      _gel_pdx=-1; _gel_dy=$(( -_gel_ry ))
      while [ "$_gel_dy" -le "$_gel_ry" ]; do
        _gel_ty=$(( _gel_dy * _gel_dy * _gel_rx2 )); _gel_dx=0
        while [ $(( (_gel_dx + 1) * (_gel_dx + 1) * _gel_ry2 + _gel_ty )) -le "$_gel_lim" ]; do _gel_dx=$(( _gel_dx + 1 )); done
        if [ "$_gel_f" -eq 1 ] || [ "$_gel_dy" -eq $(( -_gel_ry )) ] || [ "$_gel_dy" -eq "$_gel_ry" ]; then
          gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gel_cx - _gel_dx )) $(( _gel_cy + _gel_dy )) $(( _gel_dx * 2 + 1 )) 1 "$_gel_c"
        else
          _gel_lo=$_gel_dx; if [ "$_gel_pdx" -ge 0 ]; then _gel_hi=$_gel_pdx; else _gel_hi=$_gel_dx; fi
          if [ "$_gel_lo" -gt "$_gel_hi" ]; then _gel_t=$_gel_lo; _gel_lo=$_gel_hi; _gel_hi=$_gel_t; fi
          gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gel_cx - _gel_hi )) $(( _gel_cy + _gel_dy )) $(( _gel_hi - _gel_lo + 1 )) 1 "$_gel_c"
          gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gel_cx + _gel_lo )) $(( _gel_cy + _gel_dy )) $(( _gel_hi - _gel_lo + 1 )) 1 "$_gel_c"
        fi
        _gel_pdx=$_gel_dx; _gel_dy=$(( _gel_dy + 1 ))
      done
    fi
    RET=$_v1; return 0
    ;;
  gfx/poly)
    ac 3 4 || return 1
    get_v12; lget _v3 "$_al" 2
    gfx_get_fb_sh "gfx/poly" "$_v1" || return 1
    rt "$_v2" L || return 1
    if ! gfx_parse_color_sh "$_v3"; then rerr "gfx/poly: invalid color"; return 1; fi
    _gpo_c=$RET; _gpo_f=1
    if [ "$_ac" -eq 4 ]; then lget _v4 "$_al" 3; if is_truthy "$_v4"; then _gpo_f=1; else _gpo_f=0; fi; fi
    llen _gpo_n "$_v2"
    if [ "$_gpo_n" -ge 2 ]; then
      _gpo_i=0; _gpo_miny=0; _gpo_maxy=0
      while [ "$_gpo_i" -lt "$_gpo_n" ]; do
        lget _gpo_pt "$_v2" "$_gpo_i"
        vtype _gpo_ptt "$_gpo_pt"
        if [ "$_gpo_ptt" != "L" ]; then rerr "gfx/poly: each point must be a (x y) int pair"; return 1; fi
        llen _gpo_ptn "$_gpo_pt"
        if [ "$_gpo_ptn" -lt 2 ]; then rerr "gfx/poly: each point must be a (x y) int pair"; return 1; fi
        lget _gpo_xv "$_gpo_pt" 0; lget _gpo_yv "$_gpo_pt" 1
        rt "$_gpo_xv" I || return 1; rt "$_gpo_yv" I || return 1
        vget _gpo_x "$_gpo_xv"; vget _gpo_y "$_gpo_yv"
        eval "GPX_${_gpo_i}=$_gpo_x; GPY_${_gpo_i}=$_gpo_y"
        if [ "$_gpo_i" -eq 0 ]; then _gpo_miny=$_gpo_y; _gpo_maxy=$_gpo_y
        else
          [ "$_gpo_y" -lt "$_gpo_miny" ] && _gpo_miny=$_gpo_y
          [ "$_gpo_y" -gt "$_gpo_maxy" ] && _gpo_maxy=$_gpo_y
        fi
        _gpo_i=$(( _gpo_i + 1 ))
      done
      if [ "$_gpo_f" -eq 0 ] || [ "$_gpo_n" -lt 3 ]; then
        _gpo_i=0
        while [ "$_gpo_i" -lt "$_gpo_n" ]; do
          _gpo_j=$(( (_gpo_i + 1) % _gpo_n ))
          eval "_gpo_x0=\$GPX_${_gpo_i}; _gpo_y0=\$GPY_${_gpo_i}; _gpo_x1=\$GPX_${_gpo_j}; _gpo_y1=\$GPY_${_gpo_j}"
          gfx_draw_line_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gpo_x0" "$_gpo_y0" "$_gpo_x1" "$_gpo_y1" "$_gpo_c" 1
          _gpo_i=$(( _gpo_i + 1 ))
        done
      else
        [ "$_gpo_miny" -lt 0 ] && _gpo_miny=0
        [ "$_gpo_maxy" -ge "$GFX_FH" ] && _gpo_maxy=$(( GFX_FH - 1 ))
        _gpo_y=$_gpo_miny
        while [ "$_gpo_y" -le "$_gpo_maxy" ]; do
          _gpo_cnt=0; _gpo_i=0; _gpo_j=$(( _gpo_n - 1 ))
          while [ "$_gpo_i" -lt "$_gpo_n" ]; do
            eval "_gpo_xi=\$GPX_${_gpo_i}; _gpo_yi=\$GPY_${_gpo_i}; _gpo_xj=\$GPX_${_gpo_j}; _gpo_yj=\$GPY_${_gpo_j}"
            if { [ "$_gpo_yi" -lt "$_gpo_y" ] && [ "$_gpo_yj" -ge "$_gpo_y" ]; } || { [ "$_gpo_yj" -lt "$_gpo_y" ] && [ "$_gpo_yi" -ge "$_gpo_y" ]; }; then
              _gpo_ix=$(( _gpo_xi + ((_gpo_y - _gpo_yi) * (_gpo_xj - _gpo_xi)) / (_gpo_yj - _gpo_yi) ))
              eval "GPN_${_gpo_cnt}=$_gpo_ix"
              _gpo_cnt=$(( _gpo_cnt + 1 ))
            fi
            _gpo_j=$_gpo_i; _gpo_i=$(( _gpo_i + 1 ))
          done
          _gpo_si=1
          while [ "$_gpo_si" -lt "$_gpo_cnt" ]; do
            eval "_gpo_key=\$GPN_${_gpo_si}"
            _gpo_sk=$_gpo_si
            while [ "$_gpo_sk" -gt 0 ]; do
              eval "_gpo_pv=\$GPN_$(( _gpo_sk - 1 ))"
              if [ "$_gpo_pv" -gt "$_gpo_key" ]; then
                eval "GPN_${_gpo_sk}=$_gpo_pv"
                _gpo_sk=$(( _gpo_sk - 1 ))
              else break; fi
            done
            eval "GPN_${_gpo_sk}=$_gpo_key"
            _gpo_si=$(( _gpo_si + 1 ))
          done
          _gpo_si=0
          while [ $(( _gpo_si + 1 )) -lt "$_gpo_cnt" ]; do
            eval "_gpo_x0=\$GPN_${_gpo_si}; _gpo_x1=\$GPN_$(( _gpo_si + 1 ))"
            [ "$_gpo_x1" -ge "$_gpo_x0" ] && gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gpo_x0" "$_gpo_y" $(( _gpo_x1 - _gpo_x0 + 1 )) 1 "$_gpo_c"
            _gpo_si=$(( _gpo_si + 2 ))
          done
          _gpo_y=$(( _gpo_y + 1 ))
        done
      fi
    fi
    RET=$_v1; return 0
    ;;
  gfx/text)
    ac 5 7 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3; lget _v5 "$_al" 4
    gfx_get_fb_sh "gfx/text" "$_v1" || return 1
    rt "$_v2" I || return 1; rt "$_v3" I || return 1; rt "$_v4" S || return 1
    if ! gfx_parse_color_sh "$_v5"; then rerr "gfx/text: invalid color"; return 1; fi
    _gtx_c=$RET; _gtx_sc=1; _gtx_fid=0
    if [ "$_ac" -ge 6 ]; then
      lget _v6 "$_al" 5; vtype _t6 "$_v6"
      if [ "$_t6" != "N" ]; then rt "$_v6" I || return 1; vget _gtx_sc "$_v6"; fi
    fi
    if [ "$_ac" -eq 7 ]; then
      lget _v7 "$_al" 6; vtype _t7 "$_v7"
      if [ "$_t7" != "N" ]; then
        rt "$_v7" S || return 1; vget _gtx_fn "$_v7"
        case $_gtx_fn in
          8x8) _gtx_fid=0 ;; 5x7) _gtx_fid=1 ;; sans) _gtx_fid=2 ;; 8x16) _gtx_fid=3 ;;
          *) rerr "gfx/text: unknown font '$_gtx_fn' (expected 8x8, 5x7, sans, or 8x16)"; return 1 ;;
        esac
      fi
    fi
    [ "$_gtx_sc" -lt 1 ] && _gtx_sc=1; [ "$_gtx_sc" -gt 16 ] && _gtx_sc=16
    vget _gtx_x "$_v2"; vget _gtx_y "$_v3"; vget _gtx_s "$_v4"
    gfx_init_font_sh
    _gtx_cx=$_gtx_x; _gtx_cy=$_gtx_y
    case $_gtx_fid in
      1) _gtx_lh=$(( 8 * _gtx_sc ));  _gtx_tab=$(( 24 * _gtx_sc )) ;;
      2) _gtx_lh=$(( 9 * _gtx_sc ));  _gtx_tab=$(( 16 * _gtx_sc )) ;;
      3) _gtx_lh=$(( 16 * _gtx_sc )); _gtx_tab=$(( 32 * _gtx_sc )) ;;
      *) _gtx_lh=$(( 8 * _gtx_sc ));  _gtx_tab=$(( 32 * _gtx_sc )) ;;
    esac
    _gtx_nl=$(printf '\nX'); _gtx_nl=${_gtx_nl%X}
    _gtx_tb=$(printf '\t')
    _gtx_cr=$(printf '\r')
    _gtx_rem=$_gtx_s
    while [ -n "$_gtx_rem" ]; do
      _gtx_rr=${_gtx_rem#?}; _gtx_ch=${_gtx_rem%"$_gtx_rr"}; _gtx_rem=$_gtx_rr
      if [ "$_gtx_ch" = "$_gtx_nl" ]; then _gtx_cx=$_gtx_x; _gtx_cy=$(( _gtx_cy + _gtx_lh )); continue; fi
      if [ "$_gtx_ch" = "$_gtx_cr" ]; then continue; fi
      if [ "$_gtx_ch" = "$_gtx_tb" ]; then _gtx_cx=$(( _gtx_cx + _gtx_tab )); continue; fi
      _gtx_ord=$(LC_ALL=C printf '%d' "'$_gtx_ch")
      if [ "$_gtx_ord" -lt 32 ] || [ "$_gtx_ord" -gt 126 ]; then _gtx_ord=63; fi
      if [ "$_gtx_fid" -eq 0 ]; then
        eval "_gtx_rows=\$GFX_F_${_gtx_ord}"
        _gtx_r=0
        for _gtx_b in $_gtx_rows; do
          if [ "$_gtx_b" -ne 0 ]; then
            _gtx_ci=0; _gtx_m=1
            while [ "$_gtx_ci" -lt 8 ]; do
              if [ $(( (_gtx_b / _gtx_m) % 2 )) -eq 1 ]; then
                if [ "$_gtx_sc" -eq 1 ]; then
                  gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_ci )) $(( _gtx_cy + _gtx_r )) "$_gtx_c"
                else
                  gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_ci * _gtx_sc )) $(( _gtx_cy + _gtx_r * _gtx_sc )) "$_gtx_sc" "$_gtx_sc" "$_gtx_c"
                fi
              fi
              _gtx_m=$(( _gtx_m * 2 )); _gtx_ci=$(( _gtx_ci + 1 ))
            done
          fi
          _gtx_r=$(( _gtx_r + 1 ))
        done
        _gtx_cx=$(( _gtx_cx + 8 * _gtx_sc ))
      elif [ "$_gtx_fid" -eq 1 ]; then
        eval "_gtx_rows=\$GFX_F5_${_gtx_ord}"
        _gtx_r=0
        for _gtx_b in $_gtx_rows; do
          if [ "$_gtx_b" -ne 0 ]; then
            _gtx_ci=0; _gtx_m=1
            while [ "$_gtx_ci" -lt 5 ]; do
              if [ $(( (_gtx_b / _gtx_m) % 2 )) -eq 1 ]; then
                if [ "$_gtx_sc" -eq 1 ]; then
                  gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_ci )) $(( _gtx_cy + _gtx_r )) "$_gtx_c"
                else
                  gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_ci * _gtx_sc )) $(( _gtx_cy + _gtx_r * _gtx_sc )) "$_gtx_sc" "$_gtx_sc" "$_gtx_c"
                fi
              fi
              _gtx_m=$(( _gtx_m * 2 )); _gtx_ci=$(( _gtx_ci + 1 ))
            done
          fi
          _gtx_r=$(( _gtx_r + 1 ))
        done
        _gtx_cx=$(( _gtx_cx + 6 * _gtx_sc ))
      elif [ "$_gtx_fid" -eq 2 ]; then
        if [ "$_gtx_ord" -eq 32 ]; then _gtx_cx=$(( _gtx_cx + 3 * _gtx_sc )); continue; fi
        eval "_gtx_rows=\$GFX_F5_${_gtx_ord}"
        _gtx_lo=5; _gtx_hi=-1
        for _gtx_b in $_gtx_rows; do
          if [ "$_gtx_b" -ne 0 ]; then
            _gtx_ci=0; _gtx_m=1
            while [ "$_gtx_ci" -lt 5 ]; do
              if [ $(( (_gtx_b / _gtx_m) % 2 )) -eq 1 ]; then
                [ "$_gtx_ci" -lt "$_gtx_lo" ] && _gtx_lo=$_gtx_ci
                [ "$_gtx_ci" -gt "$_gtx_hi" ] && _gtx_hi=$_gtx_ci
              fi
              _gtx_m=$(( _gtx_m * 2 )); _gtx_ci=$(( _gtx_ci + 1 ))
            done
          fi
        done
        if [ "$_gtx_hi" -lt "$_gtx_lo" ]; then _gtx_cx=$(( _gtx_cx + 3 * _gtx_sc )); continue; fi
        _gtx_r=0
        for _gtx_b in $_gtx_rows; do
          if [ "$_gtx_b" -ne 0 ]; then
            _gtx_ci=$_gtx_lo
            while [ "$_gtx_ci" -le "$_gtx_hi" ]; do
              if [ $(( (_gtx_b >> _gtx_ci) & 1 )) -eq 1 ]; then
                _gtx_dx=$(( _gtx_ci - _gtx_lo ))
                if [ "$_gtx_sc" -eq 1 ]; then
                  gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_dx )) $(( _gtx_cy + _gtx_r )) "$_gtx_c"
                else
                  gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" $(( _gtx_cx + _gtx_dx * _gtx_sc )) $(( _gtx_cy + _gtx_r * _gtx_sc )) "$_gtx_sc" "$_gtx_sc" "$_gtx_c"
                fi
              fi
              _gtx_ci=$(( _gtx_ci + 1 ))
            done
          fi
          _gtx_r=$(( _gtx_r + 1 ))
        done
        _gtx_cx=$(( _gtx_cx + (_gtx_hi - _gtx_lo + 2) * _gtx_sc ))
      else
        eval "_gtx_rows=\$GFX_F_${_gtx_ord}"
        set -- $_gtx_rows
        _gtx_b0=$1; _gtx_b1=$2; _gtx_b2=$3; _gtx_b3=$4; _gtx_b4=$5; _gtx_b5=$6; _gtx_b6=$7; _gtx_b7=$8; _gtx_b8=0
        _gtx_r=0
        while [ "$_gtx_r" -lt 8 ]; do
          eval "_gtx_b=\$_gtx_b${_gtx_r}; _gtx_bn=\$_gtx_b$(( _gtx_r + 1 ))"
          if [ "$_gtx_b" -ne 0 ]; then
            _gtx_py0=$(( _gtx_cy + (1 + _gtx_r * 2) * _gtx_sc ))
            _gtx_ci=0
            while [ "$_gtx_ci" -lt 8 ]; do
              if [ $(( (_gtx_b >> _gtx_ci) & 1 )) -eq 1 ]; then
                _gtx_px0=$(( _gtx_cx + _gtx_ci * _gtx_sc ))
                if [ "$_gtx_sc" -eq 1 ]; then
                  gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gtx_px0" "$_gtx_py0" "$_gtx_c"
                else
                  gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gtx_px0" "$_gtx_py0" "$_gtx_sc" "$_gtx_sc" "$_gtx_c"
                fi
                _gtx_lf=0; [ "$_gtx_ci" -gt 0 ] && _gtx_lf=$(( (_gtx_b >> (_gtx_ci - 1)) & 1 ))
                _gtx_rt=0; [ "$_gtx_ci" -lt 7 ] && _gtx_rt=$(( (_gtx_b >> (_gtx_ci + 1)) & 1 ))
                _gtx_bl=$(( (_gtx_bn >> _gtx_ci) & 1 ))
                if [ "$_gtx_bl" -eq 1 ] || [ $(( _gtx_lf & _gtx_rt )) -eq 0 ]; then
                  if [ "$_gtx_sc" -eq 1 ]; then
                    gfx_put_px_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gtx_px0" $(( _gtx_py0 + 1 )) "$_gtx_c"
                  else
                    gfx_fill_rect_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gtx_px0" $(( _gtx_py0 + _gtx_sc )) "$_gtx_sc" "$_gtx_sc" "$_gtx_c"
                  fi
                fi
              fi
              _gtx_ci=$(( _gtx_ci + 1 ))
            done
          fi
          _gtx_r=$(( _gtx_r + 1 ))
        done
        _gtx_cx=$(( _gtx_cx + 8 * _gtx_sc ))
      fi
    done
    RET=$_v1; return 0
    ;;
  gfx/text-size)
    ac 1 3 || return 1
    get_v1; rt "$_v1" S || return 1
    _gts_sc=1; _gts_fid=0
    if [ "$_ac" -ge 2 ]; then
      lget _v2 "$_al" 1; vtype _t2 "$_v2"
      if [ "$_t2" != "N" ]; then rt "$_v2" I || return 1; vget _gts_sc "$_v2"; fi
    fi
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; vtype _t3 "$_v3"
      if [ "$_t3" != "N" ]; then
        rt "$_v3" S || return 1; vget _gts_fn "$_v3"
        case $_gts_fn in
          8x8) _gts_fid=0 ;; 5x7) _gts_fid=1 ;; sans) _gts_fid=2 ;; 8x16) _gts_fid=3 ;;
          *) rerr "gfx/text-size: unknown font '$_gts_fn' (expected 8x8, 5x7, sans, or 8x16)"; return 1 ;;
        esac
      fi
    fi
    [ "$_gts_sc" -lt 1 ] && _gts_sc=1; [ "$_gts_sc" -gt 16 ] && _gts_sc=16
    gfx_init_font_sh
    case $_gts_fid in
      1) _gts_lh=$(( 8 * _gts_sc ));  _gts_tab=$(( 24 * _gts_sc )) ;;
      2) _gts_lh=$(( 9 * _gts_sc ));  _gts_tab=$(( 16 * _gts_sc )) ;;
      3) _gts_lh=$(( 16 * _gts_sc )); _gts_tab=$(( 32 * _gts_sc )) ;;
      *) _gts_lh=$(( 8 * _gts_sc ));  _gts_tab=$(( 32 * _gts_sc )) ;;
    esac
    vget _gts_s "$_v1"
    _gts_cx=0; _gts_mx=0; _gts_ln=1
    _gts_nl=$(printf '\nX'); _gts_nl=${_gts_nl%X}
    _gts_tb=$(printf '\t'); _gts_cr=$(printf '\r')
    _gts_rem=$_gts_s
    while [ -n "$_gts_rem" ]; do
      _gts_rr=${_gts_rem#?}; _gts_ch=${_gts_rem%"$_gts_rr"}; _gts_rem=$_gts_rr
      if [ "$_gts_ch" = "$_gts_nl" ]; then [ "$_gts_cx" -gt "$_gts_mx" ] && _gts_mx=$_gts_cx; _gts_cx=0; _gts_ln=$(( _gts_ln + 1 )); continue; fi
      if [ "$_gts_ch" = "$_gts_cr" ]; then continue; fi
      if [ "$_gts_ch" = "$_gts_tb" ]; then _gts_cx=$(( _gts_cx + _gts_tab )); continue; fi
      _gts_ord=$(LC_ALL=C printf '%d' "'$_gts_ch")
      if [ "$_gts_ord" -lt 32 ] || [ "$_gts_ord" -gt 126 ]; then _gts_ord=63; fi
      if [ "$_gts_fid" -eq 0 ] || [ "$_gts_fid" -eq 3 ]; then _gts_cx=$(( _gts_cx + 8 * _gts_sc ))
      elif [ "$_gts_fid" -eq 1 ]; then _gts_cx=$(( _gts_cx + 6 * _gts_sc ))
      else
        if [ "$_gts_ord" -eq 32 ]; then _gts_cx=$(( _gts_cx + 3 * _gts_sc ))
        else
          eval "_gts_rows=\$GFX_F5_${_gts_ord}"
          _gts_lo=5; _gts_hi=-1
          for _gts_b in $_gts_rows; do
            if [ "$_gts_b" -ne 0 ]; then
              _gts_ci=0
              while [ "$_gts_ci" -lt 5 ]; do
                if [ $(( (_gts_b >> _gts_ci) & 1 )) -eq 1 ]; then
                  [ "$_gts_ci" -lt "$_gts_lo" ] && _gts_lo=$_gts_ci
                  [ "$_gts_ci" -gt "$_gts_hi" ] && _gts_hi=$_gts_ci
                fi
                _gts_ci=$(( _gts_ci + 1 ))
              done
            fi
          done
          if [ "$_gts_hi" -lt "$_gts_lo" ]; then _gts_cx=$(( _gts_cx + 3 * _gts_sc ))
          else _gts_cx=$(( _gts_cx + (_gts_hi - _gts_lo + 2) * _gts_sc )); fi
        fi
      fi
    done
    [ "$_gts_cx" -gt "$_gts_mx" ] && _gts_mx=$_gts_cx
    mkm; _gts_m=$RET
    mki "$_gts_mx"; mput "$_gts_m" "w" "$RET"
    mki $(( _gts_ln * _gts_lh )); mput "$_gts_m" "h" "$RET"
    RET=$_gts_m; return 0
    ;;
  gfx/blit)
    ac 4 5 || return 1
    get_v12; lget _v3 "$_al" 2; lget _v4 "$_al" 3
    gfx_get_fb_sh "gfx/blit" "$_v1" || return 1
    _gbl_did=$GFX_FID; _gbl_dw=$GFX_FW; _gbl_dh=$GFX_FH
    gfx_get_fb_sh "gfx/blit" "$_v2" || return 1
    _gbl_sid=$GFX_FID; _gbl_sw0=$GFX_FW; _gbl_sh0=$GFX_FH
    rt "$_v3" I || return 1; rt "$_v4" I || return 1
    vget _gbl_dx "$_v3"; vget _gbl_dy "$_v4"
    _gbl_sx=0; _gbl_sy=0; _gbl_sw=$_gbl_sw0; _gbl_sh=$_gbl_sh0; _gbl_sc=1
    if [ "$_ac" -eq 5 ]; then
      lget _v5 "$_al" 4; vtype _gbl_ot "$_v5"
      if [ "$_gbl_ot" != "N" ]; then
        rt "$_v5" M || return 1
        if mget "$_v5" "sx"; then _gbl_o=$RET; vtype _t "$_gbl_o"; [ "$_t" = "I" ] && vget _gbl_sx "$_gbl_o"; fi
        if mget "$_v5" "sy"; then _gbl_o=$RET; vtype _t "$_gbl_o"; [ "$_t" = "I" ] && vget _gbl_sy "$_gbl_o"; fi
        if mget "$_v5" "sw"; then _gbl_o=$RET; vtype _t "$_gbl_o"; [ "$_t" = "I" ] && vget _gbl_sw "$_gbl_o"; fi
        if mget "$_v5" "sh"; then _gbl_o=$RET; vtype _t "$_gbl_o"; [ "$_t" = "I" ] && vget _gbl_sh "$_gbl_o"; fi
        if mget "$_v5" "scale"; then _gbl_o=$RET; vtype _t "$_gbl_o"; [ "$_t" = "I" ] && vget _gbl_sc "$_gbl_o"; fi
      fi
    fi
    [ "$_gbl_sc" -lt 1 ] && _gbl_sc=1; [ "$_gbl_sc" -gt 32 ] && _gbl_sc=32
    if [ "$_gbl_sx" -lt 0 ]; then _gbl_sw=$(( _gbl_sw + _gbl_sx )); _gbl_dx=$(( _gbl_dx - _gbl_sx * _gbl_sc )); _gbl_sx=0; fi
    if [ "$_gbl_sy" -lt 0 ]; then _gbl_sh=$(( _gbl_sh + _gbl_sy )); _gbl_dy=$(( _gbl_dy - _gbl_sy * _gbl_sc )); _gbl_sy=0; fi
    [ $(( _gbl_sx + _gbl_sw )) -gt "$_gbl_sw0" ] && _gbl_sw=$(( _gbl_sw0 - _gbl_sx ))
    [ $(( _gbl_sy + _gbl_sh )) -gt "$_gbl_sh0" ] && _gbl_sh=$(( _gbl_sh0 - _gbl_sy ))
    _gbl_y=0
    while [ "$_gbl_y" -lt "$_gbl_sh" ]; do
      _gbl_x=0
      while [ "$_gbl_x" -lt "$_gbl_sw" ]; do
        eval "_gbl_c=\$GFX_P_${_gbl_sid}_$(( (_gbl_sy + _gbl_y) * _gbl_sw0 + _gbl_sx + _gbl_x ))"
        if [ $(( _gbl_c % 256 )) -ne 0 ]; then
          if [ "$_gbl_sc" -eq 1 ]; then
            gfx_put_px_sh "$_gbl_did" "$_gbl_dw" "$_gbl_dh" $(( _gbl_dx + _gbl_x )) $(( _gbl_dy + _gbl_y )) "$_gbl_c"
          else
            gfx_fill_rect_sh "$_gbl_did" "$_gbl_dw" "$_gbl_dh" $(( _gbl_dx + _gbl_x * _gbl_sc )) $(( _gbl_dy + _gbl_y * _gbl_sc )) "$_gbl_sc" "$_gbl_sc" "$_gbl_c"
          fi
        fi
        _gbl_x=$(( _gbl_x + 1 ))
      done
      _gbl_y=$(( _gbl_y + 1 ))
    done
    RET=$_v1; return 0
    ;;
  gfx/blit-indexed)
    ac 2 3 || return 1
    get_v12
    gfx_get_fb_sh "gfx/blit-indexed" "$_v1" || return 1
    _gbi_npix=$(( GFX_FW * GFX_FH ))
    _gbi_pal_id=""
    if [ "$_ac" -eq 3 ]; then
      lget _gbi_v3 "$_al" 2
      vtype _gbi_t3 "$_gbi_v3"
      [ "$_gbi_t3" != "N" ] && _gbi_pal_id=$_gbi_v3
    fi
    vtype _gbi_t2 "$_v2"
    if [ "$_gbi_t2" = "S" ]; then
      req_cap "fs-read" || return 1
      vget _gbi_p "$_v2"
      req_fsr "$_gbi_p" 1 || return 1
      if [ -z "$_gbi_p" ] || [ ! -r "$_gbi_p" ] || [ -d "$_gbi_p" ]; then
        rerr "gfx/blit-indexed: cannot read '$_gbi_p'"; return 1
      fi
      if ! command -v od >/dev/null 2>&1; then
        rerr "gfx/blit-indexed: requires 'od' utility in sh runtime"; return 1
      fi
      _gbi_max=$_gbi_npix
      [ -z "$_gbi_pal_id" ] && _gbi_max=$(( _gbi_npix + 768 ))
      _gbi_raw=$(od -An -v -tu1 -N "$_gbi_max" < "$_gbi_p" 2>/dev/null) || {
        rerr "gfx/blit-indexed: cannot read '$_gbi_p'"; return 1
      }
      mkl; _gbi_src=$RET; _gbi_rc=0
      for _gbi_b in $_gbi_raw; do
        lpushi "$_gbi_src" "$_gbi_b"
        _gbi_rc=$(( _gbi_rc + 1 ))
        [ "$_gbi_rc" -ge "$_gbi_max" ] && break
      done
      _v2=$_gbi_src
    elif [ "$_gbi_t2" != "L" ]; then
      rerr "gfx/blit-indexed: expected byte list or file path"; return 1
    fi
    llen _gbi_plen "$_v2"
    if [ -z "$_gbi_pal_id" ]; then
      if [ "$_gbi_plen" -lt $(( _gbi_npix + 768 )) ]; then
        rerr "gfx/blit-indexed: expected pixels+768-byte RGB palette when palette is nil"; return 1
      fi
      _gbi_i=0
      while [ "$_gbi_i" -lt 256 ]; do
        lget _gbi_vr "$_v2" $(( _gbi_npix + _gbi_i * 3 ))
        lget _gbi_vg "$_v2" $(( _gbi_npix + _gbi_i * 3 + 1 ))
        lget _gbi_vb "$_v2" $(( _gbi_npix + _gbi_i * 3 + 2 ))
        req_t "gfx/blit-indexed" "$_gbi_vr" I || return 1
        req_t "gfx/blit-indexed" "$_gbi_vg" I || return 1
        req_t "gfx/blit-indexed" "$_gbi_vb" I || return 1
        vget _gbi_r "$_gbi_vr"; vget _gbi_g "$_gbi_vg"; vget _gbi_b "$_gbi_vb"
        eval "_gbi_pal_${_gbi_i}=$(( ((_gbi_r & 255) << 24) | ((_gbi_g & 255) << 16) | ((_gbi_b & 255) << 8) | 255 ))"
        _gbi_i=$(( _gbi_i + 1 ))
      done
    else
      rt "$_gbi_pal_id" L || return 1
      llen _gbi_pn "$_gbi_pal_id"
      if [ "$_gbi_pn" -eq 768 ]; then
        _gbi_i=0
        while [ "$_gbi_i" -lt 256 ]; do
          lget _gbi_vr "$_gbi_pal_id" $(( _gbi_i * 3 ))
          lget _gbi_vg "$_gbi_pal_id" $(( _gbi_i * 3 + 1 ))
          lget _gbi_vb "$_gbi_pal_id" $(( _gbi_i * 3 + 2 ))
          req_t "gfx/blit-indexed" "$_gbi_vr" I || return 1
          req_t "gfx/blit-indexed" "$_gbi_vg" I || return 1
          req_t "gfx/blit-indexed" "$_gbi_vb" I || return 1
          vget _gbi_r "$_gbi_vr"; vget _gbi_g "$_gbi_vg"; vget _gbi_b "$_gbi_vb"
          eval "_gbi_pal_${_gbi_i}=$(( ((_gbi_r & 255) << 24) | ((_gbi_g & 255) << 16) | ((_gbi_b & 255) << 8) | 255 ))"
          _gbi_i=$(( _gbi_i + 1 ))
        done
      else
        _gbi_i=0
        while [ "$_gbi_i" -lt 256 ]; do eval "_gbi_pal_${_gbi_i}=0"; _gbi_i=$(( _gbi_i + 1 )); done
        _gbi_lim=$_gbi_pn; [ "$_gbi_lim" -gt 256 ] && _gbi_lim=256
        _gbi_i=0
        while [ "$_gbi_i" -lt "$_gbi_lim" ]; do
          lget _gbi_vc "$_gbi_pal_id" "$_gbi_i"
          if ! gfx_parse_color_sh "$_gbi_vc"; then rerr "gfx/blit-indexed: invalid palette color"; return 1; fi
          eval "_gbi_pal_${_gbi_i}=$RET"
          _gbi_i=$(( _gbi_i + 1 ))
        done
      fi
    fi
    _gbi_lim=$_gbi_plen; [ "$_gbi_lim" -gt "$_gbi_npix" ] && _gbi_lim=$_gbi_npix
    _gbi_i=0
    while [ "$_gbi_i" -lt "$_gbi_lim" ]; do
      lget _gbi_vp "$_v2" "$_gbi_i"
      req_t "gfx/blit-indexed" "$_gbi_vp" I || return 1
      vget _gbi_ix "$_gbi_vp"
      eval "GFX_P_${GFX_FID}_${_gbi_i}=\$_gbi_pal_$(( _gbi_ix & 255 ))"
      _gbi_i=$(( _gbi_i + 1 ))
    done
    RET=$_v1; return 0
    ;;
  gfx/blit-rgb)
    ac 2 2 || return 1
    get_v12
    gfx_get_fb_sh "gfx/blit-rgb" "$_v1" || return 1
    _gbr_npix=$(( GFX_FW * GFX_FH ))
    vtype _gbr_t2 "$_v2"
    if [ "$_gbr_t2" = "L" ]; then
      llen _gbr_blen "$_v2"
      _gbr_lim=$(( _gbr_blen / 3 ))
      [ "$_gbr_lim" -gt "$_gbr_npix" ] && _gbr_lim=$_gbr_npix
      _gbr_i=0
      while [ "$_gbr_i" -lt "$_gbr_lim" ]; do
        lget _gbr_vr "$_v2" $(( _gbr_i * 3 ))
        lget _gbr_vg "$_v2" $(( _gbr_i * 3 + 1 ))
        lget _gbr_vb "$_v2" $(( _gbr_i * 3 + 2 ))
        req_t "gfx/blit-rgb" "$_gbr_vr" I || return 1
        req_t "gfx/blit-rgb" "$_gbr_vg" I || return 1
        req_t "gfx/blit-rgb" "$_gbr_vb" I || return 1
        vget _gbr_r "$_gbr_vr"; vget _gbr_g "$_gbr_vg"; vget _gbr_b "$_gbr_vb"
        eval "GFX_P_${GFX_FID}_${_gbr_i}=$(( ((_gbr_r & 255) << 24) | ((_gbr_g & 255) << 16) | ((_gbr_b & 255) << 8) | 255 ))"
        _gbr_i=$(( _gbr_i + 1 ))
      done
      RET=$_v1; return 0
    elif [ "$_gbr_t2" = "S" ]; then
      req_cap "fs-read" || return 1
      vget _gbr_p "$_v2"
      req_fsr "$_gbr_p" 1 || return 1
      if [ -z "$_gbr_p" ] || [ ! -r "$_gbr_p" ] || [ -d "$_gbr_p" ]; then
        rerr "gfx/blit-rgb: cannot read '$_gbr_p'"; return 1
      fi
      if ! command -v od >/dev/null 2>&1; then
        rerr "gfx/blit-rgb: requires 'od' utility in sh runtime"; return 1
      fi
      _gbr_max=$(( _gbr_npix * 3 ))
      _gbr_raw=$(od -An -v -tu1 -N "$_gbr_max" < "$_gbr_p" 2>/dev/null) || {
        rerr "gfx/blit-rgb: cannot read '$_gbr_p'"; return 1
      }
      _gbr_i=0; _gbr_c=0; _gbr_r=0; _gbr_g=0
      for _gbr_b in $_gbr_raw; do
        if [ "$_gbr_c" -eq 0 ]; then _gbr_r=$_gbr_b; _gbr_c=1
        elif [ "$_gbr_c" -eq 1 ]; then _gbr_g=$_gbr_b; _gbr_c=2
        else
          eval "GFX_P_${GFX_FID}_${_gbr_i}=$(( ((_gbr_r & 255) << 24) | ((_gbr_g & 255) << 16) | ((_gbr_b & 255) << 8) | 255 ))"
          _gbr_i=$(( _gbr_i + 1 )); _gbr_c=0
          [ "$_gbr_i" -ge "$_gbr_npix" ] && break
        fi
      done
      RET=$_v1; return 0
    else
      rerr "gfx/blit-rgb: expected RGB byte-list or file path string"; return 1
    fi
    ;;
  gfx/to-bmp)
    ac 1 1 || return 1
    get_v1; gfx_get_fb_sh "gfx/to-bmp" "$_v1" || return 1
    _gb_rb=$(( GFX_FW * 3 ))
    _gb_pad=$(( (4 - (_gb_rb % 4)) % 4 ))
    _gb_st=$(( _gb_rb + _gb_pad ))
    _gb_isz=$(( _gb_st * GFX_FH ))
    _gb_tot=$(( 54 + _gb_isz ))
    mkl; _gb_out=$RET
    # BITMAPFILEHEADER (14 bytes) + BITMAPINFOHEADER (40 bytes)
    for _b in 66 77 $(( _gb_tot % 256 )) $(( (_gb_tot / 256) % 256 )) $(( (_gb_tot / 65536) % 256 )) $(( (_gb_tot / 16777216) % 256 )) \
              0 0 0 0 54 0 0 0 \
              40 0 0 0 \
              $(( GFX_FW % 256 )) $(( (GFX_FW / 256) % 256 )) $(( (GFX_FW / 65536) % 256 )) $(( (GFX_FW / 16777216) % 256 )) \
              $(( GFX_FH % 256 )) $(( (GFX_FH / 256) % 256 )) $(( (GFX_FH / 65536) % 256 )) $(( (GFX_FH / 16777216) % 256 )) \
              1 0 24 0 0 0 0 0 \
              $(( _gb_isz % 256 )) $(( (_gb_isz / 256) % 256 )) $(( (_gb_isz / 65536) % 256 )) $(( (_gb_isz / 16777216) % 256 )) \
              0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0; do
      lpushi "$_gb_out" "$_b"
    done
    _gb_y=$(( GFX_FH - 1 ))
    while [ "$_gb_y" -ge 0 ]; do
      _gb_x=0
      while [ "$_gb_x" -lt "$GFX_FW" ]; do
        eval "_gb_c=\$GFX_P_${GFX_FID}_$(( _gb_y * GFX_FW + _gb_x ))"
        lpushi "$_gb_out" $(( (_gb_c / 256) % 256 ))
        lpushi "$_gb_out" $(( (_gb_c / 65536) % 256 ))
        lpushi "$_gb_out" $(( (_gb_c / 16777216) % 256 ))
        _gb_x=$(( _gb_x + 1 ))
      done
      _gb_p=0; while [ "$_gb_p" -lt "$_gb_pad" ]; do lpushi "$_gb_out" 0; _gb_p=$(( _gb_p + 1 )); done
      _gb_y=$(( _gb_y - 1 ))
    done
    RET=$_gb_out; return 0
    ;;
  gfx/to-ppm)
    ac 1 1 || return 1
    get_v1; gfx_get_fb_sh "gfx/to-ppm" "$_v1" || return 1
    mkl; _gp_out=$RET
    _gp_hdr="P6
${GFX_FW} ${GFX_FH}
255
"
    _gp_rem=$_gp_hdr
    while [ -n "$_gp_rem" ]; do
      _gp_rr=${_gp_rem#?}; _gp_ch=${_gp_rem%"$_gp_rr"}; _gp_rem=$_gp_rr
      if [ -z "$_gp_ch" ]; then lpushi "$_gp_out" 10
      else lpushi "$_gp_out" "$(LC_ALL=C printf '%d' "'$_gp_ch")"; fi
    done
    _gp_n=$(( GFX_FW * GFX_FH )); _gp_i=0
    while [ "$_gp_i" -lt "$_gp_n" ]; do
      eval "_gp_c=\$GFX_P_${GFX_FID}_${_gp_i}"
      lpushi "$_gp_out" $(( (_gp_c / 16777216) % 256 ))
      lpushi "$_gp_out" $(( (_gp_c / 65536) % 256 ))
      lpushi "$_gp_out" $(( (_gp_c / 256) % 256 ))
      _gp_i=$(( _gp_i + 1 ))
    done
    RET=$_gp_out; return 0
    ;;
  gfx/to-ansi)
    ac 1 2 || return 1
    get_v1; gfx_get_fb_sh "gfx/to-ansi" "$_v1" || return 1
    _ga_mw=0; _ga_mh=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; vtype _ga_ot "$_v2"
      if [ "$_ga_ot" != "N" ]; then
        rt "$_v2" M || return 1
        if mget "$_v2" "max_w"; then _ga_v=$RET; vtype _t "$_ga_v"; [ "$_t" = "I" ] && vget _ga_mw "$_ga_v"; fi
        if mget "$_v2" "max_h"; then _ga_v=$RET; vtype _t "$_ga_v"; [ "$_t" = "I" ] && vget _ga_mh "$_ga_v"; fi
      fi
    fi
    gfx_encode_ansi_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_ga_mw" "$_ga_mh"
    mks "$RET"; return 0
    ;;
  gfx/open)
    req_cap "gui" || return 1
    ac 2 3 || return 1
    get_v12; rt "$_v1" I || return 1; rt "$_v2" I || return 1
    vget _gw "$_v1"; vget _gh "$_v2"
    if [ "$_gw" -lt 1 ] || [ "$_gh" -lt 1 ] || [ "$_gw" -gt 4096 ] || [ "$_gh" -gt 4096 ]; then
      rerr "gfx/open: invalid window size ${_gw}x${_gh}"; return 1
    fi
    _gt="shimu"; _gbk="auto"; _gsc=1
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; vtype _ot "$_v3"
      if [ "$_ot" != "N" ]; then
        rt "$_v3" M || return 1
        if mget "$_v3" "title"; then _ov=$RET; vtype _t "$_ov"; [ "$_t" = "S" ] && vget _gt "$_ov"; fi
        if mget "$_v3" "backend"; then _ov=$RET; vtype _t "$_ov"; [ "$_t" = "S" ] && vget _gbk "$_ov"; fi
        if mget "$_v3" "scale"; then _ov=$RET; vtype _t "$_ov"; if [ "$_t" = "I" ]; then vget _gsc "$_ov"; [ "$_gsc" -lt 1 ] && _gsc=1; [ "$_gsc" -gt 8 ] && _gsc=8; fi; fi
      fi
    fi
    case $_gbk in
    auto)
      if [ -t 0 ] && [ -t 1 ]; then _gbk="tty"; else _gbk="headless"; fi ;;
    headless|tty) ;;
    wayland|x11|cocoa|win32|web)
      rerr "gfx/open: backend '${_gbk}' requires compiled C99 runtime (run ./shimu --install or use headless/tty in --pure-sh)"; return 1 ;;
    *) rerr "gfx/open: unknown backend '${_gbk}'"; return 1 ;;
    esac
    if [ "$_gbk" = "tty" ]; then
      if ! [ -t 0 ] || ! [ -t 1 ]; then rerr "gfx/open: failed to open backend 'tty'"; return 1; fi
      if [ "${TTY_RAW_DEPTH:-0}" -eq 0 ]; then
        if command -v stty >/dev/null 2>&1; then
          TTY_SAVED_STTY=$(stty -g 2>/dev/null || true)
          [ -n "$TTY_SAVED_STTY" ] && TTY_HAS_STTY=1
          stty -echo -icanon -isig -ixon -icrnl min 0 time 0 2>/dev/null || true
        fi
        TTY_SEQ_A=1; TTY_SEQ_C=1; TTY_SEQ_K=1; TTY_SEQ_M=1
        printf '\033[?1049h\033[?25l\033[>3u\033[?1000h\033[?1002h\033[?1006h\033[2J\033[H'
        tty_raw_install_sigs_sh
      fi
      TTY_RAW_DEPTH=$((TTY_RAW_DEPTH + 1))
    fi
    _gwid=$GFX_NEXT_WIN_SH; GFX_NEXT_WIN_SH=$((GFX_NEXT_WIN_SH + 1))
    eval "GFX_W_U_${_gwid}=1; GFX_W_BK_${_gwid}=\$_gbk; GFX_W_W_${_gwid}=$_gw; GFX_W_H_${_gwid}=$_gh; GFX_W_T_${_gwid}=\$_gt; GFX_W_QH_${_gwid}=0; GFX_W_QT_${_gwid}=0; GFX_W_DW_${_gwid}=$_gw; GFX_W_DH_${_gwid}=$_gh"
    mkm; _gwm=$RET
    mputi "$_gwm" "id" "$_gwid"; mputs "$_gwm" "backend" "$_gbk"
    mputi "$_gwm" "w" "$_gw"; mputi "$_gwm" "h" "$_gh"; mputi "$_gwm" "scale" "$_gsc"; mputs "$_gwm" "title" "$_gt"
    RET=$_gwm; return 0
    ;;
  gfx/present)
    req_cap "gui" || return 1
    ac 2 2 || return 1
    get_v12
    gfx_get_win_sh "gfx/present" "$_v1" || return 1
    gfx_get_fb_sh "gfx/present" "$_v2" || return 1
    if [ "$GFX_WBK" = "tty" ]; then
      _gt_c=${COLUMNS:-80}; _gt_r=${LINES:-24}
      _gt_dw=$GFX_FW; [ "$_gt_dw" -gt "$_gt_c" ] && _gt_dw=$_gt_c
      _gt_dh=$GFX_FH; [ "$_gt_dh" -gt $(( _gt_r * 2 )) ] && _gt_dh=$(( _gt_r * 2 ))
      eval "GFX_W_DW_${GFX_WID}=$_gt_dw; GFX_W_DH_${GFX_WID}=$_gt_dh"
      gfx_encode_ansi_sh "$GFX_FID" "$GFX_FW" "$GFX_FH" "$_gt_c" "$_gt_r"
      printf '\033[H%s' "$RET"
    fi
    RET=$V_TRUE; return 0
    ;;
  gfx/push-event)
    req_cap "gui" || return 1
    ac 2 2 || return 1
    get_v12
    gfx_get_win_sh "gfx/push-event" "$_v1" || return 1
    if ! gfx_norm_event_sh "$_v2"; then
      rerr "gfx/push-event: expected event map with type mouse|key|resize|close"; return 1
    fi
    _gpe_ev=$RET
    eval "_gpe_qt=\$GFX_W_QT_${GFX_WID}"
    eval "GFX_WQ_${GFX_WID}_${_gpe_qt}=$_gpe_ev; GFX_W_QT_${GFX_WID}=$(( _gpe_qt + 1 ))"
    RET=$V_TRUE; return 0
    ;;
  gfx/poll-event)
    req_cap "gui" || return 1
    ac 1 2 || return 1
    get_v1
    gfx_get_win_sh "gfx/poll-event" "$_v1" || return 1
    _gpo_ms=0
    if [ "$_ac" -eq 2 ]; then lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _gpo_ms "$_v2"; fi
    eval "_gpo_qh=\$GFX_W_QH_${GFX_WID}; _gpo_qt=\$GFX_W_QT_${GFX_WID}"
    if [ "$_gpo_qh" -lt "$_gpo_qt" ]; then
      eval "RET=\$GFX_WQ_${GFX_WID}_${_gpo_qh}; GFX_W_QH_${GFX_WID}=$(( _gpo_qh + 1 ))"
      return 0
    fi
    if [ "$GFX_WBK" = "tty" ]; then
      tty_read_event_sh "$_gpo_ms" "$_benv"
      _gte_ev=$RET
      if mget _gte_tv "$_gte_ev" "type"; then
        vget _gte_ts "$_gte_tv"
        if [ "$_gte_ts" = "timeout" ]; then RET=$V_NIL; return 0; fi
        if [ "$_gte_ts" = "eof" ]; then mkm; mputs "$RET" "type" "close"; return 0; fi
        RET=$_gte_ev; return 0
      fi
    fi
    RET=$V_NIL; return 0
    ;;
  gfx/set-title)
    req_cap "gui" || return 1
    ac 2 2 || return 1
    get_v12
    gfx_get_win_sh "gfx/set-title" "$_v1" || return 1
    rt "$_v2" S || return 1
    vget _gst_t "$_v2"
    eval "GFX_W_T_${GFX_WID}=\$_gst_t"
    [ "$GFX_WBK" = "tty" ] && printf '\033]0;%s\007' "$_gst_t"
    RET=$V_TRUE; return 0
    ;;
  gfx/close)
    req_cap "gui" || return 1
    ac 1 1 || return 1
    get_v1; rt "$_v1" M || return 1
    if ! mget "$_v1" "id"; then rerr "gfx/close: invalid window handle"; return 1; fi; _gcl_iv=$RET
    rt "$_gcl_iv" I || return 1
    vget _gcl_id "$_gcl_iv"
    eval "_gcl_u=\${GFX_W_U_${_gcl_id}:-0}; _gcl_bk=\${GFX_W_BK_${_gcl_id}:-}"
    if [ "$_gcl_u" -eq 1 ]; then
      if [ "$_gcl_bk" = "tty" ] && [ "${TTY_RAW_DEPTH:-0}" -gt 0 ]; then
        TTY_RAW_DEPTH=$((TTY_RAW_DEPTH - 1))
        if [ "$TTY_RAW_DEPTH" -eq 0 ]; then
          TTY_RAW_DEPTH=1; tty_raw_restore_sh; tty_raw_restore_sigs_sh
        fi
      fi
      eval "GFX_W_U_${_gcl_id}=0"
    fi
    RET=$V_TRUE; return 0
    ;;
  gfx/loop)
    req_cap "gui" || return 1
    ac 3 3 || return 1
    get_v12; lget _v3 "$_al" 2
    gfx_get_win_sh "gfx/loop" "$_v1" || return 1
    rt "$_v2" I || return 1; vget _gl_fps "$_v2"
    if [ "$_gl_fps" -lt 1 ] || [ "$_gl_fps" -gt 240 ]; then rerr "gfx/loop: fps must be 1..240"; return 1; fi
    vtype _gl_ft "$_v3"
    if [ "$_gl_ft" != "F" ] && [ "$_gl_ft" != "P" ]; then rerr "gfx/loop: expected callable step function"; return 1; fi
    _gl_wid=$GFX_WID; _gl_fn=$_v3; _gl_f=0
    push_sp
    while :; do
      eval "_gl_u=\${GFX_W_U_${_gl_wid}:-0}"
      [ "$_gl_u" -ne 1 ] && break
      mki "$_gl_f"; _gl_fa=$RET
      mkl; lpush "$RET" "$_gl_fa"; _gl_al=$RET
      eval "F${SP}_glw=\$_gl_wid; F${SP}_glfn=\$_gl_fn; F${SP}_glf=\$_gl_f"
      callv "$_gl_fn" "$_gl_al" "$_benv"
      _gl_rc=$?; _gl_rv=$RET
      eval "_gl_wid=\$F${SP}_glw; _gl_fn=\$F${SP}_glfn; _gl_f=\$F${SP}_glf"
      if [ "$_gl_rc" -ne 0 ] || [ "$ERR" -ne 0 ] || [ "$CTRL" -ne 0 ]; then pop_sp; return $((ERR != 0 || _gl_rc != 0)); fi
      _gl_f=$((_gl_f + 1))
      if ! is_truthy "$_gl_rv"; then break; fi
    done
    pop_sp
    mki "$_gl_f"; return 0
    ;;
  *) return 127 ;;
  esac
}
