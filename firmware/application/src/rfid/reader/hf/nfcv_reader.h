/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>

/* ISO15693 / NFC-V reader command handler (ported from cuu nfcv_reader.c).
 * `command` is a DATA_CMD_HF15_* id; the caller must have the field up via
 * hf_radio_open() and call hf_radio_close() afterwards. Reply bytes (tag
 * response incl. its CRC, or the HF15 read-dump layout) go to `output`/`size`.
 * This increment implements the read family (INVENTORY / GET_SYSTEM_INFO /
 * READ_BLOCK / SECURITY); DUMP, RAW, WRITE and SLIX are deferred. */
uint16_t nfcv_reader_command(uint16_t command, const uint8_t *data,
    uint8_t *output, uint16_t *size);
