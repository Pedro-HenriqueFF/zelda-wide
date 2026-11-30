# Writes the patch of everything that changed since a tag (or commit) for the periodic code review: upload review.patch to the chat instead of
# the whole history (a zip with .git would also carry every old screenshot).
#   powershell -ExecutionPolicy Bypass -File tools\windows\win-review-patch.ps1 -Since m122 [-Out review.patch]
param([Parameter(Mandatory = $true)][string]$Since, [string]$Out = "review.patch")
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location $root
try {
    git rev-parse --verify --quiet "$Since^{commit}" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "unknown tag or commit: $Since (list them with: git tag, or git log --oneline)" }
    git diff --no-color -M $Since HEAD -- . ':!docs/images' ':!*.png' ':!*.bmp' | Out-File -Encoding utf8 $Out
    $n = (Get-Content $Out | Measure-Object -Line).Lines
    Write-Host "$Out : $n lines ($((git diff --stat -M $Since HEAD -- . ':!docs/images' | Select-Object -Last 1)))"
} finally { Pop-Location }
