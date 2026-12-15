// ESP32: listens for LED commands over MQTT and reports the LED state back.
// Library needed: "PubSubClient" by Nick O'Leary (Arduino Library Manager).

#include <WiFi.h>
#include <PubSubClient.h>
#include <Arduino.h>

const char* WIFI_SSID = "DamoDob";
const char* WIFI_PASS = "Error303";
const char* MQTT_HOST = "10.147.165.207";   // the Raspberry Pi's IP address
const int   MQTT_PORT = 1883;

const int   NUM_LEDS = 2;
const int   LED_PINS[NUM_LEDS] = {26, 27};     // change to the pins your LEDs use
const char* LED_IDS[NUM_LEDS]  = {"1", "2"};   // must match LEDS in backend/main.py
bool ledOn[NUM_LEDS] = {false, false};         // current state of each LED if cant connet

WiFiClient net;                               // TCP connection
PubSubClient mqtt(net);                       // MQTT client that runs at the top of it
unsigned long lastTry = 0;

// publish state of LED i so the backend can show it
void publishState(int i) {
  char topic[32];
  snprintf(topic, sizeof(topic), "home/led/%s/state", LED_IDS[i]);
  mqtt.publish(topic, ledOn[i] ? "ON" : "OFF", true);   // retained
}

// called whenever a subscribed message arrives
void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int k = 0; k < len; k++) msg += (char)payload[k];
  msg.trim();
  msg.toUpperCase();

  // Works out which LED this message is for by matching the topic
  for (int i = 0; i < NUM_LEDS; i++) {
    char expected[32];
    snprintf(expected, sizeof(expected), "home/led/%s/set", LED_IDS[i]);
    if (strcmp(topic, expected) == 0) {
      ledOn[i] = (msg == "ON");
      digitalWrite(LED_PINS[i], ledOn[i] ? HIGH : LOW);
      Serial.printf("LED %s -> %s (GPIO %d)\n", LED_IDS[i], ledOn[i] ? "ON" : "OFF", LED_PINS[i]);
      publishState(i);   // confirm back to the Pi
    }
  }
}


void reconnectMqtt() {
  String clientId = "esp32-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(clientId.c_str())) {
    mqtt.subscribe("home/led/+/set");
    for (int i = 0; i < NUM_LEDS; i++) publishState(i);  // reports state after reconnecting
  }
}

void setup() {
  Serial.begin(115200);

  for (int i = 0; i < NUM_LEDS; i++) {
    pinMode(LED_PINS[i], OUTPUT);
    digitalWrite(LED_PINS[i], LOW);
  }

  // WiFi connect (blocks unless connected)
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print("."); }
  Serial.println("\nWiFi connected: " + WiFi.localIP().toString());

  // Tells the MQTT where the broker is
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
}


void loop() {
  if (!mqtt.connected()) { // Non-blocking retry: only try once every 5 seconds without delay
    if (millis() - lastTry > 5000) { lastTry = millis(); reconnectMqtt(); }
  } else {
    mqtt.loop();
  }
  // Add your DHT11 and LCD code here. Avoid long delay() calls so MQTT keeps running.
}