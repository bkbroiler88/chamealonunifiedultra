# PicoPass / iCLASS tag emulation — port plan (increment)

Concrete increment plan for emulating a **PicoPass / iCLASS** tag on the Chameleon
Ultra and capturing a reader's `CHECK` MAC for the **loclass** key-recovery attack.
Turns the handoff spec [`../PICOPASS_EMULATION_SCOPE.md`](../PICOPASS_EMULATION_SCOPE.md)
into a grounded, staged plan against the **current** tree, which has moved on since
that spec was written (2026-12-27).

> **Status:** not started. This is the plan; no code yet.
> **Scope/use:** authorized security research on readers/credentials you own or may
> test. The MAC-capture path handles reader key-derived material — it stays behind
> its own build flag, off by default.

---

## 0. What changed since the handoff spec (reuse now available)

The spec predates three things that make this materially smaller than "from scratch":

1. **NFC-V tag emulation is HW-VERIFIED.** `nfcv_radio.c` (NFCT load-mod) + `nfc_15.c`
   emulate a SLIX tag and a Flipper reads it back (commit `0a4c5ccf`/`f08111e7`). The
   card→reader TX path and the reader→card decode (`nfcv_session_handle`) are **proven
   on real hardware** — iCLASS shares this PHY, so the radio substrate already works.
2. **The iCLASS crypto is already in-tree** (from the reader port, commit `a62e01b6`):
   - `rfid/reader/hf/iclass_crypto.c/.h` — `iclass_diversify_key(csn[8], master[8],
     div[8])` + `iclass_mac(cc_nr[12], div[8], mac[4])`, loclass-verbatim, **13/13 KATs**.
   - `rfid/iso15693/iclass_crc.c/.h` — `iclass_crc16` / `_append` / `_check`.
   These give the emulator everything to **verify** a reader's `CHECK` MAC (recompute it
   from the captured `cc||nr` and a known div key) and to **return a valid card MAC** so
   the reader believes auth succeeded — without writing a byte of new crypto.
3. **A 15693 sniffer was lifted** (`rfid/iso15693/sniff_decode.c`) — a working model for
   reader-symbol recovery and a reference for Tier A, though Tier A rides the simpler
   `nfcv_session_handle` hook, not the passive sniffer.

So the net-new work is the **iCLASS command state machine + anticollision + the capture
plumbing**, not the radio or the crypto.

---

## 1. Architecture — a new `product` behind `nfcv_session_handle`

Follow the repo's "radio-independent iso15693 stack" pattern exactly as SLIX does:

```
reader RF ── nfcv_radio.c ──▶ iso15693_frame_t ──▶ nfcv_session_handle(frame, reply)
                                                        │  (session.c dispatch)
                                                        ├─ standard/slix/memory  (existing)
                                                        └─ picopass_t             (NEW)
                                                               picopass.c parses the iCLASS
                                                               command, fills nfcv_reply_t,
                                                               and (on CHECK) captures the MAC
```

- **Do not touch `nfcv_radio.c`** beyond at most one capture hook (Tier A). All new logic
  lives in new files + a thin dispatch arm in `session.c`. This keeps merge surface tiny
  and the proven radio path untouched (the standing radio-edit rule).
- The active slot's tag type selects the product: when it is `TAG_TYPE_PICOPASS`,
  `nfcv_session_handle` routes frames to the PicoPass product instead of SLIX/standard.

---

## 2. Increments

### Increment 0 — reader-frame capture (Tier A, de-risks everything)
Proves we can see + log the reader's frames on the 15693 path before any PicoPass logic.
- `rfid/iso15693/capture.c/.h` — a small ring of packed `{len, bytes[], crc_ok, t_us}`
  (e.g. 32 entries). One armed-flag check on the hot path when disarmed.
