import csv
import tempfile
import unittest
from datetime import date
from pathlib import Path

from tools.merge_study_logs import merge_files


class MergeStudyLogsTests(unittest.TestCase):
    def test_one_block_lost_alert_lost_ack_duplicate_and_restart(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            gateway = root / "device-monitor-270102-100000.log"
            badge = root / "badge-dump.txt"
            output = root / "block-2.csv"
            gateway.write_text(
                "10:05:30.500 > 9000,Zone 1,3,01,-94,0.50,0,48.0\n"
                "10:06:00.220 > 12000,Zone 1,4,01,-97,2.25,0,48.1\n"
                "10:06:00.310 > 12010,Zone 1,4,01,-88,3.00,1,48.1\n"
                "10:10:10.150 > 15000,Zone 1,6,01,-92,3.50,0,48.2\n",
                encoding="utf-8",
            )
            badge.write_text(
                "Zone,Trial,TimeSent,Latency_s,Received,OnTime,RSSI_dBm,SNR_dB,PressToTx_ms\n"
                "Zone 1,1,00:04:30,0.120,1,1,-90,1.00,-\n"
                "Zone 1,2,00:05:00,-,0,0,-,-,-\n"
                "Zone 1,3,00:05:30,-,0,0,-,-,-\n"
                "Zone 1,4,00:06:00,0.120,1,1,-89,1.25,-\n"
                "Zone 1,5,00:00:05,-,0,0,-,-,-\n"
                "Zone 1,6,00:00:10,0.100,1,1,-88,1.50,-\n",
                encoding="utf-8",
            )

            summary = merge_files(
                gateway,
                badge,
                output,
                block_date=date(2027, 1, 2),
                block="Zone1-Block2",
                zone=1,
                first_trial=2,
                last_trial=6,
            )

            self.assertEqual(summary.skipped_older_badge_rows, 1)
            with output.open(newline="", encoding="utf-8") as source:
                rows = list(csv.DictReader(source))
            self.assertEqual(len(rows), 5)
            by_trial = {int(row["Trial"]): row for row in rows}
            self.assertEqual(
                list(rows[0]),
                [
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
                ],
            )
            self.assertEqual(by_trial[2]["Time Sent"], "10:05:00.100")
            self.assertIn("ALERT NOT SEEN BY GATEWAY", by_trial[2]["Flag"])
            self.assertEqual(by_trial[3]["Received"], "0")
            self.assertEqual(by_trial[3]["Latency"], "-")
            self.assertEqual(by_trial[3]["On time"], "0")
            self.assertEqual(by_trial[3]["Gateway RSSI (alert received)"], "-94")
            self.assertIn("ACK LOST", by_trial[3]["Flag"])
            self.assertEqual(by_trial[4]["Time Sent"], "10:06:00.100")
            self.assertEqual(by_trial[4]["Gateway RSSI (alert received)"], "-97")
            self.assertEqual(by_trial[4]["Badge RSSI (ACK received)"], "-89")
            self.assertIn("GATEWAY DUPLICATE", by_trial[4]["Flag"])
            self.assertEqual(by_trial[5]["Time Sent"], "10:10:05.050")
            self.assertIn("BADGE RESTART", by_trial[5]["Flag"])
            self.assertEqual(by_trial[6]["Time Sent"], "10:10:10.050")

    def test_refuses_to_overwrite_output(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            gateway = root / "gateway.log"
            badge = root / "badge.txt"
            output = root / "existing.csv"
            gateway.write_text("", encoding="utf-8")
            badge.write_text("", encoding="utf-8")
            output.write_text("keep this file", encoding="utf-8")
            with self.assertRaises(FileExistsError):
                merge_files(
                    gateway,
                    badge,
                    output,
                    block_date=date(2027, 1, 2),
                    block="Zone1-Block2",
                    zone=1,
                    first_trial=2,
                    last_trial=6,
                )
            self.assertEqual(output.read_text(encoding="utf-8"), "keep this file")


if __name__ == "__main__":
    unittest.main()
