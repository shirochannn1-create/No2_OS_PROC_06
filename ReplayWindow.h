// Cửa sổ Auto Replay (chi tiết xem ReplayWindow.cpp).
#pragma once

#include "App.h"

bool registerReplayWindowClass(HINSTANCE instance);   // gọi một lần lúc khởi động
void showReplayWindow();                              // mở cửa sổ (hoặc đưa lên trước nếu đã mở)
