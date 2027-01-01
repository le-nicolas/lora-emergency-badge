#!/usr/bin/env python3
"""Convert Nano serial captures into workbook-ready CSV rows."""

import argparse
import csv
import re
import sys
from pathlib import Path


CAL_HEADER = "CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB"
BADGE_HEADER = (
    "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"
)
GATEWAY_HEADER = (
    "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"
)


def read_lines(path):
    """Read UTF-8 text, tolerating BOM, replacement characters, and line endings."""
    return Path(path).read_text(encoding="utf-8-sig", errors="replace").splitlines()


def numeric(value, signed=False):
    """Return whether a field is a decimal integer."""
    pattern = r"-?[0-9]+" if signed else r"[0-9]+"
    return re.fullmatch(pattern, value) is not None


def csv_writer(path):
    """Open an output CSV using UTF-8 without a BOM and create its parent folder."""
    output = Path(path)
    output.parent.mkdir(parents=True, exist_ok=True)
    stream = output.open("w", encoding="utf-8", newline="")
    return stream, csv.writer(stream)


def summary(written, skipped):
    """Print the common row counts and return success or no-data exit status."""
    print("rows written: {}; rows skipped: {}".format(written, skipped), file=sys.stderr)
    if written == 0:
        print("no matching rows found", file=sys.stderr)
        return 2
    return 0


def parse_cal(path):
    """Collect CAL runs, separating runs at each firmware CAL header."""
    runs = []
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#"):
            continue
        if line == CAL_HEADER:
            runs.append({"rows": [], "malformed": False})
            continue
        if not line.startswith("CAL,"):
            continue
        if not runs:
            runs.append({"rows": [], "malformed": False})
        fields = line.split(",")
        good = (
            len(fields) == 8
            and fields[0] == "CAL"
            and numeric(fields[1])
            and numeric(fields[2])
            and numeric(fields[3])
            and (fields[4] == "-" or re.fullmatch(r"[0-9]+\.[0-9]{3}", fields[4]))
            and fields[5] in ("0", "1")
            and (fields[6] == "-" or numeric(fields[6], signed=True))
            and (fields[7] == "-" or re.fullmatch(r"-?[0-9]+\.[0-9]{2}", fields[7]))
        )
        if good:
            runs[-1]["rows"].append(fields[1:])
        else:
            skipped += 1
            runs[-1]["malformed"] = True
    return runs, skipped


def run_cal(args):
    """Write the requested CAL run using the timer or close-range columns."""
    try:
        runs, skipped = parse_cal(args.capture)
    except OSError as error:
        print("cannot read capture: {}".format(error), file=sys.stderr)
        runs, skipped = [], 1
    run_rows = []
    index = None
    if args.run is not None and (args.run < 1 or args.run > len(runs)):
        print("requested CAL run {} does not exist".format(args.run), file=sys.stderr)
    elif args.run is not None:
        index = args.run - 1
        if runs[index]["malformed"]:
            print("requested CAL run {} contains a malformed or cut-off row".format(args.run), file=sys.stderr)
    else:
        if runs and runs[-1]["malformed"]:
            print("latest CAL run contains a malformed or cut-off row; refusing to fall back", file=sys.stderr)
        elif runs and runs[-1]["rows"]:
            index = len(runs) - 1
        else:
            print("no complete CAL run found", file=sys.stderr)
    if index is not None:
        if not runs[index]["malformed"]:
            run_rows = runs[index]["rows"]
        else:
            index = None
    if index is not None:
        print(
            "using CAL run {} of {} (firmware has no explicit run-end marker)".format(
                index + 1, len(runs)
            ),
            file=sys.stderr,
        )
    stream, writer = csv_writer(args.output)
    try:
        writer.writerow(
            [
                "Trial",
                "StartMs",
                "EndMs",
                "Latency_s",
                "Received",
                "RSSI_dBm",
                "SNR_dB",
            ]
        )
        writer.writerows(run_rows)
    finally:
        stream.close()
    return summary(len(run_rows), skipped)


def parse_walk_file(path):
    """Read valid WALK live rows and count malformed WALK records."""
    rows = []
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#"):
            continue
        if not line.startswith("WALK,"):
            continue
        fields = line.split(",")
        good = (
            len(fields) == 5
            and fields[0] == "WALK"
            and numeric(fields[1])
            and (fields[2] == "-" or numeric(fields[2], signed=True))
            and (fields[3] == "-" or re.fullmatch(r"-?[0-9]+\.[0-9]{2}", fields[3]))
            and fields[4] in ("ok", "fail")
        )
        if not good or (fields[4] == "ok" and (fields[2] == "-" or fields[3] == "-")):
            skipped += 1
            continue
        rows.append(fields[1:])
    return rows, skipped


