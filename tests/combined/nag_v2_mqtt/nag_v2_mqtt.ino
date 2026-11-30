/*
 * nag_v2_mqtt.ino
 *
 * Purpose:
 * Step 10b: the Extractor Nag from step 8c, now also sending its readings over MQTT.
 * Sensors decide the state; the NeoPixel light and the OLED respond; the button mutes.
 * Every 10 s, and at once on every state change, it publishes one JSON message to
 *   student/picloud/picloud-11/extractor-nag/data
 * where Telegraf on my Raspberry Pi stores it in InfluxDB for the Grafana dashboard.
 * The nag never waits for WiFi: if WiFi or the broker is down it keeps working offline
 * and retries the connection every 30 s.
 * Board: MKR WiFi 1010 only.
 *
 * Secrets: copy arduino_secrets.example.h to arduino_secrets.h in this folder and fill
 * it in. arduino_secrets.h is git-ignored and must never be committed.
 *
 * States (from the design critique, 25 Nov):
 *   WARMING UP : first WARMUP_MS after power-on, sensors settle, baseline is learned -> 1 blue LED blinking
 *   AIR OK     : nothing happening              -> 1 dim blue LED ("on and watching")
 *   NOTICED    : cooking just detected, no fan yet (grace period) -> 1 dim blue LED ("COOKING?")
 *   COOKING    : cooking detected, fan running  -> green steady   ("FAN ON")
 *   FAN OFF    : cooking detected, no fan       -> amber pulsing  (the nag)
 *   MUTED      : nag silenced by the button until this cook ends -> 1 dim blue LED
 * "Cooking" = TVOC rises above its baseline AND humidity rises above its baseline.
 * (Sanitiser alone or steam alone is not enough: cooking makes both.)
 *
 * Wiring (Uno shown, MKR in brackets). All sensors and the OLED on 3.3V (VCC on MKR):
 *   I2C: SDA A4 (11), SCL A5 (12)   SGP30 0x58, HDC10xx 0x40, MPU-6500 0x68, OLED 0x3C
 *   NeoPixel stick: 5V, GND, DIN to pin 6        Button: pin 4 and GND (latching)
 * Libraries: Adafruit SGP30, Adafruit SSD1306, Adafruit GFX, Adafruit NeoPixel, WiFiNINA, PubSubClient.
 * WiFi/MQTT pattern based on Duncan Wilson's CASA0014 workshop sketch (CASA, UCL).
 */

#include <Wire.h>
#include "Adafruit_SGP30.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>
#include <WiFiNINA.h>
#include <PubSubClient.h>
#include "arduino_secrets.h"

// Settings: DEMO timings, longer ones for the real kitchen in brackets
const unsigned long WARMUP_MS = 20000;  // (60 s)  SGP30 warm-up + baseline
const unsigned long NAG_DELAY = 5000;   // (60 s)  cooking without fan this long -> nag
const unsigned long END_HOLD = 10000;   // (120 s) air back near baseline this long -> cook over

// Cooking and fan thresholds
const int TVOC_RISE = 200;     // ppb above baseline counts as "air changed"
const float RH_RISE = 5.0;     // % RH above baseline counts as "steam"
const float FAN_ON_MG = 8.0;   // fan rule from step 8b: on above 8 mg for 5 windows,
const float FAN_OFF_MG = 6.0;  //                          off below 6 mg for 3 windows
const int ON_WINDOWS = 5;
const int OFF_WINDOWS = 3;

// Network settings
const char* MQTT_SERVER = "mqtt.cetools.org";
const int MQTT_PORT = 1884;
const char* DATA_TOPIC = "student/picloud/picloud-11/extractor-nag/data";
const unsigned long SEND_EVERY_MS = 10000;   // regular reading
const unsigned long RETRY_EVERY_MS = 30000;  // reconnect attempt when offline

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String clientId;

// Network timers and counters
unsigned long lastSend = 0;
unsigned long lastRetry = 0;
unsigned long sentCount = 0;
unsigned long failCount = 0;

// I2C addresses
const byte HUM = 0x40;  // humidity board
const byte MPU = 0x68;  // accelerometer

