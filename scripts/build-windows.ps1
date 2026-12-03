<#
  Configure, build, verify, package, and launch nux on Windows (MSVC x64).

  Examples:
      .\scripts\build-windows.ps1                  # Configure + build Release nux.exe
      .\scripts\build-windows.ps1 -Run             # Build and launch nux
      .\scripts\build-windows.ps1 -Test            # Build and run 17-point studio self-test
      .\scripts\build-windows.ps1 -Package         # Build and create dist\nux-windows-x64.zip
      .\scripts\build-windows.ps1 -Clean           # Clean build directory first
      .\scripts\build-windows.ps1 -JuceDir C:\JUCE # Reuse an existing JUCE 8.0.6 checkout
      .\scripts\build-windows.ps1 -AsioSdkDir C:\ASIOSDK # Enable native Steinberg ASIO driver support
#>
param(
    [switch]$Run,
    [switch]$Test,
    [switch]$Package,
    [switch]$Clean,
    [string]$JuceDir = "",
    [string]$AsioSdkDir = "",
    [ValidateSet("Release", "Debug", "RelWithDebInfo")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if ($Clean -and (Test-Path build)) {
    Write-Host "Cleaning build directory..." -ForegroundColor Yellow
    Remove-Item -Recurse -Force build
}

# Auto-detect cached JUCE checkout if _deps_cache\JUCE exists
if ($JuceDir -eq "" -and (Test-Path (Join-Path $root "_deps_cache\JUCE\CMakeLists.txt"))) {
    $JuceDir = Join-Path $root "_deps_cache\JUCE"
}

$cmakeArgs = @("-B", "build", "-S", ".", "-A", "x64")
if ($JuceDir -ne "") {
    $cmakeArgs += "-DNUX_JUCE_DIR=$JuceDir"
}
if ($AsioSdkDir -ne "") {
    $cmakeArgs += "-DNUX_ENABLE_ASIO=ON"
    $cmakeArgs += "-DNUX_ASIO_SDK_DIR=$AsioSdkDir"
}

Write-Host "==> Configuring nux ($Config, x64)..." -ForegroundColor Cyan
cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed (exit code $LASTEXITCODE)." }

Write-Host "==> Building nux ($Config)..." -ForegroundColor Cyan
cmake --build build --config $Config --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)." }

$exe = Join-Path $root "build\nux_artefacts\$Config\nux.exe"
if (-not (Test-Path $exe)) {
    throw "Build finished, but nux.exe was not found at $exe"
}
Write-Host "`nBuilt successfully: $exe" -ForegroundColor Green

if ($Test) {
    Write-Host "`n==> Running nux automated self-test suite..." -ForegroundColor Cyan
    $report = Join-Path $root "self-test-report.txt"
    if (Test-Path $report) { Remove-Item -Force $report }
    $proc = Start-Process -FilePath $exe -ArgumentList @("--self-test", "--self-test-report", $report) -Wait -PassThru
    if (Test-Path $report) { Get-Content $report }
    if ($proc.ExitCode -ne 0) {
        throw "Self-test suite failed with exit code $($proc.ExitCode)."
    }
    Write-Host "All self-tests passed!" -ForegroundColor Green
}

if ($Package) {
    $pkgDir = Join-Path $root "dist\nux-windows-x64"
    $zipOut = Join-Path $root "dist\nux-windows-x64.zip"
    New-Item -ItemType Directory -Force $pkgDir | Out-Null
    Copy-Item $exe $pkgDir -Force
    Copy-Item (Join-Path $root "README.md") $pkgDir -Force
    Compress-Archive -Path "$pkgDir\*" -DestinationPath $zipOut -Force
    Write-Host "Packaged portable release: $zipOut" -ForegroundColor Green
}

if ($Run) {
    Write-Host "Launching nux..." -ForegroundColor Cyan
    Start-Process $exe
}
