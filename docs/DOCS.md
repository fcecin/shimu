<!-- AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY -->
<!-- Update @doc-c-module comments in src/c/*.c or specs in src/c/10_caps.c, then run: ./shimu src/tools/gendocs.shimu -->

# Shimu Reference Manual

**Version:** `0.4.0` · **Builtins:** 513 · **Special forms:** 29 · **Capabilities:** 20 · **C99 modules:** 26

This reference manual is generated directly from `@doc-c-module` annotations in [`src/c/`](../src/c/) and canonical specifications in [`src/c/10_caps.c`](../src/c/10_caps.c) by [`src/tools/gendocs.shimu`](../src/tools/gendocs.shimu). All platforms (Linux, macOS, Windows, and Offline Browser Studio) execute this single canonical C99 interpreter — natively via `shimu-native` or compiled once to universal `shimu.svm` bytecode on `shivm/0`.

## Architecture Modules (`src/c/`)

| Module | Title | Summary |
| --- | --- | --- |
| [`src/c/00_core.c`](../src/c/00_core.c) | C99 Core Runtime, Heap & Parser | Native C99 value model, tagged heap, lexical environments, S-expression lexer/parser, and string/list/map primitives. |
| [`src/c/01_shivm_posix.c`](../src/c/01_shivm_posix.c) | shivm/0 POSIX & SYS 8 Host Bridge + Pure-C POSIX ERE Regex | Compiles only on --target shivm. |
| [`src/c/05_json.c`](../src/c/05_json.c) | C99 JSON Parser & Serializer | Zero-dependency RFC 8259 JSON parser and serializer with 512-level depth cap and exact integer handling. |
| [`src/c/10_caps.c`](../src/c/10_caps.c) | C99 Capability Scanner & Sandbox | Zero-fork PATH capability scanner, monotonic --allow/--deny/--fs-root enforcement, effect tracing, and --spec builder. |
| [`src/c/20_builtins.c`](../src/c/20_builtins.c) | C99 Core Builtins & I/O | Core arithmetic, comparisons, strings, lists, maps, JSON, filesystem, environment, and runtime introspection builtins. |
| [`src/c/25_builtins_ext.c`](../src/c/25_builtins_ext.c) | C99 Extended Pure-Core Builtins | Bitwise 64-bit ops, deep data navigation, extended list/map/string transforms, glob matching, JSON Pointer, and assertions. |
| [`src/c/26_builtins_codecs.c`](../src/c/26_builtins_codecs.c) | C99 Codecs, Crypto & Binary I/O | NUL-safe byte I/O, binary packing, hex/Base64/URL/CSV/INI/JSONL codecs, SHA-256/HMAC/CRC-32/Adler-32/FNV-1a, paths, and line diff. |
| [`src/c/27_builtins_power.c`](../src/c/27_builtins_power.c) | C99 Time, SemVer, PRNG & Bundler | ISO-8601 calendar & cron matching, SemVer 2.0.0 ranges, SplitMix64 PRNG/UUIDv4, Markdown tables, fs walk/glob/copy, and self/bundle. |
| [`src/c/28_builtins_batch4.c`](../src/c/28_builtins_batch4.c) | C99 Sets, Graphs, Stats & Native Regex | Set algebra, Kahn topological sort, combinatorics/stats, JSON Merge Patch, atomic/symlink FS ops, and zero-fork POSIX ERE regex. |
| [`src/c/29_builtins_batch5.c`](../src/c/29_builtins_batch5.c) | C99 SHA-1, Base32, JWT, CIDR & Text | FIPS 180-4 SHA-1/HMAC-SHA1, Base32, Base64URL, JWT decode, IPv4 CIDR/IP math, .env codec, shell/HTML escaping, and Levenshtein distance. |
| [`src/c/29a_builtins_os.c`](../src/c/29a_builtins_os.c) | C99 OS Control, Locks & Telemetry | Symlink readlink/create, chmod, touch, atomic lockdir fs/with-lock, and host telemetry (hostname, user, uid, CPU, memory, disk). |
| [`src/c/29b_builtins_archives.c`](../src/c/29b_builtins_archives.c) | C99 Tar & Gzip Archives | Pure-core POSIX ustar tar pack/unpack and RFC 1952/1951 gzip/DEFLATE compression and decompression with 16 MiB bomb guard. |
| [`src/c/29c_builtins_compute.c`](../src/c/29c_builtins_compute.c) | C99 PEG & Datalog Engines | Pure-core byte-oriented PEG grammar engine (peg/match, peg/parse) and stratified mini Datalog fixpoint solver (datalog/query). |
| [`src/c/29d_builtins_polyglot.c`](../src/c/29d_builtins_polyglot.c) | C99 Bundled Assets, c/run, SHA-512 & Ed25519 | Virtual bundle asset reader, cached native C99 snippet runner (c/run), FIPS 180-4 SHA-512, and RFC 8032 Ed25519 signature verification. |
| [`src/c/29e_builtins_ui.c`](../src/c/29e_builtins_ui.c) | C99 Terminal, Visual & Desktop UI | ANSI SGR styling/width, Unicode sparklines & bar charts, Hiccup SVG/XML renderer, interactive TTY prompts, and desktop clipboard/notify/open. |
| [`src/c/29f_builtins_net.c`](../src/c/29f_builtins_net.c) | C99 Sockets, HTTP Server & MCP | DNS lookup, TCP/AF_UNIX client requests, single-threaded HTTP/1.x server (http/serve), and pure-core JSON-RPC 2.0 MCP stdio server. |
| [`src/c/29g_builtins_async.c`](../src/c/29g_builtins_async.c) | C99 Concurrency, Streaming & Signals | Bounded parallel process/HTTP runners, interactive proc/spawn pipes, synchronous sys/trap signals, and jailed fs/watch polling. |
| [`src/c/29h_builtins_crypto_io.c`](../src/c/29h_builtins_crypto_io.c) | C99 Clocks, Binary Stdio & Authenticated Crypto | Millisecond/monotonic clocks, NUL-safe binary stdio, CSPRNG bytes, RFC 5869 HKDF-SHA256, RFC 8439 ChaCha20-Poly1305 AEAD, and RFC 8032 Ed25519 keygen/signing. |
| [`src/c/29i_builtins_game_audio.c`](../src/c/29i_builtins_game_audio.c) | C99 Real-Time Game Input & Sound Synthesizer | Non-canonical raw terminal mode with Kitty/VT100/SGR-mouse keydown/repeat/keyup events, pure-core fixed-point PCM synthesizer, MML sequencer, mixer, WAV codec, and explicit audio playback capability. |
| [`src/c/29j_builtins_formats.c`](../src/c/29j_builtins_formats.c) | C99 ZIP, UTF-8, TOML & XML | Pure-core PKZIP archive create/list/extract reusing RFC 1951 DEFLATE/inflate & CRC-32, strict RFC 3629 UTF-8 codepoint primitives, TOML 1.0 parser/encoder, and Hiccup XML parser. |
| [`src/c/29k_builtins_cc.c`](../src/c/29k_builtins_cc.c) | C99 Stage-0 C0 Compiler, Stage-2 WASM32 Bridge & Self-Bootstrap | Zero-dependency, zero-blob Stage-0 C0 compiler emitting Linux x86_64/arm64 ELF64, macOS arm64 Mach-O, Windows x86_64 PE32+, and WASM32 executables directly from plain-text codegen (cc/compile in core; cc/exec in exec+fs-write), the in-process Stage-2 C99-subset compiler for cc/compile with c99 true and target wasm32, and the Stage-0 -> Stage-1 -> Stage-2 bootstrap on a Linux x86_64 host (self/bootstrap in fs-write). |
| [`src/c/29l_builtins_cc_arm64.c`](../src/c/29l_builtins_cc_arm64.c) | C99 Stage-0 ARM64 Backend (Linux ELF64 & macOS Ad-Hoc Signed Mach-O) | Zero-dependency AArch64 C0 compiler emitting static W^X Linux ARM64 ELF64 and PIE Apple Silicon ARM64 Mach-O executables with pure-core SHA-256 LC_CODE_SIGNATURE (zero gcc, zero Xcode). |
| [`src/c/29m_builtins_cc_wasm32.c`](../src/c/29m_builtins_cc_wasm32.c) | C99 Stage-0 WebAssembly (wasm32/WASI) Backend | Zero-Emscripten, zero-LLVM Stage-0 C0 compiler emitting standalone WebAssembly 1.0 MVP + WASI Preview 1 (.wasm) executables running natively in browsers (WebAssembly.instantiate), Node.js, Deno, Bun, and wasmtime. |
| [`src/c/29n_builtins_gfx.c`](../src/c/29n_builtins_gfx.c) | C99 2D Pixel Framebuffer, Font & Rasterizer | Pure-core RGBA software framebuffer pool, CSS/int/named color parser with alpha blending, 2D primitives (pixel, rect, Bresenham line, midpoint circle/ellipse, scanline polygon, scaled blit), built-in 8x8 ASCII bitmap font, BMP/PPM/24-bit ANSI half-block encoders, and unified input event queue. |
| [`src/c/29o_builtins_gfx_os.c`](../src/c/29o_builtins_gfx_os.c) | C99 Multi-OS Native Windowing & Input | Zero-library raw Wayland (wl_shm + xdg_shell + wl_seat/pointer/keyboard), raw X11 (+ .Xauthority + PutImage), macOS Cocoa/AppKit (pure C99 dlopen + objc_msgSend), Windows Win32 GDI, localhost Web canvas, 24-bit ANSI TTY + SGR mouse, and headless backends. |
| [`src/c/30_eval_cli.c`](../src/c/30_eval_cli.c) | C99 Evaluator, Macros & CLI | Tree-walking S-expression evaluator, lexical closures, AST macros, quasiquote, Markdown runner, and CLI flag/REPL entrypoint. |

## Special Forms

| Form | Signature |
| --- | --- |
| `->` | `(-> x step...) -> thread x as first arg through steps` |
| `->>` | `(->> x step...) -> thread x as last arg through steps` |
| `and` | `(and e1 ...) -> short-circuit AND, returns first falsy or last operand` |
| `break` | `(break [val]) -> exit enclosing while/for/loop with val (default nil)` |
| `case` | `(case expr (datum body...)... [(else body...)]) -> matches expr against unevaluated single-datum clauses` |
| `cond` | `(cond (test expr)... [(else expr)]) -> multi-branch conditional` |
| `continue` | `(continue) -> skip to next iteration of enclosing while/for` |
| `def` | `(def sym expr) -> bind in current scope` |
| `defined?` | `(defined? sym) -> bool (true if sym is bound in lexical scope)` |
| `defmacro` | `(defmacro name (params... [& rest]) body...) -> define AST macro` |
| `defn` | `(defn name (params... [& rest]) body...) -> define function` |
| `do` | `(do e1 e2 ...) -> sequence, returns last` |
| `fn` | `(fn (p1 ... [& rest]) body...) -> lexical closure` |
| `for` | `(for (sym seq) body...) -> iterate list with fresh binding per iteration` |
| `if` | `(if cond then [else]) -> branch` |
| `if-let` | `(if-let (sym expr) then [else]) -> bind sym if expr truthy, else eval else` |
| `let` | `(let ((k v) ...) body...) -> sequential lexical bindings` |
| `loop` | `(loop ((k v) ...) body...) -> constant-stack tail-recursive loop with (recur ...)` |
| `or` | `(or e1 ...) -> short-circuit OR, returns first truthy or last operand` |
| `quasiquote` | `` (quasiquote x) \| `x -> template with ,unquote and ,@unquote-splicing `` |
| `quote` | `(quote x) \| 'x -> unevaluated datum` |
| `recur` | `(recur next...) -> rebind enclosing loop or fn/defn params and jump to start` |
| `return` | `(return [val]) -> return val (default nil) from enclosing fn/defn` |
| `set!` | `(set! sym expr) -> mutate existing lexical binding` |
| `try` | `(try expr [(catch err-sym handler...)] [(finally cleanup...)]) -> catch runtime errors and/or guarantee cleanup` |
| `unless` | `(unless cond body...) -> eval body if cond falsy, else nil` |
| `when` | `(when cond body...) -> eval body if cond truthy, else nil` |
| `when-let` | `(when-let (sym expr) body...) -> bind sym and eval body if expr truthy, else nil` |
| `while` | `(while cond body...) -> loop while cond is truthy` |

## Capabilities

| Capability |
| --- |
| `audio` |
| `base64` |
| `c-compiler` |
| `core` |
| `crypto-hash` |
| `desktop` |
| `env` |
| `exec` |
| `fs-read` |
| `fs-rich` |
| `fs-write` |
| `git` |
| `gui` |
| `http` |
| `ipc` |
| `json-query` |
| `math-float` |
| `net` |
| `net-listen` |
| `regex` |

## Builtins by Namespace

### `` (1)

| Builtin | Signature |
| --- | --- |
| `/` | `(/ a b) -> int` |

### `ansi` (6)

| Builtin | Signature |
| --- | --- |
| `ansi/pad-left` | `(ansi/pad-left text width [pad]) -> left-padded str to display width (ANSI-aware, default pad " ")` |
| `ansi/pad-right` | `(ansi/pad-right text width [pad]) -> right-padded str to display width (ANSI-aware, default pad " ")` |
| `ansi/strip` | `(ansi/strip text) -> str with ANSI CSI/OSC/ESC sequences removed` |
| `ansi/style` | `(ansi/style text styles) -> ANSI SGR styled str (styles: str or list of bold\|dim\|italic\|underline\|blink\|inverse\|strike\|black..white\|bright-*\|bg-*\|bg-bright-*; empty list -> text)` |
| `ansi/truncate` | `(ansi/truncate text max-cols [suffix]) -> ANSI-preserving display-width truncated str (default suffix "...")` |
| `ansi/width` | `(ansi/width text) -> visible display column width int (ANSI-stripped, UTF-8/wide-char aware)` |

### `audio` (12)

| Builtin | Signature |
| --- | --- |
| `audio/backends` | `(audio/backends) -> {pipe,coreaudio,winmm,webaudio,headless,default} map of real-time streaming PCM audio backends on this host` |
| `audio/close` | `(audio/close stream) -> {samples,peak,backend} (flushes, closes stream, and returns sample count and peak amplitude 0..32768) [cap: audio]` |
| `audio/mix` | `(audio/mix tracks [gain-permille]) -> mixed & clamped PCM int list (0..64 tracks, zero-padded to longest, gain 0..10000 def 1000; <=2646000 samples)` |
| `audio/note->hz` | `(audio/note->hz note) -> int frequency in milli-Hz (12-TET LUT: MIDI int 0..127 or note str like "A4"->440000, "C#5", "Bb3")` |
| `audio/open` | `(audio/open [opts]) -> {id,rate,channels,backend} (opens real-time streaming 16-bit PCM output: Linux pipe, macOS CoreAudio dlopen, Windows winmm.dll, Browser WebAudio, or headless; opts: rate 8000..48000 def 22050, channels 1..2 def 1, backend auto\|pipe\|coreaudio\|winmm\|webaudio\|headless) [cap: audio]` |
| `audio/play` | `(audio/play wav-bytes [{"async" bool}]) -> true (plays RIFF/WAVE byte list <=16 MiB via host player pw-play/paplay/aplay/ffplay/afplay/powershell; async:true plays non-blocking and cleans up temp file on completion) [cap: audio]` |
| `audio/seq` | `(audio/seq mml [opts]) -> list of signed 16-bit PCM ints (whitespace tokens NOTE[:DUR_MS] or R[:DUR_MS]; opts same as audio/synth with default step duration_ms 150 or tempo 20..600 BPM -> 60000/tempo ms; explicit duration_ms overrides tempo; <=2646000 samples)` |
| `audio/synth` | `(audio/synth spec-map) -> list of signed 16-bit PCM ints -32768..32767 (opts: wave sine\|square\|triangle\|saw\|noise def sine, freq_mhz 1..20000000 > freq_hz 1..20000 > note def 440000 mHz, duration_ms 1..60000 def 250, sample_rate 8000..48000 def 22050, amp 0..1000 def 500, attack_ms 0..60000 def 5, decay_ms 0..60000 def 20, sustain 0..1000 def 700, release_ms 0..60000 def 20, seed int def 1; <=2646000 samples)` |
| `audio/wav-decode` | `(audio/wav-decode wav-bytes) -> {sample_rate,channels,bits,samples} (parses 16-bit PCM RIFF/WAVE <=16 MiB, <=2646000 samples; stereo channels:2 returns interleaved L/R samples)` |
| `audio/wav-encode` | `(audio/wav-encode samples [sample-rate]) -> RIFF 16-bit mono PCM WAV byte list 0..255 (sample-rate 8000..48000 def 22050; <=2646000 samples)` |
| `audio/write` | `(audio/write stream samples) -> int samples written (streams signed 16-bit PCM int list -32768..32767) [cap: audio]` |
| `audio/write-pcm` | `(audio/write-pcm stream bytes) -> int samples written (streams raw s16le byte list 0..255 of even length) [cap: audio]` |

### `b32` (2)

| Builtin | Signature |
| --- | --- |
| `b32/decode-bytes` | `(b32/decode-bytes b32) -> list of ints 0..255 (case-insensitive, padded/unpadded)` |
| `b32/encode-bytes` | `(b32/encode-bytes bytes) -> uppercase RFC 4648 Base32 str (0..255)` |

### `b64` (8)

| Builtin | Signature |
| --- | --- |
| `b64/decode` | `(b64/decode b64) -> str (errors on invalid/NUL) [cap: base64]` |
| `b64/decode-bytes` | `(b64/decode-bytes b64) -> list of ints 0..255 [cap: base64]` |
| `b64/encode` | `(b64/encode text) -> str (builtin RFC 4648; disable via --deny base64) [cap: base64]` |
| `b64/encode-bytes` | `(b64/encode-bytes bytes) -> base64 str (0..255) [cap: base64]` |
| `b64/url-decode` | `(b64/url-decode b64u) -> decoded str (accepts padded/unpadded; errors on invalid/NUL) [cap: base64]` |
| `b64/url-decode-bytes` | `(b64/url-decode-bytes b64u) -> list of ints 0..255 (NUL-safe) [cap: base64]` |
| `b64/url-encode` | `(b64/url-encode text) -> unpadded RFC 4648 base64url str (builtin) [cap: base64]` |
| `b64/url-encode-bytes` | `(b64/url-encode-bytes bytes) -> unpadded RFC 4648 base64url str (0..255, NUL-safe) [cap: base64]` |

### `bit` (10)

| Builtin | Signature |
| --- | --- |
| `bit/and` | `(bit/and a b) -> int (64-bit bitwise AND)` |
| `bit/clz` | `(bit/clz n) -> int (count of leading 0-bits in 64-bit unsigned n, 0..64)` |
| `bit/ctz` | `(bit/ctz n) -> int (count of trailing 0-bits in 64-bit unsigned n, 0..64)` |
| `bit/not` | `(bit/not a) -> int (64-bit bitwise NOT)` |
| `bit/or` | `(bit/or a b) -> int (64-bit bitwise OR)` |
| `bit/popcount` | `(bit/popcount n) -> int (count of 1-bits in 64-bit two's-complement n, 0..64)` |
| `bit/shl` | `(bit/shl a n) -> int (shift left, n in 0..63)` |
| `bit/shr` | `(bit/shr a n) -> int (arithmetic shift right, n in 0..63)` |
| `bit/ushr` | `(bit/ushr a n) -> int (logical unsigned shift right, n in 0..63)` |
| `bit/xor` | `(bit/xor a b) -> int (64-bit bitwise XOR)` |

### `bytes` (9)

| Builtin | Signature |
| --- | --- |
| `bytes/const-eq?` | `(bytes/const-eq? a b) -> bool (constant-time equality on byte lists 0..255; NUL-safe)` |
| `bytes/ends-with?` | `(bytes/ends-with? data sfx) -> bool (0..255, NUL-safe)` |
| `bytes/index-of` | `(bytes/index-of data needle [start]) -> 0-based byte index or -1 (0..255, NUL-safe; start<0 -> 0)` |
| `bytes/pack-be` | `(bytes/pack-be n width) -> big-endian list of width (1..8) low two's-complement bytes 0..255` |
| `bytes/pack-le` | `(bytes/pack-le n width) -> little-endian list of width (1..8) low two's-complement bytes 0..255` |
| `bytes/starts-with?` | `(bytes/starts-with? data pfx) -> bool (0..255, NUL-safe)` |
| `bytes/unpack-be` | `(bytes/unpack-be bytes) -> int unpacked big-endian from 1..8 bytes (1..7B unsigned, 8B signed)` |
| `bytes/unpack-le` | `(bytes/unpack-le bytes) -> int unpacked little-endian from 1..8 bytes (1..7B unsigned, 8B signed)` |
| `bytes/xor` | `(bytes/xor data key) -> byte list XORing data with repeating non-empty key (0..255)` |

### `c` (1)

| Builtin | Signature |
| --- | --- |
| `c/run` | `(c/run c-src [{"args" list "cflags" list "stdin" str "cwd" str "env" map "timeout_ms" int}]) -> {code,out,err,cached} (default cflags:("-O2"); cached in $TMPDIR/shimu_ccache; errors on compile/timeout) [cap: c-compiler,exec,fs-write]` |

### `cc` (4)

| Builtin | Signature |
| --- | --- |
| `cc/build` | `(cc/build opts) -> out-path-str (unified in-process C build frontend: default C99 mode uses compiler expert across GCC/Clang/TCC/Zig-CC/MSVC with recursive-#include atomic cache and also needs c-compiler+exec; a "target" that is not the host uses the embedded Stage-2 C99-subset compiler; "stage0" true compiles single C0 file zero-GCC with fs-read+fs-write only; opts: {"srcs" list-or-str "src" str "out" str "cache" str "cache_dir" str "watch_files" list "include_dirs" list "lib_dirs" list "libs" list "defines" list-or-map "flags" list "std" str "opt" str "compile_only" bool "shared" bool "compiler" str "fallback_lib" str "no_ftlc" bool "stage0" bool "stage1" bool "stage2" bool "target" str "preamble" bool "reactor" bool "long64" bool "static" bool}) [cap: fs-read,fs-write]` |
| `cc/compile` | `(cc/compile c-src [opts]) -> static executable byte list 0..255 (pure-core zero-dependency Stage-0 C0 compiler; "c99" true with "target" "wasm32" selects the built-in Stage-2 compiler for a C99 subset in the C and shimu.wasm runtimes; targets: "linux-x86_64" static W^X ELF64, "linux-arm64" static W^X AArch64 ELF64, "macos-arm64" PIE Apple Silicon Mach-O 64 with pure-core SHA-256 ad-hoc LC_CODE_SIGNATURE, "windows-x86_64" standalone PE32+ .exe importing kernel32.dll, "wasm32" WebAssembly 1.0 + WASI Preview 1 .wasm, or a zero-import reactor .wasm with "c99" true and "preamble" false — zero gcc, zero Xcode, zero Visual Studio, zero Emscripten; opts: {"target" "linux-x86_64"\|"linux-arm64"\|"macos-arm64"\|"windows-x86_64"\|"wasm32" "preamble" bool def true "c99" bool def false "long64" bool def false (64-bit long for c99) "defines" map-of-ident-to-str}; an unknown option is an error; <=512 KiB src, <=4 MiB output)` |
| `cc/exec` | `(cc/exec c-src [opts]) -> {code,out,err,elf_bytes:int} (compiles via zero-dep Stage-0 cc/compile and executes natively on matching host linux-x86_64/linux-arm64/macos-arm64/windows-x86_64 without host C compiler, Xcode, or Visual Studio; caps: exec,fs-write; opts: {"args" list-of-str "stdin" str "stdin_bytes" bytes "cwd" str "env" map "timeout_ms" int "preamble" bool def true "defines" map "target" "linux-x86_64"\|"linux-arm64"\|"macos-arm64"\|"windows-x86_64"}; an unknown option is an error) [cap: exec,fs-write]` |
| `cc/recon` | `(cc/recon [opts]) -> {os,arch,ready,best,candidates,stage0,anomalies,hints} (in-process C99 compiler expert discovery across host PATH, platform toolchains, and ext/ cache; skips macOS CLT stubs and headerless Linux ext-tcc; respects --deny c-compiler/exec/fs-read; opts: {"compiler" str "scan_all" bool "no_cache" bool})` |

### `chart` (2)

| Builtin | Signature |
| --- | --- |
| `chart/bar` | `(chart/bar items [width]) -> horizontal bar chart str (items: list of (label-str int>=0); empty -> ""; ansi/width aligned; width 1..200 def 30)` |
| `chart/sparkline` | `(chart/sparkline nums) -> Unicode sparkline str (xe2x96x81xe2x96x82xe2x96x83xe2x96x84xe2x96x85xe2x96x86xe2x96x87xe2x96x88; empty -> ""; all-equal -> xe2x96x81)` |

### `cmd` (2)

| Builtin | Signature |
| --- | --- |
| `cmd/list` | `(cmd/list) -> sorted list of {name,path,origin,desc} installed commands [cap: fs-read]` |
| `cmd/resolve` | `(cmd/resolve name) -> {name,path,origin} map or nil (base/cmd > ext/cmd > ~/.shimu/cmd) [cap: fs-read]` |

### `core` (67)

| Builtin | Signature |
| --- | --- |
| `!=` | `(!= a b) -> bool` |
| `%` | `(% a b) -> int` |
| `*` | `(* n...) -> int` |
| `+` | `(+ n...) -> int` |
| `-` | `(- n [n...]) -> int` |
| `<` | `(< a b...) -> bool (int or str, 2+ args)` |
| `<=` | `(<= a b...) -> bool (int or str, 2+ args)` |
| `=` | `(= a b...) -> bool (deep structural, 2+ args)` |
| `>` | `(> a b...) -> bool (int or str, 2+ args)` |
| `>=` | `(>= a b...) -> bool (int or str, 2+ args)` |
| `apply` | `(apply f args-list) -> val` |
| `assert` | `(assert cond [msg]) -> true or raises assertion error` |
| `assert-eq` | `(assert-eq got want [msg]) -> true or raises assertion error` |
| `assoc` | `(assoc m k v ...) -> new map with one or more k v pairs set (immutable)` |
| `assoc-in` | `(assoc-in data path val) -> new data (immutable)` |
| `bool?` | `(bool? x) -> bool` |
| `concat` | `(concat xs...) -> list` |
| `dbg` | `(dbg val [label]) -> prints repr to stderr and returns val` |
| `dissoc` | `(dissoc m k) -> new map without k (immutable)` |
| `empty?` | `(empty? list\|map\|str) -> bool` |
| `entries` | `(entries m) -> list of (k v)` |
| `eprint` | `(eprint x...) -> nil (space-joins args to stderr without newline)` |
| `eprintln` | `(eprintln x...) -> nil (space-joins args + newline to stderr)` |
| `error` | `(error msg) -> raises catchable error` |
| `eval` | `(eval form) -> val` |
| `first` | `(first xs) -> val\|nil` |
| `fn?` | `(fn? x) -> bool` |
| `gensym` | `(gensym [prefix]) -> unique sym (for hygienic macros; default prefix "G")` |
| `get` | `(get m k [default]) -> val` |
| `get-in` | `(get-in data path [default]) -> val (path list of keys/indices)` |
| `has?` | `(has? m k) -> bool` |
| `identity` | `(identity x) -> x` |
| `import` | `(import path [prefix]) -> cached module map; ./.. = script-dir, bare = sys/home, / = abs (zero fallbacks); optional prefix binds into scope [cap: fs-read]` |
| `int?` | `(int? x) -> bool` |
| `keys` | `(keys m) -> list` |
| `len` | `(len list\|map\|str) -> int` |
| `list` | `(list x...) -> list` |
| `list?` | `(list? x) -> bool` |
| `load` | `(load path) -> evals file in current env [cap: fs-read]` |
| `macro?` | `(macro? x) -> bool` |
| `macroexpand` | `(macroexpand form) -> expanded AST form` |
| `map` | `(map k v ...) -> map` |
| `map?` | `(map? x) -> bool` |
| `max` | `(max n...) -> int` |
| `min` | `(min n...) -> int` |
| `nil?` | `(nil? x) -> bool` |
| `not` | `(not x) -> bool` |
| `nth` | `(nth xs idx) -> val (neg idx ok, errors if OOB)` |
| `omit-keys` | `(omit-keys m ks) -> new map without listed keys` |
| `parse` | `(parse src) -> list-of-forms` |
| `print` | `(print x...) -> nil (space-joins args)` |
| `println` | `(println x...) -> nil (space-joins args + newline)` |
| `push` | `(push xs x...) -> new list (immutable)` |
| `range` | `(range end \| start end) -> list ([start, end) exclusive; start>=end -> ())` |
| `repr` | `(repr x) -> str` |
| `rest` | `(rest xs) -> list` |
| `select-keys` | `(select-keys m ks) -> new map with only listed keys` |
| `str` | `(str x...) -> str` |
| `str?` | `(str? x) -> bool` |
| `sym?` | `(sym? x) -> bool` |
| `to-int` | `(to-int x [radix]) -> int (optional radix 2..36 for str)` |
| `to-str` | `(to-str x) -> str` |
| `type` | `(type x) -> str` |
| `update` | `(update data k f) -> new data with (f old) (map key/list idx; nil auto-vivifies {}; passes nil if missing)` |
| `update-in` | `(update-in data path f) -> new data with (f old) (non-empty path; nil auto-vivifies {})` |
| `vals` | `(vals m) -> list` |
| `zip-map` | `(zip-map keys vals) -> map pairing (to-str k) -> v` |

### `cron` (1)

| Builtin | Signature |
| --- | --- |
| `cron/match?` | `(cron/match? expr epoch) -> bool (5-field UTC cron min hr dom mon dow; *, n, a-b, /step, lists; Sun=0\|7, Vixie DOM/DOW OR)` |

### `crypto` (8)

| Builtin | Signature |
| --- | --- |
| `crypto/aead-decrypt` | `(crypto/aead-decrypt key-bytes nonce-bytes ct-with-tag-bytes [aad-bytes]) -> verified plaintext byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); <=16 MiB+16B input; constant-time tag check; errors on auth failure)` |
| `crypto/aead-encrypt` | `(crypto/aead-encrypt key-bytes nonce-bytes plaintext-bytes [aad-bytes]) -> ciphertext\|\|tag-16B byte list (all byte lists 0..255: key 32B, nonce 12B, aad defaults to (); pure-core RFC 8439 ChaCha20-Poly1305; <=16 MiB plaintext/aad)` |
| `crypto/ed25519-keypair` | `(crypto/ed25519-keypair [seed-bytes]) -> {seed,public} (32-element byte lists 0..255; RFC 8032 Ed25519 keypair; generates 32B CSPRNG seed if omitted)` |
| `crypto/ed25519-sign` | `(crypto/ed25519-sign seed-bytes msg-bytes) -> 64-byte RFC 8032 Ed25519 signature byte list (seed is 32B byte list 0..255)` |
| `crypto/ed25519-verify?` | `(crypto/ed25519-verify? pubkey-bytes msg-bytes sig-bytes) -> bool (pure-core RFC 8032 Ed25519 verify; errors if pubkey!=32B or sig!=64B)` |
| `crypto/hkdf-sha256` | `(crypto/hkdf-sha256 ikm-bytes salt-bytes info-bytes len) -> list of len derived key bytes 0..255 (all inputs byte lists 0..255; RFC 5869; len: 0..8160) [cap: crypto-hash]` |
| `crypto/pbkdf2-sha256` | `(crypto/pbkdf2-sha256 pass-bytes salt-bytes iters len) -> list of len derived key bytes 0..255 (RFC 2898 PBKDF2-HMAC-SHA256; iters 1..1000000, len 0..8160) [cap: crypto-hash]` |
| `crypto/random-bytes` | `(crypto/random-bytes n) -> list of n OS CSPRNG bytes 0..255 from /dev/urandom (n: 0..65536)` |

### `csv` (2)

| Builtin | Signature |
| --- | --- |
| `csv/encode` | `(csv/encode rows [delim]) -> RFC 4180 CSV str` |
| `csv/parse` | `(csv/parse text [delim]) -> list of rows (RFC 4180)` |

### `datalog` (1)

| Builtin | Signature |
| --- | --- |
| `datalog/query` | `(datalog/query facts rules goal [max-iters]) -> sorted unique matching ground tuples (tuples: (pred scalar...); rules: {head,body}; ?vars; = binds, != checks; sort: nil<bool<int<str; max-iters 1..4096 def 256, max 10000 facts)` |

### `diff` (1)

| Builtin | Signature |
| --- | --- |
| `diff/lines` | `(diff/lines a b) -> list of {"op" "eq"\|"del"\|"ins" "line" str}` |

### `dotenv` (2)

| Builtin | Signature |
| --- | --- |
| `dotenv/encode` | `(dotenv/encode m) -> .env str (coerces vals via to-str; auto-quotes specials/newlines; no trailing newline)` |
| `dotenv/parse` | `(dotenv/parse text) -> map of KEY->VAL from single-line .env text (export, quotes, escapes, # comments)` |

### `env` (2)

| Builtin | Signature |
| --- | --- |
| `env/all` | `(env/all) -> map of all inherited environment variables [cap: env]` |
| `env/get` | `(env/get name [default]) -> str\|nil [cap: env]` |

### `fn` (1)

| Builtin | Signature |
| --- | --- |
| `fn/arity` | `(fn/arity f) -> {min,max,variadic,builtin} (exact arity for closures; max:nil if variadic)` |

### `fs` (27)

| Builtin | Signature |
| --- | --- |
| `fs/append` | `(fs/append path content) -> true [cap: fs-write]` |
| `fs/chmod` | `(fs/chmod path mode) -> true (mode: int 0..4095 or octal str like "0755") [cap: fs-write]` |
| `fs/copy` | `(fs/copy src dst) -> true (binary-safe file copy) [cap: fs-read,fs-write]` |
| `fs/dir?` | `(fs/dir? path) -> bool [cap: fs-read]` |
| `fs/exists?` | `(fs/exists? path) -> bool [cap: fs-read]` |
| `fs/file?` | `(fs/file? path) -> bool [cap: fs-read]` |
| `fs/glob` | `(fs/glob pat [dir]) -> sorted matching paths [cap: fs-read]` |
| `fs/list` | `(fs/list dir) -> sorted list of basenames (incl dotfiles, excl . ..) [cap: fs-read]` |
| `fs/mkdir` | `(fs/mkdir dir) -> true (mkdir -p) [cap: fs-write]` |
| `fs/mktemp` | `(fs/mktemp [prefix] [is-dir?]) -> unique temp path [cap: fs-write]` |
| `fs/mv` | `(fs/mv src dst) -> true (atomic rename/move) [cap: fs-write]` |
| `fs/read` | `(fs/read path) -> str [cap: fs-read]` |
| `fs/read-bytes` | `(fs/read-bytes path [offset [max-len]]) -> list of ints 0..255 (NUL-safe; optional byte offset & max length) [cap: fs-read]` |
| `fs/readlink` | `(fs/readlink path) -> raw symlink target str (does not follow) [cap: fs-read]` |
| `fs/realpath` | `(fs/realpath path) -> canonical resolved absolute path str [cap: fs-read]` |
| `fs/rm` | `(fs/rm path) -> true (recursive rm -rf, idempotent) [cap: fs-write]` |
| `fs/stat` | `(fs/stat path) -> {exists,type,size,mtime,mode,uid,gid,links} (follows symlinks; type:"file"\|"dir"\|"other"\|nil, mode:int 0..4095\|nil) [cap: fs-read]` |
| `fs/symlink` | `(fs/symlink target linkpath) -> true (creates symlink; jailed under --fs-root) [cap: fs-write]` |
| `fs/symlink?` | `(fs/symlink? path) -> bool (true if path is a symlink, even if broken) [cap: fs-read]` |
| `fs/touch` | `(fs/touch path [mtime]) -> true (create if absent or update mtime epoch) [cap: fs-write]` |
| `fs/walk` | `(fs/walk dir [{"max_depth" int "files_only" bool "glob" str}]) -> sorted dir-prefixed paths [cap: fs-read]` |
| `fs/watch` | `(fs/watch path {"interval_ms" int "timeout_ms" int "max_events" int "recursive" bool "on_ready" (fn ())} (fn ({kind,path}) -> bool\|any)) -> {events,polls} (kind: "created"\|"modified"\|"deleted", path: rel/basename; defaults: 100ms [20..60000], 5000ms [0..3600000], max 0, recursive false; return false to stop; --fs-root jailed) [cap: fs-read]` |
| `fs/with-lock` | `(fs/with-lock path fn [timeout-ms]) -> result of (fn) under atomic lockdir (default 5000ms) [cap: fs-write]` |
| `fs/write` | `(fs/write path content) -> true [cap: fs-write]` |
| `fs/write-atomic` | `(fs/write-atomic path content [mode]) -> true (write temp + optional mode int/octal-str before write + atomic rename) [cap: fs-write]` |
| `fs/write-bytes` | `(fs/write-bytes path byte-list) -> true (0..255, NUL-safe) [cap: fs-write]` |
| `fs/write-bytes-atomic` | `(fs/write-bytes-atomic path byte-list [mode]) -> true (NUL-safe binary write temp + optional mode + atomic rename) [cap: fs-write]` |

### `gfx` (26)

| Builtin | Signature |
| --- | --- |
| `gfx/backends` | `(gfx/backends) -> {wayland,x11,cocoa,win32,web,tty,browser,headless,default} map of display backends on this host` |
| `gfx/blit` | `(gfx/blit dst src dx dy [{"sx" int "sy" int "sw" int "sh" int "scale" int}]) -> dst (alpha-blended scaled blit)` |
| `gfx/blit-indexed` | `(gfx/blit-indexed fb pixels-or-path [palette]) -> fb (fast 256-color indexed VGA/SVGA palette blit from byte list or raw file path [cap: fs-read]; palette is 256 colors, 768 RGB bytes, or nil when data appends 768 RGB bytes)` |
| `gfx/blit-rgb` | `(gfx/blit-rgb fb bytes-or-path) -> fb (fast true-color 24-bit RGB blit from W*H*3 byte-list or raw RGB24 file path)` |
| `gfx/circle` | `(gfx/circle fb cx cy r color [fill?]) -> fb (filled default true or outline circle)` |
| `gfx/clear` | `(gfx/clear fb color) -> fb (fills framebuffer with color)` |
| `gfx/close` | `(gfx/close win) -> true (closes window and releases display resources; idempotent) [cap: gui]` |
| `gfx/ellipse` | `(gfx/ellipse fb cx cy rx ry color [fill?]) -> fb (filled default true or outline ellipse)` |
| `gfx/fb` | `(gfx/fb width height [color]) -> {id,w,h} RGBA software framebuffer handle (color: 0xRRGGBB/0xRRGGBBAA int, "#RGB"/"#RRGGBB"/"#RRGGBBAA", or named)` |
| `gfx/fb-free` | `(gfx/fb-free fb) -> true (frees framebuffer handle; idempotent)` |
| `gfx/get-pixel` | `(gfx/get-pixel fb x y) -> int (packed 0xRRGGBBAA pixel or 0 if out of bounds)` |
| `gfx/line` | `(gfx/line fb x0 y0 x1 y1 color [thickness]) -> fb (Bresenham line)` |
| `gfx/loop` | `(gfx/loop win fps step-fn) -> int frames (runs (step-fn frame-idx) paced to fps 1..240 until false/nil or window closes; uses requestAnimationFrame in Browser Studio) [cap: gui]` |
| `gfx/open` | `(gfx/open width height [{"title" str "backend" "auto"\|"wayland"\|"x11"\|"cocoa"\|"win32"\|"web"\|"tty"\|"browser"\|"headless" "scale" 1..8 "launch" bool "titlebar_h" int>=0 "close_right_w" int>=0}]) -> {id,backend,w,h,scale,title,[url,port]} [cap: gui]` |
| `gfx/pixel` | `(gfx/pixel fb x y color) -> fb (alpha-blended clipped pixel set)` |
| `gfx/poll-event` | `(gfx/poll-event win [timeout-ms]) -> event-map\|nil (mouse/key/resize/close; default 0ms non-blocking, -1 block) [cap: gui]` |
| `gfx/poly` | `(gfx/poly fb points color [fill?]) -> fb (scanline-filled or outlined polygon from ((x y)...))` |
| `gfx/present` | `(gfx/present win fb) -> true (uploads RGBA framebuffer to live window/display) [cap: gui]` |
| `gfx/push-event` | `(gfx/push-event win event-map) -> true (injects normalized event into window queue) [cap: gui]` |
| `gfx/rect` | `(gfx/rect fb x y w h color [fill?]) -> fb (filled default true or 1px outline rectangle)` |
| `gfx/set-title` | `(gfx/set-title win title) -> true (updates live window title) [cap: gui]` |
| `gfx/text` | `(gfx/text fb x y text color [scale [font]]) -> fb (crisp built-in bitmap fonts: "8x8" default, "5x7" compact, "sans" proportional workstation, "8x16" IBM VGA; scale 1..16)` |
| `gfx/text-size` | `(gfx/text-size text [scale [font]]) -> {"w" int "h" int} (exact pixel bounds for built-in bitmap fonts "8x8"\|"5x7"\|"sans"\|"8x16")` |
| `gfx/to-ansi` | `(gfx/to-ansi fb [{"max_w" int "max_h" int}]) -> str (24-bit ANSI truecolor half-block render)` |
| `gfx/to-bmp` | `(gfx/to-bmp fb) -> byte-list (uncompressed 24-bit BMP)` |
| `gfx/to-ppm` | `(gfx/to-ppm fb) -> byte-list (binary P6 PPM)` |

### `git` (2)

| Builtin | Signature |
| --- | --- |
| `git/rev` | `(git/rev [dir]) -> str [cap: git]` |
| `git/status` | `(git/status [dir]) -> str [cap: git]` |

### `glob` (2)

| Builtin | Signature |
| --- | --- |
| `glob/filter` | `(glob/filter pat xs) -> list of strings in xs matching glob pat (* ? [...] \)` |
| `glob/match?` | `(glob/match? pat text) -> bool (* ? [...] \)` |

### `graph` (1)

| Builtin | Signature |
| --- | --- |
| `graph/topo-sort` | `(graph/topo-sort adj-map) -> topo order list (edge u->[v] puts u before v, lex tie-break, auto-includes target-only nodes; errors on cycle)` |

### `gzip` (2)

| Builtin | Signature |
| --- | --- |
| `gzip/compress-bytes` | `(gzip/compress-bytes bytes) -> RFC 1952 gzip byte list 0..255 (NUL-safe)` |
| `gzip/decompress-bytes` | `(gzip/decompress-bytes gz-bytes) -> decompressed byte list 0..255 (verifies CRC-32/ISIZE, max 16 MiB)` |

### `hash` (15)

| Builtin | Signature |
| --- | --- |
| `hash/adler32-bytes` | `(hash/adler32-bytes bytes) -> 8-char RFC 1950 Adler-32 lowercase hex (0..255, NUL-safe)` |
| `hash/crc32` | `(hash/crc32 s) -> 8-char IEEE CRC-32 lowercase hex` |
| `hash/crc32-bytes` | `(hash/crc32-bytes bytes) -> 8-char IEEE CRC-32 lowercase hex (0..255, NUL-safe)` |
| `hash/fnv1a` | `(hash/fnv1a s) -> 16-char 64-bit FNV-1a lowercase hex` |
| `hash/hmac-sha1` | `(hash/hmac-sha1 key msg) -> 40-char HMAC-SHA1 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/hmac-sha1-bytes` | `(hash/hmac-sha1-bytes key-bytes msg-bytes) -> 40-char HMAC-SHA1 hex (builtin, 0..255, NUL-safe) [cap: crypto-hash]` |
| `hash/hmac-sha256` | `(hash/hmac-sha256 key msg) -> 64-char HMAC-SHA256 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/hmac-sha256-bytes` | `(hash/hmac-sha256-bytes key-bytes msg-bytes) -> 64-char HMAC-SHA256 hex (builtin, 0..255, NUL-safe) [cap: crypto-hash]` |
| `hash/hmac-sha512` | `(hash/hmac-sha512 key msg) -> 128-char HMAC-SHA512 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/sha1` | `(hash/sha1 text) -> 40-char SHA-1 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/sha1-bytes` | `(hash/sha1-bytes bytes) -> 40-char SHA-1 hex (builtin, 0..255, NUL-safe) [cap: crypto-hash]` |
| `hash/sha256` | `(hash/sha256 text) -> 64-char SHA-256 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/sha256-bytes` | `(hash/sha256-bytes bytes) -> 64-char SHA-256 hex (builtin, 0..255, NUL-safe) [cap: crypto-hash]` |
| `hash/sha512` | `(hash/sha512 text) -> 128-char SHA-512 hex (builtin; disable via --deny crypto-hash) [cap: crypto-hash]` |
| `hash/sha512-bytes` | `(hash/sha512-bytes bytes) -> 128-char SHA-512 hex (builtin, 0..255, NUL-safe) [cap: crypto-hash]` |

### `hex` (4)

| Builtin | Signature |
| --- | --- |
| `hex/decode` | `(hex/decode hex) -> str (errors on odd/invalid/NUL)` |
| `hex/decode-bytes` | `(hex/decode-bytes hex) -> list of ints 0..255` |
| `hex/encode` | `(hex/encode s) -> lowercase hex str` |
| `hex/encode-bytes` | `(hex/encode-bytes bytes) -> lowercase hex str (0..255)` |

### `host` (1)

| Builtin | Signature |
| --- | --- |
| `host/call` | `(host/call port cmd [arg]) -> val (invoke host-mounted device port; fails closed if unmounted)` |

### `http` (6)

| Builtin | Signature |
| --- | --- |
| `http/download` | `(http/download url dest-path [{"method" str "headers" map "body" str "timeout_ms" int}]) -> {status,headers,bytes} (NUL-safe binary download; jailed under --fs-root) [cap: http,fs-write]` |
| `http/get` | `(http/get url) -> str [cap: http]` |
| `http/parallel` | `(http/parallel reqs [{"max_jobs" int}]) -> list of {ok,status,body,error} (<=128 reqs; item: url str or http/req map incl. include_headers/body_bytes/out_file; adds headers/bytes when present and returns byte list body for body_bytes; max_jobs 1..32 def 4; error is nil when ok) [cap: http]` |
| `http/post` | `(http/post url body [content-type]) -> str [cap: http]` |
| `http/req` | `(http/req {"url" str "method" str "headers" map "body" str "timeout_ms" int "include_headers" bool "body_bytes" bool "out_file" str}) -> {status,body} (follows <=10 http/https redirects; adds lowercased headers map with duplicates joined by ", " when include_headers/body_bytes/out_file is set; body_bytes returns byte list <=16 MiB; out_file requires fs-write, is jailed under --fs-root, is mutually exclusive with body_bytes, and returns {status,headers,body:"",bytes}) [cap: http]` |
| `http/serve` | `(http/serve {"host" str "port" int "max_requests" int "timeout_ms" int "on_listen" (fn ({host,port}))} (fn ({method,path,query,target,headers,body,remote}) -> str\|{status,headers,body,stop})) -> {served,host,port} (defaults: 127.0.0.1, port 0, unlimited; lowercased req headers; 64KiB hdr/4MiB body cap) [cap: net-listen]` |

### `ini` (2)

| Builtin | Signature |
| --- | --- |
| `ini/encode` | `(ini/encode m) -> INI str (coerces vals via to-str; auto-quotes edge spaces/quotes; no trailing newline)` |
| `ini/parse` | `(ini/parse text) -> map of section -> map of key -> str (top-level ""; strips outer quotes; keeps empty [sec])` |

### `int` (1)

| Builtin | Signature |
| --- | --- |
| `int/format` | `(int/format n radix) -> lowercase base-radix str (radix 2..36)` |

### `io` (4)

| Builtin | Signature |
| --- | --- |
| `io/read-stdin` | `(io/read-stdin) -> str` |
| `io/read-stdin-bytes` | `(io/read-stdin-bytes [max-bytes]) -> list of ints 0..255 (NUL-safe, EINTR-safe; max 0..16777216, default 16777216; errors if input exceeds limit)` |
| `io/write-stderr-bytes` | `(io/write-stderr-bytes bytes) -> int byte count written raw to stderr (NUL-safe; allowed in --json mode)` |
| `io/write-stdout-bytes` | `(io/write-stdout-bytes bytes) -> int byte count written raw to stdout (NUL-safe; errors in --json mode or on broken pipe/write failure)` |

### `ipc` (4)

| Builtin | Signature |
| --- | --- |
| `ipc/available?` | `(ipc/available?) -> bool (true iff started with valid --ipc-fds and not closed; never errors)` |
| `ipc/close` | `(ipc/close) -> true (close child IPC pipe fds and set ipc/available? to false; idempotent)` |
| `ipc/read-line` | `(ipc/read-line [timeout-ms]) -> str\|nil (reads line from parent IPC pipe stripping \n/\r\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap)` |
| `ipc/write` | `(ipc/write data [timeout-ms]) -> true (write str to parent IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms)` |

### `json` (6)

| Builtin | Signature |
| --- | --- |
| `json/encode` | `(json/encode val [pretty?]) -> json-str (preserves map key order; errors on fn/macro)` |
| `json/merge-patch` | `(json/merge-patch target patch) -> RFC 7396 merged value` |
| `json/parse` | `(json/parse json-str) -> val` |
| `json/ptr` | `(json/ptr val ptr [default]) -> val (RFC 6901 JSON Pointer)` |
| `json/query` | `(json/query json-str query) -> str [cap: json-query]` |
| `json/valid?` | `(json/valid? json-str) -> bool (true iff json-str parses as valid JSON)` |

### `jsonl` (2)

| Builtin | Signature |
| --- | --- |
| `jsonl/encode` | `(jsonl/encode xs) -> newline-delimited compact JSON str` |
| `jsonl/parse` | `(jsonl/parse text) -> list of parsed JSON values per line` |

### `jwt` (1)

| Builtin | Signature |
| --- | --- |
| `jwt/decode` | `(jwt/decode token) -> {header:map,payload:map,signature:str} (decode-only; pair with hash/hmac-sha256 to verify)` |

### `list` (54)

| Builtin | Signature |
| --- | --- |
| `list/all?` | `(list/all? pred xs) -> bool` |
| `list/any?` | `(list/any? pred xs) -> bool` |
| `list/chunk` | `(list/chunk xs n) -> list of sublists of len <= n` |
| `list/compact` | `(list/compact xs) -> new list with nil and false elements removed` |
| `list/contains?` | `(list/contains? xs item) -> bool` |
| `list/count` | `(list/count pred xs) -> int count of elements where (pred el) is truthy` |
| `list/dedupe` | `(list/dedupe xs) -> list removing consecutive duplicates (deep structural)` |
| `list/distinct-by` | `(list/distinct-by f xs) -> deduplicated list keeping first element per distinct (f el)` |
| `list/drop` | `(list/drop xs n) -> list` |
| `list/drop-last` | `(list/drop-last xs n) -> xs without last n elements (n<=0 -> xs, n>=len -> ())` |
| `list/drop-while` | `(list/drop-while pred xs) -> tail starting at first element where (pred el) is falsy` |
| `list/enumerate` | `(list/enumerate xs) -> list of (idx item) pairs` |
| `list/filter` | `(list/filter f xs) -> list` |
| `list/find` | `(list/find pred xs [default]) -> val\|nil` |
| `list/find-index` | `(list/find-index pred xs) -> 0-based index of first matching element or -1` |
| `list/flat-map` | `(list/flat-map f xs) -> list` |
| `list/flatten` | `(list/flatten xs) -> list (1 level)` |
| `list/flatten-deep` | `(list/flatten-deep xs) -> recursively flattened list (depth limit 512)` |
| `list/frequencies` | `(list/frequencies xs) -> map of (to-str el) -> count` |
| `list/frequencies-by` | `(list/frequencies-by f xs) -> map of (to-str (f el)) -> count` |
| `list/group-by` | `(list/group-by key-fn xs) -> map of key -> list` |
| `list/index-by` | `(list/index-by key-fn xs) -> map of (to-str (key-fn el)) -> el (later wins on collision)` |
| `list/index-of` | `(list/index-of xs item) -> int index or -1` |
| `list/init` | `(list/init xs) -> all elements except last (() if empty)` |
| `list/interleave` | `(list/interleave xs ys) -> interleaved list (x0 y0 x1 y1 ...) up to shorter list` |
| `list/interpose` | `(list/interpose sep xs) -> new list with sep inserted between elements of xs` |
| `list/last` | `(list/last xs) -> last val\|nil` |
| `list/map` | `(list/map f xs) -> list` |
| `list/max-by` | `(list/max-by f xs) -> element maximizing (f el), or nil` |
| `list/min-by` | `(list/min-by f xs) -> element minimizing (f el), or nil` |
| `list/partition` | `(list/partition pred xs) -> (matched unmatched)` |
| `list/product` | `(list/product xs) -> int (1 if empty; 64-bit wrapping)` |
| `list/reduce` | `(list/reduce f init xs) -> val (calls (f acc item))` |
| `list/reject` | `(list/reject pred xs) -> list of elements where (pred el) is falsy` |
| `list/repeat` | `(list/repeat n val) -> list of n copies of val (n <= 0 -> ())` |
| `list/reverse` | `(list/reverse xs) -> new reversed list` |
| `list/rotate` | `(list/rotate xs n) -> list rotated left by n positions (neg rotates right)` |
| `list/scan` | `(list/scan f init xs) -> list of running prefix-fold values starting with init` |
| `list/set` | `(list/set xs idx val) -> new list with element at idx replaced (neg idx ok, errors if OOB)` |
| `list/slice` | `(list/slice xs start [end]) -> sub-list ([start, end) exclusive end, neg idx ok)` |
| `list/sort` | `(list/sort xs) -> new sorted list (int or str asc)` |
| `list/sort-by` | `(list/sort-by key-fn xs) -> new sorted list (asc)` |
| `list/sort-with` | `(list/sort-with cmp-fn xs) -> new stably sorted list using (cmp-fn a b) -> int (<0,0,>0)` |
| `list/span` | `(list/span pred xs) -> ((take-while pred xs) (drop-while pred xs)) in one pass` |
| `list/split-at` | `(list/split-at xs n) -> ((take xs n) (drop xs n))` |
| `list/sum` | `(list/sum xs) -> int` |
| `list/take` | `(list/take xs n) -> list` |
| `list/take-last` | `(list/take-last xs n) -> last n elements of xs (n<=0 -> (), n>=len -> xs)` |
| `list/take-while` | `(list/take-while pred xs) -> leading elements while (pred el) is truthy` |
| `list/transpose` | `(list/transpose rows) -> transposed list of lists (truncates to shortest row)` |
| `list/unique` | `(list/unique xs) -> deduplicated list` |
| `list/window` | `(list/window xs n) -> list of sliding windows of length n (n > 0)` |
| `list/zip` | `(list/zip xs ys) -> list of (x y) pairs` |
| `list/zip-with` | `(list/zip-with f xs ys) -> list of (f x y) up to shorter list` |

### `map` (10)

| Builtin | Signature |
| --- | --- |
| `map/compact` | `(map/compact m) -> new map omitting entries whose value is nil` |
| `map/deep-merge` | `(map/deep-merge m...) -> recursively merged map (preserves nil values)` |
| `map/diff` | `(map/diff a b) -> {added:map,removed:list,changed:map} (shallow key diff; removed preserves a-order, changed k->{old,new})` |
| `map/filter` | `(map/filter pred m) -> new map keeping (pred k v)` |
| `map/from-entries` | `(map/from-entries pairs) -> map from list of (k v) 2-element lists` |
| `map/invert` | `(map/invert m) -> new map swapping (to-str v) -> k` |
| `map/map-keys` | `(map/map-keys f m) -> new map with (to-str (f k)) keys (later key wins on collision)` |
| `map/map-vals` | `(map/map-vals f m) -> new map with (f v) values` |
| `map/merge` | `(map/merge m...) -> new merged map` |
| `map/rename-keys` | `(map/rename-keys m kmap) -> new map renaming keys present in kmap (later key wins on collision)` |

### `math` (14)

| Builtin | Signature |
| --- | --- |
| `math/abs` | `(math/abs n) -> int (errors on INT64_MIN overflow)` |
| `math/clamp` | `(math/clamp n lo hi) -> int clamped to [lo, hi]` |
| `math/comb` | `(math/comb n k) -> exact binomial coefficient C(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)` |
| `math/divmod` | `(math/divmod a b) -> (quot rem) pair (truncating toward 0; errors on /0 or INT64_MIN/-1)` |
| `math/eval` | `(math/eval expr) -> str [cap: math-float]` |
| `math/factorial` | `(math/factorial n) -> exact int n! for n in 0..20 (errors on <0 or overflow)` |
| `math/gcd` | `(math/gcd a b) -> non-negative int GCD (errors on INT64_MIN overflow)` |
| `math/isqrt` | `(math/isqrt n) -> exact floor(sqrt(n)) int for n >= 0` |
| `math/lcm` | `(math/lcm a b) -> non-negative int LCM (errors on overflow)` |
| `math/log2` | `(math/log2 n) -> exact floor(log2(n)) int for n > 0` |
| `math/perm` | `(math/perm n k) -> exact k-permutations P(n, k) for n >= 0 (0 if k<0 or k>n; errors on overflow)` |
| `math/pow` | `(math/pow base exp) -> int (exp >= 0)` |
| `math/sign` | `(math/sign n) -> -1, 0, or 1` |
| `math/stats` | `(math/stats xs) -> {count,sum,min,max,mean,median} (all ints) for non-empty int list` |

### `mcp` (1)

| Builtin | Signature |
| --- | --- |
| `mcp/serve` | `(mcp/serve tools [{"name" str "version" str}]) -> {handled} (pure-core JSON-RPC 2.0 MCP stdio server; tools:{name:{"description" str "schema" map "annotations" map "handler" (fn (args) -> str\|json)}}; errors->isError:true; handled counts valid msgs incl notifications)` |

### `md` (1)

| Builtin | Signature |
| --- | --- |
| `md/blocks` | `(md/blocks md-str) -> list of fenced shimu code strings` |

### `net` (11)

| Builtin | Signature |
| --- | --- |
| `net/cidr-contains?` | `(net/cidr-contains? cidr ip) -> bool (strict IPv4 CIDR; masks host bits; errors on invalid)` |
| `net/cidr-info` | `(net/cidr-info cidr) -> {network:str,broadcast:str,mask:str,prefix:int,count:int} (strict IPv4; masks host bits)` |
| `net/cidr-overlap?` | `(net/cidr-overlap? cidr1 cidr2) -> bool (true if two strict IPv4 CIDRs share any address)` |
| `net/cidr-subnets` | `(net/cidr-subnets cidr new-pfx) -> list of canonical child CIDR strs (masks host bits, new-pfx in pfx..32, max 1024)` |
| `net/dns` | `(net/dns host) -> sorted unique list of IP address strings [cap: net]` |
| `net/int-to-ip` | `(net/int-to-ip n) -> dotted IPv4 str for int 0..4294967295` |
| `net/ip-to-int` | `(net/ip-to-int ip) -> int 0..4294967295 (strict IPv4, no leading zeros)` |
| `net/ip-valid?` | `(net/ip-valid? s) -> bool (strict dotted IPv4 check, no leading zeros)` |
| `net/port-open?` | `(net/port-open? host port [timeout-ms]) -> bool (default 2000ms; returns false on refused/timeout/DNS fail) [cap: net]` |
| `net/tcp-req` | `(net/tcp-req host port payload [timeout-ms]) -> str (send, half-close, read <=4 MiB; default 5000ms; errors on timeout/NUL) [cap: net]` |
| `net/unix-req` | `(net/unix-req sock-path payload [timeout-ms]) -> str (AF_UNIX request <=4 MiB; jailed under --fs-root; default 5000ms) [cap: net]` |

### `path` (9)

| Builtin | Signature |
| --- | --- |
| `path/abs` | `(path/abs p) -> str (lexical absolute normalized path using sys/cwd if relative; works on non-existent paths)` |
| `path/abs?` | `(path/abs? p) -> bool (true if p is lexical absolute POSIX or Windows drive path)` |
| `path/basename` | `(path/basename p) -> str` |
| `path/dirname` | `(path/dirname p) -> str` |
| `path/ext` | `(path/ext p) -> str (extension with leading dot or empty)` |
| `path/join` | `(path/join parts...) -> str` |
| `path/norm` | `(path/norm p) -> str (lexical path normalization)` |
| `path/rel` | `(path/rel base target) -> lexical relative path (errors if abs/rel mixed or ascending past '..')` |
| `path/stem` | `(path/stem p) -> str (basename without extension)` |

### `peg` (2)

| Builtin | Signature |
| --- | --- |
| `peg/match` | `(peg/match grammar start text) -> {ok,end,match,rest,captures} prefix byte-PEG (pats: str\|("lit" s)\|("any")\|("range" lo hi)\|("class"\|"not-class" chars)\|("seq"\|"choice" p...)\|("star"\|"plus"\|"opt"\|"not"\|"and" p)\|("ref" rule)\|("cap" tag p); captures:[{tag,text,start,end}]; max depth 128, 50000 steps)` |
| `peg/parse` | `(peg/parse grammar start text) -> {ok,end,match,rest,captures} full-input byte-PEG (ok iff end==len; partial match clears captures; same pat ops/limits as peg/match)` |

### `proc` (11)

| Builtin | Signature |
| --- | --- |
| `proc/close-stdin` | `(proc/close-stdin handle) -> true (close spawned child stdin; idempotent) [cap: exec]` |
| `proc/ipc-close` | `(proc/ipc-close handle) -> true (half-close parent write end of spawned child IPC pipe; idempotent) [cap: exec]` |
| `proc/ipc-read-line` | `(proc/ipc-read-line handle [timeout-ms]) -> str\|nil (reads line from spawned child IPC pipe stripping \n/\r\n; nil on EOF; timeout_ms 0..300000 def 5000, 0=block; 4 MiB line cap) [cap: exec]` |
| `proc/ipc-write` | `(proc/ipc-write handle data [timeout-ms]) -> true (write str to spawned child IPC pipe; SIGPIPE-safe catchable error; optional timeout 1..300000ms) [cap: exec]` |
| `proc/kill` | `(proc/kill handle [sig]) -> true (send TERM\|KILL\|INT\|HUP\|USR1\|USR2 to spawned child; default TERM) [cap: exec]` |
| `proc/parallel` | `(proc/parallel jobs [{"max_jobs" int "timeout_ms" int}]) -> list of {code,out,err,timed_out} (<=256 jobs; item: argv list or {argv,stdin,cwd,env,timeout_ms}; max_jobs 1..64 def 4; timeout_ms 1..300000) [cap: exec]` |
| `proc/read-line` | `(proc/read-line handle [timeout-ms]) -> str\|nil (reads line stripping \n/\r\n; nil on EOF; errors on timeout [1..300000 def 5000ms] or >4 MiB line) [cap: exec]` |
| `proc/run` | `(proc/run argv [{"stdin" str "stdin_bytes" bytes "cwd" str "env" map "timeout_ms" int "inherit_tty" bool}]) -> {code,out,err} (env merges onto inherited env; inherit_tty passes parent stdio directly) [cap: exec]` |
| `proc/spawn` | `(proc/spawn argv [{"cwd" str "env" map "stderr" "null"\|"merge" "inherit_tty" bool "ipc" bool}]) -> {id,pid,[ipc_fds]} (interactive child handle; default stderr:"null"; inherit_tty inherits parent stdio and forbids stderr; ipc adds child fds (3 4); max 32 open handles) [cap: exec]` |
| `proc/wait` | `(proc/wait handle [timeout-ms]) -> {code,timed_out} (wait/reap spawned child; timeout_ms 0=wait; frees handle when reaped) [cap: exec]` |
| `proc/write` | `(proc/write handle data [timeout-ms]) -> true (write str to spawned child stdin; optional timeout 1..300000ms) [cap: exec]` |

### `rand` (2)

| Builtin | Signature |
| --- | --- |
| `rand/int` | `(rand/int [lo] hi) -> int in [lo, hi) (default lo=0)` |
| `rand/seed` | `(rand/seed n) -> nil (seeds deterministic SplitMix64 PRNG)` |

### `re` (3)

| Builtin | Signature |
| --- | --- |
| `re/find-all` | `(re/find-all pat text) -> list of non-overlapping matches (byte-oriented POSIX ERE; errors on invalid regex) [cap: regex]` |
| `re/match?` | `(re/match? pat text) -> bool (byte-oriented POSIX ERE, dotall; errors on invalid regex) [cap: regex]` |
| `re/replace` | `(re/replace pat repl text) -> str (byte-oriented POSIX ERE, literal repl; errors on invalid regex) [cap: regex]` |

### `self` (8)

| Builtin | Signature |
| --- | --- |
| `self/asset-read` | `(self/asset-read name) -> str contents of bundled asset (errors if missing or contains NUL byte)` |
| `self/asset-read-bytes` | `(self/asset-read-bytes name) -> list of byte ints 0..255 of bundled asset (NUL-safe)` |
| `self/assets` | `(self/assets) -> sorted list of bundled virtual asset names (empty unless bundled with assets)` |
| `self/bootstrap` | `(self/bootstrap [path [opts]]) -> {ok,path,sysroot,stage1_path,stage1_include,bytes,target,compiler,runtime,gen1_bytes,gen1_sha256,gen2_bytes,gen2_sha256,gen3_bytes,gen3_sha256,s1_fixpoint,s2_gen1_bytes,s2_gen1_sha256,s2_gen2_bytes,s2_gen2_sha256,s2_gen3_bytes,s2_gen3_sha256,s2_fixpoint,fixpoint,smoke_out,verified,elapsed_ms} (zero-GCC Stage-0 -> Stage-1 C89 -> Stage-2 C99-subset compiler on a linux-x86_64 host with exec: bit-exact fixpoint of Stage-1 and Stage-2 + C99 smoke test + C99 sysroot; a different host gets only the linux-x86_64 Stage-1 compiler and verified false; opts: {"verbose" bool}) [cap: fs-write]` |
| `self/bundle` | `(self/bundle script out [{"target" "c"\|"sh" "allow" str "deny" str "fs_root" str "md" bool "assets" map}]) -> {ok,path,target,compiler} (default target "c" also needs c-compiler; "sh" requires --pure-sh; assets:{name:path\|bytes}) [cap: fs-read,fs-write]` |
| `self/compile` | `(self/compile [path]) -> {ok,path,compiler,runtime,verified} (writes <path>.id) [cap: c-compiler,fs-write]` |
| `self/emit-c` | `(self/emit-c) -> c99-source-str` |
| `self/install` | `(self/install [path]) -> {ok,path,compiler,runtime,verified} [cap: c-compiler,fs-write]` |

### `semver` (4)

| Builtin | Signature |
| --- | --- |
| `semver/compare` | `(semver/compare a b) -> -1\|0\|1 (SemVer 2.0.0 precedence)` |
| `semver/parse` | `(semver/parse s) -> {major,minor,patch,pre,build} (SemVer 2.0.0)` |
| `semver/satisfies?` | `(semver/satisfies? ver range) -> bool (SemVer 2.0.0 range: \|\| OR, space AND; ops * = != < <= > >= ^ ~ attached)` |
| `semver/valid?` | `(semver/valid? s) -> bool (true iff valid SemVer 2.0.0)` |

### `set` (6)

| Builtin | Signature |
| --- | --- |
| `set/diff` | `(set/diff a b) -> deduplicated elements of a not in b` |
| `set/disjoint?` | `(set/disjoint? a b) -> bool (true if lists a and b share no equal element)` |
| `set/intersect` | `(set/intersect a b) -> deduplicated intersection list preserving order` |
| `set/subset?` | `(set/subset? a b) -> bool (true if every element of list a occurs in list b)` |
| `set/sym-diff` | `(set/sym-diff a b) -> deduplicated symmetric difference ((a\b) union (b\a))` |
| `set/union` | `(set/union a b) -> deduplicated union list preserving order` |

### `sh` (1)

| Builtin | Signature |
| --- | --- |
| `sh/exec` | `(sh/exec cmd) -> {code,out} [cap: exec]` |

### `str` (57)

| Builtin | Signature |
| --- | --- |
| `str/blank?` | `(str/blank? s) -> bool (true if empty or only ASCII space/tab/CR/LF)` |
| `str/byte-at` | `(str/byte-at s idx) -> int 0..255 (neg idx ok)` |
| `str/camel-case` | `(str/camel-case s) -> ASCII camelCase str (splits separators & camelCase/acronyms)` |
| `str/capitalize` | `(str/capitalize s) -> ASCII capitalized str (first upper, rest lower)` |
| `str/chars` | `(str/chars s) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)` |
| `str/common-prefix` | `(str/common-prefix xs) -> longest common byte prefix str of string list ("" if empty)` |
| `str/common-suffix` | `(str/common-suffix xs) -> longest common byte suffix str of string list ("" if empty)` |
| `str/compare` | `(str/compare a b) -> -1\|0\|1` |
| `str/const-eq?` | `(str/const-eq? a b) -> constant-time byte equality bool` |
| `str/contains?` | `(str/contains? s sub) -> bool` |
| `str/count` | `(str/count s sub) -> non-overlapping occurrence count int` |
| `str/dedent` | `(str/dedent s) -> strip common leading spaces/tabs` |
| `str/distance` | `(str/distance a b) -> Levenshtein edit distance int (bytes)` |
| `str/ends-with?` | `(str/ends-with? s sfx) -> bool` |
| `str/ensure-prefix` | `(str/ensure-prefix s pfx) -> str starting with pfx (unchanged if already present)` |
| `str/ensure-suffix` | `(str/ensure-suffix s sfx) -> str ending with sfx (unchanged if already present)` |
| `str/escape-regex` | `(str/escape-regex s) -> str escaping POSIX ERE metacharacters .^$*+?()[]{}\|\` |
| `str/from-bytes` | `(str/from-bytes xs) -> str (ints 1..255)` |
| `str/html-escape` | `(str/html-escape s) -> HTML-escaped str (& < > " ')` |
| `str/html-unescape` | `(str/html-unescape s) -> HTML-unescaped str (&amp; &lt; &gt; &quot; &apos; &#N; &#xH;/&#XH;; leaves unknown/NUL/surrogate/OOB literal)` |
| `str/indent` | `(str/indent s prefix) -> prefix every line in s` |
| `str/index-of` | `(str/index-of s sub [start]) -> int (byte idx or -1; optional start offset, start<0 -> 0)` |
| `str/join` | `(str/join xs sep) -> str` |
| `str/kebab-case` | `(str/kebab-case s) -> ASCII kebab-case str (splits separators & camelCase/acronyms)` |
| `str/last-index-of` | `(str/last-index-of s sub) -> int (last byte idx or -1; "" -> len)` |
| `str/len` | `(str/len s) -> int (byte length)` |
| `str/lines` | `(str/lines s) -> list (strips CRLF and single trailing newline)` |
| `str/lower` | `(str/lower s) -> str (ASCII)` |
| `str/pad-center` | `(str/pad-center s width [ch]) -> center-padded str` |
| `str/pad-left` | `(str/pad-left s width [ch]) -> str` |
| `str/pad-right` | `(str/pad-right s width [ch]) -> str` |
| `str/pascal-case` | `(str/pascal-case s) -> ASCII PascalCase str (splits separators & camelCase/acronyms)` |
| `str/repeat` | `(str/repeat s n) -> str (n <= 0 returns "")` |
| `str/replace` | `(str/replace s old new) -> str (replaces all occurrences)` |
| `str/replace-first` | `(str/replace-first s old new) -> str (replaces first occurrence only)` |
| `str/reverse` | `(str/reverse s) -> str (byte reverse)` |
| `str/rsplit-once` | `(str/rsplit-once s sep) -> (before after) on last sep, or nil if not found` |
| `str/shell-quote` | `(str/shell-quote s) -> POSIX single-quoted shell-safe str` |
| `str/shell-split` | `(str/shell-split s) -> list of shlex-tokenized argv strs (quotes, \ escapes; errors on unclosed quote/trailing \)` |
| `str/slice` | `(str/slice s start [end]) -> str ([start, end) exclusive end, byte offsets, neg idx ok)` |
| `str/slugify` | `(str/slugify s) -> lowercase ASCII hyphen-slug` |
| `str/snake-case` | `(str/snake-case s) -> ASCII snake_case str (splits separators & camelCase/acronyms)` |
| `str/split` | `(str/split s sep) -> list ("" sep splits bytes)` |
| `str/split-once` | `(str/split-once s sep) -> (before after) on first sep, or nil if not found` |
| `str/split-ws` | `(str/split-ws s) -> list of whitespace-delimited non-empty words` |
| `str/starts-with?` | `(str/starts-with? s pfx) -> bool` |
| `str/strip-prefix` | `(str/strip-prefix s pfx) -> str with leading pfx removed once if present` |
| `str/strip-suffix` | `(str/strip-suffix s sfx) -> str with trailing sfx removed once if present` |
| `str/template` | `(str/template tpl map) -> str (replaces {{key}})` |
| `str/title` | `(str/title s) -> ASCII Title Case (uppercase letter after non-letter, lowercase rest)` |
| `str/to-bytes` | `(str/to-bytes s) -> list of byte ints 0..255` |
| `str/trim` | `(str/trim s [chars]) -> str (default ASCII whitespace)` |
| `str/trim-left` | `(str/trim-left s [chars]) -> str (trim leading whitespace or chars)` |
| `str/trim-right` | `(str/trim-right s [chars]) -> str (trim trailing whitespace or chars)` |
| `str/truncate` | `(str/truncate s max-len [ellipsis]) -> byte-truncated str (default "..."; trims ellipsis if <= len)` |
| `str/upper` | `(str/upper s) -> str (ASCII)` |
| `str/wrap` | `(str/wrap s width) -> word-wrap paragraphs to width` |

### `svg` (1)

| Builtin | Signature |
| --- | --- |
| `svg/render` | `(svg/render hiccup) -> escaped XML/SVG/HTML str (node: (tag-str [attrs-map] child...)\|str\|int\|bool\|nil; sorted attrs, nil/false omitted, true="true", max depth 128)` |

### `sys` (29)

| Builtin | Signature |
| --- | --- |
| `sys/api` | `(sys/api) -> map` |
| `sys/arch` | `(sys/arch) -> "x86_64"\|"arm64"\|"arm"\|"x86"\|"riscv64"\|"ppc64le"\|"s390x"\|"unknown"` |
| `sys/args` | `(sys/args) -> list of CLI script args (index 0 is first arg, excludes script path)` |
| `sys/cap?` | `(sys/cap? name) -> bool` |
| `sys/caps` | `(sys/caps) -> map` |
| `sys/cpu-count` | `(sys/cpu-count) -> online CPU count int (>= 1) [cap: sys-info]` |
| `sys/cwd` | `(sys/cwd) -> str` |
| `sys/disk` | `(sys/disk [path]) -> {total,free,avail} filesystem space in bytes (default "."; jailed under --fs-root) [cap: sys-info]` |
| `sys/exit` | `(sys/exit [code]) -> exits process with code` |
| `sys/home` | `(sys/home) -> interpreter home directory str (zero env vars; <exe-dir> or ../share/shimu)` |
| `sys/hostname` | `(sys/hostname) -> host name str [cap: sys-info]` |
| `sys/main?` | `(sys/main?) -> bool (true if top-level entrypoint, false inside load/import)` |
| `sys/mem` | `(sys/mem) -> {total,free,avail} host memory in bytes [cap: sys-info]` |
| `sys/mono-ms` | `(sys/mono-ms) -> int (monotonic clock milliseconds, non-decreasing)` |
| `sys/os` | `(sys/os) -> "linux"\|"macos"\|"windows"\|"bsd"\|"unknown"` |
| `sys/pid` | `(sys/pid) -> int (process id)` |
| `sys/runtime` | `(sys/runtime) -> "sh"\|"c"` |
| `sys/script-dir` | `(sys/script-dir) -> parent directory str of current script/module or nil` |
| `sys/script-path` | `(sys/script-path) -> canonical realpath str of current script/module or nil` |
| `sys/shell` | `(sys/shell) -> str` |
| `sys/sleep` | `(sys/sleep ms) -> nil (sleep integer milliseconds)` |
| `sys/spec` | `(sys/spec) -> map` |
| `sys/time` | `(sys/time) -> int (unix epoch seconds)` |
| `sys/time-ms` | `(sys/time-ms) -> int (UTC unix epoch milliseconds)` |
| `sys/trap` | `(sys/trap sig handler) -> true (sig: "INT"\|"TERM"\|"HUP"\|"USR1"\|"USR2"; handler: (fn (sig))\|nil\|"default"\|"ignore"; safe synchronous delivery; sys/sleep wakes to run trap then resumes if handler returns)` |
| `sys/uid` | `(sys/uid) -> effective numeric UID int [cap: sys-info]` |
| `sys/user` | `(sys/user) -> effective username str [cap: sys-info]` |
| `sys/version` | `(sys/version) -> str` |
| `sys/which` | `(sys/which cmd) -> executable path str or nil [cap: fs-read]` |

### `table` (1)

| Builtin | Signature |
| --- | --- |
| `table/format` | `(table/format headers rows) -> aligned Markdown table str (escapes \| and newlines)` |

### `tar` (2)

| Builtin | Signature |
| --- | --- |
| `tar/pack` | `(tar/pack entries) -> POSIX ustar byte list 0..255 (entries: {name,bytes\|data,type:"file"\|"dir"\|"symlink",mode:int 0..4095,mtime:0..8589934591,linkname})` |
| `tar/unpack` | `(tar/unpack tar-bytes) -> list of {name,type,mode,size,mtime,linkname,bytes} maps (type: "file"\|"dir"\|"symlink"\|"other"; verifies ustar checksum)` |

### `time` (5)

| Builtin | Signature |
| --- | --- |
| `time/format-iso` | `(time/format-iso epoch) -> UTC ISO-8601 YYYY-MM-DDTHH:MM:SSZ` |
| `time/make-utc` | `(time/make-utc y m d [H M S]) -> UTC unix epoch int (3 or 6 args, strict Gregorian 0001..9999)` |
| `time/now-iso` | `(time/now-iso) -> current UTC ISO-8601 str` |
| `time/parse-iso` | `(time/parse-iso iso-str) -> UTC unix epoch int` |
| `time/parts` | `(time/parts epoch) -> {year,month,day,hour,min,sec,wday,yday} UTC map (0001..9999; wday 0=Sun..6=Sat, yday 1..366)` |

### `toml` (2)

| Builtin | Signature |
| --- | --- |
| `toml/encode` | `(toml/encode map) -> canonical TOML 1.0 str (sorted keys, scalars before [table]/[[array]]; strings incl parsed floats/datetimes emit as quoted TOML strings; rejects nil/fn values, depth <=64)` |
| `toml/parse` | `(toml/parse text) -> map (pure-core TOML 1.0 parser: strict UTF-8, bare/quoted/dotted keys, [table], [[array]], basic/literal/multiline strings, hex/oct/bin/dec ints, bools, floats & RFC 3339 datetimes as str, arrays, closed inline tables; <=4 MiB, depth <=64)` |

### `tty` (9)

| Builtin | Signature |
| --- | --- |
| `tty/confirm` | `(tty/confirm label [default]) -> bool (writes [y/N]\|[Y/n] to stderr, reads y/yes/n/no; empty/EOF -> default-bool false; errors on invalid)` |
| `tty/isatty?` | `(tty/isatty? [stream]) -> bool (stream: "stdin"\|"stdout"\|"stderr", default "stdout")` |
| `tty/prompt` | `(tty/prompt label [default]) -> str or nil (prompts on stderr; blank line or EOF returns the string default, or "" if omitted; pass nil for "" on blank line and nil on EOF)` |
| `tty/prompt-secret` | `(tty/prompt-secret label [default]) -> str or nil (echo-disabled secret prompt on stderr; same default/EOF semantics as tty/prompt)` |
| `tty/read-event` | `(tty/read-event [timeout-ms]) -> event map ({type:"down"\|"repeat"\|"up"\|"timeout"\|"eof",key,code,ctrl,alt,shift,protocol:"kitty"\|"vt"\|"synth"\|"none"} or SGR mouse {type:"mouse",action:"down"\|"up"\|"drag"\|"wheel-up"\|"wheel-down",button:0..5,x,y,ctrl,alt,shift,protocol:"sgr"}; special keys: up\|down\|left\|right\|home\|end\|insert\|delete\|page-up\|page-down\|enter\|escape\|space\|tab\|backspace\|f1..f35; code=0 for non-Unicode/timeout/eof; timeout-ms -1=block, 0=poll, 1..86400000 ms, def -1)` |
| `tty/read-key` | `(tty/read-key [timeout-ms]) -> key str on down/repeat or nil on timeout/eof (skips key-up and mouse events; timeout-ms -1..86400000 def -1)` |
| `tty/select` | `(tty/select label options) -> selected item (1-based index or exact text match from stdin; errors on invalid)` |
| `tty/size` | `(tty/size) -> {cols,rows,tty} terminal dimensions (fallback $COLUMNS/$LINES 1..65535 or 80x24 with tty:false)` |
| `tty/with-raw` | `(tty/with-raw [opts] thunk) -> result of (thunk) in non-canonical raw mode with guaranteed terminal restore on return/error/sys-exit/SIGTERM (opts: {"kitty" bool def true "alt_screen" bool def false "hide_cursor" bool def false "mouse" bool def false "release_ms" int 10..5000 def 120}; non-TTY stdin/stdout gracefully skips termios/escape emission)` |

### `ui` (4)

| Builtin | Signature |
| --- | --- |
| `ui/clip-get` | `(ui/clip-get) -> str (reads system clipboard) [cap: desktop]` |
| `ui/clip-set` | `(ui/clip-set text) -> true (writes system clipboard) [cap: desktop]` |
| `ui/notify` | `(ui/notify title [body]) -> true (sends desktop notification) [cap: desktop]` |
| `ui/open` | `(ui/open target) -> true (opens http/https/mailto URI or --fs-root-jailed path in default desktop app) [cap: desktop]` |

### `url` (5)

| Builtin | Signature |
| --- | --- |
| `url/decode` | `(url/decode s) -> decoded str (errors on bad escape/NUL)` |
| `url/encode` | `(url/encode s) -> RFC 3986 percent-encoded str` |
| `url/parse` | `(url/parse url) -> {scheme,userinfo,host,port,path,query,fragment,params}` |
| `url/query-encode` | `(url/query-encode m) -> sorted RFC 3986 query string` |
| `url/query-parse` | `(url/query-parse qs) -> map of decoded k -> v (optional leading '?', + as space, last wins)` |

### `utf8` (6)

| Builtin | Signature |
| --- | --- |
| `utf8/chars` | `(utf8/chars str) -> list of 1-codepoint UTF-8 strings (errors on invalid UTF-8)` |
| `utf8/codepoints` | `(utf8/codepoints str) -> list of Unicode scalar value ints (errors on invalid UTF-8)` |
| `utf8/from-codepoints` | `(utf8/from-codepoints int-list) -> UTF-8 str (encodes scalar values 1..0x10FFFF; rejects NUL 0, surrogates, >0x10FFFF)` |
| `utf8/len` | `(utf8/len str) -> int Unicode scalar value count (errors on invalid UTF-8)` |
| `utf8/slice` | `(utf8/slice str start [end]) -> codepoint-indexed UTF-8 slice (supports negative indices clamped to bounds; errors on invalid UTF-8)` |
| `utf8/valid?` | `(utf8/valid? str-or-bytes) -> bool (strict RFC 3629 UTF-8 validation; rejects overlongs, surrogates U+D800..U+DFFF, >U+10FFFF; byte 0 U+0000 is valid in byte-list inputs)` |

### `uuid` (3)

| Builtin | Signature |
| --- | --- |
| `uuid/v4` | `(uuid/v4) -> RFC 4122 v4 UUID str` |
| `uuid/v5` | `(uuid/v5 ns name) -> deterministic RFC 4122 v5 SHA-1 UUID str (ns: UUID str or "dns"\|"url"\|"oid"\|"x500")` |
| `uuid/valid?` | `(uuid/valid? s) -> bool (strict 36-char case-insensitive hex UUID 8-4-4-4-12 check)` |

### `xml` (1)

| Builtin | Signature |
| --- | --- |
| `xml/parse` | `(xml/parse text) -> Hiccup (tag attrs-map child...) symmetric with svg/render (strict UTF-8; attrs-map always {} when empty; strips comments/PIs/DOCTYPE; merges adjacent text/CDATA/entities; preserves whitespace text; rejects NUL/surrogates/mismatched tags; <=4 MiB, depth <=128)` |

### `zip` (3)

| Builtin | Signature |
| --- | --- |
| `zip/create` | `(zip/create entries) -> PKZIP archive byte list 0..255 (entries: list <=1024 of {"name" str "data" str\|byte-list "compress" bool def true}; pure-core STORE or RFC 1951 DEFLATE; <=16 MiB total; rejects path traversal/drive prefixes/duplicates)` |
| `zip/extract` | `(zip/extract zip-bytes) -> list of {name:str,bytes:list[int],size:int,crc32:int(0..4294967295)} (pure-core STORE/DEFLATE extract verifying LFH==CD, CRC-32 & size; rejects encrypted/multi-disk/unsafe paths; 16 MiB cumulative bomb cap)` |
| `zip/list` | `(zip/list zip-bytes) -> list of {name:str,size:int,compressed_size:int,method:str,crc32:int(0..4294967295)} (parses single-disk PKZIP central directory <=16 MiB, <=4096 entries; method: "store"\|"deflate"\|"unknown"; crc32 is unsigned int, use (to-int (hash/crc32-bytes b) 16) to compare)` |

