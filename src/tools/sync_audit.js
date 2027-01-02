#!/usr/bin/env node
'use strict';

// ============================================================================
// src/tools/sync_audit.js - Automated Cross-Runtime & Documentation Sync Audit
//
// With shimu's shivm-powered architecture, Linux/macOS/Windows/Browser all run
// the single canonical C99 interpreter compiled to shimu.svm (plus optional
// Tier-0 native C99 binary shimu-native).
//
// This audit enforces 5 invariants:
//   1. Native C99 <-> shivm (sys/spec) 100% builtin & signature match
//   2. 0 undocumented option-map keys in src/c/*.c vs live (sys/spec)
//   3. Live Native C99 vs shivm (--shivm) differential value parity
//   4. Live Browser Studio (embedded shimu.svm + shivm_browser.js + shimu_host_js) parity
//   5. Version string consistency across all runtimes, sources, and docs/DOCS.md
// ============================================================================

const fs = require('fs');
const path = require('path');
const vm = require('vm');
const cp = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const SHIMU = path.join(ROOT, 'shimu');

let passed = 0;
let failed = 0;
const failures = [];

function check(name, ok, detail) {
  if (ok) {
    passed++;
  } else {
    failed++;
    failures.push(`${name}: ${detail}`);
    console.error(`FAIL: ${name}\n  ${detail}`);
  }
}

function runShimu(args) {
  return cp.execFileSync(SHIMU, args, { cwd: ROOT, encoding: 'utf8', maxBuffer: 16 * 1024 * 1024 });
}

// ----------------------------------------------------------------------------
// 1. Native C99 <-> shivm (sys/spec) 100% parity
// ----------------------------------------------------------------------------
const specC = JSON.parse(JSON.parse(runShimu(['-p', '(json/encode (sys/spec))'])));
const specSv = JSON.parse(JSON.parse(runShimu(['--shivm', '-p', '(json/encode (sys/spec))'])));
const fnC = specC.functions;
const fnSv = specSv.functions;
const cNames = Object.keys(fnC).sort();
const svNames = Object.keys(fnSv).sort();

const TIER0_NATIVE_ONLY = new Set(['http/serve']);
const cExpectedInSv = cNames.filter((n) => !TIER0_NATIVE_ONLY.has(n));
check(
  'Native C99 <-> shivm builtin set match',
  JSON.stringify(cExpectedInSv) === JSON.stringify(svNames),
  `C=${cNames.length}, shivm=${svNames.length} (missing: ${cExpectedInSv.filter((n) => !fnSv[n]).join(', ')})`
);

const sigDiffs = [];
for (const k of svNames) {
  if (fnC[k] !== fnSv[k]) sigDiffs.push(`${k}: C=${fnC[k]} vs shivm=${fnSv[k]}`);
}
check('Native C99 <-> shivm signature parity', sigDiffs.length === 0, sigDiffs.slice(0, 5).join('\n  '));

// ----------------------------------------------------------------------------
// 2. Option-map key doc completeness in src/c/*.c
// ----------------------------------------------------------------------------
const cDir = path.join(ROOT, 'src', 'c');
const undocOpts = [];
for (const file of fs.readdirSync(cDir).filter((f) => f.endsWith('.c')).sort()) {
  const full = path.join(cDir, file);
  const lines = fs.readFileSync(full, 'utf8').split(/\r?\n/);
  let curFn = null;
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i];
    const m1 = line.match(/\bFN\("([^"]+)"\)/);
    if (m1) curFn = m1[1];
    const m2 = line.match(/\bIS\("([^"]+)"\)/);
    if (m2 && !fnC[curFn]) curFn = m2[1];
    const re = /mget\(\s*(?:args\[\d+\]|opts|opt|spec|cfg)\s*,\s*"([a-zA-Z0-9_-]+)"/g;
    let km;
    while ((km = re.exec(line)) !== null) {
      const key = km[1];
      if (curFn && fnC[curFn] && !fnC[curFn].includes(key)) {
        undocOpts.push(`${curFn} key="${key}" (${file}:${i + 1})`);
      }
    }
  }
}
check('0 undocumented C option-map keys', undocOpts.length === 0, undocOpts.join(', '));

