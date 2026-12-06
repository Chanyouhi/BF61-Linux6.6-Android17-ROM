# Famue BF61 — Linux 6.6.163 LTS + Android 17 (LineageOS 24)

<p align="center">
  <b>简体中文</b> | <a href="#english">English</a>
</p>

将 **梵沐 (Famue) BF61 64GB 尊享版**（联发科 MT6762 / MT6765，原厂 Linux 4.19 + Android 14）完整升级至 **Linux 6.6.163 LTS + Android 17 (LineageOS 24)** 的完整内核源码、自研纯 C 硬件抽象层（HAL）、Bootloader 快捷键补丁与刷机发布包。

> ⚠️ **刷机风险提示 / Disclaimer**
> 刷机有风险，请务必在操作前通过 `mtkclient` 备份您的原机分区（尤其是 `nvram`、`nvdata`、`proinfo`、`boot_a`、`vendor_a`、`lk_a`）。本仓库与发布包**不包含**任何设备隐私分区或个人签名私钥。

---

## 硬件规格与适配状态

| 模块 | 硬件 / 实现 | 状态 | 说明 |
| :--- | :--- | :---: | :--- |
| **SoC / 内存** | MediaTek MT6762 / MT6765 (8× A53) / 4GB LPDDR3 | ✅ 正常 | Linux 6.6.163 LTS (`aarch64`) |
| **屏幕与背光** | 480×800 `AXS15260` MIPI-DSI + PWM 背光 | ✅ 正常 | 60Hz，原生 DRM/KMS + 自研 HWC |
| **触控屏** | `AXS15260` I2C 五点触控 | ✅ 正常 | 全屏触控与手势正常 |
| **图形加速 (GPU)** | PowerVR Rogue GE8320 (OpenGL ES 3.2) | ✅ 正常 | 界面合成、动画与 3D 均走硬件 GPU |
| **Wi-Fi / 蓝牙** | MediaTek MT6631 (2.4GHz / 5GHz + BT) | ✅ 正常 | Wi-Fi 与蓝牙音频均正常 |
| **扬声器与触感** | MT6357 Codec + 外部功放 + 自研音频 HAL | ✅ 正常 | DL1/DL2 硬件混音 + 扬声器低频触感反馈 |
| **3.5mm 有线耳机** | MT6357 PMIC `ACCDET EINT0` + `switch/h2w` | ✅ 正常 | 插拔自动切换路由；插入耳机自动静音触感 |
| **重力感应 / 旋转** | MiraMEMS `MSA311` I2C 加速度计 (IIO) | ✅ 正常 | 自研 IIO Sensor HAL，自动旋转正常 |
| **电源管理 / 休眠** | MT6765 SPM PSCI 深度休眠 + 自研 AIDL Power HAL | ✅ 正常 | 息屏真休眠、RTC / 电源键秒唤醒 |
| **充电与电量计** | ETA696x / BQ25601 + MT6357 电量计 | ✅ 正常 | 充电、电量百分比显示正常 |
| **USB (MTP / ADB)** | MediaTek MUSB (GadgetFS / FunctionFS) | ✅ 正常 | 仅充电 / 文件传输 (MTP) / ADB 可自由切换 |
| **实体按键进刷机** | `lk_a` 1 字节硬件快捷键补丁 | ✅ 正常 | 拔线 + 音量上+电源进 Fastboot；音量下+电源进 Recovery |
| **SELinux** | `Enforcing`（强制模式） | ✅ 正常 | 0 拦截运行，完整兼容 Android 17 |
| **存储与 TF 卡** | 64GB eMMC + 外置 microSD 卡槽 | ✅ 正常 | 均正常挂载读写 |
| **视频播放说明** | 8 核 NEON 软解 + PowerVR GE8320 GPU 渲染 | ℹ️ 说明 | Linux 6.6 主线无 MT6765 旧版 OMX 硬解，建议用原生 App 播 480P/720P H.264（适配 480×800 屏） |

---

## 快速刷机指南（下载 Release 压缩包）

前往本仓库右侧 **[Releases](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/releases)** 页面下载最新的 **`BF61_Linux66_Android17_发布包.zip`** 并解压。

### 发布包内容
- `images/boot_a.img` — Linux 6.6.163 LTS 正式版内核（SELinux Enforcing，含 3.5mm 耳机自动检测与 SPM 深度休眠）
- `images/vendor_a.img` — 64 位精简适配版 Vendor（含自研纯 C Audio / HWC / Sensors / Bluetooth / AIDL Power HAL 及 Enforcing SELinux 策略）
- `images/system_a.img` — Android 17 (LineageOS 24) 系统镜像
- `images/lk_a_volup_fastboot.img` — 硬件快捷键修复版 Bootloader（支持免电脑按键进 Fastboot）
- `images/vbmeta_a_disabled.img`、`images/vbmeta_system_a_disabled.img`、`images/vbmeta_vendor_a_disabled.img` — AVB 校验关闭镜像
- `tools/pyfastboot.py` — 适配 BF61 `fastbootd`（`VID_0E8D&PID_201C`）的轻量刷机工具
- `SHA256SUMS.txt` — 全部镜像的 SHA256 校验值

