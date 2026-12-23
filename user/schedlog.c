#include "kernel/types.h"
#include "kernel/schedlog.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  // static: lives in global memory, not on the small user stack.
  static struct schedevent buf[NSCHEDLOG];
  int n, i;

  n = sched_log_get(buf, NSCHEDLOG);
  if (n < 0) {
    printf("schedlog: sched_log_get failed\n");
    exit(1);
  }

  printf("seq tick cycles cpu pid name\n");
  for (i = 0; i < n; i++) {
    printf("%u %u %lu %d %d %s\n", buf[i].seq, buf[i].tick, buf[i].cycles,
           buf[i].cpu, buf[i].pid, buf[i].name);
  }

  printf("count=%d dropped=%d\n", n, sched_log_dropped());
  exit(0);
}