// Pins
const int BUTTON_PIN = 4;
const int PIXEL_PIN = 6;
const int NUM_PIXELS = 8;

// Parts
Adafruit_SGP30 sgp;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
Adafruit_NeoPixel strip(NUM_PIXELS, PIXEL_PIN, NEO_GRB + NEO_KHZ800);  // stick is RGB (step 6b)

// The states the nag can be in
enum State { WARMING_UP, AIR_OK, NOTICED, COOKING, FAN_OFF, MUTED };
State state = WARMING_UP;

// What the device knows right now
bool isHDC = false;  // which humidity chip answered
bool fanOn = false;
bool cooking = false;
bool muted = false;

// Fan rule counters, and a count of bad sensor readings
int windowsAbove = 0;
int windowsBelow = 0;
int sensorErrors = 0;

// Baselines (slowly follow the room when calm)
float tvocBase = 0;
float rhBase = 0;

// Latest readings
float tvoc = 0;
float rh = 0;
float temp = 0;
float vib = 0;
float tvocPeak = 0;

// Timers for the current cook
unsigned long cookStart = 0;
unsigned long calmSince = 0;

// Button debounce
int lastButton = HIGH;
int stableButton = HIGH;
unsigned long buttonChange = 0;

void pullupsOff() {
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);  // Uno: keep the I2C bus at 3.3 V
  digitalWrite(SCL, LOW);
#endif
}

// Light: called often, so the amber pulse stays smooth
void updateLight() {
  // Changed 30 Nov after testing: an all-dark stick looked broken, so every quiet state
  // now shows ONE dim blue LED ("on and watching"). Blue is used for nothing else.
  uint32_t c = 0;

  if (state == COOKING) {
    c = strip.Color(0, 160, 30);  // green steady
  }
  if (state == FAN_OFF) {  // amber, ~1 Hz pulse
    float k = 0.55 - 0.45 * cos(millis() / 1000.0 * 2 * PI);
    c = strip.Color(255 * k, 110 * k, 0);
  }

  for (int i = 0; i < NUM_PIXELS; i++) {
    strip.setPixelColor(i, c);
  }

  // Quiet states: one dim blue LED
  if (state != COOKING && state != FAN_OFF) {
    uint8_t blue = 60;  // dim steady
    if (state == WARMING_UP) {
      blue = (millis() / 500) % 2 ? 60 : 0;  // blinks while warming up
    }
    strip.setPixelColor(0, strip.Color(0, 0, blue));
  }

  strip.show();
}

// Button (latching: every change is one push)
void checkButton() {
  int r = digitalRead(BUTTON_PIN);

  // Restart the debounce timer on every raw change
  if (r != lastButton) {
    buttonChange = millis();
    lastButton = r;
  }

  // Stable for 30 ms and different from before: that is one push
  if (millis() - buttonChange > 30 && r != stableButton) {
    stableButton = r;
    if (cooking) {
      muted = !muted;
      Serial.println(muted ? F("button: MUTED") : F("button: unmuted"));
    } else {
      Serial.println(F("button: nothing to mute"));
    }
  }
}

// Sensors
uint16_t read16(byte ptr, int waitMs) {
  Wire.beginTransmission(HUM);
  Wire.write(ptr);
  Wire.endTransmission();
  delay(waitMs);

  if (Wire.requestFrom(HUM, (byte)2) != 2) {
    return 0xFFFF;  // nothing answered
  }

  uint16_t hi = Wire.read(), lo = Wire.read();
  return (hi << 8) | lo;
}

float readMag() {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU, (byte)6);

  int16_t x = (Wire.read() << 8) | Wire.read();
  int16_t y = (Wire.read() << 8) | Wire.read();
  int16_t z = (Wire.read() << 8) | Wire.read();

  return sqrt((float)x * x + (float)y * y + (float)z * z) / 16.384;
}

float readVibration() {  // ~0.85 s; light and button kept alive inside
  float first = readMag(), sum = 0, sumSq = 0;
  const int N = 180;

  for (int i = 0; i < N; i++) {
    float d = readMag() - first;
    sum += d;
    sumSq += d * d;
    if (i % 10 == 0) {
      updateLight();
      checkButton();
    }
    delay(4);
  }

  float mean = sum / N;
  return sqrt(max(0.0, sumSq / N - mean * mean));
}

