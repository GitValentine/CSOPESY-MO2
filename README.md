# CSOPESY MO2


## Open and run

1. Open `MO1Project.slnx` in Visual Studio with the Desktop development with C++ workload and Windows SDK installed. The project targets the v145 toolset and C++20.
2. Select **Debug / x64** and build the solution.
3. Set **Project Properties > Debugging > Working Directory** to `$(ProjectDir)`, so the emulator can read `MO1Project/config.txt`.
4. Start the program and enter `initialize`.
5. Enter `screen -s demo 512` to create a process and open its screen.

Inside a process screen, `process-smi` refreshes progress and PRINT logs, and `exit` returns to the main console. From the main console, `screen -r demo` resumes an unfinished process, `screen -ls` lists processes, and `exit` closes the emulator.

## Current checkpoint

- Configuration and process-memory size validation.
- Demand paging, FIFO page replacement, and saving/restoring pages through a text backing store.
- Memory-backed variables, 16-bit value clamping, and access-violation handling.
- DECLARE, READ, WRITE, ADD, SUBTRACT, and PRINT execution.
- Process screens, log viewing, and FCFS/Round Robin integration.
- `screen -c` custom process instructions and input parsing (including PRINT expression concatenation).
- Main-console memory reports (`process-smi` and `vmstat`) and CPU tick accounting.
- `SLEEP` instruction execution.
- Automatic process generation (`scheduler-start` / `scheduler-test` and `scheduler-stop`) with randomized instruction counts and power-of-2 memory sizes.

The current generated workload repeats a predictable sequence to test these six instruction types. Random instruction generation is still pending.

## Remaining work

- Nested FOR loops, CPU tick accounting, and execution delays.
- Utilization reports, full requirements testing, presentation, and demonstration recording.

Only the source, Visual Studio solution/project files, configuration, and repository documentation are included. The original project name is retained to keep its existing build paths intact. Build outputs, personal IDE settings, generated backing-store/log files, backups, and reference documents are excluded.
