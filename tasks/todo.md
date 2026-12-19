# Task Breakdown: Automotive Display System with Integrated FOTA Updates

Plan document: [tasks/plan.md](plan.md)

---

## Phase 1: Cluster-Only Refactor & Raspberry Pi 3 Setup

## Task 1: Chuyển ứng dụng Qt sang Cluster-only, responsive 7 inch và thêm badge phiên bản `v1.0`

**Description:** Loại bỏ `IVIWindow.qml` khỏi luồng khởi chạy để chỉ mở duy nhất màn hình Cluster trên 1 màn hình của Raspberry Pi 3. Chỉnh `ClusterWindow.qml` tự scale mượt theo độ phân giải màn hình cảm ứng 7 inch (`800×480` / `1024×600`, chế độ fullscreen/windowed linh hoạt) và hiển thị nhãn phiên bản hiện tại (`HMI v1.0 | ECU v1.0`) làm mốc trực quan cho FOTA.

**Acceptance criteria:**
- [ ] Khởi chạy app chỉ mở duy nhất cửa sổ Cluster (không load `IVIWindow.qml`).
- [ ] Giao diện Cluster co giãn cân đối không bị cắt mép ở cả `800×480`, `1024×600` và `1280×520`.
- [ ] Hiển thị rõ nhãn phiên bản `HMI v1.0` và `ECU v1.0` (đọc từ hằng số/property phiên bản, không hard-code rời rạc).

**Verification:**
- [ ] Build succeeds: biên dịch sạch trên Qt 6.11.1 (`qmake && mingw32-make`) không lỗi.
- [ ] Manual check: thử thay đổi kích thước cửa sổ về `800×480` và `1024×600`, xác nhận đồng hồ tốc độ/RPM/pin/nhiệt độ và 10 đèn báo vẫn căn đúng vị trí.

**Dependencies:** None

**Files likely touched:**
- `App_QML/main.qml`
- `App_QML/ClusterWindow.qml`
- `App_QML/Final_project.pro`
- `App_QML/qml.qrc`

**Estimated scope:** Medium (3–4 files)

---

## Task 2: Cài đặt Qt 6.8.2 + SocketCAN trên Raspberry Pi 3 và chạy thử Cluster `v1.0`

**Description:** Cài đặt các gói phát triển Qt 6.8.2 (`qt6-base-dev`, `qt6-declarative-dev`, `qt6-serialbus-dev`, `libqt6svg6`, `can-utils`) trên Raspberry Pi 3 (Debian 13 Trixie `aarch64`), copy mã nguồn `App_QML/` lên Pi, biên dịch bằng `qmake6` và chạy thử Cluster `v1.0` trên màn hình 7 inch.

**Acceptance criteria:**
- [ ] `qmake6 --version` trên Raspberry Pi 3 báo Qt 6.8.x và `candump` sẵn sàng.
- [ ] Biên dịch thành công binary `Final_project` trên Raspberry Pi 3 không lỗi thiếu module QML/SVG.
- [ ] Màn hình 7 inch hiển thị đầy đủ giao diện Cluster `v1.0` (kể cả các icon `.svg` và đồng hồ `Canvas`), tốc độ khung hình mượt khi chạy sweep khởi động.

**Verification:**
- [ ] Build succeeds: `qmake6 Final_project.pro && make -j2` trên Raspberry Pi 3.
- [ ] Manual check: chạy `./Final_project` trên màn hình 7 inch và kiểm tra mức RAM tiêu thụ (`free -m`).

**Dependencies:** Task 1

**Files likely touched:**
- `scripts/setup_rpi3.sh` (script cài gói & cấu hình môi trường trên RPi 3)

**Estimated scope:** Small (1–2 files)

---

