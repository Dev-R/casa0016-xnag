/*
 * connections.ino
 *
 * Purpose:
 * Handles WiFi and MQTT for Extractor Nag, without ever blocking the nag.
 *
 * Functionality:
 * - startNetwork(): builds a unique client ID from the MAC address and sets
 *   up the MQTT client. It does not wait for a connection.
 * - tryConnect(): when offline, makes one WiFi/MQTT attempt every 30 s, then
 *   goes straight back to the nag.
 * - sendReading(): publishes one JSON reading (numbers as numbers, so
 *   Telegraf stores them as fields).
 * - The onboard LED shows green when online and red when offline.
 *
 * Notes:
 * - Changed from my CASA0014 version: that one waited in a loop for WiFi,
 *   which froze the light and screen. Here the device keeps nagging offline.
 *
 * Based on the CASA0014 workshop sketch by Duncan Wilson (CASA, UCL).
 * Source: https://github.com/ucl-casa-ce/casa0014/blob/c900cddb/vespera/workshop-sketch/mkr1010_mqtt_simple/connections.ino
 * Accessed: 26 October 2026
 * Reused from my own CASA0014 project: https://github.com/Dev-R/casa0014-Vespera
 */

// Prepare MQTT. The connection itself is made later, in tryConnect()
void startNetwork() {
  // Unique client ID from the MAC address
  byte mac[6];
  WiFi.macAddress(mac);
  char macStr[13];
  sprintf(macStr, "%02X%02X%02X%02X%02X%02X", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
  clientId = "ExtractorNag_" + String(macStr);

  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setBufferSize(512);  // room for the JSON message

  // First connection attempt straight away
  lastRetry = millis() - RETRY_EVERY_MS;
}

// Online means WiFi AND the MQTT broker
bool online() {
  return WiFi.status() == WL_CONNECTED && mqttClient.connected();
}

// One connection attempt every 30 s while offline
void tryConnect() {
  if (online()) {
    LedGreen();
    return;
  }
  LedRed();

  if (millis() - lastRetry < RETRY_EVERY_MS) {
    return;
  }
  lastRetry = millis();

  // WiFi first
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println(F("net: joining WiFi"));
    WiFi.begin(ssid, password);  // one attempt (a few seconds), then back to the nag
  }

  // Then the broker
  if (WiFi.status() == WL_CONNECTED && !mqttClient.connected()) {
    if (mqttClient.connect(clientId.c_str(), mqtt_username, mqtt_password)) {
      Serial.println(F("net: MQTT connected"));
      LedGreen();
    } else {
      Serial.print(F("net: MQTT failed, state "));
      Serial.println(mqttClient.state());
    }
  }
}

// One JSON message: numbers as numbers, so Telegraf stores them as fields
void sendReading() {
  if (!online()) {
    failCount++;
    return;
  }

  char msg[300];
  snprintf(msg, sizeof(msg),
           "{\"tvoc_ppb\":%lu,\"tvoc_base\":%lu,\"rh_pct\":%.1f,\"rh_base\":%.1f,\"temp_c\":%.1f,"
           "\"vib_mg\":%.1f,\"fan\":%d,\"cooking\":%d,\"muted\":%d,\"state\":\"%s\",\"state_code\":%d,"
           "\"errors\":%d,\"rssi\":%ld,\"uptime_s\":%lu}",
           (unsigned long)tvoc, (unsigned long)tvocBase, rh, rhBase, temp, vib, fanOn, cooking, muted,
           stateText(), (int)state, sensorErrors, WiFi.RSSI(), millis() / 1000);

  if (mqttClient.publish(DATA_TOPIC, msg)) {
    sentCount++;
  } else {
    failCount++;
  }
}

