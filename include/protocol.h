#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pins.h"

#ifdef ARDUINO
#include <SPI.h>
#include <LoRa.h>
#endif

namespace protocol {
constexpr size_t ALERT_FORMAT_LENGTH = sizeof("TEST|Z0|ID00|#000") - NULL_TERMINATOR_SIZE;
constexpr size_t ACK_FORMAT_LENGTH = sizeof("ACK|#000") - NULL_TERMINATOR_SIZE;
static_assert(ALERT_FORMAT_LENGTH == ALERT_REQUIRED_LENGTH, "Alert wire length must be 17 bytes");
static_assert(ACK_FORMAT_LENGTH == ACK_REQUIRED_LENGTH, "ACK wire length must be 8 bytes");

struct Alert { uint8_t zone; uint8_t id; uint16_t seq; };
struct Ack { uint16_t seq; };

inline bool isDigit(char value) {
  return value >= DECIMAL_DIGIT_MIN && value <= DECIMAL_DIGIT_MAX;
}

inline bool buildAlert(char* out, size_t capacity, uint8_t zone, uint8_t id, uint16_t seq) {
  if (!out || capacity < ALERT_BUFFER_SIZE || zone > REAL_ZONE_MAX || id > ID_MAX ||
      seq < SEQUENCE_MIN || seq > MAX_TRIALS) return false;
  return snprintf(out, capacity, "TEST|Z%u|ID%02u|#%03u", zone, id, seq) == ALERT_FORMAT_LENGTH;
}

inline bool buildAck(char* out, size_t capacity, uint16_t seq) {
  if (!out || capacity < ACK_BUFFER_SIZE || seq < SEQUENCE_MIN || seq > MAX_TRIALS) return false;
  return snprintf(out, capacity, "ACK|#%03u", seq) == ACK_FORMAT_LENGTH;
}

inline bool parseAlert(const char* in, size_t len, Alert& out) {
  if (!in || len != ALERT_REQUIRED_LENGTH || memcmp(in, "TEST|Z", ALERT_FORMAT_PREFIX_LENGTH) ||
      in[ALERT_ZONE_SEPARATOR_INDEX] != '|' ||
      memcmp(in + ALERT_ID_PREFIX_INDEX, "ID", ALERT_ID_PREFIX_LENGTH) ||
      in[ALERT_ID_SEPARATOR_INDEX] != '|' || in[ALERT_SEQUENCE_MARKER_INDEX] != '#') return false;
  if (!isDigit(in[ALERT_ZONE_INDEX]) || !isDigit(in[ALERT_ID_INDEX]) ||
      !isDigit(in[ALERT_ID_SECOND_DIGIT_INDEX]) || !isDigit(in[ALERT_SEQUENCE_FIRST_INDEX]) ||
      !isDigit(in[ALERT_SEQUENCE_SECOND_INDEX]) || !isDigit(in[ALERT_SEQUENCE_THIRD_INDEX])) return false;
  const unsigned zone = in[ALERT_ZONE_INDEX] - DECIMAL_DIGIT_MIN;
  const unsigned id = (in[ALERT_ID_INDEX] - DECIMAL_DIGIT_MIN) * DECIMAL_BASE +
                      in[ALERT_ID_SECOND_DIGIT_INDEX] - DECIMAL_DIGIT_MIN;
  const unsigned seq = (in[ALERT_SEQUENCE_FIRST_INDEX] - DECIMAL_DIGIT_MIN) * DECIMAL_HUNDREDS +
                       (in[ALERT_SEQUENCE_SECOND_INDEX] - DECIMAL_DIGIT_MIN) * DECIMAL_BASE +
                       in[ALERT_SEQUENCE_THIRD_INDEX] - DECIMAL_DIGIT_MIN;
  if (zone > REAL_ZONE_MAX || seq < SEQUENCE_MIN || seq > MAX_TRIALS) return false;
  out = {static_cast<uint8_t>(zone), static_cast<uint8_t>(id), static_cast<uint16_t>(seq)};
  return true;
}

inline bool parseAck(const char* in, size_t len, Ack& out) {
  if (!in || len != ACK_REQUIRED_LENGTH || memcmp(in, "ACK|#", ACK_PREFIX_LENGTH)) return false;
  if (!isDigit(in[ACK_SEQUENCE_FIRST_INDEX]) || !isDigit(in[ACK_SEQUENCE_SECOND_INDEX]) ||
      !isDigit(in[ACK_SEQUENCE_THIRD_INDEX])) return false;
  const unsigned seq = (in[ACK_SEQUENCE_FIRST_INDEX] - DECIMAL_DIGIT_MIN) * DECIMAL_HUNDREDS +
                       (in[ACK_SEQUENCE_SECOND_INDEX] - DECIMAL_DIGIT_MIN) * DECIMAL_BASE +
                       in[ACK_SEQUENCE_THIRD_INDEX] - DECIMAL_DIGIT_MIN;
  if (seq < SEQUENCE_MIN || seq > MAX_TRIALS) return false;
  out = {static_cast<uint16_t>(seq)};
  return true;
}

#ifdef ARDUINO
inline bool radioBegin() {
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);
  LoRa.setPins(LORA_NSS, LORA_RST, LORA_DIO0);
  if (!LoRa.begin(LORA_FREQUENCY)) return false;
  LoRa.setTxPower(LORA_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);
  LoRa.setSpreadingFactor(LORA_SPREADING_FACTOR);
  LoRa.setSignalBandwidth(LORA_BANDWIDTH_HZ);
  LoRa.setCodingRate4(LORA_CODING_RATE);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.enableCrc();
  LoRa.receive();
  return true;
}
#endif
}
