#include "config.h"
#include "protocol.h"
#include "radio.h"
#include "debug_trace.h"
#include <Arduino.h>
#include <EEPROM.h>
#include <LoRa.h>
#include <avr/pgmspace.h>
#include <stdlib.h>
#include <string.h>

struct __attribute__((packed)) StoreHeader {
  uint8_t magic, version;
  uint16_t sequence;
  uint8_t zone, sent[ZONE_COUNT], received[ZONE_COUNT], head, count, checksum;
};
struct __attribute__((packed)) BackupRecord {
  uint8_t zone, trial, timeOfDay[TIME_OF_DAY_BYTES];
  uint16_t latencyMs;
  uint8_t flags;
  int16_t rssiDbm;
  int8_t snrQuarterDb;
  uint8_t reserved;
};
static_assert(sizeof(StoreHeader) == EEPROM_HEADER_COPY_BYTES,
              "EEPROM header copy size must match its allocation");
static_assert(EEPROM_HEADER_COPY_BYTES * EEPROM_HEADER_COPIES == EEPROM_HEADER_BYTES,
              "EEPROM header copy layout mismatch");
static_assert(sizeof(BackupRecord) == EEPROM_RECORD_BYTES,
              "EEPROM record size must match its budget");
static_assert(EEPROM_LOG_ADDR + EEPROM_LOG_RECORDS * EEPROM_RECORD_BYTES <= EEPROM_TOTAL_BYTES,
              "EEPROM data exceeds Nano EEPROM");
StoreHeader store;
uint8_t activeHeaderCopy = 255;
uint16_t headerSequence = 0;
bool headerValid = false;
uint8_t logCount = 0, logHead = 0;
uint8_t modeTest = 0, bootModeTest = 0, zone = 1;
uint32_t clockSetAt = 0, clockSetSeconds = 0;
bool clockIsSet = false;
enum RunState { IDLE, WAIT_ACK, TEST_GAP, BLOCK_DONE, CAL_GAP, WALK_GAP };
RunState state = IDLE;
enum TrialOutput { STUDY_OUTPUT, CAL_OUTPUT, WALK_OUTPUT };
TrialOutput activeOutput = STUDY_OUTPUT;
uint32_t t0 = 0, ackDeadline = 0, scheduledStart = 0;
uint16_t activeSeq = 0, latency = 0, zoneZeroSeq = 0;
#ifdef BADGE_DEBUG
uint16_t traceTrialOverride = 0;
// Survives a reset without power loss; random after a true power-up.
static uint32_t traceInTrial __attribute__((section(".noinit")));
static const uint32_t TRACE_IN_TRIAL_MAGIC = 0x7A1A1B0CUL;
#endif
uint8_t activeZone = 1;
int16_t lastRssi = 0;
int8_t lastSnrQuarter = 0;
bool received = false, onTime = false;
bool txReinitFailed = false;
bool txFailedPending = false;
uint8_t blockDone = 0, calRemaining = 0;
uint32_t intervalMs = TEST_INTERVAL_MS;
bool calMode = false, walkMode = false, testBlockActive = false;
char commandLine[SERIAL_LINE_BYTES];
uint8_t commandLength = 0;
bool commandTooLong = false;
bool buttonRawLast = false, buttonStable = false, pressActive = false, longHandled = false,
     pressSuppressed = false;
uint32_t rawEdgeAt = 0, pressStarted = 0, firstEdgeMicros = 0, pressToTx = 0;
bool pressEdgePending = false, pressTimingActive = false;
uint32_t ledPulseUntil = 0, heartbeatAt = 0, ledSolidUntil = 0;
uint32_t blockDoneUntil = 0;
bool ledPulseActive = false, ledSolidActive = false, blockDoneActive = false;
uint8_t errorBlinks = 0, zoneBlinks = 0;
uint32_t blinkAt = 0;
bool ledPhase = false;

