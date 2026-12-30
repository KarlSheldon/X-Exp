<#
.SYNOPSIS
    Generates a Visual Studio 2022/2026 .sln solution for AmigaOS68k on Windows 11.
.DESCRIPTION
    Creates build/vs2022-msvc-host/AmigaOS68k.sln for host tools & 68060/FS unit tests,
    and optionally configures Clang/LLD UEFI build or WSL2 full cross-build.
#>
param(
    [string]$Generator = "Visual Studio 17 2022",
    [switch]$WithClangUefi,
    [switch]$BuildNow
)

$ErrorActionPreference = "Stop"
$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$HostBuild = Join-Path $RepoRoot "build\vs2022-msvc-host"

Write-Host "=== AmigaOS68k Visual Studio Solution Generator ===" -ForegroundColor Cyan
Write-Host "Repository: $RepoRoot"

New-Item -ItemType Directory -Force -Path $HostBuild | Out-Null

cmake -S $RepoRoot -B $HostBuild -G $Generator -A x64 `
    -DBUILD_HOST_TESTS=ON -DBUILD_UEFI_TARGET=OFF -DBUILD_M68K_OS=OFF -DBUILD_USB_IMAGE=OFF

$SlnPath = Join-Path $HostBuild "AmigaOS68k.sln"
if (Test-Path $SlnPath) {
    Write-Host "Generated Visual Studio solution: $SlnPath" -ForegroundColor Green
}

if ($WithClangUefi) {
    Write-Host "Configuring Clang/LLD UEFI build preset..." -ForegroundColor Cyan
    cmake --preset vs2022-clang-uefi
}

if ($BuildNow) {
    cmake --build $HostBuild --config Release
    ctest --test-dir $HostBuild -C Release --output-on-failure
}

Write-Host ""
Write-Host "Next steps in Visual Studio 2022/2026 on Windows 11:" -ForegroundColor Yellow
Write-Host "  - Option A (Native .sln): Open $SlnPath"
Write-Host "  - Option B (CMakePresets): File -> Open -> Folder -> $RepoRoot"
Write-Host "    Select preset 'vs2022-clang-uefi' (BOOTX64.EFI + ukernel.elf) or 'vs2022-wsl-full' (Full OS + USB .img)"
