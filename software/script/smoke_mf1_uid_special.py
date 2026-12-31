#!/usr/bin/env python3
"""
HW smoke for MF1_UID_SPECIAL (2041) on a CLONE Ultra, vs a magic MIFARE Classic
card that uses a non-gen1a backdoor (gen1b / gen3 / gen4 / GDM / super). This is
the ported gen3/gen4/GDM/super UID writer (rfid/reader/hf/mf1_uid.c), separate
from the gen1a MF1_UID_SET path. HW-GATED: a real magic card on the clone antenna
(a Flipper cannot emulate the magic backdoors).

SAFE BY DEFAULT: runs the firmware's non-destructive CHECK mode (data[20]=1) for
the chosen method -- it performs the real magic wakeup + block-0 read + UID verify
but writes nothing. The destructive UID write (CHECK off) runs only with --write,
and it always restores the original UID afterward.

    python smoke_mf1_uid_special.py COM9                 # GDM20 check (non-destructive)
    python smoke_mf1_uid_special.py COM9 --method 8      # GDM40_ZUID check
    python smoke_mf1_uid_special.py COM9 --write DEADBEEF # GDM20 write round-trip + restore

Method ids (mf1_uid.h): 1=GEN1B 3=GEN3 4=GEN4 6=GDM20 7=GDM40 8=GDM40_ZUID 9=SUPER_GEN1.
Only GEN3 accepts a 7-byte UID; the others are 4-byte here.

Request wire (len 21): [method][uidlen=4][old_uid[7]][new_uid[7]][password[4]][check(0/1)].
Padding beyond uidlen and the password (non-GEN4) must be zero; old_uid != new_uid is
required even in check mode. Reply on success: [uidlen] + checked-old or verified-new UID.
"""
import sys, time, struct, serial
from chameleon_enum import Command, Status

SOF = 0x11
METHODS = {1: "GEN1B", 3: "GEN3", 4: "GEN4", 6: "GDM20", 7: "GDM40", 8: "GDM40_ZUID", 9: "SUPER_GEN1"}
STATUS_NAMES = {0x00: "HF_TAG_OK", 0x01: "HF_TAG_NO", 0x02: "HF_ERR_STAT",
                0x06: "MF_ERR_AUTH", 0x60: "PAR_ERR", 0x75: "CMD_ERR"}

def lrc(b):
    r = 0
    for x in b:
        r = (r + x) & 0xFF
    return (0x100 - r) & 0xFF

def frame(cmd, data=b"", status=0):
    f = bytearray(struct.pack(f"!BBHHHB{len(data)}sB", SOF, 0, cmd, status, len(data), 0, data, 0))
    f[1] = lrc(f[:1]); f[8] = lrc(f[:8]); f[9 + len(data)] = lrc(f[:9 + len(data)])
    return bytes(f)

def xchg(ser, cmd, data=b"", timeout=5.0):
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

OK = int(Status.HF_TAG_OK)
sname = lambda s: STATUS_NAMES.get(s, f"0x{s:04x}")

def scan(ser):
    c, s, d = xchg(ser, int(Command.HF14A_SCAN))
    if s != OK or not d:
        return None
    n = d[0]
    return d[1:1 + n]

def uid_special(ser, method, old, new, check):
    """old/new are 4 bytes here; builds the 21-byte request and calls 2041."""
    payload = (bytes([method, 4]) + old + b"\x00\x00\x00"
               + new + b"\x00\x00\x00" + b"\x00\x00\x00\x00" + bytes([1 if check else 0]))
    assert len(payload) == 21, len(payload)
    c, s, d = xchg(ser, int(Command.MF1_UID_SPECIAL), payload)
    rb = d[1:1 + d[0]] if (s == OK and d) else b""
    return s, rb

def main():
    args = sys.argv[1:]
    port = args[0] if args else "COM9"
    method = int(args[args.index("--method") + 1]) if "--method" in args else 6
    write_uid = None
    if "--write" in args:
        write_uid = bytes.fromhex(args[args.index("--write") + 1])
        assert len(write_uid) == 4, "new UID must be 4 bytes (8 hex)"
        method = 6  # the write round-trip here is GDM20-only

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[fw] {d.decode(errors='replace') if d else None} (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        orig = scan(ser)
        if not orig or len(orig) != 4:
            print(f"[scan] NO 4-byte-UID card -- place the magic card on the clone antenna "
                  f"(got {orig.hex().upper() if orig else None})")
            return 1
        print(f"[scan] UID={orig.hex().upper()}")

        if write_uid is None:
            # Non-destructive check: new must differ from old even though it's unused.
            probe = bytearray(orig); probe[0] ^= 0xFF
            s, rb = uid_special(ser, method, orig, bytes(probe), check=True)
            ok = s == OK and rb == orig
            print(f"[check] method={method}({METHODS.get(method,'?')}) status=0x{s:04x} ({sname(s)}) "
                  f"readback={rb.hex().upper()}  {'OK (backdoor + blk0 read + UID verify)' if ok else 'NO'}")
            return 0 if ok else 1

        # Destructive but reversible GDM20 write round-trip.
        if write_uid == orig:
            write_uid = bytes.fromhex("CAFEBABE")
        print(f"[write] GDM20 {orig.hex().upper()} -> {write_uid.hex().upper()}")
        s, rb = uid_special(ser, 6, orig, write_uid, check=False)
        print(f"[write] status=0x{s:04x} ({sname(s)}) readback={rb.hex().upper()} "
              f"{'VERIFIED' if rb == write_uid else 'FAIL'}")
        live = scan(ser)
        print(f"[re-scan] UID now = {live.hex().upper() if live else None}")

        cur = live if (live and len(live) == 4) else write_uid
        if cur != orig:
            print(f"[restore] GDM20 {cur.hex().upper()} -> {orig.hex().upper()}")
            s2, rb2 = uid_special(ser, 6, cur, orig, check=False)
            print(f"[restore] status=0x{s2:04x} ({sname(s2)}) readback={rb2.hex().upper()} "
                  f"{'VERIFIED' if rb2 == orig else 'FAIL'}")
        final = scan(ser)
        print(f"[final] UID = {final.hex().upper() if final else None} "
              f"{'(restored OK)' if final == orig else '*** NOT restored ***'}")
        return 0 if final == orig else 1
    finally:
        ser.close()

if __name__ == "__main__":
    raise SystemExit(main())
