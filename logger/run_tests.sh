#!/bin/bash
# Reproducible test runner for the xv6 scheduling timeline logger.
#
# usage (run from anywhere):  bash logger/run_tests.sh
#
# For CPUS=1 and CPUS=3 it boots xv6 in QEMU, types each test program at
# the shell prompt, and saves everything xv6 prints to logger/tests/.
# If a run needs longer, increase BOOT_WAIT or RUN_WAIT below.

BOOT_WAIT=5    # seconds to wait for xv6 to boot before typing the command
RUN_WAIT=8     # seconds to let the test program run
# QEMU never exits by itself, so each boot is stopped after this many seconds:
LIMIT=$((BOOT_WAIT + RUN_WAIT + 2))

# Always work from the repo root, even if started from another folder.
cd "$(dirname "$0")/.." || exit 1
mkdir -p logger/tests

# Build once up front so build time does not eat into the waits.
echo "Building xv6 ..."
if ! make kernel/kernel fs.img > /tmp/xv6_build.log 2>&1; then
  echo "BUILD FAILED. Last lines of the build log:"
  tail -15 /tmp/xv6_build.log
  exit 1
fi

for cpus in 1 3; do
  for t in schedtest1 schedtest2 schedinvalid; do
    out="logger/tests/${t}_cpus${cpus}.txt"
    echo "=== $t with CPUS=$cpus ==="
    (sleep $BOOT_WAIT; echo "$t"; sleep $RUN_WAIT) \
      | timeout $LIMIT make CPUS=$cpus qemu 2>&1 \
      | tr -d '\r' | tee "$out" \
      | grep -E "PASS|FAIL|passed|PASSED|FAILED"

    # One-line verdict for this run.
    if grep -q "FAIL" "$out"; then
      echo "--> $t CPUS=$cpus: FAIL"
    elif grep -q "PASS" "$out"; then
      echo "--> $t CPUS=$cpus: PASS"
    else
      echo "--> $t CPUS=$cpus: NO RESULT (program missing or too slow?)"
    fi
  done
done

echo "Outputs saved in logger/tests/"