#include <Arduino.h>
#include "pins.h"
uint32_t last=ZERO; bool led=false;
void setup() { Serial.begin(SERIAL_BAUD_RATE); pinMode(BADGE_BUTTON,INPUT_PULLUP); pinMode(BADGE_LED,OUTPUT); analogReadResolution(ADC_RESOLUTION_BITS); }
void loop() { uint32_t now=millis(); if(now-last>=BRINGUP_IO_INTERVAL_MS) { last=now; led=!led; digitalWrite(BADGE_LED,led); Serial.printf("button=%s battery=%.3f V\n",digitalRead(BADGE_BUTTON)==LOW?"held":"released",analogReadMilliVolts(BADGE_BATTERY)*TYPICAL_DIVIDER_RATIO*BATT_CAL_FACTOR/MILLIVOLTS_PER_VOLT); } }
