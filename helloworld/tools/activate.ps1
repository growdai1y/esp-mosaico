$ErrorActionPreference = 'Stop'
$env:ESP_MOSAICO_HOME = $PSScriptRoot
$env:IDF_TOOLS_PATH = Join-Path $PSScriptRoot 'tools'
$env:GSP_TOOLS_CACHE_DIR = Join-Path $PSScriptRoot 'gsp-cache'
$env:PYTHONUTF8 = '1'
$env:PATH = "$(Join-Path $PSScriptRoot 'venv/Scripts');$env:PATH"
. (Join-Path $PSScriptRoot 'esp-idf/export.ps1')
function global:idf.py { & "$env:IDF_PYTHON_ENV_PATH/Scripts/python.exe" "$env:IDF_PATH/tools/idf.py" @args }