// Calculate the EEPROM header XOR checksum, excluding the final checksum byte.
uint8_t checksum(const StoreHeader &header) {
  uint8_t c = 0;
  const uint8_t *p = (const uint8_t *)&header;
  for (uint8_t i = 0; i < sizeof(StoreHeader) - 1; i++) {
    c ^= p[i];
  }
  return c;
}
bool validHeader(const StoreHeader &header) {
  return header.magic == EEPROM_MAGIC_VALUE && header.version == EEPROM_FORMAT_VERSION &&
         header.checksum == checksum(header);
}
// Write the inactive/older copy and commit its magic byte last.
void saveHeader() {
  store.magic = EEPROM_MAGIC_VALUE;
  store.version = EEPROM_FORMAT_VERSION;
  store.sequence = headerSequence + 1;
  store.checksum = checksum(store);
  const uint8_t target = headerValid ? (uint8_t)(activeHeaderCopy ^ 1U) : 0;
  const uint16_t base = (uint16_t)target * EEPROM_HEADER_COPY_BYTES;
  const uint8_t *bytes = (const uint8_t *)&store;
  EEPROM.update(base + EEPROM_MAGIC_ADDR, 0);
  for (uint8_t i = 1; i < sizeof(StoreHeader); i++) {
    EEPROM.update(base + i, bytes[i]);
  }
  EEPROM.update(base + EEPROM_MAGIC_ADDR, store.magic);
  activeHeaderCopy = target;
  headerSequence = store.sequence;
  headerValid = true;
#ifdef BADGE_DEBUG
  traceQueue(TRACE_EEPROM, traceTrialOverride ? traceTrialOverride : activeSeq, 0, activeZone);
#endif
}
// Select the newest valid EEPROM header copy or initialize an empty store.
void loadStore() {
  StoreHeader copies[EEPROM_HEADER_COPIES];
  for (uint8_t copy = 0; copy < EEPROM_HEADER_COPIES; copy++) {
    uint8_t *bytes = (uint8_t *)&copies[copy];
    const uint16_t base = (uint16_t)copy * EEPROM_HEADER_COPY_BYTES;
    for (uint8_t i = 0; i < sizeof(StoreHeader); i++) {
      bytes[i] = EEPROM.read(base + i);
    }
  }
  const bool valid0 = validHeader(copies[0]);
  const bool valid1 = validHeader(copies[1]);
#ifdef BADGE_DEBUG
  traceQueue(TRACE_STORE, 0, (valid0 ? 1 : 0) | (valid1 ? 2 : 0));
#endif
  activeHeaderCopy = 255;
  headerSequence = 0;
  headerValid = false;
  if (valid0 || valid1) {
    uint8_t selected = valid0 ? 0 : 1;
    if (valid0 && valid1 && (int16_t)(copies[0].sequence - copies[1].sequence) <= 0) {
      selected = 1;
    }
    store = copies[selected];
    activeHeaderCopy = selected;
    headerSequence = store.sequence;
    headerValid = true;
  } else {
    memset(&store, 0, sizeof store);
    store.magic = EEPROM_MAGIC_VALUE;
    store.version = EEPROM_FORMAT_VERSION;
    store.zone = FIRST_REAL_ZONE;
    saveHeader();
  }
  bool countersClamped = false;
  for (uint8_t z = 0; z < ZONE_COUNT; z++) {
    if (store.sent[z] > MAX_TRIALS) {
      store.sent[z] = MAX_TRIALS;
      countersClamped = true;
    }
    if (store.received[z] > MAX_TRIALS) {
      store.received[z] = MAX_TRIALS;
      countersClamped = true;
    }
  }
  if (countersClamped) {
    saveHeader();
  }
  zone = store.zone;
  if (zone < FIRST_REAL_ZONE || zone > LAST_REAL_ZONE) {
    zone = FIRST_REAL_ZONE;
  }
  logHead = store.head % EEPROM_LOG_RECORDS;
  logCount = store.count > EEPROM_LOG_RECORDS ? 0 : store.count;
}
// Set the badge status LED output.
void setLed(bool on) { digitalWrite(STATUS_LED_PIN, on ? HIGH : LOW); }
// Return the current software clock in seconds since midnight.
uint32_t clockSeconds() {
  return (clockSetSeconds + (uint32_t)(millis() - clockSetAt) / MILLISECONDS_PER_SECOND) %
         SOFTWARE_CLOCK_DAY_SECONDS;
}
// Measure supply voltage using the internal bandgap reference.
long readVcc() {
  ADMUX = _BV(REFS0) | BANDGAP_MUX;
  delay(ADC_SETTLE_MS);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) {
  }
  uint16_t raw = ADC;
  return raw ? BANDGAP_MV_TIMES_ADC / raw : 0;
}
// Convert the divider ADC reading into battery millivolts.
uint32_t batteryMv() {
  long vcc = readVcc();
  uint16_t adc = analogRead(BATTERY_PIN);
  return (uint32_t)adc * (uint32_t)vcc / ADC_MAX_COUNT * (BATTERY_R1_OHM + BATTERY_R2_OHM) /
         BATTERY_R2_OHM;
}
// Estimate free SRAM from the heap and stack positions.
int freeRam() {
  extern int __heap_start, *__brkval;
  int local;
  return (int)&local - (__brkval ? (int)__brkval : (int)&__heap_start);
}
// Return the next token in a mutable space-delimited command line.
char *nextToken(char **cursor) {
  while (**cursor == ' ') {
    ++*cursor;
  }
  if (!**cursor) {
    return 0;
  }
  char *token = *cursor;
  while (**cursor && **cursor != ' ') {
    ++*cursor;
  }
  if (**cursor) {
    **cursor = 0;
    ++*cursor;
  }
  return token;
}
// Compare a RAM command token with a flash-resident command name.
bool commandIs(const char *command, PGM_P expected) { return strcmp_P(command, expected) == 0; }
// Read and report battery voltage and low-voltage warnings.
void printBattery() {
  uint32_t mv = batteryMv();
  if (mv * BATTERY_R2_OHM / (BATTERY_R1_OHM + BATTERY_R2_OHM) < BATTERY_DIVIDER_MIN_MV) {
    Serial.println(F("# no battery divider detected"));
    return;
  }
  Serial.print(F("# Battery "));
  Serial.print(mv / MILLISECONDS_PER_SECOND);
  Serial.print('.');
  if (mv % MILLISECONDS_PER_SECOND < DECIMAL_HUNDREDS) {
    Serial.print('0');
  }
  if (mv % MILLISECONDS_PER_SECOND < DECIMAL_BASE) {
    Serial.print('0');
  }
  Serial.print(mv % MILLISECONDS_PER_SECOND);
  Serial.println(F(" V"));
  if (mv < BATTERY_LOW_MV) {
    Serial.println(F("# WARNING battery below 3.50 V"));
  }
}
// Print millivolts as a fixed three-decimal voltage.
void printVolts(uint32_t mv) {
  Serial.print(mv / MILLISECONDS_PER_SECOND);
  Serial.print('.');
  if (mv % MILLISECONDS_PER_SECOND < DECIMAL_HUNDREDS) {
    Serial.print('0');
  }
  if (mv % MILLISECONDS_PER_SECOND < DECIMAL_BASE) {
    Serial.print('0');
  }
  Serial.print(mv % MILLISECONDS_PER_SECOND);
}
// Print the exact live trial CSV header.
void printHeader() {
  Serial.println(F("Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"));
}
// Print one live trial row using the required CSV columns.
void printData(uint8_t z, uint8_t trial, const char *timeText, bool got, uint16_t lat,
               int16_t rssi, int8_t snr, bool timely, bool hasPress, uint32_t pressMs) {
  Serial.print(F("Zone "));
  Serial.print(z);
  Serial.print(',');
  Serial.print(trial);
  Serial.print(',');
  Serial.print(timeText);
  Serial.print(',');
  if (got) {
    char f[FORMAT_NUMBER_BUFFER_BYTES];
    Protocol::formatLatency(f, lat);
    Serial.print(f);
  } else {
    Serial.print('-');
  }
  Serial.print(',');
  Serial.print(got ? 1 : 0);
  Serial.print(',');
  Serial.print(timely ? 1 : 0);
  Serial.print(',');
  if (got) {
    Serial.print(rssi);
  } else {
    Serial.print('-');
  }
  Serial.print(',');
  if (got) {
    char f[FORMAT_NUMBER_BUFFER_BYTES];
    Protocol::formatSnr(f, snr);
    Serial.print(f);
  } else {
    Serial.print('-');
  }
  Serial.print(',');
  if (hasPress) {
    Serial.print(pressMs / DECIMAL_BASE);
    Serial.print('.');
    Serial.print(pressMs % DECIMAL_BASE);
  } else {
    Serial.print('-');
  }
  Serial.println();
}
// Append one finalized real-zone row to the EEPROM ring buffer.
void appendLog(uint8_t z, uint8_t trial, uint32_t tod, bool got, uint16_t lat, bool timely,
               int16_t rssi, int8_t snr) {
  BackupRecord rec = {0};
  rec.zone = z;
  rec.trial = trial;
  rec.timeOfDay[0] = (uint8_t)tod;
  rec.timeOfDay[1] = (uint8_t)(tod >> BITS_PER_BYTE);
  rec.timeOfDay[TIME_OF_DAY_HIGH_BYTE_INDEX] = (uint8_t)(tod >> BITS_PER_TWO_BYTES);
  rec.latencyMs = got ? lat : MAX_UINT16_VALUE;
  rec.flags = (got ? BACKUP_FLAG_RECEIVED : 0) | (timely ? BACKUP_FLAG_ON_TIME : 0);
  rec.rssiDbm = rssi;
  rec.snrQuarterDb = snr;
  uint16_t addr = EEPROM_LOG_ADDR + (uint16_t)logHead * EEPROM_RECORD_BYTES;
  const uint8_t *bytes = (const uint8_t *)&rec;
  for (uint8_t i = 0; i < EEPROM_RECORD_BYTES; i++) {
    EEPROM.update(addr + i, bytes[i]);
  }
#ifdef BADGE_DEBUG
  traceQueue(TRACE_EEPROM, trial, 1, z);
#endif
  logHead = (logHead + 1) % EEPROM_LOG_RECORDS;
  if (logCount < EEPROM_LOG_RECORDS) {
    logCount++;
  }
  store.head = logHead;
  store.count = logCount;
  saveHeader();
}
// Dump backup records oldest first in the live CSV format.
void printLog() {
  printHeader();
  uint8_t first = (uint8_t)((logHead + EEPROM_LOG_RECORDS - logCount) % EEPROM_LOG_RECORDS);
  for (uint8_t n = 0; n < logCount; n++) {
    BackupRecord rec;
    uint16_t addr =
        EEPROM_LOG_ADDR + (uint16_t)((first + n) % EEPROM_LOG_RECORDS) * EEPROM_RECORD_BYTES;
    uint8_t *bytes = (uint8_t *)&rec;
    for (uint8_t i = 0; i < EEPROM_RECORD_BYTES; i++) {
      bytes[i] = EEPROM.read(addr + i);
    }
    uint32_t sec = (uint32_t)rec.timeOfDay[0] | ((uint32_t)rec.timeOfDay[1] << BITS_PER_BYTE) |
                   ((uint32_t)rec.timeOfDay[TIME_OF_DAY_HIGH_BYTE_INDEX] << BITS_PER_TWO_BYTES);
    char tm[TIME_TEXT_BYTES];
    Protocol::formatTime(tm, sec);
    bool got = rec.flags & BACKUP_FLAG_RECEIVED;
    printData(rec.zone, rec.trial, tm, got, rec.latencyMs, rec.rssiDbm, rec.snrQuarterDb,
              (rec.flags & BACKUP_FLAG_ON_TIME) != 0, false, 0);
  }
}
// Parse a bounded unsigned decimal token.
bool parseUint(const char *s, uint16_t &v) {
  if (!s || !*s) {
    return false;
  }
  uint32_t n = 0;
  while (*s) {
    if (*s < '0' || *s > '9') {
      return false;
    }
    n = n * DECIMAL_BASE + (uint8_t)(*s - '0');
    if (n > MAX_UINT16_VALUE) {
      return false;
    }
    s++;
  }
  v = (uint16_t)n;
  return true;
}
// Schedule the LED blink count for the selected zone.
void ledZoneCount(uint8_t n) {
  zoneBlinks = n;
  blinkAt = millis();
  ledPhase = false;
  setLed(false);
}
// Persist a real-zone send count, then transmit one alert.
void finishTrial(bool got, uint32_t t1);
void beginTrial(uint8_t trialZone, bool includePress) {
  if (state == WAIT_ACK) {
    return;
  }
  uint8_t z = trialZone;
  activeZone = z;
  if (z > 0) {
    uint8_t count = store.sent[z];
    if (count >= MAX_TRIALS) {
      Serial.println(F("# ZONE FULL"));
      errorBlinks = ERROR_BLINK_COUNT;
      blinkAt = millis();
      return;
    }
    count++;
    store.sent[z] = count;
#ifdef BADGE_DEBUG
    traceTrialOverride = count;
#endif
    saveHeader();
#ifdef BADGE_DEBUG
    traceTrialOverride = 0;
#endif
    activeSeq = count;
  } else {
    if (zoneZeroSeq >= MAX_TRIALS) {
      Serial.println(F("# zone 0 calibration sequence full"));
      walkMode = false;
      state = IDLE;
      return;
    }
    activeSeq = ++zoneZeroSeq;
  }
  activeOutput = calMode ? CAL_OUTPUT : (walkMode ? WALK_OUTPUT : STUDY_OUTPUT);
  char packet[PACKET_ALERT_BYTES + TEXT_TERMINATOR_BYTES];
  Protocol::buildAlert(packet, sizeof packet, z, DEVICE_ID, activeSeq);
  uint32_t t0Micros = micros();
  t0 = millis();
#ifdef BADGE_DEBUG
  traceQueue(TRACE_TX_START, activeSeq, 0, z);
#endif
  LoRa.beginPacket();
  LoRa.print(packet);
#ifdef BADGE_DEBUG
  traceInTrial = TRACE_IN_TRIAL_MAGIC;
#endif
  const bool txResult = radioEndPacketWithDeadline();
#ifdef BADGE_DEBUG
  traceQueue(TRACE_TX_END, activeSeq, txResult ? 1 : 0, z);
#endif
  if (!txResult) {
    txReinitFailed = false;
    if (!radioBegin()) {
      txReinitFailed = true;
    }
#ifdef BADGE_DEBUG
    traceQueue(TRACE_REINIT, activeSeq, txReinitFailed ? 0 : 1, z);
#endif
  }
  pressToTx = (uint32_t)(t0Micros - firstEdgeMicros) / MICROSECONDS_PER_TENTH_MILLISECOND;
  ackDeadline = t0 + ACK_TIMEOUT_MS;
  received = false;
  onTime = false;
  state = WAIT_ACK;
  if (!modeTest && includePress) {
    pressEdgePending = true;
  }
  scheduledStart = t0;
  if (!txResult) {
    txFailedPending = true;
    Serial.println(txReinitFailed ? F("# TX timeout; radio reinit failed")
                                  : F("# TX timeout; radio reinitialized"));
    txReinitFailed = false;
  }
}
// Finalize timing and counters, print the result, then append its backup.
void finishTrial(bool got, uint32_t t1) {
  received = got;
  if (got) {
    latency = (uint16_t)(t1 - t0);
    onTime = latency <= ON_TIME_LIMIT_MS;
    if (activeZone > 0) {
      if (store.received[activeZone] < MAX_TRIALS) {
        store.received[activeZone]++;
      }
      saveHeader();
    }
  } else {
    latency = 0;
    onTime = false;
    lastRssi = 0;
    lastSnrQuarter = 0;
  }
  char tm[TIME_TEXT_BYTES];
  Protocol::formatTime(tm, (clockSetSeconds + (uint32_t)(t0 - clockSetAt) /
                                                   MILLISECONDS_PER_SECOND) %
                               SOFTWARE_CLOCK_DAY_SECONDS);
  uint8_t rowZone = activeZone;
  uint8_t rowTrial = activeZone ? store.sent[rowZone] : activeSeq;
  if (activeOutput == CAL_OUTPUT) {
    Serial.print(F("CAL,"));
    Serial.print(rowTrial);
    Serial.print(',');
    Serial.print(t0);
    Serial.print(',');
    Serial.print(t1);
    Serial.print(',');
    if (got) {
      char f[FORMAT_NUMBER_BUFFER_BYTES];
      Protocol::formatLatency(f, latency);
      Serial.print(f);
    } else {
      Serial.print('-');
    }
    Serial.print(',');
    Serial.print(got ? 1 : 0);
    Serial.print(',');
    if (got) {
      Serial.print(lastRssi);
    } else {
      Serial.print('-');
    }
    Serial.print(',');
    if (got) {
      char f[FORMAT_NUMBER_BUFFER_BYTES];
      Protocol::formatSnr(f, lastSnrQuarter);
      Serial.print(f);
    } else {
      Serial.print('-');
    }
    Serial.println();
  } else if (activeOutput == WALK_OUTPUT) {
    Serial.print(F("WALK,"));
    Serial.print(millis());
    Serial.print(',');
    if (got) {
      Serial.print(lastRssi);
    } else {
      Serial.print('-');
    }
    Serial.print(',');
    if (got) {
      char f[FORMAT_NUMBER_BUFFER_BYTES];
      Protocol::formatSnr(f, lastSnrQuarter);
      Serial.print(f);
    } else {
      Serial.print('-');
    }
    Serial.print(',');
    Serial.println(got ? F("ok") : F("fail"));
  } else {
    printData(rowZone, rowTrial, tm, got, latency, lastRssi, lastSnrQuarter, onTime,
              !modeTest && pressEdgePending, pressToTx);
  }
  pressEdgePending = false;
  if (activeZone > 0 && !calMode && !walkMode) {
    appendLog(rowZone, rowTrial,
              (clockSetSeconds + (uint32_t)(t0 - clockSetAt) / MILLISECONDS_PER_SECOND) %
                  SOFTWARE_CLOCK_DAY_SECONDS,
              got, latency, onTime, lastRssi, lastSnrQuarter);
  }
#ifdef BADGE_DEBUG
  traceInTrial = 0;
  traceFlush('B');
#endif
}
// Poll for a matching ACK until success or the fixed deadline.
void serviceRadio() {
  if (state != WAIT_ACK) {
    return;
  }
  const bool txFailed = txFailedPending;
  txFailedPending = false;
  int packetSize = txFailed ? 0 : LoRa.parsePacket();
  if (packetSize > 0) {
    uint32_t t1 = millis();
#ifdef BADGE_DEBUG
    traceQueue(TRACE_RX, activeSeq, (uint8_t)packetSize, activeZone);
#endif
    char data[PACKET_BUFFER_BYTES];
    uint8_t n = 0;
    while (LoRa.available()) {
      int c = LoRa.read();
      if (n < PACKET_BUFFER_BYTES - 1) {
        data[n++] = (char)c;
      }
    }
    uint16_t ackSeq;
    bool parsedAck = Protocol::parseAck(data, n, ackSeq);
    bool valid = parsedAck && ackSeq == activeSeq;
#ifdef BADGE_DEBUG
    if (!parsedAck)
      traceQueue(n == PACKET_ACK_BYTES ? TRACE_REJECT_FORMAT : TRACE_REJECT_LEN, activeSeq, n,
                 activeZone);
    else if (ackSeq != activeSeq)
      traceQueue(TRACE_REJECT_SEQ, activeSeq, (uint8_t)ackSeq, activeZone);
#endif
    if (valid && (uint32_t)(t1 - t0) <= ACK_TIMEOUT_MS) {
#ifdef BADGE_DEBUG
      traceQueue(TRACE_ACK_RX, activeSeq, 0, activeZone);
#endif
      lastRssi = (int16_t)LoRa.packetRssi();
      lastSnrQuarter = Protocol::snrToQuarter(LoRa.packetSnr());
      finishTrial(true, t1);
      state = IDLE;
      ledPulseUntil = millis() + ACK_BLINK_MS;
      ledPulseActive = true;
      if (testBlockActive) {
        blockDone++;
        if (blockDone >= TEST_TRIALS) {
          testBlockActive = false;
          modeTest = bootModeTest;
          state = BLOCK_DONE;
          ledSolidUntil = millis() + BLOCK_DONE_MS;
          ledSolidActive = true;
          blockDoneUntil = ledSolidUntil;
          blockDoneActive = true;
          setLed(true);
        } else {
          state = TEST_GAP;
          scheduledStart += TEST_INTERVAL_MS;
        }
      } else if (calMode && calRemaining > 0) {
        calRemaining--;
        if (calRemaining == 0) {
          calMode = false;
          state = IDLE;
        } else {
          state = CAL_GAP;
          scheduledStart += intervalMs;
        }
      } else if (walkMode) {
        state = WALK_GAP;
        scheduledStart += WALK_INTERVAL_MS;
      }
      return;
    }
  }
  if (txFailed || (uint32_t)(millis() - ackDeadline) < TIMER_HALF_RANGE_MS) {
#ifdef BADGE_DEBUG
    traceQueue(TRACE_ACK_TIMEOUT, activeSeq, 0, activeZone);
#endif
    uint32_t timeoutAt = millis();
    finishTrial(false, timeoutAt);
    state = IDLE;
    errorBlinks = ERROR_BLINK_COUNT;
    blinkAt = millis();
    if (testBlockActive) {
      blockDone++;
      if (blockDone >= TEST_TRIALS) {
        testBlockActive = false;
        modeTest = bootModeTest;
        state = BLOCK_DONE;
        ledSolidUntil = millis() + BLOCK_DONE_MS;
        ledSolidActive = true;
        blockDoneUntil = ledSolidUntil;
        blockDoneActive = true;
        setLed(true);
      } else {
        state = TEST_GAP;
        scheduledStart += TEST_INTERVAL_MS;
      }
    } else if (calMode && calRemaining) {
      calRemaining--;
      if (calRemaining) {
        state = CAL_GAP;
        scheduledStart += intervalMs;
      } else {
        calMode = false;
      }
    } else if (walkMode) {
      state = WALK_GAP;
      scheduledStart += WALK_INTERVAL_MS;
    }
  }
}
// Print badge mode, counters, battery, clock, and free RAM estimate.
void reportStatus() {
  if (!clockIsSet) {
    Serial.println(F("# clock not set; issue SETTIME hh:mm:ss"));
  }
  Serial.print(F("# STATUS mode="));
  Serial.print(modeTest ? F("TEST") : F("MANUAL"));
  Serial.print(F(" zone="));
  Serial.print(zone);
  for (uint8_t z = FIRST_REAL_ZONE; z <= LAST_REAL_ZONE; z++) {
    Serial.print(F(" z"));
    Serial.print(z);
    Serial.print(F(" sent="));
    Serial.print(store.sent[z]);
    Serial.print(F(" recv="));
    Serial.print(store.received[z]);
  }
  Serial.print(F(" battery_v="));
  printVolts(batteryMv());
  char tm[TIME_TEXT_BYTES];
  Serial.print(F(" time="));
  if (clockIsSet) {
    Protocol::formatTime(tm, clockSeconds());
    Serial.print(tm);
  } else {
    Serial.print(F("not-set"));
  }
  Serial.print(F(" free_ram="));
  Serial.println(freeRam());
}
// Dispatch one uppercase command from the fixed serial buffer.
void handleCommand(char *line) {
  char *cursor = line;
  char *cmd = nextToken(&cursor);
  if (!cmd) {
    return;
  }
  if (state == WAIT_ACK && !commandIs(cmd, PSTR("STOP"))) {
    Serial.println(F("# busy: ACK pending; only STOP accepted"));
    return;
  }
  if (commandIs(cmd, PSTR("STATUS"))) {
    reportStatus();
  } else if (commandIs(cmd, PSTR("BATT"))) {
    printBattery();
  } else if (commandIs(cmd, PSTR("ZONE"))) {
    char *a = nextToken(&cursor);
    uint16_t n;
    if (testBlockActive || state == TEST_GAP) {
      Serial.println(F("# ZONE locked during TEST block"));
    } else if (parseUint(a, n) && n >= FIRST_REAL_ZONE && n <= LAST_REAL_ZONE) {
      zone = n;
      store.zone = zone;
      saveHeader();
    } else {
      Serial.println(F("# invalid ZONE"));
    }
  } else if (commandIs(cmd, PSTR("SETCOUNT"))) {
    char *a = nextToken(&cursor), *b = nextToken(&cursor), *c = nextToken(&cursor);
    uint16_t z, s, r;
    if (parseUint(a, z) && parseUint(b, s) && parseUint(c, r) && z >= FIRST_REAL_ZONE &&
        z <= LAST_REAL_ZONE && state != WAIT_ACK &&
        s <= MAX_TRIALS && r <= MAX_TRIALS) {
      store.sent[z] = s;
      store.received[z] = r;
      saveHeader();
    } else {
      Serial.println(F("# invalid SETCOUNT"));
    }
  } else if (commandIs(cmd, PSTR("SETTIME"))) {
    char *a = nextToken(&cursor);
    if (a && strlen(a) == TIME_TEXT_LENGTH && a[TIME_HOUR_SEPARATOR_INDEX] == ':' &&
        a[TIME_MINUTE_SEPARATOR_INDEX] == ':') {
      char hh[TIME_COMPONENT_BYTES] = {a[TIME_HOUR_TENS_INDEX], a[TIME_HOUR_ONES_INDEX], 0};
      char mm[TIME_COMPONENT_BYTES] = {a[TIME_MINUTE_TENS_INDEX], a[TIME_MINUTE_ONES_INDEX], 0};
      char ss[TIME_COMPONENT_BYTES] = {a[TIME_SECOND_TENS_INDEX], a[TIME_SECOND_ONES_INDEX], 0};
      uint16_t h, m, s;
      if (parseUint(hh, h) && parseUint(mm, m) && parseUint(ss, s) && h < HOURS_PER_DAY &&
          m < SECONDS_PER_MINUTE && s < SECONDS_PER_MINUTE) {
        clockSetSeconds = (uint32_t)h * SECONDS_PER_HOUR +
                          (uint32_t)m * SECONDS_PER_MINUTE + s;
        clockSetAt = millis();
        clockIsSet = true;
      } else {
        Serial.println(F("# invalid SETTIME"));
      }
    } else {
      Serial.println(F("# invalid SETTIME"));
    }
  } else if (commandIs(cmd, PSTR("START"))) {
    if (state == IDLE) {
      modeTest = 1;
      testBlockActive = true;
      blockDone = 0;
      scheduledStart = millis();
      state = TEST_GAP;
    }
  } else if (commandIs(cmd, PSTR("STOP"))) {
    if (testBlockActive || calMode || walkMode) {
      if (testBlockActive) {
        modeTest = bootModeTest;
      }
      testBlockActive = false;
      calMode = false;
      walkMode = false;
      calRemaining = 0;
      if (state != WAIT_ACK) {
        state = IDLE;
      }
      Serial.println(F("# stopped"));
    }
  } else if (commandIs(cmd, PSTR("DUMP"))) {
    printLog();
  } else if (commandIs(cmd, PSTR("CLEAR"))) {
    char *a = nextToken(&cursor);
    if (a && commandIs(a, PSTR("YES"))) {
      for (uint16_t i = 0; i < EEPROM_LOG_RECORDS * EEPROM_RECORD_BYTES; i++) {
        EEPROM.update(EEPROM_LOG_ADDR + i, 0xFF);
      }
      logHead = 0;
      logCount = 0;
      store.head = 0;
      store.count = 0;
      saveHeader();
    } else {
      Serial.println(F("# use CLEAR YES"));
    }
  } else if (commandIs(cmd, PSTR("CAL"))) {
    char *a = nextToken(&cursor), *b = nextToken(&cursor);
    uint16_t n = CAL_DEFAULT_TRIALS,
             s = CAL_DEFAULT_INTERVAL_MS / MILLISECONDS_PER_SECOND;
    if (a && !parseUint(a, n)) {
      n = 0;
    }
    if (b && !parseUint(b, s)) {
      s = 0;
    }
    if (n >= 1 && n <= CAL_MAX_TRIALS && s >= 1 && state == IDLE) {
      calRemaining = (uint8_t)n;
      zoneZeroSeq = 0;
      intervalMs = (uint32_t)s * MILLISECONDS_PER_SECOND;
      calMode = true;
      walkMode = false;
      testBlockActive = false;
      scheduledStart = millis();
      state = CAL_GAP;
      Serial.println(F("CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB"));
    } else {
      Serial.println(F("# invalid or busy CAL"));
    }
  } else if (commandIs(cmd, PSTR("WALK"))) {
    if (state == IDLE) {
      walkMode = true;
      zoneZeroSeq = 0;
      calMode = false;
      testBlockActive = false;
      scheduledStart = millis();
      state = WALK_GAP;
    } else {
      Serial.println(F("# busy"));
    }
  } else {
    Serial.println(F("# unknown command"));
  }
}
// Read complete serial command lines without dynamic allocation.
void serviceSerial() {
  uint8_t budget = SERIAL_BYTES_PER_LOOP;
  while (Serial.available() && budget > 0) {
    budget--;
    char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      if (commandTooLong) {
        Serial.println(F("# line too long"));
      } else {
        commandLine[commandLength] = '\0';
        handleCommand(commandLine);
      }
      commandLength = 0;
      commandTooLong = false;
    } else if (commandTooLong) {
      continue;
    } else if (commandLength < SERIAL_LINE_BYTES - 1) {
      commandLine[commandLength++] = c;
    } else {
      commandTooLong = true;
    }
  }
}
// Debounce the button and classify short and long presses.
void serviceButton() {
  bool raw = digitalRead(BUTTON_PIN) == LOW;
  uint32_t now = millis();
  if (raw != buttonRawLast) {
    buttonRawLast = raw;
    rawEdgeAt = now;
    if (raw) {
      if (!pressTimingActive) {
        firstEdgeMicros = micros();
        pressTimingActive = true;
      }
      pressSuppressed = pressSuppressed || state == WAIT_ACK;
      setLed(true);
    }
  }
  if (!raw && !buttonStable && !pressActive &&
      (uint32_t)(now - rawEdgeAt) >= DEBOUNCE_MS && pressTimingActive) {
    pressTimingActive = false;
    firstEdgeMicros = 0;
    pressSuppressed = false;
  }
  if (raw != buttonStable && (uint32_t)(now - rawEdgeAt) >= DEBOUNCE_MS) {
    buttonStable = raw;
    if (!buttonStable) {
      pressTimingActive = false;
      firstEdgeMicros = 0;
    }
    if (buttonStable) {
      pressActive = true;
      pressStarted = now;
      longHandled = false;
      if (pressSuppressed || state == WAIT_ACK) {
        pressSuppressed = true;
#ifdef BADGE_DEBUG
        traceQueue(TRACE_BTN_IGNORED, 0, 1);
#endif
      } else if (!modeTest && state == IDLE) {
#ifdef BADGE_DEBUG
        traceQueue(TRACE_BUTTON, store.sent[zone] < MAX_TRIALS ? store.sent[zone] + 1 : 0, 1, zone);
#endif
        beginTrial(zone, true);
      }
#ifdef BADGE_DEBUG
      else if (!modeTest) {
        traceQueue(TRACE_BTN_IGNORED, 0, 2);
      }
#endif
    } else if (pressActive) {
      uint32_t duration = now - pressStarted;
      pressActive = false;
      if (pressSuppressed) {
        pressSuppressed = false;
        longHandled = false;
        return;
      }
      if (longHandled) {
        return;
      }
      if (duration < LONG_PRESS_MS) {
        if (state == WAIT_ACK) {
          return;
        }
        if (state == TEST_GAP) {
          testBlockActive = false;
          modeTest = bootModeTest;
          state = IDLE;
          Serial.println(F("# TEST aborted"));
          return;
        }
        if (walkMode) {
          walkMode = false;
          state = IDLE;
          Serial.println(F("# WALK stopped"));
          return;
        }
        if (modeTest && state == IDLE) {
          testBlockActive = true;
          blockDone = 0;
          scheduledStart = now;
          state = TEST_GAP;
        }
      }
    }
  }
  if (modeTest && pressActive && !longHandled &&
      (uint32_t)(now - pressStarted) >= LONG_PRESS_MS) {
    longHandled = true;
    if (testBlockActive || state == TEST_GAP || state == WAIT_ACK) {
      Serial.println(F("# zone locked during a block (abort with a short press first)"));
      return;
    }
    zone = zone >= LAST_REAL_ZONE ? FIRST_REAL_ZONE : zone + 1;
    store.zone = zone;
    saveHeader();
    ledZoneCount(zone);
  }
}
// Update heartbeat, result, error, and zone LED patterns.
void serviceLed() {
  uint32_t now = millis();
  if (ledSolidActive && (int32_t)(now - ledSolidUntil) < 0) {
    setLed(true);
    return;
  }
  if (ledSolidActive) {
    ledSolidActive = false;
    setLed(false);
  }
  if (errorBlinks) {
    if ((uint32_t)(now - blinkAt) >= ERROR_BLINK_INTERVAL_MS) {
      blinkAt = now;
      ledPhase = !ledPhase;
      setLed(ledPhase);
      if (!ledPhase && --errorBlinks == 0) {
        setLed(false);
      }
    }
    return;
  }
  if (zoneBlinks) {
    if ((uint32_t)(now - blinkAt) >= ZONE_BLINK_INTERVAL_MS) {
      blinkAt = now;
      ledPhase = !ledPhase;
      setLed(ledPhase);
      if (!ledPhase && --zoneBlinks == 0) {
        setLed(false);
      }
    }
    return;
  }
  if (ledPulseActive) {
    if ((int32_t)(now - ledPulseUntil) < 0) {
      setLed(true);
      return;
    }
    ledPulseActive = false;
    setLed(false);
  }
  if (buttonRawLast) {
    setLed(true);
    return;
  }
  if ((uint32_t)(now - heartbeatAt) >= LED_HEARTBEAT_MS) {
    heartbeatAt = now;
    ledPulseUntil = now + LED_PULSE_MS;
    ledPulseActive = true;
    setLed(true);
    return;
  }
  setLed(false);
}
// Select the boot mode and initialize the badge hardware.
void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(STATUS_LED_PIN, OUTPUT);
  Serial.begin(SERIAL_BAUD);
  delay(BOOT_SETTLE_MS);
