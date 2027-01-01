const int SOIL_PIN = 34;

int dryValue = -1;      // датчик в воздухе
int wetValue = -1;      // датчик в воде

int readSoil() {
  long sum = 0;
  for (int i = 0; i < 50; i++) {
    sum += analogRead(SOIL_PIN);
    delay(5);
  }
  return sum / 50;
}

void setup() {
  Serial.begin(115200);
  Serial.println("1 = запомнить воздух, 2 = запомнить воду");
}

void loop() {
  int soil = readSoil();

  if (Serial.available()) {
    char c = Serial.read();
    if (c == '1') dryValue = soil;
    if (c == '2') wetValue = soil;
    if (c == '1' || c == '2') {
      Serial.printf("ЗАПОМНИЛ: const int SOIL_DRY = %d;  const int SOIL_WET = %d;\n",
                    dryValue, wetValue);
    }
  }

  Serial.printf("Почва: %d", soil);
  if (dryValue >= 0 && wetValue >= 0) {
    if (dryValue - wetValue < 300) {
      Serial.print("  Разница слишком мала, проверьте датчик");
    } else {
      int percent = map(soil, dryValue, wetValue, 0, 100);
      percent = constrain(percent, 0, 100);
      Serial.printf("  Влажность: %d%%", percent);
    }
  }
  Serial.println();
  delay(1000);
}