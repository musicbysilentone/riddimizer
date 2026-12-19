# One-step RIDDIMIZER installer for Windows (run PowerShell as Administrator).
# Downloads the newest successful build from GitHub Actions and installs the VST3.
#
#   irm https://raw.githubusercontent.com/musicbysilentone/riddimizer/main/install.ps1 | iex
$ErrorActionPreference = "Stop"
$repo = "musicbysilentone/riddimizer"

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    Write-Host "==> Installing GitHub CLI (gh)..." -ForegroundColor Green
    winget install --id GitHub.cli -e --accept-source-agreements --accept-package-agreements
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" + [Environment]::GetEnvironmentVariable("Path", "User")
}
gh auth status 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Host "==> Log in to GitHub (one time only)..." -ForegroundColor Green
    gh auth login --hostname github.com --git-protocol https --web
}

Write-Host "==> Finding the newest RIDDIMIZER build..." -ForegroundColor Green
$runId = gh run list -R $repo --workflow Build --branch main --status success --limit 1 --json databaseId --jq '.[0].databaseId'
if (-not $runId) { throw "No successful build found." }

$tmp = Join-Path $env:TEMP ("riddimizer-" + [guid]::NewGuid())
gh run download $runId -R $repo -n RIDDIMIZER-Windows -D $tmp
$setup = Get-ChildItem $tmp -Filter "RIDDIMIZER-*-Windows-Setup.exe" -Recurse | Select-Object -First 1
if (-not $setup) { throw "Installer not found in the build." }

Write-Host "==> Installing $($setup.Name)..." -ForegroundColor Green
Start-Process -FilePath $setup.FullName -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES" -Verb RunAs -Wait
Remove-Item $tmp -Recurse -Force
Write-Host "==> Done. RIDDIMIZER.vst3 is in C:\Program Files\Common Files\VST3 - rescan plugins in your DAW." -ForegroundColor Green
