"""Merge one badge DUMP block with its timestamped gateway monitor log."""

import argparse
import csv
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from datetime import date, datetime, time, timedelta
from pathlib import Path


OUTPUT_FIELDS = [
    "Date",
    "Block",
    "Zone",
    "Trial",
    "Time Sent",
    "Latency",
    "Received",
    "On time",
    "Gateway RSSI (alert received)",
    "Gateway SNR (alert received)",
    "Badge RSSI (ACK received)",
    "Badge SNR (ACK received)",
    "Flag",
]
BADGE_HEADER = "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"
GATEWAY_HEADER = "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"
TIMESTAMP_PREFIX = re.compile(r"^(\d{2}:\d{2}:\d{2}\.\d{3}) > (.*)$")
ELAPSED_TIME = re.compile(r"^(\d{2}):(\d{2}):(\d{2})$")
LATENCY = re.compile(r"^\d+\.\d{3}$")
SNR = re.compile(r"^-?\d+\.\d{2}$")
MAX_ANCHOR_SPREAD_SECONDS = 0.5


class MergeInputError(ValueError):
    """Raised for input that cannot be joined without guessing."""


@dataclass
class BadgeRow:
    zone: int
    trial: int
    time_text: str
    uptime_seconds: int
    latency: str
    received: str
    on_time: str
    rssi: str
    snr: str
    segment: int
    reset_flag: str = ""


@dataclass
class GatewayRow:
    zone: int
    trial: int
    timestamp: datetime | None
    rssi: str
    snr: str
    duplicate: bool
    display_ms: str


@dataclass
class MergeSummary:
    written: int
    skipped_older_badge_rows: int
    skipped_other_badge_rows: int
    skipped_gateway_rows: int
    unmatched_gateway_keys: int
    duplicate_gateway_rows: int
    malformed_rows: int


def strip_prefix(line):
    """Remove PlatformIO's line timestamp prefix, if present."""
    match = TIMESTAMP_PREFIX.match(line)
    return (match.group(1), match.group(2)) if match else (None, line)


def parse_gateway_timestamp(text, block_date, clock_state):
    """Convert monitor time-of-day to local datetime, accounting for midnight."""
    if text is None:
        return None
    try:
        parsed = datetime.strptime(text, "%H:%M:%S.%f").time()
    except ValueError:
        return None
    seconds = parsed.hour * 3600 + parsed.minute * 60 + parsed.second
    day_offset = clock_state["day_offset"]
    previous = clock_state["previous_seconds"]
    if previous is not None and seconds < previous and previous - seconds > 12 * 3600:
        day_offset += 1
        clock_state["day_offset"] = day_offset
    clock_state["previous_seconds"] = seconds
    return datetime.combine(block_date + timedelta(days=day_offset), parsed)


def parse_badge_dump(path):
    """Parse the DUMP in its oldest-to-newest EEPROM order."""
    rows = []
    previous_uptime = None
    segment = 0
    malformed = 0
    duplicates = defaultdict(list)
    for line_number, raw in enumerate(Path(path).read_text(encoding="utf-8-sig", errors="replace").splitlines(), 1):
        _, line = strip_prefix(raw)
        if not line or line.startswith("#") or line == BADGE_HEADER:
            continue
        if not line.startswith("Zone "):
            continue
        fields = next(csv.reader([line]))
        if len(fields) != 9:
            malformed += 1
            continue
        match = re.fullmatch(r"Zone ([0-3])", fields[0])
        trial_text = fields[1]
        elapsed_match = ELAPSED_TIME.fullmatch(fields[2])
        latency_ok = fields[3] == "-" or LATENCY.fullmatch(fields[3])
        if (
            match is None
            or not trial_text.isdigit()
            or elapsed_match is None
            or not latency_ok
            or fields[4] not in ("0", "1")
            or fields[5] not in ("0", "1")
        ):
            malformed += 1
            continue
        zone = int(match.group(1))
        trial = int(trial_text)
        if zone == 0:
            continue
        hours, minutes, seconds = map(int, elapsed_match.groups())
        if minutes >= 60 or seconds >= 60:
            malformed += 1
            continue
        uptime = hours * 3600 + minutes * 60 + seconds
        reset_flag = ""
        if previous_uptime is not None and uptime < previous_uptime:
            segment += 1
            if previous_uptime >= 23 * 3600 and uptime <= 3600:
                reset_flag = "UPTIME RESET OR 24H WRAP"
            else:
                reset_flag = "BADGE RESTART"
        previous_uptime = uptime
        rssi = fields[6] if fields[6] == "-" or re.fullmatch(r"-?\d+", fields[6]) else "-"
        snr = fields[7] if fields[7] == "-" or SNR.fullmatch(fields[7]) else "-"
        row = BadgeRow(
            zone,
            trial,
            fields[2],
            uptime,
            fields[3],
            fields[4],
            fields[5],
            rssi,
            snr,
            segment,
            reset_flag,
        )
        duplicates[(zone, trial)].append((row, line_number))
        rows.append(row)

    resolved = {}
    duplicate_keys = set()
    for key, occurrences in duplicates.items():
        first = occurrences[0][0]
        for later, line_number in occurrences[1:]:
            if (
                later.time_text,
                later.latency,
                later.received,
                later.on_time,
                later.rssi,
                later.snr,
            ) != (
                first.time_text,
                first.latency,
                first.received,
                first.on_time,
                first.rssi,
                first.snr,
            ):
                raise MergeInputError(
                    "conflicting badge DUMP rows for Zone {}, Trial {} (line {})".format(
                        key[0], key[1], line_number
                    )
                )
            duplicate_keys.add(key)
        resolved[key] = first
    return rows, resolved, duplicate_keys, malformed


