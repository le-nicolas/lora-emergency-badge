#include <cstdio>
#include <cstring>

#include "../tools/hostsim/HostSim.h"
#include "../src/gateway/main.cpp"

int main() {
  hostsim::reset();
  setup();
  char alert[PACKET_ALERT_BYTES + TEXT_TERMINATOR_BYTES];
  char expected[PACKET_ACK_BYTES + TEXT_TERMINATOR_BYTES];
  Protocol::buildAlert(alert, sizeof alert, FIRST_REAL_ZONE, DEVICE_ID, 1);
  Protocol::buildAck(expected, sizeof expected, 1);
  hostsim::queueSerial(std::string(100, 'x'));
  hostsim::injectRadio(alert);
  loop();
  const bool nonempty = !LoRa.txPackets.empty() && !LoRa.txPackets.back().empty();
  const bool correct = nonempty && LoRa.txPackets.back() == expected && Serial.inputPosition <= 8 &&
                       lcd.rows[0] == "Alert Received!" && lcd.rows[1] == "ID: 01" &&
                       Serial.output.find("Zone 1,1,01,-97,2.25,") != std::string::npos;
  if (!correct) {
    std::printf("FAIL: gateway ACK must contain canonical sequence; got '%s'\n",
                LoRa.txPackets.empty() ? "<none>" : LoRa.txPackets.back().c_str());
    return 1;
  }
  hostsim::advanceMs(LCD_HOLD_MS);
  loop();
  if (lcd.rows[0] != "Gateway Ready" || lcd.rows[1] != "Waiting Alert") {
    std::printf("FAIL: gateway did not return to ready after LCD hold timeout\n");
    return 1;
  }
  std::printf("PASS: gateway sent %s\n", LoRa.txPackets.back().c_str());
  return 0;
}
