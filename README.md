# CSOPESY MO2

C++ console OS emulator with CPU scheduling, demand paging, and a text backing store.
The Visual Studio project retains its original `MO1Project` name; this repository contains the MO2 version.

## Open and run

1. Open `MO1Project.slnx` in Visual Studio with the Desktop development with C++ workload and Windows SDK installed. The project targets the v145 toolset and C++20.
2. Select **Debug / x64** or **Release / x64** and build the solution.
3. Set **Project Properties > Debugging > Working Directory** to `$(ProjectDir)`, so the emulator can read `MO1Project/config.txt` and write its runtime files there.
4. Start the program and enter `initialize`.
5. Enter `screen -s demo 512` to create a randomized process and open its screen.

The entry point is `main()` in **`MO1Project/MO1Project.cpp`**. Edit `MO1Project/config.txt` before starting a new emulator session to select FCFS or Round Robin and the CPU, instruction, timing, and memory settings.

Inside a process screen, `process-smi` refreshes progress and PRINT logs, and `exit` returns to the main console. From the main console, `screen -r demo` resumes an unfinished process, `screen -ls` lists processes, and `exit` closes the emulator.

## Commands

| Main-console command | Purpose |
| --- | --- |
| `initialize` | Load and validate the configuration and start the scheduler. |
| `screen -s <name> <memory>` | Create a process with randomized instructions and a power-of-two virtual memory size from 64 through 65536 bytes. |
| `screen -c <name> <memory> "<instructions>"` | Create a custom program containing 1–50 semicolon-separated top-level instructions. |
| `screen -r <name>` | Attach to an unfinished process, or report its memory-access violation. |
| `screen -ls` | Show CPU utilization and running, ready, sleeping, completed, and terminated processes. |
| `scheduler-start` | Generate processes periodically using the configured instruction and memory ranges. |
| `scheduler-stop` | Stop generation while allowing existing processes to continue. |
| `process-smi` | Show CPU utilization and resident memory per active process. |
| `vmstat` | Show process-state counts, memory totals, CPU ticks, and accumulated page-ins/page-outs. |
| `report-util` | Save the process/utilization report to `csopesy-log.txt`. |
| `exit` | Close the emulator. Inside an attached screen, return to the main console. |

For `vmstat`, active means RUNNING or READY; inactive means SLEEPING. Finished and terminated processes are counted separately. Its memory figures describe resident physical frames, rather than the sum of requested virtual memory sizes.

## Custom-program example

After `initialize`, enter:

```text
screen -c calc 2048 "DECLARE varA 10; DECLARE varB 5; ADD varA varA varB; WRITE 0x500 varA; READ varC 0x500; PRINT(\"Result: \" + varC)"
```

Use `process-smi` inside the attached screen to refresh until it finishes. The PRINT log should contain `Result: 15`. Enter `exit` to return to the main console.

Nested-loop syntax is `FOR([instructions], repeats)`, for example `FOR([ADD x x 1],3)`. Up to three nested FOR levels are supported. The 1–50 input-instruction limit does not impose a one-million-execution limit on repeated bodies; expanded counts are checked for integer overflow.

## Implemented features

- FCFS and Round Robin scheduling, core reassignment, execution delays, CPU tick accounting, and utilization reports.
- Randomized manual and automatically generated jobs, with collision-free generated names.
- PRINT, DECLARE, ADD, SUBTRACT, SLEEP, FOR, READ, and WRITE. Sleeping processes release their cores, and generated PRINT instructions use the default process greeting.
- Demand paging with FIFO replacement, saving evicted pages to `csopesy-backing-store.txt`, and restoring them on demand.
- Memory-backed uint16 variables, value clamping, a 64-byte symbol table with a 32-variable limit, and process isolation.
- Invalid-memory-access termination with process name, timestamp, and hexadecimal address diagnostics.
- Custom-program parsing, PRINT concatenation, process screens, main-console memory reports, and numeric/size validation.

## Validation and submission work

The 2 December 2026 code review follow-up passed Debug/x64 and Release/x64 solution builds, seven native test suites, 23 console scenarios, and two additional Release scenarios. Checks included 100 reproducible randomized workloads, paging under memory pressure, nested loops, sleep/delays, CPU utilization, process-state reports, duplicate-name handling, and numeric/expanded-count overflow boundaries.

The code issues identified in that review are resolved. Before submission, rehearse the instructor's actual quiz cases and finish/verify the technical presentation and demonstration recordings. The PPT should cover command recognition, process and memory representation, scheduling, demand paging, and backing-store operations.

Only source, Visual Studio solution/project files, configuration, and repository documentation are included. Build outputs, personal IDE settings, generated backing-store/log files, backups, and reference documents are excluded.
