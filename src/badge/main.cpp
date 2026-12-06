#include <Arduino.h>
#include <EEPROM.h>
#include <LoRa.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "radio.h"
#include "protocol.h"

struct __attribute__((packed)) StoreHeader { uint8_t magic,version,zone,sent[ZONE_COUNT],received[ZONE_COUNT],head,count,checksum; };
static_assert(sizeof(StoreHeader)<=EEPROM_HEADER_BYTES,"EEPROM header exceeds budget");
static_assert(EEPROM_LOG_ADDR+EEPROM_LOG_RECORDS*EEPROM_RECORD_BYTES<=1024,"EEPROM data exceeds Nano EEPROM");
StoreHeader store;uint8_t logCount=0,logHead=0;uint8_t modeTest=0,zone=1;uint32_t clockSetAt=0,clockSetSeconds=0;
enum RunState { IDLE, WAIT_ACK, TEST_GAP, BLOCK_DONE, CAL_GAP, WALK_GAP };RunState state=IDLE;
uint32_t t0=0,ackDeadline=0,scheduledStart=0,stateDeadline=0;uint16_t activeSeq=0,latency=0;int16_t lastRssi=0;int8_t lastSnrQuarter=0;bool received=false,onTime=false;uint8_t blockDone=0,calRemaining=0;uint32_t intervalMs=TEST_INTERVAL_MS;bool calMode=false,walkMode=false;
char commandLine[SERIAL_LINE_BYTES];uint8_t commandLength=0;bool buttonRawLast=false,buttonStable=false,pressActive=false,longHandled=false;uint32_t rawEdgeAt=0,stableSince=0,pressStarted=0,firstEdgeMicros=0,pressToTx=0;bool pressEdgePending=false;
uint32_t ledPulseUntil=0,heartbeatAt=0,ledSolidUntil=0;uint8_t errorBlinks=0,zoneBlinks=0;uint32_t blinkAt=0;bool ledPhase=false;

