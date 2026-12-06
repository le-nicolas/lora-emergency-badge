# Nano Project Read-Only Audit

Scope: source, headers, tests, README, and PlatformIO configuration were inspected without editing them. The only project file created for this audit is `AUDIT.md`. PlatformIO generated its normal ignored build artifacts. No hardware verification was performed.

## 1. Summary: top five risks

1. **MEDIUM — zero-valued wrapped deadline collides with timer sentinels.** The gateway uses `lcdUntil == 0` to mean “inactive” and also schedules absolute deadlines by addition. The same pattern is used by its buzzer timer and badge LED timers. If a scheduled deadline wraps exactly to zero, its timer may not be serviced; the gateway page can fail to time out and a buzzer can remain on. Evidence: `src/gateway/main.cpp:142` has `if (buzzerUntil && ...)`; `src/gateway/main.cpp:189-190` stores `displayStarted + LCD_PAGE_MS` and `displayStarted + LCD_HOLD_MS`; `src/gateway/main.cpp:73` gates page service on `lcdUntil`; `src/badge/main.cpp:767-768` gates pulse service on `ledPulseUntil`. Suggested fix: represent timer activity separately from the absolute deadline, or use elapsed-time state that does not reserve a valid deadline value.
2. **MEDIUM — zone-0 sequence reuse can admit a stale ACK across CAL/WALK runs.** Both command starts reset `zoneZeroSeq` to zero (`src/badge/main.cpp:621-624`, `:635-640`). The ACK is matched by sequence and current elapsed time (`src/badge/main.cpp:441-446`). Thus a delayed ACK with the same sequence as the new zone-0 trial is indistinguishable from its ACK. Suggested fix: preserve a monotonic zone-0 sequence across runs or otherwise distinguish a new run within the existing protocol constraints.
3. **MEDIUM — power loss can leave received counters and EEPROM rows inconsistent.** On ACK, `finishTrial()` updates and saves the received counter before printing and appending the row (`src/badge/main.cpp:344-350`, `:414-422`). A reset in that window keeps the received count but loses the row. Suggested fix: define and implement a recovery/commit order that makes the counter and row consistent after interruption.
4. **LOW — overlong badge commands are silently truncated and the prefix is dispatched.** The 32-byte buffer retains 31 characters and drops the rest, then dispatches the retained prefix at newline (`src/badge/main.cpp:656-662`). A valid command plus a long suffix can still execute, and malformed long input is not reported. Suggested fix: mark overflow and reject the whole line.
5. **LOW — gateway duplicate detection remembers only the most recent tuple per zone.** It compares a packet only with `previousId/previousSeq` (`src/gateway/main.cpp:175-179`); a repeated older tuple after another sequence will not be marked duplicate. Suggested fix: decide whether duplicates mean only consecutive repeats or any repeated trial, and retain enough history for the chosen definition.

Other notable limitation: TEST runs 25 trials for the currently selected zone, but firmware does not automatically enforce zone order 3, 2, 1. Operators must choose each zone and start a block themselves (`src/badge/main.cpp:449-459`, `:700-719`).

## 2. Findings

| ID | Severity | File:line | Evidence | Suggested fix (words only) |
|---|---|---|---|---|
| F1 | MEDIUM | `src/gateway/main.cpp:73-86,142,189-190`; `src/badge/main.cpp:737-743,767-773,843-845` | `if (lcdUntil && ...)` and `if (buzzerUntil && ...)` use zero as inactive while deadlines are set by unsigned addition. If the gateway hold deadline wraps exactly to zero, page service is disabled; if the buzzer deadline wraps to zero, the off check is disabled. On the badge, a zero pulse deadline can shorten the pulse and the BLOCK_DONE LED can be shortened, but its state completion check is separate. | Track timer activity independently of an absolute deadline value. |
| F2 | MEDIUM | `src/badge/main.cpp:441-446,621-624,635-640` | ACK acceptance checks sequence equality and elapsed time; CAL and WALK both restart zone-0 sequence numbering. | Avoid reusing a zone-0 sequence while a delayed ACK could still be received, or add run identity if the protocol is revised. |
| F3 | MEDIUM | `src/badge/main.cpp:344-350,414-422` | The received count is persisted before the live row and EEPROM record are written. | Make the row and counter update recoverable as one logical result. |
| F4 | LOW | `src/badge/main.cpp:656-662`; gateway equivalent `src/gateway/main.cpp:117-135` | Excess characters are dropped after the buffer fills; the truncated line is still handled at newline. | Reject and report overlong input rather than dispatching a prefix. |
| F5 | LOW | `src/gateway/main.cpp:175-179` | Duplicate state stores and compares one prior ID/sequence per zone. | Define duplicate history requirements and retain sufficient history. |
| F6 | LOW | `src/badge/main.cpp:449-459,700-719` | A block ends after 25 trials, but it remains on the selected zone; there is no automatic 3→2→1 progression. | Make the operator procedure explicit or add progression only if the brief requires firmware-enforced order. |
| F7 | LOW | `src/badge/main.cpp:149-173,216-218,281-282,358-359,420-421,544,554,564-569,728`; `src/gateway/main.cpp:39-57,204,211,215-217`; bring-up files listed in Part 4 | Several arithmetic constants repeat values already named in `config.h`, including decimal bases, seconds per hour/minute, and SNR quarters per dB. | Replace repeated configuration values with existing named constants and name remaining format/field constants. |
| F8 | LOW | `src/bringup_radio_tx/main.cpp:3-4,25`; `src/gateway/main.cpp:12-15,179` | Diagnostic sequence and gateway packet counters are finite-width and wrap; prolonged continuous use can make their displayed counts roll over. | Document counter rollover or widen/saturate counters if uninterrupted lifetime counts are required. |

