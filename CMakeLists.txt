cmake_minimum_required(VERSION 3.16)
project(PrintSpoolerConsole CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)    # fast, and still works with gdb
endif()
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -pthread")
link_libraries(-pthread -lrt)

# All programs go into build/ itself, because they start each other.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_AUTOMOC ON)
find_package(Qt5 REQUIRED COMPONENTS Widgets)

set(M1 module1-242682)
set(M2 module2-242829)
set(M3 module3-242766)
set(SHARED app/protocol.cpp extra-feature/stats_board.cpp)

# Module 1: console client and copy experiment
add_executable(client ${M1}/client_main.cpp ${M1}/job_client.cpp
    ${M1}/file_info.cpp ${M1}/file_copy.cpp ${SHARED})
add_executable(copy_experiment ${M1}/copy_experiment.cpp ${M1}/file_copy.cpp
    ${M1}/file_info.cpp ${SHARED})

# Module 2: spooler daemon and scheduling experiment
add_executable(spooler ${M2}/spooler_main.cpp ${M2}/spooler.cpp
    ${M2}/scheduler.cpp ${SHARED})
add_executable(sched_experiment ${M2}/sched_experiment.cpp ${M2}/scheduler.cpp)

# Module 3: printer worker and jam experiment
add_executable(printer_worker ${M3}/worker_main.cpp ${M3}/printer_worker.cpp
    ${M3}/page_formatter.cpp ${M3}/jam_recovery.cpp ${SHARED})
add_executable(jam_experiment ${M3}/jam_experiment.cpp ${SHARED})

# Extra feature: shared memory vs FIFO
add_executable(shm_benchmark extra-feature/shm_benchmark.cpp ${SHARED})

# The shared Qt window with the four tabs
add_executable(print_spooler app/main.cpp app/main_window.cpp app/theme.cpp
    ${M1}/submit_tab.cpp ${M1}/job_client.cpp ${M1}/file_info.cpp ${M1}/file_copy.cpp
    ${M2}/queue_tab.cpp ${M2}/wait_chart.cpp
    ${M3}/printers_tab.cpp
    extra-feature/stats_tab.cpp ${SHARED})
target_link_libraries(print_spooler Qt5::Widgets)
