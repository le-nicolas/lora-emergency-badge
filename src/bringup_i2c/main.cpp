#include <Arduino.h>
#include <Wire.h>
#include "config.h"
void setup(){Serial.begin(SERIAL_BAUD);Wire.begin();Serial.println(F("# I2C scan"));for(uint8_t a=I2C_FIRST_ADDRESS;a<I2C_ADDRESS_LIMIT;a++){Wire.beginTransmission(a);if(Wire.endTransmission()==0){Serial.print(F("# I2C 0x"));if(a<16)Serial.print('0');Serial.println(a,HEX);}}}
void loop(){}
