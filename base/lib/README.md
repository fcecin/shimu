# `base/lib/` - First-Party Libraries on `shimu`

Zero-dependency libraries bundled with `shimu` - graphics and UI toolkits built directly on `gfx/*` and `audio/*`, plus system facades like the local AI device multiplexer.

| Library | Spec / Toolkit | Era | What's inside |
| :--- | :--- | :--- | :--- |
| [`base/lib/tk/`](tk/README.md) | **shimu/Tk** | 1995 | Pure-`shimu` Motif/Tk GUI toolkit (`frame`, `label`, `button`, `checkbutton`, `entry`, `scale`, `text`, `canvas`, `pack`, `grid`, `bind`, `after`) powering both native `shimu/Tk` apps and live `shimu/Tcl/Tk`. |
| [`base/lib/bgi/`](bgi/README.md) | **BGI (`graphics.h`)** | 1987–1992 | Classic 16-color EGA/VGA Borland Graphics Interface (`bgi.shimu` - `initgraph`, `bar3d`, hatched `setfillstyle`, `fillellipse`, `fillpoly`, scanline `floodfill`, `getimage`/`putimage` `COPY_PUT`/`XOR_PUT`). |
| [`base/lib/opengl/`](opengl/README.md) | **OpenGL 1.1 + GLU + GLUT** | 1992–1997 | Zero-header, zero-Mesa, zero-`libGL` immediate-mode 3D & 2D pipeline (`glBegin`/`glVertex`, Z-buffer, Blinn-Phong lighting, fog, texture mapping, `glOrtho` 2D sprites, and the Utah Teapot via `glut/solid-teapot`) with live **zero-header Vulkan 1.0 GPU acceleration** + C99 software fallback. |
| [`base/lib/ai/`](ai/README.md) | **AI Device Multiplexer** | - | Probes and routes local AI extensions (`ext/ai/*` - `claude`, `codex`, `agy`, plus custom devices) behind one generic facade (`ai/probe`, `ai/route`, `ai/ask`, `ai/fanout`) with effort/budget caps and SHA-256 caching. |
| [`base/lib/cli/`](cli/README.md) | **Declarative CLI Parser** | - | Pure-core (`--allow ""`-safe) schema-driven argument & subcommand parser (`cli/parse`, `cli/parse!`, `cli/help`, `cli/subcommand`) with typed flags, bounds, choices, short clustering, `--no-*`, and aligned help text. |
| [`base/lib/wui/`](wui/README.md) | **shimu/wui (Web UI)** | - | Event-driven local-browser desktop GUI toolkit (reincarnation & evolution of `mene`): 39 declarative zero-`innerHTML` widgets, focus-safe DOM reconciler, live Canvas `timeseries` & SVG `netgraph`, `split`/`modal`/`tree`/`image`/`sandbox`/`markdown`/`link`/`file_drop`, debounced `on_input`, C99 zero-polling RFC 6455 WebSocket + streaming upload/download bridge (`wui_srv.c`), and headless `wui/driver`. |

---

> **Clean-room & trademark notice:** Every toolkit in `base/lib/` is an independent clean-room implementation written from scratch with zero original vendor source code or binary assets. *Borland* and *BGI* are trademarks of Embarcadero Technologies / Idera; *Silicon Graphics (SGI)*, *IRIX*, *OpenGL*, and *Vulkan* are trademarks of their respective owners (Hewlett Packard Enterprise / Khronos Group). This project is not affiliated with or endorsed by any of them.
