# HOSHIZORA — BETA 10 MASTER ENGINEERING DIRECTIVE

## HARDWARE QUALIFICATION, PRODUCTION LIFECYCLE CLOSURE & MULTI-DEVICE FUNCTIONAL VALIDATION

**Project:** HOSHIZORA RGB Control Center (星空)  
**Target Version:** 0.2.0-beta.10  
**Baseline:** HOSHIZORA 0.2.0-beta.9  
**Development Agent:** Astral  
**Primary Authority:** HOSHIZORA Master Development Directive  
**Secondary Authority:** Beta 9 Independent Technical Audit  
**Development Environment:** Main Windows 11 Host — Native Development & Testing  
**Technology:** C++17 / Win32 / GDI+ / Windows Service / Named Pipe IPC / Vendor SDK / HID  
**Development Philosophy:** Production Reliability, Multi-Device Compatibility, Performance-First, Evidence-Based Verification

**ONE UNIVERSE. EVERY LIGHT.**

---

# 0. EXECUTIVE DIRECTIVE

Astral,

Hãy tiếp tục phát triển HOSHIZORA từ source code thực tế của Beta 9 và triển khai phiên bản Beta 10.

Đây là chỉ thị thực hiện kỹ thuật, bao gồm sửa mã nguồn, hoàn thiện runtime, build, kiểm thử phần mềm, kiểm chứng phần cứng trong phạm vi được phê duyệt, đo hiệu năng và bàn giao artifact.

Không chỉ lập kế hoạch.

Không viết lại Master Directive.

Không khởi động lại dự án.

Không xây thêm framework hoặc abstraction mới nếu code hiện tại đã có thể đáp ứng.

## 0.1. Bối cảnh

Từ Beta 1 đến Beta 9, HOSHIZORA đã phát triển những nền tảng sau:

- Native Windows GUI.
- Windows Installer và Uninstaller.
- Windows Service và IPC.
- Unified Effect Engine.
- Capability Translator.
- Device Registry.
- Lighting Dispatcher.
- Lighting State Ledger.
- Production Lighting Session.
- Isolated Hardware Worker.
- Vendor SDK/HID Adapter Bridges.
- Mock and Runtime Regression Tests.
- Performance Measurement Infrastructure.
- Binary/Evidence Verification Pipeline.

Các thành phần này đã có nhiều bài kiểm thử riêng lẻ.

Tuy nhiên, HOSHIZORA vẫn chưa đạt được trạng thái Multi-Device Lighting Runtime hoàn chỉnh.

**Beta 10 phải ưu tiên kiểm chứng hoạt động thực tế của những thành phần đã xây, thay vì tiếp tục mở rộng quy mô kiến trúc.**

## 0.2. Những kết quả đã có

Theo Beta 9 Independent Audit:

**Software Scope**

- Automatic 15-second deadline đạt trong mock runtime.
- OFF Submission Deviation đạt khoảng +15 ms.
- Release ACK được báo hoàn tất trong mock.
- Worker cleanup và late-response handling có regression evidence.
- Production Dispatcher/Ledger đã có implementation.
- Installer đã sửa lỗi tái nhập sự kiện có thể gây stack overflow.
- 16 effect identities và bốn legacy backend tiếp tục được bảo toàn.

**Hardware Scope**

- Colorful GPU từng có optical confirmation ở Beta 8.
- Coolmoon V10 từng có static optical confirmation ở Beta 6–7.
- ASRock PCB có bằng chứng quan sát lịch sử nhưng chưa được nghiệm thu trên Beta 9.
- Lexar RAM vẫn chưa bind được vì raw SDK enumeration trả về 0 RGB controller.
- Beta 9 không thực hiện hardware acceptance mới.

## 0.3. Nhiệm vụ cốt lõi

Beta 10 phải trả lời được bằng bằng chứng:

1. Runtime deadline mới có hoạt động đúng với Colorful GPU thật không?
2. OFF và Release có hoàn thành đúng session hay không?
3. SDK Lexar không nhận RAM vì nguyên nhân gì?
4. ASRock có thể điều khiển đúng PCB LED qua production runtime không?
5. Coolmoon có thể vận hành qua production session thay vì chỉ Static Pilot không?
6. Dispatcher và Ledger có thể quản lý nhiều target chính xác không?
7. HOSHIZORA đã đủ điều kiện triển khai hiệu ứng động trên những thiết bị nào?
8. Có thể tiếp tục mở rộng sang PC/laptop khác mà không sửa lại lõi hay không?

## 0.4. Success Criteria

Một Beta 10 thành công không nhất thiết phải có Optical PASS trên mọi thiết bị.

Nhưng phải có:

- Tiến bộ thực sự về hardware qualification.
- Kết quả runtime gắn với đúng executable cuối.
- Lỗi chưa giải quyết được xác định rõ hơn so với Beta 9.
- Không phát sinh regression nghiêm trọng.
- Có sự phân biệt minh bạch giữa Software Verified và Hardware Verified.
- Có cơ sở kỹ thuật cụ thể để quyết định milestone tiếp theo.

---

# 1. SOURCE BASELINE & DEVELOPMENT ENVIRONMENT

## 1.1. Workspace

Workspace tham chiếu:

`E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\Hoshizora`

Thư mục Beta 10:

`Hoshizora\Beta\beta_version_10`

Trước khi thực hiện:

1. Xác minh source revision của Beta 9.
2. Kiểm tra trạng thái working tree.
3. Phân biệt source chính thức và source chưa commit.
4. Xác minh build toolchain.
5. Xác minh dependency versions.
6. Kiểm tra binary/source association.
7. Tạo baseline có thể khôi phục.
8. Bảo toàn Beta 1–9.
9. Không ghi đè Release chính thức.
10. Ghi source fingerprint của từng bản build.

Không sử dụng số version trong filename làm bằng chứng duy nhất cho source revision.

## 1.2. Main Windows Host

Project Owner xác nhận sử dụng Windows host chính để phát triển và kiểm thử.

Không yêu cầu Windows VM.

Có thể thực hiện:

- Source modification.
- Build.
- Native GUI testing.
- Mock tests.
- SDK diagnostics trong phạm vi được phép.
- Read-only device discovery.
- Windows runtime inspection.
- Performance measurement.
- Artifact generation.

Đối với thao tác phần cứng có tác động vật lý, áp dụng Hardware Acceptance Contract tại Section 11.