## Checkpoint 1: After Tasks 1–2
- [ ] Ứng dụng Cluster-only build sạch trên cả Windows (Qt 6.11.1) và Raspberry Pi 3 (Qt 6.8.2)
- [ ] Hiển thị sắc nét, không vỡ layout trên màn hình 7 inch của Raspberry Pi 3
- [ ] Xác nhận với người dùng trước khi chuyển sang phần cứng CAN Bus

---

## Phase 2: Chuyển giao tiếp UART → CAN Bus (500 kbps)

## Task 3: Định nghĩa hợp đồng khung truyền CAN dùng chung (`can_protocol.h`)

**Description:** Tạo file header C/C++ dùng chung định nghĩa toàn bộ CAN ID chuẩn 11-bit (`0x101`, `0x102`, `0x201`, `0x300`, `0x301`, `0x302`), cấu trúc đóng gói/giải mã byte (little-endian), tỷ lệ scale (`x10` cho speed/RPM/fuel/temp/humid) và mã trạng thái FOTA (`ACK`, `NACK`, `CRC_OK`, `CRC_ERR`).

**Acceptance criteria:**
- [ ] File `common/can_protocol.h` biên dịch được trên cả g++ (Qt/Linux/Windows) và Arduino/ESP-IDF (ESP32).
- [ ] Có hàm/struct pack & unpack rõ ràng cho `0x101` (Speed, RPM, Fuel, Temp) và `0x102` (Humid, 8 buttons bitmask, tempState/fuelState, ECU major/minor version).
- [ ] Có 1 file test nhỏ (`tests/test_can_protocol.cpp`) kiểm chứng pack → unpack bảo toàn giá trị biên (`0`, `160.0`, `8.0`, `100.0`, `-10.0`, tất cả 10 cờ).

**Verification:**
- [ ] Tests pass: biên dịch và chạy `tests/test_can_protocol.cpp` trả về exit code 0.

**Dependencies:** None

**Files likely touched:**
- `common/can_protocol.h`
- `tests/test_can_protocol.cpp`

**Estimated scope:** Small (2 files)

---

## Task 4: Cấu hình phần cứng & kernel MCP2515 (`can0`) trên Raspberry Pi 3

**Description:** Đấu nối module `MCP2515` vào cổng SPI0 của Raspberry Pi 3 (kèm điện trở đầu cuối 120 Ω), bật `dtparam=spi=on` và `dtoverlay=mcp2515-can0` trong `/boot/firmware/config.txt` (lưu ý đúng tần số thạch anh `8000000` hoặc `16000000` Hz của module MCP2515), và tạo dịch vụ/script tự động đưa `can0` lên tốc độ `500000` bps khi khởi động.

**Acceptance criteria:**
- [ ] `ip -details link show can0` hiển thị trạng thái `UP`, `bitrate 500000`.
- [ ] `dmesg | grep -i mcp251` không báo lỗi khởi tạo SPI/probe.
- [ ] Thử chế độ `loopback on` với `cansend can0 101#1122334455667788` và `candump can0` nhận đúng khung.

**Verification:**
- [ ] Manual check: chạy script kiểm tra `can0` sau khi reboot Raspberry Pi 3.

**Dependencies:** Task 2

**Files likely touched:**
- `scripts/setup_can0.sh`

**Estimated scope:** Small (1 file)

---

## Task 5: Chuyển firmware ESP32 sang TWAI (CAN Bus 500 kbps, `ver1.0`)

**Description:** Nâng cấp firmware ESP32 từ UART (`senddata.ino`) sang sử dụng bộ điều khiển phần cứng `TWAI` (`driver/twai.h`) kết nối transceiver `SN65HVD230/TJA1050` ở 500 kbps. Giữ nguyên logic đọc DHT22, 3 biến trở, 8 nút nhấn (bổ sung debounce 30 ms), đóng gói theo `can_protocol.h` và gửi định kỳ `0x101`/`0x102` mỗi 100 ms kèm `ECU_VERSION = 1.0`.

