# ST25TB WRITE_BLOCK + counter tear-off — clone-HW test plan

Step-by-step verification of `ST25TB_WRITE_BLOCK` (2311) and `ST25TB_TEAROFF`
(2310) on a **clone Ultra** against a real **SRIX4K** tag. Both are compile-only
/ HW-unverified until this passes. Order matters: each step de-risks the next, so
**stop at the first failure** and report it rather than pushing on.

> **Safety.** The tear-off **run** irreversibly manipulates an OTP count-down
> counter block — only run it on a disposable SRIX4K you own. Every flash and
> every destructive step needs an explicit go-ahead. Clone Ultra only (VID
> `6868:8686`), never the user's real device. Keep the tag still and coupled to
> the clone's HF antenna throughout a run.

Harness: [`software/script/smoke_st25tb_tearoff.py`](../../software/script/smoke_st25tb_tearoff.py).
Run every command from `software/script/`.

> **Flipper Zero as an independent oracle.** A Flipper reads the ST25TB family
> (SRIX4K included) natively and shares **none** of this firmware's read/write
> code, so use it to cross-check tag state at each RF step below. Its job is to
> catch the failure where our own read-back merely agrees with our own write —
> independent confirmation that a block or counter really changed (or really did
> not). Use it as a **reader/verifier only, never as a second writer** (writing
> individual ST25TB blocks is not a Flipper GUI function to rely on). On the
> Flipper: `NFC` → `Read`; an ST25TB/SRIX4K is detected automatically; `Save` the
> card to keep a reference snapshot. The Chameleon clone still does every write
> and the tear-off itself — the Flipper cannot do those.

---

## Step 0 — prerequisites (no RF)

1. Clone connected; **confirm the port by VID/PID** (never trust a prior map):
   `python -m serial.tools.list_ports -v` → expect one `USB VID:PID=6868:8686`.
   Note its COM number (used as `COMx` below).
2. Build the whole-stack + block + tear-off app DFU (flags
   `ENABLE_HF15=1 ENABLE_ICLASS=1 ENABLE_ST25TB_EMULATE=1 ENABLE_ST25TB_BLOCK=1 ENABLE_ST25TB_TEAROFF=1`).
   Confirm it links (≈576,776 / 577,536 B, ~760 B free).
3. **User flashes** that DFU on the clone via the WebSerial flasher (Claude does
   not flash). Then confirm the live build:
   `python smoke_st25tb_tearoff.py COMx scan` should print
   `[fw] v2.8.1-...-g<hash>` with no `-dirty`.

**Pass:** the clone answers and reports the expected firmware hash.

---

## Step 1 — baseline read (non-destructive)

`python smoke_st25tb_tearoff.py COMx scan`

- Record the **UID** (expect family `D0 02 ...`, SRIX4K product code so
  `uid[2] >> 2 == 3`).
- Record every block. Pick:
  - a **general EEPROM block** `E` in 7..127 (for the write test), and
  - the **counter block** `C` you intend to tear (an SRIX4K count-down counter,
    blocks 0..4) and its current `u32` value.

**Pass:** UID + all blocks read, CRC-valid, stable across two runs.

> **Flipper cross-check.** Read the same tag on the Flipper (`NFC` → `Read`) and
> `Save` it. Confirm the UID matches our `scan` byte-for-byte and record the
> Flipper's reading of counter block `C`. This saved snapshot is the independent
> ground truth for every later step — if it disagrees with our `scan` now, fix
> that before going on.

---

## Step 2 — WRITE_BLOCK on a safe EEPROM block (reversible)

Proves the write path before any timing/counter work. Uses block `E` (never a
counter block).

`python smoke_st25tb_tearoff.py COMx write <E> <newhex8>`

The harness reads the current value, writes `new`, reads back, then **restores**
the original. Expect `[write] ... VERIFIED` and `[restore] ... -> <original>`.

**Pass:** read-back equals `new`, then the block is restored to its original
bytes (confirm with another `scan`). **Fail here → stop:** the write frame/Tw
timing is wrong; do not proceed to the tear-off.

> **Flipper cross-check.** To confirm the write physically landed (not just that
> our read path echoes our write), read block `E` on the Flipper during the
> write→restore window — e.g. run `write` once without trusting the auto-restore,
> Flipper-read `E`, then re-run to restore. At minimum, after the restore,
> Flipper-read `E` and confirm it equals the Step 1 original.

