# @doc-module Terminal, Visual & Desktop Interfaces
# @doc-desc Pure-core ANSI SGR styling/width, Unicode sparklines & horizontal bar charts, Hiccup SVG/XML rendering, interactive TTY prompts/menus, and capability-gated desktop clipboard/notifications/URL opener.
# @doc-c-peer src/c/29e_builtins_ui.c
#
# @doc-group ANSI Styling, Terminal Charts & SVG Rendering
# @doc-note Pure-core ANSI color/style formatting, escape stripping, UTF-8/wide-char display width, Unicode sparklines, aligned horizontal bar charts, and XML-escaped Hiccup SVG/HTML rendering.
# @doc-fns ansi/style ansi/strip ansi/width ansi/truncate ansi/pad-right ansi/pad-left chart/sparkline chart/bar svg/render
# @doc-example (list (chart/sparkline (list 1 3 7 4 9)) (svg/render (list "svg" (map "width" 10))))
#
# @doc-group Interactive Terminal (TTY) I/O
# @doc-note Pure-core TTY detection, terminal dimensions (with $COLUMNS/$LINES fallback), and stderr-prompted interactive line input, yes/no confirmation, and 1-based/text menu selection.
# @doc-fns tty/isatty? tty/size tty/prompt tty/prompt-secret tty/confirm tty/select
# @doc-example (tty/size)
#
# @doc-group Desktop Integration (Clipboard, Notify, Open)
# @doc-note Capability-gated (desktop) host UI hooks for clipboard read/write, desktop notifications, and opening http/https/mailto URIs or --fs-root-jailed paths. Honestly unavailable in headless environments.
# @doc-fns ui/clip-get ui/clip-set ui/notify ui/open
# @doc-example (sys/cap? "desktop")
# ---- Axis 5 Human, Terminal & Visual Interfaces: ANSI, Charts, SVG, TTY & Desktop ----
UI_READY=0

ui_init_sh() {
  [ "${UI_READY:-0}" -eq 1 ] && return 0
  UI_ESC=$(printf '\033')
  UI_BEL=$(printf '\007')
  UISP_0=$(printf '\342\226\201')
  UISP_1=$(printf '\342\226\202')
  UISP_2=$(printf '\342\226\203')
  UISP_3=$(printf '\342\226\204')
  UISP_4=$(printf '\342\226\205')
  UISP_5=$(printf '\342\226\206')
  UISP_6=$(printf '\342\226\207')
  UISP_7=$(printf '\342\226\210')
  UI_READY=1
}

ansi_style_code_sh() {
  case $1 in
  bold) RET=1 ;; dim) RET=2 ;; italic) RET=3 ;; underline) RET=4 ;;
  blink) RET=5 ;; inverse) RET=7 ;; strike) RET=9 ;;
  black) RET=30 ;; red) RET=31 ;; green) RET=32 ;; yellow) RET=33 ;;
  blue) RET=34 ;; magenta) RET=35 ;; cyan) RET=36 ;; white) RET=37 ;;
  bright-black) RET=90 ;; bright-red) RET=91 ;; bright-green) RET=92 ;; bright-yellow) RET=93 ;;
  bright-blue) RET=94 ;; bright-magenta) RET=95 ;; bright-cyan) RET=96 ;; bright-white) RET=97 ;;
  bg-black) RET=40 ;; bg-red) RET=41 ;; bg-green) RET=42 ;; bg-yellow) RET=43 ;;
  bg-blue) RET=44 ;; bg-magenta) RET=45 ;; bg-cyan) RET=46 ;; bg-white) RET=47 ;;
  bg-bright-black) RET=100 ;; bg-bright-red) RET=101 ;; bg-bright-green) RET=102 ;; bg-bright-yellow) RET=103 ;;
  bg-bright-blue) RET=104 ;; bg-bright-magenta) RET=105 ;; bg-bright-cyan) RET=106 ;; bg-bright-white) RET=107 ;;
  *) return 1 ;;
  esac
  return 0
}

