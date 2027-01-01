#!/usr/bin/env python3
"""Writes the SoupBinTCP golden input: one stream holding all ten packet types.

soup_golden.py OUT
A login under an old epoch is rejected, one under the current epoch is accepted, an order goes out
and is accepted and executed. Written from the SoupBinTCP 3.00 and OUCH 5.0 tables without using
the C++ encoders, whose output the golden test compares with these bytes."""

import sys


def number(value, size):
    return value.to_bytes(size, "big")


def packet(kind, payload=b""):
    return number(1 + len(payload), 2) + kind + payload


def sequence(value):
    return str(value).rjust(20).encode("ascii")


CLORDID = b"0000000701".ljust(14)
PRICE = number(3_235_000, 8)
SYMBOL = b"AAPL".ljust(8)

ENTER_ORDER = (b"O" + number(31, 4) + b"B" + number(100, 4) + SYMBOL + PRICE + b"0" + b"Y" + b"P" + b"N" + b"N"
               + CLORDID + number(0, 2))
ORDER_ACCEPTED = (b"A" + number(36_000_000_031_800, 8) + number(31, 4) + b"B" + number(100, 4) + SYMBOL + PRICE
                  + b"0" + b"Y" + number(7_001, 8) + b"P" + b"N" + b"N" + b"L" + CLORDID + number(0, 2))
ORDER_EXECUTED = (b"E" + number(36_000_000_031_900, 8) + number(31, 4) + number(100, 4) + PRICE + b"R"
                  + number(9_001, 8) + number(0, 2))

PACKETS = [
    packet(b"L", b"darkst" + b"secret".ljust(10) + b"0000000601" + sequence(1)),
    packet(b"J", b"S"),
    packet(b"L", b"darkst" + b"secret".ljust(10) + b"0000000701" + sequence(1)),
    packet(b"A", b"0000000701" + sequence(1)),
    packet(b"+", b"gateway ready"),
    packet(b"R"),
    packet(b"U", ENTER_ORDER),
    packet(b"S", ORDER_ACCEPTED),
    packet(b"S", ORDER_EXECUTED),
    packet(b"H"),
    packet(b"O"),
    packet(b"Z"),
]


def main(argv):
    if len(argv) != 1:
        sys.exit(__doc__)
    assert (len(ENTER_ORDER), len(ORDER_ACCEPTED), len(ORDER_EXECUTED)) == (47, 64, 36)
    with open(argv[0], "wb") as f:
        f.write(b"".join(PACKETS))
    print(f"{len(PACKETS)} packets, {sum(map(len, PACKETS))} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
