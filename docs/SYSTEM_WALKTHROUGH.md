# System walkthrough and integration check

This is a source-level walkthrough of the Nano repository plus host/build checks run on 2026-12-22. Firmware behavior claims below have source locations and a short source quote. Compiling and synthetic capture replay do not verify the radios, electrical wiring, LCD, buzzer, enclosure, or campus performance.

## DISAGREEMENTS

1. **The gateway ACK is not globally before every LCD or serial operation.** Its `loop()` calls `serviceDisplay(now)` and `serviceCommand()` before `LoRa.parsePacket()` (`src/gateway/main.cpp:158-160`: `serviceDisplay(now);`, `serviceCommand();`, then `LoRa.parsePacket()`). A due LCD page or an incoming `STATUS` command can therefore cause LCD/serial work before this iteration parses an alert. Once an alert has passed `parseAlert()`, the alert handler does call `LoRa.endPacket()` for the ACK before `showAlertPage()`, the buzzer write, and the alert CSV (`src/gateway/main.cpp:178-207`: `LoRa.endPacket();` precedes `showAlertPage();` and `digitalWrite(...)`). The claim is accurate only for those per-alert side effects, not the whole gateway loop.
2. **MANUAL and TEST button timing differ by design.** The raw press edge sets `firstEdgeMicros` (`src/badge/main.cpp:695-703`); after the 30 ms stable LOW debounce, MANUAL calls `beginTrial(zone, true)` without waiting for release (`:705-714`). The metric ends immediately before `LoRa.beginPacket()` (`src/badge/main.cpp:327-338`), so it includes debounce and pre-transmit EEPROM work but excludes the user's hold time. TEST still starts or aborts blocks on short release and advances the zone on a long press (`src/badge/main.cpp:714-759`).
3. **TEST mode intentionally starts a block per short press.** One debounced short press released in TEST mode activates a block and sets `state = TEST_GAP` (`src/badge/main.cpp:714-748`); the state machine starts trials on its 30 s schedule (`src/badge/main.cpp:851-858`). One press starts 25 transmissions, unchanged by the MANUAL press timing update.
4. **A 3 dBi antenna, power topology, working unit handoff, photos, and measured campus results are not established by firmware or builds.** The brief lists the antenna and power parts on PDF pages 2-3; neither C++ source nor a successful build can verify physical parts or measurements. These items are marked HARDWARE-UNVERIFIED or pending below.

## A1. Repository map

