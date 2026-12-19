// worker_main.cpp - starts one printer. The spooler runs this program with exec.
//
// Usage: ./printer_worker <printer_id> <resume|restart> <page_ms>
// Jobs arrive on stdin, which is the pipe from the spooler.
#include "jam_recovery.h"
#include "printer_worker.h"

#include <cstdlib>
#include <iostream>

using namespace std;

// Reads the settings, runs the printer and shuts it down at the end.
int main(int argc, char *argv[])
{
    int id = argc > 1 ? atoi(argv[1]) : 0;
    int pageMs = argc > 3 ? atoi(argv[3]) : 0;
    if (argc != 4 || id < 1 || id > MAX_PRINTERS || pageMs < 1) {
        cerr << "Usage: " << argv[0]
             << " <printer_id> <resume|restart> <page_ms>" << endl
             << "This program is started by the spooler." << endl;
        return 1;
    }
    int jamMode = string(argv[2]) == "restart" ? JAM_RESTART : JAM_RESUME;

    PrinterWorker worker(id, jamMode, pageMs);
    if (!worker.start())
        return 1;
    worker.run();
    worker.shutdown();
    return 0;
}
