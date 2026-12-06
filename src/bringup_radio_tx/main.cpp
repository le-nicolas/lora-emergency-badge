#include <Arduino.h>
#include "protocol.h"
#include "pins.h"
uint32_t lastSend=0; unsigned n=0;
void setup() { Serial.begin(115200); if(!protocol::radioBegin()) { Serial.println("LoRa.begin failed"); while(true) delay(1000); } }
void loop() {
  if(millis()-lastSend>=2000) { lastSend=millis(); LoRa.idle(); LoRa.beginPacket(); LoRa.print("PING "); LoRa.print(n++); LoRa.endPacket(); LoRa.receive(); }
  int size=LoRa.parsePacket(); if(size) { while(LoRa.available()) Serial.write(LoRa.read()); Serial.print(" RSSI "); Serial.print(LoRa.packetRssi()); Serial.print(" SNR "); Serial.println(LoRa.packetSnr()); }
}