**Acceptance criteria:**
- [ ] ESP32 biên dịch và nạp thành công, khởi động TWAI ở 500 kbps không báo lỗi.
- [ ] `candump can0` trên Raspberry Pi 3 nhận đều đặn khung `0x101` và `0x102` mỗi ~100 ms.
- [ ] Xoay 3 biến trở và nhấn từng nút trên bo ESP32 làm thay đổi đúng byte tương ứng trên `candump`.

**Verification:**
- [ ] Build succeeds: biên dịch và nạp firmware lên ESP32 không lỗi.
- [ ] Manual check: quan sát `candump can0` trên RPi 3 trong 5 phút liên tục, không rơi vào trạng thái `BUS-OFF`.

**Dependencies:** Task 3, Task 4

**Files likely touched:**
- `PF_ESP32/esp32_can_v1/esp32_can_v1.ino`
- `common/can_protocol.h`

**Estimated scope:** Small (2 files)

---

## Task 6: Triển khai `CanManager` (`QCanBus`) thay `SerialManager` trong Qt

**Description:** Viết lớp `CanManager` sử dụng `Qt SerialBus` (`QCanBus::instance()->createDevice("socketcan", "can0")`), giải mã khung `0x101`/`0x102` theo `can_protocol.h` và đổ dữ liệu vào `ESPData` (giữ nguyên toàn bộ property cũ + thêm `ecuVersion`). Cập nhật `main.cpp` và `Final_project.pro` (`QT += serialbus`).

**Acceptance criteria:**
- [ ] `Final_project.pro` chuyển sang `QT += serialbus network` và build sạch trên Raspberry Pi 3 (và fallback UI-only khi chạy trên Windows không có `can0`).
- [ ] `ClusterWindow.qml` cập nhật thời gian thực tốc độ, RPM, pin, nhiệt độ, 10 đèn cảnh báo và `ECU v1.0` trực tiếp từ CAN Bus.
- [ ] Không còn cảnh báo `Connections` deprecated trong `ClusterWindow.qml`.

**Verification:**
- [ ] Build succeeds: `qmake6 && make` trên Raspberry Pi 3.
- [ ] Manual check: xoay biến trở và bấm 8 nút trên ESP32, xác nhận Cluster trên màn hình 7 inch phản hồi mượt < 150 ms.

**Dependencies:** Task 1, Task 3, Task 5

**Files likely touched:**
- `App_QML/canmanager.h`
- `App_QML/canmanager.cpp`
- `App_QML/espdata.h`
- `App_QML/main.cpp`
- `App_QML/Final_project.pro`

**Estimated scope:** Medium (5 files)

---

## Checkpoint 2: After Tasks 3–6
- [ ] Truyền thông CAN Bus 500 kbps giữa ESP32 và Raspberry Pi 3 hoạt động ổn định
- [ ] Màn hình Cluster 7 inch hiển thị đầy đủ dữ liệu thật từ bo ESP32 qua CAN
- [ ] Xác nhận với người dùng trước khi xây dựng hệ thống FOTA

---

## Phase 3: FOTA Server & Thông báo trên Cluster (`ver1` → `ver2`)

## Task 7: Xây dựng FOTA Server (Python FastAPI) trên Laptop LAN

**Description:** Tạo ứng dụng FastAPI gọn nhẹ chạy trên Laptop chung mạng Wi-Fi LAN với Raspberry Pi 3, cung cấp: (1) `GET /api/version.json` trả về phiên bản mới nhất, changelog, URL tải và mã `SHA-256`; (2) `GET /releases/<ver>/<file>` tải gói `ver2`; (3) trang web đơn giản `/` cho phép upload gói `ver2` (RPi3 `.tar.gz` và ESP32 `.bin`) và tự động sinh `SHA-256` khi demo.

