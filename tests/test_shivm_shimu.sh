#!/bin/sh
# End-to-end verification suite for Shimu running on shivm/0 (pure-core + POSIX SYS 8 host + WASM/Browser SYS 8 host)
set -eu

DIR=$(cd "$(dirname "$0")/.." && pwd)
TMP=$(umask 077 && mktemp -d "${TMPDIR:-/tmp}/shimu_shivm_test.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

echo "=== [1/4] Build shimu.svm via Stage-2 (--target shivm) ==="
"$DIR/build.sh" --shivm "$TMP/shimu.svm"

echo "=== [2/4] Bare zero-cc shivm ELF (zero SYS 8 host): pure-core + ERE + gzip + GFX + in-process C99->WASM32 ==="
cat > "$TMP/core.shimu" <<'EOF'
(let ((ok 0))
  (defn chk (name a b)
    (if (= a b) (set! ok (+ ok 1))
      (do (eprintln "FAIL:" name "got" a "want" b) (sys/exit 1))))
  (defn fact (n) (if (<= n 1) 1 (* n (fact (- n 1)))))
  (chk "runtime" (sys/runtime) "shivm")
  (chk "fact" (fact 12) 479001600)
  (chk "isqrt" (math/isqrt 144) 12)
  (let ((m (json/parse "{\"a\":[1,2,3],\"b\":\"hi\"}")))
    (chk "json" (get m "b") "hi")
    (chk "json-len" (len (get m "a")) 3))
  (chk "re-match" (re/match? "^[a-z]+-[0-9]{2,4}$" "foo-123") true)
  (chk "re-nomatch" (re/match? "^[a-z]+$" "foo123") false)
  (chk "re-find-all" (re/find-all "[a-z]+-[0-9]+" "a-1 b-22 c-333") (list "a-1" "b-22" "c-333"))
  (chk "re-replace" (re/replace "[0-9]+" "X" "a1b22c333") "aXbXcX")
  (chk "sha256" (hash/sha256 "hello") "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824")
  (chk "b64" (b64/decode (b64/encode "living silicon")) "living silicon")
  (let ((gz (gzip/compress-bytes (str/to-bytes "hello shivm world!"))))
    (chk "gzip" (str/from-bytes (gzip/decompress-bytes gz)) "hello shivm world!"))
  (let ((fb (gfx/fb 16 16)))
    (gfx/clear fb 0x112233FF)
    (gfx/rect fb 2 2 8 8 0xFF0000FF)
    (chk "gfx-px" (gfx/get-pixel fb 4 4) 0xFF0000FF)
    (gfx/fb-free fb))
  (let ((wb (cc/compile "int add(int a, int b) { return a + b; }" (map "target" "wasm32" "preamble" false "c99" true))))
    (chk "cc-wasm-magic" (bytes/starts-with? wb (list 0 97 115 109 1 0 0 0)) true))
  (let ((f (nth (sys/args) 0)))
    (fs/write f "roundtrip")
    (fs/append f "-ok")
    (chk "fs-exists" (fs/exists? f) true)
    (chk "fs-read" (fs/read f) "roundtrip-ok"))
  (println "PASS bare-elf:" ok "checks"))
EOF
"$DIR/shivm/shivm" --carrier=elf "$TMP/shimu.svm" "$TMP/core.shimu" "$TMP/rw.txt"

echo "=== [3/4] Native C99 POSIX SYS 8 host (shimu-vm): proc/run, env, fs, clock, CSPRNG, DNS ==="
cc -O2 -Wall -DSHIVM_HOST_OP "$DIR/shivm/core/shivm.c" "$DIR/src/host/shimu_host_posix.c" -o "$TMP/shimu-vm"
cat > "$TMP/host_os.shimu" <<'EOF'
(let ((ok 0) (td (nth (sys/args) 0)))
  (defn chk (name a b)
    (if (= a b) (set! ok (+ ok 1))
      (do (eprintln "FAIL:" name "got" a "want" b) (sys/exit 1))))
  (chk "runtime" (sys/runtime) "shivm")
  (chk "caps-exec" (sys/cap? "exec") true)
  (chk "caps-net" (sys/cap? "net") true)
  (chk "env-path" (> (len (or (env/get "PATH") "")) 0) true)
  (chk "env-all" (> (len (or (get (env/all) "PATH") "")) 0) true)
  (chk "time-now" (> (sys/time) 1700000000) true)
  (chk "csprng" (len (crypto/random-bytes 16)) 16)
  (fs/mkdir td)
  (chk "fs-dir" (fs/dir? td) true)
  (fs/write (path/join td "a.txt") "hello")
  (chk "fs-stat" (get (fs/stat (path/join td "a.txt")) "size") 5)
  (chk "fs-list" (fs/list td) (list "a.txt"))
  (fs/mv (path/join td "a.txt") (path/join td "b.txt"))
  (chk "fs-mv" (fs/read (path/join td "b.txt")) "hello")
  (fs/rm td)
  (chk "fs-rm" (fs/exists? td) false)
  (chk "cwd" (str/starts-with? (sys/cwd) "/") true)
  (let ((pr (proc/run (list "sh" "-c" "cat; echo ERR>&2; echo $FOO_BAR")
                      (map "stdin" "STDIN_OK\n" "env" (map "FOO_BAR" "ENV_OK")))))
    (chk "proc-code" (get pr "code") 0)
    (chk "proc-out" (get pr "out") "STDIN_OK\nENV_OK\n")
    (chk "proc-err" (get pr "err") "ERR\n"))
  (chk "net-dns" (> (len (net/dns "localhost")) 0) true)
  (println "PASS posix-host:" ok "checks"))
EOF
"$TMP/shimu-vm" "$TMP/shimu.svm" "$TMP/host_os.shimu" "$TMP/subdir"

if command -v node >/dev/null 2>&1; then
  echo "=== [4/4] Browser/Node WASM + src/host/shimu_host_js.mjs (VFS, env, host/call, Canvas present) ==="
  "$DIR/shivm/build/shivm-native" "$DIR/shivm/build/gen_wasm32.svm" "$TMP/shimu.svm" "$TMP/shimu_vm.wasm"
  node --input-type=module - "$DIR" "$TMP/shimu_vm.wasm" <<'EOF'
import fs from "fs";
import path from "path";
import { pathToFileURL } from "url";

const [dir, wasmPath] = process.argv.slice(2);
const { runWasmInMemory } = await import(pathToFileURL(path.join(dir, "shivm/carriers/shivm_browser.js")).href);
const { createShimuHostOp } = await import(pathToFileURL(path.join(dir, "src/host/shimu_host_js.mjs")).href);

const wasmBytes = fs.readFileSync(wasmPath);
let presented = null;
const hostOp = createShimuHostOp({
  env: { BROWSER_KEY: "from-js-host" },
  onPresent: (winId, rgba, w, h) => { presented = { winId, w, h, px0: rgba[0], px1: rgba[1], px2: rgba[2], px3: rgba[3] }; },
  onHostCall: (port, cmd, argJson) => ({ ok: true, data: JSON.stringify({ echo: [port, cmd, JSON.parse(argJson)] }) }),
});

const script = `
  (fs/mkdir "/work")
  (fs/write "/work/note.txt" "vfs-ok")
  (let ((w (gfx/open 4 4 (map "backend" "browser" "title" "demo")))
        (fb (gfx/fb 4 4)))
    (gfx/clear fb 0x123456FF)
    (gfx/present w fb)
    (gfx/close w)
    (gfx/fb-free fb))
  (println (sys/os) (env/get "BROWSER_KEY") (fs/list "/work") (fs/read "/work/note.txt") (host/call "kv" "ping" (map "x" 7)))
`;
const r = await runWasmInMemory(wasmBytes, { args: ["-e", script], hostOp });
if (r.rc !== 0) { console.error("WASM FAIL:", r.stderr); process.exit(1); }
const want = 'web from-js-host ("note.txt") vfs-ok {"echo": ("kv" "ping" {"x": 7})}';
if (r.stdout.trim() !== want) { console.error("STDOUT MISMATCH:", r.stdout); process.exit(1); }
if (!presented || presented.w !== 4 || presented.px0 !== 0x12 || presented.px1 !== 0x34 || presented.px2 !== 0x56 || presented.px3 !== 0xff) {
  console.error("PRESENT MISMATCH:", presented); process.exit(1);
}
console.log("PASS browser-wasm-host: VFS + env + host/call + Canvas RGBA present!");
EOF
fi

echo "ALL SHIMU-ON-SHIVM TESTS PASSED!"
