$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$devRoot = if ($env:ESP_MOSAICO_HOME) { $env:ESP_MOSAICO_HOME } else { Split-Path $projectRoot -Parent }
$activation = Join-Path $devRoot 'activate.ps1'
if (Test-Path -LiteralPath $activation) {
    . $activation
} else {
    if (-not $env:IDF_PATH) { $env:IDF_PATH = 'C:\dev\espressif\esp-idf-mosaico' }
    if (-not (Test-Path "$env:IDF_PATH/export.ps1")) { throw 'Set IDF_PATH to your ESP-IDF 6.2 installation.' }
    $env:PYTHONUTF8 = '1'
    . "$env:IDF_PATH/export.ps1"
}
if (-not $env:ESP_MOSAICO_BSP_PATH) {
    $bspCandidates = @(
        (Join-Path $devRoot 'esp-mosaico-bsp/components/esp-mosaico-bsp'),
        'C:\dev\espressif\esp-mosaico-vibe\submodule\esp-mosaico-bsp\components\esp-mosaico-bsp'
    )
    $env:ESP_MOSAICO_BSP_PATH = $bspCandidates | Where-Object { Test-Path "$_/idf_component.yml" } | Select-Object -First 1
}
if (-not $env:ESP_MOSAICO_BSP_PATH) { throw 'Set ESP_MOSAICO_BSP_PATH to the BSP component directory.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Install the Visual Studio C++ Build Tools workload.' }
Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
$python = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
function global:idf.py { & "$env:IDF_PYTHON_ENV_PATH/Scripts/python.exe" "$env:IDF_PATH/tools/idf.py" @args }
$gspCached = Join-Path $env:USERPROFILE '.cache/esp-mosaico/gspc/0.6.1/gspc.exe'
if (-not $env:GSPC_EXECUTABLE -and (Test-Path $gspCached)) { $env:GSPC_EXECUTABLE = $gspCached }
if (-not $env:GSPC_EXECUTABLE) { $env:GSPC_EXECUTABLE = (& $python -m gsp.manager install 0.6.1 gspc | Select-Object -Last 1) }
if (-not (Test-Path -LiteralPath $env:GSPC_EXECUTABLE)) { throw 'Install esp-gsp-tools with the IDF Python interpreter.' }
