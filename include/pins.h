#pragma once

#include <stdint.h>

constexpr int LORA_SCK = 18;
constexpr int LORA_MISO = 19;
constexpr int LORA_MOSI = 23;
constexpr int LORA_NSS = 5;
constexpr int LORA_RST = 14;
constexpr int LORA_DIO0 = 26;
constexpr long LORA_FREQUENCY = 433E6;
constexpr int LORA_TX_POWER_DBM = 15;
constexpr int LORA_SPREADING_FACTOR = 7;
constexpr long LORA_BANDWIDTH_HZ = 125E3;
constexpr int LORA_CODING_RATE = 5;
constexpr uint8_t LORA_SYNC_WORD = 0x5A;
constexpr int I2C_SDA = 21;
constexpr int I2C_SCL = 22;
constexpr int BADGE_BUTTON = 27;
constexpr int BADGE_LED = 4;
constexpr int BADGE_BATTERY = 34;
constexpr float BATT_CAL_FACTOR = 1.0f;
constexpr uint8_t RTC_ADDRESS = 0x68;
constexpr int GATEWAY_BUZZER = 25;
constexpr uint8_t OLED_ADDRESS = 0x3C;
#define OLED_CONTROLLER_SSD1306
constexpr uint8_t DEVICE_ID = 1;
constexpr uint32_t ACK_TIMEOUT_MS = 5000;
constexpr uint32_t ON_TIME_LIMIT_MS = 3000;
constexpr uint32_t TEST_INTERVAL_MS = 30000;
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t LONG_PRESS_MS = 1500;
constexpr uint32_t HEARTBEAT_MS = 2000;
constexpr uint32_t HEARTBEAT_ON_MS = 50;
constexpr uint32_t BUZZER_REAL_MS = 1000;
constexpr uint32_t BUZZER_CAL_MS = 100;
constexpr uint32_t OLED_ALERT_MS = 10000;
constexpr uint32_t CAL_DEFAULT_TRIALS = 10;
constexpr uint32_t CAL_DEFAULT_INTERVAL_S = 5;
constexpr uint32_t WALK_INTERVAL_MS = 2000;
constexpr uint32_t STARTUP_SETTLE_MS = 50;
constexpr uint32_t LED_PATTERN_ON_MS = 120;
constexpr uint32_t LED_PATTERN_OFF_MS = 150;
constexpr uint32_t ACK_LED_MS = 350;
constexpr uint32_t BLOCK_DONE_LED_MS = 3000;
constexpr uint8_t MAX_TRIALS = 250;
constexpr uint8_t TEST_BLOCK_TRIALS = 25;
constexpr uint8_t BATTERY_SAMPLE_COUNT = 16;
constexpr float BATTERY_LOW_VOLTS = 3.50f;
