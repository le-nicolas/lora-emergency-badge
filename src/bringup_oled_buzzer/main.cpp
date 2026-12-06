#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "pins.h"
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE);
uint32_t last=ZERO;
void setup() { Wire.begin(I2C_SDA,I2C_SCL); pinMode(GATEWAY_BUZZER,OUTPUT); display.setI2CAddress(OLED_ADDRESS<<OLED_ADDRESS_SHIFT); display.begin(); display.clearBuffer(); display.drawStr(DISPLAY_LEFT_X,DISPLAY_BRINGUP_Y,"OLED / buzzer"); display.sendBuffer(); }
void loop() { uint32_t now=millis(); digitalWrite(GATEWAY_BUZZER,(now-last)<BRINGUP_BEEP_MS); if(now-last>=BRINGUP_BEEP_INTERVAL_MS) last=now; }
