"""Check that firmware, parser, README, and calibration workbook stay aligned."""

import csv
import importlib.util
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path
from xml.etree import ElementTree


ROOT = Path(__file__).resolve().parents[1]
CONFIG = (ROOT / "include/config.h").read_text(encoding="utf-8")
BADGE = (ROOT / "src/badge/main.cpp").read_text(encoding="utf-8")
GATEWAY = (ROOT / "src/gateway/main.cpp").read_text(encoding="utf-8")
README = (ROOT / "README.md").read_text(encoding="utf-8")
PARSER_PATH = ROOT / "tools/parse_serial_log.py"
WORKBOOK = ROOT / "docs/Calibration_Log_Template.xlsx"
TOOLS = ROOT / "tools"
SOURCE_FILES = list((ROOT / "src").rglob("*.cpp")) + list(
    (ROOT / "include").rglob("*.h")
)


class ZipWorkbook:
    """Read worksheet scalar cells using only Python's zipfile and XML modules."""

    MAIN_NS = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    REL_NS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    PKG_NS = "http://schemas.openxmlformats.org/package/2006/relationships"

    def __init__(self, path):
        self.archive = zipfile.ZipFile(path)
        self.shared = []
        if "xl/sharedStrings.xml" in self.archive.namelist():
            root = ElementTree.fromstring(self.archive.read("xl/sharedStrings.xml"))
            for item in root.findall("m:si", {"m": self.MAIN_NS}):
                self.shared.append(
                    "".join(x.text or "" for x in item.findall(".//m:t", {"m": self.MAIN_NS}))
                )
        book = ElementTree.fromstring(self.archive.read("xl/workbook.xml"))
        rels = ElementTree.fromstring(self.archive.read("xl/_rels/workbook.xml.rels"))
        targets = {
            rel.attrib["Id"]: rel.attrib["Target"]
            for rel in rels.findall("p:Relationship", {"p": self.PKG_NS})
        }
        self.sheets = {}
        for sheet in book.findall("m:sheets/m:sheet", {"m": self.MAIN_NS}):
            relation = sheet.attrib["{" + self.REL_NS + "}id"]
            target = targets[relation].lstrip("/")
            member = target if target.startswith("xl/") else "xl/" + target
            self.sheets[sheet.attrib["name"]] = self._read_sheet(member)

    def _read_sheet(self, member):
        """Return an address-to-value map for one sheet XML member."""
        root = ElementTree.fromstring(self.archive.read(member))
        cells = {}
        ns = {"m": self.MAIN_NS}
        for cell in root.findall(".//m:sheetData/m:row/m:c", ns):
            address = cell.attrib["r"]
            kind = cell.attrib.get("t")
            if kind == "inlineStr":
                value = "".join(
                    node.text or "" for node in cell.findall(".//m:t", ns)
                )
            else:
                node = cell.find("m:v", ns)
                value = node.text if node is not None else None
                if kind == "s" and value is not None:
                    value = self.shared[int(value)]
                elif kind == "b" and value is not None:
                    value = value == "1"
                elif kind not in ("str", "s") and value is not None:
                    try:
                        value = float(value) if "." in value else int(value)
                    except ValueError:
                        pass
            cells[address] = value
        return cells

    def cell(self, sheet, address):
        """Return one scalar cell, or None when the workbook omits it."""
        return self.sheets[sheet].get(address)

    def close(self):
        """Close the xlsx zip archive."""
        self.archive.close()


def workbook_reader():
    """Open the workbook with openpyxl when installed, otherwise read its ZIP XML."""
    if not WORKBOOK.is_file():
        raise FileNotFoundError(WORKBOOK)
    if importlib.util.find_spec("openpyxl"):
        from openpyxl import load_workbook

        return load_workbook(WORKBOOK, read_only=True, data_only=False)
    return ZipWorkbook(WORKBOOK)


def get_cell(workbook, sheet, address):
    """Read one cell through either supported workbook reader."""
    if isinstance(workbook, ZipWorkbook):
        return workbook.cell(sheet, address)
    return workbook[sheet][address].value


def criterion(workbook, phrase):
    """Find a Criteria row by its visible label and return its numeric value."""
    for row in range(5, 30):
        label = get_cell(workbook, "Criteria", "B{}".format(row))
        if isinstance(label, str) and phrase.lower() in label.lower():
            return get_cell(workbook, "Criteria", "C{}".format(row))
    return None


