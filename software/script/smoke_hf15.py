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
    OK = int(Status.HF_TAG_OK)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[git version] {d.decode(errors='replace')}  (status 0x{s:04x})")
        xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
        print("[reader mode] set")

        # 1) INVENTORY -> get the UID (MSB-first) for the addressed commands.
        c, s, d = xchg(ser, int(Command.HF15_INVENTORY))
        if s != OK or len(d) != 12:
            print(f"[HF15_INVENTORY] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")
            return 1
        dsfid = d[1]
        uid_msb = d[2:10][::-1]          # reverse wire (LSB-first) to display/host order
        print(f"[HF15_INVENTORY] OK  DSFID={dsfid:02X}  UID={uid_msb.hex().upper()}")

        # 2) GET_SYSTEM_INFO (addressed): data = UID(8, MSB-first)
        c, s, d = xchg(ser, int(Command.HF15_GET_SYSTEM_INFO), bytes(uid_msb))
        print(f"[HF15_GET_SYSTEM_INFO] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")
        if s == OK and len(d) >= 12:
            info = d[1]
            # after flags(1)+infoflags(1)+UID(8): optional DSFID/AFI/memsize(2)/icref per bits
            at = 10
            if info & 0x01: print(f"    DSFID={d[at]:02X}"); at += 1
            if info & 0x02: print(f"    AFI={d[at]:02X}"); at += 1
            if info & 0x04:
                print(f"    blocks={d[at] + 1}  block_size={(d[at+1] & 0x1f) + 1}"); at += 2
            if info & 0x08: print(f"    IC_ref={d[at]:02X}"); at += 1

        # 3) READ_BLOCK: data = UID(8) + block(1)
        for blk in (0, 1):
            c, s, d = xchg(ser, int(Command.HF15_READ_BLOCK), bytes(uid_msb) + bytes([blk]))
            if s == OK and len(d) >= 5:
                print(f"[HF15_READ_BLOCK {blk}] OK  data={d[1:5].hex().upper()}  (raw={d.hex().upper()})")
            else:
                print(f"[HF15_READ_BLOCK {blk}] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")

        # 4) SECURITY: data = UID(8) + first(1) + count(1)
        c, s, d = xchg(ser, int(Command.HF15_SECURITY), bytes(uid_msb) + bytes([0, 8]))
        if s == OK and len(d) >= 3:
            print(f"[HF15_SECURITY 0..7] OK  status_bytes={d[1:1+8].hex().upper()}  (raw={d.hex().upper()})")
        else:
            print(f"[HF15_SECURITY 0..7] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")

        # 5) DUMP: data = UID(8) + reserved(1) + blocks(1) + block_size(1)
        blocks, width = 8, 4
        c, s, d = xchg(ser, int(Command.HF15_DUMP), bytes(uid_msb) + bytes([0, blocks, width]))
        if s == OK and len(d) >= 24:
            result = {0: "complete", 1: "partial", 2: "deadline"}.get(d[2], f"0x{d[2]:02X}")
            hdr_blocks = (d[12] << 8) | d[13]
            print(f"[HF15_DUMP] OK  result={result}  blocks={hdr_blocks}  block_size={d[14]}")
            for b in range(min(blocks, hdr_blocks)):
                unit = d[24 + b * 6: 24 + b * 6 + 6]
                known, lock = unit[0], unit[1]
                lk = {0: "?", 1: "unlocked", 2: "locked"}.get(lock, str(lock))
                print(f"    block {b}: {'read' if known else 'MISS'}  lock={lk}  data={unit[2:6].hex().upper()}")
        else:
            print(f"[HF15_DUMP] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")

        # 6) RAW: count(1) + [len(1), frame]* ; here one raw inventory frame.
        inv_frame = bytes([0x26, 0x01, 0x00])
        raw_req = bytes([1, len(inv_frame)]) + inv_frame
        c, s, d = xchg(ser, int(Command.HF15_RAW), raw_req)
        if s == OK and len(d) >= 4:
            n = d[0]
            # per sub-frame: status BE16, reply_len(1), reply bytes
            st = (d[1] << 8) | d[2]
            rlen = d[3]
            reply = d[4:4 + rlen]
            ok = "OK" if st == OK else f"0x{st:04x}"
            print(f"[HF15_RAW] OK  frames={n}  sub0: status={ok} len={rlen} reply={reply.hex().upper()}")
        else:
            print(f"[HF15_RAW] status=0x{s:04x} len={len(d)} raw={d.hex().upper() if d else ''}")
    finally:
        ser.close()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