| Path | Role and evidence |
|---|---|
| `.gitignore` | Excludes `.pio/`, editor files, host executable, and Python cache (`.gitignore:1-5`). |
| `README.md` | Wiring, operation, commands, measurements, workbook use, and build instructions (`README.md:1-10, 18-50, 93-180`). |
| `AUDIT.md` | Earlier source audit and findings; useful navigation, but this document rechecks claims against current source (`AUDIT.md:1-10`). |
| `platformio.ini` | Nine PlatformIO environments, board variants, source filters, and pinned LoRa/LCD dependencies (`platformio.ini:1-40`). |
| `include/config.h` | Shared pin, radio, protocol, timing, format, and EEPROM constants (`include/config.h:5-127`). |
| `include/protocol.h` | Fixed-size alert/ACK encoding and parsing; latency, SNR, time and LCD line formatting (`include/protocol.h:8-230`). |
| `include/radio.h` | The shared `radioBegin()` applies radio configuration (`include/radio.h:6-18`). |
| `src/badge/main.cpp` | Badge state machine, serial command processor, measurements and EEPROM ring log (`src/badge/main.cpp:11-54, 301-343, 345-427, 430-517, 542-665`). |
| `src/gateway/main.cpp` | Polling receiver, ACK, two LCD pages, buzzer, gateway counts and serial output (`src/gateway/main.cpp:26-90, 151-232`). |
| `src/bringup_i2c/main.cpp` | One-pass I2C address scanner (`src/bringup_i2c/main.cpp:5-21`). |
| `src/bringup_lcd_buzzer/main.cpp` | LCD text and periodic buzzer check (`src/bringup_lcd_buzzer/main.cpp:8-30`). |
| `src/bringup_badge_io/main.cpp` | Button, LED, and divider/bandgap sample check (`src/bringup_badge_io/main.cpp:3-34`). |
| `src/bringup_radio_tx/main.cpp` | Periodic PING and bounded PONG listening check (`src/bringup_radio_tx/main.cpp:8-49`). |
| `src/bringup_radio_rx/main.cpp` | Packet display and PONG reply check (`src/bringup_radio_rx/main.cpp:4-36`). |
| `src/bringup_regversion/main.cpp` | Reset-first, non-transmitting SPI version and sync-register check at two clock rates. |
| `test/host_test_protocol.cpp` | Host tests for protocol builders/parsers and formatters (test source is in this file; runner is below). |
| `test/host_test_badge_diagnostics.cpp` | Host diagnostics include and call the actual badge `main.cpp` against controllable button, clock, serial, radio, and EEPROM stubs. |
| `test/run_host_test.ps1` | Builds and executes the host test with g++ (`test/run_host_test.ps1:1-13`). |
| `test/run_badge_diagnostics.ps1` | Builds and executes four real-source diagnostic groups. |
| `tools/parse_serial_log.py` | Converts saved serial captures into the four raw-data CSV schemas and prints status lines. |
| `tools/test_parse_serial_log.py` | Six unittest cases for parser modes, CRLF/BOM, truncation, no-data exit and unmatched trials. |
| `tools/fixtures/` | Small parser fixtures, including CRLF/BOM and a WALK line interrupted by reset text. |
| `tools/*_sample.csv` | Existing sample CSV outputs for the parser modes; retained as pre-existing files under the no-edit rule. |
| `tools/__init__.py` | Makes unittest discover the tests under `tools/`. |
| `tools/consistency_check.py` | New source/parser/README/workbook consistency checks C1-C8. |
| `tools/lora_airtime.py` | New reproducible Semtech airtime calculation for 17-byte alert and 8-byte ACK. |
| `tools/e2e_rehearsal.py`, `tools/fixtures_e2e/` | New deterministic E1 synthetic captures, parser outputs and a copy of the workbook populated with those outputs. |
| `tools/hostsim/` | Host controls for syntax compilation and source-level badge diagnostics; this is not a hardware emulator. |
| `docs/SYSTEM_WALKTHROUGH.md`, `docs/TRACEABILITY.csv`, `docs/DEBUG_PLAYBOOK.md` | New evidence walkthrough, requirement matrix and debugging guide. |
| `docs/Calibration_Log_Template.xlsx` | Supplied workbook; contains Cover, Summary, Criteria, and raw/check sheets (workbook sheet list read with openpyxl). |
| `docs/lora_badge_wiring.html` | Supplied wiring diagram and power/shifter descriptions; its JS includes `D9`, `RST`, etc. (`docs/lora_badge_wiring.html:114,118,130-134,162-185`). |
| `reference/Engineer_Project_Brief.pdf` | Supplied four-page project brief; Section 2 requirements are on PDF page 2, radio/data/calibration on pages 3-4, and study plan on page 4. |

The supplied workbook, HTML wiring guide, and brief are present as untracked inputs in this checkout. They were read but are not included in the new-file commit.

## A2. Build map

`platformio.ini:4-11` selects Arduino on `atmelavr`, default `nanoatmega328new`, and dependencies `sandeepmistry/LoRa@0.8.0` and `marcoschwartz/LiquidCrystal_I2C@1.1.4`. The `atmelavr` platform itself is not pinned. The run below resolved PlatformIO Atmel AVR 5.3.0 and Arduino AVR framework 5.4.0. `badge_oldboot` and `gateway_oldboot` inherit their base filters and change board to `nanoatmega328` (`platformio.ini:16-25`); the six bring-up environments each select their same-named folder (`platformio.ini:27-45`).

Command run: `py -m platformio run -e badge -e badge_oldboot -e gateway -e gateway_oldboot -e bringup_i2c -e bringup_lcd_buzzer -e bringup_badge_io -e bringup_radio_tx -e bringup_radio_rx -e bringup_regversion`.

| Environment | Source folder from filter | Result | RAM / flash bytes from real output |
|---|---|---:|---:|
| `badge` | `src/badge/` (`platformio.ini:13-14`) | SUCCESS | 425 / 14,022 |
| `badge_oldboot` | inherited badge filter (`platformio.ini:16-18`) | SUCCESS | 425 / 14,022 |
| `gateway` | `src/gateway/` (`platformio.ini:20-21`) | SUCCESS | 629 / 11,004 |
| `gateway_oldboot` | inherited gateway filter (`platformio.ini:23-25`) | SUCCESS | 629 / 11,004 |
| `bringup_i2c` | `src/bringup_i2c/` (`platformio.ini:27-28`) | SUCCESS | 404 / 3,700 |
| `bringup_lcd_buzzer` | `src/bringup_lcd_buzzer/` (`platformio.ini:30-31`) | SUCCESS | 255 / 3,396 |
| `bringup_badge_io` | `src/bringup_badge_io/` (`platformio.ini:33-34`) | SUCCESS | 204 / 4,174 |
| `bringup_radio_tx` | `src/bringup_radio_tx/` (`platformio.ini:36-37`) | SUCCESS | 322 / 5,976 |
| `bringup_radio_rx` | `src/bringup_radio_rx/` (`platformio.ini:39-40`) | SUCCESS | 312 / 5,752 |
| `bringup_regversion` | `src/bringup_regversion/` (`platformio.ini:42-43`) | SUCCESS | 246 / 3,246 |