Không xem quyền phát triển trên host là quyền tự động thực hiện mọi hardware mutation.

## 1.3. Service and Profile Preservation

Không tự:

- Thay thế production Windows Service.
- Đổi Service Startup Type.
- Xóa legacy profiles.
- Chuyển Fan PWM ownership.
- Thay đổi Fan Curve.
- Flash firmware.
- Ghi boot memory.
- Reset controller.
- Thay đổi physical topology.

Nếu một bước kiểm thử cần thay đổi những thành phần này, phải tách thành yêu cầu phê duyệt riêng.

---

# 2. P0 — GPU REAL HARDWARE DEADLINE VALIDATION

Đây là nhiệm vụ ưu tiên cao nhất.

## 2.1. Beta 9 Software Baseline

Beta 9 đã báo đạt:

- Deadline: 15.000 ms.
- OFF Submission Deviation: +15 ms.
- Declared tolerance: 250 ms.
- Release ACK latency: khoảng 94 ms.

Những số liệu này thuộc mock transport.

Không được gọi chúng là GPU hardware timing results.

## 2.2. Verify Production Implementation

Rà soát trực tiếp đường xử lý:

`Lighting Studio`

→ `LightingSession`

→ `Dispatcher`

→ `Runtime IPC`

→ `Vendor Worker`

→ `Colorful SDK`

→ `GPU RGB Controller`

Phải xác định:

- Deadline được tạo ở đâu.
- Session bắt đầu tính thời gian từ thời điểm nào.
- Worker nào chịu trách nhiệm phát OFF.
- Lệnh OFF có dùng cùng session không.
- Điều gì xảy ra khi GUI không phản hồi.
- Điều gì xảy ra khi IPC timeout.
- Điều gì xảy ra khi SDK call bị kẹt.
- Điều gì xảy ra khi Release ACK đến muộn.
- Điều gì xảy ra khi user đóng GUI trước deadline.

Không để GUI hoặc Computer Use chịu trách nhiệm bấm OFF đúng lúc.

## 2.3. Required Timing Events

Sử dụng monotonic timestamps cho từng sự kiện:

- `REQUEST_RECEIVED`
- `SESSION_ACCEPTED`
- `ADAPTER_DISPATCH_STARTED`
- `LIGHTING_COMMAND_SUBMITTED`
- `TRANSPORT_COMPLETED`
- `DEADLINE_ARMED`
- `DEADLINE_REACHED`
- `OFF_DISPATCH_STARTED`
- `OFF_COMMAND_SUBMITTED`
- `OFF_TRANSPORT_COMPLETED`
- `RELEASE_REQUESTED`
- `RELEASE_ACKNOWLEDGED`
- `RESOURCES_RELEASED`
- `WORKER_EXITED`

Không cần tạo tất cả thành event classes mới nếu log hiện tại đã đủ cấu trúc.

Mỗi event phải có:

- Session ID.
- Correlation ID.
- Device ID.
- Ownership Epoch.
- Monotonic timestamp.
- Result/error code nếu phù hợp.

## 2.4. Timing Acceptance

Trong một session có deadline 15 giây:

**Software Scheduling Acceptance**

- Deadline được tính theo contract đã định nghĩa.
- OFF submission deviation được đo từ runtime timestamps.
- Kiểm thử phân biệt SDK delay với queue delay.
- Không kéo dài deadline do thao tác GUI hoặc agent chậm.
- Sai số nghiệm thu được xác lập trước bài test.

**Hardware Acceptance**

- Chủ máy xác nhận đúng GPU là target.
- LED thể hiện trạng thái được yêu cầu.
- Phiên kết thúc theo hành vi đã được chấp thuận.
- Không có thiết bị ngoài target bị thay đổi trong phạm vi quan sát.
- Kết quả optical timing được báo theo độ chính xác thật sự của phương pháp quan sát.

Không sử dụng dấu thời gian SDK ACK để giả định thời điểm LED vật lý đổi màu.

Không tuyên bố độ chính xác quang học ±250 ms nếu chỉ quan sát bằng mắt thường.

## 2.5. SDK Timeout and Hang

Rà soát những synchronous vendor SDK calls.

Nếu SDK không hỗ trợ cancellation:

- Không cố hủy trực tiếp một thread đang ở trong SDK.
- Duy trì IPC timeout hữu hạn.
- Cách ly adapter error khỏi GUI.
- Không tự retry một command không có tính idempotent đã xác định.
- Không để GUI block vô thời hạn.
- Báo `HARDWARE_STATE_UNKNOWN` nếu không thể xác định trạng thái thiết bị.

Process termination không được coi là bằng chứng GPU đã OFF.

## 2.6. GPU Hardware Acceptance

Khi phần mềm đã vượt qua các bài kiểm thử offline cần thiết:

Chuẩn bị một Hardware Acceptance Proposal cho Project Owner.

Nêu rõ:

- Exact GPU.
- SDK/backend.
- Target lighting capability.
- Requested static output.
- Thời hạn session.
- Expected OFF behavior.
- Stop/Release semantics.
- Restoration limitation.
- Error conditions.
- Known side effects.

Chỉ thực hiện physical test sau khi có sự chấp thuận cụ thể.

Một phê duyệt có thể bao gồm một nhóm lượt thử cùng phạm vi đã xác định; không cần xin phép lặp lại từng lần bấm nút thuộc cùng nhóm.

## 2.7. Gate GPU

GPU Runtime Qualification chỉ PASS trong phạm vi nghiệm thu khi:

- Automatic deadline hoạt động trên final binary.
- Không cần manual OFF để bảo đảm lịch điều phối.
- Transport timing có dữ liệu đầy đủ.
- Optical result được chủ máy xác nhận.
- Stop/Release được phân loại đúng.
- Không còn orphan worker.
- Không có command sau session termination.
- Không phát hiện thiết bị ngoài target bị thay đổi trong phạm vi thử.
- Không có lỗi nghiêm trọng chưa giải thích liên quan session lifecycle.

Nếu LED đổi màu thành công nhưng Release thất bại, phải ghi PARTIAL.

---

# 3. P0 — LEXAR ARES RGB ROOT-CAUSE INVESTIGATION

Lexar là vấn đề cần ưu tiên song song với GPU.

## 3.1. Current Failure

Beta 8 và Beta 9 chưa chứng minh được controller binding.

Lỗi quan sát:

`Raw SDK RGB Controller Count = 0`

Không được diễn giải điều này thành:

