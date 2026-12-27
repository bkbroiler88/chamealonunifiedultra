# Picopass / iCLASS reader — FSK de-risk spike: findings & go/no-go

**Date:** 2026-12-27 · **Status:** spike complete, host-validated, nothing flashed.
**Verdict:** **GO** — with the central risk re-characterised (see below).

This spike existed to retire one question before the iCLASS *reader* port starts:
the port plan ([`PICOPASS_PORT_PLAN.md`](PICOPASS_PORT_PLAN.md)) called a new
**FSK dual-subcarrier demodulator** the "make-or-break" unknown. The spike finds
that premise was **wrong**, and the real work is smaller and lower-risk.

## 1. The premise was wrong: iCLASS legacy is single-subcarrier by default

Cross-checked against the canonical reference (Proxmark3) and in-tree code:

- Proxmark `armsrc/iclass.c` + `iso15693.c`: iCLASS tag→reader uses
  `CodeIso15693AsTag` — **one subcarrier at 423.75 kHz (fc/32)**, Manchester,
  **SOF `0x1D`, EOF `0xB8`**, each bit = 8 pulses (1 = `01`, 0 = `10`).
- The HF15 demod already in this tree, `rfid/reader/hf/nfcv_reader_codec.c`,
  detects **exactly those constants**: `pattern(pos,0,0x1d)` (SOF) and
  `pattern(pos,half,0xb8)` (EOF), mixing at fc/32.
- **Subcarrier count is reader-selected.** ISO15693 request-flag **bit 0**
  (`ISO15693_REQ_DUAL_SUBCARRIER 0x01`, in `iso15693/commands.h`) picks
  `0`=single / `1`=dual(FSK). The tree's `session.c` and `sniff_decode.c`
  already key off this flag. The TI/PicoPass datasheet references confirm iCLASS
  cards **support** the single-subcarrier response; the reader asks for it.

So the "dual-subcarrier FSK ~424/484 kHz" in the port plan is **ISO15693's
optional FSK mode**, not iCLASS's default. As the reader we clear bit 0 and the
card answers single-subcarrier, which the existing demod decodes **unchanged**.

FSK is real in the family (`Handle15693FSKSamplesFromTag` decodes fc/32+fc/28),
but it is now a **contingency**, not a blocker — and if ever needed, it is a
*port from a cited decoder*, not from-scratch DSP.

## 2. What the spike built and proved (host, no flash, no hardware)

`docs/unified/port-staging/picopass-fsk-spike/` — `gcc … && ./spike` → `ALL PASS`:

| Proven by execution | How |
|---|---|
| **CRC-16/ICLASS** (poly 0x1021, init 0x4807, refin/refout, residue 0) | ported verbatim from Proxmark `crc16.c`; 2 in-tree impls agree over 20 000 vectors; independent Python reproduces `check("123456789")=0x5D04`, default-CSN `0x86AE`; residue over `frame||crc` = 0 |
| **Single-subcarrier framing == existing demod's coding** | encode default CSN+CRC into the SOF `0x1D` / EOF `0xB8` / `01`-`10` half-bit stream, decode with the demod's own bit rule, round-trips and passes CRC |

The CRC file (`crc16_iclass.c/.h`) is written to drop straight into the firmware
when the port starts.

## 3. Re-characterised risk / effort for the reader port

| Piece | Prior plan said | Reality after spike |
|---|---|---|
| Card→reader RX demod | **new FSK DSP (biggest unknown)** | **reuse** `nfcv_reader_codec` single-subcarrier; request it via flag bit 0 |
| Reader→card TX | new | almost certainly **reuse** `nfcv_reader_encode` (1-of-4 PPM, SOF `0x84`/EOF `0x20` — Proxmark uses the 15693 reader coder for iCLASS; confirm the iclass.c send path) |
| iCLASS CRC16 | new | **done + validated** here (drop-in) |
| Command / anticollision state machine | new | still new, but small; opcodes from Proxmark `iclass.c` (ACTALL 0x0A, READ/IDENTIFY 0x0C, SELECT 0x81, READCHECK 0x88/0x18, CHECK 0x05, READ4 0x06) |
| Auth: key diversification + legacy cipher | later increment | unchanged (port loclass `ikeys.c` + cipher; Standard key only) |
| **FSK demod** | the blocker | **contingency only**; port `Handle15693FSKSamplesFromTag` if a target card forces FSK |

Net: the reader port is a **command-layer + CRC + timing** port on proven
transport, **not** a DSP research project.

## 4. The one thing the spike can't close (first HW step of the port)

Confirm on the **clone Ultra + a Flipper emulating iCLASS (or a real HID card)**
that a legacy card honours the single-subcarrier request flag across
ACTALL→IDENTIFY→SELECT→READ, and that the ~330 µs tag-reply delay lands inside
`nfcv_reader`'s capture window (iCLASS timing differs slightly from 15693; the
window offset may need tuning). This needs a flash — **not done; requires the
user's explicit go-ahead** and is the gate on Increment 1.

## 5. Revised increments (all behind `ENABLE_ICLASS`, 0 cost when off)

1. **CSN read** — iCLASS command framing + the validated CRC + request
   single-subcarrier; prove ACTALL→IDENTIFY→SELECT→read blk0 (CSN). First flash;
   HW-gated per §4. *This is where the FSK contingency would surface, if at all.*
2. **Config / e-purse read** (blocks 1,2 — no auth).
3. **Key diversification + legacy cipher + READCHECK/CHECK** → authenticated
   app-data read with the leaked **Standard** key.
4. **Wiegand credential decode** → facility code / card number.
5. **Defer:** Elite/SE keys, the loclass reader key-recovery attack, UPDATE (write).

## 6. Relationship to the emulation scope

A paired agent scoped the *inverse* capability in
[`../PICOPASS_EMULATION_SCOPE.md`](../PICOPASS_EMULATION_SCOPE.md): Chameleon as
an iCLASS **tag** capturing a reader's CHECK-MAC for loclass, via
`nfcv_radio`/`nfcv_session_handle`. The two share this finding — single-subcarrier
fc/32 framing — and the same CRC. They are complementary: this spike is the
reader side; that doc is the tag/emulation side.

## 7. References

- Proxmark3 `armsrc/iclass.c`, `armsrc/iso15693.c`, `common/crc16.c` (GPL) — PHY,
  framing, opcodes, CRC parameters.
- holiman/loclass `ikeys.c` — key diversification + cipher (later increments).
- Garcia, de Koning Gans, Verdult, *Dismantling iClass and iClass Elite* (2012).
