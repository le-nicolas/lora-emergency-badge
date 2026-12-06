#include <Arduino.h>
#include "protocol.h"
void setup() { Serial.begin(SERIAL_BAUD_RATE); if(!protocol::radioBegin()) { Serial.println("LoRa.begin failed"); while(true) delay(GATEWAY_FAILURE_PRINT_MS); } }
void loop() {
  int size=LoRa.parsePacket(); if(size) { char b[NINETY_SIX]; size_t n=ZERO; while(LoRa.available()&&n<sizeof(b)-ONE) b[n++]=char(LoRa.read()); b[n]=ZERO; int r=LoRa.packetRssi(); float s=LoRa.packetSnr(); Serial.printf("%s RSSI %d SNR %.2f\n",b,r,s); unsigned num=ZERO; if(n>PING_PREFIX_LENGTH&&!memcmp(b,"PING ",PING_PREFIX_LENGTH)) for(size_t i=PING_PREFIX_LENGTH;i<n&&b[i]>=DECIMAL_DIGIT_MIN&&b[i]<=DECIMAL_DIGIT_MAX;i++) num=num*DECIMAL_BASE+(b[i]-DECIMAL_DIGIT_MIN); LoRa.idle(); LoRa.beginPacket(); LoRa.print("PONG "); LoRa.print(num); LoRa.endPacket(); LoRa.receive(); }
}
