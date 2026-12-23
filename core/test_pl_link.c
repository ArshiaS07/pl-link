/**
 * @file  test_pl_link.c
 * @brief pl_link: size macros, payload in parts, sequence numbers of frames that are not sent,
 *        buffer limits and initialization. vectors/ covers the format and the receiver rules.
 */
#include "pl_check.h"
#include "pl_link.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define UNTOUCHED 0xA5u /* value of bytes that must not be written */

static_assert(PL_LINK_FRAME_SIZE(0u) == 9u, "empty payload");
static_assert(PL_LINK_FRAME_SIZE(247u) == 256u, "one COBS block");
static_assert(PL_LINK_FRAME_SIZE(248u) == 258u, "two COBS blocks");
static_assert(PL_LINK_DECODER_BUFFER_SIZE(0u) == 7u, "empty payload");

static const uint8_t data[5] = {0x11u, 0x00u, 0x22u, 0x33u, 0x00u};
#define DATA_FRAME PL_LINK_FRAME_SIZE(sizeof data)

/* Decodes one frame and checks its payload. */
static pl_link_frame_t receive(pl_link_decoder_t *dec, const uint8_t *src, size_t len)
{
    pl_link_frame_t frame = {0};
    size_t          used = 0u;

    PL_CHECK_EQ(pl_link_decoder_write(dec, src, len, &used, &frame), PL_LINK_OK);
    PL_CHECK_EQ(used, len);
    PL_CHECK_EQ(frame.len, sizeof data);
    if (frame.len == sizeof data) {
        PL_CHECK_MEM_EQ(frame.payload, data, sizeof data);
    }
    return frame;
}

static void test_in_parts(void)
{
    pl_link_encoder_t enc;
    uint8_t           whole[DATA_FRAME];
    uint8_t           parts[DATA_FRAME];

    pl_link_encoder_init(&enc);
    const size_t len = pl_link_encode(&enc, whole, sizeof whole, 0x10u, data, sizeof data);
    PL_CHECK_EQ(len, DATA_FRAME);

    for (size_t split = 0; split <= sizeof data; ++split) {
        memset(parts, UNTOUCHED, sizeof parts);
        pl_link_encoder_init(&enc);
        pl_link_encoder_begin(&enc, parts, sizeof parts, 0x10u);
        pl_link_encoder_write(&enc, data, split);
        pl_link_encoder_write(&enc, NULL, 0u);
        pl_link_encoder_write(&enc, data + split, sizeof data - split);
        PL_CHECK_EQ(pl_link_encoder_finish(&enc), len);
        PL_CHECK_MEM_EQ(parts, whole, len);
    }
}

/* Frames that are too large, not completed or not sent use a sequence number. */
static void test_lost_at_sender(void)
{
    pl_link_encoder_t enc;
    pl_link_decoder_t dec;
    uint8_t           out[DATA_FRAME];
    uint8_t           buf[PL_LINK_DECODER_BUFFER_SIZE(sizeof data)];

    pl_link_encoder_init(&enc);
    pl_link_decoder_init(&dec, buf, sizeof buf);
    PL_CHECK_EQ(pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data), sizeof out);
    PL_CHECK_EQ(receive(&dec, out, sizeof out).seq, 0u);

    for (size_t size = 0; size < sizeof out; ++size) {
        memset(out, UNTOUCHED, sizeof out);
        /* id 0: the first COBS block is closed at once, the earliest write to the destination. */
        PL_CHECK_EQ(pl_link_encode(&enc, out, size, 0u, data, sizeof data), 0u);
        PL_CHECK_EQ(out[size], UNTOUCHED);
    }
    pl_link_encoder_begin(&enc, out, sizeof out, 1u); /* not completed */
    pl_link_encoder_write(&enc, data, 2u);
    (void)pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data); /* not sent */

    PL_CHECK_EQ(pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data), sizeof out);
    const pl_link_frame_t frame = receive(&dec, out, sizeof out);
    PL_CHECK_EQ(frame.seq, sizeof out + 3u);
    PL_CHECK_EQ(frame.lost, sizeof out + 2u);
    PL_CHECK(!frame.contiguous);
}

/* The decoder does not write beyond its buffer, and sets the frame for PL_LINK_OK only. */
static void test_decoder_limits(void)
{
    pl_link_encoder_t enc;
    pl_link_decoder_t dec;
    uint8_t           out[DATA_FRAME];
    uint8_t           buf[PL_LINK_DECODER_BUFFER_SIZE(sizeof data)];
    pl_link_frame_t   frame = {.id = UNTOUCHED};
    size_t            used = UNTOUCHED;

    pl_link_encoder_init(&enc);
    (void)pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data);
    memset(buf, UNTOUCHED, sizeof buf);
    pl_link_decoder_init(&dec, buf, sizeof buf - 1u);
    PL_CHECK_EQ(pl_link_decoder_put(&dec, PL_COBS_DELIMITER, &frame), PL_LINK_PENDING);
    PL_CHECK_EQ(pl_link_decoder_write(&dec, out, sizeof out, &used, &frame), PL_LINK_ERR_OVERFLOW);
    PL_CHECK(used < sizeof out);
    PL_CHECK_EQ(buf[sizeof buf - 1u], UNTOUCHED);

    PL_CHECK_EQ(pl_link_decoder_write(&dec, NULL, 0u, &used, &frame), PL_LINK_PENDING);
    PL_CHECK_EQ(used, 0u);
    PL_CHECK_EQ(frame.id, UNTOUCHED);
}

/* Initialization discards a partial frame, the sequence number and the statistics. */
static void test_init_again(void)
{
    pl_link_encoder_t enc;
    pl_link_decoder_t dec;
    pl_link_stats_t   stats;
    pl_link_frame_t   frame;
    uint8_t           out[DATA_FRAME];
    uint8_t           buf[PL_LINK_DECODER_BUFFER_SIZE(sizeof data)];
    size_t            used = 0u;

    pl_link_encoder_init(&enc);
    (void)pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data);
    pl_link_decoder_init(&dec, buf, sizeof buf);
    (void)receive(&dec, out, sizeof out);
    (void)pl_link_decoder_write(&dec, out, 4u, &used, &frame);

    pl_link_encoder_init(&enc);
    (void)pl_link_encode(&enc, out, sizeof out, 1u, data, sizeof data);
    pl_link_decoder_init(&dec, buf, sizeof buf);
    /* The end of a frame: not an error before the first delimiter. */
    PL_CHECK_EQ(pl_link_decoder_write(&dec, out + 3, sizeof out - 3u, &used, &frame),
                PL_LINK_PENDING);
    frame = receive(&dec, out, sizeof out);
    PL_CHECK_EQ(frame.seq, 0u);
    PL_CHECK(!frame.contiguous);
    pl_link_decoder_stats(&dec, &stats);
    PL_CHECK_EQ(stats.frames, 1u);
    PL_CHECK_EQ(stats.restarts, 0u);
    PL_CHECK_EQ(stats.crc_errors + stats.malformed + stats.overflows + stats.lost, 0u);
}

int main(void)
{
    test_in_parts();
    test_lost_at_sender();
    test_decoder_limits();
    test_init_again();
    return PL_CHECK_RESULT();
}
