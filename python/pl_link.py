"""Framed messages over a byte stream. Format: docs/format.md, version 1.

Counterpart of the C library in core/. Requires Python 3.10 or later and no other packages.

    encoder = Encoder()
    port.write(DELIMITER + encoder.encode(0x10, b"payload"))

    decoder = Decoder(max_payload=64)
    for item in decoder.feed(port.read(4096)):
        if isinstance(item, Frame):
            process(item)
"""

import enum
import zlib
from dataclasses import dataclass

DELIMITER = b"\x00"

_HEADER_SIZE = 3  # id u8, seq u16
_CRC_SIZE = 4
_OVERHEAD = _HEADER_SIZE + _CRC_SIZE
_BLOCK_DATA_MAX = 254  # data bytes of a COBS block with code 255


@dataclass(frozen=True, slots=True)
class Frame:
    """A received frame.

    lost: number of frames lost directly before this frame, if known.
    contiguous: the frame directly follows the previous valid frame. If it is False and lost is 0,
        the number of lost frames is unknown: first frame, or the sender has restarted or repeated
        a frame.
    """

    id: int
    seq: int
    payload: bytes
    lost: int = 0
    contiguous: bool = False


class Error(enum.Enum):
    """Reason why a frame was discarded."""

    MALFORMED = "malformed"  # not a valid COBS encoding
    OVERFLOW = "overflow"  # larger than the maximum payload
    CRC = "crc"  # CRC mismatch, or too short


@dataclass(slots=True)
class Stats:
    """Totals of a decoder. lost includes discarded frames."""

    frames: int = 0
    malformed: int = 0
    overflows: int = 0
    crc_errors: int = 0
    lost: int = 0
    restarts: int = 0


def _cobs_encode(data: bytes) -> bytes:
    out = bytearray()
    runs = data.split(b"\x00")
    for i, run in enumerate(runs):
        full = len(run) // _BLOCK_DATA_MAX * _BLOCK_DATA_MAX
        for pos in range(0, full, _BLOCK_DATA_MAX):
            out.append(0xFF)
            out += run[pos : pos + _BLOCK_DATA_MAX]
        # The remaining block stands for the 0x00 after the run. It is omitted if it is empty and
        # follows a full block at the end of the data.
        rest = run[full:]
        if rest or full == 0 or i < len(runs) - 1:
            out.append(len(rest) + 1)
            out += rest
    return bytes(out)


def _cobs_decode(encoded: bytes) -> tuple[bytes, bool]:
    """Returns the data and whether the last block is complete. encoded contains no 0x00."""
    out = bytearray()
    pos = 0
    end = 0
    while pos < len(encoded):
        code = encoded[pos]
        end = pos + code
        out += encoded[pos + 1 : end]
        pos = end
        if pos < len(encoded) and code != 0xFF:
            out.append(0)
    return bytes(out), end == len(encoded)


class Encoder:
    """Generates frames. The first frame has the sequence number 0."""

    def __init__(self) -> None:
        self._seq = 0

    def encode(self, id: int, payload: bytes = b"") -> bytes:
        """Returns a frame, including the delimiter. Every call uses a sequence number."""
        if not 0 <= id <= 0xFF:
            raise ValueError(f"id out of range: {id}")
        body = bytes([id]) + self._seq.to_bytes(2, "little") + payload
        self._seq = (self._seq + 1) & 0xFFFF
        return _cobs_encode(body + zlib.crc32(body).to_bytes(_CRC_SIZE, "little")) + DELIMITER


class Decoder:
    """Decodes a stream of frames, received in pieces of any size.

    The input may start at any position of the stream. A partial frame before the first delimiter is
    discarded and is neither reported nor counted.
    """

    def __init__(self, max_payload: int) -> None:
        if max_payload < 0:
            raise ValueError(f"max_payload out of range: {max_payload}")
        self.stats = Stats()
        self._size_max = max_payload + _OVERHEAD
        # Largest valid encoding, including an empty last block.
        self._encoded_max = self._size_max + self._size_max // _BLOCK_DATA_MAX + 1
        self._partial = bytearray()
        self._skip = False
        self._synced = False
        self._seq: int | None = None

    def feed(self, data: bytes) -> list[Frame | Error]:
        """Decodes received data. Returns the frames and errors in the order of reception."""
        results: list[Frame | Error] = []
        *ends, rest = data.split(DELIMITER)
        for end in ends:
            self._partial += end
            encoded = bytes(self._partial)
            self._partial.clear()
            if encoded and not self._skip:
                self._add(results, self._decode(encoded))
            self._skip = False
            self._synced = True
        if not self._skip:
            self._partial += rest
            if len(self._partial) > self._encoded_max:
                self.resync()
                self._add(results, Error.OVERFLOW)
        return results

    def resync(self) -> None:
        """Discards the input up to and including the next delimiter.

        For use after a known loss of received data. The discarded frame is not reported as an
        error, but as lost by the next valid frame.
        """
        self._partial.clear()
        self._skip = True

    def seq_reset(self) -> None:
        """Discards the last sequence number. The next valid frame is handled as the first one."""
        self._seq = None

    def _add(self, results: list[Frame | Error], item: Frame | Error) -> None:
        if isinstance(item, Frame):
            self.stats.frames += 1
        elif not self._synced:
            return  # end of a frame whose start was not received
        elif item is Error.MALFORMED:
            self.stats.malformed += 1
        elif item is Error.OVERFLOW:
            self.stats.overflows += 1
        else:
            self.stats.crc_errors += 1
        results.append(item)

    def _decode(self, encoded: bytes) -> Frame | Error:
        raw, complete = _cobs_decode(encoded)
        if len(raw) > self._size_max:
            return Error.OVERFLOW
        if not complete:
            return Error.MALFORMED
        body, crc = raw[:-_CRC_SIZE], raw[-_CRC_SIZE:]
        if len(raw) < _OVERHEAD or zlib.crc32(body) != int.from_bytes(crc, "little"):
            return Error.CRC

        seq = int.from_bytes(body[1:_HEADER_SIZE], "little")
        lost = 0
        contiguous = False
        if self._seq is not None:
            ahead = (seq - self._seq - 1) & 0xFFFF
            if ahead < 0x8000:
                lost = ahead
                contiguous = ahead == 0
                self.stats.lost += ahead
            else:
                self.stats.restarts += 1
        self._seq = seq
        return Frame(body[0], seq, body[_HEADER_SIZE:], lost, contiguous)
