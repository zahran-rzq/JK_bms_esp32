// Pemalsu ESP32 untuk mencoba flow Node-RED tanpa hardware BMS.
// Jalankan: node node-red/mock-esp32.js
// Lalu di node "ambil /api/status" ganti URL menjadi http://localhost:8080/api/status
//
// Data berpura-pura: 16 sel, arus berayun cas/buang, SOC turun perlahan.
'use strict';

const http = require('http');
const PORT = Number(process.env.PORT || 8080);
const CELLS = 16;

let soc = 87.0;
let current = -12.5;

function build() {
  // Simulasi sederhana: cas 20 detik, buang 20 detik, bergantian
  const phase = Math.floor(Date.now() / 20000) % 2;
  current = phase === 1 ? 18.4 : -12.5;
  soc = Math.min(100, Math.max(0, soc + (current > 0 ? 0.01 : -0.008)));

  const cells = [];
  for (let i = 0; i < CELLS; i++) {
    const drift = Math.sin(Date.now() / 15000 + i) * 0.004;
    cells.push(Number((3.305 + i * 0.0012 + drift).toFixed(3)));
  }
  const min = Math.min(...cells);
  const max = Math.max(...cells);

  return {
    device: 'JK-BD6A24S10P (mock)',
    online: true,
    ip: '192.168.1.50',
    mac: 'AA:BB:CC:DD:EE:FF',
    uptime_s: Math.round(process.uptime()),
    rssi_dbm: -58,
    pack_voltage: Number(cells.reduce((a, b) => a + b, 0).toFixed(3)),
    pack_current: current,
    pack_power: Number(Math.abs(current * cells.reduce((a, b) => a + b, 0)).toFixed(1)),
    soc: Number(soc.toFixed(0)),
    remaining_ah: Number((soc * 1.2).toFixed(1)),
    full_ah: 120,
    cycles: 42,
    soh: 99,
    runtime_s: Math.round(process.uptime()),
    cell_count: CELLS,
    cell_min: min,
    cell_max: max,
    cell_diff_mv: Math.round((max - min) * 1000),
    temp_mos: Number((28 + Math.sin(Date.now() / 30000) * 2).toFixed(1)),
    temp1: 25.1,
    temp2: 25.0,
    charge_enabled: true,
    discharge_enabled: true,
    balance_current_ma: 0,
    balance_state: 0,
    alarm: '0x00000000',
    alarm_count: 0,
    cells,
  };
}

http.createServer((req, res) => {
  if (req.url.startsWith('/api/status')) {
    res.writeHead(200, {
      'content-type': 'application/json',
      'access-control-allow-origin': '*',
    });
    res.end(JSON.stringify(build()));
    return;
  }
  res.writeHead(200, { 'content-type': 'text/plain' });
  res.end('Mock ESP32 JK BMS. Data: /api/status\n');
}).listen(PORT, '0.0.0.0', () => {
  console.log('Mock ESP32 jalan di http://localhost:' + PORT + '/api/status');
  console.log('Di Node-RED, arahkan node "http request" ke alamat itu.');
});
