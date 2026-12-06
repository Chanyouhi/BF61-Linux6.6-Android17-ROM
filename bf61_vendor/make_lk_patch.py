#!/usr/bin/env python3
import hashlib, subprocess

src = "/mnt/f/BF61/lk_a(1)"
dst = "/mnt/f/BF61/work_lk/lk_a_volup_fastboot.img"

data = bytearray(open(src, "rb").read())
assert len(data) == 1048576

off = 0x200 + 0x34b6  # MKIMG header (0x200) + lk.bin offset 0x34b6
print(f"Before @file 0x{off:x} (VA 0x480034b6): {data[off:off+4].hex()}")
assert data[off:off+4] == bytes([0x04, 0x23, 0x2b, 0x60]), "Unexpected instruction bytes!"

# Patch: movs r3, #0x4 (04 23) -> movs r3, #0x63 (63 23)  [FASTBOOT = 99 = 0x63]
data[off] = 0x63
print(f"After  @file 0x{off:x} (VA 0x480034b6): {data[off:off+4].hex()}")

open(dst, "wb").write(data)
print("Orig  SHA256:", hashlib.sha256(open(src, "rb").read()).hexdigest())
print("Patch SHA256:", hashlib.sha256(data).hexdigest())

# Also inspect preloader.bin for SBC / sec_boot clues
pl = open("/mnt/f/BF61/preloader.bin", "rb").read()
import re
for m in re.finditer(rb"[\x20-\x7e]{6,}", pl):
    s = m.group(0).decode("ascii", "ignore")
    if any(k in s.lower() for k in ["sbc", "sla", "daa", "seclib", "sec_boot", "verify fail", "img_auth"]):
        print("PL:", s)
