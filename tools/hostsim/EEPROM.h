#ifndef HOSTSIM_EEPROM_H
#define HOSTSIM_EEPROM_H

#include <algorithm>
#include <array>
#include <cstdint>

class HostEEPROM {
 public:
  HostEEPROM() { erase(); }
  uint8_t read(uint16_t address) const { return bytes_[address]; }
  void update(uint16_t address, uint8_t value) { bytes_[address] = value; }
  void erase() { bytes_.fill(0xFF); }

 private:
  std::array<uint8_t, 1024> bytes_;
};

extern HostEEPROM EEPROM;

#endif
