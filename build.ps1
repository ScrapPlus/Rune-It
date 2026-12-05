# Builds RuneIt.dll with CMake + vcpkg (VS 2022 Build Tools), no vcvars prompt needed.
#
#   CommonLibSSE-NG  D:\ClaudeCoding\extern\CommonLibSSE-NG
#   vcpkg            D:\ClaudeCoding\vcpkg (vcpkg.json pins a builtin-baseline commit)
#
# Usage: .\build.ps1   -> prints the path of the built DLL
param(
    [string]$Config = 'Release',
    [int]$Jobs = 4,
    [string]$CommonLib = 'D:\ClaudeCoding\extern\CommonLibSSE-NG',
    [string]$Vcpkg = 'D:\ClaudeCoding\vcpkg',
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build\release')
)
$ErrorActionPreference = 'Continue'
$root = $PSScriptRoot

$vsCmake = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$clean = ($env:Path -split ';' | Where-Object { $_ -and $_ -notmatch 'msys|mingw|ucrt64|cygwin|\\usr\\bin' }) -join ';'
$env:Path = "$vsCmake;$clean"
$env:VCPKG_ROOT = $Vcpkg
$env:COMMONLIB_SSE_FOLDER = $CommonLib
$env:VCPKG_DISABLE_METRICS = '1'
# never let the build copy itself into a game or MO2 folder
foreach ($v in 'WILDLANDER_OWRT_FOLDER','SKYRIM_OWRT_FOLDER','SKYRIM_MODS_FOLDER','SKYRIM_MODS_FOLDER2','LORERIM_MODS_FOLDER','LORERIM3_MODS_FOLDER') {
    Remove-Item "Env:$v" -ErrorAction SilentlyContinue
}
$triplet = 'x64-windows-static'

$cache = Join-Path $BuildDir 'CMakeCache.txt'
$needConfigure = -not (Test-Path $cache)
if (-not $needConfigure) {
    $configured = (Get-Item $cache).LastWriteTime
    foreach ($f in 'CMakeLists.txt', 'vcpkg.json') {
        if ((Get-Item (Join-Path $root $f)).LastWriteTime -gt $configured) { $needConfigure = $true }
    }
}
if ($needConfigure) {
    cmake -S $root -B $BuildDir -G 'Visual Studio 17 2022' -A x64 `
        "-DCMAKE_TOOLCHAIN_FILE=$Vcpkg\scripts\buildsystems\vcpkg.cmake" `
        "-DVCPKG_TARGET_TRIPLET=$triplet" "-DVCPKG_HOST_TRIPLET=x64-windows" `
        "-DVCPKG_OVERLAY_PORTS=$root\cmake\ports" `
        "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded" `
        "-DCMAKE_CXX_FLAGS=/permissive- /Zc:preprocessor /EHsc /MP /W4 /utf-8 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE"
    if ($LASTEXITCODE -ne 0) { Write-Host "configure failed"; exit $LASTEXITCODE }
}

$env:UseMultiToolTask = 'false'
$env:CL = ''
cmake --build $BuildDir --config $Config --target RuneIt --parallel $Jobs -- /v:minimal
if ($LASTEXITCODE -ne 0) { Write-Host "build failed"; exit $LASTEXITCODE }
Write-Host "Built $(Join-Path $BuildDir "$Config\RuneIt.dll")"
exit 0
