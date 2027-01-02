// carriers/shivm_browser.js — Zero-dependency Browser ES Module for shivm/0 (.svm AND .wasm)
// Runs completely offline inside any browser tab or Web Worker (zero server, zero Node deps).

export const MEM_SIZE = 16 * 1024 * 1024;
export const MEM_MAX = 0x7fff0000;
export const PAGE_SIZE = 65536;
export const STACK_MAX = 4096;
export const CODE_MAX = 4194304;

export function parseSvm(text) {
  const cleaned = text.replace(/#[^\n]*/g, '').trim();
  if (!cleaned) throw new Error('shivm: empty image');
  const toks = cleaned.split(/\s+/);
  if (toks.length < 2 || toks[0] !== 'SHIV0') throw new Error('shivm: bad magic');
  if (!/^[0-9]+$/.test(toks[1])) throw new Error('shivm: bad code length');
  const len = Number(toks[1]);
  if (!Number.isInteger(len) || len < 0 || len > CODE_MAX) throw new Error('shivm: code length OOB');
  if (toks.length - 2 !== len) throw new Error(`shivm: truncated image (${toks.length - 2} != ${len})`);
  const code = new Int32Array(len);
  for (let i = 0; i < len; i++) {
    const t = toks[i + 2];
    if (!/^-?[0-9]+$/.test(t)) throw new Error(`shivm: malformed int at ${i}`);
    code[i] = Number(BigInt.asIntN(32, BigInt(t)));
  }
  return code;
}

export function runSvmInMemory(svmText, { args = [], stdin = '', files = {}, maxSteps = 5_000_000, hostOp = null } = {}) {
  const code = (svmText instanceof Int32Array) ? svmText : parseSvm(svmText);
  const enc = new TextEncoder(), dec = new TextDecoder();
  const inBytes = enc.encode(stdin);
  let inPos = 0;
  const outBytes = [], errBytes = [];
  const vfs = Object.create(null);
  for (const [k, v] of Object.entries(files)) vfs[k] = (v instanceof Uint8Array) ? new Uint8Array(v) : enc.encode(String(v));

  let memSize = MEM_SIZE;
  let MEM = new Uint8Array(memSize);
  const S = new Int32Array(STACK_MAX);
  const R = new Int32Array(STACK_MAX);
  let pc = 0, sp = 0, rp = 0, steps = 0;
  const codeLen = code.length;
  const trap = (m) => { throw new Error('shivm: ' + m); };
  const readPath = (pp, pn) => {
    if (pp < 0 || pn <= 0 || pn >= 1024 || pp > memSize - pn) return null;
    for (let i = 0; i < pn; i++) if (MEM[pp + i] === 0) return null;
    return dec.decode(MEM.subarray(pp, pp + pn));
  };

  while (true) {
    if (maxSteps > 0 && ++steps > maxSteps) trap('step limit exceeded');
    if (pc < 0 || pc >= codeLen) trap(`PC OOB ${pc}`);
    const op = code[pc++];
    switch (op) {
      case 0: if (sp < 1) trap('stack underflow');
        return { rc: S[sp - 1] & 255, stdout: dec.decode(new Uint8Array(outBytes)), stderr: dec.decode(new Uint8Array(errBytes)), outBytes: new Uint8Array(outBytes), files: vfs, steps };
      case 1: if (pc >= codeLen || sp >= STACK_MAX) trap('push trap'); S[sp++] = code[pc++]; break;
      case 2: if (sp < 1 || sp >= STACK_MAX) trap('dup trap'); S[sp] = S[sp - 1]; sp++; break;
      case 3: if (sp < 1) trap('stack underflow'); sp--; break;
      case 4: { if (sp < 2) trap('stack underflow'); const t = S[sp - 1]; S[sp - 1] = S[sp - 2]; S[sp - 2] = t; break; }
      case 5: if (sp < 2 || sp >= STACK_MAX) trap('over trap'); S[sp] = S[sp - 2]; sp++; break;
      case 6: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] + b) | 0; break; }
      case 7: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] - b) | 0; break; }
      case 8: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = Math.imul(S[sp - 1], b); break; }
      case 9: { if (sp < 2) trap('stack underflow'); const b = S[--sp], a = S[sp - 1]; if (b === 0) trap('div0'); S[sp - 1] = (a === -2147483648 && b === -1) ? -2147483648 : ((a / b) | 0); break; }
      case 10: { if (sp < 2) trap('stack underflow'); const b = S[--sp], a = S[sp - 1]; if (b === 0) trap('mod0'); S[sp - 1] = (a === -2147483648 && b === -1) ? 0 : ((a % b) | 0); break; }
      case 11: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] < b ? 1 : 0; break; }
      case 12: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = S[sp - 1] === b ? 1 : 0; break; }
      case 13: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] &= b; break; }
      case 14: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] |= b; break; }
      case 15: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] ^= b; break; }
      case 16: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] <<= (b & 31); break; }
      case 17: { if (sp < 2) trap('stack underflow'); const b = S[--sp]; S[sp - 1] = (S[sp - 1] >>> (b & 31)) | 0; break; }
      case 18: { if (sp < 1) trap('stack underflow'); const a = S[sp - 1]; if (a < 0 || a >= memSize) trap('LD8 OOB'); S[sp - 1] = MEM[a]; break; }
      case 19: { if (sp < 2) trap('stack underflow'); const v = S[--sp], a = S[--sp]; if (a < 0 || a >= memSize) trap('ST8 OOB'); MEM[a] = v & 255; break; }
      case 20: { if (sp < 1) trap('stack underflow'); const a = S[sp - 1]; if (a < 0 || a > memSize - 4) trap('LD32 OOB'); S[sp - 1] = (MEM[a] | (MEM[a+1] << 8) | (MEM[a+2] << 16) | (MEM[a+3] << 24)) | 0; break; }
      case 21: { if (sp < 2) trap('stack underflow'); const v = S[--sp], a = S[--sp]; if (a < 0 || a > memSize - 4) trap('ST32 OOB'); MEM[a] = v & 255; MEM[a+1] = (v >>> 8) & 255; MEM[a+2] = (v >>> 16) & 255; MEM[a+3] = (v >>> 24) & 255; break; }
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
        if (sys === 0) { if (sp >= STACK_MAX) trap('stack overflow'); S[sp++] = inPos < inBytes.length ? inBytes[inPos++] : -1; }
        else if (sys === 1) { if (sp < 1) trap('stack underflow'); outBytes.push(S[sp - 1] & 255); S[sp - 1] = 0; }
        else if (sys === 2) { if (sp < 1) trap('stack underflow'); errBytes.push(S[sp - 1] & 255); S[sp - 1] = 0; }
        else if (sys === 3) {
          if (sp < 4) trap('stack underflow');
          const mx = S[--sp], dst = S[--sp], pn = S[--sp], pp = S[sp - 1];
          const p = readPath(pp, pn);
          if (p === null || dst < 0 || mx < 0 || dst > memSize - mx || !(p in vfs)) S[sp - 1] = -1;
          else { const n = Math.min(vfs[p].length, mx); MEM.set(vfs[p].subarray(0, n), dst); S[sp - 1] = n; }
        } else if (sys === 4) {
          if (sp < 4) trap('stack underflow');
          const sn = S[--sp], src = S[--sp], pn = S[--sp], pp = S[sp - 1];
          const p = readPath(pp, pn);
          if (p === null || src < 0 || sn < 0 || src > memSize - sn) S[sp - 1] = -1;
          else { vfs[p] = new Uint8Array(MEM.subarray(src, src + sn)); S[sp - 1] = sn; }
        } else if (sys === 5) {
          if (sp < 3) trap('stack underflow');
          const mx = S[--sp], dst = S[--sp], idx = S[sp - 1];
          if (idx < 0 || idx >= args.length || dst < 0 || mx < 0 || dst > memSize - mx) S[sp - 1] = -1;
          else { const b = enc.encode(args[idx]); const n = Math.min(b.length, mx); MEM.set(b.subarray(0, n), dst); S[sp - 1] = n; }
        } else if (sys === 6) { if (sp >= STACK_MAX) trap('stack overflow'); S[sp++] = memSize; }
        else if (sys === 7) {
          if (sp < 1) trap('stack underflow');
          const dp = S[sp - 1];
          if (dp === 0) S[sp - 1] = memSize;
          else if (dp < 0 || dp > Math.floor((MEM_MAX - memSize) / PAGE_SIZE)) S[sp - 1] = -1;
          else {
            const newSize = memSize + dp * PAGE_SIZE;
            try { const next = new Uint8Array(newSize); next.set(MEM); MEM = next; memSize = newSize; S[sp - 1] = memSize; }
            catch (_) { S[sp - 1] = -1; }
          }
        } else if (sys === 8) {
          if (sp < 5) trap('stack underflow');
          const respMax = S[--sp], respP = S[--sp], reqN = S[--sp], reqP = S[--sp], hop = S[sp - 1];
          if (typeof hostOp !== 'function' || reqP < 0 || reqN < 0 || reqP > memSize - reqN ||
              respP < 0 || respMax < 0 || respP > memSize - respMax) {
            S[sp - 1] = -1;
          } else {
            const r = hostOp(hop, MEM, reqP, reqN, respP, respMax, vfs);
            S[sp - 1] = (typeof r === 'number' && r >= 0 && r <= respMax) ? (r | 0) : -1;
          }
        } else trap(`unknown sys ${sys}`);
        break;
      }
      default: trap(`illegal opcode ${op}`);
    }
  }
}