uint8_t checksum(){uint8_t c=0;const uint8_t *p=(const uint8_t*)&store;for(uint8_t i=0;i<sizeof(StoreHeader)-1;i++)c^=p[i];return c;}
void saveHeader(){store.magic=EEPROM_MAGIC_VALUE;store.version=1;store.checksum=checksum();for(uint8_t i=0;i<sizeof(StoreHeader);i++)EEPROM.update(i,((uint8_t*)&store)[i]);}
void loadStore(){for(uint8_t i=0;i<sizeof(StoreHeader);i++)((uint8_t*)&store)[i]=EEPROM.read(i);if(store.magic!=EEPROM_MAGIC_VALUE||store.version!=1||store.checksum!=checksum()){memset(&store,0,sizeof store);store.magic=EEPROM_MAGIC_VALUE;store.version=1;store.zone=1;saveHeader();}zone=store.zone;if(zone<1||zone>3)zone=1;logHead=store.head%EEPROM_LOG_RECORDS;logCount=store.count>EEPROM_LOG_RECORDS?0:store.count;}
void setLed(bool on){digitalWrite(STATUS_LED_PIN,on?HIGH:LOW);}
uint32_t clockSeconds(){return (clockSetSeconds+(uint32_t)(millis()-clockSetAt)/1000UL)%SOFTWARE_CLOCK_DAY_SECONDS;}
long readVcc(){ADMUX=_BV(REFS0)|BANDGAP_MUX;delay(2);ADCSRA|=_BV(ADSC);while(bit_is_set(ADCSRA,ADSC)){}uint16_t raw=ADC;return raw?1125300L/raw:0;}
uint32_t batteryMv(){long vcc=readVcc();uint16_t adc=analogRead(BATTERY_PIN);return (uint32_t)adc*(uint32_t)vcc/ADC_MAX_COUNT*(BATTERY_R1_OHM+BATTERY_R2_OHM)/BATTERY_R2_OHM;}
int freeRam(){extern int __heap_start,*__brkval;int local;return (int)&local-(__brkval?(int)__brkval:(int)&__heap_start);}
void printBattery(){uint32_t mv=batteryMv();if(mv*BATTERY_R2_OHM/(BATTERY_R1_OHM+BATTERY_R2_OHM)<BATTERY_DIVIDER_MIN_MV){Serial.println(F("# no battery divider detected"));return;}Serial.print(F("# Battery "));Serial.print(mv/1000);Serial.print('.');if(mv%1000<100)Serial.print('0');if(mv%1000<10)Serial.print('0');Serial.print(mv%1000);Serial.println(F(" V"));if(mv<BATTERY_LOW_MV)Serial.println(F("# WARNING battery below 3.50 V"));}
void printHeader(){Serial.println(F("Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"));}
void printData(uint8_t z,uint8_t trial,const char *timeText,bool got,uint16_t lat,int16_t rssi,int8_t snr,bool timely,bool hasPress,uint32_t pressMs){Serial.print(F("Zone "));Serial.print(z);Serial.print(',');Serial.print(trial);Serial.print(',');Serial.print(timeText);Serial.print(',');if(got){char f[8];Protocol::formatLatency(f,lat);Serial.print(f);}else Serial.print('-');Serial.print(',');Serial.print(got?1:0);Serial.print(',');Serial.print(timely?1:0);Serial.print(',');if(got)Serial.print(rssi);else Serial.print('-');Serial.print(',');if(got){char f[8];Protocol::formatSnr(f,snr);Serial.print(f);}else Serial.print('-');Serial.print(',');if(hasPress){Serial.print(pressMs/10);Serial.print('.');Serial.print(pressMs%10);}else Serial.print('-');Serial.println();}
void appendLog(uint8_t z,uint8_t trial,uint32_t tod,bool got,uint16_t lat,bool timely,int16_t rssi,int8_t snr){uint8_t rec[EEPROM_RECORD_BYTES]={0};rec[0]=z;rec[1]=trial;rec[2]=(uint8_t)tod;rec[3]=(uint8_t)(tod>>8);rec[4]=(uint8_t)(tod>>16);rec[5]=got?(uint8_t)lat:0xFF;rec[6]=got?(uint8_t)(lat>>8):0xFF;rec[7]=(got?1:0)|(timely?2:0);rec[8]=(uint8_t)rssi;rec[9]=(uint8_t)((uint16_t)rssi>>8);rec[10]=(uint8_t)snr;rec[11]=0;uint16_t addr=EEPROM_LOG_ADDR+(uint16_t)logHead*EEPROM_RECORD_BYTES;for(uint8_t i=0;i<EEPROM_RECORD_BYTES;i++)EEPROM.update(addr+i,rec[i]);logHead=(logHead+1)%EEPROM_LOG_RECORDS;if(logCount<EEPROM_LOG_RECORDS)logCount++;store.head=logHead;store.count=logCount;saveHeader();}
void printLog(){printHeader();uint8_t first=(uint8_t)((logHead+EEPROM_LOG_RECORDS-logCount)%EEPROM_LOG_RECORDS);for(uint8_t n=0;n<logCount;n++){uint8_t rec[EEPROM_RECORD_BYTES];uint16_t addr=EEPROM_LOG_ADDR+(uint16_t)((first+n)%EEPROM_LOG_RECORDS)*EEPROM_RECORD_BYTES;for(uint8_t i=0;i<EEPROM_RECORD_BYTES;i++)rec[i]=EEPROM.read(addr+i);uint32_t sec=(uint32_t)rec[2]|((uint32_t)rec[3]<<8)|((uint32_t)rec[4]<<16);char tm[9];Protocol::formatTime(tm,sec);bool got=rec[7]&1;uint16_t lat=(uint16_t)rec[5]|((uint16_t)rec[6]<<8);int16_t rssi=(int16_t)((uint16_t)rec[8]|((uint16_t)rec[9]<<8));printData(rec[0],rec[1],tm,got,lat,rssi,(int8_t)rec[10],(rec[7]&2)!=0,false,0);}}
bool parseUint(const char *s,uint16_t &v){if(!s||!*s)return false;uint32_t n=0;while(*s){if(*s<'0'||*s>'9')return false;n=n*10U+(uint8_t)(*s-'0');if(n>65535U)return false;s++;}v=(uint16_t)n;return true;}
void ledZoneCount(uint8_t n){zoneBlinks=n;blinkAt=millis();ledPhase=false;setLed(false);}
void beginTrial(uint8_t trialZone,bool includePress){if(state==WAIT_ACK)return;uint8_t z=trialZone;uint8_t count=store.sent[z];if(count>=MAX_TRIALS){Serial.println(F("# ZONE FULL"));errorBlinks=3;blinkAt=millis();return;}count++;store.sent[z]=count;saveHeader();activeSeq=count;char packet[PACKET_ALERT_BYTES+1];Protocol::buildAlert(packet,sizeof packet,z,DEVICE_ID,activeSeq);char tm[9];Protocol::formatTime(tm,clockSeconds());t0=millis();uint32_t t0Micros=micros();pressToTx=(uint32_t)(t0Micros-firstEdgeMicros)/100UL;LoRa.beginPacket();LoRa.print(packet);LoRa.endPacket();ackDeadline=t0+ACK_TIMEOUT_MS;received=false;onTime=false;state=WAIT_ACK;calMode=(z==0);if(!modeTest&&includePress)pressEdgePending=true;scheduledStart=t0;}
void finishTrial(bool got,uint32_t t1){received=got;if(got){latency=(uint16_t)(t1-t0);onTime=latency<=ON_TIME_LIMIT_MS;store.received[zone]++;if(calMode){}saveHeader();}else{latency=0;onTime=false;lastRssi=0;lastSnrQuarter=0;}
  char tm[9];Protocol::formatTime(tm,(clockSetSeconds+(uint32_t)(t0-clockSetAt)/1000UL)%SOFTWARE_CLOCK_DAY_SECONDS);uint8_t rowZone=calMode?0:zone;uint8_t rowTrial=calMode?activeSeq:store.sent[rowZone];
  if(calMode){Serial.print(F("CAL,"));Serial.print(rowTrial);Serial.print(',');Serial.print(t0);Serial.print(',');Serial.print(t1);Serial.print(',');if(got){char f[8];Protocol::formatLatency(f,latency);Serial.print(f);}else Serial.print('-');Serial.print(',');Serial.print(got?1:0);Serial.print(',');if(got)Serial.print(lastRssi);else Serial.print('-');Serial.print(',');if(got){char f[8];Protocol::formatSnr(f,lastSnrQuarter);Serial.print(f);}else Serial.print('-');Serial.println();}
  else printData(rowZone,rowTrial,tm,got,latency,lastRssi,lastSnrQuarter,onTime,pressEdgePending,pressToTx);
  pressEdgePending=false;if(!calMode)appendLog(rowZone,rowTrial,(clockSetSeconds+(uint32_t)(t0-clockSetAt)/1000UL)%SOFTWARE_CLOCK_DAY_SECONDS,got,latency,onTime,lastRssi,lastSnrQuarter);
}
void serviceRadio(){
  if(state!=WAIT_ACK)return;
  int packetSize=LoRa.parsePacket();
  if(packetSize>0){
    uint32_t t1=millis();char data[PACKET_BUFFER_BYTES];uint8_t n=0;
    while(LoRa.available()){int c=LoRa.read();if(n<PACKET_BUFFER_BYTES-1)data[n++]=(char)c;}
    uint16_t ackSeq;bool valid=Protocol::parseAck(data,n,ackSeq)&&ackSeq==activeSeq;
    if(valid){
      lastRssi=(int16_t)LoRa.packetRssi();lastSnrQuarter=(int8_t)(LoRa.packetSnr()*4.0f);finishTrial(true,t1);state=IDLE;ledPulseUntil=millis()+LED_PULSE_MS;
      if(modeTest&&!calMode){blockDone++;if(blockDone>=TEST_TRIALS){state=BLOCK_DONE;ledSolidUntil=millis()+BLOCK_DONE_MS;setLed(true);}else{state=TEST_GAP;scheduledStart+=TEST_INTERVAL_MS;}}
      else if(calMode&&calRemaining>0){calRemaining--;if(calRemaining==0){calMode=false;state=IDLE;}else{state=CAL_GAP;scheduledStart+=intervalMs;}}
      else if(walkMode){state=WALK_GAP;scheduledStart+=WALK_INTERVAL_MS;}
    }
  }else if((uint32_t)(millis()-ackDeadline)<0x80000000UL){
    finishTrial(false,0);state=IDLE;errorBlinks=3;blinkAt=millis();
    if(modeTest){blockDone++;if(blockDone>=TEST_TRIALS){state=BLOCK_DONE;ledSolidUntil=millis()+BLOCK_DONE_MS;setLed(true);}else{state=TEST_GAP;scheduledStart+=TEST_INTERVAL_MS;}}
    else if(calMode&&calRemaining){calRemaining--;if(calRemaining){state=CAL_GAP;scheduledStart+=intervalMs;}else calMode=false;}
    else if(walkMode){state=WALK_GAP;scheduledStart+=WALK_INTERVAL_MS;}
  }
}
void reportStatus(){Serial.print(F("# STATUS mode="));Serial.print(modeTest?F("TEST"):F("MANUAL"));Serial.print(F(" zone="));Serial.print(zone);for(uint8_t z=1;z<=3;z++){Serial.print(F(" z"));Serial.print(z);Serial.print(F(" sent="));Serial.print(store.sent[z]);Serial.print(F(" recv="));Serial.print(store.received[z]);}Serial.print(F(" battery_mv="));Serial.print(batteryMv());char tm[9];Protocol::formatTime(tm,clockSeconds());Serial.print(F(" time="));Serial.print(tm);Serial.print(F(" free_ram="));Serial.println(freeRam());}
void handleCommand(char *line){char *save=0;char *cmd=strtok_r(line," ",&save);if(!cmd)return;if(strcmp(cmd,"STATUS")==0)reportStatus();else if(strcmp(cmd,"BATT")==0)printBattery();else if(strcmp(cmd,"ZONE")==0){char *a=strtok_r(0," ",&save);uint16_t n;if(parseUint(a,n)&&n>=1&&n<=3){zone=n;store.zone=zone;saveHeader();}else Serial.println(F("# invalid ZONE"));}else if(strcmp(cmd,"SETCOUNT")==0){char *a=strtok_r(0," ",&save),*b=strtok_r(0," ",&save),*c=strtok_r(0," ",&save);uint16_t z,s,r;if(parseUint(a,z)&&parseUint(b,s)&&parseUint(c,r)&&z>=1&&z<=3&&s<=MAX_TRIALS&&r<=MAX_TRIALS){store.sent[z]=s;store.received[z]=r;saveHeader();}else Serial.println(F("# invalid SETCOUNT"));}else if(strcmp(cmd,"SETTIME")==0){char *a=strtok_r(0," ",&save);if(a&&strlen(a)==8&&a[2]==':'&&a[5]==':'){uint16_t h,m,s;if(parseUint((char[]){a[0],a[1],0},h)&&parseUint((char[]){a[3],a[4],0},m)&&parseUint((char[]){a[6],a[7],0},s)&&h<24&&m<60&&s<60){clockSetSeconds=(uint32_t)h*3600UL+(uint32_t)m*60UL+s;clockSetAt=millis();}else Serial.println(F("# invalid SETTIME"));}else Serial.println(F("# invalid SETTIME"));}
  else if(strcmp(cmd,"START")==0){if(!modeTest){modeTest=1;blockDone=0;}if(state==IDLE){blockDone=0;scheduledStart=millis();state=TEST_GAP;}}
  else if(strcmp(cmd,"STOP")==0){if(modeTest||calMode||walkMode){modeTest=0;calMode=false;walkMode=false;calRemaining=0;if(state!=WAIT_ACK)state=IDLE;Serial.println(F("# stopped"));}}
  else if(strcmp(cmd,"DUMP")==0)printLog();else if(strcmp(cmd,"CLEAR")==0){char *a=strtok_r(0," ",&save);if(a&&strcmp(a,"YES")==0){for(uint16_t i=0;i<EEPROM_LOG_RECORDS*EEPROM_RECORD_BYTES;i++)EEPROM.update(EEPROM_LOG_ADDR+i,0xFF);logHead=0;logCount=0;store.head=0;store.count=0;saveHeader();}else Serial.println(F("# use CLEAR YES"));}
  else if(strcmp(cmd,"CAL")==0){char *a=strtok_r(0," ",&save),*b=strtok_r(0," ",&save);uint16_t n=CAL_DEFAULT_TRIALS,s=CAL_DEFAULT_INTERVAL_MS/1000UL;if(a&&!parseUint(a,n))n=0;if(b&&!parseUint(b,s))s=0;if(n>=1&&n<=CAL_MAX_TRIALS&&s>=1&&s<=60&&state==IDLE){calRemaining=(uint8_t)n;intervalMs=(uint32_t)s*1000UL;calMode=true;modeTest=0;scheduledStart=millis();state=CAL_GAP;}else Serial.println(F("# invalid or busy CAL"));}
  else if(strcmp(cmd,"WALK")==0){if(state==IDLE){walkMode=true;modeTest=0;scheduledStart=millis();state=WALK_GAP;}else Serial.println(F("# busy"));}
  else Serial.println(F("# unknown command"));}
