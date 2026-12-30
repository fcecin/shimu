# The `shimu` Language Guide

`shimu` is a **Lisp-1 scripting language** in the Scheme/Clojure family, designed from the ground up so a single portable POSIX `sh` script can parse and execute it identically alongside its embedded C99 twin.

If you know Scheme, Clojure, or Common Lisp, you already know 90% of `shimu`. If you don't know Lisp, you can learn the entire syntax in five minutes - there is only **one syntax rule** (prefix parentheses), a handful of runtime value types, and a small set of special forms.

> **Executable guide:** Every ```` ```shimu ```` block in this file is real, runnable code. Try:
> ```sh
> ./shimu --allow core --md docs/LANGUAGE.md
> ```
> For the exhaustive auto-generated list of all builtins, capabilities, and CLI flags, see [**DOCS.md**](DOCS.md) (or run `./shimu --spec`).

---

## 1. Why a Lisp?

`shimu` is a **single plain-text file** that runs anywhere `/bin/sh` exists (Linux, macOS, BSD, Alpine, Windows Git Bash/MSYS2/Cygwin) and also compiles itself to a native C99 binary.

S-expressions are uniquely suited for that job:
- **Zero syntax ambiguity:** No operator precedence tables, no whitespace-sensitive grammar, no shell word-splitting or glob-expansion footguns.
- **Tiny parser:** The entire lexer and recursive-descent parser fits cleanly in pure POSIX `sh` *and* strict C99 with identical ASTs.
- **First-class code-as-data:** `quote`, quasiquote (`` ` `` / `,` / `,@`), `parse`, `eval`, and `defmacro` + `gensym` come almost for free.

### Where `shimu` Differs from Classic Lisp