def value_of(name):
    """Read a C integer constant, including decimal exponent and C suffix forms."""
    match = re.search(r"\b" + re.escape(name) + r"\s*=\s*([^;]+);", CONFIG)
    if not match:
        return None
    raw = match.group(1).strip().removesuffix("UL").removesuffix("U").removesuffix("L")
    try:
        return int(raw, 0)
    except ValueError:
        try:
            return int(float(raw))
        except ValueError:
            return None


def header_fields(value):
    """Return comma-delimited field names from a printed CSV header."""
    return value.split(",") if isinstance(value, str) else []


def source_header(source, value):
    """Check that an exact CSV header literal is printed by source code."""
    escaped = re.escape(value)
    return re.search(r'Serial\.println\(F\("' + escaped + r'"\)\)', source) is not None


def parser_headers():
    """Run all CSV parser modes on existing fixtures and read their actual headers."""
    found = {}
    fixtures = TOOLS / "fixtures"
    with tempfile.TemporaryDirectory(dir=TOOLS) as directory:
        base = Path(directory)
        calls = {
            "timer": ["timer", fixtures / "cal_capture.txt"],
            "close": ["close", fixtures / "cal_capture.txt"],
            "walk": ["walk", "--manifest", fixtures / "walk_manifest.csv"],
            "press": [
                "press",
                fixtures / "press_badge.txt",
                fixtures / "press_gateway.txt",
            ],
        }
        for mode, arguments in calls.items():
            output = base / (mode + ".csv")
            result = subprocess.run(
                [sys.executable, str(PARSER_PATH), *map(str, arguments), "-o", str(output)],
                capture_output=True,
                text=True,
                encoding="utf-8",
            )
            if result.returncode not in (0, 2) or not output.is_file():
                raise RuntimeError("parser {} failed: {}".format(mode, result.stderr))
            with output.open(encoding="utf-8", newline="") as stream:
                found[mode] = next(csv.reader(stream))
    return found


def workbook_header(workbook, sheet, columns):
    """Return the visible raw-data headings and normalize workbook annotations."""
    values = [get_cell(workbook, sheet, "{}5".format(col)) for col in columns]
    return [re.sub(r"\s*\([^)]*\)$", "", x) if isinstance(x, str) else x for x in values]


def check(name, passed, detail):
    """Print one stable PASS/FAIL report line."""
    print("{} {}: {}".format("PASS" if passed else "FAIL", name, detail))
    return bool(passed)


def check_c1():
    """Compare all requested radio and timing constants with their brief values."""
    expected = {
        "LORA_FREQUENCY_HZ": 433000000,
        "LORA_TX_POWER_DBM": 15,
        "LORA_SPREADING_FACTOR": 7,
        "LORA_BANDWIDTH_HZ": 125000,
        "LORA_CODING_RATE": 5,
        "ACK_TIMEOUT_MS": 5000,
        "TEST_INTERVAL_MS": 30000,
        "ON_TIME_LIMIT_MS": 3000,
        "MAX_TRIALS": 250,
        "TEST_TRIALS": 25,
        "PACKET_ALERT_BYTES": 17,
    }
    mismatch = [
        "{}={} expected {}".format(key, value_of(key), value)
        for key, value in expected.items()
        if value_of(key) != value
    ]
    return check("C1", not mismatch, "; ".join(mismatch) if mismatch else "11 radio/timing constants match")


def check_c2(headers):
    """Compare firmware CSV headers with the parser's exact expected strings."""
    try:
        spec = importlib.util.spec_from_file_location("serial_parser", PARSER_PATH)
        parser = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(parser)
        pairs = [
            ("badge", BADGE, parser.BADGE_HEADER),
            ("gateway", GATEWAY, parser.GATEWAY_HEADER),
            ("CAL", BADGE, parser.CAL_HEADER),
        ]
        mismatch = [
            label
            for label, source, value in pairs
            if not source_header(source, value)
        ]
        return check("C2", not mismatch, "badge, gateway, and CAL headers match parser expectations")
    except Exception as error:
        return check("C2", False, "could not compare headers: {}".format(error))


