#!/usr/bin/env bash
set -euo pipefail

SRC_V=/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/vendor_bf61_66_stage4.img
OUT_V=/mnt/f/BF61/opencode_bf61_arch_audit/patches/build_artifacts/vendor_bf61_66_stage5_enforcing.img
TMP=/var/tmp/stage5_vendor_build
rm -rf "$TMP"
mkdir -p "$TMP"

cp "$SRC_V" "$TMP/vendor.img"
debugfs -R "dump /etc/selinux/vendor_sepolicy.cil $TMP/vendor_sepolicy.cil" "$TMP/vendor.img" >/dev/null
debugfs -R "dump /etc/selinux/vendor_file_contexts $TMP/vendor_file_contexts" "$TMP/vendor.img" >/dev/null

cat << 'EOF' >> "$TMP/vendor_sepolicy.cil"

; Stage 5 Enforcing live-verified hardware fixes (2026-12-06)
(allow kernel_31_0 ttyS_device (chr_file (read write open getattr ioctl)))
(allow kernel_31_0 device_31_0 (chr_file (read write open getattr ioctl)))
(allow mtk_hal_light sysfs_31_0 (file (read write open getattr)))
(allow mtk_hal_usb sysfs_android_usb (dir (search read open getattr)))
(allow mtk_hal_usb sysfs_android_usb (file (read write open getattr)))
(allow mtk_hal_usb sysfs_android_usb (lnk_file (read getattr)))
(allow mnld sysfs_31_0 (file (read open getattr)))
EOF

if ! grep -q "bf61_haptic" "$TMP/vendor_file_contexts"; then
  printf "\n/dev/bf61_haptic\tu:object_r:audio_device:s0\n" >> "$TMP/vendor_file_contexts"
fi

# Inject updated files into ext4 image preserving mode & SELinux xattr!
debugfs -w -R "rm /etc/selinux/vendor_sepolicy.cil" "$TMP/vendor.img" >/dev/null
debugfs -w -R "write $TMP/vendor_sepolicy.cil /etc/selinux/vendor_sepolicy.cil" "$TMP/vendor.img" >/dev/null
debugfs -w -R "set_inode_field /etc/selinux/vendor_sepolicy.cil mode 0100644" "$TMP/vendor.img" >/dev/null
debugfs -w -R "ea_set /etc/selinux/vendor_sepolicy.cil security.selinux u:object_r:vendor_configs_file:s0\000" "$TMP/vendor.img" >/dev/null

debugfs -w -R "rm /etc/selinux/vendor_file_contexts" "$TMP/vendor.img" >/dev/null
debugfs -w -R "write $TMP/vendor_file_contexts /etc/selinux/vendor_file_contexts" "$TMP/vendor.img" >/dev/null
debugfs -w -R "set_inode_field /etc/selinux/vendor_file_contexts mode 0100644" "$TMP/vendor.img" >/dev/null
debugfs -w -R "ea_set /etc/selinux/vendor_file_contexts security.selinux u:object_r:vendor_configs_file:s0\000" "$TMP/vendor.img" >/dev/null

echo "=== e2fsck -f -n ==="
e2fsck -f -n "$TMP/vendor.img"

cp "$TMP/vendor.img" "$OUT_V"
cp "$TMP/vendor_sepolicy.cil" /mnt/f/BF61/opencode_bf61_arch_audit/work/wave5_3/stage5_vendor_sepolicy.cil
sha256sum "$OUT_V"
ls -la "$OUT_V"
