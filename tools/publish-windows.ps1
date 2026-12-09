# Publishes the exe tools\package-windows.ps1 made as a GitHub release of its own.
#
#   tools\package-windows.ps1; tools\publish-windows.ps1          a release
#   tools\package-windows.ps1; tools\publish-windows.ps1 -Pre     a pre-release
#
# The window's "检查更新" takes the newest *-windows-x64.exe of the releases (with
# "包括测试版": of the pre-releases too) and checks it against GitHub's SHA-256 digest.
param([switch]$Pre)
$ErrorActionPreference = 'Stop'
$Root = Resolve-Path (Join-Path $PSScriptRoot '..')
$Repo = 'keelos-dev/touchUnlock'

$exe = Get-ChildItem (Join-Path $Root 'out') -Filter 'touchunlock-*-windows-x64.exe' -ErrorAction SilentlyContinue |
    Select-Object -First 1
if (-not $exe) { throw 'no exe in out\: run tools\package-windows.ps1 first' }
$name = $exe.Name -replace '-x64\.exe$', ''          # touchunlock-<ver>-<commit>-<time>-windows
if ($name -like '*-dirty-*') { throw "$name is of uncommitted changes: not published" }
$parts = $name.Split('-')                              # touchunlock, ver, commit, time, windows
$ver = $parts[1]
$commit = $parts[2]
$fullCommit = (git -C $Root rev-parse $commit).Trim()
git -C $Root fetch -q origin
git -C $Root merge-base --is-ancestor $fullCommit origin/main
if ($LASTEXITCODE -ne 0) { throw "$commit is not pushed to origin/main" }

$sha = (Get-FileHash $exe.FullName -Algorithm SHA256).Hash.ToLower()
$notes = @"
Windows 10/11 x64: $($exe.Name) (not code-signed: SmartScreen may warn on first run).
安装：下载后运行，点「安装」。以后升级：窗口里的「检查更新」。
sha256 $sha
"@
$notesFile = New-TemporaryFile
try {
    [IO.File]::WriteAllText($notesFile.FullName, $notes, (New-Object Text.UTF8Encoding $false))
    $ghArgs = @('release', 'create', $name, $exe.FullName, '-R', $Repo, '--target', $fullCommit,
              '--title', "touchUnlock $ver ($commit) Windows", '--notes-file', $notesFile.FullName)
    if ($Pre) { $ghArgs += '--prerelease' }
    gh @ghArgs
    if ($LASTEXITCODE -ne 0) { throw 'gh release create failed' }
} finally {
    Remove-Item $notesFile
}
gh release view $name -R $Repo --json url,assets -q '.url, .assets[].name'
