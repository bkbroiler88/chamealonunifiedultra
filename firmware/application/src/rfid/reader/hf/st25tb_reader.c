/*
 * ST25TB reader (INITIATE/SELECT/GET_UID/READ_BLOCK), ported from
 * SecLabz/ChameleonUnleashed (firmware/application/src/rfid/reader/hf/
 * st25tb_reader.c). Rides the exact same ISO14443-B physical layer as
 * nfcb_reader_scan()'s REQB/WUPB -> ATQB (CRC-B framing, ASK10% bit-banged
 * TX, BPSK-subcarrier software RX): see nfcb_reader.c's file header for how
 * that works, and nfcb_pcd_exchange() for the shared primitive both ride.
 *
 * Scope cut on the way in: no write, no tearoff, no anti-tear repair
 * database, and no anticollision retry-with-reset-inventory -- single tag
 * in the field only.
 */
#include "st25tb_reader.h"
#include "nfcb_reader.h"
#include "app_status.h"
#include "bsp_delay.h"
#include <stdbool.h>
#include <string.h>
#define NRF_LOG_MODULE_NAME st25tb
#include "nrf_log.h"
NRF_LOG_MODULE_REGISTER();

enum {
    ST25TB_INITIATE = 0x06,
    ST25TB_SELECT = 0x0e,
    ST25TB_GET_UID = 0x0b,
    ST25TB_RESET_INVENTORY = 0x0c,
    ST25TB_READ_BLOCK = 0x08,
    ST25TB_WRITE_BLOCK = 0x09,
};

enum {
    ST25TB_UID_BYTES = 8,
    ST25TB_UID_FAMILY = 0xd0,
    ST25TB_UID_MANUFACTURER = 2,
    ST25TB_BLOCK_BYTES = 4,
    ST25TB_SYSTEM_BLOCK = 255,
    ST25TB_CHIP_ID_REPLY_BYTES = 3,
    ST25TB_BLOCK_REPLY_BYTES = 6,
    ST25TB_UID_REPLY_BYTES = 10,
};

/* Product code (UID byte uid[2]) to data block count, per gentilkiwi's
 * nfc-st25tb.c (libnfc examples, CC BY 4.0): an exact match first, then
 * (for the legacy SR* chips) the top six bits of the same byte. Checking
 * the exact table first matters -- 0x1b (ST25TB512-AC) also collides with
 * the legacy SRI512 code once shifted. SR176 (2-byte blocks, 15 blocks,
 * system block 15) is a different layout and is left unrecognized. */
struct st25tb_product {
    uint8_t code;
    uint8_t data_blocks;
};

static const struct st25tb_product ST25TB_EXACT[] = {
    { 0x1b, 16 },  /* ST25TB512-AC */
    { 0x33, 16 },  /* ST25TB512-AT */
    { 0x3f, 64 },  /* ST25TB02K */
    { 0x1f, 128 }, /* ST25TB04K */
};

static const struct st25tb_product ST25TB_LEGACY_SHIFTED[] = {
    { 0, 128 },  /* SRI4K(s) */
    { 3, 128 },  /* SRIX4K */
    { 4, 16 },   /* SRIX512 */
    { 6, 16 },   /* SRI512 */
    { 7, 128 },  /* SRI4K */
    { 12, 16 },  /* SRT512 */
    { 15, 64 },  /* SRI2K */
};

/* 0 if uid[2] doesn't match a known product (no block layout to assume). */
static uint8_t st25tb_data_blocks(uint8_t product_code) {
    for (unsigned i = 0; i < sizeof(ST25TB_EXACT) / sizeof(ST25TB_EXACT[0]); i++)
        if (ST25TB_EXACT[i].code == product_code)
            return ST25TB_EXACT[i].data_blocks;
    uint8_t shifted = product_code >> 2;
    for (unsigned i = 0; i < sizeof(ST25TB_LEGACY_SHIFTED) / sizeof(ST25TB_LEGACY_SHIFTED[0]); i++)
        if (ST25TB_LEGACY_SHIFTED[i].code == shifted)
            return ST25TB_LEGACY_SHIFTED[i].data_blocks;
    return 0;
}

/* Software bit-banged TX only (no hardware-DMA-accelerated path, same cut
 * as nfcb_reader.c), so these match ChameleonUnleashed's non-hardware-TX
 * capture windows in st25tb_capture_samples(). */
#define ST25TB_SHORT_IQ_SAMPLES 2048u
#define ST25TB_UID_IQ_SAMPLES 3072u

static uint16_t failure_status(void) {
    return nfcb_spi_ok() ? STATUS_HF_TAG_NO : STATUS_HF_ERR_STAT;
}