### 刷机步骤（Windows）

> **前置条件**：已安装 Python 3（含 `pyusb` / `libusb` 驱动）与 Android Platform Tools（`adb`），设备已解锁 Bootloader。

1. **校验镜像完整性**（可选但强烈推荐）：核对解压后各 `.img` 文件与 `SHA256SUMS.txt` 一致。
2. **进入 `fastbootd` 模式**：
   ```powershell
   $env:ADB_LIBUSB = "1"
   adb reboot fastboot
   ```
   等待设备进入 `fastbootd` 界面（设备管理器中可见 `VID_0E8D&PID_201C`），然后先结束 adb 服务避免占用 USB 接口：
   ```powershell
   $env:ADB_LIBUSB = "1"
   adb kill-server
   ```
3. **依次刷入全部镜像**：
   ```powershell
   python tools\pyfastboot.py flash vbmeta_a images\vbmeta_a_disabled.img
   python tools\pyfastboot.py flash vbmeta_system_a images\vbmeta_system_a_disabled.img
   python tools\pyfastboot.py flash vbmeta_vendor_a images\vbmeta_vendor_a_disabled.img
   python tools\pyfastboot.py flash lk_a images\lk_a_volup_fastboot.img
   python tools\pyfastboot.py flash boot_a images\boot_a.img
   python tools\pyfastboot.py flash vendor_a images\vendor_a.img
   python tools\pyfastboot.py flash system_a images\system_a.img
   ```
4. **首次从原厂系统跨版本升级请清除数据**（在 Recovery 中选择 *Factory reset -> Format data/factory reset*；若仅升级内核/同版本覆盖更新可跳过此步）。
5. **重启进入系统**：
   ```powershell
   python tools\pyfastboot.py reboot
   ```
   首次开机约需 1～2 分钟。

### 实体组合键说明（刷入 `lk_a.img` 后生效）
- **进入 Bootloader Fastboot**：**先拔掉 USB 数据线**，关机状态下按住 **音量上 + 电源键** 开机。
- **进入 Recovery**：关机状态下按住 **音量下 + 电源键** 开机。
- **进入联发科 BROM 救砖模式**：插着 USB 数据线时按住 **音量上** 并强制重启（或断电重连）。

---

## 仓库目录结构

```text
.
├── arch/arm64/boot/dts/mediatek/mt6765-famue-bf61.dts   # BF61 Linux 6.6 设备树
├── drivers/                                             # MT6765 SPM 休眠、AXS15260 屏/触控、MT6631 Wi-Fi/BT、PowerVR GPU 等驱动
├── sound/soc/                                           # MT6765 AFE、MT6357 Codec 与 ACCDET 3.5mm 耳机检测驱动
├── bf61_config/bf61_linux66_defconfig                   # 完整内核配置文件
├── bf61_hals/                                           # 自研纯 C Bionic HAL (Audio / BT / HWC / Sensors / AIDL Power)
├── bf61_vendor/                                         # init.rc、audio_policy、SELinux Enforcing 策略规则
├── bf61_tools/                                          # pyfastboot.py 与 lk_a 补丁脚本
├── LICENSE                                              # Linux 内核协议 (GPL-2.0)
└── bf61_hals/LICENSE                                    # 自研 HAL 与工具协议 (Apache-2.0)
```

---

## 从源码编译内核（Linux / WSL2）

> 必须在区分大小写的文件系统（Linux ext4 或 WSL2 原生 ext4 目录）中编译，不要放在不区分大小写的 Windows NTFS 目录。

```bash
# 安装交叉编译工具链 (Ubuntu / Debian)
sudo apt update && sudo apt install -y gcc-aarch64-linux-gnu bc bison flex libssl-dev device-tree-compiler python3

# 使用内置 defconfig 配置并编译（纯 GCC）
mkdir -p out
cp bf61_config/bf61_linux66_defconfig out/.config
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- olddefconfig
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION= -j$(nproc) dtbs Image.gz
```

---

## 开源协议

- **Linux 内核源码及内核驱动**：遵循 [GNU General Public License v2.0 (GPL-2.0)](LICENSE)。
- **自研用户态 HAL（`bf61_hals/`）与刷机脚本（`bf61_tools/`）**：遵循 [Apache License 2.0](bf61_hals/LICENSE)。

---

<a name="english"></a>
# Famue BF61 — Linux 6.6.163 LTS + Android 17 (LineageOS 24)

Complete Linux **6.6.163 LTS** kernel source, custom pure-C Bionic Android HALs, bootloader hardware-key patch, and ready-to-flash release package bringing **Android 17 (LineageOS 24)** to the **Famue BF61 64GB** (MediaTek MT6762 / MT6765, originally shipped with Linux 4.19 + Android 14).

> ⚠️ **Disclaimer**
> Flashing custom firmware carries inherent risk. Always back up your stock partitions (`nvram`, `nvdata`, `proinfo`, `boot_a`, `vendor_a`, `lk_a`) via `mtkclient` beforehand. No device-specific partitions or private signing keys are included in this repository or release archive.

