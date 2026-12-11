# TỔNG HỢP KỸ THUẬT DỰ ÁN: SMART INTERACTIVE LIGHTSTICK (ESP32-C3)

Tài liệu này tổng hợp kiến trúc phần cứng, sơ đồ chân, cấu trúc firmware ESP-IDF (`lightstick`), ứng dụng Android tùy biến **Lumina** (`lightstick_app`), và hướng dẫn kiểm thử để phục vụ viết báo cáo đồ án cuối kỳ.

---

## 1. Tổng quan hệ thống

Hệ thống gồm các thiết bị **Smart Lightstick ESP32-C3** và **01 ứng dụng Android Lumina** (tùy biến từ ESP RainMaker Android, tích hợp 2 vai trò **User** và **Organizer** trong cùng một ứng dụng):

- **Firmware thiết bị**: `device_firmware/lightstick` (ESP-IDF v5.5.1 + ESP RainMaker + NimBLE + MQTT Event Broadcast + ESP Insights + OTA).
- **Ứng dụng di động**: `device_firmware/lightstick_app` (tên ứng dụng: **Lumina**, giao diện tùy biến cho Lightstick và bảng điều khiển phát sự kiện Organizer).
- **Kênh giao tiếp**:
  - **RainMaker Cloud (MQTT TLS) & Local Control (mDNS + HTTP Security 1)**: Điều khiển thiết bị cá nhân, cấu hình, đồng bộ trạng thái và cập nhật OTA.
  - **Public Event Broadcast (`mqtt://broker.emqx.io:1883`)**: Ban tổ chức (Organizer) phát lệnh sự kiện đồng loạt tới tất cả các Lightstick đang ở chế độ `EVENT` (không phụ thuộc tài khoản RainMaker của từng người dùng), kèm `start_epoch_ms` để đồng bộ nhịp chuyển màu.
  - **BLE Advertising & Passive Scanning (NimBLE)**: Giao tiếp trực tiếp giữa các gậy trong chế độ `PROXIMITY` (không cần Wi-Fi/Internet).
  - **ESP Insights**: Thu thập log lỗi/sự kiện, biến chẩn đoán và chỉ số heap/Wi-Fi định kỳ.

---

## 2. Sơ đồ chân kết nối (ESP32-C3)

Các chân GPIO mặc định được khai báo trong `lightstick/main/Kconfig.projbuild` (có thể chỉnh qua `idf.py menuconfig` → *Smart Lightstick Configuration*):

| Tín hiệu | Chân ESP32-C3 | Linh kiện kết nối | Ghi chú kỹ thuật |
| :--- | :--- | :--- | :--- |
| **WS2812 DATA** | **GPIO8** *(mặc định)* | Dải **16 LED** WS2812B (`CONFIG_LIGHTSTICK_LED_COUNT = 16`) | Dữ liệu điều khiển qua RMT; có thể đổi GPIO qua menuconfig |
| **I2S BCLK (SCK)** | **GPIO4** | Micro INMP441 (`SCK`) | Xung clock I2S |
| **I2S WS (LRCLK)** | **GPIO5** | Micro INMP441 (`WS`) | Chọn kênh trái (`L/R` nối `GND`) |
| **I2S DIN (SD)** | **GPIO6** | Micro INMP441 (`SD`) | Dữ liệu âm thanh PCM 32-bit, 16 kHz |
| **I2C SDA** | **GPIO1** | Cảm biến MPU6050 (`SDA`) | Internal pull-up, 400 kHz, tự dò địa chỉ `0x68` / `0x69` |
| **I2C SCL** | **GPIO0** | Cảm biến MPU6050 (`SCL`) | Đọc gia tốc 3 trục ở 25 Hz để phát hiện lắc |
| **Nút Mode / Reset** | **GPIO9** | Nút `BOOT` (tích cực mức 0) | **1x**: chuyển vòng 4 mode (`MANUAL → PROXIMITY → MUSIC → EVENT`)<br>**Giữ 3s**: Reset Wi-Fi<br>**Giữ 10s**: Factory Reset |
| **Nút Action** | **GPIO10** | Nút nhấn ngoài (tích cực mức 0) | **1x**: Đổi vòng 5 màu preset ở `MANUAL` / `PROXIMITY` (Leader phát cho Follower); bật/tắt nguồn ở `MUSIC` / `EVENT`<br>**2x**: Bật/tắt nguồn đèn (`Power`) ở mọi mode |
| **Nguồn Logic** | `3V3` / `GND` | Cấp cho INMP441 & MPU6050 | Chung `GND` với nguồn LED 5V |
| **Nguồn LED** | `5V` / `GND` | Nguồn 5V / USB | Giới hạn độ sáng an toàn tối đa `35%` (`CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT`) |

