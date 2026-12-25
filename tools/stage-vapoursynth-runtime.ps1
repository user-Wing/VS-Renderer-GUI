param(
    [string]$Venv = "",
    [string]$OutputDirectory = ""
)

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $projectRoot "build\mingw-debug\runtime\python" }
if ($env:VSR_BUNDLED_VS_RUNTIME) {
    $source = (Resolve-Path -LiteralPath $env:VSR_BUNDLED_VS_RUNTIME).Path
    $target = [IO.Path]::GetFullPath($OutputDirectory)
    $buildRoot = [IO.Path]::GetFullPath((Join-Path $projectRoot 'build')).TrimEnd('\') + '\'
    if (-not $target.StartsWith($buildRoot, [StringComparison]::OrdinalIgnoreCase)) { throw 'Runtime staging target must stay inside project build directory.' }
    foreach ($name in @('python.exe', 'Lib/site-packages/vapoursynth/vsscript.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $source $name))) { throw "Missing bundled runtime: $name" }
    }
    & robocopy.exe $source $target /E /COPY:DAT /DCOPY:DAT /R:2 /W:1 /NFL /NDL /NJH /NJS /NP /XD __pycache__ /XF '*.pyc' | Out-Null
    if ($LASTEXITCODE -ge 8) { throw 'Bundled runtime staging failed.' }
    Write-Host "Bundled VapourSynth runtime reused: $target"
    & python (Join-Path $PSScriptRoot 'stage-extra-vs-filters.py') --output $target
    if ($LASTEXITCODE -ne 0) { throw 'Extra VapourSynth filter staging failed.' }
    exit 0
}
if (-not $Venv) { $Venv = Join-Path $projectRoot ".deps\vs-python" }
$Venv = (Resolve-Path $Venv).Path
$OutputDirectory = [System.IO.Path]::GetFullPath($OutputDirectory)

$python = Join-Path $Venv "Scripts\python.exe"
$package = Join-Path $Venv "Lib\site-packages\vapoursynth"
if (-not (Test-Path $python) -or -not (Test-Path (Join-Path $package "vsscript.dll"))) {
    throw "Built VapourSynth environment not found under $Venv"
}

$versionDirectory = & $python -c "import sys; print(f'{sys.version_info.major}.{sys.version_info.minor}.{sys.version_info.micro}')"
$versionTag = & $python -c "import sys; v=sys.version_info; s=f'{v.major}.{v.minor}.{v.micro}'; print(s if v.releaselevel == 'final' else s + {'alpha':'a','beta':'b','candidate':'rc'}[v.releaselevel] + str(v.serial))"
$archive = Join-Path (Join-Path $projectRoot ".deps") "python-$versionTag-embed-amd64.zip"
if (-not (Test-Path $archive)) {
    $url = "https://www.python.org/ftp/python/$versionDirectory/python-$versionTag-embed-amd64.zip"
    Write-Host "Downloading embedded Python $versionTag"
    Invoke-WebRequest -Uri $url -OutFile $archive
}

$runtimePrefix = [System.IO.Path]::GetFullPath((Join-Path $projectRoot "build")).TrimEnd('\') + '\'
if (-not $OutputDirectory.StartsWith($runtimePrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Runtime staging target must stay inside project build directory: $OutputDirectory"
}
if (Test-Path $OutputDirectory) { Remove-Item -LiteralPath $OutputDirectory -Recurse -Force }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
Expand-Archive -LiteralPath $archive -DestinationPath $OutputDirectory -Force
New-Item -ItemType Directory -Force -Path (Join-Path $OutputDirectory "DLLs") | Out-Null

$sitePackage = Join-Path $OutputDirectory "Lib\site-packages\vapoursynth"
$plugins = Join-Path $sitePackage "plugins"
New-Item -ItemType Directory -Force -Path $plugins | Out-Null
Copy-Item (Join-Path $package "*.py"),
              (Join-Path $package "*.pyi"),
              (Join-Path $package "*.pyd"),
              (Join-Path $package "*.dll"),
              (Join-Path $package "*.exe") -Destination $sitePackage -Force

Copy-Item -LiteralPath (Join-Path $package "licenses") -Destination $sitePackage -Recurse -Force
Copy-Item -LiteralPath (Join-Path $package "runtime-components.json") -Destination $sitePackage -Force

$pluginFiles = @(
    "plugins\avscompat.dll",
    "plugins\bm3d.dll",
    "plugins\bm3dvk2.dll",
    "plugins\libbestsource.dll",
    "plugins\mvtools.dll",
    "plugins\librife.dll",
    "plugins\vsrepo\libdescale.dll",
    "plugins\cas.dll",
    "plugins\bwdif.dll",
    "plugins\deblock.dll",
    "plugins\eedi3m.dll",
    "plugins\nnedi3_weights.bin",
    "plugins\sangnom.dll",
    "plugins\vivtc.dll",
    "plugins\vsnlm_ispc.dll",
    "plugins\znedi3.dll",
    "plugins\libvs_placebo.dll",
    "plugins\vsrepo\AddGrain.dll",
    "plugins\vsrepo\ffms2.dll",
    "plugins\vsrepo\fmtconv.dll",
    "plugins\vsrepo\libfftw3-3.dll",
    "plugins\vsrepo\libfftw3f-3.dll",
    "plugins\vsrepo\LSMASHSource.dll",
    "plugins\vsrepo\RemoveGrainVS.dll"
)
foreach ($relative in $pluginFiles) {
    $source = Join-Path $package $relative
    if (-not (Test-Path $source)) { throw "Required VapourSynth plugin not found: $relative" }
    Copy-Item -LiteralPath $source -Destination $plugins -Force
}

$vszipSource = Join-Path $package "plugins\vszip"
if (-not (Test-Path (Join-Path $vszipSource "vszip.dll"))) {
    throw "Required VapourSynth plugin not found: plugins\vszip\vszip.dll"
}
Copy-Item -LiteralPath $vszipSource -Destination $plugins -Recurse -Force

$zsmoothSource = Join-Path $package "plugins\zsmooth"
if (-not (Test-Path (Join-Path $zsmoothSource "zsmooth.dll"))) {
    throw "Required VapourSynth plugin not found: plugins\zsmooth\zsmooth.dll"
}
Copy-Item -LiteralPath $zsmoothSource -Destination $plugins -Recurse -Force

$rifeModels = Join-Path $package "plugins\models"
foreach ($model in @("rife-v4.26", "rife-v4.26-heavy")) {
    $modelSource = Join-Path $rifeModels $model
    if (-not (Test-Path (Join-Path $modelSource "flownet.bin")) -or -not (Test-Path (Join-Path $modelSource "flownet.param"))) {
        throw "Required RIFE NCNN model not found: $modelSource"
    }
    $modelsTarget = Join-Path $plugins "models"
    New-Item -ItemType Directory -Force -Path $modelsTarget | Out-Null
    Copy-Item -LiteralPath $modelSource -Destination $modelsTarget -Recurse -Force
}

$pth = Get-ChildItem $OutputDirectory -Filter "python*._pth" | Select-Object -First 1
if (-not $pth) { throw "Embedded Python path file was not found." }
$paths = Get-Content -LiteralPath $pth.FullName
if ($paths -notcontains "Lib\site-packages") {
    $paths += "Lib\site-packages"
    Set-Content -LiteralPath $pth.FullName -Value $paths -Encoding Ascii
}

Copy-Item (Join-Path $projectRoot "third_party\vapoursynth\COPYING.LESSER") `
    -Destination (Join-Path $OutputDirectory "VapourSynth-COPYING.LESSER.txt") -Force
Copy-Item (Join-Path $OutputDirectory "LICENSE.txt") `
    -Destination (Join-Path $OutputDirectory "Python-LICENSE.txt") -Force
Copy-Item (Join-Path $Venv "Lib\site-packages\vapoursynth_mvtools-29.dist-info\licenses\LICENSE") `
    -Destination (Join-Path $OutputDirectory "MVTools-LICENSE.txt") -Force

Write-Host "Bundled VapourSynth runtime ready: $OutputDirectory"

& python (Join-Path $PSScriptRoot 'stage-extra-vs-filters.py') --output $OutputDirectory
if ($LASTEXITCODE -ne 0) { throw 'Extra API4 filter staging failed.' }

& python (Join-Path $PSScriptRoot 'stage-vs-deband.py') --output $OutputDirectory
if ($LASTEXITCODE -ne 0) { throw 'Deband plugin staging failed.' }

& python (Join-Path $PSScriptRoot 'stage-vs-catalog.py') --output $OutputDirectory
if ($LASTEXITCODE -ne 0) { throw 'VS extension staging failed.' }
