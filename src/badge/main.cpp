#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <RTClib.h>
#include "protocol.h"
#include "pins.h"

RTC_DS3231 rtc;
Preferences prefs;
bool rtcOk = false, rtcLost = false, testMode = false;
uint8_t zone = REAL_ZONE_MIN;
uint16_t trials[ZONE_COUNT] = {};
uint32_t sent[ZONE_COUNT] = {}, received[ZONE_COUNT] = {};
uint32_t heartbeatAt = ZERO, ledUntil = ZERO, solidUntil = ZERO;
bool stableButton = false, rawButton = false, longHandled = false;
uint32_t rawChanged = ZERO, pressedAt = ZERO;
char line[SERIAL_COMMAND_BUFFER_SIZE];
size_t lineLen = ZERO;
bool blockActive = false, walkActive = false;
uint8_t blinkPending = ZERO;
bool blinkPhase = false;
uint32_t blinkAt = ZERO;
uint16_t testRemaining = ZERO;
uint32_t testDue = ZERO;

void clockText(char* buffer) {
  const DateTime now = rtcOk ? rtc.now() : DateTime(RTC_BASE_YEAR, RTC_BASE_MONTH, RTC_BASE_DAY) +
      TimeSpan(millis() / SECONDS_PER_MILLISECOND);
  snprintf(buffer, CLOCK_BUFFER_SIZE, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
}

void ledPulse(uint32_t duration) { ledUntil = millis() + duration; }

void blinkCount(uint8_t count) {
  for (uint8_t i = ZERO; i < count; ++i) {
    digitalWrite(BADGE_LED, HIGH);
    delay(LED_PATTERN_ON_MS);
    digitalWrite(BADGE_LED, LOW);
    delay(LED_PATTERN_OFF_MS);
  }
}

void heartbeat() {
  const uint32_t now = millis();
  if (static_cast<int32_t>(solidUntil - now) > ZERO) {
    digitalWrite(BADGE_LED, HIGH);
    return;
  }
  const uint32_t patternInterval = blinkPhase ? LED_PATTERN_OFF_MS : LED_PATTERN_ON_MS;
  if (blinkPending && static_cast<uint32_t>(now - blinkAt) >= patternInterval) {
    blinkAt = now;
    blinkPhase = !blinkPhase;
    digitalWrite(BADGE_LED, blinkPhase);
    if (!blinkPhase) --blinkPending;
  } else if (!blinkPending) {
    if (static_cast<uint32_t>(now - heartbeatAt) >= HEARTBEAT_MS) {
      heartbeatAt = now;
      ledPulse(HEARTBEAT_ON_MS);
    }
    digitalWrite(BADGE_LED, static_cast<int32_t>(ledUntil - now) > ZERO ? HIGH : LOW);
  }
}

void queueBlink(uint8_t count) {
  blinkPending = count;
  blinkPhase = false;
  blinkAt = millis() - LED_PATTERN_ON_MS;
}

void loadPrefs() {
  prefs.begin("badge", false);
  zone = prefs.getUChar("zone", REAL_ZONE_MIN);
  if (zone < REAL_ZONE_MIN || zone > REAL_ZONE_MAX) zone = REAL_ZONE_MIN;
  for (uint8_t i = ZERO; i < ZONE_COUNT; ++i) {
    char key[NVS_KEY_BUFFER_SIZE];
    snprintf(key, sizeof(key), "t%u", i);
    trials[i] = prefs.getUShort(key, ZERO);
  }
}

void saveTrial(uint8_t targetZone, uint16_t trial) {
  trials[targetZone] = trial;
  char key[NVS_KEY_BUFFER_SIZE];
  snprintf(key, sizeof(key), "t%u", targetZone);
  prefs.putUShort(key, trial);
}

void saveZone() { prefs.putUChar("zone", zone); }

float batteryVolts() {
  uint32_t sum = ZERO;
  for (uint8_t i = ZERO; i < BATTERY_SAMPLE_COUNT; ++i) sum += analogReadMilliVolts(BADGE_BATTERY);
  return (sum / static_cast<float>(BATTERY_SAMPLE_COUNT)) * TYPICAL_DIVIDER_RATIO * BATT_CAL_FACTOR /
      MILLIVOLTS_PER_VOLT;
}

void printStatus() {
  char time[CLOCK_BUFFER_SIZE];
  clockText(time);
  Serial.printf("mode=%s zone=%u trials=%u/%u/%u sent=%lu/%lu/%lu received=%lu/%lu/%lu battery=%.3fV time=%s rtcLost=%u free=%lu\n",
      testMode ? "TEST" : "MANUAL", zone,
      trials[FIRST_VISIBLE_ZONE], trials[SECOND_VISIBLE_ZONE], trials[THIRD_VISIBLE_ZONE],
      static_cast<unsigned long>(sent[FIRST_VISIBLE_ZONE]), static_cast<unsigned long>(sent[SECOND_VISIBLE_ZONE]),
      static_cast<unsigned long>(sent[THIRD_VISIBLE_ZONE]), static_cast<unsigned long>(received[FIRST_VISIBLE_ZONE]),
      static_cast<unsigned long>(received[SECOND_VISIBLE_ZONE]), static_cast<unsigned long>(received[THIRD_VISIBLE_ZONE]),
      batteryVolts(), time, rtcLost ? ONE : ZERO,
      static_cast<unsigned long>(LittleFS.totalBytes() - LittleFS.usedBytes()));
  if (rtcLost) Serial.println("WARNING: RTC lost power");
}

void appendRow(const char* path, const char* header, const char* row) {
  File file = LittleFS.open(path, FILE_APPEND);
  if (file) {
    if (file.size() == ZERO) file.println(header);
    file.println(row);
    file.close();
  }
  Serial.println(row);
}

bool sendTrial(uint8_t targetZone, uint16_t seq, bool saveLog = true,
               uint32_t* startOut = nullptr, uint32_t* endOut = nullptr,
               int* rssiOut = nullptr, float* snrOut = nullptr) {
  char packet[ALERT_BUFFER_SIZE];
  if (!protocol::buildAlert(packet, sizeof(packet), targetZone, DEVICE_ID, seq)) return false;
  char sentTime[CLOCK_BUFFER_SIZE];
  clockText(sentTime);
  LoRa.idle();
  const uint32_t t0 = millis();
  LoRa.beginPacket();
  if (startOut) *startOut = t0;
  LoRa.write(reinterpret_cast<const uint8_t*>(packet), ALERT_REQUIRED_LENGTH);
  LoRa.endPacket();
  LoRa.receive();

  protocol::Ack ack{};
  bool got = false;
  uint32_t t1 = ZERO;
  int rssi = ZERO;
  float snr = ZERO;
  while (static_cast<uint32_t>(millis() - t0) < ACK_TIMEOUT_MS) {
    if (LoRa.parsePacket()) {
      char data[BADGE_ACK_BUFFER_SIZE];
      size_t length = ZERO;
      while (LoRa.available()) {
        const int value = LoRa.read();
        if (length + ONE < sizeof(data)) data[length++] = static_cast<char>(value);
      }
      data[length] = ZERO;
      if (protocol::parseAck(data, length, ack) && ack.seq == seq) {
        t1 = millis();
        rssi = LoRa.packetRssi();
        snr = LoRa.packetSnr();
        got = true;
        break;
      }
    }
  }

  if (endOut) *endOut = got ? t1 : millis();
  if (rssiOut) *rssiOut = rssi;
  if (snrOut) *snrOut = snr;
  const uint32_t elapsed = got ? t1 - t0 : ZERO;
  const bool onTime = got && elapsed <= ON_TIME_LIMIT_MS;
  if (saveLog) {
    char row[LOG_ROW_BUFFER_SIZE];
    if (got) snprintf(row, sizeof(row), "Zone %u,%u,%s,%.3f,1,%u,%d,%.2f", targetZone, seq,
        sentTime, elapsed / MILLIS_PER_SECOND_FLOAT, onTime ? LOG_RECEIVED : LOG_NOT_RECEIVED, rssi, snr);
    else snprintf(row, sizeof(row), "Zone %u,%u,%s,-,0,0,-,-", targetZone, seq, sentTime);
    appendRow("/badge_log.csv", "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB", row);
    ++sent[targetZone];
    if (got) ++received[targetZone];
  }
  if (got) ledPulse(ACK_LED_MS);
  else queueBlink(NO_ACK_BLINKS);
  return got;
}

void runTestBlock() {
  testRemaining = TEST_BLOCK_TRIALS;
  testDue = millis();
  blockActive = true;
}

void serviceTestBlock() {
  if (!blockActive || static_cast<int32_t>(millis() - testDue) < ZERO) return;
  const uint16_t next = trials[zone] + ONE;
  if (next > MAX_TRIALS) {
    Serial.println("ZONE FULL");
    queueBlink(TEST_BLOCK_ERROR_BLINKS);
    blockActive = false;
    return;
  }
  saveTrial(zone, next);
  sendTrial(zone, next);
  if (--testRemaining == ZERO) {
    blockActive = false;
    solidUntil = millis() + BLOCK_DONE_LED_MS;
  } else {
    testDue += TEST_INTERVAL_MS;
  }
}

void runCalibration(uint16_t count, uint32_t intervalSeconds) {
  blockActive = true;
  for (uint16_t i = ZERO; i < count; ++i) {
    const uint16_t next = trials[CALIBRATION_ZONE] + ONE;
    if (next > MAX_TRIALS) {
      Serial.println("ZONE FULL");
      break;
    }
    saveTrial(CALIBRATION_ZONE, next);
    uint32_t start, end;
    int rssi;
    float snr;
    const bool got = sendTrial(CALIBRATION_ZONE, next, false, &start, &end, &rssi, &snr);
    char row[LOG_ROW_BUFFER_SIZE];
    if (got) snprintf(row, sizeof(row), "%u,%lu,%lu,%.3f,1,%d,%.2f", next,
        static_cast<unsigned long>(start), static_cast<unsigned long>(end),
        (end - start) / MILLIS_PER_SECOND_FLOAT, rssi, snr);
    else snprintf(row, sizeof(row), "%u,%lu,%lu,-,0,-,-", next,
        static_cast<unsigned long>(start), static_cast<unsigned long>(end));
    appendRow("/cal_log.csv", "Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB", row);
    if (i + ONE < count) {
      const uint32_t mark = millis();
      while (static_cast<uint32_t>(millis() - mark) < intervalSeconds * SECONDS_PER_MILLISECOND) heartbeat();
    }
  }
  blockActive = false;
}

void walk() {
  walkActive = true;
  uint16_t seq = SEQUENCE_MIN;
  uint32_t mark = ZERO;
  char stopLine[WALK_STOP_BUFFER_SIZE];
  size_t stopLen = ZERO;
  while (walkActive) {
    if (static_cast<uint32_t>(millis() - mark) >= WALK_INTERVAL_MS) {
      mark = millis();
      int rssi = ZERO;
      float snr = ZERO;
      const bool ok = sendTrial(CALIBRATION_ZONE, seq, false, nullptr, nullptr, &rssi, &snr);
      if (ok) Serial.printf("uptime=%lu RSSI=%d SNR=%.2f ok\n", static_cast<unsigned long>(millis()), rssi, snr);
      else Serial.printf("uptime=%lu RSSI=- SNR=- fail\n", static_cast<unsigned long>(millis()));
      seq = seq == MAX_TRIALS ? SEQUENCE_MIN : seq + ONE;
    }
    heartbeat();
    if (digitalRead(BADGE_BUTTON) == LOW) break;
    while (Serial.available()) {
      const char value = Serial.read();
      if (value == '\r') continue;
      if (value == '\n') {
        stopLine[stopLen] = ZERO;
        if (!strcmp(stopLine, "STOP")) walkActive = false;
        stopLen = ZERO;
      } else if (stopLen + ONE < sizeof(stopLine)) stopLine[stopLen++] = value;
    }
  }
  walkActive = false;
}

void handleCommand(char* command) {
  unsigned a, b, c, d, e, f;
  if (!strcmp(command, "STATUS")) printStatus();
  else if (!strcmp(command, "BATT")) {
    const float volts = batteryVolts();
    Serial.printf("Battery %.3f V%s\n", volts, volts < BATTERY_LOW_VOLTS ? " LOW" : "");
  } else if (sscanf(command, "ZONE %u", &a) == ONE && a >= REAL_ZONE_MIN && a <= REAL_ZONE_MAX) {
    zone = a; saveZone(); Serial.println("OK");
  } else if (sscanf(command, "TRIAL %u %u", &a, &b) == TWO && a < ZONE_COUNT && b <= MAX_TRIALS) {
    saveTrial(a, b); Serial.println("OK");
  } else if (sscanf(command, "SETTIME %u-%u-%u %u:%u:%u", &a, &b, &c, &d, &e, &f) == SIX && rtcOk) {
    rtc.adjust(DateTime(a, b, c, d, e, f)); Serial.println("OK");
  } else if (!strcmp(command, "DUMP")) {
    File file = LittleFS.open("/badge_log.csv", FILE_READ);
    if (file) { while (file.available()) Serial.write(file.read()); file.close(); }
  } else if (!strcmp(command, "CLEAR YES")) {
    LittleFS.remove("/badge_log.csv"); Serial.println("CLEARED");
  } else if (sscanf(command, "CAL %u %u", &a, &b) == TWO) runCalibration(a, b);
  else if (sscanf(command, "CAL %u", &a) == ONE) runCalibration(a, CAL_DEFAULT_INTERVAL_S);
  else if (!strcmp(command, "CAL")) runCalibration(CAL_DEFAULT_TRIALS, CAL_DEFAULT_INTERVAL_S);
  else if (!strcmp(command, "WALK")) walk();
  else Serial.println("Unknown command");
}

void serialPoll() {
  while (Serial.available()) {
    const char value = Serial.read();
    if (value == '\r') continue;
    if (value == '\n') {
      line[lineLen] = ZERO;
      handleCommand(line);
      lineLen = ZERO;
    } else if (lineLen + ONE < sizeof(line)) line[lineLen++] = value;
  }
}

void buttonPoll() {
  const bool raw = digitalRead(BADGE_BUTTON) == LOW;
  const uint32_t now = millis();
  if (raw != rawButton) { rawButton = raw; rawChanged = now; }
  if (static_cast<uint32_t>(now - rawChanged) >= DEBOUNCE_MS && stableButton != rawButton) {
    stableButton = rawButton;
    if (stableButton) { pressedAt = now; longHandled = false; }
    else if (!longHandled) {
      if (testMode) {
        if (blockActive) { blockActive = false; solidUntil = now + BLOCK_DONE_LED_MS; }
        else runTestBlock();
      } else {
        const uint16_t next = trials[zone] + ONE;
        if (next > MAX_TRIALS) { Serial.println("ZONE FULL"); queueBlink(TEST_BLOCK_ERROR_BLINKS); }
        else { saveTrial(zone, next); sendTrial(zone, next); }
      }
    }
  }
  if (stableButton && !longHandled && static_cast<uint32_t>(now - pressedAt) >= LONG_PRESS_MS) {
    longHandled = true;
    zone = zone == REAL_ZONE_MAX ? REAL_ZONE_MIN : zone + ONE;
    saveZone();
    queueBlink(zone);
  }
}

void setup() {
  setCpuFrequencyMhz(BADGE_CPU_FREQUENCY_MHZ);
  WiFi.mode(WIFI_OFF);
  btStop();
  Serial.begin(SERIAL_BAUD_RATE);
  pinMode(BADGE_BUTTON, INPUT_PULLUP);
  pinMode(BADGE_LED, OUTPUT);
  analogReadResolution(ADC_RESOLUTION_BITS);
  Wire.begin(I2C_SDA, I2C_SCL);
  delay(STARTUP_SETTLE_MS);
  testMode = digitalRead(BADGE_BUTTON) == LOW;
  blinkCount(testMode ? MODE_TEST_BLINKS : MODE_MANUAL_BLINKS);
  rtcOk = rtc.begin();
  if (!rtcOk) Serial.println("WARNING: RTC missing; software clock active");
  else if (rtc.lostPower()) { rtcLost = true; Serial.println("WARNING: RTC lost power"); }
  if (!LittleFS.begin(false)) { Serial.println("WARNING: LittleFS mount failed; formatting"); LittleFS.begin(true); }
  loadPrefs();
  if (!protocol::radioBegin()) {
    Serial.println("LoRa.begin failed");
    uint32_t flip = ZERO;
    while (true) {
      if (static_cast<uint32_t>(millis() - flip) >= RADIO_FAILURE_BLINK_MS) {
        flip = millis();
        digitalWrite(BADGE_LED, !digitalRead(BADGE_LED));
      }
    }
  }
}

void loop() {
  serialPoll();
  buttonPoll();
  serviceTestBlock();
  heartbeat();
}