These are compile/link/size results only. They do not show the radio or attached hardware working.

Compared with the previous application build, the badge increased by 3 RAM
bytes (422 to 425) and 252 flash bytes (13,770 to 14,022) from the per-trial
output mode and first-press-edge state. The five existing bring-up and gateway
sizes remained unchanged; `bringup_regversion` is a new environment.

## A3. Hardware map

The configured values are in `include/config.h:5-16`; the matching names and wiring descriptions are in `README.md:24-50`. `include/radio.h:7-8` passes NSS, reset and DIO0 to the LoRa library and selects the Nano hardware SPI clock. MOSI/MISO/SCK are the standard hardware SPI pins, represented by D11/D12/D13 constants (`include/config.h:9-13`).

| Unit | Nano pin | Firmware constant / function | Handoff/README connection | Electrical path stated in README |
|---|---|---|---|---|
| Badge | D2 | `BUTTON_PIN=2`; `INPUT_PULLUP` (`config.h:5`, `badge:816`) | Button | Direct to GND, active low |
| Both | D3 | `LORA_DIO0_PIN=3` (`config.h:6`) | SX1278 DIO0 | Direct radio output |
| Badge | D4 | `STATUS_LED_PIN=4` (`config.h:7`) | Status LED | Direct through series resistor |
| Gateway | D5 | `BUZZER_PIN=5` (`config.h:8`) | Buzzer | Direct logic to driver/input; README says HIGH sounds |
| Both | D9 | `LORA_RESET_PIN=9` (`config.h:9`) | SX1278 RESET | Level shifter |
| Both | D10 | `LORA_NSS_PIN=10` (`config.h:10`) | SX1278 NSS/CS | Level shifter |
| Both | D11 | `LORA_MOSI_PIN=11` (`config.h:12`) | SX1278 MOSI | Level shifter |
| Both | D12 | `LORA_MISO_PIN=12` (`config.h:11`) | SX1278 MISO | Direct radio output |
| Both | D13 | `LORA_SCK_PIN=13` (`config.h:13`) | SX1278 SCK | Level shifter |
| Badge | A0 / D14 | `BATTERY_PIN=14` (`config.h:16`) | Divider midpoint | Direct to Nano ADC |
| Gateway | A4 / D18 | `I2C_SDA_PIN=18` (`config.h:14`) | LCD SDA | I2C |
| Gateway | A5 / D19 | `I2C_SCL_PIN=19` (`config.h:15`) | LCD SCL | I2C |

No configured external pin is assigned twice within either unit. The two Nanos separately use D3/D9-D13 for their respective radio connections. D13 may also connect to the Nano board's built-in LED depending on the board; that board-level loading is not represented by a second project constant. The project prose identifies only D9, D10, D11 and D13 as level-shifted radio outputs (`README.md:18,29-33,43-47`). The brief asks to confirm D3/D12 level shifting; README/wiring guide use direct input connections, but this needs electrical verification (PDF p. 3; `README.md:27,32,42,46`; wiring guide text around line 133). The 433 MHz antenna gain, supply voltages, module currents, and actual grounds are HARDWARE-UNVERIFIED.

## A4. End-to-end data path