void serviceSerial(){while(Serial.available()){char c=(char)Serial.read();if(c=='\r')continue;if(c=='\n'){commandLine[commandLength]='\0';handleCommand(commandLine);commandLength=0;}else if(commandLength<SERIAL_LINE_BYTES-1)commandLine[commandLength++]=c;}}
void serviceButton(){bool raw=digitalRead(BUTTON_PIN)==LOW;uint32_t now=millis();if(raw!=buttonRawLast){buttonRawLast=raw;rawEdgeAt=now;if(raw){firstEdgeMicros=micros();pressEdgePending=true;setLed(true);}}
  if(raw!=buttonStable&&(uint32_t)(now-rawEdgeAt)>=DEBOUNCE_MS){buttonStable=raw;if(buttonStable){pressActive=true;pressStarted=now;longHandled=false;}else if(pressActive){uint32_t duration=now-pressStarted;pressActive=false;if(longHandled){return;}if(duration<LONG_PRESS_MS){if(state==WAIT_ACK)return;if(state==TEST_GAP){modeTest=0;state=IDLE;Serial.println(F("# TEST aborted"));return;}if(walkMode){walkMode=false;state=IDLE;Serial.println(F("# WALK stopped"));return;}if(state==IDLE&&!modeTest)beginTrial(zone,true);else if(state==IDLE&&modeTest){blockDone=0;scheduledStart=now;state=TEST_GAP;}}}}
  if(pressActive&&!longHandled&&(uint32_t)(now-pressStarted)>=LONG_PRESS_MS){longHandled=true;zone=zone>=3?1:zone+1;store.zone=zone;saveHeader();ledZoneCount(zone);}}
