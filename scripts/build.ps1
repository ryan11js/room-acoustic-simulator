<#
  Configure + build everything (core, tests, roomcli, plugin, Room Designer).
    scripts\build.ps1                 # Release build
    scripts\build.ps1 -Test           # + run ctest (core tests, plugin smoke test, music demo renders)
    scripts\build.ps1 -Install        # + install the VST3
#>
param(
    [ValidateSet('Release', 'Debug')] [string] $Configuration = 'Release',
    [switch] $Test,
    [switch] $Install
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { $env:Path = "C:\Program Files\CMake\bin;" + $env:Path }

cmake --preset vs2022
if ($LASTEXITCODE -ne 0) { throw "configure failed" }
cmake --build --preset ($Configuration.ToLower()) --parallel
if ($LASTEXITCODE -ne 0) { throw "build failed" }

if ($Test) {
    ctest --preset ($Configuration.ToLower())
    if ($LASTEXITCODE -ne 0) { throw "tests failed" }
}
if ($Install) { & (Join-Path $PSScriptRoot 'install-vst3.ps1') -Configuration $Configuration }
