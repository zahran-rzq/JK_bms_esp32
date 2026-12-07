// ESP32 DevKit V1 membaca JK BMS (JK-BD6A24S10P) lewat Bluetooth (BLE), tanpa kabel.
//
// - Tutup aplikasi JK di HP dulu: BMS hanya menerima satu sambungan Bluetooth.
// - LED biru onboard (GPIO2) kedip 1 Hz saat tersambung, mati saat putus/mencari.
// - Data tampil di Serial Monitor 115200 (atau Serial Plotter, lihat OUTPUT_FOR_SERIAL_PLOTTER).
// - Data juga dikirim ke Node-RED lewat WiFi: lihat include/net_config.h
//   (HTTP: Node-RED ambil dari http://IP-ESP32/api/status, atau MQTT: topik jkbms/status).
// - Board: DOIT ESP32 DEVKIT V1, core esp32 4.x (API BLE baru <BLE.h>).

#include <Arduino.h>
#include <BLEDevice.h>

#include "battery_status.h"
#include "net_config.h"
#include "net_link.h"

// ===================== Pengaturan =====================
static const char *BMS_BLUETOOTH_NAME = "";   // "" = BMS JK pertama dengan servis FFE0; atau isi nama, mis. "51210CN3E000917"
static const int STATUS_LED_PIN = 2;
static const uint32_t STATUS_LED_BLINK_MS = 500;
static const uint32_t PRINT_INTERVAL_MS = 1000;
static const bool PRINT_RAW_FRAME = false;    // true = cetak hex frame untuk debug
// true  = format Serial Plotter (Tools > Serial Plotter), grafik live tiap variabel
// false = teks lengkap untuk Serial Monitor
static const bool OUTPUT_FOR_SERIAL_PLOTTER = false;

// ===================== Data baterai =====================
// Struktur BatteryStatus ada di include/battery_status.h (dipakai juga oleh net.cpp).
uint32_t successfulReadCount = 0;
uint32_t failedReadCount = 0;
BatteryStatus battery = {};

// ===================== Protokol Bluetooth JK =====================
// Servis 0xFFE0, karakteristik 0xFFE1. Perintah 20 byte: AA 55 90 EB <perintah> ... <checksum>.
// Jawaban dirakit jadi frame 300 byte: 55 AA EB 90 <jenis> ...
//   jenis 0x02 = data sel (realtime), 0x03 = info perangkat. Angka little-endian.
static const uint8_t COMMAND_DEVICE_INFO = 0x97;
static const uint8_t COMMAND_CELL_INFO = 0x96;
static const size_t FRAME_LENGTH = 300;
static const uint8_t FRAME_TYPE_CELL_INFO = 0x02;
static const uint8_t FRAME_TYPE_DEVICE_INFO = 0x03;
static const size_t FRAME_DATA_START = 6;   // offset di bawah dihitung dari sini
static const uint8_t MAXIMUM_CELL_COUNT = 32;

// Offset data sel (relatif FRAME_DATA_START)
static const uint16_t OFFSET_CELL_VOLTAGE = 0x00;      // 32 x UINT16 mV
static const uint16_t OFFSET_CELL_ENABLED_MASK = 0x40; // UINT32
static const uint16_t OFFSET_CELL_AVERAGE = 0x44;      // UINT16 mV
static const uint16_t OFFSET_CELL_DIFFERENCE = 0x46;   // UINT16 mV
static const uint16_t OFFSET_MAXIMUM_CELL_INDEX = 0x48;// UINT8
static const uint16_t OFFSET_MINIMUM_CELL_INDEX = 0x49;// UINT8
static const uint16_t OFFSET_MOS_TEMPERATURE = 0x8A;   // INT16 0.1 C
static const uint16_t OFFSET_PACK_VOLTAGE = 0x90;      // UINT32 mV
static const uint16_t OFFSET_PACK_POWER = 0x94;        // UINT32 mW
static const uint16_t OFFSET_PACK_CURRENT = 0x98;      // INT32 mA (+ cas, - buang)
static const uint16_t OFFSET_TEMPERATURE_1 = 0x9C;     // INT16 0.1 C
static const uint16_t OFFSET_TEMPERATURE_2 = 0x9E;     // INT16 0.1 C
static const uint16_t OFFSET_ALARM = 0xA0;             // UINT32 bit alarm
static const uint16_t OFFSET_BALANCE_CURRENT = 0xA4;   // INT16 mA
static const uint16_t OFFSET_BALANCE_STATE = 0xA6;     // UINT8
static const uint16_t OFFSET_STATE_OF_CHARGE = 0xA7;   // UINT8 %
static const uint16_t OFFSET_REMAINING_CAPACITY = 0xA8;// INT32 mAh
static const uint16_t OFFSET_FULL_CAPACITY = 0xAC;     // UINT32 mAh
static const uint16_t OFFSET_CYCLE_COUNT = 0xB0;       // UINT32
static const uint16_t OFFSET_STATE_OF_HEALTH = 0xB8;   // UINT8 %
static const uint16_t OFFSET_RUN_TIME = 0xBC;          // UINT32 detik
static const uint16_t OFFSET_CHARGE_ENABLED = 0xC0;    // UINT8
static const uint16_t OFFSET_DISCHARGE_ENABLED = 0xC1; // UINT8

