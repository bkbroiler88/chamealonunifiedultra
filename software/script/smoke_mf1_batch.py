#!/usr/bin/env python3
"""
HW test for the native MF1_BATCH (2042) on a CLONE Ultra. Non-destructive:
mode 0 = batched key-check on trailer blocks, mode 1 = batched sector-read.
pyserial-only transport; IDs from chameleon_enum.

    python smoke_mf1_batch.py COM9 [keyhex]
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

def batch_body(mode, uid, entries):
    # entries: list of (block_or_sector, keytype, key_bytes)
    b = bytes([1, mode, len(uid)]) + uid + bytes([len(entries)])
    for blk, kt, key in entries:
        b += bytes([blk, kt]) + key
    return b

def parse_batch(d):
    if len(d) < 3:
        return None
    v1, mode, count = d[0], d[1], d[2]
    off = 3; rows = []
    for _ in range(count):
        if off + 4 > len(d):
            break
        st = struct.unpack_from("!H", d, off)[0]
        rlen = struct.unpack_from("!H", d, off + 2)[0]
        off += 4
        res = d[off:off + rlen]; off += rlen
        rows.append((st, rlen, res))
    return v1, mode, count, rows

def main():
    if len(sys.argv) < 2:
        print("usage: python smoke_mf1_batch.py COM<N> [keyhex]"); return 2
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
            print(f"[hf14a scan] NO CARD (0x{s:04x})."); return 1
        uidlen = d[0]; uid = d[1:1+uidlen]; sak = d[3+uidlen]
        print(f"[hf14a scan] UID={uid.hex().upper()} SAK={sak:02X}")

        # mode 0: key-check on trailer blocks of sectors 0-3 with default key,
        # plus one deliberately-wrong key to exercise the auth-fail path.
        entries0 = [(3, 0x60, key), (7, 0x60, key), (11, 0x60, key),
                    (15, 0x60, bytes.fromhex("A0A1A2A3A4A5"))]
        c, s, d = xchg(ser, int(Command.MF1_BATCH), batch_body(0, uid, entries0))
        print(f"[MF1_BATCH mode0 key-check] frame status=0x{s:04x} len={len(d)}")
        p = parse_batch(d)
        if p:
            _, _, cnt, rows = p
            for (blk, kt, k), (st, rlen, res) in zip(entries0, rows):
                verdict = "KEY OK" if st == OK else ("AUTH FAIL" if st == 0x06 else f"err 0x{st:04x}")
                print(f"    blk{blk:2d} key {k.hex().upper()} -> 0x{st:04x} {verdict}")

        # mode 1: batched sector-read of sectors 0 and 1 with default key.
        entries1 = [(0, 0x60, key), (1, 0x60, key)]
        c, s, d = xchg(ser, int(Command.MF1_BATCH), batch_body(1, uid, entries1))
        print(f"[MF1_BATCH mode1 sector-read] frame status=0x{s:04x} len={len(d)}")
        p = parse_batch(d)
        if p:
            _, _, cnt, rows = p
            for (sec, kt, k), (st, rlen, res) in zip(entries1, rows):
                print(f"    sector{sec}: 0x{st:04x} rlen={rlen}")
                for i in range(0, rlen, 16):
                    print(f"        blk{sec*4 + i//16:3d}: {res[i:i+16].hex().upper()}")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
