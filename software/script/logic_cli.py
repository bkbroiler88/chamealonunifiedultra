#!/usr/bin/env python3
"""
logic_cli - headless driver for the Chameleon Ultra internal logic analyser.

The interactive `hw logic ...` shell (cli_hw_logic.py) can't be driven from a
non-interactive parent process; this is the same LOGIC_ARM/READ/STOP/SPI_READ
command set as a scriptable, one-shot CLI so an agent (or a Makefile) can arm a
capture, let an external event happen, then dump the edges as text / VCD.

Transport is pyserial-only (same SOF/LRC framing as smoke_hf15.py) so it needs
no other repo module beyond chameleon_enum for the command IDs. Protocol facts
are taken verbatim from docs/logic-analyzer.md, cli_hw_logic.py and
chameleon_cmd.py (logic_arm/logic_read/logic_stop/logic_spi_read); nothing here
is guessed.

Primary use (probe an EXTERNAL pin wired to a spare Chameleon GPIO):

    # arm a raw-pin capture, hold an 8 s window, dump edges + verdict
    python logic_cli.py --port COM9 capture P1.13 --ms 8000 --vcd probe.vcd

    # or split the flow when the event is driven elsewhere:
    python logic_cli.py --port COM9 arm P1.13          # firmware keeps capturing
    ...trigger the Flipper read on the CYD antenna...
    python logic_cli.py --port COM9 stop --vcd probe.vcd

Sources: hf_cs | field_led | spi | lf_oa  (internal nets), or a raw spare pin as
Px.yy (e.g. P1.13) / 0xNN. Raw pins use GPIOTE and are REJECTED by the firmware
for any pin a driver already owns (LEDs, buttons, LF pins, HF SPI, reader power);
use a genuinely spare, broken-out GPIO only.
"""

import argparse
import struct
import sys
import time

try:
    import serial  # pyserial
except ImportError:
    sys.exit("pyserial not installed: \"%s\" -m pip install pyserial" % sys.executable)

# ── Command IDs (chameleon_enum.Command) ─────────────────────────────────────
CMD_GET_GIT_VERSION   = 1017
CMD_CHANGE_DEVICE_MODE = 1001     # data b"\x01" = reader mode, b"\x00" = emulate
LOGIC_ARM      = 3037
LOGIC_READ     = 3038
LOGIC_STOP     = 3039
LOGIC_SPI_READ = 3040

STATUS_SUCCESS = 0x68             # Status.SUCCESS

NAMED = {"hf_cs": 0x00, "field_led": 0x01, "spi": 0x02, "lf_oa": 0x03}
NAME_OF = {v: k for k, v in NAMED.items()}
RATES = {16: 0, 8: 1, 4: 2, 2: 3, 1: 4}   # MHz -> prescaler
READ_CHUNK = 90                            # LOGIC_READ max 96 events/call
SPI_CHUNK = 400                            # LOGIC_SPI_READ max 480 bytes/call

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


def die(msg):
    sys.exit("logic_cli: " + msg)


# ── source token -> src byte ─────────────────────────────────────────────────
def parse_src(tok):
    t = tok.lower()
    if t in NAMED:
        return NAMED[t]
    if t.startswith("0x"):
        v = int(t, 16)
        if not (v & 0x40):
            die(f"raw src {tok} must have 0x40 set (LOGIC_SRC_RAW)")
        return v & 0xFF
    if t.startswith("p") and "." in t:            # P1.13
        port_s, pin_s = t[1:].split(".")
        port, pin = int(port_s), int(pin_s)
        if port in (0, 1) and 0 <= pin < (32 if port == 0 else 16):
            return 0x40 | (port << 5) | pin
    die(f"bad source '{tok}' (use {', '.join(NAMED)}, Px.yy, or 0xNN)")


def src_name(b, idx):
    if b in NAME_OF:
        return NAME_OF[b]
    if b & 0x40:
        port, pin = (b >> 5) & 1, b & 0x1F
        return f"P{port}.{pin}"
    return f"ch{idx}"


# ── device ───────────────────────────────────────────────────────────────────
def connect(port):
    try:
        ser = serial.Serial(port, 115200, timeout=0.2)
    except Exception as e:
        die(f"cannot open {port}: {e}")
    c, s, d = xchg(ser, CMD_GET_GIT_VERSION)
    if c is None:
        die(f"no response on {port} (is the Chameleon connected and not held by the monitor?)")
    print(f"[dev] {port}  git={d.decode(errors='replace') if d else '?'}  (status 0x{s:04x})")
    return ser


