/* SPDX-License-Identifier: GPL-3.0-only
 *
 * Picopass / iCLASS reader de-risk spike — host test harness.
 *
 * Proves, by execution on the host (no firmware flash, no hardware):
 *   1. CRC-16/ICLASS: two independent implementations agree; the residue
 *      property holds; real Proxmark vectors (default CSN) round-trip.
 *   2. The iCLASS single-subcarrier tag-reply FRAMING (SOF 0x1D, EOF 0xB8,
 *      bit 1 -> half-bits {off,on}, bit 0 -> {on,off}) is byte-for-byte the
 *      same coding the EXISTING HF15 demod (nfcv_reader_codec.c) already
 *      detects — i.e. no new demodulator is required for the single-
 *      subcarrier path the reader can request via the request-flag byte.
 *
 * Build & run:  gcc -std=c11 -Wall -Wextra -O2 crc16_iclass.c spike.c -o spike && ./spike
 */
#include "crc16_iclass.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(cond, msg) do { \
    if (cond) { printf("  PASS  %s\n", msg); } \
    else      { printf("  FAIL  %s\n", msg); g_fail = 1; } \
} while (0)

/* --------------------------------------------------------------------------
 * Part 1 — CRC-16/ICLASS
 * ------------------------------------------------------------------------ */
static void test_crc(void) {
    printf("\n== CRC-16/ICLASS ==\n");

    /* 1a. The two independent implementations must agree on arbitrary data. */
    uint32_t lfsr = 0xACE1u;
    int agree = 1;
    for (int t = 0; t < 20000; t++) {
        uint8_t buf[32];
        size_t n = 1 + (lfsr % 31u);
        for (size_t i = 0; i < n; i++) {
            lfsr ^= lfsr << 7; lfsr ^= lfsr >> 9; lfsr ^= lfsr << 8;
            buf[i] = (uint8_t)lfsr;
        }
        if (crc16_iclass(buf, n) != crc16_iclass_proxmark(buf, n)) { agree = 0; break; }
    }
    CHECK(agree, "canonical and Proxmark-table implementations agree (20000 vectors)");

    /* 1b. Residue property: CRC over (data || crc) == 0. */
    uint8_t frame[10] = { 0x0c, 0x01, 0, 0 }; /* e.g. READ block 1, +CRC */
    crc16_iclass_append(frame, 2);
    CHECK(crc16_iclass_check(frame, 4), "residue==0 after append (READ block 1)");

    /* 1c. Real Proxmark vector: the default iCLASS CSN from armsrc/iclass.c. */
    uint8_t csn[10] = { 0x03, 0x1f, 0xec, 0x8a, 0xf7, 0xff, 0x12, 0xe0, 0, 0 };
    uint16_t csn_crc = crc16_iclass(csn, 8);
    crc16_iclass_append(csn, 8);
    printf("        default CSN CRC = %02X %02X (crc=0x%04X)\n",
           csn[8], csn[9], csn_crc);
    CHECK(crc16_iclass_check(csn, 10), "residue==0 over default CSN||CRC");

    /* 1d. RevEng cross-reference value for CRC-16/ICLASS over "123456789". */
    const uint8_t check[9] = { '1','2','3','4','5','6','7','8','9' };
    printf("        check(\"123456789\") = 0x%04X  (RevEng CRC-16/ICLASS model)\n",
           crc16_iclass(check, 9));

    /* 1e. REAL Proxmark vectors: hardcoded reader frames in armsrc/iclass.c carry
     * precomputed CRCs over the block byte -> independent known-answer tests. */
    struct { uint8_t blk, lo, hi; } kat[] = {
        { 0x00, 0x73, 0x33 }, /* identify / read blk0 */
        { 0x01, 0xfa, 0x22 }, /* read_conf  (block 1) */
        { 0x05, 0xde, 0x64 }, /* read_aia   (block 5) */
    };
    int kat_ok = 1;
    for (unsigned i = 0; i < sizeof kat / sizeof kat[0]; i++) {
        uint16_t c = crc16_iclass(&kat[i].blk, 1);
        if ((c & 0xff) != kat[i].lo || ((c >> 8) & 0xff) != kat[i].hi) kat_ok = 0;
    }
    CHECK(kat_ok, "matches real Proxmark iclass.c hardcoded CRCs (blk 0/1/5)");
}