1. **Raw button edge.** `serviceButton()` samples D2 and timestamps the first raw LOW edge (`src/badge/main.cpp:692-703`: `firstEdgeMicros = micros();`).
2. **Debounce and action.** Stable changes wait for `DEBOUNCE_MS` (`src/badge/main.cpp:705-710`: `(uint32_t)(now - rawEdgeAt) >= DEBOUNCE_MS`). In MANUAL/IDLE, the stable LOW transition immediately calls `beginTrial(zone, true)` (`:711-716`). In TEST, a short press is still acted on at debounced release and starts the 25-trial scheduler (`:714-748`).
3. **Persist real-zone send count.** For zone > 0, `beginTrial()` increments `store.sent[z]` and calls `saveHeader()` before transmission (`src/badge/main.cpp:307-318`: `store.sent[z] = count; saveHeader();`). Zone 0 takes the separate RAM sequence path (`:319-325`).
4. **Build and transmit alert.** `Protocol::buildAlert()` writes `TEST|Z#|ID##|#seq` at `include/protocol.h:10-33`; `beginTrial()` calls it and then `LoRa.beginPacket()/print()/endPacket()` (`src/badge/main.cpp:327-338`). No retry path exists in `beginTrial()`; it sends once and enters `WAIT_ACK` (`:331-338`).
5. **Radio configuration.** `radioBegin()` sets frequency, power, SF, bandwidth, CR, sync word and CRC (`include/radio.h:6-18`); settings are in `include/config.h:20-26`.
6. **Gateway poll and validation.** `gateway::loop()` services timers/serial before `LoRa.parsePacket()` (`src/gateway/main.cpp:153-160`), reads bytes and radio metrics (`:164-175`), then calls `Protocol::parseAlert()` (`:176-180`). Invalid packets increment `badPackets` and return before alert ACK/row (`:178-180`).
7. **ACK transmission.** A valid alert builds `ACK|#seq`, transmits it with `LoRa.endPacket()`, and only then records duplicate/count state (`src/gateway/main.cpp:182-191`).
8. **Gateway display and row.** After ACK transmission it stores this packet's identity and metrics, calls `showAlertPage()`, starts LCD/buzzer deadlines, then prints the gateway row (`src/gateway/main.cpp:192-207`). The printed gateway header is at `:95`; row fields are emitted at `:207-231`.
9. **Badge ACK matching and latency.** While in `WAIT_ACK`, `serviceRadio()` parses ACK and requires `ackSeq == activeSeq` plus elapsed time `<= ACK_TIMEOUT_MS` (`src/badge/main.cpp:430-447`). It takes `t1` immediately after `parsePacket()` finds a packet (`:434-437`) and computes latency as unsigned `t1-t0` (`:345-349`). No ACK leads to one timeout result, not a retry (`:484-517`).
10. **Badge counters, CSV and EEPROM result.** On success, received count is saved before printing (`src/badge/main.cpp:347-353`). `finishTrial()` prints CAL, WALK or live badge rows according to mode and calls `appendLog()` only for real-zone non-CAL/non-WALK rows (`:364-427`). `appendLog()` writes the 12-byte record and saves log metadata (`:228-252`).
11. **Serial capture.** The firmware emits CSV text to `Serial` at 57600 baud (`include/config.h:121`; badge header `src/badge/main.cpp:178-180`, gateway header `src/gateway/main.cpp:93-95`). It does not write a PC capture file; a terminal/monitor log function must save it (`README.md:145-146`).
12. **Parser and workbook.** The saved text is consumed by `tools/parse_serial_log.py` modes `timer`, `close`, `walk`, `press`, and `status`. Its outputs are pasted without headers into workbook sheets at A7 (`README.md:147-166`; workbook paste ranges checked by C3). `Summary` cells refer to the manual/raw sheets (`docs/Calibration_Log_Template.xlsx`, `Summary!D6:D11` formulas); summary calculations need spreadsheet recalculation.

## A5. Badge state machine and buttons

The enum and initial state are `RunState { IDLE, WAIT_ACK, TEST_GAP, BLOCK_DONE, CAL_GAP, WALK_GAP }` and `state = IDLE` (`src/badge/main.cpp:31-32`). State transitions follow the code paths below. `bootModeTest` stores the boot-selected mode; a serial `START` block restores it on completion, timeout completion, STOP, or short-press abort (`src/badge/main.cpp:29,460-464,497-501,607-616,750-758,846-851`).

| From / trigger | Next state and action | Evidence |
|---|---|---|
| `IDLE`, MANUAL stable LOW after debounce | `beginTrial()` then `WAIT_ACK`; release debounce rearms another press | `src/badge/main.cpp:705-716,327-338` (`beginTrial(zone, true)`, `state = WAIT_ACK`) |
| `IDLE`, TEST short release or `START` command | `TEST_GAP`, block active, first scheduled start now | `src/badge/main.cpp:740-744,593-600` (`state = TEST_GAP`) |
| Due `TEST_GAP`, block active | `beginTrial()` → `WAIT_ACK` | `src/badge/main.cpp:851-858,327-338` |
| `TEST_GAP`, short release / STOP | clear block and return `IDLE` | `src/badge/main.cpp:726-730,601-610` |
| `WAIT_ACK`, valid ACK, ordinary TEST trial | `TEST_GAP`, next scheduled start is previous start + 30 s | `src/badge/main.cpp:447-466` (`scheduledStart += TEST_INTERVAL_MS`) |
| `WAIT_ACK`, valid ACK or timeout, 25th TEST trial | `BLOCK_DONE`, own 3 s deadline/flag set | `src/badge/main.cpp:454-463,490-499` |
| `BLOCK_DONE`, own deadline reached | clear `blockDoneActive`, LED off, `IDLE` | `src/badge/main.cpp:870-875` |
| `WAIT_ACK`, CAL result, more trials | `CAL_GAP`; final trial returns/keeps `IDLE` and clears `calMode` | `src/badge/main.cpp:468-476,504-511` |
| Due `CAL_GAP`, trials remain | zone 0 `beginTrial()` → `WAIT_ACK`; none remain → `IDLE` | `src/badge/main.cpp:859-865` |
| `IDLE`, `CAL` command | sets `calMode`, resets zone-0 sequence, enters `CAL_GAP` | `src/badge/main.cpp:628-647` |
| `IDLE`, `WALK` command | sets `walkMode`, resets zone-0 sequence, enters `WALK_GAP` | `src/badge/main.cpp:651-658` |
| Due `WALK_GAP` | zone-0 `beginTrial()` → `WAIT_ACK` | `src/badge/main.cpp:866-868,319-338` |
| `WAIT_ACK`, WALK result | `WALK_GAP`, next start scheduled +2 s | `src/badge/main.cpp:477-480,512-515` |
| `WALK_GAP`, short release / STOP | clear walk mode and return `IDLE` (STOP leaves an in-flight ACK wait to finish) | `src/badge/main.cpp:732-736,601-610` |
| Any zone-0 send when sequence is full | `beginTrial()` sets `IDLE` and reports full sequence | `src/badge/main.cpp:319-325` |

