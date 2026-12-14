#!/bin/sh
# Gets recorded practice sessions and the word list ready for training.  ./prepare.sh 1 2
set -e
cd "$(dirname "$0")/.."; mkdir -p data/fix data/words
[ $# -gt 0 ] || { echo "which sessions? for example: train/prepare.sh 1 2"; exit 1; }
if [ ! -s data/words/english.txt ]; then
  echo "getting the English word list (hermitdave/FrequencyWords, CC BY-SA 4.0)"
  curl -fsSL https://raw.githubusercontent.com/hermitdave/FrequencyWords/master/content/2018/en/en_50k.txt -o data/words/en_50k.txt
  clang -fobjc-arc -w train/spell.m -framework Cocoa -o data/words/spell
  data/words/spell < data/words/en_50k.txt > data/words/english.tmp && mv data/words/english.tmp data/words/english.txt
fi
for s in "$@"; do
  [ ! -e "data/fix/s$s.csv" ] || { echo "data/fix/s$s.csv is there already, left alone"; continue; }
  ./PencilPad --strokes "practice/session-$s.csv" > "data/fix/s$s.tmp"
  HC=0 TC=0 TURN=0 ./PencilPad --strokes "practice/session-$s.csv" > "data/fix/s$s-notrim.csv"   # the same strokes before their ends are trimmed
  mv "data/fix/s$s.tmp" "data/fix/s$s.csv"; echo "session $s ready: $(cut -d, -f1 "data/fix/s$s.csv" | sort -u | wc -l | tr -d ' ') items"
done
