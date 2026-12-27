/* SPDX-License-Identifier: GPL-3.0-only
 * CRC-16/ICLASS — see iclass_crc.h for cited parameters. Canonical reflected
 * form (reversed poly 0x8408, LSB-first, start = reflect16(0x4807) = 0xE012). */
#include "iclass_crc.h"
#include <stdbool.h>

#define ICLASS_REFLECTED_POLY 0x8408u
#define ICLASS_REFLECTED_INIT 0xE012u /* reflect16(0x4807) */

uint16_t iclass_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = ICLASS_REFLECTED_INIT;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 1u) ? (uint16_t)((crc >> 1) ^ ICLASS_REFLECTED_POLY)
                             : (uint16_t)(crc >> 1);
    }
    return crc; /* refout matches domain, xorout = 0 */
}

void iclass_crc16_append(uint8_t *data, size_t len) {
    uint16_t crc = iclass_crc16(data, len);
    data[len]     = (uint8_t)(crc & 0xffu);        /* low byte first */
    data[len + 1] = (uint8_t)((crc >> 8) & 0xffu);
}

bool iclass_crc16_check(const uint8_t *data, size_t len) {
    return iclass_crc16(data, len) == 0; /* residue 0 over data||crc */
}
