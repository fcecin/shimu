# Lichen — Zero-Address P2P File Swarms, Archives & Protocols over CES

Lichen (`shimu -x lichen`) builds user-facing file swarms, collaborative
archives, rooms, queues, pipes, and signed (optionally E2E-encrypted via `--secret` / `--secret-file`) messages on top of
Shimu's CES substrate (your CES servers, requiring `cesh` via `shimu -x ext install cesh`).

- **Tokenized addressing (no manual server config):** peers exchange opaque
  base64url tokens (`lichen:f1:`, `lichen:c1:`, `lichen:d1:`, `lichen:r1:`) or
  passphrases instead of raw `host:port` endpoints. Each token embeds server
  endpoint hints plus object/content hashes so the recipient can fetch or join
  without manually managing server lists.
- **How it works under the hood:** a private file (the default of `lichen share`) is
  one encrypted file in your own `/h/<your-key>/` space. A public file (`--public`) and
  each archive store content-addressed `/c/<sha256>` chunks, and an archive also has a
  signed `/k/` catalog. Your CES servers keep them while their rent is funded; `room`, `queue`, and `pipe` run as rent-funded
  Lua Compute Services (`room_v1`, `queue_v1`, `beam_v1`) hosted on a CES server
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

# Share a file. It is private: ChaCha20-Poly1305 encrypts it before the upload,
# and only a person with the link can read it.
shimu -x lichen share notes.txt

# Share a public file into the ownerless content-addressed swarm (chunked + verified).
# WARNING: anyone can read it, and nobody can delete it before its rent expires.
shimu -x lichen share big.tar --public --chunked
shimu -x lichen inspect lichen:c1:...          # offline decode (zero network, zero spend)
shimu -x lichen get lichen:c1:... -o big.tar

# Enable symbiotic commons co-funding (fund-on-open donation + replica healing)
shimu -x lichen commons donate 5 --rehost
shimu -x lichen commons fund lichen:c1:... 1000000

# Collaborative Internet Archive (anyone can verify and co-fund)
# WARNING: anyone can read an archive, and nobody can delete its files before they expire.
shimu -x lichen archive put corpus papers/intro.txt intro.txt
shimu -x lichen archive ls me corpus
shimu -x lichen archive verify me corpus
shimu -x lichen archive fund <pubkey> corpus 5000000

# Zero-address P2P protocols
shimu -x lichen room new
shimu -x lichen queue new
shimu -x lichen pipe new
shimu -x lichen send <peer> "hello" --secret-file secret.txt   # not encrypted without a secret
shimu -x lichen inbox --secret-file secret.txt

# Measure survival, dedup, throughput, archive, and protocol delivery offline
shimu -x lichen sim --peers 8 --servers 6 --epochs 10 --churn 2 --replicas 3
```

## When Not to Use Lichen

- **Permanent archival hosting:** Lichen files and organelles live on rent-funded CES servers and expire if nobody keeps paying rent. Use S3, Backblaze, GitHub, or cold local backups for permanent archives.
- **Large high-throughput swarms (multi-GB media) or DHT-native ecosystems:** Use BitTorrent or IPFS; Lichen targets small-to-medium payloads paid with CPU postage across configured CES servers.
- **Deletable public posts:** `lichen share --public` writes to ownerless `/c/<sha256>`, which nobody can delete early.

## Testing

```sh
./shimu base/lib/lichen/test_lichen.shimu
```
