# Records the original's answers again. -Original is the folder with the Unity project's Assets.
param([string]$Original = 'D:\unity\cartograph\Cartograph')
$ErrorActionPreference = 'Stop'
dotnet run -c Release --project "$PSScriptRoot\Reference.csproj" "-p:Original=$Original" -- (Resolve-Path "$PSScriptRoot\..\..").Path "$Original\Assets\StreamingAssets"
if ($LASTEXITCODE) { throw 'The reference run failed.' }
