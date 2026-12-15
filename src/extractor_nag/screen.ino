/*
 * screen.ino
 *
 * Purpose:
 * Drives the 0.96" OLED (SSD1306, 128x64, I2C 0x3C).
 *
 * Functionality:
 * - One big word for the state, a bar for how far TVOC is above its
 *   baseline (or warm-up progress), and one small line of advice.
 *
 * Notes:
 * - The nag still works if the OLED is missing.
 */

// Start the OLED. The nag still works without it
void startScreen() {
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("OLED not found or out of memory"));
  }
}

// Screen
void showScreen() {
  // F("...") keeps the text in flash to save RAM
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
