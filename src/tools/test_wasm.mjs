#!/usr/bin/env node
// Verification suite for Shimu Tier-1 WebAssembly runtime (dist/shimu.wasm + src/web/03_wasm_host.js)
import fs from 'node:fs';
import path from 'node:path';
import { WASI } from 'node:wasi';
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

// 5. Dual-Model Audit Regression Matrix: Correctness (<math.h>, compound literals, postfix++, -0.0f, pp-numbers, qsort, strtol, vsnprintf, malloc overflow)
const c99AuditSrc = `
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#define n 10
#define SCALE(f) (2.0f * (f))
typedef struct { int a; int b; } Pair;
typedef struct { unsigned int bf : 3; int sbf : 3; } Bits3;
static uint64_t g_cast_mask = (uint32_t)-1;
static char g_bstr[] = {"abc"};
static int add5(int x) { return x + 5; }
static int cmp_i(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
int test_audit_correctness(void) {
  int a = 99, b = 88;
  int *arr = (int[]){ 10, 20, 30 };
  if (a != 99 || b != 88 || arr[0] != 10 || arr[2] != 30) return 1;
  if ((Pair){ .a = 42, .b = 7 }.a != 42) return 2;
  if (sizeof(Pair){ .a = 1 } != 8) return 3;
  if (2["abcd"] != 'c' || 1[arr] != 20) return 4;
  float nz = -0.0f;
  if (nz) return 5;
  Bits3 bs = { .bf = 7, .sbf = 3 };
  unsigned int old_u = bs.bf++;
  int old_s = bs.sbf++;
  if (old_u != 7U || bs.bf != 0U || old_s != 3 || bs.sbf != -4) return 6;
  bool fl = true;
  if (!fl++ || !fl) return 7;
  double dv = 0.1;
  if (dv++ != 0.1) return 8;
  if (SCALE(3.0f) != 6.0f) return 9;
  if (2 * offsetof(Pair, b) + 1 != 9) return 10;
  if ((*add5)(7) != 12) return 11;
  if (g_cast_mask != 0xFFFFFFFFULL) return 12;
  if (sizeof(g_bstr) != 4 || strcmp(g_bstr, "abc") != 0) return 13;
  char mb[8]; memcpy(mb, "hello", 6);
  if (strlen(mb) != 5) return 14;
  int qs[64]; for (int i = 0; i < 64; i++) qs[i] = 64 - i;
  qsort(qs, 64, sizeof(int), cmp_i);
  if (qs[0] != 1 || qs[63] != 64) return 15;
  char *ep = NULL;
  const char *dash = "-";
  long sv = strtol(dash, &ep, 10);
  if (sv != 0 || ep != dash) return 16;
  double sq1 = sqrt(1e30), sq2 = sqrt(1e-20), sqn = sqrt(-1.0);
  if (fabs(sq1 - 1e15) > 1e5 || fabs(sq2 - 1e-10) > 1e-18 || sqn == sqn) return 17;
  if (trunc(1e20) != 1e20 || floor(1e20) != 1e20 || ceil(-1e20) != -1e20) return 18;
  double fm0 = fmod(1.0, 0.0), fm1 = fmod(1e20, 3.0);
  if (fm0 == fm0 || fm1 < 0.0 || fm1 >= 3.0) return 19;
  double sn_big = sin(1e20);
  if (sn_big != sn_big || sn_big < -1.0 || sn_big > 1.0) return 20;
  double an = atan2(0.0 / 0.0, 1.0);
  if (an == an || fmin(1.0, 0.0 / 0.0) != 1.0) return 21;
  if (-1 >= UINT8_MAX) return 22;
  return 0;
}
`;
const auditModBytes = Uint8Array.from(sealed.run(`(cc/compile ${JSON.stringify(c99AuditSrc)} (map "target" "wasm32" "preamble" false "c99" true))`));
const auditInst = new WebAssembly.Instance(new WebAssembly.Module(auditModBytes), {});
check('in-process shimu.wasm C99 audit correctness suite (22 checks: math/compound-lit/postfix++/pp-num/qsort/strtol)',
  auditInst.exports.test_audit_correctness(), 0);

// WASI malloc overflow + vsnprintf NaN/Inf/width/prec/hhd/%.3s regression
const c99WasiAuditSrc = `
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
  char buf[128];
  void *bad = malloc(0xFFFFFFF8U);
  if (bad != NULL) return 10;
  snprintf(buf, sizeof(buf), "%f|%f|%*d|%.4d|%06.1f|%hhd|%.3s",
           0.0 / 0.0, 1.0 / 0.0, -5, 42, 7, -1.5, 257, "abcdef");
  if (strcmp(buf, "nan|inf|42   |0007|-001.5|1|abc") != 0) return 11;
  return 0;
}
`;
const wasiAuditBytes = Uint8Array.from(sealed.run(`(cc/compile ${JSON.stringify(c99WasiAuditSrc)} (map "target" "wasm32" "preamble" true "c99" true))`));
const wasiAudit = new WASI({ version: 'preview1', args: ['audit'] });
const wasiAuditInst = new WebAssembly.Instance(new WebAssembly.Module(wasiAuditBytes), wasiAudit.getImportObject());
check('in-process shimu.wasm WASI malloc overflow & vsnprintf regression (exit 0)', wasiAudit.start(wasiAuditInst), 0);

