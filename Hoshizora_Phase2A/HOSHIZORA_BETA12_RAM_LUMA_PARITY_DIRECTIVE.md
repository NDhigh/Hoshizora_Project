# HOSHIZORA BETA 12 — RAM LUMA-PARITY DIRECTIVE

**Gửi:** Astral · **Ngày:** 2026-11-24 · **Báo cáo:** tiếng Việt, giữ thuật ngữ kỹ thuật tiếng Anh (theo Master Directive).
**Trạng thái:** DIRECTIVE. Chưa có approval phần cứng nào. Mọi thử nghiệm vật lý đi qua `HOSHIZORA_BETA10_DIRECTIVE.md` §11 (Hardware Acceptance Contract), mỗi phiên một approval riêng.

---

## 0. PROMPT DÁN NHANH

```
Astral, đọc toàn bộ HOSHIZORA_BETA12_RAM_LUMA_PARITY_DIRECTIVE.md trước khi làm.

Vấn đề: Beta 11 enumerate được 2 RAM Lexar (DRAM0/DRAM1, raw/accepted 2/2) nhưng RAM không sáng
trong Production trial (red #FF0000, 20%, hold 15 s) → optical FAIL. LumaRGB (cùng DLL SDK RAM)
điều khiển được cùng 2 thanh. Khác biệt môi trường duy nhất owner nêu: Luma-era không có Strimer.

Việc của bạn:
1. Phase 0 (không chạm phần cứng): đối chiếu đường RAM scoped của Hoshizora với đường Luma đã chứng minh;
   đọc lại trace Beta 11; thêm instrumentation vào code do dự án sở hữu; viết proposal R1.
2. Phase 1: chuẩn bị (KHÔNG tự chạy) thang thử R1→R3 theo §5; owner duyệt và chạy từng bước.
3. Phase 2: chỉ sửa theo bảng quyết định §5.3, sau khi có bằng chứng.

Giả thuyết số 1: "park" (UnInit sau ~1,2 s) tháo toàn bộ đường ghi RAM; Luma chỉ chạy hiệu ứng động không park.

Cấm: patch vendor DLL; ghi SMBus/HID lạ; đổi fan/PWM; port service/profile-sync của Luma;
chạy phần cứng khi chưa có approval; coi "transport accepted" là optical PASS.
```

---

## 1. Mục tiêu và tiêu chí xong

**Mục tiêu:** xác định vì sao RAM Lexar được SDK enumerate nhưng không sáng khi chạy qua Production session scoped, rồi sửa bằng cách đưa **đường gọi SDK cho RAM** về parity với đường Luma đã chứng minh, **giữ nguyên** LightingSession / lease / ledger / OFF / Release.

**Xong khi:** (a) owner xác nhận bằng mắt cả hai thanh RAM sáng trong Production session thật; (b) OFF được quan sát (RAM tối sau OFF và sau khi worker thoát); (c) regression xanh; (d) báo cáo §7 đủ. Mapping từng DIMM↔slot vật lý **không** nằm trong phạm vi (xem Beta 10 Directive §3.6, vẫn UNVERIFIED).

---

## 2. Ranh giới bằng chứng

| Nguồn | Xác nhận được | Giới hạn |
|---|---|---|
| `BETA11_RAM_STRIMER_BRIGHTNESS_2026-11-21.md` | SYSTEM service và Production worker đều thấy RAM 2/2; trial RAM: 1 transport submission accepted; optical **FAIL** | Token/elevation của worker không được ghi trong trace; OFF không được chứng nhận; báo cáo tự đề xuất bước tiếp theo là "instrument & compare `ApplyStaticDevice` với RAM renderer thường" |
| `LumaRgb.zip` | 17 file **chỉ binary** (không source). Bridge `iGameSpaceCalc.dll` SHA-256 `f4405edd2e812f3a7c26378cc252bc44ca291fc0df148764d1bb9a06f2ef72ad` **trùng** bridge trong Beta 10 | Không có source Luma trong gói |
| `THIRD_PARTY_NOTICES.zip` | Thực chất là toàn bộ workspace **Beta 10** (669 file), không phải Beta 11 | **Mọi số dòng dưới đây là Beta 10; phải kiểm lại trên source Beta 11** |
| `report/luma-comparison-20261107/` | Log Luma: 47 dòng "Vendor SDK connected": 46 dòng `1 GPU, 2 RAM`, 1 dòng `1 GPU, 0 RAM` (2026-11-02 19:04:16). Profile snapshot: RAM effect=14 (Music C), brightness 100 | Không có ghi nhận optical có công cụ; "Luma chạy tốt" là owner-reported |
| Chưa thấy | Source Beta 11; `%LOCALAPPDATA%\Hoshizora Beta 11\sdk-diagnostics\latest.log`; source Luma gốc (`E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU`, được Beta 10 report trích là `Luma src/...`) | Astral phải tự đọc các nguồn này ở Phase 0 |

