# `base/vm/` - Preserved Binary Machines on `shimu`

Standalone virtual machines running real unmodified historical binaries directly on `shimu`'s zero-library `gfx/*` pixel framebuffers, mouse/keyboard events, and audio stack - keeping `shimu.cmd` itself lean and generic.

| Directory | Era | Machine | Included Public-Domain Artifacts |
| :--- | :--- | :--- | :--- |
| [`base/vm/dos/`](dos/README.md) | 1981–1995 | **Real-Mode 8086/186 MS-DOS `.COM` + VGA Mode 13h + Text `80×25` + `INT 33h` Mouse + AdLib OPL2 FM** | *SOLSTICE* (`solstice.com`, 4-part 4K intro + 4-ch AdLib FM soundtrack), `fire256.com`, `crt_test.com`, `greetz80.com`, plus offline browser player `dos_web.html` |
| [`base/vm/chip8/`](chip8/README.md) | 1977 | **RCA COSMAC VIP CHIP-8** (all 35 opcodes + `.ch8` binary ROM loader) | `C8 1977` sprite cartridge rendered in Unicode half-blocks & SVG |
| [`base/vm/zmachine/`](zmachine/README.md) | 1979 | **Infocom Z-Machine v3** (`.z3` interactive fiction VM) | Playable *The Floppy Disk Vault* `.z3` story compiler & player |

Run all VM self-tests:
```sh
for t in base/vm/*/test_*.shimu; do ./shimu "$t"; done
```