---

## 3. Phân vùng Flash & Tối ưu bộ nhớ (`partitions.csv`, `sdkconfig.defaults`)

- **Flash 4 MB** (`lightstick/partitions.csv`):
  - `sec_cert` (`0xd000`, 12 KB), `nvs` (`0x10000`, 24 KB), `otadata` (8 KB), `phy_init` (4 KB)
  - `ota_0` (`0x20000`, **1920 KB**) và `ota_1` (**1920 KB**): hỗ trợ OTA song song và rollback (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`).
  - `fctry` (`0x3e0000`, 24 KB): lưu thông tin xác thực/ECDSA key của RainMaker.
  - `coredump` (`0x3e6000`, 64 KB): lưu core dump cho ESP Insights.
- **Tối ưu biên dịch & RAM**:
  - Bật `-Os` (`CONFIG_COMPILER_OPTIMIZATION_SIZE=y`).
  - Tinh chỉnh DRAM Wi-Fi (`STATIC_RX=3`, `DYNAMIC_RX=8`, `DYNAMIC_TX=8`, tắt AMPDU) và NimBLE (`MAX_CONNECTIONS=1`, `ACL_BUF_COUNT=4`, `MSYS_1_BLOCK_COUNT=8`, `HOST_TASK_STACK_SIZE=3072`).
  - Bật **Wi-Fi/BLE Software Coexistence** (`CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`).

---

## 4. Kiến trúc phần mềm Firmware (`lightstick/main/`)

| Module | File chính | Chức năng đảm nhiệm |
| :--- | :--- | :--- |
| **Main & Boot** | `app_main.c` | Khởi tạo NVS, PM, LED, I2S, MPU6050, Mode Manager, nút nhấn GPIO9 & GPIO10, Wi-Fi/RainMaker; xác nhận OTA (`esp_ota_mark_app_valid_cancel_rollback`); khởi động `event_broadcast` & cấp phép BLE Proximity sau khi MQTT xong; báo cáo Insights mỗi 60s. |
| **Mode Manager** | `mode_manager.c` | Quản lý 4 chế độ độc lập: `MANUAL`, `PROXIMITY`, `MUSIC`, `EVENT`. Tách riêng màu cá nhân, màu Proximity, màu/chuỗi Event; cache lệnh Event mới nhất; xử lý sự kiện lắc MPU6050 và nút nhấn GPIO10. |
| **LED Driver** | `led_strip_driver.c` | Điều khiển 16 LED WS2812 qua RMT (`espressif/led_strip`), render ~30 FPS, hỗ trợ `SOLID`, `BREATHE`, `RAINBOW`, `PULSE`, hiệu ứng `PROXIMITY` (tìm kiếm/đã ghép), `MUSIC` (thanh level + chớp beat), và chạy **chuỗi màu hẹn giờ** (`sequence_colors`, `sequence_interval_ms`, `sequence_start_ms`). |
| **BLE Proximity** | `ble_proximity.c` | NimBLE advertise & passive scan duty-cycle thấp. Lọc EMA RSSI, hysteresis vào (`>= threshold`, mặc định `-40 dBm`, giữ `500 ms`) / thoát (`< threshold - 20 dBm`, giữ `2000 ms`, cooldown `3000 ms`). Bầu **Leader** theo gậy bật `PROXIMITY` trước (`prox_age_100ms` lớn hơn > 500 ms, hòa thì so `node_id`), bù lệch anten `5 dB` cho Follower nhận `PROPOSE`, hỗ trợ gậy thứ 3+ tự gia nhập nhóm đã `PAIRED` và nhận màu trực tiếp từ Leader. |
| **Audio I2S** | `audio_i2s.c` | Đọc micro INMP441 (`16 kHz`, `256 mẫu`), khử DC offset, tính mức dB (`20*log10(rms+1)`), ngưỡng im lặng `SILENCE_DB = 45.0`, thích nghi `floor_db`/`peak_db`, phát hiện Beat (`BEAT_RATIO = 1.6`, `BEAT_GAP_MS = 250`). Chỉ bật I2S khi đang ở mode `MUSIC`. |
| **MPU6050 Shake** | `mpu6050_shake.c` | Đọc gia tốc I2C (`±8g`, 25 Hz). Phát hiện lắc khi `delta > 1.35g` hoặc `mag > 2.30g` (cooldown `700 ms`), xoay vòng 5 màu preset (`Hue = 0, 38, 120, 180, 280`) ở mode `MANUAL` hoặc khi là `Leader` trong `PROXIMITY`. |
| **Event Broadcast** | `event_broadcast.c` | Kết nối MQTT `mqtt://broker.emqx.io:1883`, subscribe topic `lightstick/event/v1/broadcast`, parse JSON (`rev`, `scene`, `interval_ms`, `start_epoch_ms`, `colors[]` tối đa 8 màu) và đẩy vào `mode_manager`. |
| **RainMaker Adapter** | `rainmaker_adapter.c` | Đăng ký thiết bị `Lightstick` với đầy đủ tham số; bật OTA (`OTA_USING_TOPICS`), Timezone (SNTP), Schedule, Scenes và Local Control. |
| **Settings Store** | `settings_store.c` | Lưu và khôi phục cấu hình qua NVS (`control_mode`, `power`, `brightness`, `personal_color`, `event_*`, `proximity_enabled`, `proximity_threshold`). |
| **Insights Adapter** | `insights_adapter.c` | Theo dõi `control_mode`, `active_color`, `min_heap`, `ble_pair_ok`, `ble_pair_fail`, `ble_last_rssi` và log sự kiện lên ESP Insights. |
| **Power Management** | `app_pm.c` | Cấu hình DFS (10–80 MHz) + Tickless Idle, giữ/nhả APB lock theo trạng thái bật/tắt LED. |

---

## 5. Tham số RainMaker & Điều khiển

| Tên tham số | Kiểu | Chức năng |
| :--- | :--- | :--- |
| `Power` | Bool | Bật / tắt đèn |
| `Brightness` | Int (0–100) | Độ sáng (firmware giới hạn an toàn tối đa 35%) |
| `Hue` / `Saturation` | Int (0–360 / 0–100) | Màu cá nhân (áp dụng ở `MANUAL`, hoặc Leader truyền sang Follower ở `PROXIMITY`) |
| `personal_color` | String (`#RRGGBB`) | Mã màu cá nhân dạng HEX |
| `control_mode` | String | Chuyển 4 chế độ: `MANUAL`, `PROXIMITY`, `MUSIC`, `EVENT` |
| `proximity_enabled` | Bool | Bật / tắt ghép đôi BLE trong chế độ `PROXIMITY` |
| `proximity_threshold` | Int (-95..-30) | Ngưỡng RSSI vào ghép đôi (mặc định `-40 dBm`, thoát `< threshold - 20 dBm`) |
| `active_color` | String (`#RRGGBB`) | Màu thực tế đèn đang hiển thị (chỉ đọc) |
| `event_color` / `event_scene` / `event_rev` | String / Int / Int | Trạng thái màu sự kiện đang lưu |

---

## 6. Ứng dụng Android Lumina (`lightstick_app`)

- **File APK debug**: `device_firmware/lightstick_app/app/build/outputs/apk/debug/app-debug.apk`
- **Giao diện & tính năng chính**:
  - **Trang chủ (`EspMainActivity`)**: Thiết kế tối giản **Lumina**, hiển thị danh sách thiết bị, trạng thái kết nối (Local LAN / Cloud), nút **Organizer** nổi để vào bảng điều khiển Ban tổ chức.
  - **Điều khiển Lightstick (`LightstickControlActivity`)**: Chuyển đổi 4 chế độ (`Manual`, `Proximity`, `Music`, `Event`), công tắc Power, thanh Brightness, bảng chọn màu nhanh + thanh Hue/Saturation, thanh chỉnh ngưỡng RSSI Proximity.
  - **Bảng điều khiển Ban tổ chức (`OrganizerEventActivity`)**: Xác thực bằng mã **Organizer ID** (`ORG2026` hoặc `2026`). Cho phép chọn hiệu ứng (`Solid`, `Breathe`, `Rainbow`, `Pulse`), chế độ **Single Color** hoặc **Color Sequence** (tối đa 8 màu kèm thời gian chuyển `T` giây), rồi nhấn **SEND EVENT SIGNAL** để phát gói JSON qua MQTT `broker.emqx.io` (`lightstick/event/v1/broadcast`) đồng bộ tới tất cả Lightstick đang ở mode `EVENT`.

---

## 7. Hướng dẫn kịch bản kiểm thử cho báo cáo

1. **Test Nút nhấn & Lắc MPU6050**:
   - Nhấn **GPIO9** để xoay vòng 4 mode (`MANUAL → PROXIMITY → MUSIC → EVENT`).
   - Ở mode `MANUAL`, nhấn **GPIO10 (1 lần)** hoặc **lắc Lightstick (MPU6050)** để đổi qua 5 màu preset; nhấn **GPIO10 (2 lần)** để bật/tắt đèn.
2. **Test Music Sync (`MUSIC`)**:
   - Chuyển sang mode `MUSIC`: khi yên tĩnh (dưới `45 dB`) LED tắt; khi phát nhạc dải 16 LED chạy theo mức âm thanh và chớp màu theo nhịp Beat.
3. **Test BLE Proximity Sync (`PROXIMITY`)**:
   - Bật `PROXIMITY` trên 2–3 gậy: gậy bật `PROXIMITY` trước tự làm **Leader**. Đưa lại gần vượt ngưỡng (`-40 dBm` trong `0.5s`) → tự động ghép nhóm và đổi theo màu Leader. Lắc MPU6050 hoặc nhấn GPIO10 / chỉnh Hue trên Leader → các Follower đổi màu theo. Tách xa dưới `-60 dBm` quá `2s` → tự ngắt ghép.
4. **Test Sự kiện đồng bộ (`EVENT` + Organizer)**:
   - Mở màn hình **Organizer** trên app Lumina, nhập ID (`ORG2026`), chọn hiệu ứng + chuỗi nhiều màu + chu kỳ `T` giây rồi bấm **SEND EVENT SIGNAL**. Các gậy đang ở mode `EVENT` nhận gói MQTT đồng loạt và chạy đồng bộ; gậy đang ở mode khác giữ nguyên trạng thái và chỉ áp dụng khi chuyển sang `EVENT`.
5. **Test Offline, NVS, OTA & ESP Insights**:
   - Tắt Wi-Fi: nút `GPIO9`, `GPIO10`, MPU6050, `MANUAL`, `MUSIC`, `PROXIMITY` vẫn hoạt động bình thường.
   - Rút nguồn cắm lại để kiểm tra khôi phục trạng thái từ NVS; tăng `PROJECT_VER` trong `lightstick/CMakeLists.txt` để test OTA qua RainMaker Dashboard; kiểm tra `min_heap`, `ble_pair_ok/fail`, `ble_last_rssi` trên ESP Insights Dashboard.
