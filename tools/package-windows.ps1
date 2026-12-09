# Builds TouchUnlock.exe for publishing: out\touchunlock-<ver>-<commit>-<time>-windows-x64.exe
# (one file: the window, the installer, the service and the credential provider).
#
#   tools\package-windows.ps1
#
# The version is <major.minor>-<commit>-<UTC time>, major.minor taken from the Mac's
# Version.swift so both sides share one number. The updater (windows/app/updater.cpp)
# compares the time part. Commit first: a build of uncommitted changes is marked -dirty
# and tools\publish-windows.ps1 refuses it.
#
# TU_VS: Visual Studio folder with the C++ tools (default: found by vswhere).
$ErrorActionPreference = 'Stop'
$Root = Resolve-Path (Join-Path $PSScriptRoot '..')
Set-Location $Root

$versionFile = 'mac/Sources/TouchUnlockCore/Version.swift'
$match = Select-String -Path $versionFile -Pattern 'static let version = "(\d+\.\d+)-' | Select-Object -First 1
if (-not $match) { throw "no version in $versionFile" }
$ver = $match.Matches[0].Groups[1].Value
$commit = (git rev-parse --short=7 HEAD).Trim()
$dirty = [bool](git status --porcelain)
if ($dirty) { Write-Warning 'uncommitted changes: do not publish this' }
$stamp = [DateTime]::UtcNow.ToString("yyyyMMdd'T'HHmmss'Z'")
$full = "$ver-$commit-$stamp" + $(if ($dirty) { '-dirty' } else { '' })

$vs = $env:TU_VS
if (-not $vs) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -prerelease -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) { throw "no C++ tools in '$vs' (set TU_VS)" }

$build = Join-Path $Root 'out\build-windows'
if (Test-Path $build) { Remove-Item -Recurse -Force $build }
cmd /c "`"$vcvars`" >nul 2>nul && cmake -S . -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DTU_VERSION=$full && cmake --build `"$build`""
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

$exe = Join-Path $build 'bin\TouchUnlock.exe'
# Nothing published tells the build machine's user name.
$bytes = [IO.File]::ReadAllBytes($exe)
foreach ($enc in [Text.Encoding]::ASCII, [Text.Encoding]::Unicode) {
    if ($enc.GetString($bytes).Contains($env:USERPROFILE)) { throw "$exe has $env:USERPROFILE in it" }
}
if (-not [Text.Encoding]::Unicode.GetString($bytes).Contains($full)) { throw "$exe is not $full" }

$out = Join-Path $Root 'out'
Get-ChildItem $out -Filter 'touchunlock-*-windows-x64.exe' -ErrorAction SilentlyContinue | Remove-Item
$target = Join-Path $out "touchunlock-$full-windows-x64.exe"
Copy-Item $exe $target
Write-Host $target
Write-Host ('sha256 ' + (Get-FileHash $target -Algorithm SHA256).Hash.ToLower())