---

## Step 3 — tear-off RESET-CHECK (non-destructive field cycle)

Exercises the carrier cut/restore (`nfcb_tearoff_field_off/_field_on` + the
timeslot) **without manipulating the counter**: it reads the counter, power-cycles
the field, and re-reads, expecting the value to survive. Pass the counter block
`C` and its exact current value from Step 1.

`python smoke_st25tb_tearoff.py COMx reset-check <C> <current_u32>`

Expect `outcome=SUCCESS`, `value == initial == current_u32`, and a plausible
`off_to_on` cycle count (the field was down ~2 ms ≈ 128,000 cycles at 64 MHz).

**Pass:** `SUCCESS` and the counter is unchanged. This confirms the field control
is sound before anything destructive. **Fail → stop:** the field cut/restore or
re-select is broken; report the `outcome`/`read_status`.

> **Flipper cross-check.** Flipper-read counter block `C` immediately before and
> after this step. Both reads must equal the Step 1 value — this proves the field
> power-cycle itself does not disturb the counter, independent of our firmware's
> own re-read.

---

## Step 4 — tear-off RUN, short duration (DESTRUCTIVE — explicit go-ahead)

The real attack. Start **short** (e.g. 120 s) targeting a value modestly below the
current counter so a hit is quick to confirm, and watch it converge.

`python smoke_st25tb_tearoff.py COMx run <C> <target_u32> 120`

- `target_u32` ≥ `0x1000` (the attack floor) and below the current value.
- Keep the tag dead still; a 30-min default run is possible later, but prove the
  mechanism at 120 s first.

Interpret the 64-byte result:
- `outcome=SUCCESS` + `value == target` → the counter was torn to the target.
- `outcome=DURATION_EXPIRED` → ran out of time; `value` is the best reached, and
  `req_to_off`/`off_to_on` cycles show the cut timing actually achieved. Re-run
  longer or adjust the start delay.
- `TRANSPORT_ERROR` / `TAG_LOST` → coupling or re-select issue; reposition the tag.

**Pass:** at least one `run` reaches `SUCCESS` with `value == target` on the
counter block, verified by a follow-up `scan`.

> **Flipper cross-check (the important one).** Our `run` reports its result using
> the same read path under test, so confirm every claimed `SUCCESS` on the
> Flipper: Flipper-read counter block `C` and check `value == target`
> independently. A `run` that reports `SUCCESS` but the Flipper disagrees is the
> single most valuable thing this cross-check can catch. Also Flipper-read `C`
> before the run to pin the true starting value.

---

## Step 5 — longer run / tuning (optional)

If the short run only moves the counter part-way, re-run with a longer duration
(the firmware caps at 120 min) and/or let the search's own `delay_us` adaptation
settle. The tear point = command-TX time + `delay_us`; `adjustment_us` (default
22) is how fast the search walks the delay. Record the `req_to_off` cycle counts
from several runs to characterise the working tear window for this tag.

---

## Result-field reference (64-byte reply)

| offset | field | meaning |
|---|---|---|
| 0 | outcome | 0 SUCCESS, 1 CANCELLED, 2 DURATION_EXPIRED, 3 UNSUPPORTED, 4 TAG_LOST, 5 TRANSPORT_ERROR |
| 1 | valid | last counter read was valid |
| 2 | cleanup | field closed cleanly |
| 3 | flags | bit0 initial-valid, bit1 timing-present |
| 4..7 | value | last counter value (LE32) |
| 8..11 | initial_value | counter at start (LE32) |
| 12..15 | request_to_off | command-start → carrier-cut, CPU cycles (LE32) |
| 16..19 | off_to_on | carrier-down duration, CPU cycles (LE32) |
| 20 | read_stage | 0 select, 1 block-read |
| 21 | read_attempts | reads issued |
| 22..23 | read_status | last read status (LE16) |
| 24..63 | timing | ten LE32 instrumentation fields (zero unless requested) |

## What this does *not* cover (deferred)

- Live USB progress streaming during a run (the port runs duration-bounded with
  no per-step progress frames; the web/USB progress path from cuu is not ported).
- Counter/OTP/system-block **writes** via `ST25TB_WRITE_BLOCK` (that command is
  scope-limited to general EEPROM blocks; OTP manipulation is the tear-off's job).
