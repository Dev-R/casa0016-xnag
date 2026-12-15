/*
 * state.ino
 *
 * Purpose:
 * Decides what the nag should say: learns the room's normal air, notices when
 * a cook starts and ends, and picks one state from that.
 *
 * Functionality:
 * - learnBaseline(): during warm-up, averages the readings into baselines.
 * - updateCooking(): a cook starts when TVOC AND humidity both rise, and ends
 *   when the air has stayed calm for END_HOLD. Between cooks the baselines
 *   slowly follow the room.
 * - chooseState(): turns cooking, fan and mute into one state.
 * - stateName() / stateText(): the state as text for Serial and MQTT.
 * - printStatus(): one status line per loop for the Serial Monitor.
 */

// Warm-up: learn the baseline (simple average of the readings so far)
void learnBaseline(unsigned long now) {
  if (tvoc > 0 || now > 15000) {
    tvocBase = tvocBase == 0 ? tvoc : (tvocBase * 0.8 + tvoc * 0.2);
  }
  rhBase = rhBase == 0 ? rh : (rhBase * 0.8 + rh * 0.2);
}

// Decide whether someone is cooking, and notice when the cook has ended
void updateCooking(unsigned long now) {
  bool airUp = tvoc > tvocBase + TVOC_RISE;
  bool steam = rh > rhBase + RH_RISE;

  // "Calm" = TVOC back below 10 % of this cook's rise (at least 50 ppb) and RH nearly back.
  // Fixed after the first run: a strong source leaves TVOC hundreds of ppb up for many
  // minutes, so "back to baseline + 50" never came and the cook never ended.
  if (cooking) {
    tvocPeak = max(tvocPeak, tvoc);
  }
  float endLevel = tvocBase + max(50.0, 0.1 * (tvocPeak - tvocBase));
  bool calm = tvoc < endLevel && rh < rhBase + RH_RISE / 2;

  // A cook starts when the air changes AND there is steam
  if (!cooking && airUp && steam) {
    cooking = true;
    cookStart = now;
    calmSince = now;
    tvocPeak = tvoc;
    Serial.println(F("event: cooking started"));
  }

  if (cooking) {
    // A cook ends when the air has stayed calm for END_HOLD
    if (!calm) {
      calmSince = now;
    } else if (now - calmSince > END_HOLD) {
      cooking = false;
      muted = false;
      Serial.print(F("event: cooking ended after "));
      Serial.print((now - cookStart) / 1000);
      Serial.print(F(" s, TVOC peak "));
      Serial.println((unsigned long)tvocPeak);
    }
  } else {
    // Let the baseline follow the room only when the reading is near it.
    // Fixed 30 Nov: sanitiser alone (TVOC up, RH flat) is not cooking, and the old
    // version let the baseline creep from 16 to 20,009 ppb during it.
    if (tvoc < tvocBase + TVOC_RISE / 2) {
      tvocBase = tvocBase * 0.98 + tvoc * 0.02;
    }
    if (rh < rhBase + RH_RISE / 2) {
      rhBase = rhBase * 0.98 + rh * 0.02;
    }
  }
}

// Pick the state from what the device knows
void chooseState(unsigned long now) {
  if (!cooking) {
    state = AIR_OK;
  } else if (muted) {
    state = MUTED;
  } else if (fanOn) {
    state = COOKING;
  } else if (now - cookStart > NAG_DELAY) {
    state = FAN_OFF;
  } else {
    state = NOTICED;  // grace period: no green, no nag yet
  }
}

// One status line per loop for the Serial Monitor
void printStatus() {
  // (unsigned long), not (int): on the Uno an int stops at 32,767, and TVOC goes up to 60,000
  Serial.print(F("TVOC:"));
  Serial.print((unsigned long)tvoc);
  Serial.print(F("/"));
  Serial.print((unsigned long)tvocBase);
  Serial.print(F(" RH:"));
  Serial.print(rh, 1);
  Serial.print(F("/"));
  Serial.print(rhBase, 1);
  Serial.print(F(" vib:"));
  Serial.print(vib, 1);
  Serial.print(F(" fan:"));
  Serial.print(fanOn);
  Serial.print(F(" state:"));
  Serial.print(stateName());
  if (sensorErrors) {
    Serial.print(F(" errors:"));
    Serial.print(sensorErrors);
  }
  Serial.print(online() ? F(" net:online") : F(" net:OFFLINE"));
  Serial.print(F(" sent:"));
  Serial.print(sentCount);
  Serial.print(F(" failed:"));
  Serial.print(failCount);
  Serial.println();
}


// State name for the Serial Monitor, kept in flash (F) to save RAM
const __FlashStringHelper* stateName() {
  switch (state) {
    case WARMING_UP: return F("WARMING_UP");
    case AIR_OK: return F("AIR_OK");
    case NOTICED: return F("NOTICED");
    case COOKING: return F("COOKING");
    case FAN_OFF: return F("FAN_OFF");
    default: return F("MUTED");
  }
}

const char* stateText() {  // same names, as plain text for the JSON message
  const char* n[] = {"WARMING_UP", "AIR_OK", "NOTICED", "COOKING", "FAN_OFF", "MUTED"};
  return n[state];
}

