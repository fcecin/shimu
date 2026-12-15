# `base/` - Bundled First-Party System

Version-matched companions that ship with a `git clone` of `shimu`, distinct from [`src/`](../src/) (carrier source) and [`ext/`](../ext/README.md) (recipes for external tools).

- **[`base/lib/`](lib/README.md)**: First-party libraries (graphics/UI toolkits on `gfx/*` & `audio/*`, plus system facades like `ai/`).
- **[`base/vm/`](vm/README.md)**: Preserved binary machines running real historical binaries directly on `shimu`.
- **[`base/lang/`](lang/README.md)**: Pure-`shimu` preserved language runtimes with zero external interpreters.

Run every bundled self-test in `base/`:
```sh
for t in base/*/*/test_*.shimu; do ./shimu "$t"; done
```
