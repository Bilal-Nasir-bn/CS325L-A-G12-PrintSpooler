// spooler_main.cpp - starts the spooler daemon.
//
// Usage: ./spooler [fcfs|sjf] [printers] [resume|restart] [page_ms]
#include "spooler.h"

#include <cstdlib>
#include <iostream>

using namespace std;

// Reads the settings, runs the spooler and shuts it down at the end.
int main(int argc, char *argv[])
{
    string algorithm = argc > 1 ? argv[1] : "fcfs";
    int printers     = argc > 2 ? atoi(argv[2]) : 2;
    string jamMode   = argc > 3 ? argv[3] : "resume";
    int pageMs       = argc > 4 ? atoi(argv[4]) : 1000;

    if ((algorithm != "fcfs" && algorithm != "sjf") ||
        printers < 1 || printers > MAX_PRINTERS ||
        (jamMode != "resume" && jamMode != "restart") || pageMs < 1) {
        cerr << "Usage: " << argv[0]
             << " [fcfs|sjf] [printers 1-8] [resume|restart] [page_ms]" << endl;
        return 1;
    }

    Spooler spooler(algorithm == "sjf" ? ALGO_SJF : ALGO_FCFS,
                    printers, jamMode, pageMs);
    if (!spooler.start())
        return 1;
    spooler.run();
    spooler.shutdown();
    return 0;
}
