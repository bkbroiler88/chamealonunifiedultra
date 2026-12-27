/* SPDX-License-Identifier: GPL-3.0-only
 *
 * CRC-16/ICLASS — shared by the iCLASS reader and (future) emulation paths.
 *
 * Parameters from Proxmark3 common/crc16.c (crc16_iclass):
 *   poly 0x1021 (reflected 0x8408), init 0x4807 (reflected 0xE012),
 *   refin=true, refout=true, no final XOR, CRC appended low byte first,
 *   a valid frame has residue 0x0000 over (data || crc).
 *
 * iCLASS shares ISO14443's CRC *construction* but uses this init, so the
 * ISO15693 CRC (init 0xFFFF) in frame.c will NOT validate an iCLASS frame.
 * Host-validated three independent ways in
 * docs/unified/port-staging/picopass-fsk-spike/ (check("123456789")=0x5D04).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

uint16_t iclass_crc16(const uint8_t *data, size_t len);
/* Append the 2-byte CRC after len payload bytes (room for +2 required). */
void iclass_crc16_append(uint8_t *data, size_t len);
/* True when the trailing two bytes hold the correct CRC (residue == 0). */
bool iclass_crc16_check(const uint8_t *data, size_t len);
