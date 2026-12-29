# Scope: PicoPass / iCLASS tag emulation + reader-MAC capture (loclass)

**Target repo:** `chameleon-unified` (this repo). **Platform:** Chameleon Ultra (nRF52840).
**Status:** not started — this is a handoff spec, grounded in the current tree.
**Author of spec:** paired agent on the HaleHound/CYD side (2026-12-27).

---

## 0. Why the Chameleon and not the CYD

The sibling effort tried to do iCLASS card emulation on a CYD + **ST25R3916**. It is
**electrically dead there**: emulation requires receiving the reader's ISO15693 VCD
commands, and across a full investigation the demodulated reader signal never reaches
any ESP32-readable pin (MISO/GPIO19, IRQ/GPIO39, GPIO25-via-jumper, and STREAM-mode
FIFO were all flat; the ST25R3916 has no HW 15693 listener mode). The reader's `CHECK`
command — which carries the reader MAC we need — would never be received.

The Chameleon is the right platform because its **`nfcv_radio.c` runs on the nRF52's
own NFC front end** and already **receives and decodes** ISO15693 reader frames into
`iso15693_frame_t` (see §2). That decode capability is exactly what the CYD lacks. So
iCLASS emulation is Chameleon work, and it overlaps the firmware-unification effort —
hence this handoff.

---

## 1. Goal

Make the Chameleon emulate a **PicoPass / iCLASS** tag well enough that a real iCLASS
reader (or a Flipper in PicoPass mode) runs the authentication handshake, then **capture
the reader's `CHECK` MAC** together with the active **CSN** and the card **e-purse (CC)**
it was computed against. Collecting these tuples across a set of **chosen CSNs** yields a
dataset the **loclass** solver inverts to recover the reader's custom key `Kcus`
(Garcia/de Koning Gans/Verdult, *Dismantling iClass*, 2012).

Two deliverable tiers:

- **Tier A — "see the reader" (small):** log every decoded ISO15693 reader frame from
  `nfcv_radio`/`nfcv_session_handle` into a ring buffer and expose it over a new
  `DATA_CMD`, drivable headless. This is the analog of a logic analyzer for the 15693
  path (the actual RC522 logic analyzer in `logic_analyzer.c` is 14443-only and is blind
  to 15693 — do **not** use it for this). Proves capture end-to-end and is the scaffold
  for Tier B.
- **Tier B — PicoPass emulation + MAC capture (the real unlock):** add a PicoPass
  "product" + command layer, chosen-CSN control, and `CHECK`-MAC capture → loclass.

---

## 2. What already exists (ground truth — read these first)

**RF / framing layer**
- `firmware/application/src/rfid/nfctag/hf/nfcv_radio.c`
  - Soft NFC-V radio on the nRF52 NFC peripheral. Demodulates reader → fills
    `iso15693_frame_t frame` → calls `nfcv_session_handle(&frame, &response)`
    (~line 293), TX of `response` via `nfcv_waveform_segment`. Field-loss →
    `nfcv_session_field_lost()`. `nfcv_radio_start()` / `nfcv_radio_poll()`.
- `rfid/iso15693/frame.h` — `iso15693_frame_t { uint8_t bytes[64]; uint16_t byte_count;
  bool crc_ok, high_data_rate, single_subcarrier; }`; CRC16 helpers; UID wire/display
  helpers; inventory-mask match.
- `rfid/iso15693/timing.h`, `ppm.h`, `waveform.h` — reader PPM decode + card response
  waveform/rate. **Verify these cover iCLASS bit timing** (see §5 risks).
- `rfid/iso15693/sniff_decode.c/.h` — a full passive 15693 reader+tag sniffer
  (`nfcv_sniff_reader_feed`, I/Q tag decode). Reusable infra for Tier A, and a model for
  how reader symbols are recovered.

**Session / product model (the seam to extend)**
- `rfid/iso15693/session.c` + `session.h` — `nfcv_session_handle(const iso15693_frame_t*,
  nfcv_reply_t*)` is where **every decoded reader command arrives**. Product model is a
  struct of `{ nfcv_mem_t memory; nfcv_std_t standard; slix_t slix; }`. **Add a PicoPass
  product in parallel** (`picopass_t`) and dispatch to it when the slot tag type is
  PicoPass.