ansi_strip_sh() {
  # ansi_strip_sh <str> -> RET=plain str, sets ANSB_0..{ANSB_N-1} bytes & ANSO_0..{ANSB_N-1} ords
  ui_init_sh
  _as_s=$1; _as_n=0
  while [ -n "$_as_s" ]; do
    _as_r=${_as_s#?}; _as_c=${_as_s%"$_as_r"}; _as_s=$_as_r
    ord_byte_sh "$_as_c"
    eval "UIB_${_as_n}=\$_as_c; UIO_${_as_n}=\$RET"
    _as_n=$((_as_n + 1))
  done
  _as_i=0; _as_out=""; ANSB_N=0
  while [ "$_as_i" -lt "$_as_n" ]; do
    eval "_as_b=\$UIO_${_as_i}; _as_ch=\$UIB_${_as_i}"
    if [ "$_as_b" -eq 27 ] && [ $((_as_i + 1)) -lt "$_as_n" ]; then
      eval "_as_nb=\$UIO_$((_as_i + 1))"
      if [ "$_as_nb" -eq 91 ]; then
        _as_i=$((_as_i + 2))
        while [ "$_as_i" -lt "$_as_n" ]; do
          eval "_as_tb=\$UIO_${_as_i}"
          [ "$_as_tb" -ge 48 ] && [ "$_as_tb" -le 63 ] || break
          _as_i=$((_as_i + 1))
        done
        while [ "$_as_i" -lt "$_as_n" ]; do
          eval "_as_tb=\$UIO_${_as_i}"
          [ "$_as_tb" -ge 32 ] && [ "$_as_tb" -le 47 ] || break
          _as_i=$((_as_i + 1))
        done
        if [ "$_as_i" -lt "$_as_n" ]; then
          eval "_as_tb=\$UIO_${_as_i}"
          [ "$_as_tb" -ge 64 ] && [ "$_as_tb" -le 126 ] && _as_i=$((_as_i + 1))
        fi
        continue
      elif [ "$_as_nb" -eq 93 ]; then
        _as_i=$((_as_i + 2))
        while [ "$_as_i" -lt "$_as_n" ]; do
          eval "_as_tb=\$UIO_${_as_i}"
          if [ "$_as_tb" -eq 7 ]; then _as_i=$((_as_i + 1)); break; fi
          if [ "$_as_tb" -eq 27 ] && [ $((_as_i + 1)) -lt "$_as_n" ]; then
            eval "_as_tb2=\$UIO_$((_as_i + 1))"
            if [ "$_as_tb2" -eq 92 ]; then _as_i=$((_as_i + 2)); break; fi
          fi
          _as_i=$((_as_i + 1))
        done
        continue
      elif [ "$_as_nb" -ge 40 ] && [ "$_as_nb" -le 43 ] && [ $((_as_i + 2)) -lt "$_as_n" ]; then
        _as_i=$((_as_i + 3))
        continue
      elif [ "$_as_nb" -ge 48 ] && [ "$_as_nb" -le 126 ]; then
        _as_i=$((_as_i + 2))
        continue
      fi
    fi
    _as_out="${_as_out}${_as_ch}"
    eval "ANSO_${ANSB_N}=\$_as_b"
    ANSB_N=$((ANSB_N + 1))
    _as_i=$((_as_i + 1))
  done
  RET=$_as_out
}

cp_disp_width_sh() {
  _cw=$1
  if [ "$_cw" -lt 32 ] || [ "$_cw" -eq 127 ] || { [ "$_cw" -ge 128 ] && [ "$_cw" -le 159 ]; }; then RET=0; return 0; fi
  if { [ "$_cw" -ge 768 ] && [ "$_cw" -le 879 ]; } ||
     { [ "$_cw" -ge 1425 ] && [ "$_cw" -le 1469 ]; } || [ "$_cw" -eq 1471 ] ||
     [ "$_cw" -eq 1473 ] || [ "$_cw" -eq 1474 ] || [ "$_cw" -eq 1476 ] || [ "$_cw" -eq 1477 ] || [ "$_cw" -eq 1479 ] ||
     { [ "$_cw" -ge 1552 ] && [ "$_cw" -le 1562 ]; } || { [ "$_cw" -ge 1611 ] && [ "$_cw" -le 1631 ]; } ||
     [ "$_cw" -eq 1648 ] || { [ "$_cw" -ge 1750 ] && [ "$_cw" -le 1756 ]; } ||
     { [ "$_cw" -ge 1759 ] && [ "$_cw" -le 1764 ]; } || [ "$_cw" -eq 1767 ] || [ "$_cw" -eq 1768 ] ||
     { [ "$_cw" -ge 1770 ] && [ "$_cw" -le 1773 ]; } ||
     { [ "$_cw" -ge 2304 ] && [ "$_cw" -le 2306 ]; } || [ "$_cw" -eq 2362 ] || [ "$_cw" -eq 2364 ] ||
     { [ "$_cw" -ge 2369 ] && [ "$_cw" -le 2376 ]; } || [ "$_cw" -eq 2381 ] ||
     { [ "$_cw" -ge 2385 ] && [ "$_cw" -le 2391 ]; } || [ "$_cw" -eq 2402 ] || [ "$_cw" -eq 2403 ] ||
     [ "$_cw" -eq 3633 ] || { [ "$_cw" -ge 3636 ] && [ "$_cw" -le 3642 ]; } ||
     { [ "$_cw" -ge 3655 ] && [ "$_cw" -le 3662 ]; } ||
     { [ "$_cw" -ge 6832 ] && [ "$_cw" -le 6911 ]; } ||
     { [ "$_cw" -ge 7616 ] && [ "$_cw" -le 7679 ]; } ||
     { [ "$_cw" -ge 8203 ] && [ "$_cw" -le 8205 ]; } ||
     { [ "$_cw" -ge 8400 ] && [ "$_cw" -le 8447 ]; } ||
     { [ "$_cw" -ge 65024 ] && [ "$_cw" -le 65039 ]; } ||
     { [ "$_cw" -ge 65056 ] && [ "$_cw" -le 65071 ]; } ||
     [ "$_cw" -eq 65279 ]; then
    RET=0; return 0
  fi
  if { [ "$_cw" -ge 4352 ] && [ "$_cw" -le 4447 ]; } ||
     [ "$_cw" -eq 8986 ] || [ "$_cw" -eq 8987 ] || { [ "$_cw" -ge 9193 ] && [ "$_cw" -le 9196 ]; } ||
     [ "$_cw" -eq 9200 ] || [ "$_cw" -eq 9203 ] || [ "$_cw" -eq 9725 ] || [ "$_cw" -eq 9726 ] ||
     [ "$_cw" -eq 9748 ] || [ "$_cw" -eq 9749 ] || { [ "$_cw" -ge 9800 ] && [ "$_cw" -le 9811 ]; } ||
     [ "$_cw" -eq 9855 ] || [ "$_cw" -eq 9875 ] || [ "$_cw" -eq 9889 ] || [ "$_cw" -eq 9898 ] || [ "$_cw" -eq 9899 ] ||
     [ "$_cw" -eq 9917 ] || [ "$_cw" -eq 9918 ] || [ "$_cw" -eq 9924 ] || [ "$_cw" -eq 9925 ] || [ "$_cw" -eq 9934 ] ||
     [ "$_cw" -eq 9940 ] || [ "$_cw" -eq 9962 ] || [ "$_cw" -eq 9970 ] || [ "$_cw" -eq 9971 ] || [ "$_cw" -eq 9973 ] ||
     [ "$_cw" -eq 9978 ] || [ "$_cw" -eq 9981 ] || [ "$_cw" -eq 9989 ] || [ "$_cw" -eq 9994 ] || [ "$_cw" -eq 9995 ] ||
     [ "$_cw" -eq 10024 ] || [ "$_cw" -eq 10060 ] || [ "$_cw" -eq 10062 ] || { [ "$_cw" -ge 10067 ] && [ "$_cw" -le 10069 ]; } ||
     [ "$_cw" -eq 10071 ] || { [ "$_cw" -ge 10133 ] && [ "$_cw" -le 10135 ]; } || [ "$_cw" -eq 10160 ] || [ "$_cw" -eq 10175 ] ||
     [ "$_cw" -eq 11035 ] || [ "$_cw" -eq 11036 ] || [ "$_cw" -eq 11088 ] || [ "$_cw" -eq 11093 ] ||
     { [ "$_cw" -ge 11904 ] && [ "$_cw" -le 42191 ]; } ||
     { [ "$_cw" -ge 44032 ] && [ "$_cw" -le 55203 ]; } ||
     { [ "$_cw" -ge 63744 ] && [ "$_cw" -le 64255 ]; } ||
     { [ "$_cw" -ge 65040 ] && [ "$_cw" -le 65049 ]; } ||
     { [ "$_cw" -ge 65072 ] && [ "$_cw" -le 65135 ]; } ||
     { [ "$_cw" -ge 65281 ] && [ "$_cw" -le 65376 ]; } ||
     { [ "$_cw" -ge 65504 ] && [ "$_cw" -le 65510 ]; } ||
     { [ "$_cw" -ge 127744 ] && [ "$_cw" -le 129791 ]; } ||
     { [ "$_cw" -ge 131072 ] && [ "$_cw" -le 262141 ]; }; then
    RET=2; return 0
  fi
  RET=1
}

ansi_width_sh() {
  ansi_strip_sh "$1"
  _aw_i=0; _aw_w=0
  while [ "$_aw_i" -lt "$ANSB_N" ]; do
    eval "_aw_b0=\$ANSO_${_aw_i}"
    if [ "$_aw_b0" -lt 128 ]; then
      cp_disp_width_sh "$_aw_b0"; _aw_w=$((_aw_w + RET)); _aw_i=$((_aw_i + 1))
    elif [ $((_aw_b0 & 224)) -eq 192 ] && [ $((_aw_i + 1)) -lt "$ANSB_N" ]; then
      eval "_aw_b1=\$ANSO_$((_aw_i + 1))"
      if [ $((_aw_b1 & 192)) -eq 128 ]; then
        _aw_cp=$(( ((_aw_b0 & 31) << 6) | (_aw_b1 & 63) ))
        if [ "$_aw_cp" -ge 128 ]; then cp_disp_width_sh "$_aw_cp"; _aw_w=$((_aw_w + RET)); else _aw_w=$((_aw_w + 1)); fi
        _aw_i=$((_aw_i + 2))
      else
        _aw_w=$((_aw_w + 1)); _aw_i=$((_aw_i + 1))
      fi
    elif [ $((_aw_b0 & 240)) -eq 224 ] && [ $((_aw_i + 2)) -lt "$ANSB_N" ]; then
      eval "_aw_b1=\$ANSO_$((_aw_i + 1)); _aw_b2=\$ANSO_$((_aw_i + 2))"
      if [ $((_aw_b1 & 192)) -eq 128 ] && [ $((_aw_b2 & 192)) -eq 128 ]; then
        _aw_cp=$(( ((_aw_b0 & 15) << 12) | ((_aw_b1 & 63) << 6) | (_aw_b2 & 63) ))
        if [ "$_aw_cp" -ge 2048 ]; then cp_disp_width_sh "$_aw_cp"; _aw_w=$((_aw_w + RET)); else _aw_w=$((_aw_w + 1)); fi
        _aw_i=$((_aw_i + 3))
      else
        _aw_w=$((_aw_w + 1)); _aw_i=$((_aw_i + 1))
      fi
    elif [ $((_aw_b0 & 248)) -eq 240 ] && [ $((_aw_i + 3)) -lt "$ANSB_N" ]; then
      eval "_aw_b1=\$ANSO_$((_aw_i + 1)); _aw_b2=\$ANSO_$((_aw_i + 2)); _aw_b3=\$ANSO_$((_aw_i + 3))"
      if [ $((_aw_b1 & 192)) -eq 128 ] && [ $((_aw_b2 & 192)) -eq 128 ] && [ $((_aw_b3 & 192)) -eq 128 ]; then
        _aw_cp=$(( ((_aw_b0 & 7) << 18) | ((_aw_b1 & 63) << 12) | ((_aw_b2 & 63) << 6) | (_aw_b3 & 63) ))
        if [ "$_aw_cp" -ge 65536 ] && [ "$_aw_cp" -le 1114111 ]; then cp_disp_width_sh "$_aw_cp"; _aw_w=$((_aw_w + RET)); else _aw_w=$((_aw_w + 1)); fi
        _aw_i=$((_aw_i + 4))
      else
        _aw_w=$((_aw_w + 1)); _aw_i=$((_aw_i + 1))
      fi
    else
      _aw_w=$((_aw_w + 1)); _aw_i=$((_aw_i + 1))
    fi
  done
  _aw_i=0
  while [ "$_aw_i" -lt "$ANSB_N" ]; do
    unset "ANSO_${_aw_i}"
    _aw_i=$((_aw_i + 1))
  done
  ANSB_N=0
  RET=$_aw_w
}

xml_valid_name_sh() {
  # xml_valid_name_sh <str> <allow_colon_first: 0|1>
  _xn_s=$1; _xn_cf=$2
  [ -z "$_xn_s" ] && return 1
  _xn_r=${_xn_s#?}; _xn_c0=${_xn_s%"$_xn_r"}
  case $_xn_c0 in
  [A-Za-z_]) ;;
  ':') [ "$_xn_cf" -eq 1 ] || return 1 ;;
  *) ord_byte_sh "$_xn_c0"; [ "$RET" -ge 128 ] || return 1 ;;
  esac
  while [ -n "$_xn_r" ]; do
    _xn_r2=${_xn_r#?}; _xn_ch=${_xn_r%"$_xn_r2"}; _xn_r=$_xn_r2
    case $_xn_ch in
    [A-Za-z0-9_.:-]) ;;
    *) ord_byte_sh "$_xn_ch"; [ "$RET" -ge 128 ] || return 1 ;;
    esac
  done
  return 0
}