## 3. Requirement audit

Evidence excerpts below are source quotations with project-relative file and line numbers. `PASS` means the code evidence supports the software requirement; it does not imply bench verification.

### Protocol

| ID | Status | Evidence |
|---|---|---|
| P1 | PASS | `include/config.h:97` sets `PACKET_ALERT_BYTES = 17`; `include/protocol.h:10-12` bounds zone and sequence, and `:15-32` writes the 17 payload characters plus `out[17] = '\0'`. `test/host_test_protocol.cpp:22-27` iterates zones 0–3 and sequences 1–250 and checks `strlen(b) == 17`. |
| P2 | PASS | `include/protocol.h:37-49` checks `n != PACKET_ALERT_BYTES`, fixed separators, digit ranges, zone, and `parsed < MIN_TRIAL_NUMBER || parsed > MAX_TRIALS`. Host malformed-input checks include wrong length/separators, zone 4, non-digits, sequence 000/251, and non-digit ID (`test/host_test_protocol.cpp:30-40`). |
| P3 | PARTIAL | `src/badge/main.cpp:441-446` requires `ackSeq == activeSeq` and `(t1 - t0) <= ACK_TIMEOUT_MS`. Zone-0 sequence resets at `src/badge/main.cpp:621-624` and `:635-640`, so same-sequence stale ACKs across runs cannot be distinguished. |

### Badge timing

| ID | Status | Evidence |
|---|---|---|
| B1 | PASS | `src/badge/main.cpp:326-330`: `t0 = millis();` is immediately followed by `LoRa.beginPacket();`. |
| B2 | PASS | `src/badge/main.cpp:430-444`: after `parsePacket()` returns a packet, `uint32_t t1 = millis();` occurs before reading bytes, validating, reading RSSI/SNR, printing, or EEPROM work. |
| B3 | PASS | `src/badge/main.cpp:345`: latency is `(uint16_t)(t1 - t0)`. |
| B4 | PASS | `include/config.h:37` sets `ACK_TIMEOUT_MS = 5000UL`; `src/badge/main.cpp:332,476-478` sets and checks the deadline with unsigned subtraction. |
| B5 | PASS | `include/config.h:38` sets `ON_TIME_LIMIT_MS = 3000UL`; `src/badge/main.cpp:345-346` tests `latency <= ON_TIME_LIMIT_MS`. |
| B6 | PASS | `src/badge/main.cpp:675,688-691,697-699,723-727` suppresses a press begun during `WAIT_ACK` and returns while a long press is still in the ACK wait. |
| B7 | PASS | `src/badge/main.cpp:458,491` advances `scheduledStart` by `TEST_INTERVAL_MS` from the existing schedule after either result; `src/badge/main.cpp:824-831` starts when that scheduled time is reached. This is fixed-start scheduling, not delay-after-ACK scheduling. |
| B8 | PASS | `src/badge/main.cpp:312-315` increments and calls `saveHeader()` before `src/badge/main.cpp:328-330` transmits. |
| B9 | PASS | `src/badge/main.cpp:443-446` accepts only a valid, matching, timely ACK before `finishTrial(true, t1)`; `src/badge/main.cpp:347-350` increments and persists the received count only for `got`. |
| B10 | PASS | `src/badge/main.cpp:304-315` rejects a real-zone send when `store.sent[z] >= MAX_TRIALS`; `include/config.h:32` sets `MAX_TRIALS = 250`. |

