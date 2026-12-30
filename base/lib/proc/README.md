# `base/lib/proc/` — General Shimu Background Process Manager

Plain-process registry and background launcher (`~/.shimu/run/`) for **every** background Shimu program — webapps, WUI windows, headless daemons (e.g. CES daemon, MCP servers), or arbitrary scripts launched with `shimu -x bg`.

Zero central daemon, zero app-type lock-in, zero interpreter opinions, zero new `shimu-*` binaries — exposed as ordinary `base/cmd/` commands resolved via `(cmd/resolve)` and `shimu -x`:

```sh
shimu -x ps                           # list all running Shimu background processes
shimu -x bg my_watcher.shimu [args]   # launch any Shimu script detached in the background
shimu -x logs my_watcher [-n 50]      # view log output
shimu -x open blog                    # open browser tab (for web/WUI processes)
shimu -x stop my_watcher              # stop cleanly (TERM -> KILL, PID-reuse safe)
shimu -x stop --all                   # stop all running Shimu background processes
```

## How It Works

Each running background Shimu process writes a `0600` JSON record to `~/.shimu/run/<name>-<pid>.json` recording `id`, `app`, `kind` (`webapp | wui | daemon | script | app`), `pid`, `boot_id`, Linux `/proc/<pid>/stat` `proc_start`, `started_s`, `log`, and optional `url` / `port` / `info`.

Every `ps` / `find` / `stop` verifies PID liveness + `boot_id` + `proc_start` + Shimu cmdline before acting, automatically pruning stale records without risking PID-reuse false kills.
