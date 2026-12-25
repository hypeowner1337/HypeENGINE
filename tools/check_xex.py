#!/usr/bin/env python3
"""Minimal XEX sanity check: magic, flags, size. (No INSECURE_SOCKETS check:
panelka has no networking, so flags differ from yt360's 0x61 on purpose.)"""
import struct, sys, hashlib

path = sys.argv[1] if len(sys.argv) > 1 else "release/panelka.xex"
data = open(path, "rb").read()
sha = hashlib.sha256(data).hexdigest()
if data[:4] != b"XEX2":
    print(f"FAIL: {path}: bad magic {data[:4]!r}, expected XEX2")
    sys.exit(1)
flags, = struct.unpack(">I", data[4:8])
print(f"{path}: XEX2 ok, size={len(data)} bytes, module_flags=0x{flags:08X}, sha256={sha}")
if len(data) < 10000:
    print("FAIL: suspiciously small XEX")
    sys.exit(1)
print("check_xex: PASS")