def check_c3(headers, workbook):
    """Compare parser CSV headers and capacities with workbook raw-data ranges."""
    specs = [
        ("timer", "Timer_Check", list("ABCDEFG"), 10),
        ("close", "Close_Range", list("ABCDEFG"), 25),
        ("walk", "Walk_Raw", list("ABCDEFG"), 500),
        ("press", "Press_Display", list("ABCD"), 25),
    ]
    mismatch = []
    for mode, sheet, columns, capacity in specs:
        expected = workbook_header(workbook, sheet, columns)
        actual = headers[mode]
        if actual != expected:
            mismatch.append("{} headers {} != {}".format(mode, actual, expected))
        description = get_cell(workbook, sheet, "A3")
        if not isinstance(description, str) or not re.search(
            r"rows\s+7\s*[-–]\s*{}\b".format(6 + capacity), description, re.I
        ):
            mismatch.append("{} does not document a {} row paste capacity".format(sheet, capacity))
    detail = "parser columns match Timer_Check/Close_Range/Walk_Raw/Press_Display capacities 10/25/500/25"
    return check("C3", not mismatch, "; ".join(mismatch) if mismatch else detail)


def markdown_pin_table(section):
    """Parse pin and connected-to columns from one README markdown table."""
    rows = {}
    for line in section.splitlines():
        match = re.match(r"\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|", line)
        if match and not match.group(1).strip().startswith("---"):
            rows[match.group(1).strip()] = match.group(2).strip()
    return rows


def check_c4():
    """Compare configured Nano pins with README and best-effort wiring HTML labels."""
    badge_part = README.split("### Badge", 1)[1].split("### Gateway", 1)[0]
    gateway_part = README.split("### Gateway", 1)[1].split("## Build and upload", 1)[0]
    badge_table = markdown_pin_table(badge_part)
    gateway_table = markdown_pin_table(gateway_part)
    expected_badge = {
        "D2": ("BUTTON_PIN", 2, "Momentary button"),
        "D3": ("LORA_DIO0_PIN", 3, "SX1278 DIO0"),
        "D4": ("STATUS_LED_PIN", 4, "Status LED"),
        "D9": ("LORA_RESET_PIN", 9, "SX1278 RESET"),
        "D10": ("LORA_NSS_PIN", 10, "SX1278 NSS/CS"),
        "D11": ("LORA_MOSI_PIN", 11, "SX1278 MOSI"),
        "D12": ("LORA_MISO_PIN", 12, "SX1278 MISO"),
        "D13": ("LORA_SCK_PIN", 13, "SX1278 SCK"),
        "A0": ("BATTERY_PIN", 14, "Battery divider"),
    }
    expected_gateway = {
        "D3": ("LORA_DIO0_PIN", 3, "SX1278 DIO0"),
        "D5": ("BUZZER_PIN", 5, "Buzzer"),
        "D9": ("LORA_RESET_PIN", 9, "SX1278 RESET"),
        "D10": ("LORA_NSS_PIN", 10, "SX1278 NSS/CS"),
        "D11": ("LORA_MOSI_PIN", 11, "SX1278 MOSI"),
        "D12": ("LORA_MISO_PIN", 12, "SX1278 MISO"),
        "D13": ("LORA_SCK_PIN", 13, "SX1278 SCK"),
        "A4/SDA": ("I2C_SDA_PIN", 18, "LCD SDA"),
        "A5/SCL": ("I2C_SCL_PIN", 19, "LCD SCL"),
    }
    mismatches = []
    for table, expected in ((badge_table, expected_badge), (gateway_table, expected_gateway)):
        for pin, (constant, number, connection) in expected.items():
            if value_of(constant) != number:
                mismatches.append("{}={} expected {}".format(constant, value_of(constant), number))
            if pin not in table or connection.lower() not in table.get(pin, "").lower():
                mismatches.append("README mapping missing {} -> {}".format(pin, connection))
    guide = (ROOT / "docs/lora_badge_wiring.html").read_text(encoding="utf-8")
    labels = [
        "Nano D2",
        "Nano D3",
        "Nano D4",
        "Nano D5",
        "D9",
        "D10",
        "D11",
        "D13",
        "RST",
        "NSS",
        "MOSI",
        "SCK",
        "Nano D12",
        "Nano A0",
        "Nano A4",
        "Nano A5",
    ]
    missing = [label for label in labels if label not in guide]
    if missing:
        mismatches.append("wiring guide text lacks " + ", ".join(missing))
    return check("C4", not mismatches, "; ".join(mismatches) if mismatches else "pin values and README mappings agree; wiring-guide labels found")


