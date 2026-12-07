// Pembuat flow Node-RED untuk dashboard JK BMS.
// Jalankan: node node-red/build-flow.js
// Menghasilkan dua file flow siap impor (Copy-Paste ke Node-RED > Import):
//   node-red/jk-bms-http.json  (ESP32 jadi web server, Node-RED yang menarik data)
//   node-red/jk-bms-mqtt.json  (ESP32 publish ke broker MQTT)
// Keduanya memakai logika pemetaan data yang sama (node "pecah data").
'use strict';

const fs = require('fs');
const path = require('path');

// Sesuaikan kalau perlu
const ESP32_URL = 'http://192.168.1.50/api/status';
const MQTT_BROKER = '192.168.1.10';
const MQTT_TOPIC = 'jkbms/status';

let idCounter = 0;
const nextId = () => 'jk' + (++idCounter).toString(16).padStart(11, '0');

const ALARM_NAMES = [
  'resistansi kabel balance', 'MOS over temp', 'jumlah sel tidak cocok', 'sensor arus error',
  'sel over voltage', 'pack over voltage', 'over current cas', 'short circuit cas',
  'over temp cas', 'under temp cas', 'komunikasi koprosesor', 'sel under voltage',
  'pack under voltage', 'over current buang', 'short circuit buang', 'over temp buang',
  'MOS cas', 'MOS buang', 'GPS lepas', 'ganti password', 'gagal nyalakan buang',
  'baterai over temp', 'sensor suhu anomali', 'modul paralel anomali',
];

// ---------------------------------------------------------------- node "pecah data"
// Satu node fungsi ini mengubah JSON dari ESP32 menjadi beberapa pesan dashboard.
// Output: 0 SOC, 1 tegangan pack, 2 arus, 3 daya, 4 suhu, 5 grafik sel,
//         6 tabel sel, 7 info perangkat, 8 alarm.
const SPLIT_FUNC = `
// ---- Pecah JSON dari ESP32 menjadi pesan untuk tiap widget dashboard ----
// Input : msg.payload = objek JSON dari /api/status atau topik MQTT
const ALARM_NAMES = ${JSON.stringify(ALARM_NAMES)};

const d = msg.payload;
if (!d || typeof d !== 'object') {
  node.warn('Payload bukan objek JSON. Cek node sebelumnya (http request / mqtt in).');
  return null;
}

// Kapan data terakhir diterima (detik)
context.set('last_seen', Date.now());

const num = (v, d0 = 1) => (typeof v === 'number' && isFinite(v)) ? v.toFixed(d0) : '-';
const flag = (v) => v ? 'ON' : 'OFF';
const online = d.online === true;

const out = new Array(9).fill(null);

// 0. Gauge SOC
out[0] = { payload: Number(d.soc) || 0 };

// 1. Gauge tegangan pack
out[1] = { payload: Number(d.pack_voltage) || 0 };

// 2. Gauge arus (negatif = discharging)
out[2] = { payload: Number(d.pack_current) || 0 };

// 3. Gauge daya
out[3] = { payload: Number(d.pack_power) || 0 };

// 4. Teks suhu
out[4] = {
  payload: 'MOS : ' + num(d.temp_mos) + ' \\u00b0C\\n' +
           'T1  : ' + num(d.temp1) + ' \\u00b0C\\n' +
           'T2  : ' + num(d.temp2) + ' \\u00b0C'
};

// 5. Grafik tegangan sel: satu pesan per sel (msg.topic = nama seri)
if (Array.isArray(d.cells)) {
  d.cells.forEach((v, i) => {
    const cellMsg = { topic: 'Sel ' + (i + 1), payload: Number(v) };
    node.send([null, null, null, null, null, cellMsg]);
  });
}

// 6. Tabel sel (min / maks / selisih)
out[6] = {
  payload: 'Jumlah sel     : ' + (d.cell_count != null ? d.cell_count : '-') + '\\n' +
           'Sel min        : ' + num(d.cell_min, 3) + ' V\\n' +
           'Sel maks       : ' + num(d.cell_max, 3) + ' V\\n' +
           'Selisih        : ' + num(d.cell_diff_mv, 0) + ' mV\\n' +
           'Sisa / penuh   : ' + num(d.remaining_ah, 1) + ' / ' + num(d.full_ah, 1) + ' Ah\\n' +
           'Siklus / SOH   : ' + (d.cycles != null ? d.cycles : '-') + ' / ' +
             (d.soh != null ? d.soh : '-') + ' %\\n' +
           'Cas / buang    : ' + flag(d.charge_enabled) + ' / ' + flag(d.discharge_enabled) + '\\n' +
           'Balance        : ' + (d.balance_state ? 'aktif' : 'mati') +
             ' (' + (d.balance_current_ma != null ? d.balance_current_ma : 0) + ' mA)'
};

// 7. Info perangkat
out[7] = {
  payload: 'Status  : ' + (online ? 'TERSAMBUNG' : 'TERPUTUS') + '\\n' +
           'Model   : ' + (d.device || '-') + '\\n' +
           'IP      : ' + (d.ip || '-') + '\\n' +
           'WiFi    : ' + (d.rssi_dbm != null ? d.rssi_dbm : '-') + ' dBm\\n' +
           'Nyala   : ' + Math.round((d.uptime_s || 0) / 60) + ' menit'
};

// 8. Alarm
let alarmText = 'AMAN';
if (d.alarm_count > 0) {
  const bits = parseInt(String(d.alarm), 16) || 0;
  const aktif = [];
  for (let b = 0; b < 24; b++) if ((bits >> b) & 1) aktif.push(ALARM_NAMES[b] || ('bit ' + b));
  alarmText = 'ALARM!\\n' + aktif.join('\\n');
}
out[8] = { payload: alarmText };

return out;
`.trim();

