#ifndef DEBUG_TRACE_H
#define DEBUG_TRACE_H

#include <Arduino.h>

#if defined(BADGE_DEBUG) || defined(GATEWAY_DEBUG)
enum TraceCode : uint8_t {
  TRACE_BOOT, TRACE_RADIO_OK, TRACE_RADIO_FAIL, TRACE_BUTTON, TRACE_TX_START,
  TRACE_TX_END, TRACE_RX, TRACE_REJECT_LEN, TRACE_REJECT_FORMAT, TRACE_REJECT_SEQ,
  TRACE_ACK_TX, TRACE_ACK_RX, TRACE_ACK_TIMEOUT, TRACE_EEPROM, TRACE_LCD, TRACE_BUZZER,
  TRACE_STORE, TRACE_REINIT, TRACE_BTN_IGNORED, TRACE_RADIO_LOST, TRACE_NO_LCD,
  TRACE_RESET_IN_TRIAL
};

struct TraceRecord {
  uint32_t ms;
  uint16_t trial;
  uint8_t code;
  uint8_t arg;
  uint8_t zone;
};

static const uint8_t TRACE_CAPACITY = 12;
static TraceRecord traceRecords[TRACE_CAPACITY];
static uint8_t traceCount = 0;
static uint8_t traceDropped = 0;

inline const __FlashStringHelper *traceName(uint8_t code) {
  switch (code) {
  case TRACE_BOOT: return F("BOOT");
  case TRACE_RADIO_OK: return F("RADIO_OK");
  case TRACE_RADIO_FAIL: return F("RADIO_FAIL");
  case TRACE_BUTTON: return F("BTN");
  case TRACE_TX_START: return F("TX_START");
  case TRACE_TX_END: return F("TX_END");
  case TRACE_RX: return F("RX");
  case TRACE_REJECT_LEN: return F("REJECT_LEN");
  case TRACE_REJECT_FORMAT: return F("REJECT_FORMAT");
  case TRACE_REJECT_SEQ: return F("REJECT_SEQ");
  case TRACE_ACK_TX: return F("ACK_TX");
  case TRACE_ACK_RX: return F("RX_ACK");
  case TRACE_ACK_TIMEOUT: return F("ACK_TIMEOUT");
  case TRACE_EEPROM: return F("EEPROM");
  case TRACE_LCD: return F("LCD");
  case TRACE_BUZZER: return F("BUZZ");
  case TRACE_STORE: return F("STORE");
  case TRACE_REINIT: return F("REINIT");
  case TRACE_BTN_IGNORED: return F("BTN_IGNORED");
  case TRACE_RADIO_LOST: return F("RADIO_LOST");
  case TRACE_NO_LCD: return F("NO_LCD");
  case TRACE_RESET_IN_TRIAL: return F("RESET_IN_TRIAL");
  default: return F("UNKNOWN");
  }
}

inline void traceQueue(uint8_t code, uint16_t trial, uint8_t arg = 0, uint8_t zone = 255) {
  if (traceCount >= TRACE_CAPACITY) {
    if (traceDropped != 255) ++traceDropped;
    return;
  }
  TraceRecord &r = traceRecords[traceCount++];
  r.ms = millis();
  r.trial = trial;
  r.code = code;
  r.arg = arg;
  r.zone = zone;
}

inline void traceFlush(char role) {
  for (uint8_t i = 0; i < traceCount; ++i) {
    const TraceRecord &r = traceRecords[i];
    Serial.print('#'); Serial.print(role); Serial.print(','); Serial.print(r.ms);
    Serial.print(",Z");
    if (r.zone > LAST_REAL_ZONE) Serial.print('-'); else Serial.print(r.zone);
    Serial.print(",T"); Serial.print(r.trial); Serial.print(','); Serial.print(traceName(r.code));
    if (r.code == TRACE_BOOT) {
      Serial.println(F(",reset=unknown_bootloader_may_clear_MCUSR"));
    } else {
      Serial.print(",arg="); Serial.println(r.arg);
    }
  }
  if (traceDropped) {
    Serial.print('#'); Serial.print(role); Serial.print(','); Serial.print(millis());
    Serial.print(",Z-,T0,TRACE_DROP,arg="); Serial.println(traceDropped);
  }
  traceCount = 0;
  traceDropped = 0;
}
// Report once when the radio stops answering as an SX127x in LoRa mode.
// Call only after radio.h is included.
#define TRACE_CHECK_RADIO()                                                        \
  do {                                                                             \
    static uint32_t checkedAt = 0;                                                 \
    static bool lost = false;                                                      \
    if ((uint32_t)(millis() - checkedAt) >= 1000UL) {                              \
      checkedAt = millis();                                                        \
      const uint8_t version = radioReadRegister(0x42);                             \
      const bool bad = version != 0x12 || !(radioReadRegister(0x01) & 0x80);       \
      if (bad && !lost) traceQueue(TRACE_RADIO_LOST, 0, version);                  \
      lost = bad;                                                                  \
    }                                                                              \
  } while (0)
#endif

#endif