export async function runWasmInMemory(wasmBytes, { args = [], stdin = '', files = {}, hostOp = null } = {}) {
  const enc = new TextEncoder(), dec = new TextDecoder();
  const inBytes = enc.encode(stdin);
  let inPos = 0, instRef = null;
  const outBytes = [], errBytes = [];
  const vfs = Object.create(null);
  for (const [k, v] of Object.entries(files)) vfs[k] = (v instanceof Uint8Array) ? new Uint8Array(v) : enc.encode(String(v));
  const getGuestMem = () => {
    const raw = new Uint8Array(instRef.exports.memory.buffer);
    const base = instRef.exports.mem_base ? instRef.exports.mem_base.value : 0;
    return raw.subarray(base);
  };
  const readPath = (mem, pp, pn) => {
    if (pp < 0 || pn <= 0 || pn >= 1024 || pp > mem.length - pn) return null;
    for (let i = 0; i < pn; i++) if (mem[pp + i] === 0) return null;
    return dec.decode(mem.subarray(pp, pp + pn));
  };
  const { instance } = await WebAssembly.instantiate(wasmBytes, {
    env: {
      getc: () => (inPos < inBytes.length ? inBytes[inPos++] : -1),
      putc: (b) => { outBytes.push(b & 255); return 0; },
      errc: (b) => { errBytes.push(b & 255); return 0; },
      read: (pp, pn, dst, mx) => {
        const mem = getGuestMem();
        const p = readPath(mem, pp, pn);
        if (p === null || dst < 0 || mx < 0 || dst > mem.length - mx || !(p in vfs)) return -1;
        const n = Math.min(vfs[p].length, mx); mem.set(vfs[p].subarray(0, n), dst); return n;
      },
      writ: (pp, pn, src, sn) => {
        const mem = getGuestMem();
        const p = readPath(mem, pp, pn);
        if (p === null || src < 0 || sn < 0 || src > mem.length - sn) return -1;
        vfs[p] = new Uint8Array(mem.subarray(src, src + sn)); return sn;
      },
      arg: (idx, dst, mx) => {
        const mem = getGuestMem();
        if (idx < 0 || idx >= args.length || dst < 0 || mx < 0 || dst > mem.length - mx) return -1;
        const b = enc.encode(args[idx]); const n = Math.min(b.length, mx); mem.set(b.subarray(0, n), dst); return n;
      },
      host: (hop, reqP, reqN, respP, respMax) => {
        const mem = getGuestMem();
        if (typeof hostOp !== 'function' || reqP < 0 || reqN < 0 || reqP > mem.length - reqN ||
            respP < 0 || respMax < 0 || respP > mem.length - respMax) return -1;
        const r = hostOp(hop, mem, reqP, reqN, respP, respMax, vfs);
        return (typeof r === 'number' && r >= 0 && r <= respMax) ? (r | 0) : -1;
      },
    },
  });
  instRef = instance;
  const rc = instance.exports.main();
  return { rc: rc < 0 ? 2 : (rc & 255), stdout: dec.decode(new Uint8Array(outBytes)), stderr: dec.decode(new Uint8Array(errBytes)), outBytes: new Uint8Array(outBytes), files: vfs };
}
