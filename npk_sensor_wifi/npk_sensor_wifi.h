#ifndef NPK_SENSOR_H
#define NPK_SENSOR_H

// ─────────────────────────────────────────────────────────────
//  npk_sensor_wifi.h  —  All logic, structs, WiFi, Telnet,
//                        WebSocket, Web Serial Monitor, RS485
// ─────────────────────────────────────────────────────────────

#include <Arduino.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <WebSocketsServer.h>   // install: "WebSockets" by Markus Sattler
#include <WebServer.h>

// ─────────────────────────────────────────────────────────────
//  *** CHANGE THESE TO YOUR WIFI CREDENTIALS ***
// ─────────────────────────────────────────────────────────────
const char* WIFI_SSID     = "HEMEE";
const char* WIFI_PASSWORD = "Hemanth@9035";

// ─────────────────────────────────────────────────────────────
//  PIN & PROTOCOL SETTINGS
// ─────────────────────────────────────────────────────────────
#define PIN_DE_RE    14
#define PIN_RX       16
#define PIN_TX       17
#define RS485_BAUD   4800
#define TIMEOUT_MS   1000
#define INTERVAL_MS  5000
#define TELNET_PORT  23
#define WS_PORT      8080
#define HTTP_PORT    80

// ─────────────────────────────────────────────────────────────
//  OBJECTS
// ─────────────────────────────────────────────────────────────
HardwareSerial    RS485(2);
WiFiServer        telnetServer(TELNET_PORT);
WiFiClient        telnetClient;
WebSocketsServer  wsServer(WS_PORT);
WebServer         httpServer(HTTP_PORT);

// ─────────────────────────────────────────────────────────────
//  SOIL READING STRUCT
// ─────────────────────────────────────────────────────────────
struct SoilReading {
  float moisture;
  float temperature;
  float ec;
  float ph;
  float nitrogen;
  float phosphorus;
  float potassium;
};

// ─────────────────────────────────────────────────────────────
//  MODBUS REQUEST — read 7 registers from 0x0000
//  CRC pre-calculated for: 01 03 00 00 00 07
// ─────────────────────────────────────────────────────────────
const uint8_t MODBUS_REQ[8] = {
  0x01, 0x03, 0x00, 0x00, 0x00, 0x07, 0x04, 0x08
};

// ─────────────────────────────────────────────────────────────
//  WEB SERIAL MONITOR PAGE  (served at http://<ESP32-IP>/)
// ─────────────────────────────────────────────────────────────
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Smart Farming Dashboard</title>

<style>
  * { margin: 0; padding: 0; box-sizing: border-box; }

  body {
    font-family: 'Segoe UI', sans-serif;
    background: linear-gradient(135deg, #1e3c72, #2a5298);
    color: #fff;
    display: flex;
    flex-direction: column;
    height: 100vh;
  }

  header {
    padding: 15px 20px;
    display: flex;
    justify-content: space-between;
    align-items: center;
    background: rgba(255,255,255,0.1);
    backdrop-filter: blur(10px);
  }

  header h1 {
    font-size: 1.2rem;
  }

  #status {
    padding: 6px 14px;
    border-radius: 20px;
    font-size: 0.8rem;
    background: red;
  }

  #status.connected {
    background: #00c853;
  }

  .dashboard {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
    gap: 15px;
    padding: 15px;
  }

  .card {
    background: rgba(255,255,255,0.1);
    border-radius: 15px;
    padding: 15px;
    text-align: center;
    backdrop-filter: blur(10px);
    transition: 0.3s;
  }

  .card:hover {
    transform: scale(1.05);
  }

  .card h2 {
    font-size: 0.9rem;
    margin-bottom: 8px;
    opacity: 0.8;
  }

  .card .value {
    font-size: 1.6rem;
    font-weight: bold;
  }

  #console {
    flex: 1;
    margin: 10px;
    padding: 10px;
    background: #111;
    border-radius: 10px;
    overflow-y: auto;
    font-family: monospace;
    font-size: 0.8rem;
  }

  button {
    margin: 5px;
    padding: 6px 12px;
    border: none;
    border-radius: 5px;
    background: #00c853;
    color: white;
    cursor: pointer;
  }

