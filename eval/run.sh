#!/bin/sh
# Scores the ink the current code makes. Builds in a temporary copy, never touches the trackpad, only reads copies of recordings.
#   eval/run.sh                          score this code on the tuning strokes and the recordings
#   eval/run.sh --name mine              same, kept as eval/results/mine.json
#   eval/run.sh compare current mine     what changed between two results, and whether it is more than chance
#   eval/run.sh --held --name mine       the held-out strokes: only for a finished change, every use is counted
#   eval/run.sh prove                    shows the scores can be trusted: known faults, two bad builds, same numbers twice
#   eval/run.sh costs                    what each source of error costs
#   eval/run.sh fit                      set the simulator from the recordings again (changes every score)
# --src DIR scores another copy of the code (it needs no scoring code of its own); the result is named after the folder unless --name is given.
# --full makes four times as many strokes, for small differences. Compare only results made the same way.
# Results and fitted numbers stay in eval/results and eval/private, which git ignores.
EVAL_FROM=$PWD; export EVAL_FROM; cd "$(dirname "$0")" && exec env PYTHONDONTWRITEBYTECODE=1 PYTHONHASHSEED=0 OMP_NUM_THREADS=1 python3 run.py "$@"
