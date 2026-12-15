# `base/vm/zmachine/` - 1979 Infocom Z-Machine v3 (`.z3`) in pure `shimu`

Joel Berez & Marc Blank's **Z-Machine Version 3** virtual machine (1979) in one zero-dependency `.shimu` file - complete with 5-bit ZSCII + abbreviations decoding, the v3 Object Tree (255 objects, 32 attributes, properties), Dictionary & `sread` command tokenizer, call stack, and all standard v3 opcodes.

## Quick start

```sh
# Generate the included public-domain .z3 mini-adventure and play it live!
./shimu base/vm/zmachine/examples/mk_floppy_vault.shimu /tmp/floppy_vault.z3
./shimu base/vm/zmachine/zmachine.shimu /tmp/floppy_vault.z3

# Or run any preserved .z3 story file directly
./shimu base/vm/zmachine/zmachine.shimu path/to/story.z3

# Self-test
./shimu base/vm/zmachine/test_zmachine.shimu
```

## Public-domain & open-source `.z3` interactive fiction archives on the web
- [The Interactive Fiction Archive (IFArchive - Z-Code)](https://ifarchive.org/indexes/if-archive/games/zcode/): thousands of free & open-source `.z3`/`.z5` interactive fiction works
- [PunyInform](https://github.com/johanberntsson/PunyInform): open-source Inform 6 library targeting Infocom Z-Machine v3 (`.z3`)
- [Infocom Historical Source Archive (MIT/Obsidian/Historical Source)](https://github.com/historicalsource): preserved historical ZIL source repositories
