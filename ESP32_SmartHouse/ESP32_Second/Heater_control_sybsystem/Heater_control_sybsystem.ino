#include "secrets.h"
#include "heater.h"
#include <DHT.h>

#define DHT_PIN 26
DHT dht(DHT_PIN, DHT22);

float target = 22.0;             // какую температуру держать
const float GAP = 0.5;           // запас, чтобы не щёлкал туда-сюда

bool autoMode = false;           // термостат включён?
bool wantOn = false;             // что должен делать обогреватель
bool needSend = true;            // команда ещё не доставлена
unsigned long lastRead = 0;
unsigned long lastGood = 0;      // когда датчик последний раз ответил
unsigned long lastSend = 0;

void want(bool on) {
  if (on != wantOn) {
    wantOn = on;
    needSend = true;
  }
}

void thermostat() {
  if (millis() - lastRead < 5000) return;
  lastRead = millis();

  float t = dht.readTemperature();
  if (!isnan(t)) {
    lastGood = millis();
    Serial.printf("Room %.1f, target %.1f, auto %s, heater %s\n",
                  t, target, autoMode ? "ON" : "OFF", wantOn ? "ON" : "OFF");
    if (autoMode && t < target - GAP) want(true);
    if (autoMode && t > target + GAP) want(false);
  } else if (millis() - lastGood > 30000) {
    Serial.println("Sensor error, heater OFF");
    want(false);
  }
}

void sendToHeater() {
  if (!needSend || WiFi.status() != WL_CONNECTED) return;
  if (lastSend != 0 && millis() - lastSend < 5000) return;
  lastSend = millis();
  if (heaterPower(wantOn)) {
    needSend = false;
    Serial.println(wantOn ? "Heater: ON" : "Heater: OFF");
  } else {
    Serial.println("Heater: no answer, retrying");
  }
}

void readKeys() {
  if (!Serial.available()) return;
  String s = Serial.readStringUntil('\n');   // читаем всю строку
  s.trim();                                  // убираем лишние пробелы
  s.replace(",", ".");                       // 23,5 -> 23.5
  if (s.length() == 0) return;

  if (s == "1") { autoMode = false; want(true); }
  else if (s == "0") { autoMode = false; want(false); }
  else if (s == "a") { autoMode = true; Serial.println("Auto ON"); }
  else {
    float t = s.toFloat();                   // текст -> число
    if (t >= 15 && t <= 28) {
      target = t;                            // новая цель
      autoMode = true;                       // сразу включаем термостат
      Serial.printf("Target: %.1f, auto ON\n", target);
    } else {
      Serial.println("Use 1, 0, a or a temperature 15-25");
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(200);
  dht.begin();
  WiFi.begin(WIFI_NAME, WIFI_PASS);
  Serial.print("Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" OK");
  Serial.println("1 = on, 0 = off, a = auto");
}

void loop() {
  readKeys();
  thermostat();
  sendToHeater();
}
