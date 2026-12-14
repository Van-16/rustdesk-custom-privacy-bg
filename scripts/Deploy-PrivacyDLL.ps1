param(
    [switch]$Rollback,
    [switch]$EmergencyRestore,
    [switch]$NoPause
)

$ErrorActionPreference = 'Stop'
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

$ConfigDir = Join-Path $env:APPDATA 'RustDesk\config'
$StoreDir = Join-Path $env:APPDATA 'RustDesk\custom_privacy'
$StoredCustomDll = Join-Path $StoreDir 'WindowInjection.custom.dll'
$OfficialBak = Join-Path $StoreDir 'WindowInjection.official.bak.dll'
$LocalAppDataDir = Join-Path $env:LOCALAPPDATA 'rustdesk'

# Locate RustDesk installation directory (Registry InstallLocation -> default Program Files)
$InstallDir = $null
foreach ($regPath in @(
    'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
)) {
    $item = Get-ItemProperty $regPath -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -like '*RustDesk*' -and $_.InstallLocation } | Select-Object -First 1
    if ($item -and (Test-Path $item.InstallLocation)) {
        $InstallDir = $item.InstallLocation.TrimEnd('\')
        break
    }
}
if (-not $InstallDir -and (Test-Path 'C:\Program Files\RustDesk')) {
    $InstallDir = 'C:\Program Files\RustDesk'
}

# Resolve custom DLL source: prefer WindowInjection.dll next to this script, else stored/installed copy
$LocalCustomCandidates = @(
    (Join-Path $ScriptDir 'WindowInjection.dll'),
    (Join-Path $ScriptDir 'WindowInjection.custom.dll'),
    (Join-Path (Split-Path -Parent $ScriptDir) 'build\WindowInjection.dll'),
    $StoredCustomDll
)
$CustomDll = $LocalCustomCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1

