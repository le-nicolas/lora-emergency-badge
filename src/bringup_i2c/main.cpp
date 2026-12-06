#include "config.h"
#include <Arduino.h>
#include <Wire.h>
// Scan the I2C address range and report responding devices.
void setup() {
  Serial.begin(SERIAL_BAUD);
  Wire.begin();
  Serial.println(F("# I2C scan"));
  for (uint8_t a = I2C_FIRST_ADDRESS; a < I2C_ADDRESS_LIMIT; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.print(F("# I2C 0x"));
      if (a < HEX_DIGITS_PER_BYTE) {
        Serial.print('0');
      }
      Serial.println(a, HEX);
    }
  }
}
// Keep the scanner idle after its one-time scan.
void loop() {}
