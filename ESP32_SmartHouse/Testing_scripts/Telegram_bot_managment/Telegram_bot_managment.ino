#include <WiFi.h>
#include <WiFiClientSecure.h>          // защищённое соединение
#include <UniversalTelegramBot.h>

const char* WIFI_NAME = "Wifi name";
const char* WIFI_PASSWORD = "Wifi password !";
const char* BOT_TOKEN = "Bot_Token";

WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);  // проверяем, что это правда Telegram
  Serial.println("\nГотово! Напишите боту");
}

void loop() {
  // Есть новые сообщения после последнего прочитанного?
  int count = bot.getUpdates(bot.last_message_received + 1);

  for (int i = 0; i < count; i++) {
    String id = bot.messages[i].chat_id;        // кто написал
    String text = bot.messages[i].text;         // что написал
    Serial.println("Сообщение: " + text);
    bot.sendMessage(id, "Вы написали: " + text + "\nВаш ID: " + id);
  }
  delay(1000);
}