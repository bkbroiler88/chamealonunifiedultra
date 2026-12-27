/* SPDX-License-Identifier: GPL-3.0-only */
/* ISO15693 / NFC-V reader command layer, ported from SecLabz/ChameleonUnleashed
 * nfcv_reader.c. exchange()/geometry()/read_security() and the command handler
 * are verbatim; RAW/WRITE/SLIX are deferred (they need extra helpers / a real
 * writable NFC-V tag). Rides a single primitive, hf_radio_exchange (nfcv_glue.c),
 * over nieldk's RC522-SDR path. The HF_READER_* dump-snapshot pieces below are
 * copied from cuu's hf_reader.h (a self-contained static inline), so DUMP needs
 * neither cuu's hf_reader.c nor its full header. */
#include "hf_radio.h"
#include "iso15693/frame.h"
#include "app_status.h"
#include "data_cmd.h"
#include "bsp_wdt.h"
#include <string.h>

/* Dump v1 layout (from cuu hf_reader.h): fixed 24-byte header then
 * [known, lock, data(4)] per block. lock: 0 unknown, 1 unlocked, 2 locked.
 * Header byte 2: 0 complete / 1 partial / 2 deadline; byte 3: terminating status. */
#define HF_READER_HEADER_BYTES 24u
#define HF_READER_UNIT_BYTES   6u
#define HF_READER_UID_BYTES    8u
#define HF_READER_BLOCK_BYTES  4u
#define NFCV_RAW_COUNT_MASK    0x7fu   /* bit 7 = keep field (cuu cross-call hint; n/a here) */
enum {
    HF_READER_DUMP_RESULT_OFFSET = 2,
    HF_READER_DUMP_UID_OFFSET = 4,
    HF_READER_DUMP_BLOCK_COUNT_OFFSET = 12,
    HF_READER_DUMP_BLOCK_SIZE_OFFSET = 14,
    HF_READER_DUMP_PARTIAL = 1,
};

static inline void hf_reader_snapshot(uint8_t *out, uint8_t family,
        const uint8_t uid[HF_READER_UID_BYTES], unsigned blocks, uint16_t *size) {
    *size = HF_READER_HEADER_BYTES + blocks * HF_READER_UNIT_BYTES;
    for (unsigned i = 0; i < *size; i++) out[i] = 0;
    out[0] = 1;
    out[1] = family;
    out[HF_READER_DUMP_RESULT_OFFSET] = HF_READER_DUMP_PARTIAL;
    for (unsigned i = 0; i < HF_READER_UID_BYTES; i++) out[HF_READER_DUMP_UID_OFFSET + i] = uid[i];
    out[HF_READER_DUMP_BLOCK_COUNT_OFFSET] = blocks >> 8;
    out[HF_READER_DUMP_BLOCK_COUNT_OFFSET + 1] = blocks;
    out[HF_READER_DUMP_BLOCK_SIZE_OFFSET] = HF_READER_BLOCK_BYTES;
}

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

/* Option-flag READ returns the block security byte on SLIX and SLIX-L. */
static uint16_t read_security(const uint8_t uid[8], uint8_t block, uint8_t reply[24], size_t *size) {
    uint8_t frame[11] = {0x62, 0x20};
    iso15693_uid_to_wire(frame + 2, uid);
    frame[10] = block;
    uint16_t status = hf_radio_exchange(frame, sizeof(frame), 0, reply, 24, size);
    if (status != STATUS_HF_TAG_OK) {
        return status;
    }
    if (*size != 8 || reply[0] || (reply[1] & ~1u)) {
        return STATUS_HF_ERR_STAT;
    }
    return STATUS_HF_TAG_OK;
}

/* A bounded sequence of raw ISO15693 frames over one RF field (verbatim from
 * cuu). Request: count (bit 7 = keep field, ignored here -- the handler owns
 * the field for the whole command), then [frame length, frame without CRC]*.
 * Reply: count executed, then [status BE16, reply length, reply incl CRC]*.
 * Stops at the first non-OK exchange. */
