
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <string>
#include <set>
#include <vector>
#include <ctime>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <queue>
#include <iomanip>
#include <algorithm>
#include <sstream>
#include <cstdint>
#include <unordered_map>
#include <cstdlib>

using namespace std;


// ====================================
// Configuration (Kyan)
// ====================================
struct Config
{
    int numCPU = 0;
    string scheduler = "";

    unsigned long long quantumCycle = 0;
    unsigned long long processFreq = 0;
    unsigned long long minIns = 0;
    unsigned long long maxIns = 0;
    unsigned long long delays = 0;

    unsigned long long overallMemory = 0;
    unsigned long long memoryPerFrame = 0;
    unsigned long long minMemory = 0;
    unsigned long long maxMemory = 0;


};

unsigned long long parseConfigNum(const string& value)
{
    if (value.empty())
    {
        throw invalid_argument("Empty number value");
    }

    for (char digit : value)
    {
        if (digit < '0' || digit > '9')
        {
            throw invalid_argument("Invalid number format");
        }
    }

    unsigned long long number = stoull(value);
    if (number > 4294967295ULL)
    {
        throw out_of_range("Number exceed uint32 range");
    }
    return number;
}

bool validMemory(unsigned long long bytes)
{
	return bytes >= 64 && bytes <= 65536 && (bytes & (bytes - 1)) == 0;

}

// ====================================
// Instructions and data (Kyan)
// ====================================

enum class instructionsType
{
	PRINT, DECLARE, ADD, SUBTRACT, SLEEP, FOR, READ, WRITE
};

struct instructions
{
    instructionsType type = instructionsType::PRINT;
    vector<string> args;
    vector<instructions> body;
    unsigned int repeats = 0;
};

struct pageEntry
{
    int frameIndex = -1;
    bool present = false; 

};

struct memoryFrame
{
    int processID = -1;
    unsigned long long pageNum = 0;
    unsigned long long loadOrder = 0;
};

struct Process
{
    int pID = 0;
    string pName;
    string pState = "READY";

    unsigned long long totalInstructions = 0;
    unsigned long long currInstruction = 0;
    unsigned long long quantumSlice = 0;
    unsigned long long memorySize = 0;
    vector<pageEntry> pageTable;
    vector<instructions> instructions;
    unordered_map<string, unsigned long long> variableAddresses;
    vector <string> logs; 
    int assignedCore = -1;
    string startTime;
    string finishTime;
    bool memoryViolated = false;
    unsigned long long invalidAddress = 0;
    string memoryErrorTime;


};


vector<instructions> genInstructions(unsigned long long count, unsigned long long memorySize)
{
    if (memorySize < 64)
    {
		throw invalid_argument("Memory size must be at least 64 bytes");
    }
    ostringstream address;
	address << "0x" << hex << (memorySize - 2);
    vector<instructions> program;

    for (unsigned long long i = 0; i < count; i++)
    {
        instructions instruction;

        switch (i % 6)
        {
        case 0:
			instruction.type = instructionsType::DECLARE;
			instruction.args = { "counter", to_string((i / 6 + 1) % 65536)};
            break;
        case 1:
			instruction.type = instructionsType::ADD;
			instruction.args = { "counter", "counter", "5"};
            break;
        case 2:
			instruction.type = instructionsType::SUBTRACT;
			instruction.args = { "counter", "counter", "2" };
			break;
        case 3:
			instruction.type = instructionsType::WRITE;
			instruction.args = { address.str(), "counter" };
			break;
        case 4:
			instruction.type = instructionsType::READ;
			instruction.args = { "saved", address.str() };
			break;
        case 5:
			instruction.type = instructionsType::PRINT;
            break;
        }
		program.push_back(instruction);
    }
    return program;
}

// ====================================
// Process creation (Kyan)
// ====================================
Process createProcess(int pid, const string& name, unsigned long long noOfInstructions)
{
    Process newProcess;
    newProcess.pID = pid;
    newProcess.pName = name;
    newProcess.pState = "READY";
    newProcess.totalInstructions = noOfInstructions;
    newProcess.currInstruction = 0;
    return newProcess;
}


void showSMI(const Process& process);
void processScreen(int pid, vector<Process>&processes, mutex& processMutex); 
void utilReport(ostream & output, const vector <Process>&process, const vector<int>&coreSlot);
Process genAutoProcess(int pid, const Config & config);


// ====================================
// Timestamps (Kyan)
// ====================================

string getTimestamp() {
    time_t now = time(nullptr);
    tm timeInfo{};
    localtime_s(&timeInfo, &now);
    char buffer[64];
    strftime(buffer, sizeof(buffer), "%m/%d/%Y %I:%M:%S%p", &timeInfo);
    return string(buffer);
}