xml_esc_sh() {
  # xml_esc_sh <str> <is_attr: 0|1> -> RET
  _xe_s=$1; _xe_a=$2; _xe_o=""
  while [ -n "$_xe_s" ]; do
    _xe_r=${_xe_s#?}; _xe_c=${_xe_s%"$_xe_r"}; _xe_s=$_xe_r
    case $_xe_c in
    '&') _xe_o="${_xe_o}&amp;" ;;
    '<') _xe_o="${_xe_o}&lt;" ;;
    '>') _xe_o="${_xe_o}&gt;" ;;
    "$CR") _xe_o="${_xe_o}&#13;" ;;
    "$NL") if [ "$_xe_a" -eq 1 ]; then _xe_o="${_xe_o}&#10;"; else _xe_o="${_xe_o}${_xe_c}"; fi ;;
    "$TAB") if [ "$_xe_a" -eq 1 ]; then _xe_o="${_xe_o}&#9;"; else _xe_o="${_xe_o}${_xe_c}"; fi ;;
    '"') if [ "$_xe_a" -eq 1 ]; then _xe_o="${_xe_o}&quot;"; else _xe_o="${_xe_o}\""; fi ;;
    "'") if [ "$_xe_a" -eq 1 ]; then _xe_o="${_xe_o}&#39;"; else _xe_o="${_xe_o}'"; fi ;;
    *) _xe_o="${_xe_o}${_xe_c}" ;;
    esac
  done
  RET=$_xe_o
}

