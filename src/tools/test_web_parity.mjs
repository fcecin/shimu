#!/usr/bin/env node
// Runs the same expressions in the native C engine and in shivm (or dist/shimu.wasm), and compares each result and each error text.
// Usage: node src/tools/test_web_parity.mjs [--wasm] [--full] [--only GROUP] [--show N]
//   (default)  Compare embedded `shimu.svm` (`./shimu --shivm`)
//   --wasm     Compare `dist/shimu.wasm`
//   --only G   Run only the group G, for example `depth`
//   --full     Make more random cases, and run all the builtin calls. Without it, the run takes one call in five.
// The two engines send each result as hex, thus a byte that is not valid UTF-8 cannot look equal to a different byte.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFile } from 'node:child_process';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';

const require = createRequire(import.meta.url);
const SELF = fileURLToPath(import.meta.url);
const ROOT = path.resolve(path.dirname(SELF), '..', '..');
const NATIVE = process.env.SHIMU_NATIVE_BIN || path.join(ROOT, 'shimu');
const ALLOW = ['core', 'crypto-hash', 'base64', 'regex'];
// The result has the `repr` text and the JSON text of the value, or the error text. A very long result has only its length and its hash.
const wrap = (e) => `(let ((r__ (try (let ((v__ ${e})) (str (repr v__) "\\n" (try (json/encode v__) (catch e__ (str "ERR " e__))))) (catch e__ (str "ERR " e__))))) (if (> (str/len r__) 200000) (str "LONG " (str/len r__) " " (hash/crc32 r__)) (hex/encode r__)))`;
// The C library writes the reason of an incorrect regular expression, thus only the start of that text is the same in all engines
const REGEX_ERROR = Buffer.from(': invalid regex: ').toString('hex');
const comparable = (hex) => { const at = String(hex).indexOf(REGEX_ERROR); return at < 0 ? hex : hex.slice(0, at + REGEX_ERROR.length); };
const plain = (hex) => (/^([0-9a-f]{2})*$/.test(hex) ? Buffer.from(hex, 'hex').toString('latin1').replace(/[^\x20-\x7e\n]/g, (c) => `\\x${c.charCodeAt(0).toString(16).padStart(2, '0')}`) : hex);

// The native engine runs each case inside `println`, thus the web engines run it inside `do` to have the same depth
const inForm = (e) => `(do ${wrap(e)})`;

if (!isMainThread) {
  let run;
  if (workerData.wasm) {
    const host = require(path.join(ROOT, 'src', 'web', '03_wasm_host.js'));
    const wasmBytes = fs.readFileSync(path.join(ROOT, 'dist', 'shimu.wasm'));
    run = async (cases) => {
      const vm = await host.createVM({ wasmBytes, allow: ALLOW, maxMemoryMB: 1024 });
      return cases.map((e) => vm.run(inForm(e)));
    };
  } else {
    const shimuPath = path.join(ROOT, 'shimu');
    run = (cases) => new Promise((resolve) => {
      const input = cases.map((e) => `(println ${wrap(e)})`).join('\n');
      const p = execFile(shimuPath, ['--shivm', '--allow', ALLOW.join(','), '-'], { maxBuffer: 1 << 28, timeout: 180000 }, (err, out, stderr) => {
        if (err) resolve(cases.map(() => `CRASH ${err.signal || err.code}: ${String(stderr).slice(0, 200)}`));
        else resolve(out.split('\n').slice(0, cases.length));
      });
      p.stdin.on('error', () => {});
      p.stdin.end(input);
    });
  }
  parentPort.on('message', async (cases) => {
    let out;
    try { out = (await run(cases)).map(String); } catch (e) { out = cases.map(() => `CRASH ${e.message}`); }
    parentPort.postMessage(out);
  });
}

function native(args, input) {
  return new Promise((resolve, reject) => {
    const p = execFile(NATIVE, args, { maxBuffer: 1 << 28, timeout: 120000 }, (err, out, stderr) => {
      if (err) reject(new Error(`native engine: ${err.signal || err.code}: ${String(stderr).slice(0, 300)}`));
      else resolve(out);
    });
    p.stdin.on('error', () => {});
    p.stdin.end(input);
  });
}

const BATCH_LIMIT_MS = 190000;

// A worker thread runs the browser engine. A batch that hangs or uses too much memory gets an error text, and the next batch gets a new worker.
class WebEngine {
  constructor(wasm) { this.wasm = wasm; this.worker = null; }
  run(cases) {
    this.worker ??= new Worker(SELF, { workerData: { wasm: this.wasm }, resourceLimits: { maxOldGenerationSizeMb: 2048 } });
    const worker = this.worker;
    return new Promise((resolve) => {
      const finish = (results) => { clearTimeout(timer); worker.removeAllListeners('message').removeAllListeners('error'); resolve(results); };
      const fail = (text) => { this.worker = null; finish(cases.map(() => `STOPPED ${text}`)); worker.on('error', () => {}); worker.terminate(); };
      const timer = setTimeout(() => fail(`no result in ${BATCH_LIMIT_MS / 1000} s`), BATCH_LIMIT_MS);
      worker.once('message', finish);
      worker.once('error', (e) => fail(e.message));
      worker.postMessage(cases);
    });
  }
  close() { return this.worker?.terminate(); }
}

// A small generator with a fixed seed, thus each run has the same cases
function random(seed) {
  const next = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
  return { next, pick: (a) => a[next(a.length)], between: (a, b) => a + next(b - a + 1) };
}

// These builtins change the state of the engine, use the host, or give a different result in each run
const STATEFUL = /^(gensym|eval|import|load|dbg|print|println|eprint|eprintln|path\/abs|uuid\/v[47]|time\/now-iso|crypto\/(ed25519-keypair|random-bytes)|rand\/\w+)$|^(audio|gfx|io|fs|sys|env|tty|ipc|mcp|cmd|self|cc|host)\//;

