#pragma once

// GitHub repository settings
#define GITHUB_OWNER "trandat09062003"
#define GITHUB_REPO  "auto-ota"

// Stable endpoint for the latest GitHub Release manifest (avoids API rate limits)
#define OTA_MANIFEST_URL "https://github.com/" GITHUB_OWNER "/" GITHUB_REPO "/releases/latest/download/manifest.json"

// How often to check GitHub for updates (in milliseconds)
#define OTA_CHECK_INTERVAL_MS 60000UL

// Optional compile-time Wi-Fi defaults (leave empty to configure via Serial or Web Portal)
#define DEFAULT_WIFI_SSID ""
#define DEFAULT_WIFI_PASS ""

// SoftAP Captive Portal settings when Wi-Fi is not configured or cannot connect
#define AP_SSID "ESP32S3-AutoOTA"
#define AP_PASS ""  // Open AP for quick phone/laptop setup

// Onboard RGB LED pin on ESP32-S3 DevKitC-1 (usually GPIO48; some boards use GPIO38)
#define RGB_LED_PIN 48

// RGB color for current firmware version (v1.0.0 = Blue, change in v1.0.1 e.g. Green to see OTA visually)
#define LED_COLOR_R 0
#define LED_COLOR_G 0
#define LED_COLOR_B 32

#define HEARTBEAT_INTERVAL_MS 5000UL

