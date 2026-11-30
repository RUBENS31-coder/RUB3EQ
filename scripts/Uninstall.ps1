$ErrorActionPreference = 'Stop'
if (Get-Process -Name FL64,FL -ErrorAction SilentlyContinue) { throw 'Close FL Studio before uninstalling RUB3EQ.' }
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $arguments = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"'
    $process = Start-Process powershell.exe -ArgumentList $arguments -Verb RunAs -PassThru -Wait
    exit $process.ExitCode
}
$destination = Join-Path $env:CommonProgramFiles 'VST3/RUB3EQ.vst3'
if (Test-Path $destination) { Remove-Item $destination -Recurse -Force }
Write-Host 'RUB3EQ removed. Saved projects and presets were preserved.'