### Badge data and EEPROM

| ID | Status | Evidence |
|---|---|---|
| D1 | PASS | `src/badge/main.cpp:175-178` prints `Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms`. |
| D2 | PASS | `src/badge/main.cpp:182-222` writes `Zone ` plus the zone number, three-decimal latency via `Protocol::formatLatency`, two-decimal SNR via `Protocol::formatSnr`, 1/0 flags, and `-` for missing readings. Press-to-TX is emitted as integer tenths of milliseconds (`:215-220`). |
| D3 | PASS | `src/badge/main.cpp:341-424` calls `printData()` from `finishTrial()` after success or timeout has finalized `got`, latency, and on-time state. |
| D4 | PASS | `src/badge/main.cpp:669-675` captures `firstEdgeMicros` on the first raw press edge; `src/badge/main.cpp:326,331,336-338` measures to the pre-`beginPacket` timestamp and marks it for output only when `!modeTest && includePress`. |
| D5 | PASS | `src/badge/main.cpp:94-97` wraps the software clock by `SOFTWARE_CLOCK_DAY_SECONDS`; `include/protocol.h:123-139` formats `hh:mm:ss`. The host test checks `23:59:59` and next-day wrap (`test/host_test_protocol.cpp:68-71`). |
| D6 | PASS | `src/badge/main.cpp:11-26` defines packed 14-byte header / 12-byte record and compile-time EEPROM capacity checks; `:68,:74,:240,:260,:602` call `EEPROM.update()` or `EEPROM.read()`, `:76-89` validates/reset-initializes the header, and `:253-268` iterates oldest first. The configured allocation is 16 + 80×12 = 976 bytes of 1024. Power-loss consistency between the received count and row is separately noted in F3. |

### Gateway

| ID | Status | Evidence |
|---|---|---|
| G1 | PASS | `src/gateway/main.cpp:148-174`: `LoRa.parsePacket()`, `tRx = micros()`, packet read and RSSI/SNR, `parseAlert()`, then `LoRa.beginPacket()/print()/endPacket()`. `:180-192` updates LCD and buzzer afterward; `:193-217` prints afterward. |
| G2 | PASS | `src/gateway/main.cpp:166-174`: `if (!Protocol::parseAlert(...)) { ... return; }` precedes `LoRa.beginPacket();` and `LoRa.endPacket();`. |
| G3 | HARDWARE-UNVERIFIED | `src/gateway/main.cpp:142-145,191-192` schedules buzzer-off via `millis()` and uses `BUZZER_CAL_MS` for zone 0; `include/config.h:76-77` gives 1000 ms vs 100 ms. Actual sound, polarity, and drive capability require the bench. |
| G4 | PARTIAL | `src/gateway/main.cpp:175-179` detects a repeat only against the immediately previous `(id, seq)` in that zone, not an older tuple after intervening packets. |
| G5 | PARTIAL | `src/gateway/main.cpp:72-88` alternates pages and calls `writeReady()` at hold expiry; `:185-190` restarts page 1 and sets both timers for each valid alert. The zero-sentinel wrap edge in F1 can disable the active timer. |
| G6 | PASS | `src/gateway/main.cpp:152` captures immediately after positive `parsePacket()`; `:186-187` measures `micros()` immediately after `showAlertPage()` returns. The interval includes ACK airtime and the intervening parsing work. |
| G7 | PASS | `src/gateway/main.cpp:166-168` increments `badPackets` and returns on parse failure. The 16-bit diagnostic count eventually wraps after 65,535 increments. |
| G8 | PASS | The only `LoRa.beginPacket();` in the gateway application is the ACK path at `src/gateway/main.cpp:170-174`. The separate radio bring-up sketches have PING/PONG traffic and are not the gateway application. |

### Commands and calibration

