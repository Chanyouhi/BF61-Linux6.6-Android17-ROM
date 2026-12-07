# Famue BF61 — Linux 6.6 GKI 2.0 & Android 17

Device repository for Famue BF61 64GB (`MT6762/MT6765`, 4 GB LPDDR3, 480×800 `AXS15260`, PowerVR GE8320, `MT6357`, `MT6631`, `MSA311`).

梵沐 BF61 设备仓库，包含设备专属内核模块、自定义 HAL、Vendor 配置、ramdisk 修改及打包脚本。

- **MT6765/MT6762 SoC kernel modules (40 modules)**: [Chanyouhi/MT6765-GKI-6.6-Kernel](https://github.com/Chanyouhi/MT6765-GKI-6.6-Kernel)
- **Legacy v1.0 monolithic Linux 6.6.163 branch**: [`v1.0-monolithic`](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/tree/v1.0-monolithic)

## Summary / 概述

- **Kernel / 内核**: Google `android15-6.6` ACK (`6.6.143-android15-8`, commit `170954b20ad9`, build `16498190`, `gki_defconfig`), no in-tree MTK/BF61 drivers.
- **Modules / 模块**: 49 out-of-tree `.ko` modules total — 31 Stage-1 in `vendor_boot_a`, 18 Stage-2 in `vendor_a` (40 SoC modules in `MT6765-GKI-6.6-Kernel` + 9 BF61 board/compat modules in this repository).
- **Boot & partitions / 启动与分区**: Boot Header v3 (`boot_a` + `vendor_boot_a`). Stock GPT, stock `lk_a`, and stock `dtbo_a` are unchanged.
- **SELinux**: Enforcing (Android 17 system and stock Recovery `sepolicy`).
- **Tested boot modes / 已验证启动模式**:
  1. Android 17 (`SELinux Enforcing`)
  2. Stock Bootloader Fastboot (`adb reboot bootloader`)
  3. `fastbootd` (`adb reboot fastboot`)
  4. Recovery UI & Recovery ADB enumeration (`adb reboot recovery`)

## Changes from v1.0 to v2.0 / 版本变更

| Item | v1.0 (`v1.0-monolithic`) | v2.0 (`main`) |
|---|---|---|
| Kernel | Monolithic Linux 6.6.163 LTS | Google `android15-6.6` ACK (`6.6.143-android15-8`, `gki_defconfig`) |
| MTK/BF61 drivers | Built-in | 49 loadable `.ko` modules (31 Stage-1 + 18 Stage-2) |
| Boot format | Boot Header v2 | Boot Header v3 (`boot_a` + `vendor_boot_a`) |
| `lk_a` / `dtbo_a` / GPT | Patched `lk_a` | Stock `lk_a`, stock `dtbo_a`, stock GPT |
| SELinux | Enforcing | Enforcing |

## Directory Structure / 目录结构

```text
BF61-Linux6.6-Android17-ROM/
├── bf61_board_modules/        # 9 BF61 board-specific and compatibility .ko module sources
│   ├── panel-famue-axs15260.c #   AXS15260 480x800 MIPI DSI panel
│   ├── axs15260_ts.c          #   AXS15260 I2C touchscreen
│   ├── bf61_lcd_led.c         #   Backlight LED class bridge
│   ├── msa311.c               #   MSA311 accelerometer (IIO)
│   ├── bq256xx_charger.c      #   BQ256xx USB charger IC
│   ├── bf61_vibrator.c        #   Speaker-based haptic (/dev/bf61_haptic + timed_output)
│   ├── bf61_ashmem.c          #   /dev/ashmem compatibility module
│   ├── bf61_ion.c             #   /dev/ion compatibility bridge for Android 12 PowerVR DDK
│   └── bf61_ged.c             #   /proc/ged compatibility bridge for PowerVR DDK
├── bf61_hals/                 # Custom C Bionic HALs (Audio, BT Audio, DRM HWC, AIDL v2 Power, IIO Sensors)
├── bf61_vendor/               # Android 17 SELinux CIL delta, file_contexts, init rc, vendor scripts
├── boot_ramdisk/              # Modified text configs from boot_a ramdisk and module load lists
├── scripts/                   # repack_boot_gki.sh (Boot Header v3 Image.gz repacker)
├── SHA256SUMS_v2.0.1.txt        # Release image checksums
└── README.md
```

## Hardware Status / 硬件状态

| Subsystem | Status | Notes |
|---|---|---|
| Display & Touch (480×800) | Working | `mediatek-drm`, `panel-famue-axs15260`, `axs15260_ts`, DRM HWC |
| GPU (PowerVR GE8320) | Working | `pvrsrvkm`, `bf61_ion`, `bf61_ged` |
| Wi-Fi & Bluetooth (MT6631) | Working | `wmt_drv`, `connadp`, `wlan_drv_gen4m`, `bt_drv_connac1x`, BT Audio HAL |
| Audio & 3.5mm Jack | Working | `snd-soc-mt6357` (ACCDET EINT0), `snd-soc-mt6765-afe`, Audio HAL |
| Haptic | Working | `bf61_vibrator` (`/dev/bf61_haptic`), muted when wired headphones are plugged in |
| Accelerometer (MSA311) | Working | `msa311` IIO driver + Sensors HAL |
| Deep Suspend | Working | `mt6765_spm_gki` (`spm_cmd2` L10 + `suspend_set_ops`) + AIDL v2 Power HAL |
| USB (ADB / MTP / Fastboot) | Working | `musb_hdrc`, `mediatek_musb`, `phy-mtk-tphy` |
| Boot Modes | Working | Android 17, stock `lk_a` Fastboot, `fastbootd`, Recovery UI |

## Flashing (v2.0.1) / 刷机步骤

Download `boot_a.img`, `vendor_boot_a.img`, `vendor_a.img`, `vbmeta_a.img`, and `SHA256SUMS_v2.0.1.txt` from [Releases (`v2.0`)](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/releases/tag/v2.0.1).

Prerequisites:
- Unlocked bootloader with stock GPT, stock `lk_a`, and stock `dtbo_a`.
- An `arm64-v8a` Android 17 / LineageOS 24.0 GSI flashed to `system_a`.
- On Windows, run `adb kill-server` immediately after `adb reboot fastboot` so `adb.exe` does not conflict with `fastboot` on USB `0e8d:201c`.

```bash
adb reboot fastboot
adb kill-server

fastboot getvar is-userspace
fastboot flash vbmeta_a      vbmeta_a.img
fastboot flash boot_a        boot_a.img
fastboot flash vendor_boot_a vendor_boot_a.img
fastboot flash vendor_a      vendor_a.img
fastboot reboot
```

## Repacking `boot_a.img` with Another GKI `Image.gz` / 替换内核镜像

To replace `Image.gz` inside `boot_a.img` with another KMI-compatible `android15-6.6` kernel while keeping the existing ramdisk:

```bash
./scripts/repack_boot_gki.sh boot_a.img new_Image.gz boot_a_new.img
```

## License & Upstream Source Attribution / 开源协议与上游源码声明

- **Linux Kernel & Android Common Kernel (`boot_a.img` / `Image.gz`)**: Licensed under the **GNU General Public License v2.0 (GPL-2.0)**. Upstream source: [Google Android Common Kernel (`kernel/common`)](https://android.googlesource.com/kernel/common), branch `android15-6.6`, commit `170954b20ad9307c64c3ce705b609f50852e65ad`, built with `gki_defconfig` (zero in-tree modifications).
- **SoC kernel modules (40 `.ko`)**: Licensed under **GPL-2.0** (with `pvrsrvkm` under **Dual MIT/GPL-2.0** and portions of `conn` under **Dual BSD/GPL-2.0**). Full source in [Chanyouhi/MT6765-GKI-6.6-Kernel](https://github.com/Chanyouhi/MT6765-GKI-6.6-Kernel).
- **BF61 board modules (`bf61_board_modules/`, 9 `.ko`)**: Licensed under **GPL-2.0** (see [`LICENSE`](LICENSE)).
- **Custom userspace HALs (`bf61_hals/`)**: Licensed under **Apache-2.0** (see [`bf61_hals/LICENSE`](bf61_hals/LICENSE)).