Evidence level theo Beta 10 Directive §11.5. Đọc tĩnh DLL (Phụ lục B) chỉ là **lead**, không phải runtime proof.

---

## 3. Kết quả scan

### 3.1 Luma đã chứng minh gì / chưa
- **Đã (owner-reported + log):** chạy LocalSystem service, SDK nhận 2 RAM, profile RAM **động** (effect 14) sáng.
- **Chưa chứng minh:** màu **tĩnh** trên RAM; việc RAM **giữ màu sau khi writer bị dừng**; OFF có bền; Luma còn chạy được hôm nay khi có Strimer.

### 3.2 Parity DLL/ABI
Bridge trùng hash giữa Luma và Beta 10. `iGameDRAM.dll` Luma `d6bb7076bcc8f4e8cdbb57ad66dfa5ce40290d6bf79d878756376f0db1c4a783` cũng là DLL dùng trong diagnostics Beta 10 (`LEXAR_LUMA_DIFFERENTIAL.md`). `LedRgbService.exe` (`fd4e2075…06bd40`) tham chiếu đúng tập export mà `BindDevice`/`InitializeCore` của Hoshizora bind (so khớp chuỗi tĩnh). → Khác biệt nằm ở **mẫu gọi và ngữ cảnh chạy**, không phải ở DLL. **Cần xác nhận Beta 11 nạp đúng tập hash này** (dòng `SDK_LIBRARY` trong trace).

### 3.3 So sánh đường chạy

| Khía cạnh | Luma (đã chứng minh) | Hoshizora scoped static (FAIL) |
|---|---|---|
| Tiến trình | Service LocalSystem tự chạy SDK | Production worker con (token chưa được ghi) |
| Phạm vi init | GPU + RAM (`Initialize()` → `InitializeCore`, `service.cpp:95`) | RAM-only: `InitializeLightingTargets(root, mask=2)` (`vendor_backend.cpp:329`, `runtime_server.h:42`) |
| Loại output | Động (effect 14), `fps(20)`, writer chạy liên tục, **không park** | Tĩnh: 1 lần `publish` + `fps(1)` + `parkAt=now+1200` (`vendor_backend.cpp:409–423`) |
| Park | Không xảy ra với profile động | `Tick()` (`:501`) gọi `uninit()` sau ~1,2–1,7 s (worker loop timeout 500 ms, `runtime_server.h:68–70`) |
| OFF | — | Sau park, frame OFF kích hoạt `resumed=selected.parked` (`:413`) → `Enumerate` lại (UnInit→Init) → ghi đen → park lại |
| Mapping điểm | LED i → x=i·99/(len−1), y=1 | Mọi `points` = {0,1}; cả hàng y=1 cùng màu → tương đương về output |
| Strimer | Không có | Có (USB HID, VID 0CF2/PID A200 — không dùng SMBus) |

### 3.4 Phát hiện về park (static-read, cần runtime xác nhận)
- Comment `vendor_backend.cpp:252` nói "UnInit() is a no-op in this SDK build". Đọc tĩnh `iGameDRAM.dll`: export `iGameDRAM_UnInit` → `DRAMDeviceManager::UnInit` **lặp qua từng DIMM gọi `RGBDevice::UnInit`** (đặt cờ stop, `join` luồng writer), hủy đối tượng device và `Release` các đối tượng COM của HAL. **Không phải no-op.** Comment có thể chỉ đúng cho module effect (EasyCalc/SpaceCalc).
- Comment `vendor_backend.cpp:436` "Static/off output is latched in the controllers" — **không tìm thấy bằng chứng** trong `report/` hay source cho RAM (grep "latch" ra rỗng). Chưa chứng minh cho Lexar/ENE.
- Writer: `setFPS` luôn cho chu kỳ 20 ms (clamp bug, `:183`), nên `fps(1)` không làm chậm. `DRAM_ENEDevice::writeData` ghi **vô điều kiện** mỗi vòng qua `IAacLedDevice` (không thấy dedupe) → giả thuyết "chỉ ghi khi đổi" yếu. `iGameDRAM.dll` gọi `CoInitialize`(STA)+`CoCreateInstance`; worker và service Luma đều MTA → không phải khác biệt.
- Chuỗi vendor in ra có thể xuất hiện trong trace: ` SpaceCalc connected successfully` / ` SpaceCalc connection failed ` (và bản EasyCalc).

