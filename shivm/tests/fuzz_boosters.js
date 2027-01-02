#!/usr/bin/env node
// tests/fuzz_boosters.js — Differential fuzzer for the VIOLENT BOOSTERS!
// Fuzzes random valid & trapping .svm programs across:
//   core/shivm.c (ASan/UBSan) == boosters/aot_x86_64 (bare-metal ELF) == boosters/gen_wasm32 (V8 WASM32)!
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const FDIR = path.join(ROOT, 'build', 'fuzz_boost');
fs.mkdirSync(FDIR, { recursive: true });

let seed = 0x9e3779b9;
function rnd() {
  seed ^= (seed << 13);
  seed ^= (seed >>> 17);
  seed ^= (seed << 5);
  return seed >>> 0;
}
function rint(n) { return rnd() % n; }

const EDGE_VALS = [
  0, 1, -1, 2, -2, 7, 31, 32, 33, 255, 256, 65535, 65536,
  100000, -100000, 16777211, 16777212, 16777215, 16777216,
  2147483647, -2147483648, 0x12345678, -0x12345678
];

// Generate terminating (non-infinite-loop) random programs covering arithmetic, bitwise,
// shifts, LD8/ST8/LD32/ST32, forward JZ, TOR/FROMR, SYS 6, PUTC, AND intentional traps!
function genProgram() {
  const words = [];
  const insnStarts = [];
  const jzFixups = [];
  const initN = 2 + rint(4);
  for (let i = 0; i < initN; i++) { insnStarts.push(words.length); words.push(1, EDGE_VALS[rint(EDGE_VALS.length)]); }
  const nOps = 8 + rint(24);
  for (let i = 0; i < nOps; i++) {
    insnStarts.push(words.length);
    const k = rint(100);
    if (k < 25) {
      words.push(1, (rint(3) === 0) ? rint(256) : EDGE_VALS[rint(EDGE_VALS.length)]);
    } else if (k < 70) {
      words.push(2 + rint(16)); // DUP..SHR
    } else if (k < 82) {
      const addr = (rint(6) === 0) ? EDGE_VALS[rint(EDGE_VALS.length)] : (rint(64) * 4);
      const mop = [18, 19, 20, 21][rint(4)];
      if (mop === 18 || mop === 20) words.push(1, addr, mop);
      else words.push(1, addr, 1, EDGE_VALS[rint(EDGE_VALS.length)], mop);
    } else if (k < 90) {
      const s = rint(3);
      if (s === 0) words.push(26, 27);
      else if (s === 1) words.push(1, 6, 29);
      else words.push(1, 65 + rint(26), 1, 1, 29, 3);
    } else if (k < 96) {
      // Real forward JZ skipping 1..4 future instructions (guaranteed terminating, real branch divergence!)
      jzFixups.push({ slot: words.length + 1, afterIdx: insnStarts.length });
      words.push(23, 0);
    } else {
      const t = rint(3);
      if (t === 0) words.push(1, 0, 9); // div0 trap
      else if (t === 1) words.push(22, -1); // PC OOB trap
      else words.push(30 + rint(5)); // illegal op trap
    }
  }
  const epiloguePc = words.length;
  insnStarts.push(epiloguePc);
  for (const fx of jzFixups) {
    const skip = 1 + rint(4);
    const tgtIdx = Math.min(fx.afterIdx + skip, insnStarts.length - 1);
    words[fx.slot] = insnStarts[tgtIdx];
  }
  words.push(1, 255, 13, 1, 1, 29, 3, 1, 0, 0);
  return `SHIV0 ${words.length}\n${words.join(' ')}\n`;
}

function run(cmd, args) {
  const r = spawnSync(cmd, args, { encoding: 'buffer', maxBuffer: 1024 * 1024, timeout: 3000 });
  return { rc: r.status, out: r.stdout || Buffer.alloc(0) };
}

const TOTAL = Number(process.argv[2] || 200);
const svmFile = path.join(FDIR, 'case.svm');
const aotFile = path.join(FDIR, 'case_aot');
const wasmFile = path.join(FDIR, 'case.wasm');
const nativeVm = path.join(ROOT, 'build/shivm-native');
const asanVm = path.join(ROOT, 'build/shivm-asan');
const aotSvm = path.join(ROOT, 'build/aot_x86_64.svm');
const wasmSvm = path.join(ROOT, 'build/gen_wasm32.svm');
const wasmRunner = path.join(ROOT, 'carriers/shivm_wasm.js');

if (!fs.existsSync(asanVm)) {
  const b = spawnSync('cc', [
    '-std=c99', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-Wall', '-Wextra', '-Werror', path.join(ROOT, 'core/shivm.c'), '-o', asanVm
  ], { stdio: 'inherit' });
  if (b.status !== 0) { console.error('Failed to build shivm-asan'); process.exit(1); }
}

let ok = 0, traps = 0, div = 0;
const t0 = Date.now();

for (let i = 0; i < TOTAL; i++) {
  const src = genProgram();
  fs.writeFileSync(svmFile, src);

  const rAsan = run(asanVm, ['--no-fs', '--max-steps', '500', '--', svmFile]);
  // Compile with aot_x86_64 & gen_wasm32
  const cAot = run(nativeVm, [aotSvm, svmFile, aotFile]);
  if (cAot.rc !== 0) { console.error(`AOT compile failed on case ${i}`); process.exit(1); }
  fs.chmodSync(aotFile, 0o755);
  const rAot = run(aotFile, []);

  const cWasm = run(nativeVm, [wasmSvm, svmFile, wasmFile]);
  if (cWasm.rc !== 0) { console.error(`WASM compile failed on case ${i}`); process.exit(1); }
  const rWasm = run('node', [wasmRunner, wasmFile]);

  if (rAsan.rc === 0) ok++; else traps++;

  if (rAot.rc !== rAsan.rc || !rAot.out.equals(rAsan.out)) {
    div++;
    console.error(`AOT DIVERGENCE case ${i}: asan(rc=${rAsan.rc}, out=${rAsan.out.toString('hex')}) vs aot(rc=${rAot.rc}, out=${rAot.out.toString('hex')})`);
    console.error(src);
    if (div >= 5) process.exit(1);
  }
  if (rWasm.rc !== rAsan.rc || !rWasm.out.equals(rAsan.out)) {
    div++;
    console.error(`WASM DIVERGENCE case ${i}: asan(rc=${rAsan.rc}, out=${rAsan.out.toString('hex')}) vs wasm(rc=${rWasm.rc}, out=${rWasm.out.toString('hex')})`);
    console.error(src);
    if (div >= 5) process.exit(1);
  }
}

console.log(`BOOSTER FUZZ COMPLETE: ${TOTAL} cases in ${Date.now() - t0} ms — ok=${ok}, traps=${traps}, divergences=${div} (ASan == AOT_x86_64 == WASM32)`);
if (div > 0) process.exit(1);
