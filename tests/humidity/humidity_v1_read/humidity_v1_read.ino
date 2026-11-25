// humidity_v1_read.ino
// Humidity test v1: asks the chip at 0x40 who it is, then reads it the right way.
// Why: the first version printed -46.8 C / -6.0 %, which is the formula applied to a raw value of 0.
//      The chip answered at 0x40 but sent zeros, so it did not understand the
//      SHT21/HTU21D commands. TI's HDC1080 shares the address and the 6-pin layout.
// Wiring: Vdd to 3.3V (never 5V), GND to GND, SDA to A4 (Uno) or 11 (MKR), SCL to A5 (Uno) or 12 (MKR).
#include <Wire.h>
const byte ADDR = 0x40;
bool isHDC = false;

// Point at a register (or send a command), wait, then read 2 bytes
uint16_t read16(byte ptr, int waitMs) {
  Wire.beginTransmission(ADDR); Wire.write(ptr); Wire.endTransmission();
  delay(waitMs);
  Wire.requestFrom(ADDR, (byte)2);
  uint16_t hi = Wire.read();
  uint16_t lo = Wire.read();
  return (hi << 8) | lo;
}

void setup() {
  Serial.begin(9600);
  Wire.begin();
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);                    // Uno: turn off the 5 V internal pull-ups
  digitalWrite(SCL, LOW);
#endif
  delay(100);
  Serial.println("Humidity test start");

  uint16_t maker = read16(0xFE, 10);         // HDC10xx: manufacturer ID register
  uint16_t dev   = read16(0xFF, 10);         // HDC10xx: device ID register
  Serial.print("Maker ID 0x"); Serial.print(maker, HEX);
  Serial.print("  Device ID 0x"); Serial.println(dev, HEX);

  isHDC = (maker == 0x5449);                 // 0x5449 is "TI" in ASCII
  if (isHDC) Serial.println("Chip: Texas Instruments HDC10xx (0x1050 = HDC1080)");
  else       Serial.println("Not a TI HDC10xx, using SHT21/HTU21D/Si7021 commands");
  delay(20);                                 // 0xFE is a soft reset on SHT21-type chips
}

void loop() {
  float t, rh;
  if (isHDC) {
    t  = read16(0x00, 15) / 65536.0 * 165.0 - 40.0;   // HDC1080 datasheet formulas
    rh = read16(0x01, 15) / 65536.0 * 100.0;
  } else {
    t  = -46.85 + 175.72 * (read16(0xF3, 85) & 0xFFFC) / 65536.0;
    rh = -6.0   + 125.0  * (read16(0xF5, 30) & 0xFFFC) / 65536.0;
  }
  Serial.print("temp_C:"); Serial.print(t, 1);
  Serial.print(" RH_pct:"); Serial.println(rh, 1);
  delay(1000);
}