`RAM does not support RGB control`.

Hai thông tin đó không tương đương.

## 3.2. Runtime Diagnostic Investigation

Beta 9 đã bổ sung phân tích tĩnh và các nhánh lỗi SDK.

Beta 10 phải chuyển sang kiểm tra runtime được phép, không chỉ tiếp tục đọc source.

Cần xác định:

1. DLL nào thực sự được load.
2. DLL architecture.
3. DLL version.
4. Dependency resolution.
5. Calling convention.
6. SDK initialization result.
7. COM initialization/registration requirements nếu có.
8. Controller enumeration result.
9. Vendor driver/service dependencies.
10. Ownership conflicts.
11. GPU/RAM SDK shared context.
12. Error codes.
13. Device filtering.
14. Controller binding.
15. Cleanup behavior.

Không thực hiện driver replacement hoặc Service mutation ngoài phạm vi đã được phép.

## 3.3. Distinguish Failure Stages

Phải xuất diagnostic pipeline:

`Dependency Available`

→ `Library Loaded`

→ `SDK Initialized`

→ `Controller Enumerated`

→ `Controller Classified`

→ `Physical Target Mapped`

→ `Capability Available`

→ `Adapter Ready`

Mỗi bước phải có PASS/FAIL/UNKNOWN riêng.

Không gộp tất cả lỗi thành `RAM Offline`.

## 3.4. Compare Known SDK Behavior

Nếu có bằng chứng trước đây phần mềm hãng nhận diện được RAM, hãy đối chiếu:

- SDK initialization sequence.
- SDK version.
- Required processes/services.
- Controller enumeration API.
- Permission context.
- Dependency resolution.
- Potential global SDK state.
- Device filter behavior.

Không mặc định phần mềm hãng hiện tại vẫn hoạt động giống bản đã quan sát trước đây.

Không chạy đồng thời nhiều ứng dụng điều khiển cùng controller chỉ để so sánh nếu chưa xác định ownership.

Ưu tiên quan sát, log và tài liệu SDK hợp lệ trước những thử nghiệm có tác động thiết bị.

## 3.5. GPU/RAM Shared SDK

Phân tích liệu GPU và RAM:

- Dùng chung SDK context hay không.
- Dùng chung controller enumeration hay không.
- Có phụ thuộc initialization order không.
- Có global state không.
- Có xung đột worker lifetime không.
- Có thread-affinity requirements không.
- Có hỗ trợ independent target operations không.

Không chia thành hai worker chỉ vì muốn tách kiến trúc.

Không giữ shared worker khi có bằng chứng nó gây lỗi ownership hoặc chặn nhiều thiết bị.

Quyết định phải dựa trên implementation và đặc tính SDK thực tế.

## 3.6. DIMM Mapping

Phải phân biệt:

- Physical Memory Module.
- SMBIOS Slot.
- RGB Controller.
- SDK Logical Device.
- Actual LED Target.

Không dùng hai SMBIOS DIMM records để tự tạo hai RGB controller ảo.

Nếu SDK chỉ cung cấp một logical target cho cả hai thanh RAM, phải phản ánh đúng capability.

## 3.7. Alternative Integration Evaluation

Nếu SDK hiện tại không nhận controller:

Có thể đánh giá những phương pháp tích hợp khác có cơ sở kỹ thuật và tương thích phần cứng, nhưng không tự động thay thế backend bằng một đường giao tiếp chưa xác minh.

Yêu cầu:

- Dựa trên tài liệu hoặc implementation có căn cứ.
- Kiểm tra compatibility.
- Kiểm tra ownership.
- Kiểm tra khả năng khôi phục.
- Không brute-force SMBus/I²C.
- Không gửi unknown commands.
- Không sửa firmware.

Không viết một RAM controller driver mới nếu chưa chứng minh các giải pháp hiện tại không đáp ứng và có đủ dữ liệu kỹ thuật.

## 3.8. Lexar Acceptance

Phân biệt hai gate:

**Diagnostic Closure**

Đạt khi phạm vi lỗi đã được xác định có bằng chứng, với các giả thuyết đã được kiểm tra hoặc loại trừ.

**Real Controller Binding**

Chỉ đạt khi tìm thấy controller thật và xác minh đúng target/capability.

Nếu chưa bind được, báo:

`BINDING UNRESOLVED`

kèm nguyên nhân hoặc blocker cụ thể.

Không đánh đồng diagnostic progress với hardware PASS.

---

# 4. P0 — ASROCK PCB HARDWARE QUALIFICATION

## 4.1. Objective

Xác minh LED PCB của ASRock Z890M Riptide WiFi qua Beta 10 production runtime.

Không sử dụng kết quả quan sát cũ của Beta 6 để đánh dấu phiên bản mới đã Verified.

## 4.2. Required Inspection

Kiểm tra:

- HID physical identity.
- Firmware/controller information được phép đọc.
- Validated command path.
- Native zone configuration.
- PCB target mapping.
- Ownership.
- Capability.
- Session lifecycle.
- Restore/fallback.

Không dùng zone index làm bằng chứng duy nhất cho physical LED location.

## 4.3. Target Isolation

Phải phân biệt rõ:

- Onboard PCB lighting.
- Motherboard ARGB headers.
- External ARGB hub devices.

Một request dành cho PCB không được tự điều khiển các nhóm ARGB khác ngoài scope được phép.

## 4.4. Acceptance

Sau khi xác định đúng target và lệnh hợp lệ:

- Trình Hardware Acceptance Proposal.
- Chờ phạm vi được chấp thuận.
- Kiểm chứng đúng final Beta 10 binary.
- Thu transport evidence.
- Thu owner optical observation.
- Kiểm tra Stop/OFF/Release.
- Phân loại Restoration.

Không quét nhiều zone bằng unknown hardware writes để tìm đèn.

---

# 5. P0 — COOLMOON V10 PRODUCTION QUALIFICATION

## 5.1. Objective

Coolmoon V10 phải tiến từ kết quả static pilot lịch sử sang production runtime được nghiệm thu.

## 5.2. Production Session

Xác minh:

- Device Registry identity.
- Controller capability.
- LightingSession creation.
- Dispatcher routing.
- Ledger transitions.
- Stop.
- OFF.
- Restore/fallback.
- Release ownership.
- Worker cleanup.
- GUI state reporting.

Không dùng pilot-only test path làm bằng chứng production runtime.

## 5.3. Fan/PWM Separation

