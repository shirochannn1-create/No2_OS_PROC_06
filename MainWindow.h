// Cửa sổ chính (chi tiết xem MainWindow.cpp).
#pragma once

#include "App.h"

// Tạo và hiện cửa sổ chính. Trả về false nếu thất bại.
bool createMainWindow(HINSTANCE instance, int showCommand);

// Vẽ lại toàn bộ giao diện theo trạng thái hiện tại của Simulator.
void refreshUi();

void loadProcessFile(const fs::path& path);   // nạp file process CSV, thay Simulator hiện tại
void loadSampleFile();                        // nạp input/sample_processes.csv
void resetSimulation();                       // đưa tất cả tiến trình về New
void lockMainWindow(bool locked);             // khóa/mở các nút thao tác tay (dùng khi Auto Replay chạy)
