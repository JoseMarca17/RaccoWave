#!/usr/bin/env python3
"""Minimal USB-Serial test client for the RaccoWave [0xAD 0xDE] binary protocol.

Compatible with NRSuite-Android FrameCodec wire format:
  [0xAD 0xDE][type:1B][id:1B][len:4B LE][payload:N bytes]
"""
import argparse
import json
import struct
import sys
import time

try:
    import serial
except ImportError:
    print("Install pyserial: pip install pyserial", file=sys.stderr)
    sys.exit(1)

MAGIC = b"\xad\xde"
TYPE_CMD = 0x01
TYPE_RESP = 0x02
TYPE_EVENT = 0x03
TYPE_BIN_STREAM = 0x04
TYPE_ACK = 0x05

HEADER_SIZE = 8
MAX_PAYLOAD = 4096


def encode_frame(frame_type: int, frame_id: int, payload: bytes) -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError(f"Payload too large: {len(payload)} > {MAX_PAYLOAD}")
    return MAGIC + struct.pack("<BBI", frame_type, frame_id & 0xFF, len(payload)) + payload


def read_frame(ser: serial.Serial, timeout: float = 3.0):
    deadline = time.time() + timeout
    buf = bytearray()
    while time.time() < deadline:
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            buf.extend(chunk)
        while True:
            idx = buf.find(MAGIC)
            if idx < 0:
                if len(buf) > 1:
                    buf = buf[-1:] if buf[-1:] == b"\xad" else bytearray()
                break
            if idx > 0:
                del buf[:idx]
            if len(buf) < HEADER_SIZE:
                break
            ftype, fid, length = struct.unpack_from("<BBI", buf, 2)
            if length > MAX_PAYLOAD:
                del buf[:1]
                continue
            total = HEADER_SIZE + length
            if len(buf) < total:
                break
            payload = bytes(buf[HEADER_SIZE:total])
            del buf[:total]
            return ftype, fid, payload
    return None


def main():
    parser = argparse.ArgumentParser(description="RaccoWave serial test client")
    parser.add_argument("--port", required=True, help="Serial port (e.g. /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("cmd", help="Command name (e.g. PING, STATUS, STOP_ALL, CC1101_INIT)")
    parser.add_argument("--args", default="{}", help="JSON args object")
    parser.add_argument("--timeout", type=float, default=5.0)
    args = parser.parse_args()

    payload_obj = {"cmd": args.cmd.upper()}
    extra = json.loads(args.args)
    if not isinstance(extra, dict):
        raise ValueError("--args must be a JSON object")
    payload_obj.update(extra)

    with serial.Serial(args.port, args.baud, timeout=0.1) as ser:
        time.sleep(0.2)
        ser.reset_input_buffer()
        raw = encode_frame(TYPE_CMD, 1, json.dumps(payload_obj, separators=(",", ":")).encode("utf-8"))
        ser.write(raw)
        frame = read_frame(ser, timeout=args.timeout)
        if not frame:
            print("TIMEOUT waiting for response", file=sys.stderr)
            sys.exit(2)
        ftype, fid, payload = frame
        print(f"type=0x{ftype:02X} id={fid} len={len(payload)}")
        if ftype in (TYPE_RESP, TYPE_EVENT, TYPE_ACK):
            print(payload.decode("utf-8", errors="replace"))
        else:
            print(payload.hex())


if __name__ == "__main__":
    main()