Đây là ranh giới kỹ thuật bắt buộc.

Rà soát cả:

- Initialization.
- Lighting mode selection.
- Effect application.
- Shutdown.
- Error recovery.

Không chỉ dựa vào tên function.

Lighting Runtime không được thay đổi:

- PWM duty.
- Fan Curve.
- Fan ownership.
- Controller boot memory.
- Firmware.
- Port ordering.
- LED count.
- Device topology.

Nếu một operation không thể tách biệt đáng tin cậy với Fan Control, không sử dụng nó để nghiệm thu Lighting.

## 5.4. Restoration

Phân biệt:

- Exact Restore.
- Equivalent Restore.
- Known Profile Restore.
- Explicit Fallback.
- Restore Unavailable.

Nếu không có readback hoặc profile phù hợp, không tự gọi OFF là Restore.

## 5.5. Acceptance

Coolmoon Production Qualification chỉ đạt trong phạm vi đã thử khi:

- Final binary sử dụng production runtime.
- Đúng physical controller.
- Có optical result nếu được thử vật lý.
- Stop/Release không để lại worker.
- Không phát sinh Fan Control operation trong phạm vi đã quan sát.
- Restoration được phân loại trung thực.

---

# 6. P0 — PRODUCTION SESSION TERMINATION & STATE CORRECTNESS

## 6.1. Unified Session Lifecycle

Giữ thống nhất:

`Created`

→ `Binding`

→ `Ready`

→ `Active`

→ `Stopping`

→ `Stop Completed / Stop Failed`

→ `Restoring / Restore Unavailable`

→ `Releasing`

→ `Released / Release Unknown`

Không nhất thiết phải dùng đúng các tên enum này nếu source hiện tại đã có mô hình tương đương.

Quan trọng là các chuyển trạng thái phải có ngữ nghĩa nhất quán.

## 6.2. Stop, OFF, Restore and Release

Bốn thao tác phải được tách rõ.

**Stop**

Ngừng effect scheduling.

**OFF**

Yêu cầu tắt Lighting output.

**Restore**

Áp dụng phương án khôi phục hợp lệ.

**Release**

Giải phóng ownership và tài nguyên.

Không mặc định Release tự OFF.

Không mặc định Stop tự Restore.

Không mặc định process exit có nghĩa hardware trở về trạng thái trước đó.

## 6.3. Session Lease

Rà soát giới hạn lease hiện tại.

Phân biệt:

- Lighting session lifetime.
- Ownership lease.
- Effect duration.
- Worker lifetime.
- Command timeout.

Không để lease timeout gây hiểu nhầm rằng hardware đã OFF.

Không xóa ownership state khi vẫn có outstanding command không xác định trạng thái mà không ghi nhận giới hạn.

## 6.4. Stale Responses

Kiểm thử:

- Response đến sau session close.
- Response đến sau adapter reconnect.
- Response của ownership epoch cũ.
- Duplicate ACK.
- Missing ACK.
- Out-of-order IPC response.
- Worker crash trước Release.

Không cho stale response đánh dấu một session mới thành Completed.

## 6.5. Cancellation and Resource Recovery

Phải bảo đảm:

- Không tiếp tục sinh frame sau Stop.
- Không có queue không giới hạn.
- Không có retry loop vô hạn.
- Không giữ orphan worker.
- Không để GUI chờ SDK vô thời hạn.
- Không áp dụng command vào thiết bị đã mất ownership.

Đối với SDK không hỗ trợ cancellation, cần có hành vi timeout/reporting rõ ràng, không tuyên bố có thể hủy an toàn mọi hardware call.

---

# 7. P1 — MULTI-DEVICE LIGHTING RUNTIME

## 7.1. Keep Vendor-neutral Architecture

Giữ pipeline:

`Lighting Studio`

→ `Effect Engine`

→ `Capability Translator`

→ `Device Registry`

→ `Lighting Dispatcher`

→ `State Ledger / Ownership`

→ `Hardware Adapter`

→ `Physical Device`

Không hardcode GUI chỉ cho bốn thiết bị hiện tại.

Không nhúng vendor SDK logic trực tiếp trong Effect Engine.

## 7.2. Multi-target Routing

Mỗi target phải có:

- Identity.
- Capability.
- Ownership.
- Session.
- Rate Limit.
- Adapter.
- Last Result.
- Error State.

Một lỗi của GPU adapter không được khiến Coolmoon, ASRock hoặc RAM adapter mất trạng thái không liên quan.

## 7.3. Target Isolation

Khi chọn GPU, không tự áp dụng command đến RAM.

Khi chọn RAM, không tự thay đổi GPU nếu scope không hỗ trợ điều khiển độc lập.

Khi chọn PCB, không tự thay đổi external ARGB headers.

Khi chọn Coolmoon, không tự thay đổi Fan PWM.

Nếu SDK không thể tách target, UI phải báo rõ limitation và không cho người dùng tin rằng đang điều khiển độc lập.

## 7.4. Multi-target Error Handling

Phải hỗ trợ:

- Partial Success.
- Unsupported Target.
- Ownership Conflict.
- Adapter Offline.
- Transport Failure.
- Unknown Hardware State.

Không rollback mọi thiết bị một cách mù quáng khi chỉ một target thất bại.

Không phát lại lệnh không chắc chắn có idempotent semantics.

## 7.5. Synchronization

Phân biệt:

- Same Effect.
- Common Logical Timeline.
- Hardware Synchronized.

Không tự gọi multi-target command dispatch là optical synchronization.

---

# 8. P1 — 16-EFFECT ENGINE & DYNAMIC READINESS

## 8.1. Preserve the 16 Effects

Giữ nguyên:

1. Lighting
2. Flicker
3. Breath
4. Tune
5. Lightning
6. Music A
7. Music B
8. Music C
9. Music D
10. Rainbow
11. Color Cycle
12. Starry
13. Status
14. Immerse
15. New Start
16. Pulse

Không đổi effect IDs hoặc profile semantics.

## 8.2. Capability-aware Execution

Phân biệt:

- Full Support.
- Adapted Support.
- Unsupported.
- Not Verified.

Và execution method:

- Host-generated.
- Firmware-native.
- Adapted.

Không mặc định mọi RGB device hỗ trợ dynamic frame streaming.

## 8.3. Dynamic Lighting Readiness Gate

Một adapter chỉ đủ điều kiện đề xuất nghiệm thu dynamic Lighting khi:

