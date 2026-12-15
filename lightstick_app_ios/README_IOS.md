# Lumina Lightstick — iOS App (Swift)

Bộ mã nguồn iOS viết bằng **Swift (UIKit, iOS 12+)** tương ứng 1:1 với các màn hình tùy chỉnh trong `device_firmware/lightstick_app` (Android), thiết kế để tích hợp trực tiếp vào project `phone_app/app_ios/ESPRainMaker` (hoặc bản `esp-rainmaker-ios` mới nhất từ GitHub).

## 1. Các file đã tạo
- `LightstickViews.swift`: `LightstickPreviewView` (mô phỏng gậy phát sáng), `HuePickerView` (thanh chọn Hue 0–359°), `LightstickStyle` (màu sắc, helper hex).
- `LightstickMqttClient.swift`: Client MQTT 3.1.1 thuần TCP dùng `Network.framework` (`NWConnection`, có sẵn từ iOS 12+, **không cần cài thêm CocoaPod ngoài**) để publish gói QoS 1 tới `broker.emqx.io:1883` (`lightstick/event/v1/broadcast`).
- `LightstickControlViewController.swift`: Màn hình điều khiển Lightstick đầy đủ:
  - Header: Tên thiết bị, trạng thái kết nối (`Local WLAN` / `Online` / `Offline`), badge pin `🔋 XX%` đổi màu theo ngưỡng `<15%` / `<30%`, menu **Device Info (OTA / Share)** và **Raw Parameters**.
  - `Power`, `Brightness` (0–100%), 4 chế độ `EVENT`, `PROXIMITY`, `MANUAL`, `MUSIC`.
  - **Manual**: 6 màu nhanh, `HuePickerView`, `Saturation`, công tắc **Shake to change color** (`shake_enabled`).
  - **Proximity**: công tắc `proximity_enabled`, thanh trượt `RSSI threshold` (-95..-30 dBm), màu Leader.
  - Tự đồng bộ lại mỗi 7 giây qua `NetworkManager.shared.getDeviceParam` với khóa chống giật UI `2.5s` sau thao tác người dùng.
- `OrganizerEventViewController.swift`: Màn hình Ban tổ chức phát lệnh `EVENT` hàng loạt (4 scene `Solid`/`Breathe`/`Rainbow`/`Pulse`, chế độ Single/Sequence tối đa 8 màu, Duration 1–30s, publish JSON qua `LightstickMqttClient`).

## 2. Cách tích hợp vào Xcode (trên macOS)
1. Mở `phone_app/app_ios/ESPRainMaker` -> chạy `pod install` -> mở **`ESPRainMaker.xcworkspace`** bằng Xcode.
2. Kéo 4 file `.swift` trong thư mục `lightstick_app_ios/` vào nhóm `ESPRainMaker` trong Xcode (chọn *Copy items if needed*, target `ESPRainMaker`).
3. Mở `ESPRainMaker/Interface/Devices/DevicesViewController.swift`:
   - Trong `didSelectDevice(device: Device)`, thay đoạn push `DeviceTraitListViewController` thành:
     ```swift
     func didSelectDevice(device: Device) {
         Utility.hideLoader(view: view)
         if LightstickControlViewController.isLightstickDevice(device) {
             let vc = LightstickControlViewController()
             vc.device = device
             navigationController?.pushViewController(vc, animated: true)
             return
         }
         let deviceTraitsVC = controlStoryBoard.instantiateViewController(withIdentifier: Constants.deviceTraitListVCIdentifier) as! DeviceTraitListViewController
         deviceTraitsVC.device = device
         navigationController?.pushViewController(deviceTraitsVC, animated: true)
     }
     ```
   - Thêm nút mở **Organizer** (ví dụ nút ở góc trên hoặc trong `viewDidLoad()` của `DevicesViewController.swift`):
     ```swift
     @objc private func openOrganizerTapped() {
         let vc = OrganizerEventViewController()
         navigationController?.pushViewController(vc, animated: true)
     }
     ```
4. Build & chạy trên iPhone thật bằng Xcode.

> **Lưu ý:** Bản `phone_app/app_ios/ESPRainMaker` có sẵn trong repo là phiên bản cũ. Nếu gặp lỗi provisioning Challenge-Response giống bản Android cũ trước đây, hãy clone `espressif/esp-rainmaker-ios` bản mới nhất trên GitHub rồi kéo 4 file `.swift` này vào tương tự.
