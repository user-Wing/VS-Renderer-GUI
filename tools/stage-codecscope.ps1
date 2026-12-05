param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$CxxCompiler = 'C:/Private/Soft/QT/Tools/mingw1310_64/bin/g++.exe'
)
$ErrorActionPreference = 'Stop'
$revision = '66fbf0ee32680ccefa1951aafec34b0bac1d5820'
$source = Join-Path (Split-Path $PSScriptRoot -Parent) 'build/qa-122-codecscope'
if (!(Test-Path -LiteralPath (Join-Path $source '.git'))) {
    git clone --filter=blob:none --no-checkout https://github.com/codec2021/codecscope.git $source
    if ($LASTEXITCODE) { throw 'CodecScope checkout failed' }
    git -C $source checkout --detach $revision
    if ($LASTEXITCODE) { throw 'CodecScope checkout failed' }
}
if ((git -C $source rev-parse HEAD) -ne $revision -or (git -C $source status --porcelain)) {
    throw 'CodecScope requires the clean source revision used by the blog'
}
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$directories = @('hevcparser/src','h264parser/src','vvcparser/src','common','web')
$includes = @('hevcparser/include','h264parser/include','vvcparser/include') + $directories
$arguments = @('-std=c++11','-O2','-DNDEBUG','-static','-s','-o',(Join-Path $output 'codecscope.exe'))
$arguments += $includes | ForEach-Object { '-I' + (Join-Path $source "src/$_") }
$arguments += $directories | ForEach-Object {
    Get-ChildItem -LiteralPath (Join-Path $source "src/$_") -File -Filter '*.cpp' | Select-Object -ExpandProperty FullName
}
$arguments += Join-Path $source 'src/native_main.cpp'
& $CxxCompiler @arguments
if ($LASTEXITCODE) { throw 'CodecScope native build failed' }
git -C $source archive --format=zip "--output=$(Join-Path $output 'source.zip')" $revision src Makefile LICENSE README.md
if ($LASTEXITCODE) { throw 'CodecScope source archive failed' }
Copy-Item -LiteralPath (Join-Path $source 'LICENSE') -Destination (Join-Path $output 'LICENSE.txt') -Force
