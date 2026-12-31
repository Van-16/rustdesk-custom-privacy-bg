param(
    [switch]$Rollback,
    [switch]$Uninstall,
    [switch]$PurgeConfig,
    [switch]$ForceRollback,
    [switch]$EmergencyRestore,
    [switch]$NoPause,
    [string]$UserAppData,
    [string]$UserLocalAppData
)

$ErrorActionPreference = 'Stop'
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

if ($PurgeConfig -and -not $Uninstall) {
    $Uninstall = $true
}

function Assert-ValidUserDir {
    param(
        [string]$PathValue,
        [string]$ParamName
    )
    if ([string]::IsNullOrWhiteSpace($PathValue)) {
        throw "参数 $ParamName 不能为空。"
    }
    if (-not [System.IO.Path]::IsPathRooted($PathValue)) {
        throw "参数 $ParamName 必须是绝对路径: $PathValue"
    }
    if (-not (Test-Path -LiteralPath $PathValue -PathType Container)) {
        throw "参数 $ParamName 指向的目录不存在: $PathValue"
    }
    $resolved = (Resolve-Path -LiteralPath $PathValue).ProviderPath.TrimEnd('\')
    if ($resolved.Length -le 3) {
        throw "拒绝使用盘符根目录作为 $ParamName : $resolved"
    }
    return $resolved
}

function Test-OfficialRustDeskSignature {
    param([string]$FilePath)
    if (-not (Test-Path -LiteralPath $FilePath -PathType Leaf)) { return $false }
    $sig = Get-AuthenticodeSignature -LiteralPath $FilePath
    if ($sig.Status -ne 'Valid') { return $false }
    $subj = if ($sig.SignerCertificate) { $sig.SignerCertificate.Subject } else { '' }
    return ($subj -match 'O=Purslane|CN=RustDesk')
}

# Preserve and validate the invoking standard user's AppData/LocalAppData across cross-account UAC elevation
$EffectiveAppData = if ($UserAppData) {
    Assert-ValidUserDir -PathValue $UserAppData -ParamName '-UserAppData'
} else {
    $env:APPDATA.TrimEnd('\')
}
$EffectiveLocalAppData = if ($UserLocalAppData) {
    Assert-ValidUserDir -PathValue $UserLocalAppData -ParamName '-UserLocalAppData'
} else {
    $env:LOCALAPPDATA.TrimEnd('\')
}

$ConfigDir = Join-Path $EffectiveAppData 'RustDesk\config'
$StoreDir = Join-Path $EffectiveAppData 'RustDesk\custom_privacy'
$StoredCustomDll = Join-Path $StoreDir 'WindowInjection.custom.dll'
$OfficialBak = Join-Path $StoreDir 'WindowInjection.official.bak.dll'
$LocalOfficialBak = Join-Path $StoreDir 'WindowInjection.local.official.bak.dll'
$LocalAppDataDir = Join-Path $EffectiveLocalAppData 'rustdesk'
$GuardIniPath = Join-Path $EffectiveLocalAppData 'Temp\rustdesk_privacy_guard.ini'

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

function Invoke-WatchdogEmergencyRestore {
    param([string]$DllPath)
    if (-not $DllPath -or -not (Test-Path $DllPath)) { return $false }
    $rundll = Join-Path $env:SystemRoot 'System32\rundll32.exe'
    $p = Start-Process -FilePath $rundll -ArgumentList "`"$DllPath`",PrivacyWatchdog 0" -PassThru -Wait
    return ($p.ExitCode -eq 0)
}

function Stop-PrivacyBrokerAndWaitWatchdog {
    $brokers = Get-Process -Name 'RuntimeBroker_rustdesk' -ErrorAction SilentlyContinue
    if ($brokers) {
        Write-Host '检测到正在运行的 RuntimeBroker_rustdesk.exe，正在结束以解除文件占用...' -ForegroundColor Yellow
        $brokers | Stop-Process -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 400
    }
    for ($i = 0; $i -lt 15; $i++) {
        $wd = Get-CimInstance Win32_Process -Filter "Name='rundll32.exe'" -ErrorAction SilentlyContinue |
            Where-Object { $_.CommandLine -like '*PrivacyWatchdog*' }
        if (-not $wd) { break }
        Start-Sleep -Milliseconds 200
    }
}

function Restore-DllSafely {
    param(
        [string]$TargetPath,
        [string]$PrimaryBackup,
        [string]$FallbackBackup,
        [string]$CustomHash,
        [switch]$Force
    )
    if (-not (Test-Path -LiteralPath $TargetPath)) {
        Write-Host "[跳过] 目标文件不存在: $TargetPath" -ForegroundColor DarkGray
        return 'skipped_missing'
    }

    $curHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $TargetPath).Hash
    $sig = Get-AuthenticodeSignature -LiteralPath $TargetPath

    # Positive-match anti-downgrade check: only restore when target has no valid official
    # signature AND its SHA-256 matches our deployed custom DLL baseline (unless -ForceRollback).
    if (-not $Force) {
        if ($sig.Status -eq 'Valid') {
            Write-Host "[跳过] $TargetPath 已是有效签名的官方正版 DLL（可能已随 RustDesk 更新），不做覆盖以防降级。" -ForegroundColor Yellow
            return 'skipped_official'
        }
        if (-not $CustomHash) {
            Write-Host "[跳过] 未找到定制版基准文件（WindowInjection.custom.dll），无法确认 $TargetPath 来源，不做覆盖（如需强制还原请追加 -ForceRollback 或覆盖安装官方 RustDesk）。" -ForegroundColor Yellow
            return 'skipped_nobase'
        }
        if ($curHash -ne $CustomHash) {
            Write-Host "[跳过] $TargetPath 哈希与已部署的定制版不一致，不做覆盖（如需强制还原请追加 -ForceRollback）。" -ForegroundColor Yellow
            return 'skipped_mismatch'
        }
    }

    $bak = $null
    if ($PrimaryBackup -and (Test-Path -LiteralPath $PrimaryBackup)) {
        $bak = $PrimaryBackup
    } elseif ($FallbackBackup -and (Test-Path -LiteralPath $FallbackBackup)) {
        $bak = $FallbackBackup
    }
    if (-not $bak) {
        Write-Host "[跳过] 未找到对应的官方原版备份，保持原样: $TargetPath" -ForegroundColor Yellow
        return 'skipped_nobak'
    }

    $bakHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $bak).Hash
    Copy-Item -Force -LiteralPath $bak -Destination $TargetPath
    $dstHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $TargetPath).Hash
    if ($dstHash -ne $bakHash) {
        throw "哈希校验失败: $TargetPath"
    }
    Write-Host "[已还原] $TargetPath" -ForegroundColor Green
    return 'restored'
}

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
    $ok = Invoke-WatchdogEmergencyRestore -DllPath $wdDll
    Write-Host "[完成] 已执行恢复指令 (Success=$ok)。" -ForegroundColor Green
    if (-not $NoPause) {
        Write-Host ''
        Pause
    }
    exit $(if ($ok) { 0 } else { 1 })
}

# Check Administrator privileges; self-elevate via UAC if needed (forwarding original user's AppData paths)
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argList = @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"",
        '-UserAppData', "`"$EffectiveAppData`"",
        '-UserLocalAppData', "`"$EffectiveLocalAppData`""
    )
    if ($Rollback) { $argList += '-Rollback' }
    if ($Uninstall) { $argList += '-Uninstall' }
    if ($PurgeConfig) { $argList += '-PurgeConfig' }
    if ($ForceRollback) { $argList += '-ForceRollback' }
    if ($NoPause) { $argList += '-NoPause' }
    $proc = Start-Process -FilePath 'powershell.exe' -ArgumentList $argList -Verb RunAs -PassThru -Wait
    exit $proc.ExitCode
}

# =====================================================================
# Mode A: Complete Uninstall (-Uninstall [-PurgeConfig]) — idempotent
# =====================================================================
if ($Uninstall) {
    $ActionName = if ($PurgeConfig) {
        '彻底卸载定制隐私模式并清理配置 (-Uninstall -PurgeConfig)'
    } else {
        '卸载定制隐私模式并清理备份残留 (-Uninstall)'
    }
    Write-Host "=== $ActionName ===" -ForegroundColor Cyan

    Stop-PrivacyBrokerAndWaitWatchdog

    # If a stale guard state file remains, restore cursor/audio before deleting DLLs
    if (Test-Path $GuardIniPath) {
        $wdDll = @($StoredCustomDll, $CustomDll) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
        if ($wdDll) {
            [void](Invoke-WatchdogEmergencyRestore -DllPath $wdDll)
        }
    }

    $customHash = if (Test-Path $StoredCustomDll) {
        (Get-FileHash -Algorithm SHA256 $StoredCustomDll).Hash
    } else {
        $null
    }

    if ($InstallDir -and (Test-Path $InstallDir)) {
        [void](Restore-DllSafely -TargetPath (Join-Path $InstallDir 'WindowInjection.dll') `
            -PrimaryBackup $OfficialBak -FallbackBackup $null -CustomHash $customHash -Force:$ForceRollback)
    } else {
        Write-Host '[跳过] 未检测到 RustDesk 服务安装目录（可能已卸载 RustDesk）。' -ForegroundColor DarkGray
    }

    if (Test-Path $LocalAppDataDir) {
        [void](Restore-DllSafely -TargetPath (Join-Path $LocalAppDataDir 'WindowInjection.dll') `
            -PrimaryBackup $LocalOfficialBak -FallbackBackup $OfficialBak -CustomHash $customHash -Force:$ForceRollback)
    } else {
        Write-Host "[跳过] 未检测到目录: $LocalAppDataDir" -ForegroundColor DarkGray
    }

    if (Test-Path $StoreDir) {
        Remove-Item -Recurse -Force $StoreDir
        Write-Host "[已删除] 备份与缓存目录: $StoreDir" -ForegroundColor Green
    } else {
        Write-Host "[跳过] 备份目录不存在: $StoreDir" -ForegroundColor DarkGray
    }

    if (Test-Path $GuardIniPath) {
        Remove-Item -Force $GuardIniPath -ErrorAction SilentlyContinue
        Write-Host "[已删除] 看门狗状态文件: $GuardIniPath" -ForegroundColor Green
    }

    if ($PurgeConfig) {
        $ownedFiles = @(
            'privacy_bg.png', 'privacy_bg.jpg', 'privacy_bg.jpeg',
            'privacy_bg.bmp', 'privacy_bg.webp', 'privacy_bg.ini'
        )
        $removedAny = $false
        if (Test-Path $ConfigDir) {
            foreach ($name in $ownedFiles) {
                $p = Join-Path $ConfigDir $name
                if (Test-Path $p) {
                    Remove-Item -Force $p
                    Write-Host "[已删除] 配置文件/壁纸: $p" -ForegroundColor Green
                    $removedAny = $true
                }
            }
            $remaining = @(Get-ChildItem -Force $ConfigDir -ErrorAction SilentlyContinue)
            if ($remaining.Count -eq 0) {
                Remove-Item -Force $ConfigDir -ErrorAction SilentlyContinue
                Write-Host "[已删除] 空配置目录: $ConfigDir" -ForegroundColor Green
            }
        }
        if (-not $removedAny) {
            Write-Host "[跳过] 未发现需要清理的 privacy_bg.* / privacy_bg.ini 文件。" -ForegroundColor DarkGray
        }
    } else {
        Write-Host "[已保留] 用户壁纸与配置目录: $ConfigDir（如需一并清理请使用 -Uninstall -PurgeConfig）" -ForegroundColor Cyan
    }

    Write-Host ''
    Write-Host '卸载清理完成。' -ForegroundColor Green
    if (-not $NoPause) {
        Write-Host ''
        Pause
    }
    exit 0
}

# =====================================================================
# Mode B: Rollback to Official DLL (-Rollback, preserves config/backups)
# =====================================================================
if ($Rollback) {
    Write-Host '=== 还原 RustDesk 官方原版 WindowInjection.dll ===' -ForegroundColor Cyan
    if (-not (Test-Path $OfficialBak) -and -not (Test-Path $LocalOfficialBak)) {
        Write-Host "[错误] 未找到官方原版备份: $OfficialBak" -ForegroundColor Red
        if (-not $NoPause) { Pause }
        exit 1
    }

    Stop-PrivacyBrokerAndWaitWatchdog

    $customHash = if (Test-Path $StoredCustomDll) {
        (Get-FileHash -Algorithm SHA256 $StoredCustomDll).Hash
    } else {
        $null
    }

    if ($InstallDir -and (Test-Path $InstallDir)) {
        [void](Restore-DllSafely -TargetPath (Join-Path $InstallDir 'WindowInjection.dll') `
            -PrimaryBackup $OfficialBak -FallbackBackup $null -CustomHash $customHash -Force:$ForceRollback)
    }
    if (Test-Path $LocalAppDataDir) {
        [void](Restore-DllSafely -TargetPath (Join-Path $LocalAppDataDir 'WindowInjection.dll') `
            -PrimaryBackup $LocalOfficialBak -FallbackBackup $OfficialBak -CustomHash $customHash -Force:$ForceRollback)
    }

    Write-Host ''
    Write-Host "提示：已保留自定义壁纸/配置（$ConfigDir）与备份目录（$StoreDir）。" -ForegroundColor Cyan
    Write-Host '如需彻底清除所有残留文件，请运行: Deploy-PrivacyDLL.ps1 -Uninstall（可选加 -PurgeConfig）。' -ForegroundColor Gray
    if (-not $NoPause) {
        Write-Host ''
        Pause
    }
    exit 0
}

# =====================================================================
# Mode C: Deploy Custom WindowInjection.dll (default)
# =====================================================================
New-Item -ItemType Directory -Force -Path $ConfigDir, $StoreDir | Out-Null

Write-Host '=== 部署自定义 RustDesk 隐私模式 WindowInjection.dll ===' -ForegroundColor Cyan
if (-not $CustomDll -or -not (Test-Path $CustomDll)) {
    Write-Host '[错误] 未找到目标 DLL 文件！' -ForegroundColor Red
    Write-Host '请确保 WindowInjection.dll 与本脚本位于同一目录（或从 Releases 下载完整压缩包）。' -ForegroundColor Yellow
    if (-not $NoPause) { Pause }
    exit 1
}

# Keep a persistent copy of the custom DLL in %APPDATA%\RustDesk\custom_privacy
if ($CustomDll -ne $StoredCustomDll) {
    Copy-Item -Force $CustomDll $StoredCustomDll
}

Stop-PrivacyBrokerAndWaitWatchdog

$srcHash = (Get-FileHash -Algorithm SHA256 $CustomDll).Hash
$deployedCount = 0

# 1. Deploy to installed RustDesk directory (active Windows Service path)
if ($InstallDir -and (Test-Path $InstallDir)) {
    $targetDll = Join-Path $InstallDir 'WindowInjection.dll'
    if (Test-Path $targetDll) {
        $curHash = (Get-FileHash -Algorithm SHA256 $targetDll).Hash
        if ($curHash -ne $srcHash) {
            if ((Test-OfficialRustDeskSignature $targetDll) -or -not (Test-Path $OfficialBak)) {
                Copy-Item -Force $targetDll $OfficialBak
                Write-Host "已备份服务目录官方原版 DLL: $OfficialBak" -ForegroundColor DarkGray
            }
        }
    }
    Copy-Item -Force $CustomDll $targetDll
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
    if (Test-Path $localDll) {
        $curLocalHash = (Get-FileHash -Algorithm SHA256 $localDll).Hash
        if ($curLocalHash -ne $srcHash) {
            if ((Test-OfficialRustDeskSignature $localDll) -or -not (Test-Path $LocalOfficialBak)) {
                Copy-Item -Force $localDll $LocalOfficialBak
                Write-Host "已备份用户目录官方原版 DLL: $LocalOfficialBak" -ForegroundColor DarkGray
            }
        }
    }
    Copy-Item -Force $CustomDll $localDll
    Write-Host "[成功] 已同步用户目录: $localDll" -ForegroundColor Green
    $deployedCount++
}

if ($deployedCount -eq 0) {
    Write-Host '[警告] 未检测到已安装的 RustDesk 目录，请确认已安装 RustDesk。' -ForegroundColor Yellow
}

# 3. On first deploy, seed default privacy_bg.ini & wallpaper only if user hasn't configured one yet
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

Write-Host ''
Write-Host "SHA256: $srcHash" -ForegroundColor DarkGray
Write-Host ''
Write-Host '以后只需把自己的图片命名为 privacy_bg.png / .jpg / .bmp 放到以下目录即可在下次开启隐私模式时自动生效（无需重启服务）：' -ForegroundColor Cyan
Write-Host "  $ConfigDir" -ForegroundColor White
Write-Host '配置文件（可配置缩放模式、hide_cursor / mute_host_audio / lock_mute 开关）：' -ForegroundColor Cyan
Write-Host "  $ConfigDir\privacy_bg.ini" -ForegroundColor White
if (-not $NoPause) {
    Write-Host ''
    Pause
}