# LoRa emergency badge research prototype

This project contains firmware for one Arduino Nano badge and one Nano gateway using SX1278 (Ra-02) radios at 433 MHz. It is intended to collect delivery, latency, RSSI, SNR, and display timing measurements. Firmware compilation does not verify the radios, LCD, buzzer, divider, or button wiring.

## Files

- `include/config.h`: pin assignments, timings, protocol limits, battery divider, and EEPROM sizes.
- `include/protocol.h`: Arduino independent alert/ACK builders and parsers plus numeric formatting.
- `include/radio.h`: the shared `radioBegin()` setup used by both units and the radio bring-up sketches.
- `src/badge/main.cpp`: MANUAL/TEST operation, button handling, counters, serial commands, clock, and EEPROM backup.
- `src/gateway/main.cpp`: polling receiver, ACK transmitter, LCD/buzzer, counters, duplicate detection, and commands.
- `src/bringup_*/main.cpp`: six separate hardware bring-up programs, including the SPI register-version diagnostic.
- `test/host_test_protocol.cpp`: plain C++ protocol and formatting assertions.
- `test/host_test_badge_diagnostics.cpp`: host diagnostics that include and call the real badge source.
- `test/run_host_test.ps1`: compile and run the host protocol tests from the project folder.
- `test/run_badge_diagnostics.ps1`: compile the actual badge source against controllable host stubs and run twelve behavior-diagnostic groups.
- `test/run_gateway_diagnostics.ps1`: exercise gateway ACK contents and bounded serial polling.
- `test/mutation_proofs.py`: break five behaviors in temporary source copies and prove the host tests catch them.
- `docs/ENGINEERING_DESIGN_GUIDE.md`: from-scratch architecture, packet, timing, state, storage, and verification walkthrough with a system diagram.

PlatformIO uses `sandeepmistry/LoRa` 0.8.0 and `marcoschwartz/LiquidCrystal_I2C` 1.1.4. The registry names resolved successfully during the build.

## Wiring

All grounds must be common. Power each SX1278 from 3.3 V only. Fit the antenna before powering the radio. The Nano is 5 V logic; the signals below marked “level shifter” must pass through a suitable 5 V to 3.3 V level shifter before reaching the radio.

### Badge

| Nano pin | Connection | Electrical path |
|---|---|---|
| D2 | Momentary button to GND | Direct; `INPUT_PULLUP`, active LOW |
| D3 | SX1278 DIO0 | Direct |
| D4 | Status LED and series resistor | Direct; resistor in series |
| D9 | SX1278 RESET | Level shifter |
| D10 | SX1278 NSS/CS | Level shifter |
| D11 | SX1278 MOSI | Level shifter |
| D12 | SX1278 MISO | Direct from the 3.3 V radio output |
| D13 | SX1278 SCK | Level shifter |
| A0 | Battery divider midpoint | Through the divider; R1=100 kΩ from battery positive to A0, R2=100 kΩ from A0 to GND |
| 3.3 V | SX1278 VCC | Radio supply, never 5 V |

### Gateway

| Nano pin | Connection | Electrical path |
|---|---|---|
| D3 | SX1278 DIO0 | Direct |
| D5 | Buzzer input | Direct, HIGH sounds |
| D9 | SX1278 RESET | Level shifter |
| D10 | SX1278 NSS/CS | Level shifter |
| D11 | SX1278 MOSI | Level shifter |
| D12 | SX1278 MISO | Direct from the 3.3 V radio output |
| D13 | SX1278 SCK | Level shifter |
| A4/SDA | LCD SDA | I2C; address `0x27` |
| A5/SCL | LCD SCL | I2C |
| 3.3 V | SX1278 VCC | Radio supply, never 5 V |

## Build and upload

Run these from this directory in PowerShell. Each environment builds only its own `src` folder.

```powershell
python -m platformio run -e badge
python -m platformio run -e badge -t upload
python -m platformio device monitor -e badge

python -m platformio run -e badge_oldboot
python -m platformio run -e badge_oldboot -t upload

python -m platformio run -e gateway
python -m platformio run -e gateway -t upload
python -m platformio device monitor -e gateway

python -m platformio run -e gateway_oldboot
python -m platformio run -e gateway_oldboot -t upload

python -m platformio run -e bringup_i2c
python -m platformio run -e bringup_i2c -t upload
python -m platformio run -e bringup_lcd_buzzer
python -m platformio run -e bringup_lcd_buzzer -t upload
python -m platformio run -e bringup_badge_io
python -m platformio run -e bringup_badge_io -t upload
python -m platformio run -e bringup_radio_tx
python -m platformio run -e bringup_radio_tx -t upload
python -m platformio run -e bringup_radio_rx
python -m platformio run -e bringup_radio_rx -t upload
python -m platformio run -e bringup_regversion
python -m platformio run -e bringup_regversion -t upload
```

