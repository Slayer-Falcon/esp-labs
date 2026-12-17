#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>

#include "config.h"
#include "air_control.h"
#include "web_ui.h"

// =============================================================
//  新风 + 高压静电前置器 联动控制器
//
//  · 手机连家里 WiFi，浏览器打开 http://aircontrol.local 或 IP
//  · 一个总开关，按安全时序联动两台设备
//  · 首次使用开配网热点，手机连上即可配置 WiFi
// =============================================================

AirControl air;
WebServer server(HTTP_PORT);
Preferences prefs;

bool setup_mode = false;          // true = 处于配网模式
uint32_t setup_started_at = 0;    // 配网模式开始时间
String ap_ssid;
String ap_pass;

// ---- BOOT 键（物理急停）----
bool boot_down = false;
uint32_t boot_down_at = 0;

// =============================================================
//  配网
// =============================================================

void startSetupPortal() {
  WiFi.mode(WIFI_AP_STA);   // 热点 + 扫描共存，方便列出周围的 WiFi
  char mac[8];
  snprintf(mac, sizeof(mac), "%04X", (uint32_t)(ESP.getEfuseMac() & 0xFFFF));
  ap_ssid = String(AP_SSID_PREFIX) + mac;
  ap_pass = AP_PASSWORD;

  WiFi.softAP(ap_ssid.c_str(), ap_pass.c_str());
  setup_started_at = millis();

  Serial.println("[配网] 热点已开启：");
  Serial.printf("       SSID  : %s\n", ap_ssid.c_str());
  Serial.printf("       密码  : %s\n", ap_pass.c_str());
  Serial.printf("       地址  : http://%s\n", WiFi.softAPIP().toString().c_str());
}

bool connectSavedWifi() {
  prefs.begin("wifi", true);
  const String ssid = prefs.getString("ssid", "");
  const String pass = prefs.getString("pass", "");
  prefs.end();

  if (ssid.length() == 0) return false;

  Serial.printf("[WiFi] 连接已保存的网络：%s ", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);          // 省一点切换延迟
  WiFi.begin(ssid.c_str(), pass.c_str());

  const uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_CONNECT_TIMEOUT_MS) {
    delay(200);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[WiFi] 已连接，IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  Serial.println("[WiFi] 连接失败或超时");
  return false;
}

// =============================================================
//  HTTP 处理
// =============================================================

void handleRoot() {
  if (setup_mode) {
    server.send(200, "text/html; charset=utf-8", SETUP_PAGE);
  } else {
    server.send(200, "text/html; charset=utf-8", CONTROL_PAGE);
  }
}

void handleState() {
  server.send(200, "application/json; charset=utf-8", air.stateJson());
}

void handleOn() {
  air.requestOn();
  server.send(200, "text/plain; charset=utf-8", "OK");
}

void handleOff() {
  air.requestOff();
  server.send(200, "text/plain; charset=utf-8", "OK");
}

// 急停：立刻断开两路，不走任何缓冲时序
void handleEStop() {
  air.emergencyStop();
  server.send(200, "text/plain; charset=utf-8", "OK");
}

void handleToggle() {
  air.requestToggle();
  server.send(200, "text/plain; charset=utf-8", "OK");
}

void handleApInfo() {
  String j = "{\"ssid\":\"" + ap_ssid + "\",\"pass\":\"" + ap_pass + "\"}";
  server.send(200, "application/json; charset=utf-8", j);
}

void handleScan() {
  const int n = WiFi.scanNetworks();
  String j = "{\"networks\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"ssid\":\"" + WiFi.SSID(i) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  j += "]}";
  server.send(200, "application/json; charset=utf-8", j);
  WiFi.scanDelete();
}

void handleConnect() {
  if (!server.hasArg("ssid") || server.arg("ssid").length() == 0) {
    server.send(400, "text/plain; charset=utf-8", "缺少 WiFi 名称");
    return;
  }
  const String ssid = server.arg("ssid");
  const String pass = server.arg("pass");

  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();

  server.send(200, "text/plain; charset=utf-8",
              "已保存，正在重启并连接 " + ssid + " …");
  delay(600);
  ESP.restart();
}

void setupRoutes() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/on", HTTP_POST, handleOn);
  server.on("/api/off", HTTP_POST, handleOff);
  server.on("/api/estop", HTTP_POST, handleEStop);
  server.on("/api/toggle", HTTP_POST, handleToggle);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/apinfo", HTTP_GET, handleApInfo);
  server.on("/api/connect", HTTP_POST, handleConnect);
  server.onNotFound(handleRoot);
}

// =============================================================
//  串口命令（调试用，插着 USB 线就能用）
// =============================================================

void handleSerial() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "on") {
    air.requestOn();
  } else if (cmd == "off") {
    air.requestOff();
  } else if (cmd == "stop") {
    air.emergencyStop();
  } else if (cmd == "status") {
    Serial.println(air.stateJson());
  } else if (cmd == "wifi") {
    Serial.printf("SSID: %s  IP: %s  RSSI: %d\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else if (cmd == "help") {
    Serial.println("命令：on | off | stop | status | wifi | help");
  } else {
    Serial.printf("未知命令：%s（输入 help 查看用法）\n", cmd.c_str());
  }
}

// =============================================================
//  setup / loop
// =============================================================

void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(400);
  Serial.println("\n===== 新风联动控制器 v1.0 =====");

  air.begin();

  pinMode(PIN_BOOT_BUTTON, INPUT_PULLUP);

  if (!connectSavedWifi()) {
    setup_mode = true;
    startSetupPortal();
  } else {
    MDNS.begin("aircontrol");
    MDNS.addService("http", "tcp", HTTP_PORT);
    Serial.println("[提示] 浏览器访问 http://aircontrol.local 即可控制");
  }

  setupRoutes();
  server.begin();
  Serial.println("[HTTP] 服务器已启动");
}

void loop() {
  air.tick();
  server.handleClient();
  handleSerial();

  // BOOT 键短按 = 立即全关（物理急停）
  const bool pressed = digitalRead(PIN_BOOT_BUTTON) == LOW;
  if (pressed && !boot_down) {
    boot_down = true;
    boot_down_at = millis();
  } else if (!pressed && boot_down) {
    boot_down = false;
    if (millis() - boot_down_at < 1000) {
      air.emergencyStop();
      Serial.println("[按键] BOOT 短按 → 立即全部关闭");
    }
  }

  // 配网模式超时 → 重启再试一次
  if (setup_mode && millis() - setup_started_at > AP_PORTAL_TIMEOUT_MS) {
    Serial.println("[配网] 超时，重启");
    ESP.restart();
  }
}
