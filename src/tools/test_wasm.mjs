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
{ // The files are behind the WASI calls of the host, thus each `fs/*` function is the usual C code
  const fsv = await ShimuWasm.createVM({ wasmBytes, allow: ['core', 'fs-read', 'fs-write', 'fs-rich'], vfs: { a: 'alpha', 'd/x': new Uint8Array([0, 255]) }, maxFilesMB: 1 });
  check('fs copy, move, link and mode', fsv.run(`(list (fs/copy "a" "b") (fs/chmod "b" 384) (fs/copy "b" "c") (get (fs/stat "c") "mode") (fs/mv "b" "d") (fs/list "d") (fs/read "d/b")
    (fs/symlink "d/b" "ln") (fs/read "ln") (fs/realpath "ln") (fs/readlink "ln") (fs/write-atomic "a" "new" "0755") (get (fs/stat "a") "mode") (fs/read "/a") (fs/append "a" "+") (fs/read "a"))`),
  [true, true, true, 384, true, ['b', 'x'], 'alpha', true, 'alpha', '/d/b', 'd/b', true, 493, 'new', true, 'new+']);
  check('fs folders, walk, glob and rm', fsv.run(`(list (fs/mkdir "m/n") (fs/write "m/n/f.txt" "1") (fs/walk "m") (fs/glob "*.txt") (fs/write "new/dir/f" "1") (fs/list "new") (fs/rm "m") (fs/exists? "m") (fs/exists? "a/") (fs/exists? "")
    (fs/exists? (fs/mktemp "t")) (fs/with-lock "l" (fn () (fs/dir? "l"))) (fs/exists? "l") (fs/read-bytes "d/x"))`),
  [true, true, ['m/n', 'm/n/f.txt'], ['m/n/f.txt'], true, ['dir'], true, false, false, false, true, true, false, [0, 255]]);
  check('fs errors', fsv.run(`(let ((t (fn (f) (try (f) (catch e e))))) (list (t (fn () (fs/write "d" "x"))) (t (fn () (fs/write "a/b" "x"))) (t (fn () (fs/rm "/"))) (t (fn () (fs/mv "d" "d/y"))) (t (fn () (fs/realpath "none"))) (t (fn () (fs/chmod "none" 0)))))`),
  ["fs/write: cannot write 'd'", "fs/write: cannot write 'a/b'", "fs/rm: cannot remove '/' (the root, '.' or '..')", "fs/mv: failed 'd' -> 'd/y'", "fs/realpath: cannot resolve 'none'", "fs/chmod: failed on 'none'"]);
  check('fs/rm of a folder with many files', fsv.run(`(do (for (i (range 0 1000)) (fs/write (str "many/a-rather-long-name-" i) "x")) (list (len (fs/list "many")) (fs/rm "many") (fs/exists? "many")))`), [1000, true, false]);
  check('the files have a limit', fsv.run('(let ((r (try (do (for (i (range 0 40)) (fs/write (str "big" i) (str/repeat "x" 100000))) "no limit") (catch e e)))) (list (str/starts-with? r "fs/write") (fs/rm "big1") (fs/write "small" "ok") (fs/read "small")))'), [true, true, true, 'ok']);
  let hostErr = ''; try { fsv.vfsSet('/huge', new Uint8Array(3 << 20)); } catch (e) { hostErr = e.message; }
  check('vfsSet gives the limit', /maxFilesMB/.test(hostErr), true);
  fsv.vfsRm('/small'); check('vfsRm', fsv.run('(fs/exists? "small")'), false);
}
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

// Helpers for the checks below. exportsOf() instantiates with no imports, so a reactor that
// needs an import fails there.
const cc99 = (src, preamble = false, long64 = false) =>
  `(cc/compile ${JSON.stringify(src)} (map "target" "wasm32" "preamble" ${preamble} "c99" true "long64" ${long64}))`;
const moduleOf = (src, preamble, long64) => new WebAssembly.Module(Uint8Array.from(sealed.run(cc99(src, preamble, long64))));
const exportsOf = (src, long64) => new WebAssembly.Instance(moduleOf(src, false, long64), {}).exports;
function runWasi(src) {
  const wasi = new WASI({ version: 'preview1', args: ['prog'] });
  return wasi.start(new WebAssembly.Instance(moduleOf(src, true), wasi.getImportObject()));
}
// Compare the result of `fn` with `want`. An exception is a failure of this check only.
function attempt(label, fn, want) {
  let got;
  try { got = fn(); } catch (e) { got = `exception: ${e.message}`; }
  check(label, got, want);
}

