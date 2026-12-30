#!/usr/bin/env python3
"""
HW smoke for ICLASS_AUTH_READ on a CLONE Ultra built with
ENABLE_HF15=1 ENABLE_ICLASS=1. pyserial-only; IDs from chameleon_enum.

    python smoke_iclass_auth.py COM9 [block] [debit|credit]

Authenticates to a legacy iCLASS/Picopass card with the leaked Standard key
(READCHECK -> reader MAC -> CHECK) and reads one block. Needs a REAL legacy
iCLASS card (or a Flipper emulating one WITH the Standard key) coupled to the
clone's HF antenna. Default block 7 (AA1 credential), debit key.

Reply (30 bytes): [0] flags (b0 SELECT, b1 e-purse, b2 auth, b3 block read),
[1] block, [2..9] CSN, [10..17] e-purse, [18..21] card MAC, [22..29] block data.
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
    block = int(sys.argv[2]) if len(sys.argv) > 2 else 7
    keytype = 1 if (len(sys.argv) > 3 and sys.argv[3].lower().startswith("c")) else 0
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        print("[reader mode] set")

        req = bytes([block & 0xFF, keytype & 0xFF])
        c, s, d = xchg(ser, int(Command.ICLASS_AUTH_READ), req)
        if s != OK or len(d) != 30:
            print(f"[ICLASS_AUTH_READ] status=0x{s:04x} len={len(d)} "
                  f"raw={d.hex().upper() if d else ''}")
            print("  (0x0001 = no tag; couple a real legacy iCLASS card)")
            return 1

        flags = d[0]
        blk = d[1]
        csn = d[2:10]
        epurse = d[10:18]
        cmac = d[18:22]
        data = d[22:30]
        print(f"[ICLASS_AUTH_READ] block {blk} (key={'credit' if keytype else 'debit'})")
        print(f"    CSN         : {csn.hex().upper()}")
        print(f"    SELECT ok   : {'yes' if flags & 1 else 'no'}")
        print(f"    e-purse read: {'yes' if flags & 2 else 'no'}  {epurse.hex().upper() if flags & 2 else ''}")
        print(f"    AUTH ok     : {'yes' if flags & 4 else 'no'}  (card MAC {cmac.hex().upper() if flags & 4 else '--'})")
        print(f"    block read  : {'yes' if flags & 8 else 'no'}  {data.hex().upper() if flags & 8 else ''}")
        print(f"    flags=0x{flags:02X}")
        if not (flags & 4):
            print("  auth did not complete -- wrong key for this card, or the "
                  "emulator doesn't honor the Standard key.")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