def check_c5():
    """Compare command tokens documented by README with both firmware parsers."""
    badge_commands = set(re.findall(r'commandIs\(cmd, PSTR\("([A-Z]+)"\)\)', BADGE))
    gateway_commands = set(re.findall(r'strcmp_P\(commandLine, PSTR\("([A-Z]+)"\)\)', GATEWAY))
    code = badge_commands | gateway_commands
    documented = set()
    command_table = README.split("| Command |", 1)[1].split("##", 1)[0]
    for row in command_table.splitlines():
        if row.startswith("|") and not row.startswith("|---"):
            first_column = row.split("|")[1]
            for token in re.findall(r"`([^`]+)`", first_column):
                candidate = token.strip().split()[0].upper()
                if re.fullmatch(r"[A-Z]+", candidate):
                    documented.add(candidate)
    missing = sorted(code - documented)
    stale = sorted(documented - code)
    detail = "undocumented {}; stale {}".format(missing or "none", stale or "none")
    return check("C5", not missing and not stale, detail)


def check_c6(workbook):
    """Compare the workbook's brief thresholds with firmware constants."""
    on_time = criterion(workbook, "On-time limit")
    battery = criterion(workbook, "minimum voltage each morning")
    expected_on_time = value_of("ON_TIME_LIMIT_MS") / 1000
    expected_battery = value_of("BATTERY_LOW_MV") / 1000
    mismatch = []
    if on_time != expected_on_time:
        mismatch.append("workbook on-time {} s != firmware {} s".format(on_time, expected_on_time))
    if battery != expected_battery:
        mismatch.append("workbook battery {} V != firmware {} V".format(battery, expected_battery))
    detail = "workbook criteria are 3 s and 3.5 V"
    return check("C6", not mismatch, "; ".join(mismatch) if mismatch else detail)


def check_c7():
    """Check diagnostic prefixes and CSV row field counts against source headers."""
    serial_literals = []
    for path in SOURCE_FILES:
        text = path.read_text(encoding="utf-8")
        serial_literals.extend(re.findall(r'Serial\.print(?:ln)?\(F\("([^"]*)"\)', text))
    bad_messages = [value for value in serial_literals if "#" in value and not value.startswith("#")]
    badge_header = "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms"
    gateway_header = "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms"
    cal_header = "CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB"
    badge_print = BADGE[BADGE.index("void printData"):BADGE.index("// Append one finalized")]
    gateway_print = GATEWAY[GATEWAY.index("void loop()"):]
    cal_start = BADGE.index('Serial.print(F("CAL,"))')
    cal_end = BADGE.index("Serial.println();", cal_start)
    walk_start = BADGE.index('Serial.print(F("WALK,"))')
    walk_end = BADGE.index('Serial.println(got ? F("ok") : F("fail"));', walk_start)
    badge_separators = badge_print.count("Serial.print(',')")
    gateway_separators = gateway_print.count("Serial.print(',')")
    cal_separators = 1 + BADGE[cal_start:cal_end].count("Serial.print(',')")
    walk_separators = 1 + BADGE[walk_start:walk_end].count("Serial.print(',')")
    field_counts = {
        "badge": (len(header_fields(badge_header)), badge_separators + 1),
        "gateway": (len(header_fields(gateway_header)), gateway_separators + 1),
        "CAL": (len(header_fields(cal_header)), cal_separators + 1),
        "WALK": (5, walk_separators + 1),
    }
    mismatch = ["diagnostic literal lacks prefix: {}".format(x) for x in bad_messages]
    for row, (header_count, emitted_count) in field_counts.items():
        if header_count != emitted_count:
            mismatch.append("{} header has {} fields, printer has {}".format(row, header_count, emitted_count))
    detail = "# diagnostics and badge/gateway/CAL/WALK column counts match"
    return check("C7", not mismatch, "; ".join(mismatch) if mismatch else detail)


DELAY_FUNCTION_RE = re.compile(
    r"^\s*(?:[\w:<>]+\s+)+(?P<name>[A-Za-z_]\w*)\s*\([^;]*\)\s*\{\s*(?://.*)?$"
)


DELAY_ALLOWLIST = {
    ("src/badge/main.cpp", "readVcc", "ADC_SETTLE_MS"):
        (1, True, "2 ms ADC reference settling for BATT/STATUS measurement"),
    ("src/badge/main.cpp", "setup", "BOOT_SETTLE_MS"):
        (1, False, "50 ms boot settle before mode sampling"),
    ("src/badge/main.cpp", "setup", "LED_PULSE_MS"):
        (4, False, "radio-init failure indication and startup mode flash intervals"),
    ("src/bringup_badge_io/main.cpp", "readVcc", "ADC_SETTLE_MS"):
        (1, True, "2 ms ADC reference settling for periodic bring-up sample"),
}


