#include <stdexcept>
#include <iostream>
#include <map>
#include <filesystem>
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
#include <cctype>
#include <random>
#include <limits>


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
// (MJ)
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
    if (number > 4294967296ULL)
    {
        throw out_of_range("Number exceed allowed range");
    }
    return number;
}

bool validMemory(unsigned long long bytes)
{
	return bytes >= 64 && bytes <= 65536 && (bytes & (bytes - 1)) == 0;

}

string trimWhitespace(const string& str)
{
    size_t start = 0;
    while (start < str.size() && isspace(static_cast<unsigned char>(str[start])))
    {
        start++;
    }
    size_t end = str.size();
    while (end > start && isspace(static_cast<unsigned char>(str[end - 1])))
    {
        end--;
    }
    return str.substr(start, end - start);
}

mt19937_64& globalRng()
{
    static mt19937_64 rng(random_device{}());
    return rng;
}

unsigned long long randomInRange(unsigned long long low, unsigned long long high)
{
    if (low >= high)
    {
        return low;
    }
    uniform_int_distribution<unsigned long long> dist(low, high);
    return dist(globalRng());
}

unsigned long long randomPowerOfTwoMemory(unsigned long long minMem, unsigned long long maxMem)
{
    unsigned int minExp = 0;
    unsigned int maxExp = 0;
    while ((1ULL << minExp) < minMem)
    {
        minExp++;
    }
    while ((1ULL << maxExp) < maxMem)
    {
        maxExp++;
    }
    if (minExp >= maxExp)
    {
        return minMem;
    }
    uniform_int_distribution<unsigned int> dist(minExp, maxExp);
    return 1ULL << dist(globalRng());
}

bool variablenameValidity(const string& name);
bool addressHexParsing(const string& input, unsigned long long& address);
bool isIntegerLiteral(const string& token);
bool isValidOperandSyntax(const string& token);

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

// Position inside a FOR body (Jek)
struct loopFrame
{
    size_t forIndex = 0;
    unsigned int iterationsLeft = 0;
    size_t position = 0;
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
    unsigned int sleepTicksRemaining = 0;
    size_t topPosition = 0;
    vector<loopFrame> loopStack;
    unsigned long long delayTicksRemaining = 0;

};

size_t workingSetPageCount(const Process& process, const Config& config, size_t frameCount)
{
    if (process.pageTable.size() > frameCount)
    {
        return process.pageTable.size();
    }

    size_t perCore = max<size_t>(1, frameCount / static_cast<size_t>(max(1, config.numCPU)));

    return min(process.pageTable.size(), perCore);
}

bool isMemReady(const Process& process, const Config& config, size_t frameCount)
{
    size_t target = workingSetPageCount(process, config, frameCount);

    return all_of(process.pageTable.begin(), process.pageTable.begin() + target, [](const pageEntry& page) { return page.present; });
}

int runningCoreCount(const vector<Process>& processes, const vector<int>& coreSlot)
{
    int count = 0;

    for (int pid : coreSlot)
    {
        auto process = find_if(processes.begin(), processes.end(), [pid](const Process& p) { return p.pID == pid; });

        if (pid != -1 && process != processes.end() && process->pState == "RUNNING")
        {
            count++;
        }
    }

    return count;
}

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
// Random instruction generation (Jek)
// ====================================
const int maxForDepth = 3;
const unsigned long long maxCustomExecuted = numeric_limits<unsigned long long>::max();

// Fills block with instructions whose total executed count (FOR bodies x repeats) is exactly budget
void fillInstructionBlock(vector<instructions>& block, unsigned long long budget, int depth, unsigned long long memorySize, set<string>& declared)
{
    unsigned long long lowestAddress = memorySize > 64 ? 64 : memorySize - 2;

    while (budget > 0)
    {
        instructions instruction;
        unsigned long long choice = randomInRange(0, 7);
        unsigned long long variableCount = min(6ULL, memorySize / 2);
        string variable = "var" + to_string(randomInRange(0, variableCount - 1));

        if (choice == 5 && (depth >= maxForDepth || budget < 2))
        {
            choice = 3;
        }
        if (choice == 3 && declared.empty())
        {
            choice = 0;
        }

        switch (choice)
        {
        case 0:
            instruction.type = instructionsType::DECLARE;
            instruction.args = { variable, to_string(randomInRange(0, 65535)) };
            declared.insert(variable);
            break;
        case 1:
        case 2:
        {
            instruction.type = choice == 1 ? instructionsType::ADD : instructionsType::SUBTRACT;
            string left = declared.empty() ? to_string(randomInRange(0, 100)) : *next(declared.begin(), static_cast<long>(randomInRange(0, declared.size() - 1)));
            string right = (randomInRange(0, 1) == 0 || declared.empty()) ? to_string(randomInRange(0, 100)) : *next(declared.begin(), static_cast<long>(randomInRange(0, declared.size() - 1)));
            instruction.args = { variable, left, right };
            declared.insert(variable);
            break;
        }
        case 3:
        {
            instruction.type = instructionsType::PRINT;
            instruction.args.clear();
            break;
        }
        case 4:
            instruction.type = instructionsType::SLEEP;
            instruction.args = { to_string(randomInRange(1, 5)) };
            break;
        case 5:
        {
            instruction.type = instructionsType::FOR;
            instruction.repeats = static_cast<unsigned int>(randomInRange(2, min<unsigned long long>(5, budget)));
            unsigned long long bodyBudget = randomInRange(1, budget / instruction.repeats);
            fillInstructionBlock(instruction.body, bodyBudget, depth + 1, memorySize, declared);
            budget -= static_cast<unsigned long long>(instruction.repeats) * bodyBudget - 1;
            break;
        }
        case 6:
        case 7:
        {
            unsigned long long address = lowestAddress + 2 * randomInRange(0, (memorySize - 2 - lowestAddress) / 2);
            ostringstream hexAddress;
            hexAddress << "0x" << hex << address;
            if (choice == 6)
            {
                instruction.type = instructionsType::READ;
                instruction.args = { variable, hexAddress.str() };
                declared.insert(variable);
            }
            else
            {
                instruction.type = instructionsType::WRITE;
                instruction.args = { hexAddress.str(), declared.empty() ? to_string(randomInRange(0, 65535)) : *declared.begin() };
            }
            break;
        }
        }
        block.push_back(instruction);
        budget--;
    }
}

