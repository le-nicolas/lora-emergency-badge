#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
void setup() {
  Serial.begin(115200); Wire.begin(I2C_SDA,I2C_SCL); Serial.println("I2C scan");
  for (uint8_t a=1;a<127;a++) { Wire.beginTransmission(a); if (Wire.endTransmission()==0) { Serial.print("0x"); Serial.println(a,HEX); } }
}
void loop() {}
