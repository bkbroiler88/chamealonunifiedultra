#!/usr/bin/env python3
"""
HW smoke for ICLASS_DECODE_WIEGAND (2317) on a CLONE Ultra built with
ENABLE_ICLASS=1. Pure compute -- NO CARD NEEDED. Feeds known iCLASS block-7
credential bytes to the firmware's decoder and checks it returns the same
facility code / card number the host KAT does.

The block-7 vectors below were emitted by the in-tree wiegand.c pack() (the
exact code the firmware runs), wrapped with the HID sentinel '1' just above the
payload MSB, exactly as a real iCLASS block 7. Regenerate them with the host
KAT in docs/unified/port-staging / the emit_b7 harness if the formats change.

    python smoke_iclass_wiegand.py COM9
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

def xchg(ser, cmd, data=b"", timeout=3.0):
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

# (name, block7 hex (8 bytes, big-endian), expected FC, expected CN)
VECTORS = [
    ("H10301", "0000000006F764DD", 123,    45678),
    ("H10306", "0000000407D1A862", 1000,   54321),
    ("C1K35S", "0000000D0003C481", 2048,   123456),
    ("SIE36",  "0000001B0D41A863", 100000, 54321),
    ("H10304", "0000003FDE8C3500", 65000,  400000),
]

def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM9"
    ser = serial.Serial(port, 115200, timeout=0.2)
    fails = 0
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace') if d else None}  (status 0x{s:04x})")
        for name, b7hex, fc, cn in VECTORS:
            c, s, d = xchg(ser, int(Command.ICLASS_DECODE_WIEGAND), bytes.fromhex(b7hex))
            if s not in (0x00, 0x68) or not d or len(d) < 23:
                print(f"  [FAIL] {name:7s} status=0x{s:04x} raw={d.hex().upper() if d else ''}")
                fails += 1
                continue
            valid, length, fmt = d[0], d[1], d[2]
            gfc = struct.unpack_from("!I", d, 3)[0]
            gcn = struct.unpack_from("!Q", d, 7)[0]
            ok = valid == 1 and gfc == fc and gcn == cn
            print(f"  [{'ok' if ok else 'FAIL'}] {name:7s} valid={valid} len={length} fmt={fmt}  "
                  f"FC={gfc} CN={gcn}  (want FC={fc} CN={cn})")
            if not ok:
                fails += 1
        print(f"\n{'ALL PASS' if fails == 0 else 'FAILED'} ({fails} failure{'s' if fails != 1 else ''})")
    finally:
        ser.close()
    return 1 if fails else 0

if __name__ == "__main__":
    raise SystemExit(main())
