# Frame format, version 1

This document specifies the frames exchanged by `pl-link` and the behaviour of
a receiver. It is independent of the implementation and of the medium, which
only has to transport bytes in order. Bytes may be lost or damaged.

## Frame

```
COBS( id | seq | payload | crc ) 0x00
```

| Field | Type | Contents |
|---|---|---|
| `id` | u8 | Message type. All values are valid; the meaning is defined by the application. |
| `seq` | u16 | Sequence number |
| `payload` | bytes | Contents of the message, may be empty |
| `crc` | u32 | CRC-32/ISO-HDLC of `id`, `seq` and `payload` |

Multi-byte fields are little-endian.

- **COBS**: Consistent Overhead Byte Stuffing (S. Cheshire, M. Baker, IEEE/ACM
  Transactions on Networking 7(2), 1999). The encoded data does not contain
  0x00. The delimiter 0x00 follows every frame.
- **CRC-32/ISO-HDLC**: polynomial 0x04C11DB7, initial value 0xFFFFFFFF, input
  and output reflected, final XOR 0xFFFFFFFF. The CRC of the ASCII string
  `123456789` is 0xCBF43926. It is the CRC-32 of Ethernet and zlib.

### Size

The format does not limit the payload. Sender and receiver agree on a maximum
payload.

A payload of n bytes results in a frame of n + 9 bytes for n up to 247. For
larger payloads, COBS adds at most one byte for every further 254 bytes.

### Example

`id` 0x10, `seq` 0x0102, payload `11 00 22`:

```
fields    10 | 02 01 | 11 00 22 | 9e 1f ec b8
frame     05 10 02 01 11 06 22 9e 1f ec b8 00
```

## Sender

1. `seq` is 0 for the first frame after a start and is incremented for every
   frame, modulo 65536. All values of `id` share one sequence.
2. A frame that is generated but not transmitted uses a sequence number, so
   that the receiver detects the loss.
3. A last COBS block of 254 data bytes is not followed by an empty block.
4. A sender transmits a delimiter before its first frame. It terminates data
   that is already on the line. Additional delimiters between frames are
   allowed at any time.

## Receiver

1. The data between two delimiters is a frame. Empty frames are ignored.
2. A frame is discarded with one of the following errors:

   | Error | Condition |
   |---|---|
   | overflow | The decoded frame is larger than the maximum payload plus 7 bytes. |
   | malformed | The frame is not a valid COBS encoding. |
   | crc | The decoded frame has fewer than 7 bytes, or the CRC does not match. |

   If several conditions apply, the first one in the table is reported. An
   overflow may be reported before the end of the frame. Every discarded frame
   is reported once.
3. The data before the first delimiter may be the end of a frame. It is
   processed as a frame. If it results in an error, it is discarded without
   being reported.
4. An empty COBS block after a last block of 254 data bytes is accepted.
5. Every other frame is valid and is delivered to the application, whatever its
   `id` and `seq`. The sequence number is evaluated as follows, where d is
   (`seq` - `seq` of the previous valid frame - 1) modulo 65536:

   | d | Meaning |
   |---|---|
   | 0 | The frame directly follows the previous one. |
   | 1 to 32767 | d frames were lost. |
   | 32768 to 65535 | The sender has restarted or has repeated a frame. The number of lost frames is unknown. |

   The first valid frame has no predecessor. The number of frames lost before it
   is unknown.

### Limits of the sequence number

- A loss of 32768 or more consecutive frames is not measured correctly.
- A restart of the sender appears as a loss if the last `seq` received was
  32768 or greater. An application that detects the restart by other means, for
  example by an uptime in a message, can correct the number.

### Damaged delimiter

If a delimiter is damaged or lost, the frames before and after it are received
as one frame and discarded. Both are detected as lost by the next valid frame.

## Error detection

The CRC detects damaged frames. The guarantees for a CRC-32, for example the
detection of all errors of up to 3 bits up to a certain length, do not apply to
errors on the medium: one damaged byte in the COBS encoding may change several
bytes of the decoded frame. In a simulation, no damaged frame was accepted in
1.2e8 or more trials each with one inverted bit, two inverted bits and one lost
byte, for frames of 40 and 48 bytes payload. A random frame is accepted with a
probability of 2^-32.

The CRC does not protect against intentional modification.

## Versions

Frames do not contain a version number. A change that is not compatible with
this specification results in a new version of this document. Sender and
receiver must be configured for the same version. An application can transmit
the version in a message.

## Conformance

`vectors/` contains test data for implementations of this specification. The
syntax is described in the files.

| File | Contents |
|---|---|
| `frames.txt` | Fields and the resulting frames, for senders and receivers |
| `streams.txt` | Received data and the expected results, for receivers |

The COBS encodings and CRCs were generated with the Python packages `cobs` 1.2.3
and `zlib`, independently of the implementations in this repository. The
expected results were written by hand.
