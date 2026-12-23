/**
 * @file  pl_link.c
 * @brief Frame encoder and decoder. Format: docs/format.md.
 */
#include "pl_link.h"

#include "pl_byteorder.h"
#include "pl_crc.h"

#include <assert.h>

/* Decoded frame: id u8, seq u16, payload, crc u32, little-endian. */
#define SEQ_OFFSET     1u
#define PAYLOAD_OFFSET 3u
#define CRC_SIZE       4u
#define OVERHEAD       (PAYLOAD_OFFSET + CRC_SIZE)

static_assert(PL_LINK_DECODER_BUFFER_SIZE(0u) == OVERHEAD,
              "PL_LINK_DECODER_BUFFER_SIZE does not match the format");

/** Sequence numbers this far ahead of the expected one are behind it (RFC 1982). */
#define SEQ_HALF 0x8000u

void pl_link_encoder_init(pl_link_encoder_t *enc)
{
    assert(enc != NULL);

    enc->seq = 0u;
}

/* Same order as in pl_link_encode(). NOLINTNEXTLINE(bugprone-easily-swappable-parameters) */
void pl_link_encoder_begin(pl_link_encoder_t *enc, void *dst, size_t size, uint8_t id)
{
    assert(enc != NULL);
    assert(dst != NULL);

    uint8_t header[PAYLOAD_OFFSET];

    header[0] = id;
    pl_byteorder_put_u16le(&header[SEQ_OFFSET], enc->seq);
    ++enc->seq;

    /* One byte is reserved for the delimiter. */
    pl_cobs_encoder_init(&enc->cobs, dst, size > 0u ? size - 1u : 0u);
    enc->buf = (uint8_t *)dst;
    enc->crc = pl_crc_init(&pl_crc_32_iso_hdlc);
    pl_link_encoder_write(enc, header, sizeof header);
}

void pl_link_encoder_write(pl_link_encoder_t *enc, const void *src, size_t len)
{
    assert(enc != NULL);
    assert(src != NULL || len == 0u);

    enc->crc = pl_crc_update(&pl_crc_32_iso_hdlc, enc->crc, src, len);
    pl_cobs_encoder_write(&enc->cobs, src, len);
}

size_t pl_link_encoder_finish(pl_link_encoder_t *enc)
{
    assert(enc != NULL);

    uint8_t crc[CRC_SIZE];

    pl_byteorder_put_u32le(crc, pl_crc_finish(&pl_crc_32_iso_hdlc, enc->crc));
    pl_cobs_encoder_write(&enc->cobs, crc, sizeof crc);

    const size_t len = pl_cobs_encoder_finish(&enc->cobs);
    if (len == 0u) {
        return 0u;
    }
    enc->buf[len] = PL_COBS_DELIMITER;
    return len + 1u;
}

size_t pl_link_encode(pl_link_encoder_t *enc, void *dst, size_t size, uint8_t id,
                      const void *payload, size_t len)
{
    pl_link_encoder_begin(enc, dst, size, id);
    pl_link_encoder_write(enc, payload, len);
    return pl_link_encoder_finish(enc);
}

void pl_link_decoder_init(pl_link_decoder_t *dec, void *buf, size_t size)
{
    assert(dec != NULL);
    assert(size >= OVERHEAD);

    pl_cobs_decoder_init(&dec->cobs, buf, size);
    dec->buf = (const uint8_t *)buf;
    dec->stats = (pl_link_stats_t){0};
    dec->seq = 0u;
    dec->seq_ok = false;
    dec->synced = false;
}

/** Evaluates a sequence number and updates the reference and the statistics. */
static void seq_update(pl_link_decoder_t *dec, pl_link_frame_t *frame)
{
    const uint16_t ahead = (uint16_t)(frame->seq - dec->seq - 1u);

    if (dec->seq_ok) {
        if (ahead < SEQ_HALF) {
            frame->contiguous = ahead == 0u;
            frame->lost = ahead;
            dec->stats.lost += ahead;
        } else {
            ++dec->stats.restarts;
        }
    }
    dec->seq = frame->seq;
    dec->seq_ok = true;
}

/** Checks a decoded frame of len bytes in the buffer. */
static pl_link_status_t frame_check(pl_link_decoder_t *dec, size_t len, pl_link_frame_t *frame)
{
    if (len < OVERHEAD) {
        return PL_LINK_ERR_CRC;
    }
    const size_t   crc_offset = len - CRC_SIZE;
    const uint32_t crc = pl_crc_compute(&pl_crc_32_iso_hdlc, dec->buf, crc_offset);
    if (crc != pl_byteorder_get_u32le(&dec->buf[crc_offset])) {
        return PL_LINK_ERR_CRC;
    }
    *frame = (pl_link_frame_t){.payload = &dec->buf[PAYLOAD_OFFSET],
                               .len = len - OVERHEAD,
                               .seq = pl_byteorder_get_u16le(&dec->buf[SEQ_OFFSET]),
                               .id = dec->buf[0]};
    seq_update(dec, frame);
    return PL_LINK_OK;
}

pl_link_status_t pl_link_decoder_put(pl_link_decoder_t *dec, uint8_t byte, pl_link_frame_t *frame)
{
    assert(dec != NULL);
    assert(frame != NULL);

    const bool       synced = dec->synced;
    pl_link_status_t status = PL_LINK_PENDING;

    if (byte == PL_COBS_DELIMITER) {
        dec->synced = true;
    }
    switch (pl_cobs_decoder_put(&dec->cobs, byte)) {
    case PL_COBS_PENDING:
        return PL_LINK_PENDING;
    case PL_COBS_OK:
        status = frame_check(dec, pl_cobs_decoder_len(&dec->cobs), frame);
        break;
    case PL_COBS_ERR_MALFORMED:
        status = PL_LINK_ERR_MALFORMED;
        break;
    case PL_COBS_ERR_OVERFLOW:
        status = PL_LINK_ERR_OVERFLOW;
        break;
    }

    if (status == PL_LINK_OK) {
        ++dec->stats.frames;
        return PL_LINK_OK;
    }
    if (!synced) {
        /* End of a frame whose start was not received. */
        return PL_LINK_PENDING;
    }
    if (status == PL_LINK_ERR_CRC) {
        ++dec->stats.crc_errors;
    } else if (status == PL_LINK_ERR_MALFORMED) {
        ++dec->stats.malformed;
    } else {
        ++dec->stats.overflows;
    }
    return status;
}

pl_link_status_t pl_link_decoder_write(pl_link_decoder_t *dec, const void *src, size_t len,
                                       size_t *used, pl_link_frame_t *frame)
{
    assert(dec != NULL);
    assert(src != NULL || len == 0u);
    assert(used != NULL);
    assert(frame != NULL);

    const uint8_t   *bytes = (const uint8_t *)src;
    pl_link_status_t status = PL_LINK_PENDING;
    size_t           i = 0u;

    while (i < len && status == PL_LINK_PENDING) {
        status = pl_link_decoder_put(dec, bytes[i], frame);
        ++i;
    }
    *used = i;
    return status;
}

void pl_link_decoder_resync(pl_link_decoder_t *dec)
{
    assert(dec != NULL);

    pl_cobs_decoder_resync(&dec->cobs);
}

void pl_link_decoder_seq_reset(pl_link_decoder_t *dec)
{
    assert(dec != NULL);

    dec->seq_ok = false;
}

void pl_link_decoder_stats(const pl_link_decoder_t *dec, pl_link_stats_t *stats)
{
    assert(dec != NULL);
    assert(stats != NULL);

    *stats = dec->stats;
}
