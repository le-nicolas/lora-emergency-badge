#include <Arduino.h>
#include "pins.h"
uint32_t last=0; bool led=false;
void setup() { Serial.begin(115200); pinMode(BADGE_BUTTON,INPUT_PULLUP); pinMode(BADGE_LED,OUTPUT); analogReadResolution(12); }
void loop() { uint32_t now=millis(); if(now-last>=1000) { last=now; led=!led; digitalWrite(BADGE_LED,led); Serial.printf("button=%s battery=%.3f V\n",digitalRead(BADGE_BUTTON)==LOW?"held":"released",analogReadMilliVolts(BADGE_BATTERY)*2.0f*BATT_CAL_FACTOR/1000.0f); } }