// Adversarial OOB/crash/DoS inputs MUST fail cleanly inside shimu.wasm with ZERO trap/corruption.
// The optional third element is the text (or pattern) that the error must contain.
const seq = (n, f) => Array.from({ length: n }, (_, i) => f(i));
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
  ['negative array size', 'typedef char chk[-1];'],
  ['undefined goto label', 'int f(void){ goto nope; }'],
  ['duplicate func def', 'int f(void){return 1;} int f(void){return 2;}'],
  ['struct by value param', 'struct P{int x,y;}; int f(struct P p){ return p.x; }'],
  ['struct by value ret', 'struct P{int x,y;}; struct P f(void){ struct P p={1,2}; return p; }'],
  ['huge global 64MiB cap', 'char a[0x3fffffff] = { 1 };'],

  // The compiler reads, writes or recurses out of bounds if it continues after one of these errors
  ['big frame + large func', 'int f(void){ char a[400000]; a[0] = 1; ' + 'a[1] = a[0]; '.repeat(3000) + 'return a[1]; }',
    'function stack frame exceeds 256 KiB'],
  ['struct defined inside itself', 'struct S{struct S{int x;};};', 'redefinition of struct/union: S'],
  ['struct defined twice', 'struct T{int x;}; struct T{int y;};', 'redefinition of struct/union: T'],
  // Each `d=a?a:2.5;` gives 13 operations, so one of the 13 offsets puts the limit on each of them
  ...seq(13, (k) => [`operation limit inside ?: (offset ${k})`,
    'int f(int a){ double d; ' + '0;'.repeat(k) + 'd=a?a:2.5;'.repeat(21000) + 'return (int)d; }',
    'function IR size limit exceeded']),
  ['1200 params after an error', 'struct P{int x;}; int f(struct P p, ' + seq(1200, (i) => `int p${i}`).join(', ') + '){ return p0; }',
    'passing structs/unions by value is not supported'],
  ['5000 array dimensions', 'int a' + '[1]'.repeat(5000) + ';', 'array declarator nesting too deep'],
  // The token table can also use up the 64 MiB of the VM first
  ['170000 array dimensions', 'int a' + '[1]'.repeat(170000) + ';', /array declarator nesting too deep|memory/],
  ['1000 nested ?: in an enumerator', 'enum{A=' + '1?'.repeat(1000) + '1' + ':1'.repeat(1000) + '};',
    'constant expression nesting too deep'],
  ['2^40 anonymous member lookups', 'union U0{int x;}; ' + seq(40, (i) => `union U${i + 1}{union U${i}; union U${i};};`).join(' ')
    + ' int f(union U40 *p){ return p->nope; }', 'struct nesting/lookup limit exceeded'],
  ['open macro call', '#define F(x) x\nint f(void){ return F(1; }\n', 'unterminated macro invocation: F'],
  ['5000 open macro calls', '#define F(x) x\n' + 'F(\n'.repeat(5000), 'unterminated macro invocation: F'],
  ['70 macro parameters', `#define M(${seq(70, (i) => `p${i}`).join(',')}) 0\n`, 'too many macro parameters (max 64)'],
  ['struct above 256 MiB', 'struct S{char a[268435456]; char b;};', 'struct/union is larger than 256 MiB'],
  ['1 GiB frame', 'int f(void){ char a[0x3fffffff]; a[0] = 1; return a[0]; }', 'function stack frame is too large'],

  // Invalid C that must not give a module with wrong code
  ['lone CR inside a directive name', '#inc\rlude <stddef.h>\nint f(void){ return 0; }', 'expected type specifier'],
  ['scalar assigned to a struct', 'struct P{int x;}; int f(void){ struct P s; s = 0; return s.x; }', 'incompatible types in struct/union copy'],
  ['call that returns a struct', 'struct P{int x;}; struct P g(void); int f(void){ return g().x; }',
    'calling a function that returns struct/union by value is not supported'],
  ['address of a bitfield', 'struct B{int b:3;} s; int f(void){ return *(&s.b); }', 'cannot take the address of a bitfield'],
  ['array assignment', 'int f(void){ int a[2], b[2]; a = b; return 0; }', 'cannot assign to an array or a function'],
  ['double % int', 'int f(void){ return (int)(1.5 % 2); }', 'the operator needs integer operands'],
  ['pointer * int', 'int *f(int *p){ return p * 2; }', 'invalid operands to a binary operator'],
  ['step of a pointer to an incomplete struct', 'struct S; struct S *f(struct S *p){ return p + 1; }',
    'arithmetic on a pointer to an incomplete type'],
  ['static step over an incomplete struct', 'struct S; extern struct S x; struct S *p = &x + 1;',
    'arithmetic on a pointer to an incomplete type'],
  ['copy of an incomplete struct', 'struct S; void f(struct S *p, struct S *q){ *p = *q; }',
    'copy of an incomplete struct/union'],
  ['~double', 'int f(void){ return (int)(~1.5); }', 'invalid operand to a unary operator'],
  ['switch on a double', 'int f(void){ switch (1.5) { default: return 1; } }', 'switch needs an integer expression'],
  ['float bitfield', 'struct S{float f:3;};', 'bitfield needs an integer type'],
  ['sizeof an incomplete struct', 'struct S; int f(void){ return sizeof(struct S); }', 'sizeof needs a complete type'],
  ['variable of an incomplete struct', 'struct S s;', 'variable has an incomplete type: s'],
  ['const variable as initializer', 'static const int N = 5; int b = N;', 'static initializer is not a constant: N'],
  ['float initializer too large for int', 'int x = 1e300;', 'floating constant does not fit'],
  ['float initializer too large for uint64', 'static unsigned long long y = 2e19;', 'floating constant does not fit'],
  ['too many array initializers', 'int a[2] = {1, 2, 3};', 'too many initializers for the array'],
  ['too many struct initializers', 'struct P{int x,y;} p = {1, 2, 3};', 'too many initializers for the struct/union'],
  ['hidden enumerator as array size', 'enum{A=1}; int f(void){ int A = 5; int a[A]; return sizeof a; }',
    'non-constant identifier in constant expression: A'],
  ['enumerator above 63 bits', 'enum{A=18446744073709551615ULL};', 'enumerator value is too large: A'],
  ['variable named as a function', 'int f(void); int f = 3;', 'variable name is already a function: f'],
  ['function named as a variable', 'int f; int f(void){ return 1; }', 'function name is already a variable: f'],
  ['variable with two definitions', 'int x = 1; int x = 2;', 'duplicate variable definition: x'],
  ['#if 1/0', '#if 1/0\nint x;\n#endif\n', 'division by zero in #if'],
  ['defined without a name', '#if defined\nint x;\n#endif\n', '`defined` needs a macro name'],
  ['stray #', 'int f(void){ return 1 # 2; }', "stray '#' in the source"],
  ['printf in a reactor', '#include <stdio.h>\nint f(void){ return printf("x"); }', 'undefined symbol for wasm32: printf'],

  // Two declarations of one function do not agree, so an earlier call has wrong code
  ['call before a function that returns a double', 'int f(void){return (int)area(2.0);} double area(double r){return 3.0*r*r;}',
    'conflicting types for function: area'],
  ['call before a function with a double parameter', 'int f(void){ return half(3); } int half(double x){ return (int)(x / 2.0); }',
    'conflicting types for function: half'],
  ['call before a function with a 64-bit parameter', 'int f(void){ return low(3); } int low(long long x){ return (int)x; }',
    'conflicting types for function: low'],
  ['call before a function with a _Bool parameter', 'int f(void){ return flag(2); } int flag(_Bool b){ return b; }',
    'conflicting types for function: flag'],
  ['64-bit library function without its header', 'int f(void){ return (int)strtoll("1", 0, 10); }',
    'conflicting types for function: strtoll'],
  ['two result types', 'int g(int x); double g(int x){ return x; }', 'conflicting types for function: g'],
  ['two parameter types', 'int g(int x); int g(double x){ return (int)x; }', 'conflicting types for function: g'],
  ['two parameter counts', 'int g(int x); int g(int x, int y){ return x + y; }', 'conflicting types for function: g'],
  ['prototypes with and without `...`', 'int g(int x); int g(int x, ...);', 'conflicting types for function: g'],
  ['float parameter after an empty list', 'int g(); int g(float x){ return (int)x; }', 'conflicting types for function: g'],
  ['prototype in a block', 'double g(int x); int f(void){ int g(int x); return g(1); }', 'conflicting types for function: g'],

  // C that the compiler accepted with a wrong layout or a wrong array type
  ['packed struct', 'struct S{char a; int b;} __attribute__((packed));', 'unsupported __attribute__ layout modifier (use #pragma pack)'],
  ['aligned variable', 'int x __attribute__((unused, __aligned__(16)));', 'unsupported __attribute__ layout modifier (use #pragma pack)'],
  ['wide string literal', 'int f(void){ return L"wide"[0]; }', 'wide string literals are not supported'],
];
const advFailures = [];
for (const [lbl, src, want = ''] of advInputs) {
  let r, trapped = false;
  try { r = sealed.runRaw(cc99(src)); } catch (e) { trapped = true; r = { ok: false, error: `trap: ${e.message}` }; }
  const err = r.error || '';
  const textOk = want instanceof RegExp ? want.test(err) : err.includes(want);
  if (r.ok || trapped || !textOk) advFailures.push(`${lbl}: ${r.ok ? 'no error' : err}`);
}
check(`in-process shimu.wasm C99 rejects all ${advInputs.length} adversarial inputs with a clean error`, advFailures, []);
// Verify compiler still produces valid executing WASM right after all adversarial inputs!
attempt(`in-process shimu.wasm C99 still compiles after ${advInputs.length} adversarial failures`,
  () => exportsOf('int ok(int x){ return x * 6; }').ok(7), 42);
