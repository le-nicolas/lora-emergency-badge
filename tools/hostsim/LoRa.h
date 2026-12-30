#ifndef HOSTSIM_LORA_H
#define HOSTSIM_LORA_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

static const int PA_OUTPUT_PA_BOOST_PIN = 1;
class HostLoRa {
 public:
  std::vector<std::string> txPackets;
  std::deque<std::string> rxPackets;
  uint16_t beginCount = 0;
  uint16_t asyncEndCount = 0;
  bool txStuck = false;
  bool radioResetsDuringTx = false;
  bool beginResult = true;
  uint8_t opMode = 0x81;
  uint8_t irqFlags = 0;

  void setPins(int, int, int) {}
  void setSPIFrequency(uint32_t) {}
  bool begin(uint32_t) {
    ++beginCount;
    opMode = 0x81;
    irqFlags = 0;
    return beginResult;
  }
  void setTxPower(uint8_t, int) {}
  void setSpreadingFactor(uint8_t) {}
  void setSignalBandwidth(uint32_t) {}
  void setCodingRate4(uint8_t) {}
  void setSyncWord(uint8_t) {}
  void enableCrc() {}
  int beginPacket() {
    currentTx_.clear();
    return 1;
  }
  size_t print(const char *value) {
    if (value) {
      currentTx_ += value;
    }
    return value ? std::string(value).size() : 0;
  }
  int endPacket() { return endPacket(false); }
  int endPacket(bool async) {
    if (async) ++asyncEndCount;
    txPackets.push_back(currentTx_);
    if (async && radioResetsDuringTx) {
      opMode = 0;
      irqFlags = 0;
    } else if (async) {
      opMode = 0x83;
      irqFlags = txStuck ? 0 : 0x08;
    }
    return 1;
  }
  uint8_t readRegister(uint8_t address) {
    if (address == 0x01) return opMode;
    if (address == 0x12) return irqFlags;
    return 0;
  }
  void writeRegister(uint8_t address, uint8_t value) {
    if (address == 0x01) opMode = value;
    if (address == 0x12) irqFlags &= (uint8_t)~value;
  }
  void idle() { opMode = 0x81; }
  int parsePacket() {
    if (rxPackets.empty()) {
      rxActive_ = false;
      return 0;
    }
    rxActive_ = true;
    rxPosition_ = 0;
    return static_cast<int>(rxPackets.front().size());
  }
  int available() const {
    return rxActive_ ? static_cast<int>(rxPackets.front().size() - rxPosition_) : 0;
  }
  int read() {
    if (!rxActive_ || rxPackets.empty()) {
      return -1;
    }
    const int value = static_cast<unsigned char>(rxPackets.front()[rxPosition_++]);
    if (rxPosition_ == rxPackets.front().size()) {
      rxPackets.pop_front();
      rxActive_ = false;
    }
    return value;
  }
  int packetRssi() const { return -97; }
  float packetSnr() const { return 2.25f; }
  void reset() {
    txPackets.clear();
    rxPackets.clear();
    currentTx_.clear();
    rxPosition_ = 0;
    rxActive_ = false;
    beginCount = 0;
    asyncEndCount = 0;
    txStuck = false;
    radioResetsDuringTx = false;
    beginResult = true;
    opMode = 0x81;
    irqFlags = 0;
  }

 private:
  std::string currentTx_;
  size_t rxPosition_ = 0;
  bool rxActive_ = false;
};

extern HostLoRa LoRa;

#endif
