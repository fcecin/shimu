# @doc-module OS Control, Atomic Locks & Machine Telemetry
# @doc-desc Low-level filesystem metadata/symlinks/chmod/touch, crash-safe atomic lockdir mutual exclusion (fs/with-lock), and cross-platform host machine telemetry (sys-info).
# @doc-c-peer src/c/29a_builtins_os.c
#
# @doc-group Filesystem Control, Symlinks & Atomic Locks
# @doc-note Raw symlink reading (fs-read), chmod, symlink creation, mtime touch, and mkdir-based atomic critical-section locking with automatic cleanup (fs-write), all --fs-root jailed.
# @doc-fns fs/readlink fs/chmod fs/symlink fs/touch fs/with-lock
# @doc-example (fs/with-lock "/tmp/shimu_demo.lock" (fn () "critical-section"))
#
# @doc-group Host Machine Telemetry
# @doc-note Read-only host identity and capacity metrics under the sys-info capability: hostname, effective user/UID, online CPU count, host RAM, and filesystem disk space (--fs-root jailed).
# @doc-fns sys/hostname sys/user sys/uid sys/cpu-count sys/mem sys/disk
# @doc-example (map "cpus" (sys/cpu-count) "mem" (sys/mem))
# ---- Axis 3 OS Builtins: FS Metadata/Control, Atomic Locks & Machine Telemetry ----

LOCK_SP=0
lock_unlink_dir_sh() {
  [ -n "$1" ] || return 0
  rm -f -- "$1/owner" 2>/dev/null || true
  rmdir -- "$1" 2>/dev/null || true
}
lock_cleanup_sh() {
  while [ "$LOCK_SP" -gt 0 ]; do
    eval "_lc_p=\$LOCK_STK_${LOCK_SP}"
    unset "LOCK_STK_${LOCK_SP}"
    LOCK_SP=$((LOCK_SP - 1))
    lock_unlink_dir_sh "$_lc_p"
  done
}
lock_boot_id_sh() {
  RET="-"
  if [ -r /proc/sys/kernel/random/boot_id ]; then
    IFS= read -r _lbi < /proc/sys/kernel/random/boot_id 2>/dev/null || _lbi=""
    [ -n "$_lbi" ] && RET=$_lbi
  fi
}
lock_proc_stat_sh() {
  # lock_proc_stat_sh <pid> -> _LPS_STATE, _LPS_START; returns 0 if readable
  _LPS_STATE=""; _LPS_START=0
  [ -r "/proc/$1/stat" ] || return 1
  IFS= read -r _lps_ln < "/proc/$1/stat" 2>/dev/null || return 1
  _lps_r=${_lps_ln##*') '}
  [ "$_lps_r" = "$_lps_ln" ] && return 1
  set -- $_lps_r
  _LPS_STATE=${1:-}
  _LPS_START=${20:-0}
  return 0
}
lock_write_owner_sh() {
  lock_boot_id_sh; _lwo_bid=$RET
  _lwo_st=0
  if lock_proc_stat_sh "$$"; then _lwo_st=$_LPS_START; fi
  printf '%s %s %s\n' "$$" "$_lwo_bid" "$_lwo_st" > "$1/owner" 2>/dev/null || true
}
lock_dir_age_sh() {
  # lock_dir_age_sh <dir> -> sets _LDA_AGE (seconds), returns 0 if known else 1
  _LDA_AGE=0
  _lda_p=$1
  case $_lda_p in -*) _lda_p="./$_lda_p" ;; esac
  _lda_mt=$(stat -c '%Y' "$_lda_p" 2>/dev/null || stat -f '%m' "$_lda_p" 2>/dev/null || true)
  case $_lda_mt in ''|*[!0-9]*) return 1 ;; esac
  _lda_now=$(date +%s 2>/dev/null || true)
  case $_lda_now in ''|*[!0-9]*) return 1 ;; esac
  _LDA_AGE=$((_lda_now - _lda_mt))
  return 0
}
lock_try_reclaim_stale_sh() {
  _lr_p=$1
  _lr_ml="${_lr_p}.reclaim.lock"
  if ! mkdir -- "$_lr_ml" 2>/dev/null; then
    if [ -d "$_lr_ml" ] && lock_dir_age_sh "$_lr_ml" && [ "$_LDA_AGE" -ge 5 ]; then
      rmdir -- "$_lr_ml" 2>/dev/null || true
    fi
    return 1
  fi
  _lr_rc=1
  if [ -r "$_lr_p/owner" ]; then
    _lr_dead=0; _lr_parsed=0
    if IFS= read -r _lr_ln < "$_lr_p/owner" 2>/dev/null; then
      set -- $_lr_ln
      _lr_pid=${1:-}; _lr_bid=${2:--}; _lr_ost=${3:-0}
      case $_lr_pid in ''|*[!0-9]*) _lr_pid=0 ;; esac
      if [ "$_lr_pid" -gt 0 ] 2>/dev/null; then
        _lr_parsed=1
        lock_boot_id_sh; _lr_cbid=$RET
        if [ "$_lr_bid" != "-" ] && [ "$_lr_cbid" != "-" ] && [ "$_lr_bid" != "$_lr_cbid" ]; then
          _lr_dead=1
        elif ! kill -0 "$_lr_pid" 2>/dev/null; then
          # Distinguish ESRCH (dead) vs EPERM (alive, owned by another user)
          if [ ! -d "/proc/$_lr_pid" ] && ! ps -p "$_lr_pid" >/dev/null 2>&1; then
            _lr_dead=1
          fi
        elif [ "$_lr_ost" -gt 0 ] 2>/dev/null && lock_proc_stat_sh "$_lr_pid"; then
          if [ "$_LPS_STATE" = "Z" ] || { [ "$_LPS_START" -gt 0 ] 2>/dev/null && [ "$_LPS_START" != "$_lr_ost" ]; }; then
            _lr_dead=1
          fi
        fi
      fi
    fi
    if [ "$_lr_parsed" -eq 0 ]; then
      if lock_dir_age_sh "$_lr_p/owner" && [ "$_LDA_AGE" -ge 2 ]; then
        _lr_dead=1
      fi
    fi
    if [ "$_lr_dead" -eq 1 ]; then
      _lr_tmp="${_lr_p}.reclaim.$$.${_wel:-0}"
      if mv -- "$_lr_p" "$_lr_tmp" 2>/dev/null; then
        lock_unlink_dir_sh "$_lr_tmp"
        _lr_rc=0
      fi
    fi
  else
    # Owner killed between mkdir and writing owner file: safe rmdir only if lockdir mtime >= 2s old
    if [ -d "$_lr_p" ] && lock_dir_age_sh "$_lr_p" && [ "$_LDA_AGE" -ge 2 ]; then
      rmdir -- "$_lr_p" 2>/dev/null && _lr_rc=0
    fi
  fi
  rmdir -- "$_lr_ml" 2>/dev/null || true
  return $_lr_rc
}

