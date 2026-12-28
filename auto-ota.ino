#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "ota_updater.h"
#include "version.h"
#include "wifi_portal.h"

static unsigned long lastOtaCheckMs = 0;
static unsigned long lastHeartbeatMs = 0;
static bool ledState = false;
static String serialBuffer;

void setStatusLed(bool on) {
#ifdef RGB_LED_PIN
  if (on) {
    rgbLedWrite(RGB_LED_PIN, LED_COLOR_R, LED_COLOR_G, LED_COLOR_B);
  } else {
    rgbLedWrite(RGB_LED_PIN, 0, 0, 0);
  }
#endif
}

void printStatus() {
  Serial.println("========== ESP32-S3 AUTO-OTA STATUS ==========");
  Serial.printf("Firmware Version : v%s\n", FW_VERSION);
  Serial.printf("Description      : %s\n", FW_DESCRIPTION);
  Serial.printf("Running Partition: %s\n", OtaUpdater::runningPartitionLabel().c_str());
  Serial.printf("GitHub Repo      : %s/%s\n", GITHUB_OWNER, GITHUB_REPO);
  Serial.printf("Manifest URL     : %s\n", OTA_MANIFEST_URL);
  Serial.printf("MAC Address      : %s\n", WiFi.macAddress().c_str());
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Wi-Fi            : Connected (%s) | IP: %s | RSSI: %d dBm\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else if (WifiPortal::portalRunning) {
    Serial.printf("Wi-Fi            : Setup Portal AP '%s' at http://%s\n",
                  AP_SSID, WiFi.softAPIP().toString().c_str());
  } else {
    Serial.println("Wi-Fi            : Disconnected");
  }
  Serial.printf("Free Heap        : %u bytes\n", ESP.getFreeHeap());
  Serial.println("Commands: status | check | wifi <ssid> <pass> | clearwifi | reboot");
  Serial.println("==============================================");
}

void handleSerialCommand(String cmd) {
  cmd.trim();
  if (cmd.isEmpty()) return;

  if (cmd.equalsIgnoreCase("help") || cmd == "?") {
    printStatus();
  } else if (cmd.equalsIgnoreCase("status")) {
    printStatus();
  } else if (cmd.equalsIgnoreCase("check")) {
    OtaUpdater::checkAndUpdate();
    lastOtaCheckMs = millis();
  } else if (cmd.equalsIgnoreCase("clearwifi")) {
    WifiPortal::clearCredentials();
    Serial.println("[WIFI] Cleared saved Wi-Fi credentials. Starting Setup Portal...");
    WiFi.disconnect(true);
    WifiPortal::startPortal();
  } else if (cmd.equalsIgnoreCase("reboot")) {
    Serial.println("[SYS] Rebooting...");
    delay(200);
    ESP.restart();
  } else if (cmd.startsWith("wifi ")) {
    String rest = cmd.substring(5);
    rest.trim();
    int sp = rest.indexOf(' ');
    String ssid = (sp < 0) ? rest : rest.substring(0, sp);
    String pass = (sp < 0) ? "" : rest.substring(sp + 1);
    ssid.trim();
    pass.trim();
    if (ssid.isEmpty()) {
      Serial.println("Usage: wifi <ssid> <password>");
      return;
    }
    WifiPortal::saveCredentials(ssid, pass);
    if (WifiPortal::connectWithSaved()) {
      OtaUpdater::checkAndUpdate();
      lastOtaCheckMs = millis();
    } else {
      WifiPortal::startPortal();
    }
  } else {
    Serial.printf("Unknown command: '%s'. Type 'help'.\n", cmd.c_str());
  }
}

void pollSerial() {
  while (Serial.available()) {
    char c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (!serialBuffer.isEmpty()) {
        handleSerialCommand(serialBuffer);
        serialBuffer = "";
      }
    } else {
      serialBuffer += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(800);

  Serial.println();
  Serial.printf("=== Booting ESP32-S3 Auto-OTA v%s ===\n", FW_VERSION);
  setStatusLed(true);

  if (WifiPortal::connectWithSaved()) {
    OtaUpdater::checkAndUpdate();
    lastOtaCheckMs = millis();
  } else {
    WifiPortal::startPortal();
  }

  printStatus();
}

void loop() {
  pollSerial();
  WifiPortal::loop();

  unsigned long now = millis();

  if (now - lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
    lastHeartbeatMs = now;
    ledState = !ledState;
    setStatusLed(ledState);

    if (WiFi.status() == WL_CONNECTED) {
      unsigned long elapsed = now - lastOtaCheckMs;
      unsigned long remainSec = (elapsed >= OTA_CHECK_INTERVAL_MS)
                                    ? 0
                                    : (OTA_CHECK_INTERVAL_MS - elapsed) / 1000UL;
      Serial.printf("[APP v%s | %s] IP=%s | Next OTA check in %lus\n",
                    FW_VERSION,
                    OtaUpdater::runningPartitionLabel().c_str(),
                    WiFi.localIP().toString().c_str(),
                    remainSec);
    } else if (WifiPortal::portalRunning) {
      Serial.printf("[APP v%s | %s] Waiting for Wi-Fi setup on AP '%s' (192.168.4.1) or Serial 'wifi <ssid> <pass>'\n",
                    FW_VERSION,
                    OtaUpdater::runningPartitionLabel().c_str(),
                    AP_SSID);
    }
  }

  if (WiFi.status() == WL_CONNECTED && (now - lastOtaCheckMs >= OTA_CHECK_INTERVAL_MS)) {
    lastOtaCheckMs = now;
    OtaUpdater::checkAndUpdate();
  }
}