| ID | Status | Evidence |
|---|---|---|
| C1 | PASS | `src/badge/main.cpp:537-647` dispatches documented commands; `:598-611` requires the `YES` token for CLEAR. Extra tokens are generally ignored; overlong-line behavior is F4. Gateway also accepts `STATUS` and `BUZZ` (`src/gateway/main.cpp:119-132`), though those gateway commands are not listed in README's badge command table. |
| C2 | PASS | CAL selects zone 0 and resets only `zoneZeroSeq` (`src/badge/main.cpp:621-629`); `finishTrial()` appends only when `activeZone > 0 && !calMode && !walkMode` (`:418-423`). |
| C3 | PARTIAL | WALK uses zone 0 (`src/badge/main.cpp:635-641`) and does not append to the log (`:418-423`). STOP clears `walkMode` (`:585-594`); a short press stops WALK in its gap (`:706-710`). A press during `WAIT_ACK` is suppressed (`:675,688-699`), so button-stop waits until a later gap; STOP likewise lets an already in-flight ACK wait finish. |
| C4 | PASS | `src/badge/main.cpp:98-113` measures Vcc from the internal bandgap and reconstructs divider voltage; `:141-147` prints “no battery divider detected” when the reconstructed divider midpoint is below the configured threshold. The actual divider reading is HARDWARE-UNVERIFIED. |
| C5 | PASS | README calibration steps (`README.md:126-130`) correspond to CAL timing rows (`src/badge/main.cpp:362-393,630`), STATUS counters (`:507-529`), WALK rows (`:394-413`), manual presses (`:712-719`), and BATT (`:141-160`). Pass means the instructions map to code; measured radio/battery behavior remains unverified. |

### Nano limits

| ID | Status | Evidence |
|---|---|---|
| N1 | PASS | Fresh nine-environment build: RAM/flash (bytes): badge 414/13,532; badge_oldboot 414/13,532; gateway 626/10,958; gateway_oldboot 626/10,958; bringup_i2c 404/3,700; bringup_lcd_buzzer 255/3,396; bringup_badge_io 204/4,174; bringup_radio_tx 322/5,976; bringup_radio_rx 312/5,752. All nine succeeded. |
| N2 | PARTIAL | The deepest EEPROM append path has simultaneously nested fixed buffers of about 24 bytes (`serviceRadio data`, `src/badge/main.cpp:433`), 9 bytes (`finishTrial tm`, `:357`), and 12 bytes (`appendLog BackupRecord`, `:227`): about 45 bytes of arrays. The success print path instead has a nested 8-byte `printData f` buffer (`:190` or `:208`), for 41 array bytes total. Roughly six active source call frames contribute about 10–12 bytes of return addresses on ATmega328P, plus scalar spills, arguments, and deeper Arduino Serial internals. Static RAM is 414 of 2048 bytes, leaving 1634 bytes before stack/heap. A rough source-owned estimate is under 100 bytes before library internals, but compiler stack high-water and library call depth were not measured; retain margin and measure on hardware/build tooling before relying on this estimate. |
| N3 | PARTIAL | Main arithmetic is mostly bounded/fixed-width: `uint32_t` elapsed timers, `uint16_t` trial/latency, and record/index bounds are visible at `src/badge/main.cpp:237-243,281-287,476-477,601-602`. A few named-constant equivalents remain magic literals (Part 4). Gateway `zoneCount` and `badPackets` are `uint16_t` and wrap after 65,535 (`src/gateway/main.cpp:12-15,179`); the bring-up TX counter is `uint8_t` and intentionally rolls over (`src/bringup_radio_tx/main.cpp:3-4,25`). No one-byte indexing overflow is evident within 0–3 zones and 80 log slots. |
| N4 | PARTIAL | `include/config.h:96` sets `SERIAL_LINE_BYTES = 32`; badge stores at most 31 characters and silently discards later characters before dispatch (`src/badge/main.cpp:656-662`). Gateway uses the same 31-character limit and dispatches the retained line (`src/gateway/main.cpp:117-135`). Neither reports overflow. |
| N5 | PARTIAL | Elapsed comparisons use unsigned subtraction and half-range deadline checks (`src/badge/main.cpp:679,686,723,746,757,779,825`; gateway `src/gateway/main.cpp:73,79,142`). They handle normal rollover for intervals below 2^31 ms. Absolute-deadline zero sentinels create the exact-wrap exception described in F1. |

**Status counts (37 rows): 28 PASS, 0 FAIL, 8 PARTIAL, 1 HARDWARE-UNVERIFIED.**

## 4. Mechanical checks (Part 1)

### Search results

Command: `rg -n 'String|delay\(|%f|printf|malloc|new ' include src`

Raw matching output:

```text
src/bringup_badge_io/main.cpp:6:  delay(ADC_SETTLE_MS);
src/badge/main.cpp:101:  delay(ADC_SETTLE_MS);
src/badge/main.cpp:792:  delay(BOOT_SETTLE_MS);
src/badge/main.cpp:804:      delay(LED_PULSE_MS);
src/badge/main.cpp:806:      delay(LED_PULSE_MS);
src/badge/main.cpp:811:    delay(LED_PULSE_MS);
src/badge/main.cpp:814:      delay(LED_PULSE_MS);
```