oct_to_dec_sh() {
  # oct_to_dec_sh <str> -> RET=int (0..4095), returns 0 ok else 1
  _od_s=$1
  case $_od_s in
  ''|*[!0-7]*) return 1 ;;
  esac
  _od_v=0
  while [ -n "$_od_s" ]; do
    _od_r=${_od_s#?}; _od_c=${_od_s%"$_od_r"}; _od_s=$_od_r
    _od_v=$((_od_v * 8 + _od_c))
    [ "$_od_v" -gt 4095 ] && return 1
  done
  RET=$_od_v; return 0
}

dec_to_oct4_sh() {
  _do_m=$1
  RET="$(( (_do_m >> 9) & 7 ))$(( (_do_m >> 6) & 7 ))$(( (_do_m >> 3) & 7 ))$(( _do_m & 7 ))"
}

fs_stat_meta_sh() {
  # fs_stat_meta_sh <path> <map_id> [set_size: 0|1] -> populates mtime, mode, uid, gid, links (and size if set_size=1)
  _fm_p=$1; _fm_m=$2; _fm_ss=${3:-0}
  _fm_sp=$_fm_p
  case $_fm_sp in -*) _fm_sp="./$_fm_sp" ;; esac
  _fm_raw=""
  if command -v stat >/dev/null 2>&1; then
    _fm_raw=$(stat -L -c '%Y %a %u %g %h %s' "$_fm_sp" 2>/dev/null || stat -L -f '%m %Lp %u %g %l %z' "$_fm_sp" 2>/dev/null || true)
  elif command -v python3 >/dev/null 2>&1; then
    _fm_raw=$(python3 -I -W ignore -c 'import os,sys; s=os.stat(sys.argv[1]); print(int(s.st_mtime), format(s.st_mode&0o7777,"o"), s.st_uid, s.st_gid, s.st_nlink, s.st_size)' "$_fm_p" 2>/dev/null || true)
  fi
  if [ -n "$_fm_raw" ]; then
    _fm_old_ifs=$IFS; IFS=' '
    set -- $_fm_raw
    IFS=$_fm_old_ifs
    if [ $# -eq 6 ] && is_int "$1" && oct_to_dec_sh "$2" && is_int "$3" && is_int "$4" && is_int "$5" && is_int "$6"; then
      _fm_mode=$RET
      mputi "$_fm_m" "mtime" "$1"
      mputi "$_fm_m" "mode" "$_fm_mode"
      mputi "$_fm_m" "uid" "$3"
      mputi "$_fm_m" "gid" "$4"
      mputi "$_fm_m" "links" "$5"
      [ "$_fm_ss" -eq 1 ] && mputi "$_fm_m" "size" "$6"
      return 0
    fi
  fi
  mput "$_fm_m" "mtime" "$V_NIL"; mput "$_fm_m" "mode" "$V_NIL"
  mput "$_fm_m" "uid" "$V_NIL"; mput "$_fm_m" "gid" "$V_NIL"; mput "$_fm_m" "links" "$V_NIL"
  return 1
}

