#include "config.h"
#include "protocol.h"
#include "radio.h"
#include "debug_trace.h"
#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <LoRa.h>
#include <Wire.h>
#include <avr/pgmspace.h>

LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLUMNS, LCD_ROWS);
uint16_t zoneCount[ZONE_COUNT] = {0, 0, 0, 0};
uint16_t badPackets = 0;
uint8_t previousId[ZONE_COUNT] = {0, 0, 0, 0};
uint16_t previousSeq[ZONE_COUNT] = {0, 0, 0, 0};
bool previousValid[ZONE_COUNT] = {false, false, false, false};
uint32_t buzzerUntil = 0, lcdUntil = 0, lcdPageAt = 0;
bool buzzerActive = false, lcdActive = false;
char commandLine[SERIAL_LINE_BYTES];
uint8_t commandLength = 0;
bool commandTooLong = false;
uint8_t lcdZone = 0, lcdId = 0;
uint16_t lcdSeq = 0;
int16_t lcdRssi = 0;
int8_t lcdSnrQuarter = 0;
bool showingSignalPage = false;
// Show the idle gateway screen.
void writeReady() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Gateway Ready"));
  lcd.setCursor(0, 1);
  lcd.print(F("Waiting Alert"));
}
// Show the alert identity page for the current packet.
void showAlertPage() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Alert Received!"));
  lcd.setCursor(0, 1);
  lcd.print(F("ID:"));
  if (lcdId < DECIMAL_BASE) {
    lcd.print('0');
  }
  lcd.print(lcdId);
  lcd.print(' ');
  if (lcdZone == 0) {
    lcd.print(F("CAL"));
  } else {
    lcd.print('Z');
    lcd.print(lcdZone);
  }
  lcd.print(F(" #"));
  if (lcdSeq < DECIMAL_HUNDREDS) {
    lcd.print('0');
  }
  if (lcdSeq < DECIMAL_BASE) {
    lcd.print('0');
  }
  lcd.print(lcdSeq);
}
// Show the RSSI and SNR measured for the current packet.
void showSignalPage() {
  char rssiLine[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  char snrLine[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  Protocol::formatRssiLine(rssiLine, sizeof rssiLine, lcdRssi);
  Protocol::formatSnrLine(snrLine, sizeof snrLine, lcdSnrQuarter);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(rssiLine);
  lcd.setCursor(0, 1);
  lcd.print(snrLine);
}
// Alternate alert and signal pages without blocking the receive loop.
void serviceDisplay(uint32_t now) {
  if (lcdActive && (int32_t)(now - lcdUntil) >= 0) {
    writeReady();
#ifdef GATEWAY_DEBUG
    traceQueue(TRACE_LCD, lcdSeq, 0, lcdZone);
#endif
    lcdActive = false;
    lcdPageAt = 0;
    return;
  }
  if (lcdActive && (int32_t)(now - lcdPageAt) >= 0) {
    showingSignalPage = !showingSignalPage;
    if (showingSignalPage) {
      showSignalPage();
    } else {
      showAlertPage();
    }
#ifdef GATEWAY_DEBUG
    traceQueue(TRACE_LCD, lcdSeq, showingSignalPage ? 2 : 1, lcdZone);
#endif
    lcdPageAt += LCD_PAGE_MS;
  }
}
// Initialize the serial port, indicators, LCD, and radio.
void setup() {
  Serial.begin(SERIAL_BAUD);
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_BOOT, 0, 0); // Standard Nano bootloaders can clear MCUSR before sketch setup.
#endif
  Serial.println(F("# Antenna must be attached before power-up"));
  Serial.println(F("GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"));
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  lcd.init();
  lcd.backlight();
  if (!radioBegin()) {
#ifdef GATEWAY_DEBUG
    traceQueue(TRACE_RADIO_FAIL, 0, 0);
    traceFlush('G');
#endif
    Serial.println(F("# LoRa begin failed"));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("LoRa begin"));
    lcd.setCursor(0, 1);
    lcd.print(F("failed"));
    while (true) {
    }
  }
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_RADIO_OK, 0, 0);
#endif
  writeReady();
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_LCD, 0, 0);
  Wire.beginTransmission(LCD_I2C_ADDR);
  if (Wire.endTransmission() != 0) traceQueue(TRACE_NO_LCD, 0, LCD_I2C_ADDR);
  traceQueue(TRACE_BUZZER, 0, 0);
  traceFlush('G');
