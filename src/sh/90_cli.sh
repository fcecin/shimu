# @doc-module VM Initialization & CLI Entrypoint
# @doc-desc Wires root builtin bindings, parses CLI options, and dispatches REPL, script, stdin, Markdown, --check, --json, --mcp, --bundle, --install, --verify, --spec, and --caps modes.
# @doc-c-peer src/c/30_eval_cli.c
# ---- VM Initialization -----------------------------------------------------
SHIMU_JSON_OUT=0
SHIMU_STDOUT_CAP=0
SHIMU_STDOUT_BUF=""

vm_init() {
  scan_capabilities

  mk_nil; V_NIL=$RET
  HEAP_N=$((HEAP_N + 1)); V_TRUE=$HEAP_N; eval "VT_$V_TRUE=B; VV_$V_TRUE=1"
  HEAP_N=$((HEAP_N + 1)); V_FALSE=$HEAP_N; eval "VT_$V_FALSE=B; VV_$V_FALSE=0"

  mkl; SHIMU_ARGS_LID=$RET
  mkm; MOD_CACHE=$RET
  CTRL=0; CTRL_VAL=$V_NIL; CTRL_LINE=0

  env_new 0
  ROOT_ENV=$RET
  CCX_MOD_ENV=""

  _SFN_MODE=prim; emit_core_specs; _SFN_MODE=spec
  for _b in \
    load import env/get env/all \
    fs/exists? fs/dir? fs/file? fs/symlink? fs/realpath fs/readlink fs/stat fs/read fs/read-bytes \
    fs/write fs/write-bytes fs/write-atomic fs/write-bytes-atomic fs/append fs/mktemp fs/copy \
    fs/chmod fs/symlink fs/touch fs/with-lock \
    fs/list fs/walk fs/glob fs/watch fs/mkdir fs/mv fs/rm sys/which cmd/resolve cmd/list \
    sys/hostname sys/user sys/uid sys/cpu-count sys/mem sys/disk \
    ui/clip-get ui/clip-set ui/notify ui/open \
    net/dns net/port-open? net/tcp-req net/unix-req http/serve \
    self/bootstrap self/compile self/install self/bundle c/run cc/exec cc/build \
    sh/exec proc/run proc/parallel proc/spawn proc/write proc/close-stdin proc/read-line proc/ipc-write proc/ipc-read-line proc/ipc-close proc/wait proc/kill \
    math/eval json/query re/match? re/replace re/find-all \
    hash/sha1 hash/sha1-bytes hash/hmac-sha1 hash/hmac-sha1-bytes hash/sha256 hash/sha256-bytes hash/hmac-sha256 hash/hmac-sha256-bytes hash/sha512 hash/sha512-bytes hash/hmac-sha512 crypto/hkdf-sha256 crypto/pbkdf2-sha256 \
    b64/encode b64/decode b64/encode-bytes b64/decode-bytes b64/url-encode b64/url-decode b64/url-encode-bytes b64/url-decode-bytes \
    http/get http/post http/req http/download http/parallel git/status git/rev \
    audio/play audio/open audio/write audio/write-pcm audio/close \
    gfx/open gfx/present gfx/poll-event gfx/push-event gfx/set-title gfx/close gfx/loop
  do
    def_prim "$_b"
  done
}


