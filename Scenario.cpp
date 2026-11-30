// =============================================================================
// Scenario.cpp — Cài đặt kịch bản tự động (xem Scenario.h để biết định dạng file và các bước xử lý).
//
// Cách đọc: parseScenarioCsv (file -> các dòng) -> applyAction (một dòng -> lệnh gọi Simulator) ->
// ScenarioPlayer (sắp xếp theo giờ và chạy những event đã đến giờ).
// =============================================================================
#include "Scenario.h"

#include "Csv.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

namespace process_sim {
namespace {

std::string lower(std::string text) {
    for (char& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

int parsePid(const std::string& text) {
    int pid = 0;
    const char* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, pid);
    if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("Invalid PID '" + text + "'.");
    }
    return pid;
}

} // namespace

// ---------- Đọc file kịch bản ----------

std::vector<ScenarioStep> parseScenarioCsv(const std::string& csvText) {
    static const std::set<std::string> knownActions = {
        "load", "reset", "admit", "switch", "execute", "request_io", "complete_io", "terminate"};
    static const std::set<std::string> needsTarget = {"load", "admit", "switch", "complete_io"};

    std::vector<ScenarioStep> steps;
    for (const CsvRecord& record : parseCsvRecords(csvText)) {
        const auto& f = record.fields;
        const std::size_t line = record.line;
        if (f[0] == "time_s") continue;   // dòng tiêu đề
        if (f.size() < 2 || f.size() > 5) csvError(line, "expected columns time_s,action,target,repeat,every_s.");

        ScenarioStep step;
        step.lineNumber = line;
        step.timeSeconds = parseNumber<double>(f[0], "time_s", line);
        if (step.timeSeconds < 0) csvError(line, "time_s cannot be negative.");

        step.action = lower(f[1]);
        if (!knownActions.count(step.action)) csvError(line, "unknown action '" + f[1] + "'.");

        if (f.size() > 2) step.target = f[2];
        if (needsTarget.count(step.action) && step.target.empty()) {
            csvError(line, "action '" + step.action + "' needs a target.");
        }
        if (f.size() > 3 && !f[3].empty()) {
            step.repeat = parseNumber<int>(f[3], "repeat", line, 100000);
            if (step.repeat < 1) csvError(line, "repeat must be at least 1.");
        }
        if (f.size() > 4 && !f[4].empty()) {
            step.everySeconds = parseNumber<double>(f[4], "every_s", line);
            if (step.everySeconds <= 0) csvError(line, "every_s must be greater than zero.");
        }
        steps.push_back(step);
    }

    if (steps.empty()) throw std::invalid_argument("The scenario CSV contains no steps.");
    return steps;
}

std::vector<ScenarioStep> loadScenarioCsv(const std::filesystem::path& filePath) {
    return parseFile(filePath, parseScenarioCsv);
}

// ---------- Thực hiện một action ----------

int applyAction(Simulator& sim, const ScenarioEvent& event) {
    const std::string& action = event.step.action;
    const std::string& target = event.step.target;
    const int running = sim.runningPid();   // tiến trình đang chạy TRƯỚC khi thực hiện action (để giao diện chọn đúng)

    if (action == "reset") {
        sim.reset();
        return sim.processes().front().pid;
    }
    if (action == "admit") {
        if (lower(target) == "all") {
            for (const Process& p : sim.processes()) {
                if (p.state == ProcessState::New) sim.admit(p.pid);
            }
            return -1;
        }
        const int pid = parsePid(target);
        sim.admit(pid);
        return pid;
    }
    if (action == "switch") {
        const int pid = parsePid(target);
        sim.switchTo(pid);
        return pid;
    }
    if (action == "complete_io") {
        const int pid = parsePid(target);
        sim.completeIo(pid);
        return pid;
    }
    if (action == "execute") { sim.executeInstruction(); return running; }
    if (action == "request_io") { sim.requestIo(); return running; }
    if (action == "terminate") { sim.terminateRunning(); return running; }

    throw std::invalid_argument("Action '" + action + "' cannot be applied to the simulator.");
}

std::string describe(const ScenarioEvent& event) {
    std::string text = event.step.action;
    if (!event.step.target.empty()) text += " " + event.step.target;
    if (event.step.repeat > 1) {
        text += " (" + std::to_string(event.occurrence) + "/" + std::to_string(event.step.repeat) + ")";
    }
    return text;
}

// ---------- ScenarioPlayer ----------

void ScenarioPlayer::setSteps(const std::vector<ScenarioStep>& steps) {
    events_.clear();
    for (const ScenarioStep& step : steps) {
        for (int i = 0; i < step.repeat; ++i) {
            events_.push_back({step.timeSeconds + i * step.everySeconds, step, i + 1});
        }
    }
    // stable_sort: các event cùng giờ vẫn giữ nguyên thứ tự như trong file (ví dụ "load" rồi mới "admit").
    std::stable_sort(events_.begin(), events_.end(),
        [](const ScenarioEvent& a, const ScenarioEvent& b) { return a.time < b.time; });
    next_ = 0;
}

std::size_t ScenarioPlayer::runDue(double elapsedSeconds,
                                   const std::function<void(const ScenarioEvent&)>& run) {
    std::size_t count = 0;
    while (!finished() && events_[next_].time <= elapsedSeconds + 1e-9) {
        const ScenarioEvent& event = events_[next_++];   // tăng next_ trước để event lỗi không bị chạy lại
        try {
            run(event);
        } catch (const std::exception& error) {
            throw std::runtime_error("Scenario line " + std::to_string(event.step.lineNumber) +
                ": " + error.what());
        }
        ++count;
    }
    return count;
}

} // namespace process_sim