### 3.5 Strimer
Strimer là USB HID, không chung bus với RAM (SMBus qua CTIIO) → khó là nguyên nhân trực tiếp. Framework lease đã chạy được: session `456229863186` (red 20%, hold 15 s, OFF, Release; attempts 2, accepted 2, errors 0, deadlineMet, releaseAcknowledged, workerExited; `LianLi_Strimer_Physical_Trial_2026-11-16.json`); Channel 1 owner-reported sáng cả 6 port. Vẫn có kiểm soát để loại trừ (R4/R5).

---

## 4. Giả thuyết xếp hạng

| # | Giả thuyết | Ủng hộ | Phép thử phân biệt |
|---|---|---|---|
| H1 | Park/teardown cắt output (LED không giữ màu sau UnInit, hoặc chỉ sáng ≤1,7 s) | §3.3, §3.4; Luma chỉ chứng minh đường động không park | **R1**: giữ writer sống suốt hold |
| H2 | Frame không tới writer (bridge chưa gắn, read=0, đọc đen) | Chưa có bằng chứng; `LumaPublishFrame` bỏ qua im lặng nếu width/height≠100 (`frame_bridge.cpp:12`) — `BridgeFrame` mặc định 100×100 nên khó | Phase 0: grep trace + counter bridge (miễn phí) |
| H3 | Writer đọc frame nhưng HAL/SMBus phía dưới không hiển thị (HRESULT lỗi, mode, tranh chấp) | Không loại được bằng đọc tĩnh | R1+R2 cho counters; **R4** control |
| H4 | Ngữ cảnh worker khác Luma (token, session, cwd) | Elevation chưa được ghi; enumerate 2/2 cho thấy đủ quyền để init | S1 ghi identity |
| H5 | Init RAM-only khác init GPU+RAM của Luma | Beta 10 đã ghi: chưa có bằng chứng | **R3** (chỉ khi R1/R2 fail) |
| H6 | Môi trường: Strimer/L-Connect/ASRock/OS thay đổi | Giả thuyết của owner; Strimer là USB | R4, R5 |
| H7 | Quan sát: 20% đỏ quá mờ / flash ngắn bị bỏ lỡ | 51/255 là mờ; hold thực sự chỉ ~1,2 s nếu H1 | R1 dùng độ sáng cao hơn + quan sát có hướng dẫn |
| H8 | Orientation/mapping `colors[x][y]` | Đọc tĩnh thấy khớp (`effect_engine.h:59`: `colors[i][group]`, RAM=row 1) | counter lấy mẫu pixel trong bridge |

---

## 5. Kế hoạch

### 5.1 Phase 0 — không phần cứng, không khởi tạo SDK
**P0-a. Đối chiếu source.** Đọc source Beta 11 và (nếu truy cập được) source Luma gốc; diff từng dòng: `Initialize/Apply/Tick/ApplyStaticDevice`, thứ tự gọi `Init→Count→Info→FPS→Set_SpaceCalc`, có park hay không, Luma từng áp RAM tĩnh chưa. Xác nhận số dòng Phụ lục A còn đúng.
**P0-b. Đọc `latest.log` Beta 11** (xin owner nếu không có): hash các DLL SDK đã nạp; có/không `SpaceCalc connected successfully|connection failed`; số chu kỳ init RAM và thời điểm (kỳ vọng: 1 lúc mở session, 1 lúc OFF "resume"); khoảng cách từ Frame submit tới `uninit`; có `writerReads`/`frameEnergy` không.
**P0-c. Thay đổi code (chỉ phần dự án sở hữu):**
- **S1** ghi vào trace lúc mở worker: user/SID, elevation, integrity, session id, cwd, SHA-256 các DLL SDK đã nạp, trạng thái CTIIO (Running/StartMode) trước và sau.
- **S2** bridge tap trong `frame_bridge.cpp` (export mới, ví dụ `LumaFrameStats`; host phải chịu được bridge cũ thiếu export): publishCount, rejectedPublishCount, readCount, tick đọc đầu/cuối, mẫu pixel `[0][0] [0][1] [1][0] [1][1] [99][1]` tại lần đọc. Giữ đường `Get_RGBList` rẻ (atomic). Đổi hash bridge → cập nhật manifest/`BUILD_SOURCE_REVISION.json`.
- **S3** sampler 250 ms trong lease: `writerReads`, `frameEnergy` RAM, số thread và handle của worker, kèm mốc submit/park/resume → dòng `SDK_SAMPLE` (có giới hạn).
- **S4** chính sách **keep-alive theo lease** cho RAM scoped (opt-in, chỉ dùng cho phiên chẩn đoán): không đặt `parkAt`, `Tick()` không park; OFF = publish đen, **chờ `readCount` tăng ≥3 (timeout có hạn)** rồi mới teardown; không re-enumerate chỉ để OFF. Mặc định GPU giữ nguyên.
- **S5** nguồn frame động xác định (breathing, hàng y=1) cho R2, chỉ bật bằng cờ phiên chẩn đoán, không lộ ra UI.
- **S6** test: mở rộng `tests/frame_bridge_tests.cpp`, mock cho keep-alive/OFF-ordering; chạy lại 19 nhóm regression + mock 21 checks; ghi hash binary mới.
**P0-d.** Viết proposal R1 (Phụ lục C) và báo cáo differential.