// ---------------------------------------------------------------- widget
const WIDGETS = [
  // [outputDariPecahData, tipeWidget, nama, properti tambahan]
  // Catatan ui_gauge klasik: "title" = label yang tampil, "label" = satuan.
  [0, 'ui_gauge', 'SOC', {
    title: 'SOC', label: '%', min: 0, max: 100, gtype: 'gage', seg1: 20, seg2: 50,
    colors: ['#CA3838', '#E6E600', '#00B500'], format: '{{value}}',
    width: 3, height: 3, order: 1,
  }],
  [1, 'ui_gauge', 'Tegangan pack', {
    title: 'Pack', label: 'V', min: 0, max: 60, gtype: 'gage', seg1: 0, seg2: 0,
    colors: ['#00B500', '#E6E600', '#CA3838'], format: '{{value | number:1}}',
    width: 3, height: 3, order: 2,
  }],
  [2, 'ui_gauge', 'Arus pack', {
    title: 'Arus', label: 'A', min: -100, max: 100, gtype: 'gage', seg1: 0, seg2: 0,
    colors: ['#3F8FD8', '#00B500', '#CA3838'], format: '{{value | number:1}}',
    width: 3, height: 3, order: 3,
  }],
  [3, 'ui_gauge', 'Daya pack', {
    title: 'Daya', label: 'W', min: -3000, max: 3000, gtype: 'gage', seg1: 0, seg2: 0,
    colors: ['#3F8FD8', '#00B500', '#CA3838'], format: '{{value | number:0}}',
    width: 3, height: 3, order: 4,
  }],
  [4, 'ui_text', 'Suhu', {
    label: 'Suhu', format: '{{msg.payload}}', layout: 'row-left',
    width: 6, height: 4, order: 5,
  }],
  [5, 'ui_chart', 'Tegangan sel', {
    label: 'Tegangan tiap sel (V)', chartType: 'line', legend: 'true',
    xformat: 'HH:mm:ss', ymin: '2.5', ymax: '3.65', interpolate: 'linear',
    dot: 'false', removeOlder: 10, removeOlderPoints: '', removeOlderUnit: '60',
    xAxisLabel: '', yAxisLabel: '',
    width: 12, height: 8, order: 6,
  }],
  [6, 'ui_text', 'Baterai', {
    label: 'Baterai', format: '{{msg.payload}}', layout: 'row-left',
    width: 6, height: 7, order: 7,
  }],
  [7, 'ui_text', 'Perangkat', {
    label: 'Perangkat', format: '{{msg.payload}}', layout: 'row-left',
    width: 6, height: 7, order: 8,
  }],
  [8, 'ui_text', 'Alarm', {
    label: 'Alarm', format: '{{msg.payload}}', layout: 'row-left',
    width: 12, height: 4, order: 9,
  }],
];

