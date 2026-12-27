/* SPDX-License-Identifier: GPL-3.0-only */
/* NFC-V radio shim: implements the two-call surface cuu's nfcv_reader.c needs
 * (hf_radio_exchange, hf_radio_expired, + open/close) over nieldk's existing
 * RC522-SDR exchange in nfcb_reader.c. This replaces cuu's hf_radio.c (which
 * nieldk folded into nfcb_reader.c) without re-importing its NFC-B/ST25TB
 * machinery. See docs/unified/HF15_PORT_PLAN.md. */
#include "hf_radio.h"
#include "nfcb_reader.h"
#include "nfcv_reader_codec.h"
#include "iso15693/frame.h"
#include "app_status.h"
#include <string.h>

bool hf_radio_open(void) { return nfcb_open(); }
void hf_radio_close(void) { nfcb_close(); }
bool hf_radio_expired(void) { return false; }

uint16_t hf_radio_exchange(const uint8_t *data, size_t length, size_t expected,
        uint8_t *reply, size_t capacity, size_t *received) {
    (void)expected;
    *received = 0;
    /* Frame + 2 CRC bytes must fit the codec's 24-byte reader-frame cap. */
    if (length == 0 || length + 2u > NFCV_READER_MAX_FRAME) return STATUS_PAR_ERR;
    uint8_t frame[NFCV_READER_MAX_FRAME];
    memcpy(frame, data, length);
    iso15693_append_crc(frame, length);  /* writes 2 bytes at frame[length] */

    uint8_t levels[NFCV_READER_MAX_TICKS];
    size_t ticks = nfcv_reader_encode(frame, length + 2u, levels, sizeof(levels));
    if (!ticks) return STATUS_HF_ERR_STAT;

    if (!nfcv_pcd_capture(levels, ticks, NFCV_READER_IQ_SAMPLES)) return STATUS_HF_ERR_STAT;

    unsigned offset = 0;
    bool crc_error = false;
    size_t got = nfcv_reader_decode_iq_checked(nfcv_iq_samples(), NFCV_READER_IQ_SAMPLES,
            reply, capacity, &offset, &crc_error);
    if (crc_error) return STATUS_HF_ERR_STAT;
    if (!got) return STATUS_HF_TAG_NO;
    *received = got;
    return STATUS_HF_TAG_OK;
}
