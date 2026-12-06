#include "../include/protocol.h"
#include <assert.h>
#include <string.h>
// Check protocol packets and the integer measurement formatters.
int main() {
  char b[24];
  uint8_t z, id;
  uint16_t seq;
  for (uint8_t zone = 0; zone < 4; zone++) {
    for (uint16_t n = 1; n <= 250; n++) {
      assert(Protocol::buildAlert(b, sizeof b, zone, 1, n));
      assert(strlen(b) == 17);
      assert(Protocol::parseAlert(b, 17, z, id, seq));
      assert(z == zone && id == 1 && seq == n);
    }
  }
  assert(!Protocol::parseAlert("TEST|Z4|ID01|#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01|#000", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01|#251", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST/Z1|ID01|#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1/ID01|#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01/#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01|#001", 16, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID0x|#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Zx|ID01|#001", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01|#0x1", 17, z, id, seq));
  assert(!Protocol::parseAlert("TEST|Z1|ID01|#001x", 18, z, id, seq));
  assert(Protocol::buildAck(b, sizeof b, 12));
  assert(Protocol::parseAck(b, 8, seq) && seq == 12);
  assert(!Protocol::parseAck("ACK|#000", 8, seq));
  assert(!Protocol::parseAck("ACK/#012", 8, seq));
  assert(!Protocol::parseAck("ACK|#01x", 8, seq));
  assert(!Protocol::parseAck("ACK|#012", 7, seq));
  char f[9];
  Protocol::formatLatency(f, 0);
  assert(strcmp(f, "0.000") == 0);
  Protocol::formatLatency(f, 912);
  assert(strcmp(f, "0.912") == 0);
  Protocol::formatLatency(f, 3000);
  assert(strcmp(f, "3.000") == 0);
  Protocol::formatLatency(f, 5000);
  assert(strcmp(f, "5.000") == 0);
  Protocol::formatSnr(f, 9);
  assert(strcmp(f, "2.25") == 0);
  Protocol::formatSnr(f, -2);
  assert(strcmp(f, "-0.50") == 0);
  Protocol::formatSnr(f, 0);
  assert(strcmp(f, "0.00") == 0);
  Protocol::formatSnr(f, -30);
  assert(strcmp(f, "-7.50") == 0);
  Protocol::formatSnr(f, 127);
  assert(strlen(f) <= 6);
  Protocol::formatSnr(f, -128);
  assert(strlen(f) <= 7);
  Protocol::formatTime(f, 86399UL);
  assert(strcmp(f, "23:59:59") == 0);
  Protocol::formatTime(f, 86400UL + 1);
  assert(strcmp(f, "00:00:01") == 0);
  char lcd[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  assert(Protocol::formatRssiLine(lcd, sizeof lcd, -97) == 13);
  assert(strcmp(lcd, "RSSI: -97 dBm") == 0);
  assert(Protocol::formatRssiLine(lcd, sizeof lcd, -164) <= LCD_COLUMNS);
  assert(Protocol::formatRssiLine(lcd, sizeof lcd, 0) <= LCD_COLUMNS);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, 9) == 12);
  assert(strcmp(lcd, "SNR: 2.25 dB") == 0);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, -30) == 13);
  assert(strcmp(lcd, "SNR: -7.50 dB") == 0);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, 0) == 12);
  assert(strcmp(lcd, "SNR: 0.00 dB") == 0);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, -2) == 13);
  assert(strcmp(lcd, "SNR: -0.50 dB") == 0);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, 127) <= LCD_COLUMNS);
  assert(Protocol::formatSnrLine(lcd, sizeof lcd, -128) <= LCD_COLUMNS);
  assert(Protocol::snrToQuarter(2.25f) == 9);
  assert(Protocol::snrToQuarter(-7.5f) == -30);
  assert(Protocol::snrToQuarter(2.24f) == 9);
  assert(Protocol::snrToQuarter(1000.0f) == 127);
  assert(Protocol::snrToQuarter(-1000.0f) == -128);
}
