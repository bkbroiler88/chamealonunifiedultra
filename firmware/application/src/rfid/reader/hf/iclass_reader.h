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

/* Authenticated read of one block with the leaked legacy Standard key:
 * ACTALL->IDENTIFY->SELECT->READCHECK->(diversify+MAC)->CHECK->READ block.
 * keytype 0 = debit (Kd), non-zero = credit (Kc). Output (30 bytes):
 *   [0] flags (b0 SELECT, b1 e-purse, b2 auth, b3 block read), [1] block,
 *   [2..9] CSN, [10..17] e-purse, [18..21] card MAC, [22..29] block data.
 * Always STATUS_HF_TAG_OK once the field exchange ran (inspect flags); a
 * STATUS_HF_* error means the card never answered anticollision. Caller manages
 * the field (hf_radio_open/close). */
uint16_t iclass_reader_auth_read(uint8_t block, uint8_t keytype, uint8_t *output, uint16_t *size);
