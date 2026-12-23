# `base/lib/webapp/` — Local Web-App Host for Shimu

`base/lib/webapp/` is Shimu's general, domain-agnostic local HTML/CSS/JS application host (peer to `base/lib/wui/`).
While `base/lib/wui/` provides declarative dashboard widgets, `base/lib/webapp/` gives any Shimu application full HTML/CSS/JS visual and interactive design power over a tiny zero-dependency browser SDK (`/shimu.js`), backed by the shared C99 HTTP + RFC 6455 WebSocket server (`base/lib/websrv/websrv.c`) and registered in the general Shimu background process table (`base/lib/proc/`).

## Features

- **Same app source in standalone or brokered mode:**
  - **Standalone trusted local apps:** direct WebSocket (`/ws`), streaming `POST /upload`, full access to Shimu host APIs.
  - **Brokered jailed apps (`--ipc-fds 3,4`):** automatically speaks the host broker's `"webapp"` IPC protocol so any host broker can mount the app's assets inside an opaque sandboxed iframe (`<iframe sandbox="allow-scripts allow-forms">`).
- **Browser SDK (`/shimu.js`, JSON-RPC 2.0):**
  - `await shimu.call(method, params, { signal, timeoutMs })` — JSON-RPC 2.0 request/response (`{"jsonrpc":"2.0","id",...}`)
  - `const off = shimu.on(event, fn)` — JSON-RPC 2.0 notifications (no `id`) for server-pushed events
  - `await shimu.upload(file, { onprogress })`
  - `await shimu.open(url)`
- **Detached background execution by default:**
  - Running a `webapp/main` app detaches cleanly into its own OS session (`setsid` / `DETACHED_PROCESS`), waits race-free for `SYNCED` + `READY <url>`, opens the browser, prints the URL, and returns your shell prompt immediately.
  - Idempotent single-instance reopen if the same app is already live (`--new` forces a second instance; `--fg` stays attached with `<50ms` Ctrl-C exit).
- **Managed uniformly with all other background Shimu programs:**
  - Uses `base/lib/proc/` (`~/.shimu/run/`): manage running webapps alongside daemons, WUI windows, and background scripts with `shimu -x ps`, `shimu -x open`, `shimu -x stop`, and `shimu -x logs`.
