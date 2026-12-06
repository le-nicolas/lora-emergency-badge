# LoRa emergency badge measurement prototype

Firmware for one ESP32 badge and one ESP32 gateway. The supplied workspace did
not contain `/reference`, so the client brief PDF and old Nano sketch were not
available. This README follows the pasted requirements. No radio, display,
button, RTC, or buzzer hardware has been verified.

The firmware is a study measurement instrument: it records alert delivery,
badge-to-gateway ACK latency, RSSI, and SNR. It deliberately has no retries,
Wi-Fi networking, Bluetooth features, cloud service, or LoRaWAN behavior.

## Radio and packet format

Both devices use the same LoRa configuration: 433 MHz, 15 dBm PA_BOOST, SF7,
125 kHz bandwidth, coding rate 4/5, CRC enabled, and sync word `0x5A`. Receive
is polled; the firmware does not use a receive callback or DIO0 interrupt.
After transmission, each device returns the radio to receive mode.

| Packet | Direction | Exact form | Length |
| --- | --- | --- | ---: |
| Alert | Badge → gateway | `TEST|Z#|ID##|#seq` (zone 0–3, ID 00–99, sequence 001–250) | 17 bytes |
| ACK | Gateway → badge | `ACK|#seq` (sequence 001–250) | 8 bytes |

Parsing checks fixed length, separators, digit fields, and field ranges. Zone 0
is reserved for calibration; zones 1–3 are study zones. The gateway sends the
ACK before updating the display, sounding the buzzer, or writing flash.

## Measurement data

For each badge trial, `t0` is sampled immediately before `LoRa.beginPacket()`.
For a matching ACK, `t1` is sampled before RSSI/SNR reads or other output.
Latency is `(t1 - t0) / 1000.0` seconds, using unsigned subtraction for
`millis()` rollover. `OnTime` is one only when an ACK arrives within 3 seconds.
The ACK wait times out after 5 seconds; missing measurements are logged as
`-`.

The badge appends and closes the file once per completed real-zone trial at
`/badge_log.csv`:

```csv
Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB
Zone 2,12,08:03:12,0.912,1,1,-97,2.25
```

Calibration uses zone 0's own saved sequence counter and `/cal_log.csv`:

```csv
Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB
```

The gateway appends one row for each valid alert to `/gw_log.csv` after its ACK:

```csv
GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,AckSent,Duplicate
```

`Duplicate` means the zone, ID, and sequence match that zone's immediately
previous valid alert. Trial numbers and selected zone persist in NVS; sent and
received status counters are runtime counts since boot. LittleFS stores logs.

## Parts and wiring

Use ESP32 DevKit 30-pin boards. Both radios use 433 MHz LoRa modules with a
PA_BOOST output. Keep the antenna connected before transmitting.

| Signal | ESP32 pin | Connection |
| --- | ---: | --- |
| LoRa SCK | 18 | Radio SCK |
| LoRa MISO | 19 | Radio MISO |
| LoRa MOSI | 23 | Radio MOSI |
| LoRa NSS | 5 | Radio NSS/CS |
| LoRa RST | 14 | Radio reset |
| LoRa DIO0 | 26 | Radio DIO0 (polled; no interrupt) |
| I2C SDA | 21 | DS3231/OLED SDA |
| I2C SCL | 22 | DS3231/OLED SCL |
| GND / 3.3 V | — | Common ground and module supply per module rating |

Badge-only wiring:

| Signal | ESP32 pin | Connection |
| --- | ---: | --- |
| Button | 27 | Momentary switch to GND; internal pull-up |
| Status LED | 4 | Active-high LED with series resistor |
| Battery sense | 34 | Divider midpoint; 100 kΩ from battery to pin and 100 kΩ from pin to GND |
| RTC | I2C 0x68 | DS3231 on shared I2C bus |

Gateway-only wiring:

| Signal | ESP32 pin | Connection |
| --- | ---: | --- |
| Buzzer | 25 | NPN transistor input; HIGH sounds |
| OLED | I2C 0x3C | 128x64 SSD1306 by default; select SH1106 in `include/pins.h` |

## Build versions

- PlatformIO Core 6.2.0 (the installed CLI used for this project)
- `platform = espressif32@6.10.0`
- `sandeepmistry/LoRa@0.8.0`
- `olikraus/U8g2@2.36.5`
- `adafruit/RTClib@2.1.4`
- Arduino framework; `board = esp32dev`
- Preferences and LittleFS are provided by the ESP32 Arduino platform.

## Build and upload

Run commands from the project root. Upload commands need the matching ESP32
connected and its serial port selected in your PlatformIO configuration.

| Firmware | Build | Upload |
| --- | --- | --- |
| Badge | `python -m platformio run -e badge` | `python -m platformio run -e badge -t upload` |
| Gateway | `python -m platformio run -e gateway` | `python -m platformio run -e gateway -t upload` |
| I2C scan | `python -m platformio run -e bringup_i2c` | `python -m platformio run -e bringup_i2c -t upload` |
| Radio TX | `python -m platformio run -e bringup_radio_tx` | `python -m platformio run -e bringup_radio_tx -t upload` |
| Radio RX | `python -m platformio run -e bringup_radio_rx` | `python -m platformio run -e bringup_radio_rx -t upload` |
| OLED/buzzer | `python -m platformio run -e bringup_oled_buzzer` | `python -m platformio run -e bringup_oled_buzzer -t upload` |
| Badge I/O | `python -m platformio run -e bringup_badge_io` | `python -m platformio run -e bringup_badge_io -t upload` |

