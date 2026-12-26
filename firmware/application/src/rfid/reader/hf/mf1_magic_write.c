/* SPDX-License-Identifier: GPL-3.0-only */
/* Carved verbatim from SecLabz/ChameleonUnleashed nfca_commands.c
 * (classic_model_check, uid_set, block0_set, classic_access_valid,
 * trailer_set). Only the three public entry points are renamed (mf1_* and
 * made non-static); all logic is unchanged. See mf1_magic_write.h. */
#include "mf1_magic_write.h"
#include "mf1_magic.h"
#include "rc522.h"
#include "app_status.h"
#include "bsp_delay.h"
#include <stdbool.h>
#include <string.h>

static uint16_t classic_model_check(uint8_t model, const picc_14a_tag_t *tag) {
    uint8_t sak;
    switch (model) {
    case 1: sak = 8; break;
    case 5: sak = 9; break;
    case 6:
        if (tag->sak == 8) {
            return mf1_classic_2k_sl1_check(tag->uid_len, tag->uid, tag->atqa, tag->sak);
        }
        sak = 0x10;
        break;
    case 7: sak = 0x18; break;
    default: return STATUS_PAR_ERR;
    }
    return (tag->sak & ~0x20u) == sak ? STATUS_HF_TAG_OK : STATUS_HF_TAG_NO;
}

uint16_t mf1_uid_set(uint16_t length, const uint8_t *data,
                         uint8_t *output, uint16_t *output_length) {
    if ((length != 15 && length != 22) || data[0] != 4 ||
        !memcmp(data + 1, data + 8, data[0])) return STATUS_PAR_ERR;
    if (length == 22 && data[15] != 1 && data[15] != 2) return STATUS_PAR_ERR;
    picc_14a_tag_t tag;
    uint16_t status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) return status;
    if (tag.uid_len != data[0] || memcmp(tag.uid, data + 1, tag.uid_len) ||
        !(tag.sak == 8 || tag.sak == 9 || tag.sak == 0x10 || tag.sak == 0x18)) return STATUS_HF_TAG_NO;
    status = length == 15 ? pcd_14a_reader_gen1a_unlock() :
        pcd_14a_reader_mf1_auth(&tag, data[15] == 1 ? 0x60 : 0x61,
                               0, (uint8_t *)data + 16);
    if (status != STATUS_HF_TAG_OK) return status;
    uint8_t block[16];
    status = pcd_14a_reader_mf1_read(0, block);
    if (status != STATUS_HF_TAG_OK) return status;
    if (memcmp(block, data + 1, 4)) return STATUS_CMD_ERR;
    memcpy(block, data + 8, 4);
    block[4] = block[0] ^ block[1] ^ block[2] ^ block[3];
    status = pcd_14a_reader_mf1_write(0, block);
    if (status != STATUS_HF_TAG_OK) return status;
    pcd_14a_reader_reset();
    pcd_14a_reader_antenna_on();
    bsp_delay_ms(8);
    status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) return status;
    if (tag.uid_len != data[0] || memcmp(tag.uid, data + 8, tag.uid_len))
        return STATUS_CMD_ERR;
    output[0] = tag.uid_len;
    memcpy(output + 1, tag.uid, tag.uid_len);
    *output_length = 1 + tag.uid_len;
    return STATUS_HF_TAG_OK;
}

/* Same guarded block layout as WRITE_USER_UNIT, restricted to confirmed
 * four-byte Gen1A/CUID targets. A final byte of 1 performs only the check. */
