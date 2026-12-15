# `shimu/Tk` - Zero-Install 1995 Motif/Tk GUI Toolkit on `gfx/*`

**`shimu/Tk`** ([`base/lib/tk/tk.shimu`](tk.shimu)) renders 1995-style beveled Motif/Tk widgets (`frame`, `label`, `button`, `checkbutton`, `entry`, `scale`, `text`, `canvas`, `pack`, `grid`, `bind`, `after`) directly onto `shimu`'s `gfx/*` pixel framebuffers and unified mouse/keyboard event layer.

That means **the exact same `shimu/Tk` app - and every `shimu/Tcl/Tk` script in [`base/lang/tcl/`](../../lang/tcl/README.md) - runs live on**:

| Backend | How it works (zero external GUI libraries) |
| :--- | :--- |
| **`wayland`** | Raw Wayland binary wire protocol (`wl_shm` + `SCM_RIGHTS` + `xdg_toplevel` + `wl_seat` pointer/keyboard) over `$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY` - zero `libwayland-client` |
| **`x11`** | Raw X11 wire protocol + `.Xauthority` `MIT-MAGIC-COOKIE-1` + chunked `PutImage` over `/tmp/.X11-unix/X*` or TCP - zero `libX11` |
| **`cocoa`** | Pure ISO C99 `dlopen` + `objc_msgSend` (`NSWindow` + `NSImageView` + `CGImage` + `NSEvent`) - zero Objective-C, zero `-framework Cocoa`, zero Xcode |
| **`win32`** | Native Win32 GDI (`CreateWindowExA` + `StretchDIBits` + `PeekMessageA`) in both C99 and stock Windows `.NET` P/Invoke (`shimu.cmd --win-native`) |
| **`tty`** | 24-bit ANSI truecolor half-blocks (`▀`) + `tty/with-raw` SGR mouse clicks/drags + Kitty keyboard - **live clickable Tk GUIs over SSH** |
| **`web`** | Built-in localhost HTTP canvas + live BMP frame stream + chromeless `--app=` window fallback |
| **`browser`** | Native HTML5 `<canvas>` `putImageData` inside `shimu.html` Offline Browser Studio |
| **`headless`** | Deterministic virtual window + `gfx/push-event` for automated GUI tests in CI + static `--html-out` export |

## Quick start

```sh
# 1. Live interactive 1995 Paint App (opens real Wayland / X11 / Cocoa / Win32 window!)
./shimu base/lib/tk/examples/paint.shimu

# 2. Force a specific backend (e.g. X11, Web, or live clickable Tk over SSH in your terminal!)
./shimu base/lib/tk/examples/paint.shimu --backend x11
./shimu base/lib/tk/examples/paint.shimu --backend web
./shimu base/lib/tk/examples/paint.shimu --backend tty

# 3. Live Widget Showcase (label, button, entry, checkbutton, scale, canvas, pack, grid)
./shimu base/lib/tk/examples/counter_form.shimu

# 4. Run the headless GUI self-test suite:
./shimu base/lib/tk/test_tk.shimu
```

## Minimal native `shimu/Tk` example

```lisp
(load "base/lib/tk/tk.shimu")
(def n 0)
(tk/title "shimu/Tk Counter")
(tk/set-var "msg" "Clicks: 0")
(tk/label  ".l" (map "textvariable" "msg"))
(tk/button ".b" (map "text" "+1" "command" (fn (_) (set! n (+ n 1)) (tk/set-var "msg" (str "Clicks: " n)))))
(tk/pack (list ".l" ".b") (map "side" "top"))
(tk/mainloop)
```