Serial monitor: `python -m platformio device monitor -b 115200`.

Host protocol test (requires a host `g++` compiler):
`g++ -std=c++17 test/host_test_protocol.cpp -o host_test_protocol && ./host_test_protocol`

Verification record for this workspace: all seven PlatformIO environments
compiled successfully on 2026-12-06. The host test was not run because `g++` is
not installed or available on PATH in the workspace shell. The attempted
command, `g++ -std=c++17 test/host_test_protocol.cpp -o host_test_protocol.exe`,
returned PowerShell's “The term 'g++' is not recognized” error. PlatformIO
builds verify compilation only; they do not verify radio delivery, timing,
peripherals, or battery measurements on hardware.

| Command | Result |
| --- | --- |
| `python -m platformio run -e badge` | SUCCESS (9.78 s) |
| `python -m platformio run -e gateway` | SUCCESS (9.66 s) |
| `python -m platformio run -e bringup_i2c` | SUCCESS (5.32 s) |
| `python -m platformio run -e bringup_radio_tx` | SUCCESS (5.72 s) |
| `python -m platformio run -e bringup_radio_rx` | SUCCESS (5.51 s) |
| `python -m platformio run -e bringup_oled_buzzer` | SUCCESS (8.85 s) |
| `python -m platformio run -e bringup_badge_io` | SUCCESS (5.20 s) |

## Operating the badge

At power-up, hold the button through the 50 ms settle interval to select TEST;
otherwise it selects MANUAL. A short press in MANUAL sends one alert and awaits
its ACK. A short press in TEST starts 25 trials with starts scheduled 30 seconds
apart. A short press between trials aborts the block. A long press (at least
1.5 seconds) advances the zone 1 → 2 → 3 → 1. Trial counters are saved before
transmission. Trial 250 is allowed; the next send is refused.

Serial commands are uppercase, one command per line:

| Command | Action |
| --- | --- |
| `STATUS` | Mode, zone, trial counters, runtime sent/received counts, battery, RTC time/lost-power flag, free flash |
| `BATT` | Average of 16 battery readings; warns below 3.50 V |
| `ZONE n` | Select zone 1 through 3 |
| `TRIAL z n` | Set last-used trial for zone 0 through 3 to 0 through 250 |
| `SETTIME yyyy-mm-dd hh:mm:ss` | Set an available RTC |
| `DUMP` | Print `/badge_log.csv` |
| `CLEAR YES` | Delete `/badge_log.csv` |
| `CAL [n] [s]` | Send calibration alerts on zone 0; defaults to 10 trials, 5 seconds apart; writes `/cal_log.csv` |
| `WALK` | Send zone-0 alerts every 2 seconds without writing logs/counters; stop with `STOP` + newline or the button |

`CAL` has its own zone-0 saved counter and log. It does not change the three
real zone counters or `/badge_log.csv`. `WALK` cycles sequence numbers 001–250
for its unsaved alerts.

## Study calibration procedure

These steps map to the pasted brief's Section 6 calibration checks; the PDF was
not present to confirm any additional section-specific directions.

1. **Timer check:** run `CAL 10 5`, compare the recorded intervals/timing in
   `/cal_log.csv` with a stopwatch.
2. **Count check:** compare `STATUS` counters with a manual count of sent test
   trials and gateway alerts.
3. **Walk test:** run `WALK` with a clear path, then repeat with a wall between
   badge and gateway. Record printed uptime, RSSI, SNR, and ok/fail results.
4. **Close-range check:** place both units close together and confirm alert,
   ACK, display, buzzer, and matching log rows.
5. **Battery check:** run `BATT` at the intended battery voltage and compare
   the displayed value with a meter.

## Manual hardware checklist

- Run `bringup_i2c`; verify OLED 0x3C and RTC 0x68 are found.
- Run `bringup_radio_tx` and `bringup_radio_rx` on separate boards; check PING/PONG, RSSI, and SNR.
- Run `bringup_oled_buzzer`; check OLED output and the 200 ms buzzer beep.
- Run `bringup_badge_io`; check button polarity, LED, and battery voltage.
- Upload gateway and badge firmware; check OLED `Gateway Ready`, mode startup
  blinks, one MANUAL trial, ACK indication, CSV rows, and buzzer timing.
- Run a TEST block; verify 25 sequential starts, a short-press abort, and the
  three-second completion indication.
- Disconnect the RTC and confirm software-clock warning; restore it and check
  lost-power warning behavior.
- Check `STATUS`, `DUMP`, `CLEAR YES`, `ZONE`, `TRIAL`, `SETTIME`, `CAL`, and
  `WALK` from a 115200 baud terminal.

## Assumptions

- `/reference` was missing from the workspace. The only authoritative
  requirements used were the text pasted by the user.
- The default OLED controller is SSD1306; change the single controller macro
  in `include/pins.h` to SH1106 for that module.
- Gateway uptime is captured when a packet is received by the application.
- Badge sent/received counts shown by `STATUS` are RAM counts since boot;
  per-zone trial numbers and the selected zone persist in NVS.
- A missing RTC uses a software clock that begins at 00:00:00 on 2000-01-01
  and advances from `millis()`; it is not wall-clock time.
- If LittleFS fails to mount, the badge and gateway use the platform's
  `begin(true)` format-on-failure behavior and warn on Serial.
- `WALK` uses zone 0 and repeats its sequence after 250; it saves no data.
- Alert ACK timing and RSSI/SNR are measured in the badge/gateway firmware;
  no assumptions are made about radio delivery in hardware.
