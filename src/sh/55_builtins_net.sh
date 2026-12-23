# @doc-module Raw Sockets, Inbound HTTP Server & MCP Server
# @doc-desc DNS resolution, TCP/AF_UNIX client requests (net), single-threaded HTTP/1.x server with closure handlers (net-listen), and pure-core JSON-RPC 2.0 Model Context Protocol (MCP) stdio server (core).
# @doc-c-peer src/c/29f_builtins_net.c
#
# @doc-group Raw TCP/Unix Sockets & Inbound HTTP Server
# @doc-note Bounded-read (4 MiB) DNS, TCP port probe, TCP and --fs-root-jailed AF_UNIX request/response clients (net), plus a hardened HTTP/1.x server (net-listen) with ephemeral port 0, on_listen hook, 64 KiB header / 4 MiB body caps, and smuggling protection.
# @doc-fns net/dns net/port-open? net/tcp-req net/unix-req http/serve
# @doc-example (net/dns "localhost")
#
# @doc-group Model Context Protocol (MCP) Stdio Server
# @doc-note Pure-core JSON-RPC 2.0 MCP stdio server (works even under --allow "" and PATH="") supporting initialize, tools/list, tools/call, ping, and CLI --mcp <script> mode.
# @doc-fns mcp/serve
# @doc-example (sys/cap? "core")
# ---- Axis 1: Servers, Raw Sockets & Agent Protocols (net, net-listen, mcp) ----

HTTP_SERVE_ACTIVE_SH=0

net_valid_host_sh() {
  # net_valid_host_sh <host> -> return 0 if valid non-empty printable host <= 255 bytes
  _nh=$1
  [ -z "$_nh" ] && return 1
  [ "${#_nh}" -gt 255 ] && return 1
  case $_nh in
  *" "*|*"$TAB"*|*"$NL"*|*"$CR"*|-*) return 1 ;;
  esac
  # Reject any ASCII control char (< 32 or 127)
  _nh_r=$_nh
  while [ -n "$_nh_r" ]; do
    _nh_rest=${_nh_r#?}
    _nh_c=${_nh_r%"$_nh_rest"}
    _nh_o=$(printf '%d' "'$_nh_c")
    if [ "$_nh_o" -lt 32 ] || [ "$_nh_o" -eq 127 ]; then return 1; fi
    _nh_r=$_nh_rest
  done
  return 0
}

net_ascii_lower_sh() {
  _nl_s=$1; _nl_o=""
  while [ -n "$_nl_s" ]; do
    _nl_r=${_nl_s#?}
    _nl_c=${_nl_s%"$_nl_r"}
    case $_nl_c in
    A) _nl_c=a ;; B) _nl_c=b ;; C) _nl_c=c ;; D) _nl_c=d ;; E) _nl_c=e ;;
    F) _nl_c=f ;; G) _nl_c=g ;; H) _nl_c=h ;; I) _nl_c=i ;; J) _nl_c=j ;;
    K) _nl_c=k ;; L) _nl_c=l ;; M) _nl_c=m ;; N) _nl_c=n ;; O) _nl_c=o ;;
    P) _nl_c=p ;; Q) _nl_c=q ;; R) _nl_c=r ;; S) _nl_c=s ;; T) _nl_c=t ;;
    U) _nl_c=u ;; V) _nl_c=v ;; W) _nl_c=w ;; X) _nl_c=x ;; Y) _nl_c=y ;;
    Z) _nl_c=z ;;
    esac
    _nl_o="${_nl_o}${_nl_c}"
    _nl_s=$_nl_r
  done
  RET=$_nl_o
}

net_rm_rf_sh() {
  rm -rf -- "$1" 2>/dev/null || /bin/rm -rf -- "$1" 2>/dev/null || true
}

mcp_emit_json_sh() {
  printf '%s\n' "$1"
}

mcp_emit_err_sh() {
  # mcp_emit_err_sh <id_json> <code_int> <msg_str>
  json_escape_str "$3"; _me_jm=$RET
  printf '{"jsonrpc":"2.0","id":%s,"error":{"code":%s,"message":%s}}\n' "$1" "$2" "$_me_jm"
}

mcp_emit_ok_sh() {
  # mcp_emit_ok_sh <id_json> <result_json>
  printf '{"jsonrpc":"2.0","id":%s,"result":%s}\n' "$1" "$2"
}

mcp_sort_keys_sh() {
  # mcp_sort_keys_sh <map_id> -> RET = list_id of sorted string keys
  _msk_m=$1
  eval "_msk_n=\$VM_$_msk_m"
  _msk_i=0
  while [ "$_msk_i" -lt "$_msk_n" ]; do
    eval "_msk_k_$_msk_i=\$VMK_${_msk_m}_${_msk_i}"
    _msk_i=$((_msk_i + 1))
  done
  # Insertion sort (LC_ALL=C lexicographic via str_lt_sh)
  _msk_i=1
  while [ "$_msk_i" -lt "$_msk_n" ]; do
    eval "_msk_cur=\$_msk_k_$_msk_i"
    _msk_j=$((_msk_i - 1))
    while [ "$_msk_j" -ge 0 ]; do
      eval "_msk_prev=\$_msk_k_$_msk_j"
      str_cmp "$_msk_cur" "$_msk_prev"
      if [ "$RET" -lt 0 ]; then
        eval "_msk_k_$((_msk_j + 1))=\$_msk_prev"
        _msk_j=$((_msk_j - 1))
      else
        break
      fi
    done
    eval "_msk_k_$((_msk_j + 1))=\$_msk_cur"
    _msk_i=$((_msk_i + 1))
  done
  mkl; _msk_out=$RET
  _msk_i=0
  while [ "$_msk_i" -lt "$_msk_n" ]; do
    eval "mks \"\$_msk_k_$_msk_i\""
    lpush "$_msk_out" "$RET"
    _msk_i=$((_msk_i + 1))
  done
  RET=$_msk_out
}

