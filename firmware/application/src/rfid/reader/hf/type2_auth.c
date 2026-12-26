/* SPDX-License-Identifier: GPL-3.0-only */
/* type2_model_check / type2_password_auth / type2_auth_read carved VERBATIM from
 * SecLabz/ChameleonUnleashed nfca_commands.c (NOT cuu's cmd_processor_nfca mux);
 * only type2_auth_read is renamed public (mf0_type2_auth_read). NTAG/Ultralight
 * authenticated read: model fingerprint + password(0x1B)/UL-C(3DES) auth + READ.
 * See type2_auth.h. */
#include "type2_auth.h"
#include "rc522.h"
#include "app_status.h"
#include <string.h>

static uint16_t type2_model_check(uint8_t model, const uint8_t *uid) {
    if (model == 19) {
        uint8_t request[4] = {0x1a, 0};
        uint8_t response[11];
        uint16_t length = 0;
        uint16_t status = pcd_14a_reader_raw_cmd(false, true, true, false, true, true,
            25, 16, request, response, &length, sizeof(response) * 8);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
        if (length != 9 || response[0] != 0xaf) {
            return STATUS_HF_ERR_STAT;
        }
        // End the identification challenge before READ or a full authentication.
        pcd_14a_reader_fast_halt_tag();
        picc_14a_tag_t tag;
        status = pcd_14a_reader_scan_auto(&tag);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
        if (tag.sak != 0 || tag.uid_len != 7 || memcmp(tag.uid, uid, 7)) {
            return STATUS_HF_TAG_NO;
        }
        return STATUS_HF_TAG_OK;
    }
    static const uint8_t expected[][3] = {
        {11, 3, 0x0b}, {12, 3, 0x0e}, {20, 4, 0x0b},
        {21, 4, 0x0e}, {8, 4, 0x0f}, {2, 4, 0x11}, {9, 4, 0x13}
    };
    const uint8_t *profile = NULL;
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        if (expected[i][0] == model) {
            profile = expected[i];
        }
    }
    if (!profile) {
        return STATUS_NOT_IMPLEMENTED;
    }
    uint8_t request[3] = {0x60};
    uint8_t version[10];
    uint16_t length = 0;
    uint16_t status = pcd_14a_reader_raw_cmd(false, true, true, false, true, true,
        25, 8, request, version, &length, sizeof(version) * 8);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    uint8_t product = model == 11 || model == 12 || model == 20 || model == 21 ? 1 : 2;
    return length == 8 && version[0] == 0 && version[1] == 4 &&
           version[2] == profile[1] &&
           (version[3] == product || (profile[1] == 3 && version[3] == 2)) &&
           version[4] == 1 && version[5] == 0 && version[6] == profile[2] &&
           version[7] == 3 ? STATUS_HF_TAG_OK : STATUS_HF_TAG_NO;
}

static uint16_t type2_password_auth(const uint8_t *key) {
    uint8_t request[7] = {0x1b};
    uint8_t response[4];
    uint16_t length = 0;
    memcpy(request + 1, key, 4);
    uint16_t status = pcd_14a_reader_raw_cmd(false, true, true, false, true, true,
        25, 5 * 8, request, response, &length, sizeof(response) * 8);
    return status == STATUS_HF_TAG_OK && length != 2 ? STATUS_MF_ERR_AUTH : status;
}

uint16_t mf0_type2_auth_read(uint16_t length, const uint8_t *data,
                                uint8_t *output, uint16_t *output_length) {
    if (length != 27 || data[1] != 7 ||
        (data[10] != 0 && data[10] != (data[0] == 19 ? 4 : 3))) {
        return STATUS_PAR_ERR;
    }
    uint8_t pages;
    switch (data[0]) {
    case 2:
        pages = 135;
        break;
    case 8:
        pages = 45;
        break;
    case 9:
        pages = 231;
        break;
    case 11:
    case 20:
        pages = 20;
        break;
    case 12:
    case 21:
        pages = 41;
        break;
    case 19:
        pages = 44;
        break;
    default:
        return STATUS_PAR_ERR;
    }
    if (data[9] >= pages) {
        return STATUS_PAR_ERR;
    }
    size_t credential_size = 0;
    if (data[10] == 4) {
        credential_size = 16;
    } else if (data[10] == 3) {
        credential_size = 4;
    }
    for (size_t i = credential_size; i < 16; i++) {
        if (data[11 + i]) {
            return STATUS_PAR_ERR;
        }
    }
    picc_14a_tag_t tag;
    uint16_t status = pcd_14a_reader_scan_auto(&tag);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (tag.sak != 0 || tag.uid_len != 7 || memcmp(tag.uid, data + 2, 7)) {
        return STATUS_HF_TAG_NO;
    }
    status = type2_model_check(data[0], data + 2);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (data[10] == 4) {
        status = pcd_14a_reader_mf0_ulc_auth((uint8_t *)data + 11);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
    }
    if (data[10] == 3) {
        status = type2_password_auth(data + 11);
        if (status != STATUS_HF_TAG_OK) {
            return status;
        }
    }
    status = pcd_14a_reader_mf1_read(data[9], output);
    if (status == STATUS_HF_TAG_OK) {
        *output_length = 16;
    }
    return status;
}
