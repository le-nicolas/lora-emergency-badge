# Debug playbook

Use the serial monitor at 57600 baud (`include/config.h:121`; both setup functions call `Serial.begin(SERIAL_BAUD)`: `src/badge/main.cpp:818`, `src/gateway/main.cpp:93`). Treat radio, LCD, buzzer, voltage and timing conclusions as HARDWARE-UNVERIFIED until checked on the assembled units.

## D1. Serial and LCD message catalog

| Output / source location | Meaning | Operator response |
|---|---|---|
| Badge `# Antenna must be attached before power-up` and CSV header (`src/badge/main.cpp:825-826`) | Startup reminder, then live-row schema. | Attach/check antenna before RF use; preserve the header in captures. |
| Badge `# clock not set; issue SETTIME hh:mm:ss` | Software clock is unset after boot. | Use STATUS to see `time=not-set`; SETTIME clears the warning without disabling button-started trials. |
| Badge `# TX timeout; ...` or gateway `# ACK TX timeout ...` | Asynchronous transmission did not report TX_DONE within 250 ms; firmware reinitializes the radio without retrying. | Check supply, reset/NSS/SPI wiring, radio, and both captures. Software evidence cannot distinguish these hardware causes. |
| Badge `# LoRa begin failed` (`src/badge/main.cpp:827-834`) | `radioBegin()` failed and setup enters LED fault indication. | Check radio power, wiring, reset/NSS/SPI and 3.3 V; inspect hardware before retrying. |
| Badge `# no battery divider detected`, `# Battery ... V`, `# WARNING battery below 3.50 V` (`src/badge/main.cpp:145-164`) | BATT path reports divider absence, voltage or low threshold. | Check divider wiring and compare BATT with a meter; do not treat this as calibrated voltage proof. |
| Badge live header and `Zone,...` row (`src/badge/main.cpp:178-225`) | MANUAL/TEST and DUMP output; timeout fields use `-`. | Keep row/header together; capture immediately. |
| Badge `# ZONE FULL` (`src/badge/main.cpp:307-313`) | Selected real-zone sent count reached 250; no packet is sent. | Confirm zone/counter with STATUS; reset intentionally with SETCOUNT if study procedure allows. |
| Badge `# zone 0 calibration sequence full` (`src/badge/main.cpp:319-325`) | CAL/WALK zone-0 sequence reached 250. | Start another CAL or WALK run, which resets the RAM sequence (`:638-655`). |
| Badge `CAL,Trial,...` header and rows (`src/badge/main.cpp:367-397,628-649`) | CAL result format; `-` indicates missing ACK metrics/latency. | Feed capture to `timer` or `close`; inspect skipped-row count. |
| Badge `WALK,uptime,RSSI,SNR,ok/fail` (`src/badge/main.cpp:398-416`) | One walk result; failure prints dash values. | Preserve the capture and map one file per step in the manifest. |
| Badge `# STATUS mode=...` (`src/badge/main.cpp:518-539`) | Current mode, selected zone, counts, battery, clock and estimated free RAM. | Save before/after readings for count checks; it is not a persistent gateway count. |
| Badge `# invalid ZONE`, `# invalid SETCOUNT`, `# invalid SETTIME` (`src/badge/main.cpp:552-592`) | Parameter did not parse or was outside accepted limits. | Re-enter uppercase command with valid numeric/time arguments. |
| Badge `# stopped` (`src/badge/main.cpp:601-610`) | A running TEST/CAL/WALK operation was stopped. | Note that a trial already in `WAIT_ACK` is not cancelled; its ACK/timeout completes. |
| Badge `# use CLEAR YES` (`src/badge/main.cpp:614-627`) | CLEAR requires the exact YES token. | Only send `CLEAR YES` if intentionally erasing the ring log. |
| Badge `# invalid or busy CAL` (`src/badge/main.cpp:628-650`) | CAL count/interval invalid or state not IDLE. | Wait until IDLE; use count 1-250 and interval >=1 second. |
| Badge `# busy` (`src/badge/main.cpp:651-663`) | WALK requested outside IDLE. | Wait for the current mode to finish or stop it. |
| Badge `# unknown command` and `# line too long` (`src/badge/main.cpp:662-690`) | Unrecognized or over-capacity serial line. | Use documented uppercase command; resend a complete line after overflow. |
| Badge `# TEST aborted` (`src/badge/main.cpp:722-730`) | Short press in TEST_GAP aborted remaining block. | Record partial block and current STATUS before resuming. |
| Badge `# TEST block complete` (`src/badge/main.cpp:870-875`) | 25th TEST trial finished and 3 s completion interval elapsed. | Select the next zone and start its block manually. |
| Gateway startup reminder/header and `# LoRa begin failed` (`src/gateway/main.cpp:93-110`) | Startup banner, CSV header, and radio initialization failure. | Check antenna and radio electrical path; failure LCD reads `LoRa begin` / `failed` (`:100-106`). |
| Gateway LCD `Gateway Ready` / `Waiting Alert` (`src/gateway/main.cpp:26-33`) | Idle state or expired 12 s alert hold (`:74-79`). | If no alert arrives, check receiver radio initialization and badge transmission. |
| Gateway LCD `Alert Received!` and `ID:.. Z.. #...` / `CAL` (`src/gateway/main.cpp:34-60`) | Valid alert identity page. | Compare ID/zone/sequence to badge output. |
| Gateway LCD `RSSI: ... dBm` / `SNR: ... dB` (`src/gateway/main.cpp:61-71`; `include/protocol.h:183-230`) | Saved packet metrics page. | Compare the gateway CSV metrics; LCD output alone is not a calibrated RF test. |
| Gateway LCD `LoRa begin` / `failed` (`src/gateway/main.cpp:100-108`) | Radio initialization failed. | Check radio power, RST, NSS and SPI before expecting packets. |
| Gateway `# STATUS bad=... z0=...` (`src/gateway/main.cpp:124-133`) | Invalid packet count and valid-alert counts by zone. | Compare counter deltas to captured gateway rows and manual receive observations. |
| Gateway `# line too long` (`src/gateway/main.cpp:119-148`) | Serial command line exceeded fixed buffer and was rejected at newline. | Resend one short complete command. |
| Gateway `GwUptimeMs,...` row (`src/gateway/main.cpp:95,207-231`) | Valid-alert row, including packet metrics and display timing. | Save the whole capture; pair with badge by Zone and Trial. |
| I2C `# I2C scan`, `# I2C 0xNN` (`src/bringup_i2c/main.cpp:8-18`) | One-pass scan prints responding addresses; no explicit no-device message exists. | If no address appears, verify SDA/SCL, power, ground and backpack address. |
| LCD text `LCD/Buzzer OK` (`src/bringup_lcd_buzzer/main.cpp:14-16`) | LCD initialized and displayed test string. | Verify contrast/backlight and then listen for buzzer period. |
| Badge-I/O `# button=pressed/released battery=...` (`src/bringup_badge_io/main.cpp:20-34`) | Once-per-second button and divider sample; LED toggles. | Check active-low button and compare divider voltage independently. |
| Radio TX `PING n`; serial `# RX ... RSSI=... SNR=...` (`src/bringup_radio_tx/main.cpp:21-46`) | TX sends each 2 s and listens for up to 1 s for PONG. | If no `# RX`, inspect other radio's PONG and both RF setups. |
| Radio RX serial `# RX ... RSSI=... SNR=...`; transmitted `PONG ...` (`src/bringup_radio_rx/main.cpp:16-34`) | Receiver prints PING and sends matching PONG suffix. | Confirm TX/RX units run opposite sketches and share settings. |

