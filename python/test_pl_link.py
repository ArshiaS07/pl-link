"""Tests of pl_link with the data in vectors/.

python3 -m unittest discover -s python
"""

import dataclasses
import unittest
from pathlib import Path

from pl_link import DELIMITER, Decoder, Encoder, Error, Frame

VECTORS = Path(__file__).resolve().parent.parent / "vectors"


def lines(name):
    for line in (VECTORS / name).read_text(encoding="ascii").splitlines():
        if line and not line.startswith("#"):
            yield line.split()


def data(word):
    return b"" if word == "-" else bytes.fromhex(word)


class Vectors(unittest.TestCase):
    def test_frames(self):
        count = 0
        for name, id_, seq, payload, frame in lines("frames.txt"):
            with self.subTest(name):
                expected = Frame(int(id_), int(seq), data(payload))
                encoder = Encoder()
                encoder._seq = expected.seq
                self.assertEqual(encoder.encode(expected.id, expected.payload), data(frame))
                decoder = Decoder(len(expected.payload))
                self.assertEqual(decoder.feed(data(frame)), [expected])
            count += 1
        self.assertEqual(count, 10)

    def check_streams(self, piece):
        """Feeds every input in pieces of the given size. Returns the number of streams."""
        count = 0
        name = ""
        decoder = None
        results = []
        for word, *args in lines("streams.txt"):
            with self.subTest(name, piece=piece):
                if word == "stream":
                    self.assertEqual(results, [])
                    name = args[0]
                    decoder = Decoder(int(args[1]))
                    count += 1
                elif word == "in":
                    self.assertEqual(results, [])
                    received = data(args[0])
                    for i in range(0, len(received), piece):
                        results += decoder.feed(received[i : i + piece])
                elif word == "frame":
                    id_, seq, lost, contiguous = map(int, args[:4])
                    expected = Frame(id_, seq, data(args[4]), lost, contiguous == 1)
                    self.assertEqual(results.pop(0), expected)
                elif word == "error":
                    self.assertEqual(results.pop(0), Error(args[0]))
                elif word == "resync":
                    decoder.resync()
                elif word == "reset_seq":
                    decoder.reset_seq()
                elif word == "stats":
                    self.assertEqual(results, [])
                    self.assertEqual(dataclasses.astuple(decoder.stats), tuple(map(int, args)))
                else:
                    self.fail(f"unknown word {word}")
        return count

    def test_streams(self):
        for piece in (1, 2, 5, 1000):
            self.assertEqual(self.check_streams(piece), 21)


class Arguments(unittest.TestCase):
    def test_encoder(self):
        for id_ in (-1, 256):
            with self.assertRaises(ValueError):
                Encoder().encode(id_)

    def test_decoder(self):
        with self.assertRaises(ValueError):
            Decoder(-1)

    def test_sequence(self):
        """seq wraps, and the payload may be any bytes-like object."""
        encoder = Encoder()
        decoder = Decoder(4)
        for i in range(65537):
            frame = encoder.encode(1, bytearray(b"ab"))
            if i in (0, 65535, 65536):
                decoder.reset_seq()
                self.assertEqual(decoder.feed(DELIMITER + frame), [Frame(1, i % 65536, b"ab")])


if __name__ == "__main__":
    unittest.main()