attempt('INT64_MIN / -1 in a constant expression wraps',
  () => exportsOf('enum { X = (-9223372036854775807LL - 1) / -1 }; int f(void){ return X < 0 && (int)X == 0; }').f(), 1);

// Verify option validation: long64 without c99 and an unknown key fail closed
const badLong64 = sealed.runRaw('(cc/compile "int f(void){return 0;}" (map "target" "wasm32" "long64" true))');
check('cc/compile rejects long64=true without c99=true', badLong64.ok, false);
const badKey = sealed.runRaw('(cc/compile "int f(void){return 0;}" (map "target" "wasm32" "C99" true))');
check('cc/compile rejects an unknown option key',
  [badKey.ok, (badKey.error || '').includes("cc/compile: unknown option 'C99'")], [false, true]);

// 6. C99 rules. This is the program of section 2c in base/cc/stage2/test_stage2.shimu as a reactor.
// Here the compiler itself runs with a 32-bit `long`. The result is the number of the first bad rule.
const c99RulesSrc = `
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#define T(n, c) do { if (!(c)) return n; } while (0)
#define STR(x) #x
#define TWO /* a comment
 on two lines */ 2
#define ADD1(x) ((x) + 1)
#define ALIAS ADD1
#define SUM1(a) (a)
#define SUM2(a, b) ((a) + (b))
#define PICK(a, b, name, ...) name
#define SUM(...) PICK(__VA_ARGS__, SUM2, SUM1, 0)(__VA_ARGS__)
#define ID(x) x
#define NONE
#define LATER(name) name NONE
#define GLUE a ## 1
#define VAR(pre, name) static int pre ## name
#define HAS_ID defined(ID)
#if !HAS_ID || defined NOT_A_MACRO
#error wrong value of a defined operator that is in a macro
#endif
VAR(, bare) = 35;
static int neg(int x) { return -x; }
#define neg(x) (x)
typedef struct { int x, y; } P;
typedef struct { P p; int z; } O;
typedef struct { struct { int x, y; }; int z; } AN;
typedef struct { int a : 3; int : 5; unsigned int b : 4; } BF;
typedef struct { _Bool f : 1, h : 1; unsigned int u : 5; int s : 4; } CB;
typedef int A[];
enum { OUTER = 3, HI = 1 << 31, S28 = ~0u >> 28, UCMP = (-1 > 0u), FC = (int)(float)640 };
static char c_div[UINT64_MAX / 10 == 1844674407370955161ULL ? 3 : 5];
static int arr[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
static const char *mid = (const char *)arr + 4;
static int *back = arr + 6 - 2 + 1;
static int m2[][2] = { 1, 2, 3, 4, 5 };
static P ps[] = { 1, 2, 3 };
static O o0 = { 0 };
static AN an = { .x = 1, 2, 3 };
static BF gb = { 3, 9 };
static int from_f = 2.5f;
static uint64_t big = 1e19;
static double signs[2] = { +1.5, -1.5 };
int late[];
int late_next;
int late[10];
#if -1 > 0u
#define PP_U 1
#else
#define PP_U 0
#endif
#if UINTPTR_MAX > 0xFFFFFFFFu
#define PP_LP64 1
#else
#define PP_LP64 0
#endif
static int sw_u(unsigned v) { switch (v) { case -1: return 1; case 5: return 2; default: return 0; } }
static int sw_i(int v) { switch (v) { case 0xFFFF0000: return 1; default: return 0; } }
static int scopes(void) {
  int K = 7;
  { enum { K = 1 }; if (K != 1) return 0; }
  { int OUTER = 5; if (OUTER != 5) return 0; }
  return K == 7 && OUTER == 3;
}
int rules(void) {
  union { double d; uint64_t u; } du;
  P q = { 7, 8 };
  P a[2] = { 1, 2 };
  O o = { 0 };
  O r = { q, 9 };
  A a1 = { 1, 2, 3 };
  A b1 = { 1 };
  BF b = { 3, 9 };
  CB c;
  _Bool t = 0;
  double d;
  int i;
  T(1, sw_u(0xFFFFFFFFu) == 1 && sw_u(5) == 2 && sw_u(4) == 0);
  T(2, sw_i(-65536) == 1 && sw_i(0) == 0);
  T(3, S28 == 15 && HI < 0 && HI == INT_MIN && UCMP == 1 && FC == 640);
  T(4, sizeof c_div == 3);
  T(5, from_f == 2 && big == 10000000000000000000ULL && signs[0] == 1.5 && signs[1] == -1.5);
  T(6, a[0].x == 1 && a[0].y == 2 && a[1].x == 0 && a[1].y == 0);
  T(7, o.p.x == 0 && o.p.y == 0 && o.z == 0 && o0.p.x == 0 && o0.z == 0);
  T(8, r.p.x == 7 && r.p.y == 8 && r.z == 9);
  T(9, sizeof a1 == 12 && sizeof b1 == 4 && a1[2] == 3 && b1[0] == 1);
  T(10, *(const int *)mid == 1 && *back == 5);
  T(11, sizeof m2 == 24 && m2[1][1] == 4 && m2[2][0] == 5 && m2[2][1] == 0);
  T(12, sizeof ps == 16 && ps[1].x == 3 && ps[1].y == 0);
  T(13, an.x == 1 && an.y == 2 && an.z == 3);
  T(14, b.a == 3 && b.b == 9 && gb.a == 3 && gb.b == 9);
  T(15, b.b - 10 < 0);
  T(16, '\\xff' == -1 && (unsigned char)'\\xff' == 255);
  T(17, PP_U == 1 && PP_LP64 == (sizeof(void *) == 8));
  T(18, scopes());
  t++; t++;
  T(19, t == 1);
  late_next = 99;
  for (i = 0; i < 10; i++) late[i] = i;
  T(20, late_next == 99 && late[9] == 9);
  du.d = 0.3; T(21, du.u == 0x3FD3333333333333ULL);
  du.d = 1.7976931348623157e308; T(22, du.u == 0x7FEFFFFFFFFFFFFFULL);
  du.d = 4.9406564584124654e-324; T(23, du.u == 1);
  i = 2; d = i ? i : 2.5;
  T(24, d == 2.0 && 2[arr] == 2);
  T(25, strtol("99999999999", NULL, 10) == LONG_MAX && strtol("-99999999999", NULL, 10) == LONG_MIN);
  T(26, strcmp("a", "b") < 0);
  memset(&c, 0, sizeof c);
  T(27, (c.f = 4) == 1 && (c.s = 9) == -7 && (c.u = 37) == 5 && ++c.u == 6 && c.f == 1 && c.h == 0);
  T(28, TWO == 2 && strcmp(STR(
    a  b), "a b") == 0);
  T(29, ALIAS(4) == 5 && SUM(7) == 7 && SUM(3, 4) == 7);
  i = LATER(neg)(5); /* calls the function. Inside T() a second scan would expand the macro. */
  T(30, neg(5) == 5 && i == -5);
  T(31, GLUE[2] == 3 && bare == 35);
  i = 10;
#define i (i + 1)
  T(32, ID(i) == 11);
#undef i
  i = (__LINE__
    - __LINE__);
  T(33, i == -1);
  i = ALIAS
    (6);
  T(34, i == 7);
  return 0;
}
`;
attempt('C99 rules, first bad rule (0 = none)', () => exportsOf(c99RulesSrc).rules(), 0);

