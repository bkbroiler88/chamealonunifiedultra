/* SPDX-License-Identifier: GPL-3.0-only
 *
 * CRC-16/ICLASS  (de-risk spike, host-only — not yet wired into firmware)
 *
 * Parameters taken VERBATIM from Proxmark3 common/crc16.c (RfidResearchGroup):
 *     poly   = 0x1021   (reflected 0x8408)
 *     init   = 0x4807   (reflected 0xE012)
 *     refin  = true
 *     refout = true
 *     xorout = 0x0000   (the code path crc16_iclass() applies NO final xor;
 *                        the source comment's "xorout=0x0BC3" is NOT in code)
 *     append = low byte first, then high byte
 *     check  = residue 0x0000 over (data || crc)
 *
 * iCLASS shares ISO14443's CRC *construction* but uses this different init,
 * which is why ISO15693's own crc (init 0xFFFF, X.25) does not validate an
 * iCLASS frame. See PICOPASS_FSK_DERISK.md.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Canonical reflected implementation (reversed poly, LSB-first). */
uint16_t crc16_iclass(const uint8_t *data, size_t len);

/* Independent table-driven implementation mirroring Proxmark crc16_fast();
 * exposed so the spike can cross-check the two against each other. */
uint16_t crc16_iclass_proxmark(const uint8_t *data, size_t len);

/* Append the 2-byte CRC after len payload bytes (data must have room for +2). */
void crc16_iclass_append(uint8_t *data, size_t len);

/* True when the final two bytes hold the correct CRC (residue == 0). */
int crc16_iclass_check(const uint8_t *data, size_t len);