uint16_t mf1_block0_set(uint16_t length, const uint8_t *data,
                            uint8_t *output, uint16_t *output_length) {
    enum { REQUEST_BYTES = 59, BEFORE_BYTE = 27, AFTER_BYTE = 43 };
    if ((length != REQUEST_BYTES && length != REQUEST_BYTES + 1) ||
        (length == REQUEST_BYTES + 1 && data[REQUEST_BYTES] != 1)) {
        return STATUS_PAR_ERR;
    }
    const uint8_t *before = data + BEFORE_BYTE;
    const uint8_t *after = data + AFTER_BYTE;
    if (data[1] != 4 || data[9] != 0 || data[10] > 2 ||
        (data[0] != 1 && data[0] != 5 && data[0] != 6 && data[0] != 7) ||
        memcmp(data + 2, before, 4) ||
        (after[0] ^ after[1] ^ after[2] ^ after[3]) != after[4]) {
        return STATUS_PAR_ERR;
    }
    for (unsigned i = 6; i < 9; i++) {
        if (data[i]) {
            return STATUS_PAR_ERR;
        }
    }
    for (unsigned i = data[10] ? 6 : 0; i < 16; i++) {
        if (data[11 + i]) {
            return STATUS_PAR_ERR;
        }
    }

    picc_14a_tag_t tag;
    uint16_t status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.uid_len != 4 || memcmp(tag.uid, data + 2, 4)) {
        return STATUS_HF_TAG_NO;
    }
    status = classic_model_check(data[0], &tag);
    if (status != STATUS_HF_TAG_OK) return status;
    picc_14a_tag_t expected = tag;
    uint8_t expected_sak = tag.sak & ~0x20u;
    uint8_t probe[21] = {4};
    memcpy(probe + 1, tag.uid, 4);
    memcpy(probe + 11, tag.atqa, 2);
    probe[13] = tag.sak;
    probe[14] = data[10];
    memcpy(probe + 15, data + 11, 6);
    uint8_t evidence[3];
    uint16_t evidence_length;
    status = mf1_magic_probe(data[10] ? 21 : 15, probe, evidence, &evidence_length);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (evidence_length != 3) {
        return STATUS_CMD_ERR;
    }
    uint16_t flags = (uint16_t)evidence[0] << 8 | evidence[1];
    uint16_t required = data[10] ? MF1_MAGIC_GEN2 : MF1_MAGIC_GEN1A;
    if (!(flags & required) ||
        (flags & ~(MF1_MAGIC_GEN1A | MF1_MAGIC_GEN2))) {
        return STATUS_CMD_ERR;
    }

    pcd_14a_reader_reset();
    pcd_14a_reader_antenna_on();
    bsp_delay_ms(8);
    status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.uid_len != 4 || memcmp(tag.uid, data + 2, 4) ||
        tag.sak != expected.sak || memcmp(tag.atqa, expected.atqa, 2)) {
        return STATUS_HF_TAG_NO;
    }
    if (data[10]) {
        status = pcd_14a_reader_mf1_auth(&tag, data[10] == 1 ? 0x60 : 0x61,
                                        0, (uint8_t *)data + 11);
    } else {
        status = pcd_14a_reader_gen1a_unlock();
    }
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    status = pcd_14a_reader_mf1_read(0, output);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (memcmp(output, before, 16)) {
        return STATUS_CMD_ERR;
    }
    if (length == REQUEST_BYTES + 1) {
        *output_length = 16;
        return STATUS_HF_TAG_OK;
    }
    status = pcd_14a_reader_mf1_write(0, (uint8_t *)after);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    pcd_14a_reader_reset();
    pcd_14a_reader_antenna_on();
    bsp_delay_ms(8);
    status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.uid_len != 4 || memcmp(tag.uid, after, 4) ||
        (tag.sak & ~0x20u) != expected_sak) {
        return STATUS_CMD_ERR;
    }
    if (data[10]) {
        status = pcd_14a_reader_mf1_auth(&tag, data[10] == 1 ? 0x60 : 0x61,
                                        0, (uint8_t *)data + 11);
    } else {
        status = pcd_14a_reader_gen1a_unlock();
    }
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    status = pcd_14a_reader_mf1_read(0, output);
    if (status != STATUS_HF_TAG_OK || memcmp(output, after, 16)) {
        return STATUS_CMD_ERR;
    }
    *output_length = 16;
    return STATUS_HF_TAG_OK;
}

static bool classic_access_valid(const uint8_t *bytes) {
    uint8_t inverted0 = ~((bytes[0] >> 4) | (bytes[0] << 4));
    uint8_t inverted1 = ~((bytes[1] >> 4) | (bytes[1] << 4));
    return ((inverted0 ^ bytes[1]) & 0xf0) == 0 &&
           ((inverted0 ^ bytes[2]) & 0x0f) == 0 &&
           ((inverted1 ^ bytes[2]) & 0xf0) == 0;
}

