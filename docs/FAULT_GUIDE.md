# Fault guide

Build `badge_debug` and `gateway_debug` for coded serial traces. The default
`badge` and `gateway` environments do not enable these events. Capture each
serial port at 57600 baud and pass the two files to:

```text
python tools/diagnose.py --badge badge.txt --gateway gateway.txt
```

Events use `#B,ms,Zzone,Ttrial,CODE,...` for the badge and
`#G,ms,Zzone,Ttrial,CODE,...` for the gateway. `Z-` means the event has no
trial zone. `ms` is local uptime, not synchronized between boards. Startup
events use trial zero. The analyzer starts a new boot segment at every `BOOT`
event independently for each capture. It correlates by zone and trial only
when those values occur in one boot segment per device; repeated zone/trial
pairs across reboot segments are reported as ambiguous. The badge queues stage
events and prints them after its ACK or timeout result. The gateway queues
valid packet events and prints only after sending its ACK. Malformed packets
are reported after rejection. No dynamic `String` is used.

`BOOT reset=unknown_bootloader_may_clear_MCUSR` means the sketch cannot
reliably identify reset cause: a standard Nano bootloader may clear `MCUSR`
before `setup()`. `TRACE_DROP` means the fixed event queue filled; do not infer
that omitted stages did not happen. `arg` is a compact detail: packet length for
RX/reject events, 1/0 for TX result, and 1/0 for EEPROM header/record or
buzzer/LCD action as applicable. Zone is in the `Z` field.

## Symptoms and checks

| Symptom | Event evidence | Likely cause | How to confirm |
|---|---|---|---|
| Badge starts but cannot transmit | `RADIO_FAIL` | SX1278 power, SPI wiring, NSS/reset, or module issue | Check 3.3 V at the radio, shared ground, pins, and radio bring-up sketch. Event evidence cannot distinguish wiring from a failed module. |
| Button press produces no trial | No `BTN`, or `BTN` without `TX_START` | Button path/mode/state issue, or capture gap | Check pull-up/button wiring, boot mode, current badge state, then repeat with a continuous capture. |
| Badge TX has no gateway RX | `TX_START`/`TX_END`, no matching gateway `RX` | RF loss, gateway radio/init issue, or incomplete capture | Check gateway `RADIO_OK`, both capture timelines, antennas, frequency/configuration, and distance. Software and hardware loss cannot be separated from this evidence alone. |
| Badge TX failed | Badge `TX_END` with result `0`, followed by `# TX timeout` | SPI polling saw TX_DONE absent at the deadline or the radio left TX mode (including reset); radio was reinitialized | Check supply, reset/NSS/SPI wiring and radio module; a host test cannot identify the physical cause. |
| Gateway ACK deadline expired | `ACK_TX` result `0`, followed by `# ACK TX timeout` | Radio did not complete ACK transmission before 250 ms | Check gateway supply, reset/NSS/SPI wiring and radio module; gateway still logs the received alert, but badge delivery may fail. |
| Gateway receives a malformed alert | `RX` then `REJECT_LEN`, `REJECT_FORMAT`, or `REJECT_SEQ` | Truncated/corrupted packet or protocol mismatch | Compare captured packet length and badge firmware build; inspect radio CRC and interference. |
| Gateway sent ACK; badge timed out | Gateway `ACK_TX`, badge `ACK_TIMEOUT` | Reverse-link loss, gateway transmit issue, badge RX/polling issue, or missing capture | Check both radios and timestamps, then verify the gateway TX result argument and badge capture continuity. The events do not prove RF delivery. |
| ACK reached badge but gateway output is absent | Badge `RX_ACK`; gateway lacks `LCD` or `BUZZ` | LCD/I2C or buzzer path failure, or debug event loss | Check I2C pull-ups/address/bus levels and buzzer driver. A serial event only marks that firmware reached the operation; it cannot prove physical output. |
| EEPROM activity appears around a trial | Badge `EEPROM` | Expected counter/header and result-record writes | Match the event to a trial; inspect `DUMP` and `STATUS`. Serial evidence cannot establish power-cut integrity or cell health. |
| Boot event has no reset detail | `BOOT reset=unknown_bootloader_may_clear_MCUSR` | Nano bootloader reset-cause handling | Use an external reset-cause latch or a bootloader that preserves/reports `MCUSR` if reset classification is required. |

## Remaining review limitations

The remaining findings and operational limits are:

| Limitation | Trigger | Study impact |
|---|---|---|
| Lost or late ACK is a badge failure, with no retry | Gateway accepts an alert but its ACK is lost or arrives after the badge's deadline | Gateway and badge observations can disagree; the badge logs failure even though the gateway received the alert. |
| Gateway state is volatile | Restart the gateway during a session | Per-zone counts and duplicate history restart from zero. |
| EEPROM result record is not power-fail atomic | Remove power during the 12-byte record append | The record being written can be torn; a reset after CSV output and before append can leave no matching backup row. Two checksummed headers preserve counters and ring metadata through interrupted header saves. |
| Runtime LCD/I2C failure has no recovery path | Wedge the gateway I2C bus | An LCD call can block gateway ACK processing; serial/host tests cannot model every bus hang. |
| TX hardware failure cause is ambiguous | Radio misses TX_DONE until the 250 ms deadline | Firmware reports timeout and reinitializes, but cannot distinguish power, wiring, SPI, or radio silicon failure. |
| Gateway accepts any valid device ID from 00 through 99 | Send a valid alert using an ID other than the configured badge ID | Unexpected devices can be ACKed and counted in gateway totals. |
| Exact timer rollover boundaries are not host-tested | Start button, ACK, TX, or display deadlines across `millis()`/`micros()` rollover | Source uses rollover-safe differences, but precise wrap-boundary behavior still needs hardware or dedicated simulation coverage. |
| TEST block progress is not persisted | Reboot during a 25-trial block | Check badge `STATUS`; resume from each zone's persisted sent count. Start a new 25-trial block only with at least 25 slots remaining. For fewer than 25 remaining, boot MANUAL and press once per remaining trial, checking STATUS between presses; stop at 250. |
| Software clock is RAM-only | Reboot badge | `# clock not set` appears until `SETTIME`; button-started trials remain available, but their displayed times are not wall-clock values until the clock is set. |

Unsigned timer differences appear rollover-safe by inspection, but host tests do
not cover exact `millis()` or `micros()` rollover boundaries. None of these
limitations has been hardware verified.

## Debug build cost and timing

PlatformIO AVR size reports for the tested builds:

| Image | SRAM | Flash |
|---|---:|---:|
| badge | 426 B | 14,060 B |
| badge_debug | 598 B | 15,072 B |
| gateway | 629 B | 11,004 B |
| gateway_debug | 799 B | 12,180 B |

The badge debug image adds 172 B SRAM and the gateway debug image adds 170 B.
The trace queue itself reserves 12
records of 9 bytes plus two one-byte counters (110 B); the remainder is
debug-only state/compiler layout. Queue calls add timestamp and memory-write work but do
not write serial data in the badge's `t0` to `t1` interval or between gateway
receive and ACK. On a 16 MHz ATmega328P, timestamping and enqueuing one event is
estimated at roughly 5–15 microseconds. Badge `TX_START` enqueue occurs after
`t0`, so radio start is delayed by that amount in debug builds. Serial flushes
happen after the badge trial result or gateway ACK. This timing estimate has
not been measured on hardware.
