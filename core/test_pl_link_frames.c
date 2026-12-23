/**
 * @file  test_pl_link_frames.c
 * @brief Encoding and decoding of the frames in vectors/frames.txt.
 */
#include "pl_check.h"
#include "pl_link.h"
#include "test_vectors.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PAYLOAD_MAX 300u
#define UNTOUCHED   0xA5u

static const uint8_t text[] = {
#include "frames.inc"
};

/* A line of the text. */
static uint8_t  id;
static uint16_t seq;
static uint8_t  payload[PAYLOAD_MAX];
static size_t   len;
static uint8_t  expected[PL_LINK_FRAME_SIZE(PAYLOAD_MAX)];
static size_t   frame_len;

static uint8_t out[PL_LINK_FRAME_SIZE(PAYLOAD_MAX) + 1u];

static void check_frame(void)
{
    pl_link_encoder_t enc;
    pl_link_decoder_t dec;
    pl_link_frame_t   frame;
    size_t            used = 0u;

    PL_CHECK(frame_len <= PL_LINK_FRAME_SIZE(len));
    pl_link_encoder_init(&enc);
    enc.seq = seq;
    memset(out, UNTOUCHED, sizeof out);
    PL_CHECK_EQ(pl_link_encode(&enc, out, frame_len, id, payload, len), frame_len);
    PL_CHECK_MEM_EQ(out, expected, frame_len);
    PL_CHECK_EQ(out[frame_len], UNTOUCHED);

    pl_link_decoder_init(&dec, out, PL_LINK_DECODER_BUFFER_SIZE(len));
    PL_CHECK_EQ(pl_link_decoder_write(&dec, expected, frame_len, &used, &frame), PL_LINK_OK);
    PL_CHECK_EQ(used, frame_len);
    PL_CHECK_EQ(frame.id, id);
    PL_CHECK_EQ(frame.seq, seq);
    PL_CHECK_EQ(frame.len, len);
    PL_CHECK_MEM_EQ(frame.payload, payload, len);
}

int main(void)
{
    reader_t r = {text, text + sizeof text};
    size_t   frames = 0u;

    while (next_line(&r)) {
        const int      failures = pl_check_failures;
        const uint8_t *name = NULL;
        const size_t   name_len = next_word(&r, &name);
        id = (uint8_t)next_number(&r);
        seq = (uint16_t)next_number(&r);
        len = next_bytes(&r, payload, sizeof payload);
        frame_len = next_bytes(&r, expected, sizeof expected);

        check_frame();
        if (pl_check_failures != failures) {
            (void)fprintf(stderr, "  (frame %.*s)\n", (int)name_len, (const char *)name);
        }
        ++frames;
    }
    PL_CHECK_EQ(frames, 10u);
    return PL_CHECK_RESULT();
}
