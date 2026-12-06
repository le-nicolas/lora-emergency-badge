#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
void setup() {
  Serial.begin(SERIAL_BAUD_RATE); Wire.begin(I2C_SDA,I2C_SCL); Serial.println("I2C scan");
  for (uint8_t a=I2C_SCAN_FIRST_ADDRESS;a<I2C_SCAN_END_ADDRESS;a++) { Wire.beginTransmission(a); if (Wire.endTransmission()==ZERO) { Serial.print("0x"); Serial.println(a,HEX); } }
}
void loop() {}
