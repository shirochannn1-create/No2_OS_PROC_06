#include "Simulator.h"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace process_sim {

const char* stateName(ProcessState state) {
    switch (state) {
    case ProcessState::New: return "New";
    case ProcessState::Ready: return "Ready";
    case ProcessState::Running: return "Running";
    case ProcessState::Waiting: return "Waiting";
    case ProcessState::Terminated: return "Terminated";
    }
    return "Unknown";
}

namespace {
bool isValidTransition(ProcessState from, ProcessState to) {
    return (from == ProcessState::New && to == ProcessState::Ready) ||
           (from == ProcessState::Ready && to == ProcessState::Running) ||
           (from == ProcessState::Running &&
                (to == ProcessState::Ready || to == ProcessState::Waiting || to == ProcessState::Terminated)) ||
           (from == ProcessState::Waiting && to == ProcessState::Ready);
}
}

Simulator::Simulator(std::vector<Process> processes)
    : initialProcesses_(std::move(processes)), processes_(initialProcesses_) {
    if (processes_.empty()) {
        throw std::invalid_argument("The process list is empty.");
    }

    std::unordered_set<int> usedPids;
    for (Process& process : processes_) {
        if (process.pid <= 0) {
            throw std::invalid_argument("PID must be greater than zero.");
        }
        if (process.name.empty()) {
            throw std::invalid_argument("Process name cannot be empty.");
        }
        if (process.priority < 0) {
            throw std::invalid_argument("Priority cannot be negative.");
        }
        if (!usedPids.insert(process.pid).second) {
            throw std::invalid_argument("Duplicate PID: " + std::to_string(process.pid));
        }
        process.state = ProcessState::New;
        process.executedInstructions = 0;
    }

    initialProcesses_ = processes_;
    addEvent(0, "Loaded " + std::to_string(processes_.size()) + " process(es). All processes are New.");
}

Process& Simulator::findProcess(int pid) {
    const auto it = std::find_if(processes_.begin(), processes_.end(),
        [pid](const Process& process) { return process.pid == pid; });
    if (it == processes_.end()) {
        throw std::invalid_argument("Process PID " + std::to_string(pid) + " was not found.");
    }
    return *it;
}

const Process& Simulator::processByPid(int pid) const {
    const auto it = std::find_if(processes_.begin(), processes_.end(),
        [pid](const Process& process) { return process.pid == pid; });
    if (it == processes_.end()) {
        throw std::invalid_argument("Process PID " + std::to_string(pid) + " was not found.");
    }
    return *it;
}

CpuContext Simulator::contextForPid(int pid) const {
    const Process& process = processByPid(pid);
    return process.pid == runningPid_ ? cpuContext_ : process.savedContext;
}

void Simulator::addEvent(int pid, const std::string& message) {
    events_.push_back({simulationTime_, pid, message});
}

void Simulator::transition(Process& process, ProcessState next, const std::string& reason) {
    if (!isValidTransition(process.state, next)) {
        throw std::invalid_argument(std::string("Invalid state transition: ") +
            stateName(process.state) + " -> " + stateName(next) + ".");
    }

    const std::string oldState = stateName(process.state);
    process.state = next;
    addEvent(process.pid, "State: " + oldState + " -> " + stateName(next) + " (" + reason + ").");
}

void Simulator::admit(int pid) {
    Process& process = findProcess(pid);
    transition(process, ProcessState::Ready, "admitted to the ready state");
}

void Simulator::switchTo(int pid) {
    Process& target = findProcess(pid);
    if (target.state != ProcessState::Ready) {
        throw std::invalid_argument("Only a Ready process can be selected for the CPU.");
    }

    if (runningPid_ == pid) {
        throw std::invalid_argument("This process is already running.");
    }

    if (runningPid_ != -1) {
        Process& previous = findProcess(runningPid_);
        previous.savedContext = cpuContext_;
        addEvent(previous.pid, "Context Save: CPU registers saved to the process PCB.");
        transition(previous, ProcessState::Ready, "CPU switched to PID " + std::to_string(pid));

        ++contextSwitchCount_;
        addEvent(pid, "Context Switch: PID " + std::to_string(previous.pid) +
            " -> PID " + std::to_string(pid));
    } else {
        addEvent(pid, "CPU dispatch: CPU was idle.");
    }

    cpuContext_ = target.savedContext;
    runningPid_ = pid;
    addEvent(pid, "Context Restore: PCB registers restored to the CPU.");
    transition(target, ProcessState::Running, "process received the CPU");
}

void Simulator::executeInstruction() {
    if (runningPid_ == -1) {
        throw std::invalid_argument("There is no Running process.");
    }

    Process& process = findProcess(runningPid_);
    ++cpuContext_.pc;
    cpuContext_.ax = static_cast<std::uint16_t>(cpuContext_.ax + 1u);
    ++process.executedInstructions;
    ++simulationTime_;

    addEvent(process.pid, "Executed one simulated instruction. PC=" +
        std::to_string(cpuContext_.pc) + ", AX=" + std::to_string(cpuContext_.ax) + ".");
}

void Simulator::requestIo() {
    if (runningPid_ == -1) {
        throw std::invalid_argument("A Running process is required to request I/O.");
    }

    Process& process = findProcess(runningPid_);
    process.savedContext = cpuContext_;
    addEvent(process.pid, "Context Save: context saved before waiting for I/O.");
    transition(process, ProcessState::Waiting, "process requested I/O");

    runningPid_ = -1;
    cpuContext_ = {};
    addEvent(process.pid, "CPU is now idle.");
}

void Simulator::completeIo(int pid) {
    Process& process = findProcess(pid);
    if (process.state != ProcessState::Waiting) {
        throw std::invalid_argument("Only a Waiting process can complete I/O.");
    }
    transition(process, ProcessState::Ready, "I/O completed");
}

void Simulator::terminateRunning() {
    if (runningPid_ == -1) {
        throw std::invalid_argument("There is no Running process to terminate.");
    }

    Process& process = findProcess(runningPid_);
    process.savedContext = cpuContext_;
    addEvent(process.pid, "Context Save: final CPU context saved to the PCB.");
    transition(process, ProcessState::Terminated, "process finished");

    runningPid_ = -1;
    cpuContext_ = {};
    addEvent(process.pid, "CPU is now idle.");
}

void Simulator::reset() {
    processes_ = initialProcesses_;
    events_.clear();
    cpuContext_ = {};
    runningPid_ = -1;
    contextSwitchCount_ = 0;
    simulationTime_ = 0;
    addEvent(0, "Simulation reset. All processes returned to New.");
}

} // namespace process_sim
