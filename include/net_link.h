// Jembatan data baterai -> jaringan (HTTP JSON atau MQTT) untuk Node-RED.
#pragma once

#include "battery_status.h"

// Panggil sekali di setup() setelah Serial & BLE siap.
void netBegin();

// Panggil sesering mungkin di loop() (melayani permintaan HTTP / MQTT).
void netLoop();

// Panggil tiap ada data baterai baru; isi dikirim/di-publish sesuai NET_TRANSPORT.
void netPublish(const BatteryStatus &battery);

// true kalau WiFi sudah tersambung.
bool netIsConnected();
