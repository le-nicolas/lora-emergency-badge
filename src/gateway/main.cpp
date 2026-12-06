#include <Arduino.h>
#include <Wire.h>
#include <LittleFS.h>
#include <U8g2lib.h>
#include "protocol.h"
#include "pins.h"

#ifdef OLED_CONTROLLER_SH1106
U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE);
#endif
uint32_t counts[4]={}, badPackets=0, buzzerUntil=0, alertAt=0;
uint8_t prevZone[4]={}, prevId[4]={}; uint16_t prevSeq[4]={}; bool prevValid[4]={};
char commandLine[64]; size_t commandLen=0;

void printCounts() { Serial.printf("counts Z1=%lu Z2=%lu Z3=%lu bad=%lu\n",(unsigned long)counts[1],(unsigned long)counts[2],(unsigned long)counts[3],(unsigned long)badPackets); }
void drawIdle() { display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(0,12,"Gateway Ready"); char b[32]; snprintf(b,sizeof(b),"Z1 %lu  Z2 %lu",(unsigned long)counts[1],(unsigned long)counts[2]); display.drawStr(0,32,b); snprintf(b,sizeof(b),"Z3 %lu",(unsigned long)counts[3]); display.drawStr(0,52,b); display.sendBuffer(); }
void showAlert(const protocol::Alert& a,int r,float s) { display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(0,12,"ALERT"); char b[32]; snprintf(b,sizeof(b),"ID: %02u",a.id); display.drawStr(0,28,b); if(a.zone==0) snprintf(b,sizeof(b),"CAL #%03u",a.seq); else snprintf(b,sizeof(b),"Z%u #%03u",a.zone,a.seq); display.drawStr(0,44,b); snprintf(b,sizeof(b),"RSSI %d SNR %.2f",r,s); display.drawStr(0,60,b); display.sendBuffer(); }
void logAlert(uint32_t up,const protocol::Alert& a,int r,float s,bool ackSent,bool dup) { File f=LittleFS.open("/gw_log.csv",FILE_APPEND); if(f) { if(f.size()==0) f.println("GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,AckSent,Duplicate"); f.printf("%lu,%u,%u,%02u,%d,%.2f,%u,%u\n",(unsigned long)up,a.zone,a.seq,a.id,r,s,ackSent?1:0,dup?1:0); f.close(); } Serial.printf("%lu,%u,%u,%02u,%d,%.2f,%u,%u\n",(unsigned long)up,a.zone,a.seq,a.id,r,s,ackSent?1:0,dup?1:0); }
void dumpLog() { File f=LittleFS.open("/gw_log.csv",FILE_READ); if(!f) { Serial.println("No log"); return; } while(f.available()) Serial.write(f.read()); f.close(); }
void handleCommand(char* c) { if(!strcmp(c,"STATUS")) printCounts(); else if(!strcmp(c,"DUMP")) dumpLog(); else if(!strcmp(c,"CLEAR YES")) { LittleFS.remove("/gw_log.csv"); Serial.println("CLEARED"); } else if(!strcmp(c,"BUZZ")) { buzzerUntil=millis()+BUZZER_REAL_MS; } }
void serialPoll() { while(Serial.available()) { char c=Serial.read(); if(c=='\r') continue; if(c=='\n') { commandLine[commandLen]=0; handleCommand(commandLine); commandLen=0; } else if(commandLen+1<sizeof(commandLine)) commandLine[commandLen++]=c; } }
void setup() {
  Serial.begin(115200); pinMode(GATEWAY_BUZZER,OUTPUT); digitalWrite(GATEWAY_BUZZER,LOW); Wire.begin(I2C_SDA,I2C_SCL); display.setI2CAddress(OLED_ADDRESS<<1); display.begin();
  if(!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
  if(!protocol::radioBegin()) { uint32_t last=millis(); Serial.println("LoRa.begin failed"); while(true) { if((uint32_t)(millis()-last)>=1000){ last=millis(); Serial.println("LoRa.begin failed"); } } }
  display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(0,24,"Gateway Ready"); display.sendBuffer();
}
void loop() {
  serialPoll(); uint32_t now=millis(); digitalWrite(GATEWAY_BUZZER,(int32_t)(buzzerUntil-now)>0?HIGH:LOW);
  const int packetSize=LoRa.parsePacket();
  if(packetSize) {
    char data[32]; size_t n=0; while(LoRa.available()) { int c=LoRa.read(); if(n+1<sizeof(data)) data[n++]=char(c); } data[n]=0;
    const int rssi=LoRa.packetRssi(); const float snr=LoRa.packetSnr(); const uint32_t arrival=millis();
    protocol::Alert a{}; if(!protocol::parseAlert(data,n,a)) { ++badPackets; return; }
    char ack[9]; protocol::buildAck(ack,sizeof(ack),a.seq); LoRa.idle(); LoRa.beginPacket(); LoRa.write((const uint8_t*)ack,8); const bool ackSent=LoRa.endPacket()==1; LoRa.receive();
    const bool dup=prevValid[a.zone]&&prevZone[a.zone]==a.zone&&prevId[a.zone]==a.id&&prevSeq[a.zone]==a.seq;
    prevValid[a.zone]=true; prevZone[a.zone]=a.zone; prevId[a.zone]=a.id; prevSeq[a.zone]=a.seq; ++counts[a.zone];
    showAlert(a,rssi,snr); buzzerUntil=millis()+(a.zone==0?BUZZER_CAL_MS:BUZZER_REAL_MS); alertAt=millis(); logAlert(arrival,a,rssi,snr,ackSent,dup);
    if(!ackSent) Serial.println("ACK send failed");
  }
  if(alertAt && millis()-alertAt>=OLED_ALERT_MS) { alertAt=0; drawIdle(); }
}
