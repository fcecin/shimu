# `base/lang/` - Preserved Languages Running Inside `shimu`

Single-file language runtimes written in `shimu` that run across Linux, macOS, Windows, and the browser. *(Binary-cartridge VMs live in [`base/vm/`](../vm/README.md).)*

| Directory | Era | Preserved Language | Included Public-Domain Example |
| :--- | :--- | :--- | :--- |
| [`base/lang/tcl/`](tcl/README.md) | 1988–2024 | **Tcl 8.5 / 8.6 / 9.0 + Live `shimu/Tcl/Tk` + Don Libes' Expect** | Version-compatibility demo, live interactive 1995 Tcl/Tk Paint & Counter apps (Wayland/X11/Cocoa/Win32/Web/SSH TTY), live `expect` subprocess dialogue |
| [`base/lang/js/`](js/README.md) | 1995–2024 | **Node.js & ECMAScript (ES3 / ES5 / ES6+, CJS / ESM, `npm`, `nvm`)** | ECMA-262 coercion parity suite, CJS/ESM demos, `package.json` script runner |
| [`base/lang/arexx/`](arexx/README.md) | 1979 / 1987 | **Commodore Amiga ARexx 1.15 & IBM VM/CMS REXX** | Amiga custom chips + `PARSE` + `PROCEDURE EXPOSE` demo |
| [`base/lang/basic/`](basic/README.md) | 1975–1982 | **Classic Microsoft BASIC / C64 BASIC V2** | Playable 1978-style *Lunar Lander* (`.bas`) |
| [`base/lang/dcl/`](dcl/README.md) | 1977 | **DEC VAX/VMS DCL** (`.COM` procedures + `F$*` lexicals) | VAX-11/780 system audit `.COM` procedure |
| [`base/lang/hypertalk/`](hypertalk/README.md) | 1987 | **Apple HyperCard HyperTalk** (Mac System 6) | Multi-card stack with 1-bit monochrome Mac HTML export |

Run all language self-tests:
```sh
for t in base/lang/*/test_*.shimu; do ./shimu "$t"; done
```
