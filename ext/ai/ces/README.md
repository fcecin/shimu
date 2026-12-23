# `ext/ai/ces` — Zero-API-Key CES Mesh AI Device

Plugs CES `builtin:think` into [`base/lib/ai/`](../../../base/lib/ai/README.md) via [`ext/tools/cesh`](../../tools/cesh/README.md) and [`base/lib/ces/`](../../../base/lib/ces/README.md).

Zero API keys, zero subscriptions, zero accounts, and zero `SHIMU_*` environment variables — fueled automatically from your local CES wallet.

**Note:** Prompts sent to `builtin:think` are processed in plaintext by the selected CES server's inference model. Do not send sensitive secrets.

```sh
./shimu ext/ext.shimu install cesh
./shimu base/lib/ai/ai.shimu ask --device ces "Reply with one word: WHALE"
```
