# Scheduling Timeline Logger (Gp-A16, module 12)

Docs and evidence only; nothing in this directory is built.
Source lives in kernel/ and user/.

## Build and run
    make qemu            # exit: Ctrl-A then X
    make CPUS=1 qemu     # single-CPU runs for the comparison

## Debug aid
Ctrl-L at the xv6 console prints the newest 16 scheduler log entries.

## Tests (filled in by B and C)
TODO: how to run schedtest, expected vs actual output (see tests/)
