#include <Arduino.h>

// DEMO only: emits gateway-shaped serial rows without a radio or other hardware.
static const unsigned long DEMO_INTERVAL_MS = 5000UL;

void setup() {
  Serial.begin(57600);
  delay(DEMO_INTERVAL_MS);
  Serial.println(F("GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"));

  for (uint8_t trial = 1; trial <= 5; ++trial) {
    if (trial != 1) {
      delay(DEMO_INTERVAL_MS);
    }
    if (trial == 3) {
      continue; // DEMO lost alert: gateway has no received-packet row to print.
    }

    Serial.print(millis());
    Serial.print(F(",Zone 1,"));
    Serial.print(trial);
    Serial.println(F(",01,-90,1.25,0,48.0"));
  }
}

void loop() {}
