/**
 * @file  test_pl_link_streams.c
 * @brief Decoding of the streams in vectors/streams.txt, each input as a whole and byte by byte.
 */
#include "pl_check.h"
#include "pl_link.h"
#include "test_vectors.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PAYLOAD_MAX 247u
#define INPUT_MAX   300u

static const uint8_t text[] = {
#include "streams.inc"
};

static uint8_t buf[PL_LINK_DECODER_BUFFER_SIZE(PAYLOAD_MAX)];
static uint8_t input[INPUT_MAX];
static uint8_t payload[PAYLOAD_MAX];

/* Compares a status with the next line of the text. */
static void check_result(reader_t *r, pl_link_status_t status, const pl_link_frame_t *frame)
{
    PL_CHECK(next_line(r));
    if (accept_word(r, "frame")) {
        PL_CHECK_EQ(status, PL_LINK_OK);
        if (status == PL_LINK_OK) {
            PL_CHECK_EQ(frame->id, next_number(r));
            PL_CHECK_EQ(frame->seq, next_number(r));
            PL_CHECK_EQ(frame->lost, next_number(r));
            PL_CHECK_EQ(frame->contiguous, next_number(r) == 1u);
            const size_t len = next_bytes(r, payload, sizeof payload);
            PL_CHECK_EQ(frame->len, len);
            PL_CHECK_MEM_EQ(frame->payload, payload, len);
        }
    } else if (accept_word(r, "error")) {
        const pl_link_status_t expected = accept_word(r, "malformed")  ? PL_LINK_ERR_MALFORMED
                                          : accept_word(r, "overflow") ? PL_LINK_ERR_OVERFLOW
                                                                       : PL_LINK_ERR_CRC;
        PL_CHECK_EQ(status, expected);
    } else {
        (void)fputs("status without a line in the text\n", stderr);
        PL_CHECK(false);
    }
    skip_line(r);
}

/* Decodes the input and compares every status. */
static void check_input(reader_t *r, pl_link_decoder_t *dec, size_t len, bool bytewise)
{
    size_t pos = 0u;

    while (pos < len) {
        pl_link_frame_t  frame;
        pl_link_status_t status = PL_LINK_PENDING;
        size_t           used = 1u;
        if (bytewise) {
            status = pl_link_decoder_put(dec, input[pos], &frame);
        } else {
            status = pl_link_decoder_write(dec, input + pos, len - pos, &used, &frame);
        }
        pos += used;
        if (status != PL_LINK_PENDING) {
            check_result(r, status, &frame);
        } else {
            PL_CHECK(bytewise || pos == len);
        }
    }
}

static void check_stats(reader_t *r, const pl_link_decoder_t *dec)
{
    pl_link_stats_t stats;

    pl_link_decoder_stats(dec, &stats);
    PL_CHECK_EQ(stats.frames, next_number(r));
    PL_CHECK_EQ(stats.malformed, next_number(r));
    PL_CHECK_EQ(stats.overflows, next_number(r));
    PL_CHECK_EQ(stats.crc_errors, next_number(r));
    PL_CHECK_EQ(stats.lost, next_number(r));
    PL_CHECK_EQ(stats.restarts, next_number(r));
}

/* Processes all streams. Returns their number. */
static size_t check_text(bool bytewise)
{
    reader_t          r = {text, text + sizeof text};
    pl_link_decoder_t dec;
    size_t            streams = 0u;
    const uint8_t    *name = NULL;
    size_t            name_len = 0u;

    while (next_line(&r) && pl_check_failures == 0) {
        if (accept_word(&r, "stream")) {
            name_len = next_word(&r, &name);
            pl_link_decoder_init(&dec, buf, PL_LINK_DECODER_BUFFER_SIZE((size_t)next_number(&r)));
            ++streams;
        } else if (accept_word(&r, "in")) {
            const size_t len = next_bytes(&r, input, sizeof input);
            skip_line(&r);
            check_input(&r, &dec, len, bytewise);
        } else if (accept_word(&r, "resync")) {
            pl_link_decoder_resync(&dec);
        } else if (accept_word(&r, "seq_reset")) {
            pl_link_decoder_seq_reset(&dec);
        } else if (accept_word(&r, "stats")) {
            check_stats(&r, &dec);
        } else {
            (void)fputs("line in the text without a status\n", stderr);
            PL_CHECK(false);
        }
    }
    if (pl_check_failures != 0) {
        (void)fprintf(stderr, "  (stream %.*s, %s)\n", (int)name_len, (const char *)name,
                      bytewise ? "byte by byte" : "whole inputs");
    }
    return streams;
}

int main(void)
{
    PL_CHECK_EQ(check_text(false), 21u);
    PL_CHECK_EQ(check_text(true), 21u);
    return PL_CHECK_RESULT();
}