Use `badge` and `gateway` for Nano boards with the new bootloader. If upload synchronization fails on an older Nano bootloader, choose the matching `_oldboot` environment. The bring-up environments use the new bootloader board definition.

## Radio and packet behavior

Both units share the same setup: 433 MHz, 15 dBm PA_BOOST, SF7, 125 kHz bandwidth, coding rate 4/5, CRC enabled, sync word `0x5A`, and 1 MHz SPI. A radio initialization failure prints a `#`-prefixed message and halts; the gateway also shows the failure on its LCD and the badge blinks its LED. Both units poll the SX1278 TX-done register over SPI for at most 250 ms; they do not require a DIO0 interrupt for TX completion. Leaving TX mode without TX_DONE, including a radio reset, is a failure. On failure they report `# TX timeout`, reinitialize the radio, and do not retry the packet. The badge records a failed trial; the gateway continues processing the received alert after the failed ACK attempt.

The installed LoRa 0.8.0 `LoRa.cpp` was inspected. `parsePacket()` puts the radio into single-receive mode when it is not already receiving. A successfully received packet puts it in standby, and the next `parsePacket()` poll starts single receive again. Therefore neither the gateway nor badge calls `LoRa.receive()`.

Alerts are exactly `TEST|Z#|ID##|#seq` (17 bytes); ACKs are exactly `ACK|#seq` (8 bytes). Parsers reject wrong lengths, separators, digits, zones, and sequence ranges. Real-zone trials use sequences 001–250. Zone 0 is used for CAL and WALK without changing the three real-zone counters.

## Badge use and commands

At boot, hold the button through the 50 ms settling interval to select TEST mode; otherwise MANUAL is selected. The LED flashes once for MANUAL and twice for TEST. The software clock is unset after every reboot; the badge prints `# clock not set; issue SETTIME hh:mm:ss` and STATUS reports `time=not-set` until a valid `SETTIME`. This warning does not prevent button-started trials. In MANUAL, each debounced press (stable LOW after 30 ms) sends one alert; further edges are ignored until the release is debounced. Holding the button does not change the zone in MANUAL; use `ZONE n` to select it. In TEST, a short press starts a block of 25 alerts, with trial starts scheduled 30 seconds apart; a short press between ACK waits aborts the block. A long press in TEST advances the zone 1 → 2 → 3 → 1. Button presses during an ACK wait are ignored. While the badge waits for an ACK, only `STOP` is accepted. Serial polling consumes at most eight bytes per loop so radio polling can continue.

At 57600 baud, send one uppercase command per line:

| Command | Action |
|---|---|
| `STATUS` | Mode, zone, sent/received counts for zones 1–3, battery volts, clock, and free RAM estimate |
| `BATT` | Read supply with the internal 1.1 V bandgap method, read A0, and report battery volts; warn below 3.50 V |
| `ZONE n` | Select zone 1–3 |
| `SETCOUNT z sent recv` | Set real-zone counters |
| `SETTIME hh:mm:ss` | Set the RAM-only software clock; it is unset after every reboot |
| `START` / `STOP` | Start / abort TEST operation |
| `DUMP` | Print the CSV header and backup rows oldest first |
| `CLEAR YES` | Clear the EEPROM backup log; `YES` is required |
| `CAL [n] [s]` | Send `n` zone-0 calibration alerts at `s` second intervals; defaults are 10 and 5 |
| `WALK` | Send zone-0 packets every two seconds and print uptime, RSSI, SNR, and ok/fail; stop with `STOP` or a short button press |
| `BUZZ` | On the gateway, sound the buzzer for the regular alert interval |

`CAL` accepts 1–250 trials and an interval of at least one second. The protocol sequence field limits a single calibration or WALK run to 250 packets; after that the zone-0 sequence is full and another run requires restarting CAL/WALK.

When WALK uses zone-0 sequence 250, it stops and clears its active flag. A later MANUAL button press therefore produces a normal study-format row and EEPROM record. If `STOP` is received while a CAL or WALK alert is awaiting its ACK, that pending result keeps its CAL/WALK row format, and no next trial is scheduled.

## Operator procedure

