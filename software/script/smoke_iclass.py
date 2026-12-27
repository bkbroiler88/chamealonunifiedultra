#!/usr/bin/env python3
"""
HW smoke for ICLASS_READ_CSN on a CLONE Ultra built with
ENABLE_HF15=1 ENABLE_ICLASS=1. Non-destructive (read only).
pyserial-only transport; IDs from chameleon_enum.

    python smoke_iclass.py COM9

Needs a legacy iCLASS/Picopass card (or a Flipper emulating one) coupled to the
clone's HF antenna. Reply: [flags, CSN[8]] -- flags bit0 = SELECT ok,
bit1 = READ block0 matched. This is the first on-hardware step of the iCLASS
reader port and the check of whether a card answers single-subcarrier.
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

def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM9"
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        print("[reader mode] set")

        c, s, d = xchg(ser, int(Command.ICLASS_READ_CSN))
        if s != OK or len(d) != 9:
            print(f"[ICLASS_READ_CSN] status=0x{s:04x} len={len(d)} "
                  f"raw={d.hex().upper() if d else ''}")
            print("  (0x0001 = no tag; couple a legacy iCLASS card / Flipper iCLASS emul)")
            return 1
        flags = d[0]
        csn = d[1:9]
        print(f"[ICLASS_READ_CSN] OK  CSN={csn.hex().upper()}")
        print(f"    SELECT ok      : {'yes' if flags & 1 else 'no'}")
        print(f"    READ blk0 match: {'yes' if flags & 2 else 'no'}  (flags=0x{flags:02X})")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
