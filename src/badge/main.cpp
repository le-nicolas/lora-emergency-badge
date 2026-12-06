#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <RTClib.h>
#include "protocol.h"
#include "pins.h"

RTC_DS3231 rtc; Preferences prefs; bool rtcOk=false,rtcLost=false,testMode=false;
uint8_t zone=1; uint16_t trials[4]={}; uint32_t sent[4]={},received[4]={};
uint32_t heartbeatAt=0, ledUntil=0, solidUntil=0; bool ledState=false;
bool stableButton=false,rawButton=false,longHandled=false; uint32_t rawChanged=0,pressedAt=0;
char line[128]; size_t lineLen=0; bool blockActive=false,walkActive=false;
uint8_t blinkPending=0; bool blinkPhase=false; uint32_t blinkAt=0; uint16_t testRemaining=0; uint32_t testDue=0;

void clockText(char* b) { DateTime t=rtcOk?rtc.now():DateTime(2000,1,1)+TimeSpan((millis()/1000)); snprintf(b,9,"%02d:%02d:%02d",t.hour(),t.minute(),t.second()); }
void ledPulse(uint32_t ms) { ledUntil=millis()+ms; }
void blinkCount(uint8_t n) { for(uint8_t i=0;i<n;i++){ digitalWrite(BADGE_LED,HIGH); delay(LED_PATTERN_ON_MS); digitalWrite(BADGE_LED,LOW); delay(LED_PATTERN_OFF_MS); } }
void heartbeat() { uint32_t now=millis(); if((int32_t)(solidUntil-now)>0) { digitalWrite(BADGE_LED,HIGH); return; } const uint32_t patternInterval=blinkPhase?LED_PATTERN_OFF_MS:LED_PATTERN_ON_MS; if(blinkPending && (uint32_t)(now-blinkAt)>=patternInterval){ blinkAt=now; blinkPhase=!blinkPhase; digitalWrite(BADGE_LED,blinkPhase); if(!blinkPhase) --blinkPending; } else if(!blinkPending) { if((uint32_t)(now-heartbeatAt)>=HEARTBEAT_MS){ heartbeatAt=now; ledPulse(HEARTBEAT_ON_MS); } digitalWrite(BADGE_LED,(int32_t)(ledUntil-now)>0?HIGH:LOW); } }
void queueBlink(uint8_t n) { blinkPending=n; blinkPhase=false; blinkAt=millis()-LED_PATTERN_ON_MS; }
void loadPrefs() { prefs.begin("badge",false); zone=prefs.getUChar("zone",1); if(zone<1||zone>3) zone=1; for(int i=0;i<4;i++){ char k[8]; snprintf(k,sizeof(k),"t%d",i); trials[i]=prefs.getUShort(k,0); } }
void saveTrial(uint8_t z,uint16_t n) { trials[z]=n; char k[8]; snprintf(k,sizeof(k),"t%d",z); prefs.putUShort(k,n); }
void saveZone() { prefs.putUChar("zone",zone); }
float batteryVolts() { uint32_t sum=0; for(int i=0;i<BATTERY_SAMPLE_COUNT;i++) sum+=analogReadMilliVolts(BADGE_BATTERY); return (sum/(float)BATTERY_SAMPLE_COUNT)*2.0f*BATT_CAL_FACTOR/1000.0f; }
void printStatus() { char t[9]; clockText(t); Serial.printf("mode=%s zone=%u trials=%u/%u/%u sent=%lu/%lu/%lu received=%lu/%lu/%lu battery=%.3fV time=%s rtcLost=%u free=%lu\n",testMode?"TEST":"MANUAL",zone,trials[1],trials[2],trials[3],(unsigned long)sent[1],(unsigned long)sent[2],(unsigned long)sent[3],(unsigned long)received[1],(unsigned long)received[2],(unsigned long)received[3],batteryVolts(),t,rtcLost?1:0,(unsigned long)LittleFS.totalBytes()-LittleFS.usedBytes()); if(rtcLost) Serial.println("WARNING: RTC lost power"); }
void appendRow(const char* path,const char* header,const char* row) { File f=LittleFS.open(path,FILE_APPEND); if(f){ if(f.size()==0) f.println(header); f.println(row); f.close(); } Serial.println(row); }
bool sendTrial(uint8_t z,uint16_t seq,bool saveLog=true,uint32_t* startOut=nullptr,uint32_t* endOut=nullptr,int* rssiOut=nullptr,float* snrOut=nullptr) {
  char packet[18]; if(!protocol::buildAlert(packet,sizeof(packet),z,DEVICE_ID,seq)) return false;
  char sentTime[9]; clockText(sentTime); LoRa.idle(); const uint32_t t0=millis();
  LoRa.beginPacket(); if(startOut)*startOut=t0; LoRa.write((const uint8_t*)packet,17); LoRa.endPacket(); LoRa.receive();
  protocol::Ack ack{}; bool got=false; uint32_t t1=0; int rssi=0; float snr=0;
  while((uint32_t)(millis()-t0)<ACK_TIMEOUT_MS) { if(LoRa.parsePacket()) { char data[16]; size_t n=0; while(LoRa.available()){ int c=LoRa.read(); if(n+1<sizeof(data)) data[n++]=char(c); } data[n]=0; if(protocol::parseAck(data,n,ack)&&ack.seq==seq){ t1=millis(); rssi=LoRa.packetRssi(); snr=LoRa.packetSnr(); got=true; break; } } }
  if(endOut)*endOut=got?t1:millis(); if(rssiOut)*rssiOut=rssi; if(snrOut)*snrOut=snr; const uint32_t elapsed=got?t1-t0:0; const bool onTime=got&&elapsed<=ON_TIME_LIMIT_MS;
  if(saveLog) { char row[128]; if(got) snprintf(row,sizeof(row),"Zone %u,%u,%s,%.3f,1,%u,%d,%.2f",z,seq,sentTime,elapsed/1000.0,onTime?1:0,rssi,snr); else snprintf(row,sizeof(row),"Zone %u,%u,%s,-,0,0,-,-",z,seq,sentTime); appendRow("/badge_log.csv","Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB",row); sent[z]++; if(got) received[z]++; }
  if(got) ledPulse(ACK_LED_MS); else queueBlink(3);
  return got;
}
void blockTrials(uint16_t n,uint32_t intervalMs) { blockActive=true; uint32_t start=millis(); for(uint16_t i=0;i<n;i++){ if(i && (uint32_t)(millis()-start)<(uint32_t)i*intervalMs) { while((uint32_t)(millis()-start)<(uint32_t)i*intervalMs) heartbeat(); }
    uint16_t next=trials[0]+1; if(next>250){ Serial.println("ZONE FULL"); break; } saveTrial(0,next); sendTrial(0,next); }
  blockActive=false; ledUntil=millis()+3000; digitalWrite(BADGE_LED,HIGH); uint32_t until=millis()+3000; while((int32_t)(until-millis())>0) {} digitalWrite(BADGE_LED,LOW); }
