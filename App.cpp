// App.cpp — Cài đặt các tiện ích Win32 dùng chung (xem App.h).
#include "App.h"

#include <iterator>

App app;

std::wstring toWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) return L"[Text conversion error]";
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), size);
    return result;
}

void showError(const std::exception& error) {
    MessageBoxW(app.window, toWide(error.what()).c_str(), L"Operation failed", MB_OK | MB_ICONWARNING);
}

bool runGuarded(const std::function<void()>& fn) {
    try {
        fn();
        return true;
    } catch (const std::exception& error) {
        showError(error);
        return false;
    }
}

// Tìm thư mục chứa input/sample_processes.csv: thử từ thư mục hiện tại, rồi từ thư mục của file .exe;
// mỗi nơi đi ngược lên tối đa 5 cấp. Cách này giúp chạy được cả khi mở từ Visual Studio lẫn khi bấm file .exe.
fs::path findProjectRoot() {
    auto search = [](fs::path folder) -> fs::path {
        for (int level = 0; level < 5; ++level) {
            if (fs::exists(folder / L"input" / L"sample_processes.csv")) return folder;
            if (folder == folder.root_path()) break;
            folder = folder.parent_path();
        }
        return {};
    };

    wchar_t exePath[MAX_PATH * 4]{};
    GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));

    for (const fs::path& start : {fs::current_path(), fs::path(exePath).parent_path()}) {
        const fs::path root = search(start);
        if (!root.empty()) return root;
    }
    return fs::current_path();
}

static HFONT makeFont(int height, int weight, int pitch, const wchar_t* face) {
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, pitch, face);
}

void createFonts() {
    if (app.normalFont) return;
    app.normalFont = makeFont(-16, FW_NORMAL, DEFAULT_PITCH, L"Segoe UI");
    app.titleFont = makeFont(-22, FW_BOLD, DEFAULT_PITCH, L"Segoe UI");
    app.monoFont = makeFont(-15, FW_NORMAL, FIXED_PITCH, L"Consolas");
}

void destroyFonts() {
    for (HFONT* font : {&app.normalFont, &app.titleFont, &app.monoFont}) {
        if (*font) DeleteObject(*font);
        *font = nullptr;
    }
}

HWND makeChild(HWND parent, const wchar_t* className, const wchar_t* text, DWORD style,
               int id, Box box, DWORD exStyle) {
    HWND control = CreateWindowExW(exStyle, className, text, WS_CHILD | WS_VISIBLE | style,
        box.x, box.y, box.w, box.h, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), app.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(app.normalFont), TRUE);
    return control;
}

std::optional<fs::path> pickOpenCsv(HWND owner, const fs::path& startFolder) {
    wchar_t fileName[MAX_PATH * 4]{};
    const std::wstring folder = startFolder.wstring();

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"CSV files (*.csv)\0*.csv\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = fileName;
    dialog.nMaxFile = static_cast<DWORD>(std::size(fileName));
    dialog.lpstrInitialDir = folder.c_str();
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&dialog)) return std::nullopt;
    return fs::path(fileName);
}

std::optional<fs::path> pickSaveCsv(HWND owner, const wchar_t* defaultName) {
    wchar_t fileName[MAX_PATH * 4]{};
    wcsncpy_s(fileName, defaultName, _TRUNCATE);

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"CSV files (*.csv)\0*.csv\0";
    dialog.lpstrFile = fileName;
    dialog.nMaxFile = static_cast<DWORD>(std::size(fileName));
    dialog.lpstrDefExt = L"csv";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&dialog)) return std::nullopt;
    return fs::path(fileName);
}
