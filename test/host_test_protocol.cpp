#include "../include/protocol.h"
#include <stdio.h>
#include <string.h>

static unsigned int checks = 0;
static unsigned int failures = 0;

#define CHECK(expression)                                                                          \
  do {                                                                                             \
    ++checks;                                                                                      \
    if (!(expression)) {                                                                           \
      ++failures;                                                                                  \
      printf("FAIL line %d: %s\n", __LINE__, #expression);                                        \
    }                                                                                              \
  } while (0)

// Check protocol packets and the integer measurement formatters.
int main() {
  char b[24];
  uint8_t z, id;
  uint16_t seq;
  for (uint8_t zone = 0; zone < 4; zone++) {
    for (uint16_t n = 1; n <= 250; n++) {
      CHECK(Protocol::buildAlert(b, sizeof b, zone, 1, n));
      CHECK(strlen(b) == 17);
      CHECK(Protocol::parseAlert(b, 17, z, id, seq));
      CHECK(z == zone && id == 1 && seq == n);
    }
  }
  CHECK(!Protocol::parseAlert("TEST|Z4|ID01|#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01|#000", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01|#251", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST/Z1|ID01|#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1/ID01|#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01/#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01|#001", 16, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID0x|#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Zx|ID01|#001", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01|#0x1", 17, z, id, seq));
  CHECK(!Protocol::parseAlert("TEST|Z1|ID01|#001x", 18, z, id, seq));
  CHECK(Protocol::buildAck(b, sizeof b, 12));
  CHECK(Protocol::parseAck(b, 8, seq) && seq == 12);
  CHECK(!Protocol::parseAck("ACK|#000", 8, seq));
  CHECK(!Protocol::parseAck("ACK/#012", 8, seq));
  CHECK(!Protocol::parseAck("ACK|#01x", 8, seq));
  CHECK(!Protocol::parseAck("ACK|#012", 7, seq));
  char f[9];
  Protocol::formatLatency(f, 0);
  CHECK(strcmp(f, "0.000") == 0);
  Protocol::formatLatency(f, 912);
  CHECK(strcmp(f, "0.912") == 0);
  Protocol::formatLatency(f, 3000);
  CHECK(strcmp(f, "3.000") == 0);
  Protocol::formatLatency(f, 5000);
  CHECK(strcmp(f, "5.000") == 0);
  Protocol::formatSnr(f, 9);
  CHECK(strcmp(f, "2.25") == 0);
  Protocol::formatSnr(f, -2);
  CHECK(strcmp(f, "-0.50") == 0);
  Protocol::formatSnr(f, 0);
  CHECK(strcmp(f, "0.00") == 0);
  Protocol::formatSnr(f, -30);
  CHECK(strcmp(f, "-7.50") == 0);
  Protocol::formatSnr(f, 127);
  CHECK(strlen(f) <= 6);
  Protocol::formatSnr(f, -128);
  CHECK(strlen(f) <= 7);
  Protocol::formatTime(f, 86399UL);
  CHECK(strcmp(f, "23:59:59") == 0);
  Protocol::formatTime(f, 86400UL + 1);
  CHECK(strcmp(f, "00:00:01") == 0);
  char lcd[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  CHECK(Protocol::formatRssiLine(lcd, sizeof lcd, -97) == 13);
  CHECK(strcmp(lcd, "RSSI: -97 dBm") == 0);
  CHECK(Protocol::formatRssiLine(lcd, sizeof lcd, -164) <= LCD_COLUMNS);
  CHECK(Protocol::formatRssiLine(lcd, sizeof lcd, 0) <= LCD_COLUMNS);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, 9) == 12);
  CHECK(strcmp(lcd, "SNR: 2.25 dB") == 0);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, -30) == 13);
  CHECK(strcmp(lcd, "SNR: -7.50 dB") == 0);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, 0) == 12);
  CHECK(strcmp(lcd, "SNR: 0.00 dB") == 0);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, -2) == 13);
  CHECK(strcmp(lcd, "SNR: -0.50 dB") == 0);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, 127) <= LCD_COLUMNS);
  CHECK(Protocol::formatSnrLine(lcd, sizeof lcd, -128) <= LCD_COLUMNS);
  CHECK(Protocol::snrToQuarter(2.25f) == 9);
  CHECK(Protocol::snrToQuarter(-7.5f) == -30);
  CHECK(Protocol::snrToQuarter(2.24f) == 9);
  CHECK(Protocol::snrToQuarter(1000.0f) == 127);
  CHECK(Protocol::snrToQuarter(-1000.0f) == -128);
  if (failures == 0) {
    printf("PASS: %u checks\n", checks);
  } else {
    printf("FAIL: %u of %u checks failed\n", failures, checks);
  }
  return failures == 0 ? 0 : 1;
}
