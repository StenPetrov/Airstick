$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vsRoot = & $vswhere -latest -products '*' -property installationPath
    if (-not $vsRoot) { throw 'Install CMake and a C++ compiler, or Visual Studio C++ Build Tools.' }
    $cmakeExe = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
} else { $cmakeExe = $cmake.Source }
$buildDir = Join-Path $projectRoot 'build/host-tests'
& $cmakeExe -S (Join-Path $projectRoot 'tests') -B $buildDir
if ($LASTEXITCODE -ne 0) { throw 'Host test configuration failed.' }
& $cmakeExe --build $buildDir --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Host test build failed.' }
& (Join-Path (Split-Path $cmakeExe) 'ctest.exe') --test-dir $buildDir -C Debug --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Host tests failed.' }