uint16_t st25tb_reader_scan(uint8_t *out, uint16_t *out_len) {
    if (!nfcb_open()) {
        nfcb_close();
        return STATUS_HF_ERR_STAT;
    }
    uint8_t frame[2], reply[ST25TB_UID_REPLY_BYTES];
    frame[0] = ST25TB_INITIATE;
    frame[1] = 0;
    /* Deeper ASK first, as the original does for reads; on a miss reset the
     * tag to Inventory and retry shallow. */
    nfcb_depth(true);
    bool found = nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
    if (!found && nfcb_spi_ok()) {
        uint8_t reset = ST25TB_RESET_INVENTORY;
        nfcb_pcd_exchange(&reset, 1, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
        nfcb_depth(false);
        found = nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
    }
    if (!found) {
        NFCB_LOG("st25tb: initiate failed");
        uint16_t status = failure_status();
        nfcb_close();
        return status;
    }
    uint8_t chip_id = reply[0];
    frame[0] = ST25TB_SELECT;
    frame[1] = chip_id;
    if (!nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply) ||
            reply[0] != chip_id) {
        NFCB_LOG("st25tb: select failed chip=0x%02x", chip_id);
        uint16_t status = failure_status();
        nfcb_close();
        return status;
    }
    frame[0] = ST25TB_GET_UID;
    if (!nfcb_pcd_exchange(frame, 1, ST25TB_UID_IQ_SAMPLES, ST25TB_UID_REPLY_BYTES, reply)) {
        NFCB_LOG("st25tb: get_uid failed");
        uint16_t status = failure_status();
        nfcb_close();
        return status;
    }
    uint8_t uid[ST25TB_UID_BYTES];
    for (unsigned i = 0; i < ST25TB_UID_BYTES; i++)
        uid[i] = reply[ST25TB_UID_BYTES - 1 - i];
    uint8_t data_blocks = 0;
    if (uid[0] == ST25TB_UID_FAMILY && uid[1] == ST25TB_UID_MANUFACTURER)
        data_blocks = st25tb_data_blocks(uid[2]);
    bool known = data_blocks != 0;
    memcpy(out, uid, ST25TB_UID_BYTES);
    NFCB_LOG("st25tb: uid ok chip=0x%02x known=%d blocks=%d", chip_id, known, data_blocks);
    out[ST25TB_UID_BYTES] = chip_id;
    out[ST25TB_UID_BYTES + 1] = known;
    out[ST25TB_UID_BYTES + 2] = known ? data_blocks + 1 : 0;
    unsigned n = 0;
    uint8_t block_reply[ST25TB_BLOCK_REPLY_BYTES];
    for (unsigned block = 0; known && block <= data_blocks && nfcb_spi_ok(); block++) {
        frame[0] = ST25TB_READ_BLOCK;
        frame[1] = block == data_blocks ? ST25TB_SYSTEM_BLOCK : (uint8_t)block;
        if (!nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_BLOCK_REPLY_BYTES,
                block_reply))
            break;
        memcpy(out + ST25TB_UID_BYTES + 3 + n * ST25TB_BLOCK_BYTES, block_reply, ST25TB_BLOCK_BYTES);
        n++;
    }
    nfcb_close();
    *out_len = ST25TB_UID_BYTES + 3 + n * ST25TB_BLOCK_BYTES;
    return STATUS_HF_TAG_OK;
}

#if CONFIG_ENABLE_ST25TB_BLOCK
/* SRIX4K / ST25TB block map (ST SRIX4K datasheet + gentilkiwi nfc-st25tb.c):
 * low blocks are count-down counters / OTP bits and the system block (255) is
 * one-time-programmable config -- all deferred to the tear-off port. This write
 * is scope-limited to the general EEPROM region (block >= 7, < data_blocks),
 * which is ordinary read/write and safe to exercise. */
#define ST25TB_EEPROM_FIRST_BLOCK 7u
/* Field held on this long after the write frame so the cell commits; comfortably
 * over the SRIX4K programming time Tw (~5 ms, ST SRIX4K datasheet). */
#define ST25TB_WRITE_TW_MS 6u

/* INITIATE -> SELECT -> GET_UID, assuming nfcb_open() already succeeded. A
 * deliberate duplicate of st25tb_reader_scan()'s activation so the proven
 * read path is left byte-for-byte untouched. Fills uid[8] (family-first) and
 * chip_id; returns STATUS_HF_TAG_OK or a failure status. */
static uint16_t st25tb_select(uint8_t uid[ST25TB_UID_BYTES], uint8_t *chip_id) {
    uint8_t frame[2], reply[ST25TB_UID_REPLY_BYTES];
    frame[0] = ST25TB_INITIATE;
    frame[1] = 0;
    nfcb_depth(true);
    bool found = nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
    if (!found && nfcb_spi_ok()) {
        uint8_t reset = ST25TB_RESET_INVENTORY;
        nfcb_pcd_exchange(&reset, 1, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
        nfcb_depth(false);
        found = nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply);
    }
    if (!found) return failure_status();
    uint8_t chip = reply[0];
    frame[0] = ST25TB_SELECT;
    frame[1] = chip;
    if (!nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_CHIP_ID_REPLY_BYTES, reply) ||
            reply[0] != chip)
        return failure_status();
    frame[0] = ST25TB_GET_UID;
    if (!nfcb_pcd_exchange(frame, 1, ST25TB_UID_IQ_SAMPLES, ST25TB_UID_REPLY_BYTES, reply))
        return failure_status();
    for (unsigned i = 0; i < ST25TB_UID_BYTES; i++)
        uid[i] = reply[ST25TB_UID_BYTES - 1 - i];
    *chip_id = chip;
    return STATUS_HF_TAG_OK;
}

