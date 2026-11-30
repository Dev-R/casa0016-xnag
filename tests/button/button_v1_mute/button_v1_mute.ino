/*
 * button_v1_mute.ino
 *
 * Purpose:
 * Button test v1: does the mute button work? Result: it works and it is LATCHING
 * (stays in until pushed again), so the code counts every change as one push.
 * Button: red 16 mm panel-mount push button.
 * Wiring: one button tag to pin 4, the other to GND. No resistor needed:
 *         the board's internal pull-up holds pin 4 HIGH until the button pulls it LOW.
 * OLED (from step 7a) stays on the I2C bus and shows FAN OFF / MUTED on each press.
 * Libraries: Adafruit SSD1306 and Adafruit GFX.
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

const int BUTTON_PIN = 4;
const unsigned long DEBOUNCE_MS = 30;  // ignore the contact bounce for 30 ms

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool muted = false;
int presses = 0;
int lastReading = HIGH, stableState = HIGH;
unsigned long lastChange = 0, pressedAt = 0;

void pullupsOff() {
#if defined(ARDUINO_ARCH_AVR)
  digitalWrite(SDA, LOW);  // Uno: turn off the 5 V internal pull-ups on I2C
  digitalWrite(SCL, LOW);
#endif
}

void showScreen() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.print(muted ? "MUTED" : "FAN OFF");
  oled.setTextSize(1);
  oled.setCursor(0, 50);
  oled.print(muted ? "Until this cook ends" : "Press to mute");
  oled.display();
}

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 3000) {
  }
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Wire.begin();
  pullupsOff();
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED not found");
  }
  pullupsOff();
  Serial.print("Button test start. Pin 4 reads ");
  Serial.println(digitalRead(BUTTON_PIN) == HIGH ? "HIGH (released)" : "LOW (pressed or latched)");
  showScreen();
}

void loop() {
  int reading = digitalRead(BUTTON_PIN);
  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }

  // Only accept a change once the pin has been steady for DEBOUNCE_MS
  if (millis() - lastChange > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    // The red button turned out to be LATCHING: one push closes it and it stays
    // closed until the next push. So every change of state, in either direction,
    // is one push of the button and toggles mute.
    presses++;
    muted = !muted;
    Serial.print("PUSH #");
    Serial.print(presses);
    Serial.print(stableState == LOW ? " (contact closed)" : " (contact open)");
    Serial.print(", ");
    Serial.print(millis() - pressedAt);
    Serial.print(" ms since last push");
    Serial.println(muted ? "  -> MUTED" : "  -> unmuted");
    pressedAt = millis();
    showScreen();
  }
}
