"""Calculate LoRa airtime for the project's explicit-header SF7 radio packets."""

import math


SPREADING_FACTOR = 7
BANDWIDTH_HZ = 125000
CODING_RATE_NUMERATOR = 1  # 4/5 is represented by CR=1 in the Semtech formula.
PREAMBLE_SYMBOLS = 8
CRC_ENABLED = 1
IMPLICIT_HEADER = 0
LOW_DATA_RATE_OPTIMIZE = 0


def airtime_ms(payload_bytes):
    """Return theoretical airtime using the Semtech LoRa packet formula."""
    symbol_ms = (2**SPREADING_FACTOR) / BANDWIDTH_HZ * 1000
    numerator = (
        8 * payload_bytes
        - 4 * SPREADING_FACTOR
        + 28
        + 16 * CRC_ENABLED
        - 20 * IMPLICIT_HEADER
    )
    denominator = 4 * (SPREADING_FACTOR - 2 * LOW_DATA_RATE_OPTIMIZE)
    payload_symbols = 8 + max(0, math.ceil(numerator / denominator)) * (
        CODING_RATE_NUMERATOR + 4
    )
    total_symbols = PREAMBLE_SYMBOLS + 4.25 + payload_symbols
    return total_symbols * symbol_ms


def main():
    """Print airtime for the alert and ACK packet payload lengths."""
    for label, payload_bytes in (("alert", 17), ("ACK", 8)):
        print("{}: {} bytes, {:.3f} ms".format(label, payload_bytes, airtime_ms(payload_bytes)))


if __name__ == "__main__":
    main()
