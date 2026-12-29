#!/usr/bin/env python3
"""Correlate badge and gateway # debug events and identify the last observed stage."""

from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


EVENT_RE = re.compile(
    r"^#(?P<role>[BG]),(?P<ms>\d+),(?P<trial>\d+),(?P<code>[A-Z0-9_]+)(?:,(?P<extra>.*))?$"
)


@dataclass(frozen=True)
class Event:
    role: str
    ms: int
    trial: int
    code: str
    extra: str = ""


def read_events(path: Path, expected_role: str) -> list[Event]:
    events: list[Event] = []
    for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        match = EVENT_RE.match(line.strip())
        if not match:
            continue
        if match["role"] != expected_role:
            continue
        events.append(Event(match["role"], int(match["ms"]), int(match["trial"]),
                            match["code"], match["extra"] or ""))
    return events


def explain(trial: int, badge: list[Event], gateway: list[Event]) -> tuple[str, str, str]:
    b = [event for event in badge if event.trial == trial]
    g = [event for event in gateway if event.trial == trial]
    bc = [event.code for event in b]
    gc = [event.code for event in g]
    if "RADIO_FAIL" in bc:
        return "badge radio initialization", "Radio init failed on the badge.", "Check badge power, SPI wiring, reset/NSS pins, and radio module."
    if "TX_START" not in bc:
        if "BTN" not in bc:
            return "before button acceptance", "No accepted-button event was captured.", "Check button wiring, pull-up, debounce, boot mode, and badge capture completeness."
        return "after button acceptance, before TX", "The badge accepted the button but did not record TX start.", "Check badge state/mode and the badge capture for dropped events."
    if "RX" not in gc:
        if "ACK_TIMEOUT" in bc:
            return "badge ACK timeout; gateway RX absent", "The badge timed out and no matching gateway RX was captured.", "Check both captures first; then inspect RF path, gateway radio, and badge TX. Evidence cannot separate RF loss from gateway capture/reset."
        return "after badge TX; gateway RX not yet observed", "Badge TX was recorded, but no matching gateway receive event is present.", "Check gateway capture continuity, radio init, RF path, and trial number. Hardware and software loss are not separable from this evidence."
    if any(code.startswith("REJECT") for code in gc):
        rejection = next((event for event in g if event.code.startswith("REJECT")), None)
        reason = rejection.extra if rejection else ""
        detail = f"{rejection.code} {reason}".strip() if rejection else "reason unavailable"
        return "gateway packet validation", f"Gateway received the trial and rejected it ({detail}).", "Inspect packet length/bytes and compare badge TX output with the protocol format."
    if "ACK_TX" not in gc:
        return "gateway RX before ACK", "Gateway received a valid-looking trial but no ACK_TX event was captured.", "Check gateway capture completeness and gateway execution around ACK transmission; hardware/software cause is unresolved."
    if "RX_ACK" not in bc:
        if "ACK_TIMEOUT" in bc:
            return "gateway ACK sent; badge timed out", "Gateway recorded ACK transmission, but the badge did not record ACK reception.", "Check reverse RF path, badge RX polling, gateway TX result, and capture continuity. Hardware and software causes cannot be separated here."
        return "after gateway ACK; badge ACK not observed", "Gateway recorded ACK transmission but badge has no matching RX_ACK event.", "Check badge capture continuity and the reverse radio path. Evidence cannot distinguish a lost ACK from a badge parser/polling issue."
    if "LCD" not in gc or "BUZZ" not in gc:
        return "after ACK, gateway output", "ACK was recorded; one or more LCD/buzzer completion events are missing.", "Check I2C wiring/bus state and buzzer driver/power; event capture alone cannot prove physical output."
    return "trial completed through observed stages", "Badge and gateway event streams show TX, RX, ACK, and gateway outputs.", "Compare CSV measurements and physical indicators; serial events do not verify RF or display hardware."


def analyze(badge: list[Event], gateway: list[Event]) -> list[tuple[int, tuple[str, str, str]]]:
    trials = sorted({event.trial for event in badge if event.trial > 0} |
                    {event.trial for event in gateway if event.trial > 0})
    return [(trial, explain(trial, badge, gateway)) for trial in trials]


def main(argv: Iterable[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--badge", type=Path, required=True, help="badge serial capture")
    parser.add_argument("--gateway", type=Path, required=True, help="gateway serial capture")
    args = parser.parse_args(argv)
    badge = read_events(args.badge, "B")
    gateway = read_events(args.gateway, "G")
    if not badge and not gateway:
        print("No recognized debug events found. Check that debug environments were used and captures contain #B/#G records.")
        return 2
    for event in badge + gateway:
        if event.code == "RADIO_FAIL":
            role = "badge" if event.role == "B" else "gateway"
            print(f"{role.title()} startup: radio initialization failed. Check power, SPI wiring, reset/NSS pins, and module; event evidence cannot distinguish wiring from a failed radio.")
    for trial, (stage, cause, next_step) in analyze(badge, gateway):
        print(f"Trial {trial:03d}: stopped at {stage}. {cause} Next: {next_step}")
    if not analyze(badge, gateway):
        print("No trial-numbered events found; only boot/setup events may be present.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
