# TỔNG HỢP KỸ THUẬT DỰ ÁN: SMART INTERACTIVE LIGHTSTICK (ESP32-C3)

Tài liệu này tổng hợp đầy đủ kiến trúc phần cứng, sơ đồ chân, kiến trúc FreeRTOS (Task, Mutex, ISR/Event), các công nghệ kế thừa từ 7 dự án ESP32-C3, ứng dụng Android **Lumina** (`lightstick_app`), và hướng dẫn kiểm thử để phục vụ viết báo cáo đồ án cuối kỳ.

---

## 1. Tổng quan hệ thống

Hệ thống gồm các thiết bị **Smart Lightstick ESP32-C3** và **01 ứng dụng Android Lumina** (tùy biến từ ESP RainMaker Android, tích hợp 2 vai trò **User** và **Organizer** trong cùng một ứng dụng):

- **Firmware thiết bị**: `device_firmware/lightstick` (ESP-IDF v5.5.1 + ESP RainMaker + NimBLE + MQTT Event Broadcast + Power Management + ESP Insights + OTA).
- **Ứng dụng di động**: `device_firmware/lightstick_app` (tên ứng dụng: **Lumina**, giao diện chuyên biệt cho Lightstick, bảng phát sự kiện Organizer và màn hình Device Info hiển thị Raw Parameters).
- **Kênh giao tiếp**:
  - **RainMaker Cloud (MQTT TLS) & Local Control (mDNS + HTTP Security 1)**: Điều khiển thiết bị cá nhân, cấu hình, đồng bộ trạng thái và cập nhật OTA.
  - **Public Event Broadcast (`mqtt://broker.emqx.io:1883`)**: Ban tổ chức (Organizer) phát lệnh sự kiện đồng loạt tới tất cả Lightstick đang ở chế độ `EVENT`, kèm `start_epoch_ms` để đồng bộ nhịp chuyển màu.
  - **BLE Advertising & Passive Scanning (NimBLE)**: Giao tiếp trực tiếp giữa các gậy trong chế độ `PROXIMITY` (hoạt động độc lập không cần Wi-Fi/Internet).
  - **ESP Insights**: Thu thập log lỗi/sự kiện, biến chẩn đoán và chỉ số heap/Wi-Fi/PM/BLE định kỳ.

---

## 2. Sơ đồ chân kết nối (ESP32-C3)

Các chân GPIO mặc định được khai báo trong `lightstick/main/Kconfig.projbuild` (có thể chỉnh qua `idf.py menuconfig` → *Smart Lightstick Configuration*):

| Tín hiệu | Chân ESP32-C3 | Linh kiện kết nối | Ghi chú kỹ thuật |
| :--- | :--- | :--- | :--- |
| **WS2812 DATA** | **GPIO8** *(mặc định)* | Dải **16 LED** WS2812B (`CONFIG_LIGHTSTICK_LED_COUNT = 16`) | Dữ liệu điều khiển qua RMT (`espressif/led_strip`) |
| **I2S BCLK (SCK)** | **GPIO4** | Micro INMP441 (`SCK`) | Xung clock I2S |
| **I2S WS (LRCLK)** | **GPIO5** | Micro INMP441 (`WS`) | Chọn kênh trái (`L/R` nối `GND`) |
| **I2S DIN (SD)** | **GPIO6** | Micro INMP441 (`SD`) | Dữ liệu âm thanh PCM 32-bit, 16 kHz |
| **I2C SDA** | **GPIO1** | Cảm biến MPU6050 (`SDA`) | Internal pull-up, 400 kHz, tự dò địa chỉ `0x68` / `0x69` |
| **I2C SCL** | **GPIO0** | Cảm biến MPU6050 (`SCL`) | Đọc gia tốc 3 trục ở 25 Hz (lắc đổi màu & bất động ngủ) |
| **Nút Mode / Reset / Wake** | **GPIO9** | Nút `BOOT` (tích cực mức 0) | **1x**: đổi vòng 4 mode (`MANUAL → PROXIMITY → MUSIC → EVENT`)<br>**Giữ 3s**: Reset Wi-Fi<br>**Giữ 10s**: Factory Reset<br>**Ngủ**: Đánh thức từ Light Sleep |
| **Nút Action** | **GPIO10** | Nút nhấn ngoài (tích cực mức 0) | **1x**: Đổi vòng 5 màu preset ở `MANUAL` / `PROXIMITY` (Leader phát cho Follower); bật/tắt nguồn ở `MUSIC` / `EVENT`<br>**2x**: Bật/tắt nguồn đèn (`Power`) ở mọi mode |
| **Nguồn Logic** | `3V3` / `GND` | Cấp cho INMP441 & MPU6050 | Chung `GND` với nguồn LED 5V |
| **Nguồn LED** | `5V` / `GND` | Nguồn 5V / USB | Giới hạn độ sáng an toàn tối đa `35%` (`CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT`) |

