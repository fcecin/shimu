# @doc-module Concurrency, Streaming Processes, Signals & File Watching
# @doc-desc Bounded parallel process and HTTP fan-out, streaming interactive child process handles, safe synchronous POSIX signal trapping, and portable --fs-root-jailed file/directory watching.
# @doc-c-peer src/c/29g_builtins_async.c
#
# @doc-group Bounded Parallel Execution (Processes & HTTP)
# @doc-note Deterministic input-order parallel fan-out for up to 256 subprocesses (exec, process-group timeout kill) and up to 128 concurrent HTTP requests (http).
# @doc-fns proc/parallel http/parallel
# @doc-example (proc/parallel (list (list "echo" "a") (list "echo" "b")))
#
# @doc-group Streaming Interactive Child Processes
# @doc-note Persistent line-oriented bidirectional subprocess handles (exec, max 32 open handles, 4 MiB line cap, FD_CLOEXEC hygiene, clean signal reset, timeout-safe read-line & wait, optional inherit_tty and dedicated parent<->child IPC pipe on child fds 3/4).
# @doc-fns proc/spawn proc/write proc/close-stdin proc/read-line proc/ipc-write proc/ipc-read-line proc/ipc-close proc/wait proc/kill
# @doc-example (let ((p (proc/spawn (list "cat")))) (proc/write p "hi\n") (proc/close-stdin p) (let ((l (proc/read-line p))) (proc/wait p) l))
#
# @doc-group Parent-Brokered Capability IPC (Core)
# @doc-note Always-available core IPC pipe client for sandboxed child processes started with --ipc-fds <r,w> (works under --allow "core" while stdin/stdout/stderr stay attached to the user's TTY).
# @doc-fns ipc/available? ipc/write ipc/read-line ipc/close
# @doc-example (ipc/available?)
#
# @doc-group Synchronous Signal Trapping & Jailed File Watching
# @doc-note Safe synchronous delivery for INT/TERM/HUP/USR1/USR2 (core; never corrupts VM state, wakes sys/sleep) and portable stat-polling file/directory watch (fs-read; re-validates --fs-root on every poll).
# @doc-fns sys/trap fs/watch
# @doc-example (sys/trap "USR1" "ignore")
# ---- Axis 2: Concurrency, Streaming & Process Lifecycle ----

SIG_ANY=0
SIG_HAS_TRAP=0
SIG_IN_DISP=0
SIG_H_0=0; SIG_H_1=0; SIG_H_2=0; SIG_H_3=0; SIG_H_4=0
SIG_P_0=0; SIG_P_1=0; SIG_P_2=0; SIG_P_3=0; SIG_P_4=0

PROC_SUP_DIR=""
PROC_SUP_SOCK=""
PROC_SUP_PID=""
PROC_SUP_SEQ=0

IPC_HAS_FLAG=0
IPC_AVAIL=0
IPC_RFD=-1
IPC_WFD=-1
IPC_EOF=0
IPC_DISCARD=0
IPC_PARTIAL=""
IPC_PARTIAL_RAW=0
IPC_RBUF=""
IPC_RBUF_HEX=""

ipc_close_fd_sh() {
  case $1 in
  3) exec 3<&- || true ;;
  4) exec 4<&- || true ;;
  5) exec 5<&- || true ;;
  6) exec 6<&- || true ;;
  7) exec 7<&- || true ;;
  8) exec 8<&- || true ;;
  9) exec 9<&- || true ;;
  esac
}

ipc_dup_to_3_sh() {
  case $1 in
  3) exec 3<&3 ;; 4) exec 3<&4 ;; 5) exec 3<&5 ;;
  6) exec 3<&6 ;; 7) exec 3<&7 ;; 8) exec 3<&8 ;; 9) exec 3<&9 ;;
  esac
}

ipc_dup_to_4_sh() {
  case $1 in
  3) exec 4>&3 ;; 4) exec 4>&4 ;; 5) exec 4>&5 ;;
  6) exec 4>&6 ;; 7) exec 4>&7 ;; 8) exec 4>&8 ;; 9) exec 4>&9 ;;
  esac
}

ipc_is_fifo_sh() {
  if [ -e "/dev/fd/$1" ]; then
    [ -p "/dev/fd/$1" ] && return 0
    return 1
  elif [ -e "/proc/self/fd/$1" ]; then
    [ -p "/proc/self/fd/$1" ] && return 0
    return 1
  fi
  return 1
}

ipc_close_in_subshell_sh() {
  if [ "${IPC_RFD:- -1}" -ge 3 ] 2>/dev/null; then
    ipc_close_fd_sh "$IPC_RFD"
  fi
  if [ "${IPC_WFD:- -1}" -ge 3 ] 2>/dev/null; then
    ipc_close_fd_sh "$IPC_WFD"
  fi
  return 0
}

set_ipc_fds_sh() {
  if [ "${IPC_HAS_FLAG:-0}" -ne 0 ]; then
    printf 'shimu: duplicate --ipc-fds option\n' >&2
    exit 2
  fi
  case $1 in
  [3-9],[3-9])
    _if_r=${1%,*}
    _if_w=${1#*,}
    ;;
  *)
    printf 'shimu: --ipc-fds requires <rfd>,<wfd> with distinct fds in 3..9\n' >&2
    exit 2
    ;;
  esac
  if [ "$_if_r" = "$_if_w" ]; then
    printf 'shimu: --ipc-fds requires <rfd>,<wfd> with distinct fds in 3..9\n' >&2
    exit 2
  fi
  if command -v python3 >/dev/null 2>&1; then
    python3 -I -W ignore -c '
import fcntl, os, stat, sys
rfd, wfd = int(sys.argv[1]), int(sys.argv[2])
accmode = getattr(os, "O_ACCMODE", os.O_RDONLY | os.O_WRONLY | os.O_RDWR)
try:
    rst = os.fstat(rfd)
    if not stat.S_ISFIFO(rst.st_mode):
        sys.stderr.write(f"shimu: --ipc-fds: read fd {rfd} is not an open pipe\n")
        sys.exit(2)
except OSError:
    sys.stderr.write(f"shimu: --ipc-fds: read fd {rfd} is not an open pipe\n")
    sys.exit(2)
try:
    wst = os.fstat(wfd)
    if not stat.S_ISFIFO(wst.st_mode):
        sys.stderr.write(f"shimu: --ipc-fds: write fd {wfd} is not an open pipe\n")
        sys.exit(2)
except OSError:
    sys.stderr.write(f"shimu: --ipc-fds: write fd {wfd} is not an open pipe\n")
    sys.exit(2)
rfl = fcntl.fcntl(rfd, fcntl.F_GETFL)
if (rfl & accmode) == os.O_WRONLY:
    sys.stderr.write(f"shimu: --ipc-fds: read fd {rfd} is not readable\n")
    sys.exit(2)
wfl = fcntl.fcntl(wfd, fcntl.F_GETFL)
if (wfl & accmode) == os.O_RDONLY:
    sys.stderr.write(f"shimu: --ipc-fds: write fd {wfd} is not writable\n")
    sys.exit(2)
' "$_if_r" "$_if_w" || exit 2
  else
    _if_rok=0
    case $_if_r in
    3) ( : <&3 ) 2>/dev/null && _if_rok=1 ;;
    4) ( : <&4 ) 2>/dev/null && _if_rok=1 ;;
    5) ( : <&5 ) 2>/dev/null && _if_rok=1 ;;
    6) ( : <&6 ) 2>/dev/null && _if_rok=1 ;;
    7) ( : <&7 ) 2>/dev/null && _if_rok=1 ;;
    8) ( : <&8 ) 2>/dev/null && _if_rok=1 ;;
    9) ( : <&9 ) 2>/dev/null && _if_rok=1 ;;
    esac
    if [ "$_if_rok" -ne 1 ]; then
      printf 'shimu: --ipc-fds: read fd %s is not open\n' "$_if_r" >&2
      exit 2
    fi
    _if_wok=0
    case $_if_w in
    3) ( : >&3 ) 2>/dev/null && _if_wok=1 ;;
    4) ( : >&4 ) 2>/dev/null && _if_wok=1 ;;
    5) ( : >&5 ) 2>/dev/null && _if_wok=1 ;;
    6) ( : >&6 ) 2>/dev/null && _if_wok=1 ;;
    7) ( : >&7 ) 2>/dev/null && _if_wok=1 ;;
    8) ( : >&8 ) 2>/dev/null && _if_wok=1 ;;
    9) ( : >&9 ) 2>/dev/null && _if_wok=1 ;;
    esac
    if [ "$_if_wok" -ne 1 ]; then
      printf 'shimu: --ipc-fds: write fd %s is not open\n' "$_if_w" >&2
      exit 2
    fi
    if ! ipc_is_fifo_sh "$_if_r"; then
      printf 'shimu: --ipc-fds: read fd %s is not a verifiable pipe\n' "$_if_r" >&2
      exit 2
    fi
    if ! ipc_is_fifo_sh "$_if_w"; then
      printf 'shimu: --ipc-fds: write fd %s is not a verifiable pipe\n' "$_if_w" >&2
      exit 2
    fi
  fi
  # Relocate validated fds onto reserved fds 3 (read) and 4 (write) so builtins using 5..9 never clobber IPC
  if [ "$_if_r" = "3" ] && [ "$_if_w" = "4" ]; then
    :
  elif [ "$_if_r" = "4" ] && [ "$_if_w" = "3" ]; then
    exec 5<&4
    exec 4>&3
    exec 3<&5
    exec 5<&-
  elif [ "$_if_r" = "3" ]; then
    ipc_dup_to_4_sh "$_if_w"
    ipc_close_fd_sh "$_if_w"
  elif [ "$_if_w" = "4" ]; then
    ipc_dup_to_3_sh "$_if_r"
    ipc_close_fd_sh "$_if_r"
  elif [ "$_if_w" = "3" ]; then
    exec 4>&3
    ipc_dup_to_3_sh "$_if_r"
    ipc_close_fd_sh "$_if_r"
  elif [ "$_if_r" = "4" ]; then
    exec 3<&4
    ipc_dup_to_4_sh "$_if_w"
    ipc_close_fd_sh "$_if_w"
  else
    ipc_dup_to_3_sh "$_if_r"
    ipc_close_fd_sh "$_if_r"
    ipc_dup_to_4_sh "$_if_w"
    ipc_close_fd_sh "$_if_w"
  fi
  IPC_HAS_FLAG=1
  IPC_RFD=3
  IPC_WFD=4
  IPC_AVAIL=1
  IPC_EOF=0
  IPC_DISCARD=0
  IPC_PARTIAL=""
  IPC_PARTIAL_RAW=0
  IPC_RBUF=""
  IPC_RBUF_HEX=""
}

proc_sup_cleanup_sh() {
  if [ -n "${PROC_SUP_PID:-}" ]; then
    kill -TERM "$PROC_SUP_PID" 2>/dev/null || true
    wait "$PROC_SUP_PID" 2>/dev/null || true
    PROC_SUP_PID=""
  fi
  if [ -n "${PROC_SUP_DIR:-}" ]; then
    rm -rf -- "$PROC_SUP_DIR" 2>/dev/null || true
    PROC_SUP_DIR=""
    PROC_SUP_SOCK=""
  fi
}

_sig_mark_sh() {
  eval "SIG_P_$1=1"
  SIG_ANY=1
}

_sig_idx_sh() {
  case $1 in
  INT)  RET=0; return 0 ;;
  TERM) RET=1; return 0 ;;
  HUP)  RET=2; return 0 ;;
  USR1) RET=3; return 0 ;;
  USR2) RET=4; return 0 ;;
  *)    return 1 ;;
  esac
}

_sig_name_sh() {
  case $1 in
  0) RET="INT" ;; 1) RET="TERM" ;; 2) RET="HUP" ;; 3) RET="USR1" ;; 4) RET="USR2" ;;
  esac
}

_sig_recount_sh() {
  SIG_HAS_TRAP=0
  for _sr_i in 0 1 2 3 4; do
    eval "_sr_h=\$SIG_H_$_sr_i"
    if [ "$_sr_h" -ne 0 ]; then SIG_HAS_TRAP=1; break; fi
  done
}

dispatch_pending_signals_sh() {
  # dispatch_pending_signals_sh <env_id>
  [ "$SIG_IN_DISP" -ne 0 ] && return 0
  SIG_IN_DISP=1
  SIG_ANY=0
  push_sp
  eval "F${SP}_de=\$1; F${SP}_di=0"
  while :; do
    eval "_di=\$F${SP}_di; _de=\$F${SP}_de"
    [ "$_di" -ge 5 ] && break
    eval "F${SP}_di=\$((_di + 1))"
    eval "_dp=\$SIG_P_$_di; _dh=\$SIG_H_$_di"
    if [ "$_dp" -ne 0 ]; then
      eval "SIG_P_$_di=0"
      if [ "$_dh" -ne 0 ]; then
        _sig_name_sh "$_di"; _dsn=$RET
        mkl; _dal=$RET; mks "$_dsn"; lpush "$_dal" "$RET"
        callv "$_dh" "$_dal" "$_de"
        if [ "$ERR" -ne 0 ]; then
          ERR_FROM_TRAP=1
          _drem=0
          while [ "$_drem" -lt 5 ]; do
            eval "_drp=\$SIG_P_$_drem"
            [ "$_drp" -ne 0 ] && SIG_ANY=1
            _drem=$((_drem + 1))
          done
          pop_sp
          SIG_IN_DISP=0
          return 1
        fi
      fi
    fi
  done
  pop_sp
  SIG_IN_DISP=0
  return 0
}

async_validate_sig_name_sh() {
  case $1 in
  TERM|KILL|INT|HUP|USR1|USR2) return 0 ;;
  *) return 1 ;;
  esac
}

is_valid_env_name_sh() {
  case $1 in
  ''|[!A-Za-z_]*|*[!A-Za-z0-9_]*) return 1 ;;
  *) return 0 ;;
  esac
}

async_parse_handle_sh() {
  # async_parse_handle_sh <caller> <val_id> -> RET = handle id int
  _ah_c=$1; _ah_v=$2
  vtype _ah_t "$_ah_v"
  if [ "$_ah_t" != "M" ]; then
    rerr "$_ah_c: expected handle map from proc/spawn"; return 1
  fi
  if ! mget "$_ah_v" "id"; then
    rerr "$_ah_c: invalid handle (missing 'id')"; return 1
  fi
  _ah_iv=$RET; vtype _ah_it "$_ah_iv"
  if [ "$_ah_it" != "I" ]; then
    rerr "$_ah_c: invalid handle 'id'"; return 1
  fi
  vget RET "$_ah_iv"
  return 0
}

