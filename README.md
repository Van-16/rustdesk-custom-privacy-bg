# RustDesk Custom Privacy Mode Background (`WindowInjection.dll`)

[![Build & Release](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml/badge.svg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Van-16/rustdesk-custom-privacy-bg)](https://github.com/Van-16/rustdesk-custom-privacy-bg/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D6.svg)](#)

**[English](#english) | [中文说明](#中文说明)**

> Replace RustDesk's hardcoded purple 1080p privacy screen with a **clean 2K black screen out of the box** (or **any custom image** with zero-restart hot reload & native 2K/4K+ clarity), **hide the host physical mouse cursor** while keeping remote dynamic cursors intact, and **mute host physical speakers** while keeping remote audio streaming uninterrupted.
>
> 告别官方硬编码的紫色 1080p 隐私画面 —— **开箱即用清爽 2K 黑屏保护画面**（支持随时热重载替换任意外部图片、原生 2K/4K 清晰度与 Cover 无黑边铺满），并支持**隐藏被控端物理鼠标指针**（不影响控制端动态光标）与**被控端扬声器单独静音**（控制端远控声音保持正常）两大隐私增强特性。

---

<a id="english"></a>
## English

An enhanced drop-in replacement for RustDesk's Windows Privacy Mode **`WindowInjection.dll`**, based on the official [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) repository.

When Privacy Mode (Mode 1: `privacy_mode_impl_exclude_from_capture` / `win_topmost_window`) is enabled on Windows, standard RustDesk hardcodes a purple `"Privacy Mode"` PNG inside `WindowInjection.dll`, forces scaling to `1920×1080`, leaves the host mouse cursor visibly moving across the privacy screen, and continues playing audio out of the host's physical speakers. This project solves all of those limitations in a single drop-in DLL with zero external helper binaries.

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
| Host physical mouse cursor | Remains visible and moves on top of the privacy screen | **Hidden on host screen (`MagShowSystemCursor`)** while controller keeps full dynamic cursors |
| Host physical speaker audio | Plays simultaneously on host speakers and controller | **Auto-mutes host speakers (`IAudioEndpointVolume`)** while remote audio stays alive, with optional `lock_mute` |
| Crash / force-kill safety | — | Built-in zero-extra-file `rundll32` watchdog (`PrivacyWatchdogW`) automatically restores cursor & audio on unexpected termination |
| Fallback protection | — | Missing image (or invalid `image=` path) falls back to the built-in 2K black screen; if a new file fails to decode while a valid image is already loaded in memory, the previous valid image is preserved (never blanking) |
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
3. Enable RustDesk Privacy Mode (**Mode 1** / `win_topmost_window` — Mode 2 does not use `WindowInjection.dll`) — enjoy your custom 2K black screen, invisible host mouse cursor, and silent host speakers!

---

### Change Your Wallpaper Anytime (Hot Reload · Zero Restart)

**No administrator privileges, no recompilation, and no RustDesk service restart required:**

<p align="center">
  <img src="assets/demo_hot_reload_en.gif" alt="Dynamic Wallpaper Hot Reload Demo" width="100%" />
</p>

1. Name any image file you like as one of:
   - `privacy_bg.png` / `privacy_bg.jpg` / `privacy_bg.jpeg` / `privacy_bg.bmp` / `privacy_bg.webp`
2. Place it in any of the following folders (resolved via `SHGetKnownFolderPath` + token-based `GetUserProfileDirectoryW` so it works reliably even when RustDesk's SYSTEM service spawns `RuntimeBroker_rustdesk.exe` with `lpEnvironment = NULL`; checked in priority order):
   1. `%APPDATA%\RustDesk\config\` *(**recommended** — user-writable, no admin required, survives updates)*
   2. `%LOCALAPPDATA%\rustdesk\`
   3. The directory containing `WindowInjection.dll` (e.g., `C:\Program Files\RustDesk\`)
3. On the **next Privacy Mode activation**, the DLL checks the file's modification time (`mtime`) and size and reloads it automatically (changes are **not** refreshed mid-session — if replaced while Privacy Mode is already active, toggle Privacy Mode off and on once).

---

### Privacy Mode Enhancements: Hide Host Cursor & Mute Host Speakers

Both enhancements are enabled by default and hot-reloaded from `%APPDATA%\RustDesk\config\privacy_bg.ini`:

- **Hide host physical mouse cursor (`hide_cursor=1`)**:
  - Uses the Windows Magnification API (`MagShowSystemCursor(FALSE)`) to suppress the physical DWM pointer on the host screen without requiring administrator or `UIAccess` privileges.
  - Because `GetCursorInfo()` and `GetIconInfo()` continue reporting live cursor visibility, coordinates, and dynamic shapes, the **controller side still sees normal real-time cursors** (arrow, I-beam, hand, resize, etc.).
- **Mute host physical speakers while preserving remote audio (`mute_host_audio=auto`)**:
  - On audio outputs that support **hardware post-loopback mute** (`ENDPOINT_HARDWARE_SUPPORT_MUTE`, such as standard Realtek/Intel HD Audio laptop speakers and motherboard audio), calling `IAudioEndpointVolume::SetMute(TRUE)` silences the physical speakers while Windows WASAPI Loopback keeps streaming full audio to the RustDesk controller.
  - In `auto` mode (recommended default), if the active output does **not** report hardware mute support (for example, certain Bluetooth headsets or software-only virtual endpoints where muting would also silence remote loopback), host muting is automatically skipped so remote audio is never cut off. Set `mute_host_audio=force` to always mute, or `off` to disable.
- **Optional Mute Lock (`lock_mute=1`)**:
  - By default in Windows, dragging the taskbar volume slider or pressing keyboard volume keys automatically unmutes the device.
  - With `lock_mute=1` (default), a lightweight `IAudioEndpointVolumeCallback` listener automatically re-asserts mute if the endpoint is unmuted during an active Privacy Mode session, then detaches and restores the exact original mute state the instant Privacy Mode exits. Set `lock_mute=0` if you prefer to allow manual unmuting during Privacy Mode.
- **Built-in Crash / Force-Kill Watchdog (`PrivacyWatchdogW`)**:
  - Whenever cursor hiding or host muting is active, the DLL persists state to `%LOCALAPPDATA%\Temp\rustdesk_privacy_guard.ini` and spawns a lightweight sleeping `%SystemRoot%\System32\rundll32.exe "<path>\WindowInjection.dll",PrivacyWatchdog <pid>` watcher.
  - If `RuntimeBroker_rustdesk.exe` ever crashes or is force-terminated (`TerminateProcess`), the watchdog wakes immediately, restores the host cursor and original audio mute state, and cleans up the guard file.

---

### Advanced Configuration (`privacy_bg.ini` & Scaling Modes)

Edit `%APPDATA%\RustDesk\config\privacy_bg.ini` (see [assets/privacy_bg.ini.example](assets/privacy_bg.ini.example)) to configure scaling modes, custom image paths, cursor hiding, host audio mute, and mute lock:

<p align="center">
  <img src="assets/demo_scale_modes_en.gif" alt="Cover, Contain, and Stretch Scaling Modes Comparison" width="100%" />
</p>

```ini
[Background]
; cover   = Aspect-preserving fullscreen fill (default: no black bars, no distortion)
; contain = Aspect-preserving centered fit (entire image visible, dark edge fill)
; stretch = Stretch to screen edges (may stretch on ultrawide/portrait displays)
mode=cover

; Optional: explicit path to any image file
; - Leave empty to auto-detect privacy_bg.{png,jpg,jpeg,bmp,webp}
; - If set to a non-existent path, falls back directly to the built-in 2K black screen
; image=D:\Wallpapers\my_wallpaper.png
image=

[Privacy]
; Hide host physical mouse cursor during Privacy Mode (controller keeps full dynamic cursor)
; 1 = enabled (default) | 0 = disabled
hide_cursor=1

; Mute host physical speakers while keeping remote audio streaming alive
; auto  = mute only if active output supports hardware mute (default, safe for WASAPI loopback)
; force = always mute the default playback endpoint
; off   = disabled
mute_host_audio=auto

; Prevent accidental unmuting (e.g. dragging Windows volume slider) while Privacy Mode is active
; 1 = enabled (default) | 0 = disabled (allow manual unmuting during Privacy Mode)
lock_mute=1
```

---

### Default Built-in 2K Black Screen Preview

Even without any external image file on disk, the DLL embeds this crisp lossless 2560×1440 pure-black protection screen featuring the official RustDesk vector logo and `Nunito` typography as its built-in fallback (source image: [assets/default_privacy_bg.png](assets/default_privacy_bg.png)):

<p align="center">
  <img src="assets/default_privacy_bg.png" alt="Default 2K RustDesk Black Screen Protection Background" width="100%" />
</p>

---

### After RustDesk Auto-Updates, Rolling Back, Uninstall & Emergency Restore

- **After RustDesk auto-updates**: An official RustDesk update may overwrite `WindowInjection.dll` back to the default purple screen. Simply double-click **`Install-CustomPrivacyBG.bat`** again to restore it instantly — your existing custom wallpaper and `privacy_bg.ini` will **not** be overwritten.
- **Roll back to official DLL (keeps config & backups)**: Double-click **`Restore-OfficialBG.bat`** to restore the backed-up official `WindowInjection.dll` while keeping your custom wallpaper, `privacy_bg.ini`, and backup folder. Before overwriting, the script performs a **strict positive-match check** (skips any validly signed official DLL and only restores when the target hash matches the deployed custom DLL baseline, unless `-ForceRollback` is passed), so a newer official DLL from a RustDesk auto-update or unsigned Nightly build will **never** be downgraded by an older backup. *(If the `WindowInjection.custom.dll` baseline was manually deleted, pass `-ForceRollback` or reinstall official RustDesk over the existing installation to restore it.)* It also preserves and validates the invoking standard user's `%APPDATA%` / `%LOCALAPPDATA%` across cross-account UAC elevation.
- **Complete uninstall & cleanup**: Run one of the following in PowerShell inside the extracted release folder *(if running from a cloned Git repo, use `scripts\Deploy-PrivacyDLL.ps1` instead; triggers UAC automatically and is safe to run repeatedly or after RustDesk has been uninstalled)*:
  ```powershell
  # Restore official DLL + remove backup folder & guard state file (preserves your wallpaper & privacy_bg.ini)
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -Uninstall

  # Also delete privacy_bg.{png,jpg,jpeg,bmp,webp} and privacy_bg.ini in %APPDATA%\RustDesk\config\
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -Uninstall -PurgeConfig
  ```
  | Path | `-Rollback` | `-Uninstall` | `-Uninstall -PurgeConfig` |
  | :--- | :---: | :---: | :---: |
  | `C:\Program Files\RustDesk\WindowInjection.dll` & `%LOCALAPPDATA%\rustdesk\WindowInjection.dll` | Restore (anti-downgrade) | Restore (anti-downgrade) | Restore (anti-downgrade) |
  | `%APPDATA%\RustDesk\custom_privacy\` (custom DLL & official backups) | Kept | **Deleted** | **Deleted** |
  | `%LOCALAPPDATA%\Temp\rustdesk_privacy_guard.ini` | — | **Deleted** | **Deleted** |
  | `%APPDATA%\RustDesk\config\privacy_bg.*` & `privacy_bg.ini` | Kept | Kept | **Deleted** |

  If you already uninstalled RustDesk manually and only want to remove leftover files:
  ```powershell
  Remove-Item -Recurse -Force "$env:APPDATA\RustDesk\custom_privacy" -ErrorAction SilentlyContinue
  Remove-Item -Force "$env:LOCALAPPDATA\Temp\rustdesk_privacy_guard.ini" -ErrorAction SilentlyContinue
  # Optional: remove custom wallpaper & config
  # Remove-Item "$env:APPDATA\RustDesk\config\privacy_bg.*", "$env:APPDATA\RustDesk\config\privacy_bg.ini" -ErrorAction SilentlyContinue
  ```
- **Manual emergency restore (no admin required)**: If you ever need to force-restore cursor visibility and audio mute state manually, run in the extracted release folder *(or `scripts\Deploy-PrivacyDLL.ps1` in a cloned repo)*:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -EmergencyRestore
  ```
  or directly via `rundll32`:
  ```cmd
  rundll32.exe "C:\Program Files\RustDesk\WindowInjection.dll",PrivacyWatchdog 0
  ```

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
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp src/privacy_guard.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32 -ladvapi32

# Verify PE x64 architecture, PrivacyWatchdogW export, and system-only DLL imports
python tests/verify_pe.py build/WindowInjection.dll
```

<details>
<summary><strong>Verify CI Build Provenance <em>(optional)</em></strong></summary>

Releases publish GitHub Artifact Attestations (Sigstore) alongside `SHA256SUMS.txt`. You can cryptographically verify that a downloaded DLL or ZIP was built by this repository's GitHub Actions workflow via:

```powershell
gh attestation verify WindowInjection.dll --owner Van-16
```

*(Note: Build attestations prove source provenance and integrity only; they are not Windows Authenticode code signatures and will **not** suppress Windows SmartScreen or antivirus prompts.)*

</details>

---

### Credits & License

- Derived from [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) (MIT License, Copyright © 2022 fufesou), originally inspired by [ADeltaX/MobileShell](https://github.com/ADeltaX/MobileShell).
- Built for use with [RustDesk](https://github.com/rustdesk/rustdesk).
- Released under the [MIT License](LICENSE).

---

<a id="中文说明"></a>
## 中文说明

一个基于官方 [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow) 改造增强的 **RustDesk Windows 隐私模式增强版 DLL（`WindowInjection.dll`）**。

RustDesk 官方标准版在 Windows 上开启隐私模式（模式 1：`privacy_mode_impl_exclude_from_capture` / `win_topmost_window`）时，会将一张紫色 `"Privacy Mode"` 提示图硬编码在 `WindowInjection.dll` 中、写死按 `1920×1080` 缩放，并且被控端依然能看到鼠标指针移动、被控端扬声器也会同步发声。本项目通过单个零依赖替换 DLL 一站式解决了上述全部痛点。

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
| 被控端鼠标指针 | 仍会显示在隐私画面上并随远控同步移动 | **自动隐藏被控端物理指针（`MagShowSystemCursor`）**，控制端动态光标完全不受影响 |
| 被控端扬声器声音 | 远控播放声音时被控端与控制端同时外放 | **自动静音被控端物理扬声器（`IAudioEndpointVolume`）**，控制端声音正常播放，支持可选静音锁 `lock_mute` |
| 崩溃 / 强杀防卡死 | — | 内置零额外文件的 `rundll32` 看门狗（`PrivacyWatchdogW`），异常终止时毫秒级自动恢复光标与音量 |
| 兜底保护 | — | 外部图片缺失（或 `image=` 路径无效）时自动回退至内置 2K 黑屏保护画面；新图解码失败时若内存已有旧有效图则保留旧画面，无旧图时回退内置黑屏，确保隐私模式永不失效 |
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
3. 在控制端开启 RustDesk **隐私模式（模式 1 / `win_topmost_window`）**（本 DLL 仅作用于基于置顶窗口的模式 1，模式 2 不会加载 `WindowInjection.dll`），即可体验清爽 2K 黑屏保护、被控端隐形光标与被控端单独静音！

---

### 随时更换自己的背景图片（热重载 · 零重启）

**无需管理员权限、无需重新编译、无需重启 RustDesk 服务**：

<p align="center">
  <img src="assets/demo_hot_reload_zh.gif" alt="动态热重载换图演示" width="100%" />
</p>

1. 将你喜欢的任意图片重命名为以下文件名之一：
   - `privacy_bg.png` / `privacy_bg.jpg` / `privacy_bg.jpeg` / `privacy_bg.bmp` / `privacy_bg.webp`
2. 放到以下任意目录（底层结合 `SHGetKnownFolderPath` 与基于用户 Token SID 的 `GetUserProfileDirectoryW` 解析路径，确保由 SYSTEM 服务以 `lpEnvironment = NULL` 拉起 `RuntimeBroker_rustdesk.exe` 时也能精准读取；按优先级从高到低查找）：
   1. `%APPDATA%\RustDesk\config\`（**推荐**，用户级目录，无需管理员权限且更新不丢失）
   2. `%LOCALAPPDATA%\rustdesk\`
   3. `WindowInjection.dll` 所在目录（如 `C:\Program Files\RustDesk\`）
3. 在**下次开启隐私模式时**自动比对文件修改时间（`mtime`）与大小并重载生效（隐私模式开启期间不中途刷新；若在中途替换了图片，先退出再重新开启隐私模式即可）。

---

### 隐私增强特性：隐藏被控端鼠标与被控端单独静音

以下两项增强特性默认开启，均可在 `%APPDATA%\RustDesk\config\privacy_bg.ini` 中热重载开关：

- **隐藏被控端物理鼠标指针（`hide_cursor=1`）**：
  - 调用 Windows Magnification API（`MagShowSystemCursor(FALSE)`）从系统合成层隐藏被控端物理屏幕的鼠标指针，无需管理员或 `UIAccess` 权限。
  - 由于 `GetCursorInfo()` 与 `GetIconInfo()` 仍正常返回可见状态、实时坐标和动态光标形态，**控制端依然能流畅看到完整的动态远端光标**（箭头、工字光标、手型、缩放箭头等）。
- **被控端物理扬声器单独静音（`mute_host_audio=auto`）**：
  - 对于支持**硬件后级静音**（`ENDPOINT_HARDWARE_SUPPORT_MUTE`，如常见 Realtek / Intel 高清晰度音频笔记本扬声器与主板声卡）的输出设备，调用 `IAudioEndpointVolume::SetMute(TRUE)` 只静音物理功放输出，Windows WASAPI 环回采集不受影响，**控制端仍可正常听到完整声音**。
  - 默认的 `auto` 模式会自动检测硬件静音能力：如果当前输出设备为纯软件静音设备（例如部分蓝牙耳机或虚拟声卡，静音会连带切断远端环回音频），会自动跳过静音以避免远端无声；如需强制静音可设为 `force`，关闭可设为 `off`。
- **可选防误触静音锁（`lock_mute=1`）**：
  - Windows 默认在拖动任务栏音量条或按键盘音量键时会自动解除静音。
  - 开启 `lock_mute=1`（默认）后，通过轻量级的 `IAudioEndpointVolumeCallback` 回调监听，隐私模式期间即便误拖音量滑块也会自动重新静音；退出隐私模式瞬间立刻解绑回调并还原至隐私模式前的原始静音状态。若希望隐私期间允许手动解除静音，可改为 `lock_mute=0`。
- **内置崩溃 / 强杀看门狗（`PrivacyWatchdogW`）**：
  - 只要启用了隐藏光标或被控端静音，DLL 会先将原始状态写入 `%LOCALAPPDATA%\Temp\rustdesk_privacy_guard.ini`，并拉起零额外文件的休眠看门狗进程 `%SystemRoot%\System32\rundll32.exe "<路径>\WindowInjection.dll",PrivacyWatchdog <pid>`。
  - 即使 `RuntimeBroker_rustdesk.exe` 异常崩溃或被强杀（`TerminateProcess`），看门狗也会立刻唤醒，自动恢复被控端光标与原始音量状态并清理状态文件。

---

### 高级配置：`privacy_bg.ini` 与功能开关

编辑 `%APPDATA%\RustDesk\config\privacy_bg.ini`（可参考 [assets/privacy_bg.ini.example](assets/privacy_bg.ini.example)），即可自由切换多屏缩放策略、指定外部图片路径或调整隐私增强选项：

<p align="center">
  <img src="assets/demo_scale_modes_zh.gif" alt="cover / contain / stretch 三种缩放模式效果对比" width="100%" />
</p>

```ini
[Background]
; cover   = 等比裁剪铺满全屏（默认推荐：无黑边、不变形）
; contain = 等比居中完整显示（保留原图四角，边缘深色填充）
; stretch = 拉伸铺满全屏（超宽屏/竖屏会略微拉伸）
mode=cover

; 可选：指定任意绝对路径图片
; - 留空：自动查找 privacy_bg.{png,jpg,jpeg,bmp,webp}
; - 若填写了不存在的路径，则直接回退至内置 2K 黑屏（不再静默扫描其他目录的 privacy_bg.*）
; image=D:\Wallpapers\my_wallpaper.png
image=

[Privacy]
; 隐私模式期间隐藏被控端物理鼠标指针（不影响控制端动态光标）
; 1 = 开启（默认） | 0 = 关闭
hide_cursor=1

; 隐私模式期间单独静音被控端物理扬声器（控制端声音保持正常）
; auto  = 仅在当前播放设备支持硬件后级静音时自动静音（默认推荐，避免误静音软件静音设备的远端声流）
; force = 强制静音当前默认播放设备
; off   = 关闭
mute_host_audio=auto

; 防误触静音锁：防止隐私模式期间误拖被控端音量条或误触音量键导致解除静音
; 1 = 开启（默认） | 0 = 关闭（允许隐私期间手动解除静音）
lock_mute=1
```

---

### 默认内置 2K 黑屏保护画面预览

即使不放任何外部图片文件，DLL 内置的兜底画面也会呈现如下 2560×1440 无损纯黑保护界面，采用 RustDesk 官方矢量 Logo 与官方 `Nunito` 字体构建（原图见 [assets/default_privacy_bg.png](assets/default_privacy_bg.png)）：

<p align="center">
  <img src="assets/default_privacy_bg.png" alt="默认内置 2K RustDesk 黑屏保护画面预览" width="100%" />
</p>

---

### RustDesk 自动更新后恢复、还原官方原版、彻底卸载与应急恢复

- **RustDesk 自动更新后**：官方更新可能会把 `WindowInjection.dll` 覆盖回原版紫色背景。只需再次双击 **`Install-CustomPrivacyBG.bat`** 即可秒恢复，**不会覆盖**你已配置的壁纸和 `privacy_bg.ini`。
- **还原官方原版（保留配置与备份目录）**：双击 **`Restore-OfficialBG.bat`** 还原官方 `WindowInjection.dll`。还原前脚本执行**严格正向校验**（遇到有效签名的官方正版 DLL 自动跳过，且仅在目标哈希与已部署定制版基准一致时才还原，除非显式传入 `-ForceRollback`），既防止 RustDesk 自动更新后的新版官方 DLL 被旧备份误降级，也避免误覆未签名 Nightly/自编译版本*（若因手动删除 `WindowInjection.custom.dll` 导致基准丢失，可使用 `Deploy-PrivacyDLL.ps1 -Rollback -ForceRollback` 或直接覆盖安装官方 RustDesk 恢复）*；同时跨账号 UAC 提权时会自动透传并校验原登录用户的 `%APPDATA%` / `%LOCALAPPDATA%` 目录。
- **彻底卸载与清理残留**：如需移除所有备份 DLL 与残留文件，在**解压后的发布包根目录**打开 PowerShell 运行以下命令*（若在克隆的源码仓库根目录运行，请将路径改为 `scripts\Deploy-PrivacyDLL.ps1`；命令会自动触发 UAC，支持重复执行及卸载 RustDesk 后清理）*：
  ```powershell
  # 还原官方 DLL + 删除备份目录与看门狗状态文件（保留你的壁纸与 privacy_bg.ini）
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -Uninstall

  # 同时删除 %APPDATA%\RustDesk\config\ 下的 privacy_bg.* 与 privacy_bg.ini（不影响同目录其他 RustDesk 配置）
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -Uninstall -PurgeConfig
  ```
  | 路径 | `-Rollback` | `-Uninstall` | `-Uninstall -PurgeConfig` |
  | :--- | :---: | :---: | :---: |
  | `C:\Program Files\RustDesk\WindowInjection.dll` 与 `%LOCALAPPDATA%\rustdesk\WindowInjection.dll` | 还原（防降级） | 还原（防降级） | 还原（防降级） |
  | `%APPDATA%\RustDesk\custom_privacy\`（定制版副本与官方备份） | 保留 | **删除** | **删除** |
  | `%LOCALAPPDATA%\Temp\rustdesk_privacy_guard.ini` | — | **删除** | **删除** |
  | `%APPDATA%\RustDesk\config\privacy_bg.*` 与 `privacy_bg.ini` | 保留 | 保留 | **删除** |

  若你已先卸载了 RustDesk、仅需手动删除残留文件：
  ```powershell
  Remove-Item -Recurse -Force "$env:APPDATA\RustDesk\custom_privacy" -ErrorAction SilentlyContinue
  Remove-Item -Force "$env:LOCALAPPDATA\Temp\rustdesk_privacy_guard.ini" -ErrorAction SilentlyContinue
  # 可选：若不再需要自定义背景与配置
  # Remove-Item "$env:APPDATA\RustDesk\config\privacy_bg.*", "$env:APPDATA\RustDesk\config\privacy_bg.ini" -ErrorAction SilentlyContinue
  ```
- **手动应急恢复（无需管理员权限）**：若极端情况下需要手动强制恢复鼠标指针和声音状态，在解压后的发布包根目录执行*（源码仓库中为 `scripts\Deploy-PrivacyDLL.ps1`）*：
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Deploy-PrivacyDLL.ps1 -EmergencyRestore
  ```
  或直接运行：
  ```cmd
  rundll32.exe "C:\Program Files\RustDesk\WindowInjection.dll",PrivacyWatchdog 0
  ```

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
  src/dllmain.cpp src/bitmap_loader.cpp src/img.cpp src/privacy_guard.cpp `
  -o build/WindowInjection.dll `
  -lgdiplus -lwindowscodecs -lole32 -luuid -lshell32 -lgdi32 -luser32 -ladvapi32

# 校验 PE x64 架构、PrivacyWatchdogW 导出表与系统 DLL 导入表
python tests/verify_pe.py build/WindowInjection.dll
```

<details>
<summary><strong>校验 CI 构建来源证明<em>（可选）</em></strong></summary>

正式版除 `SHA256SUMS.txt` 外还将同步生成 GitHub Artifact Attestations（Sigstore 来源证明），可通过以下命令密码学验证下载的 DLL 或压缩包确由本仓库 GitHub Actions 构建：

```powershell
gh attestation verify WindowInjection.dll --owner Van-16
```

*（注：构建来源证明仅用于验证构建来源与文件完整性，**不等于** Windows Authenticode 代码签名，因此**不会**消除 SmartScreen 或杀软提示。）*

</details>

---

### 致谢与开源协议

- 源码基于 [rustdesk-org/RustDeskTempTopMostWindow](https://github.com/rustdesk-org/RustDeskTempTopMostWindow)（MIT License，Copyright © 2022 fufesou），最初灵感源自 [ADeltaX/MobileShell](https://github.com/ADeltaX/MobileShell)。
- 专为 [RustDesk](https://github.com/rustdesk/rustdesk) 打造。
- 本项目采用 [MIT License](LICENSE) 开源。
