$ErrorActionPreference = 'Stop'
$devRoot = if ($env:ESP_MOSAICO_HOME) { $env:ESP_MOSAICO_HOME } else { 'C:\dev\esp-mosaico' }
. (Join-Path $devRoot 'activate.ps1')
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'Microsoft C++ Build Tools를 설치하세요.' }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Microsoft C++ Build Tools의 C++ 워크로드가 필요합니다.' }
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
$python = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$env:GSPC_EXECUTABLE = (& $python -m gsp.manager install 0.6.1 gspc | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $env:GSPC_EXECUTABLE)) { throw 'GSPC 0.6.1 준비 실패' }