// ----------------------------------------------------------------------------
// 3. Live Native C99 vs shivm (--shivm) Differential Value Parity Suite
// ----------------------------------------------------------------------------
const DIFF_CASES = [
  ['core type/entries/nested', '(list (type 1) (type +) (type (fn (x) x)) (entries (map "a" 1 "b" 2)) (get-in (map "a" (map "b" 42)) (list "a" "b")) (get-in (map "a" 1) (list "x") 9) (assoc-in (map) (list "a" "b") 7) (update (map "n" 10) "n" (fn (x) (+ x 5))) (update-in (map "a" (map "n" 1)) (list "a" "n") (fn (x) (+ x 2))) (select-keys (map "a" 1 "b" 2 "c" 3) (list "a" "c")) (omit-keys (map "a" 1 "b" 2 "c" 3) (list "b")) (zip-map (list "x" "y") (list 10 20)) (assert-eq 42 42))'],
  ['gensym names', '(list (to-str (gensym)) (to-str (gensym "x")) (to-str (gensym "")) (try (gensym "a b") (catch e e)))'],
  ['rand SplitMix64 bit-exact', '(do (rand/seed 42) (list (rand/int 1000) (rand/int 1000) (rand/int -50 50) (rand/int 1000000)))'],
  ['audio/seq + wav-decode', '(let ((s (audio/seq "C4:10 R:5 E4:10" (map "wave" "square" "sample_rate" 8000 "amp" 400)))) (let ((d (audio/wav-decode (audio/wav-encode s 8000)))) (list (len s) (get d "sample_rate") (get d "channels") (get d "bits") (= (get d "samples") s))))'],
  ['list slicing & predicates', '(list (list/take-last (list 1 2 3 4) 2) (list/take-last (list 1 2) 0) (list/drop-last (list 1 2 3 4) 2) (list/split-at (list 1 2 3 4) 2) (list/all? (fn (x) (> x 0)) (list 1 2 3)) (list/any? (fn (x) (> x 2)) (list 1 2 3)) (list/find (fn (x) (> x 2)) (list 1 2 3 4)) (list/find-index (fn (x) (> x 2)) (list 1 2 3 4)) (list/index-of (list 10 20 30) 20) (list/count (fn (x) (= (% x 2) 0)) (list 1 2 3 4)))'],
  ['list transforms', '(list (list/compact (list 1 nil false 2 0)) (list/dedupe (list 1 1 2 2 2 1)) (list/reject (fn (x) (= (% x 2) 0)) (list 1 2 3 4)) (list/chunk (list 1 2 3 4 5) 2) (list/window (list 1 2 3 4) 2) (list/flatten-deep (list 1 (list 2 (list 3 4)) 5)) (list/partition (fn (x) (< x 3)) (list 1 2 3 4)) (list/zip-with + (list 1 2 3) (list 10 20 30)) (list/interleave (list 1 2) (list 10 20)) (list/interpose 0 (list 1 2 3)) (list/init (list 1 2 3)) (list/rotate (list 1 2 3 4) 1) (list/rotate (list 1 2 3 4) -1))'],
  ['list higher-order', '(list (list/scan + 0 (list 1 2 3)) (list/take-while (fn (x) (< x 3)) (list 1 2 3 1)) (list/drop-while (fn (x) (< x 3)) (list 1 2 3 1)) (list/span (fn (x) (< x 3)) (list 1 2 3 1)) (list/transpose (list (list 1 2) (list 3 4))) (list/product (list 2 3 4)) (list/product (list)) (list/sort-with (fn (a b) (- b a)) (list 3 1 2)) (list/min-by (fn (x) (- x)) (list 1 5 3)) (list/max-by (fn (x) (- x)) (list 1 5 3)) (list/distinct-by (fn (x) (% x 3)) (list 1 4 2 5 3)) (list/frequencies (list "a" "b" "a")) (list/group-by (fn (x) (% x 2)) (list 1 2 3 4)) (list/index-by (fn (m) (get m "id")) (list (map "id" "x" "v" 1) (map "id" "y" "v" 2))))'],
  ['str pad & core', '(list (str/pad-left "7" 4 "0") (str/pad-right "7" 4 ".") (str/pad-center "ab" 5 ".") (str/reverse "abcd") (str/truncate "abcdef" 4) (str/blank? " \t\n") (str/blank? "a") (str/trim-left "  hi ") (str/trim-right " hi  ") (str/capitalize "hELLO") (str/title "hello world-foo") (str/lines "a\nb\n") (str/count "banana" "an") (str/compare "abc" "abd") (str/byte-at "ABC" 1) (str/last-index-of "ababa" "ba") (str/replace-first "a-b-b" "b" "X"))'],
  ['str split/affix/case', '(list (str/split-once "a:b:c" ":") (str/rsplit-once "a:b:c" ":") (str/strip-prefix "pre_x" "pre_") (str/strip-suffix "x.txt" ".txt") (str/ensure-prefix "x" "/") (str/ensure-suffix "x" "/") (str/common-prefix (list "foobar" "foobaz" "foo")) (str/common-suffix (list "a.test.js" "b.test.js")) (str/camel-case "hello_world-HTTPServer") (str/pascal-case "hello_world") (str/snake-case "helloWorldHTTP") (str/kebab-case "helloWorld") (str/slugify "Hello, World! 2026"))'],
  ['str text/escape/shlex', `(list (str/indent "a\\nb" "> ") (str/dedent "  a\\n    b\\n  c") (str/wrap "one two three four" 8) (str/template "hi {{name}}" (map "name" "shimu")) (str/html-escape "<b>\\"&'</b>") (str/html-unescape "&lt;b&gt;&amp;&#65;&#x42;") (str/escape-regex "a.b+c?") (str/distance "kitten" "sitting") (str/shell-quote "a'b") (str/shell-split "echo \\"hi there\\" foo"))`],
  ['map & set', '(list (map/compact (map "a" 1 "b" nil)) (map/deep-merge (map "a" (map "x" 1 "y" 2)) (map "a" (map "y" 9 "z" 3))) (map/diff (map "a" 1 "b" 2) (map "b" 3 "c" 4)) (map/filter (fn (k v) (> v 1)) (map "a" 1 "b" 2)) (map/from-entries (list (list "k" 1))) (map/invert (map "a" "1")) (map/map-keys str/upper (map "a" 1)) (map/map-vals (fn (v) (* v 2)) (map "a" 3)) (map/rename-keys (map "a" 1 "b" 2) (map "a" "A")) (set/union (list 1 2) (list 2 3)) (set/intersect (list 1 2 3) (list 2 3 4)) (set/diff (list 1 2 3) (list 2)) (set/sym-diff (list 1 2) (list 2 3)) (set/subset? (list 1 2) (list 1 2 3)) (set/disjoint? (list 1 2) (list 3 4)))'],
  ['math, int & bit', '(list (math/clamp 15 0 10) (math/sign -5) (math/sign 0) (math/gcd 48 18) (math/lcm 4 6) (math/isqrt 82) (math/log2 32) (math/divmod -7 3) (math/factorial 6) (math/comb 6 2) (math/perm 6 2) (math/stats (list 1 2 3 4)) (int/format 255 16) (bit/ushr -1 60) (bit/popcount 255) (bit/clz 1) (bit/ctz 8))'],
  ['path, glob, json, utf8, bytes', '(list (path/join "a" "b" "../c") (path/dirname "/a/b/c.txt") (path/basename "/a/b/c.txt") (path/ext "/a/b/c.txt") (path/stem "/a/b/c.txt") (path/norm "/a/./b/../c") (path/rel "/a/b" "/a/c/d") (glob/match? "*.shimu" "app.shimu") (glob/filter "a*" (list "ab" "cd" "ac")) (json/valid? "{\\"a\\":1}") (json/valid? "{bad") (json/ptr (map "a" (list 10 20)) "/a/1") (json/merge-patch (map "a" 1 "b" 2) (map "b" nil "c" 3)) (utf8/len "café") (utf8/codepoints "Aé") (utf8/from-codepoints (list 65 233)) (utf8/slice "café" 1 3) (utf8/valid? "café") (bytes/xor (list 1 2 3) (list 255)) (bytes/index-of (list 10 20 30 40) (list 20 30)) (bytes/starts-with? (list 1 2 3) (list 1 2)) (bytes/ends-with? (list 1 2 3) (list 2 3)) (bytes/pack-be 258 2) (bytes/unpack-be (list 1 2)) (bytes/pack-le 258 2) (bytes/unpack-le (list 2 1)))'],
  ['uuid & sys/version', '(list (uuid/valid? (uuid/v4)) (uuid/valid? "not-a-uuid") (sys/version))'],
  ['edge cases: rand/audio/pad/list/bytes', `(list (do (rand/seed 0) (rand/int 100)) (do (rand/seed -1) (rand/int -10 10)) (len (audio/seq "C4:5\\r\\nR:5\\tE4:5" (map "sample_rate" 8000))) (len (audio/seq "C4 E4" (map "tempo" 120 "sample_rate" 8000))) (len (audio/seq "C4 E4" (map "tempo" 120 "duration_ms" 10 "sample_rate" 8000))) (len (audio/seq "" (map "sample_rate" 8000))) (str/pad-left "7" 6 "ab") (str/pad-right "7" 6 "ab") (str/pad-center "x" 6 "ab") (str/pad-left "hello" 2 "0") (str/pad-left "é" 4 "0") (str/pad-right "é" 4 ".") (str/pad-center "é" 5 ".") (str/truncate "abcdef" 2) (list/take-last (list 1 2) 10) (list/take-last (list 1 2) -3) (list/drop-last (list 1 2) 10) (list/drop-last (list 1 2) -3) (bytes/unpack-be (list 255 255 255 255 255 255 255 255)) (bytes/unpack-le (list 255 255 255 255 255 255 255 255)) (bytes/unpack-be (list 255 255)) (try (str/pad-left "a" 100000000 "x") (catch e (str/contains? e "exceeds limit"))))`],
  ['edge cases: path/glob/case/html/gfx', `(list (path/dirname "/") (path/dirname "a") (path/basename "/") (path/basename "a/") (path/ext ".bashrc") (path/stem ".bashrc") (path/ext "a.b.c") (path/stem "a.b.c") (path/norm "") (path/norm "/") (path/norm "a/b/../../..") (path/rel "/a/b" "/a/b") (glob/match? "[a-z]?" "x9") (glob/match? "[!0-9]*" "abc") (glob/match? "[!0-9]*" "1bc") (glob/match? "a\\\\*b" "a*b") (glob/match? "a\\\\*b" "axb") (str/snake-case "XMLHttpRequest") (str/kebab-case "getURL2ID") (str/camel-case "FOO_BAR_BAZ") (str/html-unescape "&#0;&#xD800;&unknown;&apos;&quot;") (json/ptr (map "a/b" (map "c~d" 99)) "/a~1b/c~0d") (let ((w (gfx/open 32 16 (map "backend" "headless" "titlebar_h" 18 "close_right_w" 20)))) (let ((ok (list (get w "w") (get w "h") (get w "backend")))) (gfx/close w) ok)))`],
  ['immutability: branching push/assoc/list-set', '(do (def a (list 1 2)) (def b (push a 3)) (def c (push a 4 5)) (def d (push b 99)) (def e (list/set b 1 77)) (def f (push e 88)) (def g (list/set a 0 55)) (def m1 (map "x" 1 "y" 2)) (def m2 (assoc m1 "x" 10 "z" 3)) (def m3 (assoc m1 "x" 20 "w" 4)) (def m4 (assoc m2 "x" 100 "x" 200)) (list a b c d e f g (= a b) (= b c) m1 m2 m3 m4 (map/diff m1 m2) (map/diff m1 m4)))'],
  ['for/range fast-path + fn/defn recur + closures', '(do (def s 0) (for (i (range 1 10)) (when (= (% i 2) 0) (continue)) (when (= i 9) (break s)) (set! s (+ s i))) (def s1 0) (for (i (range 5)) (set! s1 (+ s1 i))) (def rlim (try (for (i (range 0 2000000)) i) (catch e (str/contains? e "exceeds limit")))) (def sh-r (let ((range (fn (a b) (list 10 20 30)))) (let ((acc 0)) (for (x (range 1 2)) (set! acc (+ acc x))) acc))) (def bs (str/to-bytes "abc")) (set! bs (list/set bs 0 65)) (set! bs (list/set bs -1 90)) (def bstr (str/from-bytes bs)) (set! bs (list/set bs 1 999)) (def boob (try (set! bs (list/set bs 99 0)) (catch e (str/contains? e "bounds")))) (def cl (list)) (defn sum-rec (n acc) (set! cl (push cl (fn () n))) (if (<= n 0) acc (recur (- n 1) (+ acc n)))) (defn var-rec (acc & xs) (if (= (len xs) 0) acc (if (= (len xs) 1) (+ acc (first xs)) (recur (+ acc (first xs)) (nth xs 1))))) (defn inner-loop (n) (loop ((k 0) (a 0)) (if (>= k n) a (recur (+ k 1) (+ a k))))) (list s s1 rlim sh-r bstr bs boob (sum-rec 220 0) ((nth cl 0)) ((nth cl 5)) ((nth cl 220)) (var-rec 0 10 20) (inner-loop 10) (try ((fn () (recur 1))) (catch e (str/contains? e "too many arguments"))) (try ((fn (a b) (recur 1)) 1 2) (catch e (str/contains? e "arity")))))']
];

