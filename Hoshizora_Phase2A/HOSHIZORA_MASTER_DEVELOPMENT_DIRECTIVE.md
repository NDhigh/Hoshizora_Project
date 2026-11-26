# HOSHIZORA — MASTER DEVELOPMENT DIRECTIVE
## PERFORMANCE-FIRST PERSONAL LIGHTING UNIVERSE
### Native Windows · Unified Effects · Adaptive Hardware · Galactic Horizon

**Project:** HOSHIZORA (星空)

**Product:** HOSHIZORA RGB Control Center

**Identity:** One Universe. Every Light.

**Baseline:** HOSHIZORA 0.1.0 Native Windows x64

**Language:** Tiếng Việt cho yêu cầu và báo cáo; tiếng Anh cho tên API, code, symbol và thuật ngữ kỹ thuật.

**Workspace dự kiến:** `E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\Hoshizora` - kiểm thử và làm việc thử trong "E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\Hoshizora\Beta", mỗi lần tạo kiểm thử thì tự động tạo folder beta_version_1 chứa file test trong đấy và lần lượt tăng dần khi chủ project phát hiện lỗi trong khi test beta, ví dụ beta_version_2 beta_version_3 ....  - build chính thức vào đường dẫn E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\Hoshizora\Release với clean code build khi chủ xác nhận pass hết các điều kiện bên dưới 

Đường dẫn trên chỉ là tham chiếu. Phải xác minh source thực tế, phiên bản mới nhất và tình trạng working tree trước khi sửa đổi.

---

# 01 — VAI TRÒ VÀ TRÁCH NHIỆM

Astral, bạn đảm nhận trách nhiệm của:

- Principal C++/Windows Engineer.
- RGB Hardware & HID Engineer.
- Software Architect.
- Performance Engineer.
- Native Desktop UI/UX Engineer.
- Visual Art Director.
- Windows Installer & Deployment Engineer.
- Security & QA Auditor.

Đây là nhiệm vụ phát triển phần mềm thực tế, không phải nhiệm vụ chỉ tạo mockup, báo cáo hoặc kế hoạch.

Phải sử dụng codebase hiện có làm nền tảng.

Không viết lại toàn bộ dự án nếu có thể đạt mục tiêu bằng incremental refactoring.

Không thay đổi backend đang hoạt động chỉ vì muốn cấu trúc code trông hiện đại hơn.

Không tuyên bố hoàn thành khi mới build thành công hoặc chỉ khởi chạy Offline Preview.

---

# 02 — TẦM NHÌN SẢN PHẨM

HOSHIZORA là một dự án phần mềm cá nhân, không phải đối thủ của OpenRGB, SignalRGB hay các phần mềm thương mại.

Mục tiêu của dự án:

1. Hoạt động nhẹ, ổn định trên Windows.
2. Điều khiển ánh sáng trên PC và laptop thông qua các adapter tương thích.
3. Có thư viện hiệu ứng ánh sáng thống nhất.
4. Có khả năng thích ứng hiệu ứng theo loại thiết bị.
5. Hỗ trợ cả RGB nhiều màu và đèn nền đơn sắc.
6. Có thể tạo hiệu ứng theo âm thanh Windows.
7. Có giao diện Galactic Horizon mang phong cách anime sci-fi.
8. Có Windows Installer, icon, First-run và Application Lifecycle hoàn chỉnh.
9. Có thể mở rộng cho phần cứng mới mà không phải xây lại từ đầu.
10. Không gây tải hệ thống không cần thiết.

**Nguyên tắc cốt lõi:**

Build for today's hardware. Architect for tomorrow's hardware. Never pay tomorrow's performance cost today.

Không xây marketplace, hệ thống plugin trực tuyến, cloud backend hoặc một Universal RGB Framework đồ sộ khi chưa có nhu cầu.

Chức năng nào chưa cần sử dụng thì không được làm phát sinh hoạt động nền không cần thiết.

---

# 03 — NHỮNG GÌ PHẢI GIỮ TỪ HOSHIZORA 0.1.0

Trước khi triển khai, thực hiện Source Audit.

Các thành phần cần được kiểm toán và bảo toàn:

- Native C++17 / Win32 / GDI+ GUI.
- Windows Service và IPC hiện tại.
- Colorful iGame RGB backend.
- Lexar ARES RGB backend.
- ASRock HID backend.
- Coolmoon V10 backend.
- Profile management.
- Lighting Effects.
- Music A/B/C/D.
- Global/Link/Independent lighting behavior.
- Firmware-native lighting.
- Device topology.
- Physical Port / Order / RGB Flow / LED Count.
- Diagnostics và những tính năng hoạt động khác.

Đặc biệt:

Không tái kích hoạt PC Merge, virtual fan mapping hoặc gán RAM/GPU vào cổng quạt đã bị loại bỏ.

Không tự ý đổi firmware protocol, USB VID/PID hay SDK function của nhà sản xuất.

Không được thay đổi PWM ownership, Fan Speed, Boot Memory, Controller Pairing hoặc topology khi đang thực hiện công việc UI và effect engine.

Nếu một thành phần trong báo cáo cũ chỉ được kiểm thử bằng mock, phải giữ nguyên phân loại MOCK VERIFIED, không tự nâng thành HARDWARE VERIFIED.

**Yêu cầu bàn giao:** `HOSHIZORA_BASELINE_AUDIT.md`.

