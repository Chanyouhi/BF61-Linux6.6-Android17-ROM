# Famue BF61 — Linux 6.6.163 LTS Kernel & Android 17 ROM

<p align="center">
  <a href="#中文说明"><b>中文说明</b></a> | <a href="#english-documentation"><b>English Documentation</b></a>
</p>

[![Kernel](https://img.shields.io/badge/Linux-6.6.163%20LTS-blue)](https://kernel.org/)
[![Android](https://img.shields.io/badge/Android-17%20(LineageOS%2024.0)-brightgreen)](https://lineageos.org/)
[![SELinux](https://img.shields.io/badge/SELinux-Enforcing-success)](#功能支持矩阵)
[![License](https://img.shields.io/badge/License-GPL--2.0--only%20%2F%20Apache--2.0-orange)](LICENSE)

---

## 中文说明

面向 **梵沐（Famue）BF61 64GB 尊享版（MediaTek MT6762 / MT6765）** 的主线化 **Linux 6.6.163 LTS** 内核移植、全自研纯 C 硬件抽象层（HAL）、SELinux `Enforcing` 适配、`lk_a` 按键 Fastboot 补丁及完整 Android 17 刷机方案。

> **免责声明与安全提示**：刷机有风险，操作前请务必使用 `mtkclient` 备份你自己的原厂分区（尤其是 `preloader`、`lk_a`、`boot_a`、`dtbo_a`、`vendor_a`、`vbmeta*`、`nvram`、`nvdata`、`proinfo`）。**切勿将个人机子的 `nvram`/`nvdata`/`proinfo`/`userdata` 分发给他人，刷完后请勿回锁 Bootloader。**

### 目标硬件规格

| 硬件项 | 参数 |
|---|---|
| **设备型号** | 梵沐（Famue）BF61 64GB 尊享版（纯 Wi-Fi MP4 播放器） |
| **SoC** | MediaTek MT6762 / MT6765（8× ARM Cortex-A53） |
| **内存 / 存储** | 4 GB LPDDR3-1866 / 64 GB eMMC |
| **屏幕与触控** | 480×800 MIPI-DSI TDDI（`AXS15260 / ST7701S`） |
| **GPU** | Imagination PowerVR Rogue GE8320（`BVNC 22.87.104.18`） |
| **重力传感器** | MiraMEMS `MSA311-13`（I2C1 `@0x62`） |
| **无线芯片** | MediaTek `MT6631`（Wi-Fi + Bluetooth + FM） |
| **电源与音频** | MediaTek `MT6357` PMIC / Codec + `BQ256xx` 充电管理 |

### 相比原厂系统（Linux 4.19 + Android 14）的核心升级

1. **内核跨代升级（4.19 → Linux 6.6.163 LTS）**
   - 完整原生 eBPF，Android 17 全部网络/内存/GPU BPF 全量启用；
   - **S6 硬件级真休眠（`spm_psci` + `L10-ddr-sref`）**：息屏后 8 核 + 双簇断电、DDR 自刷新，Wi-Fi/蓝牙常开下电源键与 RTC 唤醒 100% 稳定；
   - **SELinux `Enforcing` 强制模式** + `loglevel=1`（开机不黑屏，且 `fastbootd` 界面不被内核日志刷屏覆盖）。
2. **自研 5 套纯 C Bionic HAL（通用兼容 Android 14–17 GSI）**
   - `bf61_hals/sensors_mt6765_iio.c`：Linux 6.6 IIO `MSA311-13` 重力感应 HAL，实机三轴标定，竖屏/左右横屏旋转 100% 准确；
   - `bf61_hals/audio_primary_mt6765.c` + `m7_wav_tables.h`：48kHz 16-bit 扬声器音频 + `/dev/bf61_haptic` 独立低频脉冲模拟震动（与闹钟音量完全解耦，插入 3.5mm 有线耳机时双路径自动屏蔽震动护耳）；
   - `bf61_hals/audio_bluetooth_bf61.c`：蓝牙音频 HAL；
   - `bf61_hals/hwcomposer_drm.c`：Linux 6.6 DRM/KMS 显示合成器 HAL；
   - `bf61_hals/power_aidl_bf61.c`：仅 66 KB 的原生 AIDL `android.hardware.power` v2 HAL（内存仅 4.8 MB，彻底消除 `mtkpower@impl: [setMode] unknown type` 报错）。
3. **底层清理与 Bootloader 救砖增强**
   - 禁用无用的 `AAL` 服务（`pq-2-2`），彻底消除每 5 秒一次的 `/dev/mtk_disp_mgr` 报错与后台唤醒；
   - `lk_a` 1 字节补丁（`bf61_vendor/make_lk_patch.py`）：拔线按「音量加+电源」直达 Fastboot，「音量减+电源」直达 Recovery；
   - 完整 `Enforcing` SELinux 策略已通过 Android 17 原生 `/system/bin/secilc` 校验，0 崩溃。

### 功能支持矩阵

| 模块 | 状态 | 说明 |
|---|---|---|
| 显示与触控（DRM/KMS + PowerVR GE8320） | ✅ 正常 | 480×800 流畅渲染，背光亮度调节正常 |
| Wi-Fi (`wlan0`) & 蓝牙 (`A2DP`) | ✅ 正常 | 5 个无线 `.ko` 完整加载，IPv4/IPv6 与蓝牙音频正常 |
| 重力感应与自动旋转（`MSA311-13`） | ✅ 正常 | IIO 原生 HAL，竖屏/左横/右横 100% 准确 |
| 扬声器音频 & 独立模拟震动 | ✅ 正常 | 单次清脆震动，与闹钟音量完全解耦 |
| S6 硬件真休眠（8 核断电 + DDR 自刷新） | ✅ 正常 | `spm_psci` + `L10` + `sspm=0`，Wi-Fi/BT 常开稳定唤醒 |
| SELinux `Enforcing` 强制模式 | ✅ 正常 | 零崩溃、零硬件 AVC 拦截 |
| USB（MTP 文件传输 / PTP / ADB / 热点 / MIDI） | ✅ 正常 | `mtk_hal_usb` 权限与内核 ConfigFS 驱动齐全 |
| 物理按键直达 Fastboot / Recovery | ✅ 正常 | 拔线「音量加+电源」进 Fastboot，「音量减+电源」进 Recovery |
| P6 26MHz 晶振关断（`sspm=1`） | ⚠️ 暂未启用 | 经矩阵实测与当前 BL31/PCM 固件存在非确定性 WDT 冲突，正式版锁定稳定的 S6（`sspm=0`） |
| 3.5mm 有线耳机插拔检测（`accdet`） | ⚠️ 待实测 | 路由切换与震动屏蔽代码已完成，待实体有线耳机验证插拔检测 |
| `system_a` 签名 | ℹ️ 说明 | 基于 LineageOS 24 `test-keys` GSI（已去上层震动钩子）；如需 `release-keys` 可换刷其他 `arm64_ab` GSI |

### 刷机教程（下载 Releases 成品包）

前往 **[Releases](../../releases)** 下载唯一成品包 **`BF61_Linux66_Android17_发布包.zip`**（约 1.93 GB），解压后按下方模式刷入：

| 镜像文件（位于 `images/`） | 目标分区 | 刷入模式 | 刷入工具 |
|---|---|---|---|
| `vbmeta_a_disabled.img` | `vbmeta_a` | **BROM 底层模式** | `mtkclient` (`mtk.py`) |
| `vbmeta_system_a_disabled.img` | `vbmeta_system_a` | **BROM 底层模式** | `mtkclient` (`mtk.py`) |
| `vbmeta_vendor_a_disabled.img` | `vbmeta_vendor_a` | **BROM 底层模式** | `mtkclient` (`mtk.py`) |
| `lk_a_volup_fastboot.img` | `lk_a` | **BROM 底层模式** | `mtkclient` (`mtk.py`) |
| `boot_a.img` | `boot_a` | **BROM** 或 **`fastbootd`** | `mtk.py` 或 `pyfastboot.py` |
| `vendor_a.img` | `vendor_a` | **`fastbootd` 用户空间模式** | `tools\pyfastboot.py` |
| `system_a.img` | `system_a` | **`fastbootd` 用户空间模式** | `tools\pyfastboot.py` |

> **提示**：Google 原版 `fastboot.exe` 无法识别 BF61 的 `fastbootd`（`VID_0E8D&PID_201C`），请使用包内 `tools\pyfastboot.py`（需 Windows Python + `pyusb` / `libusb`）。Windows 下使用 `adb.exe` 时设置 `$env:ADB_LIBUSB="1"` 可在「仅充电」模式下免切 MTP 直接连接。

```powershell
# 第 1 步：BROM 模式（关机按住音量加插 USB）备份原机并解锁 Bootloader
python mtk.py r lk_a,boot_a,dtbo_a,vbmeta_a,nvram orig_lk_a.img,orig_boot_a.img,orig_dtbo_a.img,orig_vbmeta_a.img,orig_nvram.img
python mtk.py da seccfg unlock

# 第 2 步：BROM 一次性刷入底层分区
python mtk.py w vbmeta_a,vbmeta_system_a,vbmeta_vendor_a,lk_a,boot_a images\vbmeta_a_disabled.img,images\vbmeta_system_a_disabled.img,images\vbmeta_vendor_a_disabled.img,images\lk_a_volup_fastboot.img,images\boot_a.img
python mtk.py reset

# 第 3 步：进 fastbootd（adb reboot fastboot，或音量减+电源进 Recovery 选 Enter fastboot）刷动态分区
adb kill-server
python tools\pyfastboot.py cmd getvar:is-userspace
python tools\pyfastboot.py flash vendor_a images\vendor_a.img
python tools\pyfastboot.py flash system_a images\system_a.img

# 第 4 步：清空数据并重启（首次双清开机约 4~5 分钟，之后约 55 秒）
python tools\pyfastboot.py erase userdata
python tools\pyfastboot.py reboot
```

- **物理按键速查**：拔线「音量加+电源」→ Bootloader Fastboot；「音量减+电源」→ Recovery；关机按住「音量加」插 USB → BROM 救砖模式。

---

## English Documentation

Mainline-oriented **Linux 6.6.163 LTS** kernel port, pure-C Bionic hardware abstraction layers (HALs), SELinux `Enforcing` bring-up, `lk_a` hardware-key Fastboot patch, and complete **Android 17 (LineageOS 24.0)** flashing package for the **Famue BF61 64GB (MediaTek MT6762 / MT6765)**.

> **Disclaimer & Safety**: Always back up your own stock partitions with `mtkclient` (`preloader`, `lk_a`, `boot_a`, `dtbo_a`, `vendor_a`, `vbmeta*`, `nvram`, `nvdata`, `proinfo`) before flashing. **Never share device-specific partitions (`nvram`, `nvdata`, `proinfo`, `userdata`), and do NOT relock the bootloader after flashing.**

### Target Hardware

| Component | Specification |
|---|---|
| **Device** | Famue BF61 64GB (Wi-Fi-only MP4 player) |
| **SoC** | MediaTek MT6762 / MT6765 (8× ARM Cortex-A53) |
| **Memory / Storage** | 4 GB LPDDR3-1866 / 64 GB eMMC |
| **Display & Touch** | 480×800 MIPI-DSI TDDI (`AXS15260 / ST7701S`) |
| **GPU** | Imagination PowerVR Rogue GE8320 (`BVNC 22.87.104.18`) |
| **Accelerometer** | MiraMEMS `MSA311-13` (I2C1 `@0x62`) |
| **Wireless** | MediaTek `MT6631` (Wi-Fi + Bluetooth + FM) |
| **PMIC / Audio / Charger** | MediaTek `MT6357` + `BQ256xx` |

### Key Upgrades Over Stock (Linux 4.19 + Android 14)

1. **Linux 6.6.163 LTS Kernel (`boot_a.img`)**
   - Full native eBPF stack required by Android 17 (no 4.19 workarounds needed).
   - **S6 Hardware Deep Suspend (`spm_psci` + `L10-ddr-sref`)**: powers down all 8 CPU cores + dual clusters with DDR self-refresh; 100% reliable Power Key & RTC wake with Wi-Fi/Bluetooth enabled.
   - **SELinux `Enforcing`** + `loglevel=1` (visible boot without mid-boot black screen, while keeping `fastbootd` UI clean from kernel log spam).
2. **5 Custom Pure-C Bionic HALs (`bf61_hals/`, Universal Across Android 14–17 GSIs)**
   - `sensors_mt6765_iio.c`: native Linux 6.6 IIO accelerometer HAL for `MSA311-13` (3-axis calibrated; accurate portrait and left/right landscape rotation).
   - `audio_primary_mt6765.c` + `m7_wav_tables.h`: 48 kHz 16-bit speaker audio + decoupled low-frequency speaker haptic synthesis via `/dev/bf61_haptic` (with dual-path wired headphone mute protection).
   - `audio_bluetooth_bf61.c`: Bluetooth audio HAL.
   - `hwcomposer_drm.c`: Linux 6.6 DRM/KMS Hardware Composer HAL.
   - `power_aidl_bf61.c`: 66 KB native AIDL `android.hardware.power` v2 HAL (4.8 MB RSS, replaces legacy `mtkpower@1.0-service`, zero `unknown type` errors).
3. **Platform Polish & Unbrick Enhancement**
   - Disabled legacy `pq-2-2` (`AAL`) daemon to eliminate 5-second `/dev/mtk_disp_mgr` error spam and wakeups.
   - 1-byte `lk_a` patch (`bf61_vendor/make_lk_patch.py`): restores hardware-key Bootloader Fastboot (**Unplug USB + Volume UP + Power** → Fastboot; **Volume DOWN + Power** → Recovery).
   - Clean `Enforcing` SELinux rules validated with native Android 17 `/system/bin/secilc` (`RC=0`), zero crashes.

### Feature Status & Known Limitations

- **Working**: DRM/KMS display & PowerVR GE8320 GPU, Wi-Fi (`wlan0` IPv4/IPv6), Bluetooth (`A2DP`), `MSA311-13` auto-rotation, speaker audio & decoupled single-pulse haptics, S6 deep suspend (`sspm=0`), SELinux `Enforcing`, USB (`MTP`/`PTP`/`ADB`/`RNDIS`/`NCM`/`MIDI`), hardware-key Fastboot & Recovery.
- **Not yet enabled / Limitations**:
  - **P6 26 MHz clock-off (`sspm=1`)**: non-deterministic 30 s PCM WDT under current BL31/PCM firmware; release locks stable S6 (`sspm=0`).
  - **3.5 mm wired jack plug-in detection (`accdet`)**: routing and haptic-mute paths are implemented in code, pending physical wired-headphone verification.
  - **`system_a` signing**: based on upstream LineageOS 24 `test-keys` GSI (with legacy upper-layer `STREAM_ALARM` haptic hook removed); compatible with any `arm64_ab` Android 14–17 GSI.

### Repository Layout

```text
.
├── arch/arm64/boot/dts/mediatek/mt6765-famue-bf61.dts   # BF61 Linux 6.6 Device Tree
├── drivers/misc/bf61/                                   # BF61 custom kernel drivers
├── drivers/soc/mediatek/mt6765-spm-suspend.c            # MT6765 S6 SPM/PSCI suspend driver
├── drivers/mfd/mt6358-irq.c                             # MT6358 PMIC wake-IRQ fix
├── bf61_config/bf61_linux66_defconfig                   # Verified Linux 6.6 .config
├── bf61_hals/                                           # 5 custom pure-C Bionic HALs (Apache-2.0)
├── bf61_vendor/                                         # init rc, Enforcing SELinux delta, lk_a patch
├── bf61_tools/                                          # pyfastboot.py & packing scripts
├── LICENSE                                              # GNU GPL-2.0-only
└── README.md
```

### Flashing Guide (From Releases ZIP)

Download **`BF61_Linux66_Android17_发布包.zip`** (~1.93 GB) from **[Releases](../../releases)** and extract it.

| Image (`images/`) | Partition | Flash Mode | Tool |
|---|---|---|---|
| `vbmeta_a_disabled.img` | `vbmeta_a` | **BROM** | `mtkclient` (`mtk.py`) |
| `vbmeta_system_a_disabled.img` | `vbmeta_system_a` | **BROM** | `mtkclient` (`mtk.py`) |
| `vbmeta_vendor_a_disabled.img` | `vbmeta_vendor_a` | **BROM** | `mtkclient` (`mtk.py`) |
| `lk_a_volup_fastboot.img` | `lk_a` | **BROM** | `mtkclient` (`mtk.py`) |
| `boot_a.img` | `boot_a` | **BROM** or **`fastbootd`** | `mtk.py` or `pyfastboot.py` |
| `vendor_a.img` | `vendor_a` | **`fastbootd`** | `tools\pyfastboot.py` |
| `system_a.img` | `system_a` | **`fastbootd`** | `tools\pyfastboot.py` |

> **Note**: Stock Google `fastboot.exe` does not enumerate BF61's `fastbootd` (`VID_0E8D&PID_201C`); always use `tools\pyfastboot.py` with Windows Python (`pyusb` + `libusb`). On Windows, set `$env:ADB_LIBUSB="1"` so `adb.exe` connects even in Charge Only mode.

```powershell
# 1. BROM mode (power off, hold Volume UP + plug USB): backup & unlock
python mtk.py r lk_a,boot_a,dtbo_a,vbmeta_a,nvram orig_lk_a.img,orig_boot_a.img,orig_dtbo_a.img,orig_vbmeta_a.img,orig_nvram.img
python mtk.py da seccfg unlock

# 2. Flash low-level partitions via BROM
python mtk.py w vbmeta_a,vbmeta_system_a,vbmeta_vendor_a,lk_a,boot_a images\vbmeta_a_disabled.img,images\vbmeta_system_a_disabled.img,images\vbmeta_vendor_a_disabled.img,images\lk_a_volup_fastboot.img,images\boot_a.img
python mtk.py reset

# 3. Enter fastbootd (adb reboot fastboot, or Volume DOWN + Power -> Enter fastboot)
adb kill-server
python tools\pyfastboot.py cmd getvar:is-userspace
python tools\pyfastboot.py flash vendor_a images\vendor_a.img
python tools\pyfastboot.py flash system_a images\system_a.img

# 4. Wipe userdata and reboot (~4-5 min first boot, ~55 s afterwards)
python tools\pyfastboot.py erase userdata
python tools\pyfastboot.py reboot
```

### Kernel Build Notes

1. Build with **GCC only** (`ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-`; do not use `LLVM=1`; binutils ≤ 2.45 recommended).
2. Keep `UTS_RELEASE` exact (`6.6.163-bf61-66-ge0912f2402f4-dirty`) so all 5 vendor wireless `.ko` modules load cleanly.
3. Delete `out/arch/arm64/kernel/head.o` after modifying DTS (DTB is embedded in `head.S`) and preserve the 101,729-byte `dt_table` in Android boot header v2.

### License

- **Linux 6.6.163 kernel source & kernel drivers**: **[GNU General Public License v2.0 only (GPL-2.0-only)](LICENSE)**
- **Custom user-space HALs (`bf61_hals/`) & scripts (`bf61_tools/`, `bf61_vendor/`)**: **[Apache License 2.0](bf61_hals/LICENSE)**
