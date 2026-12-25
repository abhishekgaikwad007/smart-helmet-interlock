// Helmet unit (100): ESP32 + MPU6050 + NEO-6M + SIM800L + sensors.
// Board: "ESP32 Dev Module". Libraries: TinyGPSPlus (Mikal Hart). Others are built in.
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Preferences.h>
#include <TinyGPSPlus.h>
#include "mbedtls/md.h"
#include "../../core/smart_helmet_core.h"
#include "secrets.h"

// ---- pins (see docs/wiring.md) ----
const int PIN_HEAD = 34;     // IR head sensor (104), HIGH = head present
const int PIN_STRAP = 32;    // strap switch (106) to GND, LOW = fastened
const int PIN_BUZZER = 25;   // buzzer (112) via transistor
const int PIN_VIB = 33;      // vibration motor (112) via transistor
const int PIN_BUTTON = 14;   // rider response button to GND
const int GPS_RX = 16, GPS_TX = 17;   // Serial2 (NEO-6M)
const int GSM_RX = 26, GSM_TX = 27;   // Serial1 (SIM800L)
const uint8_t MPU = 0x68;

struct __attribute__((packed)) WearMsg { uint8_t ver; uint8_t wear; uint32_t counter; uint8_t mac[8]; };

TinyGPSPlus gps;
sh::CrashDetector detector;
uint32_t counter = 0;
const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

void hmac8(const uint8_t* data, size_t len, uint8_t out[8]) {
  uint8_t full[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const uint8_t*)SH_HMAC_KEY, strlen(SH_HMAC_KEY), data, len, full);
  memcpy(out, full, 8);
}

void sendWear(bool ok) {
  WearMsg m; m.ver = 1; m.wear = ok ? 1 : 0; m.counter = ++counter;
  hmac8((uint8_t*)&m, 6, m.mac);              // MAC covers version, wear flag and counter
  esp_now_send(BROADCAST, (uint8_t*)&m, sizeof(m));
}

bool readImu(sh::Sample& s) {
  Wire.beginTransmission(MPU); Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU, 14) != 14) return false;
  int16_t v[7]; for (int i = 0; i < 7; i++) { v[i] = (Wire.read() << 8) | Wire.read(); }
  s.accel_g = {v[0] / 2048.0f, v[1] / 2048.0f, v[2] / 2048.0f};   // +-16 g
  s.gyro_dps = {v[4] / 16.4f, v[5] / 16.4f, v[6] / 16.4f};        // +-2000 dps
  return true;
}

void sendSms(const String& text) {
  Serial1.println("AT+CMGF=1"); delay(300);
  Serial1.print("AT+CMGS=\""); Serial1.print(SH_ALERT_NUMBER); Serial1.println("\""); delay(500);
  Serial1.print(text); Serial1.write(26);     // Ctrl+Z ends the message
  delay(3000);
}

void sendCrashAlert(sh::Severity sev) {
  String loc = gps.location.isValid()
      ? "https://maps.google.com/?q=" + String(gps.location.lat(), 6) + "," + String(gps.location.lng(), 6)
      : String("location unavailable");
  String msg = String("CRASH ALERT. Rider may be injured and not responding. Severity: ") +
               (sev == sh::Severity::High ? "HIGH (helmet strap open)" : "STANDARD") + ". " + loc;
  sendSms(msg);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_HEAD, INPUT); pinMode(PIN_STRAP, INPUT_PULLUP); pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT); pinMode(PIN_VIB, OUTPUT);
  Wire.begin(21, 22);
  Wire.beginTransmission(MPU); Wire.write(0x6B); Wire.write(0); Wire.endTransmission();     // wake
  Wire.beginTransmission(MPU); Wire.write(0x1C); Wire.write(0x18); Wire.endTransmission();  // +-16 g
  Wire.beginTransmission(MPU); Wire.write(0x1B); Wire.write(0x18); Wire.endTransmission();  // +-2000 dps
  Serial2.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  Serial1.begin(9600, SERIAL_8N1, GSM_RX, GSM_TX);

  Preferences p; p.begin("helmet", false);           // counter survives reboots (anti-replay)
  uint32_t boots = p.getUInt("boots", 0) + 1; p.putUInt("boots", boots); p.end();
  counter = boots << 20;

  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW init failed"); return; }
  esp_now_peer_info_t peer = {}; memcpy(peer.peer_addr, BROADCAST, 6); peer.channel = 0; peer.encrypt = false;
  esp_now_add_peer(&peer);
  Serial.println("Helmet unit ready");
}

void loop() {
  static uint32_t lastImu = 0, lastTx = 0;
  while (Serial2.available()) gps.encode(Serial2.read());
  uint32_t now = millis();
  bool head = digitalRead(PIN_HEAD) == HIGH;
  bool strap = digitalRead(PIN_STRAP) == LOW;

  if (now - lastTx >= 200) { lastTx = now; sendWear(sh::wearVerified(head, strap)); }

  if (now - lastImu >= 10) {                          // 100 Hz crash logic
    lastImu = now;
    sh::Sample s;
    if (readImu(s)) {
      float speed = gps.speed.isValid() ? gps.speed.kmph() : 30.0f;   // assume 30 km/h without a fix
      bool pressed = digitalRead(PIN_BUTTON) == LOW;
      sh::CrashOutput o = detector.update(s, speed, strap, pressed, now);
      digitalWrite(PIN_BUZZER, o.buzzer ? HIGH : LOW);
      digitalWrite(PIN_VIB, o.buzzer ? HIGH : LOW);
      if (o.sendAlert) { Serial.println("Crash confirmed: sending alert"); sendCrashAlert(o.severity); }
      if (o.stage == sh::Stage::Cancelled) Serial.println("Rider responded: alert cancelled");
      if (o.stage == sh::Stage::Dismissed) Serial.println("Event dismissed (not a crash)");
    }
  }
}
