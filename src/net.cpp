// net.cpp - kirim data JK BMS ke Node-RED lewat WiFi.
//
// Dua cara (pilih di include/net_config.h -> NET_TRANSPORT):
//   1. NET_TRANSPORT_HTTP  : ESP32 jadi web server kecil.
//        GET http://<IP-ESP32>/api/status  -> JSON
//        GET http://<IP-ESP32>/            -> halaman cek cepat di browser
//      Node-RED menarik data pakai node "http request" + "json".
//   2. NET_TRANSPORT_MQTT  : ESP32 publish JSON ke broker tiap 2 detik.
//      Node-RED memakai node "mqtt in" + "json".
//
// Format JSON sama untuk keduanya, jadi flow dashboard-nya tidak perlu diubah.

#include <Arduino.h>

#include "net_config.h"
#include "net_link.h"

#if NET_TRANSPORT != NET_TRANSPORT_NONE

#include <WiFi.h>
#include <math.h>

#if NET_TRANSPORT == NET_TRANSPORT_HTTP
#include <WebServer.h>
static WebServer server(HTTP_PORT);
#elif NET_TRANSPORT == NET_TRANSPORT_MQTT
#include <WiFiClient.h>
#include <PubSubClient.h>
static WiFiClient mqttNetwork;
static PubSubClient mqttClient(mqttNetwork);
static uint32_t lastPublishTime = 0;
#endif

static BatteryStatus latestBattery = {};
static bool latestValid = false;
static uint32_t lastDataTime = 0;
// Kalau 10 detik tidak ada data sel baru, anggap BMS offline (kabel/BLE putus).
static const uint32_t OFFLINE_AFTER_MS = 10000;

// ===================== Bantuan =====================
static void jsonFloat(String &out, const char *key, float value, uint8_t decimals) {
  out += '"';
  out += key;
  out += "\":";
  if (isnan(value) || isinf(value)) {
    out += "null";
  } else {
    out += String(value, decimals);
  }
}

static void jsonInt(String &out, const char *key, long value) {
  out += '"';
  out += key;
  out += "\":";
  out += String(value);
}

// Bangun satu objek JSON dari data baterai terakhir.
static String buildJson() {
  char number[32];
  String out;
  out.reserve(1800);

  uint32_t uptimeSeconds = millis() / 1000;
  uint8_t alarmCount = 0;
  for (uint8_t bit = 0; bit < 24; bit++) {
    if ((latestBattery.alarm >> bit) & 1) alarmCount++;
  }

  out += '{';
  out += "\"device\":\"" BMS_NAME "\",";
  bool fresh = latestValid && (millis() - lastDataTime < OFFLINE_AFTER_MS);
  out += "\"online\":";
  out += (latestBattery.online && fresh) ? "true" : "false";
  out += ',';
  out += "\"ip\":\"";
  out += WiFi.localIP().toString();
  out += "\",";
  out += "\"mac\":\"";
  out += WiFi.macAddress();
  out += "\",";
  jsonInt(out, "uptime_s", long(uptimeSeconds));
  out += ',';
  jsonInt(out, "rssi_dbm", long(WiFi.RSSI()));
  out += ',';
  jsonFloat(out, "pack_voltage", latestBattery.packVoltage, 3);
  out += ',';
  jsonFloat(out, "pack_current", latestBattery.packCurrent, 3);
  out += ',';
  jsonFloat(out, "pack_power", latestBattery.packPower, 2);
  out += ',';
  jsonInt(out, "soc", latestBattery.stateOfCharge);
  out += ',';
  jsonFloat(out, "remaining_ah", latestBattery.remainingCapacity, 2);
  out += ',';
  jsonFloat(out, "full_ah", latestBattery.fullCapacity, 2);
  out += ',';
  jsonInt(out, "cycles", long(latestBattery.cycleCount));
  out += ',';
  jsonInt(out, "soh", latestBattery.stateOfHealth);
  out += ',';
  jsonInt(out, "runtime_s", long(latestBattery.runTimeSeconds));
  out += ',';
  jsonInt(out, "cell_count", latestBattery.cellCount);
  out += ',';
  jsonFloat(out, "cell_min", latestBattery.cellMinimumVoltage, 3);
  out += ',';
  jsonFloat(out, "cell_max", latestBattery.cellMaximumVoltage, 3);
  out += ',';
  jsonInt(out, "cell_diff_mv", latestBattery.cellDifference);
  out += ',';
  jsonFloat(out, "temp_mos", latestBattery.mosTemperature, 1);
  out += ',';
  jsonFloat(out, "temp1", latestBattery.temperature1, 1);
  out += ',';
  jsonFloat(out, "temp2", latestBattery.temperature2, 1);
  out += ',';
  out += "\"charge_enabled\":";
  out += latestBattery.chargeEnabled ? "true" : "false";
  out += ",\"discharge_enabled\":";
  out += latestBattery.dischargeEnabled ? "true" : "false";
  out += ',';
  jsonInt(out, "balance_current_ma", long(latestBattery.balanceCurrent));
  out += ',';
  jsonInt(out, "balance_state", latestBattery.balanceState);
  out += ',';
  snprintf(number, sizeof(number), "\"0x%08lX\"", (unsigned long)latestBattery.alarm);
  out += "\"alarm\":";
  out += number;
  out += ',';
  jsonInt(out, "alarm_count", long(alarmCount));
  out += ',';

  // Tegangan tiap sel: array 1 sel = 1 angka (hanya sel aktif)
  out += "\"cells\":[";
  bool firstCell = true;
  for (uint8_t cell = 0; cell < 32; cell++) {
    if (latestBattery.cellVoltage[cell] <= 0.0f) continue;
    if (!firstCell) out += ',';
    firstCell = false;
    out += String(latestBattery.cellVoltage[cell], 3);
  }
  out += "]}";
  return out;
}

