#!/usr/bin/env python3
"""Writes the OUCH golden input: each of the twelve messages twice, in one SoupBinTCP stream.

ouch_golden.py OUT
What a strategy thread sends travels in Unsequenced Data packets and what the venue answers in
Sequenced Data packets, which is how a reader tells the directions apart. The first of each pair is
in the form this system sends and the second carries options, except System Event, which has none.
Written from the OUCH 5.0 tables without using the C++ encoders, whose output the golden test
compares with these bytes."""

import sys


def n(value, size):
    return value.to_bytes(size, "big")


def option(tag, value):
    return n(1 + len(value), 1) + n(tag, 1) + value


def appendage(*options):
    return n(sum(map(len, options)), 2) + b"".join(options)


ID = b"0000000701    "
OTHER_ID = b"1234567890    "
AAPL, MSFT = b"AAPL    ", b"MSFT    "
MIN_QUANTITY = option(3, n(100, 4))
POST_ONLY = option(12, b"P")
EXPIRE_TIME = option(15, n(3_600, 4))
USER_REF_INDEX = option(28, n(1, 1))
TIME = 36_000_000_031_800

CLIENT = [
    b"O" + n(31, 4) + b"B" + n(100, 4) + AAPL + n(3_235_000, 8) + b"0YPNN" + ID + appendage(),
    b"O" + n(32, 4) + b"T" + n(999_999, 4) + MSFT + n(1_999_999_900, 8) + b"6ARYC" + OTHER_ID
    + appendage(MIN_QUANTITY, POST_ONLY, EXPIRE_TIME),
    b"U" + n(31, 4) + n(33, 4) + n(250, 4) + n(3_234_900, 8) + b"0YN" + ID + appendage(),
    b"U" + n(32, 4) + n(34, 4) + n(1, 4) + n(0x7FFFFFFF, 8) + b"3NY" + OTHER_ID + appendage(USER_REF_INDEX),
    b"X" + n(33, 4) + n(0, 4),
    b"X" + n(34, 4) + n(50, 4) + appendage(USER_REF_INDEX),
    b"Q",
    b"Q" + appendage(USER_REF_INDEX),
]

VENUE = [
    b"S" + n(14_400_000_000_000, 8) + b"S",
    b"S" + n(72_000_000_000_000, 8) + b"E",
    b"A" + n(TIME, 8) + n(31, 4) + b"B" + n(100, 4) + AAPL + n(3_235_000, 8) + b"0Y" + n(7_001, 8) + b"PNNL" + ID
    + appendage(),
    b"A" + n(TIME + 1, 8) + n(32, 4) + b"E" + n(999_999, 4) + MSFT + n(1_999_999_900, 8) + b"5Z" + n(7_002, 8) + b"OYHD"
    + OTHER_ID + appendage(MIN_QUANTITY, *[USER_REF_INDEX] * 8),
    b"U" + n(TIME + 2, 8) + n(31, 4) + n(33, 4) + b"B" + n(150, 4) + AAPL + n(3_234_900, 8) + b"0Y" + n(7_003, 8)
    + b"PNNL" + ID + appendage(),
    b"U" + n(TIME + 3, 8) + n(32, 4) + n(34, 4) + b"S" + n(1, 4) + MSFT + n(1, 8) + b"EN" + n(7_004, 8) + b"AYOD" + OTHER_ID
    + appendage(POST_ONLY),
    b"C" + n(TIME + 4, 8) + n(33, 4) + n(90, 4) + b"U",
    b"C" + n(TIME + 5, 8) + n(34, 4) + n(1, 4) + b"e" + appendage(USER_REF_INDEX),
    b"E" + n(TIME + 6, 8) + n(33, 4) + n(60, 4) + n(3_234_900, 8) + b"R" + n(9_001, 8) + appendage(),
    b"E" + n(TIME + 7, 8) + n(34, 4) + n(1, 4) + n(2, 8) + b"7" + n(9_002, 8) + appendage(USER_REF_INDEX),
    b"J" + n(TIME + 8, 8) + n(35, 4) + n(0x1D, 2) + ID,
    b"J" + n(TIME + 9, 8) + n(36, 4) + n(0x40, 2) + OTHER_ID + appendage(USER_REF_INDEX),
    b"I" + n(TIME + 10, 8) + n(37, 4),
    b"I" + n(TIME + 11, 8) + n(38, 4) + appendage(USER_REF_INDEX),
    b"Q" + n(TIME + 12, 8) + n(39, 4),
    b"Q" + n(TIME + 13, 8) + n(40, 4) + appendage(USER_REF_INDEX),
]


def main(argv):
    if len(argv) != 1:
        sys.exit(__doc__)
    packets = [n(1 + len(m), 2) + kind + m for kind, messages in ((b"U", CLIENT), (b"S", VENUE)) for m in messages]
    with open(argv[0], "wb") as f:
        f.write(b"".join(packets))
    print(f"{len(packets)} messages, {sum(map(len, packets))} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
