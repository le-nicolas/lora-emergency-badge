#include <Arduino.h>
#include "protocol.h"
void setup() { Serial.begin(115200); if(!protocol::radioBegin()) { Serial.println("LoRa.begin failed"); while(true) delay(1000); } }
void loop() {
  int size=LoRa.parsePacket(); if(size) { char b[96]; size_t n=0; while(LoRa.available()&&n<sizeof(b)-1) b[n++]=char(LoRa.read()); b[n]=0; int r=LoRa.packetRssi(); float s=LoRa.packetSnr(); Serial.printf("%s RSSI %d SNR %.2f\n",b,r,s); unsigned num=0; if(n>5&&!memcmp(b,"PING ",5)) for(size_t i=5;i<n&&b[i]>='0'&&b[i]<='9';i++) num=num*10+(b[i]-'0'); LoRa.idle(); LoRa.beginPacket(); LoRa.print("PONG "); LoRa.print(num); LoRa.endPacket(); LoRa.receive(); }
}