</style>
</head>

<body>

<header>
  <h1>🌱 Smart Farming Dashboard</h1>
  <span id="status">Disconnected</span>
</header>

<div class="dashboard">
  <div class="card"><h2>Moisture</h2><div id="moisture" class="value">--</div></div>
  <div class="card"><h2>Temperature</h2><div id="temp" class="value">--</div></div>
  <div class="card"><h2>pH</h2><div id="ph" class="value">--</div></div>
  <div class="card"><h2>Nitrogen</h2><div id="n" class="value">--</div></div>
  <div class="card"><h2>Phosphorus</h2><div id="p" class="value">--</div></div>
  <div class="card"><h2>Potassium</h2><div id="k" class="value">--</div></div>
</div>

<div style="padding:10px;">
  <button onclick="clearConsole()">Clear Log</button>
</div>

<div id="console"></div>

<script>
let ws;

function connect() {
  const host = window.location.hostname;
  ws = new WebSocket('ws://' + host + ':8080/');

  ws.onopen = () => {
    document.getElementById("status").textContent = "Connected";
    document.getElementById("status").classList.add("connected");
  };

  ws.onmessage = (event) => {
    const text = event.data;
    parseData(text);
    log(text);
  };

  ws.onclose = () => {
    document.getElementById("status").textContent = "Disconnected";
    document.getElementById("status").classList.remove("connected");
    setTimeout(connect, 3000);
  };
}

function parseData(data) {

  // Moisture
  let m = data.match(/Moisture\s*:\s*([\d.]+)/);
  if (m) document.getElementById("moisture").textContent = m[1] + " %";

  // Temperature
  let t = data.match(/Temperature\s*:\s*([\d.]+)/);
  if (t) document.getElementById("temp").textContent = t[1] + " °C";

  // pH
  let ph = data.match(/pH\s*:\s*([\d.]+)/);
  if (ph) document.getElementById("ph").textContent = ph[1];

  // Nitrogen
  let n = data.match(/Nitrogen.*:\s*([\d.]+)/);
  if (n) document.getElementById("n").textContent = n[1] + " mg/kg";

  // Phosphorus
  let p = data.match(/Phosphorus.*:\s*([\d.]+)/);
  if (p) document.getElementById("p").textContent = p[1] + " mg/kg";

  // Potassium
  let k = data.match(/Potassium.*:\s*([\d.]+)/);
  if (k) document.getElementById("k").textContent = k[1] + " mg/kg";
} 
function log(text) {
  const consoleDiv = document.getElementById("console");
  const p = document.createElement("div");
  p.textContent = text;
  consoleDiv.appendChild(p);
  consoleDiv.scrollTop = consoleDiv.scrollHeight;
}

function clearConsole() {
  document.getElementById("console").innerHTML = "";
}

connect();
</script>

</body>
</html>
)rawliteral";

// ─────────────────────────────────────────────────────────────
//  DUAL PRINT — Serial + Telnet + WebSocket
// ─────────────────────────────────────────────────────────────
void wsBroadcast(const String &msg) {
  String tmp = msg;
  wsServer.broadcastTXT(tmp);
}

void dualPrint(const String &msg) {
  Serial.print(msg);
  if (telnetClient && telnetClient.connected())
    telnetClient.print(msg);
}

void dualPrintln(const String &msg = "") {
  Serial.println(msg);
  if (telnetClient && telnetClient.connected())
    telnetClient.println(msg);
  String tmp = msg;
  wsServer.broadcastTXT(tmp);
}