---

# 04 — KIẾN TRÚC TRUNG TÂM

## ONE EFFECT LIBRARY — MANY HARDWARE ADAPTERS

HOSHIZORA phải phân tách tối thiểu thành năm thành phần:

**A. Device Discovery**

Phát hiện những thiết bị có khả năng chiếu sáng, dựa trên interface đã hỗ trợ.

**B. Device Registry**

Lưu danh tính thiết bị, trạng thái kết nối, khả năng điều khiển và adapter phù hợp.

**C. HOSHIZORA Effect Engine**

Định nghĩa và thực thi logic hiệu ứng độc lập với nhà sản xuất.

**D. Capability Translator**

Ánh xạ hiệu ứng sang các dạng output như RGB, brightness, zone frame hoặc matrix frame.

**E. Hardware Adapter**

Chuyển output trừu tượng thành lệnh thực tế của thiết bị.

Luồng logic:

Device Discovery → Device Registry → Capabilities → HOSHIZORA Effect Engine → Capability Translator → Hardware Adapter → Physical Lighting Device.

Không đặt các lệnh vendor-specific trong Effect Engine hoặc UI.

Không xây dựng `if/else/switch-case` theo từng hãng rải rác trong `ui.cpp`, Service và Effect Engine.

Có thể sử dụng dispatch table, adapter registry hoặc interface C++ đơn giản. Không bắt buộc xây runtime plugin DLL động.

Các adapter không phù hợp với hệ thống hiện tại không được khởi tạo không cần thiết.

---

# 05 — THƯ VIỆN 16 HIỆU ỨNG HOSHIZORA

Đây là yêu cầu trọng tâm.

Phải bảo toàn 16 hiệu ứng đang xuất hiện trong Lighting Studio:

1. Lighting.
2. Flicker.
3. Breath.
4. Tune.
5. Lightning.
6. Music A.
7. Music B.
8. Music C.
9. Music D.
10. Rainbow.
11. Color Cycle.
12. Starry.
13. Status.
14. Immerse.
15. New Start.
16. Pulse.

Không được xóa hoặc âm thầm thay đổi hành vi của những hiệu ứng đã hoạt động.

## 5.1. Effect Audit

Đối với mỗi effect, xác định:

- ID và tên hiệu ứng.
- Hành vi thực tế.
- Native effect hay Host-generated effect.
- Các tham số hỗ trợ.
- Đầu vào RGB, Audio, Screen hoặc Sensor.
- Có yêu cầu nhiều LED hay không.
- Có thể hoạt động trên thiết bị một vùng không.
- Có thể chuyển thành Brightness-only không.
- Giới hạn cập nhật phần cứng.
- Backend đã được kiểm chứng.
- Backend chưa được kiểm chứng.
- Chi phí CPU/RAM khi chạy.

Không suy đoán chức năng từ tên hiệu ứng.

Ví dụ, `Status` có thể phụ thuộc dữ liệu cảm biến thật. Không cho phép tính năng này hiển thị dữ liệu giả khi sensor không tồn tại.

## 5.2. Native Effect và Host Effect

Ưu tiên Native Effect khi:

- Firmware đã hỗ trợ.
- Hành vi phù hợp.
- Các tham số tương đương.
- Không gây xung đột ownership.
- Giảm đáng kể nhu cầu cập nhật liên tục từ host.

Sử dụng Host-generated Effect khi:

- Firmware không có hiệu ứng phù hợp.
- Adapter hỗ trợ cập nhật ánh sáng.
- Tốc độ cập nhật được kiểm soát.
- Chi phí tài nguyên hợp lý.
- Không gây nguy cơ cho controller.

Không giả định rằng hiệu ứng cùng tên của hai hãng có cùng hành vi.

## 5.3. Định danh riêng của HOSHIZORA

Effect Engine phải sử dụng ID nội bộ ổn định do HOSHIZORA kiểm soát.

Không dùng opcode của iGame, Coolmoon hoặc ASRock như Effect ID toàn hệ thống.

Không để các thay đổi firmware vendor làm hỏng định danh profile của HOSHIZORA.

Có migration cho các profile sử dụng effect IDs cũ.

---

# 06 — CAPABILITY-DRIVEN LIGHTING

## LIGHTING CAPABILITY, NOT RGB DEVICE COUNT

Một thiết bị không cần có RGB nhiều màu mới được HOSHIZORA hỗ trợ.

Thiết kế Capability Model tối thiểu gồm:

- OnOff.
- BrightnessDiscrete.
- BrightnessContinuous.
- SingleColor.
- MultiZoneRGB.
- PerKeyRGB.
- Matrix2D.
- NativeEffects.

Các capability này chỉ là mô hình khởi điểm. Có thể mở rộng thêm các đặc tính như supported update rate, zone count, pixel topology và readback support.

Fan Control phải được mô hình hóa riêng, không mặc định là Lighting Capability.

## 6.1. Mức độ hỗ trợ hiệu ứng

Với từng thiết bị và hiệu ứng, phân loại:

**FULL SUPPORT**

Thiết bị thể hiện được hành vi hiệu ứng theo đặc tả.

**ADAPTED SUPPORT**

HOSHIZORA sử dụng biến thể phù hợp với khả năng phần cứng.

Ví dụ, `Breath` trên đèn trắng có thể chuyển thành độ sáng lên/xuống.

