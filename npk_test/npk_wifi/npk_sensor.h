#ifndef NPK_SENSOR_H
#define NPK_SENSOR_H

// ─────────────────────────────────────────────────────────────
//  npk_sensor.h  —  All logic, structs, WiFi, Telnet, RS485
//  Keeping everything here avoids Arduino IDE preprocessor
//  bugs that cause "SoilReading not declared" errors in .ino
// ─────────────────────────────────────────────────────────────

#include <Arduino.h>
#include <HardwareSerial.h>
#include <WiFi.h>

// ─────────────────────────────────────────────────────────────
//  *** CHANGE THESE TO YOUR WIFI CREDENTIALS ***
// ─────────────────────────────────────────────────────────────
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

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

// ─────────────────────────────────────────────────────────────
//  OBJECTS
// ─────────────────────────────────────────────────────────────
HardwareSerial RS485(2);
WiFiServer     telnetServer(TELNET_PORT);
WiFiClient     telnetClient;

// ─────────────────────────────────────────────────────────────
//  SOIL READING STRUCT
//  Defined in header so Arduino preprocessor never tries to
//  forward-declare functions that use it inside the .ino file.
// ─────────────────────────────────────────────────────────────
struct SoilReading {
  float moisture;     // %
  float temperature;  // deg C
  float ec;           // uS/cm
  float ph;           // 0.0 – 14.0
  float nitrogen;     // mg/kg
  float phosphorus;   // mg/kg
  float potassium;    // mg/kg
};

// ─────────────────────────────────────────────────────────────
//  MODBUS REQUEST — read 7 registers from 0x0000
//  CRC pre-calculated for: 01 03 00 00 00 07
// ─────────────────────────────────────────────────────────────
const uint8_t MODBUS_REQ[8] = {
  0x01, 0x03, 0x00, 0x00, 0x00, 0x07, 0x04, 0x08
};

// ─────────────────────────────────────────────────────────────
//  DUAL PRINT — Serial Monitor AND Telnet at the same time
// ─────────────────────────────────────────────────────────────
void dualPrint(const String &msg) {
  Serial.print(msg);
  if (telnetClient && telnetClient.connected())
    telnetClient.print(msg);
}

void dualPrintln(const String &msg = "") {
  Serial.println(msg);
  if (telnetClient && telnetClient.connected())
    telnetClient.println(msg);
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
//  DEBUG — print raw bytes so we can verify scaling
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

  // Guard 1: enough bytes?
  if (idx < 19) return false;

  // Guard 2: CRC valid?
  uint16_t rxCrc   = ((uint16_t)buf[18] << 8) | buf[17];
  uint16_t calcCrc = modbuscrc(buf, 17);
  if (rxCrc != calcCrc) {
    dualPrintln("[WARN] CRC mismatch, discarding.");
    return false;
  }

  // Guard 3: correct Modbus header?
  if (buf[0] != 0x01 || buf[1] != 0x03 || buf[2] != 0x0E) {
    dualPrintln("[WARN] Bad Modbus header, discarding.");
    return false;
  }

  // ── Print raw bytes to Serial for verification ────────────
  printRawBytes(buf, 19);

  // Guard 4: all-zero = sensor disconnected
  uint16_t reg[7];
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 7; i++) {
    reg[i] = ((uint16_t)buf[3 + i*2] << 8) | buf[4 + i*2];
    sum += reg[i];
  }
  if (sum == 0) return false;

  // ── Scaling (see raw debug above to verify) ───────────────
  //  reg[0] = Moisture   × 0.1  → %
  //  reg[1] = Temp       × 0.1  → deg C
  //  reg[2] = EC         × 1    → uS/cm  (some sensors × 10)
  //  reg[3] = pH         × 0.1  → pH
  //  reg[4] = Nitrogen   × 1    → mg/kg
  //  reg[5] = Phosphorus × 1    → mg/kg
  //  reg[6] = Potassium  × 1    → mg/kg
  r.moisture    = reg[0] / 10.0f;
  r.temperature = reg[1] / 10.0f;
  r.ec          = (float)reg[2];
  r.ph          = reg[3] / 10.0f;
  r.nitrogen    = (float)reg[4];
  r.phosphorus  = (float)reg[5];
  r.potassium   = (float)reg[6];

  // Guard 5: physical range sanity check
  if (r.moisture > 100.0f   ||
      r.temperature < -40.0f || r.temperature > 80.0f ||
      r.ph < 0.0f            || r.ph > 14.0f) {
    dualPrintln("[WARN] Values out of physical range, discarding.");
    return false;
  }

  return true;
}

// ─────────────────────────────────────────────────────────────
//  PRINT READING
// ─────────────────────────────────────────────────────────────
void printReading(const SoilReading &r) {
  dualPrintln("======================================");
  dualPrintln("       SOIL SENSOR READINGS           ");
  dualPrintln("======================================");
  dualPrint("  Moisture       : "); dualPrint(String(r.moisture, 1));    dualPrintln(" %");
  dualPrint("  Temperature    : "); dualPrint(String(r.temperature, 1)); dualPrintln(" deg C");
  dualPrint("  EC             : "); dualPrint(String(r.ec, 0));          dualPrintln(" uS/cm");
  dualPrint("  pH             : "); dualPrintln(String(r.ph, 1));
  dualPrint("  Nitrogen  (N)  : "); dualPrint(String(r.nitrogen, 0));    dualPrintln(" mg/kg");
  dualPrint("  Phosphorus (P) : "); dualPrint(String(r.phosphorus, 0));  dualPrintln(" mg/kg");
  dualPrint("  Potassium  (K) : "); dualPrint(String(r.potassium, 0));   dualPrintln(" mg/kg");
  dualPrintln("======================================");
  dualPrintln();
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
    Serial.println("Connect via Telnet:");
    Serial.print("  Windows CMD     : telnet "); Serial.print(WiFi.localIP()); Serial.println(" 23");
    Serial.print("  Android/iOS App : IP = "); Serial.print(WiFi.localIP()); Serial.println("  Port = 23");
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
