# auto-ota

Firmware mẫu cho **ESP32-S3** hỗ trợ tự động kiểm tra và cập nhật phần mềm qua mạng (HTTPS OTA) trực tiếp từ **GitHub Releases**. Chỉ cần nạp qua cáp USB một lần đầu, các lần sau chỉ cần cập nhật code và phát hành bản mới lên GitHub, thiết bị sẽ tự tải về và khởi động lại vào phiên bản mới.

---

## Mục lục

- [1. Tính năng chính](#1-tính-năng-chính)
- [2. Phần cứng & Phân vùng Flash](#2-phần-cứng--phân-vùng-flash)
- [3. Cấu trúc thư mục](#3-cấu-trúc-thư-muc)
- [4. Cơ chế hoạt động](#4-cơ-chế-hoạt-động)
- [5. Cài đặt môi trường & Nạp lần đầu](#5-cài-đặt-môi-trường--nạp-lần-đầu)
- [6. Cấu hình Wi-Fi & Lệnh Serial Monitor](#6-cấu-hình-wi-fi--lệnh-serial-monitor)
- [7. Quy trình phát hành bản cập nhật lên GitHub](#7-quy-trình-phát-hành-bản-cập-nhật-lên-github)
- [8. Kịch bản test thực tế từ v1.0.0 lên v1.0.1](#8-kịch-bản-test-thực-tế-từ-v100-lên-v101)
- [9. Xử lý sự cố thường gặp](#9-xử-lý-sự-cố-thường-gặp)
- [10. Lưu ý khi dùng cho sản phẩm thực tế](#10-lưu-ý-khi-dùng-cho-sản-phẩm-thực-tế)

---

## 1. Tính năng chính

- **Tự động kiểm tra bản mới từ GitHub Releases**: Kiểm tra định kỳ (mặc định mỗi 60 giây để tiện test, có thể chỉnh trong `config.h`) thông qua endpoint `releases/latest/download/manifest.json`.
- **Không đụng giới hạn API GitHub**: Không gọi `api.github.com` (vốn giới hạn 60 request/giờ cho client không có token), mà đi thẳng qua đường dẫn `releases/latest/download/...` với cơ chế follow redirect `302`.
- **So sánh phiên bản theo SemVer (`major.minor.patch`)**: Chỉ tải và nạp khi `remoteVersion > FW_VERSION`, tránh nạp lặp lại hoặc hạ phiên bản ngoài ý muốn.
- **Dual OTA Partition (`app0` / `app1`)**: Tải firmware vào phân vùng dự phòng, kiểm tra toàn vẹn trước khi đổi cờ boot; nếu lỗi ghi hoặc mất mạng giữa chừng, thiết bị vẫn chạy bình thường trên phân vùng cũ.
- **Cấu hình Wi-Fi không cần sửa code**: Hỗ trợ lưu Wi-Fi vào NVS (`Preferences`), tự bật SoftAP Captive Portal (`ESP32S3-AutoOTA` tại `192.168.4.1`) khi chưa có Wi-Fi, kèm CLI qua Serial (`115200 baud`).
- **Đóng gói phát hành nhanh**: Có sẵn script `release.ps1` (build local + đẩy GitHub Release bằng `gh`) và workflow mẫu `docs/ota-release.yml` cho GitHub Actions.

---

## 2. Phần cứng & Phân vùng Flash

### Thông số phần cứng tham chiếu

- **MCU**: ESP32-S3 (QFN56, Dual Core 240MHz)
- **Flash**: 16MB Quad SPI (`3.3V`)
- **PSRAM**: 8MB (`N16R8`)
- **Chip USB-UART**: WCH **CH343** (`VID_1A86&PID_55D3`) — driver `ch343ser.inf`
- **LED trạng thái**: RGB WS2812 onboard trên chân `GPIO48` (có thể đổi trong `config.h` nếu board dùng `GPIO38`)

### Bảng phân vùng (`app3M_fat9M_16MB`)

| Tên | Type | SubType | Offset | Dung lượng | Mục đích |
|---|---|---|---|---|---|
| `nvs` | data | nvs | `0x9000` | 20 KB | Lưu SSID/Password Wi-Fi (`Preferences`) |
| `otadata` | data | ota | `0xe000` | 8 KB | Lưu trạng thái phân vùng boot hiện tại |
| `app0` | app | ota_0 | `0x10000` | 3 MB | Khe firmware A |
| `app1` | app | ota_1 | `0x310000` | 3 MB | Khe firmware B |
| `ffat` | data | fat | `0x610000` | ~9.9 MB | Lưu trữ FATFS (nếu cần dùng thêm) |
| `coredump` | data | coredump | `0xFF0000` | 64 KB | Lưu crash dump |

FQBN biên dịch tương ứng trên `arduino-cli`:

```text
esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB
```

---

## 3. Cấu trúc thư mục

```text
auto-ota/
├── auto-ota.ino          # Vòng lặp chính, nháy LED trạng thái, xử lý lệnh Serial
├── config.h              # Cấu hình repo GitHub, chu kỳ check OTA, chân & màu LED
├── version.h             # Khai báo FW_VERSION (nguồn chuẩn cho cả code & release)
├── ota_updater.h         # Logic tải manifest.json, so sánh semver, tải & flash OTA
├── wifi_portal.h         # Quản lý Wi-Fi trong NVS + SoftAP Captive Portal 192.168.4.1
├── release.ps1           # Script PowerShell build local và tạo GitHub Release
├── docs/
│   └── ota-release.yml   # Mẫu GitHub Actions tự build & release khi push lên main
├── .gitignore
└── README.md
```

---

## 4. Cơ chế hoạt động

```text
[Khởi động ESP32-S3]
        │
        ▼
[Đọc Wi-Fi từ NVS (Preferences)]
        │
        ├── Không có / Kết nối thất bại (15s) ──► [Bật SoftAP: ESP32S3-AutoOTA]
        │                                          Web cấu hình tại http://192.168.4.1
        │                                          (hoặc nhập qua Serial: wifi <ssid> <pass>)
        ▼
[Đã kết nối Wi-Fi]
        │
        ▼
[GET https://github.com/<owner>/<repo>/releases/latest/download/manifest.json]
        │  (Follow HTTP 302 redirect tới release-assets.githubusercontent.com)
        ▼
[So sánh remoteVersion với FW_VERSION trong version.h]
        │
        ├── remoteVersion <= FW_VERSION ──► Chạy ứng dụng bình thường, lặp lại sau 60s
        │
        └── remoteVersion >  FW_VERSION ──► Tải firmware.bin từ bin_url
                                            Ghi vào phân vùng OTA còn lại (app0 <-> app1)
                                            Đổi boot flag & ESP.restart()
```

### Định dạng `manifest.json` trên GitHub Release

Mỗi bản Release trên GitHub cần đính kèm tối thiểu 2 asset: `firmware.bin` và `manifest.json`:

```json
{
  "version": "1.0.1",
  "tag": "v1.0.1",
  "bin_url": "https://github.com/trandat09062003/auto-ota/releases/download/v1.0.1/firmware.bin",
  "commit": "..."
}
```

Firmware tự đọc trực tiếp hai trường `"version"` và `"bin_url"` nên không phụ thuộc thư viện JSON bên ngoài, giảm lỗi thiếu thư viện khi build trên máy khác hoặc CI.

---

## 5. Cài đặt môi trường & Nạp lần đầu

### Yêu cầu phần mềm

- `arduino-cli` hoặc **Arduino IDE 2.x**
- Core **ESP32 by Espressif Systems** phiên bản `3.3.11` (hoặc tương đương hỗ trợ `rgbLedWrite`)
- `git` và `gh` (GitHub CLI, đã đăng nhập tài khoản có quyền push/release)
- Driver USB-UART trên Windows:
  - Với board ESP32-S3 dùng **CH343**: cài `ch343ser` (bản mới của WCH, ví dụ `2.1.2025.7`).
  - Với board dùng **CH340**: nên dùng đúng driver WCH mới nhất phù hợp với chip trên mạch; tránh cài lẫn các bản cũ không tương thích Windows 11.

### Biên dịch và nạp bằng `arduino-cli`

```powershell
# 1. Biên dịch
arduino-cli compile `
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" `
  --output-dir build .

# 2. Nạp vào cổng COM (thay COM18 bằng cổng thực tế của máy)
arduino-cli upload `
  -p COM18 `
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" `
  --input-dir build/esp32.esp32.esp32s3
```

### Nếu nạp bằng Arduino IDE

Mở `auto-ota.ino`, vào menu **Tools** và chọn:
- **Board**: `ESP32S3 Dev Module`
- **Flash Size**: `16MB (128Mb)`
- **Partition Scheme**: `16M Flash (3MB APP/9.9MB FATFS)`
- **Upload Speed**: `921600`
- **Port**: chọn đúng cổng COM của CH343/CH340 rồi bấm **Upload**.

---

## 6. Cấu hình Wi-Fi & Lệnh Serial Monitor

Mở Serial Monitor ở tốc độ **`115200 baud`** (Line ending: `Newline` hoặc `Both NL & CR`).

### Thiết lập Wi-Fi qua Web Portal

1. Khi chưa có Wi-Fi, ESP32-S3 phát mạng **`ESP32S3-AutoOTA`** (không mật khẩu).
2. Kết nối điện thoại hoặc máy tính vào mạng này.
3. Truy cập `http://192.168.4.1`, chọn tên Wi-Fi trong danh sách quét được, nhập mật khẩu rồi nhấn **Luu & Ket noi**.
4. Thông tin được lưu vào NVS và tự động giữ lại sau các lần cập nhật OTA về sau.

### Danh sách lệnh qua Serial

| Lệnh | Mô tả |
|---|---|
| `status` hoặc `help` | In phiên bản hiện tại, phân vùng đang chạy (`app0`/`app1`), IP Wi-Fi, MAC, Free Heap |
| `wifi <ssid> <pass>` | Lưu SSID/Password vào NVS, kết nối ngay và kiểm tra OTA |
| `check` | Ép kiểm tra & tải cập nhật từ GitHub ngay lập tức |
| `clearwifi` | Xóa thông tin Wi-Fi trong NVS và bật lại AP `ESP32S3-AutoOTA` |
| `reboot` | Khởi động lại ESP32-S3 |

---

## 7. Quy trình phát hành bản cập nhật lên GitHub

### Cách 1: Phát hành trực tiếp từ máy bằng `release.ps1` (nhanh nhất)

Script `release.ps1` tự đọc `FW_VERSION` từ `version.h`, biên dịch `.bin`, tạo `dist/manifest.json` và gọi `gh release create` để đăng bản mới lên GitHub.

```powershell
# Tạo release mới theo FW_VERSION hiện tại trong version.h
.\release.ps1

# Hoặc ghi đè lại file .bin/manifest.json nếu tag đó đã tồn tại trên GitHub
.\release.ps1 -Force
```

### Cách 2: Tự động build bằng GitHub Actions

Mẫu workflow nằm ở `docs/ota-release.yml`. Nếu muốn mỗi lần `git push` lên nhánh `main` là GitHub tự biên dịch và tạo Release:

1. Cấp quyền `workflow` cho GitHub CLI (chỉ làm một lần):
   ```powershell
   gh auth refresh -h github.com -s workflow
   ```
2. Tạo thư mục `.github/workflows` và chép file mẫu vào:
   ```powershell
   New-Item -ItemType Directory -Force -Path .github\workflows
   Copy-Item docs\ota-release.yml .github\workflows\ota-release.yml
   ```
3. Commit và push lên `main`:
   ```powershell
   git add .github/workflows/ota-release.yml
   git commit -m "Enable GitHub Actions OTA release workflow"
   git push
   ```

Từ các lần sau, mỗi khi bạn tăng `FW_VERSION` trong `version.h` và `git push`, GitHub Actions sẽ tự tạo Release `v<FW_VERSION>` kèm `firmware.bin` và `manifest.json`.

---

## 8. Kịch bản test thực tế từ `v1.0.0` lên `v1.0.1`

### Bước 1: Kiểm tra bản `v1.0.0` đang chạy trên mạch

1. Mở Serial Monitor (`115200 baud`).
2. Cấu hình Wi-Fi bằng lệnh `wifi TenWiFi MatKhau` (hoặc qua `192.168.4.1`).
3. Quan sát log:
   - `[APP v1.0.0 | app0]`
   - `[OTA] Current: v1.0.0 | Latest on GitHub: v1.0.0`
   - `[OTA] Firmware is already up to date.`
4. Đèn RGB onboard nháy chu kỳ 5 giây với màu **Xanh dương**.

### Bước 2: Sửa code và nâng phiên bản lên `v1.0.1`

1. Mở `version.h`, đổi phiên bản:
   ```cpp
   #define FW_VERSION "1.0.1"
   ```
2. Mở `config.h`, đổi màu LED sang **Xanh lá** để dễ phân biệt bằng mắt:
   ```cpp
   #define LED_COLOR_R 0
   #define LED_COLOR_G 32
   #define LED_COLOR_B 0
   ```
3. Commit, push code và phát hành bản `v1.0.1`:
   ```powershell
   git add version.h config.h
   git commit -m "Bump version to 1.0.1 with green status LED"
   git push
   .\release.ps1
   ```

### Bước 3: Kiểm chứng thiết bị tự cập nhật

1. Đợi tối đa 60 giây (hoặc gõ `check` trên Serial Monitor).
2. Log Serial sẽ hiển thị:
   ```text
   [OTA] Current: v1.0.0 | Latest on GitHub: v1.0.1
   [OTA] New version found! Downloading: https://github.com/trandat09062003/auto-ota/releases/download/v1.0.1/firmware.bin
   [OTA] Download progress: 0% ...
   [OTA] Download progress: 100% ...
   ```
3. ESP32-S3 tự khởi động lại, chuyển phân vùng từ `app0` sang **`app1`**, in log `[APP v1.0.1 | app1]` và LED chuyển sang nháy **Xanh lá**.

---

## 9. Xử lý sự cố thường gặp

- **`Unknown USB Device (Device Descriptor Request Failed)` / không hiện cổng COM**:
  - Đổi sang cáp USB-A sang USB-C có dây truyền dữ liệu (một số mạch thiếu điện trở `5.1kΩ` ở chân CC nên không nhận khi cắm cáp C-to-C).
  - Nếu cắm cổng native `USB` của ESP32-S3, giữ nút **`BOOT`**, bấm nhả **`RST`**, rồi thả **`BOOT`** để vào chế độ Download.
- **Mở Serial thấy chạy bình thường nhưng không sáng đèn LED**:
  - Một số biến thể ESP32-S3 DevKit nối LED RGB ở chân **`GPIO38`** thay vì `GPIO48`, hoặc cần hàn cầu nối pad `RGB` trên mạch. Đổi `#define RGB_LED_PIN 38` trong `config.h`.
- **Log báo `[OTA] Manifest HTTP error: 404`**:
  - Kiểm tra trên tab **Releases** của repo GitHub xem đã có ít nhất một Release được đánh dấu `Latest` và có đủ 2 file `manifest.json` + `firmware.bin` chưa.
  - Kiểm tra `GITHUB_OWNER` và `GITHUB_REPO` trong `config.h` xem đã khớp với repo chưa.
- **Log báo `[OTA] Manifest HTTP error: -1` hoặc lỗi kết nối HTTPS**:
  - Kiểm tra mạng Wi-Fi có ra được internet (HTTPS cổng `443`) hay không, và nguồn cấp USB có bị sụt áp khi Wi-Fi phát công suất cao không.
- **Muốn dùng cho repository GitHub Private**:
  - Endpoint `releases/latest/download/...` công khai chỉ áp dụng cho repo Public. Với repo Private, cần gửi kèm header `Authorization: Bearer <token>` qua GitHub REST API (`Accept: application/octet-stream` cho asset).

---

## 10. Lưu ý khi dùng cho sản phẩm thực tế

- **Xác thực chứng chỉ TLS**: Bản mẫu hiện tại dùng `client.setInsecure()` để không bị gián đoạn khi GitHub xoay chứng chỉ CDN. Khi triển khai thực tế, nên nhúng Root CA bundle của GitHub (`setCACert` / `WiFiClientSecure` bundle) để chống tấn công MITM.
- **Chu kỳ kiểm tra OTA**: Nên tăng `OTA_CHECK_INTERVAL_MS` trong `config.h` lên `300000UL` (5 phút) hoặc `3600000UL` (1 giờ) để giảm tiêu thụ băng thông và năng lượng.
- **Bảo mật AP cấu hình**: Đặt mật khẩu cho `AP_PASS` trong `config.h` (tối thiểu 8 ký tự) nếu triển khai thiết bị ở môi trường công cộng.