**Acceptance criteria:**
- [ ] Chạy `uvicorn` trên Laptop LAN, Raspberry Pi 3 truy cập được `http://<LAPTOP_IP>:8000/api/version.json`.
- [ ] Upload file `ver2` qua trang web tự cập nhật `version.json` kèm đúng mã `SHA-256`.
- [ ] Có test tự động (`pytest` hoặc script `assert`) kiểm tra API trả về JSON đúng schema và tải file khớp `SHA-256`.

**Verification:**
- [ ] Tests pass: chạy test script kiểm tra `/api/version.json` và `/releases/...`.
- [ ] Manual check: từ Raspberry Pi 3 chạy `curl http://<LAPTOP_IP>:8000/api/version.json` nhận đúng JSON.

**Dependencies:** None

**Files likely touched:**
- `fota_server/main.py`
- `fota_server/requirements.txt`
- `fota_server/test_server.py`

**Estimated scope:** Small (3 files)

---

## Task 8: Xây dựng `FotaManager` (Qt C++) và Popup thông báo FOTA trên Cluster

**Description:** Tạo lớp `FotaManager` dùng `QNetworkAccessManager` để poll `/api/version.json` định kỳ (ví dụ mỗi 10 giây), so sánh phiên bản server với phiên bản hiện tại (`1.0.0`). Khi có `ver2`, phát signal `updateAvailable(version, notes)` để `ClusterWindow.qml` bật Popup cảm ứng với 2 nút **"Cập nhật ngay"** và **"Để sau (Giữ v1.0)"**. Khi bấm Cập nhật, tải gói về `/tmp/fota/` (streaming `QFile`), cập nhật thanh `%` và kiểm tra `QCryptographicHash::Sha256`.

**Acceptance criteria:**
- [ ] Khi Server chỉ có `v1.0.0` (hoặc offline), Cluster hoạt động bình thường, không hiện popup và không treo UI.
- [ ] Khi upload `v2.0.0` lên Server, Popup tự động hiện lên trên màn hình Cluster trong vòng ≤ 15 giây.
- [ ] Bấm **"Để sau"** → Popup đóng lại, hệ thống giữ nguyên `v1.0.0` (không hỏi lặp lại cùng phiên bản cho tới khi khởi động lại hoặc bấm kiểm tra thủ công).
- [ ] Bấm **"Cập nhật ngay"** → thanh tiến trình chạy từ 0% → 100%, xác thực `SHA-256` (báo lỗi và hủy nếu cố tình sửa hỏng file trên server).

**Verification:**
- [ ] Build succeeds: biên dịch sạch trên Qt 6.11.1 và Qt 6.8.2.
- [ ] Manual check: test đủ 3 kịch bản (Từ chối giữ `v1.0`, Tải thành công khớp SHA-256, File hỏng bị chặn).

**Dependencies:** Task 6, Task 7

**Files likely touched:**
- `App_QML/fotamanager.h`
- `App_QML/fotamanager.cpp`
- `App_QML/Common/FotaDialog.qml`
- `App_QML/ClusterWindow.qml`
- `App_QML/main.cpp`

**Estimated scope:** Medium (5 files)

---

## Checkpoint 3: After Tasks 7–8
- [ ] Upload `ver2` lên Laptop Server → RPi 3 nhận thông báo ngay trên màn hình Cluster
- [ ] Nhánh Từ chối giữ nguyên `v1.0` ổn định
- [ ] Nhánh Cập nhật tải và xác thực `SHA-256` chính xác

---

## Phase 4: Cập nhật kép A/B & Rollback (`ver1` → `ver2`)

## Task 9: Cập nhật A/B symlink + `systemd` rollback cho Qt RPi 3 và đóng gói `Cluster v2.0`

