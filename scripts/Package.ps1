param([string]$BuildDir = 'build', [string]$OutputDir = 'dist')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = (Resolve-Path (Join-Path $root $BuildDir)).Path
$output = Join-Path $root $OutputDir
$bundle = Get-ChildItem $build -Recurse -Directory -Filter RUB3EQ.vst3 |
    Where-Object { Test-Path (Join-Path $_.FullName 'Contents/x86_64-win/RUB3EQ.vst3') } |
    Select-Object -First 1
if (!$bundle) { throw 'No complete Windows x64 RUB3EQ.vst3 bundle was found.' }
New-Item -ItemType Directory -Force $output | Out-Null
$stage = Join-Path $output 'RUB3EQ-Windows-x64'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item $bundle.FullName (Join-Path $stage 'RUB3EQ.vst3') -Recurse
Copy-Item (Join-Path $root 'scripts/Install-RUB3EQ.cmd') $stage
Copy-Item (Join-Path $root 'docs/GUIA-ES.md') $stage
Copy-Item (Join-Path $root 'docs/FEATURES.md') $stage
Copy-Item (Join-Path $root 'LICENSE') $stage
Copy-Item (Join-Path $root 'licenses') $stage -Recurse
$preview = Join-Path $root 'validation/RUB3EQ-interface.png'
if (Test-Path $preview) { Copy-Item $preview $stage }
$binary = Join-Path $stage 'RUB3EQ.vst3/Contents/x86_64-win/RUB3EQ.vst3'
$hash = (Get-FileHash $binary -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  RUB3EQ.vst3/Contents/x86_64-win/RUB3EQ.vst3" |
    Set-Content (Join-Path $stage 'SHA256SUMS.txt') -Encoding utf8
$zip = Join-Path $output 'RUB3EQ-Windows-x64.zip'
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -Force
Write-Host "Packaged: $zip"
