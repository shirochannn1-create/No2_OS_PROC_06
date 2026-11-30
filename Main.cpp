// =============================================================================
// Main.cpp — Điểm vào chương trình: khởi tạo, mở cửa sổ chính, chạy vòng lặp thông điệp.
//
// Toàn bộ chương trình gồm 3 lớp:
//   Lõi (không dính Windows) : Simulator, Csv, Scenario
//   Giao diện Windows        : App (tiện ích dùng chung), MainWindow, ReplayWindow
//   Khởi động                : Main.cpp (file này)
// =============================================================================
#include "App.h"
#include "MainWindow.h"
#include "ReplayWindow.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    app.instance = instance;
    app.projectRoot = findProjectRoot();

    // Bật các control nâng cao (bảng ListView và thanh tiến trình ProgressBar).
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);

    if (!registerReplayWindowClass(instance) || !createMainWindow(instance, showCommand)) return 1;

    try {
        loadSampleFile();   // nạp sẵn input/sample_processes.csv cho tiện
    } catch (const std::exception& error) {
        showError(error);   // không có file mẫu thì vẫn chạy được, người dùng tự Import CSV
    }

    // Vòng lặp thông điệp: nhận và chuyển sự kiện (bấm nút, timer...) cho các cửa sổ.
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
