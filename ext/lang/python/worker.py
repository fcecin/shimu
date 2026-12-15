#!/usr/bin/env python3
"""
ext/lang/python/worker.py — Persistent JSON-line IPC worker for shimu ext/lang/python.
Speaks the exact same NDJSON protocol as ext/shimu_ext.h:
  Request:  {"op":"ping"|"eval"|"exec"|"call"|"quit", ...}\n
  Response: {"ok":true,"result":...}\n  or  {"ok":false,"err":"..."}\n

All user stdout/stdin is isolated from the IPC channel so print()/input() in
user code or third-party libraries can never corrupt or hang framing.
"""
import importlib
import io
import json
import os
import sys

# Lock dedicated OS-level IPC descriptors and redirect fd 0 -> devnull, fd 1 -> stderr
# so even C extensions, os.system(), or subprocesses can never corrupt or hang framing.
try:
    _ipc_in_fd = os.dup(0)
    _ipc_out_fd = os.dup(1)
    _devnull_fd = os.open(os.devnull, os.O_RDONLY)
    try:
        os.dup2(_devnull_fd, 0)
    finally:
        os.close(_devnull_fd)
    os.dup2(2, 1)
    _IPC_IN = os.fdopen(_ipc_in_fd, "r", encoding="utf-8", errors="replace")
    _IPC_OUT = os.fdopen(_ipc_out_fd, "w", encoding="utf-8", errors="replace")
except OSError:
    _IPC_IN = sys.stdin
    _IPC_OUT = sys.stdout
    for _s in (_IPC_IN, _IPC_OUT):
        if hasattr(_s, "reconfigure"):
            try:
                _s.reconfigure(encoding="utf-8", errors="replace")
            except Exception:
                pass
sys.stdout = sys.stderr
sys.stdin = io.StringIO("")


def safe_err(e):
    try:
        return f"{type(e).__name__}: {e}"
    except BaseException:
        try:
            return f"{type(e).__name__}: <unstringifiable error>"
        except BaseException:
            return "Error: <unstringifiable error>"


def reply(obj):
    try:
        payload = json.dumps(obj, separators=(",", ":"), allow_nan=False)
    except (TypeError, ValueError) as e:
        payload = json.dumps(
            {"ok": False, "err": f"non-JSON result ({safe_err(e)})"},
            separators=(",", ":"),
        )
    _IPC_OUT.write(payload + "\n")
    _IPC_OUT.flush()


def main():
    ns = {"__builtins__": __builtins__}
    for raw in _IPC_IN:
        raw = raw.strip()
        if not raw:
            continue
        try:
            req = json.loads(raw)
        except Exception as e:
            reply({"ok": False, "err": f"bad json: {safe_err(e)}"})
            continue
        if not isinstance(req, dict):
            reply({"ok": False, "err": "request must be a JSON object"})
            continue
        op = req.get("op", "")
        if op == "ping":
            reply({"ok": True, "result": "pong"})
        elif op == "quit":
            reply({"ok": True, "result": "bye"})
            break
        elif op == "eval":
            try:
                env = dict(ns)
                extra = req.get("vars")
                if isinstance(extra, dict):
                    env.update(extra)
                # Pass same dict as globals+locals so comprehensions/lambdas see vars
                res = eval(req["expr"], env, env)
                reply({"ok": True, "result": res})
            except BaseException as e:
                reply({"ok": False, "err": safe_err(e)})
        elif op == "exec":
            try:
                exec(req["code"], ns, ns)
                reply({"ok": True, "result": True})
            except BaseException as e:
                reply({"ok": False, "err": safe_err(e)})
        elif op == "call":
            try:
                mod = importlib.import_module(req["module"])
                fn = mod
                for attr in req["func"].split("."):
                    fn = getattr(fn, attr)
                args = req.get("args") or []
                kwargs = req.get("kwargs") or {}
                reply({"ok": True, "result": fn(*args, **kwargs)})
            except BaseException as e:
                reply({"ok": False, "err": safe_err(e)})
        else:
            reply({"ok": False, "err": f"unknown op: {op}"})


if __name__ == "__main__":
    main()