svg_render_node_sh() {
  # svg_render_node_sh <node_vid> <depth> -> appends to SVG_OUT, 0 ok else 1 error
  if [ "$2" -gt 128 ]; then rerr "svg/render: recursion depth exceeded"; return 1; fi
  vtype _sr_t "$1"
  case $_sr_t in
  N) return 0 ;;
  S) vget _sr_s "$1"; xml_esc_sh "$_sr_s" 0; SVG_OUT="${SVG_OUT}${RET}"; return 0 ;;
  I) vget _sr_i "$1"; SVG_OUT="${SVG_OUT}${_sr_i}"; return 0 ;;
  B) vget _sr_b "$1"; if [ "$_sr_b" -eq 1 ]; then SVG_OUT="${SVG_OUT}true"; else SVG_OUT="${SVG_OUT}false"; fi; return 0 ;;
  L) ;;
  *) rerr "svg/render: expected element list (tag ...) or scalar node"; return 1 ;;
  esac
  llen _sr_ln "$1"
  if [ "$_sr_ln" -eq 0 ]; then rerr "svg/render: expected element list (tag ...) or scalar node"; return 1; fi
  lget _sr_tv "$1" 0; vtype _sr_tt "$_sr_tv"
  if [ "$_sr_tt" != "S" ]; then rerr "svg/render: expected element list (tag ...) or scalar node"; return 1; fi
  vget _sr_tag "$_sr_tv"
  if ! xml_valid_name_sh "$_sr_tag" 1; then rerr "svg/render: invalid tag name '$_sr_tag'"; return 1; fi
  SVG_OUT="${SVG_OUT}<${_sr_tag}"
  _sr_cs=1
  if [ "$_sr_ln" -ge 2 ]; then
    lget _sr_m "$1" 1; vtype _sr_mt "$_sr_m"
    if [ "$_sr_mt" = "M" ]; then
      _sr_cs=2
      eval "_sr_an=\$VM_${_sr_m}"
      _sr_ai=0
      while [ "$_sr_ai" -lt "$_sr_an" ]; do
        eval "SGA_K_${_sr_ai}=\$VMK_${_sr_m}_${_sr_ai}; SGA_V_${_sr_ai}=\$VMV_${_sr_m}_${_sr_ai}"
        _sr_ai=$((_sr_ai + 1))
      done
      # Insertion sort attrs by key
      _sr_si=1
      while [ "$_sr_si" -lt "$_sr_an" ]; do
        eval "_sr_sk=\$SGA_K_${_sr_si}; _sr_sv=\$SGA_V_${_sr_si}"
        _sr_sj=$((_sr_si - 1))
        while [ "$_sr_sj" -ge 0 ]; do
          eval "_sr_jk=\$SGA_K_${_sr_sj}; _sr_jv=\$SGA_V_${_sr_sj}"
          str_cmp "$_sr_jk" "$_sr_sk"
          if [ "$RET" -gt 0 ]; then
            eval "SGA_K_$((_sr_sj + 1))=\$_sr_jk; SGA_V_$((_sr_sj + 1))=\$_sr_jv"
            _sr_sj=$((_sr_sj - 1))
          else
            break
          fi
        done
        eval "SGA_K_$((_sr_sj + 1))=\$_sr_sk; SGA_V_$((_sr_sj + 1))=\$_sr_sv"
        _sr_si=$((_sr_si + 1))
      done
      _sr_ai=0
      while [ "$_sr_ai" -lt "$_sr_an" ]; do
        eval "_sr_ak=\$SGA_K_${_sr_ai}; _sr_av=\$SGA_V_${_sr_ai}"
        if ! xml_valid_name_sh "$_sr_ak" 1; then rerr "svg/render: invalid attribute name '$_sr_ak'"; return 1; fi
        vtype _sr_avt "$_sr_av"
        if [ "$_sr_avt" = "N" ]; then
          _sr_ai=$((_sr_ai + 1)); continue
        elif [ "$_sr_avt" = "B" ]; then
          vget _sr_ab "$_sr_av"
          if [ "$_sr_ab" -eq 0 ]; then _sr_ai=$((_sr_ai + 1)); continue; fi
          SVG_OUT="${SVG_OUT} ${_sr_ak}=\"true\""
        elif [ "$_sr_avt" = "S" ]; then
          vget _sr_as "$_sr_av"; xml_esc_sh "$_sr_as" 1
          SVG_OUT="${SVG_OUT} ${_sr_ak}=\"${RET}\""
        elif [ "$_sr_avt" = "I" ]; then
          vget _sr_aiv "$_sr_av"
          SVG_OUT="${SVG_OUT} ${_sr_ak}=\"${_sr_aiv}\""
        else
          rerr "svg/render: attribute values must be scalar (str, int, bool, nil)"; return 1
        fi
        _sr_ai=$((_sr_ai + 1))
      done
    fi
  fi
  _sr_hc=0; _sr_ci=$_sr_cs
  while [ "$_sr_ci" -lt "$_sr_ln" ]; do
    lget _sr_ch "$1" "$_sr_ci"
    vtype _sr_cht "$_sr_ch"
    if [ "$_sr_cht" != "N" ]; then _sr_hc=1; break; fi
    _sr_ci=$((_sr_ci + 1))
  done
  if [ "$_sr_hc" -eq 0 ]; then
    SVG_OUT="${SVG_OUT}/>"; return 0
  fi
  SVG_OUT="${SVG_OUT}>"
  eval "SR_${2}_tag=\$_sr_tag; SR_${2}_ln=\$_sr_ln; SR_${2}_i=\$_sr_cs"
  while :; do
    eval "_sr_ci=\$SR_${2}_i; _sr_ln=\$SR_${2}_ln"
    if [ "$_sr_ci" -ge "$_sr_ln" ]; then break; fi
    eval "SR_${2}_i=\$((_sr_ci + 1))"
    lget _sr_ch "$1" "$_sr_ci"
    svg_render_node_sh "$_sr_ch" $(( $2 + 1 )) || return 1
  done
  eval "_sr_tag=\$SR_${2}_tag"
  SVG_OUT="${SVG_OUT}</${_sr_tag}>"
  return 0
}

tty_read_line_sh() {
  # tty_read_line_sh <env_id> -> RET=line (no \r), TTY_EOF=0|1; returns 1 on trap error
  read_line_eintr_sh 0 "$1" || return 1
  _trl_s=$RET
  if [ "$RL_EOF" -eq 1 ] && [ -z "$_trl_s" ]; then
    TTY_EOF=1
  else
    TTY_EOF=0
  fi
  case $_trl_s in
  *"$CR") _trl_s=${_trl_s%"$CR"} ;;
  esac
  RET=$_trl_s
  return 0
}

