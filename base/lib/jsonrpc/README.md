# `base/lib/jsonrpc/` — JSON-RPC 2.0 Primitive for Shimu

Zero-dependency JSON-RPC 2.0 codec and IPC helper (pure computation once imported; importing from disk requires `fs-read`) shared across Shimu's wire protocols:

- **MCP servers** (`--mcp`, `ces mcp`, `lichen mcp`): JSON-RPC 2.0 over stdio
- **Local browser apps** (`base/lib/webapp/` + `/shimu.js` + `base/lib/ces/web/shell.js`): JSON-RPC 2.0 requests/responses + Notifications (no `id`) for server-pushed events
- **Jailed app IPC** (`--ipc-fds 3,4`, `app/ipc` <-> `ces/run-app-broker!`): JSON-RPC 2.0 over line-delimited IPC pipes

Single-message framing only (JSON-RPC 2.0 batch arrays are not supported; `params` must be an object/array or omitted/nil on notifications).

## Wire Format

- **Request:** `{"jsonrpc":"2.0","id":1,"method":"add","params":{"a":1,"b":2}}`
- **Notification (push event):** `{"jsonrpc":"2.0","method":"added","params":{"sum":3}}`
- **Success response:** `{"jsonrpc":"2.0","id":1,"result":{"sum":3}}`
- **Error response:** `{"jsonrpc":"2.0","id":1,"error":{"code":-32601,"message":"unknown method","data":{"code":"E_METHOD"}}}`

Standard JSON-RPC 2.0 integer codes (`-32700`, `-32600`, `-32601`, `-32602`, `-32603`, `-32000..-32099`) are always emitted in `error.code`, while symbolic app/broker error codes (e.g. `E_METHOD`, `CAP_DENIED`, `BUDGET_EXCEEDED`) are carried in `error.data.code`.

## API

```lisp
(import "base/lib/jsonrpc/jsonrpc.shimu" "jsonrpc")

(jsonrpc/request id method params)        ; JSON-RPC 2.0 Request map
(jsonrpc/notify method params)            ; JSON-RPC 2.0 Notification map (no id)
(jsonrpc/result id value)                 ; JSON-RPC 2.0 Success Response map
(jsonrpc/error-resp id code msg [data])   ; JSON-RPC 2.0 Error Response map
(jsonrpc/parse-request map)               ; Validate request or notification
(jsonrpc/parse-response map)              ; Validate result or error response
(jsonrpc/ipc-call id method params [opt]) ; Round-trip JSON-RPC 2.0 over ipc/*
```
