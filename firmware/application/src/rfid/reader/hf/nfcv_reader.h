/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* ISO15693 / NFC-V reader command handler (ported from cuu nfcv_reader.c).
 * `command` is a DATA_CMD_HF15_* id; the caller must have the field up via
 * hf_radio_open() and call hf_radio_close() afterwards. Reply bytes (tag
 * response incl. its CRC, or the HF15 read-dump layout) go to `output`/`size`.
 * Implements the read family: INVENTORY / GET_SYSTEM_INFO / READ_BLOCK /
 * SECURITY / DUMP + RAW. */
uint16_t nfcv_reader_command(uint16_t command, const uint8_t *data,
    uint8_t *output, uint16_t *size);

/* HF15_RAW: a bounded batch of raw ISO15693 frames over one held field.
 * Request: count, then [len, frame]*; reply: count, then [status, len, reply]*. */
uint16_t nfcv_raw(uint16_t length, const uint8_t *data,
    uint8_t *output, uint16_t *size, bool *complete);

/* HF15_WRITE_BLOCK: guarded WRITE SINGLE BLOCK. Request uid[8], block,
 * expected_old[4], new[4]; reply = 4 read-back bytes. Caller holds the field. */
uint16_t nfcv_write_block(const uint8_t *data, uint8_t *output, uint16_t *size);

/* HF15_UNLOCK_PRIVACY: SLIX/SLIX-L privacy unlock with a 4-byte password
 * (RF order). Caller holds the field; status only, no reply bytes. */
uint16_t nfcv_unlock_privacy(const uint8_t password[4]);