## D2. Symptom table

| Symptom | Most likely cause | Confirm | Fix / next action |
|---|---|---|---|
| LCD blank | Power, contrast, I2C wiring/address | Run I2C scan (`src/bringup_i2c/main.cpp:8-18`) | Check 5 V/GND/SDA/SCL; address is configured `0x27` (`include/config.h:17`). |
| LCD garbled or no characters | Wrong backpack address or wiring | Scan for `0x27` or `0x3F`; compile uses `LCD_I2C_ADDR` (`config.h:17`) | Identify actual address and confirm before changing config; no hardware change is made here. |
| I2C scan shows no device | A4/A5, power, ground, backpack fault | `Wire.endTransmission()==0` is the only print condition (`src/bringup_i2c/main.cpp:9-18`) | Verify the bus electrically and rescan. |
| `# LoRa begin failed` | Radio supply/reset/SPI/wiring | This message follows `!radioBegin()` (`src/badge/main.cpp:827-834`; gateway `:100-109`) | Confirm 3.3 V radio rail, common ground, shifter and SPI pins. |
| Radio initializes but no packets | Wrong mode, frequency/settings, antenna or RF path | TX emits PING while RX polls `parsePacket()` (`src/bringup_radio_tx/main.cpp:21-31`; RX `:15-17`) | Use TX/RX bring-up pair; confirm both call shared `radioBegin()` (`include/radio.h:6-18`). |
| Gateway `badPackets` rises | Wrong length/format, truncated/foreign packet | Invalid alert returns after `parseAlert()` false (`src/gateway/main.cpp:176-180`) | Inspect captured bytes; sender must match fixed 17-byte protocol (`include/protocol.h:36-54`). |
| Packet at gateway, badge reports no ACK | ACK missed, bad sequence/format, reverse RF failure | ACK parse requires matching `activeSeq` (`src/badge/main.cpp:445-447`) | Check gateway ACK row path and badge RX path; no retransmission is attempted. |
| ACK count differs from gateway valid count | Lost ACK, stale/unmatched ACK, or capture gap | Compare badge received counters and gateway counts (`src/badge/main.cpp:347-353,518-539`; gateway `:187-191,124-133`) | Repeat count check with both serial captures saved. |
| Latency exceeds 3 s | RF/ACK delay, loop servicing, interference, or blocking work | Badge computes `t1-t0`, threshold is 3000 ms (`src/badge/main.cpp:345-350`; `config.h:40`) | Check full radio path and repeated trials; do not infer a cause from one row. |
| Latency near 5 s / timeout | ACK absent until deadline | Deadline is `t0+5000`, timeout branch finalizes false (`src/badge/main.cpp:335,484-487`) | Check reverse radio and gateway packet validity; one timeout is logged, not retried. |
| RSSI always same or 0 | No fresh packet metric, repeated position/channel, or logging mixup | Gateway samples `packetRssi()` per accepted packet (`src/gateway/main.cpp:174`); badge only updates on valid ACK (`src/badge/main.cpp:448`) | Pair rows by zone/trial and compare positions; actual RF diagnosis is hardware-unverified. |
| SNR appears in 0.25 dB steps | Expected quarter-dB representation | Conversion multiplies by four and rounds (`include/protocol.h:141-158`) | Read two decimals; this quantization is expected. |
| Buzzer weak or Nano resets when it sounds | Driver/current/power issue | Gateway drives D5 HIGH then LOW (`src/gateway/main.cpp:204-206,153-157`) | Check transistor/resistor, supply and ground; current capacity is hardware-unverified. |
| Badge powers off after about 30 s | The MH-CD42 may switch off at low current; battery, charger, wiring, or load may also be involved | Wiring guide uses the MH-CD42 and says it may switch off at low current (`docs/lora_badge_wiring.html:189`); firmware has no power-control check | Check MH-CD42 OUT-5V under the expected load and test whether the badge stays on untouched for at least 15 minutes; compare battery voltage and inspect wiring. |
| Clock is not set after reboot | Expected software-only clock | Clock validity clears in setup; SETTIME updates RAM (`src/badge/main.cpp`) | Set `SETTIME` after opening the monitor each session. Button-started trials remain allowed; time is labeled unset in STATUS until then. |
| Trial numbers have gaps / are “burned” | Sent counter saved before radio send/result | `store.sent[z]++` and `saveHeader()` precede `LoRa.endPacket()` (`src/badge/main.cpp:315-333`) | Check sent and received separately; gaps can represent no-ACK attempts or reset after count save. |
| Serial rows missing from saved file | Terminal capture not active, wrong port, or interrupted logging | Firmware only emits `Serial.print`; host file comes from terminal capture (`src/badge/main.cpp:178-225`; README `:145-166`) | Start save-log before trials and keep both unit files. |
| `DUMP` empty | No finalized real-zone row has been appended or log metadata reset | Append guard excludes zone 0/CAL/WALK (`src/badge/main.cpp:422-427`); `printLog()` loops `logCount` (`:253-272`) | Use real-zone trials; inspect badge STATUS and EEPROM integrity. |
| Serial garbage | Baud mismatch | Firmware begins at `SERIAL_BAUD=57600` (`config.h:121`; setup calls `Serial.begin`, badge `:818`) | Set terminal to 57600 baud and correct port. |
| Upload sync fails | Nano bootloader mismatch | Oldboot environments set `board=nanoatmega328` (`platformio.ini:16-25`) | Retry matching `_oldboot` environment as README instructs (`README.md:79`). |
| Parser says no matching rows | Wrong capture mode/file, or capture has only diagnostics/header | Parser returns 2 when no data records; unittests cover no-data (`tools/test_parse_serial_log.py:test_no_matching_rows_returns_two`) | Confirm file contains exact firmware prefix (`CAL,`, `WALK,`, badge `Zone `, or gateway uptime row). |
| Parser skips malformed rows | Capture line was truncated, malformed, or not in firmware shape | Parser reports `rows skipped`; E1 has an interrupted WALK row fixture (`tools/e2e_rehearsal.py`; `tools/fixtures/walk_capture.txt`) | Preserve original text, check reset boundary, and do not fill fields manually. |
| Workbook Summary says INCOMPLETE | Raw rows missing, manual checks not entered, or formulas not recalculated | Summary cells refer to check sheets (`Calibration_Log_Template.xlsx`, `Summary!D6:D11`) | Fill the manual inputs and open/recalculate in Excel/LibreOffice; E1 did not recalculate. |
| Wrong zone receives test block | TEST start uses current `zone` | `beginTrial(zone,false)` uses selected zone (`src/badge/main.cpp:851-858`); zone changes on command/button (`:552-558,749-757`) | Check `ZONE n`/STATUS and label capture before starting. |
| CAL/WALK unexpectedly changes a real counter | Expected zone 0 design should be checked | Zone 0 sequence uses `zoneZeroSeq`, while sent counter update is only in `z>0` branch (`src/badge/main.cpp:307-325`) | Inspect code/output; if real counter changes, preserve both captures and report a firmware discrepancy. |
| CAL run selection does not prove all intended trials were captured | Firmware header does not encode requested `n` or an end marker | CAL header is fixed (`src/badge/main.cpp:647`); parser groups headers and rows (`tools/parse_serial_log.py`) | Confirm expected count manually; parser only identifies a well-formed-looking run. |
| EEPROM counters reset unexpectedly | Both header copies invalid or EEPROM corruption | `loadStore()` selects the newest valid version/checksum among two copies (`src/badge/main.cpp`) | Capture STATUS/DUMP; header writes are fault-injection tested, but electrical EEPROM health still needs bench testing. |
| A backup row is corrupt after power loss | Reset during its 12-byte record write | Header copies protect counters and ring metadata, not individual record contents. | Preserve the serial capture; treat the affected DUMP row as suspect. |
| EEPROM count exists but matching DUMP row is absent | Reset between received-count save, live output, and append | Counter save at `src/badge/main.cpp:347-353`; output then append at `:417-427` | Preserve serial capture; this sequence is not an atomic transaction. |
| CAL/WALK after repeated sessions stops sending | Zone-0 sequence reached 250 | `beginTrial()` reports full (`src/badge/main.cpp:319-325`); CAL/WALK reset sequence on start (`:638-655`) | Start a new CAL/WALK run; sequence does not persist across power cycle. |
| `BUZZ` command | Gateway turns the buzzer on for the regular alert interval | Command handler sets D5 HIGH and starts the deadline (`src/gateway/main.cpp:134-137`) | Send `BUZZ` to the gateway; verify the command and interval on hardware. |
| Button-to-display time varies despite same RF path | PressToTx includes 30 ms debounce and EEPROM work; loop scheduling may vary | MANUAL sends at stable LOW (`src/badge/main.cpp:705-714`); timestamp is taken immediately before `LoRa.beginPacket()` (`src/badge/main.cpp:327-338`) | Hold duration is excluded; compare complete captures and verify timing on hardware. |
| Gateway display timing changes on a busy loop | LCD service runs before radio polling | `serviceDisplay` precedes `parsePacket()`; serial command handling consumes at most eight bytes per loop (`src/gateway/main.cpp`) | Inspect prior LCD deadline and quantify on hardware. |