**UNSUPPORTED**

Thiết bị hoặc adapter không thể thực hiện hiệu ứng.

Không tuyên bố `Rainbow` được hỗ trợ đầy đủ trên một đèn trắng chỉ vì có thể cho độ sáng biến đổi.

Nếu tạo biến thể lấy cảm hứng từ hiệu ứng màu, phải ghi rõ đây là chế độ thích ứng và mô tả hành vi thực tế.

## 6.2. Ví dụ ánh xạ

**RGB nhiều vùng:** màu sắc, chuyển động, nhịp sáng, hiệu ứng nhiều vùng.

**RGB một vùng:** màu sắc và thay đổi màu/độ sáng theo thời gian; không giả lập chuyển động không gian.

**Đèn trắng có độ sáng liên tục:** On/Off, Brightness, Breath và các dạng Audio Reactive Brightness phù hợp.

**Đèn trắng có Off/Low/High:** chỉ sử dụng các mức được hỗ trợ, không spam lệnh.

**LED Matrix:** hỗ trợ frame 2D nếu có adapter thực sự.

**Không có thiết bị:** Không chạy lighting worker vô ích.

Bàn giao `HOSHIZORA_EFFECT_CAPABILITY_MATRIX.md`.

---

# 07 — UNIVERSAL DEVICE DISCOVERY

HOSHIZORA phải chạy được trên nhiều máy tính khác nhau.

Không giả định có sẵn ASRock, Colorful, Lexar hoặc Coolmoon.

Phương pháp phát hiện phù hợp:

- Windows SetupAPI.
- Configuration Manager APIs.
- Windows device notifications.
- USB HID enumeration.
- HID LampArray.
- Supported Vendor SDK enumeration.
- Các interface phần cứng đã xác minh khác.

Ưu tiên read-only discovery.

Không gửi thử lệnh ghi vào những thiết bị chưa xác định.

Không quét SMBus/I²C tùy ý.

Không brute-force USB/HID để đoán giao thức.

Không giả định hai controller cùng nhãn thương mại dùng chung protocol.

## 7.1. Cơ chế phát hiện

Ưu tiên:

- Scan một lần khi khởi động.
- Cập nhật khi Windows phát hiện kết nối/ngắt kết nối.
- Manual Refresh.
- Polling giới hạn nếu SDK bắt buộc.

Không duy trì vòng quét USB liên tục khi không có thay đổi.

## 7.2. Device Identity

Mỗi thiết bị cần có định danh ổn định trong phạm vi có thể:

- Vendor/Product Identity.
- Device Interface Path.
- Model hoặc Revision nếu có.
- Adapter ID.
- Connection State.
- Capabilities.
- Lighting Zones.
- Hardware Ownership.
- Firmware Readback Availability.

Không hiển thị tên model giả khi chỉ đọc được tên controller chung.

Không để hai adapter cùng gửi lệnh đến một thiết bị vật lý.

Nếu Windows Dynamic Lighting và Vendor SDK cùng nhận một thiết bị, cần có ownership policy rõ ràng.

---

# 08 — CÁC TRƯỜNG HỢP PC VÀ LAPTOP

## A. PC hiện tại

Bảo toàn:

- Colorful iGame.
- Lexar ARES.
- ASRock HID.
- Coolmoon V10.

Đây là những backend hiện có, không phải cấu hình phần cứng bắt buộc.

## B. PC khác

Ứng dụng phải hoạt động bình thường khi không có các thiết bị trên.

Có thể mở rộng cho ASUS, MSI, Gigabyte, Nollie, Asiahorse hoặc các controller khác khi có adapter tương thích.

Không tuyên bố hỗ trợ chỉ vì thiết bị được liệt kê trong roadmap.

## C. Gaming Laptop

Thiết kế cho khả năng hỗ trợ:

- RGB keyboard.
- Multi-zone keyboard.
- Per-key RGB.
- Logo lighting.
- Lightbar.
- Chassis LED.
- AniMe Matrix.
- Slash Lighting.
- Các hệ thống LED đặc thù.

Không giả định mọi laptop cùng hãng sử dụng một protocol.

## D. Office Laptop

Đây là một tình huống sử dụng chính thức.

Nếu laptop chỉ có một đèn nền bàn phím trắng nhưng có API điều khiển hợp lệ:

- Hiển thị Brightness Control.
- Cho phép bật/tắt.
- Cho phép dùng hiệu ứng thích ứng được hỗ trợ.
- Hỗ trợ Audio Reactive Brightness khi phần cứng cho phép cập nhật đủ phù hợp.

Nếu phát hiện đèn nhưng chưa có driver:

`Đã phát hiện thiết bị chiếu sáng — Chưa hỗ trợ điều khiển.`

Nếu không phát hiện thiết bị tương thích:

`Không phát hiện thiết bị chiếu sáng được HOSHIZORA hỗ trợ.`

Không khẳng định laptop không có LED chỉ vì HOSHIZORA chưa nhận diện được.

---

# 09 — AUDIO REACTIVE ENGINE

HOSHIZORA phải có nền tảng xử lý hiệu ứng theo âm thanh đang phát trên Windows.

## 9.1. Audio Capture

Ưu tiên WASAPI Loopback.

