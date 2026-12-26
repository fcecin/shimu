# `ext/` - External Extensions & Toolchains

External tools (compilers, language runtimes, native libraries, and CLI tools) connect through [`ext/ext.shimu`](ext.shimu) via `ext.shimu` recipes.

## Categories

Extensions live under `ext/<category>/<name>/ext.shimu` (and flat user installs in `~/.shimu/ext/<name>/ext.shimu`), addressable by either short name (`"python"`, `"cxx"`) or qualified ID (`"lang/python"`, `"compilers/cxx"`):

- **`ext/compilers/`**: Native & cross compiler toolchains (C, C++, FTLC C23/C++23, TCC, Zig, Rust, Go, Pascal, assemblers, ...).
- **`ext/lang/`**: External language runtimes & persistent IPC bridges (e.g. [`lang/python/`](lang/python/README.md), Node.js, Ruby, Perl, Lua, ...).
- **`ext/libs/`**: Thin build recipes & bridges for upstream native libraries.
- **`ext/ai/`**: Local subscription AI CLI device drivers (`claude`, `codex`, `agy`, ... - multiplexed by [`base/lib/ai/`](../base/lib/ai/README.md)).
- **`ext/games/`**: Native C game engines bridged directly onto `shimu` `gfx/*` & audio (e.g. [`games/freedoom/`](games/freedoom/README.md)).
- **`ext/tools/`**: External CLI tools, including [CES shell client (`tools/cesh`)](tools/cesh/README.md) built from source.

Run `./shimu ext/ext.shimu list` for the live inventory and host readiness of every discovered extension.

## Quickstart

```sh
# Live inventory (filter by category or search)
./shimu ext/ext.shimu list
./shimu ext/ext.shimu list compilers
./shimu ext/ext.shimu search sql

# Inspect upstream URL, license, dependencies, and required capabilities
./shimu ext/ext.shimu info compilers/cxx
./shimu ext/ext.shimu info lang/python

# Run any compiler, language, or tool directly
./shimu ext/ext.shimu run cxx path/to/hello.cpp
./shimu ext/ext.shimu run python -e "sum(x*x for x in range(100))"

# Install & build real upstream libraries from source (zero host dev packages)
./shimu ext/ext.shimu install libs/sqlite
./shimu ext/ext.shimu install libs/tvision

# Monotonic force-refresh (nuke & rebuild fresh with automatic backup rollback on failure)
./shimu ext/ext.shimu upgrade                   # refresh all installed managed & user-added extensions
./shimu ext/ext.shimu upgrade tools/cesh        # force-rebuild one extension from scratch
./shimu ext/ext.shimu upgrade --dry-run         # preview what would be refreshed
./shimu ext/ext.shimu install tools/cesh --force

# Add any third-party extension from a local directory or Git URL (no central registry)
./shimu ext/ext.shimu add ./my-ext
./shimu ext/ext.shimu add https://github.com/someone/shimu-ext-foo.git foo
# Install ONLY a subdirectory of a large repository via sparse/blobless git clone
./shimu ext/ext.shimu add https://github.com/someone/monorepo.git#ext/foo
./shimu ext/ext.shimu add https://github.com/someone/monorepo.git foo --subdir ext/foo --ref main

# Run the offline self-test suite
./shimu ext/test_ext.shimu
```

## Core Primitives

- **[`ext/ext.shimu`](ext.shimu)**: CLI app (`list`, `search`, `info`, `check`, `install`, `upgrade`, `add`, `remove`, `run`, `powerup`).
- **[`ext/powerup.shimu`](powerup.shimu)**: Cross-platform host powerup survey & zero-sudo portable installer (`shimu -x powerup` / `shimu -x ext powerup`; also offered interactively by `shimu --install`).
- **[`ext/lib.shimu`](lib.shimu)**: Library for `.shimu` scripts: `(ext/use ...)`, `(ext/invoke ...)`, `(ext/compile-cache ...)`, `(ext/spawn ...)`, `(ext/call ...)`, `(ext/close ...)`.
- **[`ext/shimu_ext.h`](shimu_ext.h)**: Zero-dependency single-header C99 / C++17 NDJSON IPC SDK (`shimu_ext_serve`), letting any native library run as a crash-isolated `shimu` service across C99, Windows `.NET`, and pure POSIX `sh`.
- **Self-registering file handlers (`"handles"`)**: Any `ext.shimu` recipe can declare a `"handles"` list (extensions, magic bytes, shebangs, verbs, priority) to register automatically with [`run.shimu`](../run.shimu).

## Search Path Precedence

First match wins across both categorized (`<root>/<cat>/<name>/ext.shimu`) and flat (`<root>/<name>/ext.shimu`) layouts:
1. `./.shimu/ext/` (project-local override; opt-in via `SHIMU_ALLOW_LOCAL_EXT=1`, disabled in world-writable temp dirs)
2. `$SHIMU_EXT_PATH` (`:`-separated on Unix, `;`-separated on Windows)
3. `$SHIMU_EXT_HOME` (default `~/.shimu/ext/`)
4. Repo built-in `ext/`
