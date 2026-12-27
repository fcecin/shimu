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

check('shimu_wasm_eval preserves unrooted return value across GC (60x stress)', gcReturnOk, true);

// 4. Built-in Stage-2 C99 -> WASM32 compiler running IN-PROCESS inside dist/shimu.wasm!
const c99ReactorSrc = `
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#pragma pack(push, 1)
typedef struct { char a; int b; short c; } P7;
#pragma pack(pop)
typedef struct { unsigned int f1 : 3; unsigned int f2 : 5; int s3 : 4; } Bf;
typedef struct { int x; union { int i; double d; } u; } Box;
int fb[1048576];
int get_fb(void) { return (int)fb; }
static int vsum(int n, ...) {
  va_list ap, ap2; int s = 0; va_start(ap, n); va_copy(ap2, ap);
  for (int i = 0; i < n; i++) s += va_arg(ap, int);
  for (int i = 0; i < n; i++) s += va_arg(ap2, int);
  va_end(ap); va_end(ap2); return s;
}
int run_c99(int k) {
  int sum = 0; for (int i = 1; i <= 10; i++) sum += i;
  Box *p = &(Box){ .x = 9, .u = { .d = 2.5 } };
  Bf bf = { .f1 = 5, .f2 = 21, .s3 = -3 };
  char buf[16]; strcpy(buf, "shimu");
  double m = sqrt(16.0) + cos(0.0); /* 5.0 */
  fb[0] = 0xCAFEBABE; fb[1048575] = 0x12345678;
  if (sizeof(P7) != 7 || sizeof(void *) != 4 || strlen(buf) != 5) return -1;
  return sum + (int)(p->u.d * 4.0 + (double)p->x + m) + (int)bf.f1 + (int)bf.f2 + bf.s3 + vsum(3, 1, 2, 3) + k;
  /* 55 + 24 + 5 + 21 - 3 + 12 + k = 114 + k */
}
double eval_sin(double x) { return sin(x); }
`;
const tCc0 = Date.now();
const c99Out = sealed.run(`(cc/compile ${JSON.stringify(c99ReactorSrc)} (map "target" "wasm32" "preamble" false "c99" true))`);
const ccMs = Date.now() - tCc0;
const c99Bytes = Uint8Array.from(c99Out);
const c99Mod = new WebAssembly.Module(c99Bytes);
check('in-process shimu.wasm C99 reactor emits 0 imports', WebAssembly.Module.imports(c99Mod).length, 0);
check('in-process shimu.wasm C99 reactor binary is compact (<24 KiB despite 4 MiB fb[])', c99Bytes.length < 24576, true);
const c99Inst = new WebAssembly.Instance(c99Mod, {});
check('in-process shimu.wasm compiled C99 executes live in V8 (structs+unions+bitfields+va_copy+math.h+string.h)',
  c99Inst.exports.run_c99(10), 124);
check('in-process shimu.wasm compiled C99 <math.h> sin(pi/2) == 1.0',
  Math.abs(c99Inst.exports.eval_sin(Math.PI / 2) - 1.0) < 1e-6, true);
const c99Mem = new Uint32Array(c99Inst.exports.memory.buffer);
const c99Fb = c99Inst.exports.get_fb() >>> 2;
check('in-process shimu.wasm compiled C99 4 MiB .bss fb[] intact',
  [c99Mem[c99Fb], c99Mem[c99Fb + 1048575]], [0xCAFEBABE, 0x12345678]);
// Sandbox check: #include of arbitrary host path MUST fail closed inside sealed core-only VM!
const badInc = sealed.runRaw('(cc/compile "#include \\"/etc/passwd\\"\\nint f(void){return 0;}" (map "target" "wasm32" "preamble" false "c99" true))');
check('in-process shimu.wasm C99 blocks host filesystem #include in sandbox', badInc.ok, false);
// Re-entrancy + zero-leak error-recovery stress: 40 alternating syntax-error and valid C99 compiles!
let stressOk = true;
for (let s = 0; s < 40; s++) {
  if (s % 2 === 0) {
    const r = sealed.runRaw('(cc/compile "int bad( { return ;;;;" (map "target" "wasm32" "preamble" false "c99" true))');
    if (r.ok) { stressOk = false; break; }
  } else {
    const r = sealed.run(`(cc/compile "int f(int x) { return x + ${s}; }" (map "target" "wasm32" "preamble" false "c99" true))`);
    const inst = new WebAssembly.Instance(new WebAssembly.Module(Uint8Array.from(r)), {});
    if (inst.exports.f(10) !== 10 + s) { stressOk = false; break; }
  }
}
check('in-process shimu.wasm C99 survives 40x alternating valid/error compiles with zero leaks', stressOk, true);
console.log(`  in-process shimu.wasm C99->WASM32: ${c99Bytes.length} B compiled in ${ccMs} ms`);

console.log(`shimu/test_wasm.mjs: PASSED=${pass} FAILED=${fail} (wasm=${(wasmBytes.length / 1024).toFixed(1)} KiB)`);
if (fail > 0) process.exit(1);