- Chỉ hoạt động khi người dùng bật Audio Reactive.
- Không tự bật microphone.
- Không lưu audio thành file.
- Không upload âm thanh.
- Không yêu cầu Internet.
- Không thực hiện capture không cần thiết.
- Xử lý thay đổi output audio endpoint.
- Xử lý silence và endpoint disconnect.
- Tôn trọng giới hạn nội dung được bảo vệ.

Ưu tiên xử lý audio trong user-session process thích hợp, không đặt logic phụ thuộc thiết bị phát âm thanh trong Service một cách không cần thiết.

## 9.2. Audio Analysis

Sử dụng những kỹ thuật nhẹ:

- RMS.
- Peak.
- Smoothing.
- Sensitivity.
- Attack/Release.
- Noise Floor.
- Hysteresis.
- Command Rate Limiting.

Không sử dụng FFT, GPU processing hoặc neural model nếu chỉ cần tính độ sáng theo âm lượng.

## 9.3. Output Adaptation

**Đèn trắng:** âm lượng → Brightness.

**RGB một vùng:** âm lượng → Brightness hoặc Color.

**Multi-zone RGB:** có thể sử dụng nhiều kênh phân tích khi cần.

**LED Matrix:** thiết kế khả năng mở rộng, chưa bắt buộc làm Matrix Visualizer ở milestone đầu.

Không gửi hardware commands ở audio sample rate.

Không vượt quá command rate hợp lệ của thiết bị.

Không cập nhật đèn nếu output không thay đổi đáng kể.

Nếu controller quá chậm hoặc chỉ hỗ trợ vài mức sáng, phải giảm tần suất cập nhật hoặc báo hiệu ứng không phù hợp.

Khi tắt Audio Reactive, dừng capture, worker và giải phóng tài nguyên.

Không cho phép Audio Engine lỗi làm Service hoặc Fan Control mất an toàn.

---

# 10 — BRANDING VÀ NGUỒN GỐC PHƯƠNG PHÁP ĐIỀU KHIỂN

Đây là yêu cầu riêng của chủ dự án.

HOSHIZORA có thư viện hiệu ứng thống nhất. Giao diện thông thường không cần giải thích hiệu ứng được phát triển dựa trên nghiên cứu iGame Center, Mooncenter hoặc phần mềm ASRock.

Ví dụ, trong Lighting Studio, hiển thị:

`Breath`, `Rainbow`, `Pulse`, `Music A`...

Không bắt buộc hiển thị:

`iGame Breath`, `Mooncenter Rainbow`, `ASRock Pulse`...

Nếu đó là các effect được HOSHIZORA định nghĩa và thực thi ở tầng chung.

Tuy nhiên:

- Trang Devices phải nhận diện đúng hãng và model phần cứng.
- Không được giả mạo rằng một SDK hoặc thư viện bên thứ ba là do HOSHIZORA sở hữu.
- Không xóa thông tin giấy phép hoặc thông báo bắt buộc của dependency.
- Không trình bày phương pháp điều khiển tương thích như một protocol do HOSHIZORA phát minh nếu không đúng.
- Không sao chép nguyên mã nguồn hoặc tài nguyên bên thứ ba rồi cố tình xóa dấu vết để nhận quyền tác giả.

Đối với code tự viết và nghiên cứu riêng:

- Giữ trong source repository riêng của chủ dự án.
- Không đóng gói source vào Installer.
- Không đóng gói debug symbols hoặc protocol research logs không cần thiết.
- Không hiển thị raw USB/HID commands trong UI thông thường.
- Không đưa các tài liệu nghiên cứu nội bộ vào gói phát hành cho người dùng khác.

Bảo vệ implementation bằng kiểm soát source và nội dung phát hành, không phụ thuộc vào obfuscation xâm lấn.

**Lưu ý:** Không thể bảo đảm bí mật tuyệt đối cho giao thức xuất hiện trong binary hoặc lưu lượng phần cứng trên máy của người khác.

Đây là dự án cá nhân, không cần xây hệ thống bản quyền hoặc DRM riêng cho HOSHIZORA.

Tuy nhiên, mục đích phi thương mại không mặc nhiên loại bỏ nghĩa vụ giấy phép đối với mã, SDK hoặc thư viện của bên thứ ba. Kiểm tra các điều kiện thực sự áp dụng khi đóng gói hoặc phân phối dependency.

Không xây Private/Public Build phức tạp như một nhiệm vụ bắt buộc hiện tại. Trước mắt ưu tiên một bản phát triển cá nhân đáng tin cậy.

---

# 11 — CANONICAL HOSHIZORA NAMING

Chuẩn hóa danh tính ứng dụng mới:

| Thành phần | Tên mục tiêu |
|---|---|
| Product | HOSHIZORA RGB Control Center |
| GUI | `Hoshizora.exe` |
| Service Binary | `HoshizoraService.exe` |
| Session Helper | `HoshizoraSession.exe` |
| Service Display Name | HOSHIZORA Lighting Service |
| Installer | `HoshizoraSetup-x64.exe` |
| Install Directory | `%ProgramFiles%\Hoshizora` |
| User Configuration | `%LOCALAPPDATA%\Hoshizora` |
| Shared Configuration | `%ProgramData%\Hoshizora` |

Không bắt buộc đổi tất cả các file generic như `ui.cpp`, `service.cpp`, `protocol.h`.

Các namespace/module do dự án sở hữu có thể dùng prefix hoặc namespace `hoshizora` khi hợp lý.

Không thay tên các API của vendor.

