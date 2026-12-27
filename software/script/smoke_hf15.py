#!/usr/bin/env python3
"""
HW smoke for HF15_INVENTORY (ISO15693 / NFC-V) on a CLONE Ultra built with
ENABLE_HF15=1. Non-destructive. pyserial-only transport; IDs from chameleon_enum.

    python smoke_hf15.py COM9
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
    reps = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        print("[reader mode] set")

        for i in range(reps):
            c, s, d = xchg(ser, int(Command.HF15_INVENTORY))
            if c is None:
                print(f"[HF15_INVENTORY #{i}] NO RESPONSE (timeout)")
                continue
            tag = f"[HF15_INVENTORY #{i}]"
            if s == OK and len(d) == 12:
                # ISO15693 inventory response: flags, DSFID, UID[8] (LSB-first), CRC[2]
                dsfid = d[1]
                uid_wire = d[2:10]
                uid = uid_wire[::-1]  # display MSB-first
                print(f"{tag} OK  DSFID={dsfid:02X}  UID={uid.hex().upper()}  "
                      f"(wire {uid_wire.hex().upper()})  raw={d.hex().upper()}")
            else:
                print(f"{tag} status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")
            time.sleep(0.2)
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
