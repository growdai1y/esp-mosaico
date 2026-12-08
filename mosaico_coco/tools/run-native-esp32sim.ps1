param([switch]$Check, [switch]$Stop, [switch]$SimulatorFirmware)
$ErrorActionPreference = 'Stop'
if ($Stop) {
    $root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
    Get-NetTCPConnection -LocalPort 8800 -State Listen -ErrorAction SilentlyContinue | ForEach-Object {
        $listener = Get-CimInstance Win32_Process -Filter "ProcessId=$($_.OwningProcess)"
        if ($listener.Name -eq 'esp32sim-s31.exe' -and $listener.CommandLine.Contains($root)) {
            Stop-Process -Id $listener.ProcessId
        }
    }
    exit 0
}
$idf = if ($env:IDF_PATH) { $env:IDF_PATH } else { 'C:/dev/esp-mosaico/esp-idf' }
$env:IDF_PATH = $idf
$python = @('C:/dev/esp-mosaico/tools/python_env/idf6.2_py3.12_env/Scripts/python.exe',
    'C:/dev/esp-mosaico-sdk/iris-host/Scripts/python.exe') | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (!$python) { $python = (Get-Command python).Source }
$runner = Join-Path $PSScriptRoot 'run-native-esp32sim.py'
$simArgs = @($runner)
if ($Check) { $simArgs += '--check' }
if ($SimulatorFirmware) { $simArgs += '--simulator-firmware' }
& $python @simArgs
exit $LASTEXITCODE
