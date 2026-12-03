#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace process_sim {

enum class ProcessState {
    New,
    Ready,
    Running,
    Waiting,
    Terminated
};

const char* stateName(ProcessState state);

struct CpuContext {
    std::uint32_t pc = 0;
    std::uint32_t sp = 4096;
    std::uint16_t ax = 0;
    std::uint16_t bx = 0;
    std::uint16_t cx = 0;
    std::uint16_t dx = 0;
    std::uint16_t flags = 0;
};

struct Process {
    int pid = 0;
    std::string name;
    int priority = 1;
    ProcessState state = ProcessState::New;
    CpuContext savedContext;
    std::uint32_t executedInstructions = 0;
};

struct Event {
    std::uint64_t time = 0;
    int pid = 0;
    std::string message;
};

class Simulator {
public:
    explicit Simulator(std::vector<Process> processes);

    const std::vector<Process>& processes() const { return processes_; }
    const std::vector<Event>& events() const { return events_; }
    const CpuContext& cpuContext() const { return cpuContext_; }

    int runningPid() const { return runningPid_; }
    int contextSwitchCount() const { return contextSwitchCount_; }
    std::uint64_t simulationTime() const { return simulationTime_; }

    const Process& processByPid(int pid) const;
    CpuContext contextForPid(int pid) const;

    void admit(int pid);             // New -> Ready
    void switchTo(int pid);          // Save the current context and restore the target PCB
    void executeInstruction();       // Execute one simulated instruction
    void requestIo();                // Running -> Waiting
    void completeIo(int pid);        // Waiting -> Ready
    void terminateRunning();         // Running -> Terminated
    void reset();

private:
    std::vector<Process> initialProcesses_;
    std::vector<Process> processes_;
    std::vector<Event> events_;
    CpuContext cpuContext_{};
    int runningPid_ = -1;
    int contextSwitchCount_ = 0;
    std::uint64_t simulationTime_ = 0;

    Process& findProcess(int pid);
    void transition(Process& process, ProcessState next, const std::string& reason);
    void addEvent(int pid, const std::string& message);
};

} // namespace process_sim
