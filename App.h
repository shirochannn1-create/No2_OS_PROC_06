// =============================================================================
// App.h — Trạng thái dùng chung và các tiện ích Win32 cho mọi cửa sổ.
//
// File này gom những thứ mà cả cửa sổ chính (MainWindow) lẫn cửa sổ Auto Replay (ReplayWindow)
// đều cần: Simulator hiện tại, tiến trình đang chọn, hộp thoại mở/lưu file, hiện lỗi...
// =============================================================================
#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include "Simulator.h"

#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;

// Vị trí và kích thước của một control. Mặc định sẽ được layout() đặt lại sau.
struct Box {
    int x = 0, y = 0, w = 10, h = 10;
};

// Trạng thái dùng chung của ứng dụng (chỉ có đúng một biến toàn cục: app).
struct App {
    HINSTANCE instance = nullptr;
    HWND window = nullptr;                          // cửa sổ chính
    HFONT normalFont = nullptr, titleFont = nullptr, monoFont = nullptr;
    std::unique_ptr<process_sim::Simulator> simulator;   // null nếu chưa nạp file nào
    fs::path projectRoot;                           // thư mục chứa input/sample_processes.csv
    int selectedPid = -1;                           // tiến trình đang chọn trên giao diện
};
extern App app;

// ----- Tiện ích -----
std::wstring toWide(const std::string& utf8);      // Windows API cần chuỗi wide (UTF-16)
void showError(const std::exception& error);       // hiện hộp thoại báo lỗi
fs::path findProjectRoot();

// Chạy fn; nếu fn ném lỗi thì hiện hộp thoại lỗi và trả về false. Đây là nơi duy nhất bắt lỗi
// cho các thao tác do người dùng bấm nút.
bool runGuarded(const std::function<void()>& fn);

void createFonts();
void destroyFonts();

// Tạo một control con (nút, ô chữ, ô nhập...) với font mặc định.
HWND makeChild(HWND parent, const wchar_t* className, const wchar_t* text, DWORD style,
               int id = 0, Box box = {}, DWORD exStyle = 0);

inline void setText(HWND control, const std::wstring& text) { SetWindowTextW(control, text.c_str()); }

// Hộp thoại mở/lưu file CSV. Trả về nullopt nếu người dùng bấm Cancel.
std::optional<fs::path> pickOpenCsv(HWND owner, const fs::path& startFolder);
std::optional<fs::path> pickSaveCsv(HWND owner, const wchar_t* defaultName);
