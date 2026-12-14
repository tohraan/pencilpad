#!/bin/sh
# Every check that needs no trackpad and no recordings.  Made-up writing only, in a copy, so your own practice files are never touched.
# ./test.sh        under a minute
set -e
SRC=$(cd "$(dirname "$0")" && pwd); D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; cd "$SRC"
cp -R *.m *.h build.sh train "$D/"; cd "$D"; mkdir practice
./build.sh
echo "== strokes"; ./PencilPad --selftest self.png | tee out
[ "$(grep -c 'strokes=1 .*false_ink=0' out)" = 3 ] || { echo "FAIL: stroke test"; exit 1; }
awk -F'worst_error=' '/worst_error/ && $2>.05 {bad=1} END {exit bad}' out || { echo "FAIL: stroke error too large"; exit 1; }
echo "== practice mode"; ./PencilPad --learntest practice/session-1.csv | tee out; grep -q 'problems 0' out || { echo "FAIL: practice mode"; exit 1; }
WORDS=1 ./PencilPad --learntest words.csv | tee out; grep -q 'problems 0' out || { echo "FAIL: word practice"; exit 1; }
echo "== ink"; ./PencilPad --inktest practice/session-1.csv | tee out; grep -q 'items without ink 0' out || { echo "FAIL: ink lost"; exit 1; }
echo "== train a tiny reader, then compare app and trainer"; sh train/prepare.sh 1
cd train; python3 export.py 1 ens=1 sim=40 per=20 junk=200 epochs=3; python3 parity.py 1; cd ..
./build.sh; [ -f PencilPad.app/Contents/Resources/model.bin ] || { echo "FAIL: reader not in the app"; exit 1; }
echo "all checks passed"
