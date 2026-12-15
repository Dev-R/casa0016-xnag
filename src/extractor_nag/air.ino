/*
 * air.ino
 *
 * Purpose:
 * Reads the air: TVOC from the SGP30 and humidity/temperature from the
 * green humidity board.
 *
 * Functionality:
 * - Finds out which humidity chip is fitted (HDC10xx or an Si7021-type chip),
 *   because the two use different commands and formulas.
 * - Reads humidity and temperature, then passes the absolute humidity to the
 *   SGP30 so it can correct its TVOC reading.
 * - Keeps the last good values when a reading is bad (for example a wire
 *   knocked loose), and counts the error.
 *
 * Notes:
 * - The nag cannot work without the SGP30, so setup stops if it is missing.
 * - With DEBUG_SENSORS true (in the main tab) every reading also prints a
 *   "debug" line. Set it to false to keep the Serial Monitor short.
 */

// Start the air sensors
void startAir() {
  if (!sgp.begin()) {
    Serial.println(F("SGP30 not found"));
    while (true) {
    }
  }

  // Which humidity chip is on the board?
  uint16_t maker = read16(0xFE, 10);
  isHDC = (maker == 0x5449);

  debugAirStart(maker);
}

// Sensor debug: what was found at start-up
void debugAirStart(uint16_t maker) {
  if (!DEBUG_SENSORS) {
    return;
  }

  Serial.print(F("debug air: SGP30 found, serial "));
  Serial.print(sgp.serialnumber[0], HEX);
  Serial.print(sgp.serialnumber[1], HEX);
  Serial.println(sgp.serialnumber[2], HEX);

  Serial.print(F("debug air: humidity chip id 0x"));
  Serial.print(maker, HEX);
  if (maker == 0xFFFF) {
    Serial.println(F(" (no answer at 0x40, check the wires)"));
  } else if (isHDC) {
    Serial.println(F(" (HDC10xx)"));
  } else {
    Serial.println(F(" (not HDC, using Si7021-type commands)"));
  }
}

// Read one 16-bit value from the humidity chip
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

  // A bad reading keeps the last good values
  bool bad = rt == 0xFFFF || rr == 0xFFFF || h < 0 || h > 100 || t < -10 || t > 85;
  debugHumidity(rt, rr, t, h, bad);

  if (bad) {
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
    debugSgp(true);
  } else {
    sensorErrors++;
    debugSgp(false);
  }
}

// Sensor debug: raw humidity values and what they turned into
void debugHumidity(uint16_t rt, uint16_t rr, float t, float h, bool bad) {
  if (!DEBUG_SENSORS) {
    return;
  }

  Serial.print(F("debug hum: raw T 0x"));
  Serial.print(rt, HEX);
  Serial.print(F(" raw RH 0x"));
  Serial.print(rr, HEX);
  Serial.print(F(" -> "));
  Serial.print(t, 1);
  Serial.print(F(" C "));
  Serial.print(h, 1);
  Serial.print(F(" %"));

  if (rt == 0xFFFF || rr == 0xFFFF) {
    Serial.println(F(" BAD: no answer, keeping last values"));
  } else if (bad) {
    Serial.println(F(" BAD: out of range, keeping last values"));
  } else {
    Serial.println(F(" ok"));
  }
}

// Sensor debug: SGP30 reading (eCO2 is printed too, even though the nag only uses TVOC)
void debugSgp(bool ok) {
  if (!DEBUG_SENSORS) {
    return;
  }

  if (!ok) {
    Serial.println(F("debug sgp: BAD: IAQmeasure failed, keeping last TVOC"));
    return;
  }

  Serial.print(F("debug sgp: TVOC "));
  Serial.print(sgp.TVOC);
  Serial.print(F(" ppb, eCO2 "));
  Serial.print(sgp.eCO2);
  Serial.print(F(" ppm, above baseline "));
  Serial.println((long)tvoc - (long)tvocBase);
}