def do_arm(ser, sources, rate, merge_us, reader):
    if reader:
        xchg(ser, CMD_CHANGE_DEVICE_MODE, b"\x01")
        print("[dev] reader mode set")
    pres = RATES[rate]
    hz = 16_000_000 >> pres
    ticks = min(round(merge_us * hz / 1e6), 0xFFFF)
    payload = struct.pack("!BB", pres, len(sources)) + bytes(sources)
    if ticks:
        payload += struct.pack("!H", ticks)
    c, s, d = xchg(ser, LOGIC_ARM, payload)
    if s != STATUS_SUCCESS or not d or len(d) < 5:
        die(f"LOGIC_ARM failed (status 0x{s:04x}, {len(d) if d else 0} B) - "
            f"firmware without CONFIG_LOGIC_HOOKS, or a driver-owned raw pin?")
    init, tick_hz = struct.unpack("!BI", d[:5])
    names = [src_name(x, i) for i, x in enumerate(sources)]
    print(f"[arm] {len(sources)} ch {names} @ {tick_hz/1e6:g} MHz  init=0b{init:0{len(sources)}b}")
    return init, tick_hz, names


def read_all_edges(ser):
    events, total = [], None
    while total is None or len(events) < total:
        c, s, d = xchg(ser, LOGIC_READ, struct.pack("!HH", len(events), READ_CHUNK))
        if s != STATUS_SUCCESS or not d or len(d) < 5:
            break
        running, overflow, init, total = struct.unpack("!BBBH", d[:5])
        body, got = d[5:], 0
        for i in range(0, len(body) - 4, 5):
            ts, ev = struct.unpack("!IB", body[i:i + 5])
            events.append((ts, ev & 0x7F, ev >> 7))
            got += 1
        if got == 0:
            break
    return events, (total or 0)


def unwrap(events):
    out, base, prev = [], 0, 0
    for ts, ch, lvl in events:
        base += (ts - prev) & 0xFFFFFFFF
        prev = ts
        out.append((base, ch, lvl))
    return out