proc_sup_ensure_sh() {
  if [ -n "$PROC_SUP_SOCK" ] && [ -S "$PROC_SUP_SOCK" ] && kill -0 "$PROC_SUP_PID" 2>/dev/null; then
    return 0
  fi
  if ! command -v python3 >/dev/null 2>&1; then
    rerr "proc/spawn: requires python3 in pure-sh mode (compile via self/compile for zero-dep)"
    return 1
  fi
  PROC_SUP_DIR=$(python3 -I -W ignore -c 'import os,sys,tempfile; d=tempfile.mkdtemp(prefix="shimu_psup_",dir=sys.argv[1]); os.chmod(d,0o700); print(d)' "${TMPDIR:-/tmp}" 2>/dev/null)
  if [ -z "$PROC_SUP_DIR" ] || [ ! -d "$PROC_SUP_DIR" ]; then
    rerr "proc/spawn: cannot create supervisor directory"; return 1
  fi
  PROC_SUP_SOCK="${PROC_SUP_DIR}/ctl.sock"
  python3 -I -W ignore - "$PROC_SUP_SOCK" "$$" >/dev/null 2>&1 <<'__SHIMU_PY_PSUP__' &
import array, errno, fcntl, json, os, select, shutil, signal, socket, sys, time
os.closerange(3, 4096)
sock_path, orig_ppid = sys.argv[1], int(sys.argv[2])
sup_dir = os.path.dirname(sock_path)
SIGS = {"TERM": signal.SIGTERM, "KILL": signal.SIGKILL, "INT": signal.SIGINT,
        "HUP": signal.SIGHUP, "USR1": signal.SIGUSR1, "USR2": signal.SIGUSR2}
def _sig_stop(_s, _f): raise SystemExit(0)
def _reset_sigs():
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGUSR1, signal.SIGUSR2, signal.SIGPIPE):
        signal.signal(s, signal.SIG_DFL)
signal.signal(signal.SIGTERM, _sig_stop)
signal.signal(signal.SIGINT, signal.SIG_IGN)
signal.signal(signal.SIGPIPE, signal.SIG_IGN)

srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
srv.bind(sock_path)
os.chmod(sock_path, 0o600)
srv.listen(16)
procs = {}
next_id = 1

def _close_fd(h, key):
    fd = h.get(key, -1)
    if fd >= 0:
        try: os.close(fd)
        except OSError: pass
        h[key] = -1

def _status_to_code(st):
    if os.WIFEXITED(st):
        return os.WEXITSTATUS(st)
    if os.WIFSIGNALED(st):
        return 128 + os.WTERMSIG(st)
    return 128

def _poll_pid(h):
    if h["rc"] is not None:
        return h["rc"]
    try:
        wpid, st = os.waitpid(h["pid"], os.WNOHANG)
    except ChildProcessError:
        h["rc"] = 0
        return 0
    if wpid == 0:
        return None
    h["rc"] = _status_to_code(st)
    return h["rc"]

def reap_all():
    for h in list(procs.values()):
        _close_fd(h, "in_fd")
        _close_fd(h, "out_fd")
        _close_fd(h, "ipc_wfd")
        _close_fd(h, "ipc_rfd")
        if _poll_pid(h) is None:
            try: os.kill(h["pid"], signal.SIGKILL)
            except OSError: pass
            dl = time.monotonic() + 1.0
            while _poll_pid(h) is None and time.monotonic() < dl:
                time.sleep(0.01)
    procs.clear()

def _fs(s):
    return os.fsdecode(s.encode("latin1"))

def _lift(fd, inheritable=False):
    if 0 <= fd < 5:
        nfd = fcntl.fcntl(fd, fcntl.F_DUPFD, 5)
        os.set_inheritable(nfd, inheritable)
        os.close(fd)
        return nfd
    os.set_inheritable(fd, inheritable)
    return fd

def _do_write(h, is_ipc, data, to_ms):
    caller = "proc/ipc-write" if is_ipc else "proc/write"
    if is_ipc:
        if not h["has_ipc"]:
            return {"ok": False, "err": "proc/ipc-write: handle was not spawned with ipc:true"}
        if h["ipc_wclosed"] or h["ipc_wfd"] < 0:
            return {"ok": False, "err": "proc/ipc-write: IPC write end already closed"}
        fd = h["ipc_wfd"]
    else:
        if h["inherit_tty"]:
            return {"ok": False, "err": "proc/write: child stdio is inherited (inherit_tty: true)"}
        if h["in_closed"] or h["in_fd"] < 0:
            return {"ok": False, "err": "proc/write: stdin already closed"}
        fd = h["in_fd"]
    if not data:
        return {"ok": True}
    was_blocking = None
    if to_ms > 0:
        was_blocking = os.get_blocking(fd)
        os.set_blocking(fd, False)
    dl = (time.monotonic() + to_ms / 1000.0) if to_ms > 0 else None
    off = 0
    need_poll = (dl is not None)
    try:
        while off < len(data):
            if need_poll:
                if os.getppid() != orig_ppid:
                    raise SystemExit(0)
                if dl is not None:
                    rem = dl - time.monotonic()
                    if rem <= 0:
                        return {"ok": False, "err": f"{caller}: timed out after {to_ms}ms"}
                    sl = min(rem, 0.2)
                else:
                    sl = 0.2
                _, wdy, _ = select.select([], [fd], [], sl)
                if not wdy:
                    if os.getppid() != orig_ppid:
                        raise SystemExit(0)
                    if dl is not None and time.monotonic() >= dl:
                        return {"ok": False, "err": f"{caller}: timed out after {to_ms}ms"}
                    continue
                if dl is None:
                    need_poll = False
            try:
                w = os.write(fd, data[off:])
            except BlockingIOError:
                need_poll = True
                continue
            except InterruptedError:
                continue
            if w <= 0:
                return {"ok": False, "err": f"{caller}: write failed"}
            off += w
    except OSError as e:
        return {"ok": False, "err": f"{caller}: write failed ({e})"}
    finally:
        if was_blocking is not None:
            try: os.set_blocking(fd, was_blocking)
            except OSError: pass
    return {"ok": True}

def _do_read_line(h, is_ipc, to_ms):
    caller = "proc/ipc-read-line" if is_ipc else "proc/read-line"
    if is_ipc:
        if not h["has_ipc"]:
            return {"_raw_resp": b"ERR\nproc/ipc-read-line: handle was not spawned with ipc:true"}
        fd = h["ipc_rfd"]
        buf = h["ipc_buf"]
        eof_key = "ipc_eof"
        disc_key = "ipc_discard"
    else:
        if h["inherit_tty"]:
            return {"_raw_resp": b"ERR\nproc/read-line: child stdio is inherited (inherit_tty: true)"}
        fd = h["out_fd"]
        buf = h["buf"]
        eof_key = "eof"
        disc_key = "discard"
    dl = (time.monotonic() + to_ms / 1000.0) if to_ms > 0 else None
    while True:
        if h[disc_key]:
            if buf:
                nl = buf.find(b"\n")
                if nl >= 0:
                    del buf[:nl + 1]
                    h[disc_key] = False
                    continue
                buf.clear()
            if h[eof_key]:
                h[disc_key] = False
                return {"_raw_resp": b"EOF\n"}
        else:
            nl = buf.find(b"\n")
            if nl >= 0:
                if nl > 4194304:
                    del buf[:nl + 1]
                    return {"_raw_resp": f"ERR\n{caller}: line exceeded 4 MiB limit".encode("ascii")}
                line = bytes(buf[:nl])
                del buf[:nl + 1]
                if b"\x00" in line: line = line.replace(b"\x00", b"")
                if line.endswith(b"\r"): line = line[:-1]
                return {"_raw_resp": b"OK\n" + line}
            if len(buf) > 4194304:
                buf.clear()
                h[disc_key] = True
                return {"_raw_resp": f"ERR\n{caller}: line exceeded 4 MiB limit".encode("ascii")}
            if h[eof_key]:
                if len(buf) > 0:
                    line = bytes(buf); buf.clear()
                    if b"\x00" in line: line = line.replace(b"\x00", b"")
                    if line.endswith(b"\r"): line = line[:-1]
                    return {"_raw_resp": b"OK\n" + line}
                return {"_raw_resp": b"EOF\n"}
        if os.getppid() != orig_ppid:
            raise SystemExit(0)
        if dl is not None:
            rem = dl - time.monotonic()
            if rem <= 0:
                return {"_raw_resp": f"ERR\n{caller}: timeout".encode("ascii")}
            sl = min(rem, 0.2)
        else:
            sl = 0.2
        rdy, _, _ = select.select([fd], [], [], sl)
        if not rdy:
            if os.getppid() != orig_ppid:
                raise SystemExit(0)
            if dl is not None and time.monotonic() >= dl:
                return {"_raw_resp": f"ERR\n{caller}: timeout".encode("ascii")}
            continue
        try:
            chunk = os.read(fd, 8192)
        except BlockingIOError:
            continue
        except InterruptedError:
            continue
        except OSError:
            chunk = b""
        if not chunk:
            h[eof_key] = True
        elif h[disc_key]:
            nl = chunk.find(b"\n")
            if nl >= 0:
                h[disc_key] = False
                buf.extend(chunk[nl + 1:])
        else:
            buf.extend(chunk)
            if len(buf) > 4194304 and buf.find(b"\n") < 0:
                buf.clear()
                h[disc_key] = True
                return {"_raw_resp": f"ERR\n{caller}: line exceeded 4 MiB limit".encode("ascii")}

def handle_cmd(cmd, passed_fds):
    global next_id
    op = cmd.get("op")
    if op == "spawn":
        if len(procs) >= 32:
            return {"ok": False, "err": "proc/spawn: maximum open handles exceeded (limit: 32)"}
        argv = [_fs(a) for a in cmd["argv"]]
        cwd = _fs(cmd["cwd"]) if cmd.get("cwd") else None
        inherit_tty = bool(cmd.get("inherit_tty", False))
        want_ipc = bool(cmd.get("ipc", False))
        stderr_mode = cmd.get("stderr", "null")
        if inherit_tty and len(passed_fds) != 3:
            return {"ok": False, "err": "proc/spawn: failed to receive inherited stdio descriptors"}
        env_ov = cmd.get("env")
        child_env = None
        if env_ov is not None:
            child_env = dict(os.environ)
            for k, v in env_ov.items():
                if v is None:
                    child_env.pop(_fs(k), None)
                else:
                    child_env[_fs(k)] = _fs(v)
        ip_r = ip_w = op_r = op_w = -1
        ipc_p2c_r = ipc_p2c_w = ipc_c2p_r = ipc_c2p_w = -1
        ep_r = ep_w = -1
        try:
            ep_r, ep_w = os.pipe()
            os.set_inheritable(ep_w, False)
            if not inherit_tty:
                ip_r, ip_w = os.pipe()
                op_r, op_w = os.pipe()
            if want_ipc:
                ipc_p2c_r, ipc_p2c_w = os.pipe()
                ipc_c2p_r, ipc_c2p_w = os.pipe()
            pid = os.fork()
        except OSError:
            for fd in (ep_r, ep_w, ip_r, ip_w, op_r, op_w, ipc_p2c_r, ipc_p2c_w, ipc_c2p_r, ipc_c2p_w):
                if fd >= 0:
                    try: os.close(fd)
                    except OSError: pass
            return {"ok": False, "err": "proc/spawn: pipe/fork failed"}

        if pid == 0:
            try:
                _reset_sigs()
                os.close(ep_r)
                if not inherit_tty:
                    os.close(ip_w)
                    os.close(op_r)
                if want_ipc:
                    os.close(ipc_p2c_w)
                    os.close(ipc_c2p_r)
                ep_w = _lift(ep_w, False)
                if inherit_tty:
                    t_in = _lift(passed_fds[0], False)
                    t_out = _lift(passed_fds[1], False)
                    t_err = _lift(passed_fds[2], False)
                else:
                    ip_r = _lift(ip_r, False)
                    op_w = _lift(op_w, False)
                if want_ipc:
                    c_rfd = _lift(ipc_p2c_r, False)
                    c_wfd = _lift(ipc_c2p_w, False)
                if inherit_tty:
                    os.dup2(t_in, 0); os.set_inheritable(0, True)
                    os.dup2(t_out, 1); os.set_inheritable(1, True)
                    os.dup2(t_err, 2); os.set_inheritable(2, True)
                    os.close(t_in); os.close(t_out); os.close(t_err)
                else:
                    os.dup2(ip_r, 0); os.set_inheritable(0, True)
                    os.dup2(op_w, 1); os.set_inheritable(1, True)
                    if stderr_mode == "merge":
                        os.dup2(op_w, 2); os.set_inheritable(2, True)
                    else:
                        dn = os.open(os.devnull, os.O_WRONLY)
                        if dn != 2:
                            os.dup2(dn, 2)
                            os.close(dn)
                        os.set_inheritable(2, True)
                    os.close(ip_r); os.close(op_w)
                if want_ipc:
                    os.dup2(c_rfd, 3); os.set_inheritable(3, True)
                    os.dup2(c_wfd, 4); os.set_inheritable(4, True)
                    os.close(c_rfd); os.close(c_wfd)
                start_close = 5 if want_ipc else 3
                if ep_w > start_close:
                    os.closerange(start_close, ep_w)
                os.closerange(ep_w + 1, max(1024, ep_w + 1))
                if cwd:
                    os.chdir(cwd)
                if child_env is not None:
                    os.execvpe(argv[0], argv, child_env)
                else:
                    os.execvp(argv[0], argv)
            except BaseException as exc:
                try:
                    ec = getattr(exc, "errno", 1) or 1
                    os.write(ep_w, str(ec).encode("ascii"))
                except OSError:
                    pass
                os._exit(127)
            os._exit(127)

        # Parent side of fork: close child ends and received TTY fds immediately
        os.close(ep_w)
        if not inherit_tty:
            os.close(ip_r); os.close(op_w)
        if want_ipc:
            os.close(ipc_p2c_r); os.close(ipc_c2p_w)
        for fd in passed_fds:
            try: os.close(fd)
            except OSError: pass
        passed_fds[:] = []

        err_bytes = b""
        while True:
            try:
                ch = os.read(ep_r, 64)
            except InterruptedError:
                continue
            if not ch: break
            err_bytes += ch
        os.close(ep_r)
        if err_bytes:
            for fd in (ip_w, op_r, ipc_p2c_w, ipc_c2p_r):
                if fd >= 0:
                    try: os.close(fd)
                    except OSError: pass
            while True:
                try:
                    os.waitpid(pid, 0)
                    break
                except InterruptedError:
                    continue
                except ChildProcessError:
                    break
            return {"ok": False, "err": f"proc/spawn: failed to execute '{argv[0]}'"}

        if not inherit_tty:
            os.set_inheritable(ip_w, False)
            os.set_inheritable(op_r, False)
            os.set_blocking(op_r, False)
        if want_ipc:
            os.set_inheritable(ipc_p2c_w, False)
            os.set_inheritable(ipc_c2p_r, False)
            os.set_blocking(ipc_c2p_r, False)

        hid = next_id; next_id += 1
        procs[hid] = {
            "pid": pid,
            "rc": None,
            "inherit_tty": inherit_tty,
            "in_fd": ip_w,
            "out_fd": op_r,
            "in_closed": inherit_tty,
            "eof": inherit_tty,
            "discard": False,
            "buf": bytearray(),
            "has_ipc": want_ipc,
            "ipc_wfd": ipc_p2c_w,
            "ipc_rfd": ipc_c2p_r,
            "ipc_wclosed": not want_ipc,
            "ipc_eof": not want_ipc,
            "ipc_discard": False,
            "ipc_buf": bytearray(),
        }
        resp = {"ok": True, "id": hid, "pid": pid}
        if want_ipc:
            resp["ipc_fds"] = [3, 4]
        return resp

    _OP_NAMES = {
        "write_raw": "proc/write", "write": "proc/write",
        "ipc_write_raw": "proc/ipc-write",
        "close_stdin": "proc/close-stdin", "ipc_close": "proc/ipc-close",
        "read_line": "proc/read-line", "ipc_read_line": "proc/ipc-read-line",
        "kill": "proc/kill", "wait": "proc/wait"
    }
    hid = cmd.get("id")
    h = procs.get(hid)
    if h is None:
        return {"ok": False, "err": f"{_OP_NAMES.get(op, op)}: invalid or closed handle"}

    if op == "write_raw":
        return _do_write(h, False, cmd.get("_raw", b""), int(cmd.get("timeout_ms", 0)))

    if op == "write":
        return _do_write(h, False, cmd["data"].encode("latin1"), 0)

    if op == "ipc_write_raw":
        return _do_write(h, True, cmd.get("_raw", b""), int(cmd.get("timeout_ms", 0)))

    if op == "close_stdin":
        if h["inherit_tty"]:
            return {"ok": False, "err": "proc/close-stdin: child stdio is inherited (inherit_tty: true)"}
        if not h["in_closed"] and h["in_fd"] >= 0:
            _close_fd(h, "in_fd")
            h["in_closed"] = True
        return {"ok": True}

    if op == "ipc_close":
        if not h["has_ipc"]:
            return {"ok": False, "err": "proc/ipc-close: handle was not spawned with ipc:true"}
        if not h["ipc_wclosed"] and h["ipc_wfd"] >= 0:
            _close_fd(h, "ipc_wfd")
            h["ipc_wclosed"] = True
        return {"ok": True}

    if op == "read_line":
        return _do_read_line(h, False, int(cmd.get("timeout_ms", 5000)))

    if op == "ipc_read_line":
        return _do_read_line(h, True, int(cmd.get("timeout_ms", 5000)))

    if op == "kill":
        sig = SIGS.get(cmd.get("sig", "TERM"), signal.SIGTERM)
        if _poll_pid(h) is None:
            try: os.kill(h["pid"], sig)
            except ProcessLookupError: pass
            except OSError as e: return {"ok": False, "err": f"proc/kill: {e}"}
        return {"ok": True}

    if op == "wait":
        to_ms = int(cmd.get("timeout_ms", 0))
        code = _poll_pid(h)
        if code is None:
            dl = (time.monotonic() + to_ms / 1000.0) if to_ms > 0 else None
            slp = 0.002
            while code is None:
                if os.getppid() != orig_ppid:
                    raise SystemExit(0)
                if dl is not None:
                    rem = dl - time.monotonic()
                    if rem <= 0:
                        return {"ok": True, "code": -1, "timed_out": True}
                    time.sleep(min(slp, rem))
                else:
                    time.sleep(slp)
                if slp < 0.02:
                    slp = min(0.02, slp * 2.0)
                code = _poll_pid(h)
        _close_fd(h, "in_fd")
        _close_fd(h, "out_fd")
        _close_fd(h, "ipc_wfd")
        _close_fd(h, "ipc_rfd")
        del procs[hid]
        return {"ok": True, "code": code, "timed_out": False}

    return {"ok": False, "err": "unknown op"}

