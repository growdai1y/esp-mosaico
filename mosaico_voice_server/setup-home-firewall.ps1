# Run once in an elevated PowerShell. Rules are limited to this Wi-Fi subnet.
param([int]$Port = 8765)
$ErrorActionPreference = 'Stop'
$python = (Resolve-Path "$PSScriptRoot/.venv/Scripts/python.exe").Path
$runtime = & $python -c "import sys; print(sys._base_executable)"
if ($LASTEXITCODE -ne 0) { throw 'Cannot detect Python runtime' }
$address = & $python -c "from mosaico_voice_server.discovery import detect_home_ipv4; print(detect_home_ipv4())"
if ($LASTEXITCODE -ne 0) { throw 'Cannot detect home IPv4' }
$interface = Get-NetIPAddress -AddressFamily IPv4 | Where-Object IPAddress -eq $address
if (-not $interface) { throw 'Home interface unavailable' }
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Open PowerShell as Administrator and run this script once.'
}
# Windows runs venv Python through its base executable. Existing denied prompt
# rules override even a narrow allow rule; retire only those exact prompt rules.
Get-NetFirewallRule -Direction Inbound -Action Block -Enabled True | Where-Object {
    $_.Name -like '*Query User*' -and
    (($_ | Get-NetFirewallApplicationFilter).Program -ieq $runtime)
} | Disable-NetFirewallRule
foreach ($entry in @(@('TCP', $Port, 'Voice'), @('UDP', 5353, 'Discovery'))) {
    $name = "MosaicoHome-$($entry[2])"
    $existing = Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue
    if ($existing) { $existing | Remove-NetFirewallRule }
    New-NetFirewallRule -Name $name -DisplayName "Mosaico home $($entry[2])" `
        -Direction Inbound -Action Allow -Protocol $entry[0] -LocalPort $entry[1] `
        -Program $runtime -InterfaceAlias $interface.InterfaceAlias -RemoteAddress LocalSubnet `
        -Profile Any | Out-Null
}
Write-Host "Mosaico home firewall ready on $($interface.InterfaceAlias): TCP $Port, UDP 5353 (LocalSubnet only)."
