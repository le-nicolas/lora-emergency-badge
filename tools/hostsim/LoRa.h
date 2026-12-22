#ifndef HOSTSIM_LORA_H
#define HOSTSIM_LORA_H

#include <cstddef>
#include <cstdint>

static const int PA_OUTPUT_PA_BOOST_PIN = 1;

class HostLoRa {
 public:
  void setPins(int, int, int) {}
  void setSPIFrequency(uint32_t) {}
  bool begin(uint32_t) { return true; }
  void setTxPower(uint8_t, int) {}
  void setSpreadingFactor(uint8_t) {}
  void setSignalBandwidth(uint32_t) {}
  void setCodingRate4(uint8_t) {}
  void setSyncWord(uint8_t) {}
  void enableCrc() {}
  int beginPacket() { return 1; }
  template <typename T>
  size_t print(const T &) { return 0; }
  size_t print(const char *) { return 0; }
  int endPacket() { return 1; }
  int parsePacket() { return 0; }
  int available() { return 0; }
  int read() { return -1; }
  int packetRssi() { return -97; }
  float packetSnr() { return 2.25f; }
};

extern HostLoRa LoRa;

#endif