# ---- CLI Entrypoint --------------------------------------------------------
# @doc-cli -e <code> | Evaluate code string directly (extra positional args populate sys/args).
# @doc-cli -p <code> | Evaluate code string and print final value as canonical repr.
# @doc-cli --check | Syntax-check script, -e, stdin, --md, or --mcp without executing code.
# @doc-cli --repl | Start interactive multi-line REPL with paren balancing and :help/:caps/:env/:clear/:reset/:quit commands.
# @doc-cli --md | Markdown runbook mode: execute fenced shimu code blocks sequentially in one shared VM session.
# @doc-cli --update | With --md <file.md>: execute fenced shimu blocks and rewrite shimu:out marker blocks in place atomically.
# @doc-cli --json | Wrap final result, captured stdout, or structured error + stack trace in a JSON envelope.
# @doc-cli --allow <caps> | Monotonic allowlist: restrict to core plus comma-separated caps ("" for core-only; repeated flags intersect).
# @doc-cli --deny <caps> | Monotonic denylist: forbid comma-separated capabilities (overrides --allow; cannot deny core).
# @doc-cli --fs-root <dir> | Path-scoped filesystem jail for fs/*, load, git/*, sys/disk, ui/open, net/unix-req, and self/* (pair with --deny exec).
# @doc-cli --trace-effects <file|-> | Append every permitted host side effect as {"fn","cap","target"} JSONL (or stderr for -).
# @doc-cli --ipc-fds <r,w> | Attach pre-opened parent-brokered IPC pipe descriptors (rfd,wfd >= 3) for core ipc/* builtins.
# @doc-cli --bundle <script> <out> | Package script + runtime + active sandbox policy (--allow/--deny/--fs-root/--md) into a standalone executable.
# @doc-cli -x <cmd> [args...] | Resolve and execute an installed Shimu command via cmd/resolve (base/cmd > ext/cmd > ~/.shimu/cmd).
# @doc-cli --mcp <script> [--] [args...] | Evaluate script returning a tools map (or {tools,name,version}) and serve it as a JSON-RPC 2.0 MCP stdio server.
# @doc-cli --cc [opts] <file.c|-> | Unified C compiler expert (auto C99 with --diagnose/--info/--cache + zero-GCC embedded compilers: Stage-0 C0 via --stage0/--target, Stage-2 C99 subset via --stage2, and --stage2 --target wasm32 [--reactor] [--long64]); installed as shimu-cc by --install.
# @doc-cli --bootstrap [path] | Zero-GCC self-bootstrap on a linux-x86_64 host: compile embedded Stage-1 C89 compiler via Stage-0 and embedded Stage-2 C99-subset compiler via Stage-1, prove the bit-exact self-hosting fixpoint of each (gen2 == gen3), run live C99 smoke test, and install shimu-stage2 + C99 sysroot (a different host gets only the linux-x86_64 Stage-1 compiler).
# @doc-cli --install [--dry-run|--yes|--simple|--kernel-only] [dir] | Install shimu (+ native C99 binary + base/ext distro, copy-only, zero symlinks) via the embedded platform install expert.
# @doc-cli --verify | Verify the built-in self-integrity checksum (cksum + SHA-256) of ./shimu and exit.
# @doc-cli --spec [--brief|<ns>|--search <q>] | Emit the machine-readable self-describing JSON manifest (full, compact --brief index, scoped namespace, or substring --search).
# @doc-cli --caps | Emit discovered host capabilities (filtered by active sandbox) as JSON.
# @doc-cli --pure-sh | Force the portable POSIX sh runtime even when a compiled native C binary is installed.
# @doc-cli --build-id | Print the deterministic source build fingerprint and exit.
# @doc-cli --version | Print shimu version and active runtime ("sh" or "c").
# @doc-cli -h, --help | Print CLI usage summary and exit.
print_usage() {
  printf '%s\n' \
    "shimu $SHIMU_VERSION (runtime: sh)" \
    "Usage: shimu [options] [--] [file.shimu | -] [args...]" \
    "       shimu [options] -e|-p <code> [--] [args...]" \
    "       shimu [options] -x <cmd> [args...]" \
    "  -e <code>       Evaluate code string (extra positional args -> sys/args)" \
    "  -p <code>       Evaluate code string and print final value (repr)" \
    "  -x <cmd> [...]  Resolve and execute installed command (base/cmd > ext/cmd > ~/.shimu/cmd)" \
    "  --check         Syntax-check script, -e, stdin, or --md without executing" \
    "  --repl          Start interactive multi-line REPL (:help, :caps, :env, :clear, :reset, :quit)" \
    "  --md            Markdown mode: execute fenced \`\`\`shimu blocks in file or stdin" \
    "  --update        With --md <file.md>: execute blocks and rewrite shimu:out sections in place" \
    "  --json          Wrap result or error in structured JSON envelope" \
    "  --allow <caps>  Restrict to core + comma-separated caps (\"\" for core-only; crypto-hash/base64 need --deny)" \
    "  --deny <caps>   Forbid comma-separated capabilities (overrides --allow)" \
    "  --fs-root <dir> Host-path jail under <dir> (relative paths use cwd; pair with --deny exec)" \
    "  --trace-effects <file|->  Append permitted host calls as JSONL (stderr for -)" \
    "  --ipc-fds <r,w> Attach pre-opened parent-brokered IPC pipe fds (rfd,wfd >= 3) for core ipc/*" \
    "  --bundle <script> <out>   Bundle script + runtime into standalone exe (bakes --allow/--deny/--fs-root/--md; --pure-sh for sh bundle)" \
    "  --mcp <script> [--] [args...]  Run <script> (returning tools map or {tools,name,version}) as JSON-RPC 2.0 MCP stdio server" \
    "  --cc [opts] <file.c|->  Unified C compiler expert (auto C99 + --diagnose/--cache + zero-GCC --stage0/--stage2)" \
    "  --bootstrap [path] Zero-GCC self-bootstrap (linux-x86_64): build & fixpoint-verify embedded Stage-1 C89 + Stage-2 C99 subset" \
    "  --install [--dry-run|--yes|--simple|--kernel-only] [dir]" \
    "                  Install shimu (+ native C binary + base/ext distro, copy-only)" \
    "  --verify        Verify self-integrity checksum of the shimu script and exit" \
    "  --spec [--brief|<ns>|--search <q>]  Emit AI spec JSON (full, brief index, namespace, or search)" \
    "  --caps          Show discovered host capabilities as JSON and exit" \
    "  --pure-sh       Force pure POSIX sh interpreter (bypass native C binary)" \
    "  --version       Show version and runtime" \
    "  -h, --help      Show this help"
}

format_err_trace_text() {
  _ft_out=""
  _ft_i=0
  while [ "$_ft_i" -lt "$ERR_TRACE_N" ]; do
    eval "_ft_fn=\$ERR_TRACE_$_ft_i"
    if [ "$_ft_i" -gt 0 ]; then _ft_out="${_ft_out} <- ${_ft_fn}"; else _ft_out="$_ft_fn"; fi
    _ft_i=$((_ft_i + 1))
  done
  RET=$_ft_out
}

format_err_trace_json() {
  _fj_out="["
  _fj_i=0
  while [ "$_fj_i" -lt "$ERR_TRACE_N" ]; do
    eval "_fj_fn=\$ERR_TRACE_$_fj_i"
    json_escape_str "$_fj_fn"
    if [ "$_fj_i" -gt 0 ]; then _fj_out="${_fj_out},${RET}"; else _fj_out="${_fj_out}${RET}"; fi
    _fj_i=$((_fj_i + 1))
  done
  RET="${_fj_out}]"
}

print_err_stderr() {
  printf 'shimu error: %s\n' "$1" >&2
  if [ "${ERR_LINE:-0}" -gt 0 ]; then
    if [ -n "${ERR_FILE:-}" ]; then
      printf '  at: %s:%s\n' "$ERR_FILE" "$ERR_LINE" >&2
    else
      printf '  at: line %s\n' "$ERR_LINE" >&2
    fi
  fi
  if [ "$ERR_TRACE_N" -gt 0 ]; then
    format_err_trace_text
    printf '  trace: %s\n' "$RET" >&2
  fi
}

emit_json_result() {
  # emit_json_result <ok: 1|0> <val_id_or_err_str>
  _ej_extra=""
  if [ -n "$SHIMU_STDOUT_BUF" ]; then
    json_escape_str "$SHIMU_STDOUT_BUF"
    _ej_extra=",\"stdout\":${RET}"
  fi
  if [ "$1" -eq 1 ]; then
    val_to_json "$2" || {
      json_escape_str "$ERR_MSG"
      printf '{"ok":false,"runtime":"sh","error":%s%s}\n' "$RET" "$_ej_extra"
      return 1
    }
    printf '{"ok":true,"runtime":"sh","value":%s%s}\n' "$RET" "$_ej_extra"
  else
    if [ "${ERR_LINE:-0}" -gt 0 ]; then
      _ej_extra="${_ej_extra},\"line\":${ERR_LINE}"
      if [ -n "${ERR_FILE:-}" ]; then
        json_escape_str "$ERR_FILE"
        _ej_extra="${_ej_extra},\"file\":${RET}"
      fi
    fi
    if [ "$ERR_TRACE_N" -gt 0 ]; then
      format_err_trace_json
      _ej_extra="${_ej_extra},\"trace\":${RET}"
    fi
    json_escape_str "$2"
    printf '{"ok":false,"runtime":"sh","error":%s%s}\n' "$RET" "$_ej_extra"
  fi
  return 0
}

