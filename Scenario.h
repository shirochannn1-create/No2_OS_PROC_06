// =============================================================================
// Scenario.h — Kịch bản tự động (Auto Replay): đọc từ file CSV rồi chạy theo thời gian.
//
// File kịch bản có 5 cột:   time_s,action,target,repeat,every_s
//
//   time_s  : thời điểm (giây) tính từ lúc bấm Start Replay
//   action  : load | reset | admit | switch | execute | request_io | complete_io | terminate
//   target  : PID cho admit/switch/complete_io ("all" để admit mọi tiến trình New);
//             tên file sample .csv cho load; để trống với các action còn lại
//   repeat  : lặp lại bao nhiêu lần (mặc định 1)
//   every_s : cách nhau bao nhiêu giây giữa các lần lặp (mặc định 1)
//
// Ví dụ  "2,execute,,5,1"  nghĩa là: tại giây 2, 3, 4, 5, 6 mỗi lần chạy 1 lệnh.
//
// Các bước xử lý:
//   file CSV --parseScenarioCsv--> ScenarioStep (1 dòng file)
//            --ScenarioPlayer::setSteps--> ScenarioEvent (1 lần thực hiện cụ thể, đã có giờ)
//            --ScenarioPlayer::runDue--> applyAction --> Simulator
// =============================================================================
#pragma once

#include "Simulator.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace process_sim {

// Một dòng trong file kịch bản.
struct ScenarioStep {
    double timeSeconds = 0.0;
    std::string action;
    std::string target;
    int repeat = 1;
    double everySeconds = 1.0;
    std::size_t lineNumber = 0;   // dòng trong file, dùng để báo lỗi
};

// Một lần thực hiện cụ thể sau khi "mở rộng" cột repeat.
struct ScenarioEvent {
    double time;                  // giờ thực hiện = timeSeconds + (lần lặp - 1) * everySeconds
    ScenarioStep step;
    int occurrence;               // lần lặp thứ mấy (bắt đầu từ 1)
};

std::vector<ScenarioStep> parseScenarioCsv(const std::string& csvText);
std::vector<ScenarioStep> loadScenarioCsv(const std::filesystem::path& filePath);

// Thực hiện một action lên Simulator (trừ "load", vì load phải thay cả Simulator nên do giao diện xử lý).
// Trả về PID mà giao diện nên chọn để hiển thị, hoặc -1 nếu không cần đổi.
int applyAction(Simulator& simulator, const ScenarioEvent& event);

std::string describe(const ScenarioEvent& event);   // mô tả ngắn để hiện lên giao diện, ví dụ "execute (2/5)"

// Giữ danh sách event theo thời gian và chạy những event đã đến giờ.
class ScenarioPlayer {
public:
    // Mở rộng repeat thành từng event và sắp xếp theo giờ. Đặt lại vị trí về đầu.
    void setSteps(const std::vector<ScenarioStep>& steps);

    // Chạy mọi event có giờ <= elapsedSeconds (số giây đã trôi qua kể từ Start, đã nhân tốc độ).
    // Mỗi event chỉ chạy đúng 1 lần. Trả về số event vừa chạy.
    // Nếu run() ném lỗi, lỗi được bổ sung số dòng trong file kịch bản rồi ném tiếp.
    std::size_t runDue(double elapsedSeconds, const std::function<void(const ScenarioEvent&)>& run);

    bool finished() const { return next_ >= events_.size(); }
    std::size_t doneCount() const { return next_; }
    std::size_t totalCount() const { return events_.size(); }
    double duration() const { return events_.empty() ? 0.0 : events_.back().time; }
    const ScenarioEvent* lastEvent() const { return next_ == 0 ? nullptr : &events_[next_ - 1]; }

private:
    std::vector<ScenarioEvent> events_;   // đã sắp theo giờ
    std::size_t next_ = 0;                // event kế tiếp chưa chạy
};

} // namespace process_sim