void serviceLed(){uint32_t now=millis();if(ledSolidUntil&&(int32_t)(now-ledSolidUntil)<0){setLed(true);return;}if(ledSolidUntil){ledSolidUntil=0;setLed(false);}if(errorBlinks){if((uint32_t)(now-blinkAt)>=100UL){blinkAt=now;ledPhase=!ledPhase;setLed(ledPhase);if(!ledPhase&&--errorBlinks==0)setLed(false);}return;}if(zoneBlinks){if((uint32_t)(now-blinkAt)>=150UL){blinkAt=now;ledPhase=!ledPhase;setLed(ledPhase);if(!ledPhase&&--zoneBlinks==0)setLed(false);}return;}if(ledPulseUntil&&(int32_t)(now-ledPulseUntil)<0){setLed(true);return;}ledPulseUntil=0;if(pressActive&&buttonRawLast){setLed(true);return;}if((uint32_t)(now-heartbeatAt)>=LED_HEARTBEAT_MS){heartbeatAt=now;setLed(true);ledPulseUntil=now+LED_PULSE_MS;}if(ledPulseUntil&&(int32_t)(now-ledPulseUntil)>=0){setLed(false);ledPulseUntil=0;}}
void setup(){pinMode(BUTTON_PIN,INPUT_PULLUP);pinMode(STATUS_LED_PIN,OUTPUT);Serial.begin(SERIAL_BAUD);delay(BOOT_SETTLE_MS);bool held=digitalRead(BUTTON_PIN)==LOW;modeTest=held?1:0;loadStore();Serial.println(F("# Antenna must be attached before power-up"));printHeader();if(!radioBegin()){Serial.println(F("# LoRa begin failed"));while(true){digitalWrite(STATUS_LED_PIN,HIGH);delay(50);digitalWrite(STATUS_LED_PIN,LOW);delay(50);}}
  for(uint8_t i=0;i<(modeTest?2:1);i++){digitalWrite(STATUS_LED_PIN,HIGH);delay(LED_PULSE_MS);digitalWrite(STATUS_LED_PIN,LOW);if(i+1<(modeTest?2:1))delay(LED_PULSE_MS);}}
void loop(){serviceSerial();serviceButton();serviceRadio();uint32_t now=millis();if((state==TEST_GAP||state==CAL_GAP||state==WALK_GAP)&&(uint32_t)(now-scheduledStart)<0x80000000UL){if(state==TEST_GAP){if(!modeTest){state=IDLE;}else beginTrial(zone,false);}else if(state==CAL_GAP){if(calRemaining)beginTrial(0,false);else{calMode=false;state=IDLE;}}else if(state==WALK_GAP){beginTrial(0,false);}}
  if(state==BLOCK_DONE&&(int32_t)(now-ledSolidUntil)>=0){setLed(false);state=IDLE;modeTest=0;Serial.println(F("# TEST block complete"));}serviceLed();}
