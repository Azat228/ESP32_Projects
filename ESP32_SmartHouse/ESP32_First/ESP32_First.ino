// Умная комната, этап 3: страница на телефоне и Telegram-бот
//
// D23 - светодиод, повторяет умную лампу WiZ
// D34 - фоторезистор               D27 - датчик движения HC-SR501
#include "secrets.h"
#include <WiFiUdp.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <base64.h>
#include "mbedtls/md.h"

const int DARK_LEVEL = 2000;               // ваш порог темноты
// -----------------------------------------
const int LIGHT_PIN = 34;
const int PIR_PIN = 27;
const int LED_PIN = 23;
const unsigned long LIGHT_TIME = 10000;    // лампа горит 10 секунд после движения

// Режимы лампы
const int MODE_AUTO = 0;                   // решают датчики
const int MODE_ON = 1;                     // всегда включена
const int MODE_OFF = 2;                    // всегда выключена

WebServer server(80);
WiFiClientSecure botClient;
UniversalTelegramBot bot(BOT_TOKEN, botClient);

volatile int mode = MODE_AUTO;             // volatile: меняют и страница, и бот
bool lightOn = false;
bool motion = false;
bool serverStarted = false;
int light = 0;
unsigned long lastMotion = 0;

// ---------- Умная лампа WiZ ----------

const int LAMP_PORT = 38899;
WiFiUDP lampUdp;
IPAddress lampAddress;                     // куда отправлять команды
int lampState = -1;                        // что лампа подтвердила: 1, 0, -1 = не знаем
int lampSent = -1;                         // что мы отправили последним
unsigned long lastLampTry = 0;
unsigned long lastSync = 0;
unsigned long lastSearch = 0;
volatile unsigned long lastReply = 0;      // когда лампа последний раз ответила

bool lampOnline() {
  return lastReply != 0 && millis() - lastReply < 15000;
}

void sendToLamp(IPAddress address, String text) {
  lampUdp.beginPacket(address, LAMP_PORT);
  lampUdp.print(text);
  lampUdp.endPacket();
}

// Подпись: HMAC-SHA256 от params с ключом из приложения WiZ
String signParams(String params) {
  uint8_t key[16], hash[32];
  for (int i = 0; i < 16; i++) {           // ключ из текста в 16 байт
    char two[3] = {LAMP_KEY[i * 2], LAMP_KEY[i * 2 + 1], 0};
    key[i] = strtol(two, NULL, 16);
  }
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, 16,
                  (const uint8_t*)params.c_str(), params.length(), hash);
  return base64::encode(hash, 32);
}

String lampCommand(bool on) {
  String params = String("{\"state\":") + (on ? "true" : "false") +
                  ",\"sigTs\":" + String((unsigned long)time(NULL)) + "}";
  return "{\"method\":\"setPilot\",\"env\":\"pro\",\"params\":" + params +
         ",\"hmac\":\"" + signParams(params) + "\"}";
}

// Читаем ответ лампы
void readLamp() {
  if (lampUdp.parsePacket() <= 0) return;
  char buffer[512];
  int length = lampUdp.read(buffer, sizeof(buffer) - 1);
  if (length <= 0) return;
  buffer[length] = 0;
  String reply = buffer;
  if (reply.indexOf("-32605") >= 0) {
    Serial.println("Лампа не приняла подпись: проверьте LAMP_KEY");
    return;
  }
  if (reply.indexOf("\"success\":true") < 0) {
    Serial.println("Лампа ответила ошибкой: " + reply);
    return;
  }
  if (reply.indexOf("\"method\":\"registration\"") >= 0) {   // ответ на поиск
    lampAddress = lampUdp.remoteIP();
    lampState = -1;
    lastReply = millis();
    Serial.println("Лампа найдена: " + lampAddress.toString());
  } else if (reply.indexOf("\"method\":\"setPilot\"") >= 0) { // команда выполнена
    lampState = lampSent;
    lastReply = millis();
  }
}

// Лампа молчит: спрашиваем всю домашнюю сеть, есть ли здесь лампа WiZ
void searchLamp() {
  if (lampOnline() || millis() - lastSearch < 3000) return;
  lastSearch = millis();
  Serial.println("Ищу лампу...");
  sendToLamp(WiFi.broadcastIP(),
             "{\"method\":\"registration\",\"params\":{\"phoneMac\":\"AAAAAAAAAAAA\","
             "\"register\":false,\"phoneIp\":\"1.2.3.4\",\"id\":\"1\"}}");
}

void updateBulb() {
  if (!serverStarted || WiFi.status() != WL_CONNECTED) return;
  readLamp();
  searchLamp();

  if (millis() - lastSync > 10000) {       // раз в 10 секунд повторяем команду
    lastSync = millis();
    lampState = -1;
  }
  bool want = lightOn;
  if (lampState == want) return;           // уже как надо
  if (millis() - lastLampTry < 1000) return;
  lastLampTry = millis();
  if (strlen(LAMP_KEY) != 32) {
    Serial.println("LAMP_KEY должен быть из 32 символов");
    return;
  }
  if (time(NULL) < 1700000000) {           // без точного времени подпись не примут
    Serial.println("Жду точное время из интернета...");
    return;
  }

  lampSent = want;
  sendToLamp(lampAddress, lampCommand(want));
}

// ---------- Датчики и лампа ----------

