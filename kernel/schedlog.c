// Scheduling timeline logger.
//
// Every time scheduler() dispatches a process, one event is recorded in a
// bounded ring buffer.
//
// OVERFLOW POLICY: when the buffer is full the OLDEST entry is overwritten
// and 'dropped' is incremented. The log therefore always holds the most
// recent NSCHEDLOG dispatches, and 'dropped' says how many older ones were
// lost since the last clear.
//
// LOCKING: slog.lock protects the ring. Lock order is p->lock -> slog.lock
// (scheduler holds p->lock when it records). Nothing here takes p->lock.
// schedlog_read() copies the ring into a kernel snapshot under slog.lock,
// releases it, and only then copies to user space, holding snaplk (a
// sleeplock) so concurrent readers do not share the snapshot buffer.

#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "proc.h"
#include "schedlog.h"

extern uint ticks;   // trap.c

static struct {
  struct spinlock lock;
  struct schedevent buf[NSCHEDLOG];
  int head;       // slot the next event is written to
  int count;      // valid entries, 0..NSCHEDLOG
  uint dropped;   // entries overwritten since last clear
  uint seq;       // next sequence number
  int enabled;    // logging on/off (off is used for the overhead experiment)
} slog;

// Overhead instrumentation: time spent inside schedlog_record(), per CPU
// (indexed by cpuid(); each CPU only touches its own slot, and it runs with
// interrupts off in scheduler(), so no lock is needed). Units are r_time()
// units (QEMU virt: 10 MHz, so 1 unit = 100 ns).
static uint64 cost_units[NCPU];
static uint64 cost_calls[NCPU];
static uint64 wait_units[NCPU];   // part of cost_units spent waiting for slog.lock

static struct sleeplock snaplk;
static struct schedevent snap[NSCHEDLOG];

void
schedlog_init(void)
{
  initlock(&slog.lock, "schedlog");
  initsleeplock(&snaplk, "schedsnap");
  slog.head = slog.count = 0;
  slog.dropped = slog.seq = 0;
  slog.enabled = 1;
}

// Called by scheduler() with p->lock held, interrupts off, just before swtch.
void
schedlog_record(struct proc *p)
{
  if(!slog.enabled)
    return;

  uint64 t0 = r_time();
  acquire(&slog.lock);
  uint64 t1 = r_time();       // lock acquired: t1 - t0 is the lock wait
  struct schedevent *e = &slog.buf[slog.head];
  e->seq    = slog.seq++;
  e->tick   = ticks;          // unlocked read of a uint: fine for logging
  e->cycles = r_time();
  e->pid    = p->pid;
  e->cpu    = cpuid();
  safestrcpy(e->name, p->name, sizeof(e->name));

  slog.head = (slog.head + 1) % NSCHEDLOG;
  if(slog.count < NSCHEDLOG)
    slog.count++;
  else
    slog.dropped++;           // we just overwrote the oldest entry
  release(&slog.lock);

  int c = cpuid();
  cost_units[c] += r_time() - t0;
  wait_units[c] += t1 - t0;
  cost_calls[c]++;
}

// Copy up to max events, oldest first, to user address dst.
// Returns the number copied, or -1 on a bad argument or bad address.
// The syscall layer validates arguments too; this re-checks so the kernel
// function is safe on its own.
int
schedlog_read(uint64 dst, int max)
{
  if(max <= 0 || max > NSCHEDLOG)
    return -1;

  acquiresleep(&snaplk);

  acquire(&slog.lock);
  int n = slog.count < max ? slog.count : max;
  int start = (slog.head - slog.count + NSCHEDLOG) % NSCHEDLOG; // oldest
  for(int i = 0; i < n; i++)
    snap[i] = slog.buf[(start + i) % NSCHEDLOG];
  release(&slog.lock);

  int r = n;
  struct proc *p = myproc();
  // NOTE: current xv6-riscv copyout takes p->sz; older trees use
  // copyout(pagetable, dst, src, len) without it.
  if(copyout(p->pagetable, p->sz, dst, (char*)snap,
             n * sizeof(struct schedevent)) < 0)
    r = -1;

  releasesleep(&snaplk);
  return r;
}

void
schedlog_clear(void)
{
  acquire(&slog.lock);
  slog.head = slog.count = 0;
  slog.dropped = 0;
  // seq is NOT reset: sequence numbers stay unique across clears.
  release(&slog.lock);
}

void
schedlog_enable(int on)
{
  acquire(&slog.lock);
  slog.enabled = on ? 1 : 0;
  release(&slog.lock);
}

uint
schedlog_dropped(void)
{
  acquire(&slog.lock);
  uint d = slog.dropped;
  release(&slog.lock);
  return d;
}

// Debug aid: console Ctrl-L prints the newest entries (max 16).
// Prints from a local copy so slog.lock is not held while printing.
void
schedlog_dump(void)
{
  struct schedevent tmp[16];
  int n, total;
  uint dropped;

  acquire(&slog.lock);
  total = slog.count;
  dropped = slog.dropped;
  n = total < 16 ? total : 16;
  for(int i = 0; i < n; i++)
    tmp[i] = slog.buf[(slog.head - n + i + NSCHEDLOG) % NSCHEDLOG];
  release(&slog.lock);

  uint64 cu = 0, cc = 0, wu = 0;
  for(int i = 0; i < NCPU; i++){
    cu += cost_units[i];
    cc += cost_calls[i];
    wu += wait_units[i];
  }
  printk("schedlog: count=%d dropped=%d (newest %d)\n", total, dropped, n);
  printk("schedlog cost: calls=%ld units=%ld avg_x100=%ld (1 unit = 100 ns)\n",
         cc, cu, cc ? cu * 100 / cc : 0);
  printk("schedlog wait: units=%ld wait_avg_x100=%ld work_avg_x100=%ld\n",
         wu, cc ? wu * 100 / cc : 0, cc ? (cu - wu) * 100 / cc : 0);
  for(int i = 0; i < n; i++)
    printk("  seq=%d tick=%d cyc=%ld cpu=%d pid=%d %s\n",
           tmp[i].seq, tmp[i].tick, tmp[i].cycles, tmp[i].cpu,
           tmp[i].pid, tmp[i].name);
}
