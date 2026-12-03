// =============================================================================
// Csv.h — Đọc/ghi file CSV.
//
//   Phần 1: bộ đọc CSV chung (cắt cột, bỏ dòng trống/chú thích, đổi chuỗi sang số).
//           File danh sách tiến trình và file kịch bản đều dùng chung phần này.
//   Phần 2: file danh sách tiến trình (đầu vào) và file kết quả (đầu ra).
//
// Mọi lỗi định dạng đều ném std::invalid_argument, thông báo có tên file và số dòng,
// ví dụ: "sample.csv: Line 3: invalid value in column 'priority'."
// =============================================================================
#pragma once

#include "Simulator.h"

#include <charconv>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace process_sim {

// ---------- Phần 1: bộ đọc CSV chung ----------

struct CsvRecord {
    std::size_t line;                  // số dòng trong file (để báo lỗi)
    std::vector<std::string> fields;   // các cột đã cắt khoảng trắng hai đầu
};

[[noreturn]] void csvError(std::size_t line, const std::string& message);   // ném lỗi "Line N: ..."

std::string readTextFile(const std::filesystem::path& path);

// Cắt văn bản thành các dòng dữ liệu. Bỏ qua: dòng trống, dòng chú thích (bắt đầu bằng #), dấu BOM.
std::vector<CsvRecord> parseCsvRecords(const std::string& text);

// Đọc file rồi phân tích bằng `parser`. Nếu lỗi định dạng thì thêm tên file vào thông báo.
// Ví dụ: parseFile(path, parseProcessesCsv).
template <typename Parser>
auto parseFile(const std::filesystem::path& path, Parser parser) {
    try {
        return parser(readTextFile(path));
    } catch (const std::invalid_argument& error) {
        throw std::invalid_argument(path.filename().string() + ": " + error.what());
    }
}

// Đổi một cột sang số (int, uint32_t, double...). Báo lỗi nếu rỗng, sai định dạng hoặc vượt maximum.
template <typename T>
T parseNumber(const std::string& text, const char* column, std::size_t line,
              T maximum = std::numeric_limits<T>::max()) {
    T value{};
    const char* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != end || value > maximum) {
        csvError(line, std::string("invalid value in column '") + column + "'.");
    }
    return value;
}

// ---------- Phần 2: file tiến trình và file kết quả ----------

// File đầu vào, 10 cột: pid,name,priority,pc,sp,ax,bx,cx,dx,flags
std::vector<Process> parseProcessesCsv(const std::string& csvText);
std::vector<Process> loadProcessesCsv(const std::filesystem::path& filePath);

// Ghi kết quả hiện tại vào resultsPath, ghi nhật ký sự kiện vào traceFilePath(resultsPath).
void exportResultsCsv(const Simulator& simulator, const std::filesystem::path& resultsPath);
std::filesystem::path traceFilePath(const std::filesystem::path& resultsPath);   // "<tên>_trace.csv"

} // namespace process_sim
