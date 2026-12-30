# Nano LoRa Badge: Engineering Design Walkthrough

This guide starts with the system goal and follows one alert through the badge,
radio link, gateway, acknowledgement, measurements, and saved study data. It
describes the current Nano firmware in this repository. Firmware builds and
host tests do not verify physical radio, wiring, display, buzzer, or battery
behavior.

## 1. Start with the engineering problem

The system is a small measurement instrument. A badge sends one alert for a
manual trial. A gateway records that alert, sends an acknowledgement (ACK),
updates its display, and reports received signal strength and signal-to-noise
ratio. The badge uses the matching ACK to decide whether the trial succeeded
and to calculate latency.

The important outputs are:

- Whether the badge received a matching ACK before its timeout.
- Badge-to-ACK latency and whether it met the 3-second on-time threshold.
- Gateway RSSI and SNR for the received alert.
- `PressToTx_ms` on the badge and `RxToDisplay_ms` on the gateway.
- Per-zone sent and received counts, plus a bounded EEPROM backup of finished
  real-zone rows.

The firmware does not retry alerts. A missing ACK is recorded as a failed
trial, which keeps the measurement interpretable: one button action results
in one attempted alert.

## 2. System picture

```mermaid
flowchart LR
    U[Operator] -->|debounced press or serial command| B[Badge Nano]
    B -->|17-byte alert| R1[433 MHz LoRa link]
    R1 --> G[Gateway Nano]
    G -->|8-byte ACK| R2[433 MHz LoRa link]
    R2 --> B
    G --> L[LCD pages and buzzer]
    B -->|badge CSV and STATUS| S[Serial captures]
    G -->|gateway CSV and STATUS| S
    S --> P[Python log parser]
    P --> C[Workbook raw-data sheets]
    B --> E[EEPROM counters and 80-row ring]
```

The two Nanos are independent endpoints. The badge owns trial initiation and
the sent counter. The gateway owns packet validation, ACK transmission,
receive counts, duplicate tracking, and the LCD/buzzer. The PC is outside the
radio protocol: it captures serial text, then the Python parser converts that
text into workbook-shaped CSV files.

## 3. Design constraints and interfaces

### Radio configuration

Both endpoints use the shared `radioBegin()` function. It applies 433 MHz,
15 dBm, spreading factor 7, 125 kHz bandwidth, coding rate 4/5, CRC, sync word
`0x5A`, and the configured SPI pins. Keeping these settings in shared
configuration reduces the chance that the two endpoints silently disagree.

The `LoRa.parsePacket()` API is polled from each main loop. There is no receive
callback. This makes the receive flow explicit, but loop work and serial
handling can affect when a packet is serviced.

### Fixed packet formats

The alert is exactly 17 bytes:

```text
TEST|Z#|ID##|#seq
```

`Z` is a zone digit from 0 through 3, `ID` is two digits, and `seq` is a
three-digit sequence from 001 through 250. Zone 0 is reserved for CAL/WALK;
zones 1–3 are study zones.

The ACK is exactly 8 bytes:

```text
ACK|#seq
```

The gateway echoes the received sequence. The badge accepts an ACK only when
its format is valid, its sequence equals the active trial sequence, and it
arrives before the configured timeout. Fixed lengths and separators avoid
heap-allocated strings and make malformed packets rejectable before they
change trial counters.

## 4. One manual trial, step by step

1. The badge samples the active-low button. A raw LOW edge records
   `firstEdgeMicros` and starts the debounce interval.
2. If LOW remains stable for 30 ms, MANUAL mode begins one trial immediately;
   it does not wait for release. A later stable release rearms the next press.
   MANUAL long presses do not change the zone; the operator uses `ZONE n`.
3. `beginTrial()` increments the real-zone sent counter and persists the
   header before building or transmitting the alert.
4. Immediately before `LoRa.beginPacket()`, the badge samples its transmit
   timestamp. `PressToTx_ms` is computed from the first raw button edge to
   this point. In MANUAL mode it therefore includes debounce and pre-transmit
   work such as the EEPROM counter save, but not the physical hold time.
5. The badge transmits one alert and enters `WAIT_ACK`. There is no retry.
6. The gateway polls for a packet, reads packet bytes and signal metrics, and
   validates the alert. Invalid data increments its bad-packet count and does
   not take the valid-alert path.
7. For a valid alert, the gateway sends the ACK before its alert-specific LCD
   update, buzzer activation, and CSV row. The loop separately services due
   LCD pages and serial commands before polling the radio.
8. The badge accepts only a matching ACK in time. On success it persists the
   received count, prints its result row, and appends a real-zone result to
   its EEPROM ring. On timeout it records a failed result and does not resend.

### Button timing in TEST mode

TEST mode keeps a distinct interaction: a short press starts a 25-trial block
on debounced release. Trials are scheduled 30 seconds apart. A short press
between ACK waits aborts the block. A long press advances the zone while a
block is not running; during `TEST_GAP`, `WAIT_ACK`, or any state with the
block-active flag set, the zone is locked and the firmware prints one
`# zone locked during a block (abort with a short press first)` diagnostic per
long press. `BLOCK_DONE` and `IDLE` allow zone changes.

## 5. Timing: what each number includes

### `PressToTx_ms`

