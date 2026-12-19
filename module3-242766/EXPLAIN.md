# Module 3: Printer Workers (Ahmed Shahab, 242766)

Every printer is its own process, `printer_worker`. It gets jobs from the spooler,
prints them page by page, and can have a paper jam or an empty tray. Printing a
page means: wait `page_ms` milliseconds, then append the page to
`/var/tmp/print_spool/printed/job_<id>.txt`.

## Files

| File | Content |
|---|---|
| `worker_main.cpp` | reads the arguments, then `start()`, `run()`, `shutdown()` |
| `printer_worker.cpp/.h` | class `PrinterWorker`: threads, signals, printing |
| `page_formatter.cpp/.h` | child process `fold`, splits the text into pages |
| `jam_recovery.cpp/.h` | the two recovery methods |
| `jam_experiment.cpp` | experiment for M6 |
| `printers_tab.cpp/.h` | Printers tab |

## M1 to M7

**M1 Processes.** `runFold()` in `page_formatter.cpp` forks a child that execs
`fold -w 80`, which breaks long lines. The worker reaps it with `waitpid()`.
Because of the broken lines, a job can have more pages than the client counted.
The worker reports the real number to the spooler.

**M2 IPC.** *Pipe:* the child's output comes through an unnamed pipe;
`formatPages()` cuts it into pages of 50 lines. *FIFO:* `sendStatus()` writes a
`StatusMsg` into `/tmp/printer_status` (page done, jam, no paper, finished,
heartbeat). The spooler creates and removes this FIFO. Jobs arrive on stdin,
which is the pipe from the spooler.

**M3 Signals.** The handler writes one letter into a pipe and the main thread
reads it in `run()`:

| Signal | Letter | Action |
|---|---|---|
| SIGUSR2 | J | `toggleJam()`: jam on or off |
| SIGUSR1 | R | `refillTray()` |
| SIGTERM, SIGINT | S | finish the current page, then exit |

If the spooler is killed, the job pipe is closed. `printLoop()` then reads
end-of-file and the worker exits by itself.

**M4 Threads.** The print thread prints the jobs. The heartbeat thread reports the
state once per second. It is created with a 16 KB guard size
(`pthread_attr_setguardsize()` in `start()`). The guard is a protected area at the
end of the stack: a stack overflow hits it and crashes at once instead of
silently destroying other memory.

**M5 Synchronization.** The mutex `stateLock` protects `PrinterState` (job, page,
jam, no paper). The value of the semaphore `paper` is the number of sheets in the
tray: every page takes one sheet (`takeSheet()`), and a refill posts until there
are 30. If the tray is empty, `sem_wait()` blocks the print thread until the
refill.

**M6 Algorithms.** `nextPageAfterJam()`: restart returns page 1, resume returns the
page after the last finished one. The page that was inside the printer during the
jam is lost and printed again. Example: a jam on page 4 means that 3 pages are
done, so resume continues with page 4.
`jam_experiment.cpp` runs the real worker with a 100-page job and causes jams with
SIGUSR2. Graph: `graphs/module3_jam.png`. With restart the time grows with every
jam, because finished pages are printed again. With resume it stays almost flat.
The method is the third argument of the program: `resume` or `restart`.

**M7 GUI.** `PrintersTab` has one `PrinterCard` per printer with state, progress
bar, paper level, and the buttons for jam and refill. The buttons only send
SIGUSR2 or SIGUSR1 to the worker. The state comes back through the FIFOs, so the
tab never waits.

## How a jam works in the code

`toggleJam()` sets `jammed` and `jamHappened`. `feedPage()` waits in steps of 10 ms
and checks `jamHappened`; it returns `false` if the page was destroyed.
`printJob()` then calls `waitUntilJamCleared()` and asks `nextPageAfterJam()` where
to continue. `jamHappened` is needed for a jam that is cleared so quickly that
the print thread would not see `jammed`.

## xv6: `setpriority(int pid, int priority)`, syscall 24

Path of the call: `user.h` -> `usys.S` -> `syscall.c` (table entry 24) ->
`sys_setpriority()` in `sysproc.c` (checks 0 to 20) -> `setpriority()` in `proc.c`.

Kernel change: `struct proc` has a field `priority`, and `allocproc()` sets it to
the default 10. `scheduler()` in `proc.c` was round-robin: it ran every RUNNABLE
process in turn. Now it looks at all processes and runs the one with the highest
priority. The search starts behind the process that ran last, so processes with
the same priority still take turns. Disadvantage: a process with low priority can
starve while higher ones are busy.

`prioritytest` starts three children with the same work and the priorities 2, 8
and 14. The one with priority 2 starts first but finishes last.

## Extra feature: my part

The worker attaches to the shared memory in `start()` and calls `addPage()`,
`addJam()` and `addRefill()` of `extra-feature/stats_board.cpp`. The named
semaphore protects every change, because several workers, the spooler and the GUI
use the same memory. After `kill -9` the new worker continues with the old
counters, because they are in shared memory and not in the process.
