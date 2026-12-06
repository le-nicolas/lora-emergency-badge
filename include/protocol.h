#ifndef PROTOCOL_H
#define PROTOCOL_H
#include "config.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace Protocol {
// Build a fixed-width alert packet after validating each field.
inline bool buildAlert(char *out, size_t cap, uint8_t zone, uint8_t id, uint16_t seq) {
  if (!out || cap < PACKET_ALERT_BYTES + TEXT_TERMINATOR_BYTES || zone > LAST_REAL_ZONE ||
      id > MAX_DEVICE_ID || seq < MIN_TRIAL_NUMBER || seq > MAX_TRIALS) {
    return false;
  }
  out[0] = 'T';
  out[1] = 'E';
  out[2] = 'S';
  out[3] = 'T';
  out[4] = '|';
  out[5] = 'Z';
  out[6] = char('0' + zone);
  out[7] = '|';
  out[8] = 'I';
  out[9] = 'D';
  out[10] = char('0' + id / 10);
  out[11] = char('0' + id % 10);
  out[12] = '|';
  out[13] = '#';
  out[14] = char('0' + seq / 100);
  out[15] = char('0' + (seq / 10) % 10);
  out[16] = char('0' + seq % 10);
  out[17] = '\0';
  return true;
}
// Parse an alert packet and reject any noncanonical representation.
inline bool parseAlert(const char *s, size_t n, uint8_t &zone, uint8_t &id, uint16_t &seq) {
  if (!s || n != PACKET_ALERT_BYTES || s[0] != 'T' || s[1] != 'E' || s[2] != 'S' || s[3] != 'T' ||
      s[4] != '|' || s[5] != 'Z' || s[7] != '|' || s[8] != 'I' || s[9] != 'D' || s[12] != '|' ||
      s[13] != '#') {
    return false;
  }
  if (s[6] < '0' || s[6] > '3' || s[10] < '0' || s[10] > '9' || s[11] < '0' || s[11] > '9' ||
      s[14] < '0' || s[14] > '9' || s[15] < '0' || s[15] > '9' || s[16] < '0' || s[16] > '9') {
    return false;
  }
  const uint16_t parsed =
      (uint16_t)(s[14] - '0') * 100U + (uint16_t)(s[15] - '0') * 10U + (uint16_t)(s[16] - '0');
  if (parsed < MIN_TRIAL_NUMBER || parsed > MAX_TRIALS) {
    return false;
  }
  zone = (uint8_t)(s[6] - '0');
  id = (uint8_t)((s[10] - '0') * 10 + s[11] - '0');
  seq = parsed;
  return true;
}
// Build a fixed-width ACK packet for a valid sequence number.
inline bool buildAck(char *out, size_t cap, uint16_t seq) {
  if (!out || cap < PACKET_ACK_BYTES + TEXT_TERMINATOR_BYTES || seq < MIN_TRIAL_NUMBER ||
      seq > MAX_TRIALS) {
    return false;
  }
  out[0] = 'A';
  out[1] = 'C';
  out[2] = 'K';
  out[3] = '|';
  out[4] = '#';
  out[5] = char('0' + seq / 100);
  out[6] = char('0' + (seq / 10) % 10);
  out[7] = char('0' + seq % 10);
  out[8] = '\0';
  return true;
}
// Parse an ACK packet and return its valid sequence number.
inline bool parseAck(const char *s, size_t n, uint16_t &seq) {
  if (!s || n != PACKET_ACK_BYTES || s[0] != 'A' || s[1] != 'C' || s[2] != 'K' || s[3] != '|' ||
      s[4] != '#' || s[5] < '0' || s[5] > '9' || s[6] < '0' || s[6] > '9' || s[7] < '0' ||
      s[7] > '9') {
    return false;
  }
  const uint16_t parsed = (uint16_t)(s[5] - '0') * 100U + (uint16_t)(s[6] - '0') * DECIMAL_BASE +
                          (uint16_t)(s[7] - '0');
  if (parsed < MIN_TRIAL_NUMBER || parsed > MAX_TRIALS) {
    return false;
  }
  seq = parsed;
  return true;
}
// Format milliseconds as seconds with three fractional digits.
inline void formatLatency(char *out, uint16_t ms) {
  const uint16_t sec = ms / MILLISECONDS_PER_SECOND, frac = ms % MILLISECONDS_PER_SECOND;
  uint8_t i = 0;
  if (sec >= DECIMAL_HUNDREDS) {
    out[i++] = char('0' + sec / DECIMAL_HUNDREDS);
  }
  if (sec >= DECIMAL_BASE) {
    out[i++] = char('0' + (sec / DECIMAL_BASE) % DECIMAL_BASE);
  }
  out[i++] = char('0' + sec % DECIMAL_BASE);
  out[i++] = '.';
  out[i++] = char('0' + frac / DECIMAL_HUNDREDS);
  out[i++] = char('0' + (frac / DECIMAL_BASE) % DECIMAL_BASE);
  out[i++] = char('0' + frac % DECIMAL_BASE);
  out[i] = '\0';
}
// Format quarter-dB SNR as a signed decimal value.
inline void formatSnr(char *out, int8_t quarters) {
  int16_t q = quarters;
  uint8_t i = 0;
  if (q < 0) {
    out[i++] = '-';
    q = -q;
  }
  uint8_t whole = (uint8_t)(q / SNR_QUARTERS_PER_DB), rem = (uint8_t)(q % SNR_QUARTERS_PER_DB);
  if (whole >= DECIMAL_BASE) {
    out[i++] = char('0' + whole / DECIMAL_BASE);
  }
  out[i++] = char('0' + whole % DECIMAL_BASE);
  out[i++] = '.';
  out[i++] = (rem == 0 ? '0' : rem == 1 ? '2' : rem == 2 ? '5' : '7');
  out[i++] = (rem == 1 || rem == 3 ? '5' : '0');
  out[i] = '\0';
}
// Convert seconds to a zero-padded 24-hour clock string.
inline void formatTime(char *out, uint32_t seconds) {
  const uint32_t secondsPerDay = SECONDS_PER_HOUR * HOURS_PER_DAY;
  seconds %= secondsPerDay;
  const uint8_t h = (uint8_t)(seconds / SECONDS_PER_HOUR),
                m = (uint8_t)((seconds / SECONDS_PER_MINUTE) % SECONDS_PER_MINUTE),
                s = (uint8_t)(seconds % SECONDS_PER_MINUTE);
  out[0] = char('0' + h / DECIMAL_BASE);
  out[1] = char('0' + h % DECIMAL_BASE);
  out[2] = ':';
  out[3] = char('0' + m / DECIMAL_BASE);
  out[4] = char('0' + m % DECIMAL_BASE);
  out[5] = ':';
  out[6] = char('0' + s / DECIMAL_BASE);
  out[7] = char('0' + s % DECIMAL_BASE);
  out[TIME_TEXT_BYTES - 1] = '\0';
}

