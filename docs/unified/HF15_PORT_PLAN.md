# ISO15693 / HF15 (NFC-V) port plan

## SCOPING RESULT (2026-12-26 — supersedes the "NFCT sense/activate shim" guess below)

The reader does **not** use NFCT sense/activate (that's the *emulation* path). The
cuu **reader** is RC522-SDR and rides a single primitive,
`hf_radio_exchange(frame, len, expected, reply, cap, &size)` — every HF15 reader
op (inventory, sysinfo, read, security, write, raw, SLIX) calls only that.
`nfcv_reader.c` references just **two** externs: `hf_radio_exchange` and
`hf_radio_expired` (the latter only in the DUMP loop).

**nieldk already carries the SDR engine.** It folded cuu's
`{rc522_raw.c, hf_radio.c, nfcb_reader.c}` into one `rfid/reader/hf/nfcb_reader.c`
(for its kept ST25TB/NFC-B read path). That file already provides, as statics, the
exact machinery NFC-V needs: `symbol(start, etu, value)` (cycle-timed carrier-
conductance toggle at 128-cycle ETU boundaries), the DMA I/Q capture, and
`nfcb_samples()` (raw I/Q buffer, `+1` layout = what `nfcv_reader_decode_iq_checked`
consumes). nieldk has `hf_iq`, `utils/rf_timeslot.c`, `nfcb_decode.c`. Missing only
cuu's `rc522_raw.c`/`hf_radio.c`/`hfclk.c` as separate files (their needed guts are
inside `nfcb_reader.c`).

