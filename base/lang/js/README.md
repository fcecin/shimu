# `base/lang/js/` - Node.js & ECMAScript (ES3 / ES5 / ES6+) Interpreter

A self-contained, plain-text JavaScript and Node.js-compatible runtime written in pure `shimu`, supporting ES3, ES5, and ES6+ compatibility modes, CommonJS and ES Modules, a subset of Node.js core modules, and a `package.json` script runner.

---

## Module Modes (CommonJS & ESM)

[`node.shimu`](node.shimu) supports both CommonJS and ES Modules:

- Default `--cjs` (and `.cjs`) supports `require()` and `module.exports`, and throws `SyntaxError: Cannot use import statement outside a module` if `import` is used.
- `--esm` (and auto-detected `.mjs`) supports `import` and `export` (default, named, namespace, and local `./file.mjs`), and throws `ReferenceError: require is not defined in ES module scope, you can use import instead` if `require()` is called.
- Both bare (`"path"`) and `node:`-prefixed (`"node:path"`) core module specifiers are supported.

---

## ECMA-262 Type Coercion & Equality

[`node.shimu`](node.shimu) implements ECMA-262 `ToBoolean`, `ToPrimitive`, `ToString`, `ToNumber`, Abstract Equality (`==`), Strict Equality (`===`), and lexicographic `Array.prototype.sort`. CI compares `./shimu base/lang/js/node.shimu` against system `node` on [`examples/coercion_museum.js`](examples/coercion_museum.js) with `diff -u` and checks for zero diff:

| Expression | `node` | `shimu base/lang/js/node.shimu` | Rule |
| :--- | :--- | :--- | :--- |
| `typeof null` | `"object"` | `"object"` | Standard ECMAScript `typeof null` |
| `typeof NaN` | `"number"` | `"number"` | IEEE-754 `NaN` has numeric type |
| `NaN === NaN` | `false` | `false` | IEEE-754 non-reflexivity |
| `null == undefined` | `true` | `true` | Abstract equality special case |
| `null === undefined` | `false` | `false` | Strict equality |
| `"5" + 1` | `"51"` | `"51"` | `+` concatenates when either operand is a string |
| `"5" - 1` | `4` | `4` | `-` coerces both operands to numbers |
| `true + true` | `2` | `2` | Booleans coerce to `1` / `0` |
| `[] + []` | `""` | `""` | `ToPrimitive([])` is `""` |
| `[] + {}` | `"[object Object]"` | `"[object Object]"` | `"" + "[object Object]"` |
| `"" == 0` | `true` | `true` | `ToNumber("") === 0` |
| `"0" == false` | `true` | `true` | Both coerce to `0` |
| `[] == ![]` | `true` | `true` | `![]` is `false` -> `0`; `ToPrimitive([])` is `""` -> `0` |
| `[10, 2, 1].sort()` | `[1, 10, 2]` | `[1, 10, 2]` | Default sort compares UTF-16 string representations |

---

## Built-in Utility Modules

In addition to Node.js core modules, [`node.shimu`](node.shimu) bundles small pure-JS implementations of a few common utility packages (`left-pad`, `is-odd`, `is-even`, `is-number`, `is-thirteen`) so the example scripts run without installing external dependencies.

---

## What's in `base/lang/js/`

- **[`node.shimu`](node.shimu)**: JavaScript / Node.js interpreter:
  - Flags: `--compat es3|es5|es6`, `--cjs`, `--esm`, `-e <code>`, `-p <code>`, `-v`/`--version`, `<file.js|.cjs|.mjs> [args...]`.
  - Language: lexical closures, `var`/`let`/`const` (`const` reassignment throws `TypeError`), arrow functions, template literals, `class`/`extends`/`super`/`instanceof`, object & array destructuring, spread/rest, default parameters, optional chaining `?.`, nullish coalescing `??`, `switch` (with fallthrough), `for..in`, `for..of`, `try`/`catch`/`finally`/`throw`, `Function.prototype.{call,apply,bind}`, `setTimeout` event-loop drain.
  - Node runtime & core modules: `console`, `process` (`argv`, `env`, `version`, `versions`, `platform`, `arch`, `pid`, `cwd()`, `exit()`), `Buffer` (`from`/`isBuffer`/`concat`/`slice`/`toString` for `utf8`/`hex`/`base64`), `JSON`, `Math`, `Date.now()`, `fs`, `path`, `crypto` (`createHash` SHA-256/512/1 + `createHmac`), `os`, `child_process`, `assert`, and local relative `require("./...")` / `import ... from "./..."` (`.js`, `.cjs`, `.mjs`, `.json`).
