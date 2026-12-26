#!/usr/bin/env python3
"""
Smoke test for the unified firmware's new MF1 READ commands on a CLONE Ultra.
Non-destructive: GET_GIT_VERSION, reader mode, HF14A scan, READ_SECTOR, INSPECT.
No writes. Self-contained transport (pyserial only) to avoid the CLI's
prompt_toolkit dependency; command IDs come from chameleon_enum.

    python smoke_mf1_reads.py COM9 [sector] [keyhex]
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
        if not b:
            continue
        if b[0] != SOF:
            continue
        hdr = b + ser.read(8)
        if len(hdr) < 9:
            continue
        _, _l1, rcmd, rstatus, dlen, _l2 = struct.unpack("!BBHHHB", hdr)
        rest = ser.read(dlen + 1)
        return rcmd, rstatus, rest[:dlen]
    return None, None, None

def main():
    if len(sys.argv) < 2:
        print("usage: python smoke_mf1_reads.py COM<N> [sector] [keyhex]"); return 2
    port = sys.argv[1]
    sector = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    key = bytes.fromhex(sys.argv[3]) if len(sys.argv) > 3 else bytes.fromhex("FFFFFFFFFFFF")
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] status=0x{s:04x} -> {d.decode(errors='replace')}")

        c, s, d = xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")  # reader
        print(f"[reader mode] status=0x{s:04x}")

        c, s, d = xchg(ser, int(Command.HF14A_SCAN))
        if s != OK or not d:
            print(f"[hf14a scan] NO CARD (status=0x{s:04x}). Flipper emulating + on antenna?")
            return 1
        uidlen = d[0]; uid = d[1:1+uidlen]; atqa = d[1+uidlen:3+uidlen]; sak = d[3+uidlen]
        print(f"[hf14a scan] UID={uid.hex().upper()} ATQA={atqa.hex().upper()} SAK={sak:02X}")

        pl = struct.pack("!BB6s", 0x60, sector, key)  # Key A
        c, s, d = xchg(ser, int(Command.MF1_READ_SECTOR), pl)
        print(f"[READ_SECTOR s{sector} KeyA {key.hex().upper()}] status=0x{s:04x} len={len(d)}")
        if s == OK:
            for i in range(0, len(d), 16):
                print(f"    blk {sector*4 + i//16:3d}: {d[i:i+16].hex().upper()}")
        else:
            print("    (auth/read failed -- expected if the emulated card uses non-default keys)")

        ident = bytes([uidlen]) + uid.ljust(10, b"\x00") + atqa + bytes([sak])  # 14 bytes
        c, s, d = xchg(ser, int(Command.MF1_INSPECT), ident + bytes([1]) + key)
        print(f"[INSPECT] status=0x{s:04x} len={len(d)} data={d.hex().upper()}")
        if s == OK and len(d) >= 5:
            print(f"    magic/evidence={d[0:3].hex().upper()} prng={d[3]} cred={d[4]}")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
