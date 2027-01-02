#!/usr/bin/env node
// core/shivm.js — Sealed portable Node.js carrier for shivm/0 (see carriers/shivm_browser.js for Browser ESM)
'use strict';

const MEM_INIT = 16 * 1024 * 1024;
const MEM_MAX = 0x7fff0000;
const PAGE_SIZE = 65536;
const STACK_MAX = 4096;
const CODE_MAX = 4 * 1024 * 1024;
const PATH_MAX_B = 1024;

function parseSvm(text) {
  const cleaned = text.replace(/#[^\n]*/g, '').trim();
  if (!cleaned) throw new Error('shivm.js: empty image');
  const toks = cleaned.split(/\s+/);
  if (toks.length < 2 || toks[0] !== 'SHIV0') throw new Error('shivm.js: bad magic');
  if (!/^[0-9]+$/.test(toks[1])) throw new Error('shivm.js: bad code length');
  const len = Number(toks[1]);
  if (!Number.isInteger(len) || len < 0 || len > CODE_MAX) throw new Error('shivm.js: code length OOB');
  if (toks.length - 2 !== len) throw new Error(`shivm.js: image length mismatch (${toks.length - 2} != ${len})`);
  const code = new Int32Array(len);
  for (let i = 0; i < len; i++) {
    const t = toks[i + 2];
    if (!/^-?[0-9]+$/.test(t)) throw new Error(`shivm.js: malformed int at ${i}`);
    // Exact wrapping 32-bit parse even for values > 2^31-1
    let v = BigInt(t);
    code[i] = Number(BigInt.asIntN(32, v));
  }
  return code;
}

function runShivm(code, host, opts) {
  let memSize = MEM_INIT;
  let MEM = new Uint8Array(memSize);
  const S = new Int32Array(STACK_MAX);
  const R = new Int32Array(STACK_MAX);
  let pc = 0, sp = 0, rp = 0;
  const codeLen = code.length;
  const maxSteps = (opts && opts.maxSteps) ? opts.maxSteps : 0;
  const noFs = !!(opts && opts.noFs);
  const roFs = !!(opts && opts.roFs);
  let steps = 0;

  function trap(msg) { throw new Error('shivm.js: ' + msg); }
  function readPath(pp, pn) {
    if (pp < 0 || pn <= 0 || pn >= PATH_MAX_B || pp > memSize - pn) return null;
    for (let i = 0; i < pn; i++) if (MEM[pp + i] === 0) return null;
    return Buffer.from(MEM.subarray(pp, pp + pn)).toString('utf8');
  }

  while (true) {
    if (maxSteps > 0 && ++steps > maxSteps) trap('step limit exceeded');
    if (pc < 0 || pc >= codeLen) trap(`PC out of bounds: ${pc}`);
    const op = code[pc++];
    switch (op) {
      case 0: if (sp < 1) trap('stack underflow'); return S[sp - 1] & 255;
      case 1: if (pc >= codeLen || sp >= STACK_MAX) trap('push trap'); S[sp++] = code[pc++]; break;
      case 2: if (sp < 1 || sp >= STACK_MAX) trap('dup trap'); S[sp] = S[sp - 1]; sp++; break;
      case 3: if (sp < 1) trap('stack underflow'); sp--; break;
      case 4: { if (sp < 2) trap('stack underflow'); const t = S[sp - 1]; S[sp - 1] = S[sp - 2]; S[sp - 2] = t; break; }
      case 5: if (sp < 2 || sp >= STACK_MAX) trap('over trap'); S[sp] = S[sp - 2]; sp++; break;
      case 6: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] + b) | 0; break; }
      case 7: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] - b) | 0; break; }
      case 8: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = Math.imul(S[sp - 1], b); break; }
      case 9: {
        if (sp < 2) trap('stack underflow');
        const b = S[--sp], a = S[sp - 1];
        if (b === 0) trap('division by zero');
        S[sp - 1] = (a === -2147483648 && b === -1) ? -2147483648 : ((a / b) | 0);
        break;
      }
      case 10: {
        if (sp < 2) trap('stack underflow');
        const b = S[--sp], a = S[sp - 1];
        if (b === 0) trap('modulo by zero');
        S[sp - 1] = (a === -2147483648 && b === -1) ? 0 : ((a % b) | 0);
        break;
      }
      case 11: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] < b ? 1 : 0; break; }
      case 12: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] === b ? 1 : 0; break; }
      case 13: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] & b; break; }
      case 14: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] | b; break; }
      case 15: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] ^ b; break; }
      case 16: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] << (b & 31); break; }
      case 17: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] >>> (b & 31)) | 0; break; }
      case 18: {
        if (sp < 1) trap('stack underflow');
        const a = S[sp - 1];
        if (a < 0 || a >= memSize) trap('LD8 OOB');
        S[sp - 1] = MEM[a];
        break;
      }
      case 19: {
        if (sp < 2) trap('stack underflow');
        const v = S[--sp], a = S[--sp];
        if (a < 0 || a >= memSize) trap('ST8 OOB');
        MEM[a] = v & 255;
        break;
      }
      case 20: {
        if (sp < 1) trap('stack underflow');
        const a = S[sp - 1];
        if (a < 0 || a > memSize - 4) trap('LD32 OOB');
        S[sp - 1] = (MEM[a] | (MEM[a+1] << 8) | (MEM[a+2] << 16) | (MEM[a+3] << 24)) | 0;
        break;
      }
      case 21: {
        if (sp < 2) trap('stack underflow');
        const v = S[--sp], a = S[--sp];
        if (a < 0 || a > memSize - 4) trap('ST32 OOB');
        MEM[a] = v & 255; MEM[a+1] = (v >>> 8) & 255;
        MEM[a+2] = (v >>> 16) & 255; MEM[a+3] = (v >>> 24) & 255;
        break;
      }
      case 22: if (pc >= codeLen) trap('JMP OOB'); pc = code[pc]; break;
      case 23: { if (pc >= codeLen || sp < 1) trap('JZ trap'); const t = code[pc++]; if (S[--sp] === 0) pc = t; break; }
      case 24: { if (pc >= codeLen || rp >= STACK_MAX) trap('CALL trap'); const t = code[pc++]; R[rp++] = pc; pc = t; break; }
      case 25: if (rp < 1) trap('RET underflow'); pc = R[--rp]; break;
      case 26: if (sp < 1 || rp >= STACK_MAX) trap('TOR trap'); R[rp++] = S[--sp]; break;
      case 27: if (rp < 1 || sp >= STACK_MAX) trap('FROMR trap'); S[sp++] = R[--rp]; break;
      case 28: { if (sp < 1 || rp >= STACK_MAX) trap('ICALL trap'); const t = S[--sp]; R[rp++] = pc; pc = t; break; }
      case 29: {
        if (sp < 1) trap('SYS underflow');
        const sys = S[--sp];
        if (sys === 0) { if (sp >= STACK_MAX) trap('stack overflow'); S[sp++] = host.getc(); }
        else if (sys === 1) { if (sp < 1) trap('stack underflow'); host.putc(S[sp - 1] & 255); S[sp - 1] = 0; }
        else if (sys === 2) { if (sp < 1) trap('stack underflow'); host.errc(S[sp - 1] & 255); S[sp - 1] = 0; }
        else if (sys === 3) {
          if (sp < 4) trap('stack underflow');
          const maxN = S[--sp], dst = S[--sp], pn = S[--sp], pp = S[sp - 1];
          const path = noFs ? null : readPath(pp, pn);
          if (path === null || dst < 0 || maxN < 0 || dst > memSize - maxN) S[sp - 1] = -1;
          else S[sp - 1] = host.readFile(path, MEM, dst, maxN);
        } else if (sys === 4) {
          if (sp < 4) trap('stack underflow');
          const sn = S[--sp], spP = S[--sp], pn = S[--sp], pp = S[sp - 1];
          const path = (noFs || roFs) ? null : readPath(pp, pn);
          if (path === null || spP < 0 || sn < 0 || spP > memSize - sn) S[sp - 1] = -1;
          else S[sp - 1] = host.writeFile(path, MEM.subarray(spP, spP + sn));
        } else if (sys === 5) {
          if (sp < 3) trap('stack underflow');
          const maxN = S[--sp], dst = S[--sp], idx = S[sp - 1];
          if (dst < 0 || maxN < 0 || dst > memSize - maxN) S[sp - 1] = -1;
          else S[sp - 1] = host.arg(idx, MEM, dst, maxN);
        } else if (sys === 6) {
          if (sp >= STACK_MAX) trap('stack overflow');
          S[sp++] = memSize;
        } else if (sys === 7) {
          if (sp < 1) trap('stack underflow');
          const dp = S[sp - 1];
          if (dp === 0) { S[sp - 1] = memSize; }
          else if (dp < 0 || dp > Math.floor((MEM_MAX - memSize) / PAGE_SIZE)) { S[sp - 1] = -1; }
          else {
            const newSize = memSize + dp * PAGE_SIZE;
            try {
              const next = new Uint8Array(newSize);
              next.set(MEM);
              MEM = next;
              memSize = newSize;
              S[sp - 1] = memSize;
            } catch (_) { S[sp - 1] = -1; }
          }
        } else if (sys === 8) {
          if (sp < 5) trap('stack underflow');
          const respMax = S[--sp], respP = S[--sp], reqN = S[--sp], reqP = S[--sp], hop = S[sp - 1];
          if (reqP < 0 || reqN < 0 || reqP > memSize - reqN ||
              respP < 0 || respMax < 0 || respP > memSize - respMax ||
              typeof host.hostOp !== 'function') {
            S[sp - 1] = -1;
          } else {
            const r = host.hostOp(hop, MEM, reqP, reqN, respP, respMax);
            S[sp - 1] = (typeof r === 'number' && r >= 0 && r <= respMax) ? (r | 0) : -1;
          }
        } else trap(`unknown sys ${sys}`);
        break;
      }
      default: trap(`illegal opcode ${op} at pc=${pc - 1}`);
    }
  }
}

