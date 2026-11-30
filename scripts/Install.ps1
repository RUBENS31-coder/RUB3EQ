# Copies only this plugin to the standard system VST3 directory. Run after extracting the entire ZIP.
$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'RUB3EQ.vst3'
if (!(Test-Path "$source/Contents/x86_64-win/RUB3EQ.vst3")) { throw 'Extract the complete Windows ZIP before installing.' }
if (Get-Process -Name FL64,FL -ErrorAction SilentlyContinue) { throw 'Close FL Studio before installing RUB3EQ.' }
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $arguments = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"'
    $process = Start-Process powershell.exe -ArgumentList $arguments -Verb RunAs -PassThru -Wait
    exit $process.ExitCode
}
$destination = Join-Path $env:CommonProgramFiles 'VST3/RUB3EQ.vst3'
New-Item (Split-Path $destination -Parent) -ItemType Directory -Force | Out-Null
if (Test-Path $destination) { Remove-Item $destination -Recurse -Force }
Copy-Item $source $destination -Recurse -Force
Write-Host "RUB3EQ installed in $destination"
Write-Host 'Open FL Studio: Options > Manage plugins > Verify plugins > Find installed plugins.'
