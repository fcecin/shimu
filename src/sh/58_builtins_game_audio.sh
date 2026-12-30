# @doc-module Real-Time Game Input & Sound Synthesizer
# @doc-desc Non-canonical raw terminal mode with Kitty Keyboard Protocol, VT100/xterm, SGR mouse, and synthetic key-up events, plus a pure-core deterministic 16-bit PCM synthesizer, MML sequencer, polyphonic mixer, RIFF WAV codec, and explicit audio playback capability.
# @doc-c-peer src/c/29i_builtins_game_audio.c

# @doc-group Non-Canonical Real-Time Terminal Game Input
# @doc-note Raw non-canonical terminal mode with guaranteed cleanup (disables ISIG so Ctrl-C arrives as a key event) and unified keydown/repeat/keyup + SGR mouse event parsing (Kitty Keyboard Protocol CSI u + VT100/xterm + synthetic timeout key-up fallback) (core).
# @doc-fns tty/with-raw tty/read-event tty/read-key
# @doc-example (tty/with-raw (map "release_ms" 80) (fn () (get (tty/read-event 0) "type")))

# @doc-group Pure-Core Sound Synthesizer & WAV Codec
# @doc-note Zero-dependency fixed-point 16-bit PCM sound synthesis (sine/square/triangle/saw/noise with ADSR), case-insensitive MML note sequencer (r/- rests), polyphonic track mixer, standard 44-byte RIFF WAV encoder/decoder, and streaming backend query working even under --allow "" and PATH="" (core; capped at 2,646,000 samples).
# @doc-fns audio/note->hz audio/synth audio/seq audio/mix audio/wav-encode audio/wav-decode audio/backends
# @doc-example (let ((pcm (audio/seq "C4:80 E4:80 G4:120" (map "wave" "square" "sample_rate" 8000)))) (get (audio/wav-decode (audio/wav-encode pcm 8000)) "sample_rate"))

# @doc-group Host Audio Playback & Real-Time PCM Streaming
# @doc-note Explicit OS audio playback (audio/play via pw-play/paplay/aplay/afplay/ffplay/powershell) plus zero-library real-time 16-bit PCM streaming across Linux pipe, macOS CoreAudio (dlopen AudioToolbox), Windows winmm.dll (waveOut), Browser WebAudio, and headless verification (audio).
# @doc-fns audio/play audio/open audio/write audio/write-pcm audio/close
# @doc-example (let ((s (audio/open (map "rate" 8000 "backend" "headless")))) (audio/write s (audio/synth (map "note" "A4" "duration_ms" 20 "sample_rate" 8000))) (audio/close s))

# ---- Raw Terminal & Event Queue State (sh) ---------------------------------
TTY_Q_H=0
TTY_Q_T=0
TTY_EOF_RAW=0
TTY_RAW_DEPTH=0
TTY_REL_MS=120
TTY_SAVED_STTY=""
TTY_HAS_STTY=0
TTY_SEQ_K=0
TTY_SEQ_A=0
TTY_SEQ_C=0
TTY_SEQ_M=0
TTY_SIG_OWN_0=0
TTY_SIG_OWN_1=0
TTY_SIG_OWN_2=0
TTY_H_INIT=0
AUDIO_LUTS_READY=0

tty_raw_restore_sh() {
  if [ "${TTY_RAW_DEPTH:-0}" -gt 0 ]; then
    if [ -t 1 ]; then
      [ "${TTY_SEQ_M:-0}" -eq 1 ] && printf '\033[?1006l\033[?1002l\033[?1000l'
      [ "${TTY_SEQ_K:-0}" -eq 1 ] && printf '\033[<u'
      [ "${TTY_SEQ_C:-0}" -eq 1 ] && printf '\033[?25h'
      [ "${TTY_SEQ_A:-0}" -eq 1 ] && printf '\033[?1049l'
    fi
    if [ "${TTY_HAS_STTY:-0}" -eq 1 ] && [ -t 0 ] && command -v stty >/dev/null 2>&1; then
      stty "$TTY_SAVED_STTY" 2>/dev/null || stty sane 2>/dev/null || true
    fi
    TTY_HAS_STTY=0; TTY_SAVED_STTY=""
    TTY_SEQ_K=0; TTY_SEQ_A=0; TTY_SEQ_C=0; TTY_SEQ_M=0
    TTY_RAW_DEPTH=0
    tty_held_clear_sh
  fi
}

tty_raw_restore_sigs_sh() {
  if [ "${TTY_SIG_OWN_0:-0}" -eq 1 ]; then
    [ "${SIG_H_0:-0}" -eq 0 ] && trap - INT 2>/dev/null || true
    TTY_SIG_OWN_0=0
  fi
  if [ "${TTY_SIG_OWN_1:-0}" -eq 1 ]; then
    [ "${SIG_H_1:-0}" -eq 0 ] && trap - TERM 2>/dev/null || true
    TTY_SIG_OWN_1=0
  fi
  if [ "${TTY_SIG_OWN_2:-0}" -eq 1 ]; then
    [ "${SIG_H_2:-0}" -eq 0 ] && trap - HUP 2>/dev/null || true
    TTY_SIG_OWN_2=0
  fi
}

tty_raw_install_sigs_sh() {
  TTY_SIG_OWN_0=0; TTY_SIG_OWN_1=0; TTY_SIG_OWN_2=0
  if [ "${SIG_H_0:-0}" -eq 0 ]; then
    trap 'tty_raw_restore_sh; trap - INT; kill -INT $$' INT 2>/dev/null && TTY_SIG_OWN_0=1
  fi
  if [ "${SIG_H_1:-0}" -eq 0 ]; then
    trap 'tty_raw_restore_sh; trap - TERM; kill -TERM $$' TERM 2>/dev/null && TTY_SIG_OWN_1=1
  fi
  if [ "${SIG_H_2:-0}" -eq 0 ]; then
    trap 'tty_raw_restore_sh; trap - HUP; kill -HUP $$' HUP 2>/dev/null && TTY_SIG_OWN_2=1
  fi
}

tty_held_clear_sh() {
  _thc_i=0
  while [ "$_thc_i" -lt 8 ]; do
    eval "TTYH_ACT_${_thc_i}=0"
    _thc_i=$((_thc_i + 1))
  done
  TTY_H_INIT=1
}

tty_now_mono_ms_sh() {
  _tmm=""
  if [ -r /proc/uptime ]; then
    IFS=' .' read -r _tmm_s _tmm_cs _tmm_r < /proc/uptime 2>/dev/null || _tmm_s=""
    case $_tmm_s in ''|*[!0-9]*) _tmm_s="" ;; esac
    case $_tmm_cs in ''|*[!0-9]*) _tmm_cs="0" ;; esac
    if [ -n "$_tmm_s" ]; then
      _tmm_cs=${_tmm_cs#0}; [ -z "$_tmm_cs" ] && _tmm_cs=0
      _tmm=$((_tmm_s * 1000 + _tmm_cs * 10))
    fi
  fi
  if [ -z "$_tmm" ] && command -v python3 >/dev/null 2>&1; then
    _tmm=$(python3 -I -W ignore -c 'import time; print(int(time.monotonic()*1000))' 2>/dev/null || true)
    case $_tmm in ''|*[!0-9]*) _tmm="" ;; esac
  fi
  if [ -z "$_tmm" ] && command -v date >/dev/null 2>&1; then
    _tmm=$(date +%s%3N 2>/dev/null || true)
    case $_tmm in ''|*[!0-9]*) _tmm=0 ;; esac
  fi
  [ -z "$_tmm" ] && _tmm=0
  RET=$_tmm
}

tty_q_len_sh() { RET=$((TTY_Q_T - TTY_Q_H)); }

tty_q_pop_sh() {
  eval "RET=\$TTYQ_${TTY_Q_H}"
  TTY_Q_H=$((TTY_Q_H + 1))
  if [ "$TTY_Q_H" -ge "$TTY_Q_T" ]; then TTY_Q_H=0; TTY_Q_T=0; fi
}

tty_q_peek_sh() {
  eval "RET=\$TTYQ_$((TTY_Q_H + $1))"
}

tty_q_drop_sh() {
  TTY_Q_H=$((TTY_Q_H + $1))
  if [ "$TTY_Q_H" -ge "$TTY_Q_T" ]; then TTY_Q_H=0; TTY_Q_T=0; fi
}

tty_q_fill_sh() {
  # tty_q_fill_sh <wait_ms> <env> -> RET: 1=got bytes, 0=timeout, -1=eof, -2=trap_err
  _tqf_w=$1; _tqf_env=$2
  if [ "$TTY_EOF_RAW" -eq 1 ]; then RET=-1; return 0; fi
  _tqf_start=0
  if [ "$_tqf_w" -gt 0 ]; then tty_now_mono_ms_sh; _tqf_start=$RET; fi
  if command -v python3 >/dev/null 2>&1; then
    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        push_sp
        eval "F${SP}_tqw=\$_tqf_w; F${SP}_tqs=\$_tqf_start; F${SP}_tqe=\$_tqf_env"
        if ! dispatch_pending_signals_sh "$_tqf_env"; then pop_sp; RET=-2; return 1; fi
        eval "_tqf_w=\$F${SP}_tqw; _tqf_start=\$F${SP}_tqs; _tqf_env=\$F${SP}_tqe"
        pop_sp
      fi
      _tqf_sl=50
      if [ "$_tqf_w" -eq 0 ]; then
        _tqf_sl=0
      elif [ "$_tqf_w" -gt 0 ]; then
        tty_now_mono_ms_sh
        _tqf_rem=$((_tqf_w - (RET - _tqf_start)))
        if [ "$_tqf_rem" -le 0 ]; then RET=0; return 0; fi
        [ "$_tqf_rem" -lt 50 ] && _tqf_sl=$_tqf_rem
      fi
      _tqf_out=$(trap '' INT TERM HUP USR1 USR2 2>/dev/null || true; python3 -I -W ignore -c '
import os, select, sys
ms = int(sys.argv[1])
try:
    r, _, _ = select.select([0], [], [], ms / 1000.0)
    if not r:
        print("T")
    else:
        d = os.read(0, 128)
        if not d:
            print("E")
        else:
            print("D " + " ".join(str(b) for b in d))
except InterruptedError:
    print("T")
' "$_tqf_sl" 2>/dev/null)
      _tqf_prc=$?
      if [ "$_tqf_prc" -ne 0 ] || [ "${SIG_ANY:-0}" -ne 0 ]; then
        _tqf_out="T"
      fi
      case $_tqf_out in
      D\ *)
        _tqf_bs=${_tqf_out#D }
        for _tqf_b in $_tqf_bs; do
          eval "TTYQ_${TTY_Q_T}=\$_tqf_b"
          TTY_Q_T=$((TTY_Q_T + 1))
        done
        RET=1; return 0 ;;
      E*)
        TTY_EOF_RAW=1; RET=-1; return 0 ;;
      T*)
        if [ "${SIG_ANY:-0}" -ne 0 ]; then continue; fi
        if [ "$_tqf_w" -eq 0 ]; then RET=0; return 0; fi
        if [ "$_tqf_w" -gt 0 ]; then
          tty_now_mono_ms_sh
          if [ $((RET - _tqf_start)) -ge "$_tqf_w" ]; then RET=0; return 0; fi
        fi ;;
      *)
        TTY_EOF_RAW=1; RET=-1; return 0 ;;
      esac
    done
  fi
  # Minimal-PATH fallback without python3 (dd + od)
  if command -v dd >/dev/null 2>&1 && command -v od >/dev/null 2>&1; then
    if [ ! -t 0 ] && [ "$_tqf_w" -ge 0 ]; then
      rerr "tty/read-event: timed/non-blocking read on non-TTY requires python3"
      RET=-2; return 1
    fi
    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        push_sp
        eval "F${SP}_tqw=\$_tqf_w; F${SP}_tqs=\$_tqf_start; F${SP}_tqe=\$_tqf_env"
        if ! dispatch_pending_signals_sh "$_tqf_env"; then pop_sp; RET=-2; return 1; fi
        eval "_tqf_w=\$F${SP}_tqw; _tqf_start=\$F${SP}_tqs; _tqf_env=\$F${SP}_tqe"
        pop_sp
      fi
      _tqf_b=$(dd bs=1 count=1 2>/dev/null | od -An -t u1 -v 2>/dev/null) || _tqf_b=""
      str_trim_ws "$_tqf_b"; _tqf_b=$RET
      if [ -n "$_tqf_b" ]; then
        eval "TTYQ_${TTY_Q_T}=\$_tqf_b"
        TTY_Q_T=$((TTY_Q_T + 1))
        RET=1; return 0
      fi
      if [ -t 0 ] && [ "$TTY_RAW_DEPTH" -gt 0 ]; then
        if [ "$_tqf_w" -eq 0 ]; then RET=0; return 0; fi
        if [ "$_tqf_w" -gt 0 ]; then
          tty_now_mono_ms_sh
          if [ $((RET - _tqf_start)) -ge "$_tqf_w" ]; then RET=0; return 0; fi
        fi
        sleep_short_20ms_sh
        continue
      fi
      TTY_EOF_RAW=1; RET=-1; return 0
    done
  fi
  rerr "tty/read-event: raw byte reader unavailable (python3 or dd+od required)"
  RET=-2; return 1
}

