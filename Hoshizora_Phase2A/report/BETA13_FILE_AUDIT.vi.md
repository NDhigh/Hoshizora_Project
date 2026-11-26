# Kiểm kê file chạy Beta 13 và dọn workspace

Ngày kiểm kê: 27-11-2026
Phạm vi: `Hoshizora_Phase2A` trong workspace `beta_version_13_dev`.

## Kết luận về bản đang có

Workspace có bài kiểm tra parity mang tên Beta 13, nhưng chưa xác minh được một bộ chạy độc lập Beta 13. README của nhánh ghi `0.3.0-beta.12`; các EXE trong `dist`, `dist-system` và `dist-portable` đều có FileVersion/ProductVersion `0.3.0-beta.12`. `tools/build.ps1` định nghĩa `HOSHIZORA_BETA_SAFE`, nên nó tạo nhánh Beta 12 an toàn. Gói `Beta13_hoshizora.zip` cũng không phải bản Beta 13: hash các EXE bên trong trùng runtime Beta 12 và installer/uninstaller Beta 10.

Vì vậy, kết quả dưới đây xác minh bộ parity Beta 13 chạy trên các binary Beta 12 đang có; nó không chứng minh đã build hoặc phát hành runtime Beta 13 độc lập.

## Luồng gọi và vai trò

| Thành phần | Được gọi bởi / công việc | Kết quả kiểm tra |
| --- | --- | --- |
| `tools/Test-Beta13-Parity.ps1` | Entry point của parity suite; biên dịch test từ `tests/`, chạy mock service, rồi gọi self-test của `dist-system` và `dist-portable`. | Chạy được ở Release; không bắt đầu dò phần cứng. |
| `tests/coolmoon_adapter_tests.cpp` | Kiểm tra đường điều khiển Coolmoon qua packet sink chỉ dành cho test. | 20 checks, 0 lỗi; không truy cập controller vật lý. |
| `tests/vendor_adapter_tests.cpp` | Kiểm tra vendor bridge/backend bằng ABI stubs. | 47 checks, 0 lỗi; không load DLL hay thực hiện I/O vật lý. |
| `tests/foundation_tests.cpp` | Kiểm tra policy/runtime foundation ở chế độ mock/offline. | 73 checks, 0 lỗi. |
| `tests/beta13_parity_tests.cpp` | Kiểm tra parity GUI/discovery; gồm cold mock và phản hồi ready từ named pipe tổng hợp. | 11 + 11 checks, 0 lỗi. “ReadyLive” dùng pipe tổng hợp, không phải service phần cứng. |
| `tests/gui_ipc_integration.cpp` | Tạo GUI worker Win32 ẩn kết nối mock service. | 11 checks, 0 lỗi; log xác nhận không dùng phần cứng thật. |
| `dist-system/HoshizoraService.exe` | Được runner sao chép vào thư mục tạm và chạy với `--mock`. | Bản hiện có là Beta 12; mock test không khởi tạo SDK/controller. |
| `dist-system/Hoshizora.exe`, `dist-portable/Hoshizora.exe` | Runner gọi `--self-test` và `--runtime-self-test`. | Mỗi GUI: 680 self-test checks và 24 runtime checks, đều 0 lỗi. Binary là Beta 12. |
| `tools/build.ps1` | Biên dịch `src/service.cpp`, backend, `src/ui.cpp`, `src/session_helper.cpp` cùng resource từ `assets/`; bật `HOSHIZORA_BETA_SAFE`. | Đây là luồng build Beta 12, không phải build Beta 13. Không chạy lại trong lượt dọn này. |

Tổng cộng parity run hiện tại ghi nhận 1.581 checks, 0 lỗi. Có 12 cảnh báo compiler; chúng không làm test thất bại. Log nằm trong `report/logs/parity/`.

Các ảnh, tài liệu, log, telemetry, cache và dữ liệu mock không được chạy như chương trình; vai trò của chúng được phân loại bằng cấu trúc thư mục, tham chiếu trong script/source và metadata file. Những probe có thể truy cập thiết bị được giữ ở dạng source và không được chạy. Không có thao tác thay đổi LED/phần cứng trong đợt này.

## Đã chuyển vào TrashWorkingSpace

Batch: `E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\Hoshizora\WorkingSpace\TrashWorkingSpace\beta13_cleanup_2026-11-27`.

- 10.464 file build/test/cache trong `.generated`.
- 7 file gói/runtime thừa: ZIP gắn nhãn Beta 13 nhưng chứa binary Beta 12/Beta 10, installer Beta 10, mock state, và source dump không có tham chiếu.
- 32 file thuộc installer Beta 10: source, test, script và bằng chứng cũ.
- 27 file script/fixture lịch sử Beta 5–11 và benchmark cũ.
- 19 file bằng chứng/đầu ra cũ như live-trial, disassembly, self-test cũ và log đã được parity output mới thay thế.

Tổng: 10.549 file, 791.431.428 byte. SHA-256 của toàn bộ 10.549 file đã được đối chiếu sau khi chuyển; không còn file nguồn nào trong các mục đã chọn. `AUDIT_MANIFEST.csv` lưu đường dẫn tương đối gốc, kích thước, SHA-256 và lý do phân loại; `MOVE_STATUS.csv` ghi xác minh sau chuyển.

## Giữ lại

- `src/`, `assets/`, `tests/`, `tools/` và `third_party/` cần cho mã nguồn, bộ kiểm tra hiện hành hoặc luồng build Beta 12 còn được README mô tả.
- `dist/`, `dist-system/`, `dist-portable/` được giữ vì runner parity gọi các binary này; metadata hiện tại là Beta 12.
- `dist-portable/user-data/` được giữ nguyên vì chứa profile, thiết lập giao diện và telemetry runtime.
- Log parity vừa chạy và log build offline hiện có được giữ trong `report/logs/`.
- Các directive Beta 10/Beta 12 được giữ vì chúng nêu hợp đồng an toàn và trạng thái của nhánh.

README đã được cập nhật để chỉ đúng vị trí lưu các installer Beta 10. Các file được chuyển để bảo toàn đường dẫn tương đối; không xóa file gốc. Năm bản sao trung gian trùng SHA-256 trong Trash được bỏ sau khi đã xác minh bản lưu chính.
