#ifndef HOSTSIM_EEPROM_H
#define HOSTSIM_EEPROM_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>

class HostEEPROM {
 public:
  HostEEPROM() { erase(); }
  uint8_t read(uint16_t address) const { return bytes_[address]; }
  void update(uint16_t address, uint8_t value) {
    bytes_[address] = value;
    if (failAfter_ && ++writes_ == failAfter_) {
      failAfter_ = 0;
      throw std::runtime_error("simulated power loss during EEPROM.update");
    }
  }
  void failAfterWrites(uint16_t count) { failAfter_ = count; writes_ = 0; }
  void clearFailure() { failAfter_ = 0; writes_ = 0; }
  void erase() { bytes_.fill(0xFF); }

 private:
  std::array<uint8_t, 1024> bytes_;
  uint16_t failAfter_ = 0;
  uint16_t writes_ = 0;
};

extern HostEEPROM EEPROM;

#endif
