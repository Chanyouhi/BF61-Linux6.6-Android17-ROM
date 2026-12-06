import os, sys, time, struct, usb.core, usb.util, usb.backend.libusb1

be = usb.backend.libusb1.get_backend(find_library=lambda x: r"F:\BF61\mtkclient-main\libusb-1.0.dll")
dev = usb.core.find(idVendor=0x0E8D, idProduct=0x201C, backend=be)
assert dev is not None, "BF61 fastbootd (0E8D:201C) not found!"
dev.set_configuration()
cfg = dev.get_active_configuration()
intf = cfg[(0, 0)]
ep_out = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
ep_in = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)
assert ep_out is not None and ep_in is not None

# Drain any stale IN packets
for _ in range(16):
    try:
        ep_in.read(256, timeout=30)
    except Exception:
        break

def read_resp(timeout=60000):
    while True:
        data = bytes(ep_in.read(256, timeout=timeout))
        tag = data[:4].decode("ascii", "replace")
        msg = data[4:].decode("utf-8", "replace")
        if tag == "INFO":
            print("  INFO:", msg, flush=True)
            continue
        elif tag == "OKAY":
            return True, msg
        elif tag == "DATA":
            return "DATA", msg
        elif tag == "FAIL":
            return False, msg
        else:
            return False, f"UNKNOWN({tag}): {msg}"

def cmd(s, timeout=60000):
    ep_out.write(s.encode("ascii"), timeout=10000)
    return read_resp(timeout=timeout)

def flash_raw(part, path):
    sz = os.path.getsize(path)
    # Check max-download-size
    ok, mds = cmd("getvar:max-download-size")
    max_dl = int(mds, 16) if ok and mds.startswith("0x") else (int(mds) if ok and mds.isdigit() else 128*1024*1024)
    print(f"Flashing {part} ({sz} bytes, max_dl={max_dl}) from {path}", flush=True)
    if sz <= max_dl:
        t0 = time.time()
        tag, msg = cmd(f"download:{sz:08x}")
        assert tag == "DATA", f"download failed: {tag} {msg}"
        sent = 0
        with open(path, "rb") as f:
            while sent < sz:
                chunk = f.read(1024 * 1024)
                if not chunk:
                    break
                ep_out.write(chunk, timeout=30000)
                sent += len(chunk)
                if sent % (64 * 1024 * 1024) == 0 or sent == sz:
                    dt = max(time.time() - t0, 0.001)
                    print(f"  sent {sent/(1024*1024):.1f}/{sz/(1024*1024):.1f} MB ({sent/(1024*1024)/dt:.1f} MB/s)", flush=True)
        ok, msg = read_resp(timeout=60000)
        assert ok, f"download finish failed: {msg}"
        ok, msg = cmd(f"flash:{part}", timeout=300000)
        assert ok, f"flash:{part} failed: {msg}"
        dt = time.time() - t0
        print(f"  OKAY flashed {part} in {dt:.1f}s ({sz/(1024*1024)/dt:.1f} MB/s)", flush=True)
    else:
        # Sparse chunked streaming (64MB per chunk, 1MB USB-packet-aligned writes!)
        BLK = 4096
        assert sz % BLK == 0, f"Size {sz} not 4K aligned!"
        total_blks = sz // BLK
        max_chunk_blks = min((max_dl - 65536) // BLK, (64 * 1024 * 1024) // BLK)
        t0 = time.time()
        with open(path, "rb") as f:
            blk_off = 0
            part_idx = 0
            while blk_off < total_blks:
                cnt = min(max_chunk_blks, total_blks - blk_off)
                data = f.read(cnt * BLK)
                # Build contiguous sparse buffer so USB bulk writes are 1MB-aligned (no premature short packet!)
                buf = bytearray()
                chunks = []
                if blk_off > 0:
                    chunks.append((0xCAC3, blk_off, b""))
                chunks.append((0xCAC1, cnt, data))
                rest = total_blks - blk_off - cnt
                if rest > 0:
                    chunks.append((0xCAC3, rest, b""))
                buf += struct.pack("<IHHHHIIII", 0xED26FF3A, 1, 0, 28, 12, BLK, total_blks, len(chunks), 0)
                for ctype, cblks, cdata in chunks:
                    buf += struct.pack("<HHII", ctype, 0, cblks, 12 + len(cdata))
                    if cdata:
                        buf += cdata
                total_len = len(buf)
                part_idx += 1
                tag, msg = cmd(f"download:{total_len:08x}")
                assert tag == "DATA", f"sparse chunk {part_idx} download failed: {tag} {msg}"
                mv = memoryview(buf)
                pos = 0
                while pos < total_len:
                    end = min(pos + 1024 * 1024, total_len)
                    ep_out.write(mv[pos:end], timeout=30000)
                    pos = end
                ok, msg = read_resp(timeout=60000)
                assert ok, f"sparse download finish failed: {msg}"
                ok, msg = cmd(f"flash:{part}", timeout=300000)
                assert ok, f"sparse flash:{part} failed: {msg}"
                blk_off += cnt
                dt = max(time.time() - t0, 0.001)
                done_mb = blk_off * BLK / (1024 * 1024)
                tot_mb = sz / (1024 * 1024)
                print(f"  chunk {part_idx}: {done_mb:.1f}/{tot_mb:.1f} MB ({done_mb/dt:.1f} MB/s)", flush=True)
        print(f"  OKAY flashed {part} (sparse) in {time.time()-t0:.1f}s!", flush=True)

if __name__ == "__main__":
    action = sys.argv[1]
    if action == "cmd":
        ok, msg = cmd(sys.argv[2])
        print("RESULT:", ok, msg)
        sys.exit(0 if ok else 1)
    elif action == "flash":
        flash_raw(sys.argv[2], sys.argv[3])
    elif action == "erase":
        ok, msg = cmd("erase:" + sys.argv[2], timeout=120000)
        print("ERASE:", ok, msg)
        sys.exit(0 if ok else 1)
    elif action == "reboot":
        ok, msg = cmd("reboot")
        print("REBOOT:", ok, msg)
