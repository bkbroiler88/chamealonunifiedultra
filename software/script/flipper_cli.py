#!/usr/bin/env python3
"""Minimal Flipper Zero CLI driver over USB-CDC. Reusable helper.
    python flipper_cli.py COM10 "storage list /ext/nfc"
"""
import sys, time, serial

def flipper_cmd(ser, cmd, settle=0.6, timeout=4.0):
    ser.reset_input_buffer()
    ser.write((cmd + "\r\n").encode())
    ser.flush()
    end = time.time() + timeout
    buf = b""
    last = time.time()
    while time.time() < end:
        chunk = ser.read(256)
        if chunk:
            buf += chunk
            last = time.time()
        elif time.time() - last > settle:
            break
    text = buf.decode(errors="replace")
    # Strip the echoed command and the trailing prompt.
    return text

def open_flipper(port):
    ser = serial.Serial(port, 115200, timeout=0.2)
    time.sleep(0.3)
    ser.reset_input_buffer()
    ser.write(b"\r\n")
    time.sleep(0.3)
    ser.reset_input_buffer()
    return ser

if __name__ == "__main__":
    port = sys.argv[1] if len(sys.argv) > 1 else "COM10"
    cmd = sys.argv[2] if len(sys.argv) > 2 else "help"
    ser = open_flipper(port)
    try:
        print(flipper_cmd(ser, cmd))
    finally:
        ser.close()
