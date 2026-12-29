#!/usr/bin/env python3
"""Correlate badge and gateway debug events by reboot, zone, and trial."""

from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


EVENT_RE = re.compile(
    r"^#(?P<role>[BG]),(?P<ms>\d+),Z(?P<zone>-|[0-3]),T(?P<trial>\d+),"
    r"(?P<code>[A-Z0-9_]+)(?:,(?P<extra>.*))?$"
)


@dataclass(frozen=True)
class Event:
    role: str
    ms: int
    zone: int | None
    trial: int
    reboot: int
    code: str
    extra: str = ""


@dataclass(frozen=True)
class TrialGroup:
    zone: int | None
    trial: int
    badge_reboot: int | None
    gateway_reboot: int | None


def read_events(path: Path, expected_role: str) -> list[Event]:
    events: list[Event] = []
    reboot = -1
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        match = EVENT_RE.match(line.strip())
        if not match or match["role"] != expected_role:
            continue
        if match["code"] == "BOOT":
            reboot += 1
        elif reboot < 0:
            reboot = 0  # Captures may begin after the boot banner.
        events.append(Event(match["role"], int(match["ms"]),
                            None if match["zone"] == "-" else int(match["zone"]),
                            int(match["trial"]), reboot, match["code"], match["extra"] or ""))
    return events


def explain(trial: int, badge: list[Event], gateway: list[Event],
            zone: int | None = None) -> tuple[str, str, str]:
    b = [event for event in badge if event.trial == trial and (zone is None or event.zone == zone)]
    g = [event for event in gateway if event.trial == trial and (zone is None or event.zone == zone)]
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
        detail = f"{rejection.code} {rejection.extra}".strip() if rejection else "reason unavailable"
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


def analyze(badge: list[Event], gateway: list[Event]
            ) -> list[tuple[TrialGroup, tuple[str, str, str]]]:
    badge_groups: dict[tuple[int, int | None, int], list[Event]] = {}
    gateway_groups: dict[tuple[int, int | None, int], list[Event]] = {}
    for event in badge:
        if event.trial > 0:
            badge_groups.setdefault((event.reboot, event.zone, event.trial), []).append(event)
    for event in gateway:
        if event.trial > 0:
            gateway_groups.setdefault((event.reboot, event.zone, event.trial), []).append(event)

    badge_counts: dict[tuple[int | None, int], int] = {}
    gateway_counts: dict[tuple[int | None, int], int] = {}
    for _reboot, zone, trial in badge_groups:
        badge_counts[(zone, trial)] = badge_counts.get((zone, trial), 0) + 1
    for _reboot, zone, trial in gateway_groups:
        gateway_counts[(zone, trial)] = gateway_counts.get((zone, trial), 0) + 1

    results: list[tuple[TrialGroup, tuple[str, str, str]]] = []
    matched_gateway_keys: set[tuple[int, int | None, int]] = set()
    for badge_key, b_events in badge_groups.items():
        b_reboot, zone, trial = badge_key
        candidates = [key for key in gateway_groups if key[1:] == (zone, trial)]
        if badge_counts[(zone, trial)] > 1 or len(candidates) > 1:
            group = TrialGroup(zone, trial, b_reboot, None)
            result = ("reboot correlation ambiguous",
                      "The same zone/trial appears in multiple reboot segments; captures cannot establish which events belong together.",
                      "Check reboot boundaries and compare external timestamps or restart the captures with one synchronized trial at a time.")
        elif candidates:
            gateway_key = candidates[0]
            matched_gateway_keys.add(gateway_key)
            group = TrialGroup(zone, trial, b_reboot, gateway_key[0])
            result = explain(trial, b_events, gateway_groups[gateway_key], zone)
        else:
            group = TrialGroup(zone, trial, b_reboot, None)
            result = explain(trial, b_events, [], zone)
        results.append((group, result))

    for gateway_key, g_events in gateway_groups.items():
        if gateway_key in matched_gateway_keys:
            continue
        g_reboot, zone, trial = gateway_key
        if (zone, trial) in badge_counts:
            continue  # Repeated capture occurrence was already reported as ambiguous.
        group = TrialGroup(zone, trial, None, g_reboot)
        results.append((group, ("gateway event without matching badge trial",
                                "Gateway recorded this zone/trial, but no matching badge event was captured.",
                                "Check the badge capture, badge reboot history, and whether the gateway received a replay.")))

    results.sort(key=lambda item: (item[0].zone is None, item[0].zone or 0,
                                  item[0].trial, item[0].badge_reboot or 0,
                                  item[0].gateway_reboot or 0))
    return results


def main(argv: Iterable[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--badge", type=Path, required=True, help="badge serial capture")
    parser.add_argument("--gateway", type=Path, required=True, help="gateway serial capture")
    args = parser.parse_args(argv)
    badge = read_events(args.badge, "B")
    gateway = read_events(args.gateway, "G")
    if not badge and not gateway:
        print("No recognized debug events found. Check debug builds and captures containing #B/#G records with zone and trial fields.")
        return 2
    for event in badge + gateway:
        if event.code == "RADIO_FAIL":
            role = "badge" if event.role == "B" else "gateway"
            print(f"{role.title()} boot {event.reboot}: radio initialization failed. Check power, SPI wiring, reset/NSS pins, and module; event evidence cannot distinguish wiring from a failed radio.")
    results = analyze(badge, gateway)
    for group, (stage, cause, next_step) in results:
        zone_text = "?" if group.zone is None else str(group.zone)
        badge_boot = "missing" if group.badge_reboot is None else str(group.badge_reboot + 1)
        gateway_boot = "not matched" if group.gateway_reboot is None else str(group.gateway_reboot + 1)
        print(f"Zone {zone_text} trial {group.trial:03d} [badge boot {badge_boot}, gateway boot {gateway_boot}]: stopped at {stage}. {cause} Next: {next_step}")
    if not results:
        print("No trial-numbered events found; only boot/setup events may be present.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