- `rfid/iso15693/standard.c`, `slix.c`, `memory.c` — reference for how a product parses a
  command frame and fills a reply. Mirror this structure for PicoPass.
- `rfid/iso15693/reply.h` — `nfcv_reply_t` response container.

**Slot / tag-type plumbing**
- `rfid/nfctag/tag_base_type.h` — tag-type enum (`TAG_TYPE_SLIX_L = 1500`, `TAG_TYPE_SLIX`
  = 1501). **Add `TAG_TYPE_PICOPASS` here** (pick a free ID; coordinate with §4).
- Slot setup over USB today: `SET_SLOT_TAG_TYPE`, `SET_SLOT_DATA_DEFAULT`,
  `SET_SLOT_ENABLE`, `SET_ACTIVE_SLOT`, `SLOT_DATA_CONFIG_SAVE`, then
  `CHANGE_DEVICE_MODE 0x00` (tag). See `software/script/smoke_hf15_emul.py` for the exact
  sequence to extend for a PicoPass slot.

**Host transport / CLI patterns to reuse**
- `software/script/smoke_hf15.py` — minimal pyserial SOF/LRC frame+xchg (copy this for a
  new CLI; no heavy imports).
- `software/script/logic_cli.py` — headless CLI the HaleHound agent added (ARM/READ/STOP
  for the RC522 logic analyzer). Same structure works for a 15693 reader-frame / MAC
  dump CLI.
- `software/script/chameleon_enum.py`, `chameleon_cmd.py` — command IDs + host API.

**Command-ID registry (critical coordination point — see §4)**
- `docs/unified/COMMAND_ID_REGISTRY.json` (source of truth) + `.md` (generated view).
- `data_cmd.h` existing 15693 block: `DATA_CMD_HF15_* = 2300..2314` (e.g.
  `HF15_RAW = 2314`). Sniff precedent: `DATA_CMD_HF14A_SNIFF = 2020`, `LF_SNIFF = 3031`.

**Not useful here (avoid):** `logic_analyzer.c` + `cli_hw_logic.py` — RC522/14443 only;
confirmed blind to the 15693 path on real HW.

---

## 3. Work breakdown

### Tier A — reader-frame capture on the 15693 path
1. Add a small ring buffer (e.g. 32 × `iso15693_frame_t` or packed `len+bytes`) in a new
   `rfid/iso15693/capture.c/.h`.
2. From `nfcv_radio`/`nfcv_session_handle`, push each received reader frame
   (`frame.bytes[0..byte_count]`, `crc_ok`, timestamp from TIMER) into the ring when
   capture is armed. One flag check when disarmed (mirror `logic_hook` idle cost).
3. New `DATA_CMD_HF15_FRAME_CAPTURE` (arm/stop) + `DATA_CMD_HF15_FRAME_READ`
   (offset/count → packed frames). Register per §4.
4. Host CLI `hf15_capture.py` (clone `smoke_hf15.py` framing): arm, let the reader run,
   read out, print decoded frames. **Acceptance:** with the current SLIX slot emulated
   and a Flipper NFC read, the dump shows the reader's Inventory / Get-System-Info /
   Read-Block commands.

### Tier B — PicoPass product + command layer + MAC capture
5. `TAG_TYPE_PICOPASS` in `tag_base_type.h`; slot-data default (CSN + config + e-purse +
   app areas). Extend `smoke_hf15_emul.py` (or a new helper) to provision a PicoPass slot.
6. `rfid/iso15693/picopass.c/.h` — parse the iCLASS command set and build replies. At
   minimum: `ACTALL`, `IDENTIFY`/anticoll (return CSN), `SELECT(CSN)` (return CSN+config),
   `READCHECK` (return e-purse / CC), `READ` (return blocks), and crucially `CHECK`
   (NR[4]+MAC[4]). Dispatch from `nfcv_session_handle` when the product is PicoPass.
   **Verify opcodes/framing against Proxmark3 `armsrc/iclass.c` + `iclass_cmd.h`** — do not
   guess bytes.