**Description:** Thiết lập cấu trúc thư mục A/B trên Raspberry Pi 3 (`/opt/hmi/v1`, `/opt/hmi/v2`, symlink `/opt/hmi/current`) cùng dịch vụ `systemd` (`hmi-cluster.service`) và script áp dụng cập nhật/rollback (`apply_rpi_update.sh`): giải nén gói `v2` vào khe dự phòng, trỏ symlink sang `v2`, restart service, nếu app không chạy ổn định sau 10 giây thì tự trỏ symlink về `v1`. Đóng gói bản `Cluster v2.0` có thay đổi trực quan rõ ràng (badge `HMI v2.0`, bảng màu Sport/theme mới).

**Acceptance criteria:**
- [ ] Chạy `apply_rpi_update.sh` chuyển `Cluster v1.0` → `Cluster v2.0` và màn hình tự khởi động lại lên giao diện `v2.0`.
- [ ] Khi test với binary `v2.0` giả lập bị crash ngay khi khởi động, watchdog tự động rollback symlink về `v1.0` và màn hình `v1.0` hiện lại bình thường.

**Verification:**
- [ ] Manual check: chạy thử upgrade `v1 → v2` và test crash-rollback trên Raspberry Pi 3.

**Dependencies:** Task 2, Task 8

**Files likely touched:**
- `scripts/hmi-cluster.service`
- `scripts/apply_rpi_update.sh`
- `App_QML/ClusterWindow.qml` (nhánh/tag `v2.0`)

**Estimated scope:** Small (3 files)

---

## Task 10: Triển khai nhận FOTA qua CAN (`ota_0`/`ota_1`, CRC32, Rollback) trên ESP32 và build `ESP32 v2.0`

**Description:** Cấu hình bảng phân vùng OTA A/B (`min_spiffs.csv` / `default_ota`) trên ESP32. Bổ sung bộ nhận FOTA qua CAN (`0x300` START/END, `0x301` chunk payload, `0x302` ACK/NACK) ghi vào phân vùng dự phòng qua `Update` / `esp_ota_ops`, kiểm tra `CRC32` từng khối và `MD5/SHA-256` cuối file. Khi boot `v2.0` thành công, gọi `esp_ota_mark_app_valid_cancel_rollback()`. Biên dịch bản `ESP32 v2.0` gửi `ECU_VERSION = 2.0` và đổi ngưỡng cảnh báo để dễ nhận biết.

**Acceptance criteria:**
- [ ] Gửi file `esp32_can_v2.bin` từ Raspberry Pi 3 qua CAN Bus `500 kbps` xuống ESP32, ESP32 tự reboot sang `v2.0` và gửi `ECU_VERSION = 2.0` trong khung `0x102`.
- [ ] Nếu rút dây CAN hoặc gửi sai `CRC32` giữa chừng, ESP32 gửi `NACK`/timeout, hủy phiên OTA và tiếp tục chạy `v1.0` ở `ota_0`.

**Verification:**
- [ ] Build succeeds: xuất được cả `esp32_can_v1.bin` và `esp32_can_v2.bin`.
- [ ] Manual check: test nạp thành công `v1 → v2` qua CAN và test ngắt dây CAN giữa chừng xác nhận vẫn giữ `v1`.

**Dependencies:** Task 3, Task 5

**Files likely touched:**
- `PF_ESP32/esp32_can_v1/ota_can.h`
- `PF_ESP32/esp32_can_v1/esp32_can_v1.ino`
- `scripts/can_flash_test.py` (tool nhỏ trên RPi 3 test gửi `.bin` qua `can0`)

**Estimated scope:** Medium (3 files)

---

## Task 11: Tích hợp luồng cập nhật kép End-to-End trong `FotaManager`

**Description:** Kết nối bước tải & kiểm tra `SHA-256` (Task 8) với bộ truyền CAN-OTA cho ESP32 (Task 10) và script A/B của Raspberry Pi 3 (Task 9) thành một quy trình thống nhất: (1) tạm dừng telemetry, nạp ESP32 qua CAN trước và đợi `REBOOTING`/`ECU v2.0`; (2) gọi `apply_rpi_update.sh` nâng cấp Qt RPi 3 sang `v2.0`. Hiển thị tiến trình rõ từng giai đoạn trên `FotaDialog.qml` ("Đang tải...", "Đang nạp ESP32 qua CAN...", "Đang cập nhật giao diện...").

