/*
 * fan.ino
 *
 * Purpose:
 * Tells whether the hood fan is running, from the vibration it makes.
 *
 * Functionality:
 * - Reads the MPU-6500 accelerometer 180 times over about 0.85 s.
 * - The vibration level is the standard deviation of the acceleration
 *   magnitude, in mg.
 * - Fan rule with hysteresis: on after ON_WINDOWS readings above FAN_ON_MG,
 *   off after OFF_WINDOWS readings below FAN_OFF_MG, so it does not flicker.
 *
 * Notes:
 * - The board must be glued hard to the box wall that touches the hood.
 *   Foam tape soaks up the vibration.
 * - The light and button are kept alive inside the reading loop.
 * - With DEBUG_SENSORS true (in the main tab) every reading also prints a
 *   "debug" line. Set it to false to keep the Serial Monitor short.
 */

// Wake the accelerometer
void startFan() {
  Wire.beginTransmission(MPU);
  Wire.write(0x6B);
  Wire.write(0x00);
  byte result = Wire.endTransmission();

  debugFanStart(result);
}

// Sensor debug: did the accelerometer answer, and which chip is it?
void debugFanStart(byte result) {
  if (!DEBUG_SENSORS) {
    return;
  }

  // WHO_AM_I register: 0x70 = MPU-6500, 0x71 = MPU-9250
  Wire.beginTransmission(MPU);
  Wire.write(0x75);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU, (byte)1);
  byte who = Wire.available() ? Wire.read() : 0xFF;

  Serial.print(F("debug fan: MPU wake "));
  Serial.print(result == 0 ? F("ok") : F("FAILED (no answer at 0x68)"));
  Serial.print(F(", WHO_AM_I 0x"));
  Serial.println(who, HEX);
}

// Size of the acceleration, in mg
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

// How much the hood is shaking (about 0.85 s)
float readVibration() {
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

// Fan rule: on after enough windows above the upper threshold,
// off after enough windows below the lower one
void updateFan() {
  windowsAbove = (vib > FAN_ON_MG) ? windowsAbove + 1 : 0;
  windowsBelow = (vib < FAN_OFF_MG) ? windowsBelow + 1 : 0;

  bool wasOn = fanOn;

  if (windowsAbove >= ON_WINDOWS) {
    fanOn = true;
  }
  if (windowsBelow >= OFF_WINDOWS) {
    fanOn = false;
  }

  debugFan(wasOn);
}

// Sensor debug: the vibration and how close the fan rule is to switching
void debugFan(bool wasOn) {
  if (!DEBUG_SENSORS) {
    return;
  }

  Serial.print(F("debug fan: vib "));
  Serial.print(vib, 1);
  Serial.print(F(" mg (on > "));
  Serial.print(FAN_ON_MG, 1);
  Serial.print(F(", off < "));
  Serial.print(FAN_OFF_MG, 1);
  Serial.print(F(") above "));
  Serial.print(windowsAbove);
  Serial.print(F("/"));
  Serial.print(ON_WINDOWS);
  Serial.print(F(" below "));
  Serial.print(windowsBelow);
  Serial.print(F("/"));
  Serial.print(OFF_WINDOWS);
  Serial.println(fanOn ? F(" fan:on") : F(" fan:off"));

  if (fanOn != wasOn) {
    Serial.println(fanOn ? F("event: fan turned ON") : F("event: fan turned OFF"));
  }
}
