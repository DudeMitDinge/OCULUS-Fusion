param([int]$Jobs=4, [switch]$FromPackage)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$env:CL = '/utf-8 /bigobj'
& cmake.exe --build "$root/out" --target FusionCheck --parallel $Jobs
if ($LASTEXITCODE) {throw 'Test host build failed'}
$location = if ($FromPackage) {'Package/unpacked'} else {'out/OculusFusion_artefacts/Release/VST3'}
$bundle = (Resolve-Path "$root/$location/OCULUS Fusion.vst3").Path
$work = New-Item -ItemType Directory -Force "$root/out/test-$FromPackage"
$previousProfile=$env:OCULUS_FUSION_PROFILE
$env:OCULUS_FUSION_PROFILE=Join-Path $work.FullName 'Profile'
Push-Location $work.FullName
try {
    & "$root/out/FusionCheck_artefacts/Release/FusionCheck.exe" $bundle
    if ($LASTEXITCODE) {throw 'Effect check failed'}
} finally { Pop-Location; $env:OCULUS_FUSION_PROFILE=$previousProfile }