do_mcp_serve_sh() {
  # do_mcp_serve_sh <tools_mid> <opts_mid_or_0> <env_id> -> RET = map {"handled": int}
  _ms_tools=$1; _ms_opts=$2; _ms_env=$3
  req_t "mcp/serve tools" "$_ms_tools" "M" || return 1

  _ms_name="shimu-mcp"; _ms_ver=$SHIMU_VERSION
  if [ "$_ms_opts" -ne 0 ]; then
    req_t "mcp/serve opts" "$_ms_opts" "M" || return 1
    if mget "$_ms_opts" "name"; then
      req_t "mcp/serve name" "$RET" "S" || return 1
      vget _ms_name "$RET"
    fi
    if mget "$_ms_opts" "version"; then
      req_t "mcp/serve version" "$RET" "S" || return 1
      vget _ms_ver "$RET"
    fi
  fi

  # Validate all tool specs upfront
  eval "_ms_tn=\$VM_$_ms_tools"
  _ms_ti=0
  while [ "$_ms_ti" -lt "$_ms_tn" ]; do
    eval "_ms_tk=\$VMK_${_ms_tools}_${_ms_ti}; _ms_tv=\$VMV_${_ms_tools}_${_ms_ti}"
    vtype _ms_tvt "$_ms_tv"
    if [ "$_ms_tvt" != "M" ]; then
      rerr "mcp/serve: tool '$_ms_tk' spec must be a map"; return 1
    fi
    if ! mget "$_ms_tv" "handler"; then
      rerr "mcp/serve: tool '$_ms_tk' missing required 'handler'"; return 1
    fi
    req_fn "mcp/serve" "$RET" || return 1
    if mget "$_ms_tv" "description"; then
      req_t "mcp/serve description" "$RET" "S" || return 1
    fi
    if mget "$_ms_tv" "schema"; then
      req_t "mcp/serve schema" "$RET" "M" || return 1
    fi
    if mget "$_ms_tv" "annotations"; then
      req_t "mcp/serve annotations" "$RET" "M" || return 1
    fi
    _ms_ti=$((_ms_ti + 1))
  done

  # Pre-build sorted tools/list JSON payload
  mcp_sort_keys_sh "$_ms_tools"; _ms_keys=$RET
  llen _ms_kn "$_ms_keys"
  _ms_tlist="["
  _ms_ti=0
  while [ "$_ms_ti" -lt "$_ms_kn" ]; do
    lget _ms_kv "$_ms_keys" "$_ms_ti"; vget _ms_tk "$_ms_kv"
    mget "$_ms_tools" "$_ms_tk"; _ms_spec=$RET
    _ms_desc=""
    if mget "$_ms_spec" "description"; then vget _ms_desc "$RET"; fi
    _ms_schj='{"type":"object","properties":{}}'
    if mget "$_ms_spec" "schema"; then
      val_to_json "$RET" || return 1
      _ms_schj=$RET
    fi
    _ms_ann_frag=""
    if mget "$_ms_spec" "annotations"; then
      val_to_json "$RET" || return 1
      _ms_ann_frag=",\"annotations\":${RET}"
    fi
    json_escape_str "$_ms_tk"; _ms_jk=$RET
    json_escape_str "$_ms_desc"; _ms_jd=$RET
    if [ "$_ms_ti" -gt 0 ]; then _ms_tlist="${_ms_tlist},"; fi
    _ms_tlist="${_ms_tlist}{\"name\":${_ms_jk},\"description\":${_ms_jd},\"inputSchema\":${_ms_schj}${_ms_ann_frag}}"
    _ms_ti=$((_ms_ti + 1))
  done
  _ms_tlist="${_ms_tlist}]"
  json_escape_str "$_ms_name"; _ms_jname=$RET
  json_escape_str "$_ms_ver"; _ms_jver=$RET
  _ms_init_res="{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":${_ms_jname},\"version\":${_ms_jver}}}"
  _ms_list_res="{\"tools\":${_ms_tlist}}"

  push_sp
  eval "F${SP}_mt=\$_ms_tools; F${SP}_me=\$_ms_env; F${SP}_mi=\$_ms_init_res; F${SP}_ml=\$_ms_list_res; F${SP}_mc=0; F${SP}_mpart=\"\""

  # Detect NUL bytes on stdin cleanly when python3 + mkfifo are available (falls back to direct read under PATH="")
  _ms_use_ff=0; _ms_ff=""; _ms_fpid=""; _ms_dir=""
  if command -v python3 >/dev/null 2>&1 && command -v mkfifo >/dev/null 2>&1; then
    if mk_priv_tmpdir_sh "shimu_mcp_"; then
      _ms_dir=$RET
      _ms_ff="${_ms_dir}/in.fifo"
      if mkfifo "$_ms_ff" 2>/dev/null; then
        exec 9<&0
        python3 -I -W ignore -u -c '
import os, sys
os.closerange(3, 4096)
out = open(sys.argv[1], "wb", buffering=0)
try:
    for line in sys.stdin.buffer:
        out.write(line.replace(b"\x00", b"\x01"))
except OSError:
    pass
finally:
    try: out.close()
    except OSError: pass
' "$_ms_ff" <&9 9<&- >/dev/null 2>&1 &
        _ms_fpid=$!
        exec 9<&-
        exec 6< "$_ms_ff"
        rm -rf -- "$_ms_dir" 2>/dev/null || /bin/rm -rf -- "$_ms_dir" 2>/dev/null || true
        _ms_use_ff=1
      else
        rm -rf -- "$_ms_dir" 2>/dev/null || /bin/rm -rf -- "$_ms_dir" 2>/dev/null || true
      fi
    fi
  fi
  eval "F${SP}_mff=\$_ms_use_ff; F${SP}_mpid=\$_ms_fpid"

  while :; do
    eval "_ms_use_ff=\$F${SP}_mff; _ms_ce=\$F${SP}_me"
    if [ "$_ms_use_ff" -eq 1 ]; then _ms_fd=6; else _ms_fd=0; fi
    if ! read_line_eintr_sh "$_ms_fd" "$_ms_ce"; then
      eval "_ms_use_ff=\$F${SP}_mff; _ms_fpid=\$F${SP}_mpid"
      if [ "$_ms_use_ff" -eq 1 ]; then
        exec 6<&-
        [ -n "$_ms_fpid" ] && { kill "$_ms_fpid" 2>/dev/null || true; wait "$_ms_fpid" 2>/dev/null || true; }
      fi
      pop_sp; return 1
    fi
    _ms_line=$RET
    if [ "$RL_EOF" -eq 1 ] && [ -z "$_ms_line" ]; then break; fi
    case $_ms_line in *"$CR") _ms_line=${_ms_line%"$CR"} ;; esac
    _ms_tr=${_ms_line#"${_ms_line%%[!"$WS"]*}"}
    [ -z "$_ms_tr" ] && continue

    ERR=0; ERR_MSG=""; ERR_TRACE_N=0
    if ! json_parse_str "$_ms_line"; then
      ERR=0; ERR_MSG=""; ERR_TRACE_N=0
      mcp_emit_err_sh "null" "-32700" "parse error"
      continue
    fi
    _ms_req=$RET
    vtype _ms_rt "$_ms_req"
    if [ "$_ms_rt" != "M" ]; then
      mcp_emit_err_sh "null" "-32600" "invalid request"
      continue
    fi

    # Extract id (optional; absence = notification)
    _ms_has_id=0; _ms_id_j="null"
    if mget "$_ms_req" "id"; then
      _ms_idv=$RET
      vtype _ms_idt "$_ms_idv"
      case $_ms_idt in
      N|I|S)
        val_to_json "$_ms_idv"; _ms_id_j=$RET
        _ms_has_id=1
        ;;
      *)
        mcp_emit_err_sh "null" "-32600" "invalid request"
        continue
        ;;
      esac
    fi

    # Validate jsonrpc == "2.0" and string method
    _ms_jrpc_ok=0
    if mget "$_ms_req" "jsonrpc"; then
      vtype _ms_jt "$RET"
      if [ "$_ms_jt" = "S" ]; then
        vget _ms_jv "$RET"
        [ "$_ms_jv" = "2.0" ] && _ms_jrpc_ok=1
      fi
    fi
    _ms_meth=""
    _ms_meth_ok=0
    if mget "$_ms_req" "method"; then
      vtype _ms_mth_t "$RET"
      if [ "$_ms_mth_t" = "S" ]; then
        vget _ms_meth "$RET"
        [ -n "$_ms_meth" ] && _ms_meth_ok=1
      fi
    fi
    if [ "$_ms_jrpc_ok" -eq 0 ] || [ "$_ms_meth_ok" -eq 0 ]; then
      if [ "$_ms_has_id" -eq 1 ]; then
        mcp_emit_err_sh "$_ms_id_j" "-32600" "invalid request"
      else
        mcp_emit_err_sh "null" "-32600" "invalid request"
      fi
      continue
    fi

    eval "F${SP}_mc=\$((F${SP}_mc + 1))"

    # Notifications (no id) must never emit responses
    if [ "$_ms_has_id" -eq 0 ]; then
      continue
    fi

    case $_ms_meth in
    initialize)
      eval "mcp_emit_ok_sh \"\$_ms_id_j\" \"\$F${SP}_mi\""
      ;;
    ping)
      mcp_emit_ok_sh "$_ms_id_j" "{}"
      ;;
    tools/list)
      eval "mcp_emit_ok_sh \"\$_ms_id_j\" \"\$F${SP}_ml\""
      ;;
    tools/call)
      if ! mget "$_ms_req" "params"; then
        mcp_emit_err_sh "$_ms_id_j" "-32602" "invalid params"
        continue
      fi
      _ms_prm=$RET
      vtype _ms_pt "$_ms_prm"
      if [ "$_ms_pt" != "M" ]; then
        mcp_emit_err_sh "$_ms_id_j" "-32602" "invalid params"
        continue
      fi
      if ! mget "$_ms_prm" "name"; then
        mcp_emit_err_sh "$_ms_id_j" "-32602" "invalid params"
        continue
      fi
      _ms_nv=$RET; vtype _ms_nt "$_ms_nv"
      if [ "$_ms_nt" != "S" ]; then
        mcp_emit_err_sh "$_ms_id_j" "-32602" "invalid params"
        continue
      fi
      vget _ms_tname "$_ms_nv"
      if mget "$_ms_prm" "arguments"; then
        _ms_args=$RET; vtype _ms_at "$_ms_args"
        if [ "$_ms_at" = "N" ]; then
          mkm; _ms_args=$RET
        elif [ "$_ms_at" != "M" ]; then
          mcp_emit_err_sh "$_ms_id_j" "-32602" "invalid params"
          continue
        fi
      else
        mkm; _ms_args=$RET
      fi
      eval "_ms_ctools=\$F${SP}_mt; _ms_cenv=\$F${SP}_me"
      if ! mget "$_ms_ctools" "$_ms_tname"; then
        mcp_emit_err_sh "$_ms_id_j" "-32602" "unknown tool: $_ms_tname"
        continue
      fi
      _ms_tspec=$RET
      mget "$_ms_tspec" "handler"; _ms_hfn=$RET
      eval "F${SP}_idj=\$_ms_id_j"
      mkl; _ms_cal=$RET
      lpush "$_ms_cal" "$_ms_args"
      ERR=0; ERR_MSG=""; ERR_TRACE_N=0
      callv "$_ms_hfn" "$_ms_cal" "$_ms_cenv"
      _ms_hres=$RET
      eval "_ms_id_j=\$F${SP}_idj"
      if [ "$ERR" -ne 0 ]; then
        _ms_emsg=$ERR_MSG
        ERR=0; ERR_MSG=""; ERR_TRACE_N=0
        json_escape_str "$_ms_emsg"; _ms_je=$RET
        mcp_emit_ok_sh "$_ms_id_j" "{\"content\":[{\"type\":\"text\",\"text\":${_ms_je}}],\"isError\":true}"
      else
        vtype _ms_hrt "$_ms_hres"
        if [ "$_ms_hrt" = "S" ]; then
          vget _ms_htxt "$_ms_hres"
        else
          if ! val_to_json "$_ms_hres"; then
            _ms_emsg=$ERR_MSG
            ERR=0; ERR_MSG=""; ERR_TRACE_N=0
            json_escape_str "$_ms_emsg"; _ms_je=$RET
            mcp_emit_ok_sh "$_ms_id_j" "{\"content\":[{\"type\":\"text\",\"text\":${_ms_je}}],\"isError\":true}"
            continue
          fi
          _ms_htxt=$RET
        fi
        json_escape_str "$_ms_htxt"; _ms_jt=$RET
        mcp_emit_ok_sh "$_ms_id_j" "{\"content\":[{\"type\":\"text\",\"text\":${_ms_jt}}],\"isError\":false}"
      fi
      ;;
    *)
      mcp_emit_err_sh "$_ms_id_j" "-32601" "method not found: $_ms_meth"
      ;;
    esac
  done

  eval "_ms_cnt=\$F${SP}_mc; _ms_use_ff=\$F${SP}_mff; _ms_fpid=\$F${SP}_mpid"
  if [ "$_ms_use_ff" -eq 1 ]; then
    exec 6<&-
    [ -n "$_ms_fpid" ] && wait "$_ms_fpid" 2>/dev/null || true
  fi
  pop_sp
  ERR=0; ERR_MSG=""; ERR_TRACE_N=0
  mkm; _ms_out=$RET
  mputi "$_ms_out" "handled" "$_ms_cnt"
  RET=$_ms_out
  return 0
}

