# CC_Mate Release Sync Script
# Copies latest bridge code from dev to release directory
#
# Usage: .\sync.ps1

$ErrorActionPreference = "Stop"

$DevDir = Split-Path -Parent $PSScriptRoot
$ReleaseDir = Join-Path $PSScriptRoot "cc_mate"

Write-Host "=== CC_Mate Release Sync ===" -ForegroundColor Cyan
Write-Host "Dev: $DevDir"
Write-Host "Release: $ReleaseDir"
Write-Host ""

$bridgeFiles = @("hook_handler.py", "setup.py", "requirements.txt")
$destBridge = Join-Path $ReleaseDir "bridge"

foreach ($file in $bridgeFiles) {
    $src = Join-Path $DevDir "bridge\$file"
    $dst = Join-Path $destBridge $file
    if (Test-Path $src) {
        Copy-Item $src $dst -Force
        Write-Host "  [+] $file" -ForegroundColor Green
    } else {
        Write-Host "  [!] $file not found" -ForegroundColor Yellow
    }
}

Write-Host ""
Write-Host "[Done] Release directory updated." -ForegroundColor Cyan
