# `base/lib/bgi/` - Borland Graphics Interface (BGI `graphics.h`, 1987)

A clean-room pure `shimu` implementation of the classic **Borland Graphics Interface (`graphics.h`)** running across Wayland, X11, macOS Cocoa, Windows Win32, Browser Studio, SSH TTY, and Headless via `gfx/*`:

- **[`bgi.shimu`](bgi.shimu)**: **Borland Graphics Interface (`graphics.h`, 1987)**: authentic 16-color EGA/VGA palette (`VGAHI` `640×480`, `EGAHI` `640×350`, `CGA` `320×200`), `initgraph`/`closegraph`, hatched/slash/dot `setfillstyle`, `bar`/`bar3d`, `circle`/`ellipse`/`fillellipse`, `drawpoly`/`fillpoly`, scanline `floodfill`, `outtextxy`, and `getimage`/`putimage` (`COPY_PUT`, `XOR_PUT`, `OR_PUT`, `AND_PUT`, `NOT_PUT`).

## Quick start

```sh
# Launch the classic 640x480x16 Borland BGIDEMO showcase
./shimu base/lib/bgi/examples/bgidemo.shimu

# Run over SSH in any 24-bit terminal
./shimu base/lib/bgi/examples/bgidemo.shimu --backend tty

# Run the automated self-test suite
./shimu base/lib/bgi/test_bgi.shimu
```

---

> **Clean-room & trademark notice:** This is an independent clean-room reimplementation of the classic BGI API written from scratch in `shimu` with zero original Borland source code, `.BGI` driver binaries, or `.CHR` font files. *Borland* and *BGI* are trademarks of Embarcadero Technologies / Idera. Not affiliated with or endorsed by Borland or Embarcadero.