void readAir() {
  uint16_t rt, rr;
  float t, h;

  // The two humidity chips use different commands and formulas
  if (isHDC) {
    rt = read16(0x00, 15);
    rr = read16(0x01, 15);
    t = rt / 65536.0 * 165.0 - 40.0;
    h = rr / 65536.0 * 100.0;
  } else {
    rt = read16(0xF3, 85);
    rr = read16(0xF5, 30);
    t = -46.85 + 175.72 * (rt & 0xFFFC) / 65536.0;
    h = -6.0 + 125.0 * (rr & 0xFFFC) / 65536.0;
  }

  // Edge case: a bad reading (wire knocked loose) keeps the last good values
  if (rt == 0xFFFF || rr == 0xFFFF || h < 0 || h > 100 || t < -10 || t > 85) {
    sensorErrors++;
  } else {
    temp = t;
    rh = h;

    // Tell the SGP30 the absolute humidity, so it can correct its reading
    float ah = 216.7 * ((rh / 100.0) * 6.112 * exp((17.62 * temp) / (243.12 + temp)) / (273.15 + temp));
    sgp.setHumidity((uint32_t)(1000.0 * ah));
  }

  if (sgp.IAQmeasure()) {
    tvoc = sgp.TVOC;
  } else {
    sensorErrors++;
  }
}

// State name for the Serial Monitor, kept in flash (F) to save RAM
const __FlashStringHelper* stateName() {
  switch (state) {
    case WARMING_UP: return F("WARMING_UP");
    case AIR_OK: return F("AIR_OK");
    case NOTICED: return F("NOTICED");
    case COOKING: return F("COOKING");
    case FAN_OFF: return F("FAN_OFF");
    default: return F("MUTED");
  }
}

const char* stateText() {  // same names, as plain text for the JSON message
  const char* n[] = {"WARMING_UP", "AIR_OK", "NOTICED", "COOKING", "FAN_OFF", "MUTED"};
  return n[state];
}

// Screen
void showScreen() {
  // F("...") keeps the text in flash, not in the Uno's 2 KB of RAM (the OLED alone needs 1 KB)
  const __FlashStringHelper* word = F("AIR OK");
  const __FlashStringHelper* line = F("Watching the air");
  int bar = constrain((int)((tvoc - tvocBase) / 20), 0, 100);  // bar = how far above baseline

  switch (state) {
    case WARMING_UP:
      word = F("WARMING UP");
      line = F("Sensors settling");
      bar = min(100UL, millis() * 100 / WARMUP_MS);
      break;
    case AIR_OK: break;
    case NOTICED:
      word = F("COOKING?");
      line = F("Turn the fan on");
      break;
    case COOKING:
      word = F("FAN ON");
      line = F("Cooking. Thank you");
      break;
    case FAN_OFF:
      word = F("FAN OFF");
      line = F("Air building up");
      break;
    case MUTED:
      word = F("MUTED");
      line = F("Until this cook ends");
      break;
  }

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  // One big word
  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.print(word);

  // Bar
  oled.drawRect(0, 26, 128, 12, SSD1306_WHITE);
  oled.fillRect(2, 28, map(bar, 0, 100, 0, 124), 8, SSD1306_WHITE);

  // One small line
  oled.setTextSize(1);
  oled.setCursor(0, 50);
  oled.print(line);

  oled.display();
}

// Network: never blocks the nag for long
bool online() {
  return WiFi.status() == WL_CONNECTED && mqtt.connected();
}

void tryConnect() {
  if (online() || millis() - lastRetry < RETRY_EVERY_MS) {
    return;
  }
  lastRetry = millis();

  // WiFi first
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println(F("net: joining WiFi"));
    WiFi.begin(SECRET_SSID, SECRET_PASS);  // one attempt (a few seconds), then back to the nag
  }

  // Then the broker
  if (WiFi.status() == WL_CONNECTED && !mqtt.connected()) {
    if (mqtt.connect(clientId.c_str(), SECRET_MQTTUSER, SECRET_MQTTPASS)) {
      Serial.println(F("net: MQTT connected"));
    } else {
      Serial.print(F("net: MQTT failed, state "));
      Serial.println(mqtt.state());
    }
  }
}