http_serve_build_resp_json_sh() {
  # http_serve_build_resp_json_sh <val_id> -> RET = json line {"status":..,"headers":{..},"body":..,"stop":bool}
  _hr_v=$1
  vtype _hr_t "$_hr_v"
  _hr_st=200; _hr_body=""; _hr_stop="false"; _hr_hjson="{}"
  if [ "$_hr_t" = "S" ]; then
    vget _hr_body "$_hr_v"
  elif [ "$_hr_t" = "M" ]; then
    if mget "$_hr_v" "status"; then
      vtype _hr_stt "$RET"
      if [ "$_hr_stt" != "I" ]; then return 1; fi
      vget _hr_st "$RET"
      if [ "$_hr_st" -lt 100 ] || [ "$_hr_st" -gt 599 ]; then return 1; fi
    fi
    if mget "$_hr_v" "body"; then
      vtype _hr_bt "$RET"
      if [ "$_hr_bt" != "S" ]; then return 1; fi
      vget _hr_body "$RET"
    fi
    if mget "$_hr_v" "stop"; then
      is_truthy "$RET" && _hr_stop="true"
    fi
    if mget "$_hr_v" "headers"; then
      _hr_hm=$RET
      vtype _hr_hmt "$_hr_hm"
      if [ "$_hr_hmt" != "M" ]; then return 1; fi
      _hr_hjson="{"; _hr_hfirst=1
      eval "_hr_hn=\$VM_$_hr_hm"; _hr_hi=0
      while [ "$_hr_hi" -lt "$_hr_hn" ]; do
        eval "_hr_hk=\$VMK_${_hr_hm}_${_hr_hi}; _hr_hv=\$VMV_${_hr_hm}_${_hr_hi}"
        if ! is_http_token_sh "$_hr_hk"; then return 1; fi
        v2s "$_hr_hv" 0 || return 1
        _hr_hvs=$RET
        case $_hr_hvs in *"$NL"*|*"$CR"*) return 1 ;; esac
        net_ascii_lower_sh "$_hr_hk"; _hr_hkl=$RET
        if [ "$_hr_hkl" != "content-length" ] && [ "$_hr_hkl" != "connection" ] && [ "$_hr_hkl" != "transfer-encoding" ]; then
          json_escape_str "$_hr_hk"; _hr_jhk=$RET
          json_escape_str "$_hr_hvs"; _hr_jhv=$RET
          if [ "$_hr_hfirst" -eq 0 ]; then _hr_hjson="${_hr_hjson},"; fi
          _hr_hjson="${_hr_hjson}${_hr_jhk}:${_hr_jhv}"
          _hr_hfirst=0
        fi
        _hr_hi=$((_hr_hi + 1))
      done
      _hr_hjson="${_hr_hjson}}"
    fi
  else
    return 1
  fi
  json_escape_str "$_hr_body"; _hr_jb=$RET
  RET="{\"status\":${_hr_st},\"headers\":${_hr_hjson},\"body\":${_hr_jb},\"stop\":${_hr_stop}}"
  return 0
}

