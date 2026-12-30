/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See iclass_wiegand.h for provenance (Proxmark3 iclass_decode_credentials). */
#include "iclass_wiegand.h"
#include "rfid/nfctag/lf/protocols/wiegand.h"
#include <string.h>

/* Sentinel lengths: a leading '1' that makes the recovered length one past a
 * common Wiegand format (Proxmark cmdhficlass.c). */
static bool is_sentinel_length(uint8_t binlen) {
    switch (binlen) {
        case 27: case 31: case 34: case 35:
        case 36: case 37: case 38: case 47: case 49:
            return true;
        default:
            return false;
    }
}

bool iclass_wiegand_decode(const uint8_t block[8], iclass_pacs_t *out) {
    memset(out, 0, sizeof(*out));

    uint64_t raw = 0;
    for (int i = 0; i < 8; i++) {
        raw = (raw << 8) | block[i];           /* big-endian */
    }
    if (raw == 0) {
        return false;                          /* empty block, nothing to decode */
    }

    int top = 63;
    while (top >= 0 && !((raw >> top) & 1ULL)) {
        top--;                                 /* highest set bit = sentinel/MSB */
    }
    uint8_t  binlen = (uint8_t)(top + 1);
    uint64_t val    = (top >= 63) ? raw : (raw & ((1ULL << (top + 1)) - 1));

    if (is_sentinel_length(binlen)) {
        val &= ~(1ULL << top);                 /* strip the leading '1' sentinel */
        binlen--;
    }

    out->length = binlen;

    /* hand the recovered bitstream to the shared LF/HF Wiegand format table;
     * one block is <= 64 bits so hi is always 0. */
    wiegand_card_t *card = unpack(0, binlen, 0, val);
    if (card != NULL) {
        out->valid         = true;
        out->format        = card->format;
        out->facility_code = card->facility_code;
        out->card_number   = card->card_number;
        out->issue_level   = card->issue_level;
        out->oem           = card->oem;
        free(card);
    }
    return true;
}