| State when button is used | Short action | Long action |
|---|---|---|
| `IDLE`, `modeTest == 0` | Start one manual trial on stable LOW after debounce (`src/badge/main.cpp:705-716`) | No zone change; select with `ZONE n` |
| `IDLE`, `modeTest != 0` | Start TEST block (`:740-744`) | Advance/save zone (`:749-757`) |
| `WAIT_ACK` | Suppressed/ignored through debounced release (`:701,714-724`) | Ignored in TEST; MANUAL long press has no zone action (`:754-759`) |
| `TEST_GAP` | Abort block to IDLE (`:726-730`) | Advance/save zone; block remains active (`:749-757`) |
| `BLOCK_DONE` | No short-press branch matches, so no state action (`:722-745`) | Advance/save zone; deadline still controls block exit (`:749-757,870-875`) |
| `CAL_GAP` | No short-press state branch matches (`:722-745`) | Advance/save selected real zone; CAL continues on zone 0 (`:749-757,859-862`) |
| `WALK_GAP` | Stop WALK (`:732-736`) | Advance/save selected real zone; WALK continues on zone 0 (`:749-757,866-868`) |

Each valid TEST trial is one transmission, with no firmware resend loop (`src/badge/main.cpp:331-338,430-517`). One TEST start action can schedule 25 separate transmissions (`TEST_TRIALS=25`, `include/config.h:35`). The study order and daily times are not enforced in firmware: operator commands set zone and start each block (`src/badge/main.cpp:552-600`; brief PDF p. 4). Zone-0 CAL/WALK sequence is RAM-only and reset at each command (`src/badge/main.cpp:34,638-655`).

## A6. Gateway receive, ACK, display and buzzer

At loop entry the gateway expires the buzzer, services the LCD timer, processes complete serial commands, then calls `LoRa.parsePacket()` (`src/gateway/main.cpp:152-160`). A valid packet is parsed before ACK construction (`:178-183`). The ACK transmit is at `:184-186`; alert-specific LCD, buzzer and result row follow at `:192-231`. This preserves ACK-before-alert-display/alert-row ordering, with the pre-parse service exception documented above.

`serviceDisplay()` checks the 12 s hold expiry before the 3 s page deadline (`src/gateway/main.cpp:74-89`). Hold expiry calls `writeReady()` and clears `lcdActive` (`:75-79`); otherwise it toggles alert/signal page and advances `lcdPageAt` by `LCD_PAGE_MS` (`:81-89`). A valid alert displays page 1 immediately and sets page/hold deadlines from `displayStarted` (`:198-203`). A new valid alert sets `showingSignalPage=false` before `showAlertPage()` (`:192-203`). The LCD text routines are at `:26-72`; RSSI/SNR lines are formatted using `Protocol::formatRssiLine` and `formatSnrLine` (`:61-71`).

The alert buzzer goes HIGH and uses 100 ms for zone 0 or 1000 ms for real zones (`include/config.h:91-92`; `src/gateway/main.cpp:204-206`). It is serviced non-blockingly by a `millis()` deadline in the loop (`src/gateway/main.cpp:153-157`). The `BUZZ` command sets HIGH for the regular alert interval (`:134-137`). Gateway counts and duplicate history are volatile globals (`:11-15`) and increment for each syntactically valid alert (`:187-191`).

## A7. Timing budget and airtime

