#ifndef HOSTSIM_SPI_H
#define HOSTSIM_SPI_H

#include <cstdint>

static const uint8_t MSBFIRST = 1;
static const uint8_t SPI_MODE0 = 0;

class SPISettings {
 public:
  SPISettings(uint32_t, uint8_t, uint8_t) {}
};

uint8_t hostsimSpiTransfer(uint8_t value);

class SPIClass {
 public:
  void beginTransaction(const SPISettings &) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t value) { return hostsimSpiTransfer(value); }
};

extern SPIClass SPI;

#endif