const chainSrc = 'int chain(int x) { ' + seq(300, (i) => `if (x == ${i}) return ${i + 1};`).join(' else ') + ' return 0; } '
  + 'int stacked(int x) { switch (x) { ' + seq(300, (i) => `case ${i}:`).join(' ') + ' return 1; default: return 0; } }';
attempt('300 `else if` branches and 300 `case` labels are not nesting', () => {
  const ex = exportsOf(chainSrc);
  return [ex.chain(0), ex.chain(299), ex.chain(300), ex.stacked(0), ex.stacked(299), ex.stacked(300)];
}, [1, 300, 0, 1, 1, 0]);

attempt('a comment before `#`, CRLF and a lone CR', () => exportsOf(
  '/*c*/ #define X 40\r\n/* a\r\n b */ #define Y 2\r#define Z 1\r\nint sum(void) { return X + Y + Z; }\r\n').sum(), 43);

// Line 1 is an #include. Lines 2 to 4 are a macro with splices, lines 5 and 6 a directive with a
// comment, and lines 8 and 9 a macro call. Each one had a different effect on the line count.
attempt('an error message has the correct line', () => {
  const src = '#include <stddef.h>\n#define A(x, y) \\\n  ((x) + \\\n   (y))\n#define B /* two\n lines */ 2\n'
    + 'int f(void) {\n  return A(1,\n    B);\n}\nnope x;\n';
  const err = sealed.runRaw(cc99(src)).error || 'no error';
  return (err.match(/<input>:\d+: error: expected type specifier/) || [err])[0];
}, '<input>:11: error: expected type specifier');

