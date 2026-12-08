# Run from any directory: ./tools/idf.ps1 build (or -p COMx flash).
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (-not $env:IDF_PATH) {
    $env:IDF_PATH = Join-Path $projectRoot '.cache/esp-idf'
}
if (-not (Test-Path -LiteralPath (Join-Path $env:IDF_PATH 'export.ps1'))) {
    throw 'ESP-IDF not found. Set IDF_PATH or run tools/setup.ps1 first.'
}
if (-not $env:IDF_TOOLS_PATH) {
    $env:IDF_TOOLS_PATH = Join-Path $projectRoot '.cache/espressif'
}
. (Join-Path $env:IDF_PATH 'export.ps1')
if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF environment activation failed.' }
Push-Location $projectRoot
try {
    & python (Join-Path $env:IDF_PATH 'tools/idf.py') @args
    if ($LASTEXITCODE -ne 0) { throw "idf.py failed with exit code $LASTEXITCODE" }
} finally { Pop-Location }
