param([ValidateRange(1024,65535)][int]$Port = 8790, [switch]$NoBrowser)
$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$page = Join-Path $project 'setup'
$logs = Join-Path $project '.codex-runs/usb-setup'
$url = "http://127.0.0.1:$Port/"
function Test-SetupPage {
    try {
        $response = Invoke-WebRequest -Uri $url -UseBasicParsing -TimeoutSec 1
        return $response.Content.Contains('<title>Coco')
    } catch { return $false }
}
if (!(Test-SetupPage)) {
    if (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue) {
        throw "Port $Port is in use by another service. Choose a different -Port."
    }
    $python = (Get-Command python -ErrorAction Stop).Source
    New-Item -ItemType Directory -Path $logs -Force | Out-Null
    $server = Start-Process -FilePath $python -ArgumentList @('-m','http.server',"$Port",'--bind','127.0.0.1','--directory',('"' + $page + '"')) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $logs 'server.out.log') -RedirectStandardError (Join-Path $logs 'server.err.log')
    $ready = $false
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        if (Test-SetupPage) { $ready = $true; break }
        if ($server.HasExited) { break }
        Start-Sleep -Milliseconds 200
    }
    if (!$ready) { throw "Setup page did not start. See $logs" }
    Write-Output "Setup page server PID: $($server.Id)"
}
Write-Output "Coco USB setup: $url"
if (!$NoBrowser) { Start-Process $url }