// Nama bit alarm (belum dicek ke dokumen resmi JK)
static const char *const ALARM_NAMES[24] = {
  "resistansi kabel balance", "MOS over temp", "jumlah sel tidak cocok", "sensor arus error",
  "sel over voltage", "pack over voltage", "over current cas", "short circuit cas",
  "over temp cas", "under temp cas", "komunikasi koprosesor", "sel under voltage",
  "pack under voltage", "over current buang", "short circuit buang", "over temp buang",
  "MOS cas", "MOS buang", "GPS lepas", "ganti password", "gagal nyalakan buang",
  "baterai over temp", "sensor suhu anomali", "modul paralel anomali",
};

// ===================== Baca angka dari frame =====================
static const uint8_t *cellData = nullptr;   // menunjuk ke frame + FRAME_DATA_START

static uint8_t readUnsigned8(uint16_t offset) { return cellData[offset]; }
static uint16_t readUnsigned16(uint16_t offset) {
  return uint16_t(cellData[offset]) | (uint16_t(cellData[offset + 1]) << 8);
}
static int16_t readSigned16(uint16_t offset) { return int16_t(readUnsigned16(offset)); }
static uint32_t readUnsigned32(uint16_t offset) {
  return uint32_t(cellData[offset]) | (uint32_t(cellData[offset + 1]) << 8) |
         (uint32_t(cellData[offset + 2]) << 16) | (uint32_t(cellData[offset + 3]) << 24);
}
static int32_t readSigned32(uint16_t offset) { return int32_t(readUnsigned32(offset)); }

static bool isCellEnabled(uint8_t cell, uint32_t enabledMask, uint16_t millivolt) {
  return enabledMask ? (enabledMask >> cell) & 1 : millivolt > 0;
}