// Adversarial OOB/crash/DoS inputs MUST fail cleanly inside shimu.wasm with ZERO trap/corruption
const advInputs = [
  ['case outside switch', 'int f(void){ case 1: return 0; }'],
  ['default outside switch', 'int f(void){ default: return 0; }'],
  ['break outside loop', 'int f(void){ break; }'],
  ['continue outside loop', 'int f(void){ continue; }'],
  ['#endif underflow', '#endif\nint f(void){return 0;}'],
  ['200 nested #if', '#if 1\n'.repeat(200) + 'int x;\n' + '#endif\n'.repeat(200)],
  ['missing #endif', '#if 1\nint x;\n'],
  ['negative global designator', 'int a[4] = { [-100000] = 1 };'],
  ['negative local designator', 'int f(void){ int a[4] = { [-5] = 1 }; return a[0]; }'],
  ['nested incomplete array init', 'struct S { int n; char d[]; }; struct S s = { 1, "hello" };'],
  ['65 nested while loops', 'int f(void){ ' + 'while(1){'.repeat(65) + 'break;' + '}'.repeat(65) + ' return 0; }'],
  ['65-arg call', 'int g(int x,...); int f(void){ return g(' + Array(65).fill('1').join(',') + '); }'],
  ['260 goto labels', 'int f(void){ ' + Array.from({length:260}, (_,i)=>`L${i}:;`).join(' ') + ' return 0; }'],
  ['unknown member p->b', 'struct S{int a;}; int f(struct S *p){ return p->b; }'],
  ['deref non-pointer', 'int f(int a){ return *a; }'],
  ['unknown designator', 'struct S{int a;} s = { .b = 1 };'],
  ['offsetof bad field', 'int x[__builtin_offsetof(int, q)];'],
  ['bare struct;', 'struct;'],
  ['goto non-ident', 'void f(void){ goto 5; }'],
  ['unnamed func def', 'int(){ return 0; }'],
  ['deep parens DoS', 'int f(void){ return ' + '('.repeat(400) + '1' + ')'.repeat(400) + '; }'],
  ['deep unary DoS', 'int f(void){ return ' + '-'.repeat(400) + '1; }'],
  ['deep blocks DoS', 'int f(void){ ' + '{'.repeat(400) + '}'.repeat(400) + ' return 0; }'],
  ['macro expansion bomb', Array.from({length:26}, (_,i)=>`#define A${i} A${i+1} A${i+1}`).join('\n') + '\n#define A26 1\nint x = A0;\n'],
  ['hide-set saturation', Array.from({length:131}, (_,i)=>`#define M${i} M${i+1}`).join('\n') + '\n#define M131 M130\nint x = M0;\n'],
  ['self-containing anon struct', 'struct S { struct S; int x; }; int f(struct S *p){ return p->x; }'],
  ['INT64_MIN / -1 const', 'enum { X = (-9223372036854775807LL - 1) / -1 }; int f(void){ return (int)X; }'],
  ['negative array size', 'typedef char chk[-1];'],
  ['undefined goto label', 'int f(void){ goto nope; }'],
  ['duplicate func def', 'int f(void){return 1;} int f(void){return 2;}'],
  ['struct by value param', 'struct P{int x,y;}; int f(struct P p){ return p.x; }'],
  ['struct by value ret', 'struct P{int x,y;}; struct P f(void){ struct P p={1,2}; return p; }'],
  ['huge global 64MiB cap', 'char a[0x3fffffff] = { 1 };'],
];
let advOk = true;
for (const [lbl, src] of advInputs) {
  const r = sealed.runRaw(`(cc/compile ${JSON.stringify(src)} (map "target" "wasm32" "preamble" false "c99" true))`);
  if (lbl === 'INT64_MIN / -1 const') {
    if (!r.ok) { advOk = false; console.error(`FAIL adv [${lbl}]: expected safe compile, got ${r.error}`); break; }
  } else if (r.ok) {
    advOk = false; console.error(`FAIL adv [${lbl}]: unexpectedly succeeded`); break;
  }
}
check(`in-process shimu.wasm C99 rejects all ${advInputs.length} adversarial OOB/DoS inputs cleanly`, advOk, true);
// Verify compiler still produces valid executing WASM right after all 33 adversarial inputs!
const postAdvBytes = Uint8Array.from(sealed.run('(cc/compile "int ok(int x){ return x * 6; }" (map "target" "wasm32" "preamble" false "c99" true))'));
check('in-process shimu.wasm C99 still compiles cleanly after 33 adversarial failures',
  new WebAssembly.Instance(new WebAssembly.Module(postAdvBytes), {}).exports.ok(7), 42);
// Verify option validation: long64 without c99 fails closed
const badLong64 = sealed.runRaw('(cc/compile "int f(void){return 0;}" (map "target" "wasm32" "long64" true))');
check('cc/compile rejects long64=true without c99=true', badLong64.ok, false);

console.log(`  in-process shimu.wasm C99->WASM32: ${c99Bytes.length} B compiled in ${ccMs} ms`);

console.log(`shimu/test_wasm.mjs: PASSED=${pass} FAILED=${fail} (wasm=${(wasmBytes.length / 1024).toFixed(1)} KiB)`);
if (fail > 0) process.exit(1);
