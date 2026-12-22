#!/bin/bash
# Overhead experiment runner (logging ON vs OFF).
#
# usage (run from anywhere):  bash logger/run_bench.sh
#
# Boots xv6 with CPUS=1 and CPUS=3, runs "schedbench" in each, saves the raw
# output to logger/results/bench_cpus<N>.txt, and collects every run into
# logger/results/overhead.csv.
#
# RUNS = runs per mode (use an even number), TARGET = ticks per run.
# Override like this:  RUNS=6 TARGET=300 bash logger/run_bench.sh

RUNS=${RUNS:-4}
TARGET=${TARGET:-200}
BOOT_WAIT=5

# Time needed: 2 modes * RUNS * TARGET ticks (0.1 s each), plus a safety margin.
RUN_WAIT=$(( 2 * RUNS * TARGET / 10 * 13 / 10 + 30 ))
LIMIT=$(( BOOT_WAIT + RUN_WAIT + 2 ))

cd "$(dirname "$0")/.." || exit 1
mkdir -p logger/results

echo "Building xv6 ..."
if ! make kernel/kernel fs.img > /tmp/xv6_build.log 2>&1; then
  echo "BUILD FAILED. Last lines of the build log:"
  tail -15 /tmp/xv6_build.log
  exit 1
fi

echo "cpus,mode,run,ticks,dispatches" > logger/results/overhead.csv

for cpus in 1 3; do
  out="logger/results/bench_cpus${cpus}.txt"
  echo "=== schedbench $RUNS $TARGET with CPUS=$cpus (about ${RUN_WAIT}s) ==="
  (sleep $BOOT_WAIT; echo "schedbench $RUNS $TARGET"; sleep $RUN_WAIT) \
    | timeout $LIMIT make CPUS=$cpus qemu 2>&1 \
    | tr -d '\r' > "$out"

  # Show the summary and add the raw runs to overhead.csv.
  grep -E "^schedbench:|^logging|^dispatches|^difference|^RESULT" "$out"
  grep -E "^CSV,(on|off)," "$out" | sed "s/^CSV,/${cpus},/" \
    >> logger/results/overhead.csv
done

echo "Raw runs saved in logger/results/overhead.csv"