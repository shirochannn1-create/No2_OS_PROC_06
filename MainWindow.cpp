// =============================================================================
// MainWindow.cpp — Cửa sổ chính: bảng tiến trình, PCB, nhật ký sự kiện và các nút điều khiển.
//
// Thứ tự đọc file (từ trên xuống):
//   1. Hai bảng nút: ToolButton (thanh công cụ) và ActionButton (thao tác trên tiến trình đang chọn).
//   2. Các hàm show...(): mỗi hàm cập nhật MỘT vùng của giao diện từ dữ liệu trong Simulator.
//   3. createControls() và layout(): tạo control và sắp xếp vị trí.
//   4. windowProcedure(): nhận thông điệp Windows (bấm nút, đổi kích thước, chọn dòng...).
//   5. Các hàm public ở cuối file (refreshUi, loadProcessFile...) được file khác gọi.
//
// Nguyên tắc: giao diện KHÔNG tự lưu trạng thái tiến trình. Mọi thứ hiển thị đều lấy từ Simulator,
// và sau mỗi thao tác ta gọi refreshUi() để vẽ lại toàn bộ.
// =============================================================================
#include "MainWindow.h"

#include "Csv.h"
#include "ReplayWindow.h"

#include <algorithm>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace process_sim;

namespace {

enum ButtonId {
    IdLoadSample = 100, IdImportCsv, IdReset, IdExportCsv, IdAutoReplay,
    IdAdmit, IdSwitchCpu, IdExecute, IdRequestIo, IdCompleteIo, IdTerminate
};

// ---------- 1. Hai bảng nút ----------

// Nút trên thanh công cụ (Load Sample, Import CSV, ...).
struct ToolButton {
    int id;
    const wchar_t* text;
    int width;                        // chiều rộng trên thanh công cụ
    std::function<void()> run;        // việc làm khi bấm nút
    bool lockWhileReplay = true;      // true: bị khóa khi Auto Replay đang chạy
    HWND hwnd = nullptr;
};

// Nút thao tác trên tiến trình đang chọn (Admit, Switch CPU, ...).
// Chỉ bật khi tiến trình đang chọn đang ở đúng trạng thái requiredState.
struct ActionButton {
    int id;
    const wchar_t* text;
    ProcessState requiredState;
    std::function<void()> run;
    HWND hwnd = nullptr;
};

// Các control của cửa sổ chính.
struct Ui {
    HWND title{}, subtitle{}, flow{}, processHeading{}, pcbHeading{}, logHeading{};
    HWND list{}, pcb{}, log{}, status{};
} ui;

std::vector<ToolButton> toolButtons;
std::vector<ActionButton> actionButtons;
bool refreshing = false;   // đang vẽ lại giao diện (để bỏ qua các thông báo do chính việc vẽ lại gây ra)
bool locked = false;       // Auto Replay đang chạy: khóa các nút thao tác tay

Simulator& sim() { return *app.simulator; }

// Tiến trình đang chọn, hoặc nullptr nếu chưa chọn được.
const Process* selectedProcess() {
    if (!app.simulator) return nullptr;
    try {
        return &sim().processByPid(app.selectedPid);
    } catch (...) {
        return nullptr;   // selectedPid không còn tồn tại (ví dụ vừa nạp file khác)
    }
}

// Chạy một thao tác: nếu thành công thì vẽ lại giao diện, nếu lỗi thì hiện hộp thoại lỗi.
void perform(const std::function<void()>& action) {
    if (runGuarded(action)) refreshUi();
}

// Bật một cờ trong phạm vi khối lệnh và tự tắt khi ra khỏi khối (kể cả khi có lỗi giữa chừng).
struct ScopedFlag {
    bool& flag;
    explicit ScopedFlag(bool& f) : flag(f) { flag = true; }
    ~ScopedFlag() { flag = false; }
};

void importCsv() {
    if (const auto path = pickOpenCsv(app.window, app.projectRoot / L"input")) loadProcessFile(*path);
}

void exportCsv() {
    if (!app.simulator) throw std::runtime_error("Load process data before exporting.");
    const auto path = pickSaveCsv(app.window, L"process_results.csv");
    if (!path) return;   // người dùng bấm Cancel

    exportResultsCsv(sim(), *path);
    MessageBoxW(app.window,
        (L"Export completed.\r\n\r\nResults: " + path->wstring() +
         L"\r\nTrace: " + traceFilePath(*path).wstring()).c_str(),
        L"CSV export", MB_OK | MB_ICONINFORMATION);
}

std::vector<ToolButton> makeToolButtons() {
    return {
        {IdLoadSample, L"Load Sample", 112, [] { loadSampleFile(); }},
        {IdImportCsv, L"Import CSV", 112, importCsv},
        {IdReset, L"Reset", 82, resetSimulation},
        {IdExportCsv, L"Export CSV", 112, exportCsv},
        {IdAutoReplay, L"Auto Replay...", 130, [] { showReplayWindow(); }, /*lockWhileReplay=*/false},
    };
}

std::vector<ActionButton> makeActionButtons() {
    return {
        {IdAdmit, L"Admit", ProcessState::New, [] { sim().admit(app.selectedPid); }},
        {IdSwitchCpu, L"Switch CPU", ProcessState::Ready, [] { sim().switchTo(app.selectedPid); }},
        {IdExecute, L"Execute One Step", ProcessState::Running, [] { sim().executeInstruction(); }},
        {IdRequestIo, L"Request I/O", ProcessState::Running, [] { sim().requestIo(); }},
        {IdCompleteIo, L"Complete I/O", ProcessState::Waiting, [] { sim().completeIo(app.selectedPid); }},
        {IdTerminate, L"Terminate", ProcessState::Running, [] { sim().terminateRunning(); }},
    };
}

// ---------- 2. Cập nhật từng vùng của giao diện ----------

std::wstring hex(unsigned value) {   // 255 -> "0xff"
    std::wstringstream text;
    text << L"0x" << std::hex << value;
    return text.str();
}

// Bảng tiến trình (bên trái) và dòng đếm số tiến trình theo từng trạng thái.
void showProcessTable() {
    ListView_DeleteAllItems(ui.list);
    const auto& processes = sim().processes();
    int counts[5]{};          // đếm theo thứ tự enum: New, Ready, Running, Waiting, Terminated
    int selectedRow = -1;

    for (int row = 0; row < static_cast<int>(processes.size()); ++row) {
        const Process& p = processes[row];
        const CpuContext c = sim().contextForPid(p.pid);
        ++counts[static_cast<int>(p.state)];
        if (p.pid == app.selectedPid) selectedRow = row;

        // Cột đầu phải thêm bằng InsertItem, các cột sau gán bằng SetItemText.
        const std::wstring cells[] = {
            std::to_wstring(p.pid), toWide(p.name), toWide(stateName(p.state)),
            std::to_wstring(p.priority), std::to_wstring(c.pc), std::to_wstring(c.sp), hex(c.ax)};
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.pszText = const_cast<LPWSTR>(cells[0].c_str());
        ListView_InsertItem(ui.list, &item);
        for (int col = 1; col < 7; ++col) {
            ListView_SetItemText(ui.list, row, col, const_cast<LPWSTR>(cells[col].c_str()));
        }
    }

    if (selectedRow >= 0) {
        ListView_SetItemState(ui.list, selectedRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    setText(ui.flow, L"NEW: " + std::to_wstring(counts[0]) + L"     READY: " + std::to_wstring(counts[1]) +
        L"     RUNNING: " + std::to_wstring(counts[2]) + L"     WAITING: " + std::to_wstring(counts[3]) +
        L"     TERMINATED: " + std::to_wstring(counts[4]));
}

// Khung PCB Inspector (bên phải): thông tin và context của tiến trình đang chọn.
void showPcb() {
    const Process* p = selectedProcess();
    if (!p) {
        setText(ui.pcb, L"Select a process to inspect its PCB.");
        return;
    }
    const CpuContext c = sim().contextForPid(p->pid);
    setText(ui.pcb,
        L"PID: " + std::to_wstring(p->pid) + L"\r\n" +
        L"Name: " + toWide(p->name) + L"\r\n" +
        L"State: " + toWide(stateName(p->state)) + L"\r\n" +
        L"Priority: " + std::to_wstring(p->priority) + L"\r\n" +
        L"Executed instructions: " + std::to_wstring(p->executedInstructions) + L"\r\n\r\n" +
        (p->state == ProcessState::Running ? L"ACTIVE CPU CONTEXT\r\n" : L"SAVED PCB CONTEXT\r\n") +
        L"Program Counter (PC): " + std::to_wstring(c.pc) + L"\r\n" +
        L"Stack Pointer (SP):  " + std::to_wstring(c.sp) + L"\r\n" +
        L"AX: " + hex(c.ax) + L"\r\nBX: " + hex(c.bx) + L"\r\nCX: " + hex(c.cx) +
        L"\r\nDX: " + hex(c.dx) + L"\r\nFLAGS: " + hex(c.flags) + L"\r\n");
}

// Khung Event Log: 100 sự kiện gần nhất, tự cuộn xuống dòng cuối.
void showLog() {
    const auto& events = sim().events();
    std::wstring text;
    for (std::size_t i = events.size() > 100 ? events.size() - 100 : 0; i < events.size(); ++i) {
        text += L"t=" + std::to_wstring(events[i].time) + L"  ";
        if (events[i].pid > 0) text += L"PID " + std::to_wstring(events[i].pid) + L"  ";
        text += toWide(events[i].message) + L"\r\n";
    }
    setText(ui.log, text);

    const int end = GetWindowTextLengthW(ui.log);
    SendMessageW(ui.log, EM_SETSEL, end, end);
    SendMessageW(ui.log, EM_SCROLLCARET, 0, 0);
}

// Thanh trạng thái dưới cùng: CPU đang chạy ai, số lần context switch, thời gian mô phỏng.
void showStatus() {
    const int running = sim().runningPid();
    setText(ui.status,
        (running == -1 ? L"CPU: IDLE" : L"CPU: Running PID " + std::to_wstring(running)) +
        L"     |     Context switches: " + std::to_wstring(sim().contextSwitchCount()) +
        L"     |     Simulation time: " + std::to_wstring(sim().simulationTime()));
}

// Bật/tắt các nút theo trạng thái tiến trình đang chọn và theo việc Auto Replay có đang chạy không.
void updateButtons() {
    const Process* selected = selectedProcess();
    for (const ToolButton& b : toolButtons) {
        EnableWindow(b.hwnd, !(locked && b.lockWhileReplay));
    }
    for (const ActionButton& b : actionButtons) {
        const bool stateMatches = selected && selected->state == b.requiredState;
        EnableWindow(b.hwnd, stateMatches && !locked);
    }
}

// ---------- 3. Tạo control và bố cục ----------

void createControls(HWND window) {
    createFonts();

    ui.title = makeChild(window, L"STATIC", L"PROCESS STATE / PCB / CONTEXT SWITCH", SS_LEFT);
    SendMessageW(ui.title, WM_SETFONT, reinterpret_cast<WPARAM>(app.titleFont), TRUE);
    ui.subtitle = makeChild(window, L"STATIC", L"A simple interactive process management simulator", SS_LEFT);

    toolButtons = makeToolButtons();
    for (ToolButton& b : toolButtons) {
        b.hwnd = makeChild(window, L"BUTTON", b.text, BS_PUSHBUTTON, b.id);
    }
    actionButtons = makeActionButtons();
    for (ActionButton& b : actionButtons) {
        b.hwnd = makeChild(window, L"BUTTON", b.text, BS_PUSHBUTTON, b.id);
        EnableWindow(b.hwnd, FALSE);   // chưa chọn tiến trình nào
    }

    ui.flow = makeChild(window, L"STATIC",
        L"NEW -> READY -> RUNNING -> READY / WAITING / TERMINATED  |  WAITING -> READY",
        SS_LEFT | SS_CENTERIMAGE | WS_BORDER);
    ui.processHeading = makeChild(window, L"STATIC", L"PROCESS TABLE", SS_LEFT);
    ui.pcbHeading = makeChild(window, L"STATIC", L"PCB INSPECTOR", SS_LEFT);
    ui.logHeading = makeChild(window, L"STATIC", L"EVENT LOG", SS_LEFT);

    ui.list = makeChild(window, WC_LISTVIEWW, L"",
        LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER, 0, {}, WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(ui.list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    static const struct { const wchar_t* title; int width; } columns[] = {
        {L"PID", 55}, {L"Name", 145}, {L"State", 95}, {L"Priority", 65}, {L"PC", 75}, {L"SP", 75}, {L"AX", 70}};
    for (int i = 0; i < 7; ++i) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        column.pszText = const_cast<LPWSTR>(columns[i].title);
        column.cx = columns[i].width;
        column.iSubItem = i;
        ListView_InsertColumn(ui.list, i, &column);
    }

    // PCB và Event Log là ô chữ nhiều dòng chỉ đọc, dùng font đơn cách (Consolas) cho thẳng cột.
    const DWORD readOnlyText = ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER;
    ui.pcb = makeChild(window, L"EDIT", L"", readOnlyText, 0, {}, WS_EX_CLIENTEDGE);
    ui.log = makeChild(window, L"EDIT", L"", readOnlyText, 0, {}, WS_EX_CLIENTEDGE);
    SendMessageW(ui.pcb, WM_SETFONT, reinterpret_cast<WPARAM>(app.monoFont), TRUE);
    SendMessageW(ui.log, WM_SETFONT, reinterpret_cast<WPARAM>(app.monoFont), TRUE);

    ui.status = makeChild(window, L"STATIC", L"Ready.", SS_LEFT | SS_CENTERIMAGE | SS_SUNKEN);
}

// Sắp xếp lại vị trí mọi control mỗi khi cửa sổ đổi kích thước.
void layout(int width, int height) {
    const int margin = 14, gap = 8, statusHeight = 25;
    MoveWindow(ui.title, margin, 10, width - 2 * margin, 30, TRUE);
    MoveWindow(ui.subtitle, margin, 42, width - 2 * margin, 22, TRUE);

    // Thanh công cụ: các nút xếp ngang, mỗi nút có chiều rộng riêng.
    int x = margin;
    for (const ToolButton& b : toolButtons) {
        MoveWindow(b.hwnd, x, 73, b.width, 32, TRUE);
        x += b.width + gap;
    }
    MoveWindow(ui.flow, margin, 113, width - 2 * margin, 34, TRUE);

    // Hàng nút thao tác: chia đều chiều ngang cho tất cả các nút.
    const int count = static_cast<int>(actionButtons.size());
    const int actionWidth = (width - 2 * margin - (count - 1) * gap) / count;
    for (int i = 0; i < count; ++i) {
        MoveWindow(actionButtons[i].hwnd, margin + i * (actionWidth + gap), 158, actionWidth, 36, TRUE);
    }

    // Thân cửa sổ: bảng tiến trình (62% chiều rộng) bên trái, PCB bên phải, Event Log phía dưới.
    const int bodyTop = 222;
    const int logHeight = std::max(125, height / 4);
    const int bodyHeight = std::max(130, height - statusHeight - logHeight - 55 - bodyTop);
    const int leftWidth = (width - 3 * margin) * 62 / 100;
    const int rightX = 2 * margin + leftWidth;
    const int rightWidth = width - rightX - margin;

    MoveWindow(ui.processHeading, margin, bodyTop - 20, leftWidth, 18, TRUE);
    MoveWindow(ui.pcbHeading, rightX, bodyTop - 20, rightWidth, 18, TRUE);
    MoveWindow(ui.list, margin, bodyTop, leftWidth, bodyHeight, TRUE);
    MoveWindow(ui.pcb, rightX, bodyTop, rightWidth, bodyHeight, TRUE);

    const int logY = bodyTop + bodyHeight + 28;
    MoveWindow(ui.logHeading, margin, logY - 19, width - 2 * margin, 18, TRUE);
    MoveWindow(ui.log, margin, logY, width - 2 * margin, std::max(90, height - logY - statusHeight - 5), TRUE);
    MoveWindow(ui.status, 0, height - statusHeight, width, statusHeight, TRUE);
}

// ---------- 4. Nhận thông điệp Windows ----------

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        app.window = window;
        createControls(window);
        return 0;

    case WM_SIZE:
        if (ui.status) layout(LOWORD(lParam), HIWORD(lParam));   // ui.status null = control chưa tạo xong
        return 0;

    case WM_GETMINMAXINFO:   // kích thước nhỏ nhất của cửa sổ
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {980, 650};
        return 0;

    case WM_COMMAND: {       // người dùng bấm một nút: tìm nút có id tương ứng rồi chạy
        const int id = LOWORD(wParam);
        for (ToolButton& b : toolButtons) {
            if (b.id == id) { perform(b.run); return 0; }
        }
        for (ActionButton& b : actionButtons) {
            if (b.id == id) { perform(b.run); return 0; }
        }
        break;
    }

    case WM_NOTIFY: {        // người dùng chọn dòng khác trong bảng tiến trình
        const auto* header = reinterpret_cast<const NMHDR*>(lParam);
        if (!refreshing && app.simulator && header->hwndFrom == ui.list && header->code == LVN_ITEMCHANGED) {
            const int row = ListView_GetNextItem(ui.list, -1, LVNI_SELECTED);
            const auto& processes = sim().processes();
            if (row >= 0 && row < static_cast<int>(processes.size())) {
                app.selectedPid = processes[row].pid;
                refreshUi();
            }
        }
        return 0;
    }

    case WM_DESTROY:
        destroyFonts();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace

// ---------- 5. Hàm public (khai báo trong MainWindow.h) ----------

void refreshUi() {
    if (!app.simulator || refreshing) return;
    const ScopedFlag busy(refreshing);

    if (!selectedProcess()) {   // chưa chọn hoặc PID không còn: ưu tiên tiến trình đang chạy, nếu không thì dòng đầu
        app.selectedPid = sim().runningPid() != -1 ? sim().runningPid() : sim().processes().front().pid;
    }
    showProcessTable();
    showPcb();
    showLog();
    showStatus();
    updateButtons();
}

void loadProcessFile(const fs::path& path) {
    // Nếu đọc file lỗi thì ném lỗi ngay ở dòng này và Simulator cũ vẫn được giữ nguyên.
    app.simulator = std::make_unique<Simulator>(loadProcessesCsv(path));
    app.selectedPid = sim().processes().front().pid;
    refreshUi();
    setText(ui.status, L"Loaded: " + path.filename().wstring());
}

void loadSampleFile() {
    const fs::path sample = app.projectRoot / L"input" / L"sample_processes.csv";
    if (!fs::exists(sample)) {
        throw std::runtime_error("Sample CSV was not found. Use Import CSV to select a file.");
    }
    loadProcessFile(sample);
}

void resetSimulation() {
    if (!app.simulator) throw std::runtime_error("Load process data first.");
    sim().reset();
    app.selectedPid = sim().processes().front().pid;
}

void lockMainWindow(bool lock) {
    locked = lock;
    updateButtons();
}

bool createMainWindow(HINSTANCE instance, int showCommand) {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = L"ProcessStatePcbWindow";
    if (!RegisterClassW(&windowClass)) return false;

    HWND window = CreateWindowExW(0, windowClass.lpszClassName, L"Process Management Simulator",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1180, 820, nullptr, nullptr, instance, nullptr);
    if (!window) return false;

    ShowWindow(window, showCommand);
    UpdateWindow(window);
    return true;
}
