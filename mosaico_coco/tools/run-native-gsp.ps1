param(
    [string]$ComponentDir = $env:ESP_GSP_COMPONENT_DIR,
    [string]$DevRoot = 'C:/dev/esp-mosaico'
)

$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $root = (Get-Location).Path
    if (!$ComponentDir) {
        $ComponentDir = 'C:/growdai1y-obsidian/growdai1y/10 Projects/Mosaico/code/helloworld/managed_components/espressif__esp-gsp'
    }
    if (!(Test-Path (Join-Path $ComponentDir 'tools/sim_bridge/CMakeLists.txt'))) {
        throw 'Set ESP_GSP_COMPONENT_DIR to the ESP-GSP component directory.'
    }
    if (Get-NetTCPConnection -LocalPort 8790 -State Listen -ErrorAction SilentlyContinue) {
        Write-Output 'Native Coco preview: http://127.0.0.1:8790/'
        return
    }
    . (Join-Path $DevRoot 'activate.ps1')
    $vs = Join-Path $DevRoot 'BuildTools'
    Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
    $env:GSPC_EXECUTABLE = Join-Path $DevRoot 'gsp-cache/gspc/v0.6.1/windows-x86_64/bin/gspc.exe'
    $sim = Join-Path $DevRoot 'gsp-cache/sim/v1.5.1/windows-x86_64/bin/sim.exe'
    $build = Join-Path $root 'build/native-gsp'
    cmake -S native-gsp -B $build "-DESP_GSP_COMPONENT_DIR=$ComponentDir"
    if ($LASTEXITCODE -ne 0) { throw 'Native Coco configure failed.' }
    cmake --build $build --config Release
    if ($LASTEXITCODE -ne 0) { throw 'Native Coco build failed.' }

    $env:COCO_DEVICE_TOKEN = & node --env-file=.env -p "process.env.COCO_DEVICE_TOKEN||process.env.MOCO_DEVICE_TOKEN||''"
    if (!$env:COCO_DEVICE_TOKEN) { throw 'Set COCO_DEVICE_TOKEN in .env.' }
    $ready = Join-Path $build ('ready-' + [guid]::NewGuid().ToString('N') + '.json')
    $bundle = Join-Path $build 'coco_native_assets/app.gspb'
    $backend = Join-Path $build 'Release/coco_native.exe'
    $native = Start-Process -FilePath $sim -ArgumentList '--bundle', ('"' + $bundle + '"'),
        '--visual-listen', '127.0.0.1:8790', '--backend-enable', '--backend-required',
        '--ready-file', ('"' + $ready + '"') -WindowStyle Hidden -PassThru
    for ($i = 0; $i -lt 100 -and !(Test-Path -LiteralPath $ready); $i++) {
        if ($native.HasExited) { throw 'ESP-GSP simulator exited before startup.' }
        Start-Sleep -Milliseconds 100
    }
    $endpoint = Get-Content -LiteralPath $ready -Raw | ConvertFrom-Json
    if ($endpoint.pid -ne $native.Id -or !$endpoint.backend) { throw 'Unexpected ESP-GSP simulator endpoint.' }
    Start-Process -FilePath $backend -ArgumentList '--endpoint', $endpoint.backend -WindowStyle Hidden
    Write-Output ('Native Coco preview: ' + $endpoint.browser)
} finally {
    Pop-Location
}
