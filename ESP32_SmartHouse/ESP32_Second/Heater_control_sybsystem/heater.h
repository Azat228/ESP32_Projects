// Управление обогревателем Xiaomi zhimi.heater.ma2a по Wi-Fi
#pragma once
#include <WiFi.h>
#include <WiFiUdp.h>
#include <MD5Builder.h>
#include "mbedtls/aes.h"

const int HEATER_PORT = 54321;
WiFiUDP heaterUdp;

// md5 от двух кусков данных подряд
void md5of(const uint8_t* a, int aLen, const uint8_t* b, int bLen, uint8_t* out) {
  MD5Builder m;
  m.begin();
  m.add(a, aLen);
  if (bLen > 0) m.add(b, bLen);
  m.calculate();
  m.getBytes(out);
}

// ждём ответ до 3 секунд, возвращаем его длину (0 = ответа нет)
int heaterWait(uint8_t* buf, int size) {
  unsigned long start = millis();
  while (millis() - start < 3000) {
    if (heaterUdp.parsePacket() > 0) return heaterUdp.read(buf, size);
    delay(10);
  }
  return 0;
}

// отправляет команду, true = обогреватель подтвердил
bool heaterCommand(const String& method, const String& params, String& answer) {
  static int commandId = 1;
  answer = "";

  // токен из текста в 16 байт
  if (strlen(HEATER_TOKEN) != 32) return false;
  uint8_t token[16], key[16], iv[16];
  for (int i = 0; i < 16; i++) {
    char two[3] = {HEATER_TOKEN[i * 2], HEATER_TOKEN[i * 2 + 1], 0};
    token[i] = strtol(two, NULL, 16);
  }
  md5of(token, 16, NULL, 0, key);
  md5of(key, 16, token, 16, iv);

  // 1. приветствие
  uint8_t buf[512];
  memset(buf, 0xFF, 32);
  buf[0] = 0x21; buf[1] = 0x31; buf[2] = 0x00; buf[3] = 0x20;
  heaterUdp.begin(HEATER_PORT);
  heaterUdp.beginPacket(HEATER_IP, HEATER_PORT);
  heaterUdp.write(buf, 32);
  heaterUdp.endPacket();
  uint8_t head[32];
  if (heaterWait(head, 32) < 32) { heaterUdp.stop(); return false; }

  // 2. команда
  String text = "{\"id\":" + String(commandId++) + ",\"method\":\"" + method + "\",\"params\":" + params + "}";
  int len = text.length();
  int fill = 16 - len % 16;
  int total = len + fill;
  if (total > 448) { heaterUdp.stop(); return false; }
  uint8_t data[448];
  memcpy(data, text.c_str(), len);
  memset(data + len, fill, fill);

  mbedtls_aes_context aes;
  uint8_t v[16];
  memcpy(v, iv, 16);
  mbedtls_aes_init(&aes);
  mbedtls_aes_setkey_enc(&aes, key, 128);
  mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, total, v, data, data);
  mbedtls_aes_free(&aes);

  // заголовок: длина, номер устройства (из приветствия), время + 1
  int size = 32 + total;
  head[2] = size >> 8;
  head[3] = size & 0xFF;
  memset(head + 4, 0, 4);
  uint32_t t = ((uint32_t)head[12] << 24 | (uint32_t)head[13] << 16 | (uint32_t)head[14] << 8 | head[15]) + 1;
  head[12] = t >> 24; head[13] = t >> 16; head[14] = t >> 8; head[15] = t;
  memcpy(head + 16, token, 16);        // на место подписи сначала ставим токен
  uint8_t sign[16];
  md5of(head, 32, data, total, sign);
  memcpy(head + 16, sign, 16);         // а потом саму подпись

  heaterUdp.beginPacket(HEATER_IP, HEATER_PORT);
  heaterUdp.write(head, 32);
  heaterUdp.write(data, total);
  heaterUdp.endPacket();

  // 3. ответ
  int got = heaterWait(buf, sizeof(buf));
  heaterUdp.stop();
  int n = got - 32;
  if (n < 16 || n % 16 != 0) return false;
  memcpy(v, iv, 16);
  mbedtls_aes_init(&aes);
  mbedtls_aes_setkey_dec(&aes, key, 128);
  mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, n, v, buf + 32, buf + 32);
  mbedtls_aes_free(&aes);
  int pad = buf[32 + n - 1];
  if (pad < 1 || pad > 16) return false;
  for (int i = 0; i < n - pad; i++) if (buf[32 + i]) answer += (char)buf[32 + i];
  answer.replace(" ", "");
  return answer.indexOf("\"code\":0") >= 0;
}

bool heaterPower(bool on) {
  String answer;
  String value = on ? "true" : "false";
  return heaterCommand("set_properties", "[{\"did\":\"on\",\"siid\":2,\"piid\":1,\"value\":" + value + "}]", answer);
}