### 5.2 Phase 1 — thang thử vật lý (owner duyệt và chạy; Astral không tự chạy)
Mỗi bước là một proposal Section 11.1–11.2 riêng, một approval dùng một lần.

| Bước | Nội dung | PASS | Ý nghĩa |
|---|---|---|---|
| **R1** | RAM-only (mask 2), 2 DIMM, **writer sống, không park**, static red, **độ sáng ≥60% (đề xuất 100%)**, hold 15 s, OFF (đen + chờ ≥3 reads), Release. Có S1–S3 | Owner thấy cả hai thanh sáng suốt hold; sau OFF tối | PASS ⇒ H1 xác nhận. Sau đó chạy lại ở 20% để nghiệm thu |
| **R2** | Như R1 nhưng frame **động** breathing ≥20 Hz, 15 s (cần duyệt rõ là dynamic test) | Sáng | R1 FAIL & R2 PASS ⇒ cần frame thay đổi |
| **R3** | `Initialize()` GPU+RAM (như Luma), chỉ lái RAM. **Side effect:** module GPU cũng được init/UnInit → khai báo | Sáng | PASS ⇒ H5 |
| **R4** | **Owner-only, tùy chọn:** chạy LumaRGB gốc (có Strimer) — thử màu tĩnh RAM rồi động. Rủi ro đã ghi trong Beta 10: startup service cũ tự áp profile, có thể chạm cấu hình fan ngoài phạm vi → owner tự quyết, Astral không chạy/tự động hóa | — | Luma tĩnh tối ⇒ xác nhận H1 trên chính Luma. Luma cũng fail hôm nay ⇒ môi trường đổi (H6), không phải regression Hoshizora |
| **R5** | Chỉ nếu R4 pass mà R1–R3 fail: lặp R1 khi Strimer ngắt/L-Connect đóng | — | Kiểm chứng giả thuyết Strimer |

**Dừng ngay (mọi bước):** SDK init lỗi/timeout; CTIIO không Running ở preflight (không cho SDK rơi vào nhánh STOP/delete/recreate — `LEXAR_CTI_FALLBACK_REVIEW.md`); `readCount`=0 quá 2 s sau submit; bất kỳ LED/quạt khác thay đổi bất thường; worker treo; phát hiện thao tác HID/SMBus ngoài danh sách. Preflight ghi: mutex `Global\{E9F75671-12C0-40FB-A7B3-EA13DEF73B02}` rảnh, `LedRamGpuService`/`iGameCenterService` Stopped, tiến trình RGB khác đang chạy (liệt kê, không tự kill).

### 5.3 Phase 2 — quyết định sửa

| Kết quả | Hành động |
|---|---|
| R1 PASS | Chính sách writer-lifetime theo lease cho RAM tĩnh (không park trước OFF/Release); sửa OFF; cập nhật comment `:252/:436` theo bằng chứng; nghiệm thu lại 20%/15 s |
| R1 FAIL, `readCount`=0 | H2: điều tra module identity của bridge, dòng "connection failed", thứ tự nạp |
| R1 FAIL, reads>0, R2 PASS | Cần frame đổi: báo owner, thiết kế riêng (cần proposal) |
| R1–R2 FAIL, R3 PASS | Dùng init GPU+RAM cho phiên RAM, ghi side effect |
| R1–R3 FAIL, R4 PASS | Khác biệt đặc thù Hoshizora (process/token/threading): báo owner kèm bằng chứng; kiến trúc (chạy writer trong service) cần owner duyệt |
| R1–R3 FAIL, R4 FAIL | Môi trường/phần cứng đổi so với thời Luma; không phải regression |

