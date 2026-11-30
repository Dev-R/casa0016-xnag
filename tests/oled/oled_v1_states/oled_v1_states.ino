/*
 * oled_v1_states.ino
 *
 * Purpose:
 * OLED test v1: can the screen show the Extractor Nag states clearly?
 * Board: 0.96" 128x64 I2C OLED (JMD0.96C, SSD1306 driver).
 * Wiring (pin order on the OLED is VCC, GND, SCL, SDA):
 *   VCC to 3.3V, GND to GND, SDA to A4 (Uno) or 11 (MKR), SCL to A5 (Uno) or 12 (MKR).
 * Libraries: Adafruit SSD1306 and Adafruit GFX (install both from the Library Manager).
 * Shows one big word + a bar + a small line, for each state, 3 s each.
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

Adafruit_SSD1306 oled(128, 64, &Wire, -1);  // 128x64 pixels, no reset pin

void pullupsOff() {
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);  // Uno: turn off the 5 V internal pull-ups
  digitalWrite(SCL, LOW);
#endif
}

// One screen: big word on top, a bar (0-100 %) in the middle, a small line at the bottom
void showState(const char* word, int barPct, const char* small) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);  // 12 x 16 pixels per letter, 10 letters fit
  oled.setCursor(0, 0);
  oled.print(word);
  oled.drawRect(0, 26, 128, 12, SSD1306_WHITE);  // bar outline
  oled.fillRect(2, 28, map(barPct, 0, 100, 0, 124), 8, SSD1306_WHITE);
  oled.setTextSize(1);  // 6 x 8 pixels per letter
  oled.setCursor(0, 50);
  oled.print(small);
  oled.display();  // nothing appears until this is called
}

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 3000) {
  }
  Wire.begin();
  pullupsOff();
  // Most of these boards answer at 0x3C; a few at 0x3D
  byte addr = 0x3C;
  if (!oled.begin(SSD1306_SWITCHCAPVCC, addr)) {
    addr = 0x3D;
    if (!oled.begin(SSD1306_SWITCHCAPVCC, addr)) {
      Serial.println("OLED not found (or out of memory), check wiring");
      while (true) {
      }
    }
  }
  pullupsOff();  // the library calls Wire.begin() again
  Serial.print("OLED test start at 0x");
  Serial.println(addr, HEX);
}

void loop() {
  showState("WARMING UP", 30, "Sensors settling");
  Serial.println("state: WARMING UP");
  delay(3000);
  showState("AIR OK", 10, "TVOC 2 ppb  RH 45%");
  Serial.println("state: AIR OK");
  delay(3000);
  showState("COOKING", 60, "Fan on. Thank you");
  Serial.println("state: COOKING");
  delay(3000);
  showState("FAN OFF", 90, "Air building up");
  Serial.println("state: FAN OFF");
  delay(3000);
  showState("MUTED", 0, "Until this cook ends");
  Serial.println("state: MUTED");
  delay(3000);
}
