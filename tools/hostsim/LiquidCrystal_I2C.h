#ifndef HOSTSIM_LCD_H
#define HOSTSIM_LCD_H

#include <cstdint>

class LiquidCrystal_I2C {
 public:
  LiquidCrystal_I2C(uint8_t, uint8_t, uint8_t) {}
  void init() {}
  void backlight() {}
  void clear() {}
  void setCursor(uint8_t, uint8_t) {}
  template <typename T>
  void print(const T &) {}
  void print(const char *) {}
  void print(char) {}
};

#endif
