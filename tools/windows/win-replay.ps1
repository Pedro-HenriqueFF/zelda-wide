# Replays every input movie (*.zwm, recorded with `zelda_wide.exe --record movie.zwm zelda.nes`) of a folder without a window and compares
# the game and picture hashes with the baseline next to it (<movie>.hashes). Run it before and after a change: "identical" means nothing the
# movie reaches has changed; "DIFFERENT" names the first frame, and `zelda-wide-replay --dump A-B DIR` writes the pictures to look at.
#   powershell -ExecutionPolicy Bypass -File tools\windows\win-replay.ps1 -Rom C:\path\zelda.nes [-Dir movies] [-Rebase]
# -Rebase writes the baselines again (after a change you wanted); a movie without a baseline gets one. The ROM and your save are never changed.
param([Parameter(Mandatory = $true)][string]$Rom, [string]$Dir = "movies", [switch]$Rebase, [string]$Config = "Release")
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = $null
foreach ($p in @("build\$Config\zelda-wide-replay.exe", "build\zelda-wide-replay.exe", "build\bin\$Config\zelda-wide-replay.exe")) {
    $full = Join-Path $root $p
    if (Test-Path $full) { $exe = $full; break }
}
if (-not $exe) { throw "zelda-wide-replay.exe not found under build\ - build first with tools\windows\win-build.ps1" }
if (-not (Test-Path $Rom)) { throw "ROM not found: $Rom" }
$movies = @(Get-ChildItem -Path $Dir -Filter *.zwm -ErrorAction SilentlyContinue)
if ($movies.Count -eq 0) { throw "no *.zwm movies in $Dir (record one with: zelda_wide.exe --record $Dir\name.zwm $Rom)" }
$bad = 0
foreach ($m in $movies) {
    $base = [System.IO.Path]::ChangeExtension($m.FullName, ".hashes")
    if ($Rebase -or -not (Test-Path $base)) { $out = & $exe --out $base $Rom $m.FullName 2>&1; $label = "baseline written" }
    else { $out = & $exe --compare $base $Rom $m.FullName 2>&1; $label = "" }
    $code = $LASTEXITCODE
    $last = ($out | Select-Object -Last 3) -join " | "
    if ($code -eq 0) { Write-Host ("ok        {0} {1}" -f $m.Name, $label) }
    else { Write-Host ("FAILED    {0}: {1}" -f $m.Name, $last); $bad++ }
}
Write-Host ("{0} movies, {1} differ" -f $movies.Count, $bad)
if ($bad -gt 0) { exit 1 }