// ===================== Isi variabel global =====================
static void updateBatteryStatus() {
  uint32_t enabledMask = readUnsigned32(OFFSET_CELL_ENABLED_MASK);
  battery.cellCount = 0;
  battery.cellMinimumVoltage = 99.0f;
  battery.cellMaximumVoltage = 0.0f;
  for (uint8_t cell = 0; cell < MAXIMUM_CELL_COUNT; cell++) {
    uint16_t millivolt = readUnsigned16(OFFSET_CELL_VOLTAGE + cell * 2);
    bool enabled = isCellEnabled(cell, enabledMask, millivolt);
    battery.cellVoltage[cell] = enabled ? millivolt / 1000.0f : 0.0f;
    if (!enabled) continue;
    battery.cellCount++;
    battery.cellMinimumVoltage = min(battery.cellMinimumVoltage, battery.cellVoltage[cell]);
    battery.cellMaximumVoltage = max(battery.cellMaximumVoltage, battery.cellVoltage[cell]);
  }
  battery.cellDifference = readUnsigned16(OFFSET_CELL_DIFFERENCE);
  battery.packVoltage = readUnsigned32(OFFSET_PACK_VOLTAGE) / 1000.0f;
  battery.packCurrent = readSigned32(OFFSET_PACK_CURRENT) / 1000.0f;
  battery.packPower = readUnsigned32(OFFSET_PACK_POWER) / 1000.0f;
  battery.stateOfCharge = readUnsigned8(OFFSET_STATE_OF_CHARGE);
  battery.remainingCapacity = readSigned32(OFFSET_REMAINING_CAPACITY) / 1000.0f;
  battery.mosTemperature = readSigned16(OFFSET_MOS_TEMPERATURE) / 10.0f;
  battery.temperature1 = readSigned16(OFFSET_TEMPERATURE_1) / 10.0f;
  battery.temperature2 = readSigned16(OFFSET_TEMPERATURE_2) / 10.0f;
  battery.fullCapacity = readUnsigned32(OFFSET_FULL_CAPACITY) / 1000.0f;
  battery.cycleCount = readUnsigned32(OFFSET_CYCLE_COUNT);
  battery.stateOfHealth = readUnsigned8(OFFSET_STATE_OF_HEALTH);
  battery.runTimeSeconds = readUnsigned32(OFFSET_RUN_TIME);
  battery.balanceCurrent = readSigned16(OFFSET_BALANCE_CURRENT);
  battery.balanceState = readUnsigned8(OFFSET_BALANCE_STATE);
  battery.chargeEnabled = readUnsigned8(OFFSET_CHARGE_ENABLED);
  battery.dischargeEnabled = readUnsigned8(OFFSET_DISCHARGE_ENABLED);
  battery.alarm = readUnsigned32(OFFSET_ALARM);
  battery.online = true;
}

// ===================== Tampilan =====================
static void printHex(const uint8_t *data, size_t length) {
  for (size_t index = 0; index < length; index++) {
    Serial.printf("%02X%c", data[index], index + 1 < length ? ' ' : '\n');
  }
}

static void printText(const char *label, const uint8_t *frame, size_t offset, size_t length) {
  char text[24] = {};
  for (size_t index = 0; index < length && index < sizeof(text) - 1; index++) {
    uint8_t value = frame[offset + index];
    if (value == 0) break;
    text[index] = (value >= 32 && value < 127) ? char(value) : '.';
  }
  Serial.printf("  %-12s %s\n", label, text);
}

// Satu baris "nama:nilai" dipisah koma = format Serial Plotter Arduino IDE 2
static void printForSerialPlotter() {
  Serial.printf("PackVoltage:%.2f,PackCurrent:%.2f,SOC:%u,CellMinimum:%.3f,CellMaximum:%.3f,"
                "CellDifference_mV:%u,MosTemperature:%.1f,Temperature1:%.1f,Temperature2:%.1f\n",
                battery.packVoltage, battery.packCurrent, battery.stateOfCharge,
                battery.cellMinimumVoltage, battery.cellMaximumVoltage, battery.cellDifference,
                battery.mosTemperature, battery.temperature1, battery.temperature2);
}

