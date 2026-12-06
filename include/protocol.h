#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>

#ifdef ARDUINO
#include <SPI.h>
#include <LoRa.h>
#include "pins.h"
#endif

namespace protocol {
struct Alert { uint8_t zone; uint8_t id; uint16_t seq; };
struct Ack { uint16_t seq; };

inline bool buildAlert(char* out, size_t capacity, uint8_t zone, uint8_t id, uint16_t seq) {
  if (!out || capacity < 18 || zone > 3 || id > 99 || seq < 1 || seq > 250) return false;
  return snprintf(out, capacity, "TEST|Z%u|ID%02u|#%03u", zone, id, seq) == 17;
}
inline bool buildAck(char* out, size_t capacity, uint16_t seq) {
  if (!out || capacity < 9 || seq < 1 || seq > 250) return false;
  return snprintf(out, capacity, "ACK|#%03u", seq) == 8;
}
inline bool parseAlert(const char* in, size_t len, Alert& out) {
  if (!in || len != 17 || memcmp(in,"TEST|Z",6) || in[7]!='|' || memcmp(in+8,"ID",2) || in[12]!='|' || in[13]!='#') return false;
  for (size_t i : {size_t(6),size_t(10),size_t(11),size_t(14),size_t(15),size_t(16)}) if (in[i]<'0'||in[i]>'9') return false;
  const unsigned zone=in[6]-'0', id=(in[10]-'0')*10+(in[11]-'0'), seq=(in[14]-'0')*100+(in[15]-'0')*10+in[16]-'0';
  if (zone>3 || seq<1 || seq>250) return false;
  out={static_cast<uint8_t>(zone),static_cast<uint8_t>(id),static_cast<uint16_t>(seq)}; return true;
}
inline bool parseAck(const char* in, size_t len, Ack& out) {
  if (!in || len != 8 || memcmp(in,"ACK|#",5)) return false;
  for (size_t i=5;i<8;i++) if (in[i]<'0'||in[i]>'9') return false;
  const unsigned seq=(in[5]-'0')*100+(in[6]-'0')*10+in[7]-'0';
  if (seq<1||seq>250) return false;
  out={static_cast<uint16_t>(seq)}; return true;
}

#ifdef ARDUINO
inline bool radioBegin() {
  SPI.begin(LORA_SCK,LORA_MISO,LORA_MOSI,LORA_NSS);
  LoRa.setPins(LORA_NSS,LORA_RST,LORA_DIO0);
  if (!LoRa.begin(LORA_FREQUENCY)) return false;
  LoRa.setTxPower(LORA_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);
  LoRa.setSpreadingFactor(LORA_SPREADING_FACTOR);
  LoRa.setSignalBandwidth(LORA_BANDWIDTH_HZ);
  LoRa.setCodingRate4(LORA_CODING_RATE);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.enableCrc();
  LoRa.receive();
  return true;
}
#endif
}
