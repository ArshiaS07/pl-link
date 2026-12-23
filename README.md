# pl-link

Framed messages over a byte stream, in C for microcontrollers and PCs and in
Python.

- Messages with a type and a payload of any size over a serial line, USB CDC or
  any other medium that transports bytes
- CRC-32 against damaged data, sequence numbers to detect lost messages
- Recovery after every error at the next frame, no timeouts
- No input or output and no dependency on a transport
- C11 without dynamic memory allocation, header compatible with C++20
- Specified frame format with test data for other implementations

```
COBS( id | seq | payload | crc ) 0x00
```

A frame is 9 bytes larger than its payload, up to a payload of 247 bytes. Lost
messages are detected, not repeated.

| Document | Contents |
|---|---|
| [docs/format.md](docs/format.md) | Specification of the frame format and the receiver |
| [docs/design.md](docs/design.md) | Structure, usage notes and rationale |
| `core/pl_link.h` | C API |
| `python/pl_link.py` | Python API |

## Usage in C

Add the repository as a submodule and link the library:

```cmake
add_subdirectory(external/pl-link)
target_link_libraries(app PRIVATE pl::link)
```

Sending:

```c
#include "pl_link.h"

#define PAYLOAD_MAX 64u

static pl_link_encoder_t encoder; /* pl_link_encoder_init() at startup */

bool send_message(uint8_t id, const void *payload, size_t len)
{
    uint8_t      frame[PL_LINK_FRAME_SIZE(PAYLOAD_MAX)];
    const size_t size = pl_link_encode(&encoder, frame, sizeof frame, id, payload, len);

    return size > 0u && uart_write_all(frame, size);
}
```

Receiving:

```c
static uint8_t           buffer[PL_LINK_DECODER_BUFFER_SIZE(PAYLOAD_MAX)];
static pl_link_decoder_t decoder; /* pl_link_decoder_init(&decoder, buffer, sizeof buffer) */

void receive(const uint8_t *data, size_t len)
{
    pl_link_status_t status;
    pl_link_frame_t  frame;
    size_t           used;

    do {
        status = pl_link_decoder_write(&decoder, data, len, &used, &frame);
        data += used;
        len -= used;
        if (status == PL_LINK_OK) {
            process(frame.id, frame.payload, frame.len);
        }
    } while (status != PL_LINK_PENDING);
}
```

`uart_write_all()` and `process()` are functions of the application.

## Usage in Python

`python/pl_link.py` is a single file without dependencies (Python 3.10):

```python
from pl_link import DELIMITER, Decoder, Encoder, Frame

encoder = Encoder()
port.write(DELIMITER + encoder.encode(0x10, b"payload"))

decoder = Decoder(max_payload=64)
for item in decoder.feed(port.read(4096)):
    if isinstance(item, Frame):
        process(item.id, item.payload)
```

## Building and testing

Requirements: CMake 3.25, Ninja, Python 3.10 and the toolchain of the selected
preset. Dependencies are included as submodules; clone with
`--recurse-submodules`.

| Preset | Toolchain | Action |
|---|---|---|
| `host` | GCC, AddressSanitizer, UBSan | Build and test |
| `host-clang` | Clang, AddressSanitizer, UBSan | Build and test |
| `host-tsan` | GCC, ThreadSanitizer | Build and test |
| `tidy` | clang-tidy | Static analysis |
| `cortex-m4` | arm-none-eabi-gcc, STM32F4 | Build |
| `stm32f407` | arm-none-eabi-gcc, probe-rs | Test on an STM32F407 board |
| `avr` | avr-gcc, ATmega128A | Build |
| `avr-sim` | avr-gcc, simavr (ATmega1284P) | Test in simulation |

```sh
cmake --workflow --preset host
```

Formatting and file checks are configured for
[pre-commit](https://pre-commit.com).

## License

MIT, see `LICENSE`.