- Static Lighting đã hoạt động trong phạm vi phù hợp.
- Target isolation được xác nhận.
- Stop/Release ổn định.
- Ownership rõ ràng.
- Có rate limit hợp lệ.
- Không có lỗi session timing nghiêm trọng chưa xử lý.
- Có phương án kết thúc và khôi phục được công bố.
- Không có khả năng tác động PWM ngoài scope.

Nếu chưa đạt, tiếp tục hoàn thiện software mapping, không gửi dynamic hardware commands.

## 8.4. No Audio Rewrite

Không mở rộng WASAPI Audio Reactive trong Beta 10 nếu điều đó làm đình trệ hardware qualification.

Có thể tiếp tục regression Music A/B/C/D bằng synthetic audio input.

Milestone D sẽ tái sử dụng Unified Lighting Runtime, không tạo một đường vendor control thứ hai.

---

# 9. P1 — SDK PORTABILITY & PC/LAPTOP COMPATIBILITY

## 9.1. Remove Development-machine Assumptions

Không mặc định vendor SDK tồn tại tại:

`C:\Program Files\LumaRgb\vendor`

Đây là đường dẫn từng được ghi nhận trong môi trường phát triển, không phải vị trí portable cho mọi hệ thống.

## 9.2. SDK Discovery

Cần hỗ trợ:

- Configured SDK location.
- Installed vendor components khi phù hợp.
- Known compatible dependency layouts.
- Architecture validation.
- Version compatibility.
- Missing dependency reporting.

Không tự download DLL không rõ nguồn.

Không phân phối thư viện hãng khi chưa xác định quyền phân phối.

## 9.3. Error Classification

Phân biệt:

- SDK Missing.
- SDK Incompatible.
- SDK Initialization Failed.
- Controller Enumeration Empty.
- Controller Unsupported.
- Ownership Conflict.
- Adapter Ready.
- Hardware Unverified.

Không gộp tất cả thành `Device Offline`.

## 9.4. Future Hardware Support

Giữ khả năng mở rộng:

- Desktop GPU lighting.
- RGB RAM.
- Motherboard RGB.
- ARGB controllers.
- RGB keyboards.
- Laptop keyboards.
- Laptop lightbars/logos.
- Brightness-only devices.
- Multi-zone devices.
- Standard lighting APIs.

Bốn backend hiện tại là baseline, không phải giới hạn sản phẩm.

Không xây một plugin marketplace hoặc dynamic plugin loader lớn trong Beta 10.

## 9.5. Compatibility Diagnostics

Cho phép xuất báo cáo:

- Device Type.
- Safe Device Identity.
- Adapter Version.
- Capability Source.
- SDK Status.
- Runtime Error.
- Verification Level.

Không tự upload thông tin người dùng.

Không đưa serial number hoặc dữ liệu định danh không cần thiết vào public report.

---

# 10. P1 — WINDOWS APPLICATION & INSTALLER

## 10.1. Preserve Beta 9 Fix

Beta 9 đã sửa lỗi reentrant `WM_COMMAND` trong quá trình gỡ cài đặt.

Phải giữ regression tests cho lỗi này.

Không cho Installer/Uninstaller tạo nested transaction từ các thao tác UI lặp lại.

## 10.2. Final Shipping Acceptance

Kiểm thử đúng Beta 10 executable cuối:

- Fresh Install.
- Upgrade.
- Replace.
- Separate Install.
- Repair.
- Recover.
- Uninstall.
- Reinstall.
- Shortcut Cleanup.
- Registry Cleanup.
- User Settings Preservation.

Không lấy test của Beta 9 binary làm bằng chứng nghiệm thu Beta 10.

## 10.3. Historical Issues

Tiếp tục theo dõi:

- Installation root disappearance.
- Registry visibility discrepancy.

Không tự tuyên bố root cause fixed chỉ vì không tái hiện được trong một lần thử.

Nếu chưa xác định nguyên nhân, công bố:

`ROOT CAUSE UNDETERMINED`

và ghi rõ recovery behavior hiện có.

## 10.4. Computer Use Policy

Nếu Computer Use bị chặn bởi:

`product policy blocks this app`

Không cố vượt chính sách.

Không yêu cầu tắt Windows Defender.

Có thể sử dụng manual GUI acceptance bởi Project Owner, kết hợp hậu kiểm file/registry/shortcut/log được phép.

Không đánh dấu GUI PASS khi chỉ có fixture test.

---

# 11. HARDWARE ACCEPTANCE CONTRACT

Đây là quy định bắt buộc cho các bài kiểm thử vật lý mới.

## 11.1. Per-device Authorization

Trước một nhóm bài thử, Astral phải cung cấp:

- Exact Target.
- Device Identity.
- Adapter.
- Lighting Operations.
- Expected Result.
- Test Duration.
- Stop Behavior.
- Restoration/Fallback.
- Potential Side Effects.
- Abort Conditions.

Project Owner có thể phê duyệt một nhóm bài test cụ thể cùng phạm vi.

Không phải xin phép từng thao tác lặp lại nằm trong phạm vi đã phê duyệt.

Không tự mở rộng phạm vi được phép.

## 11.2. Preflight

Trước hardware test:

1. Xác định đúng device.
2. Kiểm tra controller ownership.
3. Xác định SDK/backend readiness.
4. Xác định active profile nếu khả thi.
5. Xác định restoration capability.
6. Đảm bảo không thay đổi Fan Control.
7. Ghi source/binary SHA-256.
8. Khởi động evidence recorder và performance sampler.
9. Kiểm tra logging.
10. Xác định điều kiện dừng test.

## 11.3. Test Execution

Chỉ thực hiện Lighting operation đã được xác minh và chấp thuận.

Không thử unknown HID/SMBus writes.

Không sử dụng firmware flashing, controller reset hoặc PWM mutation.

Không biến một static test thành high-frequency dynamic test ngoài phạm vi đã duyệt.

## 11.4. Postflight

Ghi nhận:

- Actual transport result.
- Owner observation.
- Timing.
- Stop outcome.
- Release outcome.
- Restoration result.
- Worker cleanup.
- Device state confidence.
- Relevant errors.

Không báo toàn bộ PASS nếu một trong các điều kiện nghiệm thu bắt buộc thất bại.

## 11.5. Evidence Levels

Phân biệt:

