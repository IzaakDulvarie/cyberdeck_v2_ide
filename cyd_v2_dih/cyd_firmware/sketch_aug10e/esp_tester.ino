
/*
  ESP32 FULL HARDWARE DIAGNOSTIC
  Target: Freenove ESP32-WROOM
  Board setting: ESP32 Dev Module

  Reports specifications, runs basic tests
  and identifies potential hardware faults.

  IMPORTANT:
  Bus initialisation does not prove that
  external pins and connections work.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <SPI.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_chip_info.h>
#include <esp_flash.h>

// Default ESP32-WROOM pins
#define I2C_SDA 21
#define I2C_SCL 22
#define ADC_PIN 34

int passed = 0;
int failed = 0;
int warnings = 0;
int skipped = 0;

void heading(const char* name) {
  Serial.println();
  Serial.println("================================");
  Serial.println(name);
  Serial.println("================================");
}

void result(const char* test, bool ok,
            const char* detail) {
  Serial.printf("[%s] %s : %s\n",
                ok ? "PASS" : "FAIL",
                test, detail);

  if (ok) passed++;
  else failed++;
}

void warning(const char* test,
              const char* detail) {
  Serial.printf("[WARN] %s : %s\n",
                test, detail);
  warnings++;
}

void skip(const char* test,
          const char* detail) {
  Serial.printf("[SKIP] %s : %s\n",
                test, detail);
  skipped++;
}

// --------------------------------
// CHIP SPECIFICATIONS
// --------------------------------

void chipSpecifications() {
  heading("CHIP SPECIFICATIONS");

  esp_chip_info_t chip;
  esp_chip_info(&chip);

Serial.printf("Chip model: %s\n",
              ESP.getChipModel());

  Serial.printf("Revision: %d\n",
                ESP.getChipRevision());

  Serial.printf("CPU cores: %d\n",
                ESP.getChipCores());

  Serial.printf("CPU frequency: %u MHz\n",
                ESP.getCpuFreqMHz());

  Serial.printf("Flash size: %u MB\n",
                ESP.getFlashChipSize() /
                (1024 * 1024));

  Serial.printf("Flash speed: %u MHz\n",
                ESP.getFlashChipSpeed() /
                1000000);

  Serial.printf("PSRAM: %u bytes\n",
                ESP.getPsramSize());

  Serial.printf("Free heap: %u bytes\n",
                ESP.getFreeHeap());

  Serial.printf("Minimum free heap: %u bytes\n",
                ESP.getMinFreeHeap());

  Serial.printf("SDK version: %s\n",
                ESP.getSdkVersion());

  Serial.printf("eFuse MAC: %012llX\n",
                (unsigned long long)ESP.getEfuseMac());

  Serial.printf("Sketch size: %u bytes\n",
                ESP.getSketchSize());

  Serial.printf("Free sketch space: %u bytes\n",
                ESP.getFreeSketchSpace());

  Serial.printf("Arduino ESP32 core version: %s\n",
                ESP_ARDUINO_VERSION_STR);
}

// --------------------------------
// CPU TEST
// --------------------------------

void cpuTest() {
  heading("CPU TEST");

  volatile uint32_t checksum = 0;

  for (uint32_t i = 0; i < 100000; i++) {
    checksum += i;
  }

  if (checksum == 704982704UL) {
    result("CPU calculation", true,
           "Calculation completed correctly");
  } else {
    result("CPU calculation", false,
           "Calculation returned unexpected value");
  }

  Serial.printf("CPU checksum: %u\n",
                (uint32_t)checksum);
}

// --------------------------------
// RAM TEST
// --------------------------------

void ramTest() {
  heading("RAM TEST");

  const size_t testSize = 4096;

  uint8_t* memory = (uint8_t*)malloc(testSize);

  if (memory == nullptr) {
    result("RAM allocation", false,
           "Unable to allocate 4096 bytes");
    return;
  }

  for (size_t i = 0; i < testSize; i++) {
    memory[i] = (uint8_t)(i & 0xFF);
  }

  bool correct = true;

  for (size_t i = 0; i < testSize; i++) {
    if (memory[i] != (uint8_t)(i & 0xFF)) {
      correct = false;
      break;
    }
  }

  free(memory);

  result("RAM read/write", correct,
         correct ? "4096-byte test passed"
                 : "Memory verification mismatch");
}

// --------------------------------
// FLASH STORAGE TEST
// --------------------------------

void flashTest() {
  heading("FLASH / NVS TEST");

  Preferences prefs;

  if (!prefs.begin("espdiag", false)) {
    result("NVS access", false,
           "Unable to open flash preferences");
    return;
  }

  uint32_t testValue = 12345678UL;

  size_t written = prefs.putUInt("test", testValue);
  uint32_t readValue = prefs.getUInt("test", 0);

  bool correct =
      written == sizeof(uint32_t) &&
      readValue == testValue;

  prefs.remove("test");
  prefs.end();

  result("NVS read/write", correct,
         correct ? "Flash storage test passed"
                 : "Flash read/write mismatch");
}

// --------------------------------
// WIFI TEST
// --------------------------------

void wifiTest() {
  heading("WIFI TEST");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  Serial.println("Scanning for nearby networks...");

  int networks = WiFi.scanNetworks(false, true);

  if (networks >= 0) {
    Serial.printf("Networks detected: %d\n", networks);

    for (int i = 0; i < networks; i++) {
      Serial.printf("%d. %s | RSSI: %d dBm\n",
                    i + 1,
                    WiFi.SSID(i).c_str(),
                    WiFi.RSSI(i));
    }

    result("WiFi scan", true,
           "Wireless scan completed");
  } else {
    result("WiFi scan", false,
           "Wireless scan failed");
  }

  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
}

// --------------------------------
// BLUETOOTH CAPABILITY
// --------------------------------

void bluetoothTest() {
  heading("BLUETOOTH");

  Serial.println("Chip family capability:");

  Serial.println(
    "Classic ESP32 silicon supports Bluetooth Classic and BLE."
  );

  warning("Bluetooth",
          "Capability reported; radio connection not tested");
}

// --------------------------------
// ADC TEST
// --------------------------------

void adcTest() {
  heading("ADC TEST");

  analogReadResolution(12);

  int reading = analogRead(ADC_PIN);

  Serial.printf("ADC GPIO: %d\n", ADC_PIN);
  Serial.printf("Raw ADC reading: %d / 4095\n",
                reading);

  result("ADC peripheral", true,
         "ADC conversion returned a reading");

  warning("ADC accuracy",
          "Needs a known external voltage for calibration");
}

// --------------------------------
// I2C TEST
// --------------------------------

void i2cTest() {
  heading("I2C TEST");

  Wire.begin(I2C_SDA, I2C_SCL);

  Wire.beginTransmission(0x50);

  uint8_t error = Wire.endTransmission();

  if (error == 0) {
    warning("I2C",
            "Device acknowledged address 0x50");
  }
  else if (error == 2) {
    warning("I2C",
            "Bus working, no device at address 0x50");
  }
  else {
    warning("I2C",
            "I2C communication error");
  }

  Serial.printf("SDA pin: %d\n", I2C_SDA);
  Serial.printf("SCL pin: %d\n", I2C_SCL);
}

// --------------------------------
// SPI TEST
// --------------------------------

void spiTest() {
  heading("SPI TEST");

  SPI.begin();

  result("SPI initialisation", true,
         "SPI controller initialised");

  warning("SPI",
          "External loopback or SPI device required");
}

// --------------------------------
// GPIO TEST
// --------------------------------


void gpioLoopbackTest() {

  heading("AUTOMATIC GPIO LOOPBACK TEST");

  const int testPins[] = {
    4, 5, 13, 14, 16, 17, 18,
    19, 21, 22, 23, 25, 27, 32, 33
  };

  const int totalPins =
    sizeof(testPins) / sizeof(testPins[0]);

  const int sharedInput = 26;

  int passedPins = 0;
  int failedPins = 0;

  Serial.println("Shared input: GPIO 26");
  Serial.println("Starting GPIO tests...");
  Serial.println();

  // Prepare all test pins as inputs
  for (int i = 0; i < totalPins; i++) {
    pinMode(testPins[i], INPUT);
  }

  pinMode(sharedInput, INPUT_PULLDOWN);

  delay(100);

  for (int i = 0; i < totalPins; i++) {

    int pin = testPins[i];

    Serial.printf("Testing GPIO %d ... ", pin);

    pinMode(pin, OUTPUT);

    bool lowOK;
    bool highOK;

    digitalWrite(pin, LOW);
    delay(10);
    lowOK = digitalRead(sharedInput) == LOW;

    digitalWrite(pin, HIGH);
    delay(10);
    highOK = digitalRead(sharedInput) == HIGH;

    digitalWrite(pin, LOW);
    pinMode(pin, INPUT);

    if (lowOK && highOK) {
      Serial.println("PASS");
      passedPins++;
    }
    else {
      Serial.println("FAIL");

      if (!lowOK) {
        Serial.println("  FAULT: LOW signal not detected");
      }

      if (!highOK) {
        Serial.println("  FAULT: HIGH signal not detected");
      }

      failedPins++;
    }
  }

  pinMode(sharedInput, INPUT);

  heading("GPIO DIAGNOSTIC RESULTS");

  Serial.printf("Total pins tested: %d\n", totalPins);
  Serial.printf("Passed: %d\n", passedPins);
  Serial.printf("Failed: %d\n", failedPins);

  Serial.println("--------------------------------");

  if (failedPins == 0) {
    Serial.println("GPIO STATUS: ALL TESTS PASSED");
  }
  else {
    Serial.println("GPIO STATUS: FAULTS DETECTED");
  }

  Serial.println("--------------------------------");
}


// --------------------------------
// UART TEST
// --------------------------------

void uartTest() {
  heading("UART TEST");

  result("UART0 serial", true,
         "Serial communication is operational");

  skip("UART loopback",
       "Requires external TX/RX loopback");
}

// --------------------------------
// FINAL REPORT
// --------------------------------

void finalReport() {
  heading("FINAL DIAGNOSTIC REPORT");

  Serial.printf("PASSED:   %d\n", passed);
  Serial.printf("FAILED:   %d\n", failed);
  Serial.printf("WARNINGS: %d\n", warnings);
  Serial.printf("SKIPPED:  %d\n", skipped);

  Serial.println("--------------------------------");

  if (failed == 0 && warnings == 0) {
    Serial.println("STATUS: BASIC TESTS PASSED");
  } else if (failed == 0) {
    Serial.println("STATUS: INCOMPLETE - CHECK WARNINGS");
  } else {
    Serial.println("STATUS: FAULTS DETECTED");
  }

  Serial.println("--------------------------------");

  Serial.println(
    "Note: PASS does not guarantee all physical "
    "hardware is fault-free."
  );

  Serial.println("Diagnostic complete.");
}

// --------------------------------
// SETUP
// --------------------------------

void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println();
  Serial.println("ESP32 FULL HARDWARE DIAGNOSTIC");
  Serial.println("Freenove ESP32-WROOM");
  Serial.println("Starting tests...");

  chipSpecifications();

  cpuTest();
  ramTest();
  flashTest();
  wifiTest();
  bluetoothTest();
  adcTest();
  i2cTest();
  spiTest();
  gpioLoopbackTest();
  uartTest();

  finalReport();
}

void loop() {
  // Tests run once at startup.
  delay(1000);
}
