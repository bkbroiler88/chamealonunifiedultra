# Picopass / HID iCLASS reader — port scope

> **UPDATE 2026-12-27 — the "FSK demod is the blocker" premise below was WRONG.**
> The FSK de-risk spike ([`PICOPASS_FSK_DERISK.md`](PICOPASS_FSK_DERISK.md)) found
> legacy iCLASS tag replies are **single-subcarrier fc/32** (SOF 0x1D/EOF 0xB8) —
> already decoded by the existing HF15 demod — and that the reader *selects*
> single vs dual (FSK) subcarrier via request-flag bit 0. A new FSK demod is a
> **contingency, not a blocker**. The iCLASS CRC is ported + validated there.
> Read the de-risk doc for the corrected risk picture and revised increments;
> the FSK-centred text below is kept only for history.

**Status:** scoped, not started. Unlike every other port in this tree, **no source
fork has iCLASS** (checked nieldk, SecLabz/cuu, upstream RRG — zero hits). This is
a **from-scratch implementation** built on the HF15/NFC-V RC522-SDR transport, with
the canonical open references being Proxmark3 `armsrc/iclass.c` and holiman/loclass
`ikeys.c` (the cipher + key diversification), both GPL — portable with attribution.

## What it is

HID iCLASS = HID's product on the INSIDE Secure **Picopass** chip: 13.56 MHz access-
control cards. "Legacy" iCLASS is the widely-deployed, broken-crypto generation;
iCLASS SE/Elite and SEOS are newer and **out of scope** here.

## RF layer — how much of HF15 transport we reuse

Picopass is **ISO15693-*like* but NOT compliant** (ST and TI material agree: same
13.56 MHz PHY, different command set + CRC).

- **Reader→card:** 1-of-4 PPM ASK, same family as ISO15693 high-rate (TI: ISO-control
  0x86 = "ISO15693 high data rate, 1-of-4"). **Reuses HF15 `nfcv_tx`** level TX — but
  with iCLASS framing/SOF and the iCLASS CRC16 (different poly/init from ISO15693).
- **Card→reader:** ~~default is FSK~~ **[CORRECTED — see de-risk doc]** legacy
  iCLASS replies **single-subcarrier fc/32** (SOF 0x1D/EOF 0xB8), which
  `nfcv_reader_decode_iq` already decodes; the reader requests it by clearing
  request-flag bit 0 (`ISO15693_REQ_DUAL_SUBCARRIER`). The FSK dual-subcarrier
  (423.75/484.28 kHz) mode is ISO15693-optional; if a card ever forces it, port
  Proxmark's `Handle15693FSKSamplesFromTag` — a contingency, not the blocker.
- **Timing:** tag replies ~330 µs after the reader command (Proxmark notes iCLASS
  differs slightly from ISO15693) — the capture window/offset needs iCLASS tuning.

**So reuse = the hard SDR infrastructure** (RC522-SDR field + I/Q DMA capture +
ASK-level TX mechanism, i.e. `nfcv_pcd_capture`/`hf_iq`). **Net-new transport =**
iCLASS frame coding + SOF, iCLASS CRC16, and the **FSK RX demod** (new DSP).

## Command / anticollision layer (all net-new)

Opcodes (low nibble; transmitted byte adds K/M0/parity → the 0xAA/0xAC/0x21 seen on
the wire): **ACTALL 0x0A** (wake), **IDENTIFY 0x0C** (anticollision → CSN), **SELECT
0x81** (→ real CSN), **READCHECK**, **CHECK** (auth), **READ** block, **UPDATE**
(write), **HALT**. A small Picopass state machine on top of the transport.

## Memory map (8-byte blocks)

blk0 = CSN (card serial, 8 B) · blk1 = config · blk2 = e-purse · blk3 = **Kd** (debit
key, write-only) · blk4 = **Kc** (credit key) · blk5 = app issuer · blk6+ = app data.
Legacy HID credential lives in the AA1 application (classically block 7). CSN, config
and e-purse read **without** auth; app data needs auth.

## Auth + cipher (net-new, fiddly but well-documented)

Legacy iCLASS: a **64-bit diversified card key** derived from a **56-bit master key +
the card CSN** via a DES-based KDF built into every reader (loclass `ikeys.c`). Mutual
auth: **READCHECK** returns the card's e-purse/nonce, the reader computes a **MAC** with
the iClass stream cipher (Garcia et al., "Dismantling iClass"), **CHECK** submits it.
The **Standard debit key is public/leaked** (default cards), so a standard-key read is
achievable; **Elite keys are per-site** (HID-generated) and need the loclass reader
attack — defer. Blocks 6–9 can be copied between cards without decryption to clone a
credential once read.

## Reuse vs net-new summary

| Piece | Source |
|---|---|
| RC522-SDR field + I/Q capture + ASK-level TX | **reuse** (HF15 `nfcv_pcd_capture`/`hf_iq`/`nfcv_tx`) |
| iCLASS frame coding + SOF + CRC16 | new (port from Proxmark `iclass.c`) |
| **FSK RX demodulator** (dual-subcarrier) | **new DSP** (biggest unknown) |
| Picopass command + anticollision state machine | new (Proxmark `iclass.c`) |
| Key diversification (CSN → Kd) | port (loclass `ikeys.c`) |
| Legacy iClass cipher + READCHECK/CHECK auth | port (loclass / Proxmark) |
| Wiegand/HID credential decode | new (small) |

## Increments (toolchain-gated, behind an `ENABLE_ICLASS` profile)

1. **Transport + CSN read** — iCLASS TX framing/CRC + FSK RX demod; prove by reading
   the CSN (ACTALL→IDENTIFY→SELECT→read blk0). **De-risks the FSK demod** — the make-or-
   break step. HW-test via a real iCLASS card or Flipper iCLASS emulation.
2. **Config / e-purse read** (blocks 1,2 — no auth).
3. **Key diversification + legacy cipher + READCHECK/CHECK** → authenticated app-data
   read with the leaked **Standard** key.
4. **Credential decode** (Wiegand) → the actual facility code / card number.
5. **Defer:** Elite/SE keys, the loclass reader key-recovery attack, UPDATE (write).

## HW test path

The Flipper Zero reads **and emulates** iCLASS/Picopass (legacy), so — as with the
HF15 reader — the clone can be validated against a **Flipper emulating an iCLASS card**:
CSN read needs no key; authenticated read needs the Flipper emulating with the legacy
Standard key. A real HID iCLASS card also works.

## Risks / notes

- **FSK demod is the key unknown.** The I/Q *capture* hardware is proven (HF15), but the
  dual-subcarrier demod is new DSP and the ~330 µs timing/window needs iCLASS tuning;
  expect clone-HW iteration.
- **From-scratch** (no fork to lift) → more original code than any prior port, and the
  cipher is cryptographically exact (small margin for error — port verbatim from loclass,
  don't hand-roll).
- **Flash:** profile-gated like HF15 (`ENABLE_ICLASS`), 0 cost when off.
- **Scope/authorized use:** reading/cloning access cards is dual-use; this is for the
  user's own cards / authorized testing. The loclass attack recovers **site master keys**
  from a reader — pentest-only, and out of scope for the initial read port.

## References

- Proxmark3 `armsrc/iclass.c` (RF + command layer), holiman/loclass `ikeys.c` (cipher +
  key diversification) — GPL.
- Garcia et al., *Dismantling iClass and iClass Elite* (protocol + cipher, authoritative).
