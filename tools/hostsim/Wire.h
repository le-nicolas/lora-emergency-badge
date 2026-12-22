#ifndef HOSTSIM_WIRE_H
#define HOSTSIM_WIRE_H

class HostWire {
 public:
  void begin() {}
  void beginTransmission(uint8_t) {}
  uint8_t endTransmission() { return 0; }
};
extern HostWire Wire;

#endif
