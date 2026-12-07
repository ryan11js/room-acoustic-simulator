<#
  Installs the built Acoustic Space.vst3 bundle into %CommonProgramFiles%\VST3.

  Why this differs from the formantfilter script: that script deleted the old bundle and THEN
  ran robocopy. A non-admin shell is allowed to delete the bundle (you own it) but not to create
  a folder in "C:\Program Files\Common Files\VST3", so the plugin vanished. Here we:
    1. refuse if the installed binary is locked (DAW open),
    2. copy IN PLACE with robocopy /MIR (no delete first),
    3. relaunch elevated only when the target is not writable.
#>
param(
    [ValidateSet('Release', 'Debug')] [string] $Configuration = 'Release',
    [switch] $NoElevate
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root "build\vs2022\plugin\AcousticSpace_artefacts\$Configuration\VST3\Acoustic Space.vst3"
$dstRoot = Join-Path $env:CommonProgramFiles 'VST3'
$dst = Join-Path $dstRoot 'Acoustic Space.vst3'

if (-not (Test-Path $src)) { throw "Plugin not built: $src (run scripts\build.ps1 first)" }

function Test-Writable([string] $dir) {
    try {
        $probe = Join-Path $dir ".acoustics-write-test-$PID"
        New-Item -ItemType File -Path $probe -Force | Out-Null
        Remove-Item $probe -Force
        return $true
    } catch { return $false }
}

$bin = Join-Path $dst 'Contents\x86_64-win\Acoustic Space.vst3'
if (Test-Path $bin) {
    try { $fs = [IO.File]::Open($bin, 'Open', 'ReadWrite', 'None'); $fs.Close() }
    catch { throw "The installed plugin is in use. Close FL Studio / your DAW and run again." }
}

$probeDir = if (Test-Path $dst) { Join-Path $dst 'Contents' } else { $dstRoot }
if (-not (Test-Path $probeDir)) { $probeDir = $dstRoot }
if (-not (Test-Writable $probeDir)) {
    if ($NoElevate) { throw "No write access to $probeDir. Run this from an Administrator PowerShell." }
    Write-Host "Requesting administrator rights to write to $dstRoot ..."
    $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Configuration $Configuration -NoElevate"
    $p = Start-Process powershell.exe -Verb RunAs -ArgumentList $argList -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "Elevated install failed (exit $($p.ExitCode))" }
    Write-Host "Installed: $dst"
    exit 0
}

& robocopy $src $dst /MIR /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy failed with exit code $LASTEXITCODE" }
Write-Host "Installed: $dst"
exit 0
