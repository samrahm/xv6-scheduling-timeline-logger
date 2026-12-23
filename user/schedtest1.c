// schedtest1: Test 1 (normal operation) for the scheduling timeline logger.
//
// Clears the log, runs 3 CPU-bound children, then reads the log and checks
// it. Every check prints: name, expected, actual, PASS or FAIL.

#include "kernel/types.h"
#include "kernel/schedlog.h"
#include "user/user.h"

#define NCHILD 3
#define WORK   100000000 // busy-loop length: small enough for < 128 dispatches

static int fails;

static void
check(char *name, int expected, int actual)
{
  printf("%s: expected %d, actual %d: %s\n", name, expected, actual,
         expected == actual ? "PASS" : "FAIL");
  if (expected != actual)
    fails++;
}

// A fixed busy loop. 'volatile' stops the compiler from deleting it.
static void
busy(void)
{
  volatile int x = 0;
  int i;

  for (i = 0; i < WORK; i++)
    x = x + i;
}

int
main(void)
{
  static struct schedevent buf[NSCHEDLOG];
  int kids[NCHILD];
  int i, j, n, dropped;

  sched_log_enable(1); // make sure logging is on
  sched_log_clear();   // step 1: start with an empty log

  // Step 2: fork 3 CPU-bound children; each runs the busy loop and exits.
  for (i = 0; i < NCHILD; i++) {
    int pid = fork();
    if (pid < 0) {
      printf("schedtest1: fork failed\n");
      exit(1);
    }
    if (pid == 0) {
      busy();
      exit(0);
    }
    kids[i] = pid;
  }
  for (i = 0; i < NCHILD; i++)
    wait(0);

  // Step 3 and 4: read the dropped count and the log.
  dropped = sched_log_dropped();
  n = sched_log_get(buf, NSCHEDLOG);
  if (n < 0) {
    printf("schedtest1: sched_log_get failed\n");
    exit(1);
  }

  printf("schedtest1: log has %d events\n", n);
  check("no overflow (dropped == 0)", 0, dropped);
  check("log is not empty (count > 0)", 1, n > 0);

  // seq must be strictly increasing; tick must never go down.
  int seq_bad = 0, tick_bad = 0;
  for (i = 1; i < n; i++) {
    if (buf[i].seq <= buf[i - 1].seq)
      seq_bad++;
    if (buf[i].tick < buf[i - 1].tick)
      tick_bad++;
  }
  check("seq strictly increasing (violations)", 0, seq_bad);
  check("tick never decreases (violations)", 0, tick_bad);

  // How many events does each child have? Which CPUs were used?
  int found = 0;
  int cpu_used[8];
  int ncpu_used = 0;
  for (j = 0; j < 8; j++)
    cpu_used[j] = 0;
  for (j = 0; j < NCHILD; j++) {
    int count = 0;
    for (i = 0; i < n; i++) {
      if (buf[i].pid == kids[j]) {
        count++;
        if (buf[i].cpu >= 0 && buf[i].cpu < 8 && cpu_used[buf[i].cpu] == 0) {
          cpu_used[buf[i].cpu] = 1;
          ncpu_used++;
        }
      }
    }
    if (count > 0)
      found++;
    printf("  child pid %d: %d dispatches\n", kids[j], count);
  }
  check("all 3 child pids appear in log", NCHILD, found);

  // Round-robin check. Look only at the children's events, in seq order,
  // and count "runs" = groups of consecutive dispatches of the same pid.
  // 3 solid blocks (AAAA BBBB CCCC) would be exactly 3 runs.
  int runs = 0, last = -1, total = 0;
  for (i = 0; i < n; i++) {
    for (j = 0; j < NCHILD; j++) {
      if (buf[i].pid == kids[j]) {
        total++;
        if (buf[i].pid != last)
          runs++;
        last = buf[i].pid;
      }
    }
  }
  printf("  children dispatches=%d, runs=%d, CPUs used by children=%d\n", total,
         runs, ncpu_used);
  if (ncpu_used == 1)
    check("round-robin interleave (runs > 3)", 1, runs > NCHILD);
  else
    printf("round-robin check: skipped (children ran on %d CPUs; "
           "use make CPUS=1 qemu)\n",
           ncpu_used);

  printf("schedtest1: %s\n", fails ? "FAILED" : "ALL PASSED");
  exit(fails ? 1 : 0);
}