_CMSG_SPACE = socket.CMSG_SPACE(array.array("i", [0, 0, 0]).itemsize * 3)

try:
    while True:
        if os.getppid() != orig_ppid:
            break
        rdy, _, _ = select.select([srv], [], [], 0.02)
        if not rdy: continue
        try: conn, _ = srv.accept()
        except OSError: break
        passed_fds = []
        try:
            conn.settimeout(10.0)
            raw = bytearray()
            while True:
                if not passed_fds:
                    d, ancdata, _flags, _addr = conn.recvmsg(65536, _CMSG_SPACE)
                    for cmsg_level, cmsg_type, cmsg_data in ancdata:
                        if cmsg_level == socket.SOL_SOCKET and cmsg_type == socket.SCM_RIGHTS:
                            arr = array.array("i")
                            arr.frombytes(cmsg_data[:len(cmsg_data) - (len(cmsg_data) % arr.itemsize)])
                            passed_fds.extend(arr)
                else:
                    d = conn.recv(65536)
                if not d: break
                raw.extend(d)
                if len(raw) > 8388608: break
            if raw:
                raw_b = bytes(raw)
                if raw_b.startswith(b"WRAW:") or raw_b.startswith(b"WIPC:"):
                    wop = "ipc_write_raw" if raw_b.startswith(b"WIPC:") else "write_raw"
                    nl = raw_b.find(b"\n")
                    hdr = raw_b[5:nl].decode("ascii")
                    if ":" in hdr:
                        hid_s, to_s = hdr.split(":", 1)
                        res = handle_cmd({"op": wop, "id": int(hid_s), "timeout_ms": int(to_s), "_raw": raw_b[nl+1:]}, passed_fds)
                    else:
                        res = handle_cmd({"op": wop, "id": int(hdr), "_raw": raw_b[nl+1:]}, passed_fds)
                else:
                    res = handle_cmd(json.loads(raw_b.decode("latin1")), passed_fds)
                if isinstance(res, dict) and "_raw_resp" in res:
                    conn.sendall(res["_raw_resp"])
                else:
                    conn.sendall(json.dumps(res, ensure_ascii=False).encode("latin1"))
        except Exception as e:
            try: conn.sendall(json.dumps({"ok": False, "err": str(e)}).encode("utf-8"))
            except OSError: pass
        finally:
            for fd in passed_fds:
                try: os.close(fd)
                except OSError: pass
            try: conn.close()
            except OSError: pass
finally:
    reap_all()
    try: srv.close()
    except OSError: pass
    shutil.rmtree(sup_dir, ignore_errors=True)
__SHIMU_PY_PSUP__
  PROC_SUP_PID=$!
  _ps_w=0
  while [ "$_ps_w" -lt 100 ]; do
    [ -S "$PROC_SUP_SOCK" ] && return 0
    if ! kill -0 "$PROC_SUP_PID" 2>/dev/null; then break; fi
    sleep_short_20ms_sh
    _ps_w=$((_ps_w + 1))
  done
  rerr "proc/spawn: supervisor failed to start"
  return 1
}

