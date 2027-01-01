# chameleon-unified

One ChameleonUltra firmware source tree that merges three GPL-3.0 lineages, with a
single canonical command-ID map. The whole HF/LF **card** stack fits live in one
image; only the radio-attack suite (a deliberate scope cut) and the embedded
FLASHER self-updater are traded off against the nRF52840 flash ceiling.

- **Trunk / base:** [`nieldk/ChameleonUltra`](https://github.com/nieldk/ChameleonUltra)
  ("Phreakbyte"), `origin`. Chosen as trunk because it carries the hardest-to-
  replicate infrastructure: the open GDB-over-USB composite bootloader, the
  standalone host-less framework (CMD 7000-range), ESB/Logitech + Zigbee/802.15.4
  radio attacks, Hitag2, eMRTD, DESFire reader, MFPlus, U2F, logic analyzer.
- **Ported in:** [`SecLabz/ChameleonUnleashed`](https://github.com/SecLabz/ChameleonUnleashed)
  ("cuu"), remote `cuu`. Its HF stack is the point of the merge: ISO15693 / NFC-V
  (which nieldk lacks entirely), fuller ST25TB (block r/w + **tear-off**), live
  HF14A/HF15 sniffing, and deep MIFARE Classic autopwn.
- **Ancestor / cherry-pick source:** [`RfidResearchGroup/ChameleonUltra`](https://github.com/RfidResearchGroup/ChameleonUltra)
  (upstream RRG), remote `upstream`.

Merge direction is **cuu → nieldk** (port cuu's modular HF stack onto nieldk's
trunk), the direction nieldk already proved by lifting cuu's RC522-SDR Type-B
reader.

## Remotes

```
origin    https://github.com/nieldk/ChameleonUltra.git          (trunk / base)
upstream  https://github.com/RfidResearchGroup/ChameleonUltra.git (ancestor)
cuu       https://github.com/SecLabz/ChameleonUnleashed.git       (HF stack source)
```

Current trunk HEAD: nieldk `v2.8.1-89-g3281ef04`. cuu tracked at `cuu/main` =
`v2.2.0` (`5e6d0e7c`). This is now a third-order GPL-3.0 fork — keep the remotes
for cherry-picking upstream/cuu fixes and for future rebases.

> **Untrusted-fork hygiene:** read/grep cloned fork code and build it deliberately;
> do **not** run fork helper scripts blindly.

## The keystone: canonical command-ID registry

`nieldk`'s numbering is **authoritative**. cuu is *not* wire-compatible with nieldk
beyond the shared RRG trunk — the two forks collide on the `2023-2042` range
(cuu MF1/NFCA/Type2 vs nieldk HF14B/eMRTD), on `1043`, and on `3033`, and even
their one nominal overlap (`HF14B_SCAN`) differs (nieldk 2024 vs cuu 2304). So cuu
commands are folded into **free** nieldk ID space, and the 8 genuine colliders are
renumbered.

- **Source of truth:** [`COMMAND_ID_REGISTRY.json`](COMMAND_ID_REGISTRY.json)
- **Human map:** [`COMMAND_ID_REGISTRY.md`](COMMAND_ID_REGISTRY.md)
- **Generator / validator:** [`tools/registry_gen.py`](tools/registry_gen.py)
  (stdlib only). Parses the real `data_cmd.h` of both forks, applies the curated
  renumber/drop/profile overlay, and emits the registry. Run `--check` in CI to
  fail on any true ID collision.

Regenerate / validate:

```powershell
# cuu header is read straight from the cuu remote:
git show cuu/main:firmware/application/src/data_cmd.h > $env:TEMP\cuu_data_cmd.h
python -I docs/unified/tools/registry_gen.py `
  --nieldk firmware/application/src/data_cmd.h `
  --cuu $env:TEMP\cuu_data_cmd.h `
  --outdir docs/unified
```

### Renumbers (cuu → unified)

| cuu symbol | cuu ID | unified ID | reason (nieldk occupant) |
|---|---|---|---|
| `SLOT_SNAPSHOT` | 1043 | **1070** | GET_BATTERY_INFO_EX |
| `MF1_COLLECT_OBSERVATIONS` | 2023 | **2045** | HF14A_PASSIVE_RECV |
| `MF1_CAPTURE_SESSION` | 2026 | **2046** | HF14B_CTS_DUMP |
| `MF1_READ_SECTOR` | 2027 | **2047** | HF14B_4_READER_APDU |
| `MF1_DARKSIDE_STEP` | 2029 | **2048** | HF14B_4_EMRTD_BAC |
| `NFCA_WRITE_USER_UNIT` | 2030 | **2049** | HF14B_4_EMRTD_PACE |
| `MF1_MAGIC_PROBE` | 2032 | **2050** | HF14B_4_EMRTD_SM |
| `LF_T55XX` | 3033 | **3049** | LF_SEARCH |

Dropped: cuu `HF14B_SCAN` (2304) — nieldk's `HF14B_SCAN` (2024) is canonical.
Superseded: cuu `ST25TB_GET/SET_SLOT_IMAGE` (4310/4311) — nieldk's
`ST25TB_SET/GET_EMU_DATA` (4053/4054) is canonical.

## Build profiles

The whole HF/LF **card** stack fits live in one image — proven by the whole-stack
build `ENABLE_HF15=1 ENABLE_ICLASS=1 ENABLE_ST25TB_EMULATE=1`: **text 570792 ·
data 912 · bss 188032 → 571704 / 577536 B app region = ~5.8 KB free, links clean**.
Adding the ST25TB RF-TX writers (`ENABLE_ST25TB_BLOCK=1 ENABLE_ST25TB_TEAROFF=1`)
still fits: **text 575864 → 576776 / 577536 B = ~760 B free** — that is the flash
ceiling, so any further card feature would need the shared-helper / SD-stream
reclaim before it lands.
What the flash ceiling forces off is **not** card features but the `STANDALONE_*`
radio-attack suite (ESB/Logitech, Zigbee/802.15.4, mouse-inject, promiscuous-RX —
a deliberate scope cut) and the ~21 KB embedded FLASHER self-updater (redundant on
a WebSerial-DFU device; `ENABLE_ICLASS=1` implies `FLASHER=0`). The remaining
`ENABLE_*/STANDALONE_*` knobs map to `Makefile` flags → `-DCONFIG_*` with
conditional `SRC_FILES`. See the profile table in
[`COMMAND_ID_REGISTRY.md`](COMMAND_ID_REGISTRY.md).

## Status

| milestone | state |
|---|---|
| repo forked from nieldk, `upstream`+`cuu` remotes set + fetched | **done** |
| canonical command-ID registry (JSON+MD+validator), renumbers documented | **done** |
| ST25TB reconciled (IDs reserved, provenance, port plan) | **done** — see [`ST25TB_RECONCILIATION.md`](ST25TB_RECONCILIATION.md) |
| HF15 / ISO15693 port plan | **done** (planned) — see [`HF15_PORT_PLAN.md`](HF15_PORT_PLAN.md) |
| nRF toolchain + clean trunk compile | **done** — builds clean in WSL |
| **whole HF/LF card stack in ONE image** | **done — links clean, ~5.8 KB free** — `ENABLE_HF15=1 ENABLE_ICLASS=1 ENABLE_ST25TB_EMULATE=1`: text 570792 · data 912 · bss 188032 → 571704 / 577536 B. HF15 (read/write/emulate/SLIX-unlock) + iCLASS (read/auth/Wiegand) + MF1 + autopwn + magic-write + Type-2 + DESFire + MFPlus + eMRTD + ST25TA + ST25TB (read+emulate) + SEOS + all LF, with attack radios + FLASHER off |
| MF1 AutoPwn native ports | **6 landed** — READ_SECTOR, INSPECT, MAGIC_PROBE, UID_SET, TRAILER_SET, BLOCK0_SET (+5.9 KB flash / 0 RAM) |
| MF1 reads HW-verified | **done** — READ_SECTOR + INSPECT on a clone Ultra (acdf9d8) vs a Flipper-emulated MFC-1K |
| MF1 HW-verified (real card) | **5/6** — on a real MFC-1K fob: READ_SECTOR (all 16 sectors), INSPECT, TRAILER_SET (real write+restore). On a gen1 magic card (whole-stack build `g711817f`, 2026-12-30, clone COM9): **MAGIC_PROBE first positive on real magic HW** (mask `0x2801` = gen1a + GDM_20 + GDM_ZUID); **UID_SET real gen1a-backdoor write verified both ways** (CAFEF00D↔DEADBEEF, firmware read-back + independent re-scan). **BLOCK0_SET** write path still pending a *plain* gen1a card: this card trips the verbatim-cuu pure-gen1a/gen2 gate, so a check-only run returned `CMD_ERR` (`0x75`) at the gate with **no write** — the safe-refusal path is verified, the write path is not |
| Type-2 (NTAG/Ultralight) ports | **2 ported** — TYPE2_READ (type2_commands.c module) + TYPE2_AUTH_READ (carved type2_auth.c), +1.4 KB flash / 0 RAM. **TYPE2_READ HW-verified** on the clone (fc08f281) vs a real NTAG215: GET_VERSION, READ (UID/lock/CC/NDEF pages), 32-byte SIGNATURE all correct; CHECK_TEARING cleanly surfaces the tag NAK. TYPE2_AUTH_READ needs a password-protected tag to exercise |
| Remaining non-RF cuu ports | **3 landed, compile-clean** — MF1_UID_SPECIAL (2041, carved mf1_uid.c module), NFCA_WRITE_USER_UNIT (2030→2049) + MF1_MAINTENANCE (2039), both carved into mf1_magic_write.c reusing its guards + the exposed type2_auth helpers + a new `pcd_14a_reader_magic_unlock()` primitive. +5.3 KB flash / 0 RAM. Write modes DESTRUCTIVE + HW-unverified |
| HF15 / NFC-V reader | **Read family HW-VERIFIED** behind `ENABLE_HF15`. Lifted cuu's iso15693 protocol layer + codec; added cuu's `nfcv_tx` level-emitter + an NFC-V capture (longer DMA guard, NFC-V I/Q buffer layout) to nieldk's `nfcb_reader.c` (NFC-B path untouched); `nfcv_glue.c` `hf_radio_exchange` + ported `nfcv_reader.c` (read family). +3.1 KB flash / +16 B RAM when enabled, 0 when off (default). HW: on the clone (b2ee7e6) vs a Flipper-emulated ISO15693 tag, the full read family is CRC-valid and matches the emulated tag byte-for-byte: INVENTORY (UID E0040102030405 06 + DSFID), GET_SYSTEM_INFO (DSFID/AFI/8 blocks x 4), READ_BLOCK, SECURITY, DUMP (all 8 blocks 00112233..1C1D1E1F, result=complete, unlocked), and RAW (raw inventory frame -> 12-byte reply). First net-new NFC-V capability (nieldk had none) proven on hardware. **NFC-V tag emulation HW-VERIFIED:** TAG_TYPE_SLIX_L/SLIX via cuu's nfcv_radio NFCT load-mod + nfc_15 handler, routed in tag_emulation.c's sense_switch parallel to 14A/ST25TB; +5.5 KB flash. The clone emulated a SLIX tag (slot set via SET_SLOT_TAG_TYPE) and a Flipper in NFC Read mode read it back with the matching UID. Default build (HF15 off) byte-identical (zero regression). So HF15 is complete on both sides (read + emulate). **WRITE/SLIX reader cmds now ported** (host-built, HW-gated): `HF15_WRITE_BLOCK` (2303 — guarded WRITE SINGLE BLOCK: GET_SYSTEM_INFO geometry + read-security lock/no-op check + write + read-back verify) and `HF15_UNLOCK_PRIVACY` (2304 — SLIX GET_RANDOM→SET_PASSWORD, password XOR'd against the random reply), both ported verbatim from cuu `nfcv_reader.c` reusing in-tree helpers, +952 B flash / 0 RAM. On-tag write/unlock is HW-gated (needs a writable NFC-V / SLIX tag). **`SLIX_PRIVACY_SCAN` (2312)** ported — thin unlock-then-inventory over the existing reader (host drives the brute loop), +0.2 KB; and **`HF15_GET/SET_IMAGE` (4300/4301)** ported — runtime NFC-V slot-image read/swap, re-adds `nfc_tag_15_image_command` to `nfc_15.c`, +0.6 KB; both compile-only / HW-unverified. **`HF15_SNIFF_LIVE` (2037) STAGED but INCOMPLETE** — the full cuu sniff chain (rc522_raw/rc522_tx/rf_workspace/sniff_decode/nfcv_sniff/hf_sniff) is lifted + wired behind `ENABLE_HF_SNIFF_LIVE` (handler, dispatch, main-loop poll, dispatcher stop-hook) but does **not build**: the ~48 KB NFC-V capture workspace needs reconciling cuu's `rf_workspace` shared-RAM union against nieldk's buffers (~38 KB free), a HW-gated sub-project — a Makefile `$(error)` guards the flag. Default build byte-identical throughout. |
| Picopass / iCLASS reader — Increment 1 (CSN read) | **built, compile-clean, HW-UNVERIFIED** behind `ENABLE_ICLASS` (requires `ENABLE_HF15`). `DATA_CMD_ICLASS_READ_CSN=2315`: ACTALL→IDENTIFY→SELECT→READ-blk0 over the shared HF15 RC522-SDR transport (reader→card = ISO15693 1-of-4 PPM `nfcv_reader_encode`; card→reader = single-subcarrier fc/32, decoded by the new behavior-preserving `nfcv_reader_decode_iq_crc` with the iCLASS CRC). New `rfid/iso15693/iclass_crc.c` (validated vs real Proxmark vectors) + `rfid/reader/hf/iclass_reader.c`; frames verbatim from Proxmark `iclass.c`. `ENABLE_ICLASS=1 ENABLE_HF15=1` builds clean (text 572604, +624 B over HF15 reader+emul / 0 RAM); **default build byte-identical (text 558492, zero regression)**; registry 302 entries `--check` clean; host enum + `smoke_iclass.py`. HW-GATE (first flash step): confirm a real/emulated legacy iCLASS card answers single-subcarrier across the sequence + the no-CRC SELECT framing |
| Picopass / iCLASS reader — Increment 3 (crypto + authenticated READ) | **host-validated, HW-UNVERIFIED** behind `ENABLE_ICLASS`. Ported the loclass/Proxmark key-diversification + reader-MAC crypto (`iclass_crypto.c` over `ulc_3des.c`'s DES-ECB) and wired `DATA_CMD_ICLASS_AUTH_READ=2316`: SELECT→e-purse READCHECK→`div_key=hash0(DES(CSN,master))`→`doMAC(cc_nr,div_key)`→CHECK→READ. **13/13 crypto KATs pass vs published loclass vectors** (DES `D6AD3CA619659E6B`, 9× hash0, reader MAC `1D49C9DA`, 2 diversification rows); CRC + frame LRC host-validated. `--gc-sections` keeps the crypto out of flash until auth is actually called. Builds clean; default build byte-identical (zero regression). HW-GATE: needs a legacy iCLASS card |
| iCLASS Wiegand (PACS) decode | **host-validated** behind `ENABLE_ICLASS`. `DATA_CMD_ICLASS_DECODE_WIEGAND=2317` — pure compute: block-7 → Wiegand bitstream (strip leading zeros to the sentinel `1`, drop it on known credential lengths) → in-tree `wiegand.c unpack()` (40+ HID formats, parity-checked). Ported from Proxmark `cmdhficlass.c iclass_decode_credentials()`. Host KAT recovers FC/CN for H10301/H10306/C1K35S/SIE36/H10304 + passes non-sentinel data through. +544 B flash / 0 RAM |
| Picopass / iCLASS reader — FSK de-risk spike | **done (GO)** — see [`PICOPASS_FSK_DERISK.md`](PICOPASS_FSK_DERISK.md). The port plan's "new FSK demodulator is the blocker" premise was wrong: legacy iCLASS replies single-subcarrier fc/32 (SOF 0x1D/EOF 0xB8), already decoded by the HF15 `nfcv_reader_codec`, and the reader selects single vs dual(FSK) subcarrier via request flag bit 0. FSK is now a contingency port, not a blocker. Host-validated (no flash): CRC-16/ICLASS ported (poly 0x1021/init 0x4807, 3 independent impls agree, residue 0, `check("123456789")=0x5D04`) + single-subcarrier framing round-trip, `./spike` ALL PASS (`port-staging/picopass-fsk-spike/`, commit bb2a64bf). Reader port re-scoped to a command-layer+CRC+timing port on proven transport; Increment 1 (CSN read) is the first HW-gated step |
| Entangled MF1 family | **MF1_BATCH (2042) only — reimplemented natively, HW-verified** (batched key-check / sector-read over one held RF field, on auth_key_use_522_hw + MF1_READ_SECTOR; no classic_batch.c / nfca_session / mux). +432 B flash / 0 RAM. HW test on the clone (df1469bb) vs the blue MFC-1K fob: mode-0 key-check reports per-entry KEY OK / AUTH FAIL and continues past a failed auth; mode-1 sector-read matches the per-command READ_SECTOR output byte-for-byte. The other three (DARKSIDE_STEP, COLLECT_OBSERVATIONS/_CANCELLABLE, CAPTURE_SESSION) are **NOT ported**: nieldk already has native one-shot DARKSIDE/NESTED/HARDNESTED/CHECK_KEYS attacks, so they would only add cuu's parallel session subsystem for duplicate capability |
| ST25TB / SRIX `WRITE_BLOCK` | **ported, compile-only / HW-unverified** behind `ENABLE_ST25TB_BLOCK` (rides the ST25TB read path → requires `ENABLE_HF14B_SCAN`). `DATA_CMD_ST25TB_WRITE_BLOCK=2311` — guarded single-block WRITE, general EEPROM blocks only: verifies UID match + current==expected + no-ops if already equal, writes, waits Tw (~6 ms, field-on), reads back, returns `HF_TAG_OK` only when read-back==new. Reuses `nfcb_reader.c`'s `nfcb_pcd_exchange` (**no new RF primitive**). +624 B flash / 0 RAM when enabled; default build byte-identical. Widened cuu's ST25TB512-AT-only write gate to the UID family so SRIX4K qualifies. HW-GATE: a disposable SRIX4K (test plan below) |
| ST25TB / SRIX counter tear-off | **ported, compile-only / HW-unverified** behind `ENABLE_ST25TB_TEAROFF`. `DATA_CMD_ST25TB_TEAROFF=2310` — cycle-precise carrier cut during an OTP count-down-counter WRITE to walk it to a target value. Search loop + `next_value` candidate generator are **verbatim from cuu** (`next_value` host-KAT 10/10); the RF primitive is a new **additive** separate-timeslot routine in `nfcb_reader.c` (`tearoff_xfer_window`: `nfcb_tx` → DWT-cycle delay with IRQs off → `TxControlReg` FIELD_OFF), the same idiom as the HF15 `nfcv_xfer_window` — `xfer_window` and the live NFC-B / HF15 / iCLASS paths are **untouched**. +4.4 KB flash / +112 B bss. **Full stack** (whole card stack `+ENABLE_ST25TB_BLOCK=1 ENABLE_ST25TB_TEAROFF=1`) links at **text 575864 · data 912 · bss 188144 → 576776 / 577536 B = ~760 B free** (at the flash ceiling); default build byte-identical. HW-GATE: a disposable SRIX4K — step-by-step in [`ST25TB_TEAROFF_TEST_PLAN.md`](ST25TB_TEAROFF_TEST_PLAN.md) (clone Ultra only; a Flipper serves as an independent read oracle) |

### Phase 0 — toolchain (resolved) + trunk build

The toolchain is in **WSL** (`~/esbtool`: xPack arm-none-eabi-gcc 13.2.1 + nrfutil
9.0), not on the Windows PATH — build from WSL
(`wsl -e bash -lc 'export PATH=$HOME/esbtool:$HOME/esbtool/armgcc/bin:$PATH; cd
firmware/application && make -j'`). The `tiny-crypto-c` submodule must be
`git submodule update --init` first.

**Trunk compiles clean** (stock, no feature flags):
`text 545452 · data 1876 · bss 187188` — flash ≈ 534 KB (fits the ~820 KB app
region, ~270 KB headroom), BSS ≈ 183 KB. Nothing flashed.

### Scope finding — first compiled feature

The staged ST25TB tear-off turned out **not** to be the easy first port: nieldk
already absorbed cuu's ST25TB *read* path and deliberately stripped write/tear-off
+ the `hf_radio` layer (reader header literally says write is "out of scope"). So
the tear-off/write delta is a dedicated **RF-TX sub-project** needing clone-HW
validation, not a quick wire-up (detail in
[`ST25TB_RECONCILIATION.md`](ST25TB_RECONCILIATION.md)). A clean pipeline-proving
first port is better taken on a cuu command that rides nieldk's **existing**
subsystems.

**Pipeline proven (first compiled port): `MF1_READ_SECTOR` @ renumbered id 2047.**
`SLOT_SNAPSHOT` turned out entangled in cuu's slot-image/WEB_API subsystem, and
every cuu MF1 autopwn command dispatches through one unified `cmd_processor_nfca`
mux — cuu restructured subsystems, so a faithful drop-in pulls in that structure.
So `MF1_READ_SECTOR` was implemented **natively** on nieldk's existing Crypto1
primitives (`auth_key_use_522_hw` + `pcd_14a_reader_mf1_read`, one handler in
`app_cmd.c`), not by importing cuu's mux. It exercises the whole pipeline at once:
dispatch wiring + the 2027→2047 renumber + nieldk's reader subsystem + the host
client (`chameleon_enum.py` `Command.MF1_READ_SECTOR = 2047`, resolves and
round-trips under `@enum.unique`). Clean compile, **+160 B flash, 0 RAM** vs the
trunk baseline. Payload `type(1) sector(1) key[6]` → the sector's blocks (4 blocks
for sectors 0-31, 16 for 4K sectors 32-39); partial return on a mid-sector failure.

`MF1_INSPECT` (2040, cuu id kept — free in nieldk) and `MF1_MAGIC_PROBE` (2050,
renumbered from cuu 2032) followed, this time by **reusing cuu's self-contained
`rfid/reader/hf/mf1_magic.c`** (gen1a/gen2/signature probing) via two thin handlers
— again bypassing cuu's `cmd_processor_nfca` mux. The module compiled clean against
nieldk's RC522 primitives unchanged (+3.4 KB flash, 0 RAM). So the merge has two
native-port modes, both avoiding cuu's restructured mux: **reimplement-on-primitives**
(small commands) and **reuse-a-focused-cuu-module** (self-contained ones).

The magic-card **write** batch — `MF1_UID_SET` (2033), `MF1_TRAILER_SET` (2034),
`MF1_BLOCK0_SET` (2038), all free cuu ids — used a variant of mode (b): the three
guarded write flows were **carved verbatim** out of cuu's `nfca_commands.c` (mux
file) into a new focused `rfid/reader/hf/mf1_magic_write.c` (+ its `classic_model_check`
/ `classic_access_valid` helpers), logic unchanged, exposed via three thin handlers
— so the mux itself is still not imported. `block0_set` reuses the already-ported
`mf1_magic_probe()` to gate on confirmed gen1a/gen2. Two fixes fell out: nieldk had
gated the Gen1a magic-unlock primitive (`pcd_14a_reader_gen1a_unlock/uplock`) behind
`CONFIG_STANDALONE_AUTOCLONE` (off by default) — un-gated into core since magic-write
needs it; and `mf1_magic.c`/`mf1_magic_write.c` were moved out of the `ENABLE_HF14B_SCAN`
Makefile block into the core source list (they are 14A features). **These writes are
DESTRUCTIVE and compile-only / HW-unverified** — clone Ultra + a magic card, behind an
explicit per-flash go-ahead.

Takeaway for the merge: because cuu restructured subsystems, most cuu commands are
best **re-implemented natively** on nieldk's primitives at the registry's canonical
id, not lifted wholesale. The RF-TX work (ST25TB write/tear-off, HF15 reader glue)
was parked until the pipeline work was signed off — it has **since landed**: the
HF15 reader is HW-verified, and ST25TB `WRITE_BLOCK` + counter tear-off are now
ported (compile-only / HW-unverified — see the Status rows and
[`ST25TB_TEAROFF_TEST_PLAN.md`](ST25TB_TEAROFF_TEST_PLAN.md)).

### Hard rules

- **Never flash any device without the user's explicit go-ahead.**
- Experimental RF is tested on a **clone** Ultra, never the user's real device
  (which currently runs nieldk v2.8.1).
- SEOS (`TAG_TYPE_SEOS` + `nfc_seos.c`) is **upstream** — present in all three
  forks; do not duplicate it.

## Next phases

The HF/LF card stack is ported and fits in one image (table above). The frontier
is now HW verification and the RF-TX / capture deltas:

1. **HW verification pass** off a whole-stack DFU, each behind an explicit
   per-flash go-ahead, on the clone Ultra only: gen1 magic-write batch
   (`MAGIC_PROBE`/`UID_SET` **done 5/6** on a gen1 card; `BLOCK0_SET` still needs a
   plain gen1a card), iCLASS auth-read (legacy iCLASS card), HF15 write + SLIX
   unlock (writable NFC-V/SLIX tag), and **ST25TB `WRITE_BLOCK` + counter
   tear-off** on a disposable SRIX4K — step-by-step in
   [`ST25TB_TEAROFF_TEST_PLAN.md`](ST25TB_TEAROFF_TEST_PLAN.md).
2. **Finish `HF15_SNIFF_LIVE`** (staged, see the HF15 row): reconcile the ~48 KB
   NFC-V capture workspace against nieldk's idle buffers (a RAM overlay replacing
   cuu's `rf_workspace` union) and HW-validate it. Then **HF14A live sniffing** +
   **iCLASS emulation + reader-MAC capture for loclass** (scoped in
   [`PICOPASS_EMULATION_PLAN.md`](PICOPASS_EMULATION_PLAN.md)) + Elite/SE key support.
3. (Deferred) cuu's Rust CLI + web app — orthogonal to firmware capability.
