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
#include "iclass_crypto.h"
#include "nfcb_reader.h"
#include "nfcv_reader_codec.h"
#include "iso15693/iclass_crc.h"
#include "app_status.h"
#include <stdbool.h>
#include <string.h>

#define ICLASS_CMD_ACTALL           0x0au
#define ICLASS_CMD_READ_OR_IDENTIFY 0x0cu
#define ICLASS_CMD_SELECT           0x81u /* 0x80 | 0x01 */
#define ICLASS_CMD_CHECK            0x05u
#define ICLASS_CMD_READCHECK        0x08u
#define ICLASS_READCHECK_KD         (0x80u | ICLASS_CMD_READCHECK) /* 0x88 debit  */
#define ICLASS_READCHECK_KC         (0x10u | ICLASS_CMD_READCHECK) /* 0x18 credit */
#define ICLASS_REPLY_CSN_LEN        10u   /* 8 data/CSN + 2 CRC */
#define ICLASS_EPURSE_LEN           8u    /* READCHECK reply (no CRC) */
#define ICLASS_MAC_LEN              4u    /* CHECK reply: card MAC (no CRC) */

/* Public/leaked HID iCLASS legacy "Standard" debit key (Kd) — Proxmark3
 * iClass_Key_Table[0]. DES ignores the parity bits, so this matches the
 * parity-fixed master key used in the host KATs. */
static const uint8_t ICLASS_STANDARD_KEY[8] = {
    0xAE, 0xA6, 0x84, 0xA6, 0xDA, 0xB2, 0x32, 0x78
};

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

/* Like iclass_exchange but decodes the reply WITHOUT a CRC gate: the iCLASS
 * READCHECK (e-purse) and CHECK (card MAC) replies are SOF/EOF-framed but carry
 * no CRC. *recv holds the decoded byte count. */
static uint16_t iclass_exchange_raw(const uint8_t *frame, size_t len,
        uint8_t *reply, size_t cap, size_t *recv) {
    *recv = 0;
    if (!len || len + 2u > NFCV_READER_MAX_FRAME) return STATUS_PAR_ERR;
    uint8_t levels[NFCV_READER_MAX_TICKS];
    size_t ticks = nfcv_reader_encode(frame, len, levels, sizeof(levels));
    if (!ticks) return STATUS_HF_ERR_STAT;
    if (!nfcv_pcd_capture(levels, ticks, NFCV_READER_IQ_SAMPLES)) return STATUS_HF_ERR_STAT;

    unsigned offset = 0;
    bool crc_error = false;
    size_t got = nfcv_reader_decode_iq_raw(nfcv_iq_samples(), NFCV_READER_IQ_SAMPLES,
            reply, cap, &offset, &crc_error);
    if (!got) return STATUS_HF_TAG_NO;
    *recv = got;
    return STATUS_HF_TAG_OK;
}

/* Authenticated read of one block with the leaked legacy Standard key.
 *
 * Sequence (Proxmark armsrc/iclass.c, authenticate_iclass_tag):
 *   ACTALL -> IDENTIFY -> SELECT -> READCHECK(0x88,0x02) -> e-purse[8]
 *   div_key = diversify(CSN, Standard Kd);  MAC = doMAC(e-purse || 0x00000000, div_key)
 *   CHECK(0x05, 0,0,0,0, MAC[4]) -> card MAC[4] (reply == auth OK)
 *   READ(0x0C, block, crc16(block)) -> 8 data + CRC
 * The reader nonce NR is all-zero (as Proxmark does for a known-key read).
 *
 * `keytype`: 0 = debit (Kd, e-purse readcheck 0x88), non-zero = credit (0x18).
 * Output (always STATUS_HF_TAG_OK once the field ran; inspect flags):
 *   [0]      flags  bit0 SELECT ok, bit1 e-purse read, bit2 auth ok, bit3 block read
 *   [1]      block
 *   [2..9]   CSN[8]
 *   [10..17] e-purse[8]
 *   [18..21] card MAC[4]
 *   [22..29] block data[8]
 * *size = 30. Caller manages the field (hf_radio_open/close). */