vector<instructions> genRandomInstructions(unsigned long long count, unsigned long long memorySize)
{
    if (memorySize < 2)
    {
        throw invalid_argument("Memory size must be at least 2 bytes");
    }
    vector<instructions> program;
    set<string> declared;
    fillInstructionBlock(program, count, 0, memorySize, declared);
    return program;
}

vector<string> splitInstructionArgs(const string& rawArgs)
{
    vector<string> tokens;
    string current;
    bool inQuotes = false;

    for (size_t i = 0; i < rawArgs.size(); i++)
    {
        char c = rawArgs[i];
        if (c == '"' && (i == 0 || rawArgs[i - 1] != '\\'))
        {
            inQuotes = !inQuotes;
            current += c;
        }
        else if (!inQuotes && (isspace(static_cast<unsigned char>(c)) || c == ','))
        {
            if (!current.empty())
            {
                tokens.push_back(current);
                current.clear();
            }
        }
        else
        {
            current += c;
        }
    }
    if (!current.empty())
    {
        tokens.push_back(current);
    }
    return tokens;
}

bool parsePrintExpression(const string& exprRaw, vector<string>& outTokens)
{
    string expr = trimWhitespace(exprRaw);
    if (expr.empty())
    {
        return true;
    }

    vector<string> segments;
    string current;
    bool inQuotes = false;

    for (size_t i = 0; i < expr.size(); i++)
    {
        char c = expr[i];
        if (c == '"' && (i == 0 || expr[i - 1] != '\\'))
        {
            inQuotes = !inQuotes;
            current += c;
        }
        else if (!inQuotes && c == '+')
        {
            segments.push_back(trimWhitespace(current));
            current.clear();
        }
        else
        {
            current += c;
        }
    }
    if (inQuotes)
    {
        return false;
    }
    segments.push_back(trimWhitespace(current));

    for (const string& seg : segments)
    {
        if (seg.empty())
        {
            return false;
        }
        if (seg.size() >= 2 && seg.front() == '"' && seg.back() == '"')
        {
            string literal;
            for (size_t i = 1; i + 1 < seg.size(); i++)
            {
                if (seg[i] == '\\' && i + 1 < seg.size() - 1 && seg[i + 1] == '"')
                {
                    literal += '"';
                    i++;
                }
                else
                {
                    literal += seg[i];
                }
            }
            outTokens.push_back("S:" + literal);
        }
        else if (variablenameValidity(seg))
        {
            outTokens.push_back("V:" + seg);
        }
        else
        {
            return false;
        }
    }
    return true;
}

// Recursive pars for FOR loop (Jek)
bool parseStatementList(const string& text, int forDepth, vector<instructions>& out);

