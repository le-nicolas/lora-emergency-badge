#include "radio.h"
#include <Arduino.h>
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
// Print received packets and reply with a matching PONG.
void loop() {
  int size = LoRa.parsePacket();
  if (size > 0) {
    uint8_t i = 0;
    while (LoRa.available() && i < sizeof(packet) - 1) {
      packet[i++] = (char)LoRa.read();
    }
    packet[i] = '\0';
    int rssi = LoRa.packetRssi();
    float snr = LoRa.packetSnr();
    Serial.print(F("# RX "));
    Serial.print(packet);
    Serial.print(F(" RSSI="));
    Serial.print(rssi);
    Serial.print(F(" SNR="));
    Serial.println(snr, SNR_DECIMAL_PLACES);
    LoRa.beginPacket();
    LoRa.print(F("PONG "));
    LoRa.print(packet + RADIO_BRINGUP_PONG_PREFIX_BYTES);
    LoRa.endPacket();
  }
}