---

## Hardware Support Matrix

| Component | Hardware / Implementation | Status | Notes |
| :--- | :--- | :---: | :--- |
| **SoC / RAM** | MediaTek MT6762 / MT6765 (8× Cortex-A53) / 4GB LPDDR3 | ✅ Working | Linux 6.6.163 LTS (`aarch64`) |
| **Display & Backlight** | 480×800 `AXS15260` MIPI-DSI + PWM backlight | ✅ Working | 60Hz native DRM/KMS + custom HWC |
| **Touchscreen** | `AXS15260` I2C 5-point capacitive touch | ✅ Working | Full touch & gestures |
| **GPU** | PowerVR Rogue GE8320 (OpenGL ES 3.2) | ✅ Working | Hardware GPU compositing, UI & 3D |
| **Wi-Fi / Bluetooth** | MediaTek MT6631 (2.4GHz / 5GHz + BT) | ✅ Working | Wi-Fi & Bluetooth A2DP audio |
| **Speaker & Haptics** | MT6357 Codec + Ext PA + custom Audio HAL | ✅ Working | DL1/DL2 HW mix + low-freq speaker haptics |
| **3.5mm Headphone Jack** | MT6357 PMIC `ACCDET EINT0` + `switch/h2w` | ✅ Working | Instant plug/unplug routing; haptics auto-muted on headphones |
| **Accelerometer** | MiraMEMS `MSA311` I2C (IIO) | ✅ Working | Custom IIO Sensor HAL, auto-rotation |
| **Power & Deep Sleep** | MT6765 SPM PSCI suspend + custom AIDL Power HAL | ✅ Working | True SPM sleep, RTC & power-key wake |
| **Charging & Fuel Gauge** | ETA696x / BQ25601 + MT6357 gauge | ✅ Working | Charging & battery reporting |
| **USB (MTP / ADB)** | MediaTek MUSB (FunctionFS / GadgetFS) | ✅ Working | Charge-only / MTP / ADB switching |
| **Hardware Key Shortcuts** | 1-byte `lk_a` bootloader patch | ✅ Working | Unplugged Vol+ & Power → Fastboot; Vol- & Power → Recovery |
| **SELinux** | `Enforcing` | ✅ Working | Zero AVC denials |
| **Storage & microSD** | 64GB eMMC + external TF card slot | ✅ Working | Full read/write |
| **Video Playback** | 8-core NEON SW decode + PowerVR GE8320 GPU render | ℹ️ Note | Legacy 4.19 MT6765 OMX VDEC is not in mainline 6.6; use native video apps at 480P/720P H.264 |

---

## Flashing Guide

Download **`BF61_Linux66_Android17_发布包.zip`** from **[Releases](https://github.com/Chanyouhi/BF61-Linux6.6-Android17-ROM/releases)** and extract it.

1. Reboot into `fastbootd` (with `ADB_LIBUSB=1` on Windows), then stop the ADB server so `pyfastboot.py` can access USB exclusively:
   ```powershell
   $env:ADB_LIBUSB = "1"
   adb reboot fastboot
   # Wait for fastbootd screen (VID_0E8D&PID_201C), then:
   adb kill-server
   ```
2. Flash the images:
   ```powershell
   python tools\pyfastboot.py flash vbmeta_a images\vbmeta_a_disabled.img
   python tools\pyfastboot.py flash vbmeta_system_a images\vbmeta_system_a_disabled.img
   python tools\pyfastboot.py flash vbmeta_vendor_a images\vbmeta_vendor_a_disabled.img
   python tools\pyfastboot.py flash lk_a images\lk_a_volup_fastboot.img
   python tools\pyfastboot.py flash boot_a images\boot_a.img
   python tools\pyfastboot.py flash vendor_a images\vendor_a.img
   python tools\pyfastboot.py flash system_a images\system_a.img
   ```
3. Format userdata in Recovery when migrating from stock Android 14 (skip for dirty upgrades on the same ROM), then reboot:
   ```powershell
   python tools\pyfastboot.py reboot
   ```

### Hardware Key Combinations (with patched `lk_a.img`)
- **Bootloader Fastboot**: **Unplug USB first**, then hold **Volume UP + Power**.
- **Recovery**: Hold **Volume DOWN + Power**.
- **MediaTek BROM**: Hold **Volume UP** while plugging in USB / rebooting.

---

## Building the Kernel from Source

Use a case-sensitive Linux filesystem (native Linux or WSL2 ext4):

```bash
mkdir -p out
cp bf61_config/bf61_linux66_defconfig out/.config
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- olddefconfig
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION= -j$(nproc) dtbs Image.gz
```

---

## License

- **Linux Kernel & Drivers**: [GNU General Public License v2.0 (GPL-2.0)](LICENSE)
- **Custom Userspace HALs (`bf61_hals/`) & Tools (`bf61_tools/`)**: [Apache License 2.0](bf61_hals/LICENSE)
