#include <DHT.h>

const int DHT_PIN = 26;
DHT dht(DHT_PIN, DHT22);

void setup() {
  Serial.begin(115200);
  dht.begin();
}

void loop() {
  delay(2000);                        // датчик отвечает раз в 2 секунды
  float h = dht.readHumidity();       // влажность, %
  float t = dht.readTemperature();    // температура, °C

  if (isnan(h) || isnan(t)) {
    Serial.println("Датчик не отвечает");
    return;
  }

  Serial.print("Влажность: ");
  Serial.print(h);
  Serial.print(" %  Температура: ");
  Serial.println(t);
}