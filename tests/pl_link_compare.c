/**
 * @file  pl_link_compare.c
 * @brief Command line access to pl_link for the comparison with the Python implementation.
 *
 *   pl_link_compare encode                        standard input: lines "<id> <payload>"
 *                                                 output: one frame per line
 *   pl_link_compare decode <payload max> <piece>  standard input: a stream, read in pieces
 *                                                 output: results as in vectors/streams.txt
 */
#include "pl_link.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAYLOAD_MAX 2048u
#define LINE_SIZE   (2u * PAYLOAD_MAX + 16u)

static void print_bytes(const uint8_t *bytes, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        (void)printf("%02x", (unsigned)bytes[i]);
    }
    (void)puts(len == 0u ? "-" : "");
}

static int encode(void)
{
    static char       line[LINE_SIZE];
    static uint8_t    payload[PAYLOAD_MAX];
    static uint8_t    frame[PL_LINK_FRAME_SIZE(PAYLOAD_MAX)];
    pl_link_encoder_t enc;

    pl_link_encoder_init(&enc);
    while (fgets(line, sizeof line, stdin) != NULL) {
        char         *pos = NULL;
        const uint8_t id = (uint8_t)strtoul(line, &pos, 10);
        size_t        len = 0u;

        ++pos; /* space */
        while (len < PAYLOAD_MAX && pos[0] != '-' && pos[0] != '\n' && pos[0] != '\0') {
            const char digits[3] = {pos[0], pos[1], '\0'};
            payload[len] = (uint8_t)strtoul(digits, NULL, 16);
            ++len;
            pos += 2;
        }
        print_bytes(frame, pl_link_encode(&enc, frame, sizeof frame, id, payload, len));
    }
    return EXIT_SUCCESS;
}

static void print_result(pl_link_status_t status, const pl_link_frame_t *frame)
{
    switch (status) {
    case PL_LINK_OK:
        (void)printf("frame %u %u %u %d ", (unsigned)frame->id, (unsigned)frame->seq,
                     (unsigned)frame->lost, frame->contiguous ? 1 : 0);
        print_bytes(frame->payload, frame->len);
        break;
    case PL_LINK_ERR_MALFORMED:
        (void)puts("error malformed");
        break;
    case PL_LINK_ERR_OVERFLOW:
        (void)puts("error overflow");
        break;
    case PL_LINK_ERR_CRC:
        (void)puts("error crc");
        break;
    case PL_LINK_PENDING:
        break;
    }
}

static int decode(size_t payload_max, size_t piece)
{
    static uint8_t    buf[PL_LINK_DECODER_BUFFER_SIZE(PAYLOAD_MAX)];
    static uint8_t    input[4096];
    pl_link_decoder_t dec;
    pl_link_stats_t   stats;
    size_t            len = 0u;

    if (payload_max > PAYLOAD_MAX || piece == 0u || piece > sizeof input) {
        return EXIT_FAILURE;
    }
    pl_link_decoder_init(&dec, buf, PL_LINK_DECODER_BUFFER_SIZE(payload_max));
    while ((len = fread(input, 1u, piece, stdin)) > 0u) {
        size_t           pos = 0u;
        pl_link_status_t status = PL_LINK_PENDING;
        do {
            pl_link_frame_t frame;
            size_t          used = 0u;
            status = pl_link_decoder_write(&dec, input + pos, len - pos, &used, &frame);
            pos += used;
            print_result(status, &frame);
        } while (status != PL_LINK_PENDING);
    }
    pl_link_decoder_stats(&dec, &stats);
    (void)printf("stats %lu %lu %lu %lu %lu %lu\n", (unsigned long)stats.frames,
                 (unsigned long)stats.malformed, (unsigned long)stats.overflows,
                 (unsigned long)stats.crc_errors, (unsigned long)stats.lost,
                 (unsigned long)stats.restarts);
    return EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "encode") == 0) {
        return encode();
    }
    if (argc == 4 && strcmp(argv[1], "decode") == 0) {
        return decode(strtoul(argv[2], NULL, 10), strtoul(argv[3], NULL, 10));
    }
    (void)fputs("usage: pl_link_compare encode | decode <payload max> <piece>\n", stderr);
    return EXIT_FAILURE;
}