// ─────────────────────────────────────────────────────────────
//  CRC-16 MODBUS
// ─────────────────────────────────────────────────────────────
uint16_t modbuscrc(const uint8_t *buf, uint8_t n) {
  uint16_t crc = 0xFFFF;
  for (uint8_t i = 0; i < n; i++) {
    crc ^= buf[i];
    for (uint8_t b = 0; b < 8; b++)
      crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
  }
  return crc;
}

// ─────────────────────────────────────────────────────────────
//  SEND MODBUS REQUEST
// ─────────────────────────────────────────────────────────────
void sendRequest() {
  digitalWrite(PIN_DE_RE, HIGH);
  delayMicroseconds(200);
  RS485.write(MODBUS_REQ, 8);
  RS485.flush();
  delayMicroseconds(200);
  digitalWrite(PIN_DE_RE, LOW);
}

// ─────────────────────────────────────────────────────────────
//  DEBUG — print raw bytes
// ─────────────────────────────────────────────────────────────
void printRawBytes(const uint8_t *buf, uint8_t len) {
  Serial.print("  RAW bytes (");
  Serial.print(len);
  Serial.print("): ");
  for (uint8_t i = 0; i < len; i++) {
    if (buf[i] < 0x10) Serial.print("0");
    Serial.print(buf[i], HEX);
    Serial.print(" ");
  }
  Serial.println();

  Serial.println("  Parsed register values (decimal):");
  for (uint8_t i = 0; i < 7; i++) {
    uint16_t val = ((uint16_t)buf[3 + i*2] << 8) | buf[4 + i*2];
    Serial.print("    reg["); Serial.print(i); Serial.print("] = ");
    Serial.println(val);
  }
}

// ─────────────────────────────────────────────────────────────
//  READ & VALIDATE SENSOR
// ─────────────────────────────────────────────────────────────
bool readSensor(SoilReading &r) {
  uint8_t buf[19];
  uint8_t idx = 0;
  unsigned long t0 = millis();

  while (millis() - t0 < TIMEOUT_MS) {
    if (RS485.available()) {
      buf[idx++] = (uint8_t)RS485.read();
      if (idx >= 19) break;
    }
  }

  if (idx < 19) return false;

  uint16_t rxCrc   = ((uint16_t)buf[18] << 8) | buf[17];
  uint16_t calcCrc = modbuscrc(buf, 17);
  if (rxCrc != calcCrc) {
    dualPrintln("[WARN] CRC mismatch, discarding.");
    return false;
  }

  if (buf[0] != 0x01 || buf[1] != 0x03 || buf[2] != 0x0E) {
    dualPrintln("[WARN] Bad Modbus header, discarding.");
    return false;
  }

  printRawBytes(buf, 19);

  uint16_t reg[7];
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 7; i++) {
    reg[i] = ((uint16_t)buf[3 + i*2] << 8) | buf[4 + i*2];
    sum += reg[i];
  }
  if (sum == 0) return false;

  r.moisture    = reg[0] / 10.0f;
  r.temperature = reg[1] / 10.0f;
  r.ec          = (float)reg[2];
  r.ph          = reg[3] / 10.0f;
  r.nitrogen    = (float)reg[4];
  r.phosphorus  = (float)reg[5];
  r.potassium   = (float)reg[6];

  if (r.moisture > 100.0f   ||
      r.temperature < -40.0f || r.temperature > 80.0f ||
      r.ph < 0.0f            || r.ph > 14.0f) {
    dualPrintln("[WARN] Values out of physical range, discarding.");
    return false;
  }

  return true;
}

