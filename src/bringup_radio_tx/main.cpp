#include <Arduino.h>
#include "protocol.h"
#include "pins.h"
uint32_t lastSend=ZERO; unsigned n=ZERO;
void setup() { Serial.begin(SERIAL_BAUD_RATE); if(!protocol::radioBegin()) { Serial.println("LoRa.begin failed"); while(true) delay(GATEWAY_FAILURE_PRINT_MS); } }
void loop() {
  if(millis()-lastSend>=BRINGUP_RADIO_INTERVAL_MS) { lastSend=millis(); LoRa.idle(); LoRa.beginPacket(); LoRa.print("PING "); LoRa.print(n++); LoRa.endPacket(); LoRa.receive(); }
  int size=LoRa.parsePacket(); if(size) { while(LoRa.available()) Serial.write(LoRa.read()); Serial.print(" RSSI "); Serial.print(LoRa.packetRssi()); Serial.print(" SNR "); Serial.println(LoRa.packetSnr()); }
}
