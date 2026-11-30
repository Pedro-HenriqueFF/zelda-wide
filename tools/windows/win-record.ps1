# Records an input movie: starts the game with --record, in the folder the replay script reads (movies\ by default; it is created).
#   powershell -ExecutionPolicy Bypass -File tools\windows\win-record.ps1 -Rom C:\path\zelda.nes -Name border-walk
# Play, then close the window: movies\border-walk.zwm is written (also every 10 s while you play). See docs\MOVIES.md.
param([Parameter(Mandatory = $true)][string]$Rom, [Parameter(Mandatory = $true)][string]$Name, [string]$Dir = "movies", [string]$Config = "Release")
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = $null
foreach ($p in @("build\$Config\zelda_wide.exe", "build\zelda_wide.exe", "build\bin\$Config\zelda_wide.exe")) {
    $full = Join-Path $root $p
    if (Test-Path $full) { $exe = $full; break }
}
if (-not $exe) { throw "zelda_wide.exe not found under build\ - build first with tools\windows\win-build.ps1" }
if (-not (Test-Path $Rom)) { throw "ROM not found: $Rom" }
New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$out = Join-Path $Dir ($Name + ".zwm")
if (Test-Path $out) { throw "$out exists already: pick another -Name (or delete it)" }
Write-Host "Recording to $out - play, then close the window."
& $exe --record $out $Rom