/* One READ_BLOCK (0x08) exchange; the 4 data bytes land in out4 (reply is
 * 4 data + 2 CRC, CRC checked by the nfcb layer). */
static uint16_t st25tb_read_block_once(uint8_t block, uint8_t out4[ST25TB_BLOCK_BYTES]) {
    uint8_t frame[2] = {ST25TB_READ_BLOCK, block};
    uint8_t reply[ST25TB_BLOCK_REPLY_BYTES];
    if (!nfcb_pcd_exchange(frame, 2, ST25TB_SHORT_IQ_SAMPLES, ST25TB_BLOCK_REPLY_BYTES, reply))
        return failure_status();
    memcpy(out4, reply, ST25TB_BLOCK_BYTES);
    return STATUS_HF_TAG_OK;
}

uint16_t st25tb_reader_write_block(const uint8_t *data, uint8_t *out, uint16_t *out_len) {
    const uint8_t *req_uid = data;
    uint8_t block = data[ST25TB_UID_BYTES];
    const uint8_t *expected = data + ST25TB_UID_BYTES + 1;
    const uint8_t *value = data + ST25TB_UID_BYTES + 1 + ST25TB_BLOCK_BYTES;

    if (!nfcb_open()) {
        nfcb_close();
        return STATUS_HF_ERR_STAT;
    }
    uint8_t uid[ST25TB_UID_BYTES], chip;
    uint16_t status = st25tb_select(uid, &chip);
    if (status != STATUS_HF_TAG_OK) {
        nfcb_close();
        return status;
    }
    if (memcmp(uid, req_uid, ST25TB_UID_BYTES)) {
        nfcb_close();
        return STATUS_HF_TAG_NO;
    }
    uint8_t data_blocks = (uid[0] == ST25TB_UID_FAMILY && uid[1] == ST25TB_UID_MANUFACTURER)
        ? st25tb_data_blocks(uid[2]) : 0;
    if (!data_blocks) {
        nfcb_close();
        return STATUS_NOT_IMPLEMENTED;
    }
    /* Safe-write scope: general EEPROM blocks only. */
    if (block < ST25TB_EEPROM_FIRST_BLOCK || block >= data_blocks) {
        nfcb_close();
        return STATUS_NOT_IMPLEMENTED;
    }
    uint8_t current[ST25TB_BLOCK_BYTES];
    status = st25tb_read_block_once(block, current);
    if (status != STATUS_HF_TAG_OK) {
        nfcb_close();
        return status;
    }
    if (memcmp(current, expected, ST25TB_BLOCK_BYTES)) {   /* stale caller view -> refuse */
        nfcb_close();
        return STATUS_HF_ERR_STAT;
    }
    if (!memcmp(current, value, ST25TB_BLOCK_BYTES)) {      /* already the target: no-op */
        memcpy(out, current, ST25TB_BLOCK_BYTES);
        *out_len = ST25TB_BLOCK_BYTES;
        nfcb_close();
        return STATUS_HF_TAG_OK;
    }
    /* ST25TB WRITE_BLOCK: opcode(0x09), block, 4 data bytes. The tag does not
     * answer a write; nfcb_pcd_exchange still performs the ASK TX (its decode
     * then reports no reply, which is expected and ignored). The field stays on
     * (until nfcb_close) through the programming delay below. */
    uint8_t wframe[2 + ST25TB_BLOCK_BYTES] =
        {ST25TB_WRITE_BLOCK, block, value[0], value[1], value[2], value[3]};
    uint8_t scratch[ST25TB_BLOCK_REPLY_BYTES];
    (void)nfcb_pcd_exchange(wframe, sizeof(wframe), ST25TB_SHORT_IQ_SAMPLES,
                            ST25TB_BLOCK_REPLY_BYTES, scratch);
    bsp_delay_ms(ST25TB_WRITE_TW_MS);
    uint8_t back[ST25TB_BLOCK_BYTES];
    status = st25tb_read_block_once(block, back);
    nfcb_close();
    if (status != STATUS_HF_TAG_OK) return status;
    memcpy(out, back, ST25TB_BLOCK_BYTES);
    *out_len = ST25TB_BLOCK_BYTES;
    return memcmp(back, value, ST25TB_BLOCK_BYTES) ? STATUS_HF_ERR_STAT : STATUS_HF_TAG_OK;
}
#endif /* CONFIG_ENABLE_ST25TB_BLOCK */
