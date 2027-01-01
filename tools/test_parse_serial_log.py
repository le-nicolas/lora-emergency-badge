"""Host tests for the Nano serial capture parser."""

import csv
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent
SCRIPT = ROOT / "parse_serial_log.py"
FIXTURES = ROOT / "fixtures"


class ParseSerialLogTests(unittest.TestCase):
    """Exercise each parser mode against captured-format fixture lines."""

    def invoke(self, *args):
        """Run the command-line tool and return output, error, and exit status."""
        return subprocess.run(
            [sys.executable, str(SCRIPT), *map(str, args)],
            capture_output=True,
            text=True,
            encoding="utf-8",
        )

    def test_cal_selects_last_complete_run_and_can_select_earlier(self):
        """CAL parsing honors run boundaries and retains dash placeholders."""
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "timer.csv"
            result = self.invoke("timer", FIXTURES / "cal_capture.txt", "-o", output)
            self.assertEqual(result.returncode, 0, result.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.reader(source))
            self.assertEqual(
                rows[0],
                [
                    "Trial",
                    "StartMs",
                    "EndMs",
                    "Latency_s",
                    "Received",
                    "RSSI_dBm",
                    "SNR_dB",
                ],
            )
            self.assertEqual(rows[1], ["1", "7000", "10000", "3.000", "1", "-90", "-0.50"])
            earlier = self.invoke("close", FIXTURES / "cal_capture.txt", "--run", "1", "-o", output)
            self.assertEqual(earlier.returncode, 0, earlier.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.reader(source))
            self.assertEqual(len(rows), 3)
            self.assertEqual(rows[2][3:], ["-", "0", "-", "-"])

    def test_walk_empty_metrics_on_failure_and_counts_truncated_row(self):
        """WALK failure rows blank signal metrics and malformed lines are skipped."""
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "walk.csv"
            result = self.invoke(
                "walk", "--manifest", FIXTURES / "walk_manifest.csv", "-o", output
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("rows skipped: 1", result.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.reader(source))
            self.assertEqual(rows[1], ["Clear", "1", "1.0", "1000", "-97", "2.25", "1"])
            self.assertEqual(rows[2], ["Clear", "1", "1.0", "3000", "", "", "0"])

    def test_press_joins_by_zone_trial_and_reports_unmatched(self):
        """Press rows are unioned by key and absent measurements are empty."""
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "press.csv"
            result = self.invoke(
                "press",
                FIXTURES / "press_badge.txt",
                FIXTURES / "press_gateway.txt",
                "-o",
                output,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("unmatched badge trial: Zone 2, Trial 2", result.stderr)
            self.assertIn("unmatched gateway trial: Zone 2, Trial 3", result.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.reader(source))
            self.assertEqual(rows[1], ["2", "1", "12.3", "48.2"])
            self.assertEqual(rows[2], ["2", "2", "15.0", ""])
            self.assertEqual(rows[3], ["2", "3", "", "49.1"])

    def test_status_prints_last_match_in_each_file_unchanged(self):
        """STATUS mode preserves the latest raw line from each input."""
        result = self.invoke("status", FIXTURES / "press_badge.txt", FIXTURES / "press_gateway.txt")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(len(lines), 2)
        self.assertTrue(lines[0].endswith("time=00:00:03 free_ram=800"))
        self.assertEqual(lines[1], "# STATUS bad=0 z0=0 z1=0 z2=2 z3=0")

    def test_crlf_and_utf8_bom(self):
        """The input reader accepts CRLF and a UTF-8 BOM."""
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "result.csv"
            result = self.invoke("timer", FIXTURES / "cal_crlf.txt", "-o", output)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_no_matching_rows_returns_two(self):
        """A capture with no rows reports no data and returns status two."""
        with tempfile.TemporaryDirectory() as temporary:
            capture = Path(temporary) / "empty.txt"
            capture.write_text("# nothing here\n", encoding="utf-8")
            output = Path(temporary) / "empty.csv"
            result = self.invoke("timer", capture, "-o", output)
            self.assertEqual(result.returncode, 2)
            self.assertIn("no complete CAL run found", result.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                self.assertEqual(
                    next(csv.reader(source)),
                    [
                        "Trial",
                        "StartMs",
                        "EndMs",
                        "Latency_s",
                        "Received",
                        "RSSI_dBm",
                        "SNR_dB",
                    ],
                )

    def test_cut_off_latest_cal_row_fails_without_falling_back(self):
        with tempfile.TemporaryDirectory() as temporary:
            capture = Path(temporary) / "cut.txt"
            capture.write_text(
                "CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB\n"
                "CAL,1,10,20,0.010,1,-90,1.00\n"
                "CAL,Trial,StartMs,EndMs,Latency_s,Received,RSSI_dBm,SNR_dB\n"
                "CAL,2,20,30,0.010,1,-90\n",
                encoding="utf-8",
            )
            result = self.invoke("timer", capture, "-o", Path(temporary) / "out.csv")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("malformed", result.stderr.lower())

    def test_press_rejects_duplicate_zone_trial_across_sessions(self):
        with tempfile.TemporaryDirectory() as temporary:
            first = Path(temporary) / "session1.txt"
            second = Path(temporary) / "session2.txt"
            first.write_text(
                "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms\n"
                "Zone 1,1,00:00:01,0.100,1,1,-90,1.00,10.0\n",
                encoding="utf-8",
            )
            second.write_text(
                "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms\n"
                "Zone 1,1,00:00:02,0.100,1,1,-90,1.00,11.0\n",
                encoding="utf-8",
            )
            result = self.invoke(
                "press", first, second, "-o", Path(temporary) / "out.csv"
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("duplicate", result.stderr.lower())

    def test_master_joins_badge_and_receiver_and_uses_receiver_metrics(self):
        with tempfile.TemporaryDirectory() as temporary:
            badge = Path(temporary) / "badge.txt"
            receiver = Path(temporary) / "receiver.txt"
            output = Path(temporary) / "master.csv"
            badge.write_text(
                "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms\n"
                "Zone 0,1,00:00:01,0.100,1,1,-80,8.00,10.0\n"
                "Zone 1,1,00:00:02,0.120,1,1,-111,-8.00,12.3\n"
                "Zone 1,2,00:00:03,-,0,0,-,-,13.0\n"
                "Zone 1,3,00:00:04,0.150,1,1,-100,5.00,14.0\n",
                encoding="utf-8",
            )
            receiver.write_text(
                "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms\n"
                "2001,Zone 0,1,-90,1.00,0,48.0\n"
                "2002,Zone 1,1,01,-93,2.25,0,48.2\n"
                "2003,Zone 1,2,01,-88,4.00,0,49.2\n"
                "2004,Zone 2,4,02,-91,-0.50,0,50.0\n",
                encoding="utf-8",
            )
            result = self.invoke("master", badge, receiver, "-o", output)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("unmatched badge trial: Zone 1, Trial 3", result.stderr)
            self.assertIn("unmatched receiver trial: Zone 2, Trial 4", result.stderr)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.reader(source))
            self.assertEqual(
                rows[0],
                ["Zone", "Trial", "TimeSent", "Latency_s", "Received", "OnTime", "RSSI_dBm", "SNR_dB"],
            )
            self.assertEqual(rows[1], ["1", "1", "00:00:02", "0.120", "1", "1", "-93", "2.25"])
            self.assertEqual(rows[2], ["1", "2", "00:00:03", "-", "0", "0", "-", "-"])
            self.assertEqual(rows[3], ["1", "3", "00:00:04", "0.150", "1", "1", "-", "-"])
            self.assertEqual(rows[4], ["2", "4", "", "", "", "", "-91", "-0.50"])

    def test_master_rejects_duplicate_zone_trial_rows(self):
        with tempfile.TemporaryDirectory() as temporary:
            badge = Path(temporary) / "badge.txt"
            receiver = Path(temporary) / "receiver.txt"
            badge.write_text(
                "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms\n"
                "Zone 1,1,00:00:01,0.100,1,1,-90,1.00,10.0\n"
                "Zone 1,1,00:00:02,0.100,1,1,-91,1.00,11.0\n",
                encoding="utf-8",
            )
            receiver.write_text(
                "GwUptimeMs,Zone,Trial,ID,RSSI_dBm,SNR_dB,Duplicate,RxToDisplay_ms\n"
                "2001,Zone 1,2,01,-90,1.00,0,48.0\n"
                "2002,Zone 1,2,01,-91,1.25,0,49.0\n",
                encoding="utf-8",
            )
            output = Path(temporary) / "out.csv"
            result = self.invoke("master", badge, receiver, "-o", output)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("duplicate badge row: Zone 1, Trial 1", result.stderr)
            self.assertIn("duplicate receiver row: Zone 1, Trial 2", result.stderr)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
