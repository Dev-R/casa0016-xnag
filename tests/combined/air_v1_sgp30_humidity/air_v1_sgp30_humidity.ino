// air_v1_sgp30_humidity.ino
// Combined test v1: SGP30 + humidity board on one I2C bus.
// Proves: both work together, and the SGP30 gets humidity compensation from the
// humidity board (the SGP30 datasheet recommends this for accurate TVOC).
// Wiring: BOTH sensors on 3.3V (SGP30 too, so the whole bus stays at 3.3 V),
//         both SDA to A4 (Uno) or 11 (MKR), both SCL to A5 (Uno) or 12 (MKR), common GND.
// Library: Adafruit SGP30 Sensor.
#include <Wire.h>
#include "Adafruit_SGP30.h"

const byte HUM = 0x40;           // humidity board
Adafruit_SGP30 sgp;              // SGP30 at 0x58
bool isHDC = false;

void pullupsOff() {
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);        // Uno: turn off the 5 V internal pull-ups
  digitalWrite(SCL, LOW);
#endif
}

uint16_t read16(byte ptr, int waitMs) {
  Wire.beginTransmission(HUM); Wire.write(ptr); Wire.endTransmission();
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

void setup() {
  Serial.begin(9600);
  Wire.begin();
  pullupsOff();
  if (!sgp.begin()) { Serial.println("SGP30 not found"); while (true) {} }
  pullupsOff();                  // the SGP30 library calls Wire.begin() again
  isHDC = (read16(0xFE, 10) == 0x5449);
  delay(20);
  Serial.println(isHDC ? "Air test start (humidity chip: TI HDC10xx)"
                       : "Air test start (humidity chip: SHT21 family)");
}

void loop() {
  float t, rh;
  if (isHDC) {
    t  = read16(0x00, 15) / 65536.0 * 165.0 - 40.0;
    rh = read16(0x01, 15) / 65536.0 * 100.0;
  } else {
    t  = -46.85 + 175.72 * (read16(0xF3, 85) & 0xFFFC) / 65536.0;
    rh = -6.0   + 125.0  * (read16(0xF5, 30) & 0xFFFC) / 65536.0;
  }
  sgp.setHumidity(absHumidity(t, rh));   // humidity compensation
  if (!sgp.IAQmeasure()) { Serial.println("SGP30 read failed"); }
  Serial.print("TVOC_ppb:"); Serial.print(sgp.TVOC);
  Serial.print(" RH_pct:");  Serial.print(rh, 1);
  Serial.print(" temp_C:");  Serial.println(t, 1);
  delay(850);                    // ~1 reading per second including the measurement time
}
