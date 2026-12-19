# Implementation Plan: Automotive Display System with Integrated FOTA Updates

## Overview

Nâng cấp dự án `HMI-Automotive` hiện tại (Qt/QML + ESP32 qua UART trên Laptop, 2 màn hình Cluster + IVI) thành hệ thống hiển thị ô tô nhúng chạy **chỉ màn hình Cluster** bằng **Qt 6.8.2** trên **Raspberry Pi 3 (Debian 13 Trixie `aarch64`, màn hình cảm ứng 7 inch)**, giao tiếp với **ESP32-WROOM-32E** qua **CAN Bus 500 kbps** (`MCP2515` + `SocketCAN` ↔ `ESP32 TWAI` + `SN65HVD230/TJA1050`), và tích hợp cập nhật phần mềm từ xa **FOTA (`ver1 → ver2`)** từ **FastAPI Server trên Laptop (Wi-Fi LAN)** với thông báo xác nhận trên Cluster, giữ nguyên `ver1` khi từ chối, xác thực toàn vẹn `SHA-256` và tự động rollback cho cả Raspberry Pi 3 và ESP32.

## Architecture Decisions

- **Cluster-only, Responsive 7-inch UI:** Loại bỏ `IVIWindow.qml` và luồng phát nhạc/DFPlayer để tối ưu RAM 1 GB trên Raspberry Pi 3 và phù hợp 1 màn hình duy nhất; dùng `Item` gốc tỷ lệ `1280×520` tự scale theo cửa sổ toàn màn hình (`800×480` / `1024×600`), hỗ trợ chạm cảm ứng trực tiếp cho hộp thoại FOTA.
- **CAN Bus 500 kbps (ISO 11898-1/2, 11-bit standard frame):** Dùng chung file header đặc tả `can_protocol.h` giữa C++ Qt (`QCanBus` / `SocketCAN can0`) và ESP32 (`driver/twai.h`) để tránh lệch byte/offset. Phân bổ ID theo độ ưu tiên: `0x101`/`0x102` (Cluster telemetry 100 ms) ưu tiên cao hơn `0x300`–`0x302` (FOTA).
- **Giữ nguyên lớp `ESPData` làm cầu nối QML:** Thay `SerialManager` bằng `CanManager` nhưng giữ nguyên các `Q_PROPERTY` của `ESPData` (chỉ bổ sung `ecuVersion`), giúp toàn bộ binding của `ClusterWindow.qml` hoạt động ngay mà không phải viết lại UI.
- **FOTA kép A/B với Rollback an toàn:**
  - *Server:* FastAPI trên Laptop LAN cung cấp `/api/version.json` (metadata + `SHA-256`) và endpoint tải binary `ver2` (kèm trang web nhỏ để upload `ver2` khi demo).
  - *Raspberry Pi 3:* Hai thư mục `/opt/hmi/v1` và `/opt/hmi/v2` trỏ qua symlink `/opt/hmi/current`, quản lý bởi `systemd` + script health-check tự rollback về `v1` nếu `v2` không khởi động được.
  - *ESP32:* Partition table 2 khe `ota_0`/`ota_1`, nhận từng khối `.bin` qua CAN (`0x301`) kèm `CRC32` + `ACK` (`0x302`), ghi bằng `esp_ota_ops` và chỉ hủy rollback khi boot `v2` ổn định.
- **Thay đổi trực quan rõ ràng `ver1` → `ver2`:**
  - *Cluster `v1.0` → `v2.0`:* Badge góc màn hình đổi `HMI v1.0 | ECU v1.0` → `HMI v2.0 | ECU v2.0`, đổi bảng màu đồng hồ/chế độ hiển thị Sport/Eco mới trên Cluster.
  - *ESP32 `v1.0` → `v2.0`:* Gửi `fw_version = 2.0` trong khung CAN `0x102` và thay đổi ngưỡng cảnh báo nhiệt độ/nhiên liệu để kiểm chứng trực tiếp bằng cảm biến/biến trở.

## Dependency Graph