- SOURCE IMPLEMENTED.
- BUILD VERIFIED.
- ADAPTER BOUND.
- COMMAND GENERATED.
- COMMAND SUBMITTED.
- TRANSPORT ACCEPTED.
- DEVICE ACKNOWLEDGED.
- OWNER OPTICAL CONFIRMED.
- RESTORATION VERIFIED.
- RELEASE VERIFIED.
- HARDWARE UNVERIFIED.
- BLOCKED.
- NOT RUN.
- FAIL.

Không tự nâng mức từ transport success lên optical verification.

---

# 12. P1 — PERFORMANCE & STABILITY

## 12.1. Measurement Scope

Đo riêng:

**GUI**

- Visible Idle.
- Minimized.
- Lighting Studio.
- Device Switching.
- Error States.

**Runtime**

- Mock Session.
- Vendor SDK Loaded.
- Real Adapter Bound.
- Adapter Idle.
- Session Start.
- Deadline.
- Stop.
- Release.
- Worker Cleanup.

**Hardware**

Chỉ thực hiện các workload được phê duyệt.

## 12.2. Required Metrics

- CPU Average/P95.
- Private Bytes.
- Working Set.
- Thread Count.
- Handle Count.
- GDI/USER Objects.
- IPC Latency.
- Vendor SDK Call Duration.
- Queue Wait.
- Deadline Deviation.
- OFF Submission Latency.
- Release Latency.
- Worker Exit Time.
- Transport Errors.
- Resource Recovery.

Không trộn CPU % của một logical core với CPU % toàn hệ thống.

## 12.3. Sampler Requirements

Sampler phải:

- Chạy trước workload.
- Thu baseline.
- Có monotonic timestamps.
- Thu mẫu trong workload.
- Thu hậu kiểm sau Stop/Release.
- Lưu raw data.
- Ghi sample count.
- Báo sampling overhead.

Nếu không có mẫu hợp lệ, ghi INCONCLUSIVE hoặc FAIL cho phép đo liên quan.

Không thay bằng số 0.

## 12.4. Soak and Regression

Chạy các bài phù hợp:

- GUI idle.
- Repeated mock sessions.
- Adapter bind/unbind.
- Worker process lifecycle.
- Session timeout.
- IPC reconnect.
- Multi-target software routing.

Không chạy hardware stress test ngoài phạm vi được phép.

Không gọi một lần chạy ngắn là long-term stability verified.

## 12.5. Resource Recovery

Sau khi session đóng:

- Không orphan worker.
- Không unbounded queue.
- Không infinite retry.
- Không stale IPC callbacks.
- Không resource leak nghiêm trọng.
- Không giữ vendor SDK handle ngoài lifecycle cần thiết.

---

# 13. P2 — GUI/UX RELIABILITY

Beta 10 chưa phải Galactic Horizon redesign.

Chỉ sửa những vấn đề phục vụ hardware runtime và usability.

## 13.1. Session Status

GUI phải phân biệt:

- Ready.
- Binding.
- Active.
- Deadline Armed.
- Stop Pending.
- OFF Pending.
- Release Pending.
- Released.
- Unknown.
- Error.

Không hiển thị `Completed` khi Release chưa hoàn thành theo contract.

## 13.2. Lexar Diagnostic Status

Hiển thị riêng:

- SDK Missing.
- SDK Initialization Failed.
- Controller Enumeration Empty.
- Controller Mapping Unverified.
- Adapter Ready.

Không chỉ hiển thị một thông báo `RAM not detected` chung chung.

## 13.3. Target Selection

Không cho người dùng hiểu nhầm GPU/RAM/PCB/Coolmoon là cùng một controller.

Hiển thị target và capability rõ ràng.

## 13.4. Lifecycle Controls

Tách:

- Start.
- Stop.
- OFF.
- Restore.
- Release.

Nếu một operation không khả dụng, hiển thị trạng thái và lý do phù hợp.

## 13.5. Visual Regression

Kiểm tra:

- Text readability.
- DPI scaling.
- Clipped footer.
- Truncated labels.
- Small-window layout.
- Focus states.

Không redesign toàn bộ UI.

Official Icon và Final Galactic Horizon vẫn thuộc Owner Approval.

---

# 14. REGRESSION PROTECTION

Bảo toàn bốn legacy backends:

- Colorful iGame.
- Lexar ARES.
- ASRock HID.
- Coolmoon V10.

Bảo toàn:

- 16 Effect IDs.
- Effect Semantics.
- Existing Profiles.
- Physical Port.
- Port Order.
- LED Count.
- RGB Flow.
- Device Topology.
- Native Effect Mapping.
- Legacy IPC Compatibility.
- Fan/PWM Boundaries.

Không tái triển khai PC Merge hoặc virtual fan mapping đã bị loại bỏ.

Không đổi expected output chỉ để làm test PASS.

Không xóa failed logs cũ.

---

# 15. BETA 10 ACCEPTANCE GATES

## Gate 10A — GPU Hardware Timing

PASS khi:

- Automatic deadline hoạt động qua production GPU SDK trong phạm vi thử.
- OFF submission timing đạt tolerance đã công bố.
- Không phụ thuộc manual OFF.
- Có owner optical observation.
- Stop/Release đúng contract.
- Không có orphan worker.
- Không có unintended target mutation trong phạm vi quan sát.

## Gate 10B — Lexar Diagnostics

Diagnostic Closure PASS khi:

- SDK initialization trace đủ rõ.
- Enumeration failure được xác định đến bước cụ thể.
- Có kết luận hoặc blocker kỹ thuật có bằng chứng.

Controller Binding PASS chỉ khi RGB controller thực được nhận diện và ánh xạ đúng.

Hai kết quả phải được báo riêng.

## Gate 10C — ASRock PCB

PASS trong phạm vi phần cứng khi:

- Correct PCB target.
- Approved Lighting operation.
- Final binary evidence.
- Optical observation.
- Stop/Release.
- Restoration classification.

## Gate 10D — Coolmoon Production

PASS trong phạm vi thử khi:

- Production session được sử dụng.
- Dispatcher/Ledger hoạt động.
- Lighting/Fan separation được bảo toàn.
- Có optical result nếu thực hiện phiên thử.
- Stop/Release được kiểm chứng.
- Restoration/fallback được ghi chính xác.

## Gate 10E — Production Lifecycle

PASS trong phạm vi software/runtime khi:

