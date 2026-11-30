/*
 * all_v1_three_sensors.ino
 *
 * Purpose:
 * Combined test v1: SGP30 + humidity board + MPU accelerometer on one I2C bus.
 * Proves: all three share the bus, and one line per second carries everything the
 * nag logic needs: air (TVOC), steam (RH, temp) and fan (vibration).
 * Wiring: ALL three sensors powered from 3.3V (never 5V), common GND,
 *         all SDA to A4 (Uno) or 11 (MKR), all SCL to A5 (Uno) or 12 (MKR).
 *         Humidity board pin order is Vdd, SCL, SDA, GND.
 * Library: Adafruit SGP30 Sensor.
 */

#include <Wire.h>
#include "Adafruit_SGP30.h"

const byte HUM = 0x40;  // humidity board
const byte MPU = 0x68;  // accelerometer
const int N = 180;      // vibration samples per window (about 0.85 s)
// Fan rule with two thresholds (hysteresis), so a reading that hovers near one
// threshold does not make the answer flicker. Values from the 30 Nov run with the
// 40 mm fan resting hands-off: idle 4-5 mg, fan 10-13 mg. Tune again on the real hood.
const float FAN_ON_MG = 8.0;   // 5 windows in a row above this -> fan is ON
const float FAN_OFF_MG = 6.0;  // 3 windows in a row below this -> fan is OFF
const int ON_WINDOWS = 5;      // 5, because a hard knock rang for 3 windows in testing
const int OFF_WINDOWS = 3;

Adafruit_SGP30 sgp;  // SGP30 at 0x58
bool isHDC = false;
int windowsAbove = 0, windowsBelow = 0;
bool fanOn = false;

void pullupsOff() {
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);  // Uno: turn off the 5 V internal pull-ups
  digitalWrite(SCL, LOW);
#endif
}

// Humidity board
uint16_t read16(byte ptr, int waitMs) {
  Wire.beginTransmission(HUM);
  Wire.write(ptr);
  Wire.endTransmission();
  delay(waitMs);
  Wire.requestFrom(HUM, (byte)2);
  uint16_t hi = Wire.read(), lo = Wire.read();
  return (hi << 8) | lo;
}

// Absolute humidity in mg/m3, from temperature and relative humidity
uint32_t absHumidity(float t, float rh) {
  float ah = 216.7 * ((rh / 100.0) * 6.112 * exp((17.62 * t) / (243.12 + t)) / (273.15 + t));
  return (uint32_t)(1000.0 * ah);
}

// Accelerometer
byte readReg(byte reg) {
  Wire.beginTransmission(MPU);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU, (byte)1);
  return Wire.read();
}

// Total acceleration in milli-g (±2 g range: 16384 counts per g)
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

// Vibration = wobble (standard deviation) of the acceleration over one window, in mg
float readVibration() {
  float first = readMag();
  float sum = 0, sumSq = 0;
  for (int i = 0; i < N; i++) {
    float d = readMag() - first;
    sum += d;
    sumSq += d * d;
    delay(4);
  }

  float mean = sum / N;
  return sqrt(max(0.0, sumSq / N - mean * mean));
}

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 3000) {
  }  // MKR: wait for the Serial Monitor
  Wire.begin();
  pullupsOff();

  if (!sgp.begin()) {
    Serial.println("SGP30 not found, check wiring");
    while (true) {
    }
  }
  pullupsOff();  // the SGP30 library calls Wire.begin() again

  Wire.beginTransmission(MPU);
  Wire.write(0x6B);
  Wire.write(0x00);
  Wire.endTransmission();  // wake MPU
  delay(100);
  byte who = readReg(0x75);  // 0x71 = MPU-9250, 0x70 = MPU-6500
  if (who == 0x00 || who == 0xFF) {
    Serial.println("MPU not found, check wiring");
    while (true) {
    }
  }

  isHDC = (read16(0xFE, 10) == 0x5449);
  delay(20);
  Serial.print("All sensors start. MPU WHO_AM_I = 0x");
  Serial.print(who, HEX);
  Serial.println(isHDC ? ", humidity chip: TI HDC10xx" : ", humidity chip: SHT21 family");
}

void loop() {
  // 1) fan: one vibration window, then the "several in a row" rule with two thresholds
  float vib = readVibration();
  windowsAbove = (vib > FAN_ON_MG) ? windowsAbove + 1 : 0;
  windowsBelow = (vib < FAN_OFF_MG) ? windowsBelow + 1 : 0;
  if (windowsAbove >= ON_WINDOWS) {
    fanOn = true;
  }
  if (windowsBelow >= OFF_WINDOWS) {
    fanOn = false;
  }

  // 2) steam: temperature and humidity
  float t, rh;
  if (isHDC) {
    t = read16(0x00, 15) / 65536.0 * 165.0 - 40.0;
    rh = read16(0x01, 15) / 65536.0 * 100.0;
  } else {
    t = -46.85 + 175.72 * (read16(0xF3, 85) & 0xFFFC) / 65536.0;
    rh = -6.0 + 125.0 * (read16(0xF5, 30) & 0xFFFC) / 65536.0;
  }

  // 3) air: TVOC, with humidity compensation
  sgp.setHumidity(absHumidity(t, rh));
  if (!sgp.IAQmeasure()) {
    Serial.println("SGP30 read failed");
  }

  Serial.print("TVOC_ppb:");
  Serial.print(sgp.TVOC);
  Serial.print(" RH_pct:");
  Serial.print(rh, 1);
  Serial.print(" temp_C:");
  Serial.print(t, 1);
  Serial.print(" vib_mg:");
  Serial.print(vib, 1);
  Serial.print(" fan:");
  Serial.println(fanOn ? 1 : 0);
}