---

## 3. Kiến trúc FreeRTOS: Task, Mutex/Semaphore & ISR/Event

### 3.1. Danh sách các FreeRTOS Task

| Tên Task | Stack (bytes) | Priority | File khởi tạo | Nhiệm vụ |
| :--- | :--- | :--- | :--- | :--- |
| **`main`** (`app_main`) | Mặc định IDF | `1` | `app_main.c` | Khởi tạo phần cứng, Wi-Fi/RainMaker, xác nhận OTA; lặp mỗi 10s in log heap/mode và mỗi 60s gửi báo cáo ESP Insights. |
| **`led_render`** | `3072` | `4` | `led_strip_driver.c` | Render khung hình 16 LED WS2812 qua RMT ở tốc độ **~30 FPS** (33 ms/frame) cho mọi hiệu ứng và chuỗi màu Event. |
| **`audio_i2s`** | `3072` | `3` | `audio_i2s.c` | Đọc I2S DMA từ micro INMP441 (`16 kHz`, `256 mẫu`), tính RMS/dB/Beat; tự ngủ khi không ở mode `MUSIC`. |
| **`mpu_shake`** | `2560` | `3` | `mpu6050_shake.c` | Đọc gia tốc 3 trục từ MPU6050 ở **25 Hz** (40 ms): phát hiện lắc đổi màu và đếm thời gian bất động (60s) để vào Light Sleep. |
| **`prox_wdg`** | `3072` | `3` | `ble_proximity.c` | Watchdog BLE Proximity (200 ms): kiểm tra timeout `PROPOSE`, mất tín hiệu peer (`stale`) và chuyển callback ra ngoài task NimBLE. |
| **`nimble_host`** | `3072` *(sdkconfig)* | Cao | `ble_proximity.c` | Chạy NimBLE host stack (`nimble_port_freertos_init`) để quảng bá & quét beacon BLE. |
| **Task nền SDK** | Hệ thống | Hệ thống | ESP-IDF / RainMaker | `wifi`, `tiT` (LwIP), `rmaker_queue`, `mqtt_task` (AWS RainMaker & EMQX), `httpd` (Local Control), `esp_insights`, `Tmr Svc`. |

### 3.2. Mutex, Semaphore & Cơ chế đồng bộ

- **`s_mutex`** (`xSemaphoreCreateMutex()` trong `mode_manager.c`): Bảo vệ toàn bộ trạng thái dùng chung (`s_cfg`, `s_prox_paired`, `s_sleeping`) tránh race condition khi nhiều task (`main`, `mpu_shake`, `audio_i2s`, `prox_wdg`, `iot_button`, `mqtt_task`) cùng đọc/ghi.
- **`s_state_mutex`** (`xSemaphoreCreateMutex()` trong `led_strip_driver.c`): Bảo vệ buffer trạng thái `s_state` giữa task `led_render` (đọc 30 FPS) và `mode_manager` / `audio_i2s` (ghi).
- **Deferred Notification Flags** (`s_notify_pair_pending`, `s_notify_insight_pending` trong `ble_proximity.c`): Tách việc ghi NVS / publish MQTT ra khỏi `nimble_host` sang `prox_wdg` để không block hoặc tràn stack BLE.

### 3.3. Ngắt (ISR), Timer & Event Loop

- **Ngắt phần cứng RMT & I2S DMA**: Driver `led_strip` (RMT TX) và `i2s_std` (I2S RX DMA) dùng ISR nội bộ để truyền/nhận dữ liệu tốc độ cao mà không chiếm CPU.
- **Ngắt đánh thức Light Sleep (`GPIO_INTR_LOW_LEVEL`)** trên `GPIO9` (`app_pm.c`): Dùng `gpio_wakeup_enable()` và `esp_sleep_enable_gpio_wakeup()` để đánh thức chip khi người dùng nhấn nút `GPIO9`.
- **Button Timer (`iot_button`)**: Chống dội (debounce) và phân biệt `SINGLE_CLICK`, `DOUBLE_CLICK`, `LONG_PRESS` (3s / 10s) cho `GPIO9` và `GPIO10`.
- **ESP Event Loop (`app_main.c`)**: Lắng nghe `IP_EVENT_STA_GOT_IP` và `RMAKER_MQTT_EVENT_CONNECTED` để khởi động `insights_adapter`, `event_broadcast` và cấp phép `ble_proximity`.

---

