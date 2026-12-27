/* SPDX-License-Identifier: GPL-3.0-only */
/* ISO15693 / NFC-V reader command layer, ported from SecLabz/ChameleonUnleashed
 * nfcv_reader.c. exchange() and geometry() are verbatim; nfcv_reader_command()
 * keeps the read-family branch verbatim and defers DUMP/RAW/WRITE/SLIX (which
 * pull hf_reader_snapshot / extra state) to a later increment. Rides a single
 * primitive, hf_radio_exchange (nfcv_glue.c), over nieldk's RC522-SDR path. */
#include "hf_radio.h"
#include "iso15693/frame.h"
#include "app_status.h"
#include "data_cmd.h"
#include <string.h>

static uint16_t exchange(uint8_t command, const uint8_t uid[8], unsigned first,
        unsigned count, uint8_t reply[24], size_t *size) {
    uint8_t frame[12] = {0x22, command};
    size_t length = 10;
    if (command == 1) {
        frame[0] = 0x26;
        frame[2] = 0;
        length = 3;
    } else {
        iso15693_uid_to_wire(frame + 2, uid);
        if (command == 0x20 || command == 0x23 || command == 0x2c) frame[length++] = first;
        if (command == 0x23 || command == 0x2c) frame[length++] = count - 1;
    }
    return hf_radio_exchange(frame, length, 0, reply, 24, size);
}

static bool geometry(const uint8_t *reply, size_t size, const uint8_t uid[8],
        uint8_t *snapshot, unsigned *blocks, unsigned *block_size) {
    if (size < 12 || reply[0] || (reply[1] & 0xf0) ||
            !iso15693_wire_uid_matches(reply + 2, uid)) return false;
    unsigned at = 10;
    for (unsigned field = 0; field < 4; field++) {
        if (!(reply[1] & (1u << field))) continue;
        unsigned length = field == 2 ? 2 : 1;
        if (at + length > size - 2) return false;
        if (field == 2) {
            *blocks = reply[at] + 1u;
            *block_size = (reply[at + 1] & 31u) + 1u;
        } else if (snapshot) {
            unsigned target = field == 3 ? 18 : 16 + field;
            snapshot[target] = reply[at];
            snapshot[15] |= 1u << (field == 3 ? 2 : field);
        }
        at += length;
    }
    return at == size - 2;
}

uint16_t nfcv_reader_command(uint16_t command, const uint8_t *data,
        uint8_t *output, uint16_t *size) {
    uint8_t reply[24];
    size_t received;
    /* DUMP/RAW/WRITE/SLIX deferred (need hf_reader_snapshot / extra state). */
    if (command == DATA_CMD_HF15_DUMP) return STATUS_INVALID_CMD;

    uint8_t rf_command = command == DATA_CMD_HF15_INVENTORY ? 1 :
        command == DATA_CMD_HF15_GET_SYSTEM_INFO ? 0x2b :
        command == DATA_CMD_HF15_SECURITY ? 0x2c : 0x20;
    uint16_t status = exchange(rf_command, data,
        rf_command == 0x20 || rf_command == 0x2c ? data[8] : 0,
        rf_command == 0x2c ? data[9] : 1, reply, &received);
    if (status) return status;
    if (received < 3) return STATUS_HF_ERR_STAT;
    if (reply[0]) {
        memcpy(output, reply, received);
        *size = received;
        return STATUS_HF_ERR_STAT;
    }
    if (rf_command == 1 && received != 12) return STATUS_HF_ERR_STAT;
    if (rf_command == 0x20 && received < 4) return STATUS_HF_ERR_STAT;
    if (rf_command == 0x2c && received != (size_t)data[9] + 3) return STATUS_HF_ERR_STAT;
    if (rf_command == 0x2b) {
        unsigned blocks = 0, width = 0;
        if (!geometry(reply, received, data, NULL, &blocks, &width)) return STATUS_HF_ERR_STAT;
    }
    memcpy(output, reply, received);
    *size = received;
    return STATUS_HF_TAG_OK;
}
