#!/usr/bin/env python3
"""Cuts pieces of a Nasdaq ITCH day file (each message after its 2 byte big endian length), keeping that format.

itch_cut.py DAY OUT --first-per-type N         the first N messages of each type, in file order
itch_cut.py DAY OUT --from-message M --bytes B  whole messages from message M (counted from 0) until B bytes
itch_cut.py DAY OUT --stocks AAPL,MSFT          every message of these stocks, and every message of no stock
itch_cut.py --self-test
The first and the last form read the whole file, a few minutes for a full day."""

import argparse
import os
import sys
import tempfile

CHUNK = 1 << 24


def messages(path, chunk_size=CHUNK):
    """Yields (index, length prefix and message) for every message of the file."""
    index = 0
    held = b""
    with open(path, "rb") as f:
        while True:
            chunk = f.read(chunk_size)
            if not chunk:
                break
            data = held + chunk
            at = 0
            while at + 2 <= len(data):
                length = (data[at] << 8) | data[at + 1]
                if length == 0:
                    raise ValueError(f"zero length at message {index}")
                if at + 2 + length > len(data):
                    break
                yield index, data[at:at + 2 + length]
                index += 1
                at += 2 + length
            held = data[at:]
    if held:
        raise ValueError(f"the file ends inside message {index}")


def first_per_type(day, out, n, chunk_size=CHUNK):
    taken = {}
    with open(out, "wb") as f:
        for _, block in messages(day, chunk_size):
            kind = block[2]
            if taken.get(kind, 0) < n:
                taken[kind] = taken.get(kind, 0) + 1
                f.write(block)
    return taken


def slice_from(day, out, first, limit, chunk_size=CHUNK):
    written = 0
    with open(out, "wb") as f:
        for index, block in messages(day, chunk_size):
            if index < first:
                continue
            if written + len(block) > limit:
                break
            f.write(block)
            written += len(block)
    return written


def of_stocks(day, out, names, chunk_size=CHUNK):
    """Returns each stock's locate. Every message of a stock carries it in bytes 1 and 2, or 0 for no stock."""
    locates = {}
    with open(out, "wb") as f:
        for index, block in messages(day, chunk_size):
            if len(block) < 5:
                raise ValueError(f"message {index} is too short to name a stock")
            locate = block[3:5]
            if block[2] == ord("R"):
                name = block[13:21].decode("ascii").rstrip()
                if name in names:
                    locates[name] = locate
            if locate == b"\0\0" or locate in locates.values():
                f.write(block)
    missing = sorted(set(names) - set(locates))
    if missing:
        raise ValueError(f"the day has no stock {', '.join(missing)}")
    return {name: int.from_bytes(locate, "big") for name, locate in locates.items()}


def self_test_stocks(tmp):
    def block(kind, locate, rest=b""):
        message = kind.encode() + locate.to_bytes(2, "big") + bytes(8) + rest
        return len(message).to_bytes(2, "big") + message

    day, out = os.path.join(tmp, "day"), os.path.join(tmp, "out")
    # Locate 258 shares a byte with 1 and with 2, and AAPLW starts with AAPL
    blocks = [block("S", 0), block("R", 1, b"AAPL    N"), block("R", 2, b"MSFT    N"), block("R", 258, b"AAPLW   N"),
              block("A", 258), block("A", 1), block("V", 0), block("D", 2), block("D", 1), block("S", 0)]
    with open(day, "wb") as f:
        f.write(b"".join(blocks))
    for chunk_size in (1, 7, CHUNK):
        assert of_stocks(day, out, ["AAPL"], chunk_size) == {"AAPL": 1}
        with open(out, "rb") as f:
            assert f.read() == b"".join(blocks[i] for i in (0, 1, 5, 6, 8, 9))
        assert of_stocks(day, out, ["MSFT", "AAPLW"], chunk_size) == {"MSFT": 2, "AAPLW": 258}
        with open(out, "rb") as f:
            assert f.read() == b"".join(blocks[i] for i in (0, 2, 3, 4, 6, 7, 9))
    try:
        of_stocks(day, out, ["AAPL", "AAP"])
        raise AssertionError("a stock the day does not have was accepted")
    except ValueError as error:
        assert "AAP" in str(error) and "AAPL" not in str(error)


def self_test():
    def block(kind, body):
        message = bytes([ord(kind)]) + body
        return len(message).to_bytes(2, "big") + message

    blocks = [block("S", b"\x01"), block("A", b"\x02\x02"), block("A", b"\x03"), block("D", b""),
              block("A", b"\x04"), block("S", b"\x05"), block("A", b"\x06"), block("D", b"\x07"),
              block("S", b"\x08"), block("D", b"\x09")]
    with tempfile.TemporaryDirectory() as tmp:
        day = os.path.join(tmp, "day")
        with open(day, "wb") as f:
            f.write(b"".join(blocks))
        out = os.path.join(tmp, "out")
        # Small chunks put chunk boundaries inside lengths and messages
        for chunk_size in (1, 2, 3, 7, CHUNK):
            assert first_per_type(day, out, 2, chunk_size) == {ord("S"): 2, ord("A"): 2, ord("D"): 2}
            with open(out, "rb") as f:
                assert f.read() == b"".join([blocks[0], blocks[1], blocks[2], blocks[3], blocks[5], blocks[7]])
            wanted = len(blocks[4]) + len(blocks[5])
            assert slice_from(day, out, 4, wanted, chunk_size) == wanted
            with open(out, "rb") as f:
                assert f.read() == blocks[4] + blocks[5]
        with open(day, "ab") as f:
            f.write(b"\x00\x05AB")
        for chunk_size in (1, 7, CHUNK):
            try:
                first_per_type(day, out, 2, chunk_size)
                raise AssertionError("a truncated file was accepted")
            except ValueError:
                pass
        self_test_stocks(tmp)
    print("itch_cut.py: self-test passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("day", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--first-per-type", type=int)
    parser.add_argument("--from-message", type=int)
    parser.add_argument("--bytes", type=int)
    parser.add_argument("--stocks")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not args.day or not args.out:
        parser.error("DAY and OUT are required")
    if args.first_per_type is not None:
        taken = first_per_type(args.day, args.out, args.first_per_type)
        print(" ".join(f"{chr(k)}={v}" for k, v in sorted(taken.items())), f"total={sum(taken.values())}")
    elif args.from_message is not None and args.bytes is not None:
        print(f"wrote {slice_from(args.day, args.out, args.from_message, args.bytes)} bytes")
    elif args.stocks:
        located = of_stocks(args.day, args.out, args.stocks.split(","))
        print(" ".join(f"{name}={locate}" for name, locate in located.items()), f"bytes={os.path.getsize(args.out)}")
    else:
        parser.error("give --first-per-type, --stocks, or --from-message with --bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
