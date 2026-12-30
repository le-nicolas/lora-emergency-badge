import unittest
from pathlib import Path

if __package__:
    from .diagnose import Event, analyze, explain, notices, read_events
else:
    from diagnose import Event, analyze, explain, notices, read_events


ROOT = Path(__file__).resolve().parent
CAPTURES = ROOT / "fixtures_diagnose"


class DiagnoseSamples(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.badge = read_events(CAPTURES / "badge_capture.txt", "B")
        cls.gateway = read_events(CAPTURES / "gateway_capture.txt", "G")
        cls.results = {group.trial: result for group, result in analyze(cls.badge, cls.gateway)}

    def test_badge_no_tx_after_button(self):
        self.assertEqual(self.results[2][0], "after button acceptance, before TX")

    def test_gateway_did_not_receive(self):
        self.assertEqual(self.results[1][0], "badge ACK timeout; gateway RX absent")

    def test_gateway_rejected_packet(self):
        self.assertEqual(self.results[3][0], "gateway packet validation")
        self.assertIn("REJECT_FORMAT", self.results[3][1])

    def test_ack_missing_at_badge(self):
        self.assertEqual(self.results[4][0], "gateway ACK sent; badge timed out")

    def test_gateway_output_missing_after_ack(self):
        self.assertEqual(self.results[5][0], "after ACK, gateway output")

    def test_successful_observed_path(self):
        self.assertEqual(self.results[7][0], "trial completed through observed stages")

    def test_gateway_rx_without_ack(self):
        self.assertEqual(self.results[8][0], "gateway RX before ACK")

    def test_radio_initialization_failure(self):
        failed_boot = read_events(CAPTURES / "badge_radio_fail.txt", "B")
        self.assertEqual(explain(0, failed_boot, [])[0], "badge radio initialization")

    def test_same_trial_number_in_different_zones_stays_separate(self):
        badge = read_events(CAPTURES / "zone_collision_badge.txt", "B")
        groups = analyze(badge, [])
        keys = [(group.zone, group.trial) for group, _result in groups]
        self.assertEqual(keys, [(1, 1), (2, 1)])

    def test_same_zone_and_trial_after_reboot_stays_in_separate_groups(self):
        badge = read_events(CAPTURES / "reboot_collision_badge.txt", "B")
        groups = analyze(badge, [])
        keys = [(group.badge_reboot, group.zone, group.trial) for group, _result in groups]
        self.assertEqual(keys, [(0, 1, 1), (1, 1, 1)])
        self.assertTrue(all(result[0] == "reboot correlation ambiguous" for _group, result in groups))


class DiagnoseFaults(unittest.TestCase):
    def events(self, role, *items):
        return [Event(role, i, 1, 1, 0, code, extra) for i, (code, extra) in enumerate(items)]

    def test_badge_tx_failure_is_not_rf_loss(self):
        badge = self.events("B", ("TX_START", ""), ("TX_END", "arg=0"), ("ACK_TIMEOUT", ""))
        self.assertEqual(explain(1, badge, [])[0], "badge TX failed")

    def test_gateway_ack_failure(self):
        gateway = self.events("G", ("RX", ""), ("ACK_TX", "arg=0"))
        self.assertEqual(explain(1, [], gateway)[0], "gateway ACK TX failed")

    def test_cut_code_is_flagged(self):
        self.assertIn("cut off", notices(self.events("B", ("RX_AC", "")))[0])


if __name__ == "__main__":
    unittest.main()
