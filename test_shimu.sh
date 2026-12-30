#!/bin/sh
# Comprehensive portability, capability-scaling, sandboxing, and sh-vs-C parity test suite for shimu
set -eu

DIR=$(cd "$(dirname "$0")" && pwd)
SHIMU="$DIR/shimu"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/shimu_test.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

PASS=0
FAIL=0

assert_eq() {
  _label=$1
  _got=$2
  _want=$3
  if [ "$_got" = "$_want" ]; then
    PASS=$((PASS + 1))
  else
    FAIL=$((FAIL + 1))
    printf 'FAIL [%s]:\n  got : [%s]\n  want: [%s]\n' "$_label" "$_got" "$_want" >&2
  fi
}

assert_contains() {
  _label=$1
  _got=$2
  _sub=$3
  case $_got in
  *"$_sub"*) PASS=$((PASS + 1)) ;;
  *)
    FAIL=$((FAIL + 1))
    printf 'FAIL [%s]:\n  got     : [%s]\n  missing : [%s]\n' "$_label" "$_got" "$_sub" >&2
    ;;
  esac
}

# Core language program exercising lexer, shebang, parser line numbers,
# special forms (incl. cond), closures, variadics, loops, lists, maps, strings,
# glob-safety, JSON encode+parse (incl. surrogate pairs & fn error), paths,
# markdown extraction, FS, load, OS/time, eval/parse, try/catch
cat > "$TMP/helper_lib.shimu" <<'EOF'
#!/usr/bin/env shimu
(defn triple (x) (* x 3))
EOF

cat > "$TMP/core_suite.shimu" <<'EOF'
#!/usr/bin/env shimu
; Comments and whitespace handling
(def results (list))
(defn check (name got want)
  (if (!= got want)
    (error (str "mismatch in " name ": got=" (repr got) " want=" (repr want)))
    (set! results (push results name))))

; Arithmetic, min/max & Comparisons (int + str)
(check "arith" (+ 1 2 3 (* 4 5) (- 10 3) (/ 20 4) (% 17 5)) 40)
(check "unary-neg" (- 42) -42)
(check "min-max" (list (min 9 2 7 -3 5) (max 9 2 7 -3 5)) '(-3 9))
(check "cmp-int" (list (< 1 2) (<= 2 2) (> 3 2) (>= 2 3) (= 5 5) (!= 5 6))
                 '(true true true false true true))
(check "cmp-str" (list (< "apple" "banana") (> "zeta" "alpha") (<= "a" "a") (>= "a" "b") (str/compare "abc" "abd") (str/compare "z" "z"))
                 '(true true true false -1 0))
(check "div0" (try (/ 1 0) (catch e (str/contains? e "zero"))) true)

; Truthiness, Short-circuit & cond
(check "truthy" (list (not nil) (not false) (not 0) (not "") (not '()))
                '(true true false false false))
(check "and-or" (list (and 1 2 3) (and 1 false (error "no")) (or nil false 99 (error "no")))
                '(3 false 99))
(check "cond"
  (list (cond ((= 1 2) "no") ((= 2 2) "yes") (else "other"))
        (cond ((= 1 2) "no") (else "fallback"))
        (cond ((= 1 2) "no")))
  '("yes" "fallback" nil))

; Let, Closures, Mutation, Lexical Shadowing
(defn make-counter (start)
  (let ((n start))
    (fn () (set! n (+ n 1)) n)))
(def c1 (make-counter 10))
(def c2 (make-counter 100))
(check "closures" (list (c1) (c1) (c2) (c1)) '(11 12 101 13))

; Variadic functions & apply
(defn sum-all (first-x & rest-xs)
  (+ first-x (apply + rest-xs)))
(check "variadic" (sum-all 10 1 2 3 4) 20)

; While loop & Recursion
(check "while"
  (let ((i 0) (s 0))
    (while (< i 10)
      (set! s (+ s i))
      (set! i (+ i 1)))
    s)
  45)
(defn fib (n) (if (<= n 1) n (+ (fib (- n 1)) (fib (- n 2)))))
(check "fib10" (fib 10) 55)

; Strings (including glob metacharacters, case, index-of, lines, escapes)
(check "str-ops"
  (list (str/len "hello")
        (str/slice "abcdef" 1 4)
        (str/slice "abcdef" -3)
        (str/contains? "a[b]*c" "[b]*")
        (str/starts-with? "shimu" "shi")
        (str/ends-with? "shimu" "mu")
        (str/replace "x*y?[z]x*y" "x*y" "OK")
        (str/join (str/split "a,b,c" ",") "-")
        (str/trim "  hi\t\n ")
        (str/lower "HeLLo-123!")
        (str/upper "HeLLo-123!")
        (str/index-of "hello world" "world")
        (str/index-of "hello" "xyz"))
  '(5 "bcd" "def" true true true "OK?[z]OK" "a-b-c" "hi" "hello-123!" "HELLO-123!" 6 -1))
(check "str-lines"
  (list (str/lines "") (str/lines "a\nb\n") (str/lines "a\r\nb\r\nc"))
  '(() ("a" "b") ("a" "b" "c")))
(check "str-escapes" (str/len "a\nb\tc\"\\") 7)

; Lists & Higher-order (incl. reduce, sort, sort-by, reverse, take, drop, contains?)
(check "lists"
  (let ((xs (range 1 6)))
    (list (len xs) (first xs) (rest xs) (nth xs -1)
          (concat '(1 2) '(3 4))
          (list/map (fn (x) (* x 2)) xs)
          (list/filter (fn (x) (= (% x 2) 1)) xs)
          (list/reduce + 0 xs)
          (list/reverse '(1 2 3))
          (list/take xs 3)
          (list/drop xs 3)
          (list/contains? xs 4)
          (list/contains? xs 99)))
  '(5 1 (2 3 4 5) 5 (1 2 3 4) (2 4 6 8 10) (1 3 5) 15 (3 2 1) (1 2 3) (4 5) true false))
(check "list-sort"
  (list (list/sort '(3 1 4 1 5 9 2))
        (list/sort '("pear" "apple" "banana"))
        (list/map (fn (m) (get m "k"))
                  (list/sort-by (fn (m) (get m "v"))
                                (list (map "k" "b" "v" 2) (map "k" "a" "v" 1) (map "k" "c" "v" 2)))))
  '((1 1 2 3 4 5 9) ("apple" "banana" "pear") ("a" "b" "c")))

; Maps & Immutability (incl. dissoc, vals, entries, map/merge)
(check "maps"
  (let ((m1 (map "a" 1 "b" "two"))
        (m2 (assoc m1 "c" true))
        (m3 (dissoc m2 "b"))
        (m4 (map/merge (map "x" 1 "y" 2) (map "y" 20 "z" 30))))
    (list (get m1 "a") (get m1 "missing" "def") (has? m1 "c") (has? m2 "c")
          (len m1) (len m2) (= m1 (map "b" "two" "a" 1))
          (has? m3 "b") (vals (map "p" 10 "q" 20)) (entries (map "k" 7))
          (get m4 "x") (get m4 "y") (get m4 "z")))
  '(1 "def" false true 2 3 true false (10 20) (("k" 7)) 1 20 30))

; Paths & Markdown block extraction (pure core!)
(check "paths"
  (list (path/join "a" "b" "c.txt") (path/join "/a/" "b/") (path/join "a" "/abs")
        (path/dirname "/a/b/c.txt") (path/dirname "solo.txt") (path/dirname "/")
        (path/basename "/a/b/c.txt") (path/basename "/a/b/"))
  '("a/b/c.txt" "/a/b/" "/abs" "/a/b" "." "/" "c.txt" "b"))
(check "md-blocks"
  (md/blocks "# Title\n```sh\necho ignore\n```\n```shimu\n(+ 1 2)\n```\n```shimu\n(* 3 4)\n```\n")
  '("(+ 1 2)\n" "(* 3 4)\n"))

; Types & Conversions
(check "types"
  (list (type nil) (type true) (type 7) (type "s") (type 'x) (type '(1)) (type (map)) (type +)
        (to-int " -42 ") (to-str 123))
  '("nil" "bool" "int" "str" "sym" "list" "map" "fn" -42 "123"))

; Pure-core JSON encode & parse (incl. UTF-16 surrogate pair emoji & fn error!)
(def jraw "{\"n\":-42,\"pi\":3.14,\"ok\":true,\"nilv\":null,\"emoji\":\"\\uD83D\\uDE00\",\"arr\":[1,\"a\\nb\\/\\u0041\\u00e9\",{},[]]}")
(def jval (json/parse jraw))
(check "json-parse"
  (list (get jval "n")
        (get jval "pi")
        (get jval "ok")
        (get jval "nilv")
        (get jval "emoji")
        (nth (get jval "arr") 0)
        (nth (get jval "arr") 1)
        (len (nth (get jval "arr") 2))
        (len (nth (get jval "arr") 3)))
  '(-42 "3.14" true nil "😀" 1 "a\nb/Aé" 0 0))
(check "json-roundtrip"
  (json/parse (json/encode (map "k" '(1 "x\"y" true false nil) "m" (map "z" 0))))
  (map "k" '(1 "x\"y" true false nil) "m" (map "z" 0)))
(check "json-errors"
  (list (try (json/parse "[1,]") (catch e (str/contains? e "json/parse")))
        (try (json/parse "123 extra") (catch e (str/contains? e "trailing")))
        (try (json/parse "01") (catch e (str/contains? e "json/parse")))
        (try (json/parse "\"unterminated") (catch e (str/contains? e "unterminated")))
        (try (json/encode (fn (x) x)) (catch e (str/contains? e "cannot encode fn"))))
  '(true true true true true))

; Parse line numbers & Meta eval
(check "meta" (eval (first (parse "(+ 20 22)"))) 42)
(check "parse-line" (try (parse "1\n2\n(+ 1 2") (catch e (str/contains? e "line 3"))) true)

; Pure-core FS, append, stat, dir?/file?, load & CLI args
(def tmpfile (nth (sys/args) 0))
(def libfile (nth (sys/args) 1))
(fs/write tmpfile "line1\n")
(fs/append tmpfile "line2")
(load libfile)
(def st (fs/stat tmpfile))
(check "fs-core"
  (list (fs/exists? tmpfile) (fs/file? tmpfile) (fs/dir? tmpfile)
        (fs/read tmpfile) (get st "exists") (get st "type") (get st "size")
        (triple 14))
  '(true true false "line1\nline2" true "file" 11 42))

; Introspection & OS
(check "caps-core"
  (list (sys/cap? "core") (has? (sys/api) "core") (get (sys/spec) "name")
        (> (str/len (sys/cwd)) 0) (> (str/len (sys/os)) 0))
  '(true true "shimu" true true))

(println (str "CORE_OK:" (len results) ":" (sys/runtime)))
EOF

# Capability API suite (full host PATH, including quoting-free proc/run & error regressions)
cat > "$TMP/caps_suite.shimu" <<'EOF'
(def dir (nth (sys/args) 0))
(fs/mkdir (str dir "/sub"))
(fs/write (str dir "/sub/z.txt") "z")
(fs/write (str dir "/sub/a.txt") "a")
(fs/write (str dir "/sub/hello.txt") "world")

; Quoting-free proc/run: metachars verbatim, stdin, cwd, env, separate stdout/stderr
(def pr1 (proc/run '("sh" "-c" "printf '%s|%s|%s' \"$1\" \"$MY_VAR\" \"$(pwd)\"; printf 'ERR:%s' \"$2\" >&2; cat" "_" "$NO_EXPAND; 'q' *glob*" "stderr_msg")
                   (map "stdin" "|STDIN" "cwd" (str dir "/sub") "env" (map "MY_VAR" "env_ok"))))
(def pr_rc (proc/run '("sh" "-c" "exit 7")))
(def pr_bad_env (try (proc/run '("true") (map "env" (map "BAD=KEY" "1"))) (catch e (str/contains? e "invalid env"))))

(def out (map
  "exec"      (get (sh/exec "printf shimu_exec") "out")
  "proc_c"    (get pr1 "code")
  "proc_o"    (str/contains? (get pr1 "out") "$NO_EXPAND; 'q' *glob*|env_ok|")
  "proc_s"    (str/ends-with? (get pr1 "out") "/sub|STDIN")
  "proc_e"    (get pr1 "err")
  "proc_7"    (get pr_rc "code")
  "proc_benv" pr_bad_env
  "math"      (math/eval "sqrt(81) + 0.25")
  "json"      (json/query "{\"k\":[10,20,30]}" ".k[2]")
  "rem"       (re/match? "^[a-z]+[0-9]+$" "abc99")
  "rem_bad"   (try (re/match? "[" "a") (catch e (str/contains? e "invalid regex")))
  "rer"       (re/replace "[0-9]+" "X" "id=123,n=45")
  "sha"       (hash/sha256 "hello")
  "sha_empty" (hash/sha256 "")
  "b64"       (b64/decode (b64/encode "portable-sh"))
  "b64_empty" (b64/encode "")
  "b64_bad"   (try (b64/decode "!!!") (catch e (str/contains? e "invalid base64")))
  "fslist"    (fs/list (str dir "/sub"))
  "time_ok"   (> (sys/time) 1700000000)
  "rm"        (do (fs/rm (str dir "/sub")) (fs/exists? (str dir "/sub")))))
(println (json/encode out))
EOF

printf '=== 0. Amalgamation freshness & syntax checks ===\n'
if "$DIR/build.sh" --check; then
  PASS=$((PASS + 1))
else
  FAIL=$((FAIL + 1))
  printf 'FAIL [build.sh --check]: shimu is out of sync with src/\n' >&2
fi

for _sf in "$DIR/src/sh/"*.sh; do
  if sh -n "$_sf"; then
    PASS=$((PASS + 1))
  else
    FAIL=$((FAIL + 1))
    printf 'FAIL [sh -n %s]\n' "$_sf" >&2
  fi
done

if command -v cc >/dev/null 2>&1; then
  "$DIR/build.sh" --emit-c "$TMP/amalg_check.c"
  if cc -Wall -Wextra -Wpedantic -Werror -O2 -std=c99 -D_POSIX_C_SOURCE=200809L -fsyntax-only "$TMP/amalg_check.c"; then
    PASS=$((PASS + 1))
  else
    FAIL=$((FAIL + 1))
    printf 'FAIL [cc -Wall -Wextra -Wpedantic -Werror on src/c/*.c]\n' >&2
  fi
  printf 'static const unsigned char SHIMU_SELF_C[] = { 0 };\n' > "$TMP/shimu_embedded_src.h"
  if cc -Wall -Wextra -Wpedantic -Werror -O2 -std=c99 -D_POSIX_C_SOURCE=200809L -DSHIMU_HAS_EMBEDDED_SRC "-I$TMP" -fsyntax-only "$TMP/amalg_check.c"; then
    PASS=$((PASS + 1))
  else
    FAIL=$((FAIL + 1))
    printf 'FAIL [cc -Werror with -DSHIMU_HAS_EMBEDDED_SRC on src/c/*.c]\n' >&2
  fi
fi

printf '=== 1. Multi-shell pure POSIX sh core suite ===\n'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got=$($shbin "$SHIMU" --pure-sh "$TMP/core_suite.shimu" "$TMP/f_sh.txt" "$TMP/helper_lib.shimu")
  assert_eq "core ($shbin)" "$got" "CORE_OK:29:sh"
done

printf '=== 2. Zero-dependency empty PATH degradation test ===\n'
got=$(env -i PATH="" /usr/bin/dash "$SHIMU" --pure-sh "$TMP/core_suite.shimu" "$TMP/f_empty.txt" "$TMP/helper_lib.shimu")
assert_eq "empty PATH core suite" "$got" "CORE_OK:29:sh"

got=$(env -i PATH="" /usr/bin/dash "$SHIMU" --pure-sh -p '
  (list (sys/cap? "core") (sys/cap? "c-compiler") (sys/cap? "http") (sys/cap? "math-float")
        (try (http/get "http://example.com") (catch e e)))
')
assert_eq "empty PATH cap degradation" "$got" '(true false false false "capability unavailable: http")'

printf '=== 3. Progressive capability scaling (PATH with only awk) ===\n'
mkdir -p "$TMP/awk_only"
ln -s "$(command -v awk)" "$TMP/awk_only/awk"
got=$(env -i PATH="$TMP/awk_only" /usr/bin/dash "$SHIMU" --pure-sh -p '
  (list (sys/cap? "math-float") (sys/cap? "regex") (sys/cap? "c-compiler") (sys/cap? "http") (sys/cap? "crypto-hash") (sys/cap? "base64")
        (math/eval "2.5 * 4") (re/match? "^ab+$" "abbb"))
')
assert_eq "awk-only PATH scaling" "$got" '(true true false false true true "10" true)'

printf '=== 4. Self-compilation (sh -> C1 -> C2), auto-delegation & stale-id guard ===\n'
C1="$TMP/bin/shimu-native"
C2="$TMP/bin/shimu-c2"
res=$("$SHIMU" --pure-sh -p "(let ((r (self/install \"$C1\"))) (list (get r \"ok\") (get r \"verified\") (get r \"runtime\")))")
assert_eq "sh self/install -> C1" "$res" '(true true "c")'

got=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" -p '(sys/runtime)')
assert_eq "auto-delegation to native C" "$got" '"c"'

got=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" --pure-sh -p '(sys/runtime)')
assert_eq "--pure-sh bypasses native C" "$got" '"sh"'

# C binary invoked directly with --pure-sh must fail cleanly with exit 2
set +e
"$C1" --pure-sh -p '1' >/dev/null 2>&1
rc_c_psh=$?
set -e
assert_eq "shimu-native --pure-sh exits 2" "$rc_c_psh" "2"

# Stale build-id check: non-interactive must fail loudly (exit 2, no silent fallback);
# interactive PTY prompt supports [1] recompile, [2] remove+sh, [3] sh once, [?] explain, [q] abort
orig_id=$(cat "${C1}.id")
printf 'stale-000\n' > "${C1}.id"
set +e
stale_err=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" -p '(sys/runtime)' 2>&1)
stale_rc=$?
set -e
assert_eq "stale build-id non-interactive exits 2 (no silent fallback)" "$stale_rc" "2"
assert_contains "stale build-id non-interactive prints diagnostic" "$stale_err" "stale native binary"
got=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" --pure-sh -p '(sys/runtime)')
assert_eq "stale build-id bypassed by --pure-sh" "$got" '"sh"'
if command -v python3 >/dev/null 2>&1; then
  stale_pty_out=$(python3 - "$SHIMU" "$C1" <<'PY'
import os, pty, select, subprocess, sys, time
shimu, c1 = sys.argv[1], sys.argv[2]
def run_pty(inputs, bin_path):
    m, s = pty.openpty()
    env = dict(os.environ, SHIMU_NATIVE_BIN=bin_path)
    p = subprocess.Popen([shimu, "-p", "(sys/runtime)"], stdin=s, stdout=s, stderr=s, env=env, close_fds=True)
    os.close(s)
    buf = b""
    idx = 0
    deadline = time.time() + 40
    while time.time() < deadline:
        r, _, _ = select.select([m], [], [], 0.2)
        if r:
            try:
                chunk = os.read(m, 4096)
                if not chunk: break
                buf += chunk
            except OSError:
                break
        if idx < len(inputs) and b"Choice [1/2/3/?/q]:" in buf:
            os.write(m, (inputs[idx] + "\n").encode())
            idx += 1
            if idx < len(inputs):
                buf = buf.replace(b"Choice [1/2/3/?/q]:", b"PROMPTED:", 1)
        if p.poll() is not None:
            while True:
                r2, _, _ = select.select([m], [], [], 0.05)
                if not r2: break
                try:
                    c = os.read(m, 4096)
                    if not c: break
                    buf += c
                except OSError:
                    break
            break
    os.close(m)
    return p.wait(), buf.decode("utf-8", "replace")

rc_q, out_q = run_pty(["?", "q"], c1)
rc_3, out_3 = run_pty(["3"], c1)
c1_copy = c1 + "_del"
import shutil
shutil.copy2(c1, c1_copy)
shutil.copy2(c1 + ".id", c1_copy + ".id")
rc_2, out_2 = run_pty(["2"], c1_copy)
del_ok = (not os.path.exists(c1_copy)) and (not os.path.exists(c1_copy + ".id"))
c1_rec = c1 + "_rec"
shutil.copy2(c1, c1_rec)
shutil.copy2(c1 + ".id", c1_rec + ".id")
rc_1, out_1 = run_pty(["1"], c1_rec)
rec_run = subprocess.check_output([shimu, "-p", "(sys/runtime)"], env=dict(os.environ, SHIMU_NATIVE_BIN=c1_rec), text=True).strip()
print(f"Q={rc_q}:{'Why this happened' in out_q}:{'aborted' in out_q} "
      f"3={rc_3}:{'\"sh\"' in out_3} "
      f"2={rc_2}:{del_ok}:{'\"sh\"' in out_2} "
      f"1={rc_1}:{'Please run your command again.' in out_1}:{rec_run}")
PY
)
  assert_eq "stale build-id interactive PTY expert prompt (1/2/3/?/q)" "$stale_pty_out" 'Q=1:True:True 3=0:True 2=0:True:True 1=0:True:"c"'
fi
printf '%s\n' "$orig_id" > "${C1}.id"
got=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" -p '(sys/runtime)')
assert_eq "restored build-id delegates to c" "$got" '"c"'

got=$("$C1" "$TMP/core_suite.shimu" "$TMP/f_c.txt" "$TMP/helper_lib.shimu")
assert_eq "core suite on native C1" "$got" "CORE_OK:29:c"

res2=$("$C1" -p "(let ((r (self/compile \"$C2\"))) (list (get r \"ok\") (get r \"verified\")))")
assert_eq "C1 self/compile -> C2" "$res2" '(true true)'

got2=$("$C2" -p '(list (sys/runtime) (> (str/len (self/emit-c)) 10000))')
assert_eq "C2 runtime & self-source intact" "$got2" '("c" true)'

printf '=== 5. Full capability API, proc/run & empty-stdin C regression parity ===\n'
# Feed "WRONG" on stdin while calling (hash/sha256 "") and (b64/encode "") to prove empty stdin never leaks!
caps_sh=$(printf 'WRONG' | "$SHIMU" --pure-sh "$TMP/caps_suite.shimu" "$TMP/cap_sh")
caps_c=$(printf 'WRONG' | "$C1" "$TMP/caps_suite.shimu" "$TMP/cap_c")
want_caps='{"exec":"shimu_exec","proc_c":0,"proc_o":true,"proc_s":true,"proc_e":"ERR:stderr_msg","proc_7":7,"proc_benv":true,"math":"9.25","json":"30","rem":true,"rem_bad":true,"rer":"id=X,n=X","sha":"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824","sha_empty":"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","b64":"portable-sh","b64_empty":"","b64_bad":true,"fslist":["a.txt","hello.txt","z.txt"],"time_ok":true,"rm":false}'
assert_eq "capability APIs + proc/run (sh)" "$caps_sh" "$want_caps"
assert_eq "capability APIs + proc/run (c)"  "$caps_c"  "$want_caps"

printf '=== 6. Capability sandboxing (--allow / --deny) & fs/list under fs-read ===\n'
mkdir -p "$TMP/ro_dir"
printf 'secret-data' > "$TMP/ro_dir/readable.txt"
SB_TEST="
  (list
    (sys/cap? \"core\")
    (sys/cap? \"fs-read\")
    (sys/cap? \"fs-write\")
    (sys/cap? \"exec\")
    (fs/list \"$TMP/ro_dir\")
    (try (fs/read \"$TMP/ro_dir/readable.txt\") (catch e e))
    (try (fs/write \"$TMP/nope.txt\" \"x\") (catch e e))
    (try (fs/mkdir \"$TMP/nope_d\") (catch e e))
    (try (proc/run '(\"true\")) (catch e e))
    (try (self/compile \"$TMP/nope_bin\") (catch e e))
    (get (json/parse \"{\\\"ok\\\":42}\") \"ok\"))
"
want_ro='(true true false false ("readable.txt") "secret-data" "capability denied: fs-write" "capability denied: fs-write" "capability denied: exec" "capability denied: c-compiler" 42)'
got_sb_sh=$("$SHIMU" --pure-sh --allow fs-read -p "$SB_TEST")
got_sb_c=$("$C1" --allow fs-read -p "$SB_TEST")
got_sb_auto=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" --allow fs-read -p "$SB_TEST")
assert_eq "sandbox --allow fs-read incl fs/list (sh)" "$got_sb_sh"   "$want_ro"
assert_eq "sandbox --allow fs-read incl fs/list (c)"  "$got_sb_c"    "$want_ro"
assert_eq "sandbox --allow forwarded (c)"             "$got_sb_auto" "$want_ro"

# --allow "" must fail closed (only core allowed; fs-read and fs-rich both false!)
got_emp_sh=$("$SHIMU" --pure-sh --allow "" -p '(list (sys/cap? "core") (sys/cap? "fs-read") (sys/cap? "fs-rich") (try (fs/exists? "/") (catch e e)))')
got_emp_c=$("$C1" --allow "" -p '(list (sys/cap? "core") (sys/cap? "fs-read") (sys/cap? "fs-rich") (try (fs/exists? "/") (catch e e)))')
assert_eq "--allow \"\" fails closed (sh)" "$got_emp_sh" '(true false false "capability denied: fs-read")'
assert_eq "--allow \"\" fails closed (c)"  "$got_emp_c"  '(true false false "capability denied: fs-read")'

# --allow core hides fs-rich too
got_core_sh=$("$SHIMU" --pure-sh --allow core -p '(sys/cap? "fs-rich")')
got_core_c=$("$C1" --allow core -p '(sys/cap? "fs-rich")')
assert_eq "--allow core hides fs-rich (sh)" "$got_core_sh" "false"
assert_eq "--allow core hides fs-rich (c)"  "$got_core_c"  "false"

# Unknown capability name must be rejected cleanly with exit 2
set +e
"$SHIMU" --pure-sh --allow fs_read -p '1' >/dev/null 2>&1; rc_bad_sh=$?
"$C1" --allow fs_read -p '1' >/dev/null 2>&1; rc_bad_c=$?
set -e
assert_eq "unknown cap rejected (sh)" "$rc_bad_sh" "2"
assert_eq "unknown cap rejected (c)"  "$rc_bad_c"  "2"

# --deny overrides --allow and blocks fs/write, fs/mkdir, self/compile
DENY_TEST="
  (list
    (try (fs/write \"$TMP/d.txt\" \"x\") (catch e e))
    (try (fs/mkdir \"$TMP/d_dir\") (catch e e))
    (try (self/compile \"$TMP/d_bin\") (catch e e))
    (fs/read \"$TMP/ro_dir/readable.txt\"))
"
want_deny='("capability denied: fs-write" "capability denied: fs-write" "capability denied: fs-write" "secret-data")'
got_dn_sh=$("$SHIMU" --pure-sh --allow fs-read,fs-write,c-compiler --deny fs-write -p "$DENY_TEST")
got_dn_c=$("$C1" --allow fs-read,fs-write,c-compiler --deny fs-write -p "$DENY_TEST")
assert_eq "sandbox --deny overrides --allow (sh)" "$got_dn_sh" "$want_deny"
assert_eq "sandbox --deny overrides --allow (c)"  "$got_dn_c"  "$want_deny"

printf '=== 7. One-call AI --spec, --json (incl stdout capture), CLI -, io/read-stdin, sys/exit, eprintln ===\n'
"$SHIMU" --pure-sh --allow fs-read --spec > "$TMP/spec_sh.json"
"$C1" --allow fs-read --spec > "$TMP/spec_c.json"
SPEC_CHECK='
  (let ((s (json/parse (fs/read (nth (sys/args) 0)))))
    (list (get s "name") (get s "runtime")
          (get (get s "sandbox") "allow")
          (has? (get s "functions") "json/parse")
          (has? (get s "functions") "fs/list")
          (has? (get s "functions") "fs/stat")
          (has? (get s "functions") "fs/write")
          (has? (get s "functions") "proc/run")))
'
check_spec_sh=$("$SHIMU" --pure-sh -p "$SPEC_CHECK" -- "$TMP/spec_sh.json")
check_spec_c=$("$C1" -p "$SPEC_CHECK" -- "$TMP/spec_c.json")
assert_eq "--spec self-parse & sandbox reflection (sh)" "$check_spec_sh" '("shimu" "sh" "fs-read" true true true false false)'
assert_eq "--spec self-parse & sandbox reflection (c)"  "$check_spec_c"  '("shimu" "c" "fs-read" true true true false false)'

# --json captures println into stdout field instead of corrupting stdout!
j_ok_sh=$("$SHIMU" --pure-sh --json -e '(do (println "dbg") (map "ans" (+ 40 2)))')
j_ok_c=$("$C1" --json -e '(do (println "dbg") (map "ans" (+ 40 2)))')
assert_eq "--json ok + stdout capture (sh)" "$j_ok_sh" '{"ok":true,"runtime":"sh","value":{"ans":42},"stdout":"dbg\n"}'
assert_eq "--json ok + stdout capture (c)"  "$j_ok_c"  '{"ok":true,"runtime":"c","value":{"ans":42},"stdout":"dbg\n"}'

set +e
j_err_sh=$("$SHIMU" --pure-sh --json --allow core -e '(fs/write "/tmp/x" "1")')
rc_err_sh=$?
j_err_c=$("$C1" --json --allow core -e '(fs/write "/tmp/x" "1")')
rc_err_c=$?
set -e
assert_eq "--json err exit (sh)" "$rc_err_sh" "1"
assert_eq "--json err exit (c)"  "$rc_err_c"  "1"
assert_eq "--json err body (sh)" "$j_err_sh" '{"ok":false,"runtime":"sh","error":"capability denied: fs-write","line":1}'
assert_eq "--json err body (c)"  "$j_err_c"  '{"ok":false,"runtime":"c","error":"capability denied: fs-write","line":1}'

# shimu - stdin script, io/read-stdin, eprintln, sys/exit
got_dash_sh=$(printf '(println (+ 10 5))\n' | "$SHIMU" --pure-sh -)
got_dash_c=$(printf '(println (+ 10 5))\n' | "$C1" -)
assert_eq "shimu - stdin script (sh)" "$got_dash_sh" "15"
assert_eq "shimu - stdin script (c)"  "$got_dash_c"  "15"

got_in_sh=$(printf 'piped-text' | "$SHIMU" --pure-sh -p '(io/read-stdin)')
got_in_c=$(printf 'piped-text' | "$C1" -p '(io/read-stdin)')
assert_eq "io/read-stdin (sh)" "$got_in_sh" '"piped-text"'
assert_eq "io/read-stdin (c)"  "$got_in_c"  '"piped-text"'

err_sh=$("$SHIMU" --pure-sh -e '(eprintln "to-stderr")' 2>&1 >/dev/null)
err_c=$("$C1" -e '(eprintln "to-stderr")' 2>&1 >/dev/null)
assert_eq "eprintln stderr (sh)" "$err_sh" "to-stderr"
assert_eq "eprintln stderr (c)"  "$err_c"  "to-stderr"

set +e
"$SHIMU" --pure-sh -e '(sys/exit 42)'; rc_ex_sh=$?
"$C1" -e '(sys/exit 42)'; rc_ex_c=$?
j_ex_sh=$("$SHIMU" --pure-sh --json -e '(println "hi") (sys/exit 2)'); rc_jex_sh=$?
j_ex_c=$("$C1" --json -e '(println "hi") (sys/exit 2)'); rc_jex_c=$?
set -e
assert_eq "sys/exit 42 (sh)" "$rc_ex_sh" "42"
assert_eq "sys/exit 42 (c)"  "$rc_ex_c"  "42"
assert_eq "sys/exit --json code (sh)" "$rc_jex_sh" "2"
assert_eq "sys/exit --json code (c)"  "$rc_jex_c"  "2"
assert_eq "sys/exit --json body (sh)" "$j_ex_sh" '{"ok":false,"runtime":"sh","error":"exit 2","stdout":"hi\n"}'
assert_eq "sys/exit --json body (c)"  "$j_ex_c"  '{"ok":false,"runtime":"c","error":"exit 2","stdout":"hi\n"}'

printf '=== 8. Executable Markdown (--md) & examples/ verification ===\n'
md_sh=$("$SHIMU" --pure-sh --md --json "$DIR/README.md")
md_c=$("$C1" --md --json "$DIR/README.md")
assert_eq "--md README.md (sh)" "$md_sh" '{"ok":true,"runtime":"sh","value":{"lang":"shimu","sorted":[1,2,3],"total":6,"runtime":"sh"},"stdout":"{\"lang\":\"shimu\",\"sorted\":[1,2,3],\"total\":6,\"runtime\":\"sh\"}\n"}'
assert_eq "--md README.md (c)"  "$md_c"  '{"ok":true,"runtime":"c","value":{"lang":"shimu","sorted":[1,2,3],"total":6,"runtime":"c"},"stdout":"{\"lang\":\"shimu\",\"sorted\":[1,2,3],\"total\":6,\"runtime\":\"c\"}\n"}'

ex_log_sh=$(env -i PATH="" /usr/bin/dash "$SHIMU" --pure-sh "$DIR/examples/demos/log_pipeline.shimu")
ex_log_c=$("$C1" "$DIR/examples/demos/log_pipeline.shimu")
want_log='{"api":{"count":3,"total_ms":525,"errors":1},"db":{"count":2,"total_ms":105,"errors":0}}'
assert_eq "examples/demos/log_pipeline.shimu empty-PATH (sh)" "$ex_log_sh" "$want_log"
assert_eq "examples/demos/log_pipeline.shimu (c)"             "$ex_log_c"  "$want_log"

ex_runbook_sh=$("$SHIMU" --pure-sh --json --md "$DIR/examples/demos/runbook.md")
ex_runbook_c=$("$C1" --json --md "$DIR/examples/demos/runbook.md")
rb_ok_sh=$(printf '%s' "$ex_runbook_sh" | "$SHIMU" --pure-sh -p '(get (json/parse (io/read-stdin)) "ok")')
rb_ok_c=$(printf '%s' "$ex_runbook_c" | "$C1" -p '(get (json/parse (io/read-stdin)) "ok")')
assert_eq "examples/demos/runbook.md (sh)" "$rb_ok_sh" "true"
assert_eq "examples/demos/runbook.md (c)"  "$rb_ok_c"  "true"

ex_audit_sh=$("$SHIMU" --pure-sh --allow fs-read "$DIR/examples/demos/repo_audit.shimu" "$DIR/src")
ex_audit_c=$("$C1" --allow fs-read "$DIR/examples/demos/repo_audit.shimu" "$DIR/src")
printf '%s' "$ex_audit_sh" > "$TMP/a_sh.json"
printf '%s' "$ex_audit_c"  > "$TMP/a_c.json"
audit_parity=$("$C1" -p "(let ((a (json/parse (fs/read \"$TMP/a_sh.json\"))) (b (json/parse (fs/read \"$TMP/a_c.json\")))) (and (= (get a \"total_files\") (get b \"total_files\")) (= (get a \"total_lines\") (get b \"total_lines\")) (= (get a \"total_bytes\") (get b \"total_bytes\"))))")
assert_eq "examples/demos/repo_audit.shimu parity under --allow fs-read" "$audit_parity" "true"

ex_proc_sh=$("$SHIMU" --pure-sh "$DIR/examples/demos/safe_proc.shimu")
ex_proc_c=$("$C1" "$DIR/examples/demos/safe_proc.shimu")
assert_eq "examples/demos/safe_proc.shimu sh==c parity" "$ex_proc_sh" "$ex_proc_c"

printf '=== 9. --install [dir] & #!/usr/bin/env shimu shebang execution ===\n'
INST="$TMP/inst_full"
inst_j=$("$SHIMU" --json --install "$INST")
inst_ok=$("$C1" -p "(let ((r (json/parse (fs/read (nth (sys/args) 0))))) (list (get r \"ok\") (fs/file? (get (get r \"value\") \"script\")) (fs/file? (get (get r \"value\") \"native\"))))" -- /dev/stdin <<EOF
$inst_j
EOF
)
assert_eq "--install installs script + native C" "$inst_ok" '(true true true)'

# Shebang execution of examples/demos/log_pipeline.shimu works directly via /usr/bin/env shimu!
shebang_out=$(PATH="$INST:$PATH" "$DIR/examples/demos/log_pipeline.shimu")
assert_eq "shebang #!/usr/bin/env shimu runs example" "$shebang_out" "$want_log"
shebang_rt=$(PATH="$INST:$PATH" shimu -p '(sys/runtime)')
shebang_sh=$(PATH="$INST:$PATH" shimu --pure-sh -p '(sys/runtime)')
assert_eq "installed shimu delegates to C" "$shebang_rt" '"c"'
assert_eq "installed shimu --pure-sh works" "$shebang_sh" '"sh"'

# Re-installing onto itself must not clobber the script
reinst_ok=$(PATH="$INST:$PATH" "$INST/shimu" --json --install "$INST" | "$C1" -p '(get (json/parse (io/read-stdin)) "ok")')
assert_eq "--install onto self is idempotent" "$reinst_ok" "true"

# --pure-sh --install installs portable script only (no native binary)
INST_SH="$TMP/inst_sh"
"$SHIMU" --pure-sh --install "$INST_SH" >/dev/null
assert_eq "--pure-sh --install omits native binary" "$([ -x "$INST_SH/shimu" ] && [ ! -e "$INST_SH/shimu-native" ] && printf ok)" "ok"
shebang_sh_only=$(HOME="$TMP/inst_sh_home" PATH="$INST_SH:$PATH" "$DIR/examples/demos/log_pipeline.shimu")
assert_eq "shebang works with pure-sh-only install" "$shebang_sh_only" "$want_log"

# --allow core blocks --install
set +e
"$SHIMU" --allow core --install "$TMP/inst_denied" >/dev/null 2>&1; rc_idn=$?
set -e
assert_eq "--allow core blocks --install" "$rc_idn" "1"

printf '=== 10. Runtime traces, fs/mv, fs/mktemp, sys/pid, sys/sleep, proc timeout, http/req & --verify ===\n'
# --verify passes on intact shimu, fails on tampered copy
v_ok=$("$SHIMU" --json --verify | "$C1" -p '(get (json/parse (io/read-stdin)) "ok")')
assert_eq "--verify passes on intact shimu" "$v_ok" "true"
cp "$DIR/shimu.cmd" "$TMP/shimu_tampered"
chmod +x "$TMP/shimu_tampered"
printf '# tampered\n' >> "$TMP/shimu_tampered"
set +e
"$TMP/shimu_tampered" --verify >/dev/null 2>&1; rc_tamp=$?
set -e
assert_eq "--verify detects tampered script" "$rc_tamp" "1"

# Runtime call-stack trace (stderr + --json) on both sh and c
TRACE_PROG='
  (defn inner (x) (nth (list 1) x))
  (defn mid (x) (inner x))
  (defn outer (x) (mid x))
  (outer 99)
'
set +e
tr_j_sh=$("$SHIMU" --pure-sh --json -e "$TRACE_PROG"); rc_tr_sh=$?
tr_j_c=$("$C1" --json -e "$TRACE_PROG"); rc_tr_c=$?
tr_e_sh=$("$SHIMU" --pure-sh -e "$TRACE_PROG" 2>&1 >/dev/null)
tr_e_c=$("$C1" -e "$TRACE_PROG" 2>&1 >/dev/null)
set -e
assert_eq "trace --json exit (sh)" "$rc_tr_sh" "1"
assert_eq "trace --json exit (c)"  "$rc_tr_c"  "1"
assert_eq "trace --json (sh)" "$tr_j_sh" '{"ok":false,"runtime":"sh","error":"nth: index out of bounds","line":2,"trace":["inner","mid","outer"]}'
assert_eq "trace --json (c)"  "$tr_j_c"  '{"ok":false,"runtime":"c","error":"nth: index out of bounds","line":2,"trace":["inner","mid","outer"]}'
assert_eq "trace stderr (sh)" "$(printf '%s' "$tr_e_sh" | grep 'trace: inner <- mid <- outer')" "  trace: inner <- mid <- outer"
assert_eq "trace stderr (c)"  "$(printf '%s' "$tr_e_c"  | grep 'trace: inner <- mid <- outer')" "  trace: inner <- mid <- outer"

# sys/pid, sys/sleep, fs/mktemp, fs/mv, proc/run timeout_ms
PRIM_TEST='
  (let ((tf (fs/mktemp "shimu_f_"))
        (td (fs/mktemp "shimu_d_" true))
        (dst (path/join td "moved.txt")))
    (fs/write tf "atomic-ok")
    (fs/mv tf dst)
    (sys/sleep 20)
    (let ((res (list
                 (> (sys/pid) 0)
                 (fs/exists? tf)
                 (fs/file? dst)
                 (fs/dir? td)
                 (fs/read dst)
                 (try (proc/run (list "sleep" "5") (map "timeout_ms" 150))
                      (catch e (str/contains? e "timed out"))))))
      (fs/rm td)
      res))
'
want_prim='(true false true true "atomic-ok" true)'
got_pr_sh=$("$SHIMU" --pure-sh -p "$PRIM_TEST")
got_pr_c=$("$C1" -p "$PRIM_TEST")
assert_eq "pid/sleep/mktemp/mv/timeout (sh)" "$got_pr_sh" "$want_prim"
assert_eq "pid/sleep/mktemp/mv/timeout (c)"  "$got_pr_c"  "$want_prim"

# http/req parity against ephemeral localhost Python HTTP server (no external network!)
if command -v python3 >/dev/null 2>&1; then
  PORT_FILE="$TMP/http_port"
  python3 - "$PORT_FILE" <<'PY' &
import http.server, json, sys
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *a): pass
    def _send(self, code, data):
        b = data.encode() if isinstance(data, str) else data
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)
    def do_GET(self):
        if self.path == "/missing":
            self._send(404, "not-found")
        else:
            self._send(200, json.dumps({"method": "GET", "auth": self.headers.get("X-Auth", "")}))
    def do_POST(self):
        n = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(n).decode()
        self._send(201, json.dumps({"method": "POST", "body": body, "auth": self.headers.get("X-Auth", "")}))
srv = http.server.HTTPServer(("127.0.0.1", 0), H)
open(sys.argv[1], "w").write(str(srv.server_address[1]))
for _ in range(6):
    srv.handle_request()
PY
  HTTP_PID=$!
  _wait=0
  while [ ! -s "$PORT_FILE" ] && [ "$_wait" -lt 40 ]; do sleep 0.05; _wait=$((_wait + 1)); done
  HPORT=$(cat "$PORT_FILE")
  HTTP_TEST="
    (let ((r1 (http/req (map \"url\" \"http://127.0.0.1:${HPORT}/ok\" \"headers\" (map \"X-Auth\" \"tok123\") \"timeout_ms\" 2000)))
          (r2 (http/req (map \"url\" \"http://127.0.0.1:${HPORT}/post\" \"method\" \"POST\" \"headers\" (map \"X-Auth\" \"tok456\") \"body\" \"payload\")))
          (r3 (http/req (map \"url\" \"http://127.0.0.1:${HPORT}/missing\"))))
      (list (get r1 \"status\") (get (json/parse (get r1 \"body\")) \"auth\")
            (get r2 \"status\") (get (json/parse (get r2 \"body\")) \"body\")
            (get r3 \"status\") (get r3 \"body\")))
  "
  got_h_sh=$("$SHIMU" --pure-sh -p "$HTTP_TEST")
  got_h_c=$("$C1" -p "$HTTP_TEST")
  wait "$HTTP_PID" 2>/dev/null || true
  want_h='(200 "tok123" 201 "payload" 404 "not-found")'
  assert_eq "http/req GET/POST/404/headers (sh)" "$got_h_sh" "$want_h"
  assert_eq "http/req GET/POST/404/headers (c)"  "$got_h_c"  "$want_h"
fi

printf '=== 11. Red-line hardening & bug-regression suite (BUG-001..BUG-014) ===\n'
REDLINE_EXPR='
  (list
    ; BUG-001: math/eval blocks awk system() and python introspection
    (try (math/eval "0); system(\"echo pwn\"); (0") (catch e (str/contains? e "disallowed")))
    (try (math/eval "().__class__") (catch e (str/contains? e "disallowed")))
    ; BUG-002: http blocks file:// and leading-dash URLs
    (try (http/get "file:///etc/passwd") (catch e (str/contains? e "invalid URL")))
    (try (http/get "--version") (catch e (str/contains? e "invalid URL")))
    (try (http/req (map "url" "file:///etc/passwd")) (catch e (str/contains? e "invalid URL")))
    ; BUG-003: leading zeros, -0, >64-bit ints
    (+ 010 1) (+ 08 1) (= 010 10) (= -0 0) (to-int "08")
    (str? (json/parse "999999999999999999999999999999"))
    ; BUG-004: INT64_MIN / -1, % -1, unary - overflow caught cleanly
    (try (/ (- -9223372036854775807 1) -1) (catch e (str/contains? e "overflow")))
    (try (% (- -9223372036854775807 1) -1) (catch e (str/contains? e "overflow")))
    (try (- (- -9223372036854775807 1)) (catch e (str/contains? e "overflow")))
    ; BUG-005: JSON control-char encode & parse RFC 8259
    (json/encode (json/parse "\"\\b\\f\\u0001\\u001b\""))
    (try (json/parse "\"a\nb\"") (catch e (str/contains? e "control")))
    ; BUG-006: byte-oriented UTF-8 string ops across all shells
    (str/len "é") (str/index-of "éx" "x") (len (str/split "é" ""))
    ; BUG-007: env/get does not leak internal VM vars
    (env/get "HEAP_N") (env/get "SHIMU_VERSION") (env/get "_ek")
    ; BUG-008: awk ENVIRON preserves backslashes & literal &
    (re/replace "zzz" "YYY" "C:\\new\\test")
    (re/replace "foo" "a&b\\1" "foo")
    ; BUG-010: sh/exec preserves trailing newlines
    (get (sh/exec "printf '\''a\\n\\n'\''") "out")
    ; BUG-012: fs/mktemp rejects path separators
    (try (fs/mktemp "../evil") (catch e (str/contains? e "path separators")))
    ; BUG-014: str/trim ASCII whitespace & >1024B error msg preserved
    (str/len (str/trim (json/parse "\"\\fa\\f\"")))
    (try (error (str/join (list/map (fn (x) "0123456789") (range 150)) "")) (catch e (str/len e))))
'
want_red='(true true true true true 11 9 true true 8 true true true true "\"\\u0008\\u000c\\u0001\\u001b\"" true 2 2 2 nil nil nil "C:\\new\\test" "a&b\\1" "a\n\n" true 3 1500)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got_r=$($shbin "$SHIMU" --pure-sh -p "$REDLINE_EXPR")
  assert_eq "red-line regressions ($shbin)" "$got_r" "$want_red"
done
got_r_c=$("$C1" -p "$REDLINE_EXPR")
assert_eq "red-line regressions (c)" "$got_r_c" "$want_red"

# BUG-005: --json escapes ANSI control bytes in stdout validly in both sh and c
j_ansi_sh=$("$SHIMU" --pure-sh --json -e '(print (json/parse "\"\\u001b[31mhi\\u001b[0m\""))')
j_ansi_c=$("$C1" --json -e '(print (json/parse "\"\\u001b[31mhi\\u001b[0m\""))')
assert_eq "--json ANSI escape (sh)" "$j_ansi_sh" '{"ok":true,"runtime":"sh","value":null,"stdout":"\u001b[31mhi\u001b[0m"}'
assert_eq "--json ANSI escape (c)"  "$j_ansi_c"  '{"ok":true,"runtime":"c","value":null,"stdout":"\u001b[31mhi\u001b[0m"}'

# BUG-009: proc/run C early-close timeout & signal exit code 137 parity
set +e
to_early_sh=$("$SHIMU" --pure-sh -p '(try (proc/run (list "sh" "-c" "exec >/dev/null 2>&1; sleep 3") (map "timeout_ms" 150)) (catch e (str/contains? e "timed out")))')
to_early_c=$("$C1" -p '(try (proc/run (list "sh" "-c" "exec >/dev/null 2>&1; sleep 3") (map "timeout_ms" 150)) (catch e (str/contains? e "timed out")))')
sig_sh=$("$SHIMU" --pure-sh -p '(get (proc/run (list "sh" "-c" "kill -9 $$")) "code")')
sig_c=$("$C1" -p '(get (proc/run (list "sh" "-c" "kill -9 $$")) "code")')
set -e
assert_eq "proc/run early-close timeout (sh)" "$to_early_sh" "true"
assert_eq "proc/run early-close timeout (c)"  "$to_early_c"  "true"
assert_eq "proc/run SIGKILL exit 137 (sh)" "$sig_sh" "137"
assert_eq "proc/run SIGKILL exit 137 (c)"  "$sig_c"  "137"

# BUG-011: self/compile works when TMPDIR has spaces
mkdir -p "$TMP/dir with spaces"
sp_ok=$(TMPDIR="$TMP/dir with spaces" "$SHIMU" --pure-sh -p "(get (self/compile \"$TMP/sp_bin\") \"verified\")")
assert_eq "self/compile with spaces in TMPDIR (sh)" "$sp_ok" "true"

# BUG-012: leading-dash fs/* paths & fs/mv into directory parity
mkdir -p "$TMP/dash_sh" "$TMP/dash_c"
dash_fs_expr='(do (fs/mkdir "-dash") (fs/write "-dash/ok.txt" "1") (fs/mkdir "sub") (fs/write "f.txt" "2") (fs/mv "f.txt" "sub") (let ((r (list (fs/list "-dash") (fs/file? "sub/f.txt")))) (fs/rm "-dash") (push r (fs/exists? "-dash"))))'
dfs_sh=$(cd "$TMP/dash_sh" && "$SHIMU" --pure-sh -p "$dash_fs_expr")
dfs_c=$(cd "$TMP/dash_c" && "$C1" -p "$dash_fs_expr")
assert_eq "leading-dash fs/* & mv into dir (sh)" "$dfs_sh" '(("ok.txt") true false)'
assert_eq "leading-dash fs/* & mv into dir (c)"  "$dfs_c"  '(("ok.txt") true false)'

# BUG-013: CLI -- <file>, --md -e, and auto-delegation pre-scanner
printf '(println "odd-ok")\n' > "$TMP/-odd.shimu"
odd_sh=$("$SHIMU" --pure-sh -- "$TMP/-odd.shimu")
odd_c=$("$C1" -- "$TMP/-odd.shimu")
assert_eq "CLI -- <leading-dash-file> (sh)" "$odd_sh" "odd-ok"
assert_eq "CLI -- <leading-dash-file> (c)"  "$odd_c"  "odd-ok"

mde_sh=$("$SHIMU" --pure-sh --md -p "$(printf '# T\n```shimu\n(+ 20 22)\n```\n')")
mde_c=$("$C1" --md -p "$(printf '# T\n```shimu\n(+ 20 22)\n```\n')")
assert_eq "CLI --md -p (sh)" "$mde_sh" "42"
assert_eq "CLI --md -p (c)"  "$mde_c"  "42"

printf '(println (sys/runtime) (sys/args))\n' > "$TMP/noext_script"
del_arg=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" "$TMP/noext_script" --pure-sh)
assert_eq "auto-delegation ignores script arg --pure-sh" "$del_arg" 'c ("--pure-sh")'
del_tr=$(SHIMU_NATIVE_BIN="$C1" "$SHIMU" -p '(sys/runtime)' --pure-sh)
assert_eq "auto-delegation honors trailing --pure-sh" "$del_tr" '"sh"'

# BUG-016: recursion depth limit & parser/JSON nesting depth limit caught cleanly (sh == c)
REC_EXPR='(try (do (defn f (n) (let ((m (+ n 1))) (if (< m 0) 0 (f m)))) (f 0)) (catch e (str/contains? e "recursion depth")))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got_rec=$($shbin "$SHIMU" --pure-sh -p "$REC_EXPR")
  assert_eq "recursion depth guard ($shbin)" "$got_rec" "true"
done
got_rec_c=$("$C1" -p "$REC_EXPR")
assert_eq "recursion depth guard (c)" "$got_rec_c" "true"

# The two engines stop at the same depth. For each function, the first number is correct and the next number is an error.
DEPTH_LIMITS='(let ((ends (fn (f n) (list (try (do (f n) "ok") (catch e e)) (try (do (f (+ n 1)) "ok") (catch e e))))))
  (defmacro m (x) `(+ 1 ,x))
  (defn f1 (n) (if (= n 0) 0 (+ 1 (f1 (- n 1)))))
  (defn f2 (n) (if (= n 0) 0 (nth (list/map f2 (list (- n 1))) 0)))
  (defn f3 (n) (if (= n 0) 0 (m (f3 (- n 1)))))
  (defn f4 (n) (if (= n 0) 0 (nth `(1 ,(+ 1 (f4 (- n 1)))) 1)))
  (defn f5 (n) (if (= n 0) 0 (try (+ 1 (f5 (- n 1))) (finally 1))))
  (list (ends f1 148) (ends f2 127) (ends f3 74) (ends f4 79) (ends f5 127)))'
got_dl_c=$("$C1" -p "$DEPTH_LIMITS")
DL_CALL='"ok" "recursion depth exceeded (limit: 150)"' DL_EVAL='"ok" "eval nesting depth exceeded (limit: 650)"'
assert_eq "depth limits (c)" "$got_dl_c" "(($DL_CALL) ($DL_EVAL) ($DL_CALL) ($DL_EVAL) ($DL_EVAL))"
for shbin in "dash" "bash --posix" "busybox sh"; do
  $shbin "$SHIMU" --pure-sh -p "$DEPTH_LIMITS" > "$TMP/depth_${shbin%% *}.txt" 2>&1 &
  DL_PIDS="${DL_PIDS:-} $!"
done
wait $DL_PIDS
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "depth limits ($shbin)" "$(cat "$TMP/depth_${shbin%% *}.txt")" "$got_dl_c"
done

# BUG-017: proc/run SIGKILL leaves shimu stderr empty in sh
sig_err_sh=$("$SHIMU" --pure-sh -p '(get (proc/run (list "sh" "-c" "kill -9 $$")) "code")' 2>&1 >/dev/null)
assert_eq "proc/run SIGKILL clean stderr (sh)" "$sig_err_sh" ""

printf '=== 12. Kitchen Sink Batch 1 (macros, quasiquote, threading, bitwise, deep data, list/*, str/*, glob, json/ptr, assert/dbg) ===\n'
B1_EXPR='
  (do
    (defmacro when2 (c & body) `(if ,c (do ,@body) nil))
    (defmacro double-inc (x) `(+ (* ,x 2) 1))
    (let ((d (map "a" (map "b" (list 10 nil (map "c" 30)))))
          (m (map "a" 1 "b" 2 "c" nil "d" 4)))
      (list
        ; Macros, quasiquote, macroexpand, infinite-macro guard (BUG-018, BUG-022)
        (macro? when2) (fn? when2) (type when2) (when2 true 1 2) (when2 false 9)
        (macroexpand '\''(double-inc 5)) (double-inc 5)
        (let ((x 10)) (eval ``(+ ,x ,,(+ 1 2))))
        (try (do (defmacro infm () '\''(infm)) (infm)) (catch e (str/contains? e "recursion depth")))
        (do (defmacro infm2 () '\''(infm2)) (try (macroexpand '\''(infm2)) (catch e (str/contains? e "expansion depth"))))
        ; Control & threading
        (when true 1 2) (when false 1) (unless false 3 4) (unless true 3)
        (-> (map "a" 1) (assoc "b" 2) (get "b"))
        (->> (range 6) (list/filter (fn (x) (= (% x 2) 0))) (list/map (fn (x) (* x x))) (list/sum))
        ; Bitwise (64-bit, zero UB)
        (bit/and 255 15) (bit/or 1 2) (bit/xor 15 9) (bit/not 0)
        (bit/shl 1 10) (bit/shr -8 1) (bit/ushr -1 63) (bit/shl 1 63)
        (try (bit/shl 1 64) (catch e "oob"))
        ; Deep data (incl. BUG-019 map/filter, BUG-024 omit-keys)
        (get-in d (list "a" "b" 2 "c")) (get-in d (list "a" "b" 1) "def") (get-in d (list "a" "x") "def")
        (get-in (assoc-in (map) (list "x" "y" "z") 99) (list "x" "y" "z"))
        (update (map "a" 1) "a" (fn (v) (+ v 10)))
        (update-in (map "a" (map "b" 3)) (list "a" "b") (fn (v) (* v v)))
        (select-keys m (list "a" "c" "z"))
        (omit-keys m (list "b" "z"))
        (map/filter (fn (k v) (and (int? v) (= (% v 2) 0))) m)
        (map/map-vals (fn (v) (if (int? v) (* v 10) v)) m)
        ; Extended list ops (incl. BUG-020 list/index-of)
        (list/any? (fn (x) (> x 3)) (list 1 2 4))
        (list/all? (fn (x) (> x 0)) (list 1 2 3))
        (list/find (fn (x) (> x 2)) (list 1 2 3 4))
        (list/flat-map (fn (x) (list x (* x 10))) (list 1 2))
        (list/flatten (list 1 (list 2 3) 4))
        (list/unique (list 1 "1" (list 1 2) (list 1 2) 1))
        (list/group-by (fn (x) (% x 2)) (list 1 2 3 4))
        (list/chunk (list 1 2 3 4 5) 2)
        (list/zip (list 1 2 3) (list "a" "b"))
        (list/enumerate (list "x" "y"))
        (list/partition (fn (x) (> x 2)) (list 1 2 3 4))
        (list/index-of (list (list 1) (list 2) (list 3)) (list 2))
        (list/sum (list 1 2 3 4))
        ; Strings, bytes, template, glob, pretty JSON, json/ptr (incl. BUG-026 {{{a}}})
        (str/repeat "ab" 3) (str/pad-left "7" 4 "0") (str/pad-right "7" 4 ".")
        (str/reverse "abcd")
        (let ((s (str/from-bytes (list 1 27 39 65 92 195 169 255))))
          (list (str/len s) (str/byte-at s 0) (str/byte-at s 2) (str/byte-at s -1)))
        (str/template "hi {{name}}, {{{x}}} {{miss}}" (map "name" "AI" "x" "42"))
        (list (glob/match? "*.shimu" "a.shimu") (glob/match? "[!a-z]?" "9x") (glob/match? "*a*a*a*a*b" "aaaaaaaaaaaaac"))
        (= (json/parse (json/encode (map "a" (list 1 2 (map)) "b" (list)) true)) (map "a" (list 1 2 (map)) "b" (list)))
        (let ((jd (map "a/b" (list 10 20) "~1" "ok" "" 7)))
          (list (json/ptr jd "/a~1b/1") (json/ptr jd "/~01") (json/ptr jd "/") (json/ptr jd "/miss" "d")))
        ; Assert (incl. BUG-021 assert-eq)
        (assert true) (assert-eq (list 1 2) (list 1 2))
        (try (assert-eq 1 2) (catch e e))
        (try (assert-eq 1 2 "ctx") (catch e e)))))
'
want_b1='(true false "macro" 2 nil (+ (* 5 2) 1) 11 (+ 10 3) true true 2 nil 4 nil 2 20 15 3 6 -1 1024 -4 1 -9223372036854775808 "oob" 30 nil "def" 99 {"a": 11} {"a": {"b": 9}} {"a": 1, "c": nil} {"a": 1, "c": nil, "d": 4} {"b": 2, "d": 4} {"a": 10, "b": 20, "c": nil, "d": 40} true true 3 (1 10 2 20) (1 2 3 4) (1 "1" (1 2)) {"1": (1 3), "0": (2 4)} ((1 2) (3 4) (5)) ((1 "a") (2 "b")) ((0 "x") (1 "y")) ((3 4) (1 2)) 1 10 "ababab" "0007" "7..." "dcba" (8 1 39 255) "hi AI, {42} {{miss}}" (true true false) true (20 "ok" 7 "d") true true "assertion failed: got=1 want=2" "assertion failed (ctx): got=1 want=2")'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got_b1=$($shbin "$SHIMU" --pure-sh -p "$B1_EXPR")
  assert_eq "Batch 1 kitchen sink ($shbin)" "$got_b1" "$want_b1"
done
got_b1_c=$("$C1" -p "$B1_EXPR")
assert_eq "Batch 1 kitchen sink (c)" "$got_b1_c" "$want_b1"

# Batch 1 works with PATH="" (zero external dependencies)
got_b1_nopath=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B1_EXPR")
assert_eq "Batch 1 zero-PATH pure-core (sh)" "$got_b1_nopath" "$want_b1"

# BUG-025: Macro call-stack trace has single entry for both expansion error and expanded error
mt1_sh=$("$SHIMU" --pure-sh --json -e '(do (defmacro badm () (error "boom")) (badm))' || true)
mt1_c=$("$C1" --json -e '(do (defmacro badm () (error "boom")) (badm))' || true)
assert_eq "macro expansion trace (sh)" "$mt1_sh" '{"ok":false,"runtime":"sh","error":"boom","line":1,"trace":["badm"]}'
assert_eq "macro expansion trace (c)"  "$mt1_c"  '{"ok":false,"runtime":"c","error":"boom","line":1,"trace":["badm"]}'

# dbg prints to stderr only and leaves --json stdout clean
dbg_out_sh=$("$SHIMU" --pure-sh --json -e '(+ (dbg 20 "x") (dbg 22))' 2>"$TMP/dbg_sh.err")
dbg_out_c=$("$C1" --json -e '(+ (dbg 20 "x") (dbg 22))' 2>"$TMP/dbg_c.err")
assert_eq "dbg --json stdout clean (sh)" "$dbg_out_sh" '{"ok":true,"runtime":"sh","value":42}'
assert_eq "dbg --json stdout clean (c)"  "$dbg_out_c"  '{"ok":true,"runtime":"c","value":42}'
assert_eq "dbg stderr parity (sh == c)" "$(cat "$TMP/dbg_sh.err")" "$(cat "$TMP/dbg_c.err")"

printf '=== 13. Kitchen Sink Batch 2 (binary FS I/O, codecs, native SHA-256/HMAC/CRC32/FNV1a/Base64, CSV/JSONL/INI, diff, paths, math, sys/which) ===\n'
B2_EXPR='
  (list
    ; Pure-core & native SHA-256, HMAC-SHA256, CRC32, FNV1a
    (hash/sha256 "hello")
    (hash/sha256 (str/repeat "x" 56))
    (hash/hmac-sha256 "Jefe" "what do ya want for nothing?")
    (hash/hmac-sha256 (str/repeat "k" 80) "test-long-key")
    (hash/crc32 "123456789")
    (hash/fnv1a "hello")
    ; Hex & Base64 (str + 0..255 NUL-safe byte lists + NUL rejection in str)
    (hex/encode "AB\n") (hex/decode "41420A")
    (try (hex/decode "410042") (catch e "nul"))
    (hex/decode-bytes (hex/encode-bytes (list 0 1 127 128 255)))
    (b64/decode (b64/encode "portable-b2"))
    (try (b64/decode "AAAA") (catch e "nul"))
    (b64/decode-bytes (b64/encode-bytes (list 0 1 2 254 255)))
    ; URL encode/decode/parse/query-encode
    (url/encode "hi world!~é")
    (url/decode "hi%20world%21%C3%A9")
    (let ((u (url/parse "HTTPS://u:p@example.com:8443/a/b?z=1&a=hi+there#top")))
      (list (get u "scheme") (get u "userinfo") (get u "host") (get u "port") (get u "path") (get u "fragment") (get (get u "params") "a")))
    (get (url/parse "http://[::1]:8080/v1") "host")
    (url/query-encode (map "b" "1&2" "a" "hi there"))
    ; CSV, JSONL, INI
    (csv/parse "a,\"b,c\",\"d\"\"e\"\n1,2,3\n")
    (let ((rows (list (list "a,b" "c\"d" "e\nf") (list 1 2 3))))
      (= (csv/parse (csv/encode rows)) (list (list "a,b" "c\"d" "e\nf") (list "1" "2" "3"))))
    (jsonl/parse "{\"a\":1}\n\n[2,3]\n")
    (jsonl/encode (list (map "a" 1) (list 2 3)))
    (ini/parse "top = 1\n[sec]\nk = \"hello world\"\n")
    ; Diff, paths, slugify, math
    (diff/lines "a\nb\nc" "a\nx\nc\nd")
    (path/ext "a/b.tar.gz") (path/ext ".env") (path/stem "a/b.tar.gz") (path/stem ".env")
    (path/norm "/a/b/../c/./d//") (path/norm "a/..")
    (str/slugify "  Hello, World!! 2026  ")
    (math/abs -42) (math/clamp 99 0 10) (math/pow 2 10) (math/pow -3 3)
    (try (math/abs (- -9223372036854775807 1)) (catch e "ovf"))
    (try (math/pow 2 -1) (catch e "neg")))
'
want_b2='("2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824" "04c26261370ee7541549d16dee320c723e3fd14671e66a099afe0a377c16888e" "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843" "82d76b664d3fae07625f39ebb853bea99c4896f64ebec38aad8578c604f2fb57" "cbf43926" "a430d84680aabd0b" "41420a" "AB\n" "nul" (0 1 127 128 255) "portable-b2" "nul" (0 1 2 254 255) "hi%20world%21~%C3%A9" "hi world!é" ("https" "u:p" "example.com" 8443 "/a/b" "top" "hi there") "::1" "a=hi%20there&b=1%262" (("a" "b,c" "d\"e") ("1" "2" "3")) true ({"a": 1} (2 3)) "{\"a\":1}\n[2,3]" {"": {"top": "1"}, "sec": {"k": "hello world"}} ({"op": "eq", "line": "a"} {"op": "del", "line": "b"} {"op": "ins", "line": "x"} {"op": "eq", "line": "c"} {"op": "ins", "line": "d"}) ".gz" "" "b.tar" ".env" "/a/c/d" "." "hello-world-2026" 42 10 1024 -27 "ovf" "neg")'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got_b2=$($shbin "$SHIMU" --pure-sh -p "$B2_EXPR")
  assert_eq "Batch 2 codecs & crypto ($shbin)" "$got_b2" "$want_b2"
done
got_b2_c=$("$C1" -p "$B2_EXPR")
assert_eq "Batch 2 codecs & crypto (c)" "$got_b2_c" "$want_b2"

# Batch 2 works under env -i PATH="" (zero external tools!)
got_b2_nopath=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B2_EXPR")
assert_eq "Batch 2 zero-PATH pure-core (sh)" "$got_b2_nopath" "$want_b2"

# Binary-safe fs/write-bytes + fs/read-bytes (all 256 byte values 0..255) + sys/which
B2_FS="
  (let ((p \"$TMP/-all256.bin\") (bs (range 0 256)))
    (fs/write-bytes p bs)
    (list (= (fs/read-bytes p) bs) (str? (sys/which \"sh\")) (sys/which \"no_such_shimu_bin_999\")))
"
assert_eq "fs/write-bytes, fs/read-bytes & sys/which (sh)" "$("$SHIMU" --pure-sh -p "$B2_FS")" '(true true nil)'
assert_eq "fs/write-bytes, fs/read-bytes & sys/which (c)"  "$("$C1" -p "$B2_FS")" '(true true nil)'

# Sandbox: --allow core allows builtin sha256/b64, denies fs/write-bytes, fs/read-bytes, sys/which; --deny crypto-hash,base64 denies them
B2_SB="
  (list
    (b64/encode \"ok\")
    (try (fs/write-bytes \"$TMP/no.bin\" (list 0)) (catch e e))
    (try (fs/read-bytes \"$TMP/-all256.bin\") (catch e e))
    (try (sys/which \"sh\") (catch e e)))
"
want_b2_sb='("b2s=" "capability denied: fs-write" "capability denied: fs-read" "capability denied: fs-read")'
assert_eq "Batch 2 --allow core sandbox (sh)" "$("$SHIMU" --pure-sh --allow core -p "$B2_SB")" "$want_b2_sb"
assert_eq "Batch 2 --allow core sandbox (c)"  "$("$C1" --allow core -p "$B2_SB")" "$want_b2_sb"

B2_DN='(list (try (hash/sha256 "a") (catch e e)) (try (hash/hmac-sha256 "k" "m") (catch e e)) (try (b64/encode "a") (catch e e)) (try (b64/decode-bytes "YQ==") (catch e e)))'
want_b2_dn='("capability denied: crypto-hash" "capability denied: crypto-hash" "capability denied: base64" "capability denied: base64")'
assert_eq "Batch 2 --deny crypto-hash,base64 (sh)" "$("$SHIMU" --pure-sh --deny crypto-hash,base64 -p "$B2_DN")" "$want_b2_dn"
assert_eq "Batch 2 --deny crypto-hash,base64 (c)"  "$("$C1" --deny crypto-hash,base64 -p "$B2_DN")" "$want_b2_dn"

printf '=== 14. Kitchen Sink Batch 3 (ISO-8601 time, SemVer, PRNG/UUID, text/table/list/map, fs/walk/glob/copy, --trace-effects, --bundle) ===\n'
B3_EXPR='
  (do
    (rand/seed 42)
    (list
      ; ISO-8601 civil calendar (incl. negative pre-1970, leap years, tz offsets, errors)
      (time/format-iso 0) (time/format-iso -1) (time/format-iso -62135596800) (time/format-iso 253402300799)
      (time/parse-iso "1969-12-31T23:59:59Z")
      (= (time/parse-iso "2026-12-10T08:00:00-03:00") (time/parse-iso "2026-12-10T11:00:00Z"))
      (try (time/parse-iso "2023-02-29") (catch e "leap"))
      (try (str/ends-with? (time/now-iso) "Z") (catch e (str/contains? e "unavailable")))
      ; SemVer 2.0.0
      (semver/parse "1.2.3-alpha.1+b42")
      (semver/compare "1.0.0-alpha.1" "1.0.0-alpha.beta")
      (semver/compare "1.0.0-beta.2" "1.0.0-beta.11")
      (semver/compare "1.0.0-rc.1" "1.0.0")
      (semver/compare "1.0.0+a" "1.0.0+b")
      (try (semver/parse "1.0.0-01") (catch e "lz"))
      ; Deterministic SplitMix64 PRNG & UUID format
      (list (rand/int 100) (rand/int 100) (rand/int -50 50))
      (str/len (uuid/v4))
      ; Text, table, list, map power tools
      (str/indent "a\nb" ">>")
      (str/dedent "    a\n      b\n\n    c\n")
      (str/wrap "the quick brown fox" 10)
      (table/format (list "id" "name") (list (list 1 "alice") (list 2)))
      (list/slice (list 10 20 30 40 50) 1 4) (list/slice (list 10 20 30 40 50) -2)
      (list/frequencies (list "a" "b" "a" 1 "a"))
      (list/min-by (fn (m) (get m "v")) (list (map "k" "a" "v" 3) (map "k" "b" "v" 1)))
      (list/max-by (fn (m) (get m "k")) (list (map "k" "a" "v" 3) (map "k" "z" "v" 1)))
      (map/invert (map "a" 1 "b" 2))))
'
want_b3='("1970-01-01T00:00:00Z" "1969-12-31T23:59:59Z" "0001-01-01T00:00:00Z" "9999-12-31T23:59:59Z" -1 true "leap" true {"major": 1, "minor": 2, "patch": 3, "pre": "alpha.1", "build": "b42"} -1 -1 -1 0 "lz" (5 91 8) 36 ">>a\n>>b" "a\n  b\n\nc\n" "the quick\nbrown fox" "| id  | name  |\n| --- | ----- |\n| 1   | alice |\n| 2   |       |" (20 30 40) (40 50) {"a": 3, "b": 1, "1": 1} {"k": "b", "v": 1} {"k": "z", "v": 1} {"1": "a", "2": "b"})'
for shbin in "dash" "bash --posix" "busybox sh"; do
  got_b3=$($shbin "$SHIMU" --pure-sh -p "$B3_EXPR")
  assert_eq "Batch 3 pure-core power tools ($shbin)" "$got_b3" "$want_b3"
done
got_b3_c=$("$C1" -p "$B3_EXPR")
assert_eq "Batch 3 pure-core power tools (c)" "$got_b3_c" "$want_b3"

# Batch 3 works under env -i PATH="" (zero external tools!)
got_b3_nopath=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B3_EXPR")
assert_eq "Batch 3 zero-PATH pure-core (sh)" "$got_b3_nopath" "$want_b3"

# fs/walk (symlink-loop safe + trailing slashes), fs/glob, fs/copy (binary-safe)
mkdir -p "$TMP/w3/sub"
printf 'a' > "$TMP/w3/a.txt"
printf 'b' > "$TMP/w3/sub/b.shimu"
ln -s "$TMP/w3" "$TMP/w3/sub/loop"
B3_FS="
  (do
    (fs/write-bytes \"$TMP/csrc.bin\" (range 0 256))
    (fs/copy \"$TMP/csrc.bin\" \"$TMP/cdst.bin\")
    (list
      (fs/walk \"$TMP/w3///\" (map \"files_only\" true))
      (fs/glob \"*.shimu\" \"$TMP/w3///\")
      (= (fs/read-bytes \"$TMP/cdst.bin\") (range 0 256))))
"
want_b3_fs="((\"$TMP/w3/a.txt\" \"$TMP/w3/sub/b.shimu\" \"$TMP/w3/sub/loop\") (\"$TMP/w3/sub/b.shimu\") true)"
assert_eq "fs/walk, fs/glob & fs/copy (sh)" "$("$SHIMU" --pure-sh -p "$B3_FS")" "$want_b3_fs"
assert_eq "fs/walk, fs/glob & fs/copy (c)"  "$("$C1" -p "$B3_FS")" "$want_b3_fs"

# --trace-effects parity (sh == c) & denied calls not logged
TR_PROG="(do (fs/write \"$TMP/tf.txt\" \"ok\") (fs/read \"$TMP/tf.txt\") (fs/rm \"$TMP/tf.txt\") \"done\")"
"$SHIMU" --pure-sh --trace-effects "$TMP/tr_sh.jsonl" -e "$TR_PROG"
"$C1" --trace-effects "$TMP/tr_c.jsonl" -e "$TR_PROG"
assert_eq "--trace-effects JSONL parity (sh == c)" "$(cat "$TMP/tr_sh.jsonl")" "$(cat "$TMP/tr_c.jsonl")"

# Standalone bundles: native C (--bundle) and portable sh (--pure-sh --bundle), plus fail-closed allow:""
cat > "$TMP/b_app.shimu" <<'EOF'
#!/usr/bin/env shimu
; __SHIMU_BUNDLE_EOF_1__
(println (json/encode (map "rt" (sys/runtime) "args" (sys/args))))
EOF
"$C1" --bundle "$TMP/b_app.shimu" "$TMP/b_native" >/dev/null
"$SHIMU" --pure-sh --bundle "$TMP/b_app.shimu" "$TMP/b_portable.sh" >/dev/null
b_c_out=$(env -i PATH="" "$TMP/b_native" --pure-sh -e hi)
b_sh_out=$(env -i PATH="" /bin/sh "$TMP/b_portable.sh" --pure-sh -e hi)
assert_eq "standalone C bundle (zero-PATH + raw argv)"  "$b_c_out"  '{"rt":"c","args":["--pure-sh","-e","hi"]}'
assert_eq "standalone sh bundle (zero-PATH + raw argv)" "$b_sh_out" '{"rt":"sh","args":["--pure-sh","-e","hi"]}'

cat > "$TMP/b_fc.shimu" <<'EOF'
(println (try (fs/exists? "/") (catch e e)))
EOF
"$C1" -e "(self/bundle \"$TMP/b_fc.shimu\" \"$TMP/b_fc_c\" (map \"target\" \"c\" \"allow\" \"\"))"
"$SHIMU" --pure-sh -e "(self/bundle \"$TMP/b_fc.shimu\" \"$TMP/b_fc_sh\" (map \"target\" \"sh\" \"allow\" \"\"))"
assert_eq "sandboxed allow:\"\" C bundle"  "$("$TMP/b_fc_c")"  "capability denied: fs-read"
assert_eq "sandboxed allow:\"\" sh bundle" "$("$TMP/b_fc_sh")" "capability denied: fs-read"

printf '=== 15. Kitchen Sink Batch 4 (if-let/when-let/case, sets, topo-sort, stats/gcd/lcm, RFC 7396, env/all, atomic/link FS, native C regex & re/find-all) ===\n'
B4_EXPR='
  (list
    ; Special forms: if-let, when-let, case
    (if-let (x 0) (list "hit" x) "miss")
    (let ((x 99)) (if-let (x nil) "hit" (list "else" x)))
    (let ((a 1)) (when-let (v 4) (set! a (+ a v)) (* a 3)))
    (when-let (v false) 99)
    (case "hi" (1 "one") ("hi" "greet") (else "other"))
    (case (list 1 2) ((1 2) "pair") (else "no"))
    (case 99 (1 "a") (2 "b"))
    ; Sets & deterministic topological sort
    (set/union (list 1 2 2 (list 3)) (list (list 3) 4 1))
    (set/intersect (list 1 2 (map "a" 1)) (list (map "a" 1) 9))
    (set/diff (list 1 2 2 3) (list 2 9))
    (graph/topo-sort (map "b" (list "d") "a" (list "b" "c") "c" (list "d")))
    (try (graph/topo-sort (map "a" (list "b") "b" (list "a"))) (catch e (str/contains? e "cycle")))
    ; Math gcd, lcm, stats (incl. extreme INT64_MIN median no-overflow)
    (math/gcd -48 18)
    (math/gcd -9223372036854775808 6)
    (math/lcm -6 8)
    (try (math/lcm 9223372036854775807 2) (catch e (str/contains? e "overflow")))
    (math/stats (list 10 -2 4 100 3))
    (get (math/stats (list -9223372036854775808 9223372036854775807)) "median")
    ; String polish & RFC 7396 JSON Merge Patch
    (str/split-ws "  hi\t\nworld  ")
    (str/pad-center "hi" 5 "*")
    (str/capitalize "hELLO wORLD")
    (str/chars "a b")
    (json/merge-patch (json/parse "{\"a\":{\"b\":\"c\",\"d\":1}}") (json/parse "{\"a\":{\"b\":\"x\",\"d\":null}}")))
'
want_b4='(("hit" 0) ("else" 99) 15 nil "greet" "pair" nil (1 2 (3) 4) ({"a": 1}) (1 3) ("a" "b" "c" "d") true 6 2 24 true {"count": 5, "sum": 115, "min": -2, "max": 100, "mean": 23, "median": 4} -1 ("hi" "world") "*hi**" "Hello world" ("a" " " "b") {"a": {"b": "x"}})'
assert_eq "Batch 4 pure-core (sh)" "$("$SHIMU" --pure-sh -p "$B4_EXPR")" "$want_b4"
assert_eq "Batch 4 pure-core (c)"  "$("$C1" -p "$B4_EXPR")" "$want_b4"
assert_eq "Batch 4 zero-PATH pure-core (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B4_EXPR")" "$want_b4"

# Native zero-fork C regex + sh awk parity (incl. ^ alternation, zero-width matches, literal &)
B4_RE='
  (list
    (re/find-all "[a-z]+" "foo 123 bar_baz")
    (re/find-all "^foo|bar" "foobarfoobazbar")
    (re/find-all "a*" "aba")
    (re/replace "a*" "-" "aba")
    (re/replace "[0-9]+" "&\\1" "a1b22")
    (try (re/find-all "[bad" "a") (catch e (str/contains? e "invalid regex"))))
'
want_b4_re='(("foo" "bar" "baz") ("foo" "bar" "bar") ("a" "a") "-b-" "a&\\1b&\\1" true)'
assert_eq "Batch 4 regex parity (sh)" "$("$SHIMU" --pure-sh -p "$B4_RE")" "$want_b4_re"
assert_eq "Batch 4 regex parity (c, zero-PATH)" "$(env -i PATH="" "$C1" -p "$B4_RE")" "$want_b4_re"

# env/all (incl. multiline spoofing defense), fs/symlink?, fs/realpath, fs/write-atomic, --trace-effects
mkdir -p "$TMP/b4fs"
printf 'orig' > "$TMP/b4fs/target.txt"
ln -s "$TMP/b4fs/target.txt" "$TMP/b4fs/link.txt"
ln -s "$TMP/b4fs/missing" "$TMP/b4fs/broken.txt"
B4_HOST="
  (do
    (fs/write-atomic \"$TMP/b4fs/atom.txt\" \"atomic-ok\")
    (list
      (get (env/all) \"SHIMU_B4_ENV\")
      (has? (env/all) \"SHIMU_VERSION\")
      (fs/symlink? \"$TMP/b4fs/target.txt\")
      (fs/symlink? \"$TMP/b4fs/link.txt\")
      (fs/symlink? \"$TMP/b4fs/broken.txt\")
      (= (fs/realpath \"$TMP/b4fs/link.txt\") (fs/realpath \"$TMP/b4fs/target.txt\"))
      (try (fs/realpath \"$TMP/b4fs/broken.txt\") (catch e (str/contains? e \"cannot resolve\")))
      (fs/read \"$TMP/b4fs/atom.txt\")))
"
B4_ML="ok
export SHIMU_VERSION=spoof"
got_b4h_sh=$(SHIMU_B4_ENV="$B4_ML" "$SHIMU" --pure-sh -p "$B4_HOST")
got_b4h_c=$(SHIMU_B4_ENV="$B4_ML" "$C1" -p "$B4_HOST")
assert_eq "Batch 4 env/all + atomic/link FS (sh == c)" "$got_b4h_sh" "$got_b4h_c"
assert_eq "Batch 4 env/all + atomic/link FS value" "$got_b4h_c" '("ok\nexport SHIMU_VERSION=spoof" false false true true true true "atomic-ok")'

# CLI --bundle bakes --allow / --deny cleanly without blocking bundler itself
"$C1" --allow core --bundle "$TMP/b_fc.shimu" "$TMP/b_cli_allow_c" >/dev/null
"$SHIMU" --pure-sh --allow core --bundle "$TMP/b_fc.shimu" "$TMP/b_cli_allow_sh" >/dev/null
assert_eq "CLI --allow core --bundle (c)"  "$("$TMP/b_cli_allow_c")"  "capability denied: fs-read"
assert_eq "CLI --allow core --bundle (sh)" "$("$TMP/b_cli_allow_sh")" "capability denied: fs-read"

# Showcase example release_notes_gen.shimu parity under zero-PATH
ex_sh=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --json "$DIR/examples/demos/release_notes_gen.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
ex_c=$(env -i PATH="" "$C1" --json "$DIR/examples/demos/release_notes_gen.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/release_notes_gen.shimu parity (zero-PATH)" "$ex_sh" "$ex_c"

printf '=== 16. Cycle 6 (--fs-root jail, bundled --fs-root, list/sort-with & BUG-043..046) ===\n'
mkdir -p "$TMP/jail/sub" "$TMP/jail2"
printf 'IN_JAIL' > "$TMP/jail/sub/ok.txt"
printf 'OUTSIDE' > "$TMP/outside.txt"
printf 'PREFIX'  > "$TMP/jail2/sec.txt"
ln -s "$TMP/outside.txt" "$TMP/jail/link_out"
ln -s "$TMP/dangling_pwn.txt" "$TMP/jail/dangling"

FSR_EXPR="
  (list
    (fs/read \"$TMP/jail/sub/ok.txt\")
    (fs/symlink? \"$TMP/jail/link_out\")
    (try (fs/read \"$TMP/outside.txt\") (catch e (str/contains? e \"fs-root\")))
    (try (fs/read \"$TMP/jail2/sec.txt\") (catch e (str/contains? e \"fs-root\")))
    (try (fs/read \"$TMP/jail/sub/../../outside.txt\") (catch e (str/contains? e \"fs-root\")))
    (try (fs/read \"$TMP/jail/link_out\") (catch e (str/contains? e \"fs-root\")))
    (try (fs/write \"$TMP/jail/dangling\" \"pwn\") (catch e (str/contains? e \"fs-root\")))
    (try (fs/rm \"$TMP/jail\") (catch e (str/contains? e \"fs-root\"))))
"
want_fsr='("IN_JAIL" true true true true true true true)'
assert_eq "--fs-root jail enforcement (sh)" "$("$SHIMU" --pure-sh --fs-root "$TMP/jail" -p "$FSR_EXPR")" "$want_fsr"
assert_eq "--fs-root jail enforcement (c)"  "$("$C1" --fs-root "$TMP/jail" -p "$FSR_EXPR")" "$want_fsr"
assert_eq "--fs-root dangling escape blocked on disk" "$([ -e "$TMP/dangling_pwn.txt" ] && printf bad || printf safe)" "safe"

# Bundled --fs-root (BUG-045)
cat > "$TMP/b_fsr.shimu" <<EOF
(println (json/encode (list (fs/read "$TMP/jail/sub/ok.txt") (try (fs/exists? "/") (catch e (str/contains? e "fs-root"))))))
EOF
"$C1" --allow fs-read --fs-root "$TMP/jail" --bundle "$TMP/b_fsr.shimu" "$TMP/b_fsr_c" >/dev/null
"$SHIMU" --pure-sh --allow fs-read --fs-root "$TMP/jail" --bundle "$TMP/b_fsr.shimu" "$TMP/b_fsr_sh" >/dev/null
assert_eq "bundled --fs-root (c)"  "$("$TMP/b_fsr_c")"  '["IN_JAIL",true]'
assert_eq "bundled --fs-root (sh)" "$("$TMP/b_fsr_sh")" '["IN_JAIL",true]'

# list/sort-with (stability, semver/compare, error propagation)
SW_EXPR='
  (list
    (list/sort-with semver/compare (list "1.0.0" "1.0.0-alpha.2" "1.0.0-alpha.10" "0.9.0"))
    (list/sort-with (fn (a b) (- (first a) (first b))) (list (list 2 "a") (list 1 "b") (list 2 "c") (list 1 "d")))
    (try (list/sort-with (fn (a b) "nope") (list 2 1)) (catch e (str/contains? e "type mismatch"))))
'
want_sw='(("0.9.0" "1.0.0-alpha.2" "1.0.0-alpha.10" "1.0.0") ((1 "b") (1 "d") (2 "a") (2 "c")) true)'
assert_eq "list/sort-with (sh)" "$("$SHIMU" --pure-sh -p "$SW_EXPR")" "$want_sw"
assert_eq "list/sort-with (c)"  "$("$C1" -p "$SW_EXPR")" "$want_sw"

# BUG-043 (time/now-iso empty PATH), BUG-044 (regex {m,n}), BUG-046 (crypto-hash/base64 cap introspection)
assert_eq "BUG-043 time/now-iso empty PATH errors cleanly" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p '(try (time/now-iso) (catch e (str/contains? e "unavailable")))')" "true"
B6_RE='(list (re/find-all "[a-z]{2,3}" "abc") (re/replace "[a-z]{2,3}" "X" "abc") (re/match? "^[a-z]{2,3}$" "abc"))'
assert_eq "BUG-044 regex {m,n} interval parity (sh)" "$("$SHIMU" --pure-sh -p "$B6_RE")" '(("abc") "X" true)'
assert_eq "BUG-044 regex {m,n} interval parity (c)"  "$("$C1" -p "$B6_RE")" '(("abc") "X" true)'
B6_CAP='(list (sys/cap? "crypto-hash") (sys/cap? "base64") (str? (get (sys/caps) "crypto-hash")) (str? (get (sys/caps) "base64")))'
assert_eq "BUG-046 --allow core cap introspection (sh)" "$("$SHIMU" --pure-sh --allow core -p "$B6_CAP")" '(true true true true)'
assert_eq "BUG-046 --allow core cap introspection (c)"  "$("$C1" --allow core -p "$B6_CAP")" '(true true true true)'

printf '=== 17. Kitchen Sink Batch 5 (hash/sha1, b64/url-*, jwt/decode, str/shell-quote/html-escape/distance, zip-map, list/window/transpose, map/deep-merge, table/format escape, CLI --check) ===\n'
B5_EXPR='
  (list
    (hash/sha1 "")
    (hash/sha1 "abc")
    (b64/url-encode "fo")
    (b64/url-decode "Zm8")
    (b64/url-decode "Zm8=")
    (try (b64/url-decode "Zg=") (catch e (str/contains? e "invalid")))
    (try (b64/url-decode "ab+d") (catch e (str/contains? e "invalid")))
    (get (get (jwt/decode "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIiwibmFtZSI6IkpvaG4gRG9lIiwiaWF0IjoxNTE2MjM5MDIyfQ.SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c") "payload") "name")
    (str/shell-quote "a'\''b $x")
    (str/html-escape "<a href=\"x\">&'\''</a>")
    (str/distance "kitten" "sitting")
    (zip-map (list "a" "b" "c") (list 1 2))
    (list/window (list 1 2 3 4) 3)
    (list/transpose (list (list 1 2 3) (list 4 5)))
    (map/deep-merge (map "a" (map "x" 1 "y" 2)) (map "a" (map "y" nil "z" 3)))
    (table/format (list "a|b" "c\nd") (list (list "1|2" "x\ny"))))
'
want_b5='("da39a3ee5e6b4b0d3255bfef95601890afd80709" "a9993e364706816aba3e25717850c26c9cd0d89d" "Zm8" "fo" "fo" true true "John Doe" "'\''a'\''\\'\'''\''b $x'\''" "&lt;a href=&quot;x&quot;&gt;&amp;&#39;&lt;/a&gt;" 3 {"a": 1, "b": 2} ((1 2 3) (2 3 4)) ((1 4) (2 5)) {"a": {"x": 1, "y": nil, "z": 3}} "| a\\|b | c<br>d |\n| ---- | ------ |\n| 1\\|2 | x<br>y |")'
assert_eq "Batch 5 pure-core (sh)" "$("$SHIMU" --pure-sh -p "$B5_EXPR")" "$want_b5"
assert_eq "Batch 5 pure-core (c)"  "$("$C1" -p "$B5_EXPR")" "$want_b5"
assert_eq "Batch 5 zero-PATH pure-core (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B5_EXPR")" "$want_b5"

# CLI --check validates syntax without executing side effects (file, --md, --json, syntax err)
cat > "$TMP/chk_ok.shimu" <<EOF
(fs/write "$TMP/chk_must_not_exist" "bad")
(+ 1 2)
EOF
printf '(+ 1 (2 3)\n' > "$TMP/chk_bad.shimu"
assert_eq "CLI --check file (sh)" "$("$SHIMU" --pure-sh --check "$TMP/chk_ok.shimu")" "shimu check OK (2 forms)"
assert_eq "CLI --check file (c)"  "$("$C1" --check "$TMP/chk_ok.shimu")" "shimu check OK (2 forms)"
assert_eq "CLI --check --json --md README.md (sh)" "$("$SHIMU" --pure-sh --json --md --check "$DIR/README.md")" '{"ok":true,"runtime":"sh","value":{"ok":true,"forms":1}}'
assert_eq "CLI --check --json --md README.md (c)"  "$("$C1" --json --md --check "$DIR/README.md")" '{"ok":true,"runtime":"c","value":{"ok":true,"forms":1}}'
assert_eq "CLI --check did not execute side effects" "$([ -e "$TMP/chk_must_not_exist" ] && printf bad || printf safe)" "safe"
set +e
"$SHIMU" --pure-sh --check "$TMP/chk_bad.shimu" >/dev/null 2>&1; rc_chk_sh=$?
"$C1" --check "$TMP/chk_bad.shimu" >/dev/null 2>&1; rc_chk_c=$?
set -e
assert_eq "CLI --check bad syntax rc (sh)" "$rc_chk_sh" "1"
assert_eq "CLI --check bad syntax rc (c)"  "$rc_chk_c"  "1"

# BUG-050: strict 0-arg arity checks across all zero-arg sys/* and self/emit-c builtins
B50_EXPR='
  (list/all?
    (fn (ok) ok)
    (list
      (try (sys/runtime 1) (catch e (str/contains? e "at most 0")))
      (try (sys/shell 1) (catch e (str/contains? e "at most 0")))
      (try (sys/os 1) (catch e (str/contains? e "at most 0")))
      (try (sys/cwd 1) (catch e (str/contains? e "at most 0")))
      (try (sys/pid 1) (catch e (str/contains? e "at most 0")))
      (try (sys/time 1) (catch e (str/contains? e "at most 0")))
      (try (sys/version 1) (catch e (str/contains? e "at most 0")))
      (try (sys/args 1) (catch e (str/contains? e "at most 0")))
      (try (sys/caps 1) (catch e (str/contains? e "at most 0")))
      (try (sys/api 1) (catch e (str/contains? e "at most 0")))
      (try (sys/spec 1) (catch e (str/contains? e "at most 0")))
      (try (self/emit-c 1) (catch e (str/contains? e "at most 0")))))
'
assert_eq "BUG-050 strict 0-arg arity (sh)" "$("$SHIMU" --pure-sh -p "$B50_EXPR")" "true"
assert_eq "BUG-050 strict 0-arg arity (c)"  "$("$C1" -p "$B50_EXPR")" "true"

# Cycle 9 regressions: BUG-051..BUG-055 & examples/demos/security_audit.md
# BUG-051: modulo by zero exact diagnostic (no C printf format UB)
assert_eq "BUG-051 modulo-by-zero msg (sh)" "$("$SHIMU" --pure-sh -p '(try (% 1 0) (catch e e))')" '"%: modulo by zero"'
assert_eq "BUG-051 modulo-by-zero msg (c)"  "$("$C1" -p '(try (% 1 0) (catch e e))')" '"%: modulo by zero"'

# BUG-052: fs/list, fs/walk, fs/glob preserve filenames containing embedded newlines
NL_DIR="$TMP/nl_dir_test"
mkdir -p -- "$NL_DIR"
NL_FILE=$(printf '%s/line1\nline2.txt' "$NL_DIR")
printf 'ok' > "$NL_FILE"
printf 'ok' > "$NL_DIR/plain.txt"
NL_EXPR="(list (fs/list \"$NL_DIR\") (fs/walk \"$NL_DIR\") (fs/glob \"*.txt\" \"$NL_DIR\"))"
nl_sh=$("$SHIMU" --pure-sh -p "$NL_EXPR")
nl_c=$("$C1" -p "$NL_EXPR")
assert_eq "BUG-052 newline filename parity (sh == c)" "$nl_sh" "$nl_c"
assert_eq "BUG-052 newline filename count" "$("$SHIMU" --pure-sh -p "(len (fs/list \"$NL_DIR\"))")" "2"

# BUG-053: self/bundle target=sh and SHIMU_INSTALL_DIR handle leading-dash paths
DASH_DIR="$TMP/dash_b53"
mkdir -p -- "$DASH_DIR"
printf '(+ 20 22)\n' > "$DASH_DIR/s.shimu"
b53_bundle=$(cd -- "$DASH_DIR" && "$SHIMU" --pure-sh -p '(get (self/bundle "s.shimu" "-dash-sh" (map "target" "sh")) "ok")')
assert_eq "BUG-053 leading-dash sh bundle" "$b53_bundle" "true"
b53_inst=$(cd -- "$DASH_DIR" && SHIMU_INSTALL_DIR="-dash-inst" "$SHIMU" --pure-sh --install >/dev/null 2>&1 && "./-dash-inst/shimu" --pure-sh -p '(+ 20 22)')
assert_eq "BUG-053 leading-dash install dir" "$b53_inst" "42"

# BUG-054: C-target bundle escapes newlines in --fs-root (no #define preprocessor injection)
EVIL_JAIL=$(printf '%s/jail\n#error INJECTED' "$TMP")
mkdir -p -- "$EVIL_JAIL"
printf 'jailed-ok' > "$EVIL_JAIL/data.txt"
printf 'outside-nope' > "$TMP/outside_b54.txt"
printf '(print (fs/read (nth (sys/args) 0)))\n' > "$TMP/b54.shimu"
if [ -n "$C1" ] && [ -x "$C1" ]; then
  "$C1" --fs-root "$EVIL_JAIL" --bundle "$TMP/b54.shimu" "$TMP/b54_bin" >/dev/null 2>&1
  assert_eq "BUG-054 newline fs-root C bundle reads inside" "$("$TMP/b54_bin" "$EVIL_JAIL/data.txt")" "jailed-ok"
  set +e
  "$TMP/b54_bin" "$TMP/outside_b54.txt" >/dev/null 2>&1; rc_b54_esc=$?
  set -e
  assert_eq "BUG-054 newline fs-root C bundle blocks escape" "$rc_b54_esc" "1"
fi

# BUG-055: self/compile verifies relative filename without / under clean PATH
REL_DIR="$TMP/rel_b55"
mkdir -p -- "$REL_DIR"
if [ -n "$C1" ] && [ -x "$C1" ]; then
  b55_sh=$(cd -- "$REL_DIR" && PATH="/usr/bin:/bin" "$SHIMU" --pure-sh -p '(get (self/compile "rel_sh") "verified")')
  b55_c=$(cd -- "$REL_DIR" && PATH="/usr/bin:/bin" "$C1" -p '(get (self/compile "rel_c") "verified")')
  assert_eq "BUG-055 self/compile relative verify (sh)" "$b55_sh" "true"
  assert_eq "BUG-055 self/compile relative verify (c)"  "$b55_c"  "true"
fi

# BUG-056: python3 regex backend matches POSIX ERE (C/awk) with re.DOTALL on '.' vs '\n'
assert_eq "BUG-056 re/match? dot-nl (sh)" "$("$SHIMU" --pure-sh -p '(list (re/match? "a.b" "a\nb") (re/replace "a.b" "X" "a\nb") (re/find-all "a.b" "a\nb aXb"))')" '(true "X" ("a\nb" "aXb"))'
assert_eq "BUG-056 re/match? dot-nl (c)"  "$("$C1" -p '(list (re/match? "a.b" "a\nb") (re/replace "a.b" "X" "a\nb") (re/find-all "a.b" "a\nb aXb"))')" '(true "X" ("a\nb" "aXb"))'

# BUG-057: json/parse rejects \u0000 instead of silently dropping NUL
assert_eq "BUG-057 json/parse rejects u0000 (sh)" "$("$SHIMU" --pure-sh -p '(try (json/parse "\"a\\u0000b\"") (catch e (str/contains? e "NUL")))')" "true"
assert_eq "BUG-057 json/parse rejects u0000 (c)"  "$("$C1" -p '(try (json/parse "\"a\\u0000b\"") (catch e (str/contains? e "NUL")))')" "true"

# BUG-058: --check --md and --md report 1-indexed block number on multi-block errors
cat > "$TMP/md_blk2_err.md" <<'EOF'
# Block 1
```shimu
(def a 1)
```
# Block 2
```shimu
(def x (+ 1 2
```
EOF
set +e
md2_sh=$("$SHIMU" --pure-sh --check --md "$TMP/md_blk2_err.md" 2>&1)
md2_c=$("$C1" --check --md "$TMP/md_blk2_err.md" 2>&1)
set -e
assert_eq "BUG-058 --check --md block number (sh)" "$md2_sh" "shimu error: md block 2: parse error (line 1): unclosed '('"
assert_eq "BUG-058 --check --md block number (c)"  "$md2_c"  "shimu error: md block 2: parse error (line 1): unclosed '('"

# BUG-059: -e/-p followed by positional args passes them to (sys/args) without opening as file
assert_eq "BUG-059 -p positional args (sh)" "$("$SHIMU" --pure-sh -p '(sys/args)' foo bar)" '("foo" "bar")'
assert_eq "BUG-059 -p positional args (c)"  "$("$C1" -p '(sys/args)' foo bar)" '("foo" "bar")'

# Showcase example: examples/demos/security_audit.md (--check, --allow core, sh == c parity)
assert_eq "security_audit.md --check (sh)" "$("$SHIMU" --pure-sh --check --md "$DIR/examples/demos/security_audit.md")" "shimu check OK (22 forms)"
assert_eq "security_audit.md --check (c)"  "$("$C1" --check --md "$DIR/examples/demos/security_audit.md")" "shimu check OK (22 forms)"
sa_sh=$("$SHIMU" --pure-sh --allow core --md --json "$DIR/examples/demos/security_audit.md" | sed 's/"runtime":"sh"/"runtime":"X"/')
sa_c=$("$C1" --allow core --md --json "$DIR/examples/demos/security_audit.md" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "security_audit.md --allow core parity (sh == c)" "$sa_sh" "$sa_c"

# Cycle 10: b64/url-encode-bytes, b64/url-decode-bytes, gensym & BUG-061 (eval/load/deep-AST recursion guards)
C10_EXPR='
  (do
    (defmacro c10-add (a b) (let ((g (gensym "tmp"))) `(let ((,g ,a)) (+ ,g ,b))))
    (let ((tmp 100) (bs (list 0 1 2 251 255)))
      (list
        (b64/url-encode-bytes bs)
        (= (b64/url-decode-bytes (b64/url-encode-bytes bs)) bs)
        (b64/url-decode-bytes "AA")
        (try (b64/url-decode-bytes "AP+=") (catch e "plus"))
        (c10-add 7 tmp)
        (to-str (gensym "x"))
        (try (gensym "bad space") (catch e "ws"))
        (do (def ev-self (quote (eval ev-self))) (try (eval ev-self) (catch e (str/contains? e "depth"))))
        (let ((ast 1) (i 0)) (while (< i 700) (set! ast (list (quote +) 1 ast)) (set! i (+ i 1))) (try (eval ast) (catch e (str/contains? e "depth")))))))
'
want_c10='("AAEC-_8" true (0) "plus" 107 "x__2" "ws" true true)'
assert_eq "Cycle 10 b64/url-*-bytes + gensym + BUG-061 (sh)" "$("$SHIMU" --pure-sh -p "$C10_EXPR")" "$want_c10"
assert_eq "Cycle 10 b64/url-*-bytes + gensym + BUG-061 (c)"  "$("$C1" -p "$C10_EXPR")" "$want_c10"
assert_eq "Cycle 10 zero-PATH b64/url-*-bytes + gensym (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p '(list (b64/url-encode-bytes (list 0 255)) (b64/url-decode-bytes "AP8") (to-str (gensym)))')" '("AP8" (0 255) "G__1")'
printf '(load "%s/cyc_c10.shimu")\n' "$TMP" > "$TMP/cyc_c10.shimu"
assert_eq "BUG-061 circular load catchable (sh)" "$("$SHIMU" --pure-sh -p "(list (try (load \"$TMP/cyc_c10.shimu\") (catch e (str/contains? e \"depth\"))) (+ 1 2))")" "(true 3)"
assert_eq "BUG-061 circular load catchable (c)"  "$("$C1" -p "(list (try (load \"$TMP/cyc_c10.shimu\") (catch e (str/contains? e \"depth\"))) (+ 1 2))")" "(true 3)"

# Cycle 11 (BUG-062): structural recursion depth guards (limit 512) catchable across sh and C
C11_EXPR='
  (let ((x 1) (y 1) (m1 (map "k" 1)) (m2 (map "k" 2)) (i 0))
    (while (< i 530)
      (set! x (list x)) (set! y (list y))
      (set! m1 (map "a" m1)) (set! m2 (map "a" m2))
      (set! i (+ i 1)))
    (list
      (try (to-str x) (catch e (str/contains? e "depth")))
      (try (repr x) (catch e (str/contains? e "depth")))
      (try (json/encode x) (catch e (str/contains? e "depth")))
      (try (json/encode x true) (catch e (str/contains? e "depth")))
      (try (= x y) (catch e (str/contains? e "depth")))
      (try (map/deep-merge m1 m2) (catch e (str/contains? e "depth")))
      (try (json/merge-patch m1 m2) (catch e (str/contains? e "depth")))
      (try (eval (list (quote quasiquote) x)) (catch e (str/contains? e "depth")))
      (try (assoc-in (map) (str/chars (str/repeat "a" 520)) 1) (catch e (str/contains? e "depth")))))
'
want_c11='(true true true true true true true true true)'
assert_eq "BUG-062 structural depth guards (dash)" "$(dash "$SHIMU" --pure-sh -p "$C11_EXPR")" "$want_c11"
assert_eq "BUG-062 structural depth guards (c)"    "$("$C1" -p "$C11_EXPR")" "$want_c11"

# `fs/rm` and `fs/mv` refuse `.`, `..` and `link/`, and delete nothing. These tests must never use `/`, because an error in the guard deletes the disk.
FS_GUARD='(let ((t (fn (f) (try (f) (catch e e)))))
  (list (t (fn () (fs/rm "."))) (t (fn () (fs/rm ".."))) (t (fn () (fs/rm "in/."))) (t (fn () (fs/rm "in/../"))) (t (fn () (fs/rm "ln/"))) (t (fn () (fs/mv "." "../up")))
        (t (fn () (fs/mv "lnf" "f.txt"))) (fs/read "f.txt") (fs/list ".") (fs/list "in") (t (fn () (fs/rm "f.txt/x"))) (t (fn () (fs/rm "ln"))) (fs/list "in")))'
FS_GUARD_WANT='("fs/rm: cannot remove '"'.'"' (the root, '"'.' or '..'"')" "fs/rm: cannot remove '"'..'"' (the root, '"'.' or '..'"')" "fs/rm: cannot remove '"'in/.'"' (the root, '"'.' or '..'"')" "fs/rm: cannot remove '"'in/../'"' (the root, '"'.' or '..'"')" "fs/rm: failed for '"'ln/'"'" "fs/mv: cannot move '"'.'"' (the root, '"'.' or '..'"')" "fs/mv: failed '"'lnf' -> 'f.txt'"'" "data" ("f.txt" "in" "ln" "lnf") ("keep") true true ("keep"))'
for eng in c sh; do
  mkdir -p "$TMP/fs_guard_$eng/work/in"
  printf data > "$TMP/fs_guard_$eng/work/f.txt"; printf k > "$TMP/fs_guard_$eng/work/in/keep"
  ln -s in "$TMP/fs_guard_$eng/work/ln"; ln -s f.txt "$TMP/fs_guard_$eng/work/lnf"
done
assert_eq "fs/rm and fs/mv guards (c)"  "$(cd "$TMP/fs_guard_c/work" && "$C1" -p "$FS_GUARD")" "$FS_GUARD_WANT"
assert_eq "fs/rm and fs/mv guards (sh)" "$(cd "$TMP/fs_guard_sh/work" && "$SHIMU" --pure-sh -p "$FS_GUARD")" "$FS_GUARD_WANT"

# The same permissions and the same error order in the two engines
FS_MODES='(let ((t (fn (f) (try (f) (catch e e)))) (mode (fn (p) (get (fs/stat p) "mode"))))
  (fs/write "x.sh" "#!") (fs/chmod "x.sh" 493) (fs/copy "x.sh" "y.sh") (fs/symlink "made" "dangling") (fs/copy "x.sh" "dangling")
  (fs/write-atomic "suid" "s" 2541) (fs/mkdir "shut/d") (fs/chmod "shut" 0)
  (let ((r (list (mode "y.sh") (mode "made") (mode "suid") (t (fn () (fs/rm "shut/d"))) (t (fn () (fs/list "shut/d")))
                 (t (fn () (assoc (map) 1))) (t (fn () (assoc (map) 1 2 3))) (t (fn () (hash/hmac-sha1-bytes (list -1) "a"))) (t (fn () (json/parse "\"\\\xe9\""))) (t (fn () (json/parse (str "[" "\xff" "]")))))))
    (fs/chmod "shut" 448) (str (json/encode (list/map (fn (x) (if (str? x) (hex/encode x) x)) r)))))'
for eng in c sh; do mkdir -p "$TMP/fs_modes_$eng"; done
if [ "$(id -u)" -ne 0 ]; then
  fs_modes_c=$(umask 022; cd "$TMP/fs_modes_c" && "$C1" -e "(println $FS_MODES)")
  assert_contains "fs/copy keeps the permissions and fs/write-atomic keeps setuid (c)" "$fs_modes_c" "[493,420,2541,"
  assert_eq "fs permissions and error order (sh)" "$(umask 022; cd "$TMP/fs_modes_sh" && "$SHIMU" --pure-sh -e "(println $FS_MODES)")" "$fs_modes_c"
  # In a jail, a folder without permissions is inside the root, and a link to such a folder outside is not
  FS_SHUT='(let ((t (fn (f) (try (f) (catch e e))))) (list (t (fn () (fs/mkdir "shut"))) (t (fn () (fs/list "shut"))) (t (fn () (fs/list "in"))) (t (fn () (fs/list "out"))) (t (fn () (fs/list "../outshut"))) (t (fn () (fs/mkdir "out/x"))) (t (fn () (fs/realpath "shut")))))'
  FS_SHUT_WANT="(true \"fs/list: cannot list 'shut': permission denied\" \"fs/list: cannot list 'in': permission denied\" \"path outside fs-root: out\" \"path outside fs-root: ../outshut\" \"path outside fs-root: out/x\" \"$(cd -P "$TMP" && pwd -P)/fs_shut/root/shut\")"
  mkdir -p "$TMP/fs_shut/root/shut" "$TMP/fs_shut/outshut"
  ln -s shut "$TMP/fs_shut/root/in"; ln -s ../outshut "$TMP/fs_shut/root/out"
  chmod 0 "$TMP/fs_shut/root/shut" "$TMP/fs_shut/outshut"
  assert_eq "folder without permissions in a jail (c)"  "$(cd "$TMP/fs_shut/root" && "$C1" --fs-root . -p "$FS_SHUT")" "$FS_SHUT_WANT"
  assert_eq "folder without permissions in a jail (sh)" "$(cd "$TMP/fs_shut/root" && "$SHIMU" --pure-sh --fs-root . -p "$FS_SHUT")" "$FS_SHUT_WANT"
  chmod 700 "$TMP/fs_shut/root/shut" "$TMP/fs_shut/outshut"
fi

# Padding to a large width takes log2(width) steps
assert_eq "str/pad-right to 1000001 bytes (sh)" "$("$SHIMU" --pure-sh -p '(list (str/len (str/pad-right "a" 1000001 "xyz")) (str/len (ansi/pad-left "a" 1000001 "xyz")))')" "(1000001 1000001)"

# `re/*` in sh is a matcher in awk. The match is the longest one, as in the C engine, and each error has the same text.
RE_CASES='(let ((t (fn (f) (try (f) (catch e e)))) (all (fn (p s) (try (re/find-all p s) (catch e e)))))
  (println (json/encode (list (all "a|ab" "ab") (re/replace "a|ab" "X" "abab") (all "(ab?)(bc)?" "abc") (all "(a|ab)(c|bcd)" "abcd") (all "a**" "aa") (all "a+?" "aa") (all "x*" "axxb")
        (all "\\ba" "aaa a") (all "\\<[a-z]" "ab cd") (re/match? "()" "") (re/match? "a||b" "") (re/match? ")" ")") (all "[]a]+" "a]b") (len (all "[^]]" "]é")) (all "a{,2}" "aaa")
        (all "[[:digit:]-]+" "1-2 x") (all "b\n+c|x" "ab\n\ncx:+\nx") (re/replace "\n" "" "a\nb\n") (re/replace "$" "::0" "a\n") (all "^a" "aa") (re/match? "\\w\\W" "a-")
        (len (re/find-all "[a-z]+" (str/repeat "ab 12 " 3000))) (re/match? (str (str/repeat "(" 2000) "a" (str/repeat ")" 2000)) "a")
        (let ((big (str (str/repeat "x" 8180) "ab-cd-ab" (str/repeat "y" 131072) "ab"))) (list (re/find-all "b-cd-a|yab" big) (len (re/replace "[xy]" "" big)))) (len (re/find-all "a\nb" (str/repeat "a\nb\n" 50000))))))
  (for (p (list "*a" "a|*" "(a" "[a" "[" "[c-a]" "[[:foo:]]" "a{2" "a{2,1}" "a{x}" "a{40000}" "a\\" "\\1" "{")) (println (nth (str/split (t (fn () (re/match? p "a"))) "regex: ") 1))))'
RE_WANT='[["ab"],"XX",["abc"],["abcd"],["aa"],["aa"],["","xx",""],["a","a"],["a","c"],true,true,true,["a]"],2,["aa","a"],["1-2"],["b\n\nc","x","x"],"ab","a\n::0",["a"],true,3000,true,[["b-cd-a","yab"],10],50000]
Invalid preceding regular expression
Invalid preceding regular expression
Unmatched ( or \(
Unmatched [, [^, [:, [., or [=
Invalid regular expression
Invalid range end
Invalid character class name
Unmatched \{
Invalid content of \{\}
Invalid content of \{\}
Regular expression too big
Trailing backslash
Invalid back reference
Invalid preceding regular expression'
re_sh=$("$SHIMU" --pure-sh --allow core,regex -e "$RE_CASES"); assert_eq "re/* longest match and error texts (sh)" "$re_sh" "$RE_WANT"
if [ "$(uname -s)" = Linux ]; then assert_eq "re/* sh and C give the same results" "$("$C1" --allow core,regex -e "$RE_CASES")" "$re_sh"; fi
for awk_bin in gawk mawk original-awk; do
  command -v "$awk_bin" >/dev/null 2>&1 || continue
  mkdir -p "$TMP/awk_$awk_bin"; ln -sf "$(command -v "$awk_bin")" "$TMP/awk_$awk_bin/mawk"
  assert_eq "re/* with $awk_bin" "$(PATH="$TMP/awk_$awk_bin:$PATH" "$SHIMU" --pure-sh --allow core,regex -e "$RE_CASES")" "$RE_WANT"
done

# A new mode removes the setuid bit of a folder also
for eng in "$C1" "$SHIMU --pure-sh"; do
  mkdir -p "$TMP/sgid"; assert_eq "fs/chmod on a folder ($eng)" "$($eng -p "(list (fs/chmod \"$TMP/sgid\" 1472) (get (fs/stat \"$TMP/sgid\") \"mode\") (fs/chmod \"$TMP/sgid\" \"0700\") (get (fs/stat \"$TMP/sgid\") \"mode\"))")" "(true 1472 true 448)"
done

# A program that cannot start, a killed command and a bad signal give the same result in the two engines
PX_EXPR='(let ((t (fn (f) (try (f) (catch e e))))) (list (proc/run (list "nosuchcmd")) (proc/run (list "")) (proc/run (list "/")) (proc/run (list "nosuch") (map "timeout_ms" 2000)) (proc/run (list "echo" "x") (map "env" (map "PATH" "/nope")))
  (sh/exec "kill -9 $$") (sh/exec "echo a; echo b >&2; exit 3") (t (fn () (proc/kill (map "id" 0) "BAD"))) (t (fn () (import "./none.shimu" 5)))))'
PX_WANT="({\"code\": 127, \"out\": \"\", \"err\": \"proc/run: exec failed for 'nosuchcmd': No such file or directory\\n\"} {\"code\": 127, \"out\": \"\", \"err\": \"proc/run: exec failed for '': No such file or directory\\n\"} {\"code\": 127, \"out\": \"\", \"err\": \"proc/run: exec failed for '/': Permission denied\\n\"} {\"code\": 127, \"out\": \"\", \"err\": \"proc/run: exec failed for 'nosuch': No such file or directory\\n\"} {\"code\": 127, \"out\": \"\", \"err\": \"proc/run: exec failed for 'echo': No such file or directory\\n\"} {\"code\": 137, \"out\": \"\"} {\"code\": 3, \"out\": \"a\\nb\\n\"} \"proc/kill: invalid or closed handle\" \"import prefix: type mismatch (expected str, got int)\")"
assert_eq "programs that cannot start (sh)" "$("$SHIMU" --pure-sh -p "$PX_EXPR")" "$PX_WANT"
assert_eq "programs that cannot start (c)"  "$("$C1" -p "$PX_EXPR")" "$PX_WANT"

# The limit of `audio/seq` comes before the work
AQ_EXPR='(list (try (audio/seq "C4:60000 C4:60000 C4:60000") (catch e e)) (try (audio/seq "C4:60000 H9") (catch e e)) (len (audio/seq "C4:10 r:10" (map "sample_rate" 8000))))'
assert_eq "audio/seq finds the limit before it computes (sh)" "$("$SHIMU" --pure-sh -p "$AQ_EXPR")" "$("$C1" -p "$AQ_EXPR")"

# Cycle 12 (BUG-063..065): fs/copy self-truncation guard, fs/mv same-file parity, allocation-bomb guards
printf 'PRECIOUS_C12' > "$TMP/c12_f.txt"
ln -s "$TMP/c12_f.txt" "$TMP/c12_sym.txt"
C12_FS_EXPR="(list (try (fs/copy \"$TMP/c12_f.txt\" \"$TMP/c12_f.txt\") (catch e (str/contains? e \"same file\"))) (try (fs/copy \"$TMP/c12_f.txt\" \"$TMP/c12_sym.txt\") (catch e (str/contains? e \"same file\"))) (fs/mv \"$TMP/c12_f.txt\" \"$TMP/c12_f.txt\") (fs/read \"$TMP/c12_f.txt\"))"
assert_eq "BUG-063/064 fs/copy & fs/mv self-file (sh)" "$("$SHIMU" --pure-sh -p "$C12_FS_EXPR")" '(true true true "PRECIOUS_C12")'
assert_eq "BUG-063/064 fs/copy & fs/mv self-file (c)"  "$("$C1" -p "$C12_FS_EXPR")" '(true true true "PRECIOUS_C12")'
C12_LIM_EXPR='(list (try (str/repeat "abcd" 4611686018427387904) (catch e (str/contains? e "exceeds limit"))) (try (str/pad-left "a" 100000000 "x") (catch e (str/contains? e "exceeds limit"))) (try (str/pad-right "a" 100000000 "x") (catch e (str/contains? e "exceeds limit"))) (try (str/pad-center "a" 100000000 "x") (catch e (str/contains? e "exceeds limit"))) (try (range -9223372036854775808 9223372036854775807) (catch e (str/contains? e "exceeds limit"))))'
assert_eq "BUG-065 allocation-bomb guards (sh)" "$("$SHIMU" --pure-sh -p "$C12_LIM_EXPR")" "(true true true true true)"
assert_eq "BUG-065 allocation-bomb guards (c)"  "$("$C1" -p "$C12_LIM_EXPR")" "(true true true true true)"

# Cycle 13 (BUG-066..069): http/req header/method token validation, bad TMPDIR catchability, val_to_str propagation, str/distance cap
C13_EXPR='
  (let ((x (list 1)) (i 0))
    (while (< i 540) (set! x (list x)) (set! i (+ i 1)))
    (list
      (try (http/req (map "url" "http://127.0.0.1:1/x" "headers" (map "X:Bad" "1"))) (catch e (str/contains? e "invalid header name")))
      (try (http/req (map "url" "http://127.0.0.1:1/x" "headers" (map "" "1"))) (catch e (str/contains? e "invalid header name")))
      (try (http/req (map "url" "http://127.0.0.1:1/x" "method" "GET/1.1")) (catch e (str/contains? e "invalid HTTP method")))
      (try (http/req (map "url" "http://127.0.0.1:1/x" "headers" (map "X-Deep" x))) (catch e (str/contains? e "depth")))
      (try (proc/run (list "true") (map "env" (map "DEEP_V" x))) (catch e (str/contains? e "depth")))
      (try (str/distance (str/repeat "a" 600) (str/repeat "b" 600)) (catch e (str/contains? e "too large")))))
'
assert_eq "Cycle 13 BUG-066/068/069 guards (sh)" "$("$SHIMU" --pure-sh -p "$C13_EXPR")" "(true true true true true true)"
assert_eq "Cycle 13 BUG-066/068/069 guards (c)"  "$("$C1" -p "$C13_EXPR")" "(true true true true true true)"
assert_eq "BUG-067 bad TMPDIR catchable proc/run (dash)" "$(TMPDIR="$TMP/no_such_tmp_dir" dash "$SHIMU" --pure-sh -p '(try (proc/run (list "true")) (catch e (str/contains? e "temp")))')" "true"
assert_eq "BUG-067 bad TMPDIR catchable proc/run (bash --posix)" "$(TMPDIR="$TMP/no_such_tmp_dir" bash --posix "$SHIMU" --pure-sh -p '(try (proc/run (list "true")) (catch e (str/contains? e "temp")))')" "true"
assert_eq "BUG-067 bad TMPDIR catchable http/req (sh)" "$(TMPDIR="$TMP/no_such_tmp_dir" dash "$SHIMU" --pure-sh -p '(try (http/req (map "url" "http://127.0.0.1:1/x")) (catch e (str/contains? e "temp")))')" "true"
assert_eq "BUG-067 bad TMPDIR catchable http/req (c)"  "$(TMPDIR="$TMP/no_such_tmp_dir" "$C1" -p '(try (http/req (map "url" "http://127.0.0.1:1/x")) (catch e (str/contains? e "temp")))')" "true"
set +e
c13_p_sh=$("$SHIMU" --pure-sh -p '(let ((x 1) (i 0)) (while (< i 540) (set! x (list x)) (set! i (+ i 1))) x)' 2>&1); c13_rc_sh=$?
c13_p_c=$("$C1" -p '(let ((x 1) (i 0)) (while (< i 540) (set! x (list x)) (set! i (+ i 1))) x)' 2>&1); c13_rc_c=$?
set -e
assert_eq "BUG-068 -p deep result exits 1 (sh == c)" "${c13_rc_sh}:${c13_rc_c}" "1:1"

# Cycle 14 (BUG-070, dep_scheduler.shimu, standalone --bundle flag-hijack immunity)
mkdir -p "$TMP/c14_d1" "$TMP/c14_d2"
printf 'KEEP_C14' > "$TMP/c14_d1/f.txt"
printf 'KEEP_C14' > "$TMP/c14_d2/f.txt"
assert_eq "BUG-070 fs/mv file into own parent dir (sh)" "$("$SHIMU" --pure-sh -p "(list (fs/mv \"$TMP/c14_d1/f.txt\" \"$TMP/c14_d1\") (fs/read \"$TMP/c14_d1/f.txt\"))")" '(true "KEEP_C14")'
assert_eq "BUG-070 fs/mv file into own parent dir (c)"  "$("$C1" -p "(list (fs/mv \"$TMP/c14_d2/f.txt\" \"$TMP/c14_d2\") (fs/read \"$TMP/c14_d2/f.txt\"))")" '(true "KEEP_C14")'
assert_eq "dep_scheduler.shimu --check (sh)" "$("$SHIMU" --pure-sh --check "$DIR/examples/demos/dep_scheduler.shimu")" "shimu check OK (13 forms)"
assert_eq "dep_scheduler.shimu --check (c)"  "$("$C1" --check "$DIR/examples/demos/dep_scheduler.shimu")" "shimu check OK (13 forms)"
ds_sh=$("$SHIMU" --pure-sh --allow core --json "$DIR/examples/demos/dep_scheduler.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
ds_c=$("$C1" --allow core --json "$DIR/examples/demos/dep_scheduler.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "dep_scheduler.shimu --allow core parity (sh == c)" "$ds_sh" "$ds_c"

# Cycle 15 (Batch 6): radix to-int, int/format, str/count, str/const-eq?, hash/hmac-sha1
B6_EXPR='
  (list
    (hash/hmac-sha1 "Jefe" "what do ya want for nothing?")
    (hash/hmac-sha1 (str/repeat "k" 80) "Test Using Larger Than Block-Size Key - Hash Key First")
    (to-int "deadBEEF" 16)
    (to-int " -101010 " 2)
    (to-int "-8000000000000000" 16)
    (try (to-int "8000000000000000" 16) (catch e (str/contains? e "overflow")))
    (int/format 255 16)
    (int/format (- -9223372036854775807 1) 16)
    (list/all? (fn (r) (= (to-int (int/format (- -9223372036854775807 1) r) r) (- -9223372036854775807 1))) (range 2 37))
    (str/count "aaaa" "aa")
    (str/count "a\\b\\c*d[x][x]" "\\")
    (str/count "abc" "")
    (str/const-eq? "abc" "abc")
    (str/const-eq? "abc" "abd")
    (str/const-eq? "ab" "abc"))
'
want_b6='("effcdf6ae5eb2fa2d27416d5f184df9c259a7c79" "a08bbef5673f2c2a8bc6faf91fb5fb9b5ef7da35" 3735928559 -42 -9223372036854775808 true "ff" "-8000000000000000" true 2 2 4 true false false)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 6 pure-core & HMAC-SHA1 ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B6_EXPR")" "$want_b6"
done
assert_eq "Batch 6 pure-core & HMAC-SHA1 (c)" "$("$C1" -p "$B6_EXPR")" "$want_b6"
assert_eq "Batch 6 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B6_EXPR")" "$want_b6"
assert_eq "Batch 6 --deny crypto-hash hmac-sha1 (sh)" "$("$SHIMU" --pure-sh --deny crypto-hash -p '(try (hash/hmac-sha1 "k" "m") (catch e e))')" '"capability denied: crypto-hash"'
assert_eq "Batch 6 --deny crypto-hash hmac-sha1 (c)"  "$("$C1" --deny crypto-hash -p '(try (hash/hmac-sha1 "k" "m") (catch e e))')" '"capability denied: crypto-hash"'

# Cycle 16 (BUG-072): json/parse rejects unpaired UTF-16 surrogates while preserving valid emoji pairs
C16_EXPR='(list (json/parse "\"\\uD83D\\uDE00\"") (try (json/parse "\"\\uD800\"") (catch e (str/contains? e "surrogate"))) (try (json/parse "\"\\uDC00\"") (catch e (str/contains? e "surrogate"))) (try (json/parse "\"\\uD800\\u0041\"") (catch e (str/contains? e "surrogate"))) (try (json/parse "\"\\uD800\\uD800\"") (catch e (str/contains? e "surrogate"))))'
want_c16='("😀" true true true true)'
assert_eq "BUG-072 json/parse UTF-16 surrogates (sh)" "$("$SHIMU" --pure-sh -p "$C16_EXPR")" "$want_c16"
assert_eq "BUG-072 json/parse UTF-16 surrogates (c)"  "$("$C1" -p "$C16_EXPR")" "$want_c16"

# Cycle 17 (BUG-073/074): clean stderr on caught fs/write & bad trace path, POSIX 8-bit sys/exit parity
c17_werr_sh=$(dash "$SHIMU" --pure-sh -p "(try (fs/write \"$TMP/no_dir_c17/f\" \"x\") (catch e \"caught\"))" 2>&1)
c17_werr_c=$("$C1" -p "(try (fs/write \"$TMP/no_dir_c17/f\" \"x\") (catch e \"caught\"))" 2>&1)
assert_eq "BUG-073 caught fs/write clean stderr (sh)" "$c17_werr_sh" '"caught"'
assert_eq "BUG-073 caught fs/write clean stderr (c)"  "$c17_werr_c"  '"caught"'
c17_terr_sh=$(dash "$SHIMU" --pure-sh --trace-effects "$TMP/no_dir_c17/tr.jsonl" -p '(fs/exists? "/")' 2>&1)
c17_terr_c=$("$C1" --trace-effects "$TMP/no_dir_c17/tr.jsonl" -p '(fs/exists? "/")' 2>&1)
assert_eq "BUG-073 unwritable trace path clean stderr (sh)" "$c17_terr_sh" "true"
assert_eq "BUG-073 unwritable trace path clean stderr (c)"  "$c17_terr_c"  "true"
set +e
c17_ex_sh_err=$(dash "$SHIMU" --pure-sh -e '(sys/exit -1)' 2>&1); c17_ex_sh_rc=$?
c17_ex_c_err=$("$C1" -e '(sys/exit -1)' 2>&1); c17_ex_c_rc=$?
set -e
assert_eq "BUG-074 sys/exit -1 exit 255 + empty stderr (sh == c)" "${c17_ex_sh_rc}:${c17_ex_sh_err}|${c17_ex_c_rc}:${c17_ex_c_err}" "255:|255:"

# Cycle 18 (BUG-075/076): RFC 6901 json/ptr invalid ~ escapes & accurate --help Usage
C18_EXPR='(list (json/ptr (map "~1" "ok" "a/b" 7) "/~01") (json/ptr (map "~1" "ok" "a/b" 7) "/a~1b") (try (json/ptr (map "~2" 1) "/~2") (catch e (str/contains? e "invalid escape"))) (try (json/ptr (map "~" 1) "/~") (catch e (str/contains? e "invalid escape"))) (try (json/ptr (map "~/" 1) "/~~1") (catch e (str/contains? e "invalid escape"))))'
assert_eq "BUG-076 RFC 6901 json/ptr escapes (sh)" "$("$SHIMU" --pure-sh -p "$C18_EXPR")" '("ok" 7 true true true)'
assert_eq "BUG-076 RFC 6901 json/ptr escapes (c)"  "$("$C1" -p "$C18_EXPR")" '("ok" 7 true true true)'
assert_eq "BUG-075 --help Usage line (sh)" "$("$SHIMU" --pure-sh --help | sed -n '2p')" "Usage: shimu [options] [--] [file.shimu | -] [args...]"
assert_eq "BUG-075 --help Usage line (c)"  "$("$C1" --help | sed -n '2p')" "Usage: shimu [options] [--] [file.shimu | -] [args...]"

# Cycle 19 (BUG-077): inherited CDPATH must not corrupt --fs-root, proc/run cwd, or --json stdout while still visible to env/get & children
mkdir -p "$TMP/c19_sub/rel"
printf 'CDPATH_OK' > "$TMP/c19_sub/rel/f.txt"
c19_res=$(cd "$TMP/c19_sub" && CDPATH="$TMP:$TMP/c19_sub" dash "$SHIMU" --pure-sh --fs-root rel --json -e '(list (fs/read "rel/f.txt") (env/get "CDPATH") (get (proc/run (list "sh" "-c" "printf %s \"$CDPATH\"") (map "cwd" "rel")) "out"))')
assert_eq "BUG-077 CDPATH isolation & preservation (dash)" "$c19_res" "{\"ok\":true,\"runtime\":\"sh\",\"value\":[\"CDPATH_OK\",\"$TMP:$TMP/c19_sub\",\"$TMP:$TMP/c19_sub\"]}"

# Cycle 21 (Batch 7): NUL-safe binary crypto (hash/*-bytes) + RFC 4648 Base32 (b32/*-bytes) + RFC 6238 TOTP example
B7_EXPR='
  (list
    (b32/encode-bytes (list 102 111 111 98 97 114))
    (b32/decode-bytes "mzxw6ytboi")
    (= (b32/decode-bytes (b32/encode-bytes (range 0 256))) (range 0 256))
    (try (b32/decode-bytes "MZ======") (catch e (str/contains? e "invalid")))
    (try (b32/decode-bytes "AAA") (catch e (str/contains? e "invalid")))
    (hash/sha256-bytes (list 0 0 0 0))
    (hash/sha1-bytes (list 0 0 0 0))
    (hash/hmac-sha256-bytes (list 0 1 2) (list 0 255 0))
    (hash/hmac-sha1-bytes (list 0 1 2) (list 0 255 0)))
'
want_b7='("MZXW6YTBOI======" (102 111 111 98 97 114) true true true "df3f619804a92fdb4057192dc43dd748ea778adc52bc498ce80524c014b81119" "9069ca78e7450a285173431b3e52c5c25299e473" "afe1719521c9029367a8f064a383740d9e4c04e9b444f50d0627553c341973c5" "e910297e1aa2039359425757412f10ed12c95ae9")'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 7 binary crypto & Base32 ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B7_EXPR")" "$want_b7"
done
assert_eq "Batch 7 binary crypto & Base32 (c)" "$("$C1" -p "$B7_EXPR")" "$want_b7"
assert_eq "Batch 7 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B7_EXPR")" "$want_b7"
assert_eq "Batch 7 --deny crypto-hash binary (sh)" "$("$SHIMU" --pure-sh --deny crypto-hash -p '(try (hash/sha256-bytes (list 0)) (catch e e))')" '"capability denied: crypto-hash"'
assert_eq "Batch 7 --deny crypto-hash binary (c)"  "$("$C1" --deny crypto-hash -p '(try (hash/sha256-bytes (list 0)) (catch e e))')" '"capability denied: crypto-hash"'
totp_sh=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow core --json "$DIR/examples/demos/totp_2fa.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
totp_c=$("$C1" --allow core --json "$DIR/examples/demos/totp_2fa.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "totp_2fa.shimu RFC 6238 zero-PATH parity (sh == c)" "$totp_sh" "$totp_c"

# Cycle 22 (BUG-078..081): math/eval sci-notation sandbox escape & paren balance, jq -- option injection, depth-error propagation & bundle stderr
C22_EXPR='
  (let ((d (let ((x 1) (i 0)) (while (< i 520) (set! x (list x)) (set! i (+ i 1))) x)))
    (list
      (try (math/eval "1e1system(0)") (catch e (str/contains? e "disallowed")))
      (try (math/eval "1), (2") (catch e (str/contains? e "unbalanced")))
      (math/eval "1e2 + 2.5e-1")
      (try (json/query "{}" "--version") (catch e (str/contains? e "json/query:")))
      (json/query "5" "-.")
      (try (error d) (catch e (str/contains? e "depth")))
      (try (assert false d) (catch e (str/contains? e "depth")))
      (try (assert-eq d 1) (catch e (str/contains? e "depth")))
      (try (dbg d) (catch e (str/contains? e "depth")))
      (try (str/template "x={{k}}" (map "k" d)) (catch e (str/contains? e "depth")))))
'
want_c22='(true true "100.25" true "-5" true true true true true)'
assert_eq "Cycle 22 BUG-078..081 security & depth guards (sh)" "$("$SHIMU" --pure-sh -p "$C22_EXPR" 2>&1)" "$want_c22"
assert_eq "Cycle 22 BUG-078..081 security & depth guards (c)"  "$("$C1" -p "$C22_EXPR" 2>&1)" "$want_c22"

# Cycle 23 (Batch 8): custom-charset str/trim, str/trim-left, str/trim-right, list/scan & map/from-entries
B8_EXPR='
  (list
    (str/trim "  hi  ") (str/trim-left "  hi  ") (str/trim-right "  hi  ")
    (str/trim "///a/b///" "/") (str/trim-left "///a/b///" "/") (str/trim-right "///a/b///" "/")
    (str/trim "abc" "") (str/trim "*?[]\\-^!ok!*?\\" "*?[]\\-^!")
    (list/scan + 10 (list)) (list/scan + 0 (list 1 2 3 4))
    (list/scan (fn (a r) (+ a (nth (list/scan + 0 r) -1))) 0 (list (list 1 2) (list 3 4)))
    (map/from-entries (list))
    (= (map/from-entries (entries (map "a" 1 "b" (list 2 3)))) (map "a" 1 "b" (list 2 3)))
    (map/from-entries (list (list "k" 1) (list "k" 2) (list 42 "ans")))
    (try (map/from-entries (list (list "bad"))) (catch e (str/contains? e "2-element"))))
'
want_b8='("hi" "hi  " "  hi" "a/b" "a/b///" "///a/b" "abc" "ok" (10) (0 1 3 6 10) (0 3 10) {} true {"k": 2, "42": "ans"} true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 8 trim/scan/from-entries ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B8_EXPR")" "$want_b8"
done
assert_eq "Batch 8 trim/scan/from-entries (c)" "$("$C1" -p "$B8_EXPR")" "$want_b8"
assert_eq "Batch 8 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B8_EXPR")" "$want_b8"

# Cycle 24 (BUG-082/083): nested cond _matched clobbering & eval_markdown_doc _ci block-index clobbering
C24_COND='(list (cond ((cond (true false)) "WRONG") (else "RIGHT")) (cond ((cond (true nil)) "WRONG") (true "RIGHT")))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "BUG-082 nested cond test ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$C24_COND")" '("RIGHT" "RIGHT")'
done
assert_eq "BUG-082 nested cond test (c)" "$("$C1" -p "$C24_COND")" '("RIGHT" "RIGHT")'
C24_MD=$(printf '```shimu\n(def a 1)\n(def b 2)\n(def c 3)\n(def d 4)\n(error "boom")\n```\n')
c24_md_sh=$("$SHIMU" --pure-sh --md --json -e "$C24_MD" || true)
c24_md_c=$("$C1" --md --json -e "$C24_MD" || true)
assert_eq "BUG-083 md block 1 error index (sh)" "$c24_md_sh" '{"ok":false,"runtime":"sh","error":"md block 1: boom","line":5}'
assert_eq "BUG-083 md block 1 error index (c)"  "$c24_md_c"  '{"ok":false,"runtime":"c","error":"md block 1: boom","line":5}'

# Cycle 25 (Batch 9 + BUG-084): list/repeat, str/last-index-of, str/replace-first, ini/encode, bytes/pack-be, bytes/unpack-be, val_to_str depth propagation
B9_EXPR='
  (let ((d (let ((x 1) (i 0)) (while (< i 520) (set! x (list x)) (set! i (+ i 1))) x))
        (orig (map "" (map "top" "1" "blank" "" "spaced" "  hi  " "dq" "\"q\"" "sq" "'\''s'\''") "db" (map "host" "localhost") "empty" (map))))
    (list
      (list/repeat 0 "x") (list/repeat -2 9) (list/repeat 3 "a")
      (str/last-index-of "abcabc" "b") (str/last-index-of "aaa" "aa") (str/last-index-of "hi" "") (str/last-index-of "a*b*c" "*") (str/last-index-of "hi" "z")
      (str/replace-first "a-b-c-b" "b" "X") (str/replace-first "a*b*c" "*" "!") (str/replace-first "hi" "" "X")
      (= (ini/parse (ini/encode orig)) orig)
      (ini/encode (map "db" (map "p" 5432) "" (map "e" "prod")))
      (try (ini/encode (map "bad" 1)) (catch e (str/contains? e "must be a map")))
      (bytes/pack-be 258 2) (bytes/pack-be -1 4) (bytes/pack-be -9223372036854775808 8)
      (bytes/unpack-be (list 255 255 255 255)) (bytes/unpack-be (list 128 0 0 0 0 0 0 0)) (bytes/unpack-be (list 255 255 255 255 255 255 255 255))
      (try (table/format (list d) (list 123)) (catch e (str/contains? e "depth")))
      (try (csv/encode (list (list d) 123)) (catch e (str/contains? e "depth")))
      (try (graph/topo-sort (map "a" (list d) "b" 123)) (catch e (str/contains? e "depth")))
      (try (assoc-in (map "" 1) (list d "b") 2) (catch e (str/contains? e "depth")))))
'
want_b9='(() () ("a" "a" "a") 4 1 2 3 -1 "a-X-c-b" "a!b*c" "hi" true "e = prod\n\n[db]\np = 5432" true (1 2) (255 255 255 255) (128 0 0 0 0 0 0 0) 4294967295 -9223372036854775808 -1 true true true true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 9 & BUG-084 ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B9_EXPR")" "$want_b9"
done
assert_eq "Batch 9 & BUG-084 (c)" "$("$C1" -p "$B9_EXPR")" "$want_b9"
assert_eq "Batch 9 & BUG-084 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B9_EXPR")" "$want_b9"

# Cycle 26 (BUG-086): NUL-free T_STR invariant across fs/read, proc/run, sh/exec & io/read-stdin (sh == C)
B86_EXPR='
  (let ((p (fs/mktemp "b86_")))
    (fs/write-bytes p (list 65 0 66))
    (let ((s (fs/read p))
          (bs (fs/read-bytes p))
          (pr (get (proc/run (list "sh" "-c" "printf '\''X\\000Y'\''")) "out")))
      (fs/rm p)
      (list (str/len s) s (str/contains? s "B") bs (str/len pr) pr (str/contains? pr "Y"))))
'
want_b86='(2 "AB" true (65 0 66) 2 "XY" true)'
assert_eq "BUG-086 NUL-free T_STR invariant (sh)" "$("$SHIMU" --pure-sh -p "$B86_EXPR")" "$want_b86"
assert_eq "BUG-086 NUL-free T_STR invariant (c)"  "$("$C1" -p "$B86_EXPR")" "$want_b86"
assert_eq "BUG-086 io/read-stdin NUL strip (sh)" "$(printf 'P\000Q' | "$SHIMU" --pure-sh -p '(let ((s (io/read-stdin))) (list (str/len s) s))')" '(2 "PQ")'
assert_eq "BUG-086 io/read-stdin NUL strip (c)"  "$(printf 'P\000Q' | "$C1" -p '(let ((s (io/read-stdin))) (list (str/len s) s))')" '(2 "PQ")'

# Cycle 27 (Batch 10): bytes/pack-le, bytes/unpack-le, str/strip-prefix, str/strip-suffix, list/take-while, list/drop-while
B10_EXPR='
  (let ((cnt 0))
    (list
      (bytes/pack-le 258 2)
      (bytes/pack-le -9223372036854775808 8)
      (bytes/unpack-le (list 2 1))
      (bytes/unpack-le (list 0 0 0 0 0 0 0 128))
      (bytes/unpack-le (list 255 255 255 255 255 255 255 255))
      (bytes/unpack-le (bytes/pack-le -98765432109876 8))
      (str/strip-prefix "a*b*c" "a*")
      (str/strip-prefix "hello" "xx")
      (str/strip-suffix "a*b*c" "*c")
      (str/strip-suffix "file.tar.gz" ".gz")
      (list/take-while (fn (x) (set! cnt (+ cnt 1)) (< x 3)) (list 1 2 3 4 1))
      cnt
      (list/drop-while (fn (x) (< x 3)) (list 1 2 3 4 1))
      (list/take-while (fn (xs) (> (len (list/drop-while (fn (y) (= y 0)) xs)) 0)) (list (list 0 1) (list 0 0) (list 2)))))
'
want_b10='((2 1) (0 0 0 0 0 0 0 128) 258 -9223372036854775808 -1 -98765432109876 "b*c" "hello" "a*b" "file.tar" (1 2) 3 (3 4 1) ((0 1)))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 10 LE bytes, strip-affix, take/drop-while ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B10_EXPR")" "$want_b10"
done
assert_eq "Batch 10 LE bytes, strip-affix, take/drop-while (c)" "$("$C1" -p "$B10_EXPR")" "$want_b10"
assert_eq "Batch 10 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B10_EXPR")" "$want_b10"

# Cycle 28 (BUG-087..089): Hostile inherited env RCE/VM-poison/spoof/child-leak, --verify POSIXLY_CORRECT/GREP_OPTIONS, busybox math/eval
PWN87="$TMP/pwn87"
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "BUG-087 SB_X RCE blocked under --allow '' ($shbin)" \
    "$(SB_X="1;touch $PWN87;echo PWNED" $shbin "$SHIMU" --pure-sh --allow "" -p '(+ 1 2)')" "3"
  assert_eq "BUG-087 VM poison blocked ($shbin)" \
    "$(SB_a=999 SYM_NAME_999=a EB_1_999=2 $shbin "$SHIMU" --pure-sh -p '(try a (catch e (str/contains? e "unbound")))')" "true"
  assert_eq "BUG-087 _DENV_* spoof blocked ($shbin)" \
    "$(_DENV_S_FAKE=1 _DENV_V_FAKE=SPOOFED $shbin "$SHIMU" --pure-sh -p '(list (env/get "FAKE") (env/get "_DENV_S_FAKE"))')" '(nil "1")'
  assert_eq "BUG-087 child env preserved ($shbin)" \
    "$(ERR=ORIG_E HEAP_N=ORIG_H _cmd="touch $PWN87" $shbin "$SHIMU" --pure-sh -p '(list (env/get "ERR") (get (proc/run (list "sh" "-c" "printf %s:%s \"$ERR\" \"$HEAP_N\"")) "out") (get (sh/exec "printf %s \"$_cmd\"") "out"))')" \
    "(\"ORIG_E\" \"ORIG_E:ORIG_H\" \"touch $PWN87\")"
  assert_eq "BUG-088 --verify POSIXLY_CORRECT+GREP_OPTIONS ($shbin)" \
    "$(POSIXLY_CORRECT=1 GREP_OPTIONS=--color=always $shbin "$SHIMU" --verify >/dev/null 2>&1 && echo ok || echo fail)" "ok"
  assert_eq "BUG-089 math/eval incl busybox ($shbin)" \
    "$($shbin "$SHIMU" --pure-sh -p '(list (math/eval "2 + 3 * 4") (math/eval "sqrt(81) + 0.25") (math/eval "int(E * 100)"))')" \
    '("14" "9.25" "271")'
done
assert_eq "BUG-087 no pwn file created" "$([ -e "$PWN87" ] && echo pwned || echo clean)" "clean"
assert_eq "BUG-089 math/eval E parity (c)" "$("$C1" -p '(list (math/eval "2 + 3 * 4") (math/eval "sqrt(81) + 0.25") (math/eval "int(E * 100)"))')" '("14" "9.25" "271")'

# Cycle 29 (Batch 11): str/ensure-prefix/suffix, math/sign, list/interpose, list/distinct-by, map/map-keys
B11_EXPR='
  (list
    (str/ensure-prefix "hello" "he")
    (str/ensure-prefix "b" "a*\\")
    (str/ensure-suffix "file.tar" ".tar")
    (str/ensure-suffix "a" "*\\b")
    (math/sign -9223372036854775808) (math/sign 0) (math/sign 9223372036854775807)
    (list/interpose "," (list))
    (list/interpose "," (list 1 2 3))
    (list/distinct-by (fn (x) (% x 3)) (list 1 4 2 5 3 6))
    (list/distinct-by (fn (xs) (len (list/distinct-by (fn (y) y) xs))) (list (list 1 1) (list 2 2) (list 1 2)))
    (map/map-keys (fn (k) (str "p_" k)) (map "a" 1 "b" 2))
    (map/map-keys (fn (k) (str/join (keys (map/map-keys (fn (x) (str/upper x)) (map k 1))) "")) (map "a" 10 "b" 20)))
'
want_b11='("hello" "a*\\b" "file.tar" "a*\\b" -1 0 1 () (1 "," 2 "," 3) (1 2 3) ((1 1) (1 2)) {"p_a": 1, "p_b": 2} {"A": 10, "B": 20})'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 11 ensure-affix, sign, interpose, distinct-by, map-keys ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B11_EXPR")" "$want_b11"
done
assert_eq "Batch 11 ensure-affix, sign, interpose, distinct-by, map-keys (c)" "$("$C1" -p "$B11_EXPR")" "$want_b11"
assert_eq "Batch 11 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B11_EXPR")" "$want_b11"

# Cycle 30 (Batch 12): str/to-bytes, str/title, str/split-once, list/find-index, list/count, list/compact
B12_EXPR='
  (list
    (= (str/to-bytes (str/from-bytes (range 1 256))) (range 1 256))
    (str/to-bytes "RIFF")
    (str/title "hello world-foo_bar 123abc")
    (str/split-once "a=b=c" "=")
    (str/split-once "abc" "=")
    (str/split-once "a*b*c" "*")
    (list/find-index (fn (x) (> x 10)) (list 3 7 15 20))
    (list/find-index (fn (x) (> x 99)) (list 3 7))
    (list/count (fn (x) (= (% x 2) 0)) (list 1 2 3 4 5 6))
    (list/compact (list nil false 0 "" () true 1)))
'
want_b12='(true (82 73 70 70) "Hello World-Foo_Bar 123Abc" ("a" "b=c") nil ("a" "b*c") 2 -1 3 (0 "" () true 1))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 12 to-bytes, title, split-once, find-index, count, compact ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B12_EXPR")" "$want_b12"
done
assert_eq "Batch 12 to-bytes, title, split-once, find-index, count, compact (c)" "$("$C1" -p "$B12_EXPR")" "$want_b12"
assert_eq "Batch 12 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B12_EXPR")" "$want_b12"

# Cycle 31 (BUG-090..091): wget HTTP-only redirect guard & --tries=1 timeout sanity
if command -v wget >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then
  WGBIN="$TMP/wg_bin"
  mkdir -p "$WGBIN"
  ln -sf "$(command -v wget)" "$WGBIN/wget"
  ln -sf "$(command -v rm)" "$WGBIN/rm"
  ln -sf "$(command -v cat)" "$WGBIN/cat"
  wg_res=$(python3 - "$SHIMU" "$C1" "$WGBIN" "$TMP" <<'PY'
import http.server, json, subprocess, sys, threading, time
shimu, c1, wgbin, tmp = sys.argv[1:5]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == "/ok": self.send_response(200); self.send_header("Content-Length", "2"); self.end_headers(); self.wfile.write(b"OK")
        elif self.path == "/rel": self.send_response(302); self.send_header("Location", "/ok"); self.end_headers()
        elif self.path == "/file": self.send_response(302); self.send_header("Location", "file:///etc/hosts"); self.end_headers()
        elif self.path == "/slow":
            time.sleep(2.5)
            try: self.send_response(200); self.end_headers(); self.wfile.write(b"x")
            except BrokenPipeError: pass
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
p = srv.server_port
threading.Thread(target=srv.serve_forever, daemon=True).start()
e = f'(list (http/get "http://127.0.0.1:{p}/rel") (try (http/req (map "method" "GET" "url" "http://127.0.0.1:{p}/file")) (catch e true)) (try (http/req (map "method" "GET" "url" "http://127.0.0.1:{p}/slow" "timeout_ms" 250)) (catch e true)))'
ok = True
for cmd in [[shimu, "--pure-sh"], [c1]]:
    r = subprocess.run(cmd + ["--json", "-e", e], env={"PATH": wgbin, "TMPDIR": tmp}, capture_output=True, text=True, timeout=5)
    if r.returncode != 0 or json.loads(r.stdout).get("value") != ["OK", True, True]:
        ok = False
srv.shutdown()
print("ok" if ok else "fail")
PY
  )
  assert_eq "BUG-090/091 wget redirect guard & timeout (sh & c)" "$wg_res" "ok"
fi

# Cycle 32 (Batch 13): list/last, list/init, list/split-at, str/rsplit-once, str/blank?, map/compact & examples/demos/wav_inspect.shimu
B13_EXPR='
  (list
    (list/last (list)) (list/last (list 10 20 30))
    (list/init (list)) (list/init (list 10)) (list/init (list 10 20 30))
    (list/split-at (list 1 2 3 4) 2) (list/split-at (list 1 2) 0) (list/split-at (list 1 2) 9)
    (str/rsplit-once "a=b=c" "=") (str/rsplit-once "abc" "=") (str/rsplit-once "abc" "") (str/rsplit-once "a*b*c" "*")
    (str/blank? "") (str/blank? " \t\r\n ") (str/blank? " a ")
    (map/compact (map "a" 1 "b" nil "c" false "d" 0 "e" "")))
'
want_b13='(nil 30 () () (10 20) ((1 2) (3 4)) (() (1 2)) ((1 2) ()) ("a=b" "c") nil ("abc" "") ("a*b" "c") true true false {"a": 1, "c": false, "d": 0, "e": ""})'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 13 last/init/split-at/rsplit-once/blank?/map-compact ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B13_EXPR")" "$want_b13"
done
assert_eq "Batch 13 last/init/split-at/rsplit-once/blank?/map-compact (c)" "$("$C1" -p "$B13_EXPR")" "$want_b13"
assert_eq "Batch 13 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B13_EXPR")" "$want_b13"
assert_eq "examples/demos/wav_inspect.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/wav_inspect.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/wav_inspect.shimu")"

# Cycle 33 (Batch 14 — 300-builtin milestone): list/reject, list/span, list/zip-with, list/flatten-deep, map/rename-keys, str/truncate
B14_EXPR='
  (let ((cnt 0))
    (list
      (list/reject (fn (x) (= (% x 2) 0)) (list 1 2 3 4 5))
      (list/span (fn (x) (set! cnt (+ cnt 1)) (< x 3)) (list 1 2 3 4 1)) cnt
      (list/zip-with + (list 1 2 3) (list 10 20 30 40))
      (list/flatten-deep (list 1 (list 2 (list 3 (list)) 4) 5))
      (map/rename-keys (map "a" 1 "b" 2 "c" 3) (map "a" "x" "b" 99))
      (str/truncate "hello world" 8) (str/truncate "hello" 2) (str/truncate "abcdef" 5 "~")))
'
want_b14='((1 3 5) ((1 2) (3 4 1)) 3 (11 22 33) (1 2 3 4 5) {"x": 1, "99": 2, "c": 3} "hello..." ".." "abcd~")'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 14 reject/span/zip-with/flatten-deep/rename-keys/truncate ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B14_EXPR")" "$want_b14"
done
assert_eq "Batch 14 reject/span/zip-with/flatten-deep/rename-keys/truncate (c)" "$("$C1" -p "$B14_EXPR")" "$want_b14"
assert_eq "Batch 14 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B14_EXPR")" "$want_b14"

# Cycle 35 (Batch 15 — 306 builtins): list/index-by, hash/crc32-bytes, bytes/xor, math/isqrt, str/html-unescape, net/cidr-contains?
B15_EXPR='
  (list
    (list/index-by (fn (r) (get r "k")) (list (map "k" "a" "v" 1) (map "k" "b" "v" 2) (map "k" "a" "v" 3)))
    (hash/crc32-bytes (list 49 50 51 52 53 54 55 56 57))
    (hash/crc32-bytes (list 0 1 0 255))
    (bytes/xor (list 0 255 170 85 15) (list 255 15))
    (math/isqrt 0) (math/isqrt 15) (math/isqrt 16) (math/isqrt 9223372036854775807)
    (str/html-unescape "&lt;a&gt; &#65;&#x1F600;&#0000000000000000000065;&#0;&amp;lt;")
    (net/cidr-contains? "10.0.0.0/8" "10.1.2.3")
    (net/cidr-contains? "192.168.1.55/24" "192.168.1.99")
    (net/cidr-contains? "192.168.1.0/24" "192.168.2.1")
    (net/cidr-contains? "0.0.0.0/0" "255.255.255.255")
    (try (net/cidr-contains? "010.0.0.0/8" "10.0.0.1") (catch e true)))
'
want_b15='({"a": {"k": "a", "v": 3}, "b": {"k": "b", "v": 2}} "cbf43926" "0d845aa6" (255 240 85 90 240) 0 3 4 3037000499 "<a> A😀A&#0;&lt;" true true false true true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 15 index-by/crc32-bytes/bytes-xor/isqrt/html-unescape/cidr ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B15_EXPR")" "$want_b15"
done
assert_eq "Batch 15 index-by/crc32-bytes/bytes-xor/isqrt/html-unescape/cidr (c)" "$("$C1" -p "$B15_EXPR")" "$want_b15"
assert_eq "Batch 15 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B15_EXPR")" "$want_b15"

# Cycle 36: BUG-092 monotonic sandbox flags, BUG-093 eager callable checks, BUG-094 int overflow parse error, zero-PATH sys/os & examples/demos/packet_firewall.shimu
assert_eq "examples/demos/packet_firewall.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/packet_firewall.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/packet_firewall.shimu")"
mkdir -p "$TMP/c36_jail/sub" "$TMP/c36_other"
for rt in sh c; do
  if [ "$rt" = "sh" ]; then _cmd="$SHIMU --pure-sh"; else _cmd="$C1"; fi
  assert_eq "BUG-092 repeated --deny union ($rt)" "$($_cmd --deny exec --deny fs-read --deny "" -p '(list (sys/cap? "exec") (sys/cap? "fs-read") (sys/cap? "env"))')" '(false false true)'
  assert_eq "BUG-092 repeated --allow intersect ($rt)" "$($_cmd --allow fs-read,env,exec --allow env,http -p '(list (sys/cap? "fs-read") (sys/cap? "env") (sys/cap? "exec") (sys/cap? "http"))')" '(false true false false)'
  set +e; $_cmd --fs-root "$TMP/c36_jail/sub" --fs-root "$TMP/c36_jail" -e '1' >/dev/null 2>&1; rc_w=$?; set -e
  assert_eq "BUG-092 --fs-root rejects widening ($rt)" "$rc_w" "2"
  assert_eq "BUG-093/094 empty-coll callable & int overflow ($rt)" "$($_cmd -p '(list (try (list/index-by 42 ()) (catch e (str/contains? e "expected fn"))) (try (list/map 42 ()) (catch e (str/contains? e "expected fn"))) (try (map/filter 42 (map)) (catch e (str/contains? e "expected fn"))) (try (list/sort-with 42 (list 1)) (catch e (str/contains? e "expected fn"))) (list/interpose 42 (list 1 2)) (try (parse "9223372036854775808") (catch e (str/contains? e "integer literal overflow"))) (try (parse "-9223372036854775809") (catch e (str/contains? e "integer literal overflow"))))')" '(true true true true (1 42 2) true true)'
done

# Cycle 37 (Batch 16 — 312 builtins): bit/popcount, hash/adler32-bytes, bytes/index-of, str/escape-regex, str/common-prefix, net/cidr-info & examples/demos/gen_png.shimu
B16_EXPR='
  (list
    (bit/popcount 0) (bit/popcount -1) (bit/popcount -9223372036854775808) (bit/popcount 9223372036854775807)
    (hash/adler32-bytes (list)) (hash/adler32-bytes (str/to-bytes "Wikipedia"))
    (bytes/index-of (list 10 0 20 0 20) (list 0 20)) (bytes/index-of (list 10 0 20 0 20) (list 0 20) 2)
    (str/escape-regex "a.b+c*[0]?")
    (str/common-prefix (list "/usr/local/bin" "/usr/local/lib" "/usr/local/share"))
    (net/cidr-info "192.168.1.55/24")
    (net/cidr-info "0.0.0.0/0"))
'
want_b16='(0 64 1 63 "00000001" "11e60398" 1 3 "a\\.b\\+c\\*\\[0\\]\\?" "/usr/local/" {"network": "192.168.1.0", "broadcast": "192.168.1.255", "mask": "255.255.255.0", "prefix": 24, "count": 256} {"network": "0.0.0.0", "broadcast": "255.255.255.255", "mask": "0.0.0.0", "prefix": 0, "count": 4294967296})'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 16 popcount/adler32/bytes-index-of/escape-regex/common-prefix/cidr-info ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B16_EXPR")" "$want_b16"
done
assert_eq "Batch 16 popcount/adler32/bytes-index-of/escape-regex/common-prefix/cidr-info (c)" "$("$C1" -p "$B16_EXPR")" "$want_b16"
assert_eq "Batch 16 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B16_EXPR")" "$want_b16"
assert_eq "examples/demos/gen_png.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/gen_png.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/gen_png.shimu")"

# Cycle 38: BUG-095 re/replace clean invalid-regex error, BUG-096 POSIX ERE $ anchor parity (no match before trailing \n), & update/update-in eager callable check
C38_EXPR='
  (list
    (re/match? "^abc$" "abc")
    (re/match? "^abc$" "abc\n")
    (re/match? "^$" "\n")
    (re/match? "[$]" "$")
    (re/match? "[]$]" "$")
    (re/replace "^abc$" "X" "abc\n")
    (re/find-all "^abc$" "abc\n")
    (re/replace "$" "!" "a\n")
    (try (re/replace "[unclosed" "x" "abc") (catch e (and (str/contains? e "re/replace: invalid regex:") (not (str/contains? e "Traceback")))))
    (try (update (map "a" 1) "a" 42) (catch e (str/contains? e "expected fn")))
    (try (update-in (map) (list "a") 42) (catch e (str/contains? e "expected fn"))))
'
want_c38='(true false false true true "abc\n" () "a\n!" true true true)'
assert_eq "BUG-095/096 regex ERE $ parity & clean re/replace error (sh)" "$("$SHIMU" --pure-sh -p "$C38_EXPR")" "$want_c38"
assert_eq "BUG-095/096 regex ERE $ parity & clean re/replace error (c)"  "$("$C1" -p "$C38_EXPR")" "$want_c38"

# Cycle 39 (Batch 17 — 318 builtins): list/dedupe, list/rotate, str/common-suffix, math/log2, net/ip-to-int, net/int-to-ip
B17_EXPR='
  (list
    (list/dedupe (list 1 1 2 2 2 1 1 3))
    (list/rotate (list 1 2 3 4 5) 2) (list/rotate (list 1 2 3 4 5) -1) (list/rotate () -9223372036854775808)
    (str/common-suffix (list "api.prod.example.com" "web.prod.example.com"))
    (math/log2 1) (math/log2 8) (math/log2 9223372036854775807)
    (net/ip-to-int "192.168.1.55") (net/int-to-ip 3232235831)
    (net/ip-to-int "255.255.255.255") (net/int-to-ip 4294967295))
'
want_b17='((1 2 1 3) (3 4 5 1 2) (5 1 2 3 4) () ".prod.example.com" 0 3 62 3232235831 "192.168.1.55" 4294967295 "255.255.255.255")'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 17 dedupe/rotate/common-suffix/log2/ip-int ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B17_EXPR")" "$want_b17"
done
assert_eq "Batch 17 dedupe/rotate/common-suffix/log2/ip-int (c)" "$("$C1" -p "$B17_EXPR")" "$want_b17"
assert_eq "Batch 17 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B17_EXPR")" "$want_b17"

# Cycle 40 (320-builtin milestone): list/product, net/ip-valid? & examples/demos/subnet_calc.shimu
C40_EXPR='(list (list/product ()) (list/product (list 2 3 4 5)) (list/product (list -3 7)) (net/ip-valid? "0.0.0.0") (net/ip-valid? "255.255.255.255") (net/ip-valid? "010.0.0.1") (net/ip-valid? "256.0.0.1") (net/ip-valid? "1.2.3") (net/ip-valid? "10.0.0.1/24"))'
want_c40='(1 120 -21 true true false false false false)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Cycle 40 list/product & net/ip-valid? ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$C40_EXPR")" "$want_c40"
done
assert_eq "Cycle 40 list/product & net/ip-valid? (c)" "$("$C1" -p "$C40_EXPR")" "$want_c40"
assert_eq "examples/demos/subnet_calc.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/subnet_calc.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/subnet_calc.shimu")"

# Cycle 41: BUG-097 FutureWarning hang/corruption & BUG-098 POSIX ERE bracket literal-\ and [:class:] parity
C41_EXPR='
  (list
    (re/replace "[[a]" "X" "[a")
    (re/find-all "[[a]" "[a")
    (re/find-all "[a&&b]" "ab")
    (re/find-all "[[:alpha:]]" "a1b")
    (re/find-all "[[:digit:]$]" "a1$b2")
    (re/match? "[\\]" "\\")
    (re/replace "[\\]$" "X" "\\")
    (re/replace "[a\\$]" "X" "\\$")
    (re/replace "[\\d]" "X" "5d\\")
    (try (re/match? "[a--b]" "a") (catch e (not (str/contains? e "FutureWarning"))))
    (try (re/match? "[[:bogus:]]" "a") (catch e true)))
'
want_c41='("XX" ("[" "a") ("a" "b") ("a" "b") ("1" "$" "2") true "X" "XX" "5XX" true true)'
assert_eq "BUG-097/098 POSIX ERE bracket & FutureWarning parity (sh)" "$("$SHIMU" --pure-sh -p "$C41_EXPR")" "$want_c41"
assert_eq "BUG-097/098 POSIX ERE bracket & FutureWarning parity (c)"  "$("$C1" -p "$C41_EXPR")" "$want_c41"

# Cycle 42: BUG-099 PYTHONWARNINGS/ResourceWarning immunity, BUG-100 awk regex parity, BUG-101 update eager validation, BUG-102 sandbox CSV normalization
C42_UPD='
  (list
    (let ((c false)) (try (update 123 "a" (fn (x) (set! c true) x)) (catch e (list c (str/starts-with? e "update:")))))
    (let ((c false)) (try (update (list 10) 5 (fn (x) (set! c true) x)) (catch e (list c (str/starts-with? e "update:")))))
    (let ((c false)) (try (update (list 10) "k" (fn (x) (set! c true) x)) (catch e (list c (str/starts-with? e "update list index:")))))
    (let ((c false)) (try (update-in (map "a" 1) (list "a" "b") (fn (x) (set! c true) x)) (catch e (list c (str/starts-with? e "update-in:")))))
    (update nil "a" (fn (x) (if (nil? x) 42 0))))
'
want_c42_upd='((false true) (false true) (false true) (false true) {"a": 42})'
assert_eq "BUG-101 update/update-in no premature callback (sh)" "$("$SHIMU" --pure-sh -p "$C42_UPD")" "$want_c42_upd"
assert_eq "BUG-101 update/update-in no premature callback (c)"  "$("$C1" -p "$C42_UPD")" "$want_c42_upd"

C42_SB_EXPR='(let ((sb (get (sys/spec) "sandbox"))) (list (get sb "allow") (get sb "deny")))'
assert_eq "BUG-102 sandbox CSV normalization (sh)" \
  "$("$SHIMU" --pure-sh --allow ",fs-read,,env,fs-read," --deny "," --deny "exec,exec" -p "$C42_SB_EXPR")" \
  '("fs-read,env" "exec")'
assert_eq "BUG-102 sandbox CSV normalization (c)" \
  "$("$C1" --allow ",fs-read,,env,fs-read," --deny "," --deny "exec,exec" -p "$C42_SB_EXPR")" \
  '("fs-read,env" "exec")'
assert_eq "BUG-102 empty-comma deny -> nil (sh)" \
  "$("$SHIMU" --pure-sh --deny "," -p '(get (get (sys/spec) "sandbox") "deny")')" "nil"
assert_eq "BUG-102 empty-comma deny -> nil (c)" \
  "$("$C1" --deny "," -p '(get (get (sys/spec) "sandbox") "deny")')" "nil"

if command -v busybox >/dev/null 2>&1; then
  mkdir -p "$TMP/bbawk_bin"
  ln -sf "$(command -v busybox)" "$TMP/bbawk_bin/awk"
  C42_AWK='(list (re/match? "[\\]" "a\\b") (re/replace "[a\\$]" "X" "a\\$") (try (re/match? "[abc" "abc") (catch e "ERR")) (try (re/match? "(abc" "abc") (catch e "ERR")) (try (re/match? "[[:bogus:]]" "a") (catch e "ERR")))'
  assert_eq "BUG-100 busybox-awk regex parity" \
    "$(PATH="$TMP/bbawk_bin" /bin/sh "$SHIMU" --pure-sh -p "$C42_AWK")" \
    '(true "XXX" "ERR" "ERR" "ERR")'
fi
if command -v mawk >/dev/null 2>&1; then
  mkdir -p "$TMP/mawk_bin"
  ln -sf "$(command -v mawk)" "$TMP/mawk_bin/mawk"
  assert_eq "BUG-100 mawk bracket backslash parity" \
    "$(PATH="$TMP/mawk_bin" /bin/sh "$SHIMU" --pure-sh -p '(list (re/match? "[\\]" "a\\b") (re/replace "[a\\$]" "X" "a\\$") (re/replace "[\\d]" "X" "1\\d"))')" \
    '(true "XXX" "1XX")'
fi
if command -v python3 >/dev/null 2>&1; then
  mkdir -p "$TMP/pyonly_bin"
  ln -sf "$(command -v python3)" "$TMP/pyonly_bin/python3"
  assert_eq "BUG-099 PYTHONWARNINGS+PYTHONDEVMODE immunity (sh)" \
    "$(PATH="$TMP/pyonly_bin" PYTHONWARNINGS=always PYTHONDEVMODE=1 /bin/sh "$SHIMU" --pure-sh -p '(list (math/eval "2+3") (json/query "{\"a\":9}" ".a") (try (re/replace "[[a]" "X" "[a") (catch e e)))')" \
    '("5" "9" "capability unavailable: regex")'
  assert_eq "BUG-099 PYTHONWARNINGS+PYTHONDEVMODE immunity (c)" \
    "$(PATH="$TMP/pyonly_bin" PYTHONWARNINGS=always PYTHONDEVMODE=1 "$C1" -p '(list (math/eval "2+3") (json/query "{\"a\":9}" ".a"))')" \
    '("5" "9")'
fi

# Cycle 43 (Batch 18 — 326 builtins): str/shell-split, dotenv/parse, dotenv/encode, bytes/starts-with?, bytes/ends-with?, net/cidr-overlap? & examples/demos/env_launcher.shimu
B18_EXPR='
  (list
    (str/shell-split "a \"b c\" '\''d\\e'\'' f\\ g \"\" '\'''\''")
    (str/shell-split (str/shell-quote "it'\''s a \"test\" \\$1"))
    (dotenv/parse "# cmt\nexport K1 = v1 # trail\nK2=\"a\\nb\\t\\\"q\\\"\\\\z\"\nK3='\''lit #1'\''\nK4=\n")
    (let ((m (map "A" "1" "B" "hi there" "C" "a\nb" "D" ""))) (= (dotenv/parse (dotenv/encode m)) m))
    (bytes/starts-with? (list 137 80 78 71 0) (list 137 80 78 71))
    (bytes/ends-with? (list 0 1 2 255) (list 2 255))
    (net/cidr-overlap? "10.0.0.0/8" "10.1.2.0/24")
    (net/cidr-overlap? "192.168.1.0/24" "192.168.2.0/24")
    (net/cidr-overlap? "0.0.0.0/0" "255.255.255.255/32"))
'
want_b18='(("a" "b c" "d\\e" "f g" "" "") ("it'\''s a \"test\" \\$1") {"K1": "v1", "K2": "a\nb\t\"q\"\\z", "K3": "lit #1", "K4": ""} true true true true false true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 18 shell-split/dotenv/bytes-affix/cidr-overlap ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B18_EXPR")" "$want_b18"
done
assert_eq "Batch 18 shell-split/dotenv/bytes-affix/cidr-overlap (c)" "$("$C1" -p "$B18_EXPR")" "$want_b18"
assert_eq "Batch 18 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B18_EXPR")" "$want_b18"
assert_eq "examples/demos/env_launcher.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/env_launcher.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/env_launcher.shimu")"

# BUG-103 (dotenv \r trim & key parity) & BUG-104 (byte-oriented re/* + unclosed [: + PCRE (? rejection)
C43_FIX='
  (list
    (dotenv/parse "A=1\r\r\n")
    (try (dotenv/parse "A\r=1") (catch e (str/contains? e "invalid key")))
    (try (dotenv/parse "export # FOO=1") (catch e (str/contains? e "invalid key")))
    (try (dotenv/parse "FOO BAR=1") (catch e (str/contains? e "invalid key")))
    (try (dotenv/parse "A=\"x\"\r ") (catch e (str/contains? e "unexpected trailing")))
    (try (dotenv/parse " \r \nA=1") (catch e (str/contains? e "missing")))
    (re/match? "^.$" (str/from-bytes (list 195 169)))
    (re/match? "^..$" (str/from-bytes (list 195 169)))
    (re/replace "." "X" (str/from-bytes (list 195 169)))
    (re/match? (str/from-bytes (list 195)) (str/from-bytes (list 195 169)))
    (try (re/match? "[[:]" ":") (catch e true))
    (try (re/match? "[[:a]" "a") (catch e true))
    (try (re/match? "(?:ab)+" "abab") (catch e true))
    (try (re/match? "(?i)abc" "ABC") (catch e true)))
'
want_c43_fix='({"A": "1\r"} true true true true true false true "XX" true true true true true)'
assert_eq "BUG-103/104 dotenv CR/keys & byte-oriented re/* parity (sh)" "$("$SHIMU" --pure-sh -p "$C43_FIX")" "$want_c43_fix"
assert_eq "BUG-103/104 dotenv CR/keys & byte-oriented re/* parity (c)"  "$("$C1" -p "$C43_FIX")" "$want_c43_fix"

# Cycle 44 (Batch 19 — 332 builtins): bit/clz, bit/ctz, str/snake-case, str/kebab-case, str/camel-case, semver/satisfies? & examples/demos/pkg_resolver.shimu
B19_EXPR='
  (list
    (bit/clz 0) (bit/clz 1) (bit/clz 256) (bit/clz -1) (bit/clz 9223372036854775807)
    (bit/ctz 0) (bit/ctz 1) (bit/ctz 8) (bit/ctz -9223372036854775808)
    (str/snake-case "HTTPServerError") (str/kebab-case "getUserID") (str/camel-case "my_var-name 42")
    (semver/satisfies? "1.9.0" "^1.2.0 || ^2.1.0")
    (semver/satisfies? "2.0.0-alpha.1" "^1.2.0")
    (semver/satisfies? "0.2.8" "^0.2.3")
    (semver/satisfies? "0.3.0" "^0.2.3")
    (semver/satisfies? "1.2.9" "~1.2.0 !=1.2.9")
    (semver/satisfies? "1.2.1" "~1.2.0 !=1.2.9")
    (try (semver/satisfies? "1.0.0" "* || bogus") (catch e true)))
'
want_b19='(64 63 55 0 1 64 0 3 63 "http_server_error" "get-user-id" "myVarName42" true false true false false true true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 19 clz/ctz/case/semver-satisfies ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B19_EXPR")" "$want_b19"
done
assert_eq "Batch 19 clz/ctz/case/semver-satisfies (c)" "$("$C1" -p "$B19_EXPR")" "$want_b19"
assert_eq "Batch 19 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B19_EXPR")" "$want_b19"
assert_eq "examples/demos/pkg_resolver.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/pkg_resolver.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/pkg_resolver.shimu")"

# Cycle 45 (Batch 20 — 340-builtin milestone): str/pascal-case, list/interleave, list/frequencies-by, math/factorial, math/comb, json/valid?, url/query-parse, glob/filter
B20_EXPR='
  (list
    (str/pascal-case "HTTPServerError")
    (list/interleave (list 1 2 3) (list "a" "b"))
    (list/frequencies-by (fn (x) (% x 2)) (list 1 2 3 4 5))
    (math/factorial 0) (math/factorial 20)
    (math/comb 10 3) (math/comb 66 33) (math/comb 5 9)
    (json/valid? "{\"a\":[1,2]}") (json/valid? "{bad")
    (url/query-parse "?a=1&b=hi+there&a=2")
    (glob/filter "*.shimu" (list "a.shimu" "b.c" "c.shimu")))
'
want_b20='("HttpServerError" (1 "a" 2 "b") {"1": 3, "0": 2} 1 2432902008176640000 120 7219428434016265740 0 true false {"a": "2", "b": "hi there"} ("a.shimu" "c.shimu"))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 20 340-builtin milestone ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B20_EXPR")" "$want_b20"
done
assert_eq "Batch 20 340-builtin milestone (c)" "$("$C1" -p "$B20_EXPR")" "$want_b20"
assert_eq "Batch 20 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B20_EXPR")" "$want_b20"

# Cycle 46: BUG-105 self/bundle clean stderr on caught invalid cap & BUG-106 fs/mkdir "" / existing regular file
printf 'hi' > "$TMP/c46_regfile"
C46_EXPR="
  (list
    (try (fs/mkdir \"\") (catch e (str/starts-with? e \"fs/mkdir:\")))
    (try (fs/mkdir \"$TMP/c46_regfile\") (catch e (str/starts-with? e \"fs/mkdir:\")))
    (try (fs/mkdir \"$TMP/c46_regfile/sub\") (catch e (str/starts-with? e \"fs/mkdir:\")))
    (try (self/bundle \"$TMP/c46_regfile\" \"$TMP/c46_out\" (map \"allow\" \"bogus_cap\")) (catch e (str/contains? e \"unknown capability\"))))
"
assert_eq "BUG-105/106 fs/mkdir empty/regfile & clean self/bundle stderr (sh)" "$("$SHIMU" --pure-sh -p "$C46_EXPR" 2>&1)" '(true true true true)'
assert_eq "BUG-105/106 fs/mkdir empty/regfile & clean self/bundle stderr (c)"  "$("$C1" -p "$C46_EXPR" 2>&1)" '(true true true true)'

# Cycle 47 (Batch 21 — 346 builtins): time/parts, time/make-utc, semver/valid?, uuid/valid?, net/cidr-subnets, math/divmod
B21_EXPR='
  (list
    (time/parts 0)
    (time/parts -1)
    (time/make-utc 2000 2 29)
    (time/format-iso (time/make-utc 2026 12 10 17 19 5))
    (semver/valid? "1.2.3-alpha.1+build") (semver/valid? "01.2.3")
    (uuid/valid? "550e8400-e29b-41d4-a716-446655440000") (uuid/valid? "550e8400-e29b-41d4-a716-44665544000g")
    (net/cidr-subnets "10.0.5.77/24" 26)
    (net/cidr-subnets "0.0.0.0/0" 2)
    (math/divmod -17 5) (math/divmod 17 -5))
'
want_b21='({"year": 1970, "month": 1, "day": 1, "hour": 0, "min": 0, "sec": 0, "wday": 4, "yday": 1} {"year": 1969, "month": 12, "day": 31, "hour": 23, "min": 59, "sec": 59, "wday": 3, "yday": 365} 951782400 "2026-12-10T17:19:05Z" true false true false ("10.0.5.0/26" "10.0.5.64/26" "10.0.5.128/26" "10.0.5.192/26") ("0.0.0.0/2" "64.0.0.0/2" "128.0.0.0/2" "192.0.0.0/2") (-3 -2) (-3 2))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 21 time/semver/uuid/cidr/divmod ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B21_EXPR")" "$want_b21"
done
assert_eq "Batch 21 time/semver/uuid/cidr/divmod (c)" "$("$C1" -p "$B21_EXPR")" "$want_b21"
assert_eq "Batch 21 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B21_EXPR")" "$want_b21"

# Cycle 48: Sweep #11 HOF re-entrancy / caught-error SP cleanup & INT64_MIN/MAX slice/index parity
C48_EXPR='
  (let ((mn (- -9223372036854775807 1)) (mx 9223372036854775807))
    (list
      (str/slice "abcdef" mn mx) (list/slice (list 1 2 3) mn mx)
      (bytes/index-of (list 0 1 2) (list 1 2) mn)
      (list/map (fn (row) (list/map (fn (x) (try (if (= x 2) (/ 1 0) (* x 10)) (catch e -1))) row)) (list (list 1 2 3) (list 4 5)))
      (list/reduce (fn (a row) (+ a (try (list/reduce (fn (x y) (if (= y 9) (/ 1 0) (+ x y))) 0 row) (catch e 100)))) 0 (list (list 1 2) (list 3 9 4)))))
'
want_c48='("abcdef" (1 2 3) 1 ((10 -1 30) (40 50)) 103)'
assert_eq "Cycle 48 HOF re-entrancy & INT64 extremes (sh)" "$("$SHIMU" --pure-sh -p "$C48_EXPR")" "$want_c48"
assert_eq "Cycle 48 HOF re-entrancy & INT64 extremes (c)"  "$("$C1" -p "$C48_EXPR")" "$want_c48"

# Cycle 49 (Batch 22 — 350-builtin milestone): cron/match?, map/diff, path/rel, set/subset? & examples/demos/deploy_planner.shimu
B22_EXPR='
  (list
    (cron/match? "*/15 9-17 * * 1-5" (time/make-utc 2026 12 10 9 30 0))
    (cron/match? "0 12 * * 7" (time/make-utc 2026 12 13 12 0 0))
    (cron/match? "0 0 13 * 5" (time/make-utc 2026 12 11 0 0 0))
    (cron/match? "08 09 01 08 *" (time/make-utc 2026 8 1 9 8 0))
    (map/diff (map "a" 1 "b" 2) (map "b" 3 "c" 4))
    (path/rel "/a/b/c" "/a/x") (path/rel "../a" "../b")
    (set/subset? (list 1 (map "b" 2 "a" 1) 1) (list (map "a" 1 "b" 2) 1 3))
    (set/subset? (list 1 4) (list 1 2 3))
    (set/subset? () (list 1)))
'
want_b22='(true true true true {"added": {"c": 4}, "removed": ("a"), "changed": {"b": {"old": 2, "new": 3}}} "../../x" "../b" true false true)'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 22 350-builtin milestone ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B22_EXPR")" "$want_b22"
done
assert_eq "Batch 22 350-builtin milestone (c)" "$("$C1" -p "$B22_EXPR")" "$want_b22"
assert_eq "Batch 22 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B22_EXPR")" "$want_b22"
assert_eq "examples/demos/deploy_planner.shimu parity (zero-PATH sh vs c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/deploy_planner.shimu")" \
  "$("$C1" --allow "" "$DIR/examples/demos/deploy_planner.shimu")"

# Cycle 50 (BUG-108/109/110): --deny core rejection & self/bundle deny:"core" parity
set +e
err_dc_sh=$("$SHIMU" --pure-sh --deny core -p '1' 2>&1); rc_dc_sh=$?
err_dc_c=$("$C1" --deny core -p '1' 2>&1); rc_dc_c=$?
set -e
assert_eq "BUG-110 --deny core rejected (rc sh=c=2)" "${rc_dc_sh}:${rc_dc_c}" "2:2"
assert_eq "BUG-110 --deny core message parity (sh=c)" "$err_dc_sh" "$err_dc_c"
C50_BND="(try (self/bundle \"$DIR/examples/demos/deploy_planner.shimu\" \"$TMP/c50_b\" (map \"deny\" \"core\")) (catch e (str/contains? e \"cannot deny\")))"
assert_eq "BUG-110 self/bundle deny core rejected (sh)" "$("$SHIMU" --pure-sh -p "$C50_BND")" "true"
assert_eq "BUG-110 self/bundle deny core rejected (c)"  "$("$C1" -p "$C50_BND")" "true"

# Cycle 51 (Batch 23 — 356 builtins): uuid/v5, set/sym-diff, set/disjoint?, math/perm, list/take-last, list/drop-last
B23_EXPR='
  (list
    (uuid/v5 "dns" "python.org")
    (uuid/v5 "url" "https://shimu.dev/spec")
    (set/sym-diff (list 1 2 2 3) (list 3 4 4 5))
    (set/disjoint? (list 1 2) (list 3 4)) (set/disjoint? (list 1 2) (list 2 3))
    (math/perm 5 3) (math/perm 20 20) (math/perm 5 9)
    (list/take-last (list 1 2 3 4) 2) (list/drop-last (list 1 2 3 4) 2))
'
want_b23='("886313e1-3b8a-5372-9b90-0c9aee199e5d" "4b9da703-1588-52ff-bd61-c10cbfb71797" (1 2 4 5) true false 60 2432902008176640000 0 (3 4) (1 2))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Batch 23 uuid-v5/sets/perm/list-last ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$B23_EXPR")" "$want_b23"
done
assert_eq "Batch 23 uuid-v5/sets/perm/list-last (c)" "$("$C1" -p "$B23_EXPR")" "$want_b23"
assert_eq "Batch 23 zero-PATH (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$B23_EXPR")" "$want_b23"

# Cycle 52 (Axis 3 — 371 builtins, 15 capabilities): OS metadata/locks/telemetry + pure-core tar & gzip
C52_ARCH='
  (let ((long-p (str (str/repeat "dir/" 28) "leaf.txt"))
        (bin (list 0 1 127 128 254 255 0 65)))
    (let ((tb (tar/pack (list
                (map "name" "hello.txt" "data" "hi\n" "mode" 420 "mtime" 1700000000)
                (map "name" "sub/" "type" "dir" "mode" 493)
                (map "name" "sub/lnk" "type" "symlink" "linkname" "../hello.txt")
                (map "name" "b.bin" "bytes" bin)
                (map "name" long-p "data" "ok")))))
      (let ((gz (gzip/compress-bytes tb)))
        (let ((unp (tar/unpack (gzip/decompress-bytes gz))))
          (list
            (len tb)
            (hash/sha256-bytes tb)
            (len unp)
            (get (nth unp 0) "name")
            (get (nth unp 0) "mode")
            (get (nth unp 0) "mtime")
            (get (nth unp 1) "type")
            (get (nth unp 2) "linkname")
            (get (nth unp 3) "bytes")
            (get (nth unp 4) "name"))))))
'
want_c52_arch_sh=$("$SHIMU" --pure-sh --allow "" -p "$C52_ARCH")
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Cycle 52 pure-core tar+gzip ($shbin)" "$($shbin "$SHIMU" --pure-sh --allow "" -p "$C52_ARCH")" "$want_c52_arch_sh"
done
assert_eq "Cycle 52 pure-core tar+gzip (c == sh)" "$("$C1" --allow "" -p "$C52_ARCH")" "$want_c52_arch_sh"
assert_eq "Cycle 52 pure-core tar+gzip (zero-PATH sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p "$C52_ARCH")" "$want_c52_arch_sh"

mkdir -p "$TMP/c52_fs"
C52_OS="
  (let ((f \"$TMP/c52_fs/f.txt\")
        (lnk \"$TMP/c52_fs/lnk\")
        (lk \"$TMP/c52_fs/my.lock\"))
    (fs/touch f 1700000000)
    (fs/chmod f \"0640\")
    (if (fs/symlink? lnk) (fs/rm lnk) nil)
    (fs/symlink \"f.txt\" lnk)
    (let ((st (fs/stat f))
          (miss (fs/stat \"$TMP/c52_fs/nope\"))
          (lres (fs/with-lock lk (fn () (+ 20 22))))
          (lerr (try (fs/with-lock lk (fn () (error \"boom\"))) (catch e e)))
          (lrel (not (fs/exists? lk)))
          (mem (sys/mem))
          (dsk (sys/disk \"$TMP/c52_fs\")))
      (list
        (get st \"mode\") (get st \"mtime\") (int? (get st \"uid\")) (int? (get st \"gid\")) (>= (get st \"links\") 1)
        (nil? (get miss \"mode\")) (nil? (get miss \"mtime\"))
        (fs/readlink lnk)
        lres lerr lrel
        (str? (sys/hostname)) (str? (sys/user)) (>= (sys/uid) 0) (>= (sys/cpu-count) 1)
        (> (get mem \"total\") 0) (> (get dsk \"total\") 0))))
"
want_c52_os='(416 1700000000 true true true true true "f.txt" 42 "boom" true true true true true true true)'
assert_eq "Cycle 52 OS metadata/locks/telemetry (sh)" "$("$SHIMU" --pure-sh -p "$C52_OS")" "$want_c52_os"
assert_eq "Cycle 52 OS metadata/locks/telemetry (c)"  "$("$C1" -p "$C52_OS")" "$want_c52_os"

# Cycle 52 Red-Line #2 sandbox checks: --deny sys-info & --fs-root symlink/disk jail
C52_SB="
  (list
    (try (sys/hostname) (catch e e))
    (try (sys/user) (catch e e))
    (try (sys/uid) (catch e e))
    (try (sys/cpu-count) (catch e e))
    (try (sys/mem) (catch e e))
    (try (sys/disk) (catch e e)))
"
want_c52_sb='("capability denied: sys-info" "capability denied: sys-info" "capability denied: sys-info" "capability denied: sys-info" "capability denied: sys-info" "capability denied: sys-info")'
assert_eq "Cycle 52 --deny sys-info (sh)" "$("$SHIMU" --pure-sh --deny sys-info -p "$C52_SB")" "$want_c52_sb"
assert_eq "Cycle 52 --deny sys-info (c)"  "$("$C1" --deny sys-info -p "$C52_SB")" "$want_c52_sb"
C52_JAIL="
  (do
    (fs/mkdir \"$TMP/c52_fs/sub\")
    (if (fs/symlink? \"$TMP/c52_fs/sub/hop\") (fs/rm \"$TMP/c52_fs/sub/hop\") nil)
    (fs/symlink \"..\" \"$TMP/c52_fs/sub/hop\")
    (list
      (try (fs/symlink \"/etc/passwd\" \"$TMP/c52_fs/esc_abs\") (catch e (str/contains? e \"fs-root\")))
      (try (fs/symlink \"../../outside\" \"$TMP/c52_fs/esc_rel\") (catch e (str/contains? e \"fs-root\")))
      (try (fs/symlink \"hop/../outside.txt\" \"$TMP/c52_fs/sub/esc_chain\") (catch e (str/contains? e \"fs-root\")))
      (try (fs/symlink \"$TMP/c52_fs/sub/hop/../outside.txt\" \"$TMP/c52_fs/sub/esc_abschain\") (catch e (str/contains? e \"fs-root\")))
      (try (fs/symlink \"..\" \"$TMP/c52_fs/sub/hop/esc_parent\") (catch e (str/contains? e \"fs-root\")))
      (try (sys/disk \"/\") (catch e (str/contains? e \"fs-root\")))))
"
assert_eq "Cycle 52 --fs-root symlink/chain/disk jail (sh)" "$("$SHIMU" --pure-sh --fs-root "$TMP/c52_fs" -p "$C52_JAIL")" '(true true true true true true)'
assert_eq "Cycle 52 --fs-root symlink/chain/disk jail (c)"  "$("$C1" --fs-root "$TMP/c52_fs" -p "$C52_JAIL")" '(true true true true true true)'

# BUG-111 unreadable file fs/stat size parity & leading-zero octal fs/chmod ("01755"/"00644")
printf 'hello-unreadable!' > "$TMP/c52_fs/unr.dat"
chmod 0000 "$TMP/c52_fs/unr.dat"
C52_B111="
  (do
    (fs/touch \"$TMP/c52_fs/oct5.dat\")
    (fs/chmod \"$TMP/c52_fs/oct5.dat\" \"00644\")
    (list (get (fs/stat \"$TMP/c52_fs/unr.dat\") \"size\") (get (fs/stat \"$TMP/c52_fs/oct5.dat\") \"mode\")))
"
assert_eq "BUG-111 unreadable fs/stat size & 5-char octal chmod (sh)" "$("$SHIMU" --pure-sh -p "$C52_B111")" '(17 420)'
assert_eq "BUG-111 unreadable fs/stat size & 5-char octal chmod (c)"  "$("$C1" -p "$C52_B111")" '(17 420)'
chmod 0644 "$TMP/c52_fs/unr.dat"

# Cycle 52 showcase example: examples/demos/pkg_packager.shimu parity (sh == c)
pkg_sh=$("$SHIMU" --pure-sh --json "$DIR/examples/demos/pkg_packager.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
pkg_c=$("$C1" --json "$DIR/examples/demos/pkg_packager.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/pkg_packager.shimu parity (sh == c)" "$pkg_sh" "$pkg_c"

# Cycle 53 (Axis 6 Batch A — 374 builtins): Pure-core PEG grammar engine & Mini Datalog engine
C53_EXPR='
  (let ((g (map
          "bal" (list "seq" "(" (list "star" (list "choice" (list "ref" "bal") (list "not-class" "()"))) ")")
          "kv"  (list "cap" "kv" (list "seq" (list "cap" "k" (list "plus" (list "range" "a" "z"))) "=" (list "cap" "v" (list "plus" (list "range" "0" "9")))))
          "rb"  (list "choice" (list "seq" (list "cap" "no" "ab") "X") (list "seq" (list "cap" "yes" "ab") "Y"))
          "la"  (list "seq" (list "and" "ab") (list "not" "abc") (list "star" (list "opt" "z")) "ab" (list "any"))))
        (facts (list (list "e" "a" "b") (list "e" "b" "c") (list "e" "c" "a") (list "e" "c" "d") (list "e" "x" "x")))
        (rules (list
          (map "head" (list "r" "?x" "?y") "body" (list (list "e" "?x" "?y")))
          (map "head" (list "r" "?x" "?z") "body" (list (list "r" "?x" "?y") (list "e" "?y" "?z")))
          (map "head" (list "dr" "?x" "?y") "body" (list (list "r" "?x" "?y") (list "!=" "?x" "?y"))))))
    (list
      (get (peg/parse g "bal" "((a(b)c)d)") "ok")
      (get (peg/parse g "bal" "((a)") "ok")
      (get (peg/match g "kv" "foo=42 trailing") "rest")
      (len (get (peg/parse g "kv" "foo=42") "captures"))
      (get (nth (get (peg/parse g "rb" "abY") "captures") 0) "tag")
      (get (peg/parse g "la" "ab!") "ok")
      (get (peg/parse g "la" "abc") "ok")
      (try (peg/parse (map "l" (list "ref" "l")) "l" "x") (catch e (str/contains? e "recursion depth")))
      (datalog/query facts rules (list "dr" "a" "?to"))
      (datalog/query facts rules (list "e" "?n" "?n"))))
'
want_c53='(true false " trailing" 3 "yes" true false true (("dr" "a" "b") ("dr" "a" "c") ("dr" "a" "d")) (("e" "x" "x")))'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Cycle 53 pure-core PEG + Datalog ($shbin)" "$($shbin "$SHIMU" --pure-sh --allow "" -p "$C53_EXPR")" "$want_c53"
done
assert_eq "Cycle 53 pure-core PEG + Datalog (c)" "$("$C1" --allow "" -p "$C53_EXPR")" "$want_c53"
assert_eq "Cycle 53 pure-core PEG + Datalog (zero-PATH sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p "$C53_EXPR")" "$want_c53"
pol_sh=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" --json "$DIR/examples/demos/policy_engine.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
pol_c=$("$C1" --allow "" --json "$DIR/examples/demos/policy_engine.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/policy_engine.shimu parity (zero-PATH sh == c)" "$pol_sh" "$pol_c"

# Cycle 54 (Axis 6 Batch B — 381 builtins): Bundled virtual assets, c/run, SHA-512 & RFC 8032 Ed25519
C54_CRYPTO='
  (let ((pk1 (hex/decode-bytes "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"))
        (sg1 (hex/decode-bytes "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"))
        (pk2 (hex/decode-bytes "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"))
        (sg2 (hex/decode-bytes "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00")))
    (list
      (hash/sha512 "abc")
      (hash/sha512-bytes (list 0 1 255))
      (crypto/ed25519-verify? pk1 (list) sg1)
      (crypto/ed25519-verify? pk2 (list 114) sg2)
      (crypto/ed25519-verify? pk2 (list 115) sg2)
      (self/assets)))
'
want_c54_crypto='("ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f" "3cc4c58080b0c33153497ddd7b1245af0fd045c1dfb2c635da83e276ac6e8fbd425129239499276e2164b5b6eb92fd239d039149d79edba2c82309f1fee7b675" true true false ())'
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Cycle 54 SHA-512 + Ed25519 ($shbin)" "$($shbin "$SHIMU" --pure-sh -p "$C54_CRYPTO")" "$want_c54_crypto"
done
assert_eq "Cycle 54 SHA-512 + Ed25519 (c)" "$("$C1" -p "$C54_CRYPTO")" "$want_c54_crypto"
assert_eq "Cycle 54 SHA-512 + Ed25519 (zero-PATH pure-sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh -p "$C54_CRYPTO")" "$want_c54_crypto"

# Bundled virtual assets (both sh and C targets, zero-PATH + --allow "", incl. BUG-113 C99 trigraph asset names)
printf 'hello-asset\n' > "$TMP/c54_a.txt"
printf '(println (json/encode (list (self/assets) (self/asset-read "z.txt") (self/asset-read "a??=end??/") (self/asset-read-bytes "a.bin") (try (self/asset-read "a.bin") (catch e (str/contains? e "NUL"))))))\n' > "$TMP/c54_app.shimu"
"$SHIMU" --pure-sh -e "(self/bundle \"$TMP/c54_app.shimu\" \"$TMP/c54_bsh\" (map \"target\" \"sh\" \"allow\" \"\" \"assets\" (map \"z.txt\" \"$TMP/c54_a.txt\" \"a??=end??/\" (str/to-bytes \"tri-ok\") \"a.bin\" (list 0 42 255))))"
"$C1" -e "(self/bundle \"$TMP/c54_app.shimu\" \"$TMP/c54_bc\" (map \"target\" \"c\" \"allow\" \"\" \"assets\" (map \"z.txt\" \"$TMP/c54_a.txt\" \"a??=end??/\" (str/to-bytes \"tri-ok\") \"a.bin\" (list 0 42 255))))"
rm -f "$TMP/c54_a.txt" "$TMP/c54_app.shimu"
want_c54_ba='[["a.bin","a??=end??/","z.txt"],"hello-asset\n","tri-ok",[0,42,255],true]'
assert_eq "Cycle 54 bundled virtual assets + BUG-113 trigraphs (sh target, zero-PATH)" "$(env -i PATH="" /bin/sh "$TMP/c54_bsh")" "$want_c54_ba"
assert_eq "Cycle 54 bundled virtual assets + BUG-113 trigraphs (c target, zero-PATH)" "$(env -i PATH="" "$TMP/c54_bc")" "$want_c54_ba"

# Cached inline C (c/run) + BUG-114 cflags newline cache-key isolation + showcase examples/demos/signed_c_runner.shimu
mkdir -p "$TMP/c54_cc"
C54_CRUN='(let ((src "#include <stdio.h>\nint main(int c,char**v){printf(\"ok:%s\",c>1?v[1]:\"\");return 0;}\n")) (let ((r1 (c/run src (map "args" (list "hi") "cflags" (list "-O1" "-DFOO=1")))) (r2 (c/run src (map "args" (list "hi") "cflags" (list "-O1" "-DFOO=1")))) (r3 (try (c/run src (map "cflags" (list "-O1\n-DFOO=1"))) (catch e (str/starts-with? e "c/run: compile failed:"))))) (list (get r1 "out") (get r1 "cached") (get r2 "cached") r3)))'
assert_eq "Cycle 54 c/run miss->hit + BUG-114 cflags isolation (sh)" "$(TMPDIR="$TMP/c54_cc" "$SHIMU" --pure-sh -p "$C54_CRUN")" '("ok:hi" false true true)'
assert_eq "Cycle 54 c/run cross-runtime hit + BUG-114 (c)" "$(TMPDIR="$TMP/c54_cc" "$C1" -p "$C54_CRUN")" '("ok:hi" true true true)'
scr_sh=$("$SHIMU" --pure-sh --json "$DIR/examples/demos/signed_c_runner.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
scr_c=$("$C1" --json "$DIR/examples/demos/signed_c_runner.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/signed_c_runner.shimu parity (sh == c)" "$scr_sh" "$scr_c"

# Cycle 55 (Axis 5 — 396 builtins, 16 capabilities): ANSI, Unicode charts, Hiccup SVG, TTY prompts & desktop cap
C55_UI='
  (let ((mn (- -9223372036854775807 1))
        (mx 9223372036854775807)
        (st (ansi/style "HI" (list "bold" "green"))))
    (list
      (ansi/strip st)
      (ansi/width st)
      (ansi/width "日本語")
      (ansi/width "🚀")
      (chart/sparkline (list 0 1 2 3 4 5 6 7))
      (chart/sparkline (list mn 0 mx))
      (chart/bar (list (list (ansi/style "a" "red") 10) (list "long" 5)) 10)
      (svg/render (list "svg" (map "b" 2 "a" "x&<y>" "off" false "nil" nil "on" true) (list "g" (list "text" "hi <world>") nil)))))
'
want_c55_ui=$("$SHIMU" --pure-sh --allow "" -p "$C55_UI")
for shbin in "dash" "bash --posix" "busybox sh"; do
  assert_eq "Cycle 55 pure-core ANSI/charts/SVG ($shbin)" "$($shbin "$SHIMU" --pure-sh --allow "" -p "$C55_UI")" "$want_c55_ui"
done
assert_eq "Cycle 55 pure-core ANSI/charts/SVG (c)" "$("$C1" --allow "" -p "$C55_UI")" "$want_c55_ui"
assert_eq "Cycle 55 pure-core ANSI/charts/SVG (zero-PATH sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p "$C55_UI")" "$want_c55_ui"

# TTY prompts/confirm/select over piped stdin (incl. BUG-115 leading-zero "08"/"010"/overflow & BUG-116 COLUMNS overflow) + BUG-117/118
C55_TTY='(let ((opts (list "o1" "o2" "o3" "o4" "o5" "o6" "o7" "o8" "o9" "o10"))) (list (tty/isatty?) (get (tty/size) "cols") (tty/prompt "N" "def") (tty/confirm "Go?" false) (tty/select "P" opts) (tty/select "P" opts) (try (tty/select "P" opts) (catch e (str/contains? e "invalid selection"))) (ansi/width (str "a" (str/from-bytes (list 239 184 160)) "b"))))'
tty_in=$(printf 'alice\nyes\n08\n010\n9223372036854775808\n')
tty_sh=$(printf '%s\n' "$tty_in" | COLUMNS=9223372036854775808 "$SHIMU" --pure-sh --allow "" -p "$C55_TTY" 2>/dev/null)
tty_c=$(printf '%s\n' "$tty_in" | COLUMNS=9223372036854775808 "$C1" --allow "" -p "$C55_TTY" 2>/dev/null)
assert_eq "Cycle 55 TTY + BUG-115/116/117 (sh)" "$tty_sh" '(false 80 "alice" true "o8" "o10" true 2)'
assert_eq "Cycle 55 TTY + BUG-115/116/117 (c)"  "$tty_c"  '(false 80 "alice" true "o8" "o10" true 2)'
C55_PROMPT_EOF='(list (tty/prompt "blank" nil) (tty/prompt "partial" nil) (tty/prompt "eof" nil) (tty/prompt "legacy") (tty/prompt "default" "fallback"))'
assert_eq "BUG-314 tty/prompt distinguishes blank input and EOF (sh)" \
  "$(printf '\nlast' | "$SHIMU" --pure-sh -p "$C55_PROMPT_EOF" 2>/dev/null)" '("" "last" nil "" "fallback")'
assert_eq "BUG-314 tty/prompt distinguishes blank input and EOF (c)" \
  "$(printf '\nlast' | "$C1" -p "$C55_PROMPT_EOF" 2>/dev/null)" '("" "last" nil "" "fallback")'
C55_DT='(list (get (sys/caps) "desktop") (try (ui/clip-get) (catch e e)) (try (ui/open "https://x") (catch e e)))'
assert_eq "Cycle 55 headless desktop unavailable (sh)" "$(DISPLAY="" WAYLAND_DISPLAY="" "$SHIMU" --pure-sh -p "$C55_DT")" '(nil "capability unavailable: desktop" "capability unavailable: desktop")'
assert_eq "Cycle 55 headless desktop unavailable (c)"  "$(DISPLAY="" WAYLAND_DISPLAY="" "$C1" -p "$C55_DT")" '(nil "capability unavailable: desktop" "capability unavailable: desktop")'
assert_eq "Cycle 55 --deny desktop (sh)" "$("$SHIMU" --pure-sh --deny desktop -p '(try (ui/notify "hi") (catch e e))')" '"capability denied: desktop"'
assert_eq "Cycle 55 --deny desktop (c)"  "$("$C1" --deny desktop -p '(try (ui/notify "hi") (catch e e))')" '"capability denied: desktop"'
# BUG-118: ui/open rejects dangerous URI schemes and jails local paths under --fs-root
mkdir -p "$TMP/c55_mock" "$TMP/c55_jail"
printf '#!/bin/sh\nexit 0\n' > "$TMP/c55_mock/xdg-open"; chmod +x "$TMP/c55_mock/xdg-open"
C55_B118='(list (try (ui/open "javascript:alert(1)") (catch e (str/contains? e "unsupported URI"))) (try (ui/open "file:///etc/passwd") (catch e (str/contains? e "unsupported URI"))) (try (ui/open "/etc/passwd") (catch e (str/contains? e "fs-root"))))'
assert_eq "BUG-118 ui/open scheme & fs-root guard (sh)" "$(DISPLAY=:0 PATH="$TMP/c55_mock:$PATH" "$SHIMU" --pure-sh --fs-root "$TMP/c55_jail" -p "$C55_B118")" '(true true true)'
assert_eq "BUG-118 ui/open scheme & fs-root guard (c)"  "$(DISPLAY=:0 PATH="$TMP/c55_mock:$PATH" "$C1" --fs-root "$TMP/c55_jail" -p "$C55_B118")" '(true true true)'
sd_sh=$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" --json "$DIR/examples/demos/status_dashboard.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
sd_c=$("$C1" --allow "" --json "$DIR/examples/demos/status_dashboard.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/status_dashboard.shimu parity (zero-PATH sh == c)" "$sd_sh" "$sd_c"

# Cycle 56 (Axis 1 — 402 builtins, 18 capabilities): net/*, http/serve, mcp/serve, --mcp & BUG-119..128
C56_MCP_IN=$(printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
  '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
  '{"jsonrpc":"2.0","id":2,"method":"ping"}' \
  '{"jsonrpc":"2.0","id":3,"method":"tools/list"}' \
  '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"stats","arguments":{"values":[1,4,2,8]}}}' \
  '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"reach","arguments":{"edges":[["a","b"],["b","c"]],"start":"a"}}}' \
  '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"stats","arguments":{"values":[]}}}' \
  '{bad json')
mcp_sh=$(printf '%s\n' "$C56_MCP_IN" | env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" --mcp "$DIR/examples/demos/mcp_agent_server.shimu")
mcp_c=$(printf '%s\n' "$C56_MCP_IN" | env -i PATH="" "$C1" --allow "" --mcp "$DIR/examples/demos/mcp_agent_server.shimu")
assert_eq "Cycle 56 --mcp examples/demos/mcp_agent_server.shimu parity (zero-PATH sh == c)" "$mcp_sh" "$mcp_c"
assert_eq "Cycle 56 --check --mcp (sh)" "$("$SHIMU" --pure-sh --check --mcp "$DIR/examples/demos/mcp_agent_server.shimu")" "$("$C1" --check --mcp "$DIR/examples/demos/mcp_agent_server.shimu")"
# BUG-120: direct tools map containing a tool literally named "tools"
printf '(map "tools" (map "description" "meta" "handler" (fn (a) "ok-tools")))\n' > "$TMP/c56_tools_tool.shimu"
t_in='{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"tools","arguments":{}}}'
want_t_out='{"jsonrpc":"2.0","id":1,"result":{"content":[{"type":"text","text":"ok-tools"}],"isError":false}}'
assert_eq "BUG-120 --mcp tool named 'tools' (sh)" "$(printf '%s\n' "$t_in" | "$SHIMU" --pure-sh --allow "" --mcp "$TMP/c56_tools_tool.shimu")" "$want_t_out"
assert_eq "BUG-120 --mcp tool named 'tools' (c)"  "$(printf '%s\n' "$t_in" | "$C1" --allow "" --mcp "$TMP/c56_tools_tool.shimu")" "$want_t_out"
# Capability isolation: --allow http cannot access net or net-listen; --allow net cannot access net-listen
C56_CAPS='(list (try (net/dns "127.0.0.1") (catch e e)) (try (http/serve (map) (fn (r) "x")) (catch e e)))'
assert_eq "Cycle 56 cap isolation --allow http (sh)" "$("$SHIMU" --pure-sh --allow http -p "$C56_CAPS")" '("capability denied: net" "capability denied: net-listen")'
assert_eq "Cycle 56 cap isolation --allow http (c)"  "$("$C1" --allow http -p "$C56_CAPS")" '("capability denied: net" "capability denied: net-listen")'
assert_eq "Cycle 56 net/dns 127.0.0.1 (sh)" "$("$SHIMU" --pure-sh --allow net -p '(net/dns "127.0.0.1")')" '("127.0.0.1")'
assert_eq "Cycle 56 net/dns 127.0.0.1 (c)"  "$("$C1" --allow net -p '(net/dns "127.0.0.1")')" '("127.0.0.1")'
# Idle http/serve timeout_ms parity
hs_sh=$("$SHIMU" --pure-sh --allow net-listen -p '(let ((r (http/serve (map "timeout_ms" 60) (fn (q) "ok")))) (list (get r "served") (get r "host") (> (get r "port") 0)))')
hs_c=$("$C1" --allow net-listen -p '(let ((r (http/serve (map "timeout_ms" 60) (fn (q) "ok")))) (list (get r "served") (get r "host") (> (get r "port") 0)))')
assert_eq "Cycle 56 http/serve idle timeout (sh)" "$hs_sh" '(0 "127.0.0.1" true)'
assert_eq "Cycle 56 http/serve idle timeout (c)"  "$hs_c"  '(0 "127.0.0.1" true)'

# Cycle 57 (Axis 2 — 412 builtins, 18 capabilities): proc/parallel, http/parallel, proc/spawn streaming, sys/trap, fs/watch & BUG-129..139
pr_sh=$("$SHIMU" --pure-sh --json "$DIR/examples/demos/parallel_runner.shimu" | sed 's/"runtime":"sh"/"runtime":"X"/')
pr_c=$("$C1" --json "$DIR/examples/demos/parallel_runner.shimu" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "examples/demos/parallel_runner.shimu parity (sh == c)" "$pr_sh" "$pr_c"
# BUG-131 (200 KiB JSON string fast-path in pure-sh) + BUG-139 (raw non-UTF-8 bytes in proc/parallel & proc/read-line) + BUG-134 (ignore trap not leaked)
C57_CORE='(do (sys/trap "USR1" "ignore") (let ((p (proc/parallel (list (list "sh" "-c" "kill -USR1 $$; echo NO") (list "sh" "-c" "printf \"\\377\\376\"") (map "argv" (list "cat") "stdin" (str/repeat "0123456789abcdef" 12800))))) (h (proc/spawn (list "sh" "-c" "printf \"\\377\\376\\n\"")))) (let ((rl (proc/read-line h 3000)) (w (proc/wait h 3000))) (sys/trap "USR1" "default") (list (get (nth p 0) "code") (str/len (get (nth p 1) "out")) (str/len (get (nth p 2) "out")) (str/len rl) (get w "code")))))'
assert_eq "Cycle 57 Axis 2 + BUG-131/134/139 (sh)" "$("$SHIMU" --pure-sh -p "$C57_CORE")" '(138 2 204800 2 0)'
assert_eq "Cycle 57 Axis 2 + BUG-131/134/139 (c)"  "$("$C1" -p "$C57_CORE")" '(138 2 204800 2 0)'
# BUG-136: proc/parallel timeout with grandchild holding pipe open must finish promptly (<1.5s)
C57_GC='(let ((r (proc/parallel (list (map "argv" (list "sh" "-c" "sleep 4 & sleep 4") "timeout_ms" 120))))) (list (get (nth r 0) "code") (get (nth r 0) "timed_out")))'
assert_eq "BUG-136 proc/parallel grandchild timeout (sh)" "$("$SHIMU" --pure-sh -p "$C57_GC")" '(124 true)'
assert_eq "BUG-136 proc/parallel grandchild timeout (c)"  "$("$C1" -p "$C57_GC")" '(124 true)'
# BUG-138: fs/watch timeout_ms clock starts AFTER on_ready (slow on_ready still polls >= 1)
mkdir -p "$TMP/c57_w"
C57_W="(> (get (fs/watch \"$TMP/c57_w\" (map \"interval_ms\" 30 \"timeout_ms\" 100 \"on_ready\" (fn () (sys/sleep 120))) (fn (e) true)) \"polls\") 0)"
assert_eq "BUG-138 fs/watch t0 after on_ready (sh)" "$("$SHIMU" --pure-sh -p "$C57_W")" 'true'
assert_eq "BUG-138 fs/watch t0 after on_ready (c)"  "$("$C1" -p "$C57_W")" 'true'
# Capability isolation for Axis 2
C57_CAP='(list (try (proc/parallel (list (list "true"))) (catch e e)) (try (http/parallel (list "http://127.0.0.1:1/x")) (catch e e)) (try (fs/watch "." (map "timeout_ms" 50) (fn (e) true)) (catch e e)))'
assert_eq "Cycle 57 cap isolation --allow \"\" (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$C57_CAP")" '("capability denied: exec" "capability denied: http" "capability denied: fs-read")'
assert_eq "Cycle 57 cap isolation --allow \"\" (c)"  "$("$C1" --allow "" -p "$C57_CAP")" '("capability denied: exec" "capability denied: http" "capability denied: fs-read")'

# Cycle 58 (Self-Documenting Source & shimu-Written Doc Generator src/tools/gendocs.shimu + BUG-141/142)
c58_syn_sh=$("$SHIMU" --pure-sh --check "$DIR/src/tools/gendocs.shimu")
c58_syn_c=$("$C1" --check "$DIR/src/tools/gendocs.shimu")
assert_contains "Cycle 58 src/tools/gendocs.shimu --check syntax (sh)" "$c58_syn_sh" "shimu check OK ("
assert_eq "Cycle 58 src/tools/gendocs.shimu --check syntax (c == sh)" "$c58_syn_c" "$c58_syn_sh"
c58_want=$("$C1" -e '
(let ((root (first (sys/args)))
      (s (sys/spec)))
  (let ((c10 (fs/read (path/join root "src/c/10_caps.c")))
        (shs (list/filter (fn (f) (str/ends-with? f ".sh")) (fs/list (path/join root "src/sh"))))
        (cs  (list/filter (fn (f) (str/ends-with? f ".c"))  (fs/list (path/join root "src/c")))))
    (let ((core-blk (first (str/split (nth (str/split-once c10 "CORE_SPECS[][2] = {") 1) "{NULL, NULL}")))
          (c10-lines (str/lines c10)))
      (let ((core-n (len (list/filter (fn (ln) (str/starts-with? (str/trim ln) "{\"")) (str/lines core-blk))))
            (cap-n  (len (list/filter (fn (ln) (str/starts-with? (str/trim ln) "SFNC(\"")) c10-lines)))
            (sf-n   (len (list/filter (fn (ln) (str/starts-with? (str/trim ln) "SF(\"")) c10-lines)))
            (grps   (apply + (list/map (fn (f)
                      (len (list/filter (fn (ln) (str/starts-with? ln "# @doc-group "))
                                        (str/lines (fs/read (path/join root "src/sh" f))))))
                    shs))))
        (println (str "gendocs check OK ("
                      (+ core-n cap-n) " builtins, "
                      sf-n " special forms, "
                      (len (get s "caps")) " caps, "
                      grps " groups, "
                      (len shs) " sh / " (len cs) " c modules)"))))))' -- "$DIR")
assert_eq "Cycle 58 src/tools/gendocs.shimu --check live repo (c)" \
  "$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$DIR")" \
  "$c58_want"
assert_eq "Cycle 58 src/tools/gendocs.shimu --check headless + --allow fs-read (c)" \
  "$(DISPLAY="" WAYLAND_DISPLAY="" "$C1" --allow fs-read "$DIR/src/tools/gendocs.shimu" --check --root "$DIR")" \
  "$c58_want"

# Negative coverage tests on an isolated copy of src/ + docs/DOCS.md
mkdir -p "$TMP/c58_neg/src/sh" "$TMP/c58_neg/src/c" "$TMP/c58_neg/docs"
cp "$DIR"/src/sh/*.sh "$TMP/c58_neg/src/sh/"
cp "$DIR"/src/c/*.c "$TMP/c58_neg/src/c/"
cp "$DIR/docs/DOCS.md" "$TMP/c58_neg/docs/DOCS.md"
# 1) Stale docs/DOCS.md fails --check
printf '\nstale\n' >> "$TMP/c58_neg/docs/DOCS.md"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs stale DOCS.md rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs stale DOCS.md msg" "$c58_err" "out of date"
cp "$DIR/docs/DOCS.md" "$TMP/c58_neg/docs/DOCS.md"
# 2) Undocumented builtin fails --check
sed 's/ gzip\/decompress-bytes//' "$DIR/src/sh/52_builtins_archives.sh" > "$TMP/c58_neg/src/sh/52_builtins_archives.sh"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs missing builtin rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs missing builtin msg" "$c58_err" "undocumented builtins"
# 3) Duplicate builtin fails --check
sed 's/tar\/pack/tar\/pack tar\/pack/' "$DIR/src/sh/52_builtins_archives.sh" > "$TMP/c58_neg/src/sh/52_builtins_archives.sh"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs duplicate builtin rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs duplicate builtin msg" "$c58_err" "duplicate @doc-fns"
# 4) Unknown @doc- directive typo fails --check
sed 's/@doc-group/@doc-gruop/' "$DIR/src/sh/52_builtins_archives.sh" > "$TMP/c58_neg/src/sh/52_builtins_archives.sh"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs unknown directive rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs unknown directive msg" "$c58_err" "unknown directive"
# 5) Invalid @doc-example syntax fails --check
sed 's/@doc-example.*/@doc-example (+ 1 2/' "$DIR/src/sh/52_builtins_archives.sh" > "$TMP/c58_neg/src/sh/52_builtins_archives.sh"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs bad example rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs bad example msg" "$c58_err" "invalid @doc-example"
cp "$DIR/src/sh/52_builtins_archives.sh" "$TMP/c58_neg/src/sh/52_builtins_archives.sh"
# 6) Missing @doc-c-module fails --check
tail -n +2 "$DIR/src/c/29b_builtins_archives.c" > "$TMP/c58_neg/src/c/29b_builtins_archives.c"
set +e
c58_err=$("$C1" "$DIR/src/tools/gendocs.shimu" --check --root "$TMP/c58_neg" 2>&1); c58_rc=$?
set -e
assert_eq "Cycle 58 gendocs missing @doc-c-module rc" "$c58_rc" "1"
assert_contains "Cycle 58 gendocs missing @doc-c-module msg" "$c58_err" "missing /* @doc-c-module"

# BUG-141 (lazy O(1) map index + intern_sym buckets + VMI_*/VMX_* env isolation) & BUG-142 (O(N) large-string split/replace)
C58_B141='(let ((m (map/from-entries (list/map (fn (i) (list (str "k/" i "?") i)) (range 100)))) (m2 (assoc (assoc m "k/0?" 999) "k/99?" 888))) (list (len m2) (get m2 "k/0?") (get m2 "k/50?") (get m2 "k/99?") (has? m2 "k/100?") (get (assoc (map "*" 1 "?" 2 "a" 3) "b" 4) "*")))'
assert_eq "BUG-141 large map + VMI/VMX env isolation (sh)" "$(VMI_1_1=evil VMX_1=1 "$SHIMU" --pure-sh --allow "" -p "$C58_B141")" '(100 999 50 888 false 1)'
assert_eq "BUG-141 large map + VMI/VMX env isolation (c)"  "$(VMI_1_1=evil VMX_1=1 "$C1" --allow "" -p "$C58_B141")" '(100 999 50 888 false 1)'
C58_B142='(let ((pad (str/repeat "abcde01234" 80))) (let ((s1 (str pad "\n# @doc-one\n" pad "\n# @doc-two\n" pad)) (s2 (str pad "aaa" pad "XXX" pad "\\*?[]" pad))) (list (len (str/split s1 "\n# @doc-")) (str/len (first (str/split-once s1 "\n# @doc-"))) (str/starts-with? (nth (str/split-once s1 "\n# @doc-") 1) "one\n") (len (str/split s2 "aa")) (len (str/split s2 "X")) (str/contains? (str/replace s2 "\\*?[]" "REPL") "REPL") (str/contains? (str/replace-first s1 "\n# @doc-" "FIRST:") "FIRST:one") (str/contains? (str/replace-first s1 "\n# @doc-" "FIRST:") "# @doc-two") (len (str/lines (str pad "\n" pad "\n" pad))))))'
assert_eq "BUG-142 O(N) large-string split/replace/lines (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$C58_B142")" '(3 800 true 3 4 true true true 3)'
assert_eq "BUG-142 O(N) large-string split/replace/lines (c)"  "$("$C1" --allow "" -p "$C58_B142")" '(3 800 true 3 4 true true true 3)'

# Cycle 59 (Bug-Hunt Sweep #1 — BUG-143..BUG-169 regressions)
# BUG-144: eval depth guard on nested -> and quasiquote/unquote
C59_D1='(do (def a 1) (def i 0) (while (< i 700) (set! a (list '\''-> a)) (set! i (+ i 1))) (try (eval a) (catch e (str/contains? e "eval nesting depth"))))'
C59_D2='(do (def a 1) (def i 0) (while (< i 700) (set! a (list '\''quasiquote (list '\''unquote a))) (set! i (+ i 1))) (try (eval a) (catch e (str/contains? e "eval nesting depth"))))'
assert_eq "BUG-144 nested -> eval depth (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$C59_D1")" "true"
assert_eq "BUG-144 nested -> eval depth (c)"  "$("$C1" --allow "" -p "$C59_D1")" "true"
assert_eq "BUG-144 nested qq/unquote eval depth (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$C59_D2")" "true"
assert_eq "BUG-144 nested qq/unquote eval depth (c)"  "$("$C1" --allow "" -p "$C59_D2")" "true"
# BUG-145: bootstrap env sanitization (SHA512, Ed25519 forgery, SHIMU_ASSET injection, UI_READY, _shimu_exp)
C59_E145='(list (str/slice (hash/sha512 "abc") 0 16) (self/assets) (ansi/style "hi" "red") (env/get "zz_a") (env/get "zz_b") (crypto/ed25519-verify? (list/repeat 32 0) (list 1 2 3) (list/repeat 64 0)))'
b145_sh=$(SHA512_K_READY=1 UI_READY=1 SHIMU_ASSET_N=1 SHIMU_ASSET_K_0=pwn SHIMU_ASSET_H_0=414243 ED_CONST_READY=1 EDL_0=255 _shimu_exp=hi zz_a=1 zz_b=2 "$SHIMU" --pure-sh --json -e "$C59_E145" | sed 's/"runtime":"sh"/"runtime":"X"/')
b145_c=$(SHA512_K_READY=1 UI_READY=1 SHIMU_ASSET_N=1 SHIMU_ASSET_K_0=pwn SHIMU_ASSET_H_0=414243 ED_CONST_READY=1 EDL_0=255 _shimu_exp=hi zz_a=1 zz_b=2 "$C1" --json -e "$C59_E145" | sed 's/"runtime":"c"/"runtime":"X"/')
assert_eq "BUG-145 env sanitization & Ed25519/SHA512/asset/UI immunity (sh == c)" "$b145_sh" "$b145_c"
# BUG-147 (py3 json/parse NUL), BUG-150 (md closing fence ``` bash), BUG-159 (proc/run exec), BUG-160 (UTF-8 spawn/parallel), BUG-162 (tar 101B /)
C59_MIX='(list (try (json/parse (str "[\"\\u0000\",\"" (str/repeat "\\n" 260) (str/repeat "a" 600) "\"]")) (catch e (str/contains? e "NUL"))) (len (md/blocks "```shimu\n(println \"a\n``` bash\nb\")\n```\n")) (get (proc/run (list "eval")) "code") (hex/encode (get (first (proc/parallel (list (list "printf" "%s" "héllo €")))) "out")) (try (tar/pack (list (map "name" (str "/" (str/repeat "a" 100)) "data" "x"))) (catch e (str/contains? e "too long"))))'
assert_eq "BUG-147/150/159/160/162 parity (sh)" "$("$SHIMU" --pure-sh -p "$C59_MIX")" '(true 1 127 "68c3a96c6c6f20e282ac" true)'
assert_eq "BUG-147/150/159/160/162 parity (c)"  "$("$C1" -p "$C59_MIX")" '(true 1 127 "68c3a96c6c6f20e282ac" true)'
# BUG-148: CLI mode overwrite (--verify / --caps / --spec with extra file arg must exit 2 and NOT execute file)
printf '(println "MUST_NOT_RUN")\n' > "$TMP/c59_evil.shimu"
set +e
c59_out=$("$SHIMU" --pure-sh --verify "$TMP/c59_evil.shimu" 2>&1); c59_rc=$?
c59_co=$("$C1" --caps "$TMP/c59_evil.shimu" 2>&1); c59_crc=$?
set -e
assert_eq "BUG-148 --verify extra arg rc" "$c59_rc" "2"
assert_eq "BUG-148 --caps extra arg rc (c)" "$c59_crc" "2"
assert_eq "BUG-148 -e code - treats - as arg (sh)" "$(printf '(println "BAD")\n' | "$SHIMU" --pure-sh -e '(println (sys/args))' -)" '("-")'
assert_eq "BUG-148 -e code - treats - as arg (c)"  "$(printf '(println "BAD")\n' | "$C1" -e '(println (sys/args))' -)" '("-")'
# BUG-151/152/154/168: --fs-root symlink mv + write-atomic blocked, 0-arg self/install denied, sys/which jailed, self-symlink mv parity
mkdir -p "$TMP/c59_jail/sub" "$TMP/c59_out_inst"
printf 'ORIG\n' > "$TMP/c59_outside.txt"
printf '#!/bin/sh\n' > "$TMP/c59_out_exec"; chmod +x "$TMP/c59_out_exec"
set +e
"$SHIMU" --pure-sh --allow fs-write,fs-rich --fs-root "$TMP/c59_jail" -e "(do (fs/symlink \"../c59_outside.txt\" \"$TMP/c59_jail/sub/s\") (fs/mv \"$TMP/c59_jail/sub/s\" (str \"$TMP/c59_jail/x.shimu_tmp.\" (sys/pid) \".1\")) (fs/write-atomic \"$TMP/c59_jail/x\" \"PWN\"))" >/dev/null 2>&1
"$C1" --allow fs-write,fs-rich --fs-root "$TMP/c59_jail" -e "(do (fs/symlink \"../c59_outside.txt\" \"$TMP/c59_jail/sub/sc\") (fs/mv \"$TMP/c59_jail/sub/sc\" (str \"$TMP/c59_jail/xc.shimu_tmp.\" (sys/pid) \".1\")) (fs/write-atomic \"$TMP/c59_jail/xc\" \"PWN\"))" >/dev/null 2>&1
SHIMU_INSTALL_DIR="$TMP/c59_out_inst" "$SHIMU" --pure-sh --allow "" --deny fs-write,c-compiler --fs-root "$TMP/c59_jail" -e '(self/install)' >/dev/null 2>&1; rc152=$?
set -e
assert_eq "BUG-151 outside file untouched" "$(cat "$TMP/c59_outside.txt")" "ORIG"
assert_eq "BUG-152 0-arg self/install denied & no file written" "${rc152}-$([ -e "$TMP/c59_out_inst/shimu" ] && printf bad || printf ok)" "1-ok"
assert_eq "BUG-154 sys/which --fs-root (sh)" "$("$SHIMU" --pure-sh --allow fs-read --fs-root "$TMP/c59_jail" -p "(list (try (sys/which \"$TMP/c59_out_exec\") (catch e (str/contains? e \"fs-root\"))) (nil? (sys/which \"sh\")))")" '(true true)'
assert_eq "BUG-154 sys/which --fs-root (c)"  "$("$C1" --allow fs-read --fs-root "$TMP/c59_jail" -p "(list (try (sys/which \"$TMP/c59_out_exec\") (catch e (str/contains? e \"fs-root\"))) (nil? (sys/which \"sh\")))")" '(true true)'
touch "$TMP/c59_jail/tgt"; ln -s "$TMP/c59_jail/tgt" "$TMP/c59_jail/selflnk"
assert_eq "BUG-168 fs/mv self-symlink (sh)" "$(cd "$TMP/c59_jail" && "$SHIMU" --pure-sh -p '(fs/mv "./selflnk" "selflnk")')" "true"
assert_eq "BUG-168 fs/mv self-symlink (c)"  "$(cd "$TMP/c59_jail" && "$C1" -p '(fs/mv "./selflnk" "selflnk")')" "true"
# BUG-163 (gzip FHCRC + PATH="" multi-member + trailing NULs) & BUG-165 (math/eval allowlisted fns) & BUG-166 (mcp/serve NUL)
C59_GZ='(list (try (gzip/decompress-bytes (list 31 139 8 2 0 0 0 0 2 255 222 173 203 72 205 201 201 87 40 207 47 202 73 1 0 133 17 74 242 11 0 0 0)) (catch e true)) (try (gzip/decompress-bytes (concat (gzip/compress-bytes (list 97)) (list 0 0))) (catch e true)) (let ((g (gzip/compress-bytes (list 97)))) (gzip/decompress-bytes (concat g g))))'
assert_eq "BUG-163 gzip FHCRC/trail-NUL/multi-member (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$C59_GZ")" '(true true (97 97))'
assert_eq "BUG-163 gzip FHCRC/trail-NUL/multi-member (c)"  "$("$C1" --allow "" -p "$C59_GZ")" '(true true (97 97))'
assert_eq "BUG-163 gzip PATH=\"\" multi-member (sh)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p '(let ((g (gzip/compress-bytes (list 97)))) (gzip/decompress-bytes (concat g g)))')" '(97 97)'
C59_MATH='(list (math/eval "abs(-5)") (math/eval "floor(-3.2)") (math/eval "ceil(3.2)") (math/eval "pow(2,10)") (math/eval "min(3,7)") (math/eval "max(3,7)"))'
assert_eq "BUG-165 math/eval allowlisted fns (sh)" "$("$SHIMU" --pure-sh -p "$C59_MATH")" '("5" "-4" "4" "1024" "3" "7")'
assert_eq "BUG-165 math/eval allowlisted fns (c)"  "$("$C1" -p "$C59_MATH")" '("5" "-4" "4" "1024" "3" "7")'
assert_contains "BUG-166 mcp/serve NUL stdin rejected (sh)" "$(printf '{"jsonrpc":"2.0",\000"id":1,"method":"ping"}\n' | "$SHIMU" --pure-sh -p '(mcp/serve (map))')" '-32700'
assert_contains "BUG-166 mcp/serve NUL stdin rejected (c)"  "$(printf '{"jsonrpc":"2.0",\000"id":1,"method":"ping"}\n' | "$C1" -p '(mcp/serve (map))')" '-32700'

# Cycle 60 regressions (BUG-170..BUG-172): predictable /tmp symlink & private 0700 temp dir isolation
mkdir -p "$TMP/c60_tmp"
printf 'KEEP60' > "$TMP/c60_victim.txt"
c60_p_sh=$(TMPDIR="$TMP/c60_tmp" sh -c 'ln -s "$1" "$TMPDIR/shimu_proc_$$_1.out"; exec "$2" --pure-sh -p "(get (proc/run (list \"echo\" \"PWN\")) \"out\")"' _ "$TMP/c60_victim.txt" "$SHIMU")
assert_eq "BUG-171 sh proc/run ignores pre-planted symlink" "${c60_p_sh}|$(cat "$TMP/c60_victim.txt")" '"PWN\n"|KEEP60'
TMPDIR="$TMP/c60_tmp" sh -c 'ln -s "$1" "$TMPDIR/shimu_hbody_$$_1"; exec "$2" -e "(try (http/req (map \"url\" \"http://127.0.0.1:1/x\" \"method\" \"POST\" \"body\" \"s\")) (catch e e))"' _ "$TMP/c60_victim.txt" "$C1" >/dev/null 2>&1
assert_eq "BUG-170 C http/req ignores pre-planted symlink" "$(cat "$TMP/c60_victim.txt")" "KEEP60"
TMPDIR="$TMP/c60_tmp" sh -c 'ln -s "$1" "$TMPDIR/shimu_gzi_$$"; exec "$2" --pure-sh -e "(gzip/compress-bytes (str/to-bytes \"PWN\"))"' _ "$TMP/c60_victim.txt" "$SHIMU" >/dev/null 2>&1
assert_eq "BUG-171 sh gzip ignores pre-planted symlink" "$(cat "$TMP/c60_victim.txt")" "KEEP60"
c60_perm=$(TMPDIR="$TMP/c60_tmp" "$SHIMU" --pure-sh -p '(get (proc/run (list "sh" "-c" "stat -c %a \"$(dirname $(readlink /proc/$$/fd/0))\"") (map "stdin" "secret")) "out")')
assert_eq "BUG-171 sh proc/run private 0700 temp dir" "$c60_perm" '"700\n"'
TMPDIR="$TMP/c60_tmp" sh -c 'mkdir -p "$TMPDIR/shimu_cbuild_$$"; ln -s "$1" "$TMPDIR/shimu_cbuild_$$/shimu.c"; exec "$2" -e "(self/compile \"$3\")"' _ "$TMP/c60_victim.txt" "$C1" "$TMP/c60_out_c" >/dev/null 2>&1
assert_eq "BUG-172 C self/compile ignores pre-created dir symlink" "$(cat "$TMP/c60_victim.txt")" "KEEP60"

# Cycle 61 regressions (BUG-173..BUG-178): dash 1000-frame flat dispatch, range INT64_MIN, bash IFS CR/VT/FF, eval depth, json \u hex, special-form msgs
assert_eq "BUG-173 dash list/any? 148 + 500-deep str" "$(dash "$SHIMU" --pure-sh -p '(list (do (defn f (n) (if (= n 0) false (list/any? f (list (- n 1))))) (f 148)) (try (do (defn g (n) (if (< n 0) 0 (list/any? g (list (+ n 1))))) (g 0)) (catch e e)) (do (def x 1) (def i 0) (while (< i 500) (set! x (list x)) (set! i (+ i 1))) (defn h (n) (if (= n 0) (str/len (str x)) (h (- n 1)))) (h 145)))')" '(false "recursion depth exceeded (limit: 150)" 1001)'
assert_eq "BUG-174 range INT64_MIN 0 (sh == c)" "$("$SHIMU" --pure-sh -p '(try (range -9223372036854775808 0) (catch e e))')|$("$C1" -p '(try (range -9223372036854775808 0) (catch e e))')" '"range: length exceeds limit (1000000)"|"range: length exceeds limit (1000000)"'
C61_IFS='(let ((vt (json/parse "\"\\u000b\"")) (ff (json/parse "\"\\f\""))) (list (len (str/split (str "a\r\rb" (str/repeat "x" 600)) "\r")) (str/slice (str/replace (str "\ra" (str/repeat "x" 600)) "\r" "!") 0 2) (len (str/split (str "a" vt vt "b" (str/repeat "x" 600)) vt)) (len (str/split (str "a" ff ff "b" (str/repeat "x" 600)) ff))))'
assert_eq "BUG-175 bash IFS CR/VT/FF split/replace" "$(bash --posix "$SHIMU" --pure-sh -p "$C61_IFS")" '(3 "!a" 3 3)'
C61_PAR='(list (try (do (defn f (n) (if (= n 0) 0 (let ((m (- n 1))) (+ 1 (f m))))) (f 140)) (catch e e)) (json/valid? (str "\"" (str/repeat "\\n" 300) (str/repeat "a" 600) "\\u0x41\"")) (try (json/parse (str "\"" (str/repeat "a" 1100) "\\q\"")) (catch e e)) (try (def "x" 1) (catch e e)) (try (let ((1 2)) 3) (catch e e)) (try (try 1 (catch e)) (catch x x)))'
assert_eq "BUG-176/177/178 parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C61_PAR")" "$("$C1" -p "$C61_PAR")"

# Cycle 62 regressions (BUG-179..BUG-185): C inflate cross-member backref, http/serve sys/trap, fs/walk "./", gzip/json/datalog parity, build.sh temp isolation
mkdir -p "$TMP/c62_w/sub" "$TMP/c62_tmp"; touch "$TMP/c62_w/sub/f"
C62_E='(list (try (gzip/decompress-bytes (list 31 139 8 0 0 0 0 0 0 255 1 3 0 252 255 97 98 99 194 65 36 53 3 0 0 0 31 139 8 0 0 0 0 0 0 255 3 34 0 194 65 36 53 3 0 0 0)) (catch e e)) (fs/walk "./") (fs/glob "*" "./") (try (gzip/compress-bytes (list "a")) (catch e e)) (try (json/parse (str "\"" (str/repeat "\\n" 600) "\\ud800\\uZZZZ\"")) (catch e e)) (try (datalog/query (list) (list (map "head" (list "p" (list 1)))) (list "p" "?x")) (catch e e)))'
assert_eq "BUG-179/181/182/183/184 parity (sh == c)" "$(cd "$TMP/c62_w" && "$SHIMU" --pure-sh -p "$C62_E")" "$(cd "$TMP/c62_w" && "$C1" -p "$C62_E")"
printf 'KEEP62' > "$TMP/c62_vic.txt"
TMPDIR="$TMP/c62_tmp" sh -c 'ln -s "$1" "$TMPDIR/shimu_body_$$"; exec "$2" --check' _ "$TMP/c62_vic.txt" "$DIR/build.sh" >/dev/null 2>&1
assert_eq "BUG-185 build.sh ignores pre-planted TMPDIR symlink" "$(cat "$TMP/c62_vic.txt")" "KEEP62"

# Cycle 63 regressions (BUG-186..BUG-190): gzip no-py3/min-PATH, C incomplete Huffman, leading-dash TMPDIR, fs/mktemp TMPDIR=/, json/parse trailing \
C63_E='(list (try (gzip/decompress-bytes (list 31 139 8 0 0 0 0 0 0 255 5 0 240 0 8 0 0 0 0 0 0 0 4 0 128 190 251 128 0 0 0 0 0 0 0 0 0 0)) (catch e (str/contains? e "invalid or corrupted"))) (try (json/parse (str "\"" (str/repeat "a" 1050) "\\")) (catch e e)) (try (json/parse (str "\"" (str/repeat "a" 1050) "\"X")) (catch e (str/contains? e "trailing"))))'
assert_eq "BUG-187/190 incomplete Huffman & json trailing escape (sh == c)" "$("$SHIMU" --pure-sh -p "$C63_E")" "$("$C1" -p "$C63_E")"
assert_eq "BUG-189 fs/mktemp TMPDIR=/ parity (sh == c)" "$(TMPDIR=/ "$SHIMU" --pure-sh -p '(try (fs/mktemp "t_") (catch e "ERR"))')|$(TMPDIR=/ "$C1" -p '(try (fs/mktemp "t_") (catch e "ERR"))')" '"ERR"|"ERR"'

# Cycle 64 regressions (BUG-191..BUG-195): FHCRC/member2 gzip, leading-dash & relative TMPDIR across c/run, self/compile, fs/mktemp
mkdir -p "$TMP/c64/-dashdir" "$TMP/c64/reltmp" "$TMP/c64/othercwd"
assert_eq "BUG-193/195 c/run -dashdir & reltmp+cwd (sh)" "$(cd "$TMP/c64" && TMPDIR=-dashdir "$SHIMU" --pure-sh -p '(get (c/run "#include <stdio.h>\nint main(){printf(\"OK\");return 0;}") "out")')|$(cd "$TMP/c64" && TMPDIR=reltmp "$SHIMU" --pure-sh -p '(get (c/run "#include <stdio.h>\nint main(){printf(\"OK2\");return 0;}" (map "cwd" "othercwd")) "out")')" '"OK"|"OK2"'
assert_eq "BUG-193/195 c/run -dashdir & reltmp+cwd (c)"  "$(cd "$TMP/c64" && TMPDIR=-dashdir "$C1" -p '(get (c/run "#include <stdio.h>\nint main(){printf(\"OK\");return 0;}") "out")')|$(cd "$TMP/c64" && TMPDIR=reltmp "$C1" -p '(get (c/run "#include <stdio.h>\nint main(){printf(\"OK2\");return 0;}" (map "cwd" "othercwd")) "out")')" '"OK"|"OK2"'
c64_mk=$(cd "$TMP/c64" && TMPDIR=-dashdir "$SHIMU" --pure-sh -e '(let ((p (fs/mktemp "p_"))) (println (get (fs/stat p) "mode")) (fs/rm p))')
assert_eq "BUG-194 fs/mktemp -dashdir mode 0600 (sh)" "$c64_mk" "384"

# Cycle 65 regressions (BUG-196..BUG-201): EINTR safety, /dev/full, proc/wait trap, eval-depth & error parity
C65_196='(do (def h 0) (sys/trap "USR1" (fn (s) (set! h (+ h 1)))) (let ((r (sh/exec (str "sleep 0.1; kill -USR1 " (sys/pid) "; sleep 0.1; echo done")))) (list (get r "code") (get r "out") h)))'
assert_eq "BUG-196 sh/exec EINTR (sh == c)" "$("$SHIMU" --pure-sh -p "$C65_196")|$("$C1" -p "$C65_196")" '(0 "done\n" 1)|(0 "done\n" 1)'
c65_p="$TMP/c65_pid"
for c65_m in sh c; do
  rm -f "$c65_p"
  c65_out=$( (
    while [ ! -s "$c65_p" ]; do sleep 0.05; done
    c65_t=$(cat "$c65_p")
    sleep 0.1; kill -USR1 "$c65_t" 2>/dev/null || true; sleep 0.1
    printf 'hello '
    sleep 0.1; kill -USR1 "$c65_t" 2>/dev/null || true; sleep 0.1
    printf 'world\n'
  ) | if [ "$c65_m" = "sh" ]; then "$SHIMU" --pure-sh -e "(do (def hits 0) (sys/trap \"USR1\" (fn (s) (set! hits (+ hits 1)))) (fs/write \"$c65_p\" (str (sys/pid))) (def s (io/read-stdin)) (println (str hits \"|\" s)))"
      else "$C1" -e "(do (def hits 0) (sys/trap \"USR1\" (fn (s) (set! hits (+ hits 1)))) (fs/write \"$c65_p\" (str (sys/pid))) (def s (io/read-stdin)) (println (str hits \"|\" s)))"; fi )
  assert_eq "BUG-197 io/read-stdin EINTR ($c65_m)" "$c65_out" "2|hello world"
done
if [ -w /dev/full ]; then
  C65_FULL='(list (try (fs/write "/dev/full" "x") (catch e e)) (try (fs/append "/dev/full" "x") (catch e e)))'
  assert_eq "BUG-198/201 /dev/full write & append (sh == c)" "$("$SHIMU" --pure-sh -p "$C65_FULL")|$("$C1" -p "$C65_FULL")" '("fs/write: cannot write '\''/dev/full'\''" "fs/append: cannot append '\''/dev/full'\''")|("fs/write: cannot write '\''/dev/full'\''" "fs/append: cannot append '\''/dev/full'\''")'
fi
C65_PW='(let ((me (sys/pid))) (def h (proc/spawn (list "sh" "-c" (str "sleep 0.1; kill -USR1 " me "; sleep 5")))) (def t false) (sys/trap "USR1" (fn (s) (do (set! t true) (proc/kill h "KILL")))) (list (get (proc/wait h) "code") t))'
assert_eq "BUG-199 untimed proc/wait sys/trap (sh == c)" "$("$SHIMU" --pure-sh -p "$C65_PW")|$("$C1" -p "$C65_PW")" '(137 true)|(137 true)'
C65_PAR='(list (do (defn fq (n) (if (= n 0) (quote ()) (quasiquote ((unquote (fq (- n 1))))))) (list (try (len (fq 106)) (catch e e)) (try (len (fq 107)) (catch e e)))) (do (defn fm (n) (if (= n 0) 0 (first (list/map fm (list (- n 1)))))) (list (try (fm 128) (catch e e)) (try (fm 129) (catch e e)))) (try (fs/mktemp) (catch e e)) (try (fs/mktemp "p_" true) (catch e e)))'
assert_eq "BUG-200/201 eval-depth & fs/mktemp parity (sh == c)" "$(TMPDIR=/nonexistent-shimu-c65 "$SHIMU" --pure-sh -p "$C65_PAR")" "$(TMPDIR=/nonexistent-shimu-c65 "$C1" -p "$C65_PAR")"

# Cycle 66 regressions (BUG-202..BUG-209): timed proc/run EINTR, sh fs/write-bytes /dev/full, short proc/wait, --trace-effects depth, tty \r, error parity
C66_202='(do (def h 0) (sys/trap "USR1" (fn (s) (set! h (+ h 1)))) (let ((r (proc/run (list "sh" "-c" (str "sleep 0.1; kill -USR1 " (sys/pid) "; sleep 0.1; echo out; echo err >&2")) (map "timeout_ms" 4000)))) (list (get r "code") (get r "out") (get r "err") h)))'
assert_eq "BUG-202 timed proc/run EINTR (sh == c)" "$("$SHIMU" --pure-sh -p "$C66_202")|$("$C1" -p "$C66_202")" '(0 "out\n" "err\n" 1)|(0 "out\n" "err\n" 1)'
if [ -w /dev/full ]; then
  assert_eq "BUG-203 fs/write-bytes /dev/full (sh == c)" "$("$SHIMU" --pure-sh -p '(try (fs/write-bytes "/dev/full" (list 65)) (catch e e))')|$("$C1" -p '(try (fs/write-bytes "/dev/full" (list 65)) (catch e e))')" '"fs/write-bytes: cannot write '\''/dev/full'\''"|"fs/write-bytes: cannot write '\''/dev/full'\''"'
fi
C66_206='(list (let ((me (sys/pid))) (def h nil) (def t false) (sys/trap "USR1" (fn (s) (do (set! t true) (when h (proc/kill h "KILL"))))) (set! h (proc/spawn (list "sh" "-c" (str "sleep 0.04; kill -USR1 " me "; sleep 5")))) (let ((r (proc/wait h 140))) (list (get r "code") (get r "timed_out") t))) (let ((h (proc/spawn (list "true")))) (proc/wait h) (list (try (proc/wait h) (catch e e)) (try (proc/kill h) (catch e e)))))'
assert_eq "BUG-206 proc/wait <=150ms & closed handle (sh == c)" "$("$SHIMU" --pure-sh -p "$C66_206")" "$("$C1" -p "$C66_206")"
C66_207='(do (defn f (n) (if (= n 0) 0 (first (list/map f (list (- n 1)))))) (list (try (f 128) (catch e e)) (try (f 129) (catch e e))))'
assert_eq "BUG-207 --trace-effects depth parity (sh == c)" "$("$SHIMU" --pure-sh --trace-effects "$TMP/c66_tr.jsonl" -p "$C66_207")" "$("$C1" --trace-effects "$TMP/c66_tr.jsonl" -p "$C66_207")"
assert_eq "BUG-208 tty/confirm & select leading CR (sh == c)" "$(printf '\ry\n' | "$SHIMU" --pure-sh -p '(tty/confirm "Q" false)')|$(printf '\ry\n' | "$C1" -p '(tty/confirm "Q" false)')|$(printf '\r1\n' | "$SHIMU" --pure-sh -p '(tty/select "Q" (list "a" "b"))')|$(printf '\r1\n' | "$C1" -p '(tty/select "Q" (list "a" "b"))')" 'true|true|"a"|"a"'
C66_209='(list (try (proc/parallel (list (map "argv" (list "true") "cwd" "/nonexistent_c66"))) (catch e e)) (try (proc/spawn (list "true") (map "cwd" "/nonexistent_c66")) (catch e e)) (try (proc/spawn (list "/nonexistent_bin_c66")) (catch e e)) (try (fs/list "/nonexistent_c66") (catch e e)) (try (fs/mv "/nonexistent_c66" "/tmp/x_c66") (catch e e)))'
assert_eq "BUG-209 proc & fs error parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C66_209")" "$("$C1" -p "$C66_209")"

# Cycle 67 (Batch A — 423 builtins): clocks, binary stdio, CSPRNG, HKDF-SHA256, ChaCha20-Poly1305 AEAD, Ed25519 keypair/sign, HTTP headers/binary/download
C67_E='(list (let ((t1 (sys/time-ms)) (m1 (sys/mono-ms))) (list (> t1 1700000000000) (>= m1 0))) (hex/encode-bytes (crypto/hkdf-sha256 (list/repeat 22 11) (hex/decode-bytes "000102030405060708090a0b0c") (hex/decode-bytes "f0f1f2f3f4f5f6f7f8f9") 42)) (let ((k (hex/decode-bytes "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f")) (n (hex/decode-bytes "070000004041424344454647")) (a (hex/decode-bytes "50515253c0c1c2c3c4c5c6c7")) (p (str/to-bytes "shimu-aead"))) (let ((ct (crypto/aead-encrypt k n p a))) (list (= (crypto/aead-decrypt k n ct a) p) (try (crypto/aead-decrypt k n ct (list 0)) (catch e e))))) (let ((kp (crypto/ed25519-keypair (hex/decode-bytes "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")))) (let ((s (crypto/ed25519-sign (get kp "seed") (list)))) (list (hex/encode-bytes (get kp "public")) (crypto/ed25519-verify? (get kp "public") (list) s)))))'
assert_eq "Batch A clocks/HKDF/AEAD/Ed25519 parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C67_E")" "$("$C1" -p "$C67_E")"
assert_eq "Batch A binary stdio roundtrip (sh == c)" "$(printf 'A\000B\377' | "$SHIMU" --pure-sh -e '(io/write-stdout-bytes (io/read-stdin-bytes))' | od -An -t u1 -v | tr -s ' \n' ' ')|$(printf 'A\000B\377' | "$C1" -e '(io/write-stdout-bytes (io/read-stdin-bytes))' | od -An -t u1 -v | tr -s ' \n' ' ')" " 65 0 66 255 | 65 0 66 255 "
assert_contains "Batch A examples/demos/encrypted_vault.shimu (sh)" "$("$SHIMU" --pure-sh "$DIR/examples/demos/encrypted_vault.shimu")" '"verified":true'
assert_contains "Batch A examples/demos/encrypted_vault.shimu (c)"  "$("$C1" "$DIR/examples/demos/encrypted_vault.shimu")" '"verified":true'
# BUG-213/218/219 regressions: SIGPIPE catchable on io/write-stdout-bytes, minimal PATH honest errors, trace-effects
assert_eq "BUG-213 io/write-stdout-bytes SIGPIPE catchable (sh == c)" "$(python3 -W ignore -c 'import os,subprocess,sys
for cmd in ([sys.argv[1],"--pure-sh"],[sys.argv[2]]):
    r,w=os.pipe(); os.close(r)
    p=subprocess.run(cmd+["-e","(try (io/write-stdout-bytes (list 65 66)) (catch e (eprintln e)))"],stdout=w,stderr=subprocess.PIPE)
    os.close(w); print(p.returncode, p.stderr.decode().strip())' "$SHIMU" "$C1")" "0 io/write-stdout-bytes: write failed
0 io/write-stdout-bytes: write failed"
assert_contains "BUG-218 PATH=\"\" io/read-stdin-bytes honest error" "$(printf '\000' | env -i PATH="" "$SHIMU" --pure-sh -p '(try (io/read-stdin-bytes 0) (catch e e))')" "unavailable"
assert_contains "BUG-218 PATH=\"\" sys/time-ms honest error" "$(env -i PATH="" "$SHIMU" --pure-sh -p '(try (sys/time-ms) (catch e e))')" "unavailable"

# Cycle 68 (Batch B — 433 builtins, 19 caps): real-time game input (Kitty/VT/SGR/synth-up), pure-core sound synth & WAV, audio cap
C68_TTY='(tty/with-raw (map "release_ms" 60) (fn () (def out (list)) (def go true) (while go (let ((ev (tty/read-event 200))) (set! out (push out ev)) (when (= (get ev "type") "eof") (set! go false)))) out))'
assert_eq "Batch B tty Kitty+SGR+VT+synth-up parity (sh == c)" "$(printf '\033[97;1:1u\033[97;1:2u\033[97;1:3u\033[<0;3;4M\033[<0;3;4m\033[Ax' | "$SHIMU" --pure-sh -p "$C68_TTY")" "$(printf '\033[97;1:1u\033[97;1:2u\033[97;1:3u\033[<0;3;4M\033[<0;3;4m\033[Ax' | "$C1" -p "$C68_TTY")"
C68_AUD='(let ((w1 (audio/synth (map "wave" "sine" "note" "A4" "duration_ms" 10 "sample_rate" 8000))) (w2 (audio/seq "C4:8 R:4 E4:8" (map "wave" "square" "sample_rate" 8000)))) (let ((mx (audio/mix (list w1 w2) 600))) (let ((wv (audio/wav-encode mx 8000))) (let ((dc (audio/wav-decode wv))) (list (audio/note->hz "A4") (audio/note->hz 60) (len wv) (get dc "sample_rate") (= (get dc "samples") mx) (hash/sha256-bytes wv))))))'
assert_eq "Batch B audio DSP/WAV bit-parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C68_AUD")" "$("$C1" -p "$C68_AUD")"
assert_eq "Batch B examples/demos/retro_arcade.shimu --demo (sh == c)" "$("$SHIMU" --pure-sh "$DIR/examples/demos/retro_arcade.shimu" --demo)" "$("$C1" "$DIR/examples/demos/retro_arcade.shimu" --demo)"
# BUG-220..229 regressions: SGR octal 08/010, 3-param Kitty, :02, embedded NUL CSI, CRLF MML
C68_FIX='(list (tty/read-event 500) (tty/read-event 500) (tty/read-event 500) (tty/read-event 500))'
assert_eq "BUG-220/223/226 SGR octal + 3-param Kitty + NUL CSI (sh == c)" "$(printf '\033[<08;08;08M\033[<010;010;010M\033[97;5:02;97u\033[9\0007u' | "$SHIMU" --pure-sh -p "$C68_FIX")" "$(printf '\033[<08;08;08M\033[<010;010;010M\033[97;5:02;97u\033[9\0007u' | "$C1" -p "$C68_FIX")"
assert_eq "BUG-225 audio/seq CRLF parity (sh == c)" "$("$SHIMU" --pure-sh -p '(len (audio/seq "C4:5\r\nE4:5" (map "sample_rate" 8000)))')|$("$C1" -p '(len (audio/seq "C4:5\r\nE4:5" (map "sample_rate" 8000)))')" "80|80"

# Cycle 69 (Batch C — 445 builtins): PKZIP, strict RFC 3629 UTF-8, TOML 1.0, Hiccup XML, interactive --repl, BUG-230..245
C69_CORE='(list (let ((z (zip/create (list (map "name" "a.txt" "data" (str/repeat "hello zip " 16)) (map "name" "b.bin" "data" (list 0 1 254 255) "compress" false))))) (list (len (zip/list z)) (get (first (zip/list z)) "method") (str/from-bytes (get (first (zip/extract z)) "bytes")) (get (nth (zip/extract z) 1) "bytes"))) (list (utf8/valid? "café🚀") (utf8/valid? (list 192 175)) (utf8/valid? (list 237 160 128)) (utf8/len "café🚀") (utf8/slice "café🚀" 1 4) (utf8/from-codepoints (utf8/codepoints "café🚀"))) (let ((m (map "a" (list (map "b" (map "x" 1)) (map "b" (map "x" 2)))))) (= m (toml/parse (toml/encode m)))) (try (toml/encode (map "a" nil)) (catch e e)) (try (xml/parse "<a><b></a>") (catch e e)) (xml/parse "<!DOCTYPE x SYSTEM \"a>b\"><x k=\"1\t2\n3\">a&amp;b<![CDATA[<raw>]]></x>") (= (xml/parse (svg/render (list "svg" (map "w" "10") (list "rect" (map "x" "1"))))) (list "svg" (map "w" "10") (list "rect" (map "x" "1")))))'
assert_eq "Batch C ZIP/UTF-8/TOML/XML parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C69_CORE")" "$("$C1" -p "$C69_CORE")"
assert_eq "Batch C examples/demos/zip_toml_xml_demo.shimu PATH=\"\" (sh == c)" "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/zip_toml_xml_demo.shimu" | grep -c 'demo OK')" "$(env -i PATH="" "$C1" --allow "" "$DIR/examples/demos/zip_toml_xml_demo.shimu" | grep -c 'demo OK')"
assert_eq "Batch C --repl multi-line/:clear-in-str/:reset/:quit parity (sh == c)" \
  "$(printf '(def s "a\n:clear\nb")\n(def x 10)\n:env\n:reset\n:env\n; comment\n'\''\n(1 2)\n:quit' | "$SHIMU" --pure-sh --repl | tail -n +2 | sed 's/shimu\[sh\]> /P> /g')" \
  "$(printf '(def s "a\n:clear\nb")\n(def x 10)\n:env\n:reset\n:env\n; comment\n'\''\n(1 2)\n:quit' | "$C1" --repl | tail -n +2 | sed 's/shimu\[c\]> /P> /g')"
C69_FIX='(list (try (toml/parse "t = 12:ab:cd\n") (catch e e)) (try (toml/parse "a = [1, 2]\n[[a]]\nx = 1\n") (catch e e)) (try (toml/parse "a = { x = 1 }\na.y = 2\n") (catch e e)) (try (toml/parse "a.b = 1\n[a]\nc = 2\n") (catch e e)) (try (xml/parse "<!-- a -- b --><a/>") (catch e e)) (try (xml/parse "<a>x]]>y</a>") (catch e e)) (try (xml/parse "<a>&#1;</a>") (catch e e)) (try (zip/create (list (map "name" "C:evil" "data" "x"))) (catch e e)) (try (utf8/slice "abc" 0 "bad") (catch e e)))'
assert_eq "BUG-230..245 TOML/XML/ZIP/UTF8 edge parity (sh == c)" "$("$SHIMU" --pure-sh -p "$C69_FIX")" "$("$C1" -p "$C69_FIX")"

# Cycle 70 (Batch D — 447 builtins): Zero-dep Stage-0 C0 -> x86_64 ELF64 compiler (cc/compile, cc/exec) + BUG-246..269
C70_BARE='(let ((b (cc/compile "int main(){return 42;}" (map "preamble" false)))) (list (len b) (list/slice b 0 4) (hash/sha256-bytes b)))'
assert_eq "Batch D cc/compile bare ELF64 bit-parity under PATH=\"\" --allow \"\" (sh == c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p "$C70_BARE")" \
  "$(env -i PATH="" "$C1" --allow "" -p "$C70_BARE")"
assert_eq "Batch D examples/demos/bootstrap_compiler.shimu --deny c-compiler (sh == c)" \
  "$("$SHIMU" --pure-sh --deny c-compiler "$DIR/examples/demos/bootstrap_compiler.shimu")" \
  "$("$C1" --deny c-compiler "$DIR/examples/demos/bootstrap_compiler.shimu")"
assert_eq "Batch D examples/demos/bootstrap_compiler.shimu --allow \"\" --compile-only (sh == c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" "$DIR/examples/demos/bootstrap_compiler.shimu" --compile-only)" \
  "$(env -i PATH="" "$C1" --allow "" "$DIR/examples/demos/bootstrap_compiler.shimu" --compile-only)"
# BUG-246..269 core regression bundle (global arrays, (*pp)->x, (*fp)(), struct-by-val, u8/u16/u32 promotions, bitwise ULL, >>=, ++/=, sizeof, %lld, switch u32, local int a[]={...}, malloc overflow)
C70_ALL='
  (let ((src "struct S { int x; int a[3]; };
struct P { int a; int b; };
int g1[4]={-1,-2}; int g2[2]={10,20}; int g3[]={1,2,3,4,5};
char *ga[1]={\"ok\",\"x\"};
enum { E1 = 1 };
int add1(int x){ return x+1; }
char *hi(void){ return \"hi\"; }
int sum_p(struct P p){ int r=p.a+p.b; p.a=99; return r; }
int main(){
  struct S s; s.x=1; struct S *sp=&s; struct S **pp=&sp; (*pp)->x=77;
  int (*lp)(int)=add1; char *(*fp)(void)=hi;
  struct P p; p.a=13; p.b=29; struct P pa[2]={p};
  unsigned char uc=5, a=1, b=2, uc2=255; int neg=-1;
  unsigned int u=0xFFFFFFFFu, one=1;
  long sx=-8; unsigned int sh=1; sx >>= sh;
  int sw=0; switch(u){ case -1: sw=1; break; }
  int la[]={10,20,30}; long long ll=42;
  void *mp=malloc(9223372036854775800L);
  printf(\"%d %d %lu | %d %d %c | %d %d %d | %d %d %d %d | %d %ld %d %lu %lld %ld %s\\n\",
    g1[3], g2[1], sizeof(g3), s.x, (*lp)(5), fp()[0],
    sum_p(p), p.a, pa[1].a,
    uc<neg, (a-b)<0, (u+1)==0, (neg==u)&&((-one)==u)&&(1U>-1)==0,
    ++uc2, sx, sw, sizeof(s.a)+sizeof(\"abc\")+sizeof(E1)+sizeof(la), ll, (long)mp, ga[0]);
  return 0;
}"))
    (get (cc/exec src) "out"))
'
assert_eq "BUG-248..269 Stage-0 C0 semantics & parity (sh == c)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -p "$C70_ALL")" \
  "$("$C1" --deny c-compiler -p "$C70_ALL")"
assert_eq "BUG-248..269 Stage-0 C0 expected output" \
  "$("$C1" --deny c-compiler -p "$C70_ALL")" \
  '"0 20 20 | 77 6 h | 42 13 0 | 0 1 1 1 | 0 -4 1 32 42 0 ok\n"'
C70_ERRS='(list
  (try (cc/compile "enum { A = (-9223372036854775807 - 1) / -1 }; int main(){return 0;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){ int a=1,b=2; a+b=5; return 0; }" (map "preamble" false)) (catch e e))
  (try (cc/compile "int g=1; int g=2; int main(){return g;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 0;}" (map "preamble" false "defines" (map "123" "1"))) (catch e e))
  (try (cc/compile "int main(){return (int)sizeof(nope);}" (map "preamble" false)) (catch e e))
  (try (cc/exec "int main(){while(1){} return 0;}" (map "preamble" false "timeout_ms" 120)) (catch e (str/starts-with? e "cc/exec: timed out"))))'
assert_eq "BUG-249/253/265/266/268/269 error parity (sh == c)" \
  "$("$SHIMU" --pure-sh -p "$C70_ERRS")" \
  "$("$C1" -p "$C70_ERRS")"
assert_eq "BUG-246 CCG env RCE blocked under --allow \"\"" \
  "$(CCG='a[$(echo PWNED >&2)]' "$SHIMU" --pure-sh --allow "" -p '(len (cc/compile "int main(){return 0;}" (map "preamble" false)))' 2>&1)" \
  "$("$C1" --allow "" -p '(len (cc/compile "int main(){return 0;}" (map "preamble" false)))')"
mkdir -p "$TMP/c70_jail"
assert_contains "BUG-251 cc/exec --fs-root blocks cwd escape (sh)" \
  "$("$SHIMU" --pure-sh --fs-root "$TMP/c70_jail" -e '(cc/exec "int main(){return 0;}" (map "preamble" false "cwd" "/tmp"))' 2>&1 || true)" \
  "fs-root"
assert_contains "BUG-251 cc/exec --fs-root blocks cwd escape (c)" \
  "$("$C1" --fs-root "$TMP/c70_jail" -e '(cc/exec "int main(){return 0;}" (map "preamble" false "cwd" "/tmp"))' 2>&1 || true)" \
  "fs-root"
# An option that would have no effect is an error, and the text is the same in both runtimes.
# A misspelled key such as "C99" selected a different compiler before.
CC_OPT_ERRS='(let ((src "int main(){return 0;}"))
  (list
    (try (cc/compile src (map "target" "wasm32" "C99" true)) (catch e e))
    (try (cc/compile src (map "args" (list "x"))) (catch e e))
    (try (cc/compile src (map "c99" true)) (catch e e))
    (try (cc/compile src (map "target" "wasm32" "long64" true)) (catch e e))
    (try (cc/compile src (map "c99" 1)) (catch e e))
    (try (cc/exec src (map "timeout" 5)) (catch e e))
    (try (cc/exec src (map "c99" true)) (catch e e))
    (try (cc/exec src (map "long64" true)) (catch e e))
    (try (cc/build (map "stage0" true "src" "none.c" "c99" true)) (catch e e))
    (try (cc/build (map "stage0" true "src" "none.c" "long64" true)) (catch e e))
    (try (cc/build (map "stage0" true "src" "none.c" "reactor" true)) (catch e e))))'
CC_OPT_ERRS_C=$("$C1" -p "$CC_OPT_ERRS")
assert_eq "cc/compile, cc/exec & cc/build option error parity (sh == c)" \
  "$("$SHIMU" --pure-sh -p "$CC_OPT_ERRS")" "$CC_OPT_ERRS_C"
assert_contains "cc/compile rejects an unknown option key" \
  "$CC_OPT_ERRS_C" "cc/compile: unknown option 'C99'"
assert_contains "cc/exec rejects an unknown option key" \
  "$CC_OPT_ERRS_C" "cc/exec: unknown option 'timeout'"
assert_contains "cc/build stage0:true rejects a Stage-2 option" \
  "$CC_OPT_ERRS_C" "cc/build (stage0): option 'reactor' needs Stage-2, but stage0 is true"

# Cycle 71 (Release 071 — BUG-270..276 convergence hardening)
C71_LIVE='
  (let ((src "#ifdef NEVER
don'\''t fail!
#endif
/* comment with '\'' inside */
typedef int (*fn_t)(int); typedef char (*cfn_t)(int);
struct S { long a; long b; }; struct Box { fn_t fns[2]; };
struct S gs[2] = { 1 };
enum { BIG = 9223372036854775807L };
int add1(int x){ return x+1; } int mul2(int x){ return x*2; }
fn_t get_fn(void){ return add1; }
int call_arr(fn_t fns[], int i, int v){ return fns[i](v); }
int main(){
  long ta = (1 ? -1 : 1u); int tc = ((1 ? -1 : 1u) > 0L);
  fn_t arr[2] = {add1, mul2}; cfn_t carr[2];
  struct Box bx; bx.fns[0]=add1; bx.fns[1]=mul2;
  fn_t f=add1; fn_t *pf=&f; void *vp=(void *)add1;
  printf(\"%ld %d|%ld %ld|%ld|%d %d %d %d %ld %lu|%d %d %lu\\n\",
    ta, tc, gs[0].a, gs[0].b, (long)BIG,
    arr[0](5), bx.fns[1](6), call_arr(arr,1,7), (*pf)(8),
    (long)((char *)&carr[1]-(char *)&carr[0]), sizeof(arr[0]),
    get_fn()(5), ((int(*)(int))vp)(9), sizeof(int(*)(int)));
  return 0;
}"))
    (get (cc/exec src) "out"))
'
assert_eq "BUG-270..275 Stage-0 C0 convergence parity (sh == c)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -p "$C71_LIVE")" \
  "$("$C1" --deny c-compiler -p "$C71_LIVE")"
assert_eq "BUG-270..275 Stage-0 C0 expected output" \
  "$("$C1" --deny c-compiler -p "$C71_LIVE")" \
  '"4294967295 1|1 0|9223372036854775807|6 12 14 9 8 8|6 10 8\n"'
C71_ERRS='(list
  (try (cc/compile "int g1[1048576]={1}; int main(){return 0;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "#define 123 4\nint main(){return 0;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "#ifdef __linux__ extra\n#endif\nint main(){return 0;}" (map "preamble" false)) (catch e e)))'
assert_eq "BUG-271/276 .data 4MiB cap & pp directive error parity (sh == c)" \
  "$("$SHIMU" --pure-sh --allow "" -p "$C71_ERRS")" \
  "$("$C1" --allow "" -p "$C71_ERRS")"

# Cycle 72 (Release 072 — BUG-277..281 Stage-0 C0 convergence polish)
C72_LIVE='
  (let ((src "typedef int (*fn_t)(int);
int add1(int x){return x+1;}
fn_t get_fn(void){return add1;}
fn_t *get_fn_ptr(fn_t *p){return p;}
enum { E1 = 1, BIG = 9223372036854775807L, WRAP };
int\rmain(){
  fn_t f=add1; (*get_fn_ptr)(&f); fn_t (*gf)(void)=get_fn;
  char a[1048576] = \"hi\"; int b[1048576] = {1}; char *cr = \"a\rb\";
  printf(\"%d %d %lu %d|%d %d %d|%ld %ld %d %d %lu %lu\\n\",
    (*(&get_fn_ptr)(&f))(5), (&get_fn)()(5), sizeof((&get_fn)()), gf()(9),
    (a[0]==104 && a[2]==0 && a[1048575]==0), (b[0]==1 && b[1048575]==0), (int)cr[1],
    (long)(BIG+0), (long)(BIG/2), BIG==0xFFFFFFFFu, WRAP==0u, sizeof(BIG), sizeof(E1));
  return 0;
}"))
    (get (cc/exec src) "out"))
'
assert_eq "BUG-277..280 Stage-0 C0 parity (sh == c)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -p "$C72_LIVE")" \
  "$("$C1" --deny c-compiler -p "$C72_LIVE")"
assert_eq "BUG-277..280 Stage-0 C0 expected output" \
  "$("$C1" --deny c-compiler -p "$C72_LIVE")" \
  '"6 6 8 10|1 1 13|9223372036854775807 4611686018427387903 0 0 8 4\n"'
C72_ERRS='(list
  (try (cc/compile "struct S{long a[524288];}; struct S g[]={1}; int main(){return 0;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "struct S{long a[262144];}; struct S g[]={1,2,3}; int main(){return 0;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 018;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 0b12;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 123a;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 0u8;}" (map "preamble" false)) (catch e e))
  (try (cc/compile "int main(){return 0x1g;}" (map "preamble" false)) (catch e e)))'
assert_eq "BUG-278/281 unsized global 4MiB cap & numeric lexer parity (sh == c)" \
  "$("$SHIMU" --pure-sh --allow "" -p "$C72_ERRS")" \
  "$("$C1" --allow "" -p "$C72_ERRS")"

# Cycle 73 (Release 073 — BUG-282..295 stress-test hardening & LANGUAGE.md)
mkdir -p "$TMP/c73_fs/noperm" "$TMP/c73_fs/rm_sh" "$TMP/c73_fs/rm_c"
printf 'old' > "$TMP/c73_fs/f600_sh"; chmod 0600 "$TMP/c73_fs/f600_sh"
printf 'old' > "$TMP/c73_fs/f755_sh"; chmod 0755 "$TMP/c73_fs/f755_sh"
printf 'old' > "$TMP/c73_fs/f600_c";  chmod 0600 "$TMP/c73_fs/f600_c"
printf 'old' > "$TMP/c73_fs/f755_c";  chmod 0755 "$TMP/c73_fs/f755_c"
chmod 0000 "$TMP/c73_fs/noperm" "$TMP/c73_fs/rm_sh" "$TMP/c73_fs/rm_c"
C73_FS_SH="(do (fs/write-atomic \"$TMP/c73_fs/f600_sh\" \"a\") (fs/write-atomic \"$TMP/c73_fs/f755_sh\" \"b\") (fs/write-atomic \"$TMP/c73_fs/new_sh\" \"c\") (fs/mkdir \"$TMP/c73_fs/mk_sh\") (list (get (fs/stat \"$TMP/c73_fs/f600_sh\") \"mode\") (get (fs/stat \"$TMP/c73_fs/f755_sh\") \"mode\") (get (fs/stat \"$TMP/c73_fs/new_sh\") \"mode\") (get (fs/stat \"$TMP/c73_fs/mk_sh\") \"mode\") (keys (fs/stat \"$TMP/c73_fs/f600_sh\")) (try (fs/list \"$TMP/c73_fs/noperm\") (catch e (str/contains? e \"permission denied\"))) (fs/rm \"$TMP/c73_fs/missing\") (fs/rm \"$TMP/c73_fs/rm_sh\") (fs/exists? \"$TMP/c73_fs/rm_sh\")))"
C73_FS_C="(do (fs/write-atomic \"$TMP/c73_fs/f600_c\" \"a\") (fs/write-atomic \"$TMP/c73_fs/f755_c\" \"b\") (fs/write-atomic \"$TMP/c73_fs/new_c\" \"c\") (fs/mkdir \"$TMP/c73_fs/mk_c\") (list (get (fs/stat \"$TMP/c73_fs/f600_c\") \"mode\") (get (fs/stat \"$TMP/c73_fs/f755_c\") \"mode\") (get (fs/stat \"$TMP/c73_fs/new_c\") \"mode\") (get (fs/stat \"$TMP/c73_fs/mk_c\") \"mode\") (keys (fs/stat \"$TMP/c73_fs/f600_c\")) (try (fs/list \"$TMP/c73_fs/noperm\") (catch e (str/contains? e \"permission denied\"))) (fs/rm \"$TMP/c73_fs/missing\") (fs/rm \"$TMP/c73_fs/rm_c\") (fs/exists? \"$TMP/c73_fs/rm_c\")))"
c73_fs_sh=$( (umask 0022; "$SHIMU" --pure-sh -p "$C73_FS_SH") )
c73_fs_c=$(  (umask 0022; "$C1" -p "$C73_FS_C") )
chmod 0700 "$TMP/c73_fs/noperm" 2>/dev/null || true
assert_eq "BUG-282/283 fs/write-atomic, stat key order, list EACCES, mkdir umask, rm parity (sh == c)" "$c73_fs_sh" "$c73_fs_c"
assert_contains "BUG-282/283 expected modes & flags" "$c73_fs_c" '(384 493 420 493 ('

C73_CORE='
  (let ((mx 9223372036854775807)
        (tbl (table/format (list "Name" "Val") (list (list (ansi/style "ok" (list "bold" "green")) "a\\|b") (list "longname" "1"))))
        (svg (svg/render (list "svg:g" (map "xlink:href" "a\nb\tc\rd") "hi\rthere")))
        (xs  (list (list 2 "a") (list 1 "b") (list 2 "c") (list 1 "d"))))
    (list
      (get (toml/parse "d = 2024-02-29\n") "d")
      (try (toml/parse "d = 2023-02-29\n") (catch e true))
      (try (toml/parse "[a.b]\nx = 1\n[a]\nb.y = 2\n") (catch e true))
      (try (xml/parse (str "<a>" (str/from-bytes (list 1)) "</a>")) (catch e true))
      (try (xml/parse "<?1bad?><a/>") (catch e true))
      (nth (xml/parse "<!DOCTYPE root [ <!-- c --> <?pi x?> ]><root/>") 0)
      (xml/parse svg)
      (try (math/stats (list mx mx)) (catch e (str/contains? e "overflow")))
      (csv/encode (list (list "")))
      (csv/parse (csv/encode (list (list ""))))
      (list/map ansi/width (str/split tbl "\n"))
      (str/contains? tbl "a\\\\\\|b")
      (try ((fn (a b & rest) a) 1) (catch e (str/contains? e "at least 2")))
      (list/sort-by first xs)
      (list/sort-with (fn (a b) (- (first a) (first b))) xs)))
'
assert_eq "BUG-285/286/291/293 TOML, XML/SVG, stats, csv, table, arity, stable sort (sh == c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow "" -p "$C73_CORE")" \
  "$("$C1" --allow "" -p "$C73_CORE")"

C73_RE='
  (let ((big (str (str/repeat "x" 131072) "NEEDLE42")))
    (list (re/match? "NEEDLE[0-9]+" big) (re/find-all "NEEDLE[0-9]+" big)
          (str/len (re/replace "NEEDLE[0-9]+" "OK" big))
          (re/match? "\\d" "5") (re/match? "\\d" "d")
          (try (re/match? "a{3" "aaa") (catch e "ERR"))))
'
assert_eq "BUG-289 re/* 131KiB subject, \\d & a{3 parity (sh == c)" \
  "$("$SHIMU" --pure-sh -p "$C73_RE")" \
  "$("$C1" -p "$C73_RE")"

EMPTY_EXPR='(list (list/map empty? (list (list) (list nil) (map) (map "a" nil) "" "0")) (list/map identity (list 1 nil "x" (list 2))) (list/map (fn (x) (try (empty? x) (catch e e))) (list nil 0 false)) (try (empty?) (catch e e)) (try (identity 1 2) (catch e e)) (let ((empty? (fn (x) "own"))) (empty? 1)))'
EMPTY_WANT='((true false true false true false) (1 nil "x" (2)) ("empty?: expected list, map, or str" "empty?: expected list, map, or str" "empty?: expected list, map, or str") "empty?: expected at least 1 args, got 0" "identity: expected at most 1 args, got 2" "own")'
assert_eq "empty? and identity (sh)" "$("$SHIMU" --pure-sh -p "$EMPTY_EXPR")" "$EMPTY_WANT"
assert_eq "empty? and identity (c)"  "$("$C1" -p "$EMPTY_EXPR")" "$EMPTY_WANT"
ESC_EXPR='(list (try (parse (hex/decode "225cc3a922")) (catch e e)) (try (parse (hex/decode "225c7122")) (catch e e)) (try (parse (hex/decode "225c0922")) (catch e e)))'
ESC_WANT='("parse error (line 1): unknown escape in string" "parse error (line 1): unknown escape '"'\\\\q'"' in string" "parse error (line 1): unknown escape in string")'
assert_eq "an unknown escape shows only a printable ASCII character (sh)" "$("$SHIMU" --pure-sh -p "$ESC_EXPR")" "$ESC_WANT"
assert_eq "an unknown escape shows only a printable ASCII character (c)"  "$("$C1" -p "$ESC_EXPR")" "$ESC_WANT"

C73_CC='
  (list
    (get (cc/exec "int main(void){ printf(\"[%5d] [%-5d] [%05d] [%5s] [%04x] [%d]\\n\", 42, 42, 42, \"hi\", 26, 7); return 0; }") "out")
    (try (cc/compile "int f(int a, int b){ return a+b; } int main(void){ return f(1); }" (map "preamble" false)) (catch e e))
    (try (cc/compile "int main(void){ static int x = 1; return x; }" (map "preamble" false)) (catch e e))
    (try (cc/compile "int main(void){ int x = 1; int x = 2; return x; }" (map "preamble" false)) (catch e e))
    (try (cc/compile "int main(void){\n  int a = @;\n  return a;\n}") (catch e e)))
'
assert_eq "BUG-284 Stage-0 C0 printf width, arity, static, redef & line numbers (sh == c)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -p "$C73_CC")" \
  "$("$C1" --deny c-compiler -p "$C73_CC")"

"$SHIMU" --pure-sh -e "(fs/with-lock \"$TMP/c73_lk_sh\" (fn () (sys/exit 0)))"
"$C1" -e "(fs/with-lock \"$TMP/c73_lk_c\" (fn () (sys/exit 0)))"
assert_eq "BUG-291e fs/with-lock cleanup on sys/exit (sh & c)" \
  "$([ ! -e "$TMP/c73_lk_sh" ] && [ ! -e "$TMP/c73_lk_c" ] && printf ok || printf leaked)" "ok"

mkdir -p "$TMP/c73_psup"
TMPDIR="$TMP/c73_psup" "$SHIMU" --pure-sh -e '(let ((h (proc/spawn (list "echo" "hi")))) (proc/read-line h) (proc/wait h) (sys/exit 0))'
assert_eq "BUG-295 pure-sh proc/spawn supervisor leaves zero TMPDIR residue" \
  "$(ls -A "$TMP/c73_psup" | wc -l | tr -d ' ')" "0"

assert_eq "docs/LANGUAGE.md --allow core --md parity (sh == c)" \
  "$(env -i PATH="" /bin/sh "$SHIMU" --pure-sh --allow core --md "$DIR/docs/LANGUAGE.md" | sed 's/( sh )/( X )/')" \
  "$("$C1" --allow core --md "$DIR/docs/LANGUAGE.md" | sed 's/( c )/( X )/')"

printf '=== Polymorphic Carrier (shimu.cmd = sh + Windows cmd + HTML5/JS) ===\n'
assert_eq "shimu.cmd direct exec works" "$("$DIR/shimu.cmd" --pure-sh -p '(+ 20 22)')" "42"
assert_eq "shimu.cmd --verify passes" "$("$DIR/shimu.cmd" --json --verify | "$C1" -p '(get (json/parse (io/read-stdin)) "ok")')" "true"
assert_eq "shimu.cmd header has CRLF Windows batch lines" "$(head -n 1 "$DIR/shimu.cmd" | od -An -tx1 | tr -d ' \n')" "3a20270d0a"
assert_eq "shimu.cmd has zero --> before HTML transition" \
  "$(awk '/^SHIMU_WIN_PS1_END$/{exit} /-->/{c++} END{print c+0}' "$DIR/shimu.cmd")" "0"
if command -v node >/dev/null 2>&1; then
  POLY_JS_GOT=$(node -e '
    const fs = require("fs");
    const raw = fs.readFileSync(process.argv[1], "utf8");
    const mark = raw.indexOf(" * shimu Pure-JS Runtime");
    const idx = mark >= 0 ? raw.lastIndexOf("/*", mark) : -1;
    const sub = idx >= 0 ? raw.slice(idx) : "";
    const end = sub.indexOf("})(typeof globalThis");
    const endSemi = end >= 0 ? sub.indexOf(";", end) : -1;
    if (idx < 0 || endSemi < 0) throw new Error("embedded JS engine not found in shimu.cmd");
    const D = new Function("module", "exports", sub.slice(0, endSemi + 1) + "\nreturn globalThis.Shimu;")({}, {});
    const vm = D.createVM({ allow: ["fs-read"], vfs: new Map([["a.txt", D.strToBytes("hi")]]) });
    const v = vm.run(`
      (let ((seed (list/repeat 32 1))
            (kp (crypto/ed25519-keypair seed))
            (msg (fs/read-bytes "a.txt"))
            (sig (crypto/ed25519-sign (get kp "seed") msg)))
        (list (hash/sha256 "hello")
              (hex/encode-bytes (get kp "public"))
              (hex/encode-bytes sig)
              (crypto/ed25519-verify? (get kp "public") msg sig)
              (try (fs/write "x" "y") (catch e e))))`);
    console.log(D.valToStr(v, true));
  ' "$DIR/shimu.cmd")
  POLY_C_WANT=$("$C1" -p '
    (let ((seed (list/repeat 32 1))
          (kp (crypto/ed25519-keypair seed))
          (msg (str/to-bytes "hi"))
          (sig (crypto/ed25519-sign (get kp "seed") msg)))
      (list (hash/sha256 "hello")
            (hex/encode-bytes (get kp "public"))
            (hex/encode-bytes sig)
            (crypto/ed25519-verify? (get kp "public") msg sig)
            "capability denied: fs-write"))')
  assert_eq "embedded JS engine in shimu.cmd matches native C (Ed25519 + SHA-256 + sandbox)" "$POLY_JS_GOT" "$POLY_C_WANT"
fi

# ---- Plane 3: Zero-GCC Self-Hosting Stage-1 C89 -> Stage-2 C99 Bootstrap + ARM64 ELF64 & Signed Mach-O -----
echo "--- Zero-GCC Stage-1 -> Stage-2 C99 Bootstrap (Bit-Exact Fixpoints) + ARM64 ELF64 / macOS Signed Mach-O ---"
if [ "$(uname -s 2>/dev/null || true)" = "Linux" ] && [ "$(uname -m 2>/dev/null || true)" = "x86_64" ]; then
  S2_BIN="$TMP/shimu-stage2-test"
  S2_META=$("$C1" --deny c-compiler --json --bootstrap "$S2_BIN")
  assert_contains "zero-GCC --bootstrap succeeds under --deny c-compiler (stage2-c99)" "$S2_META" '"runtime":"stage2-c99"'
  assert_contains "zero-GCC --bootstrap proves bit-exact Stage-1 fixpoint" "$S2_META" '"s1_fixpoint":true'
  assert_contains "zero-GCC --bootstrap proves bit-exact Stage-2 fixpoint" "$S2_META" '"s2_fixpoint":true'
  assert_contains "zero-GCC --bootstrap marks fixpoint:true" "$S2_META" '"fixpoint":true'
  assert_contains "zero-GCC --bootstrap marks verified:true" "$S2_META" '"verified":true'
  assert_contains "zero-GCC --bootstrap passes C99 smoke test" "$S2_META" '"smoke_out":"sum=55 sorted=3,19,100 bf=5,21,-3 d=19.0 bs=78563412 match=1"'
  assert_eq "zero-GCC --bootstrap installs companion Stage-2 + Stage-1 sysroot" \
    "$([ -f "${S2_BIN}.sysroot/s1_libc.c" ] && [ -f "${S2_BIN}.sysroot/include/stdio.h" ] && [ -x "${S2_BIN}.sysroot/stage1" ] && echo ok)" "ok"
  S2_DIAG=$("$C1" --deny c-compiler --bootstrap "$TMP/shimu-stage2-diag")
  assert_contains "zero-GCC --bootstrap stdout prints triple-stage fixpoint proof" "$S2_DIAG" "BIT-EXACT SELF-HOSTING FIXPOINT"
  cat > "$TMP/s1_real_c89.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define MUL(a,b) ((a)*(b))
typedef struct { int x; double y; } Pt;
int main(void) {
  Pt p; p.x = MUL(6, 7); p.y = sqrt(16.0);
  printf("stage1=%d,%.1f\n", p.x, p.y);
  return 0;
}
EOF
  "$C1" --deny c-compiler --cc --stage1 --cache-dir "$TMP/s1_cc_cache" "$TMP/s1_real_c89.c" -o "$TMP/s1_real_c89"
  assert_eq "shimu --deny c-compiler --cc --stage1 compiles & runs real C89" "$("$TMP/s1_real_c89")" "stage1=42,4.0"
  cat > "$TMP/s2_real_c99.c" <<'EOF'
#include <stdio.h>
typedef struct { int x; double y; } Pt2;
int main(void) {
  int sum = 0;
  for (int i = 1; i <= 6; i++) sum += i;
  Pt2 *p = &(Pt2){ .x = sum * 2, .y = 3.5 };
  printf("stage2=%d,%.1f\n", p->x, p->y);
  return 0;
}
EOF
  "$C1" --deny c-compiler --cc --stage2 --cache-dir "$TMP/s1_cc_cache" "$TMP/s2_real_c99.c" -o "$TMP/s2_real_c99"
  assert_eq "shimu --deny c-compiler --cc --stage2 compiles & runs real C99" "$("$TMP/s2_real_c99")" "stage2=42,3.5"

  # A target that is not the host goes to the embedded Stage-2. A host compiler ignores the target
  # and writes a program for the host. The fake compilers here record each call.
  mkdir -p "$TMP/fake_cc" "$TMP/route_inc"
  for fcc in cc c99 gcc clang tcc zig ftlc; do
    printf '#!/bin/sh\necho "%s" >> "%s"\nexit 1\n' "$fcc" "$TMP/fake_cc/calls" > "$TMP/fake_cc/$fcc"
    chmod +x "$TMP/fake_cc/$fcc"
  done
  printf '#define VAL 42\n' > "$TMP/route_inc/val.h"
  printf '#include "val.h"\nint main(void) { return VAL - 42; }\n' > "$TMP/cc_route.c"
  for rt in wasm32 wasm32-wasi linux-arm64; do
    rt_err=$(PATH="$TMP/fake_cc:$PATH" "$C1" --cc --target "$rt" -I "$TMP/route_inc" --cache-dir "$TMP/s1_cc_cache" \
      "$TMP/cc_route.c" -o "$TMP/cc_route.$rt" 2>&1) || true
    assert_eq "shimu --cc --target $rt -I writes an output file" \
      "$([ -s "$TMP/cc_route.$rt" ] && echo ok || echo "$rt_err")" "ok"
  done
  assert_eq "shimu --cc --target wasm32 -I writes a WebAssembly module" \
    "$(od -An -tx1 -N4 "$TMP/cc_route.wasm32" 2>/dev/null | tr -d ' \n')" "0061736d"
  assert_eq "shimu --cc starts no host compiler for a cross target" \
    "$(cat "$TMP/fake_cc/calls" 2>/dev/null || true)" ""
fi

if command -v python3 >/dev/null 2>&1; then
  ARM64_CHK=$(python3 - "$SHIMU" "$C1" "$DIR/shimu.cmd" <<'PY'
import sys, subprocess, json, struct, hashlib
shimu, c1, cmdp = sys.argv[1], sys.argv[2], sys.argv[3]

# 1. Verify byte-for-byte sh==C parity on linux-arm64 and macos-arm64 (under PATH="" --allow "")
for tgt in ('linux-arm64', 'macos-arm64'):
    expr = '(cc/compile "int main(){return 42;}" (map "target" "' + tgt + '" "preamble" false))'
    cb = bytes(json.loads(subprocess.check_output([c1, '--allow', '', '--json', '-e', expr]).decode())['value'])
    sb = bytes(json.loads(subprocess.check_output(['env', '-i', 'PATH=', '/bin/sh', cmdp, '--pure-sh', '--allow', '', '--json', '-e', expr]).decode())['value'])
    assert cb == sb, f"sh!=c for {tgt}"

# 2. Verify macos-arm64 Mach-O + SHA-256 LC_CODE_SIGNATURE (preamble + recursion + puts)
src = 'int fib(int n){ if(n<=1) return n; return fib(n-1)+fib(n-2); } int main(){ puts("hi"); return fib(6); }'
expr = '(cc/compile ' + json.dumps(src) + ' (map "target" "macos-arm64"))'
mo = bytes(json.loads(subprocess.check_output([c1, '--allow', '', '--json', '-e', expr]).decode())['value'])
magic, cputype, _, ftype, ncmds, sizeofcmds, flags, _ = struct.unpack_from('<8I', mo, 0)
assert magic == 0xFEEDFACF and cputype == 0x0100000C and ftype == 2 and ncmds == 9 and (flags & 0x200000)
off = 32; cs_off = cs_sz = None
for _ in range(ncmds):
    cmd, csz = struct.unpack_from('<2I', mo, off)
    if cmd == 0x1D: cs_off, cs_sz = struct.unpack_from('<2I', mo, off + 8)
    off += csz
assert cs_off is not None and cs_off + cs_sz == len(mo)
sbm, sbl, sbc, _, sbo = struct.unpack_from('>5I', mo, cs_off)
assert sbm == 0xFADE0CC0 and sbl == cs_sz and sbc == 1
cdp = cs_off + sbo
cdm, _, ver, cf, hoff, ioff, _, ncode, clim = struct.unpack_from('>9I', mo, cdp)
assert cdm == 0xFADE0C02 and ver == 0x20400 and cf == 0x20002 and clim == cs_off
for s in range(ncode):
    p0 = s * 4096; p1 = min(clim, p0 + 4096)
    assert hashlib.sha256(mo[p0:p1]).digest() == mo[cdp+hoff+s*32:cdp+hoff+(s+1)*32]
print("ARM64_MACHO_OK")
PY
  )
  assert_eq "ARM64 ELF64 & macOS signed Mach-O (SHA-256 CodeDirectory + PATH=\"\" sh==c parity)" "$ARM64_CHK" "ARM64_MACHO_OK"
fi

# ---- Homogeneous Zero-GCC C Compiler CLI (shimu --cc & shimu-cc shim) ------
echo "--- Homogeneous Zero-GCC C Compiler CLI (shimu --cc / shimu-cc) ---"
CC_SRC="$TMP/cc_cli_test.c"
cat > "$CC_SRC" <<'EOF'
int main(void) {
  printf("cc=%d\n", VAL);
  return 0;
}
EOF
CC_INST="$TMP/cc_inst"
"$SHIMU" --pure-sh --install "$CC_INST" >/dev/null
assert_eq "--install creates executable shimu-cc shim" "$([ -x "$CC_INST/shimu-cc" ] && echo ok)" "ok"
if [ "$(uname -s 2>/dev/null || true)" = "Linux" ] && [ "$(uname -m 2>/dev/null || true)" = "x86_64" ]; then
  "$C1" --deny c-compiler --cc -DVAL=42 -O2 -Wall "$CC_SRC" -o "$TMP/cc_out_c"
  "$SHIMU" --pure-sh --deny c-compiler --cc -DVAL=42 -O2 -Wall "$CC_SRC" -o "$TMP/cc_out_sh"
  assert_eq "shimu --cc -o produces bit-exact native binary (sh == c)" "$(cmp -s "$TMP/cc_out_c" "$TMP/cc_out_sh" && echo eq)" "eq"
  assert_eq "shimu --cc compiled binary runs natively with -DVAL=42" "$("$TMP/cc_out_c")" "cc=42"
  assert_eq "installed shimu-cc --run executes directly (zero host gcc)" \
    "$(HOME="$TMP/cc_inst_home" "$CC_INST/shimu-cc" --run -DVAL=77 "$CC_SRC")" "cc=77"
fi
"$C1" --cc --target macos-arm64 --no-preamble - -o "$TMP/cc_mac_out" <<'EOF'
int main(void) { return 42; }
EOF
assert_eq "shimu --cc --target macos-arm64 emits Mach-O magic" \
  "$(od -An -tx1 -N4 "$TMP/cc_mac_out" | tr -d ' \n')" "cffaedfe"

WIN_SRC="$TMP/cc_win_test.c"
cat > "$WIN_SRC" <<'EOF'
int g = 40;
int fib(int n) { return n <= 1 ? n : fib(n - 1) + fib(n - 2); }
int main(void) {
  char *buf = (char *)malloc(64);
  if (!buf) return 99;
#ifdef _WIN32
  int win = 1;
#else
  int win = 0;
#endif
  strcpy(buf, "HELLO FROM WINDOWS PE32+");
  printf("%s fib(10)=%d g=%d win=%d\n", buf, fib(10), g + 2, win);
  return 42;
}
EOF
"$C1" --cc --target windows-x86_64 "$WIN_SRC" -o "$TMP/cc_win_c.exe"
"$SHIMU" --pure-sh --cc --target windows-x86_64 "$WIN_SRC" -o "$TMP/cc_win_sh.exe"
assert_eq "shimu --cc --target windows-x86_64 bit-exact PE32+ (sh == c)" \
  "$(cmp -s "$TMP/cc_win_c.exe" "$TMP/cc_win_sh.exe" && echo eq)" "eq"
assert_eq "windows-x86_64 bare PE32+ under PATH=\"\" --allow \"\" (sh == c)" \
  "$(env -i PATH="" /bin/sh "$DIR/shimu.cmd" --pure-sh --allow "" -p '(len (cc/compile "int main(){return 7;}" (map "target" "windows-x86_64" "preamble" false)))')" \
  "$("$C1" --allow "" -p '(len (cc/compile "int main(){return 7;}" (map "target" "windows-x86_64" "preamble" false)))')"
if command -v python3 >/dev/null 2>&1; then
  PE_CHK=$(python3 - "$TMP/cc_win_c.exe" <<'PY'
import struct, sys
b = open(sys.argv[1], "rb").read()
assert b[:2] == b"MZ"
pe = struct.unpack_from("<I", b, 60)[0]
assert pe == 64 and b[pe:pe+4] == b"PE\0\0"
mach, nsec, _, _, _, optsz, chars = struct.unpack_from("<HHIIIHH", b, pe+4)
assert mach == 0x8664 and nsec == 3 and optsz == 240 and chars == 0x0023
opt = pe + 24
assert struct.unpack_from("<H", b, opt)[0] == 0x020B
entry, _ = struct.unpack_from("<II", b, opt+16)
imgbase = struct.unpack_from("<Q", b, opt+24)[0]
subsys, dllch = struct.unpack_from("<HH", b, opt+68)
assert entry == 0x1000 and imgbase == 0x140000000 and subsys == 3 and dllch == 0x0100
dd_imp = struct.unpack_from("<II", b, opt+112+8)
dd_iat = struct.unpack_from("<II", b, opt+112+12*8)
secs = []
for i in range(nsec):
    nm, vsz, rva, rsz, ptr, _, _, _, _, sch = struct.unpack_from("<8sIIIIIIHHI", b, opt+optsz+i*40)
    secs.append((nm.rstrip(b"\0").decode(), vsz, rva, rsz, ptr, sch))
assert [s[0] for s in secs] == [".text", ".rdata", ".data"]
assert secs[0][5] == 0x60000020 and secs[1][5] == 0x40000040 and secs[2][5] == 0xC0000040
def rva2off(r):
    for _, vsz, sr, rsz, ptr, _ in secs:
        if sr <= r < sr + max(vsz, rsz): return ptr + (r - sr)
    raise AssertionError(hex(r))
ilt, _, _, dnm, iat = struct.unpack_from("<IIIII", b, rva2off(dd_imp[0]))
assert iat == dd_iat[0]
doff = rva2off(dnm)
assert b[doff:b.index(0, doff)] == b"KERNEL32.dll"
names = []
for i in range(10):
    v = struct.unpack_from("<Q", b, rva2off(ilt) + i*8)[0]
    assert v == struct.unpack_from("<Q", b, rva2off(iat) + i*8)[0]
    if v == 0: break
    ho = rva2off(v)
    names.append(b[ho+2:b.index(0, ho+2)].decode())
assert names == ["ExitProcess","GetStdHandle","WriteFile","ReadFile","CreateFileA","CloseHandle","VirtualAlloc","VirtualFree","GetCommandLineA"]
print("WIN64_PE32_OK")
PY
  )
  assert_eq "windows-x86_64 PE32+ headers, W^X sections & KERNEL32.dll IAT valid" "$PE_CHK" "WIN64_PE32_OK"
fi

WASM_SRC="$TMP/cc_wasm_test.c"
cat > "$WASM_SRC" <<'EOF'
struct Pair { int a; int b; };
int g = 40;
int add_fn(int x, int y) { return x + y; }
int fib(int n) { return n <= 1 ? n : fib(n - 1) + fib(n - 2); }
int main(void) {
  char *buf = (char *)malloc(64);
  if (!buf) return 99;
  int (*fp)(int, int) = add_fn;
  struct Pair p; p.a = 10; p.b = 32;
#ifdef __wasm32__
  int is_w = 1;
#else
  int is_w = 0;
#endif
  strcpy(buf, "WASM32_OK");
  printf("%s fib=%d g=%d fp=%d p=%d w=%d\n", buf, fib(10), g + 2, fp(20, 22), p.a + p.b, is_w);
  return 42;
}
EOF
"$C1" --cc --target wasm32 "$WASM_SRC" -o "$TMP/cc_wasm_c.wasm"
"$SHIMU" --pure-sh --cc --target wasm32 "$WASM_SRC" -o "$TMP/cc_wasm_sh.wasm"
assert_eq "shimu --cc --target wasm32 emits WebAssembly magic" \
  "$(od -An -tx1 -N8 "$TMP/cc_wasm_c.wasm" | tr -d ' \n')" "0061736d01000000"
assert_eq "shimu --cc --target wasm32 bit-exact .wasm (sh == c)" \
  "$(cmp -s "$TMP/cc_wasm_c.wasm" "$TMP/cc_wasm_sh.wasm" && echo eq)" "eq"
assert_eq "wasm32 bare .wasm under PATH=\"\" --allow \"\" (sh == c)" \
  "$(env -i PATH="" /bin/sh "$DIR/shimu.cmd" --pure-sh --allow "" -p '(len (cc/compile "int main(){return 7;}" (map "target" "wasm32" "preamble" false)))')" \
  "$("$C1" --allow "" -p '(len (cc/compile "int main(){return 7;}" (map "target" "wasm32" "preamble" false)))')"
if command -v node >/dev/null 2>&1; then
  WASM_OUT=$(node -e '
    const fs = require("fs");
    const Shimu = require(process.argv[1]);
    const vm = Shimu.createVM({ vfs: new Map([["a.wasm", new Uint8Array(fs.readFileSync(process.argv[2]))]]) });
    process.stdout.write(Shimu.valToJson(vm.run("(wasi/run-bytes (fs/read-bytes \"a.wasm\"))")));
  ' "$DIR/src/web/01_engine.js" "$TMP/cc_wasm_c.wasm")
  assert_eq "wasm32 live-executes via Browser Studio JS WASI engine" \
    "$WASM_OUT" '{"code":42,"out":"WASM32_OK fib=55 g=42 fp=42 p=42 w=1\n","err":""}'
  WASM_EXP=$(node -e '
    const fs = require("fs");
    const m = new WebAssembly.Module(fs.readFileSync(process.argv[1]));
    const inst = new WebAssembly.Instance(m, { wasi_snapshot_preview1: {
      fd_write: () => 0, fd_read: () => 0, proc_exit: () => {}
    }});
    process.stdout.write(inst.exports.fib(10) + "," + inst.exports.add_fn(20, 22));
  ' "$TMP/cc_wasm_c.wasm")
  assert_eq "wasm32 exports C functions directly callable from JS" \
    "$WASM_EXP" "55,42"
  WEB_W12=$(node -e '
    const Shimu = require(process.argv[1]);
    const vfs = new Map([
      ["/app/mod.shimu", new TextEncoder().encode("(def x 41)\n(defn inc (n) (+ n 1))\n(def here (sys/script-dir))\n")],
      ["/app/sub/c.shimu", new TextEncoder().encode("(def m (import \"../mod.shimu\"))\n(def out (list (get m \"x\") ((get m \"inc\") 41) (get m \"here\") (sys/script-dir)))\n")],
      ["/app/bin.dat", new Uint8Array([0,1,2,3,4,5,6,7,8,9])]
    ]);
    const vm = Shimu.createVM({ vfs });
    process.stdout.write(Shimu.valToJson(vm.run("(list (get (import \"/app/sub/c.shimu\") \"out\") (fs/read-bytes \"/app/bin.dat\" 2 4) (try (!= 1 2 3) (catch _ \"arity-err\")) (get (fn/arity (fn () 1)) \"max\"))")));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "Browser Studio JS Wave 1-2 parity (import, fs/read-bytes slice, != arity, fn/arity)" \
    "$WEB_W12" '[[41,42,"/app","/app/sub"],[2,3,4,5],"arity-err",0]'
fi

# ---- base/lib/tk/, cli/, vm/ & lang/*: shimu/Tk + CLI + MS-DOS .COM VM + Preserved Languages ----
assert_contains "base/lib/tk/ shimu/Tk GUI self-test passes (1995 Motif/Tk on gfx/*)" \
  "$("$C1" "$DIR/base/lib/tk/test_tk.shimu")" "PASSED=21 FAILED=0"
assert_contains "base/lib/cli/ declarative CLI parser self-test passes" \
  "$("$C1" "$DIR/base/lib/cli/test_cli.shimu")" "87 passed, 0 failed"
assert_contains "base/lib/jsonrpc/ JSON-RPC 2.0 primitive self-test passes" \
  "$("$C1" "$DIR/base/lib/jsonrpc/test_jsonrpc.shimu")" "PASSED=24 FAILED=0"
assert_contains "base/lib/wui/ event-driven WebSocket GUI self-test passes" \
  "$("$C1" "$DIR/base/lib/wui/test_wui.shimu")" "PASSED=50 FAILED=0"
assert_contains "vm/dos self-test passes (Real-Mode 8086/186 .COM + VGA 13h + AdLib FM)" \
  "$("$C1" "$DIR/base/vm/dos/test_dos.shimu")" "PASSED=33 FAILED=0"
assert_contains "lang/tcl self-test passes (Tcl 8.5/8.6/9.0 + live shimu/Tcl/Tk + Expect)" \
  "$("$C1" "$DIR/base/lang/tcl/test_tcl.shimu")" "PASSED=62 FAILED=0"
assert_contains "lang/js self-test passes (Node.js/ES3-ES6+ CJS/ESM)" \
  "$(SHIMU_NATIVE_BIN="$C1" "$C1" "$DIR/base/lang/js/test_js.shimu")" "PASSED=41 FAILED=0"
assert_contains "lang/arexx self-test passes (Amiga ARexx 1.15 & IBM VM/CMS)" \
  "$("$C1" "$DIR/base/lang/arexx/test_arexx.shimu")" "PASSED=29 FAILED=0"
assert_contains "lang/basic self-test passes (Classic BASIC + Lunar Lander)" \
  "$("$C1" "$DIR/base/lang/basic/test_basic.shimu")" "PASSED=19 FAILED=0"
assert_contains "lang/chip8 self-test passes (1977 CHIP-8 35-opcode VM)" \
  "$("$C1" "$DIR/base/vm/chip8/test_chip8.shimu")" "PASSED=11 FAILED=0"
assert_contains "lang/dcl self-test passes (1977 DEC VAX/VMS DCL)" \
  "$("$C1" "$DIR/base/lang/dcl/test_dcl.shimu")" "PASSED=12 FAILED=0"
assert_contains "lang/hypertalk self-test passes (1987 Apple HyperCard)" \
  "$("$C1" "$DIR/base/lang/hypertalk/test_hypertalk.shimu")" "PASSED=19 FAILED=0"
assert_contains "lang/zmachine self-test passes (1979 Infocom Z-Machine v3)" \
  "$("$C1" "$DIR/base/vm/zmachine/test_zmachine.shimu")" "PASSED=8 FAILED=0"

# BUG-318: A leading day wildcard retains AND semantics with a step.
cron_days='(list (cron/match? "0 0 * * 1" 0) (cron/match? "0 0 */1 * 1" 0)
  (cron/match? "0 0 */2 * 1" 0) (cron/match? "0 0 2 * */1" 0)
  (cron/match? "0 0 */2 * 1" 345600) (cron/match? "0 0 13 * 4" 0))'
want_days='(false false false false true true)'
assert_eq "BUG-318 cron day wildcards (sh)" "$("$SHIMU" --pure-sh -p "$cron_days")" "$want_days"
assert_eq "BUG-318 cron day wildcards (c)" "$("$C1" -p "$cron_days")" "$want_days"

# BUG-319: A dotted assignment defines an implicit parent, but allows sibling keys.
toml_parent='(list
  (try (toml/parse "[a.b.c]\n[a]\nb.x=1\n[a.b]\ny=2") (catch e (str/contains? e "redefine")))
  (json/ptr (toml/parse "[a.b.c]\n[a]\n[a.b]\ny=2") "/a/b/y")
  (json/ptr (toml/parse "[a.b.c]\n[a]\nb.x=1\nb.y=3") "/a/b/y"))'
assert_eq "BUG-319 TOML implicit parent (sh)" "$("$SHIMU" --pure-sh -p "$toml_parent")" '(true 2 3)'
assert_eq "BUG-319 TOML implicit parent (c)" "$("$C1" -p "$toml_parent")" '(true 2 3)'

# BUG-320: Pointer syntax errors are independent of the input document.
ptr_miss='(list/map (fn (p)
  (try (json/ptr (map "a" (list 1)) p "default") (catch e (str/contains? e "invalid escape"))))
  (list "/missing/~2" "/a/5/~" "/a/0/b/~/x" "/missing/~01~1"))'
assert_eq "BUG-320 validate entire pointer (sh)" "$("$SHIMU" --pure-sh -p "$ptr_miss")" '(true true true "default")'
assert_eq "BUG-320 validate entire pointer (c)" "$("$C1" -p "$ptr_miss")" '(true true true "default")'

# ---- Plane 8: Scoped --spec, Did-You-Mean, Living Markdown --md --update ---
echo "--- Plane 8: Scoped --spec, Did-You-Mean, Living Markdown ---"
assert_eq "--spec --brief sh==c parity" \
  "$("$SHIMU" --pure-sh --spec --brief | sed 's/"runtime":"sh"/"runtime":"X"/; s/"caps":{[^}]*},//')" \
  "$("$C1" --spec --brief | sed 's/"runtime":"c"/"runtime":"X"/; s/"caps":{[^}]*},//')"
assert_eq "--spec hash sh==c parity" \
  "$("$SHIMU" --pure-sh --spec hash | sed 's/"runtime":"sh"/"runtime":"X"/')" \
  "$("$C1" --spec hash | sed 's/"runtime":"c"/"runtime":"X"/')"
assert_eq "--spec core sh==c parity" \
  "$("$SHIMU" --pure-sh --spec core | sed 's/"runtime":"sh"/"runtime":"X"/')" \
  "$("$C1" --spec core | sed 's/"runtime":"c"/"runtime":"X"/')"
assert_eq "--spec --search ed25519 sh==c parity" \
  "$("$SHIMU" --pure-sh --spec --search ed25519 | sed 's/"runtime":"sh"/"runtime":"X"/')" \
  "$("$C1" --spec --search ed25519 | sed 's/"runtime":"c"/"runtime":"X"/')"
assert_contains "--spec --brief is compact (< 2500 bytes)" \
  "$([ "$("$C1" --spec --brief | wc -c)" -lt 2500 ] && echo COMPACT || echo BLOATED)" "COMPACT"

for _dym_sym in "sha256" "str/splti" "fs/raed" "list/len" "xyzzy_no_match"; do
  assert_eq "did-you-mean sh==c parity ($_dym_sym)" \
    "$("$SHIMU" --pure-sh -e "$_dym_sym" 2>&1 || true)" \
    "$("$C1" -e "$_dym_sym" 2>&1 || true)"
done
assert_contains "did-you-mean suggests hash/sha256 for sha256" \
  "$("$C1" -e 'sha256' 2>&1 || true)" "(did you mean: hash/sha256?)"
assert_contains "did-you-mean suggests str/split for str/splti" \
  "$("$C1" -e 'str/splti' 2>&1 || true)" "str/split"

MD_UP_C="$TMP/living_c.md"
MD_UP_SH="$TMP/living_sh.md"
cat > "$MD_UP_C" <<'EOF'
# Living Doc

```shimu
(def base 20)
(println "sum =" (+ base 22))
```

<!-- shimu:out -->
stale output
<!-- /shimu:out -->

```shimu
(list base (+ base 1))
```
<!-- shimu:out -->
old
<!-- /shimu:out -->
EOF
cp "$MD_UP_C" "$MD_UP_SH"
assert_eq "--md --update --json sh==c parity (blocks/updated)" \
  "$("$SHIMU" --pure-sh --json --md --update "$MD_UP_SH" | sed -e 's/"runtime":"sh"/"runtime":"X"/' -e 's/living_sh\.md/living.md/')" \
  "$("$C1" --json --md --update "$MD_UP_C" | sed -e 's/"runtime":"c"/"runtime":"X"/' -e 's/living_c\.md/living.md/')"
assert_eq "--md --update rewritten file bytes sh==c exact" "$(cat "$MD_UP_SH")" "$(cat "$MD_UP_C")"
assert_contains "--md --update injects stdout and repr" "$(cat "$MD_UP_C")" "sum = 42"
assert_contains "--md --update shares VM env across blocks" "$(cat "$MD_UP_C")" "(20 21)"
mkdir -p "$TMP/md_jail"
assert_contains "--md --update respects --fs-root jail (c)" \
  "$("$C1" --fs-root "$TMP/md_jail" --md --update "$MD_UP_C" 2>&1 || true)" "fs-root"
assert_contains "--md --update respects --fs-root jail (sh)" \
  "$("$SHIMU" --pure-sh --fs-root "$TMP/md_jail" --md --update "$MD_UP_SH" 2>&1 || true)" "fs-root"

# BUG-321: A missing closer must not consume the next block and its output.
cat > "$TMP/overlap.md" <<'EOF'
```shimu
1
```
<!-- shimu:out -->
old
# Chapter two
```shimu
2
```
  <!-- shimu:out -->
old
<!-- /shimu:out -->
EOF
for runtime in sh c; do
  cp "$TMP/overlap.md" "$TMP/overlap-$runtime.md"
  if [ "$runtime" = sh ]; then set -- "$SHIMU" --pure-sh; else set -- "$C1"; fi
  if err=$("$@" --md --update "$TMP/overlap-$runtime.md" 2>&1); then
    err="unexpected success"
  fi
  assert_contains "BUG-321 reject overlapping markers ($runtime)" "$err" "md block 1: unterminated shimu:out marker"
  assert_eq "BUG-321 keep original document ($runtime)" "$(cmp -s "$TMP/overlap.md" "$TMP/overlap-$runtime.md" && echo same)" same
done

# BUG-322: Shell Markdown updates preserve the runbook mode even under a restrictive umask.
md_mode="$TMP/mode.md"
for mode in 755 600; do
  printf '%s\n' '```shimu' '42' '```' '<!-- shimu:out -->' 'old' '<!-- /shimu:out -->' > "$md_mode"
  chmod "$mode" "$md_mode"
  (umask 077; "$SHIMU" --pure-sh --md --update "$md_mode" >/dev/null)
  assert_contains "BUG-322 updated file ($mode)" "$(cat "$md_mode")" "42
<!-- /shimu:out -->"
  assert_eq "BUG-322 preserved mode ($mode)" "$(stat -c '%a' "$md_mode" 2>/dev/null || stat -f '%Lp' "$md_mode")" "$mode"
done

# BUG-323: Match each output marker's EOL, including multiline and already-CRLF output.
md_eol_input() {
  printf '%s\r\n' '```shimu' '(print "one\ntwo\r\nthree\n")' '```' '<!-- shimu:out -->'
  printf '%s\r\n' "$@" '<!-- /shimu:out -->'
  printf '%s\n' '```shimu' '42' '```' '<!-- shimu:out -->' '42' '<!-- /shimu:out -->'
}
md_eol_input one two three > "$TMP/eol.expected"
for runtime in sh c; do
  md_eol_input old > "$TMP/eol.md"
  if [ "$runtime" = sh ]; then set -- "$SHIMU" --pure-sh; else set -- "$C1"; fi
  "$@" --md --update "$TMP/eol.md" >/dev/null
  assert_eq "BUG-323 marker-local line endings ($runtime)" "$(cmp -s "$TMP/eol.expected" "$TMP/eol.md" && echo same)" same
done

# Cross-Platform 2D Pixel Framebuffer, Font & Windowing Infrastructure (gfx/*)
GFX_PARITY='(let ((fb (gfx/fb 32 16 "#102030")) (sp (gfx/fb 4 4 "#00000000"))) (gfx/rect sp 0 0 4 4 "#ff000080") (gfx/pixel sp 1 1 "#00ff00ff") (gfx/rect fb 1 1 30 14 "#d9d9d9" false) (gfx/line fb 2 2 29 13 "#ffcc00" 1) (gfx/circle fb 10 8 4 "#e05252") (gfx/ellipse fb 22 8 5 3 "#3a7bc8" false) (gfx/poly fb (list (list 14 3) (list 18 12) (list 11 12)) "#2ea043") (gfx/text fb 2 4 "Tk!" "#ffffff" 1) (gfx/blit fb sp 24 2 (map "scale" 2)) (let ((bmp (gfx/to-bmp fb)) (ppm (gfx/to-ppm fb)) (ans (gfx/to-ansi fb))) (list (gfx/get-pixel fb 26 4) (len bmp) (hash/sha256-bytes bmp) (len ppm) (hash/sha256-bytes ppm) (str/len ans) (hash/sha256 ans))))'
GFX_C_OUT=$("$C1" --allow "" -p "$GFX_PARITY")
GFX_SH_OUT=$("$SHIMU" --pure-sh --allow "" -p "$GFX_PARITY")
assert_eq "gfx/* pure-core 2D rasterizer + font + BMP/PPM/ANSI sh==c bit-exact" "$GFX_SH_OUT" "$GFX_C_OUT"
assert_contains "gfx/* deterministic BMP SHA-256" "$GFX_C_OUT" "e67f587f912bb4ca2709c76357575a4e0dcb518d2d25154506831d41e56eb378"
assert_contains "gfx/* deterministic PPM SHA-256" "$GFX_C_OUT" "c1bc17395ab21ecbc4caf587a9d7e43b264f1a4cda23837d1a8b06efa47182d9"
assert_contains "gfx/* deterministic ANSI SHA-256" "$GFX_C_OUT" "717261d1c95fc190331fd4985c3cf2487a455e57c6349c3fb1de4bcd2a0b8e43"
GFX_HL='(let ((w (gfx/open 32 16 (map "backend" "headless" "title" "hl"))) (fb (gfx/fb 32 16 "#223344"))) (gfx/present w fb) (gfx/set-title w "hl2") (gfx/push-event w (map "type" "mouse" "action" "down" "button" 1 "buttons" 1 "x" 5 "y" 3)) (gfx/push-event w (map "type" "key" "action" "down" "key" "a")) (gfx/push-event w (map "type" "close")) (let ((e1 (gfx/poll-event w)) (e2 (gfx/poll-event w)) (e3 (gfx/poll-event w)) (e4 (gfx/poll-event w))) (gfx/close w) (gfx/fb-free fb) (list (get w "backend") (get e1 "x") (get e2 "code") (get e3 "type") e4)))'
assert_eq "gfx/* headless window + events (c)"  "$("$C1" --allow gui -p "$GFX_HL")" '("headless" 5 97 "close" nil)'
assert_eq "gfx/* headless window + events (sh)" "$("$SHIMU" --pure-sh --allow gui -p "$GFX_HL")" '("headless" 5 97 "close" nil)'
assert_eq "gfx/open denied under --allow \"\" (c)"  "$("$C1" --allow "" -p '(try (gfx/open 8 8 (map "backend" "headless")) (catch e e))')" '"capability denied: gui"'
assert_eq "gfx/open denied under --allow \"\" (sh)" "$("$SHIMU" --pure-sh --allow "" -p '(try (gfx/open 8 8 (map "backend" "headless")) (catch e e))')" '"capability denied: gui"'
assert_eq "gfx/* examples/demos/gfx_demo.shimu headless 2-frame smoke (c)" \
  "$("$C1" "$DIR/examples/demos/gfx_demo.shimu" --backend headless --frames 2)" \
  "gfx_demo finished cleanly on backend: headless frames: 2"
GFX_IDX='(let ((fb (gfx/fb 4 2)) (pal (list "#102030" "#ff0000" "#00ff00" "#0000ff"))) (gfx/blit-indexed fb (list 0 1 2 3 3 2 1 0) pal) (list (gfx/get-pixel fb 1 0) (gfx/get-pixel fb 2 0) (hash/sha256-bytes (gfx/to-bmp fb))))'
assert_eq "gfx/blit-indexed sh==c bit-exact" "$("$SHIMU" --pure-sh --allow "" -p "$GFX_IDX")" "$("$C1" --allow "" -p "$GFX_IDX")"
AUD_LOOP='(let ((s (audio/open (map "rate" 8000 "backend" "headless"))) (w (gfx/open 16 8 (map "backend" "headless")))) (let ((n1 (audio/write s (list 0 12000 -24000 500))) (n2 (audio/write-pcm s (list 0 0 255 127))) (nf (gfx/loop w 60 (fn (f) (< f 4))))) (gfx/close w) (list n1 n2 nf (audio/close s))))'
assert_eq "audio/open+write+write-pcm+close + gfx/loop sh==c parity" "$("$SHIMU" --pure-sh --allow audio,gui -p "$AUD_LOOP")" "$("$C1" --allow audio,gui -p "$AUD_LOOP")"
assert_eq "audio/open denied under --allow \"\" (c)"  "$("$C1" --allow "" -p '(try (audio/open (map "backend" "headless")) (catch e e))')" '"capability denied: audio"'
assert_eq "audio/open denied under --allow \"\" (sh)" "$("$SHIMU" --pure-sh --allow "" -p '(try (audio/open (map "backend" "headless")) (catch e e))')" '"capability denied: audio"'
assert_contains "base/lib/bgi BGI (graphics.h) self-test" "$("$C1" "$DIR/base/lib/bgi/test_bgi.shimu")" "FAILED=0"
assert_contains "base/lib/opengl OpenGL 1.1 + GLU + GLUT self-test" \
  "$(SHIMU_NATIVE_BIN="$C1" "$C1" "$DIR/base/lib/opengl/test_gl.shimu")" "FAILED=0"
assert_contains "base/lib/ai AI device multiplexer self-test" "$(SHIMU_NATIVE_BIN="$C1" "$C1" "$DIR/base/lib/ai/test_ai.shimu")" "FAILED=0"
assert_contains "base/lib/ces CES mesh client, pilot & organelles self-test" "$("$C1" "$DIR/base/lib/ces/test_ces.shimu")" "FAILED=0"
assert_contains "ext/ external extension & compiler integration self-test" "$(SHIMU_NATIVE_BIN="$C1" SHIMU_EXT_HOME="$(mktemp -d)" "$C1" "$DIR/ext/test_ext.shimu")" "FAILED=0"
assert_contains "run.shimu universal launcher/walker/plumber self-test" \
  "$(SHIMU_NATIVE_BIN="$C1" "$C1" "$DIR/src/tools/test_run.shimu")" "FAILED=0"
GFX_FONTS='(let ((fb (gfx/fb 120 48 "#101828"))) (gfx/text fb 2 2 "Hi 8x8!" "#ffffff" 1 "8x8") (gfx/text fb 2 12 "Hi 5x7! gjpqy" "#80e0ff" 1 "5x7") (gfx/text fb 2 22 "Sans: Silicon OpenGL" "#ffe080" 1 "sans") (gfx/text fb 2 31 "VGA16" "#90ff90" 1 "8x16") (let ((fb2 (gfx/fb 2 2))) (gfx/blit-rgb fb2 (list 255 0 0 0 255 0 0 0 255 10 20 30)) (list (hash/sha256-bytes (gfx/to-bmp fb)) (gfx/text-size "Silicon\nOpenGL" 1 "sans") (gfx/text-size "Hi" 2 "5x7") (gfx/text-size "AB" 1 "8x16") (gfx/get-pixel fb2 1 1))))'
assert_eq "gfx/text 4-font pack (8x8/5x7/sans/8x16) + text-size + blit-rgb sh==c bit-exact" \
  "$("$SHIMU" --pure-sh --allow "" -p "$GFX_FONTS")" \
  "$("$C1" --allow "" -p "$GFX_FONTS")"
assert_contains "gfx/text 4-font deterministic BMP SHA-256" "$("$C1" --allow "" -p "$GFX_FONTS")" "f2576c887e35c64d156773077a92d432614d09c05e30df5e68ae92d797daec48"
assert_eq "gfx/blit-rgb file path denied under --allow \"\" (c)" \
  "$("$C1" --allow "" -p '(try (gfx/blit-rgb (gfx/fb 2 2) "/etc/hostname") (catch e e))')" '"capability denied: fs-read"'
assert_eq "gfx/blit-rgb file path denied under --allow \"\" (sh)" \
  "$("$SHIMU" --pure-sh --allow "" -p '(try (gfx/blit-rgb (gfx/fb 2 2) "/etc/hostname") (catch e e))')" '"capability denied: fs-read"'

# Pre-1.0.0 Strategic Language & Runtime Pass (Waves 1-4: modules, control flow, lexer/UTF-8, diagnostics, carrier I/O, C99 COW + GC)
W12_EXPR='(let ((closures (list))
                (lp (loop ((i 0) (acc 0))
                      (set! closures (push closures (fn () i)))
                      (if (>= i 220) acc (recur (+ i 1) (+ acc i)))))
                (fsum (let ((s 0))
                        (for (x (range 1 10))
                          (when (= (% x 2) 0) (continue))
                          (when (= x 9) (break s))
                          (set! s (+ s x)))
                        s))
                (retfn (fn (n)
                         (try (when (> n 0) (return (* n 10))) (catch e -1))
                         0))
                (vfn (fn (a b & r) (+ a b (len r)))))
            (list lp ((nth closures 0)) ((nth closures 5)) ((nth closures 220))
                  fsum (retfn 4) (retfn 0)
                  (defined? fsum) (defined? no-such-var-xyz)
                  (= 1 1 1) (= 1 1 2) (< 1 2 3) (< 1 3 2) (<= 1 1 2 2) (> 5 3 1) (>= 5 5 1)
                  (str/chars "caf\u00e9")
                  0xFF -0x10 -0x8000000000000000
                  (str/len "\x41\x7f\u00e9\u2603")
                  (repr retfn) (get (fn/arity vfn) "min") (get (fn/arity vfn) "max") (get (fn/arity vfn) "variadic") (get (fn/arity +) "builtin")
                  (try (parse "\"\\q\"") (catch e (str/contains? e "unknown escape")))
                  (try (parse "\"\\x00\"") (catch e (str/contains? e "NUL")))
                  (try (parse "\"\\uD800\"") (catch e (str/contains? e "surrogate")))
                  (try (parse "0x8000000000000000") (catch e (str/contains? e "overflow")))
                  (try ((fn () (break 1))) (catch e (str/contains? e "not inside loop")))
                  (try ((fn () (recur 1))) (catch e (str/contains? e "too many arguments")))
                  (try ((fn (a b) (recur 1)) 1 2) (catch e (str/contains? e "arity")))
                  (let ((cl (list)))
                    (defn f-rec (n acc)
                      (set! cl (push cl (fn () n)))
                      (if (<= n 0) acc (recur (- n 1) (+ acc n))))
                    (list (f-rec 220 0) ((nth cl 0)) ((nth cl 220))))
                  (let ((xs (list/repeat 8 0)) (i 0))
                    (while (< i 8) (set! xs (list/set xs i (* i i))) (set! i (+ i 1)))
                    (let ((alias xs))
                      (set! xs (list/set xs 0 99))
                      (list (nth alias 0) (nth xs 0) (nth xs 7))))
                  (let ((range (fn (a b) (list 10 20))) (acc 0))
                    (for (x (range 0 1)) (set! acc (+ acc x)))
                    acc)))'
W12_WANT='(24090 0 5 220 16 40 0 true false true false true false true true true ("c" "a" "f" "é") 255 -16 -9223372036854775808 7 "<fn>" 2 nil true true true true true true true true true (24310 220 0) (0 99 49) 30)'
assert_eq "Waves 1-2 core language parity (c)"  "$("$C1" --allow "" -p "$W12_EXPR")" "$W12_WANT"
assert_eq "Waves 1-2 core language parity (sh)" "$("$SHIMU" --pure-sh --allow "" -p "$W12_EXPR")" "$W12_WANT"
assert_eq "Wave 1 stray top-level break parity" "$("$C1" --allow "" -e '(break 1)' 2>&1 || true)" "$("$SHIMU" --pure-sh --allow "" -e '(break 1)' 2>&1 || true)"
assert_eq "Wave 1 stray top-level return parity" "$("$C1" --allow "" -e '(return 1)' 2>&1 || true)" "$("$SHIMU" --pure-sh --allow "" -e '(return 1)' 2>&1 || true)"
assert_eq "Wave 1 stray top-level recur parity" "$("$C1" --allow "" -e '(recur 1)' 2>&1 || true)" "$("$SHIMU" --pure-sh --allow "" -e '(recur 1)' 2>&1 || true)"

# Wave 1 import / script-path / script-dir / sys/main? + circular detection + fs-root jail
W1_MOD_DIR="$TMP/w1_mods"
mkdir -p "$W1_MOD_DIR/sub"
cat <<'EOF' > "$W1_MOD_DIR/sub/helper.shimu"
(def _secret 99)
(def load_count 1)
(def helper_main (sys/main?))
(defn add-secret (x) (+ x _secret))
EOF
cat <<'EOF' > "$W1_MOD_DIR/cyc_a.shimu"
(import "./cyc_b.shimu")
EOF
cat <<'EOF' > "$W1_MOD_DIR/cyc_b.shimu"
(import "./cyc_a.shimu")
EOF
cat <<'EOF' > "$W1_MOD_DIR/main.shimu"
(def m1 (import "./sub/helper.shimu"))
(def m2 (import "./sub/helper.shimu"))
(def cyc (try (import "./cyc_a.shimu") (catch e (str/contains? e "circular"))))
(println (repr (list (sys/main?)
                     (path/basename (sys/script-path))
                     (path/basename (sys/script-dir))
                     (get m1 "helper_main")
                     (has? m1 "_secret")
                     ((get m1 "add-secret") 1)
                     (= m1 m2)
                     cyc)))
EOF
assert_eq "Wave 1 import + script-path/dir/main? + cycle (c)"  "$("$C1" "$W1_MOD_DIR/main.shimu")" '(true "main.shimu" "w1_mods" false false 100 true true)'
assert_eq "Wave 1 import + script-path/dir/main? + cycle (sh)" "$("$SHIMU" --pure-sh "$W1_MOD_DIR/main.shimu")" '(true "main.shimu" "w1_mods" false false 100 true true)'

# Wave 2 carrier I/O (eprint, io/write-stderr-bytes, fs/read-bytes range, proc/run stdin_bytes, proc/write timeout, file:line traces)
W2_BIN="$TMP/w2_bin.dat"
printf 'ABCDEFGH' > "$W2_BIN"
W2_IO='(let ((slice (fs/read-bytes "'"$W2_BIN"'" 2 4))
             (pr (proc/run (list "wc" "-c") (map "stdin_bytes" (list 65 0 66 0 67))))
             (sp (proc/spawn (list "cat")))
             (_ (proc/write sp "ok\n" 2000))
             (_ (proc/close-stdin sp))
             (ln (proc/read-line sp 2000))
             (_ (proc/wait sp)))
         (eprint "E1")
         (io/write-stderr-bytes (list 58 69 50))
         (list (str/from-bytes slice) (str/trim (get pr "out")) ln))'
w2_c_out=$("$C1" -p "$W2_IO" 2>"$TMP/w2_c.err")
w2_sh_out=$("$SHIMU" --pure-sh -p "$W2_IO" 2>"$TMP/w2_sh.err")
assert_eq "Wave 2 carrier I/O stdout parity (c)"  "$w2_c_out"  '("CDEF" "5" "ok")'
assert_eq "Wave 2 carrier I/O stdout parity (sh)" "$w2_sh_out" '("CDEF" "5" "ok")'
assert_eq "Wave 2 eprint + io/write-stderr-bytes (c)"  "$(cat "$TMP/w2_c.err")"  "E1:E2"
assert_eq "Wave 2 eprint + io/write-stderr-bytes (sh)" "$(cat "$TMP/w2_sh.err")" "E1:E2"

# Wave 2 file:line runtime error location parity
printf '(def a 1)\n(def b 2)\n(/ 1 0)\n' > "$TMP/w2_line.shimu"
w2_err_c=$("$C1" "$TMP/w2_line.shimu" 2>&1 || true)
w2_err_sh=$("$SHIMU" --pure-sh "$TMP/w2_line.shimu" 2>&1 || true)
assert_contains "Wave 2 file:line stderr location (c)"  "$w2_err_c"  "w2_line.shimu:3"
assert_contains "Wave 2 file:line stderr location (sh)" "$w2_err_sh" "w2_line.shimu:3"

# Waves 3-4 COW aliasing + packed raw_bytes + SHIMU_GC_STRESS=1 parity
W34_COW='(let ((x (list 1)) (y nil) (m (map "a" 1)) (m2 nil) (s (str "h" "i")) (s2 nil)
               (xs (list 1 2 3)) (seen (list))
               (acc (list 1)) (i 0)
               (litf (fn () (let ((a (quote (1 2))) (b "x")) (set! a (push a 3)) (set! b (str b "!")) (list a b)))))
           (set! x (push x x))
           (set! x (push x (do (set! y x) 9)))
           (set! m (assoc m "b" (do (set! m2 m) 2)))
           (set! s (str s (do (set! s2 s) "!")))
           (for (el xs) (set! seen (push seen el)) (set! xs (push xs 99)))
           (let ((res (while (< i 2)
                        (if (= i 0)
                          (do (set! i 1) acc)
                          (do (set! i 2) (set! acc (push acc 2)) (continue)))))
                 (rb (str/to-bytes "AB")))
             (set! rb (push rb 67))
             (list x y m m2 s s2 seen xs res acc (litf) (litf) rb (str/from-bytes (list/take rb 2)))))'
W34_SH_OUT=$("$SHIMU" --pure-sh --allow "" -p "$W34_COW")
W34_C_OUT=$("$C1" --allow "" -p "$W34_COW")
W34_GC_OUT=$(SHIMU_GC_STRESS=1 "$C1" --allow "" -p "$W34_COW")
assert_eq "Waves 3-4 COW aliasing + raw_bytes sh==c parity" "$W34_C_OUT" "$W34_SH_OUT"
assert_eq "Waves 3-4 COW aliasing under SHIMU_GC_STRESS=1"  "$W34_GC_OUT" "$W34_SH_OUT"

# Formal 2-root (import path [prefix]), (sys/home), and copy-only install expert
IMP2_DIR="$TMP/imp2_mods"
mkdir -p "$IMP2_DIR"
cat <<'EOF' > "$IMP2_DIR/m.shimu"
(def val 40)
(def p/already 42)
(defn add2 (x) (+ x 2))
EOF
cat <<'EOF' > "$IMP2_DIR/driver.shimu"
(def r1 (import "./m.shimu" "p"))
(def r2 (import "./m.shimu" "p/"))
(def bare-fails (try (do (import "m.shimu") false) (catch e true)))
(def inner (fn () (import "./m.shimu" "") (+ val 1)))
(println (repr (list (get r1 "val") p/val p/already (p/add2 40) bare-fails (inner) (= r1 r2))))
EOF
assert_eq "2-root import + prefix + zero-fallback (c)"  "$("$C1" "$IMP2_DIR/driver.shimu")" "(40 40 42 42 true 41 true)"
assert_eq "2-root import + prefix + zero-fallback (sh)" "$("$SHIMU" --pure-sh "$IMP2_DIR/driver.shimu")" "(40 40 42 42 true 41 true)"
assert_eq "(sys/home) in repo checkout (sh)" "$("$SHIMU" --pure-sh -p '(sys/home)')" "\"$DIR\""

# FHS copy-only install (bin/ + ../share/shimu) + zero-env-var base/ import + --kernel-only + --dry-run
FHS_PFX="$TMP/fhs_pfx"
mkdir -p "$FHS_PFX/share"
"$SHIMU" --pure-sh --install "$FHS_PFX/bin" >/dev/null
assert_eq "FHS --install copies base/ to ../share/shimu" "$([ -f "$FHS_PFX/share/shimu/base/lib/bgi/bgi.shimu" ] && [ -x "$FHS_PFX/bin/shimu-run" ] && printf ok)" "ok"
assert_eq "FHS --install creates zero symlinks" "$(find "$FHS_PFX" -type l | wc -l | tr -d ' ')" "0"
fhs_imp=$(cd /tmp && env -i PATH=/usr/bin:/bin "$FHS_PFX/bin/shimu" --pure-sh -p '(list (= (sys/home) "'"$FHS_PFX/share/shimu"'") (do (import "base/lib/bgi/bgi.shimu" "bgi") (int? bgi/BGI_VGA)))')
assert_eq "FHS installed shimu resolves (sys/home) and base/ with zero env vars" "$fhs_imp" "(true true)"

KONLY_DIR="$TMP/konly_inst"
"$SHIMU" --pure-sh --install --kernel-only "$KONLY_DIR" >/dev/null
assert_eq "--install --kernel-only omits base/ext/shimu-run" "$([ -x "$KONLY_DIR/shimu" ] && [ ! -e "$KONLY_DIR/base" ] && [ ! -e "$KONLY_DIR/shimu-run" ] && printf ok)" "ok"
konly_res=$(cd /tmp && "$KONLY_DIR/shimu" --pure-sh -p '(try (do (import "base/lib/bgi/bgi.shimu") "oops") (catch e "empty-base"))')
assert_eq "--kernel-only empty base errors cleanly" "$konly_res" '"empty-base"'

dry_j=$("$SHIMU" --json --install --dry-run "$TMP/never_created")
assert_eq "--install --dry-run creates nothing" "$([ ! -e "$TMP/never_created" ] && printf ok)" "ok"
dry_act=$("$C1" -p '(let ((r (json/parse (io/read-stdin)))) (list (get r "ok") (get (get (get r "value") "choice") "action")))' <<EOF
$dry_j
EOF
)
assert_eq "--json --install --dry-run returns dry-run plan" "$dry_act" '(true "dry-run")'
dry_sh_j=$("$SHIMU" --pure-sh --json --install --dry-run "$TMP/never_created_sh")
dry_sh_act=$("$C1" -p '(let ((r (json/parse (io/read-stdin)))) (list (get r "ok") (get (get (get r "value") "choice") "action")))' <<EOF
$dry_sh_j
EOF
)
assert_eq "--pure-sh --json --install --dry-run returns dry-run plan" "$dry_sh_act" '(true "dry-run")'
dry_c_j=$("$C1" --json --install --dry-run "$TMP/never_created_c")
dry_c_act=$("$C1" -p '(let ((r (json/parse (io/read-stdin)))) (list (get r "ok") (get (get (get r "value") "choice") "action")))' <<EOF
$dry_c_j
EOF
)
assert_eq "native C --json --install --dry-run matches sh envelope" "$dry_c_act" '(true "dry-run")'

assert_contains "install expert 12-scenario unit test suite" "$("$C1" "$DIR/src/tools/test_install_expert.shimu")" "FAILED=0"

# Ecosystem Redshift Carrier Bugfixes (6) + Tier A & Tier B Stdlib Builtins (C == sh parity)
REDSHIFT_PARITY='(let ((log (list)))
  (assert (= (get (toml/parse "k = 7") "k") 7))
  (assert (str? (try (toml/parse "bad = [") (catch e e))))
  (assert (str? (try (json/parse (str "\"" (str/from-bytes (list 255)) "\"")) (catch e e))))
  (assert (= (list (ansi/width "\u2705") (ansi/width "\u2B50") (ansi/width "a\u05B0") (ansi/width "a\u064E") (ansi/width "a\u093C") (ansi/width "a\u0E31")) (list 2 2 1 1 1 1)))
  (let ((tok (str (b64/url-encode "{\"alg\":\"HS256\"}") "." (b64/url-encode "{\"sub\":\"1\"}") ".sig_1-a")))
    (assert (= (get (get (jwt/decode tok) "payload") "sub") "1"))
    (assert (str? (try (jwt/decode (str (b64/url-encode "{\"alg\":\"HS256\"}") "=." (b64/url-encode "{\"sub\":\"1\"}") ".s")) (catch e e))))
    (assert (str? (try (jwt/decode (str (b64/url-encode "{\"alg\":\"HS256\"}") "." (b64/url-encode "{\"sub\":\"1\"}") ".bad sig")) (catch e e)))))
  (assert (= (to-int "+42") 42))
  (assert (= (list (str/index-of "ababa" "ba" 2) (str/index-of "ababa" "ba" -3) (str/index-of "ababa" "ba" 9)) (list 3 1 -1)))
  (assert (= (assoc (map "a" 1) "b" 2 "c" 3 "a" 9) (map "a" 9 "b" 2 "c" 3)))
  (assert (= (list/set (list 10 20 30) -1 88) (list 10 20 88)))
  (assert (= (list (path/abs? "/tmp") (path/abs? "C:\\x") (path/abs? "rel") (path/abs "/a/b/../c")) (list true true false "/a/c")))
  (let ((s (ansi/style "hello world" "red")))
    (assert (= (ansi/strip (ansi/truncate s 8)) "hello..."))
    (assert (= (ansi/width (ansi/pad-right s 15)) 15))
    (assert (= (ansi/strip (ansi/pad-left (ansi/style "7" "green") 4 "0")) "0007"))
    (assert (= (list/map (fn (f) (try (f "a" 9223372036854775807) (catch e e))) (list ansi/pad-right ansi/pad-left))
               (list "ansi/pad-right: width exceeds limit (16777216)" "ansi/pad-left: width exceeds limit (16777216)"))))
  (assert (= (try 7 (finally (set! log (push log "f1")))) 7))
  (assert (= (try (error "boom") (catch e (set! log (push log e)) "ok") (finally (set! log (push log "f2")))) "ok"))
  (assert (= (try (try (error "p") (finally (set! log (push log "f3")))) (catch e e)) "p"))
  (assert (= ((fn () (try (return 99) (finally (set! log (push log "f4")))))) 99))
  (assert (= log (list "f1" "boom" "f2" "f3" "f4")))
  (assert (bytes/const-eq? (list 0 1 255) (list 0 1 255)))
  (assert (not (bytes/const-eq? (list 0 1 255) (list 0 1 254))))
  (assert (= (hash/hmac-sha512 (str/from-bytes (list/repeat 20 11)) "Hi There")
             "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cdedaa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854"))
  (assert (= (hex/encode-bytes (crypto/pbkdf2-sha256 "password" "salt" 2 32))
             "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43"))
  (list (sys/arch) "ok"))'
rs_c=$("$C1" -p "$REDSHIFT_PARITY")
rs_sh=$("$SHIMU" --pure-sh -p "$REDSHIFT_PARITY")
assert_eq "Redshift 6 carrier bugfixes + Tier A/B core/crypto parity (c==sh)" "$rs_c" "$rs_sh"
assert_contains "Redshift (sys/arch) non-empty" "$rs_c" '"ok")'

# fs/write-atomic [mode], fs/write-bytes-atomic, gfx/blit-indexed file path, proc/run & proc/spawn env nil unset, tty/prompt-secret
REDSHIFT_HOST="(let ((td \"$TMP/rs_host\"))
  (fs/mkdir td)
  (let ((p1 (path/join td \"sec.txt\")) (p2 (path/join td \"bin.dat\")) (p3 (path/join td \"f.idx\")))
    (fs/write-atomic p1 \"secret\" \"0600\")
    (assert (= (get (fs/stat p1) \"mode\") 384))
    (fs/write-bytes-atomic p2 (list 0 1 2 255) 384)
    (assert (and (= (get (fs/stat p2) \"mode\") 384) (= (fs/read-bytes p2) (list 0 1 2 255))))
    (let ((pal (list/set (list/repeat 768 0) 3 255)) (fb (gfx/fb 2 2 0)))
      (fs/write-bytes-atomic p3 (concat (list 0 1 1 0) pal))
      (gfx/blit-indexed fb p3 nil)
      (assert (= (gfx/get-pixel fb 1 0) 0xff0000ff))
      (gfx/fb-free fb))
    (let ((r1 (proc/run (list \"sh\" \"-c\" \"printf %s:%s \\\"\${RS_UNSET-NONE}\\\" \\\"\${RS_KEEP-NONE}\\\"\") (map \"env\" (map \"RS_UNSET\" nil \"RS_KEEP\" \"ok\")))))
      (assert (= (get r1 \"out\") \"NONE:ok\")))
    (let ((h (proc/spawn (list \"sh\" \"-c\" \"printf '%s:%s\\n' \\\"\${RS_UNSET-NONE}\\\" \\\"\${RS_KEEP-NONE}\\\"\") (map \"env\" (map \"RS_UNSET\" nil \"RS_KEEP\" \"ok\")))))
      (try (assert (= (proc/read-line h 5000) \"NONE:ok\")) (finally (proc/wait h 5000)))))
  (fs/rm td)
  true)"
assert_eq "Redshift host builtins (atomic mode, blit-indexed path, env nil unset) (c)"  "$(RS_UNSET=parent "$C1" -p "$REDSHIFT_HOST")" "true"
assert_eq "Redshift host builtins (atomic mode, blit-indexed path, env nil unset) (sh)" "$(RS_UNSET=parent "$SHIMU" --pure-sh -p "$REDSHIFT_HOST")" "true"
assert_eq "tty/prompt-secret piped stdin (c)"  "$(printf 'topsecret\n' | "$C1" -p '(tty/prompt-secret "PW")' 2>/dev/null)" '"topsecret"'
assert_eq "tty/prompt-secret piped stdin (sh)" "$(printf 'topsecret\n' | "$SHIMU" --pure-sh -p '(tty/prompt-secret "PW")' 2>/dev/null)" '"topsecret"'
# proc/read-line EINTR trap dispatch (c + sh)
eintr_rl_expr='(let ((fired 0)) (sys/trap "USR1" (fn (s) (set! fired (+ fired 1)))) (let ((h (proc/spawn (list "sh" "-c" (str "sleep 0.1; kill -USR1 " (sys/pid) "; sleep 0.1; echo ok"))))) (try (let ((ln (proc/read-line h 5000))) (list ln (>= fired 1))) (finally (proc/wait h 5000)))))'
assert_eq "proc/read-line EINTR dispatches sys/trap (c)"  "$("$C1" -p "$eintr_rl_expr")" '("ok" true)'
assert_eq "proc/read-line EINTR dispatches sys/trap (sh)" "$("$SHIMU" --pure-sh -p "$eintr_rl_expr")" '("ok" true)'
assert_contains "base/lib/cli/test_cli.shimu passes" "$("$C1" "$DIR/base/lib/cli/test_cli.shimu")" "0 failed"

# ---- Round 1 Audit Regressions (C99 GC/COW, try/finally traces, SH & JS parity) ----
R1_CORE='(do
  (def my-push push)
  (def x1 (list 1)) (def alias1 x1)
  (set! x1 (my-push x1 (do (set! my-push nil) (while false nil) 2)))
  (def x2 (list 1 2))
  (def y2 (try x2 (finally (set! x2 (push x2 3)))))
  (def m2 (map "a" 1))
  (def z2 (try (error "e") (catch _ m2) (finally (set! m2 (assoc m2 "b" 2)))))
  (def x3 (list 1))
  (def in3 (let () (set! x3 (push x3 (do (def x3 (list 100)) 2))) x3))
  (def f4 (list (quote ->) 1 (list (quote +) 2)))
  (def r4a (eval f4))
  (set! f4 (push f4 (list (quote *) 10)))
  (def r4b (eval f4))
  (def r5 (while true (list/flat-map eval (list (quote (break 42))))))
  (def s6 "a")
  (def r6a (list/sort-by (fn (x) (if (= x 1) s6 (do (set! s6 (str s6 "zzz")) "ab"))) (list 1 2)))
  (def s6b "a")
  (def r6b (list/min-by (fn (x) (if (= x 1) s6b (do (set! s6b (str s6b "zzz")) "ab"))) (list 1 2)))
  (def r7 (let ((do push) (x (list 1))) (set! x (do x 2))))
  (def p12 (list (path/abs "C:/") (path/abs "C:/..") (path/abs "C:/foo/../../bar")))
  (list x1 y2 x2 z2 x3 in3 r4a r4b r5 r6a r6b r7 p12))'
r1_c=$(SHIMU_GC_STRESS=1 "$C1" -p "$R1_CORE")
r1_sh=$("$SHIMU" --pure-sh -p "$R1_CORE")
assert_eq "Round 1 COW/GC/try-finally/eval/path/abs parity (c==sh)" "$r1_c" "$r1_sh"
assert_eq "Round 1 expected values (c)" "$r1_c" '((1 2) (1 2) (1 2 3) {"a": 1} (1) (1 2) 3 30 42 (1 2) 1 2 ("C:/" "C:/" "C:/bar"))'

# try/finally error trace & line preservation (no ghost trace, clean override trace)
r1_tf_c=$("$C1" --json -e '(defn bad () (error "ghost")) (defn f () (try (bad) (finally (return 8)))) (f) (defn real-caller () (error "real")) (real-caller)' 2>/dev/null || true)
r1_tf_sh=$("$SHIMU" --pure-sh --json -e '(defn bad () (error "ghost")) (defn f () (try (bad) (finally (return 8)))) (f) (defn real-caller () (error "real")) (real-caller)' 2>/dev/null || true)
assert_eq "Round 1 try/finally no ghost trace (c==sh)" "$(printf '%s' "$r1_tf_c" | sed 's/"runtime":"c"/"runtime":"X"/')" "$(printf '%s' "$r1_tf_sh" | sed 's/"runtime":"sh"/"runtime":"X"/')"
assert_contains "Round 1 try/finally trace is only real-caller" "$r1_tf_c" '"trace":["real-caller"]'

# SH CUR_LINE & CTRL_LINE parity + inherit_tty with timeout_ms stdin preservation
r1_ln_c=$("$C1" --json -e "$(printf '(defn f () 1)\n(set! nope (f))\n')" 2>/dev/null | sed 's/"runtime":"c"/"runtime":"X"/' || true)
r1_ln_sh=$("$SHIMU" --pure-sh --json -e "$(printf '(defn f () 1)\n(set! nope (f))\n')" 2>/dev/null | sed 's/"runtime":"sh"/"runtime":"X"/' || true)
assert_eq "Round 1 CUR_LINE restored across eval_node (c==sh)" "$r1_ln_c" "$r1_ln_sh"
assert_eq "Round 1 proc/run inherit_tty+timeout_ms preserves stdin (sh)" \
  "$(printf 'FROM_STDIN\n' | "$SHIMU" --pure-sh -e '(proc/run (list "sh" "-c" "cat") (map "inherit_tty" true "timeout_ms" 5000))')" "FROM_STDIN"
assert_eq "Round 1 sys/arch falls back to uname -m on unknown HOSTTYPE (sh)" \
  "$(HOSTTYPE=bogus-arch "$SHIMU" --pure-sh -p '(sys/arch)')" "$("$C1" -p '(sys/arch)')"

if command -v node >/dev/null 2>&1; then
  WEB_R1=$(node -e '
    const Shimu = require(process.argv[1]);
    const vfs = new Map([
      ["/m.shimu", "(return 42)"],
      ["/p.idx", new Uint8Array([0, 1, 1, 0, ...Array(768).fill(0).map((_,i)=>i===3?255:0)])]
    ]);
    const vm = Shimu.createVM({ vfs });
    const out = vm.run(`(list
      (let ((s "\\xc3\\xa9")) (list (str/len s) (str/to-bytes s) (str/chars s)))
      (try (str/chars "\\xff") (catch _ "bad-utf8"))
      (try ((fn () (import "/m.shimu") 99)) (catch _ "stray-ret"))
      (let ((fb (gfx/fb 2 2 0))) (gfx/blit-indexed fb "/p.idx" nil) (gfx/get-pixel fb 1 0))
      (path/abs "C:/foo/../../bar")
      (try (json/parse "\\"\\\\uD800\\"") (catch _ "bad-surr"))
      (try (jwt/decode "WzFd.WzFd.") (catch _ "bad-jwt"))
      (try (assoc (map "a" 1) "b") (catch _ "bad-assoc"))
      (list (to-int "ff" 16) (try (to-int "9223372036854775808") (catch _ "i64-ovf")))
      (< "！" "😀")
      (do (fs/write-atomic "/a.txt" "hi") (fs/write-bytes-atomic "/b.bin" (list 1 2 3)) (list (fs/read "/a.txt") (fs/read-bytes "/b.bin"))))`);
    process.stdout.write(Shimu.valToJson(out));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "Round 1 Browser Studio JS 3-way parity regressions" "$WEB_R1" \
    '[[2,[195,169],["é"]],"bad-utf8","stray-ret",4278190335,"C:/bar","bad-surr","bad-jwt","bad-assoc",[255,"i64-ovf"],true,["hi",[1,2,3]]]'

  WEB_R2=$(node -e '
    const Shimu = require(process.argv[1]);
    const vm = Shimu.createVM({ vfs: new Map([["C:/lib.shimu", "(def v 7)"]]) });
    const out = vm.run(`(list
      (len (map "\\xff" 1 "\\xfe" 2 "\\ufffd" 3))
      (get (map "\\xff" 1 "\\xfe" 2) "\\xff")
      (= "\\xff" (to-str "\\xff"))
      (str/to-bytes (str/upper "a\\xff"))
      (try (hex/decode "00") (catch _ "nul-hex"))
      (try (b64/decode "AA==") (catch _ "nul-b64"))
      (get (import "C:/lib.shimu") "v")
      (try (gfx/blit-rgb (gfx/fb 1 1)) (catch _ "arity")))`);
    process.stdout.write(Shimu.valToJson(out));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "Round 2 Browser Studio JS raw-bytes map keys, NUL & Windows import" "$WEB_R2" \
    '[3,1,true,[65,255],"nul-hex","nul-b64",7,"arity"]'

  WEB_R3=$(node -e '
    const Shimu = require(process.argv[1]);
    const vfs = new Map([["/nul.bin", new Uint8Array([65, 0, 66])], ["/txt.str", "hi"]]);
    const vm1 = Shimu.createVM({ vfs });
    const r1 = vm1.run(`(list (fs/read "/nul.bin") (fs/read "/txt.str") (fs/read-bytes "/nul.bin"))`);
    const vm2 = Shimu.createVM({ allow: ["core"] });
    const r2 = vm2.run(`(list (str/len (hash/sha256 "x")) (str/len (hash/hmac-sha512 "k" "m")) (b64/encode "hi") (get (sys/caps) "crypto-hash"))`);
    const vm3 = Shimu.createVM({ deny: ["crypto-hash", "base64"] });
    const r3 = vm3.run(`(list (try (hash/sha256 "x") (catch _ "d1")) (try (hash/sha1 "x") (catch _ "d2")) (try (hash/sha512 "x") (catch _ "d3")) (try (hash/hmac-sha256 "k" "m") (catch _ "d4")) (try (b64/encode "a") (catch _ "d5")) (get (sys/caps) "crypto-hash") (get (sys/caps) "base64"))`);
    process.stdout.write(JSON.stringify([JSON.parse(Shimu.valToJson(r1)), JSON.parse(Shimu.valToJson(r2)), JSON.parse(Shimu.valToJson(r3))]));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "Round 3 Browser Studio JS fs/read NUL-strip & builtin cap parity" "$WEB_R3" \
    '[["AB","hi",[65,0,66]],[64,128,"aGk=","builtin-js"],["d1","d2","d3","d4","d5","denied","denied"]]'

  WEB_FS=$(node -e '
    const Shimu = require(process.argv[1]);
    const vfs = new Map([["a", "alpha"], ["d/x", "X"], ["/d/e/f.txt", "deep"]]);
    const vm = Shimu.createVM({ vfs });
    const out = vm.run(`(let ((t (fn (f) (try (f) (catch e e))))) (list
      (fs/list ".") (fs/list "/d") (fs/list "d/e/..") (t (fn () (fs/list "a"))) (t (fn () (fs/list "none"))) (t (fn () (fs/list))) (fs/read "./d/../a") (fs/exists? "d") (fs/exists? "a/") (fs/exists? "a/..")
      (t (fn () (fs/read "none"))) (t (fn () (fs/write "d" "x"))) (t (fn () (fs/write "a/b" "x"))) (t (fn () (fs/write-atomic "d" "x"))) (fs/write "/a" "new") (fs/read "a") (fs/write "p/q" "1") (fs/list "p")))`);
    process.stdout.write(Shimu.valToJson(out) + Array.from(vfs.keys()).join(","));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "JS engine files: paths and folders" "$WEB_FS" \
    "[[\"a\",\"d\"],[\"e\",\"x\"],[\"e\",\"x\"],\"fs/list: not a directory 'a'\",\"fs/list: not a directory 'none'\",\"fs/list: expected at least 1 args, got 0\",\"alpha\",true,false,false,\"fs/read: cannot read 'none'\",\"fs/write: cannot write 'd'\",\"fs/write: cannot write 'a/b'\",\"fs/write-atomic: invalid target 'd'\",true,\"new\",true,[\"q\"]]a,d/x,/d/e/f.txt,p/q"

  WEB_R4=$(node -e '
    const Shimu = require(process.argv[1]);
    const vfs = new Map([
      ["/sym.shimu", new Uint8Array([40,100,101,102,32,120,0,121,32,49,41])],
      ["/str.shimu", new Uint8Array([40,100,101,102,32,115,32,34,65,0,66,34,41])]
    ]);
    const vm = Shimu.createVM({ vfs });
    const out = vm.run(`(list
      (hash/crc32 "123456789")
      (get (import "/sym.shimu") "xy")
      (get (import "/str.shimu") "s"))`);
    let atomNul = "ok";
    try { vm.run(new Uint8Array([40,100,101,102,32,97,0,98,32,49,41])); atomNul = "allowed"; } catch (_) { atomNul = "rejected"; }
    process.stdout.write(JSON.stringify([JSON.parse(Shimu.valToJson(out)), atomNul]));
  ' "$DIR/src/web/01_engine.js")
  assert_eq "Round 4 Browser Studio JS hash/crc32 hex & import/atom NUL parity" "$WEB_R4" \
    '[["cbf43926",1,"AB"],"rejected"]'
fi

# ---- Round 2 Audit Regressions (SH blit injection guard, closed-stdin proc/run, path/rel drives) ----
assert_eq "Round 2 gfx/blit-rgb rejects non-int list element safely (sh)" \
  "$("$SHIMU" --pure-sh --allow core -p '(try (let ((fb (gfx/fb 1 1))) (gfx/blit-rgb fb (list "a[$(echo PWN)]" 0 0))) (catch e "type-err"))')" '"type-err"'
assert_eq "Round 2 proc/run inherit_tty+timeout_ms with closed stdin does not abort (sh)" \
  "$(/bin/sh "$SHIMU" --pure-sh -p '(get (proc/run (list "true") (map "inherit_tty" true "timeout_ms" 1000)) "code")' <&-)" "0"
R2_PDRV='(list (path/abs "C:/../x") (path/abs "C:/") (path/abs "C:\\a\\b\\..\\c") (path/rel "C:/a/b" "C:/a/c") (try (path/rel "C:/a" "D:/b") (catch _ "diff-root")) (try (path/rel "C:/a" "rel") (catch _ "mix-abs")))'
assert_eq "Round 2 Windows drive path/abs + path/rel parity (c==sh)" \
  "$("$C1" -p "$R2_PDRV")" "$("$SHIMU" --pure-sh -p "$R2_PDRV")"
assert_eq "Round 2 Windows drive path/abs + path/rel expected (c)" \
  "$("$C1" -p "$R2_PDRV")" '("C:/x" "C:/" "C:/a/c" "../c" "diff-root" "mix-abs")'
assert_eq "Round 2 higher-order CTRL propagation parity (sh)" \
  "$("$SHIMU" --pure-sh -p '(while true (list/sort-by eval (quote ((break 99) 1))))')" "99"

# ---- Unified shimu --cc Compiler Expert, In-Process cc/recon & cc/build, Zero-GCC Stage-1 ----
assert_contains "cc_expert unit test suite" "$("$C1" "$DIR/src/tools/test_cc_expert.shimu")" "FAILED=0"
assert_eq "shimu --cc --help parity (sh == c)" \
  "$("$SHIMU" --pure-sh --cc --help | tail -n +2)" "$("$C1" --cc --help | tail -n +2)"
assert_contains "shimu --cc --help documents --reactor" "$("$C1" --cc --help)" "--reactor "
assert_contains "shimu --cc --help documents --long64" "$("$C1" --cc --help)" "--long64 "
assert_contains "shimu --cc --diagnose works (c)" "$("$C1" --cc --diagnose)" "shimu --cc compiler expert"
assert_contains "shimu --cc --diagnose works (sh)" "$("$SHIMU" --pure-sh --cc --diagnose)" "shimu --cc compiler expert"
assert_contains "shimu --cc --info returns JSON (c)" "$("$C1" --cc --info)" '"stage0"'
assert_contains "shimu --cc --info returns JSON (sh)" "$("$SHIMU" --pure-sh --cc --info)" '"stage0"'
cat > "$TMP/cc_auto_c99.c" << 'EOF'
#include <stdio.h>
int main(void) { printf("CCX_AUTO_C99_OK"); return 0; }
EOF
assert_eq "shimu --cc --run auto-routes #include C99 (c)" "$("$C1" --cc --run "$TMP/cc_auto_c99.c" | tr -d '\r')" "CCX_AUTO_C99_OK"
assert_eq "shimu --cc --run auto-routes #include C99 (sh)" "$("$SHIMU" --pure-sh --cc --run "$TMP/cc_auto_c99.c" | tr -d '\r')" "CCX_AUTO_C99_OK"
cc_c1=$("$C1" --cc --cache-dir "$TMP/cc_cache" --cache auto_test "$TMP/cc_auto_c99.c" | tr -d '\r')
cc_c2=$("$C1" --cc --cache-dir "$TMP/cc_cache" --cache auto_test "$TMP/cc_auto_c99.c" | tr -d '\r')
assert_eq "shimu --cc --cache hit returns identical binary path" "$cc_c1" "$cc_c2"
assert_eq "shimu --cc --cache binary executes cleanly" "$("$cc_c1" | tr -d '\r')" "CCX_AUTO_C99_OK"
cc_s1=$(printf '#include <stdio.h>\nint main(void){printf("STDIN_C");return 0;}\n' | "$C1" --cc --c99 --cache-dir "$TMP/cc_cache" --cache stdin_t - | tr -d '\r')
cc_s2=$(printf '#include <stdio.h>\nint main(void){printf("STDIN_C");return 0;}\n' | "$C1" --cc --c99 --cache-dir "$TMP/cc_cache" --cache stdin_t - | tr -d '\r')
assert_eq "shimu --cc --cache - hits deterministically on identical stdin" "$cc_s1" "$cc_s2"
assert_eq "shimu --cc --cache - binary executes cleanly" "$("$cc_s1" | tr -d '\r')" "STDIN_C"
assert_contains "shimu --deny c-compiler --cc --c99 is blocked (c)" \
  "$("$C1" --deny c-compiler --cc --c99 "$TMP/cc_auto_c99.c" 2>&1 || true)" "capability denied: c-compiler"
assert_contains "shimu --deny c-compiler --cc --c99 is blocked (sh)" \
  "$("$SHIMU" --pure-sh --deny c-compiler --cc --c99 "$TMP/cc_auto_c99.c" 2>&1 || true)" "capability denied: c-compiler"
# The last --target is the one in effect. A first `wasm32-wasi` must not start a denied host compiler.
assert_contains "shimu --deny c-compiler --cc judges the last --target (c)" \
  "$("$C1" --deny c-compiler --cc --target wasm32-wasi --target linux-x86_64 -I "$TMP" "$TMP/cc_auto_c99.c" -o "$TMP/no_write_t" 2>&1 || true)" \
  "capability denied: c-compiler"
assert_contains "shimu --deny c-compiler --cc judges the last --target (sh)" \
  "$("$SHIMU" --pure-sh --deny c-compiler --cc --target wasm32-wasi --target linux-x86_64 -I "$TMP" "$TMP/cc_auto_c99.c" -o "$TMP/no_write_t" 2>&1 || true)" \
  "capability denied: c-compiler"
cc_sh_deny_rc=0; "$SHIMU" --pure-sh --deny c-compiler --cc --c99 "$TMP/cc_auto_c99.c" >/dev/null 2>&1 || cc_sh_deny_rc=$?
assert_eq "shimu --pure-sh --deny c-compiler --cc --c99 exits non-zero" "$cc_sh_deny_rc" "1"
cc_sh_jrc=0; cc_sh_jerr=$("$SHIMU" --pure-sh --json --cc --c99 "$TMP/nonexistent_ccx.c" 2>/dev/null) || cc_sh_jrc=$?
assert_eq "shimu --pure-sh --json --cc error exits non-zero" "$cc_sh_jrc" "1"
assert_contains "shimu --pure-sh --json --cc error includes runtime:sh" "$cc_sh_jerr" '"runtime":"sh"'
cc_post_jrc_c=0; cc_post_jerr_c=$("$C1" --cc --json --c99 "$TMP/nonexistent_ccx.c" 2>/dev/null) || cc_post_jrc_c=$?
assert_eq "shimu --cc --json post-flag error exits non-zero (c)" "$cc_post_jrc_c" "1"
assert_contains "shimu --cc --json post-flag error emits JSON (c)" "$cc_post_jerr_c" '"ok":false'
cc_post_jrc_sh=0; cc_post_jerr_sh=$("$SHIMU" --pure-sh --cc --json --c99 "$TMP/nonexistent_ccx.c" 2>/dev/null) || cc_post_jrc_sh=$?
assert_eq "shimu --cc --json post-flag error exits non-zero (sh)" "$cc_post_jrc_sh" "1"
assert_contains "shimu --cc --json post-flag error emits JSON (sh)" "$cc_post_jerr_sh" '"runtime":"sh"'
assert_contains "shimu --deny fs-write --cc --c99 blocked before writing (c)" \
  "$("$C1" --deny fs-write --cc --c99 "$TMP/cc_auto_c99.c" -o "$TMP/no_write_c" 2>&1 || true)" "capability denied: fs-write"
assert_eq "shimu --deny fs-write --cc --c99 creates no file (c)" "$( [ -e "$TMP/no_write_c" ] && echo yes || echo no )" "no"
assert_contains "shimu --deny fs-write --cc --c99 blocked before writing (sh)" \
  "$("$SHIMU" --pure-sh --deny fs-write --cc --c99 "$TMP/cc_auto_c99.c" -o "$TMP/no_write_sh" 2>&1 || true)" "capability denied: fs-write"
assert_eq "shimu --deny fs-write --cc --c99 creates no file (sh)" "$( [ -e "$TMP/no_write_sh" ] && echo yes || echo no )" "no"
assert_contains "shimu --deny exec --cc --info disables C99 (c)" \
  "$("$C1" --deny exec --cc --info)" '"ready":false'
assert_contains "shimu --deny exec --cc --info disables C99 (sh)" \
  "$("$SHIMU" --pure-sh --deny exec --cc --info)" '"ready":false'
assert_contains "shimu --deny c-compiler --cc --info disables C99 (c)" \
  "$("$C1" --deny c-compiler --cc --info)" '"ready":false'
assert_contains "shimu --deny c-compiler --cc --info disables C99 (sh)" \
  "$("$SHIMU" --pure-sh --deny c-compiler --cc --info)" '"ready":false'
assert_eq "in-process (cc/recon) ready parity (c==sh)" \
  "$("$C1" -p '(get (cc/recon) "ready")')" "$("$SHIMU" --pure-sh -p '(get (cc/recon) "ready")')"
assert_eq "in-process (cc/recon) honors --deny c-compiler (c)" \
  "$("$C1" --deny c-compiler -p '(list (get (cc/recon) "ready") (get (get (cc/recon) "stage0") "ready"))')" "(false true)"
assert_eq "in-process (cc/recon) honors --deny c-compiler (sh)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -p '(list (get (cc/recon) "ready") (get (get (cc/recon) "stage0") "ready"))')" "(false true)"
assert_eq "in-process (cc/recon) pure under --allow '' (c)" \
  "$("$C1" --allow "" -p '(get (cc/recon) "ready")')" "false"
assert_eq "in-process (cc/recon) pure under --allow '' (sh)" \
  "$("$SHIMU" --pure-sh --allow "" -p '(get (cc/recon) "ready")')" "false"
cat > "$TMP/cc_def_c99.c" << 'EOF'
#include <stdio.h>
int main(void) { printf("DEF=%d", CCX_DEF_N); return 0; }
EOF
assert_eq "in-process (cc/build) C99 cache + defines-map works under exact documented caps (no regex!) (c)" \
  "$("$C1" --allow c-compiler,exec,fs-read,fs-write -p "(let ((b (cc/build (map \"src\" \"$TMP/cc_def_c99.c\" \"cache\" \"inproc_c\" \"cache_dir\" \"$TMP/cc_cache\" \"defines\" (map \"CCX_DEF_N\" \"42\"))))) (str/trim (get (proc/run (list b)) \"out\")))")" '"DEF=42"'
assert_eq "in-process (cc/build) C99 cache + defines-map works under exact documented caps (no regex!) (sh)" \
  "$("$SHIMU" --pure-sh --allow c-compiler,exec,fs-read,fs-write -p "(let ((b (cc/build (map \"src\" \"$TMP/cc_def_c99.c\" \"cache\" \"inproc_sh\" \"cache_dir\" \"$TMP/cc_cache\" \"defines\" (map \"CCX_DEF_N\" \"42\"))))) (str/trim (get (proc/run (list b)) \"out\")))")" '"DEF=42"'
assert_contains "in-process (cc/build) C99 blocked by --deny c-compiler (c)" \
  "$("$C1" --deny c-compiler -e "(cc/build (map \"src\" \"$TMP/cc_auto_c99.c\" \"out\" \"$TMP/nope\"))" 2>&1 || true)" "capability denied: c-compiler"
assert_contains "in-process (cc/build) C99 blocked by --deny c-compiler (sh)" \
  "$("$SHIMU" --pure-sh --deny c-compiler -e "(cc/build (map \"src\" \"$TMP/cc_auto_c99.c\" \"out\" \"$TMP/nope\"))" 2>&1 || true)" "capability denied: c-compiler"
assert_contains "base/lib/wui inherits --deny c-compiler (no subprocess bypass)" \
  "$("$C1" --deny c-compiler -e "(import \"$DIR/base/lib/wui/wui.shimu\" \"wui\") (wui/ensure-server)" 2>&1 || true)" "capability denied: c-compiler"
cat > "$TMP/cc_s0_inproc.c" << 'EOF'
int main(void) { printf("S0=%d", S0_V); return 0; }
EOF
if [ "$(uname -s 2>/dev/null || true)" = "Linux" ] && [ "$(uname -m 2>/dev/null || true)" = "x86_64" ]; then
  assert_eq "in-process (cc/build stage0:true) + list defines works under --deny c-compiler (c)" \
    "$("$C1" --deny c-compiler -p "(let ((b (cc/build (map \"stage0\" true \"src\" \"$TMP/cc_s0_inproc.c\" \"out\" \"$TMP/s0_c_bin\" \"target\" \"linux-x86_64\" \"defines\" (list \"S0_V=7\"))))) (str/trim (get (proc/run (list b)) \"out\")))")" '"S0=7"'
  assert_eq "in-process (cc/build stage0:true) + list defines works under --deny c-compiler (sh)" \
    "$("$SHIMU" --pure-sh --deny c-compiler -p "(let ((b (cc/build (map \"stage0\" true \"src\" \"$TMP/cc_s0_inproc.c\" \"out\" \"$TMP/s0_sh_bin\" \"target\" \"linux-x86_64\" \"defines\" (list \"S0_V=7\"))))) (str/trim (get (proc/run (list b)) \"out\")))")" '"S0=7"'
fi
assert_eq "in-process (cc/recon) + (cc/build) survive SHIMU_GC_STRESS=1" \
  "$(SHIMU_GC_STRESS=1 "$C1" -p "(let ((r (cc/recon)) (b (cc/build (map \"src\" \"$TMP/cc_auto_c99.c\" \"cache\" \"gc_stress\" \"cache_dir\" \"$TMP/cc_cache\")))) (list (get r \"ready\") (fs/file? b)))")" "(true true)"
assert_contains "base/cc/stage1 zero-GCC Stage-0 -> Stage-1 C89 bootstrap self-test" \
  "$("$C1" --deny c-compiler "$DIR/base/cc/stage1/test_stage1.shimu")" "FAILED=0"
assert_contains "base/cc/stage2 zero-GCC Stage-1 -> Stage-2 C99 fixpoint, shimu.c compile & 5-target output" \
  "$("$C1" --deny c-compiler "$DIR/base/cc/stage2/test_stage2.shimu")" "FAILED=0"

printf '=== Dual-runtime parent<->child capability IPC pipe (--ipc-fds, proc/ipc-*, ipc/*) ===\n'
cat > "$TMP/ipc_echo.shimu" <<'EOF'
(if (not (ipc/available?)) (error "expected ipc/available? true"))
(def caps_chk
  (list (try (fs/read "/etc/hosts") (catch _ "fs-denied"))
        (try (proc/run (list "true")) (catch _ "exec-denied"))
        (try (env/get "PATH") (catch _ "env-denied"))
        (try (net/dns "localhost") (catch _ "net-denied"))
        (sys/runtime)))
(ipc/write (str (json/encode caps_chk) "\n"))
(while true
  (let ((ln (ipc/read-line 5000)))
    (if (nil? ln)
      (break)
      (ipc/write (str "ECHO:" ln "\n")))))
(ipc/write "DONE\n")
(def c1 (ipc/close))
(def c2 (ipc/close))
(if (or (not c1) (not c2) (ipc/available?)) (error "close failed"))
(def post_w (try (ipc/write "X\n") (catch _ "closed-w")))
(def post_r (try (ipc/read-line 100) (catch _ "closed-r")))
(if (or (!= post_w "closed-w") (!= post_r "closed-r")) (error "post-close must error"))
EOF

IPC_PARENT_ROUNDTRIP='
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "ipc" true))))
    (let ((fds (get h "ipc_fds"))
          (info (json/parse (proc/ipc-read-line h 5000))))
      (proc/ipc-write h "alpha\nbeta\r\n\ngamma\n")
      (let ((e1 (proc/ipc-read-line h 5000))
            (e2 (proc/ipc-read-line h 5000))
            (e3 (proc/ipc-read-line h 5000))
            (e4 (proc/ipc-read-line h 5000)))
        (let ((hc1 (proc/ipc-close h))
              (hc2 (proc/ipc-close h))
              (pw (try (proc/ipc-write h "after\n") (catch _ "closed-pw")))
              (done (proc/ipc-read-line h 5000))
              (eof (proc/ipc-read-line h 5000))
              (w (proc/wait h 5000)))
          (list fds info e1 e2 e3 e4 hc1 hc2 pw done eof (get w "code")))))))'

IPC_WANT_C='((3 4) ("fs-denied" "exec-denied" "env-denied" "net-denied" "c") "ECHO:alpha" "ECHO:beta" "ECHO:" "ECHO:gamma" true true "closed-pw" "DONE" nil 0)'
IPC_WANT_SH='((3 4) ("fs-denied" "exec-denied" "env-denied" "net-denied" "sh") "ECHO:alpha" "ECHO:beta" "ECHO:" "ECHO:gamma" true true "closed-pw" "DONE" nil 0)'

assert_eq "IPC round-trip C->C under --allow core" \
  "$("$C1" -p "$IPC_PARENT_ROUNDTRIP" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu")" "$IPC_WANT_C"
assert_eq "IPC round-trip C->sh under --allow core" \
  "$("$C1" -p "$IPC_PARENT_ROUNDTRIP" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu")" "$IPC_WANT_SH"
assert_eq "IPC round-trip sh->C under --allow core" \
  "$("$SHIMU" --pure-sh -p "$IPC_PARENT_ROUNDTRIP" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu")" "$IPC_WANT_C"
assert_eq "IPC round-trip sh->sh under --allow core" \
  "$("$SHIMU" --pure-sh -p "$IPC_PARENT_ROUNDTRIP" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu")" "$IPC_WANT_SH"
assert_eq "IPC round-trip auto-delegated shimu child (--ipc-fds survives exec)" \
  "$(SHIMU_NATIVE_BIN="$C1" "$C1" -p "$IPC_PARENT_ROUNDTRIP" -- "$SHIMU" --ipc-fds 3,4 --allow "core" "$TMP/ipc_echo.shimu")" "$IPC_WANT_C"

# inherit_tty:true + ipc:true concurrently (stdout stays clean while IPC exchanges messages)
cat > "$TMP/ipc_tty_child.shimu" <<'EOF'
(println "CHILD_TTY_BEFORE")
(ipc/write "IPC_HELLO\n")
(let ((req (ipc/read-line 5000)))
  (println (str "CHILD_TTY_GOT:" req))
  (ipc/write (str "IPC_ACK:" req "\n")))
(ipc/close)
EOF

IPC_TTY_PARENT='
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "inherit_tty" true "ipc" true))))
    (let ((w_err (try (proc/write h "x") (catch _ "no-write")))
          (r_err (try (proc/read-line h 100) (catch _ "no-read")))
          (c_err (try (proc/close-stdin h) (catch _ "no-close")))
          (m1 (proc/ipc-read-line h 5000)))
      (proc/ipc-write h "BROKER_OK\n")
      (let ((m2 (proc/ipc-read-line h 5000))
            (eof (proc/ipc-read-line h 5000))
            (w (proc/wait h 5000)))
        (println (str "PARENT_IPC:" (json/encode (list (get h "ipc_fds") w_err r_err c_err m1 m2 eof (get w "code")))))))))'

IPC_TTY_WANT='CHILD_TTY_BEFORE
CHILD_TTY_GOT:BROKER_OK
PARENT_IPC:[[3,4],"no-write","no-read","no-close","IPC_HELLO","IPC_ACK:BROKER_OK",null,0]'

assert_eq "IPC inherit_tty:true + ipc:true concurrently (C->C)" \
  "$("$C1" -e "$IPC_TTY_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_child.shimu")" "$IPC_TTY_WANT"
assert_eq "IPC inherit_tty:true + ipc:true concurrently (sh->sh)" \
  "$("$SHIMU" --pure-sh -e "$IPC_TTY_PARENT" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_child.shimu")" "$IPC_TTY_WANT"
assert_eq "IPC inherit_tty:true + ipc:true concurrently (sh->C)" \
  "$("$SHIMU" --pure-sh -e "$IPC_TTY_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_child.shimu")" "$IPC_TTY_WANT"

# inherit_tty:true + ipc:true also passes parent stdin cleanly (both C and SCM_RIGHTS sh)
cat > "$TMP/ipc_tty_stdin.shimu" <<'EOF'
(let ((u (str/trim (io/read-stdin))))
  (println (str "STDOUT:" u))
  (ipc/write (str "IPC:" u "\n"))
  (ipc/close))
EOF
IPC_TTY_STDIN_PARENT='
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "inherit_tty" true "ipc" true))))
    (let ((m (proc/ipc-read-line h 5000))
          (w (proc/wait h 5000)))
      (println (str "PARENT:" m ":" (get w "code"))))))'
IPC_TTY_STDIN_WANT='STDOUT:USER_KEY
PARENT:IPC:USER_KEY:0'
assert_eq "IPC inherit_tty:true stdin passthrough + IPC (C->C)" \
  "$(printf 'USER_KEY\n' | "$C1" -e "$IPC_TTY_STDIN_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_stdin.shimu")" "$IPC_TTY_STDIN_WANT"
assert_eq "IPC inherit_tty:true stdin passthrough + IPC (sh->sh SCM_RIGHTS)" \
  "$(printf 'USER_KEY\n' | "$SHIMU" --pure-sh -e "$IPC_TTY_STDIN_PARENT" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_stdin.shimu")" "$IPC_TTY_STDIN_WANT"

# sys/trap wakes blocking (proc/ipc-read-line h 0) in both C and sh
IPC_TRAP_BLOCK='
(let ((me (sys/pid)))
  (def h (proc/spawn (list "sh" "-c" (str "sleep 0.1; kill -USR1 " me "; exec sleep 5")) (map "ipc" true)))
  (def got nil)
  (sys/trap "USR1" (fn (s) (set! got s) (proc/kill h "KILL")))
  (let ((r (proc/ipc-read-line h 0))
        (w (proc/wait h 5000)))
    (list got r (get w "code"))))'
assert_eq "IPC sys/trap wakes blocking proc/ipc-read-line 0 (c)" "$("$C1" -p "$IPC_TRAP_BLOCK")" '("USR1" nil 137)'
assert_eq "IPC sys/trap wakes blocking proc/ipc-read-line 0 (sh)" "$("$SHIMU" --pure-sh -p "$IPC_TRAP_BLOCK")" '("USR1" nil 137)'

# Pure-sh supervisor reaps orphan child & TMPDIR within ~200ms on parent SIGKILL during ipc-read-line 0
mkdir -p "$TMP/ipc_orph_tmp"
TMPDIR="$TMP/ipc_orph_tmp" "$SHIMU" --pure-sh -e '(let ((h (proc/spawn (list "sleep" "30") (map "ipc" true)))) (proc/ipc-read-line h 0))' &
_ipc_orph_pid=$!
sleep 0.35
kill -KILL "$_ipc_orph_pid" 2>/dev/null || true
wait "$_ipc_orph_pid" 2>/dev/null || true
sleep 0.5
assert_eq "IPC pure-sh supervisor reaps orphan within 200ms on parent SIGKILL" "$(ls -A "$TMP/ipc_orph_tmp" | wc -l | tr -d ' ')" "0"

# Validation guards on proc/spawn options and non-IPC handles
IPC_GUARDS='
(list
  (try (proc/spawn (list "true") (map "inherit_tty" true "stderr" "merge")) (catch e (str/contains? e "mutually exclusive")))
  (try (proc/spawn (list "true") (map "inherit_tty" true "stderr" "null")) (catch e (str/contains? e "mutually exclusive")))
  (let ((h (proc/spawn (list "true"))))
    (let ((has_fds (has? h "ipc_fds"))
          (e1 (try (proc/ipc-write h "x") (catch e (str/contains? e "ipc:true"))))
          (e2 (try (proc/ipc-read-line h 100) (catch e (str/contains? e "ipc:true"))))
          (e3 (try (proc/ipc-close h) (catch e (str/contains? e "ipc:true")))))
      (proc/wait h)
      (list has_fds e1 e2 e3))))'
assert_eq "IPC proc/spawn option & non-IPC handle guards (c)" "$("$C1" -p "$IPC_GUARDS")" '(true true (false true true true))'
assert_eq "IPC proc/spawn option & non-IPC handle guards (sh)" "$("$SHIMU" --pure-sh -p "$IPC_GUARDS")" '(true true (false true true true))'

# timeout-ms = 0 blocking wait + immediate EOF on child exit + short timeout error
cat > "$TMP/ipc_block_child.shimu" <<'EOF'
(sys/sleep 120)
(ipc/write "DELAYED\n")
(let ((w (ipc/read-line 0)))
  (ipc/write (str "WOKE:" w "\n")))
(let ((eof (ipc/read-line 0)))
  (if (nil? eof) (ipc/write "CHILD_EOF\n")))
EOF

IPC_BLOCK_PARENT='
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "ipc" true))))
    (let ((to_err (try (proc/ipc-read-line h 30) (catch e (str/contains? e "timeout"))))
          (d (proc/ipc-read-line h 0)))
      (sys/sleep 60)
      (proc/ipc-write h "PING\n")
      (let ((w1 (proc/ipc-read-line h 0)))
        (proc/ipc-close h)
        (let ((w2 (proc/ipc-read-line h 0))
              (eof (proc/ipc-read-line h 0))
              (rc (get (proc/wait h 5000) "code")))
          (list to_err d w1 w2 eof rc))))))'

assert_eq "IPC timeout=0 blocking + child exit EOF (C->C)" \
  "$("$C1" -p "$IPC_BLOCK_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_block_child.shimu")" \
  '(true "DELAYED" "WOKE:PING" "CHILD_EOF" nil 0)'
assert_eq "IPC timeout=0 blocking + child exit EOF (sh->sh)" \
  "$("$SHIMU" --pure-sh -p "$IPC_BLOCK_PARENT" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_block_child.shimu")" \
  '(true "DELAYED" "WOKE:PING" "CHILD_EOF" nil 0)'

# EPIPE catchable error (parent -> closed child, and child -> closed parent incl. empty-PATH fallback)
cat > "$TMP/ipc_epipe_child.shimu" <<'EOF'
(ipc/write "READY\n")
(ipc/close)
(sys/sleep 300)
EOF

IPC_EPIPE_PARENT='
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "ipc" true))))
    (let ((r (proc/ipc-read-line h 5000))
          (eof (proc/ipc-read-line h 5000))
          (ep (try (proc/ipc-write h "BROKEN\n") (catch e "epipe-caught")))
          (w (proc/wait h 5000)))
      (list r eof ep (get w "code")))))'

assert_eq "IPC parent EPIPE catchable without SIGPIPE death (c)" \
  "$("$C1" -p "$IPC_EPIPE_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_epipe_child.shimu")" \
  '("READY" nil "epipe-caught" 0)'
assert_eq "IPC parent EPIPE catchable without SIGPIPE death (sh)" \
  "$("$SHIMU" --pure-sh -p "$IPC_EPIPE_PARENT" -- "$SHIMU" --pure-sh --allow "core" --ipc-fds 3,4 "$TMP/ipc_epipe_child.shimu")" \
  '("READY" nil "epipe-caught" 0)'

if command -v python3 >/dev/null 2>&1; then
  IPC_CHILD_EPIPE_RES=$(python3 - "$C1" "$SHIMU" "$TMP" <<'PY'
import os, subprocess, sys
c1, shimu, tmp = sys.argv[1], sys.argv[2], sys.argv[3]
code = '(list (ipc/available?) (try (ipc/write "BROKEN\\n") (catch e "epipe-caught")) (ipc/close) (ipc/available?))'
def run_broken(cmd, env=None):
    p2c_r, p2c_w = os.pipe()
    c2p_r, c2p_w = os.pipe()
    os.close(c2p_r)  # close parent read end -> child write triggers EPIPE!
    def setup():
        os.dup2(p2c_r, 3); os.set_inheritable(3, True)
        os.dup2(c2p_w, 4); os.set_inheritable(4, True)
        if p2c_r not in (3, 4): os.close(p2c_r)
        if c2p_w not in (3, 4): os.close(c2p_w)
    try:
        p = subprocess.run(cmd, pass_fds=(3, 4), preexec_fn=setup, capture_output=True, text=True, env=env)
        return (p.returncode, p.stdout.strip())
    finally:
        os.close(p2c_r); os.close(p2c_w); os.close(c2p_w)

r_c = run_broken([c1, "--allow", "core", "--ipc-fds", "3,4", "-p", code])
r_sh = run_broken([shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-p", code])
r_sh_empty = run_broken(["/usr/bin/dash", shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-p", code], env={"PATH": ""})

# Also test empty-PATH pure-sh fs/read (fd 5 fallback) + ipc/* round-trip on fd 3/4
with open(os.path.join(tmp, "ipc_fs_test.txt"), "w") as f:
    f.write("FD5_SAFE_CONTENT")
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
os.write(p2c_w, b"HELLO_EMPTY_PATH\r\n")
os.close(p2c_w)
def setup2():
    os.dup2(p2c_r, 3); os.set_inheritable(3, True)
    os.dup2(c2p_w, 4); os.set_inheritable(4, True)
    if p2c_r not in (3, 4): os.close(p2c_r)
    if c2p_w not in (3, 4): os.close(c2p_w)
fs_code = f'(let ((s (fs/read "{tmp}/ipc_fs_test.txt")) (m (ipc/read-line)) (e (ipc/read-line))) (ipc/write (str s "|" m "|" (nil? e) "\\n")) (ipc/close))'
p2 = subprocess.run(["/usr/bin/dash", shimu, "--pure-sh", "--allow", "fs-read", "--ipc-fds", "3,4", "-e", fs_code],
                    pass_fds=(3, 4), preexec_fn=setup2, capture_output=True, text=True, env={"PATH": ""})
os.close(p2c_r); os.close(c2p_w)
got_ipc = os.read(c2p_r, 4096).decode("utf-8").strip()
os.close(c2p_r)

# Also test C & pure-sh reversed pipe direction rejection (rfd=write-only, wfd=read-only -> exit 2)
r1, w1 = os.pipe()
def setup_rev():
    os.dup2(w1, 3); os.set_inheritable(3, True)
    os.dup2(r1, 4); os.set_inheritable(4, True)
    if r1 not in (3, 4): os.close(r1)
    if w1 not in (3, 4): os.close(w1)
p_rev_c = subprocess.run([c1, "--ipc-fds", "3,4", "-p", "(ipc/available?)"],
                         pass_fds=(3, 4), preexec_fn=setup_rev, capture_output=True, text=True)
p_rev_sh = subprocess.run([shimu, "--pure-sh", "--ipc-fds", "3,4", "-p", "(ipc/available?)"],
                          pass_fds=(3, 4), preexec_fn=setup_rev, capture_output=True, text=True)
os.close(r1); os.close(w1)

print(f"{r_c[0]}:{r_c[1]}||{r_sh[0]}:{r_sh[1]}||{r_sh_empty[0]}:{r_sh_empty[1]}||{p2.returncode}:{got_ipc}||{p_rev_c.returncode}:{p_rev_sh.returncode}")
PY
)
  assert_eq "IPC child EPIPE (C, sh, empty-PATH sh) + fd-5 fs/read safety + reversed-fd reject (C & sh)" \
    "$IPC_CHILD_EPIPE_RES" \
    '0:(true "epipe-caught" true false)||0:(true "epipe-caught" true false)||0:(true "epipe-caught" true false)||0:FD5_SAFE_CONTENT|HELLO_EMPTY_PATH|true||2:2'
fi

# Security rejections: invalid --ipc-fds, <3, r==w, duplicate, closed fds, regular file fd, env-var spoofing
printf 'regfile' > "$TMP/ipc_reg_in.txt"
for bad_spec in "" "3" "3,4,5" "a,b" "03,04" "-3,4" "0,4" "2,4" "3,2" "3,3"; do
  rc_c=0; "$C1" --ipc-fds "$bad_spec" -p '(ipc/available?)' >/dev/null 2>&1 || rc_c=$?
  rc_sh=0; "$SHIMU" --pure-sh --ipc-fds "$bad_spec" -p '(ipc/available?)' >/dev/null 2>&1 || rc_sh=$?
  assert_eq "IPC rejects invalid --ipc-fds '$bad_spec' (c)" "$rc_c" "2"
  assert_eq "IPC rejects invalid --ipc-fds '$bad_spec' (sh)" "$rc_sh" "2"
done
rc_m_c=0; "$C1" --ipc-fds >/dev/null 2>&1 || rc_m_c=$?
rc_m_sh=0; "$SHIMU" --pure-sh --ipc-fds >/dev/null 2>&1 || rc_m_sh=$?
assert_eq "IPC rejects missing --ipc-fds value (c)" "$rc_m_c" "2"
assert_eq "IPC rejects missing --ipc-fds value (sh)" "$rc_m_sh" "2"

rc_cl_c=0; ( exec 7<&- 8<&-; "$C1" --ipc-fds 7,8 -p '(ipc/available?)' ) >/dev/null 2>&1 || rc_cl_c=$?
rc_cl_sh=0; ( exec 7<&- 8<&-; "$SHIMU" --pure-sh --ipc-fds 7,8 -p '(ipc/available?)' ) >/dev/null 2>&1 || rc_cl_sh=$?
assert_eq "IPC rejects closed fds 7,8 (c)" "$rc_cl_c" "2"
assert_eq "IPC rejects closed fds 7,8 (sh)" "$rc_cl_sh" "2"

rc_rf_c=0; "$C1" --ipc-fds 3,4 -p '(ipc/available?)' 3<"$TMP/ipc_reg_in.txt" 4>"$TMP/ipc_reg_out.txt" >/dev/null 2>&1 || rc_rf_c=$?
rc_rf_sh=0; "$SHIMU" --pure-sh --ipc-fds 3,4 -p '(ipc/available?)' 3<"$TMP/ipc_reg_in.txt" 4>"$TMP/ipc_reg_out.txt" >/dev/null 2>&1 || rc_rf_sh=$?
assert_eq "IPC rejects non-FIFO regular file fds (c)" "$rc_rf_c" "2"
assert_eq "IPC rejects non-FIFO regular file fds (sh)" "$rc_rf_sh" "2"

# Duplicate --ipc-fds rejection even with real open pipes
assert_eq "IPC rejects duplicate --ipc-fds (c)" \
  "$("$C1" -p "(let ((h (proc/spawn (list \"$C1\" \"--ipc-fds\" \"3,4\" \"--ipc-fds\" \"3,4\" \"-p\" \"1\") (map \"ipc\" true)))) (get (proc/wait h 5000) \"code\"))")" "2"
assert_eq "IPC rejects duplicate --ipc-fds (sh)" \
  "$("$C1" -p "(let ((h (proc/spawn (list \"$SHIMU\" \"--pure-sh\" \"--ipc-fds\" \"3,4\" \"--ipc-fds\" \"3,4\" \"-p\" \"1\") (map \"ipc\" true)))) (get (proc/wait h 5000) \"code\"))")" "2"

# IPC_* env-var spoofing & no-IPC defaults
IPC_NO_FDS='(list (ipc/available?) (try (ipc/write "x") (catch _ "no-w")) (try (ipc/read-line 100) (catch _ "no-r")) (ipc/close) (ipc/available?))'
assert_eq "IPC_* env spoofing ignored & no-IPC defaults (c)" \
  "$(IPC_AVAIL=1 IPC_RFD=3 IPC_WFD=4 IPC_HAS_FLAG=1 "$C1" --allow "core" -p "$IPC_NO_FDS")" '(false "no-w" "no-r" true false)'
assert_eq "IPC_* env spoofing ignored & no-IPC defaults (sh)" \
  "$(IPC_AVAIL=1 IPC_RFD=3 IPC_WFD=4 IPC_HAS_FLAG=1 "$SHIMU" --pure-sh --allow "core" -p "$IPC_NO_FDS")" '(false "no-w" "no-r" true false)'

# --trace-effects coverage for proc/ipc-*
rm -f "$TMP/ipc_trace_c.jsonl" "$TMP/ipc_trace_sh.jsonl"
"$C1" --trace-effects "$TMP/ipc_trace_c.jsonl" -e "$IPC_PARENT_ROUNDTRIP" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu" >/dev/null
"$SHIMU" --pure-sh --trace-effects "$TMP/ipc_trace_sh.jsonl" -e "$IPC_PARENT_ROUNDTRIP" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu" >/dev/null
assert_contains "IPC --trace-effects logs proc/ipc-write (c)" "$(cat "$TMP/ipc_trace_c.jsonl")" '"fn":"proc/ipc-write","cap":"exec"'
assert_contains "IPC --trace-effects logs proc/ipc-read-line (c)" "$(cat "$TMP/ipc_trace_c.jsonl")" '"fn":"proc/ipc-read-line","cap":"exec"'
assert_contains "IPC --trace-effects logs proc/ipc-close (c)" "$(cat "$TMP/ipc_trace_c.jsonl")" '"fn":"proc/ipc-close","cap":"exec"'
assert_contains "IPC --trace-effects logs proc/ipc-write (sh)" "$(cat "$TMP/ipc_trace_sh.jsonl")" '"fn":"proc/ipc-write","cap":"exec"'
assert_contains "IPC --trace-effects logs proc/ipc-read-line (sh)" "$(cat "$TMP/ipc_trace_sh.jsonl")" '"fn":"proc/ipc-read-line","cap":"exec"'
assert_contains "IPC --trace-effects logs proc/ipc-close (sh)" "$(cat "$TMP/ipc_trace_sh.jsonl")" '"fn":"proc/ipc-close","cap":"exec"'

# SHIMU_GC_STRESS=1 stress test on IPC suite (both parent and child!)
assert_eq "IPC C->C round-trip survives SHIMU_GC_STRESS=1" \
  "$(SHIMU_GC_STRESS=1 "$C1" -p "$IPC_PARENT_ROUNDTRIP" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_echo.shimu")" "$IPC_WANT_C"
assert_eq "IPC inherit_tty:true + ipc:true survives SHIMU_GC_STRESS=1" \
  "$(SHIMU_GC_STRESS=1 "$C1" -e "$IPC_TTY_PARENT" -- "$C1" --allow "core" --ipc-fds 3,4 "$TMP/ipc_tty_child.shimu")" "$IPC_TTY_WANT"

# Hardening audit regressions (P1-1..P1-6, P2-1..P2-3)
if command -v python3 >/dev/null 2>&1; then
  IPC_AUDIT_RES=$(python3 - "$C1" "$SHIMU" "$TMP" <<'PY'
import fcntl, os, signal, subprocess, sys, threading, time
c1, shimu, tmp = sys.argv[1], sys.argv[2], sys.argv[3]

# P1-1: NUL flood >4 MiB + oversized 'A' line both rejected AND stream recovers to NEXT\n (C & sh parent + C & sh child)
flood_script = os.path.join(tmp, "ipc_flood.py")
with open(flood_script, "w") as f:
    f.write("""import os, sys
mode = sys.argv[1]
chunk = (b"\\x00" if mode == "nul" else b"A") * 65536
for _ in range(65):  # 4,259,840 bytes > 4 MiB
    os.write(4, chunk)
os.write(4, b"\\nRECOVERED_" + mode.encode() + b"\\n")
os.close(4)
""")
parent_flood_code = '''
(let ((argv (sys/args)))
  (let ((h (proc/spawn argv (map "ipc" true))))
    (let ((e1 (try (proc/ipc-read-line h 5000) (catch e (str/contains? e "4 MiB"))))
          (ok (proc/ipc-read-line h 5000))
          (eof (proc/ipc-read-line h 5000))
          (w (proc/wait h 5000)))
      (list e1 ok eof (get w "code")))))'''
for lbl, pcmd in [("c", [c1]), ("sh", [shimu, "--pure-sh"])]:
    for mode in ("nul", "big"):
        r = subprocess.run(pcmd + ["-p", parent_flood_code, "--", sys.executable, flood_script, mode],
                           capture_output=True, text=True, timeout=30)
        want = f'(true "RECOVERED_{mode}" nil 0)'
        assert r.returncode == 0 and r.stdout.strip() == want, f"P1-1 parent {lbl}/{mode}: rc={r.returncode} out={r.stdout!r} err={r.stderr!r}"

child_flood_code = '''
(let ((e1 (try (ipc/read-line 5000) (catch e (str/contains? e "4 MiB"))))
      (ok (ipc/read-line 5000))
      (eof (ipc/read-line 5000)))
  (ipc/write (str (json/encode (list e1 ok eof)) "\\n"))
  (ipc/close))'''
for lbl, ccmd in [("c", [c1]), ("sh", [shimu, "--pure-sh"])]:
    for mode in ("nul", "big"):
        p2c_r, p2c_w = os.pipe()
        c2p_r, c2p_w = os.pipe()
        def prep():
            os.dup2(p2c_r, 3); os.set_inheritable(3, True)
            os.dup2(c2p_w, 4); os.set_inheritable(4, True)
            if p2c_r not in (3, 4): os.close(p2c_r)
            if c2p_w not in (3, 4): os.close(c2p_w)
        p = subprocess.Popen(ccmd + ["--allow", "core", "--ipc-fds", "3,4", "-e", child_flood_code],
                             pass_fds=(3, 4), preexec_fn=prep, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        os.close(p2c_r); os.close(c2p_w)
        def feeder(wfd=p2c_w, m=mode):
            chunk = (b"\x00" if m == "nul" else b"A") * 65536
            try:
                for _ in range(65):
                    os.write(wfd, chunk)
                os.write(wfd, b"\nRECOVERED_" + m.encode() + b"\n")
            finally:
                os.close(wfd)
        t = threading.Thread(target=feeder); t.start()
        out_b = b""
        while True:
            d = os.read(c2p_r, 4096)
            if not d: break
            out_b += d
        os.close(c2p_r); t.join(); p.wait(timeout=30)
        want = f'[true,"RECOVERED_{mode}",null]'
        assert p.returncode == 0 and out_b.decode().strip() == want, f"P1-1 child {lbl}/{mode}: rc={p.returncode} out={out_b!r} err={p.stderr.read()!r}"

# P1-3: Pure-sh --ipc-fds 8,9 and 4,3 relocated to 3,4 so io/read-stdin + sys/trap (uses fd 9) never clobbers IPC
for r_in, w_in in [(8, 9), (4, 3)]:
    p2c_r, p2c_w = os.pipe()
    c2p_r, c2p_w = os.pipe()
    os.write(p2c_w, b"PING_RELOC\n")
    os.close(p2c_w)
    def prep_reloc(rin=r_in, win=w_in, rr=p2c_r, ww=c2p_w):
        lr = fcntl.fcntl(rr, fcntl.F_DUPFD, 10)
        lw = fcntl.fcntl(ww, fcntl.F_DUPFD, 10)
        os.close(rr); os.close(ww)
        os.dup2(lr, rin); os.set_inheritable(rin, True)
        os.dup2(lw, win); os.set_inheritable(win, True)
        os.close(lr); os.close(lw)
    reloc_code = '(sys/trap "USR1" (fn (s) nil)) (let ((st (str/trim (io/read-stdin))) (m (ipc/read-line 5000))) (ipc/write (str st ":" m "\\n")) (ipc/close))'
    p = subprocess.run([shimu, "--pure-sh", "--allow", "core", "--ipc-fds", f"{r_in},{w_in}", "-e", reloc_code],
                       input="STDIN_OK\n", pass_fds=(r_in, w_in), preexec_fn=prep_reloc,
                       capture_output=True, text=True, timeout=15)
    os.close(p2c_r); os.close(c2p_w)
    got = os.read(c2p_r, 4096).decode().strip()
    os.close(c2p_r)
    assert p.returncode == 0 and got == "STDIN_OK:PING_RELOC", f"P1-3 ({r_in},{w_in}): rc={p.returncode} got={got!r} err={p.stderr!r}"

# P1-4: C proc/spawn child closes extra non-CLOEXEC inherited fd 7 + pure-sh mcp/serve closes IPC fds in background filter
lr, lw = os.pipe()
def prep_leak():
    os.dup2(lw, 7); os.set_inheritable(7, True)
    if lw != 7: os.close(lw)
leak_code = '(let ((h (proc/spawn (list "sh" "-c" "if ( : >&7 ) 2>/dev/null; then echo LEAKED; else echo CLEAN; fi") (map "ipc" true)))) (let ((l (proc/read-line h 5000))) (proc/wait h 5000) l))'
p_leak = subprocess.run([c1, "-p", leak_code], pass_fds=(7,), preexec_fn=prep_leak, capture_output=True, text=True, timeout=15)
os.close(lr); os.close(lw)
assert p_leak.returncode == 0 and p_leak.stdout.strip() == '"CLEAN"', f"P1-4 C extra fd leak: rc={p_leak.returncode} out={p_leak.stdout!r}"

# Pure-sh mcp/serve child with IPC delivers immediate EOF on exit (background python3 filter does not pin fd 4)
mcp_code = '(let ((h (proc/spawn (list (nth (sys/args) 0) "--pure-sh" "--ipc-fds" "3,4" "-e" "(ipc/write \\"PRE\\n\\") (mcp/serve (map)) (ipc/write \\"POST\\n\\") (ipc/close)") (map "ipc" true)))) (proc/close-stdin h) (let ((a (proc/ipc-read-line h 5000)) (b (proc/ipc-read-line h 5000)) (c (proc/ipc-read-line h 5000)) (w (proc/wait h 5000))) (list a b c (get w "code"))))'
p_mcp = subprocess.run([c1, "-p", mcp_code, "--", shimu], capture_output=True, text=True, timeout=15)
assert p_mcp.returncode == 0 and p_mcp.stdout.strip() == '("PRE" "POST" nil 0)', f"P1-4 sh mcp/serve: rc={p_mcp.returncode} out={p_mcp.stdout!r} err={p_mcp.stderr!r}"

# P1-5: SIGINT to entire process group does NOT kill pure-sh supervisor during inherit_tty:true + ipc:true
sigint_child = os.path.join(tmp, "ipc_sigint_child.shimu")
with open(sigint_child, "w") as f:
    f.write('(def got false)\n(sys/trap "INT" (fn (s) (set! got true)))\n(ipc/write "ARMED\\n")\n(let ((m (ipc/read-line 5000))) (ipc/write (str "DONE:" got ":" m "\\n")) (ipc/close))\n')
sigint_parent = f'''
(def pgot false)
(sys/trap "INT" (fn (s) (set! pgot true)))
(let ((h (proc/spawn (list "{c1}" "--allow" "core" "--ipc-fds" "3,4" "{sigint_child}") (map "inherit_tty" true "ipc" true))))
  (let ((a (proc/ipc-read-line h 5000)))
    (println (str "PARENT_ARMED:" a))
    (sys/sleep 300)
    (proc/ipc-write h "GO\\n")
    (let ((d (proc/ipc-read-line h 5000))
          (w (proc/wait h 5000)))
      (println (str "RES:" pgot ":" d ":" (get w "code"))))))'''
p_sg = subprocess.Popen([shimu, "--pure-sh", "-e", sigint_parent],
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, start_new_session=True)
armed_ln = p_sg.stdout.readline().strip()
assert armed_ln == "PARENT_ARMED:ARMED", f"P1-5 armed={armed_ln!r}"
os.killpg(p_sg.pid, signal.SIGINT)
rest_out, rest_err = p_sg.communicate(timeout=15)
assert p_sg.returncode == 0 and "RES:true:DONE:true:GO:0" in rest_out, f"P1-5: rc={p_sg.returncode} out={rest_out!r} err={rest_err!r}"

# P1-6 + P2-2: Pure-sh chunked 200KB read + pipelined follow-up + partial bytes preserved across USR1 + empty-PATH trap ipc/close error
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
def prep_big():
    os.dup2(p2c_r, 3); os.set_inheritable(3, True)
    os.dup2(c2p_w, 4); os.set_inheritable(4, True)
    if p2c_r not in (3, 4): os.close(p2c_r)
    if c2p_w not in (3, 4): os.close(c2p_w)
big_code = '(let ((a (ipc/read-line 5000)) (b (ipc/read-line 5000))) (ipc/write (str (str/len a) ":" b "\\n")) (ipc/close))'
p_big = subprocess.Popen([shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-e", big_code],
                         pass_fds=(3, 4), preexec_fn=prep_big, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
os.close(p2c_r); os.close(c2p_w)
def feed_big():
    os.write(p2c_w, b"X" * 200000 + b"\nPIPE_NEXT\n")
    os.close(p2c_w)
tb = threading.Thread(target=feed_big); tb.start()
got_big = os.read(c2p_r, 4096).decode().strip()
os.close(c2p_r); tb.join(); p_big.wait(timeout=15)
assert p_big.returncode == 0 and got_big == "200000:PIPE_NEXT", f"P2-2 big chunk: rc={p_big.returncode} got={got_big!r}"

# P1-6 partial line preserved across USR1 trap in pure-sh
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
def prep_part():
    os.dup2(p2c_r, 3); os.set_inheritable(3, True)
    os.dup2(c2p_w, 4); os.set_inheritable(4, True)
    if p2c_r not in (3, 4): os.close(p2c_r)
    if c2p_w not in (3, 4): os.close(c2p_w)
part_code = '(def sgot false) (sys/trap "USR1" (fn (s) (set! sgot true))) (ipc/write "RDY\\n") (let ((l (ipc/read-line 5000))) (ipc/write (str sgot ":" l "\\n")) (ipc/close))'
p_part = subprocess.Popen([shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-e", part_code],
                          pass_fds=(3, 4), preexec_fn=prep_part, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
os.close(p2c_r); os.close(c2p_w)
rdy = os.read(c2p_r, 64)
assert b"RDY" in rdy
os.write(p2c_w, b"PART_")
time.sleep(0.2)
os.kill(p_part.pid, signal.SIGUSR1)
time.sleep(0.2)
os.write(p2c_w, b"REST\n")
os.close(p2c_w)
got_part = b""
while True:
    d = os.read(c2p_r, 4096)
    if not d: break
    got_part += d
os.close(c2p_r); p_part.wait(timeout=15)
assert p_part.returncode == 0 and got_part.decode().strip() == "true:PART_REST", f"P1-6 partial: rc={p_part.returncode} got={got_part!r}"

# P1-6 empty-PATH fallback: trap calls (ipc/close) -> ipc/read-line errors instead of nil
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
def prep_ec():
    os.dup2(p2c_r, 3); os.set_inheritable(3, True)
    os.dup2(c2p_w, 4); os.set_inheritable(4, True)
    if p2c_r not in (3, 4): os.close(p2c_r)
    if c2p_w not in (3, 4): os.close(c2p_w)
ec_code = '(sys/trap "USR1" (fn (s) (ipc/close))) (ipc/write "ARM\\n") (println (try (ipc/read-line) (catch e (if (str/contains? e "not available") "CLOSED_ERR" e))))'
p_ec = subprocess.Popen(["/usr/bin/dash", shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-e", ec_code],
                        pass_fds=(3, 4), preexec_fn=prep_ec, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env={"PATH": ""})
os.close(p2c_r); os.close(c2p_w)
assert b"ARM" in os.read(c2p_r, 64)
time.sleep(0.15)
os.kill(p_ec.pid, signal.SIGUSR1)
ec_out, ec_err = p_ec.communicate(timeout=15)
os.close(p2c_w); os.close(c2p_r)
assert p_ec.returncode == 0 and ec_out.strip() == "CLOSED_ERR" and ec_err.strip() == "", f"P1-6/R2-3 empty-PATH trap close: rc={p_ec.returncode} out={ec_out!r} err={ec_err!r}"

# R2-1: ipc_close_fd_sh must NOT redirect stderr to /dev/null (after --ipc-fds 8,9, proc/run, and ipc/close)
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
def prep_stderr_chk(rr=p2c_r, ww=c2p_w):
    lr = fcntl.fcntl(rr, fcntl.F_DUPFD, 10)
    lw = fcntl.fcntl(ww, fcntl.F_DUPFD, 10)
    os.close(rr); os.close(ww)
    os.dup2(lr, 8); os.set_inheritable(8, True)
    os.dup2(lw, 9); os.set_inheritable(9, True)
    os.close(lr); os.close(lw)
stderr_code = '(eprintln "STDERR_BEFORE") (let ((r (proc/run (list "sh" "-c" "echo SUB_ERR >&2")))) (eprintln (str "PROC_ERR:" (str/trim (get r "err"))))) (ipc/close) (eprintln "STDERR_AFTER")'
p_se = subprocess.run([shimu, "--pure-sh", "--ipc-fds", "8,9", "-e", stderr_code],
                      pass_fds=(8, 9), preexec_fn=prep_stderr_chk, capture_output=True, text=True, timeout=15)
os.close(p2c_r); os.close(p2c_w); os.close(c2p_r); os.close(c2p_w)
assert p_se.returncode == 0 and p_se.stderr.splitlines() == ["STDERR_BEFORE", "PROC_ERR:SUB_ERR", "STDERR_AFTER"], f"R2-1 stderr clobber: rc={p_se.returncode} err={p_se.stderr!r}"

# R2-2: Pure-sh ipc/read-line preserves SIG_IGN (sys/trap "INT" "ignore" does not error timeout on SIGINT)
p2c_r, p2c_w = os.pipe()
c2p_r, c2p_w = os.pipe()
def prep_ign(rr=p2c_r, ww=c2p_w):
    os.dup2(rr, 3); os.set_inheritable(3, True)
    os.dup2(ww, 4); os.set_inheritable(4, True)
    if rr not in (3, 4): os.close(rr)
    if ww not in (3, 4): os.close(ww)
ign_code = '(sys/trap "INT" "ignore") (ipc/write "IGN_RDY\\n") (let ((l (ipc/read-line 0))) (ipc/write (str "GOT:" l "\\n")) (ipc/close))'
p_ign = subprocess.Popen([shimu, "--pure-sh", "--allow", "core", "--ipc-fds", "3,4", "-e", ign_code],
                         pass_fds=(3, 4), preexec_fn=prep_ign, stdout=subprocess.PIPE, stderr=subprocess.PIPE, start_new_session=True)
os.close(p2c_r); os.close(c2p_w)
assert b"IGN_RDY" in os.read(c2p_r, 64)
time.sleep(0.15)
os.killpg(p_ign.pid, signal.SIGINT)
time.sleep(0.15)
os.write(p2c_w, b"STILL_ALIVE\n")
os.close(p2c_w)
got_ign = b""
while True:
    d = os.read(c2p_r, 4096)
    if not d: break
    got_ign += d
os.close(c2p_r); p_ign.wait(timeout=15)
assert p_ign.returncode == 0 and got_ign.decode().strip() == "GOT:STILL_ALIVE", f"R2-2 SIG_IGN: rc={p_ign.returncode} got={got_ign!r} err={p_ign.stderr.read()!r}"

# R2-4: C poll() with to_ms > 0 + sys/trap wakes promptly on USR1 and still honors full deadline
r2_4_code = '''
(let ((me (sys/pid)))
  (def h (proc/spawn (list "sh" "-c" (str "sleep 0.08; kill -USR1 " me "; exec sleep 5")) (map "ipc" true)))
  (def hit false)
  (sys/trap "USR1" (fn (s) (set! hit true) (proc/kill h "KILL")))
  (let ((r (proc/ipc-read-line h 5000))
        (w (proc/wait h 5000)))
    (def h2 (proc/spawn (list "sleep" "5") (map "ipc" true)))
    (let ((to (try (proc/ipc-read-line h2 250) (catch e (str/contains? e "timeout")))))
      (proc/kill h2 "KILL") (proc/wait h2 5000)
      (list hit r (get w "code") to))))'''
p_r24 = subprocess.run([c1, "-p", r2_4_code], capture_output=True, text=True, timeout=15)
assert p_r24.returncode == 0 and p_r24.stdout.strip() == '(true nil 137 true)', f"R2-4 C poll to_ms>0 trap: rc={p_r24.returncode} out={p_r24.stdout!r} err={p_r24.stderr!r}"

# P2-1: O_NONBLOCK wfd with to_ms=0 handles 256 KB write without EAGAIN failure (C & sh)
for lbl, ccmd in [("c", [c1]), ("sh", [shimu, "--pure-sh"])]:
    p2c_r, p2c_w = os.pipe()
    c2p_r, c2p_w = os.pipe()
    os.set_blocking(c2p_w, False)
    def prep_nb(rr=p2c_r, ww=c2p_w):
        os.dup2(rr, 3); os.set_inheritable(3, True)
        os.dup2(ww, 4); os.set_inheritable(4, True)
        if rr not in (3, 4): os.close(rr)
        if ww not in (3, 4): os.close(ww)
    nb_code = '(ipc/write (str (str/repeat "B" 262144) "\\n")) (ipc/close)'
    p_nb = subprocess.Popen(ccmd + ["--allow", "core", "--ipc-fds", "3,4", "-e", nb_code],
                            pass_fds=(3, 4), preexec_fn=prep_nb, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    os.close(p2c_r); os.close(p2c_w); os.close(c2p_w)
    got_nb = bytearray()
    while True:
        d = os.read(c2p_r, 8192)
        if not d: break
        got_nb.extend(d)
    os.close(c2p_r); p_nb.wait(timeout=15)
    assert p_nb.returncode == 0 and len(got_nb) == 262145, f"P2-1 nonblock {lbl}: rc={p_nb.returncode} len={len(got_nb)} err={p_nb.stderr.read()!r}"

print("IPC_AUDIT_REGRESSIONS_OK")
PY
)
  assert_eq "IPC hardening audit regressions (P1-1..P1-6, P2-1..P2-3)" "$IPC_AUDIT_RES" "IPC_AUDIT_REGRESSIONS_OK"
fi

# Release-hardening regressions: stale lock reclaim, python3 -I isolation, --spec --brief caps, fortune, ext, cross-origin redirect auth strip
c_lk_dir="$TMP/c_stale_lock_test"
mkdir -p "$c_lk_dir/stale.lock"
printf '999999 - 0\n' > "$c_lk_dir/stale.lock/owner"
assert_eq "fs/with-lock reclaims dead-PID lock (c)" \
  "$("$C1" -e "(println (fs/with-lock \"$c_lk_dir/stale.lock\" (fn () \"ok-c\") 1000))")" "ok-c"
mkdir -p "$c_lk_dir/stale_sh.lock"
printf '999999 - 0\n' > "$c_lk_dir/stale_sh.lock/owner"
assert_eq "fs/with-lock reclaims dead-PID lock (sh)" \
  "$("$SHIMU" --pure-sh -e "(println (fs/with-lock \"$c_lk_dir/stale_sh.lock\" (fn () \"ok-sh\") 1000))")" "ok-sh"

assert_contains "--spec --brief includes caps (c)" "$("$C1" --spec --brief)" '"caps":{'
assert_contains "--spec --brief includes caps (sh)" "$("$SHIMU" --pure-sh --spec --brief)" '"caps":{'

assert_eq "shimu -x fortune --count" "$(SHIMU_NATIVE_BIN="$C1" "$DIR/shimu" -x fortune --count)" "30"
assert_contains "shimu -x fortune --index 0 --json" "$(SHIMU_NATIVE_BIN="$C1" "$DIR/shimu" -x fortune --index 0 --json)" '"index":0'
assert_eq "fortune library does not export _FORTUNES" \
  "$(SHIMU_NATIVE_BIN="$C1" "$DIR/shimu" -e '(import "base/lib/fortune.shimu" "f") (println (try (do f/_FORTUNES "LEAKED") (catch _ "HIDDEN")))')" "HIDDEN"
assert_contains "shimu -x ext list works" "$(SHIMU_NATIVE_BIN="$C1" "$DIR/shimu" -x ext list)" "ai/ces"

if command -v python3 >/dev/null 2>&1; then
  py_iso_dir="$TMP/py_iso_cwd"
  mkdir -p "$py_iso_dir"
  printf 'raise SystemExit("HIJACKED_BY_CWD")\n' > "$py_iso_dir/json.py"
  assert_eq "python3 -I resists CWD json.py hijack (sh)" \
    "$(cd "$py_iso_dir" && "$SHIMU" --pure-sh -e '(println (json/encode (map "ok" 1)))')" '{"ok":1}'
  HTTP_REDIR_RES=$(python3 - "$C1" "$SHIMU" <<'PY'
import http.server, socketserver, subprocess, sys, threading
c1, shimu = sys.argv[1], sys.argv[2]
seen = []
class TargetH(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        seen.append((self.headers.get("Authorization"), self.headers.get("Cookie"), self.headers.get("X-Custom")))
        self.send_response(200); self.end_headers(); self.wfile.write(b"TARGET_OK")
    def log_message(self, *a): pass
s2 = socketserver.TCPServer(("127.0.0.1", 0), TargetH)
p2 = s2.server_address[1]
class RedirH(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(302)
        self.send_header("Location", f"http://127.0.0.1:{p2}/dest")
        self.end_headers()
    def log_message(self, *a): pass
s1 = socketserver.TCPServer(("127.0.0.1", 0), RedirH)
p1 = s1.server_address[1]
t1 = threading.Thread(target=s1.serve_forever, daemon=True); t1.start()
t2 = threading.Thread(target=s2.serve_forever, daemon=True); t2.start()
expr = f'(println (get (http/req (map "url" "http://127.0.0.1:{p1}/start" "headers" (map "Authorization" "Bearer SECRET" "Cookie" "sid=1" "X-Custom" "keep"))) "body"))'
try:
    for cmd in ([c1, "-e", expr], [shimu, "--pure-sh", "-e", expr]):
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=15)
        assert r.returncode == 0 and r.stdout.strip() == "TARGET_OK", f"cmd={cmd} rc={r.returncode} out={r.stdout!r} err={r.stderr!r}"
    assert len(seen) == 2, f"seen={seen}"
    for auth, cookie, xcus in seen:
        assert auth is None and cookie is None and xcus == "keep", f"leaked headers: {seen}"
    print("CROSS_ORIGIN_AUTH_STRIP_OK")
finally:
    s1.shutdown(); s2.shutdown(); s1.server_close(); s2.server_close()
PY
)
  assert_eq "http/req strips Authorization/Cookie on cross-origin redirect (c+sh)" "$HTTP_REDIR_RES" "CROSS_ORIGIN_AUTH_STRIP_OK"
fi

if command -v node >/dev/null 2>&1; then
  assert_contains "src/tools/sync_audit.js C/sh/JS runtime & doc sync audit" \
    "$(SHIMU_NATIVE_BIN="$C1" node "$DIR/src/tools/sync_audit.js")" "FAILED=0"
  assert_contains "src/tools/test_web_parity.mjs JS engine == native C engine" \
    "$(SHIMU_NATIVE_BIN="$C1" node "$DIR/src/tools/test_web_parity.mjs" 2>&1)" "FAILED=0"
fi

printf '\n========================================\n'
printf 'PASSED: %d  FAILED: %d\n' "$PASS" "$FAIL"
printf '========================================\n'
[ "$FAIL" -eq 0 ]
