$ErrorActionPreference = 'Stop'
$project = $PSScriptRoot
$workspace = 'C:\dev\espressif\esp-mosaico-vibe'
$python = Join-Path $workspace 'projects\helloworld\.venv\Scripts\python.exe'
$env:ESP_GSP_COMPONENT_DIR = Join-Path $project 'managed_components\espressif__esp-gsp'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ Build Tools가 필요합니다.' }
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
$env:PATH = "C:\Users\yhyun\.espressif\tools\cmake\4.0.3\bin;$env:PATH"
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
$gspc = Join-Path $env:USERPROFILE '.cache\esp-mosaico\gspc\0.6.1\gspc.exe'
$hostExe = Join-Path $env:USERPROFILE '.cache\esp-mosaico\sim\1.5.1\sim.exe'
& $python "$env:ESP_GSP_COMPONENT_DIR\tools\sim_bridge\run.py" --project "$project\pc" --build-dir "$build\live-water" --gspc $gspc --host $hostExe
exit $LASTEXITCODE
