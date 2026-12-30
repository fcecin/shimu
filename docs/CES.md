# Shimu + CES: No-Signup Storage, Compute, P2P & Sandboxed Webapps

Shimu pairs its single-file scripting kernel (`shimu.cmd`) with an optional **no-signup decentralized networking and local browser app stack** built over [CES](https://github.com/fcecin/ces). Instead of accounts, credit cards, or long-lived cloud API keys, a local Ed25519 key (`~/.shimu/ces/wallet`, mode `0600`) pays for short-lived storage, messaging, and wake-on-call Lua services using local RandomX CPU proof-of-work postage under strict local spend caps.

> **Status & boundary:** Early `0.x` source preview. Requires compiling `cesh` once via `shimu -x ext install cesh` (CMake 3.28+, C++20, Boost 1.83+) and a local C compiler (`cc`/`gcc`/`clang`) for the loopback `websrv.c` bridge. CES hosting is **rent-funded rather than archival** — keep authoritative backups locally (`shimu -x ces backup`, `shimu -x blog export`).

---

## The Four Layers

| Layer | Command / Path | What it gives humans and AI agents |
|---|---|---|
| **1. CES Substrate** | `shimu -x ces` ([README](../base/lib/ces/README.md), [ARCHITECTURE](../base/lib/ces/ARCHITECTURE.md)) | Multi-server prepaid client: encrypted `share`/`get`, signed `/h/<pub>/` publishing, ownerless `/c/<sha256>` commons, signed mutable `/k/<pub>/` heads, wake-on-call Lua Compute Services, `ces doctor`, `ces key issue` prepaid child keys for untrusted agents, terminal and browser panels, and **20-tool MCP server** (`shimu -x ces mcp`). |
| **2. Lichen P2P OS** | `shimu -x lichen` ([README](../base/lib/lichen/README.md), [ARCHITECTURE](../base/lib/lichen/ARCHITECTURE.md)) | Zero-address P2P protocols over opaque `lichen:f1/c1/d1/r1:` tokens (no `host:port` to manage): chunked file swarms, collaborative archives, stateful `pipe` / `room` / `queue` Lua organelles, signed `send`/`inbox` messages with optional E2E encryption (PBKDF2-200k + ChaCha20-Poly1305), offline `lichen inspect`, and **MCP server** (`shimu -x lichen mcp`). |
| **3. Local Browser Apps & JSON-RPC 2.0** | `base/lib/{websrv,webapp,wui,jsonrpc,proc}/` ([base/lib/README.md](../base/lib/README.md)) | Local-first browser UIs without Electron or npm: declarative zero-HTML `wui` OR custom HTML/CSS/JS `webapp` (`/shimu.js`), unified onto **JSON-RPC 2.0** (`base/lib/jsonrpc/`) across MCP, `/shimu.js`, and jailed `--ipc-fds 3,4` `app/ipc`, managed uniformly via `shimu -x ps\|bg\|open\|logs\|stop`. |
| **4. Sandboxed Apps & Shimu Blog** | `apps/blog/` (`shimu -x blog`, [README](../apps/blog/README.md)) | Portable single-file `shimu-ces-app/v1` bundles inspected with zero evaluation (`ces app inspect`), pinned by `--sha256`, executed jailed under `--allow "core"` with explicit capability & spend caps (`spend:5G`). `apps/blog/` ships a complete federated zero-JS public blog (`CSP: default-src 'none'`, Atom/JSON Feed/sitemap/JSON-LD, wikilinks/backlinks, pay-per-read, `blogdir/v2` thermodynamics) + jailed local Editorial Studio. |

---

## Quick Setup (3 Steps)

```sh
# 1. Build cesh once into ~/.shimu/ext/_data/cesh (CMake 3.28+, C++20, Boost 1.83+)
shimu -x ext install cesh

# 2. Check local state & default server (ces.pubcom.org:53830; mining defaults to OFF)
shimu -x ces doctor
shimu -x ces status

# 3. Optional: mine credits now (the first command that spends credits also does this)
shimu -x ces mine
```

Run `shimu -x ces mine off` anytime to keep CPU mining disabled, or run background upkeep and mining as a user service:

```sh
shimu -x ces mine low     # the level, because the default `off` does not mine
shimu -x ces daemon on
```

With the level `off`, the daemon renews your files and services only while you have credits.

---

## High-Leverage Playbooks (AI Agents & Humans)

### 1. Give an AI Agent Safe, Prepaid CES & Lichen Tools via MCP
Both `ces` and `lichen` expose standard **JSON-RPC 2.0 MCP** servers over stdio, enforcing `trusted_only=true`, per-call and per-session spend caps, and `untrusted_content` tagging:

```sh
# Isolate an agent with its own prepaid, non-mining child wallet (server enforces balance cap):
shimu -x ces key issue agent-1 25M --out-dir /tmp/agent-state

# Attach either MCP server to your agent harness:
shimu -x ces --state-dir /tmp/agent-state mcp
shimu -x lichen --state-dir /tmp/agent-state mcp
```

### 2. Encrypted File Sharing Without an Account & P2P Coordination
```sh
# Preview cost first, then share an E2E encrypted file (ChaCha20-Poly1305)
shimu -x ces share report.pdf --ttl 24h --dry-run
LINK=$(shimu -x ces share report.pdf --ttl 24h)
shimu -x ces get "$LINK" -o report.pdf

# Zero-address P2P room, work queue, or message (Lichen)
INVITE=$(shimu -x lichen room new)
shimu -x lichen room "$INVITE" post "build passed"
shimu -x lichen room "$INVITE" sync
shimu -x lichen inspect "$INVITE" --json   # offline token inspection (0 network)
```

### 3. Deploy a Stateful Wake-on-Call Lua Service in 10 Seconds
A CES Compute Service has a fixed URL (`/h/<pubkey>/<id>`), persistent KV store (`ces.kv`), sleeps when idle, and wakes on HTTP or L2 calls while funded:

```sh
cat > counter.lua <<'EOF'
local n = tonumber(ces.kv.get("n") or "0") or 0
function on_l2call(memo) n = n + 1; ces.kv.set("n", tostring(n)); return tostring(n) end
ces.run()
EOF
shimu -x ces service create counter --code counter.lua --ep ces.pubcom.org:53830
shimu -x ces call counter hit
shimu -x ces service list
```

### 4. Publish & Script a Federated Zero-JS Blog (`shimu -x blog`)
```sh
# Install the bundled app into ~/.shimu/cmd/blog.shimu
shimu -x ces app install ./apps/blog/blog.shimu

# Launch the jailed local Editorial Studio & Reader (detaches immediately)
shimu -x blog

# Or drive it purely from scripts / AI pipelines (supports stdin via `-`):
shimu -x blog init --title "Field Notes" --author "Alice" --handle alice
cat ./note.md | shimu -x blog post - --title "Hello CES" --tags notes,ces
shimu -x blog ls
shimu -x blog export > blog-backup.json
```

### 5. Build & Package Your Own Sandboxed Local+CES App
1. Put `app.json` (declaring capabilities like `["service:myapp", "webapp", "spend:5G", "app-state"]`), `server.lua`, `client.shimu`, and optional `web/` HTML/CSS/JS (talking to `/shimu.js` over JSON-RPC 2.0) in one folder — use [`apps/blog/src/`](../apps/blog/src/) as the live reference.
2. Pack into one portable file: `shimu -x ces app pack ./my-app/src -o ./my-app.shimu`.
3. Inspect without executing code: `shimu -x ces app inspect ./my-app.shimu`.
4. Run jailed (`--allow core`, `--ipc-fds 3,4`, opaque sandboxed iframe): `shimu -x ces app run ./my-app.shimu` or install via `shimu -x ces app install ./my-app.shimu`.

---

## Honest Limits & Security Model

- **Rent-funded, not archival:** Files, `/k/` heads, `/c/` commons records, and services live only while rent is funded. Use S3/GitHub/local backups for permanent archives.
- **Operator visibility:** `ces share` and `lichen share` (without `--public`) and `lichen send --secret` are E2E encrypted client-side; `publish`, `/c/`, `/k/`, `ask`, `mail`, and Compute Service Lua code/KV are readable by the serving operator.
- **No global username consensus:** Handles (`@alice@host`) are server-scoped and TOFU-pinned in `keys.json` / `tofu.json` (SSH/Fediverse model).
- **Local hot wallet:** `~/.shimu/ces/wallet` (`0600`) is unencrypted on disk so CLI and `daemon` run non-interactively; `ces backup` verifies written JSON and warns about the plaintext seed (wrap with `age` or `gpg` before cloud storage).
- **Zero `SHIMU_*` config env vars:** All CES/Lichen state paths and options are passed explicitly via `--state-dir` / CLI flags / JSON state files.
