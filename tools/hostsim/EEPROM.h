#ifndef HOSTSIM_EEPROM_H
#define HOSTSIM_EEPROM_H

#include <cstdint>

class HostEEPROM {
 public:
  uint8_t read(uint16_t) const { return 0; }
  void update(uint16_t, uint8_t) {}
};

extern HostEEPROM EEPROM;

#endif
