/**
 * @file  test_pl_link_errors.c
 * @brief Transmission errors: four frames are sent, the second one is damaged. No frame may be
 *        received with different contents, and every frame that is not received must be counted as
 *        lost.
 *
 * Errors: every inverted bit, every missing byte, every inserted byte value 0x00 and, on the host,
 * every pair of inverted bits.
 */
#include "pl_check.h"
#include "pl_link.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FRAMES       4u
#define PAYLOAD_SIZE 12u
#define FRAME_SIZE   PL_LINK_FRAME_SIZE(PAYLOAD_SIZE)
#define STREAM_SIZE  (FRAMES * FRAME_SIZE)

#ifdef __AVR__
#define BIT_PAIRS false /* about 15000 streams: too slow in the simulation */
#else
#define BIT_PAIRS true
#endif

/* Contents with and without 0x00, so that COBS blocks of several lengths occur. */
static const uint8_t payloads[FRAMES][PAYLOAD_SIZE] = {
    {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C},
    {0x00, 0x00, 0x00, 0x01, 0x00, 0x80, 0x00, 0x02, 0x03, 0x00, 0xFF, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00},
};

static uint8_t sent[STREAM_SIZE];
static uint8_t received[STREAM_SIZE + 1u];
static size_t  second;     /* offset of the second frame */
static size_t  second_len; /* its size, including the delimiter */
static size_t  sent_len;

static void send_all(void)
{
    pl_link_encoder_t enc;

    pl_link_encoder_init(&enc);
    for (size_t i = 0; i < FRAMES; ++i) {
        const size_t len = pl_link_encode(&enc, sent + sent_len, sizeof sent - sent_len, (uint8_t)i,
                                          payloads[i], PAYLOAD_SIZE);
        PL_CHECK(len > 0u);
        if (i == 1u) {
            second = sent_len;
            second_len = len;
        }
        sent_len += len;
    }
}

/* Decodes len bytes of received. Returns false after a failed check. */
static bool check_received(size_t len)
{
    const int         failures = pl_check_failures;
    pl_link_decoder_t dec;
    pl_link_stats_t   stats;
    uint8_t           buf[PL_LINK_DECODER_BUFFER_SIZE(2u * PAYLOAD_SIZE)];
    size_t            pos = 0u;
    size_t            errors = 0u;
    size_t            last = 0u;

    pl_link_decoder_init(&dec, buf, sizeof buf);
    while (pos < len) {
        pl_link_frame_t        frame;
        size_t                 used = 0u;
        const pl_link_status_t status =
            pl_link_decoder_write(&dec, received + pos, len - pos, &used, &frame);
        pos += used;
        if (status == PL_LINK_OK) {
            PL_CHECK(frame.seq < FRAMES);
            PL_CHECK_EQ(frame.id, frame.seq);
            PL_CHECK_EQ(frame.len, PAYLOAD_SIZE);
            if (frame.seq < FRAMES && frame.len == PAYLOAD_SIZE) {
                PL_CHECK_MEM_EQ(frame.payload, payloads[frame.seq], PAYLOAD_SIZE);
            }
            last = frame.seq;
        } else if (status != PL_LINK_PENDING) {
            ++errors;
        }
    }
    pl_link_decoder_stats(&dec, &stats);
    PL_CHECK_EQ(last, FRAMES - 1u);
    PL_CHECK_EQ(stats.frames + stats.lost, FRAMES);
    PL_CHECK_EQ(stats.restarts, 0u);
    PL_CHECK_EQ(stats.crc_errors + stats.malformed + stats.overflows, errors);
    PL_CHECK(errors > 0u || stats.lost == 0u);
    return pl_check_failures == failures;
}

static void invert_bit(size_t bit)
{
    received[second + bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
}

static void test_inverted_bits(void)
{
    const size_t bits = second_len * 8u;
    bool         ok = true;

    memcpy(received, sent, sent_len);
    for (size_t i = 0; i < bits && ok; ++i) {
        invert_bit(i);
        ok = check_received(sent_len);
        for (size_t j = i + 1u; BIT_PAIRS && j < bits && ok; ++j) {
            invert_bit(j);
            ok = check_received(sent_len);
            invert_bit(j);
            if (!ok) {
                (void)fprintf(stderr, "  (second bit %u)\n", (unsigned)j);
            }
        }
        invert_bit(i);
        if (!ok) {
            (void)fprintf(stderr, "  (bit %u)\n", (unsigned)i);
        }
    }
}

static void test_missing_and_inserted_byte(void)
{
    for (size_t i = 0; i < second_len; ++i) {
        const size_t at = second + i;

        memcpy(received, sent, at);
        memcpy(received + at, sent + at + 1u, sent_len - at - 1u);
        if (!check_received(sent_len - 1u)) {
            (void)fprintf(stderr, "  (missing byte %u)\n", (unsigned)i);
        }

        received[at] = PL_COBS_DELIMITER;
        memcpy(received + at + 1u, sent + at, sent_len - at);
        if (!check_received(sent_len + 1u)) {
            (void)fprintf(stderr, "  (0x00 inserted before byte %u)\n", (unsigned)i);
        }
    }
}

int main(void)
{
    send_all();
    memcpy(received, sent, sent_len);
    (void)check_received(sent_len);
    test_inverted_bits();
    test_missing_and_inserted_byte();
    return PL_CHECK_RESULT();
}