```text
Phase 1: Cluster-only & RPi 3 Qt 6.8.2 (Tasks 1–2)
   │
   ▼
Phase 2: CAN Protocol & Hardware Link (Tasks 3–6)
   ├── Task 3: can_protocol.h (shared contract)
   ├── Task 4: RPi 3 MCP2515 + SocketCAN (can0)
   ├── Task 5: ESP32 TWAI firmware (v1.0)
   └── Task 6: Qt CanManager (QCanBus) -> Cluster
   │
   ▼
Phase 3: FOTA Server & Cluster Popup UI (Tasks 7–8)
   ├── Task 7: Laptop FastAPI FOTA Server (version.json + SHA-256)
   └── Task 8: Qt FotaManager + Cluster Popup (Update / Decline -> keep v1)
   │
   ▼
Phase 4: Dual A/B Update & Rollback (Tasks 9–11)
   ├── Task 9:  RPi 3 A/B Symlink + systemd Rollback + Cluster v2.0
   ├── Task 10: ESP32 CAN-OTA (ota_0/ota_1 + CRC32 + Rollback) + ESP32 v2.0
   └── Task 11: End-to-End Dual FOTA Orchestration (v1 <-> v2)
   │
   ▼
Phase 5: Verification & Thesis Report Sync (Task 12)
```

## Task List

Chi tiết tiêu chí chấp nhận, lệnh kiểm chứng và danh sách file nằm trong [tasks/todo.md](todo.md).

### Phase 1: Cluster-Only Refactor & Raspberry Pi 3 Setup
- [ ] Task 1: Chuyển ứng dụng Qt sang chế độ Cluster-only, responsive cho màn hình 7 inch và thêm thanh phiên bản `v1.0`
- [ ] Task 2: Cài đặt Qt 6.8.2 + `SocketCAN` trên Raspberry Pi 3 và chạy thử Cluster `v1.0`

### Checkpoint 1: Cluster-Only trên Raspberry Pi 3
- [ ] Build sạch trên cả Windows (Qt 6.11.1) và Raspberry Pi 3 (Qt 6.8.2)
- [ ] Cluster hiển thị toàn màn hình, cân đối trên màn hình 7 inch, không còn cửa sổ IVI

### Phase 2: Chuyển giao tiếp UART → CAN Bus (500 kbps)
- [ ] Task 3: Định nghĩa hợp đồng khung truyền CAN dùng chung (`can_protocol.h`)
- [ ] Task 4: Cấu hình phần cứng & kernel `MCP2515` (`can0`) trên Raspberry Pi 3
- [ ] Task 5: Chuyển firmware ESP32 sang `TWAI` (CAN 500 kbps, gửi `0x101`/`0x102` + `fw_version = 1.0`)
- [ ] Task 6: Triển khai `CanManager` (`QCanBus`) thay `SerialManager` trong Qt và nối thông RPi 3 ↔ ESP32

### Checkpoint 2: Telemetry thời gian thực qua CAN Bus
- [ ] `candump can0` thấy ổn định khung `0x101`/`0x102` chu kỳ 100 ms, không lỗi Bus-Off
- [ ] Xoay 3 biến trở & bấm 8 nút trên ESP32 cập nhật tức thời trên màn hình Cluster của RPi 3

### Phase 3: FOTA Server & Thông báo trên Cluster
- [ ] Task 7: Xây dựng FOTA Server (Python FastAPI) trên Laptop LAN kèm `version.json` và trang upload demo
- [ ] Task 8: Xây dựng `FotaManager` (Qt C++) và Popup thông báo FOTA trên `ClusterWindow.qml` (Update / Từ chối)

### Checkpoint 3: Phát hiện `ver2` & Luồng Từ chối / Xác nhận
- [ ] Upload `ver2` lên Laptop Server → RPi 3 tự hiện Popup trên màn hình Cluster
- [ ] Bấm **Từ chối (Để sau)** → đóng Popup, giữ nguyên `v1.0`
- [ ] Bấm **Cập nhật** → tải gói `ver2` và xác thực `SHA-256` thành công (hoặc chặn nếu sai `SHA-256`)

