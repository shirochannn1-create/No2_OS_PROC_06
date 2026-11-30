// =============================================================================
// ReplayWindow.cpp — Cửa sổ nhỏ "Auto Replay": tự chạy một kịch bản đọc từ file CSV.
//
// Cách hoạt động:
//   1. Người dùng chọn file kịch bản -> ScenarioPlayer (Scenario.cpp) biến file thành danh sách
//      event có giờ cụ thể.
//   2. Bấm Start: reset mô phỏng, ghi lại thời điểm bắt đầu (startTick), bật timer 50 ms.
//   3. Mỗi lần timer kêu (hàm tick): tính thời gian đã trôi qua kể từ lúc Start, nhờ player chạy
//      mọi event đã đến giờ, rồi cập nhật giao diện.
//   4. Hết event hoặc bấm End Replay: tắt timer, mở khóa cửa sổ chính.
//
// Lệnh "load" (đổi sang file sample khác) do file này xử lý, vì nó phải thay cả Simulator.
// Các lệnh còn lại được giao cho applyAction() trong Scenario.cpp.
// =============================================================================
#include "ReplayWindow.h"

#include "MainWindow.h"
#include "Scenario.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

using namespace process_sim;

namespace {

enum ControlId { IdLoad = 300, IdEdit, IdStart, IdStop };

const wchar_t* const kClassName = L"AutoReplayWindow";
const UINT_PTR kTimerId = 1;
const UINT kTickMs = 50;         // cứ 50 ms kiểm tra xem có event nào đến giờ chưa

// Các control của cửa sổ này. window == nullptr nghĩa là cửa sổ đang đóng.
struct Ui {
    HWND window{}, file{}, summary{}, speed{}, progress{}, info{};
    HWND load{}, edit{}, start{}, stop{};
} ui;

// Trạng thái của lần replay hiện tại.
ScenarioPlayer player;           // danh sách event của kịch bản đang nạp
fs::path scenarioPath;           // file kịch bản đang nạp (rỗng nếu chưa chọn)
double speedFactor = 1.0;        // hệ số tốc độ (2 = chạy nhanh gấp đôi)
ULONGLONG startTick = 0;         // GetTickCount64() lúc bấm Start
bool running = false;

// ---------- Hàm phụ ----------

// Đọc ô Speed. Cho phép gõ dấu phẩy (0,5) và giới hạn trong khoảng 0.1 đến 100.
double readSpeed() {
    wchar_t text[32]{};
    GetWindowTextW(ui.speed, text, 31);
    for (wchar_t& c : text) {
        if (c == L',') c = L'.';
    }
    wchar_t* end = nullptr;
    const double value = wcstod(text, &end);
    return end == text ? 1.0 : std::clamp(value, 0.1, 100.0);   // end == text: không đọc được số nào
}

// Hiện tên file kịch bản và số event.
void showScenarioInfo() {
    if (scenarioPath.empty()) {
        setText(ui.file, L"No scenario loaded.");
        setText(ui.summary, L"");
        return;
    }
    setText(ui.file, scenarioPath.wstring());
    setText(ui.summary, std::to_wstring(player.totalCount()) + L" event(s), script length about " +
        std::to_wstring(static_cast<int>(player.duration() + 0.5)) + L" s.");
}

// Đổi giữa hai chế độ: đang chạy / đang nghỉ. Khi chạy thì khóa cửa sổ chính và các ô nhập.
void setRunning(bool value) {
    running = value;
    lockMainWindow(value);
    EnableWindow(ui.load, !value);
    EnableWindow(ui.speed, !value);
    EnableWindow(ui.start, !value);
    EnableWindow(ui.stop, value);
}

void stopReplay(const wchar_t* message) {
    KillTimer(ui.window, kTimerId);
    setRunning(false);
    setText(ui.info, message);
    refreshUi();
}

// Tìm file sample cho lệnh "load": cạnh file kịch bản, rồi trong input/, rồi trong thư mục dự án.
fs::path resolveSamplePath(const std::string& target) {
    const fs::path given(toWide(target));
    if (given.is_absolute()) return given;

    for (const fs::path& candidate : {scenarioPath.parent_path() / given,
                                      app.projectRoot / L"input" / given,
                                      app.projectRoot / given}) {
        if (fs::exists(candidate)) return candidate;
    }
    throw std::runtime_error("Sample file not found: " + target);
}

// Chạy MỘT event của kịch bản.
void runEvent(const ScenarioEvent& event) {
    if (event.step.action == "load") {
        loadProcessFile(resolveSamplePath(event.step.target));
        return;
    }
    if (!app.simulator) {
        throw std::runtime_error("No process data is loaded. Start the scenario with a 'load' step.");
    }
    const int pid = applyAction(*app.simulator, event);
    if (pid > 0) app.selectedPid = pid;   // để giao diện hiện đúng tiến trình vừa được tác động
}

// ---------- Vòng chạy ----------

// Được gọi mỗi 50 ms khi đang replay.
void tick() {
    const double elapsed = static_cast<double>(GetTickCount64() - startTick) / 1000.0 * speedFactor;

    // Không dùng runGuarded ở đây: phải dừng timer TRƯỚC khi hiện hộp thoại lỗi, vì hộp thoại có
    // vòng lặp thông điệp riêng và vẫn nhận WM_TIMER (tick sẽ bị gọi lại trong lúc đang báo lỗi).
    std::size_t ran = 0;
    try {
        ran = player.runDue(elapsed, runEvent);
    } catch (const std::exception& error) {
        stopReplay(L"Replay stopped because of an error.");
        showError(error);
        return;
    }

    if (ran > 0) {   // có event vừa chạy: cập nhật thanh tiến trình, dòng thông tin và giao diện chính
        SendMessageW(ui.progress, PBM_SETPOS, static_cast<WPARAM>(player.doneCount()), 0);
        setText(ui.info, L"t=" + std::to_wstring(static_cast<int>(elapsed)) + L"s  |  Event " +
            std::to_wstring(player.doneCount()) + L"/" + std::to_wstring(player.totalCount()) +
            L": " + toWide(describe(*player.lastEvent())));
        refreshUi();
    }
    if (player.finished()) stopReplay(L"Finished. Scenario completed.");
}

void startReplay() {
    if (scenarioPath.empty()) throw std::runtime_error("Load a scenario CSV first.");

    player.setSteps(loadScenarioCsv(scenarioPath));   // đọc lại file để nhận phần người dùng vừa sửa
    showScenarioInfo();
    speedFactor = readSpeed();
    if (app.simulator) resetSimulation();             // luôn bắt đầu từ trạng thái New

    SendMessageW(ui.progress, PBM_SETRANGE32, 0, static_cast<LPARAM>(player.totalCount()));
    SendMessageW(ui.progress, PBM_SETPOS, 0, 0);

    startTick = GetTickCount64();
    setRunning(true);
    setText(ui.info, L"Replay started.");
    SetTimer(ui.window, kTimerId, kTickMs, nullptr);
    refreshUi();
    tick();                                           // chạy ngay các event ở giây 0
}

// ---------- Nút Load và Edit ----------

void chooseScenario() {
    const auto path = pickOpenCsv(ui.window, app.projectRoot / L"input");
    if (!path) return;
    player.setSteps(loadScenarioCsv(*path));          // kiểm tra định dạng ngay khi nạp
    scenarioPath = *path;
    showScenarioInfo();
}

void editScenario() {
    if (scenarioPath.empty()) throw std::runtime_error("Load a scenario CSV first.");
    const std::wstring argument = L"\"" + scenarioPath.wstring() + L"\"";
    ShellExecuteW(ui.window, L"open", L"notepad.exe", argument.c_str(), nullptr, SW_SHOWNORMAL);
}

// ---------- Nhận thông điệp Windows của cửa sổ này ----------

LRESULT CALLBACK replayProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:   // tạo các control (vị trí cố định, ghi trực tiếp tọa độ)
        ui.window = window;
        ui.load = makeChild(window, L"BUTTON", L"Load Scenario CSV...", BS_PUSHBUTTON, IdLoad, {14, 14, 210, 32});
        ui.edit = makeChild(window, L"BUTTON", L"Edit in Notepad", BS_PUSHBUTTON, IdEdit, {231, 14, 205, 32});
        ui.file = makeChild(window, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS, 0, {14, 54, 422, 22});
        ui.summary = makeChild(window, L"STATIC", L"", SS_LEFT, 0, {14, 78, 422, 22});
        makeChild(window, L"STATIC", L"Speed (x):", SS_LEFT, 0, {14, 111, 200, 22});
        ui.speed = makeChild(window, L"EDIT", L"1", ES_AUTOHSCROLL, 0, {336, 108, 100, 24}, WS_EX_CLIENTEDGE);
        ui.progress = makeChild(window, PROGRESS_CLASSW, L"", 0, 0, {14, 148, 422, 18});
        ui.info = makeChild(window, L"STATIC", L"Idle. Load a scenario CSV and press Start Replay.",
                            SS_LEFT, 0, {14, 172, 422, 44});
        ui.start = makeChild(window, L"BUTTON", L"Start Replay", BS_PUSHBUTTON, IdStart, {14, 224, 205, 32});
        ui.stop = makeChild(window, L"BUTTON", L"End Replay", BS_PUSHBUTTON, IdStop, {231, 224, 205, 32});
        EnableWindow(ui.stop, FALSE);
        showScenarioInfo();   // nếu trước đó đã nạp kịch bản thì hiện lại
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IdLoad:  runGuarded(chooseScenario); return 0;
        case IdEdit:  runGuarded(editScenario); return 0;
        case IdStart: runGuarded(startReplay); return 0;
        case IdStop:  stopReplay(L"Replay ended by user."); return 0;
        }
        break;

    case WM_TIMER:
        if (wParam == kTimerId) tick();
        return 0;

    case WM_CLOSE:
        DestroyWindow(window);
        return 0;

    case WM_DESTROY:   // đóng cửa sổ khi đang chạy: phải mở khóa cửa sổ chính
        KillTimer(window, kTimerId);
        ui = Ui{};
        if (running) {
            running = false;
            lockMainWindow(false);
        }
        refreshUi();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace

// ---------- Hàm public (khai báo trong ReplayWindow.h) ----------

bool registerReplayWindowClass(HINSTANCE instance) {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = replayProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = kClassName;
    return RegisterClassW(&windowClass) != 0;
}

void showReplayWindow() {
    if (ui.window) {   // đã mở rồi: chỉ đưa lên trước
        SetForegroundWindow(ui.window);
        return;
    }
    RECT rect{0, 0, 450, 270};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_TOOLWINDOW);   // đổi kích thước vùng client thành kích thước cửa sổ
    CreateWindowExW(WS_EX_TOOLWINDOW, kClassName, L"Auto Replay", style | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        app.window, nullptr, app.instance, nullptr);
}
