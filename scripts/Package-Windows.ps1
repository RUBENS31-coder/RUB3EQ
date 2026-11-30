param([string]$BuildDirectory = 'build')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bundle = Get-ChildItem (Join-Path $root "$BuildDirectory/VST3/Release") -Directory -Filter RUB3EQ.vst3 | Select-Object -First 1
if (!$bundle) { throw 'Compiled RUB3EQ.vst3 bundle not found' }
$stage = Join-Path $root 'dist/RUB3EQ-Windows-x64'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item $stage -ItemType Directory -Force | Out-Null
Copy-Item $bundle.FullName $stage -Recurse
Copy-Item "$root/scripts/Install.ps1", "$root/scripts/Install.cmd", "$root/scripts/Uninstall.ps1" $stage
Copy-Item "$root/README.md", "$root/LICENSE", "$root/THIRD_PARTY_NOTICES.md" $stage
New-Item "$stage/docs" -ItemType Directory -Force | Out-Null
Copy-Item "$root/docs/Manual-es.md", "$root/docs/FEATURES.md", "$root/docs/TESTING.md", "$root/docs/DSP.md" "$stage/docs"
$preview = Join-Path $root "$BuildDirectory/editor-preview.bmp"
if (Test-Path $preview) {
    Add-Type -AssemblyName System.Drawing
    $image = [System.Drawing.Image]::FromFile($preview)
    try { $image.Save((Join-Path $stage 'RUB3EQ-preview.png'), [System.Drawing.Imaging.ImageFormat]::Png) }
    finally { $image.Dispose() }
}
$sums = Get-ChildItem "$stage/RUB3EQ.vst3" -File -Recurse | ForEach-Object {
    $hash = (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $relative = $_.FullName.Substring($stage.Length + 1).Replace('\','/')
    "$hash  $relative"
}
$sums | Set-Content "$stage/SHA256SUMS.txt" -Encoding ascii
$zip = Join-Path $root 'dist/RUB3EQ-Windows-x64.zip'
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$stage/*" -DestinationPath $zip -CompressionLevel Optimal
Write-Host "Created $zip"
Get-FileHash $zip -Algorithm SHA256
