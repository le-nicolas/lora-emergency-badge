# One-block test-day checklist

Use one zone and 25 TEST trials for one block. Keep the raw receiver and badge
captures as generated; merge only to a new output path. `log2file` creates a
unique `logs\device-monitor-YYMMDD-HHMMSS.log` file each time a monitor starts.

## Before the block

- Connect the laptop charger. In Windows **Settings → System → Power & battery
  → Screen and sleep**, set sleep to **Never** for the test.
- Attach each antenna before powering its SX1278 radio. Do not run a radio
  without its antenna.
- List ports and identify the receiver CH340 (currently COM7):
  `python -m platformio device list`
- Open the receiver capture and leave this monitor running for the whole block:
  `python -m platformio device monitor --port COM7 --baud 57600 --filter time --filter log2file`
  Note the exact `logs\device-monitor-...log` path printed at startup. The
  gateway header and any startup errors are part of this raw capture.
- Before connecting the badge to USB, unplug its battery **OUT-5V** wire. Find
  its port with `python -m platformio device list`, then open
  `python -m platformio device monitor --port <BADGE_COM> --baud 57600`.
  Send `ZONE 1` (or the assigned zone), then `STATUS` to verify the zone. Do not
  send `SETTIME` for battery operation: a reboot resets the RAM-only clock.
  Close the badge monitor, unplug USB, and restore battery power for the block.

## During the block

- With the badge battery-powered, hold its button through startup to select
  TEST mode. A short press starts the 25-trial block; trials are scheduled 30
  seconds apart. Keep the gateway monitor open and the laptop awake and
  charging. Do not disconnect the gateway or its antenna.
- Record the phone's local time when the badge starts. With no `SETTIME`, badge
  `TimeSent` is uptime since its last restart. Do not cut badge power while a
  trial is being saved.

## After the block

- Stop the gateway monitor with Ctrl+C only after trial 25. Keep its generated
  capture unchanged and note its exact filename.
- Power off the badge and unplug its battery **OUT-5V** wire before USB. Find
  the badge port again with `python -m platformio device list`, then start:
  `python -m platformio device monitor --port <BADGE_COM> --baud 57600 --filter time --filter log2file`
  Wait for startup to finish, type `DUMP`, and press Enter. After the CSV rows
  appear, stop the monitor with Ctrl+C. Keep the generated badge capture
  unchanged; note its exact filename. The DUMP contains the last 80 saved rows.
- Merge only this block, replacing the angle-bracket paths and date with the
  exact filenames/date. Choose a new output filename for each run; the tool
  refuses to overwrite one:
  `python tools\merge_study_logs.py --gateway "logs\device-monitor-<gateway timestamp>.log" --badge "logs\device-monitor-<badge timestamp>.log" --date YYYY-MM-DD --block Zone1-Block1 --zone 1 --first-trial 1 --last-trial 25 --output "logs\merged-zone1-block1-YYYYMMDD.csv"`
- Confirm the tool's written/skipped/duplicate counts and inspect the new CSV.
  Download and merge each block before collecting enough later rows to push it
  out of the badge's 80-row EEPROM log.

## Radio-disconnected dry run

The receiver capture can be exercised without radios; `# LoRa begin failed` is
expected and no packet rows will arrive. The badge firmware also enters an
infinite LED loop when `LoRa.begin()` fails during setup, before it services
serial input. Therefore `DUMP` cannot be obtained from a badge with its radio
disconnected; perform the DUMP step only when the badge radio initializes.
