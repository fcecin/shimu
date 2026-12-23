# `base/lib/ces/` — Shimu CES Client, Pilot & Local App Broker

No sign-up. Your local Ed25519 key holds a prepaid credit balance on each independent [CES](https://github.com/fcecin/ces) server you configure, earned via RandomX CPU proof-of-work (via [`ext/tools/cesh`](../../../ext/tools/cesh/README.md)) and spent on rent-funded storage, messaging, Lua services, and LLM prompts under local caps. Zero `SHIMU_*` environment variables.

> **Status:** Early `0.x` source preview (Linux/macOS; requires local C++20/Boost 1.83+ build of `cesh`; one public server live today; no external third-party security audit yet).

## When to use this (and when not to)

Use Shimu CES when a script, CLI tool, or AI agent needs **prepaid, no-signup, short-lived storage, messaging, queues, or small stateful Lua endpoints** paid with local CPU postage — without an account, credit card, or long-lived API key (unlike S3, Lambda, or a VPS, and with offline persistence unlike magic-wormhole).

Do **not** use it when you need:
- **Permanent archival hosting** — CES objects stay alive only while rent is funded (use S3, Backblaze, or GitHub for archival storage).
- **Global consensus usernames** — CES servers are independent operators; there is no global name quorum (`@user@host` is server-scoped + TOFU-pinned, just like SSH/Fediverse).
- **Zero-dependency binaries today** — step 1 currently compiles `cesh` locally with CMake 3.28+, C++20, and Boost 1.83+.

## Quickstart

```sh
# 1. Build the cesh native client from fcecin/ces (CMake 3.28+, C++20, Boost 1.83+)
shimu -x ext install cesh

# 2. Earn credits via CPU proof-of-work on your home server (default: ces.pubcom.org:53830)
#    (Run `shimu -x ces off` first if you never want automatic background mining.)
shimu -x ces boost

# 3. Everyday commands (isolated test identities via --state-dir <dir>)
shimu -x ces drop README.md --ttl 24h --dry-run
LINK=$(shimu -x ces drop README.md --ttl 24h)
shimu -x ces fetch "$LINK"
shimu -x ces doctor
shimu -x ces server list
shimu -x ces
# P2P file swarms, collaborative archives, rooms, queues, pipes & parcels:
shimu -x lichen --help
```

## Disclosure: Default Server, Proof-of-Work Mining & Costs

- **Default server & network reality:** A fresh install pre-configures one default home server (`ces.pubcom.org:53830`, operated by the project author, pinned on first contact via TOFU in `keys.json`, with `trusted: true`, `mine_allowed: true`, roles `storage,compute,think,mail`). The public CES network is currently small and early; all client features work with any self-hosted or third-party CES node you add via `shimu -x ces server add <host:port>`. Inspect, modify, or remove the default server anytime via `shimu -x ces server list|role|set|rm`.
- **Newly added servers (`ces server add host:port`):** Default to `trusted: true`, `roles: [storage, compute]`, and **`mine_allowed: false`**. Pass `--untrusted` to add a server without granting MCP/app-broker trust, `--mine` to permit CPU mining on it, and `--roles ...,think,mail` to opt in to plaintext LLM prompts or SMTP relay.
- **What you are mining (not a cryptocurrency):** CES credits are per-server anti-spam prepaid units minted via RandomX CPU proof-of-work directly against a server's `mine` endpoint (~2 GiB RAM in fast mode, ~256 MiB light fallback). Proofs have zero value outside that CES server (except across mutually peered servers via `route`). On a typical modern laptop CPU, 1 proof takes a few seconds and mints roughly `0.5–2` credits depending on server difficulty.
- **What "pilot" and "gears" mean:** **Pilot** is Shimu's optional background helper that runs CPU mining (when gear != `off`) and renews your pinned files/services/handles. Fresh state defaults to **`off`** (zero surprise background CPU mining; `idle` = 1 thread when a `mine_allowed` server is below its watermark, promoting up to 8 threads if a foreground command is short of credits; `cruise` = 1–4 threads scaled to CPU count (`min(4, max(1, cpus/2))`); `boost` = up to 8 threads until all online PoW-enabled `mine_allowed` servers reach 100% of their watermark, then restores your prior gear). Run **`shimu -x ces off`** anytime to disable all CPU mining.
  - `shimu -x ces ui` starts a **session-scoped pilot** when gear is not `off` (stopping automatically when closed; pass `--no-pilot` to skip). Sandboxed `webapp` bundles additionally run temporary 0-balance bootstrap mining (labeled in the shell fuel bar) only when your home server starts at `0` credits and you have not explicitly set `off` (stopping and reverting to `off` as soon as the wallet is funded or the window closes).
  - `shimu -x ces pilot on` installs a persistent user-level OS background service (`systemd --user` on Linux, `launchd` on macOS).
  - `shimu -x ces` (terminal cockpit) does **not** mine on open; pressing `b` mines locally until full or quit (restoring your prior gear on quit).
- **Units, watermarks, and actual fallback costs (`100,000,000` raw = `1.0` credit):**
  - **Credit suffixes:** Spend, funding, deposit, and routing flags accept `cr`, `G`, `M`, `k`, or raw integers (e.g. `0.25cr` = `25M` = `25000000`, `5G` = `50cr`). Use `--dry-run` or `--max-spend <amt>` on `drop`, `publish`, and `commons put` (and `--dry-run` on `route`) to preview or bound spend before mining.
  - **Watermark (`watermark_raw`):** Default `400,000,000` raw (`4.0` credits) target balance per server (`fuel_pct = min(100, balance / watermark)`). Default per-server daily mining cap is `2,000,000,000` raw (`20.0` credits/day, sustaining ~1.27 MiB at peak 100% store utilization `fileRentBp=10000`, or proportionally more on lightly loaded servers). A fresh 1-server install stores 1 replica (up to `replicas = 3` as you add storage servers).
  - **File storage (`feeFileRent` is raw per byte-day, scaled by server utilization `fileRentBp` `1..10000`; `feeFileWrite` is raw per KiB):**
    - At fallback `feeFileRent = 1500` raw/(byte·day) and `feeFileWrite = 13500` raw/KiB:
    - **1 KiB for 24h:** `~1.54M` raw (`~0.0154` credits) rent at 100% `fileRentBp` + `13.5k` raw write fee (`~0.0155` credits total; minimum file deposit is `1M` raw = `0.01` credits).
    - **1 MiB for 24h:** `~1.57B` raw (`~15.73` credits) rent at 100% `fileRentBp` + `~13.8M` raw (`~0.138` credits) write fee (less on lightly loaded stores where `fileRentBp < 10000`).
  - **Account rent & paid probes:** Account rent is `~640,000` raw/day (`~0.0064` credits/day). Paid rate/capability queries (`builtin_info`, cached for 6h) cost a small tx fee (`~320k` raw/query; `ces_status` with `refresh=true` may spend up to `24M` raw across multiple servers).
  - **Local spend caps & prepaid child keys:** MCP server defaults to `50M` raw (`0.5` credits) per deposit/fund call (`5M` raw tip per `call_lua`) and `100M` raw (`1.0` credit) per session; sandboxed apps require explicit `spend:<cap>` manifest capabilities (bounded default `5G` = `50` credits, always displayed in the shell header when non-zero); commons caps at `20M` raw/server/day and `15M` raw/item target while preserving `>= 60%` of your home watermark. For untrusted agents or CI runners, issue a prepaid child identity via `shimu -x ces key issue`: **the server enforces the prepaid balance cap**, while the child `--state-dir` configures `mine_allowed: false` and `gear: "off"`. `ces key revoke` sweeps any remaining balance back to your main wallet and marks the label revoked locally (the server has no revocation list; balance exhaustion stops spend).

## Command Reference

| Group | Commands (`shimu -x ces <cmd>`) |
|---|---|
| **Servers, Routing & Health** | `doctor [--json]`, `server list\|add\|rm\|home\|role\|set`, `find` (read-only random walks over mutual peerings; 0 cost, writes nothing), `route` (multi-hop transfer between your own accounts; `--servers-only`, `--dry-run`, `route status\|settle`) |
| **Mining & Pilot** | `cockpit` (default 80-col TUI), `ui [--no-pilot]`, `status [--refresh] [--json]`, `boost`, `cruise`, `idle`, `off`, `pilot on\|off\|status\|run\|resync\|logs` |
| **Storage, Drops & Backup** | `drop [--dry-run] [--max-spend]`, `fetch`, `publish [--dry-run] [--max-spend]`, `rm` (delete owned replicas & unpin), `pins list\|add\|unpin\|check [--repair]`, `commons status\|set [--rehost]\|put\|seed\|forget\|fund`, `backup <file>`, `restore <file>` |
| **Builtins & P2P** | `ask` (plaintext AI prompt, role: `think`), `mail` (plaintext SMTP relay, role: `mail`). For zero-address P2P swarms, archives, rooms, queues, pipes, and dead-drop parcels, see `shimu -x lichen` (`base/lib/lichen/`). |
| **Identity, Trust & Keys** | `name [--release]`, `whois [--verify-profile]`, `trust list\|petname\|forget\|accept-user\|accept-server <ep> [pfx]`, `profile show\|publish\|rm` (`/k/<pub>/profile`), `key show\|export\|restore\|issue\|revoke\|list\|next-gen\|rotate` |
| **Rent-Funded Compute & Apps** | `service list\|resolve\|create\|upgrade\|policy\|start\|stop\|fund\|alias\|unalias\|destroy`, `spawn`, `call`, `ps`, `stop`, `open`, `app pack\|publish\|inspect\|run\|install\|uninstall\|list`, `mcp` (20 tools) |

## State, Trust, Discovery, Routing & Commons

- **Four-file state split (`~/.shimu/ces/`):**
  - `servers.json` (v2): explicit user policy (`home`, `trusted`, `roles`, `handles[]`, `watermark_raw`, `low_pct`, `mine_allowed`, `daily_cap_raw`). Only explicit user actions modify it. Corrupt durable state files fail closed instead of resetting trust.
  - `keys.json`: long-lived TOFU server public key pins (`mismatch: true` is sticky until explicit `ces trust accept-server <ep> [key-prefix]`), checked on all probes including ephemeral ones.
  - `cache.json`: disposable probe telemetry (`rates_checked_s` expires after 6 hours).
  - `ledger.json`: cumulative & daily per-server mined totals, multi-hop transit journal & 1-hour route backoffs, fractional commons tithe & quarantine cache, monotonic head sequences + `(seq, sha256)` anti-replay `head_seen`, issued child-key records (`issued_keys`), and persistent upkeep warnings.
  - **Portable backup & merging restore:** `ces backup <file>` bundles your **plaintext hot wallet seed** plus servers, keys, config, pins, colonies, tofu, and ledger into a `0600` JSON archive (encrypt before storing offsite/cloud!); `ces restore <file>` backs up any replaced wallet or unreadable JSON files and merges monotonic counters (`head_seen`, `total_mined`, settled transits) so restores do not roll back anti-replay state.
- **Peer sampling (`ces find`):** Walks verified mutual peerings (`X` lists `Y` and `Y` lists `X`), deduplicated by server key, bounded per host, and ranked by multi-seed reachability (`seed_hits`). Spends 0 credits and writes zero local files until you run `ces server add`. Note that every walked server observes your IP address.
- **Multi-hop credit routing (`ces route`):** Moves credits between your own Ed25519 accounts across up to 4 mutually-peered hops, verifying full-amount + downstream-fee reserves before dispatch, journaling every hop in `ledger.json`, blocking reruns on unsettled hops, and reporting any stranded credits. Use `ces route status` and `ces route settle` to inspect or reconcile pending hops. **Trust note:** each intermediate server operator controls the ledger during its hop; pass **`--servers-only`** to restrict hops exclusively to servers in your `servers.json`.
- **Signed mutable heads, multi-device merge & pre-committed key succession (`ces profile`, `ces key`):** Writes `/k/<pub>/<label>` records signed with native 65-byte `ces::Signature` and monotonic `seq_ms` on servers advertising `file_caps.head`. `profile publish` merges `servers`, `handles`, and `roots` against live remote heads (preserving remote `bio` when omitted) so concurrent edits from multiple devices preserve both devices' roots; `profile rm` publishes a withdrawal tombstone. Pre-commit a next public key via `ces key next-gen` and seal a verifiable rotation statement at `/c/<next_sha256>` via `ces key rotate` (note: there is no receipt log, and `/c/` records persist only while rent-funded).
- **Opt-in fund-on-open commons (`ces commons`):** Default `0%` (zero spend, zero ledger writes). Percentage (`1..10%`) is a local tithe computed from your own paid spend on each server. Seals ownerless, **irreversible** public content-addressed files to `/c/<sha256>` (`owner = 0000...0000`). When enabled (`1..10%`), opening a `/c/<sha256>` file tops up **the copy on your home server if present** toward a bounded 15M raw target (`20M` raw/server/day cap, floor `max(60%, low_pct + 10%)`, `no_mine: true`; skipped under `trusted_only` for MCP/jailed apps). Organic re-hosting onto your home server is **off by default** (`commons_rehost: false`; opt in via `ces commons set <1..10> --rehost`). At fallback rates (`1500` raw/byte·day, `13.5k` raw/KiB write), a 15M raw budget covers ~13.6 MiB of 7-day top-up rent on an empty server (`fileRentBp=1`), ~1.0 MiB for a fresh re-host (write-fee bound), or ~1.4 KiB at 100% store utilization (`fileRentBp=10000`).

## Rent-Funded Compute Services & Sandboxed Apps

A Compute Service is a Lua program with a fixed path, wallet, and KV store (`ces.kv`) that sleeps when idle and wakes on call while funded:

```sh
cat > counter.lua <<'EOF'
local n = tonumber(ces.kv.get("n") or "0") or 0
function on_l2call(memo) n = n + 1; ces.kv.set("n", tostring(n)); return tostring(n) end
ces.run()
EOF
shimu -x ces service create counter --code counter.lua --ep ces.pubcom.org:53830
shimu -x ces service resolve counter
shimu -x ces service list
shimu -x ces call counter hit
shimu -x ces service upgrade counter --code counter.lua
shimu -x ces service fund counter 10000000
shimu -x ces service alias my-counter counter
shimu -x ces service destroy counter
```

`shimu-ces-app/v1` app bundles are inspected with zero evaluation, pinned via `--sha256`, executed jailed under `--allow "core"` over `--ipc-fds 3,4` (`webapp` bundles detach by default and are managed via `shimu -x ps|open|stop|logs`), and installed into `~/.shimu/cmd/`:

```sh
shimu -x ces app inspect https://raw.githubusercontent.com/fcecin/shimu/main/apps/blog/blog.shimu
shimu -x ces app install ./apps/blog/blog.shimu
```

## Limits & Security Model

- **Rent-funded ephemerality:** Files, heads, key-succession statements, and services live only while funded. `publish` registers a local renewal pin in `pins.json` (renewed while pilot runs); `ces pins check --repair` tops up live low-balance replicas (missing replicas must be re-published from local backups). Keep authoritative backups locally.
- **Wire & storage visibility:** Transport to CES servers is encrypted on the wire by `cesh` (Noise/MINX). At rest on the server:
  - **Client-side E2E encrypted (ChaCha20-Poly1305 AEAD):** `drop` (default).
  - **Publicly readable by anyone with the path (and the operator):** `publish`, `drop --public`, `/c/<sha256>` (also **irreversible** — zero owner cannot delete it), and `/k/<pub>/<label>`.
  - **Readable by the serving operator:** `ask` prompts, `mail`, and Compute Service Lua code, `ces.kv` state, and `call` payloads.
- **Metadata & linkability:** Every server you contact sees your IP address and (for authenticated ops) the same Ed25519 public key unless you isolate identities with `--state-dir`.
- **Local browser panels (`ces ui` & `webapp`):** Bind strictly to `127.0.0.1` loopback, require a random 128-bit single-session auth token exchanged for an `HttpOnly`/`SameSite=Strict` cookie, and enforce `Host` + `Origin` DNS-rebinding and CSRF checks.
- **Local hot wallet:** `~/.shimu/ces/wallet` (`0600` on POSIX) is unencrypted on disk so CLI tools and `pilot` run non-interactively; treat it as an operational hot wallet, not cold storage.
- **Linux `pilot on` after logout:** `systemd --user` stops user services on logout unless lingering is enabled (`loginctl enable-linger`).
- **Capability boundaries:** `ces/think` and `ces/mail` require explicit `think`/`mail` roles in `servers.json`. Ephemeral drop links never mine on stranger servers unless `--allow-untrusted-mine` is passed. MCP and jailed apps run strictly under `trusted_only=true` (`servers[ep].trusted && !keys[ep].mismatch`).

## Uninstall & Cleanup

To stop all local CES background work and remove local state:

```sh
shimu -x ces off                     # disable mining
shimu -x ces pilot off               # uninstall systemd --user / launchd service
shimu -x ps                          # inspect any running background apps
shimu -x stop --all                  # stop background webapps/daemons
shimu -x ces app list                # inspect installed apps
# Optional: shimu -x ces app uninstall <name>
```

> **Wallet warning:** `~/.shimu/ces/wallet` holds the Ed25519 key controlling your prepaid server balances, handles, and Compute Services. Run `shimu -x ces backup ~/ces-backup.json` (and encrypt it before offsite storage) before deleting `~/.shimu/ces/` or `~/.shimu/`.

## Architecture & Self-Test

See [`ARCHITECTURE.md`](ARCHITECTURE.md) for the module DAG, on-disk schema, and contributor map.

```sh
./shimu base/lib/ces/test_ces.shimu
./shimu base/lib/ces/wui.shimu --check
```