cli_fail_exit() {
  proc_sup_cleanup_sh
  if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
    emit_json_result 0 "$1"
  else
    print_err_stderr "$1"
  fi
  exit 1
}

cli_run_source() {
  # cli_run_source <src> <is_check:0|1> <is_md:0|1> <print_final:0|1>
  if [ "$2" -eq 1 ]; then
    check_syntax_and_exit "$1" "$3"
  fi
  if [ "$3" -eq 1 ]; then
    eval_markdown_doc "$1"
  else
    eval_program "$1"
  fi
  [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
  if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
    emit_json_result 1 "$RET" || { proc_sup_cleanup_sh; exit 1; }
  elif [ "$4" -eq 1 ]; then
    v2s "$RET" 1 || cli_fail_exit "$ERR_MSG"
    printf '%s\n' "$RET"
  fi
  proc_sup_cleanup_sh
  exit 0
}

read_stdin_all() {
  _rs=""
  _rl=""
  while IFS= read -r _rl; do
    _rs="${_rs}${_rl}${NL}"
  done
  [ -n "$_rl" ] && _rs="${_rs}${_rl}"
  RET=$_rs
}

check_syntax_and_exit() {
  # check_syntax_and_exit <src> <is_md:0|1>
  _cs_src=$1; _cs_md=$2; _cs_forms=0
  if [ "$_cs_md" -eq 1 ]; then
    md_extract_blocks "$_cs_src"
    _cs_blks=$RET
    llen _cs_bn "$_cs_blks"
    _cs_bi=0
    while [ "$_cs_bi" -lt "$_cs_bn" ]; do
      lget _cs_bv "$_cs_blks" "$_cs_bi"
      vget _cs_bs "$_cs_bv"
      parse_program "$_cs_bs"
      if [ "$ERR" -ne 0 ]; then
        _cs_em="md block $((_cs_bi + 1)): $ERR_MSG"
        if [ "$SHIMU_JSON_OUT" -eq 1 ]; then emit_json_result 0 "$_cs_em"; else print_err_stderr "$_cs_em"; fi
        exit 1
      fi
      llen _cs_fn "$RET"
      _cs_forms=$((_cs_forms + _cs_fn))
      _cs_bi=$((_cs_bi + 1))
    done
  else
    parse_program "$_cs_src"
    if [ "$ERR" -ne 0 ]; then
      if [ "$SHIMU_JSON_OUT" -eq 1 ]; then emit_json_result 0 "$ERR_MSG"; else print_err_stderr "$ERR_MSG"; fi
      exit 1
    fi
    llen _cs_forms "$RET"
  fi
  if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
    mkm; _cs_m=$RET
    mput "$_cs_m" "ok" "$V_TRUE"
    mputi "$_cs_m" "forms" "$_cs_forms"
    emit_json_result 1 "$_cs_m" || exit 1
  else
    printf 'shimu check OK (%s forms)\n' "$_cs_forms"
  fi
  exit 0
}

md_is_open_fence_sh() {
  _mo_c=${1%"$CR"}
  case $_mo_c in
  '```shimu') return 0 ;;
  '```shimu '*)
    _mo_t=${_mo_c#'```shimu '}
    case $_mo_t in *'`'*) return 1 ;; *) return 0 ;; esac ;;
  *) return 1 ;;
  esac
}

md_is_close_fence_sh() {
  _mc_c=${1%"$CR"}
  case $_mc_c in
  '```'*)
    _mc_t=${_mc_c#'```'}
    case $_mc_t in *[!" $TAB"]*) return 1 ;; *) return 0 ;; esac ;;
  *) return 1 ;;
  esac
}

md_is_blank_sh() {
  _mb_c=${1%"$CR"}
  case $_mb_c in *[!" $TAB"]*) return 1 ;; *) return 0 ;; esac
}

md_trim_line_sh() {
  _mt_s=${1%"$CR"}
  while :; do case $_mt_s in ' '*|"$TAB"*) _mt_s=${_mt_s#?} ;; *) break ;; esac; done
  while :; do case $_mt_s in *' '|*"$TAB") _mt_s=${_mt_s%?} ;; *) break ;; esac; done
  RET=$_mt_s
}

