$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
& "$PSScriptRoot/.venv/Scripts/python.exe" -X utf8 -m mosaico_voice_server --home-lan @args
exit $LASTEXITCODE