// One JSON message: numbers as numbers, so Telegraf stores them as fields
void sendReading() {
  if (!online()) {
    failCount++;
    return;
  }

  char msg[300];
  snprintf(msg, sizeof(msg),
           "{\"tvoc_ppb\":%lu,\"tvoc_base\":%lu,\"rh_pct\":%.1f,\"rh_base\":%.1f,\"temp_c\":%.1f,"
           "\"vib_mg\":%.1f,\"fan\":%d,\"cooking\":%d,\"muted\":%d,\"state\":\"%s\",\"state_code\":%d,"
           "\"errors\":%d,\"rssi\":%ld,\"uptime_s\":%lu}",
           (unsigned long)tvoc, (unsigned long)tvocBase, rh, rhBase, temp, vib, fanOn, cooking, muted,
           stateText(), (int)state, sensorErrors, WiFi.RSSI(), millis() / 1000);

  if (mqtt.publish(DATA_TOPIC, msg)) {
    sentCount++;
  } else {
    failCount++;
  }
}

// Fan rule: on after enough windows above the upper threshold,
// off after enough windows below the lower one
void updateFan() {
  windowsAbove = (vib > FAN_ON_MG) ? windowsAbove + 1 : 0;
  windowsBelow = (vib < FAN_OFF_MG) ? windowsBelow + 1 : 0;

  if (windowsAbove >= ON_WINDOWS) {
    fanOn = true;
  }
  if (windowsBelow >= OFF_WINDOWS) {
    fanOn = false;
  }
}

// Warm-up: learn the baseline (simple average of the readings so far)
void learnBaseline(unsigned long now) {
  if (tvoc > 0 || now > 15000) {
    tvocBase = tvocBase == 0 ? tvoc : (tvocBase * 0.8 + tvoc * 0.2);
  }
  rhBase = rhBase == 0 ? rh : (rhBase * 0.8 + rh * 0.2);
}

// Decide whether someone is cooking, and notice when the cook has ended
void updateCooking(unsigned long now) {
  bool airUp = tvoc > tvocBase + TVOC_RISE;
  bool steam = rh > rhBase + RH_RISE;

  // "Calm" = TVOC back below 10 % of this cook's rise (at least 50 ppb) and RH nearly back.
  // Fixed after the first run: a strong source leaves TVOC hundreds of ppb up for many
  // minutes, so "back to baseline + 50" never came and the cook never ended.
  if (cooking) {
    tvocPeak = max(tvocPeak, tvoc);
  }
  float endLevel = tvocBase + max(50.0, 0.1 * (tvocPeak - tvocBase));
  bool calm = tvoc < endLevel && rh < rhBase + RH_RISE / 2;

  // A cook starts when the air changes AND there is steam
  if (!cooking && airUp && steam) {
    cooking = true;
    cookStart = now;
    calmSince = now;
    tvocPeak = tvoc;
    Serial.println(F("event: cooking started"));
  }

  if (cooking) {
    // A cook ends when the air has stayed calm for END_HOLD
    if (!calm) {
      calmSince = now;
    } else if (now - calmSince > END_HOLD) {
      cooking = false;
      muted = false;
      Serial.print(F("event: cooking ended after "));
      Serial.print((now - cookStart) / 1000);
      Serial.print(F(" s, TVOC peak "));
      Serial.println((unsigned long)tvocPeak);
    }
  } else {
    // Let the baseline follow the room only when the reading is near it.
    // Fixed 30 Nov: sanitiser alone (TVOC up, RH flat) is not cooking, and the old
    // version let the baseline creep from 16 to 20,009 ppb during it.
    if (tvoc < tvocBase + TVOC_RISE / 2) {
      tvocBase = tvocBase * 0.98 + tvoc * 0.02;
    }
    if (rh < rhBase + RH_RISE / 2) {
      rhBase = rhBase * 0.98 + rh * 0.02;
    }
  }
}

