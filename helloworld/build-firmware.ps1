$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/tools/environment.ps1"
Push-Location $PSScriptRoot
try {
    & $python "$env:IDF_PATH/tools/idf.py" --preview --no-configdep -B build-gsp build
    if ($LASTEXITCODE -ne 0) { throw "Firmware build failed ($LASTEXITCODE)" }
} finally { Pop-Location }