- **[`es3.shimu`](es3.shimu)**, **[`es5.shimu`](es5.shimu)**, **[`es6.shimu`](es6.shimu)** - Compatibility launchers gating syntax and stdlib by ECMAScript edition (ES3 rejects `const`, `=>`, template literals, `JSON`, `Array.map`, `Object.keys`, `String.trim`; ES5 adds `JSON`/`map`/`keys`/`trim` and rejects ES6 features; ES6 enables all supported features).
- **[`npm.shimu`](npm.shimu)**: Local `npm` CLI wrapper:
  - `npm run <script>` / `npm test` / `npm start` - parses `package.json` and runs `node ...` scripts directly through `node.shimu` (or falls back to POSIX `sh`).
  - `npm install`, `npm audit`, `npm ls`, `npm init`, `npm --version` - offline stubs reporting built-in modules.
- **[`nvm.shimu`](nvm.shimu)**: CLI helper listing `node.shimu` and the ES3/ES5/ES6 compatibility launchers.

## Quick start

```sh
# 1. ECMA-262 coercion parity check against system node
./shimu base/lang/js/node.shimu base/lang/js/examples/coercion_museum.js
diff -u <(node base/lang/js/examples/coercion_museum.js) \
        <(./shimu base/lang/js/node.shimu base/lang/js/examples/coercion_museum.js)

# 2. Node.js example (crypto SHA-256, path, Buffer, ES6 classes, local require, setTimeout)
./shimu base/lang/js/node.shimu base/lang/js/examples/node_demo.js

# 3. Compare ES3, ES5, and ES6 compatibility modes on the same script:
./shimu base/lang/js/es3.shimu base/lang/js/examples/es_schism.js
./shimu base/lang/js/es5.shimu base/lang/js/examples/es_schism.js
./shimu base/lang/js/es6.shimu base/lang/js/examples/es_schism.js

# 4. ES Modules (.mjs auto-detected, import/export, require() throws ReferenceError):
./shimu base/lang/js/node.shimu base/lang/js/examples/esm_demo.mjs

# 5. npm & nvm wrappers (runs examples/package.json scripts via node.shimu):
./shimu base/lang/js/npm.shimu ls
./shimu base/lang/js/npm.shimu --prefix base/lang/js/examples test
./shimu base/lang/js/nvm.shimu ls

# 6. Run the self-test suite:
./shimu base/lang/js/test_js.shimu
```

## Notes

- **64-bit integer numbers:** Numbers use `shimu`'s 64-bit integers plus `NaN`, `Infinity`, and `-Infinity` (no external float subprocesses; works under `--allow core`). True floating-point JS programs should route through [`ext/lang/node`](../../../ext/lang/node/README.md).
- **No embedded NUL (`\0`) in JS strings:** `shimu` strings are NUL-free (`1..255` bytes). Binary payloads containing `0x00` bytes are supported via `Buffer` (`Buffer.from`, `Buffer.concat`, `Buffer.slice`, `hex`/`base64`).
- **UTF-8 bytes vs ECMAScript UTF-16 code units:** String `.length` and `.charCodeAt(i)` operate on UTF-8 byte offsets rather than UTF-16 code units (`"é".charCodeAt(0)` is `195` rather than `233`; `\xHH` escapes produce UTF-8 so `"\xE9" === "é"`).
- **Upstream references:**
  - ECMA-262 Specification: <https://tc39.es/ecma262/>
  - TC39 Test262 Conformance Suite: <https://github.com/tc39/test262>
  - Node.js Repository: <https://github.com/nodejs/node>
