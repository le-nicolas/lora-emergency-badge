#include <Arduino.h>
#include "protocol.h"
void setup() { Serial.begin(115200); if(!protocol::radioBegin()) { Serial.println("LoRa.begin failed"); while(true) delay(1000); } }
void loop() {
  int size=LoRa.parsePacket(); if(size) { char b[96]; size_t n=0; while(LoRa.available()&&n<sizeof(b)-1) b[n++]=char(LoRa.read()); b[n]=0; int r=LoRa.packetRssi(); float s=LoRa.packetSnr(); Serial.printf("%s RSSI %d SNR %.2f\n",b,r,s); LoRa.idle(); LoRa.beginPacket(); LoRa.print("PONG "); LoRa.print(n); LoRa.endPacket(); LoRa.receive(); }
}