def do_stop(ser, names, tick_hz, vcd=None, want_spi=False):
    c, s, d = xchg(ser, LOGIC_STOP)
    if s != STATUS_SUCCESS or not d or len(d) < 21:
        die(f"LOGIC_STOP failed (status 0x{s:04x})")
    overflow, total, calls, *cc = struct.unpack("!BHH4I", d[:21])
    events, _tot = read_all_edges(ser)
    ev = unwrap(events)
    us = 1e6 / tick_hz if tick_hz else 1.0

    print(f"[stop] edges={total}{' (OVERFLOW/truncated)' if overflow else ''}  "
          f"handler_calls={calls}")
    print(f"[stop] per-channel last-capture stamp (0 = channel saw NO edge): "
          f"{[cc[i] for i in range(len(names))]}")

    # per-channel edge counts
    per = [0] * len(names)
    for _t, ch, _l in ev:
        if ch < len(per):
            per[ch] += 1
    for i, nm in enumerate(names):
        print(f"       ch{i} {nm:>10}: {per[i]} edge(s), seen={'yes' if cc[i] else 'NO'}")

    if ev:
        print(f"[edges] t_us  ch  lvl   (first {min(len(ev),64)} of {len(ev)})")
        last_t = {}
        for t, ch, lvl in ev[:64]:
            dt = (t - last_t[ch]) * us if ch in last_t else 0.0
            last_t[ch] = t
            print(f"        {t*us:10.2f}  {ch}  {lvl}   d={dt:8.2f}us")
        # interval histogram per channel (to spot the ~9.42us VCD grid)
        for i, nm in enumerate(names):
            ts = [t for t, ch, _ in ev if ch == i]
            if len(ts) >= 2:
                gaps = sorted((b - a) * us for a, b in zip(ts, ts[1:]))
                med = gaps[len(gaps) // 2]
                print(f"[gap] {nm}: {len(gaps)} intervals, min={gaps[0]:.2f} "
                      f"med={med:.2f} max={gaps[-1]:.2f} us")

    if vcd and ev:
        write_vcd(vcd, names, 0, tick_hz, ev)
        print(f"[vcd] wrote {vcd}")

    if want_spi:
        dump_spi(ser)

    # verdict
    any_edges = total > 0
    print("[verdict] " + ("signal PRESENT - channel(s) toggled; inspect intervals above"
                          if any_edges else
                          "FLAT - no edges on any armed channel (pin static, or not wired)"))
    return total


def dump_spi(ser):
    raw, total = b"", None
    while total is None or len(raw) < total:
        c, s, d = xchg(ser, LOGIC_SPI_READ, struct.pack("!HH", len(raw), SPI_CHUNK))
        if s != STATUS_SUCCESS or not d or len(d) < 5:
            break
        over, drops, total = struct.unpack("!BHH", d[:5])
        chunk = d[5:]
        if not chunk:
            break
        raw += chunk
    print(f"[spi] {len(raw)} log bytes")
    if raw:
        print("     " + raw.hex(" "))


def write_vcd(path, names, init, tick_hz, events):
    ids = [chr(33 + i) for i in range(len(names))]
    with open(path, "w") as f:
        f.write("$timescale 1 ps $end\n$scope module chameleon $end\n")
        for i, n in enumerate(names):
            f.write(f"$var wire 1 {ids[i]} {n} $end\n")
        f.write("$upscope $end\n$enddefinitions $end\n#0\n$dumpvars\n")
        for i in range(len(names)):
            f.write(f"{(init >> i) & 1}{ids[i]}\n")
        f.write("$end\n")
        last = -1
        for t, ch, lvl in events:
            ps = round(t * 1_000_000_000_000 / tick_hz)
            if ps != last:
                f.write(f"#{ps}\n")
                last = ps
            f.write(f"{lvl}{ids[ch]}\n")


# ── subcommands ───────────────────────────────────────────────────────────────
def cmd_info(args):
    ser = connect(args.port)
    ser.close()


def cmd_arm(args):
    ser = connect(args.port)
    sources = [parse_src(t) for t in args.sources]
    do_arm(ser, sources, args.rate, args.merge, args.reader)
    print("[arm] capture running in firmware; run 'stop' after the event.")
    ser.close()


def cmd_read(args):
    ser = connect(args.port)
    events, total = read_all_edges(ser)
    ev = unwrap(events)
    print(f"[read] {total} edge(s) in buffer, downloaded {len(ev)}")
    for t, ch, lvl in ev[:args.limit]:
        print(f"   ts={t}  ch={ch}  lvl={lvl}")
    ser.close()


def cmd_stop(args):
    ser = connect(args.port)
    names = [src_name(parse_src(t), i) for i, t in enumerate(args.sources)] if args.sources else \
            [f"ch{i}" for i in range(4)]
    tick_hz = 16_000_000 >> RATES[args.rate]
    do_stop(ser, names, tick_hz, args.vcd, args.spi)
    ser.close()


def cmd_capture(args):
    ser = connect(args.port)
    sources = [parse_src(t) for t in args.sources]
    init, tick_hz, names = do_arm(ser, sources, args.rate, args.merge, args.reader)
    print(f"[capture] ARMED - trigger the external event NOW; capturing {args.ms} ms...")
    time.sleep(args.ms / 1000.0)
    do_stop(ser, names, tick_hz, args.vcd, args.spi)
    ser.close()


def main():
    ap = argparse.ArgumentParser(description="Headless Chameleon Ultra logic-analyser driver")
    ap.add_argument("--port", default="COM9", help="serial port (default COM9)")
    sub = ap.add_subparsers(dest="action", required=True)

    sub.add_parser("info", help="connect and print git version")

    def add_src(p, with_time=False):
        p.add_argument("sources", nargs="+", help="hf_cs|field_led|spi|lf_oa|Px.yy|0xNN (<=4)")
        p.add_argument("--rate", type=int, choices=sorted(RATES), default=1, help="tick MHz (default 1)")
        p.add_argument("--merge", type=int, default=0, metavar="US", help="merge pulses closer than US us")
        p.add_argument("--reader", action="store_true", help="put device in reader mode before arming")
        if with_time:
            p.add_argument("--ms", type=int, default=8000, help="capture window ms (default 8000)")
        p.add_argument("--vcd", metavar="FILE", help="write VCD for PulseView/GTKWave")
        p.add_argument("--spi", action="store_true", help="also dump the RC522 SPI log")

    add_src(sub.add_parser("arm", help="arm and leave capturing in firmware"))
    add_src(sub.add_parser("capture", help="arm, wait --ms, stop and dump"), with_time=True)

    ps = sub.add_parser("stop", help="stop, download edges, dump")
    ps.add_argument("sources", nargs="*", help="the sources used at arm (for channel names)")
    ps.add_argument("--rate", type=int, choices=sorted(RATES), default=1)
    ps.add_argument("--vcd", metavar="FILE")
    ps.add_argument("--spi", action="store_true")

    pr = sub.add_parser("read", help="download the current edge buffer (no stop)")
    pr.add_argument("--limit", type=int, default=64)

    args = ap.parse_args()
    {"info": cmd_info, "arm": cmd_arm, "capture": cmd_capture,
     "stop": cmd_stop, "read": cmd_read}[args.action](args)


if __name__ == "__main__":
    main()
