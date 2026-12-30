# Puts everything that is shipped into a new or empty folder, from a Release build.
param([Parameter(Mandatory)][string]$To)
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path "$PSScriptRoot\..").Path
if (!$env:Qt6_ROOT -or !$env:VCToolsRedistDir) { . "$base\..\local.ps1" }
$bin = "$base\build\windows-msvc-release\bin"
New-Item -ItemType Directory -Force -Path "$To\licences\data" | Out-Null
if (Get-ChildItem -LiteralPath $To -File) { throw "$To is not empty." }
Copy-Item -LiteralPath "$bin\CartographC17.exe", "$bin\cartograph-cli.exe" -Destination $To
Copy-Item -LiteralPath "$base\content\atlas" -Destination $To -Recurse
Copy-Item -LiteralPath "$base\LICENSE" -Destination "$To\licences\LICENSE.txt"
Copy-Item -LiteralPath "$base\NOTICE.md" -Destination "$To\licences"
Copy-Item -Path "$base\installer\licences\*.txt" -Destination "$To\licences"
Copy-Item -Path "$base\content\credits\*" -Destination "$To\licences\data"
$crt = @(Get-ChildItem "$env:VCToolsRedistDir\x64\Microsoft.VC*.CRT" -Directory)
if ($crt.Count -ne 1) { throw 'Expected one folder of runtime files.' }
Copy-Item "$($crt[0].FullName)\*.dll" -Destination $To
# Flags are PNG files, which Qt reads by itself, and the window is drawn without Direct3D.
& "$env:Qt6_ROOT\bin\windeployqt.exe" --release --no-translations --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler `
    --no-system-dxc-compiler --no-svg --skip-plugin-types 'generic,networkinformation,tls,imageformats,iconengines,styles' "$To\CartographC17.exe" | Out-Null
if ($LASTEXITCODE) { throw 'Qt could not be copied.' }
