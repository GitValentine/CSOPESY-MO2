CSOPESY MO2

Group 7
Tiongco, Kyan Thomas
Roa, Luis Antonio
Sarroza, Mikael Jenson
Degullado, Joseph Edward Kelvin

How to run
1. Open MO1Project.slnx in Visual Studio with C++ support installed.
2. Select Debug / x64.
3. In Project Properties > Debugging, set Working Directory to $(ProjectDir).
4. Build and run the project.
5. Type initialize to load config.txt and start the emulator.
6. Type screen -s demo 512 to create a process.

Inside a process screen, use process-smi to refresh and exit to return to the main menu.
Settings can be changed in MO1Project/config.txt before running.

Entry file: MO1Project/MO1Project.cpp
The main() function is in this file. The project is still named MO1Project, but this is the MO2 version.
