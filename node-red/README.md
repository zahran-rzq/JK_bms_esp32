# Menyambungkan JK BMS (ESP32) ke Dashboard Node-RED

Panduan ini menghubungkan data BMS yang sudah dibaca ESP32 lewat Bluetooth ke
dashboard Node-RED, tanpa kabel. Ada dua jalur yang bisa dipilih:

| Jalur | Data mengalir | Yang perlu disiapkan | File flow |
|---|---|---|---|
| **HTTP** (disarankan) | Node-RED **menarik** data dari ESP32 | ESP32 & Node-RED di WiFi yang sama | `jk-bms-http.json` |
| **MQTT** | ESP32 **mengirim** data ke broker | Mosquitto / broker MQTT + Node-RED | `jk-bms-mqtt.json` |

Alur datanya:

```
JK BMS --Bluetooth--> ESP32 --WiFi/HTTP atau MQTT--> Node-RED --> Dashboard
```

---

## 1. Sisi ESP32 (firmware)

### 1.1 Isi WiFi

```bash
cp include/secrets.example.h include/secrets.h
```

Lalu edit `include/secrets.h`:

```c
#define WIFI_SSID "NamaWiFiRumah"     // 2.4 GHz, ESP32 tidak bisa 5 GHz
#define WIFI_PASSWORD "kata-sandi"
```

File `include/secrets.h` sudah masuk `.gitignore`, jadi kata sandi tidak ikut ter-commit.

### 1.2 Pilih jalur: HTTP atau MQTT

Edit `include/net_config.h`:

```c
// Jalur HTTP (Node-RED yang mengambil data)
#define NET_TRANSPORT NET_TRANSPORT_HTTP

// atau jalur MQTT (ESP32 yang mengirim ke broker)
// #define NET_TRANSPORT NET_TRANSPORT_MQTT
```

Kalau memakai MQTT, isi juga:

```c
#define MQTT_HOST "192.168.1.10"   // IP komputer tempat Mosquitto / Node-RED
#define MQTT_PORT 1883
#define MQTT_TOPIC "jkbms/status"
```

### 1.3 Upload & cek di Serial Monitor

```bash
pio run -t upload && pio device monitor
```

Yang harus terlihat:

```
WiFi: tersambung, IP 192.168.1.50
  Buka http://192.168.1.50/api/status (atau http://192.168.1.50/)
Bluetooth: tersambung
```

Catat **IP ESP32** itu. Tips: beri IP tetap di router (DHCP reservation) supaya
alamatnya tidak berubah.

### 1.4 Cek data JSON

Buka di browser: `http://192.168.1.50/api/status`

```json
{
  "device": "JK-BD6A24S10P",
  "online": true,
  "ip": "192.168.1.50",
  "pack_voltage": 13.291,
  "pack_current": -12.5,
  "pack_power": 166.1,
  "soc": 87,
  "cell_count": 4,
  "cell_min": 3.315,
  "cell_max": 3.33,
  "cell_diff_mv": 15,
  "temp_mos": 28.5,
  "temp1": 25.1,
  "temp2": 25.0,
  "alarm": "0x00000000",
  "alarm_count": 0,
  "cells": [3.321, 3.33, 3.315, 3.325]
}
```

Kalau halaman ini sudah menampilkan angka, masalah WiFi/BLE selesai dan
sisanya murni di Node-RED.

---

## 2. Sisi Node-RED

### 2.1 Pasang node dashboard

```bash
cd ~/.node-red
npm install node-red-dashboard      # Dashboard klasik 3.x (dipakai file flow ini)
node-red-restart                    # atau restart service node-red
```