void runTestBlock() { testRemaining=TEST_BLOCK_TRIALS; testDue=millis(); blockActive=true; }
void serviceTestBlock() { if(!blockActive || (int32_t)(millis()-testDue)<0) return; uint16_t next=trials[zone]+1; if(next>MAX_TRIALS){ Serial.println("ZONE FULL"); queueBlink(4); blockActive=false; return; } saveTrial(zone,next); sendTrial(zone,next); if(--testRemaining==0){ blockActive=false; solidUntil=millis()+BLOCK_DONE_LED_MS; } else testDue+=TEST_INTERVAL_MS; }
void runCalibration(uint16_t n,uint32_t seconds) { blockActive=true; for(uint16_t i=0;i<n;i++){ uint16_t next=trials[0]+1; if(next>250){ Serial.println("ZONE FULL"); break; } saveTrial(0,next); uint32_t a,b; int rssi; float snr; bool got=sendTrial(0,next,false,&a,&b,&rssi,&snr); char row[128]; if(got) snprintf(row,sizeof(row),"%u,%lu,%lu,%.3f,1,%d,%.2f",next,(unsigned long)a,(unsigned long)b,(b-a)/1000.0,rssi,snr); else snprintf(row,sizeof(row),"%u,%lu,%lu,-,0,-,-",next,(unsigned long)a,(unsigned long)b); appendRow("/cal_log.csv","Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB",row); if(i+1<n){ uint32_t mark=millis(); while((uint32_t)(millis()-mark)<seconds*1000UL) heartbeat(); } } blockActive=false; }
void walk() { walkActive=true; uint16_t seq=1; uint32_t mark=0; char stopLine[8]; size_t stopLen=0; while(walkActive){ if((uint32_t)(millis()-mark)>=WALK_INTERVAL_MS){ mark=millis(); int rssi=0; float snr=0; bool ok=sendTrial(0,seq,false,nullptr,nullptr,&rssi,&snr); if(ok) Serial.printf("uptime=%lu RSSI=%d SNR=%.2f ok\n",(unsigned long)millis(),rssi,snr); else Serial.printf("uptime=%lu RSSI=- SNR=- fail\n",(unsigned long)millis()); seq=seq==MAX_TRIALS?1:seq+1; } heartbeat(); if(digitalRead(BADGE_BUTTON)==LOW) break; while(Serial.available()){ char c=Serial.read(); if(c=='\r') continue; if(c=='\n'){ stopLine[stopLen]=0; if(!strcmp(stopLine,"STOP")) walkActive=false; stopLen=0; } else if(stopLen+1<sizeof(stopLine)) stopLine[stopLen++]=c; } } walkActive=false; }
void handleCommand(char* s) { unsigned a,b,c,d,e,f,g; if(!strcmp(s,"STATUS")) printStatus(); else if(!strcmp(s,"BATT")){ float v=batteryVolts(); Serial.printf("Battery %.3f V%s\n",v,v<3.50f?" LOW":""); } else if(sscanf(s,"ZONE %u",&a)==1&&a>=1&&a<=3){ zone=a; saveZone(); Serial.println("OK"); } else if(sscanf(s,"TRIAL %u %u",&a,&b)==2&&a<=3&&b<=250){ saveTrial(a,b); Serial.println("OK"); } else if(sscanf(s,"SETTIME %u-%u-%u %u:%u:%u",&a,&b,&c,&d,&e,&f)==6&&rtcOk){ rtc.adjust(DateTime(a,b,c,d,e,f)); Serial.println("OK"); } else if(!strcmp(s,"DUMP")){ File f=LittleFS.open("/badge_log.csv",FILE_READ); if(f){while(f.available())Serial.write(f.read());f.close();} } else if(!strcmp(s,"CLEAR YES")){ LittleFS.remove("/badge_log.csv"); Serial.println("CLEARED"); } else if(sscanf(s,"CAL %u %u",&a,&b)==2){ runCalibration(a,b); } else if(sscanf(s,"CAL %u",&a)==1){ runCalibration(a,CAL_DEFAULT_INTERVAL_S); } else if(!strcmp(s,"CAL")){ runCalibration(CAL_DEFAULT_TRIALS,CAL_DEFAULT_INTERVAL_S); } else if(!strcmp(s,"WALK")){ walk(); } else Serial.println("Unknown command"); (void)g; }
void serialPoll() { while(Serial.available()){ char c=Serial.read(); if(c=='\r')continue; if(c=='\n'){ line[lineLen]=0; handleCommand(line); lineLen=0; } else if(lineLen+1<sizeof(line)) line[lineLen++]=c; } }
void buttonPoll() { bool raw=digitalRead(BADGE_BUTTON)==LOW; uint32_t now=millis(); if(raw!=rawButton){ rawButton=raw; rawChanged=now; } if((uint32_t)(now-rawChanged)>=DEBOUNCE_MS&&stableButton!=rawButton){ stableButton=rawButton; if(stableButton){ pressedAt=now; longHandled=false; } else if(!longHandled){ if(testMode){ if(blockActive) { blockActive=false; solidUntil=now+BLOCK_DONE_LED_MS; } else runTestBlock(); } else { uint16_t next=trials[zone]+1; if(next>MAX_TRIALS){ Serial.println("ZONE FULL"); queueBlink(4); } else { saveTrial(zone,next); sendTrial(zone,next); } } } }
  if(stableButton&&!longHandled&&(uint32_t)(now-pressedAt)>=LONG_PRESS_MS){ longHandled=true; zone=zone==3?1:zone+1; saveZone(); queueBlink(zone); } }
void setup() {
  setCpuFrequencyMhz(80); WiFi.mode(WIFI_OFF); btStop(); Serial.begin(115200); pinMode(BADGE_BUTTON,INPUT_PULLUP); pinMode(BADGE_LED,OUTPUT); analogReadResolution(12); Wire.begin(I2C_SDA,I2C_SCL); delay(STARTUP_SETTLE_MS); testMode=digitalRead(BADGE_BUTTON)==LOW; blinkCount(testMode?2:1);
  rtcOk=rtc.begin(); if(!rtcOk) Serial.println("WARNING: RTC missing; software clock active"); else if(rtc.lostPower()){ rtcLost=true; Serial.println("WARNING: RTC lost power"); }
  if(!LittleFS.begin(false)){ Serial.println("WARNING: LittleFS mount failed; formatting"); LittleFS.begin(true); }
  loadPrefs(); if(!protocol::radioBegin()){ Serial.println("LoRa.begin failed"); uint32_t flip=0; while(true){ if((uint32_t)(millis()-flip)>=100){ flip=millis(); digitalWrite(BADGE_LED,!digitalRead(BADGE_LED)); } } }
}
void loop() { serialPoll(); buttonPoll(); serviceTestBlock(); heartbeat(); }