Không hardcode đường dẫn ổ C nếu có thể dùng Windows Known Folders.

## 11.1. Legacy Migration

Cần kiểm kê:

- `LedRgbCenter.exe`.
- `LedRgbService.exe`.
- `LedRgbSession.exe`.
- `LedRamGpuService`.
- `\\.\pipe\LedRamGpu.v7`.
- `C:\ProgramData\LedRamGpu`.
- `C:\Program Files\LumaRgb`.

Không Find & Replace Named Pipe/Service Name trực tiếp.

Phải có Legacy Compatibility Layer, backup và rollback.

Giữ tương thích IPC v7 khi còn cần.

Nếu thay đổi wire format không tương thích để hỗ trợ Device Registry động, phải thiết kế protocol version mới có test và migration rõ ràng.

Không tạo hai Service cùng gửi lệnh tới một controller.

Không sửa Service đang cài trên máy thật nếu chưa được chủ dự án phê duyệt.

---

# 12 — NATIVE WINDOWS APPLICATION FOUNDATION

HOSHIZORA phải trở thành ứng dụng Windows thật sự, không chỉ là bản Offline Preview khởi chạy bằng CMD.

## 12.1. Main Application

Bắt buộc:

- `Hoshizora.exe` mở bằng double-click.
- Không yêu cầu CMD hoặc PowerShell trong quá trình sử dụng thông thường.
- Không có cửa sổ console không cần thiết.
- Có Application Icon.
- Có Version Information.
- Có GUI hoạt động kể cả khi Service offline.
- Có thông báo lỗi.
- Có Service Status.
- Có Device Status.
- Có Minimize/Maximize/Resize/Close.
- Có xử lý startup/shutdown và IPC timeout.
- Không yêu cầu Administrator chỉ để mở GUI.

## 12.2. Windows Installer

Tạo Installer thực sự.

Phải có:

- Fresh Install.
- Existing Installation Detection.
- Start Menu shortcut.
- Optional Desktop shortcut.
- Windows Installed Apps registration.
- Uninstaller.
- Dependency Check.
- Service Setup khi người dùng chấp thuận.
- Profile Preservation.
- Upgrade/Migration.
- Rollback.
- Installation Logs.

Sử dụng Inno Setup, WiX hoặc công nghệ phù hợp.

Trước khi cố định packaging, phải nghiên cứu yêu cầu App Identity nếu dự kiến sử dụng Windows Dynamic Lighting trong chế độ ambient/background.

Không mặc định Installer EXE thông thường tự đáp ứng yêu cầu app identity của mọi Windows lighting API.

Có thể cần MSIX hoặc Sparse Package với External Location. Phải đánh giá trên cơ sở tài liệu và thử nghiệm thực tế.

## 12.3. First-run Wizard

Thiết kế các bước:

1. Welcome.
2. Environment Detection.
3. Service & Legacy Detection.
4. Preview/Live Control Selection.
5. Finish.

Preview Mode không gửi hardware writes.

Live Control chỉ cho phép lệnh phần cứng khi Service, adapter và quyền điều khiển đã hợp lệ.

Nếu không có thiết bị LED, ứng dụng vẫn mở bình thường.

Không trình bày Preview Mode như trạng thái Live Control thành công.

---

# 13 — HOSHIZORA OFFICIAL ICON & BRAND IDENTITY

HOSHIZORA chưa có biểu tượng ứng dụng chính thức.

Trong milestone thiết kế thương hiệu, tạo ba phương án dựa trên ý tưởng:

**HOSHI ORBIT — THE CELESTIAL CORE**

## 13.1. Hướng thiết kế

Biểu tượng gồm:

- Ngôi sao bốn cánh.
- Vòng quỹ đạo thiên thể.
- Một điểm sáng cyan.
- Bố cục tối giản.
- Cosmic Violet, Aurora Cyan, Starlight White.
- Nền Deep Navy tùy phiên bản.

Giữ liên hệ hình ảnh với logo đang xuất hiện ở góc trái giao diện HOSHIZORA 0.1.0.

Không sử dụng logo của hãng phần cứng.

Không dùng nhân vật anime hoặc quá nhiều chi tiết trong Application Icon.

## 13.2. Các phương án

**Variant A — Minimal Orbit**

Flat/vector, dễ nhận diện ở kích thước nhỏ.

**Variant B — Cosmic Orbit**

Có gradient và chiều sâu vừa phải.

**Variant C — Dark Cosmic Badge**

Biểu tượng trên nền navy, phù hợp Windows Desktop/Taskbar.

Ba phương án phải cùng một hệ nhận diện, không phải ba logo không liên quan.

## 13.3. Asset Deliverables

Tạo:

- `Hoshizora_Icon_Master.svg`.
- PNG master độ phân giải cao.
- PNG 256/128/64/48/32/24/16.
- `Hoshizora.ico` multi-resolution thực sự.
- Full Brand Logo gồm glyph + HOSHIZORA + 星空.

Icon 16×16 và 24×24 phải có bản tinh giản quang học nếu cần.

Kiểm tra nền sáng/tối, Taskbar, Start Menu, File Explorer và DPI scaling.

## 13.4. Approval Gate

Tạo ba phương án thật để chủ dự án xem trước.

**Chủ dự án chọn icon chính thức trước khi chốt Release Branding.**