uint16_t mf1_trailer_set(uint16_t length, const uint8_t *data,
                            uint8_t *output, uint16_t *output_length) {
    (void)output;
    // The optional final byte checks the same permissions without writing.
    if ((length != 37 && length != 38) || (length == 38 && data[37] != 1) ||
        (data[0] != 4 && data[0] != 7) ||
        (data[10] != 1 && data[10] != 2) ||
        !classic_access_valid(data + 33)) {
        return STATUS_PAR_ERR;
    }
    uint8_t model = data[8];
    uint8_t sector = data[9];
    uint8_t sectors;
    switch (model) {
    case 1:
        sectors = 16;
        break;
    case 5:
        sectors = 5;
        break;
    case 6:
        sectors = 32;
        break;
    case 7:
        sectors = 40;
        break;
    default:
        return STATUS_PAR_ERR;
    }
    if (sector >= sectors) {
        return STATUS_PAR_ERR;
    }
    uint8_t trailer = sector < 32 ? sector * 4 + 3 :
                      128 + (sector - 32) * 16 + 15;
    picc_14a_tag_t tag;
    uint16_t status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.uid_len != data[0] || memcmp(tag.uid, data + 1, tag.uid_len)) {
        return STATUS_HF_TAG_NO;
    }
    status = classic_model_check(model, &tag);
    if (status != STATUS_HF_TAG_OK) return status;
    status = pcd_14a_reader_mf1_auth(&tag, data[10] == 1 ? 0x60 : 0x61,
                                     trailer, (uint8_t *)data + 11);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    uint8_t before[16];
    status = pcd_14a_reader_mf1_read(trailer, before);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (!classic_access_valid(before + 6) || memcmp(before + 6, data + 17, 4)) {
        return STATUS_CMD_ERR;
    }
    uint8_t old_condition = ((before[7] >> 7) & 1) << 2 |
                            ((before[8] >> 3) & 1) << 1 | (before[8] >> 7);
    bool key_b = data[10] == 2;
    bool keys_writable = key_b ? old_condition == 4 || old_condition == 3 :
                                 old_condition == 0 || old_condition == 1;
    bool access_writable = key_b ? old_condition == 3 : old_condition == 1;
    if (!keys_writable ||
        (memcmp(before + 6, data + 33, 4) && !access_writable)) {
        return STATUS_CMD_ERR;
    }
    if (length == 38) {
        *output_length = 0;
        return STATUS_HF_TAG_OK;
    }
    uint8_t after[16];
    memcpy(after, data + 21, 6);
    memcpy(after + 6, data + 33, 4);
    memcpy(after + 10, data + 27, 6);
    status = pcd_14a_reader_mf1_write(trailer, after);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    pcd_14a_reader_reset();
    pcd_14a_reader_antenna_on();
    bsp_delay_ms(8);
    status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.uid_len != data[0] || memcmp(tag.uid, data + 1, tag.uid_len)) {
        return STATUS_HF_TAG_NO;
    }
    status = pcd_14a_reader_mf1_auth(&tag, 0x60, trailer, after);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    uint8_t observed[16];
    status = pcd_14a_reader_mf1_read(trailer, observed);
    if (status != STATUS_HF_TAG_OK || memcmp(observed + 6, after + 6, 4)) {
        return STATUS_CMD_ERR;
    }
    uint8_t condition = ((observed[7] >> 7) & 1) << 2 |
                        ((observed[8] >> 3) & 1) << 1 | (observed[8] >> 7);
    if (condition <= 2) {
        if (memcmp(observed + 10, after + 10, 6)) {
            return STATUS_CMD_ERR;
        }
    } else {
        pcd_14a_reader_reset();
        pcd_14a_reader_antenna_on();
        bsp_delay_ms(8);
        status = pcd_14a_reader_scan_auto(&tag);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
        if (tag.uid_len != data[0] || memcmp(tag.uid, data + 1, tag.uid_len)) {
            return STATUS_HF_TAG_NO;
        }
        status = pcd_14a_reader_mf1_auth(&tag, 0x61, trailer, after + 10);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
    }
    *output_length = 0;
    return STATUS_HF_TAG_OK;
}