call_builtin_net() {
  # call_builtin_net <name> <args_lid> <env_id>
  _bn=$1
  _al=$2
  _benv=$3
  llen _ac "$_al"

  case $_bn in
  # ---- Pure-Core MCP Stdio Server (cap: core) ----
  mcp/serve)
    ac 1 2 || return 1
    get_v1
    _m_opts=0
    if [ "$_ac" -eq 2 ]; then lget _m_opts "$_al" 1; fi
    do_mcp_serve_sh "$_v1" "$_m_opts" "$_benv"
    return $?
    ;;

  # ---- Outbound Raw Sockets & DNS (cap: net) ----
  net/dns)
    req1_cap_sh "net/dns" "net" "S" || return 1
    vget _nd_h "$_v1"
    if ! net_valid_host_sh "$_nd_h"; then rerr "net/dns: invalid host '$_nd_h'"; return 1; fi
    _nd_out=$(python3 -I -W ignore - "$_nd_h" 2>&1 <<'__SHIMU_PY_DNS__'
import socket, sys
host = sys.argv[1]
try:
    infos = socket.getaddrinfo(host, None, 0, socket.SOCK_STREAM)
except (OSError, UnicodeError) as e:
    sys.stderr.write(str(e)); sys.exit(1)
ips = sorted({info[4][0].split("%", 1)[0] for info in infos if info[4]})
for ip in ips:
    print(ip)
__SHIMU_PY_DNS__
    ); _nd_rc=$?
    if [ "$_nd_rc" -ne 0 ]; then
      rerr "net/dns: failed to resolve '$_nd_h'"
      return 1
    fi
    mkl; _nd_l=$RET
    _nd_rem=$_nd_out
    while [ -n "$_nd_rem" ]; do
      case $_nd_rem in
      *"$NL"*) _nd_ln=${_nd_rem%%"$NL"*}; _nd_rem=${_nd_rem#*"$NL"} ;;
      *)       _nd_ln=$_nd_rem; _nd_rem="" ;;
      esac
      [ -n "$_nd_ln" ] && { mks "$_nd_ln"; lpush "$_nd_l" "$RET"; }
    done
    RET=$_nd_l; return 0
    ;;

  net/port-open?)
    ac 2 3 || return 1
    req_cap "net" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" I || return 1
    vget2 _np_h "$_v1" _np_p "$_v2"
    if ! net_valid_host_sh "$_np_h"; then rerr "net/port-open?: invalid host '$_np_h'"; return 1; fi
    if [ "$_np_p" -lt 1 ] || [ "$_np_p" -gt 65535 ]; then rerr "net/port-open?: port must be 1..65535"; return 1; fi
    _np_to=2000
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; rt "$_v3" I || return 1; vget _np_to "$_v3"
      if [ "$_np_to" -lt 1 ] || [ "$_np_to" -gt 300000 ]; then rerr "net/port-open?: timeout_ms must be 1..300000"; return 1; fi
    fi
    if python3 -I -W ignore - "$_np_h" "$_np_p" "$_np_to" >/dev/null 2>&1 <<'__SHIMU_PY_PORT__'