void updateLamp() {
  light = analogRead(LIGHT_PIN);
  motion = digitalRead(PIR_PIN);
  bool dark = light < DARK_LEVEL;

  if (mode == MODE_ON) {
    lightOn = true;
    lastMotion = millis();                 // после возврата в "Авто" отсчёт начнётся заново
  } else if (mode == MODE_OFF) {
    lightOn = false;
  } else {
    if (motion && (dark || lightOn)) {
      lightOn = true;
      lastMotion = millis();
    }
    if (lightOn && millis() - lastMotion >= LIGHT_TIME) {
      lightOn = false;
    }
  }
  digitalWrite(LED_PIN, lightOn);

}


// ---------- Показания словами: нужны и странице, и боту ----------

String modeText() {
  if (mode == MODE_ON) return "Вкл";
  if (mode == MODE_OFF) return "Выкл";
  return "Авто";
}


// ---------- Страница ----------

String button(String link, String text, bool active) {
  String css = active ? "on" : "";
  return "<a class='" + css + "' href='" + link + "'>" + text + "</a>";
}

void showPage() {
  String page = "<!DOCTYPE html><html lang='ru'><head><meta charset='utf-8'>";
  page += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  page += "<meta http-equiv='refresh' content='5'>";   // обновлять каждые 5 секунд
  page += "<title>Умная комната</title><style>";
  page += "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px;font-size:20px}";
  page += "p{display:flex;justify-content:space-between;border-bottom:1px solid #ccc;padding:10px 0;margin:0}";
  page += "div{display:flex;gap:8px;margin-top:24px}";
  page += "a{flex:1;text-align:center;padding:16px 0;border-radius:10px;background:#e3e9e9;color:#123;text-decoration:none}";
  page += "a.on{background:#0f5e63;color:#fff}</style></head><body>";
  page += "<h1>Умная комната</h1>";
  page += "<p><span>Освещённость</span><b>" + String(light) + "</b></p>";
  page += "<p><span>Движение</span><b>" + String(motion ? "есть" : "нет") + "</b></p>";
  page += "<p><span>Лампа</span><b>" + String(lightOn ? "горит" : "не горит") + "</b></p>";
  page += "<div>";
  page += button("/auto", "Авто", mode == MODE_AUTO);
  page += button("/on", "Вкл", mode == MODE_ON);
  page += button("/off", "Выкл", mode == MODE_OFF);
  page += "</div></body></html>";
  server.send(200, "text/html; charset=utf-8", page);
}

void setMode(int newMode) {
  mode = newMode;
  updateLamp();
  server.sendHeader("Location", "/");      // вернуться на главную страницу
  server.send(303, "text/plain", "");
}

void pressAuto() { setMode(MODE_AUTO); }
void pressOn()   { setMode(MODE_ON); }
void pressOff()  { setMode(MODE_OFF); }

// ---------- Telegram ----------

String statusText() {
  String s = "Освещённость: " + String(light);
  s += "\nДвижение: " + String(motion ? "есть" : "нет");
  s += "\nЛампа: " + String(lightOn ? "горит" : "не горит");
  s += "\nСвязь с лампой: " + String(lampOnline() ? "есть" : "НЕТ");
  s += "\nРежим: " + modeText();
  return s;
}

// Есть ли этот человек в списке USERS
bool isAllowed(String id) {
  for (const char* user : USERS) {
    if (id == user) return true;
  }
  return false;
}

void answer(String id, String text) {
  if (text == "/status") {
    bot.sendMessage(id, statusText());
  } else if (text == "/on" || text == "/off" || text == "/auto") {
    if (text == "/on") mode = MODE_ON;
    if (text == "/off") mode = MODE_OFF;
    if (text == "/auto") mode = MODE_AUTO;
    bot.sendMessage(id, "Готово. Режим: " + modeText());
  }else {
    // Любое другое сообщение: показать кнопки
    String keys = "[[\"/status\"],[\"/auto\",\"/on\",\"/off\"]]";
    bot.sendMessageWithReplyKeyboard(id, "Выберите команду", "", keys, true);
  }
}

// Отдельная задача: работает одновременно с loop().
// Ответ Telegram может идти секунду и дольше, а датчики при этом не ждут.
void telegramTask(void* unused) {
  while (true) {
    if (WiFi.status() == WL_CONNECTED) {
      int count = bot.getUpdates(bot.last_message_received + 1);
      for (int i = 0; i < count; i++) {
        if (isAllowed(bot.messages[i].chat_id)) {
          answer(bot.messages[i].chat_id, bot.messages[i].text);
        } else {
          Serial.println("Чужой человек пишет боту, ID: " + bot.messages[i].chat_id);
        }
      }
    }
    delay(1000);
  }
}

// ---------- Wi-Fi ----------

void updateWifi() {
  if (!serverStarted && WiFi.status() == WL_CONNECTED) {
    server.begin();
    lampAddress.fromString(LAMP_IP);
    lampUdp.begin(LAMP_PORT);
    configTime(0, 0, "pool.ntp.org", "time.google.com");   // точное время
    serverStarted = true;
    Serial.println(WiFi.localIP());
  }
  if (serverStarted) {
    server.handleClient();
  }
}

// ---------- Запуск ----------

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT);

  server.on("/", showPage);
  server.on("/auto", pressAuto);
  server.on("/on", pressOn);
  server.on("/off", pressOff);

  Serial.println();
  Serial.print("Подключаюсь к Wi-Fi: ");
  Serial.println(WIFI_NAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                    // чтобы не пропускать ответы лампы
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);

  botClient.setCACert(TELEGRAM_CERTIFICATE_ROOT);   // проверяем, что это правда Telegram
  xTaskCreate(telegramTask, "telegram", 12000, NULL, 1, NULL);
}

void loop() {
  updateLamp();
  updateWifi();
  updateBulb();
  delay(10);
}