There were no matches for `String`, `%f`, `printf`, `malloc`, or `new `. `src/badge/main.cpp:101` is the 2 ms ADC reference settling delay reached by BATT/STATUS command processing; it is not in the LoRa send/ACK path, though it runs in the main loop. Lines 792 and 804–814 are setup settling/LED indication and radio-init failure indication. `src/bringup_badge_io/main.cpp:6` is ADC settling in the bring-up sample loop. No gateway delay and no delay in the normal badge radio wait path were found.

### Serial output prefix check

`rg -n 'Serial\.(print|println|write)' src` found no `Serial.write` calls. Review of every print site found no unprefixed diagnostic line: diagnostics begin with `#` (examples: `src/badge/main.cpp:145,307,509,549`; `src/gateway/main.cpp:92,99,120`; bring-up diagnostics at `src/bringup_i2c/main.cpp:8,12`, `src/bringup_radio_tx/main.cpp:11,13,38`, and `src/bringup_radio_rx/main.cpp:7,9,25`). Unprefixed outputs are the CSV headers or CSV-like result rows: badge header/data at `src/badge/main.cpp:177-222`, CAL header/rows at `:363-393,630`, WALK rows at `:395-412`, and gateway header/rows at `src/gateway/main.cpp:93,193-217`. **Violations: none found.**

### Printed/sent literal storage

Review of `lcd.print`, `Serial.print/println`, and `LoRa.print` call sites found no string literal passed directly from SRAM. Printed/sent literals use `F(...)` or command comparisons use `PSTR(...)`; for example LCD text at `src/gateway/main.cpp:28-50`, badge diagnostics at `src/badge/main.cpp:145-160`, and bring-up packet strings at `src/bringup_radio_tx/main.cpp:23-25` / `src/bringup_radio_rx/main.cpp:31-33`. Other arguments are variables or character literals. **Violations: none found.**

### Nontrivial numeric literals in `src/`

The following is the raw output of a lexical scan that masked comments, strings, and character literals and reported numeric literals other than 0 and 1. Some are protocol/format details rather than configurable settings; values that duplicate `config.h` names are noted in F7.

```text
src\badge\main.cpp:15: 3
src\badge\main.cpp:95: 1000UL
src\badge\main.cpp:149: 1000
src\badge\main.cpp:151: 1000
src\badge\main.cpp:151: 100
src\badge\main.cpp:154: 1000
src\badge\main.cpp:154: 10
src\badge\main.cpp:157: 1000
src\badge\main.cpp:165: 1000UL
src\badge\main.cpp:167: 1000UL
src\badge\main.cpp:167: 100UL
src\badge\main.cpp:170: 1000UL
src\badge\main.cpp:170: 10UL
src\badge\main.cpp:173: 1000UL
src\badge\main.cpp:216: 10
src\badge\main.cpp:218: 10
src\badge\main.cpp:231: 8
src\badge\main.cpp:232: 2
src\badge\main.cpp:232: 16
src\badge\main.cpp:234: 2
src\badge\main.cpp:262: 8
src\badge\main.cpp:263: 2
src\badge\main.cpp:263: 16
src\badge\main.cpp:268: 2
src\badge\main.cpp:281: 10U
src\badge\main.cpp:282: 65535U
src\badge\main.cpp:308: 3
src\badge\main.cpp:331: 100UL
src\badge\main.cpp:358: 1000UL
src\badge\main.cpp:420: 1000UL
src\badge\main.cpp:476: 0x80000000UL
src\badge\main.cpp:480: 3
src\badge\main.cpp:544: 3
src\badge\main.cpp:554: 3
src\badge\main.cpp:564: 8
src\badge\main.cpp:564: 2
src\badge\main.cpp:564: 5
src\badge\main.cpp:565: 3
src\badge\main.cpp:565: 4
src\badge\main.cpp:566: 6
src\badge\main.cpp:566: 7
src\badge\main.cpp:568: 24
src\badge\main.cpp:568: 60
src\badge\main.cpp:568: 60
src\badge\main.cpp:569: 3600UL
src\badge\main.cpp:569: 60UL
src\badge\main.cpp:614: 1000UL
src\badge\main.cpp:624: 1000UL
src\badge\main.cpp:728: 3
src\badge\main.cpp:809: 2
src\badge\main.cpp:813: 2
src\badge\main.cpp:825: 0x80000000UL
src\bringup_badge_io\main.cpp:33: 1000.0
src\bringup_i2c\main.cpp:13: 16
src\bringup_radio_rx\main.cpp:30: 2
src\bringup_radio_rx\main.cpp:33: 5
src\gateway\main.cpp:39: 10
src\gateway\main.cpp:51: 100
src\gateway\main.cpp:54: 10
src\gateway\main.cpp:204: 10
src\gateway\main.cpp:211: 4.0f
src\gateway\main.cpp:211: 2
src\gateway\main.cpp:215: 1000UL
src\gateway\main.cpp:217: 1000UL
src\gateway\main.cpp:217: 100UL
```

