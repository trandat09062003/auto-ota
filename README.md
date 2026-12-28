# ESP32-S3 GitHub Auto-OTA (`auto-ota`)

Firmware ESP32-S3 (16MB Flash, 8MB PSRAM, CH343 `COM18`) tự động kiểm tra bản cập nhật mới từ **GitHub Releases** và tải về qua HTTPS OTA.

## Cấu trúc dự án

- `auto-ota.ino`: Chương trình chính (Serial CLI, heartbeat, nháy LED RGB GPIO48, vòng lặp kiểm tra OTA).
- `version.h`: Khai báo `FW_VERSION` (nguồn duy nhất cho cả firmware và GitHub Actions).
- `config.h`: Cấu hình GitHub repo (`trandat09062003/auto-ota`), chu kỳ check OTA (`60s`), màu LED theo phiên bản.
- `wifi_portal.h`: Lưu Wi-Fi vào NVS (`Preferences`) + Captive Portal AP (`ESP32S3-AutoOTA` tại `http://192.168.4.1`).
- `ota_updater.h`: Kiểm tra `releases/latest/download/manifest.json`, so sánh semver, tải & flash `firmware.bin` vào phân vùng `ota_0`/`ota_1`.
- `docs/ota-release.yml`: Mẫu GitHub Actions workflow để tự động biên dịch và phát hành Release khi đẩy lên GitHub (cần copy vào `.github/workflows/ota-release.yml` sau khi cấp quyền `workflow` cho `gh`: `gh auth refresh -h github.com -s workflow`).
- `release.ps1`: Script build local và phát hành ngay GitHub Release (`firmware.bin` + `manifest.json`) qua `gh`.

## Lệnh Serial Monitor (`115200 baud`)

- `status` / `help`: Xem phiên bản hiện tại, phân vùng đang chạy (`app0`/`app1`), IP Wi-Fi.
- `wifi <ssid> <password>`: Cấu hình Wi-Fi nhanh qua Serial và lưu vào NVS.
- `check`: Kiểm tra và tải OTA ngay lập tức không cần đợi 60 giây.
- `clearwifi`: Xóa Wi-Fi đã lưu để bật lại chế độ phát AP `ESP32S3-AutoOTA`.
- `reboot`: Khởi động lại ESP32-S3.

## Quy trình cập nhật & test OTA từ GitHub

1. Sửa code trong `auto-ota.ino` hoặc đổi màu LED trong `config.h` (ví dụ đổi `LED_COLOR_B` -> `LED_COLOR_G`).
2. Tăng `FW_VERSION` trong `version.h` (ví dụ `"1.0.0"` -> `"1.0.1"`).
3. Commit và push lên nhánh `main`:
   ```bash
   git add .
   git commit -m "Release v1.0.1"
   git push
   ```
4. Đợi ~1-2 phút để GitHub Actions tạo Release `v1.0.1` (`firmware.bin` + `manifest.json`).
5. ESP32-S3 tự động phát hiện `v1.0.1 > v1.0.0`, tải về, ghi sang phân vùng OTA còn lại và tự khởi động lại sang `v1.0.1`.

