#ifndef HOSTSIM_ARDUINO_H
#define HOSTSIM_ARDUINO_H

#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>

#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 2
#define OUTPUT 1
#define HEX 16
#define REFS0 6
#define ADSC 6
#define _BV(bit) (1U << (bit))
inline bool hostBitIsSet(volatile uint8_t &value, uint8_t bit) {
  const bool set = (value & _BV(bit)) != 0;
  if (set && bit == ADSC) {
    value &= (uint8_t)~_BV(ADSC); // Model completion of one ADC conversion.
  }
  return set;
}
#define bit_is_set(value, bit) hostBitIsSet(value, bit)
#define F(text) (text)

extern volatile uint8_t ADMUX;
extern volatile uint8_t ADCSRA;
extern volatile uint16_t ADC;

class HostSerial {
 public:
  std::string output;
  std::string input;
  size_t inputPosition;

  HostSerial() : inputPosition(0) {}
  void begin(uint32_t) {}
  int available() const { return static_cast<int>(input.size() - inputPosition); }
  int read() {
    return inputPosition < input.size()
               ? static_cast<unsigned char>(input[inputPosition++])
               : -1;
  }

  template <typename T>
  size_t print(const T &value) {
    std::ostringstream stream;
    stream << value;
    return append(stream.str());
  }
  size_t print(const char *value) { return append(value ? value : ""); }
  size_t print(char value) { return append(std::string(1, value)); }
  size_t print(int8_t value) { return print(static_cast<int>(value)); }
  size_t print(uint8_t value) { return print(static_cast<unsigned int>(value)); }
  size_t print(float value, int places) { return printFloat(value, places); }
  size_t print(double value, int places) { return printFloat(value, places); }
  size_t print(uint8_t value, int base) {
    if (base == HEX) {
      std::ostringstream stream;
      stream << std::uppercase << std::hex << static_cast<unsigned int>(value);
      return append(stream.str());
    }
    return print(value);
  }

  template <typename T>
  size_t println(const T &value) {
    size_t count = print(value);
    return count + append("\r\n");
  }
  size_t println() { return append("\r\n"); }
  size_t println(uint8_t value, int base) {
    size_t count = print(value, base);
    return count + append("\r\n");
  }
  size_t println(float value, int places) {
    size_t count = print(value, places);
    return count + append("\r\n");
  }
  size_t println(double value, int places) {
    size_t count = print(value, places);
    return count + append("\r\n");
  }

 private:
  size_t append(const std::string &value) {
    output += value;
    return value.size();
  }
  size_t printFloat(double value, int places) {
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(places) << value;
    return append(stream.str());
  }
};

extern HostSerial Serial;
uint32_t millis();
uint32_t micros();
void delay(uint32_t);
void yield();
int digitalRead(uint8_t);
void digitalWrite(uint8_t, uint8_t);
void pinMode(uint8_t, uint8_t);
int analogRead(uint8_t);

#endif