## D3. Bench bring-up order and expected output

1. **I2C (`bringup_i2c`).** One scan prints `# I2C scan`, then each responding address as `# I2C 0xNN` (`src/bringup_i2c/main.cpp:8-18`). It has no explicit message for zero devices.
2. **LCD/buzzer (`bringup_lcd_buzzer`).** LCD should show `LCD/Buzzer OK` (`src/bringup_lcd_buzzer/main.cpp:14-16`); D5 goes HIGH for `LCD_BUZZER_ON_MS=200` ms every `LCD_BUZZER_PERIOD_MS=2000` ms (`include/config.h:79-80`; source `:19-29`).
3. **Badge I/O (`bringup_badge_io`).** Every second LED toggles and serial prints `# button=pressed|released battery=<volts>` (`src/bringup_badge_io/main.cpp:20-34`).
4. **Radio RX/TX on separate Nanos.** RX prints `# RX <packet> RSSI=<...> SNR=<...>` and sends PONG (`src/bringup_radio_rx/main.cpp:23-34`). TX sends `PING n`, prints a matching received line (`src/bringup_radio_tx/main.cpp:21-43`), and listens at most 1000 ms (`include/config.h:82-83`; TX `:45-47`). These expected outputs have not been observed on physical hardware in this audit.
5. **Application pair.** Badge prints CSV header and gateway prints its header on setup (`src/badge/main.cpp:825-826`; gateway `src/gateway/main.cpp:93-95`). Run one MANUAL trial, check ACK and page/buzzer, then perform calibration procedures; hardware status remains unverified.