def run_walk(args):
    """Join each WALK capture with its manifest condition, step, and distance."""
    skipped = 0
    output_rows = []
    try:
        with Path(args.manifest).open("r", encoding="utf-8-sig", newline="") as source:
            manifest = csv.DictReader(source)
            if manifest.fieldnames != ["file", "condition", "step", "distance_m"]:
                print("invalid manifest header", file=sys.stderr)
                return 2
            for item in manifest:
                if not item or any(item.get(key) is None for key in manifest.fieldnames):
                    skipped += 1
                    continue
                if item["condition"] not in ("Clear", "Wall"):
                    skipped += 1
                    continue
                capture = Path(args.manifest).parent / item["file"]
                try:
                    walk_rows, bad = parse_walk_file(capture)
                except OSError:
                    skipped += 1
                    continue
                skipped += bad
                for uptime, rssi, snr, result in walk_rows:
                    success = result == "ok"
                    output_rows.append(
                        [
                            item["condition"],
                            item["step"],
                            item["distance_m"],
                            uptime,
                            rssi if success else "",
                            snr if success else "",
                            "1" if success else "0",
                        ]
                    )
    except OSError as error:
        print("cannot read manifest: {}".format(error), file=sys.stderr)
        return 2
    stream, writer = csv_writer(args.output)
    try:
        writer.writerow(
            [
                "Condition",
                "Step",
                "Distance_m",
                "Uptime_ms",
                "RSSI_dBm",
                "SNR_dB",
                "OK",
            ]
        )
        writer.writerows(output_rows)
    finally:
        stream.close()
    return summary(len(output_rows), skipped)


def zone_trial(fields, zone_index, trial_index):
    """Parse a row's zone and trial key, returning normalized integer values."""
    if len(fields) <= max(zone_index, trial_index) or not numeric(fields[trial_index]):
        return None
    zone_text = fields[zone_index]
    match = re.fullmatch(r"Zone ([0-3])", zone_text)
    if match is None:
        return None
    return int(match.group(1)), int(fields[trial_index])


def read_press_badge(path):
    """Read badge live-data rows keyed by zone and trial."""
    rows = {}
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#") or line == BADGE_HEADER:
            continue
        if not line.startswith("Zone "):
            continue
        fields = line.split(",")
        key = zone_trial(fields, 0, 1)
        if key is None or len(fields) != 9:
            skipped += 1
            continue
        press = fields[8]
        if press != "-" and not re.fullmatch(r"[0-9]+\.[0-9]+", press):
            skipped += 1
            continue
        rows[key] = press
    return rows, skipped


def read_press_gateway(path):
    """Read gateway live-data rows keyed by zone and trial."""
    rows = {}
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#") or line == GATEWAY_HEADER:
            continue
        if not re.match(r"[0-9]+,", line):
            continue
        fields = line.split(",")
        key = zone_trial(fields, 1, 2) if len(fields) == 8 else None
        if key is None or not numeric(fields[0]):
            skipped += 1
            continue
        rows[key] = fields[7]
    return rows, skipped


def run_press(args):
    """Join badge and gateway timing rows and report keys missing on either side."""
    badge_rows = {}
    gateway_rows = {}
    skipped = 0
    for path in args.captures:
        try:
            badge, bad_badge = read_press_badge(path)
            gateway, bad_gateway = read_press_gateway(path)
        except OSError as error:
            print("cannot read capture {}: {}".format(path, error), file=sys.stderr)
            skipped += 1
            continue
        duplicate = (set(badge) & set(badge_rows)) | (set(gateway) & set(gateway_rows))
        if duplicate:
            rendered = ", ".join("Zone {}, Trial {}".format(*key) for key in sorted(duplicate))
            print("duplicate zone/trial row across sessions: {}".format(rendered), file=sys.stderr)
            skipped += len(duplicate)
            return 2
        badge_rows.update(badge)
        gateway_rows.update(gateway)
        skipped += bad_badge + bad_gateway
    keys = sorted(set(badge_rows) | set(gateway_rows))
    for key in sorted(set(badge_rows) - set(gateway_rows)):
        print("unmatched badge trial: Zone {}, Trial {}".format(*key), file=sys.stderr)
    for key in sorted(set(gateway_rows) - set(badge_rows)):
        print("unmatched gateway trial: Zone {}, Trial {}".format(*key), file=sys.stderr)
    stream, writer = csv_writer(args.output)
    try:
        writer.writerow(["Zone", "Trial", "PressToTx_ms", "RxToDisplay_ms"])
        for zone, trial in keys:
            writer.writerow(
                [
                    zone,
                    trial,
                    badge_rows.get((zone, trial), ""),
                    gateway_rows.get((zone, trial), ""),
                ]
            )
    finally:
        stream.close()
    return summary(len(keys), skipped)


def read_master_badge(path):
    """Read study rows from a badge capture, rejecting duplicate zone/trial keys."""
    rows = {}
    duplicates = set()
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#") or line == BADGE_HEADER:
            continue
        if not line.startswith("Zone "):
            continue
        fields = line.split(",")
        key = zone_trial(fields, 0, 1)
        if key is None or len(fields) != 9:
            skipped += 1
            continue
        if key[0] == 0:
            continue
        if fields[4] not in ("0", "1") or fields[5] not in ("0", "1"):
            skipped += 1
            continue
        if fields[3] != "-" and not re.fullmatch(r"[0-9]+\.[0-9]{3}", fields[3]):
            skipped += 1
            continue
        if key in rows:
            duplicates.add(key)
        else:
            rows[key] = fields[2:6]
    return rows, duplicates, skipped