// Round dB to quarter-dB units and clamp to the signed byte range.
inline int8_t snrToQuarter(float snrDb) {
  const float scaled = snrDb * SNR_QUARTERS_PER_DB;
  if (scaled <= SNR_QUARTER_MIN) {
    return (int8_t)SNR_QUARTER_MIN;
  }
  if (scaled >= SNR_QUARTER_MAX + 0.5f) {
    return (int8_t)SNR_QUARTER_MAX;
  }
  long rounded = lroundf(scaled);
  if (rounded < SNR_QUARTER_MIN) {
    rounded = SNR_QUARTER_MIN;
  }
  if (rounded > SNR_QUARTER_MAX) {
    rounded = SNR_QUARTER_MAX;
  }
  return (int8_t)rounded;
}

// Copy formatted text into a caller buffer with guaranteed termination.
inline void copyFormatted(char *out, size_t size, const char *text, size_t length) {
  if (!out || size == 0) {
    return;
  }
  const size_t copied = length < size - 1 ? length : size - 1;
  for (size_t i = 0; i < copied; ++i) {
    out[i] = text[i];
  }
  out[copied] = '\0';
}

// Append an unsigned integer in decimal form.
inline void appendUnsigned(char *out, size_t &length, uint16_t value) {
  if (value >= DECIMAL_HUNDREDS) {
    out[length++] = char('0' + value / DECIMAL_HUNDREDS);
  }
  if (value >= DECIMAL_BASE) {
    out[length++] = char('0' + (value / DECIMAL_BASE) % DECIMAL_BASE);
  }
  out[length++] = char('0' + value % DECIMAL_BASE);
}

// Format an RSSI label that fits a 16-character LCD row.
inline size_t formatRssiLine(char *out, size_t size, int16_t rssi) {
  char line[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  size_t length = 0;
  const int32_t magnitude = rssi < 0 ? -(int32_t)rssi : rssi;
  const uint8_t hundreds = (uint8_t)(magnitude / DECIMAL_HUNDREDS);
  const uint8_t tens = (uint8_t)((magnitude / DECIMAL_BASE) % DECIMAL_BASE);
  const uint8_t ones = (uint8_t)(magnitude % DECIMAL_BASE);
  const char prefix[] = {'R', 'S', 'S', 'I', ':', ' '};
  for (uint8_t i = 0; i < sizeof(prefix); ++i) {
    line[length++] = prefix[i];
  }
  if (rssi < 0) {
    line[length++] = '-';
  }
  if (hundreds) {
    line[length++] = char('0' + hundreds);
  }
  if (hundreds || tens) {
    line[length++] = char('0' + tens);
  }
  line[length++] = char('0' + ones);
  const char suffix[] = {' ', 'd', 'B', 'm'};
  for (uint8_t i = 0; i < sizeof(suffix); ++i) {
    line[length++] = suffix[i];
  }
  copyFormatted(out, size, line, length);
  return length;
}

// Format a quarter-dB SNR label that fits a 16-character LCD row.
inline size_t formatSnrLine(char *out, size_t size, int8_t snrQuarter) {
  char line[LCD_COLUMNS + TEXT_TERMINATOR_BYTES];
  size_t length = 0;
  int16_t magnitude = snrQuarter;
  const char prefix[] = {'S', 'N', 'R', ':', ' '};
  for (uint8_t i = 0; i < sizeof(prefix); ++i) {
    line[length++] = prefix[i];
  }
  if (magnitude < 0) {
    line[length++] = '-';
    magnitude = -magnitude;
  }
  appendUnsigned(line, length, (uint16_t)(magnitude / SNR_QUARTERS_PER_DB));
  line[length++] = '.';
  const uint8_t remainder = (uint8_t)(magnitude % SNR_QUARTERS_PER_DB);
  line[length++] = remainder == 0 ? '0' : remainder == 1 ? '2' : remainder == 2 ? '5' : '7';
  line[length++] = remainder == 1 || remainder == 3 ? '5' : '0';
  const char suffix[] = {' ', 'd', 'B'};
  for (uint8_t i = 0; i < sizeof(suffix); ++i) {
    line[length++] = suffix[i];
  }
  copyFormatted(out, size, line, length);
  return length;
}
} // namespace Protocol
#endif