def parse_gateway_log(path, block_date):
    """Parse timestamped gateway CSV rows and retain all duplicate occurrences."""
    rows = defaultdict(list)
    malformed = 0
    clock_state = {"day_offset": 0, "previous_seconds": None}
    for raw in Path(path).read_text(encoding="utf-8-sig", errors="replace").splitlines():
        timestamp_text, line = strip_prefix(raw)
        timestamp = parse_gateway_timestamp(timestamp_text, block_date, clock_state)
        if not line or line.startswith("#") or line == GATEWAY_HEADER:
            continue
        if not re.match(r"^\d+,", line):
            continue
        fields = next(csv.reader([line]))
        if len(fields) != 8:
            malformed += 1
            continue
        zone_match = re.fullmatch(r"Zone ([0-3])", fields[1])
        if (
            zone_match is None
            or not fields[0].isdigit()
            or not fields[2].isdigit()
            or fields[6] not in ("0", "1")
            or not re.fullmatch(r"-?\d+", fields[4])
            or not SNR.fullmatch(fields[5])
        ):
            malformed += 1
            continue
        zone = int(zone_match.group(1))
        if zone == 0:
            continue
        row = GatewayRow(
            zone,
            int(fields[2]),
            timestamp,
            fields[4],
            fields[5],
            fields[6] == "1",
            fields[7],
        )
        rows[(zone, row.trial)].append(row)
    return rows, malformed


def row_time_from_gateway(gateway_row, badge_row):
    """Use the requested laptop line timestamp minus badge latency."""
    if gateway_row is None or gateway_row.timestamp is None or badge_row.latency == "-":
        return None
    return gateway_row.timestamp - timedelta(seconds=float(badge_row.latency))


def choose_gateway_row(rows):
    """Prefer the first non-duplicate receiver row for a repeated study key."""
    if not rows:
        return None, False
    preferred = next((row for row in rows if not row.duplicate), rows[0])
    repeated = len(rows) > 1 or any(row.duplicate for row in rows)
    return preferred, repeated


def format_time(value):
    return value.strftime("%H:%M:%S.%f")[:-3] if value else ""


