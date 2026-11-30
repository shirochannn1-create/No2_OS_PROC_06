# Process State Simulator (Windows, C++ / Win32)

Ứng dụng desktop mô phỏng **quản lý tiến trình** của hệ điều hành: PCB, 5 trạng thái
(New, Ready, Running, Waiting, Terminated), lưu/nạp context khi context switch, và **Auto Replay** chạy kịch bản từ file CSV.

## Yêu cầu
- Windows 10/11, Visual Studio 2019 trở lên (workload "Desktop development with C++"), C++17.

## Cài đặt và chạy
1. Mở solution / project trong Visual Studio, chọn cấu hình `x64 | Debug` hoặc `Release`.
2. Language Standard: **ISO C++17**; Character Set: **Unicode**.
3. Bấm **Build -> Run** (F5). Chương trình tự tìm `input/sample_processes.csv` (đi ngược lên tối đa 5 thư mục từ thư mục hiện tại và thư mục chứa `.exe`).
4. Hoặc chạy trực tiếp file `.exe` đã build, đặt thư mục `input/` cạnh dự án.

## Cách dùng
| Nút | Tác dụng |
|---|---|
| Load Sample / Import CSV | Nạp danh sách tiến trình (tất cả về New) |
| Admit | New -> Ready |
| Switch CPU | Ready -> Running (nếu CPU bận: context switch, tiến trình cũ về Ready) |
| Execute One Step | Chạy 1 lệnh giả lập: PC và AX tăng 1 |
| Request I/O | Running -> Waiting |
| Complete I/O | Waiting -> Ready |
| Terminate | Running -> Terminated |
| Reset | Đưa tất cả về New, xóa nhật ký |
| Export CSV | Ghi kết quả và trace ra CSV |
| Auto Replay... | Mở cửa sổ chạy kịch bản tự động |

Nút chỉ bật khi hợp lệ với trạng thái tiến trình đang chọn. Thao tác sai trạng thái luôn bị từ chối bằng hộp thoại lỗi, chương trình không crash.

## Định dạng file input

### 1. Danh sách tiến trình (`input/sample_processes.csv`)
10 cột: `pid,name,priority,pc,sp,ax,bx,cx,dx,flags`

| Cột | Kiểu | Ràng buộc |
|---|---|---|
| pid | số nguyên | > 0, không trùng nhau |
| name | chuỗi | không rỗng; có thể đặt trong `"..."` nếu chứa dấu phẩy |
| priority | số nguyên | 0 đến 255 |
| pc, sp | số nguyên không âm | 32 bit |
| ax, bx, cx, dx, flags | số nguyên không âm | 0 đến 65535 |

Dòng trống, dòng bắt đầu bằng `#`, và dòng tiêu đề được bỏ qua. Hỗ trợ file UTF-8 có BOM.

### 2. Kịch bản Auto Replay (`input/sample_scenario.csv`)
5 cột: `time_s,action,target,repeat,every_s`

| Cột | Ý nghĩa |
|---|---|
| time_s | Giây (từ lúc bấm Start Replay), >= 0 |
| action | `load`, `reset`, `admit`, `switch`, `execute`, `request_io`, `complete_io`, `terminate` |
| target | PID cho `admit`/`switch`/`complete_io` (`all` để admit mọi tiến trình New); tên file CSV cho `load`; để trống với action còn lại |
| repeat | Số lần lặp, 1 đến 100000 (mặc định 1) |
| every_s | Khoảng cách giữa các lần lặp (giây), > 0 (mặc định 1) |

Ví dụ `2,execute,,5,1`: tại giây 2, 3, 4, 5, 6 mỗi lần chạy 1 lệnh. Ô Speed (0.1 đến 100) nhân tốc độ thời gian của kịch bản.

## Định dạng output
- `<tên>.csv`: `pid,name,state,priority,pc,sp,ax,bx,cx,dx,flags,executed_instructions` (context hiện tại của từng tiến trình).
- `<tên>_trace.csv`: `time,pid,event` (nhật ký mọi sự kiện: đổi trạng thái, context save/restore, context switch).
- Ví dụ: `output/sample_results.csv` và `output/sample_results_trace.csv`.

## Cấu trúc mã nguồn
- Lõi (không dính Windows): `Simulator`, `Csv`, `Scenario`
- Giao diện Win32: `App`, `MainWindow`, `ReplayWindow`
- Khởi động: `Main.cpp`
- Kiểm thử: `tests/Tests.cpp` (59 test case), `tests/Benchmark.cpp`; hướng dẫn trong `tests/README.md`
- Báo cáo kiểm thử và hiệu năng: `docs/TestPlan.md`

## Xử lý lỗi
Mọi lỗi định dạng CSV báo kèm tên file và số dòng, ví dụ `sample.csv: Line 3: invalid value in column 'priority'.`
Lỗi trong lúc replay dừng timer, báo kèm số dòng của kịch bản.

## Thành viên và phân công
| Thành viên | Vai trò |
|---|---|
| (điền) | Trưởng nhóm, quản lý tiến độ |
| (điền) | Thuật toán / Simulator |
| (điền) | Giao diện Win32 |
| (điền) | Kiểm thử, tài liệu |

## Liên kết
- Git repository: (điền)
- Video demo: (điền)
