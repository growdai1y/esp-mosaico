param([string]$Compiler = 'C:/dev/esp-mosaico-sdk/w64devkit/bin/gcc.exe', [switch]$Live)
$ErrorActionPreference = 'Stop'
$appRoot = (Resolve-Path "$PSScriptRoot/../..").Path
$outDir = "$appRoot/.codex-runs/global-tests"
New-Item -ItemType Directory -Force $outDir | Out-Null
$common = @('-std=c11','-Wall','-Wextra','-Werror','-O2','-I',"$appRoot/components/app_water",'-I',"$appRoot/components/app_water/include",'-I',"$appRoot/managed_components/espressif__esp-gsp/include")
& $Compiler @common "$PSScriptRoot/city_ui_check.c" "$appRoot/components/app_water/water_region_ui.c" '-o' "$outDir/city_ui_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'City UI test compilation failed' }
& "$outDir/city_ui_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'City UI tests failed' }
& $Compiler @common "$PSScriptRoot/sky_ui_check.c" "$appRoot/components/app_water/water_clock_ui.c" '-o' "$outDir/sky_ui_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Sky UI test compilation failed' }
& "$outDir/sky_ui_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Sky UI tests failed' }
$starSources = @('water_render.c','water_clock.c','water_constellation.c','water_clock_ui.c','water_region_ui.c','water_timezone.c') | ForEach-Object { "$appRoot/components/app_water/$_" }
& $Compiler @common "$PSScriptRoot/constellation_render_check.c" @starSources '-lm' '-o' "$outDir/constellation_render_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Constellation render compilation failed' }
& "$outDir/constellation_render_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Constellation render tests failed' }
& $Compiler @common "$PSScriptRoot/global_clock_check.c" "$appRoot/components/app_water/water_clock.c" "$appRoot/components/app_water/water_timezone.c" '-lm' '-o' "$outDir/global_clock_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Global clock compilation failed' }
& "$outDir/global_clock_check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Global clock tests failed' }
& "$PSScriptRoot/check-places.ps1" -Compiler $Compiler -Live:$Live
& "$appRoot/tools/timezones/check-timezones.ps1" -Compiler $Compiler -NativeOnly
& "$PSScriptRoot/check-imu.ps1" -Compiler $Compiler