// Each builtin with 0 to 3 arguments of each type, and with 40 arguments
function builtinCalls(names, stride) {
  const FIRST = ['nil', 'true', '0', '3', '-2', '""', '"abc"', '" a,b a "', '"/x/../y.txt"', '(list)', '(list 3 1 2 1)', '(list "b" "a")',
    '(map "k" 1 "a" (list 1))', '(fn (x) x)', '(fn (a b) (< a b))', '(list 104 200 105)'];
  const SECOND = ['nil', '(list)', '2', '-1', '"a"', '","', '(list 1 2)', '(map "a" 2)', '(fn (a & r) a)'];
  const THIRD = ['1', '"x"', '(list 1)', 'nil'];
  const out = [];
  for (const f of names.filter((n) => !STATEFUL.test(n))) {
    out.push(`(${f})`, `(${f}${' nil'.repeat(40)})`);
    for (const a of FIRST) {
      out.push(`(${f} ${a})`, `(${f} (fn (x) x) ${a})`);
      for (const b of SECOND) {
        out.push(`(${f} ${a} ${b})`);
        for (const c of THIRD) out.push(`(${f} ${a} ${b} ${c})`);
      }
    }
  }
  // Each call with zero or one argument always runs
  return out.filter((e, i) => i % stride === 0 || e.length > 160 || !/ \S+ \S/.test(e));
}

// Edge values for each type of parameter. In these texts, `\\xHH` is one byte in the Shimu string.
const S = String.raw;
const STR = ['', 'a', 'abc', 'b a,b  c', S`x\n`, S`\n`, S`a\n\nb\n`, S`a\r`, S`a\r\nb\r\n`, S` \t a b\r\n`, S`  x\n    y\n  z`, S`\ta\n\tb`, 'é', 'éa b', S`éé éé\nab`, '日本 x', '😀', S`\xff`, S`\xc3`, S`a\xe9b \xe9`,
  S`\x0b\x0c`, S`\x01\x7f`, '{{n}} {{ n }} {{z}}', '{{{n}}} {{}} {{n', S`\"a\\$b\" 'c d' e\\ f \"\"`, S`a 'b`, S`\"\\n\\\\\"`, '/a/../b.txt', S`C:\\a\\..\\b`, 'c:/x/../..', '..', '.', './a/./b//', '../../a', '/', '//x', '.hid', 'a.tar.gz', 'a/b.c/', 'a.',
  'helloWorld HTTPServer-x_y2', 'one two three four five', '&lt;b&gt;&amp;&#65;&#x42;&#x110000;&#0;&bad;&quot;&apos;&#39', S`<b>\"&'</b>`, '*.[ch]?', 'caf?', '[!a-z]*', '[a', S`\\*`, '[]a]', '*', 'a*b*c', '12', '-0x1f', '+7', ' 42 ', 'zz', '99999999999999999999', '-9223372036854775808',
  '/a/0', '/a~1b/~0/m~n', '/-', '/01', S`{\"a\":[1,2.50,\"x\"]}`, '6a6B', '6g', '6', '00', 'AAAA', 'YWJj', 'YQ==', 'YQ', 'YR==', '-_8', S`YW\nJj`, 'eyJhIjoxfQ.eyJiIjoyfQ.c2ln', 'eyJhIjoxfQ.W10.x', 'a.b.c', '123e4567-e89b-42d3-a456-426614174000', 'aaaa', 'aa', 'k', 'n'];
const INT = ['-9223372036854775808', '-9223372036854775807', '9223372036854775807', '4611686018427387904', '-3037000500', '4294967296', '1000001', '256', '255', '65', '64', '63', '62', '36', '20', '10', '8', '7', '5', '3', '2', '1', '0', '-1', '-2', '-3', '-128'];
const q = (t) => `"${t}"`;
const LIST = ['(list)', '(list 1)', '(list 3 1 2 1)', '(list 5 3 -1 10 2 9 -7)', '(list "b" "a" "ab" "" "a")', '(list "é" "éa" "日本")', S`(list "\xff" "\xc3a" "\xff")`, '(list 3 "a" nil)', '(list nil false 0 "" (list))', '(list (list 1 2) (list 3) (list 4 5 6))',
  '(list (list "a" 1) (list "b" 2) (list "a" 3))', '(list (list 1 (list 2 (list 3))) 4)', '(list -9223372036854775808 9223372036854775807)', '(list 9223372036854775807 1)', '(list -3 -2)', '(list -7 2)', '(list -9223372036854775808)', '(list 104 233 0 255)', '(str/to-bytes "a,b")',
  '(range 0 20)', '(list 0 256)', '(list true true false)', "(list 'a 'b 'a)", '(list (map "k" 1) (map "k" 2 "j" 3))', '(list "a" 1 "a" 1 "1")', '(list -1)', '(list "k" "zz" "j")', '(list "k" 0 "n")', '(list 0 1 -1)', '(list/repeat 32 7)', '(list/repeat 64 9)'];
const MAP = ['(map)', '(map "k" 1 "j" nil "a" (list 1 (map "b" 2)))', '(map 1 2 nil 3 true 4)', S`(map "\xff" "\xfe" "é" "é" "n" "\xe9")`, '(map "n" 7 "z" (list 1 "a"))', '(map "a/b" (map "~" (map "m~n" 8)) "" 5)', '(map "a" "k" "k" "a")', '(map "__proto__" 1 "constructor" 2)',
  '(map "k" (map "x" 1 "y" nil) "j" 2)', '(map "k" (map "x" nil "z" (list)) "j" nil)'];
const FN = ['(fn (x) x)', '(fn (a b) (- a b))', '(fn (a b) (< a b))', '(fn (& r) (len r))', '(fn (a & r) a)', '(fn (x) (= x 1))', '(fn (x) (> x 2))', '(fn (x) nil)', '(fn (x) (error "boom"))', S`(fn (x) (error "\xff"))`, '(fn (x) (list x x))', '(fn () 1)', '(fn (x) (% x 3))',
  '(fn (x) (to-str x))', '(fn (k v) (not (nil? v)))', '(fn (x) (map "v" x))', '(fn (a b) (str a b))', 'to-str', 'len', '+', '-', 'str', 'list', 'nil?', 'not', 'identity', 'empty?', 'str/upper', 'first'];