import socket, sys, time
host, port, to_ms = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
deadline = time.monotonic() + to_ms / 1000.0
try:
    infos = socket.getaddrinfo(host, port, 0, socket.SOCK_STREAM)
except (OSError, UnicodeError):
    sys.exit(1)
for fam, st, pr, _, addr in infos:
    rem = deadline - time.monotonic()
    if rem <= 0:
        break
    s = socket.socket(fam, st, pr)
    try:
        s.settimeout(rem)
        s.connect(addr)
        sys.exit(0)
    except OSError:
        pass
    finally:
        s.close()
sys.exit(1)
__SHIMU_PY_PORT__
    then
      RET=$V_TRUE
    else
      RET=$V_FALSE
    fi
    return 0
    ;;

  net/tcp-req)
    ac 3 4 || return 1
    req_cap "net" || return 1
    get_v12
    lget _v3 "$_al" 2
    rt "$_v1" S || return 1
    rt "$_v2" I || return 1
    rt "$_v3" S || return 1
    vget2 _nt_h "$_v1" _nt_p "$_v2"
    vget _nt_pay "$_v3"
    if ! net_valid_host_sh "$_nt_h"; then rerr "net/tcp-req: invalid host '$_nt_h'"; return 1; fi
    if [ "$_nt_p" -lt 1 ] || [ "$_nt_p" -gt 65535 ]; then rerr "net/tcp-req: port must be 1..65535"; return 1; fi
    _nt_to=5000
    if [ "$_ac" -eq 4 ]; then
      lget _v4 "$_al" 3; rt "$_v4" I || return 1; vget _nt_to "$_v4"
      if [ "$_nt_to" -lt 1 ] || [ "$_nt_to" -gt 300000 ]; then rerr "net/tcp-req: timeout_ms must be 1..300000"; return 1; fi
    fi
    _nt_out=$(printf '%s' "$_nt_pay" | python3 -I -W ignore -c '
import socket, sys, time
host, port, to_ms = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
payload = sys.stdin.buffer.read()
deadline = time.monotonic() + to_ms / 1000.0
try:
    infos = socket.getaddrinfo(host, port, 0, socket.SOCK_STREAM)
except (OSError, UnicodeError) as e:
    sys.stderr.write(f"connect failed: {e}"); sys.exit(2)
sock = None
last_err = "connect failed"
for fam, st, pr, _, addr in infos:
    rem = deadline - time.monotonic()
    if rem <= 0:
        sys.stderr.write("timeout"); sys.exit(3)
    s = socket.socket(fam, st, pr)
    try:
        s.settimeout(rem)
        s.connect(addr)
        sock = s
        break
    except socket.timeout:
        s.close(); sys.stderr.write("timeout"); sys.exit(3)
    except OSError as e:
        last_err = str(e); s.close()
if sock is None:
    sys.stderr.write(last_err); sys.exit(2)
try:
    rem = deadline - time.monotonic()
    if rem <= 0: sys.stderr.write("timeout"); sys.exit(3)
    sock.settimeout(rem)
    if payload:
        sock.sendall(payload)
    try:
        sock.shutdown(socket.SHUT_WR)
    except OSError:
        pass
    chunks = []; total = 0
    while True:
        rem = deadline - time.monotonic()
        if rem <= 0: sys.stderr.write("timeout"); sys.exit(3)
        sock.settimeout(rem)
        d = sock.recv(65536)
        if not d: break
        if b"\x00" in d: sys.stderr.write("response contains NUL byte"); sys.exit(4)
        total += len(d)
        if total > 4194304: sys.stderr.write("response exceeded 4 MiB limit"); sys.exit(5)
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
except socket.timeout:
    sys.stderr.write("timeout"); sys.exit(3)
except OSError as e:
    sys.stderr.write(str(e)); sys.exit(2)
finally:
    sock.close()
' "$_nt_h" "$_nt_p" "$_nt_to" 2>&1 && printf x); _nt_rc=$?
    if [ "$_nt_rc" -ne 0 ]; then
      strip_trailing_nl_str "$_nt_out"
      rerr "net/tcp-req: ${RET:-request failed}"; return 1
    fi
    mks "${_nt_out%x}"; return 0
    ;;

  net/unix-req)
    ac 2 3 || return 1
    req_cap "net" || return 1
    get_v12
    rt "$_v1" S || return 1
    rt "$_v2" S || return 1
    vget2 _nu_p "$_v1" _nu_pay "$_v2"
    if [ -z "$_nu_p" ]; then rerr "net/unix-req: empty socket path"; return 1; fi
    if [ "${#_nu_p}" -ge 108 ]; then rerr "net/unix-req: socket path too long"; return 1; fi
    req_fsr "$_nu_p" 1 || return 1
    _nu_to=5000
    if [ "$_ac" -eq 3 ]; then
      lget _v3 "$_al" 2; rt "$_v3" I || return 1; vget _nu_to "$_v3"
      if [ "$_nu_to" -lt 1 ] || [ "$_nu_to" -gt 300000 ]; then rerr "net/unix-req: timeout_ms must be 1..300000"; return 1; fi
    fi
    _nu_out=$(printf '%s' "$_nu_pay" | python3 -I -W ignore -c '
import socket, sys, time
path, to_ms = sys.argv[1], int(sys.argv[2])
payload = sys.stdin.buffer.read()
deadline = time.monotonic() + to_ms / 1000.0
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    rem = deadline - time.monotonic()
    if rem <= 0: sys.stderr.write("timeout"); sys.exit(3)
    s.settimeout(rem)
    s.connect(path)
    if payload:
        rem = deadline - time.monotonic()
        if rem <= 0: sys.stderr.write("timeout"); sys.exit(3)
        s.settimeout(rem)
        s.sendall(payload)
    try:
        s.shutdown(socket.SHUT_WR)
    except OSError:
        pass
    chunks = []; total = 0
    while True:
        rem = deadline - time.monotonic()
        if rem <= 0: sys.stderr.write("timeout"); sys.exit(3)
        s.settimeout(rem)
        d = s.recv(65536)
        if not d: break
        if b"\x00" in d: sys.stderr.write("response contains NUL byte"); sys.exit(4)
        total += len(d)
        if total > 4194304: sys.stderr.write("response exceeded 4 MiB limit"); sys.exit(5)
        chunks.append(d)
    sys.stdout.buffer.write(b"".join(chunks))
except socket.timeout:
    sys.stderr.write("timeout"); sys.exit(3)
except OSError as e:
    sys.stderr.write(str(e)); sys.exit(2)
finally:
    s.close()
' "$_nu_p" "$_nu_to" 2>&1 && printf x); _nu_rc=$?
    if [ "$_nu_rc" -ne 0 ]; then
      strip_trailing_nl_str "$_nu_out"
      rerr "net/unix-req: ${RET:-request failed}"; return 1
    fi
    mks "${_nu_out%x}"; return 0
    ;;

  # ---- Inbound HTTP/1.1 Server (cap: net-listen) ----
  http/serve)
    ac 2 2 || return 1
    req_cap "net-listen" || return 1
    get_v12
    rt "$_v1" M || return 1
    req_fn "http/serve" "$_v2" || return 1
    if [ "$HTTP_SERVE_ACTIVE_SH" -ne 0 ]; then
      rerr "http/serve: nested http/serve not supported"; return 1
    fi
    _hs_host="127.0.0.1"; _hs_port=0; _hs_max=0; _hs_to=0; _hs_onl=0
    if mget "$_v1" "host"; then
      req_t "http/serve host" "$RET" "S" || return 1
      vget _hs_host "$RET"
      if ! net_valid_host_sh "$_hs_host"; then rerr "http/serve: invalid host '$_hs_host'"; return 1; fi
    fi
    if mget "$_v1" "port"; then
      req_t "http/serve port" "$RET" "I" || return 1
      vget _hs_port "$RET"
      if [ "$_hs_port" -lt 0 ] || [ "$_hs_port" -gt 65535 ]; then rerr "http/serve: port must be 0..65535"; return 1; fi
    fi
    if mget "$_v1" "max_requests"; then
      req_t "http/serve max_requests" "$RET" "I" || return 1
      vget _hs_max "$RET"
      if [ "$_hs_max" -lt 0 ] || [ "$_hs_max" -gt 1000000 ]; then rerr "http/serve: max_requests must be 0..1000000"; return 1; fi
    fi
    if mget "$_v1" "timeout_ms"; then
      req_t "http/serve timeout_ms" "$RET" "I" || return 1
      vget _hs_to "$RET"
      if [ "$_hs_to" -lt 0 ] || [ "$_hs_to" -gt 3600000 ]; then rerr "http/serve: timeout_ms must be 0..3600000"; return 1; fi
    fi
    if mget "$_v1" "on_listen"; then
      _hs_ov=$RET; vtype _hs_ot "$_hs_ov"
      if [ "$_hs_ot" != "N" ]; then
        req_fn "http/serve" "$_hs_ov" || return 1
        _hs_onl=$_hs_ov
      fi
    fi

    _hs_dir=$(python3 -I -W ignore - "${TMPDIR:-/tmp}" 2>/dev/null <<'__SHIMU_PY_MKF__'
import os, sys, tempfile
d = tempfile.mkdtemp(prefix="shimu_httpd_", dir=sys.argv[1])
os.chmod(d, 0o700)
os.mkfifo(os.path.join(d, "req"), 0o600)
os.mkfifo(os.path.join(d, "resp"), 0o600)
print(d)
__SHIMU_PY_MKF__
    )
    if [ -z "$_hs_dir" ] || [ ! -d "$_hs_dir" ]; then
      rerr "http/serve: cannot create IPC directory"; return 1
    fi
    _hs_reqf="${_hs_dir}/req"; _hs_respf="${_hs_dir}/resp"

    python3 -I -W ignore - "$_hs_host" "$_hs_port" "$_hs_max" "$_hs_to" "$_hs_reqf" "$_hs_respf" >/dev/null 2>&1 <<'__SHIMU_PY_HTTPD__' &
