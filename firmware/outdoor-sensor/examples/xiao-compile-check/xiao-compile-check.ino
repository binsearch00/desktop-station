#include <Wire.h>
#include <bluefruit.h>
#include <SensirionI2CSht4x.h>

SensirionI2CSht4x sensor;

void setup() {
  Wire.begin();
  sensor.begin(Wire, 0x44);

  Bluefruit.begin();
  Bluefruit.setName("Desktop Station Test");
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addName();
  Bluefruit.Advertising.start(0);
}

void loop() {
  float temperature;
  float humidity;
  sensor.measureHighPrecision(temperature, humidity);
  delay(1000);
}