bool parseSingleInstruction(const string& rawLine, instructions& outInst, int forDepth)
{
    string line = trimWhitespace(rawLine);
    if (line.empty())
    {
        return false;
    }

    size_t opEnd = 0;
    while (opEnd < line.size() && !isspace(static_cast<unsigned char>(line[opEnd])) && line[opEnd] != '(')
    {
        opEnd++;
    }

    string opcode = line.substr(0, opEnd);
    for (char& c : opcode)
    {
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }

    string rest = trimWhitespace(line.substr(opEnd));

    if (opcode == "PRINT")
    {
        outInst.type = instructionsType::PRINT;
        outInst.args.clear();
        if (rest.empty())
        {
            return true;
        }
        if (rest.front() == '(')
        {
            if (rest.back() != ')' || rest.size() < 2)
            {
                return false;
            }
            return parsePrintExpression(rest.substr(1, rest.size() - 2), outInst.args);
        }
        return parsePrintExpression(rest, outInst.args);
    }

    // Nested FOR loops (Jek)
    if (opcode == "FOR")
    {
        if (forDepth >= maxForDepth || rest.size() < 2 || rest.front() != '(' || rest.back() != ')')
        {
            return false;
        }
        string inner = trimWhitespace(rest.substr(1, rest.size() - 2));
        if (inner.empty() || inner.front() != '[')
        {
            return false;
        }

        size_t close = string::npos;
        bool inQuotes = false;
        int bracketDepth = 0;
        for (size_t i = 0; i < inner.size(); i++)
        {
            char c = inner[i];
            if (c == '"' && (i == 0 || inner[i - 1] != '\\'))
            {
                inQuotes = !inQuotes;
            }
            else if (!inQuotes && c == '[')
            {
                bracketDepth++;
            }
            else if (!inQuotes && c == ']')
            {
                bracketDepth--;
                if (bracketDepth == 0)
                {
                    close = i;
                    break;
                }
            }
        }
        if (close == string::npos)
        {
            return false;
        }

        string after = trimWhitespace(inner.substr(close + 1));
        if (after.empty() || after.front() != ',')
        {
            return false;
        }
        unsigned long long repeats = 0;
        try
        {
            repeats = parseConfigNum(trimWhitespace(after.substr(1)));
        }
        catch (const exception&)
        {
            return false;
        }
        if (repeats == 0 || repeats > 4294967295ULL)
        {
            return false;
        }

        outInst.type = instructionsType::FOR;
        outInst.repeats = static_cast<unsigned int>(repeats);
        outInst.args.clear();
        outInst.body.clear();
        return parseStatementList(inner.substr(1, close - 1), forDepth + 1, outInst.body);
    }

    if (!rest.empty() && rest.front() == '(')
    {
        if (rest.back() != ')' || rest.size() < 2)
        {
            return false;
        }
        rest = trimWhitespace(rest.substr(1, rest.size() - 2));
    }

    vector<string> args = splitInstructionArgs(rest);

    if (opcode == "DECLARE")
    {
        if (args.size() != 2 || !variablenameValidity(args[0]) || !isValidOperandSyntax(args[1]))
        {
            return false;
        }
        outInst.type = instructionsType::DECLARE;
        outInst.args = args;
        return true;
    }
    if (opcode == "ADD" || opcode == "SUBTRACT")
    {
        if (args.size() != 3 || !variablenameValidity(args[0]) || !isValidOperandSyntax(args[1]) || !isValidOperandSyntax(args[2]))
        {
            return false;
        }
        outInst.type = (opcode == "ADD") ? instructionsType::ADD : instructionsType::SUBTRACT;
        outInst.args = args;
        return true;
    }
    if (opcode == "READ")
    {
        unsigned long long addr = 0;
        if (args.size() != 2 || !variablenameValidity(args[0]) || !addressHexParsing(args[1], addr))
        {
            return false;
        }
        outInst.type = instructionsType::READ;
        outInst.args = args;
        return true;
    }
    if (opcode == "WRITE")
    {
        unsigned long long addr = 0;
        if (args.size() != 2 || !addressHexParsing(args[0], addr) || !isValidOperandSyntax(args[1]))
        {
            return false;
        }
        outInst.type = instructionsType::WRITE;
        outInst.args = args;
        return true;
    }
    if (opcode == "SLEEP")
    {
        if (args.size() != 1 || !isIntegerLiteral(args[0]))
        {
            return false;
        }
        long long ticks = stoll(args[0]);
        if (ticks < 0 || ticks > 255)
        {
            return false;
        }
        outInst.type = instructionsType::SLEEP;
        outInst.args = args;
        return true;
    }

    return false;
}

bool splitStatements(const string& text, vector<string>& statements)
{
    statements.clear();
    string current;
    bool inQuotes = false;
    int depth = 0;

    for (size_t i = 0; i < text.size(); i++)
    {
        char c = text[i];
        if (c == '"' && (i == 0 || text[i - 1] != '\\'))
        {
            inQuotes = !inQuotes;
            current += c;
        }
        else if (!inQuotes && (c == '(' || c == '['))
        {
            depth++;
            current += c;
        }
        else if (!inQuotes && (c == ')' || c == ']'))
        {
            depth--;
            if (depth < 0)
            {
                return false;
            }
            current += c;
        }
        else if (!inQuotes && depth == 0 && c == ';')
        {
            statements.push_back(trimWhitespace(current));
            current.clear();
        }
        else
        {
            current += c;
        }
    }
    if (inQuotes || depth != 0)
    {
        return false;
    }

    string trailing = trimWhitespace(current);
    if (!trailing.empty())
    {
        statements.push_back(trailing);
    }
    return true;
}

bool parseStatementList(const string& text, int forDepth, vector<instructions>& out)
{
    vector<string> statements;
    if (!splitStatements(text, statements) || statements.empty())
    {
        return false;
    }
    for (const string& stmt : statements)
    {
        instructions parsed;
        if (!parseSingleInstruction(stmt, parsed, forDepth))
        {
            return false;
        }
        out.push_back(parsed);
    }
    return true;
}
// (Mj)
bool parseCustomInstructionsBlock(const string& rawBlock, vector<instructions>& outProgram)
{
    outProgram.clear();

    string unescaped;
    unescaped.reserve(rawBlock.size());
    for (size_t i = 0; i < rawBlock.size(); i++)
    {
        if (rawBlock[i] == '\\' && i + 1 < rawBlock.size() && rawBlock[i + 1] == '"')
        {
            unescaped += '"';
            i++;
        }
        else
        {
            unescaped += rawBlock[i];
        }
    }

    vector<string> statements;
    if (!splitStatements(unescaped, statements))
    {
        return false;
    }

    if (statements.empty() || statements.size() > 50)
    {
        return false;
    }

    for (const string& stmt : statements)
    {
        instructions parsed;
        if (!parseSingleInstruction(stmt, parsed, 0))
        {
            return false;
        }
        outProgram.push_back(parsed);
    }

    return outProgram.size() >= 1 && outProgram.size() <= 50;
}