- Deadline handling đúng.
- State transitions nhất quán.
- Late responses không làm sai session.
- Error handling có giới hạn.
- Worker cleanup được xác minh.
- GUI không bị block vô thời hạn.
- Không có unbounded queue/retry.

## Gate 10F — Multi-Device Targeting

PASS khi:

- Vendor-neutral runtime được giữ.
- Target selection đúng.
- Capability Translation đúng.
- Không tự điều khiển thiết bị ngoài scope.
- Adapter lỗi được cách ly.
- No-device behavior hoạt động.

Hardware synchronization cần nghiệm thu riêng.

## Gate 10G — Unified Effects

PASS trong phạm vi phần mềm khi:

- 16 effects được bảo toàn.
- Native/Host/Adapted/Unsupported mapping chính xác.
- Unsupported commands bị từ chối.
- Rate limiting hợp lệ.
- Effect Stop không tiếp tục tạo command.

Dynamic hardware support phải có evidence riêng.

## Gate 10H — Windows Foundation

PASS khi:

- Final Installer GUI được nghiệm thu trong phạm vi đã thực hiện.
- Uninstaller hoạt động.
- Repair/Recover phù hợp.
- Settings được bảo toàn.
- Registry/Shortcut cleanup đúng.
- Không có lỗi nghiêm trọng chưa xử lý trong các bài kiểm thử.

## Gate 10I — Performance and Stability

PASS trong phạm vi đo khi:

- Có benchmark hợp lệ.
- Có hardware samples nếu thực hiện hardware test.
- Deadline/Release latency được đo.
- Không có resource leak nghiêm trọng chưa giải thích.
- Worker cleanup hoạt động.
- So sánh Beta 9/Beta 10 minh bạch.

## Gate 10J — Artifact Integrity

PASS khi:

- Final binaries có thật.
- Source revision rõ.
- SHA-256 khớp.
- Installer payload khớp.
- Source patch đầy đủ.
- Test-to-binary association chính xác.
- Screenshot metadata hợp lệ.
- Evidence index khớp.
- Failure logs được bảo toàn.
- Report và Windows ZIP dùng cùng manifest.

---

# 16. EXECUTION ORDER

## Phase 1 — Beta 9 Baseline Verification

- Xác minh source revision.
- Xác minh executable.
- Kiểm tra open issues.
- Xác định GPU/Lexar runtime call paths.
- Tạo baseline.

## Phase 2 — GPU Hardware Readiness

- Rà soát deadline implementation.
- Rà soát Release contract.
- Chạy software tests.
- Xác minh final worker behavior.
- Chuẩn bị Hardware Acceptance Proposal.

## Phase 3 — Lexar Runtime Diagnostics

- SDK dependencies.
- Initialization.
- COM/ABI requirements.
- Raw enumeration.
- Ownership.
- Controller mapping.
- Binding result.

## Phase 4 — ASRock/Coolmoon Production Closure

- Device identity.
- Capability.
- Dispatcher.
- State Ledger.
- Stop/Release.
- Restoration classification.

## Phase 5 — Hardware Acceptance

- Trình nhóm bài test cho Project Owner.
- Nhận phê duyệt phù hợp.
- Thực hiện đúng phạm vi.
- Thu thập timing và optical evidence.
- Kiểm tra Release/Recovery.

Nếu chưa có phê duyệt, tiếp tục các công việc độc lập, không tự thực hiện hardware writes.

## Phase 6 — Multi-Device Integration

- Target isolation.
- SDK portability.
- Capability Translation.
- Multi-target software routing.
- Error isolation.

## Phase 7 — Windows Foundation

- Installer.
- Uninstaller.
- Recovery.
- GUI state.
- Settings persistence.

## Phase 8 — Performance & Regression

- Benchmark.
- Session timing.
- Resource recovery.
- Four-backend regression.
- 16-effect regression.

## Phase 9 — Final Packaging

- Freeze source revision.
- Build final Beta 10.
- Re-run applicable regression on final binaries.
- Verify binary hashes.
- Export patch.
- Create evidence index.
- Package Windows ZIP.
- Package report ZIP.

Không bỏ qua lỗi nghiêm trọng chỉ để hoàn thành version.

Không tăng số lượng test không cần thiết để tạo cảm giác tiến độ.

---

# 17. REQUIRED DELIVERABLES

Output directory:

`Hoshizora\Beta\beta_version_10`

## 17.1. Windows Package

`HOSHIZORA-Beta10-windows-x64.zip`

Bao gồm những artifact có thật và cần thiết:

- `Hoshizora.exe`
- `HoshizoraService.exe`
- `HoshizoraSession.exe`
- `HoshizoraSetup-x64.exe`
- `Uninstall.exe`
- Required dependencies.
- Release manifest.
- Source revision metadata.
- SHA-256 hashes.

Không đưa SDK/DLL bên thứ ba vào Installer nếu không có quyền phân phối phù hợp.

Không tự kích hoạt legacy Service khi cài đặt.

## 17.2. Audit Package

`HOSHIZORA-Beta10-report.zip`

Các báo cáo cần có nội dung và bằng chứng:

- `README_REPORT.vi.md`
- `BETA10_EXECUTIVE_SUMMARY.md`
- `BETA9_ISSUE_CLOSURE_MATRIX.md`
- `BETA10_ACCEPTANCE_MATRIX.md`
- `GPU_HARDWARE_DEADLINE_VALIDATION.md`
- `GPU_RELEASE_LIFECYCLE.md`
- `LEXAR_RUNTIME_SDK_DIAGNOSTICS.md`
- `LEXAR_CONTROLLER_BINDING.md`
- `ASROCK_PCB_HARDWARE_VALIDATION.md`
- `COOLMOON_PRODUCTION_VALIDATION.md`
- `PRODUCTION_SESSION_LIFECYCLE.md`
- `LIGHTING_RESTORATION_REPORT.md`
- `MULTI_DEVICE_TARGETING.md`
- `EFFECT_CAPABILITY_MATRIX.md`
- `SDK_PORTABILITY_REPORT.md`
- `DEVICE_OWNERSHIP_REPORT.md`
- `INSTALLER_RUNTIME_REPORT.md`
- `PERFORMANCE_COMPARISON.md`
- `RESOURCE_RECOVERY.md`
- `LEGACY_REGRESSION.md`
- `KNOWN_LIMITATIONS.md`
- `SOURCE.patch`
- `BUILD_SOURCE_REVISION.json`
- `RELEASE_MANIFEST.json`
- `EVIDENCE_INDEX.json`
- `SCREENSHOT_INDEX.json`