The theoretical calculation is in `tools/lora_airtime.py`. It uses the Semtech LoRa payload-symbol formula, SF=7, BW=125 kHz, coding rate 4/5 (`CR=1` in the formula), 8-symbol preamble, CRC on, explicit header, and low-data-rate optimization off. The script output was:

```text
alert: 17 bytes, 51.456 ms
ACK: 8 bytes, 36.096 ms
```

Thus the handoff estimates “about 51 ms” and “36 ms” are correct when rounded to whole milliseconds. These are calculated airtimes, not measurements. Parameters come from `include/config.h:20-26` and `include/radio.h:12-17`; payload lengths come from `include/config.h:116-117` and `include/protocol.h:10-33,57-71`.

| Component | Evidence and scope |
|---|---|
| Button debounce | `DEBOUNCE_MS=30` (`include/config.h:41`); `serviceButton()` waits for stable raw state (`src/badge/main.cpp:705-710`). User button hold time is additional to this. |
| Real-zone EEPROM sent-count update | `saveHeader()` executes before send (`src/badge/main.cpp:307-318,66-72`). Duration depends on EEPROM hardware and is not measured here. |
| Alert airtime | Calculated 51.456 ms for 17-byte payload; `LoRa.endPacket()` transmits once (`src/badge/main.cpp:327-338`). |
| Gateway packet handling | Packet read/parse and ACK construction are in `src/gateway/main.cpp:160-186`; no separate processing-time field exists. |
| ACK airtime | Calculated 36.096 ms for 8-byte payload; gateway calls `LoRa.endPacket()` before display (`src/gateway/main.cpp:182-198`). |
| Badge response latency | `t0` is sampled just before `LoRa.beginPacket()` (`src/badge/main.cpp:329-333`), while `t1` is sampled on receipt before ACK parsing (`:434-447`). Stored latency includes alert send, gateway work, ACK send and badge poll/receive timing, quantized by `millis()`. |
| Gateway LCD update | `RxToDisplay_ms` ends after `showAlertPage()` (`src/gateway/main.cpp:198-200`). It starts at `tRx` after a packet is returned (`:160-165`), so it includes ACK airtime and gateway code up through page 1. LCD/I2C duration is hardware-unverified. |
| Page hold | 3000 ms page period and 12000 ms hold (`include/config.h:89-90`); deadline service uses `millis()` and no blocking delay (`src/gateway/main.cpp:74-89`). |

`PressToTx_ms + alert airtime + RxToDisplay_ms` is the README's estimated raw-button-edge-to-page-1 path (`README.md:133`). `PressToTx_ms` includes debounce and EEPROM work but excludes hold time; loop scheduling jitter can still affect it. Alert airtime is modeled, and the measured `RxToDisplay_ms` includes ACK airtime. No numeric upper bound for EEPROM or I2C execution is established by source.

## A8. Data model

