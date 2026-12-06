#include "config.h"
#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLUMNS, LCD_ROWS);
uint32_t cycleStarted = 0;
bool sounding = false;
// Initialize the LCD and buzzer test output.
void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("LCD/Buzzer OK"));
}
// Sound the buzzer briefly at the configured interval.
void loop() {
  uint32_t now = millis();
  if ((uint32_t)(now - cycleStarted) >= LCD_BUZZER_PERIOD_MS) {
    cycleStarted = now;
    sounding = true;
    digitalWrite(BUZZER_PIN, HIGH);
  }
  if (sounding && (uint32_t)(now - cycleStarted) >= LCD_BUZZER_ON_MS) {
    sounding = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
}