### Phase 4: Cập nhật kép A/B & Rollback (`ver1` → `ver2`)
- [ ] Task 9: Thiết lập cập nhật A/B symlink + `systemd` rollback cho Qt trên RPi 3 và tạo bản `Cluster v2.0`
- [ ] Task 10: Triển khai nhận FOTA qua CAN (`ota_0`/`ota_1`, `CRC32`, rollback) trên ESP32 và tạo bản `ESP32 v2.0`
- [ ] Task 11: Ghép luồng cập nhật kép end-to-end (nạp ESP32 qua CAN → đổi symlink RPi 3 → xác nhận `v2.0`)

### Checkpoint 4: Demo FOTA End-to-End
- [ ] Demo nhánh Đồng ý: `HMI v1.0 | ECU v1.0` nâng cấp tự động lên `HMI v2.0 | ECU v2.0`
- [ ] Demo nhánh Từ chối: giữ nguyên `v1.0` trên cả 2 thiết bị
- [ ] Demo lỗi (sai SHA-256 / rút dây CAN giữa chừng): tự giữ/rollback về `v1.0`, không treo mạch

### Phase 5: Kiểm thử tổng thể & Cập nhật Báo cáo Đồ án
- [ ] Task 12: Đo đạc thông số thực nghiệm, chụp ảnh sản phẩm và đồng bộ báo cáo `Report/Do_An_Tot_Nghiep_HMI_FOTA.docx` (bỏ IVI, cập nhật số liệu thật)

### Checkpoint 5: Hoàn tất dự án
- [ ] Toàn bộ tiêu chí chấp nhận đạt 100%
- [ ] Báo cáo `.docx` khớp 100% với phần cứng & phần mềm thực tế

## Risks and Mitigations

| Risk | Impact | Mitigation |
| --- | --- | --- |
| GPIO 4 và GPIO 5 trên bo ESP32 cũ đang dùng cho nút nhấn, trùng chân mặc định hay dùng cho TWAI | High | Ánh xạ chân TWAI TX/RX sang cặp GPIO trống trên ESP32 (ví dụ GPIO 26/14) và cập nhật trong `can_protocol.h` + báo cáo |
| Sai mức điện áp logic giữa MCP2515 (5V) và Raspberry Pi 3 GPIO (3.3V) hoặc giữa TJA1050 (5V) và ESP32 (3.3V) | High | Dùng transceiver **SN65HVD230** (3.3V) cho ESP32; với module MCP2515 5V cần cấp 3.3V cho phần logic MCP2515 (hoặc dùng mạch chia áp/level shifter cho chân MISO & INT) |
| Mất gói hoặc nghẽn bus CAN khi truyền file `.bin` (~900 KB) xuống ESP32 ở 500 kbps | High | Tạm giảm/dừng khung telemetry `0x101`/`0x102` khi vào chế độ FOTA (`0x300 START`), dùng giao thức cửa sổ nhỏ + `CRC32` mỗi block 256/512 byte + retry có timeout |
| Hết RAM 1 GB trên Raspberry Pi 3 khi chạy Qt 6 + tải file FOTA | Med | Bỏ hoàn toàn IVI, giảm kích thước ảnh nền, cấu hình swap 1 GB, tải file FOTA ghi trực tiếp ra ổ đĩa (streaming `QFile`) thay vì giữ trong RAM |
| Quá trình cập nhật RPi 3 bị lỗi khiến màn hình trắng / không lên giao diện | High | Không ghi đè file đang chạy; luôn giải nén sang khe B, đổi symlink atomic và dùng `systemd` + boot-check script tự trả symlink về `v1` nếu app crash |

## Open Questions

- Trên bo ESP32 hiện tại, bạn dự định dùng cặp chân GPIO nào cho `TWAI TX/RX` (và đã có sẵn module `MCP2515` + `SN65HVD230/TJA1050` + điện trở `120 Ω` trên tay chưa)?
- Trên ESP32, bạn muốn tiếp tục viết firmware bằng **Arduino-ESP32** (hỗ trợ sẵn `driver/twai.h` và `Update.h` / `esp_ota_ops.h`) hay chuyển hẳn sang **ESP-IDF**?
