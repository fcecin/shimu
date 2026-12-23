# Lichen — Zero-Address P2P File Swarms, Archives & Protocols over CES

Lichen (`shimu -x lichen`) builds user-facing file swarms, collaborative
archives, rooms, queues, pipes, and signed (optionally E2E-encrypted via `--secret` / `--secret-file`) dead-drop parcels on top of
Shimu's CES substrate ("rocks", requiring `cesh` via `shimu -x ext install cesh`).

- **Tokenized addressing (no manual server config):** peers exchange opaque
  base64url tokens (`lichen:f1:`, `lichen:c1:`, `lichen:d1:`, `lichen:r1:`) or
  passphrases instead of raw `host:port` endpoints. Each token embeds rock
  endpoint hints plus object/content hashes so the recipient can fetch or join
  without manually managing server lists.
- **How it works under the hood:** shared files and archives store content-addressed
  `/c/<sha256>` chunks and signed `/k/` catalogs across your configured CES rocks
  (replicated while rent is funded); `room`, `queue`, and `pipe` run as rent-funded
  Lua Compute Services (`room_v1`, `queue_v1`, `beam_v1`) hosted on a CES rock
  (not a DHT).
- **Pure Unix CLI + MCP + runtime simulation:** scriptable commands (`--json`,
  `-` stdin, `--max-bytes` receive caps, exit `2` on invalid flags), 14 annotated
  MCP tools (`lichen mcp`, `--max-spend` bounded), and a built-in multi-peer
  simulation & telemetry harness (`lichen sim`).

## Quick Start

```sh
# Inspect peer identity and substrate readiness
shimu -x lichen id
shimu -x lichen status

# Share a file into the ownerless content-addressed swarm (chunked + verified)
# WARNING: /c/<sha256> is public & ownerless (irreversible until rent expires).
# Pass --private to ChaCha20-Poly1305 E2E-encrypt before uploading.
shimu -x lichen share notes.txt
shimu -x lichen share secret.txt --private
shimu -x lichen share big.tar --chunked
shimu -x lichen inspect lichen:c1:...          # offline decode (zero network, zero spend)
shimu -x lichen get lichen:c1:... -o big.tar

# Enable symbiotic commons co-funding (fund-on-open tithe + replica healing)
shimu -x lichen commons tithe 5 --rehost
shimu -x lichen commons fund lichen:c1:... 1000000

# Collaborative Internet Archive (anyone can verify and co-fund)
shimu -x lichen archive put corpus papers/intro.txt intro.txt
shimu -x lichen archive ls me corpus
shimu -x lichen archive verify me corpus
shimu -x lichen archive fund <pubkey> corpus 5000000

# Zero-address P2P protocols
shimu -x lichen room new
shimu -x lichen queue new
shimu -x lichen pipe new
shimu -x lichen parcel <peer> "hello" --secret-file secret.txt
shimu -x lichen parcels --secret-file secret.txt

# Measure survival, dedup, throughput, archive, and protocol delivery offline
shimu -x lichen sim --peers 8 --rocks 6 --epochs 10 --churn 2 --replicas 3
```

## When Not to Use Lichen

- **Permanent archival hosting:** Lichen files and organelles live on rent-funded CES rocks and expire if nobody keeps paying rent. Use S3, Backblaze, GitHub, or cold local backups for permanent archives.
- **Large high-throughput swarms (multi-GB media) or DHT-native ecosystems:** Use BitTorrent or IPFS; Lichen targets small-to-medium payloads paid with CPU postage across configured CES rocks.
- **Deletable public posts:** `lichen share` (without `--private`) writes to ownerless `/c/<sha256>`, which cannot be deleted early — always pass `--private` for sensitive data.

## Testing

```sh
./shimu base/lib/lichen/test_lichen.shimu
```