const OTHER = ['nil', 'true', 'false', "'sym", "'(a (b 1) \"c\")"];
const TYPES = [
  [/^(s|str|sub|pfx|sfx|old|new|sep|chars|ch|ellipsis|text|tpl|pat|p|prefix|parts|base-path|target-path|ptr|hex|b64|b64u|token|json-str|str-or-bytes|src|key|msg|label|name)$/, STR.map(q)],
  [/^(n|i|idx|start|end|lo|hi|width|max-len|radix|exp|k-int|a-int|index|size|amount)$/, INT],
  [/^(xs|ys|list|args-list|path|ks|keys|vals|rows|pairs|int-list|bytes|data|needle|samples)$/, LIST], [/^(m|map|kmap|patch)$/, MAP], [/^(f|pred|cmp-fn|key-fn)$/, FN]
];
// The type of a parameter with the same name is different in these groups of builtins
const BY_BUILTIN = [
  [/^(\+|-|\*|\/|%|min|max|math\/|bit\/)/, /^(a|b|n|k|base)$/, INT], [/^set\//, /^(a|b)$/, LIST], [/^(str\/)/, /^(a|b)$/, STR.map(q)], [/^str\/join$|^list\/interpose$/, /^sep$/, STR.map(q)], [/^map\/(diff|merge|deep-merge)$/, /^(a|b|m)$/, MAP],
  [/^bytes\/(xor|const-eq\?|starts-with\?|ends-with\?)$/, /^(key|a|b|pfx|sfx)$/, LIST], [/^path\/rel$/, /^(base|target)$/, STR.map(q)], [/^glob\//, /^(pat|text)$/, STR.map(q)], [/^(<|<=|>|>=)$/, /^(a|b)$/, [...INT, ...STR.map(q)]],
  [/^crypto\/pbkdf2/, /^(iters|len)$/, ['1', '2', '40', '0', '-1']], [/^crypto\/pbkdf2/, /-bytes$/, LIST], [/^crypto\//, /-bytes$/, LIST], [/^(json\/parse|json\/valid\?|parse)$/, /./, STR.map(q)],
  // Only the native engine and `shimu.wasm` have these
  [/^time\/parse-iso$/, /./, ['2024-02-29T12:34:56Z', '2023-02-29T00:00:00Z', '0001-01-01T00:00:00Z', '9999-12-31T23:59:59Z', '2024-1-1', '1969-12-31T23:59:59Z', ''].map(q)], [/^time\/|^cron\//, /^(epoch|y|m|d|H|M|S)$/, [...INT, '1735600000', '-62135596800', '253402300799', '253402300800', '12', '31', '1999', '2024']],
  [/^cron\//, /^expr$/, ['* * * * *', '*/5 0-3 * * 1,2', '0 0 1 1 0', '60 * * * *', '* * *', '1-70 * * * *', '0 12 31 2 *', '*/0 * * * *'].map(q)], [/^semver\//, /./, ['1.2.3', '1.2.3-rc.1+b5', '1.2.3-rc.10', '1.2', '01.2.3', '^1.2.3', '>=1.0.0 <2.0.0', '~1.2.3 || 3.0.0', '!=1.2.3', '99999999999999999999.0.0', '4294967296.0.0', ''].map(q)],
  [/^net\//, /^new-pfx$/, INT], [/^net\//, /^n$/, [...INT, '4294967295']], [/^net\//, /./, ['10.0.0.0/8', '192.168.1.7/24', '192.168.1.7', '0.0.0.0/0', '255.255.255.255/32', '1.2.3.4/33', '01.2.3.4', '256.1.1.1', '1.2.3', ''].map(q)],
  [/^url\//, /^(s|url|qs)$/, [...STR.map(q), ...['https://u:p@h.x:8080/a%20b?q=1&r=%zz#f', '?a=1&b=+2&a=3', '%00', '%e9', 'a%2', 'http://[::1]/x'].map(q)]], [/^toml\//, /^text$/, [S`a = 1\n[b]\nc = [1, 2.5]\n`, S`x = 9223372036854775807\ny = 0xff\n`, S`x = 9223372036854775808`, S`a.b = \"q\\u00e9\"`, S`[[t]]\nk = true\n[[t]]`, 'a = ', S`a = 1\na = 2`, '', S`\xff = 1`].map(q)],
  [/^xml\//, /./, [S`<a b=\"1\">x<c/>&lt;&#65;</a>`, '<a>', '<a></b>', S`<!-- c --><a>\xff</a>`, '<a><![CDATA[1<2]]></a>', '&#0;', ''].map(q)], [/^(csv|ini|dotenv|jsonl|md|diff|ansi)\//, /^(text|a|b|md-str|suffix|pad)$/, [...STR.map(q), ...[S`a,\"b,c\"\n1,\"x\"\"y\"\n`, S`[s]\nk = v\n; c\n`, S`export A=1\nB=\"x y\" # c\nC='z'`, S`{\"a\":1}\n[2]\n`, S`\x1b[31mred\x1b[0m`, S`a\nb\nc`, S`a\nc\nd`].map(q)]],
  [/^ansi\//, /^styles$/, ['"bold"', '(list "red" "bg-blue")', '"nope"', '(list)']], [/^(chart|svg|table|graph|jsonl|csv|tar|zip)\//, /^(nums|items|hiccup|headers|rows|xs|entries)$/, [...LIST, '(list "a" (map "b" 1 "c" nil) "t" (list "br"))', '(list (list "a" 5) (list "é" 9))', '(list (map "name" "x" "data" "hi"))', '(list (map "name" "../x" "data" "hi"))', '(list "a" "b" "c")', '(list (list 1 2 3) (list "x|y" nil "z"))']],
  [/^graph\//, /^adj-map$/, ['(map "a" (list "b" "c") "b" (list "c"))', '(map "a" (list "b") "b" (list "a"))', '(map "a" 1)', '(map)']], [/^re\//, /^pat$/, ['a+(b|c)?', '[0-9]+', '^.', '(a)(b)*$', 'x{2,3}', '[[:alpha:]]+', '.*', 'a|', ''].map(q)], [/^re\//, /^(repl|text)$/, STR.map(q)],
  [/^peg\//, /^grammar$/, ['(map "s" (list "seq" "a" (list "star" (list "any"))))', '(map "s" (list "cap" "t" (list "plus" (list "range" "a" "z"))))', '(map "s" (list "ref" "s"))', '(map "s" (list "nope"))']], [/^peg\//, /^start$/, ['"s"', '"s"', '"t"']], [/^peg\//, /^text$/, STR.map(q)],
  [/^datalog\//, /^facts$/, ["'((edge 1 2) (edge 2 3) (edge \"a\" 1))"]], [/^datalog\//, /^rules$/, ["(list (map \"head\" '(path ?x ?y) \"body\" '((edge ?x ?y))) (map \"head\" '(path ?x ?z) \"body\" '((edge ?x ?y) (path ?y ?z))))", '(list)']], [/^datalog\//, /^goal$/, ["'(path 1 ?y)", "'(edge ?x ?y)", "'(path ?x ?x)"]], [/^datalog\//, /^max-iters$/, INT],
  [/^(gzip|tar|zip|hash|b32|crypto)\//, /bytes$/, LIST], [/^b32\//, /^b32$/, ['MZXW6YTBOI======', 'mzxw6', 'MZXW6===', '1', 'MY', 'MZ', ''].map(q)], [/^macroexpand$/, /./, ["'(when a b)", "'(-> x f)", '5']]
];

// Each builtin with arguments of the correct type for each parameter. One argument in ten has a different type.
function typedCalls(signatures, count) {
  const { pick, next } = random(4);
  const every = [...STR.map(q), ...INT, ...LIST, ...MAP, ...FN, ...OTHER];
  const out = [];
  for (const [f, sig] of signatures.filter(([n]) => !STATEFUL.test(n))) {
    const params = sig.slice(1, sig.indexOf(')')).split(' ').slice(1).join(' ').replace(/ \| .*/, '').replace(/list\|map\|str/, 'any');
    const words = params.split(' ').filter((w) => w && w !== '|');
    const pool = (w) => BY_BUILTIN.find(([re, name]) => re.test(f) && name.test(w))?.[2] ?? TYPES.find(([re]) => re.test(w))?.[1] ?? every;
    const names = words.map((w) => ({ name: w.replace(/[[\].?]/g, ''), optional: w.startsWith('[') || w.endsWith(']'), many: w.includes('...') }));
    for (let i = 0; i < count; i++) {
      const args = [];
      for (const p of names) {
        if (p.optional && next(2)) continue;
        for (let n = p.many ? next(4) : 1; n > 0; n--) args.push(pick(next(10) ? pool(p.name) : every));
      }
      out.push(`(${[f, ...args].join(' ')})`);
    }
  }
  return [...new Set(out)];
}

// Special forms with correct and incorrect shapes, inside each other
function formCases(count) {
  const { pick, next, between } = random(5);
  const name = () => pick(['x', 'y', 'i', 'w', 'x', 'y', '3', '"s"', '&']);
  const atom = () => pick(['x', 'y', 'i', '1', '0', '2', 'nil', 'false', 'true', '"s"', '(list 1 2)', '(list)', 'nope', '(error "bad")', "'(1 a)", '()', '(set! x (+ i 1))', 'str', '(inc x)', '(tw x)']);
  const many = (make, lo, hi) => Array.from({ length: between(lo, hi) }, make).join(' ');
  const bind = () => pick([() => `(${name()} ${form(1)})`, () => `(x ${form(1)})`, () => `(y ${form(1)})`, () => '(x)', () => '(x 1 2)', () => 'x', () => '()'])();
  const params = () => pick(['()', '(x)', '(x y)', '(& x)', '(x & y)', '(x &)', '(1)', 'x', '(x x)']);
  const step = () => pick(['(+ 1)', 'str', '(list 1 2)', '(list)', '()', '(- 1)', '3', '(quote)', 'list', '(if 1 2)']);
  const kinds = [
    () => `(if ${many(() => form(1), 0, 4)})`, () => `(if ${form(1)} ${form(1)} ${form(1)})`, () => `(when ${many(() => form(1), 0, 3)})`, () => `(unless ${many(() => form(1), 0, 3)})`,
    () => `(do ${many(() => form(1), 0, 3)})`, () => `(and ${many(() => form(1), 0, 3)})`, () => `(or ${many(() => form(1), 0, 3)})`,
    () => `(let (${many(bind, 0, 3)}) ${many(() => form(1), 0, 2)})`, () => `(let ${pick(['x', '()', '1', ''])} ${form(1)})`, () => `(def ${name()} ${many(() => form(1), 0, 2)})`, () => `(set! ${name()} ${many(() => form(1), 0, 2)})`,
    () => `(cond ${many(() => pick([`(${form(1)} ${form(1)})`, `(${form(1)})`, `(else ${form(1)})`, '()', 'x', '(else)']), 0, 3)})`,
    () => `(case ${form(1)} ${many(() => pick([`(1 ${form(1)})`, `("s" ${form(1)})`, `(x ${form(1)})`, `((1 2) ${form(1)})`, `(nil ${form(1)})`, `(else ${form(1)} ${form(1)})`, '(1)', '()', '7']), 0, 4)})`, () => '(case)',
    () => `(if-let ${bind()} ${many(() => form(1), 0, 3)})`, () => `(when-let ${bind()} ${many(() => form(1), 0, 3)})`, () => `(${pick(['if-let', 'when-let'])} ${pick(['', 'x', '()', '(x)'])})`,
    () => `(let ((f (fn ${params()} ${many(() => form(1), 0, 2)}))) (list (fn? f) (try (f ${many(atom, 0, 3)}) (catch e e))))`, () => `(do (defn g ${params()} ${many(() => form(1), 0, 2)}) (g ${many(atom, 0, 3)}))`,
    () => `(do (defmacro mm ${params()} ${many(() => pick(['x', '`(list ,x ,@y)', '`(+ 1 ,x)', '(list (quote quote) x)', '`(do ,x)', "'(1 2)"]), 0, 2)}) (mm ${many(atom, 0, 3)}))`,
    () => `(for (${pick(['x', 'x', '1', ''])} ${pick(['(list 1 2 3)', '(range 3)', '(range 1 3)', '(range x)', '(range 0 1000001)', 'nil', '"ab"', '(list)'])}) ${many(() => form(1), 0, 2)} ${pick(['', '(break)', '(break x)', '(if (= x 2) (continue))', '(when (= x 2) (break i))', '(set! y (list y x))'])})`,
    () => `(let ((n 0)) (while (< n 3) (set! n (+ n 1)) ${many(() => form(1), 0, 1)} ${pick(['', '(break n)', '(continue)', '(if (= n 2) (continue)) n', 'n'])}))`, () => `(while ${pick(['', 'false', 'nil 1', '(break 4)', '(error "w")'])})`,
    () => `(loop ((n 0) (acc (list))) (if (< n 3) (recur (+ n 1) ${pick(['(push acc n)', 'acc', '', 'acc 1'])}) ${form(1)}))`, () => `(loop ${pick(['', 'x', '(x)', '((x))', '()', '((x 1 2))', '((1 2))'])} ${form(1)})`,
    () => `(try ${many(() => form(1), 0, 2)} ${pick(['(catch e e)', '(catch e (list e x))', '(catch e)', '(catch 1 2)', '(catch)', '(finally (set! x 9))', '(finally)', '(catch e e) (finally (set! x 8))', '(finally 1) (catch e e)', '(catch e (error "again")) (finally (set! x 7))', '(finally (error "fin"))', ''])})`,
    () => `(-> ${many(() => pick([atom(), step()]), 0, 1)} ${many(step, 0, 3)})`, () => `(->> ${many(atom, 0, 1)} ${many(step, 0, 3)})`, () => `(quote ${many(atom, 0, 2)})`, () => `(quasiquote ${many(atom, 0, 2)})`,
    () => '`' + quasi(2), () => pick([',x', ',@x', '(unquote x)', '(unquote-splicing (list 1))', '(unquote)']), () => `(defined? ${many(name, 0, 2)})`, () => pick(['(break)', '(continue)', '(return 1)', '(break 1 2)', '(continue 1)', '(return 1 2)']),
    () => `((fn (x) (return ${form(1)}) 5) 1)`, () => `((fn (n) (if (> n 0) (recur ${pick(['(- n 1)', '', '(- n 1) 2'])}) "end")) 3)`, () => `(${atom()} ${many(atom, 0, 2)})`, () => `(let ((when 5)) (when x 1))`, () => '(let ((if list)) (if 1 2 3))'
  ];
  const quasi = (d) => (d === 0 ? atom() : pick([() => `(${many(() => quasi(d - 1), 0, 3)})`, () => `,${atom()}`, () => `(a ,@${atom()} b)`, () => ',@(list 1)', () => '(a `(b ,(c ,x)))', () => '(unquote)', () => '(a (unquote-splicing) 1)', () => '(a (unquote 1 2))', () => '(quasiquote)', () => atom()])());
  let depth = 0;
  const form = (inner = 0) => {
    if (inner && (depth >= 3 || next(5) < 3)) return atom();
    depth++;
    try { return pick(kinds)(); } finally { depth--; }
  };
  const out = Array.from({ length: count }, () => `(let ((x 1) (y (list 5)) (i 2) (inc (fn (n) (+ n 1)))) (do (defmacro tw (e) (list '* 2 e)) (let ((r (try ((fn () ${form()})) (catch e (list "caught" e))))) (list (if (fn? r) "fn" (if (macro? r) "macro" r)) x y i))))`);
  out.push('((fn (x) (recur 1 2)) 1)', '(let ((x 1)) (try ((fn () (recur 1))) (catch e e)))', '((fn (& r) (if (= (len r) 2) r (recur 1 2))))');
  for (const n of [100, 254, 255, 256, 257, 300]) for (const [a, b] of [['(', ')'], ["'", ''], ['(list ', ')']]) out.push(`(let ((r (parse (str (str/repeat "${a}" ${n}) "1" (str/repeat "${b}" ${n}))))) (len r))`);
  return out;
}

function jsonCases() {
  const texts = ['1.5', '1e3', '-0', '0', '-1', '01', '+1', '.5', '1.', '-', '9007199254740993', '9223372036854775807', '9223372036854775808',
    '-9223372036854775808', '-9223372036854775809', '99999999999999999999999', '2.0', '0.1e1', '1E+2', '1e', 'tru', 'nul', 'true', 'null ', ' [ ] ',
    '[1 2]', '[1,]', '[,1]', '{"b":1,"10":2,"2":3}', '{"a":1,"a":2}', '{"__proto__":{"x":1}}', '{"a" 1}', '{"a":1 "b"}', '{a:1}', '{"a":1,}', '{"a":', '{', '[',
    '"ab', '"a\\', '"\\x"', '"\\u12', '"\\u12g4"', '"\\u0000"', '"\\u0041\\ud83d\\ude00"', '"\\ud83d"', '"\\ude00"', '"\\ud83d\\u0041"', '"é😀"',
    '"a\\/\\b\\f\\n\\r\\t\\"\\\\"', '1 2', '[1]]', '"a\nb"', '', '  ', '[[[[1]]]]', '[1,"a",null,true,false,{"k":[{}]}]'].map((t) => JSON.stringify(t));
  const out = texts.flatMap((t) => [`(json/parse ${t})`, `(json/valid? ${t})`]);
  for (const t of ['"a\xff"', '"\xc3"', '"\xc3\xa9"', '"\xed\xa0\x80"', '\xff', '[1,\xe9]', '"\\\xe9"', '{"\xff":1}', '"\\q\xff"', '"\xff\\q"']) out.push(`(json/parse (hex/decode "${Buffer.from(t, 'latin1').toString('hex')}"))`);
  for (const v of ['(list 1 (map "a" (list) "b" (map)))', '(map (list 1) nil)', '(fn (x) x)', "'a", '"\\x01\\t\\x7f"']) {
    for (const p of ['', ' true', ' false', ' nil', ' 2']) out.push(`(json/encode ${v}${p})`);
  }
  for (const n of [255, 256, 257, 300]) out.push(`(json/valid? (str (str/repeat "[" ${n}) (str/repeat "]" ${n})))`, `(json/valid? (str (str/repeat "{\\"a\\":" ${n}) "1" (str/repeat "}" ${n})))`);
  const deep = (n, body) => `(let ((x 1) (y 1) (m (map "k" 1)) (w (map "k" 2)) (i 0)) (while (< i ${n}) (set! x (list x)) (set! y (list y)) (set! m (map "a" m)) (set! w (map "a" w)) (set! i (+ i 1))) ${body})`;
  for (const n of [100, 511, 512, 513, 530]) {
    for (const body of ['(len (to-str x))', '(len (repr m))', '(len (json/encode x))', '(len (json/encode m true))', '(= x y)', '(len (map/deep-merge m w))', '(len (json/merge-patch m w))', '(list/flatten-deep x)']) out.push(deep(n, body));
  }
  return out;
}

function audioCases() {
  const sum = (e) => `(let ((w ${e})) (list (len w) (hash/sha256 (json/encode w))))`;
  const good = ['', '"freq_mhz" 20000000 "sample_rate" 8000', '"note" "Bb3" "attack_ms" 0 "decay_ms" 0', '"note" 127 "amp" 1000 "sustain" 1000', '"freq_hz" 19999 "release_ms" 60000', '"seed" 0',
    '"seed" -5 "duration_ms" 77', '"duration_ms" 1', '"freq_mhz" 1 "attack_ms" 60000', '"note" 0 "sustain" 0 "sample_rate" 48000', '"amp" 0'];
  const bad = ['"wave" "x"', '"wave" 1', '"sample_rate" 7999', '"duration_ms" 0', '"duration_ms" 60001', '"freq_hz" 0', '"freq_mhz" 20000001', '"note" "H4"', '"note" " A4"', '"note" "A10"',
    '"note" "Cb-1"', '"note" "G#9"', '"note" 128', '"note" nil', '"amp" 1001', '"seed" "a"', '"sustain" -1', '"attack_ms" -1'];
  const out = bad.map((o) => sum(`(audio/synth (map ${o}))`));
  for (const w of ['sine', 'square', 'triangle', 'saw', 'noise']) for (const o of good) out.push(sum(`(audio/synth (map "wave" "${w}" ${o}))`));
  for (let i = 0; i < 128; i++) out.push(`(audio/note->hz ${i})`);
  for (const m of ['C4 E4:50 R:20 -', '  c4:10\\n', 'C4:', 'C4:0', 'C4:+5', 'C4:5x', 'X4', 'C4:60001', 'C4 C4:60000 C4:60000']) {
    for (const o of ['', '(map "tempo" 240 "wave" "saw")', '(map "tempo" 10)', '(map "tempo" 240 "duration_ms" 9)']) out.push(sum(`(audio/seq "${m}" ${o})`));
  }
  for (const a of ['(list (list 1 2 3) (list 30000 32767)) 2000', '(list (list 1 -1 -3)) 333', '(list)', '(list 1)', '(list (list 40000))', '(list (list "a"))', '(list (list 1)) 10001', '(range 0 65)']) out.push(sum(`(audio/mix ${a})`));
  for (const a of ['(list 1 -1 32767 -32768)', '(list 1) 7999', '(list 40000)', '(list) 48000']) out.push(sum(`(audio/wav-encode ${a})`));
  out.push('(audio/wav-decode (audio/wav-encode (list 1 -1 32767 -32768) 8000))', '(audio/wav-decode (list 1 2))', '(audio/wav-decode (list/repeat 60 0))', '(audio/wav-decode (list/take (audio/wav-encode (range 0 20)) 50))');
  return out;
}

// Random drawings on two framebuffers. The result has each error, each pixel that was read, and the hash of the image.
function drawCases(count) {
  const { pick, between, next } = random(1);
  const color = () => pick(['"#f00"', '"#12345678"', '"#abcdef"', '"red"', '"white"', '"zz"', String(next(16777216)), '4294967295', '"#00ff0080"', '-1', '0', 'nil']);
  const xy = () => `${between(-9, 40)} ${between(-9, 30)}`, fill = () => pick(['', '', ' true', ' false']);
  const text = () => `"${pick(['Ab', 'é#', '~!', 'a\\nb', '', 'W 9'])}"`, font = () => pick(['', ' 1', ' 2', ' 0', ' 1 "sans"', ' 1 "8x16"', ' 2 "8x8"', ' 1 "5x7"', ' 1 "x"']);
  const op = () => pick([
    () => `(gfx/clear a ${color()})`, () => `(gfx/pixel a ${xy()} ${color()})`, () => `(gfx/get-pixel a ${xy()})`, () => `(gfx/text-size ${text()}${font()})`,
    () => `(gfx/rect a ${xy()} ${between(-2, 30)} ${between(-2, 30)} ${color()}${fill()})`, () => `(gfx/line a ${xy()} ${xy()} ${color()}${pick(['', ' 1', ' 3', ' 0', ' 6'])})`,
    () => `(gfx/circle a ${xy()} ${between(-1, 18)} ${color()}${fill()})`, () => `(gfx/ellipse a ${xy()} ${between(-1, 18)} ${between(-1, 14)} ${color()}${fill()})`,
    () => `(gfx/poly a (list ${Array.from({ length: between(0, 6) }, () => `(list ${xy()})`).join(' ')}) ${color()}${fill()})`, () => `(gfx/text a ${xy()} ${text()} ${color()}${font()})`,
    () => `(gfx/blit a b ${xy()}${pick(['', ' (map "scale" 2)', ' (map "sx" 2 "sy" 1 "sw" 5 "sh" 4)', ' (map "sx" -2 "sw" 50 "scale" 3)', ' (map "scale" 0)'])})`,
    () => `(gfx/rect b ${between(0, 8)} ${between(0, 8)} ${between(1, 9)} ${between(1, 9)} ${color()})`
  ])();
  return Array.from({ length: count }, () => {
    const ops = Array.from({ length: between(1, 6) }, () => `(set! out (push out (let ((r (try ${op()} (catch e e)))) (if (map? r) (get r "id_" (get r "h")) r))))`).join(' ');
    const ansi = `(try (gfx/to-ansi a${pick(['', ' (map "max_w" 10)', ' (map "max_w" 7 "max_h" 5)', ' (map "max_w" 0)'])}) (catch e e))`;
    return `(let ((a (gfx/fb ${between(1, 36)} ${between(1, 26)} ${pick(['', '"#102030"', '0'])})) (b (gfx/fb 12 10 "#0f08")) (out (list))) ${ops} (set! out (push out (hash/sha256-bytes (${pick(['gfx/to-ppm', 'gfx/to-bmp'])} a)) (hash/sha256 ${ansi}))) (gfx/fb-free a) (gfx/fb-free b) out)`;
  });
}

// Random source text for the reader. The text goes through `hex/decode`, thus it can have each character.
function readerCases(count) {
  const { pick, between } = random(2);
  const parts = ['(', ')', '"', 'a', 'b1', '-5', '42', 'nil', 'true', 'false', ' ', ' ', '\\', '\\n', '\\t', '\\"', "'", '`', ',', ',@', '; c\n', '\n', '&', 'é', '#', '.', '{', '}', '[', ']',
    '99999999999999999999', '-', '+7', '0x1f', '\\x', '\\u', '\t', '\\u0041', '\u00ff', '\u00c3', '\u00e6\u0097'];
  return Array.from({ length: count }, () => {
    // The three last parts are bytes that are not valid UTF-8, thus each part becomes bytes here
    const text = Buffer.concat(Array.from({ length: between(1, 9) }, () => { const p = pick(parts); return Buffer.from(p, parts.indexOf(p) >= parts.length - 3 ? 'latin1' : 'utf8'); }));
    return `(repr (parse (hex/decode "${text.toString('hex')}")))`;
  });
}

function randomCases() {
  return ['0', '1', '-1', '42', '9223372036854775807', '-9223372036854775808'].map((s) =>
    `(do (rand/seed ${s}) (list (rand/int 10) (rand/int -5 5) (try (rand/int 0) (catch e e)) (try (rand/int 5 5) (catch e e)) (rand/int 9223372036854775807) (rand/int 3)))`)
    .concat(['3', '0', '65536', '65537', '-1', '"a"'].map((n) => `(len (crypto/random-bytes ${n}))`));
}

// Random programs that share lists and maps between variables, also in callbacks. An old value must not change.
function sharingCases(count) {
  const { pick, between } = random(3);
  const L = () => pick(['a', 'b', 'c']), M = () => pick(['m', 'n']);
  let serial = 0;
  const val = () => pick(['1', '2', '(list 9)', '"z"', 'a', 'm', String(++serial)]);
  const plain = [
    () => `(set! ${L()} (push ${L()} ${val()}))`, () => `(set! ${L()} (list/set ${L()} ${pick(['0', '-1', '1'])} ${val()}))`, () => `(set! ${M()} (assoc ${M()} "${pick(['k', 'j', 'x', 'y'])}" ${val()}))`,
    () => `(set! ${M()} (assoc ${M()} (str (len ${M()})) ${val()}))`, () => `(set! ${M()} (dissoc ${M()} "${pick(['k', 'j'])}"))`, () => `(set! ${L()} (concat ${L()} ${L()}))`, () => `(set! ${L()} (rest ${L()}))`,
    () => `(set! ${L()} (apply list ${L()}))`, () => `(set! ${L()} (apply push (list ${L()} ${val()})))`, () => `(set! ${M()} (map/merge ${M()} ${M()}))`, () => `(set! ${M()} (assoc-in ${M()} (list "k" "q") ${val()}))`,
    () => `(set! ${L()} (list/take ${L()} 3))`, () => `(set! ${L()} (list/reverse ${L()}))`, () => `(set! ${L()} (vals ${M()}))`, () => `(set! ${L()} (list ${L()} ${M()}))`, () => `(set! ${M()} (map "k" ${L()} "j" ${M()}))`
  ];
  const step = () => pick(plain)();
  const all = [...plain, ...plain,
    () => `(set! ${L()} (list/map (fn (x) (do ${step()} x)) ${L()}))`, () => `(set! ${L()} (list/filter (fn (x) (do ${step()} true)) ${L()}))`, () => `(set! ${L()} (list/reduce (fn (acc x) (do ${step()} (push acc x))) ${L()} ${L()}))`,
    () => `(set! ${M()} (map/map-vals (fn (x) (do ${step()} x)) ${M()}))`, () => `(for (x ${L()}) ${step()})`, () => `(set! ${L()} (list/scan (fn (acc x) (do ${step()} (len ${L()}))) 0 ${L()}))`,
    () => `(set! ${M()} (update ${M()} "k" (fn (x) (do ${step()} 5))))`, () => `(set! ${L()} (update ${L()} 0 (fn (x) (do ${step()} 5))))`, () => `(set! ${M()} (map/filter (fn (k x) (do ${step()} true)) ${M()}))`,
    () => `(set! ${L()} (list/sort-by (fn (x) (do ${step()} (len (to-str x)))) ${L()}))`, () => `(set! ${L()} (list/zip-with (fn (x y) (do ${step()} x)) ${L()} ${L()}))`];
  return Array.from({ length: count }, () => {
    serial = 0;
    const steps = Array.from({ length: between(2, 10) }, () => pick(all)()).join(' ');
    return `(let ((a (list 1 2 3)) (b a) (c (list)) (m (map "k" 1 "j" 2)) (n m)) (try (do ${steps}) (catch e (set! c (list e)))) (let ((r (list a b c m n))) (if (> (len (to-str r)) 20000) "big" r)))`;
  });
}

// Recursion through each type of form, and deep values in a deep recursion, near the depth limits
function depthCases(stride) {
  const CALL = '(f (- n 1))';
  const BODIES = ['(+ 1 @)', '(let ((a 1)) (cond ((= n 0) 0) (else (do (when true (+ 1 @))))))', '(nth (list/map (fn (x) @) (list 1)) 0)', '(nth (list/map f (list (- n 1))) 0)', '(try (+ 1 @) (catch e (error e)))', '(try (+ 1 @) (finally 1))',
    '(case n (0 0) (else (+ 1 @)))', '(-> @ (+ 1))', '(if-let (x 1) (+ 1 @) 0)', '(and true (or false (+ 1 @)))', '(let ((r 0) (i 0)) (while (< i 1) (set! r (+ 1 @)) (set! i 1)) r)', '(let ((r 0)) (for (x (list 1)) (set! r (+ 1 @))) r)', '(let ((r 0)) (for (x (range 0 1)) (set! r (+ 1 @))) r)',
    '(loop ((i 0)) (if (= i 0) (recur 1) (+ 1 @)))', '(apply f (list (- n 1)))', '(+ 1 (apply + (list 1 @)))', '(len (list/sort-by (fn (x) @) (list 1)))', '(list/reduce (fn (a x) (+ a @)) 1 (list 1))', '(nth `(1 ,(+ 1 @)) 1)', '(nth `(1 ,@(list @)) 1)', '(nth `(1 (2 (3 ,@))) 0)', "(eval (list 'f (- n 1)))", '(return (+ 1 @))',
    '(get (update (map "a" 1) "a" (fn (x) @)) "a")', '(m @)', '(let ((g (fn (x) (f x)))) (g (- n 1)))', '((fn (x) @) 1)', '(str/len (to-str @))'];
  const pad = (e, n) => '(do '.repeat(n) + e + ')'.repeat(n);
  const fill = (body) => body.replace(/,@\)/g, `,${CALL})`).replace(/@(?!\()/g, CALL);
  const recursion = BODIES.flatMap((b) => [0, 1, 2, 3, 4, 5, 6].flatMap((p) => Array.from({ length: 125 }, (_, i) =>
    `(do (defmacro m (x) \`(+ 1 ,x)) (defn f (n) (if (= n 0) 0 ${fill(b)})) (list ${pad(`(f ${i + 30})`, p)} "ok"))`)));
  const nest = (d, wrapped, start) => `(let ((v ${start})) (for (i (range 0 ${d})) (set! v ${wrapped})) v)`;
  const L = (d) => nest(d, '(list v)', 1), M = (d) => nest(d, '(map "k" v)', '(map "k" 1)'), P = (d) => `(list/repeat ${d} "k")`;
  const VALUES = [(d) => `(len (repr ${L(d)}))`, (d) => `(len (json/encode ${M(d)}))`, (d) => `(= ${L(d)} ${L(d)})`, (d) => `(list/flatten-deep ${L(d)})`, (d) => `(len (map/deep-merge ${M(d)} ${M(d)}))`, (d) => `(len (json/merge-patch ${M(d)} ${M(d)}))`,
    (d) => `(len (assoc-in nil ${P(d)} 1))`, (d) => `(len (update-in nil ${P(d)} (fn (x) 1)))`, (d) => `(get-in ${M(d)} ${P(d)})`, (d) => `(len (eval (list 'quasiquote ${L(d)})))`, (d) => `(len (eval (list 'quote ${L(d)})))`];
  const values = VALUES.flatMap((v) => [0, 20, 60, 90, 120, 140].flatMap((n) => Array.from({ length: 60 }, (_, i) => i < 40 ? 505 - i * 11 + (n % 7) : 500 + (i - 40))
    .map((d) => `(do (defn f (n) (if (= n 0) ${v(d)} (try (f (- n 1)) (finally 1)))) (f ${n}))`)));
  return [...recursion, ...values].filter((e, i) => i % stride === 0);
}

async function wasmSignatures() {
  const host = require(path.join(ROOT, 'src', 'web', '03_wasm_host.js'));
  const vm = await host.createVM({ wasmBytes: fs.readFileSync(path.join(ROOT, 'dist', 'shimu.wasm')) });
  return new Map(Object.entries(JSON.parse(vm.run('(json/encode (sys/spec))')).functions));
}

async function shivmSignatures() {
  const out = await new Promise((resolve, reject) => {
    execFile(path.join(ROOT, 'shimu'), ['--shivm', '-p', '(json/encode (sys/spec))'], { maxBuffer: 1 << 26, timeout: 60000 }, (err, stdout, stderr) => {
      if (err) reject(new Error(stderr || err.message));
      else resolve(stdout);
    });
  });
  return new Map(Object.entries(JSON.parse(JSON.parse(out)).functions));
}

async function main(argv) {
  const wasm = argv.includes('--wasm'), full = argv.includes('--full');
  const show = argv.includes('--show') ? Number(argv[argv.indexOf('--show') + 1]) : 5;
  const spec = JSON.parse(JSON.parse(await native(['-p', '(json/encode (sys/spec))'], '')));
  if (spec.runtime !== 'c') throw new Error(`${NATIVE} is not the native C engine (runtime ${spec.runtime})`);
  const inWeb = wasm ? await wasmSignatures() : await shivmSignatures();
  const shared = Object.entries(spec.functions).filter(([n]) => inWeb.has(n));
  if (shared.length < 300) throw new Error(`only ${shared.length} builtins are in the two engines`);
  const badSignatures = shared.filter(([n, sig]) => inWeb.get(n) !== sig);
  for (const [n, sig] of badSignatures.slice(0, show)) console.error(`FAIL [signature] ${n}\n  native: ${sig}\n  web:    ${inWeb.get(n)}`);
  const groups = {
    'builtin calls': builtinCalls(shared.map(([n]) => n), full ? 1 : 5), 'typed calls': typedCalls(shared, full ? 1500 : 150), 'special forms': formCases(full ? 60000 : 12000),
    json: jsonCases(), audio: audioCases(), random: randomCases(),
    drawings: drawCases(full ? 4000 : 800), reader: readerCases(full ? 40000 : 8000), 'shared values': sharingCases(full ? 40000 : 6000),
    depth: depthCases(full ? 1 : 7)
  };
  if (argv.includes('--only')) for (const g of Object.keys(groups)) if (g !== argv[argv.indexOf('--only') + 1]) delete groups[g];
  const jobs = [];
  const bsz = wasm ? 250 : 40;
  for (const [group, cases] of Object.entries(groups)) for (let i = 0; i < cases.length; i += bsz) jobs.push({ group, cases: cases.slice(i, i + bsz) });
  const failures = [];
  const lanes = Math.max(2, Math.min(8, os.cpus().length));
  await Promise.all(Array.from({ length: lanes }, async () => {
    const web = new WebEngine(wasm);
    for (let job; (job = jobs.shift());) {
      const input = job.cases.map((e) => `(println ${wrap(e)})`).join('\n');
      const [out, got] = await Promise.all([native(['--allow', ALLOW.join(','), '-'], input), web.run(job.cases)]);
      const want = out.split('\n');
      job.cases.forEach((e, i) => { if (comparable(want[i]) !== comparable(got[i])) failures.push({ group: job.group, e, want: want[i], got: got[i] }); });
    }
    await web.close();
  }));
  // One failure for each builtin first
  const kind = (f) => `${f.group} ${f.e.split(/[ )]/, 1)[0]}`, seen = new Set();
  const order = [...failures.filter((f) => !seen.has(kind(f)) && seen.add(kind(f))), ...failures];
  for (const f of order.slice(0, show)) console.error(`FAIL [${f.group}] ${f.e.slice(0, 400)}\n  native: ${plain(String(f.want)).slice(0, 200)}\n  web:    ${plain(String(f.got)).slice(0, 200)}`);
  const total = Object.values(groups).reduce((n, c) => n + c.length, 0), failed = failures.length + badSignatures.length;
  console.log(`test_web_parity (${wasm ? 'shimu.wasm' : 'shimu.svm'}): COMPARED=${total} FAILED=${failed} (${Object.entries(groups).map(([k, c]) => `${k} ${c.length}`).join(', ')})`);
  process.exitCode = failed ? 1 : 0;
}

if (isMainThread) await main(process.argv.slice(2));