Start: first observed raw LOW edge. End: immediately before
`LoRa.beginPacket()`. It includes debounce, loop scheduling, and work before
packet start, including the real-zone EEPROM counter save. Because the manual
trial starts on stable LOW, it excludes time spent holding the button after
the press has debounced. TEST and non-button trials display `-` for this field.

### Latency and `OnTime`

The badge records `t0` immediately before packet start. It records `t1` when a
radio packet is available to the ACK parser. `Latency_s` is the elapsed
millisecond interval formatted as seconds with three decimal places.
`Received` is 1 only for a valid, matching, in-time ACK. `OnTime` is 1 when
that latency is at most 3000 ms.

### `RxToDisplay_ms`

The gateway starts this timing when `parsePacket()` first reports the alert
and stops after the first LCD page update. Since the gateway sends the ACK
before updating the display, ACK transmit time is included. Later alternating
RSSI/SNR page updates are not included.

The estimated edge-to-page interval can be organized as:

```text
PressToTx_ms + alert airtime + RxToDisplay_ms
```

Alert airtime is a calculated component, not a timing measurement. Actual RF,
EEPROM, serial, and LCD timing requires bench measurement.

## 6. State and storage design

The badge state machine uses `IDLE`, `WAIT_ACK`, `TEST_GAP`, `BLOCK_DONE`,
`CAL_GAP`, and `WALK_GAP`. State makes it explicit whether an input may start
a trial, whether the radio is waiting for an ACK, or whether a scheduled
operation is active. Timing uses unsigned `millis()` deadline/difference
patterns so timer rollover does not require blocking delays.

EEPROM format version 2 stores two 16-byte packed header copies at addresses
0–15 and 16–31. Each has magic/version, a 16-bit sequence, current zone,
sent/received counters, ring metadata, and XOR checksum. A save invalidates
the older copy, writes bytes 1–15, then commits its magic byte last. Startup
chooses the newest valid copy, so a reset after any header byte leaves the old
or new header usable. The 80 12-byte records occupy addresses 32–991; 992–1023
remain unused. Real-zone sent count is saved before transmission; received
count is saved after an accepted ACK. Finished real-zone rows are appended to
the ring, and new records overwrite the oldest after capacity. A reset during
a record write can still tear that record. CAL and WALK use zone 0 and do not
append those rows to the real-zone backup ring. The live serial capture is
therefore the right place to retain a long study dataset.

The clock set with `SETTIME` is in RAM and unset after every reboot. The badge
prints `# clock not set` and STATUS reports `time=not-set` until SETTIME; this
does not prevent button-started trials. After a TEST interruption, use STATUS
to read the persisted sent count for each zone. Restart a 25-trial block only
when at least 25 slots remain. With fewer slots remaining, boot MANUAL and
press once for each remaining trial, checking STATUS between presses; stop at
250.

## 7. Observability and data flow

Both units print CSV rows and `#`-prefixed diagnostics at 57600 baud. The
badge row reports zone, trial, time, latency, received/on-time flags, RSSI,
SNR, and `PressToTx_ms`. The gateway row reports uptime, zone, trial, ID,
RSSI, SNR, duplicate flag, and `RxToDisplay_ms`.

The parser has `timer`, `close`, `walk`, `press`, and `status` modes. It ignores
diagnostics in CSV modes, skips malformed records rather than inventing data,
and emits CSV headers matching the workbook raw-data columns. Press mode joins
badge and gateway rows by zone plus trial. The workbook formulas still need a
spreadsheet application to recalculate after pasting.

## 8. Verification strategy

Verification is layered so each tool answers a different question:

1. **Host protocol tests** check fixed packet formats, parsers, numeric
   formatting, sequence handling, and clock/latency helpers without Arduino
   hardware.
2. **Python parser tests** check capture formats, CSV schemas, malformed rows,
   and joins between badge and gateway records.
3. **Consistency checks** compare firmware constants, printed headers,
   command documentation, parser columns, and workbook criteria.
4. **PlatformIO builds** compile and link all ten configured environments
   and report static RAM/flash use.
5. **Bench checks** are still needed for RF delivery, actual ACK timing,
   button behavior, display and buzzer operation, power integrity, battery
   readings, and electrical wiring.

Passing a host test or a firmware build is not evidence that the assembled
radios or user interface work. For source-level timing and state details, see
[`SYSTEM_WALKTHROUGH.md`](SYSTEM_WALKTHROUGH.md) and
[`DEBUG_PLAYBOOK.md`](DEBUG_PLAYBOOK.md).

## 9. Repository map

- `include/config.h`: pin assignments, radio configuration, timing, packet,
  storage, and display constants.
- `include/protocol.h`: Arduino-independent packet and numeric helpers.
- `include/radio.h`: common radio setup used by both applications.
- `src/badge/main.cpp`: button handling, state machine, badge radio path,
  counters, commands, measurements, and EEPROM ring.
- `src/gateway/main.cpp`: packet polling/validation, ACK, LCD, buzzer, gateway
  counts, duplicate tracking, and commands.
- `src/bringup_*/main.cpp`: focused I2C, display/buzzer, badge I/O, radio, and
  non-transmitting SPI register checks.
- `tools/parse_serial_log.py`: serial capture to workbook-shaped CSV.
- `tools/consistency_check.py`: source, documentation, parser, and workbook
  consistency checks.
- `test/host_test_protocol.cpp`: host protocol and formatting checks.
- `docs/TRACEABILITY.csv`: requirement-to-code and verification mapping.