import errno, json, os, select, shutil, signal, socket, sys, time
os.closerange(3, 4096)
host, port, max_req, to_ms, req_path, resp_path = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5], sys.argv[6]
ipc_dir = os.path.dirname(req_path)
def _sig_stop(_s, _f):
    raise SystemExit(0)
signal.signal(signal.SIGTERM, _sig_stop)
signal.signal(signal.SIGINT, _sig_stop)
REASONS = {
    200:"OK",201:"Created",204:"No Content",301:"Moved Permanently",302:"Found",
    304:"Not Modified",400:"Bad Request",401:"Unauthorized",403:"Forbidden",
    404:"Not Found",405:"Method Not Allowed",412:"Precondition Failed",413:"Payload Too Large",
    429:"Too Many Requests",500:"Internal Server Error",501:"Not Implemented",
    503:"Service Unavailable"
}
def send_http(conn, status, headers, body_str):
    reason = REASONS.get(status, "OK" if 200 <= status < 300 else "Error")
    body = b"" if status in (204, 304) else body_str.encode("latin1")
    lines = [f"HTTP/1.1 {status} {reason}"]
    has_ct = False
    for k, v in headers.items():
        if k.lower() in ("content-length", "connection", "transfer-encoding"): continue
        if k.lower() == "content-type": has_ct = True
        lines.append(f"{k}: {v}")
    if status not in (204, 304):
        if not has_ct:
            lines.append("Content-Type: text/plain; charset=utf-8")
        lines.append(f"Content-Length: {len(body)}")
    lines.append("Connection: close")
    raw = ("\r\n".join(lines) + "\r\n\r\n").encode("latin1") + body
    try:
        conn.settimeout(5.0)
        conn.sendall(raw)
    except OSError:
        pass

