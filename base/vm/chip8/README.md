# `base/vm/chip8/` - 1977 CHIP-8 (RCA COSMAC VIP) in pure `shimu`

Joseph Weisbecker's 1977 **CHIP-8** (all 35 opcodes, 4 KiB RAM, 64×32 monochrome framebuffer, 4×5 built-in hex font) in one zero-dependency `.shimu` file. Executes real binary `.ch8` / `.rom` cartridges or `.ch8asm` hex listings, rendering to Unicode half-blocks in the terminal or crisp retro phosphor-green SVG.

## Quick start

```sh
# Run the included public-domain 1977 demo cartridge in your terminal
./shimu base/vm/chip8/chip8.shimu --cycles 40 base/vm/chip8/examples/c8_1977.ch8asm

# Render a real binary .ch8 cartridge to SVG
./shimu base/vm/chip8/chip8.shimu --cycles 60 --svg /tmp/chip8.svg path/to/IBM_Logo.ch8

# Self-test
./shimu base/vm/chip8/test_chip8.shimu
```

## Public-domain & open-source `.ch8` cartridge archives
- [Timendus/chip8-test-suite](https://github.com/Timendus/chip8-test-suite): MIT-licensed CHIP-8 opcode & quirk test ROMs
- [JohnEarnest/Octo](https://github.com/JohnEarnest/Octo): open-source CHIP-8 / XO-CHIP community jam cartridges
- [kripod/chip8-roms](https://github.com/kripod/chip8-roms): public-domain classic `.ch8` preservation collection (IBM Logo, Pong, Breakout, etc.)
