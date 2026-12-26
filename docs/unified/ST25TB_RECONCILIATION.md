# ST25TB reconciliation — first ported feature

**Status:** command-ID map + provenance landed; source already 90% present in the
trunk; the one genuine capability gap (tear-off) is staged and specified for the
toolchain-gated wiring step. **Not yet compiled** (no nRF toolchain on this machine).

## TL;DR decision

1. **nieldk's adapted ST25TB stack is canonical.** nieldk already carries cuu's
   ST25TB model/receiver/repair/reader/radio, but has *re-wired the reader to its
   own RF-timeslot plumbing* (its `st25tb_reader.c` differs from cuu's by **305
   lines**). Do **not** overwrite these with cuu's versions — that is exactly the
   "wire to nieldk's plumbing" risk, and would break a build we cannot yet verify.
2. **The genuine gap = the counter tear-off attack** (`st25tb_tearoff.c/.h` +
   `st25tb_tearoff_command.c`), which nieldk never took, plus host-visible
   **block read/write / info / dump** command IDs.
3. **Command IDs:** cuu's ST25TB block/tear-off IDs (`2305/2306/2307/2310/2311`)
   fall in nieldk's free 2300s space, so they are **adopted unchanged** and are now
   reserved in `firmware/application/src/data_cmd.h`. cuu's slot-image API
   (`4310/4311`) is **superseded** by nieldk's existing `ST25TB_SET/GET_EMU_DATA`
   (`4053/4054`) and is **not** adopted.

## What nieldk already has (do not re-port)

| file | vs cuu/main | action |
|---|---|---|
| `rfid/st25tb/model.c` | diverged (2 lines) | keep nieldk |
| `rfid/st25tb/model.h` | identical | keep |
| `rfid/st25tb/receiver.c` | diverged (9 lines) | keep nieldk |
| `rfid/st25tb/receiver.h` | identical | keep |
| `rfid/st25tb/repair_data.h` | identical | keep |
| `rfid/st25tb/iso15693_crc_compat.h` | nieldk-only | keep (nieldk shim) |
| `rfid/reader/hf/st25tb_reader.c` | **diverged (305 lines)** | keep nieldk (re-wired to its RF plumbing) |
| `rfid/reader/hf/st25tb_reader.h` | diverged (71 lines) | keep nieldk |
| `rfid/nfctag/hf/nfc_st25tb.c` | diverged (55 lines) | keep nieldk |
| `rfid/nfctag/hf/nfc_st25tb.h` | identical | keep |
| `rfid/nfctag/hf/nfc_st25tb_radio.c` | diverged (51 lines) | keep nieldk |

Build hooks already present in `firmware/application/Makefile`:
`ENABLE_HF14B_SCAN ?= 1` (ST25TB shares the 14B physical layer),
`ENABLE_ST25TB_EMULATE ?= 0`, `ST25TB_REPAIR ?= 0`.

> **Note to verify at compile time:** the prior three-way-diff notes recorded that
> nieldk's ST25TB *emulation* buffer was halved (8192 → 4096) vs cuu and marked
> "untested on real hardware." Confirm the buffer size and whether to restore
> cuu's 8192 when the toolchain is up — it is an emulation-RAM/coverage tradeoff,
> not a command-map question.

## The gap: tear-off (staged, not wired)

Captured verbatim from `cuu/main` (rev `5e6d0e7c`) under
[`port-staging/st25tb-tearoff/`](port-staging/st25tb-tearoff/) — **not** on a
compiled path, so the default build is untouched:

- `st25tb_tearoff.c` (331 lines) — the attack loop (timed field drop during a
  block write to corrupt the one-time-programmable counter into a chosen value).
- `st25tb_tearoff.h` (111 lines) — API + result/state structs.
- `st25tb_tearoff_command.c` (146 lines) — the `DATA_CMD_ST25TB_TEAROFF` handler
  glue.

## Canonical ST25TB command map

| ID | symbol | origin | role |
|---|---|---|---|
| 2025 | `DATA_CMD_ST25TB_SCAN` | nieldk | read-only SELECT+UID+dump (existing) |
| 2305 | `DATA_CMD_ST25TB_INFO` | cuu→ported | SELECT + UID + system/chip info |
| 2306 | `DATA_CMD_ST25TB_READ_BLOCK` | cuu→ported | read one block |
| 2307 | `DATA_CMD_ST25TB_DUMP` | cuu→ported | full dump (decide vs 2025: keep both or alias) |
| 2310 | `DATA_CMD_ST25TB_TEAROFF` | cuu→ported | counter tear-off attack |
| 2311 | `DATA_CMD_ST25TB_WRITE_BLOCK` | cuu→ported | write one block |
| 4053 | `DATA_CMD_ST25TB_SET_EMU_DATA` | nieldk | emulation image set (canonical) |
| 4054 | `DATA_CMD_ST25TB_GET_EMU_DATA` | nieldk | emulation image get (canonical) |
| ~~4310/4311~~ | `ST25TB_GET/SET_SLOT_IMAGE` | cuu | **superseded** by 4053/4054 — not adopted |

