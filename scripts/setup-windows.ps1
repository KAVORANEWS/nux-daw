<#
  nux - one-shot Windows setup
  Installs every tool needed to build the nux DAW (JUCE + C++) and to work with GitHub.

  Run in PowerShell (as a normal user - winget will ask for admin rights when needed):
      Set-ExecutionPolicy -Scope Process Bypass
      .\scripts\setup-windows.ps1
#>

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

# Source control + GitHub
Install-IfMissing "Git.Git"        "Git"
Install-IfMissing "GitHub.cli"     "GitHub CLI (gh)"

# Build chain
Install-IfMissing "Kitware.CMake"  "CMake"
Install-IfMissing "Ninja-build.Ninja" "Ninja (optional fast builds)"
Install-IfMissing "Microsoft.VisualStudio.2022.BuildTools" "Visual Studio 2022 Build Tools (C++ compiler + Windows SDK)" @(
    "--override",
    "--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.Windows11SDK.22621 --includeRecommended"
)

# Nice to have
Install-IfMissing "Microsoft.VisualStudioCode" "Visual Studio Code"

Write-Host ""
Write-Host "Setup finished. Close and re-open PowerShell so the new PATH entries are picked up, then run:" -ForegroundColor Green
Write-Host "    gh auth login          # sign in to GitHub (browser based)"
Write-Host "    .\scripts\build-windows.ps1"