attempt('an export converts its argument to the C type', () => {
  const ex = exportsOf('int u8(unsigned char v) { return *(int *)&v; } int s16(short v) { return *(int *)&v; } int b1(_Bool v) { return *(int *)&v; }');
  return [ex.u8(0x1ff), ex.s16(0x18000), ex.b1(2)];
}, [255, -32768, 1]);

// JavaScript uses a BigInt for an `i64`. check() cannot print a BigInt, so `is` compares it here
// and gives a text only if the two values are different.
const is = (got, want) => got === want || `${typeof got} ${got}`;
attempt('an export has an `i64` for each 64-bit integer', () => {
  const ex = exportsOf(`
unsigned long long fact(int n) { return n < 2 ? 1 : n * fact(n - 1); }
long long add64(long long a, long long b) { return a + b; }
long long mix(int a, long long b, float c, unsigned char d, double e) { return a + b + (int)c + d + (int)e; }
int high(unsigned long long v) { return (int)(v >> 32); }
long same(long v) { return v; }
`);
  return [is(ex.fact(13), 6227020800n), is(ex.add64(0x100000000n, 42n), 0x10000002an), is(ex.add64(-1n, -1n), -2n),
    is(ex.mix(1, 0x200000000n, 2.5, 0x1ff, 3.75), 0x200000105n), is(ex.high(0x700000001n), 7), is(ex.same(-5), -5)];
}, Array(6).fill(true));

