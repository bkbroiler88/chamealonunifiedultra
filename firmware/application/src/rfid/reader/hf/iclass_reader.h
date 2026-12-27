/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>

/* iCLASS / Picopass reader — Increment 1: read the card serial number (CSN).
 * Caller must have the RC522-SDR field up (hf_radio_open) and call
 * hf_radio_close() afterwards, same as the HF15 reader.
 *
 * Runs ACTALL -> IDENTIFY (anticollision) -> SELECT -> READ block0. On success
 * `output` holds: [0] = flags (bit0 SELECT ok, bit1 READ-block0 matched),
 * [1..8] = the 8-byte CSN; *size = 9. Returns STATUS_HF_TAG_OK, or a
 * STATUS_HF_* error (NO tag / ERR_STAT) if the card never answered IDENTIFY. */
uint16_t iclass_reader_read_csn(uint8_t *output, uint16_t *size);
