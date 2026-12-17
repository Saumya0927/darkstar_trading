#!/usr/bin/env python3
"""Cuts pieces of a Nasdaq ITCH day file (each message after its 2 byte big endian length), keeping that format.

itch_cut.py DAY OUT --first-per-type N         the first N messages of each type, in file order
itch_cut.py DAY OUT --from-message M --bytes B  whole messages from message M (counted from 0) until B bytes
itch_cut.py --self-test
The first form reads the whole file, a few minutes for a full day."""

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
        # Small chunks put chunk boundaries inside lengths and messages.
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
    print("itch_cut.py: self-test passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("day", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--first-per-type", type=int)
    parser.add_argument("--from-message", type=int)
    parser.add_argument("--bytes", type=int)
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
    else:
        parser.error("give --first-per-type, or --from-message with --bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
