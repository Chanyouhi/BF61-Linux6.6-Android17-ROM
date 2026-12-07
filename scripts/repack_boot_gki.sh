#!/usr/bin/env bash
# Repack a Boot Header v3 boot_a.img with a new KMI-compatible GKI Image.gz
# while preserving the exact existing ramdisk and v3 header metadata.
set -euo pipefail

if [ "$#" -ne 3 ]; then
  echo "Usage: $0 <existing_boot_a.img> <new_Image.gz> <output_boot_a.img>"
  exit 1
fi

python3 - "$1" "$2" "$3" << 'PYEOF'
import sys, struct

in_boot, in_kernel, out_boot = sys.argv[1], sys.argv[2], sys.argv[3]
data = open(in_boot, 'rb').read()
if data[:8] != b'ANDROID!':
    raise SystemExit('Not a valid Android boot image')

ksize, rsize, osv, hdr_sz = struct.unpack_from('<IIII', data, 8)
hdr_ver = struct.unpack_from('<I', data, 40)[0]
if hdr_ver != 3:
    raise SystemExit(f'Expected Boot Header v3, got v{hdr_ver}')

page = 4096
align = lambda x: ((x + page - 1) // page) * page
koff = align(hdr_sz)
roff = koff + align(ksize)
ramdisk = data[roff:roff+rsize]

new_k = open(in_kernel, 'rb').read()
hdr = bytearray(data[:koff])
struct.pack_into('<I', hdr, 8, len(new_k))

pad = lambda b: b + b'\x00' * (align(len(b)) - len(b))
out = bytes(hdr) + pad(new_k) + pad(ramdisk)
open(out_boot, 'wb').write(out)
print(f'Wrote {out_boot}: header_v=3, kernel={len(new_k)} B, ramdisk={len(ramdisk)} B, total={len(out)} B')
PYEOF
