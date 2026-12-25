#!/usr/bin/env node
// Verification suite for Shimu Tier-1 WebAssembly runtime (dist/shimu.wasm + src/web/03_wasm_host.js)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '..', '..');
const wasmPath = process.argv[2] || path.join(ROOT, 'dist', 'shimu.wasm');
const ShimuWasm = require(path.join(ROOT, 'src', 'web', '03_wasm_host.js'));

let pass = 0, fail = 0;
function check(label, got, want) {
  const gs = JSON.stringify(got), ws = JSON.stringify(want);
  if (gs === ws) pass++;
  else { fail++; console.error(`FAIL [${label}]: got=${gs} want=${ws}`); }
}

const wasmBytes = fs.readFileSync(wasmPath);

// 1. Core, VFS, Crypto, JSON, Regex, and Zero-Copy GFX Present
let presented = null;
const vm = await ShimuWasm.createVM({
  wasmBytes,
  allow: ['core', 'fs-read', 'fs-write', 'fs-rich', 'gui', 'crypto-hash', 'regex'],
  vfs: new Map([
    ['/hello.txt', 'hello from wasm vfs'],
    ['/lib/math.shimu', '(defn square (x) (* x x))'],
  ]),
  onPresent(rgba, w, h) {
    presented = { w, h, p0: [rgba[0], rgba[1], rgba[2], rgba[3]] };
  },
});

check('sys/runtime == wasm32', vm.run('(sys/runtime)'), 'wasm32');
check('sys/os == wasm', vm.run('(sys/os)'), 'wasm');
check('sys/arch == wasm32', vm.run('(sys/arch)'), 'wasm32');
check('arithmetic & closures', vm.run('(let ((f (fn (x) (+ x 40)))) (f 2))'), 42);
check('hash/sha256 parity', vm.run('(hash/sha256 "abc")'),
  'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
check('re/match? works in wasm32', vm.run('(re/match? "^spell-[0-9]+$" "spell-42")'), true);
check('vfs fs/exists?', vm.run('(list (fs/exists? "/hello.txt") (fs/exists? "/nope") (fs/dir? "/lib") (fs/file? "/lib/math.shimu"))'),
  [true, false, true, true]);
check('vfs fs/read', vm.run('(fs/read "/hello.txt")'), 'hello from wasm vfs');
check('vfs load', vm.run('(load "/lib/math.shimu") (square 9)'), 81);
check('vfs fs/write + fs/list', vm.run('(fs/write "/lib/b.txt" "ok") (fs/list "/lib")'), ['b.txt', 'math.shimu']);
check('vfs fs/write-bytes + fs/read-bytes', vm.run('(fs/write-bytes "/bin" (list 1 2 255)) (fs/read-bytes "/bin")'), [1, 2, 255]);
check('gfx/backends browser=true', vm.run('(get (gfx/backends) "browser")'), true);
vm.run(`
  (def W (gfx/open 16 8 (map "backend" "browser")))
  (def FB (gfx/fb 16 8 "#112233"))
  (gfx/present W FB)
`);
check('zero-copy RGBA present pixel matches #112233FF', presented, { w: 16, h: 8, p0: [0x11, 0x22, 0x33, 0xff] });

// 2. Host-mounted device ports via universal (host/call port cmd [arg])
let roomLog = [];
vm.mountPort('room', (cmd, arg) => {
  if (cmd === 'send') { roomLog.push(arg); return { sent: true, count: roomLog.length }; }
  throw new Error('unknown room cmd: ' + cmd);
});
check('host/call dispatches to mounted JS port and returns parsed JSON map',
  vm.run('(host/call "room" "send" (map "msg" "hello-ces" "n" 7))'),
  { sent: true, count: 1 });
check('host/call delivered exact payload to host motherboard', roomLog, [{ msg: 'hello-ces', n: 7 }]);
check('host/call fails closed on unmounted port', vm.runRaw('(host/call "udp" "open" nil)').ok, false);
vm.unmountPort('room');
check('unmountPort immediately revokes host/call access', vm.runRaw('(host/call "room" "send" "x")').ok, false);

// 3. Sealed sandbox rejects unallowed capabilities
const sealed = await ShimuWasm.createVM({ wasmBytes, allow: ['core'] });
const blocked = sealed.runRaw('(fs/read "/hello.txt")');
check('sealed VM blocks fs-read', blocked.ok, false);
const blockedExec = sealed.runRaw('(sh/exec "echo hi")');
check('sealed VM blocks sh/exec', blockedExec.ok, false);
check('sealed VM with 0 mounted ports rejects host/call', sealed.runRaw('(host/call "ces" "get" "/c/x")').ok, false);

// Regression test: unrooted return value of shimu_wasm_eval must survive GC before val_to_json
vm.run(`
  (def _Q (list))
  (defn gc-drain! ()
    (let ((i 0) (junk (list)))
      (while (< i 400)
        (set! junk (push junk (list (+ 1000 i) (+ 2000 i))))
        (set! i (+ i 1))))
    (set! _Q (push _Q (list 880 30)))
    (let ((out _Q)) (set! _Q (list)) out))
`);
let gcReturnOk = true;
for (let k = 0; k < 60; k++) {
  const res = vm.run('(gc-drain!)');
  if (!Array.isArray(res) || res.length !== 1 || res[0][0] !== 880 || res[0][1] !== 30) {
    gcReturnOk = false;
    break;
  }
}
check('shimu_wasm_eval preserves unrooted return value across GC (60x stress)', gcReturnOk, true);

console.log(`shimu/test_wasm.mjs: PASSED=${pass} FAILED=${fail} (wasm=${(wasmBytes.length / 1024).toFixed(1)} KiB)`);
if (fail > 0) process.exit(1);
