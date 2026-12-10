# RustDesk Custom Privacy Mode Background (`WindowInjection.dll`)

[![Build & Release](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml/badge.svg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Van-16/rustdesk-custom-privacy-bg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D6.svg)](#)

**[English](#english) | [中文说明](#中文说明)**

> Replace RustDesk's hardcoded purple 1080p privacy screen with a **clean 2K black screen out of the box** — or **any custom image** with **zero-restart hot reload**, **native 2K/4K+ clarity**, and **aspect-preserving Cover fullscreen scaling**.
>
> 告别官方硬编码的紫色 1080p 隐私画面 —— **开箱即用清爽 2K 黑屏保护画面**，并支持**随时替换任意外部图片（热重载无需重启）**、**原生 2K/4K 清晰度**与 **Cover 全屏无黑边铺满**。

---

<a id="english"></a>
## English

An enhanced drop-in replacement for RustDesk's Windows Privacy Mode **`WindowInjection.dll`**, based on the official [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) repository.

When Privacy Mode (Mode 1: `privacy_mode_impl_exclude_from_capture` / `win_topmost_window`) is enabled on Windows, standard RustDesk hardcodes a purple `"Privacy Mode"` PNG inside `WindowInjection.dll`, forces scaling to `1920×1080`, and offers no built-in setting to change the background image. This project solves all of those limitations.

<p align="center">
  <img src="assets/demo_before_after_en.gif" alt="Official Default vs Custom 2K Privacy Mode Background Comparison" width="100%" />
</p>

### Official vs. Custom Comparison

| Feature | Official `WindowInjection.dll` | Custom `WindowInjection.dll` (This Project) |
| :--- | :--- | :--- |
| Changing background image | Hardcoded purple image; requires recompiling every time | **Swap external image file anytime** — no recompile, no service restart |
| Supported image formats | Embedded compiled byte array only | `PNG` / `JPG` / `JPEG` / `BMP` / `WEBP` (native Windows WIC decoder) |
| Hot reload & file locking | Not supported | Checks file `mtime`/size on each Privacy Mode show; **closes handle immediately (zero file lock)** |
| Display resolution clarity | Hardcoded `1920×1080` downscale (blurry on 2K/4K) | **Native high-DPI rendering** (up to 8K; pixel-sharp on 2K/4K displays) |
| Scaling modes | `Contain` only (black bars on mismatched aspect ratios) | **`cover` (fullscreen without black bars, default)** / `contain` / `stretch` |
| Fallback protection | — | Automatically falls back to built-in 2K black screen (with official RustDesk logo) if external file is missing or unreadable |
| Runtime dependencies | Requires MSVC runtime DLLs | Statically linked x64; **imports standard Windows system DLLs only** |
| Multi-monitor & capture exclusion | Supported (synced with upstream `ecd8d6a1`) | Preserves full multi-monitor refresh, display changes & `WDA_EXCLUDEFROMCAPTURE` |

---

### Quick Start (3-Step One-Click Deployment)

> Requirements: Windows 10 (2004 / Build 19041+) or Windows 11 (x64), RustDesk `1.5.x` (synced with the latest official `RustDeskTempTopMostWindow` protocol).

<p align="center">
  <img src="assets/demo_quick_install_en.gif" alt="3-Step One-Click Deployment Walkthrough" width="100%" />
</p>

1. Download `rustdesk-custom-privacy-bg-v*-win-x64.zip` from [Releases](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest) and extract it.
2. Double-click **`Install-CustomPrivacyBG.bat`** and click **Yes** on the Windows UAC prompt.
   - The script automatically detects your RustDesk service install directory (default `C:\Program Files\RustDesk\`), backs up the official DLL, deploys the custom `WindowInjection.dll`, and initializes the default 2K black screen (`privacy_bg.png`) and config file in `%APPDATA%\RustDesk\config\`.
3. Enable RustDesk Privacy Mode and enjoy your custom background!

---

### Change Your Wallpaper Anytime (Hot Reload · Zero Restart)

**No administrator privileges, no recompilation, and no RustDesk service restart required:**

<p align="center">
  <img src="assets/demo_hot_reload_en.gif" alt="Dynamic Wallpaper Hot Reload Demo" width="100%" />
</p>

1. Name any image file you like as one of:
   - `privacy_bg.png` / `privacy_bg.jpg` / `privacy_bg.jpeg` / `privacy_bg.bmp` / `privacy_bg.webp`
2. Place it in any of the following folders (resolved via `SHGetKnownFolderPath` so it works reliably even when launched by the SYSTEM RustDesk service, checked in priority order):
   1. `%APPDATA%\RustDesk\config\` *(**recommended** — user-writable, no admin required, survives updates)*
   2. `%LOCALAPPDATA%\rustdesk\`
   3. The directory containing `WindowInjection.dll` (e.g., `C:\Program Files\RustDesk\`)
3. On the next Privacy Mode activation, the DLL checks the file's `mtime` and size and hot-reloads it immediately.

---

### Advanced Configuration (`privacy_bg.ini` & Scaling Modes)

Edit `%APPDATA%\RustDesk\config\privacy_bg.ini` (see [assets/privacy_bg.ini.example](assets/privacy_bg.ini.example)) to switch multi-monitor scaling modes or point to an image at any custom path:

<p align="center">
  <img src="assets/demo_scale_modes_en.gif" alt="Cover, Contain, and Stretch Scaling Modes Comparison" width="100%" />
</p>

```ini
[Background]
; cover   = Aspect-preserving fullscreen fill (default: no black bars, no distortion)
; contain = Aspect-preserving centered fit (entire image visible, dark edge fill)
; stretch = Stretch to screen edges (may stretch on ultrawide/portrait displays)
mode=cover

; Optional: explicit path to any image file (leave empty to auto-detect privacy_bg.*)
; image=D:\Wallpapers\my_wallpaper.png
image=
```

---

### Default Built-in 2K Black Screen Preview

Even without any external image file on disk, the DLL embeds this crisp lossless 2560×1440 pure-black protection screen featuring the official RustDesk vector logo and `Nunito` typography as its built-in fallback (source image: [assets/default_privacy_bg.png](assets/default_privacy_bg.png)):

<p align="center">
  <img src="assets/default_privacy_bg.png" alt="Default 2K RustDesk Black Screen Protection Background" width="100%" />
</p>

---

### After RustDesk Auto-Updates / Rolling Back to Official

- **After RustDesk auto-updates**: An official RustDesk update may overwrite `WindowInjection.dll` back to the default purple screen. Simply double-click **`Install-CustomPrivacyBG.bat`** again to restore it instantly — your existing custom wallpaper and `privacy_bg.ini` will **not** be overwritten.
- **Roll back to official DLL**: Double-click **`Restore-OfficialBG.bat`** to cleanly restore the automatically backed-up official `WindowInjection.dll`.

---

### Build from Source

Compile locally using lightweight portable **MinGW-w64 / [w64devkit](https://github.com/skeeto/w64devkit)** (or any C++17 GCC/MSVC toolchain), or fork and let [GitHub Actions](.github/workflows/build.yml) build and package releases in the cloud automatically.

```powershell
# (Optional) Bake your own fallback image into src/img.cpp
python tools/img2cpp.py assets/default_privacy_bg.png --raw -o src/img.cpp

# Compile standalone x64 WindowInjection.dll with MinGW-w64 g++
mkdir build
g++ -std=c++17 -O2 -s -Wall -Wextra `
  -shared -DUNICODE -D_UNICODE -DWINDOWINJECTION_EXPORTS `
  -static -static-libgcc -static-libstdc++ `
  "-Wl,--subsystem,windows" `
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32

# Verify PE x64 architecture and system-only DLL imports
python tests/verify_pe.py build/WindowInjection.dll
```

---

### Roadmap / Upcoming Features

Two frequently requested Windows Privacy Mode enhancements are currently in active development and local testing:

- [ ] **Hide host physical mouse cursor during Privacy Mode**: Suppress the local hardware pointer on the host screen via Windows Magnification API (`MagShowSystemCursor`) while keeping full dynamic remote cursor shapes (arrow, I-beam, hand, etc.) intact on the controller side.
- [ ] **Mute host physical speakers while preserving remote audio**: Automatically mute the host's physical output endpoint during Privacy Mode (for hardware-mute audio endpoints where WASAPI loopback stays active) while keeping remote audio streaming uninterrupted, paired with a crash/termination watchdog to guarantee automatic cursor & audio recovery.

---

### Credits & License

- Derived from [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) (MIT License, Copyright © 2022 fufesou), originally inspired by [ADeltaX/MobileShell](https://github.com/ADeltaX/MobileShell).
- Built for use with [RustDesk](https://github.com/rustdesk/rustdesk).
- Released under the [MIT License](LICENSE).

---

<a id="中文说明"></a>
## 中文说明

一个基于官方 [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) 改造增强的 **RustDesk Windows 隐私模式自定义背景 DLL（`WindowInjection.dll`）**。

RustDesk 官方标准版在 Windows 上开启隐私模式（模式 1：`privacy_mode_impl_exclude_from_capture` / `win_topmost_window`）时，会将一张紫色 `"Privacy Mode"` 提示图硬编码在 `WindowInjection.dll` 中，并写死按 `1920×1080` 缩放，无法在设置里直接换图。本项目彻底解决了这些问题。

<p align="center">
  <img src="assets/demo_before_after_zh.gif" alt="官方原版与定制版 2K 隐私背景效果对比" width="100%" />
</p>

### 与官方原版对比

| 特性 | 官方原版 `WindowInjection.dll` | 本项目定制版 `WindowInjection.dll` |
| :--- | :--- | :--- |
| 背景图片更换 | 硬编码紫色图，每次换图需重编译 | **支持随时替换外部图片文件**，无需重编译、无需重启服务 |
| 支持图片格式 | 仅内置编译字节数组 | `PNG` / `JPG` / `JPEG` / `BMP` / `WEBP`（Windows WIC 原生解码） |
| 热重载与文件占用 | 不支持 | 每次开启隐私模式自动检查文件 `mtime`/大小；**读入内存后立刻释放句柄（不锁文件）** |
| 分辨率清晰度 | 写死缩放到 `1920×1080`（2K/4K 屏模糊） | **原生高分渲染**（最高支持 8K，2K/4K 屏点对点清晰） |
| 屏幕缩放模式 | 仅 `Contain`（不同比例留黑边） | 支持 **`cover`（等比裁剪铺满，默认）** / `contain` / `stretch` |
| 兜底保护 | — | 外部图片缺失或损坏时自动回退至内置 2K 黑屏保护画面（含官方 RustDesk Logo），确保隐私模式永不失效 |
| 运行依赖 | 依赖 MSVC 运行库 | 静态编译 x64，**仅依赖 Windows 系统自带 DLL**，零额外依赖 |
| 多显示器 / 防截屏 | 支持（同步官方最新 `ecd8d6a1`） | 完整保留多屏刷新、动态分辨率切换与 `WDA_EXCLUDEFROMCAPTURE` 特性 |

---

### 快速使用（3 步一键部署）

> 适用环境：Windows 10 (2004 / Build 19041+) 或 Windows 11 (x64)，RustDesk `1.5.x`（同步官方最新 `RustDeskTempTopMostWindow` 协议）。

<p align="center">
  <img src="assets/demo_quick_install_zh.gif" alt="3 步一键部署流程演示" width="100%" />
</p>

1. 前往 [Releases](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest) 下载 `rustdesk-custom-privacy-bg-v*-win-x64.zip` 并解压。
2. 双击运行 **`Install-CustomPrivacyBG.bat`**，在弹出的 Windows UAC 管理员确认框中点击 **是**。
   - 脚本会自动定位 RustDesk 服务安装目录（默认 `C:\Program Files\RustDesk\`），自动备份官方原版 DLL，部署定制版 `WindowInjection.dll`，并在 `%APPDATA%\RustDesk\config\` 初始化默认 2K 黑屏保护图（`privacy_bg.png`）和配置文件。
3. 开启 RustDesk 隐私模式即可看到新背景！

---

### 随时更换自己的背景图片（热重载 · 零重启）

**无需管理员权限、无需重新编译、无需重启 RustDesk 服务**：

<p align="center">
  <img src="assets/demo_hot_reload_zh.gif" alt="动态热重载换图演示" width="100%" />
</p>

1. 将你喜欢的任意图片重命名为以下文件名之一：
   - `privacy_bg.png` / `privacy_bg.jpg` / `privacy_bg.jpeg` / `privacy_bg.bmp` / `privacy_bg.webp`
2. 放到以下任意目录（底层通过 `SHGetKnownFolderPath` 获取用户路径，即使由 SYSTEM 服务拉起也能精准定位；按优先级从高到低查找）：
   1. `%APPDATA%\RustDesk\config\`（**推荐**，用户级目录，无需管理员权限且更新不丢失）
   2. `%LOCALAPPDATA%\rustdesk\`
   3. `WindowInjection.dll` 所在目录（如 `C:\Program Files\RustDesk\`）
3. 下次开启隐私模式时自动比对文件 `mtime` 与大小，即时热重载生效。

---

### 高级配置：`privacy_bg.ini` 与三种缩放模式

编辑 `%APPDATA%\RustDesk\config\privacy_bg.ini`（可参考 [assets/privacy_bg.ini.example](assets/privacy_bg.ini.example)），即可自由切换多屏缩放策略或指定任意外部图片路径：

<p align="center">
  <img src="assets/demo_scale_modes_zh.gif" alt="cover / contain / stretch 三种缩放模式效果对比" width="100%" />
</p>

```ini
[Background]
; cover   = 等比裁剪铺满全屏（默认推荐：无黑边、不变形）
; contain = 等比居中完整显示（保留原图四角，边缘深色填充）
; stretch = 拉伸铺满全屏（超宽屏/竖屏会略微拉伸）
mode=cover

; 可选：直接指定任意绝对路径图片（留空则自动查找 privacy_bg.*）
; image=D:\Wallpapers\my_wallpaper.png
image=
```

---

### 默认内置 2K 黑屏保护画面预览

即使不放任何外部图片文件，DLL 内置的兜底画面也会呈现如下 2560×1440 无损纯黑保护界面，采用 RustDesk 官方矢量 Logo 与官方 `Nunito` 字体构建（原图见 [assets/default_privacy_bg.png](assets/default_privacy_bg.png)）：

<p align="center">
  <img src="assets/default_privacy_bg.png" alt="默认内置 2K RustDesk 黑屏保护画面预览" width="100%" />
</p>

---

### RustDesk 自动更新后恢复 / 还原官方原版

- **RustDesk 自动更新后**：官方更新可能会把 `WindowInjection.dll` 覆盖回原版紫色背景。只需再次双击 **`Install-CustomPrivacyBG.bat`** 即可秒恢复，**不会覆盖**你已配置的壁纸和 `privacy_bg.ini`。
- **还原官方原版**：双击 **`Restore-OfficialBG.bat`** 即可无损还原之前自动备份的官方 `WindowInjection.dll`。

---

### 从源码自行编译

本项目使用轻量便携的 **MinGW-w64 / [w64devkit](https://github.com/skeeto/w64devkit)**（或任意支持 C++17 的 GCC / MSVC 工具链）即可本地编译，也支持通过 [GitHub Actions](.github/workflows/build.yml) 自动云端构建与发布。

```powershell
# （可选）将自己的图片生成为内置兜底图 src/img.cpp
python tools/img2cpp.py assets/default_privacy_bg.png --raw -o src/img.cpp

# 使用 MinGW-w64 g++ 编译零依赖 x64 WindowInjection.dll
mkdir build
g++ -std=c++17 -O2 -s -Wall -Wextra `
  -shared -DUNICODE -D_UNICODE -DWINDOWINJECTION_EXPORTS `
  -static -static-libgcc -static-libstdc++ `
  "-Wl,--subsystem,windows" `
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32

# 校验 PE x64 架构与系统 DLL 导入表
python tests/verify_pe.py build/WindowInjection.dll
```

---

### 路线图 / 待开发功能预告

以下两项 RustDesk 官方尚未支持的 Windows 隐私模式增强功能正在开发与本机实测中：

- [ ] **隐私模式隐藏被控端物理鼠标指针**：在进入隐私模式时通过 Windows Magnification API（`MagShowSystemCursor`）从系统合成层隐藏被控端物理屏幕上的鼠标指针，同时完整保留控制端的动态远端光标形态（箭头、工字、手型等），互不影响。
- [ ] **隐私模式被控端扬声器单独静音（控制端仍有声音）**：进入隐私模式时自动静音被控端物理扬声器（针对支持硬件后级静音、WASAPI 环回采集不受影响的播放设备），确保物理侧彻底无声而远端音频不断流，并配套防强杀看门狗，保证异常断开时自动恢复指针与声音。

---

### 致谢与开源协议

- 源码基于 [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow)（MIT License，Copyright © 2022 fufesou），最初灵感源自 [ADeltaX/MobileShell](https://github.com/ADeltaX/MobileShell)。
- 专为 [RustDesk](https://github.com/rustdesk/rustdesk) 打造。
- 本项目采用 [MIT License](LICENSE) 开源。
