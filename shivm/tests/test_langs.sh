#!/bin/sh
# tests/test_langs.sh — Focused regression tests for upgraded peer languages,
# error diagnostics, browser ESM carrier, and --carrier=aot / --carrier=wasm launcher modes.
set -eu
set -f

DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$DIR"

if [ ! -x build/shivm-native ]; then sh genesis.sh >/dev/null; fi
TDIR="build/tlangs"
rm -rf "$TDIR" && mkdir -p "$TDIR"

echo "=== [1/5] Shimu-Lisp upgraded forms (not/and/or, bitwise, rd/wr, mem-size, putc) ==="
cat > "$TDIR/lisp_feat.lisp" <<'EOF'
(defn main ()
  (let ((x 0))
    (if (and (= 1 1) (not (= 2 3)))
        (set! x 10)
        (set! x 99))
    (if (or (= 0 1) (= 2 2))
        (set! x (+ x 5))
        0)
    (print x)
    (print (& 255 15))
    (print (| 16 3))
    (print (^ 15 6))
    (print (<< 1 10))
    (print (>> 1024 3))
    (wr8 8192 65)
    (wr32 8200 123456789)
    (putc (rd8 8192))
    (putc 10)
    (print (rd32 8200))
    (print (mem-size))))
EOF
./build/shivm-native build/lisp_cc.svm "$TDIR/lisp_feat.lisp" "$TDIR/lisp_feat.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/lisp_feat.sva" "$TDIR/lisp_feat.svm"
./build/shivm-native "$TDIR/lisp_feat.svm" > "$TDIR/lisp_feat.out"
cat > "$TDIR/lisp_feat.exp" <<'EOF'
15
15
19
9
1024
128
A
123456789
16777216
EOF
diff -u "$TDIR/lisp_feat.exp" "$TDIR/lisp_feat.out"
echo "  PASS: Shimu-Lisp upgraded forms"

echo "=== [2/5] C89 real for-step, nested for, return-in-for, char literals ==="
cat > "$TDIR/c89_for.c" <<'EOF'
int find_pair(int target) {
  for (int i = 1; i <= 5; i = i + 1) {
    for (int j = 1; j <= 5; j = j + 1) {
      if (i * 10 + j == target) return i + j;
    }
  }
  return -1;
}
int main() {
  int s = 0;
  for (int i = 1; i <= 10; i = i + 1) {
    s = s + i;
  }
  putc('O'); putc('K'); putc('\n');
  print(s);
  print(find_pair(34));
  print(find_pair(99));
  return 0;
}
EOF
./build/shivm-native build/c89_cc.svm "$TDIR/c89_for.c" "$TDIR/c89_for.sva" langs/lang_rt.sva
./build/shivm-native build/svasm1.svm "$TDIR/c89_for.sva" "$TDIR/c89_for.svm"
./build/shivm-native "$TDIR/c89_for.svm" > "$TDIR/c89_for.out"
cat > "$TDIR/c89_for.exp" <<'EOF'
OK
55
7
-1
EOF
diff -u "$TDIR/c89_for.exp" "$TDIR/c89_for.out"
echo "  PASS: C89 real for-loop (with step, nesting, early return) + char literals"

echo "=== [3/5] Error diagnostics (PEG line:col + svasm line & duplicate label) ==="
printf '(defn bad (\n  BROKEN\n' > "$TDIR/bad.lisp"
set +e
./build/shivm-native build/lisp_cc.svm "$TDIR/bad.lisp" "$TDIR/bad.sva" langs/lang_rt.sva 2> "$TDIR/peg.err"
_rc1=$?
printf 'dup:\n  PUSH 0 HALT\ndup:\n  PUSH 0 HALT\n' > "$TDIR/dup.sva"
./build/shivm-native build/svasm1.svm "$TDIR/dup.sva" "$TDIR/dup.svm" 2> "$TDIR/svasm.err"
_rc2=$?
set -e
[ "$_rc1" -ne 0 ] && grep -q 'PEG ERR at ' "$TDIR/peg.err"
[ "$_rc2" -ne 0 ] && grep -q 'SVASM ERR L' "$TDIR/svasm.err"
echo "  PASS: PEG furthest-cursor line:col & svasm duplicate-label diagnostics"

echo "=== [4/5] Launcher --carrier=aot and --carrier=wasm modes ==="
./shivm --carrier=aot build/multisyntax.svm > "$TDIR/l_aot.out"
diff -u build/exp_multi.txt "$TDIR/l_aot.out"
if command -v node >/dev/null 2>&1; then
  ./shivm --carrier=wasm build/multisyntax.svm > "$TDIR/l_wasm.out"
  diff -u build/exp_multi.txt "$TDIR/l_wasm.out"
fi
echo "  PASS: launcher --carrier=aot and --carrier=wasm"

echo "=== [5/5] Browser ES Module carrier + examples/browser_demo.html snippet ==="
if command -v node >/dev/null 2>&1; then
  node --input-type=module -e '
    import fs from "fs";
    import { runSvmInMemory, runWasmInMemory } from "./carriers/shivm_browser.js";
    const html = fs.readFileSync("examples/browser_demo.html", "utf8");
    const m = html.match(/<textarea id="src">([\s\S]*?)<\/textarea>/);
    if (!m) throw new Error("missing textarea");
    const r0 = runSvmInMemory(m[1]);
    if (r0.rc !== 0 || r0.stdout !== "shivm!\n") throw new Error("browser_demo snippet mismatch: " + JSON.stringify(r0));
    const svm = fs.readFileSync("build/fib_lisp.svm", "utf8");
    const wasm = fs.readFileSync("build/fib_lisp.wasm");
    const r1 = runSvmInMemory(svm);
    const r2 = await runWasmInMemory(wasm);
    if (r1.rc !== 0 || r2.rc !== 0 || r1.stdout !== r2.stdout) throw new Error("browser SVM vs WASM mismatch");
  '
  echo "  PASS: carriers/shivm_browser.js ESM + browser_demo.html snippet"
fi

echo "ALL LANGUAGE & LAUNCHER TESTS PASSED!"
