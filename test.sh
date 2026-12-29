#!/bin/sh
# Every check that needs no trackpad and no recordings.  Made-up writing only, in a copy, so your own practice files are never touched.
# ./test.sh        the five parts do not depend on each other, so they run side by side, each with a time limit
set -e
SRC=$(cd "$(dirname "$0")" && pwd); D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; cd "$SRC"
cp -R *.m *.h build.sh train "$D/"; cd "$D"; mkdir practice
./build.sh
strokes() { "$D/PencilPad" --selftest self.png > s.out; cat s.out
  [ "$(grep -c 'strokes=1 .*false_ink=0' s.out)" = 3 ] || { echo "FAIL: stroke test"; return 1; }
  awk -F'worst_error=' '/worst_error/ && $2>.05 {bad=1} END {exit bad}' s.out || { echo "FAIL: stroke error too large"; return 1; }; }
options() { "$D/PencilPad" --alonetest alone.csv > a.out; cat a.out; grep -q 'lost 0, finished yes' a.out || { echo "FAIL: recording steps lost"; return 1; }
  "$D/PencilPad" --alone2test alone2.csv > a2.out; tail -1 a2.out; grep -q 'alone2 problems 0' a2.out || { echo "FAIL: second no-finger recording"; return 1; }
  python3 train/alone.py --selftest > n.out 2>&1 || { tail -20 n.out; echo "FAIL: judge of no-finger recordings"; return 1; }; tail -1 n.out
  if "$D/PencilPad" --no-such-option > u.out 2>&1; then echo "FAIL: an unknown option was accepted"; return 1; fi; grep -q 'unknown option' u.out || { echo "FAIL: unknown option not reported"; return 1; }; }
words() { WORDS=1 "$D/PencilPad" --learntest words.csv > w.out; cat w.out; grep -q 'problems 0' w.out || { echo "FAIL: word practice"; return 1; }; }
reader() { "$D/PencilPad" --learntest practice/session-1.csv > l.out; cat l.out; grep -q 'problems 0' l.out || { echo "FAIL: practice mode"; return 1; }
  "$D/PencilPad" --inktest practice/session-1.csv > i.out; cat i.out; grep -q 'items without ink 0' i.out || { echo "FAIL: ink lost"; return 1; }
  sh train/prepare.sh 1 && (cd train && python3 export.py 1 ens=1 sim=40 per=20 junk=200 epochs=3 && python3 parity.py 1) || return 1; }
app() { "$D/PencilPad" --apptest > p.out; cat p.out; grep -q 'problems 0' p.out || { echo "FAIL: app checks"; return 1; }; }
export OMP_NUM_THREADS=2 VECLIB_MAXIMUM_THREADS=2   # leave the Mac usable while this runs
for p in strokes options words app reader; do ( b=$(date +%s); r=0; $p > $p.log 2>&1 || r=1; echo "$p: $((r)) $(($(date +%s)-b))s" > $p.end ) & done
n=0; while [ "$(ls ./*.end 2>/dev/null | wc -l)" -lt 5 ] && [ $n -lt ${LIMIT:-240} ]; do sleep 1; n=$((n+1)); done
bad=0; for p in strokes options words app reader; do echo "== $p ($(cat $p.end 2>/dev/null || echo 'did not finish'))"; cat $p.log; grep -q "^$p: 0 " $p.end 2>/dev/null || bad=1; done
if [ $bad = 1 ]; then pkill -P $$ 2>/dev/null; pkill -f "$D/PencilPad" 2>/dev/null; echo "FAIL: see above"; exit 1; fi
./build.sh; [ -f PencilPad.app/Contents/Resources/model.bin ] || { echo "FAIL: reader not in the app"; exit 1; }
echo "all checks passed"
