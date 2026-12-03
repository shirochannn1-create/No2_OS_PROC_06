// =============================================================================
// Csv.cpp — Cài đặt đọc/ghi CSV (xem Csv.h).
//
// Cách đọc: trim / splitLine (cắt một dòng thành các cột) -> parseCsvRecords (cắt cả file thành
// các dòng dữ liệu) -> parseProcessesCsv (đổi dòng thành Process) -> exportResultsCsv.
// =============================================================================
#include "Csv.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace process_sim {
namespace {

std::string trim(const std::string& value) {
    const std::size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

// Cắt một dòng thành các cột theo dấu phẩy. Hỗ trợ ô đặt trong "..." và dấu "" biểu diễn một dấu ".
std::vector<std::string> splitLine(const std::string& line, std::size_t lineNumber) {
    std::vector<std::string> fields;
    std::string field;
    bool quoted = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '"') {
            if (quoted && i + 1 < line.size() && line[i + 1] == '"') {
                field += '"';
                ++i;
            } else {
                quoted = !quoted;
            }
        } else if (ch == ',' && !quoted) {
            fields.push_back(trim(field));
            field.clear();
        } else {
            field += ch;
        }
    }
    if (quoted) csvError(lineNumber, "unmatched quotation mark.");
    fields.push_back(trim(field));
    return fields;
}

std::string quote(const std::string& value) {
    std::string result = "\"";
    for (char ch : value) {
        if (ch == '"') result += '"';
        result += ch;
    }
    return result + "\"";
}

// Ghi file UTF-8 có BOM để Excel mở ra đúng tiếng Việt.
void writeUtf8File(const std::filesystem::path& path, const std::string& body) {
    std::ofstream output(path, std::ios::binary);
    if (!output) throw std::runtime_error("Cannot create file: " + path.string());
    output << "\xEF\xBB\xBF" << body;
    output.flush();
    if (!output) throw std::runtime_error("Failed to write file: " + path.string());
}

} // namespace

void csvError(std::size_t line, const std::string& message) {
    throw std::invalid_argument("Line " + std::to_string(line) + ": " + message);
}

std::string readTextFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open file: " + path.string());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

std::vector<CsvRecord> parseCsvRecords(const std::string& text) {
    const bool hasBom = text.compare(0, 3, "\xEF\xBB\xBF") == 0;
    std::istringstream input(hasBom ? text.substr(3) : text);

    std::vector<CsvRecord> records;
    std::string line;
    std::size_t number = 0;
    while (std::getline(input, line)) {
        ++number;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        records.push_back({number, splitLine(line, number)});
    }
    return records;
}

// ---------- File tiến trình: pid,name,priority,pc,sp,ax,bx,cx,dx,flags ----------

std::vector<Process> parseProcessesCsv(const std::string& csvText) {
    std::vector<Process> processes;

    for (const CsvRecord& record : parseCsvRecords(csvText)) {
        const auto& f = record.fields;
        const std::size_t line = record.line;
        if (f.size() == 10 && f[0] == "pid" && f[1] == "name") continue;   // dòng tiêu đề
        if (f.size() != 10) csvError(line, "expected 10 columns (pid,name,priority,pc,sp,ax,bx,cx,dx,flags).");

        Process p;
        p.pid = parseNumber<int>(f[0], "pid", line);
        if (p.pid <= 0) csvError(line, "PID must be greater than zero.");
        p.name = f[1];
        if (p.name.empty()) csvError(line, "process name cannot be empty.");
        p.priority = parseNumber<int>(f[2], "priority", line, 255);
        if (p.priority < 0) csvError(line, "priority cannot be negative.");

        CpuContext& c = p.savedContext;
        c.pc = parseNumber<std::uint32_t>(f[3], "pc", line);
        c.sp = parseNumber<std::uint32_t>(f[4], "sp", line);
        c.ax = parseNumber<std::uint16_t>(f[5], "ax", line);
        c.bx = parseNumber<std::uint16_t>(f[6], "bx", line);
        c.cx = parseNumber<std::uint16_t>(f[7], "cx", line);
        c.dx = parseNumber<std::uint16_t>(f[8], "dx", line);
        c.flags = parseNumber<std::uint16_t>(f[9], "flags", line);
        processes.push_back(p);
    }

    if (processes.empty()) throw std::invalid_argument("The CSV file contains no process records.");
    return processes;
}

std::vector<Process> loadProcessesCsv(const std::filesystem::path& filePath) {
    return parseFile(filePath, parseProcessesCsv);
}

// ---------- Xuất kết quả ----------

std::filesystem::path traceFilePath(const std::filesystem::path& resultsPath) {
    std::filesystem::path name = resultsPath.stem();
    name += "_trace.csv";
    return resultsPath.parent_path() / name;
}

void exportResultsCsv(const Simulator& simulator, const std::filesystem::path& resultsPath) {
    if (resultsPath.empty()) throw std::invalid_argument("Output file path is empty.");

    std::ostringstream results;
    results << "pid,name,state,priority,pc,sp,ax,bx,cx,dx,flags,executed_instructions\n";
    for (const Process& p : simulator.processes()) {
        const CpuContext c = simulator.contextForPid(p.pid);
        results << p.pid << ',' << quote(p.name) << ',' << stateName(p.state) << ',' << p.priority << ','
                << c.pc << ',' << c.sp << ',' << c.ax << ',' << c.bx << ',' << c.cx << ',' << c.dx << ','
                << c.flags << ',' << p.executedInstructions << '\n';
    }

    std::ostringstream trace;
    trace << "time,pid,event\n";
    for (const Event& e : simulator.events()) {
        trace << e.time << ',' << e.pid << ',' << quote(e.message) << '\n';
    }

    writeUtf8File(resultsPath, results.str());
    writeUtf8File(traceFilePath(resultsPath), trace.str());
}

} // namespace process_sim