These include decimal formatting (`10`, `100`, `1000`), SNR scaling (`4.0f`), byte shifts (`8`, `16`), sequence/zone limits (`3`, `24`, `60`), a 24-hour parser width/indexes (`8`, `2`, `5`, `6`, `7`), and protocol offsets (`packet + 5`). Several have named equivalents already in `include/config.h` such as `DECIMAL_BASE`, `DECIMAL_HUNDREDS`, `MILLISECONDS_PER_SECOND`, `SNR_QUARTERS_PER_DB`, `HOURS_PER_DAY`, `SECONDS_PER_MINUTE`, and `SECONDS_PER_HOUR`. `65535U` is the all-ones missing-latency sentinel; `0x80000000UL` is the half-range comparison boundary. The bring-up scanner's `16` pads hex addresses to two digits.

### Shared radio configuration

The application and both radio bring-up sketches call one setup function, `radioBegin()` (`src/badge/main.cpp:800`, `src/gateway/main.cpp:98`, `src/bringup_radio_tx/main.cpp:12`, `src/bringup_radio_rx/main.cpp:8`). The radio parameters are each set in one shared location:

| Parameter | Setting | Evidence |
|---|---|---|
| Frequency | 433 MHz | `include/config.h:19` `LORA_FREQUENCY_HZ = 433E6`; `include/radio.h:9` `LoRa.begin(LORA_FREQUENCY_HZ)`. |
| TX power | 15 dBm, PA_BOOST | `include/config.h:21`; `include/radio.h:12`. |
| Spreading factor | SF7 | `include/config.h:22`; `include/radio.h:13`. |
| Bandwidth | 125 kHz | `include/config.h:23`; `include/radio.h:14`. |
| Coding rate | 4/5 | `include/config.h:24` stores denominator 5; `include/radio.h:15` calls `setCodingRate4(5)`. |
| Sync word | `0x5A` | `include/config.h:25`; `include/radio.h:16`. |
| SPI clock | 1 MHz | `include/config.h:20`; `include/radio.h:8`. |
| CRC | Enabled | `include/radio.h:17` `LoRa.enableCrc()`. |

The brief's 3 dBi antenna is not a firmware setting and is HARDWARE-UNVERIFIED.

### Extra-warning build

Command run from the project folder (without editing `platformio.ini`):

```powershell
$env:PLATFORMIO_BUILD_FLAGS = '-Wall -Wextra -Wshadow'
python -m platformio run -e badge -e gateway
```

Both environments succeeded: badge RAM/flash 414/13,532 bytes; gateway 626/10,958 bytes. All emitted warnings, including bundled code, were:

