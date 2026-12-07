# JK BMS ESP32 → Node-RED

ESP32 membaca JK BMS (mis. JK-BD6A24S10P) lewat **Bluetooth BLE** tanpa kabel,
menampilkan data di Serial Monitor, dan mengirimkannya ke **dashboard Node-RED**
lewat WiFi (HTTP JSON atau MQTT).

```
JK BMS --BLE--> ESP32 --WiFi--> Node-RED --> Dashboard (/ui)
```

## Isi repo

| File | Isi |
|---|---|
| `src/main.cpp` | Baca frame BLE JK BMS, isi `BatteryStatus`, cetak ke Serial |
| `src/net.cpp` | Kirim data ke Node-RED: web server `/api/status` atau publish MQTT |
| `include/battery_status.h` | Struktur data baterai (dipakai `main.cpp` & `net.cpp`) |
| `include/net_config.h` | Semua pengaturan jaringan (pilih HTTP / MQTT) |
| `include/secrets.example.h` | Contoh kata sandi WiFi/MQTT (salin ke `secrets.h`) |
| `node-red/build-flow.js` | Pembuat flow dashboard |
| `node-red/jk-bms-http.json` | Flow siap impor — jalur HTTP |
| `node-red/jk-bms-mqtt.json` | Flow siap impor — jalur MQTT |
| `node-red/README.md` | **Panduan lengkap konek ke Node-RED** |

## Mulai cepat

1. `cp include/secrets.example.h include/secrets.h`, isi SSID & kata sandi WiFi (2.4 GHz).
2. Pilih jalur di `include/net_config.h` (`NET_TRANSPORT_HTTP` atau `NET_TRANSPORT_MQTT`).
3. `pio run -t upload && pio device monitor` — catat IP ESP32 yang tercetak.
4. Di Node-RED: `npm install node-red-dashboard`, **Import** `node-red/jk-bms-http.json`
   (atau `jk-bms-mqtt.json`), ganti URL/IP ESP32, **Deploy**.
5. Buka `http://<IP-node-red>:1880/ui`.

Langkah rinci, pemecahan masalah, dan tabel field JSON ada di
**[node-red/README.md](node-red/README.md)**.

## Syarat

- PlatformIO + core ESP32 Arduino 4.x (API BLE `<BLE.h>`).
- Board DOIT ESP32 DEVKIT V1 (`platformio.ini` sudah diset).
- Tutup aplikasi JK di HP saat ESP32 dipakai: BMS hanya menerima satu sambungan Bluetooth.
- Node-RED + `node-red-dashboard` (Dashboard klasik 3.x untuk flow ini).