for (const [label, expr] of DIFF_CASES) {
  let cJson, svJson;
  try {
    cJson = JSON.parse(runShimu(['-p', `(json/encode ${expr})`]));
  } catch (e) {
    check(`C-vs-shivm diff [${label}]`, false, `C error: ${e.message}`);
    continue;
  }
  try {
    svJson = JSON.parse(runShimu(['--shivm', '-p', `(json/encode ${expr})`]));
  } catch (e) {
    check(`C-vs-shivm diff [${label}]`, false, `shivm error: ${e.message}`);
    continue;
  }
  check(`C-vs-shivm diff [${label}]`, cJson === svJson, `C != shivm\n    C    : ${cJson}\n    shivm: ${svJson}`);
}

// ----------------------------------------------------------------------------
// 4. Live Embedded Browser Studio (shimu.cmd HTML5 tail -> shivm_browser.js)
// ----------------------------------------------------------------------------
try {
  const cmdRaw = fs.readFileSync(path.join(ROOT, 'shimu.cmd'), 'utf8');
  const tail = cmdRaw.slice(cmdRaw.indexOf('-->\n') + 4);
  const svmRaw = tail.match(/<script type="text\/plain" id="shimu-svm-data">\n([\s\S]*?)\n<\/script>/)[1]
    .replace(/^[\r\n]*SHIMU_SVM_BEGIN[\r\n]*/, '')
    .replace(/[\r\n]*SHIMU_SVM_END[\r\n]*$/, '');
  const scripts = [...tail.matchAll(/<script>\n([\s\S]*?)\n<\/script>/g)].map((m) => m[1]);
  const sandbox = {
    window: {}, globalThis: null, TextEncoder, TextDecoder, crypto: globalThis.crypto,
    Int32Array, Uint8Array, BigInt, Math, Object, Array, Map, Set, Number, String, Error, JSON, Date, console,
  };
  sandbox.globalThis = sandbox;
  vm.runInNewContext(scripts[1], sandbox);
  const code = sandbox.window.ShivmBrowser.parseSvm(svmRaw);

  let presented = null;
  let domRendered = 0;
  const hostOp = sandbox.window.ShimuHostJs.createShimuHostOp({
    env: { HOME: '/' },
    onPresent: (winId, rgba, w, h) => { presented = { winId, w, h, len: rgba.length }; },
    onHostCall: (port, cmd, argJson) => {
      if (port === 'dom' && cmd === 'render') { domRendered++; return { ok: true, data: 'true' }; }
      return { ok: false, data: 'unmounted' };
    },
  });
  const res = sandbox.window.ShivmBrowser.runSvmInMemory(code, {
    args: ['--json', '--allow', 'gui,audio,fs-read,fs-write', '-e',
      '(do (def fb (gfx/fb 16 12 "#102030")) (def win (gfx/open 16 12 (map "title" "t"))) (gfx/present win fb) (host/call "dom" "render" (svg/render (list "svg" (map)))) (list (sys/version) (sys/os) (get win "backend")))'],
    maxSteps: 0,
    hostOp,
  });
  const envRes = JSON.parse(res.stdout.trim());
  check('Browser Studio shimu.svm execution (gfx + host/call + sys/os)',
    envRes.ok === true &&
    Array.isArray(envRes.value) &&
    envRes.value[0] === specC.version &&
    envRes.value[1] === 'web' &&
    envRes.value[2] === 'browser' &&
    presented && presented.w === 16 && presented.h === 12 && presented.len === 16 * 12 * 4 &&
    domRendered === 1,
    `envRes=${JSON.stringify(envRes)} presented=${JSON.stringify(presented)} dom=${domRendered}`);
} catch (e) {
  check('Browser Studio shimu.svm execution', false, e.message);
}

