// schedbench: overhead experiment for the scheduling timeline logger.
//
// usage: schedbench [runs] [target_ticks]     (defaults: 4 runs, 200 ticks)
// Use an even number of runs so ON and OFF each go first equally often.
//
// The workload: 3 children, each running the same fixed busy loop; the
// parent waits for all of them and times the whole thing with uptime().
// We run it with logging ON and logging OFF, swapping which goes first
// each time, so slow drift in the machine affects both modes equally.
//
// First a short trial run measures how fast this machine is, and the loop
// length is chosen so that one run takes about target_ticks ticks. After
// that the loop length is FIXED for every run.
//
// Output: one "CSV,mode,run,ticks,dispatches" line per run, then a summary.

#include "kernel/types.h"
#include "kernel/schedlog.h"
#include "user/user.h"

#define NCHILD     3
#define MAXRUNS    10
#define TRIAL_WORK 300000000 // loop length of the calibration trial

// A fixed busy loop. 'volatile' stops the compiler from deleting it.
static void
busy(uint64 work)
{
  volatile uint64 x = 0;
  uint64 i;

  for (i = 0; i < work; i++)
    x = x + i;
}

// Run the whole workload once. Returns the elapsed time in ticks.
static int
run_workload(uint64 work)
{
  int start, i;

  start = uptime();
  for (i = 0; i < NCHILD; i++) {
    int pid = fork();
    if (pid < 0) {
      printf("schedbench: fork failed\n");
      exit(1);
    }
    if (pid == 0) {
      busy(work);
      exit(0);
    }
  }
  for (i = 0; i < NCHILD; i++)
    wait(0);
  return uptime() - start;
}

// seq number of the newest event in the log, or -1 if the log is empty.
static int
newest_seq(void)
{
  static struct schedevent buf[NSCHEDLOG];
  int n;

  n = sched_log_get(buf, NSCHEDLOG);
  if (n <= 0)
    return -1;
  return buf[n - 1].seq;
}

// Print x100 (a number multiplied by 100) as a decimal like 12.34.
static void
print_x100(int x100)
{
  if (x100 < 0) {
    printf("-");
    x100 = -x100;
  }
  printf("%d.%d%d", x100 / 100, (x100 / 10) % 10, x100 % 10);
}

// Sum, min and max of a[0..n-1].
static void
stats(int *a, int n, int *sum, int *min, int *max)
{
  int i;

  *sum = 0;
  *min = a[0];
  *max = a[0];
  for (i = 0; i < n; i++) {
    *sum += a[i];
    if (a[i] < *min)
      *min = a[i];
    if (a[i] > *max)
      *max = a[i];
  }
}

int
main(int argc, char *argv[])
{
  int runs = 4, target = 200;
  int on_ticks[MAXRUNS], off_ticks[MAXRUNS], on_disp[MAXRUNS];
  int r, k, trial;
  uint64 work;

  if (argc > 1)
    runs = atoi(argv[1]);
  if (argc > 2)
    target = atoi(argv[2]);
  if (runs < 1)
    runs = 1;
  if (runs > MAXRUNS)
    runs = MAXRUNS;
  if (target < 10)
    target = 10;

  // Calibration trial (logging off). Also warms things up.
  sched_log_enable(0);
  trial = run_workload(TRIAL_WORK);
  if (trial < 1)
    trial = 1;
  work = (uint64)TRIAL_WORK * target / trial;
  printf("schedbench: trial took %d ticks; loop length per child = %lu\n",
         trial, work);
  printf("schedbench: %d runs each, target about %d ticks per run\n", runs,
         target);
  printf("CSV,mode,run,ticks,dispatches\n");

  for (r = 0; r < runs; r++) {
    // Alternate which mode goes first (ON,OFF then OFF,ON then ON,OFF ...).
    // The first run of a pair tends to be a little slower, so always putting
    // the same mode first would unfairly penalise it.
    for (k = 0; k < 2; k++) {
      int do_on = ((r % 2 == 0) == (k == 0));

      if (do_on) {
        int before, after;
        sched_log_enable(1);
        before = newest_seq();
        on_ticks[r] = run_workload(work);
        after = newest_seq();
        // dispatches during the run = newest seq after - newest seq before
        on_disp[r] = (before >= 0 && after >= 0) ? after - before : 0;
        printf("CSV,on,%d,%d,%d\n", r + 1, on_ticks[r], on_disp[r]);
      } else {
        sched_log_enable(0);
        off_ticks[r] = run_workload(work);
        printf("CSV,off,%d,%d,0\n", r + 1, off_ticks[r]);
      }
    }
  }
  sched_log_enable(1); // always leave logging on

  // ---- summary ----
  int on_sum, on_min, on_max, off_sum, off_min, off_max, d_sum, d_min, d_max;
  stats(on_ticks, runs, &on_sum, &on_min, &on_max);
  stats(off_ticks, runs, &off_sum, &off_min, &off_max);
  stats(on_disp, runs, &d_sum, &d_min, &d_max);

  int on_mean100 = on_sum * 100 / runs;
  int off_mean100 = off_sum * 100 / runs;
  int disp_mean = d_sum / runs;

  printf("\nlogging ON : mean ");
  print_x100(on_mean100);
  printf(" ticks, min %d, max %d\n", on_min, on_max);
  printf("logging OFF: mean ");
  print_x100(off_mean100);
  printf(" ticks, min %d, max %d\n", off_min, off_max);
  printf("dispatches per run (logging on): mean %d, min %d, max %d\n",
         disp_mean, d_min, d_max);

  int diff100 = on_mean100 - off_mean100;
  printf("difference ON - OFF: ");
  print_x100(diff100);
  printf(" ticks\n");

  // Do the ON and OFF ranges overlap? If so we cannot tell them apart.
  int overlap = (on_min <= off_max) && (off_min <= on_max);
  if (overlap || diff100 <= 0 || disp_mean <= 0) {
    printf("RESULT: difference is within timing noise; "
           "cost per dispatch cannot be measured this way.\n");
  } else {
    // 1 tick is about 100000 microseconds (timer = 1000000 time units).
    int total_us = diff100 * 1000; // diff100/100 ticks * 100000 us
    printf("RESULT: estimated cost per dispatch = %d us "
           "(%d us extra over %d dispatches)\n",
           total_us / disp_mean, total_us, disp_mean);
  }
  exit(0);
}