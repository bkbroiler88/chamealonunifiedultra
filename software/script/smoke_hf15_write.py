#!/usr/bin/env python3
"""
HW smoke for HF15_WRITE_BLOCK (2303) and HF15_UNLOCK_PRIVACY (2304) on a CLONE
Ultra built with ENABLE_HF15=1. HW-GATED: needs a REAL writable NFC-V / SLIX
tag on the clone antenna (a Flipper emulating a static image will NOT honour
writes). Both commands require reader mode.

Write flow is SAFE-BY-DEFAULT and reversible: INVENTORY -> read the target block
-> write a modified copy -> verify the read-back -> restore the original bytes.
Pass --no-restore to leave the new value in place.

    python smoke_hf15_write.py COM9 [block] [newhex8] [--no-restore]
    python smoke_hf15_write.py COM9 --unlock <password_hex8>   # SLIX privacy unlock

HF15_WRITE_BLOCK request wire: UID[8 MSB-first] + block(1) + old[4] + new[4].
  It GET_SYSTEM_INFO-checks geometry, requires the block unlocked and old==current,
  no-ops if old==new, writes, and returns the 4 read-back bytes.
HF15_UNLOCK_PRIVACY request wire: password[4] (GET_RANDOM -> SET_PASSWORD, the
  password is XOR'd against the tag's random reply by the firmware).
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
    args = sys.argv[1:]
    port = args[0] if args else "COM9"
    OK = int(Status.HF_TAG_OK)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace') if d else None}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        print("[reader mode] set")

        c, s, d = xchg(ser, int(Command.HF15_INVENTORY))
        if s != OK or len(d) != 12:
            print(f"[HF15_INVENTORY] NO TAG status=0x{s:04x} raw={d.hex().upper() if d else ''}")
            return 1
        uid = d[2:10][::-1]  # MSB-first
        print(f"[HF15_INVENTORY] OK  UID={uid.hex().upper()}")

        if "--unlock" in args:
            pw = bytes.fromhex(args[args.index("--unlock") + 1])
            assert len(pw) == 4, "password must be 4 bytes (8 hex)"
            c, s, d = xchg(ser, int(Command.HF15_UNLOCK_PRIVACY), pw)
            print(f"[HF15_UNLOCK_PRIVACY {pw.hex().upper()}] status=0x{s:04x} "
                  f"-> {'UNLOCKED' if s == OK else 'FAIL/denied'}")
            return 0 if s == OK else 1

        block = int(args[1]) if len(args) > 1 and not args[1].startswith("--") else 4
        new = bytes.fromhex(args[2]) if len(args) > 2 and not args[2].startswith("--") else None
        restore = "--no-restore" not in args

        c, s, d = xchg(ser, int(Command.HF15_READ_BLOCK), bytes(uid) + bytes([block]))
        if s != OK or len(d) < 5:
            print(f"[HF15_READ_BLOCK {block}] status=0x{s:04x} raw={d.hex().upper() if d else ''}")
            return 1
        old = d[1:5]
        print(f"[HF15_READ_BLOCK {block}] current={old.hex().upper()}")
        if new is None:
            new = bytes([old[0] ^ 0xFF]) + old[1:]  # flip one bit by default
        assert len(new) == 4, "new value must be 4 bytes (8 hex)"

        req = bytes(uid) + bytes([block]) + old + new
        c, s, d = xchg(ser, int(Command.HF15_WRITE_BLOCK), req)
        print(f"[HF15_WRITE_BLOCK {block}] {old.hex().upper()} -> {new.hex().upper()}  "
              f"status=0x{s:04x} readback={d.hex().upper() if d else ''}")
        ok = s == OK and d and bytes(d[:4]) == new
        print(f"    -> {'VERIFIED' if ok else 'write not confirmed'}")

        if ok and restore:
            req = bytes(uid) + bytes([block]) + new + old
            c, s, d = xchg(ser, int(Command.HF15_WRITE_BLOCK), req)
            print(f"[restore {block}] -> {old.hex().upper()}  status=0x{s:04x} "
                  f"readback={d.hex().upper() if d else ''}")
        return 0 if ok else 1
    finally:
        ser.close()

if __name__ == "__main__":
    raise SystemExit(main())