uint16_t iclass_reader_auth_read(uint8_t block, uint8_t keytype, uint8_t *output, uint16_t *size) {
    *size = 0;
    uint8_t reply[16];
    size_t recv;
    uint16_t status;
    uint8_t flags = 0;
    uint8_t csn[8] = {0}, epurse[8] = {0}, card_mac[4] = {0}, data[8] = {0};

    /* 1. ACTALL (SOF-only reply). */
    const uint8_t actall[] = { ICLASS_CMD_ACTALL };
    status = iclass_exchange(actall, sizeof(actall), false, reply, sizeof(reply), &recv);
    if (status != STATUS_HF_TAG_OK) return status;

    /* 2. IDENTIFY (anticollision) -> CSN. */
    const uint8_t identify[] = { ICLASS_CMD_READ_OR_IDENTIFY, 0x00, 0x73, 0x33 };
    status = iclass_exchange(identify, sizeof(identify), true, reply, sizeof(reply), &recv);
    if (status != STATUS_HF_TAG_OK) return status;
    if (recv != ICLASS_REPLY_CSN_LEN) return STATUS_HF_ERR_STAT;
    memcpy(csn, reply, 8);

    /* 3. SELECT -> authoritative CSN. */
    uint8_t select[9] = { ICLASS_CMD_SELECT };
    memcpy(&select[1], csn, 8);
    if (iclass_exchange(select, sizeof(select), true, reply, sizeof(reply), &recv)
            == STATUS_HF_TAG_OK && recv == ICLASS_REPLY_CSN_LEN) {
        flags |= 1u;
        memcpy(csn, reply, 8);

        /* 4. READCHECK -> e-purse (card challenge), no CRC. */
        uint8_t readcheck[2] = {
            (uint8_t)(keytype ? ICLASS_READCHECK_KC : ICLASS_READCHECK_KD), 0x02
        };
        if (iclass_exchange_raw(readcheck, sizeof(readcheck), reply, sizeof(reply), &recv)
                == STATUS_HF_TAG_OK && recv >= ICLASS_EPURSE_LEN) {
            memcpy(epurse, reply, 8);
            flags |= 2u;

            /* 5. Diversify the Standard key for this CSN, then the reader MAC over
             *    (e-purse || NR=0). */
            uint8_t div_key[8];
            iclass_diversify_key(csn, ICLASS_STANDARD_KEY, div_key);

            uint8_t ccnr[12] = {0};
            memcpy(ccnr, epurse, 8); /* ccnr[8..11] = NR = 0x00000000 */
            uint8_t mac[4];
            iclass_mac(ccnr, div_key, mac);

            /* 6. CHECK: submit the reader MAC; a reply is the card's MAC (auth OK). */
            uint8_t check[9] = {
                ICLASS_CMD_CHECK, 0, 0, 0, 0, mac[0], mac[1], mac[2], mac[3]
            };
            if (iclass_exchange_raw(check, sizeof(check), reply, sizeof(reply), &recv)
                    == STATUS_HF_TAG_OK && recv >= ICLASS_MAC_LEN) {
                memcpy(card_mac, reply, 4);
                flags |= 4u;

                /* 7. READ the requested block (CRC over the block byte only). */
                uint8_t rd[4] = { ICLASS_CMD_READ_OR_IDENTIFY, block, 0, 0 };
                uint8_t crcbuf[3] = { block, 0, 0 };
                iclass_crc16_append(crcbuf, 1);
                rd[2] = crcbuf[1];
                rd[3] = crcbuf[2];
                if (iclass_exchange(rd, sizeof(rd), true, reply, sizeof(reply), &recv)
                        == STATUS_HF_TAG_OK && recv == ICLASS_REPLY_CSN_LEN) {
                    memcpy(data, reply, 8);
                    flags |= 8u;
                }
            }
        }
    }

    output[0] = flags;
    output[1] = block;
    memcpy(output + 2, csn, 8);
    memcpy(output + 10, epurse, 8);
    memcpy(output + 18, card_mac, 4);
    memcpy(output + 22, data, 8);
    *size = 30;
    return STATUS_HF_TAG_OK;
}
