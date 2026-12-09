#Requires -RunAsAdministrator
# Removes touchUnlock: credential provider, service, firewall rule, stored key/password.
$ErrorActionPreference = 'Stop'

$Clsid       = '{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}'
$ServiceName = 'TouchUnlock'
$InstallDir  = Join-Path $env:ProgramFiles 'touchUnlock'
$Exe         = Join-Path $InstallDir 'TouchUnlockService.exe'

# Provider first, so LogonUI stops loading the DLL even if later steps fail.
$cpKey = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\$Clsid"
if (Test-Path $cpKey) { Remove-Item $cpKey -Recurse }
$clsidKey = "Registry::HKEY_CLASSES_ROOT\CLSID\$Clsid"
if (Test-Path $clsidKey) { Remove-Item $clsidKey -Recurse }

if (Get-Service -Name $ServiceName -ErrorAction SilentlyContinue) {
    Stop-Service -Name $ServiceName -ErrorAction SilentlyContinue
    sc.exe delete $ServiceName | Out-Null
}
if (Test-Path $Exe) { & $Exe clear }

Get-NetFirewallRule -DisplayName 'touchUnlock*' -ErrorAction SilentlyContinue | Remove-NetFirewallRule
if (Test-Path $InstallDir) { Remove-Item $InstallDir -Recurse -Force }
Write-Host 'uninstalled.'