tty_mk_key_ev_sh() {
  # tty_mk_key_ev_sh <type> <key> <code> <ctrl> <alt> <shift> <proto>
  mkm; _tme=$RET
  mputs "$_tme" "type" "$1"
  mputs "$_tme" "key" "$2"
  mputi "$_tme" "code" "$3"
  if [ "$4" -ne 0 ]; then mput "$_tme" "ctrl" "$V_TRUE"; else mput "$_tme" "ctrl" "$V_FALSE"; fi
  if [ "$5" -ne 0 ]; then mput "$_tme" "alt" "$V_TRUE"; else mput "$_tme" "alt" "$V_FALSE"; fi
  if [ "$6" -ne 0 ]; then mput "$_tme" "shift" "$V_TRUE"; else mput "$_tme" "shift" "$V_FALSE"; fi
  mputs "$_tme" "protocol" "$7"
  RET=$_tme
}

tty_held_next_ms_sh() {
  # tty_held_next_ms_sh <now_ms> -> RET = earliest remaining ms or -1
  [ "$TTY_H_INIT" -eq 0 ] && tty_held_clear_sh
  _thn_now=$1; _thn_best=-1; _thn_i=0
  while [ "$_thn_i" -lt 8 ]; do
    eval "_thn_a=\$TTYH_ACT_${_thn_i}"
    if [ "$_thn_a" -eq 1 ]; then
      eval "_thn_dl=\$TTYH_DL_${_thn_i}"
      _thn_r=$((_thn_dl - _thn_now))
      [ "$_thn_r" -lt 0 ] && _thn_r=0
      if [ "$_thn_best" -lt 0 ] || [ "$_thn_r" -lt "$_thn_best" ]; then _thn_best=$_thn_r; fi
    fi
    _thn_i=$((_thn_i + 1))
  done
  RET=$_thn_best
}

tty_held_pop_expired_sh() {
  # tty_held_pop_expired_sh <now_ms> <force_any> -> returns 0 & RET=ev_map if popped, else 1
  [ "$TTY_H_INIT" -eq 0 ] && tty_held_clear_sh
  _thp_now=$1; _thp_frc=$2; _thp_bi=-1; _thp_bdl=0; _thp_i=0
  while [ "$_thp_i" -lt 8 ]; do
    eval "_thp_a=\$TTYH_ACT_${_thp_i}"
    if [ "$_thp_a" -eq 1 ]; then
      eval "_thp_dl=\$TTYH_DL_${_thp_i}"
      if [ "$_thp_frc" -ne 0 ] || [ "$_thp_dl" -le "$_thp_now" ]; then
        if [ "$_thp_bi" -lt 0 ] || [ "$_thp_dl" -lt "$_thp_bdl" ]; then
          _thp_bi=$_thp_i; _thp_bdl=$_thp_dl
        fi
      fi
    fi
    _thp_i=$((_thp_i + 1))
  done
  [ "$_thp_bi" -lt 0 ] && return 1
  eval "_thp_k=\$TTYH_KEY_${_thp_bi}; _thp_cd=\$TTYH_CD_${_thp_bi}; _thp_c=\$TTYH_C_${_thp_bi}; _thp_al=\$TTYH_A_${_thp_bi}; _thp_s=\$TTYH_S_${_thp_bi}; TTYH_ACT_${_thp_bi}=0"
  tty_mk_key_ev_sh "up" "$_thp_k" "$_thp_cd" "$_thp_c" "$_thp_al" "$_thp_s" "synth"
  return 0
}

tty_held_touch_sh() {
  # tty_held_touch_sh <key> <code> <ctrl> <alt> <shift> -> RET = "repeat"|"down"
  [ "$TTY_H_INIT" -eq 0 ] && tty_held_clear_sh
  _tht_k=$1; _tht_cd=$2; _tht_c=$3; _tht_a=$4; _tht_s=$5
  tty_now_mono_ms_sh; _tht_dl=$((RET + TTY_REL_MS))
  _tht_free=-1; _tht_old=0; _tht_odl=0; _tht_i=0
  while [ "$_tht_i" -lt 8 ]; do
    eval "_tht_ac=\$TTYH_ACT_${_tht_i}"
    if [ "$_tht_ac" -eq 1 ]; then
      eval "_tht_ek=\$TTYH_KEY_${_tht_i}; _tht_ec=\$TTYH_C_${_tht_i}; _tht_ea=\$TTYH_A_${_tht_i}; _tht_es=\$TTYH_S_${_tht_i}; _tht_edl=\$TTYH_DL_${_tht_i}"
      if [ "$_tht_ek" = "$_tht_k" ] && [ "$_tht_ec" -eq "$_tht_c" ] && [ "$_tht_ea" -eq "$_tht_a" ] && [ "$_tht_es" -eq "$_tht_s" ]; then
        eval "TTYH_DL_${_tht_i}=\$_tht_dl"
        RET="repeat"; return 0
      fi
      if [ "$_tht_odl" -eq 0 ] || [ "$_tht_edl" -lt "$_tht_odl" ]; then
        _tht_old=$_tht_i; _tht_odl=$_tht_edl
      fi
    elif [ "$_tht_free" -lt 0 ]; then
      _tht_free=$_tht_i
    fi
    _tht_i=$((_tht_i + 1))
  done
  _tht_sl=$_tht_free; [ "$_tht_sl" -lt 0 ] && _tht_sl=$_tht_old
  eval "TTYH_ACT_${_tht_sl}=1; TTYH_KEY_${_tht_sl}=\$_tht_k; TTYH_CD_${_tht_sl}=\$_tht_cd; TTYH_C_${_tht_sl}=\$_tht_c; TTYH_A_${_tht_sl}=\$_tht_a; TTYH_S_${_tht_sl}=\$_tht_s; TTYH_DL_${_tht_sl}=\$_tht_dl"
  RET="down"
}

tty_cp_to_name_sh() {
  _tcp=$1
  case $_tcp in
  9) RET="tab"; return 0 ;;
  13) RET="enter"; return 0 ;;
  27) RET="escape"; return 0 ;;
  32) RET="space"; return 0 ;;
  127) RET="backspace"; return 0 ;;
  57358) RET="caps-lock"; return 0 ;;
  57414) RET="kp-enter"; return 0 ;;
  57417) RET="left"; return 0 ;;
  57418) RET="right"; return 0 ;;
  57419) RET="up"; return 0 ;;
  57420) RET="down"; return 0 ;;
  57421) RET="page-up"; return 0 ;;
  57422) RET="page-down"; return 0 ;;
  57423) RET="home"; return 0 ;;
  57424) RET="end"; return 0 ;;
  57425) RET="insert"; return 0 ;;
  57426) RET="delete"; return 0 ;;
  57441) RET="left-shift"; return 0 ;;
  57442) RET="left-ctrl"; return 0 ;;
  57443) RET="left-alt"; return 0 ;;
  57444) RET="left-super"; return 0 ;;
  57447) RET="right-shift"; return 0 ;;
  57448) RET="right-ctrl"; return 0 ;;
  57449) RET="right-alt"; return 0 ;;
  57450) RET="right-super"; return 0 ;;
  esac
  if [ "$_tcp" -ge 57376 ] && [ "$_tcp" -le 57398 ]; then RET="f$((_tcp - 57376 + 13))"; return 0; fi
  if [ "$_tcp" -ge 57399 ] && [ "$_tcp" -le 57408 ]; then RET="kp-$((_tcp - 57399))"; return 0; fi
  if [ "$_tcp" -ge 33 ] && [ "$_tcp" -le 126 ]; then
    byte_to_oct3_sh "$_tcp"
    _tcs=$(printf "${RET}x"); RET=${_tcs%x}; return 0
  fi
  if [ "$_tcp" -ge 128 ] && [ "$_tcp" -le 1114111 ] && { [ "$_tcp" -lt 55296 ] || [ "$_tcp" -gt 57343 ]; }; then
    if [ "$_tcp" -lt 2048 ]; then
      byte_to_oct3_sh $((192 | (_tcp >> 6))); _o1=$RET
      byte_to_oct3_sh $((128 | (_tcp & 63))); _o2=$RET
      _tcs=$(printf "${_o1}${_o2}x"); RET=${_tcs%x}; return 0
    elif [ "$_tcp" -lt 65536 ]; then
      byte_to_oct3_sh $((224 | (_tcp >> 12))); _o1=$RET
      byte_to_oct3_sh $((128 | ((_tcp >> 6) & 63))); _o2=$RET
      byte_to_oct3_sh $((128 | (_tcp & 63))); _o3=$RET
      _tcs=$(printf "${_o1}${_o2}${_o3}x"); RET=${_tcs%x}; return 0
    else
      byte_to_oct3_sh $((240 | (_tcp >> 18))); _o1=$RET
      byte_to_oct3_sh $((128 | ((_tcp >> 12) & 63))); _o2=$RET
      byte_to_oct3_sh $((128 | ((_tcp >> 6) & 63))); _o3=$RET
      byte_to_oct3_sh $((128 | (_tcp & 63))); _o4=$RET
      _tcs=$(printf "${_o1}${_o2}${_o3}${_o4}x"); RET=${_tcs%x}; return 0
    fi
  fi
  RET="key-${_tcp}"
}

tty_parse_dec_prefix_sh() {
  # tty_parse_dec_prefix_sh <str> <cap> -> RET=decimal_int (0 if none), _tdp_got=0|1 (never octal!)
  _tdp_s=$1; _tdp_cap=$2; _tdp_v=0; _tdp_got=0
  while [ -n "$_tdp_s" ]; do
    _tdp_r=${_tdp_s#?}; _tdp_c=${_tdp_s%"$_tdp_r"}; _tdp_s=$_tdp_r
    case $_tdp_c in
    [0-9])
      _tdp_got=1
      if [ "$_tdp_v" -le "$_tdp_cap" ]; then
        _tdp_v=$((_tdp_v * 10 + _tdp_c))
        [ "$_tdp_v" -gt "$_tdp_cap" ] && _tdp_v=$_tdp_cap
      fi ;;
    *) break ;;
    esac
  done
  RET=$_tdp_v
}

