<#
  nux v1.0 - One-shot Windows Developer Setup
  Installs every tool needed to build the nux DAW (C++17 + JUCE 8) and work with GitHub.

  Run in PowerShell:
      Set-ExecutionPolicy -Scope Process Bypass
      .\scripts\setup-windows.ps1
      .\scripts\setup-windows.ps1 -PreFetchJuce
#>
param(
    [switch]$PreFetchJuce
)

$ErrorActionPreference = "Stop"

function Install-IfMissing($id, $label, $extraArgs = @()) {
    Write-Host "==> $label" -ForegroundColor Cyan
    $installed = winget list --id $id -e 2>$null | Select-String $id
    if ($installed) {
        Write-Host "    already installed" -ForegroundColor DarkGray
        return
    }
    winget install --id $id -e --accept-source-agreements --accept-package-agreements @extraArgs
}

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    throw "winget was not found. Install 'App Installer' from the Microsoft Store and run this script again."
}

# 1. Source control + GitHub CLI
Install-IfMissing "Git.Git"    "Git"
Install-IfMissing "GitHub.cli" "GitHub CLI (gh)"

# 2. C++17 & CMake build chain
Install-IfMissing "Kitware.CMake"     "CMake"
Install-IfMissing "Ninja-build.Ninja" "Ninja (fast parallel build backend)"
Install-IfMissing "Microsoft.VisualStudio.2022.BuildTools" "Visual Studio 2022 Build Tools (MSVC C++ + Windows 11 SDK)" @(
    "--override",
    "--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.Windows11SDK.22621 --includeRecommended"
)

# 3. Code editor
Install-IfMissing "Microsoft.VisualStudioCode" "Visual Studio Code"

# Refresh PATH in current session so tools work immediately
$machinePath = [System.Environment]::GetEnvironmentVariable("Path", "Machine")
$userPath    = [System.Environment]::GetEnvironmentVariable("Path", "User")
$env:Path    = "$machinePath;$userPath"

if ($PreFetchJuce) {
    $root = Split-Path -Parent $PSScriptRoot
    $juceCache = Join-Path $root "_deps_cache\JUCE"
    if (-not (Test-Path $juceCache)) {
        Write-Host "==> Pre-fetching JUCE 8.0.6 into $juceCache" -ForegroundColor Cyan
        git clone --depth 1 --branch 8.0.6 https://github.com/juce-framework/JUCE.git $juceCache
    }
}

Write-Host ""
Write-Host "Setup complete!" -ForegroundColor Green
Write-Host "Next steps:" -ForegroundColor Yellow
Write-Host "  1. gh auth login                        # Sign in to GitHub"
Write-Host "  2. .\scripts\build-windows.ps1 -Test    # Build nux.exe & run the 17-point self-test"
Write-Host "  3. .\scripts\build-windows.ps1 -Run     # Launch nux Studio DAW"