7. **MAC capture:** when a `CHECK` frame arrives, record a tuple
   `{ csn[8], cc[8] (e-purse), nr[4], mac[4] }` into the Tier-A ring (or a dedicated one).
   Optionally also return the card MAC so the reader believes auth succeeded and continues.
8. **Chosen-CSN control:** a command to set the emulated CSN (and fixed e-purse) between
   sessions, so the host can walk the CSN set loclass needs. Either reuse slot-data write
   or add `DATA_CMD_HF15_PICOPASS_SET_CSN`.
9. New `DATA_CMD_HF15_PICOPASS_MAC_READ` → stream captured tuples. Host CLI exports them
   in **Proxmark3 loclass record format** (8-byte CSN + 8-byte MAC per record; confirm
   against the solver you intend to feed — no loclass solver source was found in the CYD
   repo, so treat the Proxmark format as the contract).
10. **Acceptance:** a Flipper/real reader PicoPass-Read against the emulated tag yields
    captured `CHECK` MACs over USB; walking the loclass CSN set produces a dataset the
    solver accepts and, on a known-key test reader, recovers `Kcus`.

---

## 4. Coordination with the unification work (do not skip)

- **Command IDs are GENERATED.** `COMMAND_ID_REGISTRY.md` is `do-not-hand-edit`;
  `COMMAND_ID_REGISTRY.json` is source of truth, regenerated with
  `python -I docs/unified/tools/registry_gen.py`. Add new `DATA_CMD_*` symbols in
  `data_cmd.h` using **free IDs in the HF15 neighborhood (23xx)**, then regenerate the
  registry and commit the regenerated files. nieldk's numbering is authoritative; cuu
  commands fold into free space — check the renumber/dropped tables before claiming an ID.
- **tag_base_type.h** is shared; a new tag type must not collide with the unification
  branch's additions. Agree the PicoPass tag-type value with the unification agent.
- Keep the change **isolated**: new `capture.*` and `picopass.*` files + a thin dispatch
  in `nfcv_session_handle` + enum/registry entries. Avoid touching `nfcv_radio.c` beyond a
  single capture hook, to minimize merge conflict with unification.
- The repo's stated direction ("radio-independent iso15693 stack") aligns with adding
  PicoPass as another `product` behind `nfcv_session_handle` — follow that pattern rather
  than special-casing in the radio layer.

---

## 5. Feasibility risks (flag these early)

- **Timing.** iCLASS shares the ISO15693 PHY the `nfcv_radio` already drives (reader→card
  ASK/PPM; card→reader load-mod subcarrier), and SLIX responses already work — so the TX
  path exists. But iCLASS uses specific bit rate / frame-delay-time windows; confirm
  `timing.h`/`waveform.h` meet the reader's FDT for `SELECT`/`READCHECK`/`CHECK` replies.
  This is the single biggest unknown. Validate with a Flipper first, then a real reader.
- **Anticollision / CSN.** iCLASS anticollision differs from vanilla 15693 inventory;
  implement per Proxmark `iclass.c`, don't reuse the SLIX inventory path blindly.
- **Partial-handshake sufficiency.** loclass only needs the reader to reach `CHECK`; you
  may not need full READ/app emulation. Scope to the handshake first.

---

## 6. References
- Proxmark3: `armsrc/iclass.c`, `iclass_cmd.h`, and `client/src/loclass/` (protocol +
  the canonical solver and record format).
- Garcia, de Koning Gans, Verdult — *Dismantling iClass and iClass Elite* (2012): the
  key-diversification weakness loclass exploits.
- SecLabz / ChameleonUnleashed `iso15693/` + SEOS-emulation fork (not in this tree) — the
  closest existing portable iCLASS/SEOS stack to port from; fetch separately.

---

## 7. Note on use
iCLASS key recovery (loclass) and reader-MAC capture are for **authorized security
research on readers/credentials you own or are permitted to test**. The capture path
handles reader key-derived MAC material; keep it out of default builds behind a config
flag if the unification build ships to others.