function buildFlow(source) {
  idCounter = 0;
  const tabId = nextId();
  const groupId = nextId();
  const splitId = nextId();
  const nodes = [];

  nodes.push({
    id: tabId, type: 'ui_tab', label: 'JK BMS', name: 'JK BMS',
    icon: 'dashboard', order: 1, disabled: false, hidden: false,
  });
  nodes.push({
    id: groupId, type: 'ui_group', z: '', label: 'JK BMS', name: 'Baterai',
    tab: tabId, order: 1, disp: true, width: '12', collapse: false,
  });

  // Sumber data
  if (source === 'http') {
    const injectId = nextId();
    const httpId = nextId();
    nodes.push({
      id: injectId, type: 'inject', z: tabId, name: 'tiap 2 detik',
      props: [{ p: 'payload' }, { p: 'topic', vt: 'str' }],
      repeat: '2', crontab: '', once: true, onceDelay: '2', topic: '',
      payload: '', payloadType: 'date', x: 130, y: 100, wires: [[httpId]],
    });
    nodes.push({
      id: httpId, type: 'http request', z: tabId, name: 'ambil /api/status',
      method: 'GET', ret: 'obj', paytoqs: 'ignore', url: ESP32_URL,
      tls: '', persist: false, proxy: '', insecureHTTPParser: false,
      authType: '', senderr: false, x: 340, y: 100, wires: [[splitId]],
    });
  } else {
    const mqttId = nextId();
    nodes.push({
      id: mqttId, type: 'mqtt in', z: tabId, name: MQTT_TOPIC,
      topic: MQTT_TOPIC, qos: '0', datatype: 'json', broker: 'jkbmsBroker',
      nl: false, rap: true, rh: 0, inputs: 0, x: 240, y: 100, wires: [[splitId]],
    });
    nodes.push({
      id: 'jkbmsBroker', type: 'mqtt-broker', name: 'broker MQTT',
      broker: MQTT_BROKER, port: '1883', clientid: '', autoConnect: true,
      usetls: false, protocolVersion: '4', keepalive: '60', cleansession: true,
      autoUnsubscribe: true, birthTopic: '', birthPayload: '',
      closeTopic: '', closePayload: '', willTopic: '', willPayload: '',
    });
  }

  // Node pemecah data
  nodes.push({
    id: splitId, type: 'function', z: tabId, name: 'pecah data',
    func: SPLIT_FUNC, outputs: 9, timeout: 0, noerr: 0, initialize: '',
    finalize: '', libs: [], x: 560, y: 100,
    wires: WIDGETS.map(() => []),   // diisi di bawah
  });
  const splitNode = nodes[nodes.length - 1];

  // Widget
  WIDGETS.forEach(([outputIndex, type, name, extra], i) => {
    const widgetId = nextId();
    const base = {
      id: widgetId, type, z: tabId, name, group: groupId, order: extra.order,
      width: extra.width, height: extra.height, className: '',
    };
    const props = Object.assign({}, extra, {
      order: undefined, width: undefined, height: undefined,
    });
    Object.keys(props).forEach((k) => { if (props[k] === undefined) delete props[k]; });
    nodes.push(Object.assign(base, props, {
      x: 840, y: 80 + i * 60, wires: [[]],
    }));
    splitNode.wires[outputIndex].push(widgetId);
  });

  return JSON.stringify(nodes, null, 2) + '\n';
}

const outDir = __dirname;
fs.writeFileSync(path.join(outDir, 'jk-bms-http.json'), buildFlow('http'));
fs.writeFileSync(path.join(outDir, 'jk-bms-mqtt.json'), buildFlow('mqtt'));
console.log('Dibuat: node-red/jk-bms-http.json dan node-red/jk-bms-mqtt.json');