> File flow di repo ini dibuat untuk **Node-RED Dashboard klasik** (`ui_gauge`,
> `ui_text`, `ui_chart`) — versi 3.6.x, yang paling banyak dipakai dan paling
> mudah. Kalau Anda memakai **Dashboard 2.0** (`@flowfuse/node-red-dashboard`),
> lihat bagian [Dashboard 2.0](#5-kalau-memakai-dashboard-20).

### 2.2 Impor flow

1. Buka editor Node-RED: `http://<IP-node-red>:1880`
2. Menu **☰ → Import** → tab **Clipboard** → **select a file to import**
3. Pilih salah satu:
   - `node-red/jk-bms-http.json` kalau memakai jalur HTTP
   - `node-red/jk-bms-mqtt.json` kalau memakai jalur MQTT
4. Klik **Import**, lalu **Deploy**.

### 2.3 Sesuaikan alamat (penting!)

**Jalur HTTP** — klik node `ambil /api/status`, ganti URL menjadi IP ESP32 Anda:

```
http://192.168.1.50/api/status
```

**Jalur MQTT** — klik node `jkbms/status` → ikon pensil di sebelah broker →
isi **Server** dengan IP broker (mis. `192.168.1.10`, port `1883`).

### 2.4 Buka dashboard

Buka `http://<IP-node-red>:1880/ui`

Isi dashboard:

- 4 gauge: **SOC**, **Tegangan pack**, **Arus pack**, **Daya pack**
- Teks **Suhu** (MOS / T1 / T2)
- Grafik **tegangan tiap sel** (satu garis per sel)
- Teks **Baterai** (jumlah sel, sel min/maks, selisih, sisa Ah, siklus, SOH, MOS)
- Teks **Perangkat** (status, model, IP, RSSI, uptime)
- Teks **Alarm** (nama alarm dalam bahasa Indonesia kalau ada bit alarm aktif)

Semua widget diumpan oleh **satu** node fungsi bernama `pecah data`, jadi kalau
mau menambah widget lain cukup tarik kabel dari output node itu (output 0–8).

### 2.5 Coba dulu tanpa hardware (opsional)

Belum sempat upload firmware? Jalankan pemalsu ESP32 di komputer yang sama
dengan Node-RED:

```bash
node node-red/mock-esp32.js        # jadi http://localhost:8080/api/status
```

Lalu di node `ambil /api/status` ganti URL menjadi
`http://localhost:8080/api/status`, **Deploy**, dan dashboard langsung berisi
data contoh (16 sel, arus berayun cas/buang). Setelah ESP32 asli siap, ganti
URL-nya kembali ke `http://IP-ESP32/api/status`.

---

## 3. Kalau data tidak muncul

| Gejala | Penyebab & solusi |
|---|---|
| `http://IP-ESP32/` tidak terbuka | ESP32 belum dapat IP → cek Serial Monitor; pastikan WiFi 2.4 GHz dan `NET_TRANSPORT` = HTTP |
| `/api/status` → `503 belum ada data BMS` | ESP32 hidup tapi belum tersambung ke BMS: tutup aplikasi JK di HP (BMS hanya bisa satu koneksi Bluetooth) |
| `online: false` | Tidak ada frame data sel > 10 detik (kabel/BLE putus) |
| Dashboard kosong, editor normal | Node dashboard belum terpasang, atau flow belum di-Deploy; cek tab **Debug** |
| Grafik sel kosong | Di node `ui_chart`, `ymin`/`ymax` diset 2.5–3.65 V; kalau baterai berbeda (mis. 12V/48V pack) tetap per sel jadi aman |
| Gauge arus tidak bergerak | Arus negatif = discharging; itu normal, jarum ke kiri |
| MQTT: `MQTT: gagal publish` | Payload > 2048 byte atau broker menolak; cek `MQTT_HOST`, user/password, dan firewall port 1883 |
| MQTT: dashboard tidak update | Topik di ESP32 (`MQTT_TOPIC`) harus **sama** dengan node `mqtt in` |

---

## 4. Opsi: Node-RED di Raspberry Pi / Docker

Contoh cepat dengan Docker (paling umum):

```yaml
# docker-compose.yml
services:
  nodered:
    image: nodered/node-red:latest
    ports: ["1880:1880"]
    volumes: ["nodered_data:/data"]
    restart: unless-stopped
  mosquitto:                    # hanya perlu kalau memakai MQTT
    image: eclipse-mosquitto:2
    ports: ["1883:1883"]
    volumes: ["./mosquitto:/mosquitto/config"]
    restart: unless-stopped
volumes:
  nodered_data:
```

`./mosquitto/mosquitto.conf` minimal:

```
listener 1883
allow_anonymous true
```

Setelah container jalan, pasang dashboard di dalam container:

```bash
docker exec -it <nama-container> npm install node-red-dashboard
docker restart <nama-container>
```

---

## 5. Kalau memakai Dashboard 2.0

Dashboard 2.0 (`@flowfuse/node-red-dashboard`) memakai node berbeda, jadi file
flow di atas tidak bisa diimpor langsung. Cara termudah:

1. Pasang: `npm install @flowfuse/node-red-dashboard`
2. Impor **hanya** bagian pengambil data dari file flow yang ada
   (node `inject` → `http request` atau `mqtt in`), lalu impor node fungsi
   `pecah data` (klik kanan node → **Export** → copy).
3. Pasang widget Dashboard 2.0 dan sambungkan ke output node `pecah data`:

| Output `pecah data` | Nilai | Widget Dashboard 2.0 |
|---|---|---|
| 0 | SOC (%) | `ui-gauge` (min 0, max 100, unit `%`) |
| 1 | Tegangan pack (V) | `ui-gauge` (min 0, max 60, unit `V`) |
| 2 | Arus (A) | `ui-gauge` (min -100, max 100, unit `A`) |
| 3 | Daya (W) | `ui-gauge` (min -3000, max 3000, unit `W`) |
| 4 | teks suhu | `ui-text` |
| 5 | `msg.topic` = "Sel 1"…, `msg.payload` = volt | `ui-chart` (line, y 2.5–3.65) |
| 6 | teks tabel baterai | `ui-text` |
| 7 | teks info perangkat | `ui-text` |
| 8 | teks alarm | `ui-text` |

Isi node fungsi `pecah data` sama persis untuk kedua dashboard, jadi tidak perlu
menulis ulang logika pemetaan.

---

## 6. Format JSON lengkap (referensi)

| Field | Satuan | Keterangan |
|---|---|---|
| `device` | – | nama/model BMS (`BMS_NAME` di `net_config.h`) |
| `online` | bool | `true` kalau ada data sel < 10 detik terakhir |
| `ip`, `mac` | – | alamat ESP32 |
| `uptime_s`, `rssi_dbm` | s, dBm | kondisi ESP32/WiFi |
| `pack_voltage` | V | tegangan pack |
| `pack_current` | A | + cas, − buang |
| `pack_power` | W | daya |
| `soc` | % | state of charge |
| `remaining_ah`, `full_ah` | Ah | sisa & kapasitas penuh |
| `cycles`, `soh` | –, % | siklus & state of health |
| `runtime_s` | s | lama BMS menyala |
| `cell_count` | – | jumlah sel aktif |
| `cell_min`, `cell_max` | V | sel terendah/tertinggi |
| `cell_diff_mv` | mV | selisih sel |
| `cells` | array V | tegangan tiap sel aktif |
| `temp_mos`, `temp1`, `temp2` | °C | suhu |
| `charge_enabled`, `discharge_enabled` | bool | status MOS cas/buang |
| `balance_current_ma`, `balance_state` | mA, – | status balancing |
| `alarm` | string hex | bitmask alarm (0x00000000 = aman) |
| `alarm_count` | – | jumlah bit alarm aktif |

---

## 7. Membuat ulang file flow

File `jk-bms-http.json` dan `jk-bms-mqtt.json` dibuat oleh skrip:

```bash
node node-red/build-flow.js
```

Ubah konstanta di bagian atas `build-flow.js` (`ESP32_URL`, `MQTT_BROKER`,
`MQTT_TOPIC`) lalu jalankan lagi — berguna kalau ingin versi yang sudah terisi
IP Anda, atau ingin menambah widget.