static void printRealtimeData() {
  Serial.println("---------------- JK BMS ----------------");
  uint8_t printed = 0;
  for (uint8_t cell = 0; cell < MAXIMUM_CELL_COUNT; cell++) {
    if (battery.cellVoltage[cell] <= 0.0f) continue;
    printed++;
    Serial.printf("Sel %2u: %.3f V%s", cell + 1, battery.cellVoltage[cell], (printed % 4 == 0) ? "\n" : "   ");
  }
  if (printed % 4 != 0) Serial.println();

  Serial.printf("Jumlah sel %u | rata-rata %.3f V | selisih %u mV | maks sel %u, min sel %u\n",
                battery.cellCount, readUnsigned16(OFFSET_CELL_AVERAGE) / 1000.0f, battery.cellDifference,
                readUnsigned8(OFFSET_MAXIMUM_CELL_INDEX) + 1, readUnsigned8(OFFSET_MINIMUM_CELL_INDEX) + 1);
  Serial.printf("Pack %.2f V | arus %.2f A | daya %.1f W\n",
                battery.packVoltage, battery.packCurrent, battery.packPower);
  Serial.printf("SOC %u %% | sisa %.2f Ah / %.2f Ah | siklus %u | SOH %u %%\n",
                battery.stateOfCharge, battery.remainingCapacity,
                readUnsigned32(OFFSET_FULL_CAPACITY) / 1000.0f,
                unsigned(readUnsigned32(OFFSET_CYCLE_COUNT)), readUnsigned8(OFFSET_STATE_OF_HEALTH));
  Serial.printf("Suhu MOS %.1f C | T1 %.1f C | T2 %.1f C\n",
                battery.mosTemperature, battery.temperature1, battery.temperature2);
  Serial.printf("Cas %s | Buang %s | Balance %u (%d mA) | nyala %u jam\n",
                battery.chargeEnabled ? "ON" : "OFF", battery.dischargeEnabled ? "ON" : "OFF",
                readUnsigned8(OFFSET_BALANCE_STATE), readSigned16(OFFSET_BALANCE_CURRENT),
                unsigned(readUnsigned32(OFFSET_RUN_TIME) / 3600));

  Serial.printf("Alarm 0x%08lX", (unsigned long)battery.alarm);
  for (uint8_t bit = 0; bit < 24; bit++) {
    if ((battery.alarm >> bit) & 1) Serial.printf(" [%s]", ALARM_NAMES[bit]);
  }
  Serial.println();
}

// ===================== Bluetooth =====================
static BLEClient *bluetoothClient = nullptr;
static BLERemoteCharacteristic *bluetoothCharacteristic = nullptr;
static uint8_t frameAssembly[FRAME_LENGTH + 32];
static size_t frameAssemblyLength = 0;
static uint8_t readyFrame[FRAME_LENGTH];
static volatile bool frameReady = false;
static uint32_t lastCellFrameTime = 0;

// Dipanggil task BLE tiap potongan notifikasi; rakit sampai 300 byte lalu cek checksum.
static void onNotification(BLERemoteCharacteristic *, uint8_t *data, size_t length, bool) {
  if (length >= 4 && data[0] == 0x55 && data[1] == 0xAA && data[2] == 0xEB && data[3] == 0x90) {
    frameAssemblyLength = 0;   // awal frame baru
  }
  for (size_t index = 0; index < length && frameAssemblyLength < sizeof(frameAssembly); index++) {
    frameAssembly[frameAssemblyLength++] = data[index];
  }
  if (frameAssemblyLength < FRAME_LENGTH) return;
  uint8_t checksum = 0;
  for (size_t index = 0; index < FRAME_LENGTH - 1; index++) checksum += frameAssembly[index];
  if (checksum == frameAssembly[FRAME_LENGTH - 1] && !frameReady) {
    memcpy(readyFrame, frameAssembly, FRAME_LENGTH);
    frameReady = true;
  }
  frameAssemblyLength = 0;
}

static void sendCommand(uint8_t command) {
  uint8_t frame[20] = {0xAA, 0x55, 0x90, 0xEB, command, 0x00};
  uint8_t checksum = 0;
  for (uint8_t index = 0; index < 19; index++) checksum += frame[index];
  frame[19] = checksum;
  bluetoothCharacteristic->writeValue(frame, sizeof(frame), false);
}

