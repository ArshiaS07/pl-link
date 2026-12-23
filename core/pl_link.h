/**
 * @file  pl_link.h
 * @brief Framed messages over a byte stream.
 *
 * Transmits messages over a medium that transports bytes in order but may lose or damage them, for
 * example a serial line or USB CDC. Each message has a type (id) and a payload and is sent as one
 * frame with a sequence number and a CRC-32. The receiver delivers intact frames only and reports
 * damaged and lost ones. The frame format is specified in docs/format.md.
 *
 * The library converts between messages and bytes. It performs no input or output and has no
 * dependency on a transport or a clock. The two directions of a connection are independent; a
 * participant that sends and receives uses one encoder and one decoder.
 *
 * An encoder or decoder object is used by one context at a time. Pointer arguments are checked by
 * assertions.
 */
#ifndef PL_LINK_H
#define PL_LINK_H

#include "pl_cobs.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Maximum size of a frame, including the delimiter: payload + 9 bytes up to a payload of 247
 *        bytes.
 *
 * Constant expression if the argument is one. The argument is evaluated more than once.
 *
 * @param payload  Size of the payload in bytes.
 */
#define PL_LINK_FRAME_SIZE(payload) (PL_COBS_ENCODED_SIZE((payload) + 7u) + 1u)

/**
 * @brief Size of the buffer of a decoder. Constant expression if the argument is one.
 *
 * @param payload  Maximum size of a payload in bytes.
 */
#define PL_LINK_DECODER_BUFFER_SIZE(payload) ((payload) + 7u)

/** @name Sending */
/** @{ */

/** @brief Encoder instance. All fields are private. */
typedef struct {
    pl_cobs_encoder_t cobs;
    uint8_t          *buf;
    uint32_t          crc; /**< CRC register of the frame in progress. */
    uint16_t          seq; /**< Sequence number of the next frame. */
} pl_link_encoder_t;

/**
 * @brief Initializes an encoder. The first frame has the sequence number 0.
 *
 * @param enc  Encoder instance.
 */
void pl_link_encoder_init(pl_link_encoder_t *enc);

/**
 * @brief Generates a frame, including the delimiter.
 *
 * Every call uses a sequence number, also if it fails or if the frame is not transmitted. The
 * receiver reports such a frame as lost.
 *
 * @param enc      Encoder instance.
 * @param dst      Destination. Must not overlap the payload.
 * @param size     Size of the destination in bytes. PL_LINK_FRAME_SIZE(len) is always sufficient.
 * @param id       Message type.
 * @param payload  Payload. May be NULL if @p len is 0.
 * @param len      Size of the payload in bytes.
 * @return Size of the frame, or 0 if the destination is too small.
 */
size_t pl_link_encode(pl_link_encoder_t *enc, void *dst, size_t size, uint8_t id,
                      const void *payload, size_t len);

/**
 * @brief Starts a frame whose payload is written in parts.
 *
 * Uses a sequence number in the same way as pl_link_encode(). A frame in progress is discarded.
 *
 * @param enc   Encoder instance.
 * @param dst   Destination for the frame.
 * @param size  Size of the destination in bytes.
 * @param id    Message type.
 */
void pl_link_encoder_begin(pl_link_encoder_t *enc, void *dst, size_t size, uint8_t id);

/**
 * @brief Appends data to the payload of the frame in progress.
 *
 * If the destination is full, pl_link_encoder_finish() returns 0.
 *
 * @param enc  Encoder instance.
 * @param src  Data. May be NULL if @p len is 0.
 * @param len  Size of the data in bytes.
 */
void pl_link_encoder_write(pl_link_encoder_t *enc, const void *src, size_t len);

/**
 * @brief Completes the frame in progress, including the delimiter.
 *
 * Called once for each pl_link_encoder_begin().
 *
 * @param enc  Encoder instance.
 * @return Size of the frame, or 0 if the destination is too small.
 */
size_t pl_link_encoder_finish(pl_link_encoder_t *enc);

/** @} */

/** @name Receiving */
/** @{ */

/** @brief Status codes of the decoder functions. Errors are negative. */
typedef enum {
    PL_LINK_OK = 0,             /**< Valid frame. */
    PL_LINK_PENDING = 1,        /**< All input used, no frame completed. */
    PL_LINK_ERR_MALFORMED = -1, /**< Frame discarded: not a valid COBS encoding. */
    PL_LINK_ERR_OVERFLOW = -2,  /**< Frame discarded: larger than the buffer. */
    PL_LINK_ERR_CRC = -3,       /**< Frame discarded: CRC mismatch, or too short. */
} pl_link_status_t;