1. Open the serial monitor, then set the badge clock with `SETTIME hh:mm:ss` before starting study trials.
2. Use `CAL` for calibration trials (for example, `CAL 10 5`). Use `WALK` only as a separate exploratory walk test, not as the calibration run.
3. Before collecting study data, reset the three real-zone counters with `SETCOUNT 1 0 0`, `SETCOUNT 2 0 0`, and `SETCOUNT 3 0 0`.
4. Run each zone block by hand in the planned order: select the zone with `ZONE 3`, `ZONE 2`, or `ZONE 1`, then send `START` for that block. Each block contains 25 trials scheduled 30 seconds apart. Wait for the block to finish before selecting the next zone.
5. Do not power-cycle the badge during a block. The block position and schedule are held in RAM and a reboot starts a fresh idle session. After an interruption, issue `STATUS` and use each zone's persisted `sent` count as the next trial number. If at least 25 trials remain for that zone, start a new 25-trial block. If fewer than 25 remain, boot in MANUAL mode and make one press per remaining trial, checking `STATUS` between presses; never start a full block with fewer than 25 slots left. Stop that zone at 250.
6. `PressToTx_ms` starts at the first raw button edge and ends immediately before `LoRa.beginPacket()`. A MANUAL press sends after the 30 ms debounce, so the value includes debounce and the EEPROM write that saves the sent counter, with no wait for button release.

## Data and measurement notes

The data format is a **USB serial CSV log, plus an EEPROM backup of the last 80 rows**. The badge emits the header `Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms`. Every diagnostic line starts with `#`; CSV header and data rows are unprefixed. Latency is formatted from integer milliseconds to three decimal seconds. SNR is formatted from quarter-dB steps to two decimals. Missing values are `-`.

Without `SETTIME` since the last restart, `TimeSent` is elapsed time since that restart, not real time. Estimate real time as phone time at switch-on plus `TimeSent`. A restart begins the elapsed-time count again. Download the log after every block because EEPROM holds only the last 80 rows. Do not cut power while a trial is being saved; a reset during a record write can tear that row.

Each EEPROM record is 12 bytes: zone (1), trial (1), time-of-day seconds (3), latency milliseconds (2; `0xFFFF` means missing), received/on-time flags (1), RSSI dBm (signed 16-bit, 2), SNR quarter-dB (signed 8-bit, 1), and one reserved byte. EEPROM format version 2 keeps two 16-byte header copies at addresses 0–15 and 16–31. Each contains magic, version, a 16-bit sequence, current zone, four sent and received counters, log head/count, and XOR checksum. A save invalidates the older copy's magic, writes its body, then writes magic last; startup chooses the newest valid copy. The 80-record ring occupies addresses 32–991, leaving 32 bytes unused. Header saves survive a reset after any individual header write; a reset during a record write can still leave that record torn. Record append occurs after its live CSV row is written.

The gateway emits `GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms`. For a valid alert, it transmits the ACK before the alert-specific LCD update, buzzer activation, and CSV row. The loop services the LCD timeout and at most eight serial bytes before calling `parsePacket()`. After a valid alert, the LCD shows `Alert Received!` and `ID: 01` (with the received badge ID) for `LCD_HOLD_MS` (12000 ms), then returns to `Gateway Ready` / `Waiting Alert`. Zone, trial, RSSI, and SNR remain in the serial CSV output. A new valid alert restarts the alert display hold. `RxToDisplay_ms` measures only completion of the alert LCD update, from the first `parsePacket()` return with a packet; it includes the ACK airtime.

On the badge, `PressToTx_ms` is the time from the first raw button edge of the press, before debounce, to immediately before `LoRa.beginPacket()`. Contact bounce during debounce does not replace that first edge. A released glitch that remains released through debounce clears the unused edge. The value is measured with `micros()` and printed to one decimal millisecond in MANUAL mode; TEST rows use `-`. MANUAL transmits at the debounced press, so the measurement includes debounce and the pre-transmit EEPROM save, not the user's hold time.

Estimate end-to-end time as **PressToTx + alert airtime + RxToDisplay**. Alert airtime is about 51 ms by calculation for this packet and radio configuration; it is not a measured value. ACK airtime is included in `RxToDisplay_ms`.

## Calibration procedure (brief Section 6 mapping)

1. **Timer check:** run `CAL` (for example `CAL 10 5`) and compare the displayed start/end times and intervals with a stopwatch.
2. **Count check:** issue `STATUS`, perform a known number of real-zone presses, issue `STATUS` again, and compare the counter difference to a manual count.
3. **Walk test:** issue `WALK` in a clear path, then repeat with a wall between the units. Compare ok/fail, RSSI, and SNR rows.
4. **Close-range check:** place the units close together with antennas attached, then perform 25 MANUAL presses and check received/on-time counts and latency.
5. **Battery check:** issue `BATT`; compare its voltage with a multimeter and verify the warning threshold with a safe, controlled supply.