md_update_file_sh() {
  # md_update_file_sh <path> -> RET=result_map_id
  req_cap "fs-read" || return 1
  req_cap "fs-write" || return 1
  _mu_path=$1
  req_fsr "$_mu_path" 1 || return 1
  if [ ! -r "$_mu_path" ] || [ -d "$_mu_path" ]; then
    rerr "cannot read file: $_mu_path"; return 1
  fi
  read_file_exact "$_mu_path"; _mu_src=$RET
  _mu_had_nl=0
  case $_mu_src in *"$NL") _mu_had_nl=1 ;; esac

  _mu_n=0; _mu_rem=$_mu_src
  while [ -n "$_mu_rem" ]; do
    case $_mu_rem in
    *"$NL"*) _mu_ln=${_mu_rem%%"$NL"*}; _mu_rem=${_mu_rem#*"$NL"} ;;
    *)       _mu_ln=$_mu_rem; _mu_rem="" ;;
    esac
    eval "_MUL_${_mu_n}=\$_mu_ln"
    _mu_n=$((_mu_n + 1))
  done

  _mu_open="<!-- shimu:out -""->"
  _mu_close="<!-- /shimu:out -""->"
  _mu_out=""; _mu_blks=0; _mu_upd=0; _mu_i=0
  while [ "$_mu_i" -lt "$_mu_n" ]; do
    eval "_mu_ln=\$_MUL_${_mu_i}"
    if md_is_open_fence_sh "$_mu_ln"; then
      _mu_ci=$((_mu_i + 1)); _mu_code=""
      while [ "$_mu_ci" -lt "$_mu_n" ]; do
        eval "_mu_cl=\$_MUL_${_mu_ci}"
        md_is_close_fence_sh "$_mu_cl" && break
        _mu_cl=${_mu_cl%"$CR"}
        _mu_code="${_mu_code}${_mu_cl}${NL}"
        _mu_ci=$((_mu_ci + 1))
      done
      if [ "$_mu_ci" -ge "$_mu_n" ]; then
        while [ "$_mu_i" -lt "$_mu_n" ]; do
          eval "_mu_cl=\$_MUL_${_mu_i}"
          _mu_out="${_mu_out}${_mu_cl}"
          if [ $((_mu_i + 1)) -lt "$_mu_n" ] || [ "$_mu_had_nl" -eq 1 ]; then _mu_out="${_mu_out}${NL}"; fi
          _mu_i=$((_mu_i + 1))
        done
        break
      fi
      _mu_k=$_mu_i
      while [ "$_mu_k" -le "$_mu_ci" ]; do
        eval "_mu_cl=\$_MUL_${_mu_k}"
        _mu_out="${_mu_out}${_mu_cl}"
        if [ $((_mu_k + 1)) -lt "$_mu_n" ] || [ "$_mu_had_nl" -eq 1 ]; then _mu_out="${_mu_out}${NL}"; fi
        _mu_k=$((_mu_k + 1))
      done
      _mu_blks=$((_mu_blks + 1))
      SHIMU_STDOUT_CAP=1; SHIMU_STDOUT_BUF=""
      script_path_push_sh "$_mu_path"
      eval_program_in "$_mu_code" "$ROOT_ENV"
      script_path_pop_sh
      _mu_rv=$RET; SHIMU_STDOUT_CAP=0
      if [ "$ERR" -ne 0 ]; then
        ERR_MSG="md block ${_mu_blks}: ${ERR_MSG}"
        return 1
      fi
      _mu_rend=""
      if [ -n "$SHIMU_STDOUT_BUF" ]; then
        _mu_rend=${SHIMU_STDOUT_BUF%"$NL"}
      else
        vtype _mu_rt "$_mu_rv"
        if [ "$_mu_rt" != "N" ]; then
          v2s "$_mu_rv" 1 || return 1
          _mu_rend=$RET
        fi
      fi
      SHIMU_STDOUT_BUF=""

      _mu_lk=$((_mu_ci + 1))
      while [ "$_mu_lk" -lt "$_mu_n" ]; do
        eval "_mu_ll=\$_MUL_${_mu_lk}"
        md_is_blank_sh "$_mu_ll" || break
        _mu_lk=$((_mu_lk + 1))
      done
      _mu_hit=0
      if [ "$_mu_lk" -lt "$_mu_n" ]; then
        eval "_mu_ll=\$_MUL_${_mu_lk}"
        md_trim_line_sh "$_mu_ll"
        [ "$RET" = "$_mu_open" ] && _mu_hit=1
      fi
      if [ "$_mu_hit" -eq 1 ]; then
        _mu_em=$((_mu_lk + 1)); _mu_ef=0
        while [ "$_mu_em" -lt "$_mu_n" ]; do
          eval "_mu_el=\$_MUL_${_mu_em}"
          md_trim_line_sh "$_mu_el"
          if [ "$RET" = "$_mu_close" ]; then _mu_ef=1; break; fi
          [ "$RET" = "$_mu_open" ] && break
          _mu_em=$((_mu_em + 1))
        done
        if [ "$_mu_ef" -eq 0 ]; then
          rerr "md block ${_mu_blks}: unterminated shimu:out marker"; return 1
        fi
        _mu_k=$((_mu_ci + 1))
        while [ "$_mu_k" -le "$_mu_lk" ]; do
          eval "_mu_cl=\$_MUL_${_mu_k}"
          _mu_out="${_mu_out}${_mu_cl}${NL}"
          _mu_k=$((_mu_k + 1))
        done
        if [ -n "$_mu_rend" ]; then
          # _mu_cl is the opening output marker. Keep its line ending.
          case $_mu_cl in
          *"$CR")
            _mu_lines="${_mu_rend}${NL}"
            while [ -n "$_mu_lines" ]; do
              _mu_line=${_mu_lines%%"$NL"*}
              _mu_lines=${_mu_lines#*"$NL"}
              _mu_out="${_mu_out}${_mu_line%"$CR"}${CR}${NL}"
            done ;;
          *) _mu_out="${_mu_out}${_mu_rend}${NL}" ;;
          esac
        fi
        eval "_mu_el=\$_MUL_${_mu_em}"
        _mu_out="${_mu_out}${_mu_el}"
        if [ $((_mu_em + 1)) -lt "$_mu_n" ] || [ "$_mu_had_nl" -eq 1 ]; then _mu_out="${_mu_out}${NL}"; fi
        _mu_upd=$((_mu_upd + 1))
        _mu_i=$((_mu_em + 1))
      else
        _mu_i=$((_mu_ci + 1))
      fi
    else
      _mu_out="${_mu_out}${_mu_ln}"
      if [ $((_mu_i + 1)) -lt "$_mu_n" ] || [ "$_mu_had_nl" -eq 1 ]; then _mu_out="${_mu_out}${NL}"; fi
      _mu_i=$((_mu_i + 1))
    fi
  done

  if [ "$_mu_out" != "$_mu_src" ]; then
    atomic_replace_sh "$_mu_path" "$_mu_out" "--md --update" || return 1
  fi
  mkm; _mu_m=$RET
  mput "$_mu_m" "ok" "$V_TRUE"
  mputs "$_mu_m" "path" "$_mu_path"
  mputi "$_mu_m" "blocks" "$_mu_blks"
  mputi "$_mu_m" "updated" "$_mu_upd"
  RET=$_mu_m; return 0
}

