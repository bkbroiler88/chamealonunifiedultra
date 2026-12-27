#!/usr/bin/env python3
"""
Read-path regression for the unified firmware's MF1 commands on a CLONE Ultra.
Non-destructive: scans a MIFARE Classic tag, reads all sectors with the given
key, then runs INSPECT and MAGIC_PROBE. No writes. pyserial-only transport.

    python smoke_mf1_regress.py COM9 [keyhex]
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

def main():
    if len(sys.argv) < 2:
        print("usage: python smoke_mf1_regress.py COM<N> [keyhex]"); return 2
    port = sys.argv[1]
    key = bytes.fromhex(sys.argv[2]) if len(sys.argv) > 2 else bytes.fromhex("FFFFFFFFFFFF")
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")

        c, s, d = xchg(ser, int(Command.HF14A_SCAN))
        if s != OK or not d:
            print(f"[hf14a scan] NO CARD (0x{s:04x}). Put the MIFARE Classic fob on the antenna.")
            return 1
        uidlen = d[0]; uid = d[1:1+uidlen]; atqa = d[1+uidlen:3+uidlen]; sak = d[3+uidlen]
        print(f"[hf14a scan] UID={uid.hex().upper()} ATQA={atqa.hex().upper()} SAK={sak:02X}")

        sectors = 16  # Classic 1K
        ok = 0
        print(f"[READ_SECTOR x{sectors}  KeyA {key.hex().upper()}]")
        for sec in range(sectors):
            c, s, d = xchg(ser, int(Command.MF1_READ_SECTOR), struct.pack("!BB6s", 0x60, sec, key))
            if s == OK and len(d) == 64:
                ok += 1
                print(f"    s{sec:2d}: blk{sec*4:3d}={d[0:16].hex().upper()} trailer={d[48:64].hex().upper()}")
            else:
                print(f"    s{sec:2d}: FAIL status=0x{s:04x} len={len(d) if d else 0}")
        print(f"    -> {ok}/{sectors} sectors read")

        ident = bytes([uidlen]) + uid.ljust(10, b"\x00") + atqa + bytes([sak])  # 14 bytes
        c, s, d = xchg(ser, int(Command.MF1_INSPECT), ident + bytes([1]) + key)
        print(f"[INSPECT] status=0x{s:04x} data={d.hex().upper() if d else ''}")
        if s == OK and len(d) >= 5:
            print(f"    magic/evidence={d[0:3].hex().upper()} prng={d[3]} cred={d[4]}")

        c, s, d = xchg(ser, int(Command.MF1_MAGIC_PROBE), ident + bytes([0]))  # len 15, no key
        print(f"[MAGIC_PROBE] status=0x{s:04x} data={d.hex().upper() if d else ''}")
        if s == OK and len(d) >= 2:
            mask = struct.unpack_from("!H", d)[0]
            print(f"    magic mask=0x{mask:04X} ({'MAGIC' if mask else 'not magic'})")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
