#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>

#include "config.h"
#include "version.h"

namespace OtaUpdater {

inline String extractJsonString(const String& json, const String& key) {
  String pattern = "\"" + key + "\"";
  int keyIdx = json.indexOf(pattern);
  if (keyIdx < 0) return "";
  int colonIdx = json.indexOf(':', keyIdx + pattern.length());
  if (colonIdx < 0) return "";
  int firstQuote = json.indexOf('"', colonIdx + 1);
  if (firstQuote < 0) return "";
  int secondQuote = json.indexOf('"', firstQuote + 1);
  if (secondQuote < 0) return "";
  return json.substring(firstQuote + 1, secondQuote);
}

inline int compareSemver(const String& a, const String& b) {
  auto parsePart = [](const String& s, int partIdx) -> int {
    int start = 0;
    for (int i = 0; i < partIdx; i++) {
      int dot = s.indexOf('.', start);
      if (dot < 0) return 0;
      start = dot + 1;
    }
    int end = s.indexOf('.', start);
    String token = (end < 0) ? s.substring(start) : s.substring(start, end);
    if (token.startsWith("v") || token.startsWith("V")) token.remove(0, 1);
    return token.toInt();
  };

  for (int i = 0; i < 3; i++) {
    int va = parsePart(a, i);
    int vb = parsePart(b, i);
    if (va > vb) return 1;
    if (va < vb) return -1;
  }
  return 0;
}

inline String runningPartitionLabel() {
  const esp_partition_t* part = esp_ota_get_running_partition();
  return part ? String(part->label) : String("unknown");
}

inline void checkAndUpdate() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[OTA] Skipped: Wi-Fi is not connected.");
    return;
  }

  Serial.printf("[OTA] Checking manifest: %s\n", OTA_MANIFEST_URL);

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  http.setUserAgent("ESP32S3-AutoOTA/" FW_VERSION);

  if (!http.begin(client, OTA_MANIFEST_URL)) {
    Serial.println("[OTA] Failed to initialize HTTPS connection.");
    return;
  }

  int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    Serial.printf("[OTA] Manifest HTTP error: %d (%s)\n",
                  httpCode, http.errorToString(httpCode).c_str());
    http.end();
    return;
  }

  String payload = http.getString();
  http.end();

  String remoteVersion = extractJsonString(payload, "version");
  String binUrl = extractJsonString(payload, "bin_url");

  if (remoteVersion.isEmpty() || binUrl.isEmpty()) {
    Serial.println("[OTA] Invalid manifest.json payload:");
    Serial.println(payload);
    return;
  }

  Serial.printf("[OTA] Current: v%s | Latest on GitHub: v%s\n",
                FW_VERSION, remoteVersion.c_str());

  if (compareSemver(remoteVersion, FW_VERSION) <= 0) {
    Serial.println("[OTA] Firmware is already up to date.");
    return;
  }

  Serial.printf("[OTA] New version found! Downloading: %s\n", binUrl.c_str());

  WiFiClientSecure otaClient;
  otaClient.setInsecure();

  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);

  static int lastPercent = -1;
  httpUpdate.onProgress([](int cur, int total) {
    if (total <= 0) return;
    int pct = (cur * 100) / total;
    if (pct != lastPercent && (pct % 10 == 0 || pct == 100)) {
      lastPercent = pct;
      Serial.printf("[OTA] Download progress: %d%% (%d / %d bytes)\n", pct, cur, total);
    }
  });

  t_httpUpdate_return ret = httpUpdate.update(otaClient, binUrl);
  switch (ret) {
    case HTTP_UPDATE_FAILED:
      Serial.printf("[OTA] Update failed (%d): %s\n",
                    httpUpdate.getLastError(),
                    httpUpdate.getLastErrorString().c_str());
      break;
    case HTTP_UPDATE_NO_UPDATES:
      Serial.println("[OTA] No updates.");
      break;
    case HTTP_UPDATE_OK:
      Serial.println("[OTA] Update succeeded! Rebooting...");
      break;
  }
}

}  // namespace OtaUpdater

