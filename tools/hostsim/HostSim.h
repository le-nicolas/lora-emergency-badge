#ifndef HOSTSIM_CONTROLS_H
#define HOSTSIM_CONTROLS_H

#include <cstdint>
#include <string>

#include "Arduino.h"
#include "EEPROM.h"
#include "LoRa.h"

namespace hostsim {

void reset();
void setTimeMs(uint32_t value);
void advanceMs(uint32_t value);
void setButtonPressed(bool pressed);
uint8_t pinValue(uint8_t pin);
void queueSerial(const std::string &text);
void injectRadio(const std::string &packet);

}

#endif
