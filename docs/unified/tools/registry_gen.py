#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Canonical command-ID registry generator / validator for chameleon-unified.

Single source of truth = nieldk's firmware/application/src/data_cmd.h (the trunk),
plus a curated overlay (CURATION below) that documents how cuu's
(SecLabz/ChameleonUnleashed) commands fold into nieldk's ID space -- including the
renumbers forced by the ranges cuu reassigned.

This script PARSES the two real headers (no hand-transcription), cross-checks them,
applies the curation, and emits:
  docs/unified/COMMAND_ID_REGISTRY.json   (machine-readable SoT for downstream codegen)
  docs/unified/COMMAND_ID_REGISTRY.md     (human-readable canonical map)

It also runs as a validator (``--check``): non-zero exit if the live nieldk header
has a true in-file collision (same ID, two different symbols) or if a curated
renumber target is already occupied in nieldk's space.

Run (stdlib only, no deps):
  python -I docs/unified/tools/registry_gen.py \
      --nieldk firmware/application/src/data_cmd.h \
      --cuu   <path-to-cuu-data_cmd.h> \
      --outdir docs/unified
"""
import argparse, json, re, sys, os, datetime

DEFINE_RE = re.compile(r'^\s*#define\s+DATA_CMD_([A-Z0-9_]+)\s+\((\d+)\)')

def parse_header(path):
    """Return (by_symbol: {sym:id}, by_id: {id:[syms...]}) ignoring exact dup lines."""
    by_symbol, by_id = {}, {}
    with open(path, 'r', encoding='utf-8', errors='replace') as fh:
        for line in fh:
            m = DEFINE_RE.match(line)
            if not m:
                continue
            sym, cid = m.group(1), int(m.group(2))
            # Exact duplicate (#define repeated with same value) -> keep first.
            if sym in by_symbol and by_symbol[sym] == cid:
                continue
            by_symbol[sym] = cid
            by_id.setdefault(cid, [])
            if sym not in by_id[cid]:
                by_id[cid].append(sym)
    return by_symbol, by_id

# ---------------------------------------------------------------------------
# CURATION OVERLAY -- the human decisions. nieldk numbering is authoritative.
# Keys are cuu symbol names (without the DATA_CMD_ prefix).
# ---------------------------------------------------------------------------

# cuu commands we plan to port whose cuu ID COLLIDES with a different nieldk
# command -> renumber into free nieldk space. {cuu_symbol: new_id}
RENUMBER = {
    "SLOT_SNAPSHOT":           1070,   # cuu 1043 collides nieldk GET_BATTERY_INFO_EX
    "MF1_COLLECT_OBSERVATIONS":2045,   # cuu 2023 collides nieldk HF14A_PASSIVE_RECV
    "MF1_CAPTURE_SESSION":     2046,   # cuu 2026 collides nieldk HF14B_CTS_DUMP
    "MF1_READ_SECTOR":         2047,   # cuu 2027 collides nieldk HF14B_4_READER_APDU
    "MF1_DARKSIDE_STEP":       2048,   # cuu 2029 collides nieldk HF14B_4_EMRTD_BAC
    "NFCA_WRITE_USER_UNIT":    2049,   # cuu 2030 collides nieldk HF14B_4_EMRTD_PACE
    "MF1_MAGIC_PROBE":         2050,   # cuu 2032 collides nieldk HF14B_4_EMRTD_SM
    "LF_T55XX":                3049,   # cuu 3033 collides nieldk LF_SEARCH
}

# cuu commands that have been COPIED INTO nieldk's header (data_cmd.h) by this
# project. They live in the trunk header now but originate from cuu, so keep the
# provenance honest (origin=cuu, status=ported) instead of mislabeling as trunk.
PORTED_FROM_CUU = {
    "ST25TB_INFO","ST25TB_READ_BLOCK","ST25TB_DUMP","ST25TB_TEAROFF","ST25TB_WRITE_BLOCK",
    "MF1_READ_SECTOR",   # implemented natively at the renumbered id 2047
    "MF1_INSPECT",       # cuu mf1_magic.c module, cuu id 2040 (free here)
    "MF1_MAGIC_PROBE",   # cuu mf1_magic.c module, renumbered 2032 -> 2050
    "MF1_UID_SET","MF1_TRAILER_SET","MF1_BLOCK0_SET",  # cuu mf1_magic_write.c, free ids
    "TYPE2_READ","TYPE2_AUTH_READ",                    # cuu type2_commands.c / type2_auth.c, free ids
    "MF1_UID_SPECIAL",   # cuu mf1_uid.c module, cuu id 2041 (free here)
    "MF1_MAINTENANCE",   # cuu nfca_commands.c carve into mf1_magic_write.c, cuu id 2039 (free here)
    "NFCA_WRITE_USER_UNIT",  # cuu nfca_commands.c carve, renumbered 2030 -> 2049
    "MF1_BATCH",         # reimplemented NATIVELY at cuu id 2042 (no classic_batch.c / nfca_session / mux)
    "SLIX_PRIVACY_SCAN", # cuu hf_reader.c unlock-then-inventory, native thin handler at cuu id 2312
    "HF15_GET_IMAGE","HF15_SET_IMAGE",  # cuu nfc_15.c nfc_tag_15_image_command, cuu ids 4300/4301
    "HF15_SNIFF_LIVE",   # cuu hf_sniff.c/nfcv_sniff.c/rc522_raw.c live NFC-V sniff, cuu id 2037
}

# cuu commands NOT ported: a nieldk-canonical equivalent already exists.
# {cuu_symbol: reason}
DROP = {
    "HF14B_SCAN": "nieldk HF14B_SCAN @2024 is canonical; cuu's @2304 differs -> use 2024",
}

# Profile assignment for cuu commands that are kept (adopted as-is OR renumbered).
# Anything not listed defaults to the range's profile.
PROFILE = {
    # ISO15693 / HF15
    "HF15_INVENTORY":"hf15","HF15_GET_SYSTEM_INFO":"hf15","HF15_READ_BLOCK":"hf15",
    "HF15_UNLOCK_PRIVACY":"hf15",
    "HF15_DUMP":"hf15","HF15_SECURITY":"hf15","HF15_WRITE_BLOCK":"hf15","HF15_RAW":"hf15",
    "SLIX_PRIVACY_SCAN":"hf15","HF15_GET_IMAGE":"hf15","HF15_SET_IMAGE":"hf15",
    "HF15_SNIFF_LIVE":"hf15",
    # ST25TB full (block r/w + tearoff) -- the first ported feature
    "ST25TB_INFO":"st25tb_full","ST25TB_READ_BLOCK":"st25tb_full","ST25TB_DUMP":"st25tb_full",
    "ST25TB_WRITE_BLOCK":"st25tb_full","ST25TB_TEAROFF":"st25tb_full",
    # deep MF1 autopwn
    "MF1_COLLECT_OBSERVATIONS":"mf1_autopwn","MF1_CAPTURE_SESSION":"mf1_autopwn",
    "MF1_READ_SECTOR":"mf1_autopwn","MF1_DARKSIDE_STEP":"mf1_autopwn",
    "MF1_MAGIC_PROBE":"mf1_autopwn","MF1_UID_SET":"mf1_autopwn","MF1_TRAILER_SET":"mf1_autopwn",
    "MF1_BLOCK0_SET":"mf1_autopwn","MF1_MAINTENANCE":"mf1_autopwn","MF1_INSPECT":"mf1_autopwn",
    "MF1_UID_SPECIAL":"mf1_autopwn","MF1_BATCH":"mf1_autopwn","MF1_COLLECT_CANCELLABLE":"mf1_autopwn",
    "NFCA_WRITE_USER_UNIT":"mf1_autopwn","TYPE2_READ":"mf1_autopwn","TYPE2_AUTH_READ":"mf1_autopwn",
    # iCLASS / Picopass reader (unified-new; not in either fork)
    "ICLASS_READ_CSN":"iclass","ICLASS_AUTH_READ":"iclass","ICLASS_DECODE_WIEGAND":"iclass",
    # sniffing
    "HF14A_SNIFF_LIVE":"nfc_sniff",
    # cuu DESFire reader (distinct from nieldk's 6012/6013 path) + images
    "DESFIRE_READER":"desfire_cuu","DESFIRE_GET_IMAGE":"desfire_cuu","DESFIRE_SET_IMAGE":"desfire_cuu",
    # web/host tooling (deferred)
    "WEB_API":"web","WEB_EVENT":"web",
    # interactive t55xx
    "LF_T55XX":"lf_interactive",
    # slot snapshot
    "SLOT_SNAPSHOT":"slot_ext",
}

# Notes attached to particular symbols in the output.
NOTES = {
    "ST25TB_SET_SLOT_IMAGE":"cuu 4310/4311 slot-image API; nieldk ST25TB_SET/GET_EMU_DATA 4053/4054 is the canonical emulation image -> cuu 4310/4311 NOT adopted.",
    "ST25TB_GET_SLOT_IMAGE":"see ST25TB_SET_SLOT_IMAGE: superseded by nieldk 4053/4054.",
    "GET_LONG_PRESS_THRESHOLD":"RRG original 1041; nieldk leaves 1041 RESERVED (not implemented). cuu kept it. Not a port target.",
    "SET_LONG_PRESS_THRESHOLD":"RRG original 1042; nieldk leaves 1042 RESERVED. cuu kept it. Not a port target.",
    "HF15_SNIFF_LIVE":"STAGED/INCOMPLETE: cuu chain lifted + wired behind ENABLE_HF_SNIFF_LIVE but does NOT build -- blocked on reconciling the ~48KB NFC-V capture workspace (cuu's rf_workspace shared-RAM union) against nieldk's buffers. HW-gated sub-project.",
}

# cuu image commands we do NOT adopt (nieldk canonical exists)
SUPERSEDED = {"ST25TB_SET_SLOT_IMAGE","ST25TB_GET_SLOT_IMAGE"}

def range_of(cid):
    if 1000 <= cid < 2000: return "device"
    if 2000 <= cid < 3000: return "hf_reader"
    if 3000 <= cid < 4000: return "lf_reader"
    if 4000 <= cid < 5000: return "hf_emulator"
    if 5000 <= cid < 6000: return "lf_emulator"
    if 6000 <= cid < 7000: return "iso14443_4"
    if 7000 <= cid < 8000: return "standalone"
    return "other"

def default_profile(cid):
    return "base"

def build(nieldk_path, cuu_path):
    n_sym, n_id = parse_header(nieldk_path)
    c_sym, c_id = parse_header(cuu_path)

    # In-file collision check (nieldk authoritative) -- same id, two symbols.
    hard = []
    for cid, syms in n_id.items():
        if len(syms) > 1:
            hard.append((cid, syms))

    commands = []
    # 1) nieldk trunk+fork: everything present in nieldk is ACTIVE and canonical.
    for sym, cid in sorted(n_sym.items(), key=lambda kv: kv[1]):
        if sym in PORTED_FROM_CUU:
            origin, status = "cuu", "ported"
        elif c_sym.get(sym) == cid:
            origin, status = "trunk", "active"   # shared RRG trunk heritage
        else:
            origin, status = "nieldk", "active"  # nieldk fork addition
        entry = {
            "symbol": "DATA_CMD_"+sym, "id": cid, "range": range_of(cid),
            "origin": origin, "status": status,
            "profile": PROFILE.get(sym, default_profile(cid)),
            "notes": NOTES.get(sym, ""),
        }
        # Ported-into-trunk symbol that was renumbered: keep its provenance.
        if sym in RENUMBER and c_sym.get(sym) is not None and c_sym[sym] != cid:
            entry["renumbered_from"] = c_sym[sym]
        commands.append(entry)

    # 2) cuu-only commands (not already an active nieldk symbol).
    for sym, cid in sorted(c_sym.items(), key=lambda kv: kv[1]):
        if sym in n_sym:
            continue  # same symbol already canonical via nieldk
        if sym in DROP:
            commands.append({
                "symbol":"DATA_CMD_"+sym, "id": cid, "range": range_of(cid),
                "origin":"cuu", "status":"dropped",
                "profile": PROFILE.get(sym, default_profile(cid)),
                "notes": DROP[sym],
            })
            continue
        if sym in SUPERSEDED:
            commands.append({
                "symbol":"DATA_CMD_"+sym, "id": cid, "range": range_of(cid),
                "origin":"cuu", "status":"superseded",
                "profile": PROFILE.get(sym, default_profile(cid)),
                "notes": NOTES.get(sym,""),
            })
            continue
        new_id = RENUMBER.get(sym, cid)
        status = "ported" if sym.startswith("ST25TB_") else "planned"
        entry = {
            "symbol":"DATA_CMD_"+sym, "id": new_id, "range": range_of(new_id),
            "origin":"cuu", "status": status,
            "profile": PROFILE.get(sym, default_profile(new_id)),
            "notes": NOTES.get(sym, ""),
        }
        if sym in RENUMBER:
            entry["renumbered_from"] = cid
        commands.append(entry)

    # Renumber/collision table, built from the authoritative RENUMBER map so it
    # stays complete even after a renumbered symbol is ported into nieldk's
    # header (then it's absent from the cuu-only loop above).
    collisions_resolved = []
    for s in sorted(RENUMBER, key=lambda k: RENUMBER[k]):
        cuu_id = c_sym.get(s)
        if cuu_id is None:
            continue
        clash = ", ".join("DATA_CMD_"+x for x in n_id.get(cuu_id, []) if x != s) or "(none)"
        collisions_resolved.append({
            "symbol":"DATA_CMD_"+s, "cuu_id": cuu_id, "assigned_id": RENUMBER[s],
            "nieldk_occupant_at_cuu_id": clash,
        })

    # Validate renumber targets are free in nieldk and unique among themselves.
    # A target occupied ONLY by its own renumbered symbol is not a collision --
    # that means the command has already been ported into the trunk at its
    # assigned id (e.g. MF1_READ_SECTOR @2047), which is the success case.
    errors = []
    assigned = {}
    for sym, nid in RENUMBER.items():
        others = [x for x in n_id.get(nid, []) if x != sym]
        if others:
            errors.append(f"renumber target {nid} for {sym} already used by "
                          f"{', '.join(others)} in nieldk")
        if nid in assigned:
            errors.append(f"renumber target {nid} assigned twice ({assigned[nid]} and {sym})")
        assigned[nid] = sym

    registry = {
        "meta": {
            "generated": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "authoritative_source": "nieldk/ChameleonUltra data_cmd.h (trunk)",
            "note": "nieldk IDs are canonical; cuu commands renumbered into free nieldk space where they collided.",
            "counts": {"nieldk": len(n_sym), "cuu": len(c_sym),
                       "registry_total": len(commands)},
        },
        "profiles": PROFILE_DEFS,
        "build_presets": BUILD_PRESETS,
        "commands": commands,
        "renumbers": [{"symbol":"DATA_CMD_"+s,"from":RENUMBER[s],"to":RENUMBER[s]} for s in RENUMBER],
        "collisions_resolved": collisions_resolved,
    }
    # fix renumbers "from" (RENUMBER maps sym->new; need cuu original)
    registry["renumbers"] = [
        {"symbol":"DATA_CMD_"+s, "cuu_id": c_sym.get(s), "assigned_id": RENUMBER[s]}
        for s in RENUMBER
    ]
    return registry, hard, errors

PROFILE_DEFS = {
    "base":          "Shared trunk (RRG) + nieldk core. Always built.",
    "hf15":          "ISO15693 / NFC-V (cuu): inventory, block r/w, dump, security, SLIX, raw, images, live sniff. Makefile: ENABLE_HF15.",
    "iclass":        "iCLASS / Picopass reader (unified-new; neither fork has it). CSN read now; config/e-purse/auth/credential later. Rides the HF15 RC522-SDR transport. Makefile: ENABLE_ICLASS (requires ENABLE_HF15).",
    "st25tb_full":   "ST25TB block read/write + tear-off attack (cuu). Extends nieldk's existing read-only ST25TB_SCAN. Makefile: ENABLE_ST25TB_BLOCK, ST25TB_TEAROFF.",
    "mf1_autopwn":   "cuu's deep MIFARE Classic autopwn (darkside-step, magic-probe, collect/capture, read-sector, batch, inspect) + Type2. Makefile: ENABLE_MF1_AUTOPWN.",
    "nfc_sniff":     "Live HF14A/HF15 sniffing (cuu). Makefile: ENABLE_HF_SNIFF_LIVE.",
    "desfire_cuu":   "cuu's DESFire reader + image API (distinct from nieldk's 6012/6013 reader path). Evaluate overlap before enabling.",
    "lf_interactive":"cuu's interactive LF/T55xx combined command. nieldk already has LF_T55XX_WRITE/READ 3016/3017.",
    "slot_ext":      "cuu slot snapshot. Makefile: ENABLE_SLOT_SNAPSHOT.",
    "web":           "cuu WEB_API/WEB_EVENT host bridge + Rust CLI + web app. DEFERRED (orthogonal to firmware capability).",
    "attack_radio":  "nieldk ESB/Logitech + Zigbee/802.15.4 standalone attacks (existing STANDALONE_* flags).",
    "emrtd":         "nieldk eMRTD BAC/PACE/SM (existing; HF14B_4_EMRTD_*).",
}

BUILD_PRESETS = {
    "hf-depth":   ["base","hf15","st25tb_full","nfc_sniff","mf1_autopwn"],
    "attack":     ["base","attack_radio","mf1_autopwn"],
    "everything-that-fits": ["base","hf15","st25tb_full","nfc_sniff","mf1_autopwn","emrtd"],
    "_note": "Presets are first-draft. Final membership is gated by the nRF52840 flash ceiling and MUST be validated at compile/link time (Phase 0).",
}

def emit_md(reg):
    L = []
    L.append("# chameleon-unified — Canonical Command-ID Registry")
    L.append("")
    L.append("> **GENERATED FILE — do not hand-edit.** Regenerate with")
    L.append("> `python -I docs/unified/tools/registry_gen.py` (see that script's header).")
    L.append("> The machine-readable source of truth is `COMMAND_ID_REGISTRY.json`.")
    L.append("")
    m = reg["meta"]
    L.append(f"- Generated: `{m['generated']}`")
    L.append(f"- Authoritative source: {m['authoritative_source']}")
    L.append(f"- nieldk commands: **{m['counts']['nieldk']}** · cuu commands: **{m['counts']['cuu']}** · registry entries: **{m['counts']['registry_total']}**")
    L.append("")
    L.append("nieldk's numbering is authoritative. cuu commands are folded into free nieldk")
    L.append("ID space; where a cuu ID collided with a *different* nieldk command it was")
    L.append("renumbered (table below).")
    L.append("")
    # Renumber table
    L.append("## Renumbers (cuu → unified)")
    L.append("")
    L.append("| cuu symbol | cuu ID | unified ID | nieldk occupant at the cuu ID |")
    L.append("|---|---|---|---|")
    by_sym = {c["symbol"]: c for c in reg["commands"]}
    for cr in reg["collisions_resolved"]:
        L.append(f"| `{cr['symbol']}` | {cr['cuu_id']} | **{cr['assigned_id']}** | {cr['nieldk_occupant_at_cuu_id']} |")
    L.append("")
    L.append("## Dropped / superseded cuu commands")
    L.append("")
    L.append("| cuu symbol | cuu ID | status | reason |")
    L.append("|---|---|---|---|")
    for c in reg["commands"]:
        if c["status"] in ("dropped","superseded"):
            L.append(f"| `{c['symbol']}` | {c['id']} | {c['status']} | {c['notes']} |")
    L.append("")
    # Profiles
    L.append("## Build profiles")
    L.append("")
    for k,v in reg["profiles"].items():
        L.append(f"- **`{k}`** — {v}")
    L.append("")
    L.append("### Build presets (first-draft; flash-ceiling-gated)")
    L.append("")
    for k,v in reg["build_presets"].items():
        if k == "_note":
            L.append(f"> {v}")
        else:
            L.append(f"- **`{k}`**: {', '.join(v)}")
    L.append("")
    # Full table by range
    L.append("## Full command map")
    L.append("")
    order = ["device","hf_reader","lf_reader","hf_emulator","lf_emulator","iso14443_4","standalone","other"]
    byr = {}
    for c in reg["commands"]:
        byr.setdefault(c["range"], []).append(c)
    for rng in order:
        rows = sorted(byr.get(rng, []), key=lambda c: c["id"])
        if not rows: continue
        L.append(f"### {rng}")
        L.append("")
        L.append("| ID | symbol | origin | status | profile | notes |")
        L.append("|---|---|---|---|---|---|")
        for c in rows:
            rf = c.get("renumbered_from")
            note = c["notes"] + (f" (was cuu {rf})" if rf else "")
            L.append(f"| {c['id']} | `{c['symbol']}` | {c['origin']} | {c['status']} | {c['profile']} | {note} |")
        L.append("")
    return "\n".join(L) + "\n"

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nieldk", required=True)
    ap.add_argument("--cuu", required=True)
    ap.add_argument("--outdir", default=".")
    ap.add_argument("--check", action="store_true", help="validate only; nonzero exit on error")
    a = ap.parse_args()
    reg, hard, errors = build(a.nieldk, a.cuu)

    problems = []
    for cid, syms in hard:
        # Only a problem if the symbols are genuinely different commands.
        problems.append(f"nieldk in-file ID collision at {cid}: {syms}")
    problems += errors

    if problems:
        sys.stderr.write("REGISTRY VALIDATION PROBLEMS:\n  " + "\n  ".join(problems) + "\n")
    else:
        sys.stderr.write("registry validation: OK (no hard ID collisions, all renumber targets free)\n")

    if a.check:
        sys.exit(1 if problems else 0)

    os.makedirs(a.outdir, exist_ok=True)
    with open(os.path.join(a.outdir, "COMMAND_ID_REGISTRY.json"), "w", encoding="utf-8") as fh:
        json.dump(reg, fh, indent=2)
        fh.write("\n")
    with open(os.path.join(a.outdir, "COMMAND_ID_REGISTRY.md"), "w", encoding="utf-8") as fh:
        fh.write(emit_md(reg))
    sys.stderr.write(f"wrote COMMAND_ID_REGISTRY.json / .md to {a.outdir} "
                     f"({reg['meta']['counts']['registry_total']} entries)\n")

if __name__ == "__main__":
    main()
