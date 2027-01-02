#!/bin/sh
# tests/test_noexec.sh — Proves shivm degrades cleanly under read-only / noexec / stripped environments!
set -eu
set -f

DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$DIR"

# Ensure build/fib_lisp.svm exists
if [ ! -f build/fib_lisp.svm ]; then
  sh genesis.sh >/dev/null
fi

RO_DIR="/tmp/shivm-ro-test-$$"
SEALED_AWK="/tmp/shivm-sealed-awk-$$"
SEALED_SH="/tmp/shivm-sealed-sh-$$"
trap 'chmod -R u+w "$RO_DIR" 2>/dev/null || true; rm -rf "$RO_DIR" "$SEALED_AWK" "$SEALED_SH"' EXIT

mkdir -p "$RO_DIR" "$SEALED_AWK" "$SEALED_SH"
chmod 555 "$RO_DIR"  # Read-only cache directory (cannot write or chmod +x!)

echo "=== Test 1: Normal auto mode selects native elf ==="
c1=$(sh shivm --print-carrier)
echo "  auto selected: $c1"
[ "$c1" = "elf" ] || { echo "FAIL: expected elf, got $c1"; exit 1; }

echo "=== Test 2: Read-only cache dir (no write/chmod+x) auto-degrades to awk ==="
c2=$(sh shivm --cache-dir "$RO_DIR" --print-carrier)
echo "  read-only cache selected: $c2"
[ "$c2" = "awk" ] || { echo "FAIL: expected awk, got $c2"; exit 1; }
out2=$(sh shivm --cache-dir "$RO_DIR" build/fib_lisp.svm)
out_ref=$(./build/shivm-native build/fib_lisp.svm)
[ "$out2" = "$out_ref" ] || { echo "FAIL: read-only output mismatch"; exit 1; }

echo "=== Test 3: Simulated noexec (SHIVM_NOEXEC=1) auto-degrades to awk ==="
c3=$(SHIVM_NOEXEC=1 sh shivm --print-carrier)
echo "  noexec selected: $c3"
[ "$c3" = "awk" ] || { echo "FAIL: expected awk, got $c3"; exit 1; }

echo "=== Test 4: Read-only + ZERO cc/node + ONLY dash + awk ==="
ln -s /usr/bin/dash "$SEALED_AWK/sh"
ln -s "$(command -v awk)" "$SEALED_AWK/awk"
for t in uname mkdir dirname; do ln -s "$(command -v "$t")" "$SEALED_AWK/$t"; done
c4=$(PATH="$SEALED_AWK" sh shivm --cache-dir "$RO_DIR" --print-carrier)
out4=$(PATH="$SEALED_AWK" sh shivm --cache-dir "$RO_DIR" build/fib_lisp.svm)
echo "  noexec+awk-only selected: $c4"
[ "$c4" = "awk" ] && [ "$out4" = "$out_ref" ] || { echo "FAIL: sealed awk test"; exit 1; }

echo "=== Test 5: Read-only + ZERO cc/awk/node — pure POSIX dash bedrock ONLY ==="
ln -s /usr/bin/dash "$SEALED_SH/sh"
for t in uname mkdir dirname od; do ln -s "$(command -v "$t")" "$SEALED_SH/$t"; done
c5=$(PATH="$SEALED_SH" sh shivm --cache-dir "$RO_DIR" --print-carrier)
out5=$(PATH="$SEALED_SH" sh shivm --cache-dir "$RO_DIR" build/fib_lisp.svm)
echo "  bedrock-only selected: $c5"
[ "$c5" = "sh" ] && [ "$out5" = "$out_ref" ] || { echo "FAIL: bedrock sh test"; exit 1; }

echo "ALL NOEXEC / READ-ONLY / DEGRADATION TESTS PASSED!"
