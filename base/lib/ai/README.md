# `base/lib/ai/` - AI Device Multiplexer & Generic Facade

Treats installed AI extensions (`ext/ai/*`) like pluggable devices behind a single uniform `shimu` interface: probe what's available on the machine, route by policy (`auto`, `other`, explicit device, fallback), enforce effort & call budgets, and optionally cache responses by SHA-256.

## Supported Devices (`ext/ai/*`)

- **[`ext/ai/claude/`](../../../ext/ai/claude/ext.shimu)**: local subscription Claude Code CLI (`claude -p`)
- **[`ext/ai/codex/`](../../../ext/ai/codex/ext.shimu)**: local subscription Codex CLI (`codex exec`)
- **[`ext/ai/agy/`](../../../ext/ai/agy/ext.shimu)**: local subscription Antigravity CLI (`agy --print`)
- **[`ext/ai/ces/`](../../../ext/ai/ces/ext.shimu)**: zero-API-key CES mesh AI (`cesh think`, fueled automatically via `base/lib/ces/`)

Any additional `ext/ai/<name>/ext.shimu` extension (or runtime `(ai/register-device! name spec)`) implementing `info` and `ask` is discovered and routed automatically.

## Transport Modes

- **`"print"` (implemented):** stateless, isolated, one-shot subscription CLI calls (`claude -p`, `codex exec`, `agy --print`) with zero settings/session bleed and automatic recursive-session env cleanup.
- **`"api"` (planned):** direct HTTP OpenAI-compatible / Anthropic API devices using the same `(ai/ask ...)` facade.
- **`"tmux"` (planned):** persistent interactive terminal sessions managed over `tmux` panes.

## Quickstart

```sh
# Probe available AI devices on this machine
./shimu base/lib/ai/ai.shimu probe

# Preview exact routed command without spending tokens
./shimu base/lib/ai/ai.shimu ask --device auto --effort medium --dry-run "Explain this diff"
./shimu base/lib/ai/ai.shimu ask --device other --dry-run "Review this patch independently"

# Run a real one-shot query via your local subscription CLI
./shimu base/lib/ai/ai.shimu ask --device auto "Reply with the word ok"

# Run the offline zero-token self-test suite
./shimu base/lib/ai/test_ai.shimu
```

## Library Usage

```lisp
(def AI_LIB_ONLY true)
(load "base/lib/ai/ai.shimu")

(println (ai/devices))
(let ((res (ai/ask "List 3 prime numbers."
                   (map "device" "auto"
                        "effort" "low"
                        "system" "Be concise."
                        "cache_dir" "/tmp/my_ai_cache"))))
  (println (get res "device") "->" (get res "text")))
```

Environment overrides: `SHIMU_AI_DEVICE`, `SHIMU_AI_MAX_EFFORT`, `SHIMU_AI_MAX_CALLS`, `SHIMU_AI_CACHE`, `SHIMU_AI_CLAUDE_MODEL`, `SHIMU_AI_CODEX_MODEL`, `SHIMU_AI_AGY_MODEL`.
