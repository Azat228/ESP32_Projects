// Цветок: датчик почвы, температура и влажность воздуха, Telegram
//
// D34 - датчик почвы (AOUT)        D26 - DHT22
#include "secrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <DHT.h>

const int SOIL_PIN = 34;
const int DHT_PIN = 26;

// Калибровка датчика почвы
const int SOIL_DRY = 3187;                 // в воздухе
const int SOIL_WET = 1154;                 // в воде
const int WATER_LEVEL = 35;                // ниже этого процента пора поливать

DHT dht(DHT_PIN, DHT22);
WiFiClientSecure botClient;
UniversalTelegramBot bot(BOT_TOKEN, botClient);

// volatile: пишет loop(), читает задача Telegram
volatile int soil = -1;                    // влажность почвы в %, -1 = нет данных
volatile float temperature = NAN;
volatile float humidity = NAN;

// ---------- Датчики ----------

int readSoil() {
  long sum = 0;
  for (int i = 0; i < 50; i++) {
    sum += analogRead(SOIL_PIN);
    delay(5);
  }
  int raw = sum / 50;
  if (raw > SOIL_DRY + 400 || raw < SOIL_WET - 400) return -1;   // похоже на обрыв провода
  return constrain(map(raw, SOIL_DRY, SOIL_WET, 0, 100), 0, 100);
}

void updateSensors() {
  soil = readSoil();
  temperature = dht.readTemperature();
  humidity = dht.readHumidity();
  Serial.printf("Почва: %d%%  Температура: %.1f  Влажность: %.0f%%\n",
                soil, temperature, humidity);
}

// ---------- Telegram ----------

String statusText() {
  int s = soil;
  float t = temperature;
  float h = humidity;
  String text = "Почва: " + (s < 0 ? String("датчик не отвечает") : String(s) + "%");
  if (s >= 0 && s < WATER_LEVEL) text += " (пора поливать)";
  text += "\nТемпература: " + (isnan(t) ? String("нет данных") : String(t, 1) + " °C");
  text += "\nВлажность воздуха: " + (isnan(h) ? String("нет данных") : String(h, 0) + "%");
  return text;
}

bool isAllowed(String id) {
  for (const char* user : USERS) {
    if (id == user) return true;
  }
  return false;
}

// Пишем один раз, когда почва высохла. Снова - только после полива
void checkSoil() {
  static bool warned = false;
  int s = soil;
  if (s < 0) return;
  if (s < WATER_LEVEL && !warned) {
    warned = bot.sendMessage(USERS[0], "Цветок пора полить! Влажность почвы: " + String(s) + "%");
  }
  if (s > WATER_LEVEL + 10) warned = false;
}

void telegramTask(void* unused) {
  while (true) {
    if (WiFi.status() == WL_CONNECTED) {
      int count = bot.getUpdates(bot.last_message_received + 1);
      for (int i = 0; i < count; i++) {
        String id = bot.messages[i].chat_id;
        if (!isAllowed(id)) {
          Serial.println("Чужой человек пишет боту, ID: " + id);
        } else if (bot.messages[i].text == "/status") {
          bot.sendMessage(id, statusText());
        } else {
          bot.sendMessageWithReplyKeyboard(id, "Нажмите /status", "", "[[\"/status\"]]", true);
        }
      }
      checkSoil();
    }
    delay(1000);
  }
}

// ---------- Запуск ----------

void setup() {
  Serial.begin(115200);
  dht.begin();
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  botClient.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  xTaskCreate(telegramTask, "telegram", 12000, NULL, 1, NULL);
}

void loop() {
  updateSensors();
  delay(5000);
}