static bool connectToBms() {
  static const BLEUUID SERVICE_UUID((uint16_t)0xFFE0);
  static const BLEUUID CHARACTERISTIC_UUID((uint16_t)0xFFE1);

  Serial.println("Bluetooth: memindai 6 detik ...");
  BLEScan *scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  BLEScanResults *results = scan->start(6);
  if (!results) {
    Serial.println("Bluetooth: hasil pemindaian tidak tersedia");
    return false;
  }
  BLEAddress bmsAddress;
  bool found = false;
  for (int index = 0; index < results->getCount(); index++) {
    BLEAdvertisedDevice device = results->getDevice(index);
    String name = device.getName();
    bool hasJikongService = device.haveServiceUUID() && device.isAdvertisingService(SERVICE_UUID);
    bool match = strlen(BMS_BLUETOOTH_NAME) ? name == BMS_BLUETOOTH_NAME : hasJikongService;
    if (match && !found) {
      found = true;
      bmsAddress = device.getAddress();
      Serial.printf("  ketemu \"%s\" %s rssi %d\n", name.c_str(), bmsAddress.toString().c_str(), device.getRSSI());
    }
  }
  scan->clearResults();
  if (!found) {
    Serial.println("Bluetooth: BMS tidak ketemu (aplikasi HP masih tersambung?)");
    return false;
  }

  if (!bluetoothClient) bluetoothClient = BLEDevice::createClient();
  if (!bluetoothClient->connect(bmsAddress)) {
    Serial.println("Bluetooth: gagal menyambung");
    return false;
  }
  BLERemoteService *service = bluetoothClient->getService(SERVICE_UUID);
  if (service) bluetoothCharacteristic = service->getCharacteristic(CHARACTERISTIC_UUID);
  if (!service || !bluetoothCharacteristic || !bluetoothCharacteristic->canNotify()) {
    Serial.println("Bluetooth: servis FFE0/FFE1 tidak ada");
    bluetoothClient->disconnect();
    return false;
  }
  bluetoothCharacteristic->registerForNotify(onNotification, true);

  Serial.println("Bluetooth: tersambung");
  sendCommand(COMMAND_DEVICE_INFO);
  delay(500);
  sendCommand(COMMAND_CELL_INFO);
  lastCellFrameTime = millis();
  return true;
}

static void handleFrame(const uint8_t *frame) {
  uint8_t frameType = frame[4];
  if (PRINT_RAW_FRAME) {
    Serial.printf("Frame jenis 0x%02X: ", frameType);
    printHex(frame, 64);
  }

  if (frameType == FRAME_TYPE_DEVICE_INFO) {
    Serial.println("---------- Info perangkat ----------");
    printText("Model", frame, 6, 16);
    printText("Hardware", frame, 22, 8);
    printText("Software", frame, 30, 8);
    printText("Nama", frame, 46, 16);
    return;
  }
  if (frameType != FRAME_TYPE_CELL_INFO) return;

  lastCellFrameTime = millis();
  static uint32_t lastPrintTime = 0;
  if (millis() - lastPrintTime < PRINT_INTERVAL_MS) return;
  lastPrintTime = millis();

  cellData = frame + FRAME_DATA_START;
  uint16_t firstCellMillivolt = readUnsigned16(OFFSET_CELL_VOLTAGE);
  if (firstCellMillivolt < 1000 || firstCellMillivolt > 5000) {
    failedReadCount++;
    Serial.println("Frame data sel tidak masuk akal; set PRINT_RAW_FRAME = true lalu kirim hex-nya");
    return;
  }
  successfulReadCount++;
  updateBatteryStatus();
  if (OUTPUT_FOR_SERIAL_PLOTTER) printForSerialPlotter();
  else printRealtimeData();
  netPublish(battery);   // kirim ke Node-RED (HTTP JSON atau MQTT)
}

static void updateStatusLed(bool connected) {
  static uint32_t lastToggleTime = 0;
  static bool ledOn = false;
  if (!connected) {
    ledOn = false;
  } else if (millis() - lastToggleTime >= STATUS_LED_BLINK_MS) {
    lastToggleTime = millis();
    ledOn = !ledOn;
  }
  digitalWrite(STATUS_LED_PIN, ledOn ? HIGH : LOW);
}

// ===================== Arduino =====================
void setup() {
  Serial.begin(115200);
  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  Serial.println("ESP32 - JK BMS lewat Bluetooth mulai");
  if (!BLEDevice::init("ESP32-JKBMS")) {
    Serial.println("Bluetooth: gagal menginisialisasi BLE");
  }
  netBegin();
}

void loop() {
  netLoop();
  bool connected = bluetoothClient && bluetoothClient->isConnected();
  updateStatusLed(connected);
  if (!connected) {
    battery.online = false;
    if (!connectToBms()) delay(3000);
    return;
  }
  // BMS kadang berhenti kirim; minta ulang kalau 5 detik tanpa data sel
  if (millis() - lastCellFrameTime > 5000) {
    sendCommand(COMMAND_CELL_INFO);
    lastCellFrameTime = millis();
  }
  if (frameReady) {
    handleFrame(readyFrame);
    frameReady = false;
  }
}