# CSOPESY MO2

Group 7

- Tiongco, Kyan Thomas
- Roa, Luis Antonio
- Sarroza, Mikael Jenson
- Degullado, Joseph Edward Kelvin

Our OS emulator for CSOPESY MO2. It builds on MO1 by adding memory management, demand paging, and a backing store. It supports FCFS and Round Robin scheduling.

## How to run

1. Open `MO1Project.slnx` in Visual Studio with C++ support installed.
2. Select **Debug / x64**.
3. Go to **Project Properties > Debugging** and set **Working Directory** to `$(ProjectDir)` so it can find `config.txt`.
4. Build and run the project, then type:

```text
initialize
screen -s demo 512
```

Inside a process screen, use `process-smi` to refresh and `exit` to go back to the main menu.

The main file is `MO1Project/MO1Project.cpp`, where `main()` is located. The project is still named MO1Project, but this is the MO2 version. Settings can be changed in `MO1Project/config.txt` before running.

## Commands

- `initialize` - Load the settings and start the emulator.
- `screen -s <name> <memory>` - Create a process. Memory must be a power of 2 from 64 to 65536 bytes.
- `screen -c <name> <memory> "<instructions>"` - Create a process with custom instructions separated by semicolons.
- `screen -r <name>` - Open an unfinished process.
- `screen -ls` - Show the process list and CPU usage.
- `scheduler-start` / `scheduler-stop` - Start or stop generating new processes.
- `process-smi` / `vmstat` - Show CPU and memory information from the main menu.
- `report-util` - Save a report to `csopesy-log.txt`.
- `exit` - Leave the current screen or close the emulator from the main menu.
