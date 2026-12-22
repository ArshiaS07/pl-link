/**
 * @file  test_pl_link_asserts.c
 * @brief Assertions of pl_link. argv[1] selects a call with an invalid argument.
 */
#include "pl_check.h"
#include "pl_link.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char       *c = argc > 1 ? argv[1] : "";
    const uint8_t     in[1] = {0x01u};
    uint8_t           out[PL_LINK_FRAME_SIZE(1u)];
    uint8_t           buf[PL_LINK_DECODER_SIZE(1u)];
    size_t            used = 0u;
    pl_link_encoder_t enc;
    pl_link_decoder_t dec;
    pl_link_frame_t   frame;
    pl_link_stats_t   stats;

    pl_check_expect_assert();
    pl_link_encoder_init(&enc);
    pl_link_encoder_begin(&enc, out, sizeof out, 1u);
    pl_link_decoder_init(&dec, buf, sizeof buf);

    if (strcmp(c, "encoder_init_null_enc") == 0) {
        pl_link_encoder_init(NULL);
    } else if (strcmp(c, "encode_null_enc") == 0) {
        (void)pl_link_encode(NULL, out, sizeof out, 1u, in, 1u);
    } else if (strcmp(c, "encode_null_dst") == 0) {
        (void)pl_link_encode(&enc, NULL, sizeof out, 1u, in, 1u);
    } else if (strcmp(c, "encode_null_payload") == 0) {
        (void)pl_link_encode(&enc, out, sizeof out, 1u, NULL, 1u);
    } else if (strcmp(c, "encoder_begin_null_enc") == 0) {
        pl_link_encoder_begin(NULL, out, sizeof out, 1u);
    } else if (strcmp(c, "encoder_begin_null_dst") == 0) {
        pl_link_encoder_begin(&enc, NULL, sizeof out, 1u);
    } else if (strcmp(c, "encoder_write_null_enc") == 0) {
        pl_link_encoder_write(NULL, in, 0u);
    } else if (strcmp(c, "encoder_write_null_src") == 0) {
        pl_link_encoder_write(&enc, NULL, 1u);
    } else if (strcmp(c, "encoder_finish_null_enc") == 0) {
        (void)pl_link_encoder_finish(NULL);
    } else if (strcmp(c, "decoder_init_null_dec") == 0) {
        pl_link_decoder_init(NULL, buf, sizeof buf);
    } else if (strcmp(c, "decoder_init_null_buf") == 0) {
        pl_link_decoder_init(&dec, NULL, sizeof buf);
    } else if (strcmp(c, "decoder_init_size_6") == 0) {
        pl_link_decoder_init(&dec, buf, 6u);
    } else if (strcmp(c, "decoder_put_null_dec") == 0) {
        (void)pl_link_decoder_put(NULL, 1u, &frame);
    } else if (strcmp(c, "decoder_put_null_frame") == 0) {
        (void)pl_link_decoder_put(&dec, 1u, NULL);
    } else if (strcmp(c, "decoder_write_null_dec") == 0) {
        (void)pl_link_decoder_write(NULL, in, 0u, &used, &frame);
    } else if (strcmp(c, "decoder_write_null_src") == 0) {
        (void)pl_link_decoder_write(&dec, NULL, 1u, &used, &frame);
    } else if (strcmp(c, "decoder_write_null_used") == 0) {
        (void)pl_link_decoder_write(&dec, in, 0u, NULL, &frame);
    } else if (strcmp(c, "decoder_write_null_frame") == 0) {
        (void)pl_link_decoder_write(&dec, in, 0u, &used, NULL);
    } else if (strcmp(c, "decoder_resync_null_dec") == 0) {
        pl_link_decoder_resync(NULL);
    } else if (strcmp(c, "decoder_reset_seq_null_dec") == 0) {
        pl_link_decoder_reset_seq(NULL);
    } else if (strcmp(c, "decoder_get_stats_null_dec") == 0) {
        pl_link_decoder_get_stats(NULL, &stats);
    } else if (strcmp(c, "decoder_get_stats_null_stats") == 0) {
        pl_link_decoder_get_stats(&dec, NULL);
    }
    (void)puts("no assertion fired");
    return 1;
}
