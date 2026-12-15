# `base/lang/tcl/` - `shimu/Tcl/Tk` & Expect (Live in Pure `shimu`)

John Ousterhout's **Tcl** (1988), **Tk** (1991), and Don Libes' **Expect** (1990) implemented as plain-text `.shimu` scripts across Linux, macOS, Windows, and the browser.

## What's preserved

- **[`tclsh.shimu`](tclsh.shimu)**: Full Dodekalogue (12-rule) parser, recursive-descent `expr`, `proc` with defaults/`args`/`upvar`/`uplevel`/`global`, lists, dicts, arrays, strings, regex, `format`, `switch`, `apply`, `catch`/`try`, `open`/`read`/`gets`/`close`, `exec`, `after`, `vwait`, and live version-compatibility switching:
  - **[`tcl85.shimu`](tcl85.shimu)** (`--compat 8.5`): Tcl 8.5.19 (`010 == 8`, no `lmap`, no `try`, no `string cat`)
  - **[`tcl86.shimu`](tcl86.shimu)** (`--compat 8.6`): Tcl 8.6.15 LTS (`010 == 8`, adds `lmap`, `try`/`on`/`trap`/`finally`, `string cat`)
  - **[`tcl90.shimu`](tcl90.shimu)** (`--compat 9.0`): Tcl 9.0.1 (TIP 114 `010 == 10`, `0o10 == 8`, TIP 629 `lseq`, TIP 602 `~` disabled)
- **[`wish.shimu`](wish.shimu)** (`package require Tk`) - Live **shimu/Tcl/Tk** backed directly by [`base/lib/tk/tk.shimu`](../../lib/tk/tk.shimu) and `shimu`'s zero-library `gfx/*` stack. Runs authentic 1995 beveled Motif/Tk GUIs (`frame`, `label`, `button`, `checkbutton`, `entry`, `scale`, `text`, `canvas`, `pack`, `grid`, `wm`, `bind` with `%x %y %X %Y %b %K %A %W`, `-variable`/`-textvariable`, `after`, `vwait`, `winfo`, `destroy`) **live** on:
  - **Wayland** (raw wire protocol, zero `libwayland`)
  - **X11** (raw wire protocol, zero `libX11`)
  - **macOS Cocoa** (pure C99 `dlopen` + `objc_msgSend`, zero Xcode)
  - **Windows Win32 / stock `.NET`**
  - **Localhost Web** (`--backend web` - opens a live `<canvas>` tab)
  - **24-bit ANSI TTY + SGR Mouse** (`--backend tty` - real mouse clicks and drags over SSH!)
  - **Headless** (`--backend headless`) and static **HTML5/SVG** export (`--html-out app.html`)
- **[`expect.shimu`](expect.shimu)** (`package require Expect`) - Real interactive OS process automation (`spawn`, `expect` with glob/`-ex`/`-re`/`timeout`/`eof`/`exp_continue`, `send`, `close`, `wait`) powered directly by `shimu`'s built-in `proc/spawn` engine.

## Quick start

```sh
# Pop open a LIVE interactive 1995 Tcl/Tk paint app on your desktop (Wayland/X11/Cocoa/Win32)
./shimu base/lang/tcl/wish.shimu base/lang/tcl/examples/paint_tk.tcl

# Run the exact same Tcl/Tk GUI inside a terminal or over SSH with real mouse clicks & drags!
./shimu base/lang/tcl/wish.shimu --backend tty base/lang/tcl/examples/paint_tk.tcl

# Or serve it to a local browser tab, or export a static HTML5/SVG snapshot
./shimu base/lang/tcl/wish.shimu --backend web base/lang/tcl/examples/paint_tk.tcl
./shimu base/lang/tcl/wish.shimu --html-out /tmp/tk_app.html base/lang/tcl/examples/counter_tk.tcl

# Compare Tcl 8.5, 8.6, and 9.0 side by side
./shimu base/lang/tcl/tcl85.shimu base/lang/tcl/examples/versions.tcl
./shimu base/lang/tcl/tcl86.shimu base/lang/tcl/examples/versions.tcl
./shimu base/lang/tcl/tcl90.shimu base/lang/tcl/examples/versions.tcl

# Run real Don Libes Expect against a live subprocess
./shimu base/lang/tcl/expect.shimu base/lang/tcl/examples/chat_expect.exp

# Run the full Tcl + live Tcl/Tk + Expect self-test suite
./shimu base/lang/tcl/test_tcl.shimu
```
