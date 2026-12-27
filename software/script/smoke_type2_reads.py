#!/usr/bin/env python3
"""
Smoke test for the unified firmware's TYPE2_READ command on a CLONE Ultra.
Non-destructive reads only (GET_VERSION / READ / SIGNATURE / CHECK_TEARING)
against an NTAG / MIFARE Ultralight tag on the reader antenna. Self-contained
transport (pyserial only); command IDs come from chameleon_enum.

    python smoke_type2_reads.py COM9
"""
import sys, time, struct, serial
from chameleon_enum import Command, Status

SOF = 0x11
def lrc(b):
    r = 0
    for x in b:
        r = (r + x) & 0xFF
    return (0x100 - r) & 0xFF

def frame(cmd, data=b"", status=0):
    f = bytearray(struct.pack(f"!BBHHHB{len(data)}sB", SOF, 0, cmd, status, len(data), 0, data, 0))
    f[1] = lrc(f[:1])
    f[8] = lrc(f[:8])
    f[9 + len(data)] = lrc(f[:9 + len(data)])
    return bytes(f)

def xchg(ser, cmd, data=b"", status=0, timeout=3.0):
    ser.reset_input_buffer()
    ser.write(frame(cmd, data, status))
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

STORAGE = {0x0F: "NTAG213", 0x11: "NTAG215", 0x13: "NTAG216",
           0x0B: "NTAG210", 0x0E: "NTAG212"}

def main():
    if len(sys.argv) < 2:
        print("usage: python smoke_type2_reads.py COM<N>"); return 2
    port = sys.argv[1]
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] status=0x{s:04x} -> {d.decode(errors='replace')}")

        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")  # reader mode
        print("[reader mode] set")

        c, s, d = xchg(ser, int(Command.HF14A_SCAN))
        if s != OK or not d:
            print(f"[hf14a scan] NO CARD (status=0x{s:04x}). Put the NTAG on the clone's antenna.")
            return 1
        uidlen = d[0]; uid = d[1:1+uidlen]; atqa = d[1+uidlen:3+uidlen]; sak = d[3+uidlen]
        print(f"[hf14a scan] UID={uid.hex().upper()} ATQA={atqa.hex().upper()} SAK={sak:02X}")
        if sak != 0:
            print(f"    SAK=0x{sak:02X} != 0 -> not a Type-2 tag; TYPE2_READ will reject it.")
            return 1

        def t2(op, param=0, end=None, label=""):
            pl = bytes([op, param, uidlen]) + uid
            if op == 5 and end is not None:
                pl += bytes([end])
            c, s, d = xchg(ser, int(Command.TYPE2_READ), pl)
            tag = f"[TYPE2_READ op{op} {label}]"
            if s == OK:
                print(f"{tag} status=0x{s:04x} len={len(d)} -> {d.hex().upper()}")
            else:
                print(f"{tag} status=0x{s:04x} (no data)")
            return s, d

        # op0 = GET_VERSION (8 bytes)
        s, d = t2(0, label="GET_VERSION")
        if s == OK and len(d) == 8:
            model = STORAGE.get(d[6], f"storage=0x{d[6]:02X}")
            print(f"    vendor=0x{d[1]:02X} type=0x{d[2]:02X} {model} proto=0x{d[7]:02X}")

        # op1 = READ pages 0..3 (UID/lock/CC) and 4..7 (user area start)
        s, d = t2(1, 0, label="READ p0-3")
        if s == OK and len(d) >= 12:
            print(f"    page0={d[0:4].hex().upper()} page1={d[4:8].hex().upper()} "
                  f"page2(lock)={d[8:12].hex().upper()} page3(CC)={d[12:16].hex().upper()}")
        t2(1, 4, label="READ p4-7")

        # op2 = READ_SIG (32-byte ECC signature)
        t2(2, label="READ_SIG")
        # op4 = CHECK_TEARING on counter 0
        t2(4, 0, label="CHECK_TEARING")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