attempt('"long64" gives a 64-bit `long` and 32-bit pointers', () => {
  const ex = exportsOf('long mul_l(long a, long b){ return a * b; } int sizes(void){ return sizeof(long) == 8 && sizeof(void*) == 4; }', true);
  return [is(ex.mul_l(3000000000n, 5n), 15000000000n), ex.sizes()];
}, [true, 1]);

// The JavaScript engine of the browser Studio has 64-bit integers of its own
attempt('wasm/call passes 64-bit integers', () => {
  const Shimu = require(path.join(ROOT, 'src', 'web', '01_engine.js'));
  const bytes = Uint8Array.from(sealed.run(cc99('long long add64(long long a, long long b){ return a + b; } int neg(int x){ return -x; }')));
  const js = Shimu.createVM({ vfs: new Map([['m.wasm', bytes]]) });
  return Shimu.valToJson(js.run('(def M (wasm/load (fs/read-bytes "m.wasm"))) (list (wasm/call M "add64" 4294967296 42) (wasm/call M "neg" 7))'));
}, '[4294967338,-7]');

// The program has no #include, so printf, free and exit are calls without a prototype
attempt('declarations that agree are legal', () => runWasi(`
extern void *malloc(unsigned long);
struct P;
int get_x(const struct P *p);
struct P { int x; };
int minus();
int total(int a[], int n);
int main(void) {
  struct P p = { 5 };
  int a[2] = { 1, 2 };
  int *q = malloc(sizeof(int));
  *q = product(4, 5);
  if (minus(3, 4) != -1 || *q != 20 || get_x(&p) != 5 || total(a, 2) != 3) return 1;
  free(q);
  exit(printf("") == 0 ? 0 : 2);
}
int minus(int a, int b) { return a - b; }
int product(int a, int b) { return a * b; }
int get_x(const struct P *p) { return p->x; }
int total(int *a, int n) { return n ? a[n - 1] + total(a, n - 1) : 0; }
`), 0);