| Value | Unit / representation and source | Destination |
|---|---|---|
| Zone | Badge label `Zone n`; gateway label `Zone n`; `0` is CAL/WALK (`src/badge/main.cpp:185-188,364-365`; `src/gateway/main.cpp:209-214`) | Badge live row, gateway row, parser outputs |
| Trial / sequence | 1–250; real-zone row uses persisted sent count, zone 0 uses RAM `activeSeq` (`src/badge/main.cpp:315-325,364-365`; `include/config.h:32-35`) | Packets, serial rows, real-zone EEPROM record |
| Device ID | Two decimal digits; default `DEVICE_ID=1` (`include/config.h:27`; `include/protocol.h:25-31`) | Alert packet, gateway row/LCD (`src/gateway/main.cpp:218-221,40-59`) |
| TimeSent | `hh:mm:ss` from software clock; calculated from `clockSetSeconds`, `clockSetAt`, and `t0` (`src/badge/main.cpp:96-100,360-363`) | Badge live row and 3-byte EEPROM time-of-day |
| StartMs / EndMs | Unsigned millisecond timestamps `t0`/`t1` for CAL (`src/badge/main.cpp:367-373`) | CAL serial/parser, `Timer_Check` or `Close_Range` |
| Latency_s | `t1-t0` milliseconds converted to three decimal seconds; absent ACK emits `-` (`src/badge/main.cpp:345-359,373-380`; `include/protocol.h:88-104`) | Badge/CAL serial and EEPROM ms (`0xFFFF` when missing; `src/badge/main.cpp:236`) |
| Received | `1` for matching timely ACK, otherwise `0`; timeout path calls `finishTrial(false,...)` (`src/badge/main.cpp:447-450,484-487`) | Badge/CAL rows, EEPROM flag, received counts |
| OnTime | `1` when latency `<= 3000 ms`, otherwise `0` (`include/config.h:40`; `src/badge/main.cpp:347-350`) | Badge row and EEPROM flag |
| RSSI | Signed dBm from `LoRa.packetRssi()` on received packet (`src/badge/main.cpp:448`; gateway `:174`) | Badge/gateway rows; EEPROM `int16_t` |
| SNR | Quarter-dB signed byte converted from `packetSnr()`; formatted to two decimals (`src/badge/main.cpp:449`; `include/protocol.h:141-158,105-122`) | Rows and EEPROM `int8_t` quarter-dB |
| PressToTx_ms | One decimal ms from first raw edge to just before `beginPacket()`; TEST/DUMP rows use `-` (`src/badge/main.cpp:334,183-225,418-419`) | Badge row and `Press_Display` parser output; not in EEPROM |
| GwUptimeMs | `millis()` at gateway serial-row emission (`src/gateway/main.cpp:207`) | Gateway raw serial only |
| Duplicate | `1` if same previous ID/sequence for that zone, else `0` (`src/gateway/main.cpp:13-15,187-190,227`) | Gateway raw serial; not persisted |
| RxToDisplay_ms | Microseconds from post-parse `tRx` to after page-1 call, rendered to 0.1 ms (`src/gateway/main.cpp:164,198-200,229-231`) | Gateway raw serial and `Press_Display` parser output |
| Gateway zone counts / badPackets | Volatile 16-bit counters incremented for valid alert / invalid packet (`src/gateway/main.cpp:11-12,178-180,187-191`) | Gateway STATUS only |
| Badge sent/received counts | 8-bit arrays per zone in packed `StoreHeader`; sent before send, received after ACK (`src/badge/main.cpp:11-13,307-318,347-353`) | EEPROM, badge STATUS |
| Battery voltage | Millivolts internally; BATT and STATUS display V with 3 decimals (`src/badge/main.cpp:112-116,145-164,167-176,532-534`) | Badge serial only; workbook `Battery_Check` is manual entry |
| WALK uptime / result | `millis()`, `ok` or `fail`; RSSI/SNR are `-` on failure (`src/badge/main.cpp:398-416`) | WALK serial, parser and `Walk_Raw` |
| Free RAM | Byte estimate returned by `freeRam()` (`src/badge/main.cpp:118-122,538-539`) | Badge STATUS only |

The gateway `RxToDisplay_ms` printer divides the fractional microseconds by 100 and does not zero-pad that one decimal digit (`src/gateway/main.cpp:229-231`); the value is an approximate tenths-of-a-millisecond display, not an integer microsecond value.

## A9. Persistence

The badge packs `StoreHeader` and a 12-byte `BackupRecord`; compile-time assertions check record size and total EEPROM allocation (`src/badge/main.cpp:11-26`). Format version 2 reserves two 16-byte header copies at 0–15 and 16–31. Each includes a sequence and XOR checksum. `saveHeader()` invalidates the older copy, writes bytes 1–15, then writes magic last; `loadStore()` selects the newest valid copy (`src/badge/main.cpp:56-117`). A host fault-injection test interrupts every header write and recovers a complete old or new header. Sent count is saved before a real-zone transmit, and received count after a valid ACK. The result row is printed before the record append; a reset between those operations can leave a received count without its backup row. A reset before result finalization can leave the pre-incremented sent count with no result row.

The 80-record ring starts at `EEPROM_LOG_ADDR=32`, spans addresses 32–991, and each record is 12 bytes (`include/config.h`; `src/badge/main.cpp`). Addresses 992–1023 remain unused. It contains real-zone rows only because append is guarded by `activeZone > 0 && !calMode && !walkMode`. `DUMP` reads from oldest to newest. Newest records overwrite older ones after 80 records. The EEPROM record stores no PressToTx time. Header duplication does not make an individual record write atomic.

Gateway counters and duplicate history are globals, so they do not survive power loss. Badge software clock is unset after reset and prints a warning until SETTIME; a button press can still start a trial. State, in-flight `WAIT_ACK`, scheduled start, CAL/WALK state, and TEST block progress are RAM-only. To resume after a block interruption, read each zone's persisted sent count. Start another 25-trial block only when at least 25 slots remain; with fewer slots, boot MANUAL and press once per remaining trial, checking STATUS between presses and stopping at 250. Only badge zone counters and the 80-row ring persist in EEPROM.

## A10. Brief section 2 delivery checklist

Section 2 of `reference/Engineer_Project_Brief.pdf` asks for one badge and one receiver, both firmware, calibration checks/results, working units and wiring photos/log, plus cost/timeline before purchasing. The repo contains firmware and buildable environments, but no actual working-unit, photo, cost, or measured calibration evidence. A workbook template exists (`docs/Calibration_Log_Template.xlsx`); a template is not a completed calibration log.