#ifdef BADGE_DEBUG
  traceQueue(TRACE_BOOT, 0, 0); // ATmega328P bootloaders may clear MCUSR before setup.
  if (traceInTrial == TRACE_IN_TRIAL_MAGIC) traceQueue(TRACE_RESET_IN_TRIAL, 0, 1);
  traceInTrial = 0;
#endif
  bool held = digitalRead(BUTTON_PIN) == LOW;
  bootModeTest = held ? 1 : 0;
  modeTest = bootModeTest;
  buttonRawLast = held;
  buttonStable = held;
  loadStore();
  clockIsSet = false;
  Serial.println(F("# Antenna must be attached before power-up"));
  Serial.println(F("# clock not set; issue SETTIME hh:mm:ss"));
  printHeader();
  if (!radioBegin()) {
#ifdef BADGE_DEBUG
    traceQueue(TRACE_RADIO_FAIL, 0, 0);
    traceFlush('B');
#endif
    Serial.println(F("# LoRa begin failed"));
    while (true) {
      digitalWrite(STATUS_LED_PIN, HIGH);
      delay(LED_PULSE_MS);
      digitalWrite(STATUS_LED_PIN, LOW);
      delay(LED_PULSE_MS);
    }
  }
#ifdef BADGE_DEBUG
  traceQueue(TRACE_RADIO_OK, 0, 0);
