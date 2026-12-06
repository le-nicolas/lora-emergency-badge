#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "config.h"
LiquidCrystal_I2C lcd(LCD_I2C_ADDR,LCD_COLUMNS,LCD_ROWS);uint32_t previous=0;bool on=false;
void setup(){pinMode(BUZZER_PIN,OUTPUT);digitalWrite(BUZZER_PIN,LOW);lcd.init();lcd.backlight();lcd.clear();lcd.setCursor(0,0);lcd.print(F("LCD/Buzzer OK"));}
void loop(){uint32_t now=millis();if((uint32_t)(now-previous)>=2000UL){previous=now;on=!on;digitalWrite(BUZZER_PIN,on?HIGH:LOW);}}
