# Module 2: Spooler & Scheduler (Bilal Nasir, 242829)

The spooler is a daemon in the middle of the system. It receives jobs from
clients, keeps them in a queue, decides which job is next, sends it to a free
printer, and starts a new printer process when one dies.

## Files

| File | Content |
|---|---|
| `spooler_main.cpp` | reads the arguments, then `start()`, `run()`, `shutdown()` |
| `spooler.cpp/.h` | class `Spooler`: threads, workers, signals, saved queue |
| `scheduler.cpp/.h` | `struct Job` and `pickNextJob()`: FCFS and SJF |
| `sched_experiment.cpp` | experiment for M6 |
| `queue_tab.cpp/.h` | Queue tab |
| `wait_chart.cpp/.h` | chart of the waiting times |

## M1 to M7

**M1 Processes.** `startWorker()` creates a pipe, forks, and the child calls
`execvp()` at once to become `printer_worker`. All strings are prepared before
`fork()`, because after a fork in a program with threads the child should only
call simple system calls. `reapWorkers()` collects dead workers with
`waitpid(WNOHANG)`, so no zombies are left.

**M2 IPC.** `receiverLoop()` reads requests from the FIFO `/tmp/spool_req`.
`sendJobToPrinter()` writes a `JobMsg` into the pipe of one printer; the worker
reads it on stdin. All pipes are created with `O_CLOEXEC`, so a worker does not
inherit the pipes of the others. That is important: when the spooler dies, every
pipe must really be closed, so that the workers see end-of-file. The FIFOs are
opened with `O_RDWR`, so `read()` does not return end-of-file when a client
leaves. Both FIFOs are removed in `shutdown()`.

**M3 Signals.** `onSignal()` only writes one letter into a pipe, because almost
no function is safe inside a signal handler. The main thread reads the letters
in `run()`:

| Signal | Letter | Action |
|---|---|---|
| SIGUSR1 | P | pause or resume the queue |
| SIGCHLD | C | `reapWorkers()`: a worker died |
| SIGTERM, SIGINT | S | leave the loop, `shutdown()` saves the queue |

`handleDeadWorker()` puts the job of a dead worker back into the queue and starts
a new worker. The new worker prints the job from page 1.

**M4 Threads.** Three threads: receiver, scheduler and status reader. The
scheduler thread gets a 256 KB stack with `pthread_attr_setstacksize()` in
`start()`. The default is 8 MB, which this small loop does not need.

**M5 Synchronization.** The mutex `queueLock` protects the job list and the
printer list. The semaphore `freePrinters` counts printers without a job: the
scheduler waits on it, and `handleStatus()` posts it when a job ends. After that
the scheduler waits for a job with the condition variable `queueChanged`, so it
uses no CPU time while the queue is empty or paused.

**M6 Algorithms.** `pickNextJob()` in `scheduler.cpp`. FCFS takes the smallest job
ID, SJF takes the job with the fewest pages. The priority chosen by the user
comes first: a high priority job is always printed before a normal one, and the
algorithm decides between jobs of the same priority.
`sched_experiment.cpp` calls the same function with a simulated clock. Graph:
`graphs/module2_scheduling.png`. SJF has a lower average waiting time, because a
short job in front makes fewer jobs wait long. Disadvantage of SJF: a long job
can wait for a very long time (starvation).

**M7 GUI.** `QueueTab` shows the job list, the pause button (sends SIGUSR1) and
the chart. It gets its data through the FIFOs: the window sends `REQ_LIST`, and
`sendList()` answers through the reply FIFO. The list is copied while the mutex
is held and sent afterwards, so a slow client cannot block the spooler.

## Shutdown order

`shutdown()`: stop the scheduler (no new jobs) -> SIGTERM to the workers and wait
for them -> stop the status reader (all "finished" messages are read by then) ->
stop the receiver -> save the queue -> remove FIFOs and shared memory. This order
is needed so that a job that finishes at the last moment is not saved again.

`saveQueue()` writes one line per unfinished job to
`/var/tmp/print_spool/queue.sav`; `loadQueue()` reads it at the next start.

## xv6: `getprintstat(int pid, struct printstat *st)`, syscall 23

Path of the call: `user.h` -> `usys.S` -> `syscall.c` (table entry 23) ->
`sys_getprintstat()` in `sysproc.c` -> `getprintstat()` in `proc.c`.

Kernel change: `struct proc` has a new field `consolebytes`. `allocproc()` sets it
to 0 and `consolewrite()` in `console.c` adds the number of bytes of each write.
`getprintstat()` finds the process while holding `ptable.lock`. The kernel must
not trust a user pointer, so `argptr()` checks it and `copyout()` copies the
result into the memory of the process.

`printstattest` writes exactly 21 bytes and checks the difference, reads the
counter of a child, and shows that a wrong pid and a wrong address return -1.

## Extra feature: my part

`StatsBoard::create()` in `extra-feature/stats_board.cpp` creates the shared
memory (`shm_open`, `ftruncate`, `mmap`) and the named semaphore (`sem_open`,
value 1). `destroy()` removes both. The spooler writes the queue length
(`updateQueueLength()`) and the waiting time of each started job
(`addWaitingTime()`). `lock()` waits at most 1 second: if a process is killed with
`kill -9` while it holds the semaphore, the others can still continue.
