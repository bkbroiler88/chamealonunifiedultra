/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * iCLASS / Picopass legacy key diversification + stream-cipher MAC.
 *
 * Ported into chameleon-unified from the GPL loclass implementation (C) 2014
 * Martin Holst Swende (https://github.com/holiman/loclass), as carried in
 * Proxmark3: common/iclass_ikeys.c (hash0 / diversifyKey), client/src/loclass/
 * cipher.c (the stream cipher + doMAC), common/bitstream.c (bit helpers) and
 * common/commonutil.c (reflect8 / reverse_arraybytes / bytes_to_num). Algorithm
 * from Garcia, de Koning Gans, Verdult & Meriac, "Dismantling iClass and iClass
 * Elite". The upstream reference files (with their full IP notice) are kept under
 * docs/unified/port-staging/iclass-crypto/reference/.
 *
 * Adaptation vs upstream: the single-DES used by diversifyKey is taken from this
 * tree's ulc_3des core (ulc_des_ecb_encrypt) instead of mbedtls, and all loclass
 * internals are file-local (static) so their generic names (hash0, doMAC, pushBit,
 * ...) never collide with the rest of the firmware. Only the two wrappers at the
 * bottom are exported.
 *
 * Validated on host against the loclass known-answer tests (hash0 table, the DES
 * check, and the "Dismantling iClass" MAC vector) via smoke_iclass_crypto.
 *
 * WARNING (from the upstream source): reconstructed iCLASS cipher code, for
 * experimentation / authorized testing of your own cards only.
 */
#include "iclass_crypto.h"
#include "rfid/crypto/ulc_3des.h"  /* ulc_des_ecb_encrypt */
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

/* ---------------------------------------------------------------- commonutil */

static uint8_t reflect8(uint8_t b) {
    return (b * 0x0202020202ULL & 0x010884422010ULL) % 1023;
}

/* Reflect (bit-reverse) every byte in place. */
static void reverse_arraybytes(uint8_t *arr, size_t len) {
    for (size_t i = 0; i < len; i++)
        arr[i] = reflect8(arr[i]);
}

/* Big-endian pack of up to 8 bytes into a uint64_t. */
static uint64_t bytes_to_num(const uint8_t *src, size_t len) {
    uint64_t num = 0;
    while (len--) {
        num = (num << 8) | (*src);
        src++;
    }
    return num;
}

/* ----------------------------------------------------------------- bitstream */

typedef struct {
    uint8_t *buffer;
    uint32_t numbits;
    uint32_t position;
} BitstreamIn_t;

typedef struct {
    uint8_t *buffer;
    uint32_t numbits;
    uint32_t position;
} BitstreamOut_t;

static bool headBit(BitstreamIn_t *stream) {
    int bytepos = stream->position >> 3;
    int bitpos = (stream->position++) & 7;
    return (*(stream->buffer + bytepos) >> (7 - bitpos)) & 1;
}

static bool tailBit(BitstreamIn_t *stream) {
    int bitpos = stream->numbits - 1 - (stream->position++);
    int bytepos = bitpos >> 3;
    bitpos &= 7;
    return (*(stream->buffer + bytepos) >> (7 - bitpos)) & 1;
}

static void pushBit(BitstreamOut_t *stream, bool bit) {
    int bytepos = stream->position >> 3;
    int bitpos = stream->position & 7;
    *(stream->buffer + bytepos) |= (bit) << (7 - bitpos);
    stream->position++;
    stream->numbits++;
}

static void push6bits(BitstreamOut_t *stream, uint8_t bits) {
    pushBit(stream, bits & 0x20);
    pushBit(stream, bits & 0x10);
    pushBit(stream, bits & 0x08);
    pushBit(stream, bits & 0x04);
    pushBit(stream, bits & 0x02);
    pushBit(stream, bits & 0x01);
}

static int bitsLeft(BitstreamIn_t *stream) {
    return stream->numbits - stream->position;
}

/* ------------------------------------------------- key diversification (hash0) */

static const uint8_t hash0_pi[35] = {
    0x0F, 0x17, 0x1B, 0x1D, 0x1E, 0x27, 0x2B, 0x2D,
    0x2E, 0x33, 0x35, 0x39, 0x36, 0x3A, 0x3C, 0x47,
    0x4B, 0x4D, 0x4E, 0x53, 0x55, 0x56, 0x59, 0x5A,
    0x5C, 0x63, 0x65, 0x66, 0x69, 0x6A, 0x6C, 0x71,
    0x72, 0x74, 0x78
};

static uint8_t getSixBitByte(uint64_t c, int n) {
    return (c >> (42 - 6 * n)) & 0x3F;
}

static void pushbackSixBitByte(uint64_t *c, uint8_t z, int n) {
    uint64_t masked = z & 0x3F;
    uint64_t eraser = 0x3F;
    masked <<= 42 - 6 * n;
    eraser <<= 42 - 6 * n;
    eraser = ~eraser;
    (*c) &= eraser;
    (*c) |= masked;
}

static uint64_t swapZvalues(uint64_t c) {
    uint64_t newz = 0;
    pushbackSixBitByte(&newz, getSixBitByte(c, 0), 7);
    pushbackSixBitByte(&newz, getSixBitByte(c, 1), 6);
    pushbackSixBitByte(&newz, getSixBitByte(c, 2), 5);
    pushbackSixBitByte(&newz, getSixBitByte(c, 3), 4);
    pushbackSixBitByte(&newz, getSixBitByte(c, 4), 3);
    pushbackSixBitByte(&newz, getSixBitByte(c, 5), 2);
    pushbackSixBitByte(&newz, getSixBitByte(c, 6), 1);
    pushbackSixBitByte(&newz, getSixBitByte(c, 7), 0);
    newz |= (c & 0xFFFF000000000000ULL);
    return newz;
}

static uint64_t ck(int i, int j, uint64_t z) {
    if (i == 1 && j == -1) {
        return z;
    } else if (j == -1) {
        return ck(i - 1, i - 2, z);
    }

    if (getSixBitByte(z, i) == getSixBitByte(z, j)) {
        uint64_t newz = 0;
        for (int c = 0; c < 4; c++) {
            uint8_t val = getSixBitByte(z, c);
            if (c == i)
                pushbackSixBitByte(&newz, j, c);
            else
                pushbackSixBitByte(&newz, val, c);
        }
        return ck(i, j - 1, newz);
    } else {
        return ck(i, j - 1, z);
    }
}

static uint64_t check(uint64_t z) {
    uint64_t ck1 = ck(3, 2, z);
    uint64_t ck2 = ck(3, 2, z << 24);
    ck1 &= 0x00000000FFFFFF000000ULL;
    ck2 &= 0x00000000FFFFFF000000ULL;
    return ck1 | ck2 >> 24;
}

static void permute(BitstreamIn_t *p_in, uint64_t z, int l, int r, BitstreamOut_t *out) {
    if (bitsLeft(p_in) == 0)
        return;

    bool pn = tailBit(p_in);
    if (pn) {
        uint8_t zl = getSixBitByte(z, l);
        push6bits(out, zl + 1);
        permute(p_in, z, l + 1, r, out);
    } else {
        uint8_t zr = getSixBitByte(z, r);
        push6bits(out, zr);
        permute(p_in, z, l, r + 1, out);
    }
}

static void hash0(uint64_t c, uint8_t k[8]) {
    c = swapZvalues(c);

    uint8_t x = (c & 0xFF00000000000000ULL) >> 56;
    uint8_t y = (c & 0x00FF000000000000ULL) >> 48;
    uint64_t zP = 0;

    for (int n = 0; n < 4; n++) {
        uint8_t zn = getSixBitByte(c, n);
        uint8_t zn4 = getSixBitByte(c, n + 4);
        uint8_t _zn = (zn % (63 - n)) + n;
        uint8_t _zn4 = (zn4 % (64 - n)) + n;
        pushbackSixBitByte(&zP, _zn, n);
        pushbackSixBitByte(&zP, _zn4, n + 4);
    }

    uint64_t zCaret = check(zP);
    uint8_t p = hash0_pi[x % 35];

    if (x & 1)
        p = ~p;

    BitstreamIn_t p_in = { &p, 8, 0 };
    uint8_t outbuffer[] = {0, 0, 0, 0, 0, 0, 0, 0};
    BitstreamOut_t out = {outbuffer, 0, 0};
    permute(&p_in, zCaret, 0, 4, &out);

    uint64_t zTilde = bytes_to_num(outbuffer, sizeof(outbuffer));
    zTilde >>= 16;

    for (int i = 0; i < 8; i++) {
        k[i] = 0;
        k[i] |= (y << (7 - i)) & 0x80;

        uint8_t zTilde_i = getSixBitByte(zTilde, i);
        zTilde_i <<= 1;

        uint8_t p_i = p >> i & 0x1;

        if (k[i]) {
            k[i] |= ~zTilde_i & 0x7E;
            k[i] |= p_i & 1;
            k[i] += 1;
        } else {
            k[i] |= zTilde_i & 0x7E;
            k[i] |= (~p_i) & 1;
        }
    }
}

/* --------------------------------------------------------- stream cipher / MAC */

typedef struct {
    uint8_t l;
    uint8_t r;
    uint8_t b;
    uint16_t t;
} State_t;

static const uint8_t opt_select_LUT[256] = {
    00, 03, 02, 01, 02, 03, 00, 01, 04, 07, 07, 04, 06, 07, 05, 04,
    01, 02, 03, 00, 02, 03, 00, 01, 05, 06, 06, 05, 06, 07, 05, 04,
    06, 05, 04, 07, 04, 05, 06, 07, 06, 05, 05, 06, 04, 05, 07, 06,
    07, 04, 05, 06, 04, 05, 06, 07, 07, 04, 04, 07, 04, 05, 07, 06,
    06, 05, 04, 07, 04, 05, 06, 07, 02, 01, 01, 02, 00, 01, 03, 02,
    03, 00, 01, 02, 00, 01, 02, 03, 07, 04, 04, 07, 04, 05, 07, 06,
    00, 03, 02, 01, 02, 03, 00, 01, 00, 03, 03, 00, 02, 03, 01, 00,
    05, 06, 07, 04, 06, 07, 04, 05, 05, 06, 06, 05, 06, 07, 05, 04,
    02, 01, 00, 03, 00, 01, 02, 03, 06, 05, 05, 06, 04, 05, 07, 06,
    03, 00, 01, 02, 00, 01, 02, 03, 07, 04, 04, 07, 04, 05, 07, 06,
    02, 01, 00, 03, 00, 01, 02, 03, 02, 01, 01, 02, 00, 01, 03, 02,
    03, 00, 01, 02, 00, 01, 02, 03, 03, 00, 00, 03, 00, 01, 03, 02,
    04, 07, 06, 05, 06, 07, 04, 05, 00, 03, 03, 00, 02, 03, 01, 00,
    01, 02, 03, 00, 02, 03, 00, 01, 05, 06, 06, 05, 06, 07, 05, 04,
    04, 07, 06, 05, 06, 07, 04, 05, 04, 07, 07, 04, 06, 07, 05, 04,
    01, 02, 03, 00, 02, 03, 00, 01, 01, 02, 02, 01, 02, 03, 01, 00,
};

static void successor(const uint8_t *k, State_t *s, uint8_t y) {
    uint16_t Tt = s->t & 0xc533;
    Tt ^= Tt >> 1;
    Tt ^= Tt >> 4;
    Tt ^= Tt >> 10;
    Tt ^= Tt >> 8;

    s->t = (s->t >> 1) | ((Tt ^ (s->r >> 7) ^ (s->r >> 3)) << 15);

    uint8_t opt_B = s->b ^ (s->b >> 6) ^ (s->b >> 5) ^ (s->b >> 4);
    s->b = (s->b >> 1) | ((opt_B ^ s->r) << 7);

    uint8_t sel = opt_select_LUT[s->r] & 0x04;
    sel |= (opt_select_LUT[s->r] ^ ((Tt ^ y) << 1)) & 0x02;
    sel |= (opt_select_LUT[s->r] ^ Tt) & 0x01;

    uint8_t r = s->r;
    s->r = (k[sel] ^ s->b) + s->l;
    s->l = s->r + r;
}

static State_t suc(uint8_t *k, State_t s, BitstreamIn_t *bitstream) {
    while (bitsLeft(bitstream) > 0) {
        successor(k, &s, headBit(bitstream));
    }
    return s;
}

static void cipher_output(uint8_t *k, State_t s, BitstreamIn_t *in, BitstreamOut_t *out) {
    while (bitsLeft(in) > 0) {
        pushBit(out, (s.r >> 2) & 1);
        successor(k, &s, headBit(in));
    }
}

static State_t cipher_init(const uint8_t *k) {
    State_t s = {
        ((k[0] ^ 0x4c) + 0xEC) & 0xFF, /* l */
        ((k[0] ^ 0x4c) + 0x21) & 0xFF, /* r */
        0x4c,                          /* b */
        0xE012                         /* t */
    };
    return s;
}

static void mac_core(uint8_t *k, BitstreamIn_t input, BitstreamOut_t out) {
    uint8_t zeroes_32[] = {0, 0, 0, 0};
    BitstreamIn_t input_32_zeroes = {zeroes_32, sizeof(zeroes_32) * 8, 0};
    State_t initState = suc(k, cipher_init(k), &input);
    cipher_output(k, initState, &input_32_zeroes, &out);
}

/* ----------------------------------------------------------------- public API */

void iclass_diversify_key(const uint8_t csn[8], const uint8_t master_key[8], uint8_t div_key[8]) {
    uint8_t key[8];
    uint8_t id[8];
    memcpy(key, master_key, 8);
    memcpy(id, csn, 8);

    uint8_t crypted_csn[8] = {0};
    ulc_des_ecb_encrypt(crypted_csn, id, key);      /* DES_enc(id, K) */

    uint64_t c_csn = bytes_to_num(crypted_csn, 8);
    hash0(c_csn, div_key);                          /* k = hash0(.) */
}

void iclass_mac(const uint8_t cc_nr[12], const uint8_t div_key[8], uint8_t mac[4]) {
    uint8_t ccnr[13] = {0};
    memcpy(ccnr, cc_nr, 12);
    reverse_arraybytes(ccnr, 12);

    uint8_t dk[8];
    memcpy(dk, div_key, 8);

    BitstreamIn_t bitstream = {ccnr, 12 * 8, 0};
    uint8_t dest[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    BitstreamOut_t out = {dest, sizeof(dest) * 8, 0};
    mac_core(dk, bitstream, out);

    reverse_arraybytes(dest, sizeof(dest));
    memcpy(mac, dest, 4);
}