bool storePage(int processID, unsigned long long pageNum, const vector<uint8_t>& bytes)
{
    ofstream file("csopesy-backing-store.txt", ios::app);
    if (!file)
    {
        return false;
    }
    file << processID << ' ' << pageNum << ' ' << bytes.size();

    for (uint8_t byte : bytes)
    {
        file << ' ' << static_cast<unsigned int>(byte);

    }
    file << '\n';
    file.close();
    return !file.fail();

}

bool loadStoredPage(int processID, unsigned long long pageNum, size_t pageSize, vector<uint8_t>& bytes)
{
    bytes.assign(pageSize, 0);
    ifstream file("csopesy-backing-store.txt");
    if (!file)
    {
        return false;
    }
    string line;
    while (getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }
        istringstream record(line);
        int storedID;
        unsigned long long storedPage;
        size_t storedSize;
        if (!(record >> storedID >> storedPage >> storedSize))
        {
            return false;
        }
        if (storedID != processID || storedPage != pageNum)
        {
            continue;
        }
        if (storedSize != pageSize)
        {
            return false;
        }
        vector<uint8_t> restored(pageSize);

        for (size_t i = 0; i < pageSize; i++)
        {
            unsigned int value;
            if (!(record >> value) || value > 255)
            {
                return false;
            }
            restored[i] = static_cast<uint8_t>(value);

        }
        bytes = restored;

    }
    return file.eof();
}


bool pageLoaded(Process& process, unsigned long long pageNum, vector<Process>& processes, vector<memoryFrame>& frames, vector<uint8_t>& physicalMem, const Config& config, unsigned long long& nextLoadOrder)
{
    if (pageNum >= process.pageTable.size())
    {
        throw out_of_range("Invalid virtual page");

    }
    pageEntry& page = process.pageTable[static_cast<size_t>(pageNum)];

    if (page.present)
    {
        return true;
    }
    if (frames.empty())
    {
        return false;
    }

    size_t frameBytes = static_cast<size_t>(config.memoryPerFrame);
    vector<uint8_t> pageIncoming;
    if (!loadStoredPage(process.pID, pageNum, frameBytes, pageIncoming))
    {
        cerr << "Error: Backing store could not be read! \n";
        return false;
    }
    size_t selectedFrame = frames.size();
    for (size_t i = 0; i < frames.size(); i++)
    {
        if (frames[i].processID == -1)
        {
            selectedFrame = i;
            break;
        }
    }

    if (selectedFrame == frames.size())
    {
        selectedFrame = 0;
        for (size_t i = 1; i < frames.size(); i++)
        {
            if (frames[i].loadOrder < frames[selectedFrame].loadOrder)
            {
                selectedFrame = i;
            }
        }
        memoryFrame& victimPage = frames[selectedFrame];
        Process* victimOwner = nullptr;
        for (Process& candidate : processes)
        {
            if (candidate.pID == victimPage.processID)
            {
                victimOwner = &candidate;
                break;
            }
        }
        if (victimOwner == nullptr || victimPage.pageNum >= victimOwner->pageTable.size())
        {
            cerr << "Error: Inconsistent ownership for frames";
            return false;
        }
        size_t start = selectedFrame * frameBytes;
        vector<uint8_t> outgoingPage(frameBytes);
        for (size_t i = 0; i < frameBytes; i++)
        {
            outgoingPage[i] = physicalMem[start + i];
        }
        if (!storePage(victimPage.processID, victimPage.pageNum, outgoingPage))
        {
            cerr << "Error: Could not write backing store!";
            return false;
        }
        victimOwner->pageTable[static_cast<size_t>(victimPage.pageNum)] = pageEntry{};
    }
    size_t start = selectedFrame * frameBytes;
    for (size_t i = 0; i < frameBytes; i++)
    {
        physicalMem[start + i] = pageIncoming[i];

    }
    frames[selectedFrame].processID = process.pID;
    frames[selectedFrame].pageNum = pageNum;
    frames[selectedFrame].loadOrder = nextLoadOrder++;

    page.frameIndex = static_cast<int>(selectedFrame);
    page.present = true;
    return true;
}

void processReleasing(Process& process, vector<memoryFrame>& frames)
{
    for (pageEntry& page : process.pageTable)
    {
        if (page.present)
        {
            frames[static_cast<size_t>(page.frameIndex)] = memoryFrame{};
        }
        page = pageEntry{};
    }
}

struct memoryContext
{
	vector<Process>& processes;
	vector<memoryFrame>& frames;
	vector<uint8_t>& physicalMem;
	const Config& config;
	unsigned long long& nextLoadOrder;
	vector<int>& coreSlot;
};

