// ===================== Pengaturan koneksi ke Node-RED =====================
// Ubah nilai di bawah ini sesuai jaringan Anda.
//
// PENTING: kata sandi WiFi/MQTT sebaiknya disimpan di include/secrets.h
// (file itu di-.gitignore, jadi tidak ikut ter-commit). Contohnya ada di
// include/secrets.example.h. Kalau secrets.h tidak ada, nilai default di
// bawah yang dipakai (kosong -> WiFi tidak akan tersambung).
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID ""            // nama WiFi 2.4 GHz (ESP32 tidak bisa 5 GHz)
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef WIFI_HOSTNAME
#define WIFI_HOSTNAME "esp32-jkbms"
#endif

// ===================== Pilih cara kirim data =====================
// NET_TRANSPORT_HTTP : ESP32 jadi web server, Node-RED mengambil data
//                      sendiri dari http://IP-ESP32/api/status  (paling gampang)
// NET_TRANSPORT_MQTT : ESP32 mengirim (publish) ke broker MQTT,
//                      Node-RED berlangganan (subscribe) topiknya
// NET_TRANSPORT_NONE : matikan jaringan, tetap pakai Serial Monitor saja
#define NET_TRANSPORT_NONE 0
#define NET_TRANSPORT_HTTP 1
#define NET_TRANSPORT_MQTT 2

#ifndef NET_TRANSPORT
#define NET_TRANSPORT NET_TRANSPORT_HTTP
#endif

// ===================== HTTP =====================
// Alamat: http://<IP ESP32>/api/status   (juga bisa http://<IP ESP32>/)
#ifndef HTTP_PORT
#define HTTP_PORT 80
#endif

// ===================== MQTT =====================
#ifndef MQTT_HOST
#define MQTT_HOST "192.168.1.10"       // IP komputer/broker tempat Mosquitto/Node-RED
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef MQTT_USER
#define MQTT_USER ""                   // kosongkan kalau broker tanpa login
#endif
#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif
#ifndef MQTT_TOPIC
#define MQTT_TOPIC "jkbms/status"      // harus sama dengan node "mqtt in" di Node-RED
#endif
#ifndef MQTT_PUBLISH_INTERVAL_MS
#define MQTT_PUBLISH_INTERVAL_MS 2000  // kirim tiap 2 detik
#endif

// Nama perangkat pada JSON (berguna kalau nanti ada beberapa BMS)
#ifndef BMS_NAME
#define BMS_NAME "JK-BD6A24S10P"
#endif