Có thể dùng icon tạm trong Development Build để kiểm thử, không tự tuyên bố đó là logo cuối cùng.

Sau khi được duyệt, tích hợp icon vào PE resources, application window, shortcut, Installer và Uninstaller.

Không chỉ thay ảnh hiển thị trong GUI.

---

# 14 — GALACTIC HORIZON & PERSONAL UNIVERSE

HOSHIZORA phải có ngôn ngữ thiết kế riêng:

- Japanese sci-fi.
- Milky Way.
- Deep-space atmosphere.
- Galactic Horizon.
- Anime-inspired celestial artwork.
- Premium Windows desktop UI.

Không chỉ đổi background thành màu tím.

## 14.1. Hai chế độ

**Focus Mode**

- Ưu tiên hiệu suất.
- Giao diện phẳng, rõ ràng.
- Không animation không cần thiết.
- Phù hợp khi chơi game hoặc tác vụ nặng.

**Immersive Mode**

- Wallpaper thiên hà.
- Artwork tùy chọn.
- Lớp nền có chiều sâu.
- Các panel dễ đọc.
- Hiệu ứng trang trí có giới hạn tài nguyên.

## 14.2. Personal Universe

Phải hỗ trợ:

- Import PNG/JPG phù hợp.
- Cover/Contain.
- Focal Position.
- Background Dim.
- Panel Opacity.
- Blur.
- Accent Color.
- Restore Defaults.
- Appearance Persistence.

Decode/cache ảnh hợp lý. Không decode lại ảnh trong mỗi WM_PAINT.

Không gửi lệnh RGB khi người dùng thay đổi Appearance.

## 14.3. Visual Acceptance

Không chỉ tạo screenshot concept.

Phải có screenshot thật từ executable đã build.

Thực hiện một màn Overview Immersive và Appearance có chất lượng cao trước khi áp dụng rộng khắp.

So sánh với ảnh concept gốc và HOSHIZORA 0.1.0.

Nghiệm thu:

- Artistic atmosphere.
- Layout hierarchy.
- Legibility.
- Typography.
- Component consistency.
- Usability.
- DPI/Resizing.
- Resource overhead.

**Không được dùng kết quả test GUI PASS để thay thế nghiệm thu thẩm mỹ.**

Chủ dự án có quyền yêu cầu chỉnh sửa trước khi chốt giao diện.

---

# 15 — PERFORMANCE-FIRST POLICY

Hiệu suất hệ thống là ưu tiên cốt lõi.

Không chạy những module không cần thiết.

## 15.1. Runtime Rules

- Không polling USB/HID liên tục khi không cần.
- Không khởi tạo adapter không tương thích.
- Không chạy Audio Engine khi hiệu ứng âm thanh tắt.
- Không chạy Matrix Engine khi không có Matrix.
- Không render animation khi GUI bị ẩn/minimize.
- Không gửi lệnh lighting lặp lại nếu output không thay đổi đáng kể.
- Không sử dụng GPU processing cho các hiệu ứng đơn giản nếu CPU đủ đáp ứng.
- Không thêm framework nặng khi chức năng có thể triển khai native.
- Không tạo nhiều background workers chỉ để kiểm tra các trạng thái tĩnh.

## 15.2. Benchmark bắt buộc

Đo trong các chế độ:

- GUI Idle.
- GUI Minimized.
- Service Idle.
- No Supported Device.
- One Supported Device.
- Multiple Devices.
- Native Effect.
- Host-generated Effect.
- Audio Reactive.
- Focus Mode.
- Immersive Mode.
- Device Reconnect.

Đo:

- CPU average/p95.
- Private Bytes.
- Working Set.
- Startup Latency.
- Paint average/p95.
- GDI/USER Objects.
- Hardware Command Rate.
- Audio Processing Overhead.

Đo baseline 0.1.0 và phiên bản mới trong điều kiện tương đương.

Không đặt số liệu giả.

Nếu feature mới tăng tài nguyên, phải báo cáo rõ mức tăng và lý do.

Không tự tuyên bố tối ưu thành công nếu chưa có benchmark.

Mục tiêu là overhead thấp và ổn định, không phải chạy đua đạt một con số RAM nhỏ bất chấp chức năng thực tế.

---

# 16 — HARDWARE SAFETY

Không tự thực hiện trên PC đang sử dụng:

- Firmware Flashing.
- Boot Memory Writes.
- Fan PWM Ownership Changes.
- Controller Reset.
- Pairing.
- Topology Changes.
- Service Replacement.
- Legacy Profile Deletion.
- Unknown SMBus/HID Writes.

Phải kiểm tra:

- Service Crash.
- IPC Timeout.
- Sensor Failure.
- USB Disconnect/Reconnect.
- Sleep/Resume.
- Driver Conflict.
- Windows Dynamic Lighting Ownership.
- Vendor Application Conflict.

Đặc biệt:

Không tuyên bố Fan PWM Fail-safe nếu phần cứng không có cơ chế bảo đảm.

Lighting Effect không được làm thay đổi Fan Speed.

Nếu backend không thể chứng minh khả năng khôi phục an toàn sau lỗi, phải báo giới hạn và xây quy trình kiểm chứng riêng.

---

# 17 — KẾ HOẠCH TRIỂN KHAI VÀ CÁC CỔNG NGHIỆM THU

Không triển khai tất cả mọi thứ rồi mới yêu cầu chủ dự án xem kết quả.