## Calibration tools

Save the serial monitor output to a text file with your terminal's save-log feature (for example, PuTTY or Tera Term), or use PlatformIO's `log2file` monitor filter. Captures may contain both badge and gateway output. Run these commands from the project folder in PowerShell:

```powershell
python tools/parse_serial_log.py timer badge_cal.txt -o out/timer_check.csv
python tools/parse_serial_log.py close badge_cal.txt -o out/close_range.csv
python tools/parse_serial_log.py walk --manifest walk_manifest.csv -o out/walk_raw.csv
python tools/parse_serial_log.py press badge.txt gateway.txt -o out/press_display.csv
python tools/parse_serial_log.py master badge.txt gateway.txt -o out/master.csv
python tools/parse_serial_log.py status badge.txt gateway.txt
```

The `walk_manifest.csv` columns are `file,condition,step,distance_m`; each file is one step and `condition` is `Clear` or `Wall`. Timer and close modes use the latest `CAL` run by default; `--run N` selects a run by its order in the capture. The firmware does not print an explicit CAL run-end marker, so the parser can check row structure but cannot prove that a well-formed run was complete. A malformed row in the latest run causes an error; the parser never silently falls back to an older run. Press mode rejects repeated zone/trial keys in separate capture files, since those indicate overlapping sessions.

Master mode takes the badge capture first and receiver capture second. It joins study rows by zone and trial, ignores calibration zone 0, and writes `Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB`. RSSI and SNR come from the receiver capture. If `Received` is 0, latency, RSSI and SNR are written as `-`. Unmatched badge or receiver rows are reported and retained in the output; duplicate zone/trial rows are reported and make the command fail because their pairing is ambiguous.

Paste each generated CSV's **data rows without its header row** into the matching workbook raw-data area:

| CSV | Workbook sheet and starting cell |
|---|---|
| `timer_check.csv` | `Timer_Check` A7 |
| `close_range.csv` | `Close_Range` A7 |
| `walk_raw.csv` | `Walk_Raw` A7 |
| `press_display.csv` | `Press_Display` A7 |

The parser uses only Python 3's standard library. It writes UTF-8 CSV without a BOM and reports skipped malformed rows and unmatched trials to standard error. It parses saved text captures; it does not verify radio or hardware behavior.

## Press-to-display bench procedure

At close range, record 25 MANUAL presses and the associated badge and gateway rows. Record one slow-motion phone video that shows the badge LED and gateway LCD change together. Compare the video interval with `PressToTx_ms + about 51 ms alert airtime + RxToDisplay_ms`. The video is a visual cross-check; the 51 ms term remains calculated, not measured.

## Build verification

Final compile command:

```powershell
python -m platformio run -e badge -e badge_oldboot -e gateway -e gateway_oldboot -e bringup_i2c -e bringup_lcd_buzzer -e bringup_badge_io -e bringup_radio_tx -e bringup_radio_rx -e bringup_regversion
```

Result: all ten environments succeeded after the diagnostic was added. The current RAM and flash/program sizes are:

| Environment | RAM / flash (bytes) |
|---|---:|
| `badge` | 425 / 14,022 |
| `badge_oldboot` | 425 / 14,022 |
| `gateway` | 629 / 11,004 |
| `gateway_oldboot` | 629 / 11,004 |
| `bringup_i2c` | 404 / 3,700 |
| `bringup_lcd_buzzer` | 255 / 3,396 |
| `bringup_badge_io` | 204 / 4,174 |
| `bringup_radio_tx` | 322 / 5,976 |
| `bringup_radio_rx` | 312 / 5,752 |
| `bringup_regversion` | 246 / 3,246 |

All C++ source and header files were reformatted with one statement per line, braces on control-flow blocks, lines under 100 characters, and a short comment on each function. The format-only pass did not change measured RAM or flash usage.

Run the host protocol tests from the project folder with `test\run_host_test.ps1`. The script compiles with `g++ -std=c++11 -Wall -Wextra` and runs the resulting executable. No radio, LCD, buzzer, button, battery, or timing behavior has been hardware-tested.

Run the source-level behavior diagnostics with `test\run_badge_diagnostics.ps1`. It compiles `src/badge/main.cpp` into a host harness and supplies controllable clock, button, serial, radio, and EEPROM interfaces. This exercises firmware code; it is not a hardware emulator.

## Bring-up order and hardware checklist

