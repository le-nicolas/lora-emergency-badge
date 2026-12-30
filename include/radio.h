#ifndef RADIO_SETUP_H
#define RADIO_SETUP_H
#include "config.h"
#include <LoRa.h>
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
  while ((LoRa.readRegister(0x12) & 0x08) == 0) {
    if ((uint32_t)(millis() - started) >= RADIO_TX_TIMEOUT_MS) {
      LoRa.idle();
      return false;
    }
  }
  LoRa.writeRegister(0x12, 0x08);
  return true;
}
#endif
