#include "radio.h"
#include <Arduino.h>
uint32_t tick = 0;
uint8_t n = 0;
uint32_t listenAt = 0;
bool listening = false;
char packet[PACKET_BUFFER_BYTES];
// Start the serial port and shared radio configuration.
void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial.println(F("# Antenna must be attached before power-up"));
  if (!radioBegin()) {
    Serial.println(F("# LoRa begin failed"));
    while (true) {
    }
  }
}
// Send PING packets and briefly listen for a reply.
void loop() {
  uint32_t now = millis();
  if (!listening && (uint32_t)(now - tick) >= RADIO_BRINGUP_TX_PERIOD_MS) {
    tick = now;
    LoRa.beginPacket();
    LoRa.print(F("PING "));
    LoRa.print(n++);
    LoRa.endPacket();
    listening = true;
    listenAt = now;
  }
  if (listening) {
    int size = LoRa.parsePacket();
    if (size > 0) {
      uint8_t i = 0;
      while (LoRa.available() && i < sizeof(packet) - 1) {
        packet[i++] = (char)LoRa.read();
      }
      packet[i] = '\0';
      Serial.print(F("# RX "));
      Serial.print(packet);
      Serial.print(F(" RSSI="));
      Serial.print(LoRa.packetRssi());
      Serial.print(F(" SNR="));
      Serial.println(LoRa.packetSnr());
      listening = false;
    } else if ((uint32_t)(now - listenAt) >= RADIO_BRINGUP_LISTEN_MS) {
      listening = false;
    }
  }
}