call_builtin_ui() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  # ---- ANSI Terminal Styling (pure-core) ----
  ansi/style)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" S || return 1
    ui_init_sh
    vget _as_txt "$_v1"
    vtype _as_st "$_v2"
    _as_codes=""
    if [ "$_as_st" = "S" ]; then
      vget _as_sn "$_v2"
      ansi_style_code_sh "$_as_sn" || { rerr "ansi/style: unknown style '$_as_sn'"; return 1; }
      _as_codes=$RET
    elif [ "$_as_st" = "L" ]; then
      llen _as_ln "$_v2"
      if [ "$_as_ln" -eq 0 ]; then RET=$_v1; return 0; fi
      _as_i=0
      while [ "$_as_i" -lt "$_as_ln" ]; do
        lget _as_el "$_v2" "$_as_i"
        req_t "ansi/style" "$_as_el" "S" || return 1
        vget _as_sn "$_as_el"
        ansi_style_code_sh "$_as_sn" || { rerr "ansi/style: unknown style '$_as_sn'"; return 1; }
        if [ -z "$_as_codes" ]; then _as_codes=$RET; else _as_codes="${_as_codes};${RET}"; fi
        _as_i=$((_as_i + 1))
      done
    else
      rerr "ansi/style: styles must be str or list of strs"; return 1
    fi
    mks "${UI_ESC}[${_as_codes}m${_as_txt}${UI_ESC}[0m"; return 0
    ;;
  ansi/strip)
    r1 S || return 1
    vget _as_t "$_v1"
    ansi_strip_sh "$_as_t"
    mks "$RET"; return 0
    ;;
  ansi/width)
    r1 S || return 1
    vget _aw_t "$_v1"
    ansi_width_sh "$_aw_t"
    mki "$RET"; return 0
    ;;
  ansi/truncate)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1; rt "$_v2" I || return 1
    vget2 _at_t "$_v1" _at_max "$_v2"
    _at_sfx="..."
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; rt "$_v3" S || return 1; vget _at_sfx "$_v3"
    fi
    if [ "$_at_max" -le 0 ]; then mks ""; return 0; fi
    ansi_width_sh "$_at_t"
    if [ "$RET" -le "$_at_max" ]; then RET=$_v1; return 0; fi
    ansi_width_sh "$_at_sfx"; _at_sw=$RET
    if [ "$_at_max" -gt "$_at_sw" ]; then
      _at_bgt=$((_at_max - _at_sw)); _at_src=$_at_t; _at_lim=$_at_bgt
    else
      _at_bgt=0; _at_src=$_at_sfx; _at_lim=$_at_max
    fi
    ui_init_sh
    _at_s=$_at_src; _at_n=0
    while [ -n "$_at_s" ]; do
      _at_r=${_at_s#?}; _at_c=${_at_s%"$_at_r"}; _at_s=$_at_r
      ord_byte_sh "$_at_c"
      eval "UIB_${_at_n}=\$_at_c; UIO_${_at_n}=\$RET"
      _at_n=$((_at_n + 1))
    done
    _at_i=0; _at_w=0; _at_out=""; _at_saw=0
    while [ "$_at_i" -lt "$_at_n" ]; do
      eval "_at_b=\$UIO_${_at_i}; _at_ch=\$UIB_${_at_i}"
      if [ "$_at_b" -eq 27 ] && [ $((_at_i + 1)) -lt "$_at_n" ]; then
        _at_st=$_at_i
        eval "_at_nb=\$UIO_$((_at_i + 1))"
        if [ "$_at_nb" -eq 91 ]; then
          _at_i=$((_at_i + 2))
          while [ "$_at_i" -lt "$_at_n" ]; do
            eval "_at_tb=\$UIO_${_at_i}"
            if [ "$_at_tb" -ge 64 ] && [ "$_at_tb" -le 126 ]; then _at_i=$((_at_i + 1)); break; fi
            _at_i=$((_at_i + 1))
          done
        elif [ "$_at_nb" -eq 93 ]; then
          _at_i=$((_at_i + 2))
          while [ "$_at_i" -lt "$_at_n" ]; do
            eval "_at_tb=\$UIO_${_at_i}"
            if [ "$_at_tb" -eq 7 ]; then _at_i=$((_at_i + 1)); break; fi
            if [ "$_at_tb" -eq 27 ] && [ $((_at_i + 1)) -lt "$_at_n" ]; then
              eval "_at_tb2=\$UIO_$((_at_i + 1))"
              if [ "$_at_tb2" -eq 92 ]; then _at_i=$((_at_i + 2)); break; fi
            fi
            _at_i=$((_at_i + 1))
          done
        elif [ "$_at_nb" -ge 48 ] && [ "$_at_nb" -le 126 ]; then
          _at_i=$((_at_i + 2))
        else
          _at_i=$((_at_i + 1))
        fi
        while [ "$_at_st" -lt "$_at_i" ]; do
          eval "_at_out=\"\${_at_out}\${UIB_${_at_st}}\""
          _at_st=$((_at_st + 1))
        done
        _at_saw=1
        continue
      fi
      _at_cl=1; _at_cw=1
      if [ "$_at_b" -lt 128 ]; then
        cp_disp_width_sh "$_at_b"; _at_cw=$RET
      elif [ $((_at_b & 224)) -eq 192 ] && [ $((_at_i + 1)) -lt "$_at_n" ]; then
        eval "_at_b1=\$UIO_$((_at_i + 1))"
        if [ $((_at_b1 & 192)) -eq 128 ]; then
          _at_cp=$(( ((_at_b & 31) << 6) | (_at_b1 & 63) ))
          _at_cl=2; if [ "$_at_cp" -ge 128 ]; then cp_disp_width_sh "$_at_cp"; _at_cw=$RET; else _at_cw=1; fi
        fi
      elif [ $((_at_b & 240)) -eq 224 ] && [ $((_at_i + 2)) -lt "$_at_n" ]; then
        eval "_at_b1=\$UIO_$((_at_i + 1)); _at_b2=\$UIO_$((_at_i + 2))"
        if [ $((_at_b1 & 192)) -eq 128 ] && [ $((_at_b2 & 192)) -eq 128 ]; then
          _at_cp=$(( ((_at_b & 15) << 12) | ((_at_b1 & 63) << 6) | (_at_b2 & 63) ))
          _at_cl=3; if [ "$_at_cp" -ge 2048 ]; then cp_disp_width_sh "$_at_cp"; _at_cw=$RET; else _at_cw=1; fi
        fi
      elif [ $((_at_b & 248)) -eq 240 ] && [ $((_at_i + 3)) -lt "$_at_n" ]; then
        eval "_at_b1=\$UIO_$((_at_i + 1)); _at_b2=\$UIO_$((_at_i + 2)); _at_b3=\$UIO_$((_at_i + 3))"
        if [ $((_at_b1 & 192)) -eq 128 ] && [ $((_at_b2 & 192)) -eq 128 ] && [ $((_at_b3 & 192)) -eq 128 ]; then
          _at_cp=$(( ((_at_b & 7) << 18) | ((_at_b1 & 63) << 12) | ((_at_b2 & 63) << 6) | (_at_b3 & 63) ))
          _at_cl=4; if [ "$_at_cp" -ge 65536 ] && [ "$_at_cp" -le 1114111 ]; then cp_disp_width_sh "$_at_cp"; _at_cw=$RET; else _at_cw=1; fi
        fi
      fi
      if [ $((_at_w + _at_cw)) -gt "$_at_lim" ]; then break; fi
      _at_k=0
      while [ "$_at_k" -lt "$_at_cl" ]; do
        eval "_at_out=\"\${_at_out}\${UIB_$((_at_i + _at_k))}\""
        _at_k=$((_at_k + 1))
      done
      _at_w=$((_at_w + _at_cw))
      _at_i=$((_at_i + _at_cl))
    done
    if [ "$_at_bgt" -gt 0 ] && [ -n "$_at_sfx" ]; then _at_out="${_at_out}${_at_sfx}"; fi
    if [ "$_at_saw" -eq 1 ]; then _at_out="${_at_out}${UI_ESC}[0m"; fi
    mks "$_at_out"; return 0
    ;;
  ansi/pad-right|ansi/pad-left)
    ac 2 3 || return 1
    get_v12
    rt "$_v1" S || return 1; rt "$_v2" I || return 1
    vget2 _ap_t "$_v1" _ap_w "$_v2"
    _ap_pad=" "
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; rt "$_v3" S || return 1; vget _ap_pad "$_v3"
    fi
    ansi_width_sh "$_ap_pad"; _ap_pw=$RET
    if [ "$_ap_pw" -le 0 ]; then
      rerr "${_bn}: pad string must have visible width >= 1"; return 1
    fi
    if [ "$_ap_w" -gt 16777216 ]; then rerr "${_bn}: width exceeds limit (16777216)"; return 1; fi
    ansi_width_sh "$_ap_t"; _ap_tw=$RET
    if [ "$_ap_tw" -ge "$_ap_w" ]; then RET=$_v1; return 0; fi
    _ap_need=$((_ap_w - _ap_tw))
    _ap_reps=$((_ap_need / _ap_pw))
    _ap_rem=$((_ap_need % _ap_pw))
    str_times_sh "$_ap_pad" "$_ap_reps"; _ap_fill=$RET
    _ap_k=0
    while [ "$_ap_k" -lt "$_ap_rem" ]; do _ap_fill="${_ap_fill} "; _ap_k=$((_ap_k + 1)); done
    if [ "$_bn" = "ansi/pad-left" ]; then mks "${_ap_fill}${_ap_t}"; else mks "${_ap_t}${_ap_fill}"; fi
    return 0
    ;;

  # ---- Terminal Unicode Charts (pure-core) ----
  chart/sparkline)
    r1 L || return 1
    ui_init_sh
    llen _sp_n "$_v1"
    if [ "$_sp_n" -eq 0 ]; then mks ""; return 0; fi
    _sp_i=0; _sp_mn=0; _sp_mx=0
    while [ "$_sp_i" -lt "$_sp_n" ]; do
      lget _sp_el "$_v1" "$_sp_i"
      req_t "chart/sparkline" "$_sp_el" "I" || return 1
      vget _sp_v "$_sp_el"
      eval "SPV_${_sp_i}=\$_sp_v"
      if [ "$_sp_i" -eq 0 ]; then _sp_mn=$_sp_v; _sp_mx=$_sp_v
      else
        [ "$_sp_v" -lt "$_sp_mn" ] && _sp_mn=$_sp_v
        [ "$_sp_v" -gt "$_sp_mx" ] && _sp_mx=$_sp_v
      fi
      _sp_i=$((_sp_i + 1))
    done
    _sp_out=""
    if [ "$_sp_mn" -eq "$_sp_mx" ]; then
      _sp_i=0
      while [ "$_sp_i" -lt "$_sp_n" ]; do _sp_out="${_sp_out}${UISP_0}"; _sp_i=$((_sp_i + 1)); done
    else
      _sp_hs=$(( (_sp_mx / 2) - (_sp_mn / 2) ))
      if [ "$_sp_hs" -gt 576460752303423487 ]; then _sp_big=1; _sp_smin=$((_sp_mn / 16)); _sp_smax=$((_sp_mx / 16))
      else _sp_big=0; _sp_smin=$_sp_mn; _sp_smax=$_sp_mx; fi
      _sp_span=$((_sp_smax - _sp_smin))
      _sp_i=0
      while [ "$_sp_i" -lt "$_sp_n" ]; do
        eval "_sp_v=\$SPV_${_sp_i}"
        [ "$_sp_big" -eq 1 ] && _sp_v=$((_sp_v / 16))
        if [ "$_sp_span" -gt 0 ]; then _sp_idx=$(( ((_sp_v - _sp_smin) * 7) / _sp_span )); else _sp_idx=0; fi
        [ "$_sp_idx" -lt 0 ] && _sp_idx=0
        [ "$_sp_idx" -gt 7 ] && _sp_idx=7
        eval "_sp_out=\"\${_sp_out}\${UISP_${_sp_idx}}\""
        _sp_i=$((_sp_i + 1))
      done
    fi
    mks "$_sp_out"; return 0
    ;;
  chart/bar)
    ac 1 2 || return 1
    get_v1
    rt "$_v1" L || return 1
    ui_init_sh
    _cb_w=30
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      rt "$_v2" I || return 1
      vget _cb_w "$_v2"
      if [ "$_cb_w" -lt 1 ] || [ "$_cb_w" -gt 200 ]; then rerr "chart/bar: width must be in 1..200"; return 1; fi
    fi
    llen _cb_n "$_v1"
    if [ "$_cb_n" -eq 0 ]; then mks ""; return 0; fi
    _cb_mlw=0; _cb_mv=0; _cb_i=0
    while [ "$_cb_i" -lt "$_cb_n" ]; do
      lget _cb_row "$_v1" "$_cb_i"
      vtype _cb_rt "$_cb_row"
      if [ "$_cb_rt" != "L" ]; then rerr "chart/bar: each item must be (label int)"; return 1; fi
      llen _cb_rl "$_cb_row"
      if [ "$_cb_rl" -ne 2 ]; then rerr "chart/bar: each item must be (label int)"; return 1; fi
      lget _cb_lv "$_cb_row" 0; lget _cb_vv "$_cb_row" 1
      vtype _cb_lt "$_cb_lv"; vtype _cb_vt "$_cb_vv"
      if [ "$_cb_lt" != "S" ] || [ "$_cb_vt" != "I" ]; then rerr "chart/bar: each item must be (label int)"; return 1; fi
      vget2 _cb_ls "$_cb_lv" _cb_vi "$_cb_vv"
      if [ "$_cb_vi" -lt 0 ]; then rerr "chart/bar: values must be >= 0"; return 1; fi
      ansi_width_sh "$_cb_ls"; _cb_lw=$RET
      eval "CBL_${_cb_i}=\$_cb_ls; CBLW_${_cb_i}=\$_cb_lw; CBV_${_cb_i}=\$_cb_vi"
      [ "$_cb_lw" -gt "$_cb_mlw" ] && _cb_mlw=$_cb_lw
      [ "$_cb_vi" -gt "$_cb_mv" ] && _cb_mv=$_cb_vi
      _cb_i=$((_cb_i + 1))
    done
    if [ "$_cb_mv" -gt 46116860184273879 ]; then _cb_big=1; _cb_smv=$((_cb_mv / 256))
    else _cb_big=0; _cb_smv=$_cb_mv; fi
    _cb_out=""; _cb_i=0
    while [ "$_cb_i" -lt "$_cb_n" ]; do
      [ "$_cb_i" -gt 0 ] && _cb_out="${_cb_out}${NL}"
      eval "_cb_ls=\$CBL_${_cb_i}; _cb_lw=\$CBLW_${_cb_i}; _cb_vi=\$CBV_${_cb_i}"
      _cb_out="${_cb_out}${_cb_ls}"
      _cb_p=$_cb_lw
      while [ "$_cb_p" -lt "$_cb_mlw" ]; do _cb_out="${_cb_out} "; _cb_p=$((_cb_p + 1)); done
      _cb_out="${_cb_out} | "
      if [ "$_cb_big" -eq 1 ]; then _cb_sv=$((_cb_vi / 256)); else _cb_sv=$_cb_vi; fi
      if [ "$_cb_smv" -gt 0 ]; then _cb_bl=$(( (_cb_sv * _cb_w) / _cb_smv )); else _cb_bl=0; fi
      _cb_b=0
      while [ "$_cb_b" -lt "$_cb_bl" ]; do _cb_out="${_cb_out}${UISP_7}"; _cb_b=$((_cb_b + 1)); done
      [ "$_cb_bl" -gt 0 ] && _cb_out="${_cb_out} "
      _cb_out="${_cb_out}${_cb_vi}"
      _cb_i=$((_cb_i + 1))
    done
    mks "$_cb_out"; return 0
    ;;

  # ---- Hiccup SVG / HTML Renderer (pure-core) ----
  svg/render)
    ac 1 1 || return 1
    get_v1
    SVG_OUT=""
    svg_render_node_sh "$_v1" 0 || return 1
    mks "$SVG_OUT"; return 0
    ;;

  # ---- TTY Introspection & Interactive Prompts (pure-core) ----
  tty/isatty?)
    ac 0 1 || return 1
    _ti_fd=1
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" S || return 1; vget _ti_s "$_v1"
      case $_ti_s in
      stdin) _ti_fd=0 ;; stdout) _ti_fd=1 ;; stderr) _ti_fd=2 ;;
      *) rerr "tty/isatty?: stream must be \"stdin\", \"stdout\", or \"stderr\""; return 1 ;;
      esac
    fi
    if [ -t "$_ti_fd" ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
    return 0
    ;;
  tty/size)
    ac 0 0 || return 1
    _ts_c=0; _ts_r=0; _ts_t=0
    if command -v stty >/dev/null 2>&1; then
      for _ts_fd in 1 2 0; do
        if [ -t "$_ts_fd" ]; then
          _ts_raw=""
          case $_ts_fd in
          0) _ts_raw=$(stty size 2>/dev/null || true) ;;
          1) _ts_raw=$(stty size <&1 2>/dev/null || true) ;;
          2) _ts_raw=$(stty size <&2 2>/dev/null || true) ;;
          esac
          if [ -n "$_ts_raw" ]; then
            _ts_oifs=$IFS; IFS=' '; set -- $_ts_raw; IFS=$_ts_oifs
            if [ $# -eq 2 ] && is_int "$1" && is_int "$2" && [ "$1" -gt 0 ] && [ "$2" -gt 0 ]; then
              _ts_r=$1; _ts_c=$2; _ts_t=1; break
            fi
          fi
        fi
      done
    fi
    if [ "$_ts_t" -eq 0 ]; then
      _ts_c=80; _ts_r=24
      case ${COLUMNS:-} in
      ''|*[!0-9]*) ;;
      *)
        _ts_v=$COLUMNS
        while [ "${#_ts_v}" -gt 1 ]; do case $_ts_v in 0*) _ts_v=${_ts_v#0} ;; *) break ;; esac; done
        if [ "${#_ts_v}" -le 5 ] && [ "$_ts_v" -ge 1 ] && [ "$_ts_v" -le 65535 ]; then _ts_c=$_ts_v; fi ;;
      esac
      case ${LINES:-} in
      ''|*[!0-9]*) ;;
      *)
        _ts_v=$LINES
        while [ "${#_ts_v}" -gt 1 ]; do case $_ts_v in 0*) _ts_v=${_ts_v#0} ;; *) break ;; esac; done
        if [ "${#_ts_v}" -le 5 ] && [ "$_ts_v" -ge 1 ] && [ "$_ts_v" -le 65535 ]; then _ts_r=$_ts_v; fi ;;
      esac
    fi
    mkm; _ts_m=$RET
    mputi "$_ts_m" "cols" "$_ts_c"
    mputi "$_ts_m" "rows" "$_ts_r"
    if [ "$_ts_t" -eq 1 ]; then mput "$_ts_m" "tty" "$V_TRUE"; else mput "$_ts_m" "tty" "$V_FALSE"; fi
    RET=$_ts_m; return 0
    ;;
  tty/prompt)
    ac 1 2 || return 1
    get_v1; rt "$_v1" S || return 1; vget _tp_lbl "$_v1"
    _tp_def=""
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      vtype _tp_type "$_v2"
      if [ "$_tp_type" = "N" ]; then
        _v2=$V_NIL
      else
        rt "$_v2" S || return 1; vget _tp_def "$_v2"
      fi
    fi
    if [ "$_ac" -eq 2 ] && [ -n "$_tp_def" ]; then
      printf '%s [%s]: ' "$_tp_lbl" "$_tp_def" >&2
    else
      printf '%s: ' "$_tp_lbl" >&2
    fi
    push_sp
    eval "F${SP}_ta=\$_ac; F${SP}_td=\${_v2:-}"
    if ! tty_read_line_sh "$_benv"; then pop_sp; return 1; fi
    _tp_ln=$RET
    eval "_ac=\$F${SP}_ta; _v2=\$F${SP}_td"
    pop_sp
    if [ "$_ac" -eq 2 ] && { [ "$TTY_EOF" -eq 1 ] || { [ -z "$_tp_ln" ] && [ "$_v2" != "$V_NIL" ]; }; }; then
      RET=$_v2; return 0
    fi
    mks "$_tp_ln"; return 0
    ;;
  tty/prompt-secret)
    ac 1 2 || return 1
    get_v1; rt "$_v1" S || return 1; vget _tp_lbl "$_v1"
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      vtype _tp_type "$_v2"
      if [ "$_tp_type" = "N" ]; then
        _v2=$V_NIL
      else
        rt "$_v2" S || return 1
      fi
    fi
    _ts_did=0; _ts_saved=""
    if [ -t 0 ] && command -v stty >/dev/null 2>&1; then
      _ts_saved=$(stty -g 2>/dev/null || true)
      if stty -echo 2>/dev/null; then _ts_did=1; fi
    fi
    printf '%s: ' "$_tp_lbl" >&2
    push_sp
    eval "F${SP}_ta=\$_ac; F${SP}_td=\${_v2:-}; F${SP}_te=\$_ts_did; F${SP}_ts=\$_ts_saved"
    _tp_ok=1
    tty_read_line_sh "$_benv" || _tp_ok=0
    _tp_ln=$RET
    eval "_ac=\$F${SP}_ta; _v2=\$F${SP}_td; _ts_did=\$F${SP}_te; _ts_saved=\$F${SP}_ts"
    pop_sp
    if [ "$_ts_did" -eq 1 ]; then
      if [ -n "$_ts_saved" ]; then
        stty "$_ts_saved" 2>/dev/null || stty echo 2>/dev/null || true
      else
        stty echo 2>/dev/null || true
      fi
      printf '\n' >&2
    fi
    [ "$_tp_ok" -eq 0 ] && return 1
    if [ "$_ac" -eq 2 ] && { [ "$TTY_EOF" -eq 1 ] || { [ -z "$_tp_ln" ] && [ "$_v2" != "$V_NIL" ]; }; }; then
      RET=$_v2; return 0
    fi
    mks "$_tp_ln"; return 0
    ;;
  tty/confirm)
    ac 1 2 || return 1
    get_v1; rt "$_v1" S || return 1; vget _tc_lbl "$_v1"
    _tc_def=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" B || return 1; vget _tc_def "$_v2"
    fi
    if [ "$_tc_def" -eq 1 ]; then printf '%s [Y/n]: ' "$_tc_lbl" >&2; else printf '%s [y/N]: ' "$_tc_lbl" >&2; fi
    push_sp
    eval "F${SP}_tcd=\$_tc_def"
    if ! tty_read_line_sh "$_benv"; then pop_sp; return 1; fi
    _tc_ln=$RET
    eval "_tc_def=\$F${SP}_tcd"
    pop_sp
    str_trim_ws "$_tc_ln"; _tc_tr=$RET
    if [ "$TTY_EOF" -eq 1 ] || [ -z "$_tc_tr" ]; then
      if [ "$_tc_def" -eq 1 ]; then RET=$V_TRUE; else RET=$V_FALSE; fi
      return 0
    fi
    case $_tc_tr in
    y|Y|[yY][eE][sS]) RET=$V_TRUE; return 0 ;;
    n|N|[nN][oO])     RET=$V_FALSE; return 0 ;;
    *) rerr "tty/confirm: invalid response '$_tc_tr'"; return 1 ;;
    esac
    ;;
  tty/select)
    ac 2 2 || return 1
    get_v12; rt "$_v1" S || return 1; rt "$_v2" L || return 1
    vget _ts_lbl "$_v1"
    llen _ts_n "$_v2"
    if [ "$_ts_n" -eq 0 ]; then rerr "tty/select: options must be non-empty"; return 1; fi
    printf '%s\n' "$_ts_lbl" >&2
    _ts_i=0
    while [ "$_ts_i" -lt "$_ts_n" ]; do
      lget _ts_el "$_v2" "$_ts_i"
      v2s "$_ts_el" 0; [ "$ERR" -ne 0 ] && return 1
      printf '  %d) %s\n' $((_ts_i + 1)) "$RET" >&2
      _ts_i=$((_ts_i + 1))
    done
    printf 'Choice: ' >&2
    push_sp
    eval "F${SP}_tsv=\$_v2; F${SP}_tsn=\$_ts_n"
    if ! tty_read_line_sh "$_benv"; then pop_sp; return 1; fi
    _ts_ln=$RET
    eval "_v2=\$F${SP}_tsv; _ts_n=\$F${SP}_tsn"
    pop_sp
    str_trim_ws "$_ts_ln"; _ts_tr=$RET
    if [ "$TTY_EOF" -eq 0 ] && [ -n "$_ts_tr" ]; then
      case $_ts_tr in
      ''|*[!0-9]*) ;;
      *)
        _ts_num=$_ts_tr
        while [ "${#_ts_num}" -gt 1 ]; do case $_ts_num in 0*) _ts_num=${_ts_num#0} ;; *) break ;; esac; done
        if [ "${#_ts_num}" -le 9 ] && [ "$_ts_num" -ge 1 ] && [ "$_ts_num" -le "$_ts_n" ]; then
          lget RET "$_v2" $((_ts_num - 1)); return 0
        fi ;;
      esac
      _ts_i=0
      while [ "$_ts_i" -lt "$_ts_n" ]; do
        lget _ts_el "$_v2" "$_ts_i"
        v2s "$_ts_el" 0; [ "$ERR" -ne 0 ] && return 1
        if [ "$RET" = "$_ts_tr" ]; then RET=$_ts_el; return 0; fi
        _ts_i=$((_ts_i + 1))
      done
    fi
    rerr "tty/select: invalid selection '$_ts_tr'"; return 1
    ;;

  # ---- Explicit Desktop Capability (cap: desktop) ----
  ui/clip-get)
    ac 0 0 || return 1
    req_cap "desktop" || return 1
    _uc_ok=0; _uc_out=""
    if [ "$CAP_OS" = "macos" ] && command -v pbpaste >/dev/null 2>&1; then
      _uc_out=$(pbpaste 2>/dev/null && printf x) && _uc_ok=1
    elif [ "$CAP_OS" = "windows" ] && command -v powershell >/dev/null 2>&1; then
      _uc_out=$(powershell -NoProfile -Command Get-Clipboard 2>/dev/null && printf x) && _uc_ok=1
    elif [ -n "${WAYLAND_DISPLAY:-}" ] && command -v wl-paste >/dev/null 2>&1; then
      _uc_out=$(wl-paste --no-newline 2>/dev/null && printf x) && _uc_ok=1
    elif command -v xclip >/dev/null 2>&1; then
      _uc_out=$(xclip -o -selection clipboard 2>/dev/null && printf x) && _uc_ok=1
    elif command -v xsel >/dev/null 2>&1; then
      _uc_out=$(xsel -ob 2>/dev/null && printf x) && _uc_ok=1
    else
      rerr "ui/clip-get: no clipboard backend available"; return 1
    fi
    if [ "$_uc_ok" -eq 0 ]; then rerr "ui/clip-get: failed reading clipboard"; return 1; fi
    mks "${_uc_out%x}"; return 0
    ;;
  ui/clip-set)
    req1_cap_sh "ui/clip-set" "desktop" "S" || return 1
    vget _uc_t "$_v1"
    _uc_ok=0
    if [ "$CAP_OS" = "macos" ] && command -v pbcopy >/dev/null 2>&1; then
      printf '%s' "$_uc_t" | pbcopy 2>/dev/null && _uc_ok=1
    elif [ "$CAP_OS" = "windows" ] && command -v clip.exe >/dev/null 2>&1; then
      printf '%s' "$_uc_t" | clip.exe 2>/dev/null && _uc_ok=1
    elif [ -n "${WAYLAND_DISPLAY:-}" ] && command -v wl-copy >/dev/null 2>&1; then
      printf '%s' "$_uc_t" | wl-copy 2>/dev/null && _uc_ok=1
    elif command -v xclip >/dev/null 2>&1; then
      printf '%s' "$_uc_t" | xclip -i -selection clipboard 2>/dev/null && _uc_ok=1
    elif command -v xsel >/dev/null 2>&1; then
      printf '%s' "$_uc_t" | xsel -ib 2>/dev/null && _uc_ok=1
    else
      rerr "ui/clip-set: no clipboard backend available"; return 1
    fi
    if [ "$_uc_ok" -eq 0 ]; then rerr "ui/clip-set: failed writing clipboard"; return 1; fi
    RET=$V_TRUE; return 0
    ;;
  ui/notify)
    ac 1 2 || return 1
    req_cap "desktop" || return 1
    get_v1; rt "$_v1" S || return 1; vget _un_t "$_v1"
    _un_b=""
    if [ "$_ac" -eq 2 ]; then lget _v2 "$_al" 1; rt "$_v2" S || return 1; vget _un_b "$_v2"; fi
    _un_ok=0
    if [ "$CAP_OS" = "macos" ] && command -v osascript >/dev/null 2>&1; then
      osascript -e 'on run argv