# Emergency restore mode: no Administrator privileges required
if ($EmergencyRestore) {
    Write-Host '=== 应急恢复被控端鼠标指针与音量状态 / Emergency Restore Cursor & Audio ===' -ForegroundColor Cyan
    $wdCandidates = @()
    if ($InstallDir) { $wdCandidates += (Join-Path $InstallDir 'WindowInjection.dll') }
    if ($CustomDll) { $wdCandidates += $CustomDll }
    $wdDll = $wdCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $wdDll) {
        Write-Host '[错误] 未找到定制版 WindowInjection.dll。' -ForegroundColor Red
        if (-not $NoPause) { Pause }
        exit 1
    }
    $rundll = Join-Path $env:SystemRoot 'System32\rundll32.exe'
    $p = Start-Process -FilePath $rundll -ArgumentList "`"$wdDll`",PrivacyWatchdog 0" -PassThru -Wait
    Write-Host "[完成] 已执行恢复指令 (ExitCode=$($p.ExitCode))。" -ForegroundColor Green
    if (-not $NoPause) {
        Write-Host ''
        Pause
    }
    exit $p.ExitCode
}

# Check Administrator privileges; self-elevate via UAC if needed
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"")
    if ($Rollback) { $argList += '-Rollback' }
    if ($NoPause) { $argList += '-NoPause' }
    $proc = Start-Process -FilePath 'powershell.exe' -ArgumentList $argList -Verb RunAs -PassThru -Wait
    exit $proc.ExitCode
}

New-Item -ItemType Directory -Force -Path $ConfigDir, $StoreDir | Out-Null

$SourceDll = if ($Rollback) { $OfficialBak } else { $CustomDll }
$ActionName = if ($Rollback) { '还原 RustDesk 官方原版 WindowInjection.dll' } else { '部署自定义 RustDesk 隐私模式 WindowInjection.dll' }

Write-Host "=== $ActionName ===" -ForegroundColor Cyan
if (-not $SourceDll -or -not (Test-Path $SourceDll)) {
    Write-Host '[错误] 未找到目标 DLL 文件！' -ForegroundColor Red
    if ($Rollback) {
        Write-Host "未找到官方原版备份: $OfficialBak" -ForegroundColor Yellow
    } else {
        Write-Host '请确保 WindowInjection.dll 与本脚本位于同一目录（或从 Releases 下载完整压缩包）。' -ForegroundColor Yellow
    }
    if (-not $NoPause) { Pause }
    exit 1
}

# Keep a persistent copy of the custom DLL in %APPDATA%\RustDesk\custom_privacy
if (-not $Rollback -and ($SourceDll -ne $StoredCustomDll)) {
    Copy-Item -Force $SourceDll $StoredCustomDll
}

# Stop lingering RuntimeBroker_rustdesk.exe so WindowInjection.dll is not locked
$brokers = Get-Process -Name 'RuntimeBroker_rustdesk' -ErrorAction SilentlyContinue
if ($brokers) {
    Write-Host '检测到正在运行的 RuntimeBroker_rustdesk.exe，正在结束以解除文件占用...' -ForegroundColor Yellow
    $brokers | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 400
}

# Wait briefly if a PrivacyWatchdog rundll32 process is finishing recovery so the DLL unlocks cleanly
for ($i = 0; $i -lt 15; $i++) {
    $wd = Get-CimInstance Win32_Process -Filter "Name='rundll32.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -like '*PrivacyWatchdog*' }
    if (-not $wd) { break }
    Start-Sleep -Milliseconds 200
}

$srcHash = (Get-FileHash -Algorithm SHA256 $SourceDll).Hash
$deployedCount = 0

# 1. Deploy to installed RustDesk directory (active Windows Service path)
if ($InstallDir -and (Test-Path $InstallDir)) {
    $targetDll = Join-Path $InstallDir 'WindowInjection.dll'
    if (-not $Rollback -and (Test-Path $targetDll)) {
        $curHash = (Get-FileHash -Algorithm SHA256 $targetDll).Hash
        if ($curHash -ne $srcHash) {
            $sig = Get-AuthenticodeSignature $targetDll
            if ($sig.Status -eq 'Valid' -or -not (Test-Path $OfficialBak)) {
                Copy-Item -Force $targetDll $OfficialBak
                Write-Host "已备份官方原版 DLL: $OfficialBak" -ForegroundColor DarkGray
            }
        }
    }
    Copy-Item -Force $SourceDll $targetDll
    $dstHash = (Get-FileHash -Algorithm SHA256 $targetDll).Hash
    if ($dstHash -ne $srcHash) {
        Write-Host "[错误] 哈希校验失败: $targetDll" -ForegroundColor Red
        if (-not $NoPause) { Pause }
        exit 2
    }
    Write-Host "[成功] 已更新服务目录: $targetDll" -ForegroundColor Green
    $deployedCount++
}

# 2. Sync to %LOCALAPPDATA%\rustdesk if present (portable / installer unpack copy)
if (Test-Path $LocalAppDataDir) {
    $localDll = Join-Path $LocalAppDataDir 'WindowInjection.dll'
    if (-not $Rollback -and (Test-Path $localDll) -and -not (Test-Path $OfficialBak)) {
        Copy-Item -Force $localDll $OfficialBak
    }
    Copy-Item -Force $SourceDll $localDll
    Write-Host "[成功] 已同步用户目录: $localDll" -ForegroundColor Green
    $deployedCount++
}

if ($deployedCount -eq 0) {
    Write-Host '[警告] 未检测到已安装的 RustDesk 目录，请确认已安装 RustDesk。' -ForegroundColor Yellow
}

# 3. On first deploy, seed default privacy_bg.ini & wallpaper only if user hasn't configured one yet
if (-not $Rollback) {
    $existingBg = @('privacy_bg.png','privacy_bg.jpg','privacy_bg.jpeg','privacy_bg.bmp','privacy_bg.webp') |
        ForEach-Object { Join-Path $ConfigDir $_ } |
        Where-Object { Test-Path $_ } |
        Select-Object -First 1

    if (-not $existingBg) {
        $defaultBg = @(
            (Join-Path $ScriptDir 'default_privacy_bg.png'),
            (Join-Path (Split-Path -Parent $ScriptDir) 'assets\default_privacy_bg.png'),
            (Join-Path $ScriptDir 'default_privacy_bg.jpg'),
            (Join-Path (Split-Path -Parent $ScriptDir) 'assets\default_privacy_bg.jpg')
        ) | Where-Object { Test-Path $_ } | Select-Object -First 1
        if ($defaultBg) {
            $ext = [System.IO.Path]::GetExtension($defaultBg)
            $dstBg = Join-Path $ConfigDir "privacy_bg$ext"
            Copy-Item -Force $defaultBg $dstBg
            Write-Host "[初始化] 已释放默认 2K 黑屏背景: $dstBg" -ForegroundColor Cyan
        }
    }

    $targetIni = Join-Path $ConfigDir 'privacy_bg.ini'
    if (-not (Test-Path $targetIni)) {
        $defaultIni = @(
            (Join-Path $ScriptDir 'privacy_bg.ini'),
            (Join-Path (Split-Path -Parent $ScriptDir) 'assets\privacy_bg.ini.example')
        ) | Where-Object { Test-Path $_ } | Select-Object -First 1
        if ($defaultIni) {
            Copy-Item -Force $defaultIni $targetIni
            Write-Host "[初始化] 已生成配置文件: $targetIni" -ForegroundColor Cyan
        }
    }
}

Write-Host ''
Write-Host "SHA256: $srcHash" -ForegroundColor DarkGray
if (-not $Rollback) {
    Write-Host ''
    Write-Host '以后只需把自己的图片命名为 privacy_bg.png / .jpg / .bmp 放到以下目录即可自动生效（无需重启服务）：' -ForegroundColor Cyan
    Write-Host "  $ConfigDir" -ForegroundColor White
    Write-Host '配置文件（可配置缩放模式、hide_cursor / mute_host_audio / lock_mute 开关）：' -ForegroundColor Cyan
    Write-Host "  $ConfigDir\privacy_bg.ini" -ForegroundColor White
}
if (-not $NoPause) {
    Write-Host ''
    Pause
}