def read_req(conn):
    dl = time.monotonic() + 5.0
    buf = b""
    hdr_end = -1
    sep_len = 4
    try:
        while hdr_end < 0:
            rem = dl - time.monotonic()
            if rem <= 0: return None, 400
            conn.settimeout(rem)
            d = conn.recv(4096)
            if not d:
                return (None, -1) if len(buf) == 0 else (None, 400)
            if b"\x00" in d: return None, 400
            buf += d
            i1 = buf.find(b"\r\n\r\n")
            i2 = buf.find(b"\n\n")
            if i1 >= 0 and (i2 < 0 or i1 < i2): hdr_end, sep_len = i1, 4
            elif i2 >= 0: hdr_end, sep_len = i2, 2
            elif len(buf) > 65540: return None, 400
        if hdr_end > 65536: return None, 400
        head = buf[:hdr_end].decode("latin1")
        rest = buf[hdr_end + sep_len:]
        lines = head.replace("\r\n", "\n").split("\n")
        if not lines: return None, 400
        parts = lines[0].split(" ")
        if len(parts) != 3 or not parts[0] or not parts[1] or parts[2] not in ("HTTP/1.0", "HTTP/1.1"):
            return None, 400
        method, target = parts[0], parts[1]
        if "?" in target: path, query = target.split("?", 1)
        else: path, query = target, ""
        hdrs = {}
        cl = None
        for ln in lines[1:]:
            if not ln: continue
            if ":" not in ln: return None, 400
            k, v = ln.split(":", 1)
            kl = k.strip(" \t").lower()
            vl = v.strip(" \t")
            if not kl: return None, 400
            if kl == "transfer-encoding": return None, 501
            if kl == "content-length":
                if cl is not None or not vl: return None, 400
                if not (vl.isascii() and vl.isdigit()): return None, 400
                vl_nz = vl.lstrip("0") or "0"
                if len(vl_nz) > 7 or int(vl_nz) > 4194304: return None, 413
                cl = int(vl_nz)
            hdrs[kl] = vl
        body_b = rest
        if cl is not None:
            while len(body_b) < cl:
                rem = dl - time.monotonic()
                if rem <= 0: return None, 400
                conn.settimeout(rem)
                d = conn.recv(min(65536, cl - len(body_b)))
                if not d: return None, 400
                if b"\x00" in d: return None, 400
                body_b += d
            body_b = body_b[:cl]
        else:
            body_b = b""
        if b"\x00" in body_b: return None, 400
        return {"method": method, "path": path, "query": query, "target": target,
                "headers": hdrs, "body": body_b.decode("latin1")}, 0
    except OSError:
        return None, 400

srv = None
bind_err = None
wf = None
rf = None
try:
    try:
        infos = socket.getaddrinfo(host, port, 0, socket.SOCK_STREAM, 0, socket.AI_PASSIVE)
        for fam, st, pr, _, addr in infos:
            s = socket.socket(fam, st, pr)
            try:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                s.bind(addr)
                s.listen(64)
                srv = s
                break
            except OSError as e:
                bind_err = str(e); s.close()
    except OSError as e:
        bind_err = str(e)

    wf = open(req_path, "w", encoding="latin1", buffering=1)
    rf = open(resp_path, "r", encoding="latin1")
    try: os.unlink(req_path)
    except OSError: pass
    try: os.unlink(resp_path)
    except OSError: pass

    if srv is None:
        wf.write(json.dumps({"event": "error", "message": bind_err or "bind failed"}) + "\n")
        wf.flush()
        sys.exit(0)
    actual_port = srv.getsockname()[1]
    wf.write(json.dumps({"event": "listen", "host": host, "port": actual_port}) + "\n")
    wf.flush()
    cmd_ln = rf.readline()
    if not cmd_ln: sys.exit(0)
    cmd = json.loads(cmd_ln)
    if cmd.get("cmd") != "go": sys.exit(0)

    served = 0
    while True:
        if max_req > 0 and served >= max_req: break
        rdy, _, _ = select.select([srv, rf], [], [], (to_ms / 1000.0) if to_ms > 0 else None)
        if not rdy: break
        if rf in rdy: break
        try:
            conn, caddr = srv.accept()
        except OSError as e:
            if e.errno in (errno.EINTR, errno.EAGAIN, errno.EWOULDBLOCK, errno.ECONNABORTED, getattr(errno, "EPROTO", -1)):
                continue
            if e.errno in (errno.EMFILE, errno.ENFILE):
                time.sleep(0.05)
                continue
            break
        stop_now = False
        try:
            req, err_st = read_req(conn)
            if err_st == -1:
                pass
            elif err_st:
                send_http(conn, err_st, {}, REASONS.get(err_st, "Error") + "\n")
                served += 1
            else:
                req["remote"] = str(caddr[0]) if caddr else ""
                wf.write(json.dumps({"event": "req", "req": req}, ensure_ascii=False) + "\n")
                wf.flush()
                rln = rf.readline()
                if not rln: break
                resp = json.loads(rln)
                send_http(conn, int(resp.get("status", 200)), resp.get("headers", {}), resp.get("body", ""))
                served += 1
                if resp.get("stop"): stop_now = True
        except Exception:
            try: send_http(conn, 500, {}, "internal server error\n")
            except Exception: pass
            served += 1
        finally:
            try: conn.close()
            except OSError: pass
        if stop_now: break

    wf.write(json.dumps({"event": "done", "served": served, "host": host, "port": actual_port}) + "\n")
    wf.flush()
