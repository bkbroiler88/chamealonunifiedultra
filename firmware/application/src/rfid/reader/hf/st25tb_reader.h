#pragma once
#include <stdint.h>

/* SELECT + UID + block dump for the ST25TB family, read-only. Ported from
 * SecLabz/ChameleonUnleashed's st25tb_reader.c; out of scope here: write,
 * tearoff, the anti-tear repair database, and ChameleonUnleashed's
 * anticollision retry-with-reset-inventory (single tag in the field only).
 *
 * out layout: uid[8] | chip_id[1] | known_product[1] | total_blocks[1] |
 * blocks[n*4]. blocks is empty when known_product is 0 (UID doesn't match
 * a known ST25TB product -- no block layout to assume). Otherwise
 * total_blocks is the data blocks for this product plus the system block
 * (e.g. 17 for a 512-bit part, 65 for a 02K, 129 for a 04K), and blocks is
 * that many 0..N-1 data blocks then the system block, in order, stopping
 * at the first failed read; *out_len is 11 + however many were read, so a
 * short read is visible without a separate status field.
 */
uint16_t st25tb_reader_scan(uint8_t *out, uint16_t *out_len);

#if CONFIG_ENABLE_ST25TB_BLOCK
/* Guarded single-block WRITE for the ST25TB/SRIX family (reader side), ported
 * from ChameleonUnleashed's st25tb_reader.c write path. Scope-limited to general
 * EEPROM blocks: counter/OTP (low blocks) and the system block have one-time-
 * programmable semantics and are deferred to the tear-off port, which handles
 * them deliberately -- a write to one of those returns STATUS_NOT_IMPLEMENTED.
 *
 * Request wire: uid[8] | block[1] | expected_old[4] | new[4]  (17 bytes).
 * Verifies the tag UID matches, that the current block equals expected_old
 * (no blind overwrite), no-ops when new == current, writes (ST25TB WRITE_BLOCK
 * 0x09), holds the field for the programming time, then reads the block back.
 * out: the 4 read-back bytes. STATUS_HF_TAG_OK only when the read-back == new. */
uint16_t st25tb_reader_write_block(const uint8_t *data, uint8_t *out, uint16_t *out_len);
#endif
