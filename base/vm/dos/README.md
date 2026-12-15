# `base/vm/dos/` - Real-Mode MS-DOS `.COM` Machine

A compact real-mode 16-bit x86 MS-DOS `.COM` machine running on `shimu`'s zero-library `gfx/*` display stack (Wayland, X11, macOS Cocoa, Windows Win32, Localhost Web, 24-bit ANSI SSH TTY, and Headless) - no DOSBox, no `libwayland`, no `libX11`, no SDL.

## What's emulated

- **16-bit Real-Mode 8086/186 CPU** (+ key 386 near `Jcc`, `IMUL`, `MOVZX`/`MOVSX`, undocumented `SALC 0xD6`) in strict zero-library ISO C99 ([`dos_cpu.c`](dos_cpu.c)), compiled on demand and cached by [`dos.shimu`](dos.shimu).
- **1 MiB flat memory + authentic PSP** (`.COM` loaded at `CS:0100`, `INT 20h` at `CS:0000`, 18.2 Hz BIOS tick counter at `0040:006C`, real 8×8 IBM VGA ROM BIOS font at `F000:FA6E`).
- **VGA Mode 13h (`320×200×256` at `0xA000:0000`) & Mode 03h (`80×25` color text at `0xB800:0000`)** with real hardware 6-bit VGA DAC palette ports (`0x3C7`/`0x3C8`/`0x3C9`), vertical retrace port (`0x3DA`), and nearest-neighbor integer scaling (`--scale 3` -> `960×600`).
- **Real input hardware**: 8042 XT keyboard scancode FIFO (`0x60`/`0x64`) + BIOS `INT 16h` + **MS-DOS Mouse Driver (`INT 33h`)** + DOS `INT 21h`.
- **Live 22050 Hz PCM Audio (Zero External Libraries)**: real-time PC Speaker PIT Channel 2 (`0x42`/`0x43`/`0x61`) + **4-channel AdLib OPL2-style FM synthesizer** (`0x388`/`0x389`) driven directly by the `.COM` binary's `OUT` instructions - native Linux (`paplay`/`pw-cat`/`aplay`), macOS (`dlopen` CoreAudio `AudioQueue`, zero `-framework`), Windows (`LoadLibraryA("winmm.dll")` `waveOut*`, zero `-lwinmm`), and offline Browser **WebAudio** ([`dos_web.html`](dos_web.html)).
- **Offline Browser Player ([`dos_web.html`](dos_web.html))**: single plain-text zero-dependency HTML5 + Canvas + WebAudio machine running the exact same bundled `.COM` binaries (or any drag-and-dropped `.COM` file) in Chrome, Firefox, and WebKit - verified bit-identical across all three browser engines.
- **Bundled 2-pass Intel-syntax x86 `.COM` assembler** ([`asm86.shimu`](asm86.shimu)) in pure `shimu`.

## Bundled `.COM` Programs

Every `.COM` binary in [`demos/`](demos/) is assembled straight from its `.asm` source with [`asm86.shimu`](asm86.shimu):

- **[`demos/solstice.com`](demos/solstice.asm)**: ***SOLSTICE*** (under 4 KB): 4-part VGA Mode 13h intro (Midnight Sky, Starfield, Aurora Ribbons & 2× Sine Scroller; Twilight Velvet Plasma with hardware DAC cycling; Swirling Glacier Tunnel with depth fog; Midnight Embers) set to a 4-channel AdLib FM soundtrack. (`Space`/Arrows jump parts, Mouse interacts in every part, `Esc` exits.)
- **[`demos/fire256.com`](demos/fire256.asm)**: **253-byte** Mode 13h cellular fire + interactive `INT 33h` mouse sparks.
- **[`demos/crt_test.com`](demos/crt_test.asm)**: Interactive 60 FPS Mode 13h clickability, multi-key (`WASD`/Arrows + `Space`), right-click paint trails, AdLib SFX, and frame-pacing stress test.
- **[`demos/greetz80.com`](demos/greetz80.asm)**: Classic `80×25` color DOS text-mode NFO (`INT 21h AH=09h` + `0xB800:0000`).

## Quick start

```sh
# Launch SOLSTICE (4-part VGA Mode 13h intro + live 4-channel AdLib FM music)
./shimu base/vm/dos/dos.shimu base/vm/dos/demos/solstice.com

# Launch the 60 FPS Mode 13h Mouse + Multi-Key CRT Crispness Test
./shimu base/vm/dos/dos.shimu base/vm/dos/demos/crt_test.com

# Launch the 253-byte Mode 13h Fire intro (or run over SSH with --backend tty)
./shimu base/vm/dos/dos.shimu base/vm/dos/demos/fire256.com
./shimu base/vm/dos/dos.shimu --backend tty --no-audio base/vm/dos/demos/solstice.com

# Re-assemble any .asm into a real MS-DOS .COM binary
./shimu base/vm/dos/asm86.shimu base/vm/dos/demos/solstice.asm -o /tmp/solstice.com

# Or open the 100% offline browser player (Chrome / Firefox / WebKit + live WebAudio FM!)
#   open base/vm/dos/dos_web.html

# Run the automated self-test suite
./shimu base/vm/dos/test_dos.shimu
```

Want to run classic real-mode `.COM` intros from the wild? Grab public-domain 256-byte MS-DOS `.COM` intros from [sizecoding.org](https://www.sizecoding.org/) or [Pouët](https://www.pouet.net/) and pass them straight to `./shimu base/vm/dos/dos.shimu intro.com`.