- One hook in `nfcv_session_handle` (or `nfcv_radio`'s frame-ready point) to push the
  decoded reader frame when armed.
- `DATA_CMD_HF15_FRAME_CAPTURE` (**2313**, arm/stop) + `DATA_CMD_HF15_FRAME_READ`
  (**2318**, offset/count → packed frames).
- Host CLI `software/script/hf15_capture.py` (clone `smoke_hf15.py` framing).
- **Acceptance:** with the existing SLIX slot emulated and a Flipper NFC-read running,
  the dump shows the reader's Inventory / Get-System-Info / Read-Block frames. This is
  also a genuinely useful 15693 logic-analyzer (the RC522 `logic_analyzer.c` is 14A-only).

### Increment 1 — PicoPass product + anticollision + read
- `TAG_TYPE_PICOPASS = 1502` in `tag_base_type.h` (1500/1501 are SLIX_L/SLIX); add it to
  the `TAG_SPECIFIC_TYPE_HF_VALUES` list (line ~169) — the same gate SLIX needed, else a
  slot can't be set to it.
- `rfid/iso15693/picopass.c/.h` — `picopass_t` product + command parse/reply for
  `ACTALL`, `IDENTIFY`/anticoll (return CSN), `SELECT(CSN)` (CSN+config), `READCHECK`
  (e-purse / CC), `READ` (blocks). **Opcodes/framing verbatim from Proxmark `armsrc/
  iclass.c` + `iclass_cmd.h`** — the reader port already confirmed the reader side of
  these (ACTALL 0x0A, IDENTIFY 0x0C, SELECT 0x81, READCHECK 0x88/0x18, CHECK 0x05,
  READ 0x0C|blk), so the byte contract is known, not guessed.
- Slot data: CSN + config + e-purse + app blocks. Provision it like the HF15 image path —
  add `DATA_CMD_HF15_PICOPASS_GET_IMAGE`/`SET_IMAGE` (**4302 / 4303**, mirroring HF15
  4300/4301), and drive it from an extended `smoke_hf15_emul.py`.
- **Acceptance:** a Flipper/real reader runs Inventory→Select→Read against the emulated
  tag and reads back the provisioned CSN + blocks.

### Increment 2 — CHECK-MAC capture → loclass (the actual unlock)
- On a `CHECK` frame (`NR[4] || MAC[4]`), record `{ csn[8], cc[8] (e-purse), nr[4],
  mac[4] }` into a dedicated ring. Optionally recompute the expected card MAC with the
  in-tree `iclass_mac()` + `iclass_diversify_key()` and return it so the reader continues.
- `DATA_CMD_HF15_PICOPASS_MAC_READ` (**2319**) → stream captured tuples.
- **Chosen-CSN control:** set the emulated CSN between sessions by writing a new PicoPass
  image (`SET_IMAGE` 4303), so the host can walk the CSN set loclass needs — no extra cmd.
- Host CLI exports tuples in **Proxmark3 loclass record format** (8-byte CSN + 8-byte MAC
  per record); confirm against the solver that will consume them.
- **Acceptance:** a PicoPass-read against the emulated tag yields `CHECK` MACs over USB;
  walking the loclass CSN set produces a dataset the solver accepts and, on a known-key
  test reader, recovers `Kcus`.

For loclass, **only the handshake through `CHECK` is required** — full READ/app emulation
(Increment 1's read) is convenience, not a prerequisite. Scope to the handshake first.

---

## 3. New surface (concrete)

| kind | item | value / file |
|---|---|---|
| tag type | `TAG_TYPE_PICOPASS` | 1502 (+ add to `TAG_SPECIFIC_TYPE_HF_VALUES`) |
| cmd | `DATA_CMD_HF15_FRAME_CAPTURE` | 2313 |
| cmd | `DATA_CMD_HF15_FRAME_READ` | 2318 |
| cmd | `DATA_CMD_HF15_PICOPASS_MAC_READ` | 2319 |
| cmd | `DATA_CMD_HF15_PICOPASS_GET_IMAGE` / `SET_IMAGE` | 4302 / 4303 |
| files | reader-frame ring | `rfid/iso15693/capture.c/.h` |
| files | PicoPass product | `rfid/iso15693/picopass.c/.h` |
| reuse | NFCT load-mod + decode | `nfcv_radio.c`, `nfc_15.c` (SLIX-proven) |
| reuse | dispatch seam | `nfcv_session_handle` in `session.c` |
| reuse | MAC verify/forge | `iclass_crypto.c` (`iclass_mac`, `iclass_diversify_key`) |
| reuse | frame CRC | `iclass_crc.c` |
| host | CLIs | `hf15_capture.py`, extend `smoke_hf15_emul.py` |

All behind a new Makefile flag **`ENABLE_PICOPASS_EMU`** (requires `ENABLE_HF15` for the
NFC-V substrate), default 0. Register the new IDs by editing `data_cmd.h` + the
`registry_gen.py` overlay, then regenerating `COMMAND_ID_REGISTRY.*` (`--check` clean).

---

## 4. Flash / RAM budget — this needs its own profile

The whole-stack DFU is **at the flash ceiling (~24 B free)**. `ENABLE_PICOPASS_EMU`
therefore **cannot** coexist with the full card stack — it is a **profile-select** like
`ENABLE_HF_SNIFF_LIVE`: build it with `ENABLE_HF15=1 ENABLE_PICOPASS_EMU=1` and drop
features that the flash won't hold alongside it (e.g. iCLASS reader + ST25TB tear-off).
Keep every addition behind `#if CONFIG_ENABLE_PICOPASS_EMU` so the default and whole-stack
builds stay byte-identical. The capture rings are modest (≲2 KB) — RAM is not the
constraint here; flash is.

---

## 5. Risks (ranked)

1. **Frame-delay-time (FDT) timing — the single biggest unknown.** iCLASS shares the
   ISO15693 PHY (`nfcv_radio` drives reader→card ASK/PPM + card→reader load-mod
   subcarrier, SLIX replies already work), but iCLASS `SELECT`/`READCHECK`/`CHECK` have
   specific reply windows. Confirm `iso15693/timing.h` + `waveform.h` meet them. Validate
   with a **Flipper first**, then a real reader. This can only be settled on hardware.
2. **Anticollision differs from vanilla 15693 inventory.** Implement CSN anticoll per
   Proxmark `iclass.c`; do **not** reuse the SLIX inventory path blindly.
3. **Partial-handshake sufficiency.** loclass only needs the reader to reach `CHECK`, so
   Increment 2 can land before full READ/app emulation is perfect.

---

## 6. References
- Proxmark3 `armsrc/iclass.c`, `iclass_cmd.h`, `client/src/loclass/` (protocol + canonical
  solver + record format). The reader port already drew ACTALL/IDENTIFY/SELECT/READ/CHECK
  framing from here and validated the CRC against Proxmark vectors.
- Garcia, de Koning Gans, Verdult — *Dismantling iClass and iClass Elite* (2012).
- In-tree: [`PICOPASS_PORT_PLAN.md`](PICOPASS_PORT_PLAN.md) + [`PICOPASS_FSK_DERISK.md`](PICOPASS_FSK_DERISK.md)
  (reader side), and the handoff [`../PICOPASS_EMULATION_SCOPE.md`](../PICOPASS_EMULATION_SCOPE.md).
