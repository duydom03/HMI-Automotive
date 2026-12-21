# Design and Implementation of an Automotive Display System with Integrated Firmware Over-The-Air (FOTA) Updates (`release_ver2`)

Hệ thống hiển thị cụm đồng hồ ô tô (Cluster-only) chạy **Qt 6.8.2** trên **Raspberry Pi 3 (Debian 13 Trixie `aarch64`, màn hình cảm ứng 7 inch)**, giao tiếp **CAN Bus 500 kbps** với **ESP32-WROOM-32E**, và tích hợp cập nhật phần mềm qua mạng **FOTA (`ver1 → ver2`)** có xác nhận người dùng, kiểm tra toàn vẹn `SHA-256`/`CRC32` và cơ chế tự động Rollback.

## Kiến trúc hệ thống

- **FOTA Cloud (GitHub Releases — mặc định):** `FotaManager` tự kiểm tra `https://github.com/duydom03/HMI-Automotive/releases/latest/download/version.json` qua HTTPS (theo dõi redirect 302 + xác thực `SHA-256`). Vẫn hỗ trợ fallback về **FOTA Server LAN (`fota_server/main.py`)** khi truyền `FOTA_SERVER_URL=http://<LAPTOP_IP>:8000`.
- **Automotive Cluster (Raspberry Pi 3 — `App_QML/`):**
  - Chỉ hiển thị **Cluster** ([ClusterWindow.qml](App_QML/ClusterWindow.qml)), tự scale responsive cho màn hình 7 inch (`800×480` / `1024×600`).
  - [CanManager](App_QML/canmanager.cpp) đọc/ghi CAN Bus 500 kbps qua `Qt SerialBus` (`SocketCAN can0` + `MCP2515`).
  - [FotaManager](App_QML/fotamanager.cpp) + [FotaDialog.qml](App_QML/Common/FotaDialog.qml) kiểm tra phiên bản định kỳ 10 giây, hiện thông báo khi có `v2.0.0`, giữ nguyên `v1.0.0` nếu từ chối, hoặc nạp kép ESP32 qua CAN + đổi symlink A/B (`/opt/hmi/current`) trên RPi 3 kèm health-check 6 giây.
- **ECU Node (ESP32-WROOM-32E — `PF_ESP32/esp32_can_fota/esp32_can_fota.ino`):**
  - Giao tiếp **TWAI** (`TX=GPIO 26`, `RX=GPIO 14`) + transceiver **SN65HVD230 (3.3V)** + điện trở đầu cuối **120 Ω**.
  - Đọc 3 biến trở (`GPIO 32–34`), 8 nút nhấn chống dội 30 ms (`GPIO 4, 5, 18, 19, 21, 22, 23, 25`), `DHT22` (`GPIO 27`); phát khung CAN `0x101`/`0x102` mỗi 100 ms.
  - Nhận CAN-OTA (`0x300`–`0x302`) theo khối 256 byte + `CRC32`, ghi phân vùng `ota_0`/`ota_1` (`Update.h`) và tự rollback qua `esp_ota_mark_app_valid_cancel_rollback()`.
- **Hợp đồng CAN dùng chung:** [common/can_protocol.h](common/can_protocol.h) (kèm unit test [tests/test_can_protocol.cpp](tests/test_can_protocol.cpp)).

## Quick Start

### 1. Phát hành bản cập nhật FOTA trên GitHub Releases (Mặc định)
```bash
python scripts/build_fota_manifest.py --version 2.0.0 \
  --notes "Upgrade Cluster UI to Sport v2.0 and ESP32 firmware v2.0" \
  --rpi hmi_v2.tar.gz \
  --esp PF_ESP32/esp32_can_fota/.pio/build/esp32_v2/firmware.bin
```
Upload 3 file (`version.json`, `hmi_v2.tar.gz`, `firmware.bin`) lên **GitHub Releases** với tag `v2.0.0` (bằng trang web GitHub hoặc lệnh `gh release create` mà script in ra).

*(Tùy chọn chạy LAN không cần Internet: `uvicorn main:app --app-dir fota_server --host 0.0.0.0 --port 8000` và chạy HMI với `FOTA_SERVER_URL=http://<LAPTOP_IP>:8000`.)*

### 2. Nạp Firmware ESP32 (Arduino IDE)
- Chọn Partition Scheme: **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)**.
- Mở [PF_ESP32/esp32_can_fota/esp32_can_fota.ino](PF_ESP32/esp32_can_fota/esp32_can_fota.ino), nạp bản `v1.0` (`FW_VERSION_MAJOR 1`).
- Khi tạo file `.bin` cho FOTA `v2.0`, đổi `FW_VERSION_MAJOR` thành `2` rồi chọn **Sketch → Export Compiled Binary**.

### 3. Cài đặt & chạy trên Raspberry Pi 3 (Debian 13 Trixie)
```bash
git clone -b release_ver2 https://github.com/duydom03/HMI-Automotive.git
cd HMI-Automotive
bash scripts/setup_can0.sh 8000000   # đổi 16000000 nếu thạch anh MCP2515 là 16 MHz, sau đó reboot
bash scripts/setup_rpi3.sh
HMI_FULLSCREEN=1 /opt/hmi/current/Final_project
```

## Tài liệu & Báo cáo
- Kế hoạch nâng cấp & danh sách task: [tasks/plan.md](tasks/plan.md), [tasks/todo.md](tasks/todo.md)
- Báo cáo Đồ án tốt nghiệp (chuẩn VKU, đồng bộ `release_ver2`): [Report/Do_An_Tot_Nghiep_HMI_FOTA_v2.docx](Report/Do_An_Tot_Nghiep_HMI_FOTA_v2.docx)