## 4. Các tính năng kế thừa từ 7 dự án ESP32-C3

| Nguồn từ sách ESP32-C3 | Thành phần trong dự án Lightstick |
| :--- | :--- |
| **1–2. LED & Button** | Điều khiển 16 LED WS2812 qua RMT (`led_strip_driver.c`), giới hạn dòng 35%, nút nhấn đa năng `GPIO9` & `GPIO10` (`iot_button`). |
| **3. NVS & Flash Partitions** | Lưu cấu hình bền vững qua NVS (`settings_store.c`); phân vùng 4 MB gồm `sec_cert`, `nvs`, `otadata`, `ota_0`/`ota_1` (1920 KB x2), `fctry`, `coredump` (`partitions.csv`). |
| **4. BLE Provisioning** | Quét QR BLE (`app_wifi.c`), giữ tài nguyên BLE sau khi provision để dùng cho `ble_proximity`, timeout 15s khi mất Wi-Fi để chạy offline. |
| **5. RainMaker & Local Control** | Điều khiển Cloud (AWS MQTT TLS) + nội mạng LAN (`mDNS + HTTP Security 1`), hỗ trợ **Timezone (SNTP)**, **Schedule**, **Scenes** (`rainmaker_adapter.c`). |
| **6. Project Optimize (`6_project_optimize`)** | Tối ưu `-Os`, tinh chỉnh DRAM Wi-Fi/NimBLE, Wi-Fi/BLE Software Coexistence, **DFS (10–80 MHz) + Tickless Idle**, và **Auto Light Sleep sau 60s không chuyển động** (tắt LED/Wi-Fi/BLE, đánh thức bằng `GPIO9`). |
| **OTA & Rollback** | `esp_rmaker_ota_enable(..., OTA_USING_TOPICS)` + `esp_ota_mark_app_valid_cancel_rollback()` trong `app_main.c` để tự quay về bản cũ nếu firmware mới lỗi. |
| **7. ESP Insights (`7_insights`)** | Theo dõi `min_heap`, `wifi_rssi`, `control_mode`, `active_color`, `ble_pair_ok/fail`, `ble_last_rssi`, `pm_mode`, `cpu_freq_mhz` và log lỗi/coredump lên Dashboard (`insights_adapter.c`). |

---

## 5. Kiến trúc các module Firmware (`lightstick/main/`)

| Module | File chính | Chức năng chi tiết |
| :--- | :--- | :--- |
| **Main & Boot** | `app_main.c` | Khởi tạo toàn bộ ngoại vi/module, xác nhận OTA, đăng ký nút nhấn & event loop, báo cáo ESP Insights mỗi 60s. |
| **Mode Manager** | `mode_manager.c` | Phân xử 4 chế độ (`MANUAL`, `PROXIMITY`, `MUSIC`, `EVENT`), tách riêng màu từng chế độ, cache lệnh Event, xử lý nút `GPIO10`, lắc `MPU6050` và trạng thái ngủ `s_sleeping`. |
| **LED Driver** | `led_strip_driver.c` | Render ~30 FPS cho `SOLID`, `BREATHE`, `RAINBOW`, `PULSE`, `PROXIMITY_SEARCH/PAIRED`, `MUSIC_SYNC`, và **chuỗi màu hẹn giờ** (`sequence_colors`, `sequence_interval_ms`, `sequence_start_ms`). |
| **BLE Proximity** | `ble_proximity.c` | Lọc EMA RSSI, hysteresis vào (`>= -40 dBm`, 0.5s) / thoát (`< -60 dBm`, 2s, cooldown 3s). Bầu **Leader** theo gậy vào `PROXIMITY` trước (`prox_age_100ms`), bù lệch anten 5 dB cho Follower nhận `PROPOSE`, hỗ trợ nhiều gậy gia nhập nhóm `PAIRED` và nhận màu từ Leader. |
| **Audio I2S** | `audio_i2s.c` | Đọc INMP441 (`16 kHz`, `256 mẫu`), khử DC, ngưỡng im lặng `SILENCE_DB = 45.0`, thích nghi `floor_db`/`peak_db`, phát hiện Beat (`BEAT_RATIO = 1.6`, `BEAT_GAP_MS = 250`). |
| **MPU6050 Shake & Sleep** | `mpu6050_shake.c` | Đọc I2C `±8g` (25 Hz). Phát hiện lắc (`delta > 0.80g` hoặc `mag > 1.75g`, cooldown `700 ms`) để xoay vòng 5 màu preset; đếm bất động (`delta <= 0.12g` trong `60s`) để gọi `app_pm_enter_light_sleep()`. |
| **Power Management** | `app_pm.c` | DFS (10–80 MHz) + Tickless Idle, quản lý APB lock, và hàm `app_pm_enter_light_sleep()` (tắt LED/I2S/BLE/Wi-Fi, ngủ Light Sleep, đánh thức bằng `GPIO9` và chờ nhả nút tránh nhảy mode). |
| **Event Broadcast** | `event_broadcast.c` | Kết nối `mqtt://broker.emqx.io:1883`, nhận JSON (`rev`, `scene`, `interval_ms`, `start_epoch_ms`, `colors[]` tối đa 8 màu) trên topic `lightstick/event/v1/broadcast`. |

