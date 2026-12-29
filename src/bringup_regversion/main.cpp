#include "config.h"
#include <Arduino.h>
#include <SPI.h>

static const uint8_t REG_OP_MODE = 0x01;
static const uint8_t REG_VERSION = 0x42;
static const uint8_t REG_SYNC_WORD = 0x39;
static const uint8_t LORA_SLEEP_MODE = 0x80;
static const uint32_t DIAGNOSTIC_LOW_SPI_HZ = 250000UL;
static const uint16_t REGISTER_CHECK_COUNT = 1000U;

enum RegTestPhase { RESET_HELD, RESET_SETTLING, TEST_PENDING, TEST_COMPLETE };
RegTestPhase phase = RESET_HELD;
uint32_t phaseStartedAt = 0;

// Read one SX127x register with the selected SPI clock.
uint8_t readRegister(uint8_t address, uint32_t clockHz) {
  SPI.beginTransaction(SPISettings(clockHz, MSBFIRST, SPI_MODE0));
  digitalWrite(LORA_NSS_PIN, LOW);
  SPI.transfer(address & 0x7F);
  uint8_t value = SPI.transfer(0);
  digitalWrite(LORA_NSS_PIN, HIGH);
  SPI.endTransaction();
  return value;
}

// Write one SX127x register with the selected SPI clock.
void writeRegister(uint8_t address, uint8_t value, uint32_t clockHz) {
  SPI.beginTransaction(SPISettings(clockHz, MSBFIRST, SPI_MODE0));
  digitalWrite(LORA_NSS_PIN, LOW);
  SPI.transfer(address | 0x80);
  SPI.transfer(value);
  digitalWrite(LORA_NSS_PIN, HIGH);
  SPI.endTransaction();
}

// Count version-register reads that differ from the SX127x version value.
uint16_t countVersionFailures(uint32_t clockHz) {
  uint16_t failures = 0;
  for (uint16_t i = 0; i < REGISTER_CHECK_COUNT; i++) {
    if (readRegister(REG_VERSION, clockHz) != 0x12) {
      failures++;
    }
  }
  return failures;
}

// Count sync-register write/readback mismatches using alternating values.
uint16_t countSyncFailures(uint32_t clockHz) {
  uint16_t failures = 0;
  for (uint16_t i = 0; i < REGISTER_CHECK_COUNT; i++) {
    uint8_t expected = (i & 1U) ? 0xA5 : 0x5A;
    writeRegister(REG_SYNC_WORD, expected, clockHz);
    if (readRegister(REG_SYNC_WORD, clockHz) != expected) {
      failures++;
    }
  }
  return failures;
}

// Print one register-test result with its failure count.
bool reportResult(const char *name, uint16_t failures) {
  Serial.print(F("# REGTEST "));
  Serial.print(name);
  Serial.print(F(" failures="));
  Serial.print(failures);
  Serial.print(F(" "));
  Serial.println(failures == 0 ? F("PASS") : F("FAIL"));
  return failures == 0;
}

// Run both clock-rate suites after the radio reset settles.
void runRegisterTests() {
  SPI.begin();
  writeRegister(REG_OP_MODE, LORA_SLEEP_MODE, LORA_SPI_HZ);
  bool passed = true;
  passed = reportResult("1MHz VERSION", countVersionFailures(LORA_SPI_HZ)) && passed;
  passed = reportResult("1MHz SYNC", countSyncFailures(LORA_SPI_HZ)) && passed;
  passed = reportResult("250kHz VERSION", countVersionFailures(DIAGNOSTIC_LOW_SPI_HZ)) && passed;
  passed = reportResult("250kHz SYNC", countSyncFailures(DIAGNOSTIC_LOW_SPI_HZ)) && passed;
  writeRegister(REG_SYNC_WORD, LORA_SYNC_WORD, LORA_SPI_HZ);
  Serial.println(passed ? F("# REGTEST SUMMARY PASS") : F("# REGTEST SUMMARY FAIL"));
  phase = TEST_COMPLETE;
}

// Assert reset and prepare chip-select before the nonblocking reset sequence.
void setup() {
  Serial.begin(SERIAL_BAUD);
  pinMode(LORA_RESET_PIN, OUTPUT);
  pinMode(LORA_NSS_PIN, OUTPUT);
  pinMode(LORA_MOSI_PIN, OUTPUT);
  pinMode(LORA_MISO_PIN, INPUT);
  pinMode(LORA_SCK_PIN, OUTPUT);
  digitalWrite(LORA_NSS_PIN, HIGH);
  digitalWrite(LORA_RESET_PIN, LOW);
  phaseStartedAt = micros();
  phase = RESET_HELD;
}

// Release reset, wait for radio startup, and run SPI-only checks once.
void loop() {
  uint32_t now = micros();
  if (phase == RESET_HELD && (uint32_t)(now - phaseStartedAt) >= 1000UL) {
    digitalWrite(LORA_RESET_PIN, HIGH);
    phaseStartedAt = now;
    phase = RESET_SETTLING;
  } else if (phase == RESET_SETTLING &&
             (uint32_t)(now - phaseStartedAt) >= 5000UL) {
    phase = TEST_PENDING;
  } else if (phase == TEST_PENDING) {
    runRegisterTests();
  }
}
