# `base/lib/ces/` — Architecture & Contributor Map

## Module Load Order & Acyclic Layers

`ces.shimu` loads `lib/validate.shimu`, `hud.shimu`, and 20 cohesive `lib/` modules in strict topological DAG order (**zero static upward edges across `lib/`, `hud.shimu`, and `cli*.shimu`**; 3 optional runtime-guarded `fn?` probes check `daemon/running?` or `ces-wui/daemon-running?`):

```
Layer 0 — Pure Validators & HUD
  lib/validate.shimu          -- validators (endpoint/IPv4/IPv6/SSRF, handle, path, safe-text, LL(1) `ces/parse-id`), credit units, mining levels
  hud.shimu                   -- DEC 2026 synchronized 80-col terminal HUD, red KEY!N & warning badges, panel layout

Layer 1 — State, Transport & Server Pool
  lib/store.shimu             -- state-dir, state.lock, 4-file state split (servers.json v2, keys.json, cache.json, ledger.json), v1->v2 migration, wallet, cesh driver, backup & merging restore
  lib/rpc.shimu               -- persistent `cesh rpc` stdio JSON-RPC daemon transport, batching, wire TOFU, auto-restart
  lib/mesh.shimu              -- explicit server-list probing, 6h TTL rate & file_caps clamping, server-key TOFU, MH-walk `ces/find-servers`
  lib/fuel.shimu              -- per-server PoW mining, pro-rata deposits, file put/get/stat/delete/seal/head_put/target-deposit, transit journal & `ces/quote-cost`
  lib/router.shimu            -- self-owned multi-hop credit router (`ces/route-find`, `ces/transfer-credits!`, `ces/transfer-status`, `ces/transfer-settle!`) & prepaid HKDF child keys

Layer 2 — Signed Data, Commons & Compute Services
  lib/heads.shimu             -- signed mutable heads (`/k/<pub>/<label>`), 3-way multi-device profiles, tombstones & next-key pre-commitment
  lib/commons.shimu           -- opt-in fund-on-open ownerless `/c/<sha256>` commons & key-succession sealing (`ces/key-rotate!`)
  lib/service.shimu           -- rent-funded Compute Services CRUD, URLs, `ces-compute-call`, `service:` alias/unalias
  lib/service_reconcile.shimu -- universal declarative `ces/ensure-service!` reconciler & authoritative server pinning
  lib/organelle.shimu         -- generic compute daemon primitives (`pid@host:port` `ps`/`kill`/`spawn`/`call`)

Layer 3 — Naming, Upkeep, Sharing & Builtins
  lib/naming.shimu            -- Layer 1 TOFU, petnames, two-way profile verify, Layer 2 `.net` resolvers & handle claims
  lib/upkeep.shimu            -- per-server handle/pin/commons upkeep sweep, Tahoe-LAFS pin add/check/repair & read-only `ces/doctor`
  lib/share.shimu             -- SHD2/SHD1 replicated AEAD share/get, canonical `/h/<pub>/` signed publish & `ces/delete-owned!` (`ces rm`)
  lib/apps.shimu              -- role-gated CES server builtins (`ces/think`, `ces/mail`)
  lib/resolve.shimu           -- unified Layer 0/1/2 logical service addressing (`ces/resolve-logical`)

Layer 4 — Sandboxed App Broker & Packaging
  lib/cap.shimu               -- shared capability/budget/guard engine, zero-eval `shimu-ces-app/v1` manifest inspector, URL & Powerbox guards
  lib/broker.shimu            -- jailed IPC app broker context & core CES method handlers
  lib/session_daemon.shimu    -- shared daemon liveness, session-scoped daemon (`ces-wui/*`) & telemetry snapshots
  lib/webapp_host.shimu       -- brokered sandboxed `webapp` host, master IPC dispatcher & `ces/run-app-broker!`
  lib/app_pkg.shimu           -- HTTPS/CES app drivers, `ces/app-publish!` & installed-apps registry/shims

Layer 5 — Daemons, Interfaces & Acyclic CLI
  daemon.shimu                -- background daemon (TERM/INT trap, daemon.log rotation, per-server mining & decoupled upkeep, `base/lib/proc/` registration, OS service installer)
  pilot.shimu                 -- service script of version 0.2.3 and earlier, starts `daemon.shimu`
  mcp.shimu                   -- 20-tool MCP JSON-RPC 2.0 stdio server (shared `lib/cap.shimu` budget, `trusted_only`, wire `annotations`, `untrusted_content` flags)
  wui.shimu                   -- browser panel (`My Servers`, `Find`, `Commons`, `Services & Spawn`, `Share & Get`, `AI`) over `base/lib/wui/`
  cli_core.shimu              -- shared CLI helpers (`_CLI_DIR`, usage, `cli-with-hud`, strict flag helpers, arg expansion, `cli-safe-text`)
  cockpit.shimu               -- raw-TTY interactive cockpit TUI & supervised local miner loop (depends only on `cli_core.shimu`)
  cli_ops.shimu               -- server, discovery, routing, identity, backup, key & MCP subcommands (depends only on `cli_core.shimu`)
  cli_apps.shimu              -- compute, service & sandboxed app subcommands (loaded after `cli_ops.shimu`; depends on `cli_core.shimu`)
  cli.shimu                   -- everyday commands & top-level `shimu -x ces` dispatcher (loads `cli_core` -> leaf CLI modules; zero upward edges)

```

*(P2P protocols — `pipe`, `room`, `queue`, `send`/`inbox`, chunked CAS swarms, and collaborative archives — live in `base/lib/lichen/` [`shimu -x lichen`].)*

## Identifier Visibility Convention

- `<mod>/name` — locked public API exported to callers, CLI, MCP, WUI, extensions, and tests (`ces/*`, `ces-cap/*`, `ces-wui/*`, `hud/*`, `daemon/*`, `ces-mcp/*`).
- `<mod>-name` — cross-module or directly unit-tested internal helper (`ces-*`, `cap-*`, `daemon-*`, `mcp-*`, `tool-ces-*`, `cli-*`, `cmd-*`).
- `_<mod>-name` — file- or subsystem-private implementation helper (`_ces-*`, `_cap-*`, `_hud-*`, `_daemon-*`, `_mcp-*`, `_wui-*`, `_cli-*`, `_cockpit-*`, `_cmd-*`; a small handful of internal hooks are also exercised directly by `test_ces.shimu`).

## Multi-Server Sovereign Client Model

All CES servers are equal, independent operators with heterogeneous capabilities. Shimu never assumes a fixed cluster, never auto-spiders untrusted servers into user state, and never votes global handle quorums:

- **4-File Core State Split (`lib/store.shimu`):**
  - `servers.json` (v2): explicit user policy (`home`, `trusted`, `roles: [storage, compute, think, mail]`, `handles[]`, `watermark_raw`, `low_pct`, `mine_allowed`, `daily_cap_raw`). Only explicit user actions mutate `servers.json`. Corrupt durable state files or unsupported schema versions (`version > 2`) fail closed.
  - `keys.json`: long-lived TOFU server public key pins (`server_key`, `first_seen_s`, `mismatch`, `observed_server_key`), checked on all probes including ephemeral ones.
  - `cache.json`: disposable probe telemetry (`ok`, `rtt_ms`, `balance`, `builtins`, `rates`, `rates_checked_s` [6h TTL], `file_caps`, `web_gateway`, `services_off_s`, `last_seen`).
  - `ledger.json`: cumulative & daily mined totals (`total_mined`, `daily_mined`), multi-hop transit journal & 1h route backoffs, fractional commons donation & 7d quarantine cache, monotonic head `seq_ms`, `(seq, sha256)` anti-replay `head_seen`, `head_local_base`, `head_next_pin`, `issued_keys`, CAS staging journal, and durable `upkeep_warnings`.
  - **Crash-safe v1 -> v2 migration (`ces-migrate-v2!`):** runs inside `state.lock`, writes `keys.json` -> `cache.json` -> `servers.json` (last), never deletes legacy files.
- **Persistent `cesh rpc` Transport (`lib/rpc.shimu`):** lazy-started `(proc/spawn (list (ces/bin-path) "rpc") ...)` daemon with capability probe, CLI fallback, `ces/rpc-batch` pipelining (`<= 24` in-flight), wire TOFU `server_key`, structured `error.pre_exec`, and clean `shutdown` teardown on exit.
- **Explicit Trust & Spend Boundaries:** MCP tools and jailed IPC apps run strictly under `trusted_only=true` (`servers[ep].trusted && !keys[ep].mismatch`). Role-sensitive verbs (`ces/think`, `ces/mail`) fail closed unless the server explicitly holds the `"think"` or `"mail"` role.

## On-Disk State & Locking Hierarchy

All state lives under `~/.shimu/ces/` (overridable via `--state-dir <dir>` or `opts["state_dir"]`; zero `SHIMU_*` env vars):

| File | Lock | Parse Policy | Contents |
|---|---|---|---|
| `wallet` | `wallet.lock` | fail-closed (`0600`) | `"00"` + 64-hex Ed25519 seed (wire-compatible with `cesh`) |
| `servers.json` | `state.lock` | fail-closed (`version <= 2`) | v2 server policy table (`home`, `trusted`, `roles`, `handles`, `watermark_raw`, `low_pct`, `mine_allowed`, `daily_cap_raw`) |
| `keys.json` | `state.lock` | fail-closed | Long-lived TOFU server public keys (`server_key`, `first_seen_s`, `mismatch`, `observed_server_key`) |
| `ledger.json` | `state.lock` | fail-closed | Mined totals, transit journal & backoffs, commons donation/seeds/quarantine, head `seq_ms`/`head_seen`/`head_local_base`/`head_next_pin`, `issued_keys`, stage journal, upkeep warnings |
| `config.json` | `state.lock` | fail-closed | Global defaults (`gear` [the mining level, defaults to `off`; old level names are changed on read], `boost_return_gear`, `watermark_raw`, `replicas`, `handle`, `commons_pct`, `commons_rehost`) |
| `colonies.json`, `pins.json`, `tofu.json`, `apps.json` | `state.lock` | fail-closed | Service/organelle upkeep units, renewal pins, Layer 1/petname TOFU table, installed app registry |
| `cache.json`, `status.json`, `control.json`, `upkeep.json` | `state.lock` / atomic | disposable cache | Probe telemetry, HUD snapshot, daemon IPC command, periodic upkeep timestamps |
| `aliases/<name>.wallet`, `installed-apps/<cmd>.shimu`, `app-cache/<sha>.shimu`, `app-state/<app>.json` | atomic (`0600`) | fail-closed | HKDF alias sub-wallets, SHA-256-verified installed app bundles, content-addressed run cache, and per-app brokered JSON state |
| `daemon.pid` / `daemon.lock` / `daemon.log` | `daemon.lock` | rotating 64 KiB log | Single-instance daemon coordination & diagnostics |

**Locking invariants:** `state.lock` serializes JSON mutations and is never held across network calls or `cesh` subprocesses. `wallet.lock` is strictly disjoint from `state.lock`. `daemon.lock` guards single-instance daemon execution.

## Where to Look When X Happens

| Symptom / Change Target | Exact File |
|---|---|
| Endpoint/IPv6/SSRF/handle/path/safe-text validators, `ces/parse-id`, credit units, mining levels | `base/lib/ces/lib/validate.shimu` |
| 4-file state split, v1->v2 migration, wallet, `cesh` driver, backup & merging restore | `base/lib/ces/lib/store.shimu` |
| Persistent `cesh rpc` transport, framing, batching, wire TOFU `server_key`, `pre_exec` | `base/lib/ces/lib/rpc.shimu` |
| Server refresh, 6h `file_caps`/rate TTL, key mismatch, MH-walk `ces server find` (`seed_hits`) | `base/lib/ces/lib/mesh.shimu` |
| Per-server PoW mining, file verbs (`seal`/`head_put`/`deposit --target`), transit journal, `quote-cost` | `base/lib/ces/lib/fuel.shimu` |
| Self-owned multi-hop `ces transfer`, `transfer status|settle`, prepaid HKDF child keys (`key issue|revoke|list`) | `base/lib/ces/lib/router.shimu` |
| Signed mutable heads (`/k/<pub>/<label>`), 3-way profiles, tombstones, `key next-gen` / `verify-succession` | `base/lib/ces/lib/heads.shimu` |
| Ownerless `/c/<sha256>` sealing, quarantine cache, fund-on-open commons, `key rotate` sealing | `base/lib/ces/lib/commons.shimu` |
| Compute Services CRUD, `ces-compute-call`, `service alias|unalias`, `/service/...` URLs | `base/lib/ces/lib/service.shimu` |
| Declarative `ces/ensure-service!` reconciler & authoritative `colonies.json` pinning | `base/lib/ces/lib/service_reconcile.shimu` |
| Generic compute daemon primitives (`pid@host:port` `ps`/`kill`, `spawn-lua`, `call-lua`) | `base/lib/ces/lib/organelle.shimu` |
| Layer 1 TOFU, petnames, two-way profile verify, Layer 2 `.net` resolvers, handle claims | `base/lib/ces/lib/naming.shimu` |
| Per-server handle/pin/commons upkeep sweep, `pins add|check --repair`, read-only `ces/doctor` | `base/lib/ces/lib/upkeep.shimu` |
| SHD2/SHD1 encrypted share and get, `/c/` commons hook, signed `/h/<pub>/` publish, `ces rm` | `base/lib/ces/lib/share.shimu` |
| Role-gated CES server builtins (`ces/think`, `ces/mail`) | `base/lib/ces/lib/apps.shimu` |
| Unified Layer 0/1/2 logical service addressing (`ces/resolve-logical`) | `base/lib/ces/lib/resolve.shimu` |
| Capability/budget guards, zero-eval `shimu-ces-app/v1` manifest inspector, URL & Powerbox guards | `base/lib/ces/lib/cap.shimu` |
| Jailed IPC app broker context & core CES method handlers | `base/lib/ces/lib/broker.shimu` |
| Shared daemon liveness, session-scoped daemon (`ces-wui/*`) & telemetry snapshots | `base/lib/ces/lib/session_daemon.shimu` |
| Brokered sandboxed `webapp` host, master IPC dispatcher, `ces/run-app-broker!` | `base/lib/ces/lib/webapp_host.shimu` |
| HTTPS app driver, CES-native `app publish`, installed apps registry & `~/.shimu/cmd/` shims | `base/lib/ces/lib/app_pkg.shimu` |
| 80-col terminal HUD, red `KEY!N` & always-visible warnings, panel layout | `base/lib/ces/hud.shimu` |
| Background daemon loop, per-server mining, decoupled service/pin/commons upkeep | `base/lib/ces/daemon.shimu` |
| Service script of version 0.2.3 and earlier, starts `daemon.shimu` | `base/lib/ces/pilot.shimu` |
| Shared CLI helpers (`_CLI_DIR`, usage, `cli-with-hud`, strict flag helpers, arg expansion) | `base/lib/ces/cli_core.shimu` |
| Everyday CLI commands & top-level `shimu -x ces` dispatcher | `base/lib/ces/cli.shimu` |
| Compute, service & sandboxed app CLI commands | `base/lib/ces/cli_apps.shimu` |
| Server, discovery, routing, identity, backup, key & MCP CLI commands | `base/lib/ces/cli_ops.shimu` |
| Raw-TTY interactive cockpit TUI or supervised local miner | `base/lib/ces/cockpit.shimu` |
| Browser panel (`My Servers`, `Find`, `Commons`, `Services & Spawn`, `Share & Get`, `AI`) | `base/lib/ces/wui.shimu` |
| MCP 20-tool stdio server, wire `annotations`, `untrusted_content` & spend caps | `base/lib/ces/mcp.shimu` |
