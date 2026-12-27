/* SPDX-License-Identifier: GPL-3.0-only
 * CRC-16/ICLASS — see crc16_iclass.h for the cited parameters. */
#include "crc16_iclass.h"

/* ---- Implementation A: canonical reflected CRC (reversed poly, LSB-first) ----
 * refin=refout=true with poly 0x1021 => process bits LSB-first with the
 * reversed poly 0x8408, starting from reflect16(init) = reflect16(0x4807). */
#define ICLASS_REFLECTED_POLY 0x8408u
#define ICLASS_REFLECTED_INIT 0xE012u /* reflect16(0x4807) */

uint16_t crc16_iclass(const uint8_t *data, size_t len) {
    uint16_t crc = ICLASS_REFLECTED_INIT;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 1u) ? (uint16_t)((crc >> 1) ^ ICLASS_REFLECTED_POLY)
                             : (uint16_t)(crc >> 1);
    }
    return crc; /* refout matches domain, xorout = 0 */
}

/* ---- Implementation B: table-driven, mirroring Proxmark crc16_fast() ----
 * generate_table(0x1021, refin=true): entry starts reflect8(i)<<8, MSB-first
 * poly loop, reflect16 at the end. Update step crc = (crc>>8) ^ tbl[(crc^b)&0xff],
 * starting crc = reflect16(init). With refin==refout there is no final reflect. */
static uint8_t reflect8(uint8_t v) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++)
        if (v & (1u << i)) r |= (uint8_t)(0x80u >> i);
    return r;
}
static uint16_t reflect16(uint16_t v) {
    uint16_t r = 0;
    for (int i = 0; i < 16; i++)
        if (v & (1u << i)) r |= (uint16_t)(0x8000u >> i);
    return r;
}

static uint16_t g_tbl[256];
static int g_tbl_ready = 0;

static void build_table(void) {
    for (int i = 0; i < 256; i++) {
        uint16_t c = (uint16_t)(reflect8((uint8_t)i) << 8);
        for (int b = 0; b < 8; b++)
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u)
                              : (uint16_t)(c << 1);
        g_tbl[i] = reflect16(c);
    }
    g_tbl_ready = 1;
}

uint16_t crc16_iclass_proxmark(const uint8_t *data, size_t len) {
    if (!g_tbl_ready) build_table();
    if (len == 0) return (uint16_t)~0x4807u; /* Proxmark n==0 special case */
    uint16_t crc = reflect16(0x4807u);        /* = 0xE012 */
    for (size_t i = 0; i < len; i++)
        crc = (uint16_t)((crc >> 8) ^ g_tbl[(crc ^ data[i]) & 0xffu]);
    return crc;
}

void crc16_iclass_append(uint8_t *data, size_t len) {
    uint16_t crc = crc16_iclass(data, len);
    data[len]     = (uint8_t)(crc & 0xffu);        /* low byte first */
    data[len + 1] = (uint8_t)((crc >> 8) & 0xffu);
}

int crc16_iclass_check(const uint8_t *data, size_t len) {
    /* len includes the 2 appended CRC bytes; residue over the whole is 0. */
    return crc16_iclass(data, len) == 0;
}
