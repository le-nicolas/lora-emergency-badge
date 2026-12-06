#include <assert.h>
#include <string.h>
#include "../include/protocol.h"
int main() {
  char b[24]; uint8_t z,id; uint16_t seq;
  for(uint8_t zone=0;zone<4;zone++) for(uint16_t n=1;n<=250;n++) { assert(Protocol::buildAlert(b,sizeof b,zone,1,n)); assert(strlen(b)==17); assert(Protocol::parseAlert(b,17,z,id,seq)); assert(z==zone&&id==1&&seq==n); }
  assert(!Protocol::parseAlert("TEST|Z4|ID01|#001",17,z,id,seq)); assert(!Protocol::parseAlert("TEST|Z1|ID01|#000",17,z,id,seq));assert(!Protocol::parseAlert("TEST|Z1|ID01|#251",17,z,id,seq));assert(!Protocol::parseAlert("TEST/Z1|ID01|#001",17,z,id,seq));assert(!Protocol::parseAlert("TEST|Z1|ID0x|#001",17,z,id,seq));assert(!Protocol::parseAlert("TEST|Z1|ID01|#001x",18,z,id,seq));
  assert(Protocol::buildAck(b,sizeof b,12));assert(Protocol::parseAck(b,8,seq)&&seq==12);assert(!Protocol::parseAck("ACK|#000",8,seq));assert(!Protocol::parseAck("ACK/#012",8,seq));
  char f[9];Protocol::formatLatency(f,912);assert(strcmp(f,"0.912")==0);Protocol::formatLatency(f,3000);assert(strcmp(f,"3.000")==0);Protocol::formatSnr(f,9);assert(strcmp(f,"2.25")==0);Protocol::formatSnr(f,-2);assert(strcmp(f,"-0.50")==0);Protocol::formatSnr(f,0);assert(strcmp(f,"0.00")==0);Protocol::formatTime(f,86400UL+1);assert(strcmp(f,"00:00:01")==0);
}
