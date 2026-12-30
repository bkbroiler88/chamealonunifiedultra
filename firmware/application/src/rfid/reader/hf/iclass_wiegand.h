/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * iCLASS / Picopass legacy credential (block 7) -> Wiegand PACS decode.
 *
 * Extraction ported from Proxmark3 client/src/cmdhficlass.c
 * iclass_decode_credentials() (legacy, encryption=None path): the credential
 * block holds the Wiegand bitstream right-justified under a single leading '1'
 * sentinel; strip leading zeros to the top set bit, and when the resulting
 * length is a known sentinel length, drop that leading '1'. One iCLASS block is
 * 64 bits, so the single-block form needs only a uint64 (no 96-bit split).
 *
 * The recovered bitstream is handed to the in-tree Wiegand format table
 * (rfid/nfctag/lf/protocols/wiegand.c unpack()), shared with the LF HID path.
 *
 * Host-validated (round-trip through pack/unpack for H10301/H10306/C1K35S/
 * SIE36/H10304 + a non-sentinel passthrough) via wiegand_kat.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool     valid;        /* a format matched and its parity checked */
    uint8_t  length;       /* recovered Wiegand bit length (sentinel removed) */
    uint8_t  format;       /* card_format_t of the matched format, 0 if none */
    uint32_t facility_code;
    uint64_t card_number;
    uint32_t issue_level;
    uint32_t oem;
} iclass_pacs_t;

/* Decode an 8-byte iCLASS credential block into PACS fields. Returns false only
 * when the block is empty (all zero); otherwise fills length/bitstream even if
 * no known format matched (out->valid == false, out->format == 0). */
bool iclass_wiegand_decode(const uint8_t block[8], iclass_pacs_t *out);
