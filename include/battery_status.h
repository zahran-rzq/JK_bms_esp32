// Struktur data baterai hasil pembacaan JK BMS.
// Dipakai bersama oleh main.cpp (pembacaan BLE) dan net.cpp (kirim ke Node-RED).
#pragma once

#include <stdint.h>

struct BatteryStatus {
  bool online;
  uint8_t cellCount;
  float cellVoltage[32];      // V
  float cellMinimumVoltage;   // V
  float cellMaximumVoltage;   // V
  uint16_t cellDifference;    // mV
  float packVoltage;          // V
  float packCurrent;          // A (+ cas, - buang)
  float packPower;            // W
  uint8_t stateOfCharge;      // %
  float remainingCapacity;    // Ah
  float fullCapacity;         // Ah
  uint32_t cycleCount;
  uint8_t stateOfHealth;      // %
  uint32_t runTimeSeconds;
  float mosTemperature;       // C
  float temperature1;         // C
  float temperature2;         // C
  int16_t balanceCurrent;     // mA
  uint8_t balanceState;
  bool chargeEnabled;
  bool dischargeEnabled;
  uint32_t alarm;
};
