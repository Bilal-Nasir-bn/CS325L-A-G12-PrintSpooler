# Qt project file of the window (for Qt Creator).
# The complete build with all programs is done with CMakeLists.txt.
# The window needs spooler and printer_worker in the same folder, so it is
# written to ../build, where CMake puts them.
QT += widgets
CONFIG += c++17
TARGET = print_spooler
DESTDIR = ../build
LIBS += -pthread -lrt

SOURCES += main.cpp main_window.cpp theme.cpp protocol.cpp \
    ../extra-feature/stats_board.cpp ../extra-feature/stats_tab.cpp \
    ../module1-242682/file_info.cpp ../module1-242682/file_copy.cpp \
    ../module1-242682/job_client.cpp ../module1-242682/submit_tab.cpp \
    ../module2-242829/queue_tab.cpp ../module2-242829/wait_chart.cpp \
    ../module3-242766/printers_tab.cpp

HEADERS += main_window.h theme.h protocol.h \
    ../extra-feature/stats_board.h ../extra-feature/stats_tab.h \
    ../module1-242682/file_info.h ../module1-242682/file_copy.h \
    ../module1-242682/job_client.h ../module1-242682/submit_tab.h \
    ../module2-242829/queue_tab.h ../module2-242829/wait_chart.h \
    ../module3-242766/printers_tab.h
