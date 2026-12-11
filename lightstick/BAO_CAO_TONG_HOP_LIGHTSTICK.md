# TỔNG HỢP KỸ THUẬT DỰ ÁN: SMART INTERACTIVE LIGHTSTICK (ESP32-C3)

Tài liệu này tổng hợp kiến trúc phần cứng, sơ đồ chân, cấu trúc firmware ESP-IDF (`lightstick`), ứng dụng Android tùy biến (`lightstick_app`), và hướng dẫn kiểm thử để phục vụ viết báo cáo đồ án cuối kỳ.

---

## 1. Tổng quan hệ thống

Hệ thống gồm **02 thiết bị Lightstick ESP32-C3** và **01 ứng dụng Android ESP RainMaker tùy biến** (hỗ trợ 2 vai trò **User** và **Organizer** trong cùng 1 ứng dụng):

- **Firmware thiết bị**: `device_firmware/lightstick` (nền tảng ESP-IDF v5.5.1 + ESP RainMaker + NimBLE + ESP Insights + OTA).
- **Ứng dụng di động**: `device_firmware/lightstick_app` (phát triển từ mã nguồn ESP RainMaker Android, bổ sung màn hình điều khiển Lightstick chuyên dụng và phân quyền Organizer).
- **Giao tiếp**:
  - **RainMaker Cloud (MQTT TLS) & Local Control (mDNS + HTTP Security 1)**: Điều khiển từ xa, điều khiển mạng LAN khi mất Internet, đồng bộ trạng thái và cập nhật OTA.
  - **BLE Advertising & Passive Scanning (NimBLE)**: Giao tiếp trực tiếp giữa 2 gậy trong chế độ `PROXIMITY` (không phụ thuộc Wi-Fi/Internet).
  - **ESP Insights**: Thu thập log lỗi/sự kiện, biến chẩn đoán và chỉ số heap/Wi-Fi.

---

## 2. Sơ đồ chân kết nối (ESP32-C3)

Các chân GPIO mặc định được khai báo trong `lightstick/main/Kconfig.projbuild` (có thể chỉnh sửa qua `idf.py menuconfig` → *Smart Lightstick Configuration*):

| Tín hiệu | Chân ESP32-C3 | Linh kiện kết nối | Ghi chú kỹ thuật |
| :--- | :--- | :--- | :--- |
| **WS2812 DATA** | **GPIO8** *(mặc định)* | Dải 8 LED WS2812B (hoặc LED onboard) | Có thể đổi sang `GPIO10` qua buffer `74AHCT125` + trở `330 Ω` khi dùng dải LED ngoài |
| **I2S BCLK (SCK)** | **GPIO4** | Micro INMP441 (chân `SCK`) | Xung clock I2S |
| **I2S WS (LRCLK)** | **GPIO5** | Micro INMP441 (chân `WS`) | Chọn kênh trái (`L/R` nối `GND`) |
| **I2S DIN (SD)** | **GPIO6** | Micro INMP441 (chân `SD`) | Dữ liệu âm thanh PCM 32-bit, 16 kHz |
| **Nút nhấn Mode/Reset** | **GPIO9** | Nút `BOOT` trên DevKit (tích cực mức 0) | Nhấn 1 lần: đổi mode; đúp: bật/tắt Music/Power; giữ 3s: Wi-Fi Reset; giữ 10s: Factory Reset |
| **Nguồn Logic** | `3V3` / `GND` | Cấp cho INMP441 | Chung `GND` với nguồn LED 5V |
| **Nguồn LED** | `5V` / `GND` | Nguồn 5V ngoài + tụ lọc `470–1000 µF` | Firmware giới hạn độ sáng tối đa `35%` (`CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT`) để an toàn dòng USB |

---

## 3. Phân vùng Flash & Tối ưu bộ nhớ (`partitions.csv`, `sdkconfig.defaults`)

