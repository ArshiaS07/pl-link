# Design

This document describes the structure of `pl-link`, its use in an application
and the reasons for the frame format. The format is specified in
[format.md](format.md). The reference for individual functions is
`core/pl_link.h`.

## Structure

```
application     messages: contents, meaning of the ids, version
    |  pl_link.h
pl-link         frame, CRC, sequence number
    |  pl_cobs.h
pl/cobs         message boundaries
    |
application     transport: serial port, USB, file, socket
```

| Directory | Contents |
|---|---|
| `core/` | C implementation, target `pl::link` |
| `python/` | Python implementation |
| `vectors/` | Test data for both implementations |
| `tests/` | Comparison of the two implementations |

The application transfers the bytes. The library has no callbacks: functions
take input, return a status and do not block. A decoder can therefore be used in
an interrupt handler, a main loop, a thread or on recorded data.

## Sending

- A frame is generated in one call (`pl_link_encode()`) or in parts
  (`pl_link_encoder_begin()`, `_write()`, `_finish()`). In both cases the
  payload is written directly to the destination; no intermediate buffer is
  required.
- A frame should be passed to the transport completely or not at all, for
  example by a ring buffer with a function that writes all bytes or none. A
  partial frame costs the frame and leaves the receiver with an error until the
  next delimiter.
- If the transport has no space, the frame can be dropped. The receiver detects
  the gap in the sequence numbers. The sender should count dropped frames if
  the receiver has to distinguish them from transmission errors.
- One encoder is used for all messages of one direction. Two encoders on the
  same line would generate two independent sequences.

## Receiving

Every frame that is not received intact is visible to the application:

| Event | Result of the decoder | Statistics |
|---|---|---|
| Damaged frame | `PL_LINK_ERR_...` | `malformed`, `overflows` or `crc_errors`; `lost` with the next valid frame |
| Frame missing | `lost` of the next valid frame | `lost` |
| Restart of the sender, repeated frame | `contiguous` false, `lost` 0 | `restarts` |
| Partial frame at the start | none | none |
| Frames after the last valid one | none | none |

- `lost` includes the frames that were discarded because of an error. It is
  known only when the next valid frame arrives. An application that must detect
  the end of the transmission needs a timeout of its own.
- The payload is located in the buffer of the decoder and is overwritten by the
  next frame. An application that processes it later copies it.
- The CRC is calculated when the frame is complete. The call that receives the
  delimiter takes correspondingly longer.
- If the transport reports a loss of received data, `pl_link_decoder_resync()`
  discards the current frame. This is optional, since the CRC detects the
  damage.

### Repeated messages and restarts

The decoder delivers every valid frame, also if its sequence number is not
ahead of the previous one. After a restart of the sender, frames would otherwise
be discarded. If the last sequence number was 32768 or greater, a restart
appears as a loss. An application that recognizes the restart, for example by an
uptime in a message, calls `pl_link_decoder_seq_reset()` or corrects its own
total.

## Rationale

**COBS.** The delimiter 0x00 cannot occur within a frame, so the receiver finds
the next frame after any error. Formats with a start byte and a length may skip
several intact frames after a damaged length. Byte stuffing as in HDLC has the
same property as COBS, but a frame can become twice as long depending on its
contents. With COBS, the size is known in advance.

**CRC-32.** An error in a COBS length byte changes several bytes of the decoded
frame, so the detection guarantees of a CRC do not apply. RFC 1662, section 5.5,
describes the same effect for a line code in PPP and recommends the 32-bit CRC.
Accepted damaged frames in a simulation with 1.1e8 or more trials per value, for
payloads of 40 and 48 bytes:

| Error | CRC-16/IBM-3740 | CRC-32/ISO-HDLC |
|---|---|---|
| One inverted bit | 1.2e-5 | 0 |
| Two inverted bits | 3.0e-6 | 0 |
| One missing byte | 1.1e-4 | 0 |

The CRC-16 has no final XOR. If its last byte is 0x00, a frame without this byte
has a valid CRC.

**Sequence number.** 16 bits detect the loss of up to 32767 consecutive frames.
At 1000 frames per second this is an interruption of 32 seconds.

**No acknowledgement.** Repetition requires a clock, a queue and a return
channel, and delays new data. It can be implemented on top of the frames for
messages that require it.

**No addresses.** The format connects two participants. A bus also requires
rules for access to the medium.

**No version in the frame.** The version is constant for a product. The
application can transmit it in a message.