static void updateLatest(const BatteryStatus &battery) {
  latestBattery = battery;
  latestValid = true;
  lastDataTime = millis();
}

// ===================== HTTP =====================
#if NET_TRANSPORT == NET_TRANSPORT_HTTP
static void handleStatusJson() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (!latestValid) {
    server.send(503, "application/json", "{\"online\":false,\"error\":\"belum ada data BMS\"}");
    return;
  }
  server.send(200, "application/json", buildJson());
}

static String row(const char *label, const String &value) {
  return "<tr><td>" + String(label) + "</td><td>" + value + "</td></tr>";
}

static void handleRootPage() {
  char number[32];
  String page;
  page.reserve(2400);
  page += F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>JK BMS ESP32</title><style>body{font-family:system-ui,sans-serif;background:#111;"
            "color:#eee;padding:16px}table{border-collapse:collapse;width:100%;max-width:560px}"
            "td{padding:6px 8px;border-bottom:1px solid #333}td:last-child{text-align:right;"
            "font-variant-numeric:tabular-nums}code{background:#222;padding:2px 6px;border-radius:4px}"
            "</style></head><body><h2>JK BMS ESP32</h2>");
  page += F("<p>Data JSON untuk Node-RED: <code><a href='/api/status' style='color:#4af'>/api/status</a></code></p>");

  if (!latestValid) {
    page += F("<p>Belum ada data dari BMS. Tutup aplikasi JK di HP, lalu tunggu ESP32 tersambung.</p>");
  } else {
    page += F("<table>");
    page += row("Status", (latestBattery.online && millis() - lastDataTime < OFFLINE_AFTER_MS)
                              ? "tersambung" : "terputus");
    page += row("Pack", String(latestBattery.packVoltage, 2) + " V");
    page += row("Arus", String(latestBattery.packCurrent, 2) + " A");
    page += row("Daya", String(latestBattery.packPower, 1) + " W");
    page += row("SOC", String(latestBattery.stateOfCharge) + " %");
    page += row("Sel min / maks", String(latestBattery.cellMinimumVoltage, 3) + " / " +
                                    String(latestBattery.cellMaximumVoltage, 3) + " V");
    page += row("Selisih sel", String(latestBattery.cellDifference) + " mV");
    page += row("Suhu MOS / T1 / T2", String(latestBattery.mosTemperature, 1) + " / " +
                                        String(latestBattery.temperature1, 1) + " / " +
                                        String(latestBattery.temperature2, 1) + " C");
    snprintf(number, sizeof(number), "0x%08lX", (unsigned long)latestBattery.alarm);
    page += row("Alarm", String(number));
    page += F("</table>");
  }
  page += F("<p style='color:#888'>Halaman ini hanya untuk cek cepat; dashboard ada di Node-RED.</p>"
            "</body></html>");
  server.send(200, "text/html; charset=utf-8", page);
}

