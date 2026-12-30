"""Compile isolated source mutants and verify the host tests reject each one."""

import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
COPIED = ("include", "src", "tools/hostsim", "test")


def copy_project(destination):
    for relative in COPIED:
        source = ROOT / relative
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(source, target)


def replace_once(path, old, new):
    text = path.read_text(encoding="utf-8")
    if text.count(old) != 1:
        raise RuntimeError("expected one mutation point in {}".format(path))
    path.write_text(text.replace(old, new), encoding="utf-8")


def run_mutant(name, source_path, old, new, test_source, scenario=None):
    with tempfile.TemporaryDirectory(prefix="badge_mutant_") as temporary:
        project = Path(temporary)
        copy_project(project)
        replace_once(project / source_path, old, new)
        executable = project / "mutant.exe"
        command = [
            "g++",
            "-std=c++11",
            "-w",
            "-fpermissive",
            "-I" + str(project / "tools/hostsim"),
            "-I" + str(project / "include"),
            str(project / test_source),
            str(project / "tools/hostsim/HostSim.cpp"),
            "-o",
            str(executable),
        ]
        built = subprocess.run(command, capture_output=True, text=True)
        if built.returncode:
            raise RuntimeError("{} mutant did not compile:\n{}".format(name, built.stderr))
        args = [str(executable)] + ([scenario] if scenario else [])
        result = subprocess.run(args, capture_output=True, text=True)
        if result.returncode == 0:
            raise RuntimeError("{} mutant escaped its regression test".format(name))
        print("PASS: {} mutant rejected (exit {})".format(name, result.returncode))


def main():
    badge = "src/badge/main.cpp"
    gateway = "src/gateway/main.cpp"
    run_mutant(
        "wrong ACK sequence",
        badge,
        "bool valid = parsedAck && ackSeq == activeSeq;",
        "bool valid = parsedAck;",
        "test/host_test_badge_diagnostics.cpp",
        "bug12",
    )
    run_mutant(
        "zero latency",
        badge,
        "latency = (uint16_t)(t1 - t0);",
        "latency = 0;",
        "test/host_test_badge_diagnostics.cpp",
        "bug12",
    )
    run_mutant(
        "ignored checksum",
        badge,
        "header.checksum == checksum(header);",
        "true;",
        "test/host_test_badge_diagnostics.cpp",
        "bug12",
    )
    run_mutant(
        "empty gateway ACK",
        gateway,
        "LoRa.print(ack);",
        'LoRa.print("");',
        "test/host_test_gateway.cpp",
    )
    run_mutant(
        "unbounded gateway serial polling",
        gateway,
        "  uint8_t budget = SERIAL_BYTES_PER_LOOP;\n  while (Serial.available() && budget > 0) {\n    --budget;",
        "  while (Serial.available()) {",
        "test/host_test_gateway.cpp",
    )
    print("PASS: all five behavior mutants were caught in temporary copies")


if __name__ == "__main__":
    main()
