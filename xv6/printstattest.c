// printstattest: demonstrates getprintstat() (Member 2).

#include "types.h"
#include "stat.h"
#include "user.h"
#include "printstat.h"

int
main(void)
{
  struct printstat before, after;
  char *text = "twenty bytes of text";   // 20 bytes + newline = 21
  int pid, go[2], ready[2];
  char c;

  printf(1, "printstattest: getprintstat(pid, &st)\n");

  // 1. This process writes exactly 21 bytes.
  getprintstat(getpid(), &before);
  write(1, text, 20);
  write(1, "\n", 1);
  getprintstat(getpid(), &after);
  printf(1, "my pid %d: %d -> %d bytes, difference %d: %s\n", after.pid,
         before.bytes, after.bytes, after.bytes - before.bytes,
         after.bytes - before.bytes == 21 ? "OK" : "FAILED");

  // 2. The parent reads the counter of a child. Pipes keep the order fixed:
  //    the child writes to the console, then waits until it was measured.
  pipe(go);
  pipe(ready);
  pid = fork();
  if(pid == 0){
    write(1, "child writes 23 bytes.\n", 23);
    write(ready[1], "x", 1);             // a pipe write is not counted
    read(go[0], &c, 1);
    exit();
  }
  read(ready[0], &c, 1);
  getprintstat(pid, &after);
  printf(1, "child pid %d: %d bytes: %s\n", after.pid, after.bytes,
         after.bytes == 23 ? "OK" : "FAILED");
  write(go[1], "x", 1);
  wait();

  // 3. Wrong arguments.
  printf(1, "pid 9999 returns %d\n", getprintstat(9999, &after));
  printf(1, "bad address returns %d\n",
         getprintstat(getpid(), (struct printstat*)0xffffffff));
  exit();
}
