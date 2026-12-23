# `base/lib/` - First-Party Libraries on `shimu`

First-party libraries bundled with `shimu`: pure-Shimu graphics/UI/CLI toolkits built directly on `gfx/*` and `audio/*`, a C99 local loopback HTTP/WebSocket host (`websrv`, compiled on demand with a local C compiler), and optional CES/Lichen networking layers (which use `cesh` installed via `shimu -x ext install cesh`).

| Library | Spec / Toolkit | Era | What's inside |
| :--- | :--- | :--- | :--- |
| [`base/lib/tk/`](tk/README.md) | **shimu/Tk** | 1995 | Pure-`shimu` Motif/Tk GUI toolkit (`frame`, `label`, `button`, `checkbutton`, `entry`, `scale`, `text`, `canvas`, `pack`, `grid`, `bind`, `after`) powering both native `shimu/Tk` apps and live `shimu/Tcl/Tk`. |
| [`base/lib/bgi/`](bgi/README.md) | **BGI (`graphics.h`)** | 1987–1992 | Classic 16-color EGA/VGA Borland Graphics Interface (`bgi.shimu` - `initgraph`, `bar3d`, hatched `setfillstyle`, `fillellipse`, `fillpoly`, scanline `floodfill`, `getimage`/`putimage` `COPY_PUT`/`XOR_PUT`). |
| [`base/lib/opengl/`](opengl/README.md) | **OpenGL 1.1 + GLU + GLUT** | 1992–1997 | Zero-header, zero-Mesa, zero-`libGL` immediate-mode 3D & 2D pipeline (`glBegin`/`glVertex`, Z-buffer, Blinn-Phong lighting, fog, texture mapping, `glOrtho` 2D sprites, and the Utah Teapot via `glut/solid-teapot`) with live **zero-header Vulkan 1.0 GPU acceleration** + C99 software fallback. |
| [`base/lib/ai/`](ai/README.md) | **AI Device Multiplexer** | - | Probes and routes local AI extensions (`ext/ai/*` - `claude`, `codex`, `agy`, `ces`, plus custom devices) behind one generic facade (`ai/probe`, `ai/route`, `ai/ask`, `ai/fanout`) with effort/budget caps and SHA-256 caching. |
| [`base/lib/ces/`](ces/README.md) | **CES Client, Pilot & App Broker** | - | No-signup prepaid CES client (`shimu -x ces`), 80-col terminal cockpit (`hud.shimu`), background `pilot.shimu`, multi-hop routing, signed `/k/` heads, `/c/` commons, Compute Services, and jailed `shimu-ces-app/v1` app broker (requires `cesh`). |
| [`base/lib/lichen/`](lichen/README.md) | **Lichen P2P Swarms & Protocols** | - | Zero-address P2P file swarms (`lichen:c1:`), collaborative archives, and CES-hosted Lua organelles (`beam_v1` pipes, `room_v1`, `mailbox_v1` parcels, `queue_v1`) with MCP tools and offline `lichen sim` (requires `cesh`). |
| [`base/lib/cli/`](cli/README.md) | **Declarative CLI Parser** | - | Pure-core (`--allow ""`-safe) schema-driven argument & subcommand parser (`cli/parse`, `cli/parse!`, `cli/help`, `cli/subcommand`) with typed flags, bounds, choices, short clustering, `--no-*`, and aligned help text. |
| [`base/lib/jsonrpc/`](jsonrpc/README.md) | **JSON-RPC 2.0 Primitive** | - | Zero-dependency JSON-RPC 2.0 codec & IPC helper (`request`, `notify`, `result`, `error-resp`, `parse-request`, `parse-response`, `ipc-call`; single-message framing) shared across `webapp` (`/shimu.js`) and jailed CES `app/ipc` brokers. |
| [`base/lib/proc/`](proc/README.md) | **shimu/proc (Background Processes)** | - | General Shimu background-process registry & launcher (`~/.shimu/run/`) powering `shimu -x ps`, `shimu -x bg`, `shimu -x stop`, `shimu -x logs`, and `shimu -x open` uniformly across webapps, WUI windows, daemons, and detached scripts (with PID-reuse protection). |
| [`base/lib/websrv/`](websrv/websrv.shimu) | **Shared HTTP/WS Server & Detach** | - | Zero-dependency ISO C99 event-driven HTTP + RFC 6455 WebSocket + streaming upload server (`websrv.c`), per-asset & prefix CSP policies, `SYNC` barrier, single-use `/auth` with port-scoped cookies, `<10ms` self-pipe `SIGINT`/`SIGTERM` shutdown, and portable `--detach` session helper shared by `wui`, `webapp`, and `proc`. |
| [`base/lib/webapp/`](webapp/README.md) | **shimu/webapp (Local Web-App Host)** | - | First-class domain-agnostic HTML/CSS/JS local app host ("Electron minus Chromium"): zero-dep `/shimu.js` browser SDK (`call`, `on`, `upload`, `open`), background-detached launch by default, and standalone + brokered IPC modes. |
| [`base/lib/wui/`](wui/README.md) | **shimu/wui (Web UI)** | - | Event-driven local-browser desktop GUI toolkit (reincarnation & evolution of `mene`): 39 declarative zero-`innerHTML` widgets, focus-safe DOM reconciler, live Canvas `timeseries` & SVG `netgraph`, `split`/`modal`/`tree`/`image`/`sandbox`/`markdown`/`link`/`file_drop`, debounced `on_input`, built on `base/lib/websrv/`, and headless `wui/driver`. |

### Choosing `wui` vs `webapp` (both run on `websrv`)

- Pick **`wui`** when you want to stay 100% in Shimu Lisp: declarative widgets, zero HTML/CSS/JS files to maintain, and headless `wui/driver` unit tests (e.g., `shimu -x ces ui` cockpit, admin panels, data dashboards).
- Pick **`webapp`** when you want full custom HTML/CSS/JS UX (rich editors, canvas/SVG interactivity, custom styling) with `/shimu.js` RPC/uploads over `websrv` (e.g., `apps/blog/`).
- Both share the same `websrv.c` loopback HTTP/WebSocket host, single-use `/auth` cookie exchange, CSP policies, and `shimu -x ps|stop|logs|open` background lifecycle.

---

> **Clean-room & trademark notice:** Every toolkit in `base/lib/` is an independent clean-room implementation written from scratch with zero original vendor source code or binary assets. *Borland* and *BGI* are trademarks of Embarcadero Technologies / Idera; *Silicon Graphics (SGI)*, *IRIX*, *OpenGL*, and *Vulkan* are trademarks of their respective owners (Hewlett Packard Enterprise / Khronos Group). This project is not affiliated with or endorsed by any of them.
