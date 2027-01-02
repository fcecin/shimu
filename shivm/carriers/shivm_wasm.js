#!/usr/bin/env node
// carriers/shivm_wasm.js — Run any .wasm module emitted by boosters/gen_wasm32.sva!
// Supports --no-fs, --ro-fs, --, fail-closed trap exit(2), bounded READ_FILE & streaming GETC.
'use strict';
const fs = require('fs');

const PATH_MAX_B = 1024;
let argi = 2;
let noFs = false, roFs = false;

while (argi < process.argv.length && process.argv[argi].startsWith('--')) {
  const a = process.argv[argi];
  if (a === '--no-fs') { noFs = true; argi++; }
  else if (a === '--ro-fs') { roFs = true; argi++; }
  else if (a === '--max-steps') {
    process.stderr.write('shivm_wasm.js: --max-steps is not supported by compiled WASM modules (use --carrier=js|elf|c|awk|sh)\n');
    process.exit(2);
  } else if (a === '--') { argi++; break; }
  else {
    process.stderr.write(`shivm_wasm.js: unknown option ${a}\n`);
    process.exit(2);
  }
}

if (argi >= process.argv.length) {
  process.stderr.write('usage: shivm_wasm.js [--no-fs] [--ro-fs] <program.wasm> [args...]\n');
  process.exit(2);
}

const wasmPath = process.argv[argi];
const progArgs = process.argv.slice(argi + 1);
let inst = null;
const stdinChunk = Buffer.alloc(4096);
let stdinPos = 0, stdinEnd = 0, stdinEof = false;
const outChunks = [];

function flushOut() {
  if (outChunks.length) { fs.writeSync(1, Buffer.from(outChunks)); outChunks.length = 0; }
}

function getMem() {
  const raw = new Uint8Array(inst.exports.memory.buffer);
  const base = inst.exports.mem_base ? inst.exports.mem_base.value : 0;
  return raw.subarray(base);
}

function readPath(mem, pp, pn) {
  if (pp < 0 || pn <= 0 || pn >= PATH_MAX_B || pp > mem.length - pn) return null;
  for (let i = 0; i < pn; i++) if (mem[pp + i] === 0) return null;
  return Buffer.from(mem.subarray(pp, pp + pn)).toString('utf8');
}

const imports = {
  env: {
    getc() {
      while (stdinPos >= stdinEnd) {
        if (stdinEof) return -1;
        try {
          const n = fs.readSync(0, stdinChunk, 0, stdinChunk.length, null);
          if (n <= 0) { stdinEof = true; return -1; }
          stdinPos = 0; stdinEnd = n;
        } catch (e) {
          if (e && e.code === 'EAGAIN') continue;
          stdinEof = true; return -1;
        }
      }
      return stdinChunk[stdinPos++];
    },
    putc(b) {
      outChunks.push(b & 255);
      if (outChunks.length >= 4096) flushOut();
      return 0;
    },
    errc(b) {
      fs.writeSync(2, Buffer.from([b & 255]));
      return 0;
    },
    read(pp, pn, dst, maxN) {
      if (noFs) return -1;
      const mem = getMem();
      const p = readPath(mem, pp, pn);
      if (p === null || dst < 0 || maxN < 0 || dst > mem.length - maxN) return -1;
      let fd = -1;
      try {
        fd = fs.openSync(p, 'r');
        let got = 0;
        while (got < maxN) {
          const n = fs.readSync(fd, mem, dst + got, maxN - got, null);
          if (n <= 0) break;
          got += n;
        }
        return got;
      } catch (_) { return -1; }
      finally { if (fd >= 0) { try { fs.closeSync(fd); } catch (_) {} } }
    },
    writ(pp, pn, src, sn) {
      if (noFs || roFs) return -1;
      const mem = getMem();
      const p = readPath(mem, pp, pn);
      if (p === null || src < 0 || sn < 0 || src > mem.length - sn) return -1;
      try { fs.writeFileSync(p, mem.subarray(src, src + sn)); return sn; } catch (_) { return -1; }
    },
    arg(idx, dst, maxN) {
      const mem = getMem();
      if (idx < 0 || idx >= progArgs.length || dst < 0 || maxN < 0 || dst > mem.length - maxN) return -1;
      const buf = Buffer.from(progArgs[idx], 'utf8');
      const n = Math.min(buf.length, maxN);
      buf.copy(mem, dst, 0, n);
      return n;
    },
    host(hop, reqP, reqN, respP, respMax) {
      return -1;
    },
  }
};

try {
  const wasmBytes = fs.readFileSync(wasmPath);
  const mod = new WebAssembly.Module(wasmBytes);
  inst = new WebAssembly.Instance(mod, imports);
  const rc = inst.exports.main();
  flushOut();
  process.exit(rc < 0 ? 2 : (rc & 255));
} catch (e) {
  flushOut();
  process.stderr.write('shivm_wasm.js: ' + (e && e.message ? e.message : String(e)) + '\n');
  process.exit(2);
}
