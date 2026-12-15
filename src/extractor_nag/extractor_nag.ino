/*
 * extractor_nag.ino
 *
 * Purpose:
 * Main program for Extractor Nag, a box on a cooker hood that notices cooking
 * from the air and nags when the extractor fan is off.
 *
 * Functionality:
 * - Starts the light, screen, sensors and network.
 * - Every loop (about 1 s): reads the air and the hood's vibration, decides
 *   whether someone is cooking and whether the fan is on, picks a state,
 *   sends a reading over MQTT and updates the light and screen.
 * - Stores the shared settings and variables used across all tabs.
 *
 * Project Structure:
 * - air.ino          SGP30 (TVOC) and humidity/temperature readings.
 * - fan.ino          Accelerometer: is the hood fan running?
 * - state.ino        Baselines, cook start/end, and the current state.
 * - button.ino       Latching mute button.
 * - lights.ino       NeoPixel stick: blue dot, amber pulse, steady green.
 * - screen.ino       OLED: one big word, a bar and one small line.
 * - connections.ino  WiFi and MQTT, without ever blocking the nag.
 * - RGBLED.ino       Onboard status LED (green online, red offline).
 *
 * States:
 * - WARMING UP  first WARMUP_MS after power-on, baselines are learned.
 * - AIR OK      nothing happening.
 * - NOTICED     cooking just detected, no fan yet (grace period).
 * - COOKING     cooking detected and the fan is running.
 * - FAN OFF     cooking detected and no fan: the nag.
 * - MUTED       nag silenced by the button until this cook ends.
 * "Cooking" means TVOC AND humidity both rise above their baselines.
 * Sanitiser alone or steam alone is not enough: cooking makes both.
 *
 * User Flow:
 * 1. Plug in USB. The light blinks blue while the sensors warm up.
 * 2. Start cooking. The screen shows COOKING? for a short grace period.
 * 3. Fan on: steady green, FAN ON. Fan off: amber pulse, FAN OFF.
 * 4. Press the button to mute the nag for this cook.
 * 5. When the air settles the cook ends and the mute resets.
 * 6. Every 10 s, and on every state change, one JSON reading goes to
 *    student/picloud/picloud-11/extractor-nag/data for my Grafana dashboard.
 *
 * Wiring (MKR WiFi 1010, all sensors and the OLED on VCC = 3.3 V):
 * - I2C SDA 11, SCL 12: SGP30 0x58, humidity 0x40, MPU-6500 0x68, OLED 0x3C.
 * - NeoPixel stick: 5V, GND, DIN to pin 6.
 * - Button: pin 4 and GND (latching, internal pull-up).
 *
 * Notes:
 * - The nag never waits for WiFi. Offline it keeps working and retries every 30 s.
 * - Secrets: copy arduino_secrets.example.h to arduino_secrets.h and fill it in.
 *   arduino_secrets.h is git-ignored and must never be committed.
 * - Built up from the test sketches in /tests; the last one was
 *   tests/combined/nag_v2_mqtt.
 * - Libraries: Adafruit SGP30, Adafruit SSD1306, Adafruit GFX, Adafruit NeoPixel,
 *   WiFiNINA, PubSubClient.
 *
 * Base WiFi/MQTT code: Duncan Wilson (CASA)
 * https://github.com/ucl-casa-ce/casa0014/tree/c900cddbd06d88c26d0962312b30b779e8cc97f2/vespera
 */

#include <SPI.h>
#include <WiFiNINA.h>
#include <PubSubClient.h>
#include "arduino_secrets.h"
#include <utility/wifi_drv.h>
#include <Wire.h>
#include "Adafruit_SGP30.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>

// Timings: demo values, the real kitchen values in brackets
const unsigned long WARMUP_MS = 20000;  // (60 s)  SGP30 warm-up and baseline
const unsigned long NAG_DELAY = 5000;   // (60 s)  cooking without the fan this long -> nag
const unsigned long END_HOLD = 10000;   // (120 s) air back near baseline this long -> cook over

// Sensor debug: true prints extra lines for the SGP30, humidity and accelerometer
const bool DEBUG_SENSORS = true;

// Cooking and fan thresholds
const int TVOC_RISE = 200;     // ppb above baseline counts as "air changed"
const float RH_RISE = 5.0;     // % RH above baseline counts as "steam"
const float FAN_ON_MG = 8.0;   // fan on above 8 mg for 5 windows,
const float FAN_OFF_MG = 6.0;  // off below 6 mg for 3 windows
const int ON_WINDOWS = 5;
const int OFF_WINDOWS = 3;

// Network settings
const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
const char* mqtt_username = SECRET_MQTTUSER;
const char* mqtt_password = SECRET_MQTTPASS;
const char* mqtt_server = "mqtt.cetools.org";
const int mqtt_port = 1884;
const char* DATA_TOPIC = "student/picloud/picloud-11/extractor-nag/data";
const unsigned long SEND_EVERY_MS = 10000;   // regular reading
const unsigned long RETRY_EVERY_MS = 30000;  // reconnect attempt when offline

// Create WiFi and MQTT client objects
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);
String clientId = "";  // unique client ID, built from the MAC address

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
Adafruit_NeoPixel strip(NUM_PIXELS, PIXEL_PIN, NEO_GRB + NEO_KHZ800);  // the stick is RGB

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

// Network timers and counters
unsigned long lastSend = 0;
unsigned long lastRetry = 0;
unsigned long sentCount = 0;
unsigned long failCount = 0;

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 3000) {
    // wait for the Serial Monitor, but not for ever
  }

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Status LED on the MKR1010 NINA module
  WiFiDrv::pinMode(25, OUTPUT);  // R
  WiFiDrv::pinMode(26, OUTPUT);  // G
  WiFiDrv::pinMode(27, OUTPUT);  // B
  LedRed();

  startLight();

  Wire.begin();
  startScreen();
  startAir();
  startFan();

  // Latching button: start from where it sits
  stableButton = lastButton = digitalRead(BUTTON_PIN);

  startNetwork();
  Serial.println(F("Extractor Nag start"));
}

void loop() {
  // 1. read the hood and the air (about 1 s)
  vib = readVibration();
  readAir();
  updateFan();

  unsigned long now = millis();

  // 2. warm-up learns the baseline, after that: is someone cooking?
  if (now < WARMUP_MS) {
    state = WARMING_UP;
    learnBaseline(now);
  } else {
    updateCooking(now);
    chooseState(now);
  }

  // 3. send: every 10 s, and at once when the state changes
  static State lastSentState = WARMING_UP;
  tryConnect();
  mqttClient.loop();

  if (millis() - lastSend > SEND_EVERY_MS || state != lastSentState) {
    lastSend = millis();
    lastSentState = state;
    sendReading();
  }

  // 4. respond
  showScreen();
  updateLight();
  printStatus();
}
