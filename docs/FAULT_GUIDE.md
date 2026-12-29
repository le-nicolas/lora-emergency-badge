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
| Gateway receives a malformed alert | `RX` then `REJECT_LEN`, `REJECT_FORMAT`, or `REJECT_SEQ` | Truncated/corrupted packet or protocol mismatch | Compare captured packet length and badge firmware build; inspect radio CRC and interference. |
| Gateway sent ACK; badge timed out | Gateway `ACK_TX`, badge `ACK_TIMEOUT` | Reverse-link loss, gateway transmit issue, badge RX/polling issue, or missing capture | Check both radios and timestamps, then verify the gateway TX result argument and badge capture continuity. The events do not prove RF delivery. |
| ACK reached badge but gateway output is absent | Badge `RX_ACK`; gateway lacks `LCD` or `BUZZ` | LCD/I2C or buzzer path failure, or debug event loss | Check I2C pull-ups/address/bus levels and buzzer driver. A serial event only marks that firmware reached the operation; it cannot prove physical output. |
| EEPROM activity appears around a trial | Badge `EEPROM` | Expected counter/header and result-record writes | Match the event to a trial; inspect `DUMP` and `STATUS`. Serial evidence cannot establish power-cut integrity or cell health. |
| Boot event has no reset detail | `BOOT reset=unknown_bootloader_may_clear_MCUSR` | Nano bootloader reset-cause handling | Use an external reset-cause latch or a bootloader that preserves/reports `MCUSR` if reset classification is required. |

## Remaining review limitations

The following findings were not changed in this pass:

| Limitation | Trigger | Study impact |
|---|---|---|
| Lost or late ACK is a badge failure, with no retry | Gateway accepts an alert but its ACK is lost or arrives after the badge's deadline | Gateway and badge observations can disagree; the badge logs failure even though the gateway received the alert. |
| Gateway state is volatile | Restart the gateway during a session | Per-zone counts and duplicate history restart from zero. |
| EEPROM writes are not power-fail atomic | Remove power during a header save or a record write, especially when the circular log is full | A torn header can cause counters/log metadata to reset; a torn record can damage an older log entry. |
| Runtime peripheral failure has no recovery path | Fail radio/SPI communication or wedge the I2C bus | Radio reception can stop silently; an LCD call can block gateway ACK processing. |
| Continuous serial input can delay polling | Keep serial bytes arriving while a radio packet or ACK is pending | Serial draining can postpone radio service and may contribute to a missed receive window. |
| Gateway accepts any valid device ID from 00 through 99 | Send a valid alert using an ID other than the configured badge ID | Unexpected devices can be ACKed and counted in gateway totals. |
| Button boundary behavior is only partly covered | Repeat presses near debounce, long-press, or ACK completion boundaries | Existing host cases do not establish behavior for all electrical bounce and timing patterns. |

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