def delay_function(lines, index):
    for candidate in reversed(lines[:index + 1]):
        match = DELAY_FUNCTION_RE.match(candidate)
        if match:
            return match["name"]
    return "<unknown>"


def check_c8():
    """Scan embedded source for dynamic String, printf floats, and every delay call."""
    strings = []
    formats = []
    delays = []
    for path in SOURCE_FILES:
        relative = path.relative_to(ROOT).as_posix()
        lines = path.read_text(encoding="utf-8").splitlines()
        for number, line in enumerate(lines, 1):
            if re.search(r"\bString\s+[A-Za-z_]", line):
                strings.append("{}:{}".format(relative, number))
            if "%f" in line:
                formats.append("{}:{}".format(relative, number))
            match = re.search(r"\bdelay\s*\(\s*([A-Za-z_]\w*|\d+[uUlL]*)\s*\)", line)
            if match:
                function = delay_function(lines, number - 1)
                delays.append((relative, function, match[1], number, line.strip()))
    observed = {}
    for path, function, expression, _number, _source in delays:
        key = (path, function, expression)
        observed[key] = observed.get(key, 0) + 1
    unknown = sorted(set(observed) - set(DELAY_ALLOWLIST))
    count_mismatches = [
        (key, observed.get(key, 0), expected[0])
        for key, expected in DELAY_ALLOWLIST.items()
        if observed.get(key, 0) != expected[0]
    ]
    for path, function, expression, number, source in delays:
        key = (path, function, expression)
        if key in DELAY_ALLOWLIST:
            _count, runtime_allowed, reason = DELAY_ALLOWLIST[key]
            marker = "ALLOWED EXCEPTION" if runtime_allowed else "classified"
        else:
            marker, reason = "UNALLOWED", "new or unrecognized delay call"
        print("C8 {} {}:{} {}::{} ({})".format(marker, path, number, function, source, reason))
    no_dynamic = not strings and not formats
    no_unclassified = not unknown and not count_mismatches
    radio_critical_functions = {"beginTrial", "serviceRadio", "loop"}
    no_radio_delay = not any(path in ("src/badge/main.cpp", "src/gateway/main.cpp") and
                             function in radio_critical_functions
                             for path, function, _expression, _number, _source in delays)
    unallowed_loop_delays = [
        (path, function, expression)
        for path, function, expression, _number, _source in delays
        if function in radio_critical_functions and path in ("src/badge/main.cpp", "src/gateway/main.cpp")
        and not DELAY_ALLOWLIST.get((path, function, expression), (0, False, ""))[1]
    ]
    passed = no_dynamic and no_unclassified and no_radio_delay and not unallowed_loop_delays
    issues = []
    if strings:
        issues.append("String objects at " + ", ".join(strings))
    if formats:
        issues.append("%f at " + ", ".join(formats))
    if unallowed_loop_delays:
        issues.append("unallowed runtime delay in " + ", ".join("{}::{}({})".format(*x) for x in unallowed_loop_delays))
    if unknown:
        issues.append("unclassified delay at " + ", ".join("{}::{}({})".format(*x) for x in unknown))
    if count_mismatches:
        issues.append("delay allowlist count mismatch: " + ", ".join(
            "{}::{}({}) observed {}, expected {}".format(*key, found, expected)
            for key, found, expected in count_mismatches))
    return check("C8", passed, "; ".join(issues) if issues else "no String/%f and no loop/radio delay")


def main():
    """Run checks C1-C8, print every result, and fail if any check fails."""
    results = [check_c1()]
    try:
        headers = parser_headers()
        results.append(check_c2(headers))
        workbook = workbook_reader()
        results.append(check_c3(headers, workbook))
        results.append(check_c4())
        results.append(check_c5())
        results.append(check_c6(workbook))
        if isinstance(workbook, ZipWorkbook):
            workbook.close()
    except Exception as error:
        for name in ("C2", "C3", "C4", "C5", "C6"):
            print("FAIL {}: check setup failed: {}".format(name, error))
            results.append(False)
    results.append(check_c7())
    results.append(check_c8())
    passed = sum(results)
    print("SUMMARY: {}/8 checks passed".format(passed))
    return 0 if passed == 8 else 1


if __name__ == "__main__":
    sys.exit(main())
