# Lichen Architecture

Lichen separates **distributed peer-to-peer protocols and collective storage**
(`base/lib/lichen/`, invoked as `shimu -x lichen`) cleanly from the bare-metal
CES engine room (`base/lib/ces/`, invoked as `shimu -x ces`).

## Layering & Strict DAG

```text
base/cmd/lichen.shimu
  -> cli.shimu / mcp.shimu
    -> lichen.shimu
      -> base/lib/ces/ces.shimu     (invisible rock substrate)
      -> lib/substrate.shimu        (rock pool, HRW, lichen:* codecs, pluggable backend)
      -> lib/identity.shimu         (Ed25519 identity, 3-way profiles, KERI succession, trust)
      -> lib/commons.shimu          (f1/c1 CAS swarm, private d1 drops, commons, archives)
      -> lib/protocol.shimu         (open declarative Lua protocol registry & runner)
      -> lib/relay_protocols.shimu  (pipe, room, queue, parcel over Lua workers)
      -> lib/sim.shimu              (in-memory multi-rock world, churn/tithe sim, telemetry)
```

No library module imports upward from `cli.shimu` or `mcp.shimu`, and no module
in `base/lib/ces/` imports from `base/lib/lichen/`.

## Key Mechanisms

1. **Invisible Rock Pool & Peer-Salted HRW Reads:**
   Writes place replicas on `R` rocks via Rendezvous (HRW) hashing over the
   content hash. Reads order candidate replicas using a peer-salted HRW key
   `sha256(peer_pubkey | hash | rock_id)` so read traffic and fund-on-open
   co-funding spread evenly across all replicas instead of starving secondaries.
2. **Chunked CAS Swarm (`lichen:c1:`) & Collaborative Archives:**
   Large files split into fixed-size ownerless `/c/<sha256>` chunks plus an
   immutable `/c/<manifest_sha>` manifest. Every chunk and the reassembled
   payload are verified fail-closed against SHA-256. Collaborative archives bind
   a signed `/k/<pub>/archive-<name>` head (<= 4 KiB) to an immutable JSON
   catalog in `/c/`, allowing arbitrary archive sizes that third parties can
   cryptographically verify and co-fund.
3. **Open Injected Lua Protocol Runner:**
   `lichen/register-protocol!` accepts any declarative Lua worker specification
   and deploys/calls it through CES's generic `ces/ensure-service!`. The four
   built-in protocols (`pipe`, `room`, `queue`, `parcel`) have zero privileged
   hooks inside `base/lib/ces/`.
4. **Multi-Peer Runtime Simulation (`lichen sim`):**
   `lichen/set-backend!` injects an in-memory multi-rock world implementing rent
   burn, expiry sweeps, rock churn, Ed25519 head verification, and exact wire
   emulation of the Lua workers so survival, deduplication, and throughput can
   be measured offline in milliseconds.