display notification (item 2 of argv) with title (item 1 of argv)
end run' "$_un_t" "$_un_b" >/dev/null 2>&1 && _un_ok=1
    elif command -v notify-send >/dev/null 2>&1; then
      notify-send -- "$_un_t" "$_un_b" >/dev/null 2>&1 && _un_ok=1
    else
      rerr "ui/notify: no notification backend available"; return 1
    fi
    if [ "$_un_ok" -eq 0 ]; then rerr "ui/notify: failed sending notification"; return 1; fi
    RET=$V_TRUE; return 0
    ;;
  ui/open)
    req1_cap_sh "ui/open" "desktop" "S" || return 1
    vget _uo_raw "$_v1"
    _uo_s=$_uo_raw
    while [ -n "$_uo_s" ]; do
      _uo_r=${_uo_s#?}; _uo_c=${_uo_s%"$_uo_r"}; _uo_s=$_uo_r
      ord_byte_sh "$_uo_c"
      if [ "$RET" -lt 32 ] || [ "$RET" -eq 127 ]; then rerr "ui/open: invalid target '$_uo_raw'"; return 1; fi
    done
    str_trim_ws "$_uo_raw"; _uo_t=$RET
    if [ -z "$_uo_t" ]; then rerr "ui/open: invalid target '$_uo_raw'"; return 1; fi
    case $_uo_t in -*) rerr "ui/open: invalid target '$_uo_raw'"; return 1 ;; esac
    case $_uo_t in
    [Hh][Tt][Tt][Pp]://?*) ;;
    [Hh][Tt][Tt][Pp][Ss]://?*) ;;
    [Mm][Aa][Ii][Ll][Tt][Oo]:?*) ;;
    *://*) rerr "ui/open: unsupported URI scheme in '$_uo_t'"; return 1 ;;
    [A-Za-z]*:*)
      _uo_pre=${_uo_t%%:*}
      case $_uo_pre in
      */*) req_fsr "$_uo_t" 1 || return 1 ;;
      *) rerr "ui/open: unsupported URI scheme in '$_uo_t'"; return 1 ;;
      esac ;;
    *) req_fsr "$_uo_t" 1 || return 1 ;;
    esac
    _uo_ok=0
    if [ "$CAP_OS" = "macos" ] && command -v open >/dev/null 2>&1; then
      open -- "$_uo_t" >/dev/null 2>&1 && _uo_ok=1
    elif [ "$CAP_OS" = "windows" ]; then
      if command -v rundll32.exe >/dev/null 2>&1; then
        rundll32.exe url.dll,FileProtocolHandler "$_uo_t" >/dev/null 2>&1 && _uo_ok=1
      elif command -v explorer.exe >/dev/null 2>&1; then
        explorer.exe "$_uo_t" >/dev/null 2>&1 && _uo_ok=1
      else
        rerr "ui/open: no opener backend available"; return 1
      fi
    elif command -v xdg-open >/dev/null 2>&1; then
      xdg-open "$_uo_t" >/dev/null 2>&1 && _uo_ok=1
    else
      rerr "ui/open: no opener backend available"; return 1
    fi
    if [ "$_uo_ok" -eq 0 ]; then rerr "ui/open: failed opening '$_uo_t'"; return 1; fi
    RET=$V_TRUE; return 0
    ;;
  *)
    return 127
    ;;
  esac
}