finally:
    if srv is not None:
        try: srv.close()
        except OSError: pass
    if wf is not None:
        try: wf.close()
        except OSError: pass
    if rf is not None:
        try: rf.close()
        except OSError: pass
    shutil.rmtree(ipc_dir, ignore_errors=True)
__SHIMU_PY_HTTPD__
    _hs_pid=$!

    HTTP_SERVE_ACTIVE_SH=1
    exec 7<"$_hs_reqf"
    exec 8>"$_hs_respf"

    push_sp
    eval "F${SP}_hfn=\$_v2; F${SP}_honl=\$_hs_onl; F${SP}_henv=\$_benv; F${SP}_hpid=\$_hs_pid; F${SP}_hdir=\$_hs_dir; F${SP}_hdone=0; F${SP}_herr=0; F${SP}_hmsg=\"\""

    while :; do
      if [ "${SIG_ANY:-0}" -ne 0 ]; then
        eval "_hs_ce=\$F${SP}_henv"
        if ! dispatch_pending_signals_sh "$_hs_ce"; then
          eval "F${SP}_herr=1; F${SP}_hmsg=\$ERR_MSG"
          break
        fi
      fi
      if ! IFS= read -r _hs_ev <&7; then
        if [ "${SIG_ANY:-0}" -ne 0 ]; then
          eval "_hs_ce=\$F${SP}_henv"
          if ! dispatch_pending_signals_sh "$_hs_ce"; then
            eval "F${SP}_herr=1; F${SP}_hmsg=\$ERR_MSG"
            break
          fi
          continue
        fi
        break
      fi
      ERR=0; ERR_MSG=""; ERR_TRACE_N=0
      if ! json_parse_str "$_hs_ev"; then
        eval "F${SP}_herr=1; F${SP}_hmsg=\"http/serve: IPC parse error\""
        break
      fi
      _hs_em=$RET
      mget "$_hs_em" "event" || break
      vget _hs_et "$RET"
      case $_hs_et in
      error)
        _hs_emsg="bind failed"
        if mget "$_hs_em" "message"; then vget _hs_emsg "$RET"; fi
        _hs_emsg="http/serve: $_hs_emsg"
        eval "F${SP}_herr=1; F${SP}_hmsg=\$_hs_emsg"
        break
        ;;
      listen)
        eval "_hs_co=\$F${SP}_honl; _hs_ce=\$F${SP}_henv"
        if [ "$_hs_co" -ne 0 ]; then
          mkm; _hs_im=$RET
          mget "$_hs_em" "host"; mput "$_hs_im" "host" "$RET"
          mget "$_hs_em" "port"; mput "$_hs_im" "port" "$RET"
          mkl; _hs_ial=$RET; lpush "$_hs_ial" "$_hs_im"
          callv "$_hs_co" "$_hs_ial" "$_hs_ce"
          if [ "$ERR" -ne 0 ]; then
            printf '{"cmd":"abort"}\n' >&8 2>/dev/null || true
            eval "F${SP}_herr=1; F${SP}_hmsg=\$ERR_MSG"
            break
          fi
        fi
        printf '{"cmd":"go"}\n' >&8 2>/dev/null || break
        ;;
      req)
        mget "$_hs_em" "req"; _hs_rq=$RET
        eval "_hs_ch=\$F${SP}_hfn; _hs_ce=\$F${SP}_henv"
        mkl; _hs_ral=$RET; lpush "$_hs_ral" "$_hs_rq"
        ERR=0; ERR_MSG=""; ERR_TRACE_N=0; ERR_FROM_TRAP=0
        callv "$_hs_ch" "$_hs_ral" "$_hs_ce"
        _hs_rv=$RET
        if [ "$ERR" -ne 0 ]; then
          if [ "${ERR_FROM_TRAP:-0}" -ne 0 ]; then
            ERR_FROM_TRAP=0
            eval "F${SP}_herr=1; F${SP}_hmsg=\$ERR_MSG"
            break
          fi
          ERR=0; ERR_MSG=""; ERR_TRACE_N=0
          _hs_rj='{"status":500,"headers":{},"body":"internal server error\n","stop":false}'
        else
          if http_serve_build_resp_json_sh "$_hs_rv"; then
            _hs_rj=$RET
          else
            ERR=0; ERR_MSG=""; ERR_TRACE_N=0
            _hs_rj='{"status":500,"headers":{},"body":"internal server error\n","stop":false}'
          fi
        fi
        printf '%s\n' "$_hs_rj" >&8 2>/dev/null || break
        ;;
      done)
        mkm; _hs_resm=$RET
        mget "$_hs_em" "served"; mput "$_hs_resm" "served" "$RET"
        mget "$_hs_em" "host"; mput "$_hs_resm" "host" "$RET"
        mget "$_hs_em" "port"; mput "$_hs_resm" "port" "$RET"
        eval "F${SP}_hdone=1; F${SP}_hres=\$_hs_resm"
        break
        ;;
      esac
    done

    eval "_hs_f_done=\$F${SP}_hdone; _hs_f_err=\$F${SP}_herr; _hs_f_msg=\$F${SP}_hmsg; _hs_f_res=\${F${SP}_hres:-0}; _hs_f_pid=\$F${SP}_hpid; _hs_f_dir=\$F${SP}_hdir"
    pop_sp
    exec 7<&-
    exec 8>&-
    if [ "$_hs_f_done" -eq 0 ]; then
      kill "$_hs_f_pid" 2>/dev/null || true
    fi
    wait "$_hs_f_pid" 2>/dev/null || true
    net_rm_rf_sh "$_hs_f_dir"
    HTTP_SERVE_ACTIVE_SH=0

    if [ "$_hs_f_err" -ne 0 ]; then
      rerr "$_hs_f_msg"; return 1
    fi
    if [ "$_hs_f_done" -eq 0 ]; then
      rerr "http/serve: server exited unexpectedly"; return 1
    fi
    RET=$_hs_f_res; return 0
    ;;

  *)
    return 127
    ;;
  esac
}
