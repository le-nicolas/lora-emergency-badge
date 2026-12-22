"""Generate synthetic firmware-format captures and exercise the real log parser."""

import csv
import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
BASE = Path(__file__).resolve().parent / "fixtures_e2e"
PARSER = Path(__file__).resolve().parent / "parse_serial_log.py"
WORKBOOK = ROOT / "docs/Calibration_Log_Template.xlsx"


def emit(path, lines):
    """Write captured serial text as UTF-8 with CRLF line endings."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(("\r\n".join(lines) + "\r\n").encode("utf-8"))


def cal_rows(count, offset):
    """Return CAL header and rows shaped like badge finishTrial() output."""
    lines = ["CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB"]
    for trial in range(1, count + 1):
        start = offset + (trial - 1) * 30000
        latency = 120 + trial
        lines.append(
            "CAL,{},{},{},{:.3f},1,-{},{}.{}".format(
                trial,
                start,
                start + latency,
                latency / 1000,
                58 + trial % 5,
                1 + trial % 4,
                "25" if trial % 2 else "00",
            )
        )
    return lines


def write_inputs():
    """Create the requested calibration, walk, press, and status capture set."""
    emit(BASE / "cal_10.txt", cal_rows(10, 100000))
    emit(BASE / "cal_25.txt", cal_rows(25, 500000))
    manifest = ["file,condition,step,distance_m"]
    for condition in ("Clear", "Wall"):
        for step in range(1, 6):
            filename = "walk_{}_{}.txt".format(condition.lower(), step)
            manifest.append("{},{},{},{}".format(filename, condition, step, step * 5))
            rows = []
            rssi = -45 - step * 3 - (5 if condition == "Wall" else 0)
            snr = 8.0 - step * 0.25 - (1.0 if condition == "Wall" else 0.0)
            for packet in range(1, 11):
                uptime = step * 100000 + packet * 2000
                if packet == 10:
                    rows.append("WALK,{},-,-,fail".format(uptime))
                else:
                    rows.append("WALK,{},{},{:.2f},ok".format(uptime, rssi, snr))
            emit(BASE / filename, rows)
    emit(BASE / "walk_manifest.csv", manifest)

    badge = [
        "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"
    ]
    gateway = [
        "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"
    ]
    for trial in range(1, 26):
        failed = trial % 5 == 0
        seconds = trial - 1
        time_text = "07:{:02d}:{:02d}".format(seconds // 60, seconds % 60)
        if failed:
            badge.append(
                "Zone 3,{},{},-,0,0,-,-,{}.{}".format(
                    trial, time_text, 38 + trial % 5, trial % 10
                )
            )
            continue
        latency_ms = 140 + trial
        rssi = -62 - (trial % 4)
        snr = 2.25 if trial % 2 else 1.50
        badge.append(
            "Zone 3,{},{},{:.3f},1,1,{},{:.2f},{}.{}".format(
                trial, time_text, latency_ms / 1000, rssi, snr, 38 + trial % 5, trial % 10
            )
        )
        gateway.append(
            "{},Zone 3,{},01,{},{:.2f},0,5.2".format(
                200000 + trial * 30000, trial, rssi, snr
            )
        )
    badge.extend(
        [
            "# STATUS mode=MANUAL zone=3 z1 sent=0 recv=0 z2 sent=0 recv=0 z3 sent=25 recv=20 battery_v=4.050 time=07:01:00 free_ram=812",
        ]
    )
    gateway.append("# STATUS bad=0 z0=0 z1=0 z2=0 z3=20")
    emit(BASE / "badge_block_25.txt", badge)
    emit(BASE / "gateway_block_25.txt", gateway)


def run_parser(mode, args, output=None):
    """Run one real parser mode and return its process result."""
    command = [sys.executable, str(PARSER), mode, *map(str, args)]
    if output is not None:
        command.extend(["-o", str(output)])
    return subprocess.run(command, capture_output=True, text=True, encoding="utf-8")


def csv_rows(path):
    """Read one parser result as CSV records."""
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.reader(stream))


def paste_into_workbook(outputs):
    """Copy the supplied workbook and paste parser rows into its four raw ranges."""
    from openpyxl import load_workbook

    copied = BASE / "Calibration_Log_Template_E2E.xlsx"
    shutil.copy2(WORKBOOK, copied)
    workbook = load_workbook(copied)
    targets = [
        ("timer", "Timer_Check", 1, 7),
        ("close", "Close_Range", 1, 7),
        ("walk", "Walk_Raw", 1, 7),
        ("press", "Press_Display", 1, 4),
    ]
    for mode, sheet_name, first_col, field_count in targets:
        sheet = workbook[sheet_name]
        rows = csv_rows(outputs[mode])[1:]
        for row_index, values in enumerate(rows, start=7):
            if len(values) != field_count:
                raise ValueError("{} row {} has {} fields".format(mode, row_index, len(values)))
            for col_offset, value in enumerate(values):
                cell = sheet.cell(row=row_index, column=first_col + col_offset)
                if value == "":
                    cell.value = None
                elif re.fullmatch(r"-?[0-9]+", value):
                    cell.value = int(value)
                elif re.fullmatch(r"-?[0-9]+\.[0-9]+", value):
                    cell.value = float(value)
                else:
                    cell.value = value
    workbook.calculation.fullCalcOnLoad = True
    workbook.calculation.forceFullCalc = True
    workbook.calculation.calcMode = "auto"
    workbook.save(copied)
    workbook.close()
    return copied


def main():
    """Generate the E1 data set, run every parser mode, and check row contracts."""
    BASE.mkdir(parents=True, exist_ok=True)
    output_dir = BASE / "out"
    output_dir.mkdir(parents=True, exist_ok=True)
    write_inputs()
    tests = []
    specifications = [
        ("timer", [BASE / "cal_10.txt"], 10, 7),
        ("close", [BASE / "cal_25.txt"], 25, 7),
        ("walk", ["--manifest", BASE / "walk_manifest.csv"], 100, 7),
        (
            "press",
            [BASE / "badge_block_25.txt", BASE / "gateway_block_25.txt"],
            25,
            4,
        ),
    ]
    outputs = {}
    for mode, arguments, expected_rows, expected_fields in specifications:
        output = output_dir / (mode + ".csv")
        result = run_parser(mode, arguments, output)
        rows = csv_rows(output) if output.exists() else []
        passed = (
            result.returncode == 0
            and len(rows) == expected_rows + 1
            and all(len(row) == expected_fields for row in rows)
        )
        tests.append(passed)
        print(
            "{} E1 {}: {} data rows, {} columns, parser exit {}".format(
                "PASS" if passed else "FAIL",
                mode,
                max(0, len(rows) - 1),
                expected_fields,
                result.returncode,
            )
        )
        if result.stderr:
            print("{} stderr: {}".format(mode, result.stderr.strip().replace("\n", " | ")))
        outputs[mode] = output

    status = run_parser("status", [BASE / "badge_block_25.txt", BASE / "gateway_block_25.txt"])
    status_lines = status.stdout.splitlines()
    passed_status = status.returncode == 0 and len(status_lines) == 2 and all(
        line.startswith("# STATUS") for line in status_lines
    )
    tests.append(passed_status)
    print("{} E1 status: {} raw STATUS lines".format("PASS" if passed_status else "FAIL", len(status_lines)))

    try:
        copy = paste_into_workbook(outputs)
        tests.append(True)
        print("PASS E1 workbook paste: copied to {}".format(copy.relative_to(ROOT).as_posix()))
        print("SKIP E1 Summary recalculation: openpyxl writes formulas but does not calculate them; no spreadsheet engine is available")
    except Exception as error:
        tests.append(False)
        print("FAIL E1 workbook paste: {}".format(error))
    print("SUMMARY: {}/6 E1 checks passed".format(sum(tests)))
    return 0 if all(tests) else 1


if __name__ == "__main__":
    sys.exit(main())