// ===================== MQTT =====================
#elif NET_TRANSPORT == NET_TRANSPORT_MQTT
static void ensureMqttConnected() {
  if (mqttClient.connected() || WiFi.status() != WL_CONNECTED) return;
  String clientId = "esp32-jkbms-" + WiFi.macAddress();
  bool ok;
  if (strlen(MQTT_USER) > 0) {
    ok = mqttClient.connect(clientId.c_str(), MQTT_USER, MQTT_PASSWORD);
  } else {
    ok = mqttClient.connect(clientId.c_str());
  }
  Serial.printf("MQTT: %s (%s:%u)\n", ok ? "tersambung" : "gagal", MQTT_HOST, unsigned(MQTT_PORT));
}
#endif

// ===================== WiFi =====================
static void ensureWifi() {
  static uint32_t lastAttempt = 0;
  static bool everAttempted = false;
  if (WiFi.status() == WL_CONNECTED) return;
  if (everAttempted && millis() - lastAttempt < 10000) return;   // coba ulang tiap 10 detik
  everAttempted = true;
  lastAttempt = millis();
  Serial.printf("WiFi: menyambung ke \"%s\" ...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(WIFI_HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

// ===================== API publik =====================
void netBegin() {
  if (strlen(WIFI_SSID) == 0) {
    Serial.println("WiFi: WIFI_SSID kosong. Salin include/secrets.example.h -> include/secrets.h lalu isi.");
    return;
  }
  ensureWifi();

#if NET_TRANSPORT == NET_TRANSPORT_HTTP
  server.on("/", handleRootPage);
  server.on("/api/status", handleStatusJson);
  server.onNotFound([]() { server.send(404, "text/plain", "404"); });
  server.begin();
  Serial.printf("HTTP: server siap di port %u\n", unsigned(HTTP_PORT));
#elif NET_TRANSPORT == NET_TRANSPORT_MQTT
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setBufferSize(2048);   // JSON lebih besar dari default 256 byte
  Serial.printf("MQTT: broker %s:%u topik \"%s\"\n", MQTT_HOST, unsigned(MQTT_PORT), MQTT_TOPIC);
#endif
}

void netLoop() {
  ensureWifi();
  static bool announced = false;
  if (WiFi.status() == WL_CONNECTED && !announced) {
    announced = true;
    Serial.printf("WiFi: tersambung, IP %s\n", WiFi.localIP().toString().c_str());
#if NET_TRANSPORT == NET_TRANSPORT_HTTP
    Serial.printf("  Buka http://%s/api/status (atau http://%s/)\n",
                  WiFi.localIP().toString().c_str(), WiFi.localIP().toString().c_str());
#else
    Serial.printf("  Topik MQTT: %s\n", MQTT_TOPIC);
#endif
  }

#if NET_TRANSPORT == NET_TRANSPORT_HTTP
  server.handleClient();
#elif NET_TRANSPORT == NET_TRANSPORT_MQTT
  ensureMqttConnected();
  mqttClient.loop();
#endif
}

void netPublish(const BatteryStatus &battery) {
  updateLatest(battery);
#if NET_TRANSPORT == NET_TRANSPORT_HTTP
  // Data disimpan; Node-RED yang mengambil lewat /api/status.
#elif NET_TRANSPORT == NET_TRANSPORT_MQTT
  if (millis() - lastPublishTime < MQTT_PUBLISH_INTERVAL_MS) return;
  lastPublishTime = millis();
  ensureWifi();
  ensureMqttConnected();
  if (!mqttClient.connected()) return;
  String payload = buildJson();
  static uint16_t largestPayload = 0;
  if (payload.length() > largestPayload) {
    largestPayload = payload.length();
    if (largestPayload > 2048) Serial.printf("MQTT: payload %u byte, naikkan setBufferSize()\n", largestPayload);
  }
  if (!mqttClient.publish(MQTT_TOPIC, payload.c_str(), true)) {   // retained: dashboard langsung terisi
    Serial.printf("MQTT: gagal publish (%u byte)\n", unsigned(payload.length()));
  }
#endif
}

bool netIsConnected() { return WiFi.status() == WL_CONNECTED; }

#else  // NET_TRANSPORT_NONE

void netBegin() {}
void netLoop() {}
void netPublish(const BatteryStatus &) {}
bool netIsConnected() { return false; }

#endif
