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
uint32_t counts[ZONE_COUNT]={}, badPackets=ZERO, buzzerUntil=ZERO, alertAt=ZERO;
uint8_t prevZone[ZONE_COUNT]={}, prevId[ZONE_COUNT]={}; uint16_t prevSeq[ZONE_COUNT]={}; bool prevValid[ZONE_COUNT]={};
char commandLine[GATEWAY_COMMAND_BUFFER_SIZE]; size_t commandLen=ZERO;

void printCounts() { Serial.printf("counts Z1=%lu Z2=%lu Z3=%lu bad=%lu\n",(unsigned long)counts[FIRST_VISIBLE_ZONE],(unsigned long)counts[SECOND_VISIBLE_ZONE],(unsigned long)counts[THIRD_VISIBLE_ZONE],(unsigned long)badPackets); }
void drawIdle() { display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(DISPLAY_LEFT_X,DISPLAY_TOP_Y,"Gateway Ready"); char b[DISPLAY_TEXT_BUFFER_SIZE]; snprintf(b,sizeof(b),"Z1 %lu  Z2 %lu",(unsigned long)counts[FIRST_VISIBLE_ZONE],(unsigned long)counts[SECOND_VISIBLE_ZONE]); display.drawStr(DISPLAY_LEFT_X,DISPLAY_IDLE_ROW_TWO_Y,b); snprintf(b,sizeof(b),"Z3 %lu",(unsigned long)counts[THIRD_VISIBLE_ZONE]); display.drawStr(DISPLAY_LEFT_X,DISPLAY_IDLE_ROW_THREE_Y,b); display.sendBuffer(); }
void showAlert(const protocol::Alert& a,int r,float s) { display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(DISPLAY_LEFT_X,DISPLAY_TOP_Y,"ALERT"); char b[DISPLAY_TEXT_BUFFER_SIZE]; snprintf(b,sizeof(b),"ID: %02u",a.id); display.drawStr(DISPLAY_LEFT_X,DISPLAY_ROW_TWO_Y,b); if(a.zone==CALIBRATION_ZONE) snprintf(b,sizeof(b),"CAL #%03u",a.seq); else snprintf(b,sizeof(b),"Z%u #%03u",a.zone,a.seq); display.drawStr(DISPLAY_LEFT_X,DISPLAY_ROW_THREE_Y,b); snprintf(b,sizeof(b),"RSSI %d SNR %.2f",r,s); display.drawStr(DISPLAY_LEFT_X,DISPLAY_BOTTOM_Y,b); display.sendBuffer(); }
void logAlert(uint32_t up,const protocol::Alert& a,int r,float s,bool ackSent,bool dup) { File f=LittleFS.open("/gw_log.csv",FILE_APPEND); if(f) { if(f.size()==ZERO) f.println("GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,AckSent,Duplicate"); f.printf("%lu,%u,%u,%02u,%d,%.2f,%u,%u\n",(unsigned long)up,a.zone,a.seq,a.id,r,s,ackSent?LOG_ACK_SENT:LOG_ACK_NOT_SENT,dup?LOG_DUPLICATE:LOG_NOT_DUPLICATE); f.close(); } Serial.printf("%lu,%u,%u,%02u,%d,%.2f,%u,%u\n",(unsigned long)up,a.zone,a.seq,a.id,r,s,ackSent?LOG_ACK_SENT:LOG_ACK_NOT_SENT,dup?LOG_DUPLICATE:LOG_NOT_DUPLICATE); }
void dumpLog() { File f=LittleFS.open("/gw_log.csv",FILE_READ); if(!f) { Serial.println("No log"); return; } while(f.available()) Serial.write(f.read()); f.close(); }
void handleCommand(char* c) { if(!strcmp(c,"STATUS")) printCounts(); else if(!strcmp(c,"DUMP")) dumpLog(); else if(!strcmp(c,"CLEAR YES")) { LittleFS.remove("/gw_log.csv"); Serial.println("CLEARED"); } else if(!strcmp(c,"BUZZ")) { buzzerUntil=millis()+BUZZER_REAL_MS; } }
void serialPoll() { while(Serial.available()) { char c=Serial.read(); if(c=='\r') continue; if(c=='\n') { commandLine[commandLen]=ZERO; handleCommand(commandLine); commandLen=ZERO; } else if(commandLen+ONE<sizeof(commandLine)) commandLine[commandLen++]=c; } }
void setup() {
  Serial.begin(SERIAL_BAUD_RATE); pinMode(GATEWAY_BUZZER,OUTPUT); digitalWrite(GATEWAY_BUZZER,LOW); Wire.begin(I2C_SDA,I2C_SCL); display.setI2CAddress(OLED_ADDRESS<<OLED_ADDRESS_SHIFT); display.begin();
  if(!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
  if(!protocol::radioBegin()) { uint32_t last=millis(); Serial.println("LoRa.begin failed"); while(true) { if((uint32_t)(millis()-last)>=GATEWAY_FAILURE_PRINT_MS){ last=millis(); Serial.println("LoRa.begin failed"); } } }
  display.clearBuffer(); display.setFont(u8g2_font_6x12_tf); display.drawStr(DISPLAY_LEFT_X,DISPLAY_BOOT_Y,"Gateway Ready"); display.sendBuffer();
}
void loop() {
  serialPoll(); uint32_t now=millis(); digitalWrite(GATEWAY_BUZZER,(int32_t)(buzzerUntil-now)>ZERO?HIGH:LOW);
  const int packetSize=LoRa.parsePacket();
  if(packetSize) {
    char data[GATEWAY_RX_BUFFER_SIZE]; size_t n=ZERO; while(LoRa.available()) { int c=LoRa.read(); if(n+ONE<sizeof(data)) data[n++]=char(c); } data[n]=ZERO;
    const int rssi=LoRa.packetRssi(); const float snr=LoRa.packetSnr(); const uint32_t arrival=millis();
    protocol::Alert a{}; if(!protocol::parseAlert(data,n,a)) { ++badPackets; return; }
    char ack[ACK_BUFFER_SIZE]; protocol::buildAck(ack,sizeof(ack),a.seq); LoRa.idle(); LoRa.beginPacket(); LoRa.write((const uint8_t*)ack,ACK_REQUIRED_LENGTH); const bool ackSent=LoRa.endPacket()==ACK_SEND_SUCCESS; LoRa.receive();
    const bool dup=prevValid[a.zone]&&prevZone[a.zone]==a.zone&&prevId[a.zone]==a.id&&prevSeq[a.zone]==a.seq;
    prevValid[a.zone]=true; prevZone[a.zone]=a.zone; prevId[a.zone]=a.id; prevSeq[a.zone]=a.seq; ++counts[a.zone];
    showAlert(a,rssi,snr); buzzerUntil=millis()+(a.zone==CALIBRATION_ZONE?BUZZER_CAL_MS:BUZZER_REAL_MS); alertAt=millis(); logAlert(arrival,a,rssi,snr,ackSent,dup);
    if(!ackSent) Serial.println("ACK send failed");
  }
  if(alertAt && millis()-alertAt>=OLED_ALERT_MS) { alertAt=ZERO; drawIdle(); }
}
