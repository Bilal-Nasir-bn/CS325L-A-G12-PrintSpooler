// main.cpp - starts the Qt window of the Print Spooler Console.
//
// Usage: ./print_spooler [fcfs|sjf] [printers] [resume|restart] [page_ms]
// The arguments are passed on to the spooler.
#include "../module1-242682/file_info.h"
#include "main_window.h"
#include "theme.h"

#include <QApplication>
#include <cstdio>

using namespace std;

// Installs the signal handlers, shows the window and runs the event loop.
int main(int argc, char *argv[])
{
    if (!installClientSignals()) {
        perror("signals");
        return 1;
    }
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    vector<string> arguments(argv + 1, argv + argc);
    QApplication app(argc, argv);
    applyTheme(app);

    MainWindow window(arguments);
    if (!window.startModules()) {
        perror("Cannot start");
        return 1;
    }
    window.show();
    return app.exec();
}
