#ifndef CONFIG_H
#define CONFIG_H
#include <Arduino.h>

static const uint8_t BUTTON_PIN = 2;
static const uint8_t LORA_DIO0_PIN = 3;
static const uint8_t STATUS_LED_PIN = 4;
static const uint8_t BUZZER_PIN = 5;
static const uint8_t LORA_RESET_PIN = 9;
static const uint8_t LORA_NSS_PIN = 10;
static const uint8_t LORA_MISO_PIN = 12;
static const uint8_t LORA_MOSI_PIN = 11;
static const uint8_t LORA_SCK_PIN = 13;
static const uint8_t BATTERY_PIN = A0;
static const uint8_t LCD_I2C_ADDR = 0x27;
static const uint8_t LCD_COLUMNS = 16;
static const uint8_t LCD_ROWS = 2;
static const uint32_t LORA_FREQUENCY_HZ = 433E6;
static const uint32_t LORA_SPI_HZ = 1000000UL;
static const uint8_t LORA_TX_POWER_DBM = 15;
static const uint8_t LORA_SPREADING_FACTOR = 7;
static const uint32_t LORA_BANDWIDTH_HZ = 125E3;
static const uint8_t LORA_CODING_RATE = 5;
static const uint8_t LORA_SYNC_WORD = 0x5A;
static const uint8_t DEVICE_ID = 1;
static const uint8_t ZONE_COUNT = 4;
static const uint8_t MAX_TRIALS = 250;
static const uint8_t TEST_TRIALS = 25;
static const uint32_t TEST_INTERVAL_MS = 30000UL;
static const uint32_t ACK_TIMEOUT_MS = 5000UL;
static const uint32_t ON_TIME_LIMIT_MS = 3000UL;
static const uint32_t DEBOUNCE_MS = 30UL;
static const uint32_t LONG_PRESS_MS = 1500UL;
static const uint32_t BOOT_SETTLE_MS = 50UL;
static const uint32_t LED_HEARTBEAT_MS = 2000UL;
static const uint32_t LED_PULSE_MS = 50UL;
static const uint32_t BLOCK_DONE_MS = 3000UL;
static const uint32_t LCD_HOLD_MS = 10000UL;
static const uint32_t BUZZER_ALERT_MS = 1000UL;
static const uint32_t BUZZER_CAL_MS = 100UL;
static const uint32_t CAL_DEFAULT_INTERVAL_MS = 5000UL;
static const uint32_t CAL_MIN_INTERVAL_MS = 1000UL;
static const uint32_t WALK_INTERVAL_MS = 2000UL;
static const uint32_t BATTERY_R1_OHM = 100000UL;
static const uint32_t BATTERY_R2_OHM = 100000UL;
static const uint16_t BATTERY_LOW_MV = 3500U;
static const uint16_t BATTERY_DIVIDER_MIN_MV = 100U;
static const uint16_t ADC_MAX_COUNT = 1023U;
static const uint16_t EEPROM_MAGIC_ADDR = 0;
static const uint8_t EEPROM_MAGIC_VALUE = 0xB7;
static const uint16_t EEPROM_ZONE_ADDR = 1;
static const uint16_t EEPROM_SENT_ADDR = 2;
static const uint16_t EEPROM_RECEIVED_ADDR = 6;
static const uint16_t EEPROM_HEADER_BYTES = 16;
static const uint8_t EEPROM_LOG_RECORDS = 80;
static const uint8_t EEPROM_RECORD_BYTES = 12;
static const uint16_t EEPROM_LOG_ADDR = EEPROM_HEADER_BYTES;
static const uint8_t SERIAL_LINE_BYTES = 32;
static const uint8_t PACKET_ALERT_BYTES = 17;
static const uint8_t PACKET_ACK_BYTES = 8;
static const uint8_t PACKET_BUFFER_BYTES = 24;
static const uint8_t CAL_DEFAULT_TRIALS = 10;
static const uint16_t CAL_MAX_TRIALS = 250;
static const uint32_t SERIAL_BAUD = 57600UL;
static const uint32_t SOFTWARE_CLOCK_DAY_SECONDS = 86400UL;
static const uint8_t BANDGAP_MUX = 0x0E;

#endif
