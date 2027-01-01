#!/usr/bin/env python3
"""Packs messages in the day file's format (each after its 2 byte big endian length) into MoldUDP64 packets.

mold_pack.py MESSAGES OUT [--session DARKSTAR01] [--first 1] [--limit 1400]
mold_pack.py --self-test
Each packet holds as many messages as fit in the limit, in order, numbered from --first. A heartbeat
and an end of session packet follow, both carrying the next sequence number. OUT holds every
packet after its own 2 byte big endian length, so the day reader can split them. Written from the
MoldUDP64 1.00 specification, apart from the packer it checks."""

import argparse
import os
import sys
import tempfile

HEADER = 20
HEARTBEAT = 0
END_OF_SESSION = 0xFFFF


def read_messages(data):
    """Splits bytes in the day file's format into messages."""
    out = []
    at = 0
    while at < len(data):
        if at + 2 > len(data):
            raise ValueError(f"half a length at byte {at}")
        length = int.from_bytes(data[at:at + 2], "big")
        if at + 2 + length > len(data):
            raise ValueError(f"the message at byte {at} runs past the end")
        out.append(data[at + 2:at + 2 + length])
        at += 2 + length
    return out


def header(session, sequence, count):
    if len(session) != 10:
        raise ValueError("a session is 10 characters")
    return session.encode("ascii") + sequence.to_bytes(8, "big") + count.to_bytes(2, "big")


def pack(messages, session, first, limit):
    """Returns the packets: each as full as the limit allows, then a heartbeat and an end of session."""
    packets = []
    sequence = first
    i = 0
    while i < len(messages):
        blocks = []
        used = HEADER
        while i < len(messages) and len(blocks) < END_OF_SESSION - 1:
            block = len(messages[i]).to_bytes(2, "big") + messages[i]
            if used + len(block) > limit:
                break
            blocks.append(block)
            used += len(block)
            i += 1
        if not blocks:
            raise ValueError(f"message {i} is too long for a {limit} byte packet")
        packets.append(header(session, sequence, len(blocks)) + b"".join(blocks))
        sequence += len(blocks)
    packets.append(header(session, sequence, HEARTBEAT))
    packets.append(header(session, sequence, END_OF_SESSION))
    return packets


def framed(packets):
    return b"".join(len(p).to_bytes(2, "big") + p for p in packets)


def self_test():
    day = lambda *bodies: b"".join(len(b).to_bytes(2, "big") + b for b in bodies)
    messages = read_messages(day(b"abc", b"", b"defgh", b"ij"))
    assert messages == [b"abc", b"", b"defgh", b"ij"]
    # 20 + 5 + 2 fills 27 bytes, so the 7 byte block of defgh starts the next packet
    packets = pack(messages, "SESSION001", 41, 27)
    s = b"SESSION001"
    assert packets == [
        s + (41).to_bytes(8, "big") + b"\x00\x02" + b"\x00\x03abc" + b"\x00\x00",
        s + (43).to_bytes(8, "big") + b"\x00\x01" + b"\x00\x05defgh",
        s + (44).to_bytes(8, "big") + b"\x00\x01" + b"\x00\x02ij",
        s + (45).to_bytes(8, "big") + b"\x00\x00",
        s + (45).to_bytes(8, "big") + b"\xff\xff",
    ], packets
    assert read_messages(framed(packets)) == packets
    # A count of 0xFFFF would read as end of session, so a packet stops one message short of it
    many = pack([b""] * END_OF_SESSION, "SESSION001", 1, HEADER + 2 * END_OF_SESSION)
    assert [int.from_bytes(p[18:20], "big") for p in many] == [END_OF_SESSION - 1, 1, HEARTBEAT, END_OF_SESSION]
    for bad in (b"\x00", b"\x00\x03ab"):
        try:
            read_messages(bad)
            raise AssertionError(f"{bad!r} was accepted")
        except ValueError:
            pass
    try:
        pack([b"x" * 6], "SESSION001", 1, 27)
        raise AssertionError("a message longer than the packet was accepted")
    except ValueError:
        pass
    with tempfile.TemporaryDirectory() as tmp:
        source = os.path.join(tmp, "in")
        with open(source, "wb") as f:
            f.write(day(b"abc", b"", b"defgh", b"ij"))
        out = os.path.join(tmp, "out")
        main([source, out, "--session", "SESSION001", "--first", "41", "--limit", "27"])
        with open(out, "rb") as f:
            assert f.read() == framed(packets)
    print("mold_pack.py: self-test passed")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("messages", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--session", default="DARKSTAR01")
    parser.add_argument("--first", type=int, default=1)
    parser.add_argument("--limit", type=int, default=1400)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)
    if args.self_test:
        self_test()
        return
    if not args.messages or not args.out:
        parser.error("give MESSAGES and OUT")
    with open(args.messages, "rb") as f:
        packets = pack(read_messages(f.read()), args.session, args.first, args.limit)
    with open(args.out, "wb") as f:
        f.write(framed(packets))
    print(f"{len(packets)} packets, {sum(len(p) for p in packets)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