tty_parse_mod_ev_sh() {
  # tty_parse_mod_ev_sh <str> -> sets _tme_c _tme_a _tme_s _tme_ev _tme_hev
  _tme_c=0; _tme_a=0; _tme_s=0; _tme_ev=1; _tme_hev=0
  _tme_in=${1%%;*}
  [ -z "$_tme_in" ] && return 0
  case $_tme_in in
  *:*) _tme_ms=${_tme_in%%:*}; _tme_es=${_tme_in#*:}; _tme_es=${_tme_es%%:*} ;;
  *)   _tme_ms=$_tme_in; _tme_es="" ;;
  esac
  tty_parse_dec_prefix_sh "$_tme_ms" 9999999
  if [ "$_tdp_got" -eq 1 ] && [ "$RET" -ge 1 ]; then
    _tme_m=$((RET - 1))
    [ $((_tme_m & 1)) -ne 0 ] && _tme_s=1
    [ $((_tme_m & 2)) -ne 0 ] && _tme_a=1
    [ $((_tme_m & 4)) -ne 0 ] && _tme_c=1
  fi
  if [ -n "$_tme_es" ]; then
    tty_parse_dec_prefix_sh "$_tme_es" 999
    if [ "$_tdp_got" -eq 1 ] && [ "$RET" -ge 1 ] && [ "$RET" -le 3 ]; then
      _tme_ev=$RET; _tme_hev=1
    fi
  fi
}

tty_parse_csi_sh() {
  # tty_parse_csi_sh <param_str> <final_char>
  _tcs_p=$1; _tcs_f=$2
  case $_tcs_p in
  '<'*)
    if [ "$_tcs_f" = "M" ] || [ "$_tcs_f" = "m" ]; then
      _tm_r=${_tcs_p#<}
      case $_tm_r in
      *\;*\;*) _tm_bs=${_tm_r%%;*}; _tm_t=${_tm_r#*;}; _tm_xs=${_tm_t%%;*}; _tm_ys=${_tm_t#*;}; _tm_ys=${_tm_ys%%;*} ;;
      *\;*)    _tm_bs=${_tm_r%%;*}; _tm_xs=${_tm_r#*;}; _tm_ys="" ;;
      *)       _tm_bs=$_tm_r; _tm_xs=""; _tm_ys="" ;;
      esac
      tty_parse_dec_prefix_sh "$_tm_bs" 9999999; _tm_b=$RET
      tty_parse_dec_prefix_sh "$_tm_xs" 9999999; _tm_x=$RET
      tty_parse_dec_prefix_sh "$_tm_ys" 9999999; _tm_y=$RET
      _tm_sh=0; [ $((_tm_b & 4)) -ne 0 ] && _tm_sh=1
      _tm_al=0; [ $((_tm_b & 8)) -ne 0 ] && _tm_al=1
      _tm_ct=0; [ $((_tm_b & 16)) -ne 0 ] && _tm_ct=1
      _tm_btn=$(((_tm_b & 3) + 1)); [ $((_tm_b & 3)) -eq 3 ] && _tm_btn=0
      _tm_act="down"
      if [ $((_tm_b & 64)) -ne 0 ]; then
        if [ $((_tm_b & 1)) -ne 0 ]; then _tm_act="wheel-down"; _tm_btn=5; else _tm_act="wheel-up"; _tm_btn=4; fi
      elif [ "$_tcs_f" = "m" ]; then
        _tm_act="up"
      elif [ $((_tm_b & 32)) -ne 0 ]; then
        _tm_act="drag"
      fi
      mkm; _tmm=$RET
      mputs "$_tmm" "type" "mouse"; mputs "$_tmm" "action" "$_tm_act"
      mputi "$_tmm" "button" "$_tm_btn"; mputi "$_tmm" "x" "$_tm_x"; mputi "$_tmm" "y" "$_tm_y"
      if [ "$_tm_ct" -ne 0 ]; then mput "$_tmm" "ctrl" "$V_TRUE"; else mput "$_tmm" "ctrl" "$V_FALSE"; fi
      if [ "$_tm_al" -ne 0 ]; then mput "$_tmm" "alt" "$V_TRUE"; else mput "$_tmm" "alt" "$V_FALSE"; fi
      if [ "$_tm_sh" -ne 0 ]; then mput "$_tmm" "shift" "$V_TRUE"; else mput "$_tmm" "shift" "$V_FALSE"; fi
      mputs "$_tmm" "protocol" "sgr"
      RET=$_tmm; return 0
    fi ;;
  esac
  case $_tcs_p in
  *\;*) _tp0=${_tcs_p%%;*}; _tp1=${_tcs_p#*;} ;;
  *)    _tp0=$_tcs_p; _tp1="" ;;
  esac
  _tn0s=${_tp0%%:*}
  tty_parse_dec_prefix_sh "$_tn0s" 99999999
  _tn0=$RET; _thas0=$_tdp_got
  tty_parse_mod_ev_sh "$_tp1"
  if [ "$_tcs_f" = "u" ] && [ "$_thas0" -eq 1 ]; then
    tty_cp_to_name_sh "$_tn0"; _tkn=$RET
    _tevs="down"; [ "$_tme_ev" -eq 2 ] && _tevs="repeat"; [ "$_tme_ev" -eq 3 ] && _tevs="up"
    tty_mk_key_ev_sh "$_tevs" "$_tkn" "$_tn0" "$_tme_c" "$_tme_a" "$_tme_s" "kitty"
    return 0
  fi
  _tkn="unknown"
  case $_tcs_f in
  A) _tkn="up" ;; B) _tkn="down" ;; C) _tkn="right" ;; D) _tkn="left" ;;
  E) _tkn="begin" ;; F) _tkn="end" ;; H) _tkn="home" ;;
  P) _tkn="f1" ;; Q) _tkn="f2" ;; R) _tkn="f3" ;; S) _tkn="f4" ;;
  Z) _tkn="tab"; _tme_s=1 ;;
  '~')
    if [ "$_thas0" -eq 1 ]; then
      case $_tn0 in
      1|7) _tkn="home" ;; 2) _tkn="insert" ;; 3) _tkn="delete" ;; 4|8) _tkn="end" ;;
      5) _tkn="page-up" ;; 6) _tkn="page-down" ;;
      11) _tkn="f1" ;; 12) _tkn="f2" ;; 13) _tkn="f3" ;; 14) _tkn="f4" ;; 15) _tkn="f5" ;;
      17) _tkn="f6" ;; 18) _tkn="f7" ;; 19) _tkn="f8" ;; 20) _tkn="f9" ;; 21) _tkn="f10" ;;
      23) _tkn="f11" ;; 24) _tkn="f12" ;;
      esac
    fi ;;
  esac
  if [ "$_tme_hev" -eq 1 ]; then
    _tevs="down"; [ "$_tme_ev" -eq 2 ] && _tevs="repeat"; [ "$_tme_ev" -eq 3 ] && _tevs="up"
    tty_mk_key_ev_sh "$_tevs" "$_tkn" 0 "$_tme_c" "$_tme_a" "$_tme_s" "kitty"
    return 0
  fi
  tty_held_touch_sh "$_tkn" 0 "$_tme_c" "$_tme_a" "$_tme_s"
  tty_mk_key_ev_sh "$RET" "$_tkn" 0 "$_tme_c" "$_tme_a" "$_tme_s" "vt"
}

tty_parse_byte_sh() {
  # tty_parse_byte_sh <byte_int> <alt_flag>
  _tpb=$1; _tpa=$2; _tpc=0; _tps=0; _tpcd=$_tpb; _tpk=""
  if [ "$_tpb" -eq 0 ]; then _tpk="space"; _tpc=1; _tpcd=32
  elif [ "$_tpb" -eq 9 ]; then _tpk="tab"
  elif [ "$_tpb" -eq 10 ] || [ "$_tpb" -eq 13 ]; then _tpk="enter"; _tpcd=13
  elif [ "$_tpb" -eq 8 ] || [ "$_tpb" -eq 127 ]; then _tpk="backspace"; _tpcd=127
  elif [ "$_tpb" -eq 27 ]; then _tpk="escape"
  elif [ "$_tpb" -ge 1 ] && [ "$_tpb" -le 26 ]; then
    _tpcd=$((96 + _tpb))
    byte_to_oct3_sh "$_tpcd"
    _tcs=$(printf "${RET}x"); _tpk=${_tcs%x}; _tpc=1
  elif [ "$_tpb" -eq 32 ]; then _tpk="space"
  elif [ "$_tpb" -ge 33 ] && [ "$_tpb" -le 126 ]; then
    byte_to_oct3_sh "$_tpb"
    _tcs=$(printf "${RET}x"); _tpk=${_tcs%x}
    [ "$_tpb" -ge 65 ] && [ "$_tpb" -le 90 ] && _tps=1
  else
    _tpk="byte-${_tpb}"
  fi
  tty_held_touch_sh "$_tpk" "$_tpcd" "$_tpc" "$_tpa" "$_tps"
  tty_mk_key_ev_sh "$RET" "$_tpk" "$_tpcd" "$_tpc" "$_tpa" "$_tps" "vt"
}

