$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/tools/environment.ps1"
$project = $PSScriptRoot
$env:ESP_GSP_COMPONENT_DIR = Join-Path $project 'managed_components/espressif__esp-gsp'
$build = Join-Path $project 'build-preview'
cmake -S "$project\tools\scene_codegen" -B "$build\scene-codegen"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build "$build\scene-codegen" --config Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
New-Item -ItemType Directory -Force -Path "$build\generated-ui\fonts" | Out-Null
Copy-Item "$project\ui\fonts\NotoSansKR-Regular.otf" "$build\generated-ui\fonts\NotoSansKR-Regular.otf" -Force
& "$build\scene-codegen\bin\scene_codegen.exe" "$build\generated-ui\main.json"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $python "$project\tools\render_water.py" "$build\generated-ui"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$gspc = $env:GSPC_EXECUTABLE
$hostExe = (& $python -m gsp.manager install 1.5.1 sim | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0) { throw 'GSP simulator preparation failed' }
& $python "$env:ESP_GSP_COMPONENT_DIR\tools\sim_bridge\run.py" --project "$project\pc" --build-dir "$build\live-water" --gspc $gspc --host $hostExe
exit $LASTEXITCODE