**Acceptance criteria:**
- [ ] Nhấn **"Cập nhật ngay"** một lần duy nhất trên màn hình Cluster → tự động nâng cấp cả ESP32 và RPi 3 từ `v1.0` lên `v2.0`, sau khởi động lại hiển thị `HMI v2.0 | ECU v2.0`.
- [ ] Nếu bước nạp ESP32 thất bại, hủy bước nâng cấp RPi 3 và thông báo lỗi rõ ràng trên Cluster, giữ nguyên `v1.0`.

**Verification:**
- [ ] Build succeeds: build trọn bộ `ver1` và `ver2` trên Raspberry Pi 3.
- [ ] Manual check: chạy trọn vẹn kịch bản demo hội đồng (Upload `v2` → Từ chối giữ `v1` → Upload/mở lại → Đồng ý → Lên `v2` thành công).

**Dependencies:** Task 8, Task 9, Task 10

**Files likely touched:**
- `App_QML/fotamanager.h`
- `App_QML/fotamanager.cpp`
- `App_QML/canmanager.h`
- `App_QML/canmanager.cpp`
- `App_QML/Common/FotaDialog.qml`

**Estimated scope:** Medium (5 files)

---

## Checkpoint 4: After Tasks 9–11 (Demo FOTA hoàn chỉnh)
- [ ] Demo thành công nâng cấp kép `v1.0 → v2.0`
- [ ] Demo thành công nhánh Từ chối (giữ `v1.0`)
- [ ] Demo thành công cơ chế an toàn (sai SHA-256 / đứt CAN → rollback `v1.0`)

---

## Phase 5: Kiểm thử tổng thể & Đồng bộ Báo cáo Đồ án

## Task 12: Đo đạc thực nghiệm, chụp ảnh sản phẩm và cập nhật báo cáo `.docx`

**Description:** Đo thời gian truyền FOTA qua CAN, tỷ lệ mất gói CAN, độ trễ hiển thị Cluster trên Raspberry Pi 3; chụp ảnh phần cứng thật (`RPi 3 + MCP2515 + ESP32 + màn hình 7 inch`) và ảnh giao diện `v1.0` / Popup FOTA / `v2.0`; cập nhật lại [Report/Do_An_Tot_Nghiep_HMI_FOTA.docx](../Report/Do_An_Tot_Nghiep_HMI_FOTA.docx) để bỏ toàn bộ nội dung IVI (chỉ còn Cluster), chèn ảnh thật và điền số liệu đo thực tế vào các bảng kiểm thử.

**Acceptance criteria:**
- [ ] Báo cáo `.docx` phản ánh đúng 100% kiến trúc Cluster-only (không còn nhắc tới IVI/DFPlayer như tính năng đang chạy).
- [ ] Hình 3.5-6 và các hình giao diện `v1.0` / `v2.0` đều là ảnh chụp thực tế.
- [ ] Bảng kiểm thử CAN và FOTA có đầy đủ kết quả thực nghiệm đo thật.

**Verification:**
- [ ] Manual check: mở `Report/Do_An_Tot_Nghiep_HMI_FOTA.docx` trên Word, Update Field Mục lục và rà soát toàn bộ trang.

**Dependencies:** Task 11

**Files likely touched:**
- `Report/Do_An_Tot_Nghiep_HMI_FOTA.docx`

**Estimated scope:** Small (1 file + ảnh chụp)

---

## Checkpoint 5: Complete
- [ ] Toàn bộ 12 task hoàn thành và vượt qua tiêu chí chấp nhận
- [ ] Dự án phần cứng + phần mềm + báo cáo đồng bộ 100%, sẵn sàng bảo vệ