// 7. Built-in runtime: the same pure C core serves a reactor and a WASI command
attempt('a program variable can have the name of a runtime function',
  () => exportsOf('int qsort; int free = 4; int get(void) { qsort = 5; return qsort + free; }').get(), 9);

attempt('a reactor uses malloc, realloc, snprintf and memset with zero imports', () => {
  const ex = exportsOf(`
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int text(void) {
  char *p = malloc(64), *q;
  if (!p) return 1;
  memset(p, 'x', 64);
  if (snprintf(p, 64, "%s-%d", "ab", 42) != 5) return 2;
  q = realloc(p, 4096);
  if (!q || strcmp(q, "ab-42") != 0) return 3;
  free(q);
  return 0;
}
int limit(void) {
  char *p = malloc(8388608);
  if (!p) return 1;
  p[8388607] = 7;
  if (malloc(33554432)) return 2;
  return p[8388607] == 7 ? 0 : 3;
}
`);
  return [ex.text(), ex.limit()];
}, [0, 0]);

attempt('snprintf prints the sign of a negative zero', () => exportsOf(`
#include <stdio.h>
#include <string.h>
int sign(void) {
  char b[32];
  snprintf(b, sizeof(b), "%f|%.1f|%.0f", -0.0, 0.0, -0.3);
  return strcmp(b, "-0.000000|0.0|-0");
}
`).sign(), 0);

attempt('the runtime takes memory from the malloc of the program', () => runWasi(`
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char pool[65536];
static unsigned int used;
static int frees;
void *malloc(size_t n) { void *p = pool + used; used += (n + 15u) & ~15u; return p; }
void free(void *p) { if (p) frees++; }
int main(void) {
  int *a = calloc(4, sizeof(int));
  char buf[8];
  if ((unsigned char *)a < pool || (unsigned char *)a >= pool + sizeof(pool)) return 2;
  if (a[0] || a[3]) return 3;
  free(a);
  snprintf(buf, sizeof(buf), "%d", frees);
  return strcmp(buf, "1") == 0 ? 0 : 4;
}
`), 0);

// 8. Doubles. The String() form shows each bit, and `num` also shows the sign of a zero.
const num = (x) => (Object.is(x, -0) ? '-0' : String(x));
const near = (got, want, tol) => num(Math.abs(got - want) <= tol ? want : got);
const literals = ['0.3', '0.7', '3.141592653589793', '1.7e308', '1e23', '9007199254740993.0', '123456789.12345678',
  '2.2250738585072011e-308', '4.9406564584124654e-324'];
attempt('decimal literals have the nearest double', () => {
  const ex = exportsOf(`double lit(int i) { static const double k[] = { ${literals.join(', ')} }; return k[i]; }`);
  return literals.map((_, i) => num(ex.lit(i)));
}, literals.map((t) => num(Number(t))));

const c99MathSrc = `
#include <math.h>
double m_fmod(double a, double b) { return fmod(a, b); }
double m_sin(double x) { return sin(x); }
double m_cos(double x) { return cos(x); }
double m_atan2(double y, double x) { return atan2(y, x); }
`;
const fmodArgs = [[1, 0.1], [1.7e308, 1], [5.5, -2], [-5.5, 2], [-6, 3], [1e20, 3], [5e-324, 1]];
attempt('fmod is exact', () => {
  const { m_fmod } = exportsOf(c99MathSrc);
  return fmodArgs.map(([a, b]) => num(m_fmod(a, b)));
}, fmodArgs.map(([a, b]) => num(a % b)));

