$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$sdk = Join-Path $projectRoot '.cache/esp-idf'
$env:IDF_TOOLS_PATH = Join-Path $projectRoot '.cache/espressif'
if (-not (Test-Path -LiteralPath $sdk)) {
    git clone --branch v6.1.1 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git $sdk
    if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF clone failed' }
}
$version = git -C $sdk describe --tags --exact-match
if ($version -ne 'v6.1.1') { throw "Expected ESP-IDF v6.1.1, found $version" }
& (Join-Path $sdk 'install.ps1') esp32s3
if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF installation failed' }
