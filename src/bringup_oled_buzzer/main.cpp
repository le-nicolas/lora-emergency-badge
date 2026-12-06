#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "pins.h"
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE);
uint32_t last=0;
void setup() { Wire.begin(I2C_SDA,I2C_SCL); pinMode(GATEWAY_BUZZER,OUTPUT); display.begin(); display.setI2CAddress(OLED_ADDRESS<<1); display.clearBuffer(); display.drawStr(0,20,"OLED / buzzer"); display.sendBuffer(); }
void loop() { uint32_t now=millis(); digitalWrite(GATEWAY_BUZZER,(now-last)<200); if(now-last>=2000) last=now; }