Chỉ tạo tài liệu có nội dung thực tế.

Nếu một hạng mục chưa được thực hiện, ghi rõ trong Acceptance Matrix; không tạo báo cáo giả hoặc placeholder.

## 17.3. Hardware Evidence Requirements

Cho từng hardware test:

- Exact device.
- Adapter.
- Firmware information nếu có.
- Authorization scope.
- Source revision.
- Binary SHA-256.
- Requested operation.
- Timing contract.
- Transport result.
- Optical observation.
- Stop result.
- Release result.
- Restoration result.
- Cleanup status.
- Known limitations.

## 17.4. Timing Evidence

Đối với GPU:

- Session Start.
- Lighting Submit.
- Transport Completion.
- Deadline Armed.
- Deadline Reached.
- OFF Submission.
- OFF Transport Completion.
- Release Request.
- Release ACK.
- Worker Exit.

Xuất raw timestamps và derived durations.

Không chỉ ghi `PASS 15 seconds`.

## 17.5. Lexar Evidence

Đối với RAM:

- SDK dependency status.
- SDK initialization.
- Raw controller count.
- Error codes.
- Execution context.
- Controller classification.
- Target mapping.
- Binding status.
- Remaining hypotheses.

Không tự công bố Unsupported nếu chưa có cơ sở phù hợp.

## 17.6. Test-to-Binary Association

Mỗi test quan trọng phải trỏ đến đúng binary đã chạy.

Nếu rebuild sau test:

- Không dùng test cũ để chứng minh final binary PASS.
- Re-run những bài kiểm thử liên quan.
- Ghi source revision và SHA-256 mới.

Không gọi artifact internally verified là independently verified.

---

# 18. FINAL REPORT REQUIRED FROM ASTRAL

Khi hoàn thành Beta 10, trả lời bằng tiếng Việt.

## A. Executive Summary

Những tiến bộ thực tế so với Beta 9.

## B. GPU Hardware Qualification

Automatic deadline.

Actual SDK timing.

Optical result.

Stop/Release.

Worker cleanup.

## C. Lexar Root-Cause Investigation

SDK initialization.

Raw enumeration.

Controller binding.

Root cause hoặc blocker.

## D. ASRock PCB

Physical target.

Hardware result.

Stop/Restore/Release.

## E. Coolmoon V10

Production runtime.

Lighting/Fan separation.

Hardware result.

Restoration.

## F. Production Lifecycle

Dispatcher.

Ledger.

Session state.

IPC.

Deadline.

Error recovery.

## G. Multi-Device Architecture

Target isolation.

SDK portability.

Capability model.

PC/laptop compatibility.

## H. Unified Effects

16 effects.

Native/Host/Adapted/Unsupported.

Dynamic readiness.

## I. Windows Application

Installer.

Uninstaller.

GUI.

Settings.

Known issues.

## J. Performance

CPU/RAM.

Latency.

Deadline deviation.

Worker lifetime.

Resource recovery.

## K. Acceptance Matrix

Gate 10A–10J.

PASS/PARTIAL/FAIL/BLOCKED/NOT RUN.

Evidence cho từng kết luận.

## L. Remaining Risks

Rủi ro còn mở.

Tác động.

Mức ưu tiên.

## M. Next Milestone Recommendation

Đánh giá:

- Milestone C đã hoàn thành đến mức nào?
- GPU đã đủ tin cậy để chạy Lighting hằng ngày chưa?
- Lexar có còn blocker SDK không?
- ASRock/Coolmoon đã đạt production qualification chưa?
- Có đủ điều kiện mở rộng dynamic effects không?
- Có nên bắt đầu Milestone D Audio Reactive không?
- Những điều kiện nào cần trước Release Candidate?

Không tự tuyên bố Production Ready.

---

# 19. NON-NEGOTIABLE ENGINEERING PRINCIPLES

**1. Hardware Results Matter**

Không thay hardware validation bằng thêm mock tests.

**2. Verify the Fix on Real Runtime**

Sửa được mock deadline chưa có nghĩa đã sửa hardware timing.

**3. Root Cause Over Guesswork**

Không phỏng đoán nguyên nhân SDK thất bại rồi sửa UI hoặc Registry không liên quan.

**4. Precise Session Semantics**

OFF, Stop, Restore và Release là các hành vi khác nhau.

**5. Multi-Device by Design**

Không khóa kiến trúc vào phần cứng hiện có.

**6. Hardware Safety by Capability**

Lighting không được tự thay đổi Fan PWM hoặc firmware.

**7. Performance-First**

Không tạo overhead nền không cần thiết.

**8. Preserve Working Backends**

Không làm hỏng bốn backend cũ và 16 effects.

**9. Honest Verification**

Transport PASS không phải Optical PASS.

**10. Release-Oriented Progress**

Mỗi phiên bản phải giảm khoảng cách giữa implementation và khả năng sử dụng thật.

---

# FINAL DIRECTIVE TO ASTRAL

Astral,

Beta 9 đã giải quyết được một phần vấn đề điều phối phiên Lighting ở tầng phần mềm.

Beta 10 phải chứng minh những sửa đổi đó hoạt động đúng trong môi trường phần cứng thực tế, với bằng chứng phù hợp.

Tôi không cần thêm một phiên bản chỉ có số lượng mock tests cao hơn.

Tôi cần:

1. Colorful GPU có phiên điều khiển được quản lý đúng thời hạn.
2. OFF, Stop và Release có kết quả rõ ràng.
3. Lexar enumeration được điều tra bằng trace runtime thật.
4. ASRock PCB được kiểm chứng đúng vùng.
5. Coolmoon vận hành qua production Lighting Session.
6. Multi-device targeting không điều khiển nhầm thiết bị.
7. Không có tác động ngoài ý muốn tới Fan PWM hoặc firmware.
8. CPU/RAM và latency được đo minh bạch.
9. Installer và GUI tiếp tục ổn định.
10. Binary, source và evidence có thể được kiểm toán độc lập.

Không yêu cầu mọi thiết bị phải đạt Hardware PASS bằng mọi giá.

Nhưng phải thực hiện công việc kỹ thuật thực sự, xác định blocker có bằng chứng và không lấy simulation thay thế kết quả vật lý.

**HOSHIZORA Beta 10 must validate the production lighting system, not merely its simulation.**

**ONE UNIVERSE. EVERY LIGHT.**