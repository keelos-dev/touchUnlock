#Requires -RunAsAdministrator
# Installs TouchUnlockService + TouchUnlockCredProv from a build directory.
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\..\build')
)
$ErrorActionPreference = 'Stop'

$Clsid       = '{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}'  # must match windows/credprov/common.h
$ServiceName = 'TouchUnlock'
$Port        = 47823
$InstallDir  = Join-Path $env:ProgramFiles 'touchUnlock'
$Exe         = Join-Path $InstallDir 'TouchUnlockService.exe'
$Dll         = Join-Path $InstallDir 'TouchUnlockCredProv.dll'

foreach ($f in 'TouchUnlockService.exe', 'TouchUnlockCredProv.dll') {
    if (-not (Test-Path (Join-Path $BuildDir $f))) { throw "missing $f in $BuildDir (build first)" }
}

$svc = Get-Service -Name $ServiceName -ErrorAction SilentlyContinue
if ($svc -and $svc.Status -ne 'Stopped') { Stop-Service -Name $ServiceName }

New-Item -ItemType Directory -Force $InstallDir | Out-Null
Copy-Item (Join-Path $BuildDir 'TouchUnlockService.exe') $Exe -Force
Copy-Item (Join-Path $BuildDir 'TouchUnlockCredProv.dll') $Dll -Force

# COM registration + credential provider registration
$clsidKey = "Registry::HKEY_CLASSES_ROOT\CLSID\$Clsid"
New-Item -Path $clsidKey -Force -Value 'TouchUnlockCredProv' | Out-Null
New-Item -Path "$clsidKey\InprocServer32" -Force -Value $Dll | Out-Null
Set-ItemProperty -Path "$clsidKey\InprocServer32" -Name 'ThreadingModel' -Value 'Apartment'
$cpKey = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\$Clsid"
New-Item -Path $cpKey -Force -Value 'TouchUnlockCredProv' | Out-Null

if (-not $svc) {
    New-Service -Name $ServiceName -BinaryPathName "`"$Exe`"" -DisplayName 'touchUnlock' `
        -Description 'Unlock this PC with Touch ID on a paired Mac' -StartupType Automatic | Out-Null
}

if (-not (Get-NetFirewallRule -DisplayName 'touchUnlock' -ErrorAction SilentlyContinue)) {
    New-NetFirewallRule -DisplayName 'touchUnlock' -Direction Inbound -Protocol TCP -LocalPort $Port `
        -RemoteAddress LocalSubnet -Program $Exe -Action Allow | Out-Null
}

# The Mac app finds this PC by a UDP broadcast on the same port.
if (-not (Get-NetFirewallRule -DisplayName 'touchUnlock discovery' -ErrorAction SilentlyContinue)) {
    New-NetFirewallRule -DisplayName 'touchUnlock discovery' -Direction Inbound -Protocol UDP -LocalPort $Port `
        -RemoteAddress LocalSubnet -Program $Exe -Action Allow | Out-Null
}

Start-Service -Name $ServiceName
Write-Host "installed. next:"
Write-Host "  & '$Exe' set-credential <local-user-name>"
Write-Host "  then open touchUnlock on the Mac: it finds this PC, and you accept the pairing here."
