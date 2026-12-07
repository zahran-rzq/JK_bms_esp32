// Salin file ini menjadi include/secrets.h lalu isi datanya.
//   cp include/secrets.example.h include/secrets.h
// Include/secrets.h sudah masuk .gitignore, jadi kata sandi tidak ikut ter-commit.
#pragma once

#define WIFI_SSID "NamaWiFiRumah"
#define WIFI_PASSWORD "kata-sandi-wifi"

// Hanya dipakai kalau NET_TRANSPORT = NET_TRANSPORT_MQTT di net_config.h
#define MQTT_HOST "192.168.1.10"
#define MQTT_USER ""
#define MQTT_PASSWORD ""