proc_sup_rpc_sh() {
  # proc_sup_rpc_sh <json_payload> -> RET = parsed map vid
  _pr_out=$(printf '%s' "$1" | python3 -I -W ignore -c '
import socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    s.connect(sys.argv[1])
    s.sendall(sys.stdin.buffer.read())
    s.shutdown(socket.SHUT_WR)
    chunks = []
    while True:
        d = s.recv(65536)
        if not d: break
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
finally:
    s.close()
' "$PROC_SUP_SOCK" 2>/dev/null && printf x) || { rerr "proc/spawn: supervisor communication failed"; return 1; }
  _pr_out=${_pr_out%x}
  if [ -z "$_pr_out" ] || ! json_parse_str "$_pr_out"; then
    rerr "proc/spawn: invalid supervisor response"; return 1
  fi
  return 0
}

proc_sup_spawn_tty_rpc_sh() {
  # proc_sup_spawn_tty_rpc_sh <json_payload> -> RET = parsed map vid
  # Passes real parent fds 0/1/2 via SCM_RIGHTS without stdio redirections
  PROC_SUP_SEQ=$((PROC_SUP_SEQ + 1))
  _pst_qf="${PROC_SUP_DIR}/q_${PROC_SUP_SEQ}"
  _pst_rf="${PROC_SUP_DIR}/r_${PROC_SUP_SEQ}"
  if ! { printf '%s' "$1" > "$_pst_qf"; } 2>/dev/null; then
    rm -f -- "$_pst_qf" "$_pst_rf"
    rerr "proc/spawn: cannot write supervisor request"; return 1
  fi
  python3 -I -W ignore -c '
import array, os, socket, sys
sock_path, req_path, resp_path = sys.argv[1], sys.argv[2], sys.argv[3]
opened_dn = []
try:
    with open(req_path, "rb") as f:
        payload = f.read()
    fds = []
    for fd in (0, 1, 2):
        try:
            os.fstat(fd)
            fds.append(fd)
        except OSError:
            dn = os.open(os.devnull, os.O_RDONLY if fd == 0 else os.O_WRONLY)
            fds.append(dn)
            opened_dn.append(dn)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.connect(sock_path)
        anc = [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", fds))]
        head = payload[:4096] if payload else b" "
        sent = s.sendmsg([head], anc)
        if sent < len(payload):
            s.sendall(payload[sent:])
        s.shutdown(socket.SHUT_WR)
        chunks = []
        while True:
            d = s.recv(65536)
            if not d: break
            chunks.append(d)
        with open(resp_path, "wb") as f:
            f.write(b"".join(chunks))
    finally:
        s.close()
except Exception:
    sys.exit(1)
finally:
    for dn in opened_dn:
        try: os.close(dn)
        except OSError: pass
' "$PROC_SUP_SOCK" "$_pst_qf" "$_pst_rf"
  _pst_rc=$?
  _pst_out=""
  if [ "$_pst_rc" -eq 0 ] && [ -r "$_pst_rf" ]; then
    read_file_exact "$_pst_rf"
    _pst_out=$RET
  fi
  rm -f -- "$_pst_qf" "$_pst_rf"
  if [ "$_pst_rc" -ne 0 ]; then
    rerr "proc/spawn: supervisor communication failed"; return 1
  fi
  if [ -z "$_pst_out" ] || ! json_parse_str "$_pst_out"; then
    rerr "proc/spawn: invalid supervisor response"; return 1
  fi
  return 0
}

proc_sup_raw_rpc_sh() {
  # proc_sup_raw_rpc_sh <json_payload> -> _PR_RAW = raw response bytes
  _PR_RAW=$(printf '%s' "$1" | python3 -I -W ignore -c '
import socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    s.connect(sys.argv[1])
    s.sendall(sys.stdin.buffer.read())
    s.shutdown(socket.SHUT_WR)
    chunks = []
    while True:
        d = s.recv(65536)
        if not d: break
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
finally:
    s.close()
' "$PROC_SUP_SOCK" 2>/dev/null && printf x) || return 1
  _PR_RAW=${_PR_RAW%x}
  return 0
}

fs_watch_snap_sh() {
  # fs_watch_snap_sh <path> <recursive:0|1> -> RET = map {relpath: "type:size:mtime_ns"}
  _fws_p=$1; _fws_rec=$2
  if command -v python3 >/dev/null 2>&1; then
    _fws_raw=$(python3 -I -W ignore - "$_fws_p" "$_fws_rec" 2>/dev/null <<'__SHIMU_PY_SNAP__'
import json, os, stat, sys
root, rec = sys.argv[1], sys.argv[2] == "1"
out = {}
def fmt(st):
    t = "d" if stat.S_ISDIR(st.st_mode) else ("l" if stat.S_ISLNK(st.st_mode) else "f")
    return f"{t}:{st.st_size}:{st.st_mtime_ns}"
try:
    rst = os.stat(root)
except OSError:
    print("{}")
    sys.exit(0)
if not stat.S_ISDIR(rst.st_mode):
    base = os.path.basename(root.rstrip("/")) or root
    out[base] = fmt(rst)
    print(json.dumps(out, ensure_ascii=False))
    sys.exit(0)
cnt = 0
def walk(cur, rel, depth):
    global cnt
    if depth > 32 or cnt >= 4096: return
    try: entries = sorted(os.listdir(cur))
    except OSError: return
    for name in entries:
        if cnt >= 4096: return
        full = os.path.join(cur, name)
        rpath = f"{rel}/{name}" if rel else name
        try: st = os.lstat(full)
        except OSError: continue
        out[rpath] = fmt(st)
        cnt += 1
        if rec and stat.S_ISDIR(st.st_mode) and not stat.S_ISLNK(st.st_mode):
            walk(full, rpath, depth + 1)
walk(root, "", 0)
print(json.dumps(out, ensure_ascii=False))
__SHIMU_PY_SNAP__
    )
    if [ -n "$_fws_raw" ] && json_parse_str "$_fws_raw"; then
      return 0
    fi
  fi
  # Pure-POSIX fallback when python3 is unavailable
  mkm; _fws_m=$RET
  if [ ! -e "$_fws_p" ] && [ ! -L "$_fws_p" ]; then RET=$_fws_m; return 0; fi
  if [ ! -d "$_fws_p" ]; then
    fs_watch_lstat_sh "$_fws_p" 1
    _fws_b=${_fws_p%/}; _fws_b=${_fws_b##*/}; [ -z "$_fws_b" ] && _fws_b=$_fws_p
    mputs "$_fws_m" "$_fws_b" "$RET"
    RET=$_fws_m; return 0
  fi
  _FWS_CNT=0
  fs_watch_walk_sh "$_fws_p" "" "$_fws_rec" 0 "$_fws_m"
  RET=$_fws_m; return 0
}

fs_watch_lstat_sh() {
  # fs_watch_lstat_sh <path> <follow:0|1> -> RET = "t:size:mtime"
  _fls_p=$1; _fls_fol=$2
  _fls_t="f"
  if [ "$_fls_fol" -eq 0 ] && [ -L "$_fls_p" ]; then
    _fls_t="l"
  elif [ -d "$_fls_p" ]; then
    _fls_t="d"
  fi
  _fls_arg=$_fls_p; case $_fls_arg in -*) _fls_arg="./$_fls_arg" ;; esac
  _fls_sz=0; _fls_mt=0
  if command -v stat >/dev/null 2>&1; then
    _fls_s=""
    if [ "$_fls_fol" -eq 1 ]; then
      _fls_s=$(stat -L -c '%s:%Y' "$_fls_arg" 2>/dev/null) || _fls_s=$(stat -L -f '%z:%m' "$_fls_arg" 2>/dev/null) || _fls_s=""
    else
      _fls_s=$(stat -c '%s:%Y' "$_fls_arg" 2>/dev/null) || _fls_s=$(stat -f '%z:%m' "$_fls_arg" 2>/dev/null) || _fls_s=""
    fi
    case $_fls_s in
    *:*) _fls_sz=${_fls_s%%:*}; _fls_mt=${_fls_s#*:} ;;
    esac
  fi
  RET="${_fls_t}:${_fls_sz}:${_fls_mt}"
}

fs_watch_walk_sh() {
  # fs_watch_walk_sh <dir> <rel_prefix> <rec:0|1> <depth> <map_id>
  if [ "$4" -gt 32 ] || [ "$_FWS_CNT" -ge 4096 ]; then return 0; fi
  _fww_dir=$1; _fww_rel=$2; _fww_rec=$3; _fww_dep=$4; _fww_map=$5
  _fww_base=${_fww_dir%/}; [ -z "$_fww_base" ] && _fww_base="/"
  for _fww_fp in "${_fww_base}"/* "${_fww_base}"/.[!.]* "${_fww_base}"/..?*; do
    [ "$_FWS_CNT" -ge 4096 ] && return 0
    if [ ! -e "$_fww_fp" ] && [ ! -L "$_fww_fp" ]; then continue; fi
    _fww_nm=${_fww_fp##*/}
    if [ -n "$_fww_rel" ]; then _fww_rp="${_fww_rel}/${_fww_nm}"; else _fww_rp=$_fww_nm; fi
    fs_watch_lstat_sh "$_fww_fp" 0
    mputs "$_fww_map" "$_fww_rp" "$RET"
    _FWS_CNT=$((_FWS_CNT + 1))
    if [ "$_fww_rec" -eq 1 ] && [ -d "$_fww_fp" ] && [ ! -L "$_fww_fp" ]; then
      fs_watch_walk_sh "$_fww_fp" "$_fww_rp" 1 $((_fww_dep + 1)) "$_fww_map"
      _fww_dir=$1; _fww_rel=$2; _fww_rec=$3; _fww_dep=$4; _fww_map=$5
    fi
  done
}

async_sleep_ms_sh() {
  # async_sleep_ms_sh <ms> <env_id>
  _as_ms=$1; _as_env=$2
  [ "$_as_ms" -le 0 ] && return 0
  _as_dur=$(printf '%d.%03d' "$((_as_ms / 1000))" "$((_as_ms % 1000))")
  if command -v sleep >/dev/null 2>&1; then
    sleep "$_as_dur" 2>/dev/null || sleep 1 2>/dev/null || true
  elif command -v python3 >/dev/null 2>&1; then
    python3 -I -W ignore -c "import time; time.sleep($_as_dur)" 2>/dev/null || true
  fi
  if [ "${SIG_ANY:-0}" -ne 0 ]; then
    dispatch_pending_signals_sh "$_as_env" || return 1
  fi
  return 0
}

async_now_ms_sh() {
  if command -v python3 >/dev/null 2>&1; then
    RET=$(python3 -I -W ignore -c 'import time; print(int(time.monotonic()*1000))' 2>/dev/null || echo 0)
  elif command -v date >/dev/null 2>&1; then
    _an_s=$(date +%s 2>/dev/null || echo 0)
    is_int "$_an_s" && RET=$((_an_s * 1000)) || RET=0
  else
    RET=0
  fi
}

call_builtin_async() {
  # call_builtin_async <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Safe Signal Trapping (cap: core) ----
  sys/trap)
    ac 2 2 || return 1
    get_v12
    rt "$_v1" S || return 1
    vget _st_sig "$_v1"
    if ! _sig_idx_sh "$_st_sig"; then
      rerr "sys/trap: unsupported signal '$_st_sig' (allowed: INT TERM HUP USR1 USR2)"; return 1
    fi
    _st_idx=$RET
    vtype _st_ht "$_v2"
    if [ "$_st_ht" = "N" ]; then
      eval "SIG_H_$_st_idx=0; SIG_P_$_st_idx=0"
      trap - "$_st_sig"
      _sig_recount_sh
    elif [ "$_st_ht" = "S" ]; then
      vget _st_hs "$_v2"
      if [ "$_st_hs" = "default" ]; then
        eval "SIG_H_$_st_idx=0; SIG_P_$_st_idx=0"
        trap - "$_st_sig"
        _sig_recount_sh
      elif [ "$_st_hs" = "ignore" ]; then
        eval "SIG_H_$_st_idx=0; SIG_P_$_st_idx=0"
        trap '' "$_st_sig"
        _sig_recount_sh
      else
        rerr "sys/trap: handler must be fn, nil, \"default\", or \"ignore\""; return 1
      fi
    elif [ "$_st_ht" = "F" ] || [ "$_st_ht" = "P" ]; then
      eval "SIG_H_$_st_idx=\$_v2; SIG_P_$_st_idx=0"
      trap "_sig_mark_sh $_st_idx" "$_st_sig"
      SIG_HAS_TRAP=1
    else
      rerr "sys/trap: handler must be fn, nil, \"default\", or \"ignore\""; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  # ---- Parallel Process Pool (cap: exec) ----
  proc/parallel)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    rt "$_v1" L || return 1
    _pp_mj=4; _pp_def_to=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" M || return 1
      if mget "$_v2" "max_jobs"; then
        req_t "proc/parallel max_jobs" "$RET" "I" || return 1
        vget _pp_mj "$RET"
        if [ "$_pp_mj" -lt 1 ] || [ "$_pp_mj" -gt 64 ]; then rerr "proc/parallel: max_jobs must be 1..64"; return 1; fi
      fi
      if mget "$_v2" "timeout_ms"; then
        req_t "proc/parallel timeout_ms" "$RET" "I" || return 1
        vget _pp_def_to "$RET"
        if [ "$_pp_def_to" -lt 1 ] || [ "$_pp_def_to" -gt 300000 ]; then rerr "proc/parallel: timeout_ms must be 1..300000"; return 1; fi
      fi
    fi
    llen _pp_n "$_v1"
    if [ "$_pp_n" -gt 256 ]; then rerr "proc/parallel: too many jobs (limit: 256)"; return 1; fi
    if [ "$_pp_n" -eq 0 ]; then mkl; return 0; fi

    # Validate all jobs upfront and build normalized JSON spec list
    mkl; _pp_norm=$RET
    _pp_i=0
    while [ "$_pp_i" -lt "$_pp_n" ]; do
      lget _pp_j "$_v1" "$_pp_i"
      vtype _pp_jt "$_pp_j"
      mkm; _pp_jm=$RET
      _pp_av=0; _pp_to=$_pp_def_to
      if [ "$_pp_jt" = "L" ]; then
        _pp_av=$_pp_j
      elif [ "$_pp_jt" = "M" ]; then
        if ! mget "$_pp_j" "argv"; then rerr "proc/parallel: job $_pp_i missing 'argv'"; return 1; fi
        _pp_av=$RET; req_t "proc/parallel argv" "$_pp_av" "L" || return 1
        if mget "$_pp_j" "stdin"; then
          req_t "proc/parallel stdin" "$RET" "S" || return 1
          mput "$_pp_jm" "stdin" "$RET"
        fi
        if mget "$_pp_j" "cwd"; then
          req_t "proc/parallel cwd" "$RET" "S" || return 1
          vget _pp_cwd "$RET"
          if [ ! -d "$_pp_cwd" ]; then rerr "proc/parallel: invalid cwd '$_pp_cwd'"; return 1; fi
          mputs "$_pp_jm" "cwd" "$_pp_cwd"
        fi
        if mget "$_pp_j" "env"; then
          req_t "proc/parallel env" "$RET" "M" || return 1
          _pp_em=$RET
          mkm; _pp_es=$RET
          eval "_pp_en=\$VM_$_pp_em"; _pp_ei=0
          while [ "$_pp_ei" -lt "$_pp_en" ]; do
            eval "_pp_ek=\$VMK_${_pp_em}_${_pp_ei}; _pp_ev=\$VMV_${_pp_em}_${_pp_ei}"
            if ! is_valid_env_name_sh "$_pp_ek"; then rerr "proc/parallel: invalid env var name '$_pp_ek'"; return 1; fi
            v2s "$_pp_ev" 0 || return 1
            mputs "$_pp_es" "$_pp_ek" "$RET"
            _pp_ei=$((_pp_ei + 1))
          done
          mput "$_pp_jm" "env" "$_pp_es"
        fi
        if mget "$_pp_j" "timeout_ms"; then
          req_t "proc/parallel timeout_ms" "$RET" "I" || return 1
          vget _pp_to "$RET"
          if [ "$_pp_to" -lt 1 ] || [ "$_pp_to" -gt 300000 ]; then rerr "proc/parallel: timeout_ms must be 1..300000"; return 1; fi
        fi
      else
        rerr "proc/parallel: job $_pp_i must be argv list or map"; return 1
      fi
      llen _pp_an "$_pp_av"
      if [ "$_pp_an" -eq 0 ]; then rerr "proc/parallel: job $_pp_i argv must not be empty"; return 1; fi
      _pp_ai=0
      while [ "$_pp_ai" -lt "$_pp_an" ]; do
        lget _pp_ae "$_pp_av" "$_pp_ai"
        req_t "proc/parallel argv" "$_pp_ae" "S" || return 1
        _pp_ai=$((_pp_ai + 1))
      done
      mput "$_pp_jm" "argv" "$_pp_av"
      [ "$_pp_to" -gt 0 ] && mputi "$_pp_jm" "timeout_ms" "$_pp_to"
      lpush "$_pp_norm" "$_pp_jm"
      _pp_i=$((_pp_i + 1))
    done

    if command -v python3 >/dev/null 2>&1; then
      val_to_json "$_pp_norm" || return 1
      _pp_jraw=$RET
      _pp_out=$(printf '%s' "$_pp_jraw" | python3 -I -W ignore -c '
import concurrent.futures, json, os, signal, subprocess, sys
max_jobs = int(sys.argv[1])
jobs = json.loads(sys.stdin.buffer.read().decode("latin1"))
def _reset_sigs():
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGUSR1, signal.SIGUSR2, signal.SIGPIPE):
        signal.signal(s, signal.SIG_DFL)
def _fs(s):
    return os.fsdecode(s.encode("latin1"))
def run_one(j):
    argv = [_fs(a) for a in j["argv"]]
    sin = j.get("stdin")
    cwd = _fs(j["cwd"]) if j.get("cwd") else None
    env = None
    if "env" in j:
        env = dict(os.environ)
        for k, v in j["env"].items():
            env[_fs(k)] = _fs(v)
    to_ms = j.get("timeout_ms", 0)
    try:
        p = subprocess.Popen(argv, stdin=subprocess.PIPE if sin is not None else subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=cwd, env=env,
                             start_new_session=True, preexec_fn=_reset_sigs)
    except OSError:
        return {"code": 127, "out": "", "err": "", "timed_out": False}
    timed_out = False
    try:
        ob, eb = p.communicate(input=sin.encode("latin1") if sin is not None else None,
                               timeout=(to_ms / 1000.0) if to_ms > 0 else None)
        rc = p.returncode
        code = (128 - rc) if rc < 0 else rc
    except subprocess.TimeoutExpired:
        timed_out = True
        try: os.killpg(p.pid, signal.SIGKILL)
        except OSError:
            try: p.kill()
            except OSError: pass
        for f in (p.stdin, p.stdout, p.stderr):
            if f:
                try: f.close()
                except OSError: pass
        try: p.wait(timeout=1.0)
        except Exception: pass
        ob, eb = b"", b""
        code = 124
    ob = (ob or b"")[:4194304].replace(b"\x00", b"")
    eb = (eb or b"")[:4194304].replace(b"\x00", b"")
    return {"code": code, "out": ob.decode("latin1"), "err": eb.decode("latin1"), "timed_out": timed_out}
with concurrent.futures.ThreadPoolExecutor(max_workers=min(max_jobs, max(1, len(jobs)))) as ex:
    res = list(ex.map(run_one, jobs))
sys.stdout.buffer.write(json.dumps(res, ensure_ascii=False).encode("latin1"))
' "$_pp_mj" 2>/dev/null)
      if [ -z "$_pp_out" ] || ! json_parse_str "$_pp_out"; then
        rerr "proc/parallel: execution failed"; return 1
      fi
      return 0
    fi
    # Fallback without python3: sequential proc/run via call_builtin
    mkl; _pp_res=$RET
    _pp_i=0
    while [ "$_pp_i" -lt "$_pp_n" ]; do
      lget _pp_jm "$_pp_norm" "$_pp_i"
      mget "$_pp_jm" "argv"; _pp_av=$RET
      mkl; _pp_ca=$RET; lpush "$_pp_ca" "$_pp_av"; lpush "$_pp_ca" "$_pp_jm"
      ERR=0; ERR_MSG=""; ERR_TRACE_N=0
      call_builtin_caps "proc/run" "$_pp_ca" "$_benv"
      if [ "$ERR" -ne 0 ]; then
        _pp_em=$ERR_MSG; ERR=0; ERR_MSG=""; ERR_TRACE_N=0
        mkm; _pp_rm=$RET
        mputi "$_pp_rm" "code" 124; mputs "$_pp_rm" "out" ""; mputs "$_pp_rm" "err" ""; mput "$_pp_rm" "timed_out" "$V_TRUE"
        lpush "$_pp_res" "$_pp_rm"
      else
        _pp_rm=$RET; mput "$_pp_rm" "timed_out" "$V_FALSE"
        lpush "$_pp_res" "$_pp_rm"
      fi
      _pp_i=$((_pp_i + 1))
    done
    RET=$_pp_res; return 0
    ;;

  # ---- Parallel HTTP Batch (cap: http) ----
  http/parallel)
    ac 1 2 || return 1
    req_cap "http" || return 1
    get_v1
    rt "$_v1" L || return 1
    _hp_mj=4
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" M || return 1
      if mget "$_v2" "max_jobs"; then
        req_t "http/parallel max_jobs" "$RET" "I" || return 1
        vget _hp_mj "$RET"
        if [ "$_hp_mj" -lt 1 ] || [ "$_hp_mj" -gt 32 ]; then rerr "http/parallel: max_jobs must be 1..32"; return 1; fi
      fi
    fi
    llen _hp_n "$_v1"
    if [ "$_hp_n" -gt 128 ]; then rerr "http/parallel: too many requests (limit: 128)"; return 1; fi
    if [ "$_hp_n" -eq 0 ]; then mkl; return 0; fi

    # Validate all requests upfront!
    mkl; _hp_reqs=$RET
    _hp_i=0
    while [ "$_hp_i" -lt "$_hp_n" ]; do
      lget _hp_it "$_v1" "$_hp_i"
      vtype _hp_t "$_hp_it"
      if [ "$_hp_t" = "S" ]; then
        vget _hp_u "$_hp_it"
        validate_http_url "$_hp_u" "http/parallel" || return 1
        mkm; _hp_rm=$RET; mputs "$_hp_rm" "url" "$_hp_u"
        lpush "$_hp_reqs" "$_hp_rm"
      elif [ "$_hp_t" = "M" ]; then
        if ! mget "$_hp_it" "url"; then rerr "http/parallel: missing required 'url' field"; return 1; fi
        req_t "http/parallel url" "$RET" "S" || return 1
        vget _hp_u "$RET"; validate_http_url "$_hp_u" "http/parallel" || return 1
        if mget "$_hp_it" "method"; then
          req_t "http/parallel method" "$RET" "S" || return 1
          vget _hp_m "$RET"
          case $_hp_m in -*) rerr "http/parallel: invalid HTTP method"; return 1 ;; esac
          if ! is_http_token_sh "$_hp_m"; then rerr "http/parallel: invalid HTTP method"; return 1; fi
        fi
        if mget "$_hp_it" "body"; then req_t "http/parallel body" "$RET" "S" || return 1; fi
        if mget "$_hp_it" "headers"; then
          req_t "http/parallel headers" "$RET" "M" || return 1
          _hp_hm=$RET
          eval "_hp_hn=\$VM_$_hp_hm"; _hp_hi=0
          while [ "$_hp_hi" -lt "$_hp_hn" ]; do
            eval "_hp_hk=\$VMK_${_hp_hm}_${_hp_hi}; _hp_hv=\$VMV_${_hp_hm}_${_hp_hi}"
            case $_hp_hk in *"$NL"*|*"$CR"*) rerr "http/parallel: invalid newline in header"; return 1 ;; esac
            if ! is_http_token_sh "$_hp_hk"; then rerr "http/parallel: invalid header name"; return 1; fi
            v2s "$_hp_hv" 0 || return 1
            case $RET in *"$NL"*|*"$CR"*) rerr "http/parallel: invalid newline in header"; return 1 ;; esac
            _hp_hi=$((_hp_hi + 1))
          done
        fi
        if mget "$_hp_it" "timeout_ms"; then
          req_t "http/parallel timeout_ms" "$RET" "I" || return 1
          vget _hp_to "$RET"
          if [ "$_hp_to" -le 0 ]; then rerr "http/parallel: timeout_ms must be > 0"; return 1; fi
        fi
        _hp_ibb=0
        if mget "$_hp_it" "include_headers"; then
          req_t "http/parallel include_headers" "$RET" "B" || return 1
        fi
        if mget "$_hp_it" "body_bytes"; then
          req_t "http/parallel body_bytes" "$RET" "B" || return 1
          vget _hp_ibb "$RET"
        fi
        if mget "$_hp_it" "out_file"; then
          req_t "http/parallel out_file" "$RET" "S" || return 1
          vget _hp_iof "$RET"
          if [ -z "$_hp_iof" ]; then rerr "http/parallel: out_file must not be empty"; return 1; fi
          req_cap "fs-write" || return 1
          req_fsr "$_hp_iof" 1 || return 1
          if [ "$_hp_ibb" -eq 1 ]; then rerr "http/parallel: body_bytes and out_file are mutually exclusive"; return 1; fi
        fi
        lpush "$_hp_reqs" "$_hp_it"
      else
        rerr "http/parallel: item $_hp_i must be URL str or request map"; return 1
      fi
      _hp_i=$((_hp_i + 1))
    done

    if ! mk_priv_tmpdir_sh "shimu_hpar_"; then
      rerr "http/parallel: cannot create temp dir"; return 1
    fi
    _hp_dir=$RET

    # Launch bounded waves of max_jobs parallel subshells reusing do_http_req_sh!
    _hp_i=0
    while [ "$_hp_i" -lt "$_hp_n" ]; do
      _hp_b=0
      _hp_pids=""
      while [ "$_hp_b" -lt "$_hp_mj" ] && [ "$_hp_i" -lt "$_hp_n" ]; do
        lget _hp_rm "$_hp_reqs" "$_hp_i"
        _hp_idx=$_hp_i
        (
          trap - INT TERM HUP USR1 USR2 2>/dev/null || true
          ipc_close_in_subshell_sh
          PROC_SEQ=$((10000 + _hp_idx * 10))
          ERR=0; ERR_MSG=""; ERR_TRACE_N=0
          if do_http_req_sh "$_hp_rm" "http/parallel"; then
            _hr_m=$RET
            mget "$_hr_m" "status"; vget _hr_st "$RET"
            mget "$_hr_m" "body"; _hr_bv=$RET; vtype _hr_bt "$_hr_bv"
            printf '1\n%s\n%s\n' "$_hr_st" "$_hr_bt" > "${_hp_dir}/${_hp_idx}.meta"
            if [ "$_hr_bt" = "L" ]; then
              llen _hr_bl "$_hr_bv"; _hr_bi=0; _hr_bs=""
              : > "${_hp_dir}/${_hp_idx}.bbytes"
              while [ "$_hr_bi" -lt "$_hr_bl" ]; do
                lget _hr_be "$_hr_bv" "$_hr_bi"; vget _hr_bn "$_hr_be"
                _hr_bs="${_hr_bs} ${_hr_bn}"
                _hr_bi=$((_hr_bi + 1))
                if [ $((_hr_bi % 512)) -eq 0 ] || [ "$_hr_bi" -eq "$_hr_bl" ]; then
                  printf '%s\n' "$_hr_bs" >> "${_hp_dir}/${_hp_idx}.bbytes"
                  _hr_bs=""
                fi
              done
            else
              vget _hr_bd "$_hr_bv"
              printf '%s' "$_hr_bd" > "${_hp_dir}/${_hp_idx}.body"
            fi
            if mget "$_hr_m" "headers"; then
              if val_to_json "$RET"; then printf '%s' "$RET" > "${_hp_dir}/${_hp_idx}.hdrs"; fi
            fi
            if mget "$_hr_m" "bytes"; then
              vget _hr_nb "$RET"
              printf '%s' "$_hr_nb" > "${_hp_dir}/${_hp_idx}.nbytes"
            fi
          else
            printf '0\n0\nS\n' > "${_hp_dir}/${_hp_idx}.meta"
            printf '%s' "$ERR_MSG" > "${_hp_dir}/${_hp_idx}.err"
          fi
        ) &
        _hp_pids="$_hp_pids $!"
        _hp_i=$((_hp_i + 1))
        _hp_b=$((_hp_b + 1))
      done
      for _hp_p in $_hp_pids; do
        while :; do
          wait "$_hp_p" 2>/dev/null
          _hp_wrc=$?
          if [ "$_hp_wrc" -le 128 ] || ! kill -0 "$_hp_p" 2>/dev/null; then break; fi
        done
      done
    done

    mkl; _hp_out=$RET
    _hp_i=0
    while [ "$_hp_i" -lt "$_hp_n" ]; do
      if [ -r "${_hp_dir}/${_hp_i}.meta" ]; then
        _hp_ok=""; _hp_st=""; _hp_bt="S"
        { IFS= read -r _hp_ok; IFS= read -r _hp_st; IFS= read -r _hp_bt || true; } < "${_hp_dir}/${_hp_i}.meta"
        mkm; _hp_fm=$RET
        if [ "$_hp_ok" = "1" ] && is_int "$_hp_st"; then
          mput "$_hp_fm" "ok" "$V_TRUE"; mputi "$_hp_fm" "status" "$_hp_st"
          if [ -r "${_hp_dir}/${_hp_i}.hdrs" ]; then
            read_file_exact "${_hp_dir}/${_hp_i}.hdrs"
            if json_parse_str "$RET"; then mput "$_hp_fm" "headers" "$RET"; else ERR=0; ERR_MSG=""; fi
          fi
          if [ "$_hp_bt" = "L" ]; then
            mkl; _hp_bl=$RET
            if [ -r "${_hp_dir}/${_hp_i}.bbytes" ]; then
              while IFS= read -r _hp_bline || [ -n "$_hp_bline" ]; do
                for _hp_bv in $_hp_bline; do lpushi "$_hp_bl" "$_hp_bv"; done
              done < "${_hp_dir}/${_hp_i}.bbytes"
            fi
            mput "$_hp_fm" "body" "$_hp_bl"
          else
            read_file_exact "${_hp_dir}/${_hp_i}.body"; _hp_bd=$RET
            mputs "$_hp_fm" "body" "$_hp_bd"
          fi
          if [ -r "${_hp_dir}/${_hp_i}.nbytes" ]; then
            read_file_exact "${_hp_dir}/${_hp_i}.nbytes"; _hp_nb=$RET
            is_int "$_hp_nb" && mputi "$_hp_fm" "bytes" "$_hp_nb"
          fi
          mput "$_hp_fm" "error" "$V_NIL"
        else
          _hp_er="http/parallel: worker failed"
          if [ -r "${_hp_dir}/${_hp_i}.err" ]; then read_file_exact "${_hp_dir}/${_hp_i}.err"; _hp_er=$RET; fi
          mput "$_hp_fm" "ok" "$V_FALSE"; mputi "$_hp_fm" "status" 0; mputs "$_hp_fm" "body" ""; mputs "$_hp_fm" "error" "$_hp_er"
        fi
        lpush "$_hp_out" "$_hp_fm"
      else
        mkm; _hp_fm=$RET
        mput "$_hp_fm" "ok" "$V_FALSE"; mputi "$_hp_fm" "status" 0; mputs "$_hp_fm" "body" ""; mputs "$_hp_fm" "error" "http/parallel: worker failed"
        lpush "$_hp_out" "$_hp_fm"
      fi
      _hp_i=$((_hp_i + 1))
    done
    net_rm_rf_sh "$_hp_dir"
    RET=$_hp_out; return 0
    ;;

  # ---- Streaming Interactive Child Processes (cap: exec) ----
  proc/spawn)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    rt "$_v1" L || return 1
    llen _ps_an "$_v1"
    if [ "$_ps_an" -eq 0 ]; then rerr "proc/spawn: argv list must not be empty"; return 1; fi
    _ps_ai=0
    while [ "$_ps_ai" -lt "$_ps_an" ]; do
      lget _ps_ae "$_v1" "$_ps_ai"; rt "$_ps_ae" S || return 1
      _ps_ai=$((_ps_ai + 1))
    done
    mkm; _ps_cmd=$RET
    mputs "$_ps_cmd" "op" "spawn"
    mput "$_ps_cmd" "argv" "$_v1"
    _ps_has_se=0
    _ps_itty=0
    _ps_ipc=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" M || return 1
      if mget "$_v2" "cwd"; then
        req_t "proc/spawn cwd" "$RET" "S" || return 1
        vget _ps_cwd "$RET"
        if [ ! -d "$_ps_cwd" ]; then rerr "proc/spawn: invalid cwd '$_ps_cwd'"; return 1; fi
        mputs "$_ps_cmd" "cwd" "$_ps_cwd"
      fi
      if mget "$_v2" "stderr"; then
        req_t "proc/spawn stderr" "$RET" "S" || return 1
        vget _ps_se "$RET"
        if [ "$_ps_se" != "null" ] && [ "$_ps_se" != "merge" ]; then
          rerr "proc/spawn: stderr must be \"null\" or \"merge\""; return 1
        fi
        _ps_has_se=1
        mputs "$_ps_cmd" "stderr" "$_ps_se"
      fi
      if mget "$_v2" "inherit_tty"; then
        req_t "proc/spawn inherit_tty" "$RET" "B" || return 1
        mput "$_ps_cmd" "inherit_tty" "$RET"
        vget _ps_itty "$RET"
      fi
      if mget "$_v2" "ipc"; then
        req_t "proc/spawn ipc" "$RET" "B" || return 1
        mput "$_ps_cmd" "ipc" "$RET"
        vget _ps_ipc "$RET"
      fi
      if [ "$_ps_itty" -eq 1 ] && [ "$_ps_has_se" -eq 1 ]; then
        rerr "proc/spawn: inherit_tty and stderr are mutually exclusive"; return 1
      fi
      if mget "$_v2" "env"; then
        req_t "proc/spawn env" "$RET" "M" || return 1
        _ps_em=$RET; mkm; _ps_es=$RET
        eval "_ps_en=\$VM_$_ps_em"; _ps_ei=0
        while [ "$_ps_ei" -lt "$_ps_en" ]; do
          eval "_ps_ek=\$VMK_${_ps_em}_${_ps_ei}; _ps_ev=\$VMV_${_ps_em}_${_ps_ei}"
          if ! is_valid_env_name_sh "$_ps_ek"; then rerr "proc/spawn: invalid env var name '$_ps_ek'"; return 1; fi
          vtype _ps_evt "$_ps_ev"
          if [ "$_ps_evt" = "N" ]; then
            mput "$_ps_es" "$_ps_ek" "$V_NIL"
          else
            v2s "$_ps_ev" 0 || return 1
            mputs "$_ps_es" "$_ps_ek" "$RET"
          fi
          _ps_ei=$((_ps_ei + 1))
        done
        mput "$_ps_cmd" "env" "$_ps_es"
      fi
    fi
    proc_sup_ensure_sh || return 1
    val_to_json "$_ps_cmd" || return 1
    if [ "$_ps_itty" -eq 1 ]; then
      proc_sup_spawn_tty_rpc_sh "$RET" || return 1
    else
      proc_sup_rpc_sh "$RET" || return 1
    fi
    _ps_res=$RET
    mget "$_ps_res" "ok"
    if ! is_truthy "$RET"; then
      _ps_em="spawn failed"
      if mget "$_ps_res" "err"; then vget _ps_em "$RET"; fi
      rerr "$_ps_em"; return 1
    fi
    mkm; _ps_hm=$RET
    mget "$_ps_res" "id"; mput "$_ps_hm" "id" "$RET"
    mget "$_ps_res" "pid"; mput "$_ps_hm" "pid" "$RET"
    if [ "$_ps_ipc" -eq 1 ]; then
      mkl; _ps_fds=$RET
      lpushi "$_ps_fds" 3
      lpushi "$_ps_fds" 4
      mput "$_ps_hm" "ipc_fds" "$_ps_fds"
    fi
    RET=$_ps_hm; return 0
    ;;

  proc/write)
    ac 2 3 || return 1
    req_cap "exec" || return 1
    get_v12
    async_parse_handle_sh "proc/write" "$_v1" || return 1
    _pw_id=$RET
    rt "$_v2" S || return 1
    vget _pw_data "$_v2"
    _pw_to=0
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2
      rt "$_v3" I || return 1
      vget _pw_to "$_v3"
      if [ "$_pw_to" -lt 1 ] || [ "$_pw_to" -gt 300000 ]; then
        rerr "proc/write: timeout_ms must be 1..300000"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/write: invalid or closed handle"; return 1
    fi
    _pw_hdr=$_pw_id
    [ "$_pw_to" -gt 0 ] && _pw_hdr="${_pw_id}:${_pw_to}"
    _pw_raw=$(printf 'WRAW:%s\n%s' "$_pw_hdr" "$_pw_data" | python3 -I -W ignore -c '
import socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    s.connect(sys.argv[1])
    s.sendall(sys.stdin.buffer.read())
    s.shutdown(socket.SHUT_WR)
    chunks = []
    while True:
        d = s.recv(65536)
        if not d: break
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
finally:
    s.close()
' "$PROC_SUP_SOCK" 2>/dev/null && printf x) || { rerr "proc/write: supervisor communication failed"; return 1; }
    _pw_raw=${_pw_raw%x}
    if [ -z "$_pw_raw" ] || ! json_parse_str "$_pw_raw"; then
      rerr "proc/write: invalid supervisor response"; return 1
    fi
    _pw_res=$RET
    mget "$_pw_res" "ok"
    if ! is_truthy "$RET"; then
      _pw_em="write failed"; if mget "$_pw_res" "err"; then vget _pw_em "$RET"; fi
      rerr "$_pw_em"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  proc/close-stdin)
    ac 1 1 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/close-stdin" "$_v1" || return 1
    _pc_id=$RET
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/close-stdin: invalid or closed handle"; return 1
    fi
    proc_sup_rpc_sh "{\"op\":\"close_stdin\",\"id\":${_pc_id}}" || return 1
    _pc_res=$RET
    mget "$_pc_res" "ok"
    if ! is_truthy "$RET"; then
      _pc_em="close-stdin failed"; if mget "$_pc_res" "err"; then vget _pc_em "$RET"; fi
      rerr "$_pc_em"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  proc/read-line)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/read-line" "$_v1" || return 1
    _prl_id=$RET
    _prl_to=5000
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _prl_to "$_v2"
      if [ "$_prl_to" -lt 1 ] || [ "$_prl_to" -gt 300000 ]; then
        rerr "proc/read-line: timeout_ms must be 1..300000"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/read-line: invalid or closed handle"; return 1
    fi
    if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
      async_now_ms_sh
      _prl_dl=0; [ "$RET" -gt 0 ] && _prl_dl=$((RET + _prl_to))
      push_sp
      eval "F${SP}_rid=\$_prl_id; F${SP}_rto=\$_prl_to; F${SP}_rrem=\$_prl_to; F${SP}_rdl=\$_prl_dl; F${SP}_riter=0; F${SP}_re=\$_benv"
      _prl_raw=""
      while :; do
        eval "_cr_id=\$F${SP}_rid; _cr_to=\$F${SP}_rto; _cr_rem=\$F${SP}_rrem; _cr_dl=\$F${SP}_rdl; _cr_iter=\$F${SP}_riter; _cr_e=\$F${SP}_re"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
          eval "_cr_id=\$F${SP}_rid; _cr_to=\$F${SP}_rto; _cr_rem=\$F${SP}_rrem; _cr_dl=\$F${SP}_rdl; _cr_iter=1; _cr_e=\$F${SP}_re"
        fi
        if [ "$_cr_iter" -gt 0 ] && [ "$_cr_dl" -gt 0 ]; then
          async_now_ms_sh
          _cr_rem=$((_cr_dl - RET))
          eval "F${SP}_rrem=\$_cr_rem"
          if [ "$_cr_rem" -le 0 ]; then
            _prl_raw="ERR${NL}proc/read-line: timeout"
            break
          fi
        fi
        eval "F${SP}_riter=1"
        if [ "$_cr_to" -le 150 ]; then
          _cr_sl=25
        else
          _cr_sl=150
        fi
        if [ "$_cr_rem" -lt "$_cr_sl" ]; then _cr_sl=$_cr_rem; fi
        if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
          pop_sp; rerr "proc/read-line: invalid or closed handle"; return 1
        fi
        if ! proc_sup_raw_rpc_sh "{\"op\":\"read_line\",\"id\":${_cr_id},\"timeout_ms\":${_cr_sl}}"; then
          if [ "${SIG_ANY:-0}" -ne 0 ]; then
            dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
            continue
          fi
          pop_sp; rerr "proc/read-line: supervisor communication failed"; return 1
        fi
        _prl_raw=$_PR_RAW
        if [ "$_prl_raw" = "ERR${NL}proc/read-line: timeout" ]; then
          if [ "$_cr_dl" -le 0 ]; then
            _cr_rem=$((_cr_rem - _cr_sl))
            eval "F${SP}_rrem=\$_cr_rem"
            if [ "${SIG_ANY:-0}" -ne 0 ]; then
              dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
              eval "_cr_rem=\$F${SP}_rrem"
            fi
            if [ "$_cr_rem" -le 0 ]; then
              _prl_raw="ERR${NL}proc/read-line: timeout"
              break
            fi
          fi
          continue
        fi
        break
      done
      eval "F${SP}_rraw=\$_prl_raw; _cr_e=\$F${SP}_re"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
        eval "_prl_raw=\$F${SP}_rraw"
      fi
      pop_sp
    else
      if ! proc_sup_raw_rpc_sh "{\"op\":\"read_line\",\"id\":${_prl_id},\"timeout_ms\":${_prl_to}}"; then
        rerr "proc/read-line: supervisor communication failed"; return 1
      fi
      _prl_raw=$_PR_RAW
    fi
    case $_prl_raw in
    "OK${NL}"*)
      mks "${_prl_raw#"OK${NL}"}"; return 0
      ;;
    "EOF${NL}"|"EOF")
      RET=$V_NIL; return 0
      ;;
    "ERR${NL}"*)
      rerr "${_prl_raw#"ERR${NL}"}"; return 1
      ;;
    *)
      if [ -n "$_prl_raw" ] && json_parse_str "$_prl_raw"; then
        _prl_res=$RET
        if mget "$_prl_res" "err"; then vget _prl_em "$RET"; rerr "$_prl_em"; return 1; fi
      fi
      rerr "proc/read-line: invalid or closed handle"; return 1
      ;;
    esac
    ;;

  proc/ipc-write)
    ac 2 3 || return 1
    req_cap "exec" || return 1
    get_v12
    async_parse_handle_sh "proc/ipc-write" "$_v1" || return 1
    _piw_id=$RET
    rt "$_v2" S || return 1
    vget _piw_data "$_v2"
    _piw_to=0
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2
      rt "$_v3" I || return 1
      vget _piw_to "$_v3"
      if [ "$_piw_to" -lt 1 ] || [ "$_piw_to" -gt 300000 ]; then
        rerr "proc/ipc-write: timeout_ms must be 1..300000"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/ipc-write: invalid or closed handle"; return 1
    fi
    _piw_hdr=$_piw_id
    [ "$_piw_to" -gt 0 ] && _piw_hdr="${_piw_id}:${_piw_to}"
    _piw_raw=$(printf 'WIPC:%s\n%s' "$_piw_hdr" "$_piw_data" | python3 -I -W ignore -c '
import socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    s.connect(sys.argv[1])
    s.sendall(sys.stdin.buffer.read())
    s.shutdown(socket.SHUT_WR)
    chunks = []
    while True:
        d = s.recv(65536)
        if not d: break
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
finally:
    s.close()
' "$PROC_SUP_SOCK" 2>/dev/null && printf x) || { rerr "proc/ipc-write: supervisor communication failed"; return 1; }
    _piw_raw=${_piw_raw%x}
    if [ -z "$_piw_raw" ] || ! json_parse_str "$_piw_raw"; then
      rerr "proc/ipc-write: invalid supervisor response"; return 1
    fi
    _piw_res=$RET
    mget "$_piw_res" "ok"
    if ! is_truthy "$RET"; then
      _piw_em="write failed"; if mget "$_piw_res" "err"; then vget _piw_em "$RET"; fi
      rerr "$_piw_em"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  proc/ipc-close)
    ac 1 1 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/ipc-close" "$_v1" || return 1
    _pic_id=$RET
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/ipc-close: invalid or closed handle"; return 1
    fi
    proc_sup_rpc_sh "{\"op\":\"ipc_close\",\"id\":${_pic_id}}" || return 1
    _pic_res=$RET
    mget "$_pic_res" "ok"
    if ! is_truthy "$RET"; then
      _pic_em="ipc-close failed"; if mget "$_pic_res" "err"; then vget _pic_em "$RET"; fi
      rerr "$_pic_em"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  proc/ipc-read-line)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/ipc-read-line" "$_v1" || return 1
    _pirl_id=$RET
    _pirl_to=5000
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _pirl_to "$_v2"
      if [ "$_pirl_to" -lt 0 ] || [ "$_pirl_to" -gt 300000 ]; then
        rerr "proc/ipc-read-line: timeout_ms must be 0..300000"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/ipc-read-line: invalid or closed handle"; return 1
    fi
    if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
      _pirl_dl=0
      if [ "$_pirl_to" -gt 0 ]; then
        async_now_ms_sh
        [ "$RET" -gt 0 ] && _pirl_dl=$((RET + _pirl_to))
      fi
      push_sp
      eval "F${SP}_rid=\$_pirl_id; F${SP}_rto=\$_pirl_to; F${SP}_rrem=\$_pirl_to; F${SP}_rdl=\$_pirl_dl; F${SP}_riter=0; F${SP}_re=\$_benv"
      _pirl_raw=""
      while :; do
        eval "_cr_id=\$F${SP}_rid; _cr_to=\$F${SP}_rto; _cr_rem=\$F${SP}_rrem; _cr_dl=\$F${SP}_rdl; _cr_iter=\$F${SP}_riter; _cr_e=\$F${SP}_re"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
          eval "_cr_id=\$F${SP}_rid; _cr_to=\$F${SP}_rto; _cr_rem=\$F${SP}_rrem; _cr_dl=\$F${SP}_rdl; _cr_iter=1; _cr_e=\$F${SP}_re"
        fi
        if [ "$_cr_to" -gt 0 ] && [ "$_cr_iter" -gt 0 ] && [ "$_cr_dl" -gt 0 ]; then
          async_now_ms_sh
          _cr_rem=$((_cr_dl - RET))
          eval "F${SP}_rrem=\$_cr_rem"
          if [ "$_cr_rem" -le 0 ]; then
            _pirl_raw="ERR${NL}proc/ipc-read-line: timeout"
            break
          fi
        fi
        eval "F${SP}_riter=1"
        if [ "$_cr_to" -gt 0 ] && [ "$_cr_to" -le 150 ]; then
          _cr_sl=25
        else
          _cr_sl=150
        fi
        if [ "$_cr_to" -gt 0 ] && [ "$_cr_rem" -lt "$_cr_sl" ]; then _cr_sl=$_cr_rem; fi
        if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
          pop_sp; rerr "proc/ipc-read-line: invalid or closed handle"; return 1
        fi
        if ! proc_sup_raw_rpc_sh "{\"op\":\"ipc_read_line\",\"id\":${_cr_id},\"timeout_ms\":${_cr_sl}}"; then
          if [ "${SIG_ANY:-0}" -ne 0 ]; then
            dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
            continue
          fi
          pop_sp; rerr "proc/ipc-read-line: supervisor communication failed"; return 1
        fi
        _pirl_raw=$_PR_RAW
        if [ "$_pirl_raw" = "ERR${NL}proc/ipc-read-line: timeout" ]; then
          if [ "$_cr_to" -eq 0 ]; then
            continue
          fi
          if [ "$_cr_dl" -le 0 ]; then
            _cr_rem=$((_cr_rem - _cr_sl))
            eval "F${SP}_rrem=\$_cr_rem"
            if [ "${SIG_ANY:-0}" -ne 0 ]; then
              dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
              eval "_cr_rem=\$F${SP}_rrem"
            fi
            if [ "$_cr_rem" -le 0 ]; then
              _pirl_raw="ERR${NL}proc/ipc-read-line: timeout"
              break
            fi
          fi
          continue
        fi
        break
      done
      eval "F${SP}_rraw=\$_pirl_raw; _cr_e=\$F${SP}_re"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        dispatch_pending_signals_sh "$_cr_e" || { pop_sp; return 1; }
        eval "_pirl_raw=\$F${SP}_rraw"
      fi
      pop_sp
    else
      if ! proc_sup_raw_rpc_sh "{\"op\":\"ipc_read_line\",\"id\":${_pirl_id},\"timeout_ms\":${_pirl_to}}"; then
        rerr "proc/ipc-read-line: supervisor communication failed"; return 1
      fi
      _pirl_raw=$_PR_RAW
    fi
    case $_pirl_raw in
    "OK${NL}"*)
      mks "${_pirl_raw#"OK${NL}"}"; return 0
      ;;
    "EOF${NL}"|"EOF")
      RET=$V_NIL; return 0
      ;;
    "ERR${NL}"*)
      rerr "${_pirl_raw#"ERR${NL}"}"; return 1
      ;;
    *)
      if [ -n "$_pirl_raw" ] && json_parse_str "$_pirl_raw"; then
        _pirl_res=$RET
        if mget "$_pirl_res" "err"; then vget _pirl_em "$RET"; rerr "$_pirl_em"; return 1; fi
      fi
      rerr "proc/ipc-read-line: invalid or closed handle"; return 1
      ;;
    esac
    ;;

  # ---- Child Capability IPC Pipe (cap: core) ----
  ipc/available?)
    ac 0 0 || return 1
    if [ "${IPC_AVAIL:-0}" -eq 1 ] && [ "${IPC_RFD:- -1}" -ge 3 ] 2>/dev/null && [ "${IPC_WFD:- -1}" -ge 3 ] 2>/dev/null; then
      RET=$V_TRUE
    else
      RET=$V_FALSE
    fi
    return 0
    ;;

  ipc/close)
    ac 0 0 || return 1
    if [ "${IPC_RFD:- -1}" -ge 3 ] 2>/dev/null; then
      ipc_close_fd_sh "$IPC_RFD"
      IPC_RFD=-1
    fi
    if [ "${IPC_WFD:- -1}" -ge 3 ] 2>/dev/null; then
      ipc_close_fd_sh "$IPC_WFD"
      IPC_WFD=-1
    fi
    IPC_AVAIL=0
    IPC_EOF=0
    IPC_DISCARD=0
    IPC_PARTIAL=""
    IPC_PARTIAL_RAW=0
    IPC_RBUF=""
    IPC_RBUF_HEX=""
    RET=$V_TRUE
    return 0
    ;;

  ipc/write)
    ac 1 2 || return 1
    get_v1
    rt "$_v1" S || return 1
    vget _iw_data "$_v1"
    _iw_to=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1
      rt "$_v2" I || return 1
      vget _iw_to "$_v2"
      if [ "$_iw_to" -lt 1 ] || [ "$_iw_to" -gt 300000 ]; then
        rerr "ipc/write: timeout_ms must be 1..300000"; return 1
      fi
    fi
    if [ "${IPC_AVAIL:-0}" -ne 1 ] || [ "${IPC_WFD:- -1}" -lt 3 ] 2>/dev/null; then
      rerr "ipc/write: IPC channel is not available"; return 1
    fi
    if command -v python3 >/dev/null 2>&1; then
      _iw_rc=0
      _iw_out=$(printf '%s' "$_iw_data" | python3 -I -W ignore -c '
import os, select, signal, sys, time
signal.signal(signal.SIGPIPE, signal.SIG_IGN)
wfd = int(sys.argv[1])
to_ms = int(sys.argv[2])
data = sys.stdin.buffer.read()
if not data:
    sys.exit(0)
was_blk = None
if to_ms > 0:
    was_blk = os.get_blocking(wfd)
    os.set_blocking(wfd, False)
dl = (time.monotonic() + to_ms / 1000.0) if to_ms > 0 else None
off = 0
need_poll = (dl is not None)
try:
    while off < len(data):
        if need_poll:
            if dl is not None:
                rem = dl - time.monotonic()
                if rem <= 0:
                    sys.stdout.write(f"TIMEDOUT:{to_ms}")
                    sys.exit(2)
                _, wdy, _ = select.select([], [wfd], [], rem)
                if not wdy:
                    sys.stdout.write(f"TIMEDOUT:{to_ms}")
                    sys.exit(2)
            else:
                select.select([], [wfd], [], None)
                need_poll = False
        try:
            w = os.write(wfd, data[off:])
        except BlockingIOError:
            need_poll = True
            continue
        except InterruptedError:
            continue
        if w <= 0:
            sys.stdout.write("ERR")
            sys.exit(1)
        off += w
except OSError:
    sys.stdout.write("ERR")
    sys.exit(1)
finally:
    if was_blk is not None:
        try: os.set_blocking(wfd, was_blk)
        except OSError: pass
' "$IPC_WFD" "$_iw_to" 2>/dev/null) || _iw_rc=$?
      if [ "$_iw_rc" -eq 2 ]; then
        rerr "ipc/write: timed out after ${_iw_to}ms"; return 1
      elif [ "$_iw_rc" -ne 0 ]; then
        rerr "ipc/write: write failed"; return 1
      fi
      RET=$V_TRUE; return 0
    fi
    # Pure-sh fallback without python3: subshell with SIGPIPE ignored
    _iw_rc=0
    case $IPC_WFD in
    3) ( trap '' PIPE; printf '%s' "$_iw_data" >&3 ) 2>/dev/null || _iw_rc=$? ;;
    4) ( trap '' PIPE; printf '%s' "$_iw_data" >&4 ) 2>/dev/null || _iw_rc=$? ;;
    5) ( trap '' PIPE; printf '%s' "$_iw_data" >&5 ) 2>/dev/null || _iw_rc=$? ;;
    6) ( trap '' PIPE; printf '%s' "$_iw_data" >&6 ) 2>/dev/null || _iw_rc=$? ;;
    7) ( trap '' PIPE; printf '%s' "$_iw_data" >&7 ) 2>/dev/null || _iw_rc=$? ;;
    8) ( trap '' PIPE; printf '%s' "$_iw_data" >&8 ) 2>/dev/null || _iw_rc=$? ;;
    9) ( trap '' PIPE; printf '%s' "$_iw_data" >&9 ) 2>/dev/null || _iw_rc=$? ;;
    *) _iw_rc=1 ;;
    esac
    if [ "$_iw_rc" -ne 0 ]; then
      rerr "ipc/write: write failed"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  ipc/read-line)
    ac 0 1 || return 1
    _irl_to=5000
    if [ "$_ac" -eq 1 ]; then
      get_v1; rt "$_v1" I || return 1; vget _irl_to "$_v1"
      if [ "$_irl_to" -lt 0 ] || [ "$_irl_to" -gt 300000 ]; then
        rerr "ipc/read-line: timeout_ms must be 0..300000"; return 1
      fi
    fi
    if [ "${SIG_ANY:-0}" -ne 0 ]; then
      dispatch_pending_signals_sh "$_benv" || return 1
    fi
    if [ "${IPC_AVAIL:-0}" -ne 1 ] || [ "${IPC_RFD:- -1}" -lt 3 ] 2>/dev/null; then
      rerr "ipc/read-line: IPC channel is not available"; return 1
    fi
    if command -v python3 >/dev/null 2>&1; then
      # Fast path: drain buffered pipelined lines in pure shell (0 forks)
      if [ "${IPC_DISCARD:-0}" -eq 0 ] && [ -z "${IPC_RBUF_HEX:-}" ]; then
        case $IPC_RBUF in
        *"$NL"*)
          _irl_hd=${IPC_RBUF%%"$NL"*}
          IPC_RBUF=${IPC_RBUF#*"$NL"}
          _irl_rtot=$((IPC_PARTIAL_RAW + ${#_irl_hd}))
          if [ "$_irl_rtot" -gt 4194304 ]; then
            IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
            rerr "ipc/read-line: line exceeded 4 MiB limit"; return 1
          fi
          _irl_val="${IPC_PARTIAL}${_irl_hd}"
          IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
          case $_irl_val in *"$CR") _irl_val=${_irl_val%"$CR"} ;; esac
          mks "$_irl_val"; return 0
          ;;
        esac
        if [ "${IPC_EOF:-0}" -eq 1 ]; then
          if [ -n "$IPC_RBUF" ] || [ -n "$IPC_PARTIAL" ] || [ "${IPC_PARTIAL_RAW:-0}" -gt 0 ]; then
            _irl_rtot=$((IPC_PARTIAL_RAW + ${#IPC_RBUF}))
            if [ "$_irl_rtot" -gt 4194304 ]; then
              IPC_PARTIAL=""; IPC_PARTIAL_RAW=0; IPC_RBUF=""
              rerr "ipc/read-line: line exceeded 4 MiB limit"; return 1
            fi
            _irl_val="${IPC_PARTIAL}${IPC_RBUF}"
            IPC_PARTIAL=""; IPC_PARTIAL_RAW=0; IPC_RBUF=""
            case $_irl_val in *"$CR") _irl_val=${_irl_val%"$CR"} ;; esac
            mks "$_irl_val"; return 0
          fi
          RET=$V_NIL; return 0
        fi
      fi
      _irl_dl=0
      if [ "${SIG_HAS_TRAP:-0}" -ne 0 ] && [ "$_irl_to" -gt 0 ]; then
        async_now_ms_sh
        [ "$RET" -gt 0 ] && _irl_dl=$((RET + _irl_to))
      fi
      push_sp
      eval "F${SP}_ito=\$_irl_to; F${SP}_irem=\$_irl_to; F${SP}_idl=\$_irl_dl; F${SP}_iiter=0; F${SP}_ie=\$_benv"
      _irl_res_kind=""
      _irl_res_val=""
      while :; do
        eval "_ci_to=\$F${SP}_ito; _ci_rem=\$F${SP}_irem; _ci_dl=\$F${SP}_idl; _ci_iter=\$F${SP}_iiter; _ci_e=\$F${SP}_ie"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          dispatch_pending_signals_sh "$_ci_e" || { pop_sp; return 1; }
          if [ "${IPC_AVAIL:-0}" -ne 1 ] || [ "${IPC_RFD:- -1}" -lt 3 ] 2>/dev/null; then
            pop_sp; rerr "ipc/read-line: IPC channel is not available"; return 1
          fi
          eval "_ci_to=\$F${SP}_ito; _ci_rem=\$F${SP}_irem; _ci_dl=\$F${SP}_idl; _ci_iter=1; _ci_e=\$F${SP}_ie"
        fi
        # Re-check fast path in case previous loop or signal populated IPC_RBUF
        if [ "${IPC_DISCARD:-0}" -eq 0 ] && [ -z "${IPC_RBUF_HEX:-}" ]; then
          case $IPC_RBUF in
          *"$NL"*)
            _irl_hd=${IPC_RBUF%%"$NL"*}
            IPC_RBUF=${IPC_RBUF#*"$NL"}
            _irl_rtot=$((IPC_PARTIAL_RAW + ${#_irl_hd}))
            if [ "$_irl_rtot" -gt 4194304 ]; then
              IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
              _irl_res_kind="LIMIT"; break
            fi
            _irl_res_kind="OK"
            _irl_res_val="${IPC_PARTIAL}${_irl_hd}"
            IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
            break
            ;;
          esac
          if [ -n "$IPC_RBUF" ]; then
            IPC_PARTIAL="${IPC_PARTIAL}${IPC_RBUF}"
            IPC_PARTIAL_RAW=$((IPC_PARTIAL_RAW + ${#IPC_RBUF}))
            IPC_RBUF=""
            if [ "$IPC_PARTIAL_RAW" -gt 4194304 ]; then
              IPC_PARTIAL=""; IPC_PARTIAL_RAW=0; IPC_DISCARD=1
              _irl_res_kind="LIMIT"; break
            fi
          fi
        elif [ "${IPC_DISCARD:-0}" -eq 1 ] && [ -z "${IPC_RBUF_HEX:-}" ] && [ -n "$IPC_RBUF" ]; then
          case $IPC_RBUF in
          *"$NL"*)
            IPC_RBUF=${IPC_RBUF#*"$NL"}
            IPC_DISCARD=0
            continue
            ;;
          *)
            IPC_RBUF=""
            ;;
          esac
        fi
        _ci_call_to=$_ci_to
        if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
          if [ "$_ci_to" -gt 0 ] && [ "$_ci_iter" -gt 0 ] && [ "$_ci_dl" -gt 0 ]; then
            async_now_ms_sh
            _ci_rem=$((_ci_dl - RET))
            eval "F${SP}_irem=\$_ci_rem"
            if [ "$_ci_rem" -le 0 ]; then
              _irl_res_kind="TIMEOUT"
              break
            fi
          fi
          eval "F${SP}_iiter=1"
          if [ "$_ci_to" -gt 0 ] && [ "$_ci_to" -le 150 ]; then
            _ci_call_to=25
          else
            _ci_call_to=150
          fi
          if [ "$_ci_to" -gt 0 ] && [ "$_ci_rem" -lt "$_ci_call_to" ]; then _ci_call_to=$_ci_rem; fi
        fi
        _irl_raw=$(printf '%s' "$IPC_RBUF_HEX" | python3 -I -W ignore -c '
import os, select, signal, sys, time
rfd = int(sys.argv[1])
to_ms = int(sys.argv[2])
raw_so_far = int(sys.argv[3])
discard = int(sys.argv[4]) == 1
eof = int(sys.argv[5]) == 1
init_hex = sys.stdin.read().strip()
buf = bytearray(bytes.fromhex(init_hex)) if init_hex else bytearray()
dl = (time.monotonic() + to_ms / 1000.0) if to_ms > 0 else None

class _SigInterrupt(Exception):
    pass

def _on_sig(_s, _f):
    raise _SigInterrupt()

for _sn in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGUSR1, signal.SIGUSR2):
    try:
        if signal.getsignal(_sn) != signal.SIG_IGN:
            signal.signal(_sn, _on_sig)
    except (OSError, ValueError):
        pass

def emit(kind, payload, raw_added, disc, eof_f, rem_b):
    if not rem_b:
        rk = "N"; rem_out = b""
    elif b"\x00" in rem_b:
        rk = "H"; rem_out = rem_b.hex().encode("ascii")
    else:
        rk = "P"; rem_out = rem_b
    hdr = f"{kind}:{raw_added}:{1 if disc else 0}:{1 if eof_f else 0}:{rk}\n".encode("ascii")
    sys.stdout.buffer.write(hdr + payload + b"\n" + rem_out)
    sys.stdout.buffer.flush()
    sys.exit(0)

try:
    while True:
        if discard:
            if buf:
                nl = buf.find(b"\n")
                if nl >= 0:
                    del buf[:nl + 1]
                    discard = False
                    raw_so_far = 0
                    continue
                buf.clear()
            if eof:
                discard = False
                emit("EOF", b"", 0, False, True, b"")
        else:
            nl = buf.find(b"\n")
            if nl >= 0:
                rem_b = bytes(buf[nl + 1:])
                if raw_so_far + nl > 4194304:
                    emit("LIMIT", b"", 0, False, eof, rem_b)
                line = bytes(buf[:nl])
                if b"\x00" in line:
                    line = line.replace(b"\x00", b"")
                emit("OK", line, nl, False, eof, rem_b)
            if raw_so_far + len(buf) > 4194304:
                buf.clear()
                emit("LIMIT", b"", 0, True, eof, b"")
            if eof:
                if len(buf) > 0 or raw_so_far > 0:
                    line = bytes(buf)
                    if b"\x00" in line:
                        line = line.replace(b"\x00", b"")
                    emit("EOFDATA", line, len(buf), False, True, b"")
                emit("EOF", b"", 0, False, True, b"")
        if dl is not None:
            rem_t = dl - time.monotonic()
            if rem_t <= 0:
                if discard:
                    emit("TIMEOUT", b"", 0, True, eof, b"")
                part = bytes(buf).replace(b"\x00", b"") if b"\x00" in buf else bytes(buf)
                emit("TIMEOUT", part, len(buf), False, eof, b"")
            rdy, _, _ = select.select([rfd], [], [], rem_t)
        else:
            rdy, _, _ = select.select([rfd], [], [], None)
        if not rdy:
            if discard:
                emit("TIMEOUT", b"", 0, True, eof, b"")
            part = bytes(buf).replace(b"\x00", b"") if b"\x00" in buf else bytes(buf)
            emit("TIMEOUT", part, len(buf), False, eof, b"")
        try:
            chunk = os.read(rfd, 8192)
        except BlockingIOError:
            continue
        except InterruptedError:
            continue
        except OSError:
            chunk = b""
        if not chunk:
            eof = True
        elif discard:
            nl = chunk.find(b"\n")
            if nl >= 0:
                discard = False
                raw_so_far = 0
                buf.extend(chunk[nl + 1:])
        else:
            buf.extend(chunk)
except (KeyboardInterrupt, _SigInterrupt):
    if discard:
        nl = buf.find(b"\n")
        if nl >= 0:
            del buf[:nl + 1]
            discard = False
            emit("TIMEOUT", b"", 0, False, eof, bytes(buf))
        emit("TIMEOUT", b"", 0, True, eof, b"")
    if b"\n" in buf:
        emit("TIMEOUT", b"", 0, False, eof, bytes(buf))
    part = bytes(buf).replace(b"\x00", b"") if b"\x00" in buf else bytes(buf)
    emit("TIMEOUT", part, len(buf), False, eof, b"")
' "$IPC_RFD" "$_ci_call_to" "${IPC_PARTIAL_RAW:-0}" "${IPC_DISCARD:-0}" "${IPC_EOF:-0}" 2>/dev/null && printf x) || _irl_raw=""
        _irl_raw=${_irl_raw%x}
        _irl_h1=""; _irl_p2=""; _irl_rem=""
        case $_irl_raw in
        *"$NL"*"$NL"*)
          _irl_h1=${_irl_raw%%"$NL"*}; _irl_rest=${_irl_raw#*"$NL"}
          _irl_p2=${_irl_rest%%"$NL"*}; _irl_rem=${_irl_rest#*"$NL"}
          ;;
        esac
        _irl_kind=""; _irl_radd=0; _irl_disc=0; _irl_eof=0; _irl_rk="N"
        case $_irl_h1 in
        *:*:*:*:*)
          _irl_kind=${_irl_h1%%:*}; _irl_t=${_irl_h1#*:}
          _irl_radd=${_irl_t%%:*}; _irl_t=${_irl_t#*:}
          _irl_disc=${_irl_t%%:*}; _irl_t=${_irl_t#*:}
          _irl_eof=${_irl_t%%:*}; _irl_rk=${_irl_t#*:}
          ;;
        esac
        case $_irl_kind in
        OK|EOFDATA|EOF|LIMIT|TIMEOUT)
          IPC_DISCARD=$_irl_disc
          IPC_EOF=$_irl_eof
          if [ "$_irl_rk" = "P" ]; then
            IPC_RBUF=$_irl_rem; IPC_RBUF_HEX=""
          elif [ "$_irl_rk" = "H" ]; then
            IPC_RBUF=""; IPC_RBUF_HEX=$_irl_rem
          else
            IPC_RBUF=""; IPC_RBUF_HEX=""
          fi
          ;;
        esac
        case $_irl_kind in
        OK|EOFDATA)
          _irl_res_kind="OK"
          _irl_res_val="${IPC_PARTIAL}${_irl_p2}"
          IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
          break
          ;;
        EOF)
          if [ -n "$IPC_PARTIAL" ] || [ "${IPC_PARTIAL_RAW:-0}" -gt 0 ]; then
            _irl_res_kind="OK"
            _irl_res_val=$IPC_PARTIAL
            IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
          else
            _irl_res_kind="EOF"
          fi
          break
          ;;
        LIMIT)
          IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
          _irl_res_kind="LIMIT"
          break
          ;;
        TIMEOUT)
          if [ -n "$_irl_p2" ] || [ "$_irl_radd" -gt 0 ]; then
            IPC_PARTIAL="${IPC_PARTIAL}${_irl_p2}"
            IPC_PARTIAL_RAW=$((IPC_PARTIAL_RAW + _irl_radd))
            if [ "$IPC_PARTIAL_RAW" -gt 4194304 ]; then
              IPC_PARTIAL=""; IPC_PARTIAL_RAW=0; IPC_DISCARD=1
              _irl_res_kind="LIMIT"; break
            fi
          fi
          if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
            if [ "$_ci_to" -eq 0 ]; then continue; fi
            if [ "$_ci_dl" -le 0 ]; then
              _ci_rem=$((_ci_rem - _ci_call_to))
              eval "F${SP}_irem=\$_ci_rem"
              if [ "$_ci_rem" -le 0 ]; then _irl_res_kind="TIMEOUT"; break; fi
            fi
            continue
          fi
          _irl_res_kind="TIMEOUT"
          break
          ;;
        *)
          if [ "${SIG_ANY:-0}" -ne 0 ]; then
            dispatch_pending_signals_sh "$_ci_e" || { pop_sp; return 1; }
            if [ "${IPC_AVAIL:-0}" -ne 1 ] || [ "${IPC_RFD:- -1}" -lt 3 ] 2>/dev/null; then
              pop_sp; rerr "ipc/read-line: IPC channel is not available"; return 1
            fi
            continue
          fi
          _irl_res_kind="ERR"
          break
          ;;
        esac
      done
      eval "F${SP}_irk=\$_irl_res_kind; F${SP}_irv=\$_irl_res_val; _ci_e=\$F${SP}_ie"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        dispatch_pending_signals_sh "$_ci_e" || { pop_sp; return 1; }
        eval "_irl_res_kind=\$F${SP}_irk; _irl_res_val=\$F${SP}_irv"
      fi
      pop_sp
      case $_irl_res_kind in
      OK)
        case $_irl_res_val in *"$CR") _irl_res_val=${_irl_res_val%"$CR"} ;; esac
        mks "$_irl_res_val"; return 0
        ;;
      EOF)
        RET=$V_NIL; return 0
        ;;
      LIMIT)
        rerr "ipc/read-line: line exceeded 4 MiB limit"; return 1
        ;;
      TIMEOUT)
        rerr "ipc/read-line: timeout"; return 1
        ;;
      *)
        rerr "ipc/read-line: read failed"; return 1
        ;;
      esac
    fi
    # Pure-sh fallback without python3
    read_line_eintr_sh "$IPC_RFD" "$_benv" || return 1
    _irl_fb=$RET
    if [ "${IPC_AVAIL:-0}" -ne 1 ] || [ "${IPC_RFD:- -1}" -lt 3 ] 2>/dev/null; then
      rerr "ipc/read-line: IPC channel is not available"; return 1
    fi
    if [ "$RL_EOF" -eq 1 ] && [ -z "$_irl_fb" ] && [ -z "$IPC_PARTIAL" ] && [ "${IPC_PARTIAL_RAW:-0}" -eq 0 ]; then
      RET=$V_NIL; return 0
    fi
    _irl_rtot=$((IPC_PARTIAL_RAW + ${#_irl_fb}))
    _irl_fb="${IPC_PARTIAL}${_irl_fb}"
    IPC_PARTIAL=""; IPC_PARTIAL_RAW=0
    if [ "$_irl_rtot" -gt 4194304 ]; then
      rerr "ipc/read-line: line exceeded 4 MiB limit"; return 1
    fi
    case $_irl_fb in *"$CR") _irl_fb=${_irl_fb%"$CR"} ;; esac
    mks "$_irl_fb"; return 0
    ;;

  proc/wait)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/wait" "$_v1" || return 1
    _pwt_id=$RET
    _pwt_to=0
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" I || return 1; vget _pwt_to "$_v2"
      if [ "$_pwt_to" -lt 0 ] || [ "$_pwt_to" -gt 300000 ]; then
        rerr "proc/wait: timeout_ms must be 0..300000"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/wait: invalid or closed handle"; return 1
    fi
    if [ "${SIG_HAS_TRAP:-0}" -ne 0 ]; then
      _pwt_dl=0
      if [ "$_pwt_to" -gt 0 ]; then
        async_now_ms_sh
        [ "$RET" -gt 0 ] && _pwt_dl=$((RET + _pwt_to))
      fi
      push_sp
      eval "F${SP}_wid=\$_pwt_id; F${SP}_wto=\$_pwt_to; F${SP}_wrem=\$_pwt_to; F${SP}_wdl=\$_pwt_dl; F${SP}_witer=0; F${SP}_we=\$_benv"
      _pwt_res=""
      while :; do
        eval "_cw_id=\$F${SP}_wid; _cw_to=\$F${SP}_wto; _cw_rem=\$F${SP}_wrem; _cw_dl=\$F${SP}_wdl; _cw_iter=\$F${SP}_witer; _cw_e=\$F${SP}_we"
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          dispatch_pending_signals_sh "$_cw_e" || { pop_sp; return 1; }
          eval "_cw_id=\$F${SP}_wid; _cw_to=\$F${SP}_wto; _cw_rem=\$F${SP}_wrem; _cw_dl=\$F${SP}_wdl; _cw_iter=1; _cw_e=\$F${SP}_we"
        fi
        if [ "$_cw_to" -gt 0 ] && [ "$_cw_iter" -gt 0 ] && [ "$_cw_dl" -gt 0 ]; then
          async_now_ms_sh
          _cw_rem=$((_cw_dl - RET))
          eval "F${SP}_wrem=\$_cw_rem"
          if [ "$_cw_rem" -le 0 ]; then
            mkm; _pwt_res=$RET
            mputi "$_pwt_res" "code" -1
            mput "$_pwt_res" "timed_out" "$V_TRUE"
            break
          fi
        fi
        eval "F${SP}_witer=1"
        if [ "$_cw_to" -gt 0 ] && [ "$_cw_to" -le 150 ]; then
          _cw_sl=25
        else
          _cw_sl=150
        fi
        if [ "$_cw_to" -gt 0 ] && [ "$_cw_rem" -lt "$_cw_sl" ]; then _cw_sl=$_cw_rem; fi
        if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
          pop_sp; rerr "proc/wait: invalid or closed handle"; return 1
        fi
        if ! proc_sup_raw_rpc_sh "{\"op\":\"wait\",\"id\":${_cw_id},\"timeout_ms\":${_cw_sl}}"; then
          if [ "${SIG_ANY:-0}" -ne 0 ]; then
            dispatch_pending_signals_sh "$_cw_e" || { pop_sp; return 1; }
            continue
          fi
          pop_sp; rerr "proc/spawn: supervisor communication failed"; return 1
        fi
        if [ -z "$_PR_RAW" ] || ! json_parse_str "$_PR_RAW"; then
          pop_sp; rerr "proc/spawn: invalid supervisor response"; return 1
        fi
        _pwt_res=$RET
        mget "$_pwt_res" "ok"
        if ! is_truthy "$RET"; then
          _pwt_em="wait failed"; if mget "$_pwt_res" "err"; then vget _pwt_em "$RET"; fi
          pop_sp; rerr "$_pwt_em"; return 1
        fi
        mget "$_pwt_res" "timed_out"
        if ! is_truthy "$RET"; then
          break
        fi
        if [ "$_cw_to" -gt 0 ] && [ "$_cw_dl" -le 0 ]; then
          _cw_rem=$((_cw_rem - _cw_sl))
          eval "F${SP}_wrem=\$_cw_rem"
          [ "$_cw_rem" -le 0 ] && break
        fi
      done
      eval "F${SP}_wr=\$_pwt_res; _cw_e=\$F${SP}_we"
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        dispatch_pending_signals_sh "$_cw_e" || { pop_sp; return 1; }
        eval "_pwt_res=\$F${SP}_wr"
      fi
      pop_sp
    else
      proc_sup_rpc_sh "{\"op\":\"wait\",\"id\":${_pwt_id},\"timeout_ms\":${_pwt_to}}" || return 1
      _pwt_res=$RET
      mget "$_pwt_res" "ok"
      if ! is_truthy "$RET"; then
        _pwt_em="wait failed"; if mget "$_pwt_res" "err"; then vget _pwt_em "$RET"; fi
        rerr "$_pwt_em"; return 1
      fi
    fi
    mkm; _pwt_m=$RET
    mget "$_pwt_res" "code"; mput "$_pwt_m" "code" "$RET"
    mget "$_pwt_res" "timed_out"; mput "$_pwt_m" "timed_out" "$RET"
    RET=$_pwt_m; return 0
    ;;

  proc/kill)
    ac 1 2 || return 1
    req_cap "exec" || return 1
    get_v1
    async_parse_handle_sh "proc/kill" "$_v1" || return 1
    _pk_id=$RET
    _pk_sig="TERM"
    if [ "$_ac" -eq 2 ]; then
      lget _v2 "$_al" 1; rt "$_v2" S || return 1; vget _pk_sig "$_v2"
      if ! async_validate_sig_name_sh "$_pk_sig"; then
        rerr "proc/kill: unsupported signal '$_pk_sig' (allowed: TERM KILL INT HUP USR1 USR2)"; return 1
      fi
    fi
    if [ -z "$PROC_SUP_SOCK" ] || [ ! -S "$PROC_SUP_SOCK" ]; then
      rerr "proc/kill: invalid or closed handle"; return 1
    fi
    proc_sup_rpc_sh "{\"op\":\"kill\",\"id\":${_pk_id},\"sig\":\"${_pk_sig}\"}" || return 1
    _pk_res=$RET
    mget "$_pk_res" "ok"
    if ! is_truthy "$RET"; then
      _pk_em="kill failed"; if mget "$_pk_res" "err"; then vget _pk_em "$RET"; fi
      rerr "$_pk_em"; return 1
    fi
    RET=$V_TRUE; return 0
    ;;

  # ---- Portable Polling Filesystem Watcher (cap: fs-read, --fs-root jailed) ----
  fs/watch)
    ac 3 3 || return 1
    req_cap "fs-read" || return 1
    get_v12
    lget _v3 "$_al" 2
    rt "$_v1" S || return 1
    rt "$_v2" M || return 1
    req_fn "fs/watch" "$_v3" || return 1
    vget _fw_path "$_v1"
    if [ -z "$_fw_path" ]; then rerr "fs/watch: empty path"; return 1; fi
    req_fsr "$_fw_path" 1 || return 1
    if [ ! -e "$_fw_path" ] && [ ! -L "$_fw_path" ]; then
      rerr "fs/watch: path does not exist: $_fw_path"; return 1
    fi

    _fw_iv=100; _fw_to=5000; _fw_me=0; _fw_rec=0; _fw_onr=0
    if mget "$_v2" "interval_ms"; then
      req_t "fs/watch interval_ms" "$RET" "I" || return 1; vget _fw_iv "$RET"
      if [ "$_fw_iv" -lt 20 ] || [ "$_fw_iv" -gt 60000 ]; then rerr "fs/watch: interval_ms must be 20..60000"; return 1; fi
    fi
    if mget "$_v2" "timeout_ms"; then
      req_t "fs/watch timeout_ms" "$RET" "I" || return 1; vget _fw_to "$RET"
      if [ "$_fw_to" -lt 0 ] || [ "$_fw_to" -gt 3600000 ]; then rerr "fs/watch: timeout_ms must be 0..3600000"; return 1; fi
    fi
    if mget "$_v2" "max_events"; then
      req_t "fs/watch max_events" "$RET" "I" || return 1; vget _fw_me "$RET"
      if [ "$_fw_me" -lt 0 ] || [ "$_fw_me" -gt 1000000 ]; then rerr "fs/watch: max_events must be 0..1000000"; return 1; fi
    fi
    if mget "$_v2" "recursive"; then
      is_truthy "$RET" && _fw_rec=1
    fi
    if mget "$_v2" "on_ready"; then
      _fw_ov=$RET; vtype _fw_ot "$_fw_ov"
      if [ "$_fw_ot" != "N" ]; then
        req_fn "fs/watch" "$_fw_ov" || return 1
        _fw_onr=$_fw_ov
      fi
    fi

    fs_watch_snap_sh "$_fw_path" "$_fw_rec"; _fw_prev=$RET

    push_sp
    eval "F${SP}_wp=\$_fw_path; F${SP}_wr=\$_fw_rec; F${SP}_wi=\$_fw_iv; F${SP}_wt=\$_fw_to; F${SP}_wm=\$_fw_me; F${SP}_wf=\$_v3; F${SP}_we=\$_benv; F${SP}_wprev=\$_fw_prev; F${SP}_wt0=0; F${SP}_wev=0; F${SP}_wpl=0"

    if [ "$_fw_onr" -ne 0 ]; then
      mkl; _fw_ea=$RET
      callv "$_fw_onr" "$_fw_ea" "$_benv"
      pop_stop && return $((ERR != 0))
    fi
    async_now_ms_sh; eval "F${SP}_wt0=\$RET"

    while :; do
      eval "_fw_to=\$F${SP}_wt; _fw_me=\$F${SP}_wm; _fw_ev=\$F${SP}_wev; _fw_iv=\$F${SP}_wi; _fw_t0=\$F${SP}_wt0; _fw_ce=\$F${SP}_we"
      if [ "$_fw_me" -gt 0 ] && [ "$_fw_ev" -ge "$_fw_me" ]; then break; fi
      _fw_slp=$_fw_iv
      if [ "$_fw_to" -gt 0 ]; then
        async_now_ms_sh; _fw_el=$(($RET - _fw_t0))
        if [ "$_fw_el" -ge "$_fw_to" ]; then break; fi
        _fw_rem=$((_fw_to - _fw_el))
        [ "$_fw_rem" -lt "$_fw_slp" ] && _fw_slp=$_fw_rem
      fi
      async_sleep_ms_sh "$_fw_slp" "$_fw_ce" || { pop_sp; return 1; }

      eval "_fw_p=\$F${SP}_wp; _fw_r=\$F${SP}_wr; _fw_prev=\$F${SP}_wprev"
      if [ -n "$SANDBOX_FS_ROOT" ]; then
        req_fsr "$_fw_p" 1 || { pop_sp; return 1; }
      fi
      fs_watch_snap_sh "$_fw_p" "$_fw_r"; _fw_cur=$RET
      eval "F${SP}_wpl=\$((F${SP}_wpl + 1))"

      # Collect union of keys (sorted deterministically)
      mkm; _fw_all=$RET
      eval "_fw_pn=\$VM_$_fw_prev"; _fw_k=0
      while [ "$_fw_k" -lt "$_fw_pn" ]; do
        eval "_fw_kk=\$VMK_${_fw_prev}_${_fw_k}"
        mputs "$_fw_all" "$_fw_kk" "1"
        _fw_k=$((_fw_k + 1))
      done
      eval "_fw_cn=\$VM_$_fw_cur"; _fw_k=0
      while [ "$_fw_k" -lt "$_fw_cn" ]; do
        eval "_fw_kk=\$VMK_${_fw_cur}_${_fw_k}"
        mputs "$_fw_all" "$_fw_kk" "1"
        _fw_k=$((_fw_k + 1))
      done
      mcp_sort_keys_sh "$_fw_all"; _fw_keys=$RET
      eval "F${SP}_wprev=\$_fw_cur; F${SP}_wkeys=\$_fw_keys; F${SP}_wold=\$_fw_prev; F${SP}_wki=0"
      llen _fw_kn "$_fw_keys"
      eval "F${SP}_wkn=\$_fw_kn"

      _fw_stop=0
      while :; do
        eval "_fw_ki=\$F${SP}_wki; _fw_kn=\$F${SP}_wkn"
        [ "$_fw_ki" -ge "$_fw_kn" ] && break
        eval "F${SP}_wki=\$((_fw_ki + 1))"
        eval "_fw_keys=\$F${SP}_wkeys; _fw_old=\$F${SP}_wold; _fw_new=\$F${SP}_wprev"
        lget _fw_kv "$_fw_keys" "$_fw_ki"; vget _fw_kp "$_fw_kv"
        _fw_ho=0; _fw_ov=""
        if mget "$_fw_old" "$_fw_kp"; then _fw_ho=1; vget _fw_ov "$RET"; fi
        _fw_hn=0; _fw_nv=""
        if mget "$_fw_new" "$_fw_kp"; then _fw_hn=1; vget _fw_nv "$RET"; fi
        _fw_kind=""
        if [ "$_fw_ho" -eq 0 ] && [ "$_fw_hn" -eq 1 ]; then _fw_kind="created"
        elif [ "$_fw_ho" -eq 1 ] && [ "$_fw_hn" -eq 0 ]; then _fw_kind="deleted"
        elif [ "$_fw_ov" != "$_fw_nv" ]; then _fw_kind="modified"
        fi
        if [ -n "$_fw_kind" ]; then
          mkm; _fw_evm=$RET
          mputs "$_fw_evm" "kind" "$_fw_kind"
          mputs "$_fw_evm" "path" "$_fw_kp"
          mkl; _fw_eal=$RET; lpush "$_fw_eal" "$_fw_evm"
          eval "_fw_cf=\$F${SP}_wf; _fw_ce=\$F${SP}_we"
          callv "$_fw_cf" "$_fw_eal" "$_fw_ce"
          _fw_hr=$RET
          pop_stop && return $((ERR != 0))
          eval "F${SP}_wev=\$((F${SP}_wev + 1))"
          vtype _fw_hrt "$_fw_hr"
          if [ "$_fw_hrt" = "B" ]; then
            vget _fw_hrb "$_fw_hr"
            if [ "$_fw_hrb" = "0" ]; then _fw_stop=1; break; fi
          fi
          eval "_fw_me=\$F${SP}_wm; _fw_ev=\$F${SP}_wev"
          if [ "$_fw_me" -gt 0 ] && [ "$_fw_ev" -ge "$_fw_me" ]; then _fw_stop=1; break; fi
        fi
      done
      [ "$_fw_stop" -eq 1 ] && break
    done

    eval "_fw_fev=\$F${SP}_wev; _fw_fpl=\$F${SP}_wpl"
    pop_sp
    mkm; _fw_out=$RET
    mputi "$_fw_out" "events" "$_fw_fev"
    mputi "$_fw_out" "polls" "$_fw_fpl"
    RET=$_fw_out; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