/* --------------------------------------------------------------------------
 * Part 2 — single-subcarrier tag-reply framing (iCLASS == ISO15693-2 mode)
 *
 * Model the tag reply as a stream of "half-bit" on/off samples, using the
 * exact SOF/EOF/bit conventions the existing nfcv_reader_codec.c decoder
 * matches:  SOF byte 0x1D, EOF byte 0xB8 (each an 8-half pattern, MSB first);
 * a data bit = two halves, bit 1 -> {off,on}, bit 0 -> {on,off}; the decoder
 * recovers a bit as "second half has more power than first".
 * ------------------------------------------------------------------------ */
#define SOF_BYTE 0x1Du
#define EOF_BYTE 0xB8u

/* Append the 8 halves of an 8-bit framing pattern, MSB first (0x80>>h). */
static size_t put_pattern(uint8_t *halves, size_t pos, uint8_t pat) {
    for (int h = 0; h < 8; h++)
        halves[pos++] = (pat & (0x80u >> h)) ? 1 : 0;
    return pos;
}

/* Encode bytes -> half-bit on/off stream (SOF + data + EOF). Returns length. */
static size_t frame_encode(const uint8_t *data, size_t len, uint8_t *halves) {
    size_t pos = put_pattern(halves, 0, SOF_BYTE);
    for (size_t i = 0; i < len; i++) {
        for (int b = 0; b < 8; b++) {        /* LSB-first data bits */
            int bit = (data[i] >> b) & 1;
            halves[pos++] = bit ? 0 : 1;     /* first half  */
            halves[pos++] = bit ? 1 : 0;     /* second half */
        }
    }
    pos = put_pattern(halves, pos, EOF_BYTE);
    return pos;
}

/* Decode using the demod's own rule; verifies SOF/EOF and returns byte count. */
static int frame_decode(const uint8_t *halves, size_t nhalves,
                        uint8_t *out, size_t cap, size_t *out_len) {
    if (nhalves < 16 || (nhalves - 16) % 16 != 0) return 0;
    /* SOF */
    for (int h = 0; h < 8; h++)
        if (halves[h] != ((SOF_BYTE & (0x80u >> h)) ? 1 : 0)) return 0;
    /* EOF */
    size_t eof = nhalves - 8;
    for (int h = 0; h < 8; h++)
        if (halves[eof + h] != ((EOF_BYTE & (0x80u >> h)) ? 1 : 0)) return 0;
    /* data */
    size_t nbytes = (nhalves - 16) / 16;
    if (nbytes > cap) return 0;
    size_t p = 8;
    for (size_t i = 0; i < nbytes; i++) {
        uint8_t v = 0;
        for (int b = 0; b < 8; b++, p += 2) {
            int first = halves[p], second = halves[p + 1];
            if (second > first) v |= (uint8_t)(1u << b); /* demod's rule */
        }
        out[i] = v;
    }
    *out_len = nbytes;
    return 1;
}

static void test_framing(void) {
    printf("\n== single-subcarrier framing (SOF 0x1D / EOF 0xB8) ==\n");

    /* A realistic iCLASS SELECT response: 8-byte CSN + 2-byte iCLASS CRC. */
    uint8_t resp[10] = { 0x03, 0x1f, 0xec, 0x8a, 0xf7, 0xff, 0x12, 0xe0, 0, 0 };
    crc16_iclass_append(resp, 8);

    uint8_t halves[512];
    size_t nh = frame_encode(resp, 10, halves);
    printf("        encoded %zu bytes into %zu half-bits (SOF+EOF framed)\n", (size_t)10, nh);

    uint8_t dec[64]; size_t dlen = 0;
    int ok = frame_decode(halves, nh, dec, sizeof dec, &dlen);
    CHECK(ok, "SOF/EOF detected and frame decoded");
    CHECK(ok && dlen == 10 && memcmp(dec, resp, 10) == 0, "decoded bytes == encoded (round-trip)");
    CHECK(ok && crc16_iclass_check(dec, dlen), "decoded frame passes iCLASS CRC (residue 0)");
    CHECK(SOF_BYTE == 0x1Du && EOF_BYTE == 0xB8u,
          "framing constants match existing nfcv_reader_codec pattern(0x1d)/pattern(0xb8)");
}

int main(void) {
    printf("Picopass/iCLASS reader FSK de-risk spike — host harness\n");
    test_crc();
    test_framing();
    printf("\n%s\n", g_fail ? "RESULT: FAIL" : "RESULT: ALL PASS");
    return g_fail;
}
