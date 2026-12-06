#include <cassert>
#include <cstring>
#include <iostream>
#include "../include/protocol.h"

int main() {
  char packet[18]; protocol::Alert alert{}; protocol::Ack ack{};
  for (uint8_t zone=0; zone<=3; ++zone) for(uint16_t seq=1;seq<=250;++seq) {
    assert(protocol::buildAlert(packet,sizeof(packet),zone,1,seq));
    assert(std::strlen(packet)==17);
    assert(protocol::parseAlert(packet,17,alert));
    assert(alert.zone==zone && alert.id==1 && alert.seq==seq);
  }
  assert(protocol::parseAlert("TEST|Z2|ID01|#012",17,alert));
  assert(!protocol::parseAlert("TEST|Z2|ID01|#012x",18,alert));
  assert(!protocol::parseAlert("TEST/Z2|ID01|#012",17,alert));
  assert(!protocol::parseAlert("TEST|Z4|ID01|#012",17,alert));
  assert(!protocol::parseAlert("TEST|Zx|ID01|#012",17,alert));
  assert(!protocol::parseAlert("TEST|Z2|ID01|#000",17,alert));
  assert(!protocol::parseAlert("TEST|Z2|ID01|#251",17,alert));
  assert(protocol::buildAck(packet,sizeof(packet),12));
  assert(protocol::parseAck(packet,8,ack) && ack.seq==12);
  assert(!protocol::parseAck("ACK/#012",8,ack));
  assert(!protocol::parseAck("ACK|#000",8,ack));
  std::cout << "protocol tests passed: 1000 alert sequences, strict parsing, ACK round-trip\n";
}