const { PI } = Math;
attempt('sin, cos and atan2 at signed zeros, infinities and multiples of pi/2', () => {
  const { m_sin, m_cos, m_atan2 } = exportsOf(c99MathSrc);
  return [m_sin(-0), m_sin(PI), m_sin(PI / 2), m_cos(-0), m_cos(PI), m_cos(PI / 2),
    m_atan2(-0, -1), m_atan2(0, -1), m_atan2(-0, 1), m_atan2(Infinity, -Infinity)].map(num);
}, [-0, 1.2246467991473532e-16, 1, 1, -1, 6.123233995736766e-17,
  -PI, PI, -0, 2.356194490192345].map(num));

const angles = [0.5, 1, 2, 3, -4, 100, -1e6, 1e20];
attempt('sin, cos and atan2 agree with Math', () => {
  const { m_sin, m_cos, m_atan2 } = exportsOf(c99MathSrc);
  return angles.map((x) => {
    const tol = Math.abs(x) < 1e7 ? 1e-14 : 1e-9;
    return [near(m_sin(x), Math.sin(x), tol), near(m_cos(x), Math.cos(x), tol), near(m_atan2(x, 1.5), Math.atan2(x, 1.5), 1e-14)];
  });
}, angles.map((x) => [Math.sin(x), Math.cos(x), Math.atan2(x, 1.5)].map(num)));

// 9. Clear errors when the browser cannot do the work
{
  const err = (v, code) => { try { return v.run(code); } catch (e) { return e.message; } };
  const small = await ShimuWasm.createVM({ wasmBytes, allow: ['core'], maxMemoryMB: 32 });
  check('cc/recon tells that shimu.wasm has no host compilers', err(small, '(cc/recon)'),
    'cc/recon: not available in shimu.wasm (no host compilers, use cc/compile)');
  const full = 'shimu.wasm stopped: out of memory (limit: 32 MiB, option maxMemoryMB)';
  check('a program that uses all the memory gets a clear error', err(small, '(len (audio/seq "C4:60000"))'), full);
  check('a stopped VM does not run again', err(small, '(+ 1 2)'), full);
  const picture = '(let ((fb (gfx/fb 2 2))) (gfx/present (gfx/open 2 2 (map "title" "t")) fb))';
  const drawError = await ShimuWasm.createVM({ wasmBytes, allow: ['core', 'gui'], onPresent: () => { throw new Error('no canvas'); } });
  check('an error from `onPresent` stops the VM', err(drawError, picture), 'shimu.wasm stopped: no canvas');
  check('that VM does not run again', err(drawError, '(+ 1 2)'), 'shimu.wasm stopped: no canvas');
}

// 10. Random bytes come from the host
{
  const [a, b] = await Promise.all([1, 2].map(() => ShimuWasm.createVM({ wasmBytes, allow: ['core'] })));
  check('crypto/random-bytes gives the requested number of bytes', a.run('(len (crypto/random-bytes 1000))'), 1000);
  for (const code of ['(crypto/random-bytes 16)', '(uuid/v4)', '(crypto/ed25519-keypair)']) {
    check(`two VMs have different results for ${code}`, JSON.stringify(a.run(code)) === JSON.stringify(b.run(code)), false);
  }
  const real = Object.getOwnPropertyDescriptor(globalThis, 'crypto');
  Object.defineProperty(globalThis, 'crypto', { value: undefined, configurable: true });
  try {
    check('without a safe random source, crypto/random-bytes is an error', a.run('(try (crypto/random-bytes 4) (catch e e))'), 'crypto/random-bytes: CSPRNG unavailable');
  } finally { Object.defineProperty(globalThis, 'crypto', real); }
}

console.log(`  in-process shimu.wasm C99->WASM32: ${c99Bytes.length} B compiled in ${ccMs} ms`);

console.log(`shimu/test_wasm.mjs: PASSED=${pass} FAILED=${fail} (wasm=${(wasmBytes.length / 1024).toFixed(1)} KiB)`);
if (fail > 0) process.exit(1);
