param([string]$Compiler = 'C:/dev/esp-mosaico-sdk/w64devkit/bin/gcc.exe')
$ErrorActionPreference = 'Stop'
$appRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$outDir = Join-Path $appRoot '.codex-runs/imu-tests'
New-Item -ItemType Directory -Force $outDir | Out-Null
$common = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-O2')
& $Compiler @common '-I' "$appRoot/main" "$PSScriptRoot/gravity_check.c" "$appRoot/main/water_gravity.c" '-lm' '-o' "$outDir/gravity_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Gravity test compilation failed' }
& "$outDir/gravity_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Gravity test failed' }
& $Compiler @common '-I' "$appRoot/main" '-I' "$appRoot/components/app_water" '-I' "$appRoot/components/app_water/include" '-I' "$appRoot/managed_components/espressif__esp-gsp/include" "$PSScriptRoot/imu_check.c" "$appRoot/components/app_water/water_model.c" "$appRoot/main/water_gravity.c" '-lm' '-o' "$outDir/imu_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Water test compilation failed' }
& "$outDir/imu_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Water test failed' }