## D4. Single points of failure and protection

| Single point | Effect | Existing protection / limitation |
|---|---|---|
| One badge radio and one gateway radio | Any RF/power failure interrupts that link. | ACK/timeout makes delivery visible in badge row; no retry or alternate gateway (`src/badge/main.cpp:430-517`). |
| 5 s ACK window and one matching sequence | ACK loss becomes a failed trial. | Badge checks ACK format/sequence/deadline; no retransmit (`src/badge/main.cpp:445-447,484-487`). |
| Zone-0 sequence reused for CAL/WALK | Delayed ACK could share a sequence after a fresh run. | Sequence range checked; no run identifier exists (`include/protocol.h:74-86`; `src/badge/main.cpp:638-655`). |
| Badge EEPROM headers | One interrupted header save could invalidate persistent counters/log metadata. | Two 16-byte sequenced copies use XOR checksums; save invalidates the older copy and commits magic last. The 80 records occupy 32–991. Individual record writes are not atomic. |
| EEPROM ring holds 80 records | Older rows are overwritten after capacity. | Serial row is emitted during trial and `DUMP` exposes surviving rows (`src/badge/main.cpp:228-272,422-427`); PC capture is needed for 750-study rows. |
| Counter and row are separate writes | Reset can leave count without row. | Sent count is saved before TX; received count before row/append (`src/badge/main.cpp:307-318,347-353,417-427`); not atomic. |
| Software clock | Reboot clears set time. | Badge warns `# clock not set` until SETTIME; button-started trials remain allowed. Clock storage is RAM-only. |
| Single PC capture file/operator | Missing logging loses the live CSV stream beyond ring capacity. | Start terminal save-log before trials (`README.md:145-166`); firmware has no SD/file writer. |
| Zone selection / block start | Wrong selected zone labels an entire manual block. | STATUS/ZONE and clear operator procedure (`src/badge/main.cpp:552-558,593-600`; README `:114-120`); firmware does not enforce zone order. |
| One previous duplicate key per zone | An older duplicate after a newer packet may not be recognized. | Stored one prior ID/sequence per zone (`src/gateway/main.cpp:13-15,187-190`); duplicates still ACK and count. |
| Shared power, level shifters, antenna and connectors | Electrical or RF fault can mimic firmware failure. | Wiring guide and bring-up sketches provide checks; no firmware/build protection proves electrical correctness (`docs/lora_badge_wiring.html`, `src/bringup_*/main.cpp`). |

## Phase E2 host compile attempt

The actual badge, gateway, and five bring-up `.cpp` files were syntax-compiled
against no-op headers in `tools/hostsim/` using `g++ -std=c++11 -Wall -Wextra
-fsyntax-only`. All seven commands exited 0. The badge needed `-fpermissive`
because `freeRam()` casts host pointers to AVR-sized `int`
(`src/badge/main.cpp:118-123`); it emitted three pointer-width warnings and
seven missing-field-initializer warnings. The other six commands emitted no
reported warnings. This is not a link or simulation.

The stubs return no serial input, no button state, and no packets
(`tools/hostsim/Arduino.h`, `tools/hostsim/LoRa.h`); they contain no two-endpoint
queue, independent badge/gateway clocks, packet delivery/loss scheduler, or
LCD/Serial output capture. No 25-trial host simulation or hardware behavior
was verified.
