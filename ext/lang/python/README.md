# `ext/lang/python/` - Python Extension for `shimu`

`ext/lang/python/` integrates host CPython (3.6+) as a `shimu` extension: discovered on `PATH`, optionally isolated into a managed virtual environment under `~/.shimu/ext/_data/python/venv/`, gated by `shimu`'s `--allow` / `--deny` capabilities, and driven over newline-delimited JSON (NDJSON).

## Overview

- **Isolated virtual environment:** `install` and `--pip` create a standalone venv under `~/.shimu/ext/_data/python/venv/` without modifying system Python or requiring `sudo`.
- **Direct invocation from scripts:** Call `(ext/invoke "python" "eval" ...)` for one-shot evaluation or pass `--pip <pkg...>` to install packages into the extension venv.
- **Persistent worker:** [`worker.py`](worker.py) implements the NDJSON protocol in [`ext/shimu_ext.h`](../../shimu_ext.h). Spawn a long-lived worker with `(ext/invoke "python" "spawn")` to keep imported modules and state warm across calls.
- **Capability-gated:** Declares `"needs" (list "exec" "fs-read" "fs-write" "net")` and respects `shimu`'s `--allow` / `--deny` sandbox.
- **Composable dependency:** Other Python-backed extensions can declare `"requires" (list "python")`.

## Quickstart

```sh
# Inspect detected Python & isolated venv status
./shimu ext/ext.shimu info python

# Evaluate Python from the CLI (returns JSON)
./shimu ext/ext.shimu run python -e "sum(x*x for x in range(100))"

# Run a Python script
./shimu ext/ext.shimu run python path/to/script.py arg1 arg2

# Create the isolated venv (~/.shimu/ext/_data/python/venv)
./shimu ext/ext.shimu install python

# Install packages into the isolated ext venv without modifying system Python
./shimu ext/ext.shimu run python --pip pillow numpy
```

## Using Python from a `.shimu` script

### One-shot evaluation

```lisp
(load "ext/lib.shimu")

(println (ext/invoke "python" "eval" "sum(x*x for x in range(100))" nil))
; => 328350

(println (ext/invoke "python" "eval" "a * b + 1" (map "a" 6 "b" 7)))
; => 43
```

### Persistent Python worker (live state across calls)

```lisp
(load "ext/lib.shimu")

(let ((py (ext/invoke "python" "spawn")))
  (ext/call py "exec" (map "code" "import math\nscale = 10"))
  (println (ext/call py "eval" (map "expr" "scale * 4 + 2")))
  ; => 42
  (println (ext/call py "call" (map "module" "math" "func" "factorial" "args" (list 10))))
  ; => 3628800
  (ext/close py))
```

Because `shimu`'s `gfx/blit-rgb` accepts raw 24-bit RGB files directly, a Python worker using libraries such as `numpy`, `PIL`, or `matplotlib` can render frames into a `shimu` Wayland, X11, Cocoa, Win32, or 24-bit ANSI TTY window.

## Files

| File | What it is |
| :--- | :--- |
| [`ext.shimu`](ext.shimu) | Extension recipe: host/venv detection, isolated venv creation, `eval`/`exec`/`run`/`spawn`/`pip` exports, and CLI `run` handler. |
| [`worker.py`](worker.py) | Zero-dependency Python NDJSON worker speaking the `ext/shimu_ext.h` protocol (`ping`, `eval`, `exec`, `call`, `quit`). |
