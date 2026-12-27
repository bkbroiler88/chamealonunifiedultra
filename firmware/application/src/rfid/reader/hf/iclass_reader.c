/* SPDX-License-Identifier: GPL-3.0-only
 *
 * iCLASS / Picopass reader — CSN read (Increment 1), behind CONFIG_ENABLE_ICLASS.
 *
 * Rides the shared RC522-SDR NFC-V transport (CONFIG_ENABLE_HF15):
 *   - reader->card is ISO15693 1-of-4 PPM (nfcv_reader_encode) — the SAME coder
 *     Proxmark3 uses for iCLASS (armsrc/iclass.c -> CodeIso15693AsReader); the
 *     opcode bytes go on the wire as-is.
 *   - card->reader (legacy iCLASS) is single-subcarrier fc/32 Manchester
 *     (SOF 0x1D / EOF 0xB8), decoded by the shared codec with the iCLASS CRC
 *     (init 0x4807) instead of the ISO15693 CRC.
 *
 * Frames/opcodes/replies are from Proxmark3 armsrc/iclass.c, verbatim:
 *   ACTALL   = { 0x0A }                         reply: SOF only
 *   IDENTIFY = { 0x0C, 0x00, 0x73, 0x33 }       reply: 8-byte anticoll CSN + CRC
 *   SELECT   = { 0x81, CSN[8] }  (no CRC on TX) reply: 8-byte CSN + CRC
 *   READ blk = { 0x0C, blk, crc_lo, crc_hi }    reply: 8 data + CRC
 * (0x81 = 0x80 | ICLASS_CMD_SELECT; READ blk0 == IDENTIFY, CRC 73 33.)
 *
 * The de-risk spike established the demod + CRC reuse; the first on-clone HW step
 * must confirm a real/emulated card honours the single-subcarrier reply and the
 * no-CRC SELECT framing. See docs/unified/PICOPASS_FSK_DERISK.md.
 */
#include "iclass_reader.h"
#include "nfcb_reader.h"
#include "nfcv_reader_codec.h"
#include "iso15693/iclass_crc.h"
#include "app_status.h"
#include <stdbool.h>
#include <string.h>

#define ICLASS_CMD_ACTALL           0x0au
#define ICLASS_CMD_READ_OR_IDENTIFY 0x0cu
#define ICLASS_CMD_SELECT           0x81u /* 0x80 | 0x01 */
#define ICLASS_REPLY_CSN_LEN        10u   /* 8 data/CSN + 2 CRC */

/* iCLASS reply CRC validator, in the shape nfcv_reader_decode_iq_crc expects. */
static bool iclass_crc_ok(const uint8_t *d, uint16_t n) {
    return iclass_crc16_check(d, n);
}

/* One reader->card exchange over the already-open field. `frame` is transmitted
 * verbatim (the caller supplies any CRC). When expect_reply is true, a single-
 * subcarrier reply is decoded and validated with the iCLASS CRC; *recv holds the
 * reply length (payload + CRC). When false (ACTALL), the TX is emitted and OK is
 * returned without requiring a decodable frame (the card answers SOF only). */
static uint16_t iclass_exchange(const uint8_t *frame, size_t len, bool expect_reply,
        uint8_t *reply, size_t cap, size_t *recv) {
    *recv = 0;
    if (!len || len + 2u > NFCV_READER_MAX_FRAME) return STATUS_PAR_ERR;
    uint8_t levels[NFCV_READER_MAX_TICKS];
    size_t ticks = nfcv_reader_encode(frame, len, levels, sizeof(levels));
    if (!ticks) return STATUS_HF_ERR_STAT;
    if (!nfcv_pcd_capture(levels, ticks, NFCV_READER_IQ_SAMPLES)) return STATUS_HF_ERR_STAT;
    if (!expect_reply) return STATUS_HF_TAG_OK;

    unsigned offset = 0;
    bool crc_error = false;
    size_t got = nfcv_reader_decode_iq_crc(nfcv_iq_samples(), NFCV_READER_IQ_SAMPLES,
            reply, cap, &offset, &crc_error, iclass_crc_ok);
    if (crc_error) return STATUS_HF_ERR_STAT;
    if (!got) return STATUS_HF_TAG_NO;
    *recv = got;
    return STATUS_HF_TAG_OK;
}

uint16_t iclass_reader_read_csn(uint8_t *output, uint16_t *size) {
    *size = 0;
    uint8_t reply[16];
    size_t recv;
    uint16_t status;
    uint8_t flags = 0;

    /* 1. ACTALL — wake the field; reply is SOF-only, so don't require a frame. */
    const uint8_t actall[] = { ICLASS_CMD_ACTALL };
    status = iclass_exchange(actall, sizeof(actall), false, reply, sizeof(reply), &recv);
    if (status != STATUS_HF_TAG_OK) return status;

    /* 2. IDENTIFY (anticollision) — the CSN read itself. Reply = CSN[8] + CRC. */
    const uint8_t identify[] = { ICLASS_CMD_READ_OR_IDENTIFY, 0x00, 0x73, 0x33 };
    status = iclass_exchange(identify, sizeof(identify), true, reply, sizeof(reply), &recv);
    if (status != STATUS_HF_TAG_OK) return status;
    if (recv != ICLASS_REPLY_CSN_LEN) return STATUS_HF_ERR_STAT;
    uint8_t csn[8];
    memcpy(csn, reply, 8);

    /* 3. SELECT by the anticollision CSN (best-effort; foundation for block reads). */
    uint8_t select[9] = { ICLASS_CMD_SELECT };
    memcpy(&select[1], csn, 8);
    if (iclass_exchange(select, sizeof(select), true, reply, sizeof(reply), &recv)
            == STATUS_HF_TAG_OK && recv == ICLASS_REPLY_CSN_LEN) {
        flags |= 1u;
        memcpy(csn, reply, 8); /* the selected CSN is authoritative */

        /* 4. READ block 0 (= CSN) as confirmation. CRC 73 33 over block byte 0. */
        const uint8_t readblk0[4] = { ICLASS_CMD_READ_OR_IDENTIFY, 0x00, 0x73, 0x33 };
        if (iclass_exchange(readblk0, sizeof(readblk0), true, reply, sizeof(reply), &recv)
                == STATUS_HF_TAG_OK && recv == ICLASS_REPLY_CSN_LEN
                && memcmp(reply, csn, 8) == 0) {
            flags |= 2u;
        }
    }

    output[0] = flags;
    memcpy(output + 1, csn, 8);
    *size = 9;
    return STATUS_HF_TAG_OK;
}
