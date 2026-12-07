# Famue BF61 — Pure GKI 2.0 (Android 15 · Linux 6.6) & Android 17 ROM

> **v2.0 Pure GKI 2.0 Modular Architecture** for **Famue (梵沐) BF61 64GB** (`MT6762/MT6765`, 8× Cortex-A53, 4 GB LPDDR3, 480×800 `AXS15260` TDDI, PowerVR Rogue GE8320, `MT6357` PMIC/Audio, `MT6631` Wi-Fi/BT, `MSA311` G-sensor).
>
> **SoC Platform Kernel Modules Repository (40 MT6765/MT6762 Generic Modules):**
> 👉 [**Chanyouhi/MT6765-GKI-6.6-Kernel**](https://github.com/Chanyouhi/MT6765-GKI-6.6-Kernel)
>
> *Looking for the legacy `v1.0` monolithic Linux 6.6.163 LTS kernel tree? It is preserved intact on the [`v1.0-monolithic`](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/tree/v1.0-monolithic) branch.*

---

## 中文总览 (`v2.0` 纯 GKI 2.0 正式版)

`v2.0` 将 BF61 彻底重构为 **纯 GKI 2.0 模块化架构**：
- **100% 纯净 Google 官方 GKI 2.0 内核**：基于 Google 官方 `android15-6.6` ACK（`6.6.143-android15-8`，commit `170954b20ad9`，build `16498190`，`gki_defconfig`），**内核本体 0 个联发科/BF61 内置驱动**。
- **双仓库极限解耦**：
  - **40 个 MT6765/MT6762 平台通用 `.ko` 驱动** 独立维护在 [**Chanyouhi/MT6765-GKI-6.6-Kernel**](https://github.com/Chanyouhi/MT6765-GKI-6.6-Kernel)（其他同芯片设备可直接复用）；
  - **9 个 BF61 专属板级 `.ko` 驱动 + 5 套纯 C HAL + Android 17 `Enforcing` Vendor + 刷机镜像** 全部集中在本仓库。
- **零侵入底层安全边界**：**0 GPT 分区表改动**、**0 原厂 `lk_a` 改动**、**0 原厂 `dtbo_a` 改动**、**100% 原厂 `Enforcing` SELinux 策略**（Android 17 主系统 + Recovery 双 `Enforcing`）。
- **四大启动模式全部实机验证通过**：
  1. **Android 17 主系统**（`SELinux Enforcing`，49 个外部 `.ko`：31 Stage-1 + 18 Stage-2，8 只企鹅 + 实时启动日志，6.7 秒干净重启）；
  2. **原厂 Bootloader Fastboot**（`adb reboot bootloader` -> 屏幕左下角 `=> FASTBOOT mode...`，`0e8d:201c`，`lk_a` 自动清标志位零循环风险）；
  3. **`fastbootd` 图形刷机模式**（`adb reboot fastboot` -> `Android Fastboot` 菜单，音量/电源键正常，USB 1.28 秒高速刷机）；
  4. **Recovery 图形界面 + Recovery ADB 枚举**（`adb reboot recovery` -> 菜单正常显示与操作，`0123456789ABCDEF recovery` 枚举正常，原厂 `user` `Enforcing` 策略未改动）。

---

## `v1.0` vs `v2.0` Architecture Comparison / 架构演进对比

| Feature / 特性 | `v1.0` (Monolithic LTS) | `v2.0` (Pure GKI 2.0) |
|---|---|---|
| **Kernel Base** | Custom monolithic Linux 6.6.163 LTS | **Official Google `android15-6.6` ACK (`6.6.143-android15-8`, `gki_defconfig`)** |
| **Built-in MTK/BF61 Drivers** | Built directly into `Image.gz` | **0 built-in** (all **49 drivers** as external `.ko` modules: 31 S1 + 18 S2) |
| **Boot Image Format** | Legacy Boot Header v2 | **GKI 2.0 Boot Header v3** (`boot_a` + `vendor_boot_a` 384 KB) |
| **GPT / `lk_a` / `dtbo_a`** | Patched `lk_a` | **0 GPT changes · 0 `lk_a` changes · 100% untouched stock `dtbo_a`** |
| **4 Boot Modes** | Main + patched `lk_a` | **Android 17 + Stock Bootloader Fastboot + `fastbootd` + Recovery UI/ADB** |
| **SELinux** | Enforcing | **100% Enforcing** (Android 17 + untouched stock `user` Recovery `sepolicy`) |

---

## Repository Layout / 仓库目录结构

```text
BF61-Linux6.6-Android17-ROM/
├── bf61_board_modules/        # All 9 BF61 board-specific & device-compat .ko module sources + Makefile
│   ├── panel-famue-axs15260.c #   480x800 AXS15260 MIPI DSI LCD panel
│   ├── axs15260_ts.c          #   AXS15260 I2C TDDI touchscreen
│   ├── bf61_lcd_led.c         #   Display backlight LED class bridge
│   ├── msa311.c               #   MSA311 3-axis accelerometer (IIO)
│   ├── bq256xx_charger.c      #   BQ256xx USB battery charger IC
│   ├── bf61_vibrator.c        #   Speaker-simulated haptic (/dev/bf61_haptic + timed_output)
│   ├── bf61_ashmem.c          #   Legacy /dev/ashmem compatibility module
│   ├── bf61_ion.c             #   /dev/ion bridge for Android 12 PowerVR user-space DDK
│   └── bf61_ged.c             #   /proc/ged bridge for PowerVR user-space DDK
├── bf61_hals/                 # 5 custom pure-C Bionic HALs (Audio, BT Audio, DRM HWC, AIDL v2 Power, IIO Sensors)
├── bf61_vendor/               # Android 17 Enforcing SELinux delta CIL, file_contexts, bf61_linux66.rc, build scripts
├── boot_ramdisk/              # Exact 7 modified text configs in boot_a ramdisk + 31/18 module load manifests
├── scripts/                   # Portable GKI Image.gz kernel repack script (repack_boot_gki.sh)
├── SHA256SUMS_v2.0.txt        # Verified SHA-256 checksums for all v2.0 release images
└── README.md
```

---

## Hardware Support Matrix / 硬件实机验证清单

| Subsystem / 子系统 | Status | Implementation / 实现方式 |
|---|---|---|
| **Display & Touch (480×800)** | ✅ Working | `mediatek-drm.ko` + `panel-famue-axs15260.ko` + `axs15260_ts.ko` + pure-C DRM HWC |
| **GPU (PowerVR GE8320)** | ✅ Working | `pvrsrvkm.ko` + `bf61_ion.ko` + `bf61_ged.ko` |
| **Wi-Fi & Bluetooth (MT6631)** | ✅ Working | `wmt_drv` + `connadp` + `wlan_drv_gen4m` + `bt_drv_connac1x` + pure-C BT Audio HAL |
| **Audio & 3.5mm Headphone** | ✅ Working | `snd-soc-mt6357` (PMIC ACCDET EINT0) + `snd-soc-mt6765-afe` + pure-C Audio HAL |
| **Speaker Haptic & Mute Guard** | ✅ Working | `bf61_vibrator.ko` (`/dev/bf61_haptic`) with automatic wired-headphone mute protection |
| **Accelerometer (MSA311)** | ✅ Working | `msa311.ko` IIO driver + pure-C Sensors HAL |
| **Deep Suspend (S6 Hardware)** | ✅ Working | `mt6765_spm_gki.ko` (SPM + PSCI) + 66 KB pure-C AIDL v2 Power HAL |
| **USB ADB / MTP / Fastboot** | ✅ Working | `musb_hdrc.ko` + `mediatek_musb.ko` + `phy-mtk-tphy.ko` |
| **4 Boot Modes** | ✅ Working | Android 17 · Stock `lk_a` Fastboot (`mtk_wdt` reboot notifier) · `fastbootd` · Recovery UI |

---

## Flashing Guide (`v2.0` Release) / 刷机教程

Download the 4 verified images from [**GitHub Releases (`v2.0`)**](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/releases/tag/v2.0) and verify their checksums against `SHA256SUMS_v2.0.txt` before flashing!

> **Prerequisites / 前提条件**:
> - Unlocked bootloader on Famue BF61 (keep stock `dtbo_a`, stock `lk_a`, and stock GPT untouched!).
> - Pair with an `arm64-v8a` Android 17 / LineageOS 24.0 GSI on `system_a`.
> - **Important on Windows**: Always run `adb kill-server` right after `adb reboot fastboot` so `adb.exe` does not race with `fastboot` on USB `0e8d:201c`.

### Recommended Flashing Steps (via `fastbootd`)
```bash
# 1. Enter fastbootd graphical menu and release USB from adb server
adb reboot fastboot
adb kill-server

# 2. Verify userspace fastbootd connection
fastboot getvar is-userspace
# Expected: is-userspace: yes

# 3. Flash the 4 verified v2.0 GKI partitions (keep stock dtbo_a untouched!)
fastboot flash vbmeta_a      vbmeta_a.img
fastboot flash boot_a        boot_a.img
fastboot flash vendor_boot_a vendor_boot_a.img
fastboot flash vendor_a      vendor_a.img

# 4. Reboot into Android 17
fastboot reboot
```

### Boot Mode Shortcuts / 四大模式进入方式
- **Android 17**: Normal boot (`fastboot reboot`)
- **Stock Bootloader Fastboot**: `adb reboot bootloader` (screen shows `=> FASTBOOT mode...`; auto-clears on reboot)
- **`fastbootd` Graphical UI**: `adb reboot fastboot`
- **Recovery Graphical UI**: `adb reboot recovery`

---

## Swapping the Pure GKI Kernel (`Image.gz`) / 一键替换 GKI 内核

Because BF61 uses GKI 2.0 Boot Header v3 (`boot_a` = pure GKI `Image.gz` + fixed device ramdisk), you can swap in any KMI-compatible Google `android15-6.6` `Image.gz` in one command without touching `ramdisk`, `vendor_boot_a`, or `vendor_a`:
```bash
./scripts/repack_boot_gki.sh /path/to/boot_a.img /path/to/new_Image.gz /path/to/new_boot_a.img
```

---

## License / 开源协议
- Kernel modules (`bf61_board_modules/`): **GPL-2.0** (see [`LICENSE`](LICENSE))
- Custom pure-C HALs (`bf61_hals/`): See [`bf61_hals/LICENSE`](bf61_hals/LICENSE)
