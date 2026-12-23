// Test 2 (boundary): buffer limits and overflow behaviour of the scheduling log.
// Expected policy: a full ring overwrites the OLDEST entry and counts it in
// 'dropped'. The log always holds the newest NSCHEDLOG dispatches.
#include "kernel/types.h"
#include "kernel/schedlog.h"
#include "user/user.h"

static struct schedevent buf[NSCHEDLOG];
static struct schedevent mid[NSCHEDLOG];
static struct schedevent first10[10];
static struct schedevent after[NSCHEDLOG];
static int fails;

static void
check(char *name, int expected, int actual)
{
  int ok = (expected == actual);
  printf("%s: expected %d, actual %d: %s\n", name, expected, actual,
         ok ? "PASS" : "FAIL");
  if (!ok)
    fails++;
}

// One fork + exit + wait: guarantees several scheduler dispatches.
static void
churn(void)
{
  int pid = fork();
  if (pid == 0)
    exit(0);
  wait(0);
}

int
main(void)
{
  int i, n, nmid, n10, nafter, gaps;
  uint midfirst = 0, lastseq;

  printf("schedtest2: NSCHEDLOG = %d\n", NSCHEDLOG);

  // Phase 1: fill past capacity. Take a snapshot early (log not yet full)
  // so we can prove the oldest event is later overwritten.
  sched_log_clear();
  for (i = 0; i < 10; i++)
    churn();
  nmid = sched_log_get(mid, NSCHEDLOG);
  if (nmid > 0)
    midfirst = mid[0].seq;

  for (i = 0; i < 1000 && sched_log_dropped() == 0; i++)
    churn();

  n = sched_log_get(buf, NSCHEDLOG);
  int dropped = sched_log_dropped();
  n10 = sched_log_get(first10, 10);

  check("early snapshot not empty (count > 0)", 1, nmid > 0);
  check("full log returns exactly NSCHEDLOG entries", NSCHEDLOG, n);
  check("overflow happened (dropped > 0)", 1, dropped > 0);

  gaps = 0;
  for (i = 1; i < n; i++)
    if (buf[i].seq != buf[i - 1].seq + 1)
      gaps++;
  check("retained entries are contiguous in seq (gaps)", 0, gaps);
  check("oldest event was overwritten (first seq moved forward)", 1,
        nmid > 0 && buf[0].seq > midfirst);

  // Partial read: max smaller than count returns max entries, oldest first.
  check("get(max=10) returns 10 entries", 10, n10);
  gaps = 0;
  for (i = 1; i < n10; i++)
    if (first10[i].seq != first10[i - 1].seq + 1)
      gaps++;
  check("get(max=10) entries are contiguous (gaps)", 0, gaps);
  check("get(max=10) returns the oldest retained, not the newest", 1,
        first10[0].seq < buf[n - 1].seq - 100);

  // Phase 2: clear empties the log and resets dropped, but seq keeps counting.
  lastseq = buf[n - 1].seq;
  sched_log_clear();
  churn();
  nafter = sched_log_get(after, NSCHEDLOG);
  check("after clear: dropped reset to 0", 0, sched_log_dropped());
  check("after clear: log nearly empty (count < 20)", 1, nafter < 20);
  check("after clear: seq continues (not reset)", 1,
        nafter > 0 && after[0].seq > lastseq);

  // Phase 3: logging disabled records nothing; re-enabling resumes.
  sched_log_clear();
  sched_log_enable(0);
  for (i = 0; i < 5; i++)
    churn();
  nafter = sched_log_get(after, NSCHEDLOG);
  check("logging disabled: no events recorded", 0, nafter);
  sched_log_enable(1);
  churn();
  nafter = sched_log_get(after, NSCHEDLOG);
  check("logging re-enabled: events recorded again", 1, nafter > 0);

  printf("schedtest2: %s\n", fails ? "FAILED" : "ALL PASSED");
  exit(fails ? 1 : 0);
}