// Counts how many instructions the program executes once FOR bodies are repeated (Jek)
bool countExecuted(const vector<instructions>& block, unsigned long long& total)
{
    total = 0;
    for (const instructions& instruction : block)
    {
        unsigned long long amount = 1;
        if (instruction.type == instructionsType::FOR)
        {
            unsigned long long bodyCount = 0;
            if (!countExecuted(instruction.body, bodyCount))
            {
                return false;
            }
            if (bodyCount > maxCustomExecuted / instruction.repeats)
            {
                return false;
            }
            amount = bodyCount * instruction.repeats;
        }
		if (amount > maxCustomExecuted - total)
		{
			return false;
		}
		total += amount;
    }
    return true;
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

Process genAutoProcess(int pid, const Config& config, const vector<Process>& existingProcesses)
{
    ostringstream nameBuilder;
    nameBuilder << "process" << setw(2) << setfill('0') << pid;
	const string baseName = nameBuilder.str();
    string candidateName = baseName;
    unsigned long long suffix = 1;
	while (any_of(existingProcesses.begin(), existingProcesses.end(), [&candidateName](const Process& p) { return p.pName == candidateName; }))
	{
		candidateName = baseName + "_" + to_string(suffix++);
	}
    unsigned long long insCount = randomInRange(config.minIns, config.maxIns);
    unsigned long long memSize = randomPowerOfTwoMemory(config.minMemory, config.maxMemory);

    Process newProcess = createProcess(pid, candidateName, insCount);
    newProcess.memorySize = memSize;
    unsigned long long pageCount = (memSize + config.memoryPerFrame - 1) / config.memoryPerFrame;
    newProcess.pageTable.resize(static_cast<size_t>(pageCount));
    newProcess.instructions = genRandomInstructions(newProcess.totalInstructions, newProcess.memorySize);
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

map<pair<int, unsigned long long>, streampos> backingStoreIndex;
fstream backingStoreFile;

bool clearBS()
{
    if (backingStoreFile.is_open())
        backingStoreFile.close();

    backingStoreFile.clear();
    backingStoreIndex.clear();
    backingStoreFile.open("csopesy-backing-store.txt",
        ios::in | ios::out | ios::trunc);

    return backingStoreFile.is_open();
}

bool storePage(int processID, unsigned long long pageNum, const vector<uint8_t>& bytes)
{
    if (!backingStoreFile.is_open())
    {
        return false;
    }
    auto& file = backingStoreFile;
    file.clear();
    file.seekp(0, ios::end);

    streampos offset = file.tellp();
    if (offset == streampos(-1))
    {
        return false;
    }
    file << processID << ' ' << pageNum << ' ' << bytes.size();
    for (uint8_t byte : bytes)
    {
        file << ' ' << static_cast<unsigned int>(byte);
    }
    file << '\n';
    file.flush();

    if (file.fail())
    {
        return false;
    }
    backingStoreIndex[{processID, pageNum}] = offset;
    return true;
}

bool loadStoredPage(int processID, unsigned long long pageNum, size_t pageSize, vector<uint8_t>& bytes)
{
    bytes.assign(pageSize, 0);
    if (!backingStoreFile.is_open())
    {
        return false;
    }

    auto& file = backingStoreFile;
    auto saved = backingStoreIndex.find({ processID, pageNum });

    if (saved == backingStoreIndex.end())
    {
        return true;
    }
    file.clear();
    file.seekg(saved->second);
    int storedID;
    unsigned long long storedPage;
    size_t storedSize;

    if (!(file >> storedID >> storedPage >> storedSize) || storedID != processID || storedPage != pageNum || storedSize != pageSize)
    {
        return false;
    }

    for (size_t i = 0; i < pageSize; i++)
    {
        unsigned int value;
        if (!(file >> value) || value > 255)
        {
            return false;
        }

        bytes[i] = static_cast<uint8_t>(value);
    }

    return true;
}


bool pageLoaded(Process& process, unsigned long long pageNum, vector<Process>& processes, vector<memoryFrame>& frames, vector<uint8_t>& physicalMem, const Config& config, unsigned long long& nextLoadOrder, unsigned long long& numPagedIn, unsigned long long& numPagedOut)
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
        bool selectedNeeded = true;

        for (size_t i = 0; i < frames.size(); i++)
        {
            auto owner = find_if(processes.begin(), processes.end(),[&](const Process& p)
                {
                    return p.pID == frames[i].processID;
                });

            bool needed = owner != processes.end() && owner->assignedCore >= 0 && (owner->pState == "RUNNING" || owner->pState == "WAITING") && frames[i].pageNum < workingSetPageCount(*owner, config, frames.size());

            bool protectedPage = frames.size() >= static_cast<size_t>(max(1, config.numCPU)) && needed && owner->pID != process.pID && owner->pState == "RUNNING" && isMemReady(*owner, config, frames.size());

            if (protectedPage)
            {
                continue;
            }
                

            if (selectedFrame == frames.size() || (selectedNeeded && !needed) || (selectedNeeded == needed && frames[i].loadOrder < frames[selectedFrame].loadOrder))
            {
                selectedFrame = i;
                selectedNeeded = needed;
            }
        }

        if (selectedFrame == frames.size())
            return false;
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
        numPagedOut++;
        victimOwner->pageTable[static_cast<size_t>(victimPage.pageNum)] = pageEntry{};
        if (victimOwner->pState == "RUNNING" && victimOwner->assignedCore >= 0 && victimPage.pageNum < workingSetPageCount(*victimOwner, config, frames.size()))
        {
            victimOwner->pState = "WAITING";
        }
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
    numPagedIn++;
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
    unsigned long long& numPagedIn;
    unsigned long long& numPagedOut;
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
    if (!pageLoaded(process, pageNum, context.processes, context.frames, context.physicalMem, context.config, context.nextLoadOrder, context.numPagedIn, context.numPagedOut))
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

bool isIntegerLiteral(const string& token)
{
    if (token.empty()) return false;
    size_t start = (token[0] == '-' || token[0] == '+') ? 1 : 0;
    if (start == token.size()) return false;
    for (size_t i = start; i < token.size(); i++)
    {
        if (token[i] < '0' || token[i] > '9') return false;
    }
    try
    {
        size_t consumed = 0;
        (void)stoll(token, &consumed, 10);
        return consumed == token.size();
    }
    catch (const exception&)
    {
        return false;
    }
}

bool isValidOperandSyntax(const string& token)
{
    return variablenameValidity(token) || isIntegerLiteral(token);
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
    COMPLETED, RETRY, INVALID, TERMINATED, SLEEPING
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

    instructionResults printInstruction(Process& process, const instructions& instruction, memoryContext& context)
    {
        if (instruction.args.empty())
        {
            process.logs.push_back("Hello world from " + process.pName + " !");
            return instructionResults::COMPLETED;
        }

        string message;
        for (const string& token : instruction.args)
        {
            if (token.rfind("S:", 0) == 0)
            {
                message += token.substr(2);
            }
            else if (token.rfind("V:", 0) == 0)
            {
                string varName = token.substr(2);
                if (process.variableAddresses.count(varName) == 0)
                {
                    return instructionResults::INVALID;
                }
                uint16_t value = 0;
                if (!variableRead(process, varName, value, context))
                {
                    return memoryOperationResults(false, process);
                }
                message += to_string(value);
            }
            else
            {
                return instructionResults::INVALID;
            }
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
        case instructionsType::SLEEP: // SLEEP gives up the core until it wakes
        {
            if (instruction.args.size() != 1 || !isIntegerLiteral(instruction.args[0]))
            {
                return instructionResults::INVALID;
            }
            long long ticks = stoll(instruction.args[0]);
            if (ticks < 0 || ticks > 255)
            {
                return instructionResults::INVALID;
            }
            if (ticks == 0)
            {
                return instructionResults::COMPLETED;
            }
            process.sleepTicksRemaining = static_cast<unsigned int>(ticks);
            return instructionResults::SLEEPING;
        }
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
    void showMainProcessSMI( const vector<Process>& processes, const vector<int>& coreSlot, const vector<memoryFrame>& frames, const Config& config)
    {
        int coresUsed = runningCoreCount(processes, coreSlot);
        int totalCores = static_cast<int>(coreSlot.size());
        int cpuUtil = (totalCores > 0) ? static_cast<int>((static_cast<double>(coresUsed) / totalCores) * 100.0 + 0.5) : 0;

        unsigned long long occupiedFrames = 0;
        unordered_map<int, unsigned long long> framesPerPid;
        for (const memoryFrame& frame : frames)
        {
            if (frame.processID != -1)
            {
                occupiedFrames++;
                framesPerPid[frame.processID]++;
            }
        }

        unsigned long long usedMemory = occupiedFrames * config.memoryPerFrame;
        unsigned long long totalMemory = config.overallMemory;
        int memUtil = (totalMemory > 0) ? static_cast<int>((static_cast<double>(usedMemory) / totalMemory) * 100.0 + 0.5) : 0;

        cout << "\n--------------------------------------------\n";
        cout << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n";
        cout << "--------------------------------------------\n";
        cout << "CPU-Util: " << cpuUtil << "%\n";
        cout << "Memory Usage: " << usedMemory << "B / " << totalMemory << "B\n";
        cout << "Memory Util: " << memUtil << "%\n\n";
        cout << "============================================\n";
        cout << "Running processes and memory usage:\n";
        cout << "--------------------------------------------\n";

        bool anyListed = false;
        for (const Process& p : processes)
        {
            if (p.pState == "RUNNING" || p.pState == "READY" || p.pState == "SLEEPING" || p.pState == "WAITING")
            {
                unsigned long long procMem = framesPerPid[p.pID] * config.memoryPerFrame;
                cout << p.pName << " " << procMem << "B\n";
                anyListed = true;
            }
        }
        if (!anyListed)
        {
            cout << "No running processes.\n";
        }
        cout << "--------------------------------------------\n\n";
    }

    void showVmstat(
		const vector<Process>& processes,
        const vector<memoryFrame>& frames,
        const Config& config,
        unsigned long long idleCpuTicks,
        unsigned long long activeCpuTicks,
        unsigned long long totalCpuTicks,
        unsigned long long numPagedIn,
        unsigned long long numPagedOut)
    {
		unsigned long long activeProcesses = 0;
		unsigned long long inactiveProcesses = 0;
		unsigned long long finishedProcesses = 0;
		unsigned long long terminatedProcesses = 0;

		for (const Process& process : processes)
		{
			if (process.pState == "RUNNING" || process.pState == "READY")
			{
				activeProcesses++;
			}
            else if (process.pState == "SLEEPING" || process.pState == "WAITING")
			{
				inactiveProcesses++;
			}
			else if (process.pState == "FINISHED")
			{
				finishedProcesses++;
			}
			else if (process.pState == "TERMINATED")
			{
				terminatedProcesses++;
			}
		}

		cout << "\n";
		cout << setw(12) << activeProcesses << " active processes\n";
		cout << setw(12) << inactiveProcesses << " inactive processes\n";
		cout << setw(12) << finishedProcesses << " finished processes\n";
		cout << setw(12) << terminatedProcesses << " terminated processes\n";
        unsigned long long occupiedFrames = 0;
        for (const memoryFrame& frame : frames)
        {
            if (frame.processID != -1)
            {
                occupiedFrames++;
            }
        }

        unsigned long long totalMemory = config.overallMemory;
        unsigned long long usedMemory = occupiedFrames * config.memoryPerFrame;
        unsigned long long freeMemory = (totalMemory >= usedMemory) ? (totalMemory - usedMemory) : 0;

        cout << "\n";
        cout << setw(12) << totalMemory << " B total memory\n";
        cout << setw(12) << usedMemory << " B used memory\n";
        cout << setw(12) << freeMemory << " B free memory\n";
        cout << setw(12) << idleCpuTicks << " idle cpu ticks\n";
        cout << setw(12) << activeCpuTicks << " active cpu ticks\n";
        cout << setw(12) << totalCpuTicks << " total cpu ticks\n";
        cout << setw(12) << numPagedIn << " num paged in\n";
        cout << setw(12) << numPagedOut << " num paged out\n\n";
    }

// ====================================
// Scheduler (Kyan)
// ====================================
    void prepareMemory(vector<Process>& processes, vector<int>& coreSlot, queue<int>& readyQueue, vector<memoryFrame>& frames, vector<uint8_t>& physicalMem, const Config& config, unsigned long long& nextLoadOrder, unsigned long long& numPagedIn, unsigned long long& numPagedOut)
    {
        
        for (int round = 0; round < 32; round++)
        {
            bool attempted = false;

            for (int pid : coreSlot)
            {
                auto process = find_if(processes.begin(), processes.end(), [pid](const Process& p) { return p.pID == pid; });

                if (pid == -1 || process == processes.end())
                {
                    continue;

                }

                if (process->pState != "RUNNING" && process->pState != "WAITING")
                {
                    continue;
                }

                auto workingEnd = process->pageTable.begin() + workingSetPageCount(*process, config, frames.size());

                auto missing = find_if(process->pageTable.begin(), workingEnd, [](const pageEntry& page) { return !page.present; });

                if (missing == workingEnd)
                {
                    process->pState = "RUNNING";
                    continue;
                }

                process->pState = "WAITING";

                unsigned long long page = static_cast<unsigned long long> ( missing - process->pageTable.begin());

                if (!pageLoaded(*process, page, processes, frames, physicalMem, config, nextLoadOrder, numPagedIn, numPagedOut))
                {
                    continue;
                }
                   

                if (isMemReady(*process, config, frames.size()))
                {
                    process->pState = "RUNNING";

                }

                attempted = true;
            }

            if (!attempted)
                break;
        }

        for (int pid : coreSlot)
        {
            auto process = find_if(processes.begin(), processes.end(), [pid](const Process& p) { return p.pID == pid; });

            if (pid == -1 || process == processes.end())
            {
                continue;
            }
              

            if (process->pState != "RUNNING" && process->pState != "WAITING")
            {
                continue;
            }
                

            bool resident = isMemReady(*process, config, frames.size());
            process->pState = resident ? "RUNNING" : "WAITING";
        }

        for (size_t c = 0; c < coreSlot.size(); c++)
        {
            int pid = coreSlot[c];

            auto process = find_if(processes.begin(), processes.end(), [pid](const Process& p) { return p.pID == pid; });

            if (pid == -1 || process == processes.end() || process->pState != "WAITING")
            {
                continue;
            }
            process->assignedCore = -1;
            coreSlot[c] = -1;
            readyQueue.push(pid);
        }
    }

void readyProcesses(vector<Process>& processes, queue<int>& readyQueue, vector<int>& coreSlot, const Config& config)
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
                    if (process.pState != "READY" && process.pState != "WAITING")
                    {
                        break;
                    }
                    process.assignedCore = c;
                    process.pState = "WAITING";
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

// Moves SLEEPING processes toward READY; one call is one CPU tick
void wakeSleepingProcesses(vector<Process>& processes, queue<int>& readyQueue)
{
    for (Process& process : processes)
    {
        if (process.pState != "SLEEPING")
        {
            continue;
        }
        if (process.sleepTicksRemaining > 0)
        {
            process.sleepTicksRemaining--;
        }
        if (process.sleepTicksRemaining == 0)
        {
            process.pState = "READY";
            readyQueue.push(process.pID);
        }
    }
}

// FOR loop executio for the cursor
size_t& cursorPosition(Process& process)
{
    return process.loopStack.empty() ? process.topPosition : process.loopStack.back().position;
}

const vector<instructions>& currentBlock(const Process& process)
{
    const vector<instructions>* block = &process.instructions;
    for (const loopFrame& frame : process.loopStack)
    {
        block = &(*block)[frame.forIndex].body;
    }
    return *block;
}

// Return the next non-FOR instruction (Jek)
const instructions* peekInstruction(Process& process)
{
    while (true)
    {
        const vector<instructions>& block = currentBlock(process);
        size_t position = cursorPosition(process);

        if (position >= block.size())
        {
            if (process.loopStack.empty())
            {
                return nullptr;
            }
            loopFrame& frame = process.loopStack.back();
            frame.iterationsLeft--;
            if (frame.iterationsLeft == 0)
            {
                process.loopStack.pop_back();
            }
            else
            {
                frame.position = 0;
            }
            continue;
        }

        const instructions& instruction = block[position];
        if (instruction.type != instructionsType::FOR)
        {
            return &instruction;
        }
        cursorPosition(process)++;
        if (instruction.repeats > 0 && !instruction.body.empty())
        {
            process.loopStack.push_back(loopFrame{ position, instruction.repeats, 0 });
        }
    }
}

void advanceInstruction(Process& process)
{
    cursorPosition(process)++;
}

void cpuSetup(int cID, vector<Process>& processes, vector<int>& coreSlot, vector<memoryFrame>& frames, vector<uint8_t>& physicalMem, const Config& config, unsigned long long& nextLoadOrder, unsigned long long& numPagedIn, unsigned long long& numPagedOut)
{
    int pid = coreSlot[cID];
    if (pid == -1)
    {
        return;
    }
    memoryContext context{ processes, frames, physicalMem, config, nextLoadOrder, coreSlot, numPagedIn, numPagedOut };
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
        if (process.delayTicksRemaining > 0)
        {
            process.delayTicksRemaining--;
            return;
        }
        if (process.currInstruction < process.totalInstructions)
        {
            instructionResults result = instructionResults::INVALID;
			const instructions* instruction = peekInstruction(process);
			if (instruction != nullptr)
			{
				result = executeInstruction(process, *instruction, context);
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
            advanceInstruction(process); 
            if (result == instructionResults::SLEEPING)
            {
                process.pState = "SLEEPING";
                process.assignedCore = -1;
                coreSlot[cID] = -1;
                return;
            }
            process.delayTicksRemaining = config.delays; 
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
// Utilization report (Jek)
void utilReport(ostream& output, const vector<Process>& processes, const vector<int>& coreSlot)
{
    int coresUtilized = runningCoreCount(processes, coreSlot);
    int totalCores = static_cast<int>(coreSlot.size());
    int coresReady = totalCores - coresUtilized;

    double cpuUtil = 0;

    if (totalCores > 0)
    {
        cpuUtil = (static_cast<double>(coresUtilized) / totalCores) * 100;

    }
    output << "\n CPU Utilization: " << fixed << setprecision(2) << cpuUtil << "%\n";
    output << "Cores Used: " << coresUtilized << "\n";
    output << "Cores Available: " << coresReady << "\n";

    output << "\nRunning / Ready Processes: \n";

    for (const Process& p : processes)
    {
        if (p.pState != "FINISHED" && p.pState != "TERMINATED")
        {
            output << p.pName << " | PID: " << p.pID << " | State: " << p.pState << " | " << p.currInstruction << "/" << p.totalInstructions << "\n";
        }
    }

    output << "\nFinished processes:\n";

    for (const Process& p : processes)
    {
        if (p.pState == "FINISHED" || p.pState == "TERMINATED")
        {
            output << p.pName << " | PID: " << p.pID << " | " << p.pState << " | " << p.currInstruction << "/" << p.totalInstructions << "\n";
        }
    }
    output << "\n";
}

void screenLS(const vector<Process>& processes, const vector<int>& coreSlot)
{
    utilReport(cout, processes, coreSlot);
}

// ====================================
// CLI and Integration (Kyan)
// ====================================
int main(int argc, char* argv[]) {
    try
    {
        filesystem::path executableDir = filesystem::absolute(argv[0]).parent_path();

        for (const auto& directory : {executableDir, executableDir / "../../MO1Project", filesystem::current_path()})
        {
            if (filesystem::exists(directory / "config.txt"))
            {
                filesystem::current_path( filesystem::weakly_canonical(directory));
                break;
            }
        }
    }
    catch (const exception& error)
    {
        cerr << "Error: Could not locate the project folder: " << error.what() << "\n";
        return 1;
    }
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
    atomic<bool> generatingProcesses{ false };
    unsigned long long batchCycleCounter = 0;
    unsigned long long idleCpuTicks = 0;
    unsigned long long activeCpuTicks = 0;
    unsigned long long totalCpuTicks = 0;
    unsigned long long numPagedIn = 0;
    unsigned long long numPagedOut = 0;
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
        if (command == "screen-ls")
        {
            command = "screen -ls";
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
                    if (parameter == "delay-per-exec")
                    {
                        parameter = "delays-per-exec";
                    }

                    if (parameter == "scheduler" && value.size() >= 2 && value.front() == '"' && value.back() == '"')
                    {
                        value = value.substr(1, value.size() - 2);
                    }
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

            auto validConfigMemory = [](unsigned long long bytes)
                {
                    return bytes >= 2 && bytes <= 65536 && (bytes & (bytes - 1)) == 0;
                };

            if (!validMemory(config.overallMemory) || !validConfigMemory(config.memoryPerFrame) || !validConfigMemory(config.minMemory) || !validConfigMemory(config.maxMemory))
            {
                cout << "Error: Configured memory sizes must be powers of 2 from 2 to 65536 bytes; main memory must be at least 64 bytes\n";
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
            if (!clearBS())
            {
                cout << "Error: Could not create backing store file!\n";
                continue;
            }

            cout << "Backing store: "
                << filesystem::absolute("csopesy-backing-store.txt").string()
                << "\n";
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
                            wakeSleepingProcesses(processes, readyQueue);
                            readyProcesses(processes, readyQueue, coreSlot, config);
                            prepareMemory(processes, coreSlot, readyQueue, frames, physicalMem, config, nextOrder, numPagedIn, numPagedOut);
                            for (int c = 0; c < static_cast<int>(coreSlot.size()); c++)
                            {
                                totalCpuTicks++;
                                int pid = coreSlot[c];
                                auto scheduled = find_if(processes.begin(), processes.end(),
                                    [pid](const Process& p) { return p.pID == pid; });

                                if (pid == -1 || scheduled == processes.end() || scheduled->pState != "RUNNING")
                                {
                                    idleCpuTicks++;
                                    continue;
                                }

                                activeCpuTicks++;
                                cpuSetup(c, processes, coreSlot, frames, physicalMem, config, nextOrder, numPagedIn, numPagedOut);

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
                                        }
                                        break;
                                    }
                                }
                            }

                            if (generatingProcesses)
                            {
                                batchCycleCounter++;
                                if (batchCycleCounter >= config.processFreq)
                                {
                                    Process autoProc = genAutoProcess(nextpID++, config, processes);
                                    processes.push_back(autoProc);
                                    readyQueue.push(autoProc.pID);
                                    batchCycleCounter = 0;
                                }
                            }
                            readyProcesses(processes, readyQueue, coreSlot, config);
                            prepareMemory(processes, coreSlot, readyQueue,frames, physicalMem, config, nextOrder, numPagedIn, numPagedOut);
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
			unsigned long long instructionCount = randomInRange(config.minIns, config.maxIns);
			Process newProcess = createProcess(nextpID++, pName, instructionCount);
			newProcess.memorySize = memorySize;
			unsigned long long pageCount = (memorySize + config.memoryPerFrame - 1) / config.memoryPerFrame;
			newProcess.pageTable.resize(static_cast<size_t>(pageCount));
			newProcess.instructions = genRandomInstructions(newProcess.totalInstructions, newProcess.memorySize);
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
        else if (command == "screen -c" || command.rfind("screen -c ", 0) == 0)
        {
            string remainder = (command.size() > 10) ? trimWhitespace(command.substr(10)) : "";

            size_t sp1 = 0;
            while (sp1 < remainder.size() && !isspace(static_cast<unsigned char>(remainder[sp1])))
            {
                sp1++;
            }
            if (sp1 == 0 || sp1 >= remainder.size())
            {
                cout << "invalid command\n";
                continue;
            }
            string pName = remainder.substr(0, sp1);
            string afterName = trimWhitespace(remainder.substr(sp1));

            string memoryText;
            string quotedInstructions;
            if (!afterName.empty() && afterName.front() == '"')
            {
                // memory size left out (as in the sample commands): use max-mem-per-proc
                quotedInstructions = afterName;
                memoryText = to_string(config.maxMemory);
            }
            else
            {
                size_t sp2 = 0;
                while (sp2 < afterName.size() && !isspace(static_cast<unsigned char>(afterName[sp2])))
                {
                    sp2++;
                }
                if (sp2 == 0 || sp2 >= afterName.size())
                {
                    cout << "invalid command\n";
                    continue;
                }
                memoryText = afterName.substr(0, sp2);
                quotedInstructions = trimWhitespace(afterName.substr(sp2));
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
                cout << "invalid memory allocation\n";
                continue;
            }

            if (quotedInstructions.size() < 2 || quotedInstructions.front() != '"' || quotedInstructions.back() != '"')
            {
                cout << "invalid command\n";
                continue;
            }

            string rawInstructions = quotedInstructions.substr(1, quotedInstructions.size() - 2);
            vector<instructions> customProgram;
            if (!parseCustomInstructionsBlock(rawInstructions, customProgram))
            {
                cout << "invalid command\n";
                continue;
            }

            // a FOR counts as its body x repeats (Jek)
            unsigned long long executedCount = 0;
            if (!countExecuted(customProgram, executedCount))
            {
                cout << "invalid command\n";
                continue;
            }

            unique_lock<mutex> lock(processMutex);
            bool nameAlreadyExists = any_of(processes.begin(), processes.end(),
                [&pName](const Process& p) { return p.pName == pName; });
            if (nameAlreadyExists)
            {
                cout << "Error: Name already exists!\n";
                continue;
            }

            Process newProcess = createProcess(nextpID++, pName, executedCount);
            newProcess.memorySize = memorySize;
            unsigned long long pageCount = (memorySize + config.memoryPerFrame - 1) / config.memoryPerFrame;
            newProcess.pageTable.resize(static_cast<size_t>(pageCount));
            newProcess.instructions = move(customProgram);
            processes.push_back(newProcess);
            readyQueue.push(newProcess.pID);

            cout << "\nProcess was created successfully!\n";
            cout << "Process Name: " << newProcess.pName << "\n";
            cout << "Process ID: " << newProcess.pID << "\n";
            cout << "State: " << newProcess.pState << "\n";
            cout << "Instructions: " << newProcess.currInstruction << " / " << newProcess.totalInstructions << "\n";
            cout << "Requested Memory: " << newProcess.memorySize << " bytes\n\n";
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
                cout << "Usage: screen -r <process_name>";
                continue;
            }

			int pid = -1;
			{
				lock_guard<mutex> lock(processMutex);
				auto found = find_if(processes.begin(), processes.end(), [&name](const Process& p) { return p.pName == name; });
				if (found == processes.end())
				{
					cout << "Process " << name << " not found.";
					continue;
				}
                else if (found->memoryViolated)
                {
					cout << memoryViolatedMsg(*found) << "";
                }
                else if (found->pState == "FINISHED" || found->pState == "TERMINATED")
                {
                    cout << "Process " << name << " not found.";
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
        // (Jek)
        else if (command == "report-util")
        {
            lock_guard<mutex> lock(processMutex);
            ofstream reportFile("csopesy-log.txt", ios::trunc);
            if (!reportFile)
            {
                cout << "Error: Could not create csopesy-log.txt";
            }
            else
            {
                utilReport(reportFile, processes, coreSlot);
                reportFile.close();
                cout << "Report generated at csopesy-log.txt!";
            }
        }
        else if (command == "process-smi")
        {
            lock_guard<mutex> lock(processMutex);
            showMainProcessSMI(processes, coreSlot, frames, config);
        }
        else if (command == "vmstat")
        {
            lock_guard<mutex> lock(processMutex);
            showVmstat(processes, frames, config, idleCpuTicks, activeCpuTicks, totalCpuTicks, numPagedIn, numPagedOut);
        }
        else if (command == "scheduler-start" || command == "scheduler-test" || command == "scheduler_start")
        {
            lock_guard<mutex> lock(processMutex);
            if (generatingProcesses)
            {
                cout << "Scheduler batch process generation is already running";
            }
            else
            {
                batchCycleCounter = 0;
                generatingProcesses = true;
                cout << "Scheduler started generating processes\n";
            }
        }
        else if (command == "scheduler-stop")
        {
            lock_guard<mutex> lock(processMutex);
            if (!generatingProcesses)
            {
                cout << "Scheduler batch process generation is not running";
            }
            else
            {
                generatingProcesses = false;
                cout << "Scheduler stopped generating processes\n";
            }
        }
        else
        {
            cout << "Unknown command.\n";
        }
    }
    runningScheduler = false;
    if (schedulerThread.joinable())
    {
        schedulerThread.join();
    }
    return 0;
}
