#include "config.h"
#include <Arduino.h>
// Measure supply voltage using the internal bandgap reference.
long readVcc() {
  ADMUX = _BV(REFS0) | BANDGAP_MUX;
  delay(ADC_SETTLE_MS);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) {
  }
  uint16_t raw = ADC;
  return raw ? BANDGAP_MV_TIMES_ADC / raw : 0;
}
// Configure the button, LED, and serial monitor.
void setup() {
  Serial.begin(SERIAL_BAUD);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(STATUS_LED_PIN, OUTPUT);
}
// Report button state and divider voltage once per sample period.
void loop() {
  static uint32_t tick = 0;
  uint32_t now = millis();
  if ((uint32_t)(now - tick) >= BRINGUP_SAMPLE_PERIOD_MS) {
    tick = now;
    digitalWrite(STATUS_LED_PIN, !digitalRead(STATUS_LED_PIN));
    long vcc = readVcc();
    uint16_t adc = analogRead(BATTERY_PIN);
    uint32_t mv =
        (uint32_t)adc * vcc / ADC_MAX_COUNT * (BATTERY_R1_OHM + BATTERY_R2_OHM) / BATTERY_R2_OHM;
    Serial.print(F("# button="));
    Serial.print(digitalRead(BUTTON_PIN) == LOW ? F("pressed") : F("released"));
    Serial.print(F(" battery="));
    Serial.println(mv / (double)MILLISECONDS_PER_SECOND, DECIMAL_PLACES_MILLIVOLTS);
  }
}
