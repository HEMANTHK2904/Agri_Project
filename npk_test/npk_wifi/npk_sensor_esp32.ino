// ============================================================
//  Smart Precision Farming - NPK Sensor + WiFi Telnet
//  ESP32 DevKit V1 + MAX485 + 7-in-1 NPK RS485 Sensor
// ============================================================
//  Wiring:
//    GPIO14 --> MAX485 DE + RE  (direction control)
//    GPIO16 --> MAX485 RO       (UART2 RX)
//    GPIO17 --> MAX485 DI       (UART2 TX)
//    MAX485 A+ --> Sensor A+
//    MAX485 B- --> Sensor B-
//    5V + GND from Buck Converter to all devices
//
//  How to connect via Telnet:
//    1. Upload code, open Serial Monitor at 115200 baud
//    2. Note the IP address printed at startup
//    3. Windows CMD  : telnet <IP> 23
//       Android App  : enter IP and port 23
//       Linux / Mac  : telnet <IP> 23
//
//  IMPORTANT: Edit WIFI_SSID and WIFI_PASSWORD in npk_sensor.h
// ============================================================

#include "npk_sensor.h"

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("========================================");
  Serial.println("  Smart Farming - NPK Sensor Reader");
  Serial.println("  GPIO14=DE/RE  GPIO16=RX  GPIO17=TX");
  Serial.println("========================================");
  Serial.println();

  pinMode(PIN_DE_RE, OUTPUT);
  digitalWrite(PIN_DE_RE, LOW);

  RS485.begin(RS485_BAUD, SERIAL_8N1, PIN_RX, PIN_TX);
  delay(200);

  connectWiFi();

  if (WiFi.status() == WL_CONNECTED) {
    telnetServer.begin();
    telnetServer.setNoDelay(true);
    Serial.println("[Telnet] Server started on port 23.");
    Serial.println();
  }

  Serial.println("Ready. Polling sensor every 5 seconds...");
  Serial.println();
}

void loop() {
  if (WiFi.status() == WL_CONNECTED)
    handleTelnet();

  while (RS485.available()) RS485.read();

  sendRequest();

  SoilReading r;
  if (readSensor(r)) {
    printReading(r);
  } else {
    dualPrintln("WARNING: No sensor data detected.");
    dualPrintln("  --> Check wiring, 5V supply, sensor address (default 0x01)");
    dualPrintln();
  }

  delay(INTERVAL_MS);
}