tty_read_event_sh() {
  # tty_read_event_sh <timeout_ms> <env>
  _tre_to=$1; _tre_env=$2; _tre_st=0
  if [ "$_tre_to" -gt 0 ]; then tty_now_mono_ms_sh; _tre_st=$RET; fi
  while :; do
    tty_now_mono_ms_sh; _tre_now=$RET
    tty_q_len_sh
    if [ "$RET" -eq 0 ] && [ "$TTY_EOF_RAW" -eq 0 ]; then
      push_sp
      eval "F${SP}_tto=\$_tre_to; F${SP}_tst=\$_tre_st; F${SP}_ten=\$_tre_env; F${SP}_tnow=\$_tre_now"
      if ! tty_q_fill_sh 0 "$_tre_env"; then pop_sp; return 1; fi
      eval "_tre_to=\$F${SP}_tto; _tre_st=\$F${SP}_tst; _tre_env=\$F${SP}_ten; _tre_now=\$F${SP}_tnow"
      pop_sp
    fi
    tty_q_len_sh
    if [ "$RET" -eq 0 ]; then
      if tty_held_pop_expired_sh "$_tre_now" 0; then return 0; fi
    fi
    tty_q_len_sh
    if [ "$RET" -eq 0 ]; then
      if [ "$TTY_EOF_RAW" -eq 1 ]; then
        if tty_held_pop_expired_sh "$_tre_now" 1; then return 0; fi
        tty_mk_key_ev_sh "eof" "" 0 0 0 0 "none"; return 0
      fi
      tty_held_next_ms_sh "$_tre_now"; _tre_hr=$RET
      _tre_w=-1
      if [ "$_tre_to" -eq 0 ]; then
        _tre_w=0
      elif [ "$_tre_to" -gt 0 ]; then
        _tre_rem=$((_tre_to - (_tre_now - _tre_st)))
        if [ "$_tre_rem" -le 0 ]; then
          tty_mk_key_ev_sh "timeout" "" 0 0 0 0 "none"; return 0
        fi
        _tre_w=$_tre_rem
        if [ "$_tre_hr" -ge 0 ] && [ "$_tre_hr" -lt "$_tre_w" ]; then _tre_w=$_tre_hr; fi
      else
        _tre_w=$_tre_hr
      fi
      push_sp
      eval "F${SP}_tto=\$_tre_to; F${SP}_tst=\$_tre_st; F${SP}_ten=\$_tre_env"
      if ! tty_q_fill_sh "$_tre_w" "$_tre_env"; then pop_sp; return 1; fi
      _tre_fr=$RET
      eval "_tre_to=\$F${SP}_tto; _tre_st=\$F${SP}_tst; _tre_env=\$F${SP}_ten"
      pop_sp
      if [ "$_tre_fr" -eq -1 ]; then
        tty_now_mono_ms_sh
        if tty_held_pop_expired_sh "$RET" 1; then return 0; fi
        tty_mk_key_ev_sh "eof" "" 0 0 0 0 "none"; return 0
      fi
      if [ "$_tre_fr" -eq 0 ]; then
        tty_now_mono_ms_sh; _tre_now2=$RET
        if tty_held_pop_expired_sh "$_tre_now2" 0; then return 0; fi
        if [ "$_tre_to" -eq 0 ] || { [ "$_tre_to" -gt 0 ] && [ $((_tre_now2 - _tre_st)) -ge "$_tre_to" ]; }; then
          tty_mk_key_ev_sh "timeout" "" 0 0 0 0 "none"; return 0
        fi
        continue
      fi
    fi
    tty_q_pop_sh; _tb0=$RET
    if [ "$_tb0" -eq 27 ]; then
      tty_q_len_sh
      if [ "$RET" -eq 0 ] && [ "$TTY_EOF_RAW" -eq 0 ]; then
        _tew=25; [ "$_tre_to" -eq 0 ] && _tew=0
        push_sp; eval "F${SP}_ten=\$_tre_env"
        if ! tty_q_fill_sh "$_tew" "$_tre_env"; then pop_sp; return 1; fi
        eval "_tre_env=\$F${SP}_ten"; pop_sp
      fi
      tty_q_len_sh
      if [ "$RET" -eq 0 ]; then
        tty_held_touch_sh "escape" 27 0 0 0
        tty_mk_key_ev_sh "$RET" "escape" 27 0 0 0 "vt"; return 0
      fi
      tty_q_peek_sh 0; _tb1=$RET
      if [ "$_tb1" -eq 91 ]; then
        tty_q_pop_sh
        _tseq=""; _tslen=0; _tfin=""
        while :; do
          tty_q_len_sh
          if [ "$RET" -eq 0 ] && [ "$TTY_EOF_RAW" -eq 0 ]; then
            push_sp; eval "F${SP}_tsq=\$_tseq; F${SP}_tsl=\$_tslen; F${SP}_ten=\$_tre_env"
            if ! tty_q_fill_sh 25 "$_tre_env"; then pop_sp; return 1; fi
            _tfr=$RET
            eval "_tseq=\$F${SP}_tsq; _tslen=\$F${SP}_tsl; _tre_env=\$F${SP}_ten"; pop_sp
            [ "$_tfr" -le 0 ] && break
          fi
          tty_q_len_sh; [ "$RET" -eq 0 ] && break
          tty_q_pop_sh; _tc=$RET
          if [ "$_tc" -eq 0 ]; then
            _tch="!"
          else
            byte_to_oct3_sh "$_tc"; _tcs=$(printf "${RET}x"); _tch=${_tcs%x}
          fi
          if [ "$_tc" -ge 64 ] && [ "$_tc" -le 126 ]; then _tfin=$_tch; break; fi
          if [ "$_tslen" -lt 63 ]; then _tseq="${_tseq}${_tch}"; _tslen=$((_tslen + 1)); else break; fi
        done
        if [ -n "$_tfin" ]; then tty_parse_csi_sh "$_tseq" "$_tfin"; return 0; fi
        tty_held_touch_sh "escape" 27 0 0 0
        tty_mk_key_ev_sh "$RET" "escape" 27 0 0 0 "vt"; return 0
      fi
      if [ "$_tb1" -eq 79 ]; then
        tty_q_pop_sh
        tty_q_len_sh
        if [ "$RET" -eq 0 ] && [ "$TTY_EOF_RAW" -eq 0 ]; then
          push_sp; eval "F${SP}_ten=\$_tre_env"
          if ! tty_q_fill_sh 25 "$_tre_env"; then pop_sp; return 1; fi
          eval "_tre_env=\$F${SP}_ten"; pop_sp
        fi
        tty_q_len_sh
        if [ "$RET" -gt 0 ]; then
          tty_q_pop_sh; _tc=$RET; _tkn=""
          case $_tc in
          80) _tkn="f1" ;; 81) _tkn="f2" ;; 82) _tkn="f3" ;; 83) _tkn="f4" ;;
          65) _tkn="up" ;; 66) _tkn="down" ;; 67) _tkn="right" ;; 68) _tkn="left" ;;
          72) _tkn="home" ;; 70) _tkn="end" ;;
          esac
          if [ -n "$_tkn" ]; then
            tty_held_touch_sh "$_tkn" 0 0 0 0
            tty_mk_key_ev_sh "$RET" "$_tkn" 0 0 0 0 "vt"; return 0
          fi
        fi
        tty_held_touch_sh "escape" 27 0 0 0
        tty_mk_key_ev_sh "$RET" "escape" 27 0 0 0 "vt"; return 0
      fi
      tty_q_pop_sh
      tty_parse_byte_sh "$RET" 1; return 0
    fi
    # UTF-8 multi-byte printable key
    if [ "$_tb0" -ge 194 ] && [ "$_tb0" -le 244 ]; then
      if [ "$_tb0" -lt 224 ]; then _tun=2; elif [ "$_tb0" -lt 240 ]; then _tun=3; else _tun=4; fi
      while :; do
        tty_q_len_sh
        [ "$RET" -ge $((_tun - 1)) ] && break
        [ "$TTY_EOF_RAW" -eq 1 ] && break
        push_sp; eval "F${SP}_tb0=\$_tb0; F${SP}_tun=\$_tun; F${SP}_ten=\$_tre_env"
        if ! tty_q_fill_sh 25 "$_tre_env"; then pop_sp; return 1; fi
        _tfr=$RET
        eval "_tb0=\$F${SP}_tb0; _tun=\$F${SP}_tun; _tre_env=\$F${SP}_ten"; pop_sp
        [ "$_tfr" -le 0 ] && break
      done
      tty_q_len_sh
      if [ "$RET" -ge $((_tun - 1)) ]; then
        _tuok=1; _tui=1
        while [ "$_tui" -lt "$_tun" ]; do
          tty_q_peek_sh $((_tui - 1))
          eval "_tub${_tui}=\$RET"
          if [ $((RET & 192)) -ne 128 ]; then _tuok=0; break; fi
          _tui=$((_tui + 1))
        done
        if [ "$_tuok" -eq 1 ]; then
          if [ "$_tun" -eq 2 ]; then
            _tucp=$(( ((_tb0 & 31) << 6) | (_tub1 & 63) ))
            [ "$_tucp" -lt 128 ] && _tuok=0
          elif [ "$_tun" -eq 3 ]; then
            _tucp=$(( ((_tb0 & 15) << 12) | ((_tub1 & 63) << 6) | (_tub2 & 63) ))
            if [ "$_tucp" -lt 2048 ] || { [ "$_tucp" -ge 55296 ] && [ "$_tucp" -le 57343 ]; }; then _tuok=0; fi
          else
            _tucp=$(( ((_tb0 & 7) << 18) | ((_tub1 & 63) << 12) | ((_tub2 & 63) << 6) | (_tub3 & 63) ))
            if [ "$_tucp" -lt 65536 ] || [ "$_tucp" -gt 1114111 ]; then _tuok=0; fi
          fi
          if [ "$_tuok" -eq 1 ]; then
            tty_q_drop_sh $((_tun - 1))
            byte_to_oct3_sh "$_tb0"; _tufmt=$RET
            _tui=1
            while [ "$_tui" -lt "$_tun" ]; do
              eval "byte_to_oct3_sh \"\$_tub${_tui}\""; _tufmt="${_tufmt}${RET}"
              _tui=$((_tui + 1))
            done
            _tus=$(printf "${_tufmt}x"); _tuk=${_tus%x}
            tty_held_touch_sh "$_tuk" "$_tucp" 0 0 0
            tty_mk_key_ev_sh "$RET" "$_tuk" "$_tucp" 0 0 0 "vt"; return 0
          fi
        fi
      fi
    fi
    tty_parse_byte_sh "$_tb0" 0; return 0
  done
}

# ---- Pure-Core Sound Synthesizer Tables & DSP (sh) -------------------------
audio_init_luts_sh() {
  [ "$AUDIO_LUTS_READY" -eq 1 ] && return 0
  _ai=0
  for _av in \
    8176 8662 9177 9723 10301 10913 11562 12250 \
    12978 13750 14568 15434 16352 17324 18354 19445 \
    20602 21827 23125 24500 25957 27500 29135 30868 \
    32703 34648 36708 38891 41203 43654 46249 48999 \
    51913 55000 58270 61735 65406 69296 73416 77782 \
    82407 87307 92499 97999 103826 110000 116541 123471 \
    130813 138591 146832 155563 164814 174614 184997 195998 \
    207652 220000 233082 246942 261626 277183 293665 311127 \
    329628 349228 369994 391995 415305 440000 466164 493883 \
    523251 554365 587330 622254 659255 698456 739989 783991 \
    830609 880000 932328 987767 1046502 1108731 1174659 1244508 \
    1318510 1396913 1479978 1567982 1661219 1760000 1864655 1975533 \
    2093005 2217461 2349318 2489016 2637020 2793826 2959955 3135963 \
    3322438 3520000 3729310 3951066 4186009 4434922 4698636 4978032 \
    5274041 5587652 5919911 6271927 6644875 7040000 7458620 7902133 \
    8372018 8869844 9397273 9956063 10548082 11175303 11839822 12543854
  do
    eval "AUDIO_MIDI_${_ai}=\$_av"
    _ai=$((_ai + 1))
  done
  _ai=0
  for _av in \
    0 804 1608 2410 3212 4011 4808 5602 6393 7179 7962 8739 9512 \
    10278 11039 11793 12539 13279 14010 14732 15446 16151 16846 17530 18204 18868 \
    19519 20159 20787 21403 22005 22594 23170 23731 24279 24811 25329 25832 26319 \
    26790 27245 27683 28105 28510 28898 29268 29621 29956 30273 30571 30852 31113 \
    31356 31580 31785 31971 32137 32285 32412 32521 32609 32678 32728 32757 32767
  do
    eval "AUDIO_S65_${_ai}=\$_av"
    _ai=$((_ai + 1))
  done
  AUDIO_LUTS_READY=1
}

audio_sine256_sh() {
  _asi=$(($1 & 255))
  if [ "$_asi" -le 64 ]; then eval "RET=\$AUDIO_S65_${_asi}"
  elif [ "$_asi" -le 128 ]; then eval "RET=\$AUDIO_S65_$((128 - _asi))"
  elif [ "$_asi" -le 192 ]; then eval "_asv=\$AUDIO_S65_$((_asi - 128))"; RET=$((-_asv))
  else eval "_asv=\$AUDIO_S65_$((256 - _asi))"; RET=$((-_asv))
  fi
}

audio_parse_note_sh() {
  # audio_parse_note_sh <caller> <vid> -> RET = freq_mhz
  audio_init_luts_sh
  _apn_c=$1; _apn_v=$2
  vtype _apn_t "$_apn_v"
  if [ "$_apn_t" = "I" ]; then
    vget _apn_m "$_apn_v"
    if [ "$_apn_m" -lt 0 ] || [ "$_apn_m" -gt 127 ]; then
      rerr "${_apn_c}: MIDI note must be 0..127"; return 1
    fi
    eval "RET=\$AUDIO_MIDI_${_apn_m}"; return 0
  fi
  if [ "$_apn_t" != "S" ]; then
    rerr "${_apn_c}: expected note str or MIDI int 0..127"; return 1
  fi
  vget _apn_s "$_apn_v"
  if [ "${#_apn_s}" -lt 2 ] || [ "${#_apn_s}" -gt 5 ]; then
    rerr "${_apn_c}: invalid note '${_apn_s}'"; return 1
  fi
  _apn_r=${_apn_s#?}; _apn_l=${_apn_s%"$_apn_r"}
  case $_apn_l in
  C|c) _apn_semi=0 ;; D|d) _apn_semi=2 ;; E|e) _apn_semi=4 ;; F|f) _apn_semi=5 ;;
  G|g) _apn_semi=7 ;; A|a) _apn_semi=9 ;; B|b) _apn_semi=11 ;;
  *) rerr "${_apn_c}: invalid note '${_apn_s}'"; return 1 ;;
  esac
  case $_apn_r in
  '#'*) _apn_semi=$((_apn_semi + 1)); _apn_r=${_apn_r#?} ;;
  b*)   _apn_semi=$((_apn_semi - 1)); _apn_r=${_apn_r#?} ;;
  esac
  case $_apn_r in
  -1|[0-9]) _apn_oct=$_apn_r ;;
  *) rerr "${_apn_c}: invalid note '${_apn_s}'"; return 1 ;;
  esac
  _apn_m=$(((_apn_oct + 1) * 12 + _apn_semi))
  if [ "$_apn_m" -lt 0 ] || [ "$_apn_m" -gt 127 ]; then
    rerr "${_apn_c}: note out of MIDI range (0..127)"; return 1
  fi
  eval "RET=\$AUDIO_MIDI_${_apn_m}"; return 0
}

