"""Compares the C and Python implementations on random frames and damaged streams.

usage: test_compare.py <pl_link_compare>
"""

import dataclasses
import random
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "python"))

from pl_link import DELIMITER, Decoder, Encoder, Frame  # noqa: E402

FRAMES = 3000
STREAMS = 60
FRAMES_PER_STREAM = 60
PAYLOAD_MAX = 600

rng = random.Random(1)


def run(*args, stdin):
    return subprocess.run([sys.argv[1], *args], input=stdin, capture_output=True, check=True).stdout


def random_payload():
    """Payloads around the COBS block limits, with no, few or many 0x00."""
    size = rng.choice([0, 1, 48, 246, 247, 248, 500, 501, 502, rng.randrange(PAYLOAD_MAX + 1)])
    kind = rng.randrange(4)
    if kind == 0:
        return rng.randbytes(size)
    if kind == 1:
        return bytes(rng.randrange(1, 256) for _ in range(size))
    if kind == 2:
        return bytes(rng.choice((0, 0, 1, 255)) for _ in range(size))
    return bytes(0 if rng.random() < 0.004 else 0x55 for _ in range(size))


def compare_encoders():
    frames = [(rng.randrange(256), random_payload()) for _ in range(FRAMES)]
    text = "".join(f"{id_} {payload.hex() or '-'}\n" for id_, payload in frames)
    encoder = Encoder()
    expected = [encoder.encode(id_, payload) for id_, payload in frames]
    # Exactly full blocks without 0x00, where the last block is omitted, must occur.
    assert any(len(frame) - 1 == 510 and frame[255] == 0xFF for frame in expected)
    assert run("encode", stdin=text.encode()).decode().split() == [f.hex() for f in expected]


def damaged(frame):
    frame = bytearray(frame)
    pos = rng.randrange(len(frame))
    match rng.randrange(5):
        case 0:
            frame[pos] ^= 1 << rng.randrange(8)
        case 1:
            del frame[pos]
        case 2:
            del frame[pos:]
        case 3:
            frame[pos:pos] = rng.randbytes(rng.randrange(1, 40))
        case 4:
            frame += bytes(rng.randrange(1, 256) for _ in range(1000)) + DELIMITER
    return frame


def random_stream():
    stream = bytearray()
    encoder = Encoder()
    for _ in range(FRAMES_PER_STREAM):
        if rng.random() < 0.03:
            encoder = Encoder()  # restart
        frame = encoder.encode(rng.randrange(256), random_payload())
        action = rng.random()
        if action < 0.1:
            continue  # lost
        if action < 0.15:
            stream += frame  # sent twice
        stream += damaged(frame) if action > 0.75 else frame
    return bytes(stream[rng.randrange(300) :])


def as_text(item):
    if isinstance(item, Frame):
        return (
            f"frame {item.id} {item.seq} {item.lost} {int(item.contiguous)} "
            f"{item.payload.hex() or '-'}"
        )
    return f"error {item.value}"


def compare_decoders():
    seen = {"frame": 0, "error malformed": 0, "error overflow": 0, "error crc": 0}
    for number in range(STREAMS):
        stream = random_stream()
        payload_max = rng.choice([PAYLOAD_MAX, PAYLOAD_MAX, 247, 50])
        for piece in (1, 61, 4096):
            decoder = Decoder(payload_max)
            expected = []
            for i in range(0, len(stream), piece):
                expected += map(as_text, decoder.feed(stream[i : i + piece]))
            expected.append(" ".join(map(str, ("stats", *dataclasses.astuple(decoder.stats)))))
            actual = run("decode", str(payload_max), str(piece), stdin=stream).decode().splitlines()
            for i, (a, b) in enumerate(zip(actual, expected)):
                assert a == b, f"stream {number}, piece {piece}, result {i}: C {a}, Python {b}"
            assert len(actual) == len(expected)
        for line in expected:
            for kind in seen:
                seen[kind] += line.startswith(kind)
    assert min(seen.values()) >= 20, seen
    print("results compared per piece size:", seen)


compare_encoders()
compare_decoders()