// ----------------------------------------------------------------------------
// 5. Version String Consistency Across All Runtimes & Docs
// ----------------------------------------------------------------------------
const verC = specC.version;
const verSv = specSv.version;
const versionChecks = [
  ['Native C99 (sys/spec)', verC],
  ['shivm (sys/spec)', verSv],
  ['src/c/00_core.c', (fs.readFileSync(path.join(ROOT, 'src/c/00_core.c'), 'utf8').match(/#define SHIMU_VERSION\s+"([^"]+)"/) || [])[1]],
  ['src/carrier/00_delegate.sh', (fs.readFileSync(path.join(ROOT, 'src/carrier/00_delegate.sh'), 'utf8').match(/SHIMU_VERSION="([^"]+)"/) || [])[1]],
  ['base/cc/stage2/s2_main.c', (fs.readFileSync(path.join(ROOT, 'base/cc/stage2/s2_main.c'), 'utf8').match(/shimu-stage2 ([0-9]+\.[0-9]+\.[0-9]+)/) || [])[1]],
  ['docs/DOCS.md', (fs.readFileSync(path.join(ROOT, 'docs/DOCS.md'), 'utf8').match(/\*\*Version:\*\*\s+`([^`]+)`/) || [])[1]],
];
const badVers = versionChecks.filter(([, v]) => v !== verC).map(([k, v]) => `${k}=${v} (expected ${verC})`);
check(`Version consistency (${verC})`, badVers.length === 0, badVers.join(', '));

console.log(`sync_audit: PASSED=${passed} FAILED=${failed} (builtins=${svNames.length}/${cNames.length})`);
if (failed > 0) process.exit(1);
