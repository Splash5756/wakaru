<#
.SYNOPSIS
    Builds Wakaru for Windows (x64) using vcpkg + Qt 6 + Ninja and packages a portable folder.
.EXAMPLE
    $env:VCPKG_ROOT = "C:\vcpkg"
    $env:Qt6_DIR = "C:\Qt\6.8.0\msvc2022_64\lib\cmake\Qt6"
    .\scripts\build_windows.ps1
#>
$ErrorActionPreference = "Stop"

if (-not $env:VCPKG_ROOT) {
    throw "Please set VCPKG_ROOT (e.g. C:\vcpkg) before running build_windows.ps1."
}

$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot "build-windows"
$DistDir  = Join-Path $RepoRoot "dist\wakaru-windows-x64"

Write-Host "==> Configuring Wakaru (Windows x64 Release)..." -ForegroundColor Cyan
cmake --preset windows-release -S $RepoRoot

Write-Host "==> Building Wakaru..." -ForegroundColor Cyan
cmake --build --preset windows-release

Write-Host "==> Running Catch2 test suite..." -ForegroundColor Cyan
ctest --preset windows-release

Write-Host "==> Packaging portable Windows distribution..." -ForegroundColor Cyan
if (Test-Path $DistDir) { Remove-Item -Recurse -Force $DistDir }
New-Item -ItemType Directory -Path $DistDir | Out-Null

$ExePath = Join-Path $BuildDir "desktop\wakaru.exe"
Copy-Item $ExePath $DistDir

$WinDeployQt = Get-Command windeployqt -ErrorAction SilentlyContinue
if ($WinDeployQt) {
    & $WinDeployQt.Source --qmldir (Join-Path $RepoRoot "desktop\qml") --release (Join-Path $DistDir "wakaru.exe")
} else {
    Write-Warning "windeployqt not found on PATH; copy Qt6 DLLs manually or add Qt\bin to PATH."
}

$ZipPath = Join-Path $RepoRoot "dist\wakaru-windows-x64.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path "$DistDir\*" -DestinationPath $ZipPath
Write-Host "==> Done! Portable package created at: $ZipPath" -ForegroundColor Green
