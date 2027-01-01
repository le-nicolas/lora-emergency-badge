#ifndef HOSTSIM_LCD_H
#define HOSTSIM_LCD_H

#include <cstdint>
#include <string>
#include <type_traits>

class LiquidCrystal_I2C {
 public:
  LiquidCrystal_I2C(uint8_t, uint8_t, uint8_t) {}
  void init() {}
  void backlight() {}
  void clear() { rows[0].clear(); rows[1].clear(); cursorColumn = cursorRow = 0; }
  void setCursor(uint8_t column, uint8_t row) {
    cursorColumn = column;
    cursorRow = row < 2 ? row : 1;
  }
  template <typename T, typename = typename std::enable_if<std::is_arithmetic<T>::value>::type>
  void print(const T &value) { append(std::to_string(value)); }
  void print(const char *value) { append(value ? value : ""); }
  void print(char value) { append(std::string(1, value)); }
  void print(uint8_t value) { append(std::to_string((unsigned)value)); }
  std::string rows[2];

 private:
  void append(const std::string &value) {
    for (size_t i = 0; i < value.size() && cursorColumn < 16; ++i, ++cursorColumn) {
      if (rows[cursorRow].size() <= cursorColumn) rows[cursorRow].resize(cursorColumn + 1, ' ');
      rows[cursorRow][cursorColumn] = value[i];
    }
  }
  uint8_t cursorColumn = 0;
  uint8_t cursorRow = 0;
};

#endif
