#ifndef HOSTSIM_ARDUINO_H
#define HOSTSIM_ARDUINO_H

#include <cstddef>
#include <cstdint>

#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 2
#define OUTPUT 1
#define HEX 16
#define REFS0 6
#define ADSC 6
#define _BV(bit) (1U << (bit))
#define bit_is_set(value, bit) (((value) & _BV(bit)) != 0)
#define F(text) (text)

extern volatile uint8_t ADMUX;
extern volatile uint8_t ADCSRA;
extern volatile uint16_t ADC;

class HostSerial {
 public:
  void begin(uint32_t) {}
  int available() { return 0; }
  int read() { return -1; }
  template <typename T>
  size_t print(const T &) { return 0; }
  size_t print(const char *) { return 0; }
  size_t print(char) { return 0; }
  size_t print(float, int) { return 0; }
  size_t print(double, int) { return 0; }
  size_t print(uint8_t, int) { return 0; }
  template <typename T>
  size_t println(const T &) { return 0; }
  size_t println() { return 0; }
  size_t println(float, int) { return 0; }
  size_t println(double, int) { return 0; }
  size_t println(uint8_t, int) { return 0; }
};

extern HostSerial Serial;
uint32_t millis();
uint32_t micros();
void delay(uint32_t);
int digitalRead(uint8_t);
void digitalWrite(uint8_t, uint8_t);
void pinMode(uint8_t, uint8_t);
int analogRead(uint8_t);

#endif