void memoryAccessViolation(Process& process, unsigned long long address, memoryContext& context)
{
	process.memoryViolated = true;
    process.invalidAddress = address;
    time_t now = time(nullptr);
	tm timeInfo{};
	localtime_s(&timeInfo, &now);
    char buffer[9];
	strftime(buffer, sizeof(buffer), "%H:%M:%S", &timeInfo);
    process.memoryErrorTime = buffer;
    process.pState = "TERMINATED";
    process.finishTime = getTimestamp();
    processReleasing(process, context.frames);
	int core = process.assignedCore;

	if (core >= 0 && static_cast<size_t>(core) < context.coreSlot.size() && context.coreSlot[static_cast<size_t>(core)] == process.pID)
	{
		context.coreSlot[static_cast<size_t>(core)] = -1;
	}

    process.assignedCore = -1;
    
}
bool addressTranslator(Process& process, unsigned long long virtualAddress, size_t& physicalAdress, memoryContext& context)
{
	if (process.memoryViolated)
	{
		return false;
	}
    if (virtualAddress >= process.memorySize)
    {
		memoryAccessViolation(process, virtualAddress, context);
        return false;
    }

	unsigned long long pageNum = virtualAddress / context.config.memoryPerFrame;
	unsigned long long offset = virtualAddress % context.config.memoryPerFrame;
    if (!pageLoaded(process, pageNum, context.processes, context.frames, context.physicalMem, context.config, context.nextLoadOrder))
    {
        return false;
    }
	int frame = process.pageTable[static_cast<size_t>(pageNum)].frameIndex;
	physicalAdress = static_cast<size_t>(static_cast<unsigned long long>(frame) * context.config.memoryPerFrame + offset);
	return true;
}

bool memoryRead(Process& process, unsigned long long virtualAddress, uint16_t& value, memoryContext& context)
{
    if (process.memoryViolated)
    {
        return false;
    }
	if (virtualAddress >= process.memorySize || process.memorySize - virtualAddress < 2)
	{
		memoryAccessViolation(process, virtualAddress, context);
		return false;
	}
    uint8_t bytes[2];
	for (size_t i = 0; i < 2; i++)
	{
		size_t physicalAddress;
		if (!addressTranslator(process, virtualAddress + i, physicalAddress, context))
		{
			return false;
		}
		bytes[i] = context.physicalMem[physicalAddress];
	}
	value = static_cast<uint16_t>(bytes[0]) | (static_cast<uint16_t>(bytes[1]) << 8);
	return true;
}

bool memoryWrite(Process& process, unsigned long long virtualAddress, long long value, memoryContext& context)
{
    if(process.memoryViolated)
    {
        return false;
    }
	if (virtualAddress >= process.memorySize || process.memorySize - virtualAddress < 2)
	{
		memoryAccessViolation(process, virtualAddress, context);
		return false;
	}
	if (value < 0)
	{
		value = 0;
	}
    else if (value > 65535)
    {
        value = 65535;
    }

	uint16_t storedValue = static_cast<uint16_t>(value);
    for (size_t i = 0; i < 2; i++)
    {
		size_t physicalAddress;
		if (!addressTranslator(process, virtualAddress + i, physicalAddress, context))
		{
			return false;
		}
		context.physicalMem[physicalAddress] = static_cast<uint8_t>((storedValue >> (i * 8)) & 0xFF);
    }
    return true;
}

bool variableWriting(Process& process, const string& name, long long value, memoryContext& context)
{
	auto found = process.variableAddresses.find(name);
	bool isNew = found == process.variableAddresses.end();

    if (isNew && process.variableAddresses.size() >= 32)
    {
        return true;
    }

	unsigned long long address = isNew ? static_cast<unsigned long long>(process.variableAddresses.size()) * 2 : found->second;

	if (!memoryWrite(process, address, value, context))
	{
		return false;
	}
    if (isNew)
    {
		process.variableAddresses.emplace(name, address);
    }
    return true;
    
}

bool variableRead(Process& process, const string& name, uint16_t& value, memoryContext& context)
{
	auto found = process.variableAddresses.find(name);
	if (found == process.variableAddresses.end())
    {
        return false;
    }
	return memoryRead(process, found->second, value, context);
}

