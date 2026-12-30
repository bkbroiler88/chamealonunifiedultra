#!/usr/bin/env python3
"""
HW harness for the ST25TB / SRIX reader WRITE + counter TEAR-OFF on a CLONE Ultra
built with ENABLE_ST25TB_BLOCK=1 ENABLE_ST25TB_TEAROFF=1. HW-GATED: a real ST25TB
family tag (e.g. SRIX4K) must be coupled to the clone antenna.

  python smoke_st25tb_tearoff.py COM9 scan
  python smoke_st25tb_tearoff.py COM9 write <block> <newhex8>        # EEPROM block (SRIX4K >=7)
  python smoke_st25tb_tearoff.py COM9 reset-check <block> <value_u32>  # non-destructive field-cycle check
  python smoke_st25tb_tearoff.py COM9 run <block> <target_u32> <duration_s>  # DESTRUCTIVE attack

The counter tear-off is DESTRUCTIVE and irreversible on an OTP count-down counter
block -- only run it on a disposable tag you own. See ST25TB_TEAROFF_TEST_PLAN.md.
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
def xchg(ser, cmd, data=b"", timeout=5.0):
    ser.reset_input_buffer(); ser.write(frame(cmd, data))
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

OK = int(Status.HF_TAG_OK)
U32 = lambda b: struct.unpack_from("<I", b)[0]
LE  = lambda v: struct.pack("<I", v & 0xFFFFFFFF)

def scan(ser):
    xchg(ser, int(Command.CHANGE_DEVICE_MODE), b"\x01")
    c, s, d = xchg(ser, int(Command.ST25TB_SCAN))
    if s != OK or len(d) < 11:
        print(f"[scan] NO TAG status=0x{s:04x} raw={d.hex().upper() if d else ''}")
        return None
    uid = d[0:8]; chip = d[8]; known = d[9]; total = d[10]
    blocks = [d[11 + i*4: 15 + i*4] for i in range((len(d) - 11) // 4)]
    print(f"[scan] UID={uid.hex().upper()} chip=0x{chip:02X} known={known} total_blocks={total}")
    for i, blk in enumerate(blocks):
        tag = " (system)" if i == total - 1 and total else ""
        print(f"    block {i:3d}: {blk.hex().upper()}  (u32={U32(blk)}){tag}")
    return uid

OUTCOMES = ["SUCCESS", "CANCELLED", "DURATION_EXPIRED", "UNSUPPORTED", "TAG_LOST", "TRANSPORT_ERROR"]

def show_tearoff_result(d):
    if not d or len(d) < 24:
        print(f"    short result: {d.hex().upper() if d else ''}"); return
    outcome = d[0]; valid = d[1]; cleanup = d[2]; flags = d[3]
    value = U32(d[4:8]); initial = U32(d[8:12])
    req_off = U32(d[12:16]); off_on = U32(d[16:20])
    stage = d[20]; attempts = d[21]; rstatus = d[22] | (d[23] << 8)
    name = OUTCOMES[outcome] if outcome < len(OUTCOMES) else f"0x{outcome:02X}"
    print(f"    outcome={name} valid={valid} cleanup={cleanup} flags=0x{flags:02X}")
    print(f"    value={value} (0x{value:08X})  initial={initial} (0x{initial:08X})")
    print(f"    req_to_off={req_off} cyc  off_to_on={off_on} cyc  read_stage={stage} attempts={attempts} read_status=0x{rstatus:04x}")

def main():
    port, op = sys.argv[1], sys.argv[2]
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        c, s, d = xchg(ser, int(Command.GET_GIT_VERSION))
        print(f"[fw] {d.decode(errors='replace') if d else None}")
        uid = scan(ser)
        if uid is None:
            return 1
        if op == "scan":
            return 0
        if op == "write":
            block = int(sys.argv[3]); new = bytes.fromhex(sys.argv[4]); assert len(new) == 4
            c, s, d = xchg(ser, int(Command.ST25TB_SCAN))  # re-read current via scan dump
            cur = d[11 + block*4: 15 + block*4]
            print(f"[write] block {block}: {cur.hex().upper()} -> {new.hex().upper()}")
            req = uid + bytes([block]) + cur + new
            c, s, d = xchg(ser, int(Command.ST25TB_WRITE_BLOCK), req)
            print(f"[write] status=0x{s:04x} readback={d.hex().upper() if d else ''} "
                  f"{'VERIFIED' if s == OK and d[:4] == new else 'FAIL'}")
            # restore
            req = uid + bytes([block]) + new + cur
            c, s, d = xchg(ser, int(Command.ST25TB_WRITE_BLOCK), req)
            print(f"[restore] status=0x{s:04x} -> {cur.hex().upper()}")
            return 0
        if op == "reset-check":
            block = int(sys.argv[3]); value = int(sys.argv[4])
            req = bytes([0xA0]) + uid + bytes([block]) + LE(value) + bytes([4, 0]) + LE(500)
            assert len(req) == 20, len(req)
            print(f"[reset-check] block {block} expect u32={value} (non-destructive field cycle)")
            c, s, d = xchg(ser, int(Command.ST25TB_TEAROFF), req, timeout=15.0)
            print(f"[reset-check] status=0x{s:04x}")
            show_tearoff_result(d)
            return 0
        if op == "run":
            block = int(sys.argv[3]); target = int(sys.argv[4]); dur_ms = int(sys.argv[5]) * 1000
            req = bytes([0xA0]) + uid + bytes([block]) + LE(target) + bytes([0, 22]) + LE(dur_ms)
            assert len(req) == 20, len(req)
            print(f"[run] block {block} target u32={target} (0x{target:08X}) duration={dur_ms//1000}s -- DESTRUCTIVE")
            c, s, d = xchg(ser, int(Command.ST25TB_TEAROFF), req, timeout=dur_ms/1000.0 + 30.0)
            print(f"[run] status=0x{s:04x}")
            show_tearoff_result(d)
            return 0
        print("unknown op"); return 2
    finally:
        ser.close()

if __name__ == "__main__":
    raise SystemExit(main())
