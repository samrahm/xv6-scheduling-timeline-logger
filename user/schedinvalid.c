#include "kernel/types.h"
#include "kernel/schedlog.h"
#include "user/user.h"

static int fails = 0;
static struct schedevent buf[NSCHEDLOG];

static void
check(char *name, int got, int want)
{
  printf("%s: expected %d, got %d -> %s\n", name, want, got,
         got == want ? "PASS" : "FAIL");
  if (got != want)
    fails++;
}

int
main(void)
{
  // make sure the log is not empty
  int pid = fork();
  if (pid == 0)
    exit(0);
  wait(0);

  printf("== valid calls ==\n");
  check("max=1 returns 1 entry", sched_log_get(buf, 1), 1);
  int n = sched_log_get(buf, NSCHEDLOG);
  check("max=128 returns 1..128 entries", n >= 1 && n <= NSCHEDLOG, 1);

  printf("== invalid input ==\n");
  check("null pointer", sched_log_get(0, 10), -1);
  check("unmapped address 0x80000000",
        sched_log_get((struct schedevent *)0x80000000, 10), -1);
  check("address beyond user space",
        sched_log_get((struct schedevent *)0x4000000000L, 10), -1);
  check("max = 0", sched_log_get(buf, 0), -1);
  check("max negative (-1)", sched_log_get(buf, -1), -1);
  check("max too large (129)", sched_log_get(buf, NSCHEDLOG + 1), -1);
  check("max huge (1000000)", sched_log_get(buf, 1000000), -1);

  printf("== clear ==\n");
  check("sched_log_clear returns 0", sched_log_clear(), 0);
  n = sched_log_get(buf, NSCHEDLOG);
  check("get after clear is not an error", n >= 0, 1);

  if (fails)
    printf("RESULT: %d TEST(S) FAILED\n", fails);
  else
    printf("RESULT: ALL INVALID-INPUT TESTS PASSED\n");
  exit(fails ? 1 : 0);
}