Thực hiện theo thứ tự.

## MILESTONE A — BASELINE & ARCHITECTURE AUDIT

Nhiệm vụ:

- Xác minh source mới nhất.
- Backup.
- Audit 16 effects.
- Audit backend.
- Kiểm kê legacy identifiers.
- Audit coupling UI/backend.
- Xây capability matrix.
- Đo performance baseline.
- Xác định blocker.

Bàn giao báo cáo, không thao tác phần cứng.

## MILESTONE B — APPLICATION FOUNDATION

Nhiệm vụ:

- Canonical HOSHIZORA Naming.
- Main GUI executable.
- Installer/Uninstaller.
- First-run.
- Service Detection.
- Offline/Live Control.
- Migration/Rollback.
- GUI Error Handling.

**Gate B:** Ứng dụng phải cài đặt và khởi chạy như phần mềm Windows bình thường.

Nếu không có Windows test environment, đánh dấu Installer Test là NOT RUN/BLOCKED; không giả lập đã cài thành công.

## MILESTONE C — UNIFIED EFFECT ARCHITECTURE

Nhiệm vụ:

- Effect Definition Layer.
- Capability Model.
- Capability Translator.
- Device Registry.
- Hardware Adapter Interface.
- Wrapper cho backend hiện tại.
- Native/Host Effect Selection.
- No-device State.
- Lighting Studio dựa trên capability.

**Gate C:** 16 hiệu ứng được kiểm kê đầy đủ, backend cũ không mất chức năng, các capability chính được chứng minh bằng test phù hợp.

Không bắt buộc viết thêm hàng chục driver trong milestone này.

## MILESTONE D — AUDIO REACTIVE FOUNDATION

Nhiệm vụ:

- WASAPI Loopback.
- RMS/Peak.
- Smoothing.
- Brightness Mapping.
- Rate Limiting.
- Mock Adapter.
- Audio Lifecycle.
- Performance Benchmark.

**Gate D:** Engine hoạt động trong mock/integration test.

Không tuyên bố laptop thật đã được hỗ trợ khi chưa kiểm chứng.

## MILESTONE E — BRAND IDENTITY & VISUAL RECOVERY

Nhiệm vụ:

- Ba icon variants.
- Icon asset pipeline.
- Galactic Horizon Overview.
- Personal Universe.
- Genuine Screenshots.
- Visual Comparison.

**Owner Approval Gate:** Chủ dự án chọn icon và duyệt hướng UI.

Không tự chốt branding cuối cùng trước điểm nghiệm thu này.

## MILESTONE F — RELEASE INTEGRATION

Sau khi các điều kiện trên đạt hoặc các giới hạn được chấp nhận rõ ràng:

- Tích hợp icon đã duyệt.
- Build Installer.
- Regression Tests.
- Performance Tests.
- Release Manifest.
- Documentation.
- Rollback.
- Final Package.

Không tuyên bố Production Ready nếu chưa kiểm chứng những thao tác phần cứng liên quan.

## FUTURE — ON-DEMAND DEVICE EXPANSION

Chỉ bổ sung khi có nhu cầu và phương pháp kiểm chứng:

- Nollie.
- Asiahorse.
- Laptop RGB.
- Laptop White Backlight.
- AniMe Matrix.
- Slash Lighting.
- Additional motherboard controllers.
- Windows LampArray devices.

Không triển khai hàng loạt driver trong một milestone chỉ để tăng danh sách hỗ trợ.

---

# 18 — TEST & VERIFICATION REQUIREMENTS

## Effect Engine

- Đủ 16 effects.
- Native vs Host Dispatch.
- RGB/Single-color capability translation.
- Unsupported effect handling.
- Effect parameter validation.
- Command deduplication.
- Command rate limiting.
- Effect switching.
- Profile migration.
- No unwanted writes.

## Device Architecture

- Colorful regression.
- Lexar regression.
- ASRock regression.
- Coolmoon regression.
- No-device.
- Single-brightness mock.
- RGB multi-zone mock.
- Matrix mock.
- Unsupported controller.
- Device reconnect.
- Duplicate ownership prevention.

## Application

- Direct GUI Launch.
- Fresh Install.
- First-run.
- Uninstall.
- Service Offline.
- Service Reconnect.
- Migration.
- Rollback.
- Profile Preservation.
- Missing Dependencies.
- Start Menu/Shortcut.
- No unnecessary Administrator privilege.

## Audio

- Audio present.
- Silence.
- Device change.
- Audio endpoint loss.
- RMS/Peak accuracy.
- Smoothing.
- Continuous/Discrete Brightness.
- Rate limiting.
- Capture disabled.
- Privacy requirements.
- CPU/RAM overhead.

## Visual & Brand

- ICO sizes.
- Icon transparency.
- Windows icon integration.
- Light/Dark Desktop.
- Overview.
- Appearance.
- Resize.
- DPI scaling.
- Keyboard navigation.
- Visual acceptance comparison.

## Performance

- CPU/RAM.
- Startup.
- GUI idle/minimized.
- Native/Host effects.
- Audio Reactive.
- Resource leaks.
- Repeated GUI Open/Close.
- Backend initialization overhead.

Mọi test phải ghi rõ:

**PASS / FAIL / NOT RUN / BLOCKED / UNVERIFIED**

Phân biệt mock, offline integration, actual Windows runtime và physical hardware verification.

---

