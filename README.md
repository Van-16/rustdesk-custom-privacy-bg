# RustDesk Custom Privacy Mode Background (`WindowInjection.dll`)

[![Build & Release](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml/badge.svg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Van-16/rustdesk-custom-privacy-bg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D6.svg)](#)

**[中文说明](#中文说明) | [English](#english)**

> 告别官方硬编码的紫色 1080p 隐私画面 —— 支持**随时替换外部图片（热重载无需重启）**、**原生 2K/4K 清晰度**与 **Cover 全屏无黑边铺满**。
>
> Replace RustDesk's hardcoded purple 1080p privacy screen with **any custom image** — featuring **zero-restart hot reload**, **native 2K/4K+ clarity**, and **aspect-preserving Cover fullscreen scaling**.

<p align="center">
  <img src="assets/demo_before_after.gif" alt="Official Default vs Custom 2K Privacy Mode Background Comparison" width="100%" />
</p>

---

<a id="中文说明"></a>
## 中文说明

一个基于官方 [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) 改造增强的 **RustDesk Windows 隐私模式自定义背景 DLL（`WindowInjection.dll`）**。

RustDesk 官方标准版在 Windows 上开启隐私模式（模式 1：`privacy_mode_impl_exclude_from_capture` / `win_topmost_window`）时，会将一张紫色提示图硬编码在 `WindowInjection.dll` 中，并写死按 `1920×1080` 缩放，无法在设置里直接换图。本项目彻底解决了这些问题。

### 与官方原版对比

| 特性 | 官方原版 `WindowInjection.dll` | 本项目定制版 `WindowInjection.dll` |
| :--- | :--- | :--- |
| 背景图片更换 | 硬编码紫色图，每次换图需重编译 | **支持随时替换外部图片文件**，无需重编译、无需重启服务 |
| 支持图片格式 | 仅内置编译字节数组 | `PNG` / `JPG` / `JPEG` / `BMP` / `WEBP`（Windows WIC 原生解码） |
| 热重载与文件占用 | 不支持 | 每次开启隐私模式自动检查文件更新；读入内存后**立即释放文件句柄（不锁文件）** |
| 分辨率清晰度 | 写死缩放到 `1920×1080`（2K/4K 屏模糊） | **原生高分渲染**（最高支持 8K，2K/4K 屏点对点清晰） |
| 屏幕缩放模式 | 仅 `Contain`（不同比例留黑边） | 支持 **`cover`（等比裁剪铺满，默认）** / `contain` / `stretch` |
| 兜底保护 | — | 外部图片缺失或损坏时自动回退至内置 2K 深色壁纸，确保隐私模式永不失效 |
| 运行依赖 | 依赖 MSVC 运行库 | 静态编译，**仅依赖 Windows 系统自带 DLL**，零额外依赖 |
| 多显示器 / 防截屏 | 支持（同步官方最新 `ecd8d6a1`） | 完整保留多屏、动态分辨率切换、`WDA_EXCLUDEFROMCAPTURE` 特性 |

---

### 快速使用（3 步一键部署）

> 适用环境：Windows 10 (2004 / Build 19041+) / Windows 11 (x64)，RustDesk `1.5.x`（同步官方最新 `RustDeskTempTopMostWindow` 协议）。

<p align="center">
  <img src="assets/demo_quick_install.gif" alt="3 步一键部署流程演示" width="100%" />
</p>

1. 前往 [Releases](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest) 下载 `rustdesk-custom-privacy-bg-v*-win-x64.zip` 并解压。
2. 双击运行 **`一键部署自定义隐私背景.bat`**，在弹出的 Windows UAC 管理员确认框中点击 **是**。
   - 脚本会自动定位 RustDesk 服务安装目录（默认 `C:\Program Files\RustDesk\`），自动备份官方原版 DLL，部署定制版 `WindowInjection.dll`，并在 `%APPDATA%\RustDesk\config\` 初始化默认 2K 壁纸和配置文件。
3. 开启 RustDesk 隐私模式即可看到新背景！

---

### 随时更换自己的背景图片（热重载 · 零重启）

**无需管理员权限、无需重新编译、无需重启 RustDesk 服务**：

<p align="center">
  <img src="assets/demo_hot_reload.gif" alt="动态热重载换图演示" width="100%" />
</p>

1. 将你喜欢的任意图片重命名为以下文件名之一：
   - `privacy_bg.png` / `privacy_bg.jpg` / `privacy_bg.jpeg` / `privacy_bg.bmp` / `privacy_bg.webp`
2. 放到以下任意目录（按优先级从高到低自动查找）：
   1. `%APPDATA%\RustDesk\config\`（**推荐**，用户级目录，无需管理员权限）
   2. `%LOCALAPPDATA%\rustdesk\`
   3. `WindowInjection.dll` 所在目录（如 `C:\Program Files\RustDesk\`）
3. 下次开启隐私模式时自动比对文件 `mtime` 与大小，即时热重载生效。

---

### 高级配置：`privacy_bg.ini` 与三种缩放模式

在 `%APPDATA%\RustDesk\config\privacy_bg.ini`（可参考 [assets/privacy_bg.ini.example](assets/privacy_bg.ini.example)）中可自由切换多屏缩放策略或指定任意外部路径：

<p align="center">
  <img src="assets/demo_scale_modes.gif" alt="cover / contain / stretch 三种缩放模式效果对比" width="100%" />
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

### 默认内置 2K 深色壁纸预览

即使不放任何外部图片文件，DLL 内置的兜底壁纸也会呈现如下 2560×1440 深色极简流光效果（原图见 [assets/default_privacy_bg.jpg](assets/default_privacy_bg.jpg)）：

<p align="center">
  <img src="assets/default_privacy_bg.jpg" alt="Default 2K Dark Minimalist Privacy Wallpaper" width="100%" />
</p>

---

### RustDesk 自动更新后恢复 / 还原官方原版

- **RustDesk 自动更新后**：官方更新可能会把 `WindowInjection.dll` 覆盖回原版紫色背景。只需再双击一次 **`一键部署自定义隐私背景.bat`** 即可秒恢复（不会覆盖你已配置的壁纸和 `privacy_bg.ini`）。
- **还原官方原版**：双击 **`还原官方原版背景.bat`** 即可无损还原之前自动备份的官方 `WindowInjection.dll`。

---

### 从源码自行编译

本项目使用轻量便携的 **MinGW-w64 / [w64devkit](https://github.com/skeeto/w64devkit)**（或任意支持 C++17 的 GCC / MSVC）即可编译，也支持通过 GitHub Actions 自动云端构建。

```powershell
# （可选）将自己的图片生成为内置兜底图 src/img.cpp
python tools/img2cpp.py assets/default_privacy_bg.jpg -o src/img.cpp

# 使用 MinGW-w64 g++ 编译零依赖 x64 WindowInjection.dll
mkdir build
g++ -std=c++17 -O2 -s -Wall -Wextra `
  -shared -DUNICODE -D_UNICODE -DWINDOWINJECTION_EXPORTS `
  -static -static-libgcc -static-libstdc++ `
  "-Wl,--subsystem,windows" `
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32

# 校验 PE 架构与系统 DLL 导入表
python tests/verify_pe.py build/WindowInjection.dll
```

---

<a id="english"></a>
## English

An enhanced drop-in replacement for RustDesk's Windows Privacy Mode **`WindowInjection.dll`**, based on the official [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) repository.

Official RustDesk hardcodes a 1920×1080 purple `"Privacy Mode"` PNG directly inside `WindowInjection.dll` with no UI option to change it. This project upgrades the DLL with **runtime external image loading, zero-restart hot reload, native 2K/4K+ clarity, and aspect-preserving Cover fullscreen scaling**.

### Key Features

- **Dynamic External Wallpaper (Zero Recompile & Zero Restart)**: Drop `privacy_bg.png` / `.jpg` / `.jpeg` / `.bmp` / `.webp` into `%APPDATA%\RustDesk\config\`. The DLL checks file timestamps whenever Privacy Mode turns on (`WM_RUSTDESK_SHOW_WINDOWS`) and hot-reloads automatically.
- **Zero File Locking**: Reads external image files completely into memory and closes the file handle immediately, so you can edit or replace your wallpaper anytime without "file in use" errors.
- **Native 2K / 4K / High-DPI Rendering**: Removes the hardcoded `1920×1080` downscale limit (up to 8K native WIC decoding) with high-quality GDI+ bicubic scaling and `WrapModeTileFlipXY` edge anti-bleed.
- **Flexible Scaling Modes via `privacy_bg.ini`**: Supports `cover` (default, fullscreen without black bars or distortion), `contain`, and `stretch`, plus optional custom `image=` path.
- **Safe Built-in Fallback**: Embeds a clean 2560×1440 dark minimalist wallpaper as fallback if the external file is missing or unreadable.
- **Zero Extra Dependencies**: Statically linked x64 DLL importing only standard Windows system libraries (`KERNEL32`, `USER32`, `GDI32`, `gdiplus`, `ole32`, `SHELL32`, `msvcrt`).
- **Transparent CI Builds**: Built and verified automatically by [GitHub Actions](.github/workflows/build.yml) with PE import checks and rendering tests.

### Quick Start & Visual Walkthrough

<p align="center">
  <img src="assets/demo_quick_install.gif" alt="3-Step Quick Deployment Walkthrough" width="100%" />
</p>

1. Download the latest `rustdesk-custom-privacy-bg-v*-win-x64.zip` from [Releases](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest) and extract it.
2. Run **`scripts/Deploy-PrivacyDLL.ps1`** (or double-click `一键部署自定义隐私背景.bat`) and approve the Windows UAC prompt.
   - Automatically detects your RustDesk installation directory, backs up the official `WindowInjection.dll`, deploys the custom DLL, and initializes `%APPDATA%\RustDesk\config\privacy_bg.ini`.
3. To change your wallpaper anytime later, simply replace `%APPDATA%\RustDesk\config\privacy_bg.png` (or `.jpg`/`.bmp`/`.webp`) — no admin rights or service restart needed.
4. To roll back to the official DLL at any time, run `Deploy-PrivacyDLL.ps1 -Rollback` (or double-click `还原官方原版背景.bat`).

### Hot Reload & Scaling Modes

<p align="center">
  <img src="assets/demo_hot_reload.gif" alt="Dynamic Hot Reload Demo" width="100%" />
</p>

<p align="center">
  <img src="assets/demo_scale_modes.gif" alt="Cover vs Contain vs Stretch Scaling Modes" width="100%" />
</p>

When `RuntimeBroker_rustdesk.exe` loads `WindowInjection.dll`, it resolves the logged-in user's directories via `SHGetKnownFolderPath` (safe even when spawned by the SYSTEM RustDesk service) in this priority order:

1. `%APPDATA%\RustDesk\config\` *(recommended — user-writable, survives app updates)*
2. `%LOCALAPPDATA%\rustdesk\`
3. The directory containing `WindowInjection.dll` (e.g., `C:\Program Files\RustDesk\`)

In each directory, it first checks `privacy_bg.ini` (`[Background]` → `mode`, `image`), then `privacy_bg.{png,jpg,jpeg,bmp,webp}`, and finally falls back to the built-in 2K wallpaper.

### Build from Source

```powershell
# (Optional) Bake a custom fallback image into src/img.cpp
python tools/img2cpp.py assets/default_privacy_bg.jpg -o src/img.cpp

# Compile with MinGW-w64 / w64devkit
mkdir build
g++ -std=c++17 -O2 -s -Wall -Wextra `
  -shared -DUNICODE -D_UNICODE -DWINDOWINJECTION_EXPORTS `
  -static -static-libgcc -static-libstdc++ `
  "-Wl,--subsystem,windows" `
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32

# Run PE verification
python tests/verify_pe.py build/WindowInjection.dll
```

---

## Credits & License

- Derived from [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) (MIT License, Copyright © 2022 fufesou), originally inspired by [ADeltaX/MobileShell](https://github.com/ADeltaX/MobileShell).
- Built for use with [RustDesk](https://github.com/rustdesk/rustdesk).
- Released under the [MIT License](LICENSE).
