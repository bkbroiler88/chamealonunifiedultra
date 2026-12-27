#!/usr/bin/env python3
"""
Configure a CLONE Ultra (ENABLE_HF15 build) to EMULATE an ISO15693 / NFC-V tag
(SLIX) on a slot, so a Flipper (or any reader) can read it. Non-destructive to
other slots beyond the one chosen. pyserial-only; IDs from chameleon_enum.

    python smoke_hf15_emul.py COM9 [slot] [slix_l]
      slot   : 0-based slot index (default 0)
      slix_l : "1" to emulate SLIX-L (1500) instead of SLIX (1501)
"""
import sys, time, struct, serial
from chameleon_enum import Command, Status

SOF = 0x11
TAG_TYPE_SLIX_L = 1500
TAG_TYPE_SLIX = 1501
TAG_SENSE_HF = 2

def lrc(b):
    r = 0
    for x in b:
        r = (r + x) & 0xFF
    return (0x100 - r) & 0xFF

def frame(cmd, data=b""):
    f = bytearray(struct.pack(f"!BBHHHB{len(data)}sB", SOF, 0, cmd, 0, len(data), 0, data, 0))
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
    slot = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    ttype = TAG_TYPE_SLIX_L if (len(sys.argv) > 3 and sys.argv[3] == "1") else TAG_TYPE_SLIX
    name = "SLIX-L" if ttype == TAG_TYPE_SLIX_L else "SLIX"
    OK = int(Status.HF_TAG_OK)

    def ok(s): return s == OK or s == 0x68  # HF_TAG_OK / SUCCESS

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (0x{s:04x})")

        steps = [
            ("set slot tag type",  int(Command.SET_SLOT_TAG_TYPE),    struct.pack("!BH", slot, ttype)),
            ("factory slot data",  int(Command.SET_SLOT_DATA_DEFAULT),struct.pack("!BH", slot, ttype)),
            ("enable slot HF",     int(Command.SET_SLOT_ENABLE),      bytes([slot, TAG_SENSE_HF, 1])),
            ("set active slot",    int(Command.SET_ACTIVE_SLOT),      bytes([slot])),
            ("save slot config",   int(Command.SLOT_DATA_CONFIG_SAVE),b""),
            ("device -> tag mode", int(Command.CHANGE_DEVICE_MODE),   b"\x00"),
        ]
        all_ok = True
        for label, cmd, payload in steps:
            c, s, d = xchg(ser, cmd, payload)
            good = ok(s) if s is not None else False
            all_ok &= good
            print(f"  [{label}] status=0x{s:04x} {'OK' if good else 'FAIL'}")
            time.sleep(0.1)

        print()
        if all_ok:
            uid = "E0040110030405 06" if ttype == TAG_TYPE_SLIX else "E0040300030405 06"
            print(f"Clone now EMULATING {name} on slot {slot} (expected UID ~ {uid.replace(' ','')}).")
            print("Put the Flipper in NFC -> Read against the clone's antenna; it should")
            print("detect an ISO15693 / NFC-V tag with that UID.")
        else:
            print("One or more config steps failed -- see statuses above.")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