| Classic Lisp (Scheme / CL) | `shimu` |
| --- | --- |
| Linked cons cells (`cons`/`car`/`cdr`, dotted pairs) | **Immutable flat lists** (`list`, `nth`, `first`, `rest`, `push`, `slice`) |
| Separate function & value namespaces (Common Lisp) | **Lisp-1** (like Scheme/Clojure): functions, builtins, and values share one namespace |
| Floating-point / rational / complex numeric tower | **Signed 64-bit integers** (`-2^63 .. 2^63-1`, two's-complement wrapping `+`/`-`/`*`, trapped `/` & `%`); floats via `(math/eval ...)` or strings |
| Mutable strings, vectors, and hash tables | **Immutable values** (strings, lists, maps); mutation only via lexical `set!` |
| `{:a 1}` map literals (Clojure) | **`(map "a" 1)` constructor** - no `{...}` or `[...]` reader syntax |
| `let` vs `let*` | **`let` is always sequential** (each binding sees earlier bindings in the same `let`) |
| `call/cc` / reader macros | Not included (kept small, predictable, and C/sh-identical) |

---

## 2. Lexical Syntax & Literals

- **Expressions:** `(operator arg1 arg2 ...)` - prefix notation everywhere.
- **Comments:** `;` starts a line comment until newline. A leading `#!` shebang on line 1 is ignored so scripts can be executed directly with `#!/usr/bin/env shimu`.
- **Identifiers (symbols):** Any non-whitespace token not starting a string/number/quote, including `/`, `-`, `?`, `!`, `*`, `+`, `<`, `>`, `=`, etc. Builtins use `namespace/name` conventions (e.g., `str/split`, `list/map`, `fs/read`, `json/parse`, `cc/compile`).
- **Truthiness:** **Only `false` and `nil` are falsy.** Everything else - including `0`, `""`, empty list `()`, and empty map `(map)` - is truthy!

### Value Types (9)

Inspect any value's type with `(type x)` or predicates `nil?`, `bool?`, `int?`, `str?`, `sym?`, `list?`, `map?`, `fn?`:

| Type | Literal / Constructor | Notes |
| --- | --- | --- |
| `nil` | `nil` | Absence of value (falsy) |
| `bool` | `true`, `false` | Booleans (`false` is falsy) |
| `int` | `42`, `-7`, `0xFF`, `-0x10` | Signed 64-bit integer (decimal or `0x`/`0X` hex); parse arbitrary radices with `(to-int "ff" 16)` |
| `str` | `"hello\n\u00e9"` | Immutable, NUL-free byte string; strict escapes `\n`, `\t`, `\r`, `\"`, `\\`, `\xHH` (`01`..`FF`), `\uXXXX` (non-NUL, non-surrogate UTF-8) |
| `sym` | `'foo` | Unevaluated symbol datum |
| `list` | `(list 1 2 3)` or `'(1 2 3)` | Immutable indexed sequence; binary data is a list of byte ints `0..255` |
| `map` | `(map "a" 1 "b" 2)` | Immutable insertion-ordered map with string keys |
| `fn` | `(fn (x) ...)` or `+` | Lexical closure or first-class builtin function |
| `macro` | `(defmacro ...)` | AST-transforming compile/eval-time macro |

```shimu
(assert (= (type nil) "nil"))
(assert (= (type true) "bool"))
(assert (= (type -42) "int"))
(assert (= 0xFF 255))
(assert (= -0x10 -16))
(assert (= "caf\u00e9" "café"))
(assert (= (type "abc") "str"))
(assert (= (type 'sym) "sym"))
(assert (= (type '(1 2 3)) "list"))
(assert (= (type (map "k" 1)) "map"))
(assert (= (type +) "fn"))
(assert (and (if 0 true false) (if "" true false) (if '() true false)))
(assert (and (not nil) (not false)))
```

---

## 3. Bindings, Scope & Mutation

- **`(def name expr)`** binds `name` in the current lexical scope and returns its value.
- **`(let ((a e1) (b e2) ...) body...)`** introduces a new lexical scope where bindings are evaluated **sequentially** (so `b` can use `a`), then evaluates `body...` and returns the last expression.
- **`(set! name expr)`** mutates an *existing* lexical binding (in the current or an enclosing scope). It errors if `name` is not already bound.
- **`(defined? sym)`** returns `true` if `sym` is bound in the current lexical or global scope, `false` otherwise.
- **`(import path [prefix])`** loads a module into an isolated scope, caches it by canonical path (detecting circular imports), and returns a map of its non-`_`-prefixed top-level bindings. Resolution follows a strict **2-root calculus** with **zero fallbacks and zero environment-variable search paths**:
  - `./...` or `../...` resolves relative to `(sys/script-dir)` (or `(sys/cwd)` only in `-e`/REPL/stdin with no script file).
  - `/...` (or `X:/...` on Windows) is a literal absolute path.
  - Bare paths (`"base/lib/bgi/bgi.shimu"`, `"ext/lib.shimu"`) resolve strictly relative to `(sys/home)` (the interpreter's own home directory, derived deterministically from the executable path - `<exe-dir>` if `base/` or `ext/` is alongside, else `<exe-dir>/../share/shimu` when `<exe-dir>` ends in `/bin`).
  - Passing optional string `prefix` also binds each exported key `k` into the caller's current scope as `prefix/k` (skipping double-prefixing if `k` already starts with `prefix/`, or binding bare `k` when `prefix` is `""`). Use `(sys/home)`, `(sys/script-path)`, `(sys/script-dir)`, and `(sys/main?)` for location and entrypoint checks.

```shimu
(def counter
  (let ((n 0))
    (fn ()
      (set! n (+ n 1))
      n)))

(assert (= (list (counter) (counter) (counter)) '(1 2 3)))

; Sequential let: later bindings see earlier ones
(let ((x 10)
      (y (* x 3))
      (z (+ x y)))
  (assert (= z 40)))
```

---

## 4. Control Flow & Loops

All control-flow constructs are **expressions** that return a value:

- **`(if test then [else])`**: returns `nil` if `else` is omitted and `test` is falsy.
- **`(when test body...)`** / **`(unless test body...)`** - multi-expression single-branch guards returning `nil` when skipped.
- **`(if-let (sym expr) then [else])`** / **`(when-let (sym expr) body...)`** - evaluate `expr` once; if truthy, bind `sym` and run the truthy branch.
- **`(cond (test1 expr1) (test2 expr2) ... (else default))`**: multi-branch conditional.
- **`(case expr (datum1 body1...) (datum2 body2...) ... (else default...))`**: matches `expr` by value against **unevaluated** single-datum keys (ints, strings, symbols, booleans, etc.).
- **`(and e1 ...)`** / **`(or e1 ...)`** - short-circuiting; return the deciding operand value itself (not coerced to bool).
- **`(do e1 e2 ...)`**: evaluate expressions in sequence, return the last.
- **`(while test body...)`**: imperative loop while `test` is truthy.
- **`(for (sym seq) body...)`**: iterate over a list with a fresh lexical binding per iteration.
- **`(loop ((k v) ...) body...)`** + **`(recur next...)`** - constant-stack tail-recursive loop with a fresh lexical environment per iteration (works in C, POSIX `sh`, and Browser JS without hitting recursion limits). `(recur next...)` also works directly inside `fn`/`defn` to rebind the function's parameters cleanly.
- **`(break [val])`** / **`(continue)`** / **`(return [val])`** - structured early exit from enclosing loops (`while`/`for`/`loop`) or functions (`fn`/`defn`); bypasses `try`/`catch` cleanly.
- **N-ary comparisons:** `=`, `<`, `<=`, `>`, `>=` accept 2 or more arguments (e.g., `(<= 0 x 100)`, `(= a b c)`).

```shimu
(defn classify (n)
  (cond
    ((< n 0) "negative")
    ((= n 0) "zero")
    (else    "positive")))

(defn http-text (code)
  (case code
    (200 "OK")
    (404 "Not Found")
    (else "Other")))

(assert (= (classify -5) "negative"))
(assert (= (http-text 404) "Not Found"))
(assert (= (or nil false "fallback") "fallback"))
(assert (= (and 1 2 3) 3))

(let ((i 0) (acc 0))
  (while (< i 5)
    (set! acc (+ acc i))
    (set! i (+ i 1)))
  (assert (= acc 10)))

(assert (= (if-let (v (get (map "k" 99) "k")) (+ v 1) 0) 100))
(assert (<= 0 42 100))
(assert (and (defined? classify) (not (defined? no-such-sym))))

(let ((s 0))
  (for (x '(1 2 3 4 5))
    (when (= x 3) (continue))
    (when (= x 5) (break))
    (set! s (+ s x)))
  (assert (= s 7)))

(assert (= (loop ((i 0) (acc 0))
             (if (>= i 10) acc (recur (+ i 1) (+ acc i))))
           45))
```

---

## 5. Functions, Closures & Variadics

- **`(fn (p1 p2 ...) body...)`** creates an anonymous lexical closure.
- **`(defn name (p1 p2 ...) body...)`** is shorthand for `(def name (fn (p1 p2 ...) body...))`.
- **Variadic parameters:** Place `& rest` at the end of a parameter list to collect remaining arguments into a list.
- **Builtins are first-class:** You can pass `+`, `str/upper`, `get`, etc. directly to `list/map`, `list/filter`, `list/reduce`, and `apply`. Inspect any function's arity with `(fn/arity f)`.

```shimu
(defn sum-with-label (label & nums)
  (str label "=" (list/reduce + 0 nums)))

(assert (= (sum-with-label "total" 10 20 30) "total=60"))
(assert (= (get (fn/arity sum-with-label) "min") 1))
(assert (= (get (fn/arity sum-with-label) "variadic") true))
(assert (= (apply + '(1 2 3 4)) 10))
(assert (= (list/map str/upper '("a" "b")) '("A" "B")))
```

---

## 6. Immutable Data Structures & Pipelines

Lists, maps, and strings are **immutable**. Operations like `push`, `assoc`, `dissoc`, `assoc-in`, and `update-in` return new values without modifying the original.

### Lists
- Construct with `(list 1 2 3)` or quoted `'(1 2 3)` (quoted lists do not evaluate elements).
- Access with `(len xs)`, `(nth xs i)` (negative indices count from the end!), `(first xs)`, `(rest xs)`, `(list/last xs)`.
- Transform with `push`, `concat`, `list/map`, `list/filter`, `list/reject`, `list/reduce`, `list/sort`, `list/sort-by`, `list/sort-with`, `list/reverse`, `list/take`, `list/drop`.

### Maps
- Construct with `(map "key1" val1 "key2" val2)`. Non-string keys are stringified via `to-str`; insertion order is preserved (including in `json/encode`).
- Access with `(get m "key" [default])`, `(has? m "key")`, `(keys m)`, `(vals m)`, `(entries m)`.
- Update with `(assoc m k v ...)` (one or more key-value pairs), `(dissoc m k)`, `(map/merge m1 m2)`, `(list/set xs idx val)`, and nested path helpers `get-in`, `assoc-in`, `update-in`.

### Threading Pipelines (`->` and `->>`)
- **`->`** ("thread-first") inserts the previous result as the **first** argument of each step - ideal for maps and strings (`assoc`, `str/trim`, `str/replace`).
- **`->>`** ("thread-last") inserts the previous result as the **last** argument of each step - ideal for list pipelines (`list/map`, `list/filter`, `list/reduce`).

```shimu
(def user
  (-> (map "name" "  ada  " "roles" '("user"))
      (update "name" str/trim)
      (assoc "active" true)))

(assert (= (get user "name") "ada"))
(assert (= (get user "active") true))

(def sum-even-squares
  (->> (range 1 7)
       (list/filter (fn (n) (= (% n 2) 0)))
       (list/map (fn (n) (* n n)))
       (list/reduce + 0)))

(assert (= sum-even-squares 56))
```

---

## 7. Strings, UTF-8 & Binary Bytes

Understanding the split between **byte strings**, **UTF-8 codepoints**, and **byte lists** prevents almost every encoding bug:

1. **Strings (`str`)** are NUL-free byte sequences. Core `str/len`, `str/slice`, `str/index-of`, and `str/split` operate on **bytes** (fast, binary-predictable, identical in C and POSIX `sh`), while `str/chars` splits by UTF-8 codepoint (identical to `utf8/chars`).
2. **Unicode text (`utf8/*`)** uses strict RFC 3629 codepoint primitives: `utf8/valid?`, `utf8/len`, `utf8/chars`, `utf8/slice`, `utf8/codepoints`, `utf8/from-codepoints` (plus `ansi/width` for terminal cell width).
3. **Binary data (including NUL bytes `0x00`)** is represented as a **list of integers `0..255`** (stored transparently as packed bytes in the native C runtime): `fs/read-bytes` (with optional `offset` and `max-len`), `fs/write-bytes`, `io/write-stderr-bytes`, `bytes/pack-le`, `bytes/unpack-le`, `bytes/pack-be`, `bytes/unpack-be`, `hex/encode-bytes`, `b64/encode-bytes`, `gzip/compress`, `zip/create`, `audio/wav-encode`, `cc/compile`.

```shimu
; Byte length vs UTF-8 codepoint length
(def s "café")
(assert (= (str/len s) 5))
(assert (= (utf8/len s) 4))
(assert (= (str/chars s) '("c" "a" "f" "é")))
(assert (= (utf8/slice s 0 3) "caf"))

; Binary packing (NUL-safe list of 0..255 ints)
(def packed (bytes/pack-be 16909060 4))
(assert (= packed '(1 2 3 4)))
(assert (= (bytes/unpack-be packed) 16909060))
```

---

## 8. Error Handling (`try` / `catch` / `finally` / `error`)

Any runtime error - including user errors raised with `(error "message")`, division by zero, out-of-bounds `nth`, JSON parse errors, or denied capabilities - can be caught with `try`/`catch`, and cleanup blocks can be guaranteed with `(finally cleanup...)` (alone or paired with `catch`, even across errors or `return`/`break`/`continue`). The `catch` symbol is bound to the error message **string**.

```shimu
(defn safe-div (a b)
  (try
    (/ a b)
    (catch err
      (map "error" err))))

(assert (= (safe-div 10 2) 5))
(assert (str/contains? (get (safe-div 10 0) "error") "zero"))

(let ((tmp (fs/mktemp "demo_")))
  (try
    (fs/write tmp "work")
    (finally
      (fs/rm tmp))))
```

---

## 9. Macros, Quasiquote & Metaprogramming

`shimu` supports full Lisp macros via `defmacro`, template syntax via quasiquote, and hygienic symbol generation via `gensym`:

- **`'x`** = `(quote x)` - returns the AST datum `x` unevaluated.
- **`` `x ``** = `(quasiquote x)` - like `quote`, except:
  - **`,expr`** (`unquote`) evaluates `expr` and inserts its value.
  - **`,@expr`** (`unquote-splicing`) evaluates `expr` (must be a list) and splices its elements into the surrounding list.
- **`(defmacro name (params...) body...)`** receives its argument **ASTs unevaluated** and returns a new AST form that is immediately evaluated in the caller's scope.
- **`(gensym [prefix])`** creates a unique symbol to avoid variable capture inside macros.
- **`(macroexpand form)`**, **`(parse src)`**, and **`(eval form)`** let you inspect expansions or build embedded DSLs.

```shimu
(defmacro with-timing (label & body)
  (let ((t0 (gensym "t0"))
        (res (gensym "res")))
    `(let ((,t0 (sys/mono-ms))
           (,res (do ,@body)))
       (map "label" ,label
            "value" ,res
            "elapsed_ms" (- (sys/mono-ms) ,t0)))))

(def r (with-timing "sum" (+ 20 22)))
(assert (= (get r "label") "sum"))
(assert (= (get r "value") 42))
(assert (>= (get r "elapsed_ms") 0))

; Bounded loop macro in userland (zero runtime overhead when unused)
(defmacro safe-while (limit cond-expr & body)
  (let ((n (gensym "n"))
        (lim (gensym "lim")))
    `(let ((,n 0) (,lim ,limit))
       (while ,cond-expr
         (when (>= ,n ,lim)
           (error (str "safe-while: exceeded " ,lim " iterations")))
         (set! ,n (+ ,n 1))
         ,@body))))

(let ((i 0))
  (safe-while 10 (< i 4) (set! i (+ i 1)))
  (assert (= i 4)))
(assert (str/contains?
  (try (safe-while 3 true nil) (catch e e))
  "exceeded 3 iterations"))
```

---

## 10. Capabilities, Sandboxing & Dual Runtimes

Every builtin belongs to a named capability (`core` plus host/system capabilities like `fs-read`, `fs-write`, `exec`, `net`, `http`, `c-compiler`, `audio`, `gui`, etc.).

- **`core`** is always on and requires **zero external host commands** - it runs even under `env -i PATH="" /bin/sh ./shimu --pure-sh`. That includes JSON/TOML/XML/CSV/INI/dotenv, SHA-1/256/512, HMAC, ChaCha20-Poly1305, Ed25519, tar, gzip, PKZIP, PEG grammars, mini Datalog, SemVer, CIDR, ANSI/SVG/TTY, WAV audio synthesis, 2D framebuffer rasterizer (`gfx/fb`), and the Stage-0 C0 compiler (`cc/compile`).
- **Monotonic sandboxing:** `--allow cap1,cap2` restricts to `core` plus listed caps (`--allow ""` = core-only); `--deny cap` always wins over `--allow`; `--fs-root DIR` jails host path operations; `--trace-effects FILE` logs every permitted host effect as JSONL.
- **Dual runtimes:** `./shimu` runs in POSIX `sh` (`--pure-sh`), and delegates to its compiled native C99 twin after `./shimu --install` or `(self/compile)`. Both runtimes share identical semantics.

```shimu
; Introspect runtime and active sandbox capabilities cleanly inside any script
(assert (sys/cap? "core"))
(assert (or (= (sys/runtime) "c") (= (sys/runtime) "sh")))
(assert (> (len (keys (get (sys/spec) "functions"))) 350)) ; active builtins in current sandbox
```

---

## 11. Common Gotchas for Newcomers

1. **`0`, `""`, and `()` are truthy.** Only `false` and `nil` are falsy. Check emptiness with `(empty? xs)` or `(str/blank? s)`.
2. **Integers only in core arithmetic.** `(/ 7 2)` is `3` (truncating toward zero). `json/parse` decodes non-integer JSON numbers (like `3.14`) as strings so precision is never silently lost. Use `(math/eval "3.14 * 2")` (requires `math-float` cap) or fixed-point integers in pure core.
3. **No `{...}` or `[...]` syntax.** Use `(map "a" 1)` for maps and `(list 1 2)` / `'(1 2)` for lists.
4. **Deep equality uses `=`.** `(= '(1 (map "a" 2)) (list 1 (map "a" 2)))` is `true` - works across numbers, strings, lists, and maps.
5. **No silent shell interpolation.** `(proc/run (list "echo" "$HOME" "*"))` passes literal argv directly to the child process with zero shell expansion.
6. **Pure-sh speed vs C speed.** On `--pure-sh`, tight loops doing thousands of iterations (especially repeated `push` copying immutable lists) are much slower than on the native C runtime (~100x–900x faster). Prefer built-in C/sh primitives (`list/map`, `str/join`, `peg/parse`, `datalog/query`, `cc/exec`) over character-by-character Lisp loops when portability on `--pure-sh` matters.
7. **Script arguments:** `(sys/args)` returns the arguments passed *after* the script filename (index `0` is the first user argument, not the script path).
8. **Regular expressions are POSIX ERE.** Write `[0-9]`, `[[:space:]]` and `[[:alnum:]_]`. POSIX does not define `\d`, `\s` and `\w`, and their result is different on each platform.

---

## 12. Where to Go Next

- [**DOCS.md**](DOCS.md): Complete auto-generated reference for all builtins, special forms, capabilities, and CLI flags.
- **`./shimu --repl`**: Interactive multi-line REPL with automatic paren balancing and `:help` / `:caps` / `:env` commands.
- **`./shimu --spec`**: One-shot JSON manifest of the entire language + live host capabilities.
- **`base/`**, **`ext/`**, and **`examples/`** - Bundled first-party libraries/VMs/languages, external tool/compiler extensions, and runnable demos.

```shimu
(println "LANGUAGE.md self-check OK (" (sys/runtime) ")")
```
