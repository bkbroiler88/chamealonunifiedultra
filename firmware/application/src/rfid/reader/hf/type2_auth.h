/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
/* Carved from cuu nfca_commands.c. Request (27 bytes): model, uidlen(7),
 * uid(7)+pad, start-page, credential-kind(0/3=pwd/4=UL-C), credential(16).
 * Reply: 16 bytes (4 pages). See type2_auth.c for the wire detail. */
uint16_t mf0_type2_auth_read(uint16_t length, const uint8_t *data,
                             uint8_t *output, uint16_t *output_length);

/* Exposed for the ported NFCA_WRITE_USER_UNIT guarded-write path (shared with
 * mf1_magic_write.c) so there is only one copy of each helper.
 * type2_model_check: validates a scanned Type-2 tag against the requested model
 * (returns STATUS_HF_TAG_OK / _NO / PAR_ERR). type2_password_auth: PWD_AUTH. */
uint16_t type2_model_check(uint8_t model, const uint8_t *uid);
uint16_t type2_password_auth(const uint8_t *key);
