#ifndef RADIO_SETUP_H
#define RADIO_SETUP_H
#include "config.h"
#include <LoRa.h>
#include <SPI.h>

static const uint8_t RADIO_REG_OP_MODE = 0x01;
static const uint8_t RADIO_REG_IRQ_FLAGS = 0x12;
static const uint8_t RADIO_MODE_LONG_RANGE = 0x80;
static const uint8_t RADIO_MODE_TX = 0x03;
static const uint8_t RADIO_IRQ_TX_DONE = 0x08;

inline uint8_t radioReadRegister(uint8_t address) {
  SPI.beginTransaction(SPISettings(LORA_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(LORA_NSS_PIN, LOW);
  SPI.transfer(address & 0x7F);
  uint8_t value = SPI.transfer(0);
  digitalWrite(LORA_NSS_PIN, HIGH);
  SPI.endTransaction();
  return value;
}

inline void radioWriteRegister(uint8_t address, uint8_t value) {
  SPI.beginTransaction(SPISettings(LORA_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(LORA_NSS_PIN, LOW);
  SPI.transfer(address | 0x80);
  SPI.transfer(value);
  digitalWrite(LORA_NSS_PIN, HIGH);
  SPI.endTransaction();
}
// Configure the SX1278 with the shared study radio settings.
inline bool radioBegin() {
  LoRa.setPins(LORA_NSS_PIN, LORA_RESET_PIN, LORA_DIO0_PIN);
  LoRa.setSPIFrequency(LORA_SPI_HZ);
  if (!LoRa.begin(LORA_FREQUENCY_HZ)) {
    return false;
  }
  LoRa.setTxPower(LORA_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);
  LoRa.setSpreadingFactor(LORA_SPREADING_FACTOR);
  LoRa.setSignalBandwidth(LORA_BANDWIDTH_HZ);
  LoRa.setCodingRate4(LORA_CODING_RATE);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.enableCrc();
  return true;
}
// Start TX asynchronously and poll TX_DONE against a rollover-safe deadline.
inline bool radioEndPacketWithDeadline() {
  if (!LoRa.endPacket(true)) {
    return false;
  }
  const uint32_t started = millis();
  while (true) {
    if (radioReadRegister(RADIO_REG_IRQ_FLAGS) & RADIO_IRQ_TX_DONE) {
      radioWriteRegister(RADIO_REG_IRQ_FLAGS, RADIO_IRQ_TX_DONE);
      return true;
    }
    const uint8_t opMode = radioReadRegister(RADIO_REG_OP_MODE);
    if ((opMode & RADIO_MODE_LONG_RANGE) == 0 ||
        (opMode & 0x07) != RADIO_MODE_TX) {
      if (radioReadRegister(RADIO_REG_IRQ_FLAGS) & RADIO_IRQ_TX_DONE) {
        radioWriteRegister(RADIO_REG_IRQ_FLAGS, RADIO_IRQ_TX_DONE);
        return true;
      }
      return false;
    }
    if ((uint32_t)(millis() - started) >= RADIO_TX_TIMEOUT_MS) {
      LoRa.idle();
      return false;
    }
    yield();
  }
}
#endif