def read_master_receiver(path):
    """Read receiver rows keyed by zone/trial, retaining receiver-owned metrics."""
    rows = {}
    duplicates = set()
    skipped = 0
    for line in read_lines(path):
        if not line or line.startswith("#") or line == GATEWAY_HEADER:
            continue
        if not re.match(r"[0-9]+,", line):
            continue
        fields = line.split(",")
        key = zone_trial(fields, 1, 2) if len(fields) == 8 else None
        if key is None or not numeric(fields[0]):
            skipped += 1
            continue
        if key[0] == 0:
            continue
        if not numeric(fields[4], signed=True) or not re.fullmatch(
            r"-?[0-9]+\.[0-9]{2}", fields[5]
        ):
            skipped += 1
            continue
        if key in rows:
            duplicates.add(key)
        else:
            rows[key] = fields[4:6]
    return rows, duplicates, skipped


def run_master(args):
    """Join badge study rows with receiver RSSI/SNR and retain unmatched keys."""
    try:
        badge_rows, badge_duplicates, bad_badge = read_master_badge(args.badge)
        receiver_rows, receiver_duplicates, bad_receiver = read_master_receiver(args.receiver)
    except OSError as error:
        print("cannot read capture: {}".format(error), file=sys.stderr)
        return 2

    duplicates_found = False
    for source, duplicates in (("badge", badge_duplicates), ("receiver", receiver_duplicates)):
        for zone, trial in sorted(duplicates):
            print(
                "duplicate {} row: Zone {}, Trial {}".format(source, zone, trial),
                file=sys.stderr,
            )
            duplicates_found = True
    if duplicates_found:
        print("master CSV not written because duplicate keys are ambiguous", file=sys.stderr)
        return 2

    badge_keys = set(badge_rows)
    receiver_keys = set(receiver_rows)
    for zone, trial in sorted(badge_keys - receiver_keys):
        print("unmatched badge trial: Zone {}, Trial {}".format(zone, trial), file=sys.stderr)
    for zone, trial in sorted(receiver_keys - badge_keys):
        print("unmatched receiver trial: Zone {}, Trial {}".format(zone, trial), file=sys.stderr)

    keys = sorted(badge_keys | receiver_keys)
    stream, writer = csv_writer(args.output)
    try:
        writer.writerow(
            ["Zone", "Trial", "TimeSent", "Latency_s", "Received", "OnTime", "RSSI_dBm", "SNR_dB"]
        )
        for key in keys:
            badge = badge_rows.get(key)
            receiver = receiver_rows.get(key)
            if badge is None:
                time_sent = latency = received = on_time = ""
            else:
                time_sent, latency, received, on_time = badge
            if received == "0":
                latency = rssi = snr = "-"
            else:
                rssi, snr = receiver if receiver is not None else ("-", "-")
            writer.writerow([key[0], key[1], time_sent, latency, received, on_time, rssi, snr])
    finally:
        stream.close()
    return summary(len(keys), bad_badge + bad_receiver)


def run_status(args):
    """Print the last raw STATUS line found in each capture."""
    found = 0
    skipped = 0
    for path in args.captures:
        try:
            matches = [line for line in read_lines(path) if line.startswith("# STATUS")]
        except OSError as error:
            print("cannot read capture {}: {}".format(path, error), file=sys.stderr)
            skipped += 1
            continue
        if matches:
            print(matches[-1])
            found += 1
    code = summary(found, skipped)
    return code


def main(argv=None):
    """Parse command-line arguments and dispatch the requested log conversion."""
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="mode", required=True)
    for mode in ("timer", "close"):
        command = subparsers.add_parser(mode)
        command.add_argument("capture")
        command.add_argument("-o", "--output", required=True)
        command.add_argument("--run", type=int)
        command.set_defaults(function=run_cal)
    walk = subparsers.add_parser("walk")
    walk.add_argument("--manifest", required=True)
    walk.add_argument("-o", "--output", required=True)
    walk.set_defaults(function=run_walk)
    press = subparsers.add_parser("press")
    press.add_argument("captures", nargs="+")
    press.add_argument("-o", "--output", required=True)
    press.set_defaults(function=run_press)
    master = subparsers.add_parser("master")
    master.add_argument("badge")
    master.add_argument("receiver")
    master.add_argument("-o", "--output", required=True)
    master.set_defaults(function=run_master)
    status = subparsers.add_parser("status")
    status.add_argument("captures", nargs="+")
    status.set_defaults(function=run_status)
    args = parser.parse_args(argv)
    return args.function(args)


if __name__ == "__main__":
    sys.exit(main())
