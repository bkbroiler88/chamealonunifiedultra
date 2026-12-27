# Picopass / iCLASS reader — FSK de-risk spike (host-only)

Time-boxed spike to answer one question before committing to the iCLASS reader
port: **does reading a legacy iCLASS/Picopass card require a brand-new FSK
demodulator, or can the existing HF15 single-subcarrier demod be reused?**

Full analysis and go/no-go: [`../../PICOPASS_FSK_DERISK.md`](../../PICOPASS_FSK_DERISK.md).

## Answer (short)

**No new demod is a blocker.** Subcarrier count is chosen by **bit 0 of the
reader's request-flag byte** (`ISO15693_REQ_DUAL_SUBCARRIER 0x01`, already in
`iso15693/commands.h`): `0` = single subcarrier, `1` = dual-subcarrier FSK. As
the *reader* we set that byte, so we request single-subcarrier replies and the
existing `nfcv_reader_codec.c` demod (fc/32, SOF `0x1D`, EOF `0xB8`) decodes
them unchanged. FSK (`Handle15693FSKSamplesFromTag`, 424/484 kHz) is a
*contingency port*, not a from-scratch blocker.

## What this harness proves by execution (no flash, no hardware)

- `crc16_iclass.c` — the net-new **CRC-16/ICLASS** (poly 0x1021, init 0x4807,
  refin/refout, residue 0), ported verbatim from Proxmark3 `common/crc16.c`.
  Validated three independent ways: a canonical reflected impl and a
  Proxmark-style table impl agree over 20 000 vectors; an unrelated Python
  reflected CRC reproduces the same `check("123456789")=0x5D04` and default-CSN
  `0x86AE`; residue over `frame||crc` is 0.
- `spike.c` — models the single-subcarrier tag reply as the exact SOF/EOF/bit
  coding the existing demod detects and round-trips a real frame
  (default CSN + iCLASS CRC) through encode→decode→CRC-check.

## Build & run

```sh
gcc -std=c11 -Wall -Wextra -O2 crc16_iclass.c spike.c -o spike && ./spike
```

Expected: `RESULT: ALL PASS`.

## Status

Host spike only. Nothing here is wired into the firmware or flashed. `crc16_iclass.*`
is written to drop into `rfid/iso15693/` (or a new `picopass/`) when the port
proper begins. The one thing this spike cannot close without hardware: confirming
a real HID card (or a Flipper emulating iCLASS) actually honours the
single-subcarrier request flag across the ACTALL→IDENTIFY→SELECT→READ sequence —
that is the first on-clone HW step of the port.
