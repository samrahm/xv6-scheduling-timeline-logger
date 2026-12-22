// Scheduling timeline logger: shared by kernel and user programs.
// Keep this header free of kernel-only types (no locks, no prototypes);
// kernel prototypes live in defs.h.
#ifndef SCHEDLOG_H
#define SCHEDLOG_H

#define NSCHEDLOG 128   // capacity of the kernel ring buffer (entries)

struct schedevent {
  uint   seq;       // global dispatch counter, strictly increasing
  uint   tick;      // value of 'ticks' when the process was dispatched
  uint64 cycles;    // r_time() at dispatch (finer than a tick)
  int    pid;       // process dispatched
  int    cpu;       // CPU that dispatched it
  char   name[16];  // process name
};

#endif