main() {
  _mode="auto"
  _is_md=0
  _is_update=0
  _is_check=0
  _pure_flag=0
  _spec_mode=""
  _spec_arg=""
  _install_dir=""
  _install_yes=0
  _install_dry=0
  _install_simple=0
  _install_kernel_only=0
  _bundle_src=""
  _bundle_out=""
  _code=""
  _file=""
  _cmd_name=""
  SHIMU_JSON_OUT=0
  SHIMU_STDOUT_BUF=""
  SHIMU_TRACE_PATH=""

  while [ $# -gt 0 ]; do
    case $1 in
    --pure-sh)
      _pure_flag=1; shift
      ;;
    --cc)
      _mode="cc"; shift; break
      ;;
    -x)
      shift
      [ $# -eq 0 ] && { printf 'shimu: -x requires <cmd>\n' >&2; exit 2; }
      _mode="cmd"; _cmd_name=$1; shift; break
      ;;
    --bootstrap)
      _mode="bootstrap"; _boot_path=""; shift
      if [ $# -gt 0 ]; then
        case $1 in -*) ;; *) _boot_path=$1; shift ;; esac
      fi
      ;;
    --install)
      _mode="install"; shift
      while [ $# -gt 0 ]; do
        case $1 in
        --yes|-y)      _install_yes=1; shift ;;
        --dry-run)     _install_dry=1; shift ;;
        --simple)      _install_simple=1; shift ;;
        --kernel-only) _install_kernel_only=1; shift ;;
        --json)        SHIMU_JSON_OUT=1; shift ;;
        --pure-sh)     _pure_flag=1; shift ;;
        --)
          shift
          if [ $# -gt 0 ] && [ -z "$_install_dir" ]; then _install_dir=$1; shift; fi
          break
          ;;
        -*) break ;;
        *)
          if [ -z "$_install_dir" ]; then _install_dir=$1; shift
          else break; fi
          ;;
        esac
      done
      ;;
    --json)
      SHIMU_JSON_OUT=1; shift
      ;;
    --allow)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --allow requires an argument\n' >&2; exit 2; }
      set_sandbox_allow "$1"; shift
      ;;
    --deny)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --deny requires an argument\n' >&2; exit 2; }
      set_sandbox_deny "$1"; shift
      ;;
    --fs-root)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --fs-root requires a directory\n' >&2; exit 2; }
      set_fs_root "$1"; shift
      ;;
    --trace-effects)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --trace-effects requires a path (or -)\n' >&2; exit 2; }
      SHIMU_TRACE_PATH=$1; shift
      ;;
    --ipc-fds)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --ipc-fds requires <rfd>,<wfd>\n' >&2; exit 2; }
      set_ipc_fds_sh "$1"; shift
      ;;
    --bundle)
      shift
      [ $# -lt 2 ] && { printf 'shimu: --bundle requires <script> <out>\n' >&2; exit 2; }
      _mode="bundle"; _bundle_src=$1; _bundle_out=$2; shift 2
      ;;
    --mcp)
      shift
      [ $# -eq 0 ] && { printf 'shimu: --mcp requires <script>\n' >&2; exit 2; }
      _mode="mcp"; _file=$1; shift
      ;;
    -e)
      shift
      [ $# -eq 0 ] && { printf 'shimu: -e requires an argument\n' >&2; exit 2; }
      _mode="eval"; _code=$1; shift
      ;;
    -p)
      shift
      [ $# -eq 0 ] && { printf 'shimu: -p requires an argument\n' >&2; exit 2; }
      _mode="print"; _code=$1; shift
      ;;
    --md)
      _is_md=1; shift
      ;;
    --update)
      _is_update=1; shift
      ;;
    --check)
      _is_check=1; shift
      ;;
    --repl)
      _mode="repl"; shift
      ;;
    --verify)
      _mode="verify"; shift
      ;;
    --caps)
      _mode="caps"; shift
      ;;
    --spec)
      _mode="spec"; shift
      if [ $# -gt 0 ]; then
        case $1 in
        --brief) _spec_mode="brief"; shift ;;
        --search)
          shift
          [ $# -eq 0 ] && { printf 'shimu: --spec --search requires a query\n' >&2; exit 2; }
          _spec_mode="search"; _spec_arg=$1; shift ;;
        -*) ;;
        *) _spec_mode="ns"; _spec_arg=$1; shift ;;
        esac
      fi
      ;;
    --build-id)
      printf '%s\n' "$SHIMU_BUILD_ID"
      exit 0
      ;;
    --version)
      printf 'shimu %s (runtime: sh)\n' "$SHIMU_VERSION"
      exit 0
      ;;
    -h|--help)
      print_usage
      exit 0
      ;;
    -)
      if [ "$_mode" = "eval" ] || [ "$_mode" = "print" ] || [ "$_mode" = "mcp" ]; then
        break
      elif [ "$_mode" != "auto" ]; then
        printf 'shimu: unexpected argument for --%s: %s\n' "$_mode" "$1" >&2
        exit 2
      fi
      _mode="stdin"; shift; break
      ;;
    --)
      shift
      if [ "$_mode" = "auto" ] && [ $# -gt 0 ]; then
        _file=$1; _mode="file"; shift
      elif [ "$_mode" != "auto" ] && [ "$_mode" != "eval" ] && [ "$_mode" != "print" ] && [ "$_mode" != "mcp" ] && [ $# -gt 0 ]; then
        printf 'shimu: unexpected argument for --%s: %s\n' "$_mode" "$1" >&2
        exit 2
      fi
      break
      ;;
    -*)
      printf 'shimu: unknown option: %s\n' "$1" >&2
      exit 2
      ;;
    *)
      if [ "$_mode" = "eval" ] || [ "$_mode" = "print" ] || [ "$_mode" = "mcp" ]; then
        break
      elif [ "$_mode" != "auto" ]; then
        printf 'shimu: unexpected argument for --%s: %s\n' "$_mode" "$1" >&2
        exit 2
      fi
      _file=$1; _mode="file"; shift
      break
      ;;
    esac
  done

  vm_init

  # Populate (sys/args) with remaining positional arguments
  for _a in "$@"; do
    mks "$_a"
    lpush "$SHIMU_ARGS_LID" "$RET"
  done

  if [ "$_is_update" -eq 1 ]; then
    if [ "$_is_md" -ne 1 ] || [ "$_mode" != "file" ] || [ "$_is_check" -eq 1 ]; then
      printf 'shimu: --update requires --md <file.md>\n' >&2
      exit 2
    fi
  fi

  case $_mode in
  cc)
    do_cli_cc_sh "$@"
    _cc_rc=$?
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    proc_sup_cleanup_sh
    exit "$_cc_rc"
    ;;
  cmd)
    req_cap "fs-read" || cli_fail_exit "$ERR_MSG"
    if ! valid_cmd_name_sh "$_cmd_name"; then
      cli_fail_exit "invalid command name '$_cmd_name' (must match ^[a-z][a-z0-9_-]{0,31}\$)"
    fi
    if ! resolve_cmd_sh "$_cmd_name"; then
      cli_fail_exit "unknown command '$_cmd_name' (run 'shimu -x cmds' to list commands)"
    fi
    _cmd_p=$_CMD_RES_PATH
    if [ ! -r "$_cmd_p" ] || [ -d "$_cmd_p" ]; then
      cli_fail_exit "cannot read command file: $_cmd_p"
    fi
    read_file_exact "$_cmd_p"
    _cmd_src=$RET
    script_path_push_sh "$_cmd_p"
    cli_run_source "$_cmd_src" "$_is_check" 0 0
    ;;
  caps)
    build_caps_map
    val_to_json "$RET"
    printf '%s\n' "$RET"
    exit 0
    ;;
  spec)
    build_spec_scoped_sh "$_spec_mode" "$_spec_arg"
    val_to_json "$RET"
    printf '%s\n' "$RET"
    exit 0
    ;;
  bundle)
    _btgt=""
    [ "$_pure_flag" -eq 1 ] && _btgt="sh"
    _b_ha=$SANDBOX_HAS_ALLOW; _b_al=$SANDBOX_ALLOW_RAW; _b_dn=$SANDBOX_DENY_RAW; _b_fsr=$SANDBOX_FS_ROOT
    SANDBOX_HAS_ALLOW=0; SANDBOX_ALLOW=""; SANDBOX_DENY=""; SANDBOX_FS_ROOT=""
    do_self_bundle_sh "$_bundle_src" "$_bundle_out" "$_btgt" "$_b_ha" "$_b_al" "$_b_dn" "$_is_md" "$_b_fsr"
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      emit_json_result 1 "$RET" || exit 1
    else
      _bm=$RET
      mget "$_bm" "path"; vget _bp "$RET"
      mget "$_bm" "target"; vget _bt "$RET"
      printf 'Bundled standalone executable (%s): %s\n' "$_bt" "$_bp"
    fi
    exit 0
    ;;
  bootstrap)
    _bs_v=1
    [ "$SHIMU_JSON_OUT" -eq 1 ] && _bs_v=0
    do_self_bootstrap_sh "$_boot_path" "$_bs_v"
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      emit_json_result 1 "$RET" || exit 1
    fi
    exit 0
    ;;
  install)
    do_cli_install "$_install_dir" "$_pure_flag" "$_install_yes" "$_install_dry" "$_install_simple" "$_install_kernel_only"
    if [ "$ERR" -ne 0 ]; then
      if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
        emit_json_result 0 "$ERR_MSG"
      else
        printf 'shimu error: %s\n' "$ERR_MSG" >&2
      fi
      exit 1
    fi
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      emit_json_result 1 "$RET" || exit 1
    else
      _im=$RET
      if mget "$_im" "dry_run"; then
        vget _idry "$RET"
        [ "$_idry" = "1" ] && exit 0
      fi
      if mget "$_im" "cancelled"; then
        vget _ican "$RET"
        if [ "$_ican" = "1" ]; then
          printf 'Install cancelled. No changes were made.\n'
          exit 0
        fi
      fi
      mget "$_im" "script"; vget _is_p "$RET"
      printf 'Installed shimu script: %s\n' "$_is_p"
      if mget "$_im" "cc_shim"; then
        vget _icc_p "$RET"
        printf 'Installed zero-GCC C compiler: %s\n' "$_icc_p"
      fi
      if mget "$_im" "ftlc_shim"; then
        vget _ifl_p "$RET"
        printf 'Installed FTLC launcher: %s\n' "$_ifl_p"
      fi
      _has_nat=0
      if mget "$_im" "native"; then
        vtype _nt "$RET"
        if [ "$_nt" = "S" ]; then
          _has_nat=1
          vget _in_p "$RET"
          printf 'Compiled native binary: %s\n' "$_in_p"
        fi
      fi
      if mget "$_im" "distro_dir"; then
        vtype _ddt "$RET"
        if [ "$_ddt" = "S" ]; then
          vget _idd_p "$RET"
          printf 'Installed distro (base/ + ext/): %s\n' "$_idd_p"
        fi
      fi
      if mget "$_im" "run_shim"; then
        vtype _rst "$RET"
        if [ "$_rst" = "S" ]; then
          vget _irs_p "$RET"
          printf 'Installed runner shim: %s\n' "$_irs_p"
        fi
      fi
      if mget "$_im" "cleaned_files"; then
        vget _icln "$RET"
        if [ "$_icln" -gt 0 ] 2>/dev/null; then
          printf 'Removed %s stale file(s) from shadowed install directories.\n' "$_icln"
        fi
      fi
      if [ "$_has_nat" -eq 0 ] && [ "$_pure_flag" -eq 0 ]; then
        printf 'Tip: there is no native binary (no C compiler, or the compile failed) — use CC=shimu-cc for Stage-0 C0, or `shimu ext/ext.shimu install tcc` (Linux x86_64) / `install zig` for full C99.\n'
      fi
      if mget "$_im" "on_path"; then
        vget _iop "$RET"
        if [ "$_iop" = "0" ]; then
          if mget "$_im" "path_hint"; then
            vget _iph "$RET"
            printf 'Note: %s\n' "$_iph"
          else
            _id_only=${_is_p%/shimu}
            printf 'Note: %s is not in PATH. Add it to enable `#!/usr/bin/env shimu`:\n  export PATH="%s:$PATH"\n' "$_id_only" "$_id_only"
          fi
        fi
      fi
    fi
    exit 0
    ;;
  verify)
    do_cli_verify
    _vrc=$?
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
      if [ "$_vrc" -eq 0 ]; then
        emit_json_result 1 "$RET" || exit 1
      else
        _vm=$RET
        mget "$_vm" "method"; vget _vmeth "$RET"
        mget "$_vm" "expected"; vget _vexp "$RET"
        mget "$_vm" "actual"; vget _vact "$RET"
        emit_json_result 0 "verify failed ($_vmeth): expected $_vexp, actual $_vact"
      fi
    else
      _vm=$RET
      mget "$_vm" "method"; vget _vmeth "$RET"
      mget "$_vm" "expected"; vget _vexp "$RET"
      mget "$_vm" "actual"; vget _vact "$RET"
      if [ "$_vrc" -eq 0 ]; then
        printf 'shimu verify OK (%s: %s)\n' "$_vmeth" "$_vact"
      else
        printf 'shimu verify FAILED (%s)\n  expected: %s\n  actual  : %s\n' "$_vmeth" "$_vexp" "$_vact" >&2
      fi
    fi
    exit "$_vrc"
    ;;
  eval|print)
    _pf=0; [ "$_mode" = "print" ] && _pf=1
    cli_run_source "$_code" "$_is_check" "$_is_md" "$_pf"
    ;;
  file)
    if [ "$_is_update" -eq 1 ]; then
      if [ "$_is_md" -ne 1 ] || [ "$_is_check" -eq 1 ]; then
        printf 'shimu: --update requires --md <file.md>\n' >&2
        exit 2
      fi
      md_update_file_sh "$_file"
      [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
      if [ "$SHIMU_JSON_OUT" -eq 1 ]; then
        emit_json_result 1 "$RET" || exit 1
      else
        _um=$RET
        mget "$_um" "blocks"; vget _ub "$RET"
        mget "$_um" "updated"; vget _uu "$RET"
        printf 'Updated %s (%s blocks, %s outputs)\n' "$_file" "$_ub" "$_uu"
      fi
      proc_sup_cleanup_sh
      exit 0
    fi
    if [ ! -r "$_file" ] || [ -d "$_file" ]; then
      cli_fail_exit "cannot read file: $_file"
    fi
    read_file_exact "$_file"
    _file_src=$RET
    if [ "${#_file_src}" -ge 32768 ] && [ -t 2 ]; then
      printf 'shimu: warning: running %s (%d KB) in pure POSIX sh interpreter (slow); install native C binary with: shimu --install --yes\n' "$_file" $((${#_file_src} / 1024)) >&2
    fi
    script_path_push_sh "$_file"
    cli_run_source "$_file_src" "$_is_check" "$_is_md" 0
    ;;
  mcp)
    if [ ! -r "$_file" ] || [ -d "$_file" ]; then
      cli_fail_exit "cannot read file: $_file"
    fi
    read_file_exact "$_file"; _mcp_src=$RET
    if [ "$_is_check" -eq 1 ]; then
      check_syntax_and_exit "$_mcp_src" "$_is_md"
    fi
    script_path_push_sh "$_file"
    if [ "$_is_md" -eq 1 ]; then eval_markdown_doc "$_mcp_src"; else eval_program "$_mcp_src"; fi
    script_path_pop_sh
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    _mcp_val=$RET
    vtype _mcp_t "$_mcp_val"
    if [ "$_mcp_t" != "M" ]; then
      cli_fail_exit "--mcp: script must return a tools map or {\"tools\": map}"
    fi
    _mcp_tools=$_mcp_val; _mcp_opts=0
    if mget "$_mcp_val" "tools"; then
      _mcp_cand=$RET
      vtype _mcp_ct "$_mcp_cand"
      if [ "$_mcp_ct" = "M" ] && ! mget "$_mcp_cand" "handler"; then
        _mcp_env_ok=1
        eval "_mcp_mn=\$VM_$_mcp_val"; _mcp_mi=0
        while [ "$_mcp_mi" -lt "$_mcp_mn" ]; do
          eval "_mcp_mk=\$VMK_${_mcp_val}_${_mcp_mi}"
          case $_mcp_mk in tools|name|version) ;; *) _mcp_env_ok=0; break ;; esac
          _mcp_mi=$((_mcp_mi + 1))
        done
        if [ "$_mcp_env_ok" -eq 1 ]; then
          _mcp_tools=$_mcp_cand; _mcp_opts=$_mcp_val
        fi
      fi
    fi
    do_mcp_serve_sh "$_mcp_tools" "$_mcp_opts" "$ROOT_ENV"
    [ "$ERR" -ne 0 ] && cli_fail_exit "$ERR_MSG"
    proc_sup_cleanup_sh
    exit 0
    ;;
  stdin)
    read_stdin_all
    cli_run_source "$RET" "$_is_check" "$_is_md" 0
    ;;
  repl|auto)
    if [ "$_mode" = "repl" ] || { [ -t 0 ] && [ "$_is_md" -eq 0 ] && [ "$_is_check" -eq 0 ]; }; then
      printf 'shimu %s (runtime: sh, shell: %s) - :help for commands, Ctrl-D to exit\n' "$SHIMU_VERSION" "$CAP_SHELL"
      env_new "$ROOT_ENV"; _repl_env=$RET
      _repl_acc=""; _rp_dep=0; _rp_str=0; _rp_esc=0; _rp_dng=0
      while :; do
        if [ -n "$_repl_acc" ]; then printf '... '; else printf 'shimu[sh]> '; fi
        _rp_eof=0
        if ! IFS= read -r _line; then
          _rp_eof=1
          if [ -z "$_line" ]; then
            if [ -n "$_repl_acc" ]; then
              ERR=0; ERR_MSG=""; ERR_TRACE_N=0
              parse_program "$_repl_acc"
              if [ "$ERR" -ne 0 ]; then
                print_err_stderr "$ERR_MSG"
              else
                _rf=$RET; llen _rfn "$_rf"
                if [ "$_rfn" -gt 0 ]; then
                  _rfi=0; _rfv=$V_NIL
                  while [ "$_rfi" -lt "$_rfn" ]; do
                    lget _rfn_i "$_rf" "$_rfi"
                    eval_node "$_rfn_i" "$_repl_env"
                    [ "$ERR" -ne 0 ] && break
                    [ "$CTRL" -ne 0 ] && { rerr_stray_ctrl_sh; break; }
                    _rfv=$RET; _rfi=$((_rfi + 1))
                  done
                  if [ "$ERR" -ne 0 ]; then print_err_stderr "$ERR_MSG"
                  else v2s "$_rfv" 1 && printf '%s\n' "$RET" || print_err_stderr "$ERR_MSG"; fi
                fi
              fi
            fi
            break
          fi
        fi
        case $_line in *"$CR") _line=${_line%"$CR"} ;; esac
        str_trim_ws "$_line"; _rtrim=$RET
        if [ "$_rp_str" -eq 0 ] && [ "$_rtrim" = ":clear" ]; then
          _repl_acc=""; _rp_dep=0; _rp_str=0; _rp_esc=0; _rp_dng=0
          [ "$_rp_eof" -eq 1 ] && break
          continue
        fi
        if [ -z "$_repl_acc" ]; then
          if [ -z "$_rtrim" ]; then [ "$_rp_eof" -eq 1 ] && break; continue; fi
          case $_rtrim in
          :quit|:q) proc_sup_cleanup_sh; exit 0 ;;
          :help)
            printf '%s\n' \
              'REPL commands:' \
              '  :help       Show this help' \
              '  :caps       Show available capabilities (JSON)' \
              '  :env        List user-defined bindings in this session' \
              '  :clear      Clear pending multi-line input buffer' \
              '  :reset      Reset user-defined bindings in this session' \
              '  :quit, :q   Exit REPL'
            [ "$_rp_eof" -eq 1 ] && break
            continue ;;
          :caps)
            build_caps_map; val_to_json "$RET"; printf '%s\n' "$RET"
            [ "$_rp_eof" -eq 1 ] && break
            continue ;;
          :env)
            mkl; _rel=$RET; _rsi=1
            while [ "$_rsi" -le "$SYM_N" ]; do
              eval "if [ \"\${EB_${_repl_env}_${_rsi}+set}\" = set ]; then eval \"_rsn=\\\$SYM_NAME_${_rsi}\"; mks \"\$_rsn\"; lpush \"\$_rel\" \"\$RET\"; fi"
              _rsi=$((_rsi + 1))
            done
            llen _ren "$_rel"; _ri=1
            while [ "$_ri" -lt "$_ren" ]; do
              lget _rcv "$_rel" "$_ri"; vget _rcs "$_rcv"
              _rj=$((_ri - 1))
              while [ "$_rj" -ge 0 ]; do
                lget _rpv "$_rel" "$_rj"; vget _rps "$_rpv"
                if toml_str_gt_sh "$_rps" "$_rcs"; then
                  eval "VL_${_rel}_$((_rj + 1))=\$_rpv"
                  _rj=$((_rj - 1))
                else
                  break
                fi
              done
              eval "VL_${_rel}_$((_rj + 1))=\$_rcv"
              _ri=$((_ri + 1))
            done
            _reo="("; _ri=0
            while [ "$_ri" -lt "$_ren" ]; do
              lget _rcv "$_rel" "$_ri"; vget _rcs "$_rcv"
              [ "$_ri" -gt 0 ] && _reo="${_reo} "
              _reo="${_reo}${_rcs}"
              _ri=$((_ri + 1))
            done
            printf '%s)\n' "$_reo"
            [ "$_rp_eof" -eq 1 ] && break
            continue ;;
          :reset)
            env_new "$ROOT_ENV"; _repl_env=$RET
            [ "$_rp_eof" -eq 1 ] && break
            continue ;;
          :*)
            printf 'Unknown REPL command: %s (try :help)\n' "$_rtrim" >&2
            [ "$_rp_eof" -eq 1 ] && break
            continue ;;
          esac
        fi
        _repl_acc="${_repl_acc}${_line}${NL}"
        # Fast O(N) incremental scan of the newly read line only
        _rp_s=$_line
        while [ -n "$_rp_s" ]; do
          if [ "$_rp_str" -eq 1 ]; then
            if [ "$_rp_esc" -eq 1 ]; then
              _rp_s=${_rp_s#?}; _rp_esc=0; continue
            fi
            _rp_run=${_rp_s%%[\"\\]*}
            [ -n "$_rp_run" ] && _rp_s=${_rp_s#"$_rp_run"}
            [ -z "$_rp_s" ] && break
            _rp_r=${_rp_s#?}; _rp_c=${_rp_s%"$_rp_r"}; _rp_s=$_rp_r
            if [ "$_rp_c" = '\' ]; then _rp_esc=1
            elif [ "$_rp_c" = '"' ]; then _rp_str=0; _rp_dng=0
            fi
          else
            _rp_run=${_rp_s%%[\(\)\"\;\'\`\,@]*}
            if [ -n "$_rp_run" ]; then
              _rp_s=${_rp_s#"$_rp_run"}
              str_trim_ws "$_rp_run"
              [ -n "$RET" ] && _rp_dng=0
            fi
            [ -z "$_rp_s" ] && break
            _rp_r=${_rp_s#?}; _rp_c=${_rp_s%"$_rp_r"}; _rp_s=$_rp_r
            case $_rp_c in
            ';') break ;;
            '"') _rp_str=1; _rp_dng=0 ;;
            '(') _rp_dep=$((_rp_dep + 1)); _rp_dng=0 ;;
            ')') _rp_dep=$((_rp_dep - 1)); _rp_dng=0; [ "$_rp_dep" -lt 0 ] && break ;;
            "'"|'`'|',') _rp_dng=1 ;;
            '@') [ "$_rp_dng" -eq 0 ] && _rp_dng=0 ;;
            esac
          fi
        done
        if [ "$_rp_eof" -eq 0 ] && { [ "$_rp_str" -eq 1 ] || [ "$_rp_dep" -gt 0 ] || [ "$_rp_dng" -eq 1 ]; }; then continue; fi
        ERR=0; ERR_MSG=""; ERR_TRACE_N=0
        parse_program "$_repl_acc"
        _repl_acc=""; _rp_dep=0; _rp_str=0; _rp_esc=0; _rp_dng=0
        if [ "$ERR" -ne 0 ]; then
          print_err_stderr "$ERR_MSG"
        else
          _rf=$RET; llen _rfn "$_rf"
          if [ "$_rfn" -gt 0 ]; then
            _rfi=0; _rfv=$V_NIL
            while [ "$_rfi" -lt "$_rfn" ]; do
              lget _rfn_i "$_rf" "$_rfi"
              eval_node "$_rfn_i" "$_repl_env"
              [ "$ERR" -ne 0 ] && break
              [ "$CTRL" -ne 0 ] && { rerr_stray_ctrl_sh; break; }
              _rfv=$RET; _rfi=$((_rfi + 1))
            done
            if [ "$ERR" -ne 0 ]; then
              print_err_stderr "$ERR_MSG"
            else
              v2s "$_rfv" 1 && printf '%s\n' "$RET" || print_err_stderr "$ERR_MSG"
            fi
          fi
        fi
        [ "$_rp_eof" -eq 1 ] && break
      done
      printf '\n'
      proc_sup_cleanup_sh
      exit 0
    else
      read_stdin_all
      cli_run_source "$RET" "$_is_check" "$_is_md" 0
    fi
    ;;
  esac
}

main "$@"
