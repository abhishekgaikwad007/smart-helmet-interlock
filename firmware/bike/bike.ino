// Bike unit (200): ESP32 receiver + relay (204) on the ignition line (206).
// Board: "ESP32 Dev Module". No extra libraries.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include "mbedtls/md.h"
#include "../../core/smart_helmet_core.h"
#include "secrets.h"

const int PIN_RELAY = 23;
const bool RELAY_ACTIVE_LOW = true;   // most relay modules close when the pin is LOW
const int PIN_BUZZER = 25;
const int PIN_ENGINE = 34;            // HIGH when the engine is running (via optocoupler/divider)

struct __attribute__((packed)) WearMsg { uint8_t ver; uint8_t wear; uint32_t counter; uint8_t mac[8]; };

sh::BikeController bike(1500);
uint32_t lastCounter = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

bool macOk(const WearMsg& m) {
  uint8_t full[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const uint8_t*)SH_HMAC_KEY, strlen(SH_HMAC_KEY), (const uint8_t*)&m, 6, full);
  uint8_t diff = 0; for (int i = 0; i < 8; i++) diff |= full[i] ^ m.mac[i];   // constant-time compare
  return diff == 0;
}

void handle(const uint8_t* data, int len) {
  if (len != (int)sizeof(WearMsg)) return;
  WearMsg m; memcpy(&m, data, sizeof(m));
  if (m.ver != 1 || !macOk(m)) return;                 // reject forged messages
  portENTER_CRITICAL(&mux);
  if (sh::counterFresh(lastCounter, m.counter)) {      // reject replayed messages
    lastCounter = m.counter;
    bike.onWearMessage(m.wear == 1, millis());
  }
  portEXIT_CRITICAL(&mux);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t*, const uint8_t* data, int len) { handle(data, len); }
#else
void onRecv(const uint8_t*, const uint8_t* data, int len) { handle(data, len); }
#endif

void setRelay(bool closed) { digitalWrite(PIN_RELAY, (closed ^ RELAY_ACTIVE_LOW) ? HIGH : LOW); }

void setup() {
  Serial.begin(115200);
  pinMode(PIN_RELAY, OUTPUT); setRelay(false);          // ignition blocked at power-up
  pinMode(PIN_BUZZER, OUTPUT); pinMode(PIN_ENGINE, INPUT);
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW init failed"); return; }
  esp_now_register_recv_cb(onRecv);
  Serial.println("Bike unit ready");
}

void loop() {
  portENTER_CRITICAL(&mux);
  sh::BikeOutput o = bike.tick(millis(), digitalRead(PIN_ENGINE) == HIGH);
  portEXIT_CRITICAL(&mux);
  setRelay(o.relayClosed);
  digitalWrite(PIN_BUZZER, (o.warn && (millis() / 400) % 2) ? HIGH : LOW);   // beeping warning
  delay(20);
}
