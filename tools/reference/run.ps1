# Records the original's answers again. -Original is the folder with the Unity project's Assets.
param([string]$Original = 'D:\unity\cartograph\Cartograph')
$ErrorActionPreference = 'Stop'
# The original program, with the corrected atlas
$atlas = "$([IO.Path]::GetTempPath())cartograph-$([guid]::NewGuid())"
New-Item -ItemType Directory $atlas | Out-Null
try {
Copy-Item "$Original\Assets\StreamingAssets\*" $atlas -Include *.bin, *.tsv
Copy-Item "$PSScriptRoot\..\..\content\atlas\atlas.bin" $atlas -Force
dotnet run -c Release --project "$PSScriptRoot\Reference.csproj" "-p:Original=$Original" -- (Resolve-Path "$PSScriptRoot\..\..").Path $atlas
if ($LASTEXITCODE) { throw 'The reference run failed.' }
} finally { Remove-Item -LiteralPath $atlas -Recurse }
