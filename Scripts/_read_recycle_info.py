# -*- coding: utf-8 -*-
import datetime
import os
import struct

info = r"D:\$RECYCLE.BIN\S-1-5-21-1056548343-1969885636-393369807-1000\$ITP3G55"
data = open(info, "rb").read()
print("info_len", len(data))
print("header", data[:16].hex())
# Win10 $I format: header 8, size 8, FILETIME 8, then path utf16
if len(data) >= 24:
    size = struct.unpack_from("<Q", data, 8)[0]
    ft = struct.unpack_from("<Q", data, 16)[0]
    # FILETIME to datetime
    unix = ft / 10_000_000 - 11644473600
    print("orig_size", size)
    print("deleted_utc", datetime.datetime.utcfromtimestamp(unix).isoformat() + "Z")
    path = data[24:].decode("utf-16le", errors="ignore").rstrip("\x00")
    print("orig_path", path)