# 19 — REQUIRED DELIVERABLES

Mỗi milestone phải cung cấp bằng chứng tương ứng, không tạo file placeholder chỉ để đủ danh sách.

Bản tích hợp cuối cùng cần có:

**Application**

- `Hoshizora.exe`
- `HoshizoraService.exe`
- `HoshizoraSession.exe`
- `HoshizoraSetup-x64.exe`
- Required runtime dependencies.

**Brand Assets**

- Icon Master SVG.
- Icon variants.
- Approved Multi-resolution ICO.
- PNG assets.
- Full Brand Logo.

**Engineering Reports**

- `HOSHIZORA_BASELINE_AUDIT.md`
- `HOSHIZORA_EFFECT_CAPABILITY_MATRIX.md`
- `HOSHIZORA_EFFECT_ENGINE_ARCHITECTURE.md`
- `HOSHIZORA_DEVICE_ARCHITECTURE.md`
- `HOSHIZORA_ADAPTER_REGRESSION.md`
- `HOSHIZORA_MIGRATION.md`
- `HOSHIZORA_INSTALLER_TEST.md`
- `HOSHIZORA_AUDIO_TEST.md`
- `HOSHIZORA_PERFORMANCE.md`
- `HOSHIZORA_VISUAL_REVIEW.md`
- `HOSHIZORA_KNOWN_LIMITATIONS.md`
- `HOSHIZORA_RELEASE_MANIFEST.json`

**Other Evidence**

- Source patch.
- Build logs.
- Test logs.
- Genuine screenshots.
- SHA-256 hashes.
- Install/Upgrade/Rollback instructions.

Không đóng gói source nghiên cứu, debug artifacts, raw vendor protocol captures hoặc nội dung kỹ thuật riêng tư vào Installer thông thường.

Không upload project, binary hoặc báo cáo nội bộ lên dịch vụ bên ngoài khi chưa được cho phép.

---

# 20 — FINAL ACCEPTANCE CRITERIA

HOSHIZORA chỉ được xem là đạt mục tiêu Application Foundation khi:

- [ ] Có ứng dụng Windows mở trực tiếp.
- [ ] Có Installer thực sự.
- [ ] Có Uninstaller.
- [ ] Có First-run.
- [ ] Có Service Detection.
- [ ] Có migration và rollback phù hợp.
- [ ] Không mất profile RGB cũ.
- [ ] Có Device Registry.
- [ ] Có Capability Model.
- [ ] Có Effect Engine tách biệt vendor.
- [ ] Có Capability Translator.
- [ ] Giữ đủ 16 effect definitions, không làm mất chức năng đang có.
- [ ] Backend Colorful/Lexar/ASRock/Coolmoon không bị hồi quy đã biết.
- [ ] Có No Supported Device state.
- [ ] Có Brightness-only device model.
- [ ] Có Audio Reactive foundation được kiểm thử.
- [ ] Không chạy adapter không cần thiết.
- [ ] Có benchmark thực.
- [ ] Có icon candidates thật.
- [ ] Có Visual Acceptance Gate.
- [ ] Có screenshot GUI thực tế.
- [ ] Có test logs và manifest.
- [ ] Không thực hiện thao tác phần cứng nguy hiểm ngoài phạm vi được cho phép.

Nếu còn điều kiện chưa đạt, ghi rõ PARTIAL hoặc BLOCKED.

Không dùng nhiều bài test PASS để che giấu các mục chưa triển khai.

Không gọi sản phẩm Production Ready nếu chưa có bằng chứng tương ứng.

---

# 21 — FINAL DIRECTIVE TO ASTRAL

Astral, hãy thực hiện nhiệm vụ trên codebase thực tế.

Không chỉ xuất một báo cáo chiến lược.

Không chỉ tạo một Developer Preview bằng CMD.

Không chỉ đổi tên executable mà bỏ qua migration.

Không chỉ dựng một giao diện tím tối giản rồi coi là đã đạt Galactic Horizon.

Không xóa 16 hiệu ứng hiện tại để xây một engine mới chưa được kiểm chứng.

Không tạo hàng chục driver chưa có phần cứng và protocol đáng tin cậy.

Không xây hệ thống licensing, cloud, DRM hoặc marketplace không cần thiết.

Không mặc định mọi PC hoặc laptop đều có RGB.

Không mặc định LED đơn sắc có thể chạy mọi hiệu ứng màu.

Không biến thông tin về nguồn nghiên cứu phương pháp điều khiển thành tên hiệu ứng trong Lighting Studio, nhưng vẫn giữ sự chính xác của danh tính thiết bị và thông tin dependency cần thiết.

**Các mục tiêu cuối cùng không thay đổi:**

HOSHIZORA phải là ứng dụng Windows native thực thụ, có hiệu suất cao, một thư viện hiệu ứng thống nhất, khả năng thích ứng với nhiều loại LED, giao diện Galactic Horizon độc đáo và hệ thống mở rộng gọn nhẹ.

Thực hiện từng milestone an toàn, cung cấp bằng chứng, dừng ở các điểm cần chủ dự án nghiệm thu và tiếp tục những công việc độc lập không gây rủi ro.

Không đưa ra tuyên bố thành công thiếu bằng chứng.

**HOSHIZORA — ONE UNIVERSE. EVERY LIGHT.**

END OF MASTER DEVELOPMENT DIRECTIVE.