**The one missing TX routine** is cuu rc522_raw.c's `nfcv_tx()` — emits the encoded
level array (full-depth ASK, `low=0`, one `symbol()` per 128-cycle tick where the
level changes). nieldk's `nfcb_tx` is NFC-B framing only; `nfcv_tx` must be added
alongside it, reusing nieldk's `symbol()`:
```c
static void nfcv_tx(const uint8_t *levels, size_t ticks) {   // reg = CWGsCfgReg
    write_register(TxSelReg, RC522_TX_CONSTANT_CARRIER);
    write_register(CWGsCfgReg, RC522_CARRIER_LEVEL);
    uint32_t mask = __get_PRIMASK(); __disable_irq();
    uint32_t start = DWT->CYCCNT + TX_START_MARGIN_CYCLES;
    uint8_t previous = 0;
    for (unsigned t = 0; t < ticks; t++)
        if (t == 0 || levels[t] != previous) {
            symbol(start, t, levels[t] ? 0 : RC522_CARRIER_LEVEL); previous = levels[t];
        }
    symbol(start, ticks, RC522_CARRIER_LEVEL);
    __set_PRIMASK(mask);
}
```
(adapt to nieldk's 3-arg `symbol`; CARRIER_LEVEL is carrier-on, 0 is full pause.)

**Execution-ready increment plan (HF15_INVENTORY first):**
1. Add `nfcv_tx` + an exported `nfcv_pcd_exchange(levels, ticks, iq_samples)` to
   `nfcb_reader.c` — NEW functions only; do not touch `nfcb_tx`/`pcd_capture`
   (keeps the working ST25TB path's blast radius at zero). Capture
   `NFCV_READER_IQ_SAMPLES` (11264) via the same receive/`sample_dma` path.
2. New `nfcv_glue.c`: `hf_radio_exchange` = `nfcv_reader_encode` → `nfcv_pcd_exchange`
   → `nfcv_reader_decode_iq_checked(nfcb_samples()+1, …)`; `hf_radio_expired` = false
   (INVENTORY unused). Minimal `hf_radio.h` exporting just those two.
3. Port `nfcv_reader.c` (needs iso15693/frame.h + hf_reader.h snapshot for DUMP).
4. Makefile `ENABLE_HF15 ?= 0 → -DCONFIG_ENABLE_HF15`; add iso15693/*.c +
   nfcv_reader_codec.c + nfcv_reader.c + nfcv_glue.c to SRC inside that gate.
5. data_cmd.h HF15 IDs; app_cmd.c handler + dispatch for HF15_INVENTORY; enum.
6. Build `ENABLE_HF15=1`; expect compile-dep iteration (17 interdependent files).
7. HW-validate on clone vs a **Flipper emulating ISO15693** (standard protocol it
   supports — unlike magic cards) or a real NFC-V tag.

**Status of files:** the 17 `iso15693/*` + `nfcv_reader_codec.{c,h}` are LIFTED into
the tree (verbatim from cuu/main) but NOT yet in SRC_FILES (inert; build unaffected).

---
## Original plan (pre-scoping; step 2's "NFCT sense/activate" was wrong for the reader)

**Status:** planned (phase after ST25TB tear-off). nieldk has **no** NFC-V at all —
this is net-new capability. Source is `cuu/main` @ `5e6d0e7c` (SecLabz/
ChameleonUnleashed v2.2.0), reachable via the `cuu` remote (no need to duplicate
the tree; pull at port time with `git show cuu/main:<path>` / `git checkout`).

## Why this is the high-value port

cuu's `rfid/iso15693/` is a **radio-independent** ISO15693-3 protocol layer — it
is not tied to the RC522-SDR front end. The RC522/nRF glue is isolated in a small
number of files. So the lift is: take the protocol layer wholesale, write a thin
shim onto nieldk's RF-timeslot + NFCT sense/activate plumbing (which cuu's
`nfcv_radio.c` already uses), and wire the command IDs.

## File inventory (cuu/main @ 5e6d0e7c)

### Radio-independent protocol layer — lift wholesale (17 files)
```
rfid/iso15693/commands.h      ISO15693-3 command set + NXP SLIX custom
rfid/iso15693/frame.{c,h}     framing
rfid/iso15693/memory.{c,h}    block/memory model
rfid/iso15693/ppm.h           pulse-position modulation (header-only)
rfid/iso15693/reply.h         reply shaping (header-only)
rfid/iso15693/session.{c,h}   exchange session
rfid/iso15693/slix.{c,h}      NXP SLIX (EAS, privacy, password, destroy)
rfid/iso15693/sniff_decode.{c,h}  sniff decoder
rfid/iso15693/standard.{c,h}  tag state machine (READY/SELECTED/QUIET) — portable as-is
rfid/iso15693/timing.h        (header-only)
rfid/iso15693/waveform.h      (header-only)
```

### RC522-SDR / nRF glue — needs a nieldk shim (7 files)
```
rfid/nfctag/hf/nfcv_radio.{c,h}       emulation: GPIO subcarrier load-mod via NFCT sense/activate
rfid/reader/hf/nfcv_reader.c          reader (incl. nfcv_unlock_privacy SLIX-L bypass)
rfid/reader/hf/nfcv_reader_codec.{c,h} reader codec
rfid/reader/hf/nfcv_sniff.{c,h}       live sniff
```

cuu's host-side test harnesses (`resource/tools/tests/nfcv_*.c`) can come along to
validate the protocol layer off-target.

## Canonical command IDs (all free in nieldk — adopted as-is)

| ID | symbol | role |
|---|---|---|
| 2300 | `DATA_CMD_HF15_INVENTORY` | inventory |
| 2301 | `DATA_CMD_HF15_GET_SYSTEM_INFO` | system info |
| 2302 | `DATA_CMD_HF15_READ_BLOCK` | read block |
| 2308 | `DATA_CMD_HF15_DUMP` | full dump |
| 2309 | `DATA_CMD_HF15_SECURITY` | block security |
| 2312 | `DATA_CMD_SLIX_PRIVACY_SCAN` | SLIX privacy scan |
| 2313 | `DATA_CMD_HF15_WRITE_BLOCK` | write block |
| 2314 | `DATA_CMD_HF15_RAW` | raw frame |
| 2037 | `DATA_CMD_HF15_SNIFF_LIVE` | live sniff |
| 4300 | `DATA_CMD_HF15_GET_IMAGE` | emulation image get |
| 4301 | `DATA_CMD_HF15_SET_IMAGE` | emulation image set |

`cuu` 2303 is reserved (do not reuse). None of the above collide with nieldk.

## Port steps (toolchain-gated, clone-HW only)

1. Bring the 17 protocol-layer files to `rfid/iso15693/` unchanged.
2. Write the nieldk shim for the 7 glue files: map cuu's NFCT sense/activate +
   timeslot calls onto nieldk's existing HF timeslot plumbing (the same plumbing
   nieldk's ST25TB `nfc_st25tb_radio.c` already drives — reuse its pattern).
3. Add a `profile=hf15` Makefile gate (`ENABLE_HF15 ?= 0` → `-DCONFIG_ENABLE_HF15`)
   and add the files to `SRC_FILES` inside it. Keep off by default (flash budget).
4. Register handlers for the 11 IDs above in the command dispatch.
5. Add a `TAG_TYPE` for NFC-V emulation slots (mirror how ST25TB/14B tag types were
   added to nieldk's tag enum).
6. Build in the `hf-depth` preset; record flash/RAM delta; confirm it fits.
7. Verify on a clone with real ISO15693 tags (e.g. SLIX / SLIX2, NTAG5) — inventory,
   read/write, dump, SLIX privacy; then emulation.

## Note for the later iCLASS/Picopass question

Per `chameleonunleashed-iso15693-ref`, this 15693 transport + the RC522-SDR method
is ~80% of the iCLASS plumbing, but Picopass command layer + legacy cipher/key
diversification remain DIY on top. Out of scope for the HF15 port itself.
