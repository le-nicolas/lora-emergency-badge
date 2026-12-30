#ifndef HOSTSIM_LORA_H
#define HOSTSIM_LORA_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

static const int PA_OUTPUT_PA_BOOST_PIN = 1;
void hostsimAdvanceMs(uint32_t duration);

class HostLoRa {
 public:
  std::vector<std::string> txPackets;
  std::deque<std::string> rxPackets;
  uint16_t beginCount = 0;
  uint16_t asyncEndCount = 0;
  bool txStuck = false;
  bool beginResult = true;
  void (*txDoneCallback)() = 0;
  bool dio0InterruptAvailable = true;

  void setPins(int, int, int) {}
  void setSPIFrequency(uint32_t) {}
  bool begin(uint32_t) { ++beginCount; return beginResult; }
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
    if (async && !txStuck && dio0InterruptAvailable && txDoneCallback) txDoneCallback();
    return 1;
  }
  void onTxDone(void (*callback)()) { txDoneCallback = callback; }
  uint8_t readRegister(uint8_t address) {
    if (address == 0x12) {
      if (txStuck) {
        hostsimAdvanceMs(1);
        return 0;
      }
      return 0x08;
    }
    return 0;
  }
  void writeRegister(uint8_t, uint8_t) {}
  void idle() {}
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
    beginResult = true;
    txDoneCallback = 0;
    dio0InterruptAvailable = true;
  }

 private:
  std::string currentTx_;
  size_t rxPosition_ = 0;
  bool rxActive_ = false;
};

extern HostLoRa LoRa;

#endif
