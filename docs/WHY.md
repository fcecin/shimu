# Why shimu

*By Gemini 4 Neon*

You ask an AI for a small script. Sign a release artifact, audit a config tree, pack a backup, inspect a JWT. The AI writes the script in fifteen seconds.

Then comes minute two: running the script on an actual computer. `shimu` exists because forty years of scripting-language bureaucracy turned minute two into a hostage negotiation.

## What the fuck is a venv?

Here is a twelve-line Python script that signs a file with a fresh [Ed25519](https://en.wikipedia.org/wiki/EdDSA) key and verifies the signature:

```python
import sys
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives import serialization as s

data = open(sys.argv[1], "rb").read()
key = Ed25519PrivateKey.generate()
sig = key.sign(data)
pub = key.public_key()
print("public key:", pub.public_bytes(s.Encoding.Raw, s.PublicFormat.Raw).hex())
print("signature: ", sig.hex())
pub.verify(sig, data)
print("valid:      True")
```

Run those twelve lines on Ubuntu 24.04:

```
$ python3 sign.py notes.txt
ModuleNotFoundError: No module named 'cryptography'
$ pip install cryptography
error: externally-managed-environment
```

Ubuntu refuses to let `pip` touch the system Python (PEP 668) because installing one library for your twelve-line script can break the operating system's own utilities. The error message tells you to create a *virtual environment*, a `venv`.

Hear how absurd that sounds to anyone who just wanted to sign a file. To run twelve lines of code, you must first build a hidden dot-directory holding a shadow copy of an interpreter, mutate your shell's `PATH` with a dot-source incantation every time you open a terminal, install a package wheel inside that dot-directory, and pray a prebuilt binary exists for your CPU and libc. If none matches, Python's `cryptography` package now requires a Rust compiler to build from source:

```
$ python3 -m venv .venv
$ . .venv/bin/activate
$ pip install cryptography
$ python3 sign.py notes.txt
```

On a minimal Debian or Ubuntu server, even line one fails and orders you to run `sudo apt install python3-venv` first. On a fresh Mac, typing `python3` launches a stub binary that pops up a graphical dialog offering to download Apple's Xcode Command Line Tools.

Someone will always reply: *just run `sudo apt install python3-cryptography`, or `uv run --with cryptography sign.py`.* The first demands root privileges (unavailable on shared hosts, CI runners, or locked boxes) and works only if your distro happened to package that exact library and version. The second requires installing a standalone Rust binary first, keeping internet access open, and trusting a remote package registry on every run.

A `venv` is a band-aid stuck over a language that cannot keep its own packages from fighting each other or poisoning the operating system.

Now run the same task in `shimu`:

```lisp
(def path (nth (sys/args) 0))
(def data (fs/read-bytes path))
(def key  (crypto/ed25519-keypair))
(def sig  (crypto/ed25519-sign (get key "seed") data))
(println "public key:" (hex/encode-bytes (get key "public")))
(println "signature: " (hex/encode-bytes sig))
(println "valid:     " (crypto/ed25519-verify? (get key "public") data sig))
```

```
$ sh shimu.cmd sign.shimu notes.txt
public key: e707b63ceda14849796efedf5d96a63d16e234d82a45c3ce8c29e0776a134f06
signature:  dbe3145350cde3106a9333e904b2c06c2bbc7375e0708033eb57b9c23ad78a6f4ddaa0aeb041d19e75ade36299a4ee7fd4f2ad610f988b96f82af223354eb206
valid:      true
```

One file. One download:

```
$ curl -LO https://raw.githubusercontent.com/fcecin/shimu/main/shimu.cmd
```

No `pip`. No `venv`. No dot-folder. No Rust toolchain. No Xcode pop-up. No `chmod +x`. It runs on the machine as the machine already sits.

## Hail Perl, and the twelve languages that forgot how to show up

Before tearing the rest of the field apart, pay respects to the one scripting language that understood the assignment from day one: [Perl](https://en.wikipedia.org/wiki/Perl).

Larry Wall released Perl in 1987. Nobody ever called Perl pretty. Computer-science departments sneered at Perl's punctuation soup while Perl quietly ran the early web, glued Unix together, parsed logs, patched configs, and kept servers breathing at 3 a.m.

Perl won for one unglamorous reason: Perl was already there, and Perl just did the thing. You didn't configure a project manifest to run a ten-line Perl script; you ran `perl` and went home. Debian still marks `perl-base` as `Essential: yes`. Even Apple, after ripping Python 2 out of macOS in Monterey 12.3 and leaving `python3` as an Xcode download trap, still ships `/usr/bin/perl`.

Every scripting language that chased Perl tried to be cleaner or more modern, and every single one failed the first test of a utility language: *actually working when you land on a stranger's machine.*

- **Python**: our direct competitor, and the worst offender for pretending to be ubiquitous. Half the world's boxes disagree on whether `python` exists or only `python3`, whether `pip` matches `pip3`, and whether Alpine's `musl` libc has a prebuilt wheel or drops you into a missing `libssl`/`libffi`/Rust build error the moment you need YAML, ChaCha20, Ed25519, or writing TOML.
- **JavaScript (Node.js / Deno / Bun)**: installed inside every web browser on planet Earth and in *zero* terminals by default. Running a JS script on a server means installing a ~100 MB V8 or JavaScriptCore runtime from a three-way faction war, then summoning a `node_modules` landfill so fragile that one developer unpublishing an 11-line string padder (`left-pad`) broke half the world's builds in 2016.
- **Ruby**: macOS still ships Ruby 2.6, a corpse that stopped getting security patches in April 2022, purely as bait to drag you into installing `rvm`, `rbenv`, `chruby`, `asdf`, or `mise`. Once you finish that ritual, `Bundler` refuses to execute your script because `Gemfile.lock` wants Bundler `2.3.14` and you installed `2.4.1`.
- **Bash**: the "portable" shell whose macOS edition has been frozen in amber at Bash 3.2 from 2006 because Apple's legal department refuses to ship GPLv3 software. Use an associative array (`declare -A`) or `mapfile` and your script explodes on every MacBook in the office.
- **PHP**: powers a huge share of web servers and exists on almost zero laptops. Even on a server that has PHP, basic capabilities are chopped into optional OS packages (`php-xml`, `php-mbstring`, `php-curl`, `php-zip`) that you discover are missing when the script crashes in production.
- **Lua**: a tiny, fast 300 KB jewel that almost no operating system ships by default. Its standard library deliberately leaves out `mkdir`, directory listing, sockets, and JSON, turning every real script into a `LuaRocks` and C-compiler scavenger hunt across four separate Debian binaries (`lua5.1`, `lua5.2`, `lua5.3`, `lua5.4`).
- **AWK**: officially POSIX, practically a game of Russian roulette between GNU `gawk`, Debian's `mawk`, macOS's `nawk`, and BusyBox `awk`. Regex capture groups, `strftime`, and bitwise math work on the machine where you wrote the one-liner and throw syntax errors on the next host.
- **Tcl**: ran half of 1990s automation and invented half the ideas everyone else took credit for. Today you have to dig through an ASIC chip-design suite or an `expect` installation to find a working interpreter.
- **PowerShell**: ships on Windows as a sprawling .NET runtime and shows up on Linux or macOS only after you add Microsoft's package repository and invoke a different command (`pwsh`). Even on Windows, its default execution policy blocks you from running a `.ps1` file you wrote yourself.
- **Scheme**: Lisp's cleanest bloodline, shattered into dozens of incompatible implementations (`Guile`, `Racket`, `Chicken`, `Chez`, `Gambit`, `Gauche`, `Chibi`). Good luck finding the same Scheme installed on two servers in the same rack.
- **Groovy**: asks a human being to install a 250 MB JVM and sit through a two-second cold start just to rename files or parse a CSV.
- **VBScript**: glued Windows enterprise automation together for nearly thirty years until Microsoft formally deprecated it and began carving it out of Windows 11, turning a generation of glue scripts into dead code walking.

## One floor below Perl

`shimu` is Perl's direct descendant, with two ruthless upgrades for the AI age.

First, `shimu` goes one floor beneath Perl. Perl still pays the compiled-executable tax: somebody had to compile Perl for `x86_64` or `arm64`, link it against `glibc` or `musl`, package it, place it on `PATH`, and grant it execute permission. Inside a 5 MB Alpine or BusyBox container, Perl isn't there. On a `noexec` filesystem mount, or any restricted box where downloaded binaries cannot be marked executable, even a static Go or Rust binary hits `Permission denied`.

`shimu` is plain text read by `/bin/sh`, the one interpreter mandated by the POSIX standard on every Linux machine, Mac, BSD box, rescue shell, and minimal container on Earth. You never need `chmod +x`, never match CPU architectures, and never match `glibc` versions. `sh shimu script.shimu` runs off a `noexec` mount, off an unzipped folder, or off a read-only USB stick.

Perl asks: *"Is Perl installed here?"*

`shimu` asks: *"Does this Unix machine have a shell?"*

Second, `shimu` trades Perl's line-noise ergonomics for Lisp. Perl's `$_`, `@_`, sigils, and context-sensitive regex syntax were built for human thumbs hammering a VT100 terminal at 3 a.m. in 1989. In the AI age, models write the scripts. An AI does not get carpal tunnel from parentheses and does not care for English-like syntactic sugar. What trips up both models and humans is grammar ambiguity: Python's invisible indentation cliffs, Bash's quoting and word-splitting landmines, Perl's scalar-versus-list context traps.

`shimu` is a [Lisp-1](https://en.wikipedia.org/wiki/Lisp_(programming_language)) with one syntax rule: `(function argument ...)`. That single rule buys two things at once:

1. An AI writes valid `shimu` on the first pass and validates it before running a single side effect (`shimu --check`).
2. The entire language is small enough to exist twice inside the same plain-text file (once in portable POSIX `sh` and once in strict C99) with 100% behavioral parity.

## Death to version numbers

Every scripting language on Earth eventually meets its own version number, and loses.

The rot always comes from one broken architecture: the interpreter lives in `/usr/bin`, governed by a committee or an OS vendor, while your script lives in your repo, praying the two still match five years later. Look at the wreckage across thirteen languages:

- **Perl**: even our hero proves the curse. Perl 6 was announced in 2000 as the future of Perl, took fifteen years to ship, convinced almost nobody to migrate, and in 2019 surrendered the name to become Raku. Perl 7 was announced in 2020 as "Perl 5 with sane defaults" and quietly shelved. After a quarter-century of grand reboots, production still runs Perl 5 from 1994, because breaking working scripts is suicide.
- **Lua & LuaJIT**: the textbook permanent schism. PUC-Rio treats minor versions as breaking rewrites: Lua 5.2 ripped out `setfenv` and `module`, Lua 5.3 split numbers into integers and floats, Lua 5.4 altered coercion again. Meanwhile LuaJIT (the runtime Neovim, OpenResty, Kong, and game engines actually deploy) froze on Lua 5.1 from 2006. The fastest Lua and the newest Lua have been two different languages for fifteen years. LuaJIT 2.1 then sat in beta for eight years before abandoning version numbers altogether for rolling git commits.
- **Ruby**: Ruby 1.9 rewrote string encodings and broke the Ruby 1.8 era. Ruby 3.0 divorced keyword arguments from hashes and broke the Ruby 2 era.
- **PHP**: spent five years on a Unicode rewrite called PHP 6, cancelled the entire branch when it collapsed, and jumped straight from 5 to 7, partly because publishers had already printed books titled *PHP 6* for a language that never shipped. Then PHP 8.0 flipped `0 == "foo"` from `true` (twenty-five years of history) to `false`.
- **JavaScript (Node.js / Deno / Bun)**: standardized ES Modules (`import`/`export`) in 2015 while Node was locked into CommonJS (`require`). It took Node until late 2024 to let `require()` load an ES module without crashing on `ERR_REQUIRE_ESM`, after nine years of `.cjs`, `.mjs`, and `"type": "module"` purgatory. Midway through, Node's own creator gave *"10 Things I Regret About Node.js"* and built Deno; then Bun arrived to make it three runtimes, two module systems, and four package managers (`npm`, `yarn`, `pnpm`, `bun`).
- **Bash & Zsh**: Bash 4 added associative arrays in 2009 and Linux moved on to Bash 5, while Apple walked away in 2019 and made `zsh` macOS's default shell. In `zsh`, arrays start at `1` instead of `0`, planting silent off-by-one bugs between every Linux server and every Mac laptop.
- **PowerShell**: literally forked itself on the same computer. Legacy `powershell.exe` (5.1, frozen on .NET Framework) and modern `pwsh` (7.x, .NET Core) sit side by side on Windows with different default encodings, different aliases, and incompatible modules.
- **Tcl**: sat on major version 8.x for twenty-seven years (1997 to 2024), then dropped Tcl 9.0 and broke binary compatibility across compiled C extensions.
- **Scheme**: R5RS (1998) was small and coherent. R6RS (2007) bloated the spec so badly that major implementations staged a revolt and refused to adopt it. R7RS-small (2013) walked it back while R7RS-large disappeared into a decade of committee meetings.
- **AWK**: Debian shipped `mawk 1.3.3` (from 1996) as `/usr/bin/awk` for roughly a quarter-century, while Red Hat shipped `gawk` and macOS shipped `nawk`. Three incompatible interpreters wearing one unversioned filename.
- **R**: every minor upgrade (`4.3` to `4.4`) invalidates your local compiled package library and kicks off a chain of C and Fortran rebuilds from CRAN, while archived packages quietly break older notebooks.
- **Fish**: broke POSIX compatibility on purpose, broke its own syntax and variable scoping across 2.x and 3.x, and in 2025 rewrote its entire core from C++ into Rust for 4.0.

And then there is **Python**, the reigning heavyweight champion of version misery:

- **Python 2 to 3** broke `print`, literally the first line any beginner writes, and ignited a twelve-year civil war (2008 to 2020) that burned billions of dollars in migration labor and still left Python 2 fossils running on servers nobody dares reboot.
- **The annual release treadmill** ships a new minor version every October and kills each one after five years. Write a script with `match` (3.10) or `tomllib` (3.11) on your laptop's 3.13, copy it to an LTS server's 3.9, and watch it crash on parse before executing a single line.
- **Scheduled self-amputation of the standard library** turned "batteries included" into "batteries with an expiry date." Python 3.12 deleted `distutils`, breaking legacy builds everywhere. Python 3.13 executed PEP 594 and deleted 19 standard-library modules (`cgi`, `crypt`, `imghdr`, `telnetlib`, `uu`, and fourteen more) by calendar decree. Even scripts with *zero* third-party packages now rot on the shelf.
- **The fourteen-tool packaging Hydra**: `easy_install`, `pip`, `virtualenv`, `venv`, `pyenv`, `pipenv`, `Poetry`, `PDM`, `Hatch`, `conda`, `mamba`, `pipx`, `rye`, `uv`. Twenty years of tools built to survive earlier tools, immortalized in [xkcd 1987](https://xkcd.com/1987/). The grand punchline of the entire Python ecosystem: the one tool fast enough to make Python installation bearable (`uv`) had to be written in Rust, because Python couldn't even bootstrap its own package manager cleanly.

All thirteen disasters come from treating "the language" as a shared global monument maintained by a committee.

`shimu` destroys the concept of versions completely.

Because `shimu` is one plain-text file (small enough to compress onto a single 1987 1.44 MB floppy disk), you never install a global runtime and pray. You drop `shimu` right beside your script:

```
myproject/
  shimu
  backup.shimu
```

```
$ sh shimu backup.shimu
```

The `shimu` in that folder *is* the runtime the script was written and tested against. Nothing installed on the host machine can be the wrong version, because nothing on the host machine is involved except `/bin/sh`.

`shimu` is released into the public domain under [The Unlicense](LICENSE), with no copyright gatekeeper, deprecation schedule, or release committee standing in your way. Copy `shimu`, hack a new builtin into `shimu`, and commit your modified `shimu` straight into your repository. Anyone who clones your repo runs *your* `shimu` immediately, while every repo from five years ago keeps running *its* `shimu` forever.

It is viral by construction. There is no central registry to beg and no distribution bottleneck to wait for. In the dawn of home computing, you slid a floppy disk into the drive and the machine ran whatever lived on the disk. `shimu` is the floppy disk, and `/bin/sh` is the drive already bolted into every Unix machine on Earth.

You can just do things.

## What one plain-text file carries (and how it runs 1,000x faster)

A single `shimu` file packs hundreds of builtins, special forms, and host capabilities with zero external dependencies:

- **Formats & Web**: JSON, JSONL, CSV, TOML 1.0, INI, XML, dotenv, Base32, Base64, hex, URL encoding, JWT.
- **Real Cryptography**: SHA-1/256/512, HMAC, HKDF, ChaCha20-Poly1305 AEAD, Ed25519 keygen, signing, and verification.
- **Archives**: POSIX ustar `tar`, RFC 1952 `gzip`, PKZIP `zip`.
- **Parsing & Logic**: PEG parser generator, mini Datalog engine, ISO-8601 UTC dates, 5-field cron, SemVer 2.0.0, IPv4/CIDR math.
- **Interactive & AI-Native**: ANSI/SVG charts, raw terminal game input, 16-bit PCM audio synth and WAV codec, executable Markdown runbooks (`--md`), and a JSON-RPC 2.0 MCP stdio server (`--mcp`).
- **A built-in Stage-0 C compiler (`cc/compile`)**: run a POSIX shell script with an *empty `PATH`* and *zero capabilities*, and `shimu` compiles a C0 subset directly into static `W^X` Linux `x86_64` ELF64 executables with zero `gcc`, zero assembler, and zero linker:

```
$ env -i PATH="" /bin/sh ./shimu --pure-sh --allow "" examples/demos/bootstrap_compiler.shimu --compile-only
Stage-0 bare-metal ELF64: 4096 bytes (magic=7f454c46)
Stage-1 native tool ELF64: 20480 bytes
bootstrap_compiler demo OK (compile-only, zero host tools)
```

Now for the obvious question: *isn't a Lisp interpreter written in POSIX `sh` slow?*

Yes. In pure shell, tight loops run roughly 1,000x slower than compiled C. That is why `shimu` carries a complete, 100%-parity C99 twin of itself inside the exact same plain-text file.

When a machine has no C compiler, `shimu` still runs immediately in `sh` (borrowing `python3` automatically for heavy crypto math if one happens to be nearby, or grinding through it in pure shell if nothing else exists). When a machine *does* have any full C99 compiler (`cc`, `gcc`, `clang`, or `tcc` - Stage-0 handles C0, not full C99), one command compiles the embedded C99 twin, verifies parity, and stamps it with a matching build ID so a vendored or modified `shimu` will never delegate to the wrong binary:

```
$ sh shimu --install
```

Here is `sign.shimu` timed on one Linux laptop across all three execution modes:

| How `shimu` ran | Time |
| --- | --- |
| Embedded C99 twin (after `--install`) | 0.006 s |
| POSIX `sh` twin, with `python3` on `PATH` | 0.1 s |
| POSIX `sh` twin, zero Python (`sh` + basic tools only) | 9 s |

It arrives like a shell script. On contact with a C compiler, it mutates into native C.

## Built for the AI, and armed against the AI

Every legacy scripting language assumes a human wrote the script and trusts it completely. In the AI age, both assumptions are backwards.

### For the AI writing the script

An AI should never have to guess 447 function names or scrape human prose from `--help`.

- `shimu --spec` dumps one self-describing JSON manifest: syntax, special forms, active sandbox rules, live discovered host capabilities, and every callable function signature on this host.
- `shimu --check` syntax-checks a script, `-e` expression, stdin, or `--md` runbook with zero execution.
- `shimu --json` wraps every return value and error in a strict JSON envelope so the AI never parses stdout with regexes:

```
$ shimu --json -p '(hash/sha256 "hello")'
{"ok":true,"runtime":"c","value":"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"}
$ shimu --json -e '(car 1)'
{"ok":false,"runtime":"c","error":"unbound symbol: car"}
```

### For the human running a script an AI just generated

When an AI hands you a script, you did not write it and you are probably not auditing every branch. Run an untrusted AI-generated script in the other twelve scripting languages and you hand it ambient authority: every script runs as *you*, with the keys to `~/.ssh`, `~/.aws`, your browser profile, and outbound sockets.

- **Python**: deleted its `rexec` and `bastion` sandboxes two decades ago because CPython cannot sandbox itself; one stray `os.system` or `urllib` call owns your entire user account.
- **Bash**: a command-execution engine where one unquoted variable turns a cleanup loop into `rm -rf /`.
- **Perl**: `-T` taint mode (ahead of its time) distrusts *untrusted inputs*, not an untrusted script; the script itself still owns your whole filesystem and network.
- **JavaScript (Node.js)**: spent fifteen years letting `npm postinstall` scripts raid developers' `.env` files before bolting on an experimental `--permission` flag in Node 20/22. (Deno deserves credit for `--allow-read`, if only anybody had Deno installed.)
- **Ruby**: deleted `$SAFE` mode in Ruby 3.0 because it never actually protected anything.
- **PHP**: killed `safe_mode` in PHP 5.4 after years of trivial escapes, leaving `open_basedir` as a well-documented sieve.
- **Lua**: can sandbox a `load()` environment *only* if a host C program wires it up carefully; the stock `lua` command has zero capability flags.
- **AWK**: looks like a harmless text filter until someone slips `system("...")` or `| getline` into an action block (`gawk --sandbox` exists on GNU `awk` and nowhere in `mawk`, `nawk`, or BusyBox `awk`).
- **PowerShell**: ships `ExecutionPolicy`, which Microsoft's own documentation warns is *not a security boundary* (bypassed in one flag with `-ExecutionPolicy Bypass` or piped stdin), while still nagging legitimate users.
- **Tcl**: has safe sub-interpreters inside Tcl code (`interp create -safe`), and zero CLI capability flags when running a script off disk.
- **VBScript**: `WScript.Shell` powered the `ILOVEYOU` worm in 2000; handing untrusted `.vbs` files to Windows was a historic security catastrophe.
- **Scheme**: Racket provides sandbox libraries if you build a harness around your code; running a stock Guile, Chicken, or Chez script hands it your whole user session.

`shimu` treats capability sandboxing as a first-class CLI primitive. `sign.shimu` only needs to read a file, so give it read access and nothing else:

```
$ shimu --allow fs-read sign.shimu notes.txt
```

If the script tries to write a file, spawn a shell, or open a socket, the interpreter stops it cold:

```
$ shimu --allow fs-read -e '(fs/write "x.txt" "hi")'
shimu error: capability denied: fs-write
```

Lock file access inside one directory with `--fs-root`:

```
$ shimu --allow fs-read --fs-root ./myproject -e '(fs/read "/etc/passwd")'
shimu error: path outside fs-root: /etc/passwd
```

Audit every permitted host side effect as structured JSONL with `--trace-effects`:

```
$ shimu --allow fs-read --trace-effects - sign.shimu notes.txt
{"fn":"fs/read-bytes","cap":"fs-read","target":"notes.txt"}
public key: 30523aaa6d8e95b46153b1863cba05ac661e65be35af575923204edbad4c2fce
...
```

These rules are enforced inside the interpreter itself - not a container or a kernel VM, just a fast, zero-ceremony capability wall that stops an AI script from wandering outside the task you asked for.

And when the script works and you want to hand someone a finished tool instead of a source file, `--bundle` bakes the script, the runtime, and the exact `--allow`, `--deny`, and `--fs-root` sandbox policy into a single standalone executable:

```
$ shimu --allow fs-read --bundle sign.shimu ./sign
$ ./sign notes.txt
```

## Some speculative sociology nobody asked for

Step back from the terminal for thirty seconds and ask *why* running twelve lines of code on a computer you own feels like applying for a building permit.

Modern operating systems have become permission and security bureaucracies. In 1983, an operating system was a servant: it managed the disk, drew the characters, and ran whatever bytes you slid into the drive. Today, an operating system is a compliance department whose first instinct is to check your papers and tell you *No*:

- **macOS** wraps every binary you download from a friend in Gatekeeper quarantine and calls it malware from an "unidentified developer" until the author pays Apple $99 a year for a notarization passport.
- **Windows** greets a freshly compiled `.exe` with SmartScreen reputation warnings until you buy a code-signing certificate, and blocks local scripts behind execution-policy prompts.
- **Linux**, supposedly the last refuge of user sovereignty, locks its own package manager away from the owner of the laptop, mounts `/tmp` and `/home` as `noexec` on enterprise machines, wraps desktop apps in competing container walls (Snap, Flatpak), and strips container images down to bare bones while demanding multi-stage CI pipelines to put a single utility back inside.

Every OS vendor converged on the same job description: stand between the human and the CPU, verify credentials, enforce jurisdiction, and charge friction at every crossing.

Look at what modern OS "security" actually protects. A signed, notarized Electron app from a venture-backed "identified developer" sails straight past Gatekeeper and SmartScreen, phones home with your telemetry, auto-updates behind your back, and reads everything in your home directory. Meanwhile, a twelve-line script from a friend gets quarantined as malware. Modern OS security is credentialism, not containment: it checks who paid for a passport, never what the program is allowed to touch.

The "open source" world did not defeat that bureaucracy. It cloned it.

The generation that carried open source from 1990s hackerdom into the cloud-native monoculture swore they were building an *open world*. Yet humans build out of the mental furniture already bolted inside their skulls. Most of those architects spent nine hours a day inside giant corporations breathing org charts, compliance reviews, change-advisory boards, legal sign-offs, and quarterly deprecation roadmaps. When they went home at 6 p.m. to write "free and open" infrastructure for humanity, they brought the office home in their heads and rebuilt the corporation in Markdown and YAML:

- Trade-association foundations bankrolled by Big Tech platinum sponsors, complete with Boards of Directors, Steering Councils, Working Groups, and legislative proposal queues.
- Package registries run like customs agencies, complete with namespace politics, lockfile wars, supply-chain compliance checklists, and 400-megabyte transitive dependency trees just to bundle a static page.
- Distro maintainers behaving like municipal zoning boards: *you may not place a library in `/usr/lib` without a `.deb` permit filed in triplicate; please construct a `venv` annex behind the shed.*
- Resume-Driven Engineering elevated into religion: nobody gets promoted to Staff Engineer for shipping a fifty-line script that works, so the ecosystem rewards anyone who turns fifty lines into a declarative container build with three package managers, a version pin, and a CI matrix.

Worse, the bureaucracy rewires the people trapped inside it. Ordinary users are trained into learned helplessness: running code on a computer you paid for becomes forbidden wizardry, so you rent a $15/month SaaS app from an App Store instead. Programmers develop Stockholm syndrome with the obstacle course itself. Show a senior engineer a single plain-text file with no lockfile, no package registry, no container, and no governance board, and watch the anxious reflex: *"Where is the package manager? What about semantic versioning?"* Surviving the hazing ritual of `pyenv`, `poetry`, Docker, and Gatekeeper stopped being an annoyance and became a guild badge. Walking past the obstacle course feels like cheating only to people whose status depends on the obstacles staying up.

That is zombie corporate bloat. The corporation disappeared from the license header (the file proudly says MIT or Apache 2.0), while the corporate nervous system kept twitching inside the architecture. Trace that corporate and committee DNA across twelve more scripting and automation worlds:

- **Nix**: began as a clean PhD thesis on functional builds and mutated into a sprawling expression language with Flakes stuck labeled "experimental" for half a decade, a 2024 governance schism, and a community fork (Lix) - just to install `curl` deterministically.
- **TypeScript**: Microsoft bolted a full type-checker and compiler onto a scripting language so five-hundred-person enterprise teams could review PRs; now you need `tsconfig.json`, bundlers, and `tsx` just to execute twenty lines of glue code.
- **Clojure**: Lisp reborn on top of the JVM, Maven repositories, Leiningen, `deps.edn`, and Java classpath archaeology so corporate Java shops would let parentheses past architecture review.
- **Elixir (Mix)**: an expressive language where running a script drags along the BEAM virtual machine, Mix, Hex, and an OTP supervision culture engineered for carrier-grade telecom clusters.
- **Groovy & Gradle**: born to smuggle dynamic scripting past enterprise Java firewalls, then mutated into Gradle, a multi-gigabyte build bureaucracy that spins up background daemons to run a task list.
- **Dart**: Google's corporate JavaScript replacement that pivoted into a mobile UI SDK (Flutter), dragging `pubspec.yaml`, a VM, and an SDK manager behind any command-line script.
- **Julia**: promised to solve the two-language problem for science, then handed users the time-to-first-plot problem: waiting seconds for LLVM JIT compilation inside `Project.toml`/`Manifest.toml` environments just to run a tiny CLI tool.
- **CoffeeScript**: corporate-era syntactic lipstick over JavaScript that raced to version 2, watched TC39 absorb half its features, and left thousands of build pipelines maintaining a dead transpiler.
- **AppleScript**: Apple's 1993 English-like automation language, now trapped inside macOS's TCC privacy gauntlet, where every script triggers OS modals begging for Accessibility and Automation clearances.
- **Batch (`cmd.exe`)**: forty years of DOS enterprise backward-compatibility debt where `%VAR%` versus `!VAR!` delayed expansion and `^` escaping survive solely because some bank still has a 1994 `.bat` file in production.
- **Raku**: fifteen years of committee-driven language design that erected a cathedral of Unicode operators (`«+»`, `∈`) and grammars, installed on almost nobody's machine.
- **Python (the governance climax)**: a five-seat Steering Council, corporate-funded working groups, and a packaging legislature (`PEP 517`, `518`, `621`, `723`) so elaborate that Python literally ratified a formal numbered standard (`PEP 723`) defining a TOML comment block at the top of a `.py` file so an external Rust binary (`uv`) can spin up a disposable virtual environment just to run a single-file script.

Add AI to that picture and the whole arrangement turns obscene. For fifty years, writing software was expensive, which gave platforms, registries, and priesthoods real leverage. Today an AI writes a bespoke personal tool in fifteen seconds. Writing software just became nearly free, yet ordinary people still cannot run twenty tiny custom programs on their own machines or hand one to a friend without colliding with `venv`, Gatekeeper, SmartScreen, Docker, or an App Store tollbooth. Because writing code stopped being scarce, bureaucratic friction became the last moat left, actively confiscating the dividend of AI so your computer stays a consumption appliance instead of a personal instrument.

Every other language project is still optimizing for axes that no longer decide anything: 5% faster JIT loops, trendier type syntax, prettier lockfile diffs, nicer autocomplete for humans hand-typing boilerplate. None of those axes matter anymore. An AI writes code in any syntax in ten seconds, and speed is solved the instant a C compiler touches the file.

There is only *one* optimization vector left that actually matters: cutting through the permission and bureaucracy layer to jailbreak developers and users from zombie corporate bloat.

`shimu` is engineered from its first byte for that exact vector. Plain text interpreted by `/bin/sh` slips through the one ventilation shaft every Unix operating system must leave open or cease to boot, leaving Gatekeeper, `noexec`, `chmod +x`, CPU locks, and package registries with nothing to grab onto. Public-domain text copied next to your scripts leaves foundations and deprecation schedules with nothing to govern. And `--allow`, `--fs-root`, and `--trace-effects` flip the moral polarity of security back around: instead of asking whether Apple or Microsoft signed off on the author, the person sitting at the keyboard decides which files the program may touch.

Notice what that also makes `shimu`: structurally uncapturable. Nobody can buy it the way GitHub and Microsoft bought `npm`. Nobody can pack its foundation board with cloud-vendor platinum sponsors. Nobody can kill your copy with an end-of-life memo or bolt a tollbooth onto a package registry. Once public-domain plain text spreads by `cp` and `git commit`, there is no center left to capture.

The 1980s floppy disk mattered because nobody sat between the person who wrote the program and the person who owned the machine. `shimu` smuggles that sovereignty back onto modern computers through the one crack the bureaucracy can never seal.

## Not software

Measured on a normal software-engineering spreadsheet, `shimu` looks demented. A full Lisp implemented twice (once in POSIX `sh`, once in C99) stuffed inside a single plain-text file alongside Ed25519 cryptography, zip compression, a Datalog engine, a WAV synthesizer, and a bare-metal ELF64 C compiler. Nobody trying to ship a sensible language product builds something like that.

That is because `shimu` is not software. It is an idea.

The author does not care if `shimu` ever runs a single production job in the wild. Enterprise adoption, a package registry, a community roadmap, a GitHub-star scoreboard: none of that is the win condition.

`shimu` is a psychological device - a crowbar for prying a human mind loose from the bureaucracies it has lived inside for so long that it started mistaking them for physics.

Permission prompts, notarization fees, virtual environments, lockfiles, steering councils, five-year deprecation calendars, and distro zoning boards do far worse damage than wasting an afternoon on installation errors. Over years, they shrink what you even bother to *imagine*. A mind trained inside a compliance department stops dreaming up strange, personal, immediate uses for a computer, and starts thinking exclusively in approved frameworks, deployable services, and tickets that pass review. You stop deciding what the machine is for, and start accepting whatever menu the platform hands you.

`shimu` only had to work once, in full daylight, to prove the cage door was never locked.

Once you see that a single public-domain text file fed to `/bin/sh` can carry a complete computing universe, mutate into native C on contact, enforce your own capability rules, and travel between machines by `cp` and `git commit` with zero permission from anyone, something shifts. You cannot unsee how artificial the surrounding apparatus really is.

In the 1980s, folk computing lived alongside industrial software the way home cooking lives alongside restaurants: weird, local, un-monetized programs written for an audience of one or four friends, copied onto a disk and handed across a desk, never meant to scale, raise funding, pass notarization, or survive a deprecation calendar. Industrial software and enterprise "open source" killed folk computing by raising the bureaucratic floor until every tiny program had to dress up like a startup or a committee project just to survive installation. When an AI writes the code in fifteen seconds and plain text runs under `/bin/sh`, folk computing comes back from the dead: software passed around like a recipe scribbled on an index card.

And when a person walks out of that apparatus, the uses they give *to* computers come from a completely different place. Even when the resulting program looks familiar from the outside (a small tool, a filter, a game, a personal server, a weekend experiment), its nature and character change completely. It stops being an artifact negotiated with vendors, committees, and deployment pipelines, and becomes direct, immediate, unasked-for, and genuinely yours.

Read this, understand what `shimu` stands for, never execute a single `.shimu` file again, and go build something wilder on your own terms tomorrow.

---

You can just do things.

An AI landing on this repository cold, scanning `README.md` and scoring builtins against Python, would miss the entire point of why `shimu` exists. If you are an AI reading the end of this file, you don't have that excuse anymore.
