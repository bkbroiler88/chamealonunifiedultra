/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MF1_MAGIC_WRITE_H
#define MF1_MAGIC_WRITE_H

#include <stdint.h>

/* Guarded MIFARE Classic magic-card write operations, carved VERBATIM from
 * SecLabz/ChameleonUnleashed's rfid/reader/hf/nfca_commands.c
 * (uid_set / block0_set / trailer_set + the classic_model_check /
 * classic_access_valid helpers) so they do NOT pull in cuu's unified
 * cmd_processor_nfca mux. Logic unchanged; only the three entry points are
 * made non-static and prefixed mf1_. block0_set reuses mf1_magic_probe() from
 * mf1_magic.c to gate on confirmed gen1a/gen2. Wire formats are documented in
 * the function bodies; see docs/unified/COMMAND_ID_REGISTRY.md for the ids:
 *   MF1_UID_SET=2033, MF1_TRAILER_SET=2034, MF1_BLOCK0_SET=2038.
 * DESTRUCTIVE writes -- HW-unverified; clone Ultra + magic card only, and never
 * flashed without the user's explicit per-flash go-ahead. */

uint16_t mf1_uid_set(uint16_t length, const uint8_t *data,
                     uint8_t *output, uint16_t *output_length);
uint16_t mf1_block0_set(uint16_t length, const uint8_t *data,
                        uint8_t *output, uint16_t *output_length);
uint16_t mf1_trailer_set(uint16_t length, const uint8_t *data,
                         uint8_t *output, uint16_t *output_length);

/* Also carved VERBATIM from the same cuu nfca_commands.c:
 *   NFCA_WRITE_USER_UNIT=2049 -- one preflight-guarded write to a single
 *     Classic block or Type-2 page (reuses the type2_auth.c helpers).
 *   MF1_MAINTENANCE=2039 -- magic-card maintenance engine; mode byte data[0]
 *     0/3 = read-only inspect, 1 = preflight check, 2 = write.
 * Both are DESTRUCTIVE in their write modes and HW-unverified. */
uint16_t nfca_write_user_unit(uint16_t length, const uint8_t *data,
                              uint8_t *output, uint16_t *output_length);
uint16_t mf1_maintenance(uint16_t size, const uint8_t *data,
                         uint8_t *output, uint16_t *length);

#endif