#endif
}
// Process the gateway's fixed-buffer serial commands.
void serviceCommand() {
  uint8_t budget = SERIAL_BYTES_PER_LOOP;
  while (Serial.available() && budget > 0) {
    --budget;
    char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      if (commandTooLong) {
        Serial.println(F("# line too long"));
      } else {
        commandLine[commandLength] = '\0';
        if (strcmp_P(commandLine, PSTR("STATUS")) == 0) {
          Serial.print(F("# STATUS bad="));
          Serial.print(badPackets);
          for (uint8_t z = 0; z < ZONE_COUNT; z++) {
            Serial.print(F(" z"));
            Serial.print(z);
            Serial.print('=');
            Serial.print(zoneCount[z]);
          }
          Serial.println();
        } else if (strcmp_P(commandLine, PSTR("BUZZ")) == 0) {
          digitalWrite(BUZZER_PIN, HIGH);
          buzzerUntil = millis() + BUZZER_ALERT_MS;
          buzzerActive = true;
        }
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
// Poll the radio and ACK valid alerts before updating the LCD.
void loop() {
  uint32_t now = millis();
  if (buzzerActive && (int32_t)(now - buzzerUntil) >= 0) {
    digitalWrite(BUZZER_PIN, LOW);
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_BUZZER, lcdSeq, 0, lcdZone);
#endif
    buzzerActive = false;
  }
  serviceDisplay(now);
  serviceCommand();
  int packetSize = LoRa.parsePacket();
  if (packetSize == 0) {
#ifdef GATEWAY_DEBUG
    TRACE_CHECK_RADIO();
    traceFlush('G');
#endif
    return;
  }
  uint32_t tRx = micros();
  char incoming[PACKET_BUFFER_BYTES];
  uint8_t length = 0;
  while (LoRa.available()) {
    int c = LoRa.read();
    if (length < PACKET_BUFFER_BYTES - 1) {
      incoming[length++] = (char)c;
    }
  }
  incoming[length] = '\0';
  int16_t rssi = (int16_t)LoRa.packetRssi();
  int8_t snrQuarter = Protocol::snrToQuarter(LoRa.packetSnr());
  uint8_t zone, id;
  uint16_t seq;
  if (!Protocol::parseAlert(incoming, length, zone, id, seq)) {
    badPackets++;
#ifdef GATEWAY_DEBUG
    uint8_t reason = length != PACKET_ALERT_BYTES ? 1 : 2;
    uint16_t rejectedSeq = 0;
    uint8_t rejectedZone = 255;
    if (length == PACKET_ALERT_BYTES && incoming[6] >= '0' && incoming[6] <= '3' &&
        incoming[14] >= '0' && incoming[14] <= '9' && incoming[15] >= '0' &&
        incoming[15] <= '9' && incoming[16] >= '0' && incoming[16] <= '9') {
      rejectedZone = (uint8_t)(incoming[6] - '0');
      rejectedSeq = (uint16_t)(incoming[14] - '0') * 100U +
                    (uint16_t)(incoming[15] - '0') * 10U + (incoming[16] - '0');
      if (rejectedSeq < MIN_TRIAL_NUMBER || rejectedSeq > MAX_TRIALS) reason = 3;
    }
    traceQueue(TRACE_RX, rejectedSeq, (uint8_t)packetSize, rejectedZone);
    traceQueue(reason == 1 ? TRACE_REJECT_LEN : reason == 3 ? TRACE_REJECT_SEQ : TRACE_REJECT_FORMAT,
               rejectedSeq, reason, rejectedZone);
    traceFlush('G');
#endif
    return;
  }
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_RX, seq, (uint8_t)packetSize, zone);
#endif
  char ack[PACKET_ACK_BYTES + TEXT_TERMINATOR_BYTES];
  Protocol::buildAck(ack, sizeof ack, seq);
  LoRa.beginPacket();
  LoRa.print(ack);
  const bool ackResult = radioEndPacketWithDeadline();
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_ACK_TX, seq, ackResult ? 1 : 0, zone);
#endif
  if (!ackResult) {
    Serial.print(F("# ACK TX timeout zone="));
    Serial.print(zone);
    Serial.print(F(" trial="));
    Serial.println(seq);
    if (!radioBegin()) {
      Serial.println(F("# radio reinit failed"));
#ifdef GATEWAY_DEBUG
      traceQueue(TRACE_REINIT, seq, 0, zone);
#endif
    }
  }
  bool duplicate = previousValid[zone] && previousId[zone] == id && previousSeq[zone] == seq;
  previousValid[zone] = true;
  previousId[zone] = id;
  previousSeq[zone] = seq;
  zoneCount[zone]++;
  lcdZone = zone;
  lcdId = id;
  lcdSeq = seq;
  lcdRssi = rssi;
  lcdSnrQuarter = snrQuarter;
  showingSignalPage = false;
  showAlertPage();
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_LCD, seq, 1, zone);
#endif
  uint32_t displayUs = (uint32_t)(micros() - tRx);
  uint32_t displayStarted = millis();
  lcdPageAt = displayStarted + LCD_PAGE_MS;
  lcdUntil = displayStarted + LCD_HOLD_MS;
  lcdActive = true;
  digitalWrite(BUZZER_PIN, HIGH);
#ifdef GATEWAY_DEBUG
  traceQueue(TRACE_BUZZER, seq, 1, zone);
#endif
  buzzerUntil = millis() + (zone == 0 ? BUZZER_CAL_MS : BUZZER_ALERT_MS);
  buzzerActive = true;
  Serial.print(millis());
  Serial.print(',');
  if (zone == 0) {
    Serial.print(F("Zone 0"));
  } else {
    Serial.print(F("Zone "));
    Serial.print(zone);
  }
  Serial.print(',');
  Serial.print(seq);
  Serial.print(',');
  if (id < DECIMAL_BASE) {
    Serial.print('0');
  }
  Serial.print(id);
  Serial.print(',');
  Serial.print(rssi);
  Serial.print(',');
  Serial.print((float)snrQuarter / SNR_QUARTERS_PER_DB, SNR_DECIMAL_PLACES);
  Serial.print(',');
  Serial.print(duplicate ? 1 : 0);
  Serial.print(',');
  Serial.print(displayUs / MILLISECONDS_PER_SECOND);
  Serial.print('.');
  Serial.println((displayUs % MILLISECONDS_PER_SECOND) / DECIMAL_HUNDREDS);
#ifdef GATEWAY_DEBUG
  traceFlush('G');
#endif
}
