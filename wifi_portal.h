#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"
#include "version.h"

namespace WifiPortal {

inline Preferences prefs;
inline WebServer server(80);
inline DNSServer dnsServer;
inline bool portalRunning = false;
inline bool shouldRebootAfterSave = false;
inline unsigned long rebootAtMs = 0;

inline String loadSsid() {
  prefs.begin("wifi-cfg", true);
  String s = prefs.getString("ssid", DEFAULT_WIFI_SSID);
  prefs.end();
  return s;
}

inline String loadPass() {
  prefs.begin("wifi-cfg", true);
  String p = prefs.getString("pass", DEFAULT_WIFI_PASS);
  prefs.end();
  return p;
}

inline void saveCredentials(const String& ssid, const String& pass) {
  prefs.begin("wifi-cfg", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

inline void clearCredentials() {
  prefs.begin("wifi-cfg", false);
  prefs.clear();
  prefs.end();
}

inline String htmlEscape(const String& in) {
  String out = in;
  out.replace("&", "&amp;");
  out.replace("<", "&lt;");
  out.replace(">", "&gt;");
  out.replace("\"", "&quot;");
  return out;
}

inline void startPortal() {
  if (portalRunning) return;

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress apIp = WiFi.softAPIP();
  dnsServer.start(53, "*", apIp);

  server.on("/", HTTP_GET, []() {
    int n = WiFi.scanNetworks();
    String options;
    for (int i = 0; i < n; i++) {
      String s = htmlEscape(WiFi.SSID(i));
      options += "<option value=\"" + s + "\">" + s + " (" + String(WiFi.RSSI(i)) + " dBm)</option>";
    }

    String html = R"rawliteral(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-S3 Auto-OTA WiFi Setup</title>
<style>
body{font-family:system-ui,sans-serif;max-width:420px;margin:32px auto;padding:0 16px;background:#0f172a;color:#e2e8f0}
.card{background:#1e293b;padding:20px;border-radius:12px;box-shadow:0 4px 20px rgba(0,0,0,.3)}
label{display:block;margin-top:12px;font-size:14px;color:#94a3b8}
input,select,button{width:100%;padding:10px;margin-top:6px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#f8fafc;box-sizing:border-box}
button{background:#2563eb;border:none;font-weight:600;margin-top:18px;cursor:pointer}
</style></head><body><div class="card">
<h2>ESP32-S3 Auto-OTA</h2>
<p>Firmware: v)rawliteral" FW_VERSION R"rawliteral(</p>
<form method="POST" action="/save">
<label>Chon Wi-Fi co san:</label>
<select onchange="document.getElementById('ssid').value=this.value">
<option value="">-- Chon mang Wi-Fi --</option>)rawliteral" +
                  options + R"rawliteral(
</select>
<label>SSID:</label>
<input id="ssid" name="ssid" required placeholder="Ten Wi-Fi">
<label>Password:</label>
<input name="pass" type="password" placeholder="Mat khau Wi-Fi">
<button type="submit">Luu & Ket noi</button>
</form></div></body></html>)rawliteral";
    server.send(200, "text/html", html);
  });

  server.on("/save", HTTP_POST, []() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    ssid.trim();
    if (ssid.isEmpty()) {
      server.send(400, "text/plain", "SSID is required");
      return;
    }
    saveCredentials(ssid, pass);
    server.send(200, "text/html",
                "<html><body style='font-family:sans-serif;padding:24px'>"
                "<h3>Da luu Wi-Fi! ESP32-S3 dang khoi dong lai...</h3>"
                "</body></html>");
    shouldRebootAfterSave = true;
    rebootAtMs = millis() + 1200;
  });

  server.onNotFound([]() {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();
  portalRunning = true;
  Serial.printf("[WIFI] Captive Portal started -> SSID: %s | URL: http://%s\n",
                AP_SSID, apIp.toString().c_str());
}

inline void stopPortal() {
  if (!portalRunning) return;
  server.stop();
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  portalRunning = false;
}

inline bool connectWithSaved(unsigned long timeoutMs = 15000) {
  String ssid = loadSsid();
  String pass = loadPass();
  if (ssid.isEmpty()) {
    Serial.println("[WIFI] No Wi-Fi credentials stored yet.");
    return false;
  }

  Serial.printf("[WIFI] Connecting to '%s'...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    stopPortal();
    Serial.printf("[WIFI] Connected! IP: %s | RSSI: %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
  }

  Serial.println("[WIFI] Connection timed out.");
  return false;
}

inline void loop() {
  if (portalRunning) {
    dnsServer.processNextRequest();
    server.handleClient();
  }
  if (shouldRebootAfterSave && millis() >= rebootAtMs) {
    ESP.restart();
  }
}

}  // namespace WifiPortal