---

## 6. Ràng buộc cứng
- Không ghi HID/SMBus lạ, không firmware/boot, không fan/PWM, không đổi driver/service/ACL CTIIO, không patch hay đổi tên vendor DLL (bridge là DLL của dự án nên được sửa).
- Giữ lease/ledger/OFF/Release, IPC/disk schema v9, pipe v3 (nếu thêm trường phải nâng version có kiểm thử).
- **Làm rõ quy tắc cũ:** "Không chuyển cơ chế đồng bộ/service Luma sang Hoshizora" (`README_REPORT.vi.md`) vẫn giữ. Directive này chỉ yêu cầu parity ở **mức mẫu gọi SDK cho RAM** (vòng đời writer, nhịp frame), không port service/profile.
- Không nâng "transport accepted" thành optical PASS; không sửa raw log; không dùng lại approval đã tiêu thụ.
- **Giấy phép:** `vendor/License.txt` cấm reverse engineering/disassembling ngoài phạm vi luật cho phép. Phụ lục B là lead chẩn đoán của chủ dự án, không phân phối. Astral **không mở rộng RE**; kiểm chứng bằng đo ở code dự án sở hữu.

## 7. Deliverables
`report/BETA12_RAM_LUMA_PARITY_REPORT.vi.md` (differential, kết quả P0-a/b, H1–H8 cập nhật), `report/RAM_R1_PROPOSAL.vi.md`, trace có S1–S3, cập nhật `KNOWN_LIMITATIONS.md`, `BUILD_SOURCE_REVISION.json`, `CURRENT_BINARY_REGRESSION.json`, manifest hash. Nhãn kết quả theo §11.5; nêu rõ mục nào là static-read, mục nào runtime.

---

## Phụ lục A — Anchor Beta 10 (kiểm lại trên Beta 11)
`vendor_backend.cpp`: Load 245 · UnInit comment 252 · BindDevice 258 · Enumerate 264 (`d.fps(20)` 301) · InitializeLightingTargets 329 · InitializeCore 336 (mutex 339, cwd 351) · ApplyStaticDevice 409 (resumed 413, park 423) · latch comment 436 · Tick 501 · StopLightingWriters 515 · Diagnostics 545 · Shutdown 570.
`runtime_server.h`: Apartment MTA 26 · InitializeLightingTargets 42 · loop/Tick 68–70 · Release 81 · Stop 83 · OwnershipPreflight mỗi Frame 89 · SubmitVendorTarget 99.
`vendor_lighting_adapter.h` 37–42: `SubmitVendorControllers` lặp mọi controller. `frame_bridge.cpp` 10–17; `effect_engine.h` 19, 59; `service.cpp` 89–95, 155.

## Phụ lục B — Ghi chú đọc tĩnh (lead, không phân phối)
`iGameDRAM_UnInit` → `DRAMDeviceManager::UnInit` → `RGBDevice::UnInit` mỗi DIMM (stop flag + thread join) + release COM. `RGBDevice::setFPS` luôn cho 20 ms. `DRAM_ENEDevice::writeData` ghi mỗi vòng qua `IAacLedDevice`. Writer calcMode 3 đọc `iGameSpaceCalc_Get_RGBList`; `Get_PacketNumber` được resolve nhưng không gọi. Chưa xác minh runtime.

## Phụ lục C — Proposal R1 (điền sẵn theo §11.1)
Target: Lexar SDK RAM group (DRAM0, DRAM1; mapping slot UNVERIFIED). Adapter: VendorLightingAdapter. Operations: frame static đỏ vào row 1 + `Set_SpaceCalc` mỗi DIMM, writer giữ sống, OFF đen; không GPU/PCB/Strimer/audio/animation. Expected: cả hai thanh đỏ 15 s rồi tối. Duration: 15 s + ≤3 s OFF/Release, tối đa 60 s. Stop: OFF tự động có hạn, Release, worker thoát; đóng GUI = Release không OFF (giới hạn đã biết). Restoration: trạng thái gốc không đọc được; baseline = OFF; hiệu ứng trước đó không khôi phục. Side effects: SDK init mở CTI (nhánh STOP/delete/recreate nếu open đầu thất bại — giảm thiểu bằng preflight); ~50 ghi/s mỗi DIMM trong 15 s, thấp hơn chế độ động liên tục của Luma; RAM có thể hiện lại hiệu ứng mặc định sau teardown. Abort: §5.2.
