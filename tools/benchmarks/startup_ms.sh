#!/usr/bin/env bash
# T7/T8: startup time benchmark — run N times, print per-run ms and average.
# Usage: ./startup_ms.sh [N] [exe] [args...]
N=${1:-5}; shift
EXE=${1:-./tc_phase0.exe}; shift
total=0
for i in $(seq 1 "$N"); do
  s=$(date +%s%N)
  "$EXE" "$@" >/dev/null 2>&1
  e=$(date +%s%N)
  ms=$(( (e-s)/1000000 ))
  echo "run $i: $ms ms"
  total=$(( total + ms ))
done
echo "avg: $(( total / N )) ms"