bool addressHexParsing(const string& input, unsigned long long& address)
{
    size_t start = 0;
	if (input.size() >= 2 && input[0] == '0' && (input[1] == 'x' || input[1] == 'X'))
	{
		start = 2;
	}
	if (start == input.size())
	{
		return false;
	}
	for (size_t i = start; i < input.size(); i++)
	{
		char c = input[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
		{
			return false;
		}
	}

	try {
		address = stoull(input, nullptr, 16);
        return true;
	}
	catch (const exception&)
	{
		return false;
	}
}

bool readOperand(Process& process, const string& operand, long long& value, memoryContext& context)
{
	if (operand.empty())
	{
		return false;
	}
    if ((operand[0] >= '0' && operand[0] <= '9') || (operand[0] == '-' || operand[0] == '+'))
    {
        try
        {
            size_t consumed = 0;
			long long number = stoll(operand, &consumed, 10);
			if (consumed != operand.size())
			{
				return false;
			}
            value = number;
            return true;

        }
		catch (const exception&)
		{
			return false;
		}
    }
	uint16_t storedValue = 0;
	if (!variableRead(process, operand, storedValue, context))
	{
		return false;
	}
	value = storedValue;
	return true;
}

enum class instructionResults
{
    COMPLETED, RETRY, INVALID, TERMINATED
};

instructionResults memoryOperationResults(bool success, const Process& process)
{
	if (success)
	{
		return instructionResults::COMPLETED;
	}
	if (process.memoryViolated)
	{
		return instructionResults::TERMINATED;
	}
	return instructionResults::RETRY;
}
instructionResults instructionOperand(Process& process, const string& operand, long long& value, memoryContext& context)
{
	if (readOperand(process, operand, value, context))
	{
		return instructionResults::COMPLETED;
	}
	if (process.memoryViolated)
	{
		return instructionResults::TERMINATED;
	}
    if (process.variableAddresses.count(operand) != 0)
    {
		return instructionResults::RETRY;
    }
	return instructionResults::INVALID;
}
instructionResults memoryExecutionInstruction(Process& process, const instructions& instruction, memoryContext& context)
{
    if (process.memoryViolated)
    {
        return instructionResults::TERMINATED;
    }
    if (instruction.args.size() != 2)
    {
        return instructionResults::INVALID;
    }
    switch (instruction.type)
    {
    case instructionsType::DECLARE:
    {
        if (process.variableAddresses.count(instruction.args[0]) == 0 && process.variableAddresses.size() >= 32)
        {
            return instructionResults::COMPLETED;
        }
        long long value = 0;
        instructionResults result = instructionOperand(process, instruction.args[1], value, context);
        if (result != instructionResults::COMPLETED)
        {
            return result;
        }
        return memoryOperationResults(variableWriting(process, instruction.args[0], value, context), process);

    }
    case instructionsType::READ:
    {
        if (process.variableAddresses.count(instruction.args[0]) == 0 && process.variableAddresses.size() >= 32)
        {
            return instructionResults::COMPLETED;
        }
        unsigned long long address = 0;
        if (!addressHexParsing(instruction.args[1], address))
        {
            return instructionResults::INVALID;
        }
        uint16_t value = 0;
        if (!memoryRead(process, address, value, context))
        {
            return memoryOperationResults(false, process);
        }
        return memoryOperationResults(variableWriting(process, instruction.args[0], value, context), process);
    }
    case instructionsType::WRITE:
    {
        unsigned long long address = 0;
        if (!addressHexParsing(instruction.args[0], address))
        {
            return instructionResults::INVALID;
        }
        long long value = 0;
        instructionResults result = instructionOperand(process, instruction.args[1], value, context);
        if (result != instructionResults::COMPLETED)
        {
            return result;
        }
        return memoryOperationResults(memoryWrite(process, address, value, context), process);
    }
    default:
        return instructionResults::INVALID;
    }
}

bool variablenameValidity(const string& name)
{
    if (name.empty()) return false;

    auto letter = [](char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        };
    if (!letter(name[0])) return false;

    for (char c : name)
    {
        if (!letter(c) && !(c >= '0' && c <= '9'))
        {
            return false;
        }
    }

    return true;
}

instructionResults arithmetic(Process& process, const instructions& instruction, memoryContext& context)
{
    if (instruction.args.size() != 3 || !variablenameValidity(instruction.args[0]))
    {
        return instructionResults::INVALID;
    }
    set<string> missingVariables;
    for (const string& argument : instruction.args)
    {
        if (variablenameValidity(argument) && process.variableAddresses.count(argument) == 0)
        {
            missingVariables.insert(argument);
        }
    }

    if (missingVariables.size() > 32 - process.variableAddresses.size())
    {
        return instructionResults::COMPLETED;
    }
        for (const string& name : missingVariables)
        {
            if (!variableWriting(process, name, 0, context))
            {
                return memoryOperationResults(false, process);
            }
        }
        long long left = 0;
        long long right = 0;
        instructionResults leftResult = instructionOperand(process, instruction.args[1], left, context);
        if (leftResult != instructionResults::COMPLETED)
        {
            return leftResult;
        }
        instructionResults rightResult = instructionOperand(process, instruction.args[2], right, context);
        if (rightResult != instructionResults::COMPLETED)
        {
            return rightResult;
        }

        left = clamp(left, 0LL, 65535LL);
        right = clamp(right, 0LL, 65535LL);

        long long value = instruction.type == instructionsType::ADD ? left + right : left - right;

        return memoryOperationResults(variableWriting(process, instruction.args[0], value, context), process);

    
}

    instructionResults printInstruction(Process & process, const instructions & instruction, memoryContext & context)
    {
        if (instruction.args.size() > 2)
        {
            return instructionResults::INVALID;
        }
        string message = instruction.args.empty() ? "Hello world from " + process.pName + " !" : instruction.args[0];
        if (instruction.args.size() == 2)
        {
            if (process.variableAddresses.count(instruction.args[1]) == 0)
            {
                return instructionResults::INVALID;
            }

            uint16_t value = 0;
            if (!variableRead(process, instruction.args[1], value, context))
            {
                return memoryOperationResults(false, process);
            }
            message += to_string(value);

        }
        process.logs.push_back(message);
        return instructionResults::COMPLETED;
    }
    instructionResults executeInstruction(Process & process, const instructions & instruction, memoryContext & context)
    {
        if (process.memoryViolated)
        {
            return instructionResults::TERMINATED;
        }
        switch (instruction.type)
        {
        case instructionsType::DECLARE:
        case instructionsType::READ:
        case instructionsType::WRITE:
            return memoryExecutionInstruction(process, instruction, context);
        case instructionsType::ADD:
        case instructionsType::SUBTRACT:
            return arithmetic(process, instruction, context);
        case instructionsType::PRINT:
            return printInstruction(process, instruction, context);
        default:
            return instructionResults::INVALID;
        }
    }

    string memoryViolatedMsg(const Process& process)
    {
        ostringstream message;
		message << "Process " << process.pName << " shut down due to memory access violation error that occurred at " << process.memoryErrorTime << ". 0x"
            << hex << process.invalidAddress << " invalid.";
        return message.str();
    }

    void showSMI(const Process& process)
    {
		cout << "\nProcess name: " << process.pName << "\nProcess ID: " << process.pID << "\nState: " << process.pState << "\nInstructions: " << process.currInstruction
            << " / " << process.totalInstructions << "\nProcess memory: " << process.memorySize << " bytes\n";

		cout << "\nPRINT logs: \n";
		for (const string& log : process.logs)
		{
			cout << log << "\n";
		}

		if (process.memoryViolated)
		{
			cout << memoryViolatedMsg(process) << "\n";
		}
        else if (process.pState == "FINISHED")
        {
            cout << "Finished !\n";
        }

    }

	void processScreen(int pid, vector<Process>& processes, mutex& processMutex)
	{
		system("cls");
        cout << "PROCESS SCREEN\n" << "use process-smi to refresh, or exit to return\n";
		auto refresh = [&]()
			{
				lock_guard<mutex> lock(processMutex);
				auto found = find_if(processes.begin(), processes.end(), [pid](const Process& p) { return p.pID == pid; });
				if (found == processes.end())
				{
					cout << "Process with PID " << pid << " not found.\n";
                    return false;
				}
				showSMI(*found);
                return !found->memoryViolated;
			};
		if (!refresh())
		{
			return;
		}
        string command;
        while (true)
        {
            cout << "screen:\\> ";
            if (!getline(cin, command) || command == "exit")
            {
                return;
            }
			if (command == "process-smi")
			{
				if (!refresh())
				{
					return;
				}
			}
			else
			{
				cout << "Unknown command: " << command << "\n";
			}
        }
	}

// ====================================
// Scheduler (Kyan)
// ====================================
void readyProcesses(vector<Process>& processes, queue<int>& readyQueue, vector<int>& coreSlot)
{
    for (int c = 0; c < static_cast<int>(coreSlot.size()); c++)
    {
        if (coreSlot[c] == -1 && !readyQueue.empty())
        {
            int pid = readyQueue.front();
            readyQueue.pop();

            for (Process& process : processes)
            {
                if (process.pID == pid)
                {
                    if (process.pState != "READY")
                    {
                        break;
                    }

                    process.assignedCore = c;
                    process.pState = "RUNNING";
                    process.quantumSlice = 0;
                    if (process.startTime.empty())
                    {
                        process.startTime = getTimestamp();
                    }
                    coreSlot[c] = pid;
                    //cout << "Process " << process.pName << " assigned to Core: " << c << "\n";
                    break;
                }
            }
        }
    }
}

void cpuSetup(int cID, vector<Process>& processes, vector<int>& coreSlot, vector<memoryFrame>& frames, vector<uint8_t>& physicalMem, const Config& config, unsigned long long& nextLoadOrder)
{
    int pid = coreSlot[cID];
    if (pid == -1)
    {
        return;
    }
	memoryContext context{ processes, frames, physicalMem, config, nextLoadOrder, coreSlot };
    for (Process& process : processes)
    {
        if (process.pID != pid)
        {
            continue;
        }

        if (process.pState != "RUNNING")
        {
            return;
        }
        if (process.currInstruction < process.totalInstructions)
        {
            instructionResults result = instructionResults::INVALID;
			if (process.currInstruction < process.instructions.size())
			{
				const instructions& instruction = process.instructions[static_cast<size_t>(process.currInstruction)];
				result = executeInstruction(process, instruction, context);
			}
            if (result == instructionResults::RETRY || result == instructionResults::TERMINATED)
            {
                return;
            }
			if (result == instructionResults::INVALID)
			{
				process.logs.push_back("Error: Invalid instruction at index " + to_string(process.currInstruction));
				processReleasing(process, frames);
				process.pState = "TERMINATED";
				process.finishTime = getTimestamp();
				process.assignedCore = -1;
				coreSlot[cID] = -1;
                return;
			}
            process.currInstruction++;
        }

        if (process.currInstruction >= process.totalInstructions)
        {
            processReleasing(process, frames);
            process.pState = "FINISHED";
            process.finishTime = getTimestamp();
            process.assignedCore = -1;

            coreSlot[cID] = -1;
        }
        return;
    }

}
// ====================================
// Process Listing (Kyan)
// ====================================
void screenLS(const vector<Process>& processes, const vector<int>& coreSlot)
{
    int coresUtilized = 0;
    for (int pid : coreSlot)
    {
        if (pid != -1)
        {
            coresUtilized++;
        }
    }
    int totalCores = static_cast<int>(coreSlot.size());
    int coresReady = totalCores - coresUtilized;

    double cpuUtil = 0;

    if (totalCores > 0)
    {
        cpuUtil = (static_cast<double>(coresUtilized) / totalCores) * 100;

    }
    cout << "\n CPU Utilization: " << fixed << setprecision(2) << cpuUtil << "%\n";
    cout << "Cores Used: " << coresUtilized << "\n";
    cout << "Cores Available: " << coresReady << "\n";

    cout << "\nRunning / Ready Processes: \n";

    for (const Process& p : processes)
    {
        if (p.pState != "FINISHED")
        {
            cout << p.pName << " | PID: " << p.pID << " | State: " << p.pState << " | " << p.currInstruction << "/" << p.totalInstructions << "\n";


        }
    }

    cout << "\nFinished processes:\n";

    for (const Process& p : processes)
    {
        if (p.pState == "FINISHED")
        {
            cout << p.pName << " | PID: " << p.pID << " | FINISHED" << " | " << p.currInstruction << "/" << p.totalInstructions << "\n";
        }
    }
    cout << "\n";
}

// ====================================
// CLI and Integration (Kyan)
// ====================================
int main() {
    std::string command;
    bool initialized = false;
    Config config;
    vector<uint8_t> physicalMem;
    vector<memoryFrame> frames;
    unsigned long long nextOrder = 0;
    vector<Process> processes;
    int nextpID = 1;
    queue<int> readyQueue;
    vector<int> coreSlot;
    mutex processMutex;
    atomic<bool> runningScheduler{ false };
    thread schedulerThread;

    std::cout << "====================================\n";
    std::cout << "       CSOPESY OS EMULATOR\n";
    std::cout << "====================================\n";
    std::cout << "System startup successful!\n\n";


    while (true)
    {
        cout << "root:\\> ";
        if (!getline(cin, command))
        {
            break;
        }

        if (command == "exit")
        {
            cout << "Exiting emulator...\n";
            break;
        }
        else if (command == "initialize")
        {
            if (initialized)
            {
                cout << "Already Initialized!\n";
                continue;
            }

            ifstream configFile("config.txt");

            if (!configFile.is_open())
            {
                std::cout << "ERROR: config.txt not found\n";
                continue;
            }
            std::string parameter;
            std::string value;
            set<string> foundParameters;
            bool duplicateParameter = false;
            bool unknownParameter = false;

            cout << "\nLoading Configuration...\n";
            try
            {
                while (configFile >> parameter >> value)
                {
                    const set<string> availableParameters = { "num-cpu", "scheduler", "quantum-cycles", "batch-process-freq", "min-ins", "max-ins", "delays-per-exec", "max-overall-mem", "mem-per-frame", "min-mem-per-proc", "max-mem-per-proc" };
                    if (availableParameters.count(parameter) == 0)
                    {
                        cout << "Error: Unknown parameter: " << parameter << "\n";

                        unknownParameter = true;
                        break;
                    }
                    if (foundParameters.count(parameter) > 0)
                    {
                        cout << "Error: Duplicate parameter detected: " << parameter << "\n";
                        duplicateParameter = true;
                        break;
                    }
                    foundParameters.insert(parameter);
                    if (parameter == "num-cpu")
                    {
                        unsigned long long cpuVal = parseConfigNum(value);

                        if (cpuVal > 128)
                        {
                            throw out_of_range("CPU count is over 128");
                        }
                        config.numCPU = static_cast<int>(cpuVal);
                    }
                    else if (parameter == "scheduler")
                    {
                        config.scheduler = value;
                    }
                    else if (parameter == "quantum-cycles")
                    {
                        config.quantumCycle = parseConfigNum(value);
                    }
                    else if (parameter == "batch-process-freq")
                    {
                        config.processFreq = parseConfigNum(value);
                    }
                    else if (parameter == "min-ins")
                    {
                        config.minIns = parseConfigNum(value);
                    }
                    else if (parameter == "max-ins")
                    {
                        config.maxIns = parseConfigNum(value);
                    }
                    else if (parameter == "delays-per-exec")
                    {
                        config.delays = parseConfigNum(value);
                    }
					else if (parameter == "max-overall-mem")
					{
						config.overallMemory = parseConfigNum(value);
					}
					else if (parameter == "mem-per-frame")
					{
						config.memoryPerFrame = parseConfigNum(value);
					}
					else if (parameter == "min-mem-per-proc")
					{
						config.minMemory = parseConfigNum(value);
					}
					else if (parameter == "max-mem-per-proc")
					{
						config.maxMemory = parseConfigNum(value);
					}
                    cout << parameter << " = " << value << "\n";
                }
            }
            catch (const std::exception& e)
            {
                cout << "Error: Invalid number value in config file\n";
                configFile.close();
                continue;
            }
            
            if (unknownParameter)
            {
                configFile.close();
                continue;
            }
            if (duplicateParameter)
            {
                configFile.close();
                continue;
            }
            configFile.close();


            const set<string> parameterChecking = { "num-cpu", "scheduler", "quantum-cycles", "batch-process-freq", "min-ins", "max-ins", "delays-per-exec", "max-overall-mem", "mem-per-frame", "min-mem-per-proc", "max-mem-per-proc" };
             

            bool missingParameters = false;
            for (const string& required : parameterChecking)
            {
                if (foundParameters.count(required) == 0)
                {
                    cout << "Error: Missing parameter: " << required << "\n";
                    missingParameters = true;
                }
            }
            if (missingParameters)
            {
                continue;
            }

            if (config.numCPU < 1 || config.numCPU > 128)
            {
                cout << "Error: CPU count must be within 1 - 128 \n";
                continue;
            }

            if (config.scheduler != "fcfs" && config.scheduler != "rr")
            {
                cout << "Error: Invalid scheduler, please use fcfs or rr\n";
                continue;
            }
            
            if (config.minIns == 0 || config.maxIns == 0)
            {
                cout << "Error: Instruction count must be greater than 0\n";
                continue;
            }
            if (config.minIns > config.maxIns)
            {
                cout << "Error: min-ins cannot be greater than max-ins\n";
                continue;
            }
            if (config.quantumCycle == 0)
            {
                cout << "Error: quantum-cycles must be greater than 0\n";
                continue;
            }
            if (config.processFreq == 0)
            {
                cout << "Error: batch-process-freq must be greater than 0\n";
                continue;
            }

			if (!validMemory(config.overallMemory) || !validMemory(config.memoryPerFrame) || !validMemory(config.minMemory) || !validMemory(config.maxMemory))
			{
				cout << "Error: Memory values must be powers of 2 between 64 and 65536 bytes\n";
				continue;
			}
			if (config.memoryPerFrame > config.overallMemory)
			{
				cout << "Error: mem-per-frame cannot be greater than max-overall-mem\n";
				continue;
			}
			if (config.minMemory > config.maxMemory)
			{
				cout << "Error: min-mem-per-proc cannot be greater than max-mem-per-proc\n";
				continue;
			}




            cout << "\nStored CPU count: " << config.numCPU << "\n";
            cout << "Stored Scheduler: " << config.scheduler << "\n";
            cout << "Stored Quantum: " << config.quantumCycle << "\n";
            coreSlot.assign(config.numCPU, -1);
            cout << "\nCPU cores have been initialized: " << coreSlot.size() << "\n";
            {
				ofstream backingFile("csopesy-backing-store.txt", ios::trunc);
				if (!backingFile)
				{
					cout << "Error: Could not create backing store file!";
					continue;
				}
                backingFile.close();
                if (backingFile.fail())
                {
                    cout << "Error: Could not close backing store!";
                    continue;
                }
            }
            nextOrder = 0;
            physicalMem.assign(static_cast<size_t>(config.overallMemory), 0);
            frames.assign(static_cast<size_t>(config.overallMemory / config.memoryPerFrame), memoryFrame{});
            initialized = true;
            runningScheduler = true;
            schedulerThread = thread([&]()
                {
                    while (runningScheduler)
                    {
                        {

                        
                        lock_guard<mutex> lock(processMutex);
                        readyProcesses(processes, readyQueue, coreSlot);
                        for (int c = 0; c < static_cast<int>(coreSlot.size());
                            c++)
                        {
                            int pid = coreSlot[c];
                            if (pid == -1)
                            {
                                continue;
                            }
                            cpuSetup(c, processes, coreSlot, frames, physicalMem, config, nextOrder);

                            if (coreSlot[c] != pid)
                            {
                                continue;
                            }

                            if (config.scheduler == "rr")
                            {
                                for (Process& process : processes)
                                {
                                    if (process.pID != pid)
                                    {
                                        continue;
                                    }
                                    process.quantumSlice++;
                                    if (process.quantumSlice >= config.quantumCycle)
                                    {
                                        process.pState = "READY";

                                        ofstream rrlog("rr-debug.txt", ios::app);
                                        rrlog << process.pName << " | Instructions compeleted: " << process.currInstruction << " | Quantum used: " << process.quantumSlice << "\n";

                                        rrlog.close();
                                        process.assignedCore = -1;
                                        process.quantumSlice = 0;
                                        coreSlot[c] = -1;
                                        readyQueue.push(pid);
                                        //cout << "RR: " << process.pName << " returned to the ready queue \n ";


                                    }
                                    break;
                                }
                            }
                        }
                    }
                    this_thread::sleep_for(chrono::milliseconds(200));
                        }
                });
            cout << "\nInitialization successful!\n\n";
        }

        else if (!initialized)
        {
            cout << "System is not initialized!\n";
        }
        else if (command.rfind("screen -s ", 0) == 0)
        {
            unique_lock<mutex> lock(processMutex);
            istringstream args(command.substr(10));
            string pName;
            string memoryText;
            string extraArg;
			if (!(args >> pName >> memoryText) || (args >> extraArg))
			{
				cout << "Error: Invalid command format. Usage: screen -s <process_name> <memory_size>\n";
				continue;
			}
			unsigned long long memorySize = 0;
            try
            {
				memorySize = parseConfigNum(memoryText);
				if (!validMemory(memorySize))
				{
					throw invalid_argument("Invalid memory size value");
				}

			}
            catch (const exception&)
            {
                cout << "Error: Invalid memory allocation\n";
                continue;
            }

            bool nameAlreadyExists = false;
            for (const Process& process : processes)
            {
                if (process.pName == pName)
                {
                    nameAlreadyExists = true;
                    break;
                }
            }
            if (nameAlreadyExists)
            {
                cout << "Error: Name already exists! \n";
                continue;
            }
            Process newProcess = createProcess(nextpID++, pName, config.minIns);
            newProcess.memorySize = memorySize; 
            unsigned long long pageCount = (memorySize + config.memoryPerFrame - 1) / config.memoryPerFrame;
            newProcess.pageTable.resize(static_cast<size_t>(pageCount));
			newProcess.instructions = genInstructions(newProcess.totalInstructions, newProcess.memorySize);
            processes.push_back(newProcess);
            readyQueue.push(newProcess.pID);

            cout << "\nProcess was created successfully!\n";
            cout << "Process Name: " << newProcess.pName << "\n";
            cout << "Process ID: " << newProcess.pID << "\n";
            cout << "State: " << newProcess.pState << "\n";
            cout << "Instructions: " << newProcess.currInstruction << " / " << newProcess.totalInstructions << "\n\n";
			cout << "Requested Memory: " << newProcess.memorySize << " bytes\n";
			lock.unlock();
			processScreen(newProcess.pID, processes, processMutex);
        }
        else if (command == "screen -r" || command.rfind("screen -r ", 0) == 0)
        {
			istringstream args(command.substr(9));
            string name;
            string extra;

            if (!(args >> name) || (args >> extra))
            {
                cout << "Usage: screen -r <process_name>\n";
                continue;
            }

			int pid = -1;
			{
				lock_guard<mutex> lock(processMutex);
				auto found = find_if(processes.begin(), processes.end(), [&name](const Process& p) { return p.pName == name; });
				if (found == processes.end())
				{
					cout << "Process " << name << " not found\n";
					continue;
				}
                else if (found->memoryViolated)
                {
					cout << memoryViolatedMsg(*found) << "\n";
                }
                else if (found->pState == "FINISHED" || found->pState == "TERMINATED")
                {
                    cout << "Process " << name << " not found\n";
                }
                else
                {
                    pid = found->pID;
                }
			}
            if (pid != -1)
            {
                processScreen(pid, processes, processMutex);
            }
        }
        else if (command == "screen -ls")
        {
            lock_guard<mutex> lock(processMutex);
            screenLS(processes, coreSlot);
        }

        else
        {
            cout << "Unkown command.\n";
        }
    }
    runningScheduler = false;
    if (schedulerThread.joinable())
    {
        schedulerThread.join();
    }
    return 0;
}
