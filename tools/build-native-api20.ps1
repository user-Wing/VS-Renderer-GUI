param(
    [Parameter(Mandatory=$true)][string]$NativeRoot,
    [Parameter(Mandatory=$true)][string]$DependenciesRoot,
    [Parameter(Mandatory=$true)][string]$LibiamfRoot,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$MSBuild='',
    [ValidateRange(1,4)][int]$BuildParallelism=2
)
$ErrorActionPreference='Stop'
$NativeRoot=(Resolve-Path -LiteralPath $NativeRoot).Path
$DependenciesRoot=(Resolve-Path -LiteralPath $DependenciesRoot).Path
$LibiamfRoot=(Resolve-Path -LiteralPath $LibiamfRoot).Path
$checkout=(& git -C $NativeRoot rev-parse --show-toplevel).Trim()
if($LASTEXITCODE -ne 0 -or (Resolve-Path -LiteralPath $checkout).Path -ne $NativeRoot){throw 'NativeRoot must be a separate FFF_Project Git checkout.'}
$commit=(& git -C $NativeRoot rev-parse HEAD).Trim()
if($commit -ne '2fb8f25b3f69f3a6cddd1d5ab8c98d748e6d22e9'){throw 'Checkout the pinned upstream commit 2fb8f25b3f69f3a6cddd1d5ab8c98d748e6d22e9 first.'}
$projectRoot=Split-Path $PSScriptRoot -Parent
$integrationPatch=Join-Path $projectRoot 'patches/3fp-vsp-1.2.0.patch'
$predecodePatch=Join-Path $projectRoot 'patches/3fp-vsp-sustained-predecode.patch'
$jogPatch=Join-Path $projectRoot 'patches/3fp-vsp-av1-jog.patch'
$ErrorActionPreference='Continue'
& git -C $NativeRoot apply --reverse --check $jogPatch 2>$null
$jogApplied=$LASTEXITCODE -eq 0
& git -C $NativeRoot apply --reverse --check $predecodePatch 2>$null
$predecodeApplied=$LASTEXITCODE -eq 0
& git -C $NativeRoot apply --reverse --check $integrationPatch 2>$null
$integrationApplied=$LASTEXITCODE -eq 0
$ErrorActionPreference='Stop'
if(!$jogApplied -and !$predecodeApplied){
    if(!$integrationApplied){
        & git -C $NativeRoot apply $integrationPatch
        if($LASTEXITCODE -ne 0){throw 'VSP upstream integration patch conflicts with the native checkout.'}
    }
    & git -C $NativeRoot apply $predecodePatch
    if($LASTEXITCODE -ne 0){throw 'VSP sustained predecode patch conflicts with the native checkout.'}
}
if(!$jogApplied){
    & git -C $NativeRoot apply $jogPatch
    if($LASTEXITCODE -ne 0){throw 'VSP AV1 jog patch conflicts with the native checkout.'}
}
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/backend/PlaybackScheduling.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Core/PlaybackScheduling.h') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/backend/LocalMediaPath.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Core/LocalMediaPath.h') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/backend/AudioFormatPolicy.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Audio/AudioFormatPolicy.h') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/backend/SourcePixelProbe.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Core/SourcePixelProbe.h') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/backend/FrameColorMetadata.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Core/FrameColorMetadata.h') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'src/color/ColorBridge.h'), (Join-Path $projectRoot 'src/color/NativeColorEngine.h') -Destination (Join-Path $NativeRoot 'FFF.Native/3FP/Render') -Force
New-Item -ItemType Directory -Path (Join-Path $NativeRoot 'third_party') -Force | Out-Null
foreach($name in @('ffmpeg','vcpkg_installed','libraw')){
    $source=Join-Path $DependenciesRoot $name
    if(!(Test-Path -LiteralPath $source -PathType Container)){throw "Missing dependency: $source"}
    $target=Join-Path $NativeRoot "third_party\$name"
    if(!(Test-Path -LiteralPath $target)){New-Item -ItemType Junction -Path $target -Target $source | Out-Null}
}
foreach($name in @('iamf','oar','obr','obr_capi','pffft','FLAC','opus','fdk-aac')){
    if(!(Test-Path -LiteralPath (Join-Path $LibiamfRoot "lib\x64\$name.lib"))){throw "Missing IAMF dependency: $name.lib"}
}
if(!$MSBuild){
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $MSBuild=(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
}
if(!$MSBuild -or !(Test-Path -LiteralPath $MSBuild)){throw 'MSBuild with the v145 C++ toolset is required.'}
& python (Join-Path $NativeRoot 'tools/generate_shader_bytecode.py')
if($LASTEXITCODE -ne 0){throw 'Native shader bytecode generation failed.'}
& python (Join-Path $NativeRoot 'tools/generate_shader_bytecode.py') --sdr-specializations
if($LASTEXITCODE -ne 0){throw 'Native SDR shader bytecode generation failed.'}
& (Join-Path $PSScriptRoot 'build-native-anime4k-fast.ps1') -NativeRoot $NativeRoot -LibiamfRoot $LibiamfRoot -OutputDirectory $OutputDirectory -MSBuild $MSBuild -BuildParallelism $BuildParallelism

Copy-Item -LiteralPath (Join-Path $DependenciesRoot 'libraw/bin/x64/libraw.dll') -Destination $OutputDirectory -Force