```text
badge: .pio/libdeps/badge/LiquidCrystal_I2C/LiquidCrystal_I2C.cpp:71: unused parameter 'cols' [-Wunused-parameter]
badge: framework-arduino-avr/libraries/EEPROM/src/EEPROM.h:39: declaration of 'index' shadows a member [-Wshadow]; member at line 76
badge: framework-arduino-avr/libraries/EEPROM/src/EEPROM.h:90: declaration of 'index' shadows a member [-Wshadow]; member at line 105
badge: .pio/libdeps/badge/LoRa/src/LoRa.cpp:298: declaration of 'byte' shadows global 'byte' [-Wshadow]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::trial [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::timeOfDay [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::latencyMs [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::flags [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::rssiDbm [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::snrQuarterDb [-Wmissing-field-initializers]
badge: src/badge/main.cpp:227: missing initializer for BackupRecord::reserved [-Wmissing-field-initializers]
badge: framework-arduino-avr/cores/arduino/new.cpp:59: unused parameter 'tag' [-Wunused-parameter]
badge: framework-arduino-avr/cores/arduino/new.cpp:68: unused parameter 'tag' [-Wunused-parameter]
badge: framework-arduino-avr/cores/arduino/new.cpp:103: unused parameter 'tag' [-Wunused-parameter]
badge: framework-arduino-avr/cores/arduino/new.cpp:106: unused parameter 'tag' [-Wunused-parameter]
gateway: .pio/libdeps/gateway/LoRa/src/LoRa.cpp:298: declaration of 'byte' shadows global 'byte' [-Wshadow]
gateway: .pio/libdeps/gateway/LiquidCrystal_I2C/LiquidCrystal_I2C.cpp:71: unused parameter 'cols' [-Wunused-parameter]
gateway: framework-arduino-avr/cores/arduino/new.cpp:59: unused parameter 'tag' [-Wunused-parameter]
gateway: framework-arduino-avr/cores/arduino/new.cpp:68: unused parameter 'tag' [-Wunused-parameter]
gateway: framework-arduino-avr/cores/arduino/new.cpp:103: unused parameter 'tag' [-Wunused-parameter]
gateway: framework-arduino-avr/cores/arduino/new.cpp:106: unused parameter 'tag' [-Wunused-parameter]
```

The `BackupRecord rec = {0};` aggregate is explicitly zero-initialized; the seven compiler messages are missing-field-initializer warnings, not evidence of uninitialized record bytes. No warning originated in `src/gateway/main.cpp` or `include/`.

### Host test

Command: `test\run_host_test.ps1`

Raw output:

```text
PASS: 4048 checks
host_test_protocol exit code: 0
```

## 5. Scenario walkthroughs

### S1 — TEST trial, matching ACK at 120 ms

`beginTrial()` saves the sent count, samples `t0`, and starts the packet (`src/badge/main.cpp:312-330`). In `serviceRadio()`, `t1` is sampled before byte reading (`:430-438`); a valid ACK with matching sequence and elapsed time at most 5000 ms is accepted (`:441-446`). `finishTrial(true,t1)` computes unsigned latency as 120 ms, marks it on-time (`:345-346`), persists received count (`:347-350`), prints the result (`:414-416`), and appends the record (`:418-423`). TEST state schedules the next start at the previous scheduled start plus 30,000 ms (`:449-459`).

### S2 — No ACK, then next trial

After the deadline, `serviceRadio()` captures `timeoutAt`, finalizes with `got=false`, and sets state to `TEST_GAP` (`src/badge/main.cpp:476-492`). The next start is `scheduledStart += TEST_INTERVAL_MS`, from the previous trial start, not from timeout completion (`:490-492`). The loop starts it once the scheduled time is due (`:823-831`). If loop work runs late, the send occurs on the next loop pass; the schedule itself does not drift.

### S3 — Previous-trial sequence ACK during current trial

For ordinary real-zone trials, the next sequence increments before send (`src/badge/main.cpp:312-315`). A prior sequence therefore fails `ackSeq == activeSeq` (`:441-443`) and is ignored until a matching ACK or timeout. Late ACKs with elapsed time over 5000 ms fail the acceptance check (`:443`). Exception: zone-0 sequence reuse across separate CAL/WALK runs is F2.

### S4 — Two gateway alerts one second apart while a page is showing

Each loop services the current display timer before polling the radio (`src/gateway/main.cpp:140-149`). For each valid alert it sends ACK first, then resets page state, stores this packet's metrics, and shows page 1 (`:170-190`). The second alert replaces the displayed alert and resets its page/hold deadlines; the first alert's remaining display time is discarded. The buzzer timer is likewise restarted (`:191-192`).

### S5 — Badge reboots mid-block

The sent count is persisted before each transmit (`src/badge/main.cpp:312-330`). A valid ACK's received count is persisted before row output/log append (`:344-350,414-423`). Sent/received counts and ring records survive in EEPROM; `loadStore()` restores a checksum-valid header and initializes invalid/corrupt header data (`:71-89`). Block position, `blockDone`, `scheduledStart`, `WAIT_ACK`, and in-flight ACK state are globals initialized in RAM (`:27-51`) and do not resume after reboot. A reset after receive-counter save but before append can leave a count without a row (F3). A packet sent before reset but not finalized remains counted as sent without a result row.

### S6 — Corrupted or foreign packet at gateway

An invalid-length or noncanonical packet fails `parseAlert()`, increments `badPackets`, and returns before ACK/LCD/buzzer/serial result (`src/gateway/main.cpp:166-168`). A foreign sender that transmits a syntactically valid alert is accepted: the format has no authentication or sender allowlist; its ID is merely parsed as 00–99 (`include/protocol.h:42-53`).