audio_parse_spec_sh() {
  # audio_parse_spec_sh <caller> <map_vid_or_0> <is_seq> -> sets _asp_* globals
  _apc=$1; _apm=$2; _apsq=$3
  _asp_w=0; _asp_fmhz=440000; _asp_dur=250; [ "$_apsq" -eq 1 ] && _asp_dur=150
  _asp_sr=22050; _asp_amp=500; _asp_att=5; _asp_dec=20; _asp_sus=700; _asp_rel=20; _asp_seed=1
  [ "$_apm" -eq 0 ] && return 0
  if mget "$_apm" "wave"; then
    req_t "$_apc" "$RET" "S" || return 1; vget _aw "$RET"
    case $_aw in
    sine) _asp_w=0 ;; square) _asp_w=1 ;; triangle) _asp_w=2 ;; saw) _asp_w=3 ;; noise) _asp_w=4 ;;
    *) rerr "${_apc}: unknown wave '${_aw}' (expected sine|square|triangle|saw|noise)"; return 1 ;;
    esac
  fi
  if mget "$_apm" "sample_rate"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_sr "$RET"
    if [ "$_asp_sr" -lt 8000 ] || [ "$_asp_sr" -gt 48000 ]; then rerr "${_apc}: sample_rate must be 8000..48000"; return 1; fi
  fi
  if [ "$_apsq" -eq 1 ] && mget "$_apm" "tempo"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _atmp "$RET"
    if [ "$_atmp" -lt 20 ] || [ "$_atmp" -gt 600 ]; then rerr "${_apc}: tempo must be 20..600 BPM"; return 1; fi
    _asp_dur=$((60000 / _atmp))
  fi
  if mget "$_apm" "duration_ms"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_dur "$RET"
    if [ "$_asp_dur" -lt 1 ] || [ "$_asp_dur" -gt 60000 ]; then rerr "${_apc}: duration_ms must be 1..60000"; return 1; fi
  fi
  if mget "$_apm" "freq_mhz"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_fmhz "$RET"
    if [ "$_asp_fmhz" -lt 1 ] || [ "$_asp_fmhz" -gt 20000000 ]; then rerr "${_apc}: freq_mhz must be 1..20000000"; return 1; fi
  elif mget "$_apm" "freq_hz"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _afh "$RET"
    if [ "$_afh" -lt 1 ] || [ "$_afh" -gt 20000 ]; then rerr "${_apc}: freq_hz must be 1..20000"; return 1; fi
    _asp_fmhz=$((_afh * 1000))
  elif mget "$_apm" "note"; then
    audio_parse_note_sh "$_apc" "$RET" || return 1
    _asp_fmhz=$RET
  fi
  if mget "$_apm" "amp"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_amp "$RET"
    if [ "$_asp_amp" -lt 0 ] || [ "$_asp_amp" -gt 1000 ]; then rerr "${_apc}: amp must be 0..1000"; return 1; fi
  fi
  if mget "$_apm" "attack_ms"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_att "$RET"
    if [ "$_asp_att" -lt 0 ] || [ "$_asp_att" -gt 60000 ]; then rerr "${_apc}: attack_ms must be 0..60000"; return 1; fi
  fi
  if mget "$_apm" "decay_ms"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_dec "$RET"
    if [ "$_asp_dec" -lt 0 ] || [ "$_asp_dec" -gt 60000 ]; then rerr "${_apc}: decay_ms must be 0..60000"; return 1; fi
  fi
  if mget "$_apm" "sustain"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_sus "$RET"
    if [ "$_asp_sus" -lt 0 ] || [ "$_asp_sus" -gt 1000 ]; then rerr "${_apc}: sustain must be 0..1000"; return 1; fi
  fi
  if mget "$_apm" "release_ms"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_rel "$RET"
    if [ "$_asp_rel" -lt 0 ] || [ "$_asp_rel" -gt 60000 ]; then rerr "${_apc}: release_ms must be 0..60000"; return 1; fi
  fi
  if mget "$_apm" "seed"; then
    req_t "$_apc" "$RET" "I" || return 1; vget _asp_seed "$RET"
    _asp_seed=$((_asp_seed & 4294967295))
  fi
  return 0
}

