$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$deployScript = Join-Path $repoRoot 'scripts\Deploy-PrivacyDLL.ps1'
if (-not (Test-Path -LiteralPath $deployScript)) {
    throw "Deploy-PrivacyDLL.ps1 not found: $deployScript"
}

# 1. Syntax & AST check
$tokens = $null
$errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($deployScript, [ref]$tokens, [ref]$errors)
if ($errors.Count -gt 0) {
    $errors | ForEach-Object { Write-Error $_.Message }
    exit 1
}
Write-Host 'PASS [AST Syntax]: Deploy-PrivacyDLL.ps1 has 0 syntax errors'

# Load pure helper functions from Deploy-PrivacyDLL.ps1 into this isolated test scope
foreach ($fnName in @('Assert-ValidUserDir', 'Test-OfficialRustDeskSignature', 'Restore-DllSafely')) {
    $fnAst = $ast.FindAll({
        param($n)
        $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $fnName
    }, $true) | Select-Object -First 1
    if (-not $fnAst) { throw "Missing required helper function: $fnName" }
    Invoke-Expression $fnAst.Extent.Text
}

$sandbox = Join-Path ([System.IO.Path]::GetTempPath()) ("rustdesk_deploy_test_" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force -Path $sandbox | Out-Null

try {
    $fakeBak = Join-Path $sandbox 'WindowInjection.official.bak.dll'
    $fakeCustom = Join-Path $sandbox 'WindowInjection.custom.dll'
    [System.IO.File]::WriteAllText($fakeBak, 'OFFICIAL_BACKUP_PAYLOAD')
    [System.IO.File]::WriteAllText($fakeCustom, 'CUSTOM_DEPLOYED_PAYLOAD')
    $customHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $fakeCustom).Hash

    # Branch 1: Unsigned target matching deployed custom DLL hash -> MUST restore
    $tMatch = Join-Path $sandbox 'case1_match.dll'
    Copy-Item -LiteralPath $fakeCustom -Destination $tMatch
    $r1 = Restore-DllSafely -TargetPath $tMatch -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $customHash
    if ($r1 -ne 'restored' -or (Get-Content -Raw -LiteralPath $tMatch) -ne 'OFFICIAL_BACKUP_PAYLOAD') {
        throw "Branch 1 (positive match restore) failed: $r1"
    }
    Write-Host "PASS [Branch 1 - Positive Match Restore]: $r1"

    # Branch 2: Validly signed official DLL -> MUST skip (anti-downgrade)
    $tSigned = Join-Path $sandbox 'case2_signed.dll'
    Copy-Item -LiteralPath (Join-Path $env:SystemRoot 'System32\kernel32.dll') -Destination $tSigned
    $signedHashBefore = (Get-FileHash -Algorithm SHA256 -LiteralPath $tSigned).Hash
    $r2 = Restore-DllSafely -TargetPath $tSigned -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $customHash
    if ($r2 -ne 'skipped_official' -or (Get-FileHash -Algorithm SHA256 -LiteralPath $tSigned).Hash -ne $signedHashBefore) {
        throw "Branch 2 (signed official anti-downgrade) failed: $r2"
    }
    Write-Host "PASS [Branch 2 - Signed Official Anti-Downgrade]: $r2"

    # Branch 3: Missing custom baseline ($CustomHash = $null) -> MUST skip_nobase (fail-safe)
    $tNoBase = Join-Path $sandbox 'case3_nobase.dll'
    [System.IO.File]::WriteAllText($tNoBase, 'UNSIGNED_NIGHTLY_OFFICIAL')
    $r3 = Restore-DllSafely -TargetPath $tNoBase -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $null
    if ($r3 -ne 'skipped_nobase' -or (Get-Content -Raw -LiteralPath $tNoBase) -ne 'UNSIGNED_NIGHTLY_OFFICIAL') {
        throw "Branch 3 (missing baseline fail-safe) failed: $r3"
    }
    Write-Host "PASS [Branch 3 - Missing Baseline Fail-Safe]: $r3"

    # Branch 4: Unsigned target whose hash does NOT match baseline -> MUST skip_mismatch
    $tMismatch = Join-Path $sandbox 'case4_mismatch.dll'
    [System.IO.File]::WriteAllText($tMismatch, 'DIFFERENT_UNSIGNED_DLL')
    $r4 = Restore-DllSafely -TargetPath $tMismatch -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $customHash
    if ($r4 -ne 'skipped_mismatch' -or (Get-Content -Raw -LiteralPath $tMismatch) -ne 'DIFFERENT_UNSIGNED_DLL') {
        throw "Branch 4 (hash mismatch skip) failed: $r4"
    }
    Write-Host "PASS [Branch 4 - Hash Mismatch Protection]: $r4"

    # Branch 5: -Force overrides skipped_nobase and skipped_mismatch
    $r5a = Restore-DllSafely -TargetPath $tNoBase -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $null -Force
    $r5b = Restore-DllSafely -TargetPath $tMismatch -PrimaryBackup $fakeBak -FallbackBackup $null -CustomHash $customHash -Force
    if ($r5a -ne 'restored' -or $r5b -ne 'restored') {
        throw "Branch 5 (ForceRollback override) failed: $r5a / $r5b"
    }
    Write-Host "PASS [Branch 5 - ForceRollback Override]: $r5a / $r5b"

    # Branch 6: Assert-ValidUserDir accepts valid directory and rejects relative, missing, and drive root paths
    $validDir = Assert-ValidUserDir -PathValue ($sandbox + '\') -ParamName '-UserAppData'
    if ($validDir -ne $sandbox.TrimEnd('\')) { throw "Assert-ValidUserDir returned unexpected path: $validDir" }
    foreach ($badPath in @('', 'relative\dir', (Join-Path $sandbox 'does_not_exist'), 'C:\')) {
        $threw = $false
        try {
            [void](Assert-ValidUserDir -PathValue $badPath -ParamName '-UserAppData')
        } catch {
            $threw = $true
        }
        if (-not $threw) { throw "Assert-ValidUserDir failed to reject invalid path: '$badPath'" }
    }
    Write-Host 'PASS [Branch 6 - Cross-Account UAC Path Validation]: valid accepted, invalid rejected'

    # Branch 7: Test-OfficialRustDeskSignature rejects non-RustDesk signed DLL & unsigned DLL
    if (Test-OfficialRustDeskSignature -FilePath $tSigned) {
        throw 'Test-OfficialRustDeskSignature unexpectedly accepted Microsoft kernel32.dll'
    }
    if (Test-OfficialRustDeskSignature -FilePath $fakeCustom) {
        throw 'Test-OfficialRustDeskSignature unexpectedly accepted unsigned custom DLL'
    }
    Write-Host 'PASS [Branch 7 - Official RustDesk Signer Subject Check]: non-RustDesk & unsigned rejected'

    Write-Host 'ALL DEPLOY/ROLLBACK TESTS PASSED!'
} finally {
    if (Test-Path -LiteralPath $sandbox) {
        Remove-Item -Recurse -Force -LiteralPath $sandbox
    }
}