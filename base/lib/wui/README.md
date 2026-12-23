# `base/lib/wui/` - Event-Driven Local-Browser Desktop GUI Toolkit

A single `.shimu` script owns host logic (`fs/*`, `sqlite/*`, `proc/run`, `gfx/*`, `audio/*`, AI CLIs) while the user's browser renders the interface over an event-driven local WebSocket.

- **Compiled on demand:** the shared RFC 6455 HTTP/WebSocket bridge (`base/lib/websrv/websrv.c`) compiles into `~/.cache/shimu/websrv/` and is cached by SHA-256.
- **Event-driven:** bidirectional WebSocket push via a single-threaded C99 `poll()` loop (`WSAPoll()` on Windows).
- **No `innerHTML`:** closed widget vocabulary, enum-whitelisted CSS classes, strict `/asset/...` URL allowlists, focus-safe in-place DOM reconciliation, and keyed live Canvas/SVG widgets.

> **Lineage:** `wui` is the `shimu` reincarnation and desktop evolution of `mene` (Public Domain / The Unlicense), carrying forward its wire-JSON format, `no innerHTML` DOM reconciler, cool-neutral OKLCH design tokens, Canvas `timeseries`, pan/zoom SVG `netgraph`, and client-owned table sort/pagination, while adding desktop windowing, session-token security, in-memory `/asset/*` binary routes, `split`, `modal`, `tree` (`wui/fs-tree`), `image`, `sandbox`, keyboard shortcuts, and light/dark themes.

---

## Quickstart

```lisp
#!/usr/bin/env shimu
(import "base/lib/wui/wui.shimu" "wui")

(wui/app (map
  "title"  "Counter"
  "init"   (fn () (map "n" 0))
  "view"   (fn (m)
             (wui/card (map "title" "Counter")
               (wui/stat (map "label" "Clicks" "value" (get m "n") "tone" "ok"))
               (wui/row (map "gap" 8)
                 (wui/button (map "on" "inc" "kind" "primary") "+1")
                 (wui/button (map "on" "reset") "Reset"))))
  "update" (fn (ev m)
             (cond
               ((= (get ev "on") "inc")   (assoc m "n" (+ (get m "n") 1)))
               ((= (get ev "on") "reset") (assoc m "n" 0))
               (else m)))))
```

Run the bundled desktop workbench showcase:

```sh
./shimu base/lib/wui/examples/wui_workbench.shimu
```

Run headless over SSH (forward the printed port with `ssh -L`):

```sh
./shimu base/lib/wui/examples/wui_workbench.shimu --port 8787 --no-open --keep-alive
```

Run the self-test suite (including live end-to-end RFC 6455 WebSocket + security checks):

```sh
./shimu base/lib/wui/test_wui.shimu
```

---

## Widget Vocabulary (39 Closed Types)

All constructors return plain JSON-encodable `["type", {attrs?}, child*]` lists (`nil` children are skipped; lists of child nodes splice automatically):

| Category | Widgets |
| :--- | :--- |
| **Layout** | `wui/card`, `wui/row`, `wui/stack`, `wui/grid`, `wui/split` *(resizable 2-pane)*, `wui/tabs`, `wui/tab`, `wui/section`, `wui/divider`, `wui/spacer`, `wui/modal` *(Escape/backdrop closable)* |
| **Display** | `wui/text`, `wui/heading`, `wui/badge`, `wui/stat`, `wui/kv`, `wui/table` *(client-owned sort/pagination)*, `wui/chart`, `wui/progress`, `wui/breakdown`, `wui/log` *(sticky-bottom follow)*, `wui/code` *(copy button)*, `wui/alert`, `wui/tree` + `wui/fs-tree` *(host filesystem browser)*, `wui/image` *(`/asset/*` or base64 data URI)*, `wui/sandbox` *(origin-isolated `<iframe sandbox="allow-scripts">`)*, `wui/markdown` *(zero-`innerHTML` GFM prose + tables + code blocks)*, `wui/link` + `wui/download` *(safe links & browser Save-As downloads)* |
| **Monitoring** | `wui/gauge` *(270° radial arc)*, `wui/metric` *(big value + delta + sparkline)*, `wui/timeseries` *(streaming Canvas + LTTB + hover crosshair)*, `wui/netgraph` *(pan/zoom SVG topology)* |
| **Controls** | `wui/button` *(with optional `confirm`)*, `wui/form`, `wui/field` *(supports `on` on change AND debounced live `on_input` + `debounce_ms`)*, `wui/select`, `wui/checkbox`, `wui/submit`, `wui/file-drop` *(drag-and-drop / click-to-browse streaming binary upload via `POST /upload`)* |

## Runtime API & Headless Testing

- `(wui/app spec)`: launches `websrv` on `127.0.0.1:0` (or `"port"`), opens a frameless Chromium/Chrome/Brave/Edge `--app=URL` window (fallback: `ui/open`), runs the event-driven WebSocket loop, and auto-exits after the last window closes (`grace_ms` default `2000` ms so browser reloads never kill the app; pass `"keep_alive" true` to stay resident).
- `(wui/driver spec)`: pure-data headless MVU driver (`render`, `dispatch`, `tick`, `model`, `tree`, `toasts`, `assets`, `theme`, `closed?`) for instant unit tests with zero browser or sockets.
- **Session side effects** (usable inside `init`, `update`, `tick` in both `wui/app` and `wui/driver`):
  - `(wui/push! [tree-or-model])`: immediate WebSocket broadcast mid-handler
  - `(wui/toast! text [level])`: notification toast (`"info"|"ok"|"warn"|"error"`)
  - `(wui/theme! "dark"|"light")`: live OKLCH theme switch
  - `(wui/meta! opts)`: update window title, subtitle, or keyboard `shortcuts`
  - `(wui/asset! "/asset/name" mime bytes-or-str)`: publish/update in-memory binary or text routes (e.g. `(gfx/to-bmp fb)`, WAV audio, or sandboxed `wasm32`/Canvas islands)
  - `(wui/sandbox-send! id payload)`: send a JSON message over the Cartridge Bus into a mounted `(wui/sandbox (map "id" id "on" ev-name "src" "/asset/..."))` iframe (received as `{wui:"in", payload}`; the sandbox emits back via `window.parent.postMessage({wui:"out", payload}, "*")`)
  - `(wui/data-uri mime bytes-or-str)`: inline base64 data URI helper
  - `(wui/shutdown! [message])`: cleanly close browser UI and exit

## Security Model

- Binds `127.0.0.1:0` by default (ephemeral OS-assigned port, loopback only).
- Generates a 128-bit random session token (`crypto/random-bytes 16`). `/auth?t=<token>` verifies in constant time, sets `HttpOnly; SameSite=Strict; Path=/` cookie, and 302-redirects to `/` so the token leaves the URL bar immediately.
- Validates `Host` header on every HTTP request (blocks DNS rebinding) and validates `Origin` header on `/ws` upgrades (blocks cross-site WebSocket hijacking).
- Serves static files with `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, rejecting `..`, `\`, NUL bytes, and non-regular files.
- `wui/image` accepts only `/asset/...` or `data:image/...;base64,...`; `wui/sandbox` accepts only `/asset/...` and runs inside `<iframe sandbox="allow-scripts">` (opaque origin: zero access to parent DOM, cookies, or WebSocket).