- **Flash**: 4 MB, sử dụng bảng phân vùng `lightstick/partitions.csv` (đồng bộ với `final_project`):
  - `sec_cert` (`0xd000`, 12 KB), `nvs` (`0x10000`, 24 KB), `otadata` (8 KB), `phy_init` (4 KB)
  - `ota_0` (`0x20000`, **1920 KB**) và `ota_1` (**1920 KB**): hỗ trợ cập nhật OTA song song và rollback (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`).
  - `fctry` (`0x3e0000`, 24 KB): lưu thông tin xác thực/ECDSA key của RainMaker.
  - `coredump` (`0x3e6000`, 64 KB): lưu core dump khi có sự cố cho ESP Insights.
- **Tối ưu biên dịch & RAM**:
  - Bật `-Os` (`CONFIG_COMPILER_OPTIMIZATION_SIZE=y`).
  - Tinh chỉnh DRAM Wi-Fi (`STATIC_RX=3`, `DYNAMIC_RX=8`, `DYNAMIC_TX=8`, tắt AMPDU) và NimBLE (`MAX_CONNECTIONS=1`, `ACL_BUF_COUNT=4`, `MSYS_1_BLOCK_COUNT=8`, `HOST_TASK_STACK_SIZE=3072`) để Wi-Fi TLS + Local Control + ESP Insights + BLE Proximity cùng hoạt động ổn định trên ESP32-C3.
  - Bật cơ chế **Wi-Fi/BLE Software Coexistence** (`CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`).

---

## 4. Kiến trúc phần mềm Firmware (`lightstick/main/`)

| Module | File chính | Chức năng đảm nhiệm |
| :--- | :--- | :--- |
| **Main & Boot** | `app_main.c` | Khởi tạo NVS, PM, LED, I2S, Mode Manager, Button, Wi-Fi/RainMaker; kiểm tra xác nhận ảnh OTA (`esp_ota_mark_app_valid_cancel_rollback`); khởi chạy BLE Proximity sau khi MQTT kết nối; báo cáo Insights định kỳ mỗi 60s. |
| **Mode Manager** | `mode_manager.c` | Bộ phân xử trung tâm cho 3 chế độ `EVENT` / `PROXIMITY` / `MANUAL`. Tách riêng dữ liệu `event_color`, `personal_color`, `proximity_color`; không cho phép ghi đè LED sai mode; cache lệnh Event khi đang ở Manual/Proximity. |
| **LED Driver** | `led_strip_driver.c` | Điều khiển WS2812 qua RMT (`espressif/led_strip`), task render ~30 FPS, hỗ trợ Solid, Breathe, Rainbow, Pulse, Proximity Search/Paired và Music Sync. |
| **BLE Proximity** | `ble_proximity.c` | NimBLE advertise & passive scan duty-cycle thấp (`itvl=200ms`, `window=50ms`). Lọc EMA RSSI, hysteresis vào/ra (`threshold` giữ 0.8s / `threshold - 10 dBm` giữ 2s, cooldown 3s). Bầu Leader theo `node_id` lớn hơn, bắt tay 2 chiều và **đồng bộ màu trực tiếp từ Leader → Follower** khi đang ghép đôi. |
| **Audio I2S** | `audio_i2s.c` | Đọc micro INMP441 (`16 kHz`, `256 mẫu`), khử DC offset, chuyển sang thang dB (`20*log10(rms+1)`), ngưỡng im lặng `SILENCE_DB = 45.0`, thích nghi `floor_db`/`peak_db`, và phát hiện Beat (`BEAT_RATIO = 1.6`, `BEAT_GAP_MS = 250`). Chỉ bật khi ở `MANUAL` + `MUSIC`. |
| **RainMaker Adapter** | `rainmaker_adapter.c` | Đăng ký thiết bị `Lightstick` với các tham số chuẩn + tùy biến; bật OTA (`OTA_USING_TOPICS`), Timezone, Schedule, Scenes và Local Control; chống publish trùng lặp. |
| **Settings Store** | `settings_store.c` | Lưu và phục hồi cấu hình qua NVS (`control_mode`, `power`, `brightness`, `personal_color`, `manual_effect`, `event_color`, `event_scene`, `event_rev`, `proximity_enabled`, `proximity_threshold`). |
| **Insights Adapter** | `insights_adapter.c` | Đăng ký custom variables (`control_mode`, `active_color`, `min_heap`, `ble_pair_ok`, `ble_pair_fail`, `ble_last_rssi`) và ghi nhận các event chẩn đoán. |
| **Power Management** | `app_pm.c` | Cấu hình DFS (10–80 MHz) + Tickless Idle, giữ/nhả APB lock theo trạng thái đèn. |
| **Wi-Fi Provisioning** | `components/app_wifi/app_wifi.c` | Giữ bộ nhớ BLE sau khi provisioning (`EVENT_HANDLER_NONE`) để `ble_proximity` dùng được; có timeout 15s khi đã provision để thiết bị vẫn chạy được các chế độ offline khi mất Wi-Fi. |

---

## 5. Tham số RainMaker & Phân quyền

| Tên tham số | Kiểu | Quyền trên App | Mô tả |
| :--- | :--- | :--- | :--- |
| `Power` | Bool | User | Bật / tắt đèn |
| `Brightness` | Int (0–100) | User | Độ sáng (firmware giới hạn an toàn tối đa 35%) |
| `Hue` / `Saturation` | Int (0–360 / 0–100) | User | Màu cá nhân (áp dụng ở `MANUAL`, hoặc Leader ở `PROXIMITY`) |
| `personal_color` | String (`#RRGGBB`) | User | Mã màu cá nhân dạng HEX |
| `control_mode` | String | User | Chuyển 3 chế độ: `EVENT`, `PROXIMITY`, `MANUAL` |
| `manual_effect` | String | User | Chọn hiệu ứng ở Manual: `STATIC` hoặc `MUSIC` |
| `proximity_enabled` | Bool | User | Bật / tắt ghép đôi BLE trong chế độ `PROXIMITY` |
| `proximity_threshold` | Int (-95..-30) | User | Ngưỡng RSSI vào ghép đôi (mặc định `-65 dBm`, thoát `< threshold - 10`) |
| `active_color` | String (`#RRGGBB`) | Chỉ đọc | Màu thực tế đèn đang hiển thị |
| `event_color` | String (`#RRGGBB`) | **Chỉ Organizer** | Màu sự kiện do Ban tổ chức phát |
| `event_scene` | Int (0–3) | **Chỉ Organizer** | `0`: Solid, `1`: Breathe, `2`: Rainbow, `3`: Pulse |
| `event_rev` | Int | **Chỉ Organizer** | Số phiên bản lệnh sự kiện |

---

## 6. Ứng dụng Android tùy biến (`lightstick_app`)

- **File APK debug**: `device_firmware/lightstick_app/app/build/outputs/apk/debug/app-debug.apk`
- **Các file chỉnh sửa chính**:
  - `LightstickControlActivity.java` & `activity_lightstick_control.xml`: Giao diện chuyên biệt cho Lightstick, tích hợp cả **User Mode** và **Organizer Mode** trong cùng một ứng dụng.
  - `EspDeviceAdapter.java` & `AndroidManifest.xml`: Tự động mở `LightstickControlActivity` khi chọn thiết bị Lightstick.
  - Module nội bộ `tickseekbar/` (tách từ mã nguồn GitHub để thay thế kho JCenter đã ngừng hoạt động).
- **Chức năng phân quyền trên App**:
  - **Chế độ Người dùng (mặc định)**: Hiển thị vòng tròn màu trực tiếp (`active_color`), trạng thái Local LAN / Cloud, công tắc Power, 3 nút chọn mode (`Sự kiện` / `Ghép gần` / `Thủ công`), bảng chỉnh màu Hue/Saturation/Brightness, hiệu ứng `Static`/`Music`, và thanh trượt ngưỡng RSSI Proximity. **Ẩn hoàn toàn** các nút chỉnh `event_color` / `event_scene`.
  - **Chế độ Ban tổ chức (Organizer)**: Bấm nút **Ban tổ chức** và xác thực bằng mã **Organizer ID** (`ORG2026` hoặc `2026`) để mở bảng điều khiển nhóm — liệt kê toàn bộ Lightstick trong tài khoản, chọn Event Scene (`Solid`, `Breathe`, `Rainbow`, `Pulse`), chọn màu sự kiện và nhấn **PHÁT TÍN HIỆU SỰ KIỆN (BROADCAST)** để gửi đồng loạt tới tất cả các gậy đã chọn.

---

## 7. Hướng dẫn kịch bản kiểm thử cho báo cáo

1. **Test 3 chế độ & Cache Event**: Để gậy A ở `EVENT`, gậy B ở `MANUAL`. Dùng Organizer Mode phát màu/scene mới → chỉ gậy A đổi, gậy B giữ màu cá nhân. Chuyển gậy B sang `EVENT` → gậy B lập tức áp dụng scene mới nhất đã cache.
2. **Test Music Sync**: Chuyển gậy sang `MANUAL` → `MUSIC`. Khi yên tĩnh (dưới `45 dB`) LED tắt hẳn; khi bật nhạc thanh LED chạy mượt theo mức dB và chớp màu theo nhịp Beat.
3. **Test BLE Proximity Sync**: Đặt cả 2 gậy sang `PROXIMITY`, theo dõi log `ble_prox: RSSI ... raw/ema`. Đưa lại gần vượt ngưỡng (mặc định `-65 dBm`) trong `0.8s` → 2 gậy ghép màu chung. Đổi màu `Hue` trên app của gậy `Leader` → gậy `Follower` tự đổi màu theo. Tách ra xa dưới ngưỡng thoát (`-75 dBm`) trong `2s` → tự ngắt ghép.
4. **Test Offline & Local Control**: Rút dây Internet của router Wi-Fi → App vẫn điều khiển được tức thì qua `Local LAN`. Tắt hẳn Wi-Fi → nút `BOOT (GPIO9)`, `MANUAL`/`MUSIC` và `PROXIMITY` vẫn hoạt động bình thường.
5. **Test NVS, OTA & ESP Insights**: Rút nguồn cắm lại để kiểm tra khôi phục mode/màu từ NVS; tăng `PROJECT_VER` trong `lightstick/CMakeLists.txt` (`1.0.0` → `1.0.1`) để test OTA qua RainMaker Dashboard; kiểm tra đồ thị `min_heap`, `ble_pair_ok/fail`, `ble_last_rssi` và các event trên ESP Insights Dashboard.