#endif
  for (uint8_t i = 0; i < (modeTest ? TEST_MODE_FLASH_COUNT : 1); i++) {
    digitalWrite(STATUS_LED_PIN, HIGH);
    delay(LED_PULSE_MS);
    digitalWrite(STATUS_LED_PIN, LOW);
    if (i + 1 < (modeTest ? TEST_MODE_FLASH_COUNT : 1)) {
      delay(LED_PULSE_MS);
    }
  }
#ifdef BADGE_DEBUG
  traceFlush('B');
#endif
}
// Service commands, button, ACK wait, scheduled trials, and LED timing.
void loop() {
  serviceSerial();
  serviceButton();
  serviceRadio();
  uint32_t now = millis();
  if ((state == TEST_GAP || state == CAL_GAP || state == WALK_GAP) &&
      (uint32_t)(now - scheduledStart) < TIMER_HALF_RANGE_MS) {
    if (state == TEST_GAP) {
      if (!testBlockActive) {
        state = IDLE;
      } else {
        beginTrial(zone, false);
      }
    } else if (state == CAL_GAP) {
      if (calRemaining) {
        beginTrial(CAL_ZONE, false);
      } else {
        calMode = false;
        state = IDLE;
      }
    } else if (state == WALK_GAP) {
      beginTrial(CAL_ZONE, false);
    }
  }
  if (state == BLOCK_DONE && blockDoneActive &&
      (int32_t)(now - blockDoneUntil) >= 0) {
    blockDoneActive = false;
    setLed(false);
    state = IDLE;
    Serial.println(F("# TEST block complete"));
  }
  serviceLed();
#ifdef BADGE_DEBUG
  if (state != WAIT_ACK) {
    TRACE_CHECK_RADIO();
    traceFlush('B');
  }
#endif
}
