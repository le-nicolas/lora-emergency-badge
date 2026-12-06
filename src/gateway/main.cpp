#include "config.h"
#include "protocol.h"
#include "radio.h"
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
char commandLine[SERIAL_LINE_BYTES];
uint8_t commandLength = 0;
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
  if (lcdId < 10) {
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
  if (lcdSeq < 100) {
    lcd.print('0');
  }
  if (lcdSeq < 10) {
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
  if (lcdUntil && (int32_t)(now - lcdUntil) >= 0) {
    writeReady();
    lcdUntil = 0;
    lcdPageAt = 0;
    return;
  }
  if (lcdUntil && (int32_t)(now - lcdPageAt) >= 0) {
    showingSignalPage = !showingSignalPage;
    if (showingSignalPage) {
      showSignalPage();
    } else {
      showAlertPage();
    }
    lcdPageAt += LCD_PAGE_MS;
  }
}
// Initialize the serial port, indicators, LCD, and radio.
void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial.println(F("# Antenna must be attached before power-up"));
  Serial.println(F("GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"));
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  lcd.init();
  lcd.backlight();
  if (!radioBegin()) {
    Serial.println(F("# LoRa begin failed"));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("LoRa begin"));
    lcd.setCursor(0, 1);
    lcd.print(F("failed"));
    while (true) {
    }
  }
  writeReady();
}
// Process the gateway's fixed-buffer serial commands.
void serviceCommand() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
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
      }
      commandLength = 0;
    } else if (commandLength < SERIAL_LINE_BYTES - 1) {
      commandLine[commandLength++] = c;
    }
  }
}
// Poll the radio and ACK valid alerts before updating the LCD.
void loop() {
  uint32_t now = millis();
  if (buzzerUntil && (int32_t)(now - buzzerUntil) >= 0) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzerUntil = 0;
  }
  serviceDisplay(now);
  serviceCommand();
  int packetSize = LoRa.parsePacket();
  if (packetSize == 0) {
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
    return;
  }
  char ack[PACKET_ACK_BYTES + TEXT_TERMINATOR_BYTES];
  Protocol::buildAck(ack, sizeof ack, seq);
  LoRa.beginPacket();
  LoRa.print(ack);
  LoRa.endPacket();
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
  uint32_t displayUs = (uint32_t)(micros() - tRx);
  uint32_t displayStarted = millis();
  lcdPageAt = displayStarted + LCD_PAGE_MS;
  lcdUntil = displayStarted + LCD_HOLD_MS;
  digitalWrite(BUZZER_PIN, HIGH);
  buzzerUntil = millis() + (zone == 0 ? BUZZER_CAL_MS : BUZZER_ALERT_MS);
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
  if (id < 10) {
    Serial.print('0');
  }
  Serial.print(id);
  Serial.print(',');
  Serial.print(rssi);
  Serial.print(',');
  Serial.print((float)snrQuarter / 4.0f, 2);
  Serial.print(',');
  Serial.print(duplicate ? 1 : 0);
  Serial.print(',');
  Serial.print(displayUs / 1000UL);
  Serial.print('.');
  Serial.println((displayUs % 1000UL) / 100UL);
}
