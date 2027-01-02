# `ext/compilers/ftlc` — Zero-Sudo Portable FTLC C23/C++23 Compiler

Delivers [**FTLC**](https://github.com/rysana-os/ftlc) (*Faster Than Light Compiler*, pinned `0.6.2`) as a zero-sudo, SHA-256-verified fast-path C23/C++23 static compiler floating above your system `cc` (GCC / Clang / MSVC / Zig / TCC).

## Install & Upgrade

```sh
# Zero-sudo SHA-256-verified install into ~/.shimu/ext/_data/ftlc/bin/ftlc
shimu -x ext install ftlc
# Or via host powerups:
shimu -x powerup --install ftlc

# Check or run an explicit upgrade anytime
shimu -x ftlc --shimu-upgrade --check
shimu -x ftlc --shimu-upgrade
```

Once installed under `<ext_home>/_data/ftlc/bin/ftlc`:
- **Zero-conf fast-path with transparent fallback:** `shimu-cc` / `cc/build` automatically tries FTLC first (~5–30 ms compiles) for eligible static C builds, and transparently falls back to host `cc` if FTLC rejects a flag, library, or construct. Pass `--no-ftlc` to bypass or `--ftlc` to force FTLC strictly.
- **Version-keyed empirical capability probing & learning:** once per FTLC version (~30 ms, cached at `<ext_home>/_data/ftlc/caps_<verhash>.json`), `shimu` empirically probes `-shared`, `-fPIC`, `-fsanitize=address`, `-fopenmp`, external libs, live `dlopen()`, and live DNS `getaddrinfo()`. Files using `dlopen(` or `getaddrinfo(` are automatically routed to host `cc` while FTLC lacks them, and any rejected flag/lib learned on failure is cached for that FTLC version only — automatically clearing and re-probing whenever FTLC upgrades.
- **Non-blocking once-per-24h background self-upgrade:** at most once every 24 hours (`last_check` stamp), `shimu-cc` stamps the clock and spawns a detached background check against `https://rysana.com/ftlc/latest.txt` + `checksums.txt`, SHA-256-verifying, smoke-testing, and atomically swapping the binary without ever adding latency to a compile. Create `<ext_home>/_data/ftlc/no_auto_upgrade` to disable background checks.

## Invocation

```sh
shimu-ftlc hello.c -o hello          # Direct-exec launcher installed by `shimu --install` (0 ms overhead)
shimu-ftlc run prog.cpp arg1         # Compile (cached) & run C++23
shimu-ftlc --diagnostics-format=json prog.c
shimu -x ftlc --shimu-info           # JSON status
shimu -x ftlc --shimu-probe          # Compiler recon & version info
shimu-cc --ftlc app.c -o app         # Force FTLC via shimu-cc
shimu-cc --no-ftlc app.c -o app      # Bypass auto-FTLC fast path
```

## Shimu Library API

```lisp
(ext/use "ftlc")
(ftlc/info)
(ftlc/compile (list "main.c") "app" (map "std" "c23" "opt" 2))
(ftlc/compile-cached "mytool" (list "main.cpp") (map "std" "c++23"))
(ftlc/run "hello.cpp" (list "arg1") (map "std" "c++23"))
(ftlc/check (list "lib.c") (map))   ; runs --diagnostics-format=json -> {ok, code, diagnostics, raw_err}
```

## Honest Limitations (in FTLC 0.6.2 — automatically re-probed on upgrade)

- **Static executables only:** no `-shared` / shared objects; `dlopen()` returns `NULL` at runtime.
- **No external prebuilt `.a`/`.so` linking:** `-lssl`, `-lcrypto`, `-lz`, `-lX11`, etc. are rejected (only built-ins `-lm`, `-lpthread`, `-lstdc++` work; compile library sources directly or let `shimu-cc` fall back to GCC/Clang/MSVC/Zig).
- **No complex assembly / RandomX:** use host GCC/Clang/Zig for RandomX (`tools/cesh`) or hand-written fiber/function-pointer assembly.
- **No external DNS in `getaddrinfo()`:** numeric IPs, `localhost`, and `/etc/hosts` only (auto-exempted by `shimu-cc`).
- **Prebuilt binaries:** Linux x86-64 (AVX2/BMI2, Haswell 2013+), Linux arm64 (ARMv8.1 LSE), macOS Apple Silicon (`arm64`), and Windows x86-64. Intel macOS and Windows arm64 are not pinned yet.

## Tests

```sh
./shimu ext/compilers/ftlc/test_ftlc.shimu
```
