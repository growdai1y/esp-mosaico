$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ Build Tools가 필요합니다.' }
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
$env:PYTHONUTF8 = '1'
. 'C:\dev\espressif\esp-idf-mosaico\export.ps1'
$workspace = 'C:\dev\espressif\esp-mosaico-vibe'
$resolver = Join-Path $workspace 'submodule\esp-mosaico-utils\mosaico-tools\tools\gsp-sim\fetch_gspc.py'
$python = Join-Path $workspace 'projects\helloworld\.venv\Scripts\python.exe'
$env:GSPC_EXECUTABLE = (& $python $resolver | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $env:GSPC_EXECUTABLE)) { throw 'GSP 컴파일러를 찾을 수 없습니다.' }
Push-Location $PSScriptRoot
try {
    idf.py --preview --no-configdep -B build-gsp build
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