/** @brief Received frame. */
typedef struct {
    const uint8_t *payload; /**< Located in the buffer of the decoder. */
    size_t         len;     /**< Size of the payload in bytes. */
    uint16_t       seq;     /**< Sequence number. */
    uint16_t       lost;    /**< Number of frames lost directly before this frame, if known. */
    uint8_t        id;      /**< Message type. */
    /**
     * The frame directly follows the previous valid frame. If false and @ref lost is 0, the number
     * of lost frames is unknown: first frame, or the sender has restarted or repeated a frame.
     */
    bool contiguous;
} pl_link_frame_t;

/** @brief Totals since the initialization, modulo 2^32. */
typedef struct {
    uint32_t frames;     /**< Valid frames. */
    uint32_t malformed;  /**< PL_LINK_ERR_MALFORMED results. */
    uint32_t overflows;  /**< PL_LINK_ERR_OVERFLOW results. */
    uint32_t crc_errors; /**< PL_LINK_ERR_CRC results. */
    uint32_t lost;       /**< Sum of pl_link_frame_t::lost; includes discarded frames. */
    uint32_t restarts;   /**< Sequence numbers that were not ahead of the previous one. */
} pl_link_stats_t;

/** @brief Decoder instance. All fields are private. */
typedef struct {
    pl_cobs_decoder_t cobs;
    const uint8_t    *buf;
    pl_link_stats_t   stats;
    uint16_t          seq;    /**< Sequence number of the last valid frame. */
    bool              seq_ok; /**< @ref seq is valid. */
    bool              synced; /**< A delimiter has been received. */
} pl_link_decoder_t;

/**
 * @brief Initializes a decoder and clears its statistics.
 *
 * The input may start at any position of the stream. A partial frame before the first delimiter is
 * discarded and is neither reported nor counted.
 *
 * @param dec   Decoder instance.
 * @param buf   Buffer for one frame.
 * @param size  Size of the buffer in bytes, PL_LINK_DECODER_BUFFER_SIZE() of the maximum payload.
 *              At least PL_LINK_DECODER_BUFFER_SIZE(0).
 */
void pl_link_decoder_init(pl_link_decoder_t *dec, void *buf, size_t size);

/**
 * @brief Decodes a received byte.
 *
 * Every frame leads to one status other than PL_LINK_PENDING. After an error, decoding continues
 * with the frame that follows the next delimiter.
 *
 * @param dec    Decoder instance.
 * @param byte   Received byte.
 * @param frame  Set for PL_LINK_OK, otherwise not modified. The payload is valid until the next
 *               byte is decoded.
 * @return Status, see @ref pl_link_status_t.
 */
pl_link_status_t pl_link_decoder_put(pl_link_decoder_t *dec, uint8_t byte, pl_link_frame_t *frame);

/**
 * @brief Decodes received data, up to the first status other than PL_LINK_PENDING.
 *
 * The call is repeated with the remaining input until it returns PL_LINK_PENDING:
 *
 * @code
 * do {
 *     status = pl_link_decoder_write(&dec, src, len, &used, &frame);
 *     src += used;
 *     len -= used;
 *     if (status == PL_LINK_OK) {
 *         process(&frame);
 *     }
 * } while (status != PL_LINK_PENDING);
 * @endcode
 *
 * @param dec    Decoder instance.
 * @param src    Received data. May be NULL if @p len is 0.
 * @param len    Size of the data in bytes.
 * @param used   Number of bytes decoded.
 * @param frame  See pl_link_decoder_put().
 * @return Status, see @ref pl_link_status_t. PL_LINK_PENDING if the data was used completely.
 */
pl_link_status_t pl_link_decoder_write(pl_link_decoder_t *dec, const void *src, size_t len,
                                       size_t *used, pl_link_frame_t *frame);

/**
 * @brief Discards the input up to and including the next delimiter.
 *
 * For use after a known loss of received data. Optional, since the CRC detects the damaged frame.
 * The discarded frame is not reported as an error, but as lost by the next valid frame.
 *
 * @param dec  Decoder instance.
 */
void pl_link_decoder_resync(pl_link_decoder_t *dec);

/**
 * @brief Discards the last sequence number. The next valid frame is handled as the first one.
 *
 * For use after a known restart of the sender.
 *
 * @param dec  Decoder instance.
 */
void pl_link_decoder_seq_reset(pl_link_decoder_t *dec);

/**
 * @brief Returns the statistics.
 *
 * @param dec    Decoder instance.
 * @param stats  Statistics.
 */
void pl_link_decoder_stats(const pl_link_decoder_t *dec, pl_link_stats_t *stats);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* PL_LINK_H */
