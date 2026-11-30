#include <SensirionI2CSht4x.h>
#include <Wire.h>
#include <bluefruit.h>
#include <math.h>
#include <nrf_soc.h>

namespace {
constexpr uint8_t kSensorAddress = 0x44;
constexpr unsigned long kSampleIntervalMs = 10000;
constexpr unsigned long kAdvertisingWindowMs = 2500;
constexpr uint8_t kProtocolVersion = 2;
constexpr uint8_t kBatteryLevelUnknown = 0xFF;
constexpr uint8_t kPowerStatusUnknown = 0;
constexpr uint8_t kUsbPresent = 1;
constexpr uint8_t kUsbAbsent = 2;
// BLE Service Data sends UUID e05e9d91-b93d-46b4-8b08-997351e39185 least-significant byte first.
constexpr uint8_t kServiceUuid[] = {
    0x85, 0x91, 0xe3, 0x51, 0x73, 0x99, 0x08, 0x8b,
    0xb4, 0x46, 0x3d, 0xb9, 0x91, 0x9d, 0x5e, 0xe0,
};

SensirionI2CSht4x sensor;
bool bleReady;
uint16_t sequence;

void writeLe16(uint8_t *dest, uint16_t value) {
  dest[0] = static_cast<uint8_t>(value);
  dest[1] = static_cast<uint8_t>(value >> 8);
}

uint8_t usbPowerStatus() {
  uint32_t status;
  if (sd_power_usbregstatus_get(&status) != NRF_SUCCESS) {
    return kPowerStatusUnknown;
  }
  // VBUS detection works on a power adapter without a USB serial host.
  return (status & POWER_USBREGSTATUS_VBUSDETECT_Msk) ? kUsbPresent : kUsbAbsent;
}

void report(const char *message, int result) {
  if (Serial) {
    Serial.print(message);
    Serial.println(result);
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  Wire.begin();
  sensor.begin(Wire, kSensorAddress);

  bleReady = Bluefruit.begin();
  if (bleReady) {
    Bluefruit.Advertising.setType(BLE_GAP_ADV_TYPE_NONCONNECTABLE_NONSCANNABLE_UNDIRECTED);
    Bluefruit.Advertising.setIntervalMS(500, 500);
    Bluefruit.Advertising.setFastTimeout(0);
    Bluefruit.autoConnLed(false);
  }
}

void loop() {
  const unsigned long cycleStarted = millis();
  auto& advertising = Bluefruit.Advertising;
  if (bleReady && advertising.isRunning() && !advertising.stop()) {
    report("BLE stop failed: ", 1);
    delay(kSampleIntervalMs);
    return;
  }

  float temperature;
  float humidity;
  int result = sensor.measureHighPrecision(temperature, humidity);
  if (result != 0) {
    report("SHT40 measurement error: ", result);
  } else if (!isfinite(temperature) || temperature < -40.0f || temperature > 125.0f ||
             !isfinite(humidity)) {
    report("SHT40 measurement out of range: ", 1);
  } else {
    humidity = constrain(humidity, 0.0f, 100.0f);
    int16_t centiC = static_cast<int16_t>(lroundf(temperature * 100.0f));
    uint16_t centiRh = static_cast<uint16_t>(lroundf(humidity * 100.0f));
    ++sequence;

    bool sent = false;
    if (bleReady) {
      uint8_t data[sizeof(kServiceUuid) + 9];
      memcpy(data, kServiceUuid, sizeof(kServiceUuid));
      uint8_t *sample = data + sizeof(kServiceUuid);
      sample[0] = kProtocolVersion;
      writeLe16(sample + 1, sequence);
      writeLe16(sample + 3, static_cast<uint16_t>(centiC));
      writeLe16(sample + 5, centiRh);
      // The Grove Base cell and charger status are not wired to the XIAO.
      sample[7] = kBatteryLevelUnknown;
      sample[8] = usbPowerStatus();

      advertising.clearData();
      sent = advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE) &&
             advertising.addData(BLE_GAP_AD_TYPE_SERVICE_DATA_128BIT_UUID, data, sizeof(data)) &&
             advertising.start(0);
      if (sent) {
        delay(kAdvertisingWindowMs);
        if (!advertising.stop()) {
          report("BLE stop failed: ", 1);
        }
      }
    }

    if (Serial) {
      Serial.print("SHT40 seq=");
      Serial.print(sequence);
      Serial.print(" temp_centi_c=");
      Serial.print(centiC);
      Serial.print(" humidity_centi_rh=");
      Serial.print(centiRh);
      Serial.print(" ble=");
      Serial.println(sent ? "ok" : "error");
    }
  }
  const unsigned long elapsed = millis() - cycleStarted;
  if (elapsed < kSampleIntervalMs) {
    delay(kSampleIntervalMs - elapsed);
  }
}