// ─────────────────────────────────────────────────────────────
//  PRINT READING  (goes to Serial + Telnet + WebSocket)
// ─────────────────────────────────────────────────────────────
void printReading(const SoilReading &r) {
  // Build full block as one string for WebSocket (avoids fragmented frames)
  String block = "";
  block += "======================================\n";
  block += "       SOIL SENSOR READINGS           \n";
  block += "======================================\n";
  block += "  Moisture       : " + String(r.moisture, 1)    + " %\n";
  block += "  Temperature    : " + String(r.temperature, 1) + " deg C\n";
  block += "  EC             : " + String(r.ec, 0)          + " uS/cm\n";
  block += "  pH             : " + String(r.ph, 1)          + "\n";
  block += "  Nitrogen  (N)  : " + String(r.nitrogen, 0)    + " mg/kg\n";
  block += "  Phosphorus (P) : " + String(r.phosphorus, 0)  + " mg/kg\n";
  block += "  Potassium  (K) : " + String(r.potassium, 0)   + " mg/kg\n";
  block += "======================================\n";

  // Serial
  Serial.print(block);

  // Telnet
  if (telnetClient && telnetClient.connected())
    telnetClient.print(block);

  // WebSocket — send as one frame
  wsServer.broadcastTXT(block);
}

// ─────────────────────────────────────────────────────────────
//  WEBSOCKET EVENT HANDLER
// ─────────────────────────────────────────────────────────────
void onWsEvent(uint8_t num, WStype_t type, uint8_t *payload, size_t length) {
  if (type == WStype_CONNECTED) {
    IPAddress ip = wsServer.remoteIP(num);
    Serial.printf("[WebSocket] Client #%u connected from %s\n", num, ip.toString().c_str());
    wsServer.sendTXT(num, "=== NPK Sensor Wireless Monitor ===\n");
    wsServer.sendTXT(num, "Readings update every 5 seconds.\n\n");
  } else if (type == WStype_DISCONNECTED) {
    Serial.printf("[WebSocket] Client #%u disconnected\n", num);
  }
}

// ─────────────────────────────────────────────────────────────
//  HTTP SERVER — serve the monitor page
// ─────────────────────────────────────────────────────────────
void setupHttpServer() {
  httpServer.on("/", HTTP_GET, []() {
    httpServer.send_P(200, "text/html", INDEX_HTML);
  });
  httpServer.begin();
  Serial.println("[HTTP] Web monitor started on port 8080.");
}

// ─────────────────────────────────────────────────────────────
//  WIFI CONNECT
// ─────────────────────────────────────────────────────────────
void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint8_t tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 30) {
    delay(500);
    Serial.print(".");
    tries++;
  }

  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected!");
    Serial.print("ESP32 IP Address : "); Serial.println(WiFi.localIP());
    Serial.println();
    Serial.println("--------------------------------------------");
    Serial.println(" HOW TO VIEW SENSOR DATA WIRELESSLY:");
    Serial.println("--------------------------------------------");
    Serial.print("  Browser Monitor : http://"); Serial.println(WiFi.localIP());
    Serial.print("  Telnet (CMD)    : telnet "); Serial.print(WiFi.localIP()); Serial.println(" 23");
    Serial.print("  WebSocket port  : "); Serial.print(WiFi.localIP()); Serial.println(":81");
    Serial.println("--------------------------------------------");
    Serial.println();
  } else {
    Serial.println("[ERROR] WiFi FAILED. Check SSID/Password. Running Serial only.");
    Serial.println();
  }
}

// ─────────────────────────────────────────────────────────────
//  HANDLE TELNET CLIENT
// ─────────────────────────────────────────────────────────────
void handleTelnet() {
  if (telnetServer.hasClient()) {
    if (telnetClient && telnetClient.connected()) {
      telnetClient.stop();
      Serial.println("[Telnet] Old client dropped, new client connecting.");
    }
    telnetClient = telnetServer.accept();
    Serial.print("[Telnet] Client connected: ");
    Serial.println(telnetClient.remoteIP());

    telnetClient.println("========================================");
    telnetClient.println("  Smart Farming NPK Sensor - Telnet");
    telnetClient.println("  Readings update every 5 seconds");
    telnetClient.println("========================================");
    telnetClient.println();
  }
}

#endif // NPK_SENSOR_H
//hello