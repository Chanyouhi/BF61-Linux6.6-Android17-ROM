#!/usr/bin/env python3
"""
Build boot_bf61_66_release.img (Enforcing + visible boot console, NO black screen)
from #33 (Route A: zero kernel rebuild, bit-exact #33 machine code & 101,729B dt_table).
"""
import gzip, hashlib, shutil, struct

SRC = "/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/boot_bf61_66_wave5_3_p6_guard_test.img"
OUT_REL = "/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/boot_bf61_66_release.img"

boot = bytearray(open(SRC, "rb").read())
ksize, kaddr, rsize, raddr, ssize, saddr, taddr, page, hdr_ver = struct.unpack_from("<9I", boot, 8)
rec_dtbo_sz = struct.unpack_from("<I", boot, 1632)[0]
dtb_sz = struct.unpack_from("<I", boot, 1648)[0]
assert hdr_ver == 2 and dtb_sz == 101729

def align(n, p): return ((n + p - 1) // p) * p
def pad(b, p):
    rem = len(b) % p
    return b if rem == 0 else b + b"\x00" * (p - rem)

k_off = page
r_off = k_off + align(ksize, page)
s_off = r_off + align(rsize, page)
rd_off = s_off + align(ssize, page)
d_off = rd_off + align(rec_dtbo_sz, page)
end_off = d_off + align(dtb_sz, page)

kernel_gz = bytes(boot[k_off:k_off+ksize])
ramdisk = bytes(boot[r_off:r_off+rsize])
second = bytes(boot[s_off:s_off+ssize])
rec_dtbo = bytes(boot[rd_off:rd_off+rec_dtbo_sz])
dtb = bytes(boot[d_off:d_off+dtb_sz])  # Keep #33 dt_table 100% intact (console=tty0 -> zero black screen!)

img = bytearray(gzip.decompress(kernel_gz))
old_suf = b" loglevel=6 clk_ignore_unused pd_ignore_unused enforcing=0 androidboot.selinux=permissive firmware_class.path=/vendor/firmware"
new_suf = b" loglevel=1 clk_ignore_unused pd_ignore_unused enforcing=1 androidboot.selinux=enforcing  firmware_class.path=/vendor/firmware"
assert len(old_suf) == len(new_suf) and img.count(old_suf) == 1
idx = img.find(old_suf)
img[idx:idx+len(old_suf)] = new_suf
assert b"enforcing=0" not in img and b"androidboot.selinux=permissive" not in img

new_kernel_gz = gzip.compress(bytes(img), compresslevel=9, mtime=0)
new_ksize = len(new_kernel_gz)

hdr = bytearray(boot[:page])
struct.pack_into("<I", hdr, 8, new_ksize)
h = hashlib.sha1()
for blob, sz in [(new_kernel_gz, new_ksize), (ramdisk, rsize), (second, ssize), (rec_dtbo, rec_dtbo_sz), (dtb, dtb_sz)]:
    h.update(blob); h.update(struct.pack("<I", sz))
hdr[576:608] = h.digest() + b"\x00" * 12

out = bytearray()
out += hdr + pad(new_kernel_gz, page) + pad(ramdisk, page)
if ssize: out += pad(second, page)
if rec_dtbo_sz: out += pad(rec_dtbo, page)
out += pad(dtb, page)
out += b"\x00" * (len(boot) - len(out))

open(OUT_REL, "wb").write(out)
print("RELEASE_V2 SHA256:", hashlib.sha256(out).hexdigest(), "LEN:", len(out))
