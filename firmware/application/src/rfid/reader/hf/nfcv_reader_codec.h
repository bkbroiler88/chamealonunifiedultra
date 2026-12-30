#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFCV_READER_MAX_FRAME 24u
#define NFCV_READER_IQ_SAMPLES 11264u
#define NFCV_READER_MAX_TICKS (12u + 32u * NFCV_READER_MAX_FRAME)
/* One level per 128 carrier cycles: 1 is an ASK pause, 0 is carrier. */
size_t nfcv_reader_encode(const uint8_t *frame, size_t length, uint8_t *levels, size_t capacity);
/* Single-subcarrier, high-rate ISO15693 responses, including CRC bytes. */
size_t nfcv_reader_decode_iq(const uint8_t *samples, size_t count, uint8_t *frame,
                             size_t capacity, unsigned *offset);
size_t nfcv_reader_decode_iq_checked(const uint8_t *samples, size_t count, uint8_t *frame,
    size_t capacity, unsigned *offset, bool *crc_error);

/* CRC validator: true when the first `len` bytes (payload + trailing CRC) form a
 * valid frame. The single-subcarrier fc/32 demod (SOF 0x1D/EOF 0xB8) is shared
 * between ISO15693 and iCLASS/Picopass, which differ only in CRC (init 0x4807);
 * this lets the iCLASS reader reuse the exact demod with its own CRC. */
typedef bool (*nfcv_crc_check_fn)(const uint8_t *data, uint16_t len);
size_t nfcv_reader_decode_iq_crc(const uint8_t *samples, size_t count, uint8_t *frame,
    size_t capacity, unsigned *offset, bool *crc_error, nfcv_crc_check_fn check);

/* Decode a single-subcarrier reply WITHOUT CRC validation (iCLASS READCHECK
 * e-purse and CHECK card-MAC replies carry no CRC). Returns the frame length. */
size_t nfcv_reader_decode_iq_raw(const uint8_t *samples, size_t count, uint8_t *frame,
    size_t capacity, unsigned *offset, bool *crc_error);