## ⚠ Compile-time finding (2026-12-26, build 1) — tear-off scope is larger than the staged files suggest

After the trunk built clean in WSL (`text 545452 / data 1876 / bss 187188`), I
traced the tear-off's dependencies against the **actual** nieldk trunk:

- nieldk's `st25tb_reader.h` exposes **only** `st25tb_reader_scan()` and its header
  comment states write/tear-off/repair-db/anticollision-retry are **"out of scope
  here"** — nieldk intentionally took cuu's ST25TB **read** path and dropped the
  rest.
- There is **no `hf_radio.{c,h}`** in nieldk at all. cuu's `st25tb_tearoff.c`
  needs `hf_radio_expired/recover/tearoff_reset()` + `hf_radio_tearoff_last_off_cycles`
  and the reader entry points `st25tb_tearoff_read()` /
  `st25tb_tearoff_write_selected()` — **none exist in nieldk**.

**Consequences for the ST25TB command set on this trunk:**

| cmd | verdict |
|---|---|
| `ST25TB_INFO` 2305 | thin read-only wrapper over the existing scan header (low value; scan still reads all blocks under the hood) |
| `ST25TB_READ_BLOCK` 2306 | needs a new single-block read entry on the reader (scan only returns the whole dump) |
| `ST25TB_DUMP` 2307 | **redundant** — this is exactly what `ST25TB_SCAN` (2025) already does. Recommend aliasing to 2025 / not adding. |
| `ST25TB_WRITE_BLOCK` 2311 | needs reader **RF-TX** (bit-banged ASK write) — nieldk has none |
| `ST25TB_TEAROFF` 2310 | needs write **+** a cycle-precise field-drop (`hf_radio` layer) — RF-timing-critical |

So "ST25TB tear-off = the easy first port that proves the pipeline" is **inverted**
on nieldk: nieldk already absorbed the easy (read) part, leaving the hard RF-TX part
as the delta. Wiring the tear-off now would mean standing up a whole RF-TX layer
(cuu's `hf_radio` + reader write/timed-drop on cuu's RC522-SDR primitives, which
nieldk's reader diverged 305 lines away from) — a dedicated RF sub-project that must
be built carefully and **validated on a clone Ultra**, not guess-wired. Held pending
a direction decision (see README status).

## Remaining port steps (toolchain-gated)

Do these once the nRF Connect SDK / ARM-GCC toolchain is stood up (Phase 0), on a
**clone** Ultra only — never the user's real device, and never flash without the
user's explicit go-ahead.

1. **Adapt** the 3 staged tear-off files to nieldk's reader API. The tear-off reads
   and writes blocks through the reader; cuu's files call cuu's `st25tb_reader`
   symbols, and nieldk's reader diverged 305 lines — reconcile the call sites
   (block read/write entry points, field-drop/timeslot control, result buffer
   shape) against `rfid/reader/hf/st25tb_reader.h` before moving them onto a
   compiled path.
2. **Move** the adapted files to `firmware/application/src/rfid/reader/hf/` and add
   them to `SRC_FILES` inside a new Makefile gate (e.g. `ST25TB_TEAROFF ?= 0`,
   `ENABLE_ST25TB_BLOCK ?= 0` → `-DCONFIG_*`), matching the existing flag idiom.
3. **Register** handlers for `2305/2306/2307/2310/2311` in the command dispatch
   (`app_cmd.c` / `data_cmd.c`) — only then do they appear in
   `GET_DEVICE_CAPABILITIES`.
4. **Decide 2307 vs 2025**: either alias `ST25TB_DUMP`→existing scan path, or keep
   cuu's richer dump. Document the choice in the registry curation.
5. **Build + size**: confirm it links under the flash ceiling in the `st25tb_full`
   profile; record flash delta.
6. **Verify** on a clone with real ST25TB tags (SRT512 / SRIX4K): block r/w, then
   tear-off counter manipulation. The tear-off is timing-critical and hardware-
   dependent — treat results as unverified until seen on-device.
