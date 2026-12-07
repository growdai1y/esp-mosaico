param([switch]$Check, [switch]$Stop)
$ErrorActionPreference = 'Stop'
$python = 'C:/dev/esp-mosaico-sdk/iris-host/Scripts/python.exe'
$runner = Join-Path $PSScriptRoot 'run-native-esp32sim.py'
$simArgs = @($runner)
if ($Check) { $simArgs += '--check' }
if ($Stop) { $simArgs += '--stop' }
& $python @simArgs
exit $LASTEXITCODE
