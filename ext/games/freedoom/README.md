# `ext/games/freedoom/` - Freedoom (Phase 1 & 2) on `doomgeneric`

Runs **[Freedoom: Phase 1 & 2](https://freedoom.github.io/)** (BSD-3-Clause) on the open-source C Doom engine ([`ozkl/doomgeneric`](https://github.com/ozkl/doomgeneric), GPL-2.0) - and also runs any user-supplied Doom-compatible `.wad` (`DOOM1.WAD`, `DOOM.WAD`, `DOOM2.WAD`, etc.).

Zero SDL, SDL_mixer, X11, Wayland, Cocoa, or Win32 dev packages: compiles purely with `ext/compilers/cc` + `-lm` and bridges directly onto `shimu`'s native `gfx/*` display stack plus built-in 16-channel stereo DMX digital SFX and a 24-voice MIDI/MUS FM+percussion synthesizer streamed to OS audio (`paplay`/`aplay` on Linux, CoreAudio via `dlopen` on macOS, `winmm.dll` via `LoadLibraryA` on Windows).

## Usage

```sh
# 1. Fetch & build doomgeneric (video + audio) + Freedoom v0.13.0 (zero sudo, zero SDL)
./shimu ext/ext.shimu install games/freedoom

# 2. Play Freedoom: Phase 1 (or pass freedoom2.wad / your own .wad)
./shimu ext/ext.shimu run games/freedoom
./shimu ext/ext.shimu run games/freedoom ~/.shimu/ext/_data/freedoom/freedoom2.wad
./shimu ext/ext.shimu run games/freedoom /path/to/DOOM1.WAD

# 3. Launch any .wad directly through run.shimu (or browse ext/games/freedoom/ in run.shimu)
./shimu run.shimu ~/.shimu/ext/_data/freedoom/freedoom1.wad

# 4. 24-bit ANSI SSH terminal mode or headless verification
./shimu ext/ext.shimu run games/freedoom --backend tty
./shimu ext/ext.shimu run games/freedoom --backend headless --warp "1 1" --frames 20 --audio-stats
```

## Controls

- **Move / Turn:** `Arrow keys` or `W`/`S` + `A`/`D` (strafe)
- **Fire:** `Ctrl`, `F`, or Left Mouse Click
- **Use / Open Doors:** `Space`, `E`, or Right Mouse Click
- **Run:** `Shift`
- **Menu / Confirm / Automap:** `Esc`, `Enter`, `Tab`
- **Toggle WASD / Full-Keyboard Typing:** `F12` (switches live between `WASD` movement and raw letter `KEYS` mode for typing cheats like `iddqd`/`idkfa` or savegame names; titlebar shows `WASD` vs `KEYS`).
- Pass `--classic-keys` to start in full-keyboard mode; pass `--no-audio` to mute.
