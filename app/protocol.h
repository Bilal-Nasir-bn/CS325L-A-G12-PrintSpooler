// protocol.h - messages, names and small helpers shared by all three modules.
//
// Every message is a plain struct with a fixed size. Each one is smaller than
// PIPE_BUF (4096 bytes), so Linux writes it to a pipe or FIFO in one piece:
// messages from different processes can never be mixed together.
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <sys/types.h>

using namespace std;

// ---------- FIFO names (proposal section 4) ----------
const char REQUEST_FIFO[] = "/tmp/spool_req";          // client  -> spooler
const char STATUS_FIFO[]  = "/tmp/printer_status";     // worker  -> spooler
const char REPLY_PREFIX[] = "/tmp/spool_reply_";       // spooler -> client (+ pid)

// ---------- Folders and files ----------
const char SPOOL_DIR[]   = "/var/tmp/print_spool";            // copies of the jobs
const char PRINTED_DIR[] = "/var/tmp/print_spool/printed";    // simulated paper
const char QUEUE_FILE[]  = "/var/tmp/print_spool/queue.sav";  // saved queue

// ---------- Limits ----------
const int LINES_PER_PAGE = 50;
const int TRAY_SIZE      = 30;   // sheets in a full paper tray
const int MAX_PRINTERS   = 8;

// ---------- States ----------
enum JobState {
    JOB_COPYING,     // client is still copying the file
    JOB_SENT,        // request sent, no answer yet
    JOB_QUEUED,
    JOB_PRINTING,
    JOB_JAMMED,
    JOB_NO_PAPER,
    JOB_DONE,
    JOB_CANCELLED,
    JOB_REJECTED
};

enum PrinterStateName {
    PRINTER_IDLE,
    PRINTER_PRINTING,
    PRINTER_JAMMED,
    PRINTER_NO_PAPER,
    PRINTER_OFFLINE
};

enum Algorithm { ALGO_FCFS, ALGO_SJF };

// ---------- Client -> spooler (FIFO /tmp/spool_req) ----------
enum RequestType { REQ_SUBMIT, REQ_LIST, REQ_CANCEL, REQ_STOP };

struct RequestMsg {
    int  type;
    int  clientPid;         // tells the spooler which reply FIFO to use
    int  requestNo;         // the client's own number for this submission
    int  jobId;             // only for REQ_CANCEL
    int  pages;             // pages in one copy
    int  copies;
    int  priority;          // 1 = low, 2 = normal, 3 = high
    char user[32];
    char title[64];         // file name shown to the user
    char path[256];         // copy of the file inside SPOOL_DIR
};

// ---------- Spooler -> client (FIFO /tmp/spool_reply_<pid>) ----------
enum ReplyType {
    REPLY_STATUS,           // job ID + new state of one job
    REPLY_ERROR,            // request refused, reason is in "title"
    REPLY_LIST_BEGIN,       // start of a list, also carries spooler info
    REPLY_LIST_JOB,
    REPLY_LIST_PRINTER,
    REPLY_LIST_END,
    REPLY_STOP              // client wakes up its own listener thread
};

struct ReplyMsg {
    int    type;
    int    requestNo;
    int    jobId;
    int    state;           // JobState or PrinterStateName
    int    pages;           // total pages including copies
    int    pagesDone;
    int    copies;
    int    priority;
    int    printerId;       // 0 = no printer yet
    int    pid;             // pid of the worker, or of the spooler
    int    paper;           // sheets left in the tray
    int    paused;          // 1 = queue is paused
    int    algorithm;       // FCFS or SJF
    double waitTime;        // seconds the job waited, -1 = still waiting
    char   user[32];
    char   title[64];
};

// ---------- Spooler -> worker (one pipe per printer) ----------
struct JobMsg {
    int  jobId;
    int  pages;
    int  copies;
    char title[64];
    char path[256];
};

// ---------- Worker -> spooler (FIFO /tmp/printer_status) ----------
enum StatusType {
    STATUS_STARTED,
    STATUS_PAGE_DONE,
    STATUS_JAM,
    STATUS_JAM_CLEARED,
    STATUS_NO_PAPER,
    STATUS_REFILLED,
    STATUS_FINISHED,
    STATUS_HEARTBEAT,
    STATUS_STOP             // spooler wakes up its own status-reader thread
};

struct StatusMsg {
    int type;
    int printerId;
    int workerPid;
    int jobId;              // 0 = no job
    int state;              // PrinterStateName
    int page;               // last page that was finished
    int totalPages;
    int paper;
};

// ---------- Helpers (protocol.cpp) ----------
bool   readFull(int fd, void *buffer, size_t size);
bool   writeFull(int fd, const void *buffer, size_t size);
void   copyText(char *target, size_t size, const string &text);
double nowSeconds();
bool   createFifo(const char *path);
bool   createFolders();
bool   spoolerRunning();
void   removeLeftovers();
string replyFifoName(int pid);
string programFolder();
string jobStateText(int state);
string printerStateText(int state);

#endif
