param(
    [string]$Compiler = 'C:/dev/esp-mosaico-sdk/w64devkit/bin/gcc.exe',
    [string]$Python = 'C:/dev/esp-mosaico-sdk/iris-host/Scripts/python.exe',
    [switch]$NativeOnly
)
$ErrorActionPreference = 'Stop'
$appRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$outDir = Join-Path $appRoot '.codex-runs/timezone-tests'
New-Item -ItemType Directory -Force $outDir | Out-Null
$common = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-O2')
$module = Join-Path $appRoot 'components/app_water'
& $Compiler @common '-I' $module "$PSScriptRoot/timezone_check.c" "$module/water_timezone.c" '-o' "$outDir/timezone_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Timezone test compilation failed' }
& "$outDir/timezone_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Timezone native tests failed' }
if (-not $NativeOnly) {
    & $Compiler @common '-shared' '-I' $module "$module/water_timezone.c" '-o' "$outDir/water_timezone.dll"
    if ($LASTEXITCODE -ne 0) { throw 'Timezone library compilation failed' }
    & $Python "$PSScriptRoot/generate.py" '--verify-library' "$outDir/water_timezone.dll"
    if ($LASTEXITCODE -ne 0) { throw 'Timezone zoneinfo comparison failed' }
}
