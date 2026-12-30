#include "HostSim.h"

#include <array>

volatile uint8_t ADMUX = 0;
volatile uint8_t ADCSRA = 0;
volatile uint16_t ADC = 0;
HostSerial Serial;
HostEEPROM EEPROM;
HostLoRa LoRa;

namespace {

uint32_t clockMicros = 0;
std::array<uint8_t, 256> pins;

}

namespace hostsim {

void reset() {
  clockMicros = 0;
  pins.fill(HIGH);
  Serial.output.clear();
  Serial.input.clear();
  Serial.inputPosition = 0;
  EEPROM.erase();
  LoRa.reset();
  ADMUX = 0;
  ADCSRA = 0;
  ADC = 0;
}

void setTimeMs(uint32_t value) { clockMicros = value * 1000UL; }

void advanceMs(uint32_t value) { clockMicros += value * 1000UL; }

void setButtonPressed(bool pressed) { pins[2] = pressed ? LOW : HIGH; }

uint8_t pinValue(uint8_t pin) { return pins[pin]; }

void queueSerial(const std::string &text) {
  if (Serial.inputPosition == Serial.input.size()) {
    Serial.input.clear();
    Serial.inputPosition = 0;
  }
  Serial.input += text;
}

void injectRadio(const std::string &packet) { LoRa.rxPackets.push_back(packet); }

}

uint32_t millis() { return clockMicros / 1000UL; }
uint32_t micros() { return clockMicros; }
void hostsimAdvanceMs(uint32_t duration) { clockMicros += duration * 1000UL; }
void delay(uint32_t duration) { clockMicros += duration * 1000UL; }
void yield() { clockMicros += 1000UL; }
int digitalRead(uint8_t pin) { return pins[pin]; }
void digitalWrite(uint8_t pin, uint8_t value) { pins[pin] = value; }
void pinMode(uint8_t, uint8_t) {}
int analogRead(uint8_t) { return 512; }
