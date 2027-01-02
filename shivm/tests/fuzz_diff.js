#!/usr/bin/env node
// tests/fuzz_diff.js — 1,000-case differential fuzzer across C (ASan/UBSan), 3KB x86_64 ELF, JS, awk, and sh!
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const FDIR = path.join(ROOT, 'build', 'fuzz');
fs.mkdirSync(FDIR, { recursive: true });

// Deterministic xorshift32 PRNG
let seed = 0x51a7c0de;
function rnd() {
  seed ^= (seed << 13);
  seed ^= (seed >>> 17);
  seed ^= (seed << 5);
  return seed >>> 0;
}
function rint(n) { return rnd() % n; }

const EDGE_VALS = [
  0, 1, -1, 2, -2, 7, 31, 32, 33, 63, 255, 256, 65535, 65536,
  100000, -100000, 16777211, 16777212, 16777215, 16777216,
  2147483647, -2147483648, 0x12345678, -0x12345678
];

function genProgram(idx) {
  const words = [];
  const nOps = 8 + rint(28);
  // Pre-seed stack with 2..4 interesting values so most ops exercise real arithmetic/memory
  const initN = 2 + rint(3);
  for (let i = 0; i < initN; i++) {
    words.push(1, EDGE_VALS[rint(EDGE_VALS.length)]);
  }
  for (let i = 0; i < nOps; i++) {
    const kind = rint(100);
    if (kind < 24) {
      // PUSH edge or small address
      const v = (rint(3) === 0) ? rint(256) : EDGE_VALS[rint(EDGE_VALS.length)];
      words.push(1, v);
    } else if (kind < 68) {
      // Stack/arith/bit ops (2..17)
      words.push(2 + rint(16));
    } else if (kind < 80) {
      // Safe-ish memory LD8/ST8/LD32/ST32 on low addresses or occasional OOB
      const addr = (rint(6) === 0) ? EDGE_VALS[rint(EDGE_VALS.length)] : (rint(64) * 4);
      const mop = [18, 19, 20, 21][rint(4)];
      if (mop === 18 || mop === 20) {
        words.push(1, addr, mop);
      } else {
        words.push(1, addr, 1, EDGE_VALS[rint(EDGE_VALS.length)], mop);
      }
    } else if (kind < 88) {
      // TOR / FROMR pair or SYS 6 (MEM_SIZE) or PUTC of low ASCII
      const s = rint(3);
      if (s === 0) words.push(26, 27);
      else if (s === 1) words.push(1, 6, 29);
      else words.push(1, 65 + rint(26), 1, 1, 29, 3);
    } else if (kind < 95) {
      // Forward JZ (safe jump) or short backward jump (exercises --max-steps!)
      const tgt = (rint(3) === 0) ? 0 : Math.min(words.length + 4, words.length + 2 + rint(6));
      words.push(23, tgt);
    } else {
      // Intentional trap probe (bad op, div0, bad JMP)
      const t = rint(3);
      if (t === 0) words.push(1, 0, 9);
      else if (t === 1) words.push(22, -1);
      else words.push(30 + rint(5));
    }
  }
  // Emit final TOS as low byte if non-empty, then HALT 0
  words.push(1, 255, 13, 1, 1, 29, 3, 1, 0, 0);
  return `SHIV0 ${words.length}\n${words.join(' ')}\n`;
}

function runCarrier(cmd, args) {
  const r = spawnSync(cmd, args, { encoding: 'buffer', maxBuffer: 1024 * 1024 });
  return { rc: r.status, out: r.stdout || Buffer.alloc(0) };
}

const TOTAL = Number(process.argv[2] || 1000);
const SH_LIMIT = Number(process.argv[3] || 100);
const tmpSvm = path.join(FDIR, 'case.svm');

let okHalts = 0, traps = 0, divergences = 0;
const t0 = Date.now();

for (let i = 0; i < TOTAL; i++) {
  const src = genProgram(i);
  fs.writeFileSync(tmpSvm, src);

  const opts = ['--no-fs', '--max-steps', '150', '--', tmpSvm];
  const rAsan = runCarrier(path.join(ROOT, 'build/shivm-asan'), opts);
  const rElf  = runCarrier(path.join(ROOT, 'build/shivm-native'), opts);
  const rJs   = runCarrier('node', [path.join(ROOT, 'core/shivm.js'), ...opts]);
  const rAwk  = runCarrier('awk', ['-f', path.join(ROOT, 'carriers/shivm.awk'), '--', ...opts]);

  const results = [['asan', rAsan], ['elf', rElf], ['js', rJs], ['awk', rAwk]];
  if (i < SH_LIMIT) {
    results.push(['sh', runCarrier('dash', [path.join(ROOT, 'core/shivm.sh'), ...opts])]);
  }

  if (rAsan.rc === 0) okHalts++; else traps++;

  for (let j = 1; j < results.length; j++) {
    const [name, r] = results[j];
    if (r.rc !== rAsan.rc || !r.out.equals(rAsan.out)) {
      divergences++;
      console.error(`DIVERGENCE on case ${i}: asan(rc=${rAsan.rc}, out=${rAsan.out.toString('hex')}) vs ${name}(rc=${r.rc}, out=${r.out.toString('hex')})`);
      console.error(src);
      if (divergences >= 5) process.exit(1);
    }
  }
}

const dt = Date.now() - t0;
console.log(`FUZZ DIFF COMPLETE: ${TOTAL} cases (${SH_LIMIT} incl. dash sh) in ${dt} ms — ok=${okHalts}, traps=${traps}, divergences=${divergences}`);
if (divergences > 0) process.exit(1);