def merge_files(
    gateway_path,
    badge_path,
    output_path,
    *,
    block_date,
    block,
    zone,
    first_trial,
    last_trial,
):
    """Merge one selected badge block without changing either capture."""
    if Path(output_path).exists():
        raise FileExistsError("output already exists: {}".format(output_path))
    if first_trial < 1 or last_trial < first_trial:
        raise ValueError("trial range must be increasing and start at 1 or above")
    all_badge_rows, badge_by_key, duplicate_badge_keys, badge_malformed = parse_badge_dump(badge_path)
    gateway_by_key, gateway_malformed = parse_gateway_log(gateway_path, block_date)

    selected_badge = {}
    skipped_older = 0
    skipped_other = 0
    for row in all_badge_rows:
        if row.zone == zone and row.trial < first_trial:
            skipped_older += 1
        elif row.zone != zone or row.trial > last_trial:
            skipped_other += 1
        elif first_trial <= row.trial <= last_trial:
            selected_badge[(row.zone, row.trial)] = badge_by_key[(row.zone, row.trial)]
    if not selected_badge:
        raise MergeInputError("badge DUMP has no rows in the selected zone/trial range")

    selected_gateway = {}
    skipped_gateway = 0
    duplicate_gateway_rows = 0
    for key, occurrences in gateway_by_key.items():
        if key[0] != zone or not first_trial <= key[1] <= last_trial:
            skipped_gateway += len(occurrences)
            continue
        selected_gateway[key] = occurrences
        duplicate_gateway_rows += max(0, len(occurrences) - 1)
    unmatched_gateway_keys = sum(1 for key in selected_gateway if key not in selected_badge)

    anchors = defaultdict(list)
    selected_gateway_primary = {}
    gateway_duplicate_keys = set()
    for key, badge_row in selected_badge.items():
        receiver, is_duplicate = choose_gateway_row(selected_gateway.get(key, []))
        selected_gateway_primary[key] = receiver
        if is_duplicate:
            gateway_duplicate_keys.add(key)
        if badge_row.received == "1" and receiver is not None:
            observed_start = row_time_from_gateway(receiver, badge_row)
            if observed_start is not None:
                anchors[badge_row.segment].append(
                    observed_start.timestamp() - badge_row.uptime_seconds
                )

    anchor_offsets = {}
    anchor_counts = {}
    unreliable_segments = set()
    for segment, offsets in anchors.items():
        anchor_offsets[segment] = sorted(offsets)[len(offsets) // 2]
        anchor_counts[segment] = len(offsets)
        if max(offsets) - min(offsets) > MAX_ANCHOR_SPREAD_SECONDS:
            unreliable_segments.add(segment)

    output_rows = []
    for key in sorted(selected_badge, key=lambda item: item[1]):
        badge_row = selected_badge[key]
        receiver = selected_gateway_primary.get(key)
        flags = []
        if badge_row.reset_flag:
            flags.append(badge_row.reset_flag)
        if key in duplicate_badge_keys:
            flags.append("DUPLICATE BADGE DUMP ROW")
        if key in gateway_duplicate_keys:
            flags.append("GATEWAY DUPLICATE")

        sent_at = None
        if badge_row.received == "1" and receiver is not None:
            sent_at = row_time_from_gateway(receiver, badge_row)
            if sent_at is not None:
                flags.append("LINE TIME MINUS BADGE LATENCY")
            else:
                flags.append("GATEWAY TIMESTAMP MISSING")
        elif badge_row.received == "0":
            flags.append("ACK LOST" if receiver is not None else "ALERT NOT SEEN BY GATEWAY")
        else:
            flags.append("GATEWAY ROW MISSING")

        if sent_at is None:
            offset = anchor_offsets.get(badge_row.segment)
            if offset is None:
                flags.append("UNRELIABLE: NO ACK ANCHOR IN THIS UPTIME SEGMENT")
            elif badge_row.segment in unreliable_segments:
                flags.append("UNRELIABLE: ACK ANCHORS DISAGREE")
            else:
                sent_at = datetime.fromtimestamp(offset + badge_row.uptime_seconds)
                if anchor_counts[badge_row.segment] == 1:
                    flags.append("ESTIMATED FROM SINGLE ACK ANCHOR")
                else:
                    flags.append("ESTIMATED FROM ACK ANCHORS")

        output_rows.append(
            {
                "Date": sent_at.strftime("%Y-%m-%d") if sent_at else "",
                "Block": block,
                "Zone": badge_row.zone,
                "Trial": badge_row.trial,
                "Time Sent": format_time(sent_at),
                "Latency": badge_row.latency,
                "Received": badge_row.received,
                "On time": badge_row.on_time,
                "Gateway RSSI (alert received)": receiver.rssi if receiver else "-",
                "Gateway SNR (alert received)": receiver.snr if receiver else "-",
                "Badge RSSI (ACK received)": badge_row.rssi if badge_row.received == "1" else "-",
                "Badge SNR (ACK received)": badge_row.snr if badge_row.received == "1" else "-",
                "Flag": "; ".join(flags),
            }
        )

    output = Path(output_path)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=OUTPUT_FIELDS)
        writer.writeheader()
        writer.writerows(output_rows)

    return MergeSummary(
        len(output_rows),
        skipped_older,
        skipped_other,
        skipped_gateway,
        unmatched_gateway_keys,
        duplicate_gateway_rows,
        badge_malformed + gateway_malformed,
    )


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gateway", required=True, help="timestamped PlatformIO receiver log")
    parser.add_argument("--badge", required=True, help="one badge DUMP capture")
    parser.add_argument("--date", required=True, help="local capture date, YYYY-MM-DD")
    parser.add_argument("--block", required=True, help="block label written to output")
    parser.add_argument("--zone", required=True, type=int, choices=range(1, 4))
    parser.add_argument("--first-trial", required=True, type=int)
    parser.add_argument("--last-trial", required=True, type=int)
    parser.add_argument("-o", "--output", required=True, help="new CSV path; existing files are refused")
    args = parser.parse_args(argv)
    try:
        block_date = date.fromisoformat(args.date)
        result = merge_files(
            args.gateway,
            args.badge,
            args.output,
            block_date=block_date,
            block=args.block,
            zone=args.zone,
            first_trial=args.first_trial,
            last_trial=args.last_trial,
        )
    except (OSError, ValueError) as error:
        print("merge failed: {}".format(error), file=sys.stderr)
        return 2
    print("rows written: {}".format(result.written), file=sys.stderr)
    print("earlier same-zone DUMP rows skipped: {}".format(result.skipped_older_badge_rows), file=sys.stderr)
    print("other out-of-block DUMP rows skipped: {}".format(result.skipped_other_badge_rows), file=sys.stderr)
    print("out-of-block gateway rows skipped: {}".format(result.skipped_gateway_rows), file=sys.stderr)
    print("gateway keys without badge DUMP rows: {}".format(result.unmatched_gateway_keys), file=sys.stderr)
    print("extra duplicate gateway rows: {}".format(result.duplicate_gateway_rows), file=sys.stderr)
    print("malformed input rows skipped: {}".format(result.malformed_rows), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
