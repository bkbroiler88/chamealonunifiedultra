/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal NFC-V radio surface for the ported ISO15693 reader (nfcv_reader.c).
 * cuu's full hf_radio.h also carried NFC-B / ST25TB tear-off; nieldk folded
 * those into nfcb_reader.c + st25tb, so this header exposes only what the HF15
 * reader uses. Implemented in nfcv_glue.c over nieldk's nfcb_reader.c SDR path. */

/* Power up the RC522-SDR frontend for NFC-V (software RX mode + field on). */
bool hf_radio_open(void);
void hf_radio_close(void);

/* One ISO15693 exchange: append CRC-16, 1-of-4 PPM encode, TX + raw I/Q
 * capture, decode the reply (CRC checked). `data`/`length` exclude the CRC;
 * `expected` is unused (NFC-V replies self-delimit). Reply (incl. its CRC) is
 * written to `reply` and its length to `received`. Returns STATUS_HF_TAG_OK,
 * _HF_TAG_NO (no reply) or _HF_ERR_STAT (CRC / encode / radio failure). */
uint16_t hf_radio_exchange(const uint8_t *data, size_t length, size_t expected,
    uint8_t *reply, size_t capacity, size_t *received);

/* Deadline hook used only by the HF15 DUMP loop; always false for now. */
bool hf_radio_expired(void);