1. Run `bringup_i2c`; confirm the LCD backpack responds at `0x27` (or identify a different address before changing the configured address).
2. Run `bringup_lcd_buzzer`; confirm LCD text and a 200 ms buzzer beep every two seconds.
3. Run `bringup_badge_io`; confirm button state, LED toggle, and battery reading.
4. Run `bringup_radio_rx` and `bringup_radio_tx` on separate units; check packet text, RSSI/SNR, and PONG replies.
5. Run `bringup_regversion`; it resets the radio, performs SPI-only version and sync-word register checks at 1 MHz and 250 kHz, and reports failure counts. It does not transmit.
6. Install the badge and gateway firmware and check one manual alert, matching ACK, LCD update, buzzer, and both CSV streams.

Before power-up, check: antenna attached; SX1278 powered at 3.3 V; common ground; level shifter on Nano D9/D10/D11/D13 radio signals; direct D3 DIO0 and D12 MISO; no 5 V radio input; correct button pull-up wiring; LED series resistor; battery divider orientation and values; LCD address and A4/A5 wiring; buzzer polarity; and serial monitor at 57600 baud.

## Assumptions

- The requested `/reference` folder was absent from this new workspace, so the client brief PDF (including the original Section 6 wording) and old Nano proof-of-concept could not be read. This implementation follows the pasted requirements and does not modify the separate `KongHua` folder.
- CAL and WALK sequences use a fresh in-RAM sequence from 001 for each command and stop at 250, matching the packet sequence range. They do not alter real-zone counters or the EEPROM trial log.
- If a test block encounters a full real zone, the existing counter is left at 250 and the firmware refuses further sends for that zone.
- The battery divider is connected from the battery source to A0 through R1, then from A0 to ground through R2, with equal 100 kΩ defaults.
- Run the plain C++ protocol tests with `test\run_host_test.ps1` from the project folder.
- Radio reception, ACK delivery, latency accuracy, LCD response time, button debounce, buzzer timing, and voltage measurement require hardware and remain unverified here.

## Code changes and reasons

This section describes the source-level fixes and diagnostics added after the
Nano firmware integration review. The changes preserve the packet layouts,
CSV columns, EEPROM record format, 250-trial limit, no-retry policy, and
latency timing points.

- **START and TEST mode:** the original diagnostic only checked the first
  post-block alert and missed that the button had started another TEST block.
  The corrected diagnostic releases that one press, advances simulated time by
  at least 13 minutes without another press, and checks total transmissions,
  mode, and block state. Before the fix, each of completion, `STOP` during a
  pending ACK, and short-press abort produced 25 alerts after the post-block
  press, with `modeTest=1`. The firmware now saves the boot-selected mode and
  restores it after normal or timeout completion, `STOP` (including while an
  ACK is pending), and short-press abort. After the fix, each path produced
  exactly one alert, with `modeTest=0`, no active block, and `IDLE`. The abort
  press itself did not send an alert. Separate diagnostics confirm that a
  badge booted in TEST mode stays in TEST after completion, STOP, or abort.
- **WALK sequence limit:** when the next zone-0 trial finds sequence 250
  already used, it now clears `walkMode` before returning to `IDLE`. This
  allows a later MANUAL press to use the study row path and EEPROM log instead
  of being treated as WALK output.
- **Pending CAL/WALK result after STOP:** each started trial now records
  whether its output is a study, CAL, or WALK row. `finishTrial()` uses that
  saved per-trial type. This matters because `STOP` clears the run flags while
  an ACK may still be pending; the result keeps its original format, and the
  cleared flags prevent another CAL/WALK trial from being scheduled.
- **PressToTx edge timing:** the first raw edge is latched for the current
  press and later bounce edges do not replace it. If a contact glitch releases
  and remains released through the debounce interval, its unused timestamp is
  cleared. This keeps the measurement anchored to the first press edge while
  avoiding a stale edge on the next press.
- **Badge diagnostics:** `test/host_test_badge_diagnostics.cpp` includes and
  executes `src/badge/main.cpp` with controllable host clock, button, serial,
  radio, and EEPROM stubs. These are source-level regressions, not a simulated
  hardware link.
- **Radio register diagnostic:** `bringup_regversion` resets the radio, enters
  LoRa sleep mode, reads version register `0x42` 1,000 times, and alternates
  sync-word register `0x39` writes/readbacks 1,000 times at both 1 MHz and
  250 kHz SPI. It restores the configured sync word, prints failure counts,
  and never transmits. A build does not prove the checks pass on a physical
  radio.
- **Verification results:** the source-level diagnostics passed all four
  groups; the protocol test passed 4,048 checks; all six parser tests passed;
  the consistency checker passed 8/8 checks; and all ten PlatformIO
  environments built. These results establish host behavior and compilation
  only. They do not establish hardware operation.
