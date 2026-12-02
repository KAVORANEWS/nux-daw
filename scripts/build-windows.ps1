<#
  Configure + build nux in Release mode and (optionally) launch it.
      .\scripts\build-windows.ps1            # build
      .\scripts\build-windows.ps1 -Run       # build and start nux
      .\scripts\build-windows.ps1 -Clean     # wipe the build folder first
      .\scripts\build-windows.ps1 -JuceDir C:\dev\JUCE   # use a local JUCE checkout
#>
param(
    [switch]$Run,
    [switch]$Clean,
    [string]$JuceDir = "",
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if ($Clean -and (Test-Path build)) { Remove-Item -Recurse -Force build }

$cmakeArgs = @("-B", "build", "-S", ".", "-G", "Visual Studio 17 2022", "-A", "x64")
if ($JuceDir -ne "") { $cmakeArgs += "-DNUX_JUCE_DIR=$JuceDir" }

cmake @cmakeArgs
cmake --build build --config $Config --parallel

$exe = Join-Path $root "build\nux_artefacts\$Config\nux.exe"
if (Test-Path $exe) {
    Write-Host "`nBuilt: $exe" -ForegroundColor Green
    if ($Run) { Start-Process $exe }
} else {
    throw "Build finished but nux.exe was not found at $exe"
}
