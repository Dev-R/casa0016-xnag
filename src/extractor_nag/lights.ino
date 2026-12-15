/*
 * lights.ino
 *
 * Purpose:
 * Drives the 8-LED NeoPixel stick behind the light slot.
 *
 * Functionality:
 * - One dim blue LED in every quiet state ("on and watching"), blinking
 *   while warming up.
 * - Steady green when cooking with the fan on.
 * - Amber pulse (about 1 Hz) when cooking with the fan off: the nag.
 *
 * Notes:
 * - updateLight() is called often (also inside readVibration()) so the
 *   pulse stays smooth.
 */

// Start the NeoPixel stick, dimmed
void startLight() {
  strip.begin();
  strip.setBrightness(40);
  strip.show();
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