uint16_t nfcv_raw(uint16_t length, const uint8_t *data, uint8_t *output, uint16_t *size, bool *complete) {
    *complete = false;
    if (length < 3) {
        return STATUS_PAR_ERR;
    }
    unsigned count = data[0] & NFCV_RAW_COUNT_MASK;
    if (!count || count > 12) {
        return STATUS_PAR_ERR;
    }
    unsigned offset = 1;
    for (unsigned index = 0; index < count; index++) {
        if (offset >= length || !data[offset] || data[offset] > 22 || offset + 1u + data[offset] > length) {
            return STATUS_PAR_ERR;
        }
        offset += 1u + data[offset];
    }
    if (offset != length) {
        return STATUS_PAR_ERR;
    }
    offset = 1;
    *size = 1;
    output[0] = 0;
    for (unsigned index = 0; index < count; index++) {
        uint8_t reply[24];
        size_t received;
        uint8_t frame_length = data[offset++];
        uint16_t status = hf_radio_exchange(data + offset, frame_length, 0, reply, sizeof(reply), &received);
        output[(*size)++] = status >> 8;
        output[(*size)++] = status;
        output[(*size)++] = received;
        memcpy(output + *size, reply, received);
        *size += received;
        output[0]++;
        if (status != STATUS_HF_TAG_OK) {
            break;
        }
        offset += frame_length;
    }
    *complete = output[0] == count && offset == length;
    return STATUS_HF_TAG_OK;
}

uint16_t nfcv_reader_command(uint16_t command, const uint8_t *data,
        uint8_t *output, uint16_t *size) {
    uint8_t reply[24];
    size_t received;
    if (command != DATA_CMD_HF15_DUMP) {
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
    unsigned blocks = data[9], width = data[10];
    hf_reader_snapshot(output, 3, data, blocks, size);
    uint16_t status = exchange(0x2b, data, 0, 1, reply, &received);
    if (status) { *size = 0; return status; }
    if (received >= 4 && (reply[0] & 1u)) {
        /* An unsupported optional command permits an explicitly supplied geometry. */
        if (reply[1] != 1) { *size = 0; return STATUS_HF_ERR_STAT; }
    } else {
        unsigned actual_blocks = 0, actual_width = 0;
        if (!geometry(reply, received, data, output, &actual_blocks, &actual_width) ||
                (actual_blocks && (actual_blocks != blocks || actual_width != width)))
            { *size = 0; return STATUS_HF_ERR_STAT; }
    }
    /* Small tags fit the budget without probing an optional command. */
    bool multiple = blocks > 8;
    for (unsigned block = 0; block < blocks;) {
        if (hf_radio_expired()) {
            output[2] = 2;
            break;
        }
        unsigned count = multiple ? blocks - block : 1;
        if (count > (sizeof(reply) - 3) / width) count = (sizeof(reply) - 3) / width;
        status = exchange(count > 1 ? 0x23 : 0x20, data, block, count, reply, &received);
        if (!status && count > 1 && received == 4 && (reply[0] & 1) && reply[1] == 1) {
            multiple = false;
            continue;
        }
        if (status || received != count * width + 3 || reply[0]) {
            output[3] = status ? status : STATUS_HF_ERR_STAT;
            /* cuu marked a SoftDevice RF-timeslot-contention STATUS_BUSY as a
             * deadline result; nieldk's hf_radio_exchange never surfaces BUSY,
             * so that case cannot arise here and the mapping line is dropped. */
            if (!status && received >= 4 && (reply[0] & 1)) output[19] = reply[1];
            break;
        }
        for (unsigned i = 0; i < count; i++) {
            uint8_t *unit = output + HF_READER_HEADER_BYTES + (block + i) * 6;
            unit[0] = 1;
            memcpy(unit + 2, reply + 1 + i * width, width);
        }
        block += count;
        if (block == blocks) output[2] = 0;
        bsp_wdt_feed();
    }
    for (unsigned first = 0; first < blocks && !hf_radio_expired(); first += 16) {
        unsigned count = blocks - first < 16 ? blocks - first : 16;
        status = exchange(0x2c, data, first, count, reply, &received);
        if (!status && received == 4 && (reply[0] & 1u) && reply[1] == 1) {
            for (unsigned block = first; block < blocks && !hf_radio_expired(); block++) {
                status = read_security(data, block, reply, &received);
                if (status != STATUS_HF_TAG_OK) {
                    break;
                }
                output[HF_READER_HEADER_BYTES + block * 6 + 1] = 1 + reply[1];
                bsp_wdt_feed();
            }
            break;
        }
        if (status || received != count + 3 || reply[0]) break;
        for (unsigned i = 0; i < count; i++) {
            if (reply[i + 1] & ~1u) continue;
            output[HF_READER_HEADER_BYTES + (first + i) * 6 + 1] = 1 + (reply[i + 1] & 1u);
        }
        bsp_wdt_feed();
    }
    return STATUS_HF_TAG_OK;
}
