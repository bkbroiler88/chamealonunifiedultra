/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* ISO15693 / NFC-V reader command handler (ported from cuu nfcv_reader.c).
 * `command` is a DATA_CMD_HF15_* id; the caller must have the field up via
 * hf_radio_open() and call hf_radio_close() afterwards. Reply bytes (tag
 * response incl. its CRC, or the HF15 read-dump layout) go to `output`/`size`.
 * Implements the read family: INVENTORY / GET_SYSTEM_INFO / READ_BLOCK /
 * SECURITY / DUMP + RAW. WRITE and SLIX are deferred. */
uint16_t nfcv_reader_command(uint16_t command, const uint8_t *data,
    uint8_t *output, uint16_t *size);

/* HF15_RAW: a bounded batch of raw ISO15693 frames over one held field.
 * Request: count, then [len, frame]*; reply: count, then [status, len, reply]*. */
uint16_t nfcv_raw(uint16_t length, const uint8_t *data,
    uint8_t *output, uint16_t *size, bool *complete);