sleep_short_20ms_sh() {
  if sleep 0.02 2>/dev/null; then return 0; fi
  if command -v python3 >/dev/null 2>&1; then
    python3 -I -W ignore -c 'import time; time.sleep(0.02)' 2>/dev/null && return 0
  fi
  sleep 1 2>/dev/null || true
}

call_builtin_os() {
  _bn=$1; _al=$2; _benv=$3
  llen _ac "$_al"
  case $_bn in
  fs/chmod)
    ac 2 2 || return 1
    req_cap "fs-write" || return 1
    get_v12
    rt "$_v1" S || return 1
    vget _fp "$_v1"
    vtype _mt "$_v2"
    if [ "$_mt" = "I" ]; then
      vget _mv "$_v2"
      if [ "$_mv" -lt 0 ] || [ "$_mv" -gt 4095 ]; then
        rerr "fs/chmod: mode out of range (0..4095)"; return 1
      fi
    elif [ "$_mt" = "S" ]; then
      vget _ms "$_v2"
      oct_to_dec_sh "$_ms" || { rerr "fs/chmod: invalid octal mode '$_ms'"; return 1; }
      _mv=$RET
    else
      rerr "fs/chmod: expected int or octal str mode"; return 1
    fi
    if [ -z "$_fp" ]; then rerr "fs/chmod: empty path"; return 1; fi
    req_fsr "$_fp" 1 || return 1
    dec_to_oct4_sh "$_mv"; _moct=$RET
    _cp=$_fp; case $_cp in -*) _cp="./$_cp" ;; esac
    # With fewer than five digits, GNU `chmod` keeps the setuid and setgid bits of a folder
    chmod "00$_moct" "$_cp" 2>/dev/null || { rerr "fs/chmod: failed on '$_fp'"; return 1; }
    RET=$V_TRUE; return 0
    ;;
  fs/symlink)
    req2_cap_sh "fs/symlink" "fs-write" "S" "S" || return 1
    vget2 _tgt "$_v1" _lp "$_v2"
    if [ -z "$_tgt" ] || [ -z "$_lp" ]; then rerr "fs/symlink: empty path"; return 1; fi
    req_fsr "$_lp" 0 || return 1
    if [ -n "$SANDBOX_FS_ROOT" ]; then
      if [ "$FS_ROOT_LAST_RESOLVED" = "$SANDBOX_FS_ROOT" ]; then
        rerr "fs/symlink: cannot overwrite fs-root itself"; return 1
      fi
      case $_tgt in
      /*) _chk=$_tgt ;;
      *)
        case $_lp in
        */*) _ld=${_lp%/*}; [ -z "$_ld" ] && _ld="/" ;;
        *)   _ld="." ;;
        esac
        [ "$_ld" = "/" ] && _chk="/${_tgt}" || _chk="${_ld}/${_tgt}" ;;
      esac
      req_fsr "$_chk" 1 || return 1
    fi
    if [ -e "$_lp" ] || [ -L "$_lp" ]; then
      rerr "fs/symlink: destination already exists '$_lp'"; return 1
    fi
    ln -s -- "$_tgt" "$_lp" 2>/dev/null || { rerr "fs/symlink: failed '$_tgt' -> '$_lp'"; return 1; }
    RET=$V_TRUE; return 0
    ;;
  fs/readlink)
    req1_cap_sh "fs/readlink" "fs-read" "S" || return 1
    vget _fp "$_v1"
    if [ -z "$_fp" ]; then rerr "fs/readlink: cannot readlink ''"; return 1; fi
    req_fsr "$_fp" 0 || return 1
    if [ ! -L "$_fp" ]; then rerr "fs/readlink: cannot readlink '$_fp'"; return 1; fi
    _rp=$_fp; case $_rp in -*) _rp="./$_rp" ;; esac
    if command -v readlink >/dev/null 2>&1; then
      _rt=$(readlink "$_rp" 2>/dev/null; printf x) || { rerr "fs/readlink: cannot readlink '$_fp'"; return 1; }
      _rt=${_rt%x}; _rt=${_rt%"$NL"}
      mks "$_rt"; return 0
    elif command -v python3 >/dev/null 2>&1; then
      _rt=$(python3 -I -W ignore -c 'import os,sys; sys.stdout.write(os.readlink(sys.argv[1])+"x")' "$_fp" 2>/dev/null) || { rerr "fs/readlink: cannot readlink '$_fp'"; return 1; }
      mks "${_rt%x}"; return 0
    fi
    rerr "fs/readlink: cannot readlink '$_fp'"; return 1
    ;;
  fs/touch)
    ac 1 2 || return 1
    req_cap "fs-write" || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _fp "$_v1"
    _has_mt=0; _mt=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      rt "$_v2" I || return 1
      vget _mt "$_v2"
      if [ "$_mt" -lt -62135596800 ] || [ "$_mt" -gt 253402300799 ]; then
        rerr "fs/touch: mtime out of ISO-8601 range (0001..9999)"; return 1
      fi
      _has_mt=1
    fi
    if [ -z "$_fp" ]; then rerr "fs/touch: empty path"; return 1; fi
    req_fsr "$_fp" 1 || return 1
    _tp=$_fp; case $_tp in -*) _tp="./$_tp" ;; esac
    if [ "$_has_mt" -eq 0 ]; then
      if command -v touch >/dev/null 2>&1; then
        touch -- "$_fp" 2>/dev/null || { rerr "fs/touch: failed on '$_fp'"; return 1; }
      else
        { : >> "$_fp"; } 2>/dev/null || { rerr "fs/touch: failed on '$_fp'"; return 1; }
      fi
    else
      _tok=0
      if command -v touch >/dev/null 2>&1; then
        if touch -d "@${_mt}" -- "$_fp" 2>/dev/null; then
          _tok=1
        else
          time_split_utc_sh "$_mt" "fs/touch" || return 1
          pad4_sh "$_tf_y"; _ty=$RET; pad2_sh "$_tf_m"; _tm2=$RET; pad2_sh "$_tf_d"; _td=$RET
          pad2_sh "$_tf_hh"; _th=$RET; pad2_sh "$_tf_mm"; _tn=$RET; pad2_sh "$_tf_ss"; _ts=$RET
          TZ=UTC touch -t "${_ty}${_tm2}${_td}${_th}${_tn}.${_ts}" -- "$_fp" 2>/dev/null && _tok=1
        fi
      fi
      if [ "$_tok" -eq 0 ] && command -v python3 >/dev/null 2>&1; then
        python3 -I -W ignore -c 'import os,sys; p=sys.argv[1]; t=int(sys.argv[2]); (not os.path.exists(p) and open(p,"ab").close()); os.utime(p,(t,t))' "$_fp" "$_mt" 2>/dev/null && _tok=1
      fi
      if [ "$_tok" -eq 0 ]; then rerr "fs/touch: failed on '$_fp'"; return 1; fi
    fi
    RET=$V_TRUE; return 0
    ;;
  fs/with-lock)
    ac 2 3 || return 1
    req_cap "fs-write" || return 1
    get_v12
    rt "$_v1" S || return 1
    req_fn "$_bn" "$_v2" || return 1
    _wto=5000
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2
      rt "$_v3" I || return 1
      vget _wto "$_v3"
      if [ "$_wto" -lt 0 ]; then rerr "fs/with-lock: timeout_ms must be >= 0"; return 1; fi
    fi
    vget _lp "$_v1"
    if [ -z "$_lp" ]; then rerr "fs/with-lock: empty path"; return 1; fi
    req_fsr "$_lp" 0 || return 1
    if [ -n "$SANDBOX_FS_ROOT" ] && [ "$FS_ROOT_LAST_RESOLVED" = "$SANDBOX_FS_ROOT" ]; then
      rerr "fs/with-lock: cannot lock fs-root itself"; return 1
    fi
    # A lock `x/` with a file `x` in its place is busy, but `-e` does not find `x/`
    _wbare=$_lp
    while :; do case $_wbare in ?*/) _wbare=${_wbare%/} ;; *) break ;; esac; done
    _wel=0; _wgot=0
    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        dispatch_pending_signals_sh "$_benv" || return 1
      fi
      if mkdir -- "$_lp" 2>/dev/null; then _wgot=1; break; fi
      if [ ! -e "$_wbare" ] && [ ! -L "$_wbare" ]; then
        rerr "fs/with-lock: cannot create lock '$_lp'"; return 1
      fi
      if lock_try_reclaim_stale_sh "$_lp"; then continue; fi
      if [ "$_wel" -ge "$_wto" ]; then break; fi
      sleep_short_20ms_sh
      _wel=$((_wel + 20))
    done
    if [ "$_wgot" -eq 0 ]; then rerr "fs/with-lock: timeout acquiring lock '$_lp'"; return 1; fi
    lock_write_owner_sh "$_lp"
    LOCK_SP=$((LOCK_SP + 1))
    eval "LOCK_STK_${LOCK_SP}=\$_lp"
    push_sp
    eval "F${SP}_lp=\$_lp"
    mkl; _wempty=$RET
    callv "$_v2" "$_wempty" "$_benv"
    _wres=$RET
    eval "_wclp=\$F${SP}_lp"
    if [ "$LOCK_SP" -gt 0 ]; then
      unset "LOCK_STK_${LOCK_SP}"
      LOCK_SP=$((LOCK_SP - 1))
    fi
    lock_unlink_dir_sh "$_wclp"
    pop_sp
    if [ "$ERR" -ne 0 ]; then return 1; fi
    RET=$_wres; return 0
    ;;

  # ---- Machine Telemetry (cap: sys-info) ----
  sys/hostname)
    ac 0 0 || return 1
    req_cap "sys-info" || return 1
    _hn=""
    if [ -r /proc/sys/kernel/hostname ]; then
      IFS= read -r _hn < /proc/sys/kernel/hostname 2>/dev/null || true
    fi
    if [ -z "$_hn" ] && command -v hostname >/dev/null 2>&1; then
      _hn=$(hostname 2>/dev/null || true)
    fi
    if [ -z "$_hn" ] && command -v uname >/dev/null 2>&1; then
      _hn=$(uname -n 2>/dev/null || true)
    fi
    if [ -z "$_hn" ]; then rerr "sys/hostname: unavailable"; return 1; fi
    mks "$_hn"; return 0
    ;;
  sys/uid)
    ac 0 0 || return 1
    req_cap "sys-info" || return 1
    _uid=""
    if command -v id >/dev/null 2>&1; then
      _uid=$(id -u 2>/dev/null || true)
    fi
    if ! is_int "$_uid" && [ -r /proc/self/status ]; then
      while IFS= read -r _ul; do
        case $_ul in
        Uid:*)
          _u_oi=$IFS; IFS=' '"$TAB"
          set -- $_ul
          IFS=$_u_oi
          _uid=${3:-}
          break ;;
        esac
      done < /proc/self/status
    fi
    if ! is_int "$_uid"; then rerr "sys/uid: unavailable"; return 1; fi
    mki "$_uid"; return 0
    ;;
  sys/user)
    ac 0 0 || return 1
    req_cap "sys-info" || return 1
    _usr=""
    if command -v id >/dev/null 2>&1; then
      _usr=$(id -un 2>/dev/null || true)
    fi
    [ -z "$_usr" ] && _usr=${USER:-}
    if [ -z "$_usr" ] && command -v id >/dev/null 2>&1; then
      _usr=$(id -u 2>/dev/null || true)
    fi
    if [ -z "$_usr" ]; then rerr "sys/user: unavailable"; return 1; fi
    mks "$_usr"; return 0
    ;;
  sys/cpu-count)
    ac 0 0 || return 1
    req_cap "sys-info" || return 1
    _cc=""
    if command -v nproc >/dev/null 2>&1; then
      _cc=$(nproc 2>/dev/null || true)
    elif command -v getconf >/dev/null 2>&1; then
      _cc=$(getconf _NPROCESSORS_ONLN 2>/dev/null || true)
    fi
    if ! is_int "$_cc" && [ -r /proc/cpuinfo ]; then
      _cc=0
      while IFS= read -r _cl; do
        case $_cl in processor*) _cc=$((_cc + 1)) ;; esac
      done < /proc/cpuinfo
    fi
    if ! is_int "$_cc" && command -v sysctl >/dev/null 2>&1; then
      _cc=$(sysctl -n hw.ncpu 2>/dev/null || true)
    fi
    if ! is_int "$_cc" || [ "$_cc" -lt 1 ]; then _cc=1; fi
    mki "$_cc"; return 0
    ;;
  sys/mem)
    ac 0 0 || return 1
    req_cap "sys-info" || return 1
    _mt=-1; _mf=-1; _ma=-1
    if [ -r /proc/meminfo ]; then
      while IFS= read -r _ml; do
        case $_ml in
        MemTotal:*|MemFree:*|MemAvailable:*)
          _m_oi=$IFS; IFS=' '"$TAB"
          set -- $_ml
          IFS=$_m_oi
          if is_int "${2:-}"; then
            case $1 in
            MemTotal:)     _mt=$(($2 * 1024)) ;;
            MemFree:)      _mf=$(($2 * 1024)) ;;
            MemAvailable:) _ma=$(($2 * 1024)) ;;
            esac
          fi ;;
        esac
      done < /proc/meminfo
      [ "$_ma" -lt 0 ] && _ma=$_mf
    elif command -v sysctl >/dev/null 2>&1; then
      _msz=$(sysctl -n hw.memsize 2>/dev/null || true)
      if is_int "$_msz"; then _mt=$_msz; _mf=0; _ma=0; fi
    fi
    if [ "$_mt" -lt 0 ]; then rerr "sys/mem: unavailable"; return 1; fi
    mkm; _mm=$RET
    mputi "$_mm" "total" "$_mt"
    mputi "$_mm" "free" "$_mf"
    mputi "$_mm" "avail" "$_ma"
    RET=$_mm; return 0
    ;;
  sys/disk)
    ac 0 1 || return 1
    req_cap "sys-info" || return 1
    _dp="."
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" S || return 1
      vget _dp "$_v1"
    fi
    if [ -z "$_dp" ]; then rerr "sys/disk: empty path"; return 1; fi
    req_fsr "$_dp" 1 || return 1
    if [ ! -e "$_dp" ]; then rerr "sys/disk: cannot stat '$_dp'"; return 1; fi
    _dsp=$_dp; case $_dsp in -*) _dsp="./$_dsp" ;; esac
    _dt=-1; _df=-1; _da=-1
    _dr=""
    if command -v stat >/dev/null 2>&1; then
      _dr=$(stat -f -c '%S %b %f %a' "$_dsp" 2>/dev/null || true)
    fi
    if [ -z "$_dr" ] && command -v python3 >/dev/null 2>&1; then
      _dr=$(python3 -I -W ignore -c 'import os,sys; s=os.statvfs(sys.argv[1]); print(s.f_frsize,s.f_blocks,s.f_bfree,s.f_bavail)' "$_dp" 2>/dev/null || true)
    fi
    if [ -n "$_dr" ]; then
      _d_oi=$IFS; IFS=' '
      set -- $_dr
      IFS=$_d_oi
      if [ $# -eq 4 ] && is_int "$1" && is_int "$2" && is_int "$3" && is_int "$4"; then
        _dt=$(($1 * $2)); _df=$(($1 * $3)); _da=$(($1 * $4))
      fi
    elif command -v df >/dev/null 2>&1; then
      _dl=$(df -Pk -- "$_dp" 2>/dev/null | tail -n 1 || true)
      _d_oi=$IFS; IFS=' '"$TAB"
      set -- $_dl
      IFS=$_d_oi
      if is_int "${2:-}" && is_int "${4:-}"; then
        _dt=$(($2 * 1024)); _da=$(($4 * 1024)); _df=$_da
      fi
    fi
    if [ "$_dt" -lt 0 ]; then rerr "sys/disk: cannot stat '$_dp'"; return 1; fi
    mkm; _dm=$RET
    mputi "$_dm" "total" "$_dt"
    mputi "$_dm" "free" "$_df"
    mputi "$_dm" "avail" "$_da"
    RET=$_dm; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
