#!/usr/bin/env node
// ext/lang/node/worker.mjs — Persistent NDJSON IPC worker for shimu ext/lang/node
// Isolates user console output onto stderr so stdout stays 100% clean NDJSON.
import { Console } from "node:console";
import readline from "node:readline";
import vm from "node:vm";

const isolatedConsole = new Console({ stdout: process.stderr, stderr: process.stderr });
const ctx = vm.createContext({
  console: isolatedConsole,
  Math, JSON, Date, RegExp, Map, Set, Array, Object, Number, String, Boolean, BigInt, Buffer, URL,
});

function safeErr(e) {
  try {
    if (e && typeof e === "object") {
      let nm = "Error";
      try {
        if (e.name !== undefined && e.name !== null) nm = String(e.name);
      } catch {
        nm = "Error";
      }
      let msg;
      try {
        msg = e.message !== undefined ? String(e.message) : String(e);
      } catch {
        msg = "<unstringifiable error>";
      }
      return `${nm}: ${msg}`;
    }
    return String(e);
  } catch {
    return "Error: <unstringifiable error>";
  }
}

function serializeReply(obj) {
  try {
    return JSON.stringify(obj, (_k, v) => {
      if (typeof v === "bigint") return v.toString();
      if (typeof v === "number" && !Number.isFinite(v)) {
        throw new TypeError(`non-finite number (${v}) is not valid JSON`);
      }
      return v;
    });
  } catch (e) {
    return JSON.stringify({ ok: false, err: `non-JSON result (${safeErr(e)})` });
  }
}

function reply(obj, cb) {
  const line = serializeReply(obj) + "\n";
  if (cb) process.stdout.write(line, cb);
  else process.stdout.write(line);
}

process.on("unhandledRejection", (reason) => {
  process.stderr.write(`worker unhandledRejection: ${safeErr(reason)}\n`);
});

async function main() {
  const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
  for await (const raw of rl) {
    const s = raw.trim();
    if (!s) continue;
    let req;
    try {
      req = JSON.parse(s);
    } catch (e) {
      reply({ ok: false, err: `bad json: ${safeErr(e)}` });
      continue;
    }
    if (!req || typeof req !== "object" || Array.isArray(req)) {
      reply({ ok: false, err: "request must be a JSON object" });
      continue;
    }
    const op = req.op || "";
    if (op === "ping") {
      reply({ ok: true, result: "pong" });
      continue;
    }
    if (op === "quit") {
      rl.close();
      reply({ ok: true, result: "bye" }, () => process.exit(0));
      return;
    }
    if (op === "eval" || op === "exec") {
      const savedVars = op === "eval" && req.vars && typeof req.vars === "object" && !Array.isArray(req.vars)
        ? Object.keys(req.vars).map((k) => [k, Object.prototype.hasOwnProperty.call(ctx, k), ctx[k]])
        : null;
      try {
        if (req.vars && typeof req.vars === "object" && !Array.isArray(req.vars)) {
          Object.assign(ctx, req.vars);
        }
        let out;
        if (op === "eval") {
          if (typeof req.expr !== "string") {
            reply({ ok: false, err: "missing expr" });
            continue;
          }
          // Compile first so runtime SyntaxErrors (e.g. JSON.parse('{')) never execute twice!
          let script;
          try {
            script = new vm.Script(`(\n${req.expr}\n)`);
          } catch (se) {
            if (se && se.name === "SyntaxError") {
              script = new vm.Script(`${req.expr}\n`);
            } else {
              throw se;
            }
          }
          out = script.runInContext(ctx, { timeout: 9000 });
        } else {
          if (typeof req.code !== "string") {
            reply({ ok: false, err: "missing code" });
            continue;
          }
          out = vm.runInContext(`${req.code}\n`, ctx, { timeout: 9000 });
        }
        if (out && typeof out.then === "function") {
          out = await out;
        }
        reply({ ok: true, result: out === undefined ? null : out });
      } catch (e) {
        reply({ ok: false, err: safeErr(e) });
      } finally {
        if (savedVars) {
          for (const [k, had, prev] of savedVars) {
            if (had) ctx[k] = prev;
            else delete ctx[k];
          }
        }
      }
      continue;
    }
    reply({ ok: false, err: `unknown op: ${op}` });
  }
}

main();
