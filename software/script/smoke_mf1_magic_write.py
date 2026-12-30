#!/usr/bin/env python3
"""
HW smoke for the MF1 magic-write batch on a CLONE Ultra, vs a MAGIC MIFARE
Classic card (gen1a / gen2 / GDM). HW-GATED: needs a real magic card on the
clone antenna (a Flipper cannot emulate the magic backdoors).

SAFE BY DEFAULT: runs MAGIC_PROBE (2050) + INSPECT (2040, read-only) and a
BLOCK0_SET (2038) CHECK-ONLY probe (the firmware's non-writing mode). The
destructive UID_SET (2033) round-trip runs only with --write <newuid_hex8>,
and it restores the original UID afterward unless --no-restore is given.

    python smoke_mf1_magic_write.py COM9                      # read-only probe + block0 gate check
    python smoke_mf1_magic_write.py COM9 --write DEADBEEF     # + gen1a UID_SET round-trip

UID_SET gen1a wire (len 15): [uidlen=4] + cur_uid[4]+3pad + new_uid[4]+3pad.
BLOCK0_SET check wire (len 60): [model] [uidlen=4] cur_uid[4] 000 0 gen(0)
  key/zeros[16] before_block0[16] after_block0[16] checkonly(1). The gen1a/gen2
  gate refuses a card reporting any other magic flag (e.g. GDM) with CMD_ERR 0x75,
  before any write.
"""
import sys, time, struct, serial
from chameleon_enum import Command, Status

SOF = 0x11
MAGIC_BITS = {
    0: "GEN1A", 1: "GEN1B", 2: "GEN2", 3: "UNFUSED", 4: "SUPER_GEN1",
    5: "SUPER_GEN2", 7: "GEN3", 8: "GTU", 9: "GDM_AUTH", 10: "QL88",
    11: "GDM_20", 12: "GDM_40", 13: "GDM_ZUID",
}
def lrc(b):
    r = 0
    for x in b:
        r = (r + x) & 0xFF
    return (0x100 - r) & 0xFF

def frame(cmd, data=b"", status=0):
    f = bytearray(struct.pack(f"!BBHHHB{len(data)}sB", SOF, 0, cmd, status, len(data), 0, data, 0))
    f[1] = lrc(f[:1]); f[8] = lrc(f[:8]); f[9 + len(data)] = lrc(f[:9 + len(data)])
    return bytes(f)

def xchg(ser, cmd, data=b"", timeout=4.0):
    ser.reset_input_buffer()
    ser.write(frame(cmd, data))
    end = time.time() + timeout
    while time.time() < end:
        b = ser.read(1)
        if not b or b[0] != SOF:
            continue
        hdr = b + ser.read(8)
        if len(hdr) < 9:
            continue
        _, _l1, rcmd, rstatus, dlen, _l2 = struct.unpack("!BBHHHB", hdr)
        rest = ser.read(dlen + 1)
        return rcmd, rstatus, rest[:dlen]
    return None, None, None

MODEL_FOR_SAK = {0x08: 1, 0x09: 5, 0x18: 7}  # classic_model_check sak -> model

def scan(ser):
    c, s, d = xchg(ser, int(Command.HF14A_SCAN))
    if s != int(Status.HF_TAG_OK) or not d:
        return None
    n = d[0]
    return {"uidlen": n, "uid": d[1:1+n], "atqa": d[1+n:3+n], "sak": d[3+n]}

def uid_set_gen1a(ser, cur, new):
    payload = bytes([4]) + cur + b"\x00\x00\x00" + new + b"\x00\x00\x00"
    c, s, d = xchg(ser, int(Command.MF1_UID_SET), payload)
    rb = d[1:1+d[0]] if (s == int(Status.HF_TAG_OK) and d) else b""
    return s, rb

def main():
    args = sys.argv[1:]
    port = args[0] if args else "COM9"
    OK = int(Status.HF_TAG_OK)
    new_uid = None
    if "--write" in args:
        new_uid = bytes.fromhex(args[args.index("--write") + 1])
        assert len(new_uid) == 4, "new UID must be 4 bytes (8 hex)"
    restore = "--no-restore" not in args
    key = bytes.fromhex("FFFFFFFFFFFF")

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace') if d else None}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        t = scan(ser)
        if not t:
            print("[scan] NO CARD -- place the magic card on the clone antenna")
            return 1
        print(f"[scan] UID={t['uid'].hex().upper()} ATQA={t['atqa'].hex().upper()} SAK={t['sak']:02X}")
        ident = bytes([t["uidlen"]]) + t["uid"].ljust(10, b"\x00") + t["atqa"] + bytes([t["sak"]])

        c, s, d = xchg(ser, int(Command.MF1_INSPECT), ident + bytes([1]) + key)
        if s == OK and len(d) >= 5:
            print(f"[INSPECT] evidence={d[0:3].hex().upper()} prng={d[3]} cred={d[4]}")

        c, s, d = xchg(ser, int(Command.MF1_MAGIC_PROBE), ident + bytes([0]))
        if s == OK and len(d) >= 2:
            mask = struct.unpack_from("!H", d)[0]
            names = [v for k, v in MAGIC_BITS.items() if mask & (1 << k)]
            print(f"[MAGIC_PROBE] mask=0x{mask:04X} -> {'MAGIC: ' + '+'.join(names) if mask else 'NOT magic'}")
        else:
            print(f"[MAGIC_PROBE] status=0x{s:04x}")
            mask = 0

        # BLOCK0_SET check-only (non-destructive): exercises the gen1a/gen2 gate.
        model = MODEL_FOR_SAK.get(t["sak"], 1)
        bcc = t["uid"][0] ^ t["uid"][1] ^ t["uid"][2] ^ t["uid"][3] if t["uidlen"] == 4 else 0
        blk0 = (t["uid"] + bytes([bcc]) + b"\x00" * 11) if t["uidlen"] == 4 else b"\x00" * 16
        payload = (bytes([model, 4]) + (t["uid"] if t["uidlen"] == 4 else b"\x00" * 4)
                   + b"\x00\x00\x00" + b"\x00" + b"\x00" + b"\x00" * 16 + blk0 + blk0 + bytes([1]))
        c, s, d = xchg(ser, int(Command.MF1_BLOCK0_SET), payload)
        if s == 0x75:
            print("[BLOCK0_SET check-only] CMD_ERR 0x75 at gen1a/gen2 gate -- card refused (likely GDM), no write")
        elif s == OK:
            print(f"[BLOCK0_SET check-only] gate OK, current block0={d.hex().upper()} (a real write would be allowed)")
        else:
            print(f"[BLOCK0_SET check-only] status=0x{s:04x}")

        if new_uid is not None and t["uidlen"] == 4:
            if not (mask & (1 << 0)):
                print("[UID_SET] skipped -- card did not report GEN1A")
            else:
                cur = t["uid"]
                s, rb = uid_set_gen1a(ser, cur, new_uid)
                print(f"[UID_SET] {cur.hex().upper()} -> {new_uid.hex().upper()} status=0x{s:04x} "
                      f"readback={rb.hex().upper()}  {'VERIFIED' if rb == new_uid else 'FAIL'}")
                t2 = scan(ser)
                if t2:
                    print(f"[re-scan] UID={t2['uid'].hex().upper()}")
                if rb == new_uid and restore:
                    s, rb = uid_set_gen1a(ser, new_uid, cur)
                    print(f"[restore] -> {cur.hex().upper()} status=0x{s:04x} readback={rb.hex().upper()}")
        return 0
    finally:
        ser.close()

if __name__ == "__main__":
    raise SystemExit(main())