### S7 — Button press during TEST's 30-second wait

In `TEST_GAP`, a short press release clears `testBlockActive`, sets state to `IDLE`, and prints `# TEST aborted` (`src/badge/main.cpp:696-704`). If the press happens during `WAIT_ACK`, it is suppressed/ignored (`:675,688-699`). A long press cycles the zone (`:723-731`); the next test start therefore uses the new zone if the block remains active.

### S8 — `millis()` rollover

Elapsed comparisons such as `(uint32_t)(now - scheduledStart)` and `(uint32_t)(millis() - ackDeadline)` use modular unsigned arithmetic and work across normal rollover for the configured intervals, all below 2^31 ms (`src/badge/main.cpp:476-477,824-825`). Signed-difference deadline checks use the same half-range assumption (`src/gateway/main.cpp:73,79,142`). An absolute deadline that wraps exactly to zero collides with inactive sentinels (`src/gateway/main.cpp:142,189-190` and `src/badge/main.cpp:767-768`); this is F1.

## 6. Items requiring hardware

These are NOT VERIFIED by source review or compilation:

| Nano pin | Firmware use | Evidence |
|---|---|---|
| D2 | Badge button, `INPUT_PULLUP` | `include/config.h:5`; `src/badge/main.cpp:667,789`. |
| D3 | LoRa DIO0 | `include/config.h:6`; `include/radio.h:7`. |
| D4 | Badge external status LED | `include/config.h:7`; `src/badge/main.cpp:92,790`. |
| D5 | Gateway / bring-up buzzer | `include/config.h:8`; `src/gateway/main.cpp:94,191`. |
| D9 | LoRa reset | `include/config.h:9`; `include/radio.h:7`. |
| D10 | LoRa NSS/CS | `include/config.h:10`; `include/radio.h:7`. |
| D11 | LoRa MOSI (hardware SPI) | `include/config.h:12`; radio uses the Nano SPI peripheral through `include/radio.h:8`. |
| D12 | LoRa MISO (hardware SPI) | `include/config.h:11`; `include/radio.h:8`. |
| D13 | LoRa SCK and Nano onboard LED | `include/config.h:13`; radio uses hardware SPI at `include/radio.h:8`. D13 is also the onboard LED pin by Nano board design. |
| A0 | Badge battery-divider ADC | `include/config.h:16`; `src/badge/main.cpp:111`. |
| A4/SDA | LCD I2C SDA | `include/config.h:14`; gateway initializes LCD at `src/gateway/main.cpp:96`. |
| A5/SCL | LCD I2C SCL | `include/config.h:15`; gateway initializes LCD at `src/gateway/main.cpp:96`. |

The configured functions use distinct Nano pins; there is no duplicate assignment among the listed external uses. D13's onboard LED is an inherent board-level sharing with SPI SCK, not a second configured firmware output.

- SX1278 receives a clean 3.3 V supply only; common ground; actual module current and decoupling.
- Antenna is attached, is suitable for 433 MHz, and has the specified 3 dBi gain; actual RF range and link behavior.
- Nano 5 V outputs on D9/RST, D10/NSS, D11/MOSI, and D13/SCK are level-shifted to radio-safe levels. D12/MISO and D3/DIO0 are direct 3.3 V radio outputs into Nano inputs and read reliably.
- D13 is hardware SPI SCK and also the Nano onboard LED pin. The badge's external status LED is on D4. Verify the onboard LED loading/board variant does not impair SPI.
- LCD is 16×2, uses A4/SDA and A5/SCL, and its backpack address is actually `0x27` rather than `0x3F` or another address.
- Button D2 is wired to ground and works with `INPUT_PULLUP`; bounce and long/short press behavior match expectations.
- External D4 LED has a series resistor; buzzer on D5 has correct polarity and a driver/current path suitable for the selected buzzer. Firmware pin toggling cannot verify buzzer current or sound.
- Battery divider values/orientation are actually 100 kΩ/100 kΩ, midpoint is on A0, and ADC/bandgap voltage readings and the 3.50 V threshold are accurate.
- Actual button-to-display, ACK latency, timeout timing, LCD page timing, SNR/RSSI values, CAL intervals, and WALK distance/wall behavior.
- EEPROM survives power interruption and its update endurance is adequate in the actual board/environment; source inspection cannot establish brownout behavior.

No hardware verification was performed during this audit.
