/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * iCLASS / Picopass legacy key diversification + cipher MAC.
 *
 * Ported into chameleon-unified from the GPL loclass implementation:
 *   https://github.com/holiman/loclass  (C) 2014 Martin Holst Swende,
 *   as carried in Proxmark3 (common/iclass_ikeys.c, client/src/loclass/cipher.c,
 *   common/bitstream.c). Algorithm from Garcia, de Koning Gans, Verdult, Meriac,
 *   "Dismantling iClass and iClass Elite".
 *
 * WARNING (from the upstream source): this is reconstructed iCLASS cipher code,
 * for experimentation / authorized testing of your own cards only. Using it
 * against cards you are not authorized to test may infringe third-party IP
 * (Inside Secure / HID Global). See the reference files under
 * docs/unified/port-staging/iclass-crypto/reference/ for the full upstream notice.
 *
 * All loclass internals (bitstream helpers, hash0, the stream cipher) are kept
 * file-local in iclass_crypto.c; only these two entry points are exported, so the
 * generic upstream names never collide with the rest of the tree.
 */
#pragma once
#include <stdint.h>

/* Legacy iCLASS key diversification: div_key = hash0(DES_enc(csn, master_key)).
 * csn/master_key/div_key are each 8 bytes. */
void iclass_diversify_key(const uint8_t csn[8], const uint8_t master_key[8], uint8_t div_key[8]);

/* iCLASS stream-cipher MAC over the 12-byte cc_nr (8-byte card challenge/e-purse
 * followed by the 4-byte reader nonce) under div_key; writes the 4-byte MAC. */
void iclass_mac(const uint8_t cc_nr[12], const uint8_t div_key[8], uint8_t mac[4]);