if (require.main === module) {
  const fs = require('fs');
  let argi = 2;
  const opts = { noFs: false, roFs: false, maxSteps: 0 };
  while (argi < process.argv.length && process.argv[argi].startsWith('--')) {
    const a = process.argv[argi];
    if (a === '--no-fs') { opts.noFs = true; argi++; }
    else if (a === '--ro-fs') { opts.roFs = true; argi++; }
    else if (a === '--max-steps' && argi + 1 < process.argv.length) {
      if (!/^[0-9]+$/.test(process.argv[argi + 1])) { process.stderr.write('shivm.js: bad --max-steps\n'); process.exit(2); }
      opts.maxSteps = Number(process.argv[argi + 1]); argi += 2;
    } else if (a === '--') { argi++; break; }
    else { process.stderr.write(`shivm.js: unknown option ${a}\n`); process.exit(2); }
  }
  if (argi >= process.argv.length) {
    process.stderr.write('usage: shivm.js [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]\n');
    process.exit(2);
  }
  const outChunks = [];
  function flushOut() {
    if (outChunks.length) { fs.writeSync(1, Buffer.from(outChunks)); outChunks.length = 0; }
  }
  try {
    const code = parseSvm(fs.readFileSync(process.argv[argi], 'utf8'));
    const args = process.argv.slice(argi + 1);
    const stdinChunk = Buffer.alloc(4096);
    let stdinPos = 0, stdinEnd = 0, stdinEof = false;
    const rc = runShivm(code, {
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
      putc(b) { outChunks.push(b); if (outChunks.length >= 4096) flushOut(); },
      errc(b) { fs.writeSync(2, Buffer.from([b])); },
      readFile(p, mem, dst, maxN) {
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
      writeFile(p, slice) {
        try { fs.writeFileSync(p, slice); return slice.length; } catch (_) { return -1; }
      },
      arg(idx, mem, dst, maxN) {
        if (idx < 0 || idx >= args.length) return -1;
        const buf = Buffer.from(args[idx], 'utf8');
        const n = Math.min(buf.length, maxN);
        buf.copy(mem, dst, 0, n);
        return n;
      },
    }, opts);
    flushOut();
    process.exit(rc);
  } catch (e) {
    flushOut();
    process.stderr.write((e && e.message ? e.message : String(e)) + '\n');
    process.exit(2);
  }
}

module.exports = { parseSvm, runShivm, MEM_SIZE: MEM_INIT, MEM_MAX, STACK_MAX };