---

## 6. Ứng dụng Android Lumina (`lightstick_app`)

- **File APK debug**: `device_firmware/lightstick_app/app/build/outputs/apk/debug/app-debug.apk`
- **Các màn hình & cải tiến chính**:
  - **Splash / Consent / Login**: Thay toàn bộ logo & tên thương hiệu sang **Lumina — Smart Interactive Lightstick**.
  - **Trang chủ (`EspMainActivity` & `DevicesFragment`)**: Hiển thị danh sách thiết bị, trạng thái Local LAN / RainMaker Cloud, nút nổi **Organizer** mở hộp thoại xác thực (`dialog_organizer_auth.xml`, mã `ORG2026`).
  - **Điều khiển Lightstick (`LightstickControlActivity`)**: Chuyển 4 mode (`Manual`, `Proximity`, `Music`, `Event`), Power, Brightness, bảng chọn màu + Hue/Saturation, thanh chỉnh ngưỡng RSSI. Áp dụng **Optimistic UI + Lock 2.5s** để giao diện chuyển mượt mà, không bị giật ngược về trạng thái cũ khi polling Cloud.
  - **Bảng Ban tổ chức (`OrganizerEventActivity`)**: Chọn hiệu ứng (`Solid`, `Breathe`, `Rainbow`, `Pulse`), **Single Color** hoặc **Color Sequence** (tối đa 8 màu kèm chu kỳ `T` giây), gửi gói đồng bộ qua `broker.emqx.io`.
  - **Device Info (`NodeDetailsActivity`)**: Giao diện card mới hiển thị tên/trạng thái thiết bị, thông tin Node RainMaker (Node ID, FW, Timezone, Share, Remove) và khung **Raw Parameters** kèm nút **Copy**.

---

## 7. Hướng dẫn kịch bản kiểm thử cho báo cáo

1. **Test Nút nhấn & Lắc MPU6050**: Nhấn **GPIO9** chuyển vòng 4 mode. Ở `MANUAL`, nhấn **GPIO10 (1x)** hoặc **lắc MPU6050** để xoay vòng 5 màu preset; nhấn **GPIO10 (2x)** để bật/tắt LED.
2. **Test Auto Light Sleep & Wakeup**: Để gậy đứng yên hoàn toàn quá **60 giây** → LED tự tắt và chip vào Light Sleep. Nhấn **GPIO9** → mạch thức dậy, khôi phục đúng mode/màu trước khi ngủ và tự kết nối lại Wi-Fi (không bị nhảy nhầm mode).
3. **Test Music Sync (`MUSIC`)**: Để yên tĩnh (`< 45 dB`) LED tắt; phát nhạc dải 16 LED chạy theo mức âm thanh và chớp đổi màu theo nhịp Beat.
4. **Test BLE Proximity Sync (`PROXIMITY`)**: Bật `PROXIMITY` trên 2–3 gậy (gậy bật trước làm **Leader**). Đưa lại gần vượt `-40 dBm` trong `0.5s` → tự ghép nhóm; đổi màu trên app/GPIO10/lắc MPU6050 ở Leader → Follower đổi màu theo. Tách xa `< -60 dBm` quá `2s` → tự ngắt.
5. **Test Sự kiện đồng bộ (`EVENT` + Organizer)**: Vào **Organizer** trên app Lumina (mã `ORG2026`), chọn hiệu ứng + chuỗi nhiều màu + chu kỳ `T` giây → bấm **SEND EVENT SIGNAL**. Các gậy ở mode `EVENT` đổi màu đồng bộ; gậy ở mode khác tự cache và áp dụng khi chuyển sang `EVENT`.
6. **Test Offline, NVS, OTA & ESP Insights**: Tắt Wi-Fi để kiểm chứng `MANUAL`/`MUSIC`/`PROXIMITY` vẫn chạy offline; rút nguồn cắm lại kiểm tra NVS; tăng `PROJECT_VER` trong `lightstick/CMakeLists.txt` để test OTA; kiểm tra đồ thị `min_heap`, `pm_mode`, `ble_pair_ok/fail` trên ESP Insights Dashboard.
