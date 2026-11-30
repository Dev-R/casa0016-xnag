/*
 * mqtt_v1_hello.ino
 *
 * Purpose:
 * Steps 9-10: WiFi first, then MQTT with a simple "hello" before any real data.
 * Board: Arduino MKR WiFi 1010 only (the Uno has no WiFi).
 * Proves: the MKR joins WiFi, connects to the broker, publishes, and receives its own
 * message back (round trip). Also reconnects on its own if WiFi or MQTT drops.
 *
 * Secrets: copy arduino_secrets.example.h to arduino_secrets.h in this folder and fill
 * it in (my CASA0014 file has the same names). arduino_secrets.h is git-ignored and
 * must never be committed: `git status` should never list it.
 * Libraries: WiFiNINA, PubSubClient (Nick O'Leary).
 * WiFi/MQTT pattern based on Duncan Wilson's CASA0014 workshop sketch (CASA, UCL).
 */

#include <SPI.h>
#include <WiFiNINA.h>
#include <PubSubClient.h>
#include "arduino_secrets.h"

const char* MQTT_SERVER = "mqtt.cetools.org";  // CASA broker used in CASA0014. TODO confirm for CASA0016
const int MQTT_PORT = 1884;
// All topics start here. My own Raspberry Pi listens under student/picloud/picloud-11
// (store + dashboard), so the device publishes beneath it.
const char* TOPIC_BASE = "student/picloud/picloud-11/extractor-nag";
const unsigned long HELLO_EVERY_MS = 5000;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String clientId, topic;
unsigned long lastHello = 0, sent = 0, received = 0;

// Called when a message arrives on a topic we subscribed to
void onMessage(char* t, byte* payload, unsigned int len) {
  received++;
  Serial.print(F("<- received on "));
  Serial.print(t);
  Serial.print(F(": "));
  for (unsigned int i = 0; i < len; i++) {
    Serial.print((char)payload[i]);
  }
  Serial.println();
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }
  Serial.print(F("WiFi: joining "));
  Serial.println(SECRET_SSID);
  for (int i = 0; i < 5 && WiFi.status() != WL_CONNECTED; i++) {
    WiFi.begin(SECRET_SSID, SECRET_PASS);
    delay(3000);
    Serial.print(F("."));
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("\nWiFi: connected, IP "));
    Serial.print(WiFi.localIP());
    Serial.print(F(", signal "));
    Serial.print(WiFi.RSSI());
    Serial.println(F(" dBm"));
  } else {
    Serial.println(F("\nWiFi: failed, will retry"));  // device keeps running; we try again next loop
  }
}

void connectMQTT() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) {
    return;
  }
  Serial.print(F("MQTT: connecting to "));
  Serial.print(MQTT_SERVER);
  Serial.print(F(" as "));
  Serial.println(clientId);
  if (mqtt.connect(clientId.c_str(), SECRET_MQTTUSER, SECRET_MQTTPASS)) {
    Serial.println(F("MQTT: connected"));
    mqtt.subscribe(topic.c_str());  // listen to our own topic: proves the round trip
  } else {
    Serial.print(F("MQTT: failed, state "));
    Serial.print(mqtt.state());
    Serial.println(F(" (-2 = can't reach broker, 4 = wrong user/password, 5 = not allowed)"));
  }
}

void setup() {
  Serial.begin(9600);
  while (!Serial && millis() < 5000) {
  }
  if (WiFi.status() == WL_NO_MODULE) {
    Serial.println(F("No WiFi module: is this the MKR WiFi 1010?"));
    while (true) {
    }
  }

  byte mac[6];
  WiFi.macAddress(mac);  // unique id per board, as in CASA0014
  char macStr[13];
  sprintf(macStr, "%02X%02X%02X%02X%02X%02X", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
  clientId = "ExtractorNag_" + String(macStr);
  topic = String(TOPIC_BASE) + "/hello";

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(onMessage);
  Serial.println(F("MQTT hello test start"));
  Serial.print(F("Topic: "));
  Serial.println(topic);
}

void loop() {
  connectWiFi();
  connectMQTT();
  mqtt.loop();  // keeps the connection alive, delivers messages

  if (mqtt.connected() && millis() - lastHello > HELLO_EVERY_MS) {
    lastHello = millis();
    sent++;
    String msg = "hello " + String(sent) + " from " + clientId;
    bool ok = mqtt.publish(topic.c_str(), msg.c_str());
    Serial.print(F("-> sent "));
    Serial.print(msg);
    Serial.println(ok ? F("") : F("  (publish FAILED)"));
    Serial.print(F("   sent "));
    Serial.print(sent);
    Serial.print(F(", received back "));
    Serial.println(received);
  }
}
