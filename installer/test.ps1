# Installs, starts, updates and removes a trial version in a scratch folder. Nothing appears on the screen or in the Start menu.
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path "$PSScriptRoot\..").Path
if (!$env:Qt6_ROOT) { . "$base\..\local.ps1" }
$offscreen = "$env:Qt6_ROOT\plugins\platforms"
$work = "$base\build\trial-$([guid]::NewGuid())"
New-Item -ItemType Directory -Path "$work\profile\Cartograph C17" -Force | Out-Null
$app = "$work\app"
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{5C1D0C6E-3B0E-4C0B-9B57-6E4C6D1D2F90}_is1'
$script:bad = 0
function Assert($what, [bool]$ok) { if ($ok) { "ok    $what" } else { $script:bad++; "FAIL  $what" } }
function Invoke-Quietly($program, $arguments) { (Start-Process $program $arguments -PassThru -Wait -WindowStyle Hidden).ExitCode }
$setup = & "$PSScriptRoot\build.ps1" -Trial -Out $work
$quiet = "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=`"$app`""
try {
    # Open: nothing is changed.
    $mutex = [Threading.Mutex]::new($false, 'Oberon.Cartograph.C17.Test')
    $code = Invoke-Quietly $setup $quiet
    Assert 'refuses while the program is open' ($code -ne 0 -and !(Test-Path "$app\CartographC17.exe"))
    $mutex.Dispose()

    Assert 'installs' ((Invoke-Quietly $setup $quiet) -eq 0 -and (Test-Path "$app\CartographC17.exe"))
    $missing = Get-ChildItem "$base\content\atlas" -Recurse -File | Where-Object {
        $there = $_.FullName.Replace("$base\content\atlas", "$app\atlas")
        !(Test-Path -LiteralPath $there) -or (Get-FileHash $there).Hash -ne (Get-FileHash $_.FullName).Hash }
    Assert 'the atlas is complete' (!$missing)
    foreach ($f in 'LICENSE.txt', 'NOTICE.md', 'LGPL-3.0-only.txt', 'GPL-3.0-only.txt', 'Qt-third-party.txt', 'data\Boundaries.md', 'data\Cities.txt') {
        Assert "licences\$f" (Test-Path "$app\licences\$f")
    }
    $entry = Get-ItemProperty $key
    $version = (Get-Item "$app\CartographC17.exe").VersionInfo.ProductVersion
    Assert 'is listed among the installed apps' ($entry.DisplayName -eq 'Cartograph C17 Test' -and $entry.DisplayVersion -eq $version)
    $link = (New-Object -ComObject WScript.Shell).CreateShortcut("$app\start\Cartograph C17 Test.lnk")
    Assert 'the shortcut opens it' ($link.TargetPath -eq "$app\CartographC17.exe" -and $link.WorkingDirectory -eq $app)
    $folder = (New-Object -ComObject Shell.Application).Namespace("$app\start")
    Assert 'the shortcut has its identity' ($folder.ParseName('Cartograph C17 Test.lnk').ExtendedProperty('System.AppUserModel.ID') -eq 'Oberon.Cartograph.C17.Test')

    # Without developer tools, as on another computer. Only the off-screen part of Qt comes from outside.
    $before = $env:Path, $env:LOCALAPPDATA
    try {
        $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $offscreen
        $env:QT_QPA_PLATFORM = 'offscreen:configfile=screen.json'
        $env:QT_QPA_FONTDIR = "$base\build\windows-msvc-release\fonts"
        $env:LOCALAPPDATA = "$work\profile"
        New-Item -ItemType Directory "$work\pictures" | Out-Null
        $p = Start-Process "$app\CartographC17.exe" "--smoke-test `"$work\pictures`"" -WorkingDirectory "$base\tests" -PassThru -Wait
        Assert 'works, off screen, with nothing else on the path' ($p.ExitCode -eq 0)
        Assert 'a check leaves the settings alone' (!(Get-ChildItem "$work\profile\Cartograph C17"))
        $found = & "$app\cartograph-cli.exe" "$app\atlas" search Reykjavik
        Assert 'the command line works' ("$found" -match 'Iceland')
    } finally { $env:Path, $env:LOCALAPPDATA = $before; Remove-Item Env:QT_QPA_PLATFORM_PLUGIN_PATH, Env:QT_QPA_PLATFORM, Env:QT_QPA_FONTDIR }
    Assert 'has the part of Qt for a real window' (Test-Path "$app\platforms\qwindows.dll")
    if (Test-Path "$base\build\installed") { Remove-Item "$base\build\installed" -Recurse }
    Copy-Item "$work\pictures" "$base\build\installed" -Recurse

    # An update repairs what is damaged and clears out what is old.
    Set-Content "$work\profile\Cartograph C17\settings.ini" '[General]' 
    Remove-Item "$app\Qt6Core.dll"
    Set-Content "$app\atlas\old.bin" 'x'
    Assert 'updates' ((Invoke-Quietly $setup $quiet) -eq 0 -and (Test-Path "$app\Qt6Core.dll") -and !(Test-Path "$app\atlas\old.bin"))

    $mutex = [Threading.Mutex]::new($false, 'Oberon.Cartograph.C17.Test')
    Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null
    Assert 'is not removed while it is open' (Test-Path "$app\CartographC17.exe")
    $mutex.Dispose()
    Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null
    for ($i = 0; $i -lt 50 -and (Test-Path $app); $i++) { Start-Sleep -Milliseconds 200 }
    Assert 'is removed completely' (!(Test-Path $app) -and !(Test-Path $key))
    Assert 'settings stay' (Test-Path "$work\profile\Cartograph C17\settings.ini")
} finally {
    if (Test-Path "$app\unins000.exe") { Invoke-Quietly "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' | Out-Null; Start-Sleep 2 }
    Remove-Item -LiteralPath $work -Recurse -ErrorAction SilentlyContinue
}
if ($script:bad) { throw "$($script:bad) failed." }
'All as expected.'