audio_synth_append_sh() {
  # audio_synth_append_sh <list_id> <wave> <fmhz> <dur> <sr> <amp> <att> <dec> <sus> <rel> <seed>
  _asa_l=$1; _asa_w=$2; _asa_fm=$3; _asa_du=$4; _asa_sr=$5
  _asa_am=$6; _asa_at=$7; _asa_dc=$8; _asa_su=$9
  shift 9; _asa_rl=$1; _asa_sd=$2
  _asa_n=$(( (_asa_sr * _asa_du) / 1000 ))
  [ "$_asa_n" -le 0 ] && return 0
  # Bit-exact Python3 accelerator when available & n > 64
  if [ "$_asa_n" -gt 64 ] && command -v python3 >/dev/null 2>&1; then
    _asa_raw=$(python3 -I -W ignore -c '
import sys
w,fm,du,sr,am,at,dc,su,rl,sd = [int(x) for x in sys.argv[1:]]
S65 = (0,804,1608,2410,3212,4011,4808,5602,6393,7179,7962,8739,9512,
10278,11039,11793,12539,13279,14010,14732,15446,16151,16846,17530,18204,18868,
19519,20159,20787,21403,22005,22594,23170,23731,24279,24811,25329,25832,26319,
26790,27245,27683,28105,28510,28898,29268,29621,29956,30273,30571,30852,31113,
31356,31580,31785,31971,32137,32285,32412,32521,32609,32678,32728,32757,32767)
def s256(i):
    i &= 255
    if i <= 64: return S65[i]
    if i <= 128: return S65[128 - i]
    if i <= 192: return -S65[i - 128]
    return -S65[256 - i]
n = (sr * du) // 1000
att_n = (sr * at) // 1000
dec_n = (sr * dc) // 1000
rel_n = min(n, (sr * rl) // 1000)
rel_st = n - rel_n
ph = 0
step = ((fm * 1073741824) // (sr * 250)) & 0xFFFFFFFF
rng = (sd & 0xFFFFFFFF) or 2463534242
out = []
for i in range(n):
    if att_n > 0 and i < att_n: e = (i * 1000) // att_n
    elif dec_n > 0 and i < att_n + dec_n: e = 1000 - ((i - att_n) * (1000 - su)) // dec_n
    else: e = su
    if rel_n > 0 and i >= rel_st: e = (e * (n - i)) // rel_n
    if w == 0:
        idx = (ph >> 24) & 255; fr = (ph >> 16) & 255
        y0 = s256(idx); y1 = s256((idx + 1) & 255); d = y1 - y0
        raw = y0 + ((d * fr) >> 8) if d >= 0 else y0 - (((-d) * fr) >> 8)
    elif w == 1:
        raw = -32767 if ((ph >> 31) & 1) else 32767
    elif w == 2:
        q = (ph >> 16) & 65535
        raw = (q * 2 - 32767) if q < 32768 else (98301 - q * 2)
        if raw > 32767: raw = 32767
        elif raw < -32767: raw = -32767
    elif w == 3:
        raw = ((ph >> 16) & 65535) - 32768
    else:
        rng = (rng ^ ((rng << 13) & 0xFFFFFFFF)) & 0xFFFFFFFF
        rng = (rng ^ (rng >> 17)) & 0xFFFFFFFF
        rng = (rng ^ ((rng << 5) & 0xFFFFFFFF)) & 0xFFFFFFFF
        raw = (rng & 65535) - 32768
    ph = (ph + step) & 0xFFFFFFFF
    neg = raw < 0; a = -raw if neg else raw
    m = (((a * e) // 1000) * am) // 1000
    s = -m if neg else m
    if s > 32767: s = 32767
    elif s < -32768: s = -32768
    out.append(str(s))
print(" ".join(out))
' "$_asa_w" "$_asa_fm" "$_asa_du" "$_asa_sr" "$_asa_am" "$_asa_at" "$_asa_dc" "$_asa_su" "$_asa_rl" "$_asa_sd" 2>/dev/null) || _asa_raw=""
    if [ -n "$_asa_raw" ]; then
      for _asv in $_asa_raw; do lpushi "$_asa_l" "$_asv"; done
      return 0
    fi
  fi
  # Pure POSIX sh fallback (100% bit-identical to C & Python3, works under PATH="")
  audio_init_luts_sh
  _att_n=$(( (_asa_sr * _asa_at) / 1000 ))
  _dec_n=$(( (_asa_sr * _asa_dc) / 1000 ))
  _rel_n=$(( (_asa_sr * _asa_rl) / 1000 ))
  [ "$_rel_n" -gt "$_asa_n" ] && _rel_n=$_asa_n
  _rel_st=$((_asa_n - _rel_n))
  _ph=0
  _step=$(( ((_asa_fm * 1073741824) / (_asa_sr * 250)) & 4294967295 ))
  _rng=$((_asa_sd & 4294967295)); [ "$_rng" -eq 0 ] && _rng=2463534242
  _i=0
  while [ "$_i" -lt "$_asa_n" ]; do
    if [ "$_att_n" -gt 0 ] && [ "$_i" -lt "$_att_n" ]; then
      _e=$(( (_i * 1000) / _att_n ))
    elif [ "$_dec_n" -gt 0 ] && [ "$_i" -lt $((_att_n + _dec_n)) ]; then
      _e=$(( 1000 - ((_i - _att_n) * (1000 - _asa_su)) / _dec_n ))
    else
      _e=$_asa_su
    fi
    if [ "$_rel_n" -gt 0 ] && [ "$_i" -ge "$_rel_st" ]; then
      _e=$(( (_e * (_asa_n - _i)) / _rel_n ))
    fi
    if [ "$_asa_w" -eq 0 ]; then
      _idx=$(( (_ph >> 24) & 255 )); _fr=$(( (_ph >> 16) & 255 ))
      audio_sine256_sh "$_idx"; _y0=$RET
      audio_sine256_sh $(( (_idx + 1) & 255 )); _y1=$RET
      _d=$((_y1 - _y0))
      if [ "$_d" -ge 0 ]; then _raw=$(( _y0 + ((_d * _fr) >> 8) ))
      else _raw=$(( _y0 - (((-_d) * _fr) >> 8) )); fi
    elif [ "$_asa_w" -eq 1 ]; then
      if [ $(( (_ph >> 31) & 1 )) -ne 0 ]; then _raw=-32767; else _raw=32767; fi
    elif [ "$_asa_w" -eq 2 ]; then
      _q=$(( (_ph >> 16) & 65535 ))
      if [ "$_q" -lt 32768 ]; then _raw=$((_q * 2 - 32767)); else _raw=$((98301 - _q * 2)); fi
      [ "$_raw" -gt 32767 ] && _raw=32767
      [ "$_raw" -lt -32767 ] && _raw=-32767
    elif [ "$_asa_w" -eq 3 ]; then
      _raw=$(( ((_ph >> 16) & 65535) - 32768 ))
    else
      _rng=$(( (_rng ^ ((_rng << 13) & 4294967295)) & 4294967295 ))
      _rng=$(( (_rng ^ (_rng >> 17)) & 4294967295 ))
      _rng=$(( (_rng ^ ((_rng << 5) & 4294967295)) & 4294967295 ))
      _raw=$(( (_rng & 65535) - 32768 ))
    fi
    _ph=$(( (_ph + _step) & 4294967295 ))
    if [ "$_raw" -lt 0 ]; then _neg=1; _a=$((-_raw)); else _neg=0; _a=$_raw; fi
    _m=$(( (((_a * _e) / 1000) * _asa_am) / 1000 ))
    if [ "$_neg" -eq 1 ]; then _s=$((-_m)); else _s=$_m; fi
    [ "$_s" -gt 32767 ] && _s=32767
    [ "$_s" -lt -32768 ] && _s=-32768
    lpushi "$_asa_l" "$_s"
    _i=$((_i + 1))
  done
}

call_builtin_game_audio() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  # ---- Real-Time Non-Canonical Game Input (core) ----
  tty/with-raw)
    ac 1 2 || return 1
    _tw_opts=0
    if [ "$_ac" -eq 1 ]; then
      get_v1; _tw_th=$_v1
    else
      get_v12; rt "$_v1" M || return 1; _tw_opts=$_v1; _tw_th=$_v2
    fi
    vtype _tw_tt "$_tw_th"
    if [ "$_tw_tt" != "F" ] && [ "$_tw_tt" != "P" ]; then
      rerr "tty/with-raw: expected callable thunk"; return 1
    fi
    _tw_k=1; _tw_a=0; _tw_c=0; _tw_m=0; _tw_rel=$TTY_REL_MS
    if [ "$_tw_opts" -ne 0 ]; then
      if mget "$_tw_opts" "kitty"; then req_t "tty/with-raw kitty" "$RET" "B" || return 1; vget _tw_k "$RET"; fi
      if mget "$_tw_opts" "alt_screen"; then req_t "tty/with-raw alt_screen" "$RET" "B" || return 1; vget _tw_a "$RET"; fi
      if mget "$_tw_opts" "hide_cursor"; then req_t "tty/with-raw hide_cursor" "$RET" "B" || return 1; vget _tw_c "$RET"; fi
      if mget "$_tw_opts" "mouse"; then req_t "tty/with-raw mouse" "$RET" "B" || return 1; vget _tw_m "$RET"; fi
      if mget "$_tw_opts" "release_ms"; then
        req_t "tty/with-raw release_ms" "$RET" "I" || return 1; vget _tw_rel "$RET"
        if [ "$_tw_rel" -lt 10 ] || [ "$_tw_rel" -gt 5000 ]; then
          rerr "tty/with-raw: release_ms must be 10..5000"; return 1
        fi
      fi
    fi
    _tw_prel=$TTY_REL_MS; _tw_pdep=$TTY_RAW_DEPTH
    TTY_REL_MS=$_tw_rel
    if [ "$_tw_pdep" -eq 0 ]; then
      TTY_HAS_STTY=0; TTY_SAVED_STTY=""
      TTY_SEQ_K=$_tw_k; TTY_SEQ_A=$_tw_a; TTY_SEQ_C=$_tw_c; TTY_SEQ_M=$_tw_m
      if [ -t 0 ] && command -v stty >/dev/null 2>&1; then
        if TTY_SAVED_STTY=$(stty -g 2>/dev/null); then
          TTY_HAS_STTY=1
          stty -echo -icanon -isig -ixon -icrnl min 0 time 0 2>/dev/null || true
        fi
      fi
      if [ -t 1 ]; then
        [ "$_tw_a" -eq 1 ] && printf '\033[?1049h'
        [ "$_tw_c" -eq 1 ] && printf '\033[?25l'
        [ "$_tw_k" -eq 1 ] && printf '\033[>11u'
        [ "$_tw_m" -eq 1 ] && printf '\033[?1000h\033[?1002h\033[?1006h'
      fi
      tty_raw_install_sigs_sh
    fi
    TTY_RAW_DEPTH=$((TTY_RAW_DEPTH + 1))
    mkl; _tw_ea=$RET
    push_sp
    eval "F${SP}_twp=\$_tw_prel; F${SP}_twd=\$_tw_pdep"
    callv "$_tw_th" "$_tw_ea" "$_benv"
    _tw_rc=$?; _tw_rv=$RET
    eval "_tw_prel=\$F${SP}_twp; _tw_pdep=\$F${SP}_twd"
    pop_sp
    TTY_REL_MS=$_tw_prel
    if [ "$_tw_pdep" -eq 0 ]; then
      tty_raw_restore_sh
      tty_raw_restore_sigs_sh
    else
      TTY_RAW_DEPTH=$((TTY_RAW_DEPTH - 1))
    fi
    RET=$_tw_rv; return "$_tw_rc"
    ;;
  tty/read-event)
    ac 0 1 || return 1
    _tre_ms=-1
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" I || return 1; vget _tre_ms "$_v1"
      if [ "$_tre_ms" -lt -1 ] || [ "$_tre_ms" -gt 86400000 ]; then
        rerr "tty/read-event: timeout-ms must be -1..86400000"; return 1
      fi
    fi
    tty_read_event_sh "$_tre_ms" "$_benv"
    return $?
    ;;
  tty/read-key)
    ac 0 1 || return 1
    _trk_ms=-1
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" I || return 1; vget _trk_ms "$_v1"
      if [ "$_trk_ms" -lt -1 ] || [ "$_trk_ms" -gt 86400000 ]; then
        rerr "tty/read-key: timeout-ms must be -1..86400000"; return 1
      fi
    fi
    _trk_st=0; [ "$_trk_ms" -gt 0 ] && { tty_now_mono_ms_sh; _trk_st=$RET; }
    while :; do
      _trk_rem=$_trk_ms
      if [ "$_trk_ms" -gt 0 ]; then
        tty_now_mono_ms_sh
        _trk_rem=$((_trk_ms - (RET - _trk_st)))
        if [ "$_trk_rem" -le 0 ]; then RET=$V_NIL; return 0; fi
      fi
      push_sp; eval "F${SP}_tkms=\$_trk_ms; F${SP}_tkst=\$_trk_st; F${SP}_tken=\$_benv"
      if ! tty_read_event_sh "$_trk_rem" "$_benv"; then pop_sp; return 1; fi
      _trk_ev=$RET
      eval "_trk_ms=\$F${SP}_tkms; _trk_st=\$F${SP}_tkst; _benv=\$F${SP}_tken"
      pop_sp
      if ! mget "$_trk_ev" "type"; then RET=$V_NIL; return 0; fi
      vget _trk_tp "$RET"
      case $_trk_tp in
      down|repeat)
        if mget "$_trk_ev" "key"; then return 0; fi
        mks ""; return 0 ;;
      timeout|eof) RET=$V_NIL; return 0 ;;
      esac
    done
    ;;

  # ---- Pure-Core Sound Synthesizer & WAV Codec (core) ----
  'audio/note->hz')
    ac 1 1 || return 1; get_v1
    audio_parse_note_sh "audio/note->hz" "$_v1" || return 1
    mki "$RET"; return 0
    ;;
  audio/synth)
    ac 1 1 || return 1; get_v1; rt "$_v1" M || return 1
    audio_parse_spec_sh "audio/synth" "$_v1" 0 || return 1
    _as_n=$(( (_asp_sr * _asp_dur) / 1000 ))
    if [ "$_as_n" -gt 2646000 ]; then rerr "audio/synth: output exceeds 2646000 sample limit"; return 1; fi
    mkl; _as_out=$RET
    audio_synth_append_sh "$_as_out" "$_asp_w" "$_asp_fmhz" "$_asp_dur" "$_asp_sr" "$_asp_amp" "$_asp_att" "$_asp_dec" "$_asp_sus" "$_asp_rel" "$_asp_seed"
    RET=$_as_out; return 0
    ;;
  audio/seq)
    ac 1 2 || return 1; get_v1; rt "$_v1" S || return 1; vget _aq_mml "$_v1"
    _aq_opt=0
    if [ "$_ac" -eq 2 ]; then lget _v2 "$_al" 1; rt "$_v2" M || return 1; _aq_opt=$_v2; fi
    audio_parse_spec_sh "audio/seq" "$_aq_opt" 1 || return 1
    _aq_bw=$_asp_w; _aq_bdur=$_asp_dur; _aq_bsr=$_asp_sr; _aq_bamp=$_asp_amp
    _aq_batt=$_asp_att; _aq_bdec=$_asp_dec; _aq_bsus=$_asp_sus; _aq_brel=$_asp_rel; _aq_bsd=$_asp_seed
    mkl; _aq_out=$RET
    # Pass 1 finds each error and the limit before pass 2 computes a sample
    for _aq_pass in 1 2; do
    _aq_tot=0
    # Split MML on ASCII whitespace (space/tab/CR/LF) without globbing
    _aq_oifs=$IFS; IFS=" ${TAB}${NL}${CR}"
    set -f
    for _aq_tok in $_aq_mml; do
      set +f; IFS=$_aq_oifs
      case $_aq_tok in
      *:*)
        _aq_nt=${_aq_tok%%:*}; _aq_ds=${_aq_tok#*:}
        case $_aq_ds in
        ''|*[!0-9]*) rerr "audio/seq: invalid step duration in '${_aq_tok}'"; return 1 ;;
        esac
        _aq_d=$_aq_ds
        while [ "${#_aq_d}" -gt 1 ]; do case $_aq_d in 0*) _aq_d=${_aq_d#0} ;; *) break ;; esac; done
        if [ "${#_aq_d}" -gt 6 ] || [ "$_aq_d" -lt 1 ] || [ "$_aq_d" -gt 60000 ]; then
          rerr "audio/seq: invalid step duration in '${_aq_tok}'"; return 1
        fi ;;
      *) _aq_nt=$_aq_tok; _aq_d=$_aq_bdur ;;
      esac
      _aq_ns=$(( (_aq_bsr * _aq_d) / 1000 ))
      _aq_tot=$((_aq_tot + _aq_ns))
      if [ "$_aq_tot" -gt 2646000 ]; then rerr "audio/seq: output exceeds 2646000 sample limit"; return 1; fi
      case $_aq_nt in
      R|r|-)
        _aq_k=0; if [ "$_aq_pass" -eq 1 ]; then _aq_k=$_aq_ns; fi
        while [ "$_aq_k" -lt "$_aq_ns" ]; do lpushi "$_aq_out" 0; _aq_k=$((_aq_k + 1)); done ;;
      *)
        mks "$_aq_nt"; _aq_nv=$RET
        audio_parse_note_sh "audio/seq" "$_aq_nv" || return 1
        _aq_fm=$RET
        [ "$_aq_pass" -eq 1 ] || audio_synth_append_sh "$_aq_out" "$_aq_bw" "$_aq_fm" "$_aq_d" "$_aq_bsr" "$_aq_bamp" "$_aq_batt" "$_aq_bdec" "$_aq_bsus" "$_aq_brel" "$_aq_bsd" ;;
      esac
      set -f; IFS=" ${TAB}${NL}${CR}"
    done
    set +f; IFS=$_aq_oifs
    done
    RET=$_aq_out; return 0
    ;;
  audio/mix)
    ac 1 2 || return 1; get_v1; rt "$_v1" L || return 1
    _am_g=1000
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _am_g "$_v2"
      if [ "$_am_g" -lt 0 ] || [ "$_am_g" -gt 10000 ]; then rerr "audio/mix: gain must be 0..10000"; return 1; fi
    fi
    llen _am_nt "$_v1"
    if [ "$_am_nt" -gt 64 ]; then rerr "audio/mix: too many tracks (limit: 64)"; return 1; fi
    if [ "$_am_nt" -eq 0 ]; then mkl; return 0; fi
    _am_max=0; _am_t=0
    while [ "$_am_t" -lt "$_am_nt" ]; do
      lget _am_tr "$_v1" "$_am_t"
      vtype _am_tt "$_am_tr"
      if [ "$_am_tt" != "L" ]; then rerr "audio/mix: track ${_am_t} must be a list"; return 1; fi
      llen _am_tl "$_am_tr"
      if [ "$_am_tl" -gt 2646000 ]; then rerr "audio/mix: track exceeds 2646000 sample limit"; return 1; fi
      [ "$_am_tl" -gt "$_am_max" ] && _am_max=$_am_tl
      _am_i=0
      while [ "$_am_i" -lt "$_am_tl" ]; do
        lget _am_el "$_am_tr" "$_am_i"
        vtype _am_et "$_am_el"
        if [ "$_am_et" != "I" ]; then rerr "audio/mix: sample must be int -32768..32767"; return 1; fi
        vget _am_sv "$_am_el"
        if [ "$_am_sv" -lt -32768 ] || [ "$_am_sv" -gt 32767 ]; then rerr "audio/mix: sample must be int -32768..32767"; return 1; fi
        _am_i=$((_am_i + 1))
      done
      eval "_am_tid_${_am_t}=\$_am_tr; _am_tln_${_am_t}=\$_am_tl"
      _am_t=$((_am_t + 1))
    done
    mkl; _am_out=$RET; _am_i=0
    while [ "$_am_i" -lt "$_am_max" ]; do
      _am_acc=0; _am_t=0
      while [ "$_am_t" -lt "$_am_nt" ]; do
        eval "_am_tl=\$_am_tln_${_am_t}"
        if [ "$_am_i" -lt "$_am_tl" ]; then
          eval "_am_tr=\$_am_tid_${_am_t}"
          lget _am_el "$_am_tr" "$_am_i"; vget _am_sv "$_am_el"
          _am_acc=$((_am_acc + _am_sv))
        fi
        _am_t=$((_am_t + 1))
      done
      if [ "$_am_acc" -lt 0 ]; then _am_neg=1; _am_a=$((-_am_acc)); else _am_neg=0; _am_a=$_am_acc; fi
      _am_m=$(( (_am_a * _am_g) / 1000 ))
      if [ "$_am_neg" -eq 1 ]; then _am_s=$((-_am_m)); else _am_s=$_am_m; fi
      [ "$_am_s" -gt 32767 ] && _am_s=32767
      [ "$_am_s" -lt -32768 ] && _am_s=-32768
      lpushi "$_am_out" "$_am_s"
      _am_i=$((_am_i + 1))
    done
    RET=$_am_out; return 0
    ;;
  audio/wav-encode)
    ac 1 2 || return 1; get_v1; rt "$_v1" L || return 1
    _we_sr=22050
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _we_sr "$_v2"
      if [ "$_we_sr" -lt 8000 ] || [ "$_we_sr" -gt 48000 ]; then rerr "audio/wav-encode: sample_rate must be 8000..48000"; return 1; fi
    fi
    llen _we_ns "$_v1"
    if [ "$_we_ns" -gt 2646000 ]; then rerr "audio/wav-encode: exceeds 2646000 sample limit"; return 1; fi
    _we_dsz=$((_we_ns * 2)); _we_rsz=$((36 + _we_dsz)); _we_br=$((_we_sr * 2))
    mkl; _we_out=$RET
    # 44-byte RIFF/WAVE header
    for _wb in 82 73 70 70 \
      $((_we_rsz & 255)) $(((_we_rsz >> 8) & 255)) $(((_we_rsz >> 16) & 255)) $(((_we_rsz >> 24) & 255)) \
      87 65 86 69 102 109 116 32 \
      16 0 0 0 1 0 1 0 \
      $((_we_sr & 255)) $(((_we_sr >> 8) & 255)) $(((_we_sr >> 16) & 255)) $(((_we_sr >> 24) & 255)) \
      $((_we_br & 255)) $(((_we_br >> 8) & 255)) $(((_we_br >> 16) & 255)) $(((_we_br >> 24) & 255)) \
      2 0 16 0 100 97 116 97 \
      $((_we_dsz & 255)) $(((_we_dsz >> 8) & 255)) $(((_we_dsz >> 16) & 255)) $(((_we_dsz >> 24) & 255))
    do
      lpushi "$_we_out" "$_wb"
    done
    _we_i=0
    while [ "$_we_i" -lt "$_we_ns" ]; do
      lget _we_el "$_v1" "$_we_i"; vtype _we_et "$_we_el"
      if [ "$_we_et" != "I" ]; then rerr "audio/wav-encode: sample must be int -32768..32767"; return 1; fi
      vget _we_sv "$_we_el"
      if [ "$_we_sv" -lt -32768 ] || [ "$_we_sv" -gt 32767 ]; then rerr "audio/wav-encode: sample must be int -32768..32767"; return 1; fi
      _we_u=$((_we_sv & 65535))
      lpushi "$_we_out" $((_we_u & 255))
      lpushi "$_we_out" $(((_we_u >> 8) & 255))
      _we_i=$((_we_i + 1))
    done
    RET=$_we_out; return 0
    ;;
  audio/wav-decode)
    ac 1 1 || return 1; get_v1; rt "$_v1" L || return 1
    b64_read_byte_list_sh "audio/wav-decode" "$_v1" "SHAB" || return 1
    _wd_n=$RET
    if [ "$_wd_n" -gt 16777216 ]; then rerr "audio/wav-decode: input exceeds 16 MiB limit"; return 1; fi
    if [ "$_wd_n" -lt 44 ] || [ "$SHAB_0" -ne 82 ] || [ "$SHAB_1" -ne 73 ] || [ "$SHAB_2" -ne 70 ] || [ "$SHAB_3" -ne 70 ] || \
       [ "$SHAB_8" -ne 87 ] || [ "$SHAB_9" -ne 65 ] || [ "$SHAB_10" -ne 86 ] || [ "$SHAB_11" -ne 69 ]; then
      rerr "audio/wav-decode: invalid RIFF/WAVE header"; return 1
    fi
    _wd_hf=0; _wd_hd=0; _wd_fmt=0; _wd_ch=0; _wd_sr=0; _wd_bits=0; _wd_doff=0; _wd_dsz=0; _wd_pos=12
    while [ $((_wd_pos + 8)) -le "$_wd_n" ]; do
      eval "_c0=\$SHAB_${_wd_pos}; _c1=\$SHAB_$((_wd_pos+1)); _c2=\$SHAB_$((_wd_pos+2)); _c3=\$SHAB_$((_wd_pos+3))"
      eval "_s0=\$SHAB_$((_wd_pos+4)); _s1=\$SHAB_$((_wd_pos+5)); _s2=\$SHAB_$((_wd_pos+6)); _s3=\$SHAB_$((_wd_pos+7))"
      _wd_csz=$(( _s0 | (_s1 << 8) | (_s2 << 16) | (_s3 << 24) ))
      if [ "$_wd_csz" -gt $((_wd_n - _wd_pos - 8)) ]; then rerr "audio/wav-decode: truncated WAV chunk"; return 1; fi
      if [ "$_c0" -eq 102 ] && [ "$_c1" -eq 109 ] && [ "$_c2" -eq 116 ] && [ "$_c3" -eq 32 ] && [ "$_wd_hf" -eq 0 ]; then
        if [ "$_wd_csz" -lt 16 ]; then rerr "audio/wav-decode: invalid fmt chunk"; return 1; fi
        eval "_f0=\$SHAB_$((_wd_pos+8)); _f1=\$SHAB_$((_wd_pos+9))"
        eval "_h0=\$SHAB_$((_wd_pos+10)); _h1=\$SHAB_$((_wd_pos+11))"
        eval "_r0=\$SHAB_$((_wd_pos+12)); _r1=\$SHAB_$((_wd_pos+13)); _r2=\$SHAB_$((_wd_pos+14)); _r3=\$SHAB_$((_wd_pos+15))"
        eval "_b0=\$SHAB_$((_wd_pos+22)); _b1=\$SHAB_$((_wd_pos+23))"
        _wd_fmt=$(( _f0 | (_f1 << 8) ))
        _wd_ch=$(( _h0 | (_h1 << 8) ))
        _wd_sr=$(( _r0 | (_r1 << 8) | (_r2 << 16) | (_r3 << 24) ))
        _wd_bits=$(( _b0 | (_b1 << 8) ))
        _wd_hf=1
      elif [ "$_c0" -eq 100 ] && [ "$_c1" -eq 97 ] && [ "$_c2" -eq 116 ] && [ "$_c3" -eq 97 ] && [ "$_wd_hd" -eq 0 ]; then
        _wd_doff=$((_wd_pos + 8)); _wd_dsz=$_wd_csz; _wd_hd=1
      fi
      if [ "$_wd_hf" -eq 1 ] && [ "$_wd_hd" -eq 1 ]; then break; fi
      _wd_st=$((8 + _wd_csz))
      if [ $((_wd_csz & 1)) -ne 0 ] && [ "$_wd_st" -lt $((_wd_n - _wd_pos)) ]; then _wd_st=$((_wd_st + 1)); fi
      _wd_pos=$((_wd_pos + _wd_st))
    done
    if [ "$_wd_hf" -eq 0 ] || [ "$_wd_hd" -eq 0 ]; then rerr "audio/wav-decode: missing fmt or data chunk"; return 1; fi
    if [ "$_wd_fmt" -ne 1 ] || [ "$_wd_bits" -ne 16 ] || [ "$_wd_ch" -lt 1 ] || [ "$_wd_ch" -gt 2 ] || [ "$_wd_sr" -eq 0 ] || [ $((_wd_dsz % (_wd_ch * 2))) -ne 0 ]; then
      rerr "audio/wav-decode: unsupported WAV format (requires 16-bit PCM, 1-2 channels)"; return 1
    fi
    _wd_ns=$((_wd_dsz / 2))
    if [ "$_wd_ns" -gt 2646000 ]; then rerr "audio/wav-decode: exceeds 2646000 sample limit"; return 1; fi
    mkl; _wd_sl=$RET; _wd_i=0
    while [ "$_wd_i" -lt "$_wd_ns" ]; do
      eval "_u0=\$SHAB_$((_wd_doff + _wd_i * 2)); _u1=\$SHAB_$((_wd_doff + _wd_i * 2 + 1))"
      _wu=$(( _u0 | (_u1 << 8) ))
      if [ "$_wu" -ge 32768 ]; then _wsv=$((_wu - 65536)); else _wsv=$_wu; fi
      lpushi "$_wd_sl" "$_wsv"
      _wd_i=$((_wd_i + 1))
    done
    mkm; _wd_m=$RET
    mputi "$_wd_m" "sample_rate" "$_wd_sr"
    mputi "$_wd_m" "channels" "$_wd_ch"
    mputi "$_wd_m" "bits" "$_wd_bits"
    mput "$_wd_m" "samples" "$_wd_sl"
    RET=$_wd_m; return 0
    ;;

  # ---- Explicit Audio Playback Capability (cap: audio) ----
  audio/play)
    ac 1 2 || return 1
    req_cap "audio" || return 1
    get_v1; rt "$_v1" L || return 1
    _ap_async=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      vtype _ap_t2 "$_v2"
      if [ "$_ap_t2" != "N" ]; then
        rt "$_v2" M || return 1
        if mget "$_v2" "async"; then
          req_t "audio/play async" "$RET" "B" || return 1
          vget _ap_async "$RET"
        fi
      fi
    fi
    b64_read_byte_list_sh "audio/play" "$_v1" "SHAB" || return 1
    _ap_n=$RET
    if [ "$_ap_n" -gt 16777216 ]; then rerr "audio/play: input exceeds 16 MiB limit"; return 1; fi
    if [ "$_ap_n" -lt 44 ] || [ "$SHAB_0" -ne 82 ] || [ "$SHAB_1" -ne 73 ] || [ "$SHAB_2" -ne 70 ] || [ "$SHAB_3" -ne 70 ] || \
       [ "$SHAB_8" -ne 87 ] || [ "$SHAB_9" -ne 65 ] || [ "$SHAB_10" -ne 86 ] || [ "$SHAB_11" -ne 69 ]; then
      rerr "audio/play: invalid RIFF/WAVE bytes"; return 1
    fi
    if ! mk_priv_tmpdir_sh "shimu_aud_"; then rerr "audio/play: cannot create temp dir"; return 1; fi
    _ap_dir=$RET; _ap_wf="${_ap_dir}/clip.wav"; _ap_ef="${_ap_dir}/err"
    if ! gz_write_bin_sh "$_ap_n" "$_ap_wf"; then
      rm -rf -- "$_ap_dir" 2>/dev/null || /bin/rm -rf -- "$_ap_dir" 2>/dev/null || true
      rerr "audio/play: cannot write temp wav"; return 1
    fi
    _ap_bin=${CAP_AUDIO_BIN:-$CAP_AUDIO}
    case $CAP_AUDIO in
    pw-play|paplay|aplay|afplay|ffplay|powershell) ;;
    *)
      rm -rf -- "$_ap_dir" 2>/dev/null || /bin/rm -rf -- "$_ap_dir" 2>/dev/null || true
      rerr "audio/play: no audio playback backend available"; return 1 ;;
    esac
    if [ "$_ap_async" -eq 1 ]; then
      (
        ipc_close_in_subshell_sh
        case $CAP_AUDIO in
        pw-play)    "$_ap_bin" -- "$_ap_wf" >/dev/null 2>&1 ;;
        paplay)     "$_ap_bin" -- "$_ap_wf" >/dev/null 2>&1 ;;
        aplay)      "$_ap_bin" -q -- "$_ap_wf" >/dev/null 2>&1 ;;
        afplay)     "$_ap_bin" -- "$_ap_wf" >/dev/null 2>&1 ;;
        ffplay)     "$_ap_bin" -nodisp -autoexit -loglevel quiet -- "$_ap_wf" >/dev/null 2>&1 ;;
        powershell) "$_ap_bin" -NoProfile -Command '(New-Object Media.SoundPlayer $args[0]).PlaySync()' "$_ap_wf" >/dev/null 2>&1 ;;
        esac
        rm -rf -- "$_ap_dir" 2>/dev/null || /bin/rm -rf -- "$_ap_dir" 2>/dev/null || true
      ) </dev/null >/dev/null 2>&1 &
      RET=$V_TRUE; return 0
    fi
    _ap_rc=1
    case $CAP_AUDIO in
    pw-play)    "$_ap_bin" -- "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    paplay)     "$_ap_bin" -- "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    aplay)      "$_ap_bin" -q -- "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    afplay)     "$_ap_bin" -- "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    ffplay)     "$_ap_bin" -nodisp -autoexit -loglevel quiet -- "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    powershell) "$_ap_bin" -NoProfile -Command '(New-Object Media.SoundPlayer $args[0]).PlaySync()' "$_ap_wf" >"$_ap_ef" 2>&1; _ap_rc=$? ;;
    esac
    _ap_emsg=""
    [ -r "$_ap_ef" ] && { read_file_exact "$_ap_ef"; strip_trailing_nl_str "$RET"; _ap_emsg=$RET; }
    rm -rf -- "$_ap_dir" 2>/dev/null || /bin/rm -rf -- "$_ap_dir" 2>/dev/null || true
    if [ "$_ap_rc" -ne 0 ]; then
      rerr "audio/play: ${_ap_emsg:-playback failed}"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;
  audio/backends)
    ac 0 0 || return 1
    _ab_pipe=0
    if [ "$CAP_OS" != "macos" ] && [ "$CAP_OS" != "windows" ]; then
      if find_path_exe_sh paplay || find_path_exe_sh pw-cat || find_path_exe_sh aplay; then _ab_pipe=1; fi
    fi
    _ab_def="headless"
    [ "$_ab_pipe" -eq 1 ] && _ab_def="pipe"
    mkm; _ab_m=$RET
    if [ "$_ab_pipe" -eq 1 ]; then mput "$_ab_m" "pipe" "$V_TRUE"; else mput "$_ab_m" "pipe" "$V_FALSE"; fi
    mput "$_ab_m" "coreaudio" "$V_FALSE"
    mput "$_ab_m" "winmm"     "$V_FALSE"
    mput "$_ab_m" "webaudio"  "$V_FALSE"
    mput "$_ab_m" "headless"  "$V_TRUE"
    mputs "$_ab_m" "default"  "$_ab_def"
    RET=$_ab_m; return 0
    ;;
  audio/open)
    ac 0 1 || return 1
    req_cap "audio" || return 1
    _ao_rate=22050; _ao_ch=1; _ao_req="auto"
    if [ "$_ac" -eq 1 ]; then
      get_v1
      vtype _ao_t "$_v1"
      if [ "$_ao_t" = "M" ]; then
        if mget "$_v1" "rate"; then rt "$RET" I || return 1; vget _ao_rate "$RET"
          if [ "$_ao_rate" -lt 8000 ] || [ "$_ao_rate" -gt 48000 ]; then rerr "audio/open: rate must be int 8000..48000"; return 1; fi
        fi
        if mget "$_v1" "channels"; then rt "$RET" I || return 1; vget _ao_ch "$RET"
          if [ "$_ao_ch" -ne 1 ] && [ "$_ao_ch" -ne 2 ]; then rerr "audio/open: channels must be 1 or 2"; return 1; fi
        fi
        if mget "$_v1" "backend"; then rt "$RET" S || return 1; vget _ao_req "$RET"; fi
      elif [ "$_ao_t" != "N" ]; then
        rerr "audio/open: expected options map or nil"; return 1
      fi
    fi
    case $_ao_req in
    auto|headless) _ao_bk="headless" ;;
    pipe|coreaudio|winmm|webaudio) rerr "audio/open: backend unavailable: ${_ao_req}"; return 1 ;;
    *) rerr "audio/open: unknown backend: ${_ao_req}"; return 1 ;;
    esac
    AUDIO_NEXT_ID_SH=$(( ${AUDIO_NEXT_ID_SH:-0} + 1 ))
    _ao_id=$AUDIO_NEXT_ID_SH
    eval "AUDIO_S_U_${_ao_id}=1; AUDIO_S_R_${_ao_id}=\$_ao_rate; AUDIO_S_C_${_ao_id}=\$_ao_ch; AUDIO_S_BK_${_ao_id}=\$_ao_bk; AUDIO_S_N_${_ao_id}=0; AUDIO_S_PK_${_ao_id}=0"
    mkm; _ao_m=$RET
    mputi "$_ao_m" "id" "$_ao_id"
    mputi "$_ao_m" "rate" "$_ao_rate"
    mputi "$_ao_m" "channels" "$_ao_ch"
    mputs "$_ao_m" "backend" "$_ao_bk"
    RET=$_ao_m; return 0
    ;;
  audio/write)
    ac 2 2 || return 1
    req_cap "audio" || return 1
    get_v12; rt "$_v1" M || return 1; rt "$_v2" L || return 1
    if ! mget "$_v1" "id"; then rerr "audio/write: invalid audio stream handle"; return 1; fi
    rt "$RET" I || return 1; vget _aw_id "$RET"
    eval "_aw_u=\${AUDIO_S_U_${_aw_id}:-0}"
    if [ "$_aw_u" -ne 1 ]; then rerr "audio/write: audio stream is closed or unknown"; return 1; fi
    llen _aw_n "$_v2"
    if [ "$_aw_n" -gt 2646000 ]; then rerr "audio/write: exceeds 2646000 sample limit"; return 1; fi
    eval "_aw_tot=\${AUDIO_S_N_${_aw_id}:-0}; _aw_pk=\${AUDIO_S_PK_${_aw_id}:-0}"
    _aw_i=0
    while [ "$_aw_i" -lt "$_aw_n" ]; do
      eval "_aw_el=\$VL_${_v2}_${_aw_i}"
      vtype _aw_et "$_aw_el"
      if [ "$_aw_et" != "I" ]; then rerr "audio/write: sample must be int -32768..32767"; return 1; fi
      vget _aw_sv "$_aw_el"
      if [ "$_aw_sv" -lt -32768 ] || [ "$_aw_sv" -gt 32767 ]; then rerr "audio/write: sample must be int -32768..32767"; return 1; fi
      [ "$_aw_sv" -lt 0 ] && _aw_av=$(( -_aw_sv )) || _aw_av=$_aw_sv
      [ "$_aw_av" -gt "$_aw_pk" ] && _aw_pk=$_aw_av
      _aw_i=$((_aw_i + 1))
    done
    _aw_tot=$((_aw_tot + _aw_n))
    eval "AUDIO_S_N_${_aw_id}=\$_aw_tot; AUDIO_S_PK_${_aw_id}=\$_aw_pk"
    mki "$_aw_n"; return 0
    ;;
  audio/write-pcm)
    ac 2 2 || return 1
    req_cap "audio" || return 1
    get_v12; rt "$_v1" M || return 1; rt "$_v2" L || return 1
    if ! mget "$_v1" "id"; then rerr "audio/write-pcm: invalid audio stream handle"; return 1; fi
    rt "$RET" I || return 1; vget _aw_id "$RET"
    eval "_aw_u=\${AUDIO_S_U_${_aw_id}:-0}"
    if [ "$_aw_u" -ne 1 ]; then rerr "audio/write-pcm: audio stream is closed or unknown"; return 1; fi
    b64_read_byte_list_sh "audio/write-pcm" "$_v2" "SHAB" || return 1
    _aw_nb=$RET
    if [ $(( _aw_nb % 2 )) -ne 0 ]; then rerr "audio/write-pcm: s16le byte list must have even length"; return 1; fi
    if [ "$_aw_nb" -gt 5292000 ]; then rerr "audio/write-pcm: exceeds 5292000 byte limit"; return 1; fi
    _aw_ns=$(( _aw_nb / 2 ))
    eval "_aw_tot=\${AUDIO_S_N_${_aw_id}:-0}; _aw_pk=\${AUDIO_S_PK_${_aw_id}:-0}"
    _aw_i=0
    while [ "$_aw_i" -lt "$_aw_ns" ]; do
      _aw_p=$((_aw_i * 2))
      eval "_aw_lo=\$SHAB_${_aw_p}; _aw_hi=\$SHAB_$((_aw_p + 1))"
      _aw_sv=$(( _aw_lo + _aw_hi * 256 ))
      [ "$_aw_sv" -ge 32768 ] && _aw_sv=$(( _aw_sv - 65536 ))
      [ "$_aw_sv" -lt 0 ] && _aw_av=$(( -_aw_sv )) || _aw_av=$_aw_sv
      [ "$_aw_av" -gt "$_aw_pk" ] && _aw_pk=$_aw_av
      _aw_i=$((_aw_i + 1))
    done
    _aw_tot=$((_aw_tot + _aw_ns))
    eval "AUDIO_S_N_${_aw_id}=\$_aw_tot; AUDIO_S_PK_${_aw_id}=\$_aw_pk"
    mki "$_aw_ns"; return 0
    ;;
  audio/close)
    ac 1 1 || return 1
    req_cap "audio" || return 1
    get_v1; rt "$_v1" M || return 1
    if ! mget "$_v1" "id"; then rerr "audio/close: invalid audio stream handle"; return 1; fi
    rt "$RET" I || return 1; vget _ac_id "$RET"
    eval "_ac_u=\${AUDIO_S_U_${_ac_id}:-0}"
    if [ "$_ac_u" -ne 1 ]; then rerr "audio/close: audio stream is closed or unknown"; return 1; fi
    eval "_ac_n=\${AUDIO_S_N_${_ac_id}:-0}; _ac_pk=\${AUDIO_S_PK_${_ac_id}:-0}; _ac_bk=\${AUDIO_S_BK_${_ac_id}:-headless}; AUDIO_S_U_${_ac_id}=0"
    mkm; _ac_m=$RET
    mputi "$_ac_m" "samples" "$_ac_n"
    mputi "$_ac_m" "peak" "$_ac_pk"
    mputs "$_ac_m" "backend" "$_ac_bk"
    RET=$_ac_m; return 0
    ;;
  *) return 127 ;;
  esac
}
