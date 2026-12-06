#!/usr/bin/env bash
set -euo pipefail

SRC_C=/mnt/f/BF61/linux66_port/hals/power_aidl_bf61.c
STUBS=/var/tmp/bf61_linux66/p5a_stubs/arm64
OUT_BIN=/mnt/f/BF61/linux66_port/out/p5a_hals/bin/power_aidl_bf61
SRC_V=/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/vendor_bf61_66_stage5_enforcing.img
OUT_V=/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/vendor_bf61_66_stage6_clean.img
TMP=/var/tmp/stage6_vendor_build

mkdir -p "$(dirname "$OUT_BIN")" "$TMP/stubs"

# Build minimal Bionic libc.so stub with __libc_init + strlen
cat << 'EOF' > "$TMP/stubs/libc_stub.c"
void __libc_init(void *raw_args, void (*onexit)(void), int (*slingshot)(int, char **, char **), void *structors) { (void)raw_args;(void)onexit;(void)slingshot;(void)structors; }
unsigned long strlen(const char *s) { (void)s; return 0; }
EOF
aarch64-linux-gnu-gcc -shared -fPIC -nostdlib -Wl,-soname,libc.so -o "$TMP/stubs/libc.so" "$TMP/stubs/libc_stub.c"
cp "$STUBS/libdl.so" "$STUBS/liblog.so" "$TMP/stubs/"

# Standard Android Bionic aarch64 crtbegin_dynamic (_start -> __libc_init(sp, NULL, main, &structors))
cat << 'EOF' > "$TMP/crt_bionic.S"
.text
.global _start
.type _start, %function
_start:
    mov x0, sp
    mov x1, #0
    adrp x2, main
    add  x2, x2, :lo12:main
    adrp x3, __bf61_structors
    add  x3, x3, :lo12:__bf61_structors
    b __libc_init

.section .rodata
.align 3
__bf61_structors:
    .quad 0
    .quad 0
    .quad 0
    .quad 0
EOF

echo "=== 1. COMPILE PURE-C BIONIC AIDL POWER HAL ==="
aarch64-linux-gnu-gcc -O2 -Wall -Wextra -fPIE -pie \
  -nostdlib -Wl,--dynamic-linker=/system/bin/linker64 \
  -Wl,-z,relro -Wl,-z,now \
  -L"$TMP/stubs" \
  -o "$OUT_BIN" "$TMP/crt_bionic.S" "$SRC_C" \
  -lc -ldl -llog

aarch64-linux-gnu-strip --strip-unneeded "$OUT_BIN"
readelf -d "$OUT_BIN" | grep -E "NEEDED"
readelf -l "$OUT_BIN" | grep "Requesting program interpreter"
ls -lh "$OUT_BIN"

echo "=== 2. INJECT INTO STAGE 6 VENDOR_A (POWER HAL + DISABLE AAL) ==="
cp "$SRC_V" "$TMP/vendor.img"

debugfs -w -R "rm /bin/hw/vendor.mediatek.hardware.mtkpower@1.0-service" "$TMP/vendor.img" >/dev/null
debugfs -w -R "write $OUT_BIN /bin/hw/vendor.mediatek.hardware.mtkpower@1.0-service" "$TMP/vendor.img" >/dev/null
debugfs -w -R "set_inode_field /bin/hw/vendor.mediatek.hardware.mtkpower@1.0-service mode 0100755" "$TMP/vendor.img" >/dev/null
debugfs -w -R "set_inode_field /bin/hw/vendor.mediatek.hardware.mtkpower@1.0-service gid 2000" "$TMP/vendor.img" >/dev/null
debugfs -w -R "ea_set /bin/hw/vendor.mediatek.hardware.mtkpower@1.0-service security.selinux u:object_r:mtk_hal_power_exec:s0\000" "$TMP/vendor.img" >/dev/null

cat << 'EOF' > "$TMP/pq.rc"
service pq-2-2 /vendor/bin/hw/vendor.mediatek.hardware.pq@2.2-service
    class main
    user system
    group system graphics
    capabilities SYS_NICE
    disabled
EOF
debugfs -w -R "rm /etc/init/vendor.mediatek.hardware.pq@2.2-service.rc" "$TMP/vendor.img" >/dev/null
debugfs -w -R "write $TMP/pq.rc /etc/init/vendor.mediatek.hardware.pq@2.2-service.rc" "$TMP/vendor.img" >/dev/null
debugfs -w -R "set_inode_field /etc/init/vendor.mediatek.hardware.pq@2.2-service.rc mode 0100644" "$TMP/vendor.img" >/dev/null
debugfs -w -R "ea_set /etc/init/vendor.mediatek.hardware.pq@2.2-service.rc security.selinux u:object_r:vendor_configs_file:s0\000" "$TMP/vendor.img" >/dev/null

echo "=== 3. VERIFY e2fsck -f -n ==="
e2fsck -f -n "$TMP/vendor.img"

cp "$TMP/vendor.img" "$OUT_V"
sha256sum "$OUT_V"
ls -lh "$OUT_V"
