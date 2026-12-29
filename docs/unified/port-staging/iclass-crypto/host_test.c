/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host known-answer test for the ported iCLASS crypto (iclass_crypto.c).
 * Includes the module source so it can reach the file-local hash0/bytes_to_num.
 *
 * Build & run (from firmware/application/src):
 *   gcc -I. -o /tmp/ictest \
 *       ../../../docs/unified/port-staging/iclass-crypto/host_test.c \
 *       rfid/crypto/ulc_3des.c && /tmp/ictest
 *
 * KAT sources (loclass / "Dismantling iClass"):
 *   - DES check  : ikeys.c doTestsWithKnownInputs
 *   - hash0 table: ikeys.c testCryptedCSN
 *   - MAC vector : cipher.c testMAC
 *   - diversify  : ikeys.c testcases[] with the parity-fixed master key
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* Pull in the module under test (gives access to its static internals). */
#include "rfid/reader/hf/iclass_crypto.c"

static int fails = 0;

static void expect_u64(const char *name, uint64_t got, uint64_t want) {
    int ok = (got == want);
    printf("  [%s] %-16s got %016llX want %016llX\n",
           ok ? "ok" : "FAIL", name,
           (unsigned long long)got, (unsigned long long)want);
    if (!ok) fails++;
}

static void expect_bytes(const char *name, const uint8_t *got, const uint8_t *want, int n) {
    int ok = (memcmp(got, want, n) == 0);
    printf("  [%s] %-16s got ", ok ? "ok" : "FAIL", name);
    for (int i = 0; i < n; i++) printf("%02X", got[i]);
    printf(" want ");
    for (int i = 0; i < n; i++) printf("%02X", want[i]);
    printf("\n");
    if (!ok) fails++;
}

int main(void) {
    printf("iCLASS crypto host KAT\n");

    /* 1. single-DES ECB (ulc core), ikeys.c doTestsWithKnownInputs */
    printf("DES check:\n");
    {
        uint8_t key[8] = {0x6C, 0x8D, 0x44, 0xF9, 0x2A, 0x2D, 0x01, 0xBF};
        uint8_t id[8]  = {0xBB, 0xBB, 0xAA, 0xAA, 0xBB, 0xBB, 0xEE, 0xEE};
        uint8_t out[8];
        ulc_des_ecb_encrypt(out, id, key);
        expect_u64("DES(id,K)", bytes_to_num(out, 8), 0xD6AD3CA619659E6BULL);
    }

    /* 2. hash0 table, ikeys.c testCryptedCSN */
    printf("hash0 table:\n");
    {
        struct { uint64_t in, out; } v[] = {
            {0x0102030405060708ULL, 0x0BDD6512073C460AULL},
            {0x1020304050607080ULL, 0x0208211405F3381FULL},
            {0x1122334455667788ULL, 0x2BEE256D40AC1F3AULL},
            {0xABCDABCDABCDABCDULL, 0xA91C9EC66F7DA592ULL},
            {0xBCDABCDABCDABCDAULL, 0x79CA5796A474E19BULL},
            {0xCDABCDABCDABCDABULL, 0xA8901B9F7EC76DA4ULL},
            {0xDABCDABCDABCDABCULL, 0x357AA8E0979A5B8DULL},
            {0x21BA6565071F9299ULL, 0x34E80F88D5CF39EAULL},
            {0x14E2ADFC5BB7E134ULL, 0x6AC90C6508BD9EA3ULL},
        };
        char nm[20];
        for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
            uint8_t k[8];
            hash0(v[i].in, k);
            snprintf(nm, sizeof(nm), "hash0[%u]", i);
            expect_u64(nm, bytes_to_num(k, 8), v[i].out);
        }
    }

    /* 3. MAC vector, cipher.c testMAC ("Dismantling iClass" paper) */
    printf("MAC vector:\n");
    {
        uint8_t cc_nr[12] = {0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
        uint8_t div_key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};
        uint8_t want[4] = {0x1D, 0x49, 0xC9, 0xDA};
        uint8_t mac[4];
        iclass_mac(cc_nr, div_key, mac);
        expect_bytes("MAC", mac, want, 4);
    }

    /* 4. full diversification (DES+hash0), ikeys.c testcases[] with
     *    parity-fixed master key AE A7 85 A7 DA B3 32 79 */
    printf("diversifyKey:\n");
    {
        uint8_t mk[8] = {0xAE, 0xA7, 0x85, 0xA7, 0xDA, 0xB3, 0x32, 0x79};
        struct { uint8_t uid[8], div[8]; } v[] = {
            {{0x8B, 0xAC, 0x60, 0x1F, 0x53, 0xB8, 0xED, 0x11},
             {0x02, 0x04, 0x06, 0x08, 0x01, 0x03, 0x05, 0x07}},
            {{0xCE, 0xE0, 0xB3, 0x1B, 0x41, 0xEB, 0x15, 0x12},
             {0x01, 0x02, 0x03, 0x04, 0x06, 0x05, 0x08, 0x07}},
        };
        char nm[20];
        for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
            uint8_t dk[8];
            iclass_diversify_key(v[i].uid, mk, dk);
            snprintf(nm, sizeof(nm), "div[%u]", i);
            expect_bytes(nm, dk, v[i].div, 8);
        }
    }

    printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "ALL PASS", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
