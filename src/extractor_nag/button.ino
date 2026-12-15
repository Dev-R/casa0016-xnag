/*
 * button.ino
 *
 * Purpose:
 * Reads the latching mute button on pin 4.
 *
 * Functionality:
 * - A latching button stays down or up, so every change counts as one push.
 * - 30 ms debounce.
 * - A push during a cook mutes (or unmutes) the nag. The mute resets by
 *   itself when the cook ends (see state.ino).
 *
 * Notes:
 * - Called from inside readVibration() too, so a push is never missed
 *   while the accelerometer is sampling.
 */

void checkButton() {
  int r = digitalRead(BUTTON_PIN);

  // Restart the debounce timer on every raw change
  if (r != lastButton) {
    buttonChange = millis();
    lastButton = r;
  }

  // Stable for 30 ms and different from before: that is one push
  if (millis() - buttonChange > 30 && r != stableButton) {
    stableButton = r;
    if (cooking) {
      muted = !muted;
      Serial.println(muted ? F("button: MUTED") : F("button: unmuted"));
    } else {
      Serial.println(F("button: nothing to mute"));
    }
  }
}