// Pick the state from what the device knows
void chooseState(unsigned long now) {
  if (!cooking) {
    state = AIR_OK;
  } else if (muted) {
    state = MUTED;
  } else if (fanOn) {
    state = COOKING;
  } else if (now - cookStart > NAG_DELAY) {
    state = FAN_OFF;
  } else {
    state = NOTICED;  // grace period: no green, no nag yet
  }
}

// One status line per loop for the Serial Monitor
void printStatus() {
  // (unsigned long), not (int): on the Uno an int stops at 32,767, and TVOC goes up to 60,000
  Serial.print(F("TVOC:"));
  Serial.print((unsigned long)tvoc);
  Serial.print(F("/"));
  Serial.print((unsigned long)tvocBase);
  Serial.print(F(" RH:"));
  Serial.print(rh, 1);
  Serial.print(F("/"));
  Serial.print(rhBase, 1);
  Serial.print(F(" vib:"));
  Serial.print(vib, 1);
  Serial.print(F(" fan:"));
  Serial.print(fanOn);
  Serial.print(F(" state:"));
  Serial.print(stateName());
  if (sensorErrors) {
    Serial.print(F(" errors:"));
    Serial.print(sensorErrors);
  }
  Serial.print(online() ? F(" net:online") : F(" net:OFFLINE"));
  Serial.print(F(" sent:"));
  Serial.print(sentCount);
  Serial.print(F(" failed:"));
  Serial.print(failCount);
  Serial.println();
}

// Start the NeoPixel stick, dimmed
void startLight() {
  strip.begin();
  strip.setBrightness(40);
  strip.show();
}

// Start the OLED. The nag still works without it
void startScreen() {
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("OLED not found or out of memory"));
  }
  pullupsOff();
}

// Start the three sensors
void startSensors() {
  // Air sensor: stop here if it is missing, the nag cannot work without it
  if (!sgp.begin()) {
    Serial.println(F("SGP30 not found"));
    while (true) {
    }
  }
  pullupsOff();

  // Wake the accelerometer
  Wire.beginTransmission(MPU);
  Wire.write(0x6B);
  Wire.write(0x00);
  Wire.endTransmission();

  // Which humidity chip is on the board?
  isHDC = (read16(0xFE, 10) == 0x5449);
}

// Prepare MQTT. The connection itself is made later, in tryConnect()
void startNetwork() {
  // Unique client ID from the MAC address
  byte mac[6];
  WiFi.macAddress(mac);
  char macStr[13];
  sprintf(macStr, "%02X%02X%02X%02X%02X%02X", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
  clientId = "ExtractorNag_" + String(macStr);

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setBufferSize(512);  // room for the JSON message

  // First connection attempt straight away
  lastRetry = millis() - RETRY_EVERY_MS;
}

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 3000) {
    // wait for the Serial Monitor, but not for ever
  }

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  startLight();

  Wire.begin();
  pullupsOff();
  startScreen();
  startSensors();

  // Latching button: start from where it sits
  stableButton = lastButton = digitalRead(BUTTON_PIN);

  startNetwork();
  Serial.println(F("Extractor Nag v2 (MQTT) start"));
}

void loop() {
  // 1) read everything (~1 s per loop)
  vib = readVibration();
  readAir();
  updateFan();

  unsigned long now = millis();

  if (now < WARMUP_MS) {
    // 2a) warm-up: learn the baseline
    state = WARMING_UP;
    learnBaseline(now);
  } else {
    // 2b) is someone cooking?
    updateCooking(now);

    // 3) choose the state
    chooseState(now);
  }

  // 4) send: every 10 s, and at once when the state changes (so the dashboard sees each change)
  static State lastSentState = WARMING_UP;
  tryConnect();
  mqtt.loop();

  if (millis() - lastSend > SEND_EVERY_MS || state != lastSentState) {
    lastSend = millis();
    lastSentState = state;
    sendReading();
  }

  // 5) respond
  showScreen();
  updateLight();
  printStatus();
}