| Brief item | State from current evidence |
|---|---|
| Firmware for one badge and one receiver | **Verified by build**: badge/gateway environments compile (A2). Actual unit count and operation are HARDWARE-UNVERIFIED. |
| Run five calibration checks and send results | **Pending / HARDWARE-UNVERIFIED**: workbook methods exist (`Timer_Check`, `Count_Check`, `Walk_Test`, `Close_Range`, `Battery_Check` sheets); no real measurement was run in this session. |
| Working units and wiring photos | **Pending / HARDWARE-UNVERIFIED**: repository has a wiring guide, not proof of assembled/working units or photos (`docs/lora_badge_wiring.html`). |
| Calibration log | **Template supplied, results pending**: workbook contains sheets and criteria; no measured data is represented by E1 synthetic rows. |
| Cost and timeline before buying parts | **Not evidenced** in repository or firmware; handoff brief asks for this on PDF p. 2. |
| Serial/spreadsheet-compatible data path | **Verified by reading and synthetic parser replay**: serial schemas and parser output match workbook paste columns (C2/C3, E1); actual terminal capture and hardware rows remain unverified. |

## Verification boundaries

The real PlatformIO run establishes successful compilation and reports RAM/flash. The host protocol and Python parser suites establish only their stated host checks. E1 uses synthetic text copied from firmware print formats and a copy of the workbook; it is not a radio test. Hardware-related statements above remain HARDWARE-UNVERIFIED.

## Phase C and E1 run results

`python tools/consistency_check.py` was rerun after the README `BUZZ` row and named delay exceptions were added. C5 now checks the documented gateway command. C8 labels the two 2 ms ADC reference settling calls as allowed measurement setup exceptions; other listed delay sites are boot settling/flashes or radio-failure indication. No `String` object or `%f` was found. No delay exists in the normal radio send/receive functions; `delay()` calls in dependencies are outside this repository source scan.

`python tools/e2e_rehearsal.py` returned exit code 0 and printed:

```text
PASS E1 timer: 10 data rows, 7 columns, parser exit 0
timer stderr: using CAL run 1 of 1 (firmware has no explicit run-end marker) | rows written: 10; rows skipped: 0
PASS E1 close: 25 data rows, 7 columns, parser exit 0
close stderr: using CAL run 1 of 1 (firmware has no explicit run-end marker) | rows written: 25; rows skipped: 0
PASS E1 walk: 100 data rows, 7 columns, parser exit 0
walk stderr: rows written: 100; rows skipped: 0
PASS E1 press: 25 data rows, 4 columns, parser exit 0
press stderr: unmatched badge trial: Zone 3, Trial 5 | unmatched badge trial: Zone 3, Trial 10 | unmatched badge trial: Zone 3, Trial 15 | unmatched badge trial: Zone 3, Trial 20 | unmatched badge trial: Zone 3, Trial 25 | rows written: 25; rows skipped: 0
PASS E1 status: 2 raw STATUS lines
PASS E1 workbook paste: copied to tools/fixtures_e2e/Calibration_Log_Template_E2E.xlsx
SKIP E1 Summary recalculation: openpyxl writes formulas but does not calculate them; no spreadsheet engine is available
SUMMARY: 6/6 E1 checks passed
```

The parser output headers and row counts passed the workbook paste contract. Summary formulas were not recalculated, so no Summary-sheet PASS/FAIL result is claimed. The workbook copy was populated; the supplied workbook itself was not modified.

## Phase E2 host compile attempt

The actual badge, gateway, and five bring-up `.cpp` files were syntax-compiled
against no-op headers in `tools/hostsim/` using `g++ -std=c++11 -Wall -Wextra
-fsyntax-only`. All seven commands exited 0. The badge needed `-fpermissive`
because `freeRam()` casts host pointers to AVR-sized `int`
(`src/badge/main.cpp:118-123`); it emitted three pointer-width warnings and
seven missing-field-initializer warnings. The other six commands emitted no
reported warnings. The first I2C attempt lacked `Wire.begin()`/transmission
methods, which were added to the stub. This is not a link or simulation.

The stubs return no serial input, no button state, and no packets
(`tools/hostsim/Arduino.h`, `tools/hostsim/LoRa.h`); they contain no two-endpoint
queue, independent badge/gateway clocks, packet delivery/loss scheduler, or
LCD/Serial output capture. The no-op LoRa `parsePacket()` always returns zero.
No 25-trial host simulation, synthetic hardware latency, or simulated LCD
sequence